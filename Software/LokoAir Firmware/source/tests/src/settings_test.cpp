#include "CppUTest/TestHarness.h"

#include <bsp.h>

#include "settings/settings.h"
#include "settings_io.h"
#include <spy/settings_io.hpp>

#include <array>
#include <cstddef>
#include <random>
#include <string>
#include <vector>

TEST_GROUP(settings_test) {
    std::minstd_rand simple_rand;

    void setup() override {
        simple_rand.seed(static_cast<unsigned int>(time(nullptr)));
        settings_setup_io();
        settings_init(settings_get_io());
    }

    void teardown() override {
        settings_init(settings_get_io());
        settings_reset();
    }

    void _set_get_all_random() {  // Remove the 'const' qualifier from the function declaration
        std::minstd_rand::result_type test_val = (uint32_t)simple_rand();
        settings_set_id_1(static_cast<uint32_t>(test_val));
        CHECK_EQUAL(test_val, settings_get_id_1());

        test_val = simple_rand();
        settings_set_id_2(static_cast<uint32_t>(test_val));
        CHECK_EQUAL(test_val, settings_get_id_2());

        test_val = simple_rand();
        settings_set_lora_frequency_hz(static_cast<uint32_t>(test_val));
        CHECK_EQUAL(test_val, settings_get_lora_frequency_hz());

        uint8_t test_sf = static_cast<uint8_t>(
            SETTINGS_LORA_SPREADING_FACTOR_MIN +
            (simple_rand() % (SETTINGS_LORA_SPREADING_FACTOR_MAX - SETTINGS_LORA_SPREADING_FACTOR_MIN + 1)));
        settings_set_lora_spreading_factor(test_sf);
        CHECK_EQUAL(test_sf, settings_get_lora_spreading_factor());

        test_val = simple_rand();
        settings_set_auto_wakeup_period_s(static_cast<uint32_t>(test_val));
        CHECK_EQUAL(test_val, settings_get_auto_wakeup_period_s());

        test_val = simple_rand();
        settings_set_save_trace_every_n(static_cast<uint32_t>(test_val));
        CHECK_EQUAL(test_val, settings_get_save_trace_every_n());

        test_val = simple_rand();
        settings_set_send_data_every_n(static_cast<uint32_t>(test_val));
        CHECK_EQUAL(test_val, settings_get_send_data_every_n());

        test_val = simple_rand();
        settings_set_gnss_mode(static_cast<settings_gnss_mode_t>(test_val));
        CHECK_EQUAL(test_val, settings_get_gnss_mode());

        int8_t test_val_i8 = static_cast<int8_t>(simple_rand());
        settings_set_tx_power(test_val_i8);
        CHECK_EQUAL(test_val_i8, settings_get_tx_power());

        uint8_t test_val_u8 = static_cast<uint8_t>(simple_rand());
        settings_set_lorawan_region_id(test_val_u8);
        CHECK_EQUAL(test_val_u8, settings_get_lorawan_region_id());

        test_val = simple_rand() & 1;
        settings_set_lorawan_mode(test_val);
        CHECK_EQUAL(test_val, settings_get_is_lorawan_mode());

        test_val = simple_rand() & 1;
        settings_set_debug_output(test_val);
        CHECK_EQUAL(test_val, settings_is_debug_output());

        test_val = simple_rand() & 1;
        settings_set_extended_packet(test_val);
        CHECK_EQUAL(test_val, settings_get_is_extended_packet());

        test_val = simple_rand() & 1;
        settings_set_request_mode(test_val);
        CHECK_EQUAL(test_val, settings_get_is_request_mode());

        uint8_t schedule_hour = (uint8_t)(simple_rand() % 24U);
        uint8_t schedule_minute = (uint8_t)(simple_rand() % 60U);
        settings_set_sleep_schedule_start(schedule_hour, schedule_minute);
        uint8_t schedule_hour_readback = 0;
        uint8_t schedule_minute_readback = 0;
        settings_get_sleep_schedule_start(&schedule_hour_readback, &schedule_minute_readback);
        CHECK_EQUAL(schedule_hour, schedule_hour_readback);
        CHECK_EQUAL(schedule_minute, schedule_minute_readback);

        uint16_t schedule_duration_min = (uint16_t)simple_rand();
        settings_set_sleep_schedule_duration_min(schedule_duration_min);
        CHECK_EQUAL(schedule_duration_min, settings_get_sleep_schedule_duration_min());

        uint8_t test_array_bt8[8];
        uint8_t test_array_read_back_bt8[8];

        auto test_u8 = (uint8_t)simple_rand();
        memset(test_array_bt8, test_u8, SETTINGS_LORA_DEV_EUI_SIZE);
        settings_set_lora_dev_eui(test_array_bt8);
        settings_get_lora_dev_eui(test_array_read_back_bt8);
        CHECK_EQUAL(0, memcmp(test_array_bt8, test_array_read_back_bt8, SETTINGS_LORA_DEV_EUI_SIZE));

        test_u8 = (uint8_t)simple_rand();
        memset(test_array_bt8, test_u8, SETTINGS_LORA_APP_EUI_SIZE);
        settings_set_lora_app_eui(test_array_bt8);
        settings_get_lora_app_eui(test_array_read_back_bt8);
        CHECK_EQUAL(0, memcmp(test_array_bt8, test_array_read_back_bt8, SETTINGS_LORA_APP_EUI_SIZE));

        uint8_t test_array_bt16[16];
        uint8_t test_array_read_back_bt16[16];
        test_u8 = (uint8_t)simple_rand();
        memset(test_array_bt16, test_u8, SETTINGS_LORA_APP_KEY_SIZE);
        settings_set_lora_app_key(test_array_bt16);
        settings_get_lora_app_key(test_array_read_back_bt16);
        CHECK_EQUAL(0, memcmp(test_array_bt16, test_array_read_back_bt16, SETTINGS_LORA_APP_KEY_SIZE));
    }
};

TEST(settings_test, set_get_p2p_key) {

    uint8_t test_array_read_back[SETTINGS_P2P_KEY_SIZE] = { 0 };

    uint8_t test_array_zero[SETTINGS_P2P_KEY_SIZE] = { 0 };
    settings_set_p2p_key(test_array_zero);
    settings_get_p2p_key(test_array_read_back);
    CHECK_EQUAL(0, memcmp(test_array_zero, test_array_read_back, SETTINGS_P2P_KEY_SIZE));

    uint8_t test_array_seq[SETTINGS_P2P_KEY_SIZE] = { 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
                                                      0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10 };
    settings_set_p2p_key(test_array_seq);
    settings_get_p2p_key(test_array_read_back);
    CHECK_EQUAL(0, memcmp(test_array_seq, test_array_read_back, SETTINGS_P2P_KEY_SIZE));
}

TEST(settings_test, set_get_is_p2p_encrypted) {
    bool init_state = settings_get_is_p2p_encrypted();
    settings_set_p2p_encrypted(!init_state);
    CHECK(init_state != settings_get_is_p2p_encrypted());
    settings_set_p2p_encrypted(init_state);
    CHECK(init_state == settings_get_is_p2p_encrypted());
}

TEST(settings_test, set_get_sleep_schedule) {
    uint8_t hour = 0;
    uint8_t minute = 0;

    settings_set_sleep_schedule_start(8, 30);
    settings_get_sleep_schedule_start(&hour, &minute);
    CHECK_EQUAL(8, hour);
    CHECK_EQUAL(30, minute);

    settings_set_sleep_schedule_duration_min(0);
    CHECK_EQUAL(0, settings_get_sleep_schedule_duration_min());

    settings_set_sleep_schedule_duration_min(120);
    CHECK_EQUAL(120, settings_get_sleep_schedule_duration_min());
}

TEST(settings_test, schedule_save_reload) {
    settings_set_sleep_schedule_start(23, 59);
    settings_set_sleep_schedule_duration_min(45);
    settings_save();

    settings_reload();

    uint8_t hour = 0;
    uint8_t minute = 0;
    settings_get_sleep_schedule_start(&hour, &minute);
    CHECK_EQUAL(23, hour);
    CHECK_EQUAL(59, minute);
    CHECK_EQUAL(45, settings_get_sleep_schedule_duration_min());
}

TEST(settings_test, set_get_basic) {
    for (uint32_t i = 0; i < 1000; i++) {
        _set_get_all_random();
    }
}

TEST(settings_test, set_get_full_page) {
    size_t flash_page_size = 2048;

    for (size_t i = 0; i < flash_page_size / sizeof(settings_t) + 1; i++) {
        settings_set_id_1(static_cast<uint32_t>(i));
        settings_save();
        settings_set_id_2(static_cast<uint32_t>(i + 1));
        settings_save();
    }

    settings_reload();
    CHECK_EQUAL(flash_page_size / sizeof(settings_t), settings_get_id_1());
    CHECK_EQUAL(flash_page_size / sizeof(settings_t) + 1, settings_get_id_2());
}

TEST(settings_test, save_reload) {
    settings_set_id_1(1);
    CHECK_EQUAL(1, settings_get_id_1());

    settings_set_id_2(2);
    CHECK_EQUAL(2, settings_get_id_2());

    settings_set_lora_frequency_hz(3);
    CHECK_EQUAL(3, settings_get_lora_frequency_hz());

    settings_set_lora_spreading_factor(7);
    CHECK_EQUAL(7, settings_get_lora_spreading_factor());

    settings_set_auto_wakeup_period_s(4);
    CHECK_EQUAL(4, settings_get_auto_wakeup_period_s());

    settings_set_save_trace_every_n(5);
    CHECK_EQUAL(5, settings_get_save_trace_every_n());

    settings_save();

    settings_reload();

    CHECK_EQUAL(1, settings_get_id_1());
    CHECK_EQUAL(2, settings_get_id_2());
    CHECK_EQUAL(3, settings_get_lora_frequency_hz());
    CHECK_EQUAL(7, settings_get_lora_spreading_factor());
    CHECK_EQUAL(4, settings_get_auto_wakeup_period_s());
    CHECK_EQUAL(5, settings_get_save_trace_every_n());
}

TEST(settings_test, init) {
    CHECK_FALSE(settings_init(nullptr));

    settings_io_t io;
    memset(&io, 0, sizeof(io));

    CHECK_FALSE(settings_init(&io));

    io.erase = _settings_erase;
    CHECK_FALSE(settings_init(&io));

    io.page_size = BSP_FLASH_SETTINGS_PAGE_SIZE;
    CHECK_FALSE(settings_init(&io));

    io.read = _settings_read;
    CHECK_FALSE(settings_init(&io));

    io.write = _settings_write;
    CHECK(settings_init(&io));

    settings_init(&SETTINGS_IO);
}

TEST(settings_test, init_no_default) {
    settings_io_t io = SETTINGS_IO;
    io.default_init_cb = nullptr;

    bsp_flash_settings_erase();
    CHECK_TRUE(settings_init(&io));

    _set_get_all_random();

    settings_reset();

    settings_init(&SETTINGS_IO);
}

TEST(settings_test, init_no_save) {
    settings_io_t io = SETTINGS_IO;
    io.save_request_cb = nullptr;

    CHECK_TRUE(settings_init(&io));

    _set_get_all_random();

    // Restore normal IO for teardown.
    settings_init(&SETTINGS_IO);
}

TEST(settings_test, test_bad_crc) {
    size_t flash_page_size = 2048;

    settings_init(&SETTINGS_IO);

    for (size_t i = 0; i < flash_page_size / sizeof(settings_t) + 1; i++) {
        settings_set_id_1(static_cast<uint32_t>(i));
        settings_save();
        settings_set_id_2(static_cast<uint32_t>(i + 1));
        settings_save();
    }

    uint8_t brocken_data[] = { 44 };
    bsp_flash_settings_write(50, brocken_data, sizeof(brocken_data));

    settings_reload();
    CHECK_EQUAL(flash_page_size / sizeof(settings_t), settings_get_id_1());
    CHECK_EQUAL(flash_page_size / sizeof(settings_t) + 1, settings_get_id_2());
}

TEST(settings_test, dummy_call) {
    settings_print();
}

TEST(settings_test, check_default_values) {
    settings_io_t io = SETTINGS_IO;
    io.save_request_cb = nullptr;

    CHECK_TRUE(settings_init(&io));

    CHECK_EQUAL(0, settings_get_id_1());
    CHECK_EQUAL(0, settings_get_id_2());
    CHECK_EQUAL(868000000, settings_get_lora_frequency_hz());
    CHECK_EQUAL(SETTINGS_LORA_SPREADING_FACTOR_DEFAULT, settings_get_lora_spreading_factor());
    CHECK_EQUAL(60, settings_get_auto_wakeup_period_s());
    CHECK_EQUAL(5, settings_get_save_trace_every_n());
    CHECK_EQUAL(1, settings_get_send_data_every_n());
    CHECK_EQUAL(0, settings_is_debug_output());
    CHECK_EQUAL(0, settings_get_is_lorawan_mode());
    CHECK_EQUAL(0, settings_get_is_p2p_encrypted());
    CHECK_EQUAL(0, settings_get_is_extended_packet());
    CHECK_EQUAL(0, settings_get_is_request_mode());
    CHECK_EQUAL(0, settings_get_gnss_mode());
    CHECK_EQUAL(8, settings_get_tx_power());
    CHECK_EQUAL(5, settings_get_lorawan_region_id());
    uint8_t hour = 1;
    uint8_t minute = 1;
    settings_get_sleep_schedule_start(&hour, &minute);
    CHECK_EQUAL(0, hour);
    CHECK_EQUAL(0, minute);
    CHECK_EQUAL(0, settings_get_sleep_schedule_duration_min());
    CHECK_EQUAL(0, settings_get_is_meshtastic_mode());
    CHECK_EQUAL(869525000, settings_get_meshtastic_frequency_hz());
    CHECK_EQUAL(0, settings_get_meshtastic_preset());
    CHECK_EQUAL(3, settings_get_meshtastic_hop_limit());
    uint8_t psk[SETTINGS_MESHTASTIC_PSK_MAX_SIZE] = { 0 };
    CHECK_EQUAL(1, settings_get_meshtastic_psk(psk));
    CHECK_EQUAL(1, psk[0]);
    char channel_name[SETTINGS_MESHTASTIC_CHANNEL_NAME_SIZE] = { 'x' };
    settings_get_meshtastic_channel_name(channel_name);
    STRCMP_EQUAL("", channel_name);

    // Restore normal IO for teardown.
    settings_init(&SETTINGS_IO);
}

TEST(settings_test, set_get_meshtastic) {
    settings_set_meshtastic_mode(true);
    CHECK_TRUE(settings_get_is_meshtastic_mode());

    settings_set_meshtastic_frequency_hz(906875000);
    CHECK_EQUAL(906875000, settings_get_meshtastic_frequency_hz());

    settings_set_meshtastic_preset(5);
    CHECK_EQUAL(5, settings_get_meshtastic_preset());

    settings_set_meshtastic_hop_limit(7);
    CHECK_EQUAL(7, settings_get_meshtastic_hop_limit());

    uint8_t psk[SETTINGS_MESHTASTIC_PSK_MAX_SIZE];
    for (size_t i = 0; i < sizeof(psk); i++) {
        psk[i] = static_cast<uint8_t>(0xA0 + i);
    }
    uint8_t psk_read_back[SETTINGS_MESHTASTIC_PSK_MAX_SIZE] = { 0 };
    settings_set_meshtastic_psk(psk, 16);
    CHECK_EQUAL(16, settings_get_meshtastic_psk(psk_read_back));
    MEMCMP_EQUAL(psk, psk_read_back, 16);
    CHECK_EQUAL(0, psk_read_back[16]);

    /* Oversized keys are clamped */
    settings_set_meshtastic_psk(psk, 64);
    CHECK_EQUAL(SETTINGS_MESHTASTIC_PSK_MAX_SIZE, settings_get_meshtastic_psk(psk_read_back));

    settings_set_meshtastic_psk(nullptr, 0);
    CHECK_EQUAL(0, settings_get_meshtastic_psk(psk_read_back));

    char channel_name[SETTINGS_MESHTASTIC_CHANNEL_NAME_SIZE] = { 0 };
    settings_set_meshtastic_channel_name("LongFast");
    settings_get_meshtastic_channel_name(channel_name);
    STRCMP_EQUAL("LongFast", channel_name);

    /* Names longer than 11 characters are truncated */
    settings_set_meshtastic_channel_name("ABCDEFGHIJKLMNOP");
    settings_get_meshtastic_channel_name(channel_name);
    STRCMP_EQUAL("ABCDEFGHIJK", channel_name);

    settings_set_meshtastic_channel_name(nullptr);
    settings_get_meshtastic_channel_name(channel_name);
    STRCMP_EQUAL("", channel_name);

    settings_set_meshtastic_channel_name("MyMesh");
    settings_save();
    settings_reload();
    CHECK_TRUE(settings_get_is_meshtastic_mode());
    CHECK_EQUAL(906875000, settings_get_meshtastic_frequency_hz());
    settings_get_meshtastic_channel_name(channel_name);
    STRCMP_EQUAL("MyMesh", channel_name);
}

/* Write a settings record in the layout used up to v2.1.x: the settings_t
 * fields before is_meshtastic_mode, signature 0xA55A, index, checksum, padding */
static void _write_v2_1_record(size_t record_index, settings_t const *p_settings) {
    const size_t SETTINGS_SIZE = offsetof(settings_t, is_meshtastic_mode);
    const size_t UNALIGNED = (SETTINGS_SIZE + 4U) % 8U;
    const size_t RECORD_SIZE = SETTINGS_SIZE + 4U + ((UNALIGNED > 0U) ? (8U - UNALIGNED) : 0U);

    std::vector<uint8_t> record(RECORD_SIZE, 0);
    memcpy(record.data(), p_settings, SETTINGS_SIZE);
    record[SETTINGS_SIZE] = 0x5A;
    record[SETTINGS_SIZE + 1U] = 0xA5;
    record[SETTINGS_SIZE + 2U] = static_cast<uint8_t>(record_index);
    uint8_t checksum = 0;
    for (size_t i = 0; i < SETTINGS_SIZE + 3U; i++) {
        checksum = static_cast<uint8_t>(checksum - record[i]);
    }
    record[SETTINGS_SIZE + 3U] = checksum;

    settings_get_io()->write(static_cast<uint32_t>(RECORD_SIZE * record_index),
                             record.data(),
                             static_cast<uint32_t>(record.size()));
}

TEST(settings_test, migrate_v2_1_settings) {
    settings_t old_settings;
    memset(&old_settings, 0, sizeof(old_settings));
    old_settings.id_1 = 1111;
    old_settings.lora_frequency_hz = 866000000;

    settings_get_io()->erase();
    _write_v2_1_record(0, &old_settings);

    /* The last valid record wins */
    old_settings.id_1 = 1234;
    old_settings.id_2 = 5678;
    old_settings.lora_frequency_hz = 915000000;
    old_settings.tx_power = 14;
    old_settings.is_p2p_encrypted = true;
    old_settings.lorawan_region_id = 8;
    old_settings.sleep_schedule_duration_min = 570;
    memset(old_settings.p2p_key, 0x5A, sizeof(old_settings.p2p_key));
    _write_v2_1_record(1, &old_settings);

    settings_reload();

    CHECK_EQUAL(1234, settings_get_id_1());
    CHECK_EQUAL(5678, settings_get_id_2());
    CHECK_EQUAL(915000000, settings_get_lora_frequency_hz());
    CHECK_EQUAL(14, settings_get_tx_power());
    CHECK_TRUE(settings_get_is_p2p_encrypted());
    CHECK_EQUAL(8, settings_get_lorawan_region_id());
    CHECK_EQUAL(570, settings_get_sleep_schedule_duration_min());
    uint8_t p2p_key[SETTINGS_P2P_KEY_SIZE] = { 0 };
    settings_get_p2p_key(p2p_key);
    MEMCMP_EQUAL(old_settings.p2p_key, p2p_key, sizeof(p2p_key));

    /* New fields get their defaults */
    CHECK_FALSE(settings_get_is_meshtastic_mode());
    CHECK_EQUAL(869525000, settings_get_meshtastic_frequency_hz());
    CHECK_EQUAL(3, settings_get_meshtastic_hop_limit());

    /* The page now holds a current layout record, so a second reload keeps the values */
    settings_reload();
    CHECK_EQUAL(1234, settings_get_id_1());
    CHECK_EQUAL(915000000, settings_get_lora_frequency_hz());
}

TEST(settings_test, migrate_v2_1_settings_bad_checksum) {
    settings_t old_settings;
    memset(&old_settings, 0, sizeof(old_settings));
    old_settings.id_1 = 1234;

    settings_get_io()->erase();
    _write_v2_1_record(0, &old_settings);
    settings_write_direct_to_spy_flash(0, 0x77); /* corrupt id_1 */

    settings_reload();

    CHECK_EQUAL(0, settings_get_id_1());
    CHECK_EQUAL(868000000, settings_get_lora_frequency_hz());
}

TEST(settings_test, test_bad_checksum_warning) {
    // setup() already wrote default settings at flash offset 0 with a valid signature.
    // Corrupt a data byte well inside settings_t (offset 4 = id_2[0]).
    // The signature lives at offset sizeof(settings_t) which is > 4, so it stays intact.
    // On reload the record will have a valid signature but a wrong checksum → LOG_WARNING.
    settings_write_direct_to_spy_flash(4, 0xAB);

    // Reload: record 0 has valid sig / bad checksum (line 166 is hit).
    // No other valid records → fallback to defaults.
    settings_reload();

    CHECK_EQUAL(0, settings_get_id_1());
    CHECK_EQUAL(0, settings_get_id_2());
}

static void _settings_write_noop(const size_t /*offset*/, const void * /*data*/, const size_t /*size*/) {
}

TEST(settings_test, test_write_verify_fail) {
    // Use an IO where write() is a no-op so the readback after save() always
    // returns stale (0xFF) data, making the compare fail → LOG_ERROR (line 221).
    settings_io_t io = SETTINGS_IO;
    io.write = _settings_write_noop;

    settings_init(&io);

    // Changing id_1 makes _storage differ from the stale flash content,
    // so settings_save() proceeds to write (noop) and then the readback
    // comparison fails.
    settings_set_id_1(42);
    settings_save();

    // Restore normal IO for teardown.
    settings_setup_io();
    settings_init(settings_get_io());
}
