/*
 * tdv2200.c - the TDV 2200/9 S (SINTRAN terminal type 93): control codes, characters, ESC.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include <string.h>

#include "term_internal.h"

/* Font bank of each character set, CHARSET_TYPE_TO_FONTNUM of TS. */
static const uint8_t k_set_font[10] = {0u, 2u, 3u, 2u, 2u, 0u, 2u, 0u, 2u, 4u};

void rt_tdv_erase_page(RtTerm *t)
{
    rt_blank_rows(t, 0, t->rows - 1);
    rt_vt_home(t);
}

static void log_row(RtTerm *t);

/* 2215 4.2.8: on the bottom line the page rolls, or nothing happens. Log mode prints the row
   first (U93 257F calls U32 9587 before it moves). */
static void line_feed(RtTerm *t)
{
    Area area;

    log_row(t);
    /* ND-1200 5.33 in a work area with Origin Mode: on its last line the area scrolls in scroll
       mode, and in page mode "the sequence is ignored". */
    if (rt_tdv_bounded(t, &area))
    {
        if (t->row < area.bottom)
        {
            rt_move_to(t, t->row + 1, t->col);
        }
        else if (!t->sw.page_mode)
        {
            rt_tdv_roll_area(t, &area, true);
        }
        return;
    }
    if (t->row == t->bottom)
    {
        if (!t->sw.page_mode)
        {
            rt_roll_up(t, t->top, t->bottom);
        }
    }
    else if (t->row < (t->rows - 1))
    {
        rt_move_to(t, t->row + 1, t->col);
    }
}

/* The margin bell, after every character written (U32 94C8 -> 9542): it rings when the character
   was written in the 72nd position of a single-width line and the Margin Bell switch is on.
   Measured on the TDV 2200/9 S firmware on 23 December 2026 (RetroCore Tdv2200MarginBellTests): one
   ring on the 72nd character, none after CSI 54 h. A double-width line is not built: the 2215
   manual 7.8.7 says position 32 and the 2200 firmware notes cell 65, neither measured (RetroTerm
   BUGS.md B85). The Bell set-up Off stops it too (2215 4.2.2). */
static void margin_bell(RtTerm *t)
{
    if (t->sw.bell_off || !t->margin_bell || (t->col != 71) || (rt_last_col(t, t->row) < (t->cols - 1)))
    {
        return;
    }
    if (t->cb.bell != NULL)
    {
        t->cb.bell(t->cb.ctx);
    }
}

/* Cursor right, also after a character is written (2215 4.2.7 and 4.2.8). */
static void cursor_right(RtTerm *t)
{
    if (t->col < rt_last_col(t, t->row))
    {
        rt_move_to(t, t->row, t->col + 1);
        return;
    }
    bool at_end = (t->row == t->bottom) || (t->row == (t->rows - 1));

    if (!t->sw.end_wrap || (t->sw.page_mode && at_end))
    {
        return;
    }
    line_feed(t);
    rt_move_to(t, t->row, 0);
}

/* 2215 4.2.6. */
static void cursor_left(RtTerm *t)
{
    Area area;

    /* ND-1200 5.2 BS in a work area with Origin Mode: "If the cursor is in the first column it
       will remain static or move to the last position on the previous line, depending on the
       Beginning of Line Wrap switch. If the cursor is in the home position, it will remain
       static." The columns count from the corner. */
    if (rt_tdv_bounded(t, &area))
    {
        if (t->col > area.left)
        {
            rt_move_to(t, t->row, t->col - 1);
        }
        else if (t->sw.begin_wrap && (t->row > area.top))
        {
            rt_move_to(t, t->row - 1, area.right);
        }
        return;
    }
    if (t->col > 0)
    {
        rt_move_to(t, t->row, t->col - 1);
    }
    else if (t->sw.begin_wrap && (t->row > 0))
    {
        rt_move_to(t, t->row - 1, t->cols - 1);
    }
}

/* SO and SI, 2215 4.2.3. */
static void shift_code(RtTerm *t, bool out)
{
    if (t->sw.grm != RT_GRM_SGR)
    {
        t->so_active = out;
    }
    else if (!out)
    {
        t->active_set = 0; /* ND-1200: SI ends ESC n and ESC o (ND-12054-1 5.68) */
    }
}

static void clear_lamps(RtTerm *t)
{
    if (t->tdv.cll == 1)
    {
        return; /* KEY: only the CLEAR key puts the lamps out */
    }
    for (int lamp = 0; lamp < 3; lamp++)
    {
        rt_set_lamp(t, lamp, RT_LAMP_OFF);
    }
}

static void set_video(RtTerm *t, bool on)
{
    if (t->video_on != on)
    {
        t->video_on = on;
        if (t->cb.lamps != NULL)
        {
            t->cb.lamps(t->cb.ctx);
        }
    }
}

/* Control codes that move or roll. Returns false for any other code. */
static bool execute_movement(RtTerm *t, uint8_t control)
{
    switch (control)
    {
    case 0x08:
        cursor_left(t);
        return true;
    case 0x09:
        /* With the Extended Control switch off HT does nothing: measured, host-sequences.json
           A-tab-plain (HT A HT B puts A in column 0 and B in column 1). */
        if (t->sw.extended)
        {
            rt_tab_forward(t);
        }
        return true;
    case 0x0A:
        line_feed(t);
        return true;
    case 0x0B:
        rt_move_to(t, t->row + 1, t->col);
        return true;
    case 0x0C:
        log_row(t); /* U93 259A: 9587, then the roll */
        rt_roll_up(t, t->top, t->bottom);
        return true;
    case 0x0D:
    {
        Area area;

        /* ND-1200 5.9: "position 1 of the current line", from the corner with Origin Mode */
        rt_move_to(t, t->row, rt_tdv_bounded(t, &area) ? area.left : 0);
        if (t->sw.cr_is_crlf)
        {
            line_feed(t);
        }
        return true;
    }
    case 0x10:
        t->dle_left = 2;
        return true;
    case 0x17:
        rt_roll_down(t, t->top, t->bottom);
        return true;
    case 0x18:
        cursor_right(t);
        return true;
    case 0x1C:
        rt_move_to(t, t->row - 1, t->col);
        return true;
    case 0x1D:
        rt_vt_home(t);
        return true;
    default:
        return false;
    }
}

/* 2215 8.4. Codes that are not in that table are ignored by the terminal. */
void rt_tdv_execute(RtTerm *t, uint8_t control)
{
    if (execute_movement(t, control))
    {
        return;
    }
    switch (control)
    {
    case 0x02:
    case 0x03:
        set_video(t, control == 0x03u);
        break;
    case 0x04:
        rt_blank(t, t->row, 0, t->cols - 1);
        rt_move_to(t, t->row, 0);
        break;
    case 0x05:
    case 0x06:
        rt_set_lamp(t, control - 0x05, RT_LAMP_ON);
        break;
    case 0x07:
        if (!t->sw.bell_off && (t->cb.bell != NULL)) /* Bell set-up 5F16 (2508) */
        {
            t->cb.bell(t->cb.ctx);
        }
        break;
    case 0x0E:
    case 0x0F:
        shift_code(t, control == 0x0Eu);
        break;
    case 0x15:
        rt_set_lamp(t, 2, RT_LAMP_ON);
        break;
    case 0x16:
        clear_lamps(t);
        break;
    case 0x19:
        rt_tdv_erase_page(t);
        break;
    case 0x1F:
        /* US with the board fitted (U93 26FA, set-up byte 0Bh = G): US goes to the board and
           every host byte after it, until CAN (U32 97A9, 97BF; ghidra-command-lists.md open
           case 1, and emu-tdv2200-9 answers 1-3). Without the board US is ignored. */
        if ((t->model == RT_MODEL_TDV2200) && t->sw.graphics_board)
        {
            t->board_mode = true;
            rt_tdv_board_byte(t, control);
        }
        break;
    default:
        break;
    }
}

/*
 * A host byte in graphics mode: the main board sends it to the board with bit 7 dropped (U32
 * 97A9). On the board: ESC FF erases its picture and, through board code 84h, the text screen
 * too (U61 02DB, main board U32 9754; emu-tdv2200-9 answer 6, measured); ESC ` to ESC z pick a
 * line pattern (board 03BC); everything else goes to the Tektronix decoder (rt_tek.h), and what it
 * leaves in its alpha mode is the board's own text (rt_td720_text). The board's other ESC
 * sequences are not built.
 */
/* ESC " 17 h: who the board is, and the report end bytes (board 04F3, text at 0EFE). As the real
   firmware sends it to the host (RetroCore Tdv2200GraphicsLinkTests, and the NOTIS-BG recording
   in NDInsight ND-210793/captures/2026-12-04). */
static void board_identity(RtTerm *t)
{
    static const char k_text[] =
        "TD720 FW067 V1.4 (C) Copyright Digital Engineering, Inc. 1984";

    rt_send(t, k_text);
    for (int i = 0; (i < 2) && (t->cb.send != NULL); i++)
    {
        if (t->board.report_end[i] != 0xFFu)
        {
            t->cb.send(t->cb.ctx, &t->board.report_end[i], 1u);
        }
    }
    t->board.skip_text = true; /* 080B */
}

/* The board's ESC reader: ESC FF erases, ESC SUB starts the light pen or the cross-hair, ESC "
   and ESC / with numbers and a final are board sequences, ESC ` to ESC z a line pattern. */
static void board_escape(RtTerm *t, uint8_t byte)
{
    if ((t->board_esc == 2) || (t->board_esc == 3))
    {
        if ((byte >= '0') && (byte <= '9'))
        {
            if (t->board_count == 0)
            {
                t->board_count = 1;
            }
            int *const n = &t->board_params[t->board_count - 1];

            *n = (*n > 9999) ? *n : ((*n * 10) + (byte - '0'));
            return;
        }
        if (byte == ';')
        {
            t->board_count = (t->board_count == 0) ? 2 : t->board_count + 1;
            t->board_count = (t->board_count > RT_TD720_PARAMS) ? RT_TD720_PARAMS : t->board_count;
            return;
        }
        const bool slash = (t->board_esc == 3);

        t->board_esc = 0;
        if (!slash && (byte == 'h') && (t->board_params[0] == 17))
        {
            board_identity(t);
        }
        else if (slash && (byte == 'f'))
        {
            /* ESC / f: the cross-hair to the text point (board 0344) */
            t->board.cross_x = t->board.text_x;
            t->board.cross_y = t->board.text_y;
        }
        else if ((byte >= 0x40u) && !slash)
        {
            (void)rt_td720_sequence(&t->board, t->board_params, t->board_count, byte);
        }
        else if ((byte >= 0x40u) && (byte == 'd'))
        {
            /* ESC / n d: the writing mode, 0 draw, 1 erase, 2 invert; 3 and up ignored (board
               02FC -> 0351 -> 07E9, as the C# reads it) */
            (void)rt_td720_set_writing_mode(&t->board, t->board_params[0]);
        }
        else if (byte >= 0x40u)
        {
            /* ESC / numbers a, b, c: define a host line pattern (board 0318-0343) */
            (void)rt_td720_define_pattern(&t->board, byte, t->board_params, t->board_count);
        }
        else
        {
            /* not a final: the sequence is dropped */
        }
        return;
    }
    t->board_esc = 0;
    switch (byte)
    {
    case 0x0C:
        rt_td720_clear(&t->board);
        rt_tdv_erase_page(t);
        break;
    case 0x1A:
        if (!rt_td720_start_pen(&t->board))
        {
            rt_td720_start_cross(&t->board);
        }
        break;
    case '"':
    case '/':
        /* ESC " numbers final and ESC / numbers final: the board's parameter sequences (04FF
           keeps ten numbers, a missing one 0) */
        t->board_esc = (byte == '"') ? 2 : 3;
        t->board_count = 0;
        memset(t->board_params, 0, sizeof t->board_params);
        break;
    default:
        (void)rt_td720_select_pattern(&t->board, byte); /* other finals: not built */
        break;
    }
}

/* F059: after a reply the board drops bytes (080B). Its text loop drops 20h-7Eh and ends the
   skip on any other byte (0140-014D); its drawing reader skips every byte of 20h and up and
   XON and XOFF, and ends it on another control byte (0D17-0D25). Returns true when dropped. */
static bool board_skips(RtTerm *t, uint8_t byte)
{
    if (!t->board.skip_text)
    {
        return false;
    }
    if (t->tek.mode != RT_TEK_ALPHA)
    {
        if (byte >= 0x20u)
        {
            return true;
        }
        t->board.skip_text = (byte == 0x11u) || (byte == 0x13u);
        return t->board.skip_text;
    }
    if ((byte < 0x20u) || (byte >= 0x7Fu))
    {
        t->board.skip_text = false;
        return false;
    }
    return true;
}

void rt_tdv_board_byte(RtTerm *t, uint8_t byte)
{
    byte &= 0x7Fu;
    if (t->board.cross_active)
    {
        uint8_t reply[RT_TD720_REPORT_MAX];
        const int length = rt_td720_cross_host(&t->board, byte, reply);

        if ((length > 0) && (t->cb.send != NULL))
        {
            t->cb.send(t->cb.ctx, reply, (size_t)length);
        }
        if (!t->board.cross_active)
        {
            (void)rt_tek_feed(&t->tek, 0x1Fu, rt_td720_point, &t->board); /* alpha (0280) */
        }
        return;
    }
    if (board_skips(t, byte))
    {
        return;
    }
    if (t->board_esc != 0)
    {
        board_escape(t, byte);
        return;
    }
    if (byte == 0x1Bu)
    {
        t->board_esc = 1;
        return;
    }
    if (!rt_tek_feed(&t->tek, byte, rt_td720_point, &t->board) && (t->tek.mode == RT_TEK_ALPHA))
    {
        (void)rt_td720_text(&t->board, byte); /* the board's own text (00FA-0146) */
    }
}

/* Cursor Load, 2215 8.4 and 7.9.1: line 0 to 24, column 0 to 79, else ignored. */
void rt_tdv_dle_byte(RtTerm *t, uint8_t byte)
{
    t->dle_left--;
    if (t->dle_left == 1)
    {
        t->dle_line = byte;
    }
    else if ((t->dle_line < t->rows) && (byte < t->cols))
    {
        rt_move_to(t, t->dle_line, byte);
    }
    else
    {
        rt_report(t, "DLE out of range");
    }
}

/* Attribute character: the three top bits of Y say which rendition, 2215 figure 4.1. */
/*
 * The stored bytes of an attribute cell, by the 9 S firmware (U93 25F2, read in Ghidra
 * 10-DEC-2026; ghidra-command-lists.md, open case 3, in the Tandberg archive kept outside this
 * repository): the byte gives a code by its range, 20h-2Fh 2, 40h-4Fh 1, 50h-5Fh 4, 60h-6Fh
 * 0Fh, 70h-7Eh 0, which is ORed with 10h and stored with page 0Fh (00A9 and 009D). Measured: Y
 * gives 14/0F, B 11/0F, A0h 12/0F, E1h 1F/0F (src/shared/spec/tdv2200/host-sequences.json
 * A-so-y-si, A-so-si, A-high-*). 30h-3Fh go to 2658, which is not read: those keep page and byte 0
 * (unknown).
 */
static void attribute_bytes(RtCell *cell, uint32_t y)
{
    static const uint8_t k_code[6] = {0x02u, 0xFFu, 0x01u, 0x04u, 0x0Fu, 0x00u};
    const uint8_t code = k_code[((y >> 4u) & 0x07u) - 2u];

    if (code != 0xFFu)
    {
        cell->tdv_char = (uint8_t)(code | 0x10u);
        cell->tdv_page = 0x0Fu;
    }
}

void rt_tdv_attribute(RtTerm *t, uint32_t y)
{
    static const uint8_t k_rendition[6] = {RT_ATTR_DIM,       RT_ATTR_BLINK,  RT_ATTR_REVERSE,
                                           RT_ATTR_UNDERLINE, RT_ATTR_HIDDEN, 0u};
    RtCell *cell = rt_cell_at(t, t->row, t->col);

    *cell = (RtCell){.codepoint = 0x20u,
                     .field = (uint8_t)(1u | k_rendition[((y >> 4u) & 0x07u) - 2u])};
    attribute_bytes(cell, y);
    t->fields_dirty = true;
    rt_touch(t, t->row);
    margin_bell(t); /* a mark goes through 94C8 like a character */
    cursor_right(t);
}

/* Font and alternate set of the next character; a single shift is used up. */
static void choose_font(RtTerm *t, RtCell *cell)
{
    int set = t->sets[t->active_set];

    if (t->single_shift >= 10)
    {
        cell->alt_set = (uint8_t)(t->single_shift - 10);
    }
    else if (t->single_shift != 0)
    {
        set = t->sets[t->single_shift];
    }
    if ((t->single_shift != 0) && (cell->codepoint == 0x20u))
    {
        set = 0; /* 2215 8.5: a space from the second or third set is a space */
        cell->alt_set = 0u;
    }
    t->single_shift = 0;
    cell->font = k_set_font[set];
    if ((cell->font == 0u) && (cell->alt_set == 0u) && (t->sw.national != RT_NATIONAL_ASCII))
    {
        cell->font = (uint8_t)(4 + (int)t->sw.national);
    }
}

/* SS3 takes 30 to 4F, SS2 and NDSS 21 to 7E, 2215 8.5 and ND-1200 5.54. The 2200/9 S SS3 also
   takes 50 to 6F when Graphic Rendition is not Attr. (U93 28D1; measured: ESC O a is stored 11,
   src/shared/spec/tdv2200/host-sequences.json B-esc-4F). */
static bool shift_accepts(const RtTerm *t, uint32_t codepoint)
{
    if ((t->single_shift == 0) || (codepoint == 0x20u))
    {
        return true;
    }
    if (t->single_shift == 3)
    {
        const uint32_t top = (t->sw.grm != RT_GRM_ATTR) ? 0x6Fu : 0x4Fu;

        return (codepoint >= 0x30u) && (codepoint <= top);
    }
    return (codepoint >= 0x21u) && (codepoint <= 0x7Eu);
}

/* Rendition of a written character; a wide line shows none (2215 7.8.5). */
static uint16_t write_attrs(const RtTerm *t)
{
    if (t->sizes[t->screen][t->row] != RT_LINE_SINGLE)
    {
        return 0u;
    }
    if (t->tdv.neutral)
    {
        return t->screens[t->screen][t->row][t->col].attrs; /* SGR 50 */
    }
    if (t->sw.grm == RT_GRM_UNDERLINE)
    {
        return t->so_active ? rt_tdv_underline_attrs(t) : 0u;
    }
    return t->attrs;
}

static uint8_t national_column(const RtTerm *t);

/*
 * The two bytes the TDV 2200/9 S stores for a printed character, measured
 * (src/shared/spec/tdv2200/host-sequences.json):
 *  - the 16 national positions # $ % & ' @ [ \ ] ^ _ ` { | } ~ are stored as an index into a
 *    second page, attribute bits 40 (A-esc-23 to A-esc-7E): the byte the table at U93 2A2C
 *    has for the position and the national column (U93 2B2C, 2907-2919; the measured cases
 *    are column 0, Norwegian, the factory set-up); a byte with bit 7 set is stored by
 *    its low seven bits, so DB is [ (B-high-DB 02/40). That a [ printed in state B is stored the
 *    same way is inferred from DB; no case prints one;
 *  - after ESC N (SS2) bit 7 is set: ESC N a stores E1 (B-esc-4E; one case, inferred rule);
 *  - after ESC O (SS3) as the firmware's ESC O handler says (below);
 *  - after ESC A to ESC L as select_page says.
 */
static void store_bytes(RtTerm *t, uint32_t codepoint, RtCell *cell)
{
    static const char k_national[] = "#$%&'@[\\]^_`{|}~"; /* the positions of U93 2B2C */
    const uint8_t raw = (uint8_t)((codepoint < 0x100u) ? codepoint : '?');
    const uint8_t byte = (uint8_t)(raw & 0x7Fu);
    const char *at = (byte >= 0x20u) ? strchr(k_national, byte) : NULL;

    cell->tdv_char = byte;
    cell->tdv_page = 0u;
    if ((at != NULL) && (*at != '\0'))
    {
        cell->tdv_char = g_rt_tdv_national_store[at - k_national][national_column(t)];
        cell->tdv_page = 0x40u;
    }
    if (t->single_shift == 2)
    {
        cell->tdv_char = (uint8_t)(cell->tdv_char | 0x80u);
    }
    if ((t->single_shift == 3) && (byte >= 0x30u) && (byte <= 0x6Fu))
    {
        /* ESC O, U93 28D1 (firmware): 30-4F become 80-9F, 50-6F become 00-1F (B-esc-4F, a is
           stored 11). The 50-6F half only with Graphic Rendition not Attr.; in state A ESC O
           is not reached at all (U93 26D2). */
        cell->tdv_char = (uint8_t)((byte < 0x50u) ? (byte + 0x50u) : (byte - 0x50u));
    }
    if (t->next_page != 0u)
    {
        cell->tdv_char = (uint8_t)((uint8_t)(raw - 0x20u) + t->next_char_add);
        cell->tdv_page = t->next_page;
        t->next_page = 0u;
    }
}

void rt_tdv_print(RtTerm *t, uint32_t codepoint)
{
    RtCell cell = {.codepoint = codepoint};

    if ((t->sw.grm == RT_GRM_ATTR) && t->so_active && (codepoint >= 0x20u) && (codepoint <= 0x7Eu))
    {
        rt_tdv_attribute(t, codepoint);
        return;
    }
    if (!shift_accepts(t, codepoint))
    {
        t->single_shift = 0;
        return; /* the manuals: no action */
    }
    const bool paged = t->next_page != 0u; /* ESC A to ESC L before this character */

    store_bytes(t, codepoint, &cell);
    choose_font(t, &cell);
    if (paged)
    {
        cell.font = RT_FONT_PAGE; /* drawn from the ROM by its page and byte (font.c) */
    }
    if (t->insert && (t->col < (t->cols - 1)))
    {
        rt_insert_cells(t, t->row, t->col, 1, t->cols - 1);
    }
    cell.attrs = write_attrs(t);
    cell.fg = t->fg;
    cell.bg = t->bg;
    *rt_cell_at(t, t->row, t->col) = cell;
    t->fields_dirty = true;
    rt_touch(t, t->row);
    margin_bell(t);
    cursor_right(t);
}

/* A change of GRM erases the screen, 2215 4.2.3. */
void rt_tdv_set_grm(RtTerm *t, RtGrm grm)
{
    if (t->sw.grm != grm)
    {
        t->sw.grm = grm;
        t->so_active = false;
        t->attrs = 0u;
        t->tdv.neutral = false;
        rt_blank_rows(t, 0, t->rows - 1);
    }
}

/* Extended Control, 2215 3.1 and 7.9.3: turning it off leaves SGR for ATTR. */
void rt_tdv_set_extended(RtTerm *t, bool on)
{
    t->sw.extended = on;
    if (!on && (t->sw.grm == RT_GRM_SGR))
    {
        rt_tdv_set_grm(t, RT_GRM_ATTR);
    }
}

/* ESC ( n and ESC ) n, sets 0 to 9 as TS. */
static void designate(RtTerm *t, int slot, uint8_t final)
{
    if ((final >= '0') && (final <= '9'))
    {
        t->sets[slot] = final - '0';
    }
    else if (final == 'B')
    {
        t->sets[slot] = 0;
    }
    else
    {
        rt_report_sequence(t, "ESC", final);
    }
}

/* ESC % I, N, S and G: the display character set, as TS and the C# emulator. */
static void national_set(RtTerm *t, uint8_t final)
{
    static const char k_letters[] = "INSG";
    const char *at = strchr(k_letters, final);

    if (at == NULL)
    {
        rt_report_sequence(t, "ESC", final);
        return;
    }
    t->sw.national = (RtNational)(at - k_letters);
    t->national_choice = 0u; /* the national column follows the new choice */
}

/* CSI n U, U93 34F0: 20 puts the set-up choice back (3504), 1 to 16 choose national column
   n - 1 (34FD), 17 and up are dropped (34FA). 0 stores FFh in the firmware (34FD); what the
   terminal then does is not read, so it is reported and not carried out. */
static void national_command(RtTerm *t)
{
    const int n = rt_param(t, 0, 0);

    if (n == 20)
    {
        t->national_choice = 0u;
    }
    else if ((n >= 1) && (n <= 16))
    {
        t->national_choice = (uint8_t)n;
    }
    else if (n == 0)
    {
        rt_report_sequence(t, "CSI", 'U');
    }
    else
    {
        /* dropped, as the firmware */
    }
}

static void escape_intermediate(RtTerm *t, uint8_t final)
{
    uint8_t lead = t->p.inter[0];

    if ((t->p.inter_count == 1) && (lead == '%'))
    {
        national_set(t, final);
    }
    else if ((t->p.inter_count == 1) && (lead >= '(') && (lead <= '+'))
    {
        designate(t, lead - '(', final);
    }
    else if ((t->p.inter_count == 1) && (lead == '#') && (final == '6') &&
             (t->sw.grm == RT_GRM_SGR))
    {
        rt_blank(t, t->row, 39, t->cols - 1); /* 2215 7.8: what is right of 39 is lost */
        for (int col = 0; col < 39; col++)
        {
            rt_cell_at(t, t->row, col)->attrs = 0u; /* 7.8.5: normal rendition only */
        }
        rt_vt_escape(t, final);
    }
    else if ((t->p.inter_count == 1) && (lead == '#') && (final == '5'))
    {
        rt_vt_escape(t, final);
    }
    else
    {
        rt_report_sequence(t, "ESC", final);
    }
}

/*
 * ESC with a byte of 20h to 2Fh. Measured on the TDV 2200/9 S
 * (src/shared/spec/tdv2200/host-sequences.json, state B, ESC SP a to ESC / a): the byte after it is
 * shown, so the sequence ends after two bytes, except ESC # (ESC # a shows nothing; ESC # 6 makes
 * the row double width). The library still takes ESC ( n, ESC ) n, ESC * n, ESC + n and ESC % I N S
 * G (TypeScript and the C# emulator) when the third byte is one of those; whether the firmware has
 * them is not measured.
 */
bool rt_tdv_escape_takes(uint8_t lead, uint8_t byte)
{
    if (lead == '#')
    {
        return true;
    }
    if ((lead >= '(') && (lead <= '+'))
    {
        return ((byte >= '0') && (byte <= '9')) || (byte == 'B');
    }
    if (lead == '%')
    {
        return strchr("INSG", byte) != NULL;
    }
    return false;
}

/* The number of an NDSS code, ND-1200 5.54, or 0. ESC 7 and ESC 8 are NDSC and NDRC. */
static int ndss_number(uint8_t final)
{
    if ((final >= '1') && (final <= '6'))
    {
        return final - '0';
    }
    if ((final >= '9') && (final <= ';'))
    {
        return final - '9' + 7;
    }
    return 0;
}

/*
 * ESC A to ESC L, measured (host-sequences.json B-esc-41 to B-esc-4C, ESC x a, and B-tab-esc-h,
 * ESC H CR): with n = final - A (0 to 11), the next byte b is stored as
 * (b - 20h + 40h * (n mod 4)) AND FFh, with attribute bits 40h * (n / 4 + 1). So a (61) is stored
 * 41, 81, C1, 01 with ESC A to D, attribute 40; E to H the same with 80; I to L with C0; and
 * ESC H CR stores AD with 80. The byte after is a character even when it is a control code
 * (rt_parse, next_is_char).
 */
static void select_page(RtTerm *t, uint8_t final)
{
    const unsigned index = (unsigned)(final - 'A');

    t->next_page = (uint8_t)(((index / 4u) + 1u) << 6u);
    t->next_char_add = (uint8_t)((index % 4u) << 6u);
    t->next_is_char = true;
}

/*
 * "Who are you" (ESC [ c, ESC [ 0 c, ESC Z). The real 9 S gives no answer: its CSI table has no c
 * (U93 3EDB, Ghidra) and ESC Z gives no reply (measured,
 * src/shared/spec/tdv2200/host-sequences.json B-esc-Z). With the switch answers_who on, the TDV
 * 2200 answers as a VT100 does, ESC [ ? 1 ; 2 c, so vttest and other VT programs find a terminal
 * (Ronny, 10 December 2026); off by default, so the terminal is the real one (Ronny, 12 December
 * 2026).
 */
static void who_are_you(RtTerm *t)
{
    if (t->sw.answers_who)
    {
        rt_send(t, "\x1b[?1;2c");
    }
}

/* One piece to the printer; false when it took nothing, and the terminal then waits for CLEAR. */
static bool print_bytes(RtTerm *t, const uint8_t *data, size_t length)
{
    if ((t->cb.print != NULL) && t->cb.print(t->cb.ctx, data, length))
    {
        return true;
    }
    t->print_waiting = true; /* U32 99C6: the firmware retries until the printer takes it */
    return false;
}

/*
 * The national column (RAM 5821): the place of a nationality in the set-up list of Terminal
 * Nationality (5F36: Norwegian 0, Danish 1, Swedish 2, SDS 3, USASCII 4, French 5, German 6,
 * English 7, FAO 8, Swiss 9, Finnish 10, Icelandic 11; firmware findings, set-up table).
 * Power-on copies 5F36 into 5821 (U93 21AF) and CSI 20 U does it again (3504); CSI n U with n
 * 1 to 16 sets n - 1 (34FD). Here the set-up choice is the display set of the switches.
 */
static uint8_t national_column(const RtTerm *t)
{
    static const uint8_t k_column[] = {4u, 0u, 2u, 6u}; /* ASCII, Norwegian, Swedish, German */

    if (t->national_choice != 0u)
    {
        return (uint8_t)(t->national_choice - 1u);
    }
    return k_column[t->sw.national];
}

/*
 * The byte the printer gets for a character stored on page 1 (attribute top bits 1), U32 99E6:
 * 76h is a backslash with national column 0Bh (Icelandic) and a blank with any other; 40h and up
 * is a blank; below 40h the printer table at 9A16 by character and national column.
 */
static uint8_t printer_byte(const RtTerm *t, uint8_t stored)
{
    const uint8_t column = national_column(t);

    if (stored == 0x76u)
    {
        return (column == 0x0Bu) ? (uint8_t)0x5Cu : (uint8_t)0x20u;
    }
    if (stored >= 0x40u)
    {
        return 0x20u;
    }
    return g_rt_tdv_printer[stored][column];
}

/*
 * One cell as print screen sees it, U32 994F-997F: true and the byte to send, or false for a
 * blank. The stored attribute byte (tdv_page) with top bits 2 or 3 is a blank; so are low six
 * bits 0Fh (an attribute mark, stored 0Fh by attribute_bytes). Top bits 1 go through
 * printer_byte; top bits 0 send the stored character, except below 21h or from 80h up.
 */
static bool printed_byte(const RtTerm *t, const RtCell *cell, uint8_t *byte)
{
    const uint8_t top = (uint8_t)(cell->tdv_page >> 6u);

    if ((top >= 2u) || ((cell->tdv_page & 0x3Fu) == 0x0Fu))
    {
        return false;
    }
    if (top == 1u)
    {
        *byte = printer_byte(t, cell->tdv_char);
        return true;
    }
    if ((cell->tdv_char < 0x21u) || (cell->tdv_char >= 0x80u))
    {
        return false;
    }
    *byte = cell->tdv_char;
    return true;
}

/*
 * One host byte while CSI 5 i is in force. The relay ends on exactly ESC [ 4 i (9 S firmware
 * findings, CSI p i), which is not printed; bytes that began to match and then did not are printed
 * after all (2215 firmware read, printer_passthrough_byte 35AE), as RetroTerm's
 * PrinterControllerFilter. A printer that takes nothing holds the host bytes as print screen does.
 */
void rt_tdv_relay_byte(RtTerm *t, uint8_t byte)
{
    static const uint8_t k_end[4] = {0x1Bu, 0x5Bu, 0x34u, 0x69u};

    if (byte == k_end[t->relay_held])
    {
        t->relay_held++;
        if (t->relay_held == sizeof k_end)
        {
            t->relay_on = false;
            t->relay_held = 0u;
        }
        return;
    }
    if (t->relay_held > 0u)
    {
        const uint8_t held = t->relay_held;

        t->relay_held = 0u;
        (void)print_bytes(t, k_end, held);
    }
    if (byte == k_end[0])
    {
        t->relay_held = 1u;
        return;
    }
    (void)print_bytes(t, &byte, 1u);
}

/*
 * One row as print screen sends it, U32 994F-999A: the cells by printed_byte, blanks held back and
 * sent only before the next printed character, then CR LF. Print screen sends every row this way and
 * Log mode sends the cursor's row (9918 enters the same loop for one row). False when the printer
 * took nothing.
 */
static bool print_row(RtTerm *t, int row)
{
    uint8_t line[(RT_MAX_COLS * 2) + 2];
    int used = 0;
    int blanks = 0;

    for (int col = 0; col < t->cols; col++)
    {
        uint8_t byte = 0u;

        if (!printed_byte(t, rt_cell_at(t, row, col), &byte))
        {
            blanks++;
            continue;
        }
        for (; blanks > 0; blanks--)
        {
            line[used++] = (uint8_t)' ';
        }
        line[used++] = byte;
    }
    line[used++] = 0x0Du;
    line[used++] = 0x0Au;
    return print_bytes(t, line, (size_t)used);
}

/*
 * Printer Mode Log: the cursor's row goes to the printer before LF, CR with the CRLF set-up, FF and
 * the end-of-line wrap move on (U93 257F, 25A8, 259A -> U32 9587 -> 9918).
 */
static void log_row(RtTerm *t)
{
    if (t->sw.printer_mode == 2u)
    {
        (void)print_row(t, t->row);
    }
}

/*
 * CSI i and CSI 0 i: print the screen, U93 3526 -> U32 9923 (read in the ROM 22 December 2026).
 * A form feed when bit 0 of set-up Printer Form-feed (5F2F) is set, CR, then rows 1 to 25, each
 * with CR LF after it (994B), and a form feed when bit 1 is set (993E). Blanks are held back and
 * sent as spaces only before the next printed character (99A7), so a row ends without spaces.
 * CSI 5 i (printer controller mode, 3BC6) is not modelled; other numbers are ignored (3526).
 */
static void print_command(RtTerm *t)
{
    static const uint8_t k_cr = 0x0Du;
    static const uint8_t k_ff = 0x0Cu;
    const int what = rt_param(t, 0, 0);

    if (t->sw.printer_mode == 2u)
    {
        return; /* Log: every CSI i is ignored (U93 3BAC, 5F28 = 2) */
    }
    if (what == 5)
    {
        /* Relay to the printer (2215 8.7 MC: "data received from line transfers directly to
           printer without affecting screen"); rt_tdv_relay_byte takes every byte from here. */
        t->relay_on = true;
        t->relay_held = 0u;
        return;
    }
    if (what != 0)
    {
        /* 4 outside a relay among them: "The parameter 4 is accepted for termination of a relay
           command (parameter 5) only" (TDV 2115 manual, MC). */
        rt_report_sequence(t, "CSI", 'i');
        return;
    }
    if (((t->sw.printer_form_feed & 1u) != 0u) && !print_bytes(t, &k_ff, 1u))
    {
        return;
    }
    if (!print_bytes(t, &k_cr, 1u))
    {
        return;
    }
    for (int row = 0; row < t->rows; row++)
    {
        if (!print_row(t, row))
        {
            return;
        }
    }
    if ((t->sw.printer_form_feed & 2u) != 0u)
    {
        (void)print_bytes(t, &k_ff, 1u);
    }
}

void rt_tdv_escape(RtTerm *t, uint8_t final)
{
    if (t->p.inter_count > 0)
    {
        escape_intermediate(t, final);
        return;
    }
    if (ndss_number(final) != 0)
    {
        t->single_shift = 10 + ndss_number(final);
        return;
    }
    switch (final)
    {
    case 'Q':
        break; /* PU1 while extended control is on: ignored (2215 8.5) */
    case 'N':
        t->single_shift = 2;
        break;
    case 'O':
        t->single_shift = 3;
        break;
    case 'n':
    case 'o':
        /* LS2 and LS3 of the ND-1200 (ND-12054-1 5.34). On the TDV 2200/9 S two bytes that do
           nothing: host-sequences.json B-esc-6E, B-esc-6F. */
        if (t->model == RT_MODEL_ND1200)
        {
            t->active_set = (final == 'n') ? 2 : 3;
        }
        break;
    case 'Z':
        who_are_you(t); /* the real 9 S gives none (B-esc-Z): only with answers_who */
        break;
    case ']':
    case 'X':
    case '_':
        break; /* two bytes on the TDV, no string: host-sequences.json B-esc-5D, -58, -5F */
    case 'M':
        /* RI. On the ND-1200 with page mode set and the cursor on the first line within the
           cursor boundary, "the sequence is ignored and a parameter error occurs"
           (ND-12054-1 5.62); in scroll mode it rolls down. */
        if ((t->model == RT_MODEL_ND1200) && t->sw.page_mode && (t->row == t->top))
        {
            break;
        }
        rt_vt_escape(t, final);
        break;
    default:
        if ((final >= 'A') && (final <= 'L'))
        {
            /* ESC A to ESC L set the upper bits of the character and attribute bytes of the
               next character (host-sequences.json B-esc-41 to B-esc-4C); it is drawn as ROM picture
               page x 100h + character byte (font.c, RT_FONT_PAGE). Not the VT100's ESC D, E and
               H, which the TDV does not have. */
            select_page(t, final);
            break;
        }
        rt_vt_escape(t, final);
        break;
    }
}

/* CSI ? n ... A, B and C: the message lamps off, on and blinking, as the C# emulator. No number
 * and 0 are all lamps; other numbers than 1 to 4 are ignored. The firmware of the TDV 2200/9 S
 * ignores every sequence with a ? (289F, 28A7). */
static bool lamp_sequence(RtTerm *t, uint8_t final)
{
    static const RtLampState k_states[3] = {RT_LAMP_OFF, RT_LAMP_ON, RT_LAMP_BLINK};

    if ((final < 'A') || (final > 'C'))
    {
        return false;
    }
    for (int i = 0; (i == 0) || (i < t->p.count); i++)
    {
        int lamp = rt_param(t, i, 0);

        for (int n = 0; n < RT_LAMPS; n++)
        {
            if ((lamp == 0) || (lamp == (n + 1)))
            {
                rt_set_lamp(t, n, k_states[final - 'A']);
            }
        }
    }
    return true;
}

/*
 * CSI n ... S, T and R: lamps on, blinking and off, the firmware of the TDV 2200/9 S, Rev. Lev. 22,
 * at 3527, 3595 and 355E. The numbers go last to first. R with no number or 0 is all lamps, S and
 * T do nothing with it. 1 to 8 go to the keyboard, which has the lamps 1 to RT_LAMPS: 5 to 8 change
 * nothing here. 9 and higher end the sequence.
 */
static void firmware_lamps(RtTerm *t, uint8_t final)
{
    RtLampState state = (final == 'S') ? RT_LAMP_ON : (final == 'T') ? RT_LAMP_BLINK : RT_LAMP_OFF;

    for (int i = (t->p.count > 0) ? t->p.count - 1 : 0; i >= 0; i--)
    {
        int lamp = rt_param(t, i, 0);

        if (lamp > 8)
        {
            return;
        }
        for (int n = 0; n < RT_LAMPS; n++)
        {
            if ((lamp == (n + 1)) || ((lamp == 0) && (final == 'R')))
            {
                rt_set_lamp(t, n, state);
            }
        }
    }
}

static void back_tab(RtTerm *t)
{
    int col = t->col - 1;

    while ((col > 0) && !t->tabs[col])
    {
        col--;
    }
    rt_move_to(t, t->row, col);
}

static void marked_sequence(RtTerm *t, uint8_t final)
{
    const Parser *p = &t->p;

    if ((p->inter_count == 0) && (p->marker == '?') && lamp_sequence(t, final))
    {
        return;
    }
    if ((p->inter_count == 0) && ((final == 'h') || (final == 'l')) &&
        ((p->marker == '?') || (p->marker == '>')))
    {
        for (int i = 0; i < p->count; i++)
        {
            if (p->marker == '?')
            {
                rt_vt_dec_mode(t, p->params[i], final == 'h');
            }
            else
            {
                rt_tdv_nd_mode(t, p->params[i], final == 'h');
            }
        }
    }
    else if ((p->inter_count == 0) && (p->marker == '>') && (final == 'c'))
    {
        rt_send(t, "\x1b[>220;0;0c"); /* TS and the C# emulator */
    }
    else
    {
        rt_report_sequence(t, "CSI", final);
    }
}

/*
 * CUP and the moves A to D, measured on the TDV 2200/9 S
 * (src/shared/spec/tdv2200/host-sequences.json, cup, move and csi):
 *  - CSI H goes home; CSI n H goes to column n of the first row (B-cup-5H, B-csi-2-48);
 *  - a place off the screen is not clamped, the whole sequence is ignored (B-cup-26-1H,
 *    B-cup-1-81H, B-cup-99-99H, B-move-30B, B-move-90C, B-csi-2-41);
 *  - CSI ; 5 H, an empty row, leaves the cursor at home; the case starts there, so ignored and
 *    home look the same - taken as ignored, like a 0 (inferred).
 */
/*
 * CUP and the moves A to D on the ND-1200 in a work area with Origin Mode (ND-12054-1):
 *  - 5.15 CUP counts from the corner of the work area, and "If the new cursor position is outside
 *    the current cursor boundary, a parameter error occurs, and the sequence is ignored";
 *  - 5.16 CUU "the cursor stops at the upper margin"; 5.13 CUD "the cursor will stop on the last
 *    line";
 *  - 5.14 CUF past the right margin with the 'End Of Line Wrap' switch at STOP: "the cursor will
 *    stop at the right margin". At WRAP "the cursor will wrap around to the next line", and the
 *    manual does not say to which column or what happens on the last line: not built, reported.
 *  - 5.12 CUB past the left margin: "the cursor will wrap to the previous line if BOL is set to
 *    wrap"; to which column, and what happens when BOL is not set, is not said: not built,
 *    reported.
 */
static void area_cursor(RtTerm *t, uint8_t final, const Area *area)
{
    const int count = t->p.count;
    const int n = rt_param(t, 0, 1);
    int row = t->row;
    int col = t->col;

    switch (final)
    {
    case 'H':
        if (((count >= 1) && (t->p.params[0] == 0)) || ((count >= 2) && (t->p.params[1] == 0)))
        {
            return; /* as off the area: the empty row of tdv_cursor */
        }
        row = area->top + ((count >= 2) ? (t->p.params[0] - 1) : 0);
        col = area->left + ((count >= 2) ? (t->p.params[1] - 1)
                                         : ((count == 1) ? (t->p.params[0] - 1) : 0));
        if ((row > area->bottom) || (col > area->right))
        {
            return;
        }
        break;
    case 'A':
        row = ((row - n) < area->top) ? area->top : row - n;
        break;
    case 'B':
        row = ((row + n) > area->bottom) ? area->bottom : row + n;
        break;
    case 'C':
        if ((col + n) > area->right)
        {
            if (t->sw.end_wrap)
            {
                rt_report_sequence(t, "CUF wrap in a work area", final);
                return;
            }
            col = area->right;
            break;
        }
        col += n;
        break;
    default:
        if ((col - n) < area->left)
        {
            rt_report_sequence(t, "CUB past the left margin of a work area", final);
            return;
        }
        col -= n;
        break;
    }
    rt_move_to(t, row, col);
}

static void tdv_cursor(RtTerm *t, uint8_t final)
{
    const int count = t->p.count;
    int row = t->row;
    int col = t->col;
    Area area;

    if (rt_tdv_bounded(t, &area))
    {
        area_cursor(t, final, &area);
        return;
    }

    if (final == 'H')
    {
        const bool empty = ((count >= 1) && (t->p.params[0] == 0)) ||
                           ((count >= 2) && (t->p.params[1] == 0));

        if (empty && (count > 0))
        {
            return;
        }
        row = (count >= 2) ? (t->p.params[0] - 1) : 0;
        col = (count >= 2) ? (t->p.params[1] - 1) : ((count == 1) ? (t->p.params[0] - 1) : 0);
    }
    else
    {
        const int n = rt_param(t, 0, 1);

        row += (final == 'A') ? -n : ((final == 'B') ? n : 0);
        col += (final == 'D') ? -n : ((final == 'C') ? n : 0);
    }
    if ((row < 0) || (row >= t->rows) || (col < 0) || (col >= t->cols))
    {
        return;
    }
    rt_move_to(t, row, col);
}

/*
 * The CSI finals that the TDV 2200/9 S firmware does not act on (its CSI table, U93 3EDB, sends
 * every final but @ A-D H J-M P R-U X Z g h i l m n to 28B5, which only clears the parameters;
 * read from the firmware 09-DEC-2026) but the ND-1200 type does: CSI d f r E F G, whose source is
 * not named in the code (TS and the C# emulator have them), and the CSI c answer.
 */
static void nd1200_sequence(RtTerm *t, uint8_t final)
{
    if (final == 'c')
    {
        rt_send(t, "\x1b[?220;0c"); /* TS and the C# emulator; not in the 2215 manual (table 3.5) */
        return;
    }
    rt_vt_csi(t, final);
}

static void plain_sequence(RtTerm *t, uint8_t final)
{
    switch (final)
    {
    case 'A':
    case 'B':
    case 'C':
    case 'D':
    case 'H':
        tdv_cursor(t, final);
        break;
    case 'Z':
        back_tab(t);
        break;
    case 'c':
        if (t->model == RT_MODEL_ND1200)
        {
            nd1200_sequence(t, final); /* its own answer */
        }
        else if (rt_param(t, 0, 0) == 0)
        {
            who_are_you(t);
        }
        break;
    case 'm':
        rt_tdv_sgr(t);
        break;
    case 'R':
    case 'S':
    case 'T':
        firmware_lamps(t, final);
        break;
    case 'h':
    case 'l':
        for (int i = 0; i < t->p.count; i++)
        {
            rt_tdv_mode(t, t->p.params[i], final == 'h');
        }
        break;
    case 'n':
        if (rt_param(t, 0, 0) == 6)
        {
            rt_vt_csi(t, final);
            break;
        }
        rt_report_sequence(t, "CSI", final); /* 2215 8.7: ignored */
        break;
    case 'U':
        if (t->model == RT_MODEL_TDV2200)
        {
            national_command(t);
        }
        else if (t->model == RT_MODEL_ND1200)
        {
            nd1200_sequence(t, final);
        }
        else
        {
            rt_report_sequence(t, "CSI", final);
        }
        break;
    case 'i':
        if (t->model == RT_MODEL_TDV2200)
        {
            print_command(t);
            break;
        }
        rt_vt_csi(t, final);
        break;
    case 'g':
        rt_vt_csi(t, final);
        break;
    default:
        if (t->model == RT_MODEL_ND1200)
        {
            nd1200_sequence(t, final);
            break;
        }
        rt_report_sequence(t, "CSI", final); /* 2200/9 S firmware: dropped */
        break;
    }
}

void rt_tdv_csi(RtTerm *t, uint8_t final)
{
    const bool is_nd1200 = (t->model == RT_MODEL_ND1200);

    if (t->p.marker != 0u)
    {
        marked_sequence(t, final);
    }
    else if ((t->p.inter_count > 0) && !is_nd1200)
    {
        /* 2200/9 S firmware: a byte 20h-2Fh marks the sequence bad and it is dropped (U93
           284B-28BF) */
        rt_report_sequence(t, "CSI", final);
    }
    else if ((t->p.inter_count == 1) && (t->p.inter[0] == ' ') &&
             ((final == '@') || (final == 'A')))
    {
        rt_tdv_scroll_columns(t, final);
    }
    else if (t->p.inter_count > 0)
    {
        rt_vt_csi(t, final);
    }
    else if (!rt_tdv_edit(t, final) && !(is_nd1200 && rt_tdv_rect(t, final)))
    {
        plain_sequence(t, final);
    }
}
