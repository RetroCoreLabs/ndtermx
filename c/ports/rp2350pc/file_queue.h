/*
 * file_queue.h - text for files on the USB stick or microSD card, held in PSRAM and written
 * only when the board has nothing else to do.
 *
 * A write to the card kept the main loop for about 37 ms (the log flush, measured 12 December
 * 2026), and bytes from the line were lost meanwhile. Ronny, the same day: "data queued to sd
 * card can be QUEUED to psram and saved when there is nothing to do". So the log and the data
 * log only copy into this queue; file_queue_poll writes it out while the line is quiet.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef FILE_QUEUE_H
#define FILE_QUEUE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * @brief Give the queue its memory (a part of PSRAM). Text added before this is dropped.
 * @param memory The memory; NULL: no queue, every add is dropped.
 * @param size   Its size in bytes.
 */
void file_queue_init(void *memory, size_t size);

/**
 * @brief Queue text to be added to the end of a file.
 * @param name     File name (one of a few fixed names, kept by pointer: a string literal).
 * @param old      Name the file is moved to when it grows over most; NULL: never moved.
 * @param most     Size in bytes over which the file is moved to old.
 * @param data     The bytes.
 * @param length   How many.
 * @return 0, or -1 when they did not fit (they are dropped and counted).
 */
int file_queue_add(const char *name, const char *old, uint32_t most, const void *data,
                   size_t length);

/**
 * @brief Write queued text to the files, only when the line is quiet.
 * @param now_ms     Time in ms.
 * @param line_quiet True when no byte has come on the line for a while and none waits.
 */
void file_queue_poll(uint32_t now_ms, bool line_quiet);

/** @brief Bytes waiting in the queue. */
size_t file_queue_used(void);

/** @brief Bytes dropped because the queue was full. */
uint32_t file_queue_dropped(void);

#endif /* FILE_QUEUE_H */
