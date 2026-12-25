# Contributing to ndtermx

Thanks for looking. This file says how to get a build running, how the code is laid out and written,
and what a change needs before it is sent.

## Getting a build

What must be installed is in the [README](README.md#prerequisites). Then:

```bash
git clone --recursive https://github.com/RetroCoreLabs/ndtermx.git
cd ndtermx
make c-test        # the C library, ndterm and ndtermx (debug), and all C tests

npm ci             # the web library
npm run typecheck
npm test
npm run build
```

`make help` lists the rest: the release build, the sanitizer build, the RP2350pc firmware.

## Project structure

```
c/              the C side: the library, the connections, the programs, the board, the tests
  include/      public headers of the terminal library
  src/          the terminal library
  net/          rtnet: telnet, SSH and serial lines
  apps/         ndterm and ndtermx, and what they share (common/)
  ports/        ndtermx for the Olimex RP2350pc
  tests/        tests, run by ctest
src/            the web library in TypeScript
  buffer/       terminal buffer and cell data structures
  parser/       escape sequence state machine parser
  emulators/    VT100 and TDV terminal emulators
  keyboard/     keyboard mapping and virtual keyboard
  renderer/     Canvas2D rendering (system and bitmap fonts)
  fonts/        bitmap font glyph data (VT100, TDV2200, TDV2215)
  features/     selection, clipboard, search, bell
  terminal/     main Terminal class and public API
test/           tests of the web library (vitest)
demo/           test web page
spec/tdv2200/   the measured terminal the tests check against; generated, never edited
```

## Code style

C:

- C11, ASCII only, formatted with `clang-format` (the settings are in `c/.clang-format`)
- No warnings: the warning set is in `c/CMakeLists.txt`
- A comment names the source of a fact: the manual and its section, the ROM address, or the measurement

TypeScript:

- Strict mode
- Explicit `for` loops in hot paths
- Pre-allocated TypedArrays for buffer data
- A JSDoc comment on everything public; the reference pages of the documentation site are made from it

The C library and the web library are to behave the same. A change of behaviour in one is made in both.

## Testing

- Write tests for all new functionality, and one that fails without the fix for every bug
- `make c-test` for a change in `c/`; `npm run typecheck` and `npm test` for a change in `src/`
- `spec/tdv2200/` is what a real terminal does. Where the library differs on purpose, the case and the
  reason are in [c/docs/tdv-spec-bugs.md](c/docs/tdv-spec-bugs.md)

## Documentation changes

```bash
python3 tools/check-docs.py
```

It must end with "no problems". It fails on a relative link that leads nowhere, on a path that is right
on one machine only (a drive letter, a home folder), and on a README that lost one of its sections.

The pictures in `docs/images/readme/` and `docs/images/guides/` are taken from the programs themselves, playing recordings
of real hosts on a hidden display. After a change to how a screen looks, make them again:

```bash
make programs && python3 c/tools/make-pictures.py       # demo.gif, charts.gif, ndtermx.png, ndterm.png (Linux)
python3 c/tools/make-pictures.py guides                  # the menu pages in docs/images/guides/
make build && python3 c/tools/make-pictures.py web       # web.png, needs Node.js too
```

## The documentation site

https://retrocorelabs.github.io/ndtermx/ is built from this repository on every push to `main`
(`.github/workflows/docs.yml`). To see a change first, from the repository root:

```bash
npm ci                                            # typedoc reads the TypeScript
python3 -m venv build/venv              # once
build/venv/bin/pip install -r docs-site/requirements.txt

python3 docs-site/gen_docs.py                     # writes build/docs-site/
build/venv/bin/mkdocs serve -f build/docs-site/mkdocs.yml
```

- A page is a Markdown file of the repository. A new one in `docs/`, `c/docs/`, `c/docs/rp2350pc/`
  or `spec/tdv2200/` is on the site by itself; the lists of what is on and off are at the top of
  `docs-site/gen_docs.py`. `git add` a new file first: only files git tracks are used.
- The reference pages are written from the comments in the C headers and in the TypeScript
  source. To change a text there, change the comment.
- Before a push, build as the workflow does: a broken link fails it.
  `build/venv/bin/mkdocs build --strict -f build/docs-site/mkdocs.yml -d ../site`

## Pull requests

1. Fork the repository and make a branch from `main`
2. Make the change with its tests; one matter per commit, and a message that says what changed and why
3. Run the tests above
4. Open the pull request and say what you checked and how

## Reporting issues

Please include:

- Which program: ndterm, ndtermx, the RP2350pc box or the web library, and what `--version` shows
- Terminal type (VT100, TDV2215, TDV2200)
- The operating system, or the browser and its version
- Steps to reproduce
- Expected and actual behaviour

A security problem does not go in an issue: see [SECURITY.md](SECURITY.md).

## Licence

By contributing you agree your work is licensed under the MIT licence in [LICENSE](LICENSE).
