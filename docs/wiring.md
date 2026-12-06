# Wiring notes

## Collar node

| Component | Component pin | ESP32 pin | Note |
|---|---|---|---|
| LoRa Ra-02 / SX1278 | NSS / CS | GPIO 5 | SPI chip select |
| LoRa | SCK | GPIO 18 | SPI clock |
| LoRa | MISO | GPIO 19 | SPI data out |
| LoRa | MOSI | GPIO 23 | SPI data in |
| LoRa | RST | GPIO 14 | reset |
| LoRa | DIO0 | GPIO 2 | packet interrupt |
| LoRa | VCC | 3V3 | **never 5 V** |
| LoRa | GND | GND | common ground |
| NEO-6M | TX | GPIO 16 | GPS TX → ESP32 RX |
| NEO-6M | RX | GPIO 17 | ESP32 TX → GPS RX |
| NEO-6M | VCC | 3V3 | |
| NEO-6M | GND | GND | |
| LED | anode through 220 Ω | GPIO 26 | active high |
| Buzzer + 2N2222 | base through 1 kΩ | GPIO 25 | active high |
| Battery divider | midpoint | GPIO 34 | 100 kΩ + 100 kΩ to GND |

## Gateway node

The gateway uses the same LoRa pin map, plus:

| Component | ESP32 pin |
|---|---|
| Status LED | GPIO 26 |
| LoRa VCC | 3V3 |
| LoRa GND | GND |

## Power

- Collar: LiPo 3.7 V → TP4056 → HT7333 / AMS1117 3.3 V → ESP32 and peripherals.
- Gateway: USB power supply or power bank.
- The ESP32 ADC on GPIO 34 is input-only; the battery divider must not exceed 3.3 V.

## Legacy prototype pins

The first prototype used GPIO 32/33 for GPS and GPIO 27 for the buzzer. The firmware in this repository follows the project guide (GPIO 16/17 and GPIO 25). If your harness still uses the older pins, edit `code/pet/config.h` before flashing.
