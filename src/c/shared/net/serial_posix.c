/*
 * serial_posix.c - a serial port as a byte line, POSIX termios.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The port is set raw: no echo, no line editing, no translation of CR and LF, no flow control.
 * The modem lines are not looked at (CLOCAL), so a cable with three wires works.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>

#include "conn_internal.h"
#include "line_posix.h"

typedef struct
{
    int fd;
} SerialLine;

static int serial_read(void *line, uint8_t *data, size_t cap)
{
    return rt_fd_read(((SerialLine *)line)->fd, data, cap);
}

static int serial_write(void *line, const uint8_t *data, size_t length)
{
    return rt_fd_write(((SerialLine *)line)->fd, data, length, false);
}

/* A break of the default length, 0.25 to 0.5 seconds (POSIX tcsendbreak with 0). */
static int serial_break(void *line)
{
    return (tcsendbreak(((SerialLine *)line)->fd, 0) == 0) ? 0 : RT_CONN_E_IO;
}

static int serial_handle(const void *line)
{
    return ((const SerialLine *)line)->fd;
}

static void serial_close(void *line)
{
    SerialLine *serial = line;

    (void)close(serial->fd); /* nothing can be done about a failed close */
    free(serial);
}

static const RtLineOps k_serial_ops = {serial_read,   serial_write, serial_break,
                                       serial_handle, serial_close, NULL};

/* The speed constant of a number of bits per second; false when the system has none. */
static bool speed_of(int baud, speed_t *speed)
{
    // clang-format off
    static const struct
    {
        int baud;
        speed_t speed;
    } k_speeds[] = {
        {50, B50},       {75, B75},       {110, B110},     {134, B134},     {150, B150},
        {200, B200},     {300, B300},     {600, B600},     {1200, B1200},   {1800, B1800},
        {2400, B2400},   {4800, B4800},   {9600, B9600},   {19200, B19200}, {38400, B38400},
        {57600, B57600}, {115200, B115200}, {230400, B230400},
    };
    // clang-format on

    for (size_t i = 0u; i < (sizeof k_speeds / sizeof k_speeds[0]); i++)
    {
        if (k_speeds[i].baud == baud)
        {
            *speed = k_speeds[i].speed;
            return true;
        }
    }
    return false;
}

/* Set speed and frame; returns false with errno set. */
static bool set_port(int fd, const RtConnAddress *address, speed_t speed)
{
    static const tcflag_t k_sizes[4] = {CS5, CS6, CS7, CS8};
    struct termios port;

    if (tcgetattr(fd, &port) != 0)
    {
        return false;
    }
    cfmakeraw(&port);
    port.c_cflag &= ~(tcflag_t)(CSIZE | PARENB | PARODD | CSTOPB | CRTSCTS);
    port.c_cflag |= k_sizes[address->data_bits - 5] | (tcflag_t)(CLOCAL | CREAD);
    if (address->parity != 'N')
    {
        port.c_cflag |= (address->parity == 'O') ? (tcflag_t)(PARENB | PARODD) : (tcflag_t)PARENB;
    }
    if (address->stop_bits == 2)
    {
        port.c_cflag |= (tcflag_t)CSTOPB;
    }
    /* VMIN 1 on a descriptor that does not wait: a read without data gives "try again". With
       VMIN 0 it gives 0, which could not be told from the end of the line. */
    port.c_cc[VMIN] = 1;
    port.c_cc[VTIME] = 0;
    return (cfsetispeed(&port, speed) == 0) && (cfsetospeed(&port, speed) == 0) &&
           (tcsetattr(fd, TCSANOW, &port) == 0);
}

int rt_serial_open(const RtConnAddress *address, RtLine *line, char *error, size_t cap)
{
    char what[RT_CONN_TEXT_MAX + 1u];
    speed_t speed = B9600;

    if ((address->data_bits < 5) || (address->data_bits > 8) || !speed_of(address->baud, &speed))
    {
        (void)snprintf(error, cap, "%d bits per second with %d data bits is not known here",
                       address->baud, address->data_bits);
        return RT_CONN_E_ADDRESS;
    }
    (void)snprintf(what, sizeof what, "open %.120s", address->host);
    const int fd = open(address->host, O_RDWR | O_NOCTTY | O_NONBLOCK);
    SerialLine *serial = (fd >= 0) ? malloc(sizeof *serial) : NULL;

    if ((serial == NULL) || !set_port(fd, address, speed))
    {
        rt_fd_error(error, cap, what, ((fd >= 0) && (serial == NULL)) ? ENOMEM : errno);
        free(serial);
        if (fd >= 0)
        {
            (void)close(fd);
        }
        return RT_CONN_E_IO;
    }
    serial->fd = fd;
    line->ops = &k_serial_ops;
    line->line = serial;
    return 0;
}
