/*
 * settings_file.c - the settings file on disk: where it is, reading it and writing it. The text
 * in it is read and made by settings.c; this file only moves it between a buffer and the disk.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "settings_file.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h> /* _mkdir */
#endif

#define FOLDER_MAX_BYTES 512

int settings_load(AppSettings *settings, const char *path, char *error, size_t cap)
{
    char text[SETTINGS_TEXT_MAX + 1u];

    if ((settings == NULL) || (path == NULL))
    {
        return -1;
    }
    FILE *file = fopen(path, "r");

    if (file == NULL)
    {
        return 0; /* no file yet: the settings stay as they are */
    }
    const size_t length = fread(text, 1u, sizeof text, file);
    const bool failed = ferror(file) != 0;

    (void)fclose(file); /* read only: nothing is lost if this fails */
    if (failed || (length > SETTINGS_TEXT_MAX))
    {
        if ((error != NULL) && (cap > 0u))
        {
            (void)snprintf(error, cap, "%s can not be read or is longer than %u bytes", path,
                           (unsigned)SETTINGS_TEXT_MAX);
        }
        return -1;
    }
    text[length] = '\0';
    return settings_parse(settings, text, path, error, cap);
}

/* One folder; Windows has _mkdir without the mode of POSIX mkdir. */
static int make_folder(const char *folder)
{
#ifdef _WIN32
    return _mkdir(folder);
#else
    return mkdir(folder, 0755);
#endif
}

/* Make every folder on the way to a file; those that are there already are left. */
static int make_folder_of(const char *path)
{
    char folder[FOLDER_MAX_BYTES];
    const size_t length = strlen(path);

    if (length >= sizeof folder)
    {
        return -1;
    }
    memcpy(folder, path, length + 1u);
    for (char *slash = strchr(&folder[1], '/'); slash != NULL; slash = strchr(slash + 1, '/'))
    {
        *slash = '\0';
        if ((make_folder(folder) != 0) && (errno != EEXIST))
        {
            return -1;
        }
        *slash = '/';
    }
    return 0;
}

int settings_save(const AppSettings *settings, const char *path)
{
    char text[SETTINGS_TEXT_MAX + 1u];

    if ((settings == NULL) || (path == NULL))
    {
        return -1;
    }
    const int length = settings_write(settings, text, sizeof text);

    if ((length < 0) || (make_folder_of(path) != 0))
    {
        return -1;
    }
    FILE *file = fopen(path, "w");

    if (file == NULL)
    {
        return -1;
    }
    const bool written = fwrite(text, 1u, (size_t)length, file) == (size_t)length;

    return ((fclose(file) == 0) && written) ? 0 : -1;
}

int settings_path(const char *program, char *path, size_t cap)
{
    const char *config = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");
    const char *appdata = getenv("APPDATA"); /* Windows: the roaming settings folder */
    int length = -1;

    if ((program == NULL) || (path == NULL) || (cap == 0u))
    {
        return -1;
    }
    if ((config != NULL) && (config[0] != '\0'))
    {
        length = snprintf(path, cap, "%s/%s/%s.ini", config, program, program);
    }
    else if ((home != NULL) && (home[0] != '\0'))
    {
        length = snprintf(path, cap, "%s/.config/%s/%s.ini", home, program, program);
    }
    else if ((appdata != NULL) && (appdata[0] != '\0'))
    {
        /* Windows takes / in a path as well as \. */
        length = snprintf(path, cap, "%s/%s/%s.ini", appdata, program, program);
    }
    else
    {
        return -1;
    }
    return ((length > 0) && ((size_t)length < cap)) ? 0 : -1;
}
