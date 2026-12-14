#include "private.h"

/* Intersect before drawing, not after writing a scanline. */
FGRect gui_intersect (FGRect first, FGRect second)
{
    int left = gui_max(first.x, second.x);
    int top = gui_max(first.y, second.y);
    int right = gui_min(first.x + first.w, second.x + second.w);
    int bottom = gui_min(first.y + first.h, second.y + second.h);

    return fg_rect(left, top, gui_max(0, right - left), gui_max(0, bottom - top));
}

static FGRect gui_union (FGRect first, FGRect second)
{
    int left = gui_min(first.x, second.x);
    int top = gui_min(first.y, second.y);
    int right = gui_max(first.x + first.w, second.x + second.w);
    int bottom = gui_max(first.y + first.h, second.y + second.h);

    return fg_rect(left, top, right - left, bottom - top);
}

static int32_t gui_area (FGRect rect)
{
    return (int32_t)rect.w * rect.h;
}

/* Coalesce only when it costs no more pixels. If storage fills, merge
 * with the cheapest existing region rather than repainting the screen. */
void fg_damage (FGCanvas* gui, FGRect rect)
{
    unsigned index = 0, nearest = 0;
    int32_t best = INT32_MAX;

    rect = gui_intersect(gui->bounds, rect);
    if(!rect.w || !rect.h)
        return;

    while(index < gui->pending)
    {
        FGRect previous = gui->dirty[index];
        FGRect combined = gui_union(previous, rect);
        int32_t extra = gui_area(combined) - gui_area(previous);

        /* The new area was already scheduled. */
        if(!extra)
            return;

        if(extra <= gui_area(rect))
        {
            rect = combined;
            gui->dirty[index] = gui->dirty[--gui->pending];
            index = 0;
            best = INT32_MAX;
            continue;
        }

        if(extra < best)
        {
            best = extra;
            nearest = index;
        }
        ++index;
    }

    if(gui->pending < FG_REGIONS)
        gui->dirty[gui->pending++] = rect;
    else
        gui->dirty[nearest] = gui_union(gui->dirty[nearest], rect);
}

/* Child positions remain in content coordinates, including while scrolled. */
FGRect gui_viewport (const FGControl* control)
{
    FGRect box = control->box;
    int bar = control->data.view.height > box.h - 2 ? GUI_BAR : 0;

    return fg_rect(box.x + 1, box.y + 1, box.w - 2 - bar, box.h - 2);
}

FGRect gui_box (FGCanvas* gui, FGControl* control)
{
    FGRect box = control->box;
    FGControl* parent = gui_at(gui, control->parent);

    if(parent)
    {
        box.x += parent->box.x + 1 - parent->data.view.left;
        box.y += parent->box.y + 1 - parent->data.view.top;
    }
    return box;
}

FGRect gui_visible (FGCanvas* gui, FGControl* control)
{
    FGRect box = gui_box(gui, control);
    FGControl* parent = gui_at(gui, control->parent);

    if(parent)
        box = gui_intersect(box, gui_viewport(parent));
    return gui_intersect(box, gui->bounds);
}

void fg_refresh (FGCanvas* gui, FGControl* control)
{
    if(control)
        fg_damage(gui, gui_visible(gui, control));
}

void gui_local (FGCanvas* gui, FGControl* control, int x, int y, int width, int height)
{
    FGRect box = gui_box(gui, control);
    FGRect part = fg_rect(box.x + x, box.y + y, width, height);

    fg_damage(gui, gui_intersect(gui_visible(gui, control), part));
}

/* A single bounded array doubles as the paint order and tab order. */
int fg_init (FGCanvas* gui, FGControl* storage, unsigned capacity,
                  int width, int height, FGPixel putpixel, void* userdata)
{
    if(!gui || !storage || !putpixel || !capacity || capacity > FG_NONE ||
       width < 1 || height < 1 || width > GUI_EXTENT || height > GUI_EXTENT)
        return 0;

    memset(gui, 0, sizeof(*gui));
    gui->controls = storage;
    gui->capacity = (uint8_t)capacity;
    gui->hot = gui->focus = gui->pressed = FG_NONE;
    gui->bounds = fg_rect(0, 0, width, height);
    gui->background = 0xFFF5F7FAUL;
    gui->ink = 0xFF16263AUL;
    gui->accent = 0xFF134DA5UL;
    gui->putpixel = putpixel;
    gui->userdata = userdata;
    fg_pack(gui, NULL, 0, 0, width, 2);
    fg_damage(gui, gui->bounds);
    return 1;
}

/* Begin a row inside the canvas or a single scrollable viewport. */
void fg_pack (FGCanvas* gui, FGControl* parent, int x, int y, int width, int gap)
{
    if(parent && parent->kind != FG_SCROLL)
        return;

    gui->parent = gui_id(gui, parent);
    gui->nextX = gui->start = gui_clamp(x, GUI_EXTENT);
    gui->nextY = gui_clamp(y, GUI_EXTENT);
    gui->right = gui->start + gui_clamp(width, GUI_EXTENT - gui->start);
    gui->rowHeight = 0;
    gui->gap = gui_clamp(gap, 255);
}

/* Use the tallest sibling, not the most recently added sibling, to wrap. */
static FGControl* gui_insert (FGCanvas* gui, FGKind kind, FGRect box)
{
    FGControl* parent = gui_at(gui, gui->parent);
    FGControl* control;
    int packed = box.w < 0;
    int wrap = 0;

    if(gui->count == gui->capacity || box.w == INT16_MIN || box.h < 1 || box.h > GUI_EXTENT)
        return NULL;

    if(packed)
    {
        box.w = -box.w;
        wrap = gui->rowHeight && box.w > gui->right - gui->nextX;
        box.x = wrap ? gui->start : gui->nextX;
        box.y = gui->nextY + (wrap ? gui->rowHeight + gui->gap : 0);
    }

    /* Reject overflow without consuming a slot or moving the row cursor. */
    if(box.w < 1 || box.w > GUI_EXTENT || box.x < -GUI_EXTENT || box.y < -GUI_EXTENT ||
       box.x > GUI_EXTENT - box.w || box.y > GUI_EXTENT - box.h)
        return NULL;

    if(packed)
    {
        gui->rowHeight = gui_max(wrap ? 0 : gui->rowHeight, box.h);
        gui->nextX = box.x + box.w + gui->gap;
        gui->nextY = box.y;
    }

    control = &gui->controls[gui->count++];
    memset(control, 0, sizeof(*control));
    control->box = box;
    control->kind = (uint8_t)kind;
    control->parent = gui->parent;

    /* Content size is independent of the visible clipped dimensions. */
    if(parent)
    {
        int oldHeight = parent->data.view.height;
        parent->data.view.width = gui_max(parent->data.view.width, box.x + box.w);
        parent->data.view.height = gui_max(oldHeight, box.y + box.h);
        if(parent->data.view.height != oldHeight && parent->data.view.height > parent->box.h - 2)
            fg_refresh(gui, parent);
    }
    fg_refresh(gui, control);
    return control;
}

static FGRect gui_size (FGRect box, int width, int height)
{
    if(!box.w || box.w == -1)
        box.w = box.w ? -width : width;
    if(!box.h)
        box.h = height;
    return box;
}

/* Measure explicit line breaks without a temporary string. */
static int gui_label_size (const char* text, int* width)
{
    int rows = 1;
    *width = gui_max(1, fg_width(text));
    while(rows < GUI_EXTENT / FG_LINE && (text = strchr(text, '\n')) != NULL)
    {
        ++text;
        *width = gui_max(*width, fg_width(text));
        ++rows;
    }
    return rows;
}

FGControl* fg_add (FGCanvas* gui, FGKind kind, const char* caption, FGRect box)
{
    FGControl* control;
    int width = 100, height = 22;

    /* Payload-bearing controls have separate type-checked constructors. */
    if(!caption)
        caption = "";
    switch(kind)
    {
        case FG_LABEL:
            height = gui_label_size(caption, &width) * FG_LINE;
            break;
        case FG_BUTTON:
        case FG_TOGGLE:
            width = fg_width(caption) + 14;
            break;
        case FG_CHECK:
            width = fg_width(caption) + 19;
            height = FG_LINE;
            break;
        case FG_SCROLL:
            if(gui->parent != FG_NONE)
                return NULL;
            height = 74;
            break;
        case FG_SEPARATOR: height = 1; break;
        case FG_PROGRESS: height = 12; break;
        case FG_SLIDER: height = 20; break;
        case FG_SPINNER: width = height = 16; break;
        default: return NULL;
    }

    box = gui_size(box, width, height);
    if(kind == FG_SCROLL && ((box.w > -10 && box.w < 10) || box.h < 12))
        return NULL;

    control = gui_insert(gui, kind, box);
    if(!control)
        return NULL;
    if(kind == FG_LABEL || kind == FG_BUTTON || kind == FG_TOGGLE || kind == FG_CHECK)
        control->data.label.text = caption;
    control->limit = kind == FG_SPINNER ? 7 : 100;
    if(kind == FG_LABEL)
        control->limit = height / FG_LINE;
    control->clickable = kind == FG_BUTTON || kind == FG_TOGGLE || kind == FG_CHECK || kind == FG_SLIDER;
    return control;
}

FGControl* fg_icon (FGCanvas* gui, FGIcon icon, int clickable, FGRect box)
{
    FGControl* control;

    if((unsigned)icon >= FG_ICON_COUNT)
        return NULL;
    control = gui_insert(gui, FG_ICON, gui_size(box, clickable ? 22 : 13, clickable ? 22 : 13));
    if(control)
    {
        control->clickable = !!clickable;
        control->value = icon;
    }
    return control;
}

FGControl* fg_edit (FGCanvas* gui, FGKind kind, char* text, unsigned capacity, FGRect box)
{
    unsigned length = 0;
    FGControl* control;

    /* Bound the initial scan as well as future insertions. */
    if(!text || !capacity || capacity > 1024 || (kind != FG_ENTRY && kind != FG_TEXTBOX))
        return NULL;
    while(length < capacity && text[length])
    {
        if(text[length] == '\n' && kind == FG_ENTRY)
            return NULL;
        ++length;
    }
    if(length == capacity)
        return NULL;

    control = gui_insert(gui, kind, gui_size(box, 120, kind == FG_ENTRY ? 22 : 58));
    if(control)
    {
        control->clickable = 1;
        control->limit = capacity;
        control->data.edit.text = text;
        control->data.edit.length = length;
    }
    return control;
}

FGControl* fg_list (FGCanvas* gui, const char* const* rows, unsigned count, FGRect box)
{
    FGControl* control;

    if(!rows || !count || count > 32767)
        return NULL;
    control = gui_insert(gui, FG_LIST, gui_size(box, 120, 76));
    if(control)
    {
        control->clickable = 1;
        control->limit = count;
        control->data.list.items = rows;
    }
    return control;
}

FGControl* fg_image (FGCanvas* gui, const uint8_t* rgba, FGRect box)
{
    /* Dimensions double as the packed source stride and row count. */
    if(!rgba || !box.w || box.w == INT16_MIN || box.h <= 0)
        return NULL;
#if SIZE_MAX < UINT32_MAX
    if((uint32_t)(box.w < 0 ? -box.w : box.w) * box.h > SIZE_MAX / 4)
        return NULL;
#endif
    FGControl* control = gui_insert(gui, FG_PIXBUF, box);
    if(control)
        control->data.rgba = rgba;
    return control;
}

/* Compute a decoration once. The group array is not retained or reparented. */
FGControl* fg_frame (FGCanvas* gui, const char* title, FGControl* const* group, unsigned count)
{
    if(!group || !count || !group[0])
        return NULL;

    FGRect box = group[0]->box;
    uint8_t parent = group[0]->parent;
    for(unsigned index = 1; index < count; ++index)
    {
        if(!group[index] || group[index]->parent != parent)
            return NULL;
        box = gui_union(box, group[index]->box);
    }

    int top = title && *title ? 21 : 8;
    box = fg_rect(box.x - 8, box.y - top, box.w + 16, box.h + top + 8);
    uint8_t previous = gui->parent;
    gui->parent = parent;
    FGControl* control = gui_insert(gui, FG_FRAME, box);
    gui->parent = previous;
    if(control)
        control->data.label.text = title ? title : "";
    return control;
}

void fg_scroll (FGCanvas* gui, FGControl* view, int left, int top)
{
    if(!view || view->kind != FG_SCROLL)
        return;
    FGRect port = gui_viewport(view);
    left = gui_clamp(left, view->data.view.width - port.w);
    top = gui_clamp(top, view->data.view.height - port.h);
    if(left == view->data.view.left && top == view->data.view.top)
        return;

    view->data.view.left = left;
    view->data.view.top = top;
    gui_local(gui, view, 1, 1, view->box.w - 2, port.h);
}

/* Track and input use exactly the same integer projection. */
FGRect gui_scroll_thumb (FGControl* control, FGRect box)
{
    if(control->kind == FG_LIST)
    {
        int rows = gui_rows(control);
        int track = box.h - 4;
        int grip = gui_max(3, gui_scale(rows, track, control->limit));
        int offset = gui_scale(control->data.list.first, track - grip, (int)control->limit - rows);
        return fg_rect(box.x + box.w - 5, box.y + 2 + offset, 3, grip);
    }

    int height = box.h - 2;
    int range = control->data.view.height - height;
    int grip = gui_max(8, gui_scale(height, height, control->data.view.height));
    int offset = gui_scale(control->data.view.top, height - grip, range);

    return fg_rect(box.x + box.w - GUI_BAR, box.y + 1 + offset, GUI_BAR - 2, grip);
}

static void gui_select (FGCanvas* gui, FGControl* control, int previous)
{
    int first = control->data.list.first;
    int rows = gui_rows(control);
    int selected = control->value;

    /* Only the two changed rows need painting unless the window moved. */
    if(selected >= first && selected < first + rows)
    {
        if(previous >= first && previous < first + rows)
            gui_local(gui, control, 1, 2 + (previous - first) * FG_LINE, control->box.w - 2, FG_LINE);
        gui_local(gui, control, 1, 2 + (selected - first) * FG_LINE, control->box.w - 2, FG_LINE);
        return;
    }
    control->data.list.first = selected < first ? selected : selected - rows + 1;
    fg_refresh(gui, control);
}

int fg_set (FGCanvas* gui, FGControl* control, int value)
{
    if(!control)
        return 0;
    int previous = control->value;
    int limit = control->limit;
    switch(control->kind)
    {
        case FG_LIST: --limit; break;
        case FG_TOGGLE:
        case FG_CHECK: limit = 1; break;
        case FG_ICON: limit = FG_ICON_COUNT - 1; break;
        case FG_SPINNER: limit = 7; break;
        case FG_PROGRESS:
        case FG_SLIDER:
            if(!control->limit || control->limit > INT16_MAX)
                return 0;
            break;
        default: return 0;
    }

    value = gui_clamp(value, limit);
    if(value == previous && control->kind != FG_SLIDER && control->kind != FG_PROGRESS)
    {
        /* Home or End must reveal the selection after a wheel-only scroll. */
        if(control->kind == FG_LIST &&
           (value < control->data.list.first || value >= control->data.list.first + gui_rows(control)))
            gui_select(gui, control, previous);
        return 0;
    }
    control->value = value;

    if(control->kind == FG_SLIDER || control->kind == FG_PROGRESS)
    {
        /* Keep the last pixel position even if the host changes the range.
         * No division is needed when repainting, hovering or focusing. */
        int slider = control->kind == FG_SLIDER;
        int inset = slider ? 0 : 1;
        int grip = slider ? GUI_GRIP : 0;
        int span = gui_max(0, control->box.w - grip - 2 * inset);
        int projected = gui_scale(value, span, limit);
        int start = gui_min(control->data.projected, projected);
        int end = gui_max(control->data.projected, projected);
        control->data.projected = projected;
        if(start != end)
            gui_local(gui, control, inset + start, inset, end - start + grip, control->box.h - 2 * inset);
        return value != previous;
    }
    else if(control->kind == FG_LIST)
        gui_select(gui, control, previous);
    else if(control->kind == FG_CHECK)
        gui_local(gui, control, 0, 0, 15, control->box.h);
    else
        fg_refresh(gui, control);
    return 1;
}

/* Editors copy a replacement into their bounded storage. Other controls
 * borrow the new caption and keep their original layout rectangle. */
int fg_caption (FGCanvas* gui, FGControl* control, const char* caption)
{
    if(!control || !caption)
        return 0;

    if(gui_editor(control))
    {
        unsigned length = 0;
        while(length < control->limit && caption[length])
        {
            if(control->kind == FG_ENTRY && caption[length] == '\n')
                return 0;
            ++length;
        }
        if(length == control->limit)
            return 0;
        if(!control->value && !control->data.edit.cursor && !control->data.edit.top && !control->data.edit.left &&
           !strcmp(control->data.edit.text, caption))
            return 1;
        memmove(control->data.edit.text, caption, length + 1);
        control->data.edit.length = length;
        control->value = 0;
        control->data.edit.cursor = 0;
        control->data.edit.top = control->data.edit.left = 0;
        fg_refresh(gui, control);
        return 1;
    }

    if(control->kind != FG_LABEL && control->kind != FG_CHECK &&
       control->kind != FG_BUTTON && control->kind != FG_TOGGLE && control->kind != FG_FRAME)
        return 0;

    const char* old = control->data.label.text;
    unsigned prefix = 0;
    while(old[prefix] && old[prefix] == caption[prefix])
        ++prefix;
    control->data.label.text = caption;
    if(!old[prefix] && !caption[prefix])
        return 1;

    /* Keep a label's allocated bounds stable. Include overhanging glyph pixels. */
    if(control->kind == FG_LABEL)
    {
        if(control->limit != 1 || strchr(caption, '\n'))
        {
            int width;
            control->limit = gui_label_size(caption, &width);
            fg_refresh(gui, control);
            return 1;
        }

        int start = gui_max(0, gui_width(caption, prefix) - 2);
        int oldWidth = fg_width(old);
        int newWidth = fg_width(caption);
        int end = gui_max(oldWidth, newWidth) + 2;

        /* Equal advances keep a shared suffix at the same pixel position. */
        if(oldWidth == newWidth)
        {
            size_t before = strlen(old), after = strlen(caption);
            while(before > prefix && after > prefix && old[before - 1] == caption[after - 1])
            {
                --before;
                end -= gui_advance((unsigned char)caption[--after]);
            }
        }
        gui_local(gui, control, start, 0, end - start, control->box.h);
    }
    else
        fg_refresh(gui, control);
    return 1;
}
