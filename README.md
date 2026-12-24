# Rasterbloom

A video synthesizer for the M-VAVE FM-1. It sends its picture to a computer as a USB camera (UVC), and puts the
FM-1's processing into the picture; the sound, a simple one, follows from how the picture is tuned.

Status: early. Five sources (a tunnel, a plasma, a terrain, a solid, a grid) with feedback, mirror, mosaic and
glitch, in 16:9 (160 x 90, sent as 320 x 180); the sequencer and the sound are next.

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

GPL-3.0-only (see LICENSE). Built on [fm1-base](https://github.com/charlesvestal/fm1-base) (MPL-2.0) and
felucca-bsp. Files taken from fm1-base's template keep their MPL-2.0 notices.
