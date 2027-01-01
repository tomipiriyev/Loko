#include "button_hold.h"

/* -------------------------------------------------------------------------- */

void button_hold_start(button_hold_t *p_hold, uint32_t hold_ms, uint32_t release_debounce_ms, uint32_t now_ms) {
    p_hold->hold_ms = hold_ms;
    p_hold->release_debounce_ms = release_debounce_ms;
    p_hold->start_ts = now_ms;
    p_hold->released_ts = now_ms;
    p_hold->is_released = false;
}

/* -------------------------------------------------------------------------- */

button_hold_state_t button_hold_update(button_hold_t *p_hold, bool is_pressed, uint32_t now_ms) {
    if (is_pressed == true) {
        p_hold->is_released = false;
        return ((now_ms - p_hold->start_ts) >= p_hold->hold_ms) ? BUTTON_HOLD_DONE : BUTTON_HOLD_IN_PROGRESS;
    }

    if (p_hold->is_released == false) {
        p_hold->is_released = true;
        p_hold->released_ts = now_ms;
    }

    return ((now_ms - p_hold->released_ts) >= p_hold->release_debounce_ms) ? BUTTON_HOLD_RELEASED :
                                                                             BUTTON_HOLD_IN_PROGRESS;
}

/* -------------------------------------------------------------------------- */
