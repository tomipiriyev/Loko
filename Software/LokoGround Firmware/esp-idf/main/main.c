//
// Loko ground station -- ESP-IDF C port of main.py.
//
// Receives GPS positions from remote Loko trackers over LoRa, decodes them
// (plain CSV / binary / AES-encrypted), logs every packet, and relays the
// position of the configured tracker (matching id2) to a phone over BLE.
//
#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "driver/gpio.h"
#include "nvs_flash.h"
#include "esp_system.h"
#include "esp_log.h"

#include "pins.h"
#include "settings.h"
#include "log_manager.h"
#include "log_download.h"
#include "battery.h"
#include "lora.h"
#include "packet.h"
#include "ble_nus.h"
#include "console.h"

static const char *TAG = "main";

#define LOW_BATT_VOLTS 3.3f

static settings_t s_settings;
static SemaphoreHandle_t s_button_sem;

// --- Button: long-press toggles the power-hold latch (port of button_timer) --

static void IRAM_ATTR button_isr(void *arg)
{
    BaseType_t hp = pdFALSE;
    xSemaphoreGiveFromISR(s_button_sem, &hp);
    if (hp) portYIELD_FROM_ISR();
}

static void button_task(void *arg)
{
    while (1) {
        if (xSemaphoreTake(s_button_sem, portMAX_DELAY) == pdTRUE) {
            ESP_LOGI(TAG, "Power value: %d", gpio_get_level(PIN_POWER_CTRL));
            if (gpio_get_level(PIN_BUTTON) == 0) {
                ESP_LOGI(TAG, "counting till 3");
                vTaskDelay(pdMS_TO_TICKS(2000));
                if (gpio_get_level(PIN_BUTTON) == 0) {
                    gpio_set_level(PIN_LED_RED, !gpio_get_level(PIN_LED_GREEN));
                    gpio_set_level(PIN_POWER_CTRL, !gpio_get_level(PIN_POWER_CTRL));
                    ESP_LOGI(TAG, "Power value: %d", gpio_get_level(PIN_POWER_CTRL));
                } else {
                    ESP_LOGI(TAG, "Button released");
                }
            }
        }
    }
}

// --- One-time hardware setup -------------------------------------------------

static void gpio_setup(void)
{
    gpio_config_t out = {
        .pin_bit_mask = (1ULL << PIN_LED_BLUE) | (1ULL << PIN_LED_RED) |
                        (1ULL << PIN_LED_GREEN) | (1ULL << PIN_POWER_CTRL),
        .mode = GPIO_MODE_INPUT_OUTPUT, // INPUT_OUTPUT so gpio_get_level reads back
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&out);

    // BUTTON is on GPIO35 (input-only, no internal pull -> external pull-up).
    gpio_config_t btn = {
        .pin_bit_mask = (1ULL << PIN_BUTTON),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_NEGEDGE,
    };
    gpio_config(&btn);
}

// Startup LED dance + power latch, matching the top of main().
static void startup_sequence(void)
{
    gpio_set_level(PIN_LED_BLUE, 0);
    vTaskDelay(pdMS_TO_TICKS(500));
    gpio_set_level(PIN_LED_BLUE, 1);
    gpio_set_level(PIN_LED_RED, 0);
    vTaskDelay(pdMS_TO_TICKS(500));
    gpio_set_level(PIN_LED_RED, 1);
    gpio_set_level(PIN_LED_GREEN, 0);
    vTaskDelay(pdMS_TO_TICKS(500));
    gpio_set_level(PIN_LED_GREEN, 1);
    gpio_set_level(PIN_POWER_CTRL, 1); // latch power on
    gpio_set_level(PIN_LED_GREEN, 0);
    vTaskDelay(pdMS_TO_TICKS(500));
    gpio_set_level(PIN_LED_GREEN, 1);
}

// --- Charge indication -------------------------------------------------------
// The BLE status LED (blink = disconnected, solid = connected) is green while
// USB power is present and blue otherwise. With USB present, red is solid once
// the battery is full: charger reports done, or battery >= 4.0 V (cleared
// below 3.95 V so it doesn't flicker). LEDs are active-low. Called every ~100 ms.
#define FULL_ON_VOLTS  4.0f
#define FULL_OFF_VOLTS 3.95f

static void charge_led_update(void)
{
    static charge_state_t last = CHARGE_NONE;
    static bool full = false;
    static int tick = 0;

    if (++tick % 5 != 0) return; // evaluate every 500 ms
    charge_state_t st = charge_state();

    if (st != last) {
        ESP_LOGI(TAG, "Charger: %s", st == CHARGE_CHARGING ? "charging" :
                                    st == CHARGE_FULL ? "full" : "no USB");
        ble_nus_set_status_led(st == CHARGE_NONE ? PIN_LED_BLUE : PIN_LED_GREEN);
        last = st;
    }

    bool now_full = false;
    if (st != CHARGE_NONE) {
        float v = battery_level();
        now_full = (st == CHARGE_FULL) || v >= FULL_ON_VOLTS ||
                   (full && v >= FULL_OFF_VOLTS);
    }
    if (now_full != full) {
        ESP_LOGI(TAG, "Battery full: %s", now_full ? "yes" : "no");
        gpio_set_level(PIN_LED_RED, now_full ? 0 : 1);
        full = now_full;
    }
}

// --- Decode one received line and act on it ----------------------------------

static void handle_lora_line(const char *line)
{
    char hex[256];
    if (!packet_extract_hex(line, hex, sizeof(hex))) return;

    loko_data_t d;
    char loko_string[256];

    if (packet_is_hex_ascii(hex)) {
        // ASCII CSV packet: hex -> text, then parse the comma-separated fields.
        char csv[200];
        size_t clen = packet_hex_decode(hex, (uint8_t *)csv, sizeof(csv) - 1);
        csv[clen] = '\0';
        ESP_LOGI(TAG, "LokoMessage: %s", csv);

        d = packet_parse_string(csv, s_settings.key);
        if (!d.valid) return;
        snprintf(loko_string, sizeof(loko_string), "%s", csv);
    } else {
        d = packet_parse_bin(hex, s_settings.key);
        if (!d.valid) return;
        snprintf(loko_string, sizeof(loko_string), "%lu,%lu,%s,%s,%s,%d,%d",
                 (unsigned long)d.id1, (unsigned long)d.id2, d.lat, d.lon,
                 d.vbat, d.alt, d.mps);
        ESP_LOGI(TAG, "LokoMessage: %s", loko_string);
    }

    // Log every decoded packet, regardless of id match.
    char entry[256];
    int p = snprintf(entry, sizeof(entry),
                     "ID1=%lu, ID2=%lu, LAT=%s, LON=%s, VBAT=%s",
                     (unsigned long)d.id1, (unsigned long)d.id2,
                     d.lat, d.lon, d.vbat);
    if (d.has_alt_mps && p > 0 && p < (int)sizeof(entry)) {
        snprintf(entry + p, sizeof(entry) - p, ", ALT=%d, MPS=%d", d.alt, d.mps);
    }
    log_manager_add(entry);

    // Relay only the configured tracker's position over BLE.
    if (d.id2 == s_settings.id2) {
        if (log_download_active()) {
            ESP_LOGI(TAG, "Log download running, position not relayed");
        } else if (ble_nus_connected()) {
            ble_nus_send(loko_string);
        } else {
            ESP_LOGI(TAG, "BLE not connected");
        }
    } else {
        ESP_LOGI(TAG, "DEBUG:Received unexpected ID2=%lu, Expected=%lu",
                 (unsigned long)d.id2, (unsigned long)s_settings.id2);
    }
}

// --- Wake-up call ------------------------------------------------------------
// A tracker sleeping in request mode answers it with one position, then goes
// back to sleep.

static bool send_wakeup(uint32_t id1)
{
    uint8_t call[PACKET_WAKEUP_LEN];
    packet_build_wakeup(id1, call);
    if (!lora_send(call, sizeof(call))) {
        ESP_LOGW(TAG, "Wake-up call failed, no answer from the LoRa module");
        return false;
    }
    if (id1 == PACKET_WAKEUP_ALL) {
        ESP_LOGI(TAG, "Wake-up call sent to all trackers");
    } else {
        ESP_LOGI(TAG, "Wake-up call sent to ID1=%lu", (unsigned long)id1);
    }
    return true;
}

void app_main(void)
{
    // NVS for settings.
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    // NimBLE logs every notify at INFO, which floods the console; quiet it.
    esp_log_level_set("NimBLE", ESP_LOG_WARN);

    gpio_setup();
    battery_init();
    gpio_install_isr_service(0);

    float volts = battery_level();
    ESP_LOGI(TAG, "Battery: %.2f V (%.0f %%)", volts, battery_percent(volts));
    startup_sequence();

    log_manager_init();
    ESP_LOGI(TAG, "Log manager initialised");

    settings_init(&s_settings);
    console_start(&s_settings);

    // Button long-press handling.
    s_button_sem = xSemaphoreCreateBinary();
    xTaskCreate(button_task, "button", 3072, NULL, 6, NULL);
    gpio_isr_handler_add(PIN_BUTTON, button_isr, NULL);

    // Pick the status LED before BLE starts blinking it; the main loop only
    // starts after LoRa setup, which takes several seconds.
    if (usb_present()) ble_nus_set_status_led(PIN_LED_GREEN);
    log_download_init();
    ble_nus_init("LOKO");
    lora_init();
    lora_set(s_settings.freq, s_settings.sf);
    lora_data_receive();

    int bt_counter = 0;
    char rxbuf[512];

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(100));

        charge_led_update();

        // Don't cut power on a flat battery while USB is charging it.
        if (!usb_present() && battery_level() < LOW_BATT_VOLTS) {
            ESP_LOGW(TAG, "Battery level too low. Powering down to protect cell.");
            vTaskDelay(pdMS_TO_TICKS(100));
            gpio_set_level(PIN_POWER_CTRL, 0); // release power latch
        }

        if (console_exit_requested()) {
            ESP_LOGI(TAG, "Exit requested, rebooting");
            esp_restart();
        }

        uint32_t wakeup_id1;
        if (console_wakeup_requested(&wakeup_id1)) send_wakeup(wakeup_id1);
        if (log_download_wakeup_requested(&wakeup_id1)) {
            log_download_wakeup_done(send_wakeup(wakeup_id1));
        }

        // Push battery percentage while connected, ~every 3s. (The original
        // main.py sent it on essentially every loop iteration, flooding BLE.)
        if (ble_nus_connected() && !log_download_active() &&
            (bt_counter % 15 == 0)) {
            float pct = battery_percent(battery_level());
            char s[16];
            snprintf(s, sizeof(s), "%.2f", pct);
            ble_nus_send(s);
        }
        bt_counter++;

        int len = lora_read(rxbuf, sizeof(rxbuf), 100);
        if (len <= 0) continue;
        // At 9600 baud a long packet's line takes ~70 ms, so the read
        // window can split it. Keep reading until the line is complete.
        while (rxbuf[len - 1] != '\n' && len < (int)sizeof(rxbuf) - 1) {
            int more = lora_read(rxbuf + len, sizeof(rxbuf) - len, 100);
            if (more <= 0) break;
            len += more;
        }
        ESP_LOGI(TAG, "LoraRx: %s", rxbuf);

        handle_lora_line(rxbuf);
    }
}
