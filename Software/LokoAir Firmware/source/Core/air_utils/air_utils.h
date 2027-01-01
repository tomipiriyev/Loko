#pragma once

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#include <stdbool.h>
#include <stdint.h>

#include <compiler_abstraction.h>

typedef enum packet_data_version_e {
    PACKET_DATA_VERSION_SHORT_24 = 0,
    PACKET_DATA_VERSION_EXTENDED_24 = 1,
    PACKET_DATA_VERSION_ENCRYPTED_24 = 2,
    /* /\ - Previous, not supported here now */
    /* \/ - Actual, supported now */
    PACKET_DATA_VERSION_SHORT_32 = 3,
    PACKET_DATA_VERSION_EXTENDED_32 = 4,
    PACKET_DATA_VERSION_ENCRYPTED_32 = 5,
    /* \/ - Experimental, supported now */
#if CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
    PACKET_DATA_VERSION_SHORT_32_TIME = 6,
    PACKET_DATA_VERSION_EXTENDED_32_TIME = 7,
    PACKET_DATA_VERSION_ENCRYPTED_32_TIME = 8,
#endif  // CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1

    PACKET_DATA_VERSION_MAX = 15,
} packet_data_version_t;

#define LOKO_AIR_WAKEUP_REQUEST_SIGNATURE_LENGTH 6

typedef struct PACKED {
    uint8_t signature[LOKO_AIR_WAKEUP_REQUEST_SIGNATURE_LENGTH];
    uint32_t id1;
    uint16_t crc;
} __packed loko_air_wakeup_request_t;

uint8_t loko_air_pack_vbat(uint32_t vbat_mv);
uint32_t loko_air_unpack_vbat(uint8_t vbat_packed);

/* Altitude in whole meters above mean sea level, negative below it, limited to the int16_t range.
 * alt_m must fit in int32_t. */
int16_t loko_air_pack_alt(double alt_m);

void loko_air_pack_lat_lon_32(double lat_lon, uint8_t p_packed_data[4]);
double loko_air_unpack_lat_lon_32(uint8_t const p_packed_data[4]);

bool loko_air_wakeup_request_init(loko_air_wakeup_request_t *p_request, uint32_t id1);
bool loko_air_wakeup_request_is_valid(loko_air_wakeup_request_t const *request);

uint8_t loko_air_pack_timestamp_u24_msb(uint32_t timestamp_offset);
void loko_air_pack_timestamp_u24_lsb(uint8_t p_lsb_data[3], uint32_t timestamp_offset);
uint32_t loko_air_unpack_timestamp_u24(uint8_t msb_data, uint8_t const p_lsb_data[3]);

#ifdef __cplusplus
}
#endif /* __cplusplus */
