# AUStandaloneHost

A minimal macOS standalone host for a single bundled Audio Unit (AUv2) plug-in, built with JUCE.

## Usage

1. Copy the complete `.component` plug-in bundle into `assets/`.
2. Run `./build_macos.sh` (requires macOS and Xcode).

The app name is taken from the plug-in's `CFBundleName` (or the `.component` filename as fallback), and the app icon is taken from the plug-in's own `CFBundleIconFile` if present — otherwise from `assets/app-icon.png`. Audio/MIDI settings are in the macOS application menu.
