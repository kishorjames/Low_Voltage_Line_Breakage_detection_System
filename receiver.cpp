/*
 * ESP32 LoRa Receiver - Low-Voltage Line Monitoring Prototype
 *
 * Receives CSV:
 *   current,angle,status,latitude,longitude
 *
 * Makes the final decision locally, drives an alert LED and a
 * LOGIC-LEVEL relay-interface output, then posts JSON to a backend.
 *
 * Dependencies:
 *   - ESP32 Arduino core
 *   - LoRa library by Sandeep Mistry
 *   - WiFi.h and HTTPClient.h (ESP32 core)
 *
 * IMPORTANT:
 *   1. Verify GPIO assignments for the exact ESP32 module.
 *      GPIO 6-11 are used by flash on many classic ESP32 modules.
 *   2. GPIO4 is a logic output only. Do not connect a relay coil directly.
 *   3. Set identical LoRa radio parameters at both ends.
 *   4. Configure credentials in secrets.h (see secrets.example.h).
 */

#include <SPI.h>
#include <LoRa.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "secrets.h"

// ================ LORA PIN CONFIGURATION ================
// These reproduce the user's original pin mapping.
// Confirm they are valid for the exact ESP32 variant/PCB.
#define LORA_SS    10
#define LORA_RST    9
#define LORA_DIO0  14

#define LORA_SCK   12
#define LORA_MISO  13
#define LORA_MOSI  11

// ================ OUTPUTS ================
#define ALERT_LED_PIN  2
#define RELAY_LOGIC_PIN 4  // Logic interface to external driver / 8051

// ================ FAULT THRESHOLDS ================
static const float ANGLE_LIMIT_DEG = 15.0f;
static const float CURRENT_MIN_A   = 0.05f;

// ================ TIMING ================
static const unsigned long WIFI_RETRY_MS = 10000UL;
static const unsigned long HTTP_TIMEOUT_MS = 3000UL;

unsigned long lastWiFiAttempt = 0;

struct SensorPacket {
  float currentA;
  float angleDeg;
  char transmitterStatus[24];
  double latitude;
  double longitude;
};

static bool parseFloatStrict(const char *text, float &value) {
  if (text == nullptr || *text == '\0') return false;
  char *endPtr = nullptr;
  value = strtof(text, &endPtr);
  return endPtr != text && *endPtr == '\0' && isfinite(value);
}

static bool parseDoubleStrict(const char *text, double &value) {
  if (text == nullptr || *text == '\0') return false;
  char *endPtr = nullptr;
  value = strtod(text, &endPtr);
  return endPtr != text && *endPtr == '\0' && isfinite(value);
}

bool parsePacket(const String &raw, SensorPacket &out) {
  // Expected exactly five CSV fields.
  char buffer[180];
  if (raw.length() == 0 || raw.length() >= sizeof(buffer)) return false;

  raw.toCharArray(buffer, sizeof(buffer));

  char *fields[5] = {nullptr, nullptr, nullptr, nullptr, nullptr};
  char *savePtr = nullptr;
  char *token = strtok_r(buffer, ",", &savePtr);

  int count = 0;
  while (token != nullptr && count < 5) {
    fields[count++] = token;
    token = strtok_r(nullptr, ",", &savePtr);
  }

  if (count != 5 || token != nullptr) return false;

  for (int i = 0; i < 5; i++) {
    while (*fields[i] == ' ' || *fields[i] == '\t') fields[i]++;
    size_t len = strlen(fields[i]);
    while (len > 0 && (fields[i][len - 1] == ' ' ||
                       fields[i][len - 1] == '\t' ||
                       fields[i][len - 1] == '\r' ||
                       fields[i][len - 1] == '\n')) {
      fields[i][--len] = '\0';
    }
  }

  if (!parseFloatStrict(fields[0], out.currentA)) return false;
  if (!parseFloatStrict(fields[1], out.angleDeg)) return false;
  if (!parseDoubleStrict(fields[3], out.latitude)) return false;
  if (!parseDoubleStrict(fields[4], out.longitude)) return false;

  if (strlen(fields[2]) >= sizeof(out.transmitterStatus)) return false;
  strncpy(out.transmitterStatus, fields[2], sizeof(out.transmitterStatus) - 1);
  out.transmitterStatus[sizeof(out.transmitterStatus) - 1] = '\0';

  if (out.latitude < -90.0 || out.latitude > 90.0) return false;
  if (out.longitude < -180.0 || out.longitude > 180.0) return false;

  return true;
}

void connectWiFiIfNeeded() {
  if (WiFi.status() == WL_CONNECTED) return;

  const unsigned long now = millis();
  if (now - lastWiFiAttempt < WIFI_RETRY_MS) return;
  lastWiFiAttempt = now;

  Serial.printf("Connecting to Wi-Fi SSID: %s\n", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

void postToBackend(const SensorPacket &packet,
                   const char *finalStatus,
                   bool danger) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Wi-Fi unavailable; local decision remains active.");
    return;
  }

  HTTPClient http;
  http.setTimeout(HTTP_TIMEOUT_MS);

  if (!http.begin(BACKEND_URL)) {
    Serial.println("Could not initialize HTTP connection.");
    return;
  }

  http.addHeader("Content-Type", "application/json");

  String json;
  json.reserve(180);
  json += "{";
  json += "\"current\":" + String(packet.currentA, 3) + ",";
  json += "\"angle\":" + String(packet.angleDeg, 2) + ",";
  json += "\"status\":\"" + String(finalStatus) + "\",";
  json += "\"lat\":" + String(packet.latitude, 6) + ",";
  json += "\"lon\":" + String(packet.longitude, 6) + ",";
  json += "\"relay_state\":" + String(danger ? 1 : 0);
  json += "}";

  Serial.println("POST payload:");
  Serial.println(json);

  const int responseCode = http.POST(json);
  Serial.printf("Backend HTTP response: %d\n", responseCode);
  if (responseCode > 0) {
    Serial.println(http.getString());
  }

  http.end();
}

void applyDecision(const SensorPacket &packet) {
  const bool angleFault = packet.angleDeg > ANGLE_LIMIT_DEG;
  const bool currentFault = packet.currentA < CURRENT_MIN_A;
  const bool danger = angleFault || currentFault;

  const char *finalStatus = danger ? "DANGER" : "NORMAL";

  digitalWrite(ALERT_LED_PIN, danger ? HIGH : LOW);
  digitalWrite(RELAY_LOGIC_PIN, danger ? HIGH : LOW);

  Serial.println("\n------ RECEIVED / DECODED ------");
  Serial.printf("Current: %.3f A\n", packet.currentA);
  Serial.printf("Angle: %.2f deg\n", packet.angleDeg);
  Serial.printf("Transmitter status (not trusted for decision): %s\n",
                packet.transmitterStatus);
  Serial.printf("Latitude: %.6f\n", packet.latitude);
  Serial.printf("Longitude: %.6f\n", packet.longitude);
  Serial.printf("Final status: %s\n", finalStatus);

  if (currentFault) Serial.println("Reason: current below configured threshold.");
  if (angleFault) Serial.println("Reason: angle above configured threshold.");

  Serial.printf("Relay-interface logic output: %s\n", danger ? "HIGH" : "LOW");
  Serial.println("--------------------------------");

  postToBackend(packet, finalStatus, danger);
}

void setup() {
  Serial.begin(115200);
  delay(200);

  pinMode(ALERT_LED_PIN, OUTPUT);
  pinMode(RELAY_LOGIC_PIN, OUTPUT);

  // Startup output state. Confirm this matches the external driver
  // and the required safe state of the complete system.
  digitalWrite(ALERT_LED_PIN, LOW);
  digitalWrite(RELAY_LOGIC_PIN, LOW);

  SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_SS);
  LoRa.setPins(LORA_SS, LORA_RST, LORA_DIO0);

  if (!LoRa.begin(433E6)) {
    Serial.println("LoRa initialization failed. Check wiring and supply.");
    while (true) {
      digitalWrite(ALERT_LED_PIN, !digitalRead(ALERT_LED_PIN));
      delay(250);
    }
  }

  Serial.println("LoRa receiver ready at 433 MHz.");

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  lastWiFiAttempt = millis();

  Serial.println("Receiver initialization complete.");
  Serial.printf("Current threshold: %.3f A\n", CURRENT_MIN_A);
  Serial.printf("Angle threshold: %.1f degrees\n", ANGLE_LIMIT_DEG);
}

void loop() {
  connectWiFiIfNeeded();

  const int packetSize = LoRa.parsePacket();
  if (packetSize <= 0) return;

  String received;
  while (LoRa.available()) {
    received += static_cast<char>(LoRa.read());
  }

  Serial.println("\nLoRa packet received:");
  Serial.println(received);

  SensorPacket packet;
  if (!parsePacket(received, packet)) {
    Serial.println("Invalid packet. Expected five valid CSV fields.");
    return;
  }

  applyDecision(packet);
}
