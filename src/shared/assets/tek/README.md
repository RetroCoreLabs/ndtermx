# Tektronix plot files

Plain Tektronix 4010/4014 streams (ESC FF, then GS and vector addresses) for TDV 2200 graphics
mode. On the RP2350pc: copy a file to the USB stick (8.3 name, root folder; `src/c/tools/rp2350pc_log.py
--put FILE NAME.PLT`), then `plot NAME.PLT` draws it at once and `plot NAME.PLT 9600` draws it as
fast as a 9600 baud line would bring it.

## Made here

Made by `src/c/tools/model_to_plt.py` (11 December 2026) from free data:

| File | Picture | Made from | Licence of the data |
|---|---|---|---|
| `GALILEO.PLT` | Galileo space probe | NASA 3D Resources, [`3D Printing/Galileo/Galileo with armature.stl`](https://github.com/nasa/NASA-3D-Resources/tree/master/3D%20Printing/Galileo) (`--tilt -70`) | NASA: "free and without copyright" ([README](https://github.com/nasa/NASA-3D-Resources)) |
| `GALSPIN.PLT` | Galileo turning, 12 pictures | the same (`--frames 12 --tilt -70`) | the same |
| `HUBBLE.PLT` | Hubble telescope body, parts apart | NASA 3D Resources, [`3D Printing/Hubble Space Telescope/Main body.stl`](https://github.com/nasa/NASA-3D-Resources/tree/master/3D%20Printing/Hubble%20Space%20Telescope) (`--tilt -70`) | the same |
| `WORLD.PLT` | world coast lines | Natural Earth, [`ne_110m_coastline.geojson`](https://github.com/nvkelso/natural-earth-vector/blob/master/geojson/ne_110m_coastline.geojson) | public domain ([terms](https://www.naturalearthdata.com/about/terms-of-use/)) |
| `DNA.PLT` | B-DNA, side view | RCSB PDB [1BNA](https://files.rcsb.org/download/1BNA.pdb) (`--tilt 90 --turn 0`) | CC0 1.0 ([usage policy](https://www.rcsb.org/pages/usage-policy)) |
| `DNASPIN.PLT` | B-DNA turning, 12 pictures | the same (`--tilt 90 --frames 12`) | the same |

## Old plot files elsewhere (not in this repository)

These are real 1970s and 1980s Tektronix files. They are not copied here: the Tek4010 readme says
they are for personal use only.

- Rene Richarz, Tek4010: [`pltfiles/`](https://github.com/rricharz/Tek4010/tree/master/pltfiles)
  ([readme](https://github.com/rricharz/Tek4010/blob/master/pltfiles/00README.txt): collected by
  Chuck Forsberg, kept by Jos Dreesen, "Use them for your personal use only", "Some have errors").
  US map, Snoopy, slinky, UFO, planet, ECG, starship; [`More_pltfiles/`](https://github.com/rricharz/Tek4010/tree/master/pltfiles/More_pltfiles)
  (2010, HAL 9000, Spock, Metropolis, Mona Lisa, Voyage to the Moon, Tektronix logos, maps);
  [`ICEMD_pltfiles/`](https://github.com/rricharz/Tek4010/tree/master/pltfiles/ICEMD_pltfiles)
  (engineering drawings 1980-84: Spacelab, space station, a 3D part with hidden lines, lorry
  wheels); [`animation.plt`](https://github.com/rricharz/Tek4010/blob/master/animation.plt).
  `PointPlot/` (4014 point plot grey pictures) and `ardsfiles/` (ARDS, not Tektronix) were left out.
- dim13, tekpot: [`teapot.tek`](https://github.com/dim13/tekpot/blob/master/teapot.tek), the
  Utah teapot (ISC licence); it starts with xterm's `ESC [ ? 38 h`. The repository's C program also
  draws the teacup and teaspoon.
- GNU plotutils Tektronix samples: [`tek2plot/teksamples`](https://sources.debian.org/src/plotutils/2.4.1-11/tek2plot/teksamples/)
  (`ocpred.tek`, a 1986 astronomy chart; `usmap.tek`). Not opened.
- Tektronix 4051/4052/4054 programs (BASIC, not streams):
  [mmcgraw74/Tektronix-4051-4052-4054-Program-Files](https://github.com/mmcgraw74/Tektronix-4051-4052-4054-Program-Files)
  (Spacewar, Star Trek, Battlestar Galactica Vipers as DATA points, fractals, Hilbert curves).
- PLOT-10 Terminal Control System source (FORTRAN IV):
  [mirror of bitsavers `Tektronix/PLOT_10/TCS_3.0`](https://ftp.mirrorservice.org/sites/www.bitsavers.org/bits/Tektronix/PLOT_10/TCS_3.0/).

## Ronny's list (11 December 2026)

From `Tektronix-Streams.md`; all are in the Tek4010 collection above except the teapot. The
8.3 name is the one used on the board's USB stick.

| Drawing | Download | Stick name |
|---|---|---|
| Spacelab CAD, 1984 | [icemddn_spacelab.plt](https://raw.githubusercontent.com/rricharz/Tek4010/master/pltfiles/ICEMD_pltfiles/icemddn_spacelab.plt) ([reference PNG](https://raw.githubusercontent.com/rricharz/Tek4010/master/pltfiles/ICEMD_pltfiles/icemddn_spacelab.png)) | `SPACELAB.PLT` |
| Mechanical part, 1982 | [assy.plt](https://raw.githubusercontent.com/rricharz/Tek4010/master/pltfiles/ICEMD_pltfiles/assy.plt) | `ASSY.PLT` |
| Second view, 1983 | [assyside.plt](https://raw.githubusercontent.com/rricharz/Tek4010/master/pltfiles/ICEMD_pltfiles/assyside.plt) | `ASSYSIDE.PLT` |
| Space station plan and elevation | [growth_keel.plt](https://raw.githubusercontent.com/rricharz/Tek4010/master/pltfiles/ICEMD_pltfiles/growth_keel.plt) | `KEEL.PLT` |
| Truck components | [wheels.plt](https://raw.githubusercontent.com/rricharz/Tek4010/master/pltfiles/ICEMD_pltfiles/wheels.plt) | `WHEELS.PLT` |
| Utah teapot wireframe | [teapot.tek](https://www.dim13.org/tek/teapot.tek) (the same bytes as dim13/tekpot's) | `TEAPOT.PLT`, without xterm's `ESC [ ? 38 h` in front and `ESC ETX` at the end |
| Starship tactical display | [starship.plt](https://raw.githubusercontent.com/rricharz/Tek4010/master/pltfiles/More_pltfiles/starship.plt) | `STARSHIP.PLT` |
| Snoopy | [05_snoopy.plt](https://raw.githubusercontent.com/rricharz/Tek4010/master/pltfiles/05_snoopy.plt) | `SNOOPY.PLT` |
| Mona Lisa point plot | [mona.plt](https://raw.githubusercontent.com/rricharz/Tek4010/master/pltfiles/More_pltfiles/mona.plt) | `MONA.PLT` |
| Spock portrait (grey point plot) | [spock.plt](https://raw.githubusercontent.com/rricharz/Tek4010/master/pltfiles/PointPlot/spock.plt) | `SPOCK.PLT` |
| Tektronix 4010 scale model (grey point plot) | [zz_scalemodel.plt](https://raw.githubusercontent.com/rricharz/Tek4010/master/pltfiles/PointPlot/zz_scalemodel.plt) | `SCALEMOD.PLT` |

Notes: [collection and usage](https://raw.githubusercontent.com/rricharz/Tek4010/master/pltfiles/00README.txt),
[CAD drawings](https://raw.githubusercontent.com/rricharz/Tek4010/master/pltfiles/ICEMD_pltfiles/readme.txt),
[point plots](https://raw.githubusercontent.com/rricharz/Tek4010/master/pltfiles/PointPlot/README.txt).
The grey point plots use the 4014's point plot mode; whether the TDV 2200 draws them is not
known yet.
