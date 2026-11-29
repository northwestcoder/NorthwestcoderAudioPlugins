# NorthwestcoderAudioPlugins

Multi-plugin JUCE + CMake workspace sharing a single `JUCE/` submodule, with automated cross-platform builds for Windows (`VST3` + `Standalone`) and macOS Universal (`AU` + `VST3` + `Standalone`).

## Downloads & Releases

Pre-built Windows and macOS Universal distributables are published on the GitHub Releases page:

- **Releases:** https://github.com/northwestcoder/NorthwestcoderAudioPlugins/releases

Each release includes:
- **`NorthwestcoderAudioPlugins-Windows-Setup.exe`** — Windows installer (installs `VST3` plugins to `Common Files\VST3` and `Standalone` apps with Start Menu shortcuts)
- **`NorthwestcoderAudioPlugins-Windows-Portable.zip`** — Portable Windows archive containing `VST3/` and `Standalone/` folders
- **`NorthwestcoderAudioPlugins-macOS-Universal.dmg`** — Universal macOS disk image (`arm64` + `x86_64`) containing `AU/`, `VST3/`, and `Standalone/` bundles

## Included Plugins

- **`ArpeggiatorInTheStyleOf`** ([`plugins/ArpeggiatorInTheStyleOf`](plugins/ArpeggiatorInTheStyleOf)) — Style-driven MIDI arpeggiator effect (`AU` / `VST3` / `Standalone`) featuring artist-inspired rhythmic patterns, ornaments, ghost notes, live piano-roll ribbon visualization, and a built-in audition synth.
- **`DayInTheLife`** ([`plugins/DayInTheLife`](plugins/DayInTheLife)) — Orchestral crescendo generator that analyzes incoming audio/chord context and builds a multi-section orchestral swell toward a climax chord.
- **`DopplerSpace`** ([`plugins/DopplerSpace`](plugins/DopplerSpace)) — Moving-source Doppler and acoustic space processor that simulates realistic pitch shift, distance attenuation, air absorption, and room reflections as a sound source moves past the listener.
- **`PitchCraft`** ([`plugins/PitchCraft`](plugins/PitchCraft)) — Melodyne / Auto-Tune hybrid workstation combining a metered note-blob editor (`GRID`), a real-time formant-preserving pitch corrector (`LIVE`), and a DAW audio capture workflow (`TRANSFER`). See [`plugins/PitchCraft/README.md`](plugins/PitchCraft/README.md) for detailed usage.
- **`Syrinx`** ([`plugins/Syrinx`](plugins/Syrinx)) — Hybrid avian vocal/lead processor combining real-time YIN pitch/phrase tracking, a dual-voice syrinx resonator + onset chirp/trill modulator, a pitch-locked or call-and-response bird audio sampler (with 5 built-in presets and drag-and-drop audio loading), and an STFT spectral morph engine.

## Directory Structure

```text
NorthwestcoderAudioPlugins/
├── .github/workflows/      # GitHub Actions CI & automated release packaging
├── packaging/windows/      # Inno Setup script for the Windows .exe installer
├── CMakeLists.txt          # Root CMake config (loads JUCE once and discovers plugins/*)
├── JUCE/                   # Shared JUCE framework (Git submodule)
├── plugins/
│   ├── ArpeggiatorInTheStyleOf/
│   ├── DayInTheLife/
│   ├── DopplerSpace/
│   ├── PitchCraft/
│   └── Syrinx/
├── shared/                 # Optional shared DSP/UI headers or libraries across plugins
└── build/                  # CMake build output (gitignored)
```

## Build & Release Process (GitHub Actions)

We use GitHub Actions ([`.github/workflows/build.yml`](.github/workflows/build.yml)) to handle cross-platform compilation and packaging:

- **Continuous Integration (`main` pushes & PRs):** Runs `build-windows` (MSVC x64 Release, Inno Setup `.exe`, and portable `.zip`) and `build-macos` (Universal `arm64;x86_64` Release `.dmg`), uploading all outputs as workflow artifacts.
- **Automated Releases (`v*` tags):** Pushing a version tag triggers both platform builds and automatically publishes a GitHub Release with all distributables attached at https://github.com/northwestcoder/NorthwestcoderAudioPlugins/releases:
  ```bash
  git tag v1.0.0
  git push origin v1.0.0
  ```

## Building Locally

Clone with submodules:
```bash
git clone --recursive https://github.com/northwestcoder/NorthwestcoderAudioPlugins.git
cd NorthwestcoderAudioPlugins
```

Configure (only needed once or after adding a new plugin):
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

Build all plugins:
```bash
cmake --build build -j
```

Build a single plugin target (e.g., AU, VST3, or Standalone):
```bash
cmake --build build --target <PluginName>_AU -j
cmake --build build --target <PluginName>_VST3 -j
cmake --build build --target <PluginName>_Standalone -j
```

## Adding a New Plugin

1. Create `plugins/<PluginName>/CMakeLists.txt` and `plugins/<PluginName>/Source/`.
2. In `CMakeLists.txt`, call `juce_add_plugin(<PluginName> ...)` with a unique `PLUGIN_CODE` (4 chars), `BUNDLE_ID`, and `FORMATS ${PLUGIN_FORMATS}`.
3. Re-run `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release` and build with `cmake --build build --target <PluginName>_VST3 -j`.
