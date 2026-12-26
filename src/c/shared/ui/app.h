/*
 * app.h - what ndterm and ndtermx do between the window and the terminal: the settings file,
 * the menu and its actions, connecting to an address or a host of the list, the statistics, the
 * status line and the tx and rx lamps. The window, the drawing and the clock are the program's.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Keys come in as KeyEvent (keys_in.h): F12 opens and closes the menu, Ctrl+F12 ends the program
 * at once, every other key goes to the menu while it is open and to the terminal otherwise.
 *
 * A host of the list sets the emulation and the keyboard language only while connected to it;
 * the file changes them only by the first page of the menu, and -m and -l of the command line
 * are not written into it (Ronny, 4 December 2026). A disconnect goes back to those defaults.
 *
 * One App is used by one thread.
 */
#ifndef APP_H
#define APP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "keys_in.h"
#include "menu.h"
#include "opcom.h"
#include "opcom_tool.h"
#include "options.h"
#include "saver.h"

/** With the setting saver = random, a new saver is picked this often (Ronny, 11 Dec 2026). */
#define SAVER_RANDOM_MS (10u * 60u * 1000u)
#include "pen_test.h"
#include "session.h"
#include "settings.h"

#define APP_PATH_MAX   512u /**< longest path of the settings file, with the NUL */
#define APP_STATUS_MAX 255u /**< longest status line, without the NUL */

/* The key row below the status line. Shared parts, so both programs name the keys the same
   way; ndtermx adds its keyboard between them (text_layer.h). Both start with a blank. */
#define APP_KEY_MENU " [ Menu F12 ]"
#define APP_KEY_QUIT "  [ Quit Ctrl+F12 ]"
/** The key row of ndterm. */
#define APP_KEY_ROW APP_KEY_MENU APP_KEY_QUIT

struct Mcp;

/** The program between its window and its terminal. Zero it, then app_start. */
typedef struct
{
    const char *program; /**< "ndterm" or "ndtermx", for the status line */
    Session session;
    Saver saver;           /**< the screen saver (saver.h; Win+Space, board command "saver") */
    bool picture_on;       /**< a picture file fills the screen (the board); any key ends it */
    bool picture_ended;    /**< it stopped: the program copies the terminal in full again */
    bool saver_ended;      /**< it stopped: the program copies the terminal in full again */
    int saver_width;       /**< pixels of the area the logo saver moves in; the program sets it */
    int saver_height;
    PenTest pen;           /**< the built-in light pen test (pen_test.h; F12 Screen, "pen") */
    DataLog data_log;          /**< the log of the connection while settings.datalog is on */
    uint64_t data_log_ms;      /**< when its text was last written away */
    Menu menu;
    char settings_file[APP_PATH_MAX]; /**< empty: the settings are not kept */
    AppSettings saved;                /**< as in the file: written when a setting changes */
    RtModel base_model;               /**< model and language of a disconnect: the file's, */
    RtLanguage base_language;         /**< those of -m and -l, or of the menu's first page */
    bool text_from_window; /**< the window gives typed text itself (ndtermx); see app_event */
    bool quit;             /**< the program is to end */
    bool menu_changed;     /**< the menu box must be drawn again; the program sets it false */
    bool toggle_keyboard;  /**< the menu asked to show or hide the drawn keyboard; the program
                                does it and sets it false */
    bool command_wanted;   /**< the command window ran menu.command (RP2350pc main.c) */
    bool format_sd;        /**< the menu asked to format the microSD card (RP2350pc main.c) */
    bool kermit_receive_wanted; /**< F12 Send "Kermit receive" was chosen (main.c) */
    bool kermit_busy;           /**< the program says a Kermit transfer runs: Esc stops it */
    bool kermit_cancel_wanted;  /**< Esc was pressed while kermit_busy (main.c cancels) */
    bool file_wanted;      /**< the Files page asked for menu.key on file menu.slot (main.c) */
    int video_pick;        /**< the menu picked a video mode (RP2350pc): its number in
                                menu.video_modes plus 1; the board uses it and sets it 0 */
    int test_picture;      /**< the menu asked for a test picture of the screen (RP2350pc):
                                1 grid, 2 frame and characters; the program shows it and sets
                                it 0 */
    bool model_changed;    /**< the terminal was made again: its screen copy must be zeroed;
                                the program sets it false */
    uint64_t now_ms;       /**< of the last app_tick */
    uint64_t saver_since_ms; /**< when the saver shown was started (random changes it) */
    uint64_t input_ms;     /**< of the last key or mouse (app_activity): the saver wait */
    uint64_t sent;         /**< bytes when last looked at, for the lamps */
    unsigned push_loads;   /**< rt_term_push_loads when last looked at */
    uint64_t received;
    uint64_t sent_ms; /**< when bytes last went out and came in */
    uint64_t received_ms;
    struct Mcp *mcp; /**< the MCP server of --mcp, or NULL; mcp.h */
    RtConnAskFn ask; /**< from app_set_ask, given to the session */
    void *ask_ctx;
    void *term_memory;       /**< memory for the terminal, set before app_start (rt_term_size
                                  bytes or more); NULL: allocated. The RP2350pc gives PSRAM. */
    size_t term_memory_size; /**< its bytes */
    uint32_t mcp_calls; /**< MCP tools called, for the statistics */
    /** The MCP tool terminal_screenshot: write what the program's window shows to a PNG file;
        set by a program with a window (ndtermx), NULL otherwise. Returns false with a reason. */
    /* --plot FILE --baud N: the file, fed by the clock in app_tick (app.c plot_poll) */
    uint8_t *plot_data;
    size_t plot_length;
    size_t plot_at;
    uint32_t plot_bps; /**< bytes a second; 0 = no plot running */
    uint64_t plot_start_ms;
    bool (*screenshot)(void *ctx, const char *path, char *error, size_t cap);
    /** The MCP tool terminal_pckey: press a key of the PC (an SDL key name such as "P", "F1",
        "Return") with "shift", "ctrl", "alt" joined by "+", through the window's own key
        handler; out gets the key log line. Set by ndtermx, NULL otherwise. */
    bool (*pc_key)(void *ctx, const char *key, const char *mods, char *out, size_t cap);
    /** The MCP tool terminal_mouse: the mouse to a pixel of the window, as in a picture of
        screenshot, and when button is not 0 (1 left, 2 middle, 3 right) a click there, through
        the window's own handler. Set by ndtermx, NULL otherwise. */
    void (*pc_mouse)(void *ctx, int x, int y, int button);
    void *screenshot_ctx;
    /* OPCOM mode (app_opcom): received bytes go to the engine, not to the terminal. */
    Opcom opcom;
    bool opcom_on;
    uint32_t opcom_serial; /**< opcom.log_serial when the menu was last told to draw */
    bool (*opcom_saved_tap)(void *ctx, const uint8_t *data, size_t length); /**< the tap there
                                                                                 before, put back
                                                                                 when it ends */
    void *opcom_saved_ctx;
    OpcomTool opcom_tool; /**< the OPCOM tool (F12 Send, "OPCOM tool"): the menu's page */
} App;

/**
 * @brief Read the settings file, lay the command line over it, make the terminal and connect to
 *        the address of the command line. Without an address the menu opens on its connect
 *        page, filled in with the last address.
 * @param app     Zeroed; set.
 * @param program "ndterm" or "ndtermx".
 * @param options The command line.
 * @param error   Gets a line of text for the user when -1 is returned, or when a line of the
 *                settings file could not be read (then 0 is returned and the line left out).
 * @param cap     Room in error.
 * @return 0, or -1 when the terminal could not be made or the address did not answer (as
 *         telnet, the program then ends).
 */
int app_start(App *app, const char *program, const AppOptions *options, char *error, size_t cap);

/**
 * @brief How the program asks the user while a connection is made (an unknown SSH host key, a
 *        password). Set before app_start, so that an address of the command line can ask too.
 * @param app The program.
 * @param ask Asks and waits for the answer (rt_conn.h); NULL: nothing is asked.
 * @param ctx Given to ask.
 */
void app_set_ask(App *app, RtConnAskFn ask, void *ctx);

/**
 * @brief One key or typed character from the window.
 * @param app   The program.
 * @param event The event.
 * @return true when the text the window gives for this key must be left out, because the key
 *         was carried out already. Only of use with text_from_window.
 */
bool app_event(App *app, const KeyEvent *event);

/**
 * @brief Take what came from the host, and look at the bytes for the lamps.
 * @param app    The program.
 * @param now_ms A clock in milliseconds that only goes forward.
 */
void app_tick(App *app, uint64_t now_ms);

/**
 * @brief Tell if the tx or rx lamp is lit; it must go out on time, so the program waits short.
 * @param app The program.
 * @return true while one is lit.
 */
bool app_lamps_lit(const App *app);

#define APP_LEDS_MAX 2 /**< tx and rx; the lamps of the keyboard are on the drawn keyboard */

/** Where a window program draws lamps on the status line, and how each one stands. */
typedef struct
{
    int count;
    int col[APP_LEDS_MAX];           /**< column of the blank cell left for the lamp, from 0 */
    RtLampState state[APP_LEDS_MAX]; /**< tx and rx are on while bytes go out or come in */
} AppLeds;

/**
 * @brief The status line.
 * @param app   The program.
 * @param lamps The lamps of the terminal, from its screen copy.
 * @param leds  NULL for a text line (ndterm): "tx (x) rx ( )" and the names of the lamps that
 *              are lit, none when none is. Otherwise a blank cell before "tx" and "rx" for
 *              the window to draw a lamp in, and leds gets where; the lamps of the keyboard
 *              are left out, as a window shows them on its drawn keyboard.
 * @param width Columns there is room for. Parts are separated by " |"; a part that does not fit
 *              is left out whole, never cut. The connection part is the address, "not connected"
 *              or "closed: ...".
 * @param text  Gets the text, ASCII, ended with NUL.
 * @param cap   Room in text.
 */
void app_status(const App *app, const RtLampState lamps[RT_LAMPS], AppLeds *leds, int width,
                char *text, size_t cap);

/**
 * @brief Show or hide the status line, and keep the choice in the settings (the F12 Screen
 *        page, or a key of the program: Win+B on the RP2350pc).
 * @param app The program.
 * @param on  true to show it.
 */
void app_set_statusbar(App *app, bool on);

/**
 * @brief Bring the menu up to date before it is drawn: how things stand and the statistics.
 * @param app The program.
 */
void app_prepare_menu(App *app);

/**
 * @brief Close the connection and go back to the default emulation and language: the
 *        Disconnect of the menu, for a button of the window.
 * @param app The program.
 */
void app_disconnect(App *app);

/**
 * @brief Connect to an address, with the model and language that are not those of a host;
 *        the address is kept as the last one, as from the connect page.
 * @param app     The program.
 * @param address Where.
 * @param error   Gets why it failed.
 * @param cap     Room in error.
 * @return 0, or -1.
 */
int app_connect(App *app, const RtConnAddress *address, char *error, size_t cap);

/**
 * @brief Connect to a host of the hosts list by its name, with its model and language.
 * @param app   The program.
 * @param name  Name of the host, as in the list (case counts).
 * @param error Gets why it failed.
 * @param cap   Room in error.
 * @return 0, or -1.
 */
int app_connect_host(App *app, const char *name, char *error, size_t cap);

/**
 * @brief End the program, after asking in the menu while connected: the Quit of the menu, for a
 *        button of the window.
 * @param app The program.
 */
void app_ask_quit(App *app);

/**
 * @brief Close the connection and free the terminal.
 * @param app The program, or NULL.
 */
void app_stop(App *app);

/**
 * @brief Start or stop the built-in light pen test (pen_test.h): the terminal's answers go to
 *        the test while it runs, Esc stops it.
 * @param app The program.
 * @param on  Start (true) or stop.
 */
void app_pen_test(App *app, bool on);

/**
 * @brief Start or stop the screen saver (saver.h). Any key stops it too (app_event); a program
 *        stops it on a mouse move.
 * @param app The program.
 * @param on  Start (true) or stop.
 */
void app_saver(App *app, bool on);

/**
 * @brief Start or stop OPCOM mode: while on, every received byte goes to the OPCOM engine
 *        (app->opcom, opcom.h) and not to the terminal, and the engine sends on the line.
 *        Starting gives an idle engine with an empty queue and log.
 * @param app The program.
 * @param on  Start (true) or stop.
 */
void app_opcom(App *app, bool on);

/**
 * @brief The file picked for the OPCOM tool has been read into opcom_tool_buffer (by the board's
 *        main.c or app_host_pc.c): the tool parses it and shows its page again.
 * @param app    The program.
 * @param name   The file's name.
 * @param length Its bytes, or -1 when it could not be read or was too big.
 */
void app_opcom_file(App *app, const char *name, long length);

/**
 * @brief Tell the app the user did something that is not a key (a mouse move or click), so the
 *        screen saver wait (setting "saverwait") starts again. Keys do this in app_event.
 * @param app The app.
 */
void app_activity(App *app);

#endif
