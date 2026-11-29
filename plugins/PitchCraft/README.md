# PitchCraft — Melodyne / Auto-Tune Hybrid

**PitchCraft** is an Audio Unit (`AU`) and Standalone pitch, timing, vibrato, and formant workstation built with JUCE. It combines a **Melodyne-style metered note-blob editor (`GRID`)** with a **real-time Auto-Tune processor (`LIVE`)** and a **DAW capture workflow (`TRANSFER`)**.

---

## Why Loaded Audio Might Not Play in Logic Pro (Important!)

When you insert PitchCraft as an Audio Unit (`aufx`) on an audio track in **Logic Pro** and load a WAV file inside PitchCraft:

1. **Logic Pro suspends audio processing (`processBlock`) on idle audio tracks** when Logic's own transport is stopped and no audio region is playing. Even if you click **PLAY** inside PitchCraft (so the button shows `PAUSE`), Logic isn't asking the plugin for audio buffers yet.
2. **How to hear PitchCraft in Logic Pro:**
   - **Option A (Play independently while Logic is stopped):** Enable **Input Monitoring (`I`)** on the Logic Pro audio track (or record-arm it), then click **PLAY** (or click any note blob) inside PitchCraft!
   - **Option B (Sync to Logic Pro's timeline):** Leave **`DAW SYNC`** checked and press **Spacebar (Play)** in Logic Pro. PitchCraft will follow Logic's playhead sample-for-sample (start your Logic playhead at Bar 1 if the loaded file starts at Bar 1).
   - **Option C (No DAW needed):** Launch the **PitchCraft Standalone** app (`build/plugins/PitchCraft/PitchCraft_artefacts/Release/Standalone/PitchCraft.app`), which keeps CoreAudio running continuously.
3. **Leading Silence Tip:** Some vocal comp files (including `RWAV Vocal COmping - RWAV Vocal Comp Lower Octave.wav`, which starts at ~17.35s) begin with several seconds of silence. PitchCraft now automatically parks the playhead right before the **first detected note** after loading, and you can click **`>1st`** anytime to jump straight to the first vocal phrase.

> If you press **PLAY** inside PitchCraft while Logic Pro's audio engine is asleep, PitchCraft will display an amber reminder banner at the top of the grid.

---

## Quick Start

1. **Load Audio (`GRID` Mode):**
   - Click **`LOAD AUDIO`**, drag-and-drop a `.wav` / `.aiff` / `.flac` / `.mp3` / `.m4a` file onto the grid, or click **`TEST SAMPLE`** (appears when `RWAV Vocal COmping - RWAV Vocal Comp Lower Octave.wav` is present).
   - Or capture audio directly from your DAW: click **`TRANSFER`**, press Play in your DAW across the vocal section, then click **`STOP REC`** to auto-analyze the captured audio into note blobs.
2. **Set Tempo & Key:**
   - Set **BPM** (defaults to `104.0 BPM`), **Time Sig** (`4/4`, `3/4`, `6/8`, `5/4`), and **Grid** (`1/1`..`1/16`, `Off`).
   - Click **`AUTO KEY`** to detect the vocal's Key & Scale automatically (e.g. `E Major`), or choose them manually. In-scale pitch rows and piano keys are highlighted on the grid.
3. **Global One-Click Macros:**
   - **`SNAP SCALE`**: Quantizes all notes (or selected notes) to the active Key & Scale.
   - **`TIGHTEN DRIFT`**: Flattens slow intonation sag (`Pitch Drift = 0%`) while preserving the singer's natural vibrato.
   - **`NO VIBRATO`**: Flattens fast vibrato (`Vibrato = 0%`) on all notes (or selected notes).
   - **`QUANTIZE`**: Snaps note start times to the active metered beat/subdivision grid.

---

## Modes & Controls

### Top Bar
- **`GRID` / `LIVE`**:
  - **`GRID`**: Plays and renders the loaded/transferred audio through your per-note Pitch, Timing, Vibrato, and Formant edits.
  - **`LIVE`**: Real-time Auto-Tune processor on incoming live audio. Uses **Key**, **Scale**, **RETUNE** speed, **PITCH**, **VIBRATO**, and **FORMANT**, and draws a live pitch trace across the grid.
- **`LOAD AUDIO` / `TEST SAMPLE` / `TRANSFER` / `EXPORT`**: Load files, load the bundled test sample, record DAW input onto the grid, or bounce your edited `GRID` track to a 24-bit `.wav`.
- **`|<` / `>1st` / `PLAY` / `LOOP` / `FOLLOW` / `DAW SYNC`**: Rewind to `0:00`, jump to first note, toggle playback, toggle loop, auto-scroll with playhead, or lock playback to DAW transport.
- **`? GUIDE`**: Opens the built-in interactive quick reference inside the plugin window.

### Edit Tools (Keys `1`–`5`)
- **`1` `PITCH`**: Drag a note blob vertically to shift pitch (snaps to scale; hold `Shift` for free microtonal cents). Drag left/right edges to adjust timing.
- **`2` `TIMING`**: Drag a note's body horizontally to move it in time (snaps to metered grid; hold `Shift` for free timing), or drag its left/right edges to stretch/compress duration.
- **`3` `VIBRATO`**: Drag vertically on a note to scale its vibrato depth (`0%` completely flat up to `200%` exaggerated). Hold **`Shift` + Drag** to adjust **Pitch Drift** (`0%` tight intonation center to `100%` natural drift). Double-click sets vibrato to `0%`.
- **`4` `FORMANT`**: Drag vertically to change vocal timbre without changing pitch (uses **4-iteration True-Envelope cepstral tracking** for natural throat/chest resonance):
  - **Lower formant (`-12 st` .. `0 st`)**: Deeper, chestier, **darker** timbre (blobs tint indigo/blue).
  - **Higher formant (`0 st` .. `+12 st`)**: Brighter, nasal, **shrill** timbre (blobs tint coral/magenta).
- **`5` `SPLIT` + `MERGE`**: Click inside any note blob with **`SPLIT`** to cut it into two independent notes. Select adjacent notes and click **`MERGE`** to combine them.

### DSP Engine Highlights
- **Transient Phase Reset:** Broadband/high-frequency spectral flux spikes reset synthesis phases on consonant attacks (`t`, `p`, `k`) to prevent 42 ms FFT smearing.
- **Harmonic vs. Breath/Sibilance Separation:** Spectral peaks are pitch/formant-shifted while broadband air and high-frequency sibilance remain unpitched at their original frequencies.
- **True-Envelope Formants:** Iterative cepstral envelope estimation prevents inter-harmonic valleys from pulling down vocal formant peaks.

### Bottom Inspector & Hybrid Knobs
- **Selected Note Inspector (Left)**: Fine sliders for **`NOTE PITCH`** (`st`), **`PITCH DRIFT`** (`%`), **`NOTE VIBRATO`** (`%`), **`NOTE FORMANT`** (`st`), and **`RESET NOTE`**.
- **Global Hybrid Knobs (Right)**:
  - **`RETUNE`** (`0–150 ms`): Auto-Tune correction speed in `LIVE` mode (`0 ms` = instant hard-tune).
  - **`PITCH`** (`-12..+12 st`): Global pitch offset layered on top of all notes (or live input).
  - **`DRIFT`** (`0–100%`): Global slow pitch-drift multiplier (tighten wandering pitch while keeping vibrato).
  - **`VIBRATO`** (`0–200%`): Global vibrato multiplier across the track or live voice.
  - **`FORMANT`** (`-12..+12 st`): Global formant shift (`Dark` to `Shrill`).
  - **`MIX`** (`0–100%`): Wet/dry blend.
  - **`OUTPUT`** (`-24..+12 dB`): Master output trim.

---

## Mouse & Keyboard Shortcuts
| Action | Shortcut |
|---|---|
| Play / Pause | `Space` |
| Select Tools (Pitch / Timing / Vibrato / Formant / Split) | `1`, `2`, `3`, `4`, `5` |
| Undo / Redo | `Cmd+Z` / `Cmd+Shift+Z` |
| Select All Notes | `Cmd+A` |
| Multi-Select | Drag marquee box, or `Cmd+Click` notes |
| Fine (un-snapped) Pitch or Timing Drag | Hold `Shift` while dragging |
| Move Timing while in Pitch Tool | Hold `Option/Alt` + horizontal drag |
| Double-Click Note | Snap to scale (`Pitch`), `0%` (`Vibrato`), or reset (`Formant`/`Timing`) |
| Audition Single Note | Click a note blob while paused |
| Seek Playhead / Pan Overview | Click/drag Bar Ruler or top Waveform Minimap |
| Scroll Time / Pitch | Mouse Wheel / `Shift+Wheel` |
| Zoom Horizontal / Vertical | `Cmd+Wheel` / `Option+Wheel` (or `+` / `-` / `FIT`) |
