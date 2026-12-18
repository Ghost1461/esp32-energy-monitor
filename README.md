# ESP32 Smart Energy Monitor

An ESP32-based energy monitoring and device control prototype developed during a hardware internship in September 2026. The system measures current from a low-voltage DC fan load, estimates power and energy consumption, displays measurements locally, and provides a web dashboard for monitoring and control.

## Prototype

![Physical ESP32 energy monitoring prototype](docs/prototype.jpg)

## Features

- ACS712 current sensing with ADC sampling and two-state zero-offset calibration.
- Estimated instantaneous power and accumulated energy consumption.
- 16×2 I2C LCD and serial telemetry.
- Relay-based load control, LED status indicators, and buzzer.
- Configurable current threshold and startup transient delay in automatic mode.
- Physical button with single/double-click handling.
- ESP32-hosted responsive web dashboard and HTTP JSON API.
- Wi-Fi station mode with an access point fallback.

## System architecture

```mermaid
flowchart LR
    A[DC fan load] --> B[ACS712 current sensor]
    B --> C[ESP32 acquisition and firmware]
    C --> D[Power and energy estimation]
    C --> E[LCD and serial output]
    C --> F[Web dashboard and JSON API]
    C --> G[Relay and alarm outputs]
    H[Physical button] --> C
```

This is a functional block diagram, not a wiring schematic.

## Hardware used in the prototype

| Component                            | Purpose                                           |
| ------------------------------------ | ------------------------------------------------- |
| ESP32 development board              | Sensor acquisition, control logic and HTTP server |
| ACS712 current sensor                | Current measurements                              |
| 12 V DC fan                          | Demonstration load                                |
| Relay and driver circuit             | Switching the load                                |
| 16×2 I2C LCD                        | Local measurements and alarm status               |
| LEDs, buzzer and push button         | Local indicators and user input                   |
| Breadboard and supporting components | Prototype assembly                                |

![LCD displaying local measurements](docs/lcd.jpg)

## Measurement approach

The firmware averages ADC measurements and estimates current using the difference between the sensor voltage and its calibrated zero-current voltage. It uses separate offsets for the two relay coil states.

Power is estimated using the configured nominal supply voltage rather than measuring supply voltage independently:

```text
Current (A) = |sensor voltage - zero offset| / sensor sensitivity
Power (W)   = configured voltage (V) × current (A)
Energy (Wh) += power (W) × elapsed time (h)
```

When automatic mode is enabled and the startup grace period has elapsed, a measured current above the configured threshold causes the firmware to latch an alarm and command the relay to turn off the load.

This is an educational software control behavior, not a safety-rated protection system. Manual mode can bypass the current threshold, and the original normally closed relay topology can energize the load if relay control power is lost.

## Web dashboard

The original Turkish-language dashboard displays live current, estimated power, accumulated energy and system status.

### Normal state (archived prototype)

![Dashboard showing normal state](docs/dashboard-normal.png)

The screenshot shows 0.137 A, an estimated 1.64 W and 0.023 Wh at a configured supply voltage of 12 V.

### Alarm state (archived prototype)

![Dashboard showing alarm state](docs/dashboard-alarm.png)

These screenshots are historical observations from the internship prototype, not a new test of the repository revision. They show an earlier threshold and interface configuration; the remote calibration button visible in them has been removed from the repository revision.

## HTTP interface

| Method | Endpoint              | Function                                        |
| ------ | --------------------- | ----------------------------------------------- |
| GET    | `/`                 | Embedded dashboard                              |
| GET    | `/api/status`       | JSON telemetry and control state                |
| POST   | `/relay/on`         | Request load on (blocked while alarm is active) |
| POST   | `/relay/off`        | Request load off                                |
| POST   | `/alarm/reset`      | Reset alarm                                     |
| POST   | `/mode/toggle`      | Toggle automatic/manual mode                    |
| POST   | `/buzzer/toggle`    | Toggle alarm buzzer                             |
| POST   | `/sensor/calibrate` | Disabled in this revision; returns HTTP 403     |

## Firmware setup

The sketch is intended for Arduino IDE with the ESP32 Arduino board package and a compatible LiquidCrystal_I2C library. It also uses the ESP32 WiFi, WebServer and Wire libraries.

1. Open `firmware/energy_monitor/energy_monitor.ino` using Arduino IDE.
2. Select the matching ESP32 board and install the required library.
3. Copy `firmware/energy_monitor/secrets.example.h` to `firmware/energy_monitor/secrets.h` and enter private network credentials locally. Use a unique access point password.
4. Compile the sketch for your board. Hardware operation and calibration require supervised review of the original prototype before use.

The local secrets header is excluded from Git. The embedded HTTP interface has no application-layer authentication or TLS and should remain on an isolated, trusted demonstration network. Do not expose it to the public internet.

## Verification

The internship archive contains physical prototype photographs and original dashboard screenshots. The repository includes source-level regression checks for credential separation, dashboard/API consistency, disabled remote calibration, and JavaScript syntax.

```bash
python3 tests/test_source.py
```

Python 3 and Node.js are required for the full suite.

The revised firmware has not been compiled against the ESP32 toolchain or retested on physical hardware in this packaging session. No calibrated reference-instrument comparison or measurement-accuracy claim is made.

## Repository structure

```text
esp32-energy-monitor/
├── firmware/
│   └── energy_monitor/
│       ├── energy_monitor.ino
│       └── secrets.example.h
├── docs/
│   ├── prototype.jpg
│   ├── lcd.jpg
│   ├── dashboard-normal.png
│   └── dashboard-alarm.png
├── tests/
│   └── test_source.py
├── .gitignore
└── README.md
```

## Limitations and safety

- Low-voltage educational DC prototype only; not designed or certified for mains-voltage control, energy billing, or electrical protection.
- Startup calibration changes relay state and requires physical supervision. Remote calibration is disabled in this revision.
- Normally closed relay wiring is not fail-safe. A software command alone cannot guarantee that the load is de-energized.
- Power is an estimate based on a configured voltage, and energy is accumulated in RAM and resets on restart.
- Sensor noise, calibration drift, and ADC characteristics affect measurements.
- Local HTTP controls are unauthenticated. Use only with a trusted demonstration network and do not treat this firmware as a protective interlock.

## Author

Taha Buğra Küçükenez

Ayla Shamsi

Hardware Internship Project — September 2026
