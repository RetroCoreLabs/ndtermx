/*
 * rt_term.h - TDV2200 and VT100 terminal emulation: screen grid, host bytes in, answers out.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * No operating system and no drawing. One RtTerm is not safe for use from two threads at once:
 * the caller serialises every call on it. Callbacks run inside rt_term_feed and must not call
 * back into the same terminal. Memory is allocated in rt_term_create only; rt_term_init takes the
 * caller's memory.
 *
 * A NULL pointer never crashes a function here. A function that changes the terminal does
 * nothing then; one that asks gives 0, NULL, RT_LAMP_OFF, RT_LINE_SINGLE or RT_MODEL_TDV2200;
 * rt_term_state sets the state to all zero. The switches and callbacks of rt_term_create and
 * rt_term_init may be NULL: the defaults, and no callbacks.
 *
 * Sources named in the code:
 *   2215      TDV 2215 Functional Specifications, Tandberg Data, publ. no. 5176 (February 1983)
 *   2200/9    TDV 2200/9 S User's Guide (ND), Tandberg Data
 *   ND-1200   ND Display Terminal 1200 Functional Specifications, ND-12054-1 EN
 *   VT420     VT420 Programmer Reference, EK-VT420-RM-002
 *   TS        the TypeScript emulators in src/ of this repository
 *   C#        the C# emulator, RetroTerm.Core of the RetroTerm repository
 * The 2200/9 guide, section 11.1, says the 2200/9 is programmed as the 2215 plus section 11.2.
 */
#ifndef RT_TERM_H
#define RT_TERM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RT_MAX_ROWS 25
#ifndef RT_MAX_COLS
#define RT_MAX_COLS 132 /* a build setting, the same for the library and its users; 80 or more */
#endif
#define RT_LAMPS     4
#define RT_PUSH_KEYS 16
#define RT_PUSH_MAX  48

#if RT_MAX_COLS < 80
#error "RT_MAX_COLS is 80 or more"
#endif

/** Terminal models. The number in the comment is the SINTRAN terminal type. */
typedef enum
{
    RT_MODEL_TDV2200, /**< type 93, 80 x 25; the TDV 2200/9 S as measured, src/shared/spec/tdv2200 */
    RT_MODEL_VT100,   /**< type 6, 80 x 24 */
    RT_MODEL_ND1200   /**< SINTRAN type unknown, 80 x 25; the TDV 2200 plus the rectangle and
                           work-area commands of the ND Display Terminal 1200 (ND-1200 5.36 to
                           5.70: CSI p q s t u v z { | } ~, CSI SP @ and SP A), and CSI d f r E F
                           G and the CSI c answer, whose source is not named (TS and C# have them).
                           Not a full ND-1200: only what the library has. */
} RtModel;

/**
 * @brief Whether a model works as the TDV 2200 at its base (the TDV 2200, and the ND-1200 type,
 *        which is the TDV 2200 with more commands).
 * @param model the terminal model
 * @return true for RT_MODEL_TDV2200 and RT_MODEL_ND1200
 */
static inline bool rt_model_is_tdv(RtModel model)
{
    return (model == RT_MODEL_TDV2200) || (model == RT_MODEL_ND1200);
}

/** Cell attribute bits; the values are those of CharacterAttributes in TS. */
enum
{
    RT_ATTR_BOLD = 1 << 0,
    RT_ATTR_DIM = 1 << 1,
    RT_ATTR_ITALIC = 1 << 2,
    RT_ATTR_UNDERLINE = 1 << 3,
    RT_ATTR_BLINK = 1 << 4,
    RT_ATTR_REVERSE = 1 << 6,
    RT_ATTR_HIDDEN = 1 << 7,
    RT_ATTR_STRIKE = 1 << 8,
    RT_ATTR_PROTECTED = 1 << 12
};

/** Colour packed as in TS: 0 default; 1 | index << 8; 2 | r << 8 | g << 16 | b << 24. */
typedef uint32_t RtColor;

/** One character position. */
typedef struct
{
    uint32_t codepoint; /**< character as received; DEC line drawing is already Unicode */
    uint16_t attrs;     /**< RT_ATTR_ bits in effect */
    uint8_t font;       /**< font bank as in TS: 0 main, 2, 3, 4, 5 Norw., 6 Swed., 7 German;
                             RT_FONT_PAGE a picture of ESC A-L (tdv_page and tdv_char) */
    uint8_t alt_set;    /**< 0, or the NDSS alternate set 1-9 (ND-1200 5.54) */
    uint8_t field;      /**< attribute character: 0, or 1 | attribute bits (2215 4.2.3) */
    uint8_t tdv_char;   /**< TDV 2200: the character byte as the terminal stores it (0 cleared) */
    uint8_t tdv_page;   /**< TDV 2200: upper four bits of the stored attribute byte (ESC A-L,
                             the national page); bits 6-7 pick the ROM's 256 pictures */
    RtColor fg;
    RtColor bg;
} RtCell;

/** RtCell.font of a cell the TDV 2200 got after ESC A to ESC L: it is drawn as ROM picture
    page x 100h + tdv_char and has no Unicode character. */
#define RT_FONT_PAGE 8u

/** Size of a whole line. */
typedef enum
{
    RT_LINE_SINGLE,
    RT_LINE_WIDE,
    RT_LINE_TALL_TOP,
    RT_LINE_TALL_BOTTOM
} RtLineSize;

/** State of one lamp. */
typedef enum
{
    RT_LAMP_OFF,
    RT_LAMP_ON,
    RT_LAMP_BLINK
} RtLampState;

/** Cursor shapes; the values are those of CursorStyle in TS. */
typedef enum
{
    RT_CURSOR_BLOCK,
    RT_CURSOR_UNDERLINE,
    RT_CURSOR_BAR,
    RT_CURSOR_BLINK_BLOCK,
    RT_CURSOR_BLINK_UNDERLINE,
    RT_CURSOR_BLINK_BAR
} RtCursorStyle;

/** Graphic Rendition Mode switch, 2215 4.2.3. */
typedef enum
{
    RT_GRM_ATTR,
    RT_GRM_UNDERLINE,
    RT_GRM_SGR
} RtGrm;

/** National character set of the display. The values are those of TDV2200ISO646Variant in TS. */
typedef enum
{
    RT_NATIONAL_ASCII,
    RT_NATIONAL_NORWEGIAN,
    RT_NATIONAL_SWEDISH,
    RT_NATIONAL_GERMAN
} RtNational;

/** Settings of the terminal that the host program gives; the TDV kept these in its memory. */
typedef struct
{
    bool end_wrap;       /**< EOL, 2215 4.2.7: true WRAP, false STOP (TDV default) */
    bool begin_wrap;     /**< BOL, 2215 4.2.6: true WRAP, false STOP (default) */
    bool page_mode;      /**< RPM, 2215 4.2.8: true PAGE, false ROLL (default) */
    bool cr_is_crlf;     /**< CR, 2215 4.2.5: true CRLF, false CR (default) */
    bool extended;       /**< EC, 2215 3.1: false is TDV 2115 operation */
    RtGrm grm;           /**< 2215 4.2.3 */
    RtNational national; /**< display character set */
    bool graphics_board; /**< TDV 2200: the TD720 graphics board is fitted (set-up byte 0Bh = G,
                              U93 21CB): US sends the host's bytes to it until CAN (rt_tek.h) */
    bool xterm_tek;      /**< TDV 2200: also take xterm's CSI ? 38 h (Tektronix 4014 until ESC
                              ETX), so vttest's Tektronix tests run. An EXTRA: the real 9 S
                              ignores it (emu-tdv2200-9, measured). Off by default; the VT100
                              always has it. */
    bool answers_who;    /**< TDV 2200: answer "who are you" (ESC Z, CSI c, CSI 0 c) as a VT100
                              does, ESC [ ? 1 ; 2 c, so vttest finds a terminal. An EXTRA: the
                              real 9 S stays silent (host-sequences.json B-esc-Z, B-csi-c). Off
                              by default (Ronny, 12 December 2026). */
    bool bell_off;       /**< TDV 2200: set-up Bell (5F16) is Off: BEL rings nothing (firmware
                              2508) and neither does the margin bell (2215 4.2.2). False, the
                              default, is On. */
    uint8_t printer_mode; /**< TDV 2200: set-up Printer Mode (5F28): 0 Local/Rem., 1 Remote, 2 Log.
                               In Log every row is printed as the cursor leaves it and CSI i
                               is ignored (U32 9587, U93 3BAC); the PRINT key is the program's. */
    uint8_t printer_form_feed; /**< TDV 2200: set-up Printer Form-feed (5F2F): 0 None, 1 Before,
                                    2 After, 3 Both; print screen sends a form feed before the
                                    screen when bit 0 is set and after it when bit 1 is set
                                    (U32 9923). 0 when not given; the firmware's power-on value
                                    is not read. */
} RtSwitches;

/**
 * Functions the terminal calls; any may be NULL. With send NULL the terminal is silent: no report
 * and no answer leaves it, and nothing else about it changes.
 */
typedef struct
{
    void *ctx;                                                   /**< passed to each */
    void (*send)(void *ctx, const uint8_t *data, size_t length); /**< bytes to the host */
    void (*bell)(void *ctx);
    void (*lamps)(void *ctx);                   /**< a lamp or the video switch changed */
    void (*title)(void *ctx, const char *text); /**< OSC 0 and 2 */
    void (*line_off)(void *ctx, const RtCell *cells, int cols); /**< line rolled off the top */
    void (*unhandled)(void *ctx, const char *name); /**< sequence that was not carried out */
    /** The printer (TDV 2200 CSI i, print the screen): true when it took the bytes. NULL, or
        false, is a printer that takes nothing: the terminal then reads no host bytes until
        the CLEAR key, as the real one waits on its printer (U32 99C6). */
    bool (*print)(void *ctx, const uint8_t *data, size_t length);
} RtCallbacks;

typedef struct RtTerm RtTerm;

/**
 * @brief Give the settings a terminal of this model starts with.
 * @param model Terminal model.
 * @return TDV: STOP, STOP, ROLL, CR (2215 defaults), extended control on and SGR, the pair the
 *         2200/9 guide 6.5 note 2 gives for its own features. VT100: wrap on.
 */
RtSwitches rt_term_default_switches(RtModel model);

/**
 * @brief Make a terminal.
 * @param model     Terminal model.
 * @param switches  Settings, or NULL for rt_term_default_switches.
 * @param callbacks Functions to call, copied; or NULL.
 * @return The terminal, or NULL without memory. Free it with rt_term_destroy.
 */
RtTerm *rt_term_create(RtModel model, const RtSwitches *switches, const RtCallbacks *callbacks);

/** @brief Bytes of memory rt_term_init needs. @return The size of a terminal. */
size_t rt_term_size(void);

/**
 * @brief Make a terminal in the caller's memory. It holds nothing else; it is not given to
 *        rt_term_destroy.
 * @param memory    Memory, aligned as malloc gives it.
 * @param size      Its size; rt_term_size or more.
 * @param model     Terminal model.
 * @param switches  Settings, or NULL for rt_term_default_switches.
 * @param callbacks Functions to call, copied; or NULL.
 * @return The terminal, at the start of memory; NULL when memory is NULL, too small or not aligned.
 */
RtTerm *rt_term_init(void *memory, size_t size, RtModel model, const RtSwitches *switches,
                     const RtCallbacks *callbacks);

/**
 * @brief Free a terminal made by rt_term_create.
 * @param term Terminal or NULL.
 */
void rt_term_destroy(RtTerm *term);

/**
 * @brief Set the terminal to its power-on state, with the settings given at creation.
 * @param term Terminal.
 */
void rt_term_reset(RtTerm *term);

/**
 * @brief Give the terminal bytes from the host. UTF-8 is decoded, as in TS.
 * @param term   Terminal.
 * @param data   Bytes; a sequence may be split over two calls.
 * @param length Number of bytes.
 */
void rt_term_feed(RtTerm *term, const uint8_t *data, size_t length);

/** @brief Model of a terminal. @param term Terminal. @return The model given at creation. */
RtModel rt_term_model(const RtTerm *term);

/* The TD720 board of rt_tek.h, declared here so that this header does not need that one. */
typedef struct RtTd720 RtTd720;
typedef struct RtTek4014 RtTek4014;

/**
 * @brief The picture of the TD720 graphics board, for a program to paint (rt_td720_paint).
 * @param term Terminal.
 * @return The board, or NULL for a terminal without the board (not a TDV 2200, or
 *         graphics_board off) and for NULL.
 */
const RtTd720 *rt_term_graphics(const RtTerm *term);

/**
 * @brief Whether the host's bytes go to the graphics board now (after US, until CAN).
 * @param term Terminal.
 * @return true in graphics mode.
 */
bool rt_term_in_graphics(const RtTerm *term);

/**
 * @brief Whether the TD720 board waits for a light pen hit (ESC " 1 q, then ESC SUB, board
 *        1EB1). While it waits the host's bytes are held, not read; keys still go to the host.
 * @param term Terminal.
 * @return true while it waits.
 */
bool rt_term_light_pen_waiting(const RtTerm *term);

/**
 * @brief A light pen hit: the report goes to the host through the send callback (40h, X, Y,
 *        the end bytes; rt_td720_pen_hit), then the held host bytes are read. A program gives a
 *        mouse click on the picture here (rt_td720_dot_at turns the pixel into a dot).
 * @param term  Terminal.
 * @param dot_x Board dot 0-719.
 * @param dot_y Board dot 0-335, row 0 at the bottom.
 * @return true when a hit was awaited and reported.
 */
bool rt_term_light_pen(RtTerm *term, int dot_x, int dot_y);

/**
 * @brief Whether the TD720 board's keyboard cross-hair is up (ESC SUB without the light pen): the
 *        board has the keyboard, so no key goes to the host; each goes to rt_term_crosshair_key.
 * @param term Terminal.
 * @return true while it is up.
 */
bool rt_term_crosshair(const RtTerm *term);

/**
 * @brief A key for the cross-hair (rt_td720_cross_key); a pick goes out by the send callback.
 * @param term  Terminal.
 * @param code  Keyboard code: RT_TD720_KEY_ values, or the character of a typing key.
 * @param again The same key within 100 ms of the last one: the step grows.
 * @return true when the cross-hair was up and took the key.
 */
bool rt_term_crosshair_key(RtTerm *term, uint8_t code, bool again);

/**
 * @brief Put the cross-hair at a board dot, for a mouse (rt_td720_cross_to).
 * @param term  Terminal.
 * @param dot_x 0-719.
 * @param dot_y 0-335 from the bottom.
 * @return true when the cross-hair is up.
 */
bool rt_term_crosshair_to(RtTerm *term, int dot_x, int dot_y);

/**
 * @brief The VT100's Tektronix 4014 picture while its Tektronix mode is on (CSI ? 38 h until
 *        ESC ETX), for a program to show instead of the text screen (rt_tek4014_paint).
 * @param term Terminal.
 * @return The 4014, or NULL when the mode is off.
 */
const RtTek4014 *rt_term_tek4014(const RtTerm *term);

/**
 * @brief The VT100's Tektronix 4014 picture whether its mode is on or not: xterm keeps its
 *        Tektronix window after ESC ETX, so a program may keep showing it.
 * @param term Terminal.
 * @return The 4014 of a VT100, or NULL for another model.
 */
const RtTek4014 *rt_term_tek4014_picture(const RtTerm *term);

/**
 * @brief Whether the 4014 waits for a graphic input pick (ESC SUB).
 * @param term Terminal.
 * @return true while it waits.
 */
bool rt_term_gin_waiting(const RtTerm *term);

/**
 * @brief A graphic input pick: lead, HiX LoX HiY LoY to the host (rt_tek4014_gin).
 * @param term Terminal.
 * @param lead A key, or a mouse button as 'l', 'm' or 'r' ORed with 80h (xterm, vttest).
 * @param x    Units 0-1023 (rt_tek4014_unit_at turns a click into units).
 * @param y    Units 0-779 from the bottom.
 * @return true when a pick was awaited and sent.
 */
bool rt_term_gin(RtTerm *term, uint8_t lead, int x, int y);

/** @brief Number of rows: 25 or 24. @param term Terminal. @return Rows. */
int rt_term_rows(const RtTerm *term);

/** @brief Number of columns: 80, or 132 on a VT100 after DECCOLM, which is not carried out
 *  when RT_MAX_COLS is smaller. @param term Terminal.
 *  @return Columns. */
int rt_term_cols(const RtTerm *term);

/**
 * @brief Get the cells of a row, rt_term_cols of them, valid until the next feed or reset.
 * @param term Terminal.
 * @param row  Row from 0.
 * @return The cells, or NULL for a row that does not exist.
 */
const RtCell *rt_term_row(const RtTerm *term, int row);

/**
 * @brief Get the size of a line.
 * @param term Terminal.
 * @param row  Row from 0.
 * @return The size; RT_LINE_SINGLE for a row that does not exist.
 */
RtLineSize rt_term_line_size(const RtTerm *term, int row);

/**
 * @brief Version of the terminal: a number that is different after every change of a cell, the
 *        size of a line, a lamp or anything in RtState. Reset does not set it back.
 * @param term Terminal.
 * @return The version, never 0.
 */
uint32_t rt_term_version(const RtTerm *term);

/**
 * @brief Version of a row: the version of the terminal when the row last changed. The cursor alone
 *        does not change a row. Any number of readers can compare it with the one they kept.
 * @param term Terminal.
 * @param row  Row from 0.
 * @return The version, or 0 for a row that does not exist.
 */
uint32_t rt_term_row_version(const RtTerm *term, int row);

/** What the cursor and the screen as a whole look like. */
typedef struct
{
    int row;
    int col;
    bool cursor_visible;
    RtCursorStyle cursor_style;
    bool reverse_screen; /**< DECSCNM */
    bool video_on;       /**< STX and ETX, 2215 8.4 */
    bool app_cursor;     /**< DECCKM */
    bool app_keypad;     /**< DECKPAM, or the TDV numeric pad in Function mode */
    bool new_line;       /**< LNM: the Return key sends CR LF */
    bool extended;       /**< EC, 2215 3.1 */
    bool auto_repeat;    /**< DECARM, or AR of the 2215 */
    bool key_click;      /**< TDV mode 53 KC: the keyboard clicks (the program that shows the
                              terminal makes the sound) */
    bool smooth_scroll;  /**< DECSCLM, or RT of the 2215 */
    RtGrm grm;
    RtNational national;
} RtState;

/**
 * @brief Get the cursor and the modes.
 * @param term  Terminal.
 * @param state Filled in.
 */
void rt_term_state(const RtTerm *term, RtState *state);

/**
 * @brief Get a lamp. TDV 2200/9 4.3: 0 EXP, 1 APP, 2 BUSY, 3 MSG. VT100: L1 to L4. The lamp
 *        numbers 5 to 8 of CSI S, T and R are accepted and change nothing the host sees.
 * @param term Terminal.
 * @param lamp Lamp from 0 to RT_LAMPS - 1.
 * @return The state; RT_LAMP_OFF for a lamp that does not exist.
 */
RtLampState rt_term_lamp(const RtTerm *term, int lamp);

/**
 * @brief The CLEAR key of the TDV was pressed: puts out lamps L1 to L3 (2215 4.2.10) and takes
 *        away a privacy message; the bytes that came after the message are then carried out.
 * @param term Terminal.
 */
void rt_term_clear_key(RtTerm *term);

/**
 * @brief Clear the screen and put the cursor top left, for a menu choice of the program. The
 *        modes, tabs and lamps stay, and nothing is sent to the host: the CLEAR command of the
 *        C# emulator does the same (TerminalControlCommands.cs, ClearCommand).
 * @param term Terminal, or NULL for nothing.
 */
void rt_term_clear_screen(RtTerm *term);

/**
 * @brief Get what a PUSH key holds (2215 7.5).
 * @param term   Terminal.
 * @param key    Key from 1 to RT_PUSH_KEYS; 9 to 16 are keys 1 to 8 with SHIFT.
 * @param length Set to the number of bytes, 0 for an empty or unknown key.
 * @return The bytes, or NULL for an empty or unknown key.
 */
const uint8_t *rt_term_push_key(const RtTerm *term, int key, size_t *length);

/**
 * @brief Set what a PUSH key holds, as the terminal's own menu or a load from the host does.
 *        The keys stay through a reset: the TDV 2200 keeps them in EAROM ("PUSH-keys are ALWAYS
 *        permanent", TDV-2200/9 User's Guide).
 * @param term   Terminal.
 * @param key    Key from 1 to RT_PUSH_KEYS.
 * @param bytes  What it sends; may be NULL when length is 0 (the key is emptied).
 * @param length At most rt_term_push_capacity(key).
 * @return 0, or -1 for a bad argument or a string too long for the key.
 */
int rt_term_set_push_key(RtTerm *term, int key, const uint8_t *bytes, size_t length);

/**
 * @brief How many bytes a PUSH key can hold: 12 for keys 1 to 8, 32 for 9 to 12, 48 for 13 to
 *        16 (TDV 2215 manual 5.4.1; TDV-2200/9 User's Guide).
 * @param key Key from 1 to RT_PUSH_KEYS.
 * @return The size, or 0 for an unknown key.
 */
size_t rt_term_push_capacity(int key);

/**
 * @brief A count that goes up each time the host loads a PUSH key (ESC P P nn ... ST), so a
 *        program can keep the new keys as the real terminal does.
 * @param term Terminal.
 * @return The count; 0 for NULL.
 */
unsigned rt_term_push_loads(const RtTerm *term);

/**
 * @brief Count the sequences that were not carried out since creation or reset.
 * @param term Terminal.
 * @return The number of calls of the unhandled callback.
 */
uint32_t rt_term_unhandled(const RtTerm *term);

/**
 * @brief Get the Unicode character of a cell.
 * @param cell Cell.
 * @return The character; national sets as rt_national_unicode; sets 2 and 3 (font 2 and 3) by the
 *         table of the C# emulator (TdvCharacterGenerator.cs). 0 when Unicode has no character of
 *         that shape, and for font 4 and the NDSS sets, for which no table is held: draw it from
 *         the font ROM.
 */
uint32_t rt_cell_unicode(const RtCell *cell);

/**
 * @brief Get the character a national set has at a code, from the one table of the library. A
 *        drawing takes its glyphs from it too. The table is the C# emulator's, of the character
 *        ROM of the TDV 2200 (TdvCharacterGenerator.cs). 2215 9.1 differs: its ROM has a broken
 *        bar at 7E of Norwegian and Swedish and at 5E of German.
 * @param set  National set.
 * @param code Code.
 * @return The character; code itself where the set does not differ from ASCII.
 */
uint32_t rt_national_unicode(RtNational set, uint32_t code);

#endif
