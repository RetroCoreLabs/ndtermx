/*
 * rt_tek.h - Tektronix graphics, the low level: the decoder of the Tektronix coordinate stream
 * and the TDV 2200's TD720 graphics board picture it draws into.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Ported from the C# RetroTerm (commit 075d315, 9 December 2026), src/RetroTerm.Core/Terminal/
 * Graphics: TektronixVectorDecoder.cs, TektronixPlotter.cs (the board picture path),
 * Td720Picture.cs and Td720LinePatterns.cs. Every board rule cites the TD720 board ROM 067141
 * address the C# read it from. Ronny decided on 10 December 2026 that the C library keeps the
 * board's own picture, as the C# does (not the step list of docs/c/tektronix.md).
 *
 * Nothing here switches a terminal between text and graphics; that is the terminal's part and
 * is aligned later with the emu-tdv2200-9 emulation. No allocation: the caller owns both
 * structs (the picture is 30 KB, so on the RP2350pc it can go in PSRAM).
 */
#ifndef RETROTERM_RT_TEK_H
#define RETROTERM_RT_TEK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "retroterm/rt_render.h"

/** What incoming bytes mean (TektronixMode). */
typedef enum
{
    RT_TEK_ALPHA,      /**< text: every byte goes back to the caller */
    RT_TEK_GRAPH,      /**< GS: points draw lines from the last one */
    RT_TEK_POINT,      /**< FS: points light single dots */
    RT_TEK_INCREMENTAL /**< RS: one-step moves (4014 manual, Table F-5) */
} RtTekMode;

/** The decoder of the coordinate stream. Read its fields; change them through the calls. */
typedef struct
{
    RtTekMode mode;
    bool next_starts_figure; /**< the next point moves instead of drawing */
    bool bell_draws;         /**< GS BEL xy draws (4110 reference 7-13); off for the TD720 */
    bool beam_on;            /**< incremental plot: P on, SP off */
    int last_x;              /**< last point, Tektronix units, 0 at the left */
    int last_y;              /**< last point, 0 at the BOTTOM */
    int incremental_ignored; /**< bytes in incremental plot that are none of Table F-5 */
    /* The four pieces of a coordinate, kept between points: a host sends only what changed. */
    int high_y;
    int low_y;
    int high_x;
    int low_x;
    bool low_y_seen; /**< a high byte after the low Y is the high X */
} RtTekDecoder;

/**
 * @brief Called with every finished point, in Tektronix units (x from the left, y from the
 *        bottom). The decoder's next_starts_figure and mode tell a move from a draw.
 */
typedef void (*RtTekPoint)(void *context, const RtTekDecoder *decoder, int x, int y);

/** @brief Full reset: alpha mode, nothing kept. @param d The decoder. */
void rt_tek_reset(RtTekDecoder *d);

/**
 * @brief The next point moves, and a half-read coordinate is dropped (every mode change).
 * @param d The decoder.
 */
void rt_tek_begin_figure(RtTekDecoder *d);

/**
 * @brief Feed one byte.
 * @param d       The decoder.
 * @param byte    The byte from the host.
 * @param point   Called for each finished point; may be NULL.
 * @param context Given to point.
 * @return true when the decoder took the byte; false when the caller handles it (every byte in
 *         alpha mode, and control codes other than GS FS RS US CAN in a drawing mode; a BEL that
 *         makes the next vector draw also returns false, so the caller still rings).
 */
bool rt_tek_feed(RtTekDecoder *d, uint8_t byte, RtTekPoint point, void *context);

#define RT_TD720_WIDTH     720 /**< board dots across (Td720Picture.Width) */
#define RT_TD720_HEIGHT    336 /**< board dots up */
#define RT_TD720_ROW_BYTES ((RT_TD720_WIDTH + 7) / 8)

/** The TD720 board: its picture, writing mode, line patterns and last point. Tagged so that
    rt_term.h can name it without including this header. */
typedef struct RtTd720
{
    uint8_t dots[RT_TD720_HEIGHT][RT_TD720_ROW_BYTES]; /**< row y from the BOTTOM; bit 7 left */
    int writing_mode;          /**< F04C: 0 draws (OR), 1 erases (AND NOT), 2 inverts (XOR) */
    int pattern;               /**< F071: the line pattern, 0 to 7 */
    uint8_t user_patterns[30]; /**< F2BF-F2DC: the three host patterns, 10 bytes each */
    bool coordinates_are_dots; /**< ESC "5;1h: board dots, not Tektronix units */
    int last_x;                /**< last point in Tektronix units */
    int last_y;
    int text_x;        /**< F014: where the next character is drawn, in dots */
    int text_y;        /**< F016: its bottom row, in dots from the bottom */
    int text_margin;   /**< F07A: where CR goes, 0 or 360 */
    bool pen_selected; /**< F0A9: ESC SUB starts the light pen, not the cross-hair (ESC " 1 q) */
    bool pen_waiting;  /**< 1EB1: waiting for one light pen hit */
    int pen_saved_x;   /**< the text point, kept while the pen waits (1EBE-1EC5) */
    int pen_saved_y;
    uint8_t report_end[2]; /**< F0A7, F0A8: bytes after a report; FFh is none (ESC " p1;p2 l) */
    bool skip_text;        /**< F059: after a reply, printable bytes are dropped (080B) */
    /* The keyboard cross-hair, ESC SUB with the pen not selected (ROM 1BF7-1EB0) */
    bool cross_active;     /**< F072 = 4: the board has the keyboard and reads the host itself */
    bool cross_shown;      /**< F322: it is in the picture now */
    bool cross_step_grows; /**< F05E, ESC " 15 ; n h: a repeated arrow steps 1, 3, 5 ... 20 dots */
    bool cross_draws;      /**< F060, ESC " 16 ; n h: a move draws a line */
    int cross_x;           /**< F035, dots; kept from one ESC SUB to the next */
    int cross_y;           /**< F037, dots from the bottom */
    int cross_step;        /**< F31C and F31E, which always hold the same value */
    int cross_last_key;    /**< F320 */
    uint8_t cross_last_byte; /**< F321: the host byte before, to see ESC FF and ESC ENQ */
    int cross_saved_mode;  /**< F061: the writing mode before ESC SUB */
    int cross_saved_x;     /**< the text point, kept while it is up (1BFC, 1C00) */
    int cross_saved_y;
} RtTd720;

/**
 * @brief The board after start-up: picture cleared, draw mode, pattern 0, host patterns solid
 *        (FFh), Tektronix units.
 * @param b The board.
 */
void rt_td720_reset(RtTd720 *b);

/** @brief Every dot off (board 0A5E). @param b The board. */
void rt_td720_clear(RtTd720 *b);

/**
 * @brief Set the writing mode as ESC / n d does; 3 and above are ignored (board 07E9).
 * @param b    The board.
 * @param mode 0, 1 or 2.
 * @return true when taken.
 */
bool rt_td720_set_writing_mode(RtTd720 *b, int mode);

/**
 * @brief Whether a dot is on; outside the picture it is off.
 * @param b The board. @param x 0-719. @param y 0-335 from the bottom.
 * @return true when lit.
 */
bool rt_td720_is_lit(const RtTd720 *b, int x, int y);

/** @brief Write one dot through the writing mode; outside the picture it is dropped.
@param b The board. @param x Dot x. @param y Dot y from the bottom. */
void rt_td720_write_dot(RtTd720 *b, int x, int y);

/** @brief Invert one dot whatever the mode (board 0ACB). @param b The board.
@param x Dot x. @param y Dot y from the bottom. */
void rt_td720_invert_dot(RtTd720 *b, int x, int y);

/**
 * @brief Select a line pattern by the final byte of a short ESC (board 03BC).
 * @param b The board. @param final The byte after ESC.
 * @return true when it picks a pattern.
 */
bool rt_td720_select_pattern(RtTd720 *b, uint8_t final);

/**
 * @brief Define a host pattern from ESC / ... a, b or c (board 0318-0343).
 * @param b       The board.
 * @param final   'a', 'b' or 'c'.
 * @param numbers The sequence's numbers.
 * @param count   How many; 0 counts as one 0.
 * @return true when final was a, b or c.
 */
bool rt_td720_define_pattern(RtTd720 *b, uint8_t final, const int *numbers, int count);

/**
 * @brief Draw one line between two board dots, as the board's line routine 0811 walks it, in the
 *        selected pattern and through the writing mode.
 * @param b      The board.
 * @param from_x First end x, in dots.
 * @param from_y First end y, in dots from the bottom.
 * @param to_x   Second end x.
 * @param to_y   Second end y, from the bottom.
 */
void rt_td720_line(RtTd720 *b, int from_x, int from_y, int to_x, int to_y);

/** @brief Tektronix units to board dot x (board 0B4A, rounded by 0BB6). @param x Units.
@return The dot. */
int rt_td720_dot_x(int x);

/** @brief Tektronix units to board dot y (board 0B80, rounded by 0BB6). @param y Units.
@return The dot. */
int rt_td720_dot_y(int y);

/**
 * @brief A byte for the board's text (after US, between drawings): 20h-7Eh drawn in ROM font 0,
 *        set dots only (0F7E, 125D); CR to the margin (0662); LF, VT, BS, HT by a line or an
 *        advance (0647, 0656, 062C, 063B) with the board's edge rules (06A2-072D).
 * @param b    The board.
 * @param byte The byte.
 * @return true when the board took it; false for BEL and ESC, which the caller handles, and for
 *         bytes the board ignores.
 */
bool rt_td720_text(RtTd720 *b, uint8_t byte);

#define RT_TD720_PARAMS 10 /**< numbers the board's parser keeps (04FF) */

/**
 * @brief An ESC " sequence of the board: p q selects the light pen (1) or the cross-hair (0) for
 *        ESC SUB, other values ignored (0394, 1BC6); 5 ; n h takes points as board dots (n 1) or
 *        Tektronix units (n 0); 9 h erases the picture, not the text; 15 and 16 ; n h are the cross-hair's switches (04DD, 04E8);
 *        p1 ; p2 l sets the two report end bytes (03EB). Others are not built.
 * @param b       The board.
 * @param numbers The numbers, missing ones 0.
 * @param count   How many were given.
 * @param final   The final byte.
 * @return true when the board acted on it.
 */
bool rt_td720_sequence(RtTd720 *b, const int *numbers, int count, uint8_t final);

/**
 * @brief ESC SUB: with the light pen selected the board waits for one hit (1EB1), keeping the
 *        text point. Without it the keyboard cross-hair starts (rt_td720_start_cross).
 * @param b The board.
 * @return true when the pen now waits.
 */
bool rt_td720_start_pen(RtTd720 *b);

/**
 * @brief A light pen hit at a board dot: the report (1EF6-1F19), and the pen stops waiting, the
 *        text point is put back and printable bytes after it are skipped (EndLightPen of the C#).
 * @param b     The board.
 * @param dot_x 0-719.
 * @param dot_y 0-335 from the bottom.
 * @param out   Gets the report: 40h, X high, X low, Y high, Y low (each (v >> 5) + 20h and
 *              (v & 1Fh) + 20h; Tektronix units unless coordinates_are_dots), the end bytes.
 * @return The length of the report (5 to 7), or 0 when no hit was awaited.
 */
int rt_td720_pen_hit(RtTd720 *b, int dot_x, int dot_y, uint8_t out[7]);

/** Keyboard codes of the arrow keys (src/shared/spec/tdv2200/keys.json C48, A48, B49, B47). */
enum
{
    RT_TD720_KEY_UP = 0xB1,
    RT_TD720_KEY_DOWN = 0xB2,
    RT_TD720_KEY_RIGHT = 0xB3,
    RT_TD720_KEY_LEFT = 0xB4,
    RT_TD720_KEY_OTHER = 0xFF /**< any key with a code of 7Fh and up: no pick, no move */
};

#define RT_TD720_REPORT_MAX 7 /**< key, X, Y (two bytes each) and two end bytes */

/**
 * @brief ESC SUB with the light pen not selected: the keyboard cross-hair (1BF7), 25 dots wide
 *        and 19 high, drawn by inverting. The blinking of ESC " 12 ; 1 h is not built: it stays.
 * @param b The board.
 */
void rt_td720_start_cross(RtTd720 *b);

/**
 * @brief A key while the cross-hair is up (1C7E): an arrow moves it, a code below 7Fh is the pick
 *        and ends it, any other code hides it until the next move.
 * @param b     The board.
 * @param code  The key's keyboard code, or RT_TD720_KEY_OTHER.
 * @param again The same key within 5 board ticks of the last (100 ms at the 50 Hz that RetroTerm
 *              assumes): the step grows.
 * @param out   Gets the report of a pick: the key, X, Y as rt_td720_pen_hit, the end bytes.
 * @return Length of the report, 0 when there is none.
 */
int rt_td720_cross_key(RtTd720 *b, uint8_t code, bool again, uint8_t out[RT_TD720_REPORT_MAX]);

/**
 * @brief A host byte while the cross-hair is up (1CE1): CR ends it, ESC ENQ reports X and Y and
 *        ends it, ESC FF sends the end bytes, erases the picture and ends it; others do nothing.
 * @param b    The board.
 * @param byte The byte.
 * @param out  Gets what goes to the host.
 * @return Its length, 0 for nothing. cross_active tells whether the cross-hair ended.
 */
int rt_td720_cross_host(RtTd720 *b, uint8_t byte, uint8_t out[RT_TD720_REPORT_MAX]);

/**
 * @brief Put the cross-hair at a dot, for a mouse. Not on the TD720, which moves it by keys only.
 * @param b     The board.
 * @param dot_x 0-719, clamped.
 * @param dot_y 0-335 from the bottom, clamped.
 */
void rt_td720_cross_to(RtTd720 *b, int dot_x, int dot_y);

/**
 * @brief The board dot under a pixel of a surface the picture was painted on with
 *        rt_td720_paint, for a mouse click.
 * @param area  The area given to rt_td720_paint.
 * @param px    The pixel's x on the surface.
 * @param py    The pixel's y.
 * @param dot_x Gets 0-719.
 * @param dot_y Gets 0-335 from the bottom.
 * @return true when the pixel is inside the area.
 */
bool rt_td720_dot_at(RtRect area, int px, int py, int *dot_x, int *dot_y);

/**
 * @brief The point callback for rt_tek_feed: a move, a point (FS) or a vector into the picture.
 * @param context The RtTd720.
 * @param decoder The decoder that finished the point.
 * @param x       The point's x as it arrived (board dots when coordinates_are_dots).
 * @param y       Its y, from the bottom.
 */
void rt_td720_point(void *context, const RtTekDecoder *decoder, int x, int y);

/**
 * @brief Paint the picture into a part of a surface, scaled to fit it (nearest dot), lit dots in
 *        ink and the rest in ground. Any window size; the same picture always gives the same
 *        pixels.
 * @param b       The board.
 * @param surface Where.
 * @param area    The part of the surface the 720 x 336 picture fills.
 * @param ink     Colour of a lit dot (0xAARRGGBB).
 * @param ground  Colour of a dark dot.
 */
void rt_td720_paint(const RtTd720 *b, const RtSurface *surface, RtRect area, uint32_t ink,
                    uint32_t ground);

/* ---- A plain Tektronix 4014 (xterm's Tektronix mode in the VT100, CSI ? 38 h) ---- */

#define RT_TEK4014_WIDTH  1024 /**< 4010 units across: the 10 bits a GIN report carries */
#define RT_TEK4014_HEIGHT 780  /**< units up */
#define RT_TEK4014_ROW_BYTES (RT_TEK4014_WIDTH / 8)

/** What the terminal must do after a byte (rt_tek4014_feed). */
typedef enum
{
    RT_TEK4014_NONE,   /**< nothing */
    RT_TEK4014_REPLY,  /**< send the reply rt_tek4014_feed wrote (ESC ENQ) */
    RT_TEK4014_BELL,   /**< ring the bell */
    RT_TEK4014_LEAVE   /**< ESC ETX: back to the text screen */
} RtTek4014Action;

/** A Tektronix 4014 as a storage tube: vectors and alpha text stay until PAGE (ESC FF).
    Tagged so that rt_term.h can name it without including this header. */
typedef struct RtTek4014
{
    uint8_t dots[RT_TEK4014_HEIGHT][RT_TEK4014_ROW_BYTES]; /**< row y from the BOTTOM */
    RtTekDecoder decoder;
    int last_x;   /**< the beam, in units */
    int last_y;
    int alpha_x;  /**< where the next character goes: its left edge */
    int alpha_y;  /**< its bottom row */
    int size;     /**< character size, 0 (ESC 8, 74 x 35) to 3 (ESC ;, 133 x 64) */
    int margin;   /**< 0, or 512 after a line feed past the bottom */
    int pattern;  /**< line style ESC ` a b c d, 0 to 4: solid, dotted, dot-dash, short, long */
    bool drew;    /**< a vector was drawn since alpha mode was left; CR then goes to margin 1 */
    bool gin;     /**< ESC SUB: waiting for a graphic input pick */
    bool bypass;  /**< ESC CAN, ENQ or SUB: characters are not drawn (the host's echo) until BEL,
                       CR, LF, US, ESC FF or ESC ETB (4014 user manual, Table 2-1) */
    int esc;      /**< 1 after ESC */
} RtTek4014;

/** @brief Erase, home, alpha mode, size 0, margin 0, GIN off. @param p The 4014. */
void rt_tek4014_reset(RtTek4014 *p);

/**
 * @brief Feed one byte from the host.
 * @param p     The 4014.
 * @param byte  The byte.
 * @param reply Gets the reply for RT_TEK4014_REPLY: status byte, HiX LoX HiY LoY.
 * @return What the terminal must do.
 */
RtTek4014Action rt_tek4014_feed(RtTek4014 *p, uint8_t byte, uint8_t reply[5]);

/**
 * @brief A GIN pick: the report lead (a key, or a mouse button as l, m or r with bit 7, as xterm
 *        sends and vttest reads), then HiX LoX HiY LoY, X first (070-5141-01 p.7-335); GIN ends.
 * @param p      The 4014.
 * @param lead   The first byte.
 * @param x      Units 0-1023.
 * @param y      Units 0-779 from the bottom.
 * @param report Gets the 5 bytes.
 * @return 5, or 0 when GIN was not waiting.
 */
int rt_tek4014_gin(RtTek4014 *p, uint8_t lead, int x, int y, uint8_t report[5]);

/**
 * @brief Paint the picture into a part of a surface, scaled to fit (nearest unit).
 * @param p The 4014. @param surface Where. @param area The part filled.
 * @param ink Lit. @param ground Dark.
 */
void rt_tek4014_paint(const RtTek4014 *p, const RtSurface *surface, RtRect area, uint32_t ink,
                      uint32_t ground);

/**
 * @brief The unit under a pixel of the area rt_tek4014_paint filled, for a mouse click.
 * @param area The area. @param px Pixel x. @param py Pixel y.
 * @param x Gets units 0-1023. @param y Gets units 0-779 from the bottom.
 * @return true when the pixel is inside.
 */
bool rt_tek4014_unit_at(RtRect area, int px, int py, int *x, int *y);

#endif
