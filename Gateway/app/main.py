import logging
from contextlib import asynccontextmanager
from pathlib import Path

import uvicorn
from fastapi import FastAPI
from fastapi.responses import FileResponse

from .api import router
from .config import get_settings
from .db import Database
from .service import GatewayService

logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(name)s: %(message)s")


@asynccontextmanager
async def lifespan(app: FastAPI):
    settings = get_settings()
    database = Database(settings.database_path)
    gateway = GatewayService(database, settings)
    app.state.settings = settings
    app.state.gateway = gateway
    await gateway.start()
    try:
        yield
    finally:
        await gateway.stop()


app = FastAPI(title="Room-service Gateway", version="0.1.0", lifespan=lifespan)
app.include_router(router)


@app.get("/", include_in_schema=False)
def dashboard() -> FileResponse:
    return FileResponse(Path(__file__).with_name("dashboard.html"), media_type="text/html")


if __name__ == "__main__":
    settings = get_settings()
    uvicorn.run(app, host=settings.bind_host, port=settings.bind_port)
