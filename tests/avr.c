/* Link and memory check for a small, framebuffer-free Arduino Uno host.
 * Replace the volatile sinks with the board's display and input drivers. */
#include "feathergui.h"

static FGCanvas gui;
static FGControl widgets[16];
static char title[16] = "Track";
static char notes[32] = "Line 1\nLine 2";
static const char* const rows[] = { "One", "Two", "Three" };
static const uint8_t sample[] = { 20, 40, 60, 128 };
static volatile uint32_t output;
static volatile uint8_t input;

static void putpixel (void* data, int x, int y, FGColor color)
{
    (void)data;
    output = color + x + y;
}

int main (void)
{
    fg_init(&gui, widgets, FG_COUNT(widgets), 128, 128, putpixel, 0);
    FGControl* view = fg_add(&gui, FG_SCROLL, 0, fg_rect(0, 0, 128, 128));
    fg_pack(&gui, view, 8, 21, 100, 2);
    FGControl* label = fg_add(&gui, FG_LABEL, "Play", FG_AUTO);
    fg_icon(&gui, FG_ICON_PLAY, 1, FG_AUTO);
    fg_add(&gui, FG_BUTTON, "OK", FG_AUTO);
    fg_add(&gui, FG_TOGGLE, "On", FG_AUTO);
    fg_add(&gui, FG_CHECK, "Mix", FG_AUTO);
    fg_add(&gui, FG_PROGRESS, 0, FG_AUTO);
    FGControl* spinner = fg_add(&gui, FG_SPINNER, 0, FG_AUTO);
    fg_edit(&gui, FG_ENTRY, title, sizeof(title), FG_PACK(100, 22));
    fg_edit(&gui, FG_TEXTBOX, notes, sizeof(notes), FG_PACK(100, 40));
    fg_list(&gui, rows, FG_COUNT(rows), FG_PACK(100, 40));
    fg_add(&gui, FG_SLIDER, 0, FG_AUTO);
    fg_image(&gui, sample, fg_rect(2, 2, 1, 1));
    FGControl* line = fg_add(&gui, FG_SEPARATOR, 0, FG_AUTO);
    FGControl* group[] = { label, line };
    fg_frame(&gui, "Panel", group, 2);

    for(;;)
    {
        fg_render(&gui);
        uint8_t event = input;
        if(event < 4)
            fg_pointer(&gui, (FGPointer)event, input, input);
        else if(event < 20)
            fg_key(&gui, (FGKey)(event - 4));
        else if(event < 128)
            fg_char(&gui, event);
        else
        {
            fg_set(&gui, spinner, event & 7);
            fg_caption(&gui, label, event & 1 ? "Play" : "Stop");
            fg_wheel(&gui, input, input, 1);
        }
    }
}
