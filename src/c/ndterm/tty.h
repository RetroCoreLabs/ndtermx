/*
 * tty.h - the window of the operating system that ndterm runs in.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * tty_posix.c holds these for Linux, macOS and the BSDs; tty_win.c for the Windows console.
 */
#ifndef TTY_H
#define TTY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * @brief Set the window raw (no echo, no line editing, no signals of Ctrl+C), switch to its
 *        second screen and make sure it is put back when the program ends, also by a signal.
 * @return 0, or -1 when standard input is not a terminal window.
 */
int tty_start(void);

/**
 * @brief Put the window back as it was: first screen, cursor on, modes of before.
 */
void tty_stop(void);

/**
 * @brief The size of the window.
 * @param rows Set; 25 when it can not be read.
 * @param cols Set; 80 when it can not be read.
 */
void tty_size(int *rows, int *cols);

/**
 * @brief Tell if the window changed size since the last call.
 * @return true once after each change.
 */
bool tty_resized(void);

/**
 * @brief Write all bytes to the window.
 * @param data   Bytes.
 * @param length How many.
 * @return 0 or -1.
 */
int tty_write(const char *data, size_t length);

/**
 * @brief Read what was typed. Never waits.
 * @param data Gets the bytes.
 * @param cap  Room in data.
 * @return Number of bytes, 0 for none, -1 when the window is gone.
 */
int tty_read(uint8_t *data, size_t cap);

/**
 * @brief A clock in milliseconds that only goes forward, for the tx and rx lamps.
 * @return Milliseconds from a start that is not said.
 */
uint64_t tty_now_ms(void);

/**
 * @brief Wait until something was typed, bytes came on a descriptor, or the time is up.
 * @param other      A descriptor to wait on too, or -1.
 * @param timeout_ms Longest wait.
 */
void tty_wait(int other, int timeout_ms);

#endif
