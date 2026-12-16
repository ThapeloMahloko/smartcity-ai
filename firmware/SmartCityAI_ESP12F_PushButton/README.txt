SmartCity AI ESP-12F Push-Button Simulator
--------------------------------------
Use a NodeMCU/ESP-12F development board with USB. For a bare ESP-12F module you need a regulated 3.3 V supply and a USB-serial programmer plus appropriate boot pins.

Wiring: one side of momentary normally-open push button to D5 (GPIO14), other side to GND. For four-leg tactile switches use opposite electrically isolated sides (not the two internally connected legs). The sketch uses INPUT_PULLUP; no external pull-up required.

Arduino IDE:
1. Install ESP8266 board support via Boards Manager.
2. Choose NodeMCU 1.0 (ESP-12E Module) for NodeMCU-style USB dev boards (or Generic ESP8266 Module for bare ESP-12F).
3. Update WIFI_SSID, WIFI_PASSWORD and API_URL in the sketch.
4. Upload. Open Serial Monitor at 115200 baud.
5. Press button. Expect HTTP 201 from /api/sensor; open Pi dashboard to see a SIMULATED report.

Each press cycles stormwater / streetlight / water leak. Serial Monitor '1','2','3' also sends corresponding events.

Notes: The Raspberry Pi API receives a location text label, not GPS coordinates. Map pins require a separate UI/back-end mapping update. If the Pi IP changes, update API_URL. The existing Pi dashboard may label the event 'SIMULATED ESP32 remote' because its original server label is generic; this is only a display string and the simulator payload works unchanged.
