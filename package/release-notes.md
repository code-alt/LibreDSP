Six free VST3 effects for Windows and macOS. Each one opens on a setting you could use on any track, and gets strange when you push it.

| Plugin | What it is |
| --- | --- |
| **Lurch** | 32-step sequencer for volume, filter, drive, pitch bend, pan and reverb, with beat repeats, half speed and tape stops |
| **Scald** | Three-band distortion, from warmth to feedback tuned to a note |
| **Throng** | Chorus, doubler and widener with up to 32 voices |
| **Flurry** | Synced delay made of grains that transpose, reverse and freeze |
| **Suede** | Smooths harsh resonances, with sidechain and a low latency switch |
| **Zinc** | Phase dispersion for kicks, bass and transients |

## Install

Close your DAW, unzip, and copy the `LibreDSP` folder to:

- **Windows (64-bit):** `C:\Program Files\Common Files\VST3`
- **macOS 10.15 or later (Apple silicon and Intel):** `/Library/Audio/Plug-Ins/VST3`

**On a Mac, one more step.** The plugins aren't signed with a paid Apple developer account, so macOS blocks them until you run this in Terminal:

```
sudo xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/LibreDSP
```

Logic Pro and GarageBand can't load VST3 plugins.

Free software under the GNU AGPLv3. Music you make with it is yours.
