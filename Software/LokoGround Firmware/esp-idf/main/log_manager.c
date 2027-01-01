#include "log_manager.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_partition.h"
#include "esp_log.h"

static const char *TAG = "log";

#define REC_MAGIC    0x31474F4Cu   // "LOG1"
#define REC_SIZE     128
#define SECTOR_SIZE  4096
#define PER_SECTOR   (SECTOR_SIZE / REC_SIZE)

typedef struct {
    uint32_t magic;
    uint32_t seq;                  // 1, 2, 3, ... ; also selects the slot
    char     data[REC_SIZE - 8];   // NUL-terminated
} record_t;

_Static_assert(sizeof(record_t) == REC_SIZE, "record size");

static const esp_partition_t *s_part;
static uint32_t          s_slots;  // records the partition can hold
static uint32_t          s_head;   // newest sequence number used, 0 = none
static uint32_t          s_count;  // valid records stored
static SemaphoreHandle_t s_mutex;

static uint32_t slot_of(uint32_t seq) { return (seq - 1) % s_slots; }

static bool is_record(const record_t *r, uint32_t slot)
{
    return r->magic == REC_MAGIC && r->seq != 0 && slot_of(r->seq) == slot;
}

static bool is_erased(const void *p, size_t n)
{
    const uint8_t *b = p;
    for (size_t i = 0; i < n; i++) {
        if (b[i] != 0xFF) return false;
    }
    return true;
}

// Erase the sector starting at 'slot', dropping the records it held.
static esp_err_t erase_sector(uint32_t slot)
{
    record_t r;
    for (uint32_t i = slot; i < slot + PER_SECTOR; i++) {
        if (esp_partition_read(s_part, i * REC_SIZE, &r, sizeof(r)) == ESP_OK &&
            is_record(&r, i) && s_count > 0) {
            s_count--;
        }
    }
    return esp_partition_erase_range(s_part, slot * REC_SIZE, SECTOR_SIZE);
}

void log_manager_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
    s_part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                      ESP_PARTITION_SUBTYPE_ANY, "log");
    if (!s_part) {
        ESP_LOGE(TAG, "No 'log' partition; packets will not be logged");
        return;
    }
    s_slots = s_part->size / SECTOR_SIZE * PER_SECTOR;
    s_head = 0;
    s_count = 0;

    // Find the newest record and count what is stored.
    record_t *buf = malloc(SECTOR_SIZE);
    if (!buf) {
        ESP_LOGE(TAG, "No memory to scan the log");
        s_part = NULL;
        return;
    }
    for (uint32_t slot = 0; slot < s_slots; slot += PER_SECTOR) {
        if (esp_partition_read(s_part, slot * REC_SIZE, buf, SECTOR_SIZE) != ESP_OK) {
            continue;
        }
        for (uint32_t i = 0; i < PER_SECTOR; i++) {
            if (!is_record(&buf[i], slot + i)) continue;
            s_count++;
            if (buf[i].seq > s_head) s_head = buf[i].seq;
        }
    }
    free(buf);
    ESP_LOGI(TAG, "Loaded %u log entries (room for %u)",
             (unsigned)s_count, (unsigned)s_slots);
}

void log_manager_add(const char *data)
{
    if (!s_part) return;
    xSemaphoreTake(s_mutex, portMAX_DELAY);

    record_t r;
    uint32_t slot;
    esp_err_t err = ESP_OK;
    for (;;) {
        slot = slot_of(s_head + 1);
        if (slot % PER_SECTOR == 0) {
            err = erase_sector(slot);
            break;
        }
        // A power cut mid-write can leave a dirty slot; skip over it.
        err = esp_partition_read(s_part, slot * REC_SIZE, &r, sizeof(r));
        if (err != ESP_OK || is_erased(&r, sizeof(r))) break;
        s_head++;
    }

    memset(&r, 0, sizeof(r));
    r.magic = REC_MAGIC;
    r.seq = s_head + 1;
    strncpy(r.data, data, sizeof(r.data) - 1);

    if (err == ESP_OK) {
        err = esp_partition_write(s_part, slot * REC_SIZE, &r, sizeof(r));
    }
    if (err == ESP_OK) {
        s_head = r.seq;
        s_count++;
    } else {
        ESP_LOGW(TAG, "Failed to write log: %s", esp_err_to_name(err));
    }
    xSemaphoreGive(s_mutex);
}

void log_manager_foreach(int last_n, log_entry_cb_t cb, void *ctx)
{
    if (!s_part) return;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    uint32_t head = s_head;
    uint32_t count = s_count;
    xSemaphoreGive(s_mutex);

    uint32_t skip = (last_n > 0 && (uint32_t)last_n < count) ? count - last_n : 0;
    uint32_t first = head > s_slots ? head - s_slots + 1 : 1;
    uint32_t num = 0;

    // A full listing takes minutes, so the lock is held only while reading each
    // record; packets keep being received and logged in the meantime.
    for (uint32_t seq = first; seq <= head; seq++) {
        record_t r;
        uint32_t slot = slot_of(seq);
        xSemaphoreTake(s_mutex, portMAX_DELAY);
        esp_err_t err = esp_partition_read(s_part, slot * REC_SIZE, &r, sizeof(r));
        xSemaphoreGive(s_mutex);
        if (err != ESP_OK || !is_record(&r, slot) || r.seq != seq) continue;
        if (++num <= skip) continue;
        r.data[sizeof(r.data) - 1] = '\0';
        if (!cb(num, seq, r.data, ctx)) break;
    }
}

static bool print_entry(unsigned num, unsigned seq, const char *data, void *ctx)
{
    printf("%u. [LOG-%u] %s\n", num, seq, data);
    return true;
}

void log_manager_print(int last_n)
{
    if (!s_part || s_count == 0) {
        printf("Log is empty\n");
        return;
    }
    printf("--- Log Entries ---\n");
    log_manager_foreach(last_n, print_entry, NULL);
    printf("------------------\n");
}

void log_manager_clear(void)
{
    if (!s_part) return;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    uint8_t *buf = malloc(SECTOR_SIZE);
    bool ok = true;
    // Skip sectors that are already blank: erasing all of them takes a while.
    for (uint32_t off = 0; off < s_part->size; off += SECTOR_SIZE) {
        if (buf && esp_partition_read(s_part, off, buf, SECTOR_SIZE) == ESP_OK &&
            is_erased(buf, SECTOR_SIZE)) {
            continue;
        }
        if (esp_partition_erase_range(s_part, off, SECTOR_SIZE) != ESP_OK) ok = false;
    }
    free(buf);
    s_head = 0;
    s_count = 0;
    if (ok) {
        ESP_LOGI(TAG, "Log cleared");
    } else {
        ESP_LOGW(TAG, "Failed to clear log");
    }
    xSemaphoreGive(s_mutex);
}
