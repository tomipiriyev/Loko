#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>

#define POWER_SCHEDULE_SECONDS_NEVER (UINT32_MAX)

typedef struct {
    bool enabled;
    uint8_t start_hour;
    uint8_t start_minute;
    uint16_t duration_min;
} power_schedule_config_t;

typedef struct {
    uint16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hours;
    uint8_t minutes;
    uint8_t seconds;
} power_schedule_datetime_t;

typedef struct {
    bool in_window; /* True while the configured sleep window is active. */
    uint32_t seconds_until_window_start;
    uint32_t seconds_until_window_end;
} power_schedule_status_t;

bool power_schedule_is_configured(const power_schedule_config_t *config);
bool power_schedule_evaluate_utc(const power_schedule_config_t *config,
                                 const power_schedule_datetime_t *now_utc,
                                 power_schedule_status_t *status);

#ifdef __cplusplus
}
#endif
