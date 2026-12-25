/*
 * term_internal.h - the terminal's data and the functions the source files share.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef TERM_INTERNAL_H
#define TERM_INTERNAL_H

#include "retroterm/rt_tek.h"
#include "retroterm/rt_term.h"

#define RT_MAX_PARAMS     32
#define RT_MAX_INTER      2
#define RT_STRING_MAX     256
#define RT_PARAM_LIMIT    99999
#define RT_RECEIVE_BUFFER 256 /* 2215 7.7 */

typedef enum
{
    PS_GROUND,
    PS_ESC,
    PS_ESC_INTER,
    PS_CSI,
    PS_CSI_INTER,
    PS_CSI_IGNORE,
    PS_OSC,
    PS_DCS,
    PS_STRING,
    PS_UTF8
} ParseState;

typedef struct
{
    ParseState state;
    ParseState string_state; /* string the ESC of an ESC \ came from, or PS_GROUND */
    int params[RT_MAX_PARAMS];
    int count;
    uint8_t inter[RT_MAX_INTER];
    int inter_count;
    uint8_t marker;
    uint8_t string_kind; /* DCS, SOS, PM, APC introducer */
    uint8_t text[RT_STRING_MAX];
    size_t text_length;
    uint32_t utf8;
    int utf8_left;
    int push_key;  /* DCS P: PUSH-key number, 0 while its digits are read */
    int push_high; /* DCS P: first hex digit of a pair, or -1 */
} Parser;

typedef struct
{
    int row;
    int col;
    bool wrap_pending;
    bool origin;
    uint16_t attrs;
    RtColor fg;
    RtColor bg;
    int sets[4];
    int active_set;
    RtCursorStyle style;
} SavedCursor;

typedef struct
{
    int top;
    int left;
    int bottom;
    int right;
} Area;

/* Switch positions that take more than one step, 2215 8.7.1. */
typedef struct
{
    int ur;                 /* Underline Representation, 0 to 13 */
    int cll;                /* Clear Lamps: 0 BOTH, 1 KEY, 2 SYN */
    bool editing_preceding; /* VEM */
    bool neutral;           /* SGR 50 */
} TdvSwitches;

struct RtTerm
{
    RtModel model;
    int rows;
    int cols;
    RtSwitches initial;
    RtSwitches sw;
    RtCallbacks cb;
    Parser p;

    RtCell screens[2][RT_MAX_ROWS][RT_MAX_COLS];
    int screen; /* 1 while the alternate screen is shown */
    RtLineSize sizes[2][RT_MAX_ROWS];
    uint32_t version;
    uint32_t row_version[RT_MAX_ROWS];
    RtState noted; /* the state that version counts for */

    int row;
    int col;
    bool wrap_pending;
    bool cursor_visible;
    RtCursorStyle cursor_style;
    SavedCursor saved;

    uint16_t attrs;
    RtColor fg;
    RtColor bg;
    int top;
    int bottom;
    bool tabs[RT_MAX_COLS];

    bool app_cursor;
    bool app_keypad;
    bool insert;
    bool new_line;
    bool origin;
    bool reverse_screen;
    bool video_on;
    bool auto_repeat;
    bool key_click; /* TDV mode 53 KC */
    bool margin_bell; /* TDV mode 54 MB: on by default, RM on and SM off (2215 8.7.1) */
    bool smooth_scroll;

    int sets[4]; /* VT100: 0 ASCII, 1 UK, 2 line drawing. TDV: TDVCharacterSetType of TS */
    int active_set;
    int single_shift; /* 0, 2, 3 for SS2 and SS3; 10 + n for NDSS n */
    bool next_is_char; /* TDV: after ESC A to ESC L the next byte is a character, even a
                          control code (host-sequences.json B-tab-esc-h: ESC H CR shows the CR) */
    uint8_t next_char_add;  /* TDV: added to the next stored character byte (ESC A-L) */
    uint8_t next_page;      /* TDV: upper attribute bits of the next character (ESC A-L), or 0 */
    uint8_t national_choice; /* TDV 2200: 0 the set-up choice, or n of the last CSI n U (1-16),
                                national column n - 1 (RAM 5821, U93 34F0) */

    RtLampState lamps[RT_LAMPS];
    uint8_t push[RT_PUSH_KEYS][RT_PUSH_MAX];
    size_t push_length[RT_PUSH_KEYS];
    unsigned push_loads; /* rt_term_push_loads */

    TdvSwitches tdv;
    /* The TD720 graphics board (tdv2200.c, parser.c): fitted when sw.graphics_board. */
    bool board_mode; /* after US: host bytes go to the board (U32 97A9) until CAN (97BF) */
    int board_esc;   /* the board's ESC reader: 0 none, 1 after ESC, 2 in ESC " numbers */
    int board_params[RT_TD720_PARAMS];
    int board_count;
    /* host bytes held while the light pen waits (board loop 1F1C reads none), read after the
       hit; when the buffer is full they are dropped and counted (pen_hold_dropped) */
    uint8_t pen_hold[1024];
    size_t pen_hold_count;
    unsigned pen_hold_dropped;
    RtTekDecoder tek;
    RtTd720 board;
    /* The VT100's Tektronix 4014 mode (CSI ? 38 h, tek4014.c) */
    bool tek4014_on;
    RtTek4014 tek4014;
    bool so_active;    /* GRM ATTR: between SO and SI; GRM UNDERLINE: underlining */
    bool fields_dirty; /* GRM ATTR: renditions have to be worked out again */
    int dle_left;      /* bytes of a cursor load still to come */
    uint8_t dle_line;
    Area work; /* ND-1200 5.41 */
    bool has_work;
    RtCell rect[RT_MAX_ROWS][RT_MAX_COLS]; /* ND-1200 5.53 */
    Area rect_area;
    bool has_rect;

    RtCell message_under[RT_MAX_COLS]; /* last line while a privacy message covers it */
    RtLineSize message_size;
    int message_row; /* TDV 2200: the cursor before ESC ^, put back by CLEAR (U93 2746, 2949) */
    int message_col;
    bool message_shown; /* terminated; the CLEAR key has to take it away */
    uint8_t waiting[RT_RECEIVE_BUFFER];
    size_t waiting_count;
    bool print_waiting; /* TDV 2200: the printer took nothing; host bytes wait for CLEAR */
    bool relay_on;      /* TDV 2200: CSI 5 i, every host byte goes to the printer until ESC [ 4 i */
    uint8_t relay_held; /* how much of ESC [ 4 i has arrived, 0 to 3 */

    uint32_t unhandled;
};

/* tdv_sets.c */
#define RT_TDV_SET_CODES 95u /* codes 20 to 7E */
/* The Unicode character of a code of set 2 or 3; 0 when Unicode has none, or for another set. */
uint32_t rt_tdv_set_unicode(unsigned font, uint32_t code);
/* The code, 20 to 7E, that a Unicode character has in set 2 or 3; -1 when it is not in the set. */
int rt_tdv_set_code(unsigned font, uint32_t codepoint);

/* U93 2A2C-2B2B, the national store table [position][national column] (gen-tdv-tables.py) */
extern const uint8_t g_rt_tdv_national_store[16][16];
/* U32 9A16-9E15, the printer table [stored character][national column] (gen-tdv-tables.py) */
extern const uint8_t g_rt_tdv_printer[64][16];

/* term.c */
RtCell *rt_cell_at(RtTerm *t, int row, int col);
void rt_touch(RtTerm *t, int row);
void rt_count_change(RtTerm *t);
void rt_touch_all(RtTerm *t);
void rt_blank(RtTerm *t, int row, int from, int to);
void rt_blank_rows(RtTerm *t, int from, int to);
void rt_roll_up(RtTerm *t, int top, int bottom);
void rt_roll_down(RtTerm *t, int top, int bottom);
void rt_insert_cells(RtTerm *t, int row, int col, int count, int end);
void rt_delete_cells(RtTerm *t, int row, int col, int count, int end);
int rt_last_col(const RtTerm *t, int row);
void rt_move_to(RtTerm *t, int row, int col);
void rt_tab_forward(RtTerm *t);
void rt_default_tabs(RtTerm *t);
void rt_set_lamp(RtTerm *t, int lamp, RtLampState state);
void rt_send(RtTerm *t, const char *text);
void rt_text_add(char *text, size_t size, const char *more);
void rt_text_number(char *text, size_t size, int number);
void rt_report(RtTerm *t, const char *name);
void rt_report_sequence(RtTerm *t, const char *lead, uint8_t final);
void rt_report_mode(RtTerm *t, int mode, bool set);

/* parser.c */
void rt_parse(RtTerm *t, uint8_t byte);
int rt_param(const RtTerm *t, int index, int fallback);

/* vt100.c: VT100, and what a TDV does where its own manuals say nothing */
void rt_vt_execute(RtTerm *t, uint8_t control);
void rt_vt_print(RtTerm *t, uint32_t codepoint);
void rt_vt_escape(RtTerm *t, uint8_t final);
void rt_vt_csi(RtTerm *t, uint8_t final);
void rt_vt_linefeed(RtTerm *t);
void rt_vt_save(RtTerm *t);
void rt_vt_restore(RtTerm *t);
void rt_vt_designate(RtTerm *t, int slot, uint8_t final);
void rt_vt_home(RtTerm *t);
uint32_t rt_vt_line_drawing(uint32_t codepoint);

/* vt_modes.c */
void rt_vt_dec_mode(RtTerm *t, int mode, bool set);
void rt_vt_ansi_mode(RtTerm *t, int mode, bool set);
void rt_vt_sgr(RtTerm *t);

/* tdv2200.c */
void rt_tdv_execute(RtTerm *t, uint8_t control);
void rt_tdv_print(RtTerm *t, uint32_t codepoint);
void rt_tdv_relay_byte(RtTerm *t, uint8_t byte);
/* An attribute cell from a byte 20h-7Eh, as between SO and SI with GRM ATTR (tdv2200.c). */
void rt_tdv_attribute(RtTerm *t, uint32_t y);
/* A host byte in graphics mode, after US (tdv2200.c). */
void rt_tdv_board_byte(RtTerm *t, uint8_t byte);
void rt_tdv_escape(RtTerm *t, uint8_t final);
/* Does the TDV take byte as the last byte of ESC <lead> byte (lead 20h to 2Fh)? When not, the
   sequence ends at lead and byte is a byte of its own (tdv2200.c). */
bool rt_tdv_escape_takes(uint8_t lead, uint8_t byte);
void rt_tdv_csi(RtTerm *t, uint8_t final);
void rt_tdv_dle_byte(RtTerm *t, uint8_t byte);
void rt_tdv_set_extended(RtTerm *t, bool on);
void rt_tdv_set_grm(RtTerm *t, RtGrm grm);

/* tdv_message.c: the privacy message, 2215 8.5 and 7.9.2 */
void rt_tdv_message_start(RtTerm *t);
void rt_tdv_message_byte(RtTerm *t, uint8_t byte);
void rt_tdv_message_end(RtTerm *t);
void rt_tdv_message_clear(RtTerm *t);
void rt_tdv_print_clear(RtTerm *t);

/* tdv_edit.c: editing and the attribute mode */
void rt_tdv_refresh_fields(RtTerm *t);
bool rt_tdv_edit(RtTerm *t, uint8_t final);
void rt_tdv_erase_page(RtTerm *t);

/* tdv_rect.c: rectangles and the work area, ND-1200 */
bool rt_tdv_rect(RtTerm *t, uint8_t final);
bool rt_tdv_bounded(const RtTerm *t, Area *area);
void rt_tdv_roll_area(RtTerm *t, const Area *area, bool up);
void rt_tdv_scroll_columns(RtTerm *t, uint8_t final);

/* tdv_modes.c */
void rt_tdv_mode(RtTerm *t, int mode, bool set);
void rt_tdv_nd_mode(RtTerm *t, int mode, bool set);
void rt_tdv_sgr(RtTerm *t);
bool rt_tdv_sgr_bits(const RtTerm *t, int from, uint16_t *attrs);
uint16_t rt_tdv_underline_attrs(const RtTerm *t);

#endif
