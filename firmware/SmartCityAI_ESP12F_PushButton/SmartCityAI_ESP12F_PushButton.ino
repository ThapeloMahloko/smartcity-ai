/*
  SmartCity AI by Sigma Infinity Technologies
  ESP-12F / ESP8266 push-button simulated incident node.

  WIRING (NodeMCU dev board): D5 (GPIO14) -> push button -> GND.
  No external resistor needed: INPUT_PULLUP enables internal pull-up.

  Each button press sends the NEXT simulated report to Raspberry Pi:
  1: stormwater risk (Fort Road demonstration location)
  2: streetlight failure (Heidedal demonstration location)
  3: water leak (Willows demonstration location)
  then loops back to 1.

  Also supports typing 1/2/3 in Serial Monitor at 115200 baud.
  Change Wi-Fi credentials and API URL before uploading.
  Trusted private Wi-Fi demo only; no actual municipal infrastructure control.
*/
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>

const char* WIFI_SSID     = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char* API_URL       = "http://PI_IP:8000/api/sensor";
const char* DEVICE_KEY    = "";  // Optional; match SMARTCITY_DEVICE_KEY on Pi.

const uint8_t BUTTON_PIN = 14; // GPIO14, labelled D5 on NodeMCU boards
const unsigned long DEBOUNCE_MS = 60;
const char* const INCIDENT_TYPE[] = {
  "drain_risk", "streetlight_fault", "water_leak"
};
const char* const LOCATION[] = {
  "Fort Road, Bloemfontein (simulated)",
  "Heidedal, Bloemfontein (simulated)",
  "Willows, Bloemfontein (simulated)"
};

int nextIncident = 0;
int lastRawState = HIGH;
int stableState = HIGH;
unsigned long lastChangedAt = 0;

bool connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return true;
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting Wi-Fi");
  unsigned long started = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - started < 9000) {
    delay(250);
    Serial.print('.');
  }
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("\nWi-Fi unavailable. Check SSID / hotspot.");
    return false;
  }
  Serial.print("\nConnected. ESP IP: ");
  Serial.println(WiFi.localIP());
  return true;
}

bool sendReport(int index) {
  if (index < 0 || index > 2) return false;
  Serial.printf("\nTrigger: %s at %s\n", INCIDENT_TYPE[index], LOCATION[index]);
  if (!connectWiFi()) return false;

  WiFiClient client;
  HTTPClient http;
  http.setTimeout(4000);
  if (!http.begin(client, API_URL)) {
    Serial.println("Invalid Pi API URL.");
    return false;
  }
  http.addHeader("Content-Type", "application/json");
  if (strlen(DEVICE_KEY) > 0) http.addHeader("X-Device-Key", DEVICE_KEY);

  String json = String("{\"type\":\"") + INCIDENT_TYPE[index]
              + "\",\"location\":\"" + LOCATION[index]
              + "\",\"value\":1,\"device_id\":\"ESP12F-BUTTON-02\",\"simulated\":true}";
  int status = http.POST(json);
  Serial.printf("Pi response: HTTP %d\n", status);
  if (status > 0) Serial.println(http.getString());
  else Serial.println(http.errorToString(status));
  http.end();
  return status == 201;
}

void setup() {
  Serial.begin(115200);
  delay(350);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  lastRawState = digitalRead(BUTTON_PIN);
  stableState = lastRawState;
  connectWiFi();
  Serial.println("\nSmartCity AI ESP-12F button simulator ready.");
  Serial.println("Press D5-to-GND button: Flood -> Streetlight -> Leak -> repeat.");
  Serial.println("Or enter 1, 2, 3 in Serial Monitor to test manually.");
}

void loop() {
  int raw = digitalRead(BUTTON_PIN);
  if (raw != lastRawState) lastChangedAt = millis();

  if (millis() - lastChangedAt >= DEBOUNCE_MS && raw != stableState) {
    stableState = raw;
    if (stableState == LOW) {
      if (sendReport(nextIncident)) {
        nextIncident = (nextIncident + 1) % 3;
        Serial.printf("Next button press: %s\n", INCIDENT_TYPE[nextIncident]);
      } else {
        Serial.println("Report NOT saved. Next press retries the same incident.");
      }
    }
  }
  lastRawState = raw;

  if (Serial.available()) {
    char c = Serial.read();
    if (c >= '1' && c <= '3') sendReport(c - '1');
  }
  delay(5);
}
