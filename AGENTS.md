# AUStandaloneHost — notes for future agents

> **Archived — no longer maintained.** This project was rewritten in Rust.
> The new repository is <https://github.com/armanabkar/standalone_au>.

A macOS app that hosts the single AUv2 `.component` in `assets/` as a
standalone amp app (JUCE 8.0.4, pinned by commit in `CMakeLists.txt`).
Start with `README.md` for the user-facing story; this file records the
invariants that are easy to break by "simplifying".

## Build / verify

```sh
./build_macos.sh                                   # configure + Release build + open app
cmake -S . -B build-xcode -G Xcode -DCMAKE_BUILD_TYPE=Release   # configure only
cmake --build build-xcode --config Release -j      # build only (needs a prior configure!)
codesign --verify --deep --strict "<build-xcode>/AUStandaloneHost_artefacts/Release/<App Name>.app"
```

- Always configure before building when `assets/` changed: a bare
  `cmake --build` reuses the previously generated Xcode project, which
  embeds the *old* `.component` path and fails at the copy step.
- Never launch/rebuild casually just to "test": the build embeds a ~250 MB
  plug-in and `build_macos.sh` opens the app at the end.

## Do not break

1. **`cmake/patches/juce-8.0.4-bundled-au.patch`** — makes JUCE's AU format
   call `AUStandaloneHostGetBundledAudioComponent()` instead of a global
   lookup that could find a separately installed copy of the plug-in.
   Applied idempotently by `cmake/apply-patch.cmake`; `CMakeLists.txt`
   fails configure if the symbol is missing. Bumping JUCE requires
   regenerating this patch.
2. **Bundle ID `com.austandalonehost.app`** and the local signing identity
   (`scripts/ensure-signing-identity.sh`, `scripts/sign-app-bundle.sh`) —
   together they form the designated requirement macOS keys the microphone
   grant to. Changing either makes macOS re-ask for mic permission.
   `XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO` is deliberate: signing happens
   only in the last POST_BUILD step (`cmake/sign-if-needed.cmake`).
3. **POST_BUILD order** in `CMakeLists.txt`: remove stale embedded plug-in →
   copy `.component` → sign. Signing before the copy would seal an
   incomplete bundle.
4. **Stamp files** in the build dir: `.bundled-au-name` (swap detection →
   purge artefacts), `.app-name` (read by `build_macos.sh`). Configure also
   sweeps orphaned `.app` bundles whose name != current app name.
5. **The retained CFBundle in `src/BundledAudioUnit.mm`** is process-lifetime
   by design; releasing it early can unload the AU executable. One bundle
   may be registered per process (enforced).
6. **Threading / ordering contracts** (also commented in code):
   - Everything except JUCE's internal audio thread is message-thread only.
   - `PluginHost` mono-bus reconfiguration must run *before* the instance is
     attached to `AudioProcessorPlayer` (which prepares it).
   - `setStateInformation` at load needs no callback lock (not attached
     yet); in the destructor it *does* take `getCallbackLock()`.
   - Member declaration order in `MainComponent`/`AudioEngine` headers is
     load-bearing for teardown order. Don't reorder casually.

## Layout

| File | Role |
| --- | --- |
| `src/Main.cpp` | JUCE app + main window (native title bar, non-resizable) |
| `src/MainComponent.*` | Window content, state save/restore, settings menu/dialog |
| `src/AudioEngine.*` | Device manager, player, MIDI forwarding, idle-sleep assertion |
| `src/PluginHost.*` | Creates the one AU instance; forces mono guitar input |
| `src/BundledAudioUnit.*` | Registers the in-bundle AU factory with Core Audio |
| `src/MacNativeTitleBar.*` | Dark native title bar + centred title (private AppKit views) |
| `src/AppConfig.h.in` | Generated from the .component's Info.plist — never edit output |
| `assets/*.component` | Source of truth for app name, icon and hosted plug-in |

Runtime state lives in `~/Library/<plug-in name>/` (`audio-device.xml`,
`plugin-state.bin`). Swapping plug-ins = replace the `.component`, rebuild.
