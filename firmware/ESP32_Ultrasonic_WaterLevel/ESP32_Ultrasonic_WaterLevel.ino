/*
  SmartCity AI -- ESP32 #1 + HC-SR04 (TABLETOP STORMWATER MODEL)
  HC-SR04 VCC -> 5V; GND -> GND; TRIG -> GPIO5.
  HC-SR04 ECHO -> 1k resistor -> GPIO18, then 2k resistor from GPIO18 -> GND.
  This divider reduces a nominal 5V echo to ~3.3V. Never wire 5V Echo directly.
  Position sensor above water, pointing vertically downward; protect electronics from splashes.
  Measurements are REAL. The infrastructure/flood scenario is SIMULATED.
  Open Serial Monitor 115200. Change hotspot credentials and Pi IP below.
*/
#include <WiFi.h>
#include <HTTPClient.h>

const char* WIFI_SSID = "YOUR_2_4GHZ_HOTSPOT";
const char* WIFI_PASSWORD = "YOUR_HOTSPOT_PASSWORD";
const char* API_URL = "http://PI_IP:8000/api/water-level";
const char* DEVICE_KEY = "";
const int TRIG_PIN = 5;
const int ECHO_PIN = 18;
const float DEPTH_CM = 20.0f; // measure distance from sensor face to model bottom
unsigned long lastSample = 0;

void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis()-start < 10000) delay(250);
  Serial.println(WiFi.status() == WL_CONNECTED ? "WiFi connected" : "WiFi unavailable");
}

float distanceCM() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(3);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  unsigned long duration = pulseIn(ECHO_PIN, HIGH, 28000UL);
  if (duration == 0) return -1.0f;
  return duration * 0.0343f / 2.0f;
}

void setup() {
  Serial.begin(115200);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  digitalWrite(TRIG_PIN, LOW);
  connectWiFi();
  Serial.println("SmartCity AI: REAL ultrasonic measurement, SIMULATED municipal drainage scenario");
}

void loop() {
  if (millis()-lastSample < 3000UL) return;
  lastSample = millis();
  float d = distanceCM();
  if (d < 2 || d > 400) {
    Serial.printf("Ultrasonic out of range: %.2f cm (no upload)\n", d);
    return;
  }
  float pct = constrain(100.0f * (DEPTH_CM-d) / DEPTH_CM, 0.0f, 100.0f);
  Serial.printf("Measured distance %.1f cm | model fill %.1f%%\n", d, pct);
  connectWiFi();
  if (WiFi.status() != WL_CONNECTED) return;
  WiFiClient client;
  HTTPClient http;
  if (!http.begin(client, API_URL)) { Serial.println("Bad Pi URL"); return; }
  http.setTimeout(3500);
  http.addHeader("Content-Type", "application/json");
  if (strlen(DEVICE_KEY)) http.addHeader("X-Device-Key", DEVICE_KEY);
  String body = "{\"device_id\":\"ESP32-US-01\",\"location\":\"Demo stormwater channel A\",\"distance_cm\":" + String(d, 2)
          + ",\"depth_cm\":" + String(DEPTH_CM, 2) + ",\"demo_environment\":true}";
  int code = http.POST(body);
  Serial.printf("Pi API status: HTTP %d\n", code);
  if (code>0) Serial.println(http.getString());
  http.end();
}
