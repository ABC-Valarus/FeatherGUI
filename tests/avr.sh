#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."
mkdir -p build
avr-gcc -mmcu=atmega328p -std=gnu11 -Os -Wall -Wextra -Werror -flto -mcall-prologues \
    -ffunction-sections -fdata-sections -Wl,--gc-sections,--relax -Iinclude \
    src/core.c src/input.c src/draw.c tests/avr.c -o build/uno.elf
avr-size -C --mcu=atmega328p build/uno.elf
