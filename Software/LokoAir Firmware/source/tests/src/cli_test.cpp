#include "CppUTest/TestHarness.h"
#include <string.h>

#include "cmd_line.h"
#include <bsp.h>
#include <gnss_trace.h>
#include <lorawan_app/lorawan_conf.h>
#include <meshtastic.h>
#include <rf_test.h>
#include <settings.h>
#include <spy/settings_io.hpp>

extern "C" {
extern gtrace_t *app_get_gtrace_context(void);
}

TEST_GROUP(cli_test) {
    char rx_buffer[1024 * 10];
    size_t buffer_size = 0;

    void setup() override {
        settings_setup_io();
        settings_init(settings_get_io());
        cmd_line_receive('\n');
    }

    void teardown() override {
        //
    }

    void _cli_send(const char p_cmd[]) {
        bsp_uart_debug_drop_buffer();

        while (*p_cmd != 0) {
            cmd_line_receive((uint8_t)(*p_cmd));
            p_cmd++;
        }
        memset(rx_buffer, 0, sizeof(rx_buffer));
        buffer_size = bsp_uart_debug_get_buffer(rx_buffer, sizeof(rx_buffer));
    }
};

TEST(cli_test, wrong_cmd) {
    _cli_send("\r");
    CHECK_EQUAL(0, buffer_size);

    _cli_send("s\r");
    STRCMP_EQUAL("ERR Unknown command" CONSOLE_EOL, rx_buffer);

    _cli_send("set\r");
    STRCMP_EQUAL("ERR Unknown command" CONSOLE_EOL, rx_buffer);

    _cli_send("set \r");
    STRCMP_EQUAL("ERR Unknown command" CONSOLE_EOL, rx_buffer);

    _cli_send(".set \r");
    STRCMP_EQUAL("ERR Unknown command" CONSOLE_EOL, rx_buffer);
}

TEST(cli_test, wrong_int_arg) {
    _cli_send("set id1\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set id1 \r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set id1 chacha\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set id1 1\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, rx_buffer);
}

TEST(cli_test, check_long_cmd) {
    bsp_uart_debug_drop_buffer();

    for (size_t i = 0; i < 2 * 1024; i++) {
        cmd_line_receive('X');
    }
    CHECK_EQUAL(0, bsp_uart_debug_get_buffer(rx_buffer, sizeof(rx_buffer)));

    _cli_send("\r");

    _cli_send("set id12");
    // -1: the receive buffer reserves its last byte for the '\0' terminator,
    // so usable capacity is sizeof(_rx_data) - 1.
    for (size_t i = 0; i < 1024 - 8 - 1; i++) {
        cmd_line_receive('1');
    }

    _cli_send("\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
}

TEST(cli_test, check_backspace) {
    _cli_send("help\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);

    _cli_send("h\x08help\x08p\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);

    _cli_send("h\x08\x08\x08help\x08p\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
}

TEST(cli_test, common_command_ok_test) {
    _cli_send("help\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);

    _cli_send("reset\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);

    _cli_send("reset bootloader\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);

    _cli_send("info\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
}

TEST(cli_test, command_set_id_x) {
    _cli_send("set id1 1\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(1, settings_get_id_1());

    _cli_send("set id1 4294967295\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(UINT32_MAX, settings_get_id_1());

    _cli_send("set id1 123\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(123, settings_get_id_1());

    _cli_send("set id1 12345\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(12345, settings_get_id_1());

    _cli_send("set id1 12345678\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(12345678, settings_get_id_1());

    _cli_send("set id1 12345678000123\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(12345678, settings_get_id_1());

    _cli_send("set id1 ccc\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(12345678, settings_get_id_1());

    ///

    _cli_send("set id2 1\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(1, settings_get_id_2());

    _cli_send("set id2 4294967295\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(UINT32_MAX, settings_get_id_2());

    _cli_send("set id2 123\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(123, settings_get_id_2());

    _cli_send("set id2 12345\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(12345, settings_get_id_2());

    _cli_send("set id2 12345678\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(12345678, settings_get_id_2());

    _cli_send("set id2 12345678000123\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(12345678, settings_get_id_2());

    _cli_send("set id2 ccc\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(12345678, settings_get_id_2());
}

TEST(cli_test, command_set_freq) {
    _cli_send("set freq 866000000\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(866000000, settings_get_lora_frequency_hz());

    _cli_send("set freq 000000\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(000000, settings_get_lora_frequency_hz());

    _cli_send("set freq 1866000000\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(1866000000, settings_get_lora_frequency_hz());

    _cli_send("set freq 1111111866000000\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(1866000000, settings_get_lora_frequency_hz());

    _cli_send("set freq\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(1866000000, settings_get_lora_frequency_hz());

    _cli_send("set freq vvvv\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(1866000000, settings_get_lora_frequency_hz());
}

TEST(cli_test, command_set_sf) {
    _cli_send("set sf 7\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(7, settings_get_lora_spreading_factor());

    _cli_send("set sf 12\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(12, settings_get_lora_spreading_factor());

    _cli_send("set sf 6\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(12, settings_get_lora_spreading_factor());

    _cli_send("set sf 13\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(12, settings_get_lora_spreading_factor());

    _cli_send("set sf\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(12, settings_get_lora_spreading_factor());

    _cli_send("set sf cha\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(12, settings_get_lora_spreading_factor());

    _cli_send("set sf 7cha\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(12, settings_get_lora_spreading_factor());

    _cli_send("set sf -12\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(12, settings_get_lora_spreading_factor());

    _cli_send("set sf 1234567890123\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(12, settings_get_lora_spreading_factor());
}

TEST(cli_test, command_wakeup_period) {
    _cli_send("wakeup period 55\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(55, settings_get_auto_wakeup_period_s());

    _cli_send("wakeup period 0\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(0, settings_get_auto_wakeup_period_s());

    _cli_send("wakeup period 12345678\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(12345678, settings_get_auto_wakeup_period_s());

    _cli_send("wakeup period 12345678000\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(12345678, settings_get_auto_wakeup_period_s());

    _cli_send("wakeup period\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(12345678, settings_get_auto_wakeup_period_s());

    _cli_send("wakeup period hh\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(12345678, settings_get_auto_wakeup_period_s());
}

TEST(cli_test, command_sleep_set) {
    uint8_t hour = 0;
    uint8_t minute = 0;

    _cli_send("sleep set 08:30 10:30\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    settings_get_sleep_schedule_start(&hour, &minute);
    CHECK_EQUAL(8, hour);
    CHECK_EQUAL(30, minute);
    CHECK_EQUAL(120, settings_get_sleep_schedule_duration_min());

    /* End times earlier than the start roll over to the next day. */
    _cli_send("sleep set 22:00 7:30\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    settings_get_sleep_schedule_start(&hour, &minute);
    CHECK_EQUAL(22, hour);
    CHECK_EQUAL(0, minute);
    _cli_send("info\r");
    CHECK(strstr(rx_buffer, "\t.sleep_schedule_end_utc = 07:30 (sleep duration 570 min)" CONSOLE_EOL) != NULL);
    CHECK_EQUAL(570, settings_get_sleep_schedule_duration_min());

    _cli_send("sleep set off\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(0, settings_get_sleep_schedule_duration_min());
    _cli_send("info\r");
    CHECK(strstr(rx_buffer, "\t.sleep_schedule_start_utc = --:--" CONSOLE_EOL) != NULL);
    CHECK(strstr(rx_buffer, "\t.sleep_schedule_end_utc = --:--" CONSOLE_EOL) != NULL);

    /* invalid start or end time */
    _cli_send("sleep set 24:00 7:30\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    _cli_send("sleep set 22:60 7:30\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    _cli_send("sleep set 2230 7:30\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    _cli_send("sleep set 22:00 0730\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    /* Renamed commands, equal times, and extra arguments are rejected. */
    _cli_send("schedule set 08:30 10:30\r");
    STRCMP_EQUAL("ERR Unknown command" CONSOLE_EOL, rx_buffer);
    _cli_send("sleep set 08:30 08:30\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    _cli_send("sleep set 08:30 10:30 mtwtf--\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    _cli_send("sleep set 08:30\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    _cli_send("sleep set off extra\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
}

TEST(cli_test, command_set_trace_every) {
    _cli_send("gtrace every 10\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(10, settings_get_save_trace_every_n());

    _cli_send("gtrace every 0\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(0, settings_get_save_trace_every_n());

    _cli_send("gtrace every 123456789\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(123456789, settings_get_save_trace_every_n());

    _cli_send("gtrace every\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(123456789, settings_get_save_trace_every_n());

    _cli_send("gtrace every 1234567890123\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(123456789, settings_get_save_trace_every_n());
}

TEST(cli_test, command_send_every) {
    _cli_send("send every 10\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(10, settings_get_send_data_every_n());

    _cli_send("send every 0\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(0, settings_get_send_data_every_n());
    _cli_send("send every 123456789\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(123456789, settings_get_send_data_every_n());

    _cli_send("send every\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(123456789, settings_get_send_data_every_n());
    _cli_send("send every 1234567890123\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(123456789, settings_get_send_data_every_n());
}

TEST(cli_test, command_gtrace_erase) {
    _cli_send("gtrace erase\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
}

TEST(cli_test, command_set_id_) {
    _cli_send("gtrace print\r");
    STRCMP_EQUAL("Record found 0, ID1=0, ID2=0" CONSOLE_EOL "OK" CONSOLE_EOL, rx_buffer);

    gtrace_t *context = app_get_gtrace_context();
    gtrace_init(context);
    gtrace_erase_all(context);
    gtrace_record_t record;
    memset(&record, 0, sizeof(record));
    record.latitude = 321.123456789;
    record.longitude = 123.123456789;
    record.hdop = 15;
    record.date = 13;
    record.month = 4;
    record.year = 23;
    record.hours = 1;
    record.minutes = 2;
    record.seconds = 59;
    record.alt = 321;
    record.speed_mps = 123;
    record.vbat_offset_mv_div10 = 20;
    gtrace_add(context, &record);

    _cli_send("gtrace print\r");
    STRCMP_EQUAL("Record found 1, ID1=0, ID2=0" CONSOLE_EOL
                 "#0 23/04/13 01:02:59 321.1234568, 123.1234568, 321, 123, 1.50, 3200" CONSOLE_EOL "OK" CONSOLE_EOL,
                 rx_buffer);

    /* Below sea level */
    gtrace_erase_all(context);
    record.alt = -24;
    gtrace_add(context, &record);

    _cli_send("gtrace print\r");
    STRCMP_EQUAL("Record found 1, ID1=0, ID2=0" CONSOLE_EOL
                 "#0 23/04/13 01:02:59 321.1234568, 123.1234568, -24, 123, 1.50, 3200" CONSOLE_EOL "OK" CONSOLE_EOL,
                 rx_buffer);
}

TEST(cli_test, command_enable_lorawan) {
    _cli_send("enable lorawan mode 0\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(0, settings_get_is_lorawan_mode());

    _cli_send("enable lorawan mode 1\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(1, settings_get_is_lorawan_mode());

    _cli_send("enable lorawan mode\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(1, settings_get_is_lorawan_mode());

    _cli_send("enable lorawan mode 1234567890123\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(1, settings_get_is_lorawan_mode());

    _cli_send("enable lorawan mode 2\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(1, settings_get_is_lorawan_mode());
}

TEST(cli_test, command_set_dev_eui) {
    _cli_send("set dev-eui\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set dev-eui chars\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set dev-eui 0123456789ABCDEF000000\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set dev-eui 0123456789ABCDEF\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);

    uint8_t experted_lora_dev_eui[SETTINGS_LORA_DEV_EUI_SIZE] = { 0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF };
    uint8_t lora_dev_eui[SETTINGS_LORA_DEV_EUI_SIZE];
    settings_get_lora_dev_eui(lora_dev_eui);
    CHECK_EQUAL(0, memcmp(lora_dev_eui, experted_lora_dev_eui, SETTINGS_LORA_DEV_EUI_SIZE));

    _cli_send("set dev-eui 0000000000000000\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    uint8_t experted_lora_dev_eui2[SETTINGS_LORA_DEV_EUI_SIZE] = { 0x00 };
    settings_get_lora_dev_eui(lora_dev_eui);
    CHECK_EQUAL(0, memcmp(lora_dev_eui, experted_lora_dev_eui2, SETTINGS_LORA_DEV_EUI_SIZE));

    _cli_send("set dev-eui 0FffFFffFFffFFff\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    uint8_t experted_lora_dev_eui3[SETTINGS_LORA_DEV_EUI_SIZE] = { 0x0f, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
    settings_get_lora_dev_eui(lora_dev_eui);
    CHECK_EQUAL(0, memcmp(lora_dev_eui, experted_lora_dev_eui3, SETTINGS_LORA_DEV_EUI_SIZE));

    _cli_send("set dev-eui fFffFFffFFffFFff\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    uint8_t experted_lora_dev_eui4[SETTINGS_LORA_DEV_EUI_SIZE] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
    settings_get_lora_dev_eui(lora_dev_eui);
    CHECK_EQUAL(0, memcmp(lora_dev_eui, experted_lora_dev_eui4, SETTINGS_LORA_DEV_EUI_SIZE));

    settings_set_lorawan_mode(true);
    _cli_send("set dev-eui 0FffFFffFFffFFff\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
}

TEST(cli_test, command_set_app_eui) {
    _cli_send("set app-eui\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set app-eui chars\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set app-eui 0123456789ABCDEF000000\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set app-eui 0123456789ABCDEF\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);

    uint8_t experted_lora_dev_eui[SETTINGS_LORA_APP_EUI_SIZE] = { 0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF };
    uint8_t lora_app_eui[SETTINGS_LORA_APP_EUI_SIZE];
    settings_get_lora_app_eui(lora_app_eui);
    CHECK_EQUAL(0, memcmp(lora_app_eui, experted_lora_dev_eui, SETTINGS_LORA_APP_EUI_SIZE));

    _cli_send("set app-eui 0000000000000000\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    uint8_t expected_lora_app_eui2[SETTINGS_LORA_APP_EUI_SIZE] = { 0x00 };
    settings_get_lora_app_eui(lora_app_eui);
    CHECK_EQUAL(0, memcmp(lora_app_eui, expected_lora_app_eui2, SETTINGS_LORA_APP_EUI_SIZE));

    _cli_send("set app-eui 0FffFFffFFffFFff\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    uint8_t expected_lora_app_eui3[SETTINGS_LORA_APP_EUI_SIZE] = { 0x0f, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
    settings_get_lora_app_eui(lora_app_eui);
    CHECK_EQUAL(0, memcmp(lora_app_eui, expected_lora_app_eui3, SETTINGS_LORA_APP_EUI_SIZE));

    _cli_send("set app-eui fFffFFffFFffFFff\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    uint8_t expected_lora_app_eui4[SETTINGS_LORA_APP_EUI_SIZE] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
    settings_get_lora_app_eui(lora_app_eui);
    CHECK_EQUAL(0, memcmp(lora_app_eui, expected_lora_app_eui4, SETTINGS_LORA_APP_EUI_SIZE));

    settings_set_lorawan_mode(true);
    _cli_send("set app-eui 0FffFFffFFffFFff\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
}

TEST(cli_test, command_set_app_key) {
    _cli_send("set app-key\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set app-key chars\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set app-key 0123456789ABCDEF000000\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set app-key 0123456789ABCDEF0123456789ABCDEF000000\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set app-key 0123456789ABCDEF0123456789ABCDEF\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);

    uint8_t experted_lora_app_key1[SETTINGS_LORA_APP_KEY_SIZE] = { 0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF,
                                                                   0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF };
    uint8_t lora_app_key[SETTINGS_LORA_APP_KEY_SIZE];
    settings_get_lora_app_key(lora_app_key);
    CHECK_EQUAL(0, memcmp(lora_app_key, experted_lora_app_key1, SETTINGS_LORA_APP_KEY_SIZE));

    _cli_send("set app-key 00000000000000000000000000000000\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    uint8_t experted_lora_app_key2[SETTINGS_LORA_APP_KEY_SIZE] = { 0x00 };
    settings_get_lora_app_key(lora_app_key);
    CHECK_EQUAL(0, memcmp(lora_app_key, experted_lora_app_key2, SETTINGS_LORA_APP_KEY_SIZE));

    _cli_send("set app-key fFffFFffFFffFFfffFffFFffFFffFFff\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    uint8_t experted_lora_app_key3[SETTINGS_LORA_APP_KEY_SIZE] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
                                                                   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
    settings_get_lora_app_key(lora_app_key);
    CHECK_EQUAL(0, memcmp(lora_app_key, experted_lora_app_key3, SETTINGS_LORA_APP_KEY_SIZE));

    settings_set_lorawan_mode(true);
    _cli_send("set app-key fFffFFffFFffFFfffFffFFffFFffFFff\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
}

TEST(cli_test, command_set_p2p_key) {
    _cli_send("set p2p-key\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set p2p-key chars\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set p2p-key 0123456789ABCDEF000000\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set p2p-key 0123456789ABCDEF0123456789ABCDEF000000\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set p2p-key 0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);

    uint8_t experted_lora_app_key1[SETTINGS_P2P_KEY_SIZE] = { 0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF,
                                                              0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF,
                                                              0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF,
                                                              0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF };
    uint8_t lora_app_key[SETTINGS_P2P_KEY_SIZE];
    settings_get_p2p_key(lora_app_key);
    CHECK_EQUAL(0, memcmp(lora_app_key, experted_lora_app_key1, SETTINGS_P2P_KEY_SIZE));

    _cli_send("set p2p-key 0000000000000000000000000000000000000000000000000000000000000000t\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set p2p-key 0000000000000000000000000000000000000000000000000000000000000000\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    uint8_t experted_lora_app_key2[SETTINGS_P2P_KEY_SIZE] = { 0x00 };
    settings_get_p2p_key(lora_app_key);
    CHECK_EQUAL(0, memcmp(lora_app_key, experted_lora_app_key2, SETTINGS_P2P_KEY_SIZE));

    _cli_send("set p2p-key fFffFFffFFffFFfffFffFFffFFffFFfffFffFFffFFffFFfffFffFFffFFffFFff\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    uint8_t experted_lora_app_key3[SETTINGS_P2P_KEY_SIZE] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
                                                              0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
                                                              0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
                                                              0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
    settings_get_p2p_key(lora_app_key);
    CHECK_EQUAL(0, memcmp(lora_app_key, experted_lora_app_key3, SETTINGS_P2P_KEY_SIZE));
}

TEST(cli_test, command_enable_p2p_encryption) {
    _cli_send("p2p encryption 0\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(0, settings_get_is_p2p_encrypted());

    _cli_send("p2p encryption 1\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(1, settings_get_is_p2p_encrypted());

    _cli_send("p2p encryption\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(1, settings_get_is_p2p_encrypted());

    _cli_send("p2p encryption y\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(1, settings_get_is_p2p_encrypted());

    _cli_send("p2p encryption 1234567890123\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(1, settings_get_is_p2p_encrypted());

    _cli_send("p2p encryption 2\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(1, settings_get_is_p2p_encrypted());
}

TEST(cli_test, command_erase) {
    _cli_send("erase\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
}

TEST(cli_test, command_goto_bootloader) {

    _cli_send("\x7F\x7f");
}

TEST(cli_test, command_set_debug) {
    _cli_send("debug 0\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(0, settings_is_debug_output());

    _cli_send("debug 1\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(1, settings_is_debug_output());

    _cli_send("debug 12345678\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(1, settings_is_debug_output());

    _cli_send("debug 0\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(0, settings_is_debug_output());

    _cli_send("debug 12345678000\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(0, settings_is_debug_output());

    _cli_send("debug\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(0, settings_is_debug_output());

    _cli_send("debug hh\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(0, settings_is_debug_output());
}

TEST(cli_test, command_set_extended) {
    _cli_send("extended 0\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(0, settings_get_is_extended_packet());

    _cli_send("extended 1\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(1, settings_get_is_extended_packet());

    _cli_send("extended 12345678\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(1, settings_get_is_extended_packet());

    _cli_send("extended 0\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(0, settings_get_is_extended_packet());

    _cli_send("extended 12345678000\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(0, settings_get_is_extended_packet());

    _cli_send("extended\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(0, settings_get_is_extended_packet());

    _cli_send("extended hh\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(0, settings_get_is_extended_packet());
}
#if CONFIG_FEATURE_WAKE_UP_REQUEST == 1
TEST(cli_test, command_set_request_mode) {
    _cli_send("request mode 0\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(0, settings_get_is_request_mode());

    _cli_send("request mode 1\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(1, settings_get_is_request_mode());

    _cli_send("request mode 12345678\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(1, settings_get_is_request_mode());

    _cli_send("request mode 0\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(0, settings_get_is_request_mode());

    _cli_send("request mode 12345678000\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(0, settings_get_is_request_mode());

    _cli_send("request mode\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(0, settings_get_is_request_mode());

    _cli_send("request mode hh\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(0, settings_get_is_request_mode());
}
#endif  // CONFIG_FEATURE_WAKE_UP_REQUEST

TEST(cli_test, command_set_gnss_mode) {
    _cli_send("set gnss mode 0\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(SETTINGS_GNSS_MODE_NORMAL, settings_get_gnss_mode());

    _cli_send("set gnss mode 1\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(SETTINGS_GNSS_MODE_FITNESS, settings_get_gnss_mode());

    _cli_send("set gnss mode 2\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(SETTINGS_GNSS_MODE_AVIATION, settings_get_gnss_mode());

    _cli_send("set gnss mode 3\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(SETTINGS_GNSS_MODE_BALLOON, settings_get_gnss_mode());

    _cli_send("set gnss mode 4\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(SETTINGS_GNSS_MODE_STATIONARY, settings_get_gnss_mode());

    _cli_send("set gnss mode 5\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(SETTINGS_GNSS_MODE_STATIONARY, settings_get_gnss_mode());

    _cli_send("set gnss mode cha\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(SETTINGS_GNSS_MODE_STATIONARY, settings_get_gnss_mode());

    _cli_send("set gnss mode 999999999999\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(SETTINGS_GNSS_MODE_STATIONARY, settings_get_gnss_mode());
}

TEST(cli_test, command_set_tx_power) {
    _cli_send("set tx 0\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(0, settings_get_tx_power());

    _cli_send("set tx 10\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(10, settings_get_tx_power());

    _cli_send("set tx -4\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(-4, settings_get_tx_power());

    _cli_send("set tx cha\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(-4, settings_get_tx_power());

    _cli_send("set tx 256\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(-4, settings_get_tx_power());

    _cli_send("set tx -256\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(-4, settings_get_tx_power());
}

TEST(cli_test, command_info_unknown_region) {
    // Set a region ID that doesn't correspond to any compiled-in region.
    // The `info` command's REGIONS loop then runs to completion without a break,
    // covering the "loop exhausted" branch.
    settings_set_lorawan_region_id(255);
    _cli_send("info\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
}

TEST(cli_test, command_set_region) {
    _cli_send("set region ?\r");
    STRNCMP_EQUAL("Available regions:" CONSOLE_EOL, rx_buffer, 18);

#if REGION_AS923 == 1
    _cli_send("set region AS923\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(0, settings_get_lorawan_region_id());
#endif  //  REGION_AS923

#if REGION_AU915 == 1
    _cli_send("set region AU915\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(1, settings_get_lorawan_region_id());
#endif  //  REGION_AU915

#if REGION_CN470 == 1
    _cli_send("set region CN470\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(2, settings_get_lorawan_region_id());
#endif  //  REGION_CN470

#if REGION_CN779 == 1
    _cli_send("set region CN779\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(3, settings_get_lorawan_region_id());
#endif  //  REGION_CN779

#if REGION_EU433 == 1
    _cli_send("set region EU433\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(4, settings_get_lorawan_region_id());
#endif  //  REGION_EU433

#if REGION_EU868 == 1
    _cli_send("set region EU868\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(5, settings_get_lorawan_region_id());
#endif  //  REGION_EU868

#if REGION_KR920 == 1
    _cli_send("set region KR920\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(6, settings_get_lorawan_region_id());
#endif  //  REGION_KR920

#if REGION_IN865 == 1
    _cli_send("set region IN865\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(7, settings_get_lorawan_region_id());
#endif  //  REGION_IN865

#if REGION_US915 == 1
    _cli_send("set region US915\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(8, settings_get_lorawan_region_id());
#endif  //  REGION_US915

#if REGION_RU864 == 1
    _cli_send("set region RU864\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(9, settings_get_lorawan_region_id());
#endif  //  REGION_RU864

    _cli_send("set region test\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
}

TEST(cli_test, command_case_insensitive_name) {
    _cli_send("SET ID1 5\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(5, settings_get_id_1());

    _cli_send("Sleep Set OFF\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(0, settings_get_sleep_schedule_duration_min());
}

TEST(cli_test, command_enable_meshtastic) {
    _cli_send("enable lorawan mode 1\r");
    CHECK_EQUAL(1, settings_get_is_lorawan_mode());

    /* P2P, LoRaWAN and Meshtastic are exclusive */
    _cli_send("enable meshtastic mode 1\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(1, settings_get_is_meshtastic_mode());
    CHECK_EQUAL(0, settings_get_is_lorawan_mode());

    _cli_send("enable lorawan mode 1\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(1, settings_get_is_lorawan_mode());
    CHECK_EQUAL(0, settings_get_is_meshtastic_mode());

    _cli_send("enable meshtastic mode 1\r");
    _cli_send("enable meshtastic mode 0\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(0, settings_get_is_meshtastic_mode());
    CHECK_EQUAL(0, settings_get_is_lorawan_mode());

    _cli_send("enable meshtastic mode\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("enable meshtastic mode 2\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("enable meshtastic mode 1234567890123\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(0, settings_get_is_meshtastic_mode());
}

TEST(cli_test, command_set_mesh_frequency) {
    _cli_send("set freq 866000000\r");

    _cli_send("set mesh-freq 906875000\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(906875000, settings_get_meshtastic_frequency_hz());
    /* The P2P frequency is a separate setting */
    CHECK_EQUAL(866000000, settings_get_lora_frequency_hz());

    _cli_send("set mesh-freq\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set mesh-freq 99999999999\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(906875000, settings_get_meshtastic_frequency_hz());
}

TEST(cli_test, command_set_mesh_preset) {
    _cli_send("set mesh-preset MediumFast\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(MESHTASTIC_PRESET_MEDIUM_FAST, settings_get_meshtastic_preset());

    _cli_send("set mesh-preset longslow\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(MESHTASTIC_PRESET_LONG_SLOW, settings_get_meshtastic_preset());

    _cli_send("set mesh-preset ?\r");
    CHECK(strstr(rx_buffer, "Available presets:" CONSOLE_EOL) != NULL);
    CHECK(strstr(rx_buffer, "LongFast" CONSOLE_EOL) != NULL);
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);

    _cli_send("set mesh-preset fast\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set mesh-preset\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(MESHTASTIC_PRESET_LONG_SLOW, settings_get_meshtastic_preset());

    _cli_send("set mesh-preset LongFast\r");
    CHECK_EQUAL(MESHTASTIC_PRESET_LONG_FAST, settings_get_meshtastic_preset());
}

TEST(cli_test, command_set_mesh_hops) {
    _cli_send("set mesh-hops 0\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(0, settings_get_meshtastic_hop_limit());

    _cli_send("set mesh-hops 7\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(7, settings_get_meshtastic_hop_limit());

    _cli_send("set mesh-hops 8\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set mesh-hops\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(7, settings_get_meshtastic_hop_limit());

    _cli_send("set mesh-hops 3\r");
    CHECK_EQUAL(3, settings_get_meshtastic_hop_limit());
}

TEST(cli_test, command_set_mesh_key) {
    uint8_t psk[SETTINGS_MESHTASTIC_PSK_MAX_SIZE] = { 0 };

    _cli_send("set mesh-key 00\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(1, settings_get_meshtastic_psk(psk));
    CHECK_EQUAL(0, psk[0]);

    _cli_send("set mesh-key 000102030405060708090A0B0C0D0E0F\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(16, settings_get_meshtastic_psk(psk));
    CHECK_EQUAL(0x0F, psk[15]);

    _cli_send("set mesh-key 000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(32, settings_get_meshtastic_psk(psk));
    CHECK_EQUAL(0x1F, psk[31]);

    _cli_send("set mesh-key\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set mesh-key 1\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set mesh-key 0102\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set mesh-key zz\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set mesh-key 01 \r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set mesh-key 000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f20\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(32, settings_get_meshtastic_psk(psk));

    _cli_send("set mesh-key 01\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(1, settings_get_meshtastic_psk(psk));
    CHECK_EQUAL(1, psk[0]);
}

TEST(cli_test, command_set_mesh_channel) {
    char name[SETTINGS_MESHTASTIC_CHANNEL_NAME_SIZE] = { 0 };

    /* The name keeps its case: Meshtastic hashes the exact name */
    _cli_send("set mesh-channel LongFast\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    settings_get_meshtastic_channel_name(name);
    STRCMP_EQUAL("LongFast", name);

    _cli_send("SET MESH-CHANNEL My_Mesh-01\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    settings_get_meshtastic_channel_name(name);
    STRCMP_EQUAL("My_Mesh-01", name);

    _cli_send("set mesh-channel ABCDEFGHIJK\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);

    _cli_send("set mesh-channel ABCDEFGHIJKL\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("set mesh-channel two words\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    settings_get_meshtastic_channel_name(name);
    STRCMP_EQUAL("ABCDEFGHIJK", name);

    /* No name: the preset name is used */
    _cli_send("set mesh-channel\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    settings_get_meshtastic_channel_name(name);
    STRCMP_EQUAL("", name);
}

TEST(cli_test, command_info_meshtastic) {
    _cli_send("enable meshtastic mode 1\r");
    _cli_send("set mesh-preset LongFast\r");
    _cli_send("set mesh-channel Loko\r");
    _cli_send("set mesh-key 01\r");
    _cli_send("info\r");
    CHECK(strstr(rx_buffer, "\t.is_meshtastic_mode = 1" CONSOLE_EOL) != NULL);
    CHECK(strstr(rx_buffer, "\t.meshtastic_node_id = !829f9b97" CONSOLE_EOL) != NULL);
    CHECK(strstr(rx_buffer, "\t.meshtastic_preset = LongFast" CONSOLE_EOL) != NULL);
    CHECK(strstr(rx_buffer, "\t.meshtastic_channel = Loko" CONSOLE_EOL) != NULL);
    CHECK(strstr(rx_buffer, "\t.meshtastic_key = default" CONSOLE_EOL) != NULL);

    _cli_send("set mesh-key 00\r");
    _cli_send("info\r");
    CHECK(strstr(rx_buffer, "\t.meshtastic_key = none" CONSOLE_EOL) != NULL);

    _cli_send("set mesh-key 03\r");
    _cli_send("info\r");
    CHECK(strstr(rx_buffer, "\t.meshtastic_key = simple2" CONSOLE_EOL) != NULL);

    _cli_send("set mesh-key 000102030405060708090a0b0c0d0e0f\r");
    _cli_send("info\r");
    CHECK(strstr(rx_buffer, "\t.meshtastic_key = aes128" CONSOLE_EOL) != NULL);

    _cli_send("set mesh-key 000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f\r");
    _cli_send("info\r");
    CHECK(strstr(rx_buffer, "\t.meshtastic_key = aes256" CONSOLE_EOL) != NULL);

    _cli_send("set mesh-key 01\r");
    _cli_send("set mesh-channel\r");
    _cli_send("enable meshtastic mode 0\r");
}

#if CONFIG_FEATURE_RF_TEST == 1

namespace {

rf_test_tx_state_t cli_rf_tx_state = RF_TEST_TX_BUSY;

void cli_rf_configure(rf_test_config_t const * /*p_config*/, uint32_t /*tx_timeout_ms*/) {
}

uint32_t cli_rf_time_on_air_ms(rf_test_config_t const * /*p_config*/) {
    return 1712;
}

void cli_rf_send(uint8_t const * /*p_data*/, uint8_t /*size*/) {
}

rf_test_tx_state_t cli_rf_get_tx_state() {
    return cli_rf_tx_state;
}

void cli_rf_start(rf_test_config_t const * /*p_config*/) {
}

void cli_rf_stop() {
}

const rf_test_io_t CLI_RF_IO = {
    cli_rf_configure, cli_rf_time_on_air_ms, cli_rf_send, cli_rf_get_tx_state, cli_rf_start, cli_rf_start, cli_rf_stop,
};

}  // namespace

TEST(cli_test, command_rf_settings) {
    rf_test_init(&CLI_RF_IO);

    _cli_send("rf freq 868.1\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(868100000UL, rf_test_get_config()->frequency_hz);

    _cli_send("rf freq 915\r");
    CHECK_EQUAL(915000000UL, rf_test_get_config()->frequency_hz);

    _cli_send("rf freq 869525000\r");
    CHECK_EQUAL(869525000UL, rf_test_get_config()->frequency_hz);

    _cli_send("rf freq 868.123456\r");
    CHECK_EQUAL(868123456UL, rf_test_get_config()->frequency_hz);

    _cli_send("rf freq 868.1234567\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    _cli_send("rf freq 1001.5\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    _cli_send("rf freq 100\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    _cli_send("rf freq abc\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    _cli_send("rf freq\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    CHECK_EQUAL(868123456UL, rf_test_get_config()->frequency_hz);

    _cli_send("rf power -9\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(-9, rf_test_get_config()->power_dbm);
    _cli_send("rf power 22\r");
    CHECK_EQUAL(22, rf_test_get_config()->power_dbm);
    _cli_send("rf power 23\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    _cli_send("rf power -\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("rf sf 7\r");
    CHECK_EQUAL(7, rf_test_get_config()->spreading_factor);
    _cli_send("rf bw 250\r");
    CHECK_EQUAL(250, rf_test_get_config()->bandwidth_khz);
    _cli_send("rf bw 62\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    _cli_send("rf cr 8\r");
    CHECK_EQUAL(8, rf_test_get_config()->coding_rate);
    _cli_send("rf preamble 8\r");
    CHECK_EQUAL(8, rf_test_get_config()->preamble_len);
    _cli_send("rf length 255\r");
    CHECK_EQUAL(255, rf_test_get_config()->payload_len);
    _cli_send("rf length 1x\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);
    _cli_send("rf interval 0\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(0UL, rf_test_get_config()->interval_ms);

    _cli_send("rf status\r");
    CHECK(strstr(rx_buffer, "\t.mode = idle" CONSOLE_EOL) != NULL);
    CHECK(strstr(rx_buffer, "\t.frequency_hz = 868123456" CONSOLE_EOL) != NULL);
    CHECK(strstr(rx_buffer, "\t.coding_rate = 4/8" CONSOLE_EOL) != NULL);
    CHECK(strstr(rx_buffer, "\t.time_on_air_ms = 1712" CONSOLE_EOL) != NULL);

    rf_test_init(nullptr);
}

TEST(cli_test, command_rf_transmit_modes) {
    rf_test_init(&CLI_RF_IO);
    cli_rf_tx_state = RF_TEST_TX_BUSY;

    _cli_send("rf tx 2\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(RF_TEST_MODE_PACKETS, rf_test_get_status()->mode);
    CHECK_EQUAL(2UL, rf_test_get_status()->packets_requested);

    /* Settings and other modes wait for stop */
    _cli_send("rf freq 868\r");
    STRCMP_EQUAL("ERR Transmitting, send rf stop first" CONSOLE_EOL, rx_buffer);
    _cli_send("rf cw\r");
    STRCMP_EQUAL("ERR Transmitting, send rf stop first" CONSOLE_EOL, rx_buffer);

    _cli_send("rf stop\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(RF_TEST_MODE_IDLE, rf_test_get_status()->mode);

    _cli_send("rf tx\r");
    CHECK_EQUAL(0UL, rf_test_get_status()->packets_requested);
    _cli_send("rf stop\r");

    _cli_send("rf tx many\r");
    STRCMP_EQUAL("ERR Wrong argument" CONSOLE_EOL, rx_buffer);

    _cli_send("rf cw\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    _cli_send("rf status\r");
    CHECK(strstr(rx_buffer, "\t.mode = cw" CONSOLE_EOL) != NULL);
    _cli_send("rf stop\r");

    _cli_send("rf cont\r");
    STRCMP_EQUAL("OK" CONSOLE_EOL, &rx_buffer[buffer_size - 4]);
    CHECK_EQUAL(RF_TEST_MODE_CONTINUOUS, rf_test_get_status()->mode);
    _cli_send("rf stop\r");

    rf_test_init(nullptr);
    _cli_send("rf tx 1\r");
    STRCMP_EQUAL("ERR RF test not running" CONSOLE_EOL, rx_buffer);
}

#endif  // CONFIG_FEATURE_RF_TEST
