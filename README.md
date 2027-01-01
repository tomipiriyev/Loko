# Loko

**An ultra-compact, open-source LoRa GPS tracker that works with no cell service, no SIM card and no subscription.**

![Loko GPS tracker](https://user-images.githubusercontent.com/8874891/140436492-892d1346-5575-4794-8390-41822e2444b5.jpg)

Loko is a 14 g GPS tracker that sends its position over LoRa radio straight to a receiver you own. It is built for things that go where phones don't work: dogs, drones, high-altitude balloons, livestock, farm machinery, boats, hikers and valuable equipment.

This repository holds everything needed to build, flash and modify a Loko system: the firmware source for both units, ready-to-flash firmware images, the browser configuration tool, the mobile app source, the PCB design files and the 3D-printable cases.

**Website:** [nolilab.com](https://www.nolilab.com) · **Buy:** [nolilab.com/shop](https://www.nolilab.com/shop/) · **User manual:** [PDF](https://www.nolilab.com/LOKO_User_Manual.pdf) · **Specs:** [nolilab.com/specifications](https://www.nolilab.com/specifications/)

---

## Contents

- [How the system works](#how-the-system-works)
- [Features](#features)
- [Technical specifications](#technical-specifications)
- [Repository layout](#repository-layout)
- [Getting started](#getting-started)
- [Flashing firmware](#flashing-firmware)
- [Building from source](#building-from-source)
- [Guides and documentation](#guides-and-documentation)
- [License](#license)

---

## How the system works

```
  Loko Air (tracker)  ──LoRa radio──▶  Loko Ground (receiver)  ──Bluetooth──▶  Loko app (phone)
        GPS fix                         logs every packet                        live map, offline maps
```

| Part | What it does |
| --- | --- |
| **Loko Air** | The tracker. STM32WLE5 microcontroller with a built-in LoRa radio and a PA1010D GNSS module, rechargeable over USB-C. |
| **Loko Ground** | The receiver. An ESP32 with a LoRa module; it decodes the tracker's packets, stores them and forwards them to your phone over Bluetooth Low Energy. Powered by an 18650 cell (not included). |
| **Loko app** | Free app for iOS and Android that shows your trackers on a map, with offline maps, track history and geofencing. |
| **Loko Configuration Tool** | A web page that configures both units and updates their firmware over USB, from Chrome or Edge. |

Instead of Loko Ground, Loko Air can also send to a **LoRaWAN network** (ChirpStack, The Things Network and others) or to a **Meshtastic mesh**.

---

## Features

### Tracking without a cellular network
- **No SIM, no monthly fee, no cloud account.** Positions go straight from the tracker to your own receiver.
- **Range of 20+ km line of sight** on LoRa P2P.
- **Up to 30 trackers** on one Loko Ground and one map.
- **Private by design:** the app stores tracking history on your phone only.

### Four radio modes on Loko Air
| Mode | Sends to | Notes |
| --- | --- | --- |
| **P2P LoRa** (default) | Your Loko Ground | Compact 17–25 byte packets, optional AES-256 encryption, SF7–SF12. |
| **LoRaWAN** | Any LoRaWAN network server | OTAA join, Cayenne LPP payload (GPS + battery voltage), Class A. Regions AS923, AU915, CN470, CN779, EU433, EU868, IN865, KR920, RU864, US915. |
| **Meshtastic** | Any Meshtastic node | Standard Meshtastic Position and NodeInfo packets; configurable frequency, modem preset, channel name, channel key and hop limit. Shows up as a `TRACKER` node. |
| **On-Demand** (experimental, v2.2.6) | Your Loko Ground | The tracker sleeps with its radio listening and stays silent until Loko Ground calls its ID with the `wakeup` command. It then gets a fix, sends one position and goes back to sleep. Needs Loko Ground firmware 1.9.0. |

Only one mode is active at a time.

### Flexible tracking and power
- **Update interval from 1 second to hours.** Short intervals (≤ 5 s) keep the tracker online for real-time tracking; longer ones put it in deep sleep (about 10 µA) between fixes.
- **Send every N-th wake-up**, so you can log often and transmit less.
- **Daily sleep window** (UTC), for example `22:00`–`07:30`, to save battery when you don't need positions.
- **Battery life from about 2 hours at a 1 s interval up to 12 months at long intervals.** The configuration tool shows an estimate for the interval you pick.
- **Adjustable TX power:** 8 dBm by default, configurable up to 22 dBm.
- **GNSS navigation modes:** Normal, Fitness, Aviation, Balloon and Stationary. Altitude keeps updating in a vertical climb, which suits balloon and drone flights.
- **Battery voltage in every packet**, plus automatic GNSS shutdown and tickle charging when the battery runs low.

### On-board GPS logger
- Loko Air stores a **GNSS trace** in its own flash memory (latitude, longitude, altitude, speed, HDOP, UTC time, battery voltage), so you keep the route even when no receiver was in range.
- Read it out over USB with the configuration tool, see it on a **2D or 3D map**, and **export it as .gpx or .csv**.

### Loko Ground receiver
- Decodes plain and AES-256 encrypted Loko packets and relays the positions of your trackers (those sharing its ID2) to the phone over BLE (Nordic UART Service).
- **Logs every packet** to a circular flash log of about 17,900 entries, downloadable over BLE or the USB serial console.
- Sends `wakeup` calls to trackers in On-Demand mode, from the serial console or from the phone.
- Settings (ID, frequency, spreading factor, encryption key) survive firmware updates.

### Loko app (iOS and Android)
- Live positions of every tracker on a map.
- **Offline maps:** download an area before you go, then track with no internet at all.
- Track history and geofencing alerts.
- Free, no account, no in-app purchases.
- Download: [App Store](https://apps.apple.com/app/loko/id6450703220) · [Google Play](https://play.google.com/store/apps/details?id=com.loko.dev1) · [LineageOS APK](https://github.com/tomipiriyev/nolilab_web/releases/latest/download/loko-app.apk)

### Loko Configuration Tool (in the browser)
- Runs in Chrome or Edge on macOS, Windows and Linux over Web Serial. Nothing to install, nothing uploaded.
- Configures every Loko Air setting: IDs, frequency, spreading factor, TX power, encryption key, wake-up period, send and save intervals, sleep window, GNSS mode, and the P2P, LoRaWAN, Meshtastic and On-Demand modes.
- Configures Loko Ground: ID, frequency and encryption key.
- **Firmware updates for both units**: Loko Air (STM32, over the USB bootloader) and Loko Ground (ESP32, with esptool-js), including custom `.hex`/`.bin` files.
- Reads the GNSS trace, shows it on a map and exports it.
- Serial monitors for both units with log export.
- Hosted at [nolilab.com/loko-config-tool](https://www.nolilab.com/loko-config-tool/), and included in this repo so it also runs offline.

### Open hardware and open firmware
- Schematics, Gerbers, BOM, pick-and-place files and STEP models for both boards.
- 3D-printable cases for both units and a collar mount for Loko Air.
- Full firmware source with a documented command set and packet formats, so you can write your own receiver or integration.

---

## Technical specifications

**Loko Air**

| | |
| --- | --- |
| Microcontroller / radio | STM32WLE5 (Arm Cortex-M4 with Sub-GHz LoRa radio) |
| Frequency | 860–926 MHz (868 MHz in the EU, 915 MHz in the US) |
| Output power | 8 dBm default, configurable up to 22 dBm |
| LoRa range | 20+ km line of sight |
| Protocols | LoRa P2P, LoRaWAN (Class A), Meshtastic |
| Encryption | AES-256 (P2P) |
| GNSS | PA1010D: GPS, GLONASS, Galileo |
| Position accuracy | 3.0 m CEP (2.5 m with SBAS) |
| Time to first fix | 35 s cold, 1 s hot (typical) |
| Max altitude | 18,000 m |
| On-board log | 3,100 GPS points |
| Battery | 200 mAh Li-ion, USB-C charging (about 60 minutes) |
| Battery life | About 2 hours at a 1 s interval, up to 12 months at long intervals |
| Sleep current | < 10 µA |
| Size | 30 × 22 mm |
| Weight | 14 g (0.5 oz) |
| Operating temperature | –10 °C to +60 °C (charging 0–40 °C) |
| Water resistance | Not waterproof; withstands light rain |

**Loko Ground**

| | |
| --- | --- |
| Microcontroller | ESP32 (4 MB flash) |
| Radio | LoRa module, same frequency range as Loko Air |
| Phone link | Bluetooth Low Energy (Nordic UART Service) |
| Packet log | About 17,900 entries in flash |
| Power | 18650 Li-ion cell (not included) |

Full list: [nolilab.com/specifications](https://www.nolilab.com/specifications/)

---

## Repository layout

```
Loko/
├── Software/
│   ├── LokoAir Firmware/      Loko Air firmware (C, STM32WLE5)
│   │   ├── source/            full source, command reference and packet formats (source/README.md)
│   │   └── loko_v2.2.6.hex    ready-to-flash image
│   ├── LokoGround Firmware/   Loko Ground firmware (C, ESP-IDF)
│   │   ├── esp-idf/           full source (esp-idf/README.md)
│   │   └── loko_ground_v1.9.0.bin  ready-to-flash image (address 0x0)
│   ├── LocoConfigApp/         Loko Configuration Tool (HTML/JS, runs offline)
│   └── LokoMobileApp/         Loko app source (.NET MAUI, iOS and Android)
├── Electronics/
│   ├── lokoAir/               schematic, Gerbers, BOM, pick-and-place, STEP
│   └── lokoGround/            schematic, Gerbers, BOM, pick-and-place, STEP
└── 3D CAD/
    ├── Loko Air/              case files and button
    ├── Loko Ground/           case files
    └── Loko_Air2_collar_*     collar mount (STEP + STL)
```

---

## Getting started

1. **Charge** Loko Air over USB-C and put an 18650 cell in Loko Ground.
2. **Match the settings.** Both units must use the same frequency, spreading factor and encryption key. Open the [Loko Configuration Tool](https://www.nolilab.com/loko-config-tool/) in Chrome or Edge, connect each unit with a USB-C data cable and check the values.
3. **Switch Loko Air on** by holding its button for 3 seconds (hold 3 seconds again to switch it off).
4. **Install the Loko app**, switch on Loko Ground and connect to it over Bluetooth.
5. Take the tracker outside with a clear view of the sky for its first GPS fix.

The [user manual](https://www.nolilab.com/LOKO_User_Manual.pdf) covers each step, the LED signals and troubleshooting.

---

## Flashing firmware

**The easy way:** open the [Loko Configuration Tool](https://www.nolilab.com/loko-config-tool/), go to **Firmware Update**, connect the unit and pick the latest version, or choose **Custom** and select a file from this repo.

**Loko Air by hand:** the application image goes to `0x08008000` through the Loko UART bootloader (the tool does this for you). Use `loko_v2.2.6.hex` from `Software/LokoAir Firmware/`.

**Loko Ground by hand** (hold IO0 and tap EN to enter download mode):

```bash
esptool.py --chip esp32 -p PORT write_flash 0x0 loko_ground_v1.9.0.bin
```

Flashing Loko Ground this way resets its settings. Set the frequency and spreading factor again on the serial console (115200 baud), for example `set gfreq 868000000`, `set gsf 12`, then `exit`.

---

## Building from source

**Loko Air** needs the Arm GNU Toolchain, CMake, Ninja and Python 3 with `kconfiglib`:

```bash
cd "Software/LokoAir Firmware/source"
cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/gcc_tools.cmake \
      -DTOOLCHAIN_PREFIX=PATH_TO_TOOLCHAIN -S . -B build -G Ninja
cmake --build build --target loko_app
```

The result is `build/out/loko_app.hex`. See [`source/README.md`](Software/LokoAir%20Firmware/source/README.md) for every serial command, the P2P, LoRaWAN and Meshtastic packet formats and the wake-up packet.

**Loko Ground** needs ESP-IDF v5.2 or newer and an ESP32 with 4 MB flash:

```bash
cd "Software/LokoGround Firmware/esp-idf"
idf.py set-target esp32
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

**Configuration tool:** serve the folder and open it in Chrome or Edge:

```bash
cd Software/LocoConfigApp
python3 -m http.server 8000
```

**Mobile app:** unzip `Software/LokoMobileApp/Loko MAUI App.zip` and open `loko.sln` (.NET 8 MAUI). Add your own Google Maps API key and signing settings as described in its README.

---

## Guides and documentation

| Topic | Link |
| --- | --- |
| User manual (PDF) | [nolilab.com/LOKO_User_Manual.pdf](https://www.nolilab.com/LOKO_User_Manual.pdf) |
| Setup guides | [nolilab.com/setup-guides](https://www.nolilab.com/setup-guides/) |
| Configuration tool | [nolilab.com/loko-config-tool](https://www.nolilab.com/loko-config-tool/) |
| LoRaWAN with ChirpStack | [nolilab.com/lorawan-chirpstack](https://www.nolilab.com/lorawan-chirpstack/) |
| Meshtastic mode | [nolilab.com/meshtastic](https://www.nolilab.com/meshtastic/) |
| On-Demand mode | [nolilab.com/on-demand-mode](https://www.nolilab.com/on-demand-mode/) |
| Battery life | [nolilab.com/battery-life](https://www.nolilab.com/battery-life/) |
| Apps and software | [nolilab.com/software](https://www.nolilab.com/software/) |
| Firmware commands and packet formats | [Software/LokoAir Firmware/source/README.md](Software/LokoAir%20Firmware/source/README.md) |

Found a bug or have an idea? Open an [issue](https://github.com/tomipiriyev/Loko/issues). Contributions are welcome.

---

## License

[MIT](LICENSE) © 2021 tomipiriyev. Loko is made by [Nolilab](https://www.nolilab.com).
