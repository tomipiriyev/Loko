#pragma once

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* -------------------------------------------------------------------------- */

/* -------------------------------------------------------------------------- */

#define SETTINGS_LORA_DEV_EUI_SIZE             (8)
#define SETTINGS_LORA_APP_EUI_SIZE             (8)
#define SETTINGS_LORA_APP_KEY_SIZE             (16)
#define SETTINGS_P2P_KEY_SIZE                  (32)
#define SETTINGS_LORA_SPREADING_FACTOR_MIN     (7)
#define SETTINGS_LORA_SPREADING_FACTOR_MAX     (12)
#define SETTINGS_LORA_SPREADING_FACTOR_DEFAULT (10)
#define SETTINGS_MESHTASTIC_PSK_MAX_SIZE       (32)
#define SETTINGS_MESHTASTIC_CHANNEL_NAME_SIZE  (12) /*<! Up to 11 characters + '\0' */

typedef enum settings_gnss_mode_s {
    SETTINGS_GNSS_MODE_NORMAL = 0,
    SETTINGS_GNSS_MODE_FITNESS,
    SETTINGS_GNSS_MODE_AVIATION, /* Typo: should be SETTINGS_GNSS_MODE_AVIATION -> SETTINGS_GNSS_MODE_AVIATION */
    SETTINGS_GNSS_MODE_BALLOON,
    SETTINGS_GNSS_MODE_STATIONARY,

    SETTINGS_GNSS_MODE_COUNT,
} settings_gnss_mode_t;

/* -------------------------------------------------------------------------- */

typedef struct PACKED {
    uint32_t id_1;
    uint32_t id_2;
    uint32_t lora_frequency_hz;
    uint8_t lora_spreading_factor;
    uint32_t auto_wakeup_period_s;
    uint32_t save_trace_every_n;
    uint32_t send_data_every_n;
    int8_t tx_power;
    settings_gnss_mode_t gnss_mode;
    bool debug_output;
    bool is_lorawan_mode;
    bool is_p2p_encrypted;
    bool is_extended_packet;
    bool is_request_mode;
    uint8_t lora_dev_eui[SETTINGS_LORA_DEV_EUI_SIZE];
    uint8_t lora_app_eui[SETTINGS_LORA_APP_EUI_SIZE];
    uint8_t lora_app_key[SETTINGS_LORA_APP_KEY_SIZE];
    uint8_t p2p_key[SETTINGS_P2P_KEY_SIZE];
    uint8_t lorawan_region_id;
    uint8_t sleep_schedule_start_hour;    /*<! Sleep window start hour, UTC, 0..23 */
    uint8_t sleep_schedule_start_minute;  /*<! Sleep window start minute, 0..59 */
    uint16_t sleep_schedule_duration_min; /*<! Sleep window duration in minutes */
    /* \/ Added after v2.1.11. Fields above must keep their layout: older records are migrated from it. \/ */
    bool is_meshtastic_mode;
    uint32_t meshtastic_frequency_hz;
    uint8_t meshtastic_preset;    /*<! meshtastic_preset_t */
    uint8_t meshtastic_hop_limit; /*<! 0..7 */
    uint8_t meshtastic_psk_size;  /*<! 0, 1 (key index), 16 or 32 */
    uint8_t meshtastic_psk[SETTINGS_MESHTASTIC_PSK_MAX_SIZE];
    char meshtastic_channel_name[SETTINGS_MESHTASTIC_CHANNEL_NAME_SIZE]; /*<! Empty - the preset name is used */
} __packed settings_t;

/* -------------------------------------------------------------------------- */

typedef struct {
    void (*read)(const uint32_t offset, void *data, const uint32_t data_size);
    void (*write)(const uint32_t offset, const void *data, const uint32_t data_size);
    void (*erase)(void);
    void (*save_request_cb)(void);
    void (*default_init_cb)(settings_t *settings);
    size_t page_size;
} settings_io_t;

/* -------------------------------------------------------------------------- */

bool settings_init(const settings_io_t *io);
void settings_reload(void);
void settings_save(void);
void settings_reset(void);
void settings_print(void);

void settings_set_id_1(uint32_t id_1);
uint32_t settings_get_id_1(void);

void settings_set_id_2(uint32_t id_2);
uint32_t settings_get_id_2(void);

void settings_set_lora_frequency_hz(uint32_t lora_frequency_hz);
uint32_t settings_get_lora_frequency_hz(void);

void settings_set_lora_spreading_factor(uint8_t lora_spreading_factor);
uint8_t settings_get_lora_spreading_factor(void);

void settings_set_auto_wakeup_period_s(uint32_t auto_wakeup_period_s);
uint32_t settings_get_auto_wakeup_period_s(void);

void settings_set_save_trace_every_n(uint32_t save_trace_every_n);
uint32_t settings_get_save_trace_every_n(void);

void settings_set_send_data_every_n(uint32_t send_data_every_n);
uint32_t settings_get_send_data_every_n(void);

void settings_set_tx_power(int8_t tx_power);
int8_t settings_get_tx_power(void);

void settings_set_gnss_mode(settings_gnss_mode_t gnss_mode);
settings_gnss_mode_t settings_get_gnss_mode(void);

void settings_set_debug_output(bool is_debug_output);
bool settings_is_debug_output(void);

void settings_set_lorawan_mode(bool is_lorawan_mode);
bool settings_get_is_lorawan_mode(void);

void settings_set_p2p_encrypted(bool is_p2p_encrypted);
bool settings_get_is_p2p_encrypted(void);

void settings_set_extended_packet(bool is_extended_packet);
bool settings_get_is_extended_packet(void);

void settings_set_request_mode(bool is_request_mode);
bool settings_get_is_request_mode(void);

/* LoRaWan Stuff */

void settings_set_lora_dev_eui(const uint8_t lora_dev_eui[SETTINGS_LORA_DEV_EUI_SIZE]);
void settings_get_lora_dev_eui(uint8_t lora_dev_eui[SETTINGS_LORA_DEV_EUI_SIZE]);

void settings_set_lora_app_eui(const uint8_t lora_app_eui[SETTINGS_LORA_APP_EUI_SIZE]);
void settings_get_lora_app_eui(uint8_t lora_app_eui[SETTINGS_LORA_APP_EUI_SIZE]);

void settings_set_lora_app_key(const uint8_t lora_app_key[SETTINGS_LORA_APP_KEY_SIZE]);
void settings_get_lora_app_key(uint8_t lora_app_key[SETTINGS_LORA_APP_KEY_SIZE]);

void settings_set_p2p_key(const uint8_t p2p_key[SETTINGS_P2P_KEY_SIZE]);
void settings_get_p2p_key(uint8_t p2p_key[SETTINGS_P2P_KEY_SIZE]);

void settings_set_lorawan_region_id(uint8_t lorawan_region_id);
uint8_t settings_get_lorawan_region_id(void);

void settings_set_sleep_schedule_start(uint8_t hour, uint8_t minute);
void settings_get_sleep_schedule_start(uint8_t *hour, uint8_t *minute);

void settings_set_sleep_schedule_duration_min(uint16_t duration_min);
uint16_t settings_get_sleep_schedule_duration_min(void);

/* Meshtastic Stuff */

void settings_set_meshtastic_mode(bool is_meshtastic_mode);
bool settings_get_is_meshtastic_mode(void);

void settings_set_meshtastic_frequency_hz(uint32_t frequency_hz);
uint32_t settings_get_meshtastic_frequency_hz(void);

void settings_set_meshtastic_preset(uint8_t preset);
uint8_t settings_get_meshtastic_preset(void);

void settings_set_meshtastic_hop_limit(uint8_t hop_limit);
uint8_t settings_get_meshtastic_hop_limit(void);

void settings_set_meshtastic_psk(const uint8_t *p_psk, uint8_t size);
uint8_t settings_get_meshtastic_psk(uint8_t psk[SETTINGS_MESHTASTIC_PSK_MAX_SIZE]);

/* The name is truncated to SETTINGS_MESHTASTIC_CHANNEL_NAME_SIZE - 1 characters */
void settings_set_meshtastic_channel_name(const char *p_name);
void settings_get_meshtastic_channel_name(char name[SETTINGS_MESHTASTIC_CHANNEL_NAME_SIZE]);

#ifdef __cplusplus
}
#endif /* __cplusplus */
