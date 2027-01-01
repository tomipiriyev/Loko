#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>
#include <stdint.h>

#define LORA_BANDWIDTH             0  /* [0: 125 kHz, 1: 250 kHz, 2: 500 kHz, 3: Reserved] */
#define LORA_CODINGRATE            1  /* [1: 4/5, 2: 4/6, 3: 4/7, 4: 4/8] */
#define LORA_PREAMBLE_LENGTH       15 /* Same for Tx and Rx */
#define LORA_SYMBOL_TIMEOUT        10 /* Symbols */
#define LORA_FIX_LENGTH_PAYLOAD_ON false
#define LORA_IQ_INVERSION_ON       false

typedef struct {
    uint32_t freq;
    int8_t tx_power;
} app_lora_params_t;

typedef enum {
    SUBGHZ_APP_RESULT_OK,
    SUBGHZ_APP_RESULT_ERROR,
} app_lora_result_t;

/* LoRa settings for transmissions that do not use the P2P defaults above */
typedef struct {
    uint8_t bandwidth;        /*<! [0: 125 kHz, 1: 250 kHz, 2: 500 kHz] */
    uint8_t spreading_factor; /*<! 7..12 */
    uint8_t coding_rate;      /*<! [1: 4/5, 2: 4/6, 3: 4/7, 4: 4/8] */
    uint16_t preamble_len;    /*<! Symbols */
    uint16_t sync_word;       /*<! LoRa sync word register value, set for this transmission only */
} app_lora_modulation_t;

void subghz_radio_init_core(uint32_t freq_hz);
void subghz_radio_init_rx(uint8_t spreading_factor);
void subghz_radio_deinit(void);
app_lora_result_t subghz_radio_send_block(const uint8_t *data, size_t size, int8_t tx_power, uint8_t spreading_factor);
app_lora_result_t subghz_radio_send_block_modulated(const uint8_t *data,
                                                    size_t size,
                                                    int8_t tx_power,
                                                    app_lora_modulation_t const *p_modulation);
uint32_t subghz_radio_random(void);
size_t subghz_radio_get_rx_data(void *p_rx_data, size_t max_size);

/* Lower level control, used by the RF test firmware (the sync word field is not used) */
typedef enum {
    SUBGHZ_APP_TX_BUSY,
    SUBGHZ_APP_TX_DONE,
    SUBGHZ_APP_TX_TIMEOUT,
} app_lora_tx_state_t;

void subghz_radio_set_tx_config(int8_t tx_power, app_lora_modulation_t const *p_modulation, uint32_t timeout_ms);
uint32_t subghz_radio_time_on_air_ms(app_lora_modulation_t const *p_modulation, uint8_t payload_len);
void subghz_radio_send_async(const uint8_t *data, size_t size);
app_lora_tx_state_t subghz_radio_get_tx_state(void);
void subghz_radio_tx_cw(int8_t tx_power);
void subghz_radio_tx_continuous(int8_t tx_power);
void subghz_radio_sleep(void);

#ifdef __cplusplus
}
#endif
