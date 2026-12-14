#ifndef FEATHERGUI_HOST_H
#define FEATHERGUI_HOST_H

#include "feathergui.h"

/* A single-window demo host. Replace fg_application(), not the event loop.
 * Pixels are tightly packed, top-down opaque 0xAARRGGBB words. */
typedef struct FGHost
{
    FGCanvas* canvas;
    uint32_t* pixels;
    const char* title;
    void (*action) (FGControl* control);
    void (*tick) (void);
    unsigned interval;
} FGHost;

FGHost* fg_application (void);
int fg_host_init (FGHost* host, FGCanvas* canvas, FGControl* controls, unsigned count,
                  int width, int height, uint32_t* pixels);
void fg_host_pointer (FGHost* host, FGPointer event, int x, int y);
void fg_host_key (FGHost* host, FGKey key, int shift, int shortcut);
void fg_host_char (FGHost* host, int character, int shortcut);
void fg_host_cancel (FGHost* host);
int fg_host_editing (const FGHost* host);

#endif
