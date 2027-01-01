#include "packet.h"

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>

#include "mbedtls/aes.h"
#include "mbedtls/base64.h"
#include "esp_log.h"

static const char *TAG = "packet";

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

size_t packet_hex_decode(const char *hex, uint8_t *out, size_t outlen)
{
    size_t n = strlen(hex) / 2;
    if (n > outlen) n = outlen;
    for (size_t i = 0; i < n; i++) {
        int hi = hexval(hex[i * 2]);
        int lo = hexval(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return i;
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return n;
}

// AES-256-ECB decrypt (the key is 32 bytes, matching ucryptolib aes(key, 1)).
static void aes_ecb_decrypt(const uint8_t key[32], const uint8_t *in,
                            uint8_t *out, size_t len)
{
    mbedtls_aes_context ctx;
    mbedtls_aes_init(&ctx);
    mbedtls_aes_setkey_dec(&ctx, key, 256);
    for (size_t off = 0; off < len; off += 16) {
        mbedtls_aes_crypt_ecb(&ctx, MBEDTLS_AES_DECRYPT, in + off, out + off);
    }
    mbedtls_aes_free(&ctx);
}

static uint8_t checksum8(const uint8_t *data, size_t len)
{
    uint32_t sum = 0;
    for (size_t i = 0; i < len; i++) sum += data[i];
    return (uint8_t)(sum % 256);
}

static uint16_t rd_u16_le(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

// 3-byte signed big-endian, scaled by 10000 (bin_unpack_lat_lon_24).
static double unpack_latlon24(const uint8_t *p)
{
    int32_t v = (p[0] << 16) | (p[1] << 8) | p[2];
    if (v & 0x800000) v -= 0x1000000;
    return v / 10000.0;
}

// 4-byte signed big-endian, scaled by 1000000 (bin_unpack_lat_lon_32).
static double unpack_latlon32(const uint8_t *p)
{
    int64_t v = ((int64_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
    if (v & 0x80000000LL) v -= 0x100000000LL;
    return v / 1000000.0;
}

// vbat nibble -> voltage (bin_unpack_vbat: (vbat + 27) * 0.1).
static double unpack_vbat(uint8_t nib) { return (nib + 27) * 0.1; }

// ---------------------------------------------------------------------------
// Module message + encoding detection
// ---------------------------------------------------------------------------

bool packet_extract_hex(const char *message, char *out, size_t outlen)
{
    // Look for the RX payload wrapper: ... RX "<hex>" ...
    const char *p = strstr(message, "RX \"");
    if (!p) return false;
    p += 4;
    const char *end = strchr(p, '"');
    if (!end) return false;

    size_t n = (size_t)(end - p);
    if (n == 0 || n >= outlen) return false;
    memcpy(out, p, n);
    out[n] = '\0';
    return true;
}

bool packet_is_hex_ascii(const char *hex)
{
    size_t n = strlen(hex);
    for (size_t i = 0; i < n; i++) {
        if (hexval(hex[i]) < 0) return false;
    }
    if (n % 2 != 0) return false;
    for (size_t i = 0; i < n; i += 2) {
        int b = (hexval(hex[i]) << 4) | hexval(hex[i + 1]);
        if (b < 32 || b > 126) return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// String (CSV) packets
// ---------------------------------------------------------------------------

loko_data_t packet_parse_string(const char *csv, const uint8_t key[32])
{
    loko_data_t d = {0};

    char buf[256];
    strncpy(buf, csv, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    char *tok[8];
    int nt = 0;
    char *save = NULL;
    for (char *t = strtok_r(buf, ",", &save); t && nt < 8;
         t = strtok_r(NULL, ",", &save)) {
        tok[nt++] = t;
    }

    if (nt == 5) {
        // id1,id2,lat,lon,vbat
        d.id1 = (uint32_t)atoi(tok[0]);
        d.id2 = (uint32_t)atoi(tok[1]);
        snprintf(d.lat, sizeof(d.lat), "%s", tok[2]);
        snprintf(d.lon, sizeof(d.lon), "%s", tok[3]);
        snprintf(d.vbat, sizeof(d.vbat), "%d", atoi(tok[4]));
        d.valid = true;
    } else if (nt == 7) {
        // id1,id2,lat,lon,alt,mps,vbat
        d.id1 = (uint32_t)atoi(tok[0]);
        d.id2 = (uint32_t)atoi(tok[1]);
        snprintf(d.lat, sizeof(d.lat), "%s", tok[2]);
        snprintf(d.lon, sizeof(d.lon), "%s", tok[3]);
        d.alt = atoi(tok[4]);
        d.mps = atoi(tok[5]);
        snprintf(d.vbat, sizeof(d.vbat), "%d", atoi(tok[6]));
        d.has_alt_mps = true;
        d.valid = true;
    } else if (nt == 3) {
        // id1,id2,<base64 AES-ECB block>  ->  <ffHHHBB>
        d.id1 = (uint32_t)atoi(tok[0]);
        d.id2 = (uint32_t)atoi(tok[1]);

        uint8_t enc[64];
        size_t enclen = 0;
        if (mbedtls_base64_decode(enc, sizeof(enc), &enclen,
                                  (const unsigned char *)tok[2],
                                  strlen(tok[2])) != 0 || enclen < 16) {
            return d; // invalid -> not valid
        }

        uint8_t dec[64];
        aes_ecb_decrypt(key, enc, dec, enclen);

        uint8_t integrity = dec[15];
        if (checksum8(dec, 15) != integrity) {
            ESP_LOGW(TAG, "Can't decrypt, possible wrong key");
            return d;
        }

        float lat, lon;
        memcpy(&lat, dec + 0, 4);   // <f
        memcpy(&lon, dec + 4, 4);   // <f
        uint16_t vbat_mv = rd_u16_le(dec + 8);
        uint16_t alt     = rd_u16_le(dec + 10);
        uint16_t speed   = rd_u16_le(dec + 12);

        snprintf(d.lat, sizeof(d.lat), "%.6f", lat);
        snprintf(d.lon, sizeof(d.lon), "%.6f", lon);
        snprintf(d.vbat, sizeof(d.vbat), "%d", vbat_mv);
        d.alt = alt;
        d.mps = speed;
        d.has_alt_mps = true;
        d.valid = true;
    }

    return d;
}

// ---------------------------------------------------------------------------
// Binary packets (length-dispatched). Always returns a valid struct, mirroring
// parse_loko_bin_packet which never returns None.
// ---------------------------------------------------------------------------

loko_data_t packet_parse_bin(const char *hex, const uint8_t key[32])
{
    loko_data_t d = {0};
    d.valid = true;
    d.has_alt_mps = true; // parse_loko_bin_packet always returns alt/mps keys

    uint8_t data[64];
    size_t n = packet_hex_decode(hex, data, sizeof(data));

    double lat = 0.0, lon = 0.0, vbat = 0.0;
    int alt = 0, speed = 0;
    uint8_t vb;

    if (n == 15) {
        // <IIB3s3s
        memcpy(&d.id1, data + 0, 4);
        memcpy(&d.id2, data + 4, 4);
        vb = data[8];
        vbat = unpack_vbat(vb & 0x0F);
        lat = unpack_latlon24(data + 9);
        lon = unpack_latlon24(data + 12);
    } else if (n == 17) {
        // <IIB4s4s
        memcpy(&d.id1, data + 0, 4);
        memcpy(&d.id2, data + 4, 4);
        vb = data[8];
        vbat = unpack_vbat(vb & 0x0F);
        lat = unpack_latlon32(data + 9);
        lon = unpack_latlon32(data + 13);
    } else if (n == 18) {
        // <IIB3s3sBh
        memcpy(&d.id1, data + 0, 4);
        memcpy(&d.id2, data + 4, 4);
        vb = data[8];
        vbat = unpack_vbat(vb & 0x0F);
        lat = unpack_latlon24(data + 9);
        lon = unpack_latlon24(data + 12);
        speed = data[15];
        alt = (int16_t)rd_u16_le(data + 16);
        d.has_alt_mps = true;
    } else if (n == 20) {
        // <IIB4s4sBh
        memcpy(&d.id1, data + 0, 4);
        memcpy(&d.id2, data + 4, 4);
        vb = data[8];
        vbat = unpack_vbat(vb & 0x0F);
        lat = unpack_latlon32(data + 9);
        lon = unpack_latlon32(data + 13);
        speed = data[17];
        alt = (int16_t)rd_u16_le(data + 18);
        d.has_alt_mps = true;
    } else if (n == 25) {
        // >IIB16s  (note: big-endian ids in the original)
        d.id1 = ((uint32_t)data[0] << 24) | (data[1] << 16) | (data[2] << 8) | data[3];
        d.id2 = ((uint32_t)data[4] << 24) | (data[5] << 16) | (data[6] << 8) | data[7];
        uint8_t outer_ver = data[8];

        uint8_t dec[16];
        aes_ecb_decrypt(key, data + 9, dec, 16);
        uint8_t integrity = dec[15];
        bool ok = (checksum8(dec, 15) == integrity);

        if (outer_ver == 2) {
            // <B3s3sBH5sB
            if (!ok) {
                ESP_LOGW(TAG, "Can't decrypt, possible wrong key");
            } else {
                vbat = unpack_vbat(dec[0] & 0x0F);
                lat = unpack_latlon24(dec + 1);
                lon = unpack_latlon24(dec + 4);
                speed = dec[7];
                alt = rd_u16_le(dec + 8);
                d.has_alt_mps = true;
            }
        } else if (outer_ver == 5) {
            // <B4s4sBH3sB
            if (!ok) {
                ESP_LOGW(TAG, "Can't decrypt, possible wrong key");
            } else {
                vbat = unpack_vbat(dec[0] & 0x0F);
                lat = unpack_latlon32(dec + 1);
                lon = unpack_latlon32(dec + 5);
                speed = dec[9];
                alt = rd_u16_le(dec + 10);
                d.has_alt_mps = true;
            }
        }
    } else {
        ESP_LOGW(TAG, "Ignoring packet of unknown length (%u bytes)", (unsigned)n);
        d.valid = false;
        return d;
    }

    snprintf(d.lat, sizeof(d.lat), "%.6f", lat);
    snprintf(d.lon, sizeof(d.lon), "%.6f", lon);
    snprintf(d.vbat, sizeof(d.vbat), "%g", vbat);
    d.alt = alt;
    d.mps = speed;
    return d;
}

// ---------------------------------------------------------------------------
// Wake-up call: "WAKEUP", the tracker's ID1 and a CRC16, both little-endian.
// Must match loko_air_wakeup_request_t in the tracker firmware (LoKo-Air).
// ---------------------------------------------------------------------------

// CRC-16 CCITT: polynomial 0x1021, initial value 0xFFFF.
static uint16_t crc16_ccitt(const uint8_t *data, size_t len)
{
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)(data[i] << 8);
        for (int bit = 0; bit < 8; bit++) {
            crc = (uint16_t)((crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1);
        }
    }
    return crc;
}

void packet_build_wakeup(uint32_t id1, uint8_t out[PACKET_WAKEUP_LEN])
{
    memcpy(out, "WAKEUP", 6);
    memcpy(out + 6, &id1, 4);
    uint16_t crc = crc16_ccitt(out, 10);
    memcpy(out + 10, &crc, 2);
}

bool packet_parse_wakeup_id1(const char *text, uint32_t *id1)
{
    text += strspn(text, " \r\n");
    if (*text == '\0') {
        *id1 = PACKET_WAKEUP_ALL;
        return true;
    }
    if (!isdigit((unsigned char)*text)) return false;

    char *end;
    unsigned long long v = strtoull(text, &end, 10);
    if (end[strspn(end, " \r\n")] != '\0' || v > UINT32_MAX) return false;
    *id1 = (uint32_t)v;
    return true;
}
