import argparse
import json
import logging
import random
import time
import uuid
from threading import Event

import paho.mqtt.client as mqtt


def main() -> None:
    parser = argparse.ArgumentParser(description="Publish three simulated RoomNode devices")
    parser.add_argument("--broker", default="mqtt://127.0.0.1:1883")
    parser.add_argument("--interval", type=float, default=5.0)
    args = parser.parse_args()

    host, port = _broker(args.broker)
    stop = Event()
    client = mqtt.Client(callback_api_version=mqtt.CallbackAPIVersion.VERSION2, client_id=f"room-simulator-{uuid.uuid4().hex[:8]}")
    boot_ids = {node_id: random.randint(1, 2**31 - 1) for node_id in _nodes()}
    sequences = {node_id: 0 for node_id in _nodes()}

    def on_connect(client: mqtt.Client, userdata: object, flags: dict, reason_code: mqtt.ReasonCode, properties: object) -> None:
        if not reason_code.is_failure:
            client.subscribe("home/v1/nodes/+/commands", qos=1)
            logging.info("connected to MQTT broker")

    def on_message(client: mqtt.Client, userdata: object, message: mqtt.MQTTMessage) -> None:
        parts = message.topic.split("/")
        if len(parts) != 5 or parts[-1] != "commands":
            return
        try:
            command = json.loads(message.payload.decode("utf-8"))
            node_id = parts[3]
            ack = {
                "node_id": node_id,
                "command_id": command["command_id"],
                "status": "succeeded",
                "error": None,
            }
            client.publish(f"home/v1/nodes/{node_id}/acks", json.dumps(ack), qos=1)
        except (KeyError, json.JSONDecodeError):
            logging.warning("invalid simulated command")

    client.on_connect = on_connect
    client.on_message = on_message
    client.connect_async(host, port, keepalive=60)
    client.loop_start()
    try:
        while not stop.is_set():
            for node_id in _nodes():
                sequences[node_id] += 1
                seq = sequences[node_id]
                base = 20.0 + (int(node_id[-2:]) * 0.5)
                heartbeat = {
                    "node_id": node_id,
                    "room_name": node_id,
                    "boot_id": boot_ids[node_id],
                    "seq": seq,
                    "uptime_ms": int(time.monotonic() * 1000),
                }
                telemetry = {
                    **heartbeat,
                    "temperature_c": round(base + random.uniform(-0.3, 0.3), 2),
                    "humidity_percent": round(50 + random.uniform(-2, 2), 2),
                    "validity": {"temperature_c": True, "humidity_percent": True},
                }
                client.publish(f"home/v1/nodes/{node_id}/heartbeat", json.dumps(heartbeat), qos=0)
                client.publish(f"home/v1/nodes/{node_id}/telemetry", json.dumps(telemetry), qos=0)
            stop.wait(args.interval)
    except KeyboardInterrupt:
        pass
    finally:
        client.loop_stop()
        client.disconnect()


def _nodes() -> tuple[str, ...]:
    return "room-01", "room-02", "room-03"


def _broker(uri: str) -> tuple[str, int]:
    value = uri.removeprefix("mqtt://").removeprefix("tcp://")
    if ":" in value:
        host, port = value.rsplit(":", 1)
        return host, int(port)
    return value, 1883


if __name__ == "__main__":
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    main()
