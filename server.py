"""SmartCity AI proof-of-concept API: local SQLite + FastAPI. No cloud keys required."""
from __future__ import annotations

import base64
import csv
import io
import json
import os
import re
import sqlite3
import uuid
from contextlib import contextmanager
from datetime import datetime, timezone
from pathlib import Path
from typing import Literal, Optional

from fastapi import FastAPI, HTTPException, Header
from fastapi.responses import FileResponse, StreamingResponse
from pydantic import BaseModel, Field

BASE = Path(__file__).parent
DB_PATH = Path(os.environ.get('SMARTCITY_DB_PATH', BASE / 'smartcity.db'))
app = FastAPI(title='SmartCity AI Demo API', version='0.3.0')
DEVICE_KEY = os.environ.get('SMARTCITY_DEVICE_KEY', '')  # Empty = trusted-LAN demo only


def now():
    return datetime.now(timezone.utc).isoformat()


@contextmanager
def conn():
    DB_PATH.parent.mkdir(parents=True, exist_ok=True)
    db = sqlite3.connect(DB_PATH)
    db.row_factory = sqlite3.Row
    try:
        yield db
        db.commit()
    finally:
        db.close()


def init_db():
    with conn() as db:
        db.execute('''CREATE TABLE IF NOT EXISTS reports (
          id TEXT PRIMARY KEY, title TEXT NOT NULL, description TEXT NOT NULL,
          location TEXT NOT NULL, category TEXT NOT NULL, priority TEXT NOT NULL,
          reason TEXT NOT NULL, source TEXT NOT NULL, status TEXT NOT NULL,
          assigned_to TEXT, created_at TEXT NOT NULL, started_at TEXT,
          accumulated_seconds INTEGER NOT NULL DEFAULT 0, completed_at TEXT,
          verified_at TEXT, verification_note TEXT, before_photo TEXT, after_photo TEXT,
          sensor_details TEXT, duplicate_of TEXT)''')
        db.execute('''CREATE TABLE IF NOT EXISTS events (
          id INTEGER PRIMARY KEY AUTOINCREMENT, report_id TEXT NOT NULL,
          created_at TEXT NOT NULL, actor TEXT NOT NULL, action TEXT NOT NULL,
          details TEXT NOT NULL)''')
        db.execute('''CREATE TABLE IF NOT EXISTS telemetry (
          id INTEGER PRIMARY KEY AUTOINCREMENT, device_id TEXT NOT NULL,
          voltage_v REAL NOT NULL, current_a REAL NOT NULL, power_w REAL NOT NULL,
          shunt_ohms REAL NOT NULL, measured_at TEXT NOT NULL,
          status TEXT NOT NULL, simulated INTEGER NOT NULL DEFAULT 0)''')
        db.execute('''CREATE TABLE IF NOT EXISTS water_level_readings (
          id INTEGER PRIMARY KEY AUTOINCREMENT, device_id TEXT NOT NULL,
          location TEXT NOT NULL, distance_cm REAL NOT NULL, depth_cm REAL NOT NULL,
          level_pct REAL NOT NULL, status TEXT NOT NULL, measured_at TEXT NOT NULL,
          demo_environment INTEGER NOT NULL DEFAULT 1)''')
        db.execute('''CREATE TABLE IF NOT EXISTS water_level_states (
          device_id TEXT PRIMARY KEY, high_alert_active INTEGER NOT NULL DEFAULT 0)''')
        db.execute('''CREATE TABLE IF NOT EXISTS device_states (
          device_id TEXT PRIMARY KEY, last_status TEXT NOT NULL,
          last_alert_at TEXT)''')


init_db()


def row_to_obj(row):
    d = dict(row)
    d['sensor_details'] = json.loads(d['sensor_details']) if d.get('sensor_details') else None
    return d


def all_reports():
    with conn() as db:
        return [row_to_obj(r) for r in db.execute('SELECT * FROM reports ORDER BY created_at DESC').fetchall()]


def get_report(report_id):
    with conn() as db:
        r = db.execute('SELECT * FROM reports WHERE id=?', (report_id,)).fetchone()
    if r is None:
        raise HTTPException(404, 'Ticket not found')
    return row_to_obj(r)


def event(db, ticket, actor, action, details=''):
    db.execute('INSERT INTO events(report_id,created_at,actor,action,details) VALUES (?,?,?,?,?)',
               (ticket, now(), actor, action, details))


# This is a transparent rule engine, not a trained AI model.
KEYWORDS = {
    'Electricity': ['streetlight', 'street light', 'electric', 'power', 'transformer', 'cable', 'outage', 'substation', 'light pole'],
    'Stormwater': ['drain', 'flood', 'stormwater', 'blocked gutter', 'underpass', 'overflow'],
    'Water': ['water leak', 'pipe', 'tap', 'burst', 'water supply', 'sewage'],
    'Roads': ['pothole', 'road', 'traffic sign', 'traffic light', 'pavement'],
    'Waste': ['dump', 'rubbish', 'waste', 'bin', 'litter'],
}
HIGH = ['live wire', 'exposed cable', 'sparking', 'shock', 'flood', 'blocked underpass', 'burst main', 'danger', 'emergency']


def triage(title: str, description: str, location: str, existing: list):
    t = (title + ' ' + description).lower()
    scores = {k: sum(1 for word in v if word in t) for k, v in KEYWORDS.items()}
    category = max(scores, key=scores.get) if max(scores.values()) else 'General'
    priority = 'High' if any(word in t for word in HIGH) else ('Medium' if category != 'General' else 'Low')
    duplicate = None
    for r in existing:
        if r['status'] == 'Resolved' or r['category'] != category:
            continue
        if location.strip().lower() == r['location'].strip().lower() and location.strip():
            duplicate = r['id']
            break
    reason = f'Rule-based triage: {category} keywords; {priority.lower()} urgency.'
    if duplicate:
        reason += ' Possible same-location existing ticket; supervisor review required.'
    return category, priority, reason, duplicate


def make_report(title, description, location, source='Citizen', before_photo=None, sensor_details=None):
    title = title.strip()
    description = description.strip()
    location = location.strip()
    if not title or not description or not location:
        raise HTTPException(422, 'Title, description, and location required')
    existing = all_reports()
    category, priority, reason, duplicate = triage(title, description, location, existing)
    report_id = 'SC-' + uuid.uuid4().hex[:7].upper()
    data = dict(id=report_id, title=title, description=description, location=location,
                category=category, priority=priority, reason=reason, source=source, status='New',
                assigned_to=None, created_at=now(), started_at=None, accumulated_seconds=0,
                completed_at=None, verified_at=None, verification_note=None, before_photo=before_photo,
                after_photo=None, sensor_details=json.dumps(sensor_details) if sensor_details else None,
                duplicate_of=duplicate)
    with conn() as db:
        db.execute('''INSERT INTO reports
          (id,title,description,location,category,priority,reason,source,status,
           assigned_to,created_at,started_at,accumulated_seconds,completed_at,
           verified_at,verification_note,before_photo,after_photo,sensor_details,duplicate_of)
          VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)''', tuple(data.values()))
        event(db, report_id, source, 'Created', reason)
    return get_report(report_id)


def validate_photo(data):
    if data is None or data == '':
        return None
    if len(data) > 2_000_000:
        raise HTTPException(413, 'Photo too large for demo (max ~1.5 MB)')
    if not re.match(r'^data:image/(jpeg|png|webp);base64,[A-Za-z0-9+/=]+$', data):
        raise HTTPException(422, 'Only base64 JPEG/PNG/WebP photos accepted')
    try:
        base64.b64decode(data.split(',',1)[1], validate=True)
    except Exception:
        raise HTTPException(422, 'Invalid photo data')
    return data


class NewReport(BaseModel):
    title: str = Field(min_length=3, max_length=150)
    description: str = Field(min_length=3, max_length=1500)
    location: str = Field(min_length=3, max_length=200)
    before_photo: Optional[str] = None
    # GPS is optional and only submitted with the resident's explicit choice.
    latitude: Optional[float] = Field(default=None, ge=-90, le=90)
    longitude: Optional[float] = Field(default=None, ge=-180, le=180)
    accuracy_m: Optional[float] = Field(default=None, ge=0, le=100000)

class Assign(BaseModel):
    technician: str = Field(min_length=2, max_length=90)

class Complete(BaseModel):
    note: str = Field(min_length=3, max_length=1000)
    after_photo: Optional[str] = None

class Verify(BaseModel):
    note: str = Field(min_length=3, max_length=1000)

class SensorEvent(BaseModel):
    type: Literal['drain_risk','streetlight_fault','water_leak']
    location: str = Field(min_length=3, max_length=200)
    value: float = Field(default=1.0)
    device_id: str = Field(default='ESP32-DEMO', max_length=60)
    simulated: Literal[True] = True


@app.get('/')
def homepage():
    return FileResponse(BASE / 'index.html')


@app.get('/api/health')
def health():
    return {'ok': True, 'system': 'SmartCity AI MVP', 'mode': 'local'}


@app.get('/api/reports')
def reports():
    return all_reports()


@app.post('/api/reports', status_code=201)
def create_report(r: NewReport):
    # SMARTCITY_CITIZEN_GPS_V1: Store GPS against this incident, never as a live tracking stream.
    if (r.latitude is None) != (r.longitude is None):
        raise HTTPException(422, 'Latitude and longitude must be supplied together')
    gps_data = None
    if r.latitude is not None:
        gps_data = {'gps': {'lat': round(r.latitude, 6), 'lng': round(r.longitude, 6),
                            'accuracy_m': r.accuracy_m, 'source': 'citizen_consent',
                            'submitted_at': now()}}
    return make_report(r.title, r.description, r.location,
                       before_photo=validate_photo(r.before_photo), sensor_details=gps_data)



# SMARTCITY_SPLIT_PORTALS_V1 — demonstration UI routes, NOT admin authentication.
@app.get('/admin')
def administration_home():
    return FileResponse(BASE / 'index.html')

@app.get('/citizen')
def community_home():
    return FileResponse(BASE / 'citizen.html')

@app.get('/api/citizen/status/{report_id}')
def citizen_report_status(report_id: str):
    # The ticket reference must be kept by the reporter. No photos, GPS or notes leak here.
    if not re.fullmatch(r'SC-[A-F0-9]{7}', report_id.upper()):
        raise HTTPException(404, 'Report not found')
    r = get_report(report_id.upper())
    return {'id': r['id'], 'status': r['status'], 'category': r['category'],
            'created_at': r['created_at']}

@app.post('/api/citizen/reports', status_code=201)
def citizen_submit(r: NewReport):
    ticket = create_report(r)
    # The public response must not contain private location or uploaded photo data.
    return {'id': ticket['id'], 'status': ticket['status']}


@app.post('/api/reports/{report_id}/assign')
def assign_report(report_id: str, a: Assign):
    r = get_report(report_id)
    if r['status'] != 'New':
        raise HTTPException(409, 'Can only assign new tickets')
    with conn() as db:
        db.execute('UPDATE reports SET assigned_to=?,status=? WHERE id=?', (a.technician.strip(), 'Assigned', report_id))
        event(db, report_id, 'Dispatcher', 'Assigned', a.technician.strip())
    return get_report(report_id)


@app.post('/api/reports/{report_id}/start')
def start_job(report_id: str):
    r = get_report(report_id)
    if r['status'] != 'Assigned':
        raise HTTPException(409, 'Assign a new ticket before starting it')
    with conn() as db:
        db.execute('UPDATE reports SET started_at=?,status=? WHERE id=?', (now(), 'In progress', report_id))
        event(db, report_id, r['assigned_to'], 'Started', 'Time tracking started')
    return get_report(report_id)


@app.post('/api/reports/{report_id}/complete')
def complete_job(report_id: str, c: Complete):
    r = get_report(report_id)
    if r['status'] != 'In progress' or not r['started_at']:
        raise HTTPException(409, 'Job must be in progress')
    total = r['accumulated_seconds'] + max(0, round((datetime.now(timezone.utc) - datetime.fromisoformat(r['started_at'])).total_seconds()))
    image = validate_photo(c.after_photo)
    with conn() as db:
        db.execute('''UPDATE reports SET accumulated_seconds=?,started_at=NULL,
          status=?,completed_at=?,verification_note=?,after_photo=? WHERE id=?''',
                   (total, 'Awaiting verification', now(), c.note.strip(), image, report_id))
        event(db, report_id, r['assigned_to'], 'Completed', c.note.strip())
    return get_report(report_id)


@app.post('/api/reports/{report_id}/verify')
def verify_job(report_id: str, v: Verify):
    r = get_report(report_id)
    if r['status'] != 'Awaiting verification':
        raise HTTPException(409, 'Only completed tickets can be verified')
    with conn() as db:
        db.execute('UPDATE reports SET status=?,verified_at=?,verification_note=? WHERE id=?',
                   ('Resolved', now(), v.note.strip(), report_id))
        event(db, report_id, 'Supervisor', 'Verified', v.note.strip())
    return get_report(report_id)


SENSOR_META = {
    'drain_risk': ('Possible stormwater overflow', 'Drain-level sensor flagged an elevated level; inspect drainage before flooding.'),
    'streetlight_fault': ('Streetlight electrical fault', 'Electrical monitoring node reports a simulated streetlight fault.'),
    'water_leak': ('Possible water pipe leak', 'Water sensor reports an abnormal leak indicator.'),
}


def check_device_key(key: Optional[str]):
    if DEVICE_KEY and key != DEVICE_KEY:
        raise HTTPException(401, 'Invalid device key')


class TelemetryIn(BaseModel):
    device_id: str = Field(min_length=3, max_length=60)
    voltage_v: float = Field(ge=0, le=36)
    current_a: float = Field(ge=-8, le=8)
    power_w: float = Field(ge=-300, le=300)
    shunt_ohms: float = Field(gt=0, le=1)
    simulated: bool = False


@app.post('/api/telemetry', status_code=201)
def post_telemetry(t: TelemetryIn, x_device_key: Optional[str] = Header(default=None)):
    """Persist real INA226 readings. Alert thresholds assume a 5V low-current DEMO load."""
    check_device_key(x_device_key)
    low_limit = float(os.environ.get('SMARTCITY_DEMO_LOW_V', '4.2'))
    high_limit = float(os.environ.get('SMARTCITY_DEMO_HIGH_I', '0.20'))
    status = ('LOW_VOLTAGE' if t.voltage_v < low_limit else
              'HIGH_CURRENT' if abs(t.current_a) > high_limit else 'NORMAL')
    measured_at = now()
    alert_report = None
    with conn() as db:
        db.execute('''INSERT INTO telemetry (device_id,voltage_v,current_a,power_w,shunt_ohms,measured_at,status,simulated)
                      VALUES (?,?,?,?,?,?,?,?)''', (t.device_id,t.voltage_v,t.current_a,
                                                     t.power_w,t.shunt_ohms,measured_at,status,int(t.simulated)))
        prev = db.execute('SELECT last_status FROM device_states WHERE device_id=?', (t.device_id,)).fetchone()
        new_alert = status != 'NORMAL' and (prev is None or prev['last_status'] != status)
        db.execute('''INSERT INTO device_states(device_id,last_status,last_alert_at) VALUES (?,?,?)
                      ON CONFLICT(device_id) DO UPDATE SET last_status=excluded.last_status,
                        last_alert_at=CASE WHEN ? THEN excluded.last_alert_at ELSE device_states.last_alert_at END''',
                   (t.device_id,status,measured_at if new_alert else None,int(new_alert)))
    if new_alert:
        # Device location is deliberately a fictional demo label, not a real municipality asset.
        kind = 'low-voltage' if status == 'LOW_VOLTAGE' else 'high-current'
        alert_report = make_report(
            f'Electrical monitoring: {kind} alert',
            f'INA226 measured {t.voltage_v:.2f} V and {t.current_a*1000:.1f} mA. '
            'Investigate possible abnormal DC load behaviour; this is not a confirmed fault.',
            f'Demo asset ({t.device_id})',
            source='SIMULATED electrical alert' if t.simulated else 'INA226 threshold alert',
            sensor_details={**t.model_dump(), 'status':status, 'thresholds_demo_only':True})
    return {'ok':True,'device_id':t.device_id,'measured_at':measured_at,
            'status':status,'report_id':alert_report['id'] if alert_report else None}


@app.get('/api/telemetry')
def get_telemetry(limit: int = 15):
    limit=max(1,min(limit,100))
    with conn() as db:
        return [dict(x) for x in db.execute('SELECT * FROM telemetry ORDER BY id DESC LIMIT ?', (limit,)).fetchall()]


@app.get('/api/telemetry/latest')
def latest_telemetry():
    xs = get_telemetry(1)
    return xs[0] if xs else None


@app.post('/api/sensor', status_code=201)
def sensor_event(s: SensorEvent, x_device_key: Optional[str] = Header(default=None)):
    check_device_key(x_device_key)
    title, description = SENSOR_META[s.type]
    return make_report(title, description, s.location,
                       source='SIMULATED ESP32 remote' if s.simulated else 'IoT sensor',
                       sensor_details=s.model_dump())


class WaterLevelIn(BaseModel):
    device_id: str = Field(min_length=3, max_length=60)
    location: str = Field(min_length=3, max_length=200)
    distance_cm: float = Field(ge=2, le=400)
    depth_cm: float = Field(ge=5, le=400)
    demo_environment: bool = True


@app.post('/api/water-level', status_code=201)
def post_water_level(s: WaterLevelIn, x_device_key: Optional[str] = Header(default=None)):
    '''Save real ultrasonic distance measurements from a simulated stormwater model.
    Issue one incident on crossing 70%; rearm only after falling below 60%.
    '''
    check_device_key(x_device_key)
    level_pct = round(max(0.0, min(100.0, (s.depth_cm - s.distance_cm) * 100.0 / s.depth_cm)), 1)
    status = 'HIGH_LEVEL' if level_pct >= 70 else ('NORMAL' if level_pct < 60 else 'WATCH')
    measured_at = now()
    alert = False
    with conn() as db:
        previous = db.execute('SELECT high_alert_active FROM water_level_states WHERE device_id=?',
                              (s.device_id,)).fetchone()
        active = bool(previous['high_alert_active']) if previous else False
        if level_pct >= 70 and not active:
            alert, active = True, True
        elif level_pct < 60:
            active = False
        db.execute('''INSERT INTO water_level_states (device_id,high_alert_active)
                      VALUES (?,?) ON CONFLICT(device_id) DO UPDATE SET
                      high_alert_active=excluded.high_alert_active''', (s.device_id, int(active)))
        db.execute('''INSERT INTO water_level_readings
                      (device_id,location,distance_cm,depth_cm,level_pct,status,measured_at,demo_environment)
                      VALUES (?,?,?,?,?,?,?,?)''',
                   (s.device_id,s.location,s.distance_cm,s.depth_cm,level_pct,status,
                    measured_at,int(s.demo_environment)))
    report = None
    if alert:
        report = make_report(
            'Stormwater model: high water level detected',
            f'Flood-risk demonstration: physical ultrasonic sensor measured {s.distance_cm:.1f} cm '
            f'from the water surface ({level_pct:.1f}% model fill). Review drainage maintenance. '
            'This is a simulated infrastructure scenario, not a real municipal flood warning.',
            s.location,
            source='ESP32 ultrasonic (model demo)',
            sensor_details={**s.model_dump(), 'level_pct':level_pct,'status':status,
                            'measured_at':measured_at})
    return {'ok':True,'status':status,'level_pct':level_pct,
            'measured_at':measured_at,'report_id':report['id'] if report else None}


@app.get('/api/water-level/latest')
def latest_water_level():
    with conn() as db:
        r = db.execute('SELECT * FROM water_level_readings ORDER BY id DESC LIMIT 1').fetchone()
    return dict(r) if r else None


@app.get('/api/water-level/recent')
def water_level_recent(limit: int = 12):
    limit=max(1,min(limit,50))
    with conn() as db:
        return [dict(r) for r in db.execute(
          'SELECT * FROM water_level_readings ORDER BY id DESC LIMIT ?', (limit,)).fetchall()]


@app.get('/api/reports/{report_id}/history')
def history(report_id: str):
    get_report(report_id)
    with conn() as db:
        return [dict(r) for r in db.execute('SELECT created_at,actor,action,details FROM events WHERE report_id=? ORDER BY id', (report_id,))]


@app.get('/api/metrics')
def metrics():
    rs = all_reports()
    return dict(total=len(rs), open=sum(r['status'] != 'Resolved' for r in rs),
                resolved=sum(r['status'] == 'Resolved' for r in rs),
                urgent=sum(r['priority'] == 'High' and r['status'] != 'Resolved' for r in rs),
                allocated_seconds=sum(r['accumulated_seconds'] for r in rs),
                awaiting=sum(r['status'] == 'Awaiting verification' for r in rs))


@app.post('/api/demo/seed')
def seed():
    if all_reports():
        return {'message': 'Demo contains reports; reset to reseed', 'total': len(all_reports())}
    make_report('Pothole near main road', 'Large pothole causing vehicles to swerve', 'Bloemfontein CBD')
    make_report('Streetlight out', 'Streetlight has been off for several nights', 'Universitas')
    make_report('Blocked stormwater drain', 'Drain blocked and water is rising near the road', 'Fort Road underpass')
    return {'message': '3 fictional demo reports created', 'total': len(all_reports())}


@app.post('/api/demo/reset')
def reset():
    with conn() as db:
        db.execute('DELETE FROM events')
        db.execute('DELETE FROM reports')
        db.execute('DELETE FROM telemetry')
        db.execute('DELETE FROM device_states')
        db.execute('DELETE FROM water_level_readings')
        db.execute('DELETE FROM water_level_states')
    return {'message': 'All local demo data deleted'}


@app.get('/api/export.csv')
def export_csv():
    rs = all_reports()
    output = io.StringIO()
    fields = ['id','title','location','category','priority','source','status','assigned_to','created_at','accumulated_seconds','completed_at','verified_at']
    writer = csv.DictWriter(output, fieldnames=fields)
    writer.writeheader()
    def csv_cell(value):
        if isinstance(value, str) and value.lstrip().startswith(('=', '+', '-', '@')):
            return chr(39) + value
        return value
    writer.writerows([{f:csv_cell(r.get(f)) for f in fields} for r in rs])
    output.seek(0)
    return StreamingResponse(iter([output.getvalue()]), media_type='text/csv',
                             headers={'Content-Disposition':'attachment; filename="smartcity_jobs.csv"'})


if __name__ == '__main__':
    import uvicorn
    uvicorn.run('server:app', host='127.0.0.1', port=8000, reload=False)
