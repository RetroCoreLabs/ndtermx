/*
 * flash_store.h - a block of text kept in the RP2350pc's flash across power off: the settings
 * of the F12 menu, as the "name = value" text of settings_write (src/c/shared/ui/settings.h). The
 * chip has no EEPROM; the pico-sdk's way is to erase and write flash (hardware_flash) with the
 * other core held off it (pico_flash, flash_safe_execute). Ronny, 7 December 2026: settings in
 * the last flash sectors.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef FLASH_STORE_H
#define FLASH_STORE_H

#include <stdbool.h>
#include <stddef.h>

/** Most bytes of text kept: the 12 KB area less its header. */
#define FLASH_STORE_TEXT_MAX (12u * 1024u - 16u)

/**
 * @brief The kept text.
 * @param text Gets it, ended by a NUL.
 * @param cap  Room in text.
 * @return Its length, 0 when nothing is kept (never written, or the area does not check out),
 *         or -1 when it does not fit cap.
 */
int flash_store_load(char *text, size_t cap);

/**
 * @brief The value of one "name = value" line of the kept text, read in place, with no copy of
 *        the text: for the video mode, which is needed before the clock is set and long before
 *        the settings are read.
 * @param name  The name, as settings_write writes it ("video").
 * @param value Gets the value, ended by a NUL; cut to cap.
 * @param cap   Room in value.
 * @return true when the line is there.
 */
bool flash_store_find(const char *name, char *value, size_t cap);

/**
 * @brief Keep text, in place of what was kept. Core 0 stops for the erase and write (about
 *        50 ms, unmeasured); core 1 and HDMI go on. Nothing is written when the text is the one
 *        already kept.
 * @param text   The text.
 * @param length Its bytes, at most FLASH_STORE_TEXT_MAX.
 * @return 0, or -1 (too long, the program reaches into the area, or the write failed).
 */
int flash_store_save(const char *text, size_t length);

#endif
