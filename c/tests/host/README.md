# Host recordings

Bytes that real host programs sent to a terminal, kept unchanged so that tests can feed exactly
what the host sends.

| File | What | How it was recorded |
|---|---|---|
| `s3-config-type93.bin` | SINTRAN III K, `S3-CONFIG`, its first screen. The chosen menu item is `ESC [ 2 ; 7 m BACKGROUND ESC [ 0 m` (dim and reverse); the boxes are drawn with `ESC N` and a character. | D100 (RetroCore, SINTRAN III VSX/500 K) by telnet, 22 December 2026: user SYSTEM, `SET-TERMINAL-TYPE` 93, then `S3-CONFIG`. Only the program's output is kept, from its first byte (`ESC Q`). |

Used by `c/tests/test_render.c` (`s3_config_recording`).
