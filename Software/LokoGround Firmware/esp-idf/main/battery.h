#pragma once
#include <stdbool.h>
// Battery voltage sensing via ADC (port of battery_level() in main.py).

void  battery_init(void);

// Battery voltage in volts, averaged and corrected with the ADC calibration.
float battery_level(void);

// Estimated charge, 0..100 %, for a battery voltage. Reads high while charging.
float battery_percent(float volts);

// Charger state, derived from USB presence (GPIO36) and the MCP73832 STAT pin.
typedef enum {
    CHARGE_NONE = 0,   // no USB power: running from battery
    CHARGE_CHARGING,   // USB present, STAT low
    CHARGE_FULL,       // USB present, STAT high (charge complete)
} charge_state_t;

bool           usb_present(void);
charge_state_t charge_state(void);
