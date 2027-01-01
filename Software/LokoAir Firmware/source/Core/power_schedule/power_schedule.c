#include "power_schedule.h"

#include <stddef.h>

#define MINUTES_PER_DAY (24U * 60U)
#define SECONDS_PER_MIN (60U)

/* -------------------------------------------------------------------------- */

static bool _datetime_is_valid(const power_schedule_datetime_t *dt) {
    if (dt == NULL) {
        return false;
    }

    if ((dt->year < 2020U) || (dt->month < 1U) || (dt->month > 12U) || (dt->day < 1U) || (dt->day > 31U)) {
        return false;
    }

    return (dt->hours < 24U) && (dt->minutes < 60U) && (dt->seconds < 60U);
}

/* -------------------------------------------------------------------------- */

bool power_schedule_is_configured(const power_schedule_config_t *config) {
    if (config == NULL) {
        return false;
    }

    if ((config->enabled == false) || (config->duration_min == 0U)) {
        return false;
    }

    return (config->start_hour < 24U) && (config->start_minute < 60U);
}

/* -------------------------------------------------------------------------- */

static bool _is_window_active_at_minute(const power_schedule_config_t *config, uint32_t day_minute) {
    if (config->duration_min >= MINUTES_PER_DAY) {
        return true;
    }

    uint32_t start_minute = ((uint32_t)config->start_hour * 60U) + config->start_minute;
    uint32_t elapsed = ((day_minute + MINUTES_PER_DAY) - start_minute) % MINUTES_PER_DAY;
    return elapsed < config->duration_min;
}

/* -------------------------------------------------------------------------- */

bool power_schedule_evaluate_utc(const power_schedule_config_t *config,
                                 const power_schedule_datetime_t *now_utc,
                                 power_schedule_status_t *status) {
    if ((power_schedule_is_configured(config) == false) || (_datetime_is_valid(now_utc) == false) || (status == NULL)) {
        return false;
    }

    uint32_t now_day_minute = ((uint32_t)now_utc->hours * 60U) + now_utc->minutes;

    status->in_window = _is_window_active_at_minute(config, now_day_minute);
    status->seconds_until_window_start = 0U;
    status->seconds_until_window_end = POWER_SCHEDULE_SECONDS_NEVER;

    if (status->in_window == true) {
        for (uint32_t minute_offset = 1U; minute_offset <= MINUTES_PER_DAY; minute_offset++) {
            uint32_t check_minute = (now_day_minute + minute_offset) % MINUTES_PER_DAY;
            if (_is_window_active_at_minute(config, check_minute) == false) {
                status->seconds_until_window_end = (minute_offset * SECONDS_PER_MIN) - now_utc->seconds;
                break;
            }
        }
    } else {
        for (uint32_t minute_offset = 0U; minute_offset <= MINUTES_PER_DAY; minute_offset++) {
            uint32_t check_minute = (now_day_minute + minute_offset) % MINUTES_PER_DAY;
            if (_is_window_active_at_minute(config, check_minute) == true) {
                status->seconds_until_window_start = (minute_offset * SECONDS_PER_MIN) - now_utc->seconds;
                break;
            }
        }
    }

    return true;
}

/* -------------------------------------------------------------------------- */
