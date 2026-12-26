/*
 * parser.c - the state machine that takes the host's bytes apart.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include <string.h>

#include "term_internal.h"

/* 2215 7.9.3: at most 15 parameters, none above 255. */
#define TDV_PARAMS    15
#define TDV_PARAM_MAX 255

int rt_param(const RtTerm *t, int index, int fallback)
{
    if ((index >= t->p.count) || (t->p.params[index] == 0))
    {
        return fallback;
    }
    return t->p.params[index];
}

static void clear_sequence(Parser *p)
{
    p->count = 0;
    p->inter_count = 0;
    p->marker = 0u;
}

static bool is_tdv(const RtTerm *t)
{
    return rt_model_is_tdv(t->model);
}

static void execute(RtTerm *t, uint8_t byte)
{
    if (is_tdv(t))
    {
        rt_tdv_execute(t, byte);
    }
    else
    {
        rt_vt_execute(t, byte);
    }
}

static void print(RtTerm *t, uint32_t codepoint)
{
    if (is_tdv(t))
    {
        rt_tdv_print(t, codepoint);
    }
    else
    {
        rt_vt_print(t, codepoint);
    }
}

static void add_intermediate(Parser *p, uint8_t byte)
{
    if (p->inter_count < RT_MAX_INTER)
    {
        p->inter[p->inter_count] = byte;
        p->inter_count++;
    }
}

static void start_utf8(RtTerm *t, uint8_t byte)
{
    Parser *p = &t->p;

    if ((byte & 0xE0u) == 0xC0u)
    {
        p->utf8 = byte & 0x1Fu;
        p->utf8_left = 1;
    }
    else if ((byte & 0xF0u) == 0xE0u)
    {
        p->utf8 = byte & 0x0Fu;
        p->utf8_left = 2;
    }
    else if ((byte & 0xF8u) == 0xF0u)
    {
        p->utf8 = byte & 0x07u;
        p->utf8_left = 3;
    }
    else
    {
        print(t, 0xFFFDu);
        return;
    }
    p->state = PS_UTF8;
}

static void ground(RtTerm *t, uint8_t byte)
{
    if ((byte >= 0x20u) && (byte <= 0x7Eu))
    {
        print(t, byte);
    }
    else if ((byte == 0x9Bu) && t->sw.extended)
    {
        clear_sequence(&t->p);
        t->p.state = PS_CSI;
    }
    else if (byte >= 0x80u)
    {
        start_utf8(t, byte);
    }
    else
    {
        execute(t, byte);
    }
}

static void utf8_byte(RtTerm *t, uint8_t byte)
{
    Parser *p = &t->p;

    if ((byte & 0xC0u) != 0x80u)
    {
        p->state = PS_GROUND;
        print(t, 0xFFFDu);
        rt_parse(t, byte);
        return;
    }
    p->utf8 = (p->utf8 << 6u) | (byte & 0x3Fu);
    p->utf8_left--;
    if (p->utf8_left == 0)
    {
        p->state = PS_GROUND;
        print(t, p->utf8);
    }
}

static void dispatch_escape(RtTerm *t, uint8_t byte)
{
    t->p.state = PS_GROUND;
    if (is_tdv(t))
    {
        rt_tdv_escape(t, byte);
    }
    else
    {
        rt_vt_escape(t, byte);
    }
}

static void dispatch_csi(RtTerm *t, uint8_t byte)
{
    t->p.state = PS_GROUND;
    if (is_tdv(t))
    {
        rt_tdv_csi(t, byte);
    }
    else
    {
        rt_vt_csi(t, byte);
    }
}

static void start_string(RtTerm *t, uint8_t byte, ParseState state)
{
    t->p.state = state;
    t->p.string_kind = byte;
    t->p.text_length = 0u;
    t->p.push_key = -1;
    t->p.push_high = -1;
}

static void dispatch_osc(RtTerm *t)
{
    Parser *p = &t->p;
    size_t at = 0u;
    int number = 0;

    p->text[p->text_length] = 0u;
    while ((at < p->text_length) && (p->text[at] >= '0') && (p->text[at] <= '9') && (number < 1000))
    {
        number = (number * 10) + (p->text[at] - '0');
        at++;
    }
    if ((p->text[at] == ';') && (at > 0u) && ((number == 0) || (number == 2)))
    {
        if (t->cb.title != NULL)
        {
            t->cb.title(t->cb.ctx, (const char *)&p->text[at + 1u]);
        }
    }
    else if (!((p->text[at] == ';') && (number == 1))) /* icon name: nothing to show it in, as TS */
    {
        rt_report(t, "OSC");
    }
}

/* 2215 7.5 and 7.9.2. A string that breaks a rule loads nothing. */
static void load_push_key(RtTerm *t)
{
    Parser *p = &t->p;

    if ((p->text_length < 3u) || (p->push_high >= 0) || (p->push_key < 1))
    {
        rt_report(t, "DCS P incomplete");
        return;
    }
    size_t length = p->text_length - 3u;

    if (rt_term_set_push_key(t, p->push_key, &p->text[3], length) == 0)
    {
        t->push_loads++;
    }
}

/*
 * One byte of DCS L n s ST, the firmware of the TDV 2200/9 S at 8B9E. n is 1 to 4. What follows a
 * wrong n is ordinary input; a byte other than ESC after s is taken and ends the string.
 */
static void lamp_byte(RtTerm *t, uint8_t byte)
{
    Parser *p = &t->p;

    if ((p->text_length >= 3u) || ((p->text_length == 1u) && ((byte < '1') || (byte > '4'))))
    {
        p->state = PS_GROUND;
        rt_report(t, "DCS L error");
        return;
    }
    p->text[p->text_length] = byte;
    p->text_length++;
}

/* The end of DCS L n s: s 0 off, 1 on, 2 blinking, any other nothing (8BBD to 8BDC). */
static void load_lamp(RtTerm *t)
{
    static const RtLampState k_states[3] = {RT_LAMP_OFF, RT_LAMP_ON, RT_LAMP_BLINK};
    const Parser *p = &t->p;

    if (p->text_length < 3u)
    {
        rt_report(t, "DCS L incomplete");
        return;
    }
    if ((p->text[2] >= '0') && (p->text[2] <= '2'))
    {
        rt_set_lamp(t, p->text[1] - '1', k_states[p->text[2] - '0']);
    }
}

static void dispatch_string(RtTerm *t, ParseState state)
{
    Parser *p = &t->p;
    char name[] = "DCS ?";

    if (state == PS_OSC)
    {
        dispatch_osc(t);
    }
    else if ((state == PS_STRING) && is_tdv(t) && (p->string_kind == '^'))
    {
        t->message_shown = true;
    }
    else if (state == PS_STRING)
    {
        rt_report(t, (p->string_kind == '^') ? "PM" : (p->string_kind == 'X') ? "SOS" : "APC");
    }
    else if (is_tdv(t) && (p->text_length > 0u) && (p->text[0] == 'P'))
    {
        load_push_key(t);
    }
    else if (is_tdv(t) && (p->text_length > 0u) && (p->text[0] == 'L'))
    {
        load_lamp(t);
    }
    else if (p->text_length == 0u)
    {
        rt_report(t, "DCS empty");
    }
    else
    {
        name[4] = (char)(((p->text[0] >= 0x20u) && (p->text[0] <= 0x7Eu)) ? p->text[0] : '?');
        rt_report(t, name);
    }
}

static int hex_value(uint8_t byte)
{
    if ((byte >= '0') && (byte <= '9'))
    {
        return byte - '0';
    }
    if ((byte >= 'A') && (byte <= 'F'))
    {
        return byte - 'A' + 10;
    }
    if ((byte >= 'a') && (byte <= 'f'))
    {
        return byte - 'a' + 10;
    }
    return -1;
}

/*
 * One byte of DCS P. The text holds P, the two digits of the key number, then the key's bytes.
 * Returns false when the byte breaks a rule of 2215 7.9.2.
 */
static bool push_byte(Parser *p, uint8_t byte)
{
    int value = hex_value(byte);

    if (p->text_length < 3u)
    {
        if ((value < 0) || (value > 9))
        {
            return false;
        }
        p->text[p->text_length] = byte;
        p->text_length++;
        if (p->text_length == 3u)
        {
            p->push_key = ((p->text[1] - '0') * 10) + (p->text[2] - '0');
            return (p->push_key >= 1) && (p->push_key <= RT_PUSH_KEYS);
        }
        return true;
    }
    if (value < 0)
    {
        return false;
    }
    if (p->push_high < 0)
    {
        p->push_high = value;
        return (p->text_length - 3u) < rt_term_push_capacity(p->push_key);
    }
    p->text[p->text_length] = (uint8_t)((p->push_high << 4u) | value);
    p->text_length++;
    p->push_high = -1;
    return true;
}

static void string_byte(RtTerm *t, uint8_t byte)
{
    Parser *p = &t->p;

    if ((p->state == PS_DCS) && is_tdv(t) && (p->text_length > 0u) && (p->text[0] == 'L'))
    {
        lamp_byte(t, byte);
        return;
    }
    if ((byte == 0x9Cu) || ((byte == 0x07u) && (p->state == PS_OSC)))
    {
        ParseState state = p->state;

        p->state = PS_GROUND;
        dispatch_string(t, state);
        return;
    }
    if ((p->state == PS_DCS) && is_tdv(t) && (p->text_length > 0u) && (p->text[0] == 'P'))
    {
        if (!push_byte(p, byte))
        {
            p->state = PS_GROUND; /* 2215 7.9.2: what follows is ordinary input */
            rt_report(t, "DCS P error");
        }
        return;
    }
    if ((p->state == PS_STRING) && is_tdv(t) && (p->string_kind == '^'))
    {
        rt_tdv_message_byte(t, byte);
        return;
    }
    if ((p->text_length + 1u) < RT_STRING_MAX)
    {
        p->text[p->text_length] = byte;
        p->text_length++;
    }
}

static void escape_byte(RtTerm *t, uint8_t byte)
{
    Parser *p = &t->p;
    ParseState from = p->string_state;

    p->string_state = PS_GROUND;
    if (byte == '\\')
    {
        p->state = PS_GROUND;
        if (from != PS_GROUND)
        {
            dispatch_string(t, from);
        }
        return; /* ST where no string is open is ignored (2215 8.5) */
    }
    if ((from == PS_STRING) && (t->model == RT_MODEL_TDV2200) && (p->string_kind == '^'))
    {
        /* Inside the privacy message the TDV 2200/9 S drops the ESC and takes the byte after it
           as message text again (U93 28F8): only ESC \ ends the message. */
        p->state = PS_STRING;
        p->string_state = PS_GROUND;
        rt_tdv_message_byte(t, byte);
        return;
    }
    if (from != PS_GROUND)
    {
        if ((from == PS_STRING) && is_tdv(t) && (p->string_kind == '^'))
        {
            rt_tdv_message_end(t);
        }
        rt_report(t, "string without ST");
    }
    if (byte == '[')
    {
        clear_sequence(p);
        p->state = PS_CSI;
    }
    else if ((byte == ']') && !is_tdv(t))
    {
        start_string(t, byte, PS_OSC); /* the title, for the program */
    }
    else if (byte == 'P')
    {
        start_string(t, byte, PS_DCS);
    }
    /* The TDV 2200/9 S has only ESC ^ (the privacy message) of these: ESC ] a, ESC X a and
       ESC _ a show the a (src/shared/spec/tdv2200/host-sequences.json, state B), so for it they are
       ESC sequences of two bytes (rt_tdv_escape). */
    else if ((byte == '^') || (((byte == '_') || (byte == 'X')) && !is_tdv(t)))
    {
        start_string(t, byte, PS_STRING);
        if ((byte == '^') && is_tdv(t))
        {
            rt_tdv_message_start(t);
        }
    }
    else if ((byte >= 0x20u) && (byte <= 0x2Fu))
    {
        add_intermediate(p, byte);
        p->state = PS_ESC_INTER;
    }
    else if ((byte >= 0x30u) && (byte <= 0x7Eu))
    {
        dispatch_escape(t, byte);
    }
    else
    {
        p->state = PS_GROUND;
        if (byte < 0x20u)
        {
            execute(t, byte);
        }
    }
}

static void escape_inter_byte(RtTerm *t, uint8_t byte)
{
    /* The TDV: ESC with one byte of 20h to 2Fh is the whole sequence unless the next byte
       completes it (rt_tdv_escape_takes); else that byte is one of its own. */
    if (is_tdv(t) && (t->p.inter_count == 1) && !rt_tdv_escape_takes(t->p.inter[0], byte))
    {
        t->p.state = PS_GROUND;
        rt_parse(t, byte);
        return;
    }
    if ((byte >= 0x20u) && (byte <= 0x2Fu))
    {
        add_intermediate(&t->p, byte);
    }
    else if ((byte >= 0x30u) && (byte <= 0x7Eu))
    {
        dispatch_escape(t, byte);
    }
    else
    {
        t->p.state = PS_GROUND;
        if (byte < 0x20u)
        {
            execute(t, byte);
        }
    }
}

static void add_digit(RtTerm *t, uint8_t byte)
{
    Parser *p = &t->p;

    if (p->count == 0)
    {
        p->count = 1;
        p->params[0] = 0;
    }
    int value = (p->params[p->count - 1] * 10) + (byte - '0');

    if (is_tdv(t) && (p->marker == 0u) && (value > TDV_PARAM_MAX))
    {
        p->state = PS_CSI_IGNORE;
        return;
    }
    p->params[p->count - 1] = (value > RT_PARAM_LIMIT) ? RT_PARAM_LIMIT : value;
}

static void add_separator(RtTerm *t)
{
    Parser *p = &t->p;
    int limit = is_tdv(t) ? TDV_PARAMS : RT_MAX_PARAMS;

    if (p->count == 0)
    {
        p->count = 1;
        p->params[0] = 0;
    }
    if (p->count == limit)
    {
        p->state = PS_CSI_IGNORE;
        return;
    }
    p->params[p->count] = 0;
    p->count++;
}

/* A control code inside a sequence. VT100: carried out, CAN and SUB end the sequence.
 * TDV: the sequence is ignored (2215 7.9.3). */
static void csi_control(RtTerm *t, uint8_t byte)
{
    if (is_tdv(t))
    {
        t->p.state = PS_GROUND;
        rt_report(t, "CSI broken by a control code");
        return;
    }
    if ((byte == 0x18u) || (byte == 0x1Au))
    {
        t->p.state = PS_GROUND;
        return;
    }
    execute(t, byte);
}

static void csi_byte(RtTerm *t, uint8_t byte)
{
    Parser *p = &t->p;

    if (byte < 0x20u)
    {
        csi_control(t, byte);
    }
    else if (p->state == PS_CSI_IGNORE)
    {
        if ((byte >= 0x40u) && (byte <= 0x7Eu))
        {
            p->state = PS_GROUND;
            rt_report_sequence(t, "CSI limit", byte);
        }
    }
    else if ((byte >= 0x40u) && (byte <= 0x7Eu))
    {
        dispatch_csi(t, byte);
    }
    else if ((byte >= 0x20u) && (byte <= 0x2Fu))
    {
        add_intermediate(p, byte);
        p->state = PS_CSI_INTER;
    }
    else if ((p->state == PS_CSI) && (byte >= '0') && (byte <= '9'))
    {
        add_digit(t, byte);
    }
    else if ((p->state == PS_CSI) && (byte == ';'))
    {
        add_separator(t);
    }
    else if ((p->state == PS_CSI) && (byte >= 0x3Cu) && (byte <= 0x3Fu) && (p->count == 0) &&
             (p->marker == 0u))
    {
        p->marker = byte;
    }
    else
    {
        p->state = PS_CSI_IGNORE;
    }
}

static void start_escape(RtTerm *t)
{
    Parser *p = &t->p;

    if (is_tdv(t) && !t->sw.extended)
    {
        /* 2215 3.1: only ESC Q counts; the ESC of anything else is ignored. */
        p->string_state = PS_GROUND;
    }
    else if ((p->state == PS_OSC) || (p->state == PS_DCS) || (p->state == PS_STRING))
    {
        p->string_state = p->state;
    }
    else
    {
        p->string_state = PS_GROUND;
    }
    clear_sequence(p);
    p->state = PS_ESC;
}

/*
 * The byte after ESC while the Extended Control switch is off, 2215 3.1, 7.9.2 and 8.5: ESC Q
 * turns it on, the ESC of anything else is ignored. (7.9.1 prints "ESC 0"; the three other
 * places print "ESC Q".)
 */
static void escape_2115(RtTerm *t, uint8_t byte)
{
    t->p.state = PS_GROUND;
    if (byte == 'Q')
    {
        rt_tdv_set_extended(t, true);
        return;
    }
    rt_parse(t, byte);
}

/* 2215 7.9.2: what follows a privacy message waits in the receive buffer for the CLEAR key. */
static void keep_waiting(RtTerm *t, uint8_t byte)
{
    if (t->waiting_count == sizeof t->waiting)
    {
        rt_report(t, "byte lost behind a privacy message");
        return;
    }
    t->waiting[t->waiting_count] = byte;
    t->waiting_count++;
}

void rt_parse(RtTerm *t, uint8_t byte)
{
    if (t->message_shown || t->print_waiting)
    {
        keep_waiting(t, byte);
        return;
    }
    if (t->relay_on)
    {
        rt_tdv_relay_byte(t, byte); /* CSI 5 i: the terminal is a wire to the printer */
        return;
    }
    if (t->dle_left > 0)
    {
        rt_tdv_dle_byte(t, byte);
        return;
    }
    if (t->tek4014_on)
    {
        uint8_t reply[5];

        switch (rt_tek4014_feed(&t->tek4014, byte, reply))
        {
        case RT_TEK4014_REPLY:
            if (t->cb.send != NULL)
            {
                t->cb.send(t->cb.ctx, reply, sizeof reply);
            }
            break;
        case RT_TEK4014_BELL:
            if (t->cb.bell != NULL)
            {
                t->cb.bell(t->cb.ctx);
            }
            break;
        case RT_TEK4014_LEAVE:
            t->tek4014_on = false;
            break;
        default:
            break;
        }
        return;
    }
    if (t->board_mode && t->board.pen_waiting)
    {
        /* board loop 1F1C reads no host bytes while the pen waits: held, read after the hit */
        if (t->pen_hold_count < sizeof t->pen_hold)
        {
            t->pen_hold[t->pen_hold_count++] = byte;
        }
        else
        {
            t->pen_hold_dropped++;
        }
        return;
    }
    if (t->board_mode)
    {
        /* graphics mode: every byte to the board until CAN (U32 97A9, 97BF) */
        if ((byte & 0x7Fu) == 0x18u)
        {
            t->board_mode = false;
            t->board_esc = 0;
            return;
        }
        rt_tdv_board_byte(t, byte);
        return;
    }
    if (is_tdv(t) && (byte >= 0x80u))
    {
        /* The 9 S drops bit 7 of every byte (receive routine U93 2320, Ghidra 10-DEC-2026,
           ghidra-command-lists.md open case 2); what follows depends on Graphic Rendition (set-up
           byte 5F24), not on Extended Control. SGR (state B): the 7-bit byte as received
           (B-high-*: C1 shows A, 9B 43 42 is ESC C B; 80, 81, 8E, FF show nothing). ATTR
           (state A): a control below 20h as received, 7Fh nothing, and 20h-7Eh go through the
           SO mapping 25F2 to an attribute cell (A-high-*: A0h stores 12/0F, C1h 11/0F). */
        byte &= 0x7Fu;
        if ((t->sw.grm == RT_GRM_ATTR) && (t->p.state == PS_GROUND) && (byte >= 0x20u) &&
            (byte <= 0x7Eu))
        {
            rt_tdv_attribute(t, byte);
            return;
        }
    }
    if (t->next_is_char)
    {
        t->next_is_char = false; /* set by ESC A to ESC L (tdv2200.c) */
        if (byte < 0x20u)
        {
            rt_tdv_print(t, byte);
            return;
        }
    }
    if ((byte == 0x1Bu) && is_tdv(t) && (t->sw.grm == RT_GRM_ATTR) && t->so_active)
    {
        return; /* 2215 4.2.3: ESC between SO and SI is ignored */
    }
    if (byte == 0x1Bu)
    {
        start_escape(t);
        return;
    }
    switch (t->p.state)
    {
    case PS_GROUND:
        ground(t, byte);
        break;
    case PS_ESC:
        if (is_tdv(t) && !t->sw.extended)
        {
            escape_2115(t, byte);
        }
        else
        {
            escape_byte(t, byte);
        }
        break;
    case PS_ESC_INTER:
        escape_inter_byte(t, byte);
        break;
    case PS_CSI:
    case PS_CSI_INTER:
    case PS_CSI_IGNORE:
        csi_byte(t, byte);
        break;
    case PS_OSC:
    case PS_DCS:
    case PS_STRING:
        string_byte(t, byte);
        break;
    case PS_UTF8:
        utf8_byte(t, byte);
        break;
    default:
        t->p.state = PS_GROUND;
        break;
    }
}
