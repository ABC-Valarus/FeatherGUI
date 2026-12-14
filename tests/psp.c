/* Drive the PSP factory without opening a window. Only hardware calls are mocked. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

enum
{
    PSP_CTRL_SELECT = 1, PSP_CTRL_START = 8,
    PSP_CTRL_UP = 16, PSP_CTRL_RIGHT = 32, PSP_CTRL_DOWN = 64, PSP_CTRL_LEFT = 128,
    PSP_CTRL_LTRIGGER = 256, PSP_CTRL_RTRIGGER = 512,
    PSP_CTRL_TRIANGLE = 4096, PSP_CTRL_CIRCLE = 8192, PSP_CTRL_CROSS = 16384, PSP_CTRL_SQUARE = 32768,
    PSP_DISPLAY_PIXEL_FORMAT_8888 = 3, PSP_DISPLAY_SETBUF_NEXTFRAME = 1
};

static unsigned frames, flips;
static void* shown;
static void* queued;

static void check (int passed, const char* expression, int line)
{
    if(!passed)
    {
        fprintf(stderr, "Frame %u, line %d: %s\n", frames, line, expression);
        exit(1);
    }
}
#define CHECK(expression) check((expression) != 0, #expression, __LINE__)

static unsigned sceDisplayGetVcount (void)
{
    return frames;
}

static int sceDisplaySetFrameBuf (void* address, int stride, int format, int sync)
{
    CHECK(stride == 512 && format == 3 && sync == 1);
    CHECK(address && address != shown && !queued);
    queued = address;
    return 0;
}

static void sceDisplayWaitVblankStartCB (void)
{
    if(queued)
    {
        shown = queued;
        queued = NULL;
        ++flips;
    }
    ++frames;
}

#define FEATHERGUI_TEST_PAD
#include "../psp/main.c"

static uint32_t memory[2][HEIGHT][STRIDE];

/* Both pages must match the current canvas. Guard the stride padding. */
static void scan (unsigned held)
{
    unsigned previousFrame = frames;
    pad_input(held, frames);
    present();
    CHECK(frames == previousFrame + 1 && !exiting);
    CHECK(!gui.pending && !keyboard.pending);
    CHECK(fg_width(hint->data.label.text) <= hint->box.w);
    for(int page = 0; page < 2; ++page)
    {
        for(int row = 0; row < HEIGHT; ++row)
        {
            CHECK(!memcmp(pixels[row], memory[page][row], sizeof(pixels[row])));
            CHECK(memory[page][row][WIDTH] == 0xCDCDCDCDu);
        }
    }
}

static void tap (unsigned button)
{
    scan(button);
    scan(0);
}

/* Inspect the actual output, not just the focus index. A shoulder press
 * must expose the complete control and both edges before any D-pad input. */
static void check_focus (FGControl* expected)
{
    CHECK(current() == expected);
    FGRect box = expected->box;
    if(expected->parent != FG_NONE)
    {
        CHECK(&storage[expected->parent] == mixer);
        box.x += mixer->box.x + 1 - mixer->data.view.left;
        box.y += mixer->box.y + 1 - mixer->data.view.top;
        CHECK(box.x > mixer->box.x && box.y > mixer->box.y);
        CHECK(box.x + box.w <= mixer->box.x + mixer->box.w - 8);
        CHECK(box.y + box.h <= mixer->box.y + mixer->box.h - 1);
    }

    uint32_t stripe = native_color(FOCUS_COLOR);
    for(int inset = 0; inset < 2; ++inset)
    {
        uint32_t color = inset ? stripe : native_color(gui.ink);
        int left = box.x + inset, right = box.x + box.w - 1 - inset;
        int top = box.y + inset, bottom = box.y + box.h - 1 - inset;
        for(int column = left; column <= right; ++column)
            CHECK(pixels[top][column] == color && pixels[bottom][column] == color);
        for(int row = top; row <= bottom; ++row)
            CHECK(pixels[row][left] == color && pixels[row][right] == color);
    }
    if(expected->kind == FG_SLIDER)
        CHECK(pixels[box.y + 3][box.x + expected->data.projected + 5] == stripe);

    /* No trace of the old focus may remain elsewhere on screen. */
    for(int row = 0; row < HEIGHT; ++row)
        for(int column = 0; column < WIDTH; ++column)
            if(pixels[row][column] == stripe)
                CHECK(row >= box.y && row < box.y + box.h && column >= box.x && column < box.x + box.w);
}

static void test_shoulders (void)
{
    FGControl* order[13 + CHANNELS * 2] =
    {
        position, back, play, stop, next, loop, mute, list, entry, editor, apply, revert, reset
    };
    for(int index = 0; index < CHANNELS; ++index)
    {
        order[13 + 2 * index] = enabled[index];
        order[14 + 2 * index] = level[index];
    }

    /* Match the photographed slider position and start with the bottom rows shown. */
    fg_set(&gui, position, 17);
    fg_scroll(&gui, mixer, 0, HEIGHT);
    fg_focus(&gui, position);
    scan(0);
    check_focus(position);
    int total = FG_COUNT(order);
    for(int direction = 1; direction >= -1; direction -= 2)
    {
        for(int step = 1; step <= total; ++step)
        {
            scan(direction > 0 ? PSP_CTRL_RTRIGGER : PSP_CTRL_LTRIGGER);
            check_focus(order[(total + direction * step) % total]);
            scan(0);
        }
    }

    /* A shoulder held across a slider must not inherit slider adjustment speed. */
    scan(PSP_CTRL_LTRIGGER);
    check_focus(level[CHANNELS - 1]);
    for(int frame = 1; frame <= 24; ++frame)
    {
        scan(PSP_CTRL_LTRIGGER);
        if(frame < 16)
            check_focus(level[CHANNELS - 1]);
        else if(frame < 24)
            check_focus(enabled[CHANNELS - 1]);
        else
            check_focus(level[CHANNELS - 2]);
    }
    scan(0);
}

static void test_erase (void)
{
    fg_focus(&gui, editor);
    CHECK(fg_caption(&gui, editor, "one\ntwo three tail"));
    CHECK(fg_select(&gui, editor, 13, 13));
    scan(PSP_CTRL_CIRCLE);
    CHECK(!strcmp(notes, "one\ntwo thre tail"));
    for(int frame = 1; frame < ERASE_DELAY; ++frame)
        scan(PSP_CTRL_CIRCLE);
    CHECK(!strcmp(notes, "one\ntwo thre tail"));
    scan(PSP_CTRL_CIRCLE);
    CHECK(!strcmp(notes, "one\ntwo  tail"));
    for(int frame = 0; frame < ERASE_INTERVAL; ++frame)
        scan(PSP_CTRL_CIRCLE);
    CHECK(!strcmp(notes, "one\n tail"));
    for(int frame = 0; frame < ERASE_INTERVAL; ++frame)
        scan(PSP_CTRL_CIRCLE);
    CHECK(!strcmp(notes, " tail"));
    scan(0);

    /* A held keyboard dismissal is not a new erasure in the underlying field. */
    tap(PSP_CTRL_CROSS);
    tap(PSP_CTRL_SELECT);
    CHECK(fg_selection(editor, NULL, NULL) == strlen(notes));
    for(int frame = 0; frame < ERASE_DELAY + 5; ++frame)
        scan(PSP_CTRL_CIRCLE);
    CHECK(!typing && !strcmp(notes, " tail"));
    scan(0);
    tap(PSP_CTRL_CIRCLE);
    CHECK(!notes[0]);

    /* Repeating on the keyboard uses Square and cancels on release. */
    CHECK(fg_caption(&gui, editor, "one two"));
    fg_key(&gui, FG_END);
    tap(PSP_CTRL_CROSS);
    for(int frame = 0; frame <= ERASE_DELAY; ++frame)
        scan(PSP_CTRL_SQUARE);
    CHECK(!strcmp(notes, "one "));
    for(int frame = 0; frame < ERASE_INTERVAL + 1; ++frame)
        scan(0);
    CHECK(!strcmp(notes, "one "));
    tap(PSP_CTRL_CIRCLE);
}

int main (int argc, char** argv)
{
    memset(memory, 0xCD, sizeof(memory));
    pages[0] = &memory[0][0][0];
    pages[1] = &memory[1][0][0];
    factory();
    CHECK(current() == play && gui.count < gui.capacity);
    for(unsigned index = 0; index < gui.count; ++index)
    {
        FGControl* control = &storage[index];
        if(control->parent == FG_NONE)
        {
            CHECK(control->box.x >= 0 && control->box.y >= 0);
            CHECK(control->box.x + control->box.w <= WIDTH);
            CHECK(control->box.y + control->box.h <= HEIGHT);
        }
    }

    /* Idle still samples the controller but does not flip either page. */
    scan(0);
    if(argc == 3 && !strcmp(argv[1], "--snapshot"))
    {
        /* Wrap to the last slider to demonstrate automatic scrolling. */
        for(int step = 0; step < 3; ++step)
            tap(PSP_CTRL_LTRIGGER);
        check_focus(level[CHANNELS - 1]);
        FILE* file = fopen(argv[2], "wb");
        CHECK(file);
        fprintf(file, "P6\n%d %d\n255\n", WIDTH, HEIGHT);
        for(int row = 0; row < HEIGHT; ++row)
            for(int col = 0; col < WIDTH; ++col)
            {
                uint32_t pixel = pixels[row][col];
                fputc(pixel & 255, file);
                fputc((pixel >> 8) & 255, file);
                fputc((pixel >> 16) & 255, file);
            }
        CHECK(!ferror(file));
        return fclose(file) != 0;
    }
    for(int index = 0; index < 60; ++index)
        scan(0);
    CHECK(flips == 1);
    scan(PSP_CTRL_CROSS);
    CHECK(playing && flips == 2);
    for(int index = 0; index < 20; ++index)
        scan(PSP_CTRL_CROSS);
    CHECK(playing && flips == 2);
    tick();
    scan(0);
    CHECK(position->value == 36 && spinner->value == 1);
    tap(PSP_CTRL_START);
    CHECK(!playing);

    /* Initial movement is immediate. A held key repeats only after the delay. */
    tap(PSP_CTRL_LTRIGGER);
    tap(PSP_CTRL_LTRIGGER);
    CHECK(current() == position);
    scan(PSP_CTRL_RIGHT);
    CHECK(position->value == 37);
    for(int index = 0; index < 15; ++index)
        scan(PSP_CTRL_RIGHT);
    CHECK(position->value == 37);
    scan(PSP_CTRL_RIGHT);
    CHECK(position->value == 38);
    scan(0);

    /* Check selections and actual keyboard replacement, including a page change. */
    fg_focus(&gui, entry);
    tap(PSP_CTRL_SQUARE | PSP_CTRL_RIGHT);
    CHECK(fg_selection(entry, NULL, NULL) == 1);
    tap(PSP_CTRL_SELECT);
    CHECK(fg_selection(entry, NULL, NULL) == strlen(name));
    tap(PSP_CTRL_CROSS);
    CHECK(typing && keyboard.count == FG_COUNT(keys));
    tap(PSP_CTRL_TRIANGLE);
    tap(PSP_CTRL_CROSS);
    CHECK(!strcmp(name, "Q"));
    tap(PSP_CTRL_CIRCLE);
    CHECK(!typing);

    /* Ensure the overlay is completely restored without a full-frame clear. */
    uint32_t saved[WIDTH];
    memcpy(saved, pixels[10], sizeof(saved));
    fg_damage(&gui, gui.bounds);
    scan(0);
    CHECK(!memcmp(saved, pixels[10], sizeof(saved)));
    tap(PSP_CTRL_RTRIGGER);
    CHECK(current() == editor);
    tap(PSP_CTRL_SELECT);
    tap(PSP_CTRL_CIRCLE);
    CHECK(!notes[0]);
    fg_focus(&gui, level[CHANNELS - 1]);
    scan(0);
    CHECK(mixer->data.view.top > 0);
    test_shoulders();
    test_erase();
    printf("OK: %u simulated pad scans, %u page flips.\n", frames, flips);
    return 0;
}
