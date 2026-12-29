# LibreDSP

Ten VST3 plugins for Windows and macOS: six effects, a vocal harmonizer, a drummer and a bass player that listen to your song, and a chord instrument. Each one opens on a setting you could use on any track, and gets strange when you push it.

**[Download the latest release](https://github.com/code-alt/LibreDSP/releases/latest)**, unzip it and follow `INSTALL.txt`.

| Plugin | What it is | Pushed further |
| --- | --- | --- |
| **Lurch** | Two patterns of up to 32 steps and a follower moving volume, filter, drive, bend, pan and reverb | Beat repeats, half speed, tape stops and rewinds |
| **Scald** | Three-band distortion with level matching | Wave folding, and feedback tuned to a note |
| **Throng** | Chorus, doubler and widener with up to 32 voices | The voices are a flock that circles you and scatters on hits |
| **Flurry** | Synced delay made of grains | Grains that transpose, reverse, pile up or freeze |
| **Suede** | Smooths harsh resonances, with sidechain | Turned the other way, it makes them ring |
| **Zinc** | Phase dispersion for kicks, bass and transients | Feedback turns it into springs, pipes and lasers |
| **Lilt** | Vocal harmonizer that follows a key by itself or plays the notes you send it | Choirs, demons, and singers that get stuck and skip |
| **Racket** | Drummer that hears the song and plays along | Beats that trip over themselves |
| **Prowl** | Bass player that hears the chords and the kick | Lines with a mind of their own |
| **Swoon** | One finger plays a whole chord in your key | Chords you wouldn't expect |

Lurch and Suede have an optional sidechain input. Presets are sorted by what they are for: everyday, drums, bass, vocals, instruments and strange, plus stutter in Lurch.

In Lurch, a pattern sent to Stutter repeats its last empty step. The taller a step, the shorter the slice, from 1/4 to 1/64. A pattern sent to Tape slows the sound down until the next empty step. Drag either amount down for backwards.

Suede reports about 43 ms of latency at 48 kHz. Its Low Latency switch brings that to zero for recording and playing live, at a little more CPU and a few milliseconds slower to catch sudden harshness. Presets leave the switch where it is. Lilt adds 34 ms, or about half that with its own Low Latency switch, which loses voices below about D3. The other plugins never add latency.

## Racket and Prowl

Both are instruments. Put each on a track of its own and send your song to its sidechain, and it plays along with what it hears.

- **Ableton Live:** drop it on a MIDI track. In its [sidechain section](https://help.ableton.com/hc/en-us/articles/209775325-Sidechaining-a-third-party-plug-in), switch Sidechain on and pick the track or group with the rest of the song under Audio From.
- **FL Studio:** add it to the channel rack. In the plugin's [wrapper settings](https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/plugins/wrapper.htm), open Processing, right-click the input number under Connections, and pick the mixer track that carries the song.
- **Either one, without routing:** drop a bounce of the song on the window.
- Don't feed it a master that it plays into itself, or it will follow its own part. A group with everything else in it works best.
- To have Prowl play with Racket, put Racket in the group Prowl hears.

They work out the key, chords, energy, style and sections from the audio.

- The first time through they listen for a bar, then play along by guessing from what came before. They can't know a chorus is coming until they have heard it once.
- After that they know the song, so fills and crashes land where the sections really change. The song is saved with your project.
- To skip the first listen, drop a bounce of the song on the window. It has to start on bar one at the project's tempo.
- Jam plays along while the project is stopped. Your first note is beat one, at the project's tempo.
- With no song at all, Racket makes up a beat with verses and choruses in the style you pick. Prowl follows chords sent to it as notes, or stays in the key you pick.
- Your own keys and pads play the built-in sounds too: Racket's at any time, Prowl's while the project is stopped.
- Take gives you another version of the same part. Style and Key override the guesses. Listen picks among the first ten styles. The other sixteen, from Neo Soul to Swing, are there to choose by hand.
- In Racket, click the name of a row to choose which MIDI note each drum sends and answers to. Type it, step it, or press Learn and hit a pad.
- In Prowl, Roots sets how much it sticks to root notes, and at 100% it plays nothing else. Scale chooses where the notes in between come from, such as Dorian or Phrygian. Line asks for fifths, octaves, an arpeggio, a walking line or a pedal note.
- Drag section and Drag whole song put the part into your project as MIDI. Forget starts over.
- Once its part is in your project as MIDI, switch Auto off. Then it plays only the notes it is sent, and you can keep the MIDI on the same track.

## Swoon

- With Keys on Hold, your keyboard plays plain chords from the key you're in. Eleven marked keys, from MIDI note 24 up, change the chord while you hold them: Major, Minor, Sus2, Sus4, Dim and Aug, then 6, 7, Maj7, 9 and 11. Hold several to add them up, before or after the chord. On a 49-key or 61-key keyboard, shift down an octave to reach them, or choose Hold: Middle, which starts at note 36. Hold: High starts at 48. Keys below the marked ones do nothing, and with Auto Chords neither do the ones below note 24.
- With Keys on Auto Chords there is nothing to hold, and Colour decides how rich the chords are. The keyboard in the window always works this way, along with the buttons above it.
- Inversions at zero builds every chord up from the key you press. Turned up, chords turn over so your hands move less. A jump of more than a fifth always goes where you went.
- Arps and pulses follow the project's beat, or start with your first note when it is stopped. Gate sets how long each step lasts. With Bass on, the root rings underneath instead of joining the arp.
- Latch holds the chord after you let go, until you play the next one.
- Drag last phrase hands over only the last thing you played, back to where your hands left the keys for about two seconds. Drag everything goes back to the last time you stopped for four bars.

## Notes in and out

Racket, Prowl and Swoon send out every note they play. Set the sound to Notes only to hear just your own instrument.

- **Any DAW:** drag the MIDI out of the window.
- **Ableton Live:** on a MIDI track with your instrument, set MIDI From to the track holding the plugin, choose the plugin in the menu below it, and set Monitor to In. Ableton [describes this](https://help.ableton.com/hc/en-us/articles/209070189-Accessing-the-MIDI-output-of-a-VST-plug-in).
- **FL Studio:** in the plugin's wrapper settings, set the MIDI output port to a number, and give your instrument the same MIDI input port.

Notes go into Lilt (with Play the notes chosen) and Prowl the same way in reverse. Prowl's In menu says whether they are chords to follow or a kick to play with. Racket's notes follow the General MIDI drum map on channel 10.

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
lab render <folder> [plugin] [wet] [audio files]
                       every preset over built-in drums, chords and bass, or over your own files
lab shots <folder>     a picture of every window
lab host <file.vst3>   load any finished VST3 and time it the same way
```

## Adding a plugin

Copy the smallest one, `plugins/zinc/zinc.cpp`, or `plugins/swoon/swoon.cpp` for an instrument. A plugin is one file: its settings and presets, `render()` for the sound, and a canvas for the picture. Everything else (dry/wet, bypass, latency, saving, presets, the window) comes from `shared/`. Then add one `ldsp_plugin` line to `CMakeLists.txt`, with `INSTRUMENT`, `NOTES_IN` or `NOTES_OUT` at the end if it needs them, and `SOUNDS` followed by the packs it uses from `assets/sounds`. `tools/sounds.py` builds those packs.

Add new presets at the end of a plugin's list. Projects remember which preset was picked by its position. Wrap settings added after a release in `late()`, so hosts that track automation by position keep pointing at the right ones.

Names can change at any time. The four-letter codes in `CMakeLists.txt` can't change once people have saved projects.

## License

Copyright (C) 2026 code-alt. LibreDSP is free software under the GNU Affero General Public License, version 3. The full text is in `LICENSE`. Anyone can use, change and share it, as long as what they share stays under the same license with its source available. It comes with no warranty.

Music made with the plugins is yours, with no strings attached.

If you share built plugins, include the license and notices, and link to the source. `package/package.sh` puts them all in the zip.

- [JUCE](https://juce.com) is used under AGPLv3. The VST3 SDK inside it is under the MIT license.
- PFFFT is under the FFTPACK license, in `third_party/pffft/pffft.c`.
- The recorded sounds are CC0, except the Rhodes, which is [jRhodes3d](https://github.com/sfzinstruments/jlearman.jRhodes3d) by Jeff Learman under CC BY 4.0. `assets/sounds/CREDITS.md` lists them all.
- Young Serif and IBM Plex Sans Condensed are under the Open Font License, in `assets/fonts`.
