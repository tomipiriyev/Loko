#pragma once

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* -------------------------------------------------------------------------- */

/* RF test mode for lab measurements (CONFIG_FEATURE_RF_TEST builds): holds the
 * radio settings and runs packet, continuous and CW transmissions on command.
 * The radio itself is reached through rf_test_io_t. */

#define RF_TEST_FREQUENCY_MIN_HZ  (150000000UL) /*<! STM32WL sub-GHz radio range */
#define RF_TEST_FREQUENCY_MAX_HZ  (960000000UL)
#define RF_TEST_POWER_MIN_DBM     (-9)
#define RF_TEST_POWER_MAX_DBM     (22) /*<! High-power PA maximum on this board */
#define RF_TEST_SF_MIN            (5)
#define RF_TEST_SF_MAX            (12)
#define RF_TEST_CR_MIN            (5) /*<! Coding rate 4/5 */
#define RF_TEST_CR_MAX            (8) /*<! Coding rate 4/8 */
#define RF_TEST_PREAMBLE_MIN      (6)
#define RF_TEST_PREAMBLE_MAX      (65535)
#define RF_TEST_PAYLOAD_MIN       (1)
#define RF_TEST_PAYLOAD_MAX       (255)
#define RF_TEST_TX_TIMEOUT_MARGIN (1000UL) /*<! Added to the time on air for the radio TX timeout, ms */

typedef enum rf_test_mode_e {
    RF_TEST_MODE_IDLE = 0,
    RF_TEST_MODE_PACKETS,    /*<! Packets with the configured interval */
    RF_TEST_MODE_CONTINUOUS, /*<! Continuous LoRa-modulated signal */
    RF_TEST_MODE_CW,         /*<! Unmodulated carrier */
} rf_test_mode_t;

typedef enum rf_test_result_e {
    RF_TEST_OK = 0,
    RF_TEST_ERR_RANGE,     /*<! Value out of range */
    RF_TEST_ERR_BUSY,      /*<! Transmitting: stop first */
    RF_TEST_ERR_NOT_READY, /*<! rf_test_init() was not called */
} rf_test_result_t;

typedef enum rf_test_tx_state_e {
    RF_TEST_TX_BUSY = 0,
    RF_TEST_TX_DONE,
    RF_TEST_TX_FAILED,
} rf_test_tx_state_t;

typedef struct {
    uint32_t frequency_hz;
    int8_t power_dbm;
    uint8_t spreading_factor; /*<! 5..12 */
    uint16_t bandwidth_khz;   /*<! 125, 250 or 500 */
    uint8_t coding_rate;      /*<! 5..8 for 4/5..4/8 */
    uint16_t preamble_len;    /*<! Symbols */
    uint8_t payload_len;      /*<! Bytes */
    uint32_t interval_ms;     /*<! Packet start to packet start, 0 - back to back */
} rf_test_config_t;

typedef struct {
    rf_test_mode_t mode;
    uint32_t packets_requested; /*<! 0 - until stopped */
    uint32_t packets_sent;
    uint32_t packets_failed;
} rf_test_status_t;

typedef struct {
    /* Frequency, TX power and LoRa modulation; the radio must give up a TX after tx_timeout_ms */
    void (*configure)(rf_test_config_t const *p_config, uint32_t tx_timeout_ms);
    uint32_t (*time_on_air_ms)(rf_test_config_t const *p_config);
    void (*send)(uint8_t const *p_data, uint8_t size); /* Returns at once, see tx_state */
    rf_test_tx_state_t (*tx_state)(void);
    void (*start_continuous)(rf_test_config_t const *p_config); /* Until stop */
    void (*start_cw)(rf_test_config_t const *p_config);         /* Until stop */
    void (*stop)(void);                                         /* Radio idle, no RF output */
} rf_test_io_t;

/* -------------------------------------------------------------------------- */

void rf_test_init(rf_test_io_t const *p_io);
rf_test_config_t const *rf_test_get_config(void);
rf_test_status_t const *rf_test_get_status(void);
uint32_t rf_test_get_time_on_air_ms(void);

/* Settings can only change while idle */
rf_test_result_t rf_test_set_frequency_hz(uint32_t frequency_hz);
rf_test_result_t rf_test_set_power_dbm(int32_t power_dbm);
rf_test_result_t rf_test_set_spreading_factor(uint32_t spreading_factor);
rf_test_result_t rf_test_set_bandwidth_khz(uint32_t bandwidth_khz);
rf_test_result_t rf_test_set_coding_rate(uint32_t coding_rate);
rf_test_result_t rf_test_set_preamble_len(uint32_t preamble_len);
rf_test_result_t rf_test_set_payload_len(uint32_t payload_len);
rf_test_result_t rf_test_set_interval_ms(uint32_t interval_ms);

rf_test_result_t rf_test_start_packets(uint32_t count); /* count 0 - until stopped */
rf_test_result_t rf_test_start_continuous(void);
rf_test_result_t rf_test_start_cw(void);
void rf_test_stop(void);

/* Call from the main loop: sends the next packet when it is due */
void rf_test_process(void);

#ifdef __cplusplus
}
#endif /* __cplusplus */
