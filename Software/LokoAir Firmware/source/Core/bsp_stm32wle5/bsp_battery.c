#include <string.h>

#include "bsp.h"
#include "bsp_battery.h"

/* -------------------------------------------------------------------------- */

static uint32_t _battery_voltage = 0;

/* -------------------------------------------------------------------------- */

static uint32_t _low_pass_filter(uint32_t input, uint32_t prev) {
    // ALPHA = 0.2 => output = prev * 0.8 + input * 0.2
    const uint32_t ALPHA_MULTIPLIER = 2U;
    const uint32_t MULTIPLIER_BASE = 10U;

    return ((prev * (MULTIPLIER_BASE - ALPHA_MULTIPLIER)) + (input * ALPHA_MULTIPLIER)) / MULTIPLIER_BASE;
}

/* -------------------------------------------------------------------------- */

void bsp_battery_measure(void) {
    uint32_t measured_voltage = bsp_adc_get_vbat_mv();
    if (_battery_voltage == 0) {
        _battery_voltage = measured_voltage;
        return;
    }

    _battery_voltage = _low_pass_filter(measured_voltage, _battery_voltage);
}

/* -------------------------------------------------------------------------- */

uint32_t bsp_battery_get_voltage(void) {
    return _battery_voltage;
}

/* -------------------------------------------------------------------------- */
