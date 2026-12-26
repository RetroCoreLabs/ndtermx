/*
 * rt_keys.h - TDV 2200 and VT100 keyboards: a key, the modifiers and the modes give bytes.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * No operating system and no memory allocation; all tables are constant. The functions keep no
 * state and may be called from any thread.
 *
 * Every function that gives bytes writes them into the caller's buffer and returns their number,
 * 1 or more, or one of the negative RT_KEYS_E_ values. It never returns 0. A NULL pointer gives
 * RT_KEYS_E_ARGUMENT; rt_keys_modes without a state gives all modes off.
 *
 * Sources named in the code:
 *   2200/9    TDV 2200/9 S User's Guide (ND), Tandberg Data
 *   2215      TDV 2215 Functional Specifications, Tandberg Data, publ. no. 5176
 *   VT420     VT420 Programmer Reference, EK-VT420-RM-002
 *   KB        keyboard specification of the C# RetroTerm, docs/spec/Keyboards/keyboard-spec.md
 *   TS        src/web/shared/keyboard of this repository
 */
#ifndef RT_KEYS_H
#define RT_KEYS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "retroterm/rt_term.h"

/** Room for the longest answer of any function here. */
#define RT_KEYS_MAX 8

/** Why a key gives no bytes. */
enum
{
    RT_KEYS_E_ARGUMENT = -1, /**< NULL pointer or a value outside its range */
    RT_KEYS_E_UNKNOWN = -2,  /**< no such key on this keyboard */
    RT_KEYS_E_SPACE = -3,    /**< the buffer is too small; nothing was written */
    RT_KEYS_E_NOTHING = -4,  /**< the key transmits nothing with these modifiers and modes */
    RT_KEYS_E_TEXT = -5,     /**< the key types a character: use rt_keys_char with the text */
    RT_KEYS_E_LOCAL = -6,    /**< the terminal acts on the key itself: see rt_keys_local */
    RT_KEYS_E_PUSH = -7,     /**< PUSH key: send what rt_term_push_key gives for it */
    RT_KEYS_E_LOCKED = -8,   /**< the key is disabled while LOCK is on */
    RT_KEYS_E_NO_CODE = -9   /**< the key has no known code: D54 */
};

/** Modifiers. The values of the first four are those of KeyModifiers in TS. */
enum
{
    RT_MOD_SHIFT = 1 << 0,
    RT_MOD_CTRL = 1 << 1,
    RT_MOD_ALT = 1 << 2,
    RT_MOD_META = 1 << 3,
    RT_MOD_CAPS = 1 << 4, /**< CAPS is on */
    RT_MOD_LOCK = 1 << 5  /**< LOCK (shift lock) is on */
};

/** Keys of the host computer. The values are the virtual key codes of TS (VK_); letters and
 *  digits are their upper case ASCII codes. */
enum
{
    RT_HOST_BACKSPACE = 8,
    RT_HOST_TAB = 9,
    RT_HOST_LINEFEED = 10,
    RT_HOST_RETURN = 13,
    RT_HOST_CAPS = 20,
    RT_HOST_ESCAPE = 27,
    RT_HOST_SPACE = 32,
    RT_HOST_PAGEUP = 33,
    RT_HOST_PAGEDOWN = 34,
    RT_HOST_END = 35,
    RT_HOST_HOME = 36,
    RT_HOST_LEFT = 37,
    RT_HOST_UP = 38,
    RT_HOST_RIGHT = 39,
    RT_HOST_DOWN = 40,
    RT_HOST_PRINT = 44,
    RT_HOST_INSERT = 45,
    RT_HOST_DELETE = 46,
    RT_HOST_PAD_0 = 96, /**< the digits follow: RT_HOST_PAD_0 + 9 is 9 */
    RT_HOST_PAD_MULTIPLY = 106,
    RT_HOST_PAD_PLUS = 107,
    RT_HOST_PAD_COMMA = 108,
    RT_HOST_PAD_MINUS = 109,
    RT_HOST_PAD_PERIOD = 110,
    RT_HOST_PAD_DIVIDE = 111,
    RT_HOST_F1 = 112, /**< F2 to F20 follow. On a VT100 F1 to F4 are PF1 to PF4 */
    RT_HOST_LSHIFT = 160,
    RT_HOST_RSHIFT = 161,
    RT_HOST_LCTRL = 162,
    RT_HOST_PAD_ENTER = 269, /**< no VK code of its own: 256 + RT_HOST_RETURN */
    /* Windows SDK 10.0.26100.0 um/WinUser.h: VK_PAUSE, VK_LWIN, VK_SCROLL and the VK_OEM_ keys.
       The OEM keys are named by their place on a Nordic keyboard (RetroCore HostKey.cs). */
    RT_HOST_PAUSE = 0x13,
    RT_HOST_LWIN = 0x5B,
    RT_HOST_SCROLL = 0x91,
    RT_HOST_NORDIC_AE = 0xBA,        /**< VK_OEM_1 */
    RT_HOST_OEM_PLUS = 0xBB,
    RT_HOST_OEM_COMMA = 0xBC,
    RT_HOST_OEM_MINUS = 0xBD,
    RT_HOST_OEM_PERIOD = 0xBE,
    RT_HOST_NORDIC_PIPE = 0xC0,      /**< VK_OEM_3, the key left of 1 */
    RT_HOST_NORDIC_AA = 0xDB,        /**< VK_OEM_4 */
    RT_HOST_NORDIC_APOS = 0xDC,      /**< VK_OEM_5 */
    RT_HOST_NORDIC_DIAERESIS = 0xDD, /**< VK_OEM_6 */
    RT_HOST_NORDIC_OE = 0xDE,        /**< VK_OEM_7 */
    RT_HOST_NORDIC_LESS = 0xE2       /**< VK_OEM_102 */
};

/** National keyboard layouts (2200/9 4.2), in the order of LANGUAGE_CODES in TS. */
typedef enum
{
    RT_LANG_NORWEGIAN,
    RT_LANG_DANISH,
    RT_LANG_SWEDISH,
    RT_LANG_GERMAN,
    RT_LANG_USASCII,
    RT_LANG_FRENCH,
    RT_LANG_SDS,
    RT_LANG_FAO,
    RT_LANG_ENGLISH,
    RT_LANG_SWISS,
    RT_LANG_FINNISH,
    RT_LANG_ICELANDIC,
    RT_LANG_COUNT
} RtLanguage;

/** How a character without a 7-bit code goes out on the line: TransportEncoding of the C#. */
typedef enum
{
    RT_ENCODING_8BIT, /**< ISO 8859-1; ? for a character above FF */
    RT_ENCODING_UTF8  /**< UTF-8, but a C1 control is its single byte */
} RtEncoding;

/** Modes of the terminal that decide what a key transmits. */
typedef struct
{
    bool extended;       /**< Extended Control Mode, TDV */
    bool app_cursor;     /**< DECCKM, VT100 */
    bool app_keypad;     /**< numeric pad in Function mode, TDV; DECKPAM, VT100 */
    bool new_line;       /**< LNM; no key looks at it, as in the C# emulator */
    RtLanguage language; /**< keyboard layout and 7-bit national set */
} RtKeyModes;

/** Colours of the key tops. */
typedef enum
{
    RT_KEY_WHITE,
    RT_KEY_ORANGE,
    RT_KEY_BROWN
} RtKeyColor;

/** What a key is; the first five values are those of TDVKeyFlags in TS. */
enum
{
    RT_KEY_MODIFIER = 1 << 0,  /**< SHIFT, CTRL */
    RT_KEY_LOCK = 1 << 1,      /**< CAPS, LOCK; has a lamp */
    RT_KEY_PUSH = 1 << 2,      /**< P1 to P8 */
    RT_KEY_FIXED = 1 << 3,     /**< same code in both states of Extended Control Mode */
    RT_KEY_PAD = 1 << 4,       /**< numeric pad */
    RT_KEY_TYPEWRITER = 1 << 5, /**< types a character */
    RT_KEY_SHIFT_ONLY = 1 << 6  /**< sends only with SHIFT or LOCK (A50; ROM 965313 flag bit 0) */
};

/** One key of the TDV 2200, known by its number, for example G53 (2200/9 appendix A). */
typedef struct
{
    const char *grid; /**< key number */
    const char *name; /**< Norwegian key top, or a description */
    char row;         /**< 'A' to 'G' */
    uint8_t column;
    RtKeyColor color;
    uint8_t flags; /**< RT_KEY_ bits */
    uint16_t host; /**< RT_HOST_ code of the PC key with the same label, or 0 */
} RtKeyInfo;

/** Labels of a key top, UTF-8. Any of them may be NULL. For a letter, primary is the capital. */
typedef struct
{
    const char *primary;
    const char *shifted;
    const char *alternative; /**< text on the front or above the key */
} RtKeyLabel;

/** Things the terminal does itself when a key is pressed (2200/9 4.1 and 8). */
typedef enum
{
    RT_LOCAL_NONE,
    RT_LOCAL_SHIFT,
    RT_LOCAL_CTRL,
    RT_LOCAL_CAPS,
    RT_LOCAL_LOCK,
    RT_LOCAL_ONLINE,      /**< LOCAL: on line or off line */
    RT_LOCAL_STOP_PRINT,  /**< CTRL and G51 */
    RT_LOCAL_START_PRINT, /**< CTRL and G52 */
    RT_LOCAL_MENU,        /**< CTRL and G53: configuration menu */
    RT_LOCAL_BREAK,       /**< CTRL and G54: BREAK signal on the line */
    RT_LOCAL_CLEAR        /**< CTRL and F54: lamps off, video on */
} RtKeyLocal;

/** Answer to a key. */
typedef struct
{
    int bytes;        /**< number of bytes written, or an RT_KEYS_E_ value */
    int key;          /**< TDV 2200 key that was meant, or RT_KEYS_E_UNKNOWN */
    RtKeyLocal local; /**< with RT_KEYS_E_LOCAL: what the terminal does */
    int push;         /**< with RT_KEYS_E_PUSH: PUSH key 1 to 16; otherwise 0 */
    unsigned mods;    /**< RT_MOD_ bits the key was pressed with */
} RtKeyPress;

/**
 * @brief Take the modes out of a terminal's state.
 * @param state    State from rt_term_state.
 * @param language Keyboard layout.
 * @return The modes.
 */
RtKeyModes rt_keys_modes(const RtState *state, RtLanguage language);

/**
 * @brief Give an RT_KEYS_E_ value as a word.
 * @param error Return value of a function here.
 * @return For example "key is text"; "no error" for 1 and up; "unknown error" otherwise.
 */
const char *rt_keys_error_name(int error);

/** @brief Number of TDV 2200 keys. @return Keys; they are numbered from 0. */
int rt_keys_count(void);

/**
 * @brief Describe a TDV 2200 key.
 * @param key Key from 0.
 * @return The description, or NULL for a key that does not exist.
 */
const RtKeyInfo *rt_keys_info(int key);

/**
 * @brief Find a key by its number.
 * @param grid Key number, for example "D47".
 * @return The key, or RT_KEYS_E_ARGUMENT or RT_KEYS_E_UNKNOWN.
 */
int rt_keys_find_grid(const char *grid);

/**
 * @brief Find a key by its name, in Norwegian or English; upper and lower case are the same.
 * @param name For example "HJELP", "help", "push1", "rollup".
 * @return The key, or RT_KEYS_E_ARGUMENT or RT_KEYS_E_UNKNOWN.
 */
int rt_keys_find_name(const char *name);

/**
 * @brief Find the TDV 2200 key that stands for a key of the host, for lighting it up.
 * @param host RT_HOST_ code.
 * @return The key, or RT_KEYS_E_UNKNOWN.
 */
int rt_keys_find_host(int host);

/**
 * @brief Let the Windows key (RT_HOST_LWIN) press FUNK, or leave it to the operating system.
 *
 * windowsKeyRule of src/shared/spec/tdv2200/pc-keymap.json (Ronny, 2026-12-09): FUNK on the Windows
 * key only on a terminal with no operating system under it, the RP2350pc board. Off at start, so
 * ndtermx under Windows or Linux leaves the key alone; the board's keyboard code turns it on.
 * @param on true: the Windows key presses FUNK (G51).
 */
void rt_keys_set_windows_key(bool on);

/**
 * @brief Find the key that ALT and a key of the host stand for, as in the C# emulator.
 * @param host  RT_HOST_ code.
 * @param shift SHIFT is held.
 * @return The key, or RT_KEYS_E_UNKNOWN.
 */
int rt_keys_find_alt(int host, bool shift);

/**
 * @brief Find the key that CTRL and a key of the host stand for, when that is another key than the
 *        host key alone presses: Ctrl+Tab is F47 (tabRule of
 *        src/shared/spec/tdv2200/pc-keymap.json, Ronny, 2026-12-11). The key is pressed without the
 *        4580's CTRL, which has no code for F47.
 * @param host RT_HOST_ code.
 * @return The key, or RT_KEYS_E_UNKNOWN: CTRL passes through to the key of rt_keys_find_host.
 */
int rt_keys_find_ctrl(int host);

/**
 * @brief Get the short code of a layout: no dk sv de us fr sds fao en ch fi is.
 * @param language Layout.
 * @return The code, or NULL for a layout that does not exist.
 */
const char *rt_keys_language_code(RtLanguage language);

/**
 * @brief Get the labels of a key.
 * @param key      Key from 0.
 * @param language Layout.
 * @param label    Filled in.
 * @return 1, or RT_KEYS_E_ARGUMENT.
 */
int rt_keys_label(int key, RtLanguage language, RtKeyLabel *label);

/**
 * @brief Tell what the terminal itself does with a key, 2200/9 4.1 and 8. rt_keys_tdv_code gives
 *        RT_KEYS_E_LOCAL for SHIFT, CTRL, CAPS, LOCK and LOCAL, and for CTRL and CLEAR, which
 *        sends nothing to the host and is the terminal's own CLEAR (measured on the 9 S firmware
 *        on 23 December 2026). The other CTRL functions are given here, not by rt_keys_tdv_code.
 * @param key  Key from 0.
 * @param mods RT_MOD_ bits.
 * @return RT_LOCAL_NONE when the key is for the host.
 */
RtKeyLocal rt_keys_local(int key, unsigned mods);

/**
 * @brief Number of the PUSH key, for rt_term_push_key.
 * @param key  Key from 0.
 * @param mods RT_MOD_ bits; SHIFT gives 9 to 16.
 * @return 1 to 16, or RT_KEYS_E_UNKNOWN for a key that is not a PUSH key.
 */
int rt_keys_push_number(int key, unsigned mods);

/**
 * @brief Bytes of a TDV 2200 function key. Typewriter keys, and the numeric pad in Numeric mode,
 *        give RT_KEYS_E_TEXT.
 * @param key   Key from 0.
 * @param mods  RT_MOD_ bits.
 * @param modes Modes.
 * @param out   Buffer.
 * @param cap   Its size; RT_KEYS_MAX is always enough.
 * @return Number of bytes, or an RT_KEYS_E_ value.
 */
int rt_keys_tdv_code(int key, unsigned mods, const RtKeyModes *modes, uint8_t *out, size_t cap);

/**
 * @brief Bytes of any TDV 2200 key as pressed on its own keyboard, typewriter keys included. As the
 *        keyboard of the C# emulator: LOCK disables the orange and brown keys that have not the
 *        same code in both modes, PUSH keys excepted, and does not shift; CTRL makes 01 to 1A of
 *        A to Z and 00 of the space bar, gives nothing with other letters, and has no effect on
 *        the rest;
 *        the numeric pad types digits, period and minus, and D54 nothing.
 * @param key   Key from 0.
 * @param mods  RT_MOD_ bits; ALT and META are not on this keyboard and have no effect.
 * @param modes Modes.
 * @param out   Buffer.
 * @param cap   Its size; RT_KEYS_MAX is always enough.
 * @return Number of bytes, or an RT_KEYS_E_ value.
 */
int rt_keys_tdv_press(int key, unsigned mods, const RtKeyModes *modes, uint8_t *out, size_t cap);

/**
 * @brief Bytes that a key of the host gives on a TDV 2200, as TDV2200KeyboardMapper of the C#
 *        emulator. ALT, or ALT and SHIFT, select a TDV key, which sends its extended code in both
 *        modes. CTRL with a letter, space, Backspace, 6, RT_HOST_ 221 and 226 give control codes.
 *        With Extended Control Mode off a key without modifiers has its simple code, with them its
 *        extended code. The numeric pad is text in both its modes.
 * @param host  RT_HOST_ code.
 * @param mods  RT_MOD_ bits.
 * @param modes Modes.
 * @param out   Buffer.
 * @param cap   Its size; RT_KEYS_MAX is always enough.
 * @return The answer, with the TDV key and the PUSH key that ALT selected. RT_KEYS_E_TEXT: wait for
 *         the text.
 */
RtKeyPress rt_keys_tdv_host(int host, unsigned mods, const RtKeyModes *modes, uint8_t *out,
                            size_t cap);

/**
 * @brief Bytes that a key of the host gives on a VT100, as VT100KeyboardMapper of the C# emulator.
 * @param host  RT_HOST_ code.
 * @param mods  RT_MOD_ bits.
 * @param modes Modes.
 * @param out   Buffer.
 * @param cap   Its size; RT_KEYS_MAX is always enough.
 * @return Number of bytes, or an RT_KEYS_E_ value. RT_KEYS_E_TEXT: wait for the text.
 */
int rt_keys_vt100_host(int host, unsigned mods, const RtKeyModes *modes, uint8_t *out, size_t cap);

/**
 * @brief The encoding of the line of a model, as TerminalProfile.cs of the C# emulator.
 * @param model Terminal model.
 * @return RT_ENCODING_8BIT for a TDV, RT_ENCODING_UTF8 for a VT100.
 */
RtEncoding rt_keys_encoding(RtModel model);

/**
 * @brief Bytes of a typed character, for either terminal. The 7-bit code by the table of
 *        ConvertToWireBytes in TDVCharacterSets.cs of the C# emulator; a character that has none
 *        is sent itself, as EncodeForTransport in TerminalProfile.cs.
 * @param codepoint Unicode character.
 * @param mods      RT_MOD_CTRL makes a control code (2215 6.2.1); the others have no effect,
 *                  the character already has them.
 * @param language  National set; RT_LANG_USASCII for a VT100.
 * @param encoding  Encoding of the line; rt_keys_encoding gives that of the model.
 * @param out       Buffer.
 * @param cap       Its size; RT_KEYS_MAX is always enough.
 * @return Number of bytes, or RT_KEYS_E_NOTHING (CTRL with a character that has no control code),
 *         RT_KEYS_E_SPACE or RT_KEYS_E_ARGUMENT. Above FFFF the 8-bit line gets two ?, one for
 *         each half of the character, as in the C# emulator.
 */
int rt_keys_char(uint32_t codepoint, unsigned mods, RtLanguage language, RtEncoding encoding,
                 uint8_t *out, size_t cap);

/**
 * @brief Bytes of pasted text: each character as rt_keys_char gives it, so the national
 *        characters of the language are sent by their 7-bit codes. As PasteText in
 *        TerminalCanvas.axaml.cs of the C# emulator: line ends are sent as they are, and there
 *        is no bracketed paste (a TDV 2200 and a VT100 have no mode 2004).
 * @param text     UTF-8; a byte that is not UTF-8 is sent as U+FFFD would be.
 * @param length   Bytes of text.
 * @param language National set; RT_LANG_USASCII for a VT100.
 * @param encoding Encoding of the line; rt_keys_encoding gives that of the model.
 * @param out      Buffer.
 * @param cap      Its size. Text whose bytes do not fit is left out, from the first character
 *                 that does not fit; 8 bytes a character is always enough.
 * @return Number of bytes written; 0 for a NULL pointer or a bad language.
 */
size_t rt_keys_text(const char *text, size_t length, RtLanguage language, RtEncoding encoding,
                    uint8_t *out, size_t cap);

#endif
