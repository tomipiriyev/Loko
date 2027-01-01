# Loko Ground Station

Receiver firmware for the "Loko" LoRa GPS-tracker system. Remote trackers
transmit GPS positions over LoRa; this ground station decodes them, logs every
packet, and relays the position of the configured tracker to a phone over BLE
(Nordic UART Service).

The firmware is written in C for ESP-IDF (FreeRTOS).

## Build

Requires **ESP-IDF v5.2 or newer** (verified building on v5.5) and the `esp32`
target with **4MB flash** (original WROOM-class module — note GPIO35/39 are
input-only). NimBLE + mbedTLS make the app ~0.6MB, which does not fit a 2MB part.

```sh
# One-time, in this folder:
idf.py set-target esp32

# Build, flash, and watch the serial console:
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

The serial console exposes the command REPL (`help`, `info`, `set ...`, `wakeup`,
`log`, `mem`, `exit`). Settings persist to NVS, the packet log to its own flash
partition.

### Code layout (`main/`)

| File | Responsibility |
|---|---|
| `main.c` | `app_main`, GPIO/NVS setup, button task, receive loop |
| `pins.h` | Production pin map |
| `settings.[ch]` | Config in NVS |
| `log_manager.[ch]` | Circular packet log in flash |
| `log_download.[ch]` | Commands over BLE |
| `console.[ch]` | Serial command REPL task |
| `ble_nus.[ch]` | NimBLE Nordic UART Service |
| `lora.[ch]` | LoRa UART AT-command driver |
| `battery.[ch]` | ADC battery sense |
| `packet.[ch]` | Packet decode (CSV / binary / AES) |

### Notes

- **AES**: mbedTLS AES-256-ECB with a 32-byte key.
- **Settings store**: NVS key/value (`loko` namespace).
- **Log store**: a raw 2.2 MB `log` partition used as a
  circular array of 128-byte records (about 17,900 entries, oldest overwritten).
- **Log download over BLE**: write `log` to the NUS RX
  characteristic and the entries are streamed back on TX; `stop` cancels and
  `clearlog` erases the log.
- **Wake-up call**: `wakeup` on the serial console calls every
  tracker that sleeps in request mode, `wakeup ID1` calls one. A called tracker
  gets a GPS fix, sends one position and goes back to sleep. Both ends need the
  same frequency and SF. The packet is described in the LoKo-Air README.
  The phone can write the same command to the NUS RX characteristic; the reply
  is `Wakeup sent`, `Wakeup failed` or `Error: invalid ID1`.
- **Battery**: uses the ADC's factory calibration, averages 32 readings and maps
  voltage to percent with a LiPo discharge curve.
- **Serial console**: a FreeRTOS task reading the console
  UART; `exit` reboots the device (`esp_restart`).
- **Timestamps**: there is no clock source, so entries are numbered `LOG-N`.
- **lat/lon precision**: kept as strings on the CSV path (no `float()`), so the
  coordinates are not rounded.
