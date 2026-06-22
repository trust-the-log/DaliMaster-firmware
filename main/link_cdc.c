#include "link_cdc.h"
#include "app_link.h"
#include "config.h"
#include "tinyusb.h"
#include "tusb_cdc_acm.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

static const char *TAG = "link_cdc";
static app_session_t *s_cdc = NULL;
static uint8_t s_rx[256];

static const tusb_desc_device_t s_desc_device = {
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = 0x0200,
    .bDeviceClass       = TUSB_CLASS_MISC,
    .bDeviceSubClass    = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol    = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor           = USB_VID,
    .idProduct          = USB_PID,
    .bcdDevice          = 0x0100,
    .iManufacturer      = 0x01,
    .iProduct           = 0x02,
    .iSerialNumber      = 0x03,
    .bNumConfigurations = 0x01,
};

static const char *s_str_desc[] = {
    (const char[]){ 0x09, 0x04 },   
    USB_MANUFACTURER,               
    USB_PRODUCT,                   
    USB_SERIAL,                   
    "DaliMaster CDC",               
};

static void cdc_write(void *ctx, const uint8_t *data, size_t len)
{
    (void)ctx;
    size_t off = 0;
    while (off < len) {
        size_t w = tinyusb_cdcacm_write_queue(TINYUSB_CDC_ACM_0, (uint8_t *)(data + off), len - off);
        if (w == 0) { tinyusb_cdcacm_write_flush(TINYUSB_CDC_ACM_0, pdMS_TO_TICKS(20)); continue; }
        off += w;
    }
    tinyusb_cdcacm_write_flush(TINYUSB_CDC_ACM_0, pdMS_TO_TICKS(20));
}

static void cdc_rx_cb(int itf, cdcacm_event_t *event)
{
    (void)event;
    size_t rx = 0;
    do {
        if (tinyusb_cdcacm_read(itf, s_rx, sizeof(s_rx), &rx) != ESP_OK) break;
        if (rx && s_cdc) app_link_feed(s_cdc, s_rx, rx);
    } while (rx == sizeof(s_rx));
}

esp_err_t link_cdc_init(void)
{
    const tinyusb_config_t tusb_cfg = {
        .device_descriptor        = &s_desc_device,
        .string_descriptor        = s_str_desc,
        .string_descriptor_count  = sizeof(s_str_desc) / sizeof(s_str_desc[0]),
        .external_phy             = false,
        .configuration_descriptor = NULL,
    };
    esp_err_t err = tinyusb_driver_install(&tusb_cfg);
    if (err != ESP_OK) { ESP_LOGE(TAG, "tinyusb_driver_install: %s", esp_err_to_name(err)); return err; }

    const tinyusb_config_cdcacm_t acm_cfg = {
        .usb_dev                   = TINYUSB_USBDEV_0,
        .cdc_port                  = TINYUSB_CDC_ACM_0,
        .rx_unread_buf_sz          = 512,
        .callback_rx               = &cdc_rx_cb,
        .callback_rx_wanted_char   = NULL,
        .callback_line_state_changed = NULL,
        .callback_line_coding_changed = NULL,
    };
    err = tusb_cdc_acm_init(&acm_cfg);
    if (err != ESP_OK) { ESP_LOGE(TAG, "tusb_cdc_acm_init: %s", esp_err_to_name(err)); return err; }

    s_cdc = app_link_open(cdc_write, NULL);
    ESP_LOGI(TAG, "USB-CDC pronto come '%s'", USB_PRODUCT);
    return s_cdc ? ESP_OK : ESP_FAIL;
}
