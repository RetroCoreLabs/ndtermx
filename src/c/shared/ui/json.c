/*
 * json.c - just enough JSON for the MCP server. RFC 8259.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "json.h"

#include <limits.h>
#include <string.h>

#define DEPTH_MAX 32 /* objects and arrays inside each other; more is refused, not followed */

/* A place in the text, read from left to right. */
typedef struct
{
    const char *at;
    const char *end;
} Cursor;

static void skip_blanks(Cursor *c)
{
    while ((c->at < c->end) &&
           ((*c->at == ' ') || (*c->at == '\t') || (*c->at == '\n') || (*c->at == '\r')))
    {
        c->at++;
    }
}

static bool take(Cursor *c, char wanted)
{
    skip_blanks(c);
    if ((c->at < c->end) && (*c->at == wanted))
    {
        c->at++;
        return true;
    }
    return false;
}

static bool skip_word(Cursor *c, const char *word)
{
    const size_t length = strlen(word);

    if (((size_t)(c->end - c->at) < length) || (memcmp(c->at, word, length) != 0))
    {
        return false;
    }
    c->at += length;
    return true;
}

/* A string from its opening quote; the cursor ends after the closing quote. */
static bool skip_string(Cursor *c)
{
    c->at++; /* the opening quote */
    while (c->at < c->end)
    {
        const unsigned char ch = (unsigned char)*c->at;

        if (ch == '"')
        {
            c->at++;
            return true;
        }
        if (ch < 0x20u)
        {
            return false; /* a control character must be escaped (RFC 8259, 7) */
        }
        c->at += ((ch == '\\') && ((c->at + 1) < c->end)) ? 2 : 1;
    }
    return false;
}

static bool skip_number(Cursor *c)
{
    const char *start = c->at;

    while ((c->at < c->end) && (strchr("+-0123456789.eE", *c->at) != NULL) && (*c->at != '\0'))
    {
        c->at++;
    }
    return c->at > start;
}

static bool skip_value(Cursor *c, int depth);

/* An object or an array from its opening bracket. */
static bool skip_list(Cursor *c, int depth, char close, bool named)
{
    c->at++;
    if (take(c, close))
    {
        return true;
    }
    do
    {
        skip_blanks(c);
        if (named && ((c->at >= c->end) || (*c->at != '"') || !skip_string(c) || !take(c, ':')))
        {
            return false;
        }
        if (!skip_value(c, depth + 1))
        {
            return false;
        }
    } while (take(c, ','));
    return take(c, close);
}

static bool skip_value(Cursor *c, int depth)
{
    skip_blanks(c);
    if ((c->at >= c->end) || (depth > DEPTH_MAX))
    {
        return false;
    }
    switch (*c->at)
    {
    case '{':
        return skip_list(c, depth, '}', true);
    case '[':
        return skip_list(c, depth, ']', false);
    case '"':
        return skip_string(c);
    case 't':
        return skip_word(c, "true");
    case 'f':
        return skip_word(c, "false");
    case 'n':
        return skip_word(c, "null");
    default:
        return skip_number(c);
    }
}

bool json_parse(const char *text, size_t length, JsonValue *value)
{
    if ((text == NULL) || (value == NULL))
    {
        return false;
    }
    Cursor c = {text, text + length};

    skip_blanks(&c);
    const char *start = c.at;

    if (!skip_value(&c, 0))
    {
        return false;
    }
    value->at = start;
    value->length = (size_t)(c.at - start);
    skip_blanks(&c);
    return c.at == c.end;
}

bool json_is(JsonValue value, char kind)
{
    return (value.at != NULL) && (value.length > 0u) && (value.at[0] == kind);
}

bool json_item(JsonValue array, size_t *offset, JsonValue *value)
{
    if (!json_is(array, '[') || (offset == NULL))
    {
        return false;
    }
    Cursor c = {array.at + ((*offset == 0u) ? 1u : *offset), array.at + array.length};

    if ((*offset != 0u) && !take(&c, ','))
    {
        return false; /* the "]" after the last item */
    }
    skip_blanks(&c);
    const char *value_start = c.at;

    if ((c.at < c.end) && (*c.at == ']'))
    {
        return false; /* an empty array */
    }
    if (!skip_value(&c, 1))
    {
        return false;
    }
    if (value != NULL)
    {
        value->at = value_start;
        value->length = (size_t)(c.at - value_start);
    }
    *offset = (size_t)(c.at - array.at);
    return true;
}

bool json_each(JsonValue object, size_t *offset, char *name, size_t cap, JsonValue *value)
{
    if (!json_is(object, '{') || (offset == NULL) || (name == NULL) || (cap == 0u))
    {
        return false;
    }
    Cursor c = {object.at + ((*offset == 0u) ? 1u : *offset), object.at + object.length};

    if ((*offset != 0u) && !take(&c, ','))
    {
        return false; /* the "}" after the last member */
    }
    skip_blanks(&c);
    const char *key_start = c.at;

    if ((c.at >= c.end) || (*c.at != '"') || !skip_string(&c))
    {
        return false;
    }
    const JsonValue key = {key_start, (size_t)(c.at - key_start)};

    if (!take(&c, ':'))
    {
        return false;
    }
    skip_blanks(&c);
    const char *value_start = c.at;

    if (!skip_value(&c, 1))
    {
        return false;
    }
    if (json_string(key, name, cap) < 0)
    {
        name[0] = '\0'; /* too long for name: no name the caller knows */
    }
    if (value != NULL)
    {
        value->at = value_start;
        value->length = (size_t)(c.at - value_start);
    }
    *offset = (size_t)(c.at - object.at);
    return true;
}

bool json_member(JsonValue object, const char *name, JsonValue *member)
{
    char key[64];
    size_t offset = 0u;
    JsonValue value;

    if ((name == NULL) || (member == NULL))
    {
        return false;
    }
    /* The key is read with its escapes undone, so "na\u006De" is name too. */
    while (json_each(object, &offset, key, sizeof key, &value))
    {
        if (strcmp(key, name) == 0)
        {
            *member = value;
            return true;
        }
    }
    return false;
}

static int hex4(const char *at)
{
    int value = 0;

    for (int i = 0; i < 4; i++)
    {
        const char ch = at[i];
        const int digit = ((ch >= '0') && (ch <= '9'))   ? (ch - '0')
                          : ((ch >= 'a') && (ch <= 'f')) ? (ch - 'a' + 10)
                          : ((ch >= 'A') && (ch <= 'F')) ? (ch - 'A' + 10)
                                                         : -1;

        if (digit < 0)
        {
            return -1;
        }
        value = (value << 4u) | digit;
    }
    return value;
}

/* \uXXXX at in (after the backslash and u), and a second one for a pair; the code point, or -1.
   used gets the characters read after the u. */
static int32_t read_u(const char *in, const char *end, int *used)
{
    const int first = ((end - in) >= 4) ? hex4(in) : -1;

    *used = 4;
    if ((first < 0xD800) || (first > 0xDBFF))
    {
        return ((first >= 0xDC00) && (first <= 0xDFFF)) ? 0xFFFD : first;
    }
    if (((end - in) >= 10) && (in[4] == '\\') && (in[5] == 'u'))
    {
        const int second = hex4(&in[6]);

        if ((second >= 0xDC00) && (second <= 0xDFFF))
        {
            *used = 10;
            return 0x10000 + ((first - 0xD800) << 10u) + (second - 0xDC00);
        }
    }
    return 0xFFFD; /* a first half without its second */
}

int json_string(JsonValue value, char *out, size_t cap)
{
    Writer w = {out, cap, 0u, false};

    if (!json_is(value, '"') || (value.length < 2u) || (out == NULL) || (cap == 0u))
    {
        return -1;
    }
    const char *in = value.at + 1;
    const char *end = value.at + value.length - 1u; /* the closing quote */

    while (in < end)
    {
        if (*in != '\\')
        {
            writer_bytes(&w, in, 1u);
            in++;
            continue;
        }
        const char kind = ((in + 1) < end) ? in[1] : '\0';
        static const char k_from[] = "\"\\/bfnrt";
        static const char k_to[] = "\"\\/\b\f\n\r\t";
        const char *known = (kind != '\0') ? strchr(k_from, kind) : NULL;

        in += 2;
        if (known != NULL)
        {
            writer_bytes(&w, &k_to[known - k_from], 1u);
        }
        else if (kind == 'u')
        {
            int used = 0;
            const int32_t c = read_u(in, end, &used);

            if (c < 0)
            {
                return -1;
            }
            writer_utf8(&w, (uint32_t)c);
            in += used;
        }
        else
        {
            return -1;
        }
    }
    if (w.full || (w.used >= cap))
    {
        return -1;
    }
    out[w.used] = '\0';
    return (int)strlen(out);
}

bool json_int(JsonValue value, int *number)
{
    long long result = 0;
    size_t i = 0u;
    const bool negative = (value.length > 0u) && (value.at[0] == '-');

    if ((value.at == NULL) || (number == NULL))
    {
        return false;
    }
    i = negative ? 1u : 0u;
    if (i >= value.length)
    {
        return false;
    }
    for (; i < value.length; i++)
    {
        const char ch = value.at[i];

        if ((ch < '0') || (ch > '9') || (result > (long long)INT_MAX))
        {
            return false;
        }
        result = (result * 10) + (ch - '0');
    }
    result = negative ? -result : result;
    if ((result > INT_MAX) || (result < INT_MIN))
    {
        return false;
    }
    *number = (int)result;
    return true;
}

bool json_bool(JsonValue value, bool *truth)
{
    if ((value.at == NULL) || (truth == NULL))
    {
        return false;
    }
    if ((value.length == 4u) && (memcmp(value.at, "true", 4u) == 0))
    {
        *truth = true;
        return true;
    }
    if ((value.length == 5u) && (memcmp(value.at, "false", 5u) == 0))
    {
        *truth = false;
        return true;
    }
    return false;
}

void json_put_string(Writer *w, const char *text)
{
    static const char k_hex[] = "0123456789abcdef";

    writer_text(w, "\"");
    for (const char *p = text; (p != NULL) && (*p != '\0'); p++)
    {
        const unsigned char ch = (unsigned char)*p;

        if ((ch == '"') || (ch == '\\'))
        {
            const char pair[2] = {'\\', (char)ch};

            writer_bytes(w, pair, 2u);
        }
        else if (ch == '\n')
        {
            writer_text(w, "\\n");
        }
        else if (ch == '\r')
        {
            writer_text(w, "\\r");
        }
        else if (ch == '\t')
        {
            writer_text(w, "\\t");
        }
        else if (ch < 0x20u)
        {
            const char code[6] = {'\\', 'u', '0', '0', k_hex[ch >> 4u], k_hex[ch & 0x0Fu]};

            writer_bytes(w, code, sizeof code);
        }
        else
        {
            writer_bytes(w, p, 1u); /* UTF-8 goes as it is (RFC 8259, 8.1) */
        }
    }
    writer_text(w, "\"");
}
