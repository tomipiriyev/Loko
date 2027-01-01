#include "settings.h"
#include <assert.h>
#include <stddef.h>
#include <string.h>

#define AUTO_SAVE_DATA     (1)
#define SETTINGS_SIGNATURE (0xA55B) /*<! Changed together with the record layout */
#define LOG_PREFIX         "SETTINGS: "

/* Records written by firmware up to v2.1.x: the settings_t fields before
 * is_meshtastic_mode, then signature, index and checksum, padded to 8 bytes. */
#define SETTINGS_SIGNATURE_V2_1   (0xA55A)
#define SETTINGS_V2_1_SIZE        (offsetof(settings_t, is_meshtastic_mode))
#define SETTINGS_V2_1_UNALIGNED   ((SETTINGS_V2_1_SIZE + 4U) % 8U)
#define SETTINGS_V2_1_RECORD_SIZE \
    (SETTINGS_V2_1_SIZE + 4U + ((SETTINGS_V2_1_UNALIGNED > 0U) ? (8U - SETTINGS_V2_1_UNALIGNED) : 0U))
#define _LOG(...)          LOG(LOG_MASK_DEBUG, LOG_COLOR(LOG_COLOR_PURPLE) LOG_PREFIX __VA_ARGS__)
#define _LOG_ARRAY(...)    LOG_DEBUG_ARRAY(LOG_PREFIX __VA_ARGS__)

static const settings_t _default = {
    .id_1 = 0,
    .id_2 = 0,
    .lora_frequency_hz = 868000000,
    .lora_spreading_factor = SETTINGS_LORA_SPREADING_FACTOR_DEFAULT,
    .auto_wakeup_period_s = 60,
    .save_trace_every_n = 5,
    .send_data_every_n = 1,
    .tx_power = 8,
    .gnss_mode = SETTINGS_GNSS_MODE_NORMAL,
    .debug_output = false,
    .is_lorawan_mode = false,
    .is_p2p_encrypted = false,
    .is_extended_packet = false,
    .is_request_mode = false,
    .lora_dev_eui = { 0x00 },
    .lora_app_eui = { 0x00 },
    .lora_app_key = { 0x00 },
    .p2p_key = { 0x00 },
    .lorawan_region_id = 5, /* LORAMAC_REGION_EU868, */
    .sleep_schedule_start_hour = 0,
    .sleep_schedule_start_minute = 0,
    .sleep_schedule_duration_min = 0,
    .is_meshtastic_mode = false,
    .meshtastic_frequency_hz = 869525000, /* EU_868, default LongFast channel */
    .meshtastic_preset = 0,               /* MESHTASTIC_PRESET_LONG_FAST */
    .meshtastic_hop_limit = 3,
    .meshtastic_psk_size = 1,
    .meshtastic_psk = { 0x01 }, /* Meshtastic default key */
    .meshtastic_channel_name = { 0 },
};

#define UNALIGNED_BYTES ((sizeof(settings_t) + 4) % 8)
typedef struct PACKED {
    settings_t settings;
    uint16_t signature;
    uint8_t index;
    uint8_t checksum;
    uint8_t __align8_dummy[UNALIGNED_BYTES > 0 ? (8 - UNALIGNED_BYTES) : 0];
} __packed settings_packet_t;

#define SETTINGS_CHECKSUM_BLOCK_SIZE ((size_t)&((settings_packet_t *)NULL)->checksum)

static settings_packet_t _storage;
static const settings_io_t *_io = NULL;

#if defined(static_assert)
static_assert((sizeof(settings_packet_t) % 8) == 0);
#endif
/* -------------------------------------------------------------------------- */

static uint8_t _checksum(uint8_t const *ptr, size_t size) {
    uint8_t chk = 0;

    for (size_t i = 0; i < size; i++) {
        chk -= ptr[i];
    }

    return chk;
}

/* -------------------------------------------------------------------------- */

static void _save_request(void) {
    if (_io->save_request_cb != NULL) {
        _io->save_request_cb();
    }
}

/* -------------------------------------------------------------------------- */

void settings_print(void) {
    _LOG("Settings packet size %d, packet size %d", sizeof(_storage.settings), sizeof(_storage));

    _LOG("\t.id_1 = %" PRIu32, _storage.settings.id_1);
    _LOG("\t.id_2 = %" PRIu32, _storage.settings.id_2);
    _LOG("\t.lora_frequency_hz = %" PRIu32, _storage.settings.lora_frequency_hz);
    _LOG("\t.lora_spreading_factor = %d", _storage.settings.lora_spreading_factor);
    _LOG("\t.auto_wakeup_period_s = %" PRIu32, _storage.settings.auto_wakeup_period_s);
    _LOG("\t.save_trace_every_n = %" PRIu32, _storage.settings.save_trace_every_n);
    _LOG("\t.send_data_every_n = %" PRIu32, _storage.settings.send_data_every_n);
    _LOG("\t.tx_power = %" PRIi32, (int32_t)_storage.settings.tx_power);
    _LOG("\t.gnss_mode = %" PRIi32, _storage.settings.gnss_mode);
    _LOG("\t.is_lorawan_mode = %d", _storage.settings.is_lorawan_mode);
    _LOG("\t.debug_output = %" PRIi32, _storage.settings.debug_output);
    _LOG("\t.is_p2p_encrypted = %d", _storage.settings.is_p2p_encrypted);
    _LOG("\t.is_extended_packet = %d", _storage.settings.is_extended_packet);
    _LOG("\t.is_request_mode = %d", _storage.settings.is_request_mode);
    _LOG("\t.lorawan_region_id = %d", _storage.settings.lorawan_region_id);
    _LOG("\t.sleep_schedule_start = %02d:%02d",
         _storage.settings.sleep_schedule_start_hour,
         _storage.settings.sleep_schedule_start_minute);
    _LOG("\t.sleep_schedule_duration_min = %d", _storage.settings.sleep_schedule_duration_min);
    _LOG("\t.meshtastic: mode %d, %" PRIu32 " Hz, preset %d, hops %d, psk size %d, channel '%.11s'",
         _storage.settings.is_meshtastic_mode,
         _storage.settings.meshtastic_frequency_hz,
         _storage.settings.meshtastic_preset,
         _storage.settings.meshtastic_hop_limit,
         _storage.settings.meshtastic_psk_size,
         _storage.settings.meshtastic_channel_name);
    LOG_DEBUG_ARRAY("\t.lora_dev_eui", _storage.settings.lora_dev_eui, sizeof(_storage.settings.lora_dev_eui));
    LOG_DEBUG_ARRAY("\t.lora_app_eui", _storage.settings.lora_app_eui, sizeof(_storage.settings.lora_app_eui));
    LOG_DEBUG_ARRAY("\t.lora_app_key", _storage.settings.lora_app_key, sizeof(_storage.settings.lora_app_key));
    LOG_DEBUG_ARRAY("\t.p2p_key", _storage.settings.p2p_key, sizeof(_storage.settings.p2p_key));
}

/* -------------------------------------------------------------------------- */

/* Copy the last valid v2.1.x record over the start of p_settings, so devices
 * keep their configuration after a firmware update. */
static bool _load_v2_1_settings(settings_t *p_settings) {
    uint8_t record[SETTINGS_V2_1_RECORD_SIZE];
    const size_t max_records = _io->page_size / sizeof(record);
    bool is_found = false;

    for (size_t i = 0; i < max_records; i++) {
        _io->read((uint32_t)(sizeof(record) * i), record, (uint32_t)sizeof(record));
        uint16_t signature = (uint16_t)(record[SETTINGS_V2_1_SIZE] | (record[SETTINGS_V2_1_SIZE + 1U] << 8));
        uint8_t checksum = record[SETTINGS_V2_1_SIZE + 3U];

        if ((signature == SETTINGS_SIGNATURE_V2_1) && (checksum == _checksum(record, SETTINGS_V2_1_SIZE + 3U))) {
            memcpy(p_settings, record, SETTINGS_V2_1_SIZE);
            is_found = true;
        }
    }

    return is_found;
}

/* -------------------------------------------------------------------------- */

void settings_reset(void) {
    if (_io == NULL) {
        LOG_ERROR(LOG_PREFIX "Cannot reset before settings_init");
        return;
    }

    memcpy(&_storage.settings, &_default, sizeof(settings_t));

    if (_io->default_init_cb != NULL) {
        _io->default_init_cb(&_storage.settings);
    }

    _storage.signature = SETTINGS_SIGNATURE;
    _storage.index = 0;
    _storage.checksum = _checksum((const uint8_t *)&_storage, SETTINGS_CHECKSUM_BLOCK_SIZE);
    _io->erase();
    _io->write(0, (uint8_t *)&_storage, sizeof(_storage));

    LOG_WARNING(LOG_PREFIX "\r\n\r\n\r\n\t\t!!!Settings reset to default!!!\r\n\r\n");
}

/* -------------------------------------------------------------------------- */

bool settings_init(const settings_io_t *io) {
    if (io == NULL) {
        LOG_ERROR("Invalid pointer on settings interface");
        return false;
    }

    if (io->erase == NULL) {
        LOG_ERROR("Invalid pointer on settings erase interface");
        return false;
    }

    if (io->page_size == 0) {
        LOG_ERROR("Invalid page_size");
        return false;
    }

    if (io->read == NULL) {
        LOG_ERROR("Invalid pointer on settings read interface");
        return false;
    }

    if (io->write == NULL) {
        LOG_ERROR("Invalid pointer on settings write interface");
        return false;
    }

    _io = io;
    settings_reload();

    return true;
}

/* -------------------------------------------------------------------------- */

void settings_reload(void) {
    if (_io == NULL) {
        LOG_ERROR(LOG_PREFIX "Cannot reload before settings_init");
        return;
    }

    settings_packet_t storage_dump = { 0 };

    const size_t max_records = _io->page_size / sizeof(settings_packet_t);

    size_t last_valid_record = max_records;

    _LOG("Settings records per page %d", last_valid_record);

    for (size_t i = 0; i < max_records; i++) {
        _io->read(sizeof(settings_packet_t) * i, &storage_dump, sizeof(settings_packet_t));
        //_LOG("Record #%d, Signature 0x%04x", i, storage_ptr[i].signature);

        if (storage_dump.signature == SETTINGS_SIGNATURE) {
            uint8_t checksum = _checksum((const uint8_t *)&storage_dump, SETTINGS_CHECKSUM_BLOCK_SIZE);
            //_LOG("Checksum expected 0x%02X, calculated 0x%02x", storage_ptr[i].checksum, checksum);

            if (storage_dump.checksum == checksum) {
                last_valid_record = i;
            } else {
                LOG_WARNING(LOG_PREFIX "Found bad checksum settings record %d", i);
            }
        }
    }

    if (last_valid_record < max_records) {
        _io->read(sizeof(settings_packet_t) * last_valid_record, &_storage, sizeof(settings_packet_t));
        _LOG("load successful, index %d", last_valid_record);
    } else {
        memcpy(&_storage.settings, &_default, sizeof(settings_t));

        bool is_migrated = _load_v2_1_settings(&_storage.settings);
        if ((is_migrated == false) && (_io->default_init_cb != NULL)) {
            _io->default_init_cb(&_storage.settings);
        }

        _storage.signature = SETTINGS_SIGNATURE;
        _storage.index = 0;
        _storage.checksum = _checksum((const uint8_t *)&_storage, SETTINGS_CHECKSUM_BLOCK_SIZE);
        _io->erase();
        _io->write(0, (uint8_t *)&_storage, sizeof(_storage));
        if (is_migrated == true) {
            LOG_WARNING(LOG_PREFIX "Settings migrated from the v2.1 layout");
        } else {
            LOG_WARNING(LOG_PREFIX "\r\n\r\n\r\n\t\t!!!Settings not found or structure changed, using default!!!\r\n\r\n");
        }
    }

    settings_print();
}

/* -------------------------------------------------------------------------- */

void settings_save(void) {
    if (_io == NULL) {
        LOG_ERROR(LOG_PREFIX "Cannot save before settings_init");
        return;
    }

    settings_packet_t storage_last = { 0 };
    _io->read(sizeof(settings_packet_t) * _storage.index, &storage_last, sizeof(settings_packet_t));

    if (memcmp(&_storage.settings, &storage_last.settings, sizeof(_storage.settings)) != 0) {
        _storage.index++;
        const size_t max_records = _io->page_size / sizeof(settings_packet_t);

        if (_storage.index >= max_records) {
            _storage.index = 0;
            _LOG("Erase settings");
            _io->erase();
        }

        _storage.checksum = _checksum((const uint8_t *)&_storage, SETTINGS_CHECKSUM_BLOCK_SIZE);

        bool is_matched = false;

        size_t offset = sizeof(_storage) * _storage.index;
        LOG_DEBUG("Write offset 0x%X, size 0x%x", offset, sizeof(_storage));
        _LOG("save, id %d", _storage.index);

        _io->write(offset, (uint8_t *)&_storage, sizeof(_storage));
        _io->read(sizeof(settings_packet_t) * _storage.index, &storage_last, sizeof(settings_packet_t));
        is_matched = memcmp(&_storage, &storage_last, sizeof(_storage)) == 0;

        if (!is_matched) {
            LOG_ERROR("Settings Compare failed after write");
        }
    } else {
        _LOG("no need save");
    }
}

/* -------------------------------------------------------------------------- */

uint32_t settings_get_id_1(void) {
    return _storage.settings.id_1;
}

/* -------------------------------------------------------------------------- */

void settings_set_id_1(uint32_t id_1) {
    _LOG("Set .id_1 = %ld(0x%lX)", id_1, id_1);
    _storage.settings.id_1 = id_1;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

uint32_t settings_get_id_2(void) {
    return _storage.settings.id_2;
}

/* -------------------------------------------------------------------------- */

void settings_set_id_2(uint32_t id_2) {
    _LOG("Set .id_2 = %ld(0x%lX)", id_2, id_2);
    _storage.settings.id_2 = id_2;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

uint32_t settings_get_lora_frequency_hz(void) {
    return _storage.settings.lora_frequency_hz;
}

/* -------------------------------------------------------------------------- */

void settings_set_lora_frequency_hz(uint32_t lora_frequency_hz) {
    _LOG("Set .lora_frequency_hz = %ld(0x%lX)", lora_frequency_hz, lora_frequency_hz);
    _storage.settings.lora_frequency_hz = lora_frequency_hz;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

uint8_t settings_get_lora_spreading_factor(void) {
    return _storage.settings.lora_spreading_factor;
}

/* -------------------------------------------------------------------------- */

void settings_set_lora_spreading_factor(uint8_t lora_spreading_factor) {
    _LOG("Set .lora_spreading_factor = %d", lora_spreading_factor);
    _storage.settings.lora_spreading_factor = lora_spreading_factor;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

uint32_t settings_get_auto_wakeup_period_s(void) {
    return _storage.settings.auto_wakeup_period_s;
}

/* -------------------------------------------------------------------------- */

void settings_set_auto_wakeup_period_s(uint32_t auto_wakeup_period_s) {
    _LOG("Set .auto_wakeup_period_s = %ld(0x%lX)", auto_wakeup_period_s, auto_wakeup_period_s);
    _storage.settings.auto_wakeup_period_s = auto_wakeup_period_s;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

uint32_t settings_get_save_trace_every_n(void) {
    return _storage.settings.save_trace_every_n;
}

/* -------------------------------------------------------------------------- */

void settings_set_save_trace_every_n(uint32_t save_trace_every_n) {
    _LOG("Set .save_trace_every_n = %ld(0x%lX)", save_trace_every_n, save_trace_every_n);
    _storage.settings.save_trace_every_n = save_trace_every_n;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

uint32_t settings_get_send_data_every_n(void) {
    return _storage.settings.send_data_every_n;
}

/* -------------------------------------------------------------------------- */

void settings_set_send_data_every_n(uint32_t send_data_every_n) {
    _LOG("Set .send_data_every_n = %ld(0x%lX)", send_data_every_n, send_data_every_n);
    _storage.settings.send_data_every_n = send_data_every_n;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

bool settings_get_is_lorawan_mode(void) {
    return _storage.settings.is_lorawan_mode;
}

/* -------------------------------------------------------------------------- */

void settings_set_lorawan_mode(bool is_lorawan_mode) {
    _LOG("Set .is_lorawan_mode = %d", is_lorawan_mode);
    _storage.settings.is_lorawan_mode = is_lorawan_mode;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}
/* -------------------------------------------------------------------------- */

bool settings_get_is_p2p_encrypted(void) {
    return _storage.settings.is_p2p_encrypted;
}

/* -------------------------------------------------------------------------- */

void settings_set_p2p_encrypted(bool is_p2p_encrypted) {
    _LOG("Set .is_p2p_encrypted = %d", is_p2p_encrypted);
    _storage.settings.is_p2p_encrypted = is_p2p_encrypted;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

void settings_get_lora_dev_eui(uint8_t lora_dev_eui[SETTINGS_LORA_DEV_EUI_SIZE]) {
    memcpy(lora_dev_eui, &_storage.settings.lora_dev_eui, sizeof(_storage.settings.lora_dev_eui));
}

/* -------------------------------------------------------------------------- */

void settings_set_lora_dev_eui(const uint8_t lora_dev_eui[SETTINGS_LORA_DEV_EUI_SIZE]) {

    LOG_DEBUG_ARRAY_BLUE("Set .lora_dev_eui", lora_dev_eui, SETTINGS_LORA_DEV_EUI_SIZE);
    memcpy(&_storage.settings.lora_dev_eui, lora_dev_eui, sizeof(_storage.settings.lora_dev_eui));

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

void settings_get_lora_app_eui(uint8_t lora_app_eui[SETTINGS_LORA_APP_EUI_SIZE]) {
    memcpy(lora_app_eui, &_storage.settings.lora_app_eui, sizeof(_storage.settings.lora_app_eui));
}

/* -------------------------------------------------------------------------- */

void settings_set_lora_app_eui(const uint8_t lora_app_eui[SETTINGS_LORA_APP_EUI_SIZE]) {

    LOG_DEBUG_ARRAY_BLUE("Set .lora_app_eui", lora_app_eui, SETTINGS_LORA_APP_EUI_SIZE);
    memcpy(&_storage.settings.lora_app_eui, lora_app_eui, sizeof(_storage.settings.lora_app_eui));

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

void settings_get_lora_app_key(uint8_t lora_app_key[SETTINGS_LORA_APP_KEY_SIZE]) {
    memcpy(lora_app_key, &_storage.settings.lora_app_key, sizeof(_storage.settings.lora_app_key));
}

/* -------------------------------------------------------------------------- */

void settings_set_lora_app_key(const uint8_t lora_app_key[SETTINGS_LORA_APP_KEY_SIZE]) {

    LOG_DEBUG_ARRAY_BLUE("Set .lora_app_key", lora_app_key, SETTINGS_LORA_APP_KEY_SIZE);
    memcpy(&_storage.settings.lora_app_key, lora_app_key, sizeof(_storage.settings.lora_app_key));

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

void settings_get_p2p_key(uint8_t p2p_key[SETTINGS_P2P_KEY_SIZE]) {
    memcpy(p2p_key, &_storage.settings.p2p_key, sizeof(_storage.settings.p2p_key));
}

/* -------------------------------------------------------------------------- */

void settings_set_p2p_key(const uint8_t p2p_key[SETTINGS_P2P_KEY_SIZE]) {

    LOG_DEBUG_ARRAY_BLUE("Set .lora_app_key", p2p_key, SETTINGS_P2P_KEY_SIZE);
    memcpy(&_storage.settings.p2p_key, p2p_key, sizeof(_storage.settings.p2p_key));

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

bool settings_is_debug_output(void) {
    return _storage.settings.debug_output;
}

/* -------------------------------------------------------------------------- */

void settings_set_debug_output(bool is_debug_output) {

    _LOG("Set .debug_output = %ld", is_debug_output);
    _storage.settings.debug_output = is_debug_output;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

void settings_set_extended_packet(bool is_extended_packet) {
    _LOG("Set .is_extended_packet = %d", is_extended_packet);
    _storage.settings.is_extended_packet = is_extended_packet;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

bool settings_get_is_extended_packet(void) {
    return _storage.settings.is_extended_packet;
}

/* -------------------------------------------------------------------------- */

void settings_set_request_mode(bool is_request_mode) {
    _LOG("Set .is_request_mode = %d", is_request_mode);
    _storage.settings.is_request_mode = is_request_mode;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

bool settings_get_is_request_mode(void) {
    return _storage.settings.is_request_mode;
}

/* -------------------------------------------------------------------------- */

void settings_set_gnss_mode(settings_gnss_mode_t gnss_mode) {
    _LOG("Set .gnss_mode = %d", gnss_mode);
    _storage.settings.gnss_mode = gnss_mode;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

settings_gnss_mode_t settings_get_gnss_mode(void) {
    return _storage.settings.gnss_mode;
}

/* -------------------------------------------------------------------------- */

void settings_set_tx_power(int8_t tx_power) {
    _LOG("Set .tx_power = %d", tx_power);
    _storage.settings.tx_power = tx_power;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

int8_t settings_get_tx_power(void) {
    return _storage.settings.tx_power;
}

/* -------------------------------------------------------------------------- */

void settings_set_lorawan_region_id(uint8_t lorawan_region_id) {
    _LOG("Set .lorawan_region_id = %d", lorawan_region_id);
    _storage.settings.lorawan_region_id = lorawan_region_id;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

uint8_t settings_get_lorawan_region_id(void) {
    return _storage.settings.lorawan_region_id;
}

/* -------------------------------------------------------------------------- */

void settings_set_sleep_schedule_start(uint8_t hour, uint8_t minute) {
    _LOG("Set .sleep_schedule_start = %02d:%02d", hour, minute);
    _storage.settings.sleep_schedule_start_hour = hour;
    _storage.settings.sleep_schedule_start_minute = minute;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

void settings_get_sleep_schedule_start(uint8_t *hour, uint8_t *minute) {
    if (hour != NULL) {
        *hour = _storage.settings.sleep_schedule_start_hour;
    }
    if (minute != NULL) {
        *minute = _storage.settings.sleep_schedule_start_minute;
    }
}

/* -------------------------------------------------------------------------- */

void settings_set_sleep_schedule_duration_min(uint16_t duration_min) {
    _LOG("Set .sleep_schedule_duration_min = %d", duration_min);
    _storage.settings.sleep_schedule_duration_min = duration_min;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

uint16_t settings_get_sleep_schedule_duration_min(void) {
    return _storage.settings.sleep_schedule_duration_min;
}

/* -------------------------------------------------------------------------- */

void settings_set_meshtastic_mode(bool is_meshtastic_mode) {
    _LOG("Set .is_meshtastic_mode = %d", is_meshtastic_mode);
    _storage.settings.is_meshtastic_mode = is_meshtastic_mode;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

bool settings_get_is_meshtastic_mode(void) {
    return _storage.settings.is_meshtastic_mode;
}

/* -------------------------------------------------------------------------- */

void settings_set_meshtastic_frequency_hz(uint32_t frequency_hz) {
    _LOG("Set .meshtastic_frequency_hz = %" PRIu32, frequency_hz);
    _storage.settings.meshtastic_frequency_hz = frequency_hz;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

uint32_t settings_get_meshtastic_frequency_hz(void) {
    return _storage.settings.meshtastic_frequency_hz;
}

/* -------------------------------------------------------------------------- */

void settings_set_meshtastic_preset(uint8_t preset) {
    _LOG("Set .meshtastic_preset = %d", preset);
    _storage.settings.meshtastic_preset = preset;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

uint8_t settings_get_meshtastic_preset(void) {
    return _storage.settings.meshtastic_preset;
}

/* -------------------------------------------------------------------------- */

void settings_set_meshtastic_hop_limit(uint8_t hop_limit) {
    _LOG("Set .meshtastic_hop_limit = %d", hop_limit);
    _storage.settings.meshtastic_hop_limit = hop_limit;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

uint8_t settings_get_meshtastic_hop_limit(void) {
    return _storage.settings.meshtastic_hop_limit;
}

/* -------------------------------------------------------------------------- */

void settings_set_meshtastic_psk(const uint8_t *p_psk, uint8_t size) {
    if (size > SETTINGS_MESHTASTIC_PSK_MAX_SIZE) {
        size = SETTINGS_MESHTASTIC_PSK_MAX_SIZE;
    }

    _LOG("Set .meshtastic_psk_size = %d", size);
    memset(_storage.settings.meshtastic_psk, 0, sizeof(_storage.settings.meshtastic_psk));
    if ((p_psk != NULL) && (size > 0U)) {
        memcpy(_storage.settings.meshtastic_psk, p_psk, size);
    }
    _storage.settings.meshtastic_psk_size = size;

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

uint8_t settings_get_meshtastic_psk(uint8_t psk[SETTINGS_MESHTASTIC_PSK_MAX_SIZE]) {
    memcpy(psk, _storage.settings.meshtastic_psk, sizeof(_storage.settings.meshtastic_psk));
    return _storage.settings.meshtastic_psk_size;
}

/* -------------------------------------------------------------------------- */

void settings_set_meshtastic_channel_name(const char *p_name) {
    char *p_stored = _storage.settings.meshtastic_channel_name;
    memset(p_stored, 0, SETTINGS_MESHTASTIC_CHANNEL_NAME_SIZE);
    for (size_t i = 0; (p_name != NULL) && (i < (SETTINGS_MESHTASTIC_CHANNEL_NAME_SIZE - 1U)) && (p_name[i] != '\0');
         i++) {
        p_stored[i] = p_name[i];
    }
    _LOG("Set .meshtastic_channel_name = %s", p_stored);

#if AUTO_SAVE_DATA == 1
    _save_request();
#endif
}

/* -------------------------------------------------------------------------- */

void settings_get_meshtastic_channel_name(char name[SETTINGS_MESHTASTIC_CHANNEL_NAME_SIZE]) {
    memcpy(name, _storage.settings.meshtastic_channel_name, SETTINGS_MESHTASTIC_CHANNEL_NAME_SIZE);
    name[SETTINGS_MESHTASTIC_CHANNEL_NAME_SIZE - 1U] = '\0';
}
