#pragma once
//
// Nordic UART Service (NUS) BLE peripheral (port of the LOKO_BLE class).
// Advertises as the given name, notifies position strings on the TX char, and
// drives the blue LED: blinking while disconnected, solid when connected.
//
#include <stdbool.h>
#include <stddef.h>
#include "driver/gpio.h"

void ble_nus_init(const char *name);
bool ble_nus_connected(void);

// Notify a string on the TX characteristic (a '\n' is appended, as in send()).
void ble_nus_send(const char *data);

// Choose which LED shows BLE status (blink = disconnected, solid = connected).
// Blue by default; main switches it to green while USB power is present.
void ble_nus_set_status_led(gpio_num_t pin);

// Called with the text the phone writes to the RX characteristic. Runs in the
// BLE host task, so it must not block.
typedef void (*ble_nus_rx_cb_t)(const char *text);
void ble_nus_set_rx_handler(ble_nus_rx_cb_t cb);

// Largest payload one notification can carry with the negotiated MTU.
size_t ble_nus_chunk_size(void);

// Notify raw bytes (at most ble_nus_chunk_size()), waiting while the BLE stack
// is busy. Returns false if the link is gone or stays blocked.
bool ble_nus_write(const void *data, size_t len);
