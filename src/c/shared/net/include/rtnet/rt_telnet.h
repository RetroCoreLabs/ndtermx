/*
 * rt_telnet.h - the telnet protocol of a terminal: options answered, data and commands parted.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * No operating system, no memory allocation and no socket: bytes from the host go in, the data
 * among them comes out, and what must be answered is given to a function of the caller. One
 * RtTelnet belongs to one connection and is used by one thread.
 *
 * What is agreed to, the same four options as TelnetConnection.cs of the C# emulator:
 *
 *   the host may   ECHO (RFC 857) and SUPPRESS-GO-AHEAD (RFC 858)
 *   the terminal   names its TERMINAL-TYPE (RFC 1091) and tells its window size, NAWS (RFC 1073)
 *
 * Every other option is refused. Different from the C# emulator, on purpose:
 *
 *   - A command that is cut in two by the network is put together again. The C# code takes the
 *     first half as data.
 *   - The terminal type is sent when the host asks for it (SB TERMINAL-TYPE SEND), as RFC 1091
 *     says. The C# code sends it at once after WILL, and does not answer SEND.
 *   - An option that is already agreed is not answered again, and a WONT or DONT for an agreed
 *     option is answered (RFC 854, RFC 1143), so two ends can not answer each other for ever.
 *
 * Data to the host is sent as it is, with FF doubled (rt_telnet_escape); CR is not followed by
 * NUL, as in the C# emulator.
 */
#ifndef RT_TELNET_H
#define RT_TELNET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** Longest terminal type name, without the NUL; RFC 1091 allows 40 characters. */
#define RT_TELNET_TYPE_MAX 40u

/**
 * @brief Gets the bytes that must go to the host: answers to options, the break, the size.
 * @param ctx    The caller's value from rt_telnet_init.
 * @param data   Bytes, already in telnet form.
 * @param length How many.
 */
typedef void (*RtTelnetSend)(void *ctx, const uint8_t *data, size_t length);

/** One telnet connection. The caller owns the memory; rt_telnet_init sets all of it. */
typedef struct
{
    RtTelnetSend send;                           /**< where answers go */
    void *ctx;                                   /**< given to send */
    char terminal_type[RT_TELNET_TYPE_MAX + 1u]; /**< for example "TDV2200" */
    uint16_t cols;                               /**< window size told to the host */
    uint16_t rows;
    bool host_echoes;     /**< the host said WILL ECHO and got DO */
    bool host_suppresses; /**< the same for SUPPRESS-GO-AHEAD */
    bool type_agreed;     /**< the host said DO TERMINAL-TYPE and got WILL */
    bool size_agreed;     /**< the same for NAWS; the size is then sent on each change */
    uint8_t state;        /**< where the parser is in a command */
    uint8_t command;      /**< WILL, WONT, DO or DONT that waits for its option */
    uint8_t sub_option;   /**< option of the subnegotiation that is being read */
    uint8_t sub_first;    /**< its first byte, for example SEND */
    bool sub_has_first;   /**< sub_first is set */
} RtTelnet;

/**
 * @brief Start a connection: nothing is agreed, the parser is in data.
 * @param telnet        The connection.
 * @param terminal_type Name sent to the host, at most RT_TELNET_TYPE_MAX characters of ASCII.
 * @param cols          Columns of the window, 1 to 65535.
 * @param rows          Rows of the window, 1 to 65535.
 * @param send          Gets the bytes for the host; called from inside the other functions.
 * @param ctx           Given to send.
 * @return 0, or -1 for a NULL pointer, a name that is empty or too long, or a size out of range.
 */
int rt_telnet_init(RtTelnet *telnet, const char *terminal_type, int cols, int rows,
                   RtTelnetSend send, void *ctx);

/**
 * @brief Take bytes from the host: answer its options and give back the data among them.
 * @param telnet The connection.
 * @param in     Bytes from the host.
 * @param length How many.
 * @param data   Gets the data bytes; it may be the same memory as in.
 * @param cap    Room in data; at least length, since the data is never longer than the input.
 * @return Number of data bytes, 0 or more; -1 for a NULL pointer or too little room, and then
 *         nothing was taken.
 */
int rt_telnet_receive(RtTelnet *telnet, const uint8_t *in, size_t length, uint8_t *data,
                      size_t cap);

/**
 * @brief Put data for the host in telnet form: a byte FF is sent twice.
 * @param in     Data.
 * @param length How many bytes.
 * @param used   Set to the number of bytes of in that were taken; less than length when out is
 *               full.
 * @param out    Gets the bytes to send.
 * @param cap    Room in out; twice length is always enough.
 * @return Number of bytes written to out; 0 with *used 0 for a NULL pointer.
 */
size_t rt_telnet_escape(const uint8_t *in, size_t length, size_t *used, uint8_t *out, size_t cap);

/**
 * @brief Send the break of the terminal's BREAK key: IAC BRK (RFC 854).
 * @param telnet The connection.
 * @return 0, or -1 for a NULL pointer.
 */
int rt_telnet_break(RtTelnet *telnet);

/**
 * @brief Tell a new window size. It is sent now when the host has agreed to NAWS, and
 *        otherwise kept until the host agrees.
 * @param telnet The connection.
 * @param cols   Columns, 1 to 65535.
 * @param rows   Rows, 1 to 65535.
 * @return 0, or -1 for a NULL pointer or a size out of range.
 */
int rt_telnet_resize(RtTelnet *telnet, int cols, int rows);

#endif
