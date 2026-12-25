/*
 * main.c - ndterm: a TDV 2200 or VT100 terminal inside a terminal window of the operating
 * system, connected by telnet or a serial port.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The screen of the emulated terminal is drawn with ANSI codes and UTF-8 (ansi_out.c), with a
 * status line and a key row on the rows below it. Keys come as the bytes the window sends
 * (keys_in.c); ESC and
 * a letter is ALT and that letter, so Alt+H is HJELP. What the program does with the keys, the
 * menu and the settings is in app.c, shared with ndtermx. When the host closes the connection
 * the program stays, with the last screen, until F12 connects again or quits.
 */
#include <stdio.h>
#include <string.h>

#include "ansi_out.h"
#include "app.h"
#include "keys_in.h"
#include "retroterm/rt_screen.h"
#include "tty.h"
#include "version.h"

#define PROGRAM     "ndterm"
#define EVENTS_MAX  64
#define WAIT_MS     500 /* longest sleep; the statistics are drawn this often at least */
#define ESC_WAIT_MS 50  /* a lone ESC is the ESC key when nothing follows in this time */
#define MCP_WAIT_MS                                                                                \
    10 /* with --mcp: the MCP socket is not waited on, so it is looked at this often */
#define TYPED_MAX  256u
#define MENU_BYTES 32768u

/* The window side of the program; one of it, used by its one thread. */
typedef struct
{
    App app;
    KeysIn keys;
    bool menu_seen; /* the box was on the screen at the last draw */
    MenuPage page;  /* page of the box at the last draw */
    int box_height; /* rows of the box at the last draw */
} Shell;

/* Large: kept out of the stack. */
static RtScreen s_screen;
static AnsiOut s_out;
static char s_frame[ANSI_FRAME_MAX];
static char s_menu[MENU_BYTES];

/* Take what was typed. Returns false when the window is gone. */
static bool read_keys(Shell *shell)
{
    uint8_t typed[TYPED_MAX];
    KeyEvent events[EVENTS_MAX];
    const int got = tty_read(typed, sizeof typed);
    int count = 0;

    if (got < 0)
    {
        return false;
    }
    if (got > 0)
    {
        count = keys_in_feed(&shell->keys, typed, (size_t)got, events, EVENTS_MAX);
    }
    else if (keys_in_waiting(&shell->keys))
    {
        count = keys_in_flush(&shell->keys, events, EVENTS_MAX); /* nothing came after an ESC */
    }
    else
    {
        /* nothing typed */
    }
    for (int i = 0; (i < count) && !shell->app.quit; i++)
    {
        (void)app_event(&shell->app, &events[i]); /* the window gives no text of its own */
    }
    return true;
}

static void draw(Shell *shell)
{
    App *app = &shell->app;
    char status[ANSI_STATUS_MAX + 1u];
    int rows = 0;
    int cols = 0;

    if (app->model_changed)
    {
        memset(&s_screen, 0, sizeof s_screen); /* another terminal: copy all again */
        app->model_changed = false;
    }
    (void)rt_term_copy(app->session.term, &s_screen);
    tty_size(&rows, &cols);
    /* The status line and, on the row below it, the key row, as ndtermx has them; neither with
       "statusbar = off". The line is kept short enough that the key row always fits after it. */
    const int room = (int)(ANSI_STATUS_MAX - sizeof "\n" APP_KEY_ROW) + 1;

    app_status(app, s_screen.lamps, NULL, (cols < room) ? cols : room, status, sizeof status);
    (void)snprintf(&status[strlen(status)], sizeof status - strlen(status), "\n%s", APP_KEY_ROW);
    /* The box covered rows of the screen: when it closes, or a box of another page or height
       comes, all are written again under it. The height is looked at too because the groups
       (Send, Config ...) share one page and the row Disconnect comes and goes. */
    const int area = (s_screen.rows < rows) ? s_screen.rows : rows;

    if (app->menu.open)
    {
        app_prepare_menu(app); /* first: it decides which rows the box has */
    }
    const int box_height = menu_box_height(&app->menu, area);
    const bool new_box = shell->menu_seen && app->menu.open &&
                         ((app->menu.page != shell->page) || (box_height != shell->box_height));

    if (tty_resized() || (shell->menu_seen && !app->menu.open) || new_box)
    {
        ansi_out_reset(&s_out);
    }
    const size_t length =
        ansi_out_frame(&s_out, &s_screen, app->session.settings.statusbar ? status : NULL, rows,
                       cols, s_frame, sizeof s_frame);

    if (app->session.bells > 0u)
    {
        app->session.bells = 0u;
        (void)tty_write("\a", 1u); /* a window without a bell ignores it */
    }
    (void)tty_write(s_frame, length); /* a window that takes nothing more ends with the read */
    /* The statistics change by the second: that page is drawn on each pass. */
    const bool stats = (app->menu.page == MENU_PAGE_STATS);

    if (app->menu.open && ((length > 0u) || app->menu_changed || new_box || stats))
    {
        /* The box goes over what was just written, and the cursor stays hidden under it. */
        (void)tty_write(s_menu, menu_draw(&app->menu, area, cols, s_menu, sizeof s_menu));
    }
    shell->menu_seen = app->menu.open;
    shell->page = app->menu.page;
    shell->box_height = box_height;
    app->menu_changed = false;
}

/* Two rows at the foot of the window: the question, cut to the width, and the answer typed so
   far (a password as stars). */
static void draw_question(const char *text, const char *answer, bool hidden, bool yes_no)
{
    char line[512];
    int rows = 0;
    int cols = 0;
    int length = 0;

    tty_size(&rows, &cols);
    const int room = (cols > 1) ? (cols - 1) : 1;

    length = snprintf(line, sizeof line, "\x1b[%d;1H\x1b[0;7m\x1b[2K%.*s", rows - 1, room, text);
    (void)tty_write(line, ((length > 0) && ((size_t)length < sizeof line)) ? (size_t)length : 0u);
    length = snprintf(line, sizeof line, "\x1b[%d;1H\x1b[0m\x1b[2K%s ", rows,
                      yes_no ? "yes or no, Return:" : "Return (Esc: none):");
    (void)tty_write(line, ((length > 0) && ((size_t)length < sizeof line)) ? (size_t)length : 0u);
    for (const char *c = answer; *c != '\0'; c++)
    {
        (void)tty_write(hidden ? "*" : c, 1u);
    }
    (void)tty_write("\x1b[?25h", 6u); /* the cursor where the next character goes */
}

/* The ask of rt_conn.h: SSH asks about an unknown host key, or for a password, while the
   connection is made. Keys are read raw here, as bytes: printable ones and UTF-8 go into the
   answer, Backspace takes the last byte, Return ends, Esc or Ctrl+C gives no answer. */
static int ask_user(void *ctx, RtConnAsk kind, const char *text, char *answer, size_t cap)
{
    const bool hidden = (kind == RT_CONN_ASK_PASSWORD);
    size_t used = 0u;

    (void)ctx;
    if ((answer == NULL) || (cap == 0u))
    {
        return -1;
    }
    answer[0] = '\0';
    while (true)
    {
        uint8_t in[64];

        draw_question(text, answer, hidden, !hidden);
        tty_wait(-1, WAIT_MS);
        const int got = tty_read(in, sizeof in);

        for (int i = 0; i < got; i++)
        {
            const uint8_t b = in[i];

            if ((b == '\r') || (b == '\n'))
            {
                ansi_out_reset(&s_out); /* the two rows are written again by the next frame */
                return 0;
            }
            if ((b == 0x1Bu) || (b == 0x03u))
            {
                ansi_out_reset(&s_out);
                return -1;
            }
            if (((b == 0x7Fu) || (b == 0x08u)) && (used > 0u))
            {
                used--;
            }
            else if ((b >= 0x20u) && (b != 0x7Fu) && ((used + 1u) < cap))
            {
                answer[used++] = (char)b;
            }
            else
            {
                /* other control bytes are not taken */
            }
            answer[used] = '\0';
        }
        if (got < 0)
        {
            return -1; /* the window is gone */
        }
    }
}

static void run(Shell *shell)
{
    App *app = &shell->app;

    while (!app->quit)
    {
        draw(shell);
        /* A lit lamp must go out on time, and a lone ESC be taken: then the wait is short. */
        const bool short_wait = keys_in_waiting(&shell->keys) || app_lamps_lit(app);

        const int wait_ms = (app->mcp != NULL) ? MCP_WAIT_MS : (short_wait ? ESC_WAIT_MS : WAIT_MS);

        tty_wait(rt_conn_handle(app->session.conn), wait_ms);
        app_tick(app, tty_now_ms());
        if (!read_keys(shell))
        {
            return;
        }
    }
}

int main(int argc, char **argv)
{
    static Shell shell;
    AppOptions options;
    char error[APP_PATH_MAX + 64u];

    if (options_parse(argc, argv, &options, error, sizeof error) != 0)
    {
        (void)fprintf(stderr, "%s: %s\nusage: %s %s\n", PROGRAM, error, PROGRAM, options_usage());
        return 2;
    }
    if (options.help || options.version)
    {
        (void)printf(options.help ? "usage: %s %s\n" : "%s %s\n", PROGRAM,
                     options.help ? options_usage()
                                  : APP_VERSION " (" APP_COMMIT ", " APP_BUILD_DATE ")");
        return 0;
    }
    if (options.shot != NULL)
    {
        /* A picture needs pixels: ndterm draws with characters in a shell window. */
        (void)fprintf(stderr, "%s: --shot needs ndtermx\n", PROGRAM);
        return 2;
    }
    /* The window first: an SSH address of the command line may ask for a password while
       app_start connects, and a password must not be echoed. */
    if (tty_start() != 0)
    {
        (void)fprintf(stderr, "%s: standard input is not a terminal window\n", PROGRAM);
        return 1;
    }
    app_set_ask(&shell.app, ask_user, &shell);
    if (app_start(&shell.app, PROGRAM, &options, error, sizeof error) != 0)
    {
        tty_stop();
        (void)fprintf(stderr, "%s: %s\n", PROGRAM, error);
        return 1;
    }
    /* A line of the settings file that could not be read: in the menu's message line (the
       connect page shows it at a start without an address), and again on stderr at the end,
       because the window has the screen of the terminal until then. */
    menu_message(&shell.app.menu, error);
    run(&shell);
    tty_stop();
    if (error[0] != '\0')
    {
        (void)fprintf(stderr, "%s: %s; the line was left out\n", PROGRAM, error);
    }
    app_stop(&shell.app);
    return 0;
}
