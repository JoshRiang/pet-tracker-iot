# WhereIsMyDoggie

A long-range pet tracker built for the **Real Time Systems and Internet of Things** final project, Department of Electrical Engineering, Universitas Indonesia.

Two ESP32 collar nodes read GPS, send compact telemetry over LoRa, and relay each other's packets when one collar is out of range. A third ESP32 acts as the home gateway: it receives the packets, serves a small HTTP API, and can mirror the latest state to Blynk.

> **Status:** firmware and dashboard are implemented and compile for `esp32:esp32:esp32`. Hardware validation is still in progress; see [`report/`](report/) for the current test status. Photos will be added to [`docs/`](docs/) after the wiring is final.

## Repository layout

```text
code/
  common/protocol.h     shared LoRa packet parser/formatter
  pet/                  collar firmware (FreeRTOS)
  master/               gateway firmware (FreeRTOS)
website/                dashboard served next to the gateway
docs/                   wiring notes and photo placeholders
report/                 final report (PDF)
```

## System architecture

```text
        ┌──────────────┐        LoRa 433 MHz        ┌──────────────┐
        │ Collar P1    │ ─────────────────────────▶ │ Collar P2    │
        │ GPS + LED    │ ◀──── relay / command ──── │ GPS + buzzer │
        │ buzzer       │                            │              │
        └──────┬───────┘                            └──────┬───────┘
               │                                           │
               └─────────────── LoRa mesh ────────────────┘
                                   │
                                   ▼
                          ┌─────────────────┐
                          │ Gateway ESP32   │
                          │ Wi-Fi + HTTP    │
                          │ Blynk mirror    │
                          └────────┬────────┘
                                   │
                          ┌────────▼────────┐
                          │ Web dashboard   │
                          │ Leaflet + API   │
                          └─────────────────┘
```

## FreeRTOS design

Both firmware images use the same structure: one task owns the radio, one task owns GPS parsing, and the remaining tasks handle indicators, the console, Wi-Fi, and the web server. Tasks communicate through queues and a mutex-protected registry; no task calls `delay()` in a loop.

| Firmware | Task | Core | Priority | Responsibility |
|---|---|---:|---:|---|
| Collar | `TaskGps` | 0 | 2 | parse NMEA, publish a GPS snapshot under a mutex |
| Collar | `TaskRadio` | 1 | 4 | LoRa RX/TX, mesh relay, software-timer telemetry |
| Collar | `TaskLed` | 1 | 1 | non-blocking LED pattern from a queue |
| Collar | `TaskBuzzer` | 1 | 1 | non-blocking siren pattern from a queue |
| Collar | `TaskConsole` | 1 | 1 | serial menu; posts configuration to `TaskRadio` |
| Gateway | `TaskLoRa` | 1 | 4 | receive telemetry, transmit commands |
| Gateway | `TaskWeb` | 0 | 2 | Wi-Fi, mDNS, HTTP API |
| Gateway | `TaskCloud` | 0 | 1 | optional Blynk HTTPS mirror |
| Gateway | `TaskStatus` | 1 | 1 | Wi-Fi status LED |

The collar uses a FreeRTOS software timer for the five-second telemetry cadence. A hardware interrupt on `DIO0` wakes `TaskRadio` when a LoRa packet arrives; the task also polls the pin as a fallback.

## Wiring

The pin map follows the project guide. If your board is wired to the older prototype pins, change the values in [`code/pet/config.h`](code/pet/config.h).

| Module | Signal | ESP32 pin |
|---|---|---|
| LoRa SX1278 | NSS / CS | GPIO 5 |
| LoRa SX1278 | SCK | GPIO 18 |
| LoRa SX1278 | MISO | GPIO 19 |
| LoRa SX1278 | MOSI | GPIO 23 |
| LoRa SX1278 | RST | GPIO 14 |
| LoRa SX1278 | DIO0 | GPIO 2 |
| LoRa SX1278 | VCC / GND | 3V3 / GND |
| NEO-6M (collar only) | TX → ESP32 RX | GPIO 16 |
| NEO-6M (collar only) | RX ← ESP32 TX | GPIO 17 |
| NEO-6M | VCC / GND | 3V3 / GND |
| LED + 220 Ω (collar) | anode | GPIO 26 |
| Buzzer + 2N2222 (collar) | base / signal | GPIO 25 |
| Battery divider (collar) | midpoint | GPIO 34 |

The LoRa module is **3.3 V only**. Do not connect VCC to 5 V.

## Build

```bash
arduino-cli core install esp32:esp32
arduino-cli lib install "LoRa" "TinyGPSPlus" "ArduinoJson"

arduino-cli compile --fqbn esp32:esp32:esp32 code/pet
arduino-cli compile --fqbn esp32:esp32:esp32 code/master
```

For the second collar, compile with `-DPET_ID=\"P2\"` or edit `PET_ID` in `code/pet/config.h`.

Before flashing the gateway, copy the secrets template and fill in your network:

```bash
cp code/master/secrets.example.h code/master/secrets.h
```

`secrets.h` is git-ignored. Leave `BLYNK_TOKEN` empty to run the local dashboard only.

## Dashboard

The gateway serves JSON at `/api/pets` and accepts commands at `/api/command`. The static dashboard in `website/` talks to that API.

<p align="center">
  <img src="docs/images/dashboard.png" width="72%" alt="Desktop dashboard with map and collar list">
  <img src="docs/images/dashboard-mobile.png" width="24%" alt="Mobile dashboard at 390 pixels">
</p>

*The actual page served from `website/`, captured at desktop and 390 px mobile widths before a gateway was connected. This is the empty state: the map and collar cards fill in after the first LoRa packet. No sample data is injected.*

```bash
python3 -m http.server 8080 --directory website
```

Open `http://localhost:8080`, then set the gateway address in the settings dialog. If the gateway prints `192.168.1.20`, enter `http://192.168.1.20`. When mDNS works, `http://pet-tracker.local` is enough.

The dashboard is intentionally served over HTTP; a GitHub Pages HTTPS page cannot call an HTTP gateway because browsers block mixed content. Host it locally or serve it from the gateway network.

## LoRa packet format

```text
PET|ID=P1|SEQ=42|FIX=1|LAT=-6.362760|LNG=106.827050|SAT=8|BAT=87|HOP=0
CMD|TGT=P1|ACT=FIND|N=5
```

`FIX=0` means the coordinates are not valid. `HOP` is incremented by a relaying collar and capped at two hops. A collar ignores its own packets and de-duplicates relayed packets for 30 seconds.

## Team

Group 6:

- Otniel Kristian Sianturi: 2406401571
- Arkaan Pasya Seplitara: 2406408073
- Michael Christian: 2406348944
- Joshua Richardo Riangkamang: 2406361946

## License

MIT. See [`LICENSE`](LICENSE).
