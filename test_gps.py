from fastapi.testclient import TestClient
import server

def test_citizen_gps_persist_and_sensor_integrity(tmp_path, monkeypatch):
    monkeypatch.setattr(server,'DB_PATH', tmp_path/'gps.db')
    server.init_db()
    client=TestClient(server.app)
    report = client.post('/api/reports',json={
        'title':'Burst pipe on footpath',
        'description':'Water flowing from pipe',
        'location':'Willows, Bloemfontein',
        'latitude':-29.1212345,'longitude':26.2059872,'accuracy_m':12.4})
    assert report.status_code == 201, report.text
    r=report.json()
    assert r['source']=='Citizen'
    assert r['sensor_details']['gps']['lat']==round(-29.1212345,6)
    assert r['sensor_details']['gps']['lng']==26.205987
    assert r['sensor_details']['gps']['source']=='citizen_consent'
    assert client.get('/api/reports').json()[0]['sensor_details']['gps']['accuracy_m']==12.4
    assert client.post('/api/reports',json={
        'title':'Broken light','description':'Dark in street','location':'Universitas'}).json()['sensor_details'] is None
    missing_pair=client.post('/api/reports',json={
        'title':'Broken light','description':'Dark in street','location':'Universitas','latitude':-29.0})
    assert missing_pair.status_code==422
    invalid=client.post('/api/reports',json={
        'title':'Broken light','description':'Dark in street','location':'Universitas','latitude':-91,'longitude':26})
    assert invalid.status_code==422
    sensor=client.post('/api/sensor',json={'type':'water_leak','location':'Willows','device_id':'ESP32-02','simulated':True})
    assert sensor.status_code==201
    assert sensor.json()['source']=='SIMULATED ESP32 remote'
