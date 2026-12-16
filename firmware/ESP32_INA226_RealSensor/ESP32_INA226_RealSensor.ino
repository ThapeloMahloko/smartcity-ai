/*
  SmartCity AI: ESP32 #1 — REAL INA226 DC telemetry.
  Uses only core ESP32 Arduino libraries, Wire and HTTPClient.
  This is a low-voltage DEMO instrument, not certified electrical protection.

  Hookup: INA226 VCC->3V3, GND->GND, SDA->GPIO21, SCL->GPIO22.
  Separate measured 5V DC circuit:
    DC +5V -> INA226 IN+ -> INA226 IN- -> 100 ohm 0.5 W load -> DC GND
    INA226 VBUS -> IN- / load positive (module permitting)
    DC GND -> ESP32 GND (shared reference)
  Read the actual shunt resistor MARKING before measuring current:
    R100 = 0.100 ohm; R010 = 0.010 ohm.
  NEVER connect mains voltage, an unknown high-current load, or a 230V device.
*/
#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>

const char *WIFI_SSID = "YOUR_HOTSPOT_NAME";
const char *WIFI_PASSWORD = "YOUR_HOTSPOT_PASSWORD";
// Replace PI_IP with the IP address of the laptop running FastAPI.
const char *API_URL = "http://PI_IP:8000/api/telemetry";
const char *DEVICE_KEY = "";  // Same as SMARTCITY_DEVICE_KEY if enabled.
const char *DEVICE_ID = "ESP32-INA226-01";

const uint8_t INA_ADDR = 0x40;
const uint8_t SDA_PIN = 21;
const uint8_t SCL_PIN = 22;
const float SHUNT_OHMS = 0.100f; // IMPORTANT: change to 0.010f if shunt marked R010
const unsigned long POST_INTERVAL_MS = 2500;
unsigned long lastPost = 0;

bool readReg(uint8_t reg, uint16_t &value) {
  Wire.beginTransmission(INA_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)INA_ADDR, 2) != 2) return false;
  value = ((uint16_t)Wire.read() << 8) | Wire.read();
  return true;
}

bool writeReg(uint8_t reg, uint16_t value) {
  Wire.beginTransmission(INA_ADDR);
  Wire.write(reg);
  Wire.write(value >> 8);
  Wire.write(value & 0xFF);
  return Wire.endTransmission() == 0;
}

bool inaConnected() {
  Wire.beginTransmission(INA_ADDR);
  return Wire.endTransmission() == 0;
}

void wifiConnect() {
  if (WiFi.status() == WL_CONNECTED) return;
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to WiFi");
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 12000) {
    delay(400); Serial.print(".");
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("ESP32 IP: "); Serial.println(WiFi.localIP());
  } else {
    Serial.println("No WiFi yet. Check hotspot / password; continuing sensor reads.");
  }
}

void postReading(float v, float a, float w) {
  if (WiFi.status() != WL_CONNECTED) return;
  WiFiClient client;
  HTTPClient http;
  http.setTimeout(3500);
  if (!http.begin(client, API_URL)) { Serial.println("Invalid URL"); return; }
  http.addHeader("Content-Type", "application/json");
  if (strlen(DEVICE_KEY)) http.addHeader("X-Device-Key", DEVICE_KEY);
  String json = "{\"device_id\":\"" + String(DEVICE_ID) + "\",\"voltage_v\":" + String(v,4)
              + ",\"current_a\":" + String(a,5)
              + ",\"power_w\":" + String(w,5)
              + ",\"shunt_ohms\":" + String(SHUNT_OHMS,4) + ",\"simulated\":false}";
  int code = http.POST(json);
  Serial.printf("Dashboard upload: HTTP %d\n", code);
  if (code > 0) Serial.println(http.getString());
  http.end();
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(100000);
  if (inaConnected()) {
    Serial.println("INA226 detected at 0x40");
    // 0x4127: continuous bus + shunt conversions; no current calibration needed
    // when calculating amperes from measured shunt voltage and known Rshunt.
    if (!writeReg(0x00, 0x4127)) Serial.println("Warning: INA226 config write failed");
  } else {
    Serial.println("INA226 not detected at 0x40. Check wiring, supply, address.");
  }
  wifiConnect();
  Serial.println("REAL INA226 sensor node active (not simulated).");
}

void loop() {
  if (millis() - lastPost < POST_INTERVAL_MS) return;
  lastPost = millis();
  if (!inaConnected()) {
    Serial.println("INA226 missing; NOT sending invented values.");
    return;
  }
  uint16_t rawBus = 0, rawShunt = 0;
  if (!readReg(0x02, rawBus) || !readReg(0x01, rawShunt)) {
    Serial.println("I2C read error; reading dropped."); return;
  }
  // TI INA226: bus 1.25mV/LSB; signed shunt 2.5uV/LSB.
  const float volts = rawBus * 0.00125f;
  const float shuntVolts = ((int16_t)rawShunt) * 0.0000025f;
  const float amps = shuntVolts / SHUNT_OHMS;
  const float watts = volts * amps;
  Serial.printf("Voltage: %.3f V | Current: %.2f mA | Power: %.4f W\n",
                volts, amps * 1000, watts);
  if (WiFi.status() != WL_CONNECTED) wifiConnect();
  postReading(volts, amps, watts);
}
