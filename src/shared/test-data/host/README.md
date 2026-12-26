# Host recordings

Bytes that real host programs sent to a terminal, kept unchanged so that tests can feed exactly
what the host sends.

| File | What | How it was recorded |
|---|---|---|
| `s3-config-type93.bin` | SINTRAN III K, `S3-CONFIG`, its first screen. The chosen menu item is `ESC [ 2 ; 7 m BACKGROUND ESC [ 0 m` (dim and reverse); the boxes are drawn with `ESC N` and a character. | D100 (RetroCore, SINTRAN III VSX/500 K) by telnet, 22 December 2026: user SYSTEM, `SET-TERMINAL-TYPE` 93, then `S3-CONFIG`. Only the program's output is kept, from its first byte (`ESC Q`). |
| `s3-config-screens-type93.bin` | The same program, its menu and the pages BACKGROUND, IO-COMM, LAMU and SCSI. For each page the operator pressed Enter, then HOME twice (the first goes into the page's field, the second back to the menu) and arrow right to the next word. Nothing was changed in the configuration. | D100 by telnet, 25 December 2026, in the same way; from `ESC Q` to the end of the SCSI page. |

`s3-config-type93.bin` is used by `src/c/tests/test_render.c` (`s3_config_recording`), and both by
`src/c/tools/make-pictures.py`, which stops the film at places given in bytes from the start of the
second file.
