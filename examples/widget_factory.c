/* One layout for all desktop hosts and Android. The PSP reflows the same model. */
#include "host.h"

#define FACTORY_WIDTH 580
#define FACTORY_HEIGHT 428
#define WAVE_WIDTH 280
#define WAVE_HEIGHT 53
#include "factory.h"

static FGHost host;
static uint32_t surface[FACTORY_WIDTH * FACTORY_HEIGHT];
static int lastPosition;

static void factory_timer (int active)
{
    host.interval = active ? 100 : 0;
}

static void factory_action (FGControl* action)
{
    changed(action, lastPosition);
    lastPosition = position->value;
}

static void factory_tick (void)
{
    tick();
    lastPosition = position->value;
}

FGHost* fg_application (void)
{
    if(!fg_host_init(&host, &gui, storage, FG_COUNT(storage), FACTORY_WIDTH, FACTORY_HEIGHT, surface))
        return NULL;
    host.title = "FeatherGUI Widget Factory";
    host.action = factory_action;
    host.tick = factory_tick;
    gui.focusRing = 0xFFFFB01CUL;

    /* Free placement for the title and reset link. */
    draw_logo();
    fg_image(&gui, &logo[0][0][0], fg_rect(14, 12, 24, 24));
    fg_add(&gui, FG_LABEL, "FeatherGUI Widget Factory", fg_rect(48, 15, 0, 0));
    fg_icon(&gui, FG_ICON_RESET, 0, fg_rect(484, 17, 0, 0));
    reset = fg_add(&gui, FG_LABEL, " Reset all", fg_rect(502, 15, 68, 18));
    reset->clickable = 1;
    fg_add(&gui, FG_SEPARATOR, NULL, fg_rect(14, 47, 552, 1));

    /* The waveform is a packed RGBA pixbuf, not a custom widget. */
    preview = fg_image(&gui, &wave[0][0][0], fg_rect(22, 78, WAVE_WIDTH, WAVE_HEIGHT));
    position = fg_add(&gui, FG_SLIDER, NULL, fg_rect(22, 139, 232, 20));
    amount = fg_add(&gui, FG_LABEL, "", fg_rect(262, 140, 42, 18));

    fg_pack(&gui, NULL, 22, 167, 130, 4);
    back = fg_icon(&gui, FG_ICON_BACK, 1, FG_PACK(26, 23));
    play = fg_icon(&gui, FG_ICON_PLAY, 1, FG_PACK(26, 23));
    stop = fg_icon(&gui, FG_ICON_STOP, 1, FG_PACK(26, 23));
    next = fg_icon(&gui, FG_ICON_NEXT, 1, FG_PACK(26, 23));
    loop = fg_add(&gui, FG_TOGGLE, "Loop", fg_rect(155, 167, 62, 23));
    mute = fg_add(&gui, FG_CHECK, "Mute", fg_rect(238, 170, 64, 18));

    FGControl* transport[] = { preview, back, mute, loop };
    fg_frame(&gui, "Playback", transport, FG_COUNT(transport));

    /* The list owns no copies of its rows. */
    for(unsigned index = 0; index < FG_COUNT(names); ++index)
        names[index] = presets[index].name;
    list = fg_list(&gui, names, FG_COUNT(names), fg_rect(332, 78, 226, 112));
    fg_frame(&gui, "Presets", &list, 1);

    FGControl* title = fg_add(&gui, FG_LABEL, "Name", fg_rect(22, 234, 0, 0));
    entry = fg_edit(&gui, FG_ENTRY, name, sizeof(name), fg_rect(80, 232, 222, 22));
    fg_add(&gui, FG_LABEL, "Notes", fg_rect(22, 263, 0, 0));
    editor = fg_edit(&gui, FG_TEXTBOX, notes, sizeof(notes), fg_rect(80, 261, 222, 76));
    apply = fg_add(&gui, FG_BUTTON, "Apply", fg_rect(80, 345, 76, 24));
    revert = fg_add(&gui, FG_BUTTON, "Revert", fg_rect(162, 345, 76, 24));
    FGControl* form[] = { title, entry, editor, apply, revert };
    fg_frame(&gui, "Preset editor", form, FG_COUNT(form));

    /* Each successive pair automatically wraps into the next mixer row. */
    mixer = fg_add(&gui, FG_SCROLL, NULL, fg_rect(332, 232, 226, 137));
    fg_frame(&gui, "Mixer", &mixer, 1);
    fg_pack(&gui, mixer, 7, 6, 203, 6);
    for(int index = 0; index < CHANNELS; ++index)
    {
        enabled[index] = fg_add(&gui, FG_CHECK, channels[index], FG_PACK(84, 20));
        level[index] = fg_add(&gui, FG_SLIDER, NULL, FG_PACK(113, 20));
    }

    /* Return to the root canvas for the status strip. */
    fg_pack(&gui, NULL, 0, 0, FACTORY_WIDTH, 0);
    fg_add(&gui, FG_SEPARATOR, NULL, fg_rect(14, 389, 552, 1));
    spinner = fg_add(&gui, FG_SPINNER, NULL, fg_rect(14, 401, 16, 16));
    status = fg_add(&gui, FG_LABEL, "", fg_rect(39, 399, 140, 18));
    fg_add(&gui, FG_LABEL, "Level", fg_rect(184, 399, 0, 0));
    meter = fg_add(&gui, FG_PROGRESS, NULL, fg_rect(232, 402, 106, 12));
    fg_add(&gui, FG_LABEL, "Tab: focus    Arrows: adjust", fg_rect(366, 399, 200, 18));
    restore();
    lastPosition = position->value;
    return &host;
}
