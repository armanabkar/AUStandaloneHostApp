# AUStandaloneHost

> **Archived — no longer maintained.**
> This project was rewritten in Rust. Please use the new repository:
> <https://github.com/armanabkar/standalone_au>

A macOS app that runs one bundled AUv2 amp-sim plug-in (Neural DSP, STL Tones,
Mesa Boogie, …) as a standalone app — no DAW needed. Built with JUCE
(pinned to 8.0.4); requires macOS 12+ and Xcode.

## Build and run

1. Put the plug-in's `.component` bundle in `assets/`.
2. Run `./build_macos.sh` (Release build; first configure downloads JUCE).

Audio device, sample rate, buffer size and MIDI inputs (e.g. a footswitch) are
set under **Audio / MIDI Settings** in the application menu. Choices are
restored on every launch; deleting `~/Library/<Plug-in Name>/` resets them
(it holds `audio-device.xml` and `plugin-state.bin`).

**Swapping plug-ins:** replace the `.component` in `assets/` and rebuild.
CMake notices the change, discards the previous plug-in's app, and derives the
new app name, icon and AU identifier from the bundle. The JUCE checkout in
`build-xcode/_deps` is kept, so nothing is re-downloaded.

## How it works

- `BundledAudioUnit` registers the in-bundle AU factory with Core Audio, and a
  small patch to JUCE (see `cmake/`) makes the host instantiate exactly that
  copy — never a separately installed copy of the same plug-in.
- `PluginHost` creates a single plug-in instance (no scanning) and forces the
  first input bus to mono, as amp sims expect a guitar input.
- `AudioEngine` wires the device and all enabled MIDI inputs through JUCE's
  `AudioProcessorPlayer`, and holds a power assertion so the Mac does not
  idle-sleep mid-session. Plug-in state is saved on quit and restored on launch.

## Microphone permission

macOS ties the mic grant to the app's code signature. To keep it stable across
rebuilds, the build creates a local self-signed identity once
(`scripts/ensure-signing-identity.sh`, stored in your login keychain) and seals
every build with it (`scripts/sign-app-bundle.sh`). Expect **one** mic prompt
after the first build; after that the grant sticks. If the identity can't be
created, builds fall back to ad-hoc signing and macOS re-asks after each rebuild.

## Performance notes

- Always build Release (`build_macos.sh` does); Debug JUCE is unoptimised.
- Unused JUCE parts (web browser, curl, FLAC/OGG/MP3, VST/VST3/LADSPA hosting,
  scanning) are compiled out; only the AU host format is linked.
- Rebuilding with unchanged app contents reuses the cached code signature
  instead of re-sealing the ~243 MB bundle (see `cmake/sign-if-needed.cmake`).

## Tests and CI

Headless unit tests cover the plug-in validation and AU-registration error
paths (fixture bundles only — no real plug-in, audio device or AU instance is
needed). Run them with:

```sh
cmake --build build-xcode --config Release -j
ctest --test-dir build-xcode -C Release --output-on-failure
```

CI (`.github/workflows/ci.yml`) runs on every push/PR: it checks the shell
scripts, builds the app and tests against a generated placeholder bundle
(`scripts/make-stub-component.sh` → `assets/StubAmp.component`), runs the
tests, and verifies the app bundle (executable, embedded plug-in, fixed
bundle ID, mic usage string, code signature). The real plug-in is
proprietary and gitignored, so the CI-built app cannot load an Audio Unit —
smoke-testing the real plug-in still happens locally.

## License

This project is licensed under the **GNU General Public License v3.0** (see
[`LICENSE`](LICENSE)). It is built with JUCE 8, which is dual-licensed under
GPLv3 or a commercial license — if you need to distribute the app under
other terms, you must obtain a JUCE commercial license.

The bundled amp-sim plug-in (`.component`) is proprietary, is **not** part
of this repository, and remains subject to its own vendor license.

## Project layout

| Path | Purpose |
| --- | --- |
| `src/Main.cpp` | App entry point and main window |
| `src/MainComponent.*` | Window content, plug-in load, state save/restore, settings menu |
| `src/AudioEngine.*` | Audio device, MIDI forwarding, idle-sleep power assertion |
| `src/PluginHost.*` | Creates the single AU instance from the bundled `.component` |
| `src/BundledAudioUnit.*` | Registers the in-bundle AU factory; supplies the component the patched JUCE asks for |
| `src/MacNativeTitleBar.*` | Forces the dark native title bar and centres its title |
| `cmake/patches/` + `cmake/apply-patch.cmake` | Required: patch pinned JUCE so it loads the embedded plug-in (see below) |
| `cmake/sign-if-needed.cmake` | Reuses the cached bundle signature when contents are unchanged |
| `scripts/` | Signing identity creation (`ensure-…`), bundle sealing (`sign-…`), CI stub bundle generator (`make-stub-component.sh`) |
| `tests/` | Headless unit tests (run with `ctest`) |
| `.github/workflows/ci.yml` | CI: shell checks, stub-bundle build, tests, bundle verification |
| `CMakeLists.txt` | Derives app name/icon from the bundle, embeds the `.component`, wires build steps |
| `assets/` | The plug-in `.component` — the single source of truth for what gets hosted |

## Why `cmake/` exists (don't delete it)

JUCE's stock AU format finds plug-ins by global
type/subtype/manufacturer lookup, which could select a different installed
copy of the same plug-in. `cmake/patches/juce-8.0.4-bundled-au.patch` changes
that one lookup to call `AUStandaloneHostGetBundledAudioComponent()` (in
`src/BundledAudioUnit.mm`), which returns the component registered from the
`.component` embedded in this app. `cmake/apply-patch.cmake` applies the patch
idempotently during the JUCE download, and `CMakeLists.txt` fails the configure
if the patch is missing — so removing `cmake/` breaks bundled plug-in loading
rather than simplifying anything. It could only go away if JUCE ever supports
loading an AU by bundle path upstream, or if the host stopped using JUCE's AU
format (a much larger change).
