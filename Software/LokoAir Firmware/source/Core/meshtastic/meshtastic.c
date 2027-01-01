#include "meshtastic.h"

#include "Crypto/lorawan_aes.h"
#include <string.h>
#include <strings.h>

/* -------------------------------------------------------------------------- */

/* Protobuf numbers from the Meshtastic protobufs (mesh.proto, portnums.proto, config.proto) */
#define _PORTNUM_POSITION_APP  (3U)
#define _PORTNUM_NODEINFO_APP  (4U)
#define _HW_MODEL_PRIVATE_HW   (255U)
#define _ROLE_TRACKER          (5U)
#define _DATA_PORTNUM          (1U)
#define _DATA_PAYLOAD          (2U)
#define _POSITION_LATITUDE_I   (1U)
#define _POSITION_LONGITUDE_I  (2U)
#define _POSITION_ALTITUDE     (3U)
#define _POSITION_TIME         (4U)
#define _POSITION_GROUND_SPEED (15U)
#define _POSITION_PRECISION    (23U)
#define _USER_ID               (1U)
#define _USER_LONG_NAME        (2U)
#define _USER_SHORT_NAME       (3U)
#define _USER_HW_MODEL         (5U)
#define _USER_ROLE             (7U)

#define _WIRE_TYPE_VARINT  (0U)
#define _WIRE_TYPE_LEN     (2U)
#define _WIRE_TYPE_FIXED32 (5U)

#define _HOP_LIMIT_MASK          (0x07U)
#define _HOP_START_SHIFT         (5U)
#define _NODE_ID_RESERVED_COUNT  (4UL)
#define _AES_BLOCK_SIZE          (16U)
#define _AES_COUNTER_OFFSET      (12U) /*<! The block counter is the last 4 bytes of the nonce */
#define _INNER_PAYLOAD_MAX_SIZE  (48U)
#define _DEGREES_TO_INT_SCALE    (1e7)
#define _LONG_NAME_PREFIX        "Loko "
#define _NODE_ID_HEX_DIGITS      (8U)
#define _SHORT_NAME_HEX_DIGITS   (4U)

typedef struct {
    uint8_t *p_buf;
    size_t size;
    size_t pos;
    bool is_overflow;
} pb_writer_t;

/* -------------------------------------------------------------------------- */

/* Name, bandwidth index, spreading factor, coding rate index (see RadioInterface::applyModemConfig) */
static const meshtastic_modem_t _MODEMS[MESHTASTIC_PRESET_COUNT] = {
    [MESHTASTIC_PRESET_LONG_FAST] = { "LongFast", 1, 11, 1 },
    [MESHTASTIC_PRESET_LONG_SLOW] = { "LongSlow", 0, 12, 4 },
    [MESHTASTIC_PRESET_LONG_MODERATE] = { "LongMod", 0, 11, 4 },
    [MESHTASTIC_PRESET_LONG_TURBO] = { "LongTurbo", 2, 11, 4 },
    [MESHTASTIC_PRESET_MEDIUM_SLOW] = { "MediumSlow", 1, 10, 1 },
    [MESHTASTIC_PRESET_MEDIUM_FAST] = { "MediumFast", 1, 9, 1 },
    [MESHTASTIC_PRESET_SHORT_SLOW] = { "ShortSlow", 1, 8, 1 },
    [MESHTASTIC_PRESET_SHORT_FAST] = { "ShortFast", 1, 7, 1 },
    [MESHTASTIC_PRESET_SHORT_TURBO] = { "ShortTurbo", 2, 7, 1 },
};

/* The well-known Meshtastic default channel key ("AQ==") */
static const uint8_t _DEFAULT_KEY[16] = {
    0xD4, 0xF1, 0xBB, 0x3A, 0x20, 0x29, 0x07, 0x59, 0xF0, 0xBC, 0xFF, 0xAB, 0xCF, 0x4E, 0x69, 0x01,
};

static lorawan_aes_context _aes_ctx; /* static to keep it off the stack */

/* -------------------------------------------------------------------------- */

static void _put_le32(uint8_t *p_out, uint32_t value) {
    p_out[0] = (uint8_t)value;
    p_out[1] = (uint8_t)(value >> 8);
    p_out[2] = (uint8_t)(value >> 16);
    p_out[3] = (uint8_t)(value >> 24);
}

/* -------------------------------------------------------------------------- */

static void _pb_put_byte(pb_writer_t *p_writer, uint8_t byte) {
    if (p_writer->pos < p_writer->size) {
        p_writer->p_buf[p_writer->pos] = byte;
        p_writer->pos++;
    } else {
        p_writer->is_overflow = true;
    }
}

/* -------------------------------------------------------------------------- */

static void _pb_put_varint(pb_writer_t *p_writer, uint64_t value) {
    while (value >= 0x80U) {
        _pb_put_byte(p_writer, (uint8_t)(value | 0x80U));
        value >>= 7;
    }
    _pb_put_byte(p_writer, (uint8_t)value);
}

/* -------------------------------------------------------------------------- */

static void _pb_put_tag(pb_writer_t *p_writer, uint32_t field, uint32_t wire_type) {
    _pb_put_varint(p_writer, (field << 3) | wire_type);
}

/* -------------------------------------------------------------------------- */

static void _pb_put_varint_field(pb_writer_t *p_writer, uint32_t field, uint64_t value) {
    _pb_put_tag(p_writer, field, _WIRE_TYPE_VARINT);
    _pb_put_varint(p_writer, value);
}

/* -------------------------------------------------------------------------- */

static void _pb_put_fixed32_field(pb_writer_t *p_writer, uint32_t field, uint32_t value) {
    _pb_put_tag(p_writer, field, _WIRE_TYPE_FIXED32);
    uint8_t bytes[sizeof(uint32_t)];
    _put_le32(bytes, value);
    for (size_t i = 0; i < sizeof(bytes); i++) {
        _pb_put_byte(p_writer, bytes[i]);
    }
}

/* -------------------------------------------------------------------------- */

static void _pb_put_bytes_field(pb_writer_t *p_writer, uint32_t field, void const *p_data, size_t size) {
    uint8_t const *p_bytes = (uint8_t const *)p_data;
    _pb_put_tag(p_writer, field, _WIRE_TYPE_LEN);
    _pb_put_varint(p_writer, (uint32_t)size);
    for (size_t i = 0; i < size; i++) {
        _pb_put_byte(p_writer, p_bytes[i]);
    }
}

/* -------------------------------------------------------------------------- */

static uint8_t _xor_hash(uint8_t const *p_data, size_t size) {
    uint8_t hash = 0;
    for (size_t i = 0; i < size; i++) {
        hash ^= p_data[i];
    }
    return hash;
}

/* -------------------------------------------------------------------------- */

static int32_t _degrees_to_int(double degrees) {
    double scaled = degrees * _DEGREES_TO_INT_SCALE;
    return (int32_t)((scaled >= 0.0) ? (scaled + 0.5) : (scaled - 0.5));
}

/* -------------------------------------------------------------------------- */

static void _put_hex(char *p_out, uint32_t value, size_t digits) {
    static const char HEX[] = "0123456789abcdef";
    for (size_t i = 0; i < digits; i++) {
        size_t shift = (digits - 1U - i) * 4U;
        p_out[i] = HEX[(value >> shift) & 0x0FU];
    }
}

/* -------------------------------------------------------------------------- */

/* AES-CTR as in Meshtastic CryptoEngine: nonce = packet ID (uint64 LE), sender
 * node number (uint32 LE), then a 32-bit big-endian block counter from 0. */
static void _aes_ctr_encrypt(uint8_t *p_data, size_t size, meshtastic_tx_t const *p_tx) {
    if (p_tx->key->size == 0U) {
        return;
    }

    lorawan_aes_set_key(p_tx->key->bytes, p_tx->key->size, &_aes_ctx);

    uint8_t counter[_AES_BLOCK_SIZE] = { 0 };
    _put_le32(&counter[0], p_tx->packet_id);
    _put_le32(&counter[8], p_tx->node_id);

    for (size_t offset = 0; offset < size; offset += _AES_BLOCK_SIZE) {
        uint8_t keystream[_AES_BLOCK_SIZE];
        lorawan_aes_encrypt(counter, keystream, &_aes_ctx);

        size_t block_size = ((size - offset) < _AES_BLOCK_SIZE) ? (size - offset) : _AES_BLOCK_SIZE;
        for (size_t i = 0; i < block_size; i++) {
            p_data[offset + i] ^= keystream[i];
        }

        for (size_t i = _AES_BLOCK_SIZE; i > _AES_COUNTER_OFFSET; i--) {
            counter[i - 1U]++;
            if (counter[i - 1U] != 0U) {
                break;
            }
        }
    }
}

/* -------------------------------------------------------------------------- */

static size_t _build_packet(uint8_t *p_out,
                            size_t out_size,
                            meshtastic_tx_t const *p_tx,
                            uint32_t portnum,
                            uint8_t const *p_payload,
                            size_t payload_size) {
    if ((p_out == NULL) || (p_tx == NULL) || (p_tx->key == NULL) || (p_tx->channel_name == NULL) ||
        (p_tx->packet_id == 0U) || (p_tx->hop_limit > MESHTASTIC_HOP_LIMIT_MAX) ||
        (out_size < MESHTASTIC_HEADER_SIZE)) {
        return 0;
    }

    uint8_t hop_limit = (uint8_t)(p_tx->hop_limit & _HOP_LIMIT_MASK);

    _put_le32(&p_out[0], MESHTASTIC_BROADCAST_NODE_ID);
    _put_le32(&p_out[4], p_tx->node_id);
    _put_le32(&p_out[8], p_tx->packet_id);
    p_out[12] = (uint8_t)(hop_limit | (hop_limit << _HOP_START_SHIFT)); /* hop_start = hop_limit, no ACK, not MQTT */
    p_out[13] = meshtastic_channel_hash(p_tx->channel_name, p_tx->key);
    p_out[14] = 0;                           /* next_hop: no preference */
    p_out[15] = (uint8_t)(p_tx->node_id);   /* relay_node: last byte of our node number */

    pb_writer_t writer = {
        .p_buf = &p_out[MESHTASTIC_HEADER_SIZE],
        .size = out_size - MESHTASTIC_HEADER_SIZE,
        .pos = 0,
        .is_overflow = false,
    };
    _pb_put_varint_field(&writer, _DATA_PORTNUM, portnum);
    _pb_put_bytes_field(&writer, _DATA_PAYLOAD, p_payload, payload_size);

    if (writer.is_overflow) {
        return 0;
    }

    _aes_ctr_encrypt(writer.p_buf, writer.pos, p_tx);

    return MESHTASTIC_HEADER_SIZE + writer.pos;
}

/* -------------------------------------------------------------------------- */

meshtastic_modem_t const *meshtastic_get_modem(meshtastic_preset_t preset) {
    if ((uint32_t)preset >= (uint32_t)MESHTASTIC_PRESET_COUNT) {
        return NULL;
    }
    return &_MODEMS[preset];
}

/* -------------------------------------------------------------------------- */

bool meshtastic_find_preset(char const *p_name, meshtastic_preset_t *p_preset) {
    if ((p_name == NULL) || (p_preset == NULL)) {
        return false;
    }

    for (size_t i = 0; i < (size_t)MESHTASTIC_PRESET_COUNT; i++) {
        if (strcasecmp(p_name, _MODEMS[i].name) == 0) {
            *p_preset = (meshtastic_preset_t)i;
            return true;
        }
    }

    return false;
}

/* -------------------------------------------------------------------------- */

bool meshtastic_expand_psk(uint8_t const *p_psk, size_t psk_size, meshtastic_key_t *p_key) {
    if ((p_key == NULL) || ((p_psk == NULL) && (psk_size > 0U))) {
        return false;
    }

    memset(p_key, 0, sizeof(*p_key));

    if (psk_size == 1U) {
        uint8_t index = p_psk[0];
        if (index != 0U) {
            memcpy(p_key->bytes, _DEFAULT_KEY, sizeof(_DEFAULT_KEY));
            p_key->bytes[sizeof(_DEFAULT_KEY) - 1U] = (uint8_t)(_DEFAULT_KEY[sizeof(_DEFAULT_KEY) - 1U] + index - 1U);
            p_key->size = (uint8_t)sizeof(_DEFAULT_KEY);
        }
        return true;
    }

    if ((psk_size == 0U) || (psk_size == 16U) || (psk_size == 32U)) {
        if (psk_size > 0U) {
            memcpy(p_key->bytes, p_psk, psk_size);
        }
        p_key->size = (uint8_t)psk_size;
        return true;
    }

    return false;
}

/* -------------------------------------------------------------------------- */

uint8_t meshtastic_channel_hash(char const *p_channel_name, meshtastic_key_t const *p_key) {
    uint8_t hash = _xor_hash((uint8_t const *)p_channel_name, strlen(p_channel_name));
    if (p_key != NULL) {
        hash ^= _xor_hash(p_key->bytes, p_key->size);
    }
    return hash;
}

/* -------------------------------------------------------------------------- */

uint32_t meshtastic_node_id_from_uid(uint64_t uid) {
    uint32_t node_id = (uint32_t)(uid ^ (uid >> 32));
    if ((node_id < _NODE_ID_RESERVED_COUNT) || (node_id == MESHTASTIC_BROADCAST_NODE_ID)) {
        node_id ^= 0x80000000UL;
    }
    return node_id;
}

/* -------------------------------------------------------------------------- */

size_t meshtastic_build_position_packet(uint8_t *p_out,
                                        size_t out_size,
                                        meshtastic_tx_t const *p_tx,
                                        meshtastic_position_t const *p_position) {
    if (p_position == NULL) {
        return 0;
    }

    uint8_t payload[_INNER_PAYLOAD_MAX_SIZE];
    pb_writer_t writer = { .p_buf = payload, .size = sizeof(payload), .pos = 0, .is_overflow = false };

    _pb_put_fixed32_field(&writer, _POSITION_LATITUDE_I, (uint32_t)_degrees_to_int(p_position->lat));
    _pb_put_fixed32_field(&writer, _POSITION_LONGITUDE_I, (uint32_t)_degrees_to_int(p_position->lon));
    /* int32 field: protobuf sign-extends a negative value to 64 bits */
    _pb_put_varint_field(&writer, _POSITION_ALTITUDE, (uint64_t)(int64_t)p_position->alt_m);
    if (p_position->unix_time != 0U) {
        _pb_put_fixed32_field(&writer, _POSITION_TIME, p_position->unix_time);
    }
    _pb_put_varint_field(&writer, _POSITION_GROUND_SPEED, p_position->speed_mps);
    _pb_put_varint_field(&writer, _POSITION_PRECISION, MESHTASTIC_POSITION_PRECISION);

    if (writer.is_overflow) {
        return 0;
    }

    return _build_packet(p_out, out_size, p_tx, _PORTNUM_POSITION_APP, payload, writer.pos);
}

/* -------------------------------------------------------------------------- */

size_t meshtastic_build_nodeinfo_packet(uint8_t *p_out, size_t out_size, meshtastic_tx_t const *p_tx) {
    if (p_tx == NULL) {
        return 0;
    }

    /* Same naming scheme as Meshtastic devices: "!" + node number in hex, and
     * the last 4 hex digits as the short name */
    char user_id[1U + _NODE_ID_HEX_DIGITS];
    user_id[0] = '!';
    _put_hex(&user_id[1], p_tx->node_id, _NODE_ID_HEX_DIGITS);

    char long_name[sizeof(_LONG_NAME_PREFIX) - 1U + _SHORT_NAME_HEX_DIGITS];
    memcpy(long_name, _LONG_NAME_PREFIX, sizeof(_LONG_NAME_PREFIX) - 1U);
    _put_hex(&long_name[sizeof(_LONG_NAME_PREFIX) - 1U], p_tx->node_id, _SHORT_NAME_HEX_DIGITS);

    uint8_t payload[_INNER_PAYLOAD_MAX_SIZE];
    pb_writer_t writer = { .p_buf = payload, .size = sizeof(payload), .pos = 0, .is_overflow = false };

    _pb_put_bytes_field(&writer, _USER_ID, user_id, sizeof(user_id));
    _pb_put_bytes_field(&writer, _USER_LONG_NAME, long_name, sizeof(long_name));
    _pb_put_bytes_field(&writer, _USER_SHORT_NAME, &long_name[sizeof(_LONG_NAME_PREFIX) - 1U], _SHORT_NAME_HEX_DIGITS);
    _pb_put_varint_field(&writer, _USER_HW_MODEL, _HW_MODEL_PRIVATE_HW);
    _pb_put_varint_field(&writer, _USER_ROLE, _ROLE_TRACKER);

    if (writer.is_overflow) {
        return 0;
    }

    return _build_packet(p_out, out_size, p_tx, _PORTNUM_NODEINFO_APP, payload, writer.pos);
}

/* -------------------------------------------------------------------------- */
