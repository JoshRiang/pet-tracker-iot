#pragma once

// ---------------------------------------------------------------------------
// Collar node configuration
// ---------------------------------------------------------------------------
// Change PET_ID to "P2" for the second collar. Every other setting is shared
// by both collars and must match the gateway radio configuration.
// ---------------------------------------------------------------------------

#ifndef PET_ID
#define PET_ID "P1"
#endif

// LoRa SX1278 / Ra-02 wiring (same on both collars and the gateway)
#define PIN_LORA_CS     5
#define PIN_LORA_RST    14
#define PIN_LORA_DIO0   2
#define PIN_LORA_SCK    18
#define PIN_LORA_MISO   19
#define PIN_LORA_MOSI   23

// NEO-6M is connected to UART2. The guide wires GPS TX -> GPIO16 and
// GPS RX -> GPIO17, so these are crossed at the ESP32 side.
#define PIN_GPS_RX      16
#define PIN_GPS_TX      17
#define GPS_BAUD        9600

// Collar peripherals
#define PIN_LED         26
#define PIN_BUZZER      25
#define PIN_BATTERY     34

// Radio parameters. These must match the gateway exactly.
#define LORA_FREQUENCY      433000000L
#define LORA_SYNC_WORD      0xE1
#define LORA_TX_POWER       10
#define LORA_SPREADING      7
#define LORA_BANDWIDTH      125000L
#define LORA_CODING_RATE    5
#define LORA_PREAMBLE       8
#define LORA_CRC            true
#define LORA_INVERT_IQ      false
#define LORA_GAIN           0

// Application timing
#define TELEMETRY_PERIOD_MS 5000
#define GPS_POLL_MS         20
#define MESH_MAX_HOPS       2
#define MESH_DEDUPE_MS      30000

// Battery divider: two equal 100 kOhm resistors, so the ADC sees Vbat / 2.
#define BATTERY_DIVIDER     2.0f
#define BATTERY_EMPTY_V     3.30f
#define BATTERY_FULL_V      4.20f
