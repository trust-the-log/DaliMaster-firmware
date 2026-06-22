# DaliMaster Firmware v1.0.0

First public release of the DaliMaster DALI gateway firmware for ESP32-S3.

## Highlights
- IEC 62386 DALI master on ESP32-S3 (TX GPIO17 / RX GPIO14).
- Unified binary protocol over USB-CDC and TCP (port 7000).
- Automatic commissioning (RANDOMISE/COMPARE/SEARCH), bus scan and live monitor.
- Groups, scenes and a lamp registry persisted in NVS.
- Wi-Fi STA + setup access point.
- OTA updates over the protocol and over a built-in HTTP page (dual OTA
  partitions on 4 MB flash).
- Native-USB CDC enumerates as "DaliMaster Gateway".

## Reference hardware
- Waveshare ESP32-S3-Pico + Waveshare Pico-DALI2 transceiver.
- External DALI bus power supply required (the board does not power the bus).

## Flashing
PlatformIO: `pio run -e esp32-s3 -t upload`. See the README for full instructions.

## Known limitations
- The control link and OTA are unauthenticated; use on a trusted network only.
- Only the ESP32-S3 target is officially supported; other ESP32 variants require
  code changes.
