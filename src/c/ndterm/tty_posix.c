/*
 * tty_posix.c - the window of ndterm on Linux and macOS: termios, poll and SIGWINCH.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "tty.h"

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

/* Second screen, keypad keys as xterm sends them without modes (DECCKM off), and on leaving:
 * pen, cursor shape and cursor back, first screen. */
#define ENTER_TEXT "\x1b[?1049h\x1b[?1l"
#define LEAVE_TEXT "\x1b[0m\x1b[0 q\x1b[?25h\x1b[?1049l"

static struct termios s_saved;
static bool s_started;
static volatile sig_atomic_t s_resized;

static void on_resize(int signal_number)
{
    (void)signal_number;
    s_resized = 1;
}

/* A signal that ends the program: put the window back first, then end as the signal would. */
static void on_end(int signal_number)
{
    /* Only functions that are safe in a signal handler: write and tcsetattr. */
    /* Nothing can be done in a signal handler if this fails; the result is kept in a variable
       because glibc marks write warn_unused_result, which a (void) cast does not quiet. */
    const ssize_t put = write(STDOUT_FILENO, LEAVE_TEXT, sizeof LEAVE_TEXT - 1u);

    (void)put;
    (void)tcsetattr(STDIN_FILENO, TCSAFLUSH, &s_saved);
    (void)signal(signal_number, SIG_DFL);
    (void)raise(signal_number);
}

int tty_start(void)
{
    struct termios raw;
    struct sigaction action;

    if (!isatty(STDIN_FILENO) || (tcgetattr(STDIN_FILENO, &s_saved) != 0))
    {
        return -1;
    }
    raw = s_saved;
    cfmakeraw(&raw);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) != 0)
    {
        return -1;
    }
    s_started = true;
    memset(&action, 0, sizeof action);
    action.sa_handler = on_resize;
    (void)sigaction(SIGWINCH, &action, NULL);
    action.sa_handler = on_end;
    (void)sigaction(SIGTERM, &action, NULL);
    (void)sigaction(SIGHUP, &action, NULL);
    (void)signal(SIGPIPE, SIG_IGN); /* a lost line is an error of write, not the end */
    return tty_write(ENTER_TEXT, sizeof ENTER_TEXT - 1u);
}

void tty_stop(void)
{
    if (!s_started)
    {
        return;
    }
    (void)tty_write(LEAVE_TEXT, sizeof LEAVE_TEXT - 1u); /* nothing to do if this fails */
    (void)tcsetattr(STDIN_FILENO, TCSAFLUSH, &s_saved);
    s_started = false;
}

void tty_size(int *rows, int *cols)
{
    struct winsize size;
    const bool known =
        (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0) && (size.ws_row > 0) && (size.ws_col > 0);

    *rows = known ? size.ws_row : 25;
    *cols = known ? size.ws_col : 80;
}

bool tty_resized(void)
{
    const bool resized = (s_resized != 0);

    s_resized = 0;
    return resized;
}

int tty_write(const char *data, size_t length)
{
    size_t done = 0u;

    while (done < length)
    {
        const ssize_t put = write(STDOUT_FILENO, &data[done], length - done);

        if ((put < 0) && (errno != EINTR) && (errno != EAGAIN))
        {
            return -1;
        }
        done += (put > 0) ? (size_t)put : 0u;
    }
    return 0;
}

int tty_read(uint8_t *data, size_t cap)
{
    const ssize_t got = read(STDIN_FILENO, data, cap);

    if (got > 0)
    {
        return (int)got;
    }
    /* With VMIN 0 an empty read is "nothing typed"; a closed window gives an error. */
    return ((got == 0) || (errno == EINTR) || (errno == EAGAIN)) ? 0 : -1;
}

uint64_t tty_now_ms(void)
{
    struct timespec now = {0};

    (void)clock_gettime(CLOCK_MONOTONIC, &now); /* POSIX; cannot fail with this clock */
    return ((uint64_t)now.tv_sec * 1000u) + ((uint64_t)now.tv_nsec / 1000000u);
}

void tty_wait(int other, int timeout_ms)
{
    struct pollfd wait[2] = {{.fd = STDIN_FILENO, .events = POLLIN},
                             {.fd = other, .events = POLLIN}};

    (void)poll(wait, (other >= 0) ? 2u : 1u, timeout_ms); /* a signal also ends the wait */
}
