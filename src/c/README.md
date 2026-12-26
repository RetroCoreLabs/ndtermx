# C terminal library

TDV 2200 and VT100 terminals and their keyboards, in C11, without an operating system. The
interfaces are in `shared/terminal/include/retroterm/`: `rt_render.h` draws a screen and `rt_vk_render.h` the
keyboard into pixels that the caller gives; `docs/c/rendering.md` says by which rules.

    cmake -S . -B <build> -DCMAKE_BUILD_TYPE=Debug
    cmake --build <build>
    cd <build> && ctest </dev/null

`-DRT_SANITIZE=ON` builds with the address and undefined behaviour sanitizers. `-DRT_MAX_COLS=80`
gives a terminal without the 132 columns of the VT100, in 123928 bytes instead of 203024 (gcc, x86-64).

## Compared with TypeScript and with C#

`ctest` runs the 472 byte streams of `tests/cases.txt` twice. `parity` compares the screen, the cursor
and the answers with what the TypeScript emulators did (`tools/gen-cases.mjs` writes the file);
`tests/known-differences.txt` names the cases that differ, each with the manual that decides it.
`parity_csharp` compares with what the C# emulators of the RetroTerm repository did
(`tests/cases-csharp.txt`); `tests/known-differences-csharp.txt` names the cases that differ, each
with the manual section that decides it and what the C# emulator does.

`tests/cases-csharp.txt` is written in the RetroTerm repository, with `RETROTERMWEB` set to the folder
of this repository:

    dotnet run --project src/tools/CParityCases -- $RETROTERMWEB/src/c/tests/cases.txt $RETROTERMWEB/src/c/tests/cases-csharp.txt
    dotnet run --project src/tools/CParityCases -- --keys $RETROTERMWEB/src/c/tests/keys-csharp.txt

The second line writes what the C# keyboard tables answer (the TDV 2200 keys, their codes in all
16 combinations, names, ALT keys, labels in 12 languages, and the VT100 keys).
`tests/test_keys_csharp.c` asks the C library the same and compares;
`tests/known-differences-keys-csharp.txt` names the lines that differ, none today.

There a cell holds the Unicode character (the code for sets 2 to 4) and a national letter is in set 0,
because the C# emulator keeps a cell that way; `test_parity` writes its own cells the same way for that file.

## Connections: rtnet

`shared/net/` is a second library, `rtnet`, for the connections of a terminal program: telnet and serial
ports through one interface, `shared/net/include/rtnet/rt_conn.h`. It uses the operating system; the
terminal library does not, and neither needs the other. The telnet protocol alone is
`shared/net/include/rtnet/rt_telnet.h`, without a socket, so that it is tested byte by byte
(`tests/net/test_telnet.c`); `tests/net/test_conn.c` opens a real TCP connection to itself and a
serial port that is one end of a pseudo terminal pair.

An address is written as the telnet and ssh commands take it: `ndterm nd100 2323`,
`ndterm --ssh user@host`, `ndterm --ssh user@host -p 2222`, or `ndterm --serial /dev/ttyUSB0 19200`. Only the POSIX lines (Linux, macOS) exist so far; on another
system `rtnet` is left out of the build.

Seen on WSL 2 (Linux 6.18.58, 4 December 2026): `/dev/ttyS0` to `/dev/ttyS7` exist, belong to
root with mode 600, and `/sys/class/tty/ttyS0/type` is 0, which `linux/serial.h` names
`PORT_UNKNOWN`. Whether those ports reach the serial ports of Windows was not tried. A USB serial
adapter can be handed to WSL 2 with `usbipd` (installed here as `/usr/bin/usbipd`) and is then
`/dev/ttyUSB0` or `/dev/ttyACM0`; that was not tried either.

## Pictures and windows

`rt_dump MODEL INPUT SCREEN.ppm [KEYBOARD.ppm]` (`-DRT_DUMP=OFF` leaves it out) writes the picture of a
terminal that was fed a file. `tools/check-picture.mjs` compares it with the TypeScript renderer; its
file comment says what is not compared, and why. `examples/` has a window with a shell for SDL 2 and for
SDL 3, built where `find_package` finds them (`-DSDL3_DIR=...` says where); nothing is downloaded.

With `-DRT_SANITIZE=ON` the two tests of the SDL 2 example fail: 2693 bytes in 34 allocations are not freed.
A program of `SDL_Init(SDL_INIT_VIDEO)` and `SDL_Quit` alone gives the same 2693 bytes (SDL 2.28.5, dummy
driver), so they are lost in SDL or a library it loads. They are not hidden.

## Fonts

ROM glyphs, as in `src/web/shared/fonts` of this repository: `tools/gen-fonts.mjs` writes `shared/terminal/font_tdv2200.c` and
`shared/terminal/font_vt100.c` from `FontTDV2200.ts` and `FontVT100.ts`. A TDV cell is 8 x 14 (the ROM holds 16 rows,
the last two are empty), as the C# emulator draws it (`Width` 8, `HeightToUse` 14 of `FontTDV2200.cs`). The
glyphs are those of the C# font, but for 512 and 513, which no set reaches. A VT100 cell is 8 x 10; the C#
emulator draws a VT100 with a TrueType font and has no size to compare.

## Sets 2 and 3 as text

`rt_cell_unicode` gives the Unicode character of a cell of set 2 (Greek, mathematics, line drawing) and
set 3 (accented letters), by the tables of the C# emulator (`ToUnicode` of `TdvCharacterGenerator.cs`),
held once in `shared/terminal/tdv_sets.c` for the text and for the glyphs. It gives 0, and `rt_screen_text` U+FFFD,
where that table has no character: set 2 codes 38 and 45 to 4C (a low dot, rising bars, stacked lines),
set 3 codes 2B, 2C, 3C to 3F and 7C, all of set 4 and the NDSS sets.

## Insert and delete line

IL and DL put the cursor in column 1, also outside the margins (`FinishLineEdit` of the C# emulator).
ECMA-48 says the same; the 2215 manual (8.7) and the ND-1200 manual (5.31) say
nothing about the cursor.

## Characters typed on the keyboard

`rt_keys_char` gives the 7-bit code of the national set, or, where the set has none, the character
itself in the encoding of the line: one byte of ISO 8859-1 on a TDV (`?` above FF), UTF-8 on a VT100
(`EncodeForTransport` of the C# emulator). The host supplies the character with SHIFT, CAPS and dead
keys already applied, the keyboard layout (`RtLanguage`; `RT_LANG_USASCII` for a VT100) and the
encoding (`rt_keys_encoding` of the model, or the one its line really uses).

## Lamps of the TDV 2200

As the firmware of the TDV 2200/9 S: `CSI n S` on, `CSI n T` blinking, `CSI n R` off (`CSI R` all
off), several numbers allowed, and `DCS L n s ST` with n 1 to 4 and s 0 off, 1 on, 2 blinking. None
of them scrolls. `CSI` takes 1 to 8; the keyboard has four lamps, so 5 to 8 change nothing a host
sees. A number of 9 or more ends the sequence; the numbers are taken last to first. `CSI ? n A`, `B`
and `C` are off, on and blinking as in the C# emulator; the firmware ignores them.

## clang 14 and the address sanitizer on new kernels

With clang 14 (Ubuntu 22.04) about a quarter of the runs of any sanitized program end in a
segmentation fault before `main`. The cause is in clang 14's sanitizer, not in this library.

- The sanitizer puts its heap at the fixed addresses 600000000000 to 640000002000 (hexadecimal) and
  maps it over what is there.
- The kernel chooses the address of a position independent program at random. Built with
  `CONFIG_ARCH_MMAP_RND_BITS=32` it chooses from 16 TB starting at about 555555554000, so the program
  can be inside those 4 TB, one run in four. With 28 bits it chooses from 1 TB and never is.
- Then the sanitizer maps its heap over the program's own code and the next instruction, in
  `__sanitizer::internal_mmap`, is gone.

Measured on Linux 6.18.58 (WSL 2, `CONFIG_ARCH_MMAP_RND_BITS=32`), clang 14.0.0:

| Program | Runs | Crashed |
| --- | --- | --- |
| `int main(void){return 0;}`, clang, sanitized | 100 | 29 |
| the same with `setarch -R` (no random addresses) | 100 | 0 |
| the same linked with `-no-pie` | 100 | 0 |
| the same with gcc 11.4 | 100 | 0 |
| `test_vt100`, clang, sanitized, `setarch -R` | 20 | 0 |
| `test_vt100`, clang, sanitized, `-no-pie` | 100 | 0 |
| address of `main` of a program without sanitizer | 1000 | 246 in 600000000000 to 63ffffffffff |

Three crashes of `test_vt100` under gdb had the program at 618c8eba06ca, 6305a79ab6ca and
61fda87ae6ca, in this stack, with the mapping 600000000000 to 640000002000 over it:

    __sanitizer::internal_mmap
    __sanitizer::MmapNamed
    __sanitizer::ReservedAddressRange::Init
    __sanitizer::SizeClassAllocator64<...>::Init
    __asan::Allocator::InitLinkerInitialized
    __asan::AsanInitInternal

`setarch -R ctest` runs the tests without the fault.
