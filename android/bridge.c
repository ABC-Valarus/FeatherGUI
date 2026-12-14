/* Android passes input and a mutable bitmap on the UI thread only. */
#include <jni.h>
#include <android/bitmap.h>
#include <android/keycodes.h>
#include "host.h"

static FGHost* host;
#define METHOD(name) Java_com_abcvalarus_feathergui_Factory_##name

JNIEXPORT jint JNICALL METHOD(start) (JNIEnv* env, jclass type)
{
    (void)env;
    (void)type;
    if(!host)
        host = fg_application();
    if(!host)
        return 0;
    fg_damage(host->canvas, host->canvas->bounds);
    return (host->canvas->bounds.w << 16) | host->canvas->bounds.h;
}

JNIEXPORT jint JNICALL METHOD(paint) (JNIEnv* env, jclass type, jobject bitmap)
{
    (void)type;
    FGCanvas* canvas = host->canvas;
    if(!canvas->pending)
        return 0;

    /* Android's locked RGBA pixels have the opposite red/blue byte order. */
    AndroidBitmapInfo info;
    void* bits = NULL;
    if(AndroidBitmap_getInfo(env, bitmap, &info) != ANDROID_BITMAP_RESULT_SUCCESS ||
       info.format != ANDROID_BITMAP_FORMAT_RGBA_8888 ||
       (int)info.width != canvas->bounds.w || (int)info.height != canvas->bounds.h ||
       AndroidBitmap_lockPixels(env, bitmap, &bits) != ANDROID_BITMAP_RESULT_SUCCESS)
        return -1;

    unsigned count = fg_render(canvas);
    for(unsigned index = 0; index < count; ++index)
    {
        FGRect box = canvas->dirty[index];
        for(int row = box.y; row < box.y + box.h; ++row)
        {
            uint32_t* target = (uint32_t*)((uint8_t*)bits + row * info.stride);
            const uint32_t* source = host->pixels + row * info.width;
            for(int col = box.x; col < box.x + box.w; ++col)
            {
                uint32_t color = source[col];
                target[col] = (color & 0xFF00FF00u) | ((color >> 16) & 255u) | ((color & 255u) << 16);
            }
        }
    }
    AndroidBitmap_unlockPixels(env, bitmap);
    return (jint)count;
}

JNIEXPORT jint JNICALL METHOD(event) (JNIEnv* env, jclass type, jint kind, jint first, jint second, jint flags)
{
    (void)env;
    (void)type;
    switch(kind)
    {
        case 0: fg_host_pointer(host, FG_PRESS, first, second); break;
        case 1: fg_host_pointer(host, FG_RELEASE, first, second); break;
        case 2: fg_host_pointer(host, FG_MOVE, first, second); break;
        case 3: fg_host_pointer(host, FG_CANCEL, 0, 0); break;
        case 4:
            if(host->interval && host->tick)
                host->tick();
            break;
        case 5: fg_wheel(host->canvas, first, second, flags); break;
        case 6: fg_host_char(host, first, flags & 2); break;
        case 7:
        {
            FGKey key;
            switch(first)
            {
                case AKEYCODE_TAB: key = FG_TAB; break;
                case AKEYCODE_DPAD_LEFT: key = FG_LEFT; break;
                case AKEYCODE_DPAD_RIGHT: key = FG_RIGHT; break;
                case AKEYCODE_DPAD_UP: key = FG_UP; break;
                case AKEYCODE_DPAD_DOWN: key = FG_DOWN; break;
                case AKEYCODE_MOVE_HOME: key = FG_HOME; break;
                case AKEYCODE_MOVE_END: key = FG_END; break;
                case AKEYCODE_PAGE_UP: key = FG_PAGE_UP; break;
                case AKEYCODE_PAGE_DOWN: key = FG_PAGE_DOWN; break;
                case AKEYCODE_ENTER: case AKEYCODE_DPAD_CENTER: key = FG_ENTER; break;
                case AKEYCODE_DEL: key = FG_BACKSPACE; break;
                case AKEYCODE_FORWARD_DEL: key = FG_DELETE; break;
                case AKEYCODE_ESCAPE: key = FG_ESCAPE; break;
                default: return -1;
            }
            fg_host_key(host, key, flags & 1, flags & 2);
            break;
        }
    }
    return (host->interval << 1) | fg_host_editing(host);
}
