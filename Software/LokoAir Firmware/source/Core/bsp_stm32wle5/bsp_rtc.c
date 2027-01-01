#include "bsp_rtc.h"
#include "bsp.h"

#include "stm32wlxx_hal.h"
#include "stm32wlxx_ll_rtc.h"

/* -------------------------------------------------------------------------- */

// static
RTC_HandleTypeDef _rtc;

/* -------------------------------------------------------------------------- */
#define RTC_N_PREDIV_S 10
#define RTC_PREDIV_S   ((1 << RTC_N_PREDIV_S) - 1)
#define RTC_PREDIV_A   ((1 << (15 - RTC_N_PREDIV_S)) - 1)

#define PREDIV_S_10S (0xFFUL)
#define PREDIV_A_10S (0x7FUL)

void bsp_rtc_init(void) {
    _rtc.Instance = RTC;
    _rtc.Init.HourFormat = RTC_HOURFORMAT_24;
    _rtc.Init.AsynchPrediv = RTC_PREDIV_A;
    _rtc.Init.SynchPrediv = RTC_PREDIV_S;
    _rtc.Init.OutPut = RTC_OUTPUT_DISABLE;
    _rtc.Init.OutPutRemap = RTC_OUTPUT_REMAP_NONE;
    _rtc.Init.OutPutPolarity = RTC_OUTPUT_POLARITY_HIGH;
    _rtc.Init.OutPutType = RTC_OUTPUT_TYPE_OPENDRAIN;
    _rtc.Init.OutPutPullUp = RTC_OUTPUT_PULLUP_NONE;
    _rtc.Init.BinMode = RTC_BINARY_ONLY;

    HAL_StatusTypeDef ret = HAL_RTC_Init(&_rtc);

    if (ret != HAL_OK) {
        BSP_FATAL(ret, NULL);
    }

    /* The UTC offset maps the free-running binary counter to absolute time.
     * That counter restarts on every RTC init (every boot), so an offset kept
     * in the backup register from a previous power session no longer matches
     * the timebase — invalidate it until the next GNSS sync. */
    bsp_rtc_store_write_reg(BSP_RTC_STORE_REG_UTC_OFFSET, 0);

    ret = HAL_RTCEx_SetSSRU_IT(&_rtc);

    if (ret != HAL_OK) {
        BSP_FATAL(ret, NULL);
    }

    RTC_AlarmTypeDef sAlarm = { 0 };
    sAlarm.BinaryAutoClr = RTC_ALARMSUBSECONDBIN_AUTOCLR_NO;
    sAlarm.AlarmTime.SubSeconds = 0x0;
    sAlarm.AlarmMask = RTC_ALARMMASK_NONE;
    sAlarm.AlarmSubSecondMask = RTC_ALARMSUBSECONDBINMASK_NONE;
    sAlarm.Alarm = RTC_ALARM_A;
    if (HAL_RTC_SetAlarm_IT(&_rtc, &sAlarm, 0) != HAL_OK) {
        LOG_ERROR("RTC set alarm failed");
    }

    HAL_NVIC_SetPriority(RTC_Alarm_IRQn, 0, 0);
    HAL_NVIC_EnableIRQ(RTC_Alarm_IRQn);
}

/* -------------------------------------------------------------------------- */

static void _reinit_rtc_for_1s(void) {
    _rtc.Instance = RTC;
    _rtc.Init.HourFormat = RTC_HOURFORMAT_24;
    _rtc.Init.AsynchPrediv = PREDIV_A_10S;
    _rtc.Init.SynchPrediv = PREDIV_S_10S;
    _rtc.Init.OutPut = RTC_OUTPUT_DISABLE;
    _rtc.Init.OutPutRemap = RTC_OUTPUT_REMAP_NONE;
    _rtc.Init.OutPutPolarity = RTC_OUTPUT_POLARITY_HIGH;
    _rtc.Init.OutPutType = RTC_OUTPUT_TYPE_OPENDRAIN;
    _rtc.Init.OutPutPullUp = RTC_OUTPUT_PULLUP_NONE;
    _rtc.Init.BinMode = RTC_BINARY_NONE;

    HAL_RTC_DeInit(&_rtc);
    HAL_StatusTypeDef ret = HAL_RTC_Init(&_rtc);

    if (ret != HAL_OK) {
        BSP_FATAL(ret, NULL);
    }

    ret = HAL_RTCEx_SetSSRU_IT(&_rtc);

    if (ret != HAL_OK) {
        BSP_FATAL(ret, NULL);
    }
}

/* -------------------------------------------------------------------------- */

void HAL_RTC_MspInit(RTC_HandleTypeDef *rtc_handle) {
    if (rtc_handle->Instance == RTC) {
        if (LL_RCC_GetRTCClockSource() != LL_RCC_RTC_CLKSOURCE_LSE) {
            /* Update LSE configuration in Backup Domain control register */
            /* Requires to enable write access to Backup Domain if necessary */
            if (LL_PWR_IsEnabledBkUpAccess() != 1U) {
                LL_PWR_EnableBkUpAccess();

                while (LL_PWR_IsEnabledBkUpAccess() == 0U) {
                    // Wait for complete
                }
            }

            LL_RCC_ForceBackupDomainReset();
            LL_RCC_ReleaseBackupDomainReset();
            LL_RCC_LSE_SetDriveCapability(LL_RCC_LSEDRIVE_LOW);
            LL_RCC_LSE_Enable();

            while (LL_RCC_LSE_IsReady() != 1) {
                // Wait for complete
            }

            LL_RCC_SetRTCClockSource(LL_RCC_RTC_CLKSOURCE_LSE);
        }

        __HAL_RCC_RTC_ENABLE();
        __HAL_RCC_RTCAPB_CLK_ENABLE();
    }
}

/* -------------------------------------------------------------------------- */

void HAL_RTC_MspDeInit(RTC_HandleTypeDef *rtc_handle) {
    if (rtc_handle->Instance == RTC) {
        __HAL_RCC_RTC_DISABLE();
        __HAL_RCC_RTCAPB_CLK_DISABLE();

        HAL_NVIC_DisableIRQ(TAMP_STAMP_LSECSS_SSRU_IRQn);
        HAL_NVIC_DisableIRQ(RTC_Alarm_IRQn);
    }
}

/* -------------------------------------------------------------------------- */

void bsp_rtc_setup_wakeup_timer(uint32_t timeout_s) {
    _reinit_rtc_for_1s();
    /*  To configure the wake up timer to 4s the WakeUpCounter is set to 0x1FFF:
        RTC_WAKEUPCLOCK_RTCCLK_DIV = RTCCLK_Div16 = 16
        Wakeup Time Base = 16 /(~39.000KHz) = ~0,410 ms
        Wakeup Time = ~4s = 0,410ms  * WakeUpCounter
        ==> WakeUpCounter = ~4s/0,410ms = 9750 = 0x2616
    */
    HAL_RTCEx_DeactivateWakeUpTimer(&_rtc);
    __HAL_PWR_CLEAR_FLAG(PWR_FLAG_WU);

    HAL_StatusTypeDef ret = HAL_RTCEx_SetWakeUpTimer_IT(&_rtc, timeout_s, RTC_WAKEUPCLOCK_CK_SPRE_16BITS, 0);

    if (ret != HAL_OK) {
        BSP_FATAL(ret, NULL);
    }
}

/* -------------------------------------------------------------------------- */

bool bsp_rtc_is_wakeup_activated(void) {
    return (_rtc.Instance->CR & RTC_CR_WUTE);
}

/* -------------------------------------------------------------------------- */

void bsp_rtc_wakeup_deactivate(void) {
    HAL_RTCEx_DeactivateWakeUpTimer(&_rtc);
    __HAL_PWR_CLEAR_FLAG(PWR_FLAG_WU);
}

/* -------------------------------------------------------------------------- */

void bsp_rtc_store_write_reg(bsp_rtc_store_reg_t reg, uint32_t value) {
    HAL_RTCEx_BKUPWrite(&_rtc, reg, value);
}

/* -------------------------------------------------------------------------- */

uint32_t bsp_rtc_store_read_reg(bsp_rtc_store_reg_t reg) {
    return HAL_RTCEx_BKUPRead(&_rtc, reg);
}

/* -------------------------------------------------------------------------- */

uint32_t bsp_rtc_store_get_reg_count(void) {
    return RTC_BACKUP_NB;
}

/* -------------------------------------------------------------------------- */

/* Seconds since the free-running RTC timebase epoch (shared with the LoRaWAN
 * timer server). Absolute tick = (MSBticks << 32) + 32-bit binary counter,
 * where the binary counter is the RTC sub-second down-counter read as up-count.
 */
static uint32_t _rtc_timebase_seconds(void) {
    uint64_t msb_ticks = (uint64_t)bsp_rtc_store_read_reg(BSP_RTC_TIMER_IF_MSBTICKS);
    uint32_t lsb_ticks = UINT32_MAX - LL_RTC_TIME_GetSubSecond(RTC);
    uint64_t ticks = (msb_ticks << 32) + lsb_ticks;

    return (uint32_t)(ticks >> RTC_N_PREDIV_S);
}

/* -------------------------------------------------------------------------- */

/* Days since Unix epoch (1970-01-01) for a proleptic Gregorian date.
 * Howard Hinnant's algorithm, valid for years >= 0.
 */
static int32_t _days_from_civil(uint16_t year, uint8_t month, uint8_t day) {
    int32_t y = (int32_t)year;
    if (month <= 2) {
        y -= 1; /* March-based year: Jan/Feb belong to the previous year */
    }
    int32_t era = ((y >= 0 ? y : y - 399) / 400);
    uint32_t yoe = (uint32_t)(y - (era * 400));
    uint32_t month_share = (month > 2) ? (month - 3U) : (month + 9U);
    uint32_t doy = (((153U * month_share) + 2U) / 5U) + day - 1U;
    uint32_t doe = (yoe * 365U) + (yoe / 4U) - (yoe / 100U) + doy;

    return (era * 146097) + (int32_t)doe - 719468;
}

/* -------------------------------------------------------------------------- */

/* Inverse of _days_from_civil(): days since Unix epoch -> calendar date. */
static void _civil_from_days(int32_t days, uint16_t *year, uint8_t *month, uint8_t *day) {
    int32_t z = days + 719468;
    int32_t era = ((z >= 0 ? z : z - 146096) / 146097);
    uint32_t doe = (uint32_t)(z - (era * 146097));
    uint32_t yoe = ((doe - (doe / 1460)) + (doe / 36524) - (doe / 146096)) / 365U;
    int32_t y = (int32_t)yoe + (era * 400);
    uint32_t doy = doe - (((365U * yoe) + (yoe / 4U)) - (yoe / 100U));
    uint32_t mp = ((5U * doy) + 2U) / 153U;
    uint32_t d = (doy - (((153U * mp) + 2U) / 5U)) + 1U;
    uint32_t m = (mp < 10U) ? (mp + 3U) : (mp - 9U);

    if (m <= 2U) {
        y += 1; /* undo the March-based shift for Jan/Feb */
    }
    *year = (uint16_t)y;
    *month = (uint8_t)m;
    *day = (uint8_t)d;
}

/* -------------------------------------------------------------------------- */

static uint32_t _datetime_to_unix(const bsp_rtc_datetime_t *dt) {
    int32_t days = _days_from_civil(dt->year, dt->month, dt->day);

    return (uint32_t)days * 86400U + dt->hours * 3600U + dt->minutes * 60U + dt->seconds;
}

/* -------------------------------------------------------------------------- */

static void _unix_to_datetime(uint32_t unix_time, bsp_rtc_datetime_t *dt) {
    int32_t days = (int32_t)(unix_time / 86400U);
    uint32_t rem = unix_time % 86400U;

    _civil_from_days(days, &dt->year, &dt->month, &dt->day);
    dt->hours = (uint8_t)(rem / 3600U);
    dt->minutes = (uint8_t)((rem % 3600U) / 60U);
    dt->seconds = (uint8_t)(rem % 60U);
}

/* -------------------------------------------------------------------------- */

void bsp_rtc_set_utc(const bsp_rtc_datetime_t *datetime) {
    if (datetime == NULL) {
        return;
    }

    /* offset maps the free-running timebase to absolute UTC:
     * utc_now = _rtc_timebase_seconds() + offset */
    uint32_t offset = _datetime_to_unix(datetime) - _rtc_timebase_seconds();

    bsp_rtc_store_write_reg(BSP_RTC_STORE_REG_UTC_OFFSET, offset);
}

/* -------------------------------------------------------------------------- */

bool bsp_rtc_is_utc_valid(void) {
    /* The offset register is zeroed in bsp_rtc_init() on every boot (the
     * timebase it maps restarts there), so non-zero means "synced from GNSS
     * during the current power session". A real offset is never 0. */
    return bsp_rtc_store_read_reg(BSP_RTC_STORE_REG_UTC_OFFSET) != 0;
}

/* -------------------------------------------------------------------------- */

bool bsp_rtc_get_unix_time(uint32_t *p_unix_time) {
    if ((p_unix_time == NULL) || (bsp_rtc_is_utc_valid() == false)) {
        return false;
    }

    uint32_t offset = bsp_rtc_store_read_reg(BSP_RTC_STORE_REG_UTC_OFFSET);
    *p_unix_time = _rtc_timebase_seconds() + offset;

    return true;
}

/* -------------------------------------------------------------------------- */

bool bsp_rtc_get_utc(bsp_rtc_datetime_t *datetime) {
    uint32_t utc_now = 0;
    if ((datetime == NULL) || (bsp_rtc_get_unix_time(&utc_now) == false)) {
        return false;
    }

    _unix_to_datetime(utc_now, datetime);

    return true;
}

/* -------------------------------------------------------------------------- */
