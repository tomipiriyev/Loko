#include "battery.h"
#include "pins.h"

#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_log.h"

static const char *TAG = "battery";
static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali; // NULL if calibration is unavailable

#define VBAT_SAMPLES 32

void battery_init(void)
{
    adc_oneshot_unit_init_cfg_t unit_cfg = {
        .unit_id = VBAT_ADC_UNIT,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &s_adc));

    adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = ADC_ATTEN_DB_12,        // == ATTN_11DB in the MicroPython API
        .bitwidth = ADC_BITWIDTH_12,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc, VBAT_ADC_CHANNEL, &chan_cfg));
    ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc, VUSB_ADC_CHANNEL, &chan_cfg));

    // Charger STAT: open-drain with external pull-up (R1), so no internal pull.
    gpio_config_t stat = {
        .pin_bit_mask = (1ULL << PIN_CHARGER_STAT),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&stat);

    // Use the chip's factory calibration (eFuse). Chips without it fall back to
    // the nominal 1100 mV reference.
    adc_cali_line_fitting_config_t cali_cfg = {
        .unit_id = VBAT_ADC_UNIT,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
        .default_vref = 1100,
    };
    adc_cali_line_fitting_efuse_val_t src = ADC_CALI_LINE_FITTING_EFUSE_VAL_DEFAULT_VREF;
    adc_cali_scheme_line_fitting_check_efuse(&src);
    if (adc_cali_create_scheme_line_fitting(&cali_cfg, &s_cali) != ESP_OK) {
        s_cali = NULL;
    }
    ESP_LOGI(TAG, "ADC initialised, calibration: %s",
             !s_cali ? "none" :
             src == ADC_CALI_LINE_FITTING_EFUSE_VAL_DEFAULT_VREF ? "nominal" : "factory");
}

float battery_level(void)
{
    // Average several readings: a single one jumps by about 10 mV.
    int sum = 0, n = 0;
    for (int i = 0; i < VBAT_SAMPLES; i++) {
        int raw;
        if (adc_oneshot_read(s_adc, VBAT_ADC_CHANNEL, &raw) == ESP_OK) {
            sum += raw;
            n++;
        }
    }
    if (n == 0) return 0.0f;
    int raw = (sum + n / 2) / n;

    // The pin sees half the battery voltage (10k/10k divider R8/R15).
    int mv;
    if (s_cali && adc_cali_raw_to_voltage(s_cali, raw, &mv) == ESP_OK) {
        return 2.0f * mv / 1000.0f;
    }
    // Uncalibrated fallback: the constants from battery_level() in main.py.
    return 2.0f * (raw * 2.1f / 2455.0f);
}

float battery_percent(float volts)
{
    // Typical single-cell LiPo discharge curve at light load. 0 % is the
    // voltage at which main.c powers the device down.
    static const struct { float v, pct; } curve[] = {
        {3.30f, 0},  {3.61f, 5},  {3.69f, 10}, {3.73f, 20}, {3.77f, 30},
        {3.80f, 40}, {3.84f, 50}, {3.87f, 60}, {3.95f, 70}, {4.02f, 80},
        {4.11f, 90}, {4.20f, 100},
    };
    const int n = sizeof(curve) / sizeof(curve[0]);

    if (volts <= curve[0].v) return 0.0f;
    for (int i = 1; i < n; i++) {
        if (volts < curve[i].v) {
            float t = (volts - curve[i - 1].v) / (curve[i].v - curve[i - 1].v);
            return curve[i - 1].pct + t * (curve[i].pct - curve[i - 1].pct);
        }
    }
    return 100.0f;
}

bool usb_present(void)
{
    // V_USB/2 is ~2.5 V when plugged in (raw ~2800+ at 12 dB atten), 0 V when
    // not. 2.5 V sits on the digital VIH edge, hence the ADC. Threshold ~1.2 V.
    int raw = 0;
    if (adc_oneshot_read(s_adc, VUSB_ADC_CHANNEL, &raw) != ESP_OK) {
        return false;
    }
    return raw > 1500;
}

charge_state_t charge_state(void)
{
    if (!usb_present()) {
        return CHARGE_NONE;
    }
    return gpio_get_level(PIN_CHARGER_STAT) == 0 ? CHARGE_CHARGING : CHARGE_FULL;
}
