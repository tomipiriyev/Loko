#pragma once
//
// Device configuration, persisted to NVS (replaces the SETTINGS class that used
// settings.json in the MicroPython firmware).
//
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef struct {
    uint32_t id2;            // which tracker's ID2 this station relays
    uint32_t freq;           // LoRa frequency in Hz
    uint8_t  sf;             // LoRa spreading factor, 7..12
    char     p2p_key_hex[65];// 64 hex chars + NUL
    uint8_t  key[32];        // derived 32-byte AES key
} settings_t;

// Load from NVS into *s, applying defaults and the MHz->Hz migration.
void settings_init(settings_t *s);

// Persist *s back to NVS.
void settings_save(const settings_t *s);

// Update the key from a 64-char hex string and re-derive the key bytes.
void settings_set_key_hex(settings_t *s, const char *hex);

// True if the string is exactly 64 hexadecimal characters.
bool settings_valid_key_hex(const char *hex);
