#!/usr/bin/env python3
"""
make-pictures.py - the pictures of the README and the guides, taken from the programs themselves.

    make programs                                  # src/c/build-release/apps
    python3 src/c/tools/make-pictures.py           # writes docs/images/readme/
    make build && python3 src/c/tools/make-pictures.py web    # the web terminal; needs Node.js

Each program runs on an X display of its own that nobody sees (Xvfb), so no desktop is touched.
What it shows was sent by real hosts: the recordings in src/shared/test-data/host and
src/c/tests/tek/notis-bg, and the plot files of src/shared/assets/tek, played at the speed of a
line. No host is connected to.

The hidden display has no desktop and so no window frames; frame() draws one round each picture. Its
title is the name of the program: the title a window really has here is the command that plays the file.

Needs Xvfb, xterm, the DejaVu fonts and Python's Pillow. The settings of the user are not read: HOME is an
empty folder. Every program is asked to close (WM_DELETE_WINDOW) and the display ends when its
last window is gone.
"""

import argparse
import ctypes
import ctypes.util
import os
import subprocess
import sys
import tempfile
import time

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
S3 = "src/shared/test-data/host/s3-config-type93.bin"
SCREENS = "src/shared/test-data/host/s3-config-screens-type93.bin"
ICON = "src/shared/assets/ndtermx-512.png"
NDTERM_ICON = "src/shared/assets/ndterm-512.png"  # the logo of RetroTerm, which ndterm shares
BAR = "src/c/tests/tek/notis-bg/notis-bg-ex01-ex02.bin"
PIE = "src/c/tests/tek/notis-bg/notis-bg-ex03-ex04.bin"

# Where the film stops, and for how many seconds, since the operator who read the screens is not in
# the recordings. Each stop is the bytes the host sent next.
# NOTIS-BG wipes a page that is full: the form of the chart, then its data.
CHART_STOPS = {b"\x1b[3;1HChart-description: BG-": 2.5, b"\x1f\x1b\"5;1h": 2.5}
# S3-CONFIG by the places in its recording (src/shared/test-data/host/README.md): the menu before
# its first page, each page before HOME, and each newly chosen word of the menu before Enter.
SCREEN_STOPS = {1115: 1.5, 2810: 2.5, 3140: 0.8, 4990: 2.5, 5309: 0.8, 7057: 2.5, 7375: 0.8}


def pieces(name, hold):
    """A recording cut at its stops: (bytes, seconds to wait after them) pairs, hold after the last."""
    with open(os.path.join(ROOT, name), "rb") as f:
        data = f.read()
    stops = SCREEN_STOPS if name == SCREENS else {
        data.index(end): seconds for end, seconds in CHART_STOPS.items() if end in data}
    cuts = sorted(stops)
    return [(data[i:j], stops.get(j, hold)) for i, j in zip([0] + cuts, cuts + [len(data)])]


def length(parts):
    """How many seconds play() needs for (file, bytes per second, seconds at the end) parts."""
    return sum(len(data) / speed + seconds
               for name, speed, hold in parts for data, seconds in pieces(name, hold))


def play(argv):
    """The host side, run by the program on a pseudo terminal: files sent at a number of bytes
    per second, what the terminal answers thrown away."""
    import select
    import tty
    tty.setraw(0)
    out = sys.stdout.buffer
    for part in argv:
        name, speed, hold = part.split(",")
        for data, seconds in pieces(name, float(hold)):
            start = time.time()
            step = max(1, int(speed) // 50)
            for i in range(0, len(data), step):
                out.write(data[i:i + step])
                out.flush()
                time.sleep(max(0.0, start + (i + step) / int(speed) - time.time()))
                while select.select([0], [], [], 0)[0]:
                    os.read(0, 4096)
            time.sleep(seconds)


class XImage(ctypes.Structure):
    """The first members of Xlib's XImage."""
    _fields_ = [("width", ctypes.c_int), ("height", ctypes.c_int), ("xoffset", ctypes.c_int),
                ("format", ctypes.c_int), ("data", ctypes.c_void_p), ("byte_order", ctypes.c_int),
                ("bitmap_unit", ctypes.c_int), ("bitmap_bit_order", ctypes.c_int),
                ("bitmap_pad", ctypes.c_int), ("depth", ctypes.c_int), ("bytes_per_line", ctypes.c_int)]


class Display:
    """An Xvfb of our own, and keys and pictures through it."""

    def __init__(self, width, height):
        self.size = (width, height)
        r, w = os.pipe()
        self.server = subprocess.Popen(
            ["Xvfb", "-displayfd", str(w), "-screen", "0", "%dx%dx24" % (width, height),
             "-listen", "tcp", "-nolisten", "unix", "-nolisten", "local", "-terminate"], pass_fds=[w], stderr=subprocess.DEVNULL)
        os.close(w)
        # By TCP to this machine, because WSL keeps the folder of the X sockets read-only. The
        # address is always written in full: ":0" alone would be the desktop of the user.
        number = os.read(r, 16).decode().strip()
        if not number:
            raise RuntimeError("Xvfb did not start")
        self.name = "127.0.0.1:" + number
        os.close(r)
        self.x = ctypes.CDLL(ctypes.util.find_library("X11"))
        self.t = ctypes.CDLL(ctypes.util.find_library("Xtst"))
        self.x.XOpenDisplay.restype = ctypes.c_void_p
        self.x.XStringToKeysym.restype = ctypes.c_ulong
        self.x.XDefaultRootWindow.restype = ctypes.c_ulong
        self.x.XGetImage.restype = ctypes.POINTER(XImage)
        self.x.XInternAtom.restype = ctypes.c_ulong
        self.d = ctypes.c_void_p(self.x.XOpenDisplay(self.name.encode()))
        if not self.d:
            raise RuntimeError("no display " + self.name)
        # a window can go or not be shown yet between two calls; Xlib ends the program on an error
        self.on_error = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p)(lambda d, e: 0)
        self.x.XSetErrorHandler(self.on_error)
        self.root = self.x.XDefaultRootWindow(self.d)

    def window(self):
        """The first window that is shown, or 0."""
        root, parent = ctypes.c_ulong(), ctypes.c_ulong()
        kids, count = ctypes.POINTER(ctypes.c_ulong)(), ctypes.c_uint()
        self.x.XQueryTree(self.d, ctypes.c_ulong(self.root), ctypes.byref(root), ctypes.byref(parent),
                          ctypes.byref(kids), ctypes.byref(count))
        return kids[count.value - 1] if count.value else 0

    def key(self, *names):
        codes = [self.x.XKeysymToKeycode(self.d, ctypes.c_ulong(self.x.XStringToKeysym(n.encode())))
                 for n in names]
        for down, order in ((1, codes), (0, codes[::-1])):
            for c in order:
                self.t.XTestFakeKeyEvent(self.d, c, down, ctypes.c_ulong(0))
        self.x.XFlush(self.d)

    def focus(self):
        self.x.XSetInputFocus(self.d, ctypes.c_ulong(self.window()), 1, ctypes.c_ulong(0))
        self.x.XFlush(self.d)

    def shape(self):
        """Left, top, right and bottom of the window."""
        a = (ctypes.c_int * 64)()  # XWindowAttributes starts with x, y, width, height
        self.x.XGetWindowAttributes(self.d, ctypes.c_ulong(self.window()), a)
        return (max(a[0], 0), max(a[1], 0), min(a[0] + a[2], self.size[0]), min(a[1] + a[3], self.size[1]))

    def picture(self):
        """The whole display. Format 2 is whole dots (ZPixmap); a 24-bit display has 4 bytes a dot,
        blue first."""
        image = self.x.XGetImage(self.d, ctypes.c_ulong(self.root), 0, 0, *self.size,
                                 ctypes.c_ulong(0xFFFFFFFF), 2)
        if not image:
            raise RuntimeError("no picture of " + self.name)
        width, height, line = image.contents.width, image.contents.height, image.contents.bytes_per_line
        if (line != width * 4) or (image.contents.byte_order != 0):
            raise RuntimeError("a display with %d bytes a line is not read here" % line)
        dots = ctypes.string_at(image.contents.data, line * height)
        self.x.XDestroyImage(image)
        return Image.frombuffer("RGB", (width, height), dots, "raw", "BGRX", line, 1).copy()

    def close(self, program):
        """Ask the program to close its window, then let go of the display, which ends it."""
        class Message(ctypes.Structure):
            _fields_ = [("type", ctypes.c_int), ("serial", ctypes.c_ulong), ("send", ctypes.c_int),
                        ("display", ctypes.c_void_p), ("window", ctypes.c_ulong),
                        ("kind", ctypes.c_ulong), ("format", ctypes.c_int),
                        ("data", ctypes.c_long * 5), ("pad", ctypes.c_long * 24)]
        m = Message(type=33, window=self.window(), format=32,
                    kind=self.x.XInternAtom(self.d, b"WM_PROTOCOLS", 0))
        m.data[0] = self.x.XInternAtom(self.d, b"WM_DELETE_WINDOW", 0)
        self.x.XSendEvent(self.d, ctypes.c_ulong(m.window), 0, ctypes.c_long(0), ctypes.byref(m))
        self.x.XSync(self.d, 0)
        time.sleep(0.5)
        if self.window():
            self.focus()
            self.key("y")  # ndtermx asks "Disconnect and quit?" while the host is connected
        program.wait(timeout=10)
        self.x.XCloseDisplay(self.d)
        self.server.wait(timeout=10)


FACE, EDGE, INK = (32, 32, 32), (96, 96, 96), (240, 240, 240)  # title bar, border, text and signs
BAR_HEIGHT = 32


def label(out, left, middle, title, icon):
    """The icon and the name of a program, from `left` and round the height `middle`."""
    small = Image.open(os.path.join(ROOT, icon)).convert("RGBA").resize((18, 18), Image.Resampling.LANCZOS)
    out.paste(small, (left, middle - 9), small)
    text(out, left + 26, middle, title)


def text(out, left, middle, words):
    ImageDraw.Draw(out).text((left, middle), words, fill=INK, font=ImageFont.truetype("DejaVuSans.ttf", 12),
                             anchor="lm")


def window(picture, bar):
    """The picture in a window as Windows draws it, under an empty bar `bar` dots high: a thin
    border, and the buttons for minimize, maximize and close at the top right."""
    button = 46
    width, height = picture.width + 2, picture.height + bar + 1
    out = Image.new("RGB", (width, height), FACE)
    draw = ImageDraw.Draw(out)
    draw.rectangle((0, 0, width - 1, height - 1), outline=EDGE)
    out.paste(picture, (1, bar))
    y, r = BAR_HEIGHT // 2, 5
    x = [width - 1 - button * n + button // 2 for n in (3, 2, 1)]
    draw.line((x[0] - r, y, x[0] + r, y), fill=INK)
    draw.rectangle((x[1] - r, y - r, x[1] + r, y + r), outline=INK)
    cross(draw, x[2], y, r)
    return out


def cross(draw, x, y, r):
    draw.line((x - r, y - r, x + r, y + r), fill=INK)
    draw.line((x - r, y + r, x + r, y - r), fill=INK)


def frame(picture, title, icon):
    """The picture in the window of a program with this title and icon."""
    out = window(picture, BAR_HEIGHT)
    label(out, 12, BAR_HEIGHT // 2, title, icon)
    return out


def browser_frame(picture, title, icon, address):
    """The picture in the window of a web browser: a tab with the title of the page, and under it
    the buttons for back, forward and reload, and the address."""
    tools, tab, light = 40, 230, (53, 54, 58)
    out = window(picture, BAR_HEIGHT + tools)
    draw = ImageDraw.Draw(out)
    draw.rounded_rectangle((8, 5, 8 + tab, BAR_HEIGHT + 8), 8, fill=light)
    draw.rectangle((1, BAR_HEIGHT, out.width - 2, BAR_HEIGHT + tools - 1), fill=light)
    label(out, 18, 19, title, icon)
    cross(draw, tab - 8, 19, 4)
    x, y = tab + 26, 19  # the plus for a new tab
    draw.line((x - 5, y, x + 5, y), fill=INK)
    draw.line((x, y - 5, x, y + 5), fill=INK)
    y = BAR_HEIGHT + tools // 2
    for x, way in ((24, -1), (60, 1)):  # the arrows for back and forward
        draw.line((x - 6, y, x + 6, y), fill=INK, width=2)
        draw.line((x + way, y - 5, x + way * 6, y, x + way, y + 5), fill=INK, width=2)
    draw.arc((90, y - 6, 102, y + 6), 30, 320, fill=INK, width=2)  # reload
    draw.polygon((103, y - 7, 103, y - 1, 97, y - 1), fill=INK)
    draw.rounded_rectangle((122, y - 14, out.width - 16, y + 14), 14, fill=FACE)
    text(out, 138, y, address)
    return out


def run(command, size, seconds, every, title, icon, keys=()):
    """Run a program on its own display; a picture each `every` seconds for `seconds`. keys: (time,
    key names) pairs. The pictures come back in a window frame with that title and icon."""
    display = Display(*size)
    with tempfile.TemporaryDirectory() as home:
        env = {"PATH": os.environ["PATH"], "HOME": home, "DISPLAY": display.name,
               "LANG": "C.UTF-8", "SDL_VIDEODRIVER": "x11", "SDL_RENDER_DRIVER": "software",
               "SDL_AUDIODRIVER": "dummy", "TERM": "xterm-256color",
               # without a bus address SDL starts dbus-launch, which holds the display open for ever
               "DBUS_SESSION_BUS_ADDRESS": "disabled:"}
        program = subprocess.Popen(command, cwd=ROOT, env=env, stdin=subprocess.DEVNULL)
        while not display.window():
            time.sleep(0.05)
        time.sleep(0.3)
        display.focus()
        start, pictures, keys = time.time(), [], list(keys)
        while time.time() - start < seconds:
            now = time.time() - start
            while keys and keys[0][0] <= now:
                display.focus()
                display.key(*keys.pop(0)[1])
            pictures.append(display.picture())
            time.sleep(max(0.0, start + len(pictures) * every - time.time()))
        shape = display.shape()
        display.close(program)
    return [frame(p.crop(shape), title, icon) for p in pictures]


def host(*parts):
    return ["python3", os.path.abspath(__file__), "--play"] + [
        "%s,%d,%g" % part for part in parts]


def shell(program, *arguments):
    """The command and the display size for ndterm: it needs a shell window round it."""
    return (["xterm", "-fa", "DejaVu Sans Mono", "-fs", "11", "-geometry", "84x28",
             "-bg", "black", "-fg", "gray85", "-e", program, *arguments], (900, 600))


def guide_pictures(apps, out):
    """The menu pages shown in the guides. Each is reached with keys from the closed menu; the
    main menu has the row Disconnect first only while there is a connection. Started with no
    address, a program opens the Hosts page by itself."""
    f12, down, enter = ("F12",), ("Down",), ("Return",)
    sintran = ["--exec"] + host((S3, 40000, 30))
    pages = (
        # file name, program, its arguments, the keys pressed
        ("ndterm-add-host", "ndterm", [], [enter]),
        ("ndterm-config", "ndterm", sintran, [f12] + [down] * 5 + [enter]),
        ("ndtermx-config", "ndtermx", sintran, [f12] + [down] * 5 + [enter]),
        ("ndtermx-colours", "ndtermx", sintran, [f12] + [down] * 5 + [enter] + [down] * 6 + [enter]),
        ("ndtermx-opcom", "ndtermx", sintran, [f12, down, down, enter, down, down, enter]),
    )
    os.makedirs(out, exist_ok=True)
    for name, program, arguments, pressed in pages:
        path = apps + "/" + program
        command, size = shell(path, *arguments) if program == "ndterm" else (
            [path] + arguments, (1280, 1000))
        keys = [(1 + 0.4 * i, key) for i, key in enumerate(pressed)]
        film = run(command, size, keys[-1][0] + 1, 0.5, program,
                   NDTERM_ICON if program == "ndterm" else ICON, keys)
        film[-1].save(out + "/" + name + ".png", optimize=True)


def save_gif(path, pictures, every):
    """One set of 48 colours for the whole film, and pictures that are the same joined in one. The
    colours are spread over all there are (MAXCOVERAGE), or the small icon would lose its own."""
    palette = pictures[len(pictures) // 2].quantize(48, Image.Quantize.MAXCOVERAGE, dither=Image.Dither.NONE)
    films = [p.quantize(palette=palette, dither=Image.Dither.NONE) for p in pictures]
    kept, times = [films[0]], [every]
    for f in films[1:]:
        if f.tobytes() == kept[-1].tobytes():
            times[-1] += every
        else:
            kept.append(f)
            times.append(every)
    kept[0].save(path, save_all=True, append_images=kept[1:], duration=[int(t * 1000) for t in times],
                 loop=0, optimize=True, disposal=1)


def main():
    if sys.argv[1:2] == ["--play"]:
        return play(sys.argv[2:])
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--apps", default="src/c/build-release/apps",
                    help="folder of ndterm and ndtermx")
    ap.add_argument("--out", default="docs/images/readme", help="where the pictures go")
    ap.add_argument("only", nargs="*", help="demo, charts, ndtermx, ndterm; all four when not given. Or guides, or web")
    a = ap.parse_args()
    apps = os.path.join(ROOT, a.apps)
    out = os.path.join(ROOT, a.out)
    os.makedirs(out, exist_ok=True)
    if not a.only or "demo" in a.only:
        parts = ((SCREENS, 3000, 3),)
        film = run([apps + "/ndtermx", "--exec"] + host(*parts), (1280, 800), length(parts), 0.2, "ndtermx", ICON)
        save_gif(out + "/demo.gif", film, 0.2)
    if not a.only or "charts" in a.only:
        parts = ((BAR, 6000, 4), (PIE, 6000, 4))
        film = run([apps + "/ndtermx", "--exec"] + host(*parts), (1280, 800), length(parts), 0.2, "ndtermx", ICON)
        save_gif(out + "/charts.gif", film, 0.2)
    if not a.only or "ndtermx" in a.only:
        film = run([apps + "/ndtermx", "--exec"] + host((S3, 40000, 30)), (1280, 1000), 4, 1,
                   "ndtermx", ICON, [(1, ("Shift_L", "F11"))])
        film[-1].save(out + "/ndtermx.png", optimize=True)
    if not a.only or "ndterm" in a.only:
        command, size = shell(apps + "/ndterm", "--exec", *host((S3, 40000, 30)))
        film = run(command, size, 4, 1, "ndterm", NDTERM_ICON)
        film[-1].save(out + "/ndterm.png", optimize=True)
    if "guides" in a.only:
        guide_pictures(apps, os.path.join(os.path.dirname(out), "guides"))
    if "web" in a.only:
        with tempfile.TemporaryDirectory() as folder:
            page = folder + "/page.png"
            subprocess.run(["node", "src/web/tests/screenshots/make-web-picture.mjs", page], cwd=ROOT, check=True)
            picture = Image.open(page).convert("RGB")
        browser_frame(picture, "ndtermx web demo", ICON, "localhost:3000").save(out + "/web.png", optimize=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
