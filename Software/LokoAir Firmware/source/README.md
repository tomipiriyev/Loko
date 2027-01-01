# LoKo-Air

Battery-powered LoRa GPS tracker firmware for the **STM32WLE5** microcontroller (Seeed LoRa E5 mini). Supports dual radio modes (P2P LoRa and LoRaWAN), integrated GNSS tracking, and ultra-low-power operation.

---

## Hardware

| Component | Details                                        |
| --------- | ---------------------------------------------- |
| MCU       | STM32WLE5 (ARM Cortex-M4 + Sub-GHz radio)      |
| GNSS      | PA1010D (NMEA via UART)                        |
| Radio     | STM32 SubGHz (LoRa / FSK)                      |
| Storage   | Internal flash (settings + GNSS trace history) |
| Power     | Li-Ion battery, USB 5V charger detection       |

---

## Building

CMake-based build with Kconfig configuration.

```sh
cmake -B build
cmake --build build
```

Output files are generated in `build/out/` (ELF + binary).

---

## CLI Commands

Commands are sent over the debug UART interface (CR/LF terminated). Use `help` to list all commands at runtime.

| Category         | Command                               | Description                                                                                |
| ---------------- | ------------------------------------- | ------------------------------------------------------------------------------------------ |
| System           | `help`                                | Print all available commands                                                               |
| System           | `info`                                | Print current settings                                                                     |
| System           | `reset`                               | Reset the MCU. This command has `b` argument to switch device to bootloader mode `reset b` |
| System           | `erase`                               | Erase all settings(to Defaults) and LoRaWAN session data                                   |
|                  |                                       |                                                                                            |
| Timing & Wakeup  | `wakeup period <seconds>`             | Auto-wakeup interval in seconds. Values ≤ 5 enable online tracking mode                    |
| Timing & Wakeup  | `send every <n>`                      | Transmit data every N wakeup cycles (0 = disabled)                                         |
| Timing & Wakeup  | `gtrace every <n>`                    | Save a GNSS trace record every N wakeup cycles (0 = disabled)                              |
| Sleep Scheduling | `sleep set <start_HH:MM> <end_HH:MM>` | Configure the daily sleep window (UTC). Ex: `sleep set 22:00 07:30`                        |
| Sleep Scheduling | `sleep set off`                       | Disable the daily sleep scheduler                                                          |
|                  |                                       |                                                                                            |
| P2P LoRa Mode    | `set id1 <value>`                     | Set primary device ID (32-bit integer)                                                     |
| P2P LoRa Mode    | `set id2 <value>`                     | Set secondary device ID (32-bit integer)                                                   |
| P2P LoRa Mode    | `extended <0\|1>`                     | Include altitude and speed in P2P packets (selects v4 instead of v3)                       |
| P2P LoRa Mode    | `request mode <0\|1>`                 | Enable remote wakeup via radio command                                                     |
| P2P LoRa Mode    | `set freq <hz>`                       | LoRa frequency in Hz (e.g. `866000000`)                                                    |
| P2P LoRa Mode    | `set sf <7-12>`                       | LoRa spreading factor (7–12, default 10)                                                   |
| P2P LoRa Mode    | `set tx <dbm>`                        | TX power in dBm (e.g. `10`, `22`)                                                          |
| P2P LoRa Mode    | `p2p encryption <0\|1>`               | Enable / disable payload encryption                                                        |
| P2P LoRa Mode    | `set p2p-key <64 hex chars>`          | 32-byte AES-256 encryption key as 64 hex characters                                        |
|                  |                                       |                                                                                            |
| LoRaWAN Mode     | `enable lorawan mode <0\|1>`          | Switch between P2P (0) and LoRaWAN (1) mode                                                |
| LoRaWAN Mode     | `set dev-eui <16 hex chars>`          | Device EUI (8 bytes)                                                                       |
| LoRaWAN Mode     | `set app-eui <16 hex chars>`          | Application / Join Server EUI (8 bytes)                                                    |
| LoRaWAN Mode     | `set app-key <32 hex chars>`          | Application root key (16 bytes)                                                            |
| LoRaWAN Mode     | `set region <name>`                   | LoRaWAN region. Use `set region ?` to list options                                         |
|                  |                                       |                                                                                            |
| Meshtastic Mode  | `enable meshtastic mode <0\|1>`       | Send positions as Meshtastic packets (1) instead of P2P (0). Turns LoRaWAN mode off        |
| Meshtastic Mode  | `set mesh-freq <hz>`                  | Meshtastic frequency in Hz (default `869525000`)                                           |
| Meshtastic Mode  | `set mesh-preset <name>`              | Modem preset, e.g. `LongFast` (default). Use `set mesh-preset ?` to list options           |
| Meshtastic Mode  | `set mesh-channel [name]`             | Channel name, case sensitive, up to 11 characters. No name: the preset name is used        |
| Meshtastic Mode  | `set mesh-key <hex>`                  | Channel key: `01` default key, `00` none, or 32/64 hex chars for AES-128/AES-256           |
| Meshtastic Mode  | `set mesh-hops <0-7>`                 | Hop limit (default 3)                                                                      |
|                  |                                       |                                                                                            |
| GNSS             | `set gnss mode <0-4>`                 | Navigation mode: 0 Normal, 1 Fitness, 2 Aviation, 3 Balloon, 4 Stationary                  |
|                  |                                       |                                                                                            |
| GNSS Trace Log   | `gtrace print`                        | Print all stored GNSS trace records                                                        |
| GNSS Trace Log   | `gtrace erase`                        | Erase all GNSS trace records from flash                                                    |
|                  |                                       |                                                                                            |
| Debug            | `debug <0\|1>`                        | Enable / disable verbose debug output over UART                                            |
|                  |                                       |                                                                                            |

Available LoRaWAN regions: `AS923`, `AU915`, `CN470`, `CN779`, `EU433`, `EU868`, `IN865`, `KR920`, `RU864`, `US915`

---

## Operating Modes

### Radio Mode

Select via `enable lorawan mode` or `enable meshtastic mode`. The modes are exclusive: enabling one turns the other off, and P2P is used when both are off.

- **P2P mode (default)** — direct LoRa communication using a fixed frequency, TX power, and encryption key. Packets are compact binary frames (17–20 bytes unencrypted, 25 bytes encrypted).
- **LoRaWAN mode** — standard LoRaWAN OTAA join with Cayenne LPP payload (GPS coordinates + battery voltage). Uses the configured region, Dev EUI, App EUI, and App Key.
- **Meshtastic mode** — positions are broadcast as Meshtastic packets that any Meshtastic node on the same frequency, preset and channel can receive (see [Meshtastic Format](#meshtastic-format)). Transmit only: the device never listens, so standby current is unchanged. Request mode is not available in this mode.

> **Note:** Settings saved by v2.1.x are migrated on the first boot after the update. Flashing an older firmware afterwards resets the settings to defaults.

### Tracking Mode

Selected automatically based on `wakeup period`:

- **Deep sleep tracking** (`wakeup period > 5`) — the device acquires a GPS fix, transmits, then enters MCU standby. Woken by RTC alarm after the configured interval. Maximizes battery life.
- **Online tracking** (`wakeup period ≤ 5`) — continuous operation without deep sleep. The device loops between GNSS acquisition and transmission on a short interval. Higher power draw, suitable for real-time tracking.

The GNSS module's static navigation (repeating the last position at low speed) is switched off at every start. Altitude therefore keeps updating in a vertical climb, and the position of a parked tracker can wander by a few metres.

### Request Mode

Enabled via `request mode 1`.

In standby or charging sleep, the radio stays on and listens for a specific 12-byte wakeup packet (6-byte signature + ID1 uint32 + CRC16). On reception, the device wakes, acquires a fix, and transmits its position. Used for on-demand location queries.


---

## Sleep Scheduler

The configured interval is a daily sleep window. When the current UTC time falls inside it, the device skips normal acquisition and transmission and sleeps until the window ends. Outside the sleep window, the device operates normally using `wakeup period` and the `send every` interval.

> **Note:** `wakeup period` keeps its normal role outside the sleep window — the sleep scheduler only decides when the device must remain asleep.

The device RTC has no battery-backed calendar chip — UTC is derived from the GNSS fix timestamp (`hours`/`minutes`/`seconds`/`date`/`month`/`year` from the NMEA GPRMC sentence) each time a fix is acquired. The calendar does not survive deep sleep, so UTC is re-confirmed from GNSS on every wake-up. All sleep-window times are **UTC**, not local time.

Configure via:

```
sleep set <start_HH:MM> <end_HH:MM>
# or disable the scheduler
sleep set off
```

- `<start_HH:MM>` — sleep-window start time, UTC, 24-hour format (e.g. `22:00`)
- `<end_HH:MM>` — sleep-window end time, UTC, 24-hour format (e.g. `07:30`); an earlier end time means the window crosses midnight
- Start and end times must differ; the stored `.sleep_schedule_duration_min` is calculated automatically. A duration of `0` disables the sleep scheduler.
- `sleep set off` disables the sleep scheduler by setting the stored duration to `0`.

Example — configure a daily 22:00–07:30 UTC sleep window (570 minutes):

```
sleep set 22:00 07:30
```

Current settings are shown in `info` as `.sleep_schedule_start_utc` and `.sleep_schedule_end_utc`. The end-time line includes the calculated duration, for example: `.sleep_schedule_end_utc = 07:30 (sleep duration 570 min)`. When the duration is `0`, both times are shown as `--:--` and the scheduler is disabled.

The stored `.sleep_schedule_duration_min` setting remains the calculated duration in minutes.

### Workflow

On every wake-up (power-on by button, USB, or RTC timer) when `.sleep_schedule_duration_min` is non-zero:

1. The device waits for valid GNSS data with a time fix — until UTC is confirmed, transmissions are skipped and wake-up counters are not consumed.
2. If the current time is inside the sleep window, the device skips sending and sleeps until the window ends.
3. If the current time is outside the sleep window, the device acquires a fix, sends according to `send every`, and wakes again according to `wakeup period`.

**Exception — power-on by button:** when the user explicitly powers the device on with the button, one transmission is always performed first, even inside the sleep window or if UTC cannot be confirmed. After that single send, the normal sleep-window rules apply.

Additional behavior:

- Sleep intervals longer than the RTC wake-up timer maximum (65535 s ≈ 18.2 h) are split into chunks — the device briefly wakes, re-confirms time via GNSS, and continues sleeping.
- If GNSS cannot obtain a fix, the sleep window cannot be verified — the device skips transmission and retries on the next `wakeup period`.
- In request mode, the radio wake-up listener is armed outside the sleep window. While UTC is not yet confirmed, the listener stays armed but the device also wakes periodically (every `wakeup period`, or hourly if it is 0) to re-sync time via GNSS and re-evaluate the sleep window.

---

## Internal Wakeup Sources

Configured automatically based on device state and settings:

| Source          | Condition                        |
| --------------- | -------------------------------- |
| Button          | Always enabled                   |
| RTC timer       | Enabled when `wakeup period > 0` |
| USB / 5V detect | Enabled in shutdown states       |
| Radio interrupt | Enabled when `request mode 1`    |

---

## Data Packets

### P2P Formats

All multi-byte integers are little-endian except latitude/longitude, which are packed big-endian.

#### v3 — Short (17 bytes)

Selected when `extended 0` and `p2p encryption 0`.

| Bytes | Field      | Type       | Description                                 |
| ----- | ---------- | ---------- | ------------------------------------------- |
| 0–3   | ID1        | uint32_t   | Primary device ID                           |
| 4–7   | ID2        | uint32_t   | Secondary device ID                         |
| 8     | VBAT / VER | 2 × uint4  | bits[3:0] = VBAT, bits[7:4] = version (= 3) |
| 9–12  | Latitude   | int32_t BE | `round(lat_deg × 1 000 000)`, big-endian    |
| 13–16 | Longitude  | int32_t BE | `round(lon_deg × 1 000 000)`, big-endian    |

VBAT encoding: `voltage_mV = n × 100 + 2700`, range 2700–4200 mV (100 mV steps, 4-bit field).

#### v4 — Extended (20 bytes)

Selected when `extended 1` and `p2p encryption 0`. Extends v3 with two extra fields.

| Bytes | Field    | Type     | Description                     |
| ----- | -------- | -------- | ------------------------------- |
| 0–16  | —        | —        | Same as v3 (version nibble = 4) |
| 17    | Speed    | uint8_t  | Ground speed in m/s             |
| 18–19 | Altitude | int16_t  | Meters above sea level, signed  |

#### v5 — Encrypted (25 bytes)

Selected when `p2p encryption 1`. The 16-byte payload is AES-256 encrypted with the configured P2P key.

Outer frame:

| Bytes | Field     | Type        | Description                                         |
| ----- | --------- | ----------- | --------------------------------------------------- |
| 0–3   | ID1       | uint32_t    | Primary device ID (plaintext)                       |
| 4–7   | ID2       | uint32_t    | Secondary device ID (plaintext)                     |
| 8     | RSV / VER | 2 × uint4   | bits[3:0] = reserved (0), bits[7:4] = version (= 5) |
| 9–24  | Payload   | uint8_t[16] | AES-256 encrypted block (see below)                 |

Encrypted payload (16-byte block, layout before encryption):

| Bytes | Field      | Type       | Description                                           |
| ----- | ---------- | ---------- | ----------------------------------------------------- |
| 0     | VBAT / RSV | 2 × uint4  | bits[3:0] = VBAT (same encoding as v3), bits[7:4] = 0 |
| 1–4   | Latitude   | int32_t BE | `round(lat_deg × 1 000 000)`, big-endian              |
| 5–8   | Longitude  | int32_t BE | `round(lon_deg × 1 000 000)`, big-endian              |
| 9     | Speed      | uint8_t    | Ground speed in m/s                                   |
| 10–11 | Altitude   | int16_t    | Meters above sea level, signed                        |
| 12–14 | Reserved   | uint8_t[3] | Padding, set to 0                                     |
| 15    | Integrity  | uint8_t    | Byte sum of bytes 0–14 (truncated to 8 bits)          |

### LoRaWAN Format

Cayenne LPP encoding:
- Channel 1: GPS (latitude, longitude, altitude)
- Channel 2: Analog input (battery voltage in V)

### Meshtastic Format

Standard Meshtastic over-the-air packets, broadcast to all nodes (`to = 0xFFFFFFFF`):

- **Radio:** the preset's bandwidth, spreading factor and coding rate (LongFast: 250 kHz, SF11, 4/5), 16-symbol preamble, sync word `0x2B`, CRC on, TX power from `set tx`. The frequency is not derived from the channel name: set it with `set mesh-freq` to the frequency the Meshtastic nodes use (EU_868 LongFast: `869525000`, US LongFast: `906875000`).
- **Header (16 bytes, little-endian):** destination, sender node number, packet ID (random), flags (hop limit = hop start = `set mesh-hops`), channel hash, next hop (0), relay node (last byte of the sender).
- **Payload:** a `Data` protobuf, AES-CTR encrypted with the channel key (nonce = packet ID as uint64 + sender node number, 32-bit big-endian block counter).
  - `POSITION_APP`: latitude, longitude, altitude, ground speed, full precision, and the fix time when the RTC is synced.
  - `NODEINFO_APP`: user ID `!<node number>`, long name `Loko <last 4 hex digits>`, short name `<last 4 hex digits>`, hardware model `PRIVATE_HW`, role `TRACKER`. Sent with the first position after the battery is connected, then about every 3 hours (the time is kept in RTC backup registers).
- **Node number:** derived from the MCU unique ID, shown as `.meshtastic_node_id` in `info`.
- **Rate limit:** at most one position every 30 s, so online tracking does not flood the mesh. Positions without valid coordinates are not sent.

The channel hash is the XOR of the channel name and key bytes, so the channel name, key and preset must match the receiving node exactly. The default (`LongFast` + key `01`) is the public Meshtastic channel: anyone with a Meshtastic node can read those positions.

### Wakeup Request Packet (Request Mode)

12-byte packet: `[6-byte signature "WAKEUP"][ID1 uint32_t LE][CRC16-CCITT]`

| Bytes | Field     | Type       | Description                |
| ----- | --------- | ---------- | -------------------------- |
| 0–5   | Signature | uint8_t[6] | ASCII `WAKEUP`             |
| 6–9   | ID1       | uint32_t   | Target device primary ID   |
| 10–11 | CRC       | uint16_t   | CRC16-CCITT over bytes 0–9 |

---

## LoRa Physical Layer (P2P)

| Parameter        | Value                                 |
| ---------------- | ------------------------------------- |
| Bandwidth        | 125 kHz                               |
| Spreading Factor | SF7–SF12 (configurable, default SF10) |
| Coding Rate      | 4/5                                   |
| Preamble         | 15 symbols                            |
| CRC              | Enabled                               |
| Payload          | Variable length                       |
| TX timeout       | 7 s                                   |

---

## RF Test Firmware (lab build)

`loko_rftest_app` is a separate firmware for RF test labs, built from `configs/loko_rftest_app.conf` (`CONFIG_FEATURE_RF_TEST`). It reports its version with an `.RF.test` suffix (e.g. `Loko v2.1.13.RF.test`) and the release step names it `release/public/loko_v<version>.RF.test.hex`. It runs on the standard Loko Air board and is flashed like the normal app (UART bootloader at `0x08008000`, e.g. with the web config tool's custom file option). Never ship it to customers.

On boot it prints a banner and waits for commands on the USB serial port (**115200 baud, 8N1**, lines ending in CR or LF):

- no tracking, no GNSS (kept powered off), no sleep;
- the radio is idle until an `rf` command starts a transmission; `rf stop` returns it to idle (radio asleep, no RF output);
- the LED is on while transmitting;
- settings live in RAM and are back to the defaults after a reset; change them while idle (send `rf stop` first).

| Command | Description | Default |
| --- | --- | --- |
| `rf freq <MHz or Hz>` | Frequency, e.g. `rf freq 868.1` or `rf freq 869525000`, 150–960 MHz, 1 Hz resolution | 868 MHz |
| `rf power <dBm>` | TX power, -9..22 dBm (low-power PA up to 15 dBm, high-power PA above) | 14 dBm |
| `rf sf <5-12>` | LoRa spreading factor | 12 |
| `rf bw <kHz>` | LoRa bandwidth: 125, 250 or 500 | 125 |
| `rf cr <5-8>` | LoRa coding rate 4/5..4/8 | 5 (4/5) |
| `rf preamble <symbols>` | Preamble length, 6..65535 | 15 |
| `rf length <bytes>` | Payload length, 1..255 | 25 |
| `rf interval <ms>` | Packet start to packet start; `0` = back to back | 1000 |
| `rf tx [count]` | Send LoRa packets (CRC on, explicit header); without a count until `rf stop` | — |
| `rf cont` | Continuous LoRa-modulated transmission (infinite preamble) until `rf stop` | — |
| `rf cw` | Unmodulated carrier at the frequency and power until `rf stop` | — |
| `rf stop` | Stop any transmission, radio idle | — |
| `rf status` | Settings, mode, time on air of one packet, packets sent/failed | — |

Answers are `OK`, `ERR Wrong argument` (out of range), or `ERR Transmitting, send rf stop first`. Each payload starts with a 4-byte big-endian packet counter, followed by the bytes `4, 5, 6, ...`. If an interval is shorter than the packet's time on air (`rf status`), packets go out back to back.

Examples:

```
rf freq 868.1
rf power 14
rf cw                          # carrier for power / frequency error
rf stop
rf sf 12
rf bw 125
rf cont                        # continuous modulation for occupied bandwidth
rf stop
rf length 25
rf interval 1000
rf tx                          # one packet per second until stopped (duty cycle tests)
rf stop
```

## Battery Management

| Threshold         | Voltage | Effect                                              |
| ----------------- | ------- | --------------------------------------------------- |
| GNSS disable      | 3400 mV | GNSS powered off mid-session                        |
| Critical power-on | 3100 mV | Enters tickle charge mode, normal operation blocked |

Battery voltage is sampled every 10 seconds during active operation and reported in each transmitted packet.

---

## GNSS Trace Storage

Historical GPS records are stored in internal flash for offline retrieval.

**Record fields:** latitude, longitude, altitude, speed, HDOP, UTC timestamp, CRC

**CLI:** `gtrace print` / `gtrace erase` / `gtrace every <n>`

---

## Button Behavior

| Action      | Result                                                                                          |
| ----------- | ----------------------------------------------------------------------------------------------- |
| Hold 3 s    | Switches the device on (LED solid; on battery, 3 blinks follow) or off (LED blinks fast)        |
| Short press | Nothing                                                                                         |

Releases shorter than 100 ms during a hold (contact bounce, a short slip) are ignored.

---

## Debug Output

When `debug 1` is active, the device prints every second:
- USB / 5V status, battery voltage (mV)
- GNSS fix status, coordinates, altitude, speed
- DOP values (HDOP, VDOP, PDOP)
- UART RX error counters

---

## Application Flow

```mermaid
flowchart TB
    powerOn(["Device on or wake"])
    detect["Detect wake reason"]
    wakeSource{"Wake source?"}
    button["Handle button wake"]
    radio["Validate radio wake packet"]
    init["Initialize application"]
    utcReady{"UTC confirmed?"}
    sync["Acquire GNSS time"]
    sleepActive{"Inside sleep window?"}
    sleep["Sleep until window ends"]
    acquire["Acquire GNSS fix"]
    transmit["Send data if due"]
    lowPower["Prepare low-power shutdown"]
    usbConnected{"USB connected?"}
    usbService["USB charging mode"]
    cli["Process CLI input"]
    wakeSources["Configure button, timer, and radio wake sources"]
    off(["Standby or shutdown"])

    powerOn --> detect --> wakeSource
    wakeSource -->|"Button"| button --> init
    wakeSource -->|"USB (user power off)"| lowPower
    wakeSource -->|"USB (user power on) or timer"| init
    wakeSource -->|"Radio"| radio
    radio -->|"Valid packet"| init
    radio -->|"Invalid packet"| lowPower
    init --> utcReady
    utcReady -->|"No"| sync --> sleepActive
    utcReady -->|"Yes"| sleepActive
    sleepActive -->|"Yes"| sleep --> lowPower
    sleepActive -->|"No"| acquire --> transmit --> lowPower
    lowPower --> usbConnected
    usbConnected -->|"Yes"| usbService --> cli --> usbConnected
    usbConnected -->|"No"| wakeSources --> off
    off -.->|"Wake"| powerOn
```
