/*
  SmartCity AI - ESP32 ultrasonic stormwater demonstration
  Sigma Infinity Technologies

  HC-SR04:
    TRIG -> GPIO5
    ECHO -> 1k resistor -> GPIO18; GPIO18 -> 2k resistor -> GND
    VCC  -> 5V (USB-powered ESP32 board); GND -> GND

  LEDs (each with its own 470 ohm current-limiting resistor):
    GREEN -> GPIO25; YELLOW -> GPIO26; RED -> GPIO27
    LED cathodes -> GND

  Buzzer (use a transistor driver; do not power an unknown buzzer from GPIO):
    GPIO33 -> 1k resistor -> NPN base
    NPN emitter -> GND
    NPN collector -> buzzer negative
    Buzzer positive -> rated supply (+3.3V or +5V as marked)
    Share GND between supply and ESP32.

  The buzzer plays the SmartCity AI signature alert:
    two short notes + one longer note, repeated during DANGER.
    Passive buzzer: distinct musical pitches.
    Active buzzer: same rhythm, but usually one fixed pitch.

  This is a tabletop demonstration. Distance readings are real;
  the municipal stormwater incident is SIMULATED.
*/

#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <esp_arduino_version.h>

// -------------- SETTINGS TO CHANGE --------------
const char* WIFI_SSID = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char* API_URL = "http://PI_IP:8000/api/water-level";
const char* DEVICE_KEY = "";

// false: active buzzer (beep rhythm, fixed pitch)
// true:  passive buzzer (distinct rising notes / melody)
constexpr bool BUZZER_IS_PASSIVE = false;
constexpr bool PLAY_STARTUP_SOUND_TEST = true;

// Measure sensor face to base of demonstration container.
constexpr float DEPTH_CM = 20.0f;
constexpr float WARNING_PCT = 60.0f;
constexpr float DANGER_PCT = 70.0f;

// -------------- PIN CONNECTIONS --------------
constexpr uint8_t TRIG_PIN = 5;
constexpr uint8_t ECHO_PIN = 18;
constexpr uint8_t GREEN_LED = 25;
constexpr uint8_t YELLOW_LED = 26;
constexpr uint8_t RED_LED = 27;
constexpr uint8_t BUZZER_PIN = 33;

// Used by ESP32 Arduino core 2.x; core 3.x uses the GPIO number instead.
constexpr uint8_t BUZZER_CHANNEL = 0;

constexpr unsigned long READ_EVERY_MS = 500;
constexpr unsigned long POST_EVERY_MS = 3000;
constexpr unsigned long WIFI_RETRY_MS = 10000;

unsigned long lastReadMs = 0;
unsigned long lastPostMs = 0;
unsigned long lastWifiRetryMs = 0;
unsigned long dangerStartedMs = 0;
float lastDistanceCm = -1.0f;
float lastLevelPct = 0.0f;
bool validReading = false;
uint16_t lastBuzzerFrequency = 0;

enum WaterStatus { SENSOR_ERROR, NORMAL, WARNING, DANGER };
WaterStatus currentStatus = SENSOR_ERROR;

// -------------- BUZZER SOUND ENGINE --------------
void setBuzzer(uint16_t frequencyHz) {
  if (lastBuzzerFrequency == frequencyHz) return;
  lastBuzzerFrequency = frequencyHz;

  if (!BUZZER_IS_PASSIVE) {
    // Active buzzers already have an internal oscillator.
    digitalWrite(BUZZER_PIN, frequencyHz > 0 ? HIGH : LOW);
  } else {
    // Passive buzzers need a square-wave tone.
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcWriteTone(BUZZER_PIN, frequencyHz);
#else
    ledcWriteTone(BUZZER_CHANNEL, frequencyHz);
#endif
  }
}

void initialiseBuzzer() {
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  if (BUZZER_IS_PASSIVE) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    if (!ledcAttach(BUZZER_PIN, 1200, 8)) {
      Serial.println("ERROR: failed to initialise buzzer PWM");
    }
#else
    ledcSetup(BUZZER_CHANNEL, 1200, 8);
    ledcAttachPin(BUZZER_PIN, BUZZER_CHANNEL);
#endif
  }
}

// Audible test on startup, even before any ultrasonic or Wi-Fi reading.
void startupSoundTest() {
  if (!PLAY_STARTUP_SOUND_TEST) return;
  Serial.println("Buzzer startup test: short - short - LONG");
  setBuzzer(1100); delay(160);
  setBuzzer(0);    delay(110);
  setBuzzer(1600); delay(160);
  setBuzzer(0);    delay(110);
  setBuzzer(2200); delay(420);
  setBuzzer(0);
}

// Non-blocking alarm sound: dit - dit - DAAAA / pause.
// Passive: rising 1100/1600/2200Hz; Active: same distinctive pattern.
void updateAlarm(unsigned long now) {
  if (currentStatus != DANGER) {
    setBuzzer(0);
    return;
  }

  const unsigned long phase = (now - dangerStartedMs) % 1700UL;
  uint16_t frequency = 0;

  if      (phase < 160) frequency = 1100;
  else if (phase < 280) frequency = 0;
  else if (phase < 440) frequency = 1600;
  else if (phase < 560) frequency = 0;
  else if (phase < 1000) frequency = 2200;
  else frequency = 0;

  setBuzzer(frequency);
}

// -------------- ULTRASONIC SENSOR --------------
float readDistanceOnceCm() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(3);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  const unsigned long echoUs = pulseIn(ECHO_PIN, HIGH, 28000UL);
  if (echoUs == 0) return -1.0f;

  const float cm = echoUs * 0.0343f / 2.0f;
  return (cm >= 2.0f && cm <= 400.0f) ? cm : -1.0f;
}

// Median of three good readings. One bad echo doesn't spoil a valid sample.
float readDistanceCm() {
  float values[3];
  uint8_t count = 0;
  for (int i = 0; i < 3; ++i) {
    float cm = readDistanceOnceCm();
    if (cm >= 0.0f) values[count++] = cm;
    if (i < 2) delay(12);
  }
  if (count < 2) return -1.0f;

  // Sort the 2 or 3 valid readings.
  for (int i = 0; i < count; ++i) {
    for (int j = i + 1; j < count; ++j) {
      if (values[j] < values[i]) {
        float temp = values[i];
        values[i] = values[j];
        values[j] = temp;
      }
    }
  }
  return values[count / 2];
}

void updateLeds() {
  digitalWrite(GREEN_LED, currentStatus == NORMAL ? HIGH : LOW);
  digitalWrite(YELLOW_LED, currentStatus == WARNING ? HIGH : LOW);
  digitalWrite(RED_LED, currentStatus == DANGER ? HIGH : LOW);
}

void readWaterLevel(unsigned long now) {
  const float cm = readDistanceCm();
  const WaterStatus oldStatus = currentStatus;
  validReading = cm >= 0.0f;

  if (!validReading) {
    currentStatus = SENSOR_ERROR;
    Serial.println("SENSOR ERROR: no valid ultrasonic echo");
  } else {
    lastDistanceCm = cm;
    lastLevelPct = constrain(100.0f * (DEPTH_CM - cm) / DEPTH_CM,
                             0.0f, 100.0f);

    currentStatus = (lastLevelPct >= DANGER_PCT) ? DANGER :
                    (lastLevelPct >= WARNING_PCT) ? WARNING : NORMAL;

    Serial.printf("Distance %.1f cm | Level %.1f%% | %s\n",
                  lastDistanceCm, lastLevelPct,
                  currentStatus == DANGER ? "DANGER" :
                  currentStatus == WARNING ? "WARNING" : "NORMAL");
  }

  if (currentStatus == DANGER && oldStatus != DANGER) {
    dangerStartedMs = now;  // Start signature alarm from the first note.
    Serial.println("ALERT: simulated stormwater danger");
  }

  updateLeds();
}

// -------------- RASPBERRY PI REPORTING --------------
void pollWiFi(unsigned long now) {
  if (WiFi.status() == WL_CONNECTED) return;
  if (now - lastWifiRetryMs >= WIFI_RETRY_MS) {
    lastWifiRetryMs = now;
    Serial.println("Wi-Fi reconnecting...");
    WiFi.reconnect();
  }
}

void sendReading() {
  if (!validReading) return;
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Wi-Fi offline. LEDs and buzzer still operate locally.");
    return;
  }

  // Silence briefly during synchronous HTTP so a tone never gets stuck on.
  setBuzzer(0);

  WiFiClient client;
  HTTPClient http;
  if (!http.begin(client, API_URL)) {
    Serial.println("Invalid Raspberry Pi API URL");
    return;
  }

  http.setConnectTimeout(800);
  http.setTimeout(1000);
  http.addHeader("Content-Type", "application/json");
  if (strlen(DEVICE_KEY) > 0) {
    http.addHeader("X-Device-Key", DEVICE_KEY);
  }

  String body = String("{\"device_id\":\"ESP32-US-01\",") +
    "\"location\":\"Demo stormwater channel A\"," +
    "\"distance_cm\":" + String(lastDistanceCm, 2) + "," +
    "\"depth_cm\":" + String(DEPTH_CM, 2) + "," +
    "\"demo_environment\":true}";

  const int code = http.POST(body);
  Serial.printf("Raspberry Pi: HTTP %d\n", code);
  if (code > 0) Serial.println(http.getString());
  http.end();
}

// -------------- ARDUINO ENTRY POINT --------------
void setup() {
  Serial.begin(115200);
  delay(200);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(GREEN_LED, OUTPUT);
  pinMode(YELLOW_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  digitalWrite(TRIG_PIN, LOW);
  currentStatus = SENSOR_ERROR;
  updateLeds();

  initialiseBuzzer();
  startupSoundTest();

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  lastWifiRetryMs = millis();

  Serial.println("SmartCity AI ultrasonic + LEDs + signature alarm started");
  Serial.println("Real distance data; simulated municipal incident");
}

void loop() {
  unsigned long now = millis();
  pollWiFi(now);

  if (now - lastReadMs >= READ_EVERY_MS) {
    lastReadMs = now;
    readWaterLevel(now);
  }

  updateAlarm(millis());

  if (millis() - lastPostMs >= POST_EVERY_MS) {
    lastPostMs = millis();
    sendReading();
  }
}
