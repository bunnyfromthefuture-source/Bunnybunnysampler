# Sample Player '94

A VST3 sample-playback instrument that revives the 1994 Digidesign **SampleCell** CD library (`Samples94`).
Two instrument slots, velocity layers with crossfade, sustain loops with tails / release loops, release-trigger
support, articulation switching (menu, key-switch or mod wheel), ADSR envelope with an Early/Natural/Late KNEE
fade-out, output meters, per-instrument presets (Documents/Sample Player '94/Presets), and a full sample-map viewer.

The plugin file is called **Sample Player '94.vst3** (same naming pattern as Sample Player '87: the internal
static library gets a plain name in `CMakeLists.txt` so MSBuild accepts the apostrophe).

## 1. Build it with GitHub (no programming needed)

1. Create a free account at github.com and press **New repository** (name: `SamplePlayer94`, Private is fine).
2. On the new repository page press **uploading an existing file**, drag in **everything inside this
   folder** (keep the folder structure: `Source`, `Assets`, `Resources`, `tools`, `CMakeLists.txt`,
   and the hidden `.github` folder). If your browser refuses to upload hidden folders, use
   *Add file > Create new file*, type `.github/workflows/build.yml` as the name and paste in that file's text.
   Press **Commit changes**.
3. Open the **Actions** tab. A run called *Build Sample Player '94* starts by itself
   (or press *Run workflow*). It takes about 10-15 minutes for the first run (JUCE is downloaded).
4. When both jobs (Windows, macOS) show a green tick, open the run and download the artifacts at the bottom:
   `SamplePlayer94-Windows-VST3` and `SamplePlayer94-macOS-VST3` (zip files).
5. If a job is red, open it, copy the last ~40 lines of the log and send them to me - I will fix the code.

## 2. Install

Samples and plug-in live side by side in the VST3 folder:

| | Plug-in | Samples |
|---|---|---|
| Windows | `C:\Program Files\Common Files\VST3\Sample Player '94.vst3` | `C:\Program Files\Common Files\VST3\Samples94\` |
| macOS | `/Library/Audio/Plug-Ins/VST3/Sample Player '94.vst3` (or the same path inside your `~/Library`) | `/Library/Audio/Plug-Ins/VST3/Samples94/` (or inside `~/Library`) |

* **Samples94.zip has no top folder** - create a folder named `Samples94` and extract *into* it, so you get
  `Samples94\KEYBOARD\PIANO\...`, `Samples94\SYNTHS\...` etc. (A doubled `Samples94\Samples94` is tolerated.)
* The plug-in looks only for a folder named exactly `Samples94` (never `Samples`, which may belong to another
  plugin): first next to itself, then a path written in `Documents/Sample Player '94/samples_path.txt`, then the
  standard VST3 folders. If none is found a warning window shows where it expects the folder, with a RETRY button.
* macOS: if the plug-in is blocked, run `xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/VST3/Sample Player '94.vst3"` in Terminal.
* Click the status display at the top of the plug-in to see which folder was found.
* Re-scan plug-ins in your DAW. It appears as an instrument called *Sample Player '94*.

## 3. What is in this folder

| Path | Purpose |
|---|---|
| `Source/Core/` | JUCE-free engine: JSON reader, library model, voices, loops, envelope (unit-tested on the real samples) |
| `Source/*.cpp/h` | JUCE plug-in: processor, GUI, presets, map viewer |
| `Resources/Samples94_map.json` | the instrument map (also embedded in the plug-in) |
| `tools/generate_map.py` | regenerates the map from the sample folder (`python3 generate_map.py <Samples94> out.json`) |
| `tests/test_engine.cpp` | offline renderer used to verify pitch, loops and release |
| `Manual.pdf` | user manual |

If you put an edited `Samples94_map.json` inside your `Samples94` folder, the plug-in uses it instead of
the embedded one - handy for fixing a root note or renaming an instrument.

## Licences
JUCE is used under its own licence (AGPLv3 / commercial; see juce.com/legal). Fonts: Fira Sans and Anonymous Pro (SIL OFL, files in `Assets`).
The sample library is not part of this project and is not redistributed here.
