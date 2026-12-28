#include "MacNativeTitleBar.h"

#import <AppKit/AppKit.h>

@interface GojiraNativeTitleBarObserver : NSObject
- (void) centreTitleInWindow: (NSWindow*) window;
- (void) windowLayoutChanged: (NSNotification*) notification;
@end

@implementation GojiraNativeTitleBarObserver

- (void) centreTitleInWindow: (NSWindow*) window
{
    if (window == nil)
        return;

    // AppKit draws the native window title in an NSTextField inside the title
    // bar, left-aligned next to the traffic-light buttons. Moving it
    // horizontally keeps the native title bar, its buttons and its styling.
    NSView* themeFrame = [window contentView].superview;
    NSMutableArray<NSView*>* pending = [NSMutableArray arrayWithObject: themeFrame];
    NSTextField* titleField = nil;

    while (pending.count > 0 && titleField == nil)
    {
        NSView* view = [pending lastObject];
        [pending removeLastObject];

        if ([view isKindOfClass:[NSTextField class]])
        {
            NSTextField* field = (NSTextField*) view;
            if ([field.stringValue isEqualToString: window.title])
                titleField = field;
        }

        [pending addObjectsFromArray: view.subviews];
    }

    NSView* container = titleField.superview;
    if (titleField == nil || container == nil)
        return;

    NSRect frame = titleField.frame;
    frame.origin.x = (container.bounds.size.width - frame.size.width) * 0.5f;
    titleField.frame = frame;
}

- (void) windowLayoutChanged: (NSNotification*) notification
{
    [self centreTitleInWindow: notification.object];
}

@end

namespace
{
    // Kept alive for the lifetime of the app so NSNotificationCenter can reach it.
    GojiraNativeTitleBarObserver* titleBarObserver = nil;
}

void applyMacNativeTitleBarStyle (void* nativeViewHandle)
{
    NSView* view = (NSView*) nativeViewHandle;
    NSWindow* window = view.window;

    if (window == nil)
        return;

    // Force dark macOS appearance on the window and its native title bar,
    // even when the system is in light mode. JUCE forces Aqua on the content
    // view, so override that too for a consistent dark window appearance.
    NSAppearance* darkAppearance = [NSAppearance appearanceNamed: NSAppearanceNameDarkAqua];
    if (darkAppearance != nil)
    {
        window.appearance = darkAppearance;
        view.appearance = darkAppearance;
    }

    if (titleBarObserver == nil)
    {
        titleBarObserver = [[GojiraNativeTitleBarObserver alloc] init];

        // Observe notifications instead of replacing JUCE's NSWindowDelegate.
        for (NSString* name in @[ NSWindowDidResizeNotification,
                                  NSWindowDidBecomeKeyNotification,
                                  NSWindowDidEnterFullScreenNotification,
                                  NSWindowDidExitFullScreenNotification ])
        {
            [[NSNotificationCenter defaultCenter] addObserver: titleBarObserver
                                                     selector: @selector (windowLayoutChanged:)
                                                         name: name
                                                       object: window];
        }
    }

    [titleBarObserver centreTitleInWindow: window];

    // Run once more after AppKit's initial layout pass has settled.
    dispatch_async (dispatch_get_main_queue(), ^
    {
        if (titleBarObserver != nil)
            [titleBarObserver centreTitleInWindow: window];
    });
}

void teardownMacNativeTitleBarStyle()
{
    if (titleBarObserver == nil)
        return;

    [[NSNotificationCenter defaultCenter] removeObserver: titleBarObserver];
   #if ! __has_feature (objc_arc)
    [titleBarObserver release];
   #endif
    titleBarObserver = nil;
}
