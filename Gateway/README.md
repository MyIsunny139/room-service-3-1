# Room-service Gateway

树莓派端本地网关，负责连接 Mosquitto、接收三个 ESP32-C3 RoomNode 的 MQTT 消息、保存 SQLite 数据、维护节点在线状态，并提供 FastAPI 接口。

## 当前范围

- 接收 `heartbeat`、`telemetry`、`availability`、`state`、`events` 和 `acks` 主题。
- 使用 `boot_id + seq` 过滤重复或乱序的心跳和遥测消息。
- 保存节点、遥测、告警、命令和执行状态。
- 节点超过离线超时后标记为离线并产生告警；收到新消息后恢复在线。
- 下发带 `command_id`、有效期和 JSON payload 的命令，等待节点回执。
- 提供健康检查、节点列表、历史遥测、告警查询和命令 API。
- 提供三节点 MQTT 模拟器，便于在开发机上先验证 P1 闭环。

首页提供适配手机、平板和电脑的只读监控页面，显示节点状态、最新读数、活动告警和 MQTT 连接状态，每 10 秒刷新。孤立森林、设备控制页面、管理员登录和生产 MQTT ACL 尚未接入。部署到树莓派前应设置 MQTT 凭据和 API key。

## 运行

```powershell
python -m venv .venv
.\.venv\Scripts\Activate.ps1
pip install -e ".[dev]"
Copy-Item .env.example .env
python -m app.main
```

树莓派上使用同样的 Python 虚拟环境流程，服务入口为 `app.main:app`。数据库默认写入 `data/gateway.db`，应用会自动创建父目录和表。

模拟器需要另一个终端运行：

```powershell
python scripts/simulate_nodes.py
```

本机监控页面为 `http://127.0.0.1:8000/`，API 文档为 `/docs`，健康检查为 `/api/v1/health`。

## 局域网访问

服务默认监听 `0.0.0.0:8000`，树莓派和其他终端访问同一份页面与数据。页面通过相对路径请求 API，无需在手机或电脑上安装软件，也无需修改前端 IP。

1. 在树莓派的 `Gateway` 目录中启动 `python -m app.main`，或按 `deploy/README.md` 启用系统服务。
2. 在树莓派执行 `hostname -I`，找出与其他终端同一局域网的 IP，例如 `192.168.1.50`。
3. 在同一局域网的电脑、手机或平板浏览器打开 `http://192.168.1.50:8000/`（替换为实际 IP）。

`0.0.0.0` 是服务监听地址；浏览器使用树莓派实际 IP。若访问失败，先在树莓派打开本机页面，再检查服务状态、TCP 8000 防火墙规则，以及访客 Wi-Fi/客户端隔离。可在路由器为树莓派设置 DHCP 地址保留，避免重启后访问地址变化。当前只读页面及查询 API 对能连接该服务的局域网设备开放；控制 API 沿用 `ROOM_GATEWAY_API_KEY`。
