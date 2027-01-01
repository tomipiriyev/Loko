#include "CppUTest/TestHarness.h"

#include <button_hold.h>

/* The firmware polls the button about every 50 ms */
static const uint32_t POLL_MS = 50U;
static const uint32_t HOLD_MS = 3000U;
static const uint32_t DEBOUNCE_MS = 100U;

TEST_GROUP(button_hold_test) {
    button_hold_t hold = {};

    void setup() {
        button_hold_start(&hold, HOLD_MS, DEBOUNCE_MS, 0);
    }

    /* Polls from from_ms (inclusive) to to_ms (exclusive), returns the last state */
    button_hold_state_t poll(bool is_pressed, uint32_t from_ms, uint32_t to_ms) {
        button_hold_state_t state = BUTTON_HOLD_IN_PROGRESS;
        for (uint32_t now = from_ms; (now < to_ms) && (state == BUTTON_HOLD_IN_PROGRESS); now += POLL_MS) {
            state = button_hold_update(&hold, is_pressed, now);
        }
        return state;
    }
};

TEST(button_hold_test, done_after_hold_time) {
    CHECK_EQUAL(BUTTON_HOLD_IN_PROGRESS, poll(true, 0, HOLD_MS));
    CHECK_EQUAL(BUTTON_HOLD_DONE, button_hold_update(&hold, true, HOLD_MS));
}

TEST(button_hold_test, early_release_ends_the_hold_after_the_debounce_time) {
    CHECK_EQUAL(BUTTON_HOLD_IN_PROGRESS, poll(true, 0, 1000));

    CHECK_EQUAL(BUTTON_HOLD_IN_PROGRESS, button_hold_update(&hold, false, 1000));
    CHECK_EQUAL(BUTTON_HOLD_IN_PROGRESS, button_hold_update(&hold, false, 1099));
    CHECK_EQUAL(BUTTON_HOLD_RELEASED, button_hold_update(&hold, false, 1100));
}

TEST(button_hold_test, short_slip_does_not_end_the_hold) {
    CHECK_EQUAL(BUTTON_HOLD_IN_PROGRESS, poll(true, 0, 1500));
    /* Two released readings in a row, then pressed again */
    CHECK_EQUAL(BUTTON_HOLD_IN_PROGRESS, button_hold_update(&hold, false, 1500));
    CHECK_EQUAL(BUTTON_HOLD_IN_PROGRESS, button_hold_update(&hold, false, 1550));
    CHECK_EQUAL(BUTTON_HOLD_IN_PROGRESS, poll(true, 1600, 2500));
    /* A second slip starts a new debounce time, it does not add up with the first one */
    CHECK_EQUAL(BUTTON_HOLD_IN_PROGRESS, button_hold_update(&hold, false, 2500));
    CHECK_EQUAL(BUTTON_HOLD_IN_PROGRESS, button_hold_update(&hold, false, 2550));
    CHECK_EQUAL(BUTTON_HOLD_IN_PROGRESS, poll(true, 2600, HOLD_MS));

    /* The slips do not extend the hold time */
    CHECK_EQUAL(BUTTON_HOLD_DONE, button_hold_update(&hold, true, HOLD_MS));
}

TEST(button_hold_test, slip_at_the_end_only_delays_done) {
    CHECK_EQUAL(BUTTON_HOLD_IN_PROGRESS, poll(true, 0, HOLD_MS));
    CHECK_EQUAL(BUTTON_HOLD_IN_PROGRESS, button_hold_update(&hold, false, HOLD_MS));
    CHECK_EQUAL(BUTTON_HOLD_DONE, button_hold_update(&hold, true, HOLD_MS + POLL_MS));
}

TEST(button_hold_test, never_pressed) {
    /* The device woke up without a button press, for example by USB unplug */
    CHECK_EQUAL(BUTTON_HOLD_IN_PROGRESS, button_hold_update(&hold, false, 0));
    CHECK_EQUAL(BUTTON_HOLD_RELEASED, button_hold_update(&hold, false, DEBOUNCE_MS));
}

TEST(button_hold_test, tick_counter_wraps_around) {
    const uint32_t START = UINT32_MAX - 1000U;
    button_hold_start(&hold, HOLD_MS, DEBOUNCE_MS, START);

    CHECK_EQUAL(BUTTON_HOLD_IN_PROGRESS, button_hold_update(&hold, true, START));
    /* The slip begins before the wrap-around and ends after it */
    CHECK_EQUAL(BUTTON_HOLD_IN_PROGRESS, button_hold_update(&hold, false, UINT32_MAX - 20U));
    CHECK_EQUAL(BUTTON_HOLD_IN_PROGRESS, button_hold_update(&hold, false, 30U));
    CHECK_EQUAL(BUTTON_HOLD_IN_PROGRESS, button_hold_update(&hold, true, 80U));
    CHECK_EQUAL(BUTTON_HOLD_IN_PROGRESS, button_hold_update(&hold, true, START + HOLD_MS - 1U));
    CHECK_EQUAL(BUTTON_HOLD_DONE, button_hold_update(&hold, true, START + HOLD_MS));
}
