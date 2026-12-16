"""FastAPI integration tests for the SmartCity AI proof of concept."""
from fastapi.testclient import TestClient
import server


def test_complete_workflow(tmp_path, monkeypatch):
    monkeypatch.setattr(server, 'DB_PATH', tmp_path / 'test.db')
    server.init_db()
    c = TestClient(server.app)
    assert c.get('/api/health').json()['ok']
    assert c.get('/api/reports').json() == []
    sample = c.post('/api/reports', json={
        'title': 'Flooded drain on road',
        'description': 'Drain is blocked and flood water is high',
        'location': 'Test Street'
    })
    assert sample.status_code == 201
    ticket = sample.json()
    assert ticket['category'] == 'Stormwater'
    assert ticket['priority'] == 'High'
    ticket_id = ticket['id']
    same = c.post('/api/reports', json={'title':'Flood drain','description':'Drain blocked', 'location':'Test Street'})
    assert same.status_code == 201
    assert same.json()['duplicate_of'] == ticket_id
    assert c.post(f'/api/reports/{ticket_id}/verify',json={'note':'confirmed'}).status_code == 409
    assert c.post(f'/api/reports/{ticket_id}/assign',json={'technician':'Technician A'}).json()['status'] == 'Assigned'
    assert c.post(f'/api/reports/{ticket_id}/start').json()['status'] == 'In progress'
    done = c.post(f'/api/reports/{ticket_id}/complete',json={'note':'Cleared drain blockage'})
    assert done.status_code == 200
    assert done.json()['status'] == 'Awaiting verification'
    verified = c.post(f'/api/reports/{ticket_id}/verify',json={'note':'Supervisor inspected'}).json()
    assert verified['status'] == 'Resolved'
    assert verified['verified_at']
    events = c.get(f'/api/reports/{ticket_id}/history').json()
    assert [e['action'] for e in events] == ['Created','Assigned','Started','Completed','Verified']
    stats = c.get('/api/metrics').json()
    assert stats['total'] == 2 and stats['resolved'] == 1
    assert 'SC-' in c.get('/api/export.csv').text


def test_iot_and_demo(tmp_path, monkeypatch):
    monkeypatch.setattr(server, 'DB_PATH', tmp_path / 'iot.db')
    server.init_db()
    c = TestClient(server.app)
    sensor = c.post('/api/sensor',json={'type':'streetlight_fault','location':'Test Town','device_id':'ESP-02','value':1})
    assert sensor.status_code == 201
    assert sensor.json()['category'] == 'Electricity'
    assert sensor.json()['source'] == 'SIMULATED ESP32 remote'
    assert c.get('/api/reports').json()[0]['sensor_details']['device_id'] == 'ESP-02'
    assert c.post('/api/sensor',json={'type':'invalid','location':'Town'}).status_code == 422
    assert c.post('/api/demo/reset').status_code == 200
    assert c.post('/api/demo/seed').json()['total'] == 3
    assert c.get('/api/metrics').json()['total'] == 3


def test_ina226_telemetry_and_alert_transition(tmp_path, monkeypatch):
    monkeypatch.setattr(server, 'DB_PATH', tmp_path / 'telemetry.db')
    server.init_db()
    c = TestClient(server.app)
    baseline = dict(device_id='ESP32-INA226-01',voltage_v=5.0,current_a=0.05,power_w=0.25,shunt_ohms=0.1,simulated=False)
    a=c.post('/api/telemetry',json=baseline)
    assert a.status_code == 201
    assert a.json()['status'] == 'NORMAL'
    assert a.json()['report_id'] is None
    assert c.get('/api/telemetry/latest').json()['voltage_v'] == 5.0
    abnormal={**baseline,'current_a':0.29,'power_w':1.45}
    first=c.post('/api/telemetry',json=abnormal).json()
    assert first['status'] == 'HIGH_CURRENT'
    assert first['report_id']
    assert c.post('/api/telemetry',json=abnormal).json()['report_id'] is None
    assert len(c.get('/api/reports').json()) == 1
    c.post('/api/telemetry',json=baseline)
    assert c.post('/api/telemetry',json=abnormal).json()['report_id']
    assert len(c.get('/api/reports').json()) == 2

def test_remote_marked_simulated(tmp_path, monkeypatch):
    monkeypatch.setattr(server,'DB_PATH',tmp_path / 'remote.db')
    server.init_db()
    c=TestClient(server.app)
    r=c.post('/api/sensor',json={'type':'water_leak','location':'Fictional Demo Zone','device_id':'ESP32-REMOTE-02','simulated':True})
    assert r.status_code == 201
    assert r.json()['source'] == 'SIMULATED ESP32 remote'
    assert r.json()['sensor_details']['simulated'] is True


def test_water_level_alert_transition(tmp_path, monkeypatch):
    monkeypatch.setattr(server, 'DB_PATH', tmp_path / 'water.db')
    server.init_db()
    c = TestClient(server.app)
    payload = {'device_id':'ESP32-US-01','location':'Demo stormwater channel A',
               'distance_cm':18.0,'depth_cm':20.0,'demo_environment':True}
    r = c.post('/api/water-level',json=payload)
    assert r.status_code == 201 and r.json()['report_id'] is None
    payload['distance_cm'] = 5.0
    r = c.post('/api/water-level',json=payload)
    assert r.status_code == 201 and r.json()['level_pct'] == 75.0
    ticket = r.json()['report_id']; assert ticket
    assert c.post('/api/water-level',json=payload).json()['report_id'] is None
    assert c.get('/api/water-level/latest').json()['status'] == 'HIGH_LEVEL'
    assert len(c.get('/api/water-level/recent').json()) == 3
    payload['distance_cm'] = 16.0
    c.post('/api/water-level',json=payload)
    payload['distance_cm'] = 5.0
    assert c.post('/api/water-level',json=payload).json()['report_id']
    assert len(c.get('/api/reports').json()) == 2
