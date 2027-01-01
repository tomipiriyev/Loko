#include "console.h"
#include "log_manager.h"
#include "packet.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "driver/uart.h"
#include "driver/uart_vfs.h"

static settings_t   *s_settings;
static volatile bool s_exit;
static volatile bool s_wakeup;
static volatile uint32_t s_wakeup_id1;

bool console_exit_requested(void) { return s_exit; }

bool console_wakeup_requested(uint32_t *id1)
{
    if (!s_wakeup) return false;
    s_wakeup = false;
    *id1 = s_wakeup_id1;
    return true;
}

// ---- individual command handlers --------------------------------------------

static void cmd_set(int argc, char **argv)
{
    if (argc < 3) {
        printf("Error: usage 'set gid2|gfreq|gsf|gp2p_key VALUE'\n");
        return;
    }
    const char *tag = argv[1];
    const char *val = argv[2];

    if (strcmp(tag, "gid2") == 0) {
        char *end;
        long p = strtol(val, &end, 10);
        if (*end != '\0') {
            printf("Error: Expected numeric argument for gid2\n");
            return;
        }
        s_settings->id2 = (uint32_t)p;
        settings_save(s_settings);
        printf("OK\n");
    } else if (strcmp(tag, "gfreq") == 0) {
        char *end;
        long p = strtol(val, &end, 10);
        if (*end != '\0') {
            printf("Error: Expected numeric argument for gfreq\n");
            return;
        }
        if (p < 100000000 || p > 1000000000) {
            printf("Error: Invalid frequency, expected value in Hz between "
                   "100MHz and 1000MHz\n");
            return;
        }
        s_settings->freq = (uint32_t)p;
        settings_save(s_settings);
        printf("OK\n");
    } else if (strcmp(tag, "gsf") == 0) {
        char *end;
        long p = strtol(val, &end, 10);
        if (*end != '\0') {
            printf("Error: Expected numeric argument for gsf\n");
            return;
        }
        if (p < 7 || p > 12) {
            printf("Error: Invalid spreading factor, expected 7 to 12\n");
            return;
        }
        s_settings->sf = (uint8_t)p;
        settings_save(s_settings);
        printf("OK\n");
    } else if (strcmp(tag, "gp2p_key") == 0) {
        if (!settings_valid_key_hex(val)) {
            printf("Error: Expected 64 character hexadecimal string for p2p_key\n");
            return;
        }
        settings_set_key_hex(s_settings, val);
        settings_save(s_settings);
        printf("OK\n");
    } else {
        printf("Error: Unknown parameter\n");
    }
}

static void cmd_info(void)
{
    printf("Settings:\n");
    printf("  Device ID (id2): %lu\n", (unsigned long)s_settings->id2);
    printf("  Frequency: %lu Hz\n", (unsigned long)s_settings->freq);
    printf("  Spreading factor (SF): %u\n", s_settings->sf);
    printf("  P2P Key: %s\n", s_settings->p2p_key_hex);
    printf("OK\n");
}

static void cmd_wakeup(int argc, char **argv)
{
    uint32_t id1;
    if (!packet_parse_wakeup_id1(argc >= 2 ? argv[1] : "", &id1)) {
        printf("Error: Expected the tracker's ID1, 0 to 4294967295\n");
        return;
    }
    s_wakeup_id1 = id1;
    s_wakeup = true;
    printf("OK\n");
}

static void cmd_help(void)
{
    printf("Available commands:\n");
    printf("set - 'set gid2 VALUE' or 'set gfreq VALUE' or 'set gsf 7..12' or 'set gp2p_key VALUE'\n");
    printf("info - print current settings\n");
    printf("help - show this text\n");
    printf("wakeup - call sleeping trackers, optional: 'wakeup ID1' to call only one\n");
    printf("log - show log entries, optional: 'log NUMBER' to show last N entries\n");
    printf("clearlog - clear all log entries\n");
    printf("savelog - no longer needed, entries are saved as they arrive\n");
    printf("mem - show memory usage statistics\n");
    printf("exit - exit application (reboots the device)\n");
    printf("OK\n");
}

static void cmd_log(int argc, char **argv)
{
    int n = 0;
    if (argc >= 2) {
        char *end;
        long v = strtol(argv[1], &end, 10);
        if (*end != '\0') {
            printf("Error: Expected numeric argument for number of entries\n");
            return;
        }
        n = (int)v;
    }
    log_manager_print(n);
    printf("OK\n");
}

static void cmd_mem(void)
{
    size_t free_mem = heap_caps_get_free_size(MALLOC_CAP_DEFAULT);
    size_t total_mem = heap_caps_get_total_size(MALLOC_CAP_DEFAULT);
    size_t used_mem = total_mem - free_mem;

    printf("Memory Usage:\n");
    printf("  Free: %u bytes\n", (unsigned)free_mem);
    printf("  Used: %u bytes\n", (unsigned)used_mem);
    printf("  Total: %u bytes\n", (unsigned)total_mem);
    printf("  Percent used: %.1f%%\n", total_mem ? used_mem * 100.0 / total_mem : 0.0);
    printf("OK\n");
}

// ---- dispatch + task --------------------------------------------------------

static void handle_line(char *line)
{
    char *argv[8];
    int argc = 0;
    char *save = NULL;
    for (char *t = strtok_r(line, " \t\r\n", &save); t && argc < 8;
         t = strtok_r(NULL, " \t\r\n", &save)) {
        argv[argc++] = t;
    }
    if (argc == 0) return;

    const char *cmd = argv[0];
    if (strcmp(cmd, "set") == 0)            cmd_set(argc, argv);
    else if (strcmp(cmd, "info") == 0)      cmd_info();
    else if (strcmp(cmd, "help") == 0)      cmd_help();
    else if (strcmp(cmd, "wakeup") == 0)    cmd_wakeup(argc, argv);
    else if (strcmp(cmd, "log") == 0)       cmd_log(argc, argv);
    else if (strcmp(cmd, "clearlog") == 0) { log_manager_clear(); printf("Log cleared\nOK\n"); }
    else if (strcmp(cmd, "savelog") == 0)  { printf("OK\n"); } // entries are already in flash
    else if (strcmp(cmd, "mem") == 0)       cmd_mem();
    else if (strcmp(cmd, "exit") == 0)     { printf("OK\n"); s_exit = true; }
    else                                    printf("Error: Unknown command\n");
}

static void console_task(void *arg)
{
    char line[256];
    printf("> ");
    fflush(stdout);
    while (1) {
        if (fgets(line, sizeof(line), stdin) != NULL) {
            handle_line(line);
            printf("> ");
            fflush(stdout);
        } else {
            vTaskDelay(pdMS_TO_TICKS(50)); // no input available yet
        }
    }
}

void console_start(settings_t *settings)
{
    s_settings = settings;

    // Route stdin/stdout through the UART driver so fgets() blocks on a full
    // line instead of busy-returning. (ESP-IDF v5.2+ API names.)
    uart_driver_install(UART_NUM_0, 256, 0, 0, NULL, 0);
    uart_vfs_dev_use_driver(UART_NUM_0);
    uart_vfs_dev_port_set_rx_line_endings(UART_NUM_0, ESP_LINE_ENDINGS_CR);
    uart_vfs_dev_port_set_tx_line_endings(UART_NUM_0, ESP_LINE_ENDINGS_CRLF);
    setvbuf(stdin, NULL, _IOLBF, 0);

    xTaskCreate(console_task, "console", 4096, NULL, 5, NULL);
}
