#include "MacNativeTitleBar.h"

#import <AppKit/AppKit.h>

namespace
{
    // There is no public API for the native title field, and its text is the
    // only reliable identifier (AppKit sets it from window.title), so search
    // the theme frame's subtree depth-first for a text field with that text.
    NSTextField* findTitleField (NSView* view, NSString* title)
    {
        if ([view isKindOfClass: [NSTextField class]]
            && [((NSTextField*) view).stringValue isEqualToString: title])
            return (NSTextField*) view;

        for (NSView* subview in view.subviews)
        {
            if (NSTextField* field = findTitleField (subview, title))
                return field;
        }

        return nil;
    }

    NSTextField* findNativeTitleField (NSWindow* window)
    {
        NSView* themeFrame = window.contentView.superview;
        return themeFrame != nil ? findTitleField (themeFrame, window.title) : nil;
    }

    void centreTitleField (NSTextField* titleField)
    {
        NSView* titlebarView = titleField.superview;

        if (titlebarView == nil)
            return;

        // Idempotence: if already centred by an earlier call, activating the
        // constraints again would only add conflicting duplicates.
        for (NSLayoutConstraint* constraint in titlebarView.constraints)
        {
            if (constraint.firstItem == titleField
                && constraint.firstAttribute == NSLayoutAttributeCenterX
                && constraint.secondItem == titlebarView)
                return;
        }

        // AppKit lays out the title using autoresizing-mask constraints that
        // pin it next to the traffic lights. Replacing those constraints with
        // centring constraints lets AppKit's own layout passes keep the native
        // title centred without fighting it by moving the frame manually.
        NSMutableArray<NSLayoutConstraint*>* oldConstraints = [NSMutableArray array];

        for (NSLayoutConstraint* constraint in titlebarView.constraints)
        {
            if (constraint.firstItem == titleField || constraint.secondItem == titleField)
                [oldConstraints addObject: constraint];
        }

        [NSLayoutConstraint deactivateConstraints: oldConstraints];

        titleField.translatesAutoresizingMaskIntoConstraints = NO;

        // The -140 width cap keeps the centred title clear of the traffic
        // lights on the left and the window buttons on the right.
        [NSLayoutConstraint activateConstraints: @[
            [titleField.centerXAnchor constraintEqualToAnchor: titlebarView.centerXAnchor],
            [titleField.centerYAnchor constraintEqualToAnchor: titlebarView.centerYAnchor],
            [titleField.widthAnchor constraintLessThanOrEqualToAnchor: titlebarView.widthAnchor
                                                             constant: -140.0]
        ]];
    }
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

    if (NSTextField* titleField = findNativeTitleField (window))
    {
        centreTitleField (titleField);
    }
    else
    {
        // The titlebar is normally ready once the window is visible, but retry
        // once if AppKit has not populated it yet. The block captures `window`
        // strongly, so the window stays alive until this runs -- no dangling
        // pointer, and centring a closing window is a harmless no-op.
        dispatch_async (dispatch_get_main_queue(), ^
        {
            if (NSTextField* field = findNativeTitleField (window))
                centreTitleField (field);
        });
    }
}
