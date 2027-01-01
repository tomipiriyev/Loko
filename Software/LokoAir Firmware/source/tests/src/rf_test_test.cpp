#include "CppUTest/TestHarness.h"

#include "rf_test.h"
#include <bsp.h>

#include <vector>

namespace {

struct rf_spy_t {
    int configure_calls;
    uint32_t tx_timeout_ms;
    rf_test_config_t config;
    std::vector<std::vector<uint8_t>> sent;
    rf_test_tx_state_t tx_state;
    int continuous_calls;
    int cw_calls;
    int stop_calls;
    uint32_t time_on_air_ms;
};

rf_spy_t spy;

void spy_configure(rf_test_config_t const *p_config, uint32_t tx_timeout_ms) {
    spy.configure_calls++;
    spy.config = *p_config;
    spy.tx_timeout_ms = tx_timeout_ms;
}

uint32_t spy_time_on_air_ms(rf_test_config_t const * /*p_config*/) {
    return spy.time_on_air_ms;
}

void spy_send(uint8_t const *p_data, uint8_t size) {
    spy.sent.emplace_back(p_data, p_data + size);
    spy.tx_state = RF_TEST_TX_BUSY;
}

rf_test_tx_state_t spy_tx_state() {
    return spy.tx_state;
}

void spy_start_continuous(rf_test_config_t const * /*p_config*/) {
    spy.continuous_calls++;
}

void spy_start_cw(rf_test_config_t const * /*p_config*/) {
    spy.cw_calls++;
}

void spy_stop() {
    spy.stop_calls++;
}

const rf_test_io_t SPY_IO = {
    spy_configure, spy_time_on_air_ms, spy_send, spy_tx_state, spy_start_continuous, spy_start_cw, spy_stop,
};

}  // namespace

TEST_GROUP(rf_test_test) {
    void setup() override {
        spy = rf_spy_t();
        spy.time_on_air_ms = 1712;
        rf_test_init(&SPY_IO);
    }

    void teardown() override {
        rf_test_init(nullptr);
        spy = rf_spy_t(); /* free the recorded packets before the leak check */
    }

    void finish_packet(rf_test_tx_state_t result) {
        spy.tx_state = result;
        rf_test_process();
    }
};

TEST(rf_test_test, defaults) {
    rf_test_config_t const *p_config = rf_test_get_config();
    CHECK_EQUAL(868000000UL, p_config->frequency_hz);
    CHECK_EQUAL(14, p_config->power_dbm);
    CHECK_EQUAL(12, p_config->spreading_factor);
    CHECK_EQUAL(125, p_config->bandwidth_khz);
    CHECK_EQUAL(5, p_config->coding_rate);
    CHECK_EQUAL(15, p_config->preamble_len);
    CHECK_EQUAL(25, p_config->payload_len);
    CHECK_EQUAL(1000UL, p_config->interval_ms);
    CHECK_EQUAL(RF_TEST_MODE_IDLE, rf_test_get_status()->mode);
    CHECK_EQUAL(1712UL, rf_test_get_time_on_air_ms());
}

TEST(rf_test_test, setters_check_ranges) {
    CHECK_EQUAL(RF_TEST_ERR_RANGE, rf_test_set_frequency_hz(149999999UL));
    CHECK_EQUAL(RF_TEST_OK, rf_test_set_frequency_hz(150000000UL));
    CHECK_EQUAL(RF_TEST_OK, rf_test_set_frequency_hz(960000000UL));
    CHECK_EQUAL(RF_TEST_ERR_RANGE, rf_test_set_frequency_hz(960000001UL));
    CHECK_EQUAL(960000000UL, rf_test_get_config()->frequency_hz);

    CHECK_EQUAL(RF_TEST_ERR_RANGE, rf_test_set_power_dbm(-10));
    CHECK_EQUAL(RF_TEST_OK, rf_test_set_power_dbm(-9));
    CHECK_EQUAL(RF_TEST_ERR_RANGE, rf_test_set_power_dbm(23));
    CHECK_EQUAL(RF_TEST_OK, rf_test_set_power_dbm(22));
    CHECK_EQUAL(22, rf_test_get_config()->power_dbm);

    CHECK_EQUAL(RF_TEST_ERR_RANGE, rf_test_set_spreading_factor(4));
    CHECK_EQUAL(RF_TEST_ERR_RANGE, rf_test_set_spreading_factor(13));
    CHECK_EQUAL(RF_TEST_OK, rf_test_set_spreading_factor(5));
    CHECK_EQUAL(5, rf_test_get_config()->spreading_factor);

    CHECK_EQUAL(RF_TEST_ERR_RANGE, rf_test_set_bandwidth_khz(200));
    CHECK_EQUAL(RF_TEST_OK, rf_test_set_bandwidth_khz(500));
    CHECK_EQUAL(RF_TEST_OK, rf_test_set_bandwidth_khz(250));
    CHECK_EQUAL(250, rf_test_get_config()->bandwidth_khz);

    CHECK_EQUAL(RF_TEST_ERR_RANGE, rf_test_set_coding_rate(4));
    CHECK_EQUAL(RF_TEST_ERR_RANGE, rf_test_set_coding_rate(9));
    CHECK_EQUAL(RF_TEST_OK, rf_test_set_coding_rate(8));
    CHECK_EQUAL(8, rf_test_get_config()->coding_rate);

    CHECK_EQUAL(RF_TEST_ERR_RANGE, rf_test_set_preamble_len(5));
    CHECK_EQUAL(RF_TEST_ERR_RANGE, rf_test_set_preamble_len(65536));
    CHECK_EQUAL(RF_TEST_OK, rf_test_set_preamble_len(65535));
    CHECK_EQUAL(65535, rf_test_get_config()->preamble_len);

    CHECK_EQUAL(RF_TEST_ERR_RANGE, rf_test_set_payload_len(0));
    CHECK_EQUAL(RF_TEST_ERR_RANGE, rf_test_set_payload_len(256));
    CHECK_EQUAL(RF_TEST_OK, rf_test_set_payload_len(255));
    CHECK_EQUAL(255, rf_test_get_config()->payload_len);

    CHECK_EQUAL(RF_TEST_OK, rf_test_set_interval_ms(0));
    CHECK_EQUAL(0UL, rf_test_get_config()->interval_ms);
}

TEST(rf_test_test, not_ready_without_io) {
    rf_test_init(nullptr);
    CHECK_EQUAL(RF_TEST_ERR_NOT_READY, rf_test_set_power_dbm(10));
    CHECK_EQUAL(RF_TEST_ERR_NOT_READY, rf_test_start_packets(1));
    CHECK_EQUAL(RF_TEST_ERR_NOT_READY, rf_test_start_continuous());
    CHECK_EQUAL(RF_TEST_ERR_NOT_READY, rf_test_start_cw());
    CHECK_EQUAL(0UL, rf_test_get_time_on_air_ms());
    rf_test_stop();
    rf_test_process();
    CHECK_EQUAL(0, spy.stop_calls);
}

TEST(rf_test_test, counted_packets_back_to_back) {
    rf_test_set_interval_ms(0);
    CHECK_EQUAL(RF_TEST_OK, rf_test_start_packets(3));

    /* The radio TX timeout covers the time on air */
    CHECK_EQUAL(1, spy.configure_calls);
    CHECK_EQUAL(1712UL + RF_TEST_TX_TIMEOUT_MARGIN, spy.tx_timeout_ms);
    CHECK_EQUAL(1U, spy.sent.size());
    CHECK_EQUAL(25U, spy.sent[0].size());

    rf_test_process(); /* still transmitting */
    CHECK_EQUAL(1U, spy.sent.size());

    finish_packet(RF_TEST_TX_DONE);
    CHECK_EQUAL(2U, spy.sent.size());
    finish_packet(RF_TEST_TX_DONE);
    CHECK_EQUAL(3U, spy.sent.size());
    CHECK_EQUAL(RF_TEST_MODE_PACKETS, rf_test_get_status()->mode);

    finish_packet(RF_TEST_TX_DONE);
    CHECK_EQUAL(3U, spy.sent.size());
    CHECK_EQUAL(3UL, rf_test_get_status()->packets_sent);
    CHECK_EQUAL(RF_TEST_MODE_IDLE, rf_test_get_status()->mode);
    CHECK_EQUAL(1, spy.stop_calls);
}

TEST(rf_test_test, packets_follow_interval_until_stopped) {
    CHECK_EQUAL(RF_TEST_OK, rf_test_start_packets(0));
    CHECK_EQUAL(1U, spy.sent.size());
    CHECK_EQUAL(0UL, rf_test_get_status()->packets_requested);

    finish_packet(RF_TEST_TX_DONE);
    CHECK_EQUAL(1U, spy.sent.size());

    bsp_fake_forward_ticks_ms(999);
    rf_test_process();
    CHECK_EQUAL(1U, spy.sent.size());

    bsp_fake_forward_ticks_ms(1);
    rf_test_process();
    CHECK_EQUAL(2U, spy.sent.size());

    rf_test_stop();
    CHECK_EQUAL(RF_TEST_MODE_IDLE, rf_test_get_status()->mode);
    CHECK_EQUAL(1, spy.stop_calls);
    bsp_fake_forward_ticks_ms(5000);
    rf_test_process();
    CHECK_EQUAL(2U, spy.sent.size());
}

TEST(rf_test_test, failed_packets_are_counted) {
    rf_test_set_interval_ms(0);
    rf_test_start_packets(2);
    finish_packet(RF_TEST_TX_FAILED);
    finish_packet(RF_TEST_TX_DONE);
    CHECK_EQUAL(1UL, rf_test_get_status()->packets_failed);
    CHECK_EQUAL(1UL, rf_test_get_status()->packets_sent);
    CHECK_EQUAL(RF_TEST_MODE_IDLE, rf_test_get_status()->mode);
}

TEST(rf_test_test, payload_carries_sequence_number) {
    rf_test_set_interval_ms(0);
    rf_test_set_payload_len(6);
    rf_test_start_packets(2);
    finish_packet(RF_TEST_TX_DONE);

    const std::vector<uint8_t> FIRST = { 0, 0, 0, 0, 4, 5 };
    const std::vector<uint8_t> SECOND = { 0, 0, 0, 1, 4, 5 };
    CHECK(spy.sent[0] == FIRST);
    CHECK(spy.sent[1] == SECOND);
}

TEST(rf_test_test, continuous_and_cw) {
    CHECK_EQUAL(RF_TEST_OK, rf_test_start_continuous());
    CHECK_EQUAL(1, spy.configure_calls);
    CHECK_EQUAL(1, spy.continuous_calls);
    CHECK_EQUAL(RF_TEST_MODE_CONTINUOUS, rf_test_get_status()->mode);

    /* Settings and other modes wait for stop */
    CHECK_EQUAL(RF_TEST_ERR_BUSY, rf_test_set_frequency_hz(915000000UL));
    CHECK_EQUAL(RF_TEST_ERR_BUSY, rf_test_start_cw());
    CHECK_EQUAL(RF_TEST_ERR_BUSY, rf_test_start_packets(1));

    rf_test_stop();
    CHECK_EQUAL(1, spy.stop_calls);
    CHECK_EQUAL(RF_TEST_OK, rf_test_set_frequency_hz(915000000UL));

    CHECK_EQUAL(RF_TEST_OK, rf_test_start_cw());
    CHECK_EQUAL(1, spy.cw_calls);
    CHECK_EQUAL(915000000UL, spy.config.frequency_hz);
    CHECK_EQUAL(RF_TEST_MODE_CW, rf_test_get_status()->mode);
    rf_test_process(); /* nothing to schedule in CW */
    CHECK_EQUAL(0U, spy.sent.size());
}

TEST(rf_test_test, settings_wait_for_stop_while_sending_packets) {
    rf_test_start_packets(0);
    CHECK_EQUAL(RF_TEST_ERR_BUSY, rf_test_set_power_dbm(10));
    CHECK_EQUAL(RF_TEST_ERR_BUSY, rf_test_set_interval_ms(10));
    rf_test_stop();
    CHECK_EQUAL(RF_TEST_OK, rf_test_set_power_dbm(10));
}
