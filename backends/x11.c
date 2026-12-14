/* TrueColor X11 host, including XWayland. No compositor or GL API needed. */
#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "host.h"

static int64_t milliseconds (void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static void key_down (FGHost* host, XKeyEvent* event)
{
    KeySym symbol;
    char bytes[16];
    int count = XLookupString(event, bytes, sizeof(bytes), &symbol, NULL);
    int shortcut = event->state & ControlMask;
    FGKey key;

    switch(symbol)
    {
        case XK_Tab: case XK_ISO_Left_Tab: key = FG_TAB; break;
        case XK_Left: key = FG_LEFT; break;
        case XK_Right: key = FG_RIGHT; break;
        case XK_Up: key = FG_UP; break;
        case XK_Down: key = FG_DOWN; break;
        case XK_Home: key = FG_HOME; break;
        case XK_End: key = FG_END; break;
        case XK_Page_Up: key = FG_PAGE_UP; break;
        case XK_Page_Down: key = FG_PAGE_DOWN; break;
        case XK_Return: case XK_KP_Enter: key = FG_ENTER; break;
        case XK_BackSpace: key = FG_BACKSPACE; break;
        case XK_Delete: key = FG_DELETE; break;
        case XK_Escape: key = FG_ESCAPE; break;
        default:
            if(shortcut && (symbol == XK_a || symbol == XK_A))
                fg_host_char(host, 'a', 1);
            else if(count == 1 && !(event->state & Mod1Mask))
                fg_host_char(host, (unsigned char)bytes[0], shortcut);
            return;
    }
    fg_host_key(host, key, event->state & ShiftMask, shortcut);
}

static void dispatch (FGHost* host, XEvent* event)
{
    switch(event->type)
    {
        case KeyPress: key_down(host, &event->xkey); break;
        case FocusOut: fg_host_cancel(host); break;
        case LeaveNotify:
            if(!(event->xcrossing.state & Button1Mask))
                fg_host_pointer(host, FG_MOVE, -1, -1);
            break;
        case MotionNotify:
            fg_host_pointer(host, FG_MOVE, event->xmotion.x, event->xmotion.y);
            break;
        case ButtonPress:
        case ButtonRelease:
        {
            XButtonEvent* button = &event->xbutton;
            if(button->button == Button1)
                fg_host_pointer(host, event->type == ButtonPress ? FG_PRESS : FG_RELEASE, button->x, button->y);
            else if(event->type == ButtonPress && (button->button == Button4 || button->button == Button5))
                fg_wheel(host->canvas, button->x, button->y, button->button == Button4 ? -2 : 2);
            break;
        }
    }
}

/* Test the actual server transfer without mapping a window on the desktop. */
static int check_transfer (Display* display, Window window, GC gc, XImage* image, FGHost* host)
{
    if(image->width < 74 || image->height < 48)
        return 1;
    fg_render(host->canvas);
    Pixmap target = XCreatePixmap(display, window, 64, 40, image->depth);
    XPutImage(display, target, gc, image, 10, 8, 0, 0, 64, 40);
    XImage* copy = XGetImage(display, target, 0, 0, 64, 40, AllPlanes, ZPixmap);
    int failed = !copy;
    if(copy)
    {
        for(int row = 0; row < 40; ++row)
            for(int col = 0; col < 64; ++col)
                if(XGetPixel(copy, col, row) != (XGetPixel(image, col + 10, row + 8) & 0xFFFFFF))
                    failed = 1;
        XDestroyImage(copy);
    }
    XFreePixmap(display, target);
    XEvent event = { 0 };
    event.xkey.type = KeyPress;
    event.xkey.display = display;
    event.xkey.keycode = XKeysymToKeycode(display, XK_Tab);
    dispatch(host, &event);
    return failed || host->canvas->focus == FG_NONE;
}

int main (int argc, char** argv)
{
    FGHost* host = fg_application();
    Display* display = XOpenDisplay(NULL);
    if(!host || !display)
    {
        fputs("FeatherGUI needs an X11 display. Check DISPLAY.\n", stderr);
        return 1;
    }

    int screen = DefaultScreen(display);
    int depth = DefaultDepth(display, screen);
    Visual* visual = DefaultVisual(display, screen);
    FGCanvas* canvas = host->canvas;
    int width = canvas->bounds.w;
    int height = canvas->bounds.h;
    XImage* image = XCreateImage(display, visual, depth, ZPixmap, 0, (char*)host->pixels,
                                 width, height, 32, width * 4);
    if(!image || image->bits_per_pixel != 32 || depth != 24 ||
       image->red_mask != 0xFF0000 || image->green_mask != 0x00FF00 || image->blue_mask != 0x0000FF)
    {
        fputs("Use a 24-bit TrueColor X11 display with 32-bit storage.\n", stderr);
        return 1;
    }
    uint16_t endian = 1;
    image->byte_order = *(uint8_t*)&endian ? LSBFirst : MSBFirst;

    Window window = XCreateSimpleWindow(display, RootWindow(display, screen), 0, 0, width, height, 0, 0, 0);
    GC gc = DefaultGC(display, screen);
    XSizeHints hints = { 0 };
    hints.flags = PMinSize | PMaxSize;
    hints.min_width = hints.max_width = width;
    hints.min_height = hints.max_height = height;
    XSetWMNormalHints(display, window, &hints);
    XStoreName(display, window, host->title);
    XSelectInput(display, window, ExposureMask | KeyPressMask | ButtonPressMask | ButtonReleaseMask |
                 LeaveWindowMask | PointerMotionMask | FocusChangeMask | StructureNotifyMask);
    Atom close = XInternAtom(display, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(display, window, &close, 1);

    int test = argc == 2 && !strcmp(argv[1], "--test");
    int result = 0;
    if(test)
        result = check_transfer(display, window, gc, image, host);
    else
        XMapWindow(display, window);

    int visible = 0;
    int64_t deadline = 0;
    struct pollfd input = { ConnectionNumber(display), POLLIN, 0 };
    while(!test)
    {
        /* Bound each batch so a stream of motion events cannot starve the timer. */
        for(int batch = 0; batch < 64 && XPending(display); ++batch)
        {
            XEvent event;
            XNextEvent(display, &event);
            if(event.type == ClientMessage && (Atom)event.xclient.data.l[0] == close)
                goto done;
            if(event.type == Expose)
            {
                XExposeEvent* area = &event.xexpose;
                XPutImage(display, window, gc, image, area->x, area->y, area->x, area->y, area->width, area->height);
            }
            else if(event.type == MapNotify || event.type == UnmapNotify)
                visible = event.type == MapNotify;
            else
                dispatch(host, &event);
        }

        int64_t now = milliseconds();
        if(visible && host->interval && host->tick && deadline && now >= deadline)
        {
            host->tick();
            deadline = 0;
        }
        if(!visible || !host->interval || !host->tick)
            deadline = 0;
        else if(!deadline)
            deadline = now + host->interval;

        unsigned count = visible ? fg_render(canvas) : 0;
        for(unsigned index = 0; index < count; ++index)
        {
            FGRect box = canvas->dirty[index];
            XPutImage(display, window, gc, image, box.x, box.y, box.x, box.y, box.w, box.h);
        }
        XFlush(display);
        if(XPending(display))
            continue;

        /* Sleep indefinitely when there is no animation. */
        int64_t wait = deadline - milliseconds();
        if(poll(&input, 1, !deadline ? -1 : wait > 0 ? (int)wait : 0) < 0 && errno != EINTR)
        {
            result = 1;
            break;
        }
    }
done:
    image->data = NULL;
    XDestroyImage(image);
    XDestroyWindow(display, window);
    XCloseDisplay(display);
    return result;
}
