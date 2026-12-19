# VoxLock 2.2 — How to Use Directly Inside Your DAW (No External File Uploads!)

**You NEVER need to export or upload WAV files from outside your DAW.**  
VoxLock reads tracks directly inside your DAW in **two easy ways** — pick whichever feels fastest in your workflow:

---

## Method 1: Sidechain Mode (Best for 1 Lead + 1 Dub Track)

Uses **1 instance of VoxLock** on your Dub track, reading your Lead vocal through the DAW's Sidechain bus.

### Quick Steps (Every DAW)
1. Insert **VoxLock** on your **Dub** track.  
   Keep the top-left Mode dropdown on **`Mode: Sidechain (2-Track)`**.
2. Route your **Lead Vocal (Guide)** track to VoxLock's **`Guide Sidechain`** input (see your DAW below).  
   - Check the live signal LEDs right next to `CAPTURE`: when both tracks play, **`DUB IN: LIVE`** and **`GUIDE SC: LIVE`** light up green!
3. Click **`CAPTURE (2-TRK)`** in VoxLock (it switches to amber **`ARMED: HIT PLAY`**).
4. Press **Play (Spacebar)** in your DAW across the vocal section, then press **Stop (Spacebar)** when the phrase finishes.
   - **VoxLock auto-starts when your DAW plays, auto-stops when your DAW stops, and aligns immediately!**
5. Press **Play** in your DAW normally — your aligned Dub now plays back locked to your DAW timeline!

### Sidechain Routing by DAW

#### FL Studio
1. Insert **VoxLock** on your **Dub** Mixer track.
2. Click your **Lead Vocal** Mixer track → right-click the small upward arrow at the bottom of your **Dub** Mixer track → select **Sidechain to this track**.
3. Open **VoxLock** → click the top-left **Gear Icon** (Wrapper Settings) → **Processing** tab → under **Connections / Inputs**, set **`Guide Sidechain`** (`2`) to your Lead Vocal track number.
4. Click **`CAPTURE (2-TRK)`** → press Play → press Stop in FL Studio.

#### Ableton Live
1. Insert **VoxLock** on your **Dub** audio track.
2. In the Ableton device title bar at the bottom of the screen, open the **Sidechain** dropdown and select your **Lead Vocal** track (`Pre FX` or `Post FX`).
3. Click **`CAPTURE (2-TRK)`** → press Spacebar (Play) → press Spacebar (Stop).

#### Logic Pro (macOS Apple Silicon AU)
1. Insert **VoxLock (AU)** on your **Dub** audio track.
2. Look at the **top-right corner of Logic Pro's grey plugin window header** (above VoxLock's own interface): click **`Side Chain: None`** → **Audio** → select your **Lead Vocal** track (or Lead Bus).  
   *(Upgrading from v1.0 / v2.0? Go to **Logic Pro → Settings → Plug-In Manager**, select **VoxLock**, and click **Reset & Rescan Selection** so Logic refreshes the enabled Side Chain bus!)*
3. Click **`CAPTURE (2-TRK)`** → press Spacebar (Play) → press Spacebar (Stop).

#### Reaper
1. Insert **VoxLock** on your **Dub** track.
2. Click and drag the **ROUTE** button from your **Lead Vocal** track and drop it directly onto the **VoxLock** plugin window! Reaper automatically routes your Lead to channels `3/4` (`Guide Sidechain`).
3. Click **`CAPTURE (2-TRK)`** → press Spacebar (Play) → press Spacebar (Stop).

#### Cubase / Nuendo
1. Insert **VoxLock** on your **Dub** track.
2. Click the **Activate Side-Chain** button in the top header of the plugin window → click **Set Up Side-Chain Routing** → **Add Side-Chain Source** → select your **Lead Vocal** track.
3. Click **`CAPTURE (2-TRK)`** → press Play → press Stop.

#### Studio One
1. Insert **VoxLock** on your **Dub** track.
2. Click **Sidechain** in the plugin header bar → check the box next to your **Lead Vocal** track.
3. Click **`CAPTURE (2-TRK)`** → press Play → press Stop.

---

## Method 2: VoxLock Link Mode (ZERO Sidechain Wiring! Best for Vocal Stacks)

Don't want to configure sidechain routing at all, or aligning **multiple Dubs & Harmonies at once**?  
Use VoxLock's built-in **Cross-Track Link Hub**:

1. Put **VoxLock** on your **Lead Vocal (Guide)** track and switch its top-left Mode dropdown to:  
   **`Mode: Link GUIDE Send`**  
   *(Your Lead Vocal passes straight through untouched at 0 dB.)*
2. Put **VoxLock** on your **Dub 1, Dub 2, Harmony L, Harmony R** track(s) and switch their Mode dropdown to:  
   **`Mode: Link DUB Align`**
3. Click **`CAPTURE`** on **ANY ONE** of the linked VoxLock plugins — **all linked VoxLock instances in your project arm together automatically!**
4. Press **Play (Spacebar)** in your DAW across the chorus/verse, then press **Stop (Spacebar)**.
   - The Lead instance automatically broadcasts the Guide vocal (with exact DAW sample timestamp).
   - Every Dub/Harmony instance automatically receives the Guide, syncs sample-accurately to your DAW timeline, and aligns itself!
5. Press **Play** in your DAW — your entire vocal stack plays back locked tight!

---

## Multi-Clip DAW Timeline Auto-Follow & Waveform Zoom (New in v2.2)

- **Capture Multiple Sections Across Your Song (Up to 12 Clips):**  
  Capture Verse 1, then move later in your DAW and capture Chorus 1, Verse 2, etc. VoxLock automatically saves each section into its own clip slot (`CLIP 1 [0:15-0:34]`, `CLIP 2 [0:48-1:08]`) without overwriting earlier clips. Re-capturing over an existing clip updates that clip in place.
- **Jump Back to Any Earlier Clip Automatically (`FOLLOW DAW`):**  
  Keep **`FOLLOW DAW`** lit green in the toolbar. Whenever you click, scrub, or play back in your DAW to an earlier captured clip, **VoxLock automatically switches its waveform display to that clip and moves the gold playhead cursor to your exact DAW position**!
- **Zoom In/Out & Pan the Waveform:**
  - Use the toolbar buttons: **`-`** (Zoom Out), **`FIT`** / live **`2.4x`** (Reset), **`+`** (Zoom In), **`V-`** / **`V+`** (Vertical waveform height zoom).
  - Use **Mouse Wheel** to zoom horizontally under your cursor, **`Shift + Wheel`** (or horizontal trackpad swipe) or the **bottom Overview Scrollbar** to pan left/right, **`Ctrl/Cmd + Wheel`** to zoom vertically, and **Double-Click** to reset to `FIT`.

---

## Committing / Printing Your Aligned Vocal Back to a DAW Track

You have two fast ways to print your aligned vocal once you love how it sounds:
1. **Drag Directly to DAW:** Click and drag the **`DRAG WAV -> DAW`** button in VoxLock straight onto an audio track in your DAW — it drops a clean 24-bit WAV clip immediately!
2. **Freeze / Bounce in Place:** Because VoxLock plays back aligned audio locked to your DAW's timeline position, your DAW's normal **Freeze / Consolidate / Bounce in Place / Render Track** prints the aligned vocal directly onto the track.

---

## Quick Tuning & Guardrail Tips

- **Keep Doubles Natural (No Robotic Phasing):** Start with **`MAX DIFF` = 8–20 ms** and **`TIGHTNESS` = 80–92%**. Only push `MAX DIFF` to `0 ms` / `TIGHTNESS` to `100%` when you want ultra-tight pop/metal unison lock.
- **Harmonies (SmartPitch):**
  - **`SmartPitch: Unison Only`** locks unison notes within ±1.85 semitones of the Guide while leaving intentional harmonies (3rds, 5ths, octaves) completely untouched.
  - **`SmartPitch: Unison + Tune Harm.`** locks unison phrases to the Guide AND gently tunes harmony notes to the nearest semitone!
- **Stubborn Syllable? Add a Sync Pin:** Click **`+ PIN`** (or hold `Alt` and drag from Guide to Dub) to lock a specific consonant/transient. Right-click near a pin to delete it. A red dashed `X` warns if a pin conflicts with another pin.
- **Protect Vibrato or Ad-Libs:** Click **`+ PROTECT`** (or hold `Shift` and drag across the waveform). **Right-click** inside any Protected Area to switch between **Timing + Pitch**, **Timing Only**, **Pitch Only**, or **Delete**.
- **Switch Views Anytime:** Toggle **`WAVEFORM`** (with Gold Guide outline over Aligned Dub), **`ENERGY`** (VocAlign-style dB contour overlay), or **`PITCH`** (full semitone note grid).

---

## Troubleshooting

- **"GUIDE SC: NOT ROUTED" stays dim in Sidechain Mode:** Your DAW hasn't enabled VoxLock's secondary Sidechain input bus yet. Follow the 2-step DAW setup above — OR switch to **Method 2 (`Link GUIDE Send` / `Link DUB Align`)** which needs zero sidechain setup!
- **Captured audio didn't start recording:** When `ARMED: HIT PLAY` is showing, press **Play** in your DAW. VoxLock automatically starts recording the moment DAW playback begins and auto-stops & aligns when DAW playback stops.
- **Need help while inside your DAW?** Click **`? HOW TO USE`** in the top bar of VoxLock anytime to open this guide right inside the plugin window!
