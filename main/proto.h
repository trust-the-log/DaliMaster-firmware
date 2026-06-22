#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "msg.h"

#define PROTO_HEADER_SIZE  7
#define PROTO_MAX_PAYLOAD  1024
#define PROTO_MAX_FRAME    (PROTO_HEADER_SIZE + PROTO_MAX_PAYLOAD + 2)
#define PROTO_MAX_ENCODED  (PROTO_MAX_FRAME + PROTO_MAX_FRAME/254 + 2)

uint16_t crc16_ccitt(const uint8_t *data, size_t len);

size_t cobs_encode(const uint8_t *in, size_t len, uint8_t *out, size_t out_cap);
size_t cobs_decode(const uint8_t *in, size_t len, uint8_t *out, size_t out_cap);

typedef struct {
    uint8_t       version;
    msg_type_t    type;
    uint8_t       flags;
    uint16_t      seq;
    const uint8_t *payload;
    uint16_t      payload_len;
} proto_frame_t;

size_t proto_encode(uint8_t type, uint8_t flags, uint16_t seq,
                    const uint8_t *payload, uint16_t payload_len,
                    uint8_t *out, size_t out_cap);

bool proto_decode(const uint8_t *cobs_block, size_t len,
                  uint8_t *scratch, size_t scratch_cap, proto_frame_t *frame);

typedef struct {
    uint8_t buf[PROTO_MAX_ENCODED];
    size_t  len;
} proto_rx_t;

void proto_rx_reset(proto_rx_t *rx);

typedef void (*proto_frame_cb)(const proto_frame_t *f, void *user);
void proto_rx_feed(proto_rx_t *rx, const uint8_t *data, size_t len,
                   uint8_t *scratch, size_t scratch_cap,
                   proto_frame_cb cb, void *user);
