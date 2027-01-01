Loko Air uses an STM32WLE5 microcontroller with a built-in LoRa radio. Its firmware is written in C, version 2.2.6.

Files:
  source/           source code, see source/README.md for all commands and packet formats
  loko_v2.2.6.hex   ready to flash to a Loko Air V2

Flash the ready file with the Loko Configuration Tool (in Chrome or Edge):
  1. Open https://www.nolilab.com/loko-config-tool/ and go to "Firmware Update".
  2. Plug the tracker in with a USB cable and click "Connect".
  3. Choose "Custom .bin", select loko_v2.2.6.hex and click "Flash Firmware".

The tool also offers this same file as "Experimental (v2.2.6)", because its
On-Demand mode is new: the tracker sleeps until Loko Ground calls it, then it
sends its position. This needs Loko Ground firmware 1.9.0.

Build it yourself (needs the Arm GNU Toolchain, CMake, Ninja and Python 3 with kconfiglib):
  cd source
  cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/gcc_tools.cmake -DTOOLCHAIN_PREFIX=PATH_TO_TOOLCHAIN -S . -B build -G Ninja
  cmake --build build --target loko_app

PATH_TO_TOOLCHAIN is the folder that contains bin/arm-none-eabi-gcc.
The result is build/out/loko_app.hex. It reports version 0.0.0, because the
build reads the version from git tags, which are not part of this copy.
