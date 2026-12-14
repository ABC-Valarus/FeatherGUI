#ifndef FEATHERGUI_PRIVATE_H
#define FEATHERGUI_PRIVATE_H

#include "feathergui.h"
#include <stddef.h>
#include <string.h>

/* Keep intermediate coordinates safe even on machines with 16-bit int. */
#define GUI_EXTENT 8191
#define GUI_GRIP 12
#define GUI_BAR 7
#define GUI_PAPER 0xFFFFFFFFUL
#define GUI_EDGE 0xFF9BA7B6UL
#define GUI_FACE 0xFFE9EDF2UL
#define GUI_PALE 0xFFE2F0FFUL
#define GUI_MUTED 0xFF617085UL

static inline int gui_min (int first, int second)
{
    return first < second ? first : second;
}

static inline int gui_max (int first, int second)
{
    return first > second ? first : second;
}

static inline int gui_clamp (int value, int upper)
{
    return gui_max(0, gui_min(value, upper));
}

/* Multiply before dividing; never use floating point for geometry. */
static inline int gui_scale (int value, int pixels, int limit)
{
    return limit > 0 ? (int)(((int32_t)value * pixels + limit / 2) / limit) : 0;
}

static inline int gui_has (FGRect box, int x, int y)
{
    return x >= box.x && y >= box.y && x < box.x + box.w && y < box.y + box.h;
}

static inline int gui_editor (const FGControl* control)
{
    return control->kind == FG_ENTRY || control->kind == FG_TEXTBOX;
}

static inline int gui_rows (const FGControl* control)
{
    return gui_max(1, (control->box.h - 4) / FG_LINE);
}

static inline uint8_t gui_id (const FGCanvas* gui, const FGControl* control)
{
    return control ? (uint8_t)(control - gui->controls) : FG_NONE;
}

static inline FGControl* gui_at (FGCanvas* gui, uint8_t index)
{
    return index < gui->count ? gui->controls + index : NULL;
}

FGRect gui_intersect (FGRect first, FGRect second);
FGRect gui_box (FGCanvas* gui, FGControl* control);
FGRect gui_visible (FGCanvas* gui, FGControl* control);
FGRect gui_viewport (const FGControl* control);
FGRect gui_scroll_thumb (FGControl* control, FGRect box);
void gui_local (FGCanvas* gui, FGControl* control, int x, int y, int width, int height);
int gui_advance (unsigned char character);
int gui_width (const char* text, unsigned length);
unsigned gui_line_start (const char* text, unsigned index);
unsigned gui_line_end (const char* text, unsigned index);
int gui_line_number (const char* text, unsigned index);
void gui_reveal_cursor (FGCanvas* gui, FGControl* control);

#endif
