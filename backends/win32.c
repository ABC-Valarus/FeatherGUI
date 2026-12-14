/* Native Win32 input, retained software drawing and partial GDI transfers. */
#include <windows.h>
#include <windowsx.h>
#include <string.h>
#include "host.h"

#define TICK 1
static FGHost* host;
static unsigned interval;
static int wheelRemainder;

/* Invalidate only the new areas. Windows coalesces them until WM_PAINT. */
static void schedule (HWND handle)
{
    /* Do not keep resetting a running timer on mouse movement. */
    if(interval != host->interval)
    {
        interval = host->interval;
        if(interval && host->tick)
            SetTimer(handle, TICK, interval, NULL);
        else
            KillTimer(handle, TICK);
    }
    for(unsigned index = 0; index < host->canvas->pending; ++index)
    {
        FGRect box = host->canvas->dirty[index];
        RECT area = { box.x, box.y, box.x + box.w, box.y + box.h };
        InvalidateRect(handle, &area, FALSE);
    }
}

/* Present the retained surface, including exposed areas with no new damage. */
static int present (HDC dc, RECT area)
{
    int width = area.right - area.left;
    int height = area.bottom - area.top;
    if(width <= 0 || height <= 0)
        return 0;

    /* Describe only the exposed scanlines. The source origin is always zero
     * vertically, even on GDI paths that interpret source Y from the bottom. */
    int stride = host->canvas->bounds.w;
    const uint32_t* first = host->pixels + area.top * stride;
    BITMAPINFO bitmap = { 0 };
    bitmap.bmiHeader.biSize = sizeof(bitmap.bmiHeader);
    bitmap.bmiHeader.biWidth = stride;
    bitmap.bmiHeader.biHeight = -height;
    bitmap.bmiHeader.biPlanes = 1;
    bitmap.bmiHeader.biBitCount = 32;

    return StretchDIBits(dc, area.left, area.top, width, height, area.left, 0, width, height,
                         first, &bitmap, DIB_RGB_COLORS, SRCCOPY);
}

static int translate_key (WPARAM key)
{
    switch(key)
    {
        case VK_TAB: return FG_TAB;
        case VK_LEFT: return FG_LEFT;
        case VK_RIGHT: return FG_RIGHT;
        case VK_UP: return FG_UP;
        case VK_DOWN: return FG_DOWN;
        case VK_HOME: return FG_HOME;
        case VK_END: return FG_END;
        case VK_PRIOR: return FG_PAGE_UP;
        case VK_NEXT: return FG_PAGE_DOWN;
        case VK_RETURN: return FG_ENTER;
        case VK_BACK: return FG_BACKSPACE;
        case VK_DELETE: return FG_DELETE;
        case VK_ESCAPE: return FG_ESCAPE;
        default: return -1;
    }
}

static LRESULT CALLBACK dispatch (HWND handle, UINT message, WPARAM parameter, LPARAM coordinates)
{
    int x = GET_X_LPARAM(coordinates);
    int y = GET_Y_LPARAM(coordinates);

    switch(message)
    {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT:
        {
            PAINTSTRUCT paint;
            HDC dc = BeginPaint(handle, &paint);
            fg_render(host->canvas);
            present(dc, paint.rcPaint);
            EndPaint(handle, &paint);
            return 0;
        }
        case WM_MOUSEMOVE:
        {
            TRACKMOUSEEVENT tracking = { sizeof(tracking), TME_LEAVE, handle, 0 };
            TrackMouseEvent(&tracking);
            fg_host_pointer(host, FG_MOVE, x, y);
            break;
        }
        case WM_MOUSELEAVE:
            if(!GetCapture())
                fg_host_pointer(host, FG_MOVE, -1, -1);
            break;
        case WM_LBUTTONDOWN:
            SetFocus(handle);
            SetCapture(handle);
            fg_host_pointer(host, FG_PRESS, x, y);
            break;
        case WM_LBUTTONUP:
            fg_host_pointer(host, FG_RELEASE, x, y);
            if(GetCapture() == handle)
                ReleaseCapture();
            break;
        case WM_CAPTURECHANGED:
            if(host->canvas->pressed != FG_NONE)
                fg_host_pointer(host, FG_CANCEL, 0, 0);
            break;
        case WM_KILLFOCUS:
            fg_host_cancel(host);
            break;
        case WM_MOUSEWHEEL:
        {
            POINT point = { x, y };
            ScreenToClient(handle, &point);
            wheelRemainder += GET_WHEEL_DELTA_WPARAM(parameter);
            fg_wheel(host->canvas, point.x, point.y, -2 * (wheelRemainder / WHEEL_DELTA));
            wheelRemainder %= WHEEL_DELTA;
            break;
        }
        case WM_KEYDOWN:
        {
            int shortcut = GetKeyState(VK_CONTROL) < 0;
            int key = translate_key(parameter);
            if(shortcut && parameter == 'A')
                fg_host_char(host, 'A', 1);
            else if(key >= 0)
                fg_host_key(host, (FGKey)key, GetKeyState(VK_SHIFT) < 0, shortcut);
            else
                return DefWindowProcW(handle, message, parameter, coordinates);
            break;
        }
        case WM_CHAR:
            if(parameter >= 32 && parameter <= 126)
                fg_host_char(host, (int)parameter, 0);
            break;
        case WM_TIMER:
            if(parameter == TICK && host->interval && host->tick && !IsIconic(handle))
                host->tick();
            break;
        case WM_DESTROY:
            KillTimer(handle, TICK);
            PostQuitMessage(0);
            return 0;
        default: return DefWindowProcW(handle, message, parameter, coordinates);
    }

    schedule(handle);
    return 0;
}


int main (int argc, char** argv)
{
    SetProcessDPIAware();
    host = fg_application();
    if(!host)
        return 1;

    /* Avoid extra framework dependencies for a fixed-size client area. */
    WNDCLASSW type = { 0 };
    type.lpfnWndProc = dispatch;
    type.hInstance = GetModuleHandleW(NULL);
    type.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));
    type.lpszClassName = L"FeatherGUIWindow";
    DWORD style = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT bounds = { 0, 0, host->canvas->bounds.w, host->canvas->bounds.h };
    WCHAR title[256];
    if(!AdjustWindowRect(&bounds, style, FALSE) || !RegisterClassW(&type) ||
       !MultiByteToWideChar(CP_UTF8, 0, host->title, -1, title, 256))
        return 1;

    HWND window = CreateWindowW(type.lpszClassName, title, style, CW_USEDEFAULT, CW_USEDEFAULT,
                                bounds.right - bounds.left, bounds.bottom - bounds.top,
                                NULL, NULL, type.hInstance, NULL);
    if(!window)
        return 1;
    schedule(window);

    if(argc == 2 && !strcmp(argv[1], "--test"))
    {
        /* Validate a partial GDI transfer without taking focus. */
        if(host->canvas->bounds.w < 106 || host->canvas->bounds.h < 40)
            return 1;
        fg_render(host->canvas);
        HDC dc = CreateCompatibleDC(NULL);
        HBITMAP image = CreateBitmap(bounds.right - bounds.left, bounds.bottom - bounds.top, 1, 32, NULL);
        HGDIOBJ previous = SelectObject(dc, image);
        RECT area = { 12, 10, 106, 40 };
        int failed = present(dc, area) <= 0;
        for(int row = area.top; row < area.bottom; ++row)
            for(int column = area.left; column < area.right; ++column)
            {
                FGColor pixel = host->pixels[row * host->canvas->bounds.w + column];
                if(GetPixel(dc, column, row) != RGB(pixel >> 16, pixel >> 8, pixel))
                    failed = 1;
            }
        SelectObject(dc, previous);
        DeleteObject(image);
        DeleteDC(dc);
        SendMessageW(window, WM_KEYDOWN, VK_TAB, 0);
        failed |= host->canvas->focus == FG_NONE;
        DestroyWindow(window);
        return failed;
    }

    ShowWindow(window, SW_SHOWNORMAL);
    MSG message;
    int result;
    while((result = GetMessageW(&message, NULL, 0, 0)) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return result < 0;
}
