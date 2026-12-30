#pragma once

// Applies macOS dark-mode appearance and centers the native title bar title.
// nativeViewHandle is the NSView returned by juce::ComponentPeer::getNativeHandle().
// Call on the main thread, once, after the window is visible (peer exists).
void applyMacNativeTitleBarStyle (void* nativeViewHandle);
