#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "feathergui.h"

#define WIDTH 224
#define HEIGHT 184
#define BOX fg_rect
#define CHECK(condition) check((condition) != 0, #condition, __LINE__)

static FGCanvas gui;
static FGControl controls[48];
static FGColor pixels[HEIGHT][WIDTH], actual[HEIGHT][WIDTH];
static unsigned writes, iteration, seed = 411;
static unsigned lines, fills, erases, singles;
static const char* const rows[] = { "One", "Two", "Three", "Four", "Five", "Six", "Seven" };

static void check (int pass, const char* expression, int line)
{
    if(!pass)
    {
        fprintf(stderr, "line %d, iteration %u: %s\n", line, iteration, expression);
        exit(1);
    }
}

static void pixel (void* data, int x, int y, FGColor color)
{
    (void)data;
    CHECK(x >= 0 && x < WIDTH && y >= 0 && y < HEIGHT);
    pixels[y][x] = color;
    ++singles;
    ++writes;
}

static FGColor readback (void* data, int x, int y)
{
    (void)data;
    CHECK(x >= 0 && x < WIDTH && y >= 0 && y < HEIGHT);
    return pixels[y][x];
}

static void solid (int x, int y, int width, int height, FGColor color)
{
    CHECK(width > 0 && height > 0 && x >= 0 && y >= 0 && x + width <= WIDTH && y + height <= HEIGHT);
    for(int row = y; row < y + height; ++row)
        for(int column = x; column < x + width; ++column)
            pixels[row][column] = color;
    writes += width * height;
}

static void fill (void* data, int x, int y, int width, int height, FGColor color)
{
    CHECK(data == gui.userdata);
    ++fills;
    solid(x, y, width, height, color);
}

static void line (void* data, int x0, int y0, int x1, int y1, FGColor color)
{
    CHECK(data == gui.userdata);
    CHECK((x0 == x1 && y1 > y0) || (y0 == y1 && x1 > x0));
    ++lines;
    solid(x0, y0, x1 - x0 + 1, y1 - y0 + 1, color);
}

static void erase (void* data, int x, int y, int width, int height, FGColor color)
{
    CHECK(data == gui.userdata && color == gui.background);
    ++erases;
    solid(x, y, width, height, color);
}

static void init (void)
{
    CHECK(fg_init(&gui, controls, FG_COUNT(controls), WIDTH, HEIGHT, pixel, &gui));
    gui.readpixel = readback;
}

/* All eight callback combinations must cover exactly the same dirty pixels. */
static void test_primitives (void)
{
    for(unsigned mode = 0; mode < 8; ++mode)
    {
        init();
        FGLine draw = mode & 1 ? line : NULL;
        gui.fill = mode & 2 ? fill : NULL;
        FGFill clear = mode & 4 ? erase : NULL;
        gui.background = 0xFF123456UL;
        CHECK(fg_render_ex(&gui, draw, clear) == 1);
        memset(pixels, 0, sizeof(pixels));
        writes = lines = fills = erases = singles = 0;
        fg_damage(&gui, BOX(-10, HEIGHT - 9, 110, 30));
        CHECK(fg_render_ex(&gui, draw, clear) == 1 && writes == 900);
        CHECK(fg_render_ex(&gui, draw, clear) == 0 && writes == 900);
        CHECK(erases == (clear ? 1u : 0u));
        CHECK(fills == (!clear && gui.fill ? 1u : 0u));
        CHECK(lines == (!clear && !gui.fill && draw ? 9u : 0u));
        CHECK(singles == (!mode ? 900u : 0u));
        for(int row = 0; row < HEIGHT; ++row)
            for(int col = 0; col < WIDTH; ++col)
                CHECK(pixels[row][col] == (row >= HEIGHT - 9 && col < 100 ? gui.background : 0));
    }

    /* A tall clear uses the short axis for the loop. Optional callbacks
     * must never persist into the next call through the old API. */
    gui.fill = NULL;
    writes = lines = fills = erases = singles = 0;
    fg_damage(&gui, BOX(5, 6, 3, 110));
    CHECK(fg_render_ex(&gui, line, NULL) == 1 && lines == 3 && writes == 330);
    fg_damage(&gui, BOX(5, 6, 3, 110));
    CHECK(fg_render(&gui) == 1 && singles == 330 && lines == 3);

    /* With all hooks supplied, prefer lines for rules and contiguous icon
     * ink. Clip a nine-pixel minus to four pixels, then to a single dot. */
    gui.fill = fill;
    CHECK(fg_icon(&gui, FG_ICON_MINUS, 0, BOX(10, 10, 11, 11)));
    fg_render(&gui);
    writes = lines = fills = erases = singles = 0;
    fg_damage(&gui, BOX(13, 15, 4, 1));
    fg_render_ex(&gui, line, erase);
    CHECK(erases == 1 && lines == 1 && !fills && !singles && writes == 8);
    fg_damage(&gui, BOX(12, 15, 1, 1));
    fg_render_ex(&gui, line, erase);
    CHECK(erases == 2 && lines == 1 && !fills && singles == 1 && writes == 10);

    /* A fully covering progress bar skips erase, even for a one-column update. */
    FGControl* bar = fg_add(&gui, FG_PROGRESS, NULL, BOX(4, 30, 102, 12));
    CHECK(bar);
    writes = lines = fills = erases = singles = 0;
    fg_render_ex(&gui, line, erase);
    CHECK(!erases && lines == 4 && fills == 1 && !singles);
    CHECK(fg_set(&gui, bar, 1));
    writes = lines = 0;
    fg_render_ex(&gui, line, erase);
    CHECK(!erases && lines == 1 && writes == 10);
    writes = 0;
}

/* Repaint a clean target with putpixel alone after every incremental frame. */
static void compare (void)
{
    /* Rotate through every independent acceleration path during the stress test. */
    gui.fill = iteration & 1 ? NULL : fill;
    fg_render_ex(&gui, iteration & 2 ? line : NULL, iteration & 4 ? erase : NULL);
    memcpy(actual, pixels, sizeof(actual));
    memset(pixels, 0, sizeof(pixels));
    gui.fill = NULL;
    fg_damage(&gui, gui.bounds);
    CHECK(fg_render(&gui) == 1);
    if(memcmp(actual, pixels, sizeof(actual)))
    {
        for(int row = 0; row < HEIGHT; ++row)
            for(int column = 0; column < WIDTH; ++column)
                if(actual[row][column] != pixels[row][column])
                {
                    fprintf(stderr, "Mismatch at %d,%d: %08lx vs %08lx\n", column, row,
                            (unsigned long)actual[row][column], (unsigned long)pixels[row][column]);
                    CHECK(0);
                }
    }
    writes = 0;
    CHECK(fg_render(&gui) == 0 && !writes);
}

static void test_storage (void)
{
    CHECK(!fg_init(&gui, controls, 256, WIDTH, HEIGHT, pixel, NULL));
    CHECK(!fg_init(&gui, controls, 1, WIDTH, HEIGHT, NULL, NULL));
    CHECK(fg_init(&gui, controls, 1, WIDTH, HEIGHT, pixel, NULL));
    char invalid[] = { 'x', 'y' };
    CHECK(!fg_edit(&gui, FG_ENTRY, invalid, 2, FG_AUTO));
    CHECK(!fg_icon(&gui, FG_ICON_COUNT, 0, FG_AUTO));
    CHECK(!fg_list(&gui, NULL, 0, FG_AUTO));
    CHECK(!fg_image(&gui, NULL, FG_AUTO));
    CHECK(fg_add(&gui, FG_BUTTON, "OK", FG_AUTO));
    CHECK(!fg_add(&gui, FG_LABEL, "Extra", FG_AUTO));
    CHECK(gui.count == 1);

    /* Wrap beneath the tallest sibling, not the last one. */
    init();
    fg_pack(&gui, NULL, 4, 5, 65, 3);
    FGControl* first = fg_add(&gui, FG_BUTTON, "A", FG_PACK(30, 30));
    FGControl* second = fg_add(&gui, FG_BUTTON, "B", FG_PACK(30, 18));
    FGControl* third = fg_add(&gui, FG_BUTTON, "C", FG_PACK(30, 18));
    CHECK(second->box.x == 37 && third->box.x == 4 && third->box.y == 38);
    FGControl* group[] = { first, second, third };
    FGControl* frame = fg_frame(&gui, "Section", group, 3);
    CHECK(frame && frame->box.x == -4 && frame->box.w == 79 && first->parent == FG_NONE);

    fg_navigate(&gui, FG_TAB);
    CHECK(gui.focus == 0);
    fg_navigate(&gui, FG_RIGHT);
    CHECK(gui.focus == 1);
    fg_navigate(&gui, FG_BACKTAB);
    CHECK(gui.focus == 0);
    fg_navigate(&gui, FG_DOWN);
    CHECK(gui.focus == 2);
    fg_navigate(&gui, FG_TAB);
    CHECK(gui.focus == 0);
    compare();

    /* The menu may exceed the damage queue without losing a region. */
    for(int index = 0; index < 28; ++index)
    {
        int left = index * 7;
        pixels[80][left] = 0;
        fg_damage(&gui, BOX(left, 80, 1, 1));
    }
    CHECK(gui.pending <= FG_REGIONS);
    compare();
}

static void test_damage (void)
{
    init();
    FGControl* bar = fg_add(&gui, FG_PROGRESS, NULL, BOX(5, 5, 102, 12));
    FGControl* slider = fg_add(&gui, FG_SLIDER, NULL, BOX(5, 21, 112, 20));
    FGControl* label = fg_add(&gui, FG_LABEL, "Level: 001", BOX(5, 46, 120, 18));
    FGControl* toggle = fg_add(&gui, FG_TOGGLE, "Overlap", BOX(7, 72, 84, 22));
    FGControl* overlay = fg_add(&gui, FG_BUTTON, "Front", BOX(40, 78, 65, 22));
    uint8_t sample[] = { 255, 0, 0, 255, 10, 20, 30, 0, 0, 255, 0, 128 };
    CHECK(fg_image(&gui, sample, BOX(6, 120, 3, 1)));
    compare();
    CHECK(pixels[120][6] == 0xFFFF0000UL && pixels[120][7] == gui.background && pixels[120][8] == 0xFF7AFB7DUL);
    CHECK(!fg_set(&gui, bar, 0) && !gui.pending);
    CHECK(fg_set(&gui, bar, 1));
    CHECK(fg_render(&gui) == 1 && writes == 10);
    writes = 0;
    CHECK(fg_set(&gui, slider, 1));
    CHECK(gui.pending == 1 && gui.dirty[0].w == 13 && gui.dirty[0].h == 20);
    compare();
    fg_caption(&gui, label, "Level: 002");
    CHECK(gui.pending == 1 && gui.dirty[0].w < 20);
    compare();
    fg_caption(&gui, label, "Low");
    compare();

    fg_set(&gui, toggle, 1);
    compare();
    fg_pointer(&gui, FG_PRESS, 49, 80);
    CHECK(fg_pointer(&gui, FG_RELEASE, 49, 80) == overlay);
    fg_pointer(&gui, FG_PRESS, 12, 80);
    CHECK(!fg_pointer(&gui, FG_RELEASE, -1, -1) && toggle->value);
    fg_pointer(&gui, FG_PRESS, 8, 24);
    fg_pointer(&gui, FG_MOVE, WIDTH + 8, -20);
    CHECK(slider->value == 100);
    fg_pointer(&gui, FG_CANCEL, 0, 0);
    CHECK(gui.pressed == FG_NONE);
    compare();

    /* A high-resolution slider must not change when grabbing its thumb. */
    slider->limit = 1000;
    fg_set(&gui, slider, 513);
    fg_pointer(&gui, FG_PRESS, 59, 30);
    fg_pointer(&gui, FG_RELEASE, 59, 30);
    CHECK(slider->value == 513);
    compare();

    FGControl* multi = fg_add(&gui, FG_LABEL, "One\nTwo", BOX(10, 124, 80, 0));
    CHECK(multi && multi->box.h == 36);
    multi->data.label.foreground = 0xFF00FF00UL;
    multi->data.label.background = 0xFF000000UL;
    compare();
    CHECK(fg_caption(&gui, multi, "Short"));
    compare();
    CHECK(fg_caption(&gui, multi, "Shirt"));
    compare();
}

static void test_edits (void)
{
    init();
    char name[5] = "abc";
    char notes[48] = "a\nb";
    FGControl* entry = fg_edit(&gui, FG_ENTRY, name, sizeof(name), BOX(2, 2, 50, 22));
    FGControl* editor = fg_edit(&gui, FG_TEXTBOX, notes, sizeof(notes), BOX(2, 30, 80, 40));
    CHECK(entry && editor);
    CHECK(!fg_caption(&gui, entry, "12345") && !strcmp(name, "abc"));
    CHECK(!fg_caption(&gui, entry, "a\nb") && !strcmp(name, "abc"));
    fg_focus(&gui, entry);
    fg_key(&gui, FG_END);
    CHECK(fg_char(&gui, 'd') && !fg_char(&gui, 'e'));
    CHECK(!fg_char(&gui, '\n') && !strcmp(name, "abcd"));
    compare();
    fg_key(&gui, FG_HOME);
    fg_key(&gui, FG_DELETE);
    CHECK(!strcmp(name, "bcd"));
    fg_key(&gui, FG_TAB);
    fg_key(&gui, FG_END);
    fg_key(&gui, FG_ENTER);
    CHECK(!strcmp(notes, "a\n\nb"));
    compare();
    fg_key(&gui, FG_BACKSPACE);
    CHECK(!strcmp(notes, "a\nb"));
    fg_key(&gui, FG_DOWN);
    fg_key(&gui, FG_END);
    fg_key(&gui, FG_ENTER);
    CHECK(editor->data.edit.top == 1);
    compare();

    /* Reveal a fully clipped child through focus, and hit only its visible pixels. */
    FGControl* view = fg_add(&gui, FG_SCROLL, NULL, BOX(64, 86, 93, 52));
    fg_pack(&gui, view, 0, 0, 80, 2);
    FGControl* hidden = fg_add(&gui, FG_CHECK, "Inside", BOX(0, 70, 80, 18));
    fg_pointer(&gui, FG_PRESS, 70, 160);
    CHECK(!fg_pointer(&gui, FG_RELEASE, 70, 160));
    fg_focus(&gui, hidden);
    CHECK(view->data.view.top == 38);
    fg_pointer(&gui, FG_PRESS, 70, 125);
    CHECK(fg_pointer(&gui, FG_RELEASE, 70, 125) == hidden && hidden->value);
    compare();
    fg_wheel(&gui, 70, 125, -10);
    CHECK(view->data.view.top == 0);
    compare();
    fg_focus(&gui, hidden);
    CHECK(view->data.view.top == 38);
    compare();
}

static void test_selection (void)
{
    init();
    char name[6] = "abcde";
    char notes[64] = "one\n\ntwo\nthree";
    FGControl* entry = fg_edit(&gui, FG_ENTRY, name, sizeof(name), BOX(2, 2, 112, 22));
    FGControl* editor = fg_edit(&gui, FG_TEXTBOX, notes, sizeof(notes), BOX(2, 30, 116, 76));
    unsigned first, last;

    /* A reverse selection in a full buffer can still be replaced. */
    fg_focus(&gui, entry);
    compare();
    CHECK(fg_select(&gui, entry, 4, 1));
    CHECK(fg_selection(entry, &first, &last) == 3 && first == 1 && last == 4);
    CHECK(gui.pending && gui.dirty[0].w < entry->box.w);
    compare();
    CHECK(pixels[4][7 + fg_width("a")] == gui.accent);
    CHECK(fg_select(&gui, entry, 4, 1) && !gui.pending);
    CHECK(fg_char(&gui, 'X') == entry && !strcmp(name, "aXe"));
    CHECK(!fg_selection(entry, &first, &last) && first == 2 && last == 2);
    compare();

    /* The pointer and the programmatic route use the same insertion points. */
    int right = 6 + fg_width(name);
    CHECK(fg_index_at(&gui, entry, right, 8) == 3);
    fg_pointer(&gui, FG_PRESS, right, 8);
    fg_pointer(&gui, FG_MOVE, 6, 8);
    fg_pointer(&gui, FG_RELEASE, 6, 8);
    CHECK(fg_selection(entry, NULL, NULL) == 3);
    compare();
    CHECK(fg_key(&gui, FG_BACKSPACE) == entry && !name[0]);
    compare();

    /* Highlight newlines and an empty middle line, then join the endpoints. */
    CHECK(fg_select(&gui, editor, 1, 7));
    CHECK(gui.focus == 0);
    compare();
    CHECK(pixels[50][7] == gui.accent);
    fg_focus(&gui, editor);
    fg_extend(&gui, FG_RIGHT);
    CHECK(fg_selection(editor, &first, &last) == 7 && first == 1 && last == 8);
    compare();
    fg_key(&gui, FG_DELETE);
    CHECK(!strcmp(notes, "o\nthree"));
    compare();
    CHECK(fg_select(&gui, editor, 100, -1) && fg_selection(editor, NULL, NULL) == 7);
    compare();
    CHECK(fg_clear_selection(&gui, editor) && !fg_selection(editor, NULL, NULL));
    compare();
    CHECK(fg_select_all(&gui, editor));
    CHECK(fg_key(&gui, FG_ENTER) == editor && !strcmp(notes, "\n"));
    compare();
    CHECK(fg_select_all(&gui, editor) && fg_caption(&gui, editor, "reset"));
    CHECK(!fg_selection(editor, NULL, NULL));
    compare();
}

/* Repeatable interaction stress: each result must equal a fresh full image. */
static unsigned random_value (unsigned limit)
{
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 8) % limit;
}

static void test_interactions (FGColor ring)
{
    init();
    gui.focusRing = ring;
    seed = 411;
    char text[96] = "Alpha\nBeta\nGamma";
    FGControl* slider = fg_add(&gui, FG_SLIDER, NULL, BOX(-6, 3, 93, 20));
    FGControl* list = fg_list(&gui, rows, FG_COUNT(rows), BOX(4, 26, 86, 58));
    FGControl* editor = fg_edit(&gui, FG_TEXTBOX, text, sizeof(text), BOX(97, 3, 93, 58));
    FGControl* spinner = fg_add(&gui, FG_SPINNER, NULL, BOX(196, 4, 16, 16));
    FGControl* icon = fg_icon(&gui, FG_ICON_PLAY, 1, BOX(190, 35, 29, 22));
    FGControl* label = fg_add(&gui, FG_LABEL, "Example", BOX(105, 66, 94, 18));
    label->clickable = 1;
    FGControl* view = fg_add(&gui, FG_SCROLL, NULL, BOX(8, 88, 206, 90));
    fg_pack(&gui, view, 1, 1, 184, 3);
    for(int index = 0; index < 14; ++index)
        CHECK(fg_add(&gui, index & 1 ? FG_CHECK : FG_TOGGLE, "Option", FG_PACK(86, 21)));
    compare();

    /* Drag the list thumb to the end without selecting a different row. */
    fg_pointer(&gui, FG_PRESS, 86, 30);
    fg_pointer(&gui, FG_MOVE, 86, 100);
    fg_pointer(&gui, FG_RELEASE, 86, 100);
    CHECK(list->data.list.first == 4 && list->value == 0);
    compare();
    fg_key(&gui, FG_HOME);
    CHECK(list->data.list.first == 0 && list->value == 0);
    compare();

    for(iteration = 0; iteration < 2000; ++iteration)
    {
        int x = (int)random_value(WIDTH + 16) - 8;
        int y = (int)random_value(HEIGHT + 16) - 8;
        switch(random_value(20))
        {
            case 0: fg_set(&gui, slider, random_value(101)); break;
            case 1: fg_set(&gui, list, random_value(7)); break;
            case 2: fg_set(&gui, spinner, random_value(8)); break;
            case 3: fg_set(&gui, icon, random_value(FG_ICON_COUNT)); break;
            case 4: fg_wheel(&gui, x, y, random_value(2) ? 2 : -2); break;
            case 5: fg_scroll(&gui, view, 0, y); break;
            case 6: fg_pointer(&gui, FG_PRESS, x, y); break;
            case 7: fg_pointer(&gui, FG_MOVE, x, y); break;
            case 8: fg_pointer(&gui, FG_RELEASE, x, y); break;
            case 9: fg_navigate(&gui, (FGKey)random_value(6)); break;
            case 10: fg_key(&gui, (FGKey)random_value(15)); break;
            case 11: fg_focus(&gui, editor); break;
            case 12: fg_caption(&gui, label, random_value(2) ? "Example" : "Extra"); break;
            case 13: fg_key(&gui, random_value(2) ? FG_BACKSPACE : FG_ENTER); break;
            case 14: fg_select(&gui, editor, random_value(16), random_value(16)); break;
            case 15: fg_extend(&gui, (FGKey)(FG_LEFT + random_value(6))); break;
            case 16: fg_clear_selection(&gui, editor); break;
            default: fg_char(&gui, 32 + random_value(95)); break;
        }
        compare();
    }
}

int main (void)
{
    test_storage();
    test_primitives();
    test_damage();
    test_edits();
    test_selection();
    test_interactions(0);
    test_interactions(0xFFFFB01CUL);
    printf("OK: %u redraw comparisons per focus style, control=%zu bytes, canvas=%zu bytes.\n",
           iteration, sizeof(FGControl), sizeof(FGCanvas));
    return 0;
}
