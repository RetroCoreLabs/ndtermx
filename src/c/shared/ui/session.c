/*
 * session.c - a terminal and its connection to a host.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "session.h"

#include <stdio.h>
#include <string.h>

#include "options.h"
#include "retroterm/rt_keys.h"
#include "retroterm/rt_tek.h"

#define READ_CHUNK 4096u
#define READS_MAX  16 /* chunks taken at a time, so that keys and drawing are not held up */

static void send_bytes(Session *session, const uint8_t *data, size_t length)
{
    if (!session_connected(session) || (length == 0u))
    {
        return;
    }
    data_log_add(session->log, DATA_LOG_SENT, data, length); /* NULL: no log */
    if (rt_conn_write(session->conn, data, length) != 0)
    {
        session->lost = true;
    }
}

/* Typed bytes to the host, and with local echo on (settings "echo") into the terminal too, as
 * a line that does not echo shows nothing of what is typed (Ronny, 7 December 2026: "we need a
 * function to enable echo to test"). The terminal's own answers (on_send) are not echoed. */
static void send_typed(Session *session, const uint8_t *data, size_t length)
{
    for (size_t i = 0u; (i < length) && (session->typed_count < sizeof session->typed); i++)
    {
        session->typed[session->typed_count++] = data[i]; /* the key log */
    }
    send_bytes(session, data, length);
    if (session->settings.echo && (session->term != NULL) && (length > 0u))
    {
        rt_term_feed(session->term, data, length);
    }
}

/* The terminal's answers to the host. */
static void on_send(void *ctx, const uint8_t *data, size_t length)
{
    Session *const session = ctx;

    if (session->answer_tap != NULL)
    {
        session->answer_tap(session->answer_tap_ctx, data, length);
        return;
    }
    send_bytes(ctx, data, length);
}

static void on_bell(void *ctx)
{
    ((Session *)ctx)->bells++;
}

/* The printer of the programs: it takes the bytes and the terminal goes on (Ronny, 12 December
   2026: print, then go on). Where printed bytes should end up (a file, a real printer) is not
   decided yet; for now they are counted. */
static bool on_print(void *ctx, const uint8_t *data, size_t length)
{
    (void)data;
    ((Session *)ctx)->printed += length;
    return true;
}

/* A terminal of the model of the settings, with the callbacks of this session: in the caller's
 * memory when the session has some, else allocated. */
static RtTerm *make_term(Session *session, RtModel model)
{
    const RtCallbacks callbacks = {
        .ctx = session, .send = on_send, .bell = on_bell, .print = on_print};
    RtSwitches switches = rt_term_default_switches(model);

    switches.xterm_tek = session->settings.xterm_tek; /* settings "xtermtek" */
    switches.answers_who = session->settings.answers_who; /* settings "whoareyou" */
    RtTerm *const term = (session->term_memory != NULL)
                             ? rt_term_init(session->term_memory, session->term_memory_size,
                                            model, &switches, &callbacks)
                             : rt_term_create(model, &switches, &callbacks);

    /* the PUSH keys of the settings, as the TDV has its own from EAROM at power on */
    for (int k = 0; (term != NULL) && (k < (int)RT_PUSH_KEYS); k++)
    {
        (void)rt_term_set_push_key(term, k + 1, session->settings.push[k],
                                   session->settings.push_length[k]); /* fits: settings.c */
    }
    return term;
}

/* Free the terminal, unless it lives in the caller's memory. */
static void free_term(Session *session, RtTerm *term)
{
    if (session->term_memory == NULL)
    {
        rt_term_destroy(term);
    }
}

int session_create(Session *session, const AppSettings *settings)
{
    return session_create_in(session, settings, NULL, 0u);
}

int session_create_in(Session *session, const AppSettings *settings, void *memory, size_t size)
{
    if ((session == NULL) || (settings == NULL))
    {
        return -1;
    }
    memset(session, 0, sizeof *session);
    session->settings = *settings;
    session->term_memory = memory;
    session->term_memory_size = size;
    session->started = time(NULL);
    session->term = make_term(session, settings->model);
    return (session->term != NULL) ? 0 : -1;
}

int session_connect(Session *session, const RtConnAddress *address, char *error, size_t cap)
{
    if ((session == NULL) || (address == NULL) || (session->term == NULL))
    {
        if ((error != NULL) && (cap > 0u))
        {
            (void)snprintf(error, cap, "no address given");
        }
        return -1;
    }
    session_disconnect(session);
    const RtConnOptions options = {.terminal_type = options_terminal_type(session->settings.model),
                                   .cols = rt_term_cols(session->term),
                                   .rows = rt_term_rows(session->term),
                                   .ask = session->ask,
                                   .ask_ctx = session->ask_ctx};

    session->address = *address;
    session->conn = rt_conn_open(address, &options, error, cap);
    if (session->conn == NULL)
    {
        return -1;
    }
    session->connects++;
    session->connected = time(NULL);
    return 0;
}

void session_disconnect(Session *session)
{
    if (session == NULL)
    {
        return;
    }
    RtConnStatus status;

    rt_conn_status(session->conn, &status); /* all zero without a connection */
    session->sent_before += status.sent;
    session->received_before += status.received;
    rt_conn_close(session->conn);
    session->conn = NULL;
    session->connected = 0;
    session->lost = false;
}

bool session_connected(const Session *session)
{
    return (session != NULL) && (session->conn != NULL) && !session->lost;
}

int session_set_model(Session *session, RtModel model)
{
    if (session == NULL)
    {
        return -1;
    }
    RtTerm *const old = session->term;
    RtTerm *const term = make_term(session, model);

    if (term == NULL)
    {
        return -1;
    }
    if (term != old)
    {
        free_term(session, old);
    }
    session->term = term;
    session->settings.model = model;
    return 0;
}

int session_pump(Session *session)
{
    uint8_t buffer[READ_CHUNK];
    int came = 0;

    if (!session_connected(session))
    {
        return 0;
    }
    for (int i = 0; i < READS_MAX; i++)
    {
        const int got = rt_conn_read(session->conn, buffer, sizeof buffer);

        if (got < 0)
        {
            session->lost = true;
            return -1;
        }
        if (got == 0)
        {
            break;
        }
        data_log_add(session->log, DATA_LOG_RECEIVED, buffer, (size_t)got);
        if ((session->receive_tap == NULL) ||
            !session->receive_tap(session->receive_tap_ctx, buffer, (size_t)got))
        {
            rt_term_feed(session->term, buffer, (size_t)got);
        }
        came = 1;
    }
    return session->lost ? -1 : came;
}

/* Carry out the answer to a key: bytes, the text of a PUSH key, or a thing the TDV does itself. */
/*
 * While the graphics board's cross-hair is up the main board hands it every key and none goes to
 * the host (U32 9794). An arrow moves it; a typing key is the pick. Measured: the typing keys are
 * the ones whose keyboard code is below 7Fh (src/shared/spec/tdv2200/keys.json); the keypad,
 * RETURN, HOME and the rest have codes above. The pick carries the character typed. The real
 * keyboard's own code is the same for SPACE, digits and letters, but not for some Norwegian signs
 * (key B0 "<" has 5Ch) nor for letters under CAPS.
 */
#define CROSS_AGAIN_MS 100u /* 5 board ticks at 50 Hz, as the C# RetroTerm assumes */

static void cross_key(Session *session, uint8_t code)
{
    const bool again = (session->now_ms - session->cross_ms) <= CROSS_AGAIN_MS;

    session->cross_ms = session->now_ms;
    (void)rt_term_crosshair_key(session->term, code, again);
    session->keys++;
}

/* The keyboard code of a TDV key for the cross-hair. */
static uint8_t cross_code(int key, const uint8_t *bytes, int length)
{
    static const struct
    {
        const char *grid;
        uint8_t code;
    } k_arrows[4] = {{"C48", RT_TD720_KEY_UP},
                     {"A48", RT_TD720_KEY_DOWN},
                     {"B49", RT_TD720_KEY_RIGHT},
                     {"B47", RT_TD720_KEY_LEFT}};
    const RtKeyInfo *const info = rt_keys_info(key);

    for (size_t i = 0u; (info != NULL) && (i < (sizeof k_arrows / sizeof k_arrows[0])); i++)
    {
        if (strcmp(info->grid, k_arrows[i].grid) == 0)
        {
            return k_arrows[i].code;
        }
    }
    const bool types = (info != NULL) && ((info->flags & RT_KEY_TYPEWRITER) != 0u);

    return (types && (length == 1) && (bytes[0] < 0x7Fu)) ? bytes[0] : RT_TD720_KEY_OTHER;
}

static void carry_out(Session *session, const RtKeyPress *press, const uint8_t *bytes)
{
    size_t length = 0u;

    if (rt_term_crosshair(session->term))
    {
        cross_key(session, cross_code(press->key, bytes, press->bytes));
        return;
    }
    if ((press->bytes > 0) || (press->push > 0))
    {
        /* the key's name goes on the status line (app_status) */
        session->last_key = press->key;
        session->key_ms = (session->now_ms != 0u) ? session->now_ms : 1u;
    }
    if (press->bytes > 0)
    {
        send_typed(session, bytes, (size_t)press->bytes);
        session->keys++;
    }
    else if (press->push > 0)
    {
        const uint8_t *text = rt_term_push_key(session->term, press->push, &length);

        send_typed(session, text, (text != NULL) ? length : 0u);
        session->keys++;
    }
    else if ((press->bytes == RT_KEYS_E_LOCAL) && (press->local == RT_LOCAL_CLEAR))
    {
        rt_term_clear_key(session->term);
    }
    else if ((press->bytes == RT_KEYS_E_LOCAL) && (press->local == RT_LOCAL_BREAK))
    {
        session_break(session);
    }
    else
    {
        /* nothing to send: a key without a code in this mode, or one the window deals with */
    }
}

static RtKeyModes modes_of(const Session *session)
{
    RtState state;

    rt_term_state(session->term, &state);
    return rt_keys_modes(&state, session->settings.language);
}

/* ALT, or ALT and SHIFT, with a key of the host on a TDV: the key of the settings. */
static bool alt_key(Session *session, int host, unsigned mods)
{
    const unsigned held = mods & (RT_MOD_SHIFT | RT_MOD_CTRL | RT_MOD_ALT | RT_MOD_META);
    uint8_t bytes[RT_KEYS_MAX];

    if ((session->settings.model != RT_MODEL_TDV2200) ||
        ((held != RT_MOD_ALT) && (held != (RT_MOD_ALT | RT_MOD_SHIFT))))
    {
        return false;
    }
    const int key = rt_keymap_alt(&session->settings.keys, host, (mods & RT_MOD_SHIFT) != 0u);

    if (key < 0)
    {
        return false;
    }
    RtKeyModes modes = modes_of(session);
    RtKeyPress press = {.key = key, .mods = mods};

    /* As alt_press in keys_tdv.c: the code of Extended Control Mode, no application keypad. */
    modes.extended = true;
    modes.app_keypad = false;
    press.bytes = rt_keys_tdv_code(key, mods, &modes, bytes, sizeof bytes);
    if (press.bytes == RT_KEYS_E_PUSH)
    {
        press.push = rt_keys_push_number(key, mods);
    }
    carry_out(session, &press, bytes);
    return true;
}

/* A key of the host alone, or with SHIFT, on a TDV that the settings give another TDV key, or
 * none. Returns false for a key the settings leave as it is. */
static bool plain_key(Session *session, int host, unsigned mods)
{
    const unsigned held = mods & (RT_MOD_SHIFT | RT_MOD_CTRL | RT_MOD_ALT | RT_MOD_META);
    const int key = rt_keymap_plain(&session->settings.keys, host, held);

    if ((session->settings.model != RT_MODEL_TDV2200) || (key == RT_KEYMAP_DEFAULT))
    {
        return false;
    }
    if (key != RT_KEYMAP_NONE)
    {
        session_press(session, key, 0u); /* the TDV key alone: SHIFT picked the slot */
    }
    return true;
}

bool session_key(Session *session, int host, unsigned mods)
{
    uint8_t bytes[RT_KEYS_MAX];
    RtKeyPress press = {.bytes = RT_KEYS_E_UNKNOWN, .key = RT_KEYS_E_UNKNOWN}; /* no 4580 key yet */

    if ((session == NULL) || (session->term == NULL) || alt_key(session, host, mods) ||
        plain_key(session, host, mods))
    {
        return false;
    }
    if ((host == (int)RT_HOST_RETURN) && (mods == 0u) && (session->settings.enter != 0) &&
        !rt_term_crosshair(session->term))
    {
        /* Return as set in F12 Terminal: LF or CR LF; CR goes the normal way below */
        static const uint8_t k_lf[] = {0x0Au};
        static const uint8_t k_crlf[] = {0x0Du, 0x0Au};

        if (session->settings.enter == 1)
        {
            send_typed(session, k_lf, sizeof k_lf);
        }
        else
        {
            send_typed(session, k_crlf, sizeof k_crlf);
        }
        session->keys++;
        return false;
    }
    const RtKeyModes modes = modes_of(session);

    if (session->settings.model == RT_MODEL_VT100)
    {
        press.bytes = rt_keys_vt100_host(host, mods, &modes, bytes, sizeof bytes);
    }
    else
    {
        /* ALT with a key that has no TDV key in the settings: the library's answer, which
           types the character or sends nothing. */
        press = rt_keys_tdv_host(host, mods & ~(unsigned)RT_MOD_ALT, &modes, bytes, sizeof bytes);
    }
    if (press.bytes == RT_KEYS_E_TEXT)
    {
        return true;
    }
    carry_out(session, &press, bytes);
    return false;
}

void session_send(Session *session, const uint8_t *data, size_t length)
{
    if ((session != NULL) && (data != NULL))
    {
        send_typed(session, data, length);
    }
}

void session_text(Session *session, uint32_t codepoint, unsigned mods)
{
    uint8_t bytes[RT_KEYS_MAX];

    if ((session == NULL) || (session->term == NULL))
    {
        return;
    }
    const RtLanguage language = session->settings.language;
    const int length = rt_keys_char(codepoint, mods, language,
                                    rt_keys_encoding(session->settings.model), bytes, sizeof bytes);

    if ((length > 0) && rt_term_crosshair(session->term))
    {
        cross_key(session, ((length == 1) && (bytes[0] < 0x7Fu)) ? bytes[0] : RT_TD720_KEY_OTHER);
    }
    else if (length > 0)
    {
        send_typed(session, bytes, (size_t)length);
        session->keys++;
    }
    else
    {
        /* a character the terminal's language does not have */
    }
}

void session_press(Session *session, int key, unsigned mods)
{
    uint8_t bytes[RT_KEYS_MAX];

    if ((session == NULL) || (session->term == NULL) ||
        (session->settings.model != RT_MODEL_TDV2200))
    {
        return;
    }
    const RtKeyModes modes = modes_of(session);
    RtKeyPress press = {.key = key, .mods = mods};

    press.bytes = rt_keys_tdv_press(key, mods, &modes, bytes, sizeof bytes);
    if (press.bytes == RT_KEYS_E_PUSH)
    {
        press.push = rt_keys_push_number(key, mods);
    }
    else if (press.bytes == RT_KEYS_E_LOCAL)
    {
        press.local = rt_keys_local(key, mods);
    }
    else
    {
        /* bytes, or nothing to send */
    }
    carry_out(session, &press, bytes);
}

void session_send_press(Session *session, const RtKeyPress *press, const uint8_t *bytes)
{
    if ((session == NULL) || (session->term == NULL) || (press == NULL) ||
        ((bytes == NULL) && (press->bytes > 0)))
    {
        return;
    }
    carry_out(session, press, bytes);
}

void session_break(Session *session)
{
    if (!session_connected(session))
    {
        return;
    }
    session->breaks++;
    /* only a failed line is lost; a line that can not send a break (the USB adapter of the
       RP2350pc: TinyUSB's CDC host has no break request) stays open (10 December 2026: break
       dropped the line) */
    const int result = rt_conn_break(session->conn);

    if ((result == RT_CONN_E_IO) || (result == RT_CONN_E_CLOSED))
    {
        session->lost = true;
    }
}

void session_status(const Session *session, RtConnStatus *status)
{
    if (status == NULL)
    {
        return;
    }
    rt_conn_status((session != NULL) ? session->conn : NULL, status);
    if ((session == NULL) || (session->conn == NULL))
    {
        (void)snprintf(status->text, sizeof status->text, "not connected");
    }
    else if (session->lost)
    {
        char text[sizeof status->text];

        memcpy(text, status->text, sizeof text); /* snprintf must not read what it writes */
        (void)snprintf(status->text, sizeof status->text, "closed: %.140s", text);
    }
    else
    {
        /* the text of the connection */
    }
}

void session_destroy(Session *session)
{
    if (session == NULL)
    {
        return;
    }
    rt_conn_close(session->conn);
    free_term(session, session->term);
    session->conn = NULL;
    session->term = NULL;
}
