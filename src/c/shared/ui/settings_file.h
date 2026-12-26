/*
 * settings_file.h - the settings file on disk: where it is, reading it, writing it. The text in
 * the file is that of settings_parse and settings_write (settings.h). Uses the files and the
 * environment variables of the operating system; the RP2350pc build leaves this out.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef SETTINGS_FILE_H
#define SETTINGS_FILE_H

#include <stddef.h>

#include "settings.h"

/**
 * @brief Read the settings file. A file that does not exist leaves the settings as they are;
 *        a line that can not be read is skipped and named in error.
 * @param settings Changed by the lines of the file.
 * @param path     The file.
 * @param error    Gets the first line that could not be read; may be NULL.
 * @param cap      Room in error.
 * @return 0, or -1 when a line could not be read, the file is longer than SETTINGS_TEXT_MAX,
 *         or for a NULL pointer.
 */
int settings_load(AppSettings *settings, const char *path, char *error, size_t cap);

/**
 * @brief Write the settings file, and the folder it is in when that is missing.
 * @param settings The settings.
 * @param path     The file.
 * @return 0 or -1.
 */
int settings_save(const AppSettings *settings, const char *path);

/**
 * @brief Where the settings file of a program is: $XDG_CONFIG_HOME/PROGRAM/PROGRAM.ini,
 *        $HOME/.config/PROGRAM/PROGRAM.ini, or on Windows %APPDATA%/PROGRAM/PROGRAM.ini.
 * @param program The program name.
 * @param path    Gets the path.
 * @param cap     Room in path.
 * @return 0, or -1 when no such variable is set or the path does not fit.
 */
int settings_path(const char *program, char *path, size_t cap);

#endif
