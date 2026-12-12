from dataclasses import dataclass


@dataclass(frozen=True)
class Topic:
    node_id: str
    kind: str


_PREFIX = "home/v1/nodes/"
_KINDS = {"telemetry", "heartbeat", "availability", "state", "events", "acks"}


def parse_topic(topic: str) -> Topic | None:
    if not topic.startswith(_PREFIX):
        return None
    parts = topic[len(_PREFIX) :].split("/")
    if len(parts) != 2 or not parts[0] or parts[1] not in _KINDS:
        return None
    return Topic(node_id=parts[0], kind=parts[1])


def topic_filter() -> str:
    return f"{_PREFIX}+/#"
