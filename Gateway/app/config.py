from functools import lru_cache
from pathlib import Path

from pydantic import AliasChoices, Field
from pydantic_settings import BaseSettings, SettingsConfigDict


class Settings(BaseSettings):
    model_config = SettingsConfigDict(
        env_file=".env",
        env_prefix="ROOM_GATEWAY_",
        extra="ignore",
    )

    mqtt_uri: str = "mqtt://127.0.0.1:1883"
    mqtt_username: str | None = None
    mqtt_password: str | None = None
    database_path: Path = Path("data/gateway.db")
    offline_timeout_seconds: int = Field(default=35, ge=5, le=86400)
    api_key: str | None = None
    bind_host: str = Field(default="0.0.0.0", validation_alias=AliasChoices("bind_host", "HOST"))
    bind_port: int = Field(default=8000, ge=1, le=65535, validation_alias=AliasChoices("bind_port", "PORT"))


@lru_cache(maxsize=1)
def get_settings() -> Settings:
    return Settings()
