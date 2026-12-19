# VoxLock 2.2 — Vocal Time, SmartPitch & Formant Alignment Plugin (Windows VST3 + macOS Apple Silicon AU/VST3)

**VoxLock 2.2** is a modern vocal alignment studio plugin built with **C++20 + JUCE 8**, modeled around pro vocal-alignment workflows — with **zero external file uploading required** inside your DAW.

> **New to VoxLock in your DAW?** Read the step-by-step **[HOW_TO_USE_IN_DAW.md](HOW_TO_USE_IN_DAW.md)** guide (also built right into the plugin via the **`? HOW TO USE`** button!).

## Real-World Screenshots

### 3-Lane Waveform Alignment, Guide Overlay & SmartPitch Contour
![VoxLock Waveform Alignment & SmartPitch Contour](docs/screenshots/voxlock-waveform.png)

### Energy Profile Overlay Mode (Guide vs Raw Dub vs Aligned Output)
![VoxLock Energy Profile Overlay](docs/screenshots/voxlock-energy.png)

---

## What's New in VoxLock 2.2
1. **Multi-Clip DAW Timeline Auto-Follow (`FOLLOW DAW` + 12 Timeline Clip Slots)**
   - Capture multiple sections across your entire song (Verse 1, Chorus 1, Verse 2, Bridge, etc.) — VoxLock automatically stores each section in its own Clip Slot (`CLIP 1 [0:15-0:34]`, `CLIP 2 [0:48-1:08]`, up to **12 clips**) along with its own Guide, Dub, Aligned audio, and exact DAW timeline range.
   - With **`FOLLOW DAW`** enabled (on by default), whenever you click, scrub, or jump back in your DAW timeline to an earlier captured clip, **VoxLock automatically switches the displayed waveform to that clip and snaps the gold playhead cursor directly to your DAW position**!
   - Re-capturing over an existing clip updates that clip in place (no duplicate slots); clicking `<` / `>` or the Clip dropdown lets you browse any captured clip manually.
2. **Pro Waveform Zoom In/Out & Overview Pan Scrollbar**
   - Dedicated toolbar buttons right above the waveform: **`-`** (Horizontal Zoom Out), **`FIT` / live `2.4x`** (Reset Zoom), **`+`** (Horizontal Zoom In), **`V-`** / **`V+`** (Vertical Waveform Height Zoom `0.5x–6.0x`).
   - Interactive **bottom Overview Pan Scrollbar** showing your zoomed window & live gold playhead tick — click or drag to pan smoothly across long captures.
   - Full mouse & trackpad gestures: **Mouse Wheel** zooms horizontally under cursor, **`Shift + Wheel`** (or trackpad horizontal swipe) pans, **`Ctrl/Cmd + Wheel`** zooms waveform height vertically, and **Double-Click** resets to `FIT`.

## Highlights from VoxLock 2.1
1. **1-Click DAW Auto-Capture (Auto-Start & Auto-Stop on DAW Play/Stop)**
   - Arm **`CAPTURE`**, press **Play** in your DAW across the vocal section, press **Stop** — VoxLock automatically starts recording with DAW playback, stops the instant your DAW stops, and aligns immediately!
   - Live **`DUB IN` / `GUIDE SC` / `LINK GUIDE`** signal LEDs right next to `CAPTURE` show instantly when both DAW tracks are connected and receiving audio.
2. **VoxLock Link Mode — Zero Sidechain Wiring Required (`Source/DSP/VoxLockLinkHub.h`)**
   - Put VoxLock on your **Lead Vocal** (`Mode: Link GUIDE Send` — passes audio straight through untouched) and on any **Dub / Harmony** tracks (`Mode: Link DUB Align`).
   - Click **`CAPTURE`** on **any one** of them to arm all linked instances simultaneously, press Play → Stop in your DAW once, and every Dub track automatically receives the Guide with sample-accurate DAW timeline synchronization and aligns itself!
3. **Drag Aligned Audio Directly to Your DAW (`DRAG WAV -> DAW`) + In-Plugin `? HOW TO USE` Guide**
   - Drag the **`DRAG WAV -> DAW`** button directly onto any DAW audio track to drop a 24-bit aligned WAV clip without manual file saving/importing.
   - Click **`? HOW TO USE`** anytime inside the plugin for tabbed setup steps for FL Studio, Ableton Live, Logic Pro, Reaper, Cubase/Nuendo, and Studio One.

## Core Engine (VoxLock 2.0 + 2.1)
1. **SmartAlign Phrase-Island Matching (`Source/DSP/WarpPathSolver.h`)**
   - Automatically detects voiced/active phrase islands in both Guide and Dub so partial doubles, extra ad-libs, or silence gaps align phrase-by-phrase without stretching across silence.
2. **VocAlign-Style Alignment Rules & Max Difference Deadbands**
   - 5 Alignment Rules: `Low Flexibility`, `Normal Flexibility`, `High Flexibility`, `Max Compression`, and `Max Expansion`.
   - True **Max Timing Difference (`0–150 ms`)** and **Max Pitch Difference (`0–100 ct`)** deadbands keep natural human feel inside the tolerance window and smoothly pull outliers back without robotic phasing.
3. **SmartPitch Unison vs Harmony Engine (`Source/DSP/VocalWarper.h`)**
   - `Off (Timing Only)`
   - `Match All to Guide`
   - `SmartPitch: Unison Only` — locks notes within `±1.85 st` of the Guide while leaving intentional harmonies (3rds, 5ths, octaves) untouched!
   - `SmartPitch: Unison + Tune Harmonies` — locks unison phrases to the Guide AND gently snaps harmony notes to the nearest semitone!
   - Real-cepstrum **Formant Lock** + **Formant Shift (`-12..+12 st`)**.
4. **Process Group Link + 12-Clip Timeline Stack + Undo / Redo**
   - With **`GROUP LINK`** enabled, any parameter change re-aligns all loaded clip slots simultaneously.
   - Built-in **`UNDO` / `REDO`** history covers parameter tweaks, Sync Pins, and Protected Areas.
5. **3 Live Visual Views + Validated Sync Pins + Per-Mode Protected Areas**
   - Switch instantly between **`WAVEFORM`** (with Gold Guide outline superimposed over Aligned Dub), **`ENERGY`** (Guide vs Raw Dub vs Aligned dB contour overlay), and **`PITCH`** (full-focus SmartPitch semitone grid).
   - Conflicting/impossible **Sync Pins** automatically highlight with a dashed red warning + `X` badge.
   - Right-click any **Protected Area** to switch between **Protect Timing + Pitch**, **Protect Timing Only**, **Protect Pitch Only**, or **Delete**.
6. **3 Live Studio Themes + Non-Blocking GitHub Update Sniffer**
   - Switch live between **Dark: Obsidian Neon**, **Light: Arctic White**, and **Dark: Blood Metal** (persisted in DAW session state).
   - Automatic background check against `honkamies/voxlock` GitHub Releases (`v2.2.0 OK` / `UPDATE vX.Y.Z` one-click pill).

---

## Quick Start Workflows
- **1-Click Demo:** Click **`DEMO`** to load a built-in Guide + mistimed Unison Dub (`DUB 1`) + mistimed Major-3rd Harmony Dub (`DUB 2`). Click **`PLAY`** and switch between `DUB 1` and `DUB 2` or toggle **`WAVEFORM` / `ENERGY` / `PITCH`**!
- **DAW Sidechain Capture (FL Studio, Ableton, Reaper, Logic Pro, Cubase):**
  1. Insert **VoxLock** on your **Dub** track.
  2. Route your **Guide** (lead vocal) to **VoxLock's Sidechain Input**.
  3. Click **`CAPTURE`**, play your section in the DAW, then click **`STOP`** — VoxLock aligns automatically and plays back locked to DAW transport.
- **Drag-and-Drop WAV / Export WAV:** Drop any `.wav/.aiff/.flac` onto the top **Guide** lane or middle **Dub** lane and click **`EXPORT`** to save a 24-bit aligned vocal file.

---

## Pre-Built Downloads (Windows x64 & macOS Apple Silicon M-Series)
Download the latest compiled builds from the **[GitHub Releases](https://github.com/honkamies/voxlock/releases)** page:
- **Windows x64:** `VoxLock-Windows-x64-VST3.zip` (includes `VoxLock.vst3`, `VoxLock.exe`, and `install_vst3_windows.bat` — right-click → **Run as administrator** to install into `C:\Program Files\Common Files\VST3\`).
- **macOS Apple Silicon (M1/M2/M3/M4 `arm64`):** `VoxLock-macOS-AppleSilicon-arm64-AU-VST3.zip` (includes `VoxLock.component` AU, `VoxLock.vst3`, and `VoxLock.app`):
  - Copy `VoxLock.component` → `~/Library/Audio/Plug-Ins/Components/`
  - Copy `VoxLock.vst3` → `~/Library/Audio/Plug-Ins/VST3/`
  - If macOS quarantine blocks the downloaded bundle, run:
    ```bash
    xattr -cr ~/Library/Audio/Plug-Ins/Components/VoxLock.component ~/Library/Audio/Plug-Ins/VST3/VoxLock.vst3
    ```

## Building From Source on Apple Silicon Mac
```bash
chmod +x build_macos_arm64.sh
./build_macos_arm64.sh --install
```
Compiles native `arm64` **`VoxLock.component` (AU)** + **`VoxLock.vst3`** + **`VoxLock.app`**, verifies all DSP tests, ad-hoc signs them, and installs directly into `~/Library/Audio/Plug-Ins/`.
