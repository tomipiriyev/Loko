#include "settings.h"

#include <string.h>
#include <stdlib.h>
#include <ctype.h>

#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"

static const char *TAG = "settings";
#define NVS_NS "loko"

static const char *DEFAULT_KEY =
    "0000000000000000000000000000000000000000000000000000000000000000";

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool settings_valid_key_hex(const char *hex)
{
    if (strlen(hex) != 64) return false;
    for (int i = 0; i < 64; i++) {
        if (hexval(hex[i]) < 0) return false;
    }
    return true;
}

void settings_set_key_hex(settings_t *s, const char *hex)
{
    strncpy(s->p2p_key_hex, hex, 64);
    s->p2p_key_hex[64] = '\0';
    for (int i = 0; i < 32; i++) {
        s->key[i] = (uint8_t)((hexval(s->p2p_key_hex[i * 2]) << 4) |
                              hexval(s->p2p_key_hex[i * 2 + 1]));
    }
}

void settings_save(const settings_t *s)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_open failed: %s", esp_err_to_name(err));
        return;
    }
    nvs_set_u32(h, "id2", s->id2);
    nvs_set_u32(h, "freq", s->freq);
    nvs_set_u8(h, "sf", s->sf);
    nvs_set_str(h, "p2p_key", s->p2p_key_hex);
    nvs_commit(h);
    nvs_close(h);
    ESP_LOGI(TAG, "Save settings: id2=%lu freq=%lu sf=%u key=%s",
             (unsigned long)s->id2, (unsigned long)s->freq, s->sf, s->p2p_key_hex);
}

void settings_init(settings_t *s)
{
    // Defaults (match SETTINGS.data in main.py).
    s->id2 = 0;
    s->freq = 868000000;
    s->sf = 10;
    settings_set_key_hex(s, DEFAULT_KEY);

    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        uint32_t v;
        if (nvs_get_u32(h, "id2", &v) == ESP_OK) s->id2 = v;
        if (nvs_get_u32(h, "freq", &v) == ESP_OK) s->freq = v;
        uint8_t sf;
        if (nvs_get_u8(h, "sf", &sf) == ESP_OK && sf >= 7 && sf <= 12) s->sf = sf;
        char keystr[65];
        size_t len = sizeof(keystr);
        if (nvs_get_str(h, "p2p_key", keystr, &len) == ESP_OK &&
            settings_valid_key_hex(keystr)) {
            settings_set_key_hex(s, keystr);
        }
        nvs_close(h);
    } else {
        ESP_LOGW(TAG, "Settings not found, using defaults (%s)", esp_err_to_name(err));
        settings_save(s);
    }

    // Legacy migration: a value stored in MHz becomes Hz.
    if (s->freq < 1000) {
        s->freq *= 1000000;
        settings_save(s);
    }

    ESP_LOGI(TAG, "Load settings: id2=%lu freq=%lu sf=%u key=%s",
             (unsigned long)s->id2, (unsigned long)s->freq, s->sf, s->p2p_key_hex);
}
