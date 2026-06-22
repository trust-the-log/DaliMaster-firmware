# DaliMaster Firmware

> ESP32-S3 DALI master gateway — commission, control and monitor a DALI lighting
> bus over USB or Wi-Fi.

![status](https://img.shields.io/badge/status-stable-brightgreen)
![platform](https://img.shields.io/badge/platform-ESP32--S3-blue)
![framework](https://img.shields.io/badge/framework-ESP--IDF%20%7C%20PlatformIO-orange)
![license](https://img.shields.io/badge/license-Apache--2.0-blue)

DaliMaster Firmware turns an ESP32-S3 into a **DALI master / gateway**. It drives
a DALI bus according to **IEC 62386**, and exposes a single binary control
protocol over **USB-CDC** and **Wi-Fi/TCP** so a host application (see the
[desktop app](https://github.com/trust-the-log/dalimaster-app)) can scan,
commission, address, group and control DALI control gear.

The PC composes the DALI frames; the gateway transports them on the bus, runs the
commissioning binary search, and streams back replies, events and a live monitor.

---

## Features

- **DALI master** per IEC 62386 (833 µs bit period), TX/RX on dedicated GPIOs.
- **Unified binary protocol** (COBS framing + CRC16-CCITT) over **USB-CDC** and
  **TCP** (port `7000`), up to **4 concurrent sessions** (1 USB + 3 TCP).
- **Automatic commissioning**: RANDOMISE / COMPARE / SEARCH binary search with
  short-address assignment.
- **Bus scan** of short addresses 0–63 and a **passive live monitor**.
- **Groups** (16) and **scenes**, plus a **lamp registry**, persisted in NVS.
- **Wi-Fi** station mode + a **configuration access point** for first setup.
- **OTA updates**: over the binary protocol and over a built-in **HTTP page**
  (dual OTA partitions on 4 MB flash).
- **Custom USB identity**: the native-USB data port enumerates as
  *"DaliMaster Gateway"* (VID `0x303A`, PID `0x4002`).

---

## Hardware Requirements

| Item | Requirement |
| --- | --- |
| MCU | ESP32-S3 (native USB-OTG required) |
| Reference board | Waveshare ESP32-S3-Pico |
| DALI interface | Waveshare **Pico-DALI2** transceiver (or an equivalent IEC 62386 master interface) |
| DALI bus power | External DALI bus power supply (~16 V). **The board does not power the bus.** |
| Flash | 4 MB (for dual-OTA partition layout) |
| Host connection | USB-C cable and/or Wi-Fi |

> The DALI bus must be powered by a dedicated DALI power supply. The ESP32 only
> drives/reads the bus logic through the transceiver; it must never feed bus
> power directly.

### Supported Boards

- **Officially supported / tested:** ESP32-S3 (Waveshare ESP32-S3-Pico; the
  generic `esp32-s3-devkitc-1` PlatformIO target is used to build).
- **Other ESP32 variants** (S2, C3, C6, …): **not officially supported.** They
  differ in USB capabilities and peripherals, so they require code changes. The
  project was developed and validated only on the ESP32-S3.

---

## Wiring

Default DALI GPIO mapping (configurable in [`main/config.h`](main/config.h)):

| Signal | ESP32-S3 GPIO |
| --- | --- |
| DALI TX | `GPIO17` |
| DALI RX | `GPIO14` |

```
                 +-------------------+        +------------------+        +-----------+
   USB-C  <-----> |  ESP32-S3         | TX 17  |  DALI            |  DA+   |  DALI bus |
   (data /        |  (DaliMaster FW)  |------->|  transceiver     |<======>|  + gear   |
    Wi-Fi)        |                   | RX 14  |  (Pico-DALI2)    |  DA-   |           |
                 +-------------------+ <------|                  |        +-----------+
                                                      ^                          ^
                                                      |                          |
                                            external DALI power supply (~16 V) --+
```

Polarity can be inverted with `DALI_TX_ACTIVE_LOW` / `DALI_RX_ACTIVE_LOW` in
`config.h` if your transceiver requires it.

> The board has two USB roles: the **native USB** port is the data channel
> (enumerates as *DaliMaster Gateway*); logs are emitted on **UART0** at
> 115200 baud (on dev boards with a CH343/CH340 bridge, that is the "UART" port).

---

## Repository Structure

```
dalimaster-firmware/
├── CMakeLists.txt              # top-level ESP-IDF project
├── platformio.ini             # PlatformIO environment (env: esp32-s3)
├── partitions.csv             # dual-OTA partition table (4 MB flash)
├── sdkconfig.defaults         # default sdkconfig (console on UART0, TinyUSB CDC)
├── main/
│   ├── main.c                 # app entry point / startup
│   ├── config.h               # pins, timings, Wi-Fi, USB identity, limits
│   ├── dali.c / dali.h        # DALI line driver + IEC 62386 opcodes
│   ├── commissioning.c/.h     # RANDOMISE / COMPARE / SEARCH state machine
│   ├── proto.c / proto.h      # COBS framing + CRC16 codec
│   ├── msg.h                  # protocol message types
│   ├── app_link.c/.h          # protocol dispatcher (sessions)
│   ├── link_cdc.c/.h          # USB-CDC transport (TinyUSB)
│   ├── link_tcp.c/.h          # TCP transport (port 7000)
│   ├── wifi_manager.c/.h      # STA + setup access point
│   ├── storage.c / storage.h  # NVS persistence (Wi-Fi, lamps)
│   ├── ota.c / ota.h          # OTA via protocol
│   ├── http_ota.c/.h          # OTA via built-in HTTP page
│   └── idf_component.yml      # managed components (TinyUSB, HTTP server)
├── docs/
│   └── RELEASE_NOTES_v1.0.0.md
└── .github/                   # CI workflow + issue/PR templates
```

---

## Installation & Build

### PlatformIO (recommended)

```bash
# 1. Install PlatformIO (VS Code extension or: pip install platformio)
# 2. Clone and enter the repo
git clone https://github.com/trust-the-log/dalimaster-firmware.git
cd dalimaster-firmware

# 3. Build
pio run -e esp32-s3

# 4. Flash (auto-reset over the UART/bridge port)
pio run -e esp32-s3 -t upload

# 5. View logs (UART0, 115200 baud)
pio device monitor -b 115200
```

### ESP-IDF (alternative)

```bash
idf.py set-target esp32s3
idf.py build
idf.py -p <PORT> flash monitor
```

### Arduino IDE

This firmware targets the **ESP-IDF** framework and is built with PlatformIO/IDF.
It is **not** provided as an Arduino sketch. Building it under the Arduino IDE is
not supported.

---

## Flashing

The DALI gateway exposes two USB roles:

- **Native USB** (data, *DaliMaster Gateway*).
- **UART0** (logs / flashing) — on dev boards routed through a USB-UART bridge.

Two ways to flash:

1. **Via the UART/bridge port** (easiest): `pio run -e esp32-s3 -t upload`
   — auto-reset, no buttons.
2. **Via the native USB port**: hold **BOOT**, tap **RESET**, release BOOT to
   enter download mode, then flash. After reset, the port returns to the
   *DaliMaster Gateway* data role.

> On ESP32-S3 the native USB pins are shared between USB-Serial-JTAG and
> USB-OTG (TinyUSB). This firmware uses TinyUSB CDC for data and routes console
> logs to UART0, so the two never conflict.

---

## OTA Updates

Two update paths are supported:

- **Over the protocol** (USB-CDC or TCP): the host streams the new `.bin` over
  the active session.
- **Over HTTP**: the gateway serves a small **System** web page; upload the
  `.bin` from a browser on the same network.

The partition table (`partitions.csv`) uses two OTA app slots
(`ota_0` / `ota_1`, 1.5 MB each) on 4 MB flash, with rollback handled by the
ESP-IDF OTA data partition.

> OTA images are **not signed**. Update only from a trusted host on a trusted
> network. See [SECURITY.md](SECURITY.md).

---

## Protocol Overview

Each frame is COBS-delimited and carries:

```
VER | TYPE | FLAGS | SEQ(2) | LEN(2) | PAYLOAD | CRC16(2)
```

- **CRC16**: CCITT-FALSE over the header+payload.
- **TYPE**: ping/info/reboot, DALI send, scan, commissioning, monitor, lamp
  registry, network config, OTA; plus asynchronous **events** (log, monitor,
  scan hit, commissioning status, heartbeat).
- The host (PC) composes the DALI frames; the gateway transports them and runs
  the commissioning binary search.

See `main/msg.h` and `main/proto.c` for the authoritative definitions.

---

## Usage Example

1. Power the DALI bus from its dedicated supply and connect it to the
   transceiver.
2. Flash the firmware and power the board.
3. Connect with the [desktop application](https://github.com/trust-the-log/dalimaster-app)
   over USB (port *DaliMaster Gateway*) or Wi-Fi (`<gateway-ip>:7000`).
4. Run **commission** to address new gear, or **scan** to read existing devices.

First-time Wi-Fi setup: connect to the `DALI-Setup` access point, then configure
your station credentials from the application.

---

## Configuration

Key options in [`main/config.h`](main/config.h):

| Define | Default | Meaning |
| --- | --- | --- |
| `DALI_TX_GPIO` / `DALI_RX_GPIO` | 17 / 14 | DALI line pins |
| `DALI_BIT_PERIOD_US` | 833 | IEC 62386 bit timing |
| `WIFI_AP_SSID` / `WIFI_AP_PASS` | `DALI-Setup` / `dali1234` | setup AP credentials |
| `APP_LINK_TCP_PORT` | 7000 | TCP control port |
| `USB_VID` / `USB_PID` | 0x303A / 0x4002 | native-USB identity |
| `USB_PRODUCT` | `DaliMaster Gateway` | USB port name |

> Change the setup access-point password before any non-lab deployment.

---

## Troubleshooting

| Symptom | Cause / fix |
| --- | --- |
| No DALI devices found | Check the external bus power supply and DA+/DA– polarity; verify the transceiver wiring and `DALI_*_GPIO`. |
| Host cannot connect over USB | Connect to the **native USB** port (*DaliMaster Gateway*), not the UART/bridge port; the bridge port is logs only. |
| Port shows generic name | The CDC name is on the parent USB device (composite/IAD); this is normal. The host app recognizes the gateway by VID:PID `303A:4002`. |
| Flashing fails on native USB | Enter download mode manually: hold **BOOT**, tap **RESET**, release BOOT; or flash via the UART/bridge port. |
| OTA fails midway | Ensure stable power and network; the device keeps the previous image until the new one is validated. |
| No logs on serial | Logs are on **UART0** at 115200 baud, not on the native USB port. |

---

## FAQ

**Does the firmware work on any ESP32?**
No. It is built and validated for **ESP32-S3** (native USB). Other variants
require code changes and are community-supported.

**Can I change the DALI pins?**
Yes, edit `DALI_TX_GPIO` / `DALI_RX_GPIO` in `main/config.h`.

**Is the control link encrypted?**
No. The protocol is unauthenticated and unencrypted; use it only on a trusted
network. See [SECURITY.md](SECURITY.md).

**How many devices are supported?**
Up to 64 short addresses and 16 groups, per the DALI standard.

**Why does my port show "USB Serial Device" instead of "DaliMaster Gateway"?**
Because CDC-ACM is a composite USB device, Windows labels the COM child
generically; the custom name is on the parent device. The host application reads
the device identity (VID:PID) and shows the friendly name anyway.

---

## Contributing

Contributions are welcome — see [CONTRIBUTING.md](CONTRIBUTING.md) and the
[Code of Conduct](CODE_OF_CONDUCT.md).

## Security

See [SECURITY.md](SECURITY.md) for the disclosure process and security notes.

## License

Licensed under the [Apache License 2.0](LICENSE). DALI is a trademark of its
respective owner; this project is independent and not affiliated with, endorsed
by, or sponsored by any organization.
