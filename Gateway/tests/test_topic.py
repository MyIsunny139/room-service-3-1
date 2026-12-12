from app.topic import parse_topic, topic_filter


def test_parse_supported_topic() -> None:
    assert parse_topic("home/v1/nodes/room-01/heartbeat").node_id == "room-01"
    assert parse_topic("home/v1/nodes/room-02/telemetry").kind == "telemetry"


def test_parse_rejects_unknown_topic() -> None:
    assert parse_topic("home/v1/nodes/room-01/commands") is None
    assert parse_topic("other/v1/nodes/room-01/heartbeat") is None


def test_topic_filter_covers_node_messages() -> None:
    assert topic_filter() == "home/v1/nodes/+/#"
