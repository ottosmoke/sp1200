# Get SP1200 Chopper into FL Studio (no programming tools needed)

GitHub builds the plugin for you on its own Windows computer, free. You only need a browser.
Takes about 20 minutes the first time, mostly waiting.

## Part 1 - Put the code on GitHub
1. Go to https://github.com and click **Sign up** (or sign in). A free account is enough.
2. Click the **+** at the top right, then **New repository**.
3. Name it `sp1200-chopper`, choose **Public** (free builds are unlimited for public repos), and click **Create repository**.
4. Unzip `sp1200-vst.zip` on your computer. You should see: `CMakeLists.txt`, `README.md`, `TUTORIAL.md`, a `Source` folder and a `.github` folder.
5. On the new repository page click **uploading an existing file**.
6. Select everything inside the unzipped folder and drag it into the browser window. Include the `Source` folder.
   (If you can't see `.github`, that's fine, do step 8 instead.)
7. Wait for the upload bar to finish, then click **Commit changes**.
8. Check that the repository has a `.github/workflows/build.yml` file. If it doesn't:
   click **Add file > Create new file**, type `.github/workflows/build.yml` as the name
   (typing each `/` makes a folder), paste the contents of `build.yml.txt` from the download, and click **Commit changes**.

## Part 2 - Let GitHub build it
1. Open the **Actions** tab of your repository. A run called **Build VST3** starts by itself
   (if GitHub asks you to enable workflows, click the green button).
2. Wait 10-15 minutes. A yellow dot means building, a green tick means done, a red cross means an error.
3. **Red cross?** Click the run, click the failed step, copy the red error lines and send them to me. I'll fix the code and you upload the fixed file.
4. Green tick: click the run, scroll to **Artifacts** at the bottom and click **SP1200-Chopper-VST3** to download a zip.

## Part 3 - Install into FL Studio
1. Unzip the download. Inside is a folder named **SP1200 Chopper.vst3**.
2. Copy that whole folder to `C:\Program Files\Common Files\VST3` (Windows asks for administrator permission, click Continue).
3. Open FL Studio: **Options > Manage plugins**, click **Find installed plugins** (make sure the VST3 folder is listed in plugin search paths and "Verify plugins" is ticked).
4. In the channel rack click **+ > Instruments**, then add **SP1200 Chopper** (also listed under Plugin database > Installed > Generators / VST3).
   If Windows SmartScreen or your antivirus warns about an unknown plugin, that's because it is unsigned and brand new; allow it.

## Part 4 - Use it
1. Drag an audio file (wav, mp3, flac...) onto the plugin window, or press **LOAD**.
2. It detects the BPM and key and auto-chops. Use **FIND SAMPLES** (hits), **BEAT CHOP** (grid) or **SET RANDOM**.
   Click the waveform to set the selected pad's chop point, drag any marker to move it.
3. The sample follows the project tempo and keeps its original pitch. **BPM /2** and **BPM x2** fix a wrong tempo guess. The key arrows (or the Up/Down keys) shift the pitch.
4. Play it from your MPK mini: bank A = notes 36-51, bank B = notes 52-67 (FL shows note 36 as C3).
   In FL, select the plugin channel and make sure your MPK mini is set as a MIDI input (Options > MIDI settings). Press record and the notes land in the piano roll.
5. Several copies: add another **SP1200 Chopper** channel, and change **Base MIDI note** if two copies share one controller.
6. Stems: split the song first (FL Studio's stem separation, Demucs or UVR), then drop the drums/bass/vocals/keys files onto the plugin and pick the stem from the menu.

## Notes
- Nothing here has been run in FL Studio yet. Please tell me what misbehaves and I'll fix it.
- To update later: change a file on GitHub (or upload a new one over it), commit, and a new build starts automatically.
