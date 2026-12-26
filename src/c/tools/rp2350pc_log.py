#!/usr/bin/env python3
"""rp2350pc_log.py - receive and confirm the RP2350pc's log over its USB-PGM1 cable.

The board (debug build) starts as a USB serial device and sends each log line as
"L <number> <text>"; this program prints it, adds it to a file, and answers
"A <number>" so the board can forget it. Lines the board had to drop before a PC
came show as a gap in the numbers, reported here. Protocol: the top of
src/c/ndtermx-rp2350pc/usb_log_device.h.

Needs Python 3 and pyserial (pip install pyserial). On Windows run it with the
Windows Python, as WSL does not see COM ports:

    py -3 src/c/tools/rp2350pc_log.py                  board found by its USB id
    py -3 src/c/tools/rp2350pc_log.py COM25            or a port given
    py -3 src/c/tools/rp2350pc_log.py --file board.log
    py -3 src/c/tools/rp2350pc_log.py --seconds 30     ends by itself after 30 s

When the board restarts the port goes away; this program waits for it to come
back. Ctrl+C ends it.
"""

import argparse
import sys
import time

import serial
import serial.tools.list_ports

BOARD_VID = 0x2E8A  # Raspberry Pi; usb_log_device.c
BOARD_PID = 0x0009


def find_port():
    """The board's port, by its USB vendor and product id; None when not there."""
    for port in serial.tools.list_ports.comports():
        if port.vid == BOARD_VID and port.pid == BOARD_PID:
            return port.device
    return None


GETS = {}  # board name -> [local path, bytearray]: files coming with "get" (--get)


def take_got(line):
    """A "got <offset> <hex>" or "get: end NAME N" line of a --get file; True when it was one."""
    words = line.split()
    if "got" in words:
        at = words.index("got")
        if at + 2 < len(words) and GETS:
            offset, hex_text = int(words[at + 1]), words[at + 2]
            data = next(iter(GETS.values()))[1]
            if len(data) == offset:
                data += bytes.fromhex(hex_text)
            return True
    if "get:" in words and "end" in words:
        at = words.index("end")
        name = words[at + 1]
        size = int(words[at + 2]) if at + 2 < len(words) and words[at + 2].isdigit() else -1
        if name in GETS:
            local, data = GETS[name]
            if len(data) < size:
                return "again"  # a line was lost: ask for the rest from len(data)
            GETS.pop(name)
            with open(local, "wb") as out:
                out.write(data)
            print(f"--- got {name}: {len(data)} bytes into {local}", flush=True)
    return False


def run(port_name, log_file, end_time, commands):
    """Read lines until the port goes or end_time; confirm each one. commands: (line, answer)
    pairs sent to the board as "! <line>" (it takes one at a time): with an answer, the next is
    sent when a log line holds that text (5 s at most); without, 2 s later."""
    last = 0
    with serial.Serial(port_name, 115200, timeout=0.2) as port:
        port.dtr = True  # the board sends only to an open port (tud_cdc_connected)
        print(f"--- connected to {port_name}", flush=True)
        pending = b""
        next_send = time.monotonic() + 1.0
        waiting_for = None
        while end_time is None or time.monotonic() < end_time:
            if commands and waiting_for is None and time.monotonic() >= next_send:
                command, answer = commands.pop(0)
                port.write(f"! {command}\n".encode("ascii"))
                if not command.startswith("hex "):
                    print(f"--- sent: ! {command}", flush=True)
                waiting_for = answer
                next_send = time.monotonic() + ((600.0 if command.startswith("get ") else 5.0) if answer else 2.0)
            if waiting_for is not None and time.monotonic() >= next_send:
                print(f"--- no answer '{waiting_for}' from the board; the rest is not sent",
                      flush=True)
                commands.clear()
                waiting_for = None
            data = port.read(4096)
            if not data:
                continue
            pending += data
            while b"\n" in pending:
                raw, pending = pending.split(b"\n", 1)
                text = raw.decode("ascii", errors="replace").rstrip("\r")
                if not text.startswith("L "):
                    continue
                number_text, _, line = text[2:].partition(" ")
                if not number_text.isdigit():
                    continue
                number = int(number_text)
                if number <= last:
                    continue  # sent again before our answer came: already have it
                if last and number > last + 1:
                    gap = f"--- {number - last - 1} lines lost on the board"
                    print(gap, flush=True)
                    log_file.write(gap + "\n")
                taken = take_got(line)
                if taken == "again":
                    name, (local, data) = next(iter(GETS.items()))
                    print(f"--- {name}: lines lost, asking again from byte {len(data)}", flush=True)
                    commands.insert(0, (f"get {name} {len(data)}", f"get: end {name}"))
                    waiting_for = None
                    next_send = time.monotonic()
                if taken is True:
                    port.write(f"A {number}\n".encode("ascii"))
                    last = number
                    continue  # file bytes: not printed or kept in the log file
                if waiting_for is not None and waiting_for in line:
                    waiting_for = None
                    next_send = time.monotonic()
                print(line, flush=True)
                log_file.write(line + "\n")
                log_file.flush()
                last = number
                port.write(f"A {last}\n".encode("ascii"))


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("port", nargs="?", help="COM port; default: found by USB id")
    parser.add_argument("--file", default="rp2350pc.log", help="log file (added to)")
    parser.add_argument("--seconds", type=float, help="end after this long; default: Ctrl+C")
    parser.add_argument("--put", nargs=2, action="append", default=[],
                        metavar=("LOCAL", "NAME"),
                        help="copy a file of the PC onto the board's card or stick as NAME (8.3)")
    parser.add_argument("--get", nargs=2, action="append", default=[],
                        metavar=("NAME", "LOCAL"),
                        help="copy a file of the board's card or stick to the PC")
    parser.add_argument("--send", action="append", default=[],
                        help='a command for the board, sent as "! COMMAND" (repeat for more; '
                             '"help" lists them)')
    args = parser.parse_args()
    end_time = None if args.seconds is None else time.monotonic() + args.seconds
    commands = []
    for local, name in args.put:
        with open(local, "rb") as source:
            data = source.read()
        commands.append((f"put {name}", "put: 0 bytes"))
        for at in range(0, len(data), 44):  # 44 bytes: "hex " + 88 digits fits the 95 limit
            commands.append((f"hex {data[at:at + 44].hex()}", f"put: {min(at + 44, len(data))} bytes"))
        commands.append(("end", "put: end"))
    commands += [(command, None) for command in args.send]
    for name, local in args.get:
        GETS[name] = [local, bytearray()]
        commands.append((f"get {name}", f"get: end {name}"))
    with open(args.file, "a", encoding="ascii", errors="replace") as log_file:
        while end_time is None or time.monotonic() < end_time:
            name = args.port or find_port()
            if name is None:
                time.sleep(0.5)
                continue
            try:
                run(name, log_file, end_time, commands)
            except (serial.SerialException, OSError) as error:
                print(f"--- {name} gone ({error}); waiting for the board", flush=True)
                time.sleep(0.5)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        sys.exit(0)
