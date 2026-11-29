"""End-to-end check for the Android app's default BLE serial GATT profile.

The APK supplied by the user ("蓝牙调试器" 1.95) uses:
  service:        0000ffe0-0000-1000-8000-00805f9b34fb
  rx/tx char:     0000ffe1-0000-1000-8000-00805f9b34fb

This script is intentionally a test, not a second implementation of the
firmware protocol. It connects to a Parking-* device, waits for the
newline-terminated sensor JSON, and exercises the local lock commands.
"""

from __future__ import annotations

import argparse
import asyncio
import json
import sys
import time

from bleak import BleakClient, BleakScanner
from bleak.exc import BleakError


SERVICE_UUID = "0000ffe0-0000-1000-8000-00805f9b34fb"
CHARACTERISTIC_UUID = "0000ffe1-0000-1000-8000-00805f9b34fb"


class NotificationBuffer:
    def __init__(self) -> None:
        self._data = bytearray()
        self._lines: asyncio.Queue[str] = asyncio.Queue()

    def on_notify(self, _sender: int, data: bytearray) -> None:
        self._data.extend(data)
        while b"\n" in self._data:
            line, _, remainder = self._data.partition(b"\n")
            self._data = bytearray(remainder)
            text = line.decode("utf-8", errors="replace").strip()
            if text:
                self._lines.put_nowait(text)

    async def next_json(self, timeout: float = 8.0) -> dict:
        deadline = time.monotonic() + timeout
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise AssertionError("timed out waiting for sensor JSON")
            line = await asyncio.wait_for(self._lines.get(), remaining)
            try:
                value = json.loads(line)
            except json.JSONDecodeError:
                continue
            if isinstance(value, dict):
                return value

    async def wait_json(self, predicate, timeout: float = 8.0) -> dict:
        deadline = time.monotonic() + timeout
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise AssertionError("timed out waiting for expected telemetry")
            value = await self.next_json(remaining)
            if predicate(value):
                return value


async def find_device(timeout: float):
    results = await BleakScanner.discover(timeout=timeout, return_adv=True)
    candidates = []
    for device, advertisement in results.values():
        name = device.name or advertisement.local_name or ""
        service_uuids = {str(uuid).lower() for uuid in (advertisement.service_uuids or [])}
        if name.startswith("Parking-") or SERVICE_UUID.lower() in service_uuids:
            candidates.append((device, advertisement.rssi or -999))
    if not candidates:
        raise AssertionError("no BLE device named Parking-* was found")
    return sorted(candidates, key=lambda item: item[1], reverse=True)[0][0]


async def write_command(client: BleakClient, command: str) -> None:
    payload = (command.strip() + "\n").encode("utf-8")
    await client.write_gatt_char(CHARACTERISTIC_UUID, payload, response=True)


async def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--timeout", type=float, default=10.0)
    args = parser.parse_args()

    device = await find_device(args.timeout)
    print(f"device: {device.name} {device.address}")

    buffer = NotificationBuffer()
    async with BleakClient(device, timeout=args.timeout) as client:
        services = {str(service.uuid).lower() for service in client.services}
        characteristics = {
            str(characteristic.uuid).lower()
            for service in client.services
            for characteristic in service.characteristics
        }
        print("services:", ", ".join(sorted(services)))
        print("characteristics:", ", ".join(sorted(characteristics)))
        assert SERVICE_UUID in services, (
            f"missing {SERVICE_UUID}; the app's default serial service is absent"
        )
        assert CHARACTERISTIC_UUID in characteristics, (
            f"missing {CHARACTERISTIC_UUID}; the app cannot send/receive data"
        )

        await client.start_notify(CHARACTERISTIC_UUID, buffer.on_notify)
        telemetry = await buffer.next_json()
        print("telemetry:", json.dumps(telemetry, ensure_ascii=False))
        for key in (
            "spotCode",
            "occupied",
            "lockState",
            "mag_delta_pct",
            "tilt_deg",
            "distance_cm",
            "ir",
            "pir",
            "mode",
            "fw",
            "uptime_ms",
        ):
            assert key in telemetry, f"telemetry missing {key}"
        assert "battery" not in telemetry, "battery must not be advertised"

        await write_command(client, "unlock")
        unlocked = await buffer.wait_json(
            lambda item: item.get("lockState") == "unlocked"
            and item.get("mode") == "manual"
        )
        assert unlocked["lockState"] == "unlocked", unlocked
        assert unlocked["mode"] == "manual", unlocked

        await write_command(client, "lock")
        locked = await buffer.wait_json(
            lambda item: item.get("lockState") == "locked"
            and item.get("mode") == "manual"
        )
        assert locked["lockState"] == "locked", locked
        assert locked["mode"] == "manual", locked

        await write_command(client, "auto")
        restored = await buffer.wait_json(lambda item: item.get("mode") == "auto")
        assert restored["mode"] == "auto", restored
        print("result: PASS")
        return 0


if __name__ == "__main__":
    try:
        raise SystemExit(asyncio.run(main()))
    except (AssertionError, BleakError, asyncio.TimeoutError) as error:
        print(f"result: FAIL: {error}", file=sys.stderr)
        raise SystemExit(1) from error
