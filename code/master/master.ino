/*
 * WhereIsMyDoggie - home gateway
 *
 * FreeRTOS firmware for the ESP32 that receives LoRa telemetry from the
 * collars, keeps the latest state per collar, exposes a small HTTP API for the
 * web dashboard, and optionally mirrors the data to Blynk.
 *
 *  TaskLoRa    core 1, priority 4  - radio RX, command TX, registry update
 *  TaskWeb     core 0, priority 2  - Wi-Fi, mDNS, HTTP API
 *  TaskCloud   core 0, priority 1  - Blynk HTTPS update
 *  TaskStatus  core 1, priority 1  - Wi-Fi status LED
 */

#include <Arduino.h>
#include <SPI.h>
#include <LoRa.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>

#include "config.h"
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif
#include "../common/protocol.h"

// ---------------------------------------------------------------------------
// Shared state
// ---------------------------------------------------------------------------

struct PetRecord {
  bool used;
  char id[PROTO_ID_LEN];
  uint32_t seq;
  bool fix;
  float lat;
  float lng;
  int sat;
  int battery;
  uint8_t hop;
  uint32_t updatedMs;
};

WebServer server(80);

SemaphoreHandle_t registryMutex = nullptr;
SemaphoreHandle_t loraRxSem = nullptr;
QueueHandle_t commandQueue = nullptr;

PetRecord registry[MAX_PETS] = {};
volatile bool wifiUp = false;
volatile bool radioReady = false;
volatile bool webStarted = false;

uint32_t rxCounter = 0;
uint32_t txCounter = 0;

// ---------------------------------------------------------------------------
// Prototypes
// ---------------------------------------------------------------------------

void taskLoRa(void *arg);
void taskWeb(void *arg);
void taskCloud(void *arg);
void taskStatus(void *arg);

bool initLoRa();
void applyRadioSettings();
void handleIncoming();
void sendCommand(const PetCommand &command);
void updateRegistry(const PetPacket &packet);
int findPetSlot(const char *id);

void connectWiFi();
void setupRoutes();
void handlePets();
void handleCommand();
void handleHealth();
void handleOptions();
void handleNotFound();
void sendJson(int code, const String &body);
String urlEncode(const char *value);
void pushBlynk();

// ---------------------------------------------------------------------------
// Setup
// ---------------------------------------------------------------------------

void setup() {
  Serial.begin(115200);
  delay(200);

  pinMode(PIN_STATUS_LED, OUTPUT);
  digitalWrite(PIN_STATUS_LED, LOW);

  SPI.begin(PIN_LORA_SCK, PIN_LORA_MISO, PIN_LORA_MOSI, PIN_LORA_CS);

  registryMutex = xSemaphoreCreateMutex();
  loraRxSem = xSemaphoreCreateBinary();
  commandQueue = xQueueCreate(8, sizeof(PetCommand));

  if (!initLoRa()) {
    Serial.println("[RADIO] LoRa init failed. Check 3V3, GND, and SPI wiring.");
  }

  xTaskCreatePinnedToCore(taskLoRa, "TaskLoRa", 8192, nullptr, 4, nullptr, 1);
  xTaskCreatePinnedToCore(taskWeb, "TaskWeb", 8192, nullptr, 2, nullptr, 0);
  xTaskCreatePinnedToCore(taskCloud, "TaskCloud", 8192, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(taskStatus, "TaskStatus", 2048, nullptr, 1, nullptr, 1);

  Serial.println("[BOOT] WhereIsMyDoggie gateway");
  Serial.printf("[BOOT] API: http://pet-tracker.local/api/pets\n");
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}

// ---------------------------------------------------------------------------
// LoRa
// ---------------------------------------------------------------------------

bool initLoRa() {
  LoRa.setPins(PIN_LORA_CS, PIN_LORA_RST, PIN_LORA_DIO0);
  if (!LoRa.begin(LORA_FREQUENCY)) {
    radioReady = false;
    return false;
  }
  applyRadioSettings();
  radioReady = true;
  LoRa.receive();
  Serial.printf("[RADIO] gateway listening at %.3f MHz, SF%d, BW%ld\n",
                LORA_FREQUENCY / 1E6, LORA_SPREADING, LORA_BANDWIDTH);
  return true;
}

void applyRadioSettings() {
  LoRa.setTxPower(LORA_TX_POWER);
  LoRa.setSpreadingFactor(LORA_SPREADING);
  LoRa.setSignalBandwidth(LORA_BANDWIDTH);
  LoRa.setCodingRate4(LORA_CODING_RATE);
  LoRa.setPreambleLength(LORA_PREAMBLE);
  LoRa.setSyncWord(LORA_SYNC_WORD);
  if (LORA_CRC) LoRa.enableCrc(); else LoRa.disableCrc();
  if (LORA_INVERT_IQ) LoRa.enableInvertIQ(); else LoRa.disableInvertIQ();
  LoRa.setGain(LORA_GAIN);
}

void taskLoRa(void *arg) {
  (void)arg;
  PetCommand command;

  for (;;) {
    while (xQueueReceive(commandQueue, &command, 0) == pdTRUE) {
      sendCommand(command);
    }

    if (radioReady) {
      bool event = (xSemaphoreTake(loraRxSem, 0) == pdTRUE);
      if (event || digitalRead(PIN_LORA_DIO0) == HIGH) {
        handleIncoming();
      }
    }

    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

void handleIncoming() {
  int packetSize = LoRa.parsePacket();
  if (packetSize <= 0) {
    LoRa.receive();
    return;
  }

  char payload[PROTO_MAX_PAYLOAD];
  int length = 0;
  while (LoRa.available() > 0 && length < (int)sizeof(payload) - 1) {
    payload[length++] = (char)LoRa.read();
  }
  payload[length] = '\0';

  rxCounter++;
  Serial.printf("[RX #%lu] %s (RSSI %d dBm, SNR %.2f dB)\n",
                (unsigned long)rxCounter, payload, LoRa.packetRssi(),
                LoRa.packetSnr());

  PetPacket packet;
  if (protoParsePet(payload, packet)) {
    updateRegistry(packet);
  }

  LoRa.receive();
}

int findPetSlot(const char *id) {
  for (int i = 0; i < MAX_PETS; i++) {
    if (registry[i].used && strcasecmp(registry[i].id, id) == 0) {
      return i;
    }
  }
  for (int i = 0; i < MAX_PETS; i++) {
    if (!registry[i].used) {
      return i;
    }
  }
  return -1;
}

void updateRegistry(const PetPacket &packet) {
  if (xSemaphoreTake(registryMutex, pdMS_TO_TICKS(100)) != pdTRUE) {
    return;
  }

  int slot = findPetSlot(packet.id);
  if (slot >= 0) {
    PetRecord &record = registry[slot];
    bool newer = !record.used || (int32_t)(packet.seq - record.seq) > 0;
    if (newer) {
      record.used = true;
      protoCopy(record.id, sizeof(record.id), packet.id);
      record.seq = packet.seq;
      record.fix = packet.fix;
      record.lat = packet.lat;
      record.lng = packet.lng;
      record.sat = packet.sat;
      record.battery = packet.battery;
      record.hop = packet.hop;
      record.updatedMs = millis();
    }
  }

  xSemaphoreGive(registryMutex);
}

void sendCommand(const PetCommand &command) {
  if (!radioReady) return;

  char payload[PROTO_MAX_PAYLOAD];
  protoFormatCommand(payload, sizeof(payload), command);

  for (int i = 0; i < COMMAND_REPEATS; i++) {
    LoRa.idle();
    LoRa.beginPacket();
    LoRa.print(payload);
    LoRa.endPacket();
    vTaskDelay(pdMS_TO_TICKS(120));
  }

  txCounter++;
  Serial.printf("[TX #%lu] %s\n", (unsigned long)txCounter, payload);
  LoRa.receive();
}

// ---------------------------------------------------------------------------
// Wi-Fi and HTTP API
// ---------------------------------------------------------------------------

void taskWeb(void *arg) {
  (void)arg;
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("pet-tracker-gateway");
  WiFi.setSleep(false);

  for (;;) {
    if (WiFi.status() != WL_CONNECTED) {
      wifiUp = false;
      connectWiFi();
    } else {
      wifiUp = true;
      if (!webStarted) {
        if (MDNS.begin("pet-tracker")) {
          Serial.println("[WEB] mDNS: http://pet-tracker.local");
        }
        setupRoutes();
        server.begin();
        webStarted = true;
        Serial.print("[WEB] IP: ");
        Serial.println(WiFi.localIP());
      }
    }

    server.handleClient();
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

void connectWiFi() {
  if (strlen(WIFI_SSID) == 0) {
    static bool warned = false;
    if (!warned) {
      Serial.println("[WIFI] WIFI_SSID is empty; copy secrets.example.h to secrets.h.");
      warned = true;
    }
    vTaskDelay(pdMS_TO_TICKS(WIFI_RETRY_MS));
    return;
  }

  Serial.printf("[WIFI] connecting to %s\n", WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  uint32_t started = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - started < 20000) {
    vTaskDelay(pdMS_TO_TICKS(250));
  }

  if (WiFi.status() == WL_CONNECTED) {
    wifiUp = true;
    Serial.print("[WIFI] connected, IP: ");
    Serial.println(WiFi.localIP());
  } else {
    wifiUp = false;
    Serial.println("[WIFI] connection failed; retrying");
    vTaskDelay(pdMS_TO_TICKS(WIFI_RETRY_MS));
  }
}

void setupRoutes() {
  server.on("/api/pets", HTTP_GET, handlePets);
  server.on("/api/command", HTTP_POST, handleCommand);
  server.on("/api/command", HTTP_OPTIONS, handleOptions);
  server.on("/api/health", HTTP_GET, handleHealth);
  server.onNotFound(handleNotFound);
}

void handlePets() {
  JsonDocument doc;
  doc["gateway"] = "WhereIsMyDoggie";
  doc["uptime_ms"] = millis();
  doc["wifi"] = (WiFi.status() == WL_CONNECTED);
  doc["radio"] = radioReady;

  JsonArray pets = doc["pets"].to<JsonArray>();

  if (xSemaphoreTake(registryMutex, pdMS_TO_TICKS(200)) == pdTRUE) {
    for (int i = 0; i < MAX_PETS; i++) {
      PetRecord &record = registry[i];
      if (!record.used) continue;

      JsonObject item = pets.add<JsonObject>();
      item["id"] = record.id;
      item["seq"] = record.seq;
      item["fix"] = record.fix;
      item["lat"] = record.lat;
      item["lng"] = record.lng;
      item["sat"] = record.sat;
      item["battery"] = record.battery;
      item["hop"] = record.hop;
      item["age_ms"] = millis() - record.updatedMs;
      item["stale"] = (millis() - record.updatedMs) > PET_STALE_MS;
    }
    xSemaphoreGive(registryMutex);
  }

  String body;
  serializeJson(doc, body);
  sendJson(200, body);
}

void handleCommand() {
  String target = server.arg("target");
  String action = server.arg("action");
  int count = server.arg("n").toInt();
  if (count <= 0) count = 5;

  String body = server.arg("plain");
  if (body.length() > 0) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, body);
    if (!error) {
      if (doc["target"].is<const char *>()) target = doc["target"].as<const char *>();
      if (doc["action"].is<const char *>()) action = doc["action"].as<const char *>();
      if (doc["n"].is<int>()) count = doc["n"].as<int>();
    }
  }

  target.trim();
  action.trim();
  target.toUpperCase();
  action.toUpperCase();

  if (target.length() == 0 || action.length() == 0) {
    sendJson(400, "{\"error\":\"target and action are required\"}");
    return;
  }

  PetCommand command = {};
  protoCopy(command.target, sizeof(command.target), target.c_str());
  protoCopy(command.action, sizeof(command.action), action.c_str());
  command.count = count;

  if (xQueueSend(commandQueue, &command, pdMS_TO_TICKS(100)) != pdTRUE) {
    sendJson(503, "{\"error\":\"command queue full\"}");
    return;
  }

  String response = "{\"queued\":true,\"target\":\"" + target +
                    "\",\"action\":\"" + action + "\",\"n\":" +
                    String(count) + "}";
  sendJson(202, response);
}

void handleHealth() {
  int active = 0;
  if (xSemaphoreTake(registryMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    for (int i = 0; i < MAX_PETS; i++) {
      if (registry[i].used && (millis() - registry[i].updatedMs) <= PET_STALE_MS) {
        active++;
      }
    }
    xSemaphoreGive(registryMutex);
  }

  String body = "{\"status\":\"ok\",\"wifi\":" + String(wifiUp ? "true" : "false") +
                ",\"radio\":" + String(radioReady ? "true" : "false") +
                ",\"active_pets\":" + String(active) +
                ",\"uptime_ms\":" + String(millis()) + "}";
  sendJson(200, body);
}

void handleOptions() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
  server.send(204);
}

void handleNotFound() {
  sendJson(404, "{\"error\":\"not found\"}");
}

void sendJson(int code, const String &body) {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json", body);
}

// ---------------------------------------------------------------------------
// Blynk mirror (optional)
// ---------------------------------------------------------------------------

void taskCloud(void *arg) {
  (void)arg;
  bool warned = false;

  for (;;) {
    if (wifiUp && strlen(BLYNK_TOKEN) > 0) {
      pushBlynk();
    } else if (!warned && strlen(BLYNK_TOKEN) == 0) {
      Serial.println("[BLYNK] token empty; mirror disabled");
      warned = true;
    }
    vTaskDelay(pdMS_TO_TICKS(CLOUD_PERIOD_MS));
  }
}

void pushBlynk() {
  PetRecord snapshot[MAX_PETS] = {};
  if (xSemaphoreTake(registryMutex, pdMS_TO_TICKS(200)) != pdTRUE) {
    return;
  }
  for (int i = 0; i < MAX_PETS; i++) {
    snapshot[i] = registry[i];
  }
  xSemaphoreGive(registryMutex);

  for (int i = 0; i < MAX_PETS; i++) {
    PetRecord &record = snapshot[i];
    if (!record.used) continue;

    char value[96];
    snprintf(value, sizeof(value), "%s|FIX=%d|%.6f,%.6f|SAT=%d|BAT=%d",
             record.id, record.fix ? 1 : 0, record.lat, record.lng,
             record.sat, record.battery);

    String url = String("https://") + BLYNK_HOST +
                 "/external/api/update?token=" + BLYNK_TOKEN +
                 "&V" + String(i + 1) + "=" + urlEncode(value);

    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(5000);
    if (http.begin(client, url)) {
      int code = http.GET();
      if (code <= 0) {
        Serial.printf("[BLYNK] V%d failed: %s\n", i + 1,
                      http.errorToString(code).c_str());
      }
      http.end();
    }
  }
}

String urlEncode(const char *value) {
  String encoded;
  while (*value) {
    char c = *value++;
    if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '~') {
      encoded += c;
    } else {
      char hex[4];
      snprintf(hex, sizeof(hex), "%%%02X", (unsigned char)c);
      encoded += hex;
    }
  }
  return encoded;
}

// ---------------------------------------------------------------------------
// Status LED
// ---------------------------------------------------------------------------

void taskStatus(void *arg) {
  (void)arg;
  for (;;) {
    if (wifiUp) {
      digitalWrite(PIN_STATUS_LED, HIGH);
      vTaskDelay(pdMS_TO_TICKS(100));
      digitalWrite(PIN_STATUS_LED, LOW);
      vTaskDelay(pdMS_TO_TICKS(100));
      digitalWrite(PIN_STATUS_LED, HIGH);
      vTaskDelay(pdMS_TO_TICKS(100));
      digitalWrite(PIN_STATUS_LED, LOW);
      vTaskDelay(pdMS_TO_TICKS(1700));
    } else {
      digitalWrite(PIN_STATUS_LED, HIGH);
      vTaskDelay(pdMS_TO_TICKS(500));
      digitalWrite(PIN_STATUS_LED, LOW);
      vTaskDelay(pdMS_TO_TICKS(500));
    }
  }
}
