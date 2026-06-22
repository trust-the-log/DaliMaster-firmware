# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [1.0.0] - 2026-06-21

### Added
- DALI master firmware for ESP32-S3 implementing IEC 62386 framing (833 µs bit
  period) on GPIO17 (TX) / GPIO14 (RX).
- Binary control protocol (COBS framing + CRC16-CCITT) exposed over **USB-CDC**
  and **TCP** (port 7000), up to 4 concurrent sessions.
- Automatic commissioning: RANDOMISE / COMPARE / SEARCH binary search with
  short-address assignment.
- Bus scanning and passive DALI monitor.
- Lamp registry, groups (16) and scenes support, persisted in NVS.
- Wi-Fi STA + configuration access point with NVS-persisted credentials.
- OTA firmware updates: over the binary protocol and over a built-in HTTP page.
- Custom native-USB descriptor so the data port enumerates as
  "DaliMaster Gateway" (VID `0x303A`, PID `0x4002`).

[Unreleased]: https://github.com/trust-the-log/dalimaster-firmware/compare/v1.0.0...HEAD
[1.0.0]: https://github.com/trust-the-log/dalimaster-firmware/releases/tag/v1.0.0
