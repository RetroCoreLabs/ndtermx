/*
 * json.h - just enough JSON for the MCP server: find a member of an object, read a string,
 * a number or true/false, and write a string with its escapes. RFC 8259.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * A value is a span of the text it came from; nothing is copied or allocated until a string is
 * read out. Text that is not JSON is found as such: a reader gives false or -1, never reads past
 * the end.
 */
#ifndef JSON_H
#define JSON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "writer.h"

/** A JSON value: its text, from its first character to its last. */
typedef struct
{
    const char *at;
    size_t length;
} JsonValue;

/**
 * @brief The whole of a JSON text as one value; blanks around it are left out.
 * @param text   The text.
 * @param length Its length.
 * @param value  Gets the value.
 * @return true when the text is one JSON value and nothing more.
 */
bool json_parse(const char *text, size_t length, JsonValue *value);

/**
 * @brief A member of an object.
 * @param object The object.
 * @param name   Name of the member.
 * @param member Gets its value.
 * @return true when object is an object that has the member.
 */
bool json_member(JsonValue object, const char *name, JsonValue *member);

/**
 * @brief The members of an object one after the other.
 * @param object The object.
 * @param offset Where the walk is; set it to 0 for the first member.
 * @param name   Gets the name of the member (escapes undone); a longer name is cut to cap - 1.
 * @param cap    Room in name.
 * @param value  Gets its value; may be NULL.
 * @return true when there was a member; false at the end, or when the text is no object.
 */
bool json_each(JsonValue object, size_t *offset, char *name, size_t cap, JsonValue *value);

/**
 * @brief The items of an array one after the other, as json_each walks an object.
 * @param array  The array.
 * @param offset Where the walk is; set it to 0 for the first item.
 * @param value  Gets the item; may be NULL.
 * @return true when there was an item; false at the end, or when the text is no array.
 */
bool json_item(JsonValue array, size_t *offset, JsonValue *value);

/**
 * @brief Read a string, its escapes undone (\u as UTF-8).
 * @param value The value.
 * @param out   Gets the text with a NUL; a NUL in the string ends it there.
 * @param cap   Room in out.
 * @return Length, or -1 when the value is no string or does not fit.
 */
int json_string(JsonValue value, char *out, size_t cap);

/**
 * @brief Read a whole number.
 * @return true when the value is a number without a fraction, in the range of int.
 */
bool json_int(JsonValue value, int *number);

/** @brief Read true or false. @return true when the value is one of them. */
bool json_bool(JsonValue value, bool *truth);

/** @brief true when the value is the given kind: '{', '[', '"', or 'n' for null. */
bool json_is(JsonValue value, char kind);

/**
 * @brief Write a text as a JSON string with its quotes; control characters escaped.
 * @param w    The writer.
 * @param text UTF-8 text with a NUL.
 */
void json_put_string(Writer *w, const char *text);

#endif
