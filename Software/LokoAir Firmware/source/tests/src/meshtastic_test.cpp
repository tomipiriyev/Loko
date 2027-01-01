#include "CppUTest/TestHarness.h"

#include "meshtastic.h"

#include <array>
#include <string>

/* Expected packets were checked by decrypting them with an independent AES-CTR
 * implementation (Python cryptography) and decoding the result with Google
 * protobuf using the Meshtastic mesh.proto field numbers. */

static std::string _to_hex(uint8_t const *p_data, size_t size) {
    static const char HEX[] = "0123456789abcdef";
    std::string out;
    for (size_t i = 0; i < size; i++) {
        out += HEX[p_data[i] >> 4];
        out += HEX[p_data[i] & 0x0F];
    }
    return out;
}

TEST_GROUP(meshtastic_test) {
    meshtastic_key_t key;
    meshtastic_tx_t tx;
    meshtastic_position_t position;
    std::array<uint8_t, MESHTASTIC_PACKET_MAX_SIZE> packet;

    void setup() override {
        const uint8_t DEFAULT_PSK_INDEX = 1;
        meshtastic_expand_psk(&DEFAULT_PSK_INDEX, 1, &key);

        tx.node_id = meshtastic_node_id_from_uid(0x0080E11512345678ULL);
        tx.packet_id = 0x1A2B3C4D;
        tx.hop_limit = 3;
        tx.channel_name = "LongFast";
        tx.key = &key;

        position.lat = 50.4501234;
        position.lon = -30.5234567;
        position.alt_m = 179;
        position.speed_mps = 12;
        position.unix_time = 1762430400U;

        packet.fill(0);
    }

    void teardown() override {
        // Nothing
    }
};

TEST(meshtastic_test, default_channel_hash) {
    /* LongFast with the default key is channel hash 8 on every Meshtastic node */
    CHECK_EQUAL(8, meshtastic_channel_hash("LongFast", &key));
}

TEST(meshtastic_test, expand_psk) {
    meshtastic_key_t expanded;
    const std::array<uint8_t, 16> DEFAULT_KEY = { 0xD4, 0xF1, 0xBB, 0x3A, 0x20, 0x29, 0x07, 0x59,
                                                  0xF0, 0xBC, 0xFF, 0xAB, 0xCF, 0x4E, 0x69, 0x01 };

    CHECK_EQUAL(16, key.size);
    MEMCMP_EQUAL(DEFAULT_KEY.data(), key.bytes, DEFAULT_KEY.size());

    const uint8_t NO_KEY_INDEX = 0;
    CHECK_TRUE(meshtastic_expand_psk(&NO_KEY_INDEX, 1, &expanded));
    CHECK_EQUAL(0, expanded.size);

    const uint8_t SIMPLE1_INDEX = 2;
    CHECK_TRUE(meshtastic_expand_psk(&SIMPLE1_INDEX, 1, &expanded));
    CHECK_EQUAL(16, expanded.size);
    CHECK_EQUAL(0x02, expanded.bytes[15]);

    std::array<uint8_t, 32> custom;
    for (size_t i = 0; i < custom.size(); i++) {
        custom[i] = static_cast<uint8_t>(i);
    }
    CHECK_TRUE(meshtastic_expand_psk(custom.data(), 16, &expanded));
    CHECK_EQUAL(16, expanded.size);
    MEMCMP_EQUAL(custom.data(), expanded.bytes, 16);

    CHECK_TRUE(meshtastic_expand_psk(custom.data(), 32, &expanded));
    CHECK_EQUAL(32, expanded.size);
    MEMCMP_EQUAL(custom.data(), expanded.bytes, 32);

    CHECK_TRUE(meshtastic_expand_psk(nullptr, 0, &expanded));
    CHECK_EQUAL(0, expanded.size);

    CHECK_FALSE(meshtastic_expand_psk(custom.data(), 15, &expanded));
    CHECK_FALSE(meshtastic_expand_psk(nullptr, 16, &expanded));
    CHECK_FALSE(meshtastic_expand_psk(custom.data(), 16, nullptr));
}

TEST(meshtastic_test, node_id_from_uid) {
    CHECK_EQUAL(0x12B4B76DUL, meshtastic_node_id_from_uid(0x0080E11512345678ULL));
    /* Reserved node numbers and broadcast are never used */
    CHECK_EQUAL(0x80000000UL, meshtastic_node_id_from_uid(0x0000000100000001ULL));
    CHECK_EQUAL(0x7FFFFFFFUL, meshtastic_node_id_from_uid(0x00000000FFFFFFFFULL));
}

TEST(meshtastic_test, presets) {
    meshtastic_preset_t preset = MESHTASTIC_PRESET_SHORT_TURBO;
    CHECK_TRUE(meshtastic_find_preset("LongFast", &preset));
    CHECK_EQUAL(MESHTASTIC_PRESET_LONG_FAST, preset);
    CHECK_TRUE(meshtastic_find_preset("mediumfast", &preset));
    CHECK_EQUAL(MESHTASTIC_PRESET_MEDIUM_FAST, preset);
    CHECK_FALSE(meshtastic_find_preset("VLongSlow", &preset));
    CHECK_FALSE(meshtastic_find_preset(nullptr, &preset));

    meshtastic_modem_t const *p_modem = meshtastic_get_modem(MESHTASTIC_PRESET_LONG_FAST);
    CHECK(p_modem != nullptr);
    STRCMP_EQUAL("LongFast", p_modem->name);
    CHECK_EQUAL(1, p_modem->bandwidth); /* 250 kHz */
    CHECK_EQUAL(11, p_modem->spreading_factor);
    CHECK_EQUAL(1, p_modem->coding_rate); /* 4/5 */

    p_modem = meshtastic_get_modem(MESHTASTIC_PRESET_LONG_SLOW);
    CHECK_EQUAL(0, p_modem->bandwidth); /* 125 kHz */
    CHECK_EQUAL(12, p_modem->spreading_factor);
    CHECK_EQUAL(4, p_modem->coding_rate); /* 4/8 */

    POINTERS_EQUAL(nullptr, meshtastic_get_modem(MESHTASTIC_PRESET_COUNT));
}

TEST(meshtastic_test, position_packet_default_key) {
    size_t size = meshtastic_build_position_packet(packet.data(), packet.size(), &tx, &position);
    STRCMP_EQUAL("ffffffff6db7b4124d3c2b1a6308006d8c8820197bbe64b0c4d9a23449bf4641822b539cb78f811afaf788",
                 _to_hex(packet.data(), size).c_str());
}

TEST(meshtastic_test, nodeinfo_packet_default_key) {
    size_t size = meshtastic_build_nodeinfo_packet(packet.data(), packet.size(), &tx);
    STRCMP_EQUAL("ffffffff6db7b4124d3c2b1a6308006d8c8f202f7c455693e8aeef2bb0643ae08a42fc7ad4c69b217492b258c6ef71"
                 "04a6ca20bad0",
                 _to_hex(packet.data(), size).c_str());
}

TEST(meshtastic_test, position_packet_aes256_without_time) {
    std::array<uint8_t, 32> psk = { 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xaa, 0xbb,
                                    0xcc, 0xdd, 0xee, 0xff, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06,
                                    0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10 };
    meshtastic_expand_psk(psk.data(), psk.size(), &key);
    tx.channel_name = "Loko";
    tx.hop_limit = 0;
    tx.packet_id = 0xFFFFFFF0;
    position.unix_time = 0;
    position.lat = -33.8688;
    position.lon = 151.2093;

    size_t size = meshtastic_build_position_packet(packet.data(), packet.size(), &tx, &position);
    STRCMP_EQUAL("ffffffff6db7b412f0ffffff0037006d71ff99ff1d4c48316de49a5ad886cb1401765e730beb",
                 _to_hex(packet.data(), size).c_str());
}

TEST(meshtastic_test, position_packet_below_sea_level) {
    meshtastic_expand_psk(nullptr, 0, &key);
    tx.channel_name = "Loko";
    tx.hop_limit = 0;
    tx.packet_id = 0xFFFFFFF0;
    position.lat = 40.0;
    position.lon = 50.0;
    position.alt_m = -24;
    position.unix_time = 0;

    /* Plain protobuf: altitude (field 3) is -24 as a 10-byte varint */
    size_t size = meshtastic_build_position_packet(packet.data(), packet.size(), &tx, &position);
    STRCMP_EQUAL("ffffffff6db7b412f0ffffff0027006d0803121a0d0084d717150065cd1d18e8ffffffffffffffff01780cb80120",
                 _to_hex(packet.data(), size).c_str());
}

TEST(meshtastic_test, nodeinfo_packet_without_encryption) {
    meshtastic_expand_psk(nullptr, 0, &key);
    tx.channel_name = "Loko";
    tx.hop_limit = 0;
    tx.packet_id = 0xFFFFFFF0;

    /* Plain protobuf: id "!12b4b76d", long name "Loko b76d", short name "b76d", PRIVATE_HW, TRACKER */
    size_t size = meshtastic_build_nodeinfo_packet(packet.data(), packet.size(), &tx);
    STRCMP_EQUAL("ffffffff6db7b412f0ffffff0027006d080412210a0921313262346237366412094c6f6b6f20623736641a0462"
                 "37366428ff013805",
                 _to_hex(packet.data(), size).c_str());
}

TEST(meshtastic_test, invalid_arguments) {
    CHECK_EQUAL(0, meshtastic_build_position_packet(packet.data(), packet.size(), &tx, nullptr));
    CHECK_EQUAL(0, meshtastic_build_position_packet(packet.data(), packet.size(), nullptr, &position));
    CHECK_EQUAL(0, meshtastic_build_position_packet(nullptr, packet.size(), &tx, &position));
    CHECK_EQUAL(0, meshtastic_build_nodeinfo_packet(packet.data(), packet.size(), nullptr));

    /* Too small for the header, then too small for the payload */
    CHECK_EQUAL(0, meshtastic_build_position_packet(packet.data(), MESHTASTIC_HEADER_SIZE - 1U, &tx, &position));
    CHECK_EQUAL(0, meshtastic_build_position_packet(packet.data(), 30, &tx, &position));

    tx.hop_limit = MESHTASTIC_HOP_LIMIT_MAX + 1U;
    CHECK_EQUAL(0, meshtastic_build_position_packet(packet.data(), packet.size(), &tx, &position));

    tx.hop_limit = 3;
    tx.packet_id = 0;
    CHECK_EQUAL(0, meshtastic_build_nodeinfo_packet(packet.data(), packet.size(), &tx));

    tx.packet_id = 1;
    tx.channel_name = nullptr;
    CHECK_EQUAL(0, meshtastic_build_nodeinfo_packet(packet.data(), packet.size(), &tx));
}
