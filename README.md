# NorthwestcoderAudioPlugins

Multi-plugin JUCE + CMake workspace sharing a single `JUCE/` checkout.

## Included Plugins

- `plugins/ArpeggiatorInTheStyleOf` — Style-driven MIDI arpeggiator (`ArpeggiatorInTheStyleOf`)
- `plugins/DayInTheLife` — Orchestral crescendo generator (`DayInTheLife`)
- `plugins/DopplerSpace` — Moving source Doppler + acoustic space processor (`DopplerSpace`)
- `plugins/PitchCraft` — Pitch, timing, vibrato, and formant workstation (`PitchCraft`)

## Directory Structure

```text
NorthwestcoderAudioPlugins/
├── CMakeLists.txt          # Root CMake config (loads JUCE once and discovers plugins/*)
├── JUCE/                   # Shared JUCE framework
├── plugins/
│   ├── ArpeggiatorInTheStyleOf/
│   ├── DayInTheLife/
│   ├── DopplerSpace/
│   └── PitchCraft/
├── shared/                 # Optional shared DSP/UI headers or libraries across plugins
└── build/                  # CMake build output
```

## Build Commands

Configure (only needed once or after adding a new plugin):
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

Build all plugins:
```bash
cmake --build build -j
```

Build a single plugin target (e.g., AU or Standalone):
```bash
cmake --build build --target <PluginName>_AU -j
cmake --build build --target <PluginName>_Standalone -j
```

## Adding a New Plugin

1. Create `plugins/<PluginName>/CMakeLists.txt` and `plugins/<PluginName>/Source/`.
2. In `CMakeLists.txt`, call `juce_add_plugin(<PluginName> ...)` with a unique `PLUGIN_CODE` (4 chars) and `BUNDLE_ID`.
3. Re-run `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release` and build with `cmake --build build --target <PluginName>_AU -j`.
