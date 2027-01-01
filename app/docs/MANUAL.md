# RASTERBLOOM

Rasterbloom turns the M-VAVE FM-1 into a video synthesizer. It sends its picture to your computer as a USB camera, and you play that picture with the knobs, the keys and a 16-step sequencer. It is a video synthesizer only, and makes no sound.

![Rasterbloom while playing: a ring-shaped solid in pink, cyan and violet with trails behind it, above the header (A SOLID and B WAVES, then SCENE and 1 to 8, with 1 underlined in white and a small dot beside it), the 16 steps and the HOME page's four knobs](img/screen-playing.png "The HOME page while the sequencer plays")

---

## Contents

1. How it fits together
2. Install
3. Connect to a computer
4. The screen
5. Controls and lights
6. Picture sources
7. Effects and colour
8. Steps and hits
9. LFOs
10. Scenes, growth and AUTO
11. Settings
12. Troubleshooting

---

## 1. How it fits together

A picture source draws the picture, the effects bend it, and the colour settings paint it. The result goes to the FM-1's screen and to your computer.

| Stage | What it does | Where you find it |
| --- | --- | --- |
| Source | Draws one of the moving pictures, and can combine a second one with it. | ALGORITHM, OCT+, SEL, REC (see 6. Picture sources) |
| Effects | Trails, ripple, tiles, outlines, ring; mirror, mosaic and glitch on the black keys. | FX, black keys (see 7. Effects and colour) |
| Colour | Palette, hue and light. | EDIT (see 7. Effects and colour) |
| Sequencer | Hits on the beat, and changes settings step by step. | White keys, SEQ, ENV (see 8. Steps and hits) |
| Movement | Turns knobs for you, grows the pattern and goes round the scenes. | LFO (see 9. LFOs), ARP (see 10. Scenes, growth and AUTO) |
| Scenes | Keeps the whole setup, eight times over. | PRESETS, SAVE (see 10. Scenes, growth and AUTO) |
| USB camera | Sends the picture to your computer. | USB cable (see 3. Connect to a computer) |

---

## 2. Install

To try it first, open the emulator. It runs the same code in your browser, and you can play it with a mouse, a touch screen or your computer keyboard.

To install it from the browser, use Chrome or Edge. Connect the FM-1 by USB, open the installer and press Install. The browser asks once to allow MIDI, so allow it, and don't unplug the cable while it writes.

To install it from a terminal, run this command, with the version you downloaded in place of VERSION.

```
python3 base/tools/fm1_install.py rasterbloom-VERSION.fwsc
```

To go back to the stock firmware, use the installer's last section, which writes M-VAVE's own firmware back. You can recover an FM-1 that doesn't start, too (see 12. Troubleshooting).

---

## 3. Connect to a computer

Connect the FM-1 to your computer with a USB cable. It shows up as a camera named **Rasterbloom FM-1**. The same cable also carries MIDI clock, and the tempo follows it (see MIDI clock in 8. Steps and hits).

Choose that camera in any app that takes a webcam, such as OBS, a web browser or video software. The picture is 16:9, 320 × 180, at about 30 frames a second.

The camera gets the picture only, without the panel. MASTER sets how bright the picture is, on the camera and on the FM-1's screen, all the way down to black. If you don't want MASTER to do that, turn it off in SETTINGS (see 11. Settings).

---

## 4. The screen

The picture fills the top of the FM-1's screen. Under it is a panel: the header, the steps, and the knobs with a line above them.

| Row | What it shows |
| --- | --- |
| Header | The layers and their sources, the scene, and short messages. |
| Steps | The 16 steps of the sequencer (see 8. Steps and hits). |
| Line | The page you're on, and where it is among all the pages. |
| Knobs | What K1 to K4 do on this page: name, value and a bar. A SHAPE knob (how a hit or an LFO moves) shows a small curve instead of the bar. |

The header can show these.

| In the header | Meaning |
| --- | --- |
| A TUNNEL B WAVES (left) | The layers: A is the main source, B is layer B's. Each letter sits in a small box, set apart from the source's name, and the box of the layer you're holding is orange (see Layer A or B in 5. Controls and lights). Names get shorter when space is tight. |
| A line under the names (left) | The layer the current page, or the knob you just turned, works on. Its name turns white. |
| A grey line under B | Layer B's MIX. When B isn't in the picture (MIX 0), there's no line, B's name is dim and its box is just an outline. |
| A framed 11 (left) | The white key you're holding, followed by that step's sources. +2 means you hold two more. |
| SCENE and 1 to 8 (middle) | The scene numbers (see 10. Scenes, growth and AUTO). The table below says how they look. |
| AUTO (middle, amber) | While AUTO is on, this word takes the place of SCENE. |
| RUSH, MIRROR, ... (left, after the layers) | The black-key effects that are on: white while you hold them, orange when latched (kept on; see Black keys in 7. Effects and colour). If they don't all fit, you see the first names and then +2 (how many more). |
| STORED and other words (right) | A short message. |
| MIDI CLOCK (right) | It has started following MIDI clock, or the clock has the tempo, so you can't set it by hand (see 8. Steps and hits). |
| CLOCK LOST (right) | The MIDI clock stopped coming. |

| Scene number | Meaning |
| --- | --- |
| White, underlined | The current scene. |
| Grey | A stored scene. |
| Dim | An empty scene. |
| Blinking | The scene you picked, waiting to come in. |
| A small dot by the current number | Changed since it was stored, or empty with nothing stored. Tempo, AUTO, ORDER and KEY EFFECTS don't count as changes. |

When a message at the right leaves no room, the word SCENE goes first, then the numbers. When effect names show, the layer names get shorter to make room.

The layers at the left show that the picture is made of two layers, and which one a knob or a page works on. SOURCE underlines the layer you're holding, and LAYER and row 2 of COLOUR underline B. HOME, EFFECTS, row 1 of COLOUR and HIT work on the picture the two make together, so one line runs under both.

For about a second after you turn a knob, the line moves to the layer that knob works on, such as B for MIX on HOME. ALGORITHM moves it to the layer you're holding. SEQUENCE, LFO, GROWTH and SETTINGS show no line.

On the line above the knobs, the page's name is at the right, followed by a row of small bars. There is one bar for each page and row that SELECT visits (see 5. Controls and lights). The current one is taller and lit, and the other rows of the same page are a little brighter.

On row 1 of EFFECTS, the page's name reads KEY EFFECTS. On HIT and LFO, it also gives the row's number, such as HIT 2 or LFO 3, and SOURCE reads SOURCE A or SOURCE B.

While you hold a step, the values it has locked are bright and show how far they are from the knob's own value (the base), such as +5 or −20 (see 8. Steps and hits). Settings picked by name show the name instead.

The knob's bar shows the step's value, and on a knob with a difference, a thin grey tick marks the base. Values that aren't locked are dim and show the base.

![A held step: the header shows a framed 11, A SOLID and B with its name shortened to WAVE, and SCENE with 1 to 8, FEEDBACK −20 is bright, the FEEDBACK bar has a thin tick to the right of its filled part marking the base, and SPEED 64, ZOOM 8 and MIX 0 are dim](img/screen-step.png "Holding a step shows its locks")

### At power-on

When you switch it on, Rasterbloom plays a short opening. The picture of the scene it starts with, and the name RASTERBLOOM under it, appear in big blocks that get finer until they are sharp.

The white keys light one by one. At the end, the sharp name and the firmware version under it stay still for a moment. Press a button or a key, or turn a knob other than MASTER, and the opening ends at once; what you did works as usual.

When the opening ends, the sequencer starts playing. To stop it, hold PLAY (see 8. Steps and hits).

The opening shows only on the FM-1's screen, not on the USB camera.

![Partway through the opening: the picture is in big blocks, and under it the name shows as a row of coloured blocks](img/screen-start.png "Partway through the opening")

---

## 5. Controls and lights

![The FM-1's panel with its parts numbered 1 to 12: 1 MASTER, 2 SELECT, 3 PRESETS, 4 ALGORITHM, 5 OCT− and OCT+, 6 the screen, 7 K1 to K4, 8 the page buttons (FX, SEL, ENV, LFO, EDIT, GLO, HOME, ARP, SEQ, REC; coloured), 9 SAVE, 10 PLAY, 11 the black keys, 12 the white keys](img/panel.svg "The panel. The coloured buttons are short cuts to pages")

| No. | Control | What it does |
| --- | --- | --- |
| 1 | MASTER | The picture's brightness. It can be turned off in SETTINGS (see 11. Settings). |
| 2 | SELECT | Goes through every page and row in order. It's a knob, not the SEL button. |
| 3 | PRESETS | Picks a scene (1 to 8). A stored scene comes in at the next first step, and an empty one once you stop turning (see 10. Scenes, growth and AUTO). |
| 4 | ALGORITHM | Changes the picture source of the layer you're holding (A or B), from any page. |
| 5 | OCT− | Tap it in time to set the tempo. Hold it and turn SELECT to set the tempo 0.1 BPM at a time. Neither works while following MIDI clock (see 8. Steps and hits). |
| 5 | OCT+ | Switches the layer you're holding, between A and B (see Layer A or B below). |
| 7 | K1 to K4 | Turn the four values at the bottom of the screen. Turned slowly, a value moves one per click; the faster you turn, the further it goes (up to 8 per click). Named choices and small ranges such as HUE always move one at a time, and so do source knobs with only a few choices (see 6. Picture sources). |
| 8 | HOME | SPEED, ZOOM, FEEDBACK, MIX: the everyday knobs. Hold it and press white keys to clear those steps' locks (see 8. Steps and hits). |
| 8 | SEL | SOURCE page: the four knobs of each layer's source, on rows SOURCE A and SOURCE B. It opens on the layer you're holding, and another press switches. Hold it for the sources' list (see 6. Picture sources). |
| 8 | REC | LAYER page: how layer B is combined with A (for power-on, see 12. Troubleshooting). |
| 8 | FX | EFFECTS page, three rows; row 1 is KEY EFFECTS (how the black keys act). Hold it and press a black key to latch that effect (see 7. Effects and colour). |
| 8 | EDIT | COLOUR page, two rows. |
| 8 | ENV | HIT page, three rows: what a step does to the picture (see 8. Steps and hits). |
| 8 | SEQ | SEQUENCE page. |
| 8 | LFO | LFO page, three rows. |
| 8 | ARP | GROWTH page, two rows: what changes by itself (growth and AUTO). Hold it there to take growth back. |
| 8 | GLO | SETTINGS. |
| 9 | SAVE | Press it to store the scene. |
| 10 | PLAY | Takes the sequencer back to the first step. A waiting scene comes in with it. Hold it to stop, and press it again to play from the first step. It also sets the first step for MIDI clock (see 8. Steps and hits). |
| 11 | Black keys | Effects while you hold them, or latched on with FX. |
| 12 | White keys | The 16 steps, left to right. |

SELECT takes you through the pages in this order: HOME, SOURCE A/B, LAYER, EFFECTS 1/2/3, COLOUR 1/2, HIT 1/2/3, SEQUENCE, LFO 1/2/3, GROWTH 1/2, SETTINGS. Here A/B, 1/2 or 1/2/3 means the rows of that page, one after the other. It stops at both ends, so turning it far left always brings you to HOME.

The page buttons are shortcuts to places along the way. On a page with more than one row, press its button again to move to the next row; after the last comes row 1. The one difference is SEL, which first opens the row of the layer you're holding.

### Layer A or B

The picture can be made of two layers: A, the main source, and B, a second one combined with it (see Layer B in 6. Picture sources). You're always holding one of the two, and OCT+ switches between them.

ALGORITHM works on the layer you're holding, and the SOURCE page has a row for each layer, SOURCE A and SOURCE B. The held layer's letter in the header is orange, and OCT+ is lit while you hold B.

You start out holding A. The two rows of SOURCE go with the layers, so moving to one of them, with SEL or SELECT, also takes hold of that layer. Other pages and the scenes leave your hold as it is.

### What each hand does while playing

While you play, you watch the projector more than the FM-1. The white keys, the left-hand controls and the black keys work the same on every page, and your right hand stays on HOME's knobs.

| Where | Takes care of | What it does |
| --- | --- | --- |
| White keys | The beat | The pattern moves the picture on each step. Hold a step and turn a knob to lock; hold HOME and press it to clear its locks (see 8. Steps and hits). |
| Left hand: PRESETS, ALGORITHM, OCT−, OCT+, MASTER, SELECT | Bars and phrases | Pick the next scene. Tap or set the tempo, choose the layer to hold and pick its source, set brightness or black out, walk through the pages. |
| PLAY | The first step | Goes back to the first step, to line the pattern up with the music. A waiting scene comes in at once. Hold it to stop. |
| Right hand: K1 to K4 on HOME (SPEED, ZOOM, FEEDBACK, MIX) | The long sweep over several bars | Ride them over several bars. Locked steps move with your hand (see 8. Steps and hits). |
| Black keys | The moment | Effects while you hold them, or latched on with FX (see 7. Effects and colour). |

From any other page, press HOME, or turn SELECT all the way left, to get back to HOME.

### Every page's knobs

The pages are listed in the order SELECT visits them.

| Page (button) | Row | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- | --- |
| HOME (HOME) | 1 | SPEED | ZOOM | FEEDBACK | MIX |
| SOURCE (SEL) | 1 (SOURCE A) | Per source | Per source | Per source | Per source |
| SOURCE (SEL) | 2 (SOURCE B) | Per source | Per source | Per source | Per source |
| LAYER (REC) | 1 | MIX | BLEND | FLOOR | ANGLE, SPREAD or BAND |
| EFFECTS (FX) | 1 (KEY EFFECTS) | Setting of the black key shown | – | – | – |
| EFFECTS (FX) | 2 | FEEDBACK | ZOOM | ROTATE | TRAIL HUE |
| EFFECTS (FX) | 3 | RIPPLE | TILE | EDGE | POLAR |
| COLOUR (EDIT) | 1 | PALETTE | HUE | CYCLE | LIGHT |
| COLOUR (EDIT) | 2 | B PALETTE | B HUE | – | – |
| HIT (ENV) | 1 (HIT 1) | TARGET | DECAY | SHAPE | DEPTH |
| HIT (ENV) | 2 (HIT 2) | TARGET | DECAY | SHAPE | DEPTH |
| HIT (ENV) | 3 (HIT 3) | TARGET | DECAY | SHAPE | DEPTH |
| SEQUENCE (SEQ) | 1 | TEMPO | LENGTH | SWING | RATE |
| LFO (LFO) | 1 (LFO 1) | TARGET | RATE | SHAPE | DEPTH |
| LFO (LFO) | 2 (LFO 2) | TARGET | RATE | SHAPE | DEPTH |
| LFO (LFO) | 3 (LFO 3) | TARGET | RATE | SHAPE | DEPTH |
| GROWTH (ARP) | 1 | CHANCE | EVOLVE | EVERY | RETURN |
| GROWTH (ARP) | 2 | AUTO | ORDER | – | GROW |
| SETTINGS (GLO) | 1 | FPS | LOAD | RESET | MASTER |

The knobs on SOURCE change their names and jobs with the source (see 6. Picture sources). SOURCE A has the knobs of A's source, and SOURCE B those of B's. What changes while you hold a white key is in the table in 8. Steps and hits.

### Lights

| Light | Meaning |
| --- | --- |
| Page button | Lit for the page you're on, however you got there. The other buttons glow dimly. |
| OCT+ | Lit while you're holding B. |
| PLAY | Green while the pattern is on its first step, once each time round. It doesn't light while stopped. |
| OCT− | Flashes on each beat while playing. |
| White keys | Lit: the step is on. Dim: off. Half lit: off, but with locks. |
| White keys just after a knob turn | For about a second after you turn a knob without holding a step, only the steps that lock that knob's setting are lit, and the others are dim: you see which steps move with the knob. Then the keys go back to normal. |
| Playing step | Its key swaps: a lit key goes dark, and others light up. |
| Black keys | Dim, and lit while the effect is on (held or latched). |

White keys past the pattern's LENGTH stay dark (see 8. Steps and hits).

---

## 6. Picture sources

Turn ALGORITHM to pick a source for the layer you're holding (A, unless you've pressed OCT+; see 5. Controls and lights). Each source remembers its own four knobs, which are on the SOURCE page (SEL). Turning it goes through the sources in the order of the tables below (spaces, patterns, objects, then shapes), and past either end it comes round to the other end.

![The SOURCE page: red and yellow hills under a dark blue sky, A TERRAIN in the header, and SOURCE A over the knobs SPEED 50, HEIGHT 94, TURN 80 and HAZE 40](img/screen-source.png "The SOURCE page for TERRAIN")

SOURCE has a row for each layer: SOURCE A has the knobs of A's source, and SOURCE B those of B's. SEL opens the row of the layer you're holding. To choose a source by its picture, hold SEL (see The sources' list below).

HOME's SPEED is different from the source's own K1: it speeds up or slows down the whole source, and layer B with it. 64 is normal, and 0 freezes the motion.

Some source knobs have only a few choices, such as how many or which shape. These move one choice per click, also while you hold a step, and the screen shows the number or the name. On a held step, a lock on a number shows how many choices away it is, such as +1 (see 8. Steps and hits).

The sources fall into four kinds by how they look.

| Kind | What it's like | Sources |
| --- | --- | --- |
| Spaces | You travel through a scene with depth. | TUNNEL, TERRAIN, GRID, GATES, CITY, STARS, ROAD, SEA, PILLARS, SLABS, RIBBON, DEBRIS |
| Patterns | Flat patterns with no depth, flowing over the whole screen. | PLASMA, WAVES, TILES, CONTOUR, CELLS, CHECKER, DOTS, RASTER |
| Objects | A solid form turning on a black background. | SOLID, SHARDS, CRYSTAL, WIRE, KNOT, BLOB, CUBES, HELIX |
| Shapes | Flat figures and lines moving on a black background. | BARS, SCOPE, PULSE, LASER, SPIRAL, MANDALA, BLOCKS, CONFETTI |

All the objects and shapes, and GATES, STARS, SLABS, RIBBON, DEBRIS, CONTOUR, DOTS and RASTER, have a black background. CITY, ROAD and SEA have a black sky, PILLARS is black beyond the pillars, and half of CHECKER's squares are black. When you use one of these as layer B, A shows through the black with most blends (see Layer B below).

### Spaces

![A tunnel of pink, lime, cyan and violet segments narrowing to a dark centre](img/src-tunnel.png "TUNNEL")
![Vermilion hills under a dark navy sky, with pale slopes in front](img/src-terrain.png "TERRAIN")
![A floor and ceiling of coloured lines running into the distance on a dark background](img/src-grid.png "GRID")
![Square frames in orange, green and violet, one behind another into the dark](img/src-gates.png "GATES")
![A night avenue lined with blue, orange and green buildings with lit windows under a black sky](img/src-city.png "CITY")
![Streaks of many-coloured light running outward from the centre on black](img/src-stars.png "STARS")
![A road marked with yellow lane lines and pale kerbs running to the horizon under a black sky](img/src-road.png "ROAD")
![A pale moon in a black sky over a dark sea, with small glints of light on the water below it](img/src-sea.png "SEA")
![Tall teal, blue and olive pillars of different widths lining an aisle on a green floor, leading into the dark](img/src-pillars.png "PILLARS")
![Flat slabs in turquoise, pink, orange and brown floating at different heights on black](img/src-slabs.png "SLABS")
![Twisting bands in pink, blue and grey-violet winding from the edges into the black distance](img/src-ribbon.png "RIBBON")
![Tumbling cubes and pointed solids in many colours drifting on black](img/src-debris.png "DEBRIS")

| Source | Knobs (K1 to K4) | What you see and what its knobs do |
| --- | --- | --- |
| TUNNEL | SPEED, TWIST, DENSITY, PATTERN | A tunnel rushing by. TWIST turns it either way (64 is still), DENSITY sets how many times the pattern repeats (1 to 4), and PATTERN goes from checks to rings, spokes and weave. |
| TERRAIN | SPEED, HEIGHT, TURN, HAZE | A flight over hills. HEIGHT raises the hills, TURN steers (64 is straight), and HAZE hides more of the distance. |
| GRID | SPEED, TURN, DENSITY, HEIGHT | A grid floor and ceiling. TURN rotates it (64 is still), DENSITY packs the lines closer, and HEIGHT moves the floor and ceiling further apart. |
| GATES | SPEED, TWIST, GAP, FORM | A corridor of frames coming at you one after another, black between them. TWIST turns the frames (64 is still), GAP spaces them further apart, and FORM goes from triangles to squares, hexagons and octagons. |
| CITY | SPEED, HEIGHT, TURN, DENSITY | A low flight down a city avenue at night, between buildings with lit windows. HEIGHT makes the buildings taller, TURN turns where you look (64 is straight ahead), and DENSITY fills the lots with more buildings. |
| STARS | SPEED, TWIST, COUNT, STREAK | Stars streaming out from the centre towards you, on black. TWIST makes the stream spiral and spin (64 is still), COUNT adds more stars, and STREAK lengthens their trails. |
| ROAD | SPEED, CURVE, WIDTH, LANES | A low drive along a road to the horizon at night, under a black sky, with dashed lane lines, solid edge lines, striped kerbs and bands on the ground going by. CURVE makes the bends more winding (0: straight), WIDTH widens the road, and LANES sets how many lanes (1 to 4). |
| SEA | SPEED, SCALE, GLOW, HEIGHT | The sea at night under a moon and a black sky, the waves catching its light in a glittering path. SCALE makes the waves finer, GLOW makes the path wider and brighter, and HEIGHT raises your view above the water. |
| PILLARS | SPEED, GAP, HEIGHT, SWAY | A way down an aisle of rectangular pillars, each with its own width and depth, on a banded floor, into the dark. GAP spaces the pillars further apart, HEIGHT makes them taller (from low blocks you look down on to pillars reaching out of sight), and SWAY makes the aisle wind (0: straight). |
| SLABS | SPEED, SIZE, SPREAD, WAVE | A flight among slabs floating in the dark, looking down a little. SIZE makes them bigger, SPREAD scatters them higher and lower (0: a floor of them below you), and WAVE makes them bob further (0: they don't). |
| RIBBON | SPEED, TWIST, WIDTH, COUNT | Bands winding ahead into the dark, coming past you, a different colour on each side. TWIST twists them either way (64 is flat), WIDTH makes them wider, and COUNT sets how many (1 to 4). |
| DEBRIS | SPEED, COUNT, SIZE, FORM | A drift of tumbling solids coming at you and passing by, on black, the whole drift slowly rolling. COUNT sets how many (8 to 64), SIZE makes them bigger, and FORM goes from 4-faced solids to cubes, 8-faced solids and a mix of all three. |

### Patterns

![Blobs with cyan, pink and yellow outlines flowing over black](img/src-plasma.png "PLASMA")
![Rows of wavy stripes with rainbow fringes at their edges](img/src-waves.png "WAVES")
![Hexagonal tiles in pastel colours on black, some turned edge-on into thin slivers](img/src-tiles.png "TILES")
![Thin wavy lines of many colours looping across a black background like contour lines on a map](img/src-contour.png "CONTOUR")
![Angular cells of many colours, bright in the middle, fitted together with black gaps between them](img/src-cells.png "CELLS")
![A tilted checkerboard of black squares and squares in purple, cyan, orange, white and green](img/src-checker.png "CHECKER")
![Rows of many-coloured dots of different sizes on black](img/src-dots.png "DOTS")
![Wavy bars of purple, green and orange light across a black background, brightest along their middles](img/src-raster.png "RASTER")

| Source | Knobs (K1 to K4) | What you see and what its knobs do |
| --- | --- | --- |
| PLASMA | SPEED, SCALE, WARP, BANDS | Flowing waves of colour. SCALE makes them finer, WARP bends them, and BANDS adds more stripes. |
| WAVES | SPEED, ACROSS, DOWN, BEND | Bands of colour from two crossing waves, with soft colour fringes at their edges. ACROSS and DOWN set how many waves fit each way, and BEND makes the bands sway. |
| TILES | SPEED, SCALE, FLIP, FORM | Tiles covering the screen turn over as a wave runs across them, a different colour on the back. SCALE makes the tiles smaller, FLIP turns them further (0 keeps them flat), and FORM goes from triangles to squares and hexagons. |
| CONTOUR | SPEED, SCALE, LINES, WIDTH | Thin coloured lines on black, tracing the heights of slowly moving waves like contour lines on a map. SCALE makes the waves smaller, LINES draws more lines (3 to 18), and WIDTH makes them thicker. Higher lines are brighter, so with CONTOUR as layer A and the KEY blend, raising FLOOR removes the lower ones first (see Layer B below). |
| CELLS | SPEED, SIZE, GAP, SCATTER | Cells slowly circling and drifting across the whole screen, each its own colour, bright in the middle and darker towards the edge. SIZE makes the cells larger, GAP widens the black gap where two meet (0: none), and SCATTER makes their shapes more uneven (at 0 they keep to rows and columns, close to squares). |
| CHECKER | SPEED, SCALE, TURN, WARP | A checkerboard drifting and turning, its squares swelling and shrinking, each coloured square brightest in the middle and the others black. SCALE makes the squares smaller, TURN turns it either way (64 is still), and WARP bends it in waves (0: flat). |
| DOTS | SPEED, SCALE, WAVE, FORM | Rows of dots on black, like printed halftone, their sizes following slow waves that drift across. SCALE gives more, smaller dots, WAVE makes the sizes differ more (0: all the same), and FORM goes from circles to squares, diamonds and lines. |
| RASTER | SPEED, COUNT, WIDTH, BEND | Bars of light across the picture on black, rising and falling as if lying round a turning drum, each its own colour, bright in the middle and fading at the edges. The nearer ones are wider and brighter and pass over the farther ones. COUNT sets how many there are (1 to 12), WIDTH makes them thicker, and BEND makes them wavy (0: straight). With RASTER as layer A and the KEY blend, raising FLOOR thins them to their bright cores (see Layer B below). |

### Objects

![A ring of many-coloured flat faces on black](img/src-solid.png "SOLID")
![A cluster of thin, many-coloured triangular shards floating on black](img/src-shards.png "SHARDS")
![A solid with many-coloured flat faces floating on black](img/src-crystal.png "CRYSTAL")
![Solids of white, green and purple lines, nested one inside another on black](img/src-wire.png "WIRE")
![A knotted tube in many colours floating on black](img/src-knot.png "KNOT")
![A lumpy faceted ball in blue, violet and green on black](img/src-blob.png "BLOB")
![A cluster of small many-coloured cubes set apart from each other on black](img/src-cubes.png "CUBES")
![Two orange and mint strands twisting across black, joined by rungs like a double helix](img/src-helix.png "HELIX")

| Source | Knobs (K1 to K4) | What you see and what its knobs do |
| --- | --- | --- |
| SOLID | SPIN, SIZE, WOBBLE, TILT | A tumbling ring on black, good for showing off trails. SIZE makes it bigger, WOBBLE ripples it, and TILT adds tumble either way from 64. |
| SHARDS | SPEED, SPREAD, COUNT, SIZE | A swarm of tumbling shards. SPREAD scatters them (0 packs them into one cluster), COUNT adds more, and SIZE makes each shard bigger. |
| CRYSTAL | SPIN, SIZE, SPIKE, FORM | A turning regular solid. SIZE makes it bigger, SPIKE draws each face out into a point for a star shape, and FORM goes from 4 faces to 6, 8, 12 and 20. |
| WIRE | SPIN, SIZE, COPIES, FORM | Solids made of lines only, nested inside each other, each turning its own way. SIZE makes them bigger, COPIES sets how many (1 to 6), and FORM goes from 4 faces to 6, 8, 12 and 20. |
| KNOT | SPIN, SIZE, THICK, FORM | A knotted tube turning, with colours running along it. SIZE makes it bigger, THICK makes the tube thicker, and FORM picks one of four knots. |
| BLOB | SPIN, SIZE, BUMPS, LOBES | A soft ball turning, its surface swelling and sinking in slow waves. SIZE makes it bigger, BUMPS makes it swell further (0: a plain ball), and LOBES adds more swellings. |
| CUBES | SPIN, SIZE, COUNT, BREATH | A cluster of cubes turning as one. SIZE makes it bigger, COUNT puts 2, 3 or 4 cubes on a side (8, 27 or 64 cubes), and BREATH sends a wave through them, growing and shrinking each in turn as the cluster spreads and closes (0: still, with a gap between cubes). |
| HELIX | SPIN, SIZE, TURNS, STRANDS | Strands winding round an axis that lies across the screen and sways, with rungs between pairs when there are 2 or 4. SIZE makes it wider, TURNS adds more turns across, and STRANDS sets how many (1 to 4). |

### Shapes

![Upright bars of many colours and different heights standing side by side on black, each with a pale cap](img/src-bars.png "BARS")
![A thin, many-coloured line on black, crossing over itself in wide loops](img/src-scope.png "SCOPE")
![Orange, grey-violet and dark teal rings, one inside another on black](img/src-pulse.png "PULSE")
![Thin white, violet, green, blue and orange beams fanning upward from the bottom on black](img/src-laser.png "LASER")
![Many-coloured spiral arms winding out from the centre over black](img/src-spiral.png "SPIRAL")
![Rings of blue, cyan, yellow and white petals around a bright centre on black](img/src-mandala.png "MANDALA")
![Square blocks of many colours lit here and there on black](img/src-blocks.png "BLOCKS")
![Small pieces of coloured paper scattered and tumbling on black](img/src-confetti.png "CONFETTI")

| Source | Knobs (K1 to K4) | What you see and what its knobs do |
| --- | --- | --- |
| BARS | SPEED, GAP, COUNT, FORM | Bars rising and falling like a level meter on black, a bright cap on each. GAP widens the black between them, COUNT sets how many (4 to 32), and FORM goes from bars rising from the bottom to bars reaching up and down from the middle, sideways bars reaching left and right from the middle, and stacked blocks. |
| SCOPE | SPEED, RATIO, WIDTH, FORM | A bright line on black, like an oscilloscope's, drawing a figure that keeps changing and slowly turns. RATIO adds more loops in eight steps, WIDTH thickens the line, and FORM goes from two crossing waves to a ring of petals, a curve of many small loops and a wave across the screen. |
| PULSE | SPEED, WIDTH, GAP, FORM | Outlines born in the middle one after another on black, each turned a little, growing and fading as they go. WIDTH thickens the lines, GAP spaces them further apart, and FORM goes from circles to triangles, squares and hexagons. |
| LASER | SPEED, SPREAD, COUNT, FORM | Beams of light sweeping to and fro on black. SPREAD widens the fan, COUNT sets how many (1 to 16), and FORM goes from beams rising from below to beams crossing from the lower corners, beams turning out from the middle, and beams from above and below. |
| SPIRAL | SPEED, ARMS, WIDTH, CURL | Spiral arms winding out of the middle and turning, on black. ARMS sets how many (1 to 8), WIDTH makes them fill more of the circle, and CURL winds them tighter (0: straight spokes). |
| MANDALA | SPIN, SIZE, LAYERS, POINTS | Rings of petals round a bright centre on black, each ring turning its own way and breathing. SIZE makes it bigger, LAYERS sets how many rings (1 to 6), and POINTS how many petals each ring has (3 to 12). |
| BLOCKS | SPEED, SCALE, AMOUNT, FORM | A grid of blocks on black, lighting up and going out. SCALE makes the blocks smaller, AMOUNT lights more of them (a few at 0, all at 127), and FORM goes from lighting at random to a sweep across, rings spreading from the middle and blocks falling down the columns. |
| CONFETTI | SPEED, SIZE, COUNT, FORM | Flat pieces fluttering down on black, turning and flipping over to show a back of another colour. SIZE makes them bigger, COUNT sets how many (24 to 160), and FORM goes from squares to triangles, strips and a mix of all three. |

### The sources' list

To choose a source by its look, hold SEL for about 0.7 seconds, on any page. A list takes the place of the picture on the FM-1's screen: all 36 sources as small pictures, six to a row, in the order ALGORITHM goes through them. The picture sent to your computer stays as it was.

![The sources' list: small pictures of the sources, six to a row, GRID with an orange frame and WAVES with a white one, and SOURCE A over GRID's knobs](img/screen-list.png "The sources' list, holding A")

An orange frame marks the source of the layer you're holding, and a white frame the other layer's. While you hold A and B isn't drawn (MIX at 0), B's frame is dim. The pictures are stills, except those of the sources on A and B that are being drawn now.

| Control | In the list |
| --- | --- |
| ALGORITHM | Picks the source before or after, as always. |
| SELECT | Moves up or down a row, in the same column, and wraps round. |
| OCT+ | Switches to the other layer. The list stays open. |
| K1 to K4 | Turn the source's knobs, as on the SOURCE page. |
| SEL or a page button | Closes the list. |

With a step held, ALGORITHM and SELECT lock that step's source (see 8. Steps and hits).

### Layer B

Layer B is a second picture source, drawn together with the main one. It starts on WAVES with MIX at 0, so you don't see it yet. Raise MIX on HOME, and a second picture comes into whatever scene you're in.

The B at the left of the header brightens, with a grey line under it for MIX (see 4. The screen).

To change B's picture, press OCT+ so that you're holding B. ALGORITHM then changes B's source, and SEL opens SOURCE B, with B's own four knobs. Press OCT+ again to go back to A.

![The SOURCE B page: city buildings with waves of colour behind them, A CITY and B PLASMA in the header with B's letter orange, and SOURCE B over the knobs SPEED 40, SCALE 70, WARP 30 and BANDS 3](img/screen-grab.png "SOURCE B with PLASMA's knobs")

Elsewhere, as with B HUE or the TARGET list of a hit, names of things that belong to layer B have the B in a small box, as in the header. B remembers its knobs for each source, apart from A's, so you can use the same source on both layers with different settings.

A is the front layer and B sits behind it, and MIX sets how much of B comes in: at 0 you see A alone. The one exception is the blend called OVER, which puts B in front.

How the two are put together is set on the LAYER page: press REC.

| Knob | Setting | What it does |
| --- | --- | --- |
| K1 | MIX | How much of B comes in, 0 to 127. The same value as MIX on HOME. |
| K2 | BLEND | How B joins the picture. |
| K3 | FLOOR | How dark still counts as black, with every blend. |
| K4 | ANGLE, SPREAD or BAND | The blend's own setting. Its name and job change with BLEND, and some blends have none (see the tables below). |

![The LAYER page: city buildings with waves of colour showing through the sky between them, A CITY and B PLASMA in the header with B underlined, and the knobs MIX 127, BLEND KEY, FLOOR 2 and BAND 0](img/screen-layer.png "KEY: PLASMA showing through the holes in CITY")

B's colours are set on row 2 of the COLOUR page. B HUE starts at 8, which sets the two layers' colours apart, and you can give B a palette of its own there, too (see 7. Effects and colour).

When B isn't drawn, the line above the knobs says B MIX 0, on the LAYER page, on SOURCE B and on row 2 of COLOUR. Turn ALGORITHM while holding B, and the header says the same.

| BLEND | What you see | K4 |
| --- | --- | --- |
| LIGHTEN | The brighter of A and B shows. | – |
| ADD | Their brightness is added together. | – |
| DIFF | Shows the difference: where the two are equally bright, it goes black. | – |
| KEY | A's dark parts are holes. Raising MIX brings B up in them, and at 127 the holes show B as it is. | BAND |
| OVER | B is in front, and its dark parts are holes that show A. Raising MIX brings the rest of B up over A, and at 127, A shows only through the holes. | BAND |
| MASK | B's dark parts darken A. | – |
| WARP | B's bright parts push A sideways, and B's colour pushes it up or down. B itself isn't seen. | ANGLE |
| TINT | B's brightness turns A's colours round. B itself isn't seen. | SPREAD |

| Setting | Range (starting value) | What it does |
| --- | --- | --- |
| FLOOR | 0 to 15 (0) | How dark still counts as black. With LIGHTEN, ADD and DIFF it works on B, so raising it stops B's faint parts muddying A. With MASK, raising it makes more of B count as black, so more of A goes dark. With KEY it sets how much of A's dark becomes holes, and with OVER how much of B's; at 0 only pure black does. With WARP and TINT it works on B, so raising it stops B's dark parts pushing A or turning its colours. |
| ANGLE | 0 to 127 (0) | Turns the direction of WARP's push. The whole range is one full turn. |
| SPREAD | 0 to 127 (63) | How far TINT turns A's colours. Higher turns them further. |
| BAND | 0 to 15 (0) | With KEY and OVER, limits B to a few shades (steps of brightness) next to FLOOR, so it shows in only some parts of the picture. With KEY, that many of A's shades from FLOOR down become holes, and with OVER, that many of B's shades just above FLOOR come over A; 0 means no limit. Set a BAND and turn FLOOR to move it from part to part. |

Where B is black, the main picture is left as it is, except with KEY and MASK. The effects, the black keys and the colour settings work on the two layers together. The exception is B PALETTE, which sets B's own colours (see 7. Effects and colour).

Steps can lock layer B, so it can change from step to step (see 8. Steps and hits). While you hold a step with its own BLEND, K3 is that blend's setting. LFOs can move layer B too (see 9. LFOs).

---

## 7. Effects and colour

### Effects

Press FX for the EFFECTS page. It has three rows: from another page, FX opens row 1, and on this page each press moves to the next row when you let go. FEEDBACK and ZOOM are also on HOME.

Row 1 is KEY EFFECTS, which sets how the black keys act (see KEY EFFECTS below). MIRROR, MOSAIC and GLITCH are black-key effects, so they have no knobs on the other rows.

| Row | Parameter | What it does |
| --- | --- | --- |
| 2 | FEEDBACK | Leaves trails behind what moves. 0 is off, more is longer. |
| 2 | ZOOM | Makes the trails drift outward (+) or inward (−). |
| 2 | ROTATE | Turns the trails. 0 is straight. |
| 2 | TRAIL HUE | Changes the trails' colour as they fade. Turn it past about 20 either way. |
| 3 | RIPPLE | Bends the picture's rows sideways in a slow wave. 0 is off, more bends further. |
| 3 | TILE | Shrinks the picture and repeats it: OFF, 2x2, 3x3 or 4x4. |
| 3 | EDGE | Leaves only the outlines glowing. 0 is off, more goes further that way. |
| 3 | POLAR | Wraps the picture round a ring; 0 is off. Turned right, its bottom is in the middle; turned left, it goes inside out, with its top in the middle and its bottom round the outside. Either way it goes down the right side and back up the left as its mirror image, so no join shows, and the further you turn, the further round it goes. |

ZOOM, ROTATE and TRAIL HUE work on the trails, so raise FEEDBACK first. Their names and values are dark while FEEDBACK is low and brighten as you raise it, fully lit from about 64 (about half way). If a step, an LFO or a hit raises FEEDBACK, they are lit at once, and ZOOM on HOME does the same.

![The EFFECTS page, row 3, with TILE at 3x3: the ring and its trails repeated in three rows of three, with SCENE and 1 to 8 in the header, and the knobs RIPPLE 0, TILE 3x3, EDGE 0 and POLAR 0](img/screen-effects.png "TILE set to 3x3")

### Colour

Press EDIT for the COLOUR page.

| Row | Parameter | What it does |
| --- | --- | --- |
| 1 | PALETTE | SPECTRUM, EMBER, ICE, ACID, NEON, DUSK, MOSS, SIGNAL, DUO, MONO. |
| 1 | HUE | Shifts the palette's colours around. |
| 1 | CYCLE | Keeps the colours moving, either way. 0 holds them still. |
| 1 | LIGHT | High values turn bright parts white sooner. Low values keep colours deeper. |
| 2 | B PALETTE | Layer B's palette: SAME (the default), or one of PALETTE's ten. |
| 2 | B HUE | Shifts B's colours round B's palette, 0 to 15. |

![The COLOUR page: flowing waves in red, orange and yellow, with the knobs PALETTE EMBER, HUE 0, CYCLE 0 and LIGHT 38](img/screen-colour.png "PALETTE set to EMBER")

Press EDIT again for row 2. With B PALETTE at SAME, B uses the same palette as A (the main source). Choose a palette, and B gets colours of its own.

While B uses a palette different from A's, A uses 12 of its palette's 16 colours and B uses 4 of its own. Choosing the same palette as A is the same as SAME.

B PALETTE shows only while B is drawn (MIX above 0) with a BLEND that shows B's own colours: LIGHTEN, ADD, DIFF, KEY or OVER. With MASK, WARP and TINT the picture is in A's colours, so B PALETTE does nothing.

![Row 2 of the COLOUR page: WAVES in ICE over PLASMA in EMBER, with the knobs B PALETTE ICE and B HUE 8](img/screen-bpal.png "B in the ICE palette")

### Black keys

Hold a black key to add an effect, and let go to take it away. You can use several at once, and the header names the effects that are on (see 4. The screen).

To keep an effect on without holding its key, **latch** it: hold FX, press the black key, and let go. Hold FX and press it again to turn it off. You can also press a latched key by itself: the effect stays on while you hold it and goes off when you let go.

Latched effects show in orange. They stay on when the scene changes, but aren't stored in scenes, and they are all off after power off.

Pressing FX still goes to the EFFECTS page. If you press a black key while holding it, the page stays on the row it shows.

> **Flashing light:** The STROBE and ROLL black keys make the picture flash fast (ROLL rapidly repeats the step's hits, HIT 2's FLASH too). So does a HIT or LFO with FLASH as its TARGET (see 8. Steps and hits). A latched STROBE or ROLL keeps flashing until you turn it off. Flashing images can affect people with photosensitive epilepsy, so warn your audience and use them with care.

From the left, the black keys sit in groups of 3, 2, 3, 2 and 1. The groups look after light and the beat, time, movement, shape and GLITCH.

| Black key | Effect | What it does |
| --- | --- | --- |
| 1st (left) | BLACK | Blacks the picture out. |
| 2nd | STROBE | Flashes white. KEY EFFECTS sets how fast (every 1/16 note by default). It follows the tempo, whatever the RATE. |
| 3rd | ROLL | Stays on the step you pressed it on and repeats its hit, at the rate set in KEY EFFECTS (1/32 by default). |
| 4th | FREEZE | Holds the picture still. Colour changes still work. |
| 5th | REVERSE | Runs the picture's motion backwards. The beat, the LFOs and the colour cycling carry on as usual. |
| 6th | RUSH | Moves the picture faster. KEY EFFECTS sets how much (x4 by default). |
| 7th | SMEAR | Long trails, drawn inwards in a swirl. The picture also moves twice as fast. KEY EFFECTS sets the length of the trails and the strength of the swirl. |
| 8th | SHAKE | Jumps the picture to a new position on every 1/16 note. KEY EFFECTS sets how far. |
| 9th | MIRROR | Mirrors. KEY EFFECTS sets which way (QUAD by default). |
| 10th | MOSAIC | Breaks the picture into blocks. KEY EFFECTS sets their size. |
| 11th (right) | GLITCH | Tears rows of the picture sideways. KEY EFFECTS sets how heavy. |

While ROLL is on, the picture stays on the step that was playing when you pressed it, locked values included, and that step's hit (see 8. Steps and hits) repeats. It starts at once, even on a step that normally has no hit.

The pattern keeps running underneath, so when ROLL goes off, the picture is back on the current step.

### KEY EFFECTS

Row 1 of the EFFECTS page sets how the black keys act. It shows the eleven black keys as tall boxes where they lie on the keyboard, in groups of 3, 2, 3, 2 and 1, with their names written upwards.

A key you're holding has its box filled light amber, and a latched key's box is orange. The key you pressed last gets a white frame once its effect is off.

Press a black key on any page, and it becomes the one shown here. The line under the boxes gives its name and setting, and K1 changes the setting; K2 to K4 do nothing on this row.

| Black key | What K1 sets | Values | Default |
| --- | --- | --- | --- |
| STROBE | How fast it flashes | 1/4, 1/8, 1/16 | 1/16 |
| ROLL | How fast it repeats | 1/8, 1/16, 1/32 | 1/32 |
| RUSH | How many times faster | x2, x4, x8 | x4 |
| SMEAR | How long the trails are and how strong the swirl | 0 to 127 | 64 |
| SHAKE | How far the picture jumps | 0 to 127 | 64 |
| MIRROR | Which way it mirrors | SIDE, FLIP, QUAD | QUAD |
| MOSAIC | Block size | 0 to 127 (no blocks below 16) | 64 |
| GLITCH | How heavy the tearing is | 0 to 127 | 110 |

BLACK, FREEZE and REVERSE have no setting.

There is one set of KEY EFFECTS for the whole instrument. It isn't stored in scenes, and changing scenes or resetting a scene leaves it as it is.

It is saved when you move to another page or row, and stays after power off. KEY EFFECTS can't be locked to steps or be the TARGET of an LFO or a hit.

![Row 1 of the EFFECTS page: under the words KEY EFFECTS, eleven tall boxes with the black keys' names written upwards, in groups of 3, 2, 3, 2 and 1. MIRROR is filled orange, SMEAR light amber, MOSAIC has a white frame, the line below reads MOSAIC 64, and the header names SMEAR in white and MIRROR in orange](img/screen-keys.png "MIRROR latched, SMEAR held, MOSAIC pressed last")

---

## 8. Steps and hits

### Steps

The 16 white keys are 16 steps, each a sixteenth note (RATE on the SEQUENCE page changes that). Just tap a key to turn its step on or off.

When an on step plays, it **hits**: the picture reacts for a moment. In the step row, on steps are filled, off steps are outlines, and a bar marks the playing step.

Steps past LENGTH are dimmer and don't play.

### Hits

Press ENV to choose what a hit does. A hit can do three things at once: rows 1, 2 and 3 are HIT 1, HIT 2 and HIT 3, and every step that hits sets off all three.

Press ENV again, or turn SELECT, to move between the rows. The line above the knobs shows which one you're on.

| Parameter | What it does |
| --- | --- |
| TARGET | What the hit moves: OFF, a setting from the HOME, SOURCE, LAYER, EFFECTS or COLOUR pages (except KEY EFFECTS; POLAR and B PALETTE come last in the list), the source itself (A's or B's), PUNCH (zooms in) or FLASH (turns toward white; see the flashing light note in 7. Effects and colour). The sources' own knobs are listed with a boxed A or B in front, such as A SPEED, and B's source with a boxed B. |
| DECAY | How long the hit lasts: with DROP, from very short to about 1.5 seconds. SWELL and GATE last about twice as long. |
| SHAPE | DROP (jumps at the step and falls away), SWELL (rises over the time, then is gone), GATE (holds for the time, then is gone). The knob draws this motion as a small curve, upside down when DEPTH is below 0. |
| DEPTH | How far it moves: its top, 63, is the value's whole range, and 32 about half. Negative values go the other way, and 0 does nothing. For settings picked by name (SOURCE, PALETTE, TILE, BLEND and so on) and for HUE and B HUE, it counts places along the list instead: 1 is the next one. It stops halfway round the list, so + and − together reach every one. A source's knobs with only a few choices count them too: names such as FORM go round, and numbers such as COUNT stop at their ends, so there DEPTH can reach every one either way. |

![The HIT page while playing: a hit has zoomed into the tunnel, every fourth step is on, and the knobs are TARGET PUNCH, DECAY 127, SHAPE GATE with a small curve of it, and DEPTH 60](img/screen-hit.png "HIT 1 in the middle of a hit")

PUNCH and FLASH have no knob of their own and rest at 0, so they only show through a hit or an LFO. The knobs of HIT 1 to 3, and CHANCE, can't be a HIT's TARGET.

At the start, HIT 1 is PUNCH (DEPTH 20) and HIT 2 is FLASH (DEPTH 12), both DROP with DECAY 50, and HIT 3 is OFF. To jump the colours, choose HUE as a TARGET. With LIGHT as the TARGET and a negative DEPTH, the picture dips dark on each hit.

A hit keeps its step's TARGET, DECAY, SHAPE and DEPTH to the end. Moving on to the next step doesn't change it, until another hit comes.

### A step's own settings

Hold a white key and turn a knob: that step now has its own value. This is called a **lock**, and you can hold several keys at once. While you hold a key, the picture shows that step.

A lock remembers how far the step is from the knob's own value (the base), and the panel shows it as +5 or −20. Turn a knob without holding a step, and the locked steps move with it, each keeping its difference.

Say SPEED is at 64 and you set a step to +20: that step plays 84. Turn SPEED to 74, and the step plays 94. Your hand on the knob and the pattern add up, so the locked steps don't fall out of your hand's movement.

A step's value stops at the minimum and maximum, but the difference is kept, so when the knob comes back, the step is the base plus the difference again. HUE and B HUE go round: HUE at 14 with +3 plays 1.

Turning a knob while you hold a step changes the difference shown on the panel. When the step's value is stopped at an end, only the number may change, not the picture. Bring the difference back to 0 to remove that lock.

| While holding steps | What happens |
| --- | --- |
| Turn K1 to K4 | Locks the values on this row, as differences from the base (or the chosen one, for settings picked by name). Change page or row first to reach others. |
| Turn ALGORITHM | Locks a different source on the layer you're holding. |

To clear a step's locks, hold HOME and press its white key. Keep HOME held and press more keys, or sweep along the keyboard, to clear many at once.

These key presses don't turn steps on or off, and don't count as holding a step. Since you press HOME, the panel moves to the HOME page. If you hold a step first and then press HOME, you only go to HOME, and no locks are cleared.

Settings you pick by name, such as the source of A or B (ALGORITHM), PALETTE, B PALETTE, TILE, BLEND, a HIT's TARGET and SHAPE and a source's FORM, lock to the one you chose, not to a difference. Turning the knob later leaves the step as it is. To remove such a lock, hold HOME and press the step's key (this clears all of that step's locks).

On a step with its own source, locked with ALGORITHM, the differences on the four SOURCE knobs start from that source's own knob values. This is the same for A and B.

A step with locks shows a dot under it, and its locks apply even if the step is off (it just doesn't hit). Holding a key without turning anything changes nothing.

You can lock anything on HOME, SOURCE, LAYER, EFFECTS, COLOUR and HIT, plus the sources and CHANCE (see 10. Scenes, growth and AUTO). That includes all of layer B, such as its source or MIX, and all twelve values of HIT 1 to 3. Tempo, length, swing, RATE, AUTO, ORDER, the LFOs, KEY EFFECTS and the other growth settings can't be locked, so every step is the same length.

### Tempo and sequence

Press SEQ for the SEQUENCE page. The tempo goes back to 120 BPM at power-on. It can also follow an outside MIDI clock (MIDI clock below).

| Parameter | What it does |
| --- | --- |
| TEMPO | 40 to 240 BPM: one BPM per click turned slowly, up to 4 turned fast. From a value in between, such as 128.7, it goes to 128 or 129 first. |
| LENGTH | 1 to 16 steps. |
| SWING | 50 (straight) to 75. |
| RATE | How long a step is: 1/32, 1/16 (the default), 1/8, 1/4, 1/2 or 1/1. |

![The SEQUENCE page: a grid, the last four of the 16 steps dimmed, and the knobs TEMPO 120.0, LENGTH 12, SWING 58 and RATE 1/16](img/screen-sequence.png "LENGTH at 12, with some swing")

RATE sets the speed of the whole pattern. Every step is the same length, so 16 steps take one bar at 1/16, two at 1/8, four at 1/4, eight at 1/2, sixteen at 1/1 and half a bar at 1/32. Turned while playing, it changes on the next beat, so the steps stay on the beat.

At 1/2 and 1/1 the pattern is long, so a stored scene waits longer for the first step, and AUTO's 1 LOOP is longer too. Press PLAY to switch at once. RATE is stored with the scene. It doesn't change the speed of the LFOs.

You can also tap OCT− in time to set the tempo. It follows the last four gaps between your taps, and a pause of more than two seconds starts over.

Hold OCT− and turn SELECT to set the tempo 0.1 BPM per click, from any page. The page stays where it is. Turned fast, it moves up to 1.6 BPM a click, and the header shows the BPM. Tap to get close, then use SELECT to fine-tune.

To stop the sequencer, hold PLAY: after 0.7 seconds it stops while you're still holding, and the header says STOPPED. Press PLAY to play again from the first step. Holding that press doesn't stop it again.

While stopped, the steps don't move, but the picture does, and the LFOs keep the tempo. Locks and hits don't play, so you see the knobs' own values.

Growth and AUTO wait while stopped. A stored scene picked with PRESETS comes in once you stop turning, and you can still tap the tempo.

### MIDI clock

When MIDI clock comes in over USB (the same cable as the camera) or the TRS jack, it follows it automatically, with nothing to set up. Bluetooth is not used.

The header shows `MIDI CLOCK` for a moment when it starts following, and for as long as it follows, K1 on the SEQUENCE page is named `MIDI BPM` instead of TEMPO.

The count of clocks sets the position of the steps as well as the tempo, so it does not drift however long it runs. Steps, hits, LFOs and the black-key effects that move with the tempo (STROBE, ROLL, SHAKE) all ride on this beat.

| When | What happens |
| --- | --- |
| The sender sends Start | The next clock is the first step. A waiting scene comes in with it, as with PLAY |
| The sender sends Stop | Nothing stops, and the sequencer keeps playing |
| You press PLAY | That moment is the first step. The tempo does not change |
| You turn TEMPO, tap OCT−, or hold OCT− and turn SELECT | The tempo does not change. The header shows `MIDI CLOCK` |
| The clock stops coming | After about half a second the header shows `CLOCK LOST`, and it keeps running at the last tempo. You can set the tempo by hand again |

- With gear that does not send Start, or when playback begins in the middle of a song, set the first step with PLAY.
- While the sequencer is stopped by holding PLAY, Start does not play it; only PLAY does. The LFOs still follow the clock while stopped.
- If clock comes from both USB and the TRS jack, it follows only the one that came first. It does not react to other MIDI, such as notes.

---

## 9. LFOs

An LFO turns a knob back and forth for you. There are three: press LFO, and rows 1, 2 and 3 are LFO 1, 2 and 3.

Press LFO again, or turn SELECT, to move between the rows. The line above the knobs names the one you're on: LFO 1, LFO 2 or LFO 3.

| Parameter | What it does |
| --- | --- |
| TARGET | What it moves: OFF, a setting from the HOME, SOURCE, LAYER, EFFECTS or COLOUR pages (except KEY EFFECTS; POLAR and B PALETTE come last in the list), the source itself (A's or B's), CHANCE, PUNCH, FLASH, or a HIT's DECAY, SHAPE or DEPTH (not a HIT's TARGET). The sources' own knobs are listed with a boxed A or B in front, such as A SPEED, and B's source with a boxed B. A HIT's are listed with its number, such as H1 DECAY or H3 DEPTH. |
| RATE | How long one cycle takes: 1/16, 1/8, 3/16, 1/4, 3/8, 1/2, 3/4, 1 BAR, or 2, 3, 4, 6, 8, 12, 16, 24 or 32 BARS. LFO 1 starts at 1 BAR, LFO 2 at 4 BARS and LFO 3 at 8 BARS. |
| SHAPE | SINE, TRIANGLE, RAMP, SQUARE, RANDOM, DRIFT (wanders smoothly). The knob draws the motion as a small curve (for RANDOM and DRIFT, just an example), upside down when DEPTH is below 0. |
| DEPTH | How far it moves: its top, 63, is the value's whole range, and 32 about half. Negative values go the other way, and 0 does nothing. For settings picked by name and for HUE and B HUE, it counts places instead: 1 swings one either side, up to all of them. With TRIANGLE or RAMP, each one shows for the same time. A source's knobs with only a few choices count them too: names such as FORM go round, and numbers such as COUNT stop at their ends, so there DEPTH can reach every one either way. |

![The LFO page: the trails of a tumbling ring swirl round, with the knobs TARGET ROTATE, RATE 1 BAR, SHAPE SINE with a small wave, and DEPTH 54](img/screen-lfo.png "LFO 1 swinging the rotation of the trails")

An LFO swings to both sides of the knob's value, while a hit (see 8. Steps and hits) moves it one way. HUE, B HUE and named choices go round; the others stop at their ends. If two or three LFOs share one TARGET, their movements add up.

The LFOs follow the tempo and line up with the first step when you press PLAY.

---

## 10. Scenes, growth and AUTO

A scene keeps the steps, the locks and every knob setting, layer B's included. It doesn't keep the tempo, AUTO, ORDER or KEY EFFECTS, so those carry on with your music.

| To do this | Do this |
| --- | --- |
| Pick a scene | Turn PRESETS and stop on the number you want. A stored scene comes in at the next first step, and an empty one after about 0.3 seconds. While stopped, a stored one does too. |
| Cut to a scene at once | Turn PRESETS, then press PLAY right away. The pattern jumps to the first step and the scene comes in. |
| Store | Press SAVE. It stores at once, and the header says STORED. |
| Make a variation | Change the current scene as you like, turn PRESETS to an empty scene, and press SAVE. |
| Start a scene over | Set RESET to SCENE in SETTINGS, then hold SAVE (see 11. Settings). |

![The HOME page while playing: a ring on black, and in the header 1 is underlined in white while the picked 2 blinks amber](img/screen-scene-waiting.png "Scene 2 waiting to come in")

An empty scene doesn't change the picture, so its number moves after about 0.3 seconds. Your changes come with you, and storing them there makes a variation. When a stored scene comes in, it replaces what's playing, and any changes you haven't stored are lost (the dot in the header shows them; see 4. The screen).

Scenes you only pass while turning PRESETS aren't loaded, just the one you stop on. To take your changes with you, don't pause on a stored scene on the way.

At power-on, the last scene you stored comes back, at 120 BPM with AUTO off.

### Changing by itself

Press ARP for the GROWTH page. It gathers what keeps the picture changing while your hands are off: growth on row 1 and AUTO on row 2. Press ARP again to switch rows.

| | Growth (row 1) | AUTO (row 2) |
| --- | --- | --- |
| What it changes | The current scene's pattern: steps on or off, and their locks. | The scene itself. |
| Where the changes come from | Made up on the spot, at random. | Only your stored scenes. |
| How it changes | A little every few loops. The higher RETURN, the closer it stays to where it began. | All at once, to another scene, every 1 to 16 loops. |
| What stays | The knobs, and layer B. | What's in your stored scenes. |

When AUTO moves to the next scene, whatever growth changed is dropped, and the new scene starts as you stored it. Together, AUTO changes the scene and growth stirs things within it.

### Growth

| Parameter | What it does |
| --- | --- |
| CHANCE | How likely each step is to happen. 127 is always. |
| EVOLVE | How much the pattern changes by itself while playing. 0 is off. |
| EVERY | How often it changes: every 1, 2, 4, 8 or 16 loops. |
| RETURN | How often a change puts a step back the way it was. |

![The GROWTH page while playing: bands of waves, step 2 newly on beside the ones tapped in, dots under a few steps, and the knobs CHANCE 107, EVOLVE 64, EVERY 1 LOOP and RETURN 40](img/screen-growth.png "A pattern that growth has started to change")

A step that doesn't happen has no hit and no locks that time round. A change can turn steps on or off, or give a step new locks, but growth leaves layer B alone.

| On the GROWTH page | What happens |
| --- | --- |
| Turn GROW (row 2) right | Changes the pattern right away, one thing per click. GREW shows in GROW's place for a moment. |
| Turn GROW left, or hold ARP | Goes back to where the growth started. BACK shows in GROW's place, or in the header for ARP. With nothing to take back, holding ARP says NOTHING GREW. |

The place you go back to is the pattern as it was before it started changing. If you edit a step or a lock yourself, or a stored scene comes in, growth starts again from there.

### AUTO

AUTO walks through your stored scenes by itself. Set it on the second row of the GROWTH page.

| Parameter | What it does |
| --- | --- |
| AUTO | OFF, or move on every 1, 2, 4, 8 or 16 loops. |
| ORDER | IN TURN, or SHUFFLE for a random pick. |

AUTO skips empty scenes. Store any changes you want to keep before it moves on.

---

## 11. Settings

Press GLO for SETTINGS. Press GLO again, press any page button or turn SELECT back to leave. The line above the knobs is the same as on the other pages, with SETTINGS at the end of the row of bars.

The picture keeps going behind the page's words, darker and with less colour. The header and the row of steps show as on the other pages.

| Knob | Setting | What it does |
| --- | --- | --- |
| K1 | FPS | Shows the frame rates (USB and LCD) at the top left of the picture. |
| K2 | LOAD | Shows how busy the FM-1 is (a percentage for each of its two cores) at the top right of the picture. |
| K3 | RESET | OFF, or SCENE to start the current scene over with a long press of SAVE. |
| K4 | MASTER | ON (the default): MASTER sets the picture's brightness. OFF: MASTER does nothing, and the picture stays at full brightness. |

The FPS and LOAD numbers sit on small black plates, on the FM-1's own screen only. The camera picture sent to your computer never has them.

![The HOME page with FPS and LOAD on: over a tunnel, USB 29.5 and LCD 29.8 at the top left and 62% and 48% at the top right, each on a black plate](img/screen-rates.png "FPS and LOAD shown")

Turn K1, K2 or K4 right for ON and left for OFF, and K3 right for SCENE and left for OFF. FPS, LOAD and MASTER are saved when you leave SETTINGS, and stay that way after power off.

The page also says whether your computer is taking the picture: USB CAMERA: SENDING or NOT TAKEN.

To start a scene over, turn RESET to SCENE and hold SAVE. Every knob, both sources, layer B, the steps and their locks go back to how they were when Rasterbloom was first installed, while the tempo, AUTO, ORDER and KEY EFFECTS stay as they are.

The stored scene doesn't change until you press SAVE again, which stores the reset scene. RESET goes back to OFF after a reset, when you leave SETTINGS, or when another scene comes in. The page tells you each time what SAVE will do or has done.

![The SETTINGS page: SETTINGS and USB CAMERA: SENDING over the darkened picture, the header with SCENE and 1 to 8 and the row of steps below, FPS, LOAD and RESET OFF and MASTER ON](img/screen-settings.png "SETTINGS")

---

## 12. Troubleshooting

| Problem | What to try |
| --- | --- |
| The picture is black | Turn MASTER up, and check that the BLACK key isn't held or latched. |
| An effect won't go away | It's latched: hold FX and press its black key (see 7. Effects and colour). |
| Turning MASTER doesn't change the brightness | Check that MASTER in SETTINGS isn't OFF (see 11. Settings). |
| Layer B doesn't show | Raise MIX on HOME. With KEY, B shows only in A's dark holes, so you may need to raise FLOOR. With LIGHTEN, ADD, DIFF or OVER, a high FLOOR hides B, so lower it. With WARP and TINT, a high FLOOR takes away B's effect, so lower it there too. With KEY and OVER, a BAND above 0 can leave B nowhere to show, so set it to 0 or turn FLOOR. |
| ALGORITHM or the SOURCE page changes nothing you can see | Check whether B's letter in the header is orange. If it is, you're holding B: raise MIX, or press OCT+ to go back to A. |
| The camera isn't listed | Use a USB cable that carries data, then close and reopen the video app. |
| NOT TAKEN in SETTINGS | Choose Rasterbloom FM-1 in your app, then open SETTINGS again. |
| A step won't turn on | Tap the key briefly, without turning a knob. |
| The steps don't move | The sequencer is stopped: press PLAY. |
| The first step is off although I follow MIDI clock | With gear that does not send Start, or with playback from the middle of a song, the first step is unknown. Press PLAY in time with the start of the music (see 8. Steps and hits). |
| Turning TEMPO or tapping OCT− does nothing | While MIDI clock comes in, the clock sets the tempo. To set it by hand, stop the sender's clock (see 8. Steps and hits). |
| Changes are gone | Press SAVE to store the scene before you switch scene or power off. While there are changes not stored, the scene's number in the header has a dot (see 4. The screen). |
| You want to start a scene over | Set RESET to SCENE in SETTINGS, then hold SAVE (see 11. Settings). |
| There's no sound | Rasterbloom is a video synthesizer and makes no sound. |

If the installer doesn't find the FM-1, use Chrome or Edge, and allow MIDI when the browser asks. Close any other programs that use the FM-1's MIDI port.

If the FM-1 doesn't start after an install, it starts in SAFE MODE after two failed starts. USB still works, so the web installer can reach it: install again, or put the stock firmware back from the same page.

In SAFE MODE, press PLAY to try starting the firmware again. If even safe mode fails twice, the FM-1 drops into the chip's own update mode.

To put the FM-1 in update mode, hold REC while you switch it on. If you installed m-bootloader with the web installer, the installer can reach the FM-1 from there, and holding PLAY instead opens m-bootloader's recovery menu.

Without m-bootloader, REC starts the chip's own update mode, which only the rescue tool can reach. For details, see `base/bsp/tools/fm1_rescue.sh`.
