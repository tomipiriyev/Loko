#include "subghz_phy_app.h"
#include "bsp.h"
#include "bsp_subghz.h"
#include "radio.h"
#include "radio_driver.h"
#include <stdbool.h>
#include <string.h>

/* -------------------------------------------------------------------------- */
#if 0
#    define _ENTRY_TRACE(...) LOG_DEBUG(LOG_COLOR(LOG_COLOR_RED) "ENTERED TO SUBGHZ Event: %s", __FUNCTION__)
#else
#    define _ENTRY_TRACE(...)
#endif

#define MAX_RX_PAYLOAD_SIZE      32
#define LORA_SYNCWORD_REG_ADDR   (0x0740U) /* REG_LR_SYNCWORD, MSB first */
#define LORA_TX_CONFIG_TIMEOUT   (5000U)
#define LORA_TX_DONE_TIMEOUT_MS  (7000U)
/* -------------------------------------------------------------------------- */

static volatile bool _is_sent = false;
static volatile bool _is_timeout = false;
static volatile size_t _rx_size = 0;
static uint8_t _rx_payload[MAX_RX_PAYLOAD_SIZE] = { 0 };

/* -------------------------------------------------------------------------- */

static void _on_tx_done(void) {
    _ENTRY_TRACE();
    _is_sent = true;
}

/* -------------------------------------------------------------------------- */

static void _on_rx_done(uint8_t *p_payload, uint16_t size, int16_t rssi, int8_t lora_snr_fsk_cfo) {
    (void)rssi;
    (void)lora_snr_fsk_cfo;

    LOG_DEBUG(LOG_COLOR(LOG_COLOR_GREEN) "LoRa Received data, size: %u, RSSI: %d, SNR/CFO: %d",
              size,
              rssi,
              lora_snr_fsk_cfo);
    LOG_DEBUG_ARRAY_GREEN("RX-Data", p_payload, size);

    if (_rx_size != 0) {
        LOG_WARNING("Previous RX data is not processed yet, dropping new data");
        return;
    }

    if (size <= sizeof(_rx_payload)) {
        memcpy(_rx_payload, p_payload, size);
        _rx_size = size;
    }
}

/* -------------------------------------------------------------------------- */

static void _on_tx_timeout(void) {
    _ENTRY_TRACE();
    _is_timeout = true;
}

/* -------------------------------------------------------------------------- */

static void _on_rx_timeout(void) {
    _ENTRY_TRACE();
}

/* -------------------------------------------------------------------------- */

static void _on_rx_error(void) {
    _ENTRY_TRACE();
}

/* -------------------------------------------------------------------------- */

void subghz_radio_init_core(uint32_t freq_hz) {
    _rx_size = 0;

    static /* const */ RadioEvents_t RADIO_EVENTS = {
        .TxDone = _on_tx_done,
        .TxTimeout = _on_tx_timeout,
        .RxDone = _on_rx_done,
        .RxTimeout = _on_rx_timeout,
        .RxError = _on_rx_error,
        .FhssChangeChannel = NULL,
        .CadDone = NULL,
    };

    Radio.Init(&RADIO_EVENTS);
    Radio.SetChannel(freq_hz);
}

/* -------------------------------------------------------------------------- */

void subghz_radio_deinit(void) {
    subghz_deinit();
}

/* -------------------------------------------------------------------------- */

void subghz_radio_init_rx(uint8_t spreading_factor) {
    LOG_DEBUG("LoRa RX init...");
    uint32_t bandwidth = LORA_BANDWIDTH;
    uint32_t datarate = spreading_factor;
    uint8_t coderate = LORA_CODINGRATE;
    uint16_t preamble_len = LORA_PREAMBLE_LENGTH;
    uint16_t symb_timeout = LORA_SYMBOL_TIMEOUT;
    bool fix_len = LORA_FIX_LENGTH_PAYLOAD_ON;
    uint8_t payload_len = 0;
    bool crc_on = true;
    bool freq_hop_on = false;
    uint8_t hop_period = 0;
    bool iq_inverted = LORA_IQ_INVERSION_ON;
    bool rx_continuous = true;

    _rx_size = 0;

    Radio.SetRxConfig(MODEM_LORA,
                      bandwidth,
                      datarate,
                      coderate,
                      0,
                      preamble_len,
                      symb_timeout,
                      fix_len,
                      payload_len,
                      crc_on,
                      freq_hop_on,
                      hop_period,
                      iq_inverted,
                      rx_continuous);
    Radio.Rx(0);

    LOG_DEBUG("Started LoRa RX, waiting for data...");
}

/* -------------------------------------------------------------------------- */

size_t subghz_radio_get_rx_data(void *p_rx_data, size_t max_size) {

    subghz_interrupt_handler();

    if (_rx_size == 0) {
        return 0;
    }

    size_t copy_size = _rx_size > max_size ? max_size : _rx_size;
    memcpy(p_rx_data, _rx_payload, copy_size);
    _rx_size = 0;

    return copy_size;
}

/* -------------------------------------------------------------------------- */

static void _set_tx_config(int8_t tx_power,
                           uint32_t bandwidth,
                           uint32_t datarate,
                           uint8_t coderate,
                           uint16_t preamble_len,
                           uint32_t timeout_ms) {
    uint32_t fdev = 0;
    bool fix_len = LORA_FIX_LENGTH_PAYLOAD_ON;
    bool crc_on = true;
    bool freq_hop_on = false;
    uint8_t hop_period = 0;
    bool iq_inverted = LORA_IQ_INVERSION_ON;

    Radio.SetTxConfig(MODEM_LORA,
                      tx_power,
                      fdev,
                      bandwidth,
                      datarate,
                      coderate,
                      preamble_len,
                      fix_len,
                      crc_on,
                      freq_hop_on,
                      hop_period,
                      iq_inverted,
                      timeout_ms);
}

/* -------------------------------------------------------------------------- */

static app_lora_result_t _send_and_wait(const uint8_t *p_data, size_t size) {
    subghz_radio_send_async(p_data, size);

    size_t ts = bsp_get_ticks();

    while ((_is_sent == false) && (_is_timeout == false)) {
        bsp_lp_sleep();

        if ((bsp_get_ticks() - ts) > LORA_TX_DONE_TIMEOUT_MS) {
            break;
        }
    }

    return _is_sent == false ? SUBGHZ_APP_RESULT_ERROR : SUBGHZ_APP_RESULT_OK;
}

/* -------------------------------------------------------------------------- */

app_lora_result_t subghz_radio_send_block(const uint8_t *p_data,
                                          size_t size,
                                          int8_t tx_power,
                                          uint8_t spreading_factor) {
    _set_tx_config(tx_power, LORA_BANDWIDTH, spreading_factor, LORA_CODINGRATE, LORA_PREAMBLE_LENGTH, LORA_TX_CONFIG_TIMEOUT);

    return _send_and_wait(p_data, size);
}

/* -------------------------------------------------------------------------- */

app_lora_result_t subghz_radio_send_block_modulated(const uint8_t *p_data,
                                                    size_t size,
                                                    int8_t tx_power,
                                                    app_lora_modulation_t const *p_modulation) {
    _set_tx_config(tx_power,
                   p_modulation->bandwidth,
                   p_modulation->spreading_factor,
                   p_modulation->coding_rate,
                   p_modulation->preamble_len,
                   LORA_TX_CONFIG_TIMEOUT);

    /* SetTxConfig applies the driver's sync word: override it for this transmission, then restore it */
    uint8_t sync_word_msb = Radio.Read(LORA_SYNCWORD_REG_ADDR);
    uint8_t sync_word_lsb = Radio.Read(LORA_SYNCWORD_REG_ADDR + 1U);
    Radio.Write(LORA_SYNCWORD_REG_ADDR, (uint8_t)(p_modulation->sync_word >> 8));
    Radio.Write(LORA_SYNCWORD_REG_ADDR + 1U, (uint8_t)p_modulation->sync_word);

    app_lora_result_t result = _send_and_wait(p_data, size);

    Radio.Write(LORA_SYNCWORD_REG_ADDR, sync_word_msb);
    Radio.Write(LORA_SYNCWORD_REG_ADDR + 1U, sync_word_lsb);

    return result;
}

/* -------------------------------------------------------------------------- */

uint32_t subghz_radio_random(void) {
    return Radio.Random();
}

/* -------------------------------------------------------------------------- */

void subghz_radio_set_tx_config(int8_t tx_power, app_lora_modulation_t const *p_modulation, uint32_t timeout_ms) {
    _set_tx_config(tx_power,
                   p_modulation->bandwidth,
                   p_modulation->spreading_factor,
                   p_modulation->coding_rate,
                   p_modulation->preamble_len,
                   timeout_ms);
}

/* -------------------------------------------------------------------------- */

uint32_t subghz_radio_time_on_air_ms(app_lora_modulation_t const *p_modulation, uint8_t payload_len) {
    return Radio.TimeOnAir(MODEM_LORA,
                           p_modulation->bandwidth,
                           p_modulation->spreading_factor,
                           p_modulation->coding_rate,
                           p_modulation->preamble_len,
                           LORA_FIX_LENGTH_PAYLOAD_ON,
                           payload_len,
                           true);
}

/* -------------------------------------------------------------------------- */

void subghz_radio_send_async(const uint8_t *p_data, size_t size) {
    _is_sent = false;
    _is_timeout = false;
    Radio.Send((uint8_t *)p_data, (uint8_t)size);
}

/* -------------------------------------------------------------------------- */

app_lora_tx_state_t subghz_radio_get_tx_state(void) {
    if (_is_sent == true) {
        return SUBGHZ_APP_TX_DONE;
    }
    return (_is_timeout == true) ? SUBGHZ_APP_TX_TIMEOUT : SUBGHZ_APP_TX_BUSY;
}

/* -------------------------------------------------------------------------- */

void subghz_radio_tx_cw(int8_t tx_power) {
    Radio.TxCw(tx_power);
}

/* -------------------------------------------------------------------------- */

void subghz_radio_tx_continuous(int8_t tx_power) {
    /* Infinite preamble: a continuous signal with the configured LoRa modulation. Radio.TxPrbs() would
     * stop after its ~16 s TX timeout, so start TX here with no timeout: it runs until the radio sleeps. */
    uint8_t pa_select = SUBGRF_SetRfTxPower(tx_power);
    SUBGRF_SetSwitch(pa_select, RFSWITCH_TX);
    SUBGRF_SetTxInfinitePreamble();
    SUBGRF_SetTx(0);
}

/* -------------------------------------------------------------------------- */

void subghz_radio_sleep(void) {
    /* Stops any transmission; the driver also switches the antenna path off */
    Radio.Sleep();
}

/* -------------------------------------------------------------------------- */
