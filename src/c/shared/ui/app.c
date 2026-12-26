/*
 * app.c - what ndterm and ndtermx do between the window and the terminal.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app_host.h"
#include "page_test.h"
#include "retroterm/rt_keys.h"
#include "version.h"

#define KEY_MENU  (RT_HOST_F1 + 11) /* F12 */
#define LAMP_MS   250u              /* the tx and rx lamps stay lit this long after the last byte */
#define KEY_NAME_MS 1000u           /* the name of the key sent stays after tx this long (Ronny,
                                       20 December 2026: "for a second") */

static void set_error(char *error, size_t cap, const char *text)
{
    if ((error != NULL) && (cap > 0u))
    {
        (void)snprintf(error, cap, "%s", text);
    }
}

/* The character a key types when the terminal's keyboard gives it no code of its own. */
static uint32_t typed_char(const KeyEvent *event)
{
    const bool shift = ((event->mods & RT_MOD_SHIFT) != 0u);

    if ((event->host >= 'A') && (event->host <= 'Z'))
    {
        return shift ? (uint32_t)event->host : (uint32_t)(event->host + 0x20);
    }
    if (((event->host >= '0') && (event->host <= '9')) || (event->host == RT_HOST_SPACE))
    {
        return (uint32_t)event->host;
    }
    return 0u;
}

static bool lamp_lit(const App *app, uint64_t last_ms)
{
    return (last_ms != 0u) && ((app->now_ms - last_ms) < (uint64_t)LAMP_MS);
}

/* Whether the status line shows the name of the key last sent: for KEY_NAME_MS after it. */
static bool key_name_shown(const App *app)
{
    const uint64_t at = app->session.key_ms;

    return (at != 0u) && ((app->now_ms - at) < (uint64_t)KEY_NAME_MS) &&
           (rt_keys_info(app->session.last_key) != NULL);
}

/* Write the data log's text away: at once when forced, else when half full or a second old,
   so the stick is not written for every byte. Text that can not be written is dropped. */
static void data_log_flush(App *app, uint64_t now_ms, bool force)
{
    DataLog *const log = &app->data_log;

    log->now_ms = now_ms;
    if ((log->used == 0u) ||
        (!force && (log->used < (DATA_LOG_TEXT / 2)) && ((now_ms - app->data_log_ms) < 1000u)))
    {
        return;
    }
    (void)app_host_data_log(app, log->text, log->used); /* -1: no stick; the text is lost */
    log->used = 0u;
    app->data_log_ms = now_ms;
}

/* The data log on or off (F12 Config, Data log; settings "datalog"). */
static void data_log_use(App *app, bool on)
{
    DataLog *const log = &app->data_log;

    if (on && (app->session.log == NULL))
    {
        memset(log, 0, sizeof *log);
        log->now_ms = app->now_ms;
        data_log_note(log, "data log started");
        app->session.log = log;
    }
    else if (!on && (app->session.log != NULL))
    {
        data_log_note(log, "data log stopped\n");
        data_log_flush(app, app->now_ms, true);
        app->session.log = NULL;
    }
    else
    {
        /* already as asked */
    }
}

/* Keep the settings: those in use, but the model and language of the file (settings_keep).
 * A failure is shown in the menu; the program goes on. */
static void save_settings(App *app)
{
    settings_keep(&app->session.settings, &app->saved);
    if (app_host_settings_save(app, &app->saved) != 0)
    {
        menu_message(&app->menu, "the settings could not be saved");
    }
}

/* Use a model and a language; another model makes the terminal again. */
static void use_model(App *app, RtModel model, RtLanguage language)
{
    Session *session = &app->session;

    if ((model != session->settings.model) && (session_set_model(session, model) == 0))
    {
        app->model_changed = true;
    }
    session->settings.language = language;
}

/* Back to the model and language that are not those of a host. */
static void use_base(App *app)
{
    use_model(app, app->base_model, app->base_language);
}

/* Connect to the address in the menu's line: the words of the command line. */
static void connect_line(App *app)
{
    char error[RT_CONN_TEXT_MAX + 1u] = "";
    RtConnAddress address;

    if (options_address(app->menu.line, &address, error, sizeof error) != 0)
    {
        menu_message(&app->menu, error);
        return;
    }
    if (session_connect(&app->session, &address, error, sizeof error) != 0)
    {
        menu_message(&app->menu, error);
        return;
    }
    menu_last(&app->menu, app->menu.line);
    (void)snprintf(app->session.settings.last, sizeof app->session.settings.last, "%s",
                   app->menu.line);
    save_settings(app);
    app->menu.open = false;
}

/* Connect to a host of the list: its model and language first, then its address, as typed. */
static void connect_host(App *app, int number)
{
    Session *session = &app->session;

    if ((number < 0) || (number >= session->settings.host_count))
    {
        return;
    }
    const SettingsHost *host = &session->settings.hosts[number];

    session_disconnect(session);
    use_model(app, host->model, host->language);
    (void)snprintf(app->menu.line, sizeof app->menu.line, "%s", host->address);
    connect_line(app);
    if (!session_connected(session))
    {
        use_base(app);
        app->menu.open = true; /* the reason is shown on the host's own page */
        app->menu.page = MENU_PAGE_HOST;
    }
}

/* The address as the words of the command line, for the connect page. */
static void remember_address(App *app, const RtConnAddress *address)
{
    char text[RT_CONN_TEXT_MAX + 1u];

    (void)rt_conn_describe(address, text, sizeof text);
    /* An address too long for the connect page is not kept: cut, it would be another one. */
    if (strlen(text) > SETTINGS_LAST_MAX)
    {
        return;
    }
    menu_last(&app->menu, text);
    memcpy(app->session.settings.last, text, strlen(text) + 1u);
    save_settings(app);
}

int app_connect(App *app, const RtConnAddress *address, char *error, size_t cap)
{
    if ((app == NULL) || (address == NULL))
    {
        return -1;
    }
    session_disconnect(&app->session);
    use_base(app); /* an address alone has no model of its own */
    if (session_connect(&app->session, address, error, cap) != 0)
    {
        return -1;
    }
    remember_address(app, address);
    if (app->session.log != NULL)
    {
        char note[RT_CONN_TEXT_MAX + 16u];
        char where[RT_CONN_TEXT_MAX + 1u];

        (void)rt_conn_describe(address, where, sizeof where);
        (void)snprintf(note, sizeof note, "connected %s", where);
        data_log_note(app->session.log, note);
    }
    return 0;
}

int app_connect_host(App *app, const char *name, char *error, size_t cap)
{
    RtConnAddress address;

    if ((app == NULL) || (name == NULL))
    {
        return -1;
    }
    Session *session = &app->session;

    for (int i = 0; i < session->settings.host_count; i++)
    {
        const SettingsHost *host = &session->settings.hosts[i];

        if (strcmp(host->name, name) != 0)
        {
            continue;
        }
        if (options_address(host->address, &address, error, cap) != 0)
        {
            return -1;
        }
        session_disconnect(session);
        use_model(app, host->model, host->language);
        if (session_connect(session, &address, error, cap) != 0)
        {
            use_base(app);
            return -1;
        }
        remember_address(app, &address);
        return 0;
    }
    (void)snprintf(error, cap, "no host named %s in the hosts list", name);
    return -1;
}

void app_set_statusbar(App *app, bool on)
{
    if (app == NULL)
    {
        return;
    }
    app->session.settings.statusbar = on;
    app->saved.statusbar = on;
    app->menu.settings.statusbar = on;
    save_settings(app);
}

/* Carry out what the menu gave back. */
static void menu_action(App *app, MenuAction action)
{
    Session *session = &app->session;

    switch (action)
    {
    case MENU_CONNECT:
        session_disconnect(session);
        use_base(app); /* a typed address has no model of its own */
        connect_line(app);
        break;
    case MENU_DISCONNECT:
        session_disconnect(session);
        use_base(app);
        break;
    case MENU_SET_MODEL:
        /* The first page: the model in use, and the one of the file and of a disconnect. */
        use_model(app, app->menu.model, session->settings.language);
        app->saved.model = app->menu.model;
        app->base_model = app->menu.model;
        save_settings(app);
        break;
    case MENU_SET_LANGUAGE:
        session->settings.language = app->menu.language;
        app->saved.language = app->menu.language;
        app->base_language = app->menu.language;
        save_settings(app);
        break;
    case MENU_SET_ALT:
        session->settings.keys.key[app->menu.slot] = app->menu.key;
        save_settings(app);
        break;
    case MENU_SAVE_HOSTS:
        memcpy(session->settings.hosts, app->menu.settings.hosts, sizeof session->settings.hosts);
        session->settings.host_count = app->menu.settings.host_count;
        save_settings(app);
        break;
    case MENU_CONNECT_HOST:
        connect_host(app, app->menu.slot);
        break;
    case MENU_SET_FONT:
        /* The file's font too: --font was for this run, a menu choice is kept (settings_keep). */
        memcpy(session->settings.font, app->menu.font, sizeof session->settings.font);
        memcpy(app->saved.font, app->menu.font, sizeof app->saved.font);
        save_settings(app);
        break;
    case MENU_KEYBOARD:
        app->toggle_keyboard = true; /* the window shows or hides it (ndtermx) */
        break;
    case MENU_COMMAND:
        app->command_wanted = true; /* the board runs it (ndtermx-rp2350pc/main.c) */
        break;
    case MENU_FORMAT_SD:
        app->format_sd = true; /* the board does it (ndtermx-rp2350pc/main.c) */
        break;
    case MENU_FILE:
        app_host_file_action(app); /* the board's main.c, or the PC's folder (app_host_pc.c) */
        break;
    case MENU_SET_VIDEO:
        app->video_pick = app->menu.slot + 1; /* the board saves it and restarts (main.c) */
        break;
    case MENU_TEST_GRID:
        app->test_picture = 1; /* the board shows it (ndtermx-rp2350pc/test_picture.c) */
        break;
    case MENU_TEST_FRAME:
        app->test_picture = 2;
        break;
    case MENU_PAGE_TEST:
        page_test_draw(session->term); /* straight into the terminal: no host needed */
        break;
    case MENU_SET_PUSH:
    {
        /* one key typed in F12 Config, PUSH keys: into the terminal and the settings */
        const int k = app->menu.slot;

        memcpy(session->settings.push[k], app->menu.settings.push[k], RT_PUSH_MAX);
        session->settings.push_length[k] = app->menu.settings.push_length[k];
        memcpy(app->saved.push[k], app->menu.settings.push[k], RT_PUSH_MAX);
        app->saved.push_length[k] = app->menu.settings.push_length[k];
        (void)rt_term_set_push_key(session->term, k + 1, session->settings.push[k],
                                   session->settings.push_length[k]); /* fits: menu.c */
        save_settings(app);
        break;
    }
    case MENU_SET_PCKEYBOARD:
        session->settings.pckeyboard = app->menu.settings.pckeyboard;
        app->saved.pckeyboard = app->menu.settings.pckeyboard;
        save_settings(app);
        break;
    case MENU_SET_DATALOG:
        session->settings.datalog = app->menu.settings.datalog;
        app->saved.datalog = app->menu.settings.datalog;
        data_log_use(app, app->menu.settings.datalog);
        save_settings(app);
        break;
    case MENU_SET_SAVER:
        session->settings.saver = app->menu.settings.saver;
        app->saved.saver = app->menu.settings.saver;
        session->settings.saverwait = app->menu.settings.saverwait;
        app->saved.saverwait = app->menu.settings.saverwait;
        save_settings(app);
        break;
    case MENU_SET_KERMITAUTO:
        session->settings.kermitauto = app->menu.settings.kermitauto;
        app->saved.kermitauto = app->menu.settings.kermitauto;
        save_settings(app);
        break;
    case MENU_OPCOM:
        /* the engine first: opcom_init clears it, and the tool sets its done callback */
        app_opcom(app, true);
        opcom_tool_open(&app->opcom_tool, &app->opcom);
        app->menu.opcom_tool = &app->opcom_tool;
        break;
    case MENU_KERMIT_RECEIVE:
        app->kermit_receive_wanted = true; /* the board does it (ndtermx-rp2350pc/main.c) */
        break;
    case MENU_SET_STORAGE:
        session->settings.storage = app->menu.settings.storage;
        app->saved.storage = app->menu.settings.storage;
        save_settings(app);
        break;
    case MENU_SET_MOUSESPEED:
        session->settings.mousespeed = app->menu.settings.mousespeed;
        app->saved.mousespeed = app->menu.settings.mousespeed;
        save_settings(app);
        break;
    case MENU_SET_ENTER:
        session->settings.enter = app->menu.settings.enter;
        app->saved.enter = app->menu.settings.enter;
        save_settings(app);
        break;
    case MENU_SET_STATUSBAR:
        app_set_statusbar(app, app->menu.settings.statusbar);
        break;
    case MENU_SET_ECHO:
        session->settings.echo = app->menu.settings.echo;
        app->saved.echo = app->menu.settings.echo;
        save_settings(app);
        break;
    case MENU_SET_COLOURS:
        /* The program draws with session->settings.colours (rt_colours_apply). */
        session->settings.colours = app->menu.colours;
        save_settings(app);
        break;
    case MENU_PRESS:
        session_press(session, app->menu.key, 0u);
        break;
    case MENU_BREAK:
        session_break(session);
        break;
    case MENU_CLEAR:
        rt_term_clear_screen(session->term);
        break;
    case MENU_PEN_TEST:
        app_pen_test(app, !app->pen.on);
        break;
    case MENU_QUIT:
        app->quit = true;
        break;
    case MENU_NONE:
    case MENU_CLOSE:
    default:
        break;
    }
    app->menu_changed = true;
}

/* Settings of the file, then those of the command line over them. */
static void load_settings(App *app, const AppOptions *options, AppSettings *settings, char *error,
                          size_t cap)
{
    settings_defaults(settings);
    app_host_settings_load(app, settings, error, cap);
    app->saved = *settings; /* the file: -m and -l of this run are not written into it */
    settings->model = options->model_given ? options->model : settings->model;
    settings->language = options->language_given ? options->language : settings->language;
    if ((options->font != NULL) && (options->font[0] != '\0'))
    {
        (void)snprintf(settings->font, sizeof settings->font, "%s", options->font);
    }
    app->base_model = settings->model;
    app->base_language = settings->language;
}

void app_set_ask(App *app, RtConnAskFn ask, void *ctx)
{
    if (app != NULL)
    {
        app->ask = ask;
        app->ask_ctx = ctx;
    }
}

/* What kind of file the first bytes say a plot file is, so that --plot refuses what is not
   Tektronix with the reason (Ronny, 11 December 2026: "detect if they are hp-gl and refuse").
   Returns NULL for Tektronix, or the text of the refusal. */
static const char *plot_kind(const uint8_t *head, size_t length)
{
    bool tek = false;

    for (size_t i = 0u; (i < length) && !tek; i++)
    {
        /* GS, FS, RS and US switch a Tektronix terminal to its drawing modes; ESC FF erases */
        tek = (head[i] == 0x1Du) || (head[i] == 0x1Cu) || (head[i] == 0x1Eu) ||
              (head[i] == 0x1Fu) || (head[i] == 0x1Bu);
    }
    if ((length >= 2u) && (head[0] == '%') && (head[1] == '!'))
    {
        return "a PostScript file (it starts with %!), not a Tektronix plot";
    }
    if ((length >= 4u) && (memcmp(head, "%PDF", 4u) == 0))
    {
        return "a PDF file, not a Tektronix plot";
    }
    if (tek)
    {
        return NULL;
    }
    /* HP-GL, the language of HP pen plotters: two capital letters a command, IN; SP1; PU PD PA,
       with no control bytes. Seen as: its first non-blank bytes are a capital, a capital, then
       ; or a digit, a sign, a comma or a capital (the next command). */
    size_t i = 0u;

    while ((i < length) && ((head[i] == ' ') || (head[i] == '\r') || (head[i] == '\n')))
    {
        i++;
    }
    if (((i + 2u) < length) && (head[i] >= 'A') && (head[i] <= 'Z') && (head[i + 1u] >= 'A') &&
        (head[i + 1u] <= 'Z') &&
        ((head[i + 2u] == ';') || ((head[i + 2u] >= '0') && (head[i + 2u] <= '9')) ||
         (head[i + 2u] == '-') || (head[i + 2u] == ',') ||
         ((head[i + 2u] >= 'A') && (head[i + 2u] <= 'Z'))))
    {
        return "HP-GL, the commands of an HP pen plotter (IN; SP1; PU ...), not a Tektronix "
               "plot; ndtermx shows Tektronix 4010/4014 plots only";
    }
    return "not a Tektronix plot: it has none of the Tektronix drawing codes (GS, FS, RS, US or "
           "ESC)";
}

/* --plot: into graphics as the model takes it (the VT100: CSI ? 38 h, xterm's Tektronix 4014;
   the TDV 2200: US, its graphics board when fitted), then the file's bytes. */
static int load_plot(App *app, const char *path, long baud, char *error, size_t cap);

static int start_plot(App *app, const char *path, long baud, char *error, size_t cap)
{
    static const uint8_t k_vt100[] = "\x1b[?38h";
    static const uint8_t k_tdv[] = "\x1f";
    const bool vt100 = (rt_term_model(app->session.term) == RT_MODEL_VT100);
    uint8_t head[4096];
    FILE *const file = fopen(path, "rb");

    if (file == NULL)
    {
        (void)snprintf(error, cap, "--plot: %s can not be read", path);
        return -1;
    }
    const size_t length = fread(head, 1u, sizeof head, file);

    (void)fclose(file); /* read only */
    const char *const not_tek = plot_kind(head, length);

    if (not_tek != NULL)
    {
        (void)snprintf(error, cap, "--plot: %s is %s", path, not_tek);
        return -1;
    }

    rt_term_feed(app->session.term, vt100 ? k_vt100 : k_tdv,
                 vt100 ? (sizeof k_vt100 - 1u) : (sizeof k_tdv - 1u));
    if (baud <= 0)
    {
        return app_host_feed(app, path, error, cap);
    }
    return load_plot(app, path, baud, error, cap);
}

/* --baud: the whole file in memory, fed by plot_poll. */
static int load_plot(App *app, const char *path, long baud, char *error, size_t cap)
{
    FILE *const file = fopen(path, "rb");
    long size = -1;

    if ((file != NULL) && (fseek(file, 0, SEEK_END) == 0))
    {
        size = ftell(file);
    }
    if ((file == NULL) || (size <= 0) || (fseek(file, 0, SEEK_SET) != 0))
    {
        if (file != NULL)
        {
            (void)fclose(file);
        }
        (void)snprintf(error, cap, "--plot: %s can not be read", path);
        return -1;
    }
    app->plot_data = malloc((size_t)size);
    app->plot_length = (app->plot_data != NULL) ? fread(app->plot_data, 1u, (size_t)size, file)
                                                : 0u;
    (void)fclose(file); /* read only */
    if (app->plot_length == 0u)
    {
        free(app->plot_data);
        app->plot_data = NULL;
        (void)snprintf(error, cap, "--plot: %s can not be read", path);
        return -1;
    }
    app->plot_at = 0u;
    app->plot_bps = (uint32_t)(baud / 10); /* 8 data bits, start and stop */
    app->plot_start_ms = app->now_ms;
    return 0;
}

/* The bytes a line at plot_bps would have brought by now. */
static void plot_poll(App *app)
{
    if (app->plot_bps == 0u)
    {
        return;
    }
    if (app->plot_start_ms == 0u)
    {
        app->plot_start_ms = app->now_ms; /* the first tick: the clock starts here */
    }
    const uint64_t due = ((app->now_ms - app->plot_start_ms) * app->plot_bps) / 1000u;
    const size_t until = (due < app->plot_length) ? (size_t)due : app->plot_length;

    if (until > app->plot_at)
    {
        rt_term_feed(app->session.term, &app->plot_data[app->plot_at], until - app->plot_at);
        app->plot_at = until;
    }
    if (app->plot_at >= app->plot_length)
    {
        free(app->plot_data);
        app->plot_data = NULL;
        app->plot_bps = 0u;
    }
}

int app_start(App *app, const char *program, const AppOptions *options, char *error, size_t cap)
{
    /* The settings are read into the menu's copy, which menu_sync fills again before the menu is
       first drawn: no 3.7 KB copy of its own, neither on the stack (core 0 of the RP2350pc has
       8 KB for the whole start) nor in RAM (the board's heap was too small for its terminals
       with one more copy, 10 December 2026). */
    AppSettings *const settings = &app->menu.settings;

    if ((app == NULL) || (program == NULL) || (options == NULL))
    {
        set_error(error, cap, "no program or no options");
        return -1;
    }
    set_error(error, cap, "");
    app->program = program;
    app->menu.program = program; /* the menu's Quit row names the program */
    load_settings(app, options, settings, error, cap);
    if (session_create_in(&app->session, settings, app->term_memory, app->term_memory_size) != 0)
    {
        set_error(error, cap, "out of memory");
        return -1;
    }
    app->session.ask = app->ask;
    app->session.ask_ctx = app->ask_ctx;
    data_log_use(app, app->session.settings.datalog);
    /* An address on the command line that does not answer ends the program, as telnet does. */
    if (options->has_address &&
        (session_connect(&app->session, &options->address, error, cap) != 0))
    {
        session_destroy(&app->session);
        return -1;
    }
    if ((options->feed != NULL) && (app_host_feed(app, options->feed, error, cap) != 0))
    {
        session_disconnect(&app->session);
        session_destroy(&app->session);
        return -1;
    }
    if ((options->plot != NULL) &&
        (start_plot(app, options->plot, options->plot_baud, error, cap) != 0))
    {
        session_disconnect(&app->session);
        session_destroy(&app->session);
        return -1;
    }
    /* Quick connect starts with the address of the last connect, also of an earlier run. A start
       without an address opens the list of hosts; one with --feed shows the fed screen, not the
       menu over it. */
    menu_last(&app->menu, app->session.settings.last);
    if (options->has_address)
    {
        remember_address(app, &options->address);
    }
    else if ((options->feed == NULL) && (options->plot == NULL))
    {
        menu_open(&app->menu, MENU_PAGE_HOSTS); /* the saved hosts, and Quick connect */
    }
    else
    {
        /* the fed screen, no connection */
    }
    app->menu_changed = true;
    if (app_host_start(app, options, error, cap) != 0)
    {
        session_disconnect(&app->session);
        session_destroy(&app->session);
        return -1;
    }
    return 0;
}

/* A key outside the menu: to the terminal. Returns true when the window's text for it is to be
 * left out. */
static bool terminal_key(App *app, const KeyEvent *event)
{
    if (!session_key(&app->session, event->host, event->mods))
    {
        return true; /* carried out, or a key that types nothing */
    }
    /* The key types a character. A window that gives the text itself (SDL) does so, except
       with CTRL or ALT held, when it gives none. */
    const bool held = ((event->mods & (RT_MOD_CTRL | RT_MOD_ALT)) != 0u);

    if (app->text_from_window && !held)
    {
        return false;
    }
    if (typed_char(event) != 0u)
    {
        session_text(&app->session, typed_char(event), event->mods);
    }
    return true;
}

void app_activity(App *app)
{
    if (app != NULL)
    {
        app->input_ms = app->now_ms;
    }
}

/* The OPCOM tool closed: OPCOM mode ends and the terminal is the user's again (spec "The
   machine states": "the tool closes and the terminal is handed back"). */
static void opcom_tool_close(App *app)
{
    app_opcom(app, false);
    app->menu.open = false;
    app->menu_changed = true;
}

void app_opcom_file(App *app, const char *name, long length)
{
    if (app == NULL)
    {
        return;
    }
    opcom_tool_file(&app->opcom_tool, name, length);
    app->menu.file_pick = false;
    app->menu.page = MENU_PAGE_OPCOM;
    app->menu_changed = true;
}

/* What the OPCOM tool asked for after a key or a tick. */
static void opcom_tool_act(App *app, OpcomToolAction action)
{
    if (action == OPCOM_TOOL_LEAVE)
    {
        opcom_tool_close(app);
    }
    else if (action == OPCOM_TOOL_LEAVE_CLEAR)
    {
        /* a program started after a fast load: a clean screen for it (spec) */
        rt_term_clear_screen(app->session.term);
        opcom_tool_close(app);
    }
    else if (action == OPCOM_TOOL_PICK)
    {
        /* the Files page of the menu, in pick mode, over the tool (spec "Files and loading") */
        app->menu.file_pick = true;
        app->menu.page = MENU_PAGE_FILES;
        app->menu.selected = 0;
        app_host_file_list(app);
        app->menu_changed = true;
    }
    else if (action == OPCOM_TOOL_SAVE)
    {
        const OpcomTool *const tool = &app->opcom_tool;

        opcom_tool_saved(&app->opcom_tool,
                         app_host_file_save(app, tool->save_name, opcom_tool_buffer(NULL),
                                            tool->save_length) == 0);
        app->menu_changed = true;
    }
    else
    {
        /* nothing to do */
    }
}

bool app_event(App *app, const KeyEvent *event)
{
    if ((app == NULL) || (event == NULL))
    {
        return true;
    }
    app->input_ms = app->now_ms; /* a key: the saver wait starts again (app_tick) */
    const bool is_key = (event->kind == KEY_EVENT_KEY);
    const bool f12 = is_key && (event->host == KEY_MENU);

    if (f12 && ((event->mods & RT_MOD_CTRL) != 0u))
    {
        app->quit = true; /* Ctrl+F12: disconnect and end at once, also from the menu */
        return true;
    }
    if (app->picture_on)
    {
        /* any key ends a picture and goes back to the Files page it came from; the key is
           not sent (Ronny, 11 December 2026: "any key goes back to the Files page") */
        app->picture_on = false;
        app->picture_ended = true;
        app->menu.open = true;
        app->menu_changed = true;
        return true;
    }
    if (app->kermit_busy && is_key && (event->host == RT_HOST_ESCAPE))
    {
        /* Esc stops a running transfer, also with the menu open (the Files page starts one
           with F10); the menu does not get it (Ronny, 11 December 2026). The line is the
           transfer's, so Esc is not sent either. */
        app->kermit_cancel_wanted = true;
        return true;
    }
    if (app->saver.on)
    {
        /* first: with the menu or the OPCOM tool open behind the saver they took every key, and
           no key ended the saver (Ronny, 21 December 2026) */
        app_saver(app, false); /* any key ends the saver, and is not sent */
        return true;
    }
    if (app->menu.open && app->opcom_tool.open && (app->menu.page == MENU_PAGE_OPCOM))
    {
        /* the tool takes every key but Ctrl+F12; Text for keys it took is left out, as for
           the menu */
        opcom_tool_act(app, opcom_tool_event(&app->opcom_tool, event));
        app->menu_changed = true;
        return is_key && (typed_char(event) == 0u);
    }
    if (app->menu.open)
    {
        menu_sync(&app->menu, &app->session.settings, session_connected(&app->session));
        menu_action(app, menu_event(&app->menu, event));
        /* Text for a key the menu took (Return, Esc, arrows) is left out; letters come as text. */
        return is_key && (typed_char(event) == 0u);
    }
    if (is_key && ((event->mods & (unsigned)RT_MOD_META) != 0u) &&
        (event->host == RT_HOST_SPACE))
    {
        app_saver(app, true); /* Win+Space (Ronny, 11 December 2026: an easter egg) */
        return true;
    }
    if (app->pen.on && is_key && (event->host == RT_HOST_ESCAPE))
    {
        app_pen_test(app, false); /* Esc ends the light pen test */
        return true;
    }
    if (f12)
    {
        menu_open(&app->menu, MENU_PAGE_MAIN);
        app->menu_changed = true;
        return true;
    }
    if (!is_key)
    {
        session_text(&app->session, event->codepoint, event->mods);
        return true;
    }
    return terminal_key(app, event);
}

/* The host loaded PUSH keys (ESC P P nn ... ST): keep them in the settings, as the TDV 2200
   keeps them in EAROM. */
static void keep_push_loads(App *app)
{
    const unsigned loads = rt_term_push_loads(app->session.term);

    if (loads == app->push_loads)
    {
        return;
    }
    app->push_loads = loads;
    for (int k = 0; k < (int)RT_PUSH_KEYS; k++)
    {
        size_t length = 0u;
        const uint8_t *const bytes = rt_term_push_key(app->session.term, k + 1, &length);

        if (length > 0u)
        {
            memcpy(app->session.settings.push[k], bytes, length);
        }
        app->session.settings.push_length[k] = (uint8_t)length;
        memcpy(app->saved.push[k], app->session.settings.push[k], RT_PUSH_MAX);
        app->saved.push_length[k] = (uint8_t)length;
    }
    save_settings(app);
}

/* The session's receive tap in OPCOM mode: the bytes are the engine's. */
static bool opcom_tap(void *ctx, const uint8_t *data, size_t length)
{
    App *const app = ctx;

    opcom_feed(&app->opcom, data, length);
    return true;
}

/* The engine's send callback: the bytes go out as they are. */
static void opcom_send(void *ctx, const uint8_t *data, size_t length)
{
    App *const app = ctx;

    session_send(&app->session, data, length);
}

/* Put the tap in place just before the pump. Done on each tick, not once, because the board sets
   its own Kermit tap on each pass (ndtermx-rp2350pc/main.c); that one is kept and put back when
   OPCOM mode ends. */
static void opcom_hook(App *app)
{
    if (app->opcom_on && (app->session.receive_tap != opcom_tap))
    {
        app->opcom_saved_tap = app->session.receive_tap;
        app->opcom_saved_ctx = app->session.receive_tap_ctx;
        app->session.receive_tap = opcom_tap;
        app->session.receive_tap_ctx = app;
    }
}

void app_opcom(App *app, bool on)
{
    if (app == NULL)
    {
        return;
    }
    if (on && !app->opcom_on)
    {
        (void)opcom_init(&app->opcom, opcom_send, app);
        opcom_tick(&app->opcom, app->now_ms);
        app->opcom_on = true;
        opcom_hook(app);
    }
    else if (!on && app->opcom_on)
    {
        app->opcom_on = false;
        if (app->session.receive_tap == opcom_tap)
        {
            app->session.receive_tap = app->opcom_saved_tap;
            app->session.receive_tap_ctx = app->opcom_saved_ctx;
        }
    }
    else
    {
        /* already as asked */
    }
}

static int saver_pick(App *app);


void app_tick(App *app, uint64_t now_ms)
{
    RtConnStatus status;

    if (app == NULL)
    {
        return;
    }
    app->now_ms = now_ms;
    app->session.now_ms = now_ms;
    opcom_hook(app);
    (void)session_pump(&app->session); /* a lost connection shows on the status line */
    if (app->opcom_on)
    {
        opcom_tick(&app->opcom, now_ms);
        if (app->opcom.log_serial != app->opcom_serial)
        {
            app->opcom_serial = app->opcom.log_serial;
            app->menu_changed = true; /* new answers for the menu to show */
        }
        if (app->opcom_tool.open)
        {
            static int s_shown = -1;
            const int shown = opcom_tool_progress(&app->opcom_tool);
            char clock[OPCOM_TOOL_CLOCK_MAX];

            if (shown != s_shown)
            {
                /* a read, upload, download or speed loader request moved on: draw its bar and
                   counts now (drawn only when a whole command ended, a bar went from 0 % to
                   100 %; an upload's did not move at all) */
                s_shown = shown;
                app->menu_changed = true;
            }

            app_host_clock(app, clock, sizeof clock);
            opcom_tool_act(app, opcom_tool_tick(&app->opcom_tool, now_ms, clock));
        }
        size_t log_length = 0u;
        const char *const log_text = opcom_tool_log_text(&app->opcom_tool, &log_length);

        if (log_length > 0u)
        {
            /* the Log page's "To file": the new lines onto the end of OPCOM.LOG */
            opcom_tool_log_written(&app->opcom_tool,
                                   app_host_opcom_log(app, log_text, log_length) == 0);
            app->menu_changed = true;
        }
    }
    keep_push_loads(app);
    data_log_flush(app, now_ms, false);
    plot_poll(app);                    /* --plot --baud: what the line has brought by now */
    app_host_poll(app, now_ms);        /* after the pump: a wait sees the newest screen */
    pen_test_poll(&app->pen, app->session.term); /* a report taken: mark, line, arm again */
    /* saver_width is set only by a program that draws the saver (the board); ndtermx does not
       draw it yet, and there a saver nobody sees would only eat the next key */
    if ((app->session.settings.saverwait > 0) && !app->saver.on && (app->saver_width > 0) &&
        !app->menu.open && /* not over the menu or the OPCOM tool: they wait for the machine */
        ((now_ms - app->input_ms) >= ((uint64_t)app->session.settings.saverwait * 60000u)))
    {
        app_saver(app, true); /* no key or mouse for "saverwait" minutes (Ronny, 11 Dec 2026) */
    }
    if (app->saver.on && (app->session.settings.saver == 0) &&
        ((now_ms - app->saver_since_ms) >= SAVER_RANDOM_MS))
    {
        /* random: a new saver each 10 minutes (Ronny, 11 December 2026) */
        saver_stop(&app->saver);
        saver_start(&app->saver, saver_pick(app), RT_MAX_COLS < 80 ? RT_MAX_COLS : 80,
                    RT_MAX_ROWS, app->saver_width, app->saver_height, now_ms);
        app->saver_since_ms = now_ms;
        app->saver_ended = true; /* the program copies in full, then draws the new one */
    }
    (void)saver_tick(&app->saver, now_ms);       /* the program sees saver.steps move on */
    session_status(&app->session, &status);
    if (status.sent != app->sent)
    {
        app->sent_ms = now_ms;
    }
    if (status.received != app->received)
    {
        app->received_ms = now_ms;
    }
    app->sent = status.sent;
    app->received = status.received;
}

bool app_lamps_lit(const App *app)
{
    return (app != NULL) && (lamp_lit(app, app->sent_ms) || lamp_lit(app, app->received_ms) ||
                             key_name_shown(app));
}

/* One part of the status line, put together before it is known whether it fits. */
typedef struct
{
    char text[APP_STATUS_MAX + 1u];
    AppLeds leds; /* columns from the start of the part */
} StatusPart;

/* Add " NAME" to a part; with lamps, three blanks with the lamp in the middle one first. */
static void part_lamp(StatusPart *part, bool lamps, const char *name, RtLampState state)
{
    const size_t used = strlen(part->text);
    const size_t room = sizeof part->text - used;

    if (lamps && (part->leds.count < APP_LEDS_MAX))
    {
        /* the lamp in the cell right after its name: " tx*" (Ronny, 9 December 2026: "the LED
           must be after TX not before", and "tx rx doesnt need so much space") */
        part->leds.col[part->leds.count] = (int)used + 1 + (int)strlen(name);
        part->leds.state[part->leds.count] = state;
        part->leds.count++;
        (void)snprintf(&part->text[used], room, " %s ", name);
        return;
    }
    (void)snprintf(&part->text[used], room, " %s", name);
}

/* Put a part at the end of the line, with " |" before it unless it is the first, when the whole
 * part fits in width columns; a part that does not fit is left out whole, never cut. */
static void add_part(char *text, int width, AppLeds *leds, const StatusPart *part)
{
    const size_t used = strlen(text);
    const char *bar = (used > 0u) ? " |" : "";
    const size_t length = strlen(bar) + strlen(part->text);

    if ((part->text[0] == '\0') || ((used + length) > (size_t)width) ||
        ((used + length) > APP_STATUS_MAX))
    {
        return;
    }
    (void)snprintf(&text[used], (APP_STATUS_MAX + 1u) - used, "%s%s", bar, part->text);
    for (int i = 0; (leds != NULL) && (i < part->leds.count) && (leds->count < APP_LEDS_MAX); i++)
    {
        leds->col[leds->count] = (int)(used + strlen(bar)) + part->leds.col[i];
        leds->state[leds->count] = part->leds.state[i];
        leds->count++;
    }
}

/* Put the right-hand parts at the end of the line, with " |" before them and spaces between,
 * when they fit in width columns; when they do not, the left parts that fit stay and the right
 * ones are left out whole, as add_part does with one part. */
static void place_right(char *line, int width, AppLeds *leds, const char *right,
                        const AppLeds *right_leds)
{
    const size_t used = strlen(line);
    const size_t length = strlen(right) + 1u; /* and the bar's "|" */

    if ((right[0] == '\0') || ((used + length) > (size_t)width) ||
        ((used + length) > APP_STATUS_MAX))
    {
        return;
    }
    const size_t at = (size_t)width - strlen(right); /* where right starts */

    memset(&line[used], ' ', at - 1u - used);
    line[at - 1u] = '|';
    (void)snprintf(&line[at], (APP_STATUS_MAX + 1u) - at, "%s", right);
    for (int i = 0; (leds != NULL) && (right_leds != NULL) && (i < right_leds->count) &&
                    (leds->count < APP_LEDS_MAX);
         i++)
    {
        leds->col[leds->count] = (int)at + right_leds->col[i];
        leds->state[leds->count] = right_leds->state[i];
        leds->count++;
    }
}

void app_status(const App *app, const RtLampState lamps[RT_LAMPS], AppLeds *leds, int width,
                char *text, size_t cap)
{
    static const char *const k_tdv_lamps[RT_LAMPS] = {"EXP", "APP", "BUSY", "MSG"};
    static const char *const k_vt_lamps[RT_LAMPS] = {"L1", "L2", "L3", "L4"};
    char line[APP_STATUS_MAX + 1u] = "";
    StatusPart part;
    RtConnStatus status;

    if ((app == NULL) || (lamps == NULL) || (text == NULL) || (cap == 0u))
    {
        return;
    }
    const bool vt100 = (app->session.settings.model == RT_MODEL_VT100);
    const bool sent = lamp_lit(app, app->sent_ms);
    const bool received = lamp_lit(app, app->received_ms);

    if (leds != NULL)
    {
        leds->count = 0;
    }
    if (app->pen.on)
    {
        /* in place of the status line, cut to the width like every other part: the board pads
           the rest with spaces and must never get more than width (a longer line crashed the
           RP2350pc in memset, 10 December 2026) */
        const size_t room = (width < 0) ? 0u : (size_t)width;

        pen_test_status(&app->pen, text, (cap < (room + 1u)) ? cap : (room + 1u));
        return;
    }
    session_status(&app->session, &status);
    /* In order; when the window is narrow the parts that do not fit drop out whole. */
    memset(&part, 0, sizeof part);
    (void)snprintf(part.text, sizeof part.text, " %s %s", app->program, APP_VERSION);
    add_part(line, width, leds, &part);
    (void)snprintf(part.text, sizeof part.text, " %s", vt100 ? "VT100" : "TDV 2200");
    add_part(line, width, leds, &part);
    /* The line: a serial line as its port, speed and frame ("UEXT1 9600 8N1", "USB FTDI 9600
       8N1"; Ronny, 9 December 2026: not the command line's words); otherwise the address,
       "not connected" or "closed: ..." (session_status). */
    const RtConnAddress *const address = &app->session.address;
    if ((app->session.conn != NULL) && !app->session.lost && (address->kind == RT_CONN_SERIAL))
    {
        char name[48];

        app_host_line_name(address->host, name, sizeof name);
        (void)snprintf(part.text, sizeof part.text, " %s %d %d%c%d", name, address->baud,
                       address->data_bits, address->parity, address->stop_bits);
    }
    else
    {
        (void)snprintf(part.text, sizeof part.text, " %.150s", status.text);
    }
    add_part(line, width, leds, &part);

    /* tx, rx and the lit lamps go at the right end, next to the F12 key of the key row below
       (Ronny, 9 December 2026). They are put together on their own, then moved right. */
    char right[APP_STATUS_MAX + 1u] = "";
    AppLeds right_leds;
    AppLeds *const rl = (leds != NULL) ? &right_leds : NULL;

    if (rl != NULL)
    {
        rl->count = 0;
    }
    memset(&part, 0, sizeof part);
    if (leds != NULL)
    {
        /* tx and rx in one part, " tx* rx*": 8 cells (was 12 with a bar between) */
        part_lamp(&part, true, "tx", sent ? RT_LAMP_ON : RT_LAMP_OFF);
        if (key_name_shown(app))
        {
            part_lamp(&part, false, rt_keys_info(app->session.last_key)->name, RT_LAMP_OFF);
        }
        part_lamp(&part, true, "rx", received ? RT_LAMP_ON : RT_LAMP_OFF);
    }
    else
    {
        (void)snprintf(part.text, sizeof part.text, " tx (%c)%s%s rx (%c)", sent ? 'x' : ' ',
                       key_name_shown(app) ? " " : "",
                       key_name_shown(app) ? rt_keys_info(app->session.last_key)->name : "",
                       received ? 'x' : ' ');
    }
    add_part(right, width, rl, &part);
    /* The names of the lit lamps, unless the program shows them on its drawn keyboard
       (has_colours: ndtermx); the board draws no keyboard and shows them here. */
    memset(&part, 0, sizeof part);
    for (int i = 0; ((leds == NULL) || !app->menu.has_colours) && (i < RT_LAMPS); i++)
    {
        if (lamps[i] != RT_LAMP_OFF)
        {
            part_lamp(&part, false, vt100 ? k_vt_lamps[i] : k_tdv_lamps[i], lamps[i]);
        }
    }
    add_part(right, width, rl, &part);
    place_right(line, width, leds, right, rl);
    /* No "F12 menu" here: the key row below says it (APP_KEY_ROW, Ronny, 6 December 2026). */
    (void)snprintf(text, cap, "%s", line);
}

/* "1h 02m 03s" */
static void duration_text(time_t seconds, char *text, size_t cap)
{
    const long s = (long)seconds;

    (void)snprintf(text, cap, "%ldh %02ldm %02lds", s / 3600L, (s / 60L) % 60L, s % 60L);
}

/* One row "label : value" of the statistics page. */
static void stat_row(App *app, const char *label, const char *value)
{
    char row[MENU_STAT_LEN + 1u];

    /* A long label or value is cut on this row: it is for reading only. The widths add up to
       72, which fits the row (MENU_STAT_LEN), so gcc sees no cut it can not prove. */
    (void)snprintf(row, sizeof row, "%-25.25s : %.44s", label, value);
    menu_stat(&app->menu, row);
}

/* The rows of the statistics page, made new each time the menu is drawn. */
static void fill_stats(App *app)
{
    const Session *session = &app->session;
    const time_t now = time(NULL);
    char value[64];
    char label[40];
    RtConnStatus status;

    session_status(session, &status);
    menu_stats_clear(&app->menu);
    stat_row(app, "Address", status.text);
    stat_row(app, "Terminal type told", options_terminal_type(session->settings.model));
    duration_text((session->connected != 0) ? (now - session->connected) : 0, value, sizeof value);
    stat_row(app, "Connected for", (session->connected != 0) ? value : "-");
    duration_text(now - session->started, value, sizeof value);
    (void)snprintf(label, sizeof label, "%s running for", app->program);
    stat_row(app, label, value);
    (void)snprintf(value, sizeof value, "%llu sent, %llu received", (unsigned long long)status.sent,
                   (unsigned long long)status.received);
    stat_row(app, "This connection", value);
    (void)snprintf(value, sizeof value, "%llu sent, %llu received",
                   (unsigned long long)(session->sent_before + status.sent),
                   (unsigned long long)(session->received_before + status.received));
    stat_row(app, "All connections", value);
    (void)snprintf(value, sizeof value, "%lu", (unsigned long)session->connects);
    stat_row(app, "Connections opened", value);
    (void)snprintf(value, sizeof value, "%lu", (unsigned long)session->keys);
    stat_row(app, "Keys sent", value);
    (void)snprintf(value, sizeof value, "%lu", (unsigned long)session->breaks);
    stat_row(app, "Breaks sent", value);
    /* uint32_t is unsigned long on the RP2350pc's compiler: %lu with a cast is right on both. */
    /* Counted by the terminal since it was made (or since the emulation was switched). */
    (void)snprintf(value, sizeof value, "%lu", (unsigned long)rt_term_unhandled(session->term));
    stat_row(app, "Sequences not carried out", value);
    if (app_host_mcp_port(app) != 0)
    {
        (void)snprintf(value, sizeof value, "127.0.0.1:%d/mcp, %u tools called",
                       app_host_mcp_port(app), (unsigned)app->mcp_calls);
        stat_row(app, "MCP server", value);
    }
}

void app_prepare_menu(App *app)
{
    if (app == NULL)
    {
        return;
    }
    menu_sync(&app->menu, &app->session.settings, session_connected(&app->session));
    fill_stats(app);
    /* the serial line in use, for the Line row and page */
    const RtConnAddress *const address = &app->session.address;
    Menu *const menu = &app->menu;

    menu->line_now[0] = '\0';
    menu->line_host[0] = '\0';
    if (address->kind == RT_CONN_SERIAL)
    {
        char name[48];

        app_host_line_name(address->host, name, sizeof name);
        (void)snprintf(menu->line_now, sizeof menu->line_now, "%s %d %d%c%d", name, address->baud,
                       address->data_bits, address->parity, address->stop_bits);
        (void)snprintf(menu->line_host, sizeof menu->line_host, "%.23s", address->host);
        menu->line_baud = address->baud;
        (void)snprintf(menu->line_fmt, sizeof menu->line_fmt, "%d%c%d", address->data_bits,
                       address->parity, address->stop_bits);
    }
}

void app_disconnect(App *app)
{
    if (app != NULL)
    {
        menu_action(app, MENU_DISCONNECT);
    }
}

void app_ask_quit(App *app)
{
    if (app == NULL)
    {
        return;
    }
    if (!session_connected(&app->session))
    {
        app->quit = true;
        return;
    }
    menu_sync(&app->menu, &app->session.settings, true);
    menu_open(&app->menu, MENU_PAGE_QUIT);
    app->menu_changed = true;
}

void app_stop(App *app)
{
    if (app != NULL)
    {
        data_log_use(app, false); /* the last text written away */
        free(app->plot_data);     /* a --plot --baud still running */
        app->plot_data = NULL;
        app_host_stop(app);
        session_destroy(&app->session);
    }
}

/* The test takes the terminal's answers (Session.answer_tap). */
static void pen_answer(void *ctx, const uint8_t *data, size_t length)
{
    pen_test_take(ctx, data, length);
}

void app_pen_test(App *app, bool on)
{
    if ((app == NULL) || (app->session.term == NULL) || (on == app->pen.on) ||
        (on && (rt_term_graphics(app->session.term) == NULL)))
    {
        return; /* a VT100 has no TD720 board */
    }
    if (on)
    {
        app->session.answer_tap = pen_answer;
        app->session.answer_tap_ctx = &app->pen;
        pen_test_start(&app->pen, app->session.term);
    }
    else
    {
        pen_test_stop(&app->pen, app->session.term); /* its last report still comes to the tap */
        app->session.answer_tap = NULL;
        app->session.answer_tap_ctx = NULL;
    }
}

/* A saver for the setting "saver": that one, or for 0 (random) any other than the one shown
   last. The numbers come from a small xorshift fed by the clock; nothing needs good ones. */
static int saver_pick(App *app)
{
    static uint32_t s_seed;

    if (app->session.settings.saver != 0)
    {
        return app->session.settings.saver;
    }
    s_seed ^= (uint32_t)app->now_ms | 1u;
    s_seed ^= s_seed << 13u;
    s_seed ^= s_seed >> 17u;
    s_seed ^= s_seed << 5u;
    /* the ones that draw something: Blank is only had by choosing it */
    int kind = 1 + (int)(s_seed % (uint32_t)SAVER_DRAWN);

    if (kind == app->saver.kind)
    {
        kind = (kind % SAVER_DRAWN) + 1; /* never the same twice in a row */
    }
    return kind;
}

void app_saver(App *app, bool on)
{
    if ((app == NULL) || (on == app->saver.on))
    {
        return;
    }
    if (on)
    {
        saver_start(&app->saver, saver_pick(app), RT_MAX_COLS < 80 ? RT_MAX_COLS : 80,
                    RT_MAX_ROWS, app->saver_width, app->saver_height, app->now_ms);
        app->saver_since_ms = app->now_ms;
    }
    else
    {
        saver_stop(&app->saver);
        app->saver_ended = true;
    }
    app->menu_changed = true;
}
