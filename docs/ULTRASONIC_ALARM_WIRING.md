# SmartCity AI — Ultrasonic + 3 LEDs + Active Buzzer

This is a **drop-in replacement** for the original Arduino sketch used on ESP32 #1. **No Raspberry Pi backend change is required**: it still posts to `/api/water-level` using the same JSON fields.

## Connections

| Hardware | ESP32 wiring |
|---|---|
| HC-SR04 VCC | 5V/VIN on USB-powered dev board |
| HC-SR04 GND | GND |
| HC-SR04 TRIG | GPIO5 |
| HC-SR04 ECHO | 1 kΩ series resistor to GPIO18; 2 kΩ from GPIO18 to GND |
| Green LED anode (+) | GPIO25 through 470 Ω resistor |
| Yellow LED anode (+) | GPIO26 through 470 Ω resistor |
| Red LED anode (+) | GPIO27 through 470 Ω resistor |
| All LED cathodes (-) | GND |
| Active buzzer control | GPIO33, through NPN transistor circuit below |

### Buzzer driver (recommended)

Use a **3.3 V or 5 V active buzzer** with its correct rated supply (not ESP32 GPIO power):

- GPIO33 → 1 kΩ resistor → base of 2N2222/PN2222 NPN transistor.
- Emitter → GND.
- Collector → negative terminal of the active buzzer.
- Positive buzzer terminal → its **rated** 3.3 V or 5 V supply.
- Common GND between buzzer supply and ESP32.
- Optional 10 kΩ resistor base → GND keeps the driver off during reset.
- If using a **magnetic buzzer**, add a flyback diode across the buzzer (cathode to buzzer positive); check device datasheet. Verify pinout for your transistor package.

The Arduino sketch is for an **active buzzer** that sounds when its power is switched on. A passive piezo needs a tone-generating PWM implementation instead. Do **not** connect a 5 V buzzer or motor directly to an ESP32 GPIO.

## Water level status

| Approximate model fill | Indication | Pi state |
|---|---|---|
| 0–59.9% | Green ON; buzzer OFF | NORMAL |
| 60–69.9% | Yellow ON; buzzer OFF | WATCH |
| 70–100% | Red ON; buzzer pulses ~180 ms every 900 ms | HIGH_LEVEL |
| Invalid echo | All LEDs and buzzer OFF; error in Serial Monitor | No measurement sent |

The Pi sends a **new high-level incident** once on crossing into the HIGH_LEVEL range and only rearms after the level falls below 60%. Repeated high measurements do not create a new ticket on every upload.

## Arduino IDE and network

1. Power off ESP32 while wiring. Keep the sensor and circuit dry.
2. Open `ESP32_Ultrasonic_WaterLevel_Alarm/ESP32_Ultrasonic_WaterLevel_Alarm.ino`.
3. Set `WIFI_SSID` and `WIFI_PASSWORD`.
4. Confirm Pi IP `PI_IP` is still current with `hostname -I` on the Pi. If not, edit `API_URL`.
5. Set `DEPTH_CM` to the real measured sensor-face-to-bottom distance for your model.
6. In Arduino IDE select your correct **ESP32** board and COM port. Upload and open Serial Monitor at 115200 baud.
7. Move a flat object near/far from the sensor to simulate rising/falling water. The green/yellow/red indicators must switch; red triggers pulsed alarm.
8. Confirm `HTTP 201` in Serial Monitor and view the Pi dashboard at `http://PI_IP:8000`.

The ultrasonic sensor's readings are real, but the municipal flooding scenario is **simulated**. This is a tabletop demonstrator, not a public flood warning device.
