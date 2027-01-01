#include "CppUTest/TestHarness.h"

#include <power_schedule.h>

static power_schedule_config_t _config(uint8_t hour, uint8_t minute, uint16_t duration) {
    power_schedule_config_t config = { true, hour, minute, duration };
    return config;
}

static power_schedule_datetime_t _dt(uint16_t year,
                                     uint8_t month,
                                     uint8_t day,
                                     uint8_t hours,
                                     uint8_t minutes,
                                     uint8_t seconds) {
    power_schedule_datetime_t dt = { year, month, day, hours, minutes, seconds };
    return dt;
}

TEST_GROUP(power_schedule_test) {
};

TEST(power_schedule_test, disabled_or_empty_config_is_not_configured) {
    power_schedule_config_t config = _config(8, 30, 120);
    CHECK_TRUE(power_schedule_is_configured(&config));

    config.enabled = false;
    CHECK_FALSE(power_schedule_is_configured(&config));

    config.enabled = true;
    config.duration_min = 0;
    CHECK_FALSE(power_schedule_is_configured(&config));
}

TEST(power_schedule_test, detects_sleep_window_and_next_edges_on_same_day) {
    power_schedule_config_t config = _config(8, 30, 120);
    power_schedule_status_t status = { false, 0, 0 };

    power_schedule_datetime_t before = _dt(2026, 7, 6, 8, 29, 30);
    CHECK_TRUE(power_schedule_evaluate_utc(&config, &before, &status));
    CHECK_FALSE(status.in_window);
    CHECK_EQUAL(30, status.seconds_until_window_start);

    power_schedule_datetime_t start = _dt(2026, 7, 6, 8, 30, 0);
    CHECK_TRUE(power_schedule_evaluate_utc(&config, &start, &status));
    CHECK_TRUE(status.in_window);
    CHECK_EQUAL(120 * 60, status.seconds_until_window_end);

    power_schedule_datetime_t last_second = _dt(2026, 7, 6, 10, 29, 59);
    CHECK_TRUE(power_schedule_evaluate_utc(&config, &last_second, &status));
    CHECK_TRUE(status.in_window);
    CHECK_EQUAL(1, status.seconds_until_window_end);

    power_schedule_datetime_t after = _dt(2026, 7, 6, 10, 30, 0);
    CHECK_TRUE(power_schedule_evaluate_utc(&config, &after, &status));
    CHECK_FALSE(status.in_window);
    CHECK_EQUAL(22 * 60 * 60, status.seconds_until_window_start);
}

TEST(power_schedule_test, supports_cross_midnight_sleep_windows) {
    power_schedule_config_t config = _config(23, 0, 120);
    power_schedule_status_t status = { false, 0, 0 };

    power_schedule_datetime_t next_day = _dt(2026, 7, 11, 0, 30, 0);
    CHECK_TRUE(power_schedule_evaluate_utc(&config, &next_day, &status));
    CHECK_TRUE(status.in_window);
    CHECK_EQUAL(30 * 60, status.seconds_until_window_end);
}

TEST(power_schedule_test, repeats_sleep_window_every_day) {
    power_schedule_config_t config = _config(23, 30, 90);
    power_schedule_status_t status = { false, 0, 0 };

    power_schedule_datetime_t next_day = _dt(2026, 7, 13, 0, 15, 0);
    CHECK_TRUE(power_schedule_evaluate_utc(&config, &next_day, &status));
    CHECK_TRUE(status.in_window);
    CHECK_EQUAL(45 * 60, status.seconds_until_window_end);
}

TEST(power_schedule_test, finds_next_daily_sleep_window) {
    power_schedule_config_t config = _config(6, 0, 30);
    power_schedule_status_t status = { false, 0, 0 };

    power_schedule_datetime_t next_day = _dt(2026, 7, 11, 12, 0, 0);
    CHECK_TRUE(power_schedule_evaluate_utc(&config, &next_day, &status));
    CHECK_FALSE(status.in_window);
    CHECK_EQUAL(18 * 60 * 60, status.seconds_until_window_start);
}
