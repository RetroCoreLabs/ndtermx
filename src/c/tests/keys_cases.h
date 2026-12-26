/*
 * keys_cases.h - row types of keys_expected.h. Codes are text in hex; NULL is no answer.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef KEYS_CASES_H
#define KEYS_CASES_H

#include "retroterm/rt_keys.h"

typedef struct
{
    const char *grid;
    const char *name;
    int vk;
    int color;
    int flags;
    const char *codes[16];
} GridCase;

typedef struct
{
    int vk;
    int mods;
    int modes;
    const char *code;
} HostCase;

typedef struct
{
    const char *name;
    const char *grid;
} NameCase;

typedef struct
{
    int language;
    uint32_t codepoint;
    int code;
} CharCase;

typedef struct
{
    int vk;
    const char *plain;
    const char *shifted;
} AltCase;

typedef struct
{
    const char *grid;
    int x;
    int y;
    int width;
    int height;
} PlaceCase;

typedef struct
{
    const char *grid;
    int language;
    const char *codes[8];
} PressCase;

typedef struct
{
    const char *grid;
    int language;
    RtKeyLabel label;
} LabelCase;

#endif
