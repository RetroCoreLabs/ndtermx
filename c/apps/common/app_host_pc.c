/*
 * app_host_pc.c - app_host.h for the PC programs ndterm and ndtermx: the settings file on disk
 * (settings_file.c), --feed from a file and the MCP server over TCP (mcp.c).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "app_host.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>

#include <dirent.h>
#include <sys/stat.h>

#include "mcp.h"
#include "settings_file.h"

/* The folder of the OPCOM tool's file list, ending with a separator; "" is the folder the
   program was started in. */
static char s_folder[APP_PATH_MAX];

#define FILES_MAX 128 /* entries of a folder listed; more are left out */
#define FILE_NAME_MAX 64

static char s_names[FILES_MAX][FILE_NAME_MAX];
static const char *s_name_list[FILES_MAX];
static char s_lines[FILES_MAX][FILE_NAME_MAX + 16];
static const char *s_line_list[FILES_MAX];
static bool s_folders[FILES_MAX];

/* One entry of the list: the name, and "NAME   size" or "NAME/" as the board shows them. */
static int add_entry(int count, const char *name, bool folder, long size)
{
    if ((count >= FILES_MAX) || (strlen(name) >= FILE_NAME_MAX))
    {
        return count;
    }
    (void)snprintf(s_names[count], sizeof s_names[count], "%s", name);
    if (folder)
    {
        (void)snprintf(s_lines[count], sizeof s_lines[count], "%s/", name);
    }
    else
    {
        (void)snprintf(s_lines[count], sizeof s_lines[count], "%-40s %8ld", name, size);
    }
    s_name_list[count] = s_names[count];
    s_line_list[count] = s_lines[count];
    s_folders[count] = folder;
    return count + 1;
}

void app_host_file_list(App *app)
{
    DIR *dir = NULL;
    int count = 0;

    if (app == NULL)
    {
        return;
    }
    dir = opendir((s_folder[0] != '\0') ? s_folder : ".");
    count = add_entry(count, "..", true, 0);
    if (dir != NULL)
    {
        const struct dirent *entry = readdir(dir);

        while (entry != NULL)
        {
            char path[APP_PATH_MAX + 256u]; /* d_name is at most 255 bytes (NAME_MAX) */
            struct stat info;
            const int n = snprintf(path, sizeof path, "%s%s", s_folder, entry->d_name);

            if ((n > 0) && ((size_t)n < sizeof path) && (entry->d_name[0] != '.') &&
                (stat(path, &info) == 0))
            {
                count = add_entry(count, entry->d_name, S_ISDIR(info.st_mode),
                                  (long)info.st_size);
            }
            entry = readdir(dir);
        }
        (void)closedir(dir);
    }
    app->menu.file_names = s_name_list;
    app->menu.file_lines = s_line_list;
    app->menu.file_folder = s_folders;
    app->menu.file_count = count;
    (void)snprintf(app->menu.file_drive, sizeof app->menu.file_drive, "Files in %.30s",
                   (s_folder[0] != '\0') ? s_folder : "./");
}

/* Read the picked file into the tool's buffer; a file bigger than it is refused. */
static void pick_file(App *app, const char *name)
{
    char path[APP_PATH_MAX + FILE_NAME_MAX];
    size_t cap = 0u;
    uint8_t *const buffer = opcom_tool_buffer(&cap);
    long length = -1;
    FILE *file = NULL;

    (void)snprintf(path, sizeof path, "%s%s", s_folder, name);
    file = fopen(path, "rb");
    if (file != NULL)
    {
        const size_t got = fread(buffer, 1u, cap, file);
        const bool more = (fgetc(file) != EOF);

        length = more ? -1 : (long)got;
        (void)fclose(file);
    }
    app_opcom_file(app, name, length);
}

void app_host_file_action(App *app)
{
    const Menu *const m = (app != NULL) ? &app->menu : NULL;

    if ((m == NULL) || (m->file_names != s_name_list) || (m->slot < 0) ||
        (m->slot >= m->file_count))
    {
        return;
    }
    if (m->key == MENU_FILE_ENTER)
    {
        const size_t length = strlen(s_folder);

        (void)snprintf(&s_folder[length], sizeof s_folder - length, "%s/", s_names[m->slot]);
        app->menu.selected = 0;
        app_host_file_list(app);
    }
    else if (m->key == MENU_FILE_PICK)
    {
        pick_file(app, s_names[m->slot]);
    }
    else
    {
        /* the other Files keys are the board's (rename, delete, plot ...) */
    }
}

/* ndterm and ndtermx keep one settings file, so a host saved in one shows in the other (Ronny,
 * 6 December 2026). Before that each had its own, named after the program. */
#define SHARED_SETTINGS "ndterm"
#define OLD_SETTINGS    "ndtermx"

/* true when a file can be opened for reading. */
static bool file_exists(const char *path)
{
    FILE *file = fopen(path, "rb");

    if (file == NULL)
    {
        return false;
    }
    (void)fclose(file); /* opened only to look */
    return true;
}

void app_host_settings_load(App *app, AppSettings *settings, char *error, size_t cap)
{
    char old[APP_PATH_MAX];

    if (settings_path(SHARED_SETTINGS, app->settings_file, sizeof app->settings_file) != 0)
    {
        app->settings_file[0] = '\0'; /* no home folder: the settings are not kept */
        return;
    }
    /* No shared file yet: the settings of ndtermx's own file, if any, are taken; the next save
       writes them to the shared file. */
    const bool use_old = !file_exists(app->settings_file) &&
                         (settings_path(OLD_SETTINGS, old, sizeof old) == 0) && file_exists(old);

    /* bad lines left out */
    (void)settings_load(settings, use_old ? old : app->settings_file, error, cap);
}

int app_host_file_save(App *app, const char *name, const uint8_t *data, size_t length)
{
    char path[APP_PATH_MAX];
    FILE *file = NULL;
    size_t written = 0u;

    if ((app == NULL) || (name == NULL) || ((data == NULL) && (length > 0u)))
    {
        return -1;
    }
    (void)snprintf(path, sizeof path, "%s%s", s_folder, name);
    file = fopen(path, "wb");
    if (file == NULL)
    {
        return -1;
    }
    written = fwrite(data, 1u, length, file);
    if ((fclose(file) != 0) || (written != length))
    {
        return -1;
    }
    return 0;
}

void app_host_clock(const App *app, char *out, size_t cap)
{
    const time_t now = time(NULL);
    /* localtime, not localtime_r: Windows has no localtime_r, and one thread calls this */
    const struct tm *const local = localtime(&now);

    (void)app;
    if ((out == NULL) || (cap == 0u))
    {
        return;
    }
    if (local == NULL)
    {
        out[0] = '\0';
        return;
    }
    (void)snprintf(out, cap, "%02d:%02d:%02d", local->tm_hour, local->tm_min, local->tm_sec);
}

void app_host_line_name(const char *host, char *out, size_t cap)
{
    if ((out == NULL) || (cap == 0u))
    {
        return;
    }
    (void)snprintf(out, cap, "%s", (host != NULL) ? host : ""); /* the device as it is */
}

int app_host_settings_save(App *app, const AppSettings *settings)
{
    if (app->settings_file[0] == '\0')
    {
        return 0; /* not kept in this run, as app_host_settings_load found */
    }
    return settings_save(settings, app->settings_file);
}

int app_host_data_log(App *app, const char *text, size_t length)
{
    char path[APP_PATH_MAX + 16];
    const size_t base = strlen(app->settings_file);

    /* ndterm.ini -> ndterm-data.log, in the same folder */
    if ((base < 4u) || (strcmp(&app->settings_file[base - 4u], ".ini") != 0))
    {
        return -1; /* settings not kept in this run: no folder for the log either */
    }
    (void)snprintf(path, sizeof path, "%.*s-data.log", (int)(base - 4u), app->settings_file);
    FILE *const file = fopen(path, "ab");

    if (file == NULL)
    {
        return -1;
    }
    const bool written = fwrite(text, 1u, length, file) == length;

    return ((fclose(file) == 0) && written) ? 0 : -1;
}

int app_host_opcom_log(App *app, const char *text, size_t length)
{
    char path[APP_PATH_MAX + 16]; /* the folder and the name */
    FILE *file = NULL;

    if ((app == NULL) || ((text == NULL) && (length > 0u)))
    {
        return -1;
    }
    /* the folder of the file list, where F on the Log page saves OPCOM.LOG too */
    (void)snprintf(path, sizeof path, "%s%s", s_folder, OPCOM_TOOL_LOG_FILE);
    file = fopen(path, "ab");
    if (file == NULL)
    {
        return -1;
    }
    const bool written = fwrite(text, 1u, length, file) == length;

    return ((fclose(file) == 0) && written) ? 0 : -1;
}

int app_host_feed(App *app, const char *path, char *error, size_t cap)
{
    uint8_t buf[4096];
    size_t got = 0u;
    FILE *file = fopen(path, "rb");

    if (file == NULL)
    {
        (void)snprintf(error, cap, "--feed: %s can not be read", path);
        return -1;
    }
    do
    {
        got = fread(buf, 1u, sizeof buf, file);
        rt_term_feed(app->session.term, buf, got);
    } while (got == sizeof buf);
    const bool failed = (ferror(file) != 0);

    (void)fclose(file); /* read only: nothing is lost if this fails */
    if (failed)
    {
        (void)snprintf(error, cap, "--feed: reading %s failed", path);
        return -1;
    }
    return 0;
}

int app_host_start(App *app, const AppOptions *options, char *error, size_t cap)
{
    if (options->mcp_port == 0)
    {
        return 0;
    }
    app->mcp = malloc(sizeof *app->mcp);
    if (app->mcp == NULL)
    {
        (void)snprintf(error, cap, "out of memory");
        return -1;
    }
    if (mcp_open(app->mcp, options->mcp_port, error, cap) != 0)
    {
        free(app->mcp);
        app->mcp = NULL;
        return -1;
    }
    return 0;
}

void app_host_poll(App *app, uint64_t now_ms)
{
    mcp_poll(app->mcp, app, now_ms); /* NULL: no server, nothing to do */
}

int app_host_mcp_port(const App *app)
{
    return (app->mcp != NULL) ? app->mcp->port : 0;
}

void app_host_stop(App *app)
{
    mcp_close(app->mcp);
    free(app->mcp);
    app->mcp = NULL;
}
