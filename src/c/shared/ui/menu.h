/*
 * menu.h - the box that F12 opens in ndterm and ndtermx: a list of hosts with Quick connect,
 * disconnect, the terminal model, the keyboard language, a TDV key or a break to send, and the
 * keys of the PC that can be given another TDV key.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * No operating system. The program tells the menu how things stand (menu_sync), gives it the
 * key events while it is open, carries out the action that comes back, and writes the box that
 * menu_draw gives over the screen. Up and Down choose, Return takes, Esc goes back one page and
 * closes the menu from the first, F12 closes it from any page. In a list a letter jumps to the
 * next item whose name starts with it. The text is English.
 *
 * Quick connect and the page of one host have the same form (Ronny, 6 December 2026): the first
 * row is the kind of connection, Telnet, SSH or Serial, chosen with Left and Right, and the rows
 * below it are those of that kind: host and port (and user for SSH), or device, speed and frame.
 * Return on a text row types into it. The address is kept as words of the command line
 * (rt_conn_describe), so the settings file is the same as before.
 */
#ifndef MENU_H
#define MENU_H

#include <stdbool.h>
#include <stddef.h>

#include "keys_in.h"
#include "opcom_tool.h"
#include "rtnet/rt_conn.h"
#include "settings.h"
#include "writer.h"

#define MENU_LINE_MAX    120u /**< longest typed address, without the NUL */
#define MENU_MESSAGE_MAX 80u  /**< longest message, without the NUL */
#define MENU_STATS_MAX   16   /**< rows of the statistics page */
#define MENU_STAT_LEN    72u  /**< longest row of it, without the NUL */

/** The pages of the menu. */
typedef enum
{
    MENU_PAGE_MAIN,
    MENU_PAGE_CONNECT,  /**< Quick connect: the form, and Connect; nothing is saved */
    MENU_PAGE_MODEL,    /**< TDV 2200 or VT100 */
    MENU_PAGE_LANGUAGE, /**< keyboard languages */
    MENU_PAGE_SEND,     /**< all keys of the TDV 2200 */
    MENU_PAGE_ALT,      /**< the keys that can be held with ALT, and what each sends */
    MENU_PAGE_ALT_PICK, /**< the TDV key for one of them */
    MENU_PAGE_HOSTS,    /**< the hosts of the settings, and "Add a host" */
    MENU_PAGE_HOST,     /**< one host: connect, its name, the form, model, language, delete */
    MENU_PAGE_STATS,    /**< rows given by the program with menu_stat */
    MENU_PAGE_COLOURS,  /**< the colour sets of rt_colours.h, and "Own colours" */
    MENU_PAGE_OWN,      /**< a line to type own colours on: "#RRGGBB #RRGGBB" */
    MENU_PAGE_VIDEO,    /**< the video modes of a board (video_modes); Return picks one */
    MENU_PAGE_MONITOR,  /**< what the monitor says of itself (monitor), for reading only */
    MENU_PAGE_HARDWARE, /**< the hardware of a board (hardware), for reading only */
    MENU_PAGE_LINE,     /**< the serial lines of a board (line_names) */
    MENU_PAGE_LINE_SET, /**< one line of MENU_PAGE_LINE (slot): Connect, Speed, Frame */
    MENU_PAGE_LINE_SPEED, /**< the speeds to pick for that line */
    MENU_PAGE_LINE_FRAME, /**< the frames (8N1 ...) to pick for that line */
    MENU_PAGE_PCKEYBOARD, /**< the layouts of a PC keyboard on a board, to pick */
    MENU_PAGE_FORMAT_SD,  /**< asks before the microSD card of a board is wiped */
    MENU_PAGE_COMMAND,    /**< a board's command window: a typed command, its answers above */
    MENU_PAGE_USB,      /**< the USB devices of a board (usb_lines), for reading only */
    MENU_PAGE_LOG,      /**< the last log lines of a board (log_lines), for reading only */
    MENU_PAGE_PUSH,      /**< the 16 PUSH keys and what each sends */
    MENU_PAGE_PUSH_EDIT, /**< one PUSH key (slot) typed on a line, <1B> for a byte */
    MENU_PAGE_FILES,     /**< the files of a board's stick or card (file_names); F-keys act */
    MENU_PAGE_VIEW,      /**< one file as text or hex (view_line), for reading */
    MENU_PAGE_FILE_NAME, /**< a new name for the chosen file, typed on a line */
    MENU_PAGE_FILE_DELETE, /**< asks before the chosen file is deleted; Y or N */
    MENU_PAGE_OPCOM,       /**< the OPCOM tool (opcom_tool), drawn by opcom_tool_draw; its
                                keys go to opcom_tool_event, not to menu_event */
    MENU_PAGE_QUIT       /**< "Disconnect and quit?" while connected; Y or N; the last page */
} MenuPage;

/** What the program does after an event. */
typedef enum
{
    MENU_NONE,         /**< nothing; draw the menu again */
    MENU_CLOSE,        /**< the menu closed */
    MENU_CONNECT,      /**< connect to the address in line (the words of the command line) */
    MENU_DISCONNECT,   /**< close the connection */
    MENU_SET_MODEL,    /**< use model */
    MENU_SET_LANGUAGE, /**< use language */
    MENU_PRESS,        /**< press key; the menu closed */
    MENU_BREAK,        /**< send a break; the menu closed */
    MENU_KERMIT_RECEIVE, /**< wait for a Kermit file from the host (a board); the menu closed */
    MENU_SET_KERMITAUTO, /**< the menu's settings.kermitauto */
    MENU_CLEAR,        /**< clear the screen of the terminal; the menu closed */
    MENU_PEN_TEST,     /**< start or stop the built-in light pen test (app_pen_test) */
    MENU_SET_ALT,      /**< the key of slot (rt_keymap.h) sends key (or RT_KEYMAP_DEFAULT, _NONE) */
    MENU_SAVE_HOSTS,   /**< the hosts in settings changed: take them and keep them */
    MENU_CONNECT_HOST, /**< connect to host number slot, with its model and language */
    MENU_SET_COLOURS,  /**< use colours (rt_colours.h) */
    MENU_SET_FONT,     /**< use the screen font in font */
    MENU_KEYBOARD,     /**< show or hide the drawn keyboard (ndtermx); the menu closed */
    MENU_SET_ECHO,     /**< local echo as in the menu's settings.echo */
    MENU_SET_ENTER,
    MENU_SET_MOUSESPEED,
    MENU_SET_STORAGE,    /**< the menu's settings.storage: where a board saves files */
    MENU_SET_SAVER,      /**< the screen saver as in the menu's settings.saver */ /**< the mouse speed as in the menu's settings.mousespeed (a board) */
    MENU_SET_DATALOG,
    MENU_SET_PCKEYBOARD,
    MENU_FORMAT_SD,      /**< wipe the board's microSD card and make it FAT32 (app.format_sd) */
    MENU_COMMAND,        /**< run the command in Menu.command (a board; app.command_wanted) */ /**< the PC keyboard layout as in the menu's settings.pckeyboard */   /**< the data log as in the menu's settings.datalog */
    MENU_SET_PUSH,      /**< PUSH key slot + 1 as in the menu's settings.push */     /**< what Return sends, as in the menu's settings.enter */
    MENU_SET_STATUSBAR, /**< the status line as in the menu's settings.statusbar */
    MENU_SET_VIDEO,    /**< use video mode number slot of video_modes (RP2350pc); the board
                            restarts */
    MENU_TEST_GRID,    /**< show the grid test picture (RP2350pc); the menu closed */
    MENU_TEST_FRAME,   /**< show the frame-and-characters test picture (RP2350pc); menu closed */
    MENU_PAGE_TEST,    /**< draw the pages ESC A to ESC L (page_test.h); the menu closed */
    MENU_FILE,         /**< do menu.key (a MenuFile) with file menu.slot (file_names) */
    MENU_OPCOM,        /**< open the OPCOM tool (opcom_tool) on MENU_PAGE_OPCOM */
    MENU_QUIT          /**< end the program */
} MenuAction;

/** What MENU_FILE asks for, in menu.key (the board's file browser, Ronny 11 December 2026). */
typedef enum
{
    MENU_FILE_PLOT,      /**< F1, and Return on a .PLT: draw it as Tektronix graphics */
    MENU_FILE_PLOT_SLOW, /**< F2: draw it as fast as a 9600 baud line brings it */
    MENU_FILE_VIEW,      /**< F3, and Return on any other file: show it (view_line) */
    MENU_FILE_SEND,      /**< F4: send it to the line, to the host */
    MENU_FILE_RENAME,    /**< F6, then a typed name in menu.line */
    MENU_FILE_DELETE,    /**< F8, after Yes */
    MENU_FILE_COPY,      /**< F5: copy it to the root of the next drive that is in */
    MENU_FILE_DRIVE,     /**< F9: show the next drive's files (sticks and card that are in) */
    MENU_FILE_ENTER,     /**< Return on a folder, or on "..": go into it, or up */
    MENU_FILE_MKDIR,     /**< F7, then a typed name in menu.line: a new folder here */
    MENU_FILE_KERMIT,    /**< F10: send it to the host by Kermit */
    MENU_FILE_PICTURE,   /**< Return on a .BMP: the picture on the screen, any key back */
    MENU_FILE_PICK       /**< Return on a file in pick mode (file_pick): the OPCOM tool takes it */
} MenuFile;

/** The menu. Zero it before the first use. */
typedef struct
{
    bool open;
    MenuPage page;
    int group; /**< on MENU_PAGE_MAIN: the group of rows shown; 0 the first page */
    int selected; /**< item of the page */
    char line[MENU_LINE_MAX + 1u];
    char command[MENU_LINE_MAX + 1u]; /**< the command of MENU_COMMAND */
    char last[MENU_LINE_MAX + 1u];       /**< the connect page starts with this; see menu_last */
    char message[MENU_MESSAGE_MAX + 1u]; /**< shown at the foot of the box until the next key */
    /* How things stand, from menu_sync. */
    AppSettings settings;
    bool connected;
    bool has_colours;    /**< the program draws itself (ndtermx): Colours, Screen font and
                              Keyboard show */
    bool keyboard_shown; /**< the drawn keyboard is shown; set by the program */
    bool has_tests;      /**< the program shows test pictures of its screen (RP2350pc): the two
                              Test picture rows */
    const char *const *video_modes; /**< names of the video modes of a board, set by the
                                         program; NULL: no Video mode row */
    int video_count;                 /**< how many */
    const char *const *video_texts;  /**< how each is shown ("720x400 70 Hz  (monitor: yes)");
                                          NULL: the names */
    const char *const *monitor; /**< lines about the monitor (the board's EDID report), set by
                                     the program; NULL: no Monitor row */
    int monitor_count;          /**< how many */
    const char *const *hardware; /**< lines about the hardware of a board (chip, memory, PSRAM),
                                      set by the program; NULL: no Hardware row */
    int hardware_count;          /**< how many */
    const char *const *usb_lines; /**< lines about the USB devices of a board; NULL: no row */
    int usb_count;                /**< how many */
    const char *const *file_names; /**< 8.3 names of the files of a board's drive; NULL: no
                                        Files row */
    const char *const *file_lines; /**< how each is shown ("TEAPOT.PLT    9776") */
    const bool *file_folder;       /**< which of them are folders (".." too); NULL: none */
    int file_count;                /**< how many */
    char file_drive[48];           /**< the drive and folder shown, for the title */
    bool (*view_line)(void *context, int line, char *out, size_t cap); /**< a line of the file
                                                                            on MENU_PAGE_VIEW */
    void *view_context;            /**< given to view_line */
    int view_count;                /**< lines of that file */
    char view_title[48];           /**< "TEAPOT.PLT, 9776 bytes, hex" */
    const char *const *log_lines; /**< the last log lines of a board; NULL: no row */
    int log_count;                /**< how many */
    const char *const *line_names; /**< the serial lines of a board for "serial:NAME,...":
                                        "uext1", "usb1"; NULL: the Hosts row, not Line */
    const char *const *line_texts; /**< how each is shown: "UEXT1 (UART0, GPIO0/1)" */
    int line_count;                /**< how many */
    int line_speed;                /**< on the Line pages: index of the speed */
    int line_frame;                /**< on the Line pages: index of the frame */
    /* The serial line in use, from app_prepare_menu: shown on the Line row and chosen when
       the Line page opens. Empty when the address is not a serial line. */
    char line_now[64];  /**< as people read it: "UEXT1 9600 8N1" (app_host_line_name) */
    char line_host[24]; /**< its name in the address: "uext1", "usb" */
    int line_baud;      /**< its speed */
    char line_fmt[4];   /**< its frame: "8N1" */
    bool is_board;       /**< a board with one fixed line (RP2350pc): nothing to quit to and
                              no session to end, so no Quit and no Disconnect row */
    const char *program; /**< "ndterm" or "ndtermx", for "Quit ..."; NULL: "Quit" */
    /* The values of the action that was given back. */
    RtModel model;
    RtLanguage language;
    int key;
    RtColours colours;
    char font[SETTINGS_LAST_MAX + 1u];
    int slot;    /**< slot of rt_keymap.h, or host number on the host pages */
    int editing; /**< on a form page: the row whose text is typed in line; 0: none */
    RtConnAddress form; /**< the address of the form; host is the device for Serial */
    char form_other[RT_CONN_HOST_MAX + 1u]; /**< the host of the other kind: the device while
                                                 Telnet or SSH is chosen, the host while Serial */
    char stats[MENU_STATS_MAX][MENU_STAT_LEN + 1u];
    int stat_count;
    const OpcomTool *opcom_tool; /**< drawn on MENU_PAGE_OPCOM; set by the program */
    bool file_pick; /**< the Files page picks a file for the OPCOM tool: Return picks, only F9
                         acts, Esc goes back to MENU_PAGE_OPCOM */
} Menu;

/**
 * @brief Open the menu on a page.
 * @param menu The menu.
 * @param page MENU_PAGE_MAIN, or MENU_PAGE_HOSTS at a start without an address;
 *             MENU_PAGE_CONNECT starts its form with the last address (menu_last).
 */
void menu_open(Menu *menu, MenuPage page);

/**
 * @brief Tell the menu how things stand; call it before menu_event and menu_draw.
 * @param menu      The menu.
 * @param settings  The settings in use.
 * @param connected A connection is open.
 */
void menu_sync(Menu *menu, const AppSettings *settings, bool connected);

/**
 * @brief Give the address of the last connect, as words of the command line; Quick connect and
 *        a new host start with it.
 * @param menu The menu.
 * @param text The address, for example "localhost 2323".
 */
void menu_last(Menu *menu, const char *text);

/**
 * @brief Start the rows of the statistics page again; call it, then menu_stat for each row,
 *        before menu_draw.
 * @param menu The menu.
 */
void menu_stats_clear(Menu *menu);

/**
 * @brief Add a row to the statistics page; rows past MENU_STATS_MAX are left out.
 * @param menu The menu.
 * @param text The row.
 */
void menu_stat(Menu *menu, const char *text);

/**
 * @brief Show a message at the foot of the box, for example why a connect failed.
 * @param menu The menu.
 * @param text The message.
 */
void menu_message(Menu *menu, const char *text);

/**
 * @brief Take one key event while the menu is open.
 * @param menu  The menu.
 * @param event The event.
 * @return What to do; the values of the action are in the menu.
 */
MenuAction menu_event(Menu *menu, const KeyEvent *event);

/**
 * @brief Rows the menu box takes, for a program that writes over a window and must clear what a
 *        higher box left. The page alone does not tell: the groups Send, Screen, Information and
 *        Config are all MENU_PAGE_MAIN, and the row Disconnect comes and goes.
 * @param menu The menu, after menu_sync.
 * @param rows Rows of the screen, as given to menu_draw.
 * @return The height with both edges; 0 when the menu is closed or does not fit.
 */
int menu_box_height(const Menu *menu, int rows);

/**
 * @brief Write the box over the screen of the terminal, as ANSI codes and UTF-8.
 * @param menu The menu.
 * @param rows Rows the box may use from the top: those of the terminal's screen, so that the
 *             status line below it stays in sight.
 * @param cols Columns of the window.
 * @param buf  Gets the bytes, and a 0 after them.
 * @param cap  Room in buf, the 0 included.
 * @return Number of bytes, the 0 not counted; 0 when the menu is closed, the box did not fit,
 *         or for a NULL pointer.
 */
size_t menu_draw(const Menu *menu, int rows, int cols, char *buf, size_t cap);

/** In the text of menu_box_row: the part between the two is drawn as chosen (black on white).
    Neither takes a column. */
#define MENU_ROW_ON  "\x01"
#define MENU_ROW_OFF "\x02"

/**
 * @brief One row of a menu box: frame, the text cut or filled to the width, frame. Shared by
 *        every box drawn over the terminal (the menu, the OPCOM tool), so they look the same.
 * @param w      The writer.
 * @param row    Screen row, from 0.
 * @param col    Screen column of the left frame, from 0.
 * @param width  Columns of the box with its frame.
 * @param text   The text, UTF-8; counted in characters.
 * @param chosen Drawn inverted (black on white), as the chosen row.
 */
void menu_box_row(Writer *w, int row, int col, int width, const char *text, bool chosen);

/**
 * @brief The top edge of a menu box with its title, or the bottom edge.
 * @param w     The writer.
 * @param row   Screen row, from 0.
 * @param col   Screen column, from 0.
 * @param width Columns of the box.
 * @param title The title on the top edge; NULL for the bottom edge.
 */
void menu_box_edge(Writer *w, int row, int col, int width, const char *title);

/**
 * @brief The two lines of a key bar: each key over its word, in columns as wide as the longer
 *        of the two and two blanks (the Files page, Ronny 11 December 2026). Columns that do
 *        not fit in cap are left out.
 * @param keys      The keys ("F1", "Return").
 * @param names     The word for each.
 * @param count     How many.
 * @param key_line  Gets the line of keys, ended with NUL.
 * @param name_line Gets the line of words, ended with NUL.
 * @param cap       Room in each of the two.
 */
void menu_key_columns(const char *const *keys, const char *const *names, size_t count,
                      char *key_line, char *name_line, size_t cap);

/**
 * @brief The English name of a keyboard language, for example "Norwegian".
 * @param language The language.
 * @return The name; "?" for a value out of range.
 */
const char *menu_language_name(RtLanguage language);

#endif
