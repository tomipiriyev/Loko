# Loko Configuration Tool

Browser-based configuration and firmware tool for Loko Air and Loko Ground.
It talks to the devices over USB with the Web Serial API, so it needs a
Chromium browser (Chrome, Edge). Nothing is installed and nothing is uploaded.

Hosted version: https://www.nolilab.com/loko-config-tool/

This folder is a self-contained copy of that page: the libraries and the
firmware images it flashes are included, so it also runs offline.

## Run it locally

Web Serial and module scripts need the page to be served over http(s), so
start a small web server in this folder and open it in Chrome or Edge:

```bash
python3 -m http.server 8000
```

Then open http://localhost:8000/

## Contents

| Path | What it is |
| --- | --- |
| `index.html`, `app.js`, `styles.css` | The tool |
| `vendor/serial.js` | Web Serial wrapper used by the Loko Air (STM32) updater |
| `vendor/esptool-bundle.js` | esptool-js, used by the Loko Ground (ESP32) updater |
| `vendor/leaflet-*`, `vendor/maplibre-gl-*` | Map libraries for the GNSS trace view |
| `firmware/loko_v2.2.1.hex` | Loko Air firmware v2.2.1 (current release) |
| `firmware/loko_v2.2.6-experimental.hex` | Loko Air firmware v2.2.6, experimental (On-Demand mode) |
| `firmware/loko_ground_merged.bin` | Loko Ground firmware v1.9.1 (merged ESP32 image) |

Map tiles are loaded from OpenStreetMap, OpenTopoMap and Mapterhorn, so the
map view needs an internet connection.
