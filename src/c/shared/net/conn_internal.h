/*
 * conn_internal.h - a byte line of the operating system, as conn.c sees it.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * conn.c has no code of an operating system. A TCP socket and a serial port each give it the
 * same five functions; the file that is built for the system (tcp_posix.c, serial_posix.c)
 * holds them.
 */
#ifndef CONN_INTERNAL_H
#define CONN_INTERNAL_H

#include "rtnet/rt_conn.h"

/** The functions of one kind of line. Each takes the value that the open function gave. */
typedef struct
{
    /** Bytes that have come: their number, 0 for none now, RT_CONN_E_CLOSED or RT_CONN_E_IO. */
    int (*read)(void *line, uint8_t *data, size_t cap);
    /** Send all bytes, waiting where needed: 0 or RT_CONN_E_IO. */
    int (*write)(void *line, const uint8_t *data, size_t length);
    /** A break condition on the line: 0, RT_CONN_E_IO, or RT_CONN_E_UNSUPPORTED. */
    int (*send_break)(void *line);
    /** The file descriptor to wait on, or -1. */
    int (*handle)(const void *line);
    /** Close the line and free its memory. */
    void (*close)(void *line);
    /** Tell the host a new window size: 0 or RT_CONN_E_IO; NULL for a line that has no way. */
    int (*resize)(void *line, int cols, int rows);
} RtLineOps;

/** An open line. */
typedef struct
{
    const RtLineOps *ops;
    void *line;
} RtLine;

/**
 * @brief Connect a TCP socket.
 * @param host       Host name or address.
 * @param port       Port.
 * @param timeout_ms Longest wait for each address of the host.
 * @param line       Set on success.
 * @param error      Gets a line of text for the user on failure; never NULL.
 * @param cap        Room in error.
 * @return 0 or RT_CONN_E_IO.
 */
int rt_tcp_open(const char *host, int port, int timeout_ms, RtLine *line, char *error, size_t cap);

/**
 * @brief Open a serial port and set its speed and frame.
 * @param address Device in host; baud, data_bits, parity and stop_bits.
 * @param line    Set on success.
 * @param error   Gets a line of text for the user on failure; never NULL.
 * @param cap     Room in error.
 * @return 0, RT_CONN_E_IO, or RT_CONN_E_ADDRESS for a speed the system does not have.
 */
int rt_serial_open(const RtConnAddress *address, RtLine *line, char *error, size_t cap);

/**
 * @brief Start a program on a pseudo terminal: the command line through /bin/sh -c, or the
 *        user's shell ($SHELL, else /bin/sh) when it is empty. exec_posix.c; exec_none.c in a
 *        build without it (Windows, the RP2350pc).
 * @param command The command line, or "" for the shell.
 * @param options Terminal type (TERM of the program) and window size.
 * @param line    Set on success.
 * @param error   Gets a line of text for the user on failure; never NULL.
 * @param cap     Room in error.
 * @return 0, RT_CONN_E_IO, or RT_CONN_E_UNSUPPORTED.
 */
int rt_exec_open(const char *command, const RtConnOptions *options, RtLine *line, char *error,
                 size_t cap);

/**
 * @brief Wait until bytes may have come on a line, at most ms milliseconds: poll on its handle,
 *        or a plain sleep where the line has none (Windows).
 * @param line The line.
 * @param ms   Longest wait.
 */
void rt_line_wait(const RtLine *line, int ms);

/**
 * @brief Make an SSH connection: TCP, the host key against the user's known_hosts, the login
 *        (agent, key files, password) and a shell with a pseudo terminal. ssh.c, built when
 *        RT_SSH is on.
 * @param address Host, port and user.
 * @param options Terminal type, window size, timeout, and how to ask the user.
 * @param line    Set on success.
 * @param error   Gets a line of text for the user on failure; never NULL.
 * @param cap     Room in error.
 * @return 0, RT_CONN_E_IO, or RT_CONN_E_UNSUPPORTED when SSH is not built in.
 */
int rt_ssh_open(const RtConnAddress *address, const RtConnOptions *options, RtLine *line,
                char *error, size_t cap);

#endif
