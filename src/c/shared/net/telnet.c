/*
 * telnet.c - the telnet protocol of a terminal, RFC 854, 857, 858, 1073, 1091 and 1143.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "rtnet/rt_telnet.h"

#include <string.h>

/* Commands, RFC 854. */
#define IAC  255u
#define DONT 254u
#define DO   253u
#define WONT 252u
#define WILL 251u
#define SB   250u
#define BRK  243u
#define SE   240u

/* Options. */
#define OPT_ECHO  1u  /* RFC 857 */
#define OPT_SGA   3u  /* RFC 858 */
#define OPT_TYPE  24u /* RFC 1091 */
#define OPT_NAWS  31u /* RFC 1073 */
#define TYPE_IS   0u
#define TYPE_SEND 1u

#define SIZE_MAX_VALUE 65535

/* Where the parser is. */
enum
{
    IN_DATA,    /* plain bytes */
    IN_COMMAND, /* IAC was read */
    IN_OPTION,  /* IAC WILL, WONT, DO or DONT was read */
    IN_SUB,     /* IAC SB was read; the option comes next */
    IN_SUB_DATA,
    IN_SUB_IAC /* IAC inside a subnegotiation */
};

static void send_bytes(RtTelnet *telnet, const uint8_t *data, size_t length)
{
    if (telnet->send != NULL)
    {
        telnet->send(telnet->ctx, data, length);
    }
}

static void send_command(RtTelnet *telnet, uint8_t command, uint8_t option)
{
    const uint8_t bytes[3] = {IAC, command, option};

    send_bytes(telnet, bytes, sizeof bytes);
}

/* A value of the size as NAWS wants it: high byte first, and FF doubled (RFC 1073). */
static size_t put_size(uint8_t *out, uint16_t value)
{
    const uint8_t bytes[2] = {(uint8_t)(value >> 8u), (uint8_t)(value & 0xFFu)};
    size_t length = 0u;

    for (size_t i = 0u; i < sizeof bytes; i++)
    {
        out[length] = bytes[i];
        length++;
        if (bytes[i] == IAC)
        {
            out[length] = IAC;
            length++;
        }
    }
    return length;
}

static void send_size(RtTelnet *telnet)
{
    uint8_t bytes[3 + 8 + 2] = {IAC, SB, OPT_NAWS};
    size_t length = 3u;

    length += put_size(&bytes[length], telnet->cols);
    length += put_size(&bytes[length], telnet->rows);
    bytes[length] = IAC;
    bytes[length + 1u] = SE;
    send_bytes(telnet, bytes, length + 2u);
}

static void send_type(RtTelnet *telnet)
{
    uint8_t bytes[4u + RT_TELNET_TYPE_MAX + 2u] = {IAC, SB, OPT_TYPE, TYPE_IS};
    const size_t name = strlen(telnet->terminal_type);

    memcpy(&bytes[4], telnet->terminal_type, name);
    bytes[4u + name] = IAC;
    bytes[5u + name] = SE;
    send_bytes(telnet, bytes, 6u + name);
}

/* The flag of an option that this side agrees to, or NULL. theirs: the host does the option. */
static bool *agreed_flag(RtTelnet *telnet, bool theirs, uint8_t option)
{
    if (theirs)
    {
        return (option == OPT_ECHO)  ? &telnet->host_echoes
               : (option == OPT_SGA) ? &telnet->host_suppresses
                                     : NULL;
    }
    return (option == OPT_TYPE)   ? &telnet->type_agreed
           : (option == OPT_NAWS) ? &telnet->size_agreed
                                  : NULL;
}

/*
 * Answer WILL, WONT, DO or DONT. An answer goes out only when the state of the option changes,
 * or to refuse (RFC 1143): answering a request for what already is would make two ends answer
 * each other without end.
 */
static void negotiate(RtTelnet *telnet, uint8_t command, uint8_t option)
{
    const bool theirs = (command == WILL) || (command == WONT);
    const bool wanted = (command == WILL) || (command == DO);
    bool *flag = agreed_flag(telnet, theirs, option);

    if (flag == NULL)
    {
        if (wanted)
        {
            send_command(telnet, theirs ? DONT : WONT, option);
        }
        return;
    }
    if (*flag == wanted)
    {
        return;
    }
    *flag = wanted;
    if (wanted)
    {
        send_command(telnet, theirs ? DO : WILL, option);
    }
    else
    {
        send_command(telnet, theirs ? DONT : WONT, option);
    }
    if (wanted && (option == OPT_NAWS))
    {
        send_size(telnet); /* RFC 1073: agree first, then the size */
    }
}

static void end_sub(RtTelnet *telnet)
{
    if ((telnet->sub_option == OPT_TYPE) && telnet->sub_has_first &&
        (telnet->sub_first == TYPE_SEND) && telnet->type_agreed)
    {
        send_type(telnet);
    }
}

/* Take one byte; returns true when it is data. */
static bool take(RtTelnet *telnet, uint8_t byte)
{
    switch (telnet->state)
    {
    case IN_DATA:
        if (byte != IAC)
        {
            return true;
        }
        telnet->state = IN_COMMAND;
        break;
    case IN_COMMAND:
        telnet->state = IN_DATA;
        if (byte == IAC)
        {
            return true; /* IAC IAC is the data byte FF */
        }
        if ((byte >= WILL) && (byte <= DONT))
        {
            telnet->command = byte;
            telnet->state = IN_OPTION;
        }
        else if (byte == SB)
        {
            telnet->state = IN_SUB;
        }
        break; /* NOP, GA and the other commands of two bytes need no answer */
    case IN_OPTION:
        telnet->state = IN_DATA;
        negotiate(telnet, telnet->command, byte);
        break;
    case IN_SUB:
        telnet->sub_option = byte;
        telnet->sub_has_first = false;
        telnet->state = IN_SUB_DATA;
        break;
    case IN_SUB_DATA:
        if (byte == IAC)
        {
            telnet->state = IN_SUB_IAC;
        }
        else if (!telnet->sub_has_first)
        {
            telnet->sub_first = byte;
            telnet->sub_has_first = true;
        }
        break;
    case IN_SUB_IAC:
        /* IAC IAC is a byte FF of the subnegotiation; anything else ends it, SE as it should. */
        telnet->state = (byte == IAC) ? IN_SUB_DATA : IN_DATA;
        if (byte == SE)
        {
            end_sub(telnet);
        }
        break;
    default:
        telnet->state = IN_DATA;
        break;
    }
    return false;
}

static bool is_size(int value)
{
    return (value >= 1) && (value <= SIZE_MAX_VALUE);
}

int rt_telnet_init(RtTelnet *telnet, const char *terminal_type, int cols, int rows,
                   RtTelnetSend send, void *ctx)
{
    if ((telnet == NULL) || (terminal_type == NULL) || !is_size(cols) || !is_size(rows))
    {
        return -1;
    }
    const size_t name = strlen(terminal_type);

    if ((name == 0u) || (name > RT_TELNET_TYPE_MAX))
    {
        return -1;
    }
    memset(telnet, 0, sizeof *telnet);
    memcpy(telnet->terminal_type, terminal_type, name);
    telnet->cols = (uint16_t)cols;
    telnet->rows = (uint16_t)rows;
    telnet->send = send;
    telnet->ctx = ctx;
    telnet->state = IN_DATA;
    return 0;
}

int rt_telnet_receive(RtTelnet *telnet, const uint8_t *in, size_t length, uint8_t *data, size_t cap)
{
    int count = 0;

    if ((telnet == NULL) || (in == NULL) || (data == NULL) || (cap < length))
    {
        return -1;
    }
    for (size_t i = 0u; i < length; i++)
    {
        const uint8_t byte = in[i]; /* read before data[count] is written: in may be data */

        if (take(telnet, byte))
        {
            data[count] = byte;
            count++;
        }
    }
    return count;
}

size_t rt_telnet_escape(const uint8_t *in, size_t length, size_t *used, uint8_t *out, size_t cap)
{
    size_t written = 0u;
    size_t taken = 0u;

    if (used == NULL)
    {
        return 0u;
    }
    *used = 0u;
    if ((in == NULL) || (out == NULL))
    {
        return 0u;
    }
    while (taken < length)
    {
        const size_t need = (in[taken] == IAC) ? 2u : 1u;

        if ((written + need) > cap)
        {
            break;
        }
        out[written] = in[taken];
        out[written + need - 1u] = in[taken];
        written += need;
        taken++;
    }
    *used = taken;
    return written;
}

int rt_telnet_break(RtTelnet *telnet)
{
    static const uint8_t k_break[2] = {IAC, BRK};

    if (telnet == NULL)
    {
        return -1;
    }
    send_bytes(telnet, k_break, sizeof k_break);
    return 0;
}

int rt_telnet_resize(RtTelnet *telnet, int cols, int rows)
{
    if ((telnet == NULL) || !is_size(cols) || !is_size(rows))
    {
        return -1;
    }
    telnet->cols = (uint16_t)cols;
    telnet->rows = (uint16_t)rows;
    if (telnet->size_agreed)
    {
        send_size(telnet);
    }
    return 0;
}
