/*
 * tdv_modes.c - the switches and SGR of the TDV 2200/9.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "term_internal.h"

/* One step of a switch with several positions: SM steps up and stays at the last, RM resets. */
static int step(int value, int last, bool set)
{
    if (!set)
    {
        return 0;
    }
    return (value < last) ? value + 1 : last;
}

/* 2215 8.7.1, and 80 of the 2200/9 guide 11.2. */
void rt_tdv_mode(RtTerm *t, int mode, bool set)
{
    switch (mode)
    {
    case 4:
        t->insert = set; /* ND-1200 5.64 */
        break;
    case 7:
        t->tdv.editing_preceding = set;
        break;
    case 31:
        t->sw.begin_wrap = set;
        break;
    case 32:
        t->sw.cr_is_crlf = set;
        break;
    case 36:
        t->sw.end_wrap = set;
        break;
    case 47:
        t->sw.page_mode = set;
        break;
    case 53:
        t->key_click = !set; /* 2215: RM is ON, SM is OFF */
        break;
    case 54:
        t->margin_bell = !set; /* 2215: RM is ON, SM is OFF; measured on the 9 S, 23 December 2026 */
        break;
    case 55:
        t->auto_repeat = !set; /* 2215: RM is ON, SM is OFF */
        break;
    case 56:
        t->tdv.ur = step(t->tdv.ur, 13, set);
        break;
    case 60:
        t->smooth_scroll = set;
        break;
    case 61:
        t->tdv.cll = step(t->tdv.cll, 2, set);
        break;
    case 62:
    {
        const RtGrm was = t->sw.grm;

        rt_tdv_set_grm(t, (RtGrm)step((int)t->sw.grm, (int)RT_GRM_SGR, set));
        if (t->sw.grm != was)
        {
            /* The change erases the screen and the cursor goes home: CSI 62 l in state B,
               measured on the 9 S firmware on 23 December 2026 (RetroTerm repository,
               docs/spec/TDV1200/ROM/measured-open-cases-2026-12-23.txt, case 4). A change of
               Extended Control (CSI 66 l) also erases, through rt_tdv_set_grm; where its
               cursor goes was not measured. */
            rt_vt_home(t);
        }
        break;
    }
    case 66:
        rt_tdv_set_extended(t, set);
        break;
    case 68:
        /* Block or line cursor. Measured on the 9 S firmware in RetroCore
           (src/shared/spec/tdv2200/font/png/cursor-*-on-A-phase-on.png and -phase-off.png): the
           block is the same at both blink phases, the line is drawn at one phase only, so the line
           blinks and the block does not. The blink period of the real terminal is not in the
           spec; the renderer's half second is used. */
        t->cursor_style = set ? RT_CURSOR_BLOCK : RT_CURSOR_BLINK_UNDERLINE;
        break;
    case 69:
        /* Printer Mode (5F28): Local/Rem., Remote, Log (table 91BA, 9 S findings) */
        t->sw.printer_mode = (uint8_t)step(t->sw.printer_mode, 2, set);
        break;
    case 72:
        /* Printer Form-feed (5F2F): None, Before, After, Both (table 91BA, 9 S findings) */
        t->sw.printer_form_feed = (uint8_t)step(t->sw.printer_form_feed, 3, set);
        break;
    case 80:
        t->app_keypad = set;
        break;
    default:
        rt_report_mode(t, mode, set);
        break;
    }
}

/* CSI > n h and l, ND-1200 5.64. */
void rt_tdv_nd_mode(RtTerm *t, int mode, bool set)
{
    switch (mode)
    {
    case 1:
        t->sw.begin_wrap = set;
        break;
    case 2:
        t->sw.end_wrap = set;
        break;
    case 3:
        t->sw.page_mode = set;
        break;
    default:
        rt_report_mode(t, mode, set);
        break;
    }
}

enum
{
    UND = RT_ATTR_UNDERLINE,
    INV = RT_ATTR_REVERSE,
    LOW = RT_ATTR_DIM,
    BLNK = RT_ATTR_BLINK
};

/* Renditions of the UR switch, 2215 8.7.1 note 3. */
uint16_t rt_tdv_underline_attrs(const RtTerm *t)
{
    static const uint16_t k_ur[14] = {UND,        0,
                                      INV,        LOW,
                                      INV | LOW,  INV | UND,
                                      UND | LOW,  INV | LOW | UND,
                                      BLNK,       INV | BLNK,
                                      LOW | BLNK, INV | LOW | BLNK,
                                      UND | BLNK, INV | UND | BLNK};

    return k_ur[t->tdv.ur];
}

/* Attribute of one SGR value, 2215 8.7; the value 0 and unknown values give 0. */
static uint16_t sgr_bit(int value)
{
    switch (value)
    {
    case 2:
        return RT_ATTR_DIM;
    case 4:
        return RT_ATTR_UNDERLINE;
    case 5:
        return RT_ATTR_BLINK;
    case 7:
        return RT_ATTR_REVERSE;
    case 8:
        return RT_ATTR_HIDDEN;
    default:
        return 0u;
    }
}

/* Combine the parameters from an index on. False: the combination is not one of 2215 8.7. */
bool rt_tdv_sgr_bits(const RtTerm *t, int from, uint16_t *attrs)
{
    static const uint16_t k_accepted[15] = {0,
                                            LOW,
                                            UND,
                                            BLNK,
                                            INV,
                                            RT_ATTR_HIDDEN,
                                            LOW | UND,
                                            LOW | UND | INV,
                                            LOW | BLNK,
                                            LOW | BLNK | INV,
                                            LOW | INV,
                                            UND | BLNK,
                                            UND | BLNK | INV,
                                            UND | INV,
                                            BLNK | INV};
    uint16_t bits = 0u;

    for (int i = from; i < t->p.count; i++)
    {
        bits |= sgr_bit(t->p.params[i]);
    }
    if ((bits & RT_ATTR_HIDDEN) != 0u)
    {
        /* 8 with others gives invisible alone: CSI 7;8 m stores attribute 0F, measured
           (src/shared/spec/tdv2200/host-sequences.json B-sgr-pair-7-8); the 9 S firmware treats 8
           apart from the table of the others (U93 3B3A). That 8 wins with every other value is
           inferred from that one case. */
        bits = RT_ATTR_HIDDEN;
    }
    for (size_t i = 0; i < (sizeof k_accepted / sizeof k_accepted[0]); i++)
    {
        if (k_accepted[i] == bits)
        {
            *attrs = bits;
            return true;
        }
    }
    return false;
}

/* 2215 8.7 and 7.9.3. Each command sets the whole rendition. */
void rt_tdv_sgr(RtTerm *t)
{
    bool known = (t->p.count == 0);
    uint16_t bits = 0u;

    if (t->sw.grm != RT_GRM_SGR)
    {
        rt_report_sequence(t, "SGR switched off", 'm');
        return;
    }
    for (int i = 0; i < t->p.count; i++)
    {
        int value = t->p.params[i];

        if (value == 50)
        {
            t->tdv.neutral = true;
            return;
        }
        if ((value == 0) || (sgr_bit(value) != 0u))
        {
            known = true;
        }
        else
        {
            rt_report_sequence(t, "CSI", 'm');
        }
    }
    if (!known)
    {
        return; /* only unknown values: there is nothing for the command to act upon */
    }
    if (!rt_tdv_sgr_bits(t, 0, &bits))
    {
        rt_report_sequence(t, "CSI", 'm');
        return;
    }
    t->tdv.neutral = false;
    t->attrs = bits;
}
