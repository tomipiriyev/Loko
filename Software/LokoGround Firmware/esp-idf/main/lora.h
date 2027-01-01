#pragma once
//
// LoRa module driver (port of lora_set / lora_data_receive and the UART(2) link).
// The module is a Seeed-style transceiver driven over UART with AT commands.
//
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

void lora_init(void);

// Put the module into TEST mode and configure RF (frequency in Hz, spreading factor 7..12).
void lora_set(uint32_t freq_hz, uint8_t sf);

// Start continuous LoRa packet reception (AT+TEST=RXLRPKT).
void lora_data_receive(void);

// Send one packet, then go back to receiving. Blocks until the module reports
// that the packet is out (12 bytes at SF12 take about 1.3 s). Returns false if
// it never does.
bool lora_send(const uint8_t *data, size_t len);

// Read up to maxlen-1 bytes (NUL-terminated). Returns bytes read, 0 on timeout.
int  lora_read(char *buf, size_t maxlen, uint32_t timeout_ms);
