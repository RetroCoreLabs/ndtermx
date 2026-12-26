/*
 * test_support.h - checks and a terminal with recording callbacks for the test programs.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef TEST_SUPPORT_H
#define TEST_SUPPORT_H

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "retroterm/rt_term.h"

typedef struct
{
    const char *name;
    void (*run)(void);
} TestCase;

/** A terminal and what its callbacks got. It is on the heap: the callbacks hold its address. */
typedef struct
{
    RtTerm *t;
    struct Recorder *recorder;
    char *sent;           /**< bytes sent to the host, as text */
    char *last_unhandled; /**< name of the last sequence not carried out */
    int bells;
    int lines_off;
    int unhandled;
} Fixture;

/** @brief Make a terminal. @param model Model. @param sw Settings or NULL. @return Fixture. */
Fixture open_fixture(RtModel model, const RtSwitches *sw);
/** @brief Free it. @param f Fixture. */
void close_fixture(Fixture *f);
/** @brief Feed text. @param f Fixture. @param text Text ending in NUL. */
void put(Fixture *f, const char *text);
/** @brief Feed bytes. @param f Fixture. @param bytes Bytes. @param length How many. */
void put_bytes(Fixture *f, const char *bytes, size_t length);

/** @brief Run the tests. @param tests Tests. @param count How many. @param filter Part of a name
 *  or NULL. @return 0 when all passed. */
int run_tests(const TestCase *tests, size_t count, const char *filter);

/** @brief Record a check. @param ok Result. @param line Source line. @param text The check. */
void check_true(bool ok, int line, const char *text);
/** @brief Compare numbers. @param got Value. @param want Expected. @param line Source line.
 *  @param text The expression. */
void check_int(long got, long want, int line, const char *text);
/** @brief Compare texts. @param got Value. @param want Expected. @param line Source line. */
void check_str(const char *got, const char *want, int line);
/** @brief Check a cell. @param f Fixture. @param row Row. @param col Column. @param cp Character.
 *  @param attrs Attributes. @param line Source line. */
void check_cell(const Fixture *f, int row, int col, long cp, long attrs, int line);
/** @brief Check a row's text without the spaces at its end. @param f Fixture. @param row Row.
 *  @param want Text. @param line Source line. */
void check_row(const Fixture *f, int row, const char *want, int line);
/** @brief Check the cursor. @param f Fixture. @param row Row. @param col Column.
 *  @param line Source line. */
void check_cursor(const Fixture *f, int row, int col, int line);

#define CHECK(expr)                        check_true((expr), __LINE__, #expr)
#define CHECK_INT(got, want)               check_int((long)(got), (long)(want), __LINE__, #got)
#define CHECK_STR(got, want)               check_str((got), (want), __LINE__)
#define CHECK_CELL(f, row, col, cp, attrs) check_cell((f), (row), (col), (cp), (attrs), __LINE__)
#define CHECK_ROW(f, row, want)            check_row((f), (row), (want), __LINE__)
#define CHECK_CURSOR(f, row, col)          check_cursor((f), (row), (col), __LINE__)

#endif
