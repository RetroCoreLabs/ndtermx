/*
 * options.c - the command line of ndterm and ndtermx.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "options.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void set_error(char *error, size_t cap, const char *what, const char *word)
{
    if ((error != NULL) && (cap > 0u))
    {
        (void)snprintf(error, cap, "%s: %.80s", what, word);
    }
}

/* The language of a code; RT_LANG_COUNT when there is none. */
static RtLanguage language_of(const char *code)
{
    int language = 0;

    while ((language < (int)RT_LANG_COUNT) &&
           (strcmp(rt_keys_language_code((RtLanguage)language), code) != 0))
    {
        language++;
    }
    return (RtLanguage)language;
}

/* A flag that takes a value: -m, -l, --font, --feed, --plot, --shot and --mcp. -p is kept as text and
 * read with the address. Returns -1 on a bad value. */
static int take_value(AppOptions *options, const char *flag, const char *value, char *error,
                      size_t cap)
{
    if (strcmp(flag, "-p") == 0)
    {
        options->port_text = value;
        return 0;
    }
    if (strcmp(flag, "--baud") == 0)
    {
        char *end = NULL;
        const long baud = strtol(value, &end, 10);

        if ((end == value) || (*end != '\0') || (baud < 50) || (baud > 4000000))
        {
            set_error(error, cap, "--baud takes a line speed 50 to 4000000, not", value);
            return -1;
        }
        options->plot_baud = baud;
        return 0;
    }
    if (strcmp(flag, "--plot") == 0)
    {
        options->plot = value; /* read by app_start */
        return 0;
    }
    if (strcmp(flag, "--feed") == 0)
    {
        options->feed = value; /* read by app_start */
        return 0;
    }
    if (strcmp(flag, "--keylog") == 0)
    {
        options->keylog = value; /* written by ndtermx */
        return 0;
    }
    if (strcmp(flag, "--shot") == 0)
    {
        options->shot = value; /* written by ndtermx */
        return 0;
    }
    if (strcmp(flag, "--font") == 0)
    {
        options->font = value; /* rom, truetype or a path: ndtermx finds out whether it loads */
        return 0;
    }
    if (strcmp(flag, "--mcp") == 0)
    {
        char *rest = NULL;
        const long port = strtol(value, &rest, 10);

        if ((rest == value) || (*rest != '\0') || (port < 1) || (port > 65535))
        {
            set_error(error, cap, "--mcp takes a TCP port 1 to 65535, not", value);
            return -1;
        }
        options->mcp_port = (int)port;
        return 0;
    }
    if (strcmp(flag, "-m") == 0)
    {
        if ((strcmp(value, "tdv2200") != 0) && (strcmp(value, "vt100") != 0))
        {
            set_error(error, cap, "-m takes tdv2200 or vt100, not", value);
            return -1;
        }
        options->model = (strcmp(value, "vt100") == 0) ? RT_MODEL_VT100 : RT_MODEL_TDV2200;
        options->model_given = true;
        return 0;
    }
    options->language = language_of(value);
    options->language_given = true;
    if (options->language == RT_LANG_COUNT)
    {
        set_error(error, cap, "-l takes no dk sv de us fr sds fao en ch fi is, not", value);
        return -1;
    }
    return 0;
}

/* --telnet, --ssh, --serial; false for any other word. */
static bool kind_of(const char *word, RtConnKind *kind)
{
    static const struct
    {
        const char *flag;
        RtConnKind kind;
    } k_kinds[] = {
        {"--telnet", RT_CONN_TELNET}, {"--ssh", RT_CONN_SSH}, {"--serial", RT_CONN_SERIAL}};

    for (size_t i = 0u; i < (sizeof k_kinds / sizeof k_kinds[0]); i++)
    {
        if (strcmp(word, k_kinds[i].flag) == 0)
        {
            *kind = k_kinds[i].kind;
            return true;
        }
    }
    return false;
}

/* The port after the address, or of -p: the TCP port, or the speed of a serial port. The
 * address must not have had one of its own. Returns -1 when it can not be used. */
static int apply_port(AppOptions *options, const char *address, const char *port, char *error,
                      size_t cap)
{
    char *end = NULL;
    const bool serial = (options->address.kind == RT_CONN_SERIAL);
    const long value = strtol(port, &end, 10);

    if ((end == port) || (*end != '\0') || (value < 1) || (value > (serial ? 4000000L : 65535L)))
    {
        set_error(error, cap, serial ? "not a speed" : "not a port", port);
        return -1;
    }
    if (options->address.given)
    {
        set_error(error, cap, "the address has a port already", address);
        return -1;
    }
    if (serial)
    {
        options->address.baud = (int)value;
    }
    else
    {
        options->address.port = (int)value;
    }
    return 0;
}

/* --exec: the words from first on, joined by spaces, as the command line of a local program on a
 * pseudo terminal (rtnet exec_posix.c); no words is the user's shell. */
static int take_exec(int argc, char *const argv[], int first, AppOptions *options, char *error,
                     size_t cap)
{
    char command[RT_CONN_HOST_MAX + 1u] = "";
    size_t used = 0u;

    for (int i = first; i < argc; i++)
    {
        const int wrote = snprintf(&command[used], sizeof command - used, "%s%s",
                                   (used > 0u) ? " " : "", argv[i]);

        if ((wrote < 0) || ((size_t)wrote >= (sizeof command - used)))
        {
            set_error(error, cap, "the command is too long", argv[i]);
            return -1;
        }
        used += (size_t)wrote;
    }
    if (rt_conn_parse(command, RT_CONN_EXEC, &options->address) != 0)
    {
        set_error(error, cap, "the command can not be read", command);
        return -1;
    }
    options->has_address = true;
    return 0;
}

int options_parse(int argc, char *const argv[], AppOptions *options, char *error, size_t cap)
{
    const char *address = NULL;
    const char *port = NULL;
    RtConnKind kind = RT_CONN_TELNET;
    int exec_from = 0; /* after --exec: where its words start */

    if ((argv == NULL) || (options == NULL))
    {
        return -1;
    }
    memset(options, 0, sizeof *options);
    options->model = RT_MODEL_TDV2200;
    options->language = RT_LANG_COUNT; /* not given yet: set by the model below */
    for (int i = 1; i < argc; i++)
    {
        const char *word = argv[i];

        if ((strcmp(word, "-m") == 0) || (strcmp(word, "-l") == 0) || (strcmp(word, "-p") == 0) ||
            (strcmp(word, "--mcp") == 0) || (strcmp(word, "--font") == 0) ||
            (strcmp(word, "--feed") == 0) || (strcmp(word, "--shot") == 0) ||
            (strcmp(word, "--plot") == 0) || (strcmp(word, "--baud") == 0) ||
            (strcmp(word, "--keylog") == 0))
        {
            if ((i + 1) >= argc)
            {
                set_error(error, cap, "a value is missing after", word);
                return -1;
            }
            if (take_value(options, word, argv[i + 1], error, cap) != 0)
            {
                return -1;
            }
            i++;
        }
        else if (strcmp(word, "--exec") == 0)
        {
            exec_from = i + 1; /* the rest of the words are the program; none: the shell */
            break;
        }
        else if ((strcmp(word, "--help") == 0) || (strcmp(word, "-h") == 0))
        {
            options->help = true;
        }
        else if (strcmp(word, "--version") == 0)
        {
            options->version = true;
        }
        else if (kind_of(word, &kind))
        {
            /* the kind is used below, when the address is read */
        }
        else if (word[0] == '-')
        {
            set_error(error, cap, "unknown option", word);
            return -1;
        }
        else if ((address != NULL) && (port == NULL))
        {
            port = word; /* as telnet takes it: host port */
        }
        else if (address != NULL)
        {
            set_error(error, cap, "too many words", word);
            return -1;
        }
        else
        {
            address = word;
        }
    }
    /* Without -l: Norwegian for the TDV 2200, a Norwegian terminal that SINTRAN hosts expect
       AE, OE and AA from; US for the VT100. Ronny's choice, 4 December 2026. */
    if (options->language == RT_LANG_COUNT)
    {
        options->language =
            (options->model == RT_MODEL_VT100) ? RT_LANG_USASCII : RT_LANG_NORWEGIAN;
    }
    if (exec_from > 0)
    {
        if ((address != NULL) || (options->port_text != NULL))
        {
            set_error(error, cap, "--exec takes no address or port before it",
                      (address != NULL) ? address : options->port_text);
            return -1;
        }
        return take_exec(argc, argv, exec_from, options, error, cap);
    }
    if ((port != NULL) && (options->port_text != NULL))
    {
        set_error(error, cap, "a port after the address and with -p", port);
        return -1;
    }
    port = (port != NULL) ? port : options->port_text;
    if (address == NULL)
    {
        if (port != NULL)
        {
            set_error(error, cap, "a port without an address", port);
            return -1;
        }
        return 0;
    }
    if (rt_conn_parse(address, kind, &options->address) != 0)
    {
        set_error(error, cap, "the address can not be read", address);
        return -1;
    }
    if ((port != NULL) && (apply_port(options, address, port, error, cap) != 0))
    {
        return -1;
    }
    options->has_address = true;
    return 0;
}

#define WORDS_MAX      16
#define WORDS_TEXT_MAX 256u

int options_address(const char *words, RtConnAddress *address, char *error, size_t cap)
{
    static char program[] = "program"; /* options_parse takes the words as main gets them */
    char copy[WORDS_TEXT_MAX];
    char *argv[WORDS_MAX];
    AppOptions options;
    int count = 1;

    if ((error != NULL) && (cap > 0u))
    {
        error[0] = '\0';
    }
    if ((words == NULL) || (address == NULL))
    {
        return -1;
    }
    argv[0] = program;
    (void)snprintf(copy, sizeof copy, "%s", words);
    for (char *word = strtok(copy, " "); (word != NULL) && (count < WORDS_MAX);
         word = strtok(NULL, " "))
    {
        argv[count] = word;
        count++;
    }
    if ((options_parse(count, argv, &options, error, cap) != 0) || !options.has_address)
    {
        if ((error != NULL) && (cap > 0u) && (error[0] == '\0'))
        {
            (void)snprintf(error, cap, "no address");
        }
        return -1;
    }
    *address = options.address;
    return 0;
}

const char *options_usage(void)
{
    return "[-m tdv2200|vt100] [-l LANGUAGE] [--telnet|--ssh|--serial] [-p PORT] "
           "[--font rom|truetype|FILE.ttf] [--mcp PORT] [--feed FILE] [--plot FILE.plt [--baud N]] "
           "[--shot FILE.ppm] [--keylog FILE] "
           "[ADDRESS [PORT] | --exec [PROGRAM ARGUMENTS]]";
}

const char *options_terminal_type(RtModel model)
{
    return (model == RT_MODEL_VT100) ? "VT100" : "TDV2200";
}
