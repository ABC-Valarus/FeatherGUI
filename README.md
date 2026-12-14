# FeatherGUI

**Give it a pixel. Get a user interface.**

[![Build and test](https://github.com/ABC-Valarus/FeatherGUI/actions/workflows/build.yml/badge.svg)](https://github.com/ABC-Valarus/FeatherGUI/actions/workflows/build.yml)
[![License: 0BSD](https://img.shields.io/badge/license-0BSD-17569e)](LICENSE)
[![Support FeatherGUI](https://img.shields.io/badge/Ko--fi-Support_FeatherGUI-ff5e5b)](https://ko-fi.com/gameeditor2)

FeatherGUI is a tiny retained-mode GUI for C99. Build your controls once, feed
them input, then draw only what changed. **`putpixel` is the minimum, not the
only way to draw.** Give FeatherGUI your fast line, rectangle fill or background
erase functions and it uses them directly. Leave any out and it builds the
missing operations from what you supply.

No heap, GPU, OS, floating point, font files or full-screen buffer required.

[**Download the Widget Factory**](https://github.com/ABC-Valarus/FeatherGUI/releases/latest) ·
[Embed it](docs/embedding.md) · [Build from source](docs/build.md) ·
[Support development](https://ko-fi.com/gameeditor2)

![FeatherGUI Widget Factory: waveform, playback controls, preset editor and channel mixer](docs/widget-factory.png)

### Make every pixel count

- **Clear a 320 × 240 region:** 76,800 pixel calls, 240 horizontal lines, or **one** native fill or erase. The same code works on a write-only LCD and a GPU-backed surface.
- **Full Widget Factory redraw:** 392,031 drawing calls with pixels alone, 20,428 with lines, or **19,037 with fills**. [Run the benchmark](docs/build.md#drawing-benchmark) on your hardware.
- **At rest: zero pixel writes.** There is no background redraw loop in the library.
- **Move a progress bar from 0% to 1%: ten pixels.** That is the measured write count for the 102 × 12 bar in [the redraw test](tests/core.c). The same test moves a slider one pixel and checks that only a 13 × 20 strip is dirty.
- **Know the cost up front.** On 64-bit Windows and Linux, a control takes 32 bytes. A canvas with eight dirty rectangles takes 152 bytes. You provide the storage.
- **Keep your own loop.** Feed it touches, a mouse, a keyboard, a controller or a few physical buttons. Tab and directional focus scroll the next control into view.
- **Update an image by the column.** The demo's waveform is just a packed RGBA image. A moving playhead changes only the columns it crosses.

### Use the fastest operations your display has

```c
/* Only putpixel is required for drawing. */
fg_init(&gui, widgets, FG_COUNT(widgets), 320, 240, putpixel, display);

/* Optional: install a fast rectangle fill once after initialization. */
gui.fill = fill_rect;

/* After input, render with optional line and erase callbacks. */
fg_render_ex(&gui, draw_line, erase_rect);
```

Use plain `fg_render(&gui)` for pixels alone or pixels plus fill. All drawings
are clipped before reaching the driver. [Callback signatures, fallbacks and
an example for setpen/moveto/lineto backends](docs/embedding.md#drawing-accelerators).

### How small can you go?

**Smallest compile-checked target: an 8-bit ATmega328P, 16 MHz, 2 KiB RAM,
32 KiB flash** — the [Arduino Uno R3](https://store.arduino.cc/products/arduino-uno-rev3) hardware budget.
The [framebuffer-free example](tests/avr.c) links all 15 widget types using
**27,220 bytes of flash and 646 bytes of static RAM** with AVR GCC 7.3.0.
That includes a 16-slot array, sample data and stub input/output. Leave room
for your stack, display driver, application and bootloader.

That's a useful starting budget, not a universal minimum clock speed.
A 128 × 64 display with a fast bus and a slow serial panel are different jobs.
The core has no clock requirement. It needs a C99 compiler, 8/16/32-bit
integer types and a way to plot pixels. The desktop demo has its own buffers
and is not the microcontroller example.

**Arduino status:** I couldn't test it on my Arduino because I don't know
where my LCD touchscreen is. The figures are from the linker, not a hardware test.

### One Widget Factory, five platforms

Pick a preset, edit its name, drag a mixer slider and press Play. The
preview animates a waveform, level meter and spinner; it doesn't play audio.
Apply saves edits in memory. Revert and Reset let you experiment freely.

| Target | Presentation and input | Try it |
| --- | --- | --- |
| Windows | [Win32 and GDI](backends/win32.c), mouse, wheel and keyboard | Run `bin/widget_factory.exe` |
| Linux | [X11](backends/x11.c) or XWayland, mouse, wheel and keyboard | Run `./bin/widget_factory` |
| macOS | [AppKit](backends/macos.m), mouse, trackpad and keyboard | Run `./bin/widget_factory` or build locally |
| PSP | [Native display pages and gamepad](psp/main.c) | Copy the PSP folder to a homebrew memory stick, or open EBOOT.PBP in PPSSPP |
| Android | [Touch, keyboard and native bitmap drawing](android/) | Install the demo APK. Try landscape. |

![PSP layout rendered by the pad test with the last mixer slider focused](docs/psp.png)

On PSP, **L/R** cycles focus, the D-pad adjusts values and **Cross** activates.
**Select** selects all text. Hold **Circle** to erase words.
[All controls and platform setup](docs/build.md) · [Android emulator screenshot](docs/android.png)

### Fifteen controls, three C files

Labels and named icons can be clickable. Add buttons, toggles, checkboxes,
sliders, progress bars, spinners, single-line entries, multi-line text boxes,
lists, scroll views, RGBA images, separators and frames around groups of controls.
Use row packing or place everything yourself.

```c
#include "feathergui.h"

static FGCanvas gui;
static FGControl widgets[2];
static FGControl* level;

/* Your display driver implements this. */
void putpixel (void* display, int x, int y, FGColor color);

void open_panel (void* display)
{
    fg_init(&gui, widgets, FG_COUNT(widgets), 128, 64, putpixel, display);
    fg_add(&gui, FG_LABEL, "Volume", fg_rect(4, 4, 0, 0));
    level = fg_add(&gui, FG_SLIDER, 0, fg_rect(4, 26, 120, 20));
    fg_set(&gui, level, 35);
    fg_render(&gui);
}

void touch (FGPointer event, int x, int y)
{
    fg_pointer(&gui, event, x, y);
    fg_render(&gui);
}
```

Compile `src/core.c`, `src/input.c` and `src/draw.c` with `-Iinclude`.
Keep the private headers alongside them. Or use CMake 3.21+:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

The core uses printable ASCII, explicit line breaks, one level of scrolling
and at most 255 controls per canvas. For fonts, selection, partial transfers
and the host contract, see [Embedding FeatherGUI](docs/embedding.md).

### License, fonts and support

**[Zero-Clause BSD](LICENSE)** for FeatherGUI, including its original bitmap
alphabet, icons, backends and demos. Commercial use is welcome. Credit is
appreciated, never required.

**GCIFont is separate, proprietary and optional.** No GCIFont code, font data
or tools are bundled in these builds. For the standalone OTB font renderer,
the GCIFont TrueType (TTF) generator, or a compatible static archive,
email [abcvalarus@gmail.com](mailto:abcvalarus@gmail.com?subject=GCIFont).

If FeatherGUI saves you a weekend, [buy me a coffee on Ko-fi](https://ko-fi.com/gameeditor2).
Bug reports with a tiny reproduction and your target hardware are just as welcome.
