/* Exercise the exact shared layout, commands and pixels without a window. */
#include <stdlib.h>
#include <time.h>
#include "../examples/widget_factory.c"

#define REQUIRE(test) require((test) != 0, #test, __LINE__)

static void require (int passed, const char* expression, int line)
{
    if(!passed)
    {
        fprintf(stderr, "Factory line %d: %s\n", line, expression);
        exit(line);
    }
}

static int snapshot (const char* path)
{
    FILE* file = fopen(path, "wb");
    if(!file)
        return 1;
    fprintf(file, "P6\n%d %d\n255\n", FACTORY_WIDTH, FACTORY_HEIGHT);
    for(unsigned index = 0; index < FG_COUNT(surface); ++index)
    {
        fputc((surface[index] >> 16) & 255, file);
        fputc((surface[index] >> 8) & 255, file);
        fputc(surface[index] & 255, file);
    }
    int failed = ferror(file);
    return fclose(file) || failed;
}

/* Count callbacks in one separate, untimed frame. The timing loop uses
 * the uninstrumented host, not these wrappers. */
static unsigned calls;
static FGPixel hostPixel;
static FGFill hostFill;

static void count_pixel (void* data, int x, int y, FGColor color)
{
    ++calls;
    hostPixel(data, x, y, color);
}

static void count_fill (void* data, int x, int y, int width, int height, FGColor color)
{
    ++calls;
    hostFill(data, x, y, width, height, color);
}

static void draw_line (void* data, int x0, int y0, int x1, int y1, FGColor color)
{
    FGHost* target = data;
    int stride = target->canvas->bounds.w;
    FGColor* first = target->pixels + y0 * stride + x0;
    if(y0 == y1)
    {
        for(int offset = 0; offset <= x1 - x0; ++offset)
            first[offset] = color;
    }
    else
    {
        for(int offset = 0; offset <= y1 - y0; ++offset)
            first[offset * stride] = color;
    }
}

static void count_line (void* data, int x0, int y0, int x1, int y1, FGColor color)
{
    ++calls;
    draw_line(data, x0, y0, x1, y1, color);
}

static void benchmark (const char* label, FGLine line, FGFill fill, FGFill erase)
{
    calls = 0;
    gui.putpixel = count_pixel;
    gui.fill = fill ? count_fill : NULL;
    fg_damage(&gui, gui.bounds);
    fg_render_ex(&gui, line ? count_line : NULL, erase ? count_fill : NULL);

    /* Force full composition for a reproducible upper-workload comparison. */
    gui.putpixel = hostPixel;
    gui.fill = fill;
    const int frames = 1000;
    clock_t start = clock();
    for(int frame = 0; frame < frames; ++frame)
    {
        fg_damage(&gui, gui.bounds);
        fg_render_ex(&gui, line, erase);
    }
    printf("%-18s %u calls/frame, %.2f microseconds/frame\n", label, calls,
           (double)(clock() - start) * 1000000 / CLOCKS_PER_SEC / frames);
}

int main (int argc, char** argv)
{
    REQUIRE(fg_application() != NULL);
    REQUIRE(gui.count < gui.capacity);
    REQUIRE(fg_render(&gui) == 1);
    REQUIRE(fg_render(&gui) == 0);

    if(argc == 3 && !strcmp(argv[1], "--snapshot"))
        return snapshot(argv[2]);

    if(argc == 2 && !strcmp(argv[1], "--bench"))
    {
        hostPixel = gui.putpixel;
        hostFill = gui.fill;
        benchmark("putpixel", NULL, NULL, NULL);
        benchmark("+ line", draw_line, NULL, NULL);
        benchmark("+ fill", NULL, hostFill, NULL);
        benchmark("+ line/fill/erase", draw_line, hostFill, hostFill);
        return 0;
    }

    /* Exercise the host's key translation and selection-to-editor binding. */
    fg_host_key(&host, FG_TAB, 0, 0);
    REQUIRE(gui.focus == reset - storage);
    fg_focus(&gui, list);
    fg_host_key(&host, FG_DOWN, 0, 0);
    REQUIRE(list->value == 1 && !strcmp(name, "Pocket radio"));
    fg_focus(&gui, entry);
    fg_host_key(&host, FG_END, 0, 0);
    fg_host_char(&host, '!', 0);
    REQUIRE(!strcmp(name, "Pocket radio!"));
    fg_host_key(&host, FG_LEFT, 1, 0);
    REQUIRE(fg_selection(entry, NULL, NULL) == 1);
    fg_host_char(&host, 'A', 1);
    REQUIRE(fg_selection(entry, NULL, NULL) == strlen(name));
    fg_host_key(&host, FG_RIGHT, 0, 0);
    REQUIRE(!fg_selection(entry, NULL, NULL));
    fg_focus(&gui, apply);
    fg_host_key(&host, FG_ENTER, 0, 0);
    REQUIRE(!strcmp(names[1], name));

    /* Timed playback must stop mutating state when paused. */
    fg_focus(&gui, play);
    fg_host_char(&host, ' ', 0);
    REQUIRE(playing);
    if(host.tick && host.interval)
        host.tick();
    REQUIRE(position->value == 36 && spinner->value == 1);
    fg_host_char(&host, ' ', 0);
    REQUIRE(!playing);
    fg_render(&gui);
    if(host.tick && host.interval)
        host.tick();
    REQUIRE(!gui.pending && position->value == 36);
    fg_focus(&gui, reset);
    fg_host_key(&host, FG_ENTER, 0, 0);
    REQUIRE(!strcmp(name, defaults[0].name) && position->value == 35);
    return 0;
}
