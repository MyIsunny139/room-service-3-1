from typing import Any

from fastapi import APIRouter, Depends, Header, HTTPException, Query, Request, status
from pydantic import BaseModel, Field

from .service import GatewayService

router = APIRouter(prefix="/api/v1")


class CommandRequest(BaseModel):
    node_id: str = Field(min_length=1, max_length=64, pattern=r"^[A-Za-z0-9_-]+$")
    command_type: str = Field(min_length=1, max_length=64, pattern=r"^[A-Za-z0-9_.-]+$")
    payload: dict[str, Any] = Field(default_factory=dict)
    expires_in_seconds: int = Field(default=30, ge=1, le=3600)


def service_from_request(request: Request) -> GatewayService:
    return request.app.state.gateway


def require_api_key(request: Request, x_api_key: str | None = Header(default=None)) -> None:
    expected = request.app.state.settings.api_key
    if expected and x_api_key != expected:
        raise HTTPException(status_code=status.HTTP_401_UNAUTHORIZED, detail="invalid API key")


@router.get("/health")
def health(request: Request) -> dict[str, Any]:
    service = service_from_request(request)
    return {"status": "ok", "mqtt_connected": service.mqtt.connected}


@router.get("/nodes")
def nodes(service: GatewayService = Depends(service_from_request)) -> list[dict[str, Any]]:
    return service.database.list_nodes()


@router.get("/nodes/{node_id}/telemetry")
def telemetry(node_id: str, limit: int = Query(default=100, ge=1, le=1000), service: GatewayService = Depends(service_from_request)) -> list[dict[str, Any]]:
    return service.database.list_telemetry(node_id, limit)


@router.get("/alarms")
def alarms(active_only: bool = False, limit: int = Query(default=100, ge=1, le=1000), service: GatewayService = Depends(service_from_request)) -> list[dict[str, Any]]:
    return service.database.list_alarms(active_only, limit)


@router.post("/commands", dependencies=[Depends(require_api_key)])
def create_command(command: CommandRequest, service: GatewayService = Depends(service_from_request)) -> dict[str, Any]:
    if not service.mqtt.connected:
        raise HTTPException(status_code=503, detail="MQTT broker is not connected")
    return service.create_command(command.node_id, command.command_type, command.payload, command.expires_in_seconds)


@router.get("/commands/{command_id}")
def get_command(command_id: str, service: GatewayService = Depends(service_from_request)) -> dict[str, Any]:
    command = service.database.get_command(command_id)
    if command is None:
        raise HTTPException(status_code=404, detail="command not found")
    return command
