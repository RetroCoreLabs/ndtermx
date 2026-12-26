/*
 * edid.c - reading and showing the monitor's EDID; see edid.h.
 *
 * Byte layout from VESA E-EDID 1.4 (base block) and CTA-861 (extension block, tag 0x02), as
 * also used by Linux drivers/gpu/drm/drm_edid.c.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "edid.h"

#include <stdio.h>
#include <string.h>

#include "hardware/gpio.h"
#include "hardware/i2c.h"

#define EDID_ADDRESS 0x50u
#define PIN_SDA      32u
#define PIN_SCL      33u
#define I2C_HZ       100000u
#define TIMEOUT_US   20000u /* one block at 100 kHz is about 12 ms */

/* The sum of the 128 bytes of a block is 0 (modulo 256). */
static bool block_ok(const uint8_t *block)
{
    uint8_t sum = 0u;

    for (size_t i = 0u; i < EDID_BLOCK; i++)
    {
        sum = (uint8_t)(sum + block[i]);
    }
    return sum == 0u;
}

static int read_block(uint8_t offset, uint8_t *to)
{
    if (i2c_write_timeout_us(i2c0, EDID_ADDRESS, &offset, 1u, true, TIMEOUT_US) != 1)
    {
        return -1;
    }
    return (i2c_read_timeout_us(i2c0, EDID_ADDRESS, to, EDID_BLOCK, false, TIMEOUT_US) ==
            (int)EDID_BLOCK)
               ? 0
               : -1;
}

int edid_read(Edid *edid)
{
    static const uint8_t k_header[8] = {0x00u, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0x00u};

    if (edid == NULL)
    {
        return -1;
    }
    memset(edid, 0, sizeof *edid);
    (void)i2c_init(i2c0, I2C_HZ);
    gpio_set_function(PIN_SDA, GPIO_FUNC_I2C);
    gpio_set_function(PIN_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(PIN_SDA); /* the 2.2k pull-ups are on the 5 V side of the FETs only */
    gpio_pull_up(PIN_SCL);
    if ((read_block(0u, edid->bytes) != 0) || (memcmp(edid->bytes, k_header, 8u) != 0) ||
        !block_ok(edid->bytes))
    {
        edid->blocks = 0;
        return -1;
    }
    edid->blocks = 1;
    if ((edid->bytes[126] > 0u) && (read_block((uint8_t)EDID_BLOCK, &edid->bytes[EDID_BLOCK]) == 0) &&
        block_ok(&edid->bytes[EDID_BLOCK]))
    {
        edid->blocks = 2;
    }
    return 0;
}

bool edid_has_720x400_70(const Edid *edid)
{
    return (edid != NULL) && (edid->blocks > 0) && ((edid->bytes[35] & 0x80u) != 0u);
}

/* Add a line when there is room. */
static void add(char lines[EDID_LINES][EDID_LINE_LEN + 1u], int *count, const char *text)
{
    if (*count < EDID_LINES)
    {
        (void)snprintf(lines[*count], EDID_LINE_LEN + 1u, "%s", text);
        (*count)++;
    }
}

/* The monitor name: the display descriptor with tag 0xFC among the four at 54, 72, 90, 108. */
static void monitor_name(const uint8_t *b, char *name, size_t cap)
{
    name[0] = '\0';
    for (size_t d = 54u; d <= 108u; d += 18u)
    {
        if ((b[d] == 0u) && (b[d + 1u] == 0u) && (b[d + 3u] == 0xFCu))
        {
            size_t n = 0u;

            for (size_t i = d + 5u; (i < (d + 18u)) && (b[i] != 0x0Au) && ((n + 1u) < cap); i++)
            {
                name[n] = ((b[i] >= 0x20u) && (b[i] < 0x7Fu)) ? (char)b[i] : '?';
                n++;
            }
            name[n] = '\0';
            return;
        }
    }
}

/* The established timings, bytes 35-37 (E-EDID 1.4 table 3.18), the bits in order 35.7 first. */
static void established(const uint8_t *b, char lines[EDID_LINES][EDID_LINE_LEN + 1u], int *count)
{
    static const char *const k_names[17] = {
        "720x400@70", "720x400@88", "640x480@60", "640x480@67", "640x480@72", "640x480@75",
        "800x600@56", "800x600@60", "800x600@72", "800x600@75", "832x624@75", "1024x768@87i",
        "1024x768@60", "1024x768@70", "1024x768@75", "1280x1024@75", "1152x870@75"};
    const uint32_t bits = ((uint32_t)b[35] << 16u) | ((uint32_t)b[36] << 8u) | b[37];
    char line[EDID_LINE_LEN + 1u] = "Established:";

    for (unsigned i = 0u; i < 17u; i++)
    {
        if ((bits & (0x800000u >> i)) == 0u)
        {
            continue;
        }
        if ((strlen(line) + 1u + strlen(k_names[i])) > EDID_LINE_LEN)
        {
            add(lines, count, line);
            (void)snprintf(line, sizeof line, " ");
        }
        (void)strncat(line, " ", sizeof line - strlen(line) - 1u);
        (void)strncat(line, k_names[i], sizeof line - strlen(line) - 1u);
    }
    add(lines, count, line);
}

/* The preferred mode: the first detailed timing descriptor, bytes 54-71 (E-EDID 1.4 3.10.2). */
static void preferred(const uint8_t *b, char lines[EDID_LINES][EDID_LINE_LEN + 1u], int *count)
{
    const uint8_t *const d = &b[54];
    const unsigned clock_10khz = (unsigned)d[0] | ((unsigned)d[1] << 8u);
    const unsigned h = (unsigned)d[2] | (((unsigned)d[4] & 0xF0u) << 4u);
    const unsigned h_blank = (unsigned)d[3] | (((unsigned)d[4] & 0x0Fu) << 8u);
    const unsigned v = (unsigned)d[5] | (((unsigned)d[7] & 0xF0u) << 4u);
    const unsigned v_blank = (unsigned)d[6] | (((unsigned)d[7] & 0x0Fu) << 8u);
    char line[EDID_LINE_LEN + 1u];

    if ((clock_10khz == 0u) || ((h + h_blank) == 0u) || ((v + v_blank) == 0u))
    {
        return;
    }
    const unsigned long hz10 = ((unsigned long)clock_10khz * 100000ul) /
                               ((unsigned long)(h + h_blank) * (v + v_blank));

    (void)snprintf(line, sizeof line, "Preferred: %ux%u at %lu.%lu Hz, %u.%02u MHz", h, v,
                   hz10 / 10ul, hz10 % 10ul, clock_10khz / 100u, clock_10khz % 100u);
    add(lines, count, line);
}

/* The CTA-861 video codes (VIC) of the extension's video data blocks (tag 1). */
static void cta_codes(const uint8_t *x, char lines[EDID_LINES][EDID_LINE_LEN + 1u], int *count)
{
    char line[EDID_LINE_LEN + 1u] = "CTA-861 video codes:";
    const unsigned end = x[2]; /* where the detailed timings start: the data blocks end */

    if ((x[0] != 0x02u) || (end < 4u) || (end > EDID_BLOCK))
    {
        return;
    }
    for (unsigned at = 4u; at < end;)
    {
        const unsigned tag = (unsigned)x[at] >> 5u;
        const unsigned length = (unsigned)x[at] & 0x1Fu;

        for (unsigned i = 1u; (tag == 1u) && (i <= length) && ((at + i) < end); i++)
        {
            char code[8];
            const unsigned svd = x[at + i];
            /* bit 7 marks a native code only for VIC 1-64 (CTA-861-F 7.2.3) */
            const unsigned vic = ((svd >= 129u) && (svd <= 192u)) ? (svd & 0x7Fu) : svd;

            (void)snprintf(code, sizeof code, " %u", vic);
            if ((strlen(line) + strlen(code)) > EDID_LINE_LEN)
            {
                add(lines, count, line);
                (void)snprintf(line, sizeof line, " ");
            }
            (void)strncat(line, code, sizeof line - strlen(line) - 1u);
        }
        at += length + 1u;
    }
    add(lines, count, line);
    add(lines, count, "  (1 = 640x480@60, 2 and 3 = 720x480@60, 4 = 1280x720@60)");
}

/* Whether the CTA-861 extension's video data blocks hold a video code (VIC). */
static bool cta_has_vic(const Edid *edid, unsigned wanted)
{
    const uint8_t *const x = &edid->bytes[EDID_BLOCK];
    const unsigned end = x[2];

    if ((edid->blocks < 2) || (x[0] != 0x02u) || (end < 4u) || (end > EDID_BLOCK))
    {
        return false;
    }
    for (unsigned at = 4u; at < end;)
    {
        const unsigned tag = (unsigned)x[at] >> 5u;
        const unsigned length = (unsigned)x[at] & 0x1Fu;

        for (unsigned i = 1u; (tag == 1u) && (i <= length) && ((at + i) < end); i++)
        {
            const unsigned svd = x[at + i];
            const unsigned vic = ((svd >= 129u) && (svd <= 192u)) ? (svd & 0x7Fu) : svd;

            if (vic == wanted)
            {
                return true;
            }
        }
        at += length + 1u;
    }
    return false;
}

int edid_lists(const Edid *edid, int width, int height, int hz)
{
    if ((edid == NULL) || (edid->blocks == 0))
    {
        return -1;
    }
    const uint8_t e35 = edid->bytes[35];

    if ((width == 720) && (height == 400) && (hz == 70))
    {
        return ((e35 & 0x80u) != 0u) ? 1 : 0;
    }
    if ((width == 640) && (height == 480) && (hz == 60))
    {
        return (((e35 & 0x20u) != 0u) || cta_has_vic(edid, 1u)) ? 1 : 0;
    }
    if ((width == 720) && (height == 480) && (hz == 60))
    {
        return (cta_has_vic(edid, 2u) || cta_has_vic(edid, 3u)) ? 1 : 0;
    }
    return 0;
}

int edid_report(const Edid *edid, char lines[EDID_LINES][EDID_LINE_LEN + 1u])
{
    int count = 0;
    char line[EDID_LINE_LEN + 1u];
    char name[16];

    if ((edid == NULL) || (edid->blocks == 0))
    {
        add(lines, &count, "No EDID read: no monitor, no answer on the DDC wires, or a bad");
        add(lines, &count, "check sum. The board then starts in 640x480 at 60 Hz.");
        return count;
    }
    const uint8_t *const b = edid->bytes;
    const unsigned maker = ((unsigned)b[8] << 8u) | b[9]; /* three letters, 5 bits each */

    monitor_name(b, name, sizeof name);
    (void)snprintf(line, sizeof line, "Monitor: %s, maker %c%c%c, product %04x, EDID %u.%u",
                   (name[0] != '\0') ? name : "(no name)", (char)('@' + ((maker >> 10u) & 31u)),
                   (char)('@' + ((maker >> 5u) & 31u)), (char)('@' + (maker & 31u)),
                   (unsigned)b[10] | ((unsigned)b[11] << 8u), (unsigned)b[18], (unsigned)b[19]);
    add(lines, &count, line);
    (void)snprintf(line, sizeof line, "Made week %u of %u; %d block(s) read, %u extension(s)",
                   (unsigned)b[16], 1990u + b[17], edid->blocks, (unsigned)b[126]);
    add(lines, &count, line);
    established(b, lines, &count);
    preferred(b, lines, &count);
    if (edid->blocks > 1)
    {
        cta_codes(&b[EDID_BLOCK], lines, &count);
    }
    return count;
}
