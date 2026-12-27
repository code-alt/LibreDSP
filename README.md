# LibreDSP

Six VST3 effects for Windows and macOS. Each one opens on a setting you could use on any track, and gets strange when you push it.

**[Download the latest release](https://github.com/code-alt/LibreDSP/releases/latest)**, unzip it and follow `INSTALL.txt`.

| Plugin | What it is | Pushed further |
| --- | --- | --- |
| **Lurch** | Two patterns of up to 32 steps and a follower moving volume, filter, drive, bend, pan and reverb | Beat repeats, half speed, tape stops and rewinds |
| **Scald** | Three-band distortion with level matching | Wave folding, and feedback tuned to a note |
| **Throng** | Chorus, doubler and widener with up to 32 voices | The voices are a flock that circles you and scatters on hits |
| **Flurry** | Synced delay made of grains | Grains that transpose, reverse, pile up or freeze |
| **Suede** | Smooths harsh resonances, with sidechain | Turned the other way, it makes them ring |
| **Zinc** | Phase dispersion for kicks, bass and transients | Feedback turns it into springs, pipes and lasers |

Lurch and Suede have an optional sidechain input. Presets are sorted by what they are for: everyday, drums, bass, vocals, instruments and strange, plus stutter in Lurch.

In Lurch, a pattern sent to Stutter repeats its last empty step. The taller a step, the shorter the slice, from 1/4 to 1/64. A pattern sent to Tape slows the sound down until the next empty step. Drag either amount down for backwards.

Suede reports about 43 ms of latency at 48 kHz. Its Low Latency switch brings that to zero for recording and playing live, at a little more CPU and a few milliseconds slower to catch sudden harshness. Presets leave the switch where it is. The other plugins never add latency.

## Build

You need Visual Studio with the C++ workload. JUCE 9.0.3 is used from `C:\JUCE` if it is there, and downloaded if not.

```powershell
.\build.ps1             # everything
.\build.ps1 -Install    # and copy to C:\Program Files\Common Files\VST3\LibreDSP
```

Plugins end up in `build\release\<Name>_artefacts\Release\VST3`.

On macOS you need Xcode and CMake:

```sh
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --parallel
```

## Publishing a release

GitHub builds and checks every push on both systems. To publish, change the version in `CMakeLists.txt`, rewrite `package/release-notes.md`, and push a matching tag such as `v0.2.0`. The zips are posted only if every check passes.

## Lab

`build\release\lab_artefacts\Release\lab.exe` runs every plugin without a DAW:

```
lab test               checks every plugin and preset
lab bench              CPU cost of every preset
lab render <folder> [plugin] [audio files]
                       every preset over built-in drums, chords and bass, or over your own files
lab shots <folder>     a picture of every window
lab host <file.vst3>   load any finished VST3 and time it the same way
```

## Adding a plugin

Copy the smallest one, `plugins/zinc/zinc.cpp`. A plugin is one file: its settings and presets, `render()` for the sound, and a canvas for the picture. Everything else (dry/wet, bypass, latency, saving, presets, the window) comes from `shared/`. Then add one `ldsp_plugin` line to `CMakeLists.txt`.

Add new presets at the end of a plugin's list. Projects remember which preset was picked by its position. Wrap settings added after a release in `late()`, so hosts that track automation by position keep pointing at the right ones.

Names can change at any time. The four-letter codes in `CMakeLists.txt` can't change once people have saved projects.

## License

Copyright (C) 2026 code-alt. LibreDSP is free software under the GNU Affero General Public License, version 3. The full text is in `LICENSE`. Anyone can use, change and share it, as long as what they share stays under the same license with its source available. It comes with no warranty.

Music made with the plugins is yours, with no strings attached.

If you share built plugins, include the license and notices, and link to the source. `package/package.sh` puts them all in the zip.

- [JUCE](https://juce.com) is used under AGPLv3. The VST3 SDK inside it is under the MIT license.
- PFFFT is under the FFTPACK license, in `third_party/pffft/pffft.c`.
- Young Serif and IBM Plex Sans Condensed are under the Open Font License, in `assets/fonts`.
