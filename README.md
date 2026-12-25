# HolySheet

A VST3 / AU / LV2 plugin that renders MIDI as sheet music notation in real time — right inside your DAW.

Built for FL Studio. No more exporting from MuseScore. Write music where you make music.

## What it does

- **Load it as an instrument** in FL Studio, Ableton Live, Reaper, Bitwig, Cubase, Studio One (VST3), Logic (AU) or Ardour (LV2)
- **Play notes** from the piano roll or a MIDI keyboard: they appear as white notes on a grand staff (treble and bass clef)
- **Follow the rhythm during playback.** When the host provides tempo, meter and beat position, HolySheet shows the current and previous bars on the right. Each notehead marks an onset, and the line after it shows how long the key was held. The view keeps up to 256 notes for inspection after stopping and starts fresh on replay, seeks and meter changes. It does not save this history with the project.
- **Click the staff** to write a note (cyan). HolySheet emits MIDI that you can route or record in hosts that support plugin MIDI output. It saves the note with the project and does not edit the DAW's piano roll directly. Click it again or right-click to remove it.
- **Estimated key** comes from recent incoming MIDI notes. The key signature appears on both staves, and accidentals outside it appear in orange. Sparse or ambiguous input may leave the key undetermined or produce a different estimate than expected.
- **Note names** (C4, F♯5, etc.) appear below clicked notes and live notes outside the rhythm view.
- **Ledger lines** drawn automatically for notes above or below the staff
- **Resizable** plugin window

## Install

Download the zip for your platform from the [releases page](../../releases), unzip it, and copy the plugin into your plugin folder:

| Format | Windows | macOS | Linux |
|---|---|---|---|
| VST3 | `C:\Program Files\Common Files\VST3\` | `~/Library/Audio/Plug-Ins/VST3/` | `~/.vst3/` |
| AU | | `~/Library/Audio/Plug-Ins/Components/` | |
| LV2 | `%APPDATA%\LV2\` | `~/Library/Audio/Plug-Ins/LV2/` | `~/.lv2/` |

Then rescan plugins in your DAW.

The macOS builds are not notarized: after copying, run `xattr -dr com.apple.quarantine <plugin path>` before rescanning.

## Building from source

### Prerequisites

- **CMake** 3.22+
- **Windows:** Visual Studio 2022 or newer (Community is fine) with the **"Desktop development with C++"** workload
- **macOS:** Xcode
- **Linux:** a C++17 compiler and the JUCE dependencies:
  ```bash
  sudo apt install libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libgl1-mesa-dev
  ```

### Clone

```bash
git clone --recurse-submodules https://github.com/walgarch/HolySheet.git
cd HolySheet
```

If you already cloned without `--recurse-submodules`:
```bash
git submodule update --init
```

To rebuild a packaged release, extract `HolySheet-Source.zip` from its release assets and run the build commands below from `HolySheet-source`. This archive includes the matching JUCE source; GitHub's automatic source archives do not.

### Build

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

The plugins end up in `build/HolySheet_artefacts/Release/`:

- `VST3/HolySheet.vst3`
- `AU/HolySheet.component` (macOS only)
- `LV2/HolySheet.lv2`

## Releases

GitHub Actions builds on Windows, macOS and Linux for pull requests, pushes to `master`, and version tags. It runs [pluginval](https://github.com/Tracktion/pluginval) on VST3 and AU, and `auval` on AU. It builds and packages LV2 without running a validator on it. Before tagging a release, confirm the right to redistribute the upstream code and retain its license notices. Set `VERSION` in `CMakeLists.txt` and merge the change before pushing a `v*` tag for a commit on `master`. The workflow publishes the zipped plugins with `HolySheet-Source.zip` after validation.

## Project structure

```
HolySheet/
├── CMakeLists.txt             # Build configuration, plugin formats and version
├── .github/workflows/build.yml  # CI builds, pluginval, tagged releases
├── JUCE/                      # JUCE framework (git submodule)
└── Source/
    ├── NoteMapper.h           # Key estimation, note spelling, staff positions
    ├── PluginProcessor.h/cpp  # MIDI in/out, transport capture, saved state
    ├── PluginEditor.h/cpp     # Plugin window, mouse editing, repaint timer
    └── StaffRenderer.h/cpp    # Grand staff drawing, clefs, noteheads, ledger lines
```

## Roadmap

- [x] Staff note editing and routed MIDI output (no direct piano-roll editing)
- [x] Bass clef / grand staff
- [x] Automatic key signature estimation from incoming MIDI
- [x] Rhythm and duration display using host tempo and meter
- [x] Playback cursor synced to DAW transport (hidden when stopped)
- [x] Stems, flags and simple beams for captured notes. Note shapes approximate the played duration; matching short notes can share a beam within a beat. This view does not engrave ties, tuplets or separate voices.
- [x] MIDI velocity shown as *ppp*, *pp*, *p*, *mp*, *mf*, *f*, *ff* or *fff* in the captured bars. These use fixed velocity bands, show once per change, and use the highest velocity for a simultaneous chord. They're estimates of playing emphasis, not measured loudness.

## License

This fork's changes and its combined HolySheet and JUCE plugin use the [GNU Affero General Public License, version 3](LICENSE). JUCE and its bundled dependencies retain their own notices; see [JUCE's license](JUCE/LICENSE.md).

This fork modifies [YesImLocked/HolySheet](https://github.com/YesImLocked/HolySheet). Changes through 25 December 2026 include editable staff notes, MIDI routing, a grand staff, key estimation, rhythm and dynamics display, and build and release workflows.

### MIT license for upstream HolySheet

The [upstream README](https://github.com/YesImLocked/HolySheet#license) identifies its version as MIT. Upstream does not supply a copyright notice, so the [standard MIT license text](https://opensource.org/license/mit) is reproduced below with its original placeholders. It does not change the license of this fork's combined plugin.

> Copyright &lt;YEAR&gt; &lt;COPYRIGHT HOLDER&gt;
>
> Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the “Software”), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
>
> The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
>
> THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
