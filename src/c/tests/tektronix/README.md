# Tektronix test streams

Real Tektronix output from gnuplot's `tek40xx` driver, copied unchanged from the C# RetroTerm
(`src/tests/RetroTerm.Tests/Conformance/tektronix/`, the same MD5 on 10 December 2026), which
made them in WSL with gnuplot-nox:

    gnuplot -e "set terminal tek40xx; set output 'sin.tek40xx'; plot [-6:6] sin(x)"

| File | What |
|---|---|
| `sin.tek40xx` | a sine curve with axes, ticks and labels |
| `box.tek40xx` | a box plot |
| `points.tek40xx` | a point plot |

They are a Tektronix 4010 stream (10-bit addresses, no 4014 Extra byte). gnuplot's `xterm`
driver is the 4014 one; it switches xterm with `CSI ? 38 h` and back with `ESC ETX`.
`src/c/tests/test_tek.c` feeds them through the decoder into the TD720 board picture.
