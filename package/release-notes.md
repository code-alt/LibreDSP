Four new plugins join the first six: a vocal harmonizer, a drummer and a bass player that listen to your song, and a chord instrument. All ten are free VST3s for Windows and macOS.

## New

| Plugin | What it is |
| --- | --- |
| **Lilt** | Vocal harmonizer that follows a key by itself or plays the notes you send it |
| **Racket** | Drummer that hears your song and plays along, with recorded and electronic kits, 26 styles, and a MIDI note you can set for every drum |
| **Prowl** | Bass player that follows the chords and the kick, with recorded electric and upright basses, an 808 and synths |
| **Swoon** | Chords from one finger. Hold the marked keys to build them up to elevenths, or let it choose. Includes arps |

Racket, Prowl and Swoon are instruments. They play their own sounds, send MIDI to yours, and let you drag what they played into your project. Racket and Prowl hear your song through their sidechain, or from a bounce dropped on the window. The [guide](https://github.com/code-alt/LibreDSP#racket-and-prowl) shows how to set that up in Ableton Live and FL Studio.

## Also included

| Plugin | What it is |
| --- | --- |
| **Lurch** | 32-step sequencer for volume, filter, drive, pitch bend, pan and reverb, with beat repeats, half speed and tape stops |
| **Scald** | Three-band distortion, from warmth to feedback tuned to a note |
| **Throng** | Chorus, doubler and widener with up to 32 voices |
| **Flurry** | Synced delay made of grains that transpose, reverse and freeze |
| **Suede** | Smooths harsh resonances, with sidechain and a low latency switch |
| **Zinc** | Phase dispersion for kicks, bass and transients |

## Install

Close your DAW, unzip, and copy the `LibreDSP` folder to the place below. If you have an earlier version, replace it.

- **Windows (64-bit):** `C:\Program Files\Common Files\VST3`
- **macOS 10.15 or later (Apple silicon and Intel):** `/Library/Audio/Plug-Ins/VST3`

**On a Mac, one more step.** The plugins aren't signed with a paid Apple developer account, so macOS blocks them until you run this in Terminal:

```
sudo xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/LibreDSP
```

Logic Pro and GarageBand can't load VST3 plugins.

Free software under the GNU AGPLv3. Music you make with it is yours. The recorded sounds come from open libraries, credited in `Licenses/Sounds.txt`. The Rhodes is [jRhodes3d](https://github.com/sfzinstruments/jlearman.jRhodes3d) by Jeff Learman, under CC BY 4.0.
