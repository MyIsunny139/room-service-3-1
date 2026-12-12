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

孤立森林、完整前端、管理员登录和生产 MQTT ACL 尚未接入。首期 API 适合局域网开发验证，部署到树莓派前应设置 MQTT 凭据和 API key。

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

API 默认地址为 `http://127.0.0.1:8000`，健康检查为 `/api/v1/health`。
