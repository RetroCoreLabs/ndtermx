/*
 * test_keys_csharp.c - the keyboard tables against what the C# emulator answers.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * keys-csharp.txt is written by the tool CParityCases (--keys) of the RetroTerm repository. Each
 * of its lines is one question and the answer of the C# code; the line kinds are described in
 * KeyTables.cs of that tool. This program asks the C library the same question, writes its own
 * line the same way, and compares the two texts.
 *
 * known-differences-keys-csharp.txt names the lines that differ, each with the reason. A line
 * is named by its kind and what it asks, joined with colons: "seq:G53", "label:E12:de",
 * "vt:112:1:0". A line that is named there must differ; a line that is not must be equal.
 *
 * Not in the file, and so not compared here: what the C# TDV keyboard sends for a PC key. That
 * answer depends on the key bindings in the settings of the user who runs the tool. test_keys.c
 * holds those answers, written by hand from TDV2200KeyboardMapper.MapKey.
 */
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "retroterm/rt_keys.h"

#define LINE_MAX_TEXT 512u
#define WORDS_MAX     20
#define KNOWN_MAX     400
#define ID_MAX        64u
#define COMBINATIONS  16  /* seq: bit 0 SHIFT, bit 1 CTRL, bit 2 pad function, bit 3 extended */
#define FLAGS_OF_CS   31u
#define KEYS_ONLY_IN_C 7  /* column 50, A50 to G50 */ /* the five flags that TDVKeyFlags of the C# code has */

/* The words of one line of the file; they point into a copy of the line. */
typedef struct
{
    char *word[WORDS_MAX];
    int count;
} Words;

static char s_known[KNOWN_MAX][ID_MAX];
static bool s_known_used[KNOWN_MAX];
static int s_known_count;

/* Append to a line of LINE_MAX_TEXT bytes; a line that would be too long ends the program. */
static void append(char *line, const char *format, ...) __attribute__((format(printf, 2, 3)));

static void append(char *line, const char *format, ...)
{
    const size_t used = strlen(line);
    va_list args;
    int written;

    va_start(args, format);
    written = vsnprintf(&line[used], LINE_MAX_TEXT - used, format, args);
    va_end(args);
    if ((written < 0) || ((size_t)written >= (LINE_MAX_TEXT - used)))
    {
        printf("line too long\n");
        exit(2);
    }
}

/* Append bytes as hex, or "-" for none, with a space in front. */
static void append_hex(char *line, const uint8_t *data, int length)
{
    append(line, " ");
    if (length <= 0)
    {
        append(line, "-");
    }
    for (int i = 0; i < length; i++)
    {
        append(line, "%02x", data[i]);
    }
}

/* Append a text as hex; NULL and the empty text are "-". */
static void append_text(char *line, const char *text)
{
    append_hex(line, (const uint8_t *)text, (text != NULL) ? (int)strlen(text) : 0);
}

/* The text that hex stands for; false when it is not hex or does not fit. */
static bool text_of_hex(const char *hex, char *text, size_t cap)
{
    size_t length = 0u;
    unsigned byte = 0u;

    for (; sscanf(hex, "%2x", &byte) == 1; hex += 2)
    {
        if ((length + 1u) >= cap)
        {
            return false;
        }
        text[length] = (char)byte;
        length++;
    }
    text[length] = '\0';
    return *hex == '\0';
}

/* The number a word of the file holds; -1 when the word is not a number from 0 to 9999. */
static int number_of(const char *word)
{
    char *end = NULL;
    const long value = strtol(word, &end, 10);

    return ((end != word) && (*end == '\0') && (value >= 0) && (value <= 9999)) ? (int)value : -1;
}

/* The grid of a key, or "-" when the library gave no key. */
static const char *grid_of(int key)
{
    const RtKeyInfo *info = rt_keys_info(key);

    return (info != NULL) ? info->grid : "-";
}

/* key GRID VK COLOUR FLAGS NAME */
static void answer_key(const Words *w, char *line)
{
    const RtKeyInfo *info = rt_keys_info(rt_keys_find_grid(w->word[1]));

    append(line, "key %s", w->word[1]);
    if (info == NULL)
    {
        append(line, " no such key");
        return;
    }
    append(line, " %u %d %u", (unsigned)info->host, (int)info->color,
           (unsigned)info->flags & FLAGS_OF_CS);
    append_text(line, info->name);
}

/* seq GRID C0 ... C15 */
static void answer_seq(const Words *w, char *line)
{
    const int key = rt_keys_find_grid(w->word[1]);
    uint8_t out[RT_KEYS_MAX];

    append(line, "seq %s", w->word[1]);
    for (unsigned bits = 0u; bits < (unsigned)COMBINATIONS; bits++)
    {
        const RtKeyModes modes = {.extended = (bits & 8u) != 0u,
                                  .app_keypad = (bits & 4u) != 0u,
                                  .language = RT_LANG_NORWEGIAN};

        /* With CTRL the answer belongs to src/shared/spec/tdv2200/keys.json, measured on the real
           firmware and checked by test_tdv_spec.c; the C# answer was not measured, so it is not
           compared: its word is written back unchanged. */
        if ((bits & 2u) != 0u)
        {
            append(line, " %s", w->word[2u + bits]);
            continue;
        }
        /* An RT_KEYS_E_ value is "the key sends no fixed code here", as null in the C# code. */
        append_hex(line, out, rt_keys_tdv_code(key, bits & 3u, &modes, out, sizeof out));
    }
}

/* vk CODE GRID */
static void answer_vk(const Words *w, char *line)
{
    append(line, "vk %s %s", w->word[1], grid_of(rt_keys_find_host(number_of(w->word[1]))));
}

/* alt CODE GRID GRID */
static void answer_alt(const Words *w, char *line)
{
    const int host = number_of(w->word[1]);

    append(line, "alt %s %s %s", w->word[1], grid_of(rt_keys_find_alt(host, false)),
           grid_of(rt_keys_find_alt(host, true)));
}

/* name NAME GRID */
static void answer_name(const Words *w, char *line)
{
    char name[ID_MAX];

    append(line, "name %s ", w->word[1]);
    if (!text_of_hex(w->word[1], name, sizeof name))
    {
        append(line, "bad name");
        return;
    }
    append(line, "%s", grid_of(rt_keys_find_name(name)));
}

/* The language of a two or three letter code, or RT_LANG_COUNT. */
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

/* label GRID LANGUAGE PRIMARY SHIFTED ALTERNATIVE */
static void answer_label(const Words *w, char *line)
{
    RtKeyLabel label = {NULL, NULL, NULL};

    append(line, "label %s %s", w->word[1], w->word[2]);
    /* Without a label the three texts stay NULL, which is written as "- - -". */
    (void)rt_keys_label(rt_keys_find_grid(w->word[1]), language_of(w->word[2]), &label);
    append_text(line, label.primary);
    append_text(line, label.shifted);
    append_text(line, label.alternative);
}

/* vt CODE MODIFIERS MODES BYTES */
static void answer_vt(const Words *w, char *line)
{
    const RtKeyModes modes = {.app_cursor = number_of(w->word[3]) != 0,
                              .language = RT_LANG_USASCII};
    uint8_t out[RT_KEYS_MAX];

    append(line, "vt %s %s %s", w->word[1], w->word[2], w->word[3]);
    append_hex(line, out,
               rt_keys_vt100_host(number_of(w->word[1]), (unsigned)number_of(w->word[2]), &modes,
                                  out, sizeof out));
}

/* One kind of line: its first word, how many words name the question, and who answers. */
typedef struct
{
    const char *kind;
    int words;    /* at least this many words on the line */
    int id_words; /* the first words, after the kind, that name the line */
    void (*answer)(const Words *w, char *line);
} Kind;

static const Kind k_kinds[] = {
    {"key", 6, 1, answer_key},   {"seq", 2 + COMBINATIONS, 1, answer_seq},
    {"vk", 3, 1, answer_vk},     {"alt", 4, 1, answer_alt},
    {"name", 3, 1, answer_name}, {"label", 6, 2, answer_label},
    {"vt", 5, 3, answer_vt},
};

static const Kind *kind_of(const Words *w)
{
    for (size_t i = 0u; i < (sizeof k_kinds / sizeof k_kinds[0]); i++)
    {
        if ((w->count >= k_kinds[i].words) && (strcmp(w->word[0], k_kinds[i].kind) == 0))
        {
            return &k_kinds[i];
        }
    }
    return NULL;
}

static void split(char *text, Words *w)
{
    w->count = 0;
    for (char *word = strtok(text, " \n"); (word != NULL) && (w->count < WORDS_MAX);
         word = strtok(NULL, " \n"))
    {
        w->word[w->count] = word;
        w->count++;
    }
}

static int load_known(const char *path)
{
    FILE *file = fopen(path, "r");
    char line[LINE_MAX_TEXT];

    if (file == NULL)
    {
        return -1;
    }
    while ((s_known_count < KNOWN_MAX) && (fgets(line, sizeof line, file) != NULL))
    {
        if ((line[0] != '#') && (sscanf(line, "%63s", s_known[s_known_count]) == 1))
        {
            s_known_count++;
        }
    }
    return fclose(file);
}

/* Tell if a line is named as a difference, and remember that the name was used. */
static bool is_known(const char *id)
{
    for (int i = 0; i < s_known_count; i++)
    {
        if (strcmp(s_known[i], id) == 0)
        {
            s_known_used[i] = true;
            return true;
        }
    }
    return false;
}

/* Compare one line of the file with the library; returns 1 when the result is not as listed. */
static int check_line(const char *theirs, int *differ)
{
    char copy[LINE_MAX_TEXT];
    char ours[LINE_MAX_TEXT] = "";
    char id[LINE_MAX_TEXT] = "";
    Words w;

    (void)snprintf(copy, sizeof copy, "%s", theirs);
    split(copy, &w);
    const Kind *kind = (w.count > 0) ? kind_of(&w) : NULL;

    if (kind == NULL)
    {
        printf("FAILED line not understood: %s\n", theirs);
        return 1;
    }
    kind->answer(&w, ours);
    append(id, "%s", kind->kind);
    for (int i = 1; i <= kind->id_words; i++)
    {
        append(id, ":%s", w.word[i]);
    }
    const bool same = (strcmp(theirs, ours) == 0);

    *differ += same ? 0 : 1;
    if (same != is_known(id))
    {
        return 0;
    }
    printf("FAILED %s: %s\n--- C#\n%s\n--- C\n%s\n", id,
           same ? "listed as a difference, but equal" : "differs", theirs, ours);
    return 1;
}

int main(int argc, char **argv)
{
    char line[LINE_MAX_TEXT];
    int lines = 0;
    int keys = 0;
    int differ = 0;
    int failed = 0;
    FILE *file = (argc > 2) ? fopen(argv[1], "r") : NULL;

    if ((file == NULL) || (load_known(argv[2]) != 0))
    {
        printf("usage: test_keys_csharp keys-csharp.txt known-differences-keys-csharp.txt\n");
        return 2;
    }
    while (fgets(line, sizeof line, file) != NULL)
    {
        line[strcspn(line, "\n")] = '\0';
        if ((line[0] == '#') || (line[0] == '\0'))
        {
            continue;
        }
        keys += (strncmp(line, "key ", 4u) == 0) ? 1 : 0;
        failed += check_line(line, &differ);
        lines++;
    }
    /* The C library has the seven keys of column 50 (A50 to G50, keys_table.c), measured in
       src/shared/spec/tdv2200/keys.json; the C# keyboard does not have them. */
    if (keys != (rt_keys_count() - KEYS_ONLY_IN_C))
    {
        printf("FAILED the C# keyboard has %d keys, the C library %d\n", keys, rt_keys_count());
        failed++;
    }
    for (int i = 0; i < s_known_count; i++)
    {
        if (!s_known_used[i])
        {
            printf("FAILED %s: listed as a difference, but no such line\n", s_known[i]);
            failed++;
        }
    }
    printf("%d lines compared, %d equal to C#, %d listed as different, %d failed\n", lines,
           lines - differ, s_known_count, failed);
    return ((fclose(file) == 0) && (failed == 0) && (lines > 0)) ? 0 : 1;
}
