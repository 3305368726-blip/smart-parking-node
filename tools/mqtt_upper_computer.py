"""Small Windows GUI for publishing parking-lock RPC commands over MQTT."""

from __future__ import annotations

import json
import queue
import tkinter as tk
from tkinter import ttk
from uuid import uuid4

import paho.mqtt.client as mqtt


DEFAULT_HOST = "192.168.43.99"
DEFAULT_PORT = 1883
DEFAULT_TOKEN = "local-demo"
RPC_REQUEST_PREFIX = "v1/devices/me/rpc/request"
TELEMETRY_TOPIC = "v1/devices/me/telemetry"


def build_set_lock_payload(locked: bool, command_id: str) -> str:
    """Build the firmware's setLock RPC payload with stable key ordering."""
    return json.dumps(
        {
            "method": "setLock",
            "params": {
                "locked": bool(locked),
                "commandId": command_id,
            },
        },
        separators=(",", ":"),
        ensure_ascii=False,
    )


def make_request_topic(prefix: str, command_id: str) -> str:
    return f"{prefix.rstrip('/')}/{command_id}"


def reason_code_ok(reason_code) -> bool:
    """Return whether a paho v1/v2 reason code represents success."""
    if hasattr(reason_code, "is_failure"):
        return not bool(reason_code.is_failure)
    try:
        return int(reason_code) == 0
    except (TypeError, ValueError):
        return False


def summarize_telemetry(payload: str | bytes | dict) -> dict[str, str]:
    if isinstance(payload, (str, bytes)):
        try:
            value = json.loads(payload)
        except (TypeError, ValueError):
            return {}
    elif isinstance(payload, dict):
        value = payload
    else:
        return {}
    if not isinstance(value, dict):
        return {}
    return {
        "lockState": str(value.get("lockState", "")),
        "mode": str(value.get("mode", "")),
        "commandId": str(value.get("commandId", "")),
        "commandResult": str(value.get("commandResult", "")),
        "errorCode": str(value.get("errorCode", "")),
    }


class UpperComputerApp:
    def __init__(self, root: tk.Tk) -> None:
        self.root = root
        self.root.title("智能停车 MQTT 上位机")
        self.root.geometry("640x430")
        self.root.minsize(560, 380)
        self.ui_events: queue.Queue[tuple[str, str]] = queue.Queue()
        self.connected = False
        self.client: mqtt.Client | None = None

        self.host = tk.StringVar(value=DEFAULT_HOST)
        self.port = tk.StringVar(value=str(DEFAULT_PORT))
        self.token = tk.StringVar(value=DEFAULT_TOKEN)
        self.status = tk.StringVar(value="未连接")
        self.last_result = tk.StringVar(value="等待设备遥测")

        self._build_ui()
        self.root.after(100, self._drain_ui_events)
        self.root.protocol("WM_DELETE_WINDOW", self.close)

    def _build_ui(self) -> None:
        outer = ttk.Frame(self.root, padding=16)
        outer.pack(fill=tk.BOTH, expand=True)

        ttk.Label(
            outer,
            text="车位锁 MQTT 控制",
            font=("Microsoft YaHei UI", 16, "bold"),
        ).pack(anchor=tk.W, pady=(0, 12))

        settings = ttk.LabelFrame(outer, text="连接参数", padding=10)
        settings.pack(fill=tk.X)
        self._entry_row(settings, 0, "Broker Host", self.host)
        self._entry_row(settings, 1, "Port", self.port)
        self._entry_row(settings, 2, "Access Token", self.token, show="*")

        buttons = ttk.Frame(settings)
        buttons.grid(row=3, column=0, columnspan=2, sticky=tk.E, pady=(8, 0))
        self.connect_button = ttk.Button(
            buttons, text="连接 Broker", command=self.toggle_connection
        )
        self.connect_button.pack(side=tk.LEFT, padx=(0, 8))

        ttk.Label(
            outer, textvariable=self.status, foreground="#1b5e20"
        ).pack(anchor=tk.W, pady=(12, 4))
        ttk.Label(
            outer, textvariable=self.last_result, foreground="#555555"
        ).pack(anchor=tk.W, pady=(0, 10))

        control = ttk.LabelFrame(outer, text="舵机控制", padding=12)
        control.pack(fill=tk.X)
        ttk.Button(
            control,
            text="开锁",
            command=lambda: self.send_lock(False),
        ).pack(side=tk.LEFT, fill=tk.X, expand=True, padx=(0, 8), ipady=10)
        ttk.Button(
            control,
            text="关锁",
            command=lambda: self.send_lock(True),
        ).pack(side=tk.LEFT, fill=tk.X, expand=True, padx=(8, 0), ipady=10)

        log_frame = ttk.LabelFrame(outer, text="运行日志", padding=8)
        log_frame.pack(fill=tk.BOTH, expand=True, pady=(12, 0))
        self.log_text = tk.Text(
            log_frame, height=7, state=tk.DISABLED, wrap=tk.WORD
        )
        scroll = ttk.Scrollbar(log_frame, command=self.log_text.yview)
        self.log_text.configure(yscrollcommand=scroll.set)
        self.log_text.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        scroll.pack(side=tk.RIGHT, fill=tk.Y)

    @staticmethod
    def _entry_row(
        parent: ttk.LabelFrame,
        row: int,
        label: str,
        variable: tk.StringVar,
        show: str | None = None,
    ) -> None:
        ttk.Label(parent, text=label).grid(
            row=row, column=0, sticky=tk.W, padx=(0, 12), pady=4
        )
        ttk.Entry(parent, textvariable=variable, show=show).grid(
            row=row, column=1, sticky=tk.EW, pady=4
        )
        parent.columnconfigure(1, weight=1)

    def _post(self, kind: str, text: str) -> None:
        self.ui_events.put((kind, text))

    def _drain_ui_events(self) -> None:
        try:
            while True:
                kind, text = self.ui_events.get_nowait()
                if kind == "status":
                    self.status.set(text)
                    if text == "已连接 Broker":
                        self.connect_button.configure(text="断开 Broker")
                    elif text.startswith("未连接") or text.startswith(
                        "Broker 已断开"
                    ):
                        self.connect_button.configure(text="连接 Broker")
                elif kind == "result":
                    self.last_result.set(text)
                else:
                    self._append_log(text)
        except queue.Empty:
            pass
        self.root.after(100, self._drain_ui_events)

    def _append_log(self, message: str) -> None:
        self.log_text.configure(state=tk.NORMAL)
        self.log_text.insert(tk.END, message + "\n")
        self.log_text.see(tk.END)
        self.log_text.configure(state=tk.DISABLED)

    def toggle_connection(self) -> None:
        if self.connected:
            self.disconnect()
        else:
            self.connect()

    def connect(self) -> None:
        try:
            port = int(self.port.get().strip())
        except ValueError:
            self._append_log("端口必须是整数")
            return

        client_id = f"parking-upper-{uuid4().hex[:8]}"
        client = mqtt.Client(
            callback_api_version=mqtt.CallbackAPIVersion.VERSION2,
            client_id=client_id,
            protocol=mqtt.MQTTv311,
        )
        token = self.token.get().strip()
        if token:
            client.username_pw_set(token, "")
        client.on_connect = self._on_connect
        client.on_disconnect = self._on_disconnect
        client.on_message = self._on_message
        client.reconnect_delay_set(min_delay=1, max_delay=10)
        self.client = client
        self.status.set("正在连接...")
        self._append_log(
            f"连接 {self.host.get().strip()}:{port}，Client ID={client_id}"
        )
        try:
            client.connect_async(self.host.get().strip(), port, keepalive=60)
            client.loop_start()
        except (OSError, ValueError) as error:
            self._append_log(f"连接失败：{error}")
            self.status.set("连接失败")
            self.client = None

    def disconnect(self) -> None:
        if self.client is not None:
            try:
                self.client.disconnect()
            finally:
                self.client.loop_stop()
        self.client = None
        self.connected = False
        self.status.set("未连接")
        self.connect_button.configure(text="连接 Broker")
        self._append_log("已断开 Broker")

    def _on_connect(
        self,
        client: mqtt.Client,
        userdata,
        flags,
        reason_code,
        properties,
    ) -> None:
        del userdata, flags, properties
        if not reason_code_ok(reason_code):
            self._post("log", f"Broker 拒绝连接：{reason_code}")
            self._post("status", "连接失败")
            return
        self.connected = True
        self._post("status", "已连接 Broker")
        self._post("log", "已连接 Broker，正在订阅遥测结果")
        client.subscribe(TELEMETRY_TOPIC, qos=1)

    def _on_disconnect(
        self,
        client,
        userdata,
        disconnect_flags,
        reason_code,
        properties,
    ) -> None:
        del client, userdata, disconnect_flags, properties
        self.connected = False
        self._post("status", f"Broker 已断开：{reason_code}")
        self._post("log", f"Broker 已断开：{reason_code}")

    def _on_message(self, client, userdata, message) -> None:
        del client, userdata
        summary = summarize_telemetry(message.payload)
        if not summary or not summary.get("commandId"):
            return
        text = (
            f"lockState={summary['lockState']} mode={summary['mode']} "
            f"commandId={summary['commandId'] or '-'} "
            f"result={summary['commandResult'] or '-'}"
        )
        if summary["errorCode"]:
            text += f" error={summary['errorCode']}"
        self._post("result", text)
        self._post("log", f"遥测：{text}")

    def send_lock(self, locked: bool) -> None:
        if self.client is None or not self.connected:
            self._append_log("未连接 Broker，不能发送指令")
            return
        command_id = f"upper-{uuid4().hex}"
        payload = build_set_lock_payload(locked, command_id)
        topic = make_request_topic(RPC_REQUEST_PREFIX, command_id)
        result = self.client.publish(topic, payload, qos=1)
        if result.rc == mqtt.MQTT_ERR_SUCCESS:
            self._append_log(
                f"已发送 {'关锁' if locked else '开锁'} RPC：{topic}"
            )
            self.last_result.set(
                f"已发送 {'关锁' if locked else '开锁'}，等待设备遥测"
            )
        else:
            self._append_log(f"发送失败：MQTT rc={result.rc}")

    def close(self) -> None:
        if self.client is not None:
            self.disconnect()
        self.root.destroy()


def main() -> None:
    root = tk.Tk()
    UpperComputerApp(root)
    root.mainloop()


if __name__ == "__main__":
    main()
