#pragma once
// ============================================================
//  FIRMWARE
// ============================================================
#define FW_VERSION          "2.0.0"
#define FW_NAME             "DaliMaster-GW"

// ============================================================
//  DALI PIN CONFIG — Waveshare ESP32-S3-Pico + Pico-DALI2
// ============================================================
#define DALI_TX_GPIO        17
#define DALI_RX_GPIO        14
#ifndef DALI_TX_ACTIVE_LOW
#define DALI_TX_ACTIVE_LOW  0
#endif
#ifndef DALI_RX_ACTIVE_LOW
#define DALI_RX_ACTIVE_LOW  0
#endif

// DALI timing (IEC 62386) — microsecondi
#define DALI_BIT_PERIOD_US  833
#define DALI_HALF_BIT_US    416

// ============================================================
//  WIFI
// ============================================================
#define WIFI_AP_SSID        "DALI-Setup"
#define WIFI_AP_PASS        "dali1234"
#define WIFI_AP_CHANNEL     1
#define WIFI_MAX_RETRY      5

// ============================================================
//  APP LINK (protocollo binario su CDC + TCP)
// ============================================================
#define APP_LINK_TCP_PORT     7000
#define APP_LINK_MAX_SESSIONS 4      // 1 CDC + fino a 3 TCP
#define APP_HEARTBEAT_MS      2000

// ── Identità USB nativa (TinyUSB CDC) — visibile in Windows come nome porta ──
#define USB_VID            0x303A     // Espressif
#define USB_PID            0x4002
#define USB_MANUFACTURER   "DaliMaster"
#define USB_PRODUCT        "DaliMaster Gateway"
#define USB_SERIAL         "DM-0001"


// ============================================================
//  NVS NAMESPACES
// ============================================================
#define NVS_WIFI_NS         "wifi_cfg"
#define NVS_DALI_NS         "dali_cfg"

// ============================================================
//  DALI LIMITS
// ============================================================
#define DALI_MAX_LAMPS      64
#define DALI_MAX_GROUPS     16
#define DALI_BROADCAST_ADDR 0xFF
#define LAMP_NAME_MAX       32
