/*
 * WhereIsMyDoggie - collar node
 *
 * FreeRTOS firmware for one pet collar. The application is split into four
 * independent tasks so that GPS parsing, LoRa traffic, indicator patterns, and
 * the serial console never block one another.
 *
 *  TaskGps       core 0, priority 2  - NMEA parser + shared GPS snapshot
 *  TaskRadio     core 1, priority 4  - LoRa RX/TX, mesh relay, telemetry timer
 *  TaskLed       core 1, priority 1  - non-blocking LED pattern
 *  TaskBuzzer    core 1, priority 1  - non-blocking ambulance pattern
 *  TaskConsole   core 1, priority 1  - serial menu, configuration queue
 *
 * Radio access is owned by TaskRadio. The console never touches SPI directly;
 * it posts a RadioCfg item to radioCfgQueue. That removes the need for a radio
 * mutex and keeps every LoRa call on one task.
 */

#include <Arduino.h>
#include <SPI.h>
#include <LoRa.h>
#include <TinyGPS++.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/timers.h>

#include "config.h"
#include "../common/protocol.h"

// ---------------------------------------------------------------------------
// Shared types
// ---------------------------------------------------------------------------

struct GpsSnapshot {
  bool fix;
  double lat;
  double lng;
  uint32_t sats;
  uint32_t chars;
  uint32_t ageMs;
};

struct RadioSettings {
  long frequency;
  uint8_t syncWord;
  int txPower;
  int spreadingFactor;
  long bandwidth;
  int codingRate;
  long preamble;
  bool crc;
  bool invertIq;
  int gain;
};

enum class RadioCfgType : uint8_t {
  REINIT,
  SYNC,
  POWER,
  SPREADING,
  BANDWIDTH,
  CODING,
  PREAMBLE,
  CRC,
  IQ,
  GAIN,
  IDLE,
  SLEEP,
  WAKE,
  SEND_TEXT,
  SEND_SERIES
};

struct RadioCfg {
  RadioCfgType type;
  long value;
  char text[64];
};

struct IndicatorCmd {
  uint8_t blinks;
  uint8_t cycles;
};

struct SeenEntry {
  bool used;
  char id[PROTO_ID_LEN];
  uint32_t seq;
  uint32_t atMs;
};

// ---------------------------------------------------------------------------
// Globals
// ---------------------------------------------------------------------------

TinyGPSPlus gps;
HardwareSerial gpsSerial(2);

SemaphoreHandle_t gpsMutex = nullptr;
SemaphoreHandle_t settingsMutex = nullptr;
SemaphoreHandle_t loraRxSem = nullptr;
SemaphoreHandle_t telemetrySem = nullptr;

QueueHandle_t radioCfgQueue = nullptr;
QueueHandle_t ledQueue = nullptr;
QueueHandle_t buzzerQueue = nullptr;

TimerHandle_t telemetryTimer = nullptr;

GpsSnapshot gpsSnapshot = {};
RadioSettings settings = {
    LORA_FREQUENCY,
    LORA_SYNC_WORD,
    LORA_TX_POWER,
    LORA_SPREADING,
    LORA_BANDWIDTH,
    LORA_CODING_RATE,
    LORA_PREAMBLE,
    LORA_CRC,
    LORA_INVERT_IQ,
    LORA_GAIN,
};

volatile bool radioReady = false;
volatile bool radioRxEnabled = true;
volatile bool useDummyGps = true;
volatile bool gpsAutoSend = true;

uint32_t telemetrySeq = 0;
uint32_t txCounter = 0;
uint32_t rxCounter = 0;

SeenEntry seenTable[16] = {};
uint8_t seenIndex = 0;

// Dummy GPS state, only touched by TaskGps.
double dummyBaseLat = -6.362760;
double dummyBaseLng = 106.827050;
double dummyLat = dummyBaseLat;
double dummyLng = dummyBaseLng;
uint32_t dummySats = 8;
uint32_t dummyStep = 0;
uint32_t dummyLastMs = 0;

const long validBandwidths[] = {
    7800, 10400, 15600, 20800, 31250, 41700, 62500, 125000, 250000, 500000};

// ---------------------------------------------------------------------------
// Function prototypes
// ---------------------------------------------------------------------------

void taskGps(void *arg);
void taskRadio(void *arg);
void taskLed(void *arg);
void taskBuzzer(void *arg);
void taskConsole(void *arg);

bool initLoRa();
void applyAllRadioSettings();
void startReceive();
void sendTelemetry();
void handleIncoming();
bool markSeen(const char *id, uint32_t seq);
void transmitRaw(const char *payload);
int readBatteryPercent();
void telemetryTimerCallback(TimerHandle_t timer);

void applyRadioCfg(const RadioCfg &cfg);
bool enqueueRadioCfg(RadioCfgType type, long value = 0, const char *text = nullptr);

void showMenu();
void processMenuChoice(char choice);
bool readLine(const char *prompt, char *out, size_t outLen);
long parseNumber(const char *text);
void showGpsStatus();
void showSettings();

// ---------------------------------------------------------------------------
// Setup
// ---------------------------------------------------------------------------

void setup() {
  Serial.begin(115200);
  delay(200);

  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LOW);
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);

  analogReadResolution(12);
  analogSetPinAttenuation(PIN_BATTERY, ADC_11db);

  gpsSerial.begin(GPS_BAUD, SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX);

  gpsMutex = xSemaphoreCreateMutex();
  settingsMutex = xSemaphoreCreateMutex();
  loraRxSem = xSemaphoreCreateBinary();
  telemetrySem = xSemaphoreCreateBinary();

  radioCfgQueue = xQueueCreate(8, sizeof(RadioCfg));
  ledQueue = xQueueCreate(4, sizeof(IndicatorCmd));
  buzzerQueue = xQueueCreate(4, sizeof(IndicatorCmd));

  telemetryTimer = xTimerCreate("telemetry", pdMS_TO_TICKS(TELEMETRY_PERIOD_MS),
                                pdTRUE, nullptr, telemetryTimerCallback);

  if (!initLoRa()) {
    Serial.println("[RADIO] LoRa init failed. Check 3V3, GND, and SPI wiring.");
  }

  xTaskCreatePinnedToCore(taskGps, "TaskGps", 4096, nullptr, 2, nullptr, 0);
  xTaskCreatePinnedToCore(taskRadio, "TaskRadio", 8192, nullptr, 4, nullptr, 1);
  xTaskCreatePinnedToCore(taskLed, "TaskLed", 2048, nullptr, 1, nullptr, 1);
  xTaskCreatePinnedToCore(taskBuzzer, "TaskBuzzer", 2048, nullptr, 1, nullptr, 1);
  xTaskCreatePinnedToCore(taskConsole, "TaskConsole", 4096, nullptr, 1, nullptr, 1);

  if (telemetryTimer != nullptr) {
    xTimerStart(telemetryTimer, 0);
  }

  IndicatorCmd bootLed = {1, 0};
  xQueueSend(ledQueue, &bootLed, pdMS_TO_TICKS(10));

  Serial.printf("[BOOT] %s | GPS UART2 RX=%d TX=%d | telemetry=%d ms\n",
                PET_ID, PIN_GPS_RX, PIN_GPS_TX, TELEMETRY_PERIOD_MS);
  showMenu();
}

void loop() {
  // All work lives in FreeRTOS tasks. The Arduino loop task stays idle.
  vTaskDelay(pdMS_TO_TICKS(1000));
}

// ---------------------------------------------------------------------------
// GPS task
// ---------------------------------------------------------------------------

void taskGps(void *arg) {
  (void)arg;
  GpsSnapshot snapshot = {};

  for (;;) {
    if (useDummyGps) {
      uint32_t now = millis();
      if (now - dummyLastMs >= 1000) {
        dummyLastMs = now;
        double angle = dummyStep * 0.35;
        dummyLat = dummyBaseLat + 0.000120 * sin(angle);
        dummyLng = dummyBaseLng + 0.000120 * cos(angle);
        dummySats = 7 + (dummyStep % 3);
        dummyStep++;
      }
      snapshot.fix = true;
      snapshot.lat = dummyLat;
      snapshot.lng = dummyLng;
      snapshot.sats = dummySats;
      snapshot.chars = 0;
      snapshot.ageMs = 0;
    } else {
      while (gpsSerial.available() > 0) {
        gps.encode(gpsSerial.read());
      }
      snapshot.chars = gps.charsProcessed();
      snapshot.sats = gps.satellites.isValid() ? gps.satellites.value() : 0;
      snapshot.ageMs = gps.location.age();
      snapshot.fix = gps.location.isValid() && snapshot.ageMs < 10000;
      snapshot.lat = snapshot.fix ? gps.location.lat() : 0.0;
      snapshot.lng = snapshot.fix ? gps.location.lng() : 0.0;
    }

    if (xSemaphoreTake(gpsMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      gpsSnapshot = snapshot;
      xSemaphoreGive(gpsMutex);
    }

    vTaskDelay(pdMS_TO_TICKS(GPS_POLL_MS));
  }
}

// ---------------------------------------------------------------------------
// Radio task
// ---------------------------------------------------------------------------

void taskRadio(void *arg) {
  (void)arg;
  RadioCfg cfg;

  for (;;) {
    while (xQueueReceive(radioCfgQueue, &cfg, 0) == pdTRUE) {
      applyRadioCfg(cfg);
    }

    if (radioReady) {
      bool event = (xSemaphoreTake(loraRxSem, 0) == pdTRUE);
      if (event || digitalRead(PIN_LORA_DIO0) == HIGH) {
        handleIncoming();
      }
      if (xSemaphoreTake(telemetrySem, 0) == pdTRUE && gpsAutoSend) {
        sendTelemetry();
      }
    }

    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

bool initLoRa() {
  LoRa.setPins(PIN_LORA_CS, PIN_LORA_RST, PIN_LORA_DIO0);
  if (!LoRa.begin(LORA_FREQUENCY)) {
    radioReady = false;
    return false;
  }

  applyAllRadioSettings();
  radioRxEnabled = true;
  radioReady = true;
  LoRa.receive();

  Serial.printf("[RADIO] SX1278 ready at %.3f MHz, SF%d, BW%ld, CR4/%d\n",
                LORA_FREQUENCY / 1E6, settings.spreadingFactor,
                settings.bandwidth, settings.codingRate);
  return true;
}

void applyAllRadioSettings() {
  LoRa.setTxPower(settings.txPower);
  LoRa.setSpreadingFactor(settings.spreadingFactor);
  LoRa.setSignalBandwidth(settings.bandwidth);
  LoRa.setCodingRate4(settings.codingRate);
  LoRa.setPreambleLength(settings.preamble);
  LoRa.setSyncWord(settings.syncWord);
  if (settings.crc) {
    LoRa.enableCrc();
  } else {
    LoRa.disableCrc();
  }
  if (settings.invertIq) {
    LoRa.enableInvertIQ();
  } else {
    LoRa.disableInvertIQ();
  }
  LoRa.setGain(settings.gain);
}

void startReceive() {
  if (radioReady && radioRxEnabled) {
    LoRa.receive();
  }
}

void sendTelemetry() {
  if (!radioReady || !radioRxEnabled) return;

  GpsSnapshot snapshot = {};
  if (xSemaphoreTake(gpsMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    snapshot = gpsSnapshot;
    xSemaphoreGive(gpsMutex);
  }

  PetPacket packet = {};
  protoCopy(packet.id, sizeof(packet.id), PET_ID);
  packet.seq = ++telemetrySeq;
  packet.fix = snapshot.fix;
  packet.lat = snapshot.fix ? (float)snapshot.lat : 0.0f;
  packet.lng = snapshot.fix ? (float)snapshot.lng : 0.0f;
  packet.sat = (int)snapshot.sats;
  packet.battery = readBatteryPercent();
  packet.hop = 0;

  char payload[PROTO_MAX_PAYLOAD];
  protoFormatPet(payload, sizeof(payload), packet);
  transmitRaw(payload);
  startReceive();
}

void handleIncoming() {
  int packetSize = LoRa.parsePacket();
  if (packetSize <= 0) {
    startReceive();
    return;
  }

  char payload[PROTO_MAX_PAYLOAD];
  int length = 0;
  while (LoRa.available() > 0 && length < (int)sizeof(payload) - 1) {
    payload[length++] = (char)LoRa.read();
  }
  payload[length] = '\0';

  rxCounter++;
  int rssi = LoRa.packetRssi();
  float snr = LoRa.packetSnr();

  Serial.printf("\n[RX #%lu] %s\n", (unsigned long)rxCounter, payload);
  Serial.printf("       RSSI=%d dBm  SNR=%.2f dB  len=%d\n", rssi, snr, packetSize);

  PetPacket pet;
  PetCommand command;

  if (protoParsePet(payload, pet)) {
    if (strcasecmp(pet.id, PET_ID) != 0 && pet.hop < MESH_MAX_HOPS &&
        markSeen(pet.id, pet.seq)) {
      pet.hop++;
      char relayed[PROTO_MAX_PAYLOAD];
      protoFormatPet(relayed, sizeof(relayed), pet);
      transmitRaw(relayed);
      Serial.printf("[MESH] relayed %s seq=%lu hop=%u\n",
                    pet.id, (unsigned long)pet.seq, (unsigned)pet.hop);
    }
  } else if (protoParseCommand(payload, command)) {
    if (protoTargetMatches(command.target, PET_ID)) {
      IndicatorCmd led = {static_cast<uint8_t>(command.count > 0 ? command.count : 5), 0};
      IndicatorCmd buzzer = {0, static_cast<uint8_t>(command.count > 0 ? command.count : 4)};

      if (strcasecmp(command.action, "FIND") == 0) {
        xQueueSend(ledQueue, &led, 0);
        xQueueSend(buzzerQueue, &buzzer, 0);
        Serial.printf("[CMD] FIND for %s (%d cycles)\n", command.target, command.count);
      } else if (strcasecmp(command.action, "LED") == 0) {
        xQueueSend(ledQueue, &led, 0);
      } else if (strcasecmp(command.action, "BUZZER") == 0) {
        xQueueSend(buzzerQueue, &buzzer, 0);
      }
    }
  }

  startReceive();
}

bool markSeen(const char *id, uint32_t seq) {
  uint32_t now = millis();
  for (size_t i = 0; i < sizeof(seenTable) / sizeof(seenTable[0]); i++) {
    SeenEntry &entry = seenTable[i];
    if (!entry.used) continue;
    if (strcasecmp(entry.id, id) == 0 && entry.seq == seq &&
        now - entry.atMs < MESH_DEDUPE_MS) {
      return false;
    }
  }

  SeenEntry &slot = seenTable[seenIndex];
  slot.used = true;
  protoCopy(slot.id, sizeof(slot.id), id);
  slot.seq = seq;
  slot.atMs = now;
  seenIndex = (seenIndex + 1) % (sizeof(seenTable) / sizeof(seenTable[0]));
  return true;
}

void transmitRaw(const char *payload) {
  if (!radioReady) return;
  LoRa.idle();
  LoRa.beginPacket();
  LoRa.print(payload);
  LoRa.endPacket();
  txCounter++;
  Serial.printf("[TX #%lu | %d dBm] %s\n", (unsigned long)txCounter,
                settings.txPower, payload);
}

int readBatteryPercent() {
  uint32_t millivolts = analogReadMilliVolts(PIN_BATTERY);
  float batteryVoltage = (millivolts / 1000.0f) * BATTERY_DIVIDER;
  float ratio = (batteryVoltage - BATTERY_EMPTY_V) /
                (BATTERY_FULL_V - BATTERY_EMPTY_V);
  int percent = (int)(ratio * 100.0f);
  if (percent < 0) percent = 0;
  if (percent > 100) percent = 100;
  return percent;
}

void telemetryTimerCallback(TimerHandle_t timer) {
  (void)timer;
  xSemaphoreGive(telemetrySem);
}

// ---------------------------------------------------------------------------
// Radio configuration queue consumer
// ---------------------------------------------------------------------------

void applyRadioCfg(const RadioCfg &cfg) {
  if (xSemaphoreTake(settingsMutex, portMAX_DELAY) != pdTRUE) {
    return;
  }

  switch (cfg.type) {
    case RadioCfgType::REINIT:
      radioReady = false;
      initLoRa();
      break;

    case RadioCfgType::SYNC:
      settings.syncWord = (uint8_t)cfg.value;
      LoRa.idle();
      LoRa.setSyncWord(settings.syncWord);
      startReceive();
      break;

    case RadioCfgType::POWER:
      settings.txPower = (int)cfg.value;
      LoRa.idle();
      LoRa.setTxPower(settings.txPower);
      startReceive();
      break;

    case RadioCfgType::SPREADING:
      settings.spreadingFactor = (int)cfg.value;
      LoRa.idle();
      LoRa.setSpreadingFactor(settings.spreadingFactor);
      startReceive();
      break;

    case RadioCfgType::BANDWIDTH:
      settings.bandwidth = cfg.value;
      LoRa.idle();
      LoRa.setSignalBandwidth(settings.bandwidth);
      startReceive();
      break;

    case RadioCfgType::CODING:
      settings.codingRate = (int)cfg.value;
      LoRa.idle();
      LoRa.setCodingRate4(settings.codingRate);
      startReceive();
      break;

    case RadioCfgType::PREAMBLE:
      settings.preamble = cfg.value;
      LoRa.idle();
      LoRa.setPreambleLength(settings.preamble);
      startReceive();
      break;

    case RadioCfgType::CRC:
      settings.crc = (cfg.value < 0) ? !settings.crc : (cfg.value != 0);
      LoRa.idle();
      if (settings.crc) LoRa.enableCrc(); else LoRa.disableCrc();
      startReceive();
      break;

    case RadioCfgType::IQ:
      settings.invertIq = (cfg.value < 0) ? !settings.invertIq : (cfg.value != 0);
      LoRa.idle();
      if (settings.invertIq) LoRa.enableInvertIQ(); else LoRa.disableInvertIQ();
      startReceive();
      break;

    case RadioCfgType::GAIN:
      settings.gain = (int)cfg.value;
      LoRa.idle();
      LoRa.setGain(settings.gain);
      startReceive();
      break;

    case RadioCfgType::IDLE:
      LoRa.idle();
      radioRxEnabled = false;
      Serial.println("[RADIO] idle");
      break;

    case RadioCfgType::SLEEP:
      LoRa.sleep();
      radioRxEnabled = false;
      Serial.println("[RADIO] sleep");
      break;

    case RadioCfgType::WAKE:
      LoRa.idle();
      radioRxEnabled = true;
      startReceive();
      Serial.println("[RADIO] receive");
      break;

    case RadioCfgType::SEND_TEXT:
      transmitRaw(cfg.text);
      startReceive();
      break;

    case RadioCfgType::SEND_SERIES: {
      int powers[] = {10, 14, 18};
      int oldPower = settings.txPower;
      for (int i = 0; i < 3; i++) {
        settings.txPower = powers[i];
        LoRa.idle();
        LoRa.setTxPower(settings.txPower);
        char payload[PROTO_MAX_PAYLOAD];
        snprintf(payload, sizeof(payload), "%s|TX=%ddBm|#%lu",
                 cfg.text[0] ? cfg.text : "P?", settings.txPower,
                 (unsigned long)(txCounter + 1));
        transmitRaw(payload);
        vTaskDelay(pdMS_TO_TICKS(3000));
      }
      settings.txPower = oldPower;
      LoRa.idle();
      LoRa.setTxPower(settings.txPower);
      startReceive();
      break;
    }
  }

  xSemaphoreGive(settingsMutex);
}

bool enqueueRadioCfg(RadioCfgType type, long value, const char *text) {
  RadioCfg cfg = {};
  cfg.type = type;
  cfg.value = value;
  if (text != nullptr) {
    protoCopy(cfg.text, sizeof(cfg.text), text);
  }
  return xQueueSend(radioCfgQueue, &cfg, pdMS_TO_TICKS(50)) == pdTRUE;
}

// ---------------------------------------------------------------------------
// LED and buzzer tasks
// ---------------------------------------------------------------------------

void taskLed(void *arg) {
  (void)arg;
  IndicatorCmd cmd;

  for (;;) {
    if (xQueueReceive(ledQueue, &cmd, portMAX_DELAY) == pdTRUE) {
      for (uint8_t i = 0; i < cmd.blinks; i++) {
        digitalWrite(PIN_LED, HIGH);
        vTaskDelay(pdMS_TO_TICKS(300));
        digitalWrite(PIN_LED, LOW);
        vTaskDelay(pdMS_TO_TICKS(300));
      }
    }
  }
}

void taskBuzzer(void *arg) {
  (void)arg;
  IndicatorCmd cmd;

  for (;;) {
    if (xQueueReceive(buzzerQueue, &cmd, portMAX_DELAY) == pdTRUE) {
      for (uint8_t i = 0; i < cmd.cycles; i++) {
        tone(PIN_BUZZER, 950);
        vTaskDelay(pdMS_TO_TICKS(450));
        tone(PIN_BUZZER, 700);
        vTaskDelay(pdMS_TO_TICKS(450));
      }
      noTone(PIN_BUZZER);
      digitalWrite(PIN_BUZZER, LOW);
    }
  }
}

// ---------------------------------------------------------------------------
// Console task
// ---------------------------------------------------------------------------

void taskConsole(void *arg) {
  (void)arg;
  showMenu();

  for (;;) {
    if (Serial.available() > 0) {
      char choice = (char)Serial.read();
      if (choice == '\n' || choice == '\r' || choice == ' ') {
        vTaskDelay(pdMS_TO_TICKS(10));
        continue;
      }
      processMenuChoice(choice);
      showMenu();
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

void showMenu() {
  Serial.println("\n--- WhereIsMyDoggie collar menu ---");
  Serial.println("a. Re-init LoRa          b. Sync word");
  Serial.println("c. TX power              d. Spreading factor");
  Serial.println("e. Bandwidth             f. Coding rate");
  Serial.println("g. Preamble              h. Toggle CRC");
  Serial.println("i. Toggle invert IQ      j. Gain");
  Serial.println("k. Idle                  l. Sleep");
  Serial.println("m. Send text             n. Send power series");
  Serial.println("p. Pause/resume telemetry");
  Serial.println("w. Toggle dummy GPS      v. GPS status");
  Serial.println("t. Test LED              u. Test buzzer");
  Serial.println("s. Show settings");
  Serial.print("Select: ");
}

void processMenuChoice(char choice) {
  char input[64];

  switch (choice) {
    case 'a':
      enqueueRadioCfg(RadioCfgType::REINIT);
      break;

    case 'b':
      if (!readLine("Sync word (0-255):", input, sizeof(input))) return;
      enqueueRadioCfg(RadioCfgType::SYNC, parseNumber(input));
      break;

    case 'c':
      if (!readLine("TX power (2-20 dBm):", input, sizeof(input))) return;
      enqueueRadioCfg(RadioCfgType::POWER, parseNumber(input));
      break;

    case 'd':
      if (!readLine("Spreading factor (6-12):", input, sizeof(input))) return;
      enqueueRadioCfg(RadioCfgType::SPREADING, parseNumber(input));
      break;

    case 'e':
      if (!readLine("Bandwidth in Hz (7800..500000):", input, sizeof(input))) return;
      enqueueRadioCfg(RadioCfgType::BANDWIDTH, parseNumber(input));
      break;

    case 'f':
      if (!readLine("Coding rate denominator (5-8):", input, sizeof(input))) return;
      enqueueRadioCfg(RadioCfgType::CODING, parseNumber(input));
      break;

    case 'g':
      if (!readLine("Preamble length (6-65535):", input, sizeof(input))) return;
      enqueueRadioCfg(RadioCfgType::PREAMBLE, parseNumber(input));
      break;

    case 'h':
      enqueueRadioCfg(RadioCfgType::CRC, -1);
      break;

    case 'i':
      enqueueRadioCfg(RadioCfgType::IQ, -1);
      break;

    case 'j':
      if (!readLine("Gain (0=AGC, 1-6 manual):", input, sizeof(input))) return;
      enqueueRadioCfg(RadioCfgType::GAIN, parseNumber(input));
      break;

    case 'k':
      enqueueRadioCfg(RadioCfgType::IDLE);
      break;

    case 'l':
      enqueueRadioCfg(RadioCfgType::SLEEP);
      break;

    case 'm':
      if (!readLine("Text to send:", input, sizeof(input))) return;
      enqueueRadioCfg(RadioCfgType::SEND_TEXT, 0, input);
      break;

    case 'n':
      if (!readLine("Point label (P1, P2, ...):", input, sizeof(input))) return;
      enqueueRadioCfg(RadioCfgType::SEND_SERIES, 0, input);
      break;

    case 'p':
      gpsAutoSend = !gpsAutoSend;
      if (telemetryTimer != nullptr) {
        if (gpsAutoSend) xTimerStart(telemetryTimer, 0);
        else xTimerStop(telemetryTimer, 0);
      }
      Serial.printf("[GPS] telemetry %s\n", gpsAutoSend ? "ON" : "OFF");
      break;

    case 'w':
      useDummyGps = !useDummyGps;
      Serial.printf("[GPS] source = %s\n", useDummyGps ? "DUMMY" : "NEO-6M");
      break;

    case 'v':
      showGpsStatus();
      break;

    case 't': {
      IndicatorCmd cmd = {3, 0};
      xQueueSend(ledQueue, &cmd, 0);
      break;
    }

    case 'u': {
      IndicatorCmd cmd = {0, 2};
      xQueueSend(buzzerQueue, &cmd, 0);
      break;
    }

    case 's':
      showSettings();
      break;

    default:
      Serial.println("Invalid choice.");
      break;
  }
}

bool readLine(const char *prompt, char *out, size_t outLen) {
  Serial.println(prompt);
  size_t index = 0;
  uint32_t started = millis();

  while (millis() - started < 30000) {
    while (Serial.available() > 0) {
      char c = (char)Serial.read();
      if (c == '\r' || c == '\n') {
        out[index] = '\0';
        return index > 0;
      }
      if (index + 1 < outLen) {
        out[index++] = c;
      }
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }

  out[0] = '\0';
  Serial.println("[TIMEOUT]");
  return false;
}

long parseNumber(const char *text) {
  return strtol(text, nullptr, 0);
}

void showGpsStatus() {
  GpsSnapshot snapshot = {};
  if (xSemaphoreTake(gpsMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    snapshot = gpsSnapshot;
    xSemaphoreGive(gpsMutex);
  }

  Serial.println("\n--- GPS status ---");
  Serial.printf("Source    : %s\n", useDummyGps ? "DUMMY" : "NEO-6M UART2");
  Serial.printf("Fix       : %s\n", snapshot.fix ? "YES" : "NO");
  Serial.printf("Satellites: %lu\n", (unsigned long)snapshot.sats);
  Serial.printf("Latitude  : %.6f\n", snapshot.lat);
  Serial.printf("Longitude : %.6f\n", snapshot.lng);
  Serial.printf("Chars     : %lu\n", (unsigned long)snapshot.chars);
  Serial.printf("Age       : %lu ms\n", (unsigned long)snapshot.ageMs);
}

void showSettings() {
  RadioSettings copy;
  if (xSemaphoreTake(settingsMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    copy = settings;
    xSemaphoreGive(settingsMutex);
  } else {
    return;
  }

  Serial.println("\n--- Radio settings ---");
  Serial.printf("Frequency : %.3f MHz\n", copy.frequency / 1E6);
  Serial.printf("Sync word : 0x%02X\n", copy.syncWord);
  Serial.printf("TX power  : %d dBm\n", copy.txPower);
  Serial.printf("SF        : %d\n", copy.spreadingFactor);
  Serial.printf("Bandwidth : %ld Hz\n", copy.bandwidth);
  Serial.printf("Coding    : 4/%d\n", copy.codingRate);
  Serial.printf("Preamble  : %ld\n", copy.preamble);
  Serial.printf("CRC       : %s\n", copy.crc ? "ON" : "OFF");
  Serial.printf("Invert IQ : %s\n", copy.invertIq ? "ON" : "OFF");
  Serial.printf("Gain      : %s\n", copy.gain == 0 ? "AGC" : "manual");
  Serial.printf("RX        : %s\n", radioRxEnabled ? "ON" : "OFF");
  Serial.printf("Telemetry : %s (%d ms)\n", gpsAutoSend ? "ON" : "OFF",
                TELEMETRY_PERIOD_MS);
}
