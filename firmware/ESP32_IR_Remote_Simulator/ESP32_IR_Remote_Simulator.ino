/*
  SmartCity AI: ESP32 #2 — IR REMOTE REPORT SIMULATOR.

  Requires: Arduino-IRremote library v4.x, ESP32, and 38 kHz IR receiver module.
  IR receiver (e.g. VS1838B): OUT -> ESP32 GPIO27; VCC -> 3V3; GND -> GND.
  Confirm your module's pin order! NEVER connect a remote control directly to ESP32.

  To learn: open Serial Monitor 115200; press THREE DIFFERENT IR keys
    1st key = drainage risk; 2nd key = electrical streetlight; 3rd key = water leak.
  After learning, press each key again to create a clearly SIMULATED report.
  No receiver? Serial Monitor accepts 1, 2, or 3 + Enter instead.
*/
#include <WiFi.h>
#include <HTTPClient.h>
#define IR_RECEIVE_PIN 27
#include <IRremote.hpp>

const char *WIFI_SSID = "YOUR_HOTSPOT_NAME";
const char *WIFI_PASSWORD = "YOUR_HOTSPOT_PASSWORD";
const char *API_URL = "http://PI_IP:8000/api/sensor";
const char *DEVICE_KEY = "";
const char *NODE_ID = "ESP32-REMOTE-02";
uint16_t learned[3] = {0,0,0};
int learnedCount = 0;

void wifiConnect() {
  if (WiFi.status() == WL_CONNECTED) return;
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  unsigned long start=millis();
  while (WiFi.status() != WL_CONNECTED && millis()-start < 12000) delay(300);
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Connected IP: "); Serial.println(WiFi.localIP());
  } else Serial.println("Cannot connect yet; check hotspot credentials.");
}

void sendFault(int index) {
  const char *types[3] = {"drain_risk", "streetlight_fault", "water_leak"};
  // All locations are FICTIONAL DEMO LABELS, NOT live GPS measurements.
  const char *locations[3] = {"Demo stormwater asset A", "Demo streetlight asset B", "Demo water pipe asset C"};
  if (index < 0 || index > 2) return;
  if (WiFi.status() != WL_CONNECTED) wifiConnect();
  if (WiFi.status() != WL_CONNECTED) {Serial.println("Not sent: no WiFi"); return;}
  WiFiClient client;
  HTTPClient http;
  http.setTimeout(4000);
  if (!http.begin(client, API_URL)) {Serial.println("Invalid API URL");return;}
  http.addHeader("Content-Type", "application/json");
  if (strlen(DEVICE_KEY)) http.addHeader("X-Device-Key", DEVICE_KEY);
  String json = "{\"type\":\"" + String(types[index])
              + "\",\"location\":\"" + String(locations[index])
              + "\",\"value\":1,\"device_id\":\"" + String(NODE_ID)
              + "\",\"simulated\":true}";
  int code=http.POST(json);
  Serial.printf("Simulated %s -> HTTP %d\n", types[index], code);
  if (code>0) Serial.println(http.getString());
  http.end();
}

void setup() {
  Serial.begin(115200);
  delay(500);
  IrReceiver.begin(IR_RECEIVE_PIN, ENABLE_LED_FEEDBACK);
  wifiConnect();
  Serial.println("REMOTE DEMO: learn 3 IR keys (drainage / streetlight / water leak).");
  Serial.println("Or type 1, 2, 3 + Enter in Serial Monitor without an IR receiver.");
}

void loop() {
  if (IrReceiver.decode()) {
    uint16_t cmd=IrReceiver.decodedIRData.command;
    bool isRepeat = (IrReceiver.decodedIRData.flags & IRDATA_FLAGS_IS_REPEAT);
    IrReceiver.resume();
    if (!isRepeat) {
      Serial.printf("IR command 0x%04X\n", cmd);
      if (learnedCount < 3) {
        bool duplicate=false;
        for (int i=0;i<learnedCount;i++) if (learned[i]==cmd) duplicate=true;
        if (!duplicate) {
          learned[learnedCount++]=cmd;
          Serial.printf("Saved button %d / 3.\n", learnedCount);
          if (learnedCount==3) Serial.println("Keys learned! Press one again to report.");
        }
      } else {
        for (int i=0;i<3;i++) if (learned[i]==cmd) {sendFault(i);break;}
      }
    }
  }
  if (Serial.available()) {
    String command=Serial.readStringUntil('\n');command.trim();
    if (command=="1") sendFault(0);
    else if (command=="2") sendFault(1);
    else if (command=="3") sendFault(2);
  }
}
