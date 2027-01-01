#include "CppUTest/TestHarness.h"

#include "air_utils.h"
#include <array>

TEST_GROUP(air_utils_test) {
    void setup() override {
        /* Nothing to do */
    }

    void teardown() override {
        /* Nothing to do */
    }
};

TEST(air_utils_test, vbat_check) {

    CHECK_EQUAL(0, loko_air_pack_vbat(0));
    CHECK_EQUAL(15, loko_air_pack_vbat(5000));

    struct test_data_s {
        uint8_t packed_val;
        uint32_t mv;
    };

    const std::array<test_data_s, 16> TEST_DATA = {
        {
         { 0, 2700 },
         { 1, 2800 },
         { 2, 2900 },
         { 3, 3000 },
         { 4, 3100 },
         { 5, 3200 },
         { 6, 3300 },
         { 7, 3400 },
         { 8, 3500 },
         { 9, 3600 },
         { 10, 3700 },
         { 11, 3800 },
         { 12, 3900 },
         { 13, 4000 },
         { 14, 4100 },
         { 15, 4200 },
         }
    };

    for (const auto &td : TEST_DATA) {
        CHECK_EQUAL(td.packed_val, loko_air_pack_vbat(td.mv));
        CHECK_EQUAL(td.mv, loko_air_unpack_vbat(td.packed_val));
    }
}

TEST(air_utils_test, coord_check) {

    const std::array<double, 11> TEST_COORDS = {
        0.0, 1.0, -1.0, 45.123456, -45.123456, 89.999999, -89.999999, 179.999999, -179.999999, 37.7749, -122.4194,
    };

    for (const auto &coord : TEST_COORDS) {
        std::string packed_data(4, '\0');
        loko_air_pack_lat_lon_32(coord, reinterpret_cast<uint8_t *>(&packed_data[0]));
        double unpacked = loko_air_unpack_lat_lon_32(reinterpret_cast<const uint8_t *>(&packed_data[0]));
        DOUBLES_EQUAL(coord, unpacked, 0.000001);
    }
}

TEST(air_utils_test, loko_air_wakeup_request_init) {
    loko_air_wakeup_request_t request = {};
    CHECK_FALSE(loko_air_wakeup_request_is_valid(&request));
    CHECK_TRUE(loko_air_wakeup_request_init(&request, 0x12345678));
    CHECK_TRUE(loko_air_wakeup_request_is_valid(&request));

    STRNCMP_EQUAL("WAKEUP",
                  reinterpret_cast<const char *>(request.signature),
                  LOKO_AIR_WAKEUP_REQUEST_SIGNATURE_LENGTH);
    CHECK_EQUAL(0x12345678, request.id1);

    CHECK_FALSE(loko_air_wakeup_request_init(nullptr, 0x12345678));
}

TEST(air_utils_test, loko_air_wakeup_request_is_valid) {
    loko_air_wakeup_request_t request = {};
    CHECK_TRUE(loko_air_wakeup_request_init(&request, 0x12345678));
    CHECK_TRUE(loko_air_wakeup_request_is_valid(&request));

    request.id1++;
    CHECK_FALSE(loko_air_wakeup_request_is_valid(&request));
    request.id1--;

    request.crc ^= 1U;
    CHECK_FALSE(loko_air_wakeup_request_is_valid(&request));

    CHECK_FALSE(loko_air_wakeup_request_is_valid(nullptr));
}

TEST(air_utils_test, timestamp_offset) {

    uint32_t timestamp_offset = 12345678;  // Example timestamp offset in seconds
    uint8_t msb = loko_air_pack_timestamp_u24_msb(timestamp_offset);
    uint8_t lsb[3] = { 0 };
    loko_air_pack_timestamp_u24_lsb(lsb, timestamp_offset);

    uint32_t unpacked_offset = loko_air_unpack_timestamp_u24(msb, lsb);
    CHECK_EQUAL(timestamp_offset, unpacked_offset);

    /////
    timestamp_offset = 0;
    msb = loko_air_pack_timestamp_u24_msb(timestamp_offset);
    loko_air_pack_timestamp_u24_lsb(lsb, timestamp_offset);

    unpacked_offset = loko_air_unpack_timestamp_u24(msb, lsb);
    CHECK_EQUAL(0, unpacked_offset);

    /////
    timestamp_offset = 1;
    msb = loko_air_pack_timestamp_u24_msb(timestamp_offset);
    loko_air_pack_timestamp_u24_lsb(lsb, timestamp_offset);

    unpacked_offset = loko_air_unpack_timestamp_u24(msb, lsb);
    CHECK_EQUAL(1, unpacked_offset);

    /////
    timestamp_offset = 0;
    msb = loko_air_pack_timestamp_u24_msb(timestamp_offset);
    loko_air_pack_timestamp_u24_lsb(lsb, timestamp_offset);

    unpacked_offset = loko_air_unpack_timestamp_u24(msb, lsb);
    CHECK_EQUAL(0, unpacked_offset);

    /////
    timestamp_offset = 0x0FFFFFFF;  // Maximum 28-bit value
    msb = loko_air_pack_timestamp_u24_msb(timestamp_offset);
    loko_air_pack_timestamp_u24_lsb(lsb, timestamp_offset);

    unpacked_offset = loko_air_unpack_timestamp_u24(msb, lsb);
    CHECK_EQUAL(0x0FFFFFFF, unpacked_offset);
}

TEST(air_utils_test, pack_alt) {
    CHECK_EQUAL(0, loko_air_pack_alt(0.0));
    CHECK_EQUAL(13, loko_air_pack_alt(13.2));
    CHECK_EQUAL(1097, loko_air_pack_alt(1097.36));

    /* Below sea level */
    CHECK_EQUAL(-24, loko_air_pack_alt(-24.6));
    CHECK_EQUAL(-430, loko_air_pack_alt(-430.0));

    CHECK_EQUAL(INT16_MAX, loko_air_pack_alt(32767.0));
    CHECK_EQUAL(INT16_MAX, loko_air_pack_alt(80000.0));
    CHECK_EQUAL(INT16_MIN, loko_air_pack_alt(-32768.0));
    CHECK_EQUAL(INT16_MIN, loko_air_pack_alt(-80000.0));
}
