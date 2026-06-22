#pragma once
#include <stdint.h>

#define PROTO_VERSION   0x01

#define FLAG_RESPONSE   0x01
#define FLAG_EVENT      0x02
#define FLAG_ERROR      0x04

typedef enum {
    MSG_PING          = 0x01,
    MSG_INFO          = 0x02,
    MSG_REBOOT        = 0x03,

    MSG_DALI_SEND     = 0x10,

    MSG_SCAN_START    = 0x20,
    MSG_SCAN_ABORT    = 0x21,

    MSG_COMM_START    = 0x30,
    MSG_COMM_ASSIGN   = 0x31,
    MSG_COMM_SKIP     = 0x32,
    MSG_COMM_FINISH   = 0x33,
    MSG_COMM_STATUS   = 0x34,

    MSG_MONITOR_START = 0x40,
    MSG_MONITOR_STOP  = 0x41,

    MSG_LAMP_LIST     = 0x50,
    MSG_LAMP_SAVE     = 0x51,
    MSG_LAMP_CLEARALL = 0x52,

    MSG_NET_GET       = 0x60,
    MSG_NET_SET_STA   = 0x61,
    MSG_NET_SET_AP    = 0x62,

    MSG_OTA_BEGIN     = 0x70,
    MSG_OTA_DATA      = 0x71,
    MSG_OTA_END       = 0x72,
    MSG_OTA_ABORT     = 0x73,

    MSG_EVT_LOG       = 0x80,
    MSG_EVT_MONITOR   = 0x81,
    MSG_EVT_SCANHIT   = 0x82,
    MSG_EVT_SCANDONE  = 0x83,
    MSG_EVT_COMM      = 0x84,
    MSG_EVT_HEARTBEAT = 0x85,
} msg_type_t;

typedef enum {
    ERR_NONE        = 0x00,
    ERR_BAD_REQUEST = 0x01,
    ERR_BUSY        = 0x02,
    ERR_NOT_FOUND   = 0x03,
    ERR_BUS_ERROR   = 0x04,
    ERR_UNSUPPORTED = 0x05,
    ERR_INTERNAL    = 0x06,
} err_code_t;

// DaliSend.flags
#define DSEND_EXPECT_ANSWER  0x01
#define DSEND_SEND_TWICE     0x02

// EvtMonitor.dir
#define MON_DIR_FWD  0
#define MON_DIR_BWD  1
