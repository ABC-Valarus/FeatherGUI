#include "private.h"

/* Do not copy the font or icons into scarce AVR data memory. */
#ifdef __AVR__
    #include <avr/pgmspace.h>
    #define GUI_FLASH PROGMEM
    #define GUI_BYTE(address) pgm_read_byte(address)
    #define GUI_WORD(address) pgm_read_word(address)
#else
    #define GUI_FLASH
    #define GUI_BYTE(address) (*(address))
    #define GUI_WORD(address) (*(address))
#endif

#include "bitmaps.h"
#ifdef FG_EXTERNAL_FONT
    #include "feathergui_font.h"
#endif

typedef struct GUIPaint
{
    FGCanvas* gui;
    FGRect clip;
    FGLine line;
} GUIPaint;

/* Use one native operation for a clipped solid area whenever possible.
 * With lines alone, span the longer axis to minimize driver calls. */
static void gui_solid (GUIPaint* paint, int x, int y, int width, int height, FGColor color)
{
    FGCanvas* gui = paint->gui;
    void* data = gui->userdata;
    FGLine line = paint->line;
    if(width == 1 && height == 1)
        gui->putpixel(data, x, y, color);
    else if(gui->fill && (!line || (width > 1 && height > 1)))
        gui->fill(data, x, y, width, height, color);
    else if(line)
    {
        if(width >= height)
        {
            for(int row = y; row < y + height; ++row)
                line(data, x, row, x + width - 1, row, color);
        }
        else
        {
            for(int column = x; column < x + width; ++column)
                line(data, column, y, column, y + height - 1, color);
        }
    }
    else
    {
        for(int row = y; row < y + height; ++row)
            for(int column = x; column < x + width; ++column)
                gui->putpixel(data, column, row, color);
    }
}

/* Clip against both the widget and the dirty region before dispatch. */
static inline void gui_fill (GUIPaint* paint, int x, int y, int width, int height, FGColor color)
{
    FGRect clip = paint->clip;
    int left = gui_max(x, clip.x);
    int top = gui_max(y, clip.y);
    int right = gui_min(x + width, clip.x + clip.w);
    int bottom = gui_min(y + height, clip.y + clip.h);

    if(left >= right || top >= bottom)
        return;

    gui_solid(paint, left, top, right - left, bottom - top, color);
}

static void gui_border (GUIPaint* paint, FGRect box, FGColor color)
{
    gui_fill(paint, box.x, box.y, box.w, 1, color);
    gui_fill(paint, box.x, box.y + box.h - 1, box.w, 1, color);
    gui_fill(paint, box.x, box.y + 1, 1, box.h - 2, color);
    gui_fill(paint, box.x + box.w - 1, box.y + 1, 1, box.h - 2, color);
}

static void gui_panel (GUIPaint* paint, FGRect box, FGColor edge, FGColor face)
{
    gui_border(paint, box, edge);
    gui_fill(paint, box.x + 1, box.y + 1, box.w - 2, box.h - 2, face);
}

/* Normalize arbitrary label bytes before indexing either font provider. */
static inline unsigned char gui_ascii (unsigned char character)
{
    return character < 32 || character > 126 ? '?' : character;
}

int gui_advance (unsigned char character)
{
#ifdef FG_EXTERNAL_FONT
    return fg_font_advance(gui_ascii(character));
#else
    return GUI_BYTE(&gui_face[gui_ascii(character) - 32].advance);
#endif
}

int gui_width (const char* text, unsigned length)
{
    int width = 0;
    while(length-- && *text && *text != '\n' && width < 20000)
        width += gui_advance((unsigned char)*text++);
    return width;
}

int fg_width (const char* text)
{
    return text ? gui_width(text, UINT16_MAX) : 0;
}

/* The caller clips each glyph once. Collapse adjacent ink into a single
 * line or fill, without touching transparent gaps or storing a run list. */
static inline void gui_mask (GUIPaint* paint, unsigned mask, int left, int row, FGColor color)
{
    FGCanvas* gui = paint->gui;
    while(mask)
    {
#if (defined(__GNUC__) || defined(__clang__)) && !defined(__AVR__)
        int column = __builtin_ctz(mask);
        unsigned bits = mask >> column;
        if((bits & 2u) && (paint->line || gui->fill))
        {
            /* Masks have at most eleven bits, so the complement is nonzero. */
            int width = __builtin_ctz(~bits);
            gui_solid(paint, left + column, row, width, 1, color);
            mask &= ~(((1u << width) - 1u) << column);
        }
        else
        {
            gui->putpixel(gui->userdata, left + column, row, color);
            mask &= mask - 1;
        }
#else
        if((mask & 3u) == 3u && (paint->line || gui->fill))
        {
            int start = left;
            do
            {
                ++left;
                mask >>= 1;
            }
            while(mask & 1);
            gui_solid(paint, start, row, left - start, 1, color);
        }
        else
        {
            if(mask & 1)
                gui->putpixel(gui->userdata, left, row, color);
            ++left;
            mask >>= 1;
        }
#endif
    }
}

#ifdef FG_EXTERNAL_FONT
/* External providers emit spans, never unclipped device writes. */
static void gui_span (void* data, int x, int y, int width, FGColor color)
{
    gui_fill(data, x, y, width, 1, color);
}
#endif

static void gui_text_run (GUIPaint* paint, const char* text, const char* stop, int x, int top, FGColor color)
{
    int right = paint->clip.x + paint->clip.w;
    int bottom = paint->clip.y + paint->clip.h;
    if(top + FG_LINE <= paint->clip.y || top >= bottom)
        return;

#ifndef FG_EXTERNAL_FONT
    /* Every glyph in a line shares the same vertical clip. */
    int begin = gui_max(0, paint->clip.y - top - 3);
    int end = gui_min(13, bottom - top - 3);
#endif
    while(text != stop && *text && *text != '\n' && x < right + 2)
    {
        unsigned char character = gui_ascii((unsigned char)*text++);
#ifdef FG_EXTERNAL_FONT
        int advance = fg_font_advance(character);
        if(x + advance + 2 > paint->clip.x)
            fg_font_draw(character, x, top, color, gui_span, paint);
#else
        const GUIFace* glyph = &gui_face[character - 32];
        int advance = GUI_BYTE(&glyph->advance);
        if(character != ' ' && x < right && x + 8 > paint->clip.x)
        {
            unsigned mask = (1u << gui_min(8, right - x)) - 1u;
            mask &= ~((1u << gui_max(0, paint->clip.x - x)) - 1u);
            for(int row = begin; row < end; ++row)
                gui_mask(paint, GUI_BYTE(glyph->rows + row) & mask, x, top + 3 + row, color);
        }
#endif
        x += advance;
    }
}

static void gui_text (GUIPaint* paint, const char* text, int x, int top, FGColor color)
{
    gui_text_run(paint, text, NULL, x, top, color);
}

static void gui_symbol (GUIPaint* paint, int icon, int x, int y, FGColor color)
{
    int left = gui_clamp(paint->clip.x - x, 11);
    int right = gui_clamp(paint->clip.x + paint->clip.w - x, 11);
    int bottom = gui_min(11, paint->clip.y + paint->clip.h - y);
    unsigned mask = ((1u << right) - 1u) & ~((1u << left) - 1u);
    for(int row = gui_max(0, paint->clip.y - y); row < bottom; ++row)
        gui_mask(paint, GUI_WORD(&gui_icons[icon][row]) & mask, x, y + row, color);
}

/* A one-pixel bevel and three grip marks match the compact slider sketch. */
static void gui_slider (GUIPaint* paint, FGControl* control, FGRect box, int hot, int down, int focus)
{
    int width = gui_min(GUI_GRIP, box.w);
    int shift = control->data.projected;
    int left = box.x + shift;
    FGColor edge = focus ? 0xFF007EE8UL : GUI_EDGE;
    FGColor face = down ? 0xFFACB4BDUL : hot ? GUI_PAPER : 0xFFE0E3E7UL;
    FGColor ridges = 0xFF929CA7UL;

    /* Make the handle easy to locate even before the first adjustment. */
    if(focus && paint->gui->focusRing)
    {
        edge = ridges = paint->gui->ink;
        face = paint->gui->focusRing;
    }

    /* The track is inset by one pixel above and below the thumb. */
    gui_panel(paint, fg_rect(box.x, box.y + 1, box.w, box.h - 2), 0xFF818B96UL, 0xFFB7BEC6UL);
    gui_fill(paint, box.x + 1, box.y + 2, shift, box.h - 4, paint->gui->accent);

    /* Clip the four corners without a rounded-rectangle primitive. */
    gui_fill(paint, left + 1, box.y, width - 2, box.h, edge);
    gui_fill(paint, left, box.y + 1, width, box.h - 2, edge);
    gui_fill(paint, left + 1, box.y + 1, width - 2, box.h - 2, face);
    for(int mark = 0; mark < 3; ++mark)
        gui_fill(paint, left + 3 + 2 * mark, box.y + 5, 1, box.h - 10, ridges);
}

/* Eight fixed positions; the host advances the phase only while busy. */
static void gui_spinner (GUIPaint* paint, FGRect box, int phase)
{
    static const int8_t delta[] = { 0, 4, 6, 4, 0, -4, -6, -4 };
    for(int index = 0; index < 8; ++index)
    {
        int age = (phase + 8 - index) & 7;
        FGColor color = age == 0 ? paint->gui->accent : age < 3 ? 0xFF6CA3DCUL : 0xFFCFD7E1UL;
        gui_fill(paint, box.x + (box.w - 3) / 2 + delta[index],
                 box.y + (box.h - 3) / 2 + delta[(index + 6) & 7], 3, 3, color);
    }
}

/* Blend straight RGBA with integer rounding. Skip transparent pixels. */
static uint8_t gui_mix (uint8_t front, uint8_t back, unsigned alpha)
{
    unsigned sum = front * alpha + back * (255u - alpha) + 128u;
    return (uint8_t)((sum + (sum >> 8)) >> 8);
}

static void gui_image (GUIPaint* paint, FGControl* control, FGRect box)
{
    FGCanvas* gui = paint->gui;
    FGRect clip = paint->clip;
    for(int row = clip.y; row < clip.y + clip.h; ++row)
    {
        size_t offset = (size_t)(row - box.y) * box.w + (clip.x - box.x);
        const uint8_t* pixel = control->data.rgba + 4 * offset;
        for(int column = clip.x; column < clip.x + clip.w; ++column, pixel += 4)
        {
            unsigned alpha = pixel[3];
            if(!alpha)
                continue;

            uint8_t red = pixel[0], green = pixel[1], blue = pixel[2];
            if(alpha != 255)
            {
                FGColor back = gui->readpixel ? gui->readpixel(gui->userdata, column, row) : gui->background;
                red = gui_mix(red, back >> 16, alpha);
                green = gui_mix(green, back >> 8, alpha);
                blue = gui_mix(blue, back, alpha);
            }
            gui->putpixel(gui->userdata, column, row, 0xFF000000UL | ((uint32_t)red << 16) | ((uint32_t)green << 8) | blue);
        }
    }
}

static void gui_draw_list (GUIPaint* paint, FGControl* control, FGRect box, FGColor ink)
{
    int first = control->data.list.first;
    int rows = gui_min(gui_rows(control), control->limit - first);
    int bar = (int)control->limit > rows ? 5 : 0;

    /* Locate the first damaged row directly even in a long list. */
    for(int row = gui_max(0, (paint->clip.y - box.y - 2) / FG_LINE); row < rows; ++row)
    {
        int top = box.y + 2 + row * FG_LINE;
        int selected = first + row == control->value;
        if(top >= paint->clip.y + paint->clip.h)
            break;

        if(selected)
            gui_fill(paint, box.x + 1, top, box.w - 2 - bar, FG_LINE, paint->gui->accent);
        gui_text(paint, control->data.list.items[first + row], box.x + 5, top, selected ? GUI_PAPER : ink);
    }

    if(bar)
    {
        FGRect thumb = gui_scroll_thumb(control, box);
        gui_fill(paint, box.x + box.w - 6, box.y + 2, 5, box.h - 4, GUI_FACE);
        gui_fill(paint, thumb.x, thumb.y, thumb.w, thumb.h, GUI_EDGE);
    }
}

static void gui_draw_editor (GUIPaint* paint, FGControl* control, FGRect box, int focus, FGColor ink)
{
    const char* text = control->data.edit.text;
    unsigned start = 0;
    int left = box.x + 4 - control->data.edit.left;
    int rows = gui_rows(control);
    int top = box.y + 2;
    int skip = control->data.edit.top;
    unsigned first, last;
    unsigned selected = fg_selection(control, &first, &last);

    while(skip-- > 0)
    {
        start = gui_line_end(text, start);
        if(!text[start])
            return;
        ++start;
    }

    for(int row = 0; row < rows && top < paint->clip.y + paint->clip.h; ++row, top += FG_LINE)
    {
        unsigned end = gui_line_end(text, start);
        unsigned cursor = control->data.edit.cursor;

        /* A selected newline gets a visible space, including on empty lines. */
        int highlighted = selected && first <= end && last > start;
        if(highlighted)
        {
            unsigned begin = first > start ? first : start;
            unsigned stop = last < end ? last : end;
            int beginX = left + gui_width(text + start, begin - start);
            int endX = beginX + gui_width(text + begin, stop - begin);
            int newline = last > end ? gui_advance(' ') : 0;
            gui_fill(paint, beginX, top, endX - beginX + newline, FG_LINE, paint->gui->accent);
            gui_text_run(paint, text + start, text + begin, left, top, ink);
            gui_text_run(paint, text + begin, text + stop, beginX, top, GUI_PAPER);
            gui_text_run(paint, text + stop, text + end, endX, top, ink);
        }
        else
            gui_text_run(paint, text + start, text + end, left, top, ink);
        if(focus && cursor >= start && cursor <= end)
        {
            int caret = left + gui_width(text + start, cursor - start);
            FGColor color = highlighted && cursor == first ? GUI_PAPER : paint->gui->accent;
            gui_fill(paint, caret, top + 1, 1, FG_LINE - 2, color);
        }
        if(!text[end])
            break;
        start = end + 1;
    }
}

/* Only controls that cover their complete rectangle may hide older layers. */
static int gui_opaque (const FGControl* control)
{
    return control->kind == FG_BUTTON || control->kind == FG_TOGGLE ||
           control->kind == FG_SCROLL || control->kind == FG_LIST ||
           control->kind == FG_PROGRESS || gui_editor(control) ||
           (control->kind == FG_ICON && control->clickable);
}

static void gui_draw (GUIPaint* paint, FGControl* control)
{
    FGCanvas* gui = paint->gui;
    FGRect box = gui_box(gui, control);
    FGRect clip = paint->clip;
    uint8_t index = gui_id(gui, control);
    int focus = gui->focus == index;
    int hot = gui->hot == index && !control->disabled;
    int down = gui->pressed == index && (hot || control->kind == FG_SLIDER);
    int middle = box.y + (box.h - FG_LINE) / 2;
    FGColor ink = control->disabled ? GUI_EDGE : gui->ink;
    FGColor edge = focus && !gui->focusRing ? 0xFF007EE8UL : hot ? gui->accent : GUI_EDGE;
    FGColor face = down ? 0xFFC7D6E8UL : hot ? GUI_PALE : GUI_FACE;

    switch(control->kind)
    {
        case FG_LABEL:
        {
            const char* line = control->data.label.text;
            int top = control->limit == 1 ? middle : box.y;
            FGColor color = control->data.label.foreground;
            if(control->data.label.background)
                gui_fill(paint, box.x, box.y, box.w, box.h, control->data.label.background);
            if(!color)
                color = control->clickable ? gui->accent : ink;
            for(unsigned row = 0; row < control->limit && top < paint->clip.y + paint->clip.h; ++row)
            {
                gui_text(paint, line, box.x, top, color);
                if(row + 1 == control->limit)
                    break;
                line = strchr(line, '\n');
                if(!line)
                    break;
                ++line;
                top += FG_LINE;
            }
            if(control->clickable && (hot || focus))
                gui_fill(paint, box.x, box.y + box.h - 2, box.w, 1, color);
            break;
        }

        case FG_BUTTON:
        case FG_TOGGLE:
        case FG_ICON:
        {
            int selected = control->kind == FG_TOGGLE && control->value;
            if(control->clickable)
                gui_panel(paint, box, edge, selected ? gui->accent : face);

            if(control->kind == FG_ICON)
                gui_symbol(paint, control->value, box.x + (box.w - 11) / 2,
                           box.y + (box.h - 11) / 2 + down, control->clickable ? ink : gui->accent);
            else
            {
                int offset = gui_max(2, (box.w - fg_width(control->data.label.text)) / 2);
                gui_text(paint, control->data.label.text, box.x + offset, middle + down, selected ? GUI_PAPER : ink);
            }
            break;
        }

        case FG_CHECK:
            gui_panel(paint, fg_rect(box.x, middle + 2, 14, 14), edge, control->value ? gui->accent : hot ? face : GUI_PAPER);
            if(control->value)
                gui_symbol(paint, FG_ICON_CHECK, box.x + 2, middle + 4, GUI_PAPER);
            gui_text(paint, control->data.label.text, box.x + 19, middle, ink);
            break;

        case FG_SCROLL:
            gui_panel(paint, box, GUI_EDGE, GUI_PAPER);
            if(control->data.view.height > box.h - 2)
            {
                FGRect thumb = gui_scroll_thumb(control, box);
                gui_fill(paint, thumb.x - 1, box.y + 1, GUI_BAR, box.h - 2, GUI_FACE);
                gui_fill(paint, thumb.x, thumb.y, thumb.w, thumb.h, down ? gui->accent : GUI_EDGE);
            }
            break;

        case FG_PROGRESS:
        {
            int width = control->data.projected;
            gui_border(paint, box, GUI_EDGE);
            gui_fill(paint, box.x + 1, box.y + 1, width, box.h - 2, gui->accent);
            gui_fill(paint, box.x + 1 + width, box.y + 1, box.w - 2 - width, box.h - 2, GUI_FACE);
            break;
        }

        case FG_SPINNER: gui_spinner(paint, box, control->value); break;
        case FG_SLIDER: gui_slider(paint, control, box, hot, down, focus); break;
        case FG_PIXBUF: gui_image(paint, control, box); break;
        case FG_SEPARATOR: gui_fill(paint, box.x, box.y, box.w, box.h, GUI_EDGE); break;

        case FG_ENTRY:
        case FG_TEXTBOX:
        case FG_LIST:
            gui_panel(paint, box, edge, GUI_PAPER);
            paint->clip = gui_intersect(paint->clip, fg_rect(box.x + 1, box.y + 1, box.w - 2, box.h - 2));
            if(control->kind == FG_LIST)
                gui_draw_list(paint, control, box, ink);
            else
                gui_draw_editor(paint, control, box, focus, ink);
            break;

        case FG_FRAME:
        {
            const char* caption = control->data.label.text;
            if(*caption)
            {
                box.y += 9;
                box.h -= 9;
            }
            gui_border(paint, box, GUI_EDGE);
            if(*caption)
            {
                gui_fill(paint, box.x + 6, box.y, fg_width(caption) + 8, 1,
                         control->parent == FG_NONE ? gui->background : GUI_PAPER);
                gui_text(paint, caption, box.x + 10, box.y - 9, gui->accent);
            }
            break;
        }
    }

    /* Draw inside the allocated bounds, after restoring the editor/list clip.
     * The dark outside edge separates the stripe from both paper and selection. */
    if(focus && gui->focusRing)
    {
        paint->clip = clip;
        gui_border(paint, box, gui->ink);
        if(box.w > 2 && box.h > 2)
            gui_border(paint, fg_rect(box.x + 1, box.y + 1, box.w - 2, box.h - 2), gui->focusRing);
    }
}

/* Recompose in insertion order. An opaque covering control lets us omit
 * every layer beneath it, including the canvas erase. */
unsigned fg_render_ex (FGCanvas* gui, FGLine line, FGFill erase)
{
    unsigned pending = gui->pending;
    if(!pending)
        return 0;

    GUIPaint paint;
    paint.gui = gui;
    paint.line = line;

    for(unsigned region = 0; region < pending; ++region)
    {
        FGRect dirty = gui->dirty[region];
        int start = gui->count - 1;
        for(; start >= 0; --start)
        {
            FGControl* control = &gui->controls[start];
            if(!gui_opaque(control))
                continue;
            FGRect visible = control->parent == FG_NONE ? control->box : gui_visible(gui, control);
            if(visible.x <= dirty.x && visible.y <= dirty.y &&
               visible.x + visible.w >= dirty.x + dirty.w && visible.y + visible.h >= dirty.y + dirty.h)
                break;
        }
        if(start < 0)
        {
            /* The queue already clips to the canvas. Never clear a whole
             * framebuffer when only a smaller region is being recomposed. */
            if(erase)
                erase(gui->userdata, dirty.x, dirty.y, dirty.w, dirty.h, gui->background);
            else
                gui_solid(&paint, dirty.x, dirty.y, dirty.w, dirty.h, gui->background);
            start = 0;
        }

        for(int index = start; index < gui->count; ++index)
        {
            FGControl* control = &gui->controls[index];
            /* Most controls miss a small dirty strip. Reject them before
             * computing a full clip or drawing any text. */
            FGRect box = control->parent == FG_NONE ? control->box : gui_visible(gui, control);
            if(box.x >= dirty.x + dirty.w || box.x + box.w <= dirty.x ||
               box.y >= dirty.y + dirty.h || box.y + box.h <= dirty.y || !box.w || !box.h)
                continue;
            paint.clip = gui_intersect(dirty, box);
            gui_draw(&paint, control);
        }
    }
    gui->pending = 0;
    return pending;
}

/* Keep the original entry point and the canvas layout binary-compatible. */
unsigned fg_render (FGCanvas* gui)
{
    return fg_render_ex(gui, NULL, NULL);
}
