/*
 * rt_conn.h - one connection of a terminal program to a host: telnet or a serial port.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The same few calls for every kind of connection, so that a program reads and writes bytes
 * without knowing what carries them. Reading never waits: a program with a window or a keyboard
 * asks, gets what has come, and goes on. rt_conn_handle gives what the operating system can
 * wait on, for a program that wants to sleep until bytes come.
 *
 * One RtConn is used by one thread. The memory of a connection is allocated in rt_conn_open and
 * freed in rt_conn_close. Nothing is printed: a failure is a negative RT_CONN_E_ value, and
 * rt_conn_open also gives a line of text for the user.
 *
 * An address as text, read by rt_conn_parse. The kind (telnet, SSH, serial) is given by the
 * caller, from --telnet, --ssh or --serial of the command line:
 *
 *   host                     host:2323                   [::1]:2323
 *   user@host                user@host:2222              (SSH)
 *   /dev/ttyS3               /dev/ttyUSB0,9600           /dev/ttyS3,9600,7E1   (serial)
 *
 * The forms telnet://host:port, ssh://user@host:port and serial:DEVICE are also read, so that a
 * typed one works, but programs show the forms above (rt_conn_describe).
 *
 * Without a port telnet has 23 and SSH 22; a serial port without a speed has 9600 and 8N1.
 */
#ifndef RT_CONN_H
#define RT_CONN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RT_CONN_HOST_MAX 255u /**< longest host name or device path, without the NUL */
#define RT_CONN_USER_MAX 63u  /**< longest user name, without the NUL */
#define RT_CONN_TEXT_MAX 159u /**< longest line of text for the user, without the NUL */

/** Failures. */
enum
{
    RT_CONN_E_ARGUMENT = -1,   /**< NULL pointer or a value outside its range */
    RT_CONN_E_ADDRESS = -2,    /**< the address text can not be read */
    RT_CONN_E_CLOSED = -3,     /**< the host has closed the connection */
    RT_CONN_E_IO = -4,         /**< the operating system gave an error; the connection is lost */
    RT_CONN_E_UNSUPPORTED = -5 /**< this kind of connection is not built in */
};

/** What carries the bytes. */
typedef enum
{
    RT_CONN_TELNET,
    RT_CONN_SERIAL,
    RT_CONN_SSH,
    RT_CONN_EXEC /**< a program of this machine on a pseudo terminal; host is its command line,
                      empty for the user's shell ($SHELL); Linux, macOS and the BSDs */
} RtConnKind;

/** Where to connect to. */
typedef struct
{
    RtConnKind kind;
    char host[RT_CONN_HOST_MAX + 1u]; /**< host name or address; the device of a serial port;
                                           the command line of RT_CONN_EXEC */
    char user[RT_CONN_USER_MAX + 1u]; /**< SSH: user name, or empty */
    int port;                         /**< TCP port, 1 to 65535 */
    int baud;                         /**< serial port: bits per second */
    int data_bits;                    /**< serial port: 5 to 8 */
    char parity;                      /**< serial port: 'N', 'E' or 'O' */
    int stop_bits;                    /**< serial port: 1 or 2 */
    bool given;                       /**< the text had a port, or a speed for a serial port */
} RtConnAddress;

/** What a connection asks the user while it is made (SSH). */
typedef enum
{
    RT_CONN_ASK_HOSTKEY, /**< text: the host and its key; answer "yes" to trust and keep it */
    RT_CONN_ASK_PASSWORD /**< text: "Password for user@host"; answer: the password */
} RtConnAsk;

/**
 * Ask the user and wait for the answer. Called inside rt_conn_open, on its thread.
 * @return 0 with the answer in answer (with a NUL), or -1 when the user gave none.
 */
typedef int (*RtConnAskFn)(void *ctx, RtConnAsk kind, const char *text, char *answer, size_t cap);

/** What the host is told about the terminal, and how to ask the user. */
typedef struct
{
    const char *terminal_type; /**< telnet and SSH: for example "TDV2200" or "VT100" */
    int cols;                  /**< window size told to the host */
    int rows;
    int timeout_ms;  /**< longest wait for the host to answer the connect; 0: 10 seconds */
    RtConnAskFn ask; /**< NULL: nothing is asked; an unknown host key or a password fails */
    void *ask_ctx;   /**< given to ask */
} RtConnOptions;

/** How a connection is doing, for a status line. */
typedef struct
{
    bool open;                        /**< false after the host closed it or an error */
    uint64_t sent;                    /**< bytes of data sent to the host */
    uint64_t received;                /**< bytes of data received from the host */
    char text[RT_CONN_TEXT_MAX + 1u]; /**< for example "telnet localhost:2323" */
} RtConnStatus;

/** An open connection. */
typedef struct RtConn RtConn;

/**
 * @brief Read an address from text.
 * @param text    The text, in one of the forms at the top of this file.
 * @param kind    The kind of a text that does not name one ("host:port", or a device path).
 * @param address Set, with the defaults filled in.
 * @return 0, RT_CONN_E_ARGUMENT, or RT_CONN_E_ADDRESS when the text can not be read; address
 *         is then not to be used.
 */
int rt_conn_parse(const char *text, RtConnKind kind, RtConnAddress *address);

/**
 * @brief Give an address as the words of the command line of ndterm and ndtermx, for a status
 *        line and to be read back: "nd100 2323", "--ssh ronny@nd100 22",
 *        "--serial /dev/ttyS0 9600". A serial port with another frame than 8N1 is
 *        "serial:/dev/ttyS0,9600,7E1", which rt_conn_parse reads.
 * @param address The address.
 * @param text    Gets the text, always ended with NUL.
 * @param cap     Room in text; RT_CONN_TEXT_MAX + 1 is always enough.
 * @return 0, or RT_CONN_E_ARGUMENT.
 */
int rt_conn_describe(const RtConnAddress *address, char *text, size_t cap);

/**
 * @brief Connect. Waits until the host answers or the time is up.
 * @param address Where to.
 * @param options What the host is told about the terminal.
 * @param error   Gets a line of text for the user when NULL is returned; may be NULL.
 * @param cap     Room in error.
 * @return The connection, or NULL.
 */
RtConn *rt_conn_open(const RtConnAddress *address, const RtConnOptions *options, char *error,
                     size_t cap);

/**
 * @brief Take the data that has come from the host. Never waits.
 * @param conn The connection.
 * @param data Gets the bytes.
 * @param cap  Room in data.
 * @return Number of bytes; 0 when nothing has come; RT_CONN_E_CLOSED, RT_CONN_E_IO or
 *         RT_CONN_E_ARGUMENT.
 */
int rt_conn_read(RtConn *conn, uint8_t *data, size_t cap);

/**
 * @brief Send data to the host. Waits, at most a few seconds, until all of it is taken.
 * @param conn   The connection.
 * @param data   Bytes.
 * @param length How many.
 * @return 0, RT_CONN_E_IO or RT_CONN_E_ARGUMENT.
 */
int rt_conn_write(RtConn *conn, const uint8_t *data, size_t length);

/**
 * @brief Send what the BREAK key of the terminal sends: IAC BRK on telnet, a break condition on
 *        a serial port.
 * @param conn The connection.
 * @return 0, RT_CONN_E_IO or RT_CONN_E_ARGUMENT.
 */
int rt_conn_break(RtConn *conn);

/**
 * @brief Tell the host a new window size, where the kind of connection can.
 * @param conn The connection.
 * @param cols Columns.
 * @param rows Rows.
 * @return 0, RT_CONN_E_IO or RT_CONN_E_ARGUMENT.
 */
int rt_conn_resize(RtConn *conn, int cols, int rows);

/**
 * @brief What the operating system can wait on until bytes come: a file descriptor for poll or
 *        select.
 * @param conn The connection.
 * @return The descriptor, or -1.
 */
int rt_conn_handle(const RtConn *conn);

/**
 * @brief How the connection is doing.
 * @param conn   The connection.
 * @param status Set; all zero for a NULL connection.
 */
void rt_conn_status(const RtConn *conn, RtConnStatus *status);

/**
 * @brief Close the connection and free its memory.
 * @param conn The connection, or NULL.
 */
void rt_conn_close(RtConn *conn);

#endif
