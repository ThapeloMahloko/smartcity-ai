# 2-minute demo — Raspberry Pi, ultrasonic ESP32 and report ESP32

1. Start Pi service with `cd ~/smartcity_pi_gateway && ./start_pi.sh`.
2. Open `http://PI_IP:8000` on laptop; confirm backend connected.
3. First show **actual ultrasonic reading** from ESP32 #1. Raise the water or move a safe flat reflective target closer to the sensor to simulate a high level in the model. At 70% the Pi creates one **simulated stormwater alert**.
4. ESP32 #2 remote button triggers **simulated streetlight or water leak report**. Demonstrate one ticket entering same dashboard.
5. Assign technician, start, enter completion evidence/notes, request verification, have supervisor verify, display history.
6. Say: "Our physical sensor detects a level change in a tabletop model; the municipal infrastructure cases are simulated. SmartCity AI connects those incidents to accountable maintenance jobs."

**Fallback:** curl command in PI_SETUP.md; or ESP32 #2 Serial Monitor `1`, `2`, `3`; show only what genuinely works. No real Gemini or municipality integration is present. Never call a simulated API request a physical sensor measurement.
