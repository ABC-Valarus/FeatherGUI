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
        /* Force full composition for a reproducible upper-workload comparison. */
        const int frames = 4000;
        clock_t start = clock();
        for(int frame = 0; frame < frames; ++frame)
        {
            fg_damage(&gui, gui.bounds);
            fg_render(&gui);
        }
        printf("%d full factory renders: %.2f microseconds/frame\n", frames,
               (double)(clock() - start) * 1000000 / CLOCKS_PER_SEC / frames);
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
