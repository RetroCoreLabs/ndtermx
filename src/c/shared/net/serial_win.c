/*
 * serial_win.c - a serial port (COM1, COM2 ...) as a byte line, Windows.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * As win32.c of the TIKI-100 emulator: CreateFile, a DCB with SetCommState (binary, DTR and RTS
 * on, no flow control), ReadFile and WriteFile. Two things differ from it on purpose:
 *   - OPEN_EXISTING, not OPEN_ALWAYS: a mistyped port name must give an error, not make a file.
 *   - COMMTIMEOUTS so that ReadFile never waits: ReadIntervalTimeout MAXDWORD with both total
 *     read timeouts 0 makes it give at once what has come (Microsoft's documentation of
 *     COMMTIMEOUTS; not taken from TIKI-100, which asked ClearCommError how much had come).
 * The name is opened as \\.\COM3: Microsoft's documentation says that form is needed for COM10
 * and above and works for all. Not compiled on Linux; the GitHub build on Windows does.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "conn_internal.h"
#include "line_win.h"

#define BREAK_MS 250 /* the shortest break of POSIX tcsendbreak with 0, as serial_posix.c */

typedef struct
{
    HANDLE port;
} SerialLine;

static int serial_read(void *line, uint8_t *data, size_t cap)
{
    DWORD got = 0;
    const DWORD room = (cap > 0xFFFFFFFFu) ? 0xFFFFFFFFu : (DWORD)cap;

    if (!ReadFile(((SerialLine *)line)->port, data, room, &got, NULL))
    {
        return RT_CONN_E_IO;
    }
    return (int)got; /* 0: nothing has come; a serial line has no end */
}

static int serial_write(void *line, const uint8_t *data, size_t length)
{
    size_t done = 0u;

    while (done < length)
    {
        DWORD put = 0;
        const size_t left = length - done;
        const DWORD part = (left > 0xFFFFFFFFu) ? 0xFFFFFFFFu : (DWORD)left;

        /* WriteFile gives up after the write timeout of COMMTIMEOUTS: then less went out. */
        if (!WriteFile(((SerialLine *)line)->port, &data[done], part, &put, NULL) || (put == 0u))
        {
            return RT_CONN_E_IO;
        }
        done += put;
    }
    return 0;
}

static int serial_break(void *line)
{
    const HANDLE port = ((SerialLine *)line)->port;

    if (!SetCommBreak(port))
    {
        return RT_CONN_E_IO;
    }
    Sleep(BREAK_MS);
    return ClearCommBreak(port) ? 0 : RT_CONN_E_IO;
}

/* A HANDLE is no file descriptor for poll: the program waits with a time limit instead. */
static int serial_handle(const void *line)
{
    (void)line;
    return -1;
}

static void serial_close(void *line)
{
    SerialLine *serial = line;

    (void)CloseHandle(serial->port); /* nothing can be done about a failed close */
    free(serial);
}

static const RtLineOps k_serial_ops = {serial_read,   serial_write, serial_break,
                                       serial_handle, serial_close, NULL};

/* Speed and frame, and timeouts that make a read give what there is. */
static bool set_port(HANDLE port, const RtConnAddress *address)
{
    DCB dcb;
    COMMTIMEOUTS timeouts = {.ReadIntervalTimeout = MAXDWORD,
                             .ReadTotalTimeoutMultiplier = 0,
                             .ReadTotalTimeoutConstant = 0,
                             .WriteTotalTimeoutMultiplier = 0,
                             .WriteTotalTimeoutConstant = RT_WIN_WRITE_WAIT_MS};

    memset(&dcb, 0, sizeof dcb);
    dcb.DCBlength = sizeof dcb;
    if (!GetCommState(port, &dcb))
    {
        return false;
    }
    dcb.BaudRate = (DWORD)address->baud;
    dcb.ByteSize = (BYTE)address->data_bits;
    dcb.Parity = (address->parity == 'E')   ? EVENPARITY
                 : (address->parity == 'O') ? ODDPARITY
                                            : NOPARITY;
    dcb.fParity = (address->parity != 'N') ? TRUE : FALSE;
    dcb.StopBits = (address->stop_bits == 2) ? TWOSTOPBITS : ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fDsrSensitivity = FALSE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    dcb.fOutX = FALSE;
    dcb.fInX = FALSE;
    dcb.fNull = FALSE;
    dcb.fAbortOnError = FALSE;
    return SetCommState(port, &dcb) && SetCommTimeouts(port, &timeouts);
}

int rt_serial_open(const RtConnAddress *address, RtLine *line, char *error, size_t cap)
{
    char path[RT_CONN_HOST_MAX + 8u];
    char what[RT_CONN_TEXT_MAX + 1u];
    const bool plain = (strncmp(address->host, "\\\\.\\", 4u) != 0);

    (void)snprintf(path, sizeof path, "%s%s", plain ? "\\\\.\\" : "", address->host);
    (void)snprintf(what, sizeof what, "open %.120s", address->host);
    const HANDLE port =
        CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);

    if (port == INVALID_HANDLE_VALUE)
    {
        rt_win_error(error, cap, what, GetLastError());
        return RT_CONN_E_IO;
    }
    SerialLine *serial = malloc(sizeof *serial);

    if ((serial == NULL) || !set_port(port, address))
    {
        rt_win_error(error, cap, what,
                     (serial == NULL) ? (unsigned long)ERROR_OUTOFMEMORY : GetLastError());
        free(serial);
        (void)CloseHandle(port);
        return RT_CONN_E_IO;
    }
    serial->port = port;
    line->ops = &k_serial_ops;
    line->line = serial;
    return 0;
}
