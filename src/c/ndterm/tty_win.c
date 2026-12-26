/*
 * tty_win.c - the window of ndterm on Windows: the console, as Windows Terminal and the newer
 * conhost show it.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The console is switched to its virtual terminal modes, so that the same ANSI output
 * (ansi_out.c) and the same key decoder (keys_in.c) serve Windows as POSIX:
 *   ENABLE_VIRTUAL_TERMINAL_PROCESSING  the console carries out the ANSI codes written to it
 *   ENABLE_VIRTUAL_TERMINAL_INPUT       keys come as the bytes xterm sends (arrows as CSI A ...)
 *   code page 65001                     text is UTF-8
 * All of this is from Microsoft's documentation of the console ("Console Virtual Terminal
 * Sequences", SetConsoleMode); it is not in the TIKI-100 emulator, which has no console part.
 * Not compiled on Linux; the GitHub build on Windows does.
 */
/* GetTickCount64 is declared for Windows Vista (0600h) and later; older mingw headers default
   below that */
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#include "tty.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdbool.h>

/* Second screen, keypad keys without modes; on leaving: pen, cursor shape, cursor, first screen.
 * The same text as tty_posix.c. */
#define ENTER_TEXT "\x1b[?1049h\x1b[?1l"
#define LEAVE_TEXT "\x1b[0m\x1b[0 q\x1b[?25h\x1b[?1049l"

/* The console has no single wait for its keys and a socket together: the wait is cut short so
 * that bytes from the host are shown within this time. */
#define WAIT_MAX_MS 10

static HANDLE s_in;
static HANDLE s_out;
static DWORD s_saved_in;
static DWORD s_saved_out;
static UINT s_saved_cp;
static bool s_started;
static bool s_resized;
static WCHAR s_high; /* first half of a character above U+FFFF, until the second comes */

/* Put the console back when its window is closed or Ctrl+Break is pressed. */
static BOOL WINAPI on_end(DWORD event)
{
    (void)event;
    tty_stop();
    return FALSE; /* and let Windows end the program as it would */
}

int tty_start(void)
{
    DWORD in_mode = 0;
    DWORD out_mode = 0;

    s_in = GetStdHandle(STD_INPUT_HANDLE);
    s_out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!GetConsoleMode(s_in, &s_saved_in) || !GetConsoleMode(s_out, &s_saved_out))
    {
        return -1; /* not a console */
    }
    s_saved_cp = GetConsoleOutputCP();
    /* No line editing, no echo, Ctrl+C as a key: the raw mode of tty_posix.c. */
    in_mode = ENABLE_VIRTUAL_TERMINAL_INPUT | ENABLE_WINDOW_INPUT;
    out_mode = s_saved_out | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING;
    if (!SetConsoleMode(s_in, in_mode) || !SetConsoleMode(s_out, out_mode))
    {
        (void)SetConsoleMode(s_in, s_saved_in);
        return -1; /* a console too old for virtual terminal sequences */
    }
    (void)SetConsoleOutputCP(CP_UTF8);
    s_started = true;
    (void)SetConsoleCtrlHandler(on_end, TRUE);
    return tty_write(ENTER_TEXT, sizeof ENTER_TEXT - 1u);
}

void tty_stop(void)
{
    if (!s_started)
    {
        return;
    }
    s_started = false;
    (void)tty_write(LEAVE_TEXT, sizeof LEAVE_TEXT - 1u); /* nothing to do if this fails */
    (void)SetConsoleMode(s_in, s_saved_in);
    (void)SetConsoleMode(s_out, s_saved_out);
    (void)SetConsoleOutputCP(s_saved_cp);
}

void tty_size(int *rows, int *cols)
{
    CONSOLE_SCREEN_BUFFER_INFO info;
    const bool known = GetConsoleScreenBufferInfo(s_out, &info) != 0;

    *rows = known ? (info.srWindow.Bottom - info.srWindow.Top + 1) : 25;
    *cols = known ? (info.srWindow.Right - info.srWindow.Left + 1) : 80;
}

bool tty_resized(void)
{
    const bool resized = s_resized;

    s_resized = false;
    return resized;
}

int tty_write(const char *data, size_t length)
{
    size_t done = 0u;

    while (done < length)
    {
        DWORD put = 0;
        const size_t left = length - done;
        const DWORD part = (left > 0x7FFFFFFFu) ? 0x7FFFFFFFu : (DWORD)left;

        if (!WriteFile(s_out, &data[done], part, &put, NULL) || (put == 0u))
        {
            return -1;
        }
        done += put;
    }
    return 0;
}

/* One UTF-16 unit of a key as UTF-8; the halves of a character above U+FFFF are put together.
 * Returns the bytes written, at most 4. */
static size_t put_unit(WCHAR unit, uint8_t *out)
{
    uint32_t c = unit;

    if ((unit >= 0xD800u) && (unit <= 0xDBFFu))
    {
        s_high = unit;
        return 0u;
    }
    if ((unit >= 0xDC00u) && (unit <= 0xDFFFu))
    {
        c = (s_high != 0u) ? (0x10000u + (((uint32_t)s_high - 0xD800u) << 10u) + (unit - 0xDC00u))
                           : 0xFFFDu;
    }
    s_high = 0u;
    if (c < 0x80u)
    {
        out[0] = (uint8_t)c;
        return 1u;
    }
    if (c < 0x800u)
    {
        out[0] = (uint8_t)(0xC0u | (c >> 6u));
        out[1] = (uint8_t)(0x80u | (c & 0x3Fu));
        return 2u;
    }
    if (c < 0x10000u)
    {
        out[0] = (uint8_t)(0xE0u | (c >> 12u));
        out[1] = (uint8_t)(0x80u | ((c >> 6u) & 0x3Fu));
        out[2] = (uint8_t)(0x80u | (c & 0x3Fu));
        return 3u;
    }
    out[0] = (uint8_t)(0xF0u | (c >> 18u));
    out[1] = (uint8_t)(0x80u | ((c >> 12u) & 0x3Fu));
    out[2] = (uint8_t)(0x80u | ((c >> 6u) & 0x3Fu));
    out[3] = (uint8_t)(0x80u | (c & 0x3Fu));
    return 4u;
}

int tty_read(uint8_t *data, size_t cap)
{
    size_t used = 0u;
    DWORD waiting = 0;

    /* Events, not ReadFile: a console has events that carry no bytes (focus, mouse, size), and
       ReadFile would wait for bytes. Each key event is taken only while 4 bytes have room. */
    while (((cap - used) >= 4u) && GetNumberOfConsoleInputEvents(s_in, &waiting) && (waiting > 0u))
    {
        INPUT_RECORD record;
        DWORD got = 0;

        if (!ReadConsoleInputW(s_in, &record, 1, &got))
        {
            return -1;
        }
        if (record.EventType == WINDOW_BUFFER_SIZE_EVENT)
        {
            s_resized = true;
        }
        else if ((record.EventType == KEY_EVENT) && record.Event.KeyEvent.bKeyDown &&
                 (record.Event.KeyEvent.uChar.UnicodeChar != 0u))
        {
            used += put_unit(record.Event.KeyEvent.uChar.UnicodeChar, &data[used]);
        }
        else
        {
            /* key up, a key without a character (SHIFT alone), focus, mouse, menu */
        }
    }
    return (int)used;
}

uint64_t tty_now_ms(void)
{
    return (uint64_t)GetTickCount64(); /* milliseconds since start, only goes forward */
}

void tty_wait(int other, int timeout_ms)
{
    (void)other; /* see WAIT_MAX_MS */
    (void)WaitForSingleObject(s_in, (DWORD)((timeout_ms < WAIT_MAX_MS) ? timeout_ms : WAIT_MAX_MS));
}
