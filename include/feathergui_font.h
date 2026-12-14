#ifndef FEATHERGUI_FONT_H
#define FEATHERGUI_FONT_H

#include "feathergui.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Optional link-time replacement for the built-in ASCII text only.
 * Keep the ink inside the 18-pixel line, with at most two pixels of
 * horizontal overhang. Emit positive length horizontal pixel spans. */
typedef void (*FGSpan) (void* data, int x, int y, int width, FGColor color);
int fg_font_advance (unsigned char character);
void fg_font_draw (unsigned char character, int x, int top, FGColor color, FGSpan span, void* data);

#ifdef __cplusplus
}
#endif
#endif
