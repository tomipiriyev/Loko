# Loko Ground Station

Receiver firmware for the "Loko" LoRa GPS-tracker system. Remote trackers
transmit GPS positions over LoRa; this ground station decodes them, logs every
packet, and relays the position of the configured tracker to a phone over BLE
(Nordic UART Service).

This repository contains two implementations of the same firmware:

| | Language | Runtime | Entry point |
|---|---|---|---|
| **Reference** | MicroPython | MicroPython on ESP32 | [`main.py`](main.py) |
| **Native port** | C | ESP-IDF (FreeRTOS) | [`main/main.c`](main/main.c) |

`main.py` is kept as the behavioral reference. The C port mirrors it
feature-for-feature using native ESP-IDF components.

## Native (C / ESP-IDF) build

Requires **ESP-IDF v5.2 or newer** (verified building on v5.5) and the `esp32`
target with **4MB flash** (original WROOM-class module — note GPIO35/39 are
input-only). NimBLE + mbedTLS make the app ~0.6MB, which does not fit a 2MB part.

```sh
# One-time, in the repo root:
idf.py set-target esp32

# Build, flash, and watch the serial console:
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

The serial console exposes the command REPL (`help`, `info`, `set ...`, `wakeup`,
`log`, `mem`, `exit`). Settings persist to NVS, the packet log to its own flash
partition.

### Native code layout (`main/`)

| File | Responsibility | Replaces (in `main.py`) |
|---|---|---|
| `main.c` | `app_main`, GPIO/NVS setup, button task, receive loop | `main()`, `button_timer` |
| `pins.h` | Production pin map | the `if 1:` pin block |
| `settings.[ch]` | Config in NVS | `SETTINGS` |
| `log_manager.[ch]` | Circular packet log in flash | `LOG_MANAGER` |
| `console.[ch]` | Serial command REPL task | `COMMAND_RECEIVER` |
| `ble_nus.[ch]` | NimBLE Nordic UART Service | `LOKO_BLE` |
| `lora.[ch]` | LoRa UART AT-command driver | `lora_set` / `lora_data_receive` |
| `battery.[ch]` | ADC battery sense | `battery_level` |
| `packet.[ch]` | Packet decode (CSV / binary / AES) | `parse_*` / `bin_unpack_*` |

### Notable mapping decisions

- **AES**: `ucryptolib.aes(key, 1)` (ECB, 32-byte key) → mbedTLS AES-256-ECB.
- **Settings store**: `settings.json` → NVS key/value (`loko` namespace).
- **Log store**: `lora_log.txt` → a raw 2.2 MB `log` partition used as a
  circular array of 128-byte records (about 17,900 entries, oldest overwritten).
- **Log download over BLE**: write `log` to the NUS RX
  characteristic and the entries are streamed back on TX; `stop` cancels and
  `clearlog` erases the log.
- **Wake-up call** (C port only): `wakeup` on the serial console calls every
  tracker that sleeps in request mode, `wakeup ID1` calls one. A called tracker
  gets a GPS fix, sends one position and goes back to sleep. Both ends need the
  same frequency and SF. The packet is described in the LoKo-Air README.
  The phone can write the same command to the NUS RX characteristic; the reply
  is `Wakeup sent`, `Wakeup failed` or `Error: invalid ID1`.
- **Battery**: the C port uses the ADC's factory calibration, averages 32
  readings and maps voltage to percent with a LiPo discharge curve; `main.py`
  still uses one fixed scale and a linear 3.3 to 4.2 V range.
- **REPL thread**: `_thread` + `input()` → a FreeRTOS task reading the console
  UART; `exit` reboots the device (`esp_restart`) since there is no host shell.
- **Timestamps**: the RTC is unset without SNTP, so entries fall back to
  `LOG-N`, exactly like the MicroPython version.
- **lat/lon precision**: kept as strings on the CSV path (no `float()`), matching
  the original's deliberate avoidance of 5-digit rounding.

## Reference (MicroPython) firmware

Flash MicroPython to the ESP32, then upload `main.py` (it auto-runs as
`main.py` on boot):

```sh
mpremote cp main.py :main.py
```
