from pathlib import Path

from app.db import Database


def test_sequence_deduplication(tmp_path: Path) -> None:
    database = Database(tmp_path / "gateway.db")
    database.initialize()
    database.upsert_node("room-01")

    assert database.accept_sequence("room-01", "heartbeat", 7, 1)
    assert not database.accept_sequence("room-01", "heartbeat", 7, 1)
    assert not database.accept_sequence("room-01", "heartbeat", 7, 0)
    assert database.accept_sequence("room-01", "heartbeat", 8, 0)
