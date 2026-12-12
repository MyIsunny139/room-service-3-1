import logging
from collections.abc import Callable
from urllib.parse import urlparse

import paho.mqtt.client as mqtt

from .config import Settings
from .topic import topic_filter

logger = logging.getLogger(__name__)


class MqttService:
    def __init__(self, settings: Settings, on_message: Callable[[str, bytes], None]):
        self.settings = settings
        self.on_message = on_message
        self.connected = False
        self._client = mqtt.Client(
            callback_api_version=mqtt.CallbackAPIVersion.VERSION2,
            client_id="room-service-gateway",
        )
        self._client.on_connect = self._on_connect
        self._client.on_disconnect = self._on_disconnect
        self._client.on_message = self._on_message
        self._client.will_set("home/v1/gateway/availability", payload="offline", qos=1, retain=True)
        if settings.mqtt_username:
            self._client.username_pw_set(settings.mqtt_username, settings.mqtt_password)

    def start(self) -> None:
        parsed = urlparse(self.settings.mqtt_uri)
        if parsed.scheme not in {"mqtt", "tcp"}:
            raise ValueError("Only mqtt:// or tcp:// broker URIs are supported in the first gateway version")
        self._client.connect_async(parsed.hostname or "127.0.0.1", parsed.port or 1883, keepalive=60)
        self._client.loop_start()

    def stop(self) -> None:
        self.connected = False
        self._client.loop_stop()
        try:
            self._client.disconnect()
        except Exception:  # pragma: no cover - defensive shutdown path
            logger.exception("MQTT disconnect failed")

    def publish(self, topic: str, payload: str, qos: int = 1, retain: bool = False) -> bool:
        info = self._client.publish(topic, payload=payload, qos=qos, retain=retain)
        return info.rc == mqtt.MQTT_ERR_SUCCESS

    def _on_connect(self, client: mqtt.Client, userdata: object, flags: dict, reason_code: mqtt.ReasonCode, properties: object) -> None:
        if reason_code.is_failure:
            logger.error("MQTT connection failed: %s", reason_code)
            self.connected = False
            return
        self.connected = True
        client.subscribe(topic_filter(), qos=1)
        client.publish("home/v1/gateway/availability", "online", qos=1, retain=True)
        logger.info("MQTT connected and subscribed to %s", topic_filter())

    def _on_disconnect(self, client: mqtt.Client, userdata: object, flags: object, reason_code: mqtt.ReasonCode, properties: object) -> None:
        self.connected = False
        logger.warning("MQTT disconnected: %s", reason_code)

    def _on_message(self, client: mqtt.Client, userdata: object, message: mqtt.MQTTMessage) -> None:
        try:
            self.on_message(message.topic, bytes(message.payload))
        except Exception:
            logger.exception("Unhandled MQTT message error for %s", message.topic)
