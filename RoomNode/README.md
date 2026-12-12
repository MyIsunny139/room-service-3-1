# RoomNode

ESP-IDF firmware project for the `room-01` ESP32-C3 node. The source is shared conceptually with the other isolated node projects, while this directory has its own build and configuration state.

## Configure

Run `idf.py menuconfig` and set the RoomNode values under **RoomNode configuration**. Configure Wi-Fi credentials locally; `sdkconfig` is intentionally ignored by Git. Do not commit real credentials. (No build or configuration command was run as part of this framework setup.)

The default build target is `esp32c3`. Use `room-01`, `room-02`, or `room-03` as the node ID. Sensor sampling and relay GPIO mappings remain unconfigured until the exact module models, board pins, and relay polarity are confirmed.

## Components

- `node_config`: build-time node and network configuration.
- `network_manager`: Wi-Fi station setup and reconnect handling.
- `mqtt_service`: MQTT connection, heartbeat transport, command subscription, acknowledgement, and availability.
- `sensor_manager`: typed sensor snapshot and sampling task interface.
- `actuator_manager`: relay interface; returns `ESP_ERR_NOT_SUPPORTED` until pin mapping is configured.
- `alarm_rules`: local rule task insertion point.
- `command_handler`: validates and dispatches supported command types.

The CMake `REQUIRES` declarations use ESP-IDF built-in components for Wi-Fi, MQTT, JSON, GPIO, NVS, and FreeRTOS. Sensor-specific components will be added only after the exact temperature/humidity, light, and smoke module models are confirmed.

No sensor values are fabricated while drivers are pending. The heartbeat reports node identity, boot ID, sequence, and uptime; telemetry fields should only be published once valid sensor readings are available.
