#include "CppUTest/TestHarness.h"
#include "utils.h"

TEST_GROUP(utils_test) {
    void setup() final {
        // Nothing to set up
    }

    void teardown() final {
        // Nothing to tear down
    }

    time_t helper_calc_timestamp_for_year(uint32_t year) {
        struct tm test_time = {
            .tm_sec = 0,
            .tm_min = 0,
            .tm_hour = 0,
            .tm_mday = 1,                       // 1st
            .tm_mon = 0,                        // January
            .tm_year = (int32_t)(year - 1900),  // Year offset from 1900
            .tm_wday = 0,
            .tm_yday = 0,
            .tm_isdst = 0,
#ifdef __USE_MISC
            .tm_gmtoff = 0, /* Seconds east of UTC.  */
            .tm_zone = "",  /* Timezone abbreviation.  */
#else
            .tm_gmtoff = 0, /* Seconds east of UTC.  */
            .tm_zone = "",  /* Timezone abbreviation.  */
#endif
        };
        return mktime(&test_time);
    }

    struct tm helper_fill_tm(uint32_t year, uint32_t month, uint32_t day) {
        struct tm time_date = {
            .tm_sec = 0,
            .tm_min = 0,
            .tm_hour = 0,
            .tm_mday = (int32_t)day,
            .tm_mon = (int32_t)(month - 1),     // tm_mon is 0-11, but month in data is 1-12
            .tm_year = (int32_t)(year - 1900),  // tm_year is years since 1900, but year in data is offset from 2000
            .tm_wday = 0,
            .tm_yday = 0,
            .tm_isdst = 0,
#ifdef __USE_MISC
            .tm_gmtoff = 0, /* Seconds east of UTC.  */
            .tm_zone = "",  /* Timezone abbreviation.  */
#else
            .tm_gmtoff = 0, /* Seconds east of UTC.  */
            .tm_zone = "",  /* Timezone abbreviation.  */
#endif
        };

        return time_date;
    }
};

TEST(utils_test, calc_timestamp_offset) {

    time_t res_offset = 0;

    struct tm test_time_2025 = helper_fill_tm(2025, 1, 1);
    res_offset = utils_calc_timestamp_offset(&test_time_2025);
    CHECK(res_offset == helper_calc_timestamp_for_year(2025));

    struct tm test_time_2026 = helper_fill_tm(2026, 2, 1);
    res_offset = utils_calc_timestamp_offset(&test_time_2026);
    CHECK(res_offset == helper_calc_timestamp_for_year(2025));

    struct tm test_time_2027 = helper_fill_tm(2027, 3, 1);
    res_offset = utils_calc_timestamp_offset(&test_time_2027);
    CHECK(res_offset == helper_calc_timestamp_for_year(2025));

    struct tm test_time_2029 = helper_fill_tm(2029, 4, 1);
    res_offset = utils_calc_timestamp_offset(&test_time_2029);
    CHECK(res_offset == helper_calc_timestamp_for_year(2025));

    struct tm test_time_2030 = helper_fill_tm(2030, 5, 1);
    res_offset = utils_calc_timestamp_offset(&test_time_2030);
    CHECK(res_offset == helper_calc_timestamp_for_year(2030));

    struct tm test_time_2031 = helper_fill_tm(2031, 6, 1);
    res_offset = utils_calc_timestamp_offset(&test_time_2031);
    CHECK(res_offset == helper_calc_timestamp_for_year(2030));
}
