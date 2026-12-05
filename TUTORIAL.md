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
The plugin does not contain an AI model. Two options:
1. **FL Studio's own stem separator**: export stems, then drop the drums/bass/vocals/other files on the plugin (same length as the main sample). Pick them with the Drums/Bass/Vocals/Keys keys.
2. **Separate stems** key: needs Python and Demucs installed once: `pip install demucs` (also needs ffmpeg). Then the key runs it for you (slow on CPU, minutes per song).

## If something is wrong
The plugin writes a log to `%TEMP%\SP1200_log.txt` (paste `%TEMP%` into Explorer). Send me its last lines. The LCD also shows the last MIDI note received (e.g. `N36`).

## Known limits
Not tested inside FL Studio itself yet - tell me what breaks.
