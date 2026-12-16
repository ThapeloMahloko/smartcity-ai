#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
PYTHON=python3
if [[ -x .venv/bin/python ]]; then PYTHON=.venv/bin/python; fi
# Default to localhost; enable trusted-LAN demo explicitly for physical devices.
exec "$PYTHON" -m uvicorn server:app --host "${SMARTCITY_HOST:-127.0.0.1}" --port "${SMARTCITY_PORT:-8000}"
