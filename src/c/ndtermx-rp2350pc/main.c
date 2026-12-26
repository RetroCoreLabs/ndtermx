/*
 * main.c - ndtermx on the Olimex RP2350pc. The program logic is that of the PC programs
 * (src/c/shared/ui/app.c: the terminal's session, the keys of each terminal kind, the F12 menu,
 * the status line) through the board's app_host_rp2350pc.c; this file is the board's window:
 *
 * - the terminal drawn into a 1-bit picture that goes out on HDMI (hdmi.c), the menu box drawn
 *   over it (text_layer.c), the status line in the band under it;
 * - USB keyboards (usb_keyboard.c, build option RP2350PC_USB_KEYBOARD) as KeyEvents for
 *   app_event; the line through rtnet (serial_rp2350pc.c);
 * - the watchdog and the crash report of the last restart (fault.c); the user LED blinks.
 *
 * The debug build (CMake option RP2350PC_DEBUG, debug_log.h) adds the log with the status every
 * 2 seconds, and in the keyboard build LOG.TXT and Ctrl+Alt+S screenshots on a USB stick and
 * Ctrl+Alt+T tracing.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/sync.h"
#include "hardware/watchdog.h"
#include "hardware/structs/hstx_fifo.h"
#include "pico/stdlib.h"
#include "retroterm/rt_keys.h"
#include "retroterm/rt_render.h"
#include "retroterm/rt_screen.h"
#include "retroterm/rt_tek.h"
#include "retroterm/rt_term.h"
#include "rtnet/rt_conn.h"

#include "app.h"
#include "app_host.h"
#include "retroterm/rt_colours.h"
#include "debug_log.h"
#include "build_id.h"
#include "edid.h"
#include "board_info.h"
#include "board_sd.h"
#include "board_psram.h"
#include "fault.h"
#include "flash_store.h"
#include "hdmi.h"
#include "icons.h"
#include "test_picture.h"
#include "text_layer.h"
#include "uart_line.h"
#include "version.h"
#if RP2350PC_USB_KEYBOARD
#include "usb_keyboard.h"
#include "usb_devices.h"
#include "usb_host_task.h"
#include "usb_serial.h"
#define USB_TASK_GAP_US usb_host_task_longest_gap_us()
#define LOST_USB usb_serial_lost()
#define LOST_USB_SEND usb_serial_send_lost()
#else
#define USB_TASK_GAP_US 0u /* no USB host in the USB serial build: no host task */
#define LOST_USB 0u /* no USB host in the USB serial build: no adapter */
#define LOST_USB_SEND 0u
#endif
#if RP2350PC_DEBUG && RP2350PC_USB_KEYBOARD
#include "file_queue.h"
#include "screenshot.h"
#define QUEUE_USED    file_queue_used()
#define QUEUE_DROPPED file_queue_dropped()
#include "usb_log_device.h"
#include "usb_storage.h"
#include "bmp_image.h"
#include "file_view.h"
#include "kermit.h"
#else
#define QUEUE_USED    0u /* no files in this build: no queue */
#define QUEUE_DROPPED 0u
#endif

/* The program's name in the status line and the menu: the same program as on the PC. */
#define PROGRAM "ndterm" /* the name on the board (Ronny, 9 December 2026) */

/* The line at the first start, before one is chosen in the menu and kept in flash: the USB
 * adapter in the keyboard build, UART1 (UEXT2) in the USB serial build, which has no USB host.
 * 9600 8N1 is a starting value, not from an ND manual. */
#if RP2350PC_USB_KEYBOARD
static const char k_first_line[] = "serial:usb,9600,8N1";
#else
static const char k_first_line[] = "serial:uext2,9600,8N1";
#endif

/* The lit colour on the screen: the green of the TDV look. A choice, not from a manual. */
#define SCREEN_GREEN 0x33FF66u

/* Keys and mouse reports from USB wait here for the main loop: app_event can write the flash (a
 * setting kept), and a mouse report changes the terminal, neither of which may happen inside the
 * USB interrupt, where they come from (tuh_task, usb_host_task.h). */
#define KEY_QUEUE 32u

/* The video mode when the settings name none: 640 x 480 at 60 Hz (Ronny, 7 December 2026).
 * The mode in use is s_video_mode, from "video = " of the kept settings (video_mode_at_start). */
static const HdmiMode k_video_mode = HDMI_MODE_640X480;
static HdmiMode s_video_mode;
/* Edge test: a box on the outermost dots of the signal, to see whether the monitor shows every
 * edge (Ronny, 6 December 2026). */
static const bool k_edge_box = true;

static uint8_t s_picture[HDMI_PICTURE_BYTES];
static App s_app;
static RtScreen s_screen;   /* copy of the terminal at the last paint */
static RtPainter s_painter; /* zeroed: the next paint draws the whole terminal */
static RtSurface s_surface; /* the terminal's part of s_picture */
static bool s_fits;         /* the terminal's picture fits the HDMI picture */
static RtTerm *s_menu_term; /* the VT100 the menu box is written into (text_layer.h) */
static TextLayer s_menu_layer;
static bool s_menu_ready; /* s_menu_term and s_menu_layer were made */
static bool s_menu_shown; /* the box is on the screen now */
/* When the cursor or blinking text next changes (rt_render_next); UINT32_MAX: nothing blinks. */
static uint32_t s_blink_due_ms;
/* A test picture of the F12 menu covers the screen (test_picture.c): painting waits, and any
   key takes it away. s_test_ended: a key took it away, the screen must be put back whole. */
static bool s_test_shown;
static bool s_test_ended;
static bool s_repaint_all; /* paint the whole terminal, not only what changed */

/* One entry of the queue: a key, or a mouse report. */
typedef struct
{
    bool is_mouse;
    KeyEvent key;    /* is_mouse false */
    uint8_t buttons; /* is_mouse true: as UsbMouseHandler */
    int dx;
    int dy;
} UsbInput;

/* Two producers, the USB interrupt (on_key, on_mouse_report) and the main loop (push_key), and
   the main loop as consumer: each side changes the queue with interrupts off (queue_input,
   next_input), a few dozen instructions, so no entry is ever half written or half read. */
static UsbInput s_inputs[KEY_QUEUE];
static volatile uint32_t s_inputs_in;
static volatile uint32_t s_inputs_out;

/* The USB mouse: a pointer over the terminal area (Ronny, 10 December 2026: "we need to support
   usb mouse and light pen"). Position in pixels of s_surface; shown once the mouse has moved. */
static int s_pointer_x;
static int s_pointer_y;
static bool s_pointer_shown;
static bool s_pointer_moved;   /* paint again */
static uint8_t s_mouse_buttons;


/* Into the queue; full drops it (32 unread is not typing). A mouse report with the same buttons
   as the last one still waiting is added to it, so a fast mouse during a slow pass (a report
   each 1 to 8 ms, 90 ms passes: line-io-plan.md 1) does not fill the queue, and no button
   change is lost. */
static void queue_input(const UsbInput *input)
{
    const uint32_t saved = save_and_disable_interrupts();
    UsbInput *const last = &s_inputs[(s_inputs_in - 1u) % KEY_QUEUE];

    if (input->is_mouse && (s_inputs_in != s_inputs_out) && last->is_mouse &&
        (last->buttons == input->buttons))
    {
        last->dx += input->dx;
        last->dy += input->dy;
    }
    else if ((s_inputs_in - s_inputs_out) < KEY_QUEUE)
    {
        s_inputs[s_inputs_in % KEY_QUEUE] = *input;
        s_inputs_in++;
    }
    restore_interrupts(saved);
}

/* The oldest entry out of the queue; false when it is empty. */
static bool next_input(UsbInput *input)
{
    bool got = false;
    const uint32_t saved = save_and_disable_interrupts();

    if (s_inputs_out != s_inputs_in)
    {
        *input = s_inputs[s_inputs_out % KEY_QUEUE];
        s_inputs_out++;
        got = true;
    }
    restore_interrupts(saved);
    return got;
}

#if RP2350PC_DEBUG && RP2350PC_USB_KEYBOARD
/* Win+S or Ctrl+Alt+S was pressed: the screenshot is taken in the main loop, as writing to the stick runs
   USB. */
static bool s_screenshot_wanted;
/* What the status line says for a moment after Win+S, and until when (ms since boot). */
static char s_notice[48];
static uint32_t s_notice_until_ms;

/* Is this Ctrl+Alt and a letter (upper case host code, usb_keyboard_event)? */
static bool is_ctrl_alt(const KeyEvent *event, int letter)
{
    const unsigned both = (unsigned)RT_MOD_CTRL | (unsigned)RT_MOD_ALT;

    return (event->kind == KEY_EVENT_KEY) && (event->host == letter) &&
           ((event->mods & both) == both);
}

/* The debug keys, before a key goes to the program: Win+S (Ronny, 9 December 2026) and
   Ctrl+Alt+S a screenshot of the whole HDMI picture to the USB stick, Ctrl+Alt+T every
   category to LOG_TRACE (each key and the line's bytes) and back to LOG_DEBUG. True when the
   key was one of them. */
static bool debug_key(const KeyEvent *event)
{
    LOG(LOG_CAT_KEY, LOG_TRACE, "key: kind %d host %d mods %u codepoint %lu", (int)event->kind,
        event->host, event->mods, (unsigned long)event->codepoint);
    const bool win_s = (event->kind == KEY_EVENT_KEY) && (event->host == 'S') &&
                       ((event->mods & (unsigned)RT_MOD_META) != 0u); /* Windows key: META */

    const bool win_e = (event->kind == KEY_EVENT_KEY) && (event->host == 'E') &&
                       ((event->mods & (unsigned)RT_MOD_META) != 0u);

    if (win_e)
    {
        /* the command window (Ronny, 10 December 2026: "maybe windws+E") */
        menu_open(&s_app.menu, MENU_PAGE_COMMAND);
        s_app.menu_changed = true;
        return true;
    }
    if (win_s || is_ctrl_alt(event, 'S'))
    {
        s_screenshot_wanted = true;
        return true;
    }
    if (is_ctrl_alt(event, 'T'))
    {
        const bool tracing = debug_log_level(LOG_CAT_KEY) == LOG_TRACE;

        debug_log_set_level(LOG_CAT_COUNT, tracing ? LOG_DEBUG : LOG_TRACE);
        LOG(LOG_CAT_MAIN, LOG_INFO, "log: trace %s (Ctrl+Alt+T)", tracing ? "off" : "on");
        return true;
    }
    return false;
}
#endif

/* The VT100's Tektronix 4014 picture is still shown after its mode went off (ESC ETX), until a
   key or a mouse button, as in ndtermx (src/c/ndtermx/main.c, tek_kept). */
static bool s_tek_kept;

#if RP2350PC_USB_KEYBOARD
/* A line about USB, into the log. Called inside the USB interrupt and from main-loop code that
   holds usb_host_lock (usb_serial.c), never from both at once: fault_note needs no more, and
   LOG is safe from an interrupt (debug_log.c). */
static void on_usb_line(const char *line, void *context)
{
    (void)context;
    fault_note(line);
    /* Into the log only, seen in F12 > Debug log; not into the terminal, which is the host's
       (Ronny, 9 December 2026: "not in the main window after boot"). */
    LOG(LOG_CAT_USB, LOG_INFO, "%s", line);
}

/* A button while the 4014 waits for a pick (ESC SUB): the button as xterm reports it, 'l', 'm' or
   'r' with bit 7, then the place in units; as gin_pick of src/c/ndtermx/main.c. */
static bool tek_pick(uint8_t pressed)
{
    RtTerm *const term = s_app.session.term;
    const uint8_t button = ((pressed & 0x01u) != 0u)   ? (uint8_t)'l'
                           : ((pressed & 0x02u) != 0u) ? (uint8_t)'r'
                                                       : (uint8_t)'m';
    int x = 0;
    int y = 0;

    if ((term == NULL) || !rt_term_gin_waiting(term) ||
        !rt_tek4014_unit_at((RtRect){0, 0, s_surface.width, s_surface.height}, s_pointer_x,
                            s_pointer_y, &x, &y))
    {
        return false;
    }
    return rt_term_gin(term, (uint8_t)(button | 0x80u), x, y);
}

/* A mouse report (usb_keyboard.c, or the "mouse" command): move the pointer, and log a button
   that went down with where it is, in pixels and in TD720 board dots (720 x 336, row 0 at the
   bottom, rt_tek.h). What a click does for the light pen follows RetroTerm (to be built). */
static void on_mouse(uint8_t buttons, int dx, int dy, void *context)
{
    (void)context;
    const int width = s_surface.width;
    const int height = s_surface.height;

    /* F12 Config, Mouse speed: pixels per count of the mouse */
    const int speed = (s_app.session.settings.mousespeed > 0) ? s_app.session.settings.mousespeed : 1;

    s_pointer_x += dx * speed;
    s_pointer_y += dy * speed;
    s_pointer_x = (s_pointer_x < 0) ? 0 : ((s_pointer_x >= width) ? (width - 1) : s_pointer_x);
    s_pointer_y = (s_pointer_y < 0) ? 0 : ((s_pointer_y >= height) ? (height - 1) : s_pointer_y);
    s_pointer_shown = true;
    s_pointer_moved = true;
    if ((dx != 0) || (dy != 0) || (buttons != 0u))
    {
        app_activity(&s_app); /* the saver wait starts again */
    }
    if (s_app.saver.on && ((dx != 0) || (dy != 0) || (buttons != 0u)))
    {
        app_saver(&s_app, false); /* a mouse move ends the screen saver */
    }
    const uint8_t pressed = (uint8_t)(buttons & ~s_mouse_buttons);

    s_mouse_buttons = buttons;
    /* the board dot under the pointer, as gfx_row lays the picture over the whole surface */
    const int dot_x = (s_pointer_x * 720) / ((width > 0) ? width : 1);
    const int dot_y = 335 - ((s_pointer_y * 336) / ((height > 0) ? height : 1));

    if (s_app.pen.on)
    {
        pen_test_pointer(&s_app.pen, dot_x, dot_y); /* shown on the status line */
    }
    /* the mouse is the TD720 keyboard cross-hair while it is up (NOTIS-DRAW), as in ndtermx
       (src/c/ndtermx/main.c, SDL_MOUSEMOTION) */
    const bool cross = (s_app.session.term != NULL) && !s_app.menu.open &&
                       rt_term_crosshair(s_app.session.term);

    if (cross && ((dx != 0) || (dy != 0)))
    {
        (void)rt_term_crosshair_to(s_app.session.term, dot_x, dot_y);
    }
    if ((pressed != 0u) && s_tek_kept)
    {
        s_tek_kept = false; /* the button only takes the kept 4014 picture away */
        return;
    }
    if ((pressed != 0u) && !s_app.menu.open && tek_pick(pressed))
    {
        return; /* the 4014 took the button as its graphic input pick */
    }
    if (pressed != 0u)
    {
        if (s_app.pen.on)
        {
            /* boot report bits: 0 left, 1 right, 2 middle (HID 1.11 appendix B.2) */
            pen_test_click(&s_app.pen, dot_x, dot_y,
                           ((pressed & 0x01u) != 0u)   ? PEN_TEST_LEFT
                           : ((pressed & 0x02u) != 0u) ? PEN_TEST_RIGHT
                           : ((pressed & 0x04u) != 0u) ? PEN_TEST_MIDDLE
                                                       : 0);
        }

        /* any button is the light pen hit, as RetroTerm does on the TDV 2200
           (TerminalCanvas.axaml.cs 2173-2197); rt_term_light_pen sends 40h X Y and the end
           bytes only when ESC " 1 q, ESC SUB made the board wait for one */
        const bool hit = (s_app.session.term != NULL) &&
                         rt_term_light_pen(s_app.session.term, dot_x, dot_y);

        /* NOTIS-DRAW: the mouse button is the SPACE key on a graphic terminal (handbook
           ND-63.045.1 page 17), so the left button places the cross-hair and picks with SPACE,
           as ndtermx does; the other buttons do nothing for it */
        if (!hit && cross && ((pressed & 0x01u) != 0u) &&
            rt_term_crosshair_to(s_app.session.term, dot_x, dot_y))
        {
            (void)rt_term_crosshair_key(s_app.session.term, (uint8_t)' ', false);
        }

        LOG(LOG_CAT_USB, LOG_INFO, "mouse: button %u down at %d,%d (board dot %d,%d)%s",
            (unsigned)pressed, s_pointer_x, s_pointer_y, dot_x, dot_y,
            hit ? ", light pen hit sent" : "");
    }
}

/* A key from USB, in the USB interrupt (or from push_key): into the queue only. */
static void on_key(const KeyEvent *event, uint8_t usage, void *context)
{
    const UsbInput input = {.is_mouse = false, .key = *event};

    (void)usage;
    (void)context;
    queue_input(&input);
}

/* A mouse report, in the USB interrupt: into the queue only; take_keys gives it to on_mouse. */
static void on_mouse_report(uint8_t buttons, int dx, int dy, void *context)
{
    const UsbInput input = {.is_mouse = true, .buttons = buttons, .dx = dx, .dy = dy};

    (void)context;
    queue_input(&input);
}
#endif

static bool s_colours_set; /* the HDMI table has the settings' colours (apply_colours) */

/* The screen colours of the F12 Colours page (Ronny, 9 December 2026: "colour/themes"), from
 * the settings' colours (rt_colours.h sets, or own colours); given to the HDMI table when they
 * change. */
static void apply_colours(void)
{
    static RtColours s_applied;
    const RtColours *const now = &s_app.session.settings.colours;
    RtLook look = rt_render_look(RT_MODEL_TDV2200);

    if (s_colours_set && (memcmp(now, &s_applied, sizeof s_applied) == 0))
    {
        return;
    }
    s_applied = *now;
    s_colours_set = true;
    rt_colours_apply(now, &look);
    hdmi_set_colours(look.foreground & 0xFFFFFFu, look.background & 0xFFFFFFu);
}

/* The serial lines of the F12 Line page: UEXT1, UEXT2 and each USB serial adapter plugged in
 * (Ronny, 9 December 2026: "uext1, uext2 and if there is 1 or more CDC ... list them"). Made
 * again with the status line, so an adapter shows when it comes. */
#define LINES_MAX (2 + 2)
static char s_line_text[LINES_MAX][48];
static const char *s_line_texts[LINES_MAX];
static const char *s_line_names[LINES_MAX];

static void update_lines(void)
{
    static const char *const k_usb_names[2] = {"usb1", "usb2"};
    int count = 0;

    (void)snprintf(s_line_text[count], sizeof s_line_text[count], "UEXT1  (UART0; the log gives way)");
    s_line_names[count] = "uext1";
    count++;
    (void)snprintf(s_line_text[count], sizeof s_line_text[count], "UEXT2  (UART1)");
    s_line_names[count] = "uext2";
    count++;
#if RP2350PC_USB_KEYBOARD
    UsbSerialPort ports[USB_SERIAL_MAX];
    const int n = usb_serial_list(ports);

    for (int i = 0; (i < n) && (count < LINES_MAX) && (ports[i].index < 2); i++)
    {
        (void)snprintf(s_line_text[count], sizeof s_line_text[count], "USB %d  %s %04x:%04x%s",
                       ports[i].index + 1, ports[i].name, (unsigned)ports[i].vid,
                       (unsigned)ports[i].pid, ports[i].in_use ? "  (in use)" : "");
        s_line_names[count] = k_usb_names[ports[i].index];
        count++;
    }
#endif
    for (int i = 0; i < count; i++)
    {
        s_line_texts[i] = s_line_text[i];
    }
    s_app.menu.line_names = s_line_names;
    s_app.menu.line_texts = s_line_texts;
    s_app.menu.line_count = count;
}

#if RP2350PC_USB_KEYBOARD
/* The F12 USB devices page, made again with the status line (usb_devices.c). */
static char s_usb_text[USB_DEVICES_LINES][USB_DEVICES_LINE_LEN + 1u];
static const char *s_usb_rows[USB_DEVICES_LINES];

static void update_usb_page(void)
{
    const int count = usb_devices_report(s_usb_text);

    for (int i = 0; i < count; i++)
    {
        s_usb_rows[i] = s_usb_text[i];
    }
    s_app.menu.usb_lines = s_usb_rows;
    s_app.menu.usb_count = count;
}
#endif

/* The device icons (icons.h) over the cells of the menu layer that hold one: the menu's VT100
 * stores U+E001 to U+E004 and its font has no picture for them. */
static void draw_menu_icons(void)
{
    const RtScreen *const sc = &s_menu_layer.screen;
    const RtSurface *const sf = &s_menu_layer.surface;
    const int cell_h = (sc->rows > 0) ? (sf->height / sc->rows) : 0;
    const size_t cell_bytes = (size_t)s_menu_layer.look.scale_x;

    for (int row = 0; (cell_h > 0) && (row < sc->rows); row++)
    {
        for (int col = 0; col < sc->cols; col++)
        {
            const uint32_t cp = sc->cells[row][col].codepoint;

            if ((cp < ICON_FIRST) || (cp > ICON_LAST))
            {
                continue;
            }
            for (int y = 0; y < cell_h; y++)
            {
                uint8_t *const at = (uint8_t *)sf->pixels + ((size_t)((row * cell_h) + y) * sf->stride) +
                                    ((size_t)col * cell_bytes);
                const uint8_t bits = icon_row(cp, (y * RT_RENDER_TDV_GLYPH_ROWS) / cell_h);

                for (size_t b = 0u; b < cell_bytes; b++)
                {
                    at[b] = (cell_bytes == 1u) ? bits : 0u;
                }
                at[0] = bits;
            }
        }
    }
}

/* The monitor's EDID, read once at start (edid.c), and its report for the F12 menu. */
static Edid s_edid;
static char s_edid_lines[EDID_LINES][EDID_LINE_LEN + 1u];
/* The board's hardware for the F12 menu's Hardware page (board_info.c). */
static char s_hw_lines[BOARD_INFO_LINES][BOARD_INFO_LEN + 1];
static const char *s_hw_rows[BOARD_INFO_LINES];

/* The Hardware page, made again with the status line: the microSD card and the USB devices
   change while the program runs (board_info.c). */
static void update_hw_page(void)
{
    const int count = board_info(s_hw_lines);

    for (int i = 0; i < count; i++)
    {
        s_hw_rows[i] = s_hw_lines[i];
    }
    s_app.menu.hardware = s_hw_rows;
    s_app.menu.hardware_count = count;
}
static const char *s_edid_rows[EDID_LINES];

/* The video mode at start. A mode chosen in the menu (kept in flash) wins. Otherwise from the
 * monitor's EDID (Ronny, 9 December 2026): 720 x 400 at 70 Hz when the monitor lists it (it is
 * not a mode an HDMI monitor must take), else 720 x 480 at 60 Hz, which every HDMI display that
 * takes 60 Hz must take (HDMI 1.4 section 6.3); with no EDID, k_video_mode. Read before the
 * clock is set, as each mode has its own clk_sys (hdmi.c, k_timings). */
static HdmiMode video_mode_at_start(void)
{
    char name[SETTINGS_VIDEO_MAX + 1u];
    HdmiMode mode = k_video_mode;

    if (flash_store_find("video", name, sizeof name) && hdmi_mode_of_name(name, &mode))
    {
        return mode;
    }
    if (s_edid.blocks == 0)
    {
        return k_video_mode;
    }
    return edid_has_720x400_70(&s_edid) ? HDMI_MODE_720X400 : HDMI_MODE_720X480;
}

static bool s_video_wanted; /* s_video_next is to be used: the main loop does it (change_video) */
static HdmiMode s_video_next;

/* Use a video mode: kept in the settings; the main loop changes to it at the start of its next
 * pass. The board restarted for this until 14 December 2026, and the restart took the power of
 * the USB sockets away, with it an ND-120 on an FPGA that ran SINTRAN (Ronny). A monitor that
 * can not show the mode shows nothing; the same keys go on to the next one. */
static void use_video(HdmiMode next)
{
    const char *const name = hdmi_mode_name(next);

    (void)snprintf(s_app.session.settings.video, sizeof s_app.session.settings.video, "%s", name);
    (void)snprintf(s_app.saved.video, sizeof s_app.saved.video, "%s", name);
    if (app_host_settings_save(&s_app, &s_app.saved) != 0)
    {
        LOG(LOG_CAT_MAIN, LOG_ERROR, "video %s: not kept, the next start has the old mode", name);
    }
    s_video_next = next;
    s_video_wanted = true;
}

/* The next (step 1) or the previous (step -1) video mode, round. */
static HdmiMode next_video(int step)
{
    const int count = (int)HDMI_MODE_COUNT;

    const int from = (int)(s_video_wanted ? s_video_next : s_video_mode);

    return (HdmiMode)((((from + step) % count) + count) % count);
}

/* Win+Left and Win+Right: the previous and the next video mode, so a monitor that shows
 * nothing can be stepped on blind (Ronny, 9 December 2026). The Windows key is the HID GUI
 * modifier, RT_MOD_META (usb_keyboard.c, mods_of). */
static bool video_key(const KeyEvent *event)
{
    if ((event->kind != KEY_EVENT_KEY) || ((event->mods & (unsigned)RT_MOD_META) == 0u))
    {
        return false;
    }
    if ((event->host == 'B') && ((event->mods & (unsigned)RT_MOD_SHIFT) == 0u))
    {
        /* Win+B: the status bar on or off, kept as the F12 Screen row keeps it (app.c) */
        app_set_statusbar(&s_app, !s_app.session.settings.statusbar);
        return true;
    }
    if (event->host == (int)RT_HOST_LEFT)
    {
        use_video(next_video(-1));
        return true;
    }
    if (event->host == (int)RT_HOST_RIGHT)
    {
        use_video(next_video(1));
        return true;
    }
    return false;
}

/* The keys that came, to the program (app.c: the terminal, F12 for the menu), and the mouse
   reports to on_mouse, in the order they came. */
static void take_keys(void)
{
    UsbInput input;

    while (next_input(&input))
    {
        const KeyEvent event = input.key;

#if RP2350PC_USB_KEYBOARD
        if (input.is_mouse)
        {
            on_mouse(input.buttons, input.dx, input.dy, NULL);
            continue;
        }
#endif
        if (s_test_shown)
        {
            s_test_shown = false; /* the key only takes the test picture away */
            s_test_ended = true;
            continue;
        }
        if (video_key(&event))
        {
            continue;
        }
#if RP2350PC_DEBUG && RP2350PC_USB_KEYBOARD
        if (debug_key(&event))
        {
            continue;
        }
#endif
        if (s_tek_kept && (event.kind == KEY_EVENT_KEY))
        {
            s_tek_kept = false; /* the key only takes the kept 4014 picture away */
            continue;
        }
        const bool taken = app_event(&s_app, &event);

        /* Space comes from the USB keyboard as a key alone; on a PC the character follows when
           the program did not take the key, and the OPCOM tool reads a page on the character
           only, so on the board it never read one (Ronny, 14 December 2026) */
        if (!taken && (event.kind == KEY_EVENT_KEY) && (event.host == (int)RT_HOST_SPACE) &&
            ((event.mods & ((unsigned)RT_MOD_CTRL | (unsigned)RT_MOD_ALT |
                            (unsigned)RT_MOD_META)) == 0u))
        {
            const KeyEvent typed = {.kind = KEY_EVENT_TEXT, .codepoint = (uint32_t)' '};

            (void)app_event(&s_app, &typed);
        }
    }
}

/* Whole frames a second of a mode: the dot clock (clk_sys / 5, hdmi.h) over the dots of a frame,
 * blanking included. 60 for 640 x 480, 70 for 720 x 400. */
static unsigned frame_hz(const HdmiTiming *t)
{
    const uint32_t dots_across = t->h_front + t->h_sync + t->h_back + (uint32_t)t->width;
    const uint32_t lines = t->v_front + t->v_sync + t->v_back + (uint32_t)t->height;
    const uint64_t dot_hz = ((uint64_t)t->sys_clock_khz * 1000u) / 5u;

    return (unsigned)((dot_hz + ((dots_across * lines) / 2u)) / (dots_across * lines));
}

/* The picture of the terminal, in the middle of the screen; false when it does not fit. */
static bool make_surface(RtTerm *term, const RtLook *look, const HdmiTiming *t,
                         RtSurface *surface)
{
    const size_t stride = (size_t)t->width / 8u;
    int width = 0;
    int height = 0;

    rt_render_size_of(rt_term_cols(term), rt_term_rows(term), RT_MODEL_TDV2200, look, &width,
                      &height);
    if ((width > t->width) || (height > t->height))
    {
        return false;
    }
    /* Whole bytes across, so the left edge is on a byte. */
    const size_t left = (size_t)((t->width - width) / 2) / 8u;
    const size_t top = (size_t)((t->height - height) / 2);

    *surface =
        (RtSurface){&s_picture[(top * stride) + left], width, height, stride, RT_PIXEL_MONO1};
    return true;
}

/* The edge box fits only where the screen has a byte to spare on each side of the text: not in
 * 640 x 480, where 80 columns of 8 dots are the whole width and the text wrote over the box's
 * sides (seen on the board, 9 December 2026). There the box is in the test picture only. */
static bool edge_box_fits(const HdmiTiming *t)
{
    return ((size_t)t->width / 8u) >= ((size_t)RT_MAX_COLS + 2u);
}

/* The edge test: a box one dot wide on the outermost rows and columns of the signal. */
static void draw_edge_box(const HdmiTiming *t)
{
    const size_t stride = (size_t)t->width / 8u;
    uint8_t *const last_row = &s_picture[(size_t)(t->height - 1) * stride];

    memset(s_picture, 0xFF, stride);
    memset(last_row, 0xFF, stride);
    for (int y = 0; y < t->height; y++)
    {
        uint8_t *const row = &s_picture[(size_t)y * stride];

        row[0] |= 0x80u;          /* leftmost dot: the highest bit (RT_PIXEL_MONO1) */
        row[stride - 1u] |= 0x01u; /* rightmost dot */
    }
}

/* A line of ASCII in the band under the terminal picture, which the terminal can not draw over
 * (junk from a line can clear the terminal, the band stays): the status line of app_status.
 * Lined up with the terminal's left edge; the outermost byte at each side is left alone so the
 * edge box stays. Nothing is drawn when the band is lower than a glyph. */
static void draw_band_text(const HdmiTiming *t, const RtSurface *picture, const char *text,
                           const AppLeds *leds)
{
    /* Drawn in place of characters (Ronny, 9 December 2026: "not | but a rendered |", "a
       circle or filled circle", "the | needs to connect the top line and the bottom line"):
       the status line sits in a box as wide as the terminal; each '|' is a bar from the box's
       top line to its bottom line. tx and rx: plain when idle, white on black (" tx ") while
       data moves (Ronny, 10 December 2026: "reverse when on", in place of a lamp circle). */
    const size_t stride = (size_t)t->width / 8u;
    const int band = (t->height - picture->height) / 2;
    const int rows = RT_RENDER_TDV_GLYPH_ROWS;

    if ((text == NULL) || (band < (rows + 2)))
    {
        return;
    }
    const int margin = (band - rows) / 2;          /* lines above and below the text */
    const int top = (t->height - band) + margin;   /* the text's first line */
    const int gap = (margin > 4) ? 3 : (margin - 1); /* text to box line; 0 in a low band */
    const int box_top = top - gap - 1;
    const int box_bottom = top + rows + gap;
    const size_t left = (size_t)((t->width - picture->width) / 2) / 8u;
    const size_t right = left + ((size_t)picture->width / 8u); /* as wide as the terminal */
    const size_t length = strlen(text);
    const bool boxed = gap >= 0;

    /* each character's shape looked up once, not once per row of dots: that took 14 ms, four
       times a second (measured 14 December 2026) */
    const uint8_t *glyphs[APP_STATUS_MAX + 1u];

    for (size_t i = 0u; (i < length) && (i < (sizeof glyphs / sizeof glyphs[0])); i++)
    {
        glyphs[i] = rt_render_tdv_glyph((uint32_t)(uint8_t)text[i]);
    }
    for (int y = boxed ? box_top : top; y <= (boxed ? box_bottom : (top + rows - 1)); y++)
    {
        uint8_t *const line = &s_picture[(size_t)y * stride];
        const int r = y - top; /* glyph row; outside 0..rows-1 above or below the text */

        if (boxed && ((y == box_top) || (y == box_bottom)))
        {
            memset(&line[left], 0xFF, right - left);
            continue;
        }
        memset(&line[left], 0, right - left);
        for (size_t i = 0u; (i < length) && ((left + i) < right) &&
                            (i < (sizeof glyphs / sizeof glyphs[0])); i++)
        {
            const uint8_t *const glyph = glyphs[i];
            const bool in_text = (r >= 0) && (r < rows);

            const uint8_t c = (uint8_t)text[i];

            /* 1-5 an icon, 17-21 the same icon faint (every other dot), as a missing device;
               not 6-16, which hold tab and newline */
            const uint8_t faint = ((r & 1) != 0) ? 0x55u : 0xAAu;

            line[left + i] = ((c >= 1u) && (c <= 5u))
                                 ? (in_text ? icon_row(ICON_FIRST + c - 1u, r) : 0u)
                             : ((c >= 17u) && (c <= 21u))
                                 ? (in_text ? (uint8_t)(icon_row(ICON_FIRST + c - 17u, r) & faint)
                                            : 0u)
                             : (text[i] == '|')                     ? 0x10u
                             : (in_text && (glyph != NULL)) ? glyph[r]
                                                            : 0u;
        }
        for (int k = 0; (leds != NULL) && (k < leds->count); k++)
        {
            /* the lamp's cell is right after its name (app.c part_lamp, " tx "): the blank
               before the name, the name and that cell turn over, inside the box's lines */
            const size_t col = left + (size_t)leds->col[k];

            for (size_t c = col - 3u; (leds->state[k] != RT_LAMP_OFF) && (c <= col) && (c < right);
                 c++)
            {
                line[c] = (uint8_t)~line[c];
            }
        }
        if (boxed)
        {
            line[left] |= 0x80u;      /* the box's left side: the leftmost dot */
            line[right - 1u] |= 0x01u; /* and its right side */
        }
    }
}

/* Room for terminal n (0 the session's, 1 the menu's) at a fixed place in PSRAM, through the
   XIP cache. The two terminals took about 2 x 200 KB of the 520 KB RAM, and the board stopped
   starting when the heap ran out (10 December 2026; Ronny chose "big buffers to PSRAM"). A fixed
   place, not an allocator: the ndterm session defines that later (RtMemory). NULL without
   PSRAM: the terminal is then allocated in RAM as before. */
static void *term_in_psram(int n, size_t *size)
{
    const size_t step = (rt_term_size() + 4095u) & ~(size_t)4095u; /* 4 KB apart */

    *size = 0u;
    if (board_psram()->bytes < (step * 2u))
    {
        return NULL;
    }
    *size = step;
    return board_psram_base() + (step * (size_t)n);
}

#if RP2350PC_DEBUG && RP2350PC_USB_KEYBOARD
/* The PSRAM after the two terminals (term_in_psram) holds the text for files (file_queue.h),
   at most QUEUE_MAX. Without PSRAM there is no queue and the log text is dropped. */
#define QUEUE_MAX (4u * 1024u * 1024u)
#define QUIET_MS  250u /* the line counts as quiet after this long with no byte */

static void make_file_queue(void)
{
    const size_t step = (rt_term_size() + 4095u) & ~(size_t)4095u; /* as term_in_psram */
    const size_t bytes = board_psram()->bytes;
    const size_t left = (bytes > (step * 2u)) ? (bytes - (step * 2u)) : 0u;
    const size_t size = (left > QUEUE_MAX) ? QUEUE_MAX : left;

    file_queue_init((size > 0u) ? (board_psram_base() + (step * 2u)) : NULL, size);
    LOG(LOG_CAT_MAIN, LOG_INFO, "file queue: %u bytes in PSRAM", (unsigned)size);
}

/* Write queued file text only while the line is quiet: no byte has come for QUIET_MS. */
static void file_queue_step(uint32_t now_ms)
{
    static uint32_t s_seen;
    static uint32_t s_seen_ms;
    RtConnStatus line;

    session_status(&s_app.session, &line);
    if ((uint32_t)line.received != s_seen)
    {
        s_seen = (uint32_t)line.received;
        s_seen_ms = now_ms;
    }
    file_queue_poll(now_ms, (now_ms - s_seen_ms) >= QUIET_MS);
}
#endif

/* The menu's VT100 and its 1-bit picture (text_layer_init_in). Without memory the menu is not
   drawn; the terminal still works. */
static void make_menu_layer(void)
{
    const RtCallbacks none = {0};

    size_t size = 0u;
    void *const memory = term_in_psram(1, &size);

    s_menu_term = (memory != NULL) ? rt_term_init(memory, size, RT_MODEL_VT100, NULL, &none)
                                   : rt_term_create(RT_MODEL_VT100, NULL, &none);
    const size_t bytes = text_layer_bytes(s_menu_term, RT_PIXEL_MONO1);
    void *const pixels = (bytes > 0u) ? malloc(bytes) : NULL;

    s_menu_ready = (pixels != NULL) &&
                   text_layer_init_in(&s_menu_layer, s_menu_term, pixels, bytes, RT_PIXEL_MONO1);
    LOG(LOG_CAT_MAIN, s_menu_ready ? LOG_INFO : LOG_ERROR, "menu: layer %s, %u bytes",
        s_menu_ready ? "made" : "NOT made (memory)", (unsigned)bytes);
}

/* The terminal's own picture, the size of the largest terminal picture (80 x 25 cells of the
 * TDV font, 8 x 14). The terminal is drawn here, never straight into the HDMI picture, and
 * compose() copies it across with the menu box in place: HDMI never sees the terminal where the
 * box is. Before (Ronny, 8 December 2026: "the text behind it shows just before its redrawn"):
 * the rows under the box were drawn into the HDMI picture first and the box copied over them
 * after, and HDMI sent what was there in between. */
#define TERM_PICTURE_BYTES ((80u * 8u / 8u) * (25u * 14u))
static uint8_t s_term_pixels[TERM_PICTURE_BYTES];
static RtSurface s_term_surface;

/* The TD720 graphics picture over the text (Ronny, 10 December 2026: "of course I want that").
   How the TDV 2200 mixes the two pictures is not known; RetroCore ORs them, an assumption
   (docs/c/tektronix.md), so the lit dots are ORed into the text here. The 720 x 336 picture is
   scaled to the terminal area (nearest dot); its row 0 is the bottom (rt_tek.h). */
static uint32_t s_gfx_sum;     /* sum of the picture at the last paint; 0: empty */


// clang-format off
/* The pointer: an arrow, 8 dots wide, 11 high, its tip at the top left (XORed in, so it shows
   on lit dots too). */
static const uint8_t k_pointer[11] = {
    0x80u, 0xC0u, 0xE0u, 0xF0u, 0xF8u, 0xFCu, 0xFEu, 0xF8u, 0xD8u, 0x8Cu, 0x0Cu,
};
// clang-format on

/* XOR the pointer into composed row y. */
static void pointer_row(uint8_t *row, int y)
{
    const int line = y - s_pointer_y;
    const int byte = s_pointer_x >> 3;
    const int shift = s_pointer_x & 7;
    const int row_bytes = s_surface.width / 8;

    if (!s_pointer_shown || (line < 0) || (line >= (int)sizeof k_pointer))
    {
        return;
    }
    row[byte] ^= (uint8_t)(k_pointer[line] >> shift);
    if ((shift != 0) && ((byte + 1) < row_bytes))
    {
        row[byte + 1] ^= (uint8_t)(k_pointer[line] << (8 - shift));
    }
}
/* The graphics picture at the size of the terminal area, 1 bit a pixel, drawn by the library
   (rt_td720_paint) only when the picture changes; compose ORs its rows in. The board's own
   stretch took one dot per pixel, rounded down, so dot 719 (the right wall) was never drawn
   (Ronny, 11 December 2026, screenshots 8-10); the library lights a pixel when any dot it covers
   is lit. Allocated at the first picture; NULL: no memory, no graphics shown. */
static uint8_t *s_gfx_pixels;
static RtSurface s_gfx_surface;
/* The picture is the VT100's 4014 one: it stands in place of the text (xterm shows its Tektronix
   window so), where the TD720 one is mixed with the text. */
static bool s_gfx_opaque;

/* How often the 4014 picture is looked at for a change. It is 100 KB in PSRAM, so not at every
   paint: the line must be read meanwhile. */
#define TEK_LOOK_MS 200u

/* The 4014 picture to show: while its mode is on, and after it until a key or a button unless
   the settings say "tekshow = live"; NULL: the text screen (as paint_graphics of ndtermx). */
static const RtTek4014 *tek_shown(const RtTerm *term)
{
    static bool s_was_on;
    const bool on = rt_term_tek4014(term) != NULL;

    if (on)
    {
        s_tek_kept = false;
    }
    else if (s_was_on)
    {
        s_tek_kept = !s_app.session.settings.tek_live;
    }
    s_was_on = on;
    return (on || s_tek_kept) ? rt_term_tek4014_picture(term) : NULL;
}

/* A sum that changes when the 4014 picture changes, taken every TEK_LOOK_MS; never 0, as an
   empty 4014 picture still covers the text. */
static uint32_t tek_sum(const RtTek4014 *tek, uint32_t now_ms)
{
    static uint32_t s_sum = 1u;
    static uint32_t s_next_ms;

    if (now_ms >= s_next_ms)
    {
        uint32_t sum = 0u;

        s_next_ms = now_ms + TEK_LOOK_MS;
        for (int y = 0; y < RT_TEK4014_HEIGHT; y++)
        {
            for (size_t x = 0u; x < RT_TEK4014_ROW_BYTES; x += sizeof(uint32_t))
            {
                uint32_t word;

                memcpy(&word, &tek->dots[y][x], sizeof word);
                sum = ((sum << 5u) | (sum >> 27u)) + word;
            }
        }
        s_sum = sum | 1u;
    }
    return s_sum;
}

/* A sum that changes when the picture changes (rotate and add, over all 30 KB). */
static uint32_t gfx_sum(const RtTd720 *board)
{
    uint32_t sum = 0u;

    for (int y = 0; y < RT_TD720_HEIGHT; y++)
    {
        for (int x = 0; x < RT_TD720_ROW_BYTES; x++)
        {
            sum = ((sum << 5u) | (sum >> 27u)) + board->dots[y][x];
        }
    }
    return sum;
}

/* Draw the picture into s_gfx_surface (the terminal area's size): the 4014's when there is one,
   else the board's. */
static void gfx_draw(const RtTd720 *board, const RtTek4014 *tek)
{
    const size_t stride = (size_t)s_surface.width / 8u;
    const size_t bytes = stride * (size_t)s_surface.height;

    if ((s_gfx_pixels == NULL) || (s_gfx_surface.width != s_surface.width) ||
        (s_gfx_surface.height != s_surface.height))
    {
        free(s_gfx_pixels);
        s_gfx_pixels = malloc(bytes);
        if (s_gfx_pixels == NULL)
        {
            LOG(LOG_CAT_MAIN, LOG_WARN, "gfx: no memory for %lu bytes", (unsigned long)bytes);
            return;
        }
        s_gfx_surface = (RtSurface){.pixels = s_gfx_pixels, .width = s_surface.width,
                                    .height = s_surface.height, .stride = stride,
                                    .format = RT_PIXEL_MONO1};
    }
    const RtRect area = {0, 0, s_surface.width, s_surface.height};

    if (tek != NULL)
    {
        const uint64_t start_us = time_us_64();

        rt_tek4014_paint(tek, &s_gfx_surface, area, 0xFFFFFFFFu, 0xFF000000u);
        LOG(LOG_CAT_MAIN, LOG_DEBUG, "gfx: 4014 picture drawn in %lu us",
            (unsigned long)(time_us_64() - start_us));
        return;
    }
    rt_td720_paint(board, &s_gfx_surface, area, 0xFFFFFFFFu, 0xFF000000u);
}

/* The picture's row y into one composed row: in place of the text (s_gfx_opaque) or ORed in. */
static void gfx_row(uint8_t *row, int y)
{
    const uint8_t *const from = s_gfx_pixels + ((size_t)y * s_gfx_surface.stride);

    if ((s_gfx_pixels == NULL) || (y >= s_gfx_surface.height))
    {
        return;
    }
    if (s_gfx_opaque)
    {
        memcpy(row, from, s_gfx_surface.stride);
        return;
    }
    for (size_t x = 0u; x < s_gfx_surface.stride; x++)
    {
        row[x] |= from[x];
    }
}

/* The terminal's picture into its place in the HDMI picture, row by row; on the rows of the menu
   box the box's bytes in place of the terminal's, so no byte of the HDMI picture ever holds the
   terminal where the box is. A cell of the TDV font is 8 pixels across (text_layer.c,
   LED_CELL_W) times scale_x: whole bytes in RT_PIXEL_MONO1. The menu layer's cells are as high
   as the terminal's (both the TDV font), so its pixel rows are the terminal's. The graphics
   picture (gfx: there is one) goes in before the box. */
static void compose(bool menu_open, bool gfx, int y_first, int y_end)
{
    /* each row is made here and copied into the shown picture in one go: core 1 reads that
       picture while this runs, and a row seen half made (text without its graphics or without
       the pointer) flickered when the mouse moved (Ronny, 11 December 2026) */
    uint8_t made[1024 / 8];
    const size_t row_bytes = (size_t)s_surface.width / 8u;
    int r0 = 0;
    int r1 = -1;
    int c0 = 0;
    int c1 = -1;
    const bool box = menu_open && text_layer_box(&s_menu_layer, &r0, &r1, &c0, &c1);
    const RtSurface *const layer = &s_menu_layer.surface;
    const int cell_h = box ? (layer->height / s_menu_layer.screen.rows) : 1;
    const size_t cell_bytes = (size_t)s_menu_layer.look.scale_x;
    const size_t first = box ? ((size_t)c0 * cell_bytes) : 0u;
    size_t count = box ? (((size_t)(c1 - c0) + 1u) * cell_bytes) : 0u;

    count = ((first + count) <= row_bytes) ? count : 0u;
    if (row_bytes > sizeof made)
    {
        return; /* wider than any video mode of hdmi.c */
    }
    y_first = (y_first < 0) ? 0 : y_first;
    y_end = (y_end > s_surface.height) ? s_surface.height : y_end;
    for (int y = y_first; y < y_end; y++)
    {
        uint8_t *const to = made;
        const uint8_t *const from = s_term_pixels + ((size_t)y * s_term_surface.stride);
        const bool on_box = box && (count > 0u) && (y >= (r0 * cell_h)) &&
                            (y < ((r1 + 1) * cell_h)) && (y < layer->height);

        memcpy(to, from, row_bytes);
        if (gfx)
        {
            gfx_row(to, y);
        }
        if (on_box)
        {
            /* the menu box covers text and graphics */
            const uint8_t *const menu = (const uint8_t *)layer->pixels + ((size_t)y * layer->stride);

            memcpy(&to[first], &menu[first], count);
        }
        pointer_row(to, y); /* over all, the menu too */
        memcpy((uint8_t *)s_surface.pixels + ((size_t)y * s_surface.stride), made, row_bytes);
    }
}

/* Draw what changed: the menu layer only when the menu changed (a key in it, opening, closing),
 * the terminal's changed rows into its own picture, then compose() into the HDMI picture. */
static void paint(uint32_t now_ms)
{
    RtTerm *const term = s_app.session.term;
    const bool menu_open = s_app.menu.open && s_menu_ready;
    const bool box_new = s_app.menu_changed || (menu_open != s_menu_shown);

    s_app.saver_width = s_surface.width; /* the logo saver moves in the terminal area, */
    s_app.saver_height = s_surface.height; /* which a video mode change resizes */
    if (s_app.picture_on)
    {
        return; /* the picture stays in the HDMI picture until a key (files_picture) */
    }
    if (s_app.picture_ended)
    {
        /* the picture filled the HDMI picture: black again, the edge box, then the terminal
           in full (the status band comes with the next paint_status) */
        const HdmiTiming *const timing = hdmi_timing(s_video_mode);

        s_app.picture_ended = false;
        memset(s_picture, 0, ((size_t)timing->width / 8u) * (size_t)timing->height);
        if (k_edge_box && edge_box_fits(timing))
        {
            draw_edge_box(timing);
        }
        s_repaint_all = true;
        s_gfx_sum = 0u;
    }
    if (s_app.saver_ended)
    {
        s_app.saver_ended = false;
        s_repaint_all = true; /* the saver drew over the picture: copy the terminal in full */
    }
    if (s_app.saver.on)
    {
        /* the saver in place of the terminal (saver.h), a new picture at each of its steps */
        static uint32_t s_saver_drawn;

        if ((s_app.saver.steps == s_saver_drawn) && !s_pointer_moved && !s_app.menu_changed)
        {
            return;
        }
        s_saver_drawn = s_app.saver.steps;
        s_pointer_moved = false;
        s_app.menu_changed = false;
        /* the saver on black, each row made whole and copied in one go (as compose) */
        uint8_t made[1024 / 8];
        const int row_bytes = s_surface.width / 8;

        for (int y = 0; (y < s_surface.height) && (row_bytes <= (int)sizeof made); y++)
        {
            memset(made, 0, (size_t)row_bytes);
            saver_row(&s_app.saver, y, made, row_bytes);
            memcpy((uint8_t *)s_surface.pixels + ((size_t)y * s_surface.stride), made,
                   (size_t)row_bytes);
        }
        s_gfx_sum = 0u; /* the graphics come back after it */
        return;
    }
    if (s_app.model_changed || s_repaint_all)
    {
        s_app.model_changed = false;
        s_repaint_all = false;
        memset(&s_screen, 0, sizeof s_screen);
        memset(&s_painter, 0, sizeof s_painter);
    }
    s_app.menu_changed = false;
    const bool term_new = rt_term_copy(term, &s_screen);
    /* The cursor and blinking text change with time alone, with no change on the screen: paint
       again when rt_render_next said they would (rt_render.h: cursor half a second, text one
       second). Without this the cursor stood still after the last change. */
    const bool blink_due = now_ms >= s_blink_due_ms;
    const RtTd720 *const board = rt_term_graphics(term);
    const RtTek4014 *const tek = tek_shown(term);
    const uint32_t sum = (tek != NULL)     ? tek_sum(tek, now_ms)
                         : (board != NULL) ? gfx_sum(board)
                                           : 0u;
    const bool gfx = sum != 0u; /* 0: an empty board, nothing to OR */
    const bool gfx_new = (sum != s_gfx_sum) || (s_gfx_opaque != (tek != NULL));

    s_gfx_sum = sum;
    s_gfx_opaque = tek != NULL;
    if (gfx_new && gfx)
    {
        gfx_draw(board, tek); /* once per change, not per frame */
    }
    const bool pointer_new = s_pointer_moved;
    static int s_pointer_drawn_y = -100; /* the top row of the pointer as last drawn */

    s_pointer_moved = false;
    if (!term_new && !box_new && !blink_due && !gfx_new && !pointer_new)
    {
        return;
    }
    if (pointer_new && !term_new && !box_new && !blink_due && !gfx_new)
    {
        /* only the pointer moved: the rows under its old place and its new one */
        const int rows = (int)sizeof k_pointer;

        compose(menu_open, gfx, s_pointer_drawn_y, s_pointer_drawn_y + rows);
        compose(menu_open, gfx, s_pointer_y, s_pointer_y + rows);
        s_pointer_drawn_y = s_pointer_y;
        return;
    }
    if (box_new && menu_open)
    {
        text_layer_paint_menu(&s_menu_layer, &s_app);
        draw_menu_icons();
    }
    const RtLook look = rt_render_look(s_screen.model);
    const RtPaint job = {.now_ms = now_ms};

    (void)rt_render_paint(&s_painter, &s_screen, &look, &s_term_surface, &job);
    const uint32_t wait_ms = rt_render_next(&s_screen, now_ms);

    s_blink_due_ms = (wait_ms == UINT32_MAX) ? UINT32_MAX : (now_ms + wait_ms);
    compose(menu_open, gfx, 0, s_surface.height);
    s_pointer_drawn_y = s_pointer_y;
    s_menu_shown = menu_open;
}

/* The status line of app.c in the band under the terminal. */
static void paint_status(const HdmiTiming *timing);
#if RP2350PC_DEBUG && RP2350PC_USB_KEYBOARD
static const HdmiTiming *s_format_timing; /* for format_progress */

/* The card is formatted (main loop stopped meanwhile): a bar on the status line (Ronny,
   10 December 2026: "we need maybe a progress bar"). */
static void format_progress(uint32_t done, uint32_t total)
{
    const uint32_t percent = (total == 0u) ? 0u : ((done * 100u) / total);
    const uint32_t shown = (percent > 99u) ? 99u : percent;
    char bar[21];

    for (uint32_t i = 0u; i < 20u; i++)
    {
        bar[i] = (i < (shown / 5u)) ? '#' : '.';
    }
    bar[20] = '\0';
    (void)snprintf(s_notice, sizeof s_notice, " Formatting SD [%s] %lu%%", bar,
                   (unsigned long)shown);
    s_notice_until_ms = to_ms_since_boot(get_absolute_time()) + 3000u;
    paint_status(s_format_timing);
}

/* F12 Files, Format SD card, answered Yes. */
static void format_card(const HdmiTiming *timing)
{
    s_format_timing = timing;
    format_progress(0u, 1u);
    const bool ok = usb_storage_sd_format(format_progress) == 0;

    (void)snprintf(s_notice, sizeof s_notice, ok ? " SD card formatted FAT32"
                                                 : " SD card format FAILED (see log)");
    s_notice_until_ms = to_ms_since_boot(get_absolute_time()) + 5000u;
}
#endif

#if RP2350PC_DEBUG && RP2350PC_USB_KEYBOARD
/* "sd raw single N" / "sd raw multi N": write N blocks (a pattern with the block number in it)
   at block 1000000 on, one CMD24 each or one CMD25 per 32, read every one back and compare.
   Wipes those blocks: only on a card that is to be formatted (Ronny, 10 December 2026). */
static void sd_raw_test(bool multi, unsigned long count)
{
    static uint8_t data[32u * 512u];
    static uint8_t back[512];
    const uint32_t first = 1000000u;
    unsigned long bad = 0u;
    unsigned long failed_writes = 0u;
    const uint32_t start_ms = to_ms_since_boot(get_absolute_time());

    count = (count > 32768u) ? 32768u : count;
    for (unsigned long done = 0u; done < count; done += 32u)
    {
        const uint32_t run = ((count - done) < 32u) ? (uint32_t)(count - done) : 32u;

        for (uint32_t b = 0u; b < run; b++)
        {
            for (int i = 0; i < 512; i++)
            {
                data[(b * 512u) + (uint32_t)i] = (uint8_t)((first + done + b) + (uint32_t)i);
            }
        }
        if (multi)
        {
            if (board_sd_write_blocks(first + (uint32_t)done, data, run, NULL) != 0)
            {
                failed_writes++;
                LOG(LOG_CAT_MAIN, LOG_INFO, "sd raw: run at %lu: %s", first + done,
                    board_sd_failed());
            }
        }
        else
        {
            for (uint32_t b = 0u; b < run; b++)
            {
                if (board_sd_write(first + (uint32_t)done + b, &data[b * 512u]) != 0)
                {
                    failed_writes++;
                    LOG(LOG_CAT_MAIN, LOG_INFO, "sd raw: block %lu: %s", first + done + b,
                        board_sd_failed());
                }
            }
        }
        for (uint32_t b = 0u; b < run; b++)
        {
            if ((board_sd_read(first + (uint32_t)done + b, back) != 0) ||
                (memcmp(back, &data[b * 512u], 512u) != 0))
            {
                bad++;
            }
        }
        if (failed_writes > 10u)
        {
            break;
        }
    }
    LOG(LOG_CAT_MAIN, LOG_INFO, "sd raw %s: %lu blocks, %lu failed writes, %lu read back wrong, "
        "%lu ms", multi ? "multi" : "single", count, failed_writes, bad,
        (unsigned long)(to_ms_since_boot(get_absolute_time()) - start_ms));
}

/* A command from the PC over USB-PGM1 (usb_log_device_take_command; src/c/tools/rp2350pc_log.py
   --send): the board is tested without its keys (Ronny, 10 December 2026). Answers go to
   the log. */
/* The rows of a screen copy to the log, as ASCII ('?' for any other character). */
static void log_screen(const char *what, const RtScreen *screen)
{
    char row[RT_MAX_COLS + 1];

    LOG(LOG_CAT_MAIN, LOG_INFO, "%s: %d x %d", what, screen->cols, screen->rows);
    for (int r = 0; r < screen->rows; r++)
    {
        int end = 0;

        for (int c = 0; (c < screen->cols) && (c < RT_MAX_COLS); c++)
        {
            const uint32_t u = rt_cell_unicode(&screen->cells[r][c]);

            /* box lines (U+2500..U+257F) as - | +, so the menu's frame reads in the log */
            row[c] = (u == 0u)                       ? ' '
                     : ((u >= 0x20u) && (u <= 0x7Eu)) ? (char)u
                     : ((u == 0x2500u) || (u == 0x2550u)) ? '-'
                     : ((u == 0x2502u) || (u == 0x2551u)) ? '|'
                     : ((u >= 0x2500u) && (u <= 0x257Fu)) ? '+'
                                                          : '?';
            end = (row[c] != ' ') ? (c + 1) : end;
        }
        row[end] = '\0';
        LOG(LOG_CAT_MAIN, LOG_INFO, "%s %02d|%s", what, r + 1, row);
    }
}

/* A key by name, as the USB keyboard gives it: "f12", "return", "esc", "up", ..., with
   "ctrl-", "alt-", "shift-" in front; one letter or digit alone is that key. */
static bool key_of_name(const char *name, KeyEvent *event)
{
    static const struct
    {
        const char *name;
        int host;
    } k_names[] = {
        {"return", RT_HOST_RETURN}, {"enter", RT_HOST_RETURN}, {"esc", RT_HOST_ESCAPE},
        {"tab", RT_HOST_TAB},       {"backspace", RT_HOST_BACKSPACE}, {"space", RT_HOST_SPACE},
        {"up", RT_HOST_UP},         {"down", RT_HOST_DOWN},   {"left", RT_HOST_LEFT},
        {"right", RT_HOST_RIGHT},   {"home", RT_HOST_HOME},   {"end", RT_HOST_END},
        {"pgup", RT_HOST_PAGEUP},   {"pgdn", RT_HOST_PAGEDOWN}, {"ins", RT_HOST_INSERT},
        {"del", RT_HOST_DELETE},    {"print", RT_HOST_PRINT},
    };
    unsigned mods = 0u;

    memset(event, 0, sizeof *event);
    for (bool more = true; more;)
    {
        more = false;
        if (strncmp(name, "ctrl-", 5u) == 0)
        {
            mods |= (unsigned)RT_MOD_CTRL;
            name += 5;
            more = true;
        }
        else if (strncmp(name, "alt-", 4u) == 0)
        {
            mods |= (unsigned)RT_MOD_ALT;
            name += 4;
            more = true;
        }
        else if (strncmp(name, "shift-", 6u) == 0)
        {
            mods |= (unsigned)RT_MOD_SHIFT;
            name += 6;
            more = true;
        }
        else if (strncmp(name, "win-", 4u) == 0)
        {
            mods |= (unsigned)RT_MOD_META; /* the Windows key, as usb_keyboard.c sets it */
            name += 4;
            more = true;
        }
    }
    event->kind = KEY_EVENT_KEY;
    event->mods = mods;
    if ((name[0] == 'f') && (name[1] >= '1') && (name[1] <= '9'))
    {
        const long n = strtol(&name[1], NULL, 10);

        if ((n >= 1) && (n <= 12))
        {
            event->host = RT_HOST_F1 + (int)(n - 1);
            return true;
        }
    }
    for (size_t i = 0u; i < (sizeof k_names / sizeof k_names[0]); i++)
    {
        if (strcmp(name, k_names[i].name) == 0)
        {
            event->host = k_names[i].host;
            return true;
        }
    }
    if ((name[0] != '\0') && (name[1] == '\0'))
    {
        /* as usb_keyboard.c: a letter or digit with CTRL/ALT is a key (upper case), else text */
        const char c = name[0];

        if (mods != 0u)
        {
            event->host = ((c >= 'a') && (c <= 'z')) ? (c - 'a' + 'A') : c;
            return true;
        }
        event->kind = KEY_EVENT_TEXT;
        event->codepoint = (uint32_t)(uint8_t)c;
        return true;
    }
    return false;
}

/* A part of a file into the terminal, as bytes from the host (play, plot). */
static void feed_chunk(void *context, const uint8_t *data, size_t length)
{
    (void)context;
    rt_term_feed(s_app.session.term, data, length);
}

/* "put NAME", "hex ..." lines, "end": a file sent from the PC onto the card or stick (src/c/tools/
   rp2350pc_log.py --put); each hex line is answered "put: N bytes" so the PC sends the next. */
static long s_put_bytes = -1; /* -1: no put going on */
static uint32_t s_put_last_ms; /* when the last line of the put came */

/* A put that gets no line for this long is closed by itself: a PC program that stopped halfway
   left the file open, and while it was open the board refused every other file (get, rm,
   Kermit, the log to the card; seen 20 December 2026). */
#define PUT_IDLE_MS 10000u

/* Close the put's file, with why; nothing when no put is going on. */
static void put_close(const char *why)
{
    if (s_put_bytes < 0)
    {
        return;
    }
    LOG(LOG_CAT_MAIN, LOG_INFO, "put: %s, %ld bytes, close %d", why, s_put_bytes,
        usb_storage_close());
    s_put_bytes = -1;
}

/* From the main loop: give up a put that has gone quiet. */
static void put_poll(uint32_t now_ms)
{
    if ((s_put_bytes >= 0) && ((now_ms - s_put_last_ms) > PUT_IDLE_MS))
    {
        put_close("given up, no data for 10 s");
    }
}

static void put_hex(const char *hex)
{
    uint8_t data[48];
    size_t n = 0u;

    for (; (hex[0] != '\0') && (hex[1] != '\0') && (n < sizeof data); hex += 2)
    {
        char two[3] = {hex[0], hex[1], '\0'};

        data[n++] = (uint8_t)strtoul(two, NULL, 16);
    }
    if ((s_put_bytes < 0) || (usb_storage_write(data, n) != 0))
    {
        LOG(LOG_CAT_MAIN, LOG_INFO, "put: FAILED (no put going on, or the write failed)");
        return;
    }
    s_put_bytes += (long)n;
    s_put_last_ms = to_ms_since_boot(get_absolute_time());
    LOG(LOG_CAT_MAIN, LOG_INFO, "put: %ld bytes", s_put_bytes);
}

/* "get NAME": a file of the card or stick to the PC through the log, 48 bytes a line
   ("got <offset> <hex>"), a few lines per pass and only while the PC keeps up (the log
   device keeps 8 KB of unconfirmed lines; more would be dropped). rp2350pc_log.py --get. */
static char s_get_name[96]; /* as long as a command line */
static uint32_t s_get_at;
static bool s_get_going;

static void get_poll(void)
{
    /* 48 bytes: 96 hex digits, the offset and the time stamp stay inside one log line of 160
       bytes (debug_log.c LINE_BYTES); 64 bytes were cut off once the numbers grew (measured
       10 December 2026) */
    uint8_t data[48];
    char hex[2u * sizeof data + 1u];

    for (int i = 0; s_get_going && (i < 4) && (usb_log_device_unconfirmed() < 16u); i++)
    {
        const long n = usb_storage_read_at(s_get_name, s_get_at, data, sizeof data);

        if ((n < 0) && (s_get_at == 0u) && !usb_storage_exists(s_get_name) &&
            usb_storage_is_ready())
        {
            LOG(LOG_CAT_MAIN, LOG_WARN, "get: no file %s", s_get_name);
            s_get_going = false;
            return;
        }
        if (n < 0)
        {
            return; /* busy now (the log being written): again next pass */
        }
        if (n == 0)
        {
            LOG(LOG_CAT_MAIN, LOG_INFO, "get: end %s %lu bytes", s_get_name,
                (unsigned long)s_get_at);
            s_get_going = false;
            return;
        }
        for (long k = 0; k < n; k++)
        {
            (void)snprintf(&hex[2 * k], 3u, "%02x", data[k]);
        }
        LOG(LOG_CAT_MAIN, LOG_INFO, "got %lu %s", (unsigned long)s_get_at, hex);
        s_get_at += (uint32_t)n;
    }
}

/* A file fed at the speed of a line, 10 bits a byte (8 data, start and stop): "plot FILE BAUD"
   into the terminal, drawn slowly as on a real line (Ronny, 11 December 2026), or the Files
   page's Send to the line, which then never runs ahead of the line. A pass feeds what is due
   by the clock, 256 bytes at most. */
static char s_stream_name[USB_STORAGE_PATH_MAX];
static int s_stream_drive;
static bool s_stream_to_line;  /* to the host; else into the terminal, inside US..CAN */
static uint32_t s_stream_at;
static uint32_t s_stream_bps;  /* bytes a second; 0 = nothing going on */
static uint32_t s_stream_start_ms;

static void stream_start(int drive, const char *name, unsigned long baud, bool to_line)
{
    static const uint8_t k_us = 0x1Fu;

    (void)snprintf(s_stream_name, sizeof s_stream_name, "%s", name);
    s_stream_drive = drive;
    s_stream_to_line = to_line;
    s_stream_at = 0u;
    s_stream_bps = (uint32_t)((baud >= 50u) ? (baud / 10u) : 960u);
    s_stream_start_ms = to_ms_since_boot(get_absolute_time());
    if (!to_line)
    {
        rt_term_feed(s_app.session.term, &k_us, 1u); /* graphics mode (docs/c/tektronix.md) */
    }
    LOG(LOG_CAT_MAIN, LOG_INFO, "%s: start %s at %lu baud", to_line ? "send" : "plot", name, baud);
}

static void stream_poll(uint32_t now_ms)
{
    static const uint8_t k_can = 0x18u;
    uint8_t data[256];

    if (s_stream_bps == 0u)
    {
        return;
    }
    const uint64_t due = ((uint64_t)(now_ms - s_stream_start_ms) * s_stream_bps) / 1000u;

    if (due <= s_stream_at)
    {
        return;
    }
    const size_t want =
        ((due - s_stream_at) < sizeof data) ? (size_t)(due - s_stream_at) : sizeof data;
    const long n = usb_storage_read_on(s_stream_drive, s_stream_name, s_stream_at, data, want);

    if (n < 0)
    {
        return; /* busy now (the log being written): again next pass */
    }
    if (n == 0)
    {
        if (!s_stream_to_line)
        {
            rt_term_feed(s_app.session.term, &k_can, 1u); /* the end: back to text */
        }
        LOG(LOG_CAT_MAIN, LOG_INFO, "%s: end %s %lu bytes", s_stream_to_line ? "send" : "plot",
            s_stream_name, (unsigned long)s_stream_at);
        s_stream_bps = 0u;
        return;
    }
    if (s_stream_to_line)
    {
        session_send(&s_app.session, data, (size_t)n);
    }
    else
    {
        rt_term_feed(s_app.session.term, data, (size_t)n);
    }
    s_stream_at += (uint32_t)n;
}

/* A plot file into the terminal at once, inside US..CAN; the bytes fed, or -1. */
static long plot_now(int drive, const char *name)
{
    static const uint8_t k_us = 0x1Fu;
    static const uint8_t k_can = 0x18u;
    uint8_t data[512];
    uint32_t at = 0u;
    long n = 0;

    rt_term_feed(s_app.session.term, &k_us, 1u);
    for (;;)
    {
        n = usb_storage_read_on(drive, name, at, data, sizeof data);
        if (n <= 0)
        {
            break;
        }
        rt_term_feed(s_app.session.term, data, (size_t)n);
        at += (uint32_t)n;
    }
    rt_term_feed(s_app.session.term, &k_can, 1u);
    return (n < 0) ? -1 : (long)at;
}

/* The drive the commands and the Files page start on: the one in use (setting "storage"). */
static int drive_in_use(void)
{
    const int drive = usb_storage_drive_in_use();

    return (drive < 0) ? USB_STORAGE_STICK : drive;
}

/* ---- Kermit send and receive (shared/ui/kermit.c; Ronny, 11 December 2026) ----
   The engine takes the line's bytes through the session's receive tap while a transfer runs;
   with the setting kermitauto on, the tap also scans for the host's Send-Init and starts a
   receive by itself (RetroTerm TerminalSession.ScanForKermitSendInit). A received file goes
   in the folder DOWNLOADS of the "Save files to" drive (made when not there); a sent file is read from the Files page's drive. */

static Kermit s_kermit;        /* about 7.7 KB: static, never on the 8 KB stack */
static KermitScan s_kermit_scan;
static bool s_kermit_on;       /* a transfer runs */
static int s_kermit_drive;     /* drive of the file being sent */
static char s_kermit_path[USB_STORAGE_PATH_MAX];
static bool s_kermit_writing;  /* a received file is open (usb_storage_create) */
static bool s_kermit_cdc;      /* the transfer runs over the USB-PGM1 log port, not the line */

static uint32_t kermit_now(void)
{
    return to_ms_since_boot(get_absolute_time());
}

static void kermit_send_bytes(void *context, const uint8_t *bytes, size_t length)
{
    (void)context;
    if (s_kermit_cdc)
    {
        usb_log_device_raw_write(bytes, length);
        return;
    }
    session_send(&s_app.session, bytes, length);
}

/* The PC's bytes in raw mode (board command "kermit cdc ..."): to the engine. */
static void kermit_cdc_rx(void *context, const uint8_t *bytes, size_t length)
{
    (void)context;
    if (s_kermit_on)
    {
        kermit_feed(&s_kermit, bytes, length, kermit_now());
    }
}

static bool kermit_open_read(void *context, const char *name, uint32_t *size)
{
    uint8_t probe;

    (void)context;
    (void)snprintf(s_kermit_path, sizeof s_kermit_path, "%s", name);
    if (usb_storage_read_on(s_kermit_drive, s_kermit_path, 0u, &probe, 1u) < 0)
    {
        return false;
    }
    /* the size is the end found by reading: no size call by path exists in usb_storage.h */
    uint32_t at = 0u;
    uint8_t chunk[256];
    long n = 0;

    while ((n = usb_storage_read_on(s_kermit_drive, s_kermit_path, at, chunk, sizeof chunk)) > 0)
    {
        at += (uint32_t)n;
    }
    *size = at;
    return true;
}

static int kermit_read(void *context, uint32_t offset, uint8_t *buffer, size_t cap)
{
    (void)context;
    const long n = usb_storage_read_on(s_kermit_drive, s_kermit_path, offset, buffer, cap);

    return (n < 0) ? -1 : (int)n;
}

/* A name from the host made safe for FAT: letters, digits, '.', '-', '_' only. A file of that
   name already there is not replaced: "-1" .. "-9" goes before the extension. */
static bool kermit_open_write(void *context, const char *name)
{
    char clean[64];
    size_t n = 0u;

    (void)context;
    for (const char *c = name; (*c != '\0') && (n < (sizeof clean - 3u)); c++)
    {
        const bool ok = ((*c >= 'A') && (*c <= 'Z')) || ((*c >= 'a') && (*c <= 'z')) ||
                        ((*c >= '0') && (*c <= '9')) || (*c == '.') || (*c == '-') ||
                        (*c == '_');

        clean[n++] = ok ? *c : '_';
    }
    clean[n] = '\0';
    if (n == 0u)
    {
        (void)snprintf(clean, sizeof clean, "KERMIT.DAT");
    }
    if (usb_storage_folder(USB_STORAGE_DOWNLOADS) != 0)
    {
        LOG(LOG_CAT_MAIN, LOG_ERROR, "kermit: could not make the folder %s",
            USB_STORAGE_DOWNLOADS);
        return false; /* the folder is made before the file (Ronny, 11 December 2026) */
    }
    (void)snprintf(s_kermit_path, sizeof s_kermit_path, "%s/%s", USB_STORAGE_DOWNLOADS, clean);
    for (int i = 1; (i <= 9) && usb_storage_exists(s_kermit_path); i++)
    {
        const char *const dot = strrchr(clean, '.');
        const int stem = (dot != NULL) ? (int)(dot - clean) : (int)strlen(clean);

        (void)snprintf(s_kermit_path, sizeof s_kermit_path, "%s/%.*s-%d%s",
                       USB_STORAGE_DOWNLOADS, stem, clean, i, (dot != NULL) ? dot : "");
    }
    s_kermit_writing = usb_storage_create(s_kermit_path) == 0;
    LOG(LOG_CAT_MAIN, LOG_INFO, "kermit: receive %s as %s on %s: %s", name, s_kermit_path,
        usb_storage_drive_name(), s_kermit_writing ? "open" : "could not make it");
    return s_kermit_writing;
}

static void kermit_write(void *context, const uint8_t *data, size_t length)
{
    (void)context;
    if (s_kermit_writing && (usb_storage_write(data, length) != 0))
    {
        LOG(LOG_CAT_MAIN, LOG_ERROR, "kermit: write to %s failed", s_kermit_path);
    }
}

static void kermit_close(void *context)
{
    (void)context;
    if (s_kermit_writing)
    {
        (void)usb_storage_close(); /* a failed close is logged by usb_storage */
        s_kermit_writing = false;
    }
}

static void kermit_said(void *context, const char *what, const char *name)
{
    char text[MENU_MESSAGE_MAX + 1u];

    (void)context;
    (void)snprintf(text, sizeof text, "Kermit: %s %s", what, (name != NULL) ? name : "");
    LOG(LOG_CAT_MAIN, LOG_INFO, "%s", text);
    menu_message(&s_app.menu, text);
}

static void kermit_file_starting(void *context, const char *name)
{
    kermit_said(context, "file", name);
}

static void kermit_file_completed(void *context, const char *name)
{
    kermit_said(context, "done", name);
}

static void kermit_transfer_completed(void *context)
{
    const KermitStats *const st = kermit_stats(&s_kermit);

    (void)context;
    LOG(LOG_CAT_MAIN, LOG_INFO, "kermit: end, %lu file bytes, %lu retries, %lu ms",
        (unsigned long)st->file_bytes, (unsigned long)st->retries, (unsigned long)st->elapsed_ms);
}

static void kermit_error(void *context, const char *message)
{
    kermit_said(context, "failed:", message);
}

/* Start the engine for a transfer; false when one runs already. */
static bool kermit_begin(void)
{
    static const KermitCallbacks k_callbacks = {
        .send = kermit_send_bytes,
        .open_read = kermit_open_read,
        .read = kermit_read,
        .open_write = kermit_open_write,
        .write = kermit_write,
        .close = kermit_close,
        .file_starting = kermit_file_starting,
        .file_completed = kermit_file_completed,
        .transfer_completed = kermit_transfer_completed,
        .error = kermit_error,
        .progress = NULL,
    };
    KermitOptions options;

    if (s_kermit_on)
    {
        menu_message(&s_app.menu, "Kermit: a transfer runs already");
        return false;
    }
    kermit_options_default(&options);
    if (kermit_init(&s_kermit, &options, &k_callbacks) != 0)
    {
        return false;
    }
    s_kermit_on = true;
    s_app.kermit_busy = true;
    return true;
}

static void kermit_receive_start(void)
{
    if (!usb_storage_is_ready())
    {
        menu_message(&s_app.menu, "Kermit: no USB stick or SD card to save to");
        return;
    }
    if (kermit_begin() && (kermit_begin_receive(&s_kermit, kermit_now()) == 0))
    {
        LOG(LOG_CAT_MAIN, LOG_INFO, "kermit: waiting for the host to send");
        return;
    }
    s_kermit_on = false;
}

static void kermit_send_start(int drive, const char *path)
{
    s_kermit_drive = drive;
    if (kermit_begin() && (kermit_begin_send(&s_kermit, path, kermit_now()) == 0))
    {
        LOG(LOG_CAT_MAIN, LOG_INFO, "kermit: sending %s", path);
        return;
    }
    s_kermit_on = false;
}

/* The session's receive tap: line bytes to the engine while a transfer runs; with kermitauto,
   a Send-Init from the host starts a receive and the packet itself goes to the engine. */
static bool kermit_tap(void *context, const uint8_t *data, size_t length)
{
    (void)context;
    if (s_kermit_on)
    {
        kermit_feed(&s_kermit, data, length, kermit_now());
        return true;
    }
    if (!s_app.session.settings.kermitauto || !kermit_scan_send_init(&s_kermit_scan, data, length))
    {
        return false;
    }
    kermit_receive_start();
    if (!s_kermit_on)
    {
        return false;
    }
    /* The S packet ended in this piece: the engine gets the piece. A packet that began in the
       piece before was shown on the screen already; the host then sends its S again. */
    kermit_feed(&s_kermit, data, length, kermit_now());
    return true;
}

/* Each pass: the timeout, and the end of a transfer. */
static void kermit_step(void)
{
    if (!s_kermit_on)
    {
        return;
    }
    if (s_app.kermit_cancel_wanted)
    {
        s_app.kermit_cancel_wanted = false;
        kermit_cancel(&s_kermit); /* Esc (app_event): the other side is told by an E packet */
        kermit_said(NULL, "stopped with Esc", NULL);
    }
    kermit_poll(&s_kermit, kermit_now());
    if (kermit_is_done(&s_kermit))
    {
        kermit_close(NULL); /* a file left open by a failed transfer */
        s_kermit_on = false;
        if (s_kermit_cdc)
        {
            s_kermit_cdc = false;
            usb_log_device_raw(NULL, NULL); /* a log port again; the log says how it went */
        }
        kermit_scan_reset(&s_kermit_scan);
        s_app.menu_changed = true;
    }
    s_app.kermit_busy = s_kermit_on;
}

/* ---- the F12 Files page (menu.c MENU_PAGE_FILES; Ronny, 11 December 2026) ---- */

#define FILES_MAX       128
#define VIEW_LINES_MAX  4096 /* line starts of a text file shown; more lines are cut */

static UsbStorageEntry s_files[FILES_MAX];
static char s_file_text[FILES_MAX][MENU_LINE_MAX + 1u];
static const char *s_file_names[FILES_MAX];
static const char *s_file_rows[FILES_MAX];
static bool s_file_folder[FILES_MAX];
static int s_files_drive = -1;               /* -1: not chosen yet, the drive in use */
static char s_files_folder[USB_STORAGE_PATH_MAX]; /* the folder shown, "" for the root */
static bool s_files_listed; /* listed since the Files page was opened from the menu */
static FileView s_view;
static uint32_t *s_view_starts; /* VIEW_LINES_MAX, malloc on first use */
static char s_view_name[USB_STORAGE_PATH_MAX];
static int s_view_drive;

/* "USB stick 1", "SD card", "USB stick 2" */
static const char *drive_title(int drive)
{
    return (drive == USB_STORAGE_CARD) ? "SD card"
                                       : ((drive == USB_STORAGE_STICK2) ? "USB stick 2" : "USB stick 1");
}

/* The next drive that is in after this one, in the order stick 1, stick 2, card; the same one
   when no other is in. */
static int next_drive(int drive)
{
    static const int k_order[USB_STORAGE_DRIVES] = {USB_STORAGE_STICK, USB_STORAGE_STICK2,
                                                    USB_STORAGE_CARD};
    int at = 0;

    for (int i = 0; i < USB_STORAGE_DRIVES; i++)
    {
        at = (k_order[i] == drive) ? i : at;
    }
    for (int step = 1; step < USB_STORAGE_DRIVES; step++)
    {
        const int d = k_order[(at + step) % USB_STORAGE_DRIVES];

        if (usb_storage_drive_ready(d))
        {
            return d;
        }
    }
    return drive;
}

/* A file of the folder shown, as a path from the root; "" when it does not fit (no call then
   finds anything). */
static void file_path(const char *name, char *out, size_t cap)
{
    const size_t folder = strlen(s_files_folder);
    const size_t slash = (folder > 0u) ? 1u : 0u;
    const size_t length = strlen(name);

    if ((folder + slash + length + 1u) > cap)
    {
        out[0] = '\0';
        return;
    }
    memcpy(out, s_files_folder, folder);
    out[folder] = '/';
    memcpy(&out[folder + slash], name, length + 1u);
}

/* qsort order of the Files page (Ronny, 11 December 2026): ".." first, then the folders A to Z,
   then the files A to Z; A to Z without regard to case (ASCII letters only: FatFs gives 8.3
   names and long names, and only A to Z are folded here). */
static int file_order(const void *a, const void *b)
{
    const UsbStorageEntry *x = (const UsbStorageEntry *)a;
    const UsbStorageEntry *y = (const UsbStorageEntry *)b;
    const bool x_up = strcmp(x->name, "..") == 0;
    const bool y_up = strcmp(y->name, "..") == 0;

    if (x_up != y_up)
    {
        return x_up ? -1 : 1;
    }
    if (x->folder != y->folder)
    {
        return x->folder ? -1 : 1;
    }
    for (size_t i = 0u;; i++)
    {
        unsigned cx = (unsigned char)x->name[i];
        unsigned cy = (unsigned char)y->name[i];

        cx = ((cx >= (unsigned)'a') && (cx <= (unsigned)'z')) ? (cx - 32u) : cx;
        cy = ((cy >= (unsigned)'a') && (cy <= (unsigned)'z')) ? (cy - 32u) : cy;
        if ((cx != cy) || (cx == 0u))
        {
            return (cx < cy) ? -1 : ((cx > cy) ? 1 : 0);
        }
    }
}

/* The list of the folder shown, made again (after each action, and when the page opens). */
static void files_refresh(void)
{
    if ((s_files_drive < 0) || !usb_storage_drive_ready(s_files_drive))
    {
        s_files_drive = drive_in_use(); /* the default: the "Save files to" drive */
        s_files_folder[0] = '\0';
    }
    int count = 0;

    if (s_files_folder[0] != '\0')
    {
        /* ".." first: Return on it goes up one folder */
        (void)snprintf(s_files[0].name, sizeof s_files[0].name, "..");
        s_files[0].size = 0u;
        s_files[0].folder = true;
        count = 1;
    }
    const int n = usb_storage_entries(s_files_drive, s_files_folder, &s_files[count],
                                      FILES_MAX - count);

    count += (n > 0) ? n : 0;
    qsort(s_files, (size_t)count, sizeof s_files[0], file_order); /* in place, no malloc */
    for (int i = 0; i < count; i++)
    {
        if (s_files[i].folder)
        {
            (void)snprintf(s_file_text[i], sizeof s_file_text[i], "%.50s/", s_files[i].name);
        }
        else
        {
            (void)snprintf(s_file_text[i], sizeof s_file_text[i], "%-50.50s %10lu",
                           s_files[i].name, (unsigned long)s_files[i].size);
        }
        s_file_names[i] = s_files[i].name;
        s_file_rows[i] = s_file_text[i];
        s_file_folder[i] = s_files[i].folder;
    }
    s_app.menu.file_names = s_file_names;
    s_app.menu.file_lines = s_file_rows;
    s_app.menu.file_folder = s_file_folder;
    s_app.menu.file_count = count;
    (void)snprintf(s_app.menu.file_drive, sizeof s_app.menu.file_drive, "%s:/%.10s%s",
                   drive_title(s_files_drive), s_files_folder, (n < 0) ? " (none)" : "");
    if (s_app.menu.selected >= count)
    {
        s_app.menu.selected = (count > 0) ? (count - 1) : 0;
    }
}

static long view_read(void *context, uint32_t offset, uint8_t *out, size_t cap)
{
    (void)context;
    return usb_storage_read_on(s_view_drive, s_view_name, offset, out, cap);
}

static bool view_line(void *context, int line, char *out, size_t cap)
{
    (void)context;
    return file_view_line(&s_view, line, out, cap);
}

/* View: the file as text or hex on MENU_PAGE_VIEW. */
static void files_view(const UsbStorageEntry *entry)
{
    if (s_view_starts == NULL)
    {
        s_view_starts = malloc(VIEW_LINES_MAX * sizeof *s_view_starts);
    }
    file_path(entry->name, s_view_name, sizeof s_view_name);
    s_view_drive = s_files_drive;
    if ((s_view_starts == NULL) ||
        (file_view_open(&s_view, view_read, NULL, entry->size, s_view_starts, VIEW_LINES_MAX) != 0))
    {
        menu_message(&s_app.menu, "could not read it");
        return;
    }
    s_app.menu.view_line = view_line;
    s_app.menu.view_context = NULL;
    s_app.menu.view_count = s_view.lines;
    (void)snprintf(s_app.menu.view_title, sizeof s_app.menu.view_title, "%.24s, %lu bytes%s%s",
                   entry->name, (unsigned long)entry->size, s_view.binary ? ", hex" : "",
                   s_view.cut ? ", cut" : "");
    s_app.menu.page = MENU_PAGE_VIEW;
    s_app.menu.selected = 0;
}

/* A .BMP on the screen, shrunk to fit and dithered (bmp_image.c; Ronny, 11 December 2026),
   in place of the terminal until a key. */
static long picture_read(void *context, uint32_t offset, uint8_t *out, size_t cap)
{
    (void)context;
    return usb_storage_read_on(s_view_drive, s_view_name, offset, out, cap);
}

static void files_picture(const UsbStorageEntry *entry)
{
    static BmpImageWork *s_work; /* about 25 KB: allocated once, at the first picture */
    BmpImage image;

    if (s_work == NULL)
    {
        s_work = malloc(sizeof *s_work);
    }
    file_path(entry->name, s_view_name, sizeof s_view_name);
    s_view_drive = s_files_drive;
    if ((s_work == NULL) || (bmp_image_open(&image, picture_read, NULL) != 0))
    {
        s_app.menu.open = true;
        menu_message(&s_app.menu, "not a BMP that can be shown (compressed or odd)");
        return;
    }
    /* the whole HDMI picture, not only the terminal's part: the status band and the edge box
       go too (paint_status draws nothing while picture_on) */
    const HdmiTiming *const timing = hdmi_timing(s_video_mode);
    const size_t stride = (size_t)timing->width / 8u;

    s_app.picture_on = true; /* before the drawing: paint() leaves the picture alone */
    memset(s_picture, 0, stride * (size_t)timing->height);
    const int result =
        bmp_image_draw(&image, s_work, s_picture, timing->width, timing->height, stride);

    LOG(LOG_CAT_MAIN, LOG_INFO, "picture: %s, %d x %d, %d bits: %s", s_view_name, image.width,
        image.height, image.bits, (result == 0) ? "shown" : "could not read it all");
}

/* Return on a folder: into it, or up for "..". */
static void files_enter(const UsbStorageEntry *entry)
{
    if (strcmp(entry->name, "..") == 0)
    {
        char *const slash = strrchr(s_files_folder, '/');

        if (slash != NULL)
        {
            *slash = '\0';
        }
        else
        {
            s_files_folder[0] = '\0';
        }
    }
    else
    {
        char path[USB_STORAGE_PATH_MAX];

        file_path(entry->name, path, sizeof path);
        (void)snprintf(s_files_folder, sizeof s_files_folder, "%s", path);
    }
    s_app.menu.selected = 0;
}

/* A file picked for the OPCOM tool: read whole into the tool's buffer (opcom_tool_buffer); one
   bigger than the buffer is refused. */
static void files_pick(const UsbStorageEntry *entry, const char *path)
{
    size_t cap = 0u;
    uint8_t *const buffer = opcom_tool_buffer(&cap);
    long length = -1;

    if (entry->size <= cap)
    {
        /* in parts until the end: usb_storage_read_on gives "bytes at most" (usb_storage.h) */
        length = 0;
        while ((size_t)length < cap)
        {
            const long got = usb_storage_read_on(s_files_drive, path, (uint32_t)length,
                                                 &buffer[length], cap - (size_t)length);

            if (got <= 0)
            {
                length = (got < 0) ? -1 : length;
                break;
            }
            length += got;
        }
    }
    app_opcom_file(&s_app, entry->name, length);
}

/* What the Files page asked for (menu.key, entry menu.slot). */
static void files_act(void)
{
    const Menu *const m = &s_app.menu;
    const UsbStorageEntry *const entry =
        ((m->slot >= 0) && (m->slot < m->file_count)) ? &s_files[m->slot] : NULL;
    const bool up_row = (entry != NULL) && (strcmp(entry->name, "..") == 0);
    char path[USB_STORAGE_PATH_MAX];
    char to[USB_STORAGE_PATH_MAX];
    char said[MENU_MESSAGE_MAX + 1u];

    said[0] = '\0';
    if (m->key == MENU_FILE_DRIVE)
    {
        s_files_drive = next_drive(s_files_drive);
        s_files_folder[0] = '\0';
        files_refresh();
        return;
    }
    if (m->key == MENU_FILE_MKDIR)
    {
        file_path(m->line, path, sizeof path);
        (void)snprintf(said, sizeof said, "%s", (usb_storage_mkdir_on(s_files_drive, path) == 0)
                                                    ? "folder made"
                                                    : "could not make it");
        files_refresh();
        menu_message(&s_app.menu, said);
        return;
    }
    if ((entry == NULL) || (up_row && (m->key != MENU_FILE_ENTER)))
    {
        return; /* nothing chosen, or a file action on ".." */
    }
    file_path(entry->name, path, sizeof path);
    if (entry->folder && (m->key != MENU_FILE_ENTER) && (m->key != MENU_FILE_RENAME) &&
        (m->key != MENU_FILE_DELETE))
    {
        menu_message(&s_app.menu, "a folder: Return goes into it");
        return;
    }
    switch ((MenuFile)m->key)
    {
    case MENU_FILE_ENTER:
        files_enter(entry);
        break;
    case MENU_FILE_PLOT:
        LOG(LOG_CAT_MAIN, LOG_INFO, "plot: %s, %ld bytes", path, plot_now(s_files_drive, path));
        break;
    case MENU_FILE_PLOT_SLOW:
        stream_start(s_files_drive, path, 9600u, false);
        break;
    case MENU_FILE_VIEW:
        files_view(entry);
        return;
    case MENU_FILE_PICTURE:
        files_picture(entry);
        return;
    case MENU_FILE_PICK:
        files_pick(entry, path);
        return;
    case MENU_FILE_SEND:
        stream_start(s_files_drive, path,
                     (m->line_baud > 0) ? (unsigned long)m->line_baud : 9600u, true);
        break;
    case MENU_FILE_RENAME:
        file_path(m->line, to, sizeof to);
        (void)snprintf(said, sizeof said, "%s",
                       (usb_storage_rename_on(s_files_drive, path, to) == 0) ? "renamed"
                                                                             : "could not rename it");
        break;
    case MENU_FILE_DELETE:
        (void)snprintf(said, sizeof said, "%s",
                       (usb_storage_remove_on(s_files_drive, path) == 0) ? "deleted"
                                                                         : "could not delete it");
        break;
    case MENU_FILE_KERMIT:
        kermit_send_start(s_files_drive, path);
        break;
    case MENU_FILE_COPY:
    {
        const int other = next_drive(s_files_drive);
        const long n = (other == s_files_drive) ? -1 : usb_storage_copy(s_files_drive, path, other);

        if (n < 0)
        {
            (void)snprintf(said, sizeof said, "could not copy it (no other drive in?)");
        }
        else
        {
            (void)snprintf(said, sizeof said, "copied %ld bytes to %s:/", n, drive_title(other));
        }
        break;
    }
    default:
        break;
    }
    files_refresh();
    if (said[0] != '\0')
    {
        menu_message(&s_app.menu, said);
    }
}

/* A key into the queue of the USB keyboard (on_key), so it goes the same way as a typed one. */
static void push_key(const KeyEvent *event)
{
    on_key(event, 0u, NULL);
}

static void do_command(char *line, const HdmiTiming *timing);

/* A "! command" from the PC through the log device. */
static void run_command(const HdmiTiming *timing)
{
    char line[96];

    if (usb_log_device_take_command(line, sizeof line))
    {
        do_command(line, timing);
    }
}

/* One command, from the PC or from the command window (F12 menu, Win+E); its answers go to
   the log, which the command window shows. */
static void do_command(char *line, const HdmiTiming *timing)
{
    char text[BOARD_INFO_LEN + 1];

    LOG(LOG_CAT_MAIN, LOG_INFO, "command: %s", line);
    if (strcmp(line, "sd info") == 0)
    {
        BoardSd card;

        board_sd_probe(&card);
        LOG(LOG_CAT_MAIN, LOG_INFO, "sd: present %d ready %d open %d, %lu MB, %s",
            (int)card.present, (int)card.ready, (int)board_sd_is_open(),
            (unsigned long)(card.bytes / 1000000u), card.failed);
        if (usb_storage_sd_text(text, sizeof text) == 0)
        {
            LOG(LOG_CAT_MAIN, LOG_INFO, "sd: %s", text);
        }
        LOG(LOG_CAT_MAIN, LOG_INFO, "sd: %s", usb_storage_format_text());
    }
    else if (strcmp(line, "sd format") == 0)
    {
        format_card(timing);
    }
    else if (strcmp(line, "sd format quiet") == 0)
    {
        /* no progress bar: a test of whether painting during the card writes matters */
        LOG(LOG_CAT_MAIN, LOG_INFO, "sd: format quiet: %d", usb_storage_sd_format(NULL));
    }
    else if (strcmp(line, "sd ls") == 0)
    {
        (void)usb_storage_list();
    }
    else if (strcmp(line, "sd write") == 0)
    {
        (void)usb_storage_test();
    }
    else if ((strncmp(line, "sd raw single ", 14u) == 0) || (strncmp(line, "sd raw multi ", 13u) == 0))
    {
        sd_raw_test(line[7] == 'm', strtoul(&line[(line[7] == 'm') ? 13 : 14], NULL, 10));
    }
    else if (strncmp(line, "sd speed ", 9u) == 0)
    {
        const unsigned long khz = strtoul(&line[9], NULL, 10);

        LOG(LOG_CAT_MAIN, LOG_INFO, "sd: SPI now %lu Hz",
            (unsigned long)board_sd_set_speed((uint32_t)(khz * 1000u)));
    }
    else if ((strcmp(line, "kermit cdc receive") == 0) ||
             (strncmp(line, "kermit cdc send ", 16) == 0))
    {
        /* Kermit with the PC over this port (Ronny, 11 December 2026: src/c/tools/kermit_com.c on
           the PC side). The port is a byte line until the transfer ends; the log waits. */
        const bool send = line[11] == 's';

        if (!s_kermit_on)
        {
            LOG(LOG_CAT_MAIN, LOG_INFO, "kermit: over the USB port now, the log waits");
            s_kermit_cdc = true; /* before the start: a send's S packet goes out at once */
            usb_log_device_raw(kermit_cdc_rx, NULL);
        }
        if (send)
        {
            kermit_send_start(drive_in_use(), &line[16]);
        }
        else
        {
            kermit_receive_start();
        }
        if (!s_kermit_on && s_kermit_cdc)
        {
            s_kermit_cdc = false; /* it did not start: a log port again */
            usb_log_device_raw(NULL, NULL);
        }
    }
    else if (strcmp(line, "shot") == 0)
    {
        s_screenshot_wanted = true;
    }
    else if (strncmp(line, "key ", 4u) == 0)
    {
        KeyEvent event;

        /* several keys: "key f12 down down return" */
        for (char *name = strtok(&line[4], " "); name != NULL; name = strtok(NULL, " "))
        {
            if (key_of_name(name, &event))
            {
                push_key(&event);
            }
            else
            {
                LOG(LOG_CAT_MAIN, LOG_INFO, "key: %s not known", name);
            }
        }
    }
    else if (strncmp(line, "type ", 5u) == 0)
    {
        for (const char *c = &line[5]; *c != '\0'; c++)
        {
            const KeyEvent event = {.kind = KEY_EVENT_TEXT, .codepoint = (uint32_t)(uint8_t)*c};

            push_key(&event);
        }
    }
    else if (strcmp(line, "screen") == 0)
    {
        log_screen("screen", &s_screen);
    }
    else if (strcmp(line, "menu") == 0)
    {
        if (s_app.menu.open && s_menu_ready)
        {
            log_screen("menu", &s_menu_layer.screen);
        }
        else
        {
            LOG(LOG_CAT_MAIN, LOG_INFO, "menu: closed (\"! key f12\" opens it)");
        }
    }
    else if ((strcmp(line, "hw") == 0) || (strcmp(line, "usb") == 0))
    {
        const bool hw = line[0] == 'h';
        const int n = hw ? s_app.menu.hardware_count : s_app.menu.usb_count;
        const char *const *rows = hw ? s_app.menu.hardware : s_app.menu.usb_lines;

        for (int i = 0; (rows != NULL) && (i < n); i++)
        {
            LOG(LOG_CAT_MAIN, LOG_INFO, "%s| %s", line, rows[i]);
        }
    }
    else if (strcmp(line, "pen") == 0)
    {
        /* the built-in light pen test on or off, as F12 Screen "Light pen test" */
        app_pen_test(&s_app, !s_app.pen.on);
        LOG(LOG_CAT_MAIN, LOG_INFO, "pen: test %s", s_app.pen.on ? "on" : "off");
    }
    else if ((strcmp(line, "saver") == 0) ||
             ((strncmp(line, "saver ", 6) == 0) && (line[6] >= '0') && (line[6] <= '9')))
    {
        /* the screen saver on or off, as Win+Space; "saver N" picks which, 1 to SAVER_COUNT
           (10 Blank), 0 random */
        if (line[5] == ' ')
        {
            const long kind = strtol(&line[6], NULL, 10);

            s_app.session.settings.saver = (kind <= SAVER_COUNT) ? (int)kind : 0;
        }
        app_saver(&s_app, !s_app.saver.on);
        LOG(LOG_CAT_MAIN, LOG_INFO, "saver: %s %d %s", s_app.saver.on ? "on" : "off",
            s_app.saver.kind, saver_name(s_app.saver.kind));
    }
    else if (strcmp(line, "pen status") == 0)
    {
        char status[128];

        pen_test_status(&s_app.pen, status, sizeof status);
        LOG(LOG_CAT_MAIN, LOG_INFO, "pen:%s", status);
    }
    else if (strncmp(line, "mouse ", 6u) == 0)
    {
        /* "mouse DX DY BUTTONS": as a report of the USB mouse */
        char *end = NULL;
        const long dx = strtol(&line[6], &end, 10);
        const long dy = strtol(end, &end, 10);
        const long buttons = strtol(end, NULL, 10);

        on_mouse((uint8_t)buttons, (int)dx, (int)dy, NULL);
        LOG(LOG_CAT_MAIN, LOG_INFO, "mouse: pointer at %d,%d, buttons %ld", s_pointer_x,
            s_pointer_y, buttons);
    }
    else if (strncmp(line, "get ", 4u) == 0)
    {
        /* "get NAME" or "get NAME OFFSET": from OFFSET, so the PC can ask again for the part
           after a line that was lost (measured 10 December 2026: one in 770 lost) */
        char *const blank = strchr(&line[4], ' ');

        s_get_at = (blank != NULL) ? (uint32_t)strtoul(blank + 1, NULL, 10) : 0u;
        if (blank != NULL)
        {
            *blank = '\0';
        }
        (void)snprintf(s_get_name, sizeof s_get_name, "%s", &line[4]);
        s_get_going = true;
        LOG(LOG_CAT_MAIN, LOG_INFO, "get: start %s", s_get_name);
    }
    else if (strncmp(line, "play ", 5u) == 0)
    {
        LOG(LOG_CAT_MAIN, LOG_INFO, "play: %d bytes",
            usb_storage_read_all(&line[5], feed_chunk, NULL));
    }
    else if (strncmp(line, "plot ", 5u) == 0)
    {
        /* "plot FILE [BAUD]" (Ronny's name for it, 11 December 2026): a plain Tektronix file
           inside US..CAN, which start and end the TDV 2200's graphics mode
           (docs/c/tektronix.md, U93 26FA and U32 97BF); with BAUD at the speed of that line */
        char *const blank = strchr(&line[5], ' ');
        const unsigned long baud = (blank != NULL) ? strtoul(blank + 1, NULL, 10) : 0u;

        if (blank != NULL)
        {
            *blank = '\0';
        }
        if ((baud >= 50u) && (baud <= 1000000u))
        {
            stream_start(drive_in_use(), &line[5], baud, false);
            return;
        }
        const long n = plot_now(drive_in_use(), &line[5]);
        const RtTd720 *const board = rt_term_graphics(s_app.session.term);
        unsigned long lit = 0u;

        for (int y = 0; (board != NULL) && (y < RT_TD720_HEIGHT); y++)
        {
            for (int x = 0; x < RT_TD720_ROW_BYTES; x++)
            {
                lit += (unsigned long)__builtin_popcount(board->dots[y][x]);
            }
        }
        LOG(LOG_CAT_MAIN, LOG_INFO, "plot: %ld bytes, board %s, %lu dots lit", n,
            (board != NULL) ? "fitted" : "NOT fitted (no picture)", lit);
    }
    else if (strncmp(line, "put ", 4u) == 0)
    {
        put_close("closed for a new put"); /* an earlier one that never got its end */
        s_put_bytes = (usb_storage_create(&line[4]) == 0) ? 0 : -1;
        s_put_last_ms = to_ms_since_boot(get_absolute_time());
        LOG(LOG_CAT_MAIN, LOG_INFO, "put: %ld bytes", s_put_bytes);
    }
    else if (strncmp(line, "hex ", 4u) == 0)
    {
        put_hex(&line[4]);
    }
    else if (strcmp(line, "end") == 0)
    {
        put_close("end");
    }
    else if (strncmp(line, "cat ", 4u) == 0)
    {
        (void)usb_storage_cat(&line[4], 4096u);
    }
    else if (strncmp(line, "rm ", 3u) == 0)
    {
        (void)usb_storage_remove(&line[3]);
    }
    else if (strcmp(line, "settings") == 0)
    {
        static char text[SETTINGS_TEXT_MAX + 1];

        if (settings_write(&s_app.saved, text, sizeof text) >= 0) /* the length, -1 on failure */
        {
            for (char *row = strtok(text, "\n"); row != NULL; row = strtok(NULL, "\n"))
            {
                LOG(LOG_CAT_MAIN, LOG_INFO, "settings| %s", row);
            }
        }
    }
    else if (strcmp(line, "reboot") == 0)
    {
        LOG(LOG_CAT_MAIN, LOG_INFO, "reboot in 100 ms");
        watchdog_reboot(0u, 0u, 100u);
        /* wait here: the main loop feeds the watchdog, which put the restart off for ever
           (measured 10 December 2026: the board ran on after "reboot"); as use_video does */
        for (;;)
        {
            tight_loop_contents();
        }
    }
    else
    {
        /* one LOG line holds 160 bytes (debug_log.c LINE_BYTES): several short ones */
        LOG(LOG_CAT_MAIN, LOG_INFO, "commands: key NAME.. - f1-f12 return esc tab backspace "
            "space up down left right home end pgup pgdn ins del print, or a letter;");
        LOG(LOG_CAT_MAIN, LOG_INFO, "commands:   ctrl- alt- shift- win- in front (key alt-h)");
        LOG(LOG_CAT_MAIN, LOG_INFO, "commands: mouse DX DY BUTTONS, pen (light pen test on/off), "
            "pen status, saver [0-9] (screen saver on/off, as Win+Space; 0 random)");
        LOG(LOG_CAT_MAIN, LOG_INFO, "commands: type TEXT, screen, menu, hw, usb, settings, "
            "cat FILE, rm FILE, shot, reboot, kermit cdc receive, kermit cdc send FILE");
        LOG(LOG_CAT_MAIN, LOG_INFO, "commands: play FILE (into the terminal), plot FILE [BAUD] "
            "(the same inside US..CAN, at BAUD slowly), put NAME / hex HEX / end (a file from the "
            "PC), get NAME (to the PC)");
        LOG(LOG_CAT_MAIN, LOG_INFO, "commands: sd info, sd ls, sd write, sd format, sd format "
            "quiet, sd speed KHZ, sd raw single|multi N");
    }
}
#endif

static void paint_status(const HdmiTiming *timing)
{
    if (s_app.picture_on)
    {
        return; /* a picture file fills the whole screen (files_picture) */
    }
    char text[APP_STATUS_MAX + 1u];
    const int cols = (int)(s_surface.width / 8);

    static const char k_menu_hint[] = "F12: Menu"; /* at the far right (Ronny, 9 December) */
    const int hint = (int)sizeof k_menu_hint - 1;
    AppLeds leds;

    /* The right end: "| <icons> |F12: Menu", the icons of the devices plugged in (bytes 1 to 5
       stand for ICON_KEYBOARD .. ICON_SD in draw_band_text), then a blank last cell. */
    char tail[24];
    size_t t = 0u;

    update_lines();
    apply_colours();
    if (s_app.menu.open || (s_app.menu.hardware == NULL))
    {
        /* asks the microSD card about itself: 13 ms four times a second, with no page open that
           shows it (measured 14 December 2026); once at start, so that the menu has the row */
        update_hw_page();
    }
#if RP2350PC_DEBUG
    {
        static const char *s_log_rows[DEBUG_LOG_RECENT];

        s_app.menu.log_count = debug_log_recent(s_log_rows);
        s_app.menu.log_lines = s_log_rows;
#if RP2350PC_USB_KEYBOARD
        s_app.menu.file_names = s_file_names; /* the Files row shows; listed when it opens */
        s_app.menu.file_lines = s_file_rows;
        s_app.menu.file_folder = s_file_folder;
        s_app.session.receive_tap = kermit_tap;
#endif
        if (s_app.menu.open && (s_app.menu.page == MENU_PAGE_COMMAND))
        {
            s_app.menu_changed = true; /* new answers show within 250 ms */
        }
    }
#endif
#if RP2350PC_USB_KEYBOARD
    update_usb_page();
    usb_keyboard_set_layout(s_app.session.settings.pckeyboard); /* F12 Config, PC keyboard */
    static const UsbKind k_kinds[4] = {USB_KIND_KEYBOARD, USB_KIND_STICK, USB_KIND_MOUSE,
                                       USB_KIND_SERIAL};
    /* all places always there (Ronny, 10 December 2026: "allocated space for them in the
       toolbar"): bytes 1 to 5 a device there, drawn solid; 17 to 21 one not there, drawn
       faint (draw_band_text). The fifth is the microSD card, in when it is started. */
    tail[t++] = '|';
    tail[t++] = ' ';
    for (int k = 0; k < 5; k++)
    {
        const bool there = (k < 4) ? usb_devices_present(k_kinds[k]) : board_sd_is_open();

        tail[t++] = (char)(there ? (k + 1) : (k + 17));
        tail[t++] = ' '; /* a blank after each icon: they looked run together */
    }
#endif
    tail[t++] = '|';
    memcpy(&tail[t], k_menu_hint, (size_t)hint + 1u);
    t += (size_t)hint;
    app_status(&s_app, s_screen.lamps, &leds, cols - (int)t - 2, text, sizeof text);
#if RP2350PC_DEBUG && RP2350PC_USB_KEYBOARD
    if ((s_notice[0] != '\0') && (to_ms_since_boot(get_absolute_time()) < s_notice_until_ms))
    {
        (void)snprintf(text, sizeof text, "%s", s_notice); /* in place of the status text */
        leds.count = 0;
    }
#endif
    {
        const size_t used = strlen(text);

        if ((cols < (int)sizeof text) && (cols > (int)t + 1) &&
            (used <= (size_t)(cols - 1 - (int)t)))
        {
            /* the padding up to the side; never a length below zero (a too long text once made
               it a huge size_t and the memset ran off the end of RAM) */
            memset(&text[used], ' ', (size_t)(cols - 1 - (int)t) - used);
            memcpy(&text[cols - 1 - (int)t], tail, t + 1u); /* a blank cell before the side */
        }
    }
    if (!s_app.session.settings.statusbar || s_app.saver.on)
    {
        /* off (F12 Screen, or Win+B): the band under the terminal left empty; the terminal
           stays 80 x 25, so no room is won (Ronny, 9 December 2026) */
        const size_t stride = (size_t)timing->width / 8u;
        const int band = (timing->height - s_surface.height) / 2;
        const size_t left = (size_t)((timing->width - s_surface.width) / 2) / 8u;

        for (int y = timing->height - band; y < timing->height; y++)
        {
            memset(&s_picture[((size_t)y * stride) + left], 0, (size_t)s_surface.width / 8u);
        }
        if (k_edge_box && edge_box_fits(timing))
        {
            draw_edge_box(timing); /* the bottom row of the box was in the band */
        }
        return;
    }
    draw_band_text(timing, &s_surface, text, &leds);
}

/* The start text, in the terminal: version, video mode, and the report of a crash before. */
static void hello(const HdmiTiming *timing)
{
    static char s_report[640];
    char text[224]; /* start text with the build id: about 150 characters */
    RtTerm *const term = s_app.session.term;
    const int n = snprintf(text, sizeof text,
                           /* the commit is in the build id alone: APP_COMMIT is that of the last CMake
                              run, so an old one stood beside it (Ronny, 14 December 2026) */
                           "\x1b[2J\x1b[H" PROGRAM " " APP_VERSION " on the Olimex RP2350pc\r\n"
                           "build %s. %d x %d at %u Hz HDMI. F12: menu.\r\n",
                           g_rp2350pc_build_id, timing->width, timing->height, frame_hz(timing));

    /* First in the log: a FAULT logged later is looked up in the ELF of this build
       (tools/rp2350pc_fault.sh). */
    LOG(LOG_CAT_MAIN, LOG_INFO, "build %s", g_rp2350pc_build_id);

    if ((n > 0) && ((size_t)n < sizeof text))
    {
        rt_term_feed(term, (const uint8_t *)text, (size_t)n);
    }
    if (fault_take_report(s_report, sizeof s_report))
    {
        rt_term_feed(term, (const uint8_t *)s_report, strlen(s_report));
        /* One log line per line of the report: a line break inside one log line loses the rest,
           as the confirmed log over the cable reads "L <n> <text>" per line
           (tools/rp2350pc_log.py); seen 9 December 2026, the cfsr line was missing. */
        for (char *line = strtok(s_report, "\r\n"); line != NULL; line = strtok(NULL, "\r\n"))
        {
            LOG(LOG_CAT_FAULT, LOG_ERROR, "%s", line);
        }
    }
}

/* The line kept from the last run (the menu's last address), or the first line. A failure is
   shown in the menu. The kept address is in the command line's words ("--serial usb 9600", as
   rt_conn_describe writes it), so it is read as the PC programs read it: options_address. */
static void connect_line(void)
{
    RtConnAddress address;
    char error[RT_CONN_TEXT_MAX + 1u] = "";
    const char *const last = s_app.session.settings.last;
    const bool use_last = (last[0] != '\0') &&
                          (options_address(last, &address, error, sizeof error) == 0) &&
                          (address.kind == RT_CONN_SERIAL);

    if (!use_last && (rt_conn_parse(k_first_line, RT_CONN_SERIAL, &address) != 0))
    {
        return; /* k_first_line is fixed and parses: not reached */
    }
    if (app_connect(&s_app, &address, error, sizeof error) == 0)
    {
        s_app.menu.open = false; /* connected: the terminal, not the list of hosts */
        s_app.menu_changed = true;
        return;
    }
    menu_message(&s_app.menu, error);
    LOG(LOG_CAT_LINE, LOG_ERROR, "line: not open: %s", error);
}

/* The terminal's place in the HDMI picture of a mode (s_surface, s_fits). */
static void place_terminal(const HdmiTiming *timing)
{
    /* The TDV 2200 look sizes the picture: make_surface takes the TDV cell for any model. */
    const RtLook look = rt_render_look(RT_MODEL_TDV2200);

    s_fits = make_surface(s_app.session.term, &look, timing, &s_surface);
    /* The terminal's own picture: as wide and high as its place, packed rows (compose). */
    s_term_surface = (RtSurface){s_term_pixels, s_surface.width, s_surface.height,
                                 (size_t)s_surface.width / 8u, RT_PIXEL_MONO1};
    s_fits = s_fits && ((s_term_surface.stride * (size_t)s_surface.height) <= sizeof s_term_pixels);
}

/* Change to the video mode of use_video without a restart: the line, USB and the power of its
   sockets stay as they are. Their clocks, and the SD card's, come from the USB PLL
   (set_sys_clock_pll, pico-sdk clocks.c); only clk_sys changes, which the HSTX and the PSRAM
   follow. */
static void change_video(void)
{
    const HdmiTiming *const timing = hdmi_timing(s_video_next);
    const uint64_t start_us = time_us_64();

    s_video_wanted = false;
    if (s_video_next == s_video_mode)
    {
        return;
    }
    hdmi_stop();
    (void)set_sys_clock_khz(timing->sys_clock_khz, true);
    const bool psram_ok = board_psram_retime();

    s_video_mode = s_video_next;
    memset(s_picture, 0, sizeof s_picture);
    if (k_edge_box && edge_box_fits(timing))
    {
        draw_edge_box(timing);
    }
    place_terminal(timing);
    hdmi_start(s_video_mode, s_picture, SCREEN_GREEN);
    s_colours_set = false;     /* hdmi_start made the table green on black */
    s_app.picture_on = false;  /* a picture file or a test picture was laid out for the old mode */
    s_test_shown = false;
    s_gfx_sum = 0u;
    s_repaint_all = true;
    s_app.menu_changed = true;
    LOG(LOG_CAT_MAIN, psram_ok ? LOG_INFO : LOG_ERROR, "video %s: changed in %lu us, psram %s",
        hdmi_mode_name(s_video_mode), (unsigned long)(time_us_64() - start_us),
        psram_ok ? "ok" : "NOT set");
}

/* Start the program: settings from flash, the terminal, the menu's layer, the line. False when
   the terminal could not be made. */
static bool start_program(const HdmiTiming *timing)
{
    const AppOptions options = {0};
    char error[RT_CONN_TEXT_MAX + 1u] = "";

    /* the terminal in PSRAM, the menu's after it (term_in_psram) */
    s_app.term_memory = term_in_psram(0, &s_app.term_memory_size);
    if (app_start(&s_app, PROGRAM, &options, error, sizeof error) != 0)
    {
        LOG(LOG_CAT_MAIN, LOG_ERROR, "start: %s", error);
        return false;
    }
    if (error[0] != '\0')
    {
        LOG(LOG_CAT_MAIN, LOG_WARN, "settings: %s", error); /* a bad line was left out */
    }
    place_terminal(timing);
    s_app.menu.has_tests = true; /* the F12 menu shows the Test picture rows */
    /* The menu shows the mode in use; a file without "video" is written with it from now on. */
    (void)snprintf(s_app.session.settings.video, sizeof s_app.session.settings.video, "%s",
                   hdmi_mode_name(s_video_mode));
    static const char *s_modes[HDMI_MODE_COUNT];

    for (int i = 0; i < (int)HDMI_MODE_COUNT; i++)
    {
        s_modes[i] = hdmi_mode_name((HdmiMode)i); /* the list of the Video mode page */
    }
    const int edid_count = edid_report(&s_edid, s_edid_lines);

    for (int i = 0; i < edid_count; i++)
    {
        s_edid_rows[i] = s_edid_lines[i];
    }
    update_lines(); /* the Line row in place of Hosts from the first F12 */
    s_app.menu.monitor = s_edid_rows;
    s_app.menu.monitor_count = edid_count;
    update_hw_page();
    /* what the monitor says of each mode, next to it (Ronny, 9 December 2026: option A) */
    static char s_mode_text[HDMI_MODE_COUNT][40];
    static const char *s_mode_texts[HDMI_MODE_COUNT];

    for (int i = 0; i < (int)HDMI_MODE_COUNT; i++)
    {
        const HdmiTiming *const t = hdmi_timing((HdmiMode)i);
        const unsigned hz = frame_hz(t);
        const int listed = edid_lists(&s_edid, t->width, t->height, (int)hz);

        (void)snprintf(s_mode_text[i], sizeof s_mode_text[i], "%-8s %2u Hz  (monitor: %s)",
                       hdmi_mode_name((HdmiMode)i), hz,
                       (listed > 0) ? "yes" : ((listed == 0) ? "not listed" : "no EDID"));
        s_mode_texts[i] = s_mode_text[i];
    }
    s_app.menu.video_texts = s_mode_texts;
    s_app.menu.video_modes = s_modes;
    s_app.menu.video_count = (int)HDMI_MODE_COUNT;
    s_app.menu.is_board = true;  /* no Quit, no Disconnect rows (Ronny, 9 December 2026) */
    make_menu_layer();
#if RP2350PC_DEBUG && RP2350PC_USB_KEYBOARD
    make_file_queue();
#endif
    hello(timing);
    return true;
}

#if RP2350PC_DEBUG
/* The parts of a main loop pass, each timed, so the status log names the one that holds the loop
   up: while it runs no byte is taken from the line. */
typedef enum
{
    PART_USB,    /* USB, the stick or card, a screenshot */
    PART_TICK,   /* keys, the line's bytes into the terminal, the menu */
    PART_LOG,    /* the log into the queue, the queue into its files */
    PART_FILES,  /* what the menu asked for: files, Kermit, test pictures */
    PART_PAINT,  /* the terminal into the HDMI picture */
    PART_STATUS, /* the status line */
    PART_COUNT
} LoopPart;

static uint32_t s_part_us[PART_COUNT]; /* the longest of each since the last status log */
static uint64_t s_part_start_us;

/* The part has ended: the time since the one before it ended is its time. */
static void part_ended(LoopPart part)
{
    const uint64_t now_us = time_us_64();
    const uint32_t took_us = (uint32_t)(now_us - s_part_start_us);

    s_part_us[part] = (took_us > s_part_us[part]) ? took_us : s_part_us[part];
    s_part_start_us = now_us;
}
#define PART_ENDED(part) part_ended(part)
#else
#define PART_ENDED(part) ((void)0)
#endif

#if RP2350PC_DEBUG
/* The status every 2 seconds, in the log. */
static void log_status(const HdmiTiming *timing, uint32_t now_ms, uint32_t longest_pass_us)
{
    static uint32_t s_last_frames;
    static uint64_t s_last_us;
    const uint64_t now_us = time_us_64();
    const uint32_t frames = hdmi_frames();
    const uint32_t fifo = hdmi_fifo_status();
    const unsigned rate = (unsigned)(((uint64_t)(frames - s_last_frames) * 1000000000ull) /
                                     ((now_us - s_last_us) + 1u));
    RtConnStatus line;
    HdmiCounts counts;

    hdmi_counts(&counts);
    session_status(&s_app.session, &line);
    LOG(LOG_CAT_MAIN, LOG_DEBUG, "up %lu s; clk_sys %u Hz; picture %dx%d %s; menu %s",
        (unsigned long)(now_ms / 1000u), (unsigned)clock_get_hz(clk_sys),
        s_fits ? s_surface.width : 0, s_fits ? s_surface.height : 0,
        s_fits ? "on HDMI" : "does not fit", s_app.menu.open ? "open" : "closed");
    /* usb task gap: the longest time between two tuh_task runs (usb_host_task.c), expected
       about 1 ms against the slowest pass (line-io-plan.md 4.2) */
    LOG(LOG_CAT_MAIN, LOG_DEBUG, "loop: slowest pass %lu us, usb task gap %lu us, log dropped %u "
        "bytes, queued %u dropped %u", (unsigned long)longest_pass_us,
        (unsigned long)USB_TASK_GAP_US, debug_log_dropped(), (unsigned)QUEUE_USED,
        (unsigned)QUEUE_DROPPED);
    LOG(LOG_CAT_MAIN, LOG_DEBUG, "loop: longest us: usb %lu tick %lu log %lu files %lu paint %lu "
        "status %lu", (unsigned long)s_part_us[PART_USB], (unsigned long)s_part_us[PART_TICK],
        (unsigned long)s_part_us[PART_LOG], (unsigned long)s_part_us[PART_FILES],
        (unsigned long)s_part_us[PART_PAINT], (unsigned long)s_part_us[PART_STATUS]);
    memset(s_part_us, 0, sizeof s_part_us);
    /* lost: bytes a full receive ring threw away, USB adapter and UEXT (usb_serial.c,
       uart_line.c); usb send: bytes a full send ring of the adapter threw away */
    LOG(LOG_CAT_LINE, LOG_DEBUG, "line: %s, %s, in %lu out %lu, lost usb %lu uext %lu, "
        "lost usb send %lu", line.text, line.open ? "open" : "closed",
        (unsigned long)line.received, (unsigned long)line.sent, (unsigned long)LOST_USB,
        (unsigned long)uart_line_lost(), (unsigned long)LOST_USB_SEND);
    LOG(LOG_CAT_HDMI, LOG_DEBUG,
        "hdmi: %dx%d, %u frames/s (x1000), irqs %lu late %lu out of step %lu short %lu, "
        "WOF %u, hot plug %d",
        timing->width, timing->height, rate, (unsigned long)counts.irqs,
        (unsigned long)counts.both, (unsigned long)counts.other,
        (unsigned long)counts.short_frames, ((fifo & HSTX_FIFO_STAT_WOF_BITS) != 0u) ? 1u : 0u,
        gpio_get(21u) ? 1 : 0);
#if RP2350PC_USB_KEYBOARD
    LOG(LOG_CAT_USB, LOG_DEBUG, "usb: %d keyboard(s), files to %s, log lines unconfirmed %lu",
        usb_keyboard_count(), usb_storage_drive_name(),
        (unsigned long)usb_log_device_unconfirmed());
#endif
    s_last_frames = frames;
    s_last_us = now_us;
}
#endif

#if RP2350PC_DEBUG && RP2350PC_USB_KEYBOARD
/* A screenshot asked for with Ctrl+Alt+S. */
static void take_screenshot(const HdmiTiming *timing)
{
    char name[40];

    if (!s_screenshot_wanted)
    {
        return;
    }
    s_screenshot_wanted = false;
    const bool saved = screenshot_save(s_picture, timing->width, timing->height,
                                       (size_t)timing->width / 8u, SCREEN_GREEN, name,
                                       sizeof name) == 0;

    if (!saved)
    {
        LOG(LOG_CAT_STORE, LOG_WARN, "screenshot: not saved (stick or FAT card in?)");
    }
    /* feedback on the status line for 3 seconds (Ronny, 9 December 2026) */
    (void)snprintf(s_notice, sizeof s_notice, saved ? " Screenshot %s saved" :
                   " Screenshot not saved: no USB stick or FAT SD card?", name);
    s_notice_until_ms = to_ms_since_boot(get_absolute_time()) + 3000u;
}
#endif

/* What the board's one USB controller is now (usb_log_device.h, "Why only at start"). */
typedef enum
{
    USB_OFF,        /* not started: held after restarts, or the USB serial build */
    USB_LOG_DEVICE, /* the PC's USB serial device, sending the log (debug build) */
    USB_HOST        /* keyboards, the USB adapter and the stick through the hub */
} UsbMode;

#if RP2350PC_USB_KEYBOARD
/* The host: keyboards, the USB adapter and the stick. */
static void start_host(void)
{
    usb_keyboard_set_log(on_usb_line, &s_app);
    usb_serial_set_log(on_usb_line, &s_app);
    usb_keyboard_set_mouse(on_mouse_report, NULL); /* before the start: the interrupt calls it */
    usb_keyboard_start(on_key, &s_app);
}
#endif

#if RP2350PC_DEBUG && RP2350PC_USB_KEYBOARD
/* Log mode: the PC has the board as its device. Said once on the screen, as the USB-A sockets
   are off while the cable is in USB-PGM1 (T1 holds the hub in reset). Without a PC after
   USB_LOG_WAIT_MS the controller becomes the host. Returns the mode after this pass. */
static UsbMode run_log_device(uint32_t now_ms)
{
    static bool s_said;

    usb_log_device_poll(now_ms);
    if (usb_log_device_has_pc())
    {
        if (!s_said)
        {
            static const char k_log_mode[] =
                "\r\nLOG TO PC over USB-PGM1 (src/c/tools/rp2350pc_log.py). "
                "Keyboard, adapter and\r\n"
                "stick need the cable in USB-PWR1 instead: the USB-A sockets are off now.\r\n";

            rt_term_feed(s_app.session.term, (const uint8_t *)k_log_mode, sizeof k_log_mode - 1u);
            LOG(LOG_CAT_USB, LOG_INFO, "usb: a PC took the board as its device: log mode");
            s_said = true;
        }
        return USB_LOG_DEVICE;
    }
    if (now_ms < USB_LOG_WAIT_MS)
    {
        return USB_LOG_DEVICE;
    }
    usb_log_device_stop();
    debug_log_set_sink(NULL); /* no PC: the lines are not kept for one */
    LOG(LOG_CAT_USB, LOG_INFO, "usb: no PC in %u ms: host", USB_LOG_WAIT_MS);
    start_host();
    return USB_HOST;
}
#endif

/* USB at start. Held off after two restarts in a row from a fault, a panic or a hang, so the
   report stays on the screen instead of the board restarting again and again. The debug build
   starts as the PC's log device, the clean build as the host. */
static UsbMode start_usb(void)
{
#if RP2350PC_USB_KEYBOARD
    if (fault_restarts() >= 2u)
    {
        static const char k_held[] = "USB NOT STARTED: two restarts in a row (see above). "
                                     "Switch the power off and on to try again.\r\n";

        rt_term_feed(s_app.session.term, (const uint8_t *)k_held, sizeof k_held - 1u);
        LOG(LOG_CAT_USB, LOG_ERROR, "%s", k_held);
        return USB_OFF;
    }
#if RP2350PC_DEBUG
    usb_log_device_start();
    return USB_LOG_DEVICE;
#else
    start_host();
    return USB_HOST;
#endif
#else
    return USB_OFF;
#endif
}

int main(void)
{
    fault_read_cause();  /* before watchdog_enable below changes what it reads: fault.h */
    fault_guard_stack(); /* core 0 stops at the end of its stack: fault.h */
    /* A hang during the start restarts the board too, and fault.c shows its last notes after
       the restart; before this a hang there left a black screen and no record (build df4f500,
       10 December 2026). 4 s: the start takes about 0.9 s (log). The loop sets 2 s below. */
    watchdog_enable(4000u, true);
    (void)edid_read(&s_edid); /* no EDID: blocks 0, the report says so */
    s_video_mode = video_mode_at_start();
    const HdmiTiming *timing = hdmi_timing(s_video_mode);

    /* Before anything that takes its rate from clk_sys (UART); USB has its own PLL. */
    (void)set_sys_clock_khz(timing->sys_clock_khz, true);
    stdio_init_all();
#if RP2350PC_DEBUG
    debug_log_init();
#if RP2350PC_USB_KEYBOARD
    debug_log_set_sink(usb_log_device_put); /* the start lines too wait for a PC */
#endif
#endif
    board_psram_start(NULL); /* after the clock is set, before core 1 starts (board_psram.h) */
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
    if (k_edge_box && edge_box_fits(timing))
    {
        draw_edge_box(timing);
    }
    hdmi_start(s_video_mode, s_picture, SCREEN_GREEN);
    /* Hot plug detect: HDMI pin 19 through R71/R72 to GPIO21 (hardware.md); high = a monitor. */
    gpio_init(21u);
    gpio_set_dir(21u, GPIO_IN);

    const bool running = start_program(timing);
    UsbMode usb = running ? start_usb() : USB_OFF;

    if (running)
    {
        connect_line();
    }
    /* Fast blink: no terminal or no room on the screen; slow blink: running. */
    const uint32_t half_ms = (!running || !s_fits) ? 100u : 500u;
    uint32_t next_blink_ms = 0u;
    uint32_t next_paint_ms = 0u;
    uint32_t next_status_ms = 0u;
#if RP2350PC_DEBUG
    uint32_t next_log_ms = 2000u;
    uint64_t pass_start_us = time_us_64();
    uint32_t longest_pass_us = 0u; /* the slowest loop pass since the last status: near the
                                      watchdog's 2 s is a hang about to happen */
#endif
    bool led = false;
    bool ran_ok = false;

    /* A hang restarts the board after 2 s, and the reason is shown after the restart
       (fault.c). Paused while a debugger halts the chip. */
    watchdog_enable(2000u, true);

#if RP2350PC_DEBUG
    debug_log_uart(!uart_line_has_uext1()); /* from here the log never waits for its port */
#endif
    /* USB must be run every few milliseconds, so the loop never sleeps long. */
    for (;;)
    {
        watchdog_update();
        if (s_video_wanted)
        {
            change_video(); /* here, where nothing of this pass has the old timing yet */
            timing = hdmi_timing(s_video_mode);
        }
        const uint32_t now_ms = to_ms_since_boot(get_absolute_time());

#if RP2350PC_DEBUG
        const uint64_t pass_now_us = time_us_64();

        if ((pass_now_us - pass_start_us) > longest_pass_us)
        {
            longest_pass_us = (uint32_t)(pass_now_us - pass_start_us);
        }
        pass_start_us = pass_now_us;
        s_part_start_us = pass_now_us;
#endif
#if RP2350PC_DEBUG && RP2350PC_USB_KEYBOARD
        if (usb == USB_LOG_DEVICE)
        {
            usb = run_log_device(now_ms);
            run_command(timing);
            put_poll(now_ms);
            get_poll();
            stream_poll(now_ms);
        }
#endif
#if RP2350PC_USB_KEYBOARD
        /* USB host mode runs by itself in its interrupt (usb_host_task.h), also while the card
           is busy, so the loop does not run it */
        (void)usb; /* only the log device mode above needs the loop */
#if RP2350PC_DEBUG
        /* in both USB modes: the microSD card needs no USB, and a screenshot goes to the card
           when there is no stick (the stick part does nothing until a stick has come) */
        usb_storage_poll();
        take_screenshot(timing);
#endif
#else
        (void)usb;
#endif
        PART_ENDED(PART_USB);
        if (running)
        {
            take_keys();
            app_tick(&s_app, now_ms);
            s_app.quit = false; /* the board has nothing to go back to: Quit does nothing */
        }
        PART_ENDED(PART_TICK);
#if RP2350PC_DEBUG
        debug_log_poll(now_ms);
#endif
        if (!ran_ok && (now_ms >= 10000u))
        {
            ran_ok = true;
            fault_running_ok(); /* 10 s without trouble */
        }
#if RP2350PC_DEBUG && RP2350PC_USB_KEYBOARD
        if (running)
        {
            file_queue_step(now_ms);
        }
#endif
        PART_ENDED(PART_LOG);
        if (running && (s_app.test_picture != 0))
        {
            test_picture_draw((s_app.test_picture == 1) ? TEST_PICTURE_GRID
                                                        : TEST_PICTURE_FRAME_TEXT,
                              s_picture, timing->width, timing->height);
            s_app.test_picture = 0;
            s_test_shown = true;
        }
#if RP2350PC_DEBUG && RP2350PC_USB_KEYBOARD
        if (s_app.command_wanted)
        {
            char typed[MENU_LINE_MAX + 1u];

            s_app.command_wanted = false;
            (void)snprintf(typed, sizeof typed, "%s", s_app.menu.command);
            do_command(typed, timing);
            s_app.menu_changed = true;
        }
        if (s_app.menu.open && (s_app.menu.page == MENU_PAGE_FILES) &&
            (s_app.menu.file_names == s_file_names) && !s_files_listed)
        {
            files_refresh(); /* the page has just opened: the files as they are now */
            s_files_listed = true;
            s_app.menu_changed = true;
        }
        /* the OPCOM tool's page counts as the first page: its pick window lists the drive */
        s_files_listed = s_app.menu.open && (s_app.menu.page != MENU_PAGE_MAIN) &&
                         (s_app.menu.page != MENU_PAGE_OPCOM);
        usb_storage_prefer((s_app.session.settings.storage == 1) ? USB_STORAGE_CARD
                                                                 : USB_STORAGE_STICK);
        if (s_app.kermit_receive_wanted)
        {
            s_app.kermit_receive_wanted = false;
            kermit_receive_start();
        }
        kermit_step();
        if (s_app.file_wanted)
        {
            s_app.file_wanted = false;
            files_act();
            s_app.menu_changed = true;
        }
        if (s_app.format_sd)
        {
            s_app.format_sd = false;
            format_card(timing);
        }
#endif
        if (running && (s_app.video_pick != 0))
        {
            const int pick = s_app.video_pick - 1;

            s_app.video_pick = 0;
            if (pick != (int)s_video_mode)
            {
                use_video((HdmiMode)pick); /* the same mode again: nothing to do */
            }
        }
        if (s_test_ended)
        {
            /* Back to the normal screen: blank, the box where it fits, then the whole terminal
               and the status line on their next turn. */
            s_test_ended = false;
            memset(s_picture, 0, sizeof s_picture);
            if (k_edge_box && edge_box_fits(timing))
            {
                draw_edge_box(timing);
            }
            s_repaint_all = true;
            s_app.menu_changed = true;
        }
        PART_ENDED(PART_FILES);
        if (running && s_fits && !s_test_shown && (now_ms >= next_paint_ms))
        {
            next_paint_ms = now_ms + 20u; /* a copy of the screen at most 50 times a second */
            paint(now_ms);
        }
        PART_ENDED(PART_PAINT);
        if (running && s_fits && !s_test_shown && (now_ms >= next_status_ms))
        {
            next_status_ms = now_ms + 250u; /* the tx and rx lamps go out on time */
            paint_status(timing);
        }
        PART_ENDED(PART_STATUS);
        if (now_ms >= next_blink_ms)
        {
            next_blink_ms = now_ms + half_ms;
            led = !led;
            gpio_put(PICO_DEFAULT_LED_PIN, led);
        }
#if RP2350PC_DEBUG
        if (running && (now_ms >= next_log_ms))
        {
            next_log_ms = now_ms + 2000u;
            log_status(timing, now_ms, longest_pass_us);
            longest_pass_us = 0u;
        }
#endif
    }
}
