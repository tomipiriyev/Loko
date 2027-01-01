#include "log_download.h"
#include "log_manager.h"
#include "ble_nus.h"
#include "packet.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

static const char *TAG = "download";

static TaskHandle_t  s_task;
static volatile bool s_active;
static volatile bool s_stop;
static volatile bool s_clear; // the pending request is clearlog, not log
static volatile bool s_wakeup; // a wake-up call is requested or being sent
static volatile uint32_t s_wakeup_id1;

// Lines are packed into one buffer so each notification is as full as possible.
typedef struct {
    char   buf[244];
    size_t len;
} stream_t;

static bool stream_flush(stream_t *st)
{
    if (st->len == 0) return true;
    bool ok = ble_nus_write(st->buf, st->len);
    st->len = 0;
    return ok;
}

static bool stream_put(stream_t *st, const char *text)
{
    size_t max = ble_nus_chunk_size();
    if (max > sizeof(st->buf)) max = sizeof(st->buf);

    for (size_t left = strlen(text); left > 0;) {
        if (st->len >= max && !stream_flush(st)) return false;
        size_t n = max - st->len;
        if (n > left) n = left;
        memcpy(st->buf + st->len, text, n);
        st->len += n;
        text += n;
        left -= n;
    }
    return true;
}

static bool send_entry(unsigned num, unsigned seq, const char *data, void *ctx)
{
    char line[180];
    snprintf(line, sizeof(line), "%u. [LOG-%u] %s\n", num, seq, data);
    return !s_stop && stream_put(ctx, line);
}

static void download_task(void *arg)
{
    static stream_t st;
    while (1) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        st.len = 0;

        if (s_clear) {
            log_manager_clear();
            stream_put(&st, "Log cleared\nOK\n"); // same reply as on USB
            stream_flush(&st);
            s_active = false;
            continue;
        }
        ESP_LOGI(TAG, "Sending log over BLE");

        bool ok = stream_put(&st, "--- Log Entries ---\n");
        if (ok) log_manager_foreach(0, send_entry, &st);
        stream_put(&st, s_stop ? "--- Stopped ---\n" : "------------------\n");
        stream_flush(&st);

        ESP_LOGI(TAG, "Log download %s", s_stop ? "stopped" : "finished");
        s_active = false;
    }
}

// True if text is just the command word, ignoring case (phone keyboards like to
// capitalise the first letter) and trailing spaces or line endings.
static bool is_command(const char *text, const char *word)
{
    size_t n = strlen(word);
    return strncasecmp(text, word, n) == 0 &&
           text[n + strspn(text + n, " \r\n")] == '\0';
}

// Runs in the BLE host task: only hand the work over, never block here.
static void on_command(const char *text)
{
    while (*text == ' ') text++;

    if (is_command(text, "stop")) {
        s_stop = true;
        return;
    }
    bool wakeup = strncasecmp(text, "wakeup", 6) == 0 &&
                  strchr(" \r\n", text[6]) != NULL; // also matches the final NUL
    bool clear = is_command(text, "clearlog");
    if (!wakeup && !clear && !is_command(text, "log")) return;
    // One request at a time; 'stop' a download first.
    if (s_active || s_wakeup) return;

    if (wakeup) {
        uint32_t id1;
        if (!packet_parse_wakeup_id1(text + 6, &id1)) {
            ble_nus_send("Error: invalid ID1");
            return;
        }
        s_wakeup_id1 = id1;
        s_wakeup = true;
        return;
    }

    s_clear = clear;
    s_stop = false;
    s_active = true;
    xTaskNotifyGive(s_task);
}

void log_download_init(void)
{
    xTaskCreate(download_task, "download", 4096, NULL, 4, &s_task);
    ble_nus_set_rx_handler(on_command);
}

bool log_download_wakeup_requested(uint32_t *id1)
{
    if (!s_wakeup) return false;
    *id1 = s_wakeup_id1;
    return true;
}

void log_download_wakeup_done(bool sent)
{
    ble_nus_send(sent ? "Wakeup sent" : "Wakeup failed");
    s_wakeup = false;
}

bool log_download_active(void)
{
    return s_active;
}
