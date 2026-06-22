#include "proto.h"
#include <string.h>

uint16_t crc16_ccitt(const uint8_t *data, size_t len)
{
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for (int b = 0; b < 8; b++)
            crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
    }
    return crc;
}

size_t cobs_encode(const uint8_t *in, size_t len, uint8_t *out, size_t out_cap)
{
    size_t code_idx = 0, write_idx = 1;
    uint8_t code = 1;
    if (out_cap < 1) return 0;
    for (size_t i = 0; i < len; i++) {
        if (in[i] != 0) {
            if (write_idx >= out_cap) return 0;
            out[write_idx++] = in[i];
            if (++code != 0xFF) continue;
        }
        if (code_idx >= out_cap) return 0;
        out[code_idx] = code;
        code = 1;
        code_idx = write_idx++;
        if (code_idx > out_cap) return 0;
    }
    if (code_idx >= out_cap) return 0;
    out[code_idx] = code;
    return write_idx;
}

size_t cobs_decode(const uint8_t *in, size_t len, uint8_t *out, size_t out_cap)
{
    size_t read = 0, write = 0;
    if (len == 0) return 0;
    while (read < len) {
        uint8_t code = in[read++];
        if (code == 0) return 0;
        for (uint8_t i = 1; i < code; i++) {
            if (read >= len || write >= out_cap) return 0;
            out[write++] = in[read++];
        }
        if (code != 0xFF && read < len) {
            if (write >= out_cap) return 0;
            out[write++] = 0;
        }
    }
    return write;
}

size_t proto_encode(uint8_t type, uint8_t flags, uint16_t seq,
                    const uint8_t *payload, uint16_t payload_len,
                    uint8_t *out, size_t out_cap)
{
    if (payload_len > PROTO_MAX_PAYLOAD) return 0;
    uint8_t body[PROTO_MAX_FRAME];
    size_t n = 0;
    body[n++] = PROTO_VERSION;
    body[n++] = type;
    body[n++] = flags;
    body[n++] = (uint8_t)(seq & 0xFF);
    body[n++] = (uint8_t)(seq >> 8);
    body[n++] = (uint8_t)(payload_len & 0xFF);
    body[n++] = (uint8_t)(payload_len >> 8);
    if (payload && payload_len) { memcpy(body + n, payload, payload_len); n += payload_len; }

    uint16_t crc = crc16_ccitt(body, n);
    body[n++] = (uint8_t)(crc & 0xFF);
    body[n++] = (uint8_t)(crc >> 8);

    if (out_cap < 1) return 0;
    size_t enc = cobs_encode(body, n, out, out_cap - 1);
    if (enc == 0) return 0;
    out[enc] = 0x00;           
    return enc + 1;
}

bool proto_decode(const uint8_t *cobs_block, size_t len,
                  uint8_t *scratch, size_t scratch_cap, proto_frame_t *frame)
{
    size_t raw = cobs_decode(cobs_block, len, scratch, scratch_cap);
    if (raw < PROTO_HEADER_SIZE + 2) return false;

    uint16_t plen = (uint16_t)(scratch[5] | (scratch[6] << 8));
    if (raw != (size_t)PROTO_HEADER_SIZE + plen + 2) return false;

    uint16_t crc_calc = crc16_ccitt(scratch, PROTO_HEADER_SIZE + plen);
    uint16_t crc_recv = (uint16_t)(scratch[PROTO_HEADER_SIZE + plen] |
                                  (scratch[PROTO_HEADER_SIZE + plen + 1] << 8));
    if (crc_calc != crc_recv) return false;

    frame->version     = scratch[0];
    frame->type        = (msg_type_t)scratch[1];
    frame->flags       = scratch[2];
    frame->seq         = (uint16_t)(scratch[3] | (scratch[4] << 8));
    frame->payload     = scratch + PROTO_HEADER_SIZE;
    frame->payload_len = plen;
    return true;
}

void proto_rx_reset(proto_rx_t *rx) { rx->len = 0; }

void proto_rx_feed(proto_rx_t *rx, const uint8_t *data, size_t len,
                   uint8_t *scratch, size_t scratch_cap,
                   proto_frame_cb cb, void *user)
{
    for (size_t i = 0; i < len; i++) {
        uint8_t b = data[i];
        if (b == 0x00) {
            if (rx->len > 0) {
                proto_frame_t f;
                if (proto_decode(rx->buf, rx->len, scratch, scratch_cap, &f))
                    cb(&f, user);
                rx->len = 0;
            }
        } else {
            if (rx->len < sizeof(rx->buf)) rx->buf[rx->len++] = b;
            else rx->len = 0; 
        }
    }
}
