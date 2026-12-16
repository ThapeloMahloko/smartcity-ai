"""Optional API smoke test. ALL injected telemetry is explicitly labelled SIMULATED."""
from urllib.request import Request, urlopen
from urllib.error import HTTPError
import json
import os
ROOT=os.getenv('SMARTCITY_URL','http://127.0.0.1:8000')
KEY=os.getenv('SMARTCITY_DEVICE_KEY','')
headers={'Content-Type':'application/json'}
if KEY: headers['X-Device-Key']=KEY
messages=[
    ('/api/telemetry',{'device_id':'SIMULATED-INA226-TEST','voltage_v':5.0,'current_a':0.05,'power_w':0.25,'shunt_ohms':0.1,'simulated':True}),
    ('/api/sensor',{'type':'drain_risk','location':'Fictional Demo Drain A','device_id':'ESP32-REMOTE-TEST','simulated':True}),
]
for path,payload in messages:
    request=Request(ROOT+path,method='POST',data=json.dumps(payload).encode(),headers=headers)
    try:
        with urlopen(request,timeout=5) as r:
            print(path,r.status,r.read().decode()[:300])
    except HTTPError as e:
        print(path,e.code,e.read().decode()[:300]);raise
