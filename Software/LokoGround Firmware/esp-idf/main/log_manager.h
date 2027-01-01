#pragma once
//
// Packet log kept directly in flash (port of LOG_MANAGER, which used
// lora_log.txt on the MicroPython filesystem). The "log" partition is a circular
// array of fixed-size records, so it holds as much as the partition allows and
// survives power-off. When full, the oldest entries are overwritten.
//

#include <stdbool.h>

void log_manager_init(void);

// Append one entry; it is written to flash immediately.
void log_manager_add(const char *data);

// Print entries to stdout, numbered from the oldest. last_n <= 0 prints all.
void log_manager_print(int last_n);

// Call cb for each entry, oldest first, numbered as in log_manager_print().
// Stops early if cb returns false.
typedef bool (*log_entry_cb_t)(unsigned num, unsigned seq, const char *data,
                               void *ctx);
void log_manager_foreach(int last_n, log_entry_cb_t cb, void *ctx);

// Erase all entries.
void log_manager_clear(void);
