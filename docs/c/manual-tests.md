# Tests by hand: ndterm and ndtermx

Ronny does these tests by hand. The automatic tests (`make c-test`) cannot do them, because they
need a real server, a real keyboard or a person who looks at the screen. Tick each box and write
down anything that differs from "Expected" under "Notes" at the end, with the step number.

All paths are relative to the repository root. Commands are run from the repository root.

## 0. Build

1. `make c-release`
2. Expected: the build ends with no error, and two programs exist:
   - `src/c/build-release/apps/ndterm/ndterm`, the program for a shell window
   - `src/c/build-release/apps/ndtermx/ndtermx`, the window program
3. `src/c/build-release/apps/ndterm/ndterm --version` and the same for ndtermx.
   Expected: the program name, the version, a commit hash and a build date.
   - [ ] done

## 1. RetroTerm TestServer (telnet)

Start the server on Windows, in the C# RetroTerm folder:

```
dotnet run --project src\tests\RetroTerm.TestServer\RetroTerm.TestServer.csproj -- 2323
```

### 1a. ndterm

1. `src/c/build-release/apps/ndterm/ndterm -m tdv2200 localhost 2323`
   (from WSL, if `localhost` does not reach Windows: use the Windows address from
   `ip route | grep default`)
2. Expected: the server's menu shows. Row 26 is the status line: the program, the address,
   bytes sent and received, the lamps, the key hint.
   - [ ] connected, menu shown
3. Pick the TDV 2200 test menu and run each test in it.
   Expected: each screen looks as the test says (the server explains each test on screen).
   - [ ] all TDV 2200 tests look right (write the failing ones under Notes)
4. Pick the key detection menu. Press these keys, one at a time:
   Alt+H, Alt+X, Alt+U, Alt+P, Alt+1, Alt+8, the arrow keys, Home, Backspace, Alt+A.
   Expected: the server names each key: HJELP, SLUTT, FUNK, SKRIV, PUSH 1, PUSH 8, the arrows,
   HOME, DEL (Backspace is E14, src/shared/spec/tdv2200/pc-keymap.json), ANGRE.
   - [ ] every key named right
5. Press F12. Expected: the menu box opens. Use "send a TDV key" to send SLUTT.
   Expected: the server names SLUTT.
   - [ ] menu key sent
6. F12, change to VT100, then back to TDV 2200. Expected: the screen redraws; nothing breaks.
   - [ ] model switch
7. F12, Disconnect, then Connect to `localhost` port 2323 again. Expected: connected again.
   - [ ] disconnect and connect
8. F12, Quit. Expected: the shell window is exactly as before (cursor, colours, the old text).
   - [ ] shell restored

### 1b. ndtermx

1. `src/c/build-release/apps/ndtermx/ndtermx -m tdv2200 localhost 2323`
2. Expected: a window with an 80 x 25 screen in the TDV font and a status bar with the buttons
   `[ Menu F12 ]  [ Keyboard F11 ]  [ Disconnect ]  [ Quit Ctrl+F12 ]`.
   - [ ] window and server menu
3. Repeat steps 3 to 7 of 1a in this window.
   - [ ] TDV 2200 tests
   - [ ] key detection (same list of keys)
   - [ ] menu key, model switch, disconnect and connect
4. F11. Expected: the drawn TDV keyboard shows under the screen and the window grows. Click
   HJELP on it with the mouse while the key detection menu is open: the server names HJELP.
   F11 again hides it.
   - [ ] drawn keyboard
5. Make the window larger and smaller with the mouse. Expected: the picture follows the window
   and the ROM font stays sharp at 2x and 3x.
   - [ ] resizing
6. Quit and start again with `--font truetype`. Expected: the text is drawn with the built-in
   TrueType font, smooth at sizes between 2x and 3x; TDV pictures without a Unicode character
   still come from the ROM font.
   - [ ] TrueType font
7. Ctrl+F12. Expected: the program ends.
   - [ ] quit

## 2. SINTRAN on nd100x (telnet)

Start nd100x with SINTRAN and its telnet terminal port as usual. `PORT` below is that port.

1. `src/c/build-release/apps/ndterm/ndterm -m tdv2200 localhost PORT`, press ESC, log in.
   - [ ] logged in
2. Start a program that uses the TDV keys (for example the editor PED or LED). Press Alt+H
   (HJELP), Alt+X (SLUTT) and two PUSH keys (Alt+1, Alt+2).
   Expected: the program reacts as it does on a real TDV 2200 (help text, leaves, the PUSH
   function).
   - [ ] HJELP
   - [ ] SLUTT
   - [ ] PUSH keys
3. Check Norwegian letters: with `-l no`, type the keys for AE, OE, AA in the editor.
   Expected: the right letters on screen and in the saved file.
   - [ ] Norwegian letters
4. The same steps 1 to 3 with `src/c/build-release/apps/ndtermx/ndtermx`.
   - [ ] ndtermx on SINTRAN

## 3. SSH

There is no SSH server on Ronny's WSL machine; use any machine that runs one. `user@host` below
is the account.

1. `src/c/build-release/apps/ndterm/ndterm -m vt100 --ssh user@host`
2. Expected on the first contact: a question shows the host key fingerprint. Compare it with
   `ssh-keyscan host | ssh-keygen -lf -` run on another shell. Answer yes.
   - [ ] fingerprint asked, and the same as ssh-keygen shows
3. Expected: a password question (or a login with the key in `~/.ssh`, if one is there).
   With a password: stars are shown while typing.
   - [ ] logged in
4. Run `ls`, `top` (quit with q). Expected: text and the full-screen program look right.
   - [ ] programs work
5. Quit, connect again. Expected: no fingerprint question the second time.
   - [ ] host key kept
6. With a port: `ndterm --ssh user@host -p 2222` if a server listens there.
   - [ ] other port (skip if no such server)
7. Steps 1 to 5 with ndtermx. Expected: the questions show in a box over the screen.
   - [ ] ndtermx over SSH

## 4. Serial (only if a serial cable or a TTL-to-USB cable is at hand)

1. `src/c/build-release/apps/ndterm/ndterm --serial /dev/ttyUSB0 9600` (the device and speed of
   the cable; in WSL 2 the USB device must first be passed in with usbipd on Windows).
2. Expected: what the other end sends shows on screen; typed keys reach the other end.
   - [ ] serial in and out
3. F12, send break. Expected: the other end sees a break (for SINTRAN on a real machine:
   the break reaction of the terminal port).
   - [ ] break

## Notes

Write here: step number, what was seen, what was expected.
