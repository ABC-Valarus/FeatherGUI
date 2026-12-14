/* AppKit owns the event loop. The C host owns all widget and pixel storage. */
#import <Cocoa/Cocoa.h>
#include "host.h"
#include <string.h>

@interface FeatherView : NSView <NSWindowDelegate>
{
    FGHost* host;
    NSBitmapImageRep* bitmap;
    NSTimer* timer;
    unsigned interval;
    CGFloat wheel;
}
- (instancetype)initWithHost:(FGHost*)application;
- (void)flush;
- (BOOL)checkHost;
@end

@implementation FeatherView

- (instancetype)initWithHost:(FGHost*)application
{
    FGRect size = application->canvas->bounds;
    self = [super initWithFrame:NSMakeRect(0, 0, size.w, size.h)];
    if(self)
    {
        host = application;
        unsigned char* planes[5] = { (unsigned char*)host->pixels };
        bitmap = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:planes
            pixelsWide:size.w pixelsHigh:size.h bitsPerSample:8 samplesPerPixel:4
            hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace
            bitmapFormat:NSBitmapFormatAlphaFirst | NSBitmapFormatThirtyTwoBitLittleEndian
            bytesPerRow:size.w * 4 bitsPerPixel:32];
        if(!bitmap)
            return nil;
        NSTrackingAreaOptions options = NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved |
                                        NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect;
        [self addTrackingArea:[[NSTrackingArea alloc] initWithRect:NSZeroRect options:options owner:self userInfo:nil]];
    }
    return self;
}

- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }

- (void)flush
{
    /* Schedule only changed rectangles. AppKit also repaints exposed pixels. */
    unsigned count = fg_render(host->canvas);
    for(unsigned index = 0; index < count; ++index)
    {
        FGRect box = host->canvas->dirty[index];
        [self setNeedsDisplayInRect:NSMakeRect(box.x, box.y, box.w, box.h)];
    }
    if(interval != host->interval)
    {
        [timer invalidate];
        timer = nil;
        interval = host->interval;
        if(interval && host->tick)
            timer = [NSTimer scheduledTimerWithTimeInterval:interval / 1000.0 target:self
                             selector:@selector(advance:) userInfo:nil repeats:YES];
    }
}

- (void)advance:(NSTimer*)source
{
    if(source == timer && !self.window.isMiniaturized)
    {
        host->tick();
        [self flush];
    }
}

- (void)drawRect:(NSRect)dirty
{
    /* The current graphics context is already clipped by AppKit. */
    (void)dirty;
    [NSGraphicsContext currentContext].imageInterpolation = NSImageInterpolationNone;
    [bitmap drawInRect:self.bounds fromRect:self.bounds operation:NSCompositingOperationCopy
            fraction:1.0 respectFlipped:YES hints:nil];
}

- (void)pointer:(NSEvent*)event kind:(FGPointer)kind
{
    NSPoint point = [self convertPoint:event.locationInWindow fromView:nil];
    fg_host_pointer(host, kind, (int)floor(point.x), (int)floor(point.y));
    [self flush];
}

- (void)mouseDown:(NSEvent*)event { [self pointer:event kind:FG_PRESS]; }
- (void)mouseUp:(NSEvent*)event { [self pointer:event kind:FG_RELEASE]; }
- (void)mouseDragged:(NSEvent*)event { [self pointer:event kind:FG_MOVE]; }
- (void)mouseMoved:(NSEvent*)event { [self pointer:event kind:FG_MOVE]; }

- (void)mouseExited:(NSEvent*)event
{
    if(host->canvas->pressed == FG_NONE)
        [self pointer:event kind:FG_MOVE];
}

- (void)scrollWheel:(NSEvent*)event
{
    NSPoint point = [self convertPoint:event.locationInWindow fromView:nil];
    wheel -= event.scrollingDeltaY / (event.hasPreciseScrollingDeltas ? FG_LINE : 1);
    int lines = (int)wheel;
    wheel -= lines;
    if(lines)
    {
        fg_wheel(host->canvas, point.x, point.y, lines);
        [self flush];
    }
}

- (BOOL)performKeyEquivalent:(NSEvent*)event
{
    if((event.modifierFlags & NSEventModifierFlagCommand) &&
       [event.charactersIgnoringModifiers.lowercaseString isEqualToString:@"a"] && fg_host_editing(host))
    {
        fg_host_char(host, 'a', 1);
        [self flush];
        return YES;
    }
    return [super performKeyEquivalent:event];
}

- (void)keyDown:(NSEvent*)event
{
    if(!event.charactersIgnoringModifiers.length)
        return;
    unichar code = [event.charactersIgnoringModifiers characterAtIndex:0];
    int shift = (event.modifierFlags & NSEventModifierFlagShift) != 0;
    int shortcut = (event.modifierFlags & (NSEventModifierFlagControl | NSEventModifierFlagCommand)) != 0;
    FGKey key;
    switch(code)
    {
        case NSTabCharacter: case NSBackTabCharacter: key = FG_TAB; break;
        case NSLeftArrowFunctionKey: key = FG_LEFT; break;
        case NSRightArrowFunctionKey: key = FG_RIGHT; break;
        case NSUpArrowFunctionKey: key = FG_UP; break;
        case NSDownArrowFunctionKey: key = FG_DOWN; break;
        case NSHomeFunctionKey: key = FG_HOME; break;
        case NSEndFunctionKey: key = FG_END; break;
        case NSPageUpFunctionKey: key = FG_PAGE_UP; break;
        case NSPageDownFunctionKey: key = FG_PAGE_DOWN; break;
        case NSCarriageReturnCharacter: case NSEnterCharacter: key = FG_ENTER; break;
        case NSDeleteCharacter: case NSBackspaceCharacter: key = FG_BACKSPACE; break;
        case NSDeleteFunctionKey: key = FG_DELETE; break;
        case 27: key = FG_ESCAPE; break;
        default:
            if(event.characters.length)
                fg_host_char(host, [event.characters characterAtIndex:0], shortcut);
            [self flush];
            return;
    }
    fg_host_key(host, key, shift, shortcut);
    [self flush];
}

- (void)windowDidResignKey:(NSNotification*)notification
{
    (void)notification;
    fg_host_cancel(host);
    [self flush];
}

- (void)windowWillClose:(NSNotification*)notification
{
    (void)notification;
    [timer invalidate];
    [NSApp terminate:nil];
}

- (BOOL)checkHost
{
    [self flush];
    fg_host_key(host, FG_TAB, 0, 0);
    return bitmap.bitmapData == (unsigned char*)host->pixels && host->canvas->focus != FG_NONE;
}
@end

int main (int argc, char** argv)
{
    @autoreleasepool
    {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        FGHost* host = fg_application();
        if(!host)
            return 1;
        FeatherView* view = [[FeatherView alloc] initWithHost:host];
        if(!view)
            return 1;
        if(argc == 2 && !strcmp(argv[1], "--test"))
            return ![view checkHost];

        NSWindowStyleMask style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable;
        NSWindow* window = [[NSWindow alloc] initWithContentRect:view.bounds styleMask:style
                                            backing:NSBackingStoreBuffered defer:NO];
        window.releasedWhenClosed = NO;
        window.title = [NSString stringWithUTF8String:host->title];
        window.contentView = view;
        window.delegate = view;
        [window makeFirstResponder:view];
        [window center];
        [view flush];
        [window makeKeyAndOrderFront:nil];
        if(@available(macOS 14.0, *))
            [NSApp activate];
        else
            [NSApp activateIgnoringOtherApps:YES];
        [NSApp run];
    }
    return 0;
}
