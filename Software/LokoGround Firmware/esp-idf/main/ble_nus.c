#include "ble_nus.h"
#include "pins.h"

#include <string.h>
#include <stdio.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

static const char *TAG = "ble";

// Nordic UART Service UUIDs. BLE_UUID128_INIT takes bytes little-endian, i.e.
// the reverse of the printed 6E400001-B5A3-F393-E0A9-E50E24DCCA9E form.
#define NUS_UUID128(last)                                                      \
    BLE_UUID128_INIT(0x9E, 0xCA, 0xDC, 0x24, 0x0E, 0xE5, 0xA9, 0xE0,           \
                     0x93, 0xF3, 0xA3, 0xB5, (last), 0x00, 0x40, 0x6E)

static const ble_uuid128_t nus_svc_uuid = NUS_UUID128(0x01);
static const ble_uuid128_t nus_tx_uuid  = NUS_UUID128(0x03); // notify
static const ble_uuid128_t nus_rx_uuid  = NUS_UUID128(0x02); // write

static const char    *s_name = "Loko";
static uint8_t        s_own_addr_type;
static uint16_t       s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static uint16_t       s_tx_handle;
static esp_timer_handle_t s_blink_timer;
static bool          s_led_on;
static volatile gpio_num_t s_led_pin = PIN_LED_BLUE; // green while USB powered

static ble_nus_rx_cb_t s_rx_cb;

static void start_advertising(void);

// --- Blue LED: blink while disconnected, solid-on (level 0) when connected ---

static void blink_cb(void *arg)
{
    s_led_on = !s_led_on;
    gpio_set_level(s_led_pin, s_led_on);
}

static void led_disconnected(void)
{
    if (!esp_timer_is_active(s_blink_timer)) {
        esp_timer_start_periodic(s_blink_timer, 300 * 1000); // 300 ms
    }
}

static void led_connected(void)
{
    esp_timer_stop(s_blink_timer);
    gpio_set_level(s_led_pin, 0); // led.value(0) == on in the original
}

void ble_nus_set_status_led(gpio_num_t pin)
{
    if (pin == s_led_pin) return;
    gpio_set_level(s_led_pin, 1); // old LED off
    s_led_pin = pin;
    if (s_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
        gpio_set_level(pin, 0);   // connected: solid on
    }
    // disconnected: the running blink timer drives the new LED
}

// --- GATT access: handle writes to the RX characteristic ---

static int nus_access_cb(uint16_t conn_handle, uint16_t attr_handle,
                         struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        char buf[160];
        uint16_t len = OS_MBUF_PKTLEN(ctxt->om);
        if (len >= sizeof(buf)) len = sizeof(buf) - 1;
        ble_hs_mbuf_to_flat(ctxt->om, buf, len, NULL);
        buf[len] = '\0';
        ESP_LOGI(TAG, "BLE Rx: %s", buf);
        if (s_rx_cb) s_rx_cb(buf);
        return 0;
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static const struct ble_gatt_svc_def gatt_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &nus_svc_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]){
            {
                .uuid = &nus_tx_uuid.u,
                .access_cb = nus_access_cb,
                .flags = BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &s_tx_handle,
            },
            {
                .uuid = &nus_rx_uuid.u,
                .access_cb = nus_access_cb,
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
            },
            {0},
        },
    },
    {0},
};

// --- GAP events ---

static int gap_event(struct ble_gap_event *event, void *arg)
{
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            s_conn_handle = event->connect.conn_handle;
            led_connected();
            ESP_LOGI(TAG, "Connected");
        } else {
            start_advertising();
        }
        return 0;

    case BLE_GAP_EVENT_DISCONNECT:
        s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
        led_disconnected();
        ESP_LOGI(TAG, "Disconnected");
        start_advertising();
        return 0;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        start_advertising();
        return 0;

    default:
        return 0;
    }
}

static void start_advertising(void)
{
    struct ble_hs_adv_fields fields = {0};
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.name = (uint8_t *)s_name;
    fields.name_len = strlen(s_name);
    fields.name_is_complete = 1;

    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "adv_set_fields failed: %d", rc);
        return;
    }

    struct ble_gap_adv_params adv_params = {0};
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;

    rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER,
                           &adv_params, gap_event, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "adv_start failed: %d", rc);
    } else {
        ESP_LOGI(TAG, "ADV: %s", s_name);
    }
}

static void on_sync(void)
{
    ble_hs_util_ensure_addr(0);
    ble_hs_id_infer_auto(0, &s_own_addr_type);
    start_advertising();
}

static void on_reset(int reason)
{
    ESP_LOGW(TAG, "BLE reset, reason=%d", reason);
}

static void host_task(void *param)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

void ble_nus_init(const char *name)
{
    s_name = name;

    const esp_timer_create_args_t targs = {
        .callback = blink_cb,
        .name = "ble_blink",
    };
    esp_timer_create(&targs, &s_blink_timer);
    led_disconnected(); // start in the blinking (disconnected) state

    esp_err_t err = nimble_port_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "BLE init failed, running without BLE: %s",
                 esp_err_to_name(err));
        return;
    }

    ble_svc_gap_init();
    ble_svc_gatt_init();
    ble_gatts_count_cfg(gatt_svcs);
    ble_gatts_add_svcs(gatt_svcs);
    ble_svc_gap_device_name_set(s_name);

    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;

    nimble_port_freertos_init(host_task);
}

bool ble_nus_connected(void)
{
    return s_conn_handle != BLE_HS_CONN_HANDLE_NONE;
}

void ble_nus_send(const char *data)
{
    if (s_conn_handle == BLE_HS_CONN_HANDLE_NONE) return;

    ESP_LOGI(TAG, "TX: %s", data);

    char buf[176];
    int n = snprintf(buf, sizeof(buf), "%s\n", data); // send() appends '\n'
    struct os_mbuf *om = ble_hs_mbuf_from_flat(buf, n);
    if (!om) return;
    int rc = ble_gatts_notify_custom(s_conn_handle, s_tx_handle, om);
    if (rc != 0) {
        ESP_LOGW(TAG, "BLE Send error: %d", rc);
    }
}

void ble_nus_set_rx_handler(ble_nus_rx_cb_t cb)
{
    s_rx_cb = cb;
}

size_t ble_nus_chunk_size(void)
{
    uint16_t mtu = ble_att_mtu(s_conn_handle);
    return mtu > 3 ? mtu - 3 : 20; // 20 = payload at the default MTU
}

bool ble_nus_write(const void *data, size_t len)
{
    // Retry for up to ~5 s while the stack drains its buffers.
    for (int attempt = 0; attempt < 500; attempt++) {
        if (s_conn_handle == BLE_HS_CONN_HANDLE_NONE) return false;

        // Leave some buffers free for the rest of the stack.
        if (os_msys_num_free() > 8) {
            struct os_mbuf *om = ble_hs_mbuf_from_flat(data, len);
            if (om) {
                // Consumes om whether or not it succeeds.
                int rc = ble_gatts_notify_custom(s_conn_handle, s_tx_handle, om);
                if (rc == 0) return true;
                if (rc != BLE_HS_ENOMEM) {
                    ESP_LOGW(TAG, "BLE Send error: %d", rc);
                    return false;
                }
            }
        }
        vTaskDelay(1);
    }
    ESP_LOGW(TAG, "BLE Send timed out");
    return false;
}
