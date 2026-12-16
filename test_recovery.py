from fastapi.testclient import TestClient
import server

def test_split_portal_and_privacy(tmp_path, monkeypatch):
    monkeypatch.setattr(server, "DB_PATH", tmp_path / "portal.db")
    server.init_db()
    c = TestClient(server.app)
    assert c.get("/admin").status_code == 200
    assert c.get("/citizen").status_code == 200
    response = c.post("/api/citizen/reports", json={"title":"Water leak","description":"Water leak in demo street","location":"Fictional area","latitude":-29.1,"longitude":26.2})
    assert response.status_code == 201
    assert set(response.json()) == {"id","status"}
    ticket = response.json()["id"]
    public = c.get(f"/api/citizen/status/{ticket}").json()
    assert set(public) == {"id","status","category","created_at"}
    assert c.get("/api/citizen/status/invalid").status_code == 404

def test_reset_clears_water_and_rearms(tmp_path, monkeypatch):
    monkeypatch.setattr(server, "DB_PATH", tmp_path / "reset.db")
    server.init_db()
    c = TestClient(server.app)
    p = {"device_id":"DEMO-01","location":"Fictional model","depth_cm":20,"distance_cm":5}
    assert c.post("/api/water-level", json=p).json()["report_id"]
    assert c.post("/api/demo/reset").status_code == 200
    assert c.get("/api/water-level/latest").json() is None
    assert c.post("/api/water-level", json=p).json()["report_id"]

def test_device_key_and_invalid_inputs(tmp_path, monkeypatch):
    monkeypatch.setattr(server,"DB_PATH",tmp_path/"key.db")
    monkeypatch.setattr(server,"DEVICE_KEY","test-only")
    server.init_db()
    c=TestClient(server.app)
    p={"type":"water_leak","location":"Fictional demo"}
    assert c.post("/api/sensor",json=p).status_code == 401
    assert c.post("/api/sensor",json=p,headers={"X-Device-Key":"test-only"}).status_code == 201
    assert c.post("/api/sensor",json={**p,"simulated":False},headers={"X-Device-Key":"test-only"}).status_code == 422

def test_csv_formula_escaping(tmp_path, monkeypatch):
    monkeypatch.setattr(server,"DB_PATH",tmp_path/"csv.db")
    server.init_db()
    c=TestClient(server.app)
    c.post("/api/reports",json={"title":"=SUM(1+1)","description":"Demo text","location":"Demo location"})
    assert "'=SUM(1+1)" in c.get("/api/export.csv").text
