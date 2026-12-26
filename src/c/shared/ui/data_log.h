/*
 * data_log.h - the log of a connection: what was sent (typed keys and the terminal's answers)
 * and what was received, as readable text lines with the time and the direction, for reading
 * and later analysis (Ronny, 10 December 2026: "log the sent and received data"). The program
 * writes the text away (app_host_data_log): a file on the PC, the USB stick on the RP2350pc.
 *
 * A line:  [    12.345] >> ls<0D>        sent
 *          [    12.401] << ls<0D><0A>    received
 * A byte from space to ~ is itself; any other byte, and <, is <XX> in hex. A new line starts
 * when the direction changes, after a received LF, and after DATA_LOG_LINE bytes.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef DATA_LOG_H
#define DATA_LOG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DATA_LOG_TEXT 1024 /**< text held until it is written away (written each second); RAM
                                 of the RP2350pc is short, see app.c app_start */
#define DATA_LOG_LINE 64   /**< bytes on one line at most */

/** Direction of bytes. */
typedef enum
{
    DATA_LOG_SENT = 1,
    DATA_LOG_RECEIVED = 2
} DataLogDir;

/** The text not yet written away, and where the line is. */
typedef struct
{
    char text[DATA_LOG_TEXT];
    size_t used;
    DataLogDir dir;    /**< direction of the open line; 0: no line open */
    int on_line;       /**< bytes on the open line */
    uint64_t now_ms;   /**< time for the next line, set by the program */
    uint32_t dropped;  /**< bytes not logged because the text was full */
} DataLog;

/**
 * @brief Add bytes to the log.
 * @param log    The log.
 * @param dir    Their direction.
 * @param bytes  The bytes.
 * @param length How many.
 */
void data_log_add(DataLog *log, DataLogDir dir, const uint8_t *bytes, size_t length);

/**
 * @brief Add a line of the program's own, as "[time] -- text" (log started, connected ...).
 * @param log  The log.
 * @param text The text.
 */
void data_log_note(DataLog *log, const char *text);

#endif
