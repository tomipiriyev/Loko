#include "utils.h"

/* -------------------------------------------------------------------------- */

time_t utils_calc_timestamp_offset(struct tm const *current_time_date) {
    const uint32_t current_year = (uint32_t)(current_time_date->tm_year + 1900);
    const uint32_t offset_year = current_year - (current_year % 5U);

    struct tm offset_time = {
        .tm_year = (int32_t)offset_year - 1900,
        .tm_mon = 0,
        .tm_mday = 1,
        .tm_hour = 0,
        .tm_min = 0,
        .tm_sec = 0,
    };

    return mktime(&offset_time);
}

/* -------------------------------------------------------------------------- */
