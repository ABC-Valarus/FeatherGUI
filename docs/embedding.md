# Embedding FeatherGUI

A single canvas owns its input, focus and damage state. The application owns the
memory and decides when to draw. No initialization outside your own setup is needed.

```c
#include "feathergui.h"

/* The application supplies this one drawing primitive. */
void display_pixel (void* context, int x, int y, FGColor argb);

/* No frame buffer or event loop is required by the library. */
static FGCanvas gui;
static FGControl controls[3];
static FGControl* button;
static FGControl* bar;

void screen_init (void* display)
{
    /* Pack each new control on the current row, wrapping as necessary. */
    fg_init(&gui, controls, FG_COUNT(controls), 128, 64, display_pixel, display);
    fg_pack(&gui, 0, 2, 2, 124, 3);
    button = fg_add(&gui, FG_BUTTON, "Step", FG_AUTO);
    fg_add(&gui, FG_CHECK, "Run", FG_AUTO);
    bar = fg_add(&gui, FG_PROGRESS, 0, FG_PACK(124, 10));
    fg_render(&gui);
}

void screen_key (FGKey key)
{
    /* The input source can be a keypad, keyboard or gamepad. */
    if(fg_key(&gui, key) == button)
        fg_set(&gui, bar, (bar->value + 10) % 110);

    /* With no pending changes this returns immediately. */
    fg_render(&gui);
}
```

- **Ownership:** Keep the canvas, control array, row pointers, captions,
  editable buffers and image data alive. Each constructor returns a stable
  pointer or null if construction fails. Use controls from the same canvas. Initialize once per layout.

- **Placement:** `fg_rect(x, y, width, height)` gives a fixed position.
  Use zero dimensions for defaults, `FG_AUTO` for packed defaults,
  or `FG_PACK(width, height)` for a packed size. A frame computes a
  border around a group of siblings once; it is not their parent. Allow
  8 pixels on the sides and bottom and 21 above a titled frame.
- **Scrolling:** Create a root `FG_SCROLL` then call `fg_pack` with
  that control. Coordinates are relative to its inner content. Reserve
  7 pixels for the vertical thumb if content overflows. Return to the root
  with a null parent. `fg_scroll` sets clamped horizontal and vertical
  pixel offsets. Focus reveals scrolled-out children. No nested viewports.
- **Focus:** For a high-contrast two-pixel outline set
  `gui.focusRing = 0xFFFFB01CUL;` after initialization. The outer line uses
  `gui.ink`. The indicator stays inside the control; allow two pixels of
  padding for tight captions. Zero keeps the default compact focus style.
- **Text:** Printable ASCII, explicit newline breaks, no automatic wrapping.
  Editors use mutable, terminated buffers of 1–1024 bytes including the
  terminator. `fg_caption` copies into editors, but borrows ordinary
  captions. It does not change allocated bounds. Use separate old and new
  strings for minimal repaint. Set a label's `clickable` flag or its
  `data.label.foreground` and `data.label.background` colors before painting.
  Zero colors select the default ink and transparent background.
- **Controls:** Use `fg_set` for slider, progress, selection, checkbox,
  toggle, icon and spinner changes. Set a slider or progress `limit` to
  1–32767 before calling the setter; default 100. Lists are zero-based.
  Step a spinner through phases 0–7 from the host only when busy.
  `fg_icon` takes one of 15 named glyphs, such as `FG_ICON_PLAY`.
- **Input:** Forward `FG_PRESS`, `FG_MOVE`, `FG_RELEASE` or `FG_CANCEL`
  through `fg_pointer`. Keep forwarding captured drags outside the
  display. Use `fg_wheel` for signed row steps, `fg_key` for
  commands and `fg_char` for printable input. Send a space or newline
  once, not as both a key and a character. A returned pointer identifies
  the activated or edited control. Use `fg_navigate` for explicit
  spatial navigation: one bounded integer scan, no distance table.
- **Pixels:** Output colors are opaque `0xAARRGGBB`. Optional `fill` takes
  already clipped pixel counts. Pixbuf inputs are tightly packed, top-down
  R,G,B,A bytes with straight alpha. Zero alpha skips drawing. Supply
  `readpixel` for translucent images over arbitrary layers; without it,
  partial alpha blends against the canvas background.
- **Redraw:** Batch events before `fg_render`. Read `dirty[0..pending)`
  before rendering if the display needs explicit transfers. The return
  value is the number of rectangles drawn. An unchanged frame writes no
  pixels. Call `fg_refresh` after external appearance or image changes,
  or `fg_damage` for a particular canvas rectangle. Callbacks must not
  mutate the canvas while it is painting.

## Drawing accelerators

**Only `putpixel` is required.** Install a rectangle fill after `fg_init`
if your driver has one. This alone accelerates the normal `fg_render` path,
including background clears. For dedicated line and erase hardware,
use `fg_render_ex` **instead of** `fg_render` for that frame:

```c
void putpixel (void* data, int x, int y, FGColor color);
void fill_rect (void* data, int x, int y, int width, int height, FGColor color);
void draw_line (void* data, int x0, int y0, int x1, int y1, FGColor color);
void erase_rect (void* data, int x, int y, int width, int height, FGColor background);

/* Once during initialization, before creating your widgets. */
fg_init(&gui, controls, FG_COUNT(controls), 320, 240, putpixel, display);
gui.fill = fill_rect;

/* After an input or state change. Either optional argument can be null. */
unsigned count = fg_render_ex(&gui, draw_line, erase_rect);
```

All callbacks receive the same user data and opaque `0xAARRGGBB` colors.
Coordinates are already clipped to the dirty area and any enclosing viewport.
The callbacks run in paint order. They must not change GUI state. If your
device queues writes, keep their order and make them visible to any
`readpixel` operation before blending. Flush the device after the batch,
not per pixel. No callbacks run when nothing changed.

| What the renderer needs | First choice | Fallback |
| --- | --- | --- |
| Restore a dirty canvas region | `erase_rect` | Normal solid-area rules below |
| A solid rectangle wider and taller than one pixel | `gui.fill` | Lines along the longer axis, then individual pixels |
| Horizontal or vertical stroke, including adjacent glyph or icon pixels | `draw_line` | One thin fill, then individual pixels |
| An isolated pixel or a sampled image pixel | `putpixel` | Required |

Erase takes a rectangle, **not an instruction to clear the whole screen**.
It is skipped when an opaque control already covers the dirty area. If your
hardware can only clear the entire display, use that command only for a
full-canvas erase and fill smaller regions normally, or pass `NULL` for erase.
The width and height in a fill or erase are positive pixel counts.

Lines are one pixel thick, axis-aligned and run left to right or top to bottom,
**including both endpoints**. For a pen-based driver the adapter can be as
small as this (assuming zero means opaque and the driver includes the endpoint):

```c
static void draw_line (void* device, int x0, int y0, int x1, int y1, FGColor color)
{
    /* Select the same opaque color that putpixel and fill would use. */
    setpen(device, (color >> 16) & 255, (color >> 8) & 255, color & 255, 0, 1);
    moveto(device, x0, y0);
    lineto(device, x1, y1);
}
```

If the native line omits the endpoint, pass `x1 + 1` for a horizontal
line **or** `y1 + 1` for a vertical one. Cache the pen in the driver if
selecting it is expensive. Stateless backends can issue a single command
using the endpoints and color without ever maintaining a pen.

The line and erase callbacks are not stored. `fg_render(&gui)` is shorthand
for `fg_render_ex(&gui, NULL, NULL)`. Both return the number of consumed
regions. The canvas, widget and v1.0 binary layouts are unchanged.

## Text selection API

Entry and textbox offsets are zero-based ASCII byte offsets. The end
offset is excluded. A newline occupies one byte. Selection does not steal
focus. Both ends are clamped to the buffer's current length.

```c
/* Select bytes 2, 3 and 4, leaving the movable caret at byte 5. */
fg_select(&gui, field, 2, 5);

/* Either direction returns the same ordered bounds and byte count. */
unsigned first, last;
unsigned count = fg_selection(field, &first, &last);

/* The selected bytes start at field->data.edit.text + first.
 * The host may copy exactly count bytes; there is no extra terminator. */
fg_clear_selection(&gui, field);
```

Reverse the two arguments for a backward selection. Equal offsets place the
caret. `fg_select_all` selects the complete buffer. Use
`fg_extend(&gui, FG_RIGHT)` to move the focused field's caret while
keeping the other endpoint fixed. For custom pointing devices,
`fg_index_at(&gui, field, x, y)` converts canvas coordinates to the
nearest insertion offset, accounting for scrolling and glyph advances.
Pass the original press offset and the latest offset to `fg_select`.
The standard pointer handler already does this for dragging.

Typing replaces the selected range. Backspace and Delete remove it.
Clearing a selection keeps the caret in place. The fixed endpoint reuses
the editor's otherwise unused `value` slot; widget size is unchanged.

## Library and backend choices

- **Just the widgets:** Compile `src/core.c`, `src/input.c` and `src/draw.c` as C99
  with `include/` on the include path. Keep `private.h` and `bitmaps.h` beside
  the sources. The public header works with C++ callers. Use one thread per
  canvas or synchronize access in the host.
- **CMake:** `add_subdirectory(FeatherGUI)`, then
  `target_link_libraries(my_app PRIVATE feathergui)`. The factory and tests
  default to off as a subproject. For a Windows DLL build use the
  `feathergui_shared` target. When linking manually, compile clients with
  `FG_USE_DLL` and link the import archive.
- **Ready-made window:** Compile `backends/host.c` and the platform file,
  keep `backends/` on the include path, and implement `fg_application()`
  instead of compiling `examples/widget_factory.c`. Return a persistent
  `FGHost` initialized with `fg_host_init`. Give it width × height opaque
  32-bit pixels, a title, an optional action callback and an optional tick
  callback. Set `interval` to the number of milliseconds between ticks,
  or zero for no animation. The desktop hosts are single-window examples.
- **Custom hardware:** Use only the core and provide `putpixel`. For a fast
  bus also provide `fill`. The library never owns your framebuffer.
  For write-only panels, direct pixel output avoids a full-screen allocation.
  If tearing is visible, consider a small transfer buffer in the driver.

## Region transfers

```c
/* The caller presents only the regions that were composed. */
unsigned count = fg_render(&gui);
for(unsigned index = 0; index < count; ++index)
    display_transfer(gui.dirty[index]);
```

The consumed rectangles remain valid until the next mutation. If you have a
front and a back page, update the retired page after the swap as well.
See [the PSP example](../psp/main.c). When an external image changes, pass
the affected **canvas coordinates** to `fg_damage`, not image offsets.
The [waveform code](../examples/factory.h) demonstrates this.

A canvas covers up to 8191 × 8191 pixels and stores 1–255 controls.
Rectangles use signed 16-bit pixel coordinates and exclude right and bottom.
The built-in queue holds eight regions and merges when full. On constrained
targets define `FG_REGIONS=1` for **every** translation unit, including the
library; this trades fewer bytes for potentially larger redraws. Never mix
headers and binaries with different values. On 64-bit builds this reduces the
canvas from 152 to 96 bytes. Captions, editor storage, framebuffer and
application-side data are separate costs.

## Optional font provider

The default alphabet is 95 fixed-size records of 14 bytes (1,330 bytes).
The 15 icons take 330 bytes. Both stay in program memory on AVR.
There is no font loader, font discovery or rasterizer to initialize.

To replace text, supply an archive implementing [the two functions](../include/feathergui_font.h)
and configure with `-DFEATHERGUI_FONT=/absolute/path/to/provider.a`.
For a manual build define `FG_EXTERNAL_FONT` while compiling the core, and
link the provider **after** the static library. The provider returns a
positive advance for printable ASCII and emits horizontal spans through the
supplied callback. The core clips them. Keep ink inside the 18-pixel line
and within two pixels of the advance box. Icons remain built in.

GCIFont is one optional proprietary provider. Contact
[abcvalarus@gmail.com](mailto:abcvalarus@gmail.com?subject=GCIFont) with
your target and toolchain. A separate license applies to that software.
