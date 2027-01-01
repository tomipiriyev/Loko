#pragma once
//
// Hardware pin map for the Loko ground station.
//
// Mirrors the `if 1:` (production) branch of main.py. The original also carried
// a "Loko debug board" pin map in the `else:` branch -- those GPIOs are kept in
// the trailing comments so the alternate board can be re-enabled if needed.
//
#include "driver/gpio.h"
#include "driver/uart.h"
#include "hal/adc_types.h"

// Battery sense: ADC(Pin(39)) -> ADC1 channel 3 (GPIO39).   (debug board: GPIO1)
#define VBAT_ADC_UNIT       ADC_UNIT_1
#define VBAT_ADC_CHANNEL    ADC_CHANNEL_3

// USB presence: V_USB through a 10k/10k divider (R9/R16) -> GPIO36 (SENSOR_VP)
// = ADC1 channel 0. Reads ~2.5 V with USB plugged in, 0 V without.
#define VUSB_ADC_CHANNEL    ADC_CHANNEL_0

// MCP73832 STAT (open-drain, 10k pull-up R1 to 3.3V) -> GPIO33.
// Low = charging; high = charge complete (or no USB / no battery).
#define PIN_CHARGER_STAT    GPIO_NUM_33

#define PIN_BUTTON          GPIO_NUM_35   // Pin(35, IN)   (debug board: GPIO0)
#define PIN_POWER_CTRL      GPIO_NUM_12   // Pin(12, OUT) self-latching power hold
#define PIN_LED_BLUE        GPIO_NUM_21   // Pin(21, OUT)  (debug board: GPIO47)
#define PIN_LED_RED         GPIO_NUM_18   // Pin(18, OUT)  (debug board: GPIO36)
#define PIN_LED_GREEN       GPIO_NUM_19   // Pin(19, OUT)  (debug board: GPIO37)

// LoRa module link: UART(2, 9600). ESP32 UART2 default pins are TX=17, RX=16.
#define LORA_UART_NUM       UART_NUM_2
#define LORA_UART_BAUD      9600
#define LORA_UART_TX        GPIO_NUM_17
#define LORA_UART_RX        GPIO_NUM_16
#define LORA_UART_BUFSIZE   1024
