/* Native, retained PSP display and pad host for the shared Widget Factory. */
#include <stdint.h>

#ifndef FEATHERGUI_TEST_PAD
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspge.h>

PSP_MODULE_INFO("FeatherGUI Widget Factory", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU);
#endif

#define WIDTH 480
#define HEIGHT 272
#define STRIDE 512
#define WAVE_WIDTH 237
#define WAVE_HEIGHT 31
#define KEYBOARD_HEIGHT 133
#define FOCUS_COLOR 0xFFFFB01CUL
#define ERASE_DELAY 30
#define ERASE_INTERVAL 12
#include "../examples/factory.h"

static volatile int exiting;
static unsigned lastTick;
static FGControl* hint;
static FGCanvas keyboard;
static FGControl keys[44];
static char keyText[40][2];
static int typing, keyIndex, layer;

/* One cached working surface and two display pages in video memory. */
static uint32_t pixels[HEIGHT][WIDTH] __attribute__((aligned(64)));
static uint32_t* pages[2];
static unsigned backPage = 1;

/* CPU colors are AARRGGBB; the display reads R,G,B,A bytes. */
static inline uint32_t native_color (uint32_t color)
{
    return (color & 0xFF00FF00u) | ((color >> 16) & 255u) | ((color & 255u) << 16);
}

static void putpixel (void* data, int x, int y, FGColor color)
{
    (void)data;
    pixels[y][x] = native_color(color);
}

static void fill (void* data, int x, int y, int width, int height, FGColor color)
{
    (void)data;
    uint32_t native = native_color(color);
    for(int row = y; row < y + height; ++row)
    {
        uint32_t* line = pixels[row] + x;
        for(int column = 0; column < width; ++column)
            line[column] = native;
    }
}

static void copy_regions (uint32_t* page, const FGRect* rects, unsigned count)
{
    /* Neither the 32 padding pixels nor unrelated rows cross the video bus. */
    for(unsigned index = 0; index < count; ++index)
    {
        FGRect box = rects[index];
        for(int row = box.y; row < box.y + box.h; ++row)
            memcpy(page + row * STRIDE + box.x, pixels[row] + box.x, box.w * sizeof(uint32_t));
    }
}

static void present (void)
{
    /* A keyboard is a second canvas covering only the top of the display. */
    if(typing)
    {
        for(unsigned index = 0; index < gui.pending; ++index)
            fg_damage(&keyboard, gui.dirty[index]);
    }
    unsigned base = fg_render(&gui);
    unsigned overlay = typing ? fg_render(&keyboard) : 0;

    /* Sleep exactly once per scan, even on a completely idle screen. */
    if(!base && !overlay)
    {
        sceDisplayWaitVblankStartCB();
        return;
    }

    /* The renderer clears pending but leaves the consumed rectangles intact.
     * No input or timer callback mutates either queue until the next scan. */
    copy_regions(pages[backPage], gui.dirty, base);
    copy_regions(pages[backPage], keyboard.dirty, overlay);
    if(sceDisplaySetFrameBuf(pages[backPage], STRIDE, PSP_DISPLAY_PIXEL_FORMAT_8888,
                             PSP_DISPLAY_SETBUF_NEXTFRAME) < 0)
    {
        exiting = 1;
        return;
    }
    sceDisplayWaitVblankStartCB();

    /* Repair the page just retired. Subsequent swaps never resurrect stale text. */
    backPage ^= 1;
    copy_regions(pages[backPage], gui.dirty, base);
    copy_regions(pages[backPage], keyboard.dirty, overlay);
}

static void factory_timer (int active)
{
    if(active)
        lastTick = sceDisplayGetVcount();
}

static FGControl* current (void)
{
    return gui.focus < gui.count ? &storage[gui.focus] : NULL;
}

static int editing (void)
{
    return current() == entry || current() == editor;
}

static void hints (void)
{
    const char* text = "L/R: focus   D-pad: move or adjust   X: use   Start: play";
    if(typing)
        text = "X: type   Triangle: page   Select: all   Square: erase   O: done";
    else if(editing())
        text = "X: keys   Square + arrows: mark   Select: all   Hold O: words";
    fg_caption(&gui, hint, text);
}

/* Reflow the same controls at native resolution instead of scaling glyphs. */
static void factory (void)
{
    fg_init(&gui, storage, FG_COUNT(storage), WIDTH, HEIGHT, putpixel, NULL);
    gui.fill = fill;
    gui.focusRing = FOCUS_COLOR;
    draw_logo();
    fg_image(&gui, &logo[0][0][0], fg_rect(6, 1, 24, 24));
    fg_add(&gui, FG_LABEL, "FeatherGUI Widget Factory", fg_rect(36, 4, 0, 0));
    spinner = fg_add(&gui, FG_SPINNER, NULL, fg_rect(221, 5, 16, 16));
    status = fg_add(&gui, FG_LABEL, "", fg_rect(242, 4, 133, 18));
    meter = fg_add(&gui, FG_PROGRESS, NULL, fg_rect(377, 7, 96, 12));

    /* Playback and preset selection. */
    preview = fg_image(&gui, &wave[0][0][0], fg_rect(14, 44, WAVE_WIDTH, WAVE_HEIGHT));
    position = fg_add(&gui, FG_SLIDER, NULL, fg_rect(14, 78, 189, 19));
    amount = fg_add(&gui, FG_LABEL, "", fg_rect(209, 79, 42, 18));
    fg_pack(&gui, NULL, 14, 101, 108, 3);
    back = fg_icon(&gui, FG_ICON_BACK, 1, FG_PACK(24, 21));
    play = fg_icon(&gui, FG_ICON_PLAY, 1, FG_PACK(24, 21));
    stop = fg_icon(&gui, FG_ICON_STOP, 1, FG_PACK(24, 21));
    next = fg_icon(&gui, FG_ICON_NEXT, 1, FG_PACK(24, 21));
    loop = fg_add(&gui, FG_TOGGLE, "Loop", fg_rect(127, 101, 54, 21));
    mute = fg_add(&gui, FG_CHECK, "Mute", fg_rect(190, 103, 61, 18));
    FGControl* transport[] = { preview, back, mute, loop };
    fg_frame(&gui, "Playback", transport, FG_COUNT(transport));

    for(unsigned index = 0; index < FG_COUNT(names); ++index)
        names[index] = presets[index].name;
    list = fg_list(&gui, names, FG_COUNT(names), fg_rect(274, 44, 192, 78));
    fg_frame(&gui, "Presets", &list, 1);

    /* The keyboard never covers the active fields. */
    entry = fg_edit(&gui, FG_ENTRY, name, sizeof(name), fg_rect(14, 156, 237, 22));
    editor = fg_edit(&gui, FG_TEXTBOX, notes, sizeof(notes), fg_rect(14, 181, 237, 40));
    apply = fg_add(&gui, FG_BUTTON, "Apply", fg_rect(14, 224, 67, 20));
    revert = fg_add(&gui, FG_BUTTON, "Revert", fg_rect(85, 224, 70, 20));
    reset = fg_add(&gui, FG_LABEL, " Reset all", fg_rect(182, 225, 69, 18));
    reset->clickable = 1;
    FGControl* form[] = { entry, editor, apply, revert };
    fg_frame(&gui, "Preset editor", form, FG_COUNT(form));

    mixer = fg_add(&gui, FG_SCROLL, NULL, fg_rect(274, 156, 192, 88));
    fg_frame(&gui, "Mixer", &mixer, 1);
    /* Fit exactly four rows between the borders at each scroll stop. */
    fg_pack(&gui, mixer, 4, 2, 176, 4);
    for(int index = 0; index < CHANNELS; ++index)
    {
        enabled[index] = fg_add(&gui, FG_CHECK, channels[index], FG_PACK(73, 18));
        level[index] = fg_add(&gui, FG_SLIDER, NULL, FG_PACK(99, 18));
    }
    fg_pack(&gui, NULL, 0, 0, WIDTH, 0);
    hint = fg_add(&gui, FG_LABEL, "", fg_rect(8, 253, 464, 18));
    fg_add(&gui, FG_SEPARATOR, NULL, fg_rect(6, 252, 468, 1));
    restore();
    fg_focus(&gui, play);
    hints();
}

/* Four rows of ten characters plus a column of editing commands. */
static void key_labels (void)
{
    static const char pagesText[][41] =
    {
        "qwertyuiop" "asdfghjkl;" "zxcvbnm,./" "1234567890",
        "QWERTYUIOP" "ASDFGHJKL:" "ZXCVBNM<>?" "!@#$%^&*()",
        "~" "\x60" "-_=+[]{}" "\\|;:'\",./?" "!@#$%^&*()" "<>12345678"
    };
    for(int index = 0; index < 40; ++index)
    {
        keyText[index][0] = pagesText[layer][index];
        fg_refresh(&keyboard, &keys[index + index / 10]);
    }
}

static void open_keyboard (void)
{
    static const char* const commands[] = { "Space", "Enter", "Delete", "Done" };
    typing = 1;
    fg_init(&keyboard, keys, FG_COUNT(keys), WIDTH, KEYBOARD_HEIGHT, putpixel, NULL);
    keyboard.fill = fill;
    keyboard.background = 0xFFDCE4EFUL;
    for(int row = 0; row < 4; ++row)
    {
        for(int column = 0; column < 10; ++column)
            fg_add(&keyboard, FG_TOGGLE, keyText[row * 10 + column],
                        fg_rect(6 + column * 39, 5 + row * 31, 36, 28));
        fg_add(&keyboard, FG_TOGGLE, commands[row], fg_rect(397, 5 + row * 31, 77, 28));
    }
    key_labels();
    fg_set(&keyboard, &keys[keyIndex], 1);
}

static void close_keyboard (void)
{
    typing = 0;
    fg_damage(&gui, keyboard.bounds);
}

static void keyboard_input (unsigned buttons, FGKey direction)
{
    int previous = position->value;
    FGControl* action = NULL;
    int row = keyIndex / 11, column = keyIndex % 11;
    if(buttons & PSP_CTRL_CIRCLE)
    {
        close_keyboard();
        return;
    }
    if(buttons & PSP_CTRL_TRIANGLE)
    {
        layer = (layer + 1) % 3;
        key_labels();
    }
    if(direction == FG_LEFT)
        column = (column + 10) % 11;
    if(direction == FG_RIGHT)
        column = (column + 1) % 11;
    if(direction == FG_UP)
        row = (row + 3) % 4;
    if(direction == FG_DOWN)
        row = (row + 1) % 4;

    if(keyIndex != row * 11 + column)
    {
        fg_set(&keyboard, &keys[keyIndex], 0);
        keyIndex = row * 11 + column;
        fg_set(&keyboard, &keys[keyIndex], 1);
    }
    if(buttons & PSP_CTRL_LTRIGGER)
        fg_key(&gui, FG_LEFT);
    if(buttons & PSP_CTRL_RTRIGGER)
        fg_key(&gui, FG_RIGHT);
    if(buttons & PSP_CTRL_SQUARE)
        action = fg_key(&gui, FG_BACKSPACE);
    else if(buttons & PSP_CTRL_CROSS)
    {
        if(column < 10)
            action = fg_char(&gui, keyText[row * 10 + column][0]);
        else if(row == 0)
            action = fg_char(&gui, ' ');
        else if(row == 1 && current() == editor)
            action = fg_key(&gui, FG_ENTER);
        else if(row == 2)
            action = fg_key(&gui, FG_DELETE);
        else
            close_keyboard();
    }
    changed(action, previous);
}

/* Skip separators and remove one preceding word through the normal editor
 * path. Never erase text to the right of the caret on a long press. */
static void erase_word (void)
{
    FGControl* field = current();
    const char* text = field->data.edit.text;
    unsigned end = field->data.edit.cursor;
    unsigned start = end;

    while(start && text[start - 1] <= ' ')
        --start;
    while(start && text[start - 1] > ' ')
        --start;
    if(start < end)
    {
        fg_select(&gui, field, end, start);
        changed(fg_key(&gui, FG_BACKSPACE), position->value);
    }
}

static void pad_input (unsigned held, unsigned now)
{
    static unsigned oldButtons, repeating, lastRepeat, delay;
    static unsigned lastErase, eraseDelay;
    unsigned pressed = held & ~oldButtons;
    unsigned repeat = held & (PSP_CTRL_UP | PSP_CTRL_DOWN | PSP_CTRL_LEFT | PSP_CTRL_RIGHT |
                              PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER);
    oldButtons = held;

    /* Never speed through a tab stop just because it happens to be a slider. */
    if(repeat != repeating)
    {
        repeating = repeat;
        lastRepeat = now;
        delay = 16;
    }
    else if(repeat && now - lastRepeat >= delay)
    {
        pressed |= repeat;
        lastRepeat = now;
        if(repeat & (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER))
            delay = typing ? 4 : 8;
        else if(!typing && current() && current()->kind == FG_SLIDER &&
                (repeat == PSP_CTRL_LEFT || repeat == PSP_CTRL_RIGHT))
            delay = 2;
        else
            delay = 4;
    }

    /* Arm only on a fresh press in the field. Closing the keyboard with
     * Circle or changing focus while held must never start deleting text. */
    unsigned erase = typing ? PSP_CTRL_SQUARE : PSP_CTRL_CIRCLE;
    if(!editing() || !(held & erase) || (pressed & ~erase))
        eraseDelay = 0;
    else if(pressed & erase)
    {
        lastErase = now;
        eraseDelay = ERASE_DELAY;
    }
    else if(eraseDelay && now - lastErase >= eraseDelay)
    {
        erase_word();
        lastErase = now;
        eraseDelay = current()->data.edit.cursor ? ERASE_INTERVAL : 0;
        return;
    }
    if(!pressed)
        return;

    /* Select has the same meaning with either text input mode. */
    if(editing() && (pressed & PSP_CTRL_SELECT))
    {
        fg_select_all(&gui, current());
        return;
    }

    FGKey direction = FG_TAB;
    if(pressed & PSP_CTRL_UP)
        direction = FG_UP;
    else if(pressed & PSP_CTRL_DOWN)
        direction = FG_DOWN;
    else if(pressed & PSP_CTRL_LEFT)
        direction = FG_LEFT;
    else if(pressed & PSP_CTRL_RIGHT)
        direction = FG_RIGHT;

    if(typing)
        keyboard_input(pressed, direction);
    else
    {
        FGControl* action = NULL;
        int previous = position->value;

        if(pressed & PSP_CTRL_START)
            action = play;
        else if(pressed & PSP_CTRL_LTRIGGER)
            fg_navigate(&gui, FG_BACKTAB);
        else if(pressed & PSP_CTRL_RTRIGGER)
            fg_navigate(&gui, FG_TAB);
        else if(pressed & PSP_CTRL_CROSS)
        {
            if(editing())
                open_keyboard();
            else
                action = fg_key(&gui, FG_ENTER);
        }
        else if(pressed & PSP_CTRL_CIRCLE)
            action = editing() ? fg_key(&gui, FG_BACKSPACE) : stop;
        else if(direction != FG_TAB)
        {
            if(editing() && (held & PSP_CTRL_SQUARE))
                fg_extend(&gui, direction);
            else if(held & PSP_CTRL_TRIANGLE || (!editing() && (held & PSP_CTRL_SELECT)))
                fg_navigate(&gui, direction);
            else
                action = fg_key(&gui, direction);
        }
        changed(action, previous);
    }
    hints();
}

#ifndef FEATHERGUI_TEST_PAD
static int request_exit (int reason, int argument, void* data)
{
    (void)reason;
    (void)argument;
    (void)data;
    exiting = 1;
    return 0;
}

int main (void)
{
    /* The callback-aware vblank wait services HOME on the main thread. */
    int callback = sceKernelCreateCallback("FeatherGUI Exit", request_exit, NULL);
    if(callback < 0 || sceKernelRegisterExitCallback(callback) < 0 ||
       sceDisplaySetMode(PSP_DISPLAY_MODE_LCD, WIDTH, HEIGHT) < 0)
    {
        sceKernelExitGame();
        return 1;
    }

    pages[0] = (uint32_t*)((uintptr_t)sceGeEdramGetAddr() | 0x40000000u);
    pages[1] = pages[0] + STRIDE * HEIGHT;
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    factory();
    present();

    while(!exiting)
    {
        SceCtrlData pad;
        unsigned now = sceDisplayGetVcount();
        if(sceCtrlPeekBufferPositive(&pad, 1) > 0)
        {
            /* The stick is an alternative D-pad with a generous dead zone. */
            unsigned held = pad.Buttons;
            if(pad.Lx < 54) held |= PSP_CTRL_LEFT;
            if(pad.Lx > 202) held |= PSP_CTRL_RIGHT;
            if(pad.Ly < 54) held |= PSP_CTRL_UP;
            if(pad.Ly > 202) held |= PSP_CTRL_DOWN;
            pad_input(held, now);
        }

        /* Drop missed ticks instead of allowing an animation backlog. */
        if(playing && now - lastTick >= 6)
        {
            lastTick = now;
            tick();
        }
        present();
    }
    sceKernelExitGame();
    return 0;
}
#endif
