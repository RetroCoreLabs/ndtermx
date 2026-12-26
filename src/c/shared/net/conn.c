/*
 * conn.c - one connection to a host: the address as text, and telnet on top of a byte line.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * No code of an operating system is here; the lines are in tcp_posix.c and serial_posix.c.
 */
#include "rtnet/rt_conn.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "conn_internal.h"
#include "rtnet/rt_telnet.h"

#define PORT_TELNET     23
#define PORT_SSH        22
#define PORT_MAX        65535
#define BAUD_DEFAULT    9600
#define BAUD_MAX        4000000L
#define TIMEOUT_DEFAULT 10000
#define ESCAPE_ROOM     1024u /* bytes sent to the line at a time, in telnet form */

struct RtConn
{
    RtLine line;
    RtConnKind kind;
    RtTelnet telnet; /* used when kind is RT_CONN_TELNET */
    bool failed;     /* the line gave an error; nothing more is read or written */
    uint64_t sent;
    uint64_t received;
    char text[RT_CONN_TEXT_MAX + 1u];
};

/* Copy text of a known length into a field; false when it is empty or does not fit. */
static bool copy_part(char *field, size_t cap, const char *text, size_t length)
{
    if ((length == 0u) || (length >= cap))
    {
        return false;
    }
    memcpy(field, text, length);
    field[length] = '\0';
    return true;
}

/* A whole number that fills the text and lies in a range; -1 otherwise. */
static long number_in(const char *text, long lowest, long highest)
{
    char *end = NULL;
    const long value = strtol(text, &end, 10);

    return ((end != text) && (*end == '\0') && (value >= lowest) && (value <= highest)) ? value
                                                                                        : -1;
}

/* The frame of a serial port, for example 8N1 or 7e2. */
static bool parse_frame(const char *text, RtConnAddress *address)
{
    const char parity = (char)(text[0] != '\0' ? (text[1] & ~0x20) : 0); /* upper case */

    if ((strlen(text) != 3u) || (text[0] < '5') || (text[0] > '8') ||
        ((parity != 'N') && (parity != 'E') && (parity != 'O')) ||
        ((text[2] != '1') && (text[2] != '2')))
    {
        return false;
    }
    address->data_bits = text[0] - '0';
    address->parity = parity;
    address->stop_bits = text[2] - '0';
    return true;
}

/* DEVICE[,BAUD[,FRAME]] */
static bool parse_serial(const char *text, RtConnAddress *address)
{
    char rest[RT_CONN_HOST_MAX + 1u];
    const size_t device = strcspn(text, ",");

    if (!copy_part(address->host, sizeof address->host, text, device))
    {
        return false;
    }
    if (text[device] == '\0')
    {
        return true;
    }
    const char *baud = &text[device + 1u];
    const size_t digits = strcspn(baud, ",");

    if (!copy_part(rest, sizeof rest, baud, digits))
    {
        return false;
    }
    address->baud = (int)number_in(rest, 1, BAUD_MAX);
    address->given = true;
    return (address->baud > 0) &&
           ((baud[digits] == '\0') || parse_frame(&baud[digits + 1u], address));
}

/* [USER@]HOST[:PORT], with HOST in [ ] when it is an IPv6 address with a port. */
static bool parse_net(const char *text, RtConnAddress *address)
{
    const char *at = strchr(text, '@');
    const char *host = text;
    const char *port = NULL;
    size_t host_length = 0u;

    if (at != NULL)
    {
        if ((address->kind != RT_CONN_SSH) ||
            !copy_part(address->user, sizeof address->user, text, (size_t)(at - text)))
        {
            return false;
        }
        host = at + 1;
    }
    if (host[0] == '[')
    {
        const char *close = strchr(host, ']');

        if ((close == NULL) || ((close[1] != '\0') && (close[1] != ':')))
        {
            return false;
        }
        host++;
        host_length = (size_t)(close - host);
        port = (close[1] == ':') ? close + 2 : NULL;
    }
    else
    {
        const char *colon = strchr(host, ':');
        const bool one_colon = (colon != NULL) && (strchr(colon + 1, ':') == NULL);

        /* More than one colon and no [ ]: an IPv6 address without a port. */
        host_length = one_colon ? (size_t)(colon - host) : strlen(host);
        port = one_colon ? colon + 1 : NULL;
    }
    if (port != NULL)
    {
        address->port = (int)number_in(port, 1, PORT_MAX);
        address->given = true;
    }
    return (address->port > 0) && copy_part(address->host, sizeof address->host, host, host_length);
}

int rt_conn_parse(const char *text, RtConnKind kind, RtConnAddress *address)
{
    static const struct
    {
        const char *prefix;
        RtConnKind kind;
    } k_schemes[] = {
        {"telnet://", RT_CONN_TELNET}, {"ssh://", RT_CONN_SSH}, {"serial:", RT_CONN_SERIAL}};

    if ((text == NULL) || (address == NULL) || ((unsigned)kind > (unsigned)RT_CONN_EXEC))
    {
        return RT_CONN_E_ARGUMENT;
    }
    memset(address, 0, sizeof *address);
    address->kind = kind;
    for (size_t i = 0u; i < (sizeof k_schemes / sizeof k_schemes[0]); i++)
    {
        const size_t length = strlen(k_schemes[i].prefix);

        if (strncmp(text, k_schemes[i].prefix, length) == 0)
        {
            address->kind = k_schemes[i].kind;
            text += length;
            break;
        }
    }
    if (address->kind == RT_CONN_EXEC)
    {
        /* the whole text is the command line; empty is the user's shell */
        const size_t length = strlen(text);

        return ((length == 0u) || copy_part(address->host, sizeof address->host, text, length))
                   ? 0
                   : RT_CONN_E_ADDRESS;
    }
    address->port = (address->kind == RT_CONN_SSH) ? PORT_SSH : PORT_TELNET;
    address->baud = BAUD_DEFAULT;
    address->data_bits = 8;
    address->parity = 'N';
    address->stop_bits = 1;
    const bool ok =
        (address->kind == RT_CONN_SERIAL) ? parse_serial(text, address) : parse_net(text, address);

    return ok ? 0 : RT_CONN_E_ADDRESS;
}

int rt_conn_describe(const RtConnAddress *address, char *text, size_t cap)
{
    if ((address == NULL) || (text == NULL) || (cap == 0u))
    {
        return RT_CONN_E_ARGUMENT;
    }
    /* The words of the command line, as the telnet and ssh commands take them (Ronny, 4 December
       2026: no telnet:// on the screen). A long address is cut; the text is for reading. */
    const bool plain_frame =
        (address->data_bits == 8) && (address->parity == 'N') && (address->stop_bits == 1);
    /* The longest host and user shown, so that every form fits RT_CONN_TEXT_MAX and the
       compiler can see it (gcc -Wformat-truncation on the RP2350pc build): the cut is here,
       not at the end of the text. */
    const int host_shown = 100;
    const int user_shown = 32;

    if (address->kind == RT_CONN_EXEC)
    {
        (void)snprintf(text, cap, "--exec%s%.*s", (address->host[0] != '\0') ? " " : "",
                       host_shown, address->host);
    }
    else if ((address->kind == RT_CONN_SERIAL) && plain_frame)
    {
        (void)snprintf(text, cap, "--serial %.*s %d", host_shown, address->host,
                       address->baud);
    }
    else if (address->kind == RT_CONN_SERIAL)
    {
        /* The command line has no word for the frame; this form carries it. */
        (void)snprintf(text, cap, "serial:%.*s,%d,%d%c%d", host_shown, address->host,
                       address->baud, address->data_bits, address->parity, address->stop_bits);
    }
    else
    {
        (void)snprintf(text, cap, "%s%.*s%s%.*s %d",
                       (address->kind == RT_CONN_SSH) ? "--ssh " : "", user_shown, address->user,
                       (address->user[0] != '\0') ? "@" : "", host_shown, address->host,
                       address->port);
    }
    return 0;
}

/* Answers of the telnet protocol go straight to the line. */
static void on_telnet_send(void *ctx, const uint8_t *data, size_t length)
{
    RtConn *conn = ctx;

    if (!conn->failed && (conn->line.ops->write(conn->line.line, data, length) != 0))
    {
        conn->failed = true;
    }
}

static void set_error(char *error, size_t cap, const char *text)
{
    if ((error != NULL) && (cap > 0u))
    {
        (void)snprintf(error, cap, "%s", text);
    }
}

/* Open the line of the address; the text of a failure goes to reason. */
static int open_line(const RtConnAddress *address, const RtConnOptions *options, RtLine *line,
                     char *reason, size_t cap)
{
    const int timeout = (options->timeout_ms > 0) ? options->timeout_ms : TIMEOUT_DEFAULT;

    switch (address->kind)
    {
    case RT_CONN_TELNET:
        return rt_tcp_open(address->host, address->port, timeout, line, reason, cap);
    case RT_CONN_SERIAL:
        return rt_serial_open(address, line, reason, cap);
    case RT_CONN_SSH:
        return rt_ssh_open(address, options, line, reason, cap);
    case RT_CONN_EXEC:
        return rt_exec_open(address->host, options, line, reason, cap);
    default:
        (void)snprintf(reason, cap, "unknown kind of connection");
        return RT_CONN_E_ARGUMENT;
    }
}

RtConn *rt_conn_open(const RtConnAddress *address, const RtConnOptions *options, char *error,
                     size_t cap)
{
    char reason[RT_CONN_TEXT_MAX + 1u] = "";

    if ((address == NULL) || (options == NULL))
    {
        set_error(error, cap, "no address or no options given");
        return NULL;
    }
    RtConn *conn = calloc(1u, sizeof *conn);

    if (conn == NULL)
    {
        set_error(error, cap, "out of memory");
        return NULL;
    }
    conn->kind = address->kind;
    (void)rt_conn_describe(address, conn->text, sizeof conn->text);
    if ((address->kind == RT_CONN_TELNET) &&
        (rt_telnet_init(&conn->telnet, options->terminal_type, options->cols, options->rows,
                        on_telnet_send, conn) != 0))
    {
        set_error(error, cap, "the terminal type or the window size is not valid");
        free(conn);
        return NULL;
    }
    if (open_line(address, options, &conn->line, reason, sizeof reason) != 0)
    {
        set_error(error, cap, reason);
        free(conn);
        return NULL;
    }
    return conn;
}

int rt_conn_read(RtConn *conn, uint8_t *data, size_t cap)
{
    if ((conn == NULL) || (data == NULL) || (cap == 0u))
    {
        return RT_CONN_E_ARGUMENT;
    }
    if (conn->failed)
    {
        return RT_CONN_E_IO;
    }
    int length = conn->line.ops->read(conn->line.line, data, cap);

    if (length < 0)
    {
        conn->failed = true;
        return length;
    }
    if ((length > 0) && (conn->kind == RT_CONN_TELNET))
    {
        /* In place: the data is never longer than what came. */
        length = rt_telnet_receive(&conn->telnet, data, (size_t)length, data, (size_t)length);
    }
    if (conn->failed) /* an answer of telnet could not be sent */
    {
        return RT_CONN_E_IO;
    }
    conn->received += (uint64_t)length;
    return length;
}

/* Send data in telnet form, a part at a time. */
static int write_telnet(RtConn *conn, const uint8_t *data, size_t length)
{
    uint8_t out[ESCAPE_ROOM];
    size_t done = 0u;

    while (done < length)
    {
        size_t used = 0u;
        const size_t ready = rt_telnet_escape(&data[done], length - done, &used, out, sizeof out);

        if (conn->line.ops->write(conn->line.line, out, ready) != 0)
        {
            return RT_CONN_E_IO;
        }
        done += used;
    }
    return 0;
}

int rt_conn_write(RtConn *conn, const uint8_t *data, size_t length)
{
    if ((conn == NULL) || ((data == NULL) && (length > 0u)))
    {
        return RT_CONN_E_ARGUMENT;
    }
    if (conn->failed)
    {
        return RT_CONN_E_IO;
    }
    if (length == 0u)
    {
        return 0;
    }
    const int result = (conn->kind == RT_CONN_TELNET)
                           ? write_telnet(conn, data, length)
                           : conn->line.ops->write(conn->line.line, data, length);

    if (result != 0)
    {
        conn->failed = true;
        return RT_CONN_E_IO;
    }
    conn->sent += (uint64_t)length;
    return 0;
}

int rt_conn_break(RtConn *conn)
{
    if (conn == NULL)
    {
        return RT_CONN_E_ARGUMENT;
    }
    if (conn->failed)
    {
        return RT_CONN_E_IO;
    }
    if (conn->kind == RT_CONN_TELNET)
    {
        (void)rt_telnet_break(&conn->telnet); /* the telnet of a connection is never NULL */
        return conn->failed ? RT_CONN_E_IO : 0;
    }
    return conn->line.ops->send_break(conn->line.line);
}

int rt_conn_resize(RtConn *conn, int cols, int rows)
{
    if (conn == NULL)
    {
        return RT_CONN_E_ARGUMENT;
    }
    if (conn->failed)
    {
        return RT_CONN_E_IO;
    }
    if (conn->kind != RT_CONN_TELNET)
    {
        /* SSH tells the size on its channel; a serial line has no way to tell it */
        const RtLineOps *ops = conn->line.ops;

        return ((ops->resize == NULL) || (ops->resize(conn->line.line, cols, rows) == 0))
                   ? 0
                   : RT_CONN_E_IO;
    }
    if (rt_telnet_resize(&conn->telnet, cols, rows) != 0)
    {
        return RT_CONN_E_ARGUMENT;
    }
    return conn->failed ? RT_CONN_E_IO : 0;
}

int rt_conn_handle(const RtConn *conn)
{
    return ((conn != NULL) && !conn->failed) ? conn->line.ops->handle(conn->line.line) : -1;
}

void rt_conn_status(const RtConn *conn, RtConnStatus *status)
{
    if (status == NULL)
    {
        return;
    }
    memset(status, 0, sizeof *status);
    if (conn == NULL)
    {
        return;
    }
    status->open = !conn->failed;
    status->sent = conn->sent;
    status->received = conn->received;
    memcpy(status->text, conn->text, sizeof status->text);
}

void rt_conn_close(RtConn *conn)
{
    if (conn == NULL)
    {
        return;
    }
    conn->line.ops->close(conn->line.line);
    free(conn);
}
