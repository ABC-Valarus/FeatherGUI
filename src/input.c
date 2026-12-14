#include "private.h"

unsigned gui_line_start (const char* text, unsigned index)
{
    while(index && text[index - 1] != '\n')
        --index;
    return index;
}

unsigned gui_line_end (const char* text, unsigned index)
{
    while(text[index] && text[index] != '\n')
        ++index;
    return index;
}

int gui_line_number (const char* text, unsigned index)
{
    int row = 0;
    while(index)
        row += text[--index] == '\n';
    return row;
}

/* Return the closest insertion point, including the end of the line. */
static unsigned gui_column (const char* text, unsigned start, int pixels)
{
    while(text[start] && text[start] != '\n')
    {
        int advance = gui_advance((unsigned char)text[start]);
        if(pixels < (advance + 1) / 2)
            break;
        pixels -= advance;
        ++start;
    }
    return start;
}

static int gui_caret_x (FGControl* control)
{
    const char* text = control->data.edit.text;
    unsigned cursor = control->data.edit.cursor;
    unsigned start = gui_line_start(text, cursor);

    return gui_width(text + start, cursor - start);
}

static int gui_caret_row (FGControl* control)
{
    return gui_line_number(control->data.edit.text, control->data.edit.cursor);
}

static void gui_caret_damage (FGCanvas* gui, FGControl* control)
{
    int row = gui_caret_row(control) - control->data.edit.top;
    int left = gui_caret_x(control) - control->data.edit.left;

    if(row >= 0 && row < gui_rows(control) && left >= 0 && left < control->box.w - 4)
        gui_local(gui, control, 4 + left, 3 + row * FG_LINE, 1, FG_LINE - 2);
}

void gui_reveal_cursor (FGCanvas* gui, FGControl* control)
{
    int row = gui_caret_row(control);
    int column = gui_caret_x(control);
    int rows = gui_rows(control);
    int width = gui_max(1, control->box.w - 8);
    int left = control->data.edit.left;
    int top = gui_min(row, control->data.edit.top);

    /* A scrolled edit box retains its origin while the caret is visible. */
    if(column < left)
        left = gui_max(0, column - width / 2);
    else if(column >= left + width)
        left = column - width + 1;
    if(row >= top + rows)
        top = row - rows + 1;
    if(left && column < width)
        left = 0;
    if(left != control->data.edit.left || top != control->data.edit.top)
    {
        control->data.edit.left = left;
        control->data.edit.top = top;
        gui_local(gui, control, 1, 1, control->box.w - 2, control->box.h - 2);
    }
    else
        gui_caret_damage(gui, control);
}

/* Query normalized offsets without losing the selection's direction. */
unsigned fg_selection (const FGControl* control, unsigned* start, unsigned* end)
{
    int valid = control && gui_editor(control);
    int anchor = valid ? control->value : 0;
    int caret = valid ? control->data.edit.cursor : 0;
    unsigned first = gui_min(anchor, caret);
    unsigned last = gui_max(anchor, caret);

    if(start)
        *start = first;
    if(end)
        *end = last;
    return last - first;
}

/* Mark only the visible portion of the changed run on each line. */
static void gui_range_damage (FGCanvas* gui, FGControl* control, unsigned first, unsigned last)
{
    if(first == last)
        return;
    const char* text = control->data.edit.text;
    unsigned start = gui_line_start(text, first);
    int row = gui_line_number(text, first) - control->data.edit.top;
    int rows = gui_rows(control);
    int origin = 4 - control->data.edit.left;

    while(first < last && row < rows)
    {
        unsigned end = gui_line_end(text, first);
        if(row >= 0)
        {
            unsigned stop = last < end ? last : end;
            int left = origin + gui_width(text + start, first - start);
            int right = left + gui_width(text + first, stop - first);
            if(last > end)
                right += gui_advance(' ');
            gui_local(gui, control, left - 2, 2 + row * FG_LINE, right - left + 4, FG_LINE);
        }
        first = start = end + 1;
        ++row;
    }
}

int fg_select (FGCanvas* gui, FGControl* control, int anchor, int caret)
{
    if(!gui || !control || !gui_editor(control))
        return 0;
    anchor = gui_clamp(anchor, control->data.edit.length);
    caret = gui_clamp(caret, control->data.edit.length);
    if(control->value == anchor && (int)control->data.edit.cursor == caret)
        return 1;

    unsigned before, after;
    unsigned first = gui_min(anchor, caret);
    unsigned last = gui_max(anchor, caret);
    fg_selection(control, &before, &after);
    if(gui_id(gui, control) == gui->focus)
        gui_caret_damage(gui, control);

    /* Overlapping ranges need only their changed ends repainted. */
    if(first >= after || last <= before)
    {
        gui_range_damage(gui, control, before, after);
        gui_range_damage(gui, control, first, last);
    }
    else
    {
        gui_range_damage(gui, control, gui_min(before, first), gui_max(before, first));
        gui_range_damage(gui, control, gui_min(after, last), gui_max(after, last));
    }

    control->value = anchor;
    control->data.edit.cursor = caret;
    gui_reveal_cursor(gui, control);
    return 1;
}

int fg_select_all (FGCanvas* gui, FGControl* control)
{
    return fg_select(gui, control, 0, INT16_MAX);
}

int fg_clear_selection (FGCanvas* gui, FGControl* control)
{
    if(!control || !gui_editor(control))
        return 0;
    return fg_select(gui, control, control->data.edit.cursor, control->data.edit.cursor);
}

/* Replace a selection, insert a byte or remove a byte with one bounded move. */
static FGControl* gui_replace (FGCanvas* gui, FGControl* control, unsigned position, int character)
{
    char* text = control->data.edit.text;
    unsigned length = control->data.edit.length;
    unsigned insert = character != 0;
    unsigned first, last;
    unsigned selected = fg_selection(control, &first, &last);
    if(selected)
        position = first;
    unsigned remove = selected ? selected : !insert;
    if(position + remove > length || length - remove + insert >= control->limit)
        return NULL;

    int split = character == '\n' || (remove && memchr(text + position, '\n', remove));
    unsigned start = gui_line_start(text, position);
    int row = gui_line_number(text, position) - control->data.edit.top;
    int left = gui_width(text + start, position - start) - control->data.edit.left;
    int oldEnd = fg_width(text + start);

    gui_caret_damage(gui, control);
    if(insert != remove)
        memmove(text + position + insert, text + position + remove, length - position - remove + 1);
    if(insert)
        text[position] = (char)character;
    control->data.edit.length = length - remove + insert;
    control->data.edit.cursor = position + insert;
    control->value = position + insert;

    /* Only a line split or join moves subsequent rows. */
    if(split)
    {
        int top = 2 + gui_max(0, row) * FG_LINE;
        gui_local(gui, control, 1, top, control->box.w - 2, control->box.h - top);
    }
    else if(row >= 0 && row < gui_rows(control))
    {
        int end = gui_max(oldEnd, fg_width(text + start)) - control->data.edit.left;
        int begin = gui_max(1, left + 2);
        gui_local(gui, control, begin, 2 + row * FG_LINE, end + 7 - begin, FG_LINE);
    }
    gui_reveal_cursor(gui, control);
    return control;
}

FGControl* fg_char (FGCanvas* gui, int character)
{
    FGControl* control = gui_at(gui, gui->focus);
    if(!control || control->disabled || !gui_editor(control))
        return NULL;
    if(character < 32 || character > 126)
    {
        if(character != '\n' || control->kind != FG_TEXTBOX)
            return NULL;
    }
    return gui_replace(gui, control, control->data.edit.cursor, character);
}

static FGControl* gui_edit_key (FGCanvas* gui, FGControl* control, FGKey key, int extend)
{
    const char* text = control->data.edit.text;
    unsigned cursor = control->data.edit.cursor;
    unsigned next = cursor;

    switch(key)
    {
        case FG_LEFT:
            if(!extend && control->value != (int)cursor)
                next = gui_min(control->value, cursor);
            else if(cursor)
                --next;
            break;
        case FG_RIGHT:
            if(!extend && control->value != (int)cursor)
                next = gui_max(control->value, cursor);
            else if(cursor < control->data.edit.length)
                ++next;
            break;
        case FG_HOME: next = gui_line_start(text, cursor); break;
        case FG_END: next = gui_line_end(text, cursor); break;
        case FG_UP:
        case FG_DOWN:
        {
            unsigned start = gui_line_start(text, cursor);
            unsigned end = gui_line_end(text, cursor);
            if(key == FG_UP && start)
                next = gui_column(text, gui_line_start(text, start - 1), gui_caret_x(control));
            else if(key == FG_DOWN && text[end])
                next = gui_column(text, end + 1, gui_caret_x(control));
            else if(control->kind == FG_ENTRY && !extend)
            {
                fg_navigate(gui, key);
                return NULL;
            }
            break;
        }
        case FG_DELETE: return gui_replace(gui, control, cursor, 0);
        case FG_BACKSPACE:
            if(!cursor && !control->value)
                return NULL;
            return gui_replace(gui, control, cursor ? cursor - 1 : 0, 0);
        case FG_ENTER: return control->kind == FG_ENTRY ? control : fg_char(gui, '\n');
        case FG_SPACE: return fg_char(gui, ' ');
        default: return NULL;
    }
    fg_select(gui, control, extend ? control->value : (int)next, next);
    return NULL;
}

void fg_extend (FGCanvas* gui, FGKey direction)
{
    FGControl* control = gui_at(gui, gui->focus);
    if(control && !control->disabled && gui_editor(control) && direction >= FG_LEFT && direction <= FG_END)
        gui_edit_key(gui, control, direction, 1);
}

/* Changing focus on a large field need not redraw its text. */
static void gui_outline_damage (FGCanvas* gui, FGControl* control, int depth)
{
    int width = control->box.w;
    int height = control->box.h;
    gui_local(gui, control, 0, 0, width, depth);
    gui_local(gui, control, 0, height - depth, width, depth);
    gui_local(gui, control, 0, depth, depth, height - 2 * depth);
    gui_local(gui, control, width - depth, depth, depth, height - 2 * depth);
}

/* Hover and focus change just the thumb, check mark or outline where possible. */
static void gui_feedback (FGCanvas* gui, FGControl* control)
{
    if(!control)
        return;

    int width = control->box.w;
    int height = control->box.h;
    switch(control->kind)
    {
        case FG_LABEL:
            gui_local(gui, control, 0, height - 2, width, 1);
            break;
        case FG_SLIDER:
            gui_local(gui, control, control->data.projected, 0, GUI_GRIP, height);
            break;
        case FG_CHECK:
            gui_local(gui, control, 0, 0, 14, height);
            break;
        case FG_ENTRY:
        case FG_TEXTBOX:
        case FG_LIST:
            gui_outline_damage(gui, control, 1);
            break;
        case FG_SCROLL:
            gui_local(gui, control, width - GUI_BAR - 1, 1, GUI_BAR, height - 2);
            break;
        default: fg_refresh(gui, control); break;
    }
}

static void gui_focus_damage (FGCanvas* gui, FGControl* control)
{
    if(!control)
        return;
    if(!gui->focusRing)
        gui_feedback(gui, control);
    else
    {
        gui_outline_damage(gui, control, 2);
        if(control->kind == FG_SLIDER)
            gui_feedback(gui, control);
    }
}

static int gui_focusable (FGCanvas* gui, FGControl* control)
{
    if(!control->clickable || control->disabled)
        return 0;

    /* Tab can reach a scrolled-out item, but not a completely offscreen panel. */
    FGControl* parent = gui_at(gui, control->parent);
    FGRect visible = parent ? gui_intersect(gui->bounds, gui_viewport(parent)) : gui_visible(gui, control);
    return visible.w && visible.h && (!parent || !parent->disabled);
}

void fg_focus (FGCanvas* gui, FGControl* control)
{
    FGControl* previous = gui_at(gui, gui->focus);
    if(control && !gui_focusable(gui, control))
        return;

    if(previous != control)
    {
        gui_focus_damage(gui, previous);
        if(previous && gui_editor(previous))
            gui_caret_damage(gui, previous);
        gui->focus = gui_id(gui, control);
    }
    if(!control)
        return;

    /* Reveal the entire child before damaging its new screen position.
     * This also handles a single tab stop scrolled away by the host. */
    FGControl* parent = gui_at(gui, control->parent);
    if(parent)
    {
        FGRect port = gui_viewport(parent);
        FGRect box = control->box;
        int left = gui_max(parent->data.view.left, box.x + box.w - port.w);
        int top = gui_max(parent->data.view.top, box.y + box.h - port.h);
        fg_scroll(gui, parent, gui_min(left, box.x), gui_min(top, box.y));
    }
    if(previous == control)
        return;
    gui_focus_damage(gui, control);
    if(gui_editor(control))
        gui_reveal_cursor(gui, control);
}

/* No spatial tree to maintain: one bounded scan of contiguous records,
 * with a directional half-plane rejection and a cross-axis penalty. */
void fg_navigate (FGCanvas* gui, FGKey direction)
{
    FGControl* origin = gui_at(gui, gui->focus);
    if(!origin || direction == FG_TAB || direction == FG_BACKTAB)
    {
        int step = direction == FG_BACKTAB ? -1 : 1;
        int index = origin ? gui->focus : (step > 0 ? -1 : gui->count);
        for(unsigned scanned = 0; scanned < gui->count; ++scanned)
        {
            index += step;
            if(index < 0)
                index = gui->count - 1;
            if(index >= gui->count)
                index = 0;
            if(gui_focusable(gui, &gui->controls[index]))
            {
                fg_focus(gui, &gui->controls[index]);
                /* Revisit the selected row on Tab, not on a pointer click. */
                if(gui->controls[index].kind == FG_LIST)
                    fg_set(gui, &gui->controls[index], gui->controls[index].value);
                return;
            }
        }
        return;
    }

    int vertical = direction == FG_UP || direction == FG_DOWN;
    int reverse = direction == FG_LEFT || direction == FG_UP;
    FGRect from = gui_box(gui, origin);
    FGControl* best = NULL;
    int32_t cost = INT32_MAX;
    for(unsigned index = 0; index < gui->count; ++index)
    {
        FGControl* candidate = &gui->controls[index];
        if(candidate == origin || !gui_focusable(gui, candidate))
            continue;

        FGRect to = gui_box(gui, candidate);
        int32_t dx = (int32_t)to.x + to.w / 2 - from.x - from.w / 2;
        int32_t dy = (int32_t)to.y + to.h / 2 - from.y - from.h / 2;
        int32_t along = vertical ? dy : dx;
        int32_t across = vertical ? dx : dy;
        if(reverse)
            along = -along;
        if(along <= 0 || along >= cost)
            continue;
        if(across < 0)
            across = -across;
        int32_t score = along + 3 * across;
        if(score < cost)
        {
            cost = score;
            best = candidate;
        }
    }
    if(best)
        fg_focus(gui, best);
}

static FGControl* gui_activate (FGCanvas* gui, FGControl* control)
{
    if(control->kind == FG_CHECK || control->kind == FG_TOGGLE)
        fg_set(gui, control, !control->value);
    return control;
}

FGControl* fg_key (FGCanvas* gui, FGKey key)
{
    FGControl* control = gui_at(gui, gui->focus);
    if(key == FG_ESCAPE)
    {
        fg_pointer(gui, FG_CANCEL, 0, 0);
        fg_focus(gui, NULL);
        return NULL;
    }
    if(key == FG_TAB || key == FG_BACKTAB || (!control && key >= FG_LEFT && key <= FG_DOWN))
    {
        fg_navigate(gui, key);
        return NULL;
    }
    if(!control || control->disabled)
        return NULL;
    if(gui_editor(control))
        return gui_edit_key(gui, control, key, 0);
    if(key == FG_ENTER || key == FG_SPACE)
        return gui_activate(gui, control);

    if(control->kind == FG_LIST || control->kind == FG_SLIDER)
    {
        int list = control->kind == FG_LIST;
        int page = list ? gui_rows(control) : gui_max(1, control->limit / 10);
        int last = control->limit - list;
        int value = control->value;
        if(key == FG_HOME)
            value = 0;
        else if(key == FG_END)
            value = last;
        else if(key == FG_PAGE_DOWN)
            value = value > last - page ? last : value + page;
        else if(key == FG_PAGE_UP)
            value -= page;
        else if(key == (list ? FG_UP : FG_LEFT))
            --value;
        else if(key == (list ? FG_DOWN : FG_RIGHT))
            value += value < last;
        else
        {
            if(key >= FG_LEFT && key <= FG_DOWN)
                fg_navigate(gui, key);
            return NULL;
        }
        return fg_set(gui, control, value) ? control : NULL;
    }

    if(key >= FG_LEFT && key <= FG_DOWN)
        fg_navigate(gui, key);
    return NULL;
}

/* Hit-test front to back using the same parent clip as the painter. */
static FGControl* gui_hit (FGCanvas* gui, int x, int y)
{
    if(!gui_has(gui->bounds, x, y))
        return NULL;
    for(int index = gui->count - 1; index >= 0; --index)
    {
        FGControl* control = &gui->controls[index];
        if(!control->clickable && control->kind != FG_SCROLL)
            continue;
        FGControl* parent = gui_at(gui, control->parent);
        if(parent && !gui_has(gui_viewport(parent), x, y))
            continue;
        if(gui_has(parent ? gui_box(gui, control) : control->box, x, y))
            return control->disabled || (parent && parent->disabled) ? NULL : control;
    }
    return NULL;
}

static void gui_scroll_drag (FGCanvas* gui, FGControl* view, int y)
{
    FGRect box = gui_box(gui, view);
    FGRect thumb = gui_scroll_thumb(view, box);
    int inset = view->kind == FG_LIST ? 2 : 1;
    int height = box.h - 2 * inset;
    int travel = height - thumb.h;
    int offset = gui_clamp(y - box.y - inset - gui->grab, travel);
    if(travel <= 0 || offset == thumb.y - box.y - inset)
        return;

    if(view->kind == FG_LIST)
    {
        int first = gui_scale(offset, (int)view->limit - gui_rows(view), travel);
        if(first != view->data.list.first)
        {
            view->data.list.first = first;
            fg_refresh(gui, view);
        }
    }
    else
        fg_scroll(gui, view, view->data.view.left, gui_scale(offset, view->data.view.height - height, travel));
}

static FGControl* gui_slide (FGCanvas* gui, FGControl* control, int x)
{
    int span = control->box.w - GUI_GRIP;
    int offset = gui_clamp(x - gui_box(gui, control).x - gui->grab, span);
    /* A click without movement must not quantize a fine-grained value. */
    if(span <= 0 || offset == control->data.projected)
        return NULL;
    int value = gui_scale(offset, control->limit, span);
    return fg_set(gui, control, value) ? control : NULL;
}

int fg_index_at (FGCanvas* gui, FGControl* control, int x, int y)
{
    if(!gui || !control || !gui_editor(control))
        return -1;
    FGRect box = gui_box(gui, control);
    x -= box.x;
    y -= box.y;
    const char* text = control->data.edit.text;
    int row = gui_clamp((y - 2) / FG_LINE, gui_rows(control) - 1);
    if(control->kind == FG_TEXTBOX && y < 0)
        row = -1;
    else if(control->kind == FG_TEXTBOX && y >= box.h)
        row = gui_rows(control);
    row += control->data.edit.top;
    unsigned start = 0;
    while(row-- > 0)
    {
        start = gui_line_end(text, start);
        if(!text[start])
            break;
        ++start;
    }
    return gui_column(text, start, x - 4 + control->data.edit.left);
}

FGControl* fg_pointer (FGCanvas* gui, FGPointer event, int x, int y)
{
    FGControl* hit = event == FG_CANCEL ? NULL : gui_hit(gui, x, y);
    FGControl* held = gui_at(gui, gui->pressed);
    FGControl* hot = gui_at(gui, gui->hot);

    if(hot != hit)
    {
        gui_feedback(gui, hot);
        gui_feedback(gui, hit);
        gui->hot = gui_id(gui, hit);
    }

    /* Cancel releases capture without firing a click, even outside the window. */
    if(event == FG_CANCEL || event == FG_RELEASE)
    {
        gui->pressed = FG_NONE;
        if(held && !gui_editor(held))
            gui_feedback(gui, held);
        if(!held || held->disabled || event == FG_CANCEL)
            return NULL;

        if(gui_editor(held))
        {
            fg_select(gui, held, held->value, fg_index_at(gui, held, x, y));
            return NULL;
        }
        if(held->kind == FG_SLIDER)
            return gui_slide(gui, held, x);
        if(held->kind == FG_SCROLL || held->kind == FG_LIST)
        {
            gui_scroll_drag(gui, held, y);
            return NULL;
        }
        if(hit == held && !gui_editor(held) && held->kind != FG_LIST)
            return gui_activate(gui, held);
        return NULL;
    }

    if(event == FG_MOVE)
    {
        if(held && !held->disabled && gui_editor(held))
            fg_select(gui, held, held->value, fg_index_at(gui, held, x, y));
        if(held && held->kind == FG_SLIDER)
            return gui_slide(gui, held, x);
        if(held && (held->kind == FG_SCROLL || held->kind == FG_LIST))
            gui_scroll_drag(gui, held, y);
        return NULL;
    }

    if(held)
        return NULL;
    if(!hit)
    {
        fg_focus(gui, NULL);
        return NULL;
    }

    FGRect box = gui_box(gui, hit);
    if(hit->kind == FG_SCROLL || (hit->kind == FG_LIST && (int)hit->limit > gui_rows(hit) &&
       x >= box.x + box.w - 6))
    {
        if(hit->kind == FG_LIST)
            fg_focus(gui, hit);
        else if(x < box.x + box.w - GUI_BAR - 1 || hit->data.view.height <= box.h - 2)
            return NULL;
        FGRect thumb = gui_scroll_thumb(hit, box);
        gui->grab = y >= thumb.y && y < thumb.y + thumb.h ? y - thumb.y : thumb.h / 2;
        gui->pressed = gui->hot;
        gui_feedback(gui, hit);
        gui_scroll_drag(gui, hit, y);
        return NULL;
    }

    if(gui_editor(hit))
    {
        int caret = fg_index_at(gui, hit, x, y);
        gui->pressed = gui->hot;
        fg_select(gui, hit, caret, caret);
        fg_focus(gui, hit);
        return NULL;
    }
    fg_focus(gui, hit);
    if(hit->kind == FG_LIST)
    {
        int row = (y - box.y - 2) / FG_LINE;
        int first = hit->data.list.first;
        if(y >= box.y + 2 && row < gui_rows(hit) && row < (int)hit->limit - first &&
           fg_set(gui, hit, first + row))
            return hit;
        return NULL;
    }

    gui->pressed = gui->hot;
    gui_feedback(gui, hit);
    if(hit->kind == FG_SLIDER)
    {
        int left = hit->data.projected;
        int offset = x - box.x - left;
        if(offset >= 0 && offset < GUI_GRIP)
        {
            gui->grab = offset;
            return NULL;
        }
        gui->grab = GUI_GRIP / 2;
        return gui_slide(gui, hit, x);
    }
    return NULL;
}

void fg_wheel (FGCanvas* gui, int x, int y, int lines)
{
    FGControl* control = gui_hit(gui, x, y);
    if(!control || !lines)
        return;

    /* Keep selection independent of the visible list window. */
    if(control->kind == FG_LIST)
    {
        int maximum = (int)control->limit - gui_rows(control);
        int first = control->data.list.first;
        int next = lines > maximum - first ? gui_max(0, maximum) : gui_max(0, first + lines);
        if(next != first)
        {
            control->data.list.first = next;
            fg_refresh(gui, control);
            return;
        }
    }
    if(control->kind == FG_TEXTBOX)
    {
        int maximum = gui_line_number(control->data.edit.text, control->data.edit.length) + 1 - gui_rows(control);
        int top = control->data.edit.top;
        int next = lines > maximum - top ? gui_max(0, maximum) : gui_max(0, top + lines);
        if(next != top)
        {
            control->data.edit.top = next;
            fg_refresh(gui, control);
            return;
        }
    }
    if(control->kind != FG_SCROLL)
        control = gui_at(gui, control->parent);
    if(control)
    {
        int step = gui_max(-512, gui_min(512, lines));
        fg_scroll(gui, control, control->data.view.left, control->data.view.top + step * FG_LINE);
    }
}
