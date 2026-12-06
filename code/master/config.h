#pragma once

// ---------------------------------------------------------------------------
// Gateway node configuration
// ---------------------------------------------------------------------------

#define PIN_LORA_CS     5
#define PIN_LORA_RST    14
#define PIN_LORA_DIO0   2
#define PIN_LORA_SCK    18
#define PIN_LORA_MISO   19
#define PIN_LORA_MOSI   23

#define PIN_STATUS_LED  26

#define LORA_FREQUENCY      433000000L
#define LORA_SYNC_WORD      0xE1
#define LORA_TX_POWER       14
#define LORA_SPREADING      7
#define LORA_BANDWIDTH      125000L
#define LORA_CODING_RATE    5
#define LORA_PREAMBLE       8
#define LORA_CRC            true
#define LORA_INVERT_IQ      false
#define LORA_GAIN           0

#define MAX_PETS            4
#define PET_STALE_MS        30000
#define WIFI_RETRY_MS       10000
#define CLOUD_PERIOD_MS     10000
#define COMMAND_REPEATS     3
