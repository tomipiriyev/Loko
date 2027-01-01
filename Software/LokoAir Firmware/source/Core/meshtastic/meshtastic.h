#pragma once

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* -------------------------------------------------------------------------- */

/* Transmit-only encoder for the Meshtastic over-the-air packet format, so that
 * Meshtastic nodes can receive Loko Air positions. Nothing here touches the
 * radio or the settings: the caller passes everything in. */

#define MESHTASTIC_BROADCAST_NODE_ID     (0xFFFFFFFFUL)
#define MESHTASTIC_HEADER_SIZE           (16U)
#define MESHTASTIC_PACKET_MAX_SIZE       (80U) /*<! Enough for the position and NodeInfo packets built here */
#define MESHTASTIC_PREAMBLE_LENGTH       (16U)
#define MESHTASTIC_LORA_SYNC_WORD        (0x24B4U) /*<! Meshtastic sync word 0x2B in SX126x register format */
#define MESHTASTIC_CHANNEL_NAME_MAX_LEN  (11U)     /*<! Without the '\0' terminator */
#define MESHTASTIC_PSK_MAX_SIZE          (32U)
#define MESHTASTIC_HOP_LIMIT_MAX         (7U)
#define MESHTASTIC_HOP_LIMIT_DEFAULT     (3U)
#define MESHTASTIC_POSITION_PRECISION    (32U) /*<! Full precision position */
#define MESHTASTIC_MIN_POSITION_PERIOD_S (30UL)
#define MESHTASTIC_NODEINFO_PERIOD_S     (3UL * 60UL * 60UL)

/* Values are stored in settings: append new presets, never reorder. */
typedef enum meshtastic_preset_e {
    MESHTASTIC_PRESET_LONG_FAST = 0,
    MESHTASTIC_PRESET_LONG_SLOW,
    MESHTASTIC_PRESET_LONG_MODERATE,
    MESHTASTIC_PRESET_LONG_TURBO,
    MESHTASTIC_PRESET_MEDIUM_SLOW,
    MESHTASTIC_PRESET_MEDIUM_FAST,
    MESHTASTIC_PRESET_SHORT_SLOW,
    MESHTASTIC_PRESET_SHORT_FAST,
    MESHTASTIC_PRESET_SHORT_TURBO,

    MESHTASTIC_PRESET_COUNT,
} meshtastic_preset_t;

typedef struct {
    char const *name;         /*<! Meshtastic preset display name, also the default channel name */
    uint8_t bandwidth;        /*<! SubGHz_Phy LoRa bandwidth index: 0 - 125 kHz, 1 - 250 kHz, 2 - 500 kHz */
    uint8_t spreading_factor; /*<! 7..12 */
    uint8_t coding_rate;      /*<! SubGHz_Phy coding rate index: 1 - 4/5 .. 4 - 4/8 */
} meshtastic_modem_t;

typedef struct {
    uint8_t bytes[MESHTASTIC_PSK_MAX_SIZE];
    uint8_t size; /*<! 0 - no encryption, 16 - AES-128, 32 - AES-256 */
} meshtastic_key_t;

typedef struct {
    uint32_t node_id;   /*<! Sender node number */
    uint32_t packet_id; /*<! Must be non-zero and should be random: receivers drop repeated IDs */
    uint8_t hop_limit;  /*<! 0..MESHTASTIC_HOP_LIMIT_MAX */
    char const *channel_name;
    meshtastic_key_t const *key;
} meshtastic_tx_t;

typedef struct {
    double lat;
    double lon;
    int16_t alt_m;
    uint8_t speed_mps;
    uint32_t unix_time; /*<! 0 - unknown, the time field is omitted */
} meshtastic_position_t;

/* -------------------------------------------------------------------------- */

meshtastic_modem_t const *meshtastic_get_modem(meshtastic_preset_t preset);
bool meshtastic_find_preset(char const *p_name, meshtastic_preset_t *p_preset);

/* Turns a channel PSK as Meshtastic stores it into the AES key, see
 * Channels::getKey(): a 1-byte PSK is an index (0 - no encryption, 1..10 - the
 * well-known default key with the last byte increased by index - 1). */
bool meshtastic_expand_psk(uint8_t const *p_psk, size_t psk_size, meshtastic_key_t *p_key);

uint8_t meshtastic_channel_hash(char const *p_channel_name, meshtastic_key_t const *p_key);
uint32_t meshtastic_node_id_from_uid(uint64_t uid);

/* Build a complete broadcast packet (header + encrypted payload).
 * Return the packet size, or 0 when it does not fit or an argument is invalid. */
size_t meshtastic_build_position_packet(uint8_t *p_out,
                                        size_t out_size,
                                        meshtastic_tx_t const *p_tx,
                                        meshtastic_position_t const *p_position);
size_t meshtastic_build_nodeinfo_packet(uint8_t *p_out, size_t out_size, meshtastic_tx_t const *p_tx);

#ifdef __cplusplus
}
#endif /* __cplusplus */
