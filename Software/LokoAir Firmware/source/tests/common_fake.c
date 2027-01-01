#include <stdbool.h>

#include <bsp.h>

#include <gnss_trace.h>

gtrace_t *app_get_gtrace_context(void) {
    static gtrace_t gtrace_fake = { 0 };
    return &gtrace_fake;
}

void lorawan_init(bool force_join) {
    (void)force_join;
}

bool lorawan_deinit(void) {
    return true;
}

void lorawan_reset_ram_backup_context(void) {
    // do nothing, it is for test only
}
