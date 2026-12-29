# AUStandaloneHost

A macOS standalone host for a single bundled Audio Unit (AUv2) amp-sim plug-in
(Neural DSP, STL Tones, Mesa Boogie, …), built with JUCE. It hosts the plug-in
in-process so a plug-in you'd normally use inside a DAW runs as its own app.

## Usage

1. Copy the complete `.component` plug-in bundle into `assets/`.
2. Run `./build_macos.sh` (requires macOS and Xcode).

Audio/MIDI settings — including sample rate, buffer size and MIDI inputs for a
footswitch — are in the macOS application menu under **Audio / MIDI Settings**.

### Swapping the plug-in

Drop a different `.component` into `assets/` and run `./build_macos.sh` again.
CMake detects the change (`.bundled-au-name` stamp), deletes everything
generated for the previous plug-in — generated headers and old app bundles —
and rebuilds with the new name and embedded bundle, so the old plug-in's app
is never rebuilt or launched. The JUCE checkout in `build-xcode/_deps` is kept,
so no re-download happens.

Everything is derived from the bundle: the app name comes from its
`CFBundleName` (falling back to the `.component` filename), the icon from its
`CFBundleIconFile` (falling back to `assets/app-icon.png`), and the AU
identifier from its `AudioComponents` entry.

## Microphone permission

The app asks macOS for microphone access because it plays audio through the
interface's input. macOS stores that grant against the app's *designated
requirement*, which is derived from the code signature:

* A bare linker/ad-hoc signature leaves the bundle unsealed
  (`Info.plist=not bound`, `Sealed Resources=none`), so TCC cannot persist the
  grant at all and re-asks on **every launch**.
* An ad-hoc signature embeds a per-build `cdhash`, so every rebuild looks like
  a brand-new app and macOS re-asks **after every build**.

To avoid both, `CMakeLists.txt` creates a self-signed code-signing certificate
once (`scripts/ensure-signing-identity.sh`, installed in your login keychain as
`AUStandaloneHost Local Signing`) and `scripts/sign-app-bundle.sh` seals every
build with it as the last build step.
The designated requirement then becomes
`identifier "com.austandalonehost.app" and certificate leaf = H"…"`, which is
identical across rebuilds, so the grant sticks permanently.

The certificate is local-only and trusted by nobody; it exists purely to give
the app a stable identity. If it can't be created the build falls back to
ad-hoc signing and you will be re-asked after each rebuild.

**Expect one final microphone prompt after the first build with this setup** —
the identity changes from `cdhash` to certificate-based exactly once.

## Performance notes

* Build with **Release** (`./build_macos.sh` does this). A Debug build compiles
  JUCE without optimisation and uses noticeably more CPU.
* The first launch uses the audio device's default sample rate and buffer
  size; later launches always restore whatever you choose in *Audio / MIDI
  Settings*.
* `JUCE_WEB_BROWSER` and `JUCE_USE_CURL` are disabled and only the AU host
  format is compiled in, so no VST3/LV2/ARA/scan machinery is linked.

## Project layout

| Path | Purpose |
| --- | --- |
| `src/Main.cpp` | App entry point and main window |
| `src/MainComponent.*` | Window content, plug-in loading, state save/restore |
| `src/AudioEngine.*` | Audio device, `AudioProcessorPlayer` wiring, idle-sleep power assertion |
| `src/PluginHost.*` | Creating the Audio Unit instance from the bundled `.component` |
| `src/BundledAudioUnit.mm` | Registering the in-bundle AU factory with Core Audio |
| `src/MacNativeTitleBar.*` | Dark native title bar with a centred title |
| `scripts/` | Signing identity creation and bundle sealing |
