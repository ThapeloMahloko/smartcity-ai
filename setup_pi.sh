#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
python3 -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements.txt
printf '\nSetup complete. Run ./start_pi.sh for localhost or SMARTCITY_HOST=0.0.0.0 ./start_pi.sh on an isolated LAN.\n'
