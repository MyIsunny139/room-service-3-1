# Raspberry Pi deployment

1. Install Mosquitto and Python 3.11 or newer.
2. Copy `Gateway/` to `/opt/room-service/Gateway`.
3. Create `.venv`, install `pip install -e .`, and copy `.env.example` to `.env`.
4. Set MQTT credentials and a non-empty `ROOM_GATEWAY_API_KEY` before exposing control endpoints on the LAN.
5. Copy `room-gateway.service` to `/etc/systemd/system/`, then run `systemctl daemon-reload` and `systemctl enable --now room-gateway`.

The `mosquitto/` directory contains a starting broker configuration and ACL. Copy them to `/etc/mosquitto/`, create the password file with `mosquitto_passwd`, and replace the example credentials before starting Mosquitto. Each node account can only publish its own status/data topics and read its own command topic; the gateway account has the cross-node permissions required by the service.

The current service template assumes the Linux user is `pi`. Change `User` and the installation path if the Raspberry Pi image uses another account.
