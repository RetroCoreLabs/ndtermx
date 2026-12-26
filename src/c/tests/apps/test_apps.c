/*
 * test_apps.c - the parts of the programs without an operating system: the command line, the
 * ANSI screen writer, the key decoder, the menu and the settings file.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The screen writer is checked by feeding its output to a VT100 terminal of the library: the
 * text that comes out must be the text that went in.
 */
#include "test_support.h"

#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>  /* rmdir */
#include <process.h> /* _getpid */
#define getpid _getpid
#else
#include <unistd.h>
#endif

#include <stdlib.h>

#include "ansi_out.h"
#include "app.h"
#include "data_log.h"
#include "logo_nd.h"
#include "bmp_image.h"
#include "file_view.h"
#include "saver.h"
#include "pen_test.h"
#include "menu.h"
#include "settings.h"
#include "settings_file.h"
#include "keys_in.h"
#include "options.h"
#include "screen_view.h"
#include "text_layer.h"
#include "retroterm/rt_keys.h"
#include "retroterm/rt_screen.h"

static RtScreen s_screen;
static RtScreen s_seen;
static AnsiOut s_out;
static char s_frame[ANSI_FRAME_MAX];

static int parse(const char *line, AppOptions *options, char *error, size_t cap)
{
    static char copy[256]; /* lives on: options keep pointers into the words, as into argv */
    char *argv[16];
    int argc = 0;

    (void)snprintf(copy, sizeof copy, "prog %s", line);
    for (char *word = strtok(copy, " "); (word != NULL) && (argc < 16); word = strtok(NULL, " "))
    {
        argv[argc] = word;
        argc++;
    }
    return options_parse(argc, argv, options, error, cap);
}

static void test_options(void)
{
    AppOptions o;
    char error[160] = "";

    CHECK_INT(parse("--font truetype --mcp 5716", &o, error, sizeof error), 0);
    CHECK_STR(o.font, "truetype");
    CHECK_INT(o.mcp_port, 5716);
    CHECK_INT(parse("--mcp 70000", &o, error, sizeof error), -1);
    CHECK_INT(parse("--feed in.bin --shot out.ppm", &o, error, sizeof error), 0);
    CHECK_STR(o.feed, "in.bin");
    CHECK_STR(o.shot, "out.ppm");
    CHECK(!o.has_address);

    CHECK_INT(parse("", &o, error, sizeof error), 0);
    CHECK(!o.has_address && (o.model == RT_MODEL_TDV2200) && (o.language == RT_LANG_NORWEGIAN));
    CHECK_INT(parse("-m vt100", &o, error, sizeof error), 0);
    CHECK_INT(o.language, RT_LANG_USASCII);
    CHECK_INT(parse("-l us", &o, error, sizeof error), 0);
    CHECK_INT(o.language, RT_LANG_USASCII);
    CHECK_INT(parse("-m vt100 -l no nd100:5001", &o, error, sizeof error), 0);
    CHECK((o.model == RT_MODEL_VT100) && (o.language == RT_LANG_NORWEGIAN) && o.has_address);
    CHECK((o.address.kind == RT_CONN_TELNET) && (o.address.port == 5001));
    CHECK_INT(parse("/dev/ttyS3,19200 --serial", &o, error, sizeof error), 0);
    CHECK((o.address.kind == RT_CONN_SERIAL) && (o.address.baud == 19200));
    CHECK_INT(parse("--version", &o, error, sizeof error), 0);
    CHECK(o.version);
    CHECK_INT(parse("-m vt52", &o, error, sizeof error), -1);
    CHECK_STR(error, "-m takes tdv2200 or vt100, not: vt52");
    CHECK_INT(parse("-l xx", &o, error, sizeof error), -1);
    CHECK_INT(parse("-m", &o, error, sizeof error), -1);
    CHECK_STR(error, "a value is missing after: -m");
    CHECK_INT(parse("--fast", &o, error, sizeof error), -1);
    CHECK_STR(error, "unknown option: --fast");
    CHECK_INT(parse("localhost 2323", &o, error, sizeof error), 0);
    CHECK((o.address.kind == RT_CONN_TELNET) && (o.address.port == 2323));
    CHECK_INT(parse("--ssh ronny@nd100 -p 2222", &o, error, sizeof error), 0);
    CHECK((o.address.kind == RT_CONN_SSH) && (o.address.port == 2222));
    CHECK_STR(o.address.user, "ronny");
    /* --exec: the rest of the words are the program; none is the shell */
    CHECK_INT(parse("-m vt100 --exec gnuplot -p tek.gp", &o, error, sizeof error), 0);
    CHECK((o.address.kind == RT_CONN_EXEC) && (strcmp(o.address.host, "gnuplot -p tek.gp") == 0));
    CHECK(o.model == RT_MODEL_VT100);
    CHECK_INT(parse("--exec", &o, error, sizeof error), 0);
    CHECK((o.address.kind == RT_CONN_EXEC) && (o.address.host[0] == '\0') && o.has_address);
    CHECK(parse("nd100 --exec vttest", &o, error, sizeof error) != 0); /* an address and --exec */
    CHECK_INT(parse("-p 2323 host23", &o, error, sizeof error), 0);
    CHECK_INT(o.address.port, 2323);
    CHECK_INT(parse("--serial /dev/ttyUSB0 19200", &o, error, sizeof error), 0);
    CHECK((o.address.kind == RT_CONN_SERIAL) && (o.address.baud == 19200));
    CHECK_INT(parse("host:23 2323", &o, error, sizeof error), -1);
    CHECK_STR(error, "the address has a port already: host:23");
    CHECK_INT(parse("host 2323 -p 23", &o, error, sizeof error), -1);
    CHECK_STR(error, "a port after the address and with -p: 2323");
    CHECK_INT(parse("host port", &o, error, sizeof error), -1);
    CHECK_STR(error, "not a port: port");
    CHECK_INT(parse("-p 23", &o, error, sizeof error), -1);
    CHECK_STR(error, "a port without an address: 23");
    CHECK_INT(parse("a 1 b", &o, error, sizeof error), -1);
    CHECK_STR(error, "too many words: b");
    CHECK_INT(parse("host:0", &o, error, sizeof error), -1);
    CHECK_INT(options_parse(1, NULL, &o, NULL, 0u), -1);
    CHECK_STR(options_terminal_type(RT_MODEL_TDV2200), "TDV2200");
    CHECK_STR(options_terminal_type(RT_MODEL_VT100), "VT100");
}

/* Feed bytes to a terminal of the model, draw it as ANSI, feed that to a VT100, compare text. */
static void round_trip(RtModel model, const char *bytes, const char *want)
{
    char got[4096];
    RtTerm *term = rt_term_create(model, NULL, NULL);
    RtTerm *window = rt_term_create(RT_MODEL_VT100, NULL, NULL);

    memset(&s_screen, 0, sizeof s_screen);
    memset(&s_seen, 0, sizeof s_seen);
    memset(&s_out, 0, sizeof s_out);
    rt_term_feed(term, (const uint8_t *)bytes, strlen(bytes));
    (void)rt_term_copy(term, &s_screen);
    const size_t length = ansi_out_frame(&s_out, &s_screen, NULL, 24, 80, s_frame, sizeof s_frame);

    CHECK(length > 0u);
    rt_term_feed(window, (const uint8_t *)s_frame, length);
    (void)rt_term_copy(window, &s_seen);
    (void)rt_screen_text(&s_seen, NULL, got, sizeof got);
    got[strcspn(got, "\n")] = '\0'; /* the first row */
    CHECK_STR(got, want);
    rt_term_destroy(term);
    rt_term_destroy(window);
}

static void test_ansi_text(void)
{
    round_trip(RT_MODEL_VT100, "Hello \x1b[1mbold\x1b[0m world", "Hello bold world");
    round_trip(RT_MODEL_VT100, "\x1b(0lqk\x1b(B", "\xe2\x94\x8c\xe2\x94\x80\xe2\x94\x90");
    round_trip(RT_MODEL_TDV2200, "ABC", "ABC");
}

static void test_ansi_changes(void)
{
    RtTerm *term = rt_term_create(RT_MODEL_VT100, NULL, NULL);

    memset(&s_screen, 0, sizeof s_screen);
    memset(&s_out, 0, sizeof s_out);
    (void)rt_term_copy(term, &s_screen);
    const size_t first =
        ansi_out_frame(&s_out, &s_screen, "status", 25, 80, s_frame, sizeof s_frame);

    CHECK(first > 0u);
    CHECK(strstr(s_frame, "\x1b[2J") != NULL);
    CHECK_INT(ansi_out_frame(&s_out, &s_screen, "status", 25, 80, s_frame, sizeof s_frame), 0);
    rt_term_feed(term, (const uint8_t *)"x", 1u);
    (void)rt_term_copy(term, &s_screen);
    const size_t one = ansi_out_frame(&s_out, &s_screen, "status", 25, 80, s_frame, sizeof s_frame);

    CHECK((one > 0u) && (one < 400u)); /* one row and the cursor, not the whole screen */
    CHECK(strstr(s_frame, "\x1b[2J") == NULL);
    CHECK(ansi_out_frame(&s_out, &s_screen, "status 2", 25, 80, s_frame, sizeof s_frame) > 0u);
    CHECK(ansi_out_frame(&s_out, &s_screen, "status 2", 30, 100, s_frame, sizeof s_frame) > first);
    CHECK_INT(ansi_out_frame(&s_out, &s_screen, NULL, 25, 80, s_frame, 10u) > 10u, 0);
    CHECK_INT(ansi_out_frame(NULL, &s_screen, NULL, 25, 80, s_frame, sizeof s_frame), 0);
    rt_term_destroy(term);
}

static void test_ansi_char(void)
{
    RtCell cell = {.codepoint = 0x01u};

    CHECK_INT(ansi_out_char(&cell), 0x2401);
    cell.codepoint = 0x7Fu;
    CHECK_INT(ansi_out_char(&cell), 0x2421);
    cell.codepoint = 0x85u;
    CHECK_INT(ansi_out_char(&cell), 0xFFFD);
    cell.codepoint = 0u;
    CHECK_INT(ansi_out_char(&cell), 0x20);
    CHECK_INT(ansi_out_char(NULL), 0x20);
}

/* Decode bytes and give the events as text: K:host:mods, T:codepoint:mods. */
static const char *decoded(const char *bytes, bool flush)
{
    static char text[256];
    KeysIn in = {0};
    KeyEvent events[16];
    int count = keys_in_feed(&in, (const uint8_t *)bytes, strlen(bytes), events, 16);

    if (flush)
    {
        count += keys_in_flush(&in, &events[count], 16 - count);
    }
    text[0] = '\0';
    for (int i = 0; i < count; i++)
    {
        const size_t used = strlen(text);
        const KeyEvent *e = &events[i];

        if (e->kind == KEY_EVENT_KEY)
        {
            (void)snprintf(&text[used], sizeof text - used, "K%d:%u ", e->host, e->mods);
        }
        else
        {
            (void)snprintf(&text[used], sizeof text - used, "T%x:%u ", e->codepoint, e->mods);
        }
    }
    return text;
}

static void test_keys_in(void)
{
    CHECK_STR(decoded("a\r\x7f\t", false), "T61:0 K13:0 K8:0 K9:0 ");
    CHECK_STR(decoded("\x1bh", false), "K72:4 "); /* Alt+H */
    CHECK_STR(decoded("\x1bH", false), "K72:5 "); /* Alt+Shift+H */
    CHECK_STR(decoded("\x1b[A\x1bOB", false), "K38:0 K40:0 ");
    CHECK_STR(decoded("\x1b[1;5C", false), "K39:2 "); /* Ctrl+Right */
    CHECK_STR(decoded("\x1b[3~\x1b[2;3~", false), "K46:0 K45:4 ");
    CHECK_STR(decoded("\x1bOP\x1b[24~", false), "K112:0 K123:0 ");
    CHECK_STR(decoded("\x1b[Z", false), "K9:1 ");
    CHECK_STR(decoded("\x01\x1d", false), "K65:2 T1d:0 "); /* Ctrl+] goes to the host */
    CHECK_STR(decoded("\xc3\xa6", false), "Te6:0 ");
    CHECK_STR(decoded("\x1b", false), "");
    CHECK_STR(decoded("\x1b", true), "K27:0 ");
    CHECK_STR(decoded("\x1b[", true), "T5b:4 "); /* Alt+[ */
    CHECK_STR(decoded("\xc3", true), "Tfffd:0 ");
    CHECK_STR(decoded("\x1b[99~x", false), "T78:0 ");  /* not a key: dropped */
    CHECK_STR(decoded("\x1b\x1b[A", false), "K38:4 "); /* Alt+Up */

    /* A sequence cut in two by the window is put together. */
    KeysIn in = {0};
    KeyEvent events[4];

    CHECK_INT(keys_in_feed(&in, (const uint8_t *)"\x1b[1", 3u, events, 4), 0);
    CHECK(keys_in_waiting(&in));
    CHECK_INT(keys_in_feed(&in, (const uint8_t *)"5~", 2u, events, 4), 1);
    CHECK_INT(events[0].host, RT_HOST_F1 + 4);
    CHECK(!keys_in_waiting(&in));
}

/* Press a key, or type a character, in the menu. */
static MenuAction menu_key(Menu *menu, int host)
{
    const KeyEvent event = {.kind = KEY_EVENT_KEY, .host = host};

    return menu_event(menu, &event);
}

static MenuAction menu_char(Menu *menu, char c)
{
    const KeyEvent event = {.kind = KEY_EVENT_TEXT, .codepoint = (uint8_t)c};

    return menu_event(menu, &event);
}

static void menu_type(Menu *menu, const char *text);

/* Rows the box in text covers, from the cursor positions (CSI row ; col H) in it. */
static int rows_drawn(const char *text)
{
    int first = 1000;
    int last = 0;

    for (const char *at = strstr(text, "\x1b["); at != NULL; at = strstr(at + 2, "\x1b["))
    {
        int row = 0;
        int col = 0;
        char end = '\0';

        if ((sscanf(at + 2, "%d;%d%c", &row, &col, &end) == 3) && (end == 'H'))
        {
            first = (row < first) ? row : first;
            last = (row > last) ? row : last;
        }
    }
    return (last >= first) ? (last - first + 1) : 0;
}

/* ndterm clears the window when the box gets another height. The groups share one page, so it
   is the height that must tell them apart; without it the old box stayed round a smaller one
   (seen 25 December 2026: main menu, then Send). */
static void test_menu_box_height(void)
{
    static char box[32768];
    Menu menu = {0};
    AppSettings settings;

    settings_defaults(&settings);
    CHECK_INT(menu_box_height(NULL, 25), 0);
    CHECK_INT(menu_box_height(&menu, 25), 0); /* closed */
    menu_sync(&menu, &settings, false);
    menu_open(&menu, MENU_PAGE_MAIN);
    const int alone = menu_box_height(&menu, 25);

    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK_INT(alone, rows_drawn(box));
    menu_sync(&menu, &settings, true); /* the row Disconnect comes */
    const int connected = menu_box_height(&menu, 25);

    CHECK_INT(connected, alone + 1);
    CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE); /* Send */
    CHECK_INT(menu.page, MENU_PAGE_MAIN);                  /* the same page */
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "Send break") != NULL);
    CHECK_INT(menu_box_height(&menu, 25), rows_drawn(box));
    CHECK(menu_box_height(&menu, 25) < connected);
}

static void test_menu(void)
{
    static char box[32768];
    Menu menu = {0};
    AppSettings settings;

    settings_defaults(&settings);
    menu_sync(&menu, &settings, false);
    menu_open(&menu, MENU_PAGE_MAIN);
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "Connect ...") == NULL); /* Hosts has Quick connect */
    CHECK(strstr(box, "Disconnect") == NULL);  /* only while connected */
    CHECK(strstr(box, "Hosts ...") != NULL);
    CHECK(strstr(box, "Config ...") != NULL); /* the rows are in groups, each a page */
    CHECK(strstr(box, "Emulation") == NULL);
    menu_sync(&menu, &settings, true);
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "Disconnect") != NULL);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_DISCONNECT);

    /* Config: the sixth row (Disconnect, Hosts, Send, Screen, Information, Config; no Files
       group: the PC gives no file list) opens its group's page. */
    for (int i = 0; i < 5; i++)
    {
        CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    }
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu.page, MENU_PAGE_MAIN);
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "Emulation         : TDV 2200") != NULL);
    CHECK(strstr(box, "ALT keys ...") != NULL);

    /* Emulation: the first row, then VT100; back on the Config page. */
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu.page, MENU_PAGE_MODEL);
    CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_SET_MODEL);
    CHECK_INT(menu.model, RT_MODEL_VT100);
    CHECK_INT(menu.page, MENU_PAGE_MAIN);
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "Keyboard language") != NULL); /* still the Config page */

    /* Language: N jumps to Norwegian. */
    CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu_char(&menu, 'n'), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_SET_LANGUAGE);
    CHECK_INT(menu.language, RT_LANG_NORWEGIAN);

    /* Local echo: Return turns it on, and the menu stays on the row. */
    CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    CHECK_INT(menu.settings.echo, false);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_SET_ECHO);
    CHECK_INT(menu.settings.echo, true);
    CHECK_INT(menu.page, MENU_PAGE_MAIN);

    /* Esc: one level up, to the first page on the Config row; Up to Send, which opens. */
    CHECK_INT(menu_key(&menu, RT_HOST_ESCAPE), MENU_NONE);
    CHECK_INT(menu.group, 0);
    CHECK_INT(menu.selected, 5);
    for (int i = 0; i < 3; i++)
    {
        CHECK_INT(menu_key(&menu, RT_HOST_UP), MENU_NONE);
    }
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);

    /* Send a key: H jumps to the first key whose name starts with H. */
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu.page, MENU_PAGE_SEND);
    CHECK_INT(menu_char(&menu, 'h'), MENU_NONE);
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "Alt+H") != NULL); /* the PC keys that send it */
    CHECK_INT(menu_char(&menu, 's'), MENU_NONE);
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "SLUTT") != NULL);
    CHECK(strstr(box, "End Alt+X") != NULL);
    CHECK_INT(menu_key(&menu, RT_HOST_HOME), MENU_NONE);
    CHECK_INT(menu_char(&menu, 'h'), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_PRESS);
    CHECK_STR(rt_keys_info(menu.key)->name, "HJELP");
    CHECK(!menu.open);

    /* Config: the Status bar row turns it off, and the menu stays on the row. On the PC the
       rows are Emulation, Keyboard language, Local echo, Enter sends, PUSH keys, ALT keys,
       Status bar, Data log. The two screen saver rows are only on the board, the one program
       that draws a saver (Ronny, 25 December 2026). */
    menu_open(&menu, MENU_PAGE_MAIN);
    for (int i = 0; i < 5; i++)
    {
        CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    }
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "Status bar        : on") != NULL);
    CHECK(strstr(box, "Screen saver") == NULL);
    CHECK(strstr(box, "Saver starts") == NULL);
    for (int i = 0; i < 6; i++)
    {
        CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    }
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_SET_STATUSBAR);
    CHECK_INT(menu.settings.statusbar, false);
    CHECK_INT(menu.selected, 6);

    /* ALT keys: the sixth row of Config; Alt+H is the first; give it no key. */
    menu_open(&menu, MENU_PAGE_MAIN);
    for (int i = 0; i < 5; i++)
    {
        CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    }
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    for (int i = 0; i < 5; i++)
    {
        CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    }
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu.page, MENU_PAGE_ALT);
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "Alt+H          G53  HJELP") != NULL);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu.page, MENU_PAGE_ALT_PICK);
    CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_SET_ALT);
    CHECK_INT(menu.slot, 0);
    CHECK_INT(menu.key, RT_KEYMAP_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_ESCAPE), MENU_NONE);
    CHECK_INT(menu.page, MENU_PAGE_MAIN); /* the Config page */
    CHECK_INT(menu.selected, 5);          /* on the ALT keys row */
    CHECK_INT(menu_key(&menu, RT_HOST_ESCAPE), MENU_NONE);
    CHECK_INT(menu.group, 0); /* the first page */
    CHECK_INT(menu_key(&menu, RT_HOST_ESCAPE), MENU_CLOSE);
    CHECK(!menu.open);
    CHECK_INT(menu_draw(&menu, 25, 80, box, sizeof box), 0);

    /* Quick connect: the kind of connection, then the rows of that kind. */
    menu_sync(&menu, &settings, false);
    menu_last(&menu, "");
    menu_open(&menu, MENU_PAGE_CONNECT);
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "Connection        : < Telnet >") != NULL);
    CHECK(strstr(box, "Port              : 23") != NULL);
    CHECK_INT(menu_key(&menu, RT_HOST_END), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE); /* no host yet */
    CHECK_STR(menu.message, "no host");
    CHECK_INT(menu_key(&menu, RT_HOST_HOME), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE); /* type the host */
    CHECK(menu.editing != 0);
    menu_type(&menu, "local host"); /* a blank would split the address: not taken */
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu.editing, 0);
    CHECK_INT(menu_key(&menu, RT_HOST_END), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_CONNECT);
    CHECK_STR(menu.line, "localhost 23");
    /* SSH: the port follows the kind, and a user row comes. */
    CHECK_INT(menu_key(&menu, RT_HOST_HOME), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RIGHT), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_END), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_UP), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    menu_type(&menu, "ronny");
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_END), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_CONNECT);
    CHECK_STR(menu.line, "--ssh ronny@localhost 22");
    /* Serial: device, speed and frame; the host is kept for going back. */
    CHECK_INT(menu_key(&menu, RT_HOST_HOME), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RIGHT), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    menu_type(&menu, "/dev/ttyS0");
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RIGHT), MENU_NONE); /* 9600 to 19200 */
    CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RIGHT), MENU_NONE); /* 8N1 to 7E1 */
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "Speed             : < 19200 >") != NULL);
    CHECK_INT(menu_key(&menu, RT_HOST_END), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_CONNECT);
    CHECK_STR(menu.line, "serial:/dev/ttyS0,19200,7E1");
    CHECK_INT(menu_key(&menu, RT_HOST_HOME), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_LEFT), MENU_NONE); /* back to SSH */
    CHECK_STR(menu.form.host, "localhost");
    /* Esc goes back to the list of hosts, on Quick connect. */
    CHECK_INT(menu_key(&menu, RT_HOST_ESCAPE), MENU_NONE);
    CHECK_INT(menu.page, MENU_PAGE_HOSTS);
    CHECK_INT(menu.selected, 1);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu.page, MENU_PAGE_CONNECT);
    /* It starts with the last address. */
    menu_last(&menu, "nd100 2323");
    menu_open(&menu, MENU_PAGE_CONNECT);
    CHECK_STR(menu.form.host, "nd100");
    CHECK_INT(menu.form.port, 2323);
    menu_message(&menu, "connect to localhost port 23: Connection refused");
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "Connection refused") != NULL);
    CHECK_INT(menu_key(&menu, RT_HOST_F1 + 11), MENU_CLOSE);
    CHECK_STR(menu_language_name(RT_LANG_SWEDISH), "Swedish");
}

/* Type a text in the menu. */
static void menu_type(Menu *menu, const char *text)
{
    for (const char *c = text; *c != '\0'; c++)
    {
        (void)menu_char(menu, *c);
    }
}

/* The Files page keys: those of Norton and Midnight Commander where they have one (F3 view,
   F5 copy, F6 rename, F7 mkdir, F8 delete; Ronny, 11 December 2026), and the footer names
   each key over its word. */
static void test_menu_file_keys(void)
{
    static Menu menu;
    static const char *const k_names[] = {"A.TXT"};
    static const char *const k_lines[] = {"A.TXT   5"};
    AppSettings settings;
    char box[16384];

    settings_defaults(&settings);
    menu_sync(&menu, &settings, false);
    menu.is_board = true;
    menu.file_names = k_names;
    menu.file_lines = k_lines;
    menu.file_count = 1;
    menu_open(&menu, MENU_PAGE_FILES);
    CHECK(menu_draw(&menu, 24, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "F5    F6      F7     F8      F9        F10") != NULL);
    CHECK(strstr(box, "copy  rename  mkdir  delete  stick/SD  kermit") != NULL);
    CHECK_INT(menu_key(&menu, RT_HOST_F1 + 2), MENU_FILE); /* F3 */
    CHECK_INT(menu.key, MENU_FILE_VIEW);
    CHECK_INT(menu_key(&menu, RT_HOST_F1 + 4), MENU_FILE); /* F5 */
    CHECK_INT(menu.key, MENU_FILE_COPY);
    CHECK_INT(menu_key(&menu, RT_HOST_F1 + 5), MENU_NONE); /* F6: the new name is asked */
    CHECK_INT(menu.page, MENU_PAGE_FILE_NAME);
    CHECK_INT(menu.key, MENU_FILE_RENAME);
    CHECK_INT(menu_key(&menu, RT_HOST_ESCAPE), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_F1 + 6), MENU_NONE); /* F7: the folder name is asked */
    CHECK_INT(menu.key, MENU_FILE_MKDIR);
    CHECK_INT(menu_key(&menu, RT_HOST_ESCAPE), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_F1 + 7), MENU_NONE); /* F8: the delete question */
    CHECK_INT(menu.page, MENU_PAGE_FILE_DELETE);
    CHECK_INT(menu.selected, 0); /* on No */
    CHECK_INT(menu_key(&menu, RT_HOST_ESCAPE), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_F1 + 8), MENU_FILE); /* F9 */
    CHECK_INT(menu.key, MENU_FILE_DRIVE);
}

/* Colours: only in a program that has them (ndtermx); a set, own colours, a bad line. */
static void test_menu_colours(void)
{
    static Menu menu;
    AppSettings settings;
    char box[16384];

    settings_defaults(&settings);
    menu_sync(&menu, &settings, false);
    menu_open(&menu, MENU_PAGE_MAIN);
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "Colours") == NULL); /* ndterm */
    CHECK(strstr(box, "Screen font") == NULL);
    menu.has_colours = true;
    /* Hosts, Send, Screen, Information, Config (no Disconnect: not connected; no Files: no file
       list); Config opens its page, Colours after Emulation .. ALT keys. */
    for (int i = 0; i < 4; i++)
    {
        CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    }
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "Colours           : RetroTerm") != NULL);
    CHECK(strstr(box, "Emulation") != NULL); /* the first row of Config */
    for (int i = 0; i < 6; i++)
    {
        CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE); /* to Colours */
    }
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu.page, MENU_PAGE_COLOURS);
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "#00FF88 on #001911  (in use)") != NULL);
    CHECK_INT(menu_char(&menu, 'a'), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_SET_COLOURS);
    CHECK_INT(menu.colours.set, 1); /* Amber */
    CHECK_INT(menu.page, MENU_PAGE_MAIN);
    CHECK_INT(menu.selected, 6); /* the Colours row of the Config page */

    /* Screen font: the next row; Return goes ROM, TrueType, ROM and stays on the row. */
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "Screen font       : ROM") != NULL);
    CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_SET_FONT);
    CHECK_STR(menu.font, "truetype");
    CHECK_INT(menu.selected, 7); /* Screen font, after Colours */
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "Screen font       : TrueType") != NULL);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_SET_FONT);
    CHECK_STR(menu.font, "rom");
    CHECK_INT(menu_key(&menu, RT_HOST_UP), MENU_NONE);

    /* Own colours: the last row; the line starts with the colours in use. */
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_END), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu.page, MENU_PAGE_OWN);
    CHECK_STR(menu.line, "#00FF88 #001911");
    menu.line[0] = '\0';
    for (const char *c = "#123456"; *c != '\0'; c++)
    {
        CHECK_INT(menu_char(&menu, (uint32_t)*c), MENU_NONE);
    }
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE); /* one colour is not enough */
    CHECK(strstr(menu.message, "Two colours") != NULL);
    for (const char *c = " abcdef"; *c != '\0'; c++)
    {
        CHECK_INT(menu_char(&menu, (uint32_t)*c), MENU_NONE);
    }
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_SET_COLOURS);
    CHECK_INT(menu.colours.set, RT_COLOURS_OWN);
    CHECK(menu.colours.foreground == 0xFF123456u);
    CHECK(menu.colours.background == 0xFFABCDEFu);
    CHECK_INT(menu.page, MENU_PAGE_COLOURS);
    CHECK_INT(menu_key(&menu, RT_HOST_ESCAPE), MENU_NONE);
    CHECK_INT(menu.page, MENU_PAGE_MAIN);
    CHECK_INT(menu.selected, 6); /* Colours, on the Config page */
}

/* PUSH keys: kept in the settings as hex, through a reset of the terminal, and typed in the
   F12 page with <1B> for a byte. */
static void test_push_keys(void)
{
    static AppSettings settings;
    static AppSettings back;
    static char text[SETTINGS_TEXT_MAX + 1u];
    static char box[32768];
    static Menu menu;
    size_t length = 0u;

    /* settings: push.5 = 44617461 ("Data", the 2215 manual's example of 7.5) */
    settings_defaults(&settings);
    CHECK_INT(settings_parse(&settings, "push.5 = 44617461\n", "test", NULL, 0u), 0);
    CHECK_INT(settings.push_length[4], 4);
    CHECK(memcmp(settings.push[4], "Data", 4u) == 0);
    CHECK(settings_write(&settings, text, sizeof text) > 0);
    CHECK(strstr(text, "push.5 = 44617461\n") != NULL);
    settings_defaults(&back);
    CHECK_INT(settings_parse(&back, text, "test", NULL, 0u), 0);
    CHECK_INT(back.push_length[4], 4);
    CHECK_INT(settings_parse(&back, "push.1 = 4142434445464748494A4B4C4D\n", "test", NULL, 0u),
              -1); /* 13 bytes: P1 holds 12 */

    /* the terminal: a load from the host counts, and a reset (ESC c) keeps the keys */
    RtTerm *const term = rt_term_create(RT_MODEL_TDV2200, NULL, NULL);

    CHECK(term != NULL);
    rt_term_feed(term, (const uint8_t *)"\x1bPP0544617461\x1b\\", 15u);
    CHECK_INT((int)rt_term_push_loads(term), 1);
    CHECK(rt_term_push_key(term, 5, &length) != NULL);
    CHECK_INT((int)length, 4);
    rt_term_reset(term);
    CHECK(rt_term_push_key(term, 5, &length) != NULL);
    rt_term_destroy(term);

    /* the menu: Config, PUSH keys, P1, type "ok<0D>" */
    settings_defaults(&settings);
    menu_sync(&menu, &settings, false);
    menu_open(&menu, MENU_PAGE_MAIN);
    for (int i = 0; i < 4; i++)
    {
        CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE); /* Hosts .. Information, Config */
    }
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    for (int i = 0; i < 4; i++)
    {
        CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE); /* PUSH keys, the fifth row */
    }
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu.page, MENU_PAGE_PUSH);
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "P1          12 : (empty)") != NULL);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu.page, MENU_PAGE_PUSH_EDIT);
    for (const char *c = "ok<0D>"; *c != '\0'; c++)
    {
        CHECK_INT(menu_char(&menu, (uint32_t)*c), MENU_NONE);
    }
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_SET_PUSH);
    CHECK_INT(menu.slot, 0);
    CHECK_INT(menu.settings.push_length[0], 3);
    CHECK(memcmp(menu.settings.push[0], "ok\r", 3u) == 0);
    CHECK_INT(menu.page, MENU_PAGE_PUSH);
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "P1          12 : ok<0D>") != NULL);
}

/* The data log: time, direction, <XX> for control bytes, a new line on a change of direction
   and after a received LF. */
static void test_data_log(void)
{
    static DataLog log;

    memset(&log, 0, sizeof log);
    log.now_ms = 12345u;
    data_log_add(&log, DATA_LOG_SENT, (const uint8_t *)"ls\r", 3u);
    log.now_ms = 12401u;
    data_log_add(&log, DATA_LOG_RECEIVED, (const uint8_t *)"a<b\r\nc", 6u);
    CHECK_STR(log.text, "[     12.345] >> ls<0D>\n[     12.401] << a<3C>b<0D><0A>\n"
                        "[     12.401] << c");
}

static void test_menu_quit_stats(void)
{
    static char box[32768];
    Menu menu = {0};
    AppSettings settings;

    settings_defaults(&settings);
    menu_sync(&menu, &settings, false);
    menu_open(&menu, MENU_PAGE_MAIN);
    CHECK_INT(menu_key(&menu, RT_HOST_END), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_QUIT); /* not connected: no question */

    menu_sync(&menu, &settings, true);
    menu_open(&menu, MENU_PAGE_MAIN);
    CHECK_INT(menu_key(&menu, RT_HOST_END), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu.page, MENU_PAGE_QUIT);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE); /* No is chosen first */
    CHECK_INT(menu.page, MENU_PAGE_MAIN);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu_char(&menu, 'Y'), MENU_QUIT);

    menu_open(&menu, MENU_PAGE_MAIN);
    CHECK_INT(menu_key(&menu, RT_HOST_END), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_UP), MENU_NONE); /* Config, above Quit */
    CHECK_INT(menu_key(&menu, RT_HOST_UP), MENU_NONE); /* Information, above Config */
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE); /* Statistics, its first row */
    CHECK_INT(menu.page, MENU_PAGE_STATS);
    menu_stats_clear(&menu);
    menu_stat(&menu, "Keys sent : 12");
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "Keys sent : 12") != NULL);
    CHECK(strstr(box, "\x1b[0;30;46m Up/Down, Return") != NULL); /* help line: its own bar */
    CHECK_INT(menu_key(&menu, RT_HOST_ESCAPE), MENU_NONE);
    CHECK_INT(menu.page, MENU_PAGE_MAIN);
    CHECK_INT(menu.selected, 0); /* back on Statistics, on the Information page */

    /* Clear screen: the first row of the Screen page (Disconnect, Hosts, Send, Screen; Ronny,
       10 December 2026: under Screen). */
    menu_open(&menu, MENU_PAGE_MAIN);
    for (int i = 0; i < 3; i++)
    {
        CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    }
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_HOME), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_CLEAR);
    CHECK(!menu.open);
}

/* The groups of the first page and the Tests page (Ronny, 11 December 2026): Send, Screen,
   Files, Information, Config; Screen only actions with the test rows on a Tests page, Esc from
   Tests back to Screen on "Tests ...", every setting in Config, and a group with no row to show
   is not shown. */
static void test_menu_groups(void)
{
    static char box[32768];
    Menu menu = {0};
    AppSettings settings;

    settings_defaults(&settings); /* TDV 2200: the light pen test is shown */
    menu_sync(&menu, &settings, false);
    menu_open(&menu, MENU_PAGE_MAIN);
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    {
        static const char *const k_order[] = {"Hosts ...",       "Send ...",   "Screen ...",
                                              "Information ...", "Config ...", "Quit"};
        const char *last = box;

        for (size_t i = 0u; i < (sizeof k_order / sizeof k_order[0]); i++)
        {
            const char *at = strstr(box, k_order[i]);

            CHECK((at != NULL) && (at > last));
            last = (at != NULL) ? at : last;
        }
        CHECK(strstr(box, "Terminal ...") == NULL); /* the Terminal group is gone */
        CHECK(strstr(box, "Files ...") == NULL);    /* the PC gives no file list: no Files group */
    }

    /* Screen on the PC: Clear screen, then "Tests ..." with the light pen test only (no test
       pictures: has_tests is false). Hosts, Send, Screen. */
    CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_END), MENU_NONE);
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "Tests ...") != NULL);
    CHECK(strstr(box, "Status bar") == NULL);     /* a setting: in Config */
    CHECK(strstr(box, "Light pen test") == NULL); /* on the Tests page, not on Screen */
    {
        const int tests_row = menu.selected;

        CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
        CHECK_INT(menu.page, MENU_PAGE_MAIN);
        CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
        CHECK(strstr(box, "Light pen test") != NULL);
        CHECK(strstr(box, "Test picture") == NULL);
        CHECK(strstr(box, "Clear screen") == NULL);
        CHECK_INT(menu_key(&menu, RT_HOST_ESCAPE), MENU_NONE);
        CHECK_INT(menu.page, MENU_PAGE_MAIN);
        CHECK_INT(menu.selected, tests_row); /* back on Screen, on "Tests ..." */
        CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
        CHECK(strstr(box, "Clear screen") != NULL);
    }
    CHECK_INT(menu_key(&menu, RT_HOST_ESCAPE), MENU_NONE);
    CHECK_INT(menu.group, 0);
    CHECK_INT(menu.selected, 2); /* back on the Screen row */

    /* With test pictures the Tests page has all three, in order; Return on one closes the menu. */
    menu.has_tests = true;
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_END), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_HOME), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_TEST_GRID);
    CHECK(!menu.open);

    /* VT100 and no test pictures: no row on the Tests page, so no "Tests ..." row. */
    settings.model = RT_MODEL_VT100;
    menu.has_tests = false;
    menu_sync(&menu, &settings, false);
    menu_open(&menu, MENU_PAGE_MAIN);
    CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "Clear screen") != NULL);
    CHECK(strstr(box, "Tests ...") == NULL);

    /* A board (is_board, a file list, every row given): the first page has no Quit; Files ..., Format SD card; Config has all 16 rows in order, Data log last. */
    {
        static const char *const k_names[] = {"A.TXT"};
        static const char *const k_lines[] = {"A.TXT 1"};
        static const char *const k_modes[] = {"640x480"};
        static const char *const k_config[] = {
            "Emulation",   "Keyboard language", "Local echo",   "Enter sends",
            "PUSH keys",   "ALT keys",          "PC keyboard",  "Mouse speed",
            "Video mode",  "Colours",           "Screen font",  "keyboard (Shift+F11)",
            "Status bar",  "Screen saver",      "Saver starts", "Save files to",
            "Data log",    "Kermit auto-recv"};
        const char *last = box;

        settings.model = RT_MODEL_TDV2200;
        menu_sync(&menu, &settings, false);
        menu.is_board = true;
        menu.has_colours = true;
        menu.file_names = k_names;
        menu.file_lines = k_lines;
        menu.file_count = 1;
        menu.video_modes = k_modes;
        menu.video_count = 1;
        menu_open(&menu, MENU_PAGE_MAIN);
        CHECK(menu_draw(&menu, 24, 80, box, sizeof box) > 0u);
        CHECK(strstr(box, "Files ...") != NULL);

        /* Files: Files ..., Format SD card; Esc from Format SD lands on its row */
        CHECK_INT(menu_key(&menu, RT_HOST_HOME), MENU_NONE);
        for (int i = 0; i < 3; i++)
        {
            CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE); /* Send, Screen, Files */
        }
        CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
        CHECK(menu_draw(&menu, 24, 80, box, sizeof box) > 0u);
        CHECK(strstr(box, "Format SD card") != NULL);
        CHECK(strstr(box, "Data log") == NULL); /* a setting: in Config */
        CHECK_INT(menu_key(&menu, RT_HOST_END), MENU_NONE);
        CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
        CHECK_INT(menu.page, MENU_PAGE_FORMAT_SD);
        CHECK_INT(menu_key(&menu, RT_HOST_ESCAPE), MENU_NONE);
        CHECK_INT(menu.page, MENU_PAGE_MAIN);
        CHECK_INT(menu.selected, 1); /* Format SD card, the last row of Files */
        CHECK_INT(menu_key(&menu, RT_HOST_ESCAPE), MENU_NONE);
        CHECK_INT(menu.selected, 3); /* the Files row (Hosts, Send, Screen, Files) */

        /* Config: last row of the first page on a board (no Quit) */
        CHECK_INT(menu_key(&menu, RT_HOST_END), MENU_NONE);
        CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
        CHECK(menu_draw(&menu, 24, 80, box, sizeof box) > 0u);
        for (size_t i = 0u; i < (sizeof k_config / sizeof k_config[0]); i++)
        {
            const char *at = strstr(box, k_config[i]);

            CHECK((at != NULL) && (at > last));
            last = (at != NULL) ? at : last;
        }

        /* A short box scrolls: 12 rows show 6 list rows; End shows Data log and not Emulation,
           Home the other way. */
        CHECK_INT(menu_key(&menu, RT_HOST_END), MENU_NONE);
        CHECK_INT(menu.selected, 17);
        CHECK(menu_draw(&menu, 12, 80, box, sizeof box) > 0u);
        CHECK(strstr(box, "Kermit auto-recv") != NULL);
        CHECK(strstr(box, "Emulation") == NULL);
        CHECK_INT(menu_key(&menu, RT_HOST_HOME), MENU_NONE);
        CHECK(menu_draw(&menu, 12, 80, box, sizeof box) > 0u);
        CHECK(strstr(box, "Emulation") != NULL);
        CHECK(strstr(box, "Data log") == NULL);

        /* Video mode (row 8): Esc from its page back on its row of Config */
        for (int i = 0; i < 8; i++)
        {
            CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
        }
        CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
        CHECK_INT(menu.page, MENU_PAGE_VIDEO);
        CHECK_INT(menu_key(&menu, RT_HOST_ESCAPE), MENU_NONE);
        CHECK_INT(menu.page, MENU_PAGE_MAIN);
        CHECK_INT(menu.selected, 8);
        CHECK_INT(menu_key(&menu, RT_HOST_ESCAPE), MENU_NONE);
        CHECK_INT(menu.group, 0);
    }
}

/* The status line: lamps as blank cells for a window, only lit lamps in text, no "| - |". */
static void test_status(void)
{
    static App app;
    AppOptions options;
    AppLeds leds;
    char text[APP_STATUS_MAX + 1u];
    char error[160];
    const RtLampState none[RT_LAMPS] = {RT_LAMP_OFF, RT_LAMP_OFF, RT_LAMP_OFF, RT_LAMP_OFF};
    const RtLampState msg[RT_LAMPS] = {RT_LAMP_OFF, RT_LAMP_OFF, RT_LAMP_OFF, RT_LAMP_BLINK};

    /* Settings of a folder in the build folder, never those of the user. */
#ifdef _WIN32
    CHECK_INT(_putenv_s("XDG_CONFIG_HOME", "test-config"), 0); /* Windows has no setenv */
#else
    CHECK_INT(setenv("XDG_CONFIG_HOME", "test-config", 1), 0);
#endif
    CHECK_INT(parse("", &options, error, sizeof error), 0);
    CHECK_INT(app_start(&app, "test_apps", &options, error, sizeof error), 0);
    app_status(&app, none, NULL, 200, text, sizeof text);
    CHECK(strstr(text, "| - |") == NULL);
    /* The line ends with the lamps: "F12 menu" is on the key row now (APP_KEY_ROW). */
    CHECK(strstr(text, "| not connected ") != NULL);
    /* tx and rx at the right end, next to the F12 key below (Ronny, 9 December 2026) */
    CHECK_INT((int)strlen(text), 200);
    CHECK(strcmp(&text[200 - strlen("| tx ( ) rx ( )")], "| tx ( ) rx ( )") == 0);
    CHECK(strstr(text, "F12") == NULL);
    CHECK(strstr(text, "disconnected") == NULL);
    app_status(&app, msg, NULL, 200, text, sizeof text);
    CHECK(strstr(text, "rx ( ) | MSG") != NULL);
    app_status(&app, none, &leds, 200, text, sizeof text);
    CHECK_INT(leds.count, 2);
    CHECK(strstr(text, " tx  rx ") != NULL); /* each lamp right after its name, 8 cells */
    for (int i = 0; i < leds.count; i++)
    {
        CHECK(text[leds.col[i]] == ' '); /* the cell the window draws the lamp in */
        CHECK(text[leds.col[i] - 1] == 'x'); /* right after "tx" or "rx" */
    }
    app.menu.has_colours = true; /* ndtermx: the lamps are on its drawn keyboard */
    app_status(&app, msg, &leds, 200, text, sizeof text);
    CHECK(strstr(text, "MSG") == NULL);
    app.menu.has_colours = false; /* the board: no drawn keyboard, the lamps on the line */
    app_status(&app, msg, &leds, 200, text, sizeof text);
    CHECK(strstr(text, "| MSG") != NULL);
    /* Narrow: whole parts drop out, nothing is cut, and the line never passes the width. */
    for (int width = 10; width <= 90; width++)
    {
        app_status(&app, none, &leds, width, text, sizeof text);
        CHECK((int)strlen(text) <= width);
    }
    /* The name of the key sent stays after tx for a second (Ronny, 20 December 2026), so the
       board shows that the left Windows key gave FUNK (pc-keymap.json windowsKeyRule). */
    rt_keys_set_windows_key(true);
    app_tick(&app, 10000u);
    (void)session_key(&app.session, RT_HOST_LWIN, 0u);
    app_status(&app, none, NULL, 200, text, sizeof text);
    CHECK(strstr(text, "| tx ( ) FUNK rx ( )") != NULL);
    app_status(&app, none, &leds, 200, text, sizeof text);
    CHECK(strstr(text, " tx  FUNK rx ") != NULL);
    CHECK(text[leds.col[1] - 1] == 'x'); /* the rx lamp still right after "rx" */
    CHECK(app_lamps_lit(&app));          /* so the line is drawn again when the name goes */
    app_tick(&app, 10999u);
    app_status(&app, none, NULL, 200, text, sizeof text);
    CHECK(strstr(text, "FUNK") != NULL);
    app_tick(&app, 11000u);
    app_status(&app, none, NULL, 200, text, sizeof text);
    CHECK(strstr(text, "FUNK") == NULL);
    rt_keys_set_windows_key(false);
    app_stop(&app);
}

/* --feed: the bytes of a file on the screen at start, no connection and no connect page. */
static void test_feed(void)
{
    static App app;
    AppOptions options;
    char error[160];
    char text[64];
    FILE *file = fopen("test-feed.bin", "wb");

    CHECK(file != NULL);
    (void)fputs("FED\r\nSCREEN", file);
    CHECK(fclose(file) == 0);
#ifdef _WIN32
    CHECK_INT(_putenv_s("XDG_CONFIG_HOME", "test-config"), 0);
#else
    CHECK_INT(setenv("XDG_CONFIG_HOME", "test-config", 1), 0);
#endif
    CHECK_INT(parse("--feed test-feed.bin", &options, error, sizeof error), 0);
    CHECK_INT(app_start(&app, "test_apps", &options, error, sizeof error), 0);
    CHECK(!app.menu.open);
    CHECK(!session_connected(&app.session));
    memset(&s_screen, 0, sizeof s_screen);
    (void)rt_term_copy(app.session.term, &s_screen);
    (void)rt_screen_text(&s_screen, NULL, text, sizeof text);
    CHECK(strncmp(text, "FED\nSCREEN", 10u) == 0);
    app_stop(&app);
    CHECK(remove("test-feed.bin") == 0);
    CHECK_INT(parse("--feed no-such-file.bin", &options, error, sizeof error), 0);
    CHECK_INT(app_start(&app, "test_apps", &options, error, sizeof error), -1);
    CHECK(strstr(error, "no-such-file.bin can not be read") != NULL);
}

/* The built-in light pen test: armed after the start, a hit at board dot 203,240 is taken as
   the report 289,558 (the first click of Ronny's ndtermx run, 10 December 2026, as the Python
   test printed it), marked, and the pen is armed again; Stop leaves it not waiting. */
static void pen_send(void *ctx, const uint8_t *data, size_t length)
{
    pen_test_take(ctx, data, length);
}

static void test_pen_test(void)
{
    PenTest test;
    const RtCallbacks callbacks = {.ctx = &test, .send = pen_send};
    RtTerm *term = rt_term_create(RT_MODEL_TDV2200, NULL, &callbacks);
    char text[128];

    pen_test_start(&test, term);
    CHECK(test.on);
    CHECK(rt_term_light_pen_waiting(term));
    CHECK(rt_term_light_pen(term, 203, 240));
    CHECK(test.report_ready);
    pen_test_poll(&test, term);
    CHECK_INT(test.hits, 1);
    CHECK_INT(test.last_x, 289);
    CHECK_INT(test.last_y, 558);
    CHECK(rt_term_light_pen_waiting(term)); /* armed again */
    pen_test_click(&test, 203, 240, PEN_TEST_RIGHT);
    pen_test_status(&test, text, sizeof text);
    CHECK(strstr(text, "click 203,240 right | report 289,558 | hits 1") != NULL);
    pen_test_status(&test, text, 31u); /* app_status gives width + 1: 30 characters at most */
    CHECK_INT((int)strlen(text), 30);
    pen_test_stop(&test, term);
    CHECK(!test.on);
    CHECK(!rt_term_light_pen_waiting(term));
    rt_term_destroy(term);
}

/* mousespeed: 3 by default and not written then; another speed is written and read back; a
   speed not in the list is refused. */
static void test_mouse_speed(void)
{
    AppSettings settings;
    AppSettings read;
    char text[4096];
    char error[128];

    settings_defaults(&settings);
    CHECK_INT(settings.mousespeed, 3);
    CHECK(settings_write(&settings, text, sizeof text) > 0);
    CHECK(strstr(text, "mousespeed") == NULL);
    settings.mousespeed = 6;
    CHECK(settings_write(&settings, text, sizeof text) > 0);
    CHECK(strstr(text, "mousespeed = 6\n") != NULL);
    settings_defaults(&read);
    CHECK_INT(settings_parse(&read, text, NULL, error, sizeof error), 0);
    CHECK_INT(read.mousespeed, 6);
    CHECK(settings_parse(&read, "mousespeed = 5\n", NULL, error, sizeof error) != 0);
}

/* Any key ends the saver, also when the menu is open behind it: the menu took the keys first and
   the saver never ended (Ronny, 21 December 2026). */
static void test_saver_ends_over_menu(void)
{
    static App app;
    AppOptions options;
    char error[160];
    const KeyEvent key = {.kind = KEY_EVENT_KEY, .host = RT_HOST_DOWN};

#ifdef _WIN32
    CHECK_INT(_putenv_s("XDG_CONFIG_HOME", "test-config"), 0);
#else
    CHECK_INT(setenv("XDG_CONFIG_HOME", "test-config", 1), 0);
#endif
    CHECK_INT(parse("", &options, error, sizeof error), 0);
    CHECK_INT(app_start(&app, "test_apps", &options, error, sizeof error), 0);
    app.saver_width = 640;
    app.saver_height = 350;
    app.menu.open = true;
    app_saver(&app, true);
    CHECK(app.saver.on);
    CHECK(app_event(&app, &key));
    CHECK(!app.saver.on);
    app_stop(&app);
}

/* The screen saver: a step every 116 ms, not sooner; after enough steps heads (reverse) are on
   the screen, every character is a-z or 0-9, and only even columns are used. */
static void test_saver(void)
{
    Saver saver;
    int heads = 0;
    bool only_page_chars = true;
    bool odd_empty = true;

    saver_start(&saver, SAVER_MATRIX, 80, 25, 640, 350, 1000u);
    CHECK(saver.on);
    CHECK(saver_tick(&saver, 1000u));
    CHECK(!saver_tick(&saver, 1100u)); /* 100 ms: not yet */
    CHECK(saver_tick(&saver, 1116u));
    for (uint64_t t = 1232u; t < (1232u + (40u * 116u)); t += 116u)
    {
        (void)saver_tick(&saver, t);
    }
    memset(&s_screen, 0, sizeof s_screen);
    saver_screen(&saver, &s_screen, RT_MODEL_TDV2200);
    CHECK_INT(s_screen.rows, 25);
    CHECK_INT(s_screen.cols, 80);
    CHECK(s_screen.state.video_on); /* off drew nothing on the board, 11 December 2026 */
    for (int r = 0; r < 25; r++)
    {
        for (int c = 0; c < 80; c++)
        {
            const RtCell *const cell = &s_screen.cells[r][c];
            const uint32_t ch = cell->codepoint;

            heads += ((cell->attrs & RT_ATTR_REVERSE) != 0u) ? 1 : 0;
            if ((ch != ' ') && !(((ch >= 'a') && (ch <= 'z')) || ((ch >= '0') && (ch <= '9'))))
            {
                only_page_chars = false;
            }
            if (((c & 1) != 0) && (ch != ' '))
            {
                odd_empty = false;
            }
        }
    }
    CHECK(heads > 0);
    CHECK(only_page_chars);
    CHECK(odd_empty);
    saver_stop(&saver);
    CHECK(!saver.on);

    /* the logo: always inside the area, and it turns round at a side */
    bool turned = false;
    bool inside = true;
    uint8_t row[80];

    saver_start(&saver, SAVER_LOGO, 80, 25, 640, 350, 7u);
    for (uint64_t t = 7u; t < (7u + (600u * 40u)); t += 40u)
    {
        const int dx = saver.logo_dx;

        (void)saver_tick(&saver, t);
        turned = turned || (saver.logo_dx != dx);
        inside = inside && (saver.logo_x >= 0) && (saver.logo_x <= (640 - LOGO_ND_WIDTH)) &&
                 (saver.logo_y >= 0) && (saver.logo_y <= (350 - LOGO_ND_HEIGHT));
    }
    CHECK(turned);
    CHECK(inside);
    memset(row, 0, sizeof row);
    for (int y = 0; y < 350; y++)
    {
        saver_row(&saver, y, row, (int)sizeof row);
    }
    CHECK(memchr(row, 0, sizeof row) != NULL); /* some pixels lit, not all */

    /* every saver 1 to 9 starts as itself, draws something and stops cleanly */
    for (int kind = 1; kind <= SAVER_DRAWN; kind++)
    {
        bool lit = false;

        saver_start(&saver, kind, 80, 25, 640, 350, 99u);
        CHECK_INT(saver.kind, kind);
        for (uint64_t t = 99u; t < (99u + (300u * 40u)); t += 40u)
        {
            (void)saver_tick(&saver, t);
        }
        for (int y = 0; (y < 350) && !lit; y++)
        {
            memset(row, 0, sizeof row);
            saver_row(&saver, y, row, (int)sizeof row);
            for (size_t i = 0; i < sizeof row; i++)
            {
                lit = lit || (row[i] != 0u);
            }
        }
        CHECK(lit);
        saver_stop(&saver);
        CHECK(saver.fx == NULL);
    }
    CHECK(strcmp(saver_name(7), "Northern lights") == 0);

    /* Blank (Ronny, 12 December 2026): no pixel lit, however long it runs */
    saver_start(&saver, SAVER_BLANK, 80, 25, 640, 350, 99u);
    CHECK_INT(saver.kind, SAVER_BLANK);
    CHECK(strcmp(saver_name(SAVER_BLANK), "Blank") == 0);
    for (uint64_t t = 99u; t < (99u + (300u * 40u)); t += 40u)
    {
        (void)saver_tick(&saver, t);
    }
    for (int y = 0; y < 350; y++)
    {
        memset(row, 0, sizeof row);
        saver_row(&saver, y, row, (int)sizeof row);
        for (size_t i = 0; i < sizeof row; i++)
        {
            CHECK_INT(row[i], 0);
        }
    }
    saver_stop(&saver);
}

/* The file viewer: a text file by lines (tabs as blanks), a file with other bytes as hex. */
typedef struct
{
    const uint8_t *data;
    size_t size;
} MemFile;

static long mem_read(void *context, uint32_t offset, uint8_t *out, size_t cap)
{
    const MemFile *const f = context;

    if (offset >= f->size)
    {
        return 0;
    }
    const size_t n = ((f->size - offset) < cap) ? (f->size - offset) : cap;

    memcpy(out, &f->data[offset], n);
    return (long)n;
}

/* A BMP file made in memory, for bmp_image. */
static uint8_t s_bmp[8192];
static size_t s_bmp_length;

static long bmp_read(void *context, uint32_t offset, uint8_t *out, size_t cap)
{
    (void)context;
    if (offset >= s_bmp_length)
    {
        return 0;
    }
    const size_t n = ((s_bmp_length - offset) < cap) ? (s_bmp_length - offset) : cap;

    memcpy(out, &s_bmp[offset], n);
    return (long)n;
}

static void put_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8u);
    p[2] = (uint8_t)(v >> 16u);
    p[3] = (uint8_t)(v >> 24u);
}

/* Headers of a w x h picture of bits, colours palette entries (stored bottom-up). */
static size_t bmp_make(int w, int h, int bits, int colours)
{
    const uint32_t row = ((((uint32_t)w * (uint32_t)bits) + 31u) / 32u) * 4u;
    const uint32_t data = 14u + 40u + (4u * (uint32_t)colours);

    memset(s_bmp, 0, sizeof s_bmp);
    s_bmp[0] = 'B';
    s_bmp[1] = 'M';
    put_le32(&s_bmp[10], data);
    put_le32(&s_bmp[14], 40u);
    put_le32(&s_bmp[18], (uint32_t)w);
    put_le32(&s_bmp[22], (uint32_t)h);
    s_bmp[26] = 1u;
    s_bmp[28] = (uint8_t)bits;
    put_le32(&s_bmp[46], (uint32_t)colours);
    s_bmp_length = data + (row * (uint32_t)h);
    return data;
}

static void test_bmp_image(void)
{
    static BmpImageWork work;
    static uint8_t out[16 * 8];
    BmpImage image;

    /* 1 bit, 16 x 2, colour 1 amber (the RP2350pc's own screenshot): its lit pixels are lit,
       not dithered. Bottom row stored first: the top row is the second stored. */
    size_t data = bmp_make(16, 2, 1, 2);
    s_bmp[54 + 4] = 0x00u; /* colour 1: blue, green, red = amber */
    s_bmp[54 + 5] = 0xB0u;
    s_bmp[54 + 6] = 0xFFu;
    s_bmp[data + 4] = 0xF0u; /* top row: the first 4 pixels lit */
    s_bmp[data] = 0x0Fu;     /* bottom row: pixels 4 to 7 */
    CHECK_INT(bmp_image_open(&image, bmp_read, NULL), 0);
    CHECK_INT(image.width, 16);
    CHECK_INT(image.height, 2);
    CHECK_INT(image.lit_index, 1);
    memset(out, 0, sizeof out);
    CHECK_INT(bmp_image_draw(&image, &work, out, 16, 2, 2u), 0);
    CHECK_INT(out[0], 0xF0);
    CHECK_INT(out[1], 0x00);
    CHECK_INT(out[2], 0x0F);

    /* 24 bits, 8 x 1, half grey: dithered to about half the pixels lit */
    data = bmp_make(8, 1, 24, 0);
    memset(&s_bmp[data], 128, 24u);
    CHECK_INT(bmp_image_open(&image, bmp_read, NULL), 0);
    memset(out, 0, sizeof out);
    CHECK_INT(bmp_image_draw(&image, &work, out, 8, 1, 1u), 0);
    int lit = 0;

    for (int i = 0; i < 8; i++)
    {
        lit += ((out[0] >> i) & 1) != 0;
    }
    CHECK((lit >= 3) && (lit <= 5));

    /* 8 bits, 32 x 8 all white, shrunk into 16 x 8: 16 x 4, centred (rows 2 to 5) */
    data = bmp_make(32, 8, 8, 1);
    s_bmp[54] = 0xFFu;
    s_bmp[55] = 0xFFu;
    s_bmp[56] = 0xFFu;
    CHECK_INT(bmp_image_open(&image, bmp_read, NULL), 0);
    memset(out, 0, sizeof out);
    CHECK_INT(bmp_image_draw(&image, &work, out, 16, 8, 2u), 0);
    CHECK_INT(out[0], 0x00);
    CHECK_INT(out[2], 0x00);
    CHECK_INT(out[4], 0xFF);
    CHECK_INT(out[11], 0xFF);
    CHECK_INT(out[12], 0x00);

    /* not a BMP, and a compressed one, are refused */
    s_bmp[0] = 'X';
    CHECK_INT(bmp_image_open(&image, bmp_read, NULL), -1);
    (void)bmp_make(8, 1, 8, 1);
    s_bmp[30] = 1u; /* BI_RLE8 */
    CHECK_INT(bmp_image_open(&image, bmp_read, NULL), -1);
}

static void test_file_view(void)
{
    static const uint8_t k_text[] = "one\r\nt\two\nthree";
    static const uint8_t k_bin[] = {0x1Du, 'A', 'B', 0x00u, 0x41u, 0x42u, 0x43u, 0x44u, 0x45u,
                                    0x46u, 0x47u, 0x48u, 0x49u, 0x4Au, 0x4Bu, 0x4Cu, 0x7Fu};
    MemFile text = {k_text, sizeof k_text - 1u};
    MemFile bin = {k_bin, sizeof k_bin};
    uint32_t starts[8];
    FileView view;
    char line[80];

    CHECK_INT(file_view_open(&view, mem_read, &text, (uint32_t)text.size, starts, 8), 0);
    CHECK(!view.binary);
    CHECK_INT(view.lines, 3);
    CHECK(file_view_line(&view, 1, line, sizeof line));
    CHECK(strcmp(line, "t       wo") == 0);
    CHECK(file_view_line(&view, 2, line, sizeof line));
    CHECK(strcmp(line, "three") == 0);
    CHECK(!file_view_line(&view, 3, line, sizeof line));
    CHECK_INT(file_view_open(&view, mem_read, &bin, (uint32_t)bin.size, starts, 8), 0);
    CHECK(view.binary);
    CHECK_INT(view.lines, 2);
    CHECK(file_view_line(&view, 0, line, sizeof line));
    CHECK(strncmp(line, "000000 1D 41 42 00 41", 21) == 0);
    CHECK_INT((int)strlen(line), 72); /* fits the menu box */
    CHECK(strcmp(&line[56], ".AB.ABCDEFGHIJKL") == 0);
    CHECK(file_view_line(&view, 1, line, sizeof line));
    CHECK(strncmp(line, "000010 7F", 9) == 0);
}

/* Clear screen empties the screen, puts the cursor home and keeps the modes. */
static void test_clear_screen(void)
{
    RtTerm *term = rt_term_create(RT_MODEL_VT100, NULL, NULL);
    RtState state;
    char text[64];

    static const char k_bytes[] = "\x1b[?1hAB\r\nCD";

    rt_term_feed(term, (const uint8_t *)k_bytes, sizeof k_bytes - 1u); /* 13 bytes, not 15 */
    rt_term_clear_screen(term);
    memset(&s_screen, 0, sizeof s_screen);
    (void)rt_term_copy(term, &s_screen);
    (void)rt_screen_text(&s_screen, NULL, text, sizeof text);
    CHECK(strspn(text, "\n") == strlen(text)); /* only empty rows */
    rt_term_state(term, &state);
    CHECK((state.row == 0) && (state.col == 0));
    CHECK(state.app_cursor); /* DECCKM set by the host stays */
    rt_term_clear_screen(NULL);
    rt_term_destroy(term);
}

static void test_menu_hosts(void)
{
    static char box[32768];
    Menu menu = {0};
    AppSettings settings;

    settings_defaults(&settings);
    settings.language = RT_LANG_NORWEGIAN;
    menu_sync(&menu, &settings, false);
    menu_last(&menu, "nd100 2323");
    menu_open(&menu, MENU_PAGE_MAIN);
    /* Hosts ... is the first row while not connected. */
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu.page, MENU_PAGE_HOSTS);
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "Quick connect ...") != NULL);

    /* Add a host: its name is typed at once, and the address is the last one. */
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_SAVE_HOSTS);
    CHECK_INT(menu.settings.host_count, 1);
    CHECK(menu.editing != 0);
    for (int i = 0; (i < 40) && (menu.line[0] != '\0'); i++)
    {
        (void)menu_key(&menu, RT_HOST_BACKSPACE);
    }
    menu_type(&menu, "sin|tran");
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_SAVE_HOSTS);
    CHECK_STR(menu.settings.hosts[0].name, "sintran"); /* | is not taken */
    CHECK_STR(menu.settings.hosts[0].address, "nd100 2323");
    CHECK_INT(menu.settings.hosts[0].language, RT_LANG_NORWEGIAN);

    /* Rows: Connect, Name, Connection, Host, Port, Emulation, Keyboard language, Delete. */
    for (int i = 0; i < 4; i++)
    {
        CHECK_INT(menu_key(&menu, RT_HOST_DOWN), MENU_NONE);
    }
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_SAVE_HOSTS);
    CHECK_INT(menu.settings.hosts[0].model, RT_MODEL_VT100);
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "Emulation         : < VT100 >") != NULL);
    /* A new port is kept in the address at once. */
    CHECK_INT(menu_key(&menu, RT_HOST_UP), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    for (int i = 0; i < 4; i++)
    {
        (void)menu_key(&menu, RT_HOST_BACKSPACE);
    }
    menu_type(&menu, "0");
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE); /* port 0 is not taken */
    CHECK_STR(menu.message, "a port is 1 to 65535");
    (void)menu_key(&menu, RT_HOST_BACKSPACE);
    menu_type(&menu, "23");
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_SAVE_HOSTS);
    CHECK_STR(menu.settings.hosts[0].address, "nd100 23");

    /* The list shows it; Return and Connect gives the action. */
    CHECK_INT(menu_key(&menu, RT_HOST_ESCAPE), MENU_NONE);
    CHECK_INT(menu.page, MENU_PAGE_HOSTS);
    CHECK(menu_draw(&menu, 25, 80, box, sizeof box) > 0u);
    CHECK(strstr(box, "sintran") != NULL);
    CHECK(strstr(box, "Add a host ...") != NULL);
    CHECK_INT(menu_key(&menu, RT_HOST_HOME), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_CONNECT_HOST);
    CHECK_INT(menu.slot, 0);

    /* Delete it. */
    menu_open(&menu, MENU_PAGE_HOSTS);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_END), MENU_NONE);
    CHECK_INT(menu_key(&menu, RT_HOST_RETURN), MENU_SAVE_HOSTS);
    CHECK_INT(menu.settings.host_count, 0);
    CHECK_INT(menu.page, MENU_PAGE_HOSTS);
}

/* A host's model and language are not taken into the saved settings; the rest is. */
static void test_settings_keep(void)
{
    AppSettings in_use;
    AppSettings saved;

    settings_defaults(&saved);
    in_use = saved;
    in_use.model = RT_MODEL_VT100;
    in_use.language = RT_LANG_SWEDISH;
    in_use.keys.key[0] = RT_KEYMAP_NONE;
    in_use.host_count = 1;
    (void)snprintf(in_use.last, sizeof in_use.last, "nd100 23");
    settings_keep(&in_use, &saved);
    CHECK_INT(saved.model, RT_MODEL_TDV2200);
    CHECK_INT(saved.language, RT_LANG_USASCII);
    CHECK_INT(saved.keys.key[0], RT_KEYMAP_NONE);
    CHECK_INT(saved.host_count, 1);
    CHECK_STR(saved.last, "nd100 23");
    settings_keep(NULL, &saved);
    settings_keep(&in_use, NULL);
}

static void test_settings(void)
{
    AppSettings settings;
    AppSettings read;
    char path[256];
    char error[300] = "";

    settings_defaults(&settings);
    CHECK_INT(rt_keymap_alt(&settings.keys, 'H', false), rt_keys_find_name("HJELP"));
    CHECK_INT(rt_keymap_alt(&settings.keys, 'H', true), RT_KEYMAP_NONE);
    CHECK_INT(rt_keymap_alt(&settings.keys, RT_HOST_F1, true), rt_keys_find_alt(RT_HOST_F1, true));
    settings.model = RT_MODEL_VT100;
    settings.language = RT_LANG_NORWEGIAN;
    settings.keys.key[0] = RT_KEYMAP_NONE;             /* Alt+H */
    settings.keys.key[1] = rt_keys_find_name("HJELP"); /* Alt+S */
    (void)snprintf(settings.last, sizeof settings.last, "nd100 2323");
    CHECK_INT(rt_colours_take(&settings.colours, "#00FF88 #102030"), 0);
    CHECK_STR(settings.font, "rom");
    (void)snprintf(settings.font, sizeof settings.font, "fonts/My Mono.ttf");
    settings.host_count = 1;
    (void)snprintf(settings.hosts[0].name, sizeof settings.hosts[0].name, "sintran");
    (void)snprintf(settings.hosts[0].address, sizeof settings.hosts[0].address, "nd100 2323");
    settings.hosts[0].model = RT_MODEL_TDV2200;
    settings.hosts[0].language = RT_LANG_SWEDISH;
    CHECK_INT(rt_keymap_alt(&settings.keys, 'H', false), RT_KEYMAP_NONE);
    CHECK_INT(rt_keymap_alt(&settings.keys, 'S', false), rt_keys_find_name("HJELP"));

    (void)snprintf(path, sizeof path, "test-settings-%d/sub/ndterm.ini", (int)getpid());
    CHECK_INT(settings_save(&settings, path), 0);
    settings_defaults(&read);
    CHECK_INT(settings_load(&read, path, error, sizeof error), 0);
    CHECK_INT(read.model, RT_MODEL_VT100);
    CHECK_INT(read.language, RT_LANG_NORWEGIAN);
    CHECK_INT(read.keys.key[0], RT_KEYMAP_NONE);
    CHECK_INT(read.keys.key[1], rt_keys_find_name("HJELP"));
    CHECK_INT(read.keys.key[2], RT_KEYMAP_DEFAULT);
    CHECK_STR(read.last, "nd100 2323");
    CHECK_INT(read.colours.set, RT_COLOURS_OWN);
    CHECK_STR(read.font, "fonts/My Mono.ttf");
    CHECK(read.colours.background == 0xFF102030u);
    CHECK_INT(read.host_count, 1);
    CHECK_STR(read.hosts[0].name, "sintran");
    CHECK_STR(read.hosts[0].address, "nd100 2323");
    CHECK_INT(read.hosts[0].language, RT_LANG_SWEDISH);

    FILE *file = fopen(path, "a");

    CHECK(file != NULL);
    (void)fprintf(file, "alt.Z9 = HJELP\nmodel = vt52\n");
    (void)fclose(file);
    CHECK_INT(settings_load(&read, path, error, sizeof error), -1);
    CHECK(strstr(error, "line 10 can not be read") != NULL);
    CHECK_INT(settings_load(&read, "no-such-folder/x.ini", error, sizeof error), 0);
    CHECK(remove(path) == 0);
    *strrchr(path, '/') = '\0';
    CHECK(rmdir(path) == 0); /* the folders settings_save made */
    *strrchr(path, '/') = '\0';
    CHECK(rmdir(path) == 0);
    CHECK_INT(settings_path(NULL, path, sizeof path), -1);
}

/* The settings as text in a buffer, without files (settings_parse and settings_write; the
 * RP2350pc build keeps this text in flash): the text read back gives the same settings, a buffer
 * too small is refused, and lines that end with CR LF are read. */
static void test_settings_text(void)
{
    AppSettings settings;
    AppSettings read;
    char text[SETTINGS_TEXT_MAX + 1u];
    char small[16];
    char error[120];

    settings_defaults(&settings);
    settings.model = RT_MODEL_VT100;
    (void)snprintf(settings.last, sizeof settings.last, "nd100 2323");
    const int length = settings_write(&settings, text, sizeof text);

    CHECK(length > 0);
    CHECK_INT((int)strlen(text), length);
    CHECK_INT(settings_write(&settings, small, sizeof small), -1);
    settings_defaults(&read);
    CHECK_INT(settings_parse(&read, text, NULL, error, sizeof error), 0);
    CHECK_INT(read.model, RT_MODEL_VT100);
    CHECK_STR(read.last, "nd100 2323");
    CHECK_INT(read.echo, false);  /* off is the default and is not written */
    CHECK(strstr(text, "echo") == NULL);

    settings.echo = true;
    CHECK(settings_write(&settings, text, sizeof text) > 0);
    CHECK(strstr(text, "echo = on\n") != NULL);
    settings_defaults(&read);
    CHECK_INT(settings_parse(&read, text, NULL, error, sizeof error), 0);
    CHECK_INT(read.echo, true);

    settings_defaults(&read);
    CHECK_INT(settings_parse(&read, "model = vt100\r\n# note\r\nlanguage = sv\r\n", NULL, error,
                             sizeof error),
              0);
    CHECK_INT(read.model, RT_MODEL_VT100);
    CHECK_INT(read.language, RT_LANG_SWEDISH);
    CHECK_INT(settings_parse(&read, "model = vt100\nnothing here", NULL, error, sizeof error), -1);
    CHECK_STR(error, "settings line 2 can not be read");
}

/* The terminal in the caller's memory (session_create_in, for the RP2350pc build): it lies at
 * the start of that memory, a change of model stays in it, and session_destroy does not free it
 * (the free below would then be a second free, which the sanitizer build reports). */
static void test_session_memory(void)
{
    AppSettings settings;
    Session session;
    const size_t size = rt_term_size();
    void *const memory = malloc(size);

    CHECK(memory != NULL);
    if (memory == NULL)
    {
        return;
    }
    settings_defaults(&settings);
    CHECK_INT(session_create_in(&session, &settings, memory, size - 1u), -1);
    CHECK_INT(session_create_in(&session, &settings, memory, size), 0);
    CHECK((void *)session.term == memory);
    CHECK_INT(session_set_model(&session, RT_MODEL_VT100), 0);
    CHECK((void *)session.term == memory);
    CHECK_INT(rt_term_model(session.term), RT_MODEL_VT100);
    session_destroy(&session);
    free(memory);
}

/* Bytes in a picture that are not zero: some ink was drawn. */
static int ink_bytes(const uint8_t *pixels, size_t size)
{
    int ink = 0;

    for (size_t i = 0u; i < size; i++)
    {
        ink += (pixels[i] != 0u) ? 1 : 0;
    }
    return ink;
}

/* The pictures of ndtermx in the caller's memory, 1 bit a pixel, as the RP2350pc build has them
 * (text_layer_init_in, screen_view_init_in): too little memory is refused, text is drawn into
 * the caller's bytes, and freeing leaves those bytes to the caller. */
static void test_pictures_in(void)
{
    static uint8_t s_layer[64u * 1024u];
    static uint8_t s_view[80u * 1024u]; /* 132 columns on the PC: 1056 x 500 dots, 66000 bytes */
    RtTerm *const term = rt_term_create(RT_MODEL_VT100, NULL, NULL);
    TextLayer layer;
    ScreenView view;
    App app;
    AppSettings settings;

    CHECK(term != NULL);
    if (term == NULL)
    {
        return;
    }
    const size_t layer_bytes = text_layer_bytes(term, RT_PIXEL_MONO1);

    CHECK_INT((int)layer_bytes, (rt_term_cols(term) * 8 / 8) * rt_term_rows(term) * 14);
    CHECK((layer_bytes > 0u) && (layer_bytes <= sizeof s_layer));
    memset(&layer, 0, sizeof layer);
    CHECK(!text_layer_init_in(&layer, term, s_layer, layer_bytes - 1u, RT_PIXEL_MONO1));
    CHECK(text_layer_init_in(&layer, term, s_layer, layer_bytes, RT_PIXEL_MONO1));
    text_layer_paint(&layer, "HELLO", 5u);
    CHECK(ink_bytes(s_layer, layer_bytes) > 0);
    text_layer_free(&layer);
    CHECK(layer.surface.pixels == NULL);

    const size_t view_bytes = screen_view_bytes(RT_PIXEL_MONO1);

    CHECK((view_bytes > 0u) && (view_bytes <= sizeof s_view));
    memset(&view, 0, sizeof view);
    memset(&app, 0, sizeof app);
    settings_defaults(&settings);
    CHECK_INT(session_create(&app.session, &settings), 0);
    CHECK(!screen_view_init_in(&view, s_view, view_bytes - 1u, RT_PIXEL_MONO1));
    CHECK(screen_view_init_in(&view, s_view, view_bytes, RT_PIXEL_MONO1));
    screen_view_look(&view, &app);
    rt_term_feed(app.session.term, (const uint8_t *)"HELLO", 5u);
    CHECK(screen_view_paint(&view, &app, NULL, NULL, 0u) > 0);
    CHECK(ink_bytes(s_view, view_bytes) > 0);
    screen_view_free(&view);
    session_destroy(&app.session);
    rt_term_destroy(term);
}

/* The largest menu box text of any page, at the size the windows draw it (24 rows, 80 columns,
 * text_layer.c OVERLAY_ROWS), with the colour rows, a full hosts list and full statistics: it
 * must fit text_layer.c's buffer of TEXT_LAYER_MENU_BYTES. */static void test_menu_text_size(void)
{
    static char box[65536];
    Menu menu;
    AppSettings settings;
    size_t largest = 0u;

    settings_defaults(&settings);
    settings.host_count = SETTINGS_HOSTS_MAX; /* a full list, every name and address long */
    for (int i = 0; i < SETTINGS_HOSTS_MAX; i++)
    {
        memset(settings.hosts[i].name, 'N', SETTINGS_NAME_MAX);
        settings.hosts[i].name[SETTINGS_NAME_MAX] = '\0';
        memset(settings.hosts[i].address, 'a', SETTINGS_LAST_MAX);
        settings.hosts[i].address[SETTINGS_LAST_MAX] = '\0';
    }
    memset(settings.last, 'l', SETTINGS_LAST_MAX);
    settings.last[SETTINGS_LAST_MAX] = '\0';
    for (int page = MENU_PAGE_MAIN; page <= MENU_PAGE_QUIT; page++)
    {
        for (int connected = 0; connected < 2; connected++)
        {
            memset(&menu, 0, sizeof menu);
            menu.has_colours = true;
            menu.program = "ndtermx";
            menu_sync(&menu, &settings, connected != 0);
            menu_open(&menu, (MenuPage)page);
            menu_stats_clear(&menu);
            for (int i = 0; i < MENU_STATS_MAX; i++)
            {
                menu_stat(&menu, "Sequences not carried out : 4294967295 and a long tail of text");
            }
            const size_t bytes = menu_draw(&menu, 24, 80, box, sizeof box);

            largest = (bytes > largest) ? bytes : largest;
        }
    }
    printf("largest menu text: %u bytes\n", (unsigned)largest);
    CHECK(largest > 0u);
    CHECK(largest < TEXT_LAYER_MENU_BYTES);
}

/* What Return sends for each "enter" setting, on both keyboards, and what local echo shows of it:
   CR goes to column 0 of the same row, LF one row down in the same column (test_crlf.c). */
static void test_enter_sends(void)
{
    static const struct
    {
        int enter;
        const char *sent;
        int row; /* the cursor after "AB" and Return, with local echo */
        int col;
    } k_cases[] = {{0, "AB\r", 0, 0}, {1, "AB\n", 1, 2}, {2, "AB\r\n", 1, 0}};
    static const RtModel k_models[] = {RT_MODEL_TDV2200, RT_MODEL_VT100};
    AppSettings settings;

    settings_defaults(&settings);
    /* CR, as the real RETURN key (src/shared/spec/tdv2200/keys.json C13) */
    CHECK_INT(settings.enter, 0);
    for (size_t i = 0u; i < (2u * (sizeof k_cases / sizeof k_cases[0])); i++)
    {
        Session session;
        const size_t c = i / 2u;

        settings_defaults(&settings);
        settings.model = k_models[i % 2u];
        settings.enter = k_cases[c].enter;
        settings.echo = true;
        CHECK_INT(session_create(&session, &settings), 0);
        session_text(&session, 'A', 0u);
        session_text(&session, 'B', 0u);
        (void)session_key(&session, RT_HOST_RETURN, 0u);
        CHECK_INT((int)session.typed_count, (int)strlen(k_cases[c].sent));
        CHECK(memcmp(session.typed, k_cases[c].sent, strlen(k_cases[c].sent)) == 0);
        memset(&s_screen, 0, sizeof s_screen);
        (void)rt_term_copy(session.term, &s_screen);
        CHECK_INT(s_screen.state.row, k_cases[c].row);
        CHECK_INT(s_screen.state.col, k_cases[c].col);
        session_destroy(&session);
    }
}

/* Local echo (settings "echo"): what is typed is fed to the terminal too, also with no line;
 * with echo off nothing typed shows. */
static void test_local_echo(void)
{
    Session session;
    AppSettings settings;

    settings_defaults(&settings);
    settings.model = RT_MODEL_VT100;
    CHECK_INT(session_create(&session, &settings), 0);
    session_text(&session, 'A', 0u);
    CHECK(rt_term_copy(session.term, &s_screen));
    CHECK_INT((int)s_screen.cells[0][0].codepoint, ' '); /* off: not shown */

    session.settings.echo = true;
    session_text(&session, 'B', 0u);
    CHECK(rt_term_copy(session.term, &s_screen));
    CHECK_INT((int)s_screen.cells[0][0].codepoint, 'B');
    session_destroy(&session);
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"options", test_options},
        {"feed", test_feed},
        {"ansi_text", test_ansi_text},
        {"ansi_changes", test_ansi_changes},
        {"ansi_char", test_ansi_char},
        {"keys_in", test_keys_in},
        {"menu", test_menu},
        {"menu_box_height", test_menu_box_height},
        {"menu_colours", test_menu_colours},
        {"settings", test_settings},
        {"settings_keep", test_settings_keep},
        {"menu_hosts", test_menu_hosts},
        {"menu_quit_stats", test_menu_quit_stats},
        {"menu_groups", test_menu_groups},
        {"menu_file_keys", test_menu_file_keys},
        {"push_keys", test_push_keys},
        {"data_log", test_data_log},
        {"clear_screen", test_clear_screen},
        {"pen_test", test_pen_test},
        {"mouse_speed", test_mouse_speed},
        {"saver", test_saver},
        {"saver_ends_over_menu", test_saver_ends_over_menu},
        {"file_view", test_file_view},
        {"bmp_image", test_bmp_image},
        {"status", test_status},
        {"session_memory", test_session_memory},
        {"settings_text", test_settings_text},
        {"local_echo", test_local_echo},
        {"enter_sends", test_enter_sends},
        {"menu_text_size", test_menu_text_size},
        {"pictures_in", test_pictures_in},
    };

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}
