#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."
export PSPDEV="${PSPDEV:-$HOME/pspdev}"
export PATH="$PSPDEV/bin:$PATH"

psp-cmake -S psp -B .cache/psp -DCMAKE_BUILD_TYPE=Release
cmake --build .cache/psp --parallel 4
psp-size .cache/psp/FeatherGUI
install -Dm644 .cache/psp/EBOOT.PBP dist/PSP/GAME/FeatherGUI/EBOOT.PBP
