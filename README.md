# Rasterbloom

![Rasterbloom while playing: a ring-shaped solid with trails behind it, above the HOME page, the 16 steps and the four knobs](app/docs/img/screen-playing.png)

A video synthesizer for the M-VAVE FM-1.

Rasterbloom sends its picture to a computer as a USB camera (16:9, 320 × 180, about 30 frames a second), and you play
that picture with the knobs, the keys and a 16-step sequencer. It makes no sound.

- **Sources:** 36 moving pictures of four kinds (spaces, patterns, objects and shapes).
- **Layers:** two sources, A and B, put together with 8 blends.
- **Effects and colour:** trails, ripple, tiles, outlines, ring and ten palettes. The 11 black keys add effects while
  you hold them, or latched.
- **Sequencer:** 16 steps that hit on the beat, settings locked to a step, tap tempo and MIDI clock sync.
- **Movement:** 3 LFOs, a pattern that grows by itself, and AUTO, which goes round your scenes.
- **Scenes:** 8 of them.

The manual: [app/docs/MANUAL.md](app/docs/MANUAL.md) (日本語: [app/docs/MANUAL.ja.md](app/docs/MANUAL.ja.md)).

**Flashing light:** some effects and hits (STROBE, ROLL, FLASH) make the picture flash. Flashing images can affect
people with photosensitive epilepsy, so warn your audience and use them with care.

**Version 1.1.** It keeps its eight scenes and its settings (KEY EFFECTS included). It reads nothing another firmware
saved, and that may not be there when you go back to it: back it up first.

## Get it

- Download: the package (`rasterbloom-X.Y.fwsc`) is on [GitHub Releases](https://github.com/hacha/rasterbloom/releases).
  It is built there from this source, and signed so that you can check it.
- The web page, with the manual and an emulator to try it in the browser: https://hacha.github.io/rasterbloom/
- Install: connect the FM-1 by USB and open the install page, https://hacha.github.io/rasterbloom/install/, in Chrome
  or Edge. It writes the package for you. From a clone, `./install.sh` does the same (it builds first).
- To go back to M-VAVE's firmware, use the last section of the install page.

## Build

```sh
git submodule update --init --recursive
./build.sh --host                     # host simulator (a C compiler is enough)
./test.sh                             # the host simulator, every script in app/tests
./build.sh --web                      # browser emulator (Emscripten)
./serve.sh                            # the emulator on http://localhost:8000/
./build.sh                            # device package (JieLi toolchain + AC79 SDK)
./install.sh                          # build it and install it on an FM-1 over USB (--no-build: the last build)
./install.sh --info                   # the connected FM-1's identity only
```

## Licence

GPL-3.0-only as a whole (see LICENSE; LICENSING.md says what is under which licence). Built on
[fm1-base](https://github.com/charlesvestal/fm1-base) (MPL-2.0) and felucca-bsp; the files of fm1-base under MPL-2.0
keep their notices. The USB camera and the JPEG encoder come from
[Synthesthetic](https://github.com/michaeljsmalley/synthesthetic) (GPL-3.0-only). "M-VAVE" and "FM-1" are trademarks
of their owners; Rasterbloom is not affiliated with M-VAVE.
