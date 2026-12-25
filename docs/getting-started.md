# Get started

From download to a logged-in terminal. Nothing is compiled here; for that see
[Building from source](../README.md#building-from-source).

## 1. Choose your version

| Choose | When | You need |
|---|---|---|
| [ndterm](ndterm.md) | You live in a shell window, or work on another machine through SSH | Windows, Linux, macOS or a BSD |
| [ndtermx](ndtermx.md) | You want the look of the real screen, graphics, and the Tandberg keyboard to click on | Windows, Linux, macOS or a BSD with a desktop |
| [ndtermx RP2350pc](ndtermx-rp2350pc.md) | You want a real terminal on the desk with no PC | The Olimex RP2350pc board, a monitor and a USB keyboard |
| [The web library](web-library.md) | You are a programmer and want the terminal in your own web page | Node.js |

Not sure? Take **ndtermx**. It is in the same download as ndterm, so you can try both.

## 2. Download

Everything is on the [release page](https://github.com/RetroCoreLabs/ndtermx/releases/latest):

| Your machine | File |
|---|---|
| Windows 10 or later, 64-bit | `ndterm-windows-x64.zip` |
| Linux on an ordinary PC | `ndterm-linux-x64.tar.gz` |
| Linux on 64-bit Arm | `ndterm-linux-arm64.tar.gz` |
| The Olimex RP2350pc board | `ndtermx-rp2350pc.zip` |

There is no file for macOS or the BSDs. The programs run there, but must be
[built from source](../README.md#building-from-source).

## 3. Start it

### Windows

1. Right-click the zip file and choose Extract All.
2. Open the folder `ndterm-windows-x64`.
3. Double-click `ndtermx.exe`. For ndterm, open Windows Terminal or PowerShell in that folder and
   type `.\ndterm.exe`.

There is no installer. To remove the programs, delete the folder.

### Linux

```bash
tar xzf ndterm-linux-x64.tar.gz
cd ndterm-linux-x64
./ndtermx        # the window program
./ndterm         # in this shell window
```

The programs need glibc 2.34 or newer and OpenSSL 3 (`libcrypto.so.3`); they are built on Ubuntu 22.04.
ndtermx also uses the sound and window libraries of the desktop. If one is missing, the program names
it when it starts, and `ldd ./ndtermx | grep "not found"` lists them all.

### The RP2350pc board

1. Unpack `ndtermx-rp2350pc.zip`. The file to load is `ndtermx_rp2350pc.uf2`.
2. Connect a cable from the PC to the socket **USB-PGM1** and switch the board on.
3. Hold **BOOT1**, press and let go of **RST1**, let go of **BOOT1**. A drive named `RP2350` appears.
4. Copy the `.uf2` file onto that drive. The board starts by itself.
5. Take the cable out of USB-PGM1 and give the board power through **USB-PWR1**. The keyboard works only
   when USB-PGM1 is empty.

Then go on with [First start of the board](ndtermx-rp2350pc.md#first-start).

## 4. Connect to a machine

Started with no address, ndterm and ndtermx open the **Hosts** page by themselves. Choose
**Add a host** and fill in the rows: type, then Return, and Down for the next one. Then go up to **Connect** and
press Return. The host stays in the list for next time.

**ndterm with the form for a new host.** ndtermx has the same form.

![ndterm in a shell window with the Add a host form open: rows for the name, the kind of connection, the host, the port, the terminal type and the keyboard language.](images/guides/ndterm-add-host.png)

| Row | What to put there |
|---|---|
| Name | Any name you like |
| Connection | Telnet, SSH or serial; Left and Right change it |
| Host, Port | The address of the machine. The normal port is 23 for telnet and 22 for SSH |
| Device, Speed, Frame | For a serial line, for example `COM3` or `/dev/ttyUSB0`, 9600, 7E1 |
| Emulation | TDV 2200 for Norsk Data programs, VT100 for the rest |
| Keyboard language | The language the host expects, for example Norwegian |

Or give the address when you start the program:

```bash
ndtermx nd100 23                      # telnet
ndtermx --ssh user@host               # SSH
ndtermx --serial /dev/ttyUSB0 9600    # a serial line
ndtermx --serial COM3 9600            # a serial line on Windows
```

No machine to connect to? On Linux, macOS and the BSDs `ndtermx -m vt100 --exec` runs your own shell in it.

## 5. Your first five minutes

1. **Wake the host.** For SINTRAN III press **Esc**. It may show nothing before that. Then log in.
2. **Open the menu** with **F12**. Up, Down and Return choose, Esc goes back, F12 closes.
3. **Find the Tandberg keys.** They are on Alt:

    | Press | To get |
    |---|---|
    | Alt+H, or F9 | HJELP (help) |
    | Alt+X, or End | SLUTT (exit) |
    | Alt+A | ANGRE (undo) |
    | Alt+S | STRYK (delete) |
    | Alt+K, Alt+Y | KOPI (copy), FLYTT (move) |
    | Alt+U, or F10 | FUNK (function) |
    | F1 to F8 | the PUSH keys P1 to P8 |

    All of them are in [the PC keyboard map](../c/docs/pc-keymap.md). In ndtermx, press **Shift+F11**
    to see the whole keyboard and click on it.
4. **Set the language.** If Æ, Ø and Å come out as `[`, `\` and `]`, choose Norwegian under
   F12, Config, Keyboard language.
5. **Leave.** Log out from the host first. Then press **Ctrl+F12** to quit.

## If something is wrong

| What you see | Try this |
|---|---|
| Nothing at all after connecting | Press Esc. SINTRAN waits for it |
| Wrong letters or garbage on a serial line | The speed or the frame is wrong. Norsk Data's normal frame is 7E1 |
| Every letter comes twice | Turn off Local echo under F12, Config |
| You see nothing of what you type, but the host answers | Turn on Local echo |
| The Alt keys do something else | The shell window keeps them. Use F12, Send, Send a TDV key, or use ndtermx |
| The screen of a program looks torn | The host thinks the terminal is another type. Choose TDV 2200 or VT100 under Config |
| Nothing works on a serial line to an ND-100 | [A serial line to an ND-100](nd100-serial-line.md) goes through it step by step |

## Next

- [ndterm](ndterm.md), [ndtermx](ndtermx.md) and [ndtermx RP2350pc](ndtermx-rp2350pc.md): every function
- [The OPCOM tool](../c/docs/opcom-tool.md): work on the console of an ND-100
- [A serial line to an ND-100](nd100-serial-line.md): cables, pins and settings
