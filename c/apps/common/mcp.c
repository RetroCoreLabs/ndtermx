/*
 * mcp.c - the MCP server of ndterm and ndtermx. See mcp.h for the tools and the transport.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "mcp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "json.h"
#include "retroterm/rt_keys.h"
#include "retroterm/rt_term.h"
#include "version.h"

#define TEXT_MAX      65536u /* text of one tool answer, before JSON escapes */
#define ARGS_MAX      10
#define VALUE_MAX     1024u /* longest argument value read */
#define TIMEOUT_MS    30000 /* terminal_waitfor without timeout, as WAITFOR of the C# */
#define PROTOCOL_LAST "2025-06-18"

/* JSON-RPC 2.0 error codes (JSON-RPC 2.0 specification, 5.1). */
#define RPC_PARSE   (-32700)
#define RPC_INVALID (-32600)
#define RPC_METHOD  (-32601)
#define RPC_PARAMS  (-32602)

/* One argument of a tool: the same table gives the schema of tools/list and the check that
   refuses a name the tool does not have, as HandWrittenTool of RetroTermToolProvider.cs. */
typedef struct
{
    const char *name;
    const char *type; /* JSON schema type: string, integer, boolean */
    bool required;
    const char *description;
} McpArg;

typedef struct
{
    const char *name;
    const char *description;
    McpArg args[ARGS_MAX];
} McpTool;

/* The descriptions are those of the C# commands where the tool does the same; where ndterm
   does less, the description says so. */
static const McpTool k_tools[] = {
    {"terminal_connect",
     "Connect the terminal: by a name of the hosts list (with its emulation and keyboard "
     "language), ad-hoc with host and port, or protocol=serial with port_name. A connection that "
     "is open is closed first.",
     {{"name", "string", false, "Host name of the hosts list; the other arguments are ignored"},
      {"host", "string", false, "Host name or IP address (telnet/ssh)"},
      {"port", "integer", false, "TCP port, default 23"},
      {"protocol", "string", false, "telnet (default), ssh or serial"},
      {"username", "string", false, "SSH user name"},
      {"port_name", "string", false, "Serial port, e.g. /dev/ttyS0 or COM3"},
      {"baud", "integer", false, "Serial speed in bits per second, default 9600"},
      {"data_bits", "integer", false, "Serial data bits 5-8, default 8"},
      {"parity", "string", false, "Serial parity: none (default), odd or even"},
      {"stop_bits", "string", false, "Serial stop bits: 1 (default) or 2"}}},
    {"terminal_disconnect", "Disconnect the terminal. The last screen stays.", {{NULL}}},
    {"terminal_send",
     "Send exactly the given text, as typed on the keyboard of the terminal (national characters "
     "of its keyboard language become their 7-bit codes). Nothing is appended; end with \\r "
     "yourself for a carriage return.",
     {{"text", "string", true,
       "The text to send. Escapes: \\r \\n \\t \\e (ESC) \\xHH (hex) \\NNN (octal)"}}},
    {"terminal_sendkey",
     "Press a named TDV 2200 key: TDV.HJELP, HJELP, SLUTT, P1, or a grid position like G53. "
     "Keys by name are TDV keys only; on a VT100 nothing is sent.",
     {{"key", "string", true, "Key name, optionally with its family TDV."},
      {"shift", "boolean", false, "Send the shifted variant when the key has one"}}},
    {"terminal_readscreen",
     "Read the screen as plain text, with the cursor position (row,column from 0), the lamps "
     "that are lit, and per row its line size, its attributes and the TDV pictures that have no "
     "Unicode character.",
     {{"strip", "boolean", false, "Strip trailing blanks from rows and drop trailing blank rows"}}},
    {"terminal_waitfor",
     "Wait until a text appears on the screen (tail = prompt matching). Timeout is in "
     "milliseconds; the answer always carries the screen.",
     {{"pattern", "string", true, "The text to wait for"},
      {"regex", "boolean", false, "Not built in ndterm: true is refused"},
      {"where", "string", false, "tail (default; the last non-blank rows) or screen"},
      {"timeout", "integer", false, "Give up after this many milliseconds, default 30000"},
      {"tailrows", "integer", false, "Rows of the tail for where=tail, default 1"}}},
    {"terminal_build",
     "Which build of ndterm this server is: version, commit and build date.",
     {{NULL}}},
    {"terminal_pckey",
     "Press a key of the PC keyboard as if typed in the window (ndtermx only), and get back "
     "the key log line: the key, the Shift/Ctrl/Alt held, the program's key and the bytes "
     "sent to the host. Use it to check what a PC key such as Alt+P sends.",
     {{"key", "string", true, "SDL key name: P, F1, Return, Escape, Up, Keypad 5 ..."},
      {"mods", "string", false, "shift, ctrl, alt joined by +, e.g. alt or shift+alt"}}},
    {"terminal_mouse",
     "Move the mouse in the window (ndtermx only) and click, as if done by hand: the light pen, "
     "the graphics cross-hair, text selection. x and y are pixels of a terminal_screenshot.",
     {{"x", "integer", true, "Pixels from the left"},
      {"y", "integer", true, "Pixels from the top"},
      {"button", "string", false, "left (default), middle, right, or none to only move"}}},
    {"terminal_screenshot",
     "Write what the program's window shows (text screen, graphics, status bar) to a PNG file. "
     "Only a program with a window (ndtermx) has one.",
     {{"path", "string", false, "The file to write, default /tmp/ndtermx-screenshot.png"}}},
};

#define TOOL_COUNT ((int)(sizeof k_tools / sizeof k_tools[0]))

static char s_text[TEXT_MAX]; /* one thread: the text of the answer being made */

/* ---------------------------------------------------------------- answers */

static void put_head(Writer *out, const char *id)
{
    writer_text(out, "{\"jsonrpc\":\"2.0\",\"id\":");
    writer_text(out, (id[0] != '\0') ? id : "null");
}

static void answer_error(Writer *out, const char *id, int code, const char *message)
{
    char number[16];

    put_head(out, id);
    (void)snprintf(number, sizeof number, "%d", code);
    writer_text(out, ",\"error\":{\"code\":");
    writer_text(out, number);
    writer_text(out, ",\"message\":");
    json_put_string(out, message);
    writer_text(out, "}}");
}

/* The result of a tool: one text, and whether the tool failed (MCP "Tools", tool result). */
static void answer_tool(Writer *out, const char *id, const char *text, bool failed)
{
    put_head(out, id);
    writer_text(out, ",\"result\":{\"content\":[{\"type\":\"text\",\"text\":");
    json_put_string(out, text);
    writer_text(out, failed ? "}],\"isError\":true}}" : "}],\"isError\":false}}");
}

/* ---------------------------------------------------------------- the screen */

/* The character of a cell for text: a blank cell is a blank, a picture without Unicode U+FFFD. */
static uint32_t cell_char(const RtCell *cell)
{
    const uint32_t c = rt_cell_unicode(cell);

    if (c != 0u)
    {
        return c;
    }
    return ((cell->codepoint == 0u) || (cell->codepoint == ' ')) ? ' ' : 0xFFFDu;
}

/* One row as UTF-8 into w; with strip, the blanks at its end are left out. */
static void row_text(const RtTerm *term, int row, bool strip, Writer *w)
{
    const RtCell *cells = rt_term_row(term, row);
    int end = rt_term_cols(term);

    while (strip && (end > 0) && (cell_char(&cells[end - 1]) == ' '))
    {
        end--;
    }
    for (int col = 0; col < end; col++)
    {
        writer_utf8(w, cell_char(&cells[col]));
    }
}

static bool row_blank(const RtTerm *term, int row)
{
    const RtCell *cells = rt_term_row(term, row);

    for (int col = 0; col < rt_term_cols(term); col++)
    {
        if (cell_char(&cells[col]) != ' ')
        {
            return false;
        }
    }
    return true;
}

/* The rows of the screen, LF between them; with strip, blank rows at the end are left out. */
static void screen_text(const RtTerm *term, bool strip, Writer *w)
{
    int rows = rt_term_rows(term);

    while (strip && (rows > 0) && row_blank(term, rows - 1))
    {
        rows--;
    }
    for (int row = 0; row < rows; row++)
    {
        row_text(term, row, strip, w);
        writer_text(w, (row + 1 < rows) ? "\n" : "");
    }
}

/* "reverse 0-9" for each run of one attribute on a row. */
static void attribute_runs(const RtCell *cells, int cols, uint16_t bit, const char *name, Writer *w,
                           bool *any)
{
    for (int col = 0; col < cols; col++)
    {
        if ((cells[col].attrs & bit) == 0u)
        {
            continue;
        }
        const int start = col;

        while (((col + 1) < cols) && ((cells[col + 1].attrs & bit) != 0u))
        {
            col++;
        }
        writer_text(w, *any ? ", " : " ");
        writer_text(w, name);
        writer_text(w, " ");
        writer_number(w, start);
        writer_text(w, "-");
        writer_number(w, col);
        *any = true;
    }
}

/* The extra lines of terminal_readscreen for one row: size, attributes, pictures. */
static void row_details(const RtTerm *term, int row, Writer *w)
{
    static const char *const k_sizes[] = {"single", "wide", "tall top", "tall bottom"};
    static const struct
    {
        uint16_t bit;
        const char *name;
    } k_attrs[] = {{RT_ATTR_BOLD, "bold"},           {RT_ATTR_DIM, "dim"},
                   {RT_ATTR_UNDERLINE, "underline"}, {RT_ATTR_BLINK, "blink"},
                   {RT_ATTR_REVERSE, "reverse"},     {RT_ATTR_HIDDEN, "hidden"},
                   {RT_ATTR_PROTECTED, "protected"}};
    const RtCell *cells = rt_term_row(term, row);
    const int cols = rt_term_cols(term);
    const RtLineSize size = rt_term_line_size(term, row);
    const size_t before = w->used;
    bool any = false;

    writer_text(w, "\n[row ");
    writer_number(w, row);
    writer_text(w, ":");
    if ((size != RT_LINE_SINGLE) && ((unsigned)size < 4u))
    {
        writer_text(w, " ");
        writer_text(w, k_sizes[size]);
        any = true;
    }
    for (size_t i = 0u; i < (sizeof k_attrs / sizeof k_attrs[0]); i++)
    {
        attribute_runs(cells, cols, k_attrs[i].bit, k_attrs[i].name, w, &any);
    }
    for (int col = 0; col < cols; col++)
    {
        if (cell_char(&cells[col]) == 0xFFFDu)
        {
            writer_text(w, any ? ", " : " ");
            writer_text(w, "picture at ");
            writer_number(w, col);
            writer_text(w, " set ");
            writer_number(w, cells[col].font);
            writer_text(w, " code ");
            writer_number(w, (int)cells[col].codepoint);
            any = true;
        }
    }
    writer_text(w, "]");
    if (!any)
    {
        w->used = before; /* a plain row has no line */
    }
}

static void readscreen(const App *app, bool strip, Writer *w)
{
    static const char *const k_tdv[RT_LAMPS] = {"EXP", "APP", "BUSY", "MSG"};
    static const char *const k_vt[RT_LAMPS] = {"L1", "L2", "L3", "L4"};
    const RtTerm *term = app->session.term;
    const bool vt = (app->session.settings.model == RT_MODEL_VT100);
    RtState state;
    bool lit = false;

    rt_term_state(term, &state);
    screen_text(term, strip, w);
    /* The cursor from 0, as ReadScreenCommand of the C# (ScreenSnapshot.cs: 0-based). */
    writer_text(w, "\n[cursor ");
    writer_number(w, state.row);
    writer_text(w, ",");
    writer_number(w, state.col);
    writer_text(w, "]");
    for (int lamp = 0; lamp < RT_LAMPS; lamp++)
    {
        const RtLampState on = rt_term_lamp(term, lamp);

        if (on != RT_LAMP_OFF)
        {
            writer_text(w, lit ? ", " : "\n[lamps ");
            writer_text(w, vt ? k_vt[lamp] : k_tdv[lamp]);
            writer_text(w, (on == RT_LAMP_BLINK) ? " blink" : " on");
            lit = true;
        }
    }
    writer_text(w, lit ? "]" : "");
    for (int row = 0; row < rt_term_rows(term); row++)
    {
        row_details(term, row, w);
    }
    writer_text(w, session_connected(&app->session) ? "" : "\n[not connected]");
}

/* ---------------------------------------------------------------- arguments */

/* Every name in arguments must be one of the tool's, or sessionId (see mcp.h). */
static bool check_names(const McpTool *tool, JsonValue arguments, char *bad, size_t cap)
{
    char name[64];
    size_t offset = 0u;

    while (json_each(arguments, &offset, name, sizeof name, NULL))
    {
        bool known = (strcmp(name, "sessionId") == 0);

        for (int i = 0; (i < ARGS_MAX) && (tool->args[i].name != NULL) && !known; i++)
        {
            known = (strcmp(tool->args[i].name, name) == 0);
        }
        if (!known)
        {
            (void)snprintf(bad, cap, "%s", name);
            return false;
        }
    }
    return true;
}

static bool arg_text(JsonValue arguments, const char *name, char *out, size_t cap)
{
    JsonValue value;

    return json_member(arguments, name, &value) && (json_string(value, out, cap) >= 0);
}

/* terminal_pckey: the program presses a PC key through its own key handler (App.pc_key). */
static bool tool_pckey(App *app, JsonValue arguments, Writer *w)
{
    char key[64] = "";
    char mods[64] = "";
    char line[256] = "";

    if (!arg_text(arguments, "key", key, sizeof key))
    {
        writer_text(w, "key is missing");
        return false;
    }
    (void)arg_text(arguments, "mods", mods, sizeof mods); /* missing: no Shift/Ctrl/Alt */
    if (app->pc_key == NULL)
    {
        writer_text(w, "this program has no window keyboard to press");
        return false;
    }
    const bool ok = app->pc_key(app->screenshot_ctx, key, mods, line, sizeof line);

    writer_text(w, line);
    return ok;
}

static int arg_int(JsonValue arguments, const char *name, int otherwise);

/* terminal_mouse: the program moves and clicks through its own mouse handler (App.pc_mouse). */
static bool tool_mouse(App *app, JsonValue arguments, Writer *w)
{
    static const char *const k_buttons[4] = {"none", "left", "middle", "right"};
    char name[16] = "left";
    const int x = arg_int(arguments, "x", -1);
    const int y = arg_int(arguments, "y", -1);
    int button = 0;

    (void)arg_text(arguments, "button", name, sizeof name); /* missing: left */
    while ((button < 4) && (strcmp(name, k_buttons[button]) != 0))
    {
        button++;
    }
    if ((x < 0) || (y < 0) || (button == 4))
    {
        writer_text(w, "x and y are pixels from 0; button is left, middle, right or none");
        return false;
    }
    if (app->pc_mouse == NULL)
    {
        writer_text(w, "this program has no window to click in");
        return false;
    }
    app->pc_mouse(app->screenshot_ctx, x, y, button);
    writer_text(w, (button == 0) ? "moved" : "clicked");
    return true;
}

/* terminal_screenshot: the program writes its window's picture (App.screenshot). */
static bool tool_screenshot(App *app, JsonValue arguments, Writer *w)
{
    char path[512] = "/tmp/ndtermx-screenshot.png";
    char error[160] = "";

    (void)arg_text(arguments, "path", path, sizeof path); /* missing: the default */
    if (app->screenshot == NULL)
    {
        writer_text(w, "this program has no window to take a picture of");
        return false;
    }
    if (!app->screenshot(app->screenshot_ctx, path, error, sizeof error))
    {
        writer_text(w, error);
        return false;
    }
    writer_text(w, path);
    return true;
}

static int arg_int(JsonValue arguments, const char *name, int otherwise)
{
    JsonValue value;
    int number = otherwise;

    /* A number given as text ("23") is taken too: some clients send every argument as text. */
    char text[16];

    if (json_member(arguments, name, &value) && !json_int(value, &number) &&
        (json_string(value, text, sizeof text) > 0))
    {
        char *rest = NULL;
        const long read = strtol(text, &rest, 10);

        number = ((rest != NULL) && (*rest == '\0')) ? (int)read : otherwise;
    }
    return number;
}

static bool arg_bool(JsonValue arguments, const char *name, bool otherwise)
{
    JsonValue value;
    bool truth = otherwise;
    char text[8];

    if (json_member(arguments, name, &value) && !json_bool(value, &truth) &&
        (json_string(value, text, sizeof text) > 0))
    {
        truth =
            (strcmp(text, "true") == 0) ? true : ((strcmp(text, "false") == 0) ? false : otherwise);
    }
    return truth;
}

/* ---------------------------------------------------------------- the tools */

/* The escapes of SEND (BuiltinCommands.cs: \r \n \t \e \xHH \NNN), undone in place. */
static size_t undo_escapes(char *text)
{
    size_t out = 0u;

    for (size_t in = 0u; text[in] != '\0'; in++)
    {
        const char next = text[in + 1u];

        if ((text[in] != '\\') || (next == '\0'))
        {
            text[out++] = text[in];
            continue;
        }
        in++;
        if ((next == 'x') && (strspn(&text[in + 1u], "0123456789abcdefABCDEF") >= 2u))
        {
            const char hex[3] = {text[in + 1u], text[in + 2u], '\0'};

            text[out++] = (char)strtol(hex, NULL, 16);
            in += 2u;
        }
        else if ((next >= '0') && (next <= '7'))
        {
            int value = 0;
            size_t digits = 0u;

            while ((digits < 3u) && (text[in + digits] >= '0') && (text[in + digits] <= '7'))
            {
                value = (value * 8) + (text[in + digits] - '0');
                digits++;
            }
            text[out++] = (char)value;
            in += digits - 1u;
        }
        else
        {
            const char *known = strchr("rnte\\", next);
            static const char k_to[] = "\r\n\t\x1b\\";

            text[out++] = (known != NULL) ? k_to[known - "rnte\\"] : next;
        }
    }
    text[out] = '\0';
    return out;
}

/* Control bytes go as they are; the rest as typed, through the keyboard language. */
static void send_text(Session *session, const char *text, size_t length)
{
    uint8_t bytes[VALUE_MAX * 8u];
    size_t start = 0u;

    for (size_t i = 0u; i <= length; i++)
    {
        const unsigned char ch = (i < length) ? (unsigned char)text[i] : 0u;
        const bool control = (i < length) && ((ch < 0x20u) || (ch == 0x7Fu));

        if (!control && (i < length))
        {
            continue;
        }
        const size_t made =
            rt_keys_text(&text[start], i - start, session->settings.language,
                         rt_keys_encoding(session->settings.model), bytes, sizeof bytes);

        session_send(session, bytes, made);
        if (control)
        {
            session_send(session, &ch, 1u);
        }
        start = i + 1u;
    }
}

static bool tool_send(App *app, JsonValue arguments, Writer *w)
{
    static char text[VALUE_MAX];

    if (!arg_text(arguments, "text", text, sizeof text))
    {
        writer_text(w, "text is missing or too long");
        return false;
    }
    if (!session_connected(&app->session))
    {
        writer_text(w, "not connected - nothing was sent");
        return false;
    }
    send_text(&app->session, text, undo_escapes(text));
    return true;
}

static bool tool_sendkey(App *app, JsonValue arguments, Writer *w)
{
    char name[64];

    if (!arg_text(arguments, "key", name, sizeof name))
    {
        writer_text(w, "key is missing");
        return false;
    }
    const bool vt_family = (strncmp(name, "VT.", 3u) == 0) || (strncmp(name, "vt.", 3u) == 0);
    const char *bare = ((strncmp(name, "TDV.", 4u) == 0) || (strncmp(name, "tdv.", 4u) == 0))
                           ? &name[4]
                           : (vt_family ? &name[3] : name);
    const int by_name = rt_keys_find_name(bare);
    const int key = (by_name >= 0) ? by_name : rt_keys_find_grid(bare);

    if (vt_family || (app->session.settings.model != RT_MODEL_TDV2200))
    {
        writer_text(w, "keys by name are TDV 2200 keys; the terminal is not a TDV 2200 or the key "
                       "is a VT key - nothing was sent");
        return false;
    }
    if (key < 0)
    {
        writer_text(w, "no TDV key named ");
        writer_text(w, bare);
        writer_text(w, " - nothing was sent");
        return false;
    }
    if (!session_connected(&app->session))
    {
        writer_text(w, "not connected - nothing was sent");
        return false;
    }
    session_press(&app->session, key, arg_bool(arguments, "shift", false) ? RT_MOD_SHIFT : 0u);
    writer_text(w, "pressed TDV.");
    writer_text(w, rt_keys_info(key)->name);
    return true;
}

/* Parity and stop bits of terminal_connect as the C# words. */
static bool serial_frame(JsonValue arguments, RtConnAddress *address, Writer *w)
{
    char parity[8] = "none";
    char stop[8] = "1";

    (void)arg_text(arguments, "parity", parity, sizeof parity);
    (void)arg_text(arguments, "stop_bits", stop, sizeof stop);
    address->parity = (strcmp(parity, "none") == 0)   ? 'N'
                      : (strcmp(parity, "odd") == 0)  ? 'O'
                      : (strcmp(parity, "even") == 0) ? 'E'
                                                      : '?';
    address->stop_bits = (strcmp(stop, "1") == 0) ? 1 : ((strcmp(stop, "2") == 0) ? 2 : 0);
    address->baud = arg_int(arguments, "baud", 9600);
    address->data_bits = arg_int(arguments, "data_bits", 8);
    if ((address->parity == '?') || (address->stop_bits == 0) || (address->data_bits < 5) ||
        (address->data_bits > 8) || (address->baud <= 0))
    {
        writer_text(w,
                    "serial frame not possible here: parity none, odd or even; stop_bits 1 or 2; "
                    "data_bits 5 to 8");
        return false;
    }
    return true;
}

/* The address of terminal_connect without name. */
static bool connect_address(JsonValue arguments, RtConnAddress *address, Writer *w)
{
    char protocol[16] = "telnet";
    char where[RT_CONN_HOST_MAX + 1u] = "";
    char user[RT_CONN_USER_MAX + 1u] = "";

    (void)arg_text(arguments, "protocol", protocol, sizeof protocol);
    const bool serial = (strcmp(protocol, "serial") == 0);
    const bool ssh = (strcmp(protocol, "ssh") == 0);

    if (!serial && !ssh && (strcmp(protocol, "telnet") != 0))
    {
        writer_text(w, "protocol must be telnet, ssh or serial");
        return false;
    }
    if (!arg_text(arguments, serial ? "port_name" : "host", where, sizeof where) ||
        (where[0] == '\0'))
    {
        writer_text(w, serial ? "port_name is missing" : "host (or name) is missing");
        return false;
    }
    if (rt_conn_parse(where, serial ? RT_CONN_SERIAL : (ssh ? RT_CONN_SSH : RT_CONN_TELNET),
                      address) != 0)
    {
        writer_text(w, "the address can not be read: ");
        writer_text(w, where);
        return false;
    }
    if (serial)
    {
        return serial_frame(arguments, address, w);
    }
    address->port = arg_int(arguments, "port", ssh ? 22 : 23);
    if (arg_text(arguments, "username", user, sizeof user))
    {
        (void)snprintf(address->user, sizeof address->user, "%s", user);
    }
    return (address->port >= 1) && (address->port <= 65535);
}

static bool tool_connect(App *app, JsonValue arguments, Writer *w)
{
    char name[SETTINGS_NAME_MAX + 1u];
    char error[RT_CONN_TEXT_MAX + 1u] = "";
    RtConnAddress address;
    RtConnStatus status;
    int result = 0;

    if (arg_text(arguments, "name", name, sizeof name) && (name[0] != '\0'))
    {
        result = app_connect_host(app, name, error, sizeof error);
    }
    else
    {
        if (!connect_address(arguments, &address, w))
        {
            return false;
        }
        result = app_connect(app, &address, error, sizeof error);
    }
    if (result != 0)
    {
        writer_text(w, (error[0] != '\0') ? error : "connect failed");
        return false;
    }
    session_status(&app->session, &status);
    writer_text(w, "connected: ");
    writer_text(w, status.text);
    return true;
}

static bool tool_build(const App *app, Writer *w)
{
    writer_text(w, app->program);
    writer_text(w, " " APP_VERSION ", commit " APP_COMMIT ", built " APP_BUILD_DATE);
    return true;
}

/* ---------------------------------------------------------------- waitfor */

/* The rows a wait looks at, LF between them, into w. */
static void wait_text(const RtTerm *term, const McpWait *wait, Writer *w)
{
    int last = rt_term_rows(term) - 1;
    int first = 0;

    if (!wait->tail)
    {
        screen_text(term, false, w);
        return;
    }
    while ((last > 0) && row_blank(term, last))
    {
        last--;
    }
    first = last - ((wait->tailrows > 0) ? wait->tailrows : 1) + 1;
    first = (first < 0) ? 0 : first;
    for (int row = first; row <= last; row++)
    {
        row_text(term, row, true, w);
        writer_text(w, (row < last) ? "\n" : "");
    }
}

static bool pattern_found(const App *app, const McpWait *wait)
{
    static char rows[TEXT_MAX];
    Writer w = {rows, sizeof rows - 1u, 0u, false};

    wait_text(app->session.term, wait, &w);
    rows[w.used] = '\0';
    return strstr(rows, wait->pattern) != NULL;
}

bool mcp_wait_poll(App *app, McpWait *wait, uint64_t now_ms, Writer *out)
{
    Writer w = {s_text, sizeof s_text - 1u, 0u, false};

    if ((app == NULL) || (wait == NULL) || (out == NULL) || !wait->active)
    {
        return false;
    }
    const bool found = pattern_found(app, wait);
    const bool lost = !session_connected(&app->session);
    const bool late = (now_ms >= wait->deadline_ms);

    if (!found && !lost && !late)
    {
        return false;
    }
    if (!found)
    {
        char line[MCP_PATTERN_MAX + 64u];

        (void)snprintf(line, sizeof line,
                       lost ? "Connection lost while waiting\n"
                            : "Timeout after %d ms waiting for '%s'\n",
                       (int)(now_ms - wait->started_ms), wait->pattern);
        writer_text(&w, line);
    }
    screen_text(app->session.term, true, &w);
    s_text[w.used] = '\0';
    answer_tool(out, wait->id, s_text, !found);
    wait->active = false;
    return true;
}

static bool tool_waitfor(JsonValue arguments, uint64_t now_ms, McpWait *wait, Writer *w)
{
    char where[16] = "tail";

    if (arg_bool(arguments, "regex", false))
    {
        writer_text(w, "regex=true is not built in ndterm; give the text itself");
        return false;
    }
    (void)arg_text(arguments, "where", where, sizeof where);
    if ((strcmp(where, "tail") != 0) && (strcmp(where, "screen") != 0))
    {
        writer_text(w, "where must be tail or screen (ndterm keeps no scrollback)");
        return false;
    }
    if (!arg_text(arguments, "pattern", wait->pattern, sizeof wait->pattern) ||
        (wait->pattern[0] == '\0'))
    {
        writer_text(w, "pattern is missing or too long");
        return false;
    }
    const int timeout = arg_int(arguments, "timeout", TIMEOUT_MS);

    wait->tail = (strcmp(where, "tail") == 0);
    wait->tailrows = arg_int(arguments, "tailrows", 1);
    wait->started_ms = now_ms;
    wait->deadline_ms = now_ms + (uint64_t)((timeout > 0) ? timeout : 0);
    wait->active = true;
    return true;
}

/* ---------------------------------------------------------------- methods */

static void tools_list(Writer *out, const char *id)
{
    put_head(out, id);
    writer_text(out, ",\"result\":{\"tools\":[");
    for (int t = 0; t < TOOL_COUNT; t++)
    {
        const McpTool *tool = &k_tools[t];
        bool first_required = true;

        writer_text(out, (t > 0) ? ",{\"name\":" : "{\"name\":");
        json_put_string(out, tool->name);
        writer_text(out, ",\"description\":");
        json_put_string(out, tool->description);
        writer_text(out, ",\"inputSchema\":{\"type\":\"object\",\"properties\":{"
                         "\"sessionId\":{\"type\":\"string\",\"description\":"
                         "\"Taken for the C# RetroTerm tools; ndterm has one session\"}");
        for (int a = 0; (a < ARGS_MAX) && (tool->args[a].name != NULL); a++)
        {
            writer_text(out, ",");
            json_put_string(out, tool->args[a].name);
            writer_text(out, ":{\"type\":");
            json_put_string(out, tool->args[a].type);
            writer_text(out, ",\"description\":");
            json_put_string(out, tool->args[a].description);
            writer_text(out, "}");
        }
        writer_text(out, "},\"required\":[");
        for (int a = 0; (a < ARGS_MAX) && (tool->args[a].name != NULL); a++)
        {
            if (tool->args[a].required)
            {
                writer_text(out, first_required ? "" : ",");
                json_put_string(out, tool->args[a].name);
                first_required = false;
            }
        }
        writer_text(out, "]}}");
    }
    writer_text(out, "]}}");
}

static void initialize(Writer *out, const char *id, JsonValue params)
{
    static const char *const k_known[] = {"2025-06-18", "2025-03-26", "2024-11-05"};
    char asked[32] = "";
    const char *version = PROTOCOL_LAST;
    JsonValue value;

    /* The version the client asks for when this server has it, else the newest it has
       (MCP "Lifecycle", version negotiation). */
    if (json_member(params, "protocolVersion", &value) &&
        (json_string(value, asked, sizeof asked) > 0))
    {
        for (size_t i = 0u; i < (sizeof k_known / sizeof k_known[0]); i++)
        {
            version = (strcmp(asked, k_known[i]) == 0) ? k_known[i] : version;
        }
    }
    put_head(out, id);
    writer_text(out, ",\"result\":{\"protocolVersion\":");
    json_put_string(out, version);
    writer_text(out, ",\"capabilities\":{\"tools\":{}},\"serverInfo\":{\"name\":\"ndterm\","
                     "\"version\":\"" APP_VERSION "\"},\"instructions\":");
    json_put_string(out,
                    "ndterm terminal control (TDV 2200 / VT100). Connect with "
                    "terminal_connect, then drive it with terminal_send / terminal_waitfor / "
                    "terminal_readscreen. Sequence steps by waiting on the screen "
                    "(terminal_waitfor), never with fixed delays. On a fresh SINTRAN "
                    "connection send ESC first (terminal_send text=\\e). Build " APP_COMMIT ".");
    writer_text(out, "}}");
}

/* tools/call: the tool's text answer, or a wait that is answered later. */
static int call_tool(App *app, const char *id, JsonValue params, uint64_t now_ms, McpWait *wait,
                     Writer *out)
{
    char name[48];
    char bad[64] = "";
    JsonValue name_value;
    JsonValue arguments = {"{}", 2u};
    Writer w = {s_text, sizeof s_text - 1u, 0u, false};
    int t = 0;

    if (!json_member(params, "name", &name_value) ||
        (json_string(name_value, name, sizeof name) < 0))
    {
        answer_error(out, id, RPC_PARAMS, "tools/call without a tool name");
        return 1;
    }
    while ((t < TOOL_COUNT) && (strcmp(k_tools[t].name, name) != 0))
    {
        t++;
    }
    if (t == TOOL_COUNT)
    {
        answer_error(out, id, RPC_PARAMS, "no such tool");
        return 1;
    }
    (void)json_member(params, "arguments", &arguments);
    if (!json_is(arguments, '{') || !check_names(&k_tools[t], arguments, bad, sizeof bad))
    {
        (void)snprintf(s_text, sizeof s_text, "unknown argument '%s' for %s", bad, name);
        answer_tool(out, id, s_text, true);
        return 1;
    }
    app->mcp_calls++;
    bool ok = true;

    if (strcmp(name, "terminal_connect") == 0)
    {
        ok = tool_connect(app, arguments, &w);
    }
    else if (strcmp(name, "terminal_disconnect") == 0)
    {
        app_disconnect(app);
        writer_text(&w, "disconnected");
    }
    else if (strcmp(name, "terminal_send") == 0)
    {
        ok = tool_send(app, arguments, &w);
    }
    else if (strcmp(name, "terminal_sendkey") == 0)
    {
        ok = tool_sendkey(app, arguments, &w);
    }
    else if (strcmp(name, "terminal_pckey") == 0)
    {
        ok = tool_pckey(app, arguments, &w);
    }
    else if (strcmp(name, "terminal_mouse") == 0)
    {
        ok = tool_mouse(app, arguments, &w);
    }
    else if (strcmp(name, "terminal_screenshot") == 0)
    {
        ok = tool_screenshot(app, arguments, &w);
    }
    else if (strcmp(name, "terminal_readscreen") == 0)
    {
        readscreen(app, arg_bool(arguments, "strip", true), &w);
    }
    else if (strcmp(name, "terminal_waitfor") == 0)
    {
        ok = tool_waitfor(arguments, now_ms, wait, &w);
        if (ok)
        {
            (void)snprintf(wait->id, sizeof wait->id, "%s", id);
            return mcp_wait_poll(app, wait, now_ms, out) ? 1 : 0;
        }
    }
    else
    {
        ok = tool_build(app, &w);
    }
    s_text[w.used] = '\0';
    answer_tool(out, id, s_text, !ok);
    return 1;
}

int mcp_answer(App *app, const char *body, size_t length, uint64_t now_ms, McpWait *wait,
               Writer *out)
{
    JsonValue message;
    JsonValue value;
    JsonValue params = {"{}", 2u};
    char id[MCP_ID_MAX + 1u] = "";
    char method[48] = "";

    if ((app == NULL) || (body == NULL) || (wait == NULL) || (out == NULL))
    {
        return 0;
    }
    if (!json_parse(body, length, &message))
    {
        answer_error(out, "", RPC_PARSE, "the body is not JSON");
        return 1;
    }
    if (!json_is(message, '{'))
    {
        answer_error(out, "", RPC_INVALID, "one JSON-RPC object is expected (no batches)");
        return 1;
    }
    const bool has_id = json_member(message, "id", &value) && !json_is(value, 'n');

    if (has_id && (value.length <= MCP_ID_MAX))
    {
        memcpy(id, value.at, value.length);
        id[value.length] = '\0';
    }
    if (!json_member(message, "method", &value) || (json_string(value, method, sizeof method) < 0))
    {
        /* a response from the client, or something else: nothing to answer */
        if (!has_id)
        {
            return 0;
        }
        answer_error(out, id, RPC_INVALID, "no method");
        return 1;
    }
    if (!has_id)
    {
        return 0; /* a notification: notifications/initialized and the like */
    }
    (void)json_member(message, "params", &params);
    if (strcmp(method, "initialize") == 0)
    {
        initialize(out, id, params);
    }
    else if (strcmp(method, "ping") == 0)
    {
        put_head(out, id);
        writer_text(out, ",\"result\":{}}");
    }
    else if (strcmp(method, "tools/list") == 0)
    {
        tools_list(out, id);
    }
    else if (strcmp(method, "tools/call") == 0)
    {
        return call_tool(app, id, params, now_ms, wait, out);
    }
    else
    {
        answer_error(out, id, RPC_METHOD, "method not found");
    }
    return 1;
}

/* ---------------------------------------------------------------- HTTP */

/* The value of a header in the head of a request, case-blind name; false when there is none. */
static bool header_value(const char *head, size_t length, const char *name, char *out, size_t cap)
{
    const size_t name_length = strlen(name);

    for (size_t i = 0u; (i + name_length + 1u) < length; i++)
    {
        const bool line_start = (i > 0u) && (head[i - 1u] == '\n');
        bool same = line_start && (head[i + name_length] == ':');

        for (size_t k = 0u; same && (k < name_length); k++)
        {
            same = ((head[i + k] | 0x20) == (name[k] | 0x20));
        }
        if (!same)
        {
            continue;
        }
        size_t start = i + name_length + 1u;
        size_t end = start;

        while ((start < length) && (head[start] == ' '))
        {
            start++;
        }
        end = start;
        while ((end < length) && (head[end] != '\r') && (head[end] != '\n'))
        {
            end++;
        }
        (void)snprintf(out, cap, "%.*s", (int)(end - start), &head[start]);
        return true;
    }
    return false;
}

/* An Origin of this machine: http(s)://localhost or 127.0.0.1, with or without a port. */
static bool local_origin(const char *origin)
{
    static const char *const k_local[] = {"http://localhost", "https://localhost",
                                          "http://127.0.0.1", "https://127.0.0.1"};

    for (size_t i = 0u; i < (sizeof k_local / sizeof k_local[0]); i++)
    {
        const size_t length = strlen(k_local[i]);

        if ((strncmp(origin, k_local[i], length) == 0) &&
            ((origin[length] == '\0') || (origin[length] == ':') || (origin[length] == '/')))
        {
            return true;
        }
    }
    return false;
}

long mcp_http_request(const char *data, size_t used, const char **body, size_t *length, int *status)
{
    char value[128];
    const char *end = NULL;

    if ((data == NULL) || (body == NULL) || (length == NULL) || (status == NULL))
    {
        return -1;
    }
    for (size_t i = 0u; (i + 3u) < used; i++)
    {
        if (memcmp(&data[i], "\r\n\r\n", 4u) == 0)
        {
            end = &data[i + 4u];
            break;
        }
    }
    if (end == NULL)
    {
        return (used >= MCP_REQUEST_MAX) ? -1 : 0;
    }
    const size_t head = (size_t)(end - data);
    long content = 0;

    if (header_value(data, head, "Transfer-Encoding", value, sizeof value))
    {
        return -1; /* chunked bodies are not read; MCP clients send Content-Length */
    }
    if (header_value(data, head, "Content-Length", value, sizeof value))
    {
        char *rest = NULL;

        content = strtol(value, &rest, 10);
        if ((rest == value) || (content < 0) || ((head + (size_t)content) > MCP_REQUEST_MAX))
        {
            return -1;
        }
    }
    if ((used - head) < (size_t)content)
    {
        return 0;
    }
    const bool post = (strncmp(data, "POST ", 5u) == 0);
    const char *path = strchr(data, ' ');
    const bool to_mcp = (path != NULL) && (strncmp(path, " /mcp", 5u) == 0) &&
                        ((path[5] == ' ') || (path[5] == '?') || (path[5] == '/'));

    *status = !to_mcp ? 404 : (!post ? 405 : 0);
    if ((*status == 0) && header_value(data, head, "Origin", value, sizeof value) &&
        !local_origin(value))
    {
        *status = 403;
    }
    *body = end;
    *length = (size_t)content;
    return (long)(head + (size_t)content);
}

static void http_send(RtPeer *peer, int status, const char *body, size_t length)
{
    char head[256];
    const char *reason = (status == 200)   ? "OK"
                         : (status == 202) ? "Accepted"
                         : (status == 403) ? "Forbidden"
                         : (status == 404) ? "Not Found"
                         : (status == 405) ? "Method Not Allowed"
                                           : "Bad Request";
    const int head_length =
        snprintf(head, sizeof head,
                 "HTTP/1.1 %d %s\r\nContent-Type: application/json\r\nContent-Length: %zu\r\n"
                 "%s\r\n",
                 status, reason, length, (status == 405) ? "Allow: POST\r\n" : "");

    if ((head_length > 0) && ((size_t)head_length < sizeof head))
    {
        (void)rt_peer_write(peer, (const uint8_t *)head, (size_t)head_length);
        (void)rt_peer_write(peer, (const uint8_t *)body, length); /* a lost peer is seen at read */
    }
}

/* ---------------------------------------------------------------- the server */

int mcp_open(Mcp *mcp, int port, char *error, size_t cap)
{
    if (mcp == NULL)
    {
        return -1;
    }
    memset(mcp, 0, sizeof *mcp);
    mcp->listener = rt_listen_open(port, error, cap);
    mcp->port = port;
    return (mcp->listener != NULL) ? 0 : -1;
}

static void drop_client(McpClient *client)
{
    rt_peer_close(client->peer);
    client->peer = NULL;
    client->used = 0u;
    client->wait.active = false;
}

/* Answer the requests that are all there; stop at a wait, which holds the connection. */
static void serve_requests(Mcp *mcp, McpClient *client, App *app, uint64_t now_ms)
{
    while (!client->wait.active && (client->peer != NULL))
    {
        const char *body = NULL;
        size_t length = 0u;
        int status = 0;
        const long whole = mcp_http_request(client->request, client->used, &body, &length, &status);
        Writer out = {mcp->answer, sizeof mcp->answer, 0u, false};

        if (whole == 0)
        {
            return;
        }
        if (whole < 0)
        {
            http_send(client->peer, 400, "", 0u);
            drop_client(client);
            return;
        }
        if (status != 0)
        {
            http_send(client->peer, status, "", 0u);
        }
        else if (mcp_answer(app, body, length, now_ms, &client->wait, &out) == 1)
        {
            http_send(client->peer, out.full ? 400 : 200, mcp->answer, out.full ? 0u : out.used);
        }
        else if (!client->wait.active)
        {
            http_send(client->peer, 202, "", 0u); /* a notification */
        }
        else
        {
            /* a wait: answered by mcp_poll when it ends */
        }
        memmove(client->request, &client->request[whole], client->used - (size_t)whole);
        client->used -= (size_t)whole;
    }
}

static void serve_client(Mcp *mcp, McpClient *client, App *app, uint64_t now_ms)
{
    Writer out = {mcp->answer, sizeof mcp->answer, 0u, false};

    if (client->wait.active && mcp_wait_poll(app, &client->wait, now_ms, &out))
    {
        http_send(client->peer, 200, mcp->answer, out.used);
    }
    if (client->wait.active)
    {
        return; /* HTTP/1.1 answers in order: the next request waits for this one */
    }
    const int got = rt_peer_read(client->peer, (uint8_t *)&client->request[client->used],
                                 sizeof client->request - client->used);

    if (got < 0)
    {
        drop_client(client);
        return;
    }
    client->used += (size_t)got;
    serve_requests(mcp, client, app, now_ms);
}

void mcp_poll(Mcp *mcp, App *app, uint64_t now_ms)
{
    if ((mcp == NULL) || (app == NULL) || (mcp->listener == NULL))
    {
        return;
    }
    RtPeer *peer = rt_listen_accept(mcp->listener);

    for (int i = 0; (peer != NULL) && (i < MCP_CLIENTS); i++)
    {
        if (mcp->clients[i].peer == NULL)
        {
            mcp->clients[i].peer = peer;
            mcp->clients[i].used = 0u;
            peer = NULL;
        }
    }
    rt_peer_close(peer); /* all places taken */
    for (int i = 0; i < MCP_CLIENTS; i++)
    {
        if (mcp->clients[i].peer != NULL)
        {
            serve_client(mcp, &mcp->clients[i], app, now_ms);
        }
    }
}

void mcp_close(Mcp *mcp)
{
    if (mcp == NULL)
    {
        return;
    }
    for (int i = 0; i < MCP_CLIENTS; i++)
    {
        drop_client(&mcp->clients[i]);
    }
    rt_listen_close(mcp->listener);
    mcp->listener = NULL;
}
