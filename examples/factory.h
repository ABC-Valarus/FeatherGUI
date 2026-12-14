#ifndef FEATHERGUI_FACTORY_H
#define FEATHERGUI_FACTORY_H

/* Shared state and actions. Each host supplies its own layout, timer and pixels. */
#include <stdio.h>
#include <string.h>
#include "feathergui.h"

static void factory_timer (int active);
static int playing, phase, percentSlot;

#define CHANNELS 8

typedef struct Preset
{
    char name[32];
    char notes[160];
    int levels[CHANNELS];
} Preset;

/* Each preset is editable through a separate form, never inside the list. */
static const Preset defaults[] =
{
    { "Studio monitor", "Balanced mix for near-field\nlistening.\n\nUse Play to preview.", { 72, 56, 83, 68, 51, 42, 64, 34 } },
    { "Pocket radio", "A narrow, midrange-heavy\nradio sound.", { 45, 28, 57, 78, 42, 32, 90, 12 } },
    { "Bass boost", "Bring the rhythm section\nforward.", { 90, 95, 55, 60, 53, 64, 68, 30 } },
    { "Voice clarity", "Emphasize the lead vocal.", { 36, 34, 48, 96, 25, 30, 42, 18 } },
    { "Night mode", "Soft percussion and a\nquiet room.", { 30, 25, 51, 58, 12, 14, 31, 24 } },
    { "Open air", "Wide stereo image.", { 64, 74, 83, 60, 28, 76, 80, 90 } },
    { "Lo-fi tape", "Warm tape playback.", { 67, 55, 31, 53, 42, 25, 21, 43 } },
    { "Acoustic", "Natural room tone.", { 42, 36, 70, 72, 92, 63, 24, 50 } }
};
static const char* const channels[] = { "Drums", "Bass", "Keys", "Vocals", "Guitar", "Strings", "Synth", "Room" };
static Preset presets[FG_COUNT(defaults)];
static const char* names[FG_COUNT(defaults)];
static char name[32], notes[160], percent[2][8];
static uint8_t wave[WAVE_HEIGHT][WAVE_WIDTH][4], logo[24][24][4];

static FGCanvas gui;
static FGControl storage[64];
static FGControl *play, *stop, *back, *next, *loop, *mute, *reset, *position, *amount;
static FGControl *preview, *list, *entry, *editor, *apply, *revert, *spinner, *status, *meter, *mixer;
static FGControl *enabled[CHANNELS], *level[CHANNELS];

static void rgba (uint8_t* pixel, uint32_t color)
{
    pixel[0] = color >> 16;
    pixel[1] = color >> 8;
    pixel[2] = color;
    pixel[3] = 255;
}

/* Original pixel mark and deterministic waveform. No external files. */
static void draw_logo (void)
{
    static const int heights[] = { 6, 12, 18, 8, 14 };
    for(int row = 0; row < 24; ++row)
    {
        for(int column = 0; column < 24; ++column)
        {
            int index = (column - 3) / 4;
            int bar = column >= 3 && column <= 20 && (column - 3) % 4 < 2;
            if(bar)
                bar = row >= 12 - heights[index] / 2 && row < 12 + heights[index] / 2;
            rgba(logo[row][column], bar ? 0xFFFFFF : 0x134DA5);
        }
    }
}

/* Regenerate only columns crossed by the playhead. */
static void draw_wave (int begin, int end)
{
    static const int envelope[] = { 6, 14, 22, 16, 5, 12, 19, 9, 21, 17, 7, 4, 16, 23, 12, 5 };
    int head = position->value * (WAVE_WIDTH - 1) / 100;

    for(int column = begin; column <= end; ++column)
    {
        unsigned sample = (unsigned)(column / 2 + 11 * list->value);
        unsigned noise = (sample * 239u ^ sample * 3943u ^ (sample >> 2)) & 15u;
        int height = envelope[(sample / 9) & 15] * (8 + noise) / 23;
        if(height >= WAVE_HEIGHT / 2)
            height = WAVE_HEIGHT / 2 - 1;
        for(int row = 0; row < WAVE_HEIGHT; ++row)
        {
            int center = WAVE_HEIGHT / 2;
            uint32_t color = column % 28 == 0 || row % 13 == 0 ? 0xDFE7F1 : 0xEDF2F8;
            if(row == center || (!(column & 1) && row >= center - height && row <= center + height))
                color = mute->value ? 0xA7AFBA : column < head ? 0x094FAE : 0x739FCB;
            if(column == head)
                color = 0xEF6D2F;
            rgba(wave[row][column], color);
        }
    }
    fg_damage(&gui, fg_rect(preview->box.x + begin, preview->box.y, end - begin + 1, WAVE_HEIGHT));
}

static int output_level (void)
{
    int sum = 0;
    for(int index = 0; index < CHANNELS; ++index)
        if(enabled[index]->value)
            sum += level[index]->value;
    return mute->value ? 0 : sum / CHANNELS;
}

static void update_position (int previous)
{
    int current = position->value;
    int first = previous < current ? previous : current;
    int last = previous > current ? previous : current;

    /* Keep both borrowed strings valid while computing the changed suffix. */
    percentSlot ^= 1;
    snprintf(percent[percentSlot], sizeof(percent[0]), "%d%%", current);
    fg_caption(&gui, amount, percent[percentSlot]);
    draw_wave(first * (WAVE_WIDTH - 1) / 100, last * (WAVE_WIDTH - 1) / 100);
}

static void set_playing (int active)
{
    if(playing == active)
        return;

    playing = active;
    factory_timer(active);
    fg_set(&gui, play, active ? FG_ICON_PAUSE : FG_ICON_PLAY);
    fg_caption(&gui, status, active ? "Preview running" : "Preview paused");
    fg_set(&gui, meter, output_level());
}

static void load_preset (void)
{
    Preset* preset = &presets[list->value];
    fg_caption(&gui, entry, preset->name);
    fg_caption(&gui, editor, preset->notes);
    for(int index = 0; index < CHANNELS; ++index)
    {
        fg_set(&gui, enabled[index], preset->levels[index] >= 0);
        fg_set(&gui, level[index], preset->levels[index] < 0 ? -1 - preset->levels[index] : preset->levels[index]);
    }
    fg_set(&gui, meter, output_level());
    draw_wave(0, WAVE_WIDTH - 1);
}

static void save_preset (void)
{
    if(!name[0])
    {
        fg_caption(&gui, status, "Name required");
        fg_focus(&gui, entry);
        return;
    }
    Preset* preset = &presets[list->value];
    memcpy(preset->name, name, sizeof(name));
    memcpy(preset->notes, notes, sizeof(notes));
    for(int index = 0; index < CHANNELS; ++index)
        preset->levels[index] = enabled[index]->value ? level[index]->value : -1 - level[index]->value;

    fg_refresh(&gui, list);
    fg_caption(&gui, status, "Preset applied");
}

static void restore (void)
{
    set_playing(0);
    memcpy(presets, defaults, sizeof(defaults));
    fg_set(&gui, loop, 1);
    fg_set(&gui, mute, 0);
    fg_set(&gui, list, 0);
    list->data.list.first = 0;
    fg_refresh(&gui, list);
    fg_scroll(&gui, mixer, 0, 0);
    fg_set(&gui, position, 35);
    update_position(35);
    load_preset();
    phase = 0;
    fg_set(&gui, spinner, 0);
    fg_caption(&gui, status, "Ready");
}

/* Wire actions by identity. No callback or tag is stored in each widget. */
static void changed (FGControl* control, int previous)
{
    if(!control)
        return;
    if(control == reset)
        restore();
    else if(control == play)
        set_playing(!playing);
    else if(control == stop)
    {
        set_playing(0);
        fg_set(&gui, position, 0);
        fg_caption(&gui, status, "Stopped");
    }
    else if(control == back || control == next || control == list || control == revert)
    {
        if(control == back || control == next)
        {
            int count = FG_COUNT(names);
            int selected = (list->value + count + (control == next ? 1 : -1)) % count;
            fg_set(&gui, list, selected);
        }
        load_preset();
        fg_caption(&gui, status, control == revert ? "Changes reverted" : "Preset loaded");
    }
    else if(control == apply || control == entry)
    {
        if(control == apply)
            save_preset();
        else
            fg_caption(&gui, status, "Editing preset");
    }
    else if(control == editor)
        fg_caption(&gui, status, "Editing preset");
    else if(control == mute)
    {
        draw_wave(0, WAVE_WIDTH - 1);
        fg_caption(&gui, status, mute->value ? "Muted" : "Unmuted");
    }
    else if(control == loop)
        fg_caption(&gui, status, loop->value ? "Loop on" : "Loop off");

    if(previous != position->value)
        update_position(previous);
    fg_set(&gui, meter, output_level());
}

static void tick (void)
{
    if(!playing)
        return;
    int previous = position->value;
    if(previous == 100 && !loop->value)
    {
        set_playing(0);
        fg_caption(&gui, status, "Preview ended");
        return;
    }
    phase = (phase + 1) & 7;
    fg_set(&gui, spinner, phase);
    fg_set(&gui, position, previous == 100 ? 0 : previous + 1);
    update_position(previous);
    fg_set(&gui, meter, output_level() * (72 + (phase * 11) % 29) / 100);
}

#endif
