#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include "stdbool.h"
#include "stdint.h"

void bsp_rtc_init(void);
void bsp_rtc_setup_wakeup_timer(uint32_t timeout_s);
bool bsp_rtc_is_wakeup_activated(void);
void bsp_rtc_wakeup_deactivate(void);

/* UTC calendar (broken-down time). Fields are absolute, e.g. year = 2025 */
typedef struct {
    uint16_t year;   /*<! Full year, e.g. 2025 */
    uint8_t month;   /*<! Month, 1..12 */
    uint8_t day;     /*<! Day of month, 1..31 */
    uint8_t hours;   /*<! Hours, 0..23 */
    uint8_t minutes; /*<! Minutes, 0..59 */
    uint8_t seconds; /*<! Seconds, 0..59 */
} bsp_rtc_datetime_t;

/**
 * @brief Sync the RTC UTC calendar to an absolute UTC time (e.g. from GNSS).
 * @note Stores an offset relative to the free-running RTC timebase in a backup
 *       register, so bsp_rtc_get_utc() advances on its own afterwards.
 */
void bsp_rtc_set_utc(const bsp_rtc_datetime_t *datetime);

/**
 * @brief Read the current UTC calendar time.
 * @param[out] datetime Filled with current UTC time when synced.
 * @retval true  RTC has been synced and datetime is valid.
 * @retval false RTC was never synced (datetime left untouched).
 */
bool bsp_rtc_get_utc(bsp_rtc_datetime_t *datetime);

/**
 * @brief Read the current UTC time as seconds since 1970-01-01.
 * @retval true  RTC has been synced and *p_unix_time is valid.
 * @retval false RTC was never synced (*p_unix_time left untouched).
 */
bool bsp_rtc_get_unix_time(uint32_t *p_unix_time);

/**
 * @brief Whether the UTC calendar has been synced during the current power
 *        session. The sync is dropped on every boot because the RTC timebase
 *        restarts, so a fresh GNSS sync is required after each wake-up.
 */
bool bsp_rtc_is_utc_valid(void);

typedef enum {
    /* \/ do not change zero reg purposes to keep compatibility with old bootloader version \/ */
    BSP_RTC_STORE_REG_BSP_BOOTLOADER_MAILBOX = 0,
    BSP_RTC_TIMER_IF_SECONDS = 1,
    BSP_RTC_TIMER_IF_SUBSECONDS = 2,
    BSP_RTC_TIMER_IF_MSBTICKS = 3,
    BSP_RTC_STORE_REG_USER1 = 4,
    BSP_RTC_STORE_REG_USER2 = 5,
    BSP_RTC_STORE_REG_BSP_START_REASON_HINT = 6,
    BSP_RTC_STORE_REG_USER_POWER_STATE = 7,
    BSP_RTC_STORE_REG_UTC_OFFSET = 8,
    BSP_RTC_STORE_REG_USER3 = 9,
    BSP_RTC_STORE_REG_USER4 = 10,
} bsp_rtc_store_reg_t;

void bsp_rtc_store_write_reg(bsp_rtc_store_reg_t reg, uint32_t value);
uint32_t bsp_rtc_store_read_reg(bsp_rtc_store_reg_t reg);
uint32_t bsp_rtc_store_get_reg_count(void);

#ifdef __cplusplus
}
#endif
