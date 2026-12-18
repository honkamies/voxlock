# VoxLock 2.0 — Vocal Time, SmartPitch & Formant Alignment Plugin (Windows VST3 + macOS Apple Silicon AU/VST3)

**VoxLock 2.0** is a modern vocal alignment studio plugin built with **C++20 + JUCE 8**, modeled around pro vocal-alignment workflows (SmartAlign phrase-island matching, SmartPitch unison/harmony separation, Max Timing/Pitch Difference deadbands, Process Groups, Energy Profile overlays, and Timing/Pitch Protected Areas).

---

## What's New in VoxLock 2.0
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
4. **Process Group Link + Multi-Dub Stack (`DUB 1–4`) + Undo / Redo**
   - With **`GROUP LINK`** enabled, any parameter change re-aligns all loaded Dub slots simultaneously.
   - Built-in **`UNDO` / `REDO`** history covers parameter tweaks, Sync Pins, and Protected Areas.
5. **3 Live Visual Views + Validated Sync Pins + Per-Mode Protected Areas**
   - Switch instantly between **`WAVEFORM`** (with Gold Guide outline superimposed over Aligned Dub), **`ENERGY`** (Guide vs Raw Dub vs Aligned dB contour overlay), and **`PITCH`** (full-focus SmartPitch semitone grid).
   - Conflicting/impossible **Sync Pins** automatically highlight with a dashed red warning + `X` badge.
   - Right-click any **Protected Area** to switch between **Protect Timing + Pitch**, **Protect Timing Only**, **Protect Pitch Only**, or **Delete**.
6. **3 Live Studio Themes + Non-Blocking GitHub Update Sniffer**
   - Switch live between **Dark: Obsidian Neon**, **Light: Arctic White**, and **Dark: Blood Metal** (persisted in DAW session state).
   - Automatic background check against `honkamies/voxlock` GitHub Releases (`v2.0.0 OK` / `UPDATE vX.Y.Z` one-click pill).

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
