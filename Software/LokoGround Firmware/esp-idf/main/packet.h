#pragma once
//
// LoRa payload decoding (port of the parse_* / bin_unpack_* helpers in main.py).
//
// Lat/lon are kept as formatted strings throughout, exactly like the original,
// which deliberately avoided float() on the CSV path so coordinates are not
// rounded to five decimals. vbat is also stored as text because the original
// mixes integer (string packets) and voltage-float (binary packets) values.
//
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef struct {
    bool     valid;
    uint32_t id1;
    uint32_t id2;
    char     lat[24];
    char     lon[24];
    char     vbat[16];
    int      alt;
    int      mps;
    bool     has_alt_mps;
} loko_data_t;

// Extract the hex payload from a module line like:
//   +TEST: RX "30302C..."   ->   "30302C..."
// Returns true and fills out (NUL-terminated) when a payload is found.
bool packet_extract_hex(const char *message, char *out, size_t outlen);

// True when the hex string decodes to all-printable ASCII (the CSV path marker).
bool packet_is_hex_ascii(const char *hex);

// Decode a hex string into bytes. Returns number of bytes written.
size_t packet_hex_decode(const char *hex, uint8_t *out, size_t outlen);

// Parse a decoded ASCII CSV packet (3, 5 or 7 fields). 3 fields => AES payload.
loko_data_t packet_parse_string(const char *csv, const uint8_t key[32]);

// Parse a binary packet given as a hex string (length-dispatched).
// valid is false for a length no format uses.
loko_data_t packet_parse_bin(const char *hex, const uint8_t key[32]);

// Build the call that wakes a tracker sleeping in request mode. id1 selects the
// tracker, PACKET_WAKEUP_ALL calls every tracker.
#define PACKET_WAKEUP_LEN 12
#define PACKET_WAKEUP_ALL 0xFFFFFFFFu
void packet_build_wakeup(uint32_t id1, uint8_t out[PACKET_WAKEUP_LEN]);

// Parse the ID1 typed after a "wakeup" command. Empty text means all trackers.
// Returns false if it is not a whole number from 0 to 4294967295.
bool packet_parse_wakeup_id1(const char *text, uint32_t *id1);
