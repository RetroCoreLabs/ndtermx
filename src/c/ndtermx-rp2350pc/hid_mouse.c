/*
 * hid_mouse.c - the layout of a USB mouse's report from its report descriptor (hid_mouse.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Item format (HID 1.11, 6.2.2.2): a prefix byte, bits 7-4 the tag, 3-2 the type (0 main,
 * 1 global, 2 local), 1-0 the data size (0, 1, 2 or 4 bytes). A long item (prefix FEh) is
 * skipped. Main Input items lay down Report Count fields of Report Size bits each; the local
 * Usages (or Usage Minimum to Maximum) name them in order; Report ID starts a new report.
 */
#include "hid_mouse.h"

#include <string.h>

#define PAGE_GENERIC_DESKTOP 0x01u
#define PAGE_BUTTON          0x09u
#define USAGE_X              0x30u
#define USAGE_Y              0x31u
#define USAGE_WHEEL          0x38u
#define MAX_USAGES           16u

const HidMouseLayout g_hid_mouse_boot = {
    .report_id = 0u,
    .buttons = {.bit = 0u, .size = 3u, .is_signed = false},
    .x = {.bit = 8u, .size = 8u, .is_signed = true},
    .y = {.bit = 16u, .size = 8u, .is_signed = true},
    .wheel = {.bit = 0u, .size = 0u, .is_signed = true},
};

/* The state of the walk through the descriptor. */
typedef struct
{
    uint32_t page;       /* global Usage Page */
    uint32_t size;       /* global Report Size, bits */
    uint32_t count;      /* global Report Count */
    int32_t minimum;     /* global Logical Minimum */
    uint8_t id;          /* global Report ID */
    uint32_t usages[MAX_USAGES]; /* local Usages, page in the high 16 bits */
    size_t usage_count;
    uint32_t usage_min;  /* local Usage Minimum (page in the high half), 0: none */
    uint32_t usage_max;
    uint32_t bit;        /* the next free bit of the current report */
} Walk;

static uint32_t item_value(const uint8_t *data, size_t size)
{
    uint32_t v = 0u;

    for (size_t i = 0u; i < size; i++)
    {
        v |= (uint32_t)data[i] << (8u * i);
    }
    return v;
}

static int32_t item_signed(const uint8_t *data, size_t size)
{
    const uint32_t v = item_value(data, size);

    if (size == 1u)
    {
        return (int32_t)(int8_t)v;
    }
    if (size == 2u)
    {
        return (int32_t)(int16_t)v;
    }
    return (int32_t)v;
}

/* A Usage of a local item: a 4-byte one carries its own page, a shorter one takes the global. */
static uint32_t full_usage(const Walk *w, uint32_t v, size_t size)
{
    return (size == 4u) ? v : ((w->page << 16u) | (v & 0xFFFFu));
}

/* The usage of field n of the current Input item. */
static uint32_t usage_of(const Walk *w, uint32_t n)
{
    if (n < w->usage_count)
    {
        return w->usages[n];
    }
    if (w->usage_min != 0u)
    {
        const uint32_t u = w->usage_min + n;

        return (u <= w->usage_max) ? u : w->usage_max;
    }
    return (w->usage_count > 0u) ? w->usages[w->usage_count - 1u] : 0u;
}

/* An Input item: give each of its fields a place in the layout when it is one we want. */
static void take_input(Walk *w, uint32_t flags, HidMouseLayout *got, bool *found)
{
    const bool constant = (flags & 0x01u) != 0u; /* padding */

    for (uint32_t n = 0u; n < w->count; n++)
    {
        const uint32_t usage = constant ? 0u : usage_of(w, n);
        const HidField field = {.bit = (uint16_t)(w->bit + (n * w->size)),
                                .size = (uint8_t)w->size,
                                .is_signed = w->minimum < 0};

        if ((usage >> 16u) == PAGE_BUTTON)
        {
            if (got->buttons.size == 0u)
            {
                got->buttons = field; /* the first button; the rest follow it */
                got->buttons.size = 0u;
            }
            if (got->buttons.size < 8u)
            {
                got->buttons.size++;
            }
        }
        else if (usage == ((PAGE_GENERIC_DESKTOP << 16u) | USAGE_X))
        {
            got->x = field;
        }
        else if (usage == ((PAGE_GENERIC_DESKTOP << 16u) | USAGE_Y))
        {
            got->y = field;
        }
        else if (usage == ((PAGE_GENERIC_DESKTOP << 16u) | USAGE_WHEEL))
        {
            got->wheel = field;
        }
        else
        {
            /* a field we do not use (a pan, a vendor field) */
        }
    }
    w->bit += w->count * w->size;
    *found = (got->x.size != 0u) && (got->y.size != 0u);
}

static void clear_locals(Walk *w)
{
    w->usage_count = 0u;
    w->usage_min = 0u;
    w->usage_max = 0u;
}

int hid_mouse_parse(const uint8_t *desc, size_t length, HidMouseLayout *layout)
{
    Walk w;
    HidMouseLayout got;
    bool found = false;
    size_t at = 0u;

    if ((desc == NULL) || (layout == NULL))
    {
        return -1;
    }
    memset(&w, 0, sizeof w);
    memset(&got, 0, sizeof got);
    while (at < length)
    {
        const uint8_t prefix = desc[at];

        if (prefix == 0xFEu)
        {
            /* long item: size byte, tag byte, data */
            at += (at + 1u < length) ? (3u + desc[at + 1u]) : length;
            continue;
        }
        const size_t size = ((prefix & 0x03u) == 3u) ? 4u : (size_t)(prefix & 0x03u);
        const uint8_t type = (uint8_t)((prefix >> 2u) & 0x03u);
        const uint8_t tag = (uint8_t)(prefix >> 4u);

        if ((at + 1u + size) > length)
        {
            break; /* cut short */
        }
        const uint8_t *const data = &desc[at + 1u];
        const uint32_t v = item_value(data, size);

        at += 1u + size;
        if (type == 0u) /* main */
        {
            if (tag == 0x8u) /* Input */
            {
                take_input(&w, v, &got, &found);
            }
            clear_locals(&w); /* every main item ends the locals */
        }
        else if (type == 1u) /* global */
        {
            switch (tag)
            {
            case 0x0u:
                w.page = v;
                break;
            case 0x1u:
                w.minimum = item_signed(data, size);
                break;
            case 0x7u:
                w.size = v;
                break;
            case 0x8u:
                /* Report ID: a new report. The one found is complete; else what an earlier
                   one held is not this one */
                if (found)
                {
                    at = length;
                    break;
                }
                w.id = (uint8_t)v;
                w.bit = 0u;
                memset(&got, 0, sizeof got);
                break;
            case 0x9u:
                w.count = v;
                break;
            default:
                break; /* maximum, unit, push, pop: not needed for the places */
            }
        }
        else if (type == 2u) /* local */
        {
            if ((tag == 0x0u) && (w.usage_count < MAX_USAGES))
            {
                w.usages[w.usage_count] = full_usage(&w, v, size);
                w.usage_count++;
            }
            else if (tag == 0x1u)
            {
                w.usage_min = full_usage(&w, v, size);
            }
            else if (tag == 0x2u)
            {
                w.usage_max = full_usage(&w, v, size);
            }
            else
            {
                /* designators, strings: not needed */
            }
        }
        else
        {
            /* type 3 is reserved */
        }
    }
    if (!found)
    {
        return -1;
    }
    got.report_id = w.id;
    *layout = got;
    return 0;
}

/* Bits of a field, from a report without its id byte. */
static int32_t field_value(const HidField *f, const uint8_t *data, size_t length)
{
    uint32_t v = 0u;

    if ((f->size == 0u) || (f->size > 32u) || (((size_t)f->bit + f->size + 7u) / 8u > length))
    {
        return 0;
    }
    for (uint32_t i = 0u; i < f->size; i++)
    {
        const uint32_t bit = (uint32_t)f->bit + i;

        if ((data[bit / 8u] & (1u << (bit % 8u))) != 0u)
        {
            v |= 1u << i;
        }
    }
    if (f->is_signed && (f->size < 32u) && ((v & (1u << (f->size - 1u))) != 0u))
    {
        return (int32_t)(v | ~((1u << f->size) - 1u)); /* sign bit set: negative */
    }
    return (int32_t)v;
}

bool hid_mouse_read(const HidMouseLayout *layout, const uint8_t *report, size_t length,
                    uint8_t *buttons, int *dx, int *dy)
{
    if ((layout == NULL) || (report == NULL) || (buttons == NULL) || (dx == NULL) ||
        (dy == NULL))
    {
        return false;
    }
    if (layout->report_id != 0u)
    {
        if ((length < 1u) || (report[0] != layout->report_id))
        {
            return false; /* another report of the same interface */
        }
        report++;
        length--;
    }
    const int32_t x = field_value(&layout->x, report, length);
    const int32_t y = field_value(&layout->y, report, length);
    const int32_t b = field_value(&layout->buttons, report, length);

    *buttons = (uint8_t)(b & 0xFF);
    *dx = (int)x;
    *dy = (int)y;
    return true;
}
