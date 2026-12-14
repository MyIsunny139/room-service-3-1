from fastapi.testclient import TestClient

from app.main import app


def test_dashboard_is_served_at_root() -> None:
    response = TestClient(app).get("/")

    assert response.status_code == 200
    assert "text/html" in response.headers["content-type"]
    assert "房间环境监控" in response.text
    assert "/api/v1/nodes" in response.text
