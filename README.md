# IoT-Based Low-Voltage Overhead Line Breakage & Fault Detection System

**ESP32 · LoRa (433 MHz) · GPS · Sensor Monitoring · Relay Interface · IoT Backend**

> An academic prototype for monitoring electrical current and conductor inclination, transmitting measurements over LoRa, evaluating threshold-based fault conditions at a receiver, and reporting the result to an HTTP backend.

![System architecture](assets/system_architecture.svg)

[![Platform](https://img.shields.io/badge/Platform-ESP32-blue)]()
[![Radio](https://img.shields.io/badge/Radio-LoRa%20433%20MHz-green)]()
[![Firmware](https://img.shields.io/badge/Firmware-Arduino%20C%2B%2B-orange)]()
[![Backend](https://img.shields.io/badge/Backend-Python%20Flask-lightgrey)]()
[![Status](https://img.shields.io/badge/Status-Prototype-yellow)]()

---

## Contents

- [1. Project overview](#1-project-overview)
- [2. How it works](#2-how-it-works)
- [3. System architecture](#3-system-architecture)
- [4. Hardware](#4-hardware)
- [5. Receiver pin map](#5-receiver-pin-map)
- [6. LoRa packet format](#6-lora-packet-format)
- [7. Fault decision logic](#7-fault-decision-logic)
- [8. Backend API](#8-backend-api)
- [9. Repository structure](#9-repository-structure)
- [10. Getting started](#10-getting-started)
- [11. Testing checklist](#11-testing-checklist)
- [12. Limitations and safety](#12-limitations-and-safety)
- [13. Future development](#13-future-development)
- [14. Photos and project evidence](#14-photos-and-project-evidence)

## 1. Project overview

Conventional low-voltage overhead-line fault identification can depend on field inspection or reports from consumers. This project explores a distributed embedded monitoring approach.

A remote monitoring node measures electrical current and conductor inclination. It packages the readings with GPS coordinates and transmits them to a central ESP32 receiver using a LoRa radio link. The receiver independently evaluates the measurements against configured thresholds, indicates a detected abnormal condition, sends a logic signal to an external relay-control interface, and posts the readings to a backend over Wi-Fi.

### Objectives

- Monitor current and conductor inclination.
- Send measurements wirelessly using LoRa.
- Associate readings with GPS coordinates.
- Evaluate fault conditions at the receiver.
- Provide local LED indication and a relay-control logic output.
- Send readings and status to an HTTP backend for logging or dashboard integration.

**Implementation boundary:** the supplied receiver firmware implements LoRa reception, threshold evaluation, LED/output control, and HTTP POST. The transmitter firmware is a hardware-integration template because the exact current-sensor model, calibration, MPU6050 configuration, GPS module and wiring were not specified. The Flask backend is a starter API.

## 2. How it works

```text
  FIELD / TRANSMITTER NODE                  RECEIVER / CONTROL NODE
  ┌────────────────────────┐               ┌────────────────────────┐
  │ Current sensor         │               │ ESP32                  │
  │ Tilt sensor (MPU6050)  │               │                        │
  │ GPS receiver           │               │ LoRa packet reception  │
  └───────────┬────────────┘               │ CSV parsing            │
              │                            │ Threshold evaluation   │
  ┌───────────▼────────────┐   LoRa 433 MHz │                        │
  │ ESP32 transmitter     │ ─────────────► │ LED + GPIO control     │
  │ Sensor acquisition    │                └───────────┬────────────┘
  │ CSV packet creation   │                            │
  └────────────────────────┘                  ┌─────────┴─────────┐
                                              │                   │
                                         8051 / driver        Wi-Fi + HTTP
                                              │                   │
                                           Relay*             Flask API
                                                                  │
                                                           Data storage /
                                                           dashboard (add-on)
```

`*` Relay switching is performed by a properly rated external driver and isolation/protection arrangement. ESP32 GPIO must not drive a relay coil directly.

## 3. System architecture

### Transmitter node

Expected functions:

1. Read current sensor.
2. Read inclination from an accelerometer/gyroscope.
3. Obtain latitude and longitude from GPS.
4. Format a CSV packet.
5. Transmit the packet over LoRa.

### Receiver node

Implemented receiver behavior:

1. Listen for LoRa packets at 433 MHz.
2. Parse `current,angle,status,latitude,longitude`.
3. Ignore the transmitter's status field for final classification.
4. Compare current and angle with local thresholds.
5. Set the alert LED and relay-interface GPIO.
6. Send JSON data to the backend when Wi-Fi is connected.

### Backend

The Python Flask API accepts JSON at `POST /api/data`. The starter implementation validates required fields and appends received records to a local JSON Lines file (`data/measurements.jsonl`).

## 4. Hardware

| Block | Component / function |
|---|---|
| Main controller | ESP32 development board / compatible ESP32 module |
| Radio | SX1278-based LoRa module, 433 MHz |
| Current sensing | Current sensor (exact model and calibration to be specified) |
| Inclination | MPU6050 or equivalent IMU |
| Position | GPS receiver |
| Relay control | 8051 input or external relay-driver interface |
| Indication | LED with series resistor |
| Power | Regulated supplies appropriate to each module |

### Power and decoupling notes

- Supply the ESP32 and SX1278 module using the voltage specified by the exact board/module manufacturer (typically 3.3 V logic and supply for bare SX1278 modules).
- Place a 100 nF ceramic bypass capacitor close to each module's supply pins.
- A 10 µF electrolytic or ceramic bulk capacitor near the radio/MCU supply entry can help with transient load changes.
- Observe electrolytic capacitor polarity and voltage rating.
- Keep relay-coil supply current out of sensitive MCU/radio supply paths where practical.
- Add a flyback diode across a DC relay coil when using a suitable transistor driver, with polarity and driver topology checked against the schematic.
- Use a separate, appropriately rated relay driver; do not drive a relay coil from an ESP32 GPIO.

## 5. Receiver pin map

The table below reproduces the pin assignments in the supplied receiver sketch. **Verify these against the exact ESP32 variant and PCB before using them.** GPIO 6–11 are connected to flash on many classic ESP32 modules; GPIO 9, 10 and 11 may therefore be unavailable on those boards. The supplied mapping must not be assumed safe for every ESP32.

| LoRa module signal | Receiver ESP32 GPIO | Firmware definition |
|---|---:|---|
| SCK | 12 | `SPI.begin(12, 13, 11, 10)` |
| MISO | 13 | `SPI.begin(12, 13, 11, 10)` |
| MOSI | 11 | `SPI.begin(12, 13, 11, 10)` |
| NSS / CS | 10 | `SS` |
| RESET | 9 | `RST` |
| DIO0 | 14 | `DIO0` |
| Alert LED | 2 | `ALERT_LED` |
| Relay-interface logic output | 4 | `SIGNAL_PIN` |

The GPIO4 output is a **logic command**, not a relay-coil drive output. Confirm the receiving 8051 input voltage and use a suitable level-shifting/transistor interface. Ensure a common reference ground only where appropriate for the chosen non-isolated interface; use galvanic isolation where the safety design requires it.

## 6. LoRa packet format

The receiver expects five comma-separated fields:

```text
current,angle,status,latitude,longitude
```

Example:

```text
0.035,18.5,NORMAL,11.450000,77.680000
```

| Field | Meaning | Unit / type |
|---|---|---|
| `current` | Measured current | A |
| `angle` | Inclination measurement | degrees |
| `status` | Transmitter-reported status; not used for receiver decision | text |
| `latitude` | GPS latitude | decimal degrees |
| `longitude` | GPS longitude | decimal degrees |

Both transmitter and receiver must use compatible radio settings: frequency, spreading factor, bandwidth, coding rate, sync word and other LoRa parameters. The sample code uses the library defaults except for the frequency; configure both ends identically.

## 7. Fault decision logic

Default intended thresholds:

- `CURRENT_MIN = 0.05 A`
- `ANGLE_LIMIT = 15.0°`

```text
                ┌─────────────────────┐
                │ Receive valid packet│
                └──────────┬──────────┘
                           │
                ┌──────────▼──────────┐
                │ current < 0.05 A ?  │
                └──────┬────────┬─────┘
                     YES        NO
                      │          │
                      ▼          ▼
                 ┌────────┐  ┌────────────────┐
                 │ DANGER │  │ angle > 15° ?  │
                 └───┬────┘  └────┬─────┬─────┘
                     │           YES    NO
                     │            │      │
                     │            ▼      ▼
                     │        ┌────────┐ ┌────────┐
                     └───────►│ DANGER │ │ NORMAL │
                              └────────┘ └────────┘
```

Equivalent rule:

```cpp
danger = (current < CURRENT_MIN) || (angle > ANGLE_LIMIT);
```

| Current | Angle | Receiver classification |
|---|---|---|
| ≥ 0.05 A | ≤ 15° | NORMAL |
| < 0.05 A | ≤ 15° | DANGER |
| ≥ 0.05 A | > 15° | DANGER |
| < 0.05 A | > 15° | DANGER |

The current threshold is configurable. A low-current reading can also occur under a legitimate no-load condition; therefore it is not, by itself, proof of a broken conductor. Thresholds must be validated against the actual line, sensor, load and operating environment.

## 8. Backend API

### Endpoint

```http
POST /api/data
Content-Type: application/json
```

### Example request body

```json
{
  "current": 0.035,
  "angle": 18.50,
  "status": "DANGER",
  "lat": 11.450000,
  "lon": 77.680000,
  "relay_state": 1
}
```

### Response

On successful validation and storage, the starter backend returns HTTP `201` with a JSON confirmation.

The backend stores one JSON object per line in `backend/data/measurements.jsonl`. This is a lightweight prototype storage method, not a production database.

## 9. Repository structure

```text
low-voltage-line-fault-detection-system/
├── README.md
├── firmware/
│   ├── receiver/
│   │   └── receiver.cpp
│   └── transmitter/
│       └── transmitter_template.cpp
├── backend/
│   ├── app.py
│   └── requirements.txt
├── docs/
│   ├── communication_protocol.md
│   └── hardware_notes.md
├── assets/
│   └── system_architecture.svg
├── hardware/
│   ├── receiver_pcb/
│   └── transmitter_pcb/
└── .gitignore
```

Add actual schematic, PCB, Gerber, BOM and prototype photographs to the relevant folders when ready. Do not commit Wi-Fi credentials, API secrets or private network details.

## 10. Getting started

### A. Receiver firmware

1. Install Arduino IDE and the ESP32 board package.
2. Install the **LoRa by Sandeep Mistry** library.
3. Open `firmware/receiver/receiver.cpp` in an Arduino project, or rename/copy it to the main `.ino` file in a sketch folder.
4. Create a local `secrets.h` based on `secrets.example.h` if using the supplied configuration pattern, and enter your Wi-Fi SSID, password and backend URL.
5. Check the ESP32 variant and pin mapping carefully.
6. Set the same LoRa radio parameters on transmitter and receiver.
7. Compile, upload and test with the radio disconnected from any live electrical equipment.

### B. Transmitter firmware template

`firmware/transmitter/transmitter_template.cpp` shows the packet format and LoRa transmit flow. It contains clearly marked sensor integration functions. Complete these functions for the actual current sensor, IMU and GPS hardware before treating the transmitter as operational.

### C. Python backend

Requires Python 3.9 or later.

```bash
cd backend
python -m venv .venv
```

Activate the environment:

```bash
# Windows PowerShell
.venv\Scripts\Activate.ps1

# Linux / macOS
source .venv/bin/activate
```

Install dependencies and start the API:

```bash
pip install -r requirements.txt
python app.py
```

By default, the API listens on port `5000`. For ESP32 access, bind to an address reachable on the local network and configure the receiver with the computer's LAN IP address. Allow the port through the host firewall if required.

### D. Test the backend

```bash
curl -X POST http://127.0.0.1:5000/api/data \
  -H "Content-Type: application/json" \
  -d '{"current":0.035,"angle":18.5,"status":"DANGER","lat":11.45,"lon":77.68,"relay_state":1}'
```

## 11. Testing checklist

- [ ] Verify regulated supply voltages before inserting modules.
- [ ] Verify ESP32 pin compatibility with the exact module.
- [ ] Verify LoRa packets between transmitter and receiver.
- [ ] Verify CSV field order and parsing.
- [ ] Test current threshold below and above 0.05 A.
- [ ] Test angle threshold below and above 15 degrees.
- [ ] Verify LED behavior.
- [ ] Verify the relay-interface logic level without connecting a live load.
- [ ] Verify backend HTTP response and stored records.
- [ ] Test Wi-Fi loss and recovery.
- [ ] Test LoRa packet loss and define a safe communication-loss response.

## 12. Limitations and safety

**This repository describes an academic prototype, not a certified electrical protection system.**

- Low current does not necessarily mean a conductor is broken; no-load conditions can produce low readings.
- Inclination alone cannot prove conductor breakage.
- GPS identifies the monitoring node's position, not the exact break point.
- The receiver uses fixed threshold logic; it does not currently implement machine-learning fault classification.
- The receiver firmware needs a communication timeout/watchdog and a formally defined response to missing or invalid packets before field deployment.
- A GPIO command does not provide electrical isolation by itself.
- Actual distribution-network work requires qualified personnel, approved isolation procedures, appropriately rated equipment, protection coordination and independent safety review.

**Never connect this prototype directly to live distribution conductors or rely on it as the sole protection mechanism.** Develop and test using isolated, current-limited, low-voltage test equipment.

## 13. Future development

- Multi-node identification and scalable LoRa networking.
- Packet sequence numbers, acknowledgements and CRC/application-level validation.
- Communication-loss detection and watchdog handling.
- Better sensor calibration, filtering and event validation.
- Persistent database and dashboard integration.
- Fault-event notifications and map visualization.
- Dataset collection and evaluation of anomaly-detection or machine-learning approaches.
- Isolated, appropriately rated protection and relay-control hardware.

## 14. Photos and project evidence

The architecture diagram in `assets/` is an explanatory vector graphic, not a photograph of the fabricated hardware.

Add your own unaltered project photographs with these suggested names:

| Suggested file | What to photograph |
|---|---|
| `assets/transmitter_front.jpg` | Transmitter PCB, component side |
| `assets/receiver_front.jpg` | Receiver PCB, component side |
| `assets/receiver_back.jpg` | Receiver PCB, solder side |
| `assets/prototype_setup.jpg` | Complete low-voltage prototype |
| `assets/backend_dashboard.png` | Actual backend dashboard |
| `assets/scope_test.jpg` | Oscilloscope or logic-analyzer validation |

Example Markdown to add after uploading the photographs:

```markdown
## Prototype photographs

![Transmitter PCB](assets/transmitter_front.jpg)
![Receiver PCB](assets/receiver_front.jpg)
![Complete prototype](assets/prototype_setup.jpg)
```

Do not use generated illustrations as evidence of fabricated hardware. Replace these suggested images with real photographs of your prototype.

---

## Author

**Kishor T.**

Project domain: Embedded Systems · IoT · Wireless Sensor Networks · Electrical Fault Monitoring

---

## Acknowledgement

Developed as an academic engineering prototype exploring embedded sensing, wireless communication and IoT-enabled monitoring of low-voltage overhead electrical lines.
