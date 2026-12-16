/*
  SmartCity AI -- ESP32 stormwater demo with 3 LEDs + active buzzer
  Sigma Infinity Technologies

  Sensor inputs (same as original sketch):
    HC-SR04 TRIG GPIO5; ECHO GPIO18 via 1k/2k 5V -> 3.3V divider.
  Outputs:
    Green LED  GPIO25 -- 470R -- LED (+), LED (-) -> GND
    Yellow LED GPIO26 -- 470R -- LED (+), LED (-) -> GND
    Red LED    GPIO27 -- 470R -- LED (+), LED (-) -> GND
    Active buzzer driven from GPIO33 THROUGH an NPN transistor (see WIRING.md).

  Water level for a tabletop model is calculated from the distance to the surface.
  <60%: green; 60% to <70%: yellow; >=70%: red + pulsing buzzer.
  Measured distance is real, but the municipal flooding scenario is SIMULATED.
  The Raspberry Pi server is responsible for opening/closing incident tickets.
*/

#include <WiFi.h>
#include <HTTPClient.h>

// CHANGE these for your network. The Pi and ESP32 must be on the same Wi-Fi.
const char* WIFI_SSID     = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char* API_URL       = "http://PI_IP:8000/api/water-level";
const char* DEVICE_KEY    = ""; // only if configured on Raspberry Pi server

constexpr int TRIG_PIN        = 5;
constexpr int ECHO_PIN        = 18;
constexpr int LED_GREEN_PIN   = 25;
constexpr int LED_YELLOW_PIN  = 26;
constexpr int LED_RED_PIN     = 27;
constexpr int BUZZER_PIN      = 33; // HIGH turns transistor-driven ACTIVE buzzer on

constexpr float DEPTH_CM      = 20.0f; // sensor face to container bottom: MEASURE this
constexpr float WARNING_PCT   = 60.0f;
constexpr float DANGER_PCT    = 70.0f;

constexpr unsigned long READ_INTERVAL_MS  = 500;
constexpr unsigned long POST_INTERVAL_MS  = 3000;
constexpr unsigned long RETRY_WIFI_MS     = 10000;
constexpr unsigned long BEEP_PERIOD_MS    = 900;
constexpr unsigned long BEEP_ON_MS        = 180;

unsigned long lastReadMs = 0;
unsigned long lastPostMs = 0;
unsigned long lastWiFiRetryMs = 0;
float lastDistanceCm = -1.0f;
float lastLevelPct = 0.0f;
bool validReading = false;

enum WaterStatus { SENSOR_ERROR, NORMAL, WARNING, DANGER };
WaterStatus currentStatus = SENSOR_ERROR;

float readDistanceOnceCm() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(3);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  const unsigned long durationUs = pulseIn(ECHO_PIN, HIGH, 28000UL);
  if (durationUs == 0) return -1.0f;
  const float distance = durationUs * 0.0343f / 2.0f;
  if (distance < 2.0f || distance > 400.0f) return -1.0f;
  return distance;
}

// Three samples, median selected to reject occasional stray echoes.
float readDistanceCm() {
  float values[3];
  for (int i = 0; i < 3; ++i) {
    values[i] = readDistanceOnceCm();
    if (values[i] < 0.0f) return -1.0f;
    if (i < 2) delay(15);
  }
  for (int i = 0; i < 2; ++i) {
    for (int j = i + 1; j < 3; ++j) {
      if (values[j] < values[i]) {
        const float tmp = values[i];
        values[i] = values[j];
        values[j] = tmp;
      }
    }
  }
  return values[1];
}

void setIndicators() {
  // No valid sensor reading => all LEDs off, no audible flood alarm.
  digitalWrite(LED_GREEN_PIN, currentStatus == NORMAL ? HIGH : LOW);
  digitalWrite(LED_YELLOW_PIN, currentStatus == WARNING ? HIGH : LOW);
  digitalWrite(LED_RED_PIN, currentStatus == DANGER ? HIGH : LOW);

  // Non-blocking ON/OFF rhythm for an active buzzer during danger.
  const bool buzzOn = (currentStatus == DANGER) &&
      ((millis() % BEEP_PERIOD_MS) < BEEP_ON_MS);
  digitalWrite(BUZZER_PIN, buzzOn ? HIGH : LOW);
}

void pollWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  const unsigned long now = millis();
  if (now - lastWiFiRetryMs >= RETRY_WIFI_MS) {
    lastWiFiRetryMs = now;
    WiFi.reconnect();
  }
}

void sendReading() {
  if (!validReading) return;
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Pi upload skipped: Wi-Fi disconnected (LEDs still work)");
    return;
  }

  // Keep buzzer OFF during blocking HTTP operation so it cannot stick ON.
  digitalWrite(BUZZER_PIN, LOW);

  WiFiClient client;
  HTTPClient http;
  if (!http.begin(client, API_URL)) {
    Serial.println("Pi URL invalid");
    return;
  }
  http.setTimeout(2500);
  http.addHeader("Content-Type", "application/json");
  if (strlen(DEVICE_KEY) > 0) http.addHeader("X-Device-Key", DEVICE_KEY);

  String body = String("{\"device_id\":\"ESP32-US-01\",") +
      "\"location\":\"Demo stormwater channel A\"," +
      "\"distance_cm\":" + String(lastDistanceCm, 2) + "," +
      "\"depth_cm\":" + String(DEPTH_CM, 2) + "," +
      "\"demo_environment\":true}";

  const int response = http.POST(body);
  Serial.printf("Raspberry Pi response: HTTP %d\n", response);
  if (response > 0) Serial.println(http.getString());
  http.end();
}

void setup() {
  Serial.begin(115200);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(LED_GREEN_PIN, OUTPUT);
  pinMode(LED_YELLOW_PIN, OUTPUT);
  pinMode(LED_RED_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(TRIG_PIN, LOW);
  setIndicators();

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  lastWiFiRetryMs = millis();

  Serial.println("SmartCity AI: ultrasonic + green/yellow/red LEDs + active buzzer");
  Serial.println("REAL sensor readings; simulated stormwater emergency scenario");
}

void loop() {
  pollWiFi();
  const unsigned long now = millis();

  if (now - lastReadMs >= READ_INTERVAL_MS) {
    lastReadMs = now;
    const float distance = readDistanceCm();
    validReading = distance >= 0.0f;

    if (!validReading) {
      currentStatus = SENSOR_ERROR;
      Serial.println("No valid ultrasonic echo; check sensor and wiring");
    } else {
      lastDistanceCm = distance;
      lastLevelPct = constrain(100.0f * (DEPTH_CM - distance) / DEPTH_CM,
                               0.0f, 100.0f);
      currentStatus = lastLevelPct >= DANGER_PCT ? DANGER :
                      (lastLevelPct >= WARNING_PCT ? WARNING : NORMAL);
      Serial.printf("Distance: %.1f cm | Model level: %.1f%% | State: %s\n",
                    lastDistanceCm, lastLevelPct,
                    currentStatus == DANGER ? "DANGER" :
                    (currentStatus == WARNING ? "WARNING" : "NORMAL"));
    }
  }

  setIndicators();

  if (now - lastPostMs >= POST_INTERVAL_MS) {
    lastPostMs = now;
    sendReading();
  }
}
