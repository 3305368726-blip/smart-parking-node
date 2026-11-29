"""Minimal MQTT 3.1.1 broker for ESP32 telemetry and RPC tests.

Type a JSON line on stdin to inject RPC:
{"topic":"v1/devices/me/rpc/request/1","payload":"{\"method\":\"setLock\",...}"}
"""

import asyncio
import json
import sys


SUBSCRIBERS: dict[asyncio.StreamWriter, set[str]] = {}
INJECT_PACKET_ID = 1


def encode_remaining_length(value: int) -> bytes:
    encoded = bytearray()
    while True:
        digit = value % 128
        value //= 128
        if value > 0:
            digit |= 0x80
        encoded.append(digit)
        if value == 0:
            return bytes(encoded)


def packet(packet_type: int, flags: int, body: bytes = b"") -> bytes:
    return (
        bytes([(packet_type << 4) | flags])
        + encode_remaining_length(len(body))
        + body
    )


def publish_packet(topic: str, payload: str, qos: int = 1) -> bytes:
    global INJECT_PACKET_ID
    topic_bytes = topic.encode("utf-8")
    body = len(topic_bytes).to_bytes(2, "big") + topic_bytes
    flags = qos << 1
    if qos > 0:
        body += INJECT_PACKET_ID.to_bytes(2, "big")
        INJECT_PACKET_ID = (INJECT_PACKET_ID % 65535) + 1
    body += payload.encode("utf-8")
    return packet(3, flags, body)


def parse_connect_client_id(body: bytes) -> str:
    try:
        protocol_length = int.from_bytes(body[0:2], "big")
        index = 2 + protocol_length + 4
        client_id_length = int.from_bytes(body[index : index + 2], "big")
        index += 2
        return body[index : index + client_id_length].decode(
            "utf-8", errors="replace"
        )
    except (IndexError, ValueError):
        return ""


def topic_matches(topic_filter: str, topic: str) -> bool:
    filter_levels = topic_filter.split("/")
    topic_levels = topic.split("/")
    for index, filter_level in enumerate(filter_levels):
        if filter_level == "#":
            return True
        if index >= len(topic_levels):
            return False
        if filter_level != "+" and filter_level != topic_levels[index]:
            return False
    return len(filter_levels) == len(topic_levels)


async def route_publish(topic: str, payload: str, qos: int = 1) -> int:
    delivered = 0
    for writer, filters in list(SUBSCRIBERS.items()):
        if any(topic_matches(topic_filter, topic) for topic_filter in filters):
            writer.write(publish_packet(topic, payload, qos))
            await writer.drain()
            delivered += 1
    return delivered


async def stdin_loop():
    while True:
        line = await asyncio.to_thread(sys.stdin.readline)
        if not line:
            await asyncio.sleep(0.2)
            continue
        line = line.strip()
        if not line:
            continue
        try:
            command = json.loads(line)
            topic = command["topic"]
            payload = command["payload"]
            if not isinstance(payload, str):
                payload = json.dumps(payload, ensure_ascii=False)
            delivered = await route_publish(topic, payload, 1)
            print(
                json.dumps(
                    {
                        "event": "rpc_injected",
                        "topic": topic,
                        "payload": payload,
                        "delivered": delivered,
                    },
                    ensure_ascii=False,
                ),
                flush=True,
            )
        except Exception as error:
            print(
                json.dumps(
                    {"event": "inject_error", "error": str(error)}
                ),
                flush=True,
            )


async def handle_client(reader: asyncio.StreamReader, writer: asyncio.StreamWriter):
    peer = writer.get_extra_info("peername")
    print(json.dumps({"event": "tcp_connected", "peer": peer}), flush=True)
    client_id = ""
    try:
        while True:
            first_byte = (await reader.readexactly(1))[0]
            packet_type = first_byte >> 4
            flags = first_byte & 0x0F

            multiplier = 1
            remaining = 0
            while True:
                encoded = (await reader.readexactly(1))[0]
                remaining += (encoded & 0x7F) * multiplier
                if (encoded & 0x80) == 0:
                    break
                multiplier *= 128

            body = await reader.readexactly(remaining) if remaining else b""

            if packet_type == 1:  # CONNECT
                client_id = parse_connect_client_id(body)
                writer.write(packet(2, 0, b"\x00\x00"))
                await writer.drain()
                print(
                    json.dumps(
                        {
                            "event": "mqtt_connect",
                            "peer": peer,
                            "client_id": client_id,
                        }
                    ),
                    flush=True,
                )
            elif packet_type == 3:  # PUBLISH
                qos = (flags >> 1) & 0x03
                topic_length = int.from_bytes(body[0:2], "big")
                topic = body[2 : 2 + topic_length].decode(
                    "utf-8", errors="replace"
                )
                index = 2 + topic_length
                packet_id = 0
                if qos > 0:
                    packet_id = int.from_bytes(body[index : index + 2], "big")
                    index += 2
                payload = body[index:].decode("utf-8", errors="replace")
                print(
                    json.dumps(
                        {
                            "event": "publish",
                            "peer": peer,
                            "client_id": client_id,
                            "topic": topic,
                            "qos": qos,
                            "packet_id": packet_id,
                            "payload": payload,
                        },
                        ensure_ascii=False,
                    ),
                    flush=True,
                )
                await route_publish(topic, payload, qos or 1)
                if qos == 1:
                    writer.write(packet(4, 0, packet_id.to_bytes(2, "big")))
                    await writer.drain()
            elif packet_type == 8:  # SUBSCRIBE
                packet_id = int.from_bytes(body[0:2], "big")
                filters = set()
                index = 2
                while index < len(body):
                    topic_length = int.from_bytes(body[index : index + 2], "big")
                    index += 2
                    topic_filter = body[index : index + topic_length].decode(
                        "utf-8", errors="replace"
                    )
                    index += topic_length
                    index += 1  # requested QoS
                    filters.add(topic_filter)
                SUBSCRIBERS[writer] = filters
                writer.write(
                    packet(
                        9,
                        0,
                        packet_id.to_bytes(2, "big") + b"\x01" * len(filters),
                    )
                )
                await writer.drain()
                print(
                    json.dumps(
                        {
                            "event": "subscribe",
                            "client_id": client_id,
                            "filters": sorted(filters),
                        }
                    ),
                    flush=True,
                )
            elif packet_type == 12:  # PINGREQ
                writer.write(packet(13, 0))
                await writer.drain()
            elif packet_type == 14:  # DISCONNECT
                break
    except asyncio.IncompleteReadError:
        pass
    except ConnectionResetError:
        pass
    finally:
        SUBSCRIBERS.pop(writer, None)
        print(
            json.dumps(
                {
                    "event": "tcp_disconnected",
                    "peer": peer,
                    "client_id": client_id,
                }
            ),
            flush=True,
        )
        writer.close()


async def main():
    server = await asyncio.start_server(handle_client, "0.0.0.0", 1883)
    print(
        json.dumps(
            {
                "event": "broker_ready",
                "listen": "0.0.0.0:1883",
                "rpc_hint": "Type a JSON {topic,payload} line on stdin",
            }
        ),
        flush=True,
    )
    asyncio.create_task(stdin_loop())
    async with server:
        await server.serve_forever()


if __name__ == "__main__":
    asyncio.run(main())
