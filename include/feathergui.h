#ifndef FEATHERGUI_H
#define FEATHERGUI_H

#include <stdint.h>

#if defined(_WIN32) && defined(FG_BUILD_DLL)
    #define FG_API __declspec(dllexport)
#elif defined(_WIN32) && defined(FG_USE_DLL)
    #define FG_API __declspec(dllimport)
#else
    #define FG_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Fixed storage. One index is reserved for the canvas itself. */
#ifndef FG_REGIONS
    #define FG_REGIONS 8
#endif
#if FG_REGIONS < 1 || FG_REGIONS > 255
    #error FG_REGIONS must be between 1 and 255
#endif
#define FG_NONE 255
#define FG_LINE 18
#define FG_COUNT(array) (sizeof(array) / sizeof((array)[0]))

/* Coordinates are pixel counts. The right and bottom edges are excluded. */
typedef struct FGRect
{
    int16_t x, y, w, h;
} FGRect;

static inline FGRect fg_rect (int x, int y, int width, int height)
{
    FGRect rect = { (int16_t)x, (int16_t)y, (int16_t)width, (int16_t)height };
    return rect;
}

/* Negative width selects packing. Zero dimensions select compact defaults. */
#define FG_AUTO fg_rect(0, 0, -1, 0)
#define FG_PACK(width, height) fg_rect(0, 0, -(width), (height))

/* Opaque 0xAARRGGBB output. Only putpixel is required. */
typedef uint32_t FGColor;
typedef void (*FGPixel) (void* data, int x, int y, FGColor color);
/* Optional one-pixel horizontal or vertical line. Both endpoints are included. */
typedef void (*FGLine) (void* data, int x0, int y0, int x1, int y1, FGColor color);
/* Both fill and erase receive a clipped origin and positive pixel counts. */
typedef void (*FGFill) (void* data, int x, int y, int width, int height, FGColor color);
typedef FGColor (*FGRead) (void* data, int x, int y);

typedef enum FGKind
{
    FG_LABEL, FG_ICON, FG_SCROLL, FG_BUTTON, FG_TOGGLE, FG_CHECK,
    FG_PROGRESS, FG_SPINNER, FG_ENTRY, FG_TEXTBOX, FG_LIST, FG_SLIDER,
    FG_PIXBUF, FG_SEPARATOR, FG_FRAME
} FGKind;

/* Named one-bit icons. No strings or font lookup at runtime. */
typedef enum FGIcon
{
    FG_ICON_PLAY, FG_ICON_PAUSE, FG_ICON_STOP, FG_ICON_BACK, FG_ICON_NEXT,
    FG_ICON_RESET, FG_ICON_PLUS, FG_ICON_MINUS, FG_ICON_CHECK, FG_ICON_CLOSE,
    FG_ICON_SOUND, FG_ICON_FOLDER, FG_ICON_SAVE, FG_ICON_UP, FG_ICON_DOWN,
    FG_ICON_COUNT
} FGIcon;

typedef enum FGKey
{
    FG_TAB, FG_BACKTAB, FG_LEFT, FG_RIGHT, FG_UP, FG_DOWN,
    FG_HOME, FG_END, FG_PAGE_UP, FG_PAGE_DOWN, FG_ENTER, FG_SPACE,
    FG_BACKSPACE, FG_DELETE, FG_ESCAPE
} FGKey;

typedef enum FGPointer
{
    FG_MOVE, FG_PRESS, FG_RELEASE, FG_CANCEL
} FGPointer;

/* Only the active control kind consumes payload storage. */
typedef struct FGControl
{
    FGRect      box;
    uint8_t         kind, parent, clickable, disabled;
    /* Editors use this otherwise idle slot for the fixed selection endpoint. */
    int16_t         value;
    uint16_t        limit;

    union
    {
        struct
        {
            const char* text;
            FGColor foreground, background;
        } label;
        int16_t         projected;
        const uint8_t*  rgba;
        struct
        {
            char*       text;
            uint16_t    cursor, length;
            int16_t     left, top;
        } edit;
        struct
        {
            const char* const* items;
            int16_t     first;
        } list;
        struct
        {
            int16_t     left, top, width, height;
        } view;
    } data;
} FGControl;

/* All state belongs to this canvas. No global current window or frame buffer. */
typedef struct FGCanvas
{
    FGControl*  controls;
    uint8_t         count, capacity, focus, hot, pressed, parent;
    int16_t         grab;
    FGRect      bounds;
    int16_t         start, right, nextX, nextY, rowHeight, gap;
    FGColor     background, ink, accent;
    void*           userdata;
    FGPixel     putpixel;
    FGFill      fill;
    FGRead      readpixel;
    FGRect      dirty[FG_REGIONS];
    uint8_t         pending;

    /* Optional inner focus stripe. Zero keeps the compact default feedback. */
    FGColor     focusRing;
} FGCanvas;

/* Attach a caller-owned array. All text, images and list rows are borrowed. */
FG_API int fg_init (FGCanvas* gui, FGControl* storage, unsigned capacity,
                              int width, int height, FGPixel putpixel, void* userdata);
FG_API void fg_pack (FGCanvas* gui, FGControl* parent, int x, int y, int width, int gap);
FG_API FGControl* fg_add (FGCanvas* gui, FGKind kind, const char* caption, FGRect box);
FG_API FGControl* fg_icon (FGCanvas* gui, FGIcon icon, int clickable, FGRect box);
FG_API FGControl* fg_edit (FGCanvas* gui, FGKind kind, char* text, unsigned capacity, FGRect box);
FG_API FGControl* fg_list (FGCanvas* gui, const char* const* rows, unsigned count, FGRect box);
FG_API FGControl* fg_image (FGCanvas* gui, const uint8_t* rgba, FGRect box);
FG_API FGControl* fg_frame (FGCanvas* gui, const char* title, FGControl* const* group, unsigned count);

/* Range controls start at 0..100. Set limit (1..32767) before assigning a value. */
FG_API int fg_set (FGCanvas* gui, FGControl* control, int value);
FG_API int fg_caption (FGCanvas* gui, FGControl* control, const char* caption);
FG_API void fg_scroll (FGCanvas* gui, FGControl* view, int left, int top);
FG_API void fg_damage (FGCanvas* gui, FGRect rect);
FG_API void fg_refresh (FGCanvas* gui, FGControl* control);
FG_API unsigned fg_render (FGCanvas* gui);
/* Optional per-render accelerators. Null callbacks fall back to canvas->fill
 * or putpixel. Erase restores only uncovered dirty regions to background. */
FG_API unsigned fg_render_ex (FGCanvas* gui, FGLine line, FGFill erase);
FG_API int fg_width (const char* text);

/* Half-open byte offsets. The caret may precede the anchor. */
FG_API int fg_select (FGCanvas* gui, FGControl* control, int anchor, int caret);
FG_API int fg_select_all (FGCanvas* gui, FGControl* control);
FG_API int fg_clear_selection (FGCanvas* gui, FGControl* control);
FG_API unsigned fg_selection (const FGControl* control, unsigned* start, unsigned* end);
FG_API void fg_extend (FGCanvas* gui, FGKey direction);
FG_API int fg_index_at (FGCanvas* gui, FGControl* control, int x, int y);

/* Forward events from the host. A non-null result identifies an activation or change. */
FG_API void fg_focus (FGCanvas* gui, FGControl* control);
FG_API void fg_navigate (FGCanvas* gui, FGKey direction);
FG_API FGControl* fg_pointer (FGCanvas* gui, FGPointer event, int x, int y);
FG_API FGControl* fg_key (FGCanvas* gui, FGKey key);
FG_API FGControl* fg_char (FGCanvas* gui, int character);
FG_API void fg_wheel (FGCanvas* gui, int x, int y, int lines);

#ifdef __cplusplus
}
#endif
#endif
