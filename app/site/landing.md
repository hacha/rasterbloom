# RASTERBLOOM

Rasterbloom turns the M-VAVE FM-1 into a video synthesizer. It sends its picture to your computer as a USB camera, and you play that picture with the knobs, the keys and a 16-step sequencer.

There are 36 picture sources on two layers, trails and other effects, black-key effects, steps that hit on the beat, LFOs, a pattern that grows by itself, tap tempo, MIDI clock and 8 scenes.

![Rasterbloom while playing: a ring-shaped solid in pink, cyan and violet with trails behind it, above the HOME page, the 16 steps and the four knobs](manual/img/screen-playing.png "Rasterbloom on the FM-1's screen")

This is version {{VERSION}}. It keeps only its own scenes and settings, and reads nothing another firmware saved, so back that up first. You install it at your own risk, and the installer can put M-VAVE's own firmware back.

**Flashing light:** some effects and hits make the picture flash, which can affect people with photosensitive epilepsy.

- [Try it in the browser](emu/). It runs the same code as the FM-1, so you don't need one.
- [Install](install/) it from Chrome or Edge, with the FM-1 connected by USB.
- The [Manual](manual/) explains the screen, the controls, the sequencer and the scenes.
- [Download {{PKG}}](firmware/{{PKG}}) to use the command-line installer: `python3 base/tools/fm1_install.py {{PKG}}` (in the source).
- The [Source](https://github.com/hacha/rasterbloom) is under GPL-3.0. It's built on fm1-base and felucca-bsp, which come from Felucca by Leo Kuroshita, Hügelton Instruments; the JPEG encoder and the USB camera come from Synthesthetic.

M-VAVE and FM-1 are trademarks of their owners. Rasterbloom is not affiliated with M-VAVE.
