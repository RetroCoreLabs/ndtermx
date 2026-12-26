/*
 * debug_log.h - the log of the RP2350pc build: lines with a time, a category and a level, kept in
 * a RAM ring that survives a restart, sent to stdio (UART0, and RTT on the SWD wires) and
 * written to LOG.TXT on a USB stick (usb_storage.c).
 *
 * All of it is in the debug build only: CMake option RP2350PC_DEBUG (make c-rp2350pc
 * RP2350PC_DEBUG=0 for the clean build). With it off LOG() is empty and its arguments are not
 * evaluated, and debug_log.c, usb_storage.c, screenshot.c and FatFs are not built. A compile
 * switch instead of the house rule's runtime switch (c-coding-standard 9.7): Ronny, 7 December
 * 2026, "so we can compile a clean fast version when we are done debugging". Inside the debug
 * build the level of each category is still set at run time (debug_log_set_level).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef DEBUG_LOG_H
#define DEBUG_LOG_H

#include <stdbool.h>
#include <stddef.h>

#ifndef RP2350PC_DEBUG
#error RP2350PC_DEBUG must be 0 or 1 (set by src/c/ndtermx-rp2350pc/CMakeLists.txt)
#endif

/** What a line is about. */
typedef enum
{
    LOG_CAT_MAIN,  /**< start, the status every 2 s */
    LOG_CAT_FAULT, /**< a crash or hang report from before the restart (fault.c) */
    LOG_CAT_USB,   /**< devices that come and go */
    LOG_CAT_LINE,  /**< the serial adapter and the bytes on it */
    LOG_CAT_KEY,   /**< keys pressed */
    LOG_CAT_STORE, /**< the USB stick */
    LOG_CAT_HDMI,  /**< the picture */
    LOG_CAT_COUNT
} LogCategory;

/** How much it matters; a category shows its level and the ones above it. */
typedef enum
{
    LOG_ERROR,
    LOG_WARN,
    LOG_INFO,
    LOG_DEBUG,
    LOG_TRACE
} LogLevel;

#if RP2350PC_DEBUG

/**
 * @brief One line to the log. The arguments are formatted only when the category shows the
 *        level. Call sites give the message only: time, category, level and the line end are
 *        added.
 */
#define LOG(category, level, ...)                                                                  \
    do                                                                                             \
    {                                                                                              \
        if (debug_log_is_enabled((category), (level)))                                             \
        {                                                                                          \
            debug_log_write((category), (level), __VA_ARGS__);                                     \
        }                                                                                          \
    } while (0)

/**
 * @brief Set up the log. A ring from before the restart (same program, same layout) is kept,
 *        so the lines before a crash still reach the stick; otherwise it starts empty.
 *        Call once, after stdio_init_all.
 */
void debug_log_init(void);

/**
 * @brief Does a category show a level now?
 * @param category The category; an unknown one shows nothing.
 * @param level    The level.
 * @return true when a line of that level is written.
 */
bool debug_log_is_enabled(LogCategory category, LogLevel level);

/**
 * @brief Write a line; use LOG(), which tests debug_log_is_enabled first.
 * @param category The category.
 * @param level    The level.
 * @param format   printf format, a literal.
 */
void debug_log_write(LogCategory category, LogLevel level, const char *format, ...)
    __attribute__((format(printf, 3, 4)));

/**
 * @brief The lowest level a category shows; LOG_DEBUG for all at start.
 * @param category The category, or LOG_CAT_COUNT for all of them.
 * @param level    The level.
 */
void debug_log_set_level(LogCategory category, LogLevel level);

/**
 * @brief The level of a category.
 * @param category The category.
 * @return Its level; LOG_ERROR for an unknown category.
 */
LogLevel debug_log_level(LogCategory category);

/**
 * @brief Write the lines not yet on the stick to LOG.TXT, at most twice a second. Call from the
 *        main loop, never from a USB callback (writing to the stick runs USB).
 * @param now_ms Milliseconds since start.
 */
void debug_log_poll(unsigned now_ms);

/**
 * @brief Whether the serial log port (UEXT1) is the log's, fed by debug_log_poll without waiting.
 * @param on true once the main loop runs; false while the terminal's line has the port. Before
 *           the first call the lines go out with printf, which waits, so a crash at the start
 *           leaves them all on the port.
 */
void debug_log_uart(bool on);

/** Called with every log line (text without the line end), for a second place to keep it. */
typedef void (*DebugLogSink)(const char *line, size_t length);

/**
 * @brief Where every log line also goes (usb_log_device_put); NULL for nowhere.
 * @param sink The function.
 */
void debug_log_set_sink(DebugLogSink sink);

#define DEBUG_LOG_RECENT     16  /**< lines kept for the F12 Debug log page */
#define DEBUG_LOG_RECENT_LEN 72u /**< characters of each, the width of the menu box */

/**
 * @brief The last log lines, the oldest first, cut to DEBUG_LOG_RECENT_LEN characters. The
 *        pointers stay good until the next log line.
 * @param lines Gets them.
 * @return How many.
 */
int debug_log_recent(const char *lines[DEBUG_LOG_RECENT]);

/**
 * @brief Bytes dropped because the ring was full before they reached the stick.
 * @return The count since the ring was made.
 */
unsigned debug_log_dropped(void);

#else

#define LOG(category, level, ...)                                                                  \
    do                                                                                             \
    {                                                                                              \
    } while (0)

#endif

#endif
