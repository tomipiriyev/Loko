#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    BUTTON_HOLD_IN_PROGRESS, /* Still held, or released for less than the debounce time */
    BUTTON_HOLD_DONE,        /* Held for hold_ms */
    BUTTON_HOLD_RELEASED,    /* Released before hold_ms */
} button_hold_state_t;

/* Detects a button hold. The button counts as released only once it has read released for
 * release_debounce_ms without a break, so contact bounce or a short slip does not end the hold. */
typedef struct {
    uint32_t hold_ms;
    uint32_t release_debounce_ms;
    uint32_t start_ts;
    uint32_t released_ts; /* First released reading of the current release */
    bool is_released;
} button_hold_t;

void button_hold_start(button_hold_t *p_hold, uint32_t hold_ms, uint32_t release_debounce_ms, uint32_t now_ms);
button_hold_state_t button_hold_update(button_hold_t *p_hold, bool is_pressed, uint32_t now_ms);

#ifdef __cplusplus
}
#endif
