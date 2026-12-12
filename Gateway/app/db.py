import json
import sqlite3
from contextlib import contextmanager
from datetime import datetime, timezone
from pathlib import Path
from typing import Any


def utc_now() -> str:
    return datetime.now(timezone.utc).isoformat()


class Database:
    def __init__(self, path: Path):
        self.path = Path(path)
        self.path.parent.mkdir(parents=True, exist_ok=True)

    def connect(self) -> sqlite3.Connection:
        connection = sqlite3.connect(self.path, timeout=10)
        connection.row_factory = sqlite3.Row
        connection.execute("PRAGMA journal_mode=WAL")
        connection.execute("PRAGMA foreign_keys=ON")
        return connection

    @contextmanager
    def connection_scope(self):
        connection = self.connect()
        try:
            yield connection
        except Exception:
            connection.rollback()
            raise
        else:
            connection.commit()
        finally:
            connection.close()

    def initialize(self) -> None:
        with self.connection_scope() as connection:
            connection.executescript(
                """
                CREATE TABLE IF NOT EXISTS nodes (
                    node_id TEXT PRIMARY KEY,
                    room_name TEXT NOT NULL,
                    availability TEXT NOT NULL DEFAULT 'unknown',
                    last_seen_at TEXT,
                    last_boot_id INTEGER,
                    last_uptime_ms INTEGER,
                    last_message_type TEXT,
                    updated_at TEXT NOT NULL
                );
                CREATE TABLE IF NOT EXISTS message_cursors (
                    node_id TEXT NOT NULL,
                    message_type TEXT NOT NULL,
                    boot_id INTEGER NOT NULL,
                    last_seq INTEGER NOT NULL,
                    updated_at TEXT NOT NULL,
                    PRIMARY KEY (node_id, message_type),
                    FOREIGN KEY (node_id) REFERENCES nodes(node_id) ON DELETE CASCADE
                );
                CREATE TABLE IF NOT EXISTS telemetry (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    node_id TEXT NOT NULL,
                    received_at TEXT NOT NULL,
                    sampled_at TEXT,
                    boot_id INTEGER,
                    seq INTEGER,
                    temperature_c REAL,
                    humidity_percent REAL,
                    light REAL,
                    smoke REAL,
                    motion_active INTEGER,
                    door_open INTEGER,
                    validity_json TEXT NOT NULL DEFAULT '{}',
                    FOREIGN KEY (node_id) REFERENCES nodes(node_id) ON DELETE CASCADE
                );
                CREATE INDEX IF NOT EXISTS idx_telemetry_node_time
                    ON telemetry(node_id, received_at DESC);
                CREATE TABLE IF NOT EXISTS alarms (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    alarm_key TEXT NOT NULL UNIQUE,
                    node_id TEXT,
                    alarm_type TEXT NOT NULL,
                    severity TEXT NOT NULL,
                    status TEXT NOT NULL DEFAULT 'active',
                    message TEXT NOT NULL,
                    started_at TEXT NOT NULL,
                    recovered_at TEXT,
                    acknowledged_at TEXT,
                    metadata_json TEXT NOT NULL DEFAULT '{}',
                    FOREIGN KEY (node_id) REFERENCES nodes(node_id) ON DELETE SET NULL
                );
                CREATE INDEX IF NOT EXISTS idx_alarms_status_time
                    ON alarms(status, started_at DESC);
                CREATE TABLE IF NOT EXISTS commands (
                    command_id TEXT PRIMARY KEY,
                    node_id TEXT NOT NULL,
                    command_type TEXT NOT NULL,
                    payload_json TEXT NOT NULL,
                    issued_at TEXT NOT NULL,
                    expires_at TEXT NOT NULL,
                    status TEXT NOT NULL DEFAULT 'pending',
                    sent_at TEXT,
                    completed_at TEXT,
                    error TEXT,
                    FOREIGN KEY (node_id) REFERENCES nodes(node_id) ON DELETE CASCADE
                );
                CREATE TABLE IF NOT EXISTS device_states (
                    node_id TEXT NOT NULL,
                    relay_index INTEGER NOT NULL,
                    enabled INTEGER NOT NULL,
                    updated_at TEXT NOT NULL,
                    metadata_json TEXT NOT NULL DEFAULT '{}',
                    PRIMARY KEY (node_id, relay_index),
                    FOREIGN KEY (node_id) REFERENCES nodes(node_id) ON DELETE CASCADE
                );
                """
            )

    @staticmethod
    def _json(value: Any) -> str:
        return json.dumps(value, ensure_ascii=True, separators=(",", ":"))

    def upsert_node(
        self,
        node_id: str,
        *,
        room_name: str | None = None,
        availability: str | None = None,
        last_seen_at: str | None = None,
        boot_id: int | None = None,
        uptime_ms: int | None = None,
        message_type: str | None = None,
    ) -> None:
        now = utc_now()
        with self.connection_scope() as connection:
            row = connection.execute("SELECT node_id FROM nodes WHERE node_id=?", (node_id,)).fetchone()
            if row is None:
                connection.execute(
                    """
                    INSERT INTO nodes(node_id, room_name, availability, last_seen_at,
                                      last_boot_id, last_uptime_ms, last_message_type, updated_at)
                    VALUES (?, ?, ?, ?, ?, ?, ?, ?)
                    """,
                    (node_id, room_name or node_id, availability or "unknown", last_seen_at, boot_id, uptime_ms, message_type, now),
                )
                return

            updates = ["updated_at=?"]
            params: list[Any] = [now]
            for column, value in (
                ("room_name", room_name),
                ("availability", availability),
                ("last_seen_at", last_seen_at),
                ("last_boot_id", boot_id),
                ("last_uptime_ms", uptime_ms),
                ("last_message_type", message_type),
            ):
                if value is not None:
                    updates.append(f"{column}=?")
                    params.append(value)
            params.append(node_id)
            connection.execute(f"UPDATE nodes SET {', '.join(updates)} WHERE node_id=?", params)

    def accept_sequence(self, node_id: str, message_type: str, boot_id: int, seq: int) -> bool:
        now = utc_now()
        with self.connection_scope() as connection:
            row = connection.execute(
                "SELECT boot_id, last_seq FROM message_cursors WHERE node_id=? AND message_type=?",
                (node_id, message_type),
            ).fetchone()
            if row and row["boot_id"] == boot_id and seq <= row["last_seq"]:
                return False
            connection.execute(
                """
                INSERT INTO message_cursors(node_id, message_type, boot_id, last_seq, updated_at)
                VALUES (?, ?, ?, ?, ?)
                ON CONFLICT(node_id, message_type) DO UPDATE SET
                    boot_id=excluded.boot_id, last_seq=excluded.last_seq, updated_at=excluded.updated_at
                """,
                (node_id, message_type, boot_id, seq, now),
            )
            return True

    def insert_telemetry(self, node_id: str, payload: dict[str, Any], received_at: str) -> int:
        with self.connection_scope() as connection:
            cursor = connection.execute(
                """
                INSERT INTO telemetry(
                    node_id, received_at, sampled_at, boot_id, seq, temperature_c,
                    humidity_percent, light, smoke, motion_active, door_open, validity_json
                ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
                """,
                (
                    node_id,
                    received_at,
                    payload.get("sampled_at"),
                    payload.get("boot_id"),
                    payload.get("seq"),
                    payload.get("temperature_c"),
                    payload.get("humidity_percent"),
                    payload.get("light"),
                    payload.get("smoke"),
                    _bool_int(payload.get("motion_active")),
                    _bool_int(payload.get("door_open")),
                    self._json(payload.get("validity", {})),
                ),
            )
            return int(cursor.lastrowid)

    def list_nodes(self) -> list[dict[str, Any]]:
        with self.connection_scope() as connection:
            return [dict(row) for row in connection.execute("SELECT * FROM nodes ORDER BY node_id")]

    def list_telemetry(self, node_id: str, limit: int) -> list[dict[str, Any]]:
        with self.connection_scope() as connection:
            return [
                dict(row)
                for row in connection.execute(
                    "SELECT * FROM telemetry WHERE node_id=? ORDER BY received_at DESC LIMIT ?",
                    (node_id, limit),
                )
            ]

    def list_alarms(self, active_only: bool, limit: int) -> list[dict[str, Any]]:
        query = "SELECT * FROM alarms"
        params: list[Any] = []
        if active_only:
            query += " WHERE status='active'"
        query += " ORDER BY started_at DESC LIMIT ?"
        params.append(limit)
        with self.connection_scope() as connection:
            return [dict(row) for row in connection.execute(query, params)]

    def open_alarm(self, alarm_key: str, node_id: str | None, alarm_type: str, severity: str, message: str, metadata: dict[str, Any] | None = None) -> None:
        now = utc_now()
        with self.connection_scope() as connection:
            connection.execute(
                """
                INSERT INTO alarms(alarm_key, node_id, alarm_type, severity, status, message, started_at, metadata_json)
                VALUES (?, ?, ?, ?, 'active', ?, ?, ?)
                ON CONFLICT(alarm_key) DO UPDATE SET
                    status='active', recovered_at=NULL, message=excluded.message, metadata_json=excluded.metadata_json
                """,
                (alarm_key, node_id, alarm_type, severity, message, now, self._json(metadata or {})),
            )

    def recover_alarm(self, alarm_key: str) -> None:
        with self.connection_scope() as connection:
            connection.execute(
                "UPDATE alarms SET status='recovered', recovered_at=? WHERE alarm_key=? AND status='active'",
                (utc_now(), alarm_key),
            )

    def create_command(self, command: dict[str, Any]) -> None:
        with self.connection_scope() as connection:
            connection.execute(
                """
                INSERT INTO commands(command_id, node_id, command_type, payload_json, issued_at, expires_at, status)
                VALUES (?, ?, ?, ?, ?, ?, ?)
                """,
                (
                    command["command_id"], command["node_id"], command["command_type"],
                    self._json(command["payload"]), command["issued_at"], command["expires_at"], "pending",
                ),
            )

    def mark_command_sent(self, command_id: str) -> None:
        with self.connection_scope() as connection:
            connection.execute("UPDATE commands SET status='sent', sent_at=? WHERE command_id=?", (utc_now(), command_id))

    def update_command_ack(self, command_id: str, status: str, error: str | None = None) -> None:
        normalized = "succeeded" if status in {"succeeded", "success", "ok"} else "failed"
        with self.connection_scope() as connection:
            connection.execute(
                "UPDATE commands SET status=?, completed_at=?, error=? WHERE command_id=?",
                (normalized, utc_now(), error, command_id),
            )

    def get_command(self, command_id: str) -> dict[str, Any] | None:
        with self.connection_scope() as connection:
            row = connection.execute("SELECT * FROM commands WHERE command_id=?", (command_id,)).fetchone()
            return dict(row) if row else None

    def mark_stale_nodes(self, cutoff: str) -> list[str]:
        with self.connection_scope() as connection:
            rows = connection.execute(
                "SELECT node_id FROM nodes WHERE availability='online' AND (last_seen_at IS NULL OR last_seen_at < ?)",
                (cutoff,),
            ).fetchall()
            node_ids = [row["node_id"] for row in rows]
            connection.execute(
                "UPDATE nodes SET availability='offline', updated_at=? WHERE availability='online' AND (last_seen_at IS NULL OR last_seen_at < ?)",
                (utc_now(), cutoff),
            )
            return node_ids


def _bool_int(value: Any) -> int | None:
    if value is None:
        return None
    return int(bool(value))
