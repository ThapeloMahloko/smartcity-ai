# SmartCity AI — municipal incident management & IoT
**October 2026 CUT / MICT SETA Hackathon · Sigma Infinity Technologies**

A restored portfolio proof of concept that connects citizen reports and embedded-device events to maintenance work orders. It was assembled from the original hackathon backups, including the Raspberry Pi gateway, live dashboard, GPS and split-portal updates. The recovered team pitch credits Thapelo Mahloko, Stephen Makhobalo and Motsumi Tholoana.

> Demonstration only: no live municipal systems, real municipal incidents or industrial equipment control. "AI" refers to the original project name; the current triage uses explainable keyword rules, not a trained AI model.

## Architecture

```mermaid
flowchart LR
  Citizen[Citizen report / optional GPS] --> API[FastAPI on Raspberry Pi 3]
  ESP[ESP32 / ESP8266 demo devices] -->|HTTP JSON| API
  API --> DB[(SQLite)]
  API --> Dashboard[Supervisor dashboard & map]
  Dashboard --> Work[Assign / Start / Complete / Verify]
  Work --> API
  API --> CSV[History & CSV export]
```

## What is included
- Responsive admin operations dashboard and separate citizen reporting/status portal.
- SQLite persistence; keyword-based categorisation, prioritisation and possible duplicate detection.
- Maintenance work-order state machine, job time tracking, evidence photos, verification, event history and CSV export.
- Two-second incident polling; approximate Bloemfontein demo map with an offline-friendly grid and OpenStreetMap basemap when available.
- ESP32 simulated fault events, ultrasonic model water-level data with threshold hysteresis, and optional INA226 low-voltage lab telemetry.
- Original remote, pushbutton, water-level and alarm firmware variants, with configuration placeholders.

## Run locally
Requires Python 3.10+ (use a current Raspberry Pi OS release). No cloud API key is required.

```bash
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
./start_pi.sh
```

Windows: activate the venv using `.venv\Scripts\activate` and run `python -m uvicorn server:app --host 127.0.0.1 --port 8000`.

- Operations dashboard: http://127.0.0.1:8000/admin
- Citizen portal: http://127.0.0.1:8000/citizen
- Interactive API docs: http://127.0.0.1:8000/docs
- Health: http://127.0.0.1:8000/api/health

Choose **Load demo tickets**, or submit a fictional report in the citizen portal. Open a work order, assign a demo technician, start the work, complete it, and verify it. Check history and export a CSV. Use **IoT Lab** to simulate events; the admin dashboard polls for new reports. The admin HTML also supports a standalone file-mode demo with browser-local data. In that mode, the split citizen link opens the embedded demonstration form.

## Raspberry Pi / ESP32
See [PI_SETUP.md](PI_SETUP.md), [DEMO_PLAYBOOK.md](DEMO_PLAYBOOK.md) and the firmware folders. Use an isolated private demo network, configure the board with the Pi's current address and your own Wi-Fi credentials locally, and do not commit them.

```bash
SMARTCITY_HOST=0.0.0.0 ./start_pi.sh
```

When enabled, the API accepts an `X-Device-Key` header matching `SMARTCITY_DEVICE_KEY`. This is only a shared demo key, not production authentication. The dashboard simulator assumes no device key is set; if enabled, use a configured firmware device or smoke script instead.

The water-level example reads a physical tabletop sensor when connected. All infrastructure scenarios are fictional; thresholds (70% alert, below 60% rearm) apply only to the model. INA226 thresholds are for a low-voltage bench model only; never connect these sketches directly to mains or operational plant equipment. Observe the original voltage-level precautions before connecting sensors.

## Test
```bash
pip install -r requirements-dev.txt
python -m pytest -q
```
Or with FastAPI and httpx already installed: `python run_tests.py`.
Tests use temporary SQLite databases, not your saved reports.

Optional smoke test against a running local demo (will create fictional records):
```bash
python smoke_demo.py
```

## Limitations / production roadmap
Separate UI pages are not authentication. Do not expose this server to the public internet, collect real citizen details, connect to PLCs/SCADA, or use it for billing or safety-critical control. A production implementation would need identity and role-based access control, encrypted connections, device identity and replay protection, reliable message delivery, backups, retention, privacy review, verified map data, monitoring, fail-safe design and independent testing. Browser GPS needs user permission and a secure context (localhost or HTTPS). Hardware and actual Pi deployment have not been revalidated as part of this recovery.

See [recovery notes](docs/RECOVERY.md) for provenance and changes.
