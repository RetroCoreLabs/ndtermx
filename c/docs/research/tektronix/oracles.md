# Tektronix 4010/4014 oracles: emulators, byte files, manuals

Scratch folder: `oracles/tektronix/`, kept outside this repository.
Downloaded here, nothing changed in any repository:
- tek4010/ (git clone of https://github.com/rricharz/Tek4010, depth 1)
- x/xterm-413/ (https://invisible-island.net/datafiles/release/xterm.tar.gz)
- pu/plotutils-2.6/ (https://ftp.gnu.org/gnu/plotutils/plotutils-2.6.tar.gz)
- tek.trm (https://raw.githubusercontent.com/gnuplot/gnuplot/master/term/tek.trm)

Below, "read" means read in the file and line given. "Not checked" means not read. Nothing was built or run.

## 1. Emulators and decoders

### 1a. xterm Tek window (Tekproc.c), Thomas Dickey
- URL: https://invisible-island.net/xterm/ ; version read: xterm-413.
- Licence: MIT/X11 style (x/xterm-413/Tekproc.c, header lines 1-40: "Permission is hereby granted, free of charge").
- Language: C, X11 widget.
- 12-bit addresses: yes. The "extra" byte (second Lo-Y) gives 2 low bits each of X and Y (Tekproc.c lines 1085-1091). TEKWIDTH 4096 (line 126).
- Modes: plot (CASE_PLT_STATE, line 498), point plot (CASE_PT_STATE, line 491), special point plot (CASE_SPT_STATE line 453, CASE_SPT_POINT line 660), incremental plot (CASE_IPL_STATE line 519, pen up/down lines 609-617).
- Character size ESC 8-; : yes (CASE_CHAR_SIZE, line 586, c & 03).
- Line styles: yes, but beam mode is THROWN AWAY: CASE_BEAM_VEC keeps only c & LINEMASK with the comment "only line types" (lines 592-603). So no write-through, no defocus.
- ESC ENQ reply (lines 431-444, TekEnq lines 1268-1292): status byte 064 octal (0x34, "has hard copy unit"), plus 02 when margin 2; then 4 bytes X hi, X lo, Y hi, Y lo, each 040 | 5 bits. Then CR, or CR EOT, or nothing, set by the resource ginTerminator (lines 230-251, 1287-1290). In GIN the same routine is used with the key byte in front.
- Headless: no, needs an X display. A Tek window log can be written (ALLOWLOGGING, line 194) but no picture or vector list on stdout. Not usable as an automatic test oracle without an X server and screenshots. Best as written reference.

### 1b. rricharz/Tek4010
- URL: https://github.com/rricharz/Tek4010
- Licence: GPL-3.0 (tek4010/LICENSE line 1) for the code; the plot files are NOT GPL (see section 2).
- Language: C, GTK + cairo.
- Covers 4010, 4013, 4014, 4015 (repo description).
- 12-bit: handles the 4014 extra byte (src/tek4010.c lines 509-535, "extra data byte of the 4014").
- Special point plot ESC FS with intensity byte (src/tek4010.c lines 233-241, 664-666).
- Character sizes ESC 8 9 : ; (lines 243-246).
- Line styles ESC ` to ESC d, ESC e-g = solid (lines 255-262).
- Defocused ESC h-o: "not supported, ignored" (lines 265-275). Write-through: has a branch (comment at line 277, tube.c line 114 writeThroughMode, line 958) - details beyond that not checked.
- ESC ENQ reply (src/tek4010.c lines 148-157): status 0x20, +2 if left margin is 0, +4 if in alpha mode; then 4 coordinate bytes; then CR (no EOT). NOTE: differs from xterm's 0x34.
- GIN ESC SUB: crosshair; reply is key byte, X hi, X lo, Y hi, Y lo (each value+0x20, 5 bits; lines 125-145, 172-185), then CR after 5 ms.
- Headless: no, GTK window only (src/main.c gtk_ calls lines 108-200). Options include -raw, -noexit, -fast, -nokey (src/tube.c lines 412-494); none writes a picture file (as far as the option list shows; screen dump on ctrl-W, src/tek4010.c line 703, format not checked).
- Most complete on the beam features of the three read, but needs a GUI.

### 1c. GNU plotutils tek2plot
- URL: https://www.gnu.org/software/plotutils/ ; tarball above.
- Licence: GPL-3.0 (plotutils-2.6/COPYING line 2).
- Language: C. Table parser from Berkeley's tek2ps and the X10/X11 xterm parser (tek2plot/tek2plot.c lines 25-28).
- Emulates 4014 with EGM (12-bit), non-interactive only: "not ... GIN mode or status inquiry. It also doesn't support write-through mode or beam defocusing" (tek2plot.c lines 34-39). Line types 0..7 (line 757), margins 1/2 (lines 122-123, 1085-1107).
- Headless: YES. Command line program, reads a Tek byte file, writes SVG, PS, GNU metafile (a plain vector list, readable with `plot -T meta`/`plot`) and others. This is the one tool that turns a byte file into vectors without a screen. (Output formats are known from the plotutils project, NOT checked in this source and not run.)
- plotutils libplot also WRITES Tek bytes (libplot/t_*.c; line styles ESC ` a b c in libplot/t_attribs.c lines 43-62) - usable as a byte generator.

### 1d. gnuplot term/tek.trm (byte generator, not a decoder)
- URL: https://github.com/gnuplot/gnuplot/blob/master/term/tek.trm
- Licence: gnuplot licence (tek.trm lines 8-30: copy and distribute allowed; modified source only as patches).
- Terminals: tek40, vttek, xterm, kc_tek40, km_tek40, selanar, sixeltek, bitgraph (lines 120-138). 10-bit: TEK40XMAX 1024, YMAX 780 (lines 201-202). So it does not exercise 12-bit or beam modes. Good for simple, deterministic test input: `set term tek40xx; set output 'x.tek'`.

### 1e. MAME
- https://github.com/mamedev/mame/tree/master/src/mame/tektronix lists tek405x, tek410x, tek43xx, tek440x, tekigw, tekxp33x (GitHub API listing). No 4010/4014 driver found there. Not a 4010 byte decoder. Not checked further.

### 1f. simh
- https://github.com/simh/simh top level has no Tek folder (GitHub API listing). Tek support inside the display library: not checked.

### 1g. Kermit
- MS-DOS Kermit has a Tek 4010/4014 emulator (stated in tek2plot.c line 40 as the source of colour extensions). Its source and licence: not checked. C-Kermit: not checked.

### 1h. Others found by GitHub search (none read)
- kevinelong/tek-tube (Rust): "terminal and a plot-file player". Licence, completeness, headless: not checked. Worth a look: a plot-file player may run without a window.
- Isysxp/Tek40xx (C) "Tektronix 4010 emulator": not checked.
- tommie-jp/tek4010-demos, dim13/tek4014, dim13/tekpot, rhew/svgtotek, ZhUyU1997/tektronix-4010-4014-vector2tek: byte generators; not checked.
- Python/Go decoders: none found in the two searches (q=tek4014, q=tektronix 4010).

## 2. Byte files

- tek4010/pltfiles/ (16 files 01_barchart.plt .. 16_gplanet.plt, plus More_pltfiles/ with 42 entries, ICEMD_pltfiles/, PointPlot/, gsxbasic/), tek4010/test.plt, tek4010/animation.plt, tek4010/ardsfiles/. Licence: "Use them for your personal use only. This directory is not part of the GNU public license" (tek4010/pltfiles/00README.txt lines 1-4). Some copied from 1970s cassette tapes and contain transmission errors (same file, lines 15-18) - useful for robustness tests, not as a strict reference. Can be used locally in tests, NOT committed to a public repo.
- tek4010/tektests/: circles.c, dodecagon.c, gintest.c, incremental.c, greyscaletest.plt (GPL-3). incremental.c exercises RS mode; gintest.c exercises GIN. Contents not read.
- plotutils-2.6/tek2plot/teksamples/: aitest.tek dmerc.tek fotest.tek imtesth.tek karney.tek ocpred.tek scale.tek skymap.tek skymap2.tek usmap.tek, "some of unknown provenance" (tek2plot/README). Distributed in a GPL-3 tarball; licence of each file unknown.
- Generated: gnuplot tek40xx output (10-bit), libplot `-T tek` output (12-bit capable, line styles). Both make clean input of known content.
- vttest Tek parts: not checked.

## 3. Manuals

- Tektronix 4010 and 4014 manuals: https://bitsavers.org/pdf/tektronix/401x/ (source named in tek4010/manuals/references.txt line 1; the directory listing itself could not be fetched from here). Copies already in tek4010/manuals/: 4010_User_Manual.pdf, 4010_Maintenance_Manual.pdf, 4014_User_Manual.pdf, 4015_User_Manual.pdf. The tek4010 code cites "4014 user manual, table page G-1" for escape codes (src/tek4010.c line 196).
- tek2plot cites the 4014 Service Manual, Tektronix part 070-1648-00 (8/74), and User Manual 070-1647-00 (tek2plot.c lines 30-33).
- PLOT 10 manuals: not checked.
- GIN and ENQ byte formats: the two implementations read disagree on the status byte (xterm 0x34 [+2]; tek4010 0x20 [+2 margin][+4 alpha]) and on the trailer (xterm configurable CR / CR EOT / none; tek4010 CR only). The 4014 user manual must settle this; that page has not been read yet.

## Ranked: 3 best oracles for automatic validation

1. GNU plotutils tek2plot - the only one read that runs headless and outputs vectors (GNU metafile/SVG) from a byte file; covers 4014 12-bit, all modes, line styles, margins. Gaps: no GIN, ENQ, write-through, defocus.
2. xterm Tekproc.c - the reference parser most host software was tested against; full 12-bit, RS/FS/special point, ENQ and GIN reply code. Needs X; use as written spec, or run under Xvfb with screenshots (not tried).
3. rricharz/Tek4010 - the only one with special point plot intensity and (partial) write-through, plus GIN/ENQ code and a large real-world corpus. Needs GTK; use as spec and its files as input.
Byte generators to pair with them: gnuplot tek40xx and libplot -T tek.
