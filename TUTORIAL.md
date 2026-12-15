# SP1200 Chopper - get it into FL Studio

## 1. Update your GitHub repository
Open https://github.com/ottosmoke/sp1200 -> **Add file -> Upload files**. Drag in the *contents* of this folder:
`CMakeLists.txt`, `README.md`, and the `Source` folder (**including the new `Dsp.h`**). Overwrite the old files.
Commit. The workflow file `.github/workflows/build.yml` stays as it is (if missing, use "Create new file" and paste `build.yml.txt`).

## 2. Build
Repository -> **Actions** -> latest run. First build takes roughly 10-15 minutes (JUCE is downloaded). Green tick = done.
If red: open the run, click the failed step and send me the error text.

## 3. Download and install
Run page -> bottom "Artifacts" -> `SP1200-Chopper-VST3` (zip). Unzip, copy the `SP1200 Chopper.vst3` **folder or file** to
`C:\Program Files\Common Files\VST3`. In FL: Options -> Manage plugins -> Find installed plugins. Add it from the Plugin database -> Installed -> Instruments.

## 4. Using it
- Drag a sample onto the window (or **Load sample**). A spinner shows while it imports and converts to 12-bit/26.04 kHz.
- Default is **32 chops** spread across the whole sample. Red **Find samples** = chop on hits; **Beat chop** = tempo grid; **Random** = random points.
  **Chops** key cycles 8/16/24/32, **Beat grid** cycles slice length. Drag the chop markers to move them.
- Play from the MPK Mini: base note 36 = pad 1 (32 pads, banks A/B switch the 16 visible). The pressed chop lights up in the waveform.
- Play mode: Trigger (plays on past the chop while held), Gate (slice only while held), One-shot (whole slice).
- Tempo: follows FL; "Keep pitch" time-stretches without changing pitch. Use BPM /2 and x2 if detection is off. Key -/+ (or Up/Down arrows) transposes.
- **Sound:** 12-bit linear, 26.04 kHz, drop-sample capture and playback with no reconstruction filter (as on the real machine), auto input level so loud songs do not clip.
- **Attack / Release** knobs (Master Control): attack fades a chop in (0 to 400 ms), release sets how long it fades out after you let go of the pad (8 ms to 1.5 s). Double-click a knob to reset it.
- **BPM label** says "BPM (FL tempo)" when FL is sending its tempo, otherwise "BPM (manual)".
- **Crunch** knob has 5 notches: CLEAN (16 bit), **SP-1200 (default, the real machine: 12 bit)**, HOT, DIRTY, CRUSH. Double-click the knob to return to the SP-1200 notch. Noise Floor is very low by default.
- **Tempo fixes:** under *Sync* there are big **÷2**, **×2** and **DETECT** keys for the sample BPM. If the last chop tool was Beat Chop, ÷2/×2 redo the chops straight away.
- **Beat grid:** after loading, faint lines on the waveform show every beat the plugin found. **Shift+click** on a beat sets the downbeat (bar line, orange); Beat Chop then cuts on that bar. If the lines are off, try ÷2/×2 or DETECT.
- Several instances can be loaded and played together.

- **Zoom the waveform:** mouse wheel zooms at the cursor, Shift+wheel (or right-drag / Alt-drag) pans, the bar under the waveform is a draggable overview, and the -, +, FIT buttons at its top right also zoom. Chops can be set and dragged while zoomed.

## 5. Stem separation (bass / vocals / drums / keys)
The plugin has no AI model inside. It has two ways to get stems:
1. **FL Studio's own stem separator (easiest, nothing to install):** split the song in FL, export the stems, then drop the drums / bass / vocals / other files onto the plugin (same length as the main sample). Pick them with the Drums / Bass / Vocals / Keys keys.
2. **Separate stems key (needs Python once):**
   - Install Python from python.org/downloads. In the installer tick **"Add python.exe to PATH"**.
   - If Windows says "Python was not found": Settings > Apps > Advanced app settings > App execution aliases, turn OFF the two `python` entries, then reopen FL.
   - Open Command Prompt and run `pip install demucs` (about 2 GB, takes a few minutes).
   - Press **Separate stems**. The first run downloads the AI model; separating a song takes a few minutes on CPU.
   The plugin looks for Python in the usual install folders by itself and tells you exactly what is missing.

## If something is wrong
The plugin writes a log to `%TEMP%\SP1200_log.txt` (paste `%TEMP%` into Explorer). Send me its last lines. The LCD also shows the last MIDI note received (e.g. `N36`).

## Known limits
Not tested inside FL Studio itself yet - tell me what breaks.


## Tempo matching (v8)

- **Auto octave match** (OFF by default now, under the sync keys; use the half / double keys for deliberate half-time or double-time): the sample is stretched to the FL tempo using whichever of half / same / double of its detected BPM needs the least stretching. A 93 BPM loop in a 140 BPM project is played as 186 BPM (stretch 75%) instead of being slowed or sped by a huge factor.
- The label under it shows "Sample xx BPM > stretch yy %". Keep it between about 75% and 130% for clean quality.
- The beat grid and chops still use the BPM shown in the BPM box (the one you edit with the half/double keys). Auto octave only changes the stretch.
- The host tempo is read from FL automatically. If it says "BPM (manual)" the host gave no tempo, so set the BPM yourself.

## Level and Smooth playback (v9)

- Samples now load about 5 dB quieter (peak -6 dBFS before the Gain knob) and the master has a soft knee, so stacked voices cannot hard-clip.
- **Smooth playback** (on by default) interpolates between samples, which removes the harsh aliasing. Turn it off for the raw drop-sample SP-1200 grit. For the dirtiest sound use the Crunch notches (HOT, DIRTY, CRUSH).

## Changing the FL tempo (v10)
- Every chop now keeps its musical length: a one-beat chop stays one beat long at any project tempo (tested from 80 to 170 BPM).
- Right after a tempo change the timing follows at once; the pitch is briefly shifted (tape style) for about a second until the new stretch is ready, then it snaps back to the original pitch.
- Auto octave match is off by default. When it is on, it only switches to half or double speed when that is clearly better (more than about 28 % less stretching), so chops no longer jump to half-time while you move the tempo.

## Closer to the real SP-1200 (v11)
- Playback now works like the real machine when **Smooth playback is OFF**: a fixed 26.04 kHz DAC clock reads each sample address (truncated), holds it for one tick, then moves the address by the pitch ratio. Pitching up drops samples, pitching down repeats them, and nothing smooths the steps. Smooth ON is the softer, interpolated version.
- Not yet matched to the real hardware (no measurements or schematics available to me yet): the exact input anti-aliasing filter, the per-output filters, the SSM2044 filter on outputs 1 and 2, converter non-linearity and the noise spectrum. See SP1200-measurement-kit.zip.


## v12 - pitch steps from the service manual
The manual explains how the SP-1200 changes pitch: a 7-bit pitch number is added into an accumulator every channel cycle, and the sample address advances by 1 (or 2) plus the carry. So with "Smooth playback" OFF, the playback speed is now rounded to multiples of 1/128 and read drop-sample, as on the machine. With Smooth ON nothing changes. The new real filters from the manual are in the SP Master plugin, not in the chopper.
