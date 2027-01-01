#include "lora.h"
#include "pins.h"

#include <string.h>
#include <stdio.h>

#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

static const char *TAG = "lora";

void lora_init(void)
{
    const uart_config_t cfg = {
        .baud_rate = LORA_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity    = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(LORA_UART_NUM, LORA_UART_BUFSIZE * 2,
                                        LORA_UART_BUFSIZE * 2, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(LORA_UART_NUM, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(LORA_UART_NUM, LORA_UART_TX, LORA_UART_RX,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_LOGI(TAG, "UART%d up @ %d baud", LORA_UART_NUM, LORA_UART_BAUD);
}

static void lora_write_str(const char *s)
{
    uart_write_bytes(LORA_UART_NUM, s, strlen(s));
}

// Read and log whatever the module replies within timeout_ms.
static void lora_log_response(uint32_t timeout_ms)
{
    char buf[256];
    int len = uart_read_bytes(LORA_UART_NUM, (uint8_t *)buf, sizeof(buf) - 1,
                              pdMS_TO_TICKS(timeout_ms));
    if (len > 0) {
        buf[len] = '\0';
        ESP_LOGI(TAG, "Resp: %s", buf);
    }
}

// Hz -> MHz text for the module, exact: 868000000 -> "868", 868500000 -> "868.5".
static void format_mhz(char *out, size_t size, uint32_t freq_hz)
{
    int n = snprintf(out, size, "%lu.%06lu", (unsigned long)(freq_hz / 1000000),
                     (unsigned long)(freq_hz % 1000000));
    while (out[n - 1] == '0') out[--n] = '\0';
    if (out[n - 1] == '.') out[--n] = '\0';
}

void lora_set(uint32_t freq_hz, uint8_t sf)
{
    // The module expects the frequency in MHz.
    char freq_mhz[16];
    format_mhz(freq_mhz, sizeof(freq_mhz), freq_hz);

    lora_write_str("AT+MODE=TEST\r\n");
    vTaskDelay(pdMS_TO_TICKS(1000));
    lora_log_response(100);

    char cmd[96];
    snprintf(cmd, sizeof(cmd),
             "AT+TEST=RFCFG,%s,SF%u,125,12,15,14,ON,OFF,OFF\r\n",
             freq_mhz, (unsigned)sf);
    lora_write_str(cmd);
    vTaskDelay(pdMS_TO_TICKS(1000));
    lora_log_response(100);
}

void lora_data_receive(void)
{
    lora_write_str("AT+TEST=RXLRPKT\r\n");
    vTaskDelay(pdMS_TO_TICKS(500));
    lora_log_response(100);
}

#define TX_DONE_TIMEOUT_MS 4000

bool lora_send(const uint8_t *data, size_t len)
{
    lora_write_str("AT+TEST=TXLRPKT,\"");
    for (size_t i = 0; i < len; i++) {
        char hex[3];
        snprintf(hex, sizeof(hex), "%02X", data[i]);
        lora_write_str(hex);
    }
    lora_write_str("\"\r\n");

    // The module echoes the command, then reports "+TEST: TX DONE".
    char reply[256] = "";
    size_t got = 0;
    bool done = false;
    for (int waited = 0; !done && waited < TX_DONE_TIMEOUT_MS; waited += 100) {
        got += lora_read(reply + got, sizeof(reply) - got, 100);
        done = strstr(reply, "TX DONE") != NULL;
    }
    ESP_LOGI(TAG, "Resp: %s", reply);

    // Sending ends reception, so always switch it back on.
    lora_data_receive();
    return done;
}

int lora_read(char *buf, size_t maxlen, uint32_t timeout_ms)
{
    int len = uart_read_bytes(LORA_UART_NUM, (uint8_t *)buf, maxlen - 1,
                              pdMS_TO_TICKS(timeout_ms));
    if (len < 0) len = 0;
    buf[len] = '\0';
    return len;
}
