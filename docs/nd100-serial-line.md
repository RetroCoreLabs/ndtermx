# A serial line to an ND-100: wiring and fault finding

How to connect a terminal to a terminal port of a Norsk Data ND-100 running SINTRAN III, and what
to check when the line is dead. It is written first for [ndtermx RP2350pc](ndtermx-rp2350pc.md),
the stand-alone box, but the ND-100 side is the same for a PC and for a real Tandberg terminal.

> **3.3 V only.** The UEXT pins of the RP2350pc go straight to the chip. RS-232 uses plus and
> minus 5 to 15 V and can destroy the board. Always put an RS-232 converter between them. Never
> connect a UEXT pin to the ND-100's 25-pin socket.

The facts come from Norsk Data's manuals and from this repository's code, listed under
[Sources](#sources). What has not been tried on a real machine is listed under
[Not checked yet](#not-checked-yet).

## Start here

| What you see | Most likely | Go to |
|---|---|---|
| It worked before, and nothing was rewired | The terminal lost its settings, CTRL+S was pressed, or SINTRAN's side is stuck | [It worked yesterday](#it-worked-yesterday) |
| A new cable, nothing at all | TX and RX swapped, a plain 9-to-25-pin converter, 20-8-5 not joined, wrong socket, or the card is set to current loop | [Wiring](#wiring), [The ND-100 card](#the-nd-100-card) |
| Garbage on the screen | Wrong speed, or 8N1 where the host sends 7 bits with parity | [Terminal settings](#terminal-settings) |
| The screen works, keys do nothing | The line from the terminal to the ND-100, or the port has no program behind it | [Find the dead side](#find-the-dead-side) |
| Keys work, the screen stays empty | The line from the ND-100 to the terminal | [Send from SINTRAN](#send-from-sintran) |
| Characters missing or stray in long output | Flow control (XON/XOFF) | [Flow control](#flow-control-xonxoff-and-dflag) |

Press **ESC** to wake a port. SINTRAN may print nothing until then.

## It worked yesterday

If no cable or switch has been touched, the wiring is not the first suspect. Try in this order:

1. Press **CTRL+Q**. SINTRAN's operator handbook names CTRL+S (XOFF), pressed by accident, as one
   of the first things to check. CTRL+Q (XON) starts the output again.
2. Press **ESC**.
3. Check the terminal's line, speed and frame: see [Terminal settings](#terminal-settings). A real
   TDV 1200 can lose its settings, and then goes back to the wrong line by itself.
4. From another terminal, [send a message](#send-from-sintran) to the dead one.
5. Free the port from SINTRAN: see [A stuck port](#a-stuck-port).

## Wiring

### The ND-100 socket

The terminal ports are 25-pin sockets, so the cable needs a 25-pin **male** plug. Each socket has
both RS-232 and current loop on it. Names and directions are seen from the ND-100.

| Pin | RS-232 signal | Direction | | Pin | Current loop signal |
|---|---|---|---|---|---|
| 1 | Chassis | | | 15 | RXD + |
| 2 | TXD | out of the ND-100 | | 16 | RXD - |
| 3 | RXD | into the ND-100 | | 17 | TXD + |
| 4 | RTS | out | | 18 | TXD - |
| 5 | RFS, ready for sending (CTS) | in | | | |
| 6 | DSR | in | | | |
| 7 | Signal ground | | | | |
| 8 | Signal detector (carrier, DCD) | in | | | |
| 20 | DTR | out | | | |

**Join pins 20, 8 and 5 inside the ND-100 plug, and leave pin 6 open.** Norsk Data's own terminal
cable does this. The next section says why three wires are not enough.

### Does SINTRAN need hardware handshake?

**It needs steady signals on pins 5 and 8. It does not need the terminal to switch them on and off
while data flows.** Setting XON/XOFF or not makes no difference to this.

| Pin | What ND's circuit and program do with it | If it is off |
|---|---|---|
| 8, carrier | The card lets received data through only while carrier is on, and reports "carrier missing" to the CPU. SINTRAN's input driver throws the character away when it sees that. | **Keys do nothing** |
| 5, ready for sending | The card holds back "ready for transfer", and SINTRAN's output driver waits for that before it sends. | **Nothing is sent** |
| 6, DSR | Turns on a modem timer. With DSR and carrier on, DTR drops for about 6 seconds unless a character arrives within 20 seconds. | DTR stays on, which is what a terminal needs |

- **Joining 20, 8 and 5 is enough, as long as DTR is on.** DTR from the ND-100 then holds both
  inputs on, and no signal from the terminal, the converter or the RP2350pc is needed. That DTR
  stays on is read from the 3013 drawing and not proven for the 3111, so
  [measure it](#measure-pins-8-and-5).
- **Do not join pin 6 to them.** DTR would then drop when nobody types, and take 8 and 5 with it.
- **Do not count on open pins.** The receiver chip in the drawing, SN75154, reads an open input as
  off when its threshold pins are open, as drawn. If they are tied to the supply it keeps its last
  state instead, and the line could work one day and not the next.
- In the 3013 drawing, the checks of pins 5 and 8 are switched off for a port in **current loop**.

This is read from the circuit drawing of the **3013** 8-terminal card (no. 5A30) and from SINTRAN's
terminal driver, `TIAPD` for input and `DWRITE` for output. The driver's source says it serves
both the old cards and the FIFO cards. No circuit drawing of the **3111** has been found, so for
that card the part about the card itself is not proven. Join the pins there too.

### RP2350pc through an RS-232 converter

Use a converter that runs on 3.3 V (a MAX3232 or similar). A converter for 5 V logic is wrong here.

| UEXT pin | Signal | Converter, 3.3 V side |
|---|---|---|
| 1 | +3.3 V | supply |
| 2 | GND | ground |
| 3 | TX out of the board | logic input (often marked TX or T1IN) |
| 4 | RX into the board | logic output (often marked RX or R1OUT) |

| Converter, RS-232 side | ND-100 plug |
|---|---|
| RS-232 output (T1OUT) | 3 |
| RS-232 input (R1IN) | 2 |
| Ground | 7 |
| | 20-8-5 joined |

The pins are the same on UEXT1 and UEXT2. Use **UEXT2** for the line: UEXT1 also carries the
board's log when it is not the line.

Converter boards do not agree on what "TX" and "RX" mean, nor on the pins of their 9-pin plug.
Find the RS-232 **output** with a multimeter: with the board on and the line quiet it shows a
steady negative voltage to ground. That one goes to ND-100 pin 3.

### USB serial adapter, on the RP2350pc or a PC

A USB adapter with a normal 9-pin **male** RS-232 plug is the simplest way. No level converter is
needed. The firmware is built with support for FTDI, CP210x, CH34x and PL2303 adapters, and for
standard USB serial (CDC). On the board, plug it into a USB-A socket and leave USB-PGM1 empty.

| 9-pin plug | ND-100 plug |
|---|---|
| 2 (RX) | 2 |
| 3 (TX) | 3 |
| 5 (ground) | 7 |
| | 20-8-5 joined |

An adapter marked **TTL** has no RS-232 voltages and must not be connected to the ND-100.

### Converters from 9 to 25 pins, and null modems

**A plain 9-to-25-pin converter does not work on its own.** The ND-100 socket and the USB adapter
are both wired as a terminal, so it joins output to output:

| USB adapter, 9-pin | A plain converter takes it to | On the ND-100 that is |
|---|---|---|
| 3 (TX) | 2 | an output too |
| 2 (RX) | 3 | an input too: nothing is sent |
| 4 (DTR) | 20 | an output too |
| 7 (RTS) | 4 | an output too |

There are two ways to do it right. **Do not mix them:** DTR and RTS from the adapter would then
work against pin 20 of the ND-100.

| | Wiring | What holds pins 8 and 5 on |
|---|---|---|
| **Own cable (best)** | The three wires of the table above, and 20-8-5 joined in the ND-100 plug. DTR and RTS of the adapter are not connected. | The ND-100's own DTR |
| **Plain converter and a full null modem** | The null modem takes the adapter's DTR to pins 8 and 6, and its RTS to pin 5 | The adapter. The RP2350pc switches both on when it opens the line and leaves them on; so do ndterm and ndtermx on Windows. |

The null modem way can fail in three ways:

- Some null modems carry only three wires. Pins 8 and 5 then get nothing.
- Some join 6, 8 and 20 in the plug. Pin 6 must not be joined to them, see above.
- Some adapters have only the data pins connected inside, whatever the program asks for.

### Measure pins 8 and 5

With the cable in and the line open, measure at the ND-100 plug against pin **7**. Pins **8** and
**5** must both show a steady plus voltage, about +5 to +12 V. If 20-8-5 are joined and there is no
plus voltage, the ND-100's DTR (pin 20) is off.

### ND's RS-232 cable for Tandberg terminals, 325303

Both the TDV 2115/2200 and the TDV 1200 use this cable. 25-pin male at the ND-100, 25-pin female
at the terminal.

| Signal | ND-100 pin | Terminal pin |
|---|---|---|
| Screen | shell | 1 |
| TXD, ND-100 to terminal | 2 | 3 |
| RXD, terminal to ND-100 | 3 | 2 |
| Ground | 7 | 7 |
| DTR, ND-100 to terminal | 20 | 8 |

Joined in the ND-100 plug: 20-8-5. Joined in the terminal plug: 20-6, and 4-5. ND lists XON/XOFF
as the only flow control this cable can carry.

This is how the ND Service Handbook prints it. The wiring drawing on sintran.com differs at one
point: there, ND-100 pin 5 has its own wire from terminal pins 20 and 6, and only 8 and 20 are
joined at the ND-100. If a bought or old cable does not match the table, that can be why.

### ND's current loop cable, 325307

For a terminal with a current loop interface. The card must be set to current loop for that port.
**The RP2350pc and USB adapters can not use this line.**

| Signal, seen from the ND-100 | ND-100 pin | Terminal pin |
|---|---|---|
| Screen | shell | 1 |
| RXD - | 16 | 24 |
| RXD + | 15 | 23 |
| TXD - | 18 | 13 |
| TXD + | 17 | 12 |

A TDV 1200 also needs its current loop interface; sintran.com lists a passive adapter for it,
967011 (ND-110140).

## The ND-100 card

This section is for the **3111**, the 8-terminal interface with FIFO. The 3013 and 3107 are similar
but have their switches in other places.

Switch the ND-100 off before pulling the card. Along the edge with the handles, from left to right
with the component side towards you and the handles up:

| Part | What it does | For RS-232 at 9600 |
|---|---|---|
| SW4 | RS-232 or current loop, group B ports 3 and 4 | both ON |
| TH1, TH2 | Terminal numbers of group B | leave alone |
| TH3, TH4 | Terminal numbers of group A | leave alone |
| SW1 | RS-232 or current loop, group B ports 1 and 2 | both ON |
| SW2 | RS-232 or current loop, group A ports 3 and 4 | both ON |
| TH5 | Speed of group B | 7 |
| TH6 | Speed of group A | 7 |
| SW3 | RS-232 or current loop, group A ports 1 and 2 | both ON |

The card has this printed on it: `ON:RS232 OFF:CURR`, `DEV. NUMB.` and `BAUD RATE`. Trust the
print: sintran.com's description of this card gives the thumbwheels another order.

Speed wheel: 2 = 300, 4 = 1200, 8 = 2400, 6 = 4800, **7 = 9600**. 19200 is wheel position 15, only
on the 19200 version of the card and only with RS-232. SINTRAN can change the speed of each port by
software, so the wheel is the starting value, not proof of the speed in use.

Terminal numbers: wheel position 1 is terminals 5 to 8, position 2 is terminals 9 to 12 (with the
wheel beside it at 0). The two groups must not have the same position.

The order of the 25-pin sockets is reversed on some plug panels. If one is dead, try its neighbours.

## Numbers of the same port

Each program names a port in its own way. An interface list shows every terminal twice, at level 12
for input and level 10 for output; that is one port, not two. It shows that the computer's side of
the card answers, and says nothing of the socket, the cable or the RS-232 switch.

| Terminal interface | Ident (octal) | Hardware number (octal) | SINTRAN terminal number (decimal) | The same in octal | Background program |
|---|---|---|---|---|---|
| 5 | 44 | 340 | 36 | 44 | BAK05 |
| 6 | 45 | 350 | 37 | 45 | BAK06 |
| 7 | 46 | 360 | 38 | 46 | BAK07 |
| 8 | 47 | 370 | 39 | 47 | BAK08 |
| 9 | 50 | 1300 | 48 | 60 | BAK09 |
| 10 | 51 | 1310 | 49 | 61 | BAK10 |
| 11 | 52 | 1320 | 50 | 62 | BAK11 |
| 12 | 53 | 1330 | 51 | 63 | BAK12 |

The background program is fixed like this only when SINTRAN's background allocation system (BAS) is
not in use.

## Terminal settings

### ndtermx RP2350pc

1. F12, then Line, and choose `uext2`, `uext1` or the USB adapter.
2. Set **Speed** to the port's speed, normally 9600.
3. Set **Frame**. The board starts with **8N1**. ND's normal setting for a terminal is 7 bits, even
   parity, 1 stop bit, so try **7E1** when text comes out as garbage or some letters are wrong.
4. Choose Connect. The line is remembered for the next start.

The Information group in the menu shows the bytes in and out. **Ctrl+Alt+T** logs every key and
every byte on the line, and turns it off again.

| Bytes out when you press a key | Bytes in | Meaning |
|---|---|---|
| go up | go up | The line works both ways. Look at speed and frame. |
| go up | stand still | The board sends and nothing comes back. Go to [Find the dead side](#find-the-dead-side). |
| stand still | | The line is not open, or the wrong line is chosen. |

### A real TDV 1200

The TDV 1200 keeps its settings in battery-backed memory, and ND's change note 110140-03 says they
"may occasionally be lost". The defaults then put the host on channel B, normally current loop,
while the RS-232 plug marked "V.24 Internal line A" is channel A. The terminal looks dead although
the cable and the ND-100 are fine.

- "CONFIGURATION DATA NOT VALID" at power on: press P2, P1, P1, P2 to store the defaults. Then set
  the values below again.
- CTRL+HELP twice opens the settings. If it does not, press CTRL+P8/WORD.

| Menu | Setting | Value |
|---|---|---|
| System | Communication Channel | Channel A for the RS-232 plug |
| Comm.A | Transmit Speed, Receive Speed | the port's speed, normally 9600 |
| Comm.A | Code Length, Parity, Stop-Bit(s) | normally 7 bits, Even, 1 bit |
| Comm.A | Echo On Transmitted Codes | External |
| Comm.A | Transmit Handshake | None |
| Comm.A | Receive Handshake | XON/XOFF |

P5 stores, P1 leaves the menu. Check that the terminal is online. The ESC/P1 key may not send an
escape; **CTRL+ESC/P1** always does.

## Find the dead side

### 1. Loop the terminal back to itself

This tests the terminal and its cable with no ND-100. Turn **local echo off** first, or every key
shows up anyway.

1. Unplug the cable at the ND-100.
2. Join pins **2 and 3** in the loose 25-pin plug.
3. Type.

Text on the screen: the terminal, the converter and the cable are good, so the fault is at the
ND-100 or in SINTRAN. No text: move the loop closer. On the RP2350pc, disconnect the converter and
join UEXT pins 3 and 4; if that works, the converter or the cable is at fault.

This does not find TX and RX swapped, and does not test the 20-8-5 joins.

### 2. Measure the ND-100 output

With nothing plugged into the socket, measure pin **2** against pin **7**:

| Reading | Meaning |
|---|---|
| Steady, about -5 to -12 V | The RS-232 sender works |
| About 0 V | The port is set to current loop, it is the wrong socket, or the sender is faulty |

### 3. Use a 25-pin RS-232 light tester

Put it at the ND-100 end, between the socket and the cable.

Testers differ. One with only red lights may show one polarity, and a quiet data line is negative,
so **a dark light on pin 2 or 3 does not prove a dead line. Look for flicker.** To learn what red
means, connect the tester to a terminal alone and hold down a key.

Hold a letter key so it repeats. At 300 baud the flicker is much easier to see than at 9600.

| Light 3 (terminal to ND-100) | Light 2 (ND-100 to terminal) | Meaning |
|---|---|---|
| Never flickers | | The terminal's signal does not arrive: terminal settings, converter or cable |
| Flickers | Never flickers | It arrives and nothing answers: speed, frame, the 20-8-5 joins, or SINTRAN |
| Flickers | Flickers | Both ways carry data: speed or frame |

Lights 20, 8 and 5 should look the same when the three pins are joined.

## Send from SINTRAN

### A single message

As user SYSTEM on a working terminal:

```
@MAIL
*SEND-DIRECT-MESSAGE
*EXIT
```

Give the terminal number (36 for terminal interface 5) and the text, and end the text with
**CTRL+L**. The message is shown at once, also when nobody is logged in there. ND's operator
handbook uses this as its test of a terminal that does not answer.

### Non-stop, with ND's test program

The program is called TERMINAL-ASYNC in ND's manual and `TERMINAL-ASY` on the floppies. It is on ND's
test floppy **ND-210523**, together with the test monitor TPE that it runs under. Neither is a part
of SINTRAN. Steady output is best for the light tester:

```
TPE>LOAD TERMINAL-ASY
TPE>FILL-SCREEN
Terminal device number (oct): 340
Character : U
```

| Command | What it does | Under SINTRAN |
|---|---|---|
| `FILL-SCREEN` | Sends one character without stopping | yes |
| `DISPLAY-TEST` | Sends five test pictures | yes |
| `TRANSLATE` | Shows all the numbers of a port, and its thumbwheel setting | not stated |
| `VERIFY-TERMINAL-SPEED` | Press ESC on the terminal a few times; finds its speed and sets the port to it | not stated |
| `LIST-TERMINAL-DEVICES` | Lists the ports; a `-` after the number means probably no terminal connected | not stated |
| `INTERFACE-TEST` | Tests the card; tests the line drivers too when output and input are joined outside | no |
| `FIND-SPEED`, `SET-SPEED` | Reads or sets the speed of the port | no |

The device number depends on how TPE runs. Without SINTRAN it is the hardware number (340). Under
SINTRAN the program finds the logical numbers, so use the octal terminal number (44).

| How to start TPE | What it needs |
|---|---|
| Load it from the ND-210523 floppy with SINTRAN stopped | Nothing installed. All the commands in the table work. |
| `@LOAD-BINARY (210523G:FLOPPY-USER)TPE-MON-100-B` | The floppy in the drive and entered with `@ENTER-DIRECTORY 210523G FLOPPY-DISC-1 0`. Nothing installed. Then `LOAD-PROGRAM (210523G:FLOPPY-USER)TERMINAL-ASY`. Use the name on your own floppy. |
| `@TPE-MON-100` | The monitor installed once from the same floppy with `@DUMP-REENTRANT`; ND's floppy description has the steps |
| `@TPE-RT-MON`, from user RT or SYSTEM | **Use one of the ways above unless your machine already has it.** ND's manual names it, but it is not a SINTRAN command and not on the test floppies. It is a small starter for the real-time program TPEMON, and came on another floppy, ND-211041. No copy of that floppy was found in the [software archive](https://github.com/RetroCoreLabs/norskdata-software-archive). |

If none of these is installed, the MAIL message above is the quickest test.

### What the result means

| Result | Meaning |
|---|---|
| The text shows on the terminal | ND-100 to terminal works. Look at the other direction, or at [A stuck port](#a-stuck-port). |
| Light 2 flickers, no text | Terminal settings, converter or cable |
| Light 2 never flickers | Pin 5 is not fed (20-8-5 not joined), wrong port or socket, the card is set to current loop, or its sender is faulty |

## A stuck port

From a working terminal, as SYSTEM. The order is that of ND's operator handbook. Take one step at a
time and press ESC on the dead terminal after each.

| Step | Command | When |
|---|---|---|
| 1 | `@TERMINAL-STATUS` | See who is logged in, and on which terminal number |
| 2 | `@RESTART-USER 36` | `@WAIT-FOR-OPERATOR` was given by accident |
| 3 | `@ENABLE-ESCAPE-FUNCTION` | ESC may have been turned off for the terminal |
| 4 | `@STOP-TERMINAL 36` | Logs the user out at once. **Work that is not saved is lost.** |

The handbook goes further, by changing SINTRAN's tables for the port, and marks that as advanced.
Read its section 11.6 first.

## SINTRAN's settings for the port

SINTRAN keeps speed, frame and flow control for each port in a table, the port's data field. The
SINTRAN service program shows and changes it.

> Write down the old value before you change it. Answering Y to IMAGE and SAVE-AREA keeps the
> change after a restart.

### Flow control (XON/XOFF) and DFLAG

A slow terminal that is sent too much can drop characters, or show stray letters in NOTIS-WP when
the arrow keys are held. XON/XOFF lets one side ask the other to wait. ND's Display Tech Tip 11
Rev. B (20 January 1986) gives **DFLAG = 101000** (octal) to make SINTRAN send XON/XOFF to the
terminal. As user SYSTEM, find the terminal number with `@WHO`, then:

```
@SINTRAN-SERVICE-PROGRAM

*CHANGE-DATAFIELD
LOG.UNIT NO.: 36D
INPUT OR OUTPUT? I
MEMORY? Y
IMAGE? Y
SAVE-AREA? Y

 MEMORY  IMAGE  SAVE-AREA

DFLAG/   -   101000<CR>
.
*EXIT
@
```

`36D` is terminal 36, decimal. The `.` ends the changes.

The terminal must use XON/XOFF too:

| Terminal | Setting |
|---|---|
| Facit 4400 Twist (ND-103190), the terminal the tip was written for | In SET-UP B: "XON-XOFF FROM HOST" to **Protocol**, not Data, and "PROTOCOL" to **XON-XOFF**, not Ready-Busy. Save with Shift+S. |
| TDV 1200 | Comm.A (or Comm.B): Receive Handshake **XON/XOFF** |
| ndtermx RP2350pc | **No flow control yet.** The firmware sends no XOFF when it falls behind and does not act on one it gets. DFLAG does not help here; lower the speed if characters go missing. |

What the value means, from SINTRAN's driver and its symbol list:

| Octal | Bit | Meaning |
|---|---|---|
| 1000 | 9 | SINTRAN obeys XOFF and XON **from** the terminal. Without it, they are ordinary characters. |
| 100000 | 15 | SINTRAN sends XOFF and XON **to** the terminal when its input buffer fills and empties |
| 1 | 0 | The driver may echo |

101000 is therefore both directions. Values such as 1001, used for printers, are one direction.

### Speed and frame: TSPEED and CNTREG

| Field | Value (octal) | Meaning |
|---|---|---|
| TSPEED | 210 | 9600 baud |
| TSPEED | 0 | 19200 baud, only on the 19200 FIFO card |
| CNTREG | 44005 | 7 bits, even parity, 2 stop bits: set the terminal to 7E1 |
| CNTREG | 5 | 8 bits, no parity, 2 stop bits: set the terminal to 8N1 or 8N2 |

These are the values ND prints for plotters, printers and workstations on the same cards. To see a
port's own values, open its data field as above and look before changing anything. A terminal set to
one stop bit can receive two.

## Not checked yet

- A null modem with a plain converter on a real ND-100. The pins are those of the standard plugs.
- Whether DTR on pin 20 is on all the time on the 3111.
- The whole chain RP2350pc, converter, ND-100 card 3111 and SINTRAN, as wired on this page.
- Whether the 3111 gates data on pins 5 and 8 the way the 3013 does: no circuit drawing was found.
- TERMINAL-ASYNC itself. The load name is the file name on the floppy, and the number form under
  SINTRAN is read from the manual's examples.

## Sources

The scans are on sintran.com. The text versions are in the NDInsight repository and can be searched.

| Subject | Scan or page | Text version |
|---|---|---|
| RS-232 cable 325303 | [Service Handbook 2, page 111](http://sintran.com/library/libsw/ND-NDSH02-03-EN.pdf#page=111), [cable page](http://sintran.com/hardware/hw-cable/nd-325303.html) | |
| Current loop cable 325307 | [Service Handbook 2, page 122](http://sintran.com/library/libsw/ND-NDSH02-03-EN.pdf#page=122), [cable page](http://sintran.com/hardware/hw-cable/nd-325307.html) | |
| 25-pin socket, modem signals, status and control bits | [ND-06.016.01 NORD-100 Input/Output System](http://sintran.com/library/libhw/ND-06016-01-EN.pdf), pages B-8, B-17, E-10 | [text](https://github.com/RetroCoreLabs/NDInsight/blob/main/Reference-Manuals/ND-06.016.01_NORD-100_Input_Output_System.md) |
| Circuit of the 3013 card, RS-232 part | [The same manual, page G-14](http://sintran.com/library/libhw/ND-06016-01-EN.pdf#page=227) | |
| Receiver chip on that card | [SN75154 datasheet](https://www.ti.com/lit/ds/symlink/sn75154.pdf) | |
| SINTRAN's terminal driver | | [source, MP-P2-TERM-DRIV](https://github.com/RetroCoreLabs/NDInsight/blob/main/SINTRAN/NPL-SOURCE/NPL/MP-P2-TERM-DRIV.NPL) |
| Card 3111 | [NDWiki 3111](https://www.ndwiki.org/wiki/3111), [sintran.com 324011](http://sintran.com/hardware/nd-100/nd-324011.html), [ND-06.015.02 ND-100 Functional Description](http://sintran.com/library/libhw/ND-06015-02-EN.pdf), appendix D.34 | [text](https://github.com/RetroCoreLabs/NDInsight/blob/main/Reference-Manuals/ND-06.015.02%20ND-100%20Functional%20Description.md) |
| Terminal numbers, stuck terminals, MAIL | [ND-30.003.7 System Supervisor, English](http://sintran.com/library/libhw/ND-30003-7-EN.pdf), [Norwegian](http://sintran.com/library/libhw/ND-30003-7-NO.pdf) | [text](https://github.com/RetroCoreLabs/NDInsight/blob/main/Operations/SINTRAN/ND-30.003.007%20EN%20SINTRAN%20III%20System%20Supervisor.md) |
| TERMINAL-ASYNC and TPE | [ND-830005.3 Test Program Description](http://sintran.com/library/libhw/ND-830005-3-EN.pdf), chapters 1 and 18 | [text](https://github.com/RetroCoreLabs/NDInsight/blob/main/Reference-Manuals/ND-830005.3%20EN%20Test%20Program%20Description%20for%20ND-100-110.md) |
| Test floppy ND-210523 | | [floppy description](https://github.com/RetroCoreLabs/NDInsight/blob/main/Reference-Manuals/ND-210523G_Test_Programs_for_ND-100_110_120__ND_Software_Library.md) |
| Floppy ND-211041 | | [installation description](https://github.com/RetroCoreLabs/NDInsight/blob/main/Installation/Installation-Description/ND-211041-2-EN.md) |
| TDV 1200 settings | [ND-12045 TDV 1200 manual](http://sintran.com/library/libhw/ND-12045-2-EN.pdf) | |
| TDV 1200 service notes | [Service Handbook 3, pages 91 to 105](http://sintran.com/library/libsw/ND-NDSH03-03-EN.pdf#page=91), [terminal page](http://sintran.com/hardware/hw-terminal/nd-110140.html) | |
| Display Tech Tip 11 Rev. B | [Service Handbook 3, page 81](http://sintran.com/library/libsw/ND-NDSH03-03-EN.pdf#page=81), Facit 4400 Twist | |
| DFLAG and TSPEED | [ND-60.112.01 Data Fields](http://sintran.com/library/libsw/ND-60112-01-EN.pdf), section 4 | [text](https://github.com/RetroCoreLabs/NDInsight/blob/main/Reference-Manuals/ND-60.112.01%20SINTRAN%20III%20System%20documentation%20Appendix%20A%20-%20Data%20Fields.md) |
| DFLAG in SINTRAN III/VSX | [ND-820023](http://sintran.com/library/libhw/ND-820023-1-EN.pdf) | [text](https://github.com/RetroCoreLabs/NDInsight/blob/main/Reference-Manuals/ND-820023-1-EN%20SINTRAN%20III-VSX%20System%20Documentation.md) |
| Example TSPEED, CNTREG and DFLAG values | [Service Handbook 2, page 689](http://sintran.com/library/libsw/ND-NDSH02-03-EN.pdf#page=689), [Service Handbook 3, page 306](http://sintran.com/library/libsw/ND-NDSH03-03-EN.pdf#page=306) | |
| The board's pins and line | | [hardware notes](../c/docs/rp2350pc/hardware.md) |
