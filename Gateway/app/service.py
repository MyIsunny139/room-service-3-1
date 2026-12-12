import asyncio
import json
import logging
import uuid
from datetime import datetime, timedelta, timezone
from typing import Any

from .config import Settings
from .db import Database, utc_now
from .mqtt_service import MqttService
from .topic import Topic, parse_topic

logger = logging.getLogger(__name__)


class GatewayService:
    def __init__(self, database: Database, settings: Settings):
        self.database = database
        self.settings = settings
        self.mqtt = MqttService(settings, self.handle_mqtt_message)
        self._monitor_task: asyncio.Task[None] | None = None

    async def start(self) -> None:
        self.database.initialize()
        self.mqtt.start()
        self._monitor_task = asyncio.create_task(self._monitor_nodes(), name="node-monitor")

    async def stop(self) -> None:
        if self._monitor_task:
            self._monitor_task.cancel()
            await asyncio.gather(self._monitor_task, return_exceptions=True)
            self._monitor_task = None
        self.mqtt.stop()

    def handle_mqtt_message(self, topic: str, raw_payload: bytes) -> None:
        parsed_topic = parse_topic(topic)
        if parsed_topic is None:
            logger.debug("Ignoring unsupported topic: %s", topic)
            return
        try:
            payload_text = raw_payload.decode("utf-8")
        except UnicodeDecodeError:
            logger.warning("Ignoring non-UTF8 MQTT message: %s", topic)
            return
        try:
            payload: Any = json.loads(payload_text)
        except json.JSONDecodeError:
            payload = payload_text
        if isinstance(payload, dict):
            declared_node = payload.get("node_id")
            if declared_node and declared_node != parsed_topic.node_id:
                logger.warning("Node ID mismatch on %s", topic)
                return

        handlers = {
            "heartbeat": self._handle_heartbeat,
            "telemetry": self._handle_telemetry,
            "availability": self._handle_availability,
            "state": self._handle_state,
            "events": self._handle_event,
            "acks": self._handle_ack,
        }
        handlers[parsed_topic.kind](parsed_topic, payload)

    def create_command(self, node_id: str, command_type: str, payload: dict[str, Any], expires_in_seconds: int) -> dict[str, Any]:
        self.database.upsert_node(node_id)
        command_id = str(uuid.uuid4())
        issued_at = datetime.now(timezone.utc)
        command = {
            "command_id": command_id,
            "node_id": node_id,
            "command_type": command_type,
            "payload": payload,
            "issued_at": issued_at.isoformat(),
            "expires_at": (issued_at + timedelta(seconds=expires_in_seconds)).isoformat(),
        }
        self.database.create_command(command)
        topic = f"home/v1/nodes/{node_id}/commands"
        wire_payload = json.dumps(command, ensure_ascii=True, separators=(",", ":"))
        if not self.mqtt.publish(topic, wire_payload, qos=1, retain=False):
            self.database.update_command_ack(command_id, "failed", "mqtt_publish_failed")
        else:
            self.database.mark_command_sent(command_id)
        return self.database.get_command(command_id) or command

    def _handle_heartbeat(self, topic: Topic, payload: Any) -> None:
        if not isinstance(payload, dict):
            return
        boot_id = _int(payload.get("boot_id"))
        seq = _int(payload.get("seq"))
        self.database.upsert_node(topic.node_id, room_name=str(payload.get("room_name") or topic.node_id))
        if boot_id is not None and seq is not None and not self.database.accept_sequence(topic.node_id, "heartbeat", boot_id, seq):
            return
        now = utc_now()
        self.database.upsert_node(topic.node_id, room_name=str(payload.get("room_name") or topic.node_id), availability="online", last_seen_at=now, boot_id=boot_id, uptime_ms=_int(payload.get("uptime_ms")), message_type="heartbeat")
        self.database.recover_alarm(f"node_offline:{topic.node_id}")

    def _handle_telemetry(self, topic: Topic, payload: Any) -> None:
        if not isinstance(payload, dict):
            return
        boot_id = _int(payload.get("boot_id"))
        seq = _int(payload.get("seq"))
        self.database.upsert_node(topic.node_id, room_name=str(payload.get("room_name") or topic.node_id))
        if boot_id is not None and seq is not None and not self.database.accept_sequence(topic.node_id, "telemetry", boot_id, seq):
            return
        received_at = utc_now()
        self.database.insert_telemetry(topic.node_id, payload, received_at)
        self.database.upsert_node(topic.node_id, availability="online", last_seen_at=received_at, boot_id=boot_id, message_type="telemetry")
        self.database.recover_alarm(f"node_offline:{topic.node_id}")

    def _handle_availability(self, topic: Topic, payload: Any) -> None:
        status = payload.get("status") if isinstance(payload, dict) else payload
        status = str(status).lower()
        if status not in {"online", "offline"}:
            return
        now = utc_now()
        self.database.upsert_node(topic.node_id, availability=status, last_seen_at=now if status == "online" else None, message_type="availability")
        if status == "offline":
            self.database.open_alarm(f"node_offline:{topic.node_id}", topic.node_id, "node_offline", "warning", "Node availability reported offline")
        else:
            self.database.recover_alarm(f"node_offline:{topic.node_id}")

    def _handle_state(self, topic: Topic, payload: Any) -> None:
        if not isinstance(payload, dict):
            return
        self.database.upsert_node(topic.node_id, availability="online", last_seen_at=utc_now(), message_type="state")
        relay_index = _int(payload.get("relay_index"))
        if relay_index is not None and "enabled" in payload:
            with self.database.connection_scope() as connection:
                connection.execute(
                    """
                    INSERT INTO device_states(node_id, relay_index, enabled, updated_at, metadata_json)
                    VALUES (?, ?, ?, ?, ?)
                    ON CONFLICT(node_id, relay_index) DO UPDATE SET
                        enabled=excluded.enabled, updated_at=excluded.updated_at, metadata_json=excluded.metadata_json
                    """,
                    (topic.node_id, relay_index, int(bool(payload["enabled"])), utc_now(), json.dumps(payload)),
                )

    def _handle_event(self, topic: Topic, payload: Any) -> None:
        if not isinstance(payload, dict):
            return
        event_type = str(payload.get("event_type") or payload.get("alarm_type") or "node_event")
        active = bool(payload.get("active", True))
        alarm_key = str(payload.get("alarm_key") or f"{topic.node_id}:{event_type}")
        if active:
            self.database.open_alarm(alarm_key, topic.node_id, event_type, str(payload.get("severity") or "warning"), str(payload.get("message") or event_type), payload)
        else:
            self.database.recover_alarm(alarm_key)

    def _handle_ack(self, topic: Topic, payload: Any) -> None:
        if not isinstance(payload, dict) or not payload.get("command_id"):
            return
        self.database.update_command_ack(str(payload["command_id"]), str(payload.get("status") or "failed"), payload.get("error"))

    async def _monitor_nodes(self) -> None:
        while True:
            cutoff = datetime.now(timezone.utc) - timedelta(seconds=self.settings.offline_timeout_seconds)
            for node_id in self.database.mark_stale_nodes(cutoff.isoformat()):
                self.database.open_alarm(f"node_offline:{node_id}", node_id, "node_offline", "warning", "Node heartbeat timeout")
            await asyncio.sleep(5)


def _int(value: Any) -> int | None:
    try:
        return int(value) if value is not None else None
    except (TypeError, ValueError):
        return None
