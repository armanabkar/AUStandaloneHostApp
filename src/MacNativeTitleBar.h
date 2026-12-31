#pragma once

// Applies macOS dark-mode appearance and centers the native title bar title.
// nativeViewHandle is the NSView returned by juce::ComponentPeer::getNativeHandle().
// Call on the main thread, after the window is visible (peer exists).
// Safe to call more than once: centring is applied at most once.
void applyMacNativeTitleBarStyle (void* nativeViewHandle);
