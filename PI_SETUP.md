# Raspberry Pi 3 Quick Setup — SmartCity AI Hackathon

**Configuration:** Raspberry Pi 3 Model B runs a private LAN FastAPI + SQLite server. ESP32 #1 reads HC-SR04 in a tabletop model; ESP32 #2 uses an IR remote/Serial Monitor to create explicitly simulated municipal incidents. INA226 is not required.

## Pi preparation

- Pi 3: 5 V / 2.5 A stable micro-USB power, 16+ GB microSD, Raspberry Pi OS Lite, a private **2.4 GHz** Wi-Fi hotspot.
- If OS exists, DO NOT reflash; boot it and SSH in.
- If new SD, use Raspberry Pi Imager: choose Pi 3 + Raspberry Pi OS Lite, hostname `smartcitypi`, set your own username and strong password, Wi-Fi SSID and password, enable SSH during customisation. **Imaging erases the microSD**.
- Terminal on laptop: `ssh YOUR_USERNAME@smartcitypi.local` (or use its IP from your hotspot client list).
- On Pi: `hostname -I` shows Pi IP. Write down its IPv4 address.
- On Pi, transfer `smartcity_pi_gateway` folder from laptop. Example, on laptop from directory containing that folder:
  `scp -r smartcity_pi_gateway YOUR_USERNAME@smartcitypi.local:~/`
  (If mDNS fails, replace host with Pi IP.)
- On Pi run:

```bash
cd ~/smartcity_pi_gateway
chmod +x setup_pi.sh start_pi.sh
./setup_pi.sh
SMARTCITY_HOST=0.0.0.0 ./start_pi.sh
```

- Browse from the same trusted hotspot: `http://PI_IP:8000`.
- Test API: `curl http://localhost:8000/api/health` on Pi.
- Keep the terminal running during demo. Use `Ctrl+C` to stop; avoid installing an unnecessary auto-start service tonight.

## Test physical ultrasonic model BEFORE ESP32 upload

Sensor wiring **with power disconnected**: HC-SR04 VCC→ESP32 5 V/VIN (USB-powered only), GND→GND, TRIG→GPIO5, Echo→1kΩ resistor→GPIO18, 2kΩ resistor from GPIO18→GND. This voltage divider protects the ESP32 3.3 V pin from the nominal 5 V echo. Check the exact module wiring/pinout before powering. Do not immerse HC-SR04. Keep away from splashes.

Measure the vertical distance from the sensor face to the model bottom; change `DEPTH_CM = 20.0f` in the sketch to your measured height. The container demonstration is not a real flood monitoring system. For very shallow setups the sensor may be unreliable (minimum measurement range ~2cm).

Change `WIFI_SSID`, `WIFI_PASSWORD`, and `API_URL` to `http://PI_IP:8000/api/water-level` in `ESP32_Ultrasonic_WaterLevel.ino`. Upload using Arduino IDE. Open Serial Monitor at 115200. Move a flat target/water surface closer to sensor; model percent should rise. A crossing of 70% generates one work order; below 60% re-arms alert.

ESP32 #2 remote simulator: edit its sketch API URL to `http://PI_IP:8000/api/sensor` and same Wi-Fi. Install Arduino-IRremote 4.x if IR receiver available; otherwise Serial Monitor `1`, `2`, `3` triggers simulated events.

**If you configure `SMARTCITY_DEVICE_KEY` on the Pi**, copy its value into BOTH sketches' `DEVICE_KEY`. For the fastest first local demo use a private isolated hotspot, then add a device key once data flows. This is not production-secure, and the HTTP endpoint is not encrypted.

## Test without an ESP32

On Pi terminal while server is running in a separate terminal:

```bash
curl -X POST http://localhost:8000/api/water-level \
  -H 'Content-Type: application/json' \
  -d '{"device_id":"ESP32-US-01","location":"Demo stormwater channel A","distance_cm":5,"depth_cm":20,"demo_environment":true}'
```

This creates a simulated API test incident; do not describe it as actual hardware data. On dashboard open Work Orders. Subsequent 5 cm measurements will not create duplicate alert tickets until fill falls below 60%.

## Troubleshooting

- Pi `.local` hostname missing: use Pi IPv4 address instead.
- Campus Wi-Fi blocks device-to-device traffic: use a dedicated hotspot, set to **2.4 GHz**, and ensure hotspot devices can communicate with one another.
- `pip externally-managed-environment`: run `./setup_pi.sh` which creates a virtual environment; do not use `sudo pip`.
- Browser says offline demo: you've opened `index.html` instead of `http://PI_IP:8000`, or Pi API is unreachable.
- Serial `HTTP -1`: wrong Pi IP, wrong hotspot, server not running, or client isolation.
- Sensor distance invalid: power, Echo divider, sensor aim, water reflection, or too close (<2cm).
- Power: Pi 3 and both ESP32 boards should be powered by stable supplies. Do not draw Pi power from ESP32 pins.
