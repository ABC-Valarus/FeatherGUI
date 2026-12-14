#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."
mkdir -p build
avr-gcc -mmcu=atmega328p -std=gnu11 -Os -Wall -Wextra -Werror -flto -mcall-prologues \
    -ffunction-sections -fdata-sections -Wl,--gc-sections,--relax -Iinclude \
    src/core.c src/input.c src/draw.c tests/avr.c -o build/uno.elf
avr-size build/uno.elf | awk 'NR == 2 {
    printf "Flash: %d bytes; static RAM: %d bytes\n", $1 + $2, $2 + $3
    measured = 1
}
END { if(!measured) exit 1 }'
