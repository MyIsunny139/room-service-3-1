# RoomNode

ESP-IDF firmware project for the `room-01` ESP32-C3 node. The source is shared conceptually with the other isolated node projects, while this directory has its own build and configuration state.

## Configure

Run `idf.py menuconfig` and set the RoomNode values under **RoomNode configuration**. Configure Wi-Fi credentials locally; `sdkconfig` is intentionally ignored by Git. Do not commit real credentials. (No build or configuration command was run as part of this framework setup.)

The default build target is `esp32c3`. The official `esp-idf-lib/dht` component is integrated for DHT11; the current default data GPIO is `GPIO4`, and it must be changed under **RoomNode configuration** if your wiring differs. MQTT username and password are also configured there for a broker with anonymous access disabled. MQTT username and password are also configured there for a broker with anonymous access disabled. See [HARDWARE.md](HARDWARE.md) for the CORE-ESP32-C3 pin map, module assignments, and electrical interface requirements. Relay input polarity remains hardware dependent.

## Components

- `node_config`: build-time node and network configuration.
- `network_manager`: Wi-Fi station setup and reconnect handling.
- `mqtt_service`: MQTT connection, heartbeat transport, command subscription, acknowledgement, and availability.
- `sensor_manager`: DHT11 sampling with retry/error validity plus the typed sensor snapshot interface.
- `actuator_manager`: relay interface; returns `ESP_ERR_NOT_SUPPORTED` until pin mapping is configured.
- `alarm_rules`: local rule task insertion point.
- `command_handler`: validates and dispatches supported command types.

The CMake `REQUIRES` declarations use ESP-IDF built-in components for Wi-Fi, MQTT, JSON, GPIO, NVS, and FreeRTOS, plus the official `esp-idf-lib/dht` component for DHT11. BH1750, HC-SR312, A3144E, and MQ-2 acquisition are implemented in `sensor_manager`; WS2812 uses RMT and the electromagnet uses LEDC PWM in `actuator_manager`. Node ID selects the room-specific sensors and outputs.

The DHT11 driver waits for the sensor to stabilize, retries failed reads, and marks temperature/humidity validity separately. The heartbeat reports node identity, boot ID, sequence, and uptime; telemetry is published on `home/v1/nodes/{node_id}/telemetry` with validity flags.


