#!/usr/bin/env python3
"""Capture the byte streams of the RetroTerm TestServer's graphics tests.

The TestServer (C# RetroTerm, src/tests/RetroTerm.TestServer) is a telnet server whose
graphics menu (main menu entry 5) sends Tektronix and TDV 2200 graphics. This tool connects,
picks menu entries, and writes what the server sends for each one to a file, telnet commands
taken out. The files are test input for the C Tektronix library (docs/c/tektronix.md section 8)
and can be fed to ndterm and ndtermx with --feed.

Usage:
    capture_testserver.py HOST PORT OUTDIR [ENTRY ...]

ENTRY is a key of the graphics menu: 5, 6, 7 (Tektronix), 9, N, P, L, D (TDV 2200). Without
entries all of these are captured. Each goes to OUTDIR/testserver-gfx-ENTRY.bin.

The server's first question, the terminal type, is answered with 4 (TDV 2200); set the
environment variable RT_TERMINAL_TYPE to another key of that question to change it.

Telnet options: every option the server asks for is refused (WONT / DONT), so the server sees a
plain client. Each test first shows a page ending "Press Enter to draw"; the tool presses Enter and keeps
only what the server sends after that. A test with several pages (D) shows a text page before
each drawing; all its drawings are kept in one file, one after the other. A test is taken as finished when the server has sent nothing for IDLE_SECONDS.
"""

import os
import socket
import sys
import time

IAC, DONT, DO, WONT, WILL, SB, SE = 255, 254, 253, 252, 251, 250, 240
IDLE_SECONDS = 2.5
MAX_PAGES = 10  # more pages than any test has today
ENTRIES = ["5", "6", "7", "9", "N", "P", "L", "D"]
GRAPHICS_MENU = b"5"  # main menu: "5. Graphics Tests (Sixel, ReGIS, Tektronix)"
# The server first asks "Please identify your terminal type" (1 VT100/VT220, 2 TDV1200,
# 3 TDV2215, 4 TDV2200, 5 XTerm, 6 Other); one key answers it. RT_TERMINAL_TYPE overrides.
TERMINAL_TYPE = os.environ.get("RT_TERMINAL_TYPE", "4").encode("ascii")


class Telnet:
    """A telnet client that refuses every option and keeps only the data bytes."""

    def __init__(self, host, port):
        self.sock = socket.create_connection((host, port), timeout=10)
        self.sock.settimeout(0.2)
        self.state = 0  # 0 data, 1 after IAC, 2 after IAC+verb, 3 in SB, 4 IAC in SB
        self.verb = 0

    def _take(self, raw):
        out = bytearray()
        for b in raw:
            if self.state == 0:
                if b == IAC:
                    self.state = 1
                else:
                    out.append(b)
            elif self.state == 1:
                if b == IAC:
                    out.append(IAC)
                    self.state = 0
                elif b in (DO, DONT, WILL, WONT):
                    self.verb = b
                    self.state = 2
                elif b == SB:
                    self.state = 3
                else:
                    self.state = 0
            elif self.state == 2:
                if self.verb == DO:
                    self.sock.sendall(bytes([IAC, WONT, b]))
                elif self.verb == WILL:
                    self.sock.sendall(bytes([IAC, DONT, b]))
                self.state = 0
            elif self.state == 3:
                if b == IAC:
                    self.state = 4
            else:  # 4
                self.state = 0 if b == SE else 3
        return bytes(out)

    def read_until_idle(self, idle=IDLE_SECONDS, limit=60.0):
        """Data bytes until the server is quiet for idle seconds (or limit seconds passed)."""
        data = bytearray()
        start = time.monotonic()
        last = start
        while True:
            now = time.monotonic()
            if (now - last) >= idle or (now - start) >= limit:
                return bytes(data)
            try:
                raw = self.sock.recv(65536)
            except socket.timeout:
                continue
            if not raw:
                return bytes(data)
            data += self._take(raw)
            last = time.monotonic()

    def send(self, data):
        self.sock.sendall(data)


def main(argv):
    if len(argv) < 4:
        sys.stderr.write(__doc__)
        return 2
    host, port, outdir = argv[1], int(argv[2]), argv[3]
    entries = argv[4:] or ENTRIES
    os.makedirs(outdir, exist_ok=True)
    for entry in entries:
        # A fresh connection for each test, so that one test's state cannot leak into the next.
        tn = Telnet(host, port)
        tn.read_until_idle()
        tn.send(TERMINAL_TYPE)
        tn.read_until_idle()
        tn.send(GRAPHICS_MENU)
        tn.read_until_idle()
        tn.send(entry.encode("ascii"))
        page = tn.read_until_idle()  # the test's own page: "Press Enter to draw..."
        stream = bytearray()
        # Some tests (D) have several pages, each a text page and then its drawing; every
        # drawing is kept, one after the other, the text pages between them are not.
        for number in range(MAX_PAGES):
            if (number > 0) and (b"Press Enter to draw" not in page):
                break  # the first page is always followed by Enter; test 9 words it otherwise
            tn.send(b"\r")
            stream += tn.read_until_idle()
            tn.send(b"\r")
            page = tn.read_until_idle()
        tn.sock.close()
        path = os.path.join(outdir, "testserver-gfx-%s.bin" % entry)
        with open(path, "wb") as f:
            f.write(stream)
        print("%s: %d bytes -> %s" % (entry, len(stream), path))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
