/*
 * settings.c - the settings of the programs as text: read from and written to a buffer. No
 * files here, so the RP2350pc build can keep its settings in flash; the file on disk is
 * settings_file.c.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "settings.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "saver.h"

#define LINE_MAX_BYTES 256

void settings_defaults(AppSettings *settings)
{
    if (settings == NULL)
    {
        return;
    }
    /* Every field not set below (echo off, no video mode, no hosts) is zero, not what was on
       the stack: test_local_echo found echo on by chance when the struct grew. */
    memset(settings, 0, sizeof *settings);
    settings->model = RT_MODEL_TDV2200;
    settings->language = RT_LANG_USASCII;
    settings->last[0] = '\0';
    settings->host_count = 0;
    settings->statusbar = true;
    settings->mousespeed = SETTINGS_MOUSESPEED_DEFAULT;
    settings->saver = 0; /* random (Ronny, 11 December 2026) */
    settings->saverwait = SETTINGS_SAVERWAIT_DEFAULT;
    rt_keymap_defaults(&settings->keys);
    rt_colours_defaults(&settings->colours);
    (void)snprintf(settings->font, sizeof settings->font, "rom");
}

void settings_next_font(char *font, size_t cap)
{
    if ((font != NULL) && (cap > 0u))
    {
        (void)snprintf(font, cap, "%s", (strcmp(font, "rom") == 0) ? "truetype" : "rom");
    }
}

void settings_keep(const AppSettings *in_use, AppSettings *saved)
{
    if ((in_use == NULL) || (saved == NULL))
    {
        return;
    }
    const RtModel model = saved->model;
    const RtLanguage language = saved->language;
    char font[sizeof saved->font];

    /* The font of --font is for this run only, as -m and -l: the menu sets the file's itself. */
    memcpy(font, saved->font, sizeof font);
    *saved = *in_use;
    saved->model = model;
    saved->language = language;
    memcpy(saved->font, font, sizeof font);
}

/* Cut the blanks off both ends of a text, in place. */
static char *trim(char *text)
{
    char *end = text + strlen(text);

    while (isspace((unsigned char)*text))
    {
        text++;
    }
    while ((end > text) && isspace((unsigned char)end[-1]))
    {
        end--;
    }
    *end = '\0';
    return text;
}

/* The word a model is written as in the settings file, the reverse of model_of. */
static const char *model_name(RtModel model)
{
    if (model == RT_MODEL_VT100)
    {
        return "vt100";
    }
    return (model == RT_MODEL_ND1200) ? "nd1200" : "tdv2200";
}

static bool model_of(const char *value, RtModel *model)
{
    if (strcasecmp(value, "vt100") == 0)
    {
        *model = RT_MODEL_VT100;
        return true;
    }
    if (strcasecmp(value, "nd1200") == 0)
    {
        *model = RT_MODEL_ND1200;
        return true;
    }
    *model = RT_MODEL_TDV2200;
    return strcasecmp(value, "tdv2200") == 0;
}

static bool language_of(const char *value, RtLanguage *language)
{
    for (int i = 0; i < (int)RT_LANG_COUNT; i++)
    {
        if (strcasecmp(rt_keys_language_code((RtLanguage)i), value) == 0)
        {
            *language = (RtLanguage)i;
            return true;
        }
    }
    return false;
}

/* Copy a text into a field; false when it is empty or does not fit. */
static bool fill(char *field, size_t cap, const char *text)
{
    const int length = snprintf(field, cap, "%s", text);

    return (length > 0) && ((size_t)length < cap);
}

/* "NAME | ADDRESS | MODEL | LANGUAGE" */
static bool take_host(AppSettings *settings, char *value)
{
    char *parts[4];
    char *rest = value;

    if (settings->host_count >= SETTINGS_HOSTS_MAX)
    {
        return false;
    }
    for (int i = 0; i < 4; i++)
    {
        char *bar = strchr(rest, '|');

        if ((bar == NULL) != (i == 3))
        {
            return false;
        }
        if (bar != NULL)
        {
            *bar = '\0';
        }
        parts[i] = trim(rest);
        rest = (bar != NULL) ? (bar + 1) : rest;
    }
    SettingsHost *host = &settings->hosts[settings->host_count];

    if (!fill(host->name, sizeof host->name, parts[0]) ||
        !fill(host->address, sizeof host->address, parts[1]) || !model_of(parts[2], &host->model) ||
        !language_of(parts[3], &host->language))
    {
        return false;
    }
    settings->host_count++;
    return true;
}

/* "on" or "off", in any case; false for anything else. */
/* One hex digit, or -1. */
static int hex_digit(char c)
{
    if ((c >= '0') && (c <= '9'))
    {
        return c - '0';
    }
    if ((c >= 'A') && (c <= 'F'))
    {
        return (c - 'A') + 10;
    }
    if ((c >= 'a') && (c <= 'f'))
    {
        return (c - 'a') + 10;
    }
    return -1;
}

/* "push.N = hex pairs": the key number after "push.", then its bytes. */
static bool push_of(AppSettings *settings, const char *number, const char *value)
{
    char *end = NULL;
    const long key = strtol(number, &end, 10);
    uint8_t bytes[RT_PUSH_MAX];
    size_t length = 0u;

    if ((end == number) || (*end != '\0') || (key < 1L) || (key > (long)RT_PUSH_KEYS))
    {
        return false;
    }
    for (const char *c = value; *c != '\0'; c += 2)
    {
        const int high = hex_digit(c[0]);
        const int low = (high >= 0) ? hex_digit(c[1]) : -1;

        if ((low < 0) || (length >= rt_term_push_capacity((int)key)))
        {
            return false;
        }
        bytes[length++] = (uint8_t)((high << 4u) | low);
    }
    memcpy(settings->push[key - 1], bytes, length);
    settings->push_length[key - 1] = (uint8_t)length;
    return true;
}

static bool on_off_of(const char *value, bool *on)
{
    if (strcasecmp(value, "on") == 0)
    {
        *on = true;
        return true;
    }
    if (strcasecmp(value, "off") == 0)
    {
        *on = false;
        return true;
    }
    return false;
}

/* One line "name = value". Returns false when it can not be read. */
static bool take_line(AppSettings *settings, const char *name, char *value)
{
    if (strcmp(name, "model") == 0)
    {
        return model_of(value, &settings->model);
    }
    if (strcmp(name, "host") == 0)
    {
        return take_host(settings, value);
    }
    if (strcmp(name, "last") == 0)
    {
        const int length = snprintf(settings->last, sizeof settings->last, "%s", value);

        return (length >= 0) && ((size_t)length < sizeof settings->last);
    }
    if (strcmp(name, "font") == 0)
    {
        return fill(settings->font, sizeof settings->font, value);
    }
    if (strcmp(name, "colours") == 0)
    {
        return rt_colours_take(&settings->colours, value) == 0;
    }
    if (strcmp(name, "language") == 0)
    {
        return language_of(value, &settings->language);
    }
    if ((strcmp(name, "saver") == 0) && (strcmp(value, "random") == 0))
    {
        settings->saver = 0;
        return true;
    }
    if (strcmp(name, "saver") == 0)
    {
        char *end = NULL;
        const long kind = strtol(value, &end, 10);

        if ((end != value) && (*end == '\0') && (kind >= 1) && (kind <= SAVER_COUNT))
        {
            settings->saver = (int)kind;
            return true;
        }
        return false;
    }
    if (strcmp(name, "saverwait") == 0)
    {
        static const int k_waits[] = SETTINGS_SAVERWAITS;
        const int wanted = (strcmp(value, "off") == 0) ? 0 : (int)strtol(value, NULL, 10);

        for (int i = 0; i < SETTINGS_SAVERWAIT_COUNT; i++)
        {
            if ((k_waits[i] == wanted) && ((wanted != 0) || (strcmp(value, "off") == 0)))
            {
                settings->saverwait = wanted;
                return true;
            }
        }
        return false;
    }
    if (strcmp(name, "kermitauto") == 0)
    {
        return on_off_of(value, &settings->kermitauto);
    }
    if (strcmp(name, "storage") == 0)
    {
        if ((strcmp(value, "stick") == 0) || (strcmp(value, "card") == 0))
        {
            settings->storage = (value[0] == 'c') ? 1 : 0;
            return true;
        }
        return false;
    }
    if (strcmp(name, "mousespeed") == 0)
    {
        static const int k_speeds[] = SETTINGS_MOUSESPEEDS;
        char *end = NULL;
        const long v = strtol(value, &end, 10);

        for (int i = 0; i < SETTINGS_MOUSESPEED_COUNT; i++)
        {
            if ((end != value) && (*end == '\0') && (v == k_speeds[i]))
            {
                settings->mousespeed = k_speeds[i];
                return true;
            }
        }
        return false;
    }
    if (strcmp(name, "pckeyboard") == 0)
    {
        static const char *const k_names[] = SETTINGS_PCKEYBOARD;

        for (int i = 0; i < SETTINGS_PCKEYBOARDS; i++)
        {
            if (strcmp(value, k_names[i]) == 0)
            {
                settings->pckeyboard = i;
                return true;
            }
        }
        return false;
    }
    if (strcmp(name, "datalog") == 0)
    {
        return on_off_of(value, &settings->datalog);
    }
    if (strcmp(name, "echo") == 0)
    {
        return on_off_of(value, &settings->echo);
    }
    if (strncmp(name, "push.", 5u) == 0)
    {
        return push_of(settings, &name[5], value);
    }
    if (strcmp(name, "enter") == 0)
    {
        static const char *const k_enter[] = {"cr", "lf", "crlf"};

        for (int i = 0; i < 3; i++)
        {
            if (strcmp(value, k_enter[i]) == 0)
            {
                settings->enter = i;
                return true;
            }
        }
        return false;
    }
    if (strcmp(name, "video") == 0)
    {
        return fill(settings->video, sizeof settings->video, value); /* the board checks it */
    }
    if (strcmp(name, "statusbar") == 0)
    {
        return on_off_of(value, &settings->statusbar);
    }
    if (strcmp(name, "whoareyou") == 0)
    {
        return on_off_of(value, &settings->answers_who);
    }
    if (strcmp(name, "xtermtek") == 0)
    {
        return on_off_of(value, &settings->xterm_tek);
    }
    if (strcmp(name, "tekshow") == 0)
    {
        settings->tek_live = (strcmp(value, "live") == 0);
        return settings->tek_live || (strcmp(value, "key") == 0);
    }
    return rt_keymap_take(&settings->keys, name, value) == 0; /* alt.H = G53 */
}

int settings_parse(AppSettings *settings, const char *text, const char *source, char *error,
                   size_t cap)
{
    char line[LINE_MAX_BYTES];
    int result = 0;
    int number = 0;

    if ((settings == NULL) || (text == NULL))
    {
        return -1;
    }
    if (source == NULL)
    {
        source = "settings";
    }
    while (*text != '\0')
    {
        const char *end = strchr(text, '\n');
        const size_t length = (end != NULL) ? (size_t)(end - text) : strlen(text);
        bool readable = length < sizeof line;

        number++;
        if (readable)
        {
            memcpy(line, text, length);
            line[length] = '\0';

            char *equals = strchr(line, '=');
            char *start = trim(line);

            if ((start[0] != '#') && (start[0] != '\0'))
            {
                if (equals != NULL)
                {
                    *equals = '\0';
                }
                readable = (equals != NULL) && take_line(settings, trim(start), trim(equals + 1));
            }
        }
        if (!readable)
        {
            if ((result == 0) && (error != NULL) && (cap > 0u))
            {
                (void)snprintf(error, cap, "%s line %d can not be read", source, number);
            }
            result = -1;
        }
        text += length;
        if (*text == '\n')
        {
            text++;
        }
    }
    return result;
}

/* Add formatted text at the end of a buffer; false when it does not fit (the buffer then holds
 * what fitted, still ended by a NUL). */
static bool add_text(char *buffer, size_t cap, size_t *used, const char *format, ...)
{
    va_list args;

    if (*used >= cap)
    {
        return false;
    }
    va_start(args, format);
    const int length = vsnprintf(&buffer[*used], cap - *used, format, args);
    va_end(args);
    if ((length < 0) || ((size_t)length >= (cap - *used)))
    {
        return false;
    }
    *used += (size_t)length;
    return true;
}

int settings_write(const AppSettings *settings, char *buffer, size_t cap)
{
    size_t used = 0u;
    bool ok = true;
    char colours[40];

    if ((settings == NULL) || (buffer == NULL) || (cap == 0u))
    {
        return -1;
    }
    buffer[0] = '\0';
    ok = ok && add_text(buffer, cap, &used, "# Settings of the terminal; written by its F12 menu.\n");
    ok = ok && add_text(buffer, cap, &used, "model = %s\n",
                        model_name(settings->model));
    ok = ok && add_text(buffer, cap, &used, "language = %s\n",
                        rt_keys_language_code(settings->language));
    ok = ok && add_text(buffer, cap, &used, "font = %s\n", settings->font);
    if (ok && (rt_colours_text(&settings->colours, colours, sizeof colours) > 0u))
    {
        ok = add_text(buffer, cap, &used, "colours = %s\n", colours);
    }
    if (ok && (settings->last[0] != '\0'))
    {
        ok = add_text(buffer, cap, &used, "last = %s\n", settings->last);
    }
    if (ok && !settings->statusbar)
    {
        ok = add_text(buffer, cap, &used, "statusbar = off\n"); /* on is the default */
    }
    if (ok && settings->answers_who)
    {
        ok = add_text(buffer, cap, &used, "whoareyou = on\n"); /* off is the default */
    }
    if (ok && settings->xterm_tek)
    {
        ok = add_text(buffer, cap, &used, "xtermtek = on\n"); /* off is the default */
    }
    if (ok && settings->tek_live)
    {
        ok = add_text(buffer, cap, &used, "tekshow = live\n"); /* key is the default */
    }
    if (ok && (settings->enter == 1))
    {
        ok = add_text(buffer, cap, &used, "enter = lf\n"); /* cr is the default */
    }
    if (ok && (settings->enter == 2))
    {
        ok = add_text(buffer, cap, &used, "enter = crlf\n");
    }
    for (int k = 0; ok && (k < (int)RT_PUSH_KEYS); k++)
    {
        if (settings->push_length[k] > 0u)
        {
            ok = add_text(buffer, cap, &used, "push.%d = ", k + 1);
            for (unsigned b = 0u; ok && (b < settings->push_length[k]); b++)
            {
                ok = add_text(buffer, cap, &used, "%02X", (unsigned)settings->push[k][b]);
            }
            ok = ok && add_text(buffer, cap, &used, "\n");
        }
    }
    if (ok && (settings->pckeyboard > 0) && (settings->pckeyboard < SETTINGS_PCKEYBOARDS))
    {
        static const char *const k_names[] = SETTINGS_PCKEYBOARD;

        ok = add_text(buffer, cap, &used, "pckeyboard = %s\n", k_names[settings->pckeyboard]);
    }
    if (ok && (settings->saver != 0))
    {
        ok = add_text(buffer, cap, &used, "saver = %d\n", settings->saver);
    }
    if (ok && (settings->saverwait != SETTINGS_SAVERWAIT_DEFAULT))
    {
        ok = (settings->saverwait == 0)
                 ? add_text(buffer, cap, &used, "saverwait = off\n")
                 : add_text(buffer, cap, &used, "saverwait = %d\n", settings->saverwait);
    }
    if (ok && settings->kermitauto)
    {
        ok = add_text(buffer, cap, &used, "kermitauto = on\n");
    }
    if (ok && (settings->storage == 1))
    {
        ok = add_text(buffer, cap, &used, "storage = card\n");
    }
    if (ok && (settings->mousespeed != SETTINGS_MOUSESPEED_DEFAULT))
    {
        ok = add_text(buffer, cap, &used, "mousespeed = %d\n", settings->mousespeed);
    }
    if (ok && settings->datalog)
    {
        ok = add_text(buffer, cap, &used, "datalog = on\n"); /* off is the default */
    }
    if (ok && settings->echo)
    {
        ok = add_text(buffer, cap, &used, "echo = on\n"); /* off is the default */
    }
    if (ok && (settings->video[0] != '\0'))
    {
        ok = add_text(buffer, cap, &used, "video = %s\n", settings->video);
    }
    for (int i = 0; ok && (i < settings->host_count) && (i < SETTINGS_HOSTS_MAX); i++)
    {
        const SettingsHost *host = &settings->hosts[i];

        ok = add_text(buffer, cap, &used, "host = %s | %s | %s | %s\n", host->name,
                      host->address, model_name(host->model),
                      rt_keys_language_code(host->language));
    }
    for (int i = 0; ok && (i < RT_KEYMAP_SLOTS); i++)
    {
        char line[64];

        if (rt_keymap_line(&settings->keys, i, line, sizeof line) > 0u)
        {
            ok = add_text(buffer, cap, &used, "%s\n", line);
        }
    }
    return ok ? (int)used : -1;
}
