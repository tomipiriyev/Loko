#include "air_utils.h"
#include <crc16.h>
#include <math.h>
#include <stddef.h>
#include <utils.h>

static const uint32_t VBAT_MIN = 2700;
static const uint32_t VBAT_MAX = 4200;
static const uint32_t VBAT_SCALE = 100;

static const double COORD_SCALE_32 = 1000000.0;

static const uint8_t WAKE_SIGNATURE_LE_ORDER[LOKO_AIR_WAKEUP_REQUEST_SIGNATURE_LENGTH] = {
    'W', 'A', 'K', 'E', 'U', 'P'
};

#define WAKEUP_REQUEST_CRC_BLOCK_SIZE ((uint32_t)offsetof(loko_air_wakeup_request_t, crc))

/* -------------------------------------------------------------------------- */

uint8_t loko_air_pack_vbat(uint32_t vbat_mv) {

    uint32_t vbat = MIN(vbat_mv, VBAT_MAX);
    vbat = MAX(vbat, VBAT_MIN);
    vbat -= VBAT_MIN;
    return (uint8_t)(vbat / VBAT_SCALE);
}

/* -------------------------------------------------------------------------- */

uint32_t loko_air_unpack_vbat(uint8_t vbat_packed) {
    return (vbat_packed * VBAT_SCALE) + VBAT_MIN;
}

/* -------------------------------------------------------------------------- */

int16_t loko_air_pack_alt(double alt_m) {
    int32_t alt = (int32_t)alt_m;
    alt = MIN(alt, INT16_MAX);
    return (int16_t)MAX(alt, INT16_MIN);
}

/* -------------------------------------------------------------------------- */

void loko_air_pack_lat_lon_32(double lat_lon, uint8_t p_packed_data[4]) {

    int32_t lat_lon_scaled = (int32_t)round(lat_lon * COORD_SCALE_32);

    p_packed_data[0] = (uint8_t)(lat_lon_scaled >> 24);
    p_packed_data[1] = (uint8_t)(lat_lon_scaled >> 16);
    p_packed_data[2] = (uint8_t)(lat_lon_scaled >> 8);
    p_packed_data[3] = (uint8_t)lat_lon_scaled;
}

/* -------------------------------------------------------------------------- */

double loko_air_unpack_lat_lon_32(uint8_t const p_packed_data[4]) {
    int32_t lat_lon_scaled = ((int32_t)p_packed_data[0] << 24) | ((int32_t)p_packed_data[1] << 16) |
                             ((int32_t)p_packed_data[2] << 8) | (int32_t)p_packed_data[3];
    return (double)lat_lon_scaled / COORD_SCALE_32;
}

/* -------------------------------------------------------------------------- */

bool loko_air_wakeup_request_init(loko_air_wakeup_request_t *p_request, uint32_t id1) {
    if (p_request == NULL) {
        return false;
    }

    for (size_t i = 0; i < LOKO_AIR_WAKEUP_REQUEST_SIGNATURE_LENGTH; i++) {
        p_request->signature[i] = WAKE_SIGNATURE_LE_ORDER[i];
    }
    p_request->id1 = id1;
    p_request->crc = crc16_ccitt((const uint8_t *)p_request, WAKEUP_REQUEST_CRC_BLOCK_SIZE, CRC16_CCITT_INIT_VAL);

    return true;
}

/* -------------------------------------------------------------------------- */

bool loko_air_wakeup_request_is_valid(loko_air_wakeup_request_t const *p_request) {
    if (p_request == NULL) {
        return false;
    }

    for (size_t i = 0; i < LOKO_AIR_WAKEUP_REQUEST_SIGNATURE_LENGTH; i++) {
        if (p_request->signature[i] != WAKE_SIGNATURE_LE_ORDER[i]) {
            return false;
        }
    }

    uint16_t crc = crc16_ccitt((const uint8_t *)p_request, WAKEUP_REQUEST_CRC_BLOCK_SIZE, CRC16_CCITT_INIT_VAL);
    return p_request->crc == crc;
}

/* -------------------------------------------------------------------------- */

uint8_t loko_air_pack_timestamp_u24_msb(uint32_t timestamp_offset) {
    return (uint8_t)((timestamp_offset >> 24) & 0x0F);
}

/* -------------------------------------------------------------------------- */

void loko_air_pack_timestamp_u24_lsb(uint8_t p_lsb_data[3], uint32_t timestamp_offset) {
    p_lsb_data[0] = (uint8_t)(timestamp_offset & 0xFF);
    p_lsb_data[1] = (uint8_t)((timestamp_offset >> 8) & 0xFF);
    p_lsb_data[2] = (uint8_t)((timestamp_offset >> 16) & 0xFF);
}

/* -------------------------------------------------------------------------- */

uint32_t loko_air_unpack_timestamp_u24(uint8_t msb_data, uint8_t const p_lsb_data[3]) {

    uint32_t timestamp_offset = ((uint32_t)(msb_data & 0x0F) << 24) | ((uint32_t)p_lsb_data[2] << 16) |
                                ((uint32_t)p_lsb_data[1] << 8) | (uint32_t)p_lsb_data[0];
    return timestamp_offset;
}

/* -------------------------------------------------------------------------- */
