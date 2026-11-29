import json
import unittest

import mqtt_upper_computer as app


class MqttUpperComputerTests(unittest.TestCase):
    def test_set_lock_payload_contains_boolean_and_command_id(self):
        payload = app.build_set_lock_payload(False, "cmd-123")

        self.assertEqual(
            payload,
            '{"method":"setLock","params":{"locked":false,"commandId":"cmd-123"}}',
        )
        self.assertFalse(json.loads(payload)["params"]["locked"])

    def test_request_topic_uses_command_id_as_request_suffix(self):
        topic = app.make_request_topic(
            "v1/devices/me/rpc/request", "cmd-456"
        )

        self.assertEqual(topic, "v1/devices/me/rpc/request/cmd-456")

    def test_telemetry_summary_extracts_result_fields(self):
        summary = app.summarize_telemetry(
            '{"lockState":"locked","mode":"manual",'
            '"commandId":"cmd-789","commandResult":"success"}'
        )

        self.assertEqual(
            summary,
            {
                "lockState": "locked",
                "mode": "manual",
                "commandId": "cmd-789",
                "commandResult": "success",
                "errorCode": "",
            },
        )

    def test_reason_code_helper_accepts_paho_reason_objects(self):
        class FakeReason:
            def __init__(self, failed):
                self.is_failure = failed

        self.assertTrue(app.reason_code_ok(FakeReason(False)))
        self.assertFalse(app.reason_code_ok(FakeReason(True)))


if __name__ == "__main__":
    unittest.main()
