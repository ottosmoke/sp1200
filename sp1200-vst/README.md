# SP1200 Chopper (VST3) - untested source

Requirements: Windows + Visual Studio 2022 (Desktop C++), CMake 3.22+, Git.

    cmake -B build
    cmake --build build --config Release

The first configure downloads JUCE. Copy the finished SP1200 Chopper.vst3 from build\SP1200Chopper_artefacts\Release\VST3 to C:\Program Files\Common Files\VST3.
In FL Studio: Options > Manage plugins > Find plugins, then add "SP1200 Chopper"
as an instrument. Play it from the MPK mini (notes 36-51 = bank A, 52-67 = bank B) and drag
the notes into the piano roll.

## No compiler? Build it online for free
1. Create a free GitHub account and a new empty repository.
2. Upload all files from this folder (keep the .github folder and Source folder).
3. Open the repository's "Actions" tab, wait for "Build VST3" to finish (about 10-15 minutes).
4. Open the finished run, download the artifact "SP1200-Chopper-VST3" and unzip it.
5. Copy the "SP1200 Chopper.vst3" folder to C:\Program Files\Common Files\VST3, then rescan plugins in FL Studio.

## Multiple instances
Each instance has its own voices, so you can load several in FL Studio (one per mixer track or channel)
and play them at the same time. Use "Base MIDI note" to give each instance its own note range if they
share one MIDI source. Mono/Poly applies per instance.

## Stems
Separate the song first (FL Studio's stem separation, Demucs or UVR), then drop the drums/bass/vocals/keys
files onto the plugin (file names containing drum, bass, vocal and key/other/piano/synth are recognised, or
pick the stem first). The Stem menu switches which stem the chops play. Stems are not saved in the FL project yet,
so reload them after reopening it.

## Trigger points
With "Trigger points (hold)" on (default), each chop is a trigger point: it plays on from its start, past the next
chop point, for as long as the pad/key is held (or to the end of the sample). Turn it off for hardware-style
slices (cut at the next point, 2.5 s max, 10 s memory).

## Beat chop
BEAT CHOP finds the beat phase, lays a grid at "Sample BPM" with the chosen division and snaps points to nearby
transients. Check/fix the Sample BPM first (BPM /2, x2).

## Keep pitch when stretching / key
On by default: the sample is time-stretched (WSOLA) to the host tempo and keeps its original pitch. The key
up/down buttons (or the Up/Down arrow keys while the plugin window has focus) shift the pitch by semitones while
the tempo stays locked. The display shows the detected key plus your shift. When tempo or key changes the stretch is
re-rendered after about half a second. Turn it off for the original tape-style behaviour (tempo and pitch move together).
