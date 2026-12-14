# Raspberry Pi deployment

1. Install Mosquitto and Python 3.11 or newer.
2. Copy `Gateway/` to `/opt/room-service/Gateway`.
3. Create `.venv`, install `pip install -e .`, and copy `.env.example` to `.env`.
4. Set MQTT credentials and a non-empty `ROOM_GATEWAY_API_KEY` before exposing control endpoints on the LAN.
5. Copy `room-gateway.service` to `/etc/systemd/system/`, then run `systemctl daemon-reload` and `systemctl enable --now room-gateway`.

The `mosquitto/` directory contains a starting broker configuration and ACL. Copy them to `/etc/mosquitto/`, create the password file with `mosquitto_passwd`, and replace the example credentials before starting Mosquitto. Each node account can only publish its own status/data topics and read its own command topic; the gateway account has the cross-node permissions required by the service.

The current service template assumes the Linux user is `pi`. Change `User` and the installation path if the Raspberry Pi image uses another account.

## 局域网页面

服务已监听 `0.0.0.0:8000`。部署或更新代码后执行 `sudo systemctl restart room-gateway`，在树莓派执行 `hostname -I` 获取局域网 IP，然后在同一网络的手机、平板或电脑打开 `http://树莓派IP:8000/`。例如 IP 为 `192.168.1.50` 时，打开 `http://192.168.1.50:8000/`。首页无需额外前端服务或联网下载资源。

排查命令：

```sh
sudo systemctl status room-gateway
sudo journalctl -u room-gateway -n 50 --no-pager
ss -ltn | grep ':8000'
curl http://127.0.0.1:8000/api/v1/health
```

若树莓派本机可访问而其他设备无法访问，检查 TCP 8000 是否被防火墙拦截，以及访客 Wi-Fi 或 AP 客户端隔离。使用 UFW 时，可按实际局域网网段放行，例如 `sudo ufw allow from 192.168.1.0/24 to any port 8000 proto tcp`。建议在路由器设置树莓派 DHCP 地址保留。只读页面和查询 API 向可连接服务的设备开放，控制接口需在 `.env` 配置非空 `ROOM_GATEWAY_API_KEY`。
