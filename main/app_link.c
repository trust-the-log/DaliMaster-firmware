#include "app_link.h"
#include "proto.h"
#include "msg.h"
#include "config.h"
#include "dali.h"
#include "commissioning.h"
#include "storage.h"
#include "wifi_manager.h"
#include "ota.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "esp_log.h"
#include <string.h>
#include <stdio.h>

static const char *TAG = "app_link";

#define APP_CAPS  0x0000003Fu   

struct app_session {
    bool          in_use;
    app_write_fn  write;
    void         *ctx;
    proto_rx_t    rx;
    bool          monitor_on;
    uint8_t       scratch[PROTO_MAX_FRAME];
};

static app_session_t    s_sessions[APP_LINK_MAX_SESSIONS];
static SemaphoreHandle_t s_reg_mtx;        
static SemaphoreHandle_t s_tx_mtx;        
static uint8_t           s_tx_buf[PROTO_MAX_ENCODED];

static volatile bool     s_busy        = false;   
static volatile bool     s_scan_abort  = false;
static uint8_t           s_scan_from   = 0, s_scan_to = 63;

typedef struct { uint32_t ts; uint8_t dir; uint8_t n; uint8_t b[3]; } mon_evt_t;
static QueueHandle_t s_mon_q;

static void session_send(app_session_t *s, uint8_t type, uint8_t flags,
                         uint16_t seq, const uint8_t *pl, uint16_t len)
{
    if (!s || !s->in_use || !s->write) return;
    xSemaphoreTake(s_tx_mtx, portMAX_DELAY);
    size_t n = proto_encode(type, flags, seq, pl, len, s_tx_buf, sizeof(s_tx_buf));
    if (n) s->write(s->ctx, s_tx_buf, n);
    xSemaphoreGive(s_tx_mtx);
}

static void send_ok(app_session_t *s, uint8_t type, uint16_t seq)
{
    session_send(s, type, FLAG_RESPONSE, seq, NULL, 0);
}

static void send_err(app_session_t *s, uint8_t type, uint16_t seq, uint8_t code, const char *msg)
{
    uint8_t p[80]; size_t n = 0;
    p[n++] = code;
    size_t l = msg ? strlen(msg) : 0; if (l > 78) l = 78;
    p[n++] = (uint8_t)l;
    if (l) { memcpy(p + n, msg, l); n += l; }
    session_send(s, type, FLAG_RESPONSE | FLAG_ERROR, seq, p, (uint16_t)n);
}

static void broadcast_evt(uint8_t type, const uint8_t *pl, uint16_t len)
{
    xSemaphoreTake(s_reg_mtx, portMAX_DELAY);
    for (int i = 0; i < APP_LINK_MAX_SESSIONS; i++)
        if (s_sessions[i].in_use)
            session_send(&s_sessions[i], type, FLAG_EVENT, 0, pl, len);
    xSemaphoreGive(s_reg_mtx);
}

static void broadcast_monitor(const uint8_t *pl, uint16_t len)
{
    xSemaphoreTake(s_reg_mtx, portMAX_DELAY);
    for (int i = 0; i < APP_LINK_MAX_SESSIONS; i++)
        if (s_sessions[i].in_use && s_sessions[i].monitor_on)
            session_send(&s_sessions[i], MSG_EVT_MONITOR, FLAG_EVENT, 0, pl, len);
    xSemaphoreGive(s_reg_mtx);
}

static void dali_trace(uint8_t dir, const uint8_t *b, uint8_t n, void *user)
{
    (void)user;
    if (!s_mon_q) return;
    mon_evt_t e = { .ts = (uint32_t)esp_timer_get_time(), .dir = dir, .n = (uint8_t)(n > 3 ? 3 : n) };
    memcpy(e.b, b, e.n);
    xQueueSendToBack(s_mon_q, &e, 0);   // drop se piena
}

static void scan_task(void *arg)
{
    (void)arg;
    uint8_t found = 0;
    for (int a = s_scan_from; a <= s_scan_to && !s_scan_abort; a++) {
        uint16_t st = dali_query_status((uint8_t)a);
        if (st != DALI_NO_RESPONSE) {
            int lv = dali_query_level((uint8_t)a);
            uint8_t p[3] = { (uint8_t)a, (uint8_t)(st & 0xFF), (uint8_t)(lv < 0 ? 0xFF : lv) };
            broadcast_evt(MSG_EVT_SCANHIT, p, 3);
            found++;
        }
        vTaskDelay(1);
    }
    uint8_t pd[1] = { found };
    broadcast_evt(MSG_EVT_SCANDONE, pd, 1);
    s_busy = false;
    vTaskDelete(NULL);
}

static void comm_poll_task(void *arg)
{
    (void)arg;
    int last = -1;
    for (;;) {
        comm_status_t st;
        commissioning_get_status(&st);
        if ((int)st.state != last) {
            last = (int)st.state;
            uint8_t p[7]; size_t k = 0;
            p[k++] = (uint8_t)st.state;
            p[k++] = (uint8_t)st.found_count;
            p[k++] = (uint8_t)st.remaining;
            uint32_t r = st.current_random;
            p[k++] = r & 0xFF; p[k++] = (r >> 8) & 0xFF; p[k++] = (r >> 16) & 0xFF; p[k++] = (r >> 24) & 0xFF;
            broadcast_evt(MSG_EVT_COMM, p, (uint16_t)k);
        }
        if (st.state == COMM_DONE || st.state == COMM_ERROR) { s_busy = false; break; }
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    vTaskDelete(NULL);
}

static void evt_task(void *arg)
{
    (void)arg;
    TickType_t last_hb = xTaskGetTickCount();
    for (;;) {
        mon_evt_t e;
        if (xQueueReceive(s_mon_q, &e, pdMS_TO_TICKS(200)) == pdTRUE) {
            uint8_t p[10]; size_t k = 0;
            p[k++] = e.ts & 0xFF; p[k++] = (e.ts >> 8) & 0xFF; p[k++] = (e.ts >> 16) & 0xFF; p[k++] = (e.ts >> 24) & 0xFF;
            p[k++] = e.dir; p[k++] = e.n;
            memcpy(p + k, e.b, e.n); k += e.n;
            broadcast_monitor(p, (uint16_t)k);
        }
        if ((xTaskGetTickCount() - last_hb) >= pdMS_TO_TICKS(APP_HEARTBEAT_MS)) {
            last_hb = xTaskGetTickCount();
            uint32_t up = (uint32_t)(esp_timer_get_time() / 1000);
            uint32_t hp = esp_get_free_heap_size();
            uint8_t p[9]; size_t k = 0;
            p[k++] = up & 0xFF; p[k++] = (up >> 8) & 0xFF; p[k++] = (up >> 16) & 0xFF; p[k++] = (up >> 24) & 0xFF;
            p[k++] = hp & 0xFF; p[k++] = (hp >> 8) & 0xFF; p[k++] = (hp >> 16) & 0xFF; p[k++] = (hp >> 24) & 0xFF;
            p[k++] = 1; // busOk
            broadcast_evt(MSG_EVT_HEARTBEAT, p, (uint16_t)k);
        }
    }
}

static void handle_info(app_session_t *s, uint16_t seq)
{
    int maj = 0, min = 0; sscanf(FW_VERSION, "%d.%d", &maj, &min);
    const char *idf = esp_get_idf_version();
    uint8_t p[160]; size_t k = 0;
    p[k++] = PROTO_VERSION;
    p[k++] = (uint8_t)maj; p[k++] = (uint8_t)min;
    uint32_t caps = APP_CAPS;
    p[k++] = caps & 0xFF; p[k++] = (caps >> 8) & 0xFF; p[k++] = (caps >> 16) & 0xFF; p[k++] = (caps >> 24) & 0xFF;
    p[k++] = DALI_MAX_LAMPS; p[k++] = DALI_MAX_GROUPS;
    uint8_t il = (uint8_t)strlen(idf); if (il > 40) il = 40; p[k++] = il; memcpy(p + k, idf, il); k += il;
    const char *nm = FW_NAME; uint8_t nl = (uint8_t)strlen(nm); p[k++] = nl; memcpy(p + k, nm, nl); k += nl;
    session_send(s, MSG_INFO, FLAG_RESPONSE, seq, p, (uint16_t)k);
}

static void handle_dali_send(app_session_t *s, uint16_t seq, const uint8_t *pl, uint16_t len)
{
    if (len < 2) { send_err(s, MSG_DALI_SEND, seq, ERR_BAD_REQUEST, "payload corto"); return; }
    uint8_t flags = pl[0];
    uint8_t dl    = pl[1];
    if (dl < 1 || dl > 3 || len < 2 + dl) { send_err(s, MSG_DALI_SEND, seq, ERR_BAD_REQUEST, "len dati"); return; }
    uint8_t data[3] = {0}; memcpy(data, pl + 2, dl);
    bool expect = (flags & DSEND_EXPECT_ANSWER) != 0;
    bool twice  = (flags & DSEND_SEND_TWICE) != 0;

    uint16_t ans = DALI_NO_RESPONSE; bool ok;
    dali_bus_lock();
    if (twice && dl == 2) {
        dali_send_twice(data[0], data[1]); ok = true;
    } else {
        ok = dali_send_raw((uint8_t)(dl * 8), data, expect, &ans);
        if (ok && twice) { uint16_t d; dali_send_raw((uint8_t)(dl * 8), data, false, &d); }
    }
    dali_bus_unlock();

    if (!ok) { send_err(s, MSG_DALI_SEND, seq, ERR_BUS_ERROR, "frame non inviato"); return; }
    uint8_t p[2];
    p[0] = (expect && ans != DALI_NO_RESPONSE) ? 1 : 0;
    p[1] = (uint8_t)(ans & 0xFF);
    session_send(s, MSG_DALI_SEND, FLAG_RESPONSE, seq, p, 2);
}

static void handle_lamp_list(app_session_t *s, uint16_t seq)
{
    lamp_t lamps[DALI_MAX_LAMPS];
    storage_load_lamps(lamps);
    uint8_t p[600]; size_t k = 1; uint8_t count = 0;
    for (int i = 0; i < DALI_MAX_LAMPS; i++) {
        if (!lamps[i].active) continue;
        size_t nl = strlen(lamps[i].name); if (nl > 32) nl = 32;
        if (k + 3 + nl > sizeof(p)) break;
        p[k++] = lamps[i].addr; p[k++] = lamps[i].level;
        p[k++] = (uint8_t)nl; memcpy(p + k, lamps[i].name, nl); k += nl;
        count++;
    }
    p[0] = count;
    session_send(s, MSG_LAMP_LIST, FLAG_RESPONSE, seq, p, (uint16_t)k);
}

static void handle_net_get(app_session_t *s, uint16_t seq)
{
    char ip[16] = {0}; wifi_manager_get_ip(ip, sizeof(ip));
    const char *ap = wifi_manager_ap_ssid();
    bool sta = wifi_manager_is_sta_connected();
    uint8_t p[96]; size_t k = 0;
    p[k++] = sta ? 1 : 0;
    uint8_t il = (uint8_t)strlen(ip); p[k++] = il; memcpy(p + k, ip, il); k += il;
    uint8_t al = (uint8_t)strlen(ap); p[k++] = al; memcpy(p + k, ap, al); k += al;
    session_send(s, MSG_NET_GET, FLAG_RESPONSE, seq, p, (uint16_t)k);
}

static bool rd_str(const uint8_t *pl, uint16_t len, uint16_t *cur, char *out, size_t outsz)
{
    if (*cur >= len) return false;
    uint8_t l = pl[(*cur)++];
    if (*cur + l > len) return false;
    size_t cp = l < outsz - 1 ? l : outsz - 1;
    memcpy(out, pl + *cur, cp); out[cp] = 0; *cur += l;
    return true;
}

static void dispatch(app_session_t *s, const proto_frame_t *f)
{
    const uint8_t *pl = f->payload; uint16_t len = f->payload_len; uint16_t seq = f->seq;

    switch (f->type) {
    case MSG_PING: {
        uint32_t up = (uint32_t)(esp_timer_get_time() / 1000);
        uint32_t hp = esp_get_free_heap_size();
        uint8_t p[8]; size_t k = 0;
        p[k++] = up & 0xFF; p[k++] = (up >> 8) & 0xFF; p[k++] = (up >> 16) & 0xFF; p[k++] = (up >> 24) & 0xFF;
        p[k++] = hp & 0xFF; p[k++] = (hp >> 8) & 0xFF; p[k++] = (hp >> 16) & 0xFF; p[k++] = (hp >> 24) & 0xFF;
        session_send(s, MSG_PING, FLAG_RESPONSE, seq, p, (uint16_t)k);
        break;
    }
    case MSG_INFO: handle_info(s, seq); break;

    case MSG_REBOOT:
        send_ok(s, MSG_REBOOT, seq);
        vTaskDelay(pdMS_TO_TICKS(200));
        esp_restart();
        break;

    case MSG_DALI_SEND: handle_dali_send(s, seq, pl, len); break;

    case MSG_SCAN_START: {
        if (s_busy) { send_err(s, MSG_SCAN_START, seq, ERR_BUSY, "bus occupato"); break; }
        s_scan_from = len >= 1 ? pl[0] : 0;
        s_scan_to   = len >= 2 ? pl[1] : 63;
        if (s_scan_to > 63) s_scan_to = 63;
        s_scan_abort = false; s_busy = true;
        send_ok(s, MSG_SCAN_START, seq);
        xTaskCreate(scan_task, "scan", 4096, NULL, 5, NULL);
        break;
    }
    case MSG_SCAN_ABORT: s_scan_abort = true; send_ok(s, MSG_SCAN_ABORT, seq); break;

    case MSG_COMM_START: {
        if (s_busy) { send_err(s, MSG_COMM_START, seq, ERR_BUSY, "bus occupato"); break; }
        s_busy = true;
        if (commissioning_start() != ESP_OK) { s_busy = false; send_err(s, MSG_COMM_START, seq, ERR_INTERNAL, "start fallito"); break; }
        send_ok(s, MSG_COMM_START, seq);
        xTaskCreate(comm_poll_task, "comm_poll", 3072, NULL, 5, NULL);
        break;
    }
    case MSG_COMM_ASSIGN: {
        if (len < 1) { send_err(s, MSG_COMM_ASSIGN, seq, ERR_BAD_REQUEST, "addr mancante"); break; }
        uint8_t addr = pl[0]; uint16_t cur = 1; char name[LAMP_NAME_MAX] = {0};
        rd_str(pl, len, &cur, name, sizeof(name));
        esp_err_t e = commissioning_assign(addr, name);
        if (e == ESP_OK) send_ok(s, MSG_COMM_ASSIGN, seq);
        else send_err(s, MSG_COMM_ASSIGN, seq, ERR_BAD_REQUEST, "stato non valido");
        break;
    }
    case MSG_COMM_SKIP:
        if (commissioning_skip() == ESP_OK) send_ok(s, MSG_COMM_SKIP, seq);
        else send_err(s, MSG_COMM_SKIP, seq, ERR_BAD_REQUEST, "stato non valido");
        break;
    case MSG_COMM_FINISH:
        commissioning_finish(); s_busy = false; send_ok(s, MSG_COMM_FINISH, seq); break;
    case MSG_COMM_STATUS: {
        comm_status_t st; commissioning_get_status(&st);
        uint8_t p[7]; size_t k = 0;
        p[k++] = (uint8_t)st.state; p[k++] = (uint8_t)st.found_count; p[k++] = (uint8_t)st.remaining;
        uint32_t r = st.current_random;
        p[k++] = r & 0xFF; p[k++] = (r >> 8) & 0xFF; p[k++] = (r >> 16) & 0xFF; p[k++] = (r >> 24) & 0xFF;
        session_send(s, MSG_COMM_STATUS, FLAG_RESPONSE, seq, p, (uint16_t)k);
        break;
    }

    case MSG_MONITOR_START: s->monitor_on = true;  send_ok(s, MSG_MONITOR_START, seq); break;
    case MSG_MONITOR_STOP:  s->monitor_on = false; send_ok(s, MSG_MONITOR_STOP, seq);  break;

    case MSG_LAMP_LIST: handle_lamp_list(s, seq); break;
    case MSG_LAMP_SAVE: {
        if (len < 2) { send_err(s, MSG_LAMP_SAVE, seq, ERR_BAD_REQUEST, "payload corto"); break; }
        lamp_t l = {0}; l.addr = pl[0]; l.level = pl[1]; l.active = true;
        uint16_t cur = 2; rd_str(pl, len, &cur, l.name, sizeof(l.name));
        if (storage_save_lamp(&l) == ESP_OK) send_ok(s, MSG_LAMP_SAVE, seq);
        else send_err(s, MSG_LAMP_SAVE, seq, ERR_INTERNAL, "save fallito");
        break;
    }
    case MSG_LAMP_CLEARALL:
        storage_clear_lamps(); send_ok(s, MSG_LAMP_CLEARALL, seq); break;

    case MSG_NET_GET: handle_net_get(s, seq); break;
    case MSG_NET_SET_STA: {
        uint16_t cur = 0; char ssid[64] = {0}, pass[64] = {0};
        rd_str(pl, len, &cur, ssid, sizeof(ssid)); rd_str(pl, len, &cur, pass, sizeof(pass));
        wifi_cfg_t cfg = {0}; strlcpy(cfg.ssid, ssid, sizeof(cfg.ssid)); strlcpy(cfg.password, pass, sizeof(cfg.password)); cfg.configured = true;
        storage_save_wifi(&cfg);
        wifi_manager_connect_sta(ssid, pass);
        vTaskDelay(pdMS_TO_TICKS(1500));
        char ip[16] = {0}; wifi_manager_get_ip(ip, sizeof(ip));
        uint8_t p[24]; size_t k = 0; p[k++] = wifi_manager_is_sta_connected() ? 1 : 0;
        uint8_t il = (uint8_t)strlen(ip); p[k++] = il; memcpy(p + k, ip, il); k += il;
        session_send(s, MSG_NET_SET_STA, FLAG_RESPONSE, seq, p, (uint16_t)k);
        break;
    }
    case MSG_NET_SET_AP: {
        uint16_t cur = 0; char ssid[32] = {0}, pass[64] = {0}, ip[16] = {0};
        rd_str(pl, len, &cur, ssid, sizeof(ssid)); rd_str(pl, len, &cur, pass, sizeof(pass)); rd_str(pl, len, &cur, ip, sizeof(ip));
        ap_cfg_t ap = {0}; strlcpy(ap.ssid, ssid, sizeof(ap.ssid)); strlcpy(ap.password, pass, sizeof(ap.password)); strlcpy(ap.ip, ip, sizeof(ap.ip)); ap.configured = true;
        storage_save_ap(&ap);
        uint8_t p[2] = { 1, 1 };
        session_send(s, MSG_NET_SET_AP, FLAG_RESPONSE, seq, p, 2);
        break;
    }

    case MSG_OTA_BEGIN: {
        uint32_t size = 0; if (len >= 4) size = pl[0] | (pl[1] << 8) | (pl[2] << 16) | ((uint32_t)pl[3] << 24);
        uint8_t p[1] = { ota_begin(size) == ESP_OK ? 1 : 0 };
        session_send(s, MSG_OTA_BEGIN, FLAG_RESPONSE, seq, p, 1);
        break;
    }
    case MSG_OTA_DATA: {
        uint32_t off = 0; const uint8_t *chunk = pl; uint16_t clen = len;
        if (len >= 4) { off = pl[0] | (pl[1] << 8) | (pl[2] << 16) | ((uint32_t)pl[3] << 24); chunk = pl + 4; clen = len - 4; }
        (void)off;
        esp_err_t e = ota_write(chunk, clen);
        uint32_t rec = ota_received();
        uint8_t p[5]; size_t k = 0; p[k++] = (e == ESP_OK) ? 1 : 0;
        p[k++] = rec & 0xFF; p[k++] = (rec >> 8) & 0xFF; p[k++] = (rec >> 16) & 0xFF; p[k++] = (rec >> 24) & 0xFF;
        session_send(s, MSG_OTA_DATA, FLAG_RESPONSE, seq, p, (uint16_t)k);
        break;
    }
    case MSG_OTA_END: {
        uint8_t p[1] = { ota_end() == ESP_OK ? 1 : 0 };
        session_send(s, MSG_OTA_END, FLAG_RESPONSE, seq, p, 1);
        if (p[0]) { vTaskDelay(pdMS_TO_TICKS(300)); esp_restart(); }
        break;
    }
    case MSG_OTA_ABORT: ota_abort(); send_ok(s, MSG_OTA_ABORT, seq); break;

    default:
        send_err(s, f->type, seq, ERR_UNSUPPORTED, "messaggio non supportato");
        break;
    }
}

static void on_frame(const proto_frame_t *f, void *user)
{
    dispatch((app_session_t *)user, f);
}

esp_err_t app_link_init(void)
{
    s_reg_mtx = xSemaphoreCreateMutex();
    s_tx_mtx  = xSemaphoreCreateMutex();
    if (!s_reg_mtx || !s_tx_mtx) return ESP_ERR_NO_MEM;

    memset(s_sessions, 0, sizeof(s_sessions));
    s_mon_q = xQueueCreate(64, sizeof(mon_evt_t));
    if (!s_mon_q) return ESP_ERR_NO_MEM;

    dali_set_trace_cb(dali_trace, NULL);

    if (xTaskCreate(evt_task, "app_evt", 4096, NULL, 4, NULL) != pdPASS) return ESP_FAIL;
    ESP_LOGI(TAG, "app_link pronto (max %d sessioni, heartbeat %d ms)", APP_LINK_MAX_SESSIONS, APP_HEARTBEAT_MS);
    return ESP_OK;
}

app_session_t *app_link_open(app_write_fn write, void *ctx)
{
    app_session_t *r = NULL;
    xSemaphoreTake(s_reg_mtx, portMAX_DELAY);
    for (int i = 0; i < APP_LINK_MAX_SESSIONS; i++) {
        if (!s_sessions[i].in_use) {
            memset(&s_sessions[i], 0, sizeof(app_session_t));
            s_sessions[i].in_use = true;
            s_sessions[i].write  = write;
            s_sessions[i].ctx    = ctx;
            proto_rx_reset(&s_sessions[i].rx);
            r = &s_sessions[i];
            break;
        }
    }
    xSemaphoreGive(s_reg_mtx);
    if (!r) ESP_LOGW(TAG, "nessuno slot sessione libero");
    return r;
}

void app_link_close(app_session_t *s)
{
    if (!s) return;
    xSemaphoreTake(s_reg_mtx, portMAX_DELAY);
    s->in_use = false;
    xSemaphoreGive(s_reg_mtx);
}

void app_link_feed(app_session_t *s, const uint8_t *data, size_t len)
{
    if (!s || !s->in_use) return;
    proto_rx_feed(&s->rx, data, len, s->scratch, sizeof(s->scratch), on_frame, s);
}
