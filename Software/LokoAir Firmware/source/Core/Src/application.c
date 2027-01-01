/* Includes ------------------------------------------------------------------*/
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "subghz_phy_app.h"
#include <air_utils.h>
#include <bsp.h>
#include <button_hold/button_hold.h>
#include <cayenne_lpp_c.h>
#include <cmd_line/cmd_line.h>
#include <encrypt_p2p_payload/encrypt_p2p_payload.h>
#include <gnss_trace/gnss_trace.h>
#include <log_io.h>
#include <lorawan_app/lora_app.h>
#include <lwgps.h>
#include <meshtastic/meshtastic.h>
#include <power_schedule/power_schedule.h>
#include <queue/queue.h>
#if CONFIG_FEATURE_RF_TEST == 1
#    include <rf_test/rf_test.h>
#endif  // CONFIG_FEATURE_RF_TEST
#include <settings/settings.h>
#include <settings_io.h>
#include <utils.h>
#include <version.h>

#include "stm32_timer.h"

/* Private typedef -----------------------------------------------------------*/

typedef struct PACKED {
    uint32_t seconds : 6; /*!< Seconds in UTC (0-59) */
    uint32_t minutes : 6; /*!< Minutes in UTC (0-59) */
    uint32_t hours   : 5; /*!< Hours in UTC (0-23) */
    uint32_t date    : 5; /*!< Fix date (1-31) */
    uint32_t month   : 4; /*!< Fix month (1-12) */
    uint32_t year    : 6; /*!< Fix year (0-63, representing 2000-2063) */
} __packed packed_time_date_t;

typedef struct send_gnss_data_s {
    double lat;
    double lon;
    int16_t alt;
    uint8_t speed_mps;
#if CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
    struct tm time;
#endif  // CONFIG_FEATURE_TIMESTAMP_IN_PACKET
} send_gnss_data_t;

typedef enum {
    SYSTEM_STATE_INIT,
    SYSTEM_STATE_TICKLE_CHARGE_MODE,
    SYSTEM_STATE_WAIT_FOR_GPS_FIX,
    SYSTEM_STATE_SEND_DATA,
    SYSTEM_STATE_ONLINE_TRACKING,
    SYSTEM_STATE_SHUTDOWN,
    SYSTEM_STATE_SHUTDOWN_CHARGING,
} system_state_t;

typedef enum {
    SHUTDOWN_TYPE_AUTO_WAKEUP,
    SHUTDOWN_TYPE_BUTTON_USB_WAKEUP
} shutdown_type_t;

typedef struct PACKED {
    uint32_t id1;
    uint32_t id2;
    uint8_t vbat    : 4; /* (n + 27) * 0.1 */
    uint8_t version : 4;
    uint8_t lat_32bit[4];
    uint8_t lon_32bit[4];
#if CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
    packed_time_date_t time_date;
#endif  // CONFIG_FEATURE_TIMESTAMP_IN_PACKET
} __packed packet_data_short_t;

typedef struct PACKED {
    uint32_t id1;
    uint32_t id2;
    uint8_t vbat    : 4; /* (n + 27) * 0.1 */
    uint8_t version : 4;
    uint8_t lat_32bit[4];
    uint8_t lon_32bit[4];
    uint8_t speed_mps;
    int16_t alt;
#if CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
    packed_time_date_t time_date;
#endif  // CONFIG_FEATURE_TIMESTAMP_IN_PACKET
} __packed packet_data_extended_t;

typedef struct PACKED {
    uint32_t id1;
    uint32_t id2;
    uint8_t reserved : 4;
    uint8_t version  : 4;
    enc_p2p_payload_t payload;
} __packed packet_data_encrypted_t;

#if CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
_Static_assert(sizeof(packet_data_short_t) == (17U + 4U), "Unexpected short packet layout");
_Static_assert(sizeof(packet_data_extended_t) == (20U + 4U), "Unexpected extended packet layout");
#else
_Static_assert(sizeof(packet_data_short_t) == 17U, "Unexpected short packet layout");
_Static_assert(sizeof(packet_data_extended_t) == 20U, "Unexpected extended packet layout");
#endif  // CONFIG_FEATURE_TIMESTAMP_IN_PACKET

_Static_assert(sizeof(packet_data_encrypted_t) == 25U, "Unexpected encrypted packet layout");

/* -------------------------------------------------------------------------- */

/* Private define ------------------------------------------------------------*/

#define BATTERY_CHECK_PERIOD_MS       (10 * 1000UL)             /*<! Battery voltage checking period */
#define BATTERY_MIN_LEVEL_FOR_GNSS_MV (3400)                    /*<! GNSS Enable battery level */
#define BATTERY_MIN_LEVEL_POWER_ON_MV (3100)                    /*<! Minimal power on battery level */
#define REG_GTRACE_WAKEUP_COUNTER     (BSP_RTC_STORE_REG_USER1) /*<! */
#define REG_SEND_WAKEUP_COUNTER       (BSP_RTC_STORE_REG_USER2) /*<! */
#define REG_USER_POWER_STATE          (BSP_RTC_STORE_REG_USER_POWER_STATE)
#define REG_MESHTASTIC_POSITION_UTC   (BSP_RTC_STORE_REG_USER3) /*<! UTC of the last Meshtastic position, 0 - unknown */
#define REG_MESHTASTIC_NODEINFO_UTC   (BSP_RTC_STORE_REG_USER4) /*<! UTC of the last NodeInfo, 0 - never, 1 - unknown */
#define USER_POWER_STATE_ON           (0x504F574FUL)
#define DEBUG_PRINT_NMEA_DATA         (0)      /*<! Set 1 to see data from GNSS module */
#define BUTTON_HOLD_TIMEOUT_MS        (3000UL) /*<! Button hold timeout, milliseconds*/
#define BUTTON_RELEASE_DEBOUNCE_MS    (100UL)  /*<! Shorter releases during a hold are ignored, milliseconds */
#define FIX_DELAY_BEFORE_USE_DATA_MS  (5000UL) /*<! Delay after GNSS fix before use data, milliseconds */
#define GNSS_TARGET_FIX_MODE          (3U)     /*<! Minimum fix_mode value for a valid 3D fix */
#define COORD_ZERO_EPS                (0.0001f)
#define RTC_WAKEUP_TIMER_MAX_S        (UINT16_MAX)
#define SCHEDULE_TIME_RETRY_PERIOD_S  (3600UL) /*<! Retry interval for UTC sync when schedule is on but time unknown */
#define SCHEDULE_CHARGING_CHECK_PERIOD_MS (10 * 1000UL) /*<! Schedule polling period while USB prevents shutdown */
#define NO_FIX_TIMEOUT_MS                                                                                           \
    (5 * 60 * 1000UL) /*<! When GPS can't catch satellites during NO_FIX_TIMEOUT_MS time(milliseconds), go to sleep \
for SLEEP_NO_FIX_PERIOD_S */
#define QUEUE_DEBUG_RX_SIZE (1024) /*<! */
#define QUEUE_RX_GNSS_SIZE  (4096) /*<! */
#define DELAY_AFTER_SEND_MS (0UL)  /*<! Delay after data sending before going to sleep, used for debug */

/* Private macro -------------------------------------------------------------*/

/* Private variables ---------------------------------------------------------*/

static gtrace_t _gtrace; /* GNSS Trace context */
static lwgps_t _gnss;    /* GNSS parser handle, contain all information about navigation */
/* _gnss at the moment the position to send was taken from it: the trace saves exactly this position */
static lwgps_t _gnss_captured;
static cayenne_lpp_t _cayenne_lpp;
static QUEUE(_gnss_rx_queue, QUEUE_RX_GNSS_SIZE, uint8_t);
static QUEUE(_debug_rx_queue, QUEUE_DEBUG_RX_SIZE, uint8_t);
static system_state_t _system_state = SYSTEM_STATE_INIT;
static bool _is_enable_by_button = false;
static bool _is_power_off_request = false;
static bool _is_gnss_required_after_power_on = false;
static bool _is_send_required_after_power_on = false;
/* The LoRaWAN MAC is stopped after each completed send. Keep lifecycle state
 * explicit so online tracking can initialize it again before the next frame. */
static bool _is_lorawan_initialized = false;
static volatile uint32_t _gnss_uart_rx_errors_count = 0U;
static volatile uint32_t _debug_uart_rx_errors_count = 0U;

#if LOG_ENABLED == 1U
static const char *const DEBUG_START_INFO_STR[BSP_START_REASON_COUNT] = {
    [BSP_START_REASON_POWER_ON] = "BSP_START_REASON_POWER_ON",
    [BSP_START_REASON_RESET] = "BSP_START_REASON_RESET",
    [BSP_START_REASON_BUTTON] = "BSP_START_REASON_BUTTON",
    [BSP_START_REASON_CHARGER] = "BSP_START_REASON_CHARGER",
    [BSP_START_REASON_TIMER_ALARM] = "BSP_START_REASON_TIMER_ALARM",
    [BSP_START_REASON_RADIO] = "BSP_START_REASON_RADIO",
};
#endif  // LOG_ENABLED == 1U
/* Private function prototypes -----------------------------------------------*/

gtrace_t *app_get_gtrace_context(void);
static bool _gnss_trace_wakeup_counter_is_need_save(void);
static bool _is_battery_voltage_critical_low(void);
static bool _is_battery_voltage_low(void);
static void _background_loop(void);
static void _detect_wakeup_reason(void);
static bool _is_user_power_enabled(void);
static void _gnss_trace_save(lwgps_t const *p_gnss);
static void _gnss_trace_wakeup_counter_inc(void);
static bool _tx_wakeup_counter_is_need_send(void);
static void _tx_wakeup_counter_inc(void);
static void _gtrace_init(void);
static void _gtrace_load(send_gnss_data_t *p_data);
static void _led_blink_1x(void);
static void _led_blink_3x(void);
static bool _charge_indication_update(void);
static void _lora_init(void);
static void _prepare_to_sleep(bool is_radio_on);
static void _send_gnss_data(send_gnss_data_t const *p_gnss_data);
static void _lorawan_deinit_if_initialized(void);
static bool _shutdown_button_holding_indication(void);
static bool _power_on_button_holding_indication(void);
static void _shutdown(shutdown_type_t shutdown_type);
static void _status_print(bool is_blink_enable);
static void _switch_mode(system_state_t mode);
static void _tickle_charge_process(void);
static void _uart_data_process(void);
static void _send_gnss_data_by_p2p_non_text_data(send_gnss_data_t const *p_gnss_data);
static void _send_gnss_data_by_meshtastic(send_gnss_data_t const *p_gnss_data);
static bool _is_p2p_request_mode(void);
#if CONFIG_FEATURE_RF_TEST == 1
static void _rf_test_loop(void) __attribute__((noreturn));
#endif  // CONFIG_FEATURE_RF_TEST
static void _set_user_power_enabled(bool is_enabled);
static void _copy_gnss_coordinates(send_gnss_data_t *p_data, lwgps_t const *p_gnss);
static bool _is_gnss_valid(lwgps_t const *p_gnss);
static bool _are_coordinates_in_range(lwgps_float_t lat, lwgps_float_t lon);
static bool _are_coordinates_nonzero(lwgps_float_t lat, lwgps_float_t lon);
static uint8_t _get_speed_u8(lwgps_float_t speed_knots);
static uint8_t _get_hdop_u8(lwgps_float_t hdop);
static power_schedule_config_t _schedule_get_config(void);
static bool _schedule_is_configured(void);
static bool _schedule_get_status(power_schedule_status_t *p_status);
static bool _schedule_should_wait_for_confirmed_time(bool is_schedule_time_confirmed);
static bool _sleep_schedule_should_defer_run(bool is_schedule_time_confirmed);
static uint32_t _schedule_clip_sleep_s(uint32_t sleep_time_s);
static bool _periodic_wakeup_is_enabled(void);
static void _wakeup_counters_inc_once(bool *p_is_incremented);

/* Private user code ---------------------------------------------------------*/

/* Called from Interrupt handler, byte receiving */
void bsp_uart_gnss_byte_received(uint8_t byte) {
    if (queue_enqueue(QHEAD(_gnss_rx_queue), &byte, enqueue8) == false) {
        _gnss_uart_rx_errors_count++;
    }
}

/* -------------------------------------------------------------------------- */

/* Called from Interrupt handler, byte receiving */
void bsp_uart_debug_byte_received(uint8_t byte) {
    if (queue_enqueue(QHEAD(_debug_rx_queue), &byte, enqueue8) == false) {
        _debug_uart_rx_errors_count++;
    }
}

/* -------------------------------------------------------------------------- */

static void _uart_data_process(void) {
    uint8_t queue_item = 0;

    /* Parse debug stream */
    while (queue_dequeue(QHEAD(_debug_rx_queue), &queue_item, dequeue8)) {
        cmd_line_receive(queue_item);
    }

    /* Parse NMEA stream */
    while (queue_dequeue(QHEAD(_gnss_rx_queue), &queue_item, dequeue8)) {
#if (DEBUG_PRINT_NMEA_DATA == 1U)
        bsp_uart_debug_write(&queue_item, sizeof(queue_item));
#endif
        lwgps_process(&_gnss, &queue_item, sizeof(queue_item));
    }
}

/* -------------------------------------------------------------------------- */

static void _background_loop(void) {

    _status_print(_is_enable_by_button ? true : bsp_gpio_is_usb_charger_connect());
    _uart_data_process();

    if (settings_get_is_lorawan_mode()) {
        lorawan_process();
    }

    /* Button handling */
    static bool _is_button_pressed_last_state = false;
    if (bsp_gpio_is_button_pressed() != _is_button_pressed_last_state) {
        _is_button_pressed_last_state = bsp_gpio_is_button_pressed();
        LOG_INFO("Button state changed - %d", _is_button_pressed_last_state);

        if (_is_button_pressed_last_state) {
            bool is_held = (_is_power_off_request == true) ? _power_on_button_holding_indication() :
                                                             _shutdown_button_holding_indication();

            if (is_held == true) {
                if ((_system_state == SYSTEM_STATE_SHUTDOWN_CHARGING) && (_is_power_off_request == true)) {
                    _set_user_power_enabled(true);
                    _is_power_off_request = false;
                    _is_enable_by_button = true;
                    _is_gnss_required_after_power_on = true;
                    _is_send_required_after_power_on = true;
                    _switch_mode(SYSTEM_STATE_INIT);
                    return;
                }

                _is_power_off_request = !_is_power_off_request;
                _is_enable_by_button = (_is_power_off_request == false);
                _set_user_power_enabled(_is_enable_by_button);
                if (_is_enable_by_button == true) {
                    _is_gnss_required_after_power_on = true;
                }
                _is_send_required_after_power_on = _is_enable_by_button;
                _switch_mode(_is_power_off_request == true ? SYSTEM_STATE_SHUTDOWN : SYSTEM_STATE_INIT);
            }
        }
    }
}

/* -------------------------------------------------------------------------- */

static void _switch_mode(system_state_t mode) {
#if LOG_ENABLED == 1
    static char const *const MODE_LIST[] = {
        [SYSTEM_STATE_INIT] = "SYSTEM_STATE_INIT",
        [SYSTEM_STATE_TICKLE_CHARGE_MODE] = "SYSTEM_STATE_TICKLE_CHARGE_MODE",
        [SYSTEM_STATE_WAIT_FOR_GPS_FIX] = "SYSTEM_STATE_WAIT_FOR_GPS_FIX",
        [SYSTEM_STATE_SEND_DATA] = "SYSTEM_STATE_SEND_DATA",
        [SYSTEM_STATE_ONLINE_TRACKING] = "SYSTEM_STATE_ONLINE_TRACKING",
        [SYSTEM_STATE_SHUTDOWN] = "SYSTEM_STATE_SHUTDOWN",
        [SYSTEM_STATE_SHUTDOWN_CHARGING] = "SYSTEM_STATE_SHUTDOWN_CHARGING",
    };
    LOG_DEBUG(LOG_COLOR(LOG_COLOR_CYAN) "Mode [%s] >>> [%s]", MODE_LIST[_system_state], MODE_LIST[mode]);
#endif
    _system_state = mode;
}

/* -------------------------------------------------------------------------- */

static bool _wait_for_gnss_response(char const *p_str, uint32_t timeout_ms) {
    uint32_t start_ts = bsp_get_ticks();
    size_t str_len = strlen(p_str);
    uint8_t queue_item = 0;
    size_t str_idx = 0;

    while ((bsp_get_ticks() - start_ts) < timeout_ms) {
        if (queue_dequeue(QHEAD(_gnss_rx_queue), &queue_item, dequeue8) == false) {
            bsp_lp_sleep();
            continue;
        }
#if (DEBUG_PRINT_NMEA_DATA == 1U)
        bsp_uart_debug_write(&queue_item, sizeof(queue_item));
#endif
        lwgps_process(&_gnss, &queue_item, sizeof(queue_item));
        if (queue_item == p_str[str_idx]) {
            str_idx++;
            if (str_idx == str_len) {
                return true;
            }
        } else {
            str_idx = 0;
        }
    }

    return false;
}

/* -------------------------------------------------------------------------- */

static void _gnss_init(void) {
    LOG_INFO("GNSS power on...");
    static const uint32_t GNSS_POWER_ON_DELAY_MS = 5;

    /* Forget the last fix, or it counts as a new one until the module sends data again */
    lwgps_init(&_gnss);

    bsp_gpio_gnss_on();
    bsp_delay_ms(GNSS_POWER_ON_DELAY_MS);
    bsp_gpio_gnss_wakeup_leave();
    bsp_delay_ms(GNSS_POWER_ON_DELAY_MS);

    bsp_uart_gnss_init();

    /* Example:
       $PMTK886,0*28<CR><LF> :Enter normal mode.
       $PMTK886,1*29<CR><LF> :Enter fitness mode.
       $PMTK886,2*2A<CR><LF> :Enter aviation mode.
       $PMTK886,3*2B<CR><LF> :Enter balloon mode.
       $PMTK886,4*2C<CR><LF> :Enter stationary mode.
   */
    static char const *const MODES[SETTINGS_GNSS_MODE_COUNT] = {
        [SETTINGS_GNSS_MODE_NORMAL] = "$PMTK886,0*28\r\n",     [SETTINGS_GNSS_MODE_FITNESS] = "$PMTK886,1*29\r\n",
        [SETTINGS_GNSS_MODE_AVIATION] = "$PMTK886,2*2A\r\n",   [SETTINGS_GNSS_MODE_BALLOON] = "$PMTK886,3*2B\r\n",
        [SETTINGS_GNSS_MODE_STATIONARY] = "$PMTK886,4*2C\r\n",
    };

    /* Static navigation repeats the last position and altitude at low horizontal speed, even during a vertical climb */
    static char const STATIC_NAV_OFF[] = "$PMTK386,0*23\r\n";

    /* The module ignores commands while it starts (over 350 ms): repeat for up to ~2.6 s until it confirms both */
    static const size_t BLIND_SEND_ATTEMPT = 20;
    settings_gnss_mode_t mode = settings_get_gnss_mode();
    if (mode >= SETTINGS_GNSS_MODE_COUNT) {
        return;
    }

    LOG_INFO("GNSS mode set to %d", mode);
    char const *const p_MODE = MODES[mode];
    size_t str_len = strlen(p_MODE);
    const uint32_t SEND_TIMEOUT_MS = 100;
    for (size_t i = 0; i < BLIND_SEND_ATTEMPT; ++i) {
        bsp_uart_gnss_write((const uint8_t *)STATIC_NAV_OFF, sizeof(STATIC_NAV_OFF) - 1U);
        bsp_uart_gnss_write((const uint8_t *)p_MODE, str_len);
        if ((_wait_for_gnss_response("PMTK001,386,3", SEND_TIMEOUT_MS) == true) &&
            (_wait_for_gnss_response("PMTK001,886,", SEND_TIMEOUT_MS) == true)) {
            return;
        }
    }
    LOG_ERROR("GNSS setup timeout");
}

/* -------------------------------------------------------------------------- */

gtrace_t *app_get_gtrace_context(void) {
    return &_gtrace;
}

/* -------------------------------------------------------------------------- */

static void _led_blink_3x(void) {
    static const size_t BLINK_COUNT = 3;
    static const uint32_t BLINK_DELAY_MS = 300;

    for (size_t i = 0; i < BLINK_COUNT; i++) {
        bsp_delay_ms(BLINK_DELAY_MS);
        bsp_battery_measure();
        bsp_gpio_led_on();
        bsp_delay_ms(BLINK_DELAY_MS);
        bsp_gpio_led_off();
    }
}

/* -------------------------------------------------------------------------- */

static void _led_blink_1x(void) {
    static const uint32_t BLINK_DELAY_MS = 100;
    bsp_gpio_led_on();
    bsp_delay_ms(BLINK_DELAY_MS);
    bsp_gpio_led_off();
}

/* -------------------------------------------------------------------------- */

/* Drives the "charging complete" LED from the current charger state and reports whether the
 * indication is active.  The state is fully recomputed on every call, never latched: the
 * CHARGER_STAT line has an external pull-up and reads high once the charger is unplugged,
 * so an indication kept from the previous poll would leave the LED lit with no charger. */
static bool _charge_indication_update(void) {
    bool is_charge_complete = (bsp_gpio_is_usb_charger_connect() == true) && (bsp_gpio_is_charger_high() == true);
    if (is_charge_complete == true) {
        bsp_gpio_led_on();
    } else {
        bsp_gpio_led_off();
    }

    return is_charge_complete;
}

/* -------------------------------------------------------------------------- */

static void _prepare_to_sleep(bool is_radio_on) {
    bsp_gpio_led_off();

    bsp_gpio_gnss_wakeup_enter();
    bsp_gpio_gnss_off();

    if (is_radio_on == false) {
        subghz_radio_deinit();
    }
}

/* -------------------------------------------------------------------------- */

static power_schedule_config_t _schedule_get_config(void) {
    uint8_t start_hour = 0;
    uint8_t start_minute = 0;
    settings_get_sleep_schedule_start(&start_hour, &start_minute);

    power_schedule_config_t config = {
        .enabled = settings_get_sleep_schedule_duration_min() > 0U ? true : false,
        .start_hour = start_hour,
        .start_minute = start_minute,
        .duration_min = settings_get_sleep_schedule_duration_min(),
    };

    return config;
}

/* -------------------------------------------------------------------------- */

static bool _schedule_is_configured(void) {
    power_schedule_config_t config = _schedule_get_config();
    return power_schedule_is_configured(&config);
}

/* -------------------------------------------------------------------------- */

static bool _schedule_get_status(power_schedule_status_t *p_status) {
    if (p_status == NULL) {
        return false;
    }

    power_schedule_config_t config = _schedule_get_config();
    if (power_schedule_is_configured(&config) == false) {
        return false;
    }

    bsp_rtc_datetime_t utc = { 0 };
    if (bsp_rtc_get_utc(&utc) == false) {
        return false;
    }

    power_schedule_datetime_t now = {
        .year = utc.year,
        .month = utc.month,
        .day = utc.day,
        .hours = utc.hours,
        .minutes = utc.minutes,
        .seconds = utc.seconds,
    };

    return power_schedule_evaluate_utc(&config, &now, p_status);
}

/* -------------------------------------------------------------------------- */

static bool _schedule_should_wait_for_confirmed_time(bool is_schedule_time_confirmed) {
    if (_is_send_required_after_power_on == true) {
        /* User explicitly powered the device on — send once even if UTC is unknown */
        return false;
    }

    return (is_schedule_time_confirmed == false) && (_schedule_is_configured() == true);
}

/* -------------------------------------------------------------------------- */

static bool _sleep_schedule_should_defer_run(bool is_schedule_time_confirmed) {
    if (_is_send_required_after_power_on == true) {
        /* User explicitly powered the device on — send once before applying the sleep window */
        return false;
    }

    if (is_schedule_time_confirmed == false) {
        return false;
    }

    power_schedule_status_t status = { 0 };
    if (_schedule_is_configured() == false) {
        return false;
    }

    if (_schedule_get_status(&status) == false) {
        /* A configured schedule must fail closed if its confirmed UTC cannot
         * be evaluated. _shutdown() will arm the normal bounded retry. */
        LOG_WARNING("Schedule evaluation failed, defer run");
        return true;
    }

    if (status.in_window == false) {
        return false;
    }

    LOG_INFO("Sleep window active, sleep until it ends in %" PRIu32 " sec", status.seconds_until_window_end);
    return true;
}

/* -------------------------------------------------------------------------- */

static uint32_t _schedule_clip_sleep_s(uint32_t sleep_time_s) {
    if ((sleep_time_s == 0U) || (sleep_time_s == POWER_SCHEDULE_SECONDS_NEVER)) {
        return 1U;
    }

    if (sleep_time_s > RTC_WAKEUP_TIMER_MAX_S) {
        return RTC_WAKEUP_TIMER_MAX_S;
    }

    return sleep_time_s;
}

/* -------------------------------------------------------------------------- */

static uint32_t _schedule_time_retry_sleep_s(void) {
    uint32_t retry_s = settings_get_auto_wakeup_period_s();
    return (retry_s != 0U) ? retry_s : SCHEDULE_TIME_RETRY_PERIOD_S;
}

/* -------------------------------------------------------------------------- */

static bool _periodic_wakeup_is_enabled(void) {
    return (settings_get_auto_wakeup_period_s() != 0U) &&
           ((settings_get_save_trace_every_n() != 0U) || (settings_get_send_data_every_n() != 0U));
}

/* -------------------------------------------------------------------------- */

static void _wakeup_counters_inc_once(bool *p_is_incremented) {
    if ((p_is_incremented == NULL) || (*p_is_incremented == true)) {
        return;
    }

    _tx_wakeup_counter_inc();
    _gnss_trace_wakeup_counter_inc();
    *p_is_incremented = true;
}

/* -------------------------------------------------------------------------- */

static void _shutdown(shutdown_type_t shutdown_type) {

    static const size_t SHUTDOWN_ATTEMPT_COUNT = 3;

    for (size_t i = 0; i < SHUTDOWN_ATTEMPT_COUNT; i++) {
        bool is_radio_on = false;
        uint32_t sleep_time_s = settings_get_auto_wakeup_period_s();
        bsp_wakeup_source_mask_list_t source = WAKEUP_SOURCE_BUTTON_1_MASK | WAKEUP_SOURCE_5V_DETECT_MASK;

        power_schedule_status_t schedule_status = { 0 };
        bool is_schedule_valid = _schedule_get_status(&schedule_status);

        if ((shutdown_type == SHUTDOWN_TYPE_AUTO_WAKEUP) && (_is_user_power_enabled() == true)) {
            if ((is_schedule_valid == true) && (schedule_status.in_window == true)) {
                if (schedule_status.seconds_until_window_end != POWER_SCHEDULE_SECONDS_NEVER) {
                    source |= WAKEUP_SOURCE_TIMER_MASK;
                    sleep_time_s = _schedule_clip_sleep_s(schedule_status.seconds_until_window_end);
                }
            } else if (_is_p2p_request_mode() == true) {
                source |= WAKEUP_SOURCE_RADIO_MASK;
                is_radio_on = true;
                _lora_init();
                uint8_t spreading_factor = settings_get_lora_spreading_factor();
                subghz_radio_init_rx(spreading_factor);

                if ((is_schedule_valid == true) && (schedule_status.in_window == false) &&
                    (schedule_status.seconds_until_window_start != POWER_SCHEDULE_SECONDS_NEVER)) {
                    source |= WAKEUP_SOURCE_TIMER_MASK;
                    sleep_time_s = _schedule_clip_sleep_s(schedule_status.seconds_until_window_start);
                } else if ((is_schedule_valid == false) && (_schedule_is_configured() == true)) {
                    /* Sleep schedule is configured but UTC is not confirmed in this session. */
                    source |= WAKEUP_SOURCE_TIMER_MASK;
                    sleep_time_s = _schedule_clip_sleep_s(_schedule_time_retry_sleep_s());
                }
            } else if (_periodic_wakeup_is_enabled() == true) {
                source |= WAKEUP_SOURCE_TIMER_MASK;
                sleep_time_s = _schedule_clip_sleep_s(sleep_time_s);

                if (is_schedule_valid == true) {
                    uint32_t schedule_boundary_s = (schedule_status.in_window == true) ?
                                                       schedule_status.seconds_until_window_end :
                                                       schedule_status.seconds_until_window_start;
                    if ((schedule_boundary_s != POWER_SCHEDULE_SECONDS_NEVER) && (schedule_boundary_s < sleep_time_s)) {
                        sleep_time_s = _schedule_clip_sleep_s(schedule_boundary_s);
                    }
                }
            } else if ((is_schedule_valid == true) && (schedule_status.in_window == false) &&
                       (schedule_status.seconds_until_window_start != POWER_SCHEDULE_SECONDS_NEVER)) {
                source |= WAKEUP_SOURCE_TIMER_MASK;
                sleep_time_s = _schedule_clip_sleep_s(schedule_status.seconds_until_window_start);
            } else if ((is_schedule_valid == false) && (_schedule_is_configured() == true)) {
                source |= WAKEUP_SOURCE_TIMER_MASK;
                sleep_time_s = _schedule_clip_sleep_s(_schedule_time_retry_sleep_s());
            }
        }

        if ((source & WAKEUP_SOURCE_BUTTON_1_MASK) != 0) {
            LOG_DEBUG(LOG_COLOR(LOG_COLOR_BLUE) "Wakeup source: Button");
        }
        if ((source & WAKEUP_SOURCE_5V_DETECT_MASK) != 0) {
            LOG_DEBUG(LOG_COLOR(LOG_COLOR_BLUE) "Wakeup source: USB");
        }
        if ((source & WAKEUP_SOURCE_RADIO_MASK) != 0) {
            LOG_DEBUG(LOG_COLOR(LOG_COLOR_BLUE) "Wakeup source: Radio");
        }
        if ((source & WAKEUP_SOURCE_TIMER_MASK) != 0) {
            LOG_DEBUG(LOG_COLOR(LOG_COLOR_BLUE) "Wakeup source: Timer, %" PRIu32 " sec", sleep_time_s);
        }

        _prepare_to_sleep(is_radio_on);

        while (bsp_gpio_is_button_pressed()) {
            // Wait for release button to avoid wake-up
            bsp_lp_sleep();
        }

        bsp_lp_shutdown(source, sleep_time_s);
        LOG_ERROR("Can't enter to shutdown mode");
    }
}

/* -------------------------------------------------------------------------- */

/* True when the button was held for BUTTON_HOLD_TIMEOUT_MS */
static bool _power_on_button_holding_indication(void) {
    static const uint32_t POLL_DELAY_MS = 50;

    button_hold_t hold;
    button_hold_start(&hold, BUTTON_HOLD_TIMEOUT_MS, BUTTON_RELEASE_DEBOUNCE_MS, bsp_get_ticks());

    for (;;) {
        bool is_pressed = bsp_gpio_is_button_pressed();
        if (is_pressed == true) {
            bsp_gpio_led_on();
        }

        button_hold_state_t state = button_hold_update(&hold, is_pressed, bsp_get_ticks());
        if (state != BUTTON_HOLD_IN_PROGRESS) {
            bsp_gpio_led_off();
            return state == BUTTON_HOLD_DONE;
        }

        bsp_battery_measure();
        bsp_delay_ms(POLL_DELAY_MS);
    }
}

/* -------------------------------------------------------------------------- */

/* True when the button was held for BUTTON_HOLD_TIMEOUT_MS */
static bool _shutdown_button_holding_indication(void) {
    static const uint32_t BLINK_INTERVAL_MS = 50;

    button_hold_t hold;
    button_hold_start(&hold, BUTTON_HOLD_TIMEOUT_MS, BUTTON_RELEASE_DEBOUNCE_MS, bsp_get_ticks());

    for (;;) {
        _uart_data_process();
        bool is_pressed = bsp_gpio_is_button_pressed();
        if (is_pressed == true) {
            bsp_gpio_led_toggle();
        }

        button_hold_state_t state = button_hold_update(&hold, is_pressed, bsp_get_ticks());
        if (state != BUTTON_HOLD_IN_PROGRESS) {
            bsp_gpio_led_off();
            return state == BUTTON_HOLD_DONE;
        }

        bsp_delay_ms(BLINK_INTERVAL_MS);
    }
}

/* -------------------------------------------------------------------------- */

static bool _check_lora_rx_buff_for_wakeup_message(void) {
    loko_air_wakeup_request_t wakeup_request = { 0 };
    size_t rx_size = subghz_radio_get_rx_data(&wakeup_request, sizeof(wakeup_request));
    if (rx_size == 0) {
        return false;
    }

    if (rx_size != sizeof(wakeup_request)) {
        LOG_DEBUG("Received data size %" PRIu32 " is not equal expected wakeup request size %" PRIu32,
                  (uint32_t)rx_size,
                  (uint32_t)sizeof(wakeup_request));
        return false;
    }

    if (loko_air_wakeup_request_is_valid(&wakeup_request) == false) {
        LOG_DEBUG("Received data is not valid wakeup request");
        return false;
    }

    uint32_t const MULTI_CAST_ID = UINT32_MAX;
    if ((wakeup_request.id1 == settings_get_id_1()) || (wakeup_request.id1 == MULTI_CAST_ID)) {
        LOG_INFO("Valid wakeup request received by radio, ID1: 0x%08" PRIX32 "(%" PRIu32 ")",
                 wakeup_request.id1,
                 wakeup_request.id1);
        return true;
    }

    LOG_DEBUG("Wakeup request ID1: 0x%08" PRIX32 "(%" PRIu32 ") not match device ID1: 0x%08" PRIX32 "(%" PRIu32 ")",
              wakeup_request.id1,
              wakeup_request.id1,
              settings_get_id_1(),
              settings_get_id_1());
    return false;
}

/* -------------------------------------------------------------------------- */

static bool _is_user_power_enabled(void) {
    return bsp_rtc_store_read_reg(REG_USER_POWER_STATE) == USER_POWER_STATE_ON;
}

/* -------------------------------------------------------------------------- */

static void _set_user_power_enabled(bool is_enabled) {
    bsp_rtc_store_write_reg(REG_USER_POWER_STATE, is_enabled ? USER_POWER_STATE_ON : 0U);
}

/* -------------------------------------------------------------------------- */

static void _detect_wakeup_reason(void) {
    bsp_start_reason_t reason = bsp_get_start_reason();

    bool is_shutdown = false;
    /* Wait a bit to smooth noise on button or charger */
    static const uint32_t DEBOUNCE_DELAY_MS = 100;
    bsp_delay_ms(DEBOUNCE_DELAY_MS);

    switch (reason) {
        case BSP_START_REASON_RESET:
            LOG_DEBUG("Wakeup reason: Reset");
            is_shutdown = true;
            break;
        case BSP_START_REASON_POWER_ON:
            LOG_DEBUG("Wakeup reason: Power On");
            break;
        case BSP_START_REASON_BUTTON: {
            LOG_DEBUG("Wakeup reason: Button");
            bool is_internal_wakeup_expected = bsp_rtc_store_read_reg(BSP_RTC_STORE_REG_BSP_START_REASON_HINT) != 0;
            if (is_internal_wakeup_expected == false) {
                bool is_on = _power_on_button_holding_indication();
                if (is_on == false) {
                    LOG_DEBUG("Button is not hold, go to shutdown");
                    _shutdown(SHUTDOWN_TYPE_BUTTON_USB_WAKEUP);
                }
                _set_user_power_enabled(true);
                _is_power_off_request = false;
            } else {
                if (_is_user_power_enabled() == false) {
                    LOG_DEBUG("Button wakeup ignored because user power state is off");
                    _shutdown(SHUTDOWN_TYPE_BUTTON_USB_WAKEUP);
                }

                if (_shutdown_button_holding_indication() == true) {
                    _set_user_power_enabled(false);
                    _shutdown(SHUTDOWN_TYPE_BUTTON_USB_WAKEUP);
                }
                /* Short press while asleep: go back to sleep */
                is_shutdown = true;
            }
        } break;
        case BSP_START_REASON_TIMER_ALARM:
            LOG_DEBUG("Wakeup reason: Timer");
            if (_is_user_power_enabled() == false) {
                LOG_DEBUG("Timer wakeup ignored because user power state is off");
                _shutdown(SHUTDOWN_TYPE_BUTTON_USB_WAKEUP);
            }
            break;
        case BSP_START_REASON_RADIO:
            LOG_DEBUG("Wakeup reason: Radio");
            if (_is_user_power_enabled() == false) {
                LOG_DEBUG("Radio wakeup ignored because user power state is off");
                _shutdown(SHUTDOWN_TYPE_BUTTON_USB_WAKEUP);
            }
            /* Initialize the radio stack before reading data: after standby wakeup
             * (full MCU reboot), SRAM is zeroed so hsubghz.State == RESET.
             * HAL_SUBGHZ_IRQHandler() silently skips both the payload read and the
             * RADIO_CLR_IRQSTATUS write when the state is not READY, leaving the
             * radio interrupt asserted. _shutdown() then re-arms the radio as a
             * wakeup source, causing an immediate re-wakeup loop. */
            _lora_init();
            if (_check_lora_rx_buff_for_wakeup_message() == false) {
                if (_schedule_is_configured() == true) {
                    /* Radio and schedule-timer wakes share one hardware wake
                     * line and the retained hint identifies both as radio.
                     * An empty RX buffer can therefore be the time-sync retry. */
                    LOG_DEBUG("No valid radio request; continue for schedule time sync");
                    _is_gnss_required_after_power_on = true;
                } else {
                    LOG_DEBUG("Invalid wakeup request received, go to shutdown");
                    is_shutdown = true;
                }
            }
            if (is_shutdown == false) {
                uint8_t spreading_factor = settings_get_lora_spreading_factor();
                subghz_radio_init_rx(spreading_factor);
            }
            break;
        case BSP_START_REASON_CHARGER:
            LOG_DEBUG("Wakeup reason: Charger");

            /* do not power on when it wakeup reason was charger and charger disconnected now  */
            is_shutdown = (bsp_gpio_is_usb_charger_connect() == false);
            if (is_shutdown == false) {
                _is_power_off_request = (_is_user_power_enabled() == false);
                _is_gnss_required_after_power_on = true;
                bool is_enable_lora_raw_rx = _is_p2p_request_mode();
                if (is_enable_lora_raw_rx == true) {
                    _lora_init();
                    uint8_t spreading_factor = settings_get_lora_spreading_factor();
                    subghz_radio_init_rx(spreading_factor);
                }
                /* User switched the device off: only charge, never track or send */
                _system_state = (_is_power_off_request == true) ? SYSTEM_STATE_SHUTDOWN : SYSTEM_STATE_INIT;
            }
            break;
        default:
            LOG_DEBUG("Wakeup reason: Unknown reason");
            break;
    }

    if (is_shutdown == true) {
        _shutdown(SHUTDOWN_TYPE_AUTO_WAKEUP);
    }
}

/* -------------------------------------------------------------------------- */

static void _lora_init(void) {
    LOG_INFO("LoRa power on...");
    uint32_t freq = settings_get_lora_frequency_hz();
    subghz_radio_init_core(freq);
}

/* -------------------------------------------------------------------------- */

static void _gtrace_init(void) {
    gtrace_init(&_gtrace);
    LOG_INFO("Loaded GNSS Trace info: record found %" PRIu32 ", Page %" PRIu32 ", Index %" PRIu32
             ", Record per page %" PRIu32,
             (uint32_t)_gtrace.written_records,
             (uint32_t)_gtrace.current_page,
             (uint32_t)_gtrace.current_index,
             (uint32_t)_gtrace.rec_per_page);
}

/* -------------------------------------------------------------------------- */

static void _gnss_trace_save(lwgps_t const *p_gnss) {
    if ((p_gnss == NULL) || (_is_gnss_valid(p_gnss) == false) ||
        (_are_coordinates_nonzero(p_gnss->latitude, p_gnss->longitude) == false)) {
        LOG_ERROR("Skip GNSS trace with zero or invalid coordinates");
        return;
    }

    uint8_t speed_mps = _get_speed_u8(p_gnss->speed);
    gtrace_record_t record = {
        .latitude = p_gnss->latitude,
        .longitude = p_gnss->longitude,
        .seconds = p_gnss->seconds,
        .minutes = p_gnss->minutes,
        .hours = p_gnss->hours,
        .date = p_gnss->date,
        .month = p_gnss->month,
        .year = p_gnss->year,
        .alt = loko_air_pack_alt(p_gnss->altitude),
        .speed_mps = speed_mps,
        .hdop = _get_hdop_u8(p_gnss->dop_h),
        .vbat_offset_mv_div10 = gtrace_get_vbat_offset_mv_div10(bsp_battery_get_voltage()),
        .reserved = { 0 },
        .checksum = 0,  // Filled inside gtrace_add
    };

    LOG_DEBUG("Save GNSS Trace: %" PRIu32 "/%" PRIu32 "/%" PRIu32 " %" PRIu32 ":%" PRIu32 ":%" PRIu32 " %f, %f",
              (uint32_t)record.year,
              (uint32_t)record.month,
              (uint32_t)record.date,
              (uint32_t)record.hours,
              (uint32_t)record.minutes,
              (uint32_t)record.seconds,
              record.latitude,
              record.longitude);
    gtrace_add(&_gtrace, &record);
}

/* -------------------------------------------------------------------------- */

static void _rtc_sync_utc_from_gnss(lwgps_t const *p_gnss) {
    /* lwgps date fields come from GPRMC and are only meaningful once the fix is
     * valid; year is 2-digit (e.g. 25 -> 2025). */
    bsp_rtc_datetime_t utc = {
        .year = (uint16_t)(2000U + p_gnss->year),
        .month = p_gnss->month,
        .day = p_gnss->date,
        .hours = p_gnss->hours,
        .minutes = p_gnss->minutes,
        .seconds = p_gnss->seconds,
    };

    bsp_rtc_set_utc(&utc);
    LOG_INFO("RTC synced to UTC %04u-%02u-%02u %02u:%02u:%02u",
             (uint32_t)utc.year,
             (uint32_t)utc.month,
             (uint32_t)utc.day,
             (uint32_t)utc.hours,
             (uint32_t)utc.minutes,
             (uint32_t)utc.seconds);
}

/* -------------------------------------------------------------------------- */

static bool _gnss_trace_wakeup_counter_is_need_save(void) {
    uint32_t mult = settings_get_save_trace_every_n();
    if (mult == 0) {
        return false;
    }

    if (mult == 1) {
        return true;
    }

    uint32_t wake_up_counter = bsp_rtc_store_read_reg(REG_GTRACE_WAKEUP_COUNTER);

    return (wake_up_counter == 0);
}

/* -------------------------------------------------------------------------- */

static void _gnss_trace_wakeup_counter_inc(void) {

    uint32_t save_every_n = settings_get_save_trace_every_n();
    if (save_every_n == 0) {
        LOG_DEBUG("GNSS Trace Wake-up counter disabled");
        return;
    }

    uint32_t wake_up_counter = bsp_rtc_store_read_reg(REG_GTRACE_WAKEUP_COUNTER);
    wake_up_counter++;
    if (wake_up_counter >= save_every_n) {
        wake_up_counter = 0;
    }
    bsp_rtc_store_write_reg(REG_GTRACE_WAKEUP_COUNTER, wake_up_counter);
    LOG_DEBUG("GTrace Wake-up counter %" PRIu32 ", Threshold %" PRIu32, wake_up_counter, save_every_n);
}

/* -------------------------------------------------------------------------- */

static bool _tx_wakeup_counter_is_need_send(void) {
    uint32_t mult = settings_get_send_data_every_n();
    if (mult == 0) {
        return false;
    }

    if (mult == 1) {
        return true;
    }

    uint32_t wake_up_counter = bsp_rtc_store_read_reg(REG_SEND_WAKEUP_COUNTER);

    return (wake_up_counter == 0);
}

/* -------------------------------------------------------------------------- */

static void _tx_wakeup_counter_inc(void) {

    uint32_t send_every_n = settings_get_send_data_every_n();
    if (send_every_n == 0) {
        LOG_DEBUG("TX Wake-up counter disabled");
        return;
    }

    uint32_t wake_up_counter = bsp_rtc_store_read_reg(REG_SEND_WAKEUP_COUNTER);
    wake_up_counter++;
    if (wake_up_counter >= send_every_n) {
        wake_up_counter = 0;
    }

    bsp_rtc_store_write_reg(REG_SEND_WAKEUP_COUNTER, wake_up_counter);

    LOG_DEBUG("TX Wake-up counter %" PRIu32 ", Threshold %" PRIu32, wake_up_counter, send_every_n);
}

/* -------------------------------------------------------------------------- */

static bool _is_battery_voltage_low(void) {
    uint32_t vbat = bsp_battery_get_voltage();

    return (vbat < BATTERY_MIN_LEVEL_FOR_GNSS_MV);
}

/* -------------------------------------------------------------------------- */

static bool _is_battery_voltage_critical_low(void) {
    uint32_t vbat = bsp_battery_get_voltage();

    return (vbat < BATTERY_MIN_LEVEL_POWER_ON_MV);
}

/* -------------------------------------------------------------------------- */

static void _lorawan_deinit_if_initialized(void) {
    if (_is_lorawan_initialized == false) {
        return;
    }

    LOG_DEBUG("Deinitialize LoRaWAN before shutdown");
    while (lorawan_deinit() == false) {
        _background_loop();
        bsp_lp_sleep();
    }
    _is_lorawan_initialized = false;
}

/* -------------------------------------------------------------------------- */

static void _send_gnss_data_by_lorawan(send_gnss_data_t const *p_gnss_data) {

    cayenne_lpp_reset(&_cayenne_lpp);
    cayenne_lpp_add_gps(&_cayenne_lpp, 1, (float)p_gnss_data->lat, (float)p_gnss_data->lon, (float)p_gnss_data->alt);
    cayenne_lpp_add_analog_input(&_cayenne_lpp, 2, (float)bsp_battery_get_voltage() / 1000.f);

    static const size_t MAX_RESEND_ATTEMPT = 3;
    static const size_t SEND_COMPLETE_TIMEOUT_MS = SEC_TO_MS(10);

    for (size_t i = 0; i < MAX_RESEND_ATTEMPT; ++i) {
        uint32_t send_timeout_ts = bsp_get_ticks();
        LOG_DEBUG("Send... Attempt %" PRIu32, (uint32_t)(i + 1U));
        lorawan_send_status_t send_status = lorawan_send(_cayenne_lpp.buffer, _cayenne_lpp.cursor);
        if (send_status == LORAWAN_SEND_DUTY_CYCLE_RESTRICTED) {
            uint32_t duty_cycle_wait_ms = lorawan_get_duty_cycle_wait_time_ms();
            if (duty_cycle_wait_ms == 0U) {
                duty_cycle_wait_ms = 1U;
            }
            uint32_t duty_cycle_wait_ts = bsp_get_ticks();
            while ((_system_state == SYSTEM_STATE_SEND_DATA) &&
                   ((bsp_get_ticks() - duty_cycle_wait_ts) < duty_cycle_wait_ms)) {
                _background_loop();
                bsp_lp_sleep();
            }
            if (_system_state != SYSTEM_STATE_SEND_DATA) {
                break;
            }
            continue;
        }

        while ((lorawan_is_tx_complete() == false) &&
               ((bsp_get_ticks() - send_timeout_ts) < SEND_COMPLETE_TIMEOUT_MS)) {
            _background_loop();
            bsp_lp_sleep();
        }

        if (_system_state != SYSTEM_STATE_SEND_DATA) {
            break;
        }

        if (lorawan_is_tx_complete() == true) {
            LOG_DEBUG("Send done");
            break;
        }
    }

#if DELAY_AFTER_SEND_MS > 0
    uint32_t wait_ts = bsp_get_ticks();
    while ((_system_state == SYSTEM_STATE_SEND_DATA) && ((bsp_get_ticks() - wait_ts) < DELAY_AFTER_SEND_MS)) {
        _background_loop();
        bsp_lp_sleep();
    }
#endif  // DELAY_AFTER_SEND_MS > 0

    LOG_DEBUG("LoraWan deinit");
    while (lorawan_deinit() == false) {
        _background_loop();
        bsp_lp_sleep();
    }
}

/* -------------------------------------------------------------------------- */

static void _send_gnss_data_by_p2p_non_text_data(send_gnss_data_t const *p_gnss_data) {

    uint8_t tx_payload[MAX(sizeof(packet_data_encrypted_t), sizeof(packet_data_extended_t))] = { 0 };
    size_t tx_size = 0;

    _lora_init();

    if (settings_get_is_p2p_encrypted() == true) {

#if CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
        const time_t TS_OFFSET_MODULE5_01_01 = utils_calc_timestamp_offset(&p_gnss_data->time);
        /* passing argument 1 of 'mktime' discards 'const'  qualifier from pointer target type  */
        struct tm local_var_avoid_warning = p_gnss_data->time;
        uint32_t timestamp_offset_u32 = (uint32_t)(mktime(&local_var_avoid_warning) - TS_OFFSET_MODULE5_01_01);
#endif  // CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
        packet_data_encrypted_t packet_data_encrypted = {
            .id1 = settings_get_id_1(),
            .id2 = settings_get_id_2(),
#if CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
            .version = PACKET_DATA_VERSION_ENCRYPTED_32_TIME,
#else
            .version = PACKET_DATA_VERSION_ENCRYPTED_32,
#endif  // CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
            .reserved = 0,
            .payload = {
                .vbat = loko_air_pack_vbat(bsp_battery_get_voltage()),
#if CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
                .timestamp_msb = loko_air_pack_timestamp_u24_msb(timestamp_offset_u32),
#endif  // CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
                .lat_32bit = {0},
                .lon_32bit = {0},
                .speed_mps = (uint8_t)p_gnss_data->speed_mps,
                .alt_meters = p_gnss_data->alt,
#if CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
                .timestamp_lsb = {0},
#endif  // CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
                .integrity = 0,
            },
        };

#if CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
        loko_air_pack_timestamp_u24_lsb(packet_data_encrypted.payload.timestamp_lsb, timestamp_offset_u32);
#endif  // CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
        loko_air_pack_lat_lon_32(p_gnss_data->lat, packet_data_encrypted.payload.lat_32bit);
        loko_air_pack_lat_lon_32(p_gnss_data->lon, packet_data_encrypted.payload.lon_32bit);
        packet_data_encrypted.payload.integrity = enc_p2p_get_integrity_value(&packet_data_encrypted.payload);
        uint8_t encrypted_buffer[ENC_BLOCK_SIZE] = { 0 };
        enc_p2p_payload_bin(encrypted_buffer, &packet_data_encrypted.payload);
        memcpy(packet_data_encrypted.payload.raw, encrypted_buffer, ENC_BLOCK_SIZE);

        tx_size = sizeof(packet_data_encrypted);
        memcpy(tx_payload, &packet_data_encrypted, tx_size);
    } else if (settings_get_is_extended_packet() == true) {
        packet_data_extended_t packet_data_extended = {
            .id1 = settings_get_id_1(),
            .id2 = settings_get_id_2(),
            .lat_32bit = { 0 },
            .lon_32bit = { 0 },
#if CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
            .version = PACKET_DATA_VERSION_EXTENDED_32_TIME,
#else
            .version = PACKET_DATA_VERSION_EXTENDED_32,
#endif  // CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
            .vbat = loko_air_pack_vbat(bsp_battery_get_voltage()),
            .speed_mps = (uint8_t)p_gnss_data->speed_mps,
            .alt = p_gnss_data->alt,
#if CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
            .time_date = {
                .seconds = (uint32_t)p_gnss_data->time.tm_sec,
                .minutes = (uint32_t)p_gnss_data->time.tm_min,
                .hours = (uint32_t)p_gnss_data->time.tm_hour,
                .date = (uint32_t)p_gnss_data->time.tm_mday,
                .month = (uint32_t)(p_gnss_data->time.tm_mon + 1),
                .year = (uint32_t)(p_gnss_data->time.tm_year - 100), /* Year offset from 2000 */
            },
#endif  // CONFIG_FEATURE_TIMESTAMP_IN_PACKET
        };
        loko_air_pack_lat_lon_32(p_gnss_data->lat, packet_data_extended.lat_32bit);
        loko_air_pack_lat_lon_32(p_gnss_data->lon, packet_data_extended.lon_32bit);
        tx_size = sizeof(packet_data_extended);
        memcpy(tx_payload, &packet_data_extended, tx_size);
    } else {
        packet_data_short_t packet_data_short = {
            .id1 = settings_get_id_1(),
            .id2 = settings_get_id_2(),
            .lat_32bit = { 0 },
            .lon_32bit = { 0 },
#if CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
            .version = PACKET_DATA_VERSION_SHORT_32_TIME,
#else
            .version = PACKET_DATA_VERSION_SHORT_32,
#endif  // CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
            .vbat = loko_air_pack_vbat(bsp_battery_get_voltage()),
#if CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
            .time_date = {
                .seconds = (uint32_t)p_gnss_data->time.tm_sec,
                .minutes = (uint32_t)p_gnss_data->time.tm_min,
                .hours = (uint32_t)p_gnss_data->time.tm_hour,
                .date = (uint32_t)p_gnss_data->time.tm_mday,
                .month = (uint32_t)(p_gnss_data->time.tm_mon + 1),
                .year = (uint32_t)(p_gnss_data->time.tm_year - 100), /* Year offset from 2000 */
            },
#endif  // CONFIG_FEATURE_TIMESTAMP_IN_PACKET
        };
        loko_air_pack_lat_lon_32(p_gnss_data->lat, packet_data_short.lat_32bit);
        loko_air_pack_lat_lon_32(p_gnss_data->lon, packet_data_short.lon_32bit);
        tx_size = sizeof(packet_data_short);
        memcpy(tx_payload, &packet_data_short, tx_size);
    }

    LOG_DEBUG_ARRAY_BLUE("Send data", tx_payload, tx_size);
    uint8_t spreading_factor = settings_get_lora_spreading_factor();
    if (subghz_radio_send_block(tx_payload, tx_size, settings_get_tx_power(), spreading_factor) ==
        SUBGHZ_APP_RESULT_ERROR) {
        LOG_ERROR("Failed to send LoRa message");
    }
}

/* -------------------------------------------------------------------------- */

static uint8_t _get_speed_u8(lwgps_float_t speed_knots) {
    lwgps_float_t speed_mps = lwgps_to_speed(speed_knots, lwgps_speed_mps);
    if (!(speed_mps > 0.0)) {
        return 0;
    }
    if (speed_mps >= UINT8_MAX) {
        return UINT8_MAX;
    }
    return (uint8_t)speed_mps;
}

/* -------------------------------------------------------------------------- */

static uint8_t _get_hdop_u8(lwgps_float_t hdop) {
    if (!(hdop > 0.0f)) {
        return 0;
    }
    lwgps_float_t hdop_x10 = hdop * 10.f;
    if (hdop_x10 >= UINT8_MAX) {
        return UINT8_MAX;
    }
    return (uint8_t)hdop_x10;
}

/* -------------------------------------------------------------------------- */

static void _send_gnss_data(send_gnss_data_t const *p_gnss_data) {

    LOG_DEBUG(LOG_COLOR(LOG_COLOR_BLUE) "Data to send: %02" PRIu32 ",%03" PRIu32 ",%lf,%lf,%" PRId32 ",%" PRIu32
                                        ",%" PRIu32,
              settings_get_id_1(),
              settings_get_id_2(),
              p_gnss_data->lat,
              p_gnss_data->lon,
              (int32_t)p_gnss_data->alt,
              (uint32_t)p_gnss_data->speed_mps,
              bsp_battery_get_voltage());

    if (settings_get_is_lorawan_mode()) {
        _send_gnss_data_by_lorawan(p_gnss_data);
    } else if (settings_get_is_meshtastic_mode()) {
        _send_gnss_data_by_meshtastic(p_gnss_data);
    } else {
        _send_gnss_data_by_p2p_non_text_data(p_gnss_data);
    }
}

/* -------------------------------------------------------------------------- */

/* The radio wake-up listener only exists in P2P mode */
static bool _is_p2p_request_mode(void) {
    return (settings_get_is_lorawan_mode() == false) && (settings_get_is_meshtastic_mode() == false) &&
           (settings_get_is_request_mode() == true);
}

/* -------------------------------------------------------------------------- */

static uint32_t _meshtastic_packet_id(void) {
    uint32_t packet_id = subghz_radio_random();
    return (packet_id != 0U) ? packet_id : 1U;
}

/* -------------------------------------------------------------------------- */

static void _send_gnss_data_by_meshtastic(send_gnss_data_t const *p_gnss_data) {
    meshtastic_modem_t const *p_modem = meshtastic_get_modem((meshtastic_preset_t)settings_get_meshtastic_preset());
    uint8_t psk[SETTINGS_MESHTASTIC_PSK_MAX_SIZE] = { 0 };
    uint8_t psk_size = settings_get_meshtastic_psk(psk);
    meshtastic_key_t key = { 0 };
    if ((p_modem == NULL) || (meshtastic_expand_psk(psk, psk_size, &key) == false)) {
        LOG_ERROR("Meshtastic: invalid preset or key");
        return;
    }

    /* RAM does not survive standby, so the last send times are kept in RTC backup registers.
     * They throttle positions (a mesh is shared airtime) and schedule NodeInfo. */
    uint32_t now_utc = 0;
    (void)bsp_rtc_get_unix_time(&now_utc); /* stays 0 until the RTC is synced from GNSS */
    uint32_t last_position_utc = bsp_rtc_store_read_reg(REG_MESHTASTIC_POSITION_UTC);
    uint32_t last_nodeinfo_utc = bsp_rtc_store_read_reg(REG_MESHTASTIC_NODEINFO_UTC);

    bool is_position_due = _are_coordinates_nonzero(p_gnss_data->lat, p_gnss_data->lon) &&
                           ((now_utc == 0U) || (last_position_utc == 0U) || (now_utc < last_position_utc) ||
                            ((now_utc - last_position_utc) >= MESHTASTIC_MIN_POSITION_PERIOD_S));
    bool is_nodeinfo_due = (last_nodeinfo_utc == 0U) ||
                           ((now_utc != 0U) && ((now_utc < last_nodeinfo_utc) ||
                                                ((now_utc - last_nodeinfo_utc) >= MESHTASTIC_NODEINFO_PERIOD_S)));

    if ((is_position_due == false) && (is_nodeinfo_due == false)) {
        LOG_INFO("Meshtastic: skip, last position < %" PRIu32 " s ago", MESHTASTIC_MIN_POSITION_PERIOD_S);
        return;
    }

    char channel_name[SETTINGS_MESHTASTIC_CHANNEL_NAME_SIZE];
    settings_get_meshtastic_channel_name(channel_name);

    meshtastic_tx_t tx = {
        .node_id = meshtastic_node_id_from_uid(bsp_get_uid64()),
        .packet_id = 0,
        .hop_limit = settings_get_meshtastic_hop_limit(),
        .channel_name = (channel_name[0] != '\0') ? channel_name : p_modem->name,
        .key = &key,
    };
    const app_lora_modulation_t MODULATION = {
        .bandwidth = p_modem->bandwidth,
        .spreading_factor = p_modem->spreading_factor,
        .coding_rate = p_modem->coding_rate,
        .preamble_len = MESHTASTIC_PREAMBLE_LENGTH,
        .sync_word = MESHTASTIC_LORA_SYNC_WORD,
    };
    uint8_t packet[MESHTASTIC_PACKET_MAX_SIZE];

    subghz_radio_init_core(settings_get_meshtastic_frequency_hz());

    /* NodeInfo goes first so a receiver that has not heard this tracker yet
     * can name it when the position arrives. */
    if (is_nodeinfo_due == true) {
        tx.packet_id = _meshtastic_packet_id();
        size_t size = meshtastic_build_nodeinfo_packet(packet, sizeof(packet), &tx);
        LOG_DEBUG_ARRAY_BLUE("Meshtastic NodeInfo", packet, size);
        if ((size > 0U) &&
            (subghz_radio_send_block_modulated(packet, size, settings_get_tx_power(), &MODULATION) ==
             SUBGHZ_APP_RESULT_OK)) {
            bsp_rtc_store_write_reg(REG_MESHTASTIC_NODEINFO_UTC, (now_utc != 0U) ? now_utc : 1U);
        } else {
            LOG_ERROR("Meshtastic: NodeInfo not sent");
        }
    }

    if (is_position_due == true) {
        meshtastic_position_t position = {
            .lat = p_gnss_data->lat,
            .lon = p_gnss_data->lon,
            .alt_m = p_gnss_data->alt,
            .speed_mps = p_gnss_data->speed_mps,
            .unix_time = now_utc,
        };
        tx.packet_id = _meshtastic_packet_id();
        size_t size = meshtastic_build_position_packet(packet, sizeof(packet), &tx, &position);
        LOG_DEBUG_ARRAY_BLUE("Meshtastic position", packet, size);
        if ((size > 0U) &&
            (subghz_radio_send_block_modulated(packet, size, settings_get_tx_power(), &MODULATION) ==
             SUBGHZ_APP_RESULT_OK)) {
            bsp_rtc_store_write_reg(REG_MESHTASTIC_POSITION_UTC, now_utc);
        } else {
            LOG_ERROR("Meshtastic: position not sent");
        }
    }
}

/* -------------------------------------------------------------------------- */

static void _status_print(bool is_blink_enable) {

    static uint32_t _blink_ts = 0;
    static uint32_t _print_ts = 0;
    static uint32_t _vbat_measure_ts = 0;

    bool is_blink_current_state = is_blink_enable;
    uint32_t now = bsp_get_ticks();

    if (_charge_indication_update() == true) {
        is_blink_current_state = false;
    }

    if ((now - _vbat_measure_ts) >= BATTERY_CHECK_PERIOD_MS) {
        _vbat_measure_ts = now;
        bsp_battery_measure();
    }

    if (_is_power_off_request == true) {
        return;
    }

    /* Debug blink period 5s */
    if ((now - _blink_ts) >= (SEC_TO_MS(5UL))) {
        _blink_ts = now;
        if (is_blink_current_state == true) {
            _led_blink_1x();
        }
    }

    /* Print period 1s or 5s for debug */
    if ((now - _print_ts) >= (SEC_TO_MS(1UL) + (DEBUG_BUILD * SEC_TO_MS(4UL)))) {
        _print_ts = now;

        if (settings_is_debug_output() == true) {
            LOG(LOG_MASK_USER4,
                "5V=%d,VBAT=%" PRIu32 ",Fix=%d,LAT=%f,LON=%f,ALT=%.2f,MPS=%.2f,PDOP=%0.2f,HDOP=%0.2f,VDOP=%0.2f",
                bsp_gpio_is_usb_charger_connect(),
                bsp_battery_get_voltage(),
                _gnss.fix_mode,
                _gnss.latitude,
                _gnss.longitude,
                _gnss.altitude,
                lwgps_to_speed(_gnss.speed, lwgps_speed_mps),
                _gnss.dop_p,
                _gnss.dop_h,
                _gnss.dop_v);
        }
        if ((_gnss_uart_rx_errors_count > 0U) || (_debug_uart_rx_errors_count > 0U)) {
            LOG_WARNING("UART RX errors count: GNSS %" PRIu32 ", CLI %" PRIu32,
                        _gnss_uart_rx_errors_count,
                        _debug_uart_rx_errors_count);
            _gnss_uart_rx_errors_count = 0U;
            _debug_uart_rx_errors_count = 0U;
        }
    }
}

/* -------------------------------------------------------------------------- */

static void _gtrace_load(send_gnss_data_t *p_data) {

    /* Get latest coords from storage to send it if GNSS can't catch FIX or battery to low */
    size_t records_count = gtrace_get_record_count(&_gtrace);
    while (records_count > 0) {
        gtrace_record_t record = { 0 };
        if (gtrace_get_record(&_gtrace, records_count - 1U, &record) != GTRACE_RESULT_OK) {
            records_count--;
            continue;
        }

        if (_are_coordinates_in_range(record.latitude, record.longitude) &&
            _are_coordinates_nonzero(record.latitude, record.longitude)) {
            p_data->lat = record.latitude;
            p_data->lon = record.longitude;
            p_data->alt = record.alt;
            p_data->speed_mps = record.speed_mps;
            return;
        }

        records_count--;
    }
}

/* -------------------------------------------------------------------------- */

static void _tickle_charge_process(void) {
    while (_is_battery_voltage_critical_low() == true) {
        /* Wait here until the battery is no longer critically low or USB is disconnected. */
        if (bsp_gpio_is_usb_charger_connect() == false) {
            break;
        }

        /* _status_print() is not reached from this loop, keep the charge indication in sync here. */
        (void)_charge_indication_update();

        /* Keep the debug UART serviced while USB is connected.  USART1 is
         * configured for 115200 baud from PCLK2; switching the MCU to 100 kHz
         * here would change that baud rate and prevent CLI commands from
         * being received correctly. */
        _uart_data_process();
        bsp_lp_sleep();
        bsp_battery_measure();
    }
    _switch_mode(SYSTEM_STATE_INIT);
}

/* -------------------------------------------------------------------------- */

static bool _are_coordinates_in_range(lwgps_float_t lat, lwgps_float_t lon) {
    return (lat >= -90.0) && (lat <= 90.0) && (lon >= -180.0) && (lon <= 180.0);
}

/* -------------------------------------------------------------------------- */

/* A zero/near-zero axis is treated as an invalid trace coordinate. This is
 * intentionally stricter than GNSS validity: trace records must never persist
 * parser defaults such as (0, 0), even though the equator/prime meridian are
 * valid geographic locations. */
static bool _are_coordinates_nonzero(lwgps_float_t lat, lwgps_float_t lon) {
    return (fabs(lat) > COORD_ZERO_EPS) && (fabs(lon) > COORD_ZERO_EPS);
}

/* -------------------------------------------------------------------------- */

static bool _is_gnss_valid(lwgps_t const *p_gnss) {
    return (p_gnss->fix_mode >= GNSS_TARGET_FIX_MODE) && (p_gnss->is_valid == 1) &&
           _are_coordinates_in_range(p_gnss->latitude, p_gnss->longitude);
}

/* -------------------------------------------------------------------------- */

static void _copy_gnss_coordinates(send_gnss_data_t *p_data, lwgps_t const *p_gnss) {
    LOG_INFO("GNSS data captured: Fix mode %d, Lat %f, Lon %f, Alt %.2f, Speed %.2f mps",
             p_gnss->fix_mode,
             p_gnss->latitude,
             p_gnss->longitude,
             p_gnss->altitude,
             lwgps_to_speed(p_gnss->speed, lwgps_speed_mps));
    _gnss_captured = *p_gnss;
    p_data->lat = p_gnss->latitude;
    p_data->lon = p_gnss->longitude;
    p_data->alt = loko_air_pack_alt(p_gnss->altitude);
    p_data->speed_mps = _get_speed_u8(p_gnss->speed);

#if CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
    p_data->time.tm_sec = _gnss.seconds;
    p_data->time.tm_min = _gnss.minutes;
    p_data->time.tm_hour = _gnss.hours;
    p_data->time.tm_mday = _gnss.date;
    p_data->time.tm_mon = _gnss.month - 1;           /* tm_mon is 0-11, but month in data is 1-12 */
    p_data->time.tm_year = _gnss.year + 2000 - 1900; /* tm_year is years since 1900, but year in data is offset from
                                                          2000, so add 2000 first then convert to offset from 1900 */
#endif                                               // CONFIG_FEATURE_TIMESTAMP_IN_PACKET
}

/* -------------------------------------------------------------------------- */

static const char *_dbg_time_ms_str(uint32_t ms) {
    static char _dbg_time_ms_buf[24];
    if (ms < 1000U) {
        snprintf(_dbg_time_ms_buf, sizeof(_dbg_time_ms_buf), "%" PRIu32 " ms", ms);
    } else if (ms < 60000U) {
        snprintf(_dbg_time_ms_buf, sizeof(_dbg_time_ms_buf), "%.1f s", (float)ms / 1000.0f);
    } else {
        uint32_t min = ms / 60000U;
        uint32_t sec = (ms % 60000U) / 1000U;
        snprintf(_dbg_time_ms_buf, sizeof(_dbg_time_ms_buf), "%" PRIu32 " min %" PRIu32 " s", min, sec);
    }
    return _dbg_time_ms_buf;
}

/* -------------------------------------------------------------------------- */

static void _log_init(void) {

#if (LOG_ENABLED == 1U)
    log_init(LOG_MASK_ALL, &LOG_IO_INTERFACE);
#endif  // LOG_ENABLED == 1U

    LOG_INFO("\r\n\r\n\r\n\r\n\r\n\r\n\r\n\r\n\r\n\r\n");
    LOG_INFO("LokoAir V2 Started, %s %s Build %d.%d.%d",
             __TIME__,
             __DATE__,
             APP_VERSION_MAJOR,
             APP_VERSION_MINOR,
             APP_VERSION_PATCH);
    LOG_INFO("Branch: " GIT_BRANCH_NAME);
    if (version_get_bldr_info()->signature == FIRMWARE_BLDR_SIGNATURE) {
        LOG_INFO("Bootloader version: %d.%d.%d",
                 version_get_bldr_info()->version_major,
                 version_get_bldr_info()->version_minor,
                 version_get_bldr_info()->version_patch);
    }
    LOG_INFO("Reset reason: %s", DEBUG_START_INFO_STR[bsp_get_start_reason()]);
    LOG_INFO("MCU Frequency: %" PRIu32 "MHz", bsp_clock_cpu_core_freq_hz() / 1000000UL);
    LOG_INFO("Is 5V Connected: %d", bsp_gpio_is_usb_charger_connect());
}

#if CONFIG_FEATURE_RF_TEST == 1

/* -------------------------------------------------------------------------- */

static app_lora_modulation_t _rf_test_modulation(rf_test_config_t const *p_config) {
    uint8_t bandwidth = 0; /* 125 kHz */
    if (p_config->bandwidth_khz == 250U) {
        bandwidth = 1;
    } else if (p_config->bandwidth_khz == 500U) {
        bandwidth = 2;
    }

    app_lora_modulation_t modulation = {
        .bandwidth = bandwidth,
        .spreading_factor = p_config->spreading_factor,
        .coding_rate = (uint8_t)(p_config->coding_rate - 4U), /* 4/5..4/8 -> 1..4 */
        .preamble_len = p_config->preamble_len,
        .sync_word = 0,
    };
    return modulation;
}

/* -------------------------------------------------------------------------- */

static void _rf_test_configure(rf_test_config_t const *p_config, uint32_t tx_timeout_ms) {
    app_lora_modulation_t modulation = _rf_test_modulation(p_config);
    subghz_radio_init_core(p_config->frequency_hz);
    subghz_radio_set_tx_config(p_config->power_dbm, &modulation, tx_timeout_ms);
}

/* -------------------------------------------------------------------------- */

static uint32_t _rf_test_time_on_air_ms(rf_test_config_t const *p_config) {
    app_lora_modulation_t modulation = _rf_test_modulation(p_config);
    return subghz_radio_time_on_air_ms(&modulation, p_config->payload_len);
}

/* -------------------------------------------------------------------------- */

static void _rf_test_send(uint8_t const *p_data, uint8_t size) {
    subghz_radio_send_async(p_data, size);
}

/* -------------------------------------------------------------------------- */

static rf_test_tx_state_t _rf_test_tx_state(void) {
    switch (subghz_radio_get_tx_state()) {
        case SUBGHZ_APP_TX_DONE:
            return RF_TEST_TX_DONE;
        case SUBGHZ_APP_TX_TIMEOUT:
            return RF_TEST_TX_FAILED;
        case SUBGHZ_APP_TX_BUSY:
        default:
            return RF_TEST_TX_BUSY;
    }
}

/* -------------------------------------------------------------------------- */

static void _rf_test_start_continuous(rf_test_config_t const *p_config) {
    subghz_radio_tx_continuous(p_config->power_dbm);
}

/* -------------------------------------------------------------------------- */

static void _rf_test_start_cw(rf_test_config_t const *p_config) {
    subghz_radio_tx_cw(p_config->power_dbm);
}

/* -------------------------------------------------------------------------- */

static const rf_test_io_t RF_TEST_IO = {
    .configure = _rf_test_configure,
    .time_on_air_ms = _rf_test_time_on_air_ms,
    .send = _rf_test_send,
    .tx_state = _rf_test_tx_state,
    .start_continuous = _rf_test_start_continuous,
    .start_cw = _rf_test_start_cw,
    .stop = subghz_radio_sleep,
};

/* -------------------------------------------------------------------------- */

/* Lab firmware: RF test console only. GNSS stays off, the device never sleeps and
 * the radio transmits only on "rf" commands. The LED is on while transmitting. */
static void _rf_test_loop(void) {
#    if LOG_ENABLED == 1U
    log_set_output_mask(LOG_MASK_OFF); /* keep the console to command responses */
#    endif  // LOG_ENABLED == 1U
    rf_test_init(&RF_TEST_IO);
    char banner[96];
    int banner_len = snprintf(banner,
                              sizeof(banner),
                              CONSOLE_EOL "Loko Air RF test firmware v%d.%d.%d.RF.test. Type \"help\" or \"rf status\"." CONSOLE_EOL,
                              APP_VERSION_MAJOR,
                              APP_VERSION_MINOR,
                              APP_VERSION_PATCH);
    cmd_output(banner, (banner_len > 0) ? (size_t)banner_len : 0U);

    for (;;) {
        _uart_data_process();
        rf_test_process();

        if (rf_test_get_status()->mode != RF_TEST_MODE_IDLE) {
            bsp_gpio_led_on();
        } else {
            bsp_gpio_led_off();
        }

        bsp_lp_sleep();
    }
}

#endif  // CONFIG_FEATURE_RF_TEST

/* -------------------------------------------------------------------------- */

int main(void) {

    bsp_init();
    bsp_clock_init();
    bsp_gpio_init();
    bsp_uart_debug_init();
    bsp_rtc_init();

    _log_init();
    bsp_battery_measure();

    mcu_flash_print_info();

    settings_init(&SETTINGS_IO);

    queue_init(QHEAD(_debug_rx_queue), QUEUE_DEBUG_RX_SIZE);
    queue_init(QHEAD(_gnss_rx_queue), QUEUE_RX_GNSS_SIZE);

    UTIL_TIMER_Init();

#if CONFIG_FEATURE_RF_TEST == 1
    _rf_test_loop(); /* RF test lab firmware: never returns */
#endif                // CONFIG_FEATURE_RF_TEST

    _detect_wakeup_reason();
    bool is_force_join_requested = false;
    _is_enable_by_button = bsp_get_start_reason() == BSP_START_REASON_BUTTON;
    if (_is_enable_by_button == true) {
        _is_gnss_required_after_power_on = true;
        _is_send_required_after_power_on = true;
        _led_blink_3x();
        is_force_join_requested = true;
    }

#if LOG_ENABLED == 1U
    if (settings_is_debug_output() == true) {
        log_set_output_mask(LOG_MASK_ALL);
    }
#endif  // LOG_ENABLED == 1U

    uint32_t auto_wakeup_period_s = settings_get_auto_wakeup_period_s();
    bool is_online_tracking = (auto_wakeup_period_s > 0U) && (auto_wakeup_period_s <= 5U);
    uint32_t online_tracking_send_ts = 0;

    uint32_t no_fix_ts = bsp_get_ticks();
    bool is_gnss_fixed = false;
    bool is_gnss_data_valid = false; /*<! gnss_data comes from a valid GNSS fix of this cycle: never send without it */
    uint32_t gnss_fix_ts = bsp_get_ticks();

    send_gnss_data_t gnss_data = {
        .lat = 0.0,
        .lon = 0.0,
        .alt = 0,
        .speed_mps = 0,
#if CONFIG_FEATURE_TIMESTAMP_IN_PACKET == 1
        .time = {
            0,
        }
#endif  // CONFIG_FEATURE_TIMESTAMP_IN_PACKET
    };

    bool is_waiting_for_sleep_window = false;
    uint32_t schedule_charge_check_ts = 0U;

    _gtrace_init();
    bool is_wakeup_counters_incremented = false;
    bool is_schedule_time_confirmed = (_schedule_is_configured() == false) ||
                                      ((_is_gnss_required_after_power_on == false) && (bsp_rtc_is_utc_valid() == true));

    bool is_enable_lora_raw_rx = _is_p2p_request_mode();

    LOG_DEBUG("Application started...");
    for (;;) {

        switch (_system_state) {
            case SYSTEM_STATE_INIT: {
                is_gnss_fixed = false;
                is_gnss_data_valid = false;
                gnss_fix_ts = bsp_get_ticks();
                LOG_DEBUG("System init, VBAT %" PRIu32, bsp_battery_get_voltage());

                if (_is_gnss_required_after_power_on == true) {
                    is_schedule_time_confirmed = false;
                }

                bool is_waiting_for_schedule_time =
                    _schedule_should_wait_for_confirmed_time(is_schedule_time_confirmed);
                if (_sleep_schedule_should_defer_run(is_schedule_time_confirmed) == true) {
                    is_waiting_for_sleep_window = true;
                    _switch_mode(SYSTEM_STATE_SHUTDOWN);
                    break;
                }
                if (is_waiting_for_schedule_time == false) {
                    _wakeup_counters_inc_once(&is_wakeup_counters_incremented);
                }

                /* Do not enable GNSS module when battery low, just send latest coordinates */
                if (_is_battery_voltage_critical_low() == true) {
                    LOG_DEBUG("Battery voltage %" PRIu32, bsp_battery_get_voltage());
                    if (bsp_gpio_is_usb_charger_connect() == true) {
                        LOG_DEBUG("Battery critical low, switch to tickle charge mode");
                        _switch_mode(SYSTEM_STATE_TICKLE_CHARGE_MODE);
                    } else {
                        LOG_DEBUG("Battery critical low, shutdown");
                        _switch_mode(SYSTEM_STATE_SHUTDOWN);
                    }
                    break;
                } else if ((_is_battery_voltage_low() == true) && (bsp_gpio_is_usb_charger_connect() == false)) {
                    LOG_INFO("Battery low, do not enable GNSS module, just send latest data");
                    if (is_waiting_for_schedule_time == true) {
                        LOG_INFO("Schedule time is not confirmed, skip send until GNSS sync");
                        _switch_mode(SYSTEM_STATE_SHUTDOWN);
                        break;
                    }
                    _wakeup_counters_inc_once(&is_wakeup_counters_incremented);

                    if (settings_get_is_lorawan_mode()) {
                        if (_is_lorawan_initialized == false) {
                            lorawan_init(is_force_join_requested);
                            _is_lorawan_initialized = true;
                        }
                    }
                    _gtrace_load(&gnss_data);
                    _switch_mode(SYSTEM_STATE_SEND_DATA);
                    break;
                }
                if ((_is_enable_by_button == true) && (_is_gnss_required_after_power_on == false) &&
                    (is_enable_lora_raw_rx == true) && (bsp_gpio_is_usb_charger_connect() == false) &&
                    (is_waiting_for_schedule_time == false)) {
                    _lora_init();
                    uint8_t spreading_factor = settings_get_lora_spreading_factor();
                    subghz_radio_init_rx(spreading_factor);
                    _switch_mode(SYSTEM_STATE_SHUTDOWN);
                } else {

                    _gnss_init();

                    if (settings_get_is_lorawan_mode()) {
                        if (_is_lorawan_initialized == false) {
                            lorawan_init(is_force_join_requested);
                            _is_lorawan_initialized = true;
                        }
                    }
                    _gtrace_load(&gnss_data);
                    no_fix_ts = bsp_get_ticks();
                    _switch_mode(SYSTEM_STATE_WAIT_FOR_GPS_FIX);
                }
            } break;
            case SYSTEM_STATE_WAIT_FOR_GPS_FIX: {
                bool is_switch_next_state = false;

                if (_sleep_schedule_should_defer_run(is_schedule_time_confirmed) == true) {
                    is_waiting_for_sleep_window = true;
                    _switch_mode(SYSTEM_STATE_SHUTDOWN);
                    break;
                }

                if ((bsp_gpio_is_usb_charger_connect() == false) && (is_gnss_fixed == false) &&
                    ((bsp_get_ticks() - no_fix_ts) >= NO_FIX_TIMEOUT_MS)) {
                    is_switch_next_state = true;
                }

                if ((_is_gnss_valid(&_gnss) == true) && (is_gnss_fixed == false)) {
                    is_gnss_fixed = true;
                    gnss_fix_ts = bsp_get_ticks();
                    _copy_gnss_coordinates(&gnss_data, &_gnss);
                    is_gnss_data_valid = true;
                    _rtc_sync_utc_from_gnss(&_gnss);
                    is_schedule_time_confirmed = true;
                    _is_gnss_required_after_power_on = false;
                    if (_sleep_schedule_should_defer_run(is_schedule_time_confirmed) == true) {
                        is_waiting_for_sleep_window = true;
                        _switch_mode(SYSTEM_STATE_SHUTDOWN);
                        break;
                    }
                    _wakeup_counters_inc_once(&is_wakeup_counters_incremented);
                    LOG_INFO("GNSS fixed, Time to fix: %s", _dbg_time_ms_str((uint32_t)(gnss_fix_ts - no_fix_ts)));
                }

                if ((is_gnss_fixed == true) && ((bsp_get_ticks() - gnss_fix_ts) >= FIX_DELAY_BEFORE_USE_DATA_MS)) {
                    if (_is_gnss_valid(&_gnss) == true) {
                        /* Copy fresh and more stable data*/
                        _copy_gnss_coordinates(&gnss_data, &_gnss);
                        is_gnss_data_valid = true;
                    }

                    _wakeup_counters_inc_once(&is_wakeup_counters_incremented);
                    is_switch_next_state = true;
                }

                /*Disable GNSS module when battery low, just send latest coordinates */
                if (_is_battery_voltage_low()) {
                    LOG_INFO("Battery low, disable GNSS module, just send latest data");
                    is_switch_next_state = true;
                }

                if (is_switch_next_state == true) {
                    /* Save the position that is sent next, even if the fix was lost after it was taken */
                    if ((is_gnss_data_valid == true) &&
                        (_gnss_trace_wakeup_counter_is_need_save() || (gtrace_get_record_count(&_gtrace) == 0U))) {
                        _gnss_trace_save(&_gnss_captured);
                    }
                    if ((is_online_tracking == false) && (settings_is_debug_output() == false)) {
                        LOG_INFO("GNSS goes to sleep mode");
                        bsp_gpio_gnss_wakeup_enter();
                    }
                    _switch_mode(SYSTEM_STATE_SEND_DATA);
                }
            } break;
            case SYSTEM_STATE_SEND_DATA: {
                if (_schedule_should_wait_for_confirmed_time(is_schedule_time_confirmed) == true) {
                    LOG_INFO("Schedule time is not confirmed, skip send until GNSS sync");
                    _switch_mode(SYSTEM_STATE_SHUTDOWN);
                    break;
                }
                if (_sleep_schedule_should_defer_run(is_schedule_time_confirmed) == true) {
                    is_waiting_for_sleep_window = true;
                    _switch_mode(SYSTEM_STATE_SHUTDOWN);
                    break;
                }
                _wakeup_counters_inc_once(&is_wakeup_counters_incremented);

                /* Never send without a GNSS fix: no coordinates, no packet */
                if ((is_gnss_data_valid == true) &&
                    ((_tx_wakeup_counter_is_need_send() == true) || (_is_send_required_after_power_on == true))) {
                    if ((settings_get_is_lorawan_mode() == true) && (_is_lorawan_initialized == false)) {
                        LOG_DEBUG("Reinitialize LoRaWAN before online send");
                        lorawan_init(false);
                        _is_lorawan_initialized = true;
                    }
                    _send_gnss_data(&gnss_data);
                    if (settings_get_is_lorawan_mode() == true) {
                        /* _send_gnss_data_by_lorawan() always stops the MAC. */
                        _is_lorawan_initialized = false;
                    }
                    if (_system_state != SYSTEM_STATE_SEND_DATA) {
                        break;
                    }
                } else {
                    LOG_INFO("Skip send data, counter %" PRIu32 ", Threshold %" PRIu32,
                             bsp_rtc_store_read_reg(REG_SEND_WAKEUP_COUNTER),
                             settings_get_send_data_every_n());
                }

                /* Power-on send done — from now on the sleep window rules apply */
                _is_send_required_after_power_on = false;

                if (_sleep_schedule_should_defer_run(is_schedule_time_confirmed) == true) {
                    is_waiting_for_sleep_window = true;
                    _switch_mode(SYSTEM_STATE_SHUTDOWN);
                    break;
                }
                if (is_online_tracking == true) {
                    online_tracking_send_ts = bsp_get_ticks();
                    _switch_mode(SYSTEM_STATE_ONLINE_TRACKING);
                } else {
                    _switch_mode(SYSTEM_STATE_SHUTDOWN);
                }
            } break;
            case SYSTEM_STATE_ONLINE_TRACKING: {
                if (_sleep_schedule_should_defer_run(is_schedule_time_confirmed) == true) {
                    is_waiting_for_sleep_window = true;
                    _switch_mode(SYSTEM_STATE_SHUTDOWN);
                    break;
                }

                if ((bsp_get_ticks() - online_tracking_send_ts) >= (SEC_TO_MS(settings_get_auto_wakeup_period_s()))) {
                    is_wakeup_counters_incremented = false;
                    is_gnss_data_valid = false;
                    _switch_mode(SYSTEM_STATE_WAIT_FOR_GPS_FIX);
                    no_fix_ts = bsp_get_ticks();
                }
            } break;
            case SYSTEM_STATE_SHUTDOWN: {
                if (bsp_gpio_is_usb_charger_connect() == true) {
                    _lorawan_deinit_if_initialized();
                    LOG_INFO("Switch to Charging mode");
                    if (_is_p2p_request_mode() == true) {
                        _lora_init();
                        uint8_t spreading_factor = settings_get_lora_spreading_factor();
                        subghz_radio_init_rx(spreading_factor);
                        _prepare_to_sleep(true);
                    } else {
                        _prepare_to_sleep(false);
                    }
                    _switch_mode(SYSTEM_STATE_SHUTDOWN_CHARGING);
                } else {
                    _lorawan_deinit_if_initialized();
                    _shutdown(SHUTDOWN_TYPE_AUTO_WAKEUP);
                    LOG_ERROR("If you see it, shutdown is broken");
                }
            } break;
            case SYSTEM_STATE_SHUTDOWN_CHARGING: {
                if (bsp_gpio_is_usb_charger_connect() == false) {
                    _switch_mode(_is_user_power_enabled() == true ? SYSTEM_STATE_INIT : SYSTEM_STATE_SHUTDOWN);
                    break;
                }

                uint32_t now = bsp_get_ticks();
                if ((is_waiting_for_sleep_window == true) && (_is_user_power_enabled() == true) &&
                    ((now - schedule_charge_check_ts) >= SCHEDULE_CHARGING_CHECK_PERIOD_MS)) {
                    schedule_charge_check_ts = now;
                    power_schedule_status_t schedule_status = { 0 };
                    bool is_window_open =
                        (_schedule_is_configured() == false) ||
                        ((_schedule_get_status(&schedule_status) == true) && (schedule_status.in_window == false));
                    if (is_window_open == true) {
                        LOG_INFO("Sleep window ended while charging");
                        is_waiting_for_sleep_window = false;
                        _is_gnss_required_after_power_on = true;
                        _switch_mode(SYSTEM_STATE_INIT);
                        break;
                    }
                }

                if ((is_enable_lora_raw_rx == true) && (_check_lora_rx_buff_for_wakeup_message() == true)) {
                    LOG_INFO("Valid wakeup request received while charging");
                    _set_user_power_enabled(true);
                    _is_power_off_request = false;
                    _is_enable_by_button = false;
                    _switch_mode(SYSTEM_STATE_INIT);
                    break;
                }

                /* Allow uart receive some data, anyway we will sleep all time */
                bsp_delay_ms(100);

            } break;
            case SYSTEM_STATE_TICKLE_CHARGE_MODE: {
                _tickle_charge_process();
            } break;
            default:
                LOG_ERROR("Unknown system state");
                _switch_mode(SYSTEM_STATE_SHUTDOWN);
                break;
        }

        _background_loop();

        /* Keep the default clock while USB is connected so USART1 remains at
         * its configured 115200 baud rate.  WFI still suspends the core and
         * the UART RX interrupt wakes it to process incoming CLI data. */
        bsp_lp_sleep();
    }
}

/* -------------------------------------------------------------------------- */
