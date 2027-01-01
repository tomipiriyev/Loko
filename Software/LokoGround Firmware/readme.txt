
Loko ground unit use ESP32 module ,  its firmware written on micropython .  

first need to upload micropython package to ESP32 module by using Thonny IDE and the easily upload firmware and run 

Files:
  main_1.1.py              MicroPython firmware (described above)
  esp-idf/                 newer firmware written in C (ESP-IDF), version 1.9.0, see esp-idf/README.md
  loko_ground_v1.9.0.bin   the C firmware ready to flash to the ESP32 at address 0x0

Flash the ready file (hold IO0 and tap EN to enter download mode):
  esptool.py --chip esp32 -p PORT write_flash 0x0 loko_ground_v1.9.0.bin

This resets the settings. Set the frequency and spreading factor again on the
serial console (115200 baud), the same as on the tracker, then restart:
  set gfreq 868000000
  set gsf 12
  exit
