
#include <ctype.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cmd_line.h"

#include <Mac/LoRaMacInterfaces.h>
#include <bsp.h>
#include <gnss_trace.h>
#include <lora_app.h>
#include <lorawan_app/lorawan_conf.h>
#include <meshtastic.h>
#if CONFIG_FEATURE_RF_TEST == 1
#    include <rf_test.h>
#endif  // CONFIG_FEATURE_RF_TEST
#include <settings/settings.h>
#include <utils.h>
#include <version.h>

/* -------------------------------------------------------------------------- */
#define CMD_RX_BUFF_SIZE (1024)

#define _IS_CHAR_DIG(ch) ((uint32_t)(ch - '0') <= 9UL)
#define _COUNT_OF(x)     ((sizeof(x) / sizeof(0 [x])) / ((size_t)(!(sizeof(x) % sizeof(0 [x])))))

#if CONFIG_FEATURE_RF_TEST == 1
#    define FIRMWARE_VERSION_SUFFIX ".RF.test" /* the lab build reports e.g. v2.1.13.RF.test */
#else
#    define FIRMWARE_VERSION_SUFFIX ""
#endif  // CONFIG_FEATURE_RF_TEST

typedef char const *(*fn_executor_t)(const char *p_data);

typedef struct {
    char *cmd;
    fn_executor_t fn;
    char *help;
} cmd_t;

/* -------------------------------------------------------------------------- */

static const char OK[] = "OK" CONSOLE_EOL;
static const char WRONG_ARGUMENT[] = "ERR Wrong argument" CONSOLE_EOL;
static const char UNKNOWN_COMMAND[] = "ERR Unknown command" CONSOLE_EOL;
static char _rx_data[CMD_RX_BUFF_SIZE];
static volatile size_t _rx_data_index = 0;
static char _previous_byte = 0;
static char const *_cmd_help(const char *p_data);

static const struct {
    char *const name;
    uint8_t id;
} REGIONS[] = {
#ifdef REGION_AS923
    { .name = "AS923", .id = LORAMAC_REGION_AS923 },
#endif  // REGION_AS923
#ifdef REGION_AU915
    { .name = "AU915", .id = LORAMAC_REGION_AU915 },
#endif  // REGION_AU915
#ifdef REGION_CN470
    { .name = "CN470", .id = LORAMAC_REGION_CN470 },
#endif  // REGION_CN470
#ifdef REGION_CN779
    { .name = "CN779", .id = LORAMAC_REGION_CN779 },
#endif  // REGION_CN779
#ifdef REGION_EU433
    { .name = "EU433", .id = LORAMAC_REGION_EU433 },
#endif  // REGION_EU433
#ifdef REGION_EU868
    { .name = "EU868", .id = LORAMAC_REGION_EU868 },
#endif  // REGION_EU868
#ifdef REGION_KR920
    { .name = "KR920", .id = LORAMAC_REGION_KR920 },
#endif  // REGION_KR920
#ifdef REGION_IN865
    { .name = "IN865", .id = LORAMAC_REGION_IN865 },
#endif  // REGION_IN865
#ifdef REGION_US915
    { .name = "US915", .id = LORAMAC_REGION_US915 },
#endif  // REGION_US915
#ifdef REGION_RU864
    { .name = "RU864", .id = LORAMAC_REGION_RU864 },
#endif  // REGION_RU864
};

/* -------------------------------------------------------------------------- */

extern gtrace_t *app_get_gtrace_context(void);

/* -------------------------------------------------------------------------- */

static const char *_get_next_sub_num_str(const char *p_string) {
    // like strtol but simpler
    // Bound by _rx_data_index (the actual received length), not sizeof(_rx_data):
    // the buffer can be completely full with no room left for a '\0' terminator.
    char const *p_move_pointer = p_string;
    while (p_move_pointer < &_rx_data[_rx_data_index]) {
        if (_IS_CHAR_DIG(*p_move_pointer) == false) {
            break;
        }

        p_move_pointer++;
    }

    while (p_move_pointer < &_rx_data[_rx_data_index]) {
        if (_IS_CHAR_DIG(*p_move_pointer)) {
            break;
        }

        p_move_pointer++;
    }

    return p_move_pointer;
}

/* -------------------------------------------------------------------------- */

static bool _parse_uint32_value(const char *p_string, uint32_t *p_out_dig) {
    uint64_t result = strtoull(p_string, NULL, 10);

    if (result <= UINT32_MAX) {
        *p_out_dig = (uint32_t)result;
        return true;
    }

    return false;
}

/* -------------------------------------------------------------------------- */

static bool _parse_int8_value(const char *p_string, int8_t *p_out_dig) {
    int64_t result = strtoll(p_string, NULL, 10);

    if ((result >= INT8_MIN) && (result <= INT8_MAX)) {
        *p_out_dig = (int8_t)result;
        return true;
    }

    return false;
}

/* -------------------------------------------------------------------------- */

static bool _parse_hh_mm(const char *p_string, uint8_t *p_hour, uint8_t *p_minute) {
    const uint8_t HOUR_MAX = 23;
    const uint8_t MINUTE_MAX = 59;

    if ((p_string == NULL) || (_IS_CHAR_DIG(*p_string) == false)) {
        return false;
    }

    char *p_end = NULL;
    long hour = strtol(p_string, &p_end, 10);

    if ((p_end == NULL) || (*p_end != ':') || (_IS_CHAR_DIG(p_end[1]) == false)) {
        return false;
    }

    long minute = strtol(&p_end[1], NULL, 10);

    if ((hour < 0) || (hour > HOUR_MAX) || (minute < 0) || (minute > MINUTE_MAX)) {
        return false;
    }

    *p_hour = (uint8_t)hour;
    *p_minute = (uint8_t)minute;

    return true;
}

/* -------------------------------------------------------------------------- */

static uint8_t _hex_to_dig(char ch) {
    if (_IS_CHAR_DIG(ch)) {
        return (uint8_t)(ch - '0');
    }

    char lower_ch = (char)tolower(ch);
    const uint8_t HEX_OFFSET = 10;
    return (uint8_t)((lower_ch - 'a') + HEX_OFFSET);
}

/* -------------------------------------------------------------------------- */

static void _hex_str_to_array(uint8_t *p_array, const char *p_string, size_t array_size) {
    const size_t NIBBLE_OFFSET = 4;
    for (size_t i = 0; i < array_size; i++) {
        size_t byte_idx = i * 2;
        p_array[i] = (uint8_t)(_hex_to_dig(p_string[byte_idx]) << NIBBLE_OFFSET) | _hex_to_dig(p_string[byte_idx + 1]);
    }
}

/* -------------------------------------------------------------------------- */

static const char *_get_next_arg(const char *p_string, size_t size) {
    bool is_spaces_detected = false;

    for (size_t i = 0; i < size; i++) {
        if ((is_spaces_detected == false) && (p_string[i] == ' ')) {
            is_spaces_detected = true;
        }

        if ((is_spaces_detected == true) && (p_string[i] != ' ')) {
            return &p_string[i];
        }
    }

    return NULL;
}

/* -------------------------------------------------------------------------- */

static void _print(const char *p_format, ...) {

    char p_string[128] = { 0 };

    va_list args;
    va_start(args, p_format);
    int str_len = vsnprintf(p_string, LOG_MAX_MESSAGE_LENGTH, p_format, args);
    size_t out_len = (str_len < 0) ? 0UL : (size_t)str_len;
    cmd_output(p_string, out_len);
    va_end(args);
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_set_id_1(const char *p_string) {
    const char *dig_str = _get_next_sub_num_str(p_string);
    dig_str = _get_next_sub_num_str(dig_str);

    if (!_IS_CHAR_DIG(*dig_str)) {
        return WRONG_ARGUMENT;
    }

    uint32_t dig = 0;
    if (_parse_uint32_value(dig_str, &dig) == false) {
        return WRONG_ARGUMENT;
    }

    settings_set_id_1(dig);

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_set_id_2(const char *p_string) {
    const char *dig_str = _get_next_sub_num_str(p_string);
    dig_str = _get_next_sub_num_str(dig_str);

    if (!_IS_CHAR_DIG(*dig_str)) {
        return WRONG_ARGUMENT;
    }

    uint32_t dig = 0;
    if (_parse_uint32_value(dig_str, &dig) == false) {
        return WRONG_ARGUMENT;
    }

    settings_set_id_2(dig);

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_set_frequency(const char *p_string) {
    const char *dig_str = _get_next_sub_num_str(p_string);

    if (!_IS_CHAR_DIG(*dig_str)) {
        return WRONG_ARGUMENT;
    }

    uint32_t dig = 0;
    if (_parse_uint32_value(dig_str, &dig) == false) {
        return WRONG_ARGUMENT;
    }

    settings_set_lora_frequency_hz(dig);

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_set_auto_wakeup_period(const char *p_string) {
    const char *dig_str = _get_next_sub_num_str(p_string);

    if (!_IS_CHAR_DIG(*dig_str)) {
        return WRONG_ARGUMENT;
    }

    uint32_t dig = 0;
    if (_parse_uint32_value(dig_str, &dig) == false) {
        return WRONG_ARGUMENT;
    }

    settings_set_auto_wakeup_period_s(dig);

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_reset(const char *p_data) {
    static const uint32_t DELAY_BEFORE_RESET_MS = 100;
    const size_t ARG_OFFSET = sizeof("reset ") - 1;
    if ((p_data != NULL) && (p_data[ARG_OFFSET] == 'b')) {
#if CONFIG_LOKO_CPPUTEST == 0
        INTER_TARGET_MAILBOX_SEND(INTER_TARGET_MAILBOX_CMD_STAY_IN_BOOTLOADER);
#endif
    } else {
        _print(OK);
        bsp_delay_ms(DELAY_BEFORE_RESET_MS);
    }

    bsp_system_reset();
    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_print(const char *p_data) {
    UNUSED(p_data);

    _print("Loko v%d.%d.%d" FIRMWARE_VERSION_SUFFIX CONSOLE_EOL, APP_VERSION_MAJOR, APP_VERSION_MINOR, APP_VERSION_PATCH);
    _print("Flavor: " GIT_BRANCH_NAME CONSOLE_EOL);
#if CONFIG_FEATURE_RF_TEST == 1
    _print("Build: RF test, lab use only" CONSOLE_EOL);
#endif  // CONFIG_FEATURE_RF_TEST
    _print("Settings:" CONSOLE_EOL);
    _print("\t.is_debug_output = %d" CONSOLE_EOL, settings_is_debug_output());
    _print("\t.id_1 = %ld" CONSOLE_EOL, settings_get_id_1());
    _print("\t.id_2 = %ld" CONSOLE_EOL, settings_get_id_2());
    _print("\t.lora_frequency_hz = %ld" CONSOLE_EOL, settings_get_lora_frequency_hz());
    _print("\t.lora_spreading_factor = %d" CONSOLE_EOL, settings_get_lora_spreading_factor());
    _print("\t.tx_power = %ld" CONSOLE_EOL, settings_get_tx_power());
    _print("\t.is_p2p_encrypted = %d" CONSOLE_EOL, settings_get_is_p2p_encrypted());
    _print("\t.is_extended_packet = %d" CONSOLE_EOL, settings_get_is_extended_packet());
#if CONFIG_FEATURE_WAKE_UP_REQUEST == 1
    _print("\t.is_request_mode = %d" CONSOLE_EOL, settings_get_is_request_mode());
#endif  // CONFIG_FEATURE_WAKE_UP_REQUEST
    _print("\t.auto_wakeup_period_s = %ld" CONSOLE_EOL, settings_get_auto_wakeup_period_s());
    _print("\t.save_trace_every_n = %ld" CONSOLE_EOL, settings_get_save_trace_every_n());
    _print("\t.send_data_every_n = %ld" CONSOLE_EOL, settings_get_send_data_every_n());
    _print("\t.gnss_mode = %d" CONSOLE_EOL, settings_get_gnss_mode());
    _print("\t.is_lorawan_mode = %d" CONSOLE_EOL, settings_get_is_lorawan_mode());
    _print("\t.is_meshtastic_mode = %d" CONSOLE_EOL, settings_get_is_meshtastic_mode());
    _print("\t.meshtastic_node_id = !%08" PRIx32 CONSOLE_EOL, meshtastic_node_id_from_uid(bsp_get_uid64()));
    _print("\t.meshtastic_frequency_hz = %" PRIu32 CONSOLE_EOL, settings_get_meshtastic_frequency_hz());
    meshtastic_modem_t const *p_modem = meshtastic_get_modem((meshtastic_preset_t)settings_get_meshtastic_preset());
    _print("\t.meshtastic_preset = %s" CONSOLE_EOL, (p_modem != NULL) ? p_modem->name : "?");
    char channel_name[SETTINGS_MESHTASTIC_CHANNEL_NAME_SIZE];
    settings_get_meshtastic_channel_name(channel_name);
    _print("\t.meshtastic_channel = %s" CONSOLE_EOL, channel_name);
    _print("\t.meshtastic_hop_limit = %d" CONSOLE_EOL, settings_get_meshtastic_hop_limit());
    uint8_t psk[SETTINGS_MESHTASTIC_PSK_MAX_SIZE];
    uint8_t psk_size = settings_get_meshtastic_psk(psk);
    if (psk_size == 1U) {
        if (psk[0] <= 1U) {
            _print("\t.meshtastic_key = %s" CONSOLE_EOL, (psk[0] == 0U) ? "none" : "default");
        } else {
            _print("\t.meshtastic_key = simple%d" CONSOLE_EOL, psk[0] - 1);
        }
    } else {
        _print("\t.meshtastic_key = %s" CONSOLE_EOL, (psk_size == 0U) ? "none" : ((psk_size == 16U) ? "aes128" : "aes256"));
    }

    uint32_t schedule_duration_min = settings_get_sleep_schedule_duration_min();
    if (schedule_duration_min > 0) {
        uint8_t schedule_hour = 0;
        uint8_t schedule_minute = 0;
        settings_get_sleep_schedule_start(&schedule_hour, &schedule_minute);
        _print("\t.sleep_schedule_start_utc = %02d:%02d" CONSOLE_EOL, schedule_hour, schedule_minute);
        uint32_t schedule_end_minute_of_day =
            (((uint32_t)schedule_hour * 60U) + schedule_minute + schedule_duration_min) % (24U * 60U);
        _print("\t.sleep_schedule_end_utc = %02" PRIu32 ":%02" PRIu32 " (sleep duration %u min)" CONSOLE_EOL,
               schedule_end_minute_of_day / 60U,
               schedule_end_minute_of_day % 60U,
               schedule_duration_min);
    } else {
        _print("\t.sleep_schedule_start_utc = --:--" CONSOLE_EOL);
        _print("\t.sleep_schedule_end_utc = --:--" CONSOLE_EOL);
    }

    for (size_t i = 0; i < _COUNT_OF(REGIONS); i++) {
        if (settings_get_lorawan_region_id() == REGIONS[i].id) {
            _print("\t.lorawan_region = %s" CONSOLE_EOL, REGIONS[i].name);
            break;
        }
    }

    uint8_t lora_dev_eui[SETTINGS_LORA_DEV_EUI_SIZE] = { 0 };
    settings_get_lora_dev_eui(lora_dev_eui);
    _print("\t.dev_eui = ");
    for (size_t i = 0; i < SETTINGS_LORA_DEV_EUI_SIZE; i++) {
        _print("%02X", lora_dev_eui[i]);
    }
    _print(CONSOLE_EOL);

    uint8_t lora_app_eui[SETTINGS_LORA_APP_EUI_SIZE] = { 0 };
    settings_get_lora_app_eui(lora_app_eui);
    _print("\t.app_eui = ");
    for (size_t i = 0; i < SETTINGS_LORA_APP_EUI_SIZE; i++) {
        _print("%02X", lora_app_eui[i]);
    }
    _print(CONSOLE_EOL);

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_erase(const char *p_data) {
    UNUSED(p_data);

    settings_reset();
    settings_save();

    bsp_flash_lorawan_nvm_erase();
    lorawan_reset_ram_backup_context();

    _cmd_reset(NULL);

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_gtrace_print(const char *p_data) {
    UNUSED(p_data);

    gtrace_t const *gtrace = app_get_gtrace_context();
    const size_t RECORD_COUNT = gtrace_get_record_count(gtrace);

    _print("Record found %u, ID1=%" PRIu32 ", ID2=%" PRIu32 CONSOLE_EOL,
           RECORD_COUNT,
           settings_get_id_1(),
           settings_get_id_2());

    for (size_t i = 0; i < RECORD_COUNT; i++) {
        gtrace_record_t record = { 0 };

        gtrace_get_record(gtrace, i, &record);

        _print("#%u %02u/%02u/%02u %02u:%02u:%02u %.7f, %.7f, %d, %u, %.2f, %u" CONSOLE_EOL,
               i,
               record.year,
               record.month,
               record.date,
               record.hours,
               record.minutes,
               record.seconds,
               record.latitude,
               record.longitude,
               record.alt,
               (uint32_t)record.speed_mps,
               (double)record.hdop / 10.0,
               gtrace_get_vbat_mv(record.vbat_offset_mv_div10));
    }

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_gtrace_erase(const char *p_data) {
    UNUSED(p_data);

    gtrace_erase_all(app_get_gtrace_context());

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_send_every(const char *p_string) {
    const char *dig_str = _get_next_sub_num_str(p_string);

    if (!_IS_CHAR_DIG(*dig_str)) {
        return WRONG_ARGUMENT;
    }

    uint32_t dig = 0;
    if (_parse_uint32_value(dig_str, &dig) == false) {
        return WRONG_ARGUMENT;
    }

    settings_set_send_data_every_n(dig);

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_gtrace_every(const char *p_string) {
    const char *dig_str = _get_next_sub_num_str(p_string);

    if (!_IS_CHAR_DIG(*dig_str)) {
        return WRONG_ARGUMENT;
    }

    uint32_t dig = 0;
    if (_parse_uint32_value(dig_str, &dig) == false) {
        return WRONG_ARGUMENT;
    }

    settings_set_save_trace_every_n(dig);

    return NULL;
}

/* -------------------------------------------------------------------------- */

/* P2P, LoRaWAN and Meshtastic are exclusive radio modes: enabling one disables the other */
static char const *_cmd_enable_radio_mode(const char *p_string, bool is_meshtastic) {
    const char *dig_str = _get_next_sub_num_str(p_string);

    if (!_IS_CHAR_DIG(*dig_str)) {
        return WRONG_ARGUMENT;
    }

    uint32_t dig = 0;
    if (_parse_uint32_value(dig_str, &dig) == false) {
        return WRONG_ARGUMENT;
    }

    if (dig > 1) {
        return WRONG_ARGUMENT;
    }

    if (is_meshtastic == true) {
        if (dig == 1) {
            settings_set_lorawan_mode(false);
        }
        settings_set_meshtastic_mode((bool)dig);
    } else {
        if (dig == 1) {
            settings_set_meshtastic_mode(false);
        }
        settings_set_lorawan_mode((bool)dig);
    }

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_enable_lorawan(const char *p_string) {
    return _cmd_enable_radio_mode(p_string, false);
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_enable_meshtastic(const char *p_string) {
    return _cmd_enable_radio_mode(p_string, true);
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_set_mesh_frequency(const char *p_string) {
    const char *dig_str = _get_next_sub_num_str(p_string);

    if (!_IS_CHAR_DIG(*dig_str)) {
        return WRONG_ARGUMENT;
    }

    uint32_t dig = 0;
    if (_parse_uint32_value(dig_str, &dig) == false) {
        return WRONG_ARGUMENT;
    }

    settings_set_meshtastic_frequency_hz(dig);

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_set_mesh_preset(const char *p_string) {
    const char *arg1 = _get_next_arg(p_string, 128);
    const char *name_str = _get_next_arg(arg1, 128);

    if (name_str == NULL) {
        return WRONG_ARGUMENT;
    }

    if (name_str[0] == '?') {
        _print("Available presets:" CONSOLE_EOL);
        for (size_t i = 0; i < (size_t)MESHTASTIC_PRESET_COUNT; i++) {
            _print("%s" CONSOLE_EOL, meshtastic_get_modem((meshtastic_preset_t)i)->name);
        }
        return NULL;
    }

    meshtastic_preset_t preset = MESHTASTIC_PRESET_LONG_FAST;
    if (meshtastic_find_preset(name_str, &preset) == false) {
        return WRONG_ARGUMENT;
    }

    settings_set_meshtastic_preset((uint8_t)preset);

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_set_mesh_hops(const char *p_string) {
    const char *dig_str = _get_next_sub_num_str(p_string);

    if (!_IS_CHAR_DIG(*dig_str)) {
        return WRONG_ARGUMENT;
    }

    uint32_t dig = 0;
    if ((_parse_uint32_value(dig_str, &dig) == false) || (dig > MESHTASTIC_HOP_LIMIT_MAX)) {
        return WRONG_ARGUMENT;
    }

    settings_set_meshtastic_hop_limit((uint8_t)dig);

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_set_mesh_key(const char *p_string) {
    const char *arg1_set_param_name = _get_next_arg(p_string, 128);
    const char *dig_str = _get_next_arg(arg1_set_param_name, 128);

    if (dig_str == NULL) {
        return WRONG_ARGUMENT;
    }

    size_t str_len = 0;
    while ((str_len <= (2U * SETTINGS_MESHTASTIC_PSK_MAX_SIZE)) && (isxdigit((uint8_t)dig_str[str_len]) != false)) {
        str_len++;
    }

    /* 1 byte - key index (00 - no encryption, 01 - default key), 16 bytes - AES-128, 32 bytes - AES-256 */
    const size_t key_size = str_len / 2U;
    if ((dig_str[str_len] != '\x00') || ((str_len % 2U) != 0U) ||
        ((key_size != 1U) && (key_size != 16U) && (key_size != SETTINGS_MESHTASTIC_PSK_MAX_SIZE))) {
        return WRONG_ARGUMENT;
    }

    uint8_t psk[SETTINGS_MESHTASTIC_PSK_MAX_SIZE] = { 0 };
    _hex_str_to_array(psk, dig_str, key_size);
    settings_set_meshtastic_psk(psk, (uint8_t)key_size);

    return NULL;
}

/* -------------------------------------------------------------------------- */

/* Case sensitive: Meshtastic derives the channel hash from the exact name */
static char const *_cmd_set_mesh_channel(const char *p_string) {
    const char *arg1 = _get_next_arg(p_string, 128);
    const char *name_str = _get_next_arg(arg1, 128);

    if (name_str == NULL) {
        /* No name: use the preset name, as Meshtastic does */
        settings_set_meshtastic_channel_name("");
        return NULL;
    }

    size_t name_len = 0;
    while (name_str[name_len] != '\x00') {
        /* printable ASCII without spaces */
        if ((name_str[name_len] <= ' ') || (name_str[name_len] > '~')) {
            return WRONG_ARGUMENT;
        }
        name_len++;
    }

    if (name_len > MESHTASTIC_CHANNEL_NAME_MAX_LEN) {
        return WRONG_ARGUMENT;
    }

    settings_set_meshtastic_channel_name(name_str);

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_enable_p2p_enc(const char *p_string) {
    const char *arg1 = _get_next_arg(p_string, 128);
    const char *dig_str = _get_next_arg(arg1, 128);

    if (dig_str == NULL) {
        return WRONG_ARGUMENT;
    }

    if (!_IS_CHAR_DIG(*dig_str)) {
        return WRONG_ARGUMENT;
    }

    uint32_t dig = 0;
    if (_parse_uint32_value(dig_str, &dig) == false) {
        return WRONG_ARGUMENT;
    }

    if (dig > 1) {
        return WRONG_ARGUMENT;
    }

    settings_set_p2p_encrypted((bool)dig);

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_set_dev_eui(const char *p_string) {
    const char *arg1_set_param_name = _get_next_arg(p_string, 128);
    const char *dig_str = _get_next_arg(arg1_set_param_name, 128);

    if (dig_str == NULL) {
        return WRONG_ARGUMENT;
    }

    const size_t EXPECTED_STR_LEN = 2 * SETTINGS_LORA_DEV_EUI_SIZE;
    for (size_t i = 0; i < EXPECTED_STR_LEN; i++) {
        if (isxdigit((uint8_t)dig_str[i]) == false) {
            return WRONG_ARGUMENT;
        }
    }

    if (dig_str[EXPECTED_STR_LEN] != '\x00') {
        return WRONG_ARGUMENT;
    }

    bool is_lorawan_en = settings_get_is_lorawan_mode();
    if (is_lorawan_en == true) {
        lorawan_deinit();
    }

    uint8_t lora_dev_eui[SETTINGS_LORA_DEV_EUI_SIZE] = { 0 };
    _hex_str_to_array(lora_dev_eui, dig_str, SETTINGS_LORA_DEV_EUI_SIZE);
    settings_set_lora_dev_eui(lora_dev_eui);
    bsp_flash_lorawan_nvm_erase();
    lorawan_reset_ram_backup_context();

    if (is_lorawan_en == true) {
        lorawan_init(true);
    }
    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_set_app_eui(const char *p_string) {
    const char *arg1_set_param_name = _get_next_arg(p_string, 128);
    const char *dig_str = _get_next_arg(arg1_set_param_name, 128);

    if (dig_str == NULL) {
        return WRONG_ARGUMENT;
    }

    const size_t EXPECTED_STR_LEN = 2 * SETTINGS_LORA_APP_EUI_SIZE;
    for (size_t i = 0; i < EXPECTED_STR_LEN; i++) {
        if (isxdigit((uint8_t)dig_str[i]) == false) {
            return WRONG_ARGUMENT;
        }
    }

    if (dig_str[EXPECTED_STR_LEN] != '\x00') {
        return WRONG_ARGUMENT;
    }

    bool is_lorawan_en = settings_get_is_lorawan_mode();
    if (is_lorawan_en == true) {
        lorawan_deinit();
    }

    uint8_t lora_app_eui[SETTINGS_LORA_APP_EUI_SIZE] = { 0 };
    _hex_str_to_array(lora_app_eui, dig_str, SETTINGS_LORA_APP_EUI_SIZE);
    settings_set_lora_app_eui(lora_app_eui);
    bsp_flash_lorawan_nvm_erase();
    lorawan_reset_ram_backup_context();

    if (is_lorawan_en == true) {
        lorawan_init(true);
    }
    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_set_app_key(const char *p_string) {

    const char *arg1_set_param_name = _get_next_arg(p_string, 128);
    const char *dig_str = _get_next_arg(arg1_set_param_name, 128);

    if (dig_str == NULL) {
        return WRONG_ARGUMENT;
    }

    const size_t EXPECTED_STR_LEN = 2 * SETTINGS_LORA_APP_KEY_SIZE;
    for (size_t i = 0; i < EXPECTED_STR_LEN; i++) {
        if (isxdigit((uint8_t)dig_str[i]) == false) {
            return WRONG_ARGUMENT;
        }
    }

    if (dig_str[EXPECTED_STR_LEN] != '\x00') {
        return WRONG_ARGUMENT;
    }

    bool is_lorawan_en = settings_get_is_lorawan_mode();
    if (is_lorawan_en == true) {
        lorawan_deinit();
    }

    uint8_t lora_app_key[SETTINGS_LORA_APP_KEY_SIZE] = { 0 };
    _hex_str_to_array(lora_app_key, dig_str, SETTINGS_LORA_APP_KEY_SIZE);
    settings_set_lora_app_key(lora_app_key);
    bsp_flash_lorawan_nvm_erase();
    lorawan_reset_ram_backup_context();

    if (is_lorawan_en == true) {
        lorawan_init(true);
    }

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_set_region(const char *p_string) {
    const size_t MAX_REGION_STR_LEN = 5;
    const size_t MAX_EXPECTED_REG_LEN = 16;

    const char *arg1 = _get_next_arg(p_string, MAX_REGION_STR_LEN);
    if (arg1 == NULL) {
        return WRONG_ARGUMENT;
    }
    arg1 = _get_next_arg(arg1, MAX_EXPECTED_REG_LEN);
    if (arg1 == NULL) {
        return WRONG_ARGUMENT;
    }

    if (arg1[0] == '?') {
        _print("Available regions:" CONSOLE_EOL);
        for (size_t i = 0; i < _COUNT_OF(REGIONS); i++) {
            _print("%s" CONSOLE_EOL, REGIONS[i].name);
        }
        return NULL;
    }

    for (size_t i = 0; i < _COUNT_OF(REGIONS); i++) {
        if (strncasecmp(arg1, REGIONS[i].name, MAX_REGION_STR_LEN) == 0) {
            settings_set_lorawan_region_id(REGIONS[i].id);
            bsp_flash_lorawan_nvm_erase();
            lorawan_reset_ram_backup_context();
            return NULL;
        }
    }

    return WRONG_ARGUMENT;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_set_p2p_key(const char *p_string) {

    const char *arg1_set_param_name = _get_next_arg(p_string, 128);
    const char *dig_str = _get_next_arg(arg1_set_param_name, 128);

    if (dig_str == NULL) {
        return WRONG_ARGUMENT;
    }
    const size_t EXPECTED_STR_LEN = 2 * SETTINGS_P2P_KEY_SIZE;
    for (size_t i = 0; i < EXPECTED_STR_LEN; i++) {
        if (isxdigit((uint8_t)dig_str[i]) == false) {
            return WRONG_ARGUMENT;
        }
    }

    if (dig_str[EXPECTED_STR_LEN] != '\x00') {
        return WRONG_ARGUMENT;
    }

    uint8_t p2p_key[SETTINGS_P2P_KEY_SIZE] = { 0 };
    _hex_str_to_array(p2p_key, dig_str, SETTINGS_P2P_KEY_SIZE);
    settings_set_p2p_key(p2p_key);

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_set_debug_output(const char *p_string) {
    const char *dig_str = _get_next_sub_num_str(p_string);

    if (!_IS_CHAR_DIG(*dig_str)) {
        return WRONG_ARGUMENT;
    }

    uint32_t dig = 0;
    if (_parse_uint32_value(dig_str, &dig) == false) {
        return WRONG_ARGUMENT;
    }

    settings_set_debug_output(dig == 0 ? false : true);

    log_set_output_mask(dig == 0 ? LOG_MASK_OFF : LOG_MASK_ALL);

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_set_extended_packet(const char *p_string) {
    const char *dig_str = _get_next_sub_num_str(p_string);

    if (!_IS_CHAR_DIG(*dig_str)) {
        return WRONG_ARGUMENT;
    }

    uint32_t dig = 0;
    if (_parse_uint32_value(dig_str, &dig) == false) {
        return WRONG_ARGUMENT;
    }

    settings_set_extended_packet(dig == 0 ? false : true);

    return NULL;
}

/* -------------------------------------------------------------------------- */

#if CONFIG_FEATURE_WAKE_UP_REQUEST == 1

static char const *_cmd_set_request_mode(const char *p_string) {
    const char *dig_str = _get_next_sub_num_str(p_string);

    if (!_IS_CHAR_DIG(*dig_str)) {
        return WRONG_ARGUMENT;
    }

    uint32_t dig = 0;
    if (_parse_uint32_value(dig_str, &dig) == false) {
        return WRONG_ARGUMENT;
    }

    settings_set_request_mode(dig == 0 ? false : true);

    return NULL;
}
#endif  // CONFIG_FEATURE_WAKE_UP_REQUEST

/* -------------------------------------------------------------------------- */

static char const *_cmd_set_gnss_mode(const char *p_string) {
    const char *dig_str = _get_next_sub_num_str(p_string);

    if (!_IS_CHAR_DIG(*dig_str)) {
        return WRONG_ARGUMENT;
    }

    uint32_t dig = 0;
    if (_parse_uint32_value(dig_str, &dig) == false) {
        return WRONG_ARGUMENT;
    }

    if (dig >= SETTINGS_GNSS_MODE_COUNT) {
        return WRONG_ARGUMENT;
    }

    settings_set_gnss_mode((settings_gnss_mode_t)dig);

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_set_tx_power(const char *p_string) {

    const char *dig_str = _get_next_sub_num_str(p_string);

    if (!_IS_CHAR_DIG(*dig_str)) {
        return WRONG_ARGUMENT;
    }

    /* move to space or minus to consider minus */
    dig_str--;

    int8_t dig = 0;
    if (_parse_int8_value(dig_str, &dig) == false) {
        return WRONG_ARGUMENT;
    }

    settings_set_tx_power(dig);

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_set_lora_spreading_factor(const char *string) {
    const char *arg1 = _get_next_arg(string, 128);
    const char *dig_str = _get_next_arg(arg1, 128);

    if ((dig_str == NULL) || (_IS_CHAR_DIG(*dig_str) == false)) {
        return WRONG_ARGUMENT;
    }

    for (const char *ch = dig_str; *ch != '\x00'; ch++) {
        if (_IS_CHAR_DIG(*ch) == false) {
            return WRONG_ARGUMENT;
        }
    }

    uint32_t dig = 0;
    if (_parse_uint32_value(dig_str, &dig) == false) {
        return WRONG_ARGUMENT;
    }

    if ((dig < SETTINGS_LORA_SPREADING_FACTOR_MIN) || (dig > SETTINGS_LORA_SPREADING_FACTOR_MAX)) {
        return WRONG_ARGUMENT;
    }

    settings_set_lora_spreading_factor((uint8_t)dig);

    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_sleep_set(const char *p_string) {
    const size_t MAX_ARG_SCAN = 128;
    const uint32_t MINUTES_PER_DAY = 24U * 60U;

    const char *arg = _get_next_arg(p_string, MAX_ARG_SCAN); /* skip "sleep" */
    const char *time_str = _get_next_arg(arg, MAX_ARG_SCAN); /* skip "set" -> start HH:MM */

    if ((time_str != NULL) && (strncmp(time_str, "off", 3) == 0) && ((time_str[3] == '\0') || (time_str[3] == ' '))) {
        if (_get_next_arg(time_str, MAX_ARG_SCAN) != NULL) {
            return WRONG_ARGUMENT;
        }

        settings_set_sleep_schedule_duration_min(0);
        return NULL;
    }

    uint8_t start_hour = 0;
    uint8_t start_minute = 0;
    if (_parse_hh_mm(time_str, &start_hour, &start_minute) == false) {
        return WRONG_ARGUMENT;
    }

    const char *end_time_str = _get_next_arg(time_str, MAX_ARG_SCAN);
    uint8_t end_hour = 0;
    uint8_t end_minute = 0;
    if (_parse_hh_mm(end_time_str, &end_hour, &end_minute) == false) {
        return WRONG_ARGUMENT;
    }

    /* The end time may be on the following day. */
    if (_get_next_arg(end_time_str, MAX_ARG_SCAN) != NULL) {
        return WRONG_ARGUMENT;
    }

    uint32_t start_minute_of_day = ((uint32_t)start_hour * 60U) + start_minute;
    uint32_t end_minute_of_day = ((uint32_t)end_hour * 60U) + end_minute;
    uint32_t duration_min = (end_minute_of_day + MINUTES_PER_DAY - start_minute_of_day) % MINUTES_PER_DAY;
    if (duration_min == 0U) {
        return WRONG_ARGUMENT;
    }

    settings_set_sleep_schedule_start(start_hour, start_minute);
    settings_set_sleep_schedule_duration_min((uint16_t)duration_min);
    return NULL;
}

/* -------------------------------------------------------------------------- */
#if CONFIG_FEATURE_RF_TEST == 1

static const char RF_BUSY[] = "ERR Transmitting, send rf stop first" CONSOLE_EOL;
static const char RF_NOT_READY[] = "ERR RF test not running" CONSOLE_EOL;

/* -------------------------------------------------------------------------- */

static char const *_rf_result(rf_test_result_t result) {
    switch (result) {
        case RF_TEST_OK:
            return NULL;
        case RF_TEST_ERR_BUSY:
            return RF_BUSY;
        case RF_TEST_ERR_NOT_READY:
            return RF_NOT_READY;
        case RF_TEST_ERR_RANGE:
        default:
            return WRONG_ARGUMENT;
    }
}

/* -------------------------------------------------------------------------- */

/* "rf <name> <value>": the value token, or NULL */
static const char *_rf_arg(const char *p_string) {
    const char *p_name = _get_next_arg(p_string, 128);
    return (p_name == NULL) ? NULL : _get_next_arg(p_name, 128);
}

/* -------------------------------------------------------------------------- */

static bool _parse_uint32_token(const char *p_token, uint32_t *p_value) {
    if ((p_token == NULL) || (_IS_CHAR_DIG(*p_token) == false)) {
        return false;
    }

    char *p_end = NULL;
    unsigned long long value = strtoull(p_token, &p_end, 10);
    if ((*p_end != '\x00') || (value > UINT32_MAX)) {
        return false;
    }

    *p_value = (uint32_t)value;
    return true;
}

/* -------------------------------------------------------------------------- */

static bool _parse_int32_token(const char *p_token, int32_t *p_value) {
    if (p_token == NULL) {
        return false;
    }

    const char *p_digits = (*p_token == '-') ? &p_token[1] : p_token;
    if (_IS_CHAR_DIG(*p_digits) == false) {
        return false;
    }

    char *p_end = NULL;
    long long value = strtoll(p_token, &p_end, 10);
    if ((*p_end != '\x00') || (value < INT32_MIN) || (value > INT32_MAX)) {
        return false;
    }

    *p_value = (int32_t)value;
    return true;
}

/* -------------------------------------------------------------------------- */

/* MHz with up to 6 decimals ("868.1", "915") or Hz ("868100000"), without floating point */
static bool _parse_frequency_hz(const char *p_token, uint32_t *p_hz) {
    const uint64_t HZ_PER_MHZ = 1000000U;
    const uint64_t MHZ_INTEGER_MAX = 1000U; /* larger whole numbers are Hz */

    if ((p_token == NULL) || (_IS_CHAR_DIG(*p_token) == false)) {
        return false;
    }

    const char *p_char = p_token;
    uint64_t integer = 0;
    while (_IS_CHAR_DIG(*p_char)) {
        integer = (integer * 10U) + (uint64_t)(*p_char - '0');
        if (integer > UINT32_MAX) {
            return false;
        }
        p_char++;
    }

    bool is_mhz = (integer <= MHZ_INTEGER_MAX);
    uint64_t fraction_hz = 0;
    if (*p_char == '.') {
        p_char++;
        if ((is_mhz == false) || (_IS_CHAR_DIG(*p_char) == false)) {
            return false;
        }

        uint64_t digit_hz = HZ_PER_MHZ;
        while (_IS_CHAR_DIG(*p_char)) {
            if (digit_hz == 1U) {
                return false; /* finer than 1 Hz */
            }
            digit_hz /= 10U;
            fraction_hz += digit_hz * (uint64_t)(*p_char - '0');
            p_char++;
        }
    }

    if (*p_char != '\x00') {
        return false;
    }

    *p_hz = (uint32_t)(is_mhz ? ((integer * HZ_PER_MHZ) + fraction_hz) : integer);
    return true;
}

/* -------------------------------------------------------------------------- */

static char const *_rf_set_uint(const char *p_string, rf_test_result_t (*p_setter)(uint32_t)) {
    uint32_t value = 0;
    if (_parse_uint32_token(_rf_arg(p_string), &value) == false) {
        return WRONG_ARGUMENT;
    }
    return _rf_result(p_setter(value));
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_rf_freq(const char *p_string) {
    uint32_t frequency_hz = 0;
    if (_parse_frequency_hz(_rf_arg(p_string), &frequency_hz) == false) {
        return WRONG_ARGUMENT;
    }
    return _rf_result(rf_test_set_frequency_hz(frequency_hz));
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_rf_power(const char *p_string) {
    int32_t power_dbm = 0;
    if (_parse_int32_token(_rf_arg(p_string), &power_dbm) == false) {
        return WRONG_ARGUMENT;
    }
    return _rf_result(rf_test_set_power_dbm(power_dbm));
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_rf_sf(const char *p_string) {
    return _rf_set_uint(p_string, rf_test_set_spreading_factor);
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_rf_bw(const char *p_string) {
    return _rf_set_uint(p_string, rf_test_set_bandwidth_khz);
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_rf_cr(const char *p_string) {
    return _rf_set_uint(p_string, rf_test_set_coding_rate);
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_rf_preamble(const char *p_string) {
    return _rf_set_uint(p_string, rf_test_set_preamble_len);
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_rf_length(const char *p_string) {
    return _rf_set_uint(p_string, rf_test_set_payload_len);
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_rf_interval(const char *p_string) {
    return _rf_set_uint(p_string, rf_test_set_interval_ms);
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_rf_tx(const char *p_string) {
    const char *p_count = _rf_arg(p_string);
    uint32_t count = 0; /* no count: until stopped */
    if ((p_count != NULL) && (_parse_uint32_token(p_count, &count) == false)) {
        return WRONG_ARGUMENT;
    }
    return _rf_result(rf_test_start_packets(count));
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_rf_cont(const char *p_string) {
    UNUSED(p_string);
    return _rf_result(rf_test_start_continuous());
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_rf_cw(const char *p_string) {
    UNUSED(p_string);
    return _rf_result(rf_test_start_cw());
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_rf_stop(const char *p_string) {
    UNUSED(p_string);
    rf_test_stop();
    return NULL;
}

/* -------------------------------------------------------------------------- */

static char const *_cmd_rf_status(const char *p_string) {
    UNUSED(p_string);
    static char const *const MODE_NAMES[] = {
        [RF_TEST_MODE_IDLE] = "idle",
        [RF_TEST_MODE_PACKETS] = "packets",
        [RF_TEST_MODE_CONTINUOUS] = "continuous",
        [RF_TEST_MODE_CW] = "cw",
    };
    rf_test_config_t const *p_config = rf_test_get_config();
    rf_test_status_t const *p_status = rf_test_get_status();

    _print("RF test:" CONSOLE_EOL);
    _print("\t.mode = %s" CONSOLE_EOL, MODE_NAMES[p_status->mode]);
    _print("\t.frequency_hz = %" PRIu32 CONSOLE_EOL, p_config->frequency_hz);
    _print("\t.power_dbm = %d" CONSOLE_EOL, p_config->power_dbm);
    _print("\t.spreading_factor = %d" CONSOLE_EOL, p_config->spreading_factor);
    _print("\t.bandwidth_khz = %d" CONSOLE_EOL, p_config->bandwidth_khz);
    _print("\t.coding_rate = 4/%d" CONSOLE_EOL, p_config->coding_rate);
    _print("\t.preamble_symbols = %d" CONSOLE_EOL, p_config->preamble_len);
    _print("\t.payload_bytes = %d" CONSOLE_EOL, p_config->payload_len);
    _print("\t.interval_ms = %" PRIu32 CONSOLE_EOL, p_config->interval_ms);
    _print("\t.time_on_air_ms = %" PRIu32 CONSOLE_EOL, rf_test_get_time_on_air_ms());
    _print("\t.packets_requested = %" PRIu32 CONSOLE_EOL, p_status->packets_requested);
    _print("\t.packets_sent = %" PRIu32 CONSOLE_EOL, p_status->packets_sent);
    _print("\t.packets_failed = %" PRIu32 CONSOLE_EOL, p_status->packets_failed);
    return NULL;
}

#endif  // CONFIG_FEATURE_RF_TEST

/* -------------------------------------------------------------------------- */
// clang-format off
static cmd_t _cmd_list[] = {
    { "help",                _cmd_help,                     NULL                                                                                   },
    { "reset",               _cmd_reset,                    "Reset MCU"                                                                            },
    { "info",                _cmd_print,                    "Print settings"                                                                       },
    { "erase",               _cmd_erase,                    "Erase settings"                                                                       },
    { "set id1",             _cmd_set_id_1,                 "Ex:set id1 123"                                                                       },
    { "set id2",             _cmd_set_id_2,                 "Ex:set id2 456"                                                                       },
    { "set freq",            _cmd_set_frequency,            "Frequency in HZ, Ex:set freq 866000000"                                               },
    { "wakeup period",       _cmd_set_auto_wakeup_period,   "Auto wake-up period in seconds, Ex:wakeup period 60"                                  },
    { "send every",          _cmd_send_every,               "Set wakeup count before send data.  0: disabled. Ex:send every 10"                    },
    { "gtrace every",        _cmd_gtrace_every,             "Set wakeup count before write GNSS trace. 0: disabled. Ex:gtrace every 10"            },
    { "gtrace print",        _cmd_gtrace_print,             "Show all gnss traces"                                                                 },
    { "gtrace erase",        _cmd_gtrace_erase,             "Erase all gnss records"                                                               },
    { "enable lorawan mode", _cmd_enable_lorawan,           "Enable or disable LoRaWAN mode. Ex:enable lorawan mode 1"                             },
    { "set dev-eui",         _cmd_set_dev_eui,              "Set end-device IEEE EUI. Ex:set dev-eui 0123456789ABCDEF"                             },
    { "set app-eui",         _cmd_set_app_eui,              "Set App/Join server IEEE EUI. Ex:set app-eui 0123456789ABCDEF"                        },
    { "set app-key",         _cmd_set_app_key,              "Set Application root key LoRaWAN key. Ex:set app-key 0123456789ABCDEF0123456789ABCDEF"},
    { "set region",          _cmd_set_region,               "Set LoRaWAN Active Region, use \"set region ?\" to print avalble regions"             },
    { "p2p encryption",      _cmd_enable_p2p_enc,           "Enable or disable p2p encryption. Ex:p2p encryption 1"                                },
    { "set p2p-key",         _cmd_set_p2p_key,              "Set Point to Point 32bit encryption key. Ex:set p2p-key 0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF"},
    { "debug",               _cmd_set_debug_output,         "Enable debug output, Ex:debug 1"                                                      },
    { "extended",            _cmd_set_extended_packet,      "Enable extended packet Ex:extended 1"                                                 },
#if CONFIG_FEATURE_WAKE_UP_REQUEST == 1
    { "request mode",        _cmd_set_request_mode,         "Enable request mode Ex:request mode 1"                                                },
#endif // CONFIG_FEATURE_WAKE_UP_REQUEST
    { "set gnss mode",       _cmd_set_gnss_mode,            "Set navigation mode, allowed: 0-normal, 1-fitness, 2-aviation, 3-balloon, 4-stationary. Ex: set gnss mode 1"},
    { "set tx",              _cmd_set_tx_power,             "Set lora TX power. Ex: set tx 10"                                                     },
    { "set sf",              _cmd_set_lora_spreading_factor,"Set lora spreading factor, allowed: 7..12. Ex: set sf 12"                             },
    { "sleep set",           _cmd_sleep_set,                "Set daily sleep window start/end (UTC), or off. Ex: sleep set 22:00 07:30"            },
    { "enable meshtastic mode", _cmd_enable_meshtastic,     "Ex:enable meshtastic mode 1"                                                          },
    { "set mesh-freq",       _cmd_set_mesh_frequency,       "Hz, Ex:set mesh-freq 869525000"                                                       },
    { "set mesh-preset",     _cmd_set_mesh_preset,          "? to list, Ex:set mesh-preset LongFast"                                               },
    { "set mesh-hops",       _cmd_set_mesh_hops,            "0..7, Ex:set mesh-hops 3"                                                             },
    { "set mesh-key",        _cmd_set_mesh_key,             "01 default, 00 none, or 32/64 hex chars"                                              },
    { "set mesh-channel",    _cmd_set_mesh_channel,         "Empty for the preset name, Ex:set mesh-channel LongFast"                              },
#if CONFIG_FEATURE_RF_TEST == 1
    { "rf freq",             _cmd_rf_freq,                  "MHz or Hz, Ex:rf freq 868.1"                                                          },
    { "rf power",            _cmd_rf_power,                 "dBm -9..22, Ex:rf power 14"                                                           },
    { "rf sf",               _cmd_rf_sf,                    "Spreading factor 5..12, Ex:rf sf 12"                                                  },
    { "rf bw",               _cmd_rf_bw,                    "Bandwidth kHz 125, 250 or 500, Ex:rf bw 125"                                          },
    { "rf cr",               _cmd_rf_cr,                    "Coding rate 5..8 for 4/5..4/8, Ex:rf cr 5"                                            },
    { "rf preamble",         _cmd_rf_preamble,              "Preamble symbols 6..65535, Ex:rf preamble 8"                                          },
    { "rf length",           _cmd_rf_length,                "Payload bytes 1..255, Ex:rf length 25"                                                },
    { "rf interval",         _cmd_rf_interval,              "ms from packet start to packet start, 0 back to back, Ex:rf interval 1000"            },
    { "rf tx",               _cmd_rf_tx,                    "Send packets, no count until stopped, Ex:rf tx 100"                                   },
    { "rf cont",             _cmd_rf_cont,                  "Continuous modulated transmission until stopped"                                      },
    { "rf cw",               _cmd_rf_cw,                    "Unmodulated carrier until stopped"                                                    },
    { "rf stop",             _cmd_rf_stop,                  "Stop transmitting, radio idle"                                                        },
    { "rf status",           _cmd_rf_status,                "Show RF test settings and counters"                                                   },
#endif // CONFIG_FEATURE_RF_TEST
};
// clang-format on

/* -------------------------------------------------------------------------- */

static char const *_cmd_help(const char *p_data) {
    UNUSED(p_data);

    _print("Command list:" CONSOLE_EOL);

    for (size_t i = 0; i < _COUNT_OF(_cmd_list); i++) {
        _print("    ");
        _print(_cmd_list[i].cmd);

        if (_cmd_list[i].help != NULL) {
            _print(" - ");
            _print(_cmd_list[i].help);
        }

        _print("" CONSOLE_EOL);
    }

    return NULL;
}

/* -------------------------------------------------------------------------- */

void cmd_line_receive(uint8_t byte) {

    /* stm32 bootloader entry workaround */
    static const char BOOTLOADER_ENTRY_BYTE = 0x7F;
    static const uint32_t BOOTLOADER_RE_SEND_TIMEOUT_MS = 20;
    if ((byte == BOOTLOADER_ENTRY_BYTE) && (_previous_byte == BOOTLOADER_ENTRY_BYTE)) {
        _rx_data_index = 0;
        static const uint8_t ACK_BYTE = 0x79;
        bsp_uart_debug_write(&ACK_BYTE, sizeof(ACK_BYTE));
        bsp_delay_ms(BOOTLOADER_RE_SEND_TIMEOUT_MS);
        _cmd_reset("reset bootloader");
        return;
    }
    _previous_byte = (char)byte;

    if ((byte == '\n') || (byte == '\r')) {

        if (_rx_data_index == 0) {
            /* just ignore empty lines */
            return;
        }

        char const *ret = UNKNOWN_COMMAND;

        if (_rx_data_index > 0) {
            for (size_t i = 0; i < _COUNT_OF(_cmd_list); i++) {
                if (strncasecmp(_cmd_list[i].cmd, _rx_data, strlen(_cmd_list[i].cmd)) == 0) {
                    /* Only the channel name keeps its case: Meshtastic hashes the exact name */
                    if (_cmd_list[i].fn != _cmd_set_mesh_channel) {
                        for (size_t ch = 0; ch < _rx_data_index; ch++) {
                            _rx_data[ch] = (char)tolower((uint8_t)_rx_data[ch]);
                        }
                    }
                    ret = _cmd_list[i].fn(_rx_data);

                    if (ret == NULL /*&& _is_echo_en*/) {
                        _print(OK);
                    }

                    break;
                }
            }

            _rx_data_index = 0;
            memset(_rx_data, 0, sizeof(_rx_data));
        }

        if (ret != NULL) {
            _print(ret);
        }

        return;
    }

    if (_rx_data_index >= sizeof(_rx_data) - 1) {
        _rx_data_index = 0;
        memset(_rx_data, 0, sizeof(_rx_data));

        return;
    }

    static const char BACKSPACE_BYTE = 0x08;
    if (byte == BACKSPACE_BYTE) {
        if (_rx_data_index > 0) {
            _rx_data[_rx_data_index] = 0;
            _rx_data_index--;
        }

        return;
    }

    /* Stored as typed: lowercased before dispatch, unless the command is case sensitive */
    _rx_data[_rx_data_index] = (char)byte;
    _rx_data_index++;
}

/* -------------------------------------------------------------------------- */

void cmd_output(char const *p_string, size_t len) {
    bsp_uart_debug_write((const uint8_t *)p_string, len);
}

/* -------------------------------------------------------------------------- */
