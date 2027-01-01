#include "rf_test.h"

#include <bsp.h>
#include <string.h>

/* -------------------------------------------------------------------------- */

#define _SEQUENCE_SIZE (4U) /*<! Packet counter at the start of each payload */

/* Loko P2P defaults, except the TX power */
static const rf_test_config_t _DEFAULT = {
    .frequency_hz = 868000000UL,
    .power_dbm = 14,
    .spreading_factor = 12,
    .bandwidth_khz = 125,
    .coding_rate = 5,
    .preamble_len = 15,
    .payload_len = 25,
    .interval_ms = 1000,
};

static rf_test_io_t const *_io = NULL;
static rf_test_config_t _config;
static rf_test_status_t _status;
static bool _is_tx_busy = false;
static bool _is_first_packet = false;
static uint32_t _last_tx_start_ms = 0;
static uint8_t _payload[RF_TEST_PAYLOAD_MAX];

/* -------------------------------------------------------------------------- */

static rf_test_result_t _check_settable(bool is_in_range) {
    if (_io == NULL) {
        return RF_TEST_ERR_NOT_READY;
    }
    if (_status.mode != RF_TEST_MODE_IDLE) {
        return RF_TEST_ERR_BUSY;
    }
    return is_in_range ? RF_TEST_OK : RF_TEST_ERR_RANGE;
}

/* -------------------------------------------------------------------------- */

static rf_test_result_t _check_startable(void) {
    return _check_settable(true);
}

/* -------------------------------------------------------------------------- */

static void _send_next_packet(void) {
    uint32_t sequence = _status.packets_sent + _status.packets_failed;

    for (size_t i = 0; i < _config.payload_len; i++) {
        _payload[i] = (uint8_t)i;
    }
    for (size_t i = 0; (i < _SEQUENCE_SIZE) && (i < _config.payload_len); i++) {
        _payload[i] = (uint8_t)(sequence >> (8U * (_SEQUENCE_SIZE - 1U - i)));
    }

    _io->send(_payload, _config.payload_len);
    _is_tx_busy = true;
    _is_first_packet = false;
    _last_tx_start_ms = bsp_get_ticks();
}

/* -------------------------------------------------------------------------- */

void rf_test_init(rf_test_io_t const *p_io) {
    _io = p_io;
    _config = _DEFAULT;
    memset(&_status, 0, sizeof(_status));
    _is_tx_busy = false;
    _is_first_packet = false;
}

/* -------------------------------------------------------------------------- */

rf_test_config_t const *rf_test_get_config(void) {
    return &_config;
}

/* -------------------------------------------------------------------------- */

rf_test_status_t const *rf_test_get_status(void) {
    return &_status;
}

/* -------------------------------------------------------------------------- */

uint32_t rf_test_get_time_on_air_ms(void) {
    return (_io != NULL) ? _io->time_on_air_ms(&_config) : 0U;
}

/* -------------------------------------------------------------------------- */

rf_test_result_t rf_test_set_frequency_hz(uint32_t frequency_hz) {
    rf_test_result_t result =
        _check_settable((frequency_hz >= RF_TEST_FREQUENCY_MIN_HZ) && (frequency_hz <= RF_TEST_FREQUENCY_MAX_HZ));
    if (result == RF_TEST_OK) {
        _config.frequency_hz = frequency_hz;
    }
    return result;
}

/* -------------------------------------------------------------------------- */

rf_test_result_t rf_test_set_power_dbm(int32_t power_dbm) {
    rf_test_result_t result =
        _check_settable((power_dbm >= RF_TEST_POWER_MIN_DBM) && (power_dbm <= RF_TEST_POWER_MAX_DBM));
    if (result == RF_TEST_OK) {
        _config.power_dbm = (int8_t)power_dbm;
    }
    return result;
}

/* -------------------------------------------------------------------------- */

rf_test_result_t rf_test_set_spreading_factor(uint32_t spreading_factor) {
    rf_test_result_t result =
        _check_settable((spreading_factor >= RF_TEST_SF_MIN) && (spreading_factor <= RF_TEST_SF_MAX));
    if (result == RF_TEST_OK) {
        _config.spreading_factor = (uint8_t)spreading_factor;
    }
    return result;
}

/* -------------------------------------------------------------------------- */

rf_test_result_t rf_test_set_bandwidth_khz(uint32_t bandwidth_khz) {
    rf_test_result_t result =
        _check_settable((bandwidth_khz == 125U) || (bandwidth_khz == 250U) || (bandwidth_khz == 500U));
    if (result == RF_TEST_OK) {
        _config.bandwidth_khz = (uint16_t)bandwidth_khz;
    }
    return result;
}

/* -------------------------------------------------------------------------- */

rf_test_result_t rf_test_set_coding_rate(uint32_t coding_rate) {
    rf_test_result_t result = _check_settable((coding_rate >= RF_TEST_CR_MIN) && (coding_rate <= RF_TEST_CR_MAX));
    if (result == RF_TEST_OK) {
        _config.coding_rate = (uint8_t)coding_rate;
    }
    return result;
}

/* -------------------------------------------------------------------------- */

rf_test_result_t rf_test_set_preamble_len(uint32_t preamble_len) {
    rf_test_result_t result =
        _check_settable((preamble_len >= RF_TEST_PREAMBLE_MIN) && (preamble_len <= RF_TEST_PREAMBLE_MAX));
    if (result == RF_TEST_OK) {
        _config.preamble_len = (uint16_t)preamble_len;
    }
    return result;
}

/* -------------------------------------------------------------------------- */

rf_test_result_t rf_test_set_payload_len(uint32_t payload_len) {
    rf_test_result_t result =
        _check_settable((payload_len >= RF_TEST_PAYLOAD_MIN) && (payload_len <= RF_TEST_PAYLOAD_MAX));
    if (result == RF_TEST_OK) {
        _config.payload_len = (uint8_t)payload_len;
    }
    return result;
}

/* -------------------------------------------------------------------------- */

rf_test_result_t rf_test_set_interval_ms(uint32_t interval_ms) {
    rf_test_result_t result = _check_settable(true);
    if (result == RF_TEST_OK) {
        _config.interval_ms = interval_ms;
    }
    return result;
}

/* -------------------------------------------------------------------------- */

rf_test_result_t rf_test_start_packets(uint32_t count) {
    rf_test_result_t result = _check_startable();
    if (result != RF_TEST_OK) {
        return result;
    }

    _io->configure(&_config, _io->time_on_air_ms(&_config) + RF_TEST_TX_TIMEOUT_MARGIN);
    memset(&_status, 0, sizeof(_status));
    _status.mode = RF_TEST_MODE_PACKETS;
    _status.packets_requested = count;
    _is_tx_busy = false;
    _is_first_packet = true;
    rf_test_process();
    return RF_TEST_OK;
}

/* -------------------------------------------------------------------------- */

rf_test_result_t rf_test_start_continuous(void) {
    rf_test_result_t result = _check_startable();
    if (result != RF_TEST_OK) {
        return result;
    }

    _io->configure(&_config, 0);
    _io->start_continuous(&_config);
    memset(&_status, 0, sizeof(_status));
    _status.mode = RF_TEST_MODE_CONTINUOUS;
    return RF_TEST_OK;
}

/* -------------------------------------------------------------------------- */

rf_test_result_t rf_test_start_cw(void) {
    rf_test_result_t result = _check_startable();
    if (result != RF_TEST_OK) {
        return result;
    }

    _io->configure(&_config, 0);
    _io->start_cw(&_config);
    memset(&_status, 0, sizeof(_status));
    _status.mode = RF_TEST_MODE_CW;
    return RF_TEST_OK;
}

/* -------------------------------------------------------------------------- */

void rf_test_stop(void) {
    if (_io == NULL) {
        return;
    }

    _io->stop();
    _status.mode = RF_TEST_MODE_IDLE;
    _is_tx_busy = false;
}

/* -------------------------------------------------------------------------- */

void rf_test_process(void) {
    if ((_io == NULL) || (_status.mode != RF_TEST_MODE_PACKETS)) {
        return;
    }

    if (_is_tx_busy == true) {
        rf_test_tx_state_t state = _io->tx_state();
        if (state == RF_TEST_TX_BUSY) {
            return;
        }

        _is_tx_busy = false;
        if (state == RF_TEST_TX_DONE) {
            _status.packets_sent++;
        } else {
            _status.packets_failed++;
        }

        uint32_t packets_done = _status.packets_sent + _status.packets_failed;
        if ((_status.packets_requested != 0U) && (packets_done >= _status.packets_requested)) {
            rf_test_stop();
            return;
        }
    }

    if ((_is_first_packet == false) && ((bsp_get_ticks() - _last_tx_start_ms) < _config.interval_ms)) {
        return;
    }

    _send_next_packet();
}

/* -------------------------------------------------------------------------- */
