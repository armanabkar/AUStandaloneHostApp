#pragma once

// Applies macOS dark-mode appearance and centers the native title bar title.
// nativeViewHandle is the NSView returned by juce::ComponentPeer::getNativeHandle().
void applyMacNativeTitleBarStyle (void* nativeViewHandle);
void teardownMacNativeTitleBarStyle();
