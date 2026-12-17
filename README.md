# VoxLock — Vocal Time, Pitch & Formant Alignment Plugin (Windows VST3 + macOS Apple Silicon AU/VST3)

**VoxLock** is a VocAlign-style vocal alignment studio plugin built with **C++20 + JUCE 8**. It automatically analyzes a reference **Guide** vocal and aligns one or more **Dub** vocal tracks (doubles, harmonies, ADR) in **timing**, **pitch**, and **formants** — with interactive guardrails so vocals stay natural instead of robotic.

---

## Core Engine
1. **Spectral Energy, Onset & YIN Pitch Analysis** (`Source/DSP/FeatureAnalyzer.h`)
   - 10 ms frame analysis with 8 log-spaced vocal spectral bands (`80 Hz – 10.5 kHz`), gain-normalized RMS energy, half-wave onset flux (locks consonants/plosives), and median-filtered YIN `f0` pitch tracking (`65–1100 Hz`).
2. **Constrained DTW Pattern Matching + Guardrails** (`Source/DSP/WarpPathSolver.h`)
   - Sakoe-Chiba **Max Shift** guardrail (`20–500 ms`), slope preference for natural phrasing, **Phrase Flex** (relaxes quiet breaths), **Gaussian Warp Smoothing** (prevents chorus/phasing artifacts), **Sync Points** (manual pin overrides), and **Protected Regions** (keeps vibrato/riffs 100% untouched).
3. **WSOLA Time-Warping + Pitch & Cepstral Formant Control** (`Source/DSP/VocalWarper.h`)
   - Stereo phase-locked **WSOLA** (Waveform Similarity Overlap-Add) keeps consonants crisp with zero phasey smear.
   - **Pitch Matching** (`Off`, `Unison Match`, `Smart Harmony`) with **Real-Cepstrum Formant Preservation & Formant Shift (`-12..+12 st`)**.

---

## Quick Start Workflows
- **1-Click Demo:** Click **`DEMO VOCAL`** to generate a mistimed & slightly detuned vocal phrase and watch/hear VoxLock lock it in immediately (click **`PLAY`** and switch **Audition Mode** to `Guide + Aligned` vs `Raw Dub`).
- **DAW Sidechain Capture (FL Studio, Ableton, Reaper, Logic Pro, Cubase):**
  1. Insert **VoxLock** on your **Dub** track.
  2. Route your **Guide** (lead vocal) to **VoxLock's Sidechain Input**.
  3. Click **`CAPTURE`**, play your section in the DAW, then click **`STOP`** — VoxLock aligns automatically and plays back locked to DAW transport!
- **Drag-and-Drop WAV / Export WAV:** Drop any `.wav/.aiff/.flac` onto the top **Guide** lane or middle **Dub** lane, tweak settings across up to **4 Dub Stack Slots**, and click **`EXPORT WAV`** to save a 24-bit aligned vocal file.
- **Interactive Guardrails:**
  - **+ SYNC PIN** (or `Alt + Drag` from Guide to Dub): Force-lock a specific syllable transient. Right-click to remove.
  - **+ PROTECT** (or `Shift + Drag`): Shade a region to keep original timing/phrasing untouched.
  - **Mouse Wheel**: Zoom waveform; double-click to reset zoom.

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
