#include "host.h"
#include <stddef.h>

static void putpixel (void* data, int x, int y, FGColor color)
{
    FGHost* host = data;
    host->pixels[(size_t)y * host->canvas->bounds.w + x] = color;
}

static FGColor readpixel (void* data, int x, int y)
{
    FGHost* host = data;
    return host->pixels[(size_t)y * host->canvas->bounds.w + x];
}

static void fill (void* data, int x, int y, int width, int height, FGColor color)
{
    FGHost* host = data;
    int stride = host->canvas->bounds.w;
    for(int row = y; row < y + height; ++row)
    {
        FGColor* line = host->pixels + (size_t)row * stride + x;
        for(int column = 0; column < width; ++column)
            line[column] = color;
    }
}

int fg_host_init (FGHost* host, FGCanvas* canvas, FGControl* controls, unsigned count,
                  int width, int height, uint32_t* pixels)
{
    /* Storage stays with the application, including the retained surface. */
    if(!host || !pixels || !fg_init(canvas, controls, count, width, height, putpixel, host))
        return 0;
    *host = (FGHost){ canvas, pixels, "FeatherGUI", NULL, NULL, 0 };
    canvas->fill = fill;
    canvas->readpixel = readpixel;
    return 1;
}

static void notify (FGHost* host, FGControl* control)
{
    if(control && host->action)
        host->action(control);
}

void fg_host_pointer (FGHost* host, FGPointer event, int x, int y)
{
    notify(host, fg_pointer(host->canvas, event, x, y));
}

void fg_host_cancel (FGHost* host)
{
    fg_pointer(host->canvas, FG_CANCEL, 0, 0);
    fg_focus(host->canvas, NULL);
}

int fg_host_editing (const FGHost* host)
{
    FGCanvas* canvas = host->canvas;
    if(canvas->focus >= canvas->count)
        return 0;
    int kind = canvas->controls[canvas->focus].kind;
    return kind == FG_ENTRY || kind == FG_TEXTBOX;
}

void fg_host_key (FGHost* host, FGKey key, int shift, int shortcut)
{
    FGCanvas* canvas = host->canvas;
    if(shortcut && key >= FG_LEFT && key <= FG_DOWN)
        fg_navigate(canvas, key);
    else if(shift && key >= FG_LEFT && key <= FG_END && fg_host_editing(host))
        fg_extend(canvas, key);
    else
        notify(host, fg_key(canvas, key == FG_TAB && shift ? FG_BACKTAB : key));
}

void fg_host_char (FGHost* host, int character, int shortcut)
{
    FGCanvas* canvas = host->canvas;
    if(shortcut)
    {
        if((character == 'a' || character == 'A') && fg_host_editing(host))
            fg_select_all(canvas, canvas->controls + canvas->focus);
    }
    else if(character == ' ')
        notify(host, fg_key(canvas, FG_SPACE));
    else if(character >= 33 && character <= 126)
        notify(host, fg_char(canvas, character));
}
