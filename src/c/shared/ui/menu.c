/*
 * menu.c - the box that F12 opens in ndterm.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "menu.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "options.h"
#include "saver.h"
#include "retroterm/rt_keys.h"
#include "writer.h"

#define BOX_WIDTH   76 /* columns of the box with its frame, when the window is wide enough */
#define TEXT_MAX    160u
#define PAGE_STEP   10 /* items moved by Page Up and Page Down */
#define MAIN_MAX    (ITEM_QUIT + 1) /* rows of the first page, at most: every item */
#define FORM_MAX    12 /* rows of a form page, at most */
#define PICK_EXTRA  2 /* the first items of the key pick page: the key at first, and none */
#define ESC_TEXT    "\x1b"
#define FRAME_H     "\xe2\x94\x80" /* box drawing: light horizontal */
#define FRAME_V     "\xe2\x94\x82"
#define FRAME_TL    "\xe2\x94\x8c"
#define FRAME_TR    "\xe2\x94\x90"
#define FRAME_BL    "\xe2\x94\x94"
#define FRAME_BR    "\xe2\x94\x98"

/* The rows of the form pages (Quick connect and one host). Which of them a page shows depends
   on the page and on the kind of connection: form_rows. 0 is no row, for Menu.editing. */
enum
{
    ROW_NONE,
    ROW_CONNECT, /* host page, first row */
    ROW_NAME,
    ROW_KIND,
    ROW_HOST,
    ROW_PORT,
    ROW_USER,
    ROW_DEVICE,
    ROW_SPEED,
    ROW_FRAME,
    ROW_MODEL,
    ROW_LANGUAGE,
    ROW_DELETE,
    ROW_GO /* Quick connect, last row */
};

/* Speeds and frames a serial port can be stepped through. */
static const int k_speeds[] = {300, 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200};
static const char *const k_frames[] = {"8N1", "7E1", "7O1", "8E1", "8O1", "8N2", "7N2"};
#define SPEEDS ((int)(sizeof k_speeds / sizeof k_speeds[0]))
#define FRAMES ((int)(sizeof k_frames / sizeof k_frames[0]))

/* The items of the first page, in this order. Each group's rows are together, in the order
   shown (Ronny, 11 December 2026: Files its own group between Screen and Information, the test
   rows on their own Tests page under Screen; then the same day: one Config group with every
   setting, Screen and Files keep only actions). item_group finds a row's group by these ranges. */
enum
{
    /* the first page */
    ITEM_CONNECT, /* Disconnect, while connected */
    ITEM_HOSTS,
    ITEM_LINE, /* the serial line of a board (line_names) in place of Hosts */
    ITEM_GROUP_SEND,
    ITEM_GROUP_SCREEN,
    ITEM_GROUP_FILES,
    ITEM_GROUP_INFO,
    ITEM_GROUP_CONFIG,
    /* Send (GROUP_SEND) */
    ITEM_SEND,
    ITEM_BREAK,
    ITEM_KERMIT_RECEIVE, /* wait for a file from the host by Kermit, a board only */
    ITEM_OPCOM,          /* the OPCOM tool (opcom_tool.h): it talks over the line */
    /* Screen (GROUP_SCREEN): actions only */
    ITEM_CLEAR,     /* clear the text screen (Ronny, 10 December 2026: under Screen) */
    ITEM_MONITOR,   /* what the monitor says of itself (EDID), when the program gives it */
    ITEM_GROUP_TESTS, /* "Tests ...", the page of the test rows below, last of Screen */
    /* Tests (GROUP_TESTS) */
    ITEM_TEST_GRID, /* test pictures of the screen, RP2350pc only (has_tests) */
    ITEM_TEST_FRAME,
    ITEM_PAGE_TEST, /* the pages ESC A to ESC L, TDV 2200 only (page_test.c) */
    ITEM_PEN_TEST,  /* the built-in light pen test, TDV 2200 only (pen_test.c) */
    /* Files (GROUP_FILES) */
    ITEM_FILES,     /* the files of the stick or card, when the program gives them */
    ITEM_FORMAT_SD, /* wipe the microSD card and make it FAT32, a board only (is_board) */
    /* Information (GROUP_INFO) */
    ITEM_STATS,
    ITEM_HARDWARE, /* the board's chip, memory and PSRAM, when the program gives them */
    ITEM_USB,      /* the USB devices, when the program gives them */
    ITEM_LOG,      /* the last log lines, when the program gives them */
    ITEM_COMMAND,  /* the command window, a board only (is_board; Win+E opens it too) */
    /* Config (GROUP_CONFIG): every setting */
    ITEM_MODEL,
    ITEM_LANGUAGE,
    ITEM_ECHO,       /* local echo on or off */
    ITEM_ENTER,      /* what Return sends: CR, LF or CR LF */
    ITEM_PUSH,       /* the PUSH keys P1 to P16, as the TDV 2200 menu (CTRL HELP twice) */
    ITEM_ALT,        /* "ALT keys ...": what the Alt keys of the PC send */
    ITEM_PCKEYBOARD, /* the layout of the PC keyboard on a board (is_board) */
    ITEM_MOUSESPEED, /* the speed of a USB mouse on a board (is_board); Return steps it */
    ITEM_VIDEO,      /* video mode of a board; also Win+Left and Win+Right */
    ITEM_COLOURS,
    ITEM_FONT,
    ITEM_KEYBOARD,   /* the drawn keyboard of ndtermx; also Shift+F11 */
    ITEM_STATUSBAR,  /* the status line on or off; also Win+B on a board */
    ITEM_SAVER,      /* which screen saver Win+Space starts; Return steps it */
    ITEM_SAVERWAIT,  /* minutes with no key or mouse before the saver starts; Return steps it */
    ITEM_STORAGE,    /* where a board saves files: USB stick or SD card (is_board); Return flips */
    ITEM_DATALOG,    /* the bytes both ways logged to a file, on or off */
    ITEM_KERMITAUTO, /* a Kermit Send-Init from the host starts a receive by itself (is_board) */
    /* the first page, last */
    ITEM_QUIT
};

/* Answer lines the command window shows above its typed line. */
#define MENU_COMMAND_ROWS 12

/* The groups of rows of the first page (Ronny, 9 December 2026: "groups with pages"); Menu.group
   is the one shown, GROUP_MAIN the first page itself. */
enum
{
    GROUP_MAIN,
    GROUP_SEND,
    GROUP_SCREEN,
    GROUP_FILES,
    GROUP_INFO,
    GROUP_CONFIG,
    GROUP_TESTS /* a page under Screen, not on the first page */
};

/* The name of file menu.slot, or "" when the program gave none. */
static const char *chosen_file(const Menu *menu)
{
    return ((menu->file_names != NULL) && (menu->slot >= 0) && (menu->slot < menu->file_count))
               ? menu->file_names[menu->slot]
               : "";
}

/* The group a row belongs to: by its place in the item list above. "Tests ..." is a row of
   Screen; the test rows are in GROUP_TESTS. */
static int item_group(int item)
{
    if ((item >= ITEM_SEND) && (item <= ITEM_OPCOM))
    {
        return GROUP_SEND;
    }
    if ((item >= ITEM_CLEAR) && (item <= ITEM_GROUP_TESTS))
    {
        return GROUP_SCREEN;
    }
    if ((item >= ITEM_TEST_GRID) && (item <= ITEM_PEN_TEST))
    {
        return GROUP_TESTS;
    }
    if ((item >= ITEM_FILES) && (item <= ITEM_FORMAT_SD))
    {
        return GROUP_FILES;
    }
    if ((item >= ITEM_STATS) && (item <= ITEM_COMMAND))
    {
        return GROUP_INFO;
    }
    if ((item >= ITEM_MODEL) && (item <= ITEM_KERMITAUTO))
    {
        return GROUP_CONFIG;
    }
    return GROUP_MAIN;
}

/* The group a group row ("Screen ...", "Tests ...") opens; GROUP_MAIN for any other row. */
static int group_of_row(int item)
{
    switch (item)
    {
    case ITEM_GROUP_SEND:
        return GROUP_SEND;
    case ITEM_GROUP_SCREEN:
        return GROUP_SCREEN;
    case ITEM_GROUP_FILES:
        return GROUP_FILES;
    case ITEM_GROUP_INFO:
        return GROUP_INFO;
    case ITEM_GROUP_CONFIG:
        return GROUP_CONFIG;
    case ITEM_GROUP_TESTS:
        return GROUP_TESTS;
    default:
        return GROUP_MAIN;
    }
}

/* The row of the page above that opens a group: where Esc from the group lands. */
static int row_of_group(int group)
{
    static const int k_group_rows[] = {[GROUP_MAIN] = ITEM_HOSTS,
                                       [GROUP_SEND] = ITEM_GROUP_SEND,
                                       [GROUP_SCREEN] = ITEM_GROUP_SCREEN,
                                       [GROUP_FILES] = ITEM_GROUP_FILES,
                                       [GROUP_INFO] = ITEM_GROUP_INFO,
                                       [GROUP_CONFIG] = ITEM_GROUP_CONFIG,
                                       [GROUP_TESTS] = ITEM_GROUP_TESTS};

    return ((group >= GROUP_MAIN) && (group <= GROUP_TESTS)) ? k_group_rows[group] : ITEM_HOSTS;
}

const char *menu_language_name(RtLanguage language)
{
    /* The order of RtLanguage. SDS and FAO are named by their codes: what they stand for is
       not written in the sources of the library, the TypeScript or the C# emulator. */
    static const char *const k_names[RT_LANG_COUNT] = {
        "Norwegian", "Danish", "Swedish", "German", "US ASCII", "French",
        "SDS",       "FAO",    "English", "Swiss",  "Finnish",  "Icelandic"};

    return ((unsigned)language < RT_LANG_COUNT) ? k_names[language] : "?";
}

static const char *model_name(RtModel model)
{
    return (model == RT_MODEL_VT100) ? "VT100" : "TDV 2200";
}

static void form_load(Menu *menu, const char *words);

void menu_open(Menu *menu, MenuPage page)
{
    if (menu == NULL)
    {
        return;
    }
    menu->open = true;
    menu->page = page;
    menu->selected = 0;
    menu->group = GROUP_MAIN;
    menu->editing = ROW_NONE;
    (void)snprintf(menu->line, sizeof menu->line, "%s", menu->last);
    menu->message[0] = '\0';
    if (page == MENU_PAGE_CONNECT)
    {
        form_load(menu, menu->last);
    }
    if (page == MENU_PAGE_COMMAND)
    {
        menu->line[0] = '\0'; /* a command, not the last address */
    }
}

void menu_sync(Menu *menu, const AppSettings *settings, bool connected)
{
    if ((menu != NULL) && (settings != NULL))
    {
        menu->settings = *settings;
        menu->connected = connected;
    }
}

void menu_last(Menu *menu, const char *text)
{
    if ((menu != NULL) && (text != NULL))
    {
        (void)snprintf(menu->last, sizeof menu->last, "%s", text);
    }
}

void menu_stats_clear(Menu *menu)
{
    if (menu != NULL)
    {
        menu->stat_count = 0;
    }
}

void menu_stat(Menu *menu, const char *text)
{
    if ((menu != NULL) && (text != NULL) && (menu->stat_count < MENU_STATS_MAX))
    {
        (void)snprintf(menu->stats[menu->stat_count], sizeof menu->stats[0], "%s", text);
        menu->stat_count++;
    }
}

void menu_message(Menu *menu, const char *text)
{
    if ((menu != NULL) && (text != NULL))
    {
        (void)snprintf(menu->message, sizeof menu->message, "%s", text);
    }
}

/* Whether the program gives a row that is not a group row, whatever group is shown.
   Disconnect only while connected (there is no Connect row: Hosts has Quick connect); Colours,
   Screen font and Keyboard only in a program that draws itself (ndtermx); the two screen saver
   rows only on a board, because ndterm and ndtermx draw no saver. */
static bool leaf_shown(const Menu *menu, int item)
{
    const bool drawn = (item == ITEM_COLOURS) || (item == ITEM_FONT) || (item == ITEM_KEYBOARD);
    const bool test = (item == ITEM_TEST_GRID) || (item == ITEM_TEST_FRAME);
    const bool board_off = (item == ITEM_QUIT) || (item == ITEM_CONNECT);
    const bool lines = menu->line_names != NULL;
    const bool board_only = ((item == ITEM_HOSTS) && lines) || ((item == ITEM_LINE) && !lines) ||
                            ((item == ITEM_VIDEO) && (menu->video_modes == NULL)) ||
                            ((item == ITEM_MONITOR) && (menu->monitor == NULL)) ||
                            ((item == ITEM_HARDWARE) && (menu->hardware == NULL)) ||
                            ((item == ITEM_USB) && (menu->usb_lines == NULL)) ||
                            ((item == ITEM_FILES) && (menu->file_names == NULL)) ||
                            ((item == ITEM_LOG) && (menu->log_lines == NULL)) ||
                            ((item == ITEM_PCKEYBOARD) && !menu->is_board) ||
                            ((item == ITEM_MOUSESPEED) && !menu->is_board) ||
                            ((item == ITEM_SAVER) && !menu->is_board) || /* only it draws one */
                            ((item == ITEM_SAVERWAIT) && !menu->is_board) ||
                            ((item == ITEM_STORAGE) && !menu->is_board) ||
                            ((item == ITEM_KERMIT_RECEIVE) && !menu->is_board) ||
                            ((item == ITEM_KERMITAUTO) && !menu->is_board) ||
                            ((item == ITEM_FORMAT_SD) && !menu->is_board) ||
                            ((item == ITEM_COMMAND) && !menu->is_board) ||
                            (((item == ITEM_PEN_TEST) || (item == ITEM_PAGE_TEST)) &&
                             (menu->settings.model != RT_MODEL_TDV2200)); /* TDV only */
    const bool board_colours = (item == ITEM_COLOURS) && menu->is_board; /* HDMI colours */

    return !(((item == ITEM_CONNECT) && !menu->connected) ||
             (drawn && !menu->has_colours && !board_colours) || (test && !menu->has_tests) ||
             (board_off && menu->is_board) || board_only);
}

/* Whether group `group` has a row that is not a group row to show. */
static bool group_has_leaf(const Menu *menu, int group)
{
    for (int row = ITEM_CONNECT; row <= ITEM_QUIT; row++)
    {
        if ((item_group(row) == group) && (group_of_row(row) == GROUP_MAIN) && leaf_shown(menu, row))
        {
            return true;
        }
    }
    return false;
}

/* Whether the program gives a row, whatever group is shown. A group row is shown only when its
   group has a row to show (Ronny, 11 December 2026: hide a group with no rows; the PC has no
   test rows). Groups go two deep at most (Screen, then Tests), so two loops and no recursion. */
static bool item_shown(const Menu *menu, int item)
{
    const int opens = group_of_row(item);

    if (opens == GROUP_MAIN)
    {
        return leaf_shown(menu, item);
    }
    if (group_has_leaf(menu, opens))
    {
        return true;
    }
    for (int row = ITEM_CONNECT; row <= ITEM_QUIT; row++)
    {
        const int inner = group_of_row(row);

        if ((item_group(row) == opens) && (inner != GROUP_MAIN) && group_has_leaf(menu, inner))
        {
            return true;
        }
    }
    return false;
}

/* The items the page of group menu->group shows, in order. Returns the number of rows. */
static int main_items(const Menu *menu, int items[MAIN_MAX])
{
    int count = 0;

    for (int item = ITEM_CONNECT; item <= ITEM_QUIT; item++)
    {
        if ((item_group(item) == menu->group) && item_shown(menu, item))
        {
            items[count] = item;
            count++;
        }
    }
    return count;
}

/* The item of a row of the first page. */
static int main_item_of(const Menu *menu, int row)
{
    int items[MAIN_MAX];
    const int count = main_items(menu, items);

    return ((row >= 0) && (row < count)) ? items[row] : ITEM_QUIT;
}

/* The row of an item of the first page; 0 when the page does not show it. */
static int main_row_of(const Menu *menu, int item)
{
    int items[MAIN_MAX];
    const int count = main_items(menu, items);

    for (int row = 0; row < count; row++)
    {
        if (items[row] == item)
        {
            return row;
        }
    }
    return 0;
}

/* The rows of a form page, in order; the rows of the kind of connection chosen. Returns the
   number of rows. */
static int form_rows(const Menu *menu, int rows[FORM_MAX])
{
    const bool host_page = (menu->page == MENU_PAGE_HOST);
    int count = 0;

    if (host_page)
    {
        rows[count++] = ROW_CONNECT;
        rows[count++] = ROW_NAME;
    }
    rows[count++] = ROW_KIND;
    if (menu->form.kind == RT_CONN_SERIAL)
    {
        rows[count++] = ROW_DEVICE;
        rows[count++] = ROW_SPEED;
        rows[count++] = ROW_FRAME;
    }
    else
    {
        rows[count++] = ROW_HOST;
        rows[count++] = ROW_PORT;
        if (menu->form.kind == RT_CONN_SSH)
        {
            rows[count++] = ROW_USER;
        }
    }
    if (host_page)
    {
        rows[count++] = ROW_MODEL;
        rows[count++] = ROW_LANGUAGE;
        rows[count++] = ROW_DELETE;
    }
    else
    {
        rows[count++] = ROW_GO;
    }
    return count;
}

/* The row (ROW_) of an item of a form page. */
static int form_row(const Menu *menu, int item)
{
    int rows[FORM_MAX];
    const int count = form_rows(menu, rows);

    return ((item >= 0) && (item < count)) ? rows[item] : ROW_NONE;
}

/* The item of a row (ROW_) of a form page; 0 when the page does not show it. */
static int form_item(const Menu *menu, int row)
{
    int rows[FORM_MAX];
    const int count = form_rows(menu, rows);

    for (int item = 0; item < count; item++)
    {
        if (rows[item] == row)
        {
            return item;
        }
    }
    return 0;
}

/* A PUSH key as text to read and type: a byte from space to ~ as itself, any other (and <)
   as <1B>. */
static void push_text(const uint8_t *bytes, size_t length, char *text, size_t cap)
{
    size_t used = 0u;

    text[0] = '\0';
    for (size_t i = 0u; (i < length) && ((used + 5u) <= cap); i++)
    {
        const bool plain = (bytes[i] >= 0x20u) && (bytes[i] < 0x7Fu) && (bytes[i] != '<');
        const int n = plain ? snprintf(&text[used], cap - used, "%c", bytes[i])
                            : snprintf(&text[used], cap - used, "<%02X>", (unsigned)bytes[i]);

        used += (n > 0) ? (size_t)n : 0u;
    }
}

/* The typed line back to bytes; -1 for a <..> that is not two hex digits. */
static int push_bytes(const char *text, uint8_t *bytes, size_t cap)
{
    size_t length = 0u;

    for (const char *c = text; *c != '\0';)
    {
        unsigned value = (uint8_t)*c;
        int step = 1;

        if (*c == '<')
        {
            char *end = NULL;
            const unsigned long v = strtoul(c + 1, &end, 16);

            if ((end != (c + 3)) || (*end != '>'))
            {
                return -1;
            }
            value = (unsigned)v;
            step = 4;
        }
        if (length >= cap)
        {
            return -2;
        }
        bytes[length++] = (uint8_t)value;
        c += step;
    }
    return (int)length;
}

/* The name of the colours chosen, or the two hex colours. */
static void colours_name(const RtColours *colours, char *text, size_t cap)
{
    if (rt_colours_text(colours, text, cap) == 0u)
    {
        (void)snprintf(text, cap, "?");
    }
}

static int item_count(const Menu *menu)
{
    int sets = 0;
    int slots = 0;

    (void)rt_keymap_slots(&slots);
    switch (menu->page)
    {
    case MENU_PAGE_MAIN:
    {
        int items[MAIN_MAX];

        return main_items(menu, items);
    }
    case MENU_PAGE_COLOURS:
        (void)rt_colours_sets(&sets);
        return sets + 1; /* and "Own colours" */
    case MENU_PAGE_MODEL:
        return 2;
    case MENU_PAGE_LANGUAGE:
        return (int)RT_LANG_COUNT;
    case MENU_PAGE_SEND:
        return rt_keys_count();
    case MENU_PAGE_ALT:
        return slots;
    case MENU_PAGE_ALT_PICK:
        return PICK_EXTRA + rt_keys_count();
    case MENU_PAGE_HOSTS:
        return menu->settings.host_count + 2; /* and "Add a host", "Quick connect" */
    case MENU_PAGE_CONNECT:
    case MENU_PAGE_HOST:
    {
        int rows[FORM_MAX];

        return form_rows(menu, rows);
    }
    case MENU_PAGE_STATS:
        return menu->stat_count;
    case MENU_PAGE_VIDEO:
        return (menu->video_modes != NULL) ? menu->video_count : 0;
    case MENU_PAGE_MONITOR:
        return (menu->monitor != NULL) ? menu->monitor_count : 0;
    case MENU_PAGE_HARDWARE:
        return (menu->hardware != NULL) ? menu->hardware_count : 0;
    case MENU_PAGE_USB:
        return (menu->usb_lines != NULL) ? menu->usb_count : 0;
    case MENU_PAGE_FILES:
        return (menu->file_lines != NULL) ? menu->file_count : 0;
    case MENU_PAGE_VIEW:
        return (menu->view_line != NULL) ? menu->view_count : 0;
    case MENU_PAGE_FILE_DELETE:
        return 2;
    case MENU_PAGE_FILE_NAME:
        return 0; /* a typed line */
    case MENU_PAGE_LOG:
        return (menu->log_lines != NULL) ? menu->log_count : 0;
    case MENU_PAGE_LINE:
        return (menu->line_names != NULL) ? menu->line_count : 0;
    case MENU_PAGE_LINE_SET:
        return 3; /* Connect, Speed, Frame */
    case MENU_PAGE_LINE_SPEED:
        return SPEEDS;
    case MENU_PAGE_LINE_FRAME:
        return FRAMES;
    case MENU_PAGE_PCKEYBOARD:
        return SETTINGS_PCKEYBOARDS;
    case MENU_PAGE_FORMAT_SD:
        return 2;
    case MENU_PAGE_COMMAND:
        return 0; /* a typed line */
    case MENU_PAGE_PUSH:
        return (int)RT_PUSH_KEYS;
    case MENU_PAGE_PUSH_EDIT:
        return 0; /* a typed line */
    case MENU_PAGE_QUIT:
        return 2;
    case MENU_PAGE_OWN:
    default:
        return 0;
    }
}

/* "G53  HJELP" for a key, with the label of the key top in the language when it differs;
 * "-" for none. The text is the library's, shared with sintranx. */
static void key_text(const Menu *menu, int key, char *text, size_t cap)
{
    (void)rt_keymap_title(key, menu->settings.language, text, cap);
}

/* What a slot sends before it is changed. A plain key whose TDV key the library does not name
 * (Shift+F1, or F9 with no TDV key) sends what the terminal sends for it. */
static void first_text(const Menu *menu, int slot, char *text, size_t cap)
{
    const int first = rt_keymap_first(slot);
    const RtKeymapSlot *slots = rt_keymap_slots(NULL);

    if ((first == RT_KEYMAP_NONE) && (slots[slot].mods != (unsigned)RT_MOD_ALT))
    {
        (void)snprintf(text, cap, "as the terminal sends it");
        return;
    }
    key_text(menu, first, text, cap);
}

/* What a slot sends now: the key of the map, or the key at first. */
static void slot_text(const Menu *menu, int slot, char *text, size_t cap)
{
    const int key = menu->settings.keys.key[slot];

    if (key == RT_KEYMAP_DEFAULT)
    {
        first_text(menu, slot, text, cap);
        return;
    }
    key_text(menu, key, text, cap);
}

/* A TDV key with the keys of the PC that send it, in two columns. */
static void send_text(const Menu *menu, int key, char *text, size_t cap)
{
    char name[TEXT_MAX];
    char keys[TEXT_MAX];

    key_text(menu, key, name, sizeof name);
    (void)rt_keymap_sent_by(&menu->settings.keys, key, keys, sizeof keys);
    /* The widths (26 + 1 + 100) are below the room of a menu row, so no row is cut. */
    (void)snprintf(text, cap, "%-26.40s %.100s", name, keys);
}

static void main_item(const Menu *menu, int item, char *text, size_t cap)
{
    char name[40];

    switch (item)
    {
    case ITEM_CONNECT:
        (void)snprintf(text, cap, "Disconnect"); /* shown only while connected */
        break;
    case ITEM_HOSTS:
        (void)snprintf(text, cap, "Hosts ...");
        break;
    case ITEM_LINE:
        /* as people read it, never the command line's words (Ronny, 9 December 2026) */
        (void)snprintf(text, cap, "%-17s : %s ...", "Line",
                       (menu->line_now[0] != '\0') ? menu->line_now : "none");
        break;
    case ITEM_MODEL:
        (void)snprintf(text, cap, "%-17s : %s", "Emulation", model_name(menu->settings.model));
        break;
    case ITEM_LANGUAGE:
        (void)snprintf(text, cap, "%-17s : %s", "Keyboard language",
                       menu_language_name(menu->settings.language));
        break;
    case ITEM_COLOURS:
        colours_name(&menu->settings.colours, name, sizeof name);
        (void)snprintf(text, cap, "%-17s : %s", "Colours", name);
        break;
    case ITEM_FONT:
        (void)snprintf(text, cap, "%-17s : %s", "Screen font",
                       (strcmp(menu->settings.font, "rom") == 0)        ? "ROM"
                       : (strcmp(menu->settings.font, "truetype") == 0) ? "TrueType"
                                                                        : menu->settings.font);
        break;
    case ITEM_KEYBOARD:
        (void)snprintf(text, cap, "%s keyboard (Shift+F11)",
                       menu->keyboard_shown ? "Hide" : "Show");
        break;
    case ITEM_ECHO:
        (void)snprintf(text, cap, "%-17s : %s", "Local echo", menu->settings.echo ? "on" : "off");
        break;
    case ITEM_ENTER:
    {
        static const char *const k_enter[] = {"CR", "LF", "CR LF"};
        const int e = menu->settings.enter;

        (void)snprintf(text, cap, "%-17s : %s", "Enter sends", k_enter[((e >= 0) && (e < 3)) ? e : 0]);
        break;
    }
    case ITEM_STATUSBAR:
        (void)snprintf(text, cap, "%-17s : %s", "Status bar", menu->settings.statusbar ? "on" : "off");
        break;
    case ITEM_MOUSESPEED:
        (void)snprintf(text, cap, "%-17s : %dx", "Mouse speed", menu->settings.mousespeed);
        break;
    case ITEM_STORAGE:
        (void)snprintf(text, cap, "%-17s : %s", "Save files to",
                       (menu->settings.storage == 1) ? "SD card (stick if no card)"
                                                     : "USB stick (card if no stick)");
        break;
    case ITEM_GROUP_SEND:
        (void)snprintf(text, cap, "Send ...");
        break;
    case ITEM_GROUP_SCREEN:
        (void)snprintf(text, cap, "Screen ...");
        break;
    case ITEM_GROUP_FILES:
        (void)snprintf(text, cap, "Files ...");
        break;
    case ITEM_GROUP_INFO:
        (void)snprintf(text, cap, "Information ...");
        break;
    case ITEM_GROUP_TESTS:
        (void)snprintf(text, cap, "Tests ...");
        break;
    case ITEM_GROUP_CONFIG:
        (void)snprintf(text, cap, "Config ...");
        break;
    case ITEM_SEND:
        (void)snprintf(text, cap, "Send a TDV key ...");
        break;
    case ITEM_BREAK:
        (void)snprintf(text, cap, "Send break");
        break;
    case ITEM_KERMIT_RECEIVE:
        (void)snprintf(text, cap, "Kermit receive (a file from the host, to DOWNLOADS)");
        break;
    case ITEM_OPCOM:
        (void)snprintf(text, cap, "OPCOM tool ...");
        break;
    case ITEM_KERMITAUTO:
        (void)snprintf(text, cap, "%-17s : %s", "Kermit auto-recv",
                       menu->settings.kermitauto ? "on (a Kermit send from the host starts it)"
                                                 : "off");
        break;
    case ITEM_CLEAR:
        (void)snprintf(text, cap, "Clear screen");
        break;
    case ITEM_PAGE_TEST:
        (void)snprintf(text, cap, "Character pages ESC A to ESC L");
        break;
    case ITEM_PEN_TEST:
        (void)snprintf(text, cap, "Light pen test (mouse; Esc ends)");
        break;
    case ITEM_SAVERWAIT:
        if (menu->settings.saverwait == 0)
        {
            (void)snprintf(text, cap, "%-17s : off (only Win+Space)", "Saver starts");
        }
        else
        {
            (void)snprintf(text, cap, "%-17s : after %d min with no key or mouse", "Saver starts",
                           menu->settings.saverwait);
        }
        break;
    case ITEM_SAVER:
        if (menu->settings.saver == 0)
        {
            (void)snprintf(text, cap, "%-17s : Random, a new one each 10 min  (Win+Space)",
                           "Screen saver");
        }
        else
        {
            (void)snprintf(text, cap, "%-17s : %d %s  (Win+Space)", "Screen saver",
                           menu->settings.saver, saver_name(menu->settings.saver));
        }
        break;
    case ITEM_ALT:
        (void)snprintf(text, cap, "ALT keys ..."); /* Ronny, 11 December 2026: was Config keys */
        break;
    case ITEM_PUSH:
        (void)snprintf(text, cap, "PUSH keys ...");
        break;
    case ITEM_PCKEYBOARD:
    {
        static const char *const k_shown[] = {"Auto", "US", "Norwegian", "Swedish", "Danish",
                                              "German"};
        const int k = menu->settings.pckeyboard;

        (void)snprintf(text, cap, "%-17s : %s ...", "PC keyboard",
                       k_shown[((k >= 0) && (k < SETTINGS_PCKEYBOARDS)) ? k : 0]);
        break;
    }
    case ITEM_DATALOG:
        (void)snprintf(text, cap, "%-17s : %s", "Data log", menu->settings.datalog ? "on" : "off");
        break;
    case ITEM_STATS:
        (void)snprintf(text, cap, "Statistics ...");
        break;
    case ITEM_VIDEO:
        (void)snprintf(text, cap, "%-17s : %s ...", "Video mode", menu->settings.video);
        break;
    case ITEM_MONITOR:
        (void)snprintf(text, cap, "Monitor info (EDID) ...");
        break;
    case ITEM_HARDWARE:
        (void)snprintf(text, cap, "Hardware ...");
        break;
    case ITEM_USB:
        (void)snprintf(text, cap, "USB devices ...");
        break;
    case ITEM_FILES:
        (void)snprintf(text, cap, "Files ...");
        break;
    case ITEM_FORMAT_SD:
        (void)snprintf(text, cap, "Format SD card ...");
        break;
    case ITEM_COMMAND:
        (void)snprintf(text, cap, "Command ...  (Win+E)");
        break;
    case ITEM_LOG:
        (void)snprintf(text, cap, "Debug log ...");
        break;
    case ITEM_TEST_GRID:
        (void)snprintf(text, cap, "Test picture: grid");
        break;
    case ITEM_TEST_FRAME:
        (void)snprintf(text, cap, "Test picture: frame and characters");
        break;
    case ITEM_QUIT:
    default:
        (void)snprintf(text, cap, "Quit %s", (menu->program != NULL) ? menu->program : "");
        break;
    }
}

/* A row of the list of hosts, then "Add a host" and "Quick connect". */
static void hosts_item(const Menu *menu, int item, char *text, size_t cap)
{
    if (item >= menu->settings.host_count)
    {
        const bool add = (item == menu->settings.host_count);

        (void)snprintf(text, cap, "%s", add ? "Add a host ..." : "Quick connect ...");
        return;
    }
    const SettingsHost *host = &menu->settings.hosts[item];

    (void)snprintf(text, cap, "%-14.14s %-26.26s %-8s %s", host->name, host->address,
                   model_name(host->model), menu_language_name(host->language));
}

static const char *kind_name(RtConnKind kind)
{
    switch (kind)
    {
    case RT_CONN_SSH:
        return "SSH";
    case RT_CONN_SERIAL:
        return "Serial";
    case RT_CONN_EXEC:
        return "Program";
    default:
        return "Telnet";
    }
}

/* The frame of the form as text, such as "8N1". */
static void frame_text(const RtConnAddress *form, char *text, size_t cap)
{
    (void)snprintf(text, cap, "%d%c%d", form->data_bits, form->parity, form->stop_bits);
}

/* A row of a form page; the row being typed shows the line. Rows chosen with Left and Right
   show < > round their value. */
static void form_item_text(const Menu *menu, int item, char *text, size_t cap)
{
    static const char *const k_labels[ROW_GO + 1] = {
        [ROW_NAME] = "Name",     [ROW_KIND] = "Connection", [ROW_HOST] = "Host",
        [ROW_PORT] = "Port",     [ROW_USER] = "User",       [ROW_DEVICE] = "Device",
        [ROW_SPEED] = "Speed",   [ROW_FRAME] = "Frame",     [ROW_MODEL] = "Emulation",
        [ROW_LANGUAGE] = "Keyboard language"};
    const int row = form_row(menu, item);
    const RtConnAddress *form = &menu->form;
    const SettingsHost *host = &menu->settings.hosts[menu->slot];
    char frame[8];

    if ((menu->editing != ROW_NONE) && (row == menu->editing))
    {
        (void)snprintf(text, cap, "%-17s > %s_", k_labels[row], menu->line);
        return;
    }
    switch (row)
    {
    case ROW_CONNECT:
    case ROW_GO:
        (void)snprintf(text, cap, "Connect");
        break;
    case ROW_NAME:
        (void)snprintf(text, cap, "%-17s : %s", k_labels[row], host->name);
        break;
    case ROW_KIND:
        (void)snprintf(text, cap, "%-17s : < %s >", k_labels[row], kind_name(form->kind));
        break;
    case ROW_HOST:
    case ROW_DEVICE:
        /* at most 100 characters of the host, as rt_conn_describe: the row fits its text */
        (void)snprintf(text, cap, "%-17s : %.*s", k_labels[row], 100, form->host);
        break;
    case ROW_PORT:
        (void)snprintf(text, cap, "%-17s : %d", k_labels[row], form->port);
        break;
    case ROW_USER:
        (void)snprintf(text, cap, "%-17s : %s", k_labels[row],
                       (form->user[0] != '\0') ? form->user : "(as on this computer)");
        break;
    case ROW_SPEED:
        (void)snprintf(text, cap, "%-17s : < %d >", k_labels[row], form->baud);
        break;
    case ROW_FRAME:
        frame_text(form, frame, sizeof frame);
        (void)snprintf(text, cap, "%-17s : < %s >", k_labels[row], frame);
        break;
    case ROW_MODEL:
        (void)snprintf(text, cap, "%-17s : < %s >", k_labels[row], model_name(host->model));
        break;
    case ROW_LANGUAGE:
        (void)snprintf(text, cap, "%-17s : < %s >", k_labels[row],
                       menu_language_name(host->language));
        break;
    case ROW_DELETE:
    default:
        (void)snprintf(text, cap, "Delete this host");
        break;
    }
}

/* A row of the colours page: a set with its two colours, or "Own colours". */
static void colours_item(const Menu *menu, int item, char *text, size_t cap)
{
    int count = 0;
    const RtColourSet *sets = rt_colours_sets(&count);
    const RtColours *chosen = &menu->settings.colours;
    const RtColourSet *set = (item < count) ? &sets[item] : NULL;

    if (set == NULL)
    {
        (void)snprintf(text, cap, "Own colours ...%s",
                       (chosen->set == RT_COLOURS_OWN) ? "  (in use)" : "");
        return;
    }
    (void)snprintf(text, cap, "%-16s #%06X on #%06X%s", set->name,
                   (unsigned)(set->foreground & 0xFFFFFFu), (unsigned)(set->background & 0xFFFFFFu),
                   (chosen->set == item) ? "  (in use)" : "");
}

/* The text of one item of the page. */
static void item_text(const Menu *menu, int item, char *text, size_t cap)
{
    char key[TEXT_MAX];
    int slots = 0;
    const RtKeymapSlot *slot = rt_keymap_slots(&slots);

    switch (menu->page)
    {
    case MENU_PAGE_MAIN:
        main_item(menu, main_item_of(menu, item), text, cap);
        break;
    case MENU_PAGE_COLOURS:
        colours_item(menu, item, text, cap);
        break;
    case MENU_PAGE_MODEL:
        (void)snprintf(text, cap, "%s",
                       model_name((item == 1) ? RT_MODEL_VT100 : RT_MODEL_TDV2200));
        break;
    case MENU_PAGE_LANGUAGE:
        (void)snprintf(text, cap, "%-10s (%s)", menu_language_name((RtLanguage)item),
                       rt_keys_language_code((RtLanguage)item));
        break;
    case MENU_PAGE_SEND:
        send_text(menu, item, text, cap);
        break;
    case MENU_PAGE_ALT:
        slot_text(menu, item, key, sizeof key);
        (void)snprintf(text, cap, "%-14s %.100s%s", slot[item].name, key,
                       (menu->settings.keys.key[item] != RT_KEYMAP_DEFAULT) ? "  (changed)" : "");
        break;
    case MENU_PAGE_ALT_PICK:
        if (item >= PICK_EXTRA)
        {
            key_text(menu, item - PICK_EXTRA, text, cap);
            break;
        }
        first_text(menu, menu->slot, key, sizeof key);
        (void)snprintf(text, cap, (item == 0) ? "As at first: %s" : "No TDV key", key);
        break;
    case MENU_PAGE_HOSTS:
        hosts_item(menu, item, text, cap);
        break;
    case MENU_PAGE_CONNECT:
    case MENU_PAGE_HOST:
        form_item_text(menu, item, text, cap);
        break;
    case MENU_PAGE_STATS:
        (void)snprintf(text, cap, "%s", menu->stats[item]);
        break;
    case MENU_PAGE_VIDEO:
        (void)snprintf(text, cap, "%s",
                       (menu->video_texts != NULL) ? menu->video_texts[item] : menu->video_modes[item]);
        break;
    case MENU_PAGE_MONITOR:
        (void)snprintf(text, cap, "%s", menu->monitor[item]);
        break;
    case MENU_PAGE_HARDWARE:
        (void)snprintf(text, cap, "%s", menu->hardware[item]);
        break;
    case MENU_PAGE_USB:
        (void)snprintf(text, cap, "%s", menu->usb_lines[item]);
        break;
    case MENU_PAGE_FILES:
        (void)snprintf(text, cap, "%s", menu->file_lines[item]);
        break;
    case MENU_PAGE_VIEW:
        (void)menu->view_line(menu->view_context, item, text, cap);
        break;
    case MENU_PAGE_FILE_DELETE:
    {
        const bool is_folder = (menu->file_folder != NULL) && (menu->slot >= 0) &&
                               (menu->slot < menu->file_count) && menu->file_folder[menu->slot];

        (void)snprintf(text, cap, "%s %s%s%s", (item == 0) ? "No, keep" : "Yes, delete",
                       is_folder ? "folder " : "", chosen_file(menu),
                       (is_folder && (item == 1)) ? " and all in it" : "");
        break;
    }
    case MENU_PAGE_LOG:
        (void)snprintf(text, cap, "%s", menu->log_lines[item]);
        break;
    case MENU_PAGE_LINE:
        (void)snprintf(text, cap, "%s ...", menu->line_texts[item]);
        break;
    case MENU_PAGE_LINE_SET:
        if (item == 0)
        {
            (void)snprintf(text, cap, "Connect, %d %s", k_speeds[menu->line_speed],
                           k_frames[menu->line_frame]);
        }
        else if (item == 1)
        {
            (void)snprintf(text, cap, "%-6s : %d ...", "Speed", k_speeds[menu->line_speed]);
        }
        else
        {
            (void)snprintf(text, cap, "%-6s : %s ...", "Frame", k_frames[menu->line_frame]);
        }
        break;
    case MENU_PAGE_LINE_SPEED:
        (void)snprintf(text, cap, "%6d%s", k_speeds[item], (item == menu->line_speed) ? "  (in use)" : "");
        break;
    case MENU_PAGE_FORMAT_SD:
        (void)snprintf(text, cap, "%s",
                       (item == 0) ? "No, keep the card as it is"
                                   : "Yes: wipe ALL on the card and make it FAT32");
        break;
    case MENU_PAGE_PCKEYBOARD:
    {
        static const char *const k_rows[] = {
            "Auto: the keyboard's own country code, else Norwegian", "US", "Norwegian",
            "Swedish", "Danish", "German"};

        (void)snprintf(text, cap, "%s%s", k_rows[item],
                       (item == menu->settings.pckeyboard) ? "  (in use)" : "");
        break;
    }
    case MENU_PAGE_LINE_FRAME:
        (void)snprintf(text, cap, "%s%s", k_frames[item], (item == menu->line_frame) ? "  (in use)" : "");
        break;
    case MENU_PAGE_PUSH:
    {
        /* P1-P8 the keys, P9-P16 the same with Shift (TDV-2200/9 User's Guide) */
        char keys[RT_PUSH_MAX * 4u + 1u];

        push_text(menu->settings.push[item], menu->settings.push_length[item], keys, sizeof keys);
        (void)snprintf(text, cap, "P%-2d %-7s %2u : %s", item + 1, (item < 8) ? "" : "Shift",
                       (unsigned)rt_term_push_capacity(item + 1),
                       (keys[0] != '\0') ? keys : "(empty)");
        break;
    }
    case MENU_PAGE_QUIT:
        (void)snprintf(text, cap, "%s",
                       (item == 0) ? "No, go back (N)" : "Yes, disconnect and quit (Y)");
        break;
    case MENU_PAGE_OWN:
    default:
        text[0] = '\0';
        break;
    }
}

static MenuAction file_open(Menu *menu);

static MenuAction file_key(Menu *menu, int f);

static const char *page_title(const Menu *menu)
{
    /* One per MenuPage, in its order; the first page has the name of the program. */
    static const char *const k_titles[] = {"ndterm",
                                                             "Quick connect",
                                                             "Emulation",
                                                             "Keyboard language",
                                                             "Send a TDV key",
                                                             "ALT keys",
                                                             "Key: pick a TDV key",
                                                             "Hosts",
                                                             "Host",
                                                             "Statistics",
                                                             "Colours",
                                                             "Own colours",
                                                             "Video mode",
                                                             "Monitor (EDID)",
                                                             "Hardware",
                                                             "Line",
                                                             "Line: speed and frame",
                                                             "Speed",
                                                             "Frame",
                                                             "PC keyboard",
                                                             "Format SD card",
                                                             "Command (help lists them)",
                                                             "USB devices",
                                                             "Debug log",
                                                             "PUSH keys",
                                                             "PUSH key",
                                                             "Files",
                                                             "View",
                                                             "Rename",
                                                             "Delete?",
                                                             "OPCOM",
                                                             "Disconnect and quit?"};
    /* one title per page: a missing one put every later title on the wrong page (Hardware,
       9 December 2026) */
    _Static_assert((sizeof k_titles / sizeof k_titles[0]) == (MENU_PAGE_QUIT + 1),
                   "a title for each MenuPage");

    const unsigned page = (unsigned)menu->page;

    static const char *const k_groups[] = {[GROUP_MAIN] = NULL,         [GROUP_SEND] = "Send",
                                           [GROUP_SCREEN] = "Screen",     [GROUP_FILES] = "Files",
                                           [GROUP_INFO] = "Information",  [GROUP_CONFIG] = "Config",
                                           [GROUP_TESTS] = "Tests"};

    if ((page == (unsigned)MENU_PAGE_MAIN) && (menu->group > GROUP_MAIN) &&
        (menu->group <= GROUP_TESTS))
    {
        return k_groups[menu->group];
    }
    if ((page == (unsigned)MENU_PAGE_MAIN) && (menu->program != NULL))
    {
        return menu->program;
    }
    if ((page == (unsigned)MENU_PAGE_FILES) && (menu->file_drive[0] != '\0'))
    {
        return menu->file_drive; /* "Files on the USB stick" */
    }
    if ((page == (unsigned)MENU_PAGE_VIEW) && (menu->view_title[0] != '\0'))
    {
        return menu->view_title;
    }
    return k_titles[(page <= (unsigned)MENU_PAGE_QUIT) ? page : 0u];
}

/* Go to a page with an item chosen. */
static void go(Menu *menu, MenuPage page, int selected)
{
    menu->page = page;
    menu->selected = selected;
}

/* Go to the first page with an item (ITEM_...) chosen. */
static void go_main(Menu *menu, int item)
{
    menu->group = item_group(item); /* the page of the row's group: one level up */
    go(menu, MENU_PAGE_MAIN, main_row_of(menu, item));
}


/* The Line page, with the line in use chosen, and its speed and frame kept for the line's own
   page; 9600 8N1 when no serial line is in use. */
static void line_page(Menu *menu)
{
    int selected = 0;

    menu->line_speed = 4; /* 9600 in k_speeds */
    menu->line_frame = 0; /* 8N1 */
    for (int i = 0; i < menu->line_count; i++)
    {
        /* "usb" is the first adapter, shown as usb1 */
        const bool same = (strcmp(menu->line_names[i], menu->line_host) == 0) ||
                          ((strcmp(menu->line_host, "usb") == 0) &&
                           (strcmp(menu->line_names[i], "usb1") == 0)) ||
                          ((strcmp(menu->line_host, "uart1") == 0) &&
                           (strcmp(menu->line_names[i], "uext2") == 0));

        selected = same ? i : selected;
    }
    for (int i = 0; i < SPEEDS; i++)
    {
        menu->line_speed = (k_speeds[i] == menu->line_baud) ? i : menu->line_speed;
    }
    for (int i = 0; i < FRAMES; i++)
    {
        menu->line_frame = (strcmp(menu->line_fmt, k_frames[i]) == 0) ? i : menu->line_frame;
    }
    go(menu, MENU_PAGE_LINE, selected);
}

/* Connect the line of the open page with the speed and frame shown; the connection is kept as
   the last one (app.c connect_line), so the board starts with it next time. */
static MenuAction line_connect(Menu *menu)
{
    if ((menu->slot < 0) || (menu->slot >= menu->line_count))
    {
        return MENU_NONE; /* the adapter went while its page was open */
    }
    (void)snprintf(menu->line, sizeof menu->line, "serial:%s,%d,%s", menu->line_names[menu->slot],
                   k_speeds[menu->line_speed], k_frames[menu->line_frame]);
    return MENU_CONNECT;
}

/* Return on the Line page opens the line's own page (Ronny, 9 December 2026: sub menus for
   Speed and Frame); there Connect uses it with the speed and frame shown (MENU_CONNECT, as a
   typed address), and Speed and Frame step to the next value. */
static MenuAction take_line(Menu *menu)
{
    if (menu->page == MENU_PAGE_LINE)
    {
        menu->slot = menu->selected;
        go(menu, MENU_PAGE_LINE_SET, 0);
        return MENU_NONE;
    }
    /* Speed and Frame each open their own list, on the value in use (Ronny, 10 December 2026:
       "speed and frame their own sub menus"); Return there takes one (take) */
    if (menu->selected == 1)
    {
        go(menu, MENU_PAGE_LINE_SPEED, menu->line_speed);
        return MENU_NONE;
    }
    if (menu->selected == 2)
    {
        go(menu, MENU_PAGE_LINE_FRAME, menu->line_frame);
        return MENU_NONE;
    }
    return line_connect(menu);
}

/* Return on the first page. */
static MenuAction take_main(Menu *menu)
{
    switch (main_item_of(menu, menu->selected))
    {
    case ITEM_CONNECT:
        if (menu->connected)
        {
            return MENU_DISCONNECT;
        }
        go(menu, MENU_PAGE_CONNECT, 0);
        (void)snprintf(menu->line, sizeof menu->line, "%s", menu->last);
        return MENU_NONE;
    case ITEM_HOSTS:
        go(menu, MENU_PAGE_HOSTS, 0);
        return MENU_NONE;
    case ITEM_LINE:
        line_page(menu);
        return MENU_NONE;
    case ITEM_MODEL:
        go(menu, MENU_PAGE_MODEL, (menu->settings.model == RT_MODEL_VT100) ? 1 : 0);
        return MENU_NONE;
    case ITEM_LANGUAGE:
        go(menu, MENU_PAGE_LANGUAGE, (int)menu->settings.language);
        return MENU_NONE;
    case ITEM_COLOURS:
        go(menu, MENU_PAGE_COLOURS,
           (menu->settings.colours.set >= 0) ? menu->settings.colours.set : 0);
        return MENU_NONE;
    case ITEM_FONT:
        /* Return goes from one font to the other; the menu stays on the row. */
        memcpy(menu->font, menu->settings.font, sizeof menu->font);
        settings_next_font(menu->font, sizeof menu->font);
        memcpy(menu->settings.font, menu->font, sizeof menu->settings.font);
        return MENU_SET_FONT;
    case ITEM_KEYBOARD:
        menu->open = false; /* the keyboard is seen at once */
        return MENU_KEYBOARD;
    case ITEM_ENTER:
        menu->settings.enter = (menu->settings.enter + 1) % 3; /* CR, LF, CR LF; stays on the row */
        return MENU_SET_ENTER;
    case ITEM_MOUSESPEED:
    {
        /* the next speed, after the last the first; stays on the row */
        static const int k_mouse_speeds[] = SETTINGS_MOUSESPEEDS;
        int next = k_mouse_speeds[0];

        for (int i = 0; i < (SETTINGS_MOUSESPEED_COUNT - 1); i++)
        {
            if (menu->settings.mousespeed == k_mouse_speeds[i])
            {
                next = k_mouse_speeds[i + 1];
            }
        }
        menu->settings.mousespeed = next;
        return MENU_SET_MOUSESPEED;
    }
    case ITEM_STORAGE:
        menu->settings.storage = (menu->settings.storage == 1) ? 0 : 1; /* stays on the row */
        return MENU_SET_STORAGE;
    case ITEM_STATUSBAR:
        menu->settings.statusbar = !menu->settings.statusbar; /* the menu stays on the row */
        return MENU_SET_STATUSBAR;
    case ITEM_GROUP_SEND:
    case ITEM_GROUP_SCREEN:
    case ITEM_GROUP_FILES:
    case ITEM_GROUP_INFO:
    case ITEM_GROUP_CONFIG:
    case ITEM_GROUP_TESTS:
        menu->group = group_of_row(main_item_of(menu, menu->selected));
        menu->selected = 0;
        return MENU_NONE;
    case ITEM_ECHO:
        /* Return turns it on or off; the menu stays on the row. */
        menu->settings.echo = !menu->settings.echo;
        return MENU_SET_ECHO;
    case ITEM_SEND:
        go(menu, MENU_PAGE_SEND, 0);
        return MENU_NONE;
    case ITEM_BREAK:
        menu->open = false;
        return MENU_BREAK;
    case ITEM_KERMIT_RECEIVE:
        menu->open = false;
        return MENU_KERMIT_RECEIVE;
    case ITEM_OPCOM:
        go(menu, MENU_PAGE_OPCOM, 0); /* the program opens the tool and draws it (menu_draw) */
        return MENU_OPCOM;
    case ITEM_KERMITAUTO:
        menu->settings.kermitauto = !menu->settings.kermitauto; /* stays on the row */
        return MENU_SET_KERMITAUTO;
    case ITEM_CLEAR:
        menu->open = false;
        return MENU_CLEAR;
    case ITEM_PEN_TEST:
        menu->open = false;
        return MENU_PEN_TEST;
    case ITEM_SAVER:
        /* Random (0), 1 .. SAVER_COUNT, then Random again; stays on the row */
        menu->settings.saver = (menu->settings.saver + 1) % (SAVER_COUNT + 1);
        return MENU_SET_SAVER;
    case ITEM_SAVERWAIT:
    {
        /* the next wait, after the last the first; stays on the row */
        static const int k_waits[] = SETTINGS_SAVERWAITS;
        int next = k_waits[0];

        for (int i = 0; i < (SETTINGS_SAVERWAIT_COUNT - 1); i++)
        {
            next = (menu->settings.saverwait == k_waits[i]) ? k_waits[i + 1] : next;
        }
        menu->settings.saverwait = next;
        return MENU_SET_SAVER;
    }
    case ITEM_ALT:
        go(menu, MENU_PAGE_ALT, 0);
        return MENU_NONE;
    case ITEM_PUSH:
        go(menu, MENU_PAGE_PUSH, 0);
        return MENU_NONE;
    case ITEM_PCKEYBOARD:
        go(menu, MENU_PAGE_PCKEYBOARD, menu->settings.pckeyboard);
        return MENU_NONE;
    case ITEM_DATALOG:
        menu->settings.datalog = !menu->settings.datalog; /* the menu stays on the row */
        return MENU_SET_DATALOG;
    case ITEM_STATS:
        go(menu, MENU_PAGE_STATS, 0);
        return MENU_NONE;
    case ITEM_VIDEO:
    {
        /* The list of modes with the one in use chosen; nothing changes before Return. */
        int in_use = 0;

        for (int i = 0; i < menu->video_count; i++)
        {
            in_use = (strcmp(menu->video_modes[i], menu->settings.video) == 0) ? i : in_use;
        }
        go(menu, MENU_PAGE_VIDEO, in_use);
        return MENU_NONE;
    }
    case ITEM_MONITOR:
        go(menu, MENU_PAGE_MONITOR, 0);
        return MENU_NONE;
    case ITEM_HARDWARE:
        go(menu, MENU_PAGE_HARDWARE, 0);
        return MENU_NONE;
    case ITEM_USB:
        go(menu, MENU_PAGE_USB, 0);
        return MENU_NONE;
    case ITEM_FILES:
        go(menu, MENU_PAGE_FILES, 0);
        return MENU_NONE;
    case ITEM_FORMAT_SD:
        go(menu, MENU_PAGE_FORMAT_SD, 0); /* row 0 "No": a stray Return wipes nothing */
        return MENU_NONE;
    case ITEM_COMMAND:
        menu->line[0] = '\0';
        go(menu, MENU_PAGE_COMMAND, 0);
        return MENU_NONE;
    case ITEM_LOG:
        go(menu, MENU_PAGE_LOG, (menu->log_count > 0) ? (menu->log_count - 1) : 0); /* newest */
        return MENU_NONE;
    case ITEM_TEST_GRID:
        menu->open = false; /* the picture covers the screen */
        return MENU_TEST_GRID;
    case ITEM_TEST_FRAME:
        menu->open = false;
        return MENU_TEST_FRAME;
    case ITEM_PAGE_TEST:
        menu->open = false; /* the pictures cover the screen */
        return MENU_PAGE_TEST;
    case ITEM_QUIT:
    default:
        if (menu->connected)
        {
            go(menu, MENU_PAGE_QUIT, 0); /* ask first: the connection would be lost */
            return MENU_NONE;
        }
        menu->open = false;
        return MENU_QUIT;
    }
}

/* Fill the form from words of the command line ("nd100 2323", "--ssh ronny@nd100 22",
 * "--serial /dev/ttyS0 9600"). Words that can not be read give an empty Telnet form. */
static void form_load(Menu *menu, const char *words)
{
    RtConnAddress *form = &menu->form;

    memset(form, 0, sizeof *form);
    form->kind = RT_CONN_TELNET;
    form->port = 23;
    form->baud = 9600;
    form->data_bits = 8;
    form->parity = 'N';
    form->stop_bits = 1;
    menu->form_other[0] = '\0';
    if ((words != NULL) && (words[0] != '\0') && (options_address(words, form, NULL, 0u) != 0))
    {
        form_load(menu, NULL); /* what options_address left half set is not kept */
    }
}

/* The address of the form as words of the command line; false when it is not complete. */
static bool form_words(const Menu *menu, char *text, size_t cap)
{
    if (menu->form.host[0] == '\0')
    {
        return false;
    }
    return rt_conn_describe(&menu->form, text, cap) == 0;
}

/* After a change on the host page: the host takes the form's address when it is complete. */
static MenuAction form_save_host(Menu *menu)
{
    SettingsHost *host = &menu->settings.hosts[menu->slot];
    char words[RT_CONN_TEXT_MAX + 1u];

    if (form_words(menu, words, sizeof words))
    {
        /* An address longer than the settings keep is not taken: cut, it would be another. */
        if (strlen(words) > SETTINGS_LAST_MAX)
        {
            menu_message(menu, "the address is too long to keep");
            return MENU_NONE;
        }
        /* The length was checked above; the precision says so to gcc. */
        (void)snprintf(host->address, sizeof host->address, "%.*s", (int)SETTINGS_LAST_MAX, words);
    }
    return MENU_SAVE_HOSTS;
}

/* Left (-1) or Right (+1) on the kind of connection: Telnet, SSH, Serial, round. Going between
 * a network kind and Serial keeps the host of the other in form_other, so going back gives it
 * again; the default port goes with the kind (23 Telnet, 22 SSH). */
static void step_kind(Menu *menu, int step)
{
    static const RtConnKind k_kinds[] = {RT_CONN_TELNET, RT_CONN_SSH, RT_CONN_SERIAL};
    RtConnAddress *form = &menu->form;
    int at = 0;

    while ((at < 3) && (k_kinds[at] != form->kind))
    {
        at++;
    }
    const RtConnKind kind = k_kinds[(at + 3 + step) % 3];
    const bool swap = (kind == RT_CONN_SERIAL) != (form->kind == RT_CONN_SERIAL);

    if (swap)
    {
        char other[sizeof menu->form_other];

        memcpy(other, menu->form_other, sizeof other);
        (void)snprintf(menu->form_other, sizeof menu->form_other, "%s", form->host);
        (void)snprintf(form->host, sizeof form->host, "%s", other);
    }
    if ((kind == RT_CONN_SSH) && (form->port == 23))
    {
        form->port = 22;
    }
    else if ((kind == RT_CONN_TELNET) && (form->port == 22))
    {
        form->port = 23;
    }
    else
    {
        /* a port that was typed stays */
    }
    form->kind = kind;
}

/* Left or Right on the speed: the next one of k_speeds; a speed not in the list goes to 9600. */
static void step_speed(RtConnAddress *form, int step)
{
    int at = 0;

    while ((at < SPEEDS) && (k_speeds[at] != form->baud))
    {
        at++;
    }
    form->baud = (at == SPEEDS) ? 9600 : k_speeds[(at + SPEEDS + step) % SPEEDS];
}

/* Left or Right on the frame: the next one of k_frames; one not in the list goes to 8N1. */
static void step_frame(RtConnAddress *form, int step)
{
    char now[8];
    int at = 0;

    frame_text(form, now, sizeof now);
    while ((at < FRAMES) && (strcmp(k_frames[at], now) != 0))
    {
        at++;
    }
    const char *next = (at == FRAMES) ? k_frames[0] : k_frames[(at + FRAMES + step) % FRAMES];

    form->data_bits = next[0] - '0';
    form->parity = next[1];
    form->stop_bits = next[2] - '0';
}

/* Left or Right on a form row; a row without values to step through does nothing. */
static MenuAction form_step(Menu *menu, int step)
{
    const int row = form_row(menu, menu->selected);
    SettingsHost *host = &menu->settings.hosts[menu->slot];

    switch (row)
    {
    case ROW_KIND:
        step_kind(menu, step);
        break;
    case ROW_SPEED:
        step_speed(&menu->form, step);
        break;
    case ROW_FRAME:
        step_frame(&menu->form, step);
        break;
    case ROW_MODEL:
        host->model = (host->model == RT_MODEL_VT100) ? RT_MODEL_TDV2200 : RT_MODEL_VT100;
        break;
    case ROW_LANGUAGE:
        host->language =
            (RtLanguage)(((int)host->language + (int)RT_LANG_COUNT + step) % (int)RT_LANG_COUNT);
        break;
    default:
        return MENU_NONE;
    }
    return (menu->page == MENU_PAGE_HOST) ? form_save_host(menu) : MENU_NONE;
}

/* Start typing into a text row, with its text now. */
static void form_edit(Menu *menu, int row)
{
    const SettingsHost *host = &menu->settings.hosts[menu->slot];

    menu->editing = row;
    switch (row)
    {
    case ROW_NAME:
        (void)snprintf(menu->line, sizeof menu->line, "%s", host->name);
        break;
    case ROW_PORT:
        (void)snprintf(menu->line, sizeof menu->line, "%d", menu->form.port);
        break;
    case ROW_USER:
        (void)snprintf(menu->line, sizeof menu->line, "%s", menu->form.user);
        break;
    case ROW_HOST:
    case ROW_DEVICE:
    default:
        /* A host is typed on the line, so one from the settings is never longer than it. */
        (void)snprintf(menu->line, sizeof menu->line, "%.*s", (int)MENU_LINE_MAX, menu->form.host);
        break;
    }
}

/* Return on Connect: the form's address as words in line, for the program to connect to. */
static MenuAction form_connect(Menu *menu)
{
    if (!form_words(menu, menu->line, sizeof menu->line))
    {
        menu_message(menu, (menu->form.kind == RT_CONN_SERIAL) ? "no device" : "no host");
        return MENU_NONE;
    }
    return MENU_CONNECT;
}

/* "Add a host": a new host with the last address and the model and language in use; its name
 * is typed first. */
static MenuAction add_host(Menu *menu)
{
    AppSettings *s = &menu->settings;

    if (s->host_count >= SETTINGS_HOSTS_MAX)
    {
        menu_message(menu, "the list is full");
        return MENU_NONE;
    }
    SettingsHost *host = &s->hosts[s->host_count];

    (void)snprintf(host->name, sizeof host->name, "host %d", s->host_count + 1);
    (void)snprintf(host->address, sizeof host->address, "%s", menu->last);
    host->model = s->model;
    host->language = s->language;
    menu->slot = s->host_count;
    s->host_count++;
    form_load(menu, host->address);
    go(menu, MENU_PAGE_HOST, 0);
    menu->selected = form_item(menu, ROW_NAME);
    form_edit(menu, ROW_NAME);
    return MENU_SAVE_HOSTS;
}

/* Return on a form page (Quick connect or one host). */
static MenuAction take_form(Menu *menu)
{
    AppSettings *s = &menu->settings;
    SettingsHost *host = &s->hosts[menu->slot];
    const int row = form_row(menu, menu->selected);

    switch (row)
    {
    case ROW_CONNECT:
        menu->open = false;
        return MENU_CONNECT_HOST;
    case ROW_GO:
        return form_connect(menu);
    case ROW_NAME:
    case ROW_HOST:
    case ROW_PORT:
    case ROW_USER:
    case ROW_DEVICE:
        form_edit(menu, row);
        return MENU_NONE;
    case ROW_DELETE:
        memmove(host, host + 1, (size_t)(s->host_count - menu->slot - 1) * sizeof *host);
        s->host_count--;
        go(menu, MENU_PAGE_HOSTS, (menu->slot < s->host_count) ? menu->slot : s->host_count);
        return MENU_SAVE_HOSTS;
    default:
        return form_step(menu, 1); /* Return steps forward, as Right does */
    }
}

static MenuAction connect_key_line(Menu *menu, const KeyEvent *event);

/* Take the typed line into the row being typed; false (with a message) when it can not be. */
static bool form_take_line(Menu *menu)
{
    SettingsHost *host = &menu->settings.hosts[menu->slot];
    char *end = NULL;
    const long port = strtol(menu->line, &end, 10);

    switch (menu->editing)
    {
    case ROW_NAME:
        if (menu->line[0] == '\0')
        {
            menu_message(menu, "the name can not be empty");
            return false;
        }
        /* Typing stops at SETTINGS_NAME_MAX characters; the length here says so to gcc. */
        (void)snprintf(host->name, sizeof host->name, "%.*s", (int)SETTINGS_NAME_MAX, menu->line);
        return true;
    case ROW_PORT:
        if ((end == menu->line) || (*end != '\0') || (port < 1L) || (port > 65535L))
        {
            menu_message(menu, "a port is 1 to 65535");
            return false;
        }
        menu->form.port = (int)port;
        menu->form.given = true;
        return true;
    case ROW_USER:
        /* Typing stops at RT_CONN_USER_MAX characters (form_typing). */
        (void)snprintf(menu->form.user, sizeof menu->form.user, "%.*s", (int)RT_CONN_USER_MAX,
                       menu->line);
        return true;
    case ROW_HOST:
    case ROW_DEVICE:
    default:
        if (menu->line[0] == '\0')
        {
            menu_message(menu, (menu->editing == ROW_DEVICE) ? "no device" : "no host");
            return false;
        }
        (void)snprintf(menu->form.host, sizeof menu->form.host, "%s", menu->line);
        return true;
    }
}

/* A key while a row of a form is typed: Return takes the line, Esc leaves the row as it was. */
static MenuAction form_typing(Menu *menu, const KeyEvent *event)
{
    const bool is_key = (event->kind == KEY_EVENT_KEY);

    if (is_key && (event->host == RT_HOST_ESCAPE))
    {
        menu->editing = ROW_NONE; /* the text stays as it was */
        return MENU_NONE;
    }
    if (!is_key || (event->host != RT_HOST_RETURN))
    {
        const bool name = (menu->editing == ROW_NAME);
        const size_t limit = name ? SETTINGS_NAME_MAX : RT_CONN_USER_MAX;
        const size_t length = strlen(menu->line);
        const bool text = (event->kind == KEY_EVENT_TEXT);

        /* "|" would end a field of the settings file; a blank would split the address into
           two words, so it is only typed in a name. A host or device may be longer than a
           user name, up to the line. */
        if (text && ((event->codepoint == '|') || (!name && (event->codepoint == ' '))))
        {
            return MENU_NONE;
        }
        if (text && (length >= limit) &&
            ((menu->editing == ROW_NAME) || (menu->editing == ROW_USER)))
        {
            return MENU_NONE;
        }
        return connect_key_line(menu, event);
    }
    if (!form_take_line(menu))
    {
        return MENU_NONE;
    }
    menu->editing = ROW_NONE;
    if (menu->page == MENU_PAGE_HOST)
    {
        return form_save_host(menu);
    }
    return MENU_NONE;
}

/* Return on the colours page: a set is used at once; "Own colours" opens the typing line. */
static MenuAction take_colours(Menu *menu)
{
    int count = 0;

    (void)rt_colours_sets(&count);
    menu->colours = menu->settings.colours;
    if (menu->selected >= count)
    {
        (void)rt_colours_text(
            &(RtColours){RT_COLOURS_OWN, menu->colours.foreground, menu->colours.background},
            menu->line, sizeof menu->line);
        go(menu, MENU_PAGE_OWN, 0);
        return MENU_NONE;
    }
    menu->colours.set = menu->selected;
    go_main(menu, ITEM_COLOURS);
    return MENU_SET_COLOURS;
}

/* Return on the typing line of own colours. */
static MenuAction take_own(Menu *menu)
{
    RtColours own = menu->settings.colours;
    int count = 0;

    (void)rt_colours_sets(&count);
    /* Only two hex colours here: a set name is picked on the page before. */
    if ((rt_colours_take(&own, menu->line) != 0) || (own.set != RT_COLOURS_OWN))
    {
        menu_message(menu, "Two colours: text, then background, as #00FF88 #001911");
        return MENU_NONE;
    }
    menu->colours = own;
    go(menu, MENU_PAGE_COLOURS, count);
    return MENU_SET_COLOURS;
}

/* Return on a page. */
static MenuAction take(Menu *menu)
{
    switch (menu->page)
    {
    case MENU_PAGE_MAIN:
        return take_main(menu);
    case MENU_PAGE_CONNECT:
        return take_form(menu);
    case MENU_PAGE_MODEL:
        menu->model = (menu->selected == 1) ? RT_MODEL_VT100 : RT_MODEL_TDV2200;
        go_main(menu, ITEM_MODEL);
        return MENU_SET_MODEL;
    case MENU_PAGE_LANGUAGE:
        menu->language = (RtLanguage)menu->selected;
        go_main(menu, ITEM_LANGUAGE);
        return MENU_SET_LANGUAGE;
    case MENU_PAGE_SEND:
        menu->key = menu->selected;
        menu->open = false;
        return MENU_PRESS;
    case MENU_PAGE_ALT:
        menu->slot = menu->selected;
        go(menu, MENU_PAGE_ALT_PICK, 0);
        return MENU_NONE;
    case MENU_PAGE_HOSTS:
        if (menu->selected == menu->settings.host_count)
        {
            return add_host(menu);
        }
        if (menu->selected > menu->settings.host_count)
        {
            form_load(menu, menu->last); /* Quick connect: nothing is saved */
            go(menu, MENU_PAGE_CONNECT, 0);
            return MENU_NONE;
        }
        menu->slot = menu->selected;
        form_load(menu, menu->settings.hosts[menu->slot].address);
        go(menu, MENU_PAGE_HOST, 0); /* on Connect */
        return MENU_NONE;
    case MENU_PAGE_HOST:
        return take_form(menu);
    case MENU_PAGE_STATS:
        return MENU_NONE;
    case MENU_PAGE_COLOURS:
        return take_colours(menu);
    case MENU_PAGE_OWN:
        return take_own(menu);
    case MENU_PAGE_PUSH:
        menu->slot = menu->selected;
        push_text(menu->settings.push[menu->slot], menu->settings.push_length[menu->slot],
                  menu->line, sizeof menu->line);
        go(menu, MENU_PAGE_PUSH_EDIT, 0);
        return MENU_NONE;
    case MENU_PAGE_PUSH_EDIT:
    {
        uint8_t bytes[RT_PUSH_MAX];
        const int length = push_bytes(menu->line, bytes, rt_term_push_capacity(menu->slot + 1));

        if (length < 0)
        {
            menu_message(menu, (length == -1) ? "a byte is two hex digits: <1B>"
                                              : "too long for this key");
            return MENU_NONE;
        }
        memcpy(menu->settings.push[menu->slot], bytes, (size_t)length);
        menu->settings.push_length[menu->slot] = (uint8_t)length;
        go(menu, MENU_PAGE_PUSH, menu->slot);
        return MENU_SET_PUSH;
    }
    case MENU_PAGE_MONITOR:
    case MENU_PAGE_HARDWARE:
    case MENU_PAGE_USB:
    case MENU_PAGE_LOG:
    case MENU_PAGE_VIEW:
        return MENU_NONE; /* for reading only; Esc goes back */
    case MENU_PAGE_FILES:
        return file_open(menu);
    case MENU_PAGE_FILE_NAME:
        go(menu, MENU_PAGE_FILES, menu->slot); /* menu.key: MENU_FILE_RENAME or MENU_FILE_MKDIR */
        return (menu->line[0] != '\0') ? MENU_FILE : MENU_NONE;
    case MENU_PAGE_FILE_DELETE:
    {
        const bool yes = menu->selected == 1; /* read before go() moves the chosen row */

        go(menu, MENU_PAGE_FILES, menu->slot);
        menu->key = MENU_FILE_DELETE;
        return yes ? MENU_FILE : MENU_NONE;
    }
    case MENU_PAGE_LINE:
    case MENU_PAGE_LINE_SET:
        return take_line(menu);
    case MENU_PAGE_LINE_SPEED:
        /* the speed picked is used and kept at once (Ronny, 12 December 2026: "i cant set the
           speed to 9600 and let it stay"; before, only the Connect row used it, and Esc lost it) */
        menu->line_speed = menu->selected;
        go(menu, MENU_PAGE_LINE_SET, 1); /* back on the Speed row */
        return line_connect(menu);
    case MENU_PAGE_COMMAND:
        /* run it and stay: its answers come into the log lines shown above the line */
        (void)snprintf(menu->command, sizeof menu->command, "%s", menu->line);
        menu->line[0] = '\0';
        return (menu->command[0] != '\0') ? MENU_COMMAND : MENU_NONE;
    case MENU_PAGE_FORMAT_SD:
        go_main(menu, ITEM_FORMAT_SD);
        return (menu->selected == 1) ? MENU_FORMAT_SD : MENU_NONE;
    case MENU_PAGE_PCKEYBOARD:
        menu->settings.pckeyboard = menu->selected;
        go_main(menu, ITEM_PCKEYBOARD);
        return MENU_SET_PCKEYBOARD;
    case MENU_PAGE_LINE_FRAME:
        menu->line_frame = menu->selected; /* used and kept at once, as the speed */
        go(menu, MENU_PAGE_LINE_SET, 2);
        return line_connect(menu);
    case MENU_PAGE_VIDEO:
        menu->slot = menu->selected;
        menu->open = false; /* the board saves it and changes over */
        return MENU_SET_VIDEO;
    case MENU_PAGE_QUIT:
        if (menu->selected == 0)
        {
            go_main(menu, ITEM_QUIT);
            return MENU_NONE;
        }
        menu->open = false;
        return MENU_QUIT;
    case MENU_PAGE_ALT_PICK:
    default:
        menu->key = (menu->selected == 0)   ? RT_KEYMAP_DEFAULT
                    : (menu->selected == 1) ? RT_KEYMAP_NONE
                                            : (menu->selected - PICK_EXTRA);
        go(menu, MENU_PAGE_ALT, menu->slot);
        return MENU_SET_ALT;
    }
}

/* Return on a file: plot a .PLT, show a .BMP (any case; Ronny, 11 December 2026), view any
   other. */
static MenuAction file_open(Menu *menu)
{
    if (menu->file_count < 1)
    {
        return MENU_NONE;
    }
    menu->slot = menu->selected;
    if ((menu->file_folder != NULL) && menu->file_folder[menu->slot])
    {
        menu->key = MENU_FILE_ENTER; /* the board lists the folder; the page stays */
        return MENU_FILE;
    }
    if (menu->file_pick)
    {
        menu->key = MENU_FILE_PICK; /* the program reads it for the OPCOM tool */
        return MENU_FILE;
    }
    const char *const name = chosen_file(menu);
    const size_t length = strlen(name);
    const bool plot = (length > 4u) && (strcasecmp(&name[length - 4u], ".PLT") == 0);
    const bool picture = (length > 4u) && (strcasecmp(&name[length - 4u], ".BMP") == 0);

    menu->slot = menu->selected;
    menu->key = plot ? MENU_FILE_PLOT : (picture ? MENU_FILE_PICTURE : MENU_FILE_VIEW);
    menu->open = !plot && !picture; /* a plot or picture is drawn under a closed menu */
    return MENU_FILE;
}

/* F1 to F8 on the Files page (MenuFile; the footer names them). */
static MenuAction file_key(Menu *menu, int f)
{
    /* The keys of Norton and Midnight Commander where they have one (F3 view, F5 copy,
       F6 rename, F7 mkdir, F8 delete; Ronny, 11 December 2026), ours on the rest. */
    if ((f == 9) || (menu->file_count > 0))
    {
        menu->slot = menu->selected;
    }
    if (menu->file_pick && (f != 9))
    {
        return MENU_NONE; /* picking a file: only F9, the next drive */
    }
    switch (f)
    {
    case 1:
    case 2:
        if (menu->file_count < 1)
        {
            return MENU_NONE;
        }
        menu->key = (f == 1) ? MENU_FILE_PLOT : MENU_FILE_PLOT_SLOW;
        menu->open = false;
        return MENU_FILE;
    case 3:
        menu->key = MENU_FILE_VIEW;
        return (menu->file_count > 0) ? MENU_FILE : MENU_NONE;
    case 4:
        menu->key = MENU_FILE_SEND;
        menu->open = (menu->file_count < 1);
        return (menu->file_count > 0) ? MENU_FILE : MENU_NONE;
    case 5:
        menu->key = MENU_FILE_COPY;
        return (menu->file_count > 0) ? MENU_FILE : MENU_NONE;
    case 6:
        if (menu->file_count > 0)
        {
            (void)snprintf(menu->line, sizeof menu->line, "%s", chosen_file(menu));
            menu->key = MENU_FILE_RENAME;
            go(menu, MENU_PAGE_FILE_NAME, 0);
        }
        return MENU_NONE;
    case 7:
        menu->line[0] = '\0';
        menu->key = MENU_FILE_MKDIR;
        go(menu, MENU_PAGE_FILE_NAME, 0);
        return MENU_NONE;
    case 8:
        if (menu->file_count > 0)
        {
            go(menu, MENU_PAGE_FILE_DELETE, 0); /* row 0 "No": a stray Return deletes nothing */
        }
        return MENU_NONE;
    case 9:
        menu->key = MENU_FILE_DRIVE;
        menu->selected = 0;
        return MENU_FILE;
    case 10:
        menu->key = MENU_FILE_KERMIT;
        return (menu->file_count > 0) ? MENU_FILE : MENU_NONE;
    default:
        return MENU_NONE;
    }
}

/* Esc: one page back; from the first page the menu closes. */
static MenuAction back(Menu *menu)
{
    if ((menu->page == MENU_PAGE_FILES) && menu->file_pick)
    {
        menu->file_pick = false;
        go(menu, MENU_PAGE_OPCOM, 0); /* nothing picked: back to the tool */
        return MENU_NONE;
    }
    /* One entry per MenuPage, in its order: the item of the first page to go back to. The
       ALT pick page and the page of one host go back elsewhere, below. */
    static const int k_return_to[MENU_PAGE_QUIT + 1] = {[MENU_PAGE_MAIN] = 0,
                                                        [MENU_PAGE_CONNECT] = ITEM_HOSTS,
                                                        [MENU_PAGE_MODEL] = ITEM_MODEL,
                                                        [MENU_PAGE_LANGUAGE] = ITEM_LANGUAGE,
                                                        [MENU_PAGE_SEND] = ITEM_SEND,
                                                        [MENU_PAGE_ALT] = ITEM_ALT,
                                                        [MENU_PAGE_ALT_PICK] = 0,
                                                        [MENU_PAGE_HOSTS] = ITEM_HOSTS,
                                                        [MENU_PAGE_HOST] = 0,
                                                        [MENU_PAGE_STATS] = ITEM_STATS,
                                                        [MENU_PAGE_COLOURS] = ITEM_COLOURS,
                                                        [MENU_PAGE_OWN] = 0,
                                                        [MENU_PAGE_VIDEO] = ITEM_VIDEO,
                                                        [MENU_PAGE_MONITOR] = ITEM_MONITOR,
                                                        [MENU_PAGE_HARDWARE] = ITEM_HARDWARE,
                                                        [MENU_PAGE_LINE] = ITEM_LINE,
                                                        [MENU_PAGE_PUSH] = ITEM_PUSH,
                                                        [MENU_PAGE_PCKEYBOARD] = ITEM_PCKEYBOARD,
                                                        [MENU_PAGE_FORMAT_SD] = ITEM_FORMAT_SD,
                                                        [MENU_PAGE_COMMAND] = ITEM_COMMAND,
                                                        [MENU_PAGE_USB] = ITEM_USB,
                                                        [MENU_PAGE_FILES] = ITEM_FILES,
                                                        [MENU_PAGE_LOG] = ITEM_LOG,
                                                        [MENU_PAGE_QUIT] = ITEM_QUIT};

    if ((menu->page == MENU_PAGE_MAIN) && (menu->group != GROUP_MAIN))
    {
        /* a group's page: back to the first page, on the group's row */
        go_main(menu, row_of_group(menu->group)); /* Tests: back to Screen on "Tests ..." */
        return MENU_NONE;
    }
    if (menu->page == MENU_PAGE_MAIN)
    {
        menu->open = false;
        return MENU_CLOSE;
    }
    if (menu->page == MENU_PAGE_PUSH_EDIT)
    {
        go(menu, MENU_PAGE_PUSH, menu->slot); /* left as it was */
        return MENU_NONE;
    }
    if ((menu->page == MENU_PAGE_VIEW) || (menu->page == MENU_PAGE_FILE_NAME) ||
        (menu->page == MENU_PAGE_FILE_DELETE))
    {
        go(menu, MENU_PAGE_FILES, menu->slot); /* back on the file */
        return MENU_NONE;
    }
    if ((menu->page == MENU_PAGE_LINE_SPEED) || (menu->page == MENU_PAGE_LINE_FRAME))
    {
        /* one level up, unchanged, on the row it came from */
        go(menu, MENU_PAGE_LINE_SET, (menu->page == MENU_PAGE_LINE_SPEED) ? 1 : 2);
        return MENU_NONE;
    }
    if (menu->page == MENU_PAGE_LINE_SET)
    {
        go(menu, MENU_PAGE_LINE, menu->slot); /* one level up: the list of lines */
        return MENU_NONE;
    }
    if (menu->page == MENU_PAGE_ALT_PICK)
    {
        go(menu, MENU_PAGE_ALT, menu->slot);
        return MENU_NONE;
    }
    if (menu->page == MENU_PAGE_HOST)
    {
        go(menu, MENU_PAGE_HOSTS, menu->slot);
        return MENU_NONE;
    }
    if (menu->page == MENU_PAGE_CONNECT)
    {
        go(menu, MENU_PAGE_HOSTS, menu->settings.host_count + 1); /* on Quick connect */
        return MENU_NONE;
    }
    if (menu->page == MENU_PAGE_OWN)
    {
        int count = 0;

        (void)rt_colours_sets(&count);
        go(menu, MENU_PAGE_COLOURS, count);
        return MENU_NONE;
    }
    go_main(menu, k_return_to[menu->page]);
    return MENU_NONE;
}

/* A letter in a list: the next item whose name starts with it. */
static void jump(Menu *menu, uint32_t letter)
{
    const int count = item_count(menu);
    char text[TEXT_MAX];

    for (int step = 1; step <= count; step++)
    {
        const int item = (menu->selected + step) % count;

        item_text(menu, item, text, sizeof text);
        /* In the key lists the name comes after the key number and its blanks. */
        const bool keys = (menu->page == MENU_PAGE_SEND) || (menu->page == MENU_PAGE_ALT_PICK);
        const char *name = text;

        if (keys)
        {
            name += strcspn(name, " ");
            name += strspn(name, " ");
        }
        if (toupper((unsigned char)name[0]) == toupper((int)letter))
        {
            menu->selected = item;
            return;
        }
    }
}

/* A key on a typed line: Backspace, or a printable ASCII character. */
static MenuAction connect_key_line(Menu *menu, const KeyEvent *event)
{
    const size_t length = strlen(menu->line);

    if ((event->kind == KEY_EVENT_KEY) && (event->host == RT_HOST_BACKSPACE) && (length > 0u))
    {
        menu->line[length - 1u] = '\0';
    }
    else if ((event->kind == KEY_EVENT_TEXT) && (event->codepoint >= 0x20u) &&
             (event->codepoint < 0x7Fu) && (length < MENU_LINE_MAX))
    {
        menu->line[length] = (char)event->codepoint;
        menu->line[length + 1u] = '\0';
    }
    else
    {
        /* other keys are not taken on this line */
    }
    return MENU_NONE;
}

/* Up, Down, Page Up, Page Down, Home, End in a list. */
static void move(Menu *menu, int host)
{
    const int count = item_count(menu);
    int to = menu->selected;

    to += (host == RT_HOST_UP) ? -1 : (host == RT_HOST_DOWN) ? 1 : 0;
    to += (host == RT_HOST_PAGEUP) ? -PAGE_STEP : (host == RT_HOST_PAGEDOWN) ? PAGE_STEP : 0;
    to = (host == RT_HOST_HOME) ? 0 : (host == RT_HOST_END) ? (count - 1) : to;
    menu->selected = (to < 0) ? 0 : (to >= count) ? (count - 1) : to;
}

MenuAction menu_event(Menu *menu, const KeyEvent *event)
{
    if ((menu == NULL) || (event == NULL) || !menu->open)
    {
        return MENU_CLOSE;
    }
    const bool is_key = (event->kind == KEY_EVENT_KEY);

    menu->message[0] = '\0';
    if (is_key && (event->host == (RT_HOST_F1 + 11)))
    {
        menu->open = false;
        return MENU_CLOSE;
    }
    const bool form = (menu->page == MENU_PAGE_HOST) || (menu->page == MENU_PAGE_CONNECT);

    if (form && (menu->editing != ROW_NONE))
    {
        return form_typing(menu, event);
    }
    if (form && is_key && ((event->host == RT_HOST_LEFT) || (event->host == RT_HOST_RIGHT)))
    {
        return form_step(menu, (event->host == RT_HOST_LEFT) ? -1 : 1);
    }
    if (is_key && (event->host == RT_HOST_ESCAPE))
    {
        return back(menu);
    }
    if ((menu->page == MENU_PAGE_FILES) && is_key && (event->host >= RT_HOST_F1) &&
        (event->host <= (RT_HOST_F1 + 9)))
    {
        return file_key(menu, event->host - RT_HOST_F1 + 1);
    }
    if (((menu->page == MENU_PAGE_QUIT) || (menu->page == MENU_PAGE_FILE_DELETE)) &&
        (event->kind == KEY_EVENT_TEXT))
    {
        const uint32_t answer = event->codepoint | 0x20u; /* lower case */

        if ((answer == 'y') || (answer == 'n'))
        {
            menu->selected = (answer == 'y') ? 1 : 0;
            return take(menu);
        }
    }
    if (is_key && (event->host == RT_HOST_RETURN))
    {
        return take(menu);
    }
    if ((menu->page == MENU_PAGE_OWN) || (menu->page == MENU_PAGE_PUSH_EDIT) ||
        (menu->page == MENU_PAGE_COMMAND) || (menu->page == MENU_PAGE_FILE_NAME))
    {
        return connect_key_line(menu, event);
    }
    if (is_key)
    {
        move(menu, event->host);
    }
    else if ((event->kind == KEY_EVENT_TEXT) && (event->codepoint > 0x20u) &&
             (event->codepoint < 0x7Fu))
    {
        jump(menu, event->codepoint);
    }
    else
    {
        /* nothing for this event */
    }
    return MENU_NONE;
}

/* One row of the box: frame, text cut or filled to the width, frame. */
void menu_box_row(Writer *w, int row, int col, int width, const char *text, bool chosen)
{
    const int room = width - 4;
    int used = 0;

    writer_cursor(w, row, col);
    writer_text(w, ESC_TEXT "[0;1;37;44m" FRAME_V " ");
    if (chosen)
    {
        writer_text(w, ESC_TEXT "[0;30;47m");
    }
    /* Count characters, not bytes: a label of the key top may be UTF-8. A byte 10xxxxxx
       continues the character before it. */
    for (size_t at = 0u; (text[at] != '\0') && (used < room); at++)
    {
        const uint8_t byte = (uint8_t)text[at];

        if ((text[at] == MENU_ROW_ON[0]) || (text[at] == MENU_ROW_OFF[0]))
        {
            /* a chosen part of the row starts or ends; it takes no column */
            writer_text(w, (chosen || (text[at] == MENU_ROW_ON[0])) ? ESC_TEXT "[0;30;47m"
                                                                    : ESC_TEXT "[0;1;37;44m");
            continue;
        }
        if ((byte < 0x20u) || (byte == 0x7Fu))
        {
            writer_text(w, "."); /* a CR in a text drew the rest of it outside the box */
            used++;
            continue;
        }
        writer_bytes(w, &text[at], 1u);
        while (((uint8_t)text[at + 1u] & 0xC0u) == 0x80u)
        {
            at++;
            writer_bytes(w, &text[at], 1u);
        }
        used++;
    }
    writer_text(w, chosen ? ESC_TEXT "[0;30;47m" : ESC_TEXT "[0;1;37;44m");
    for (; used < room; used++)
    {
        writer_text(w, " ");
    }
    writer_text(w, ESC_TEXT "[0;1;37;44m " FRAME_V);
}

/* The help line at the foot of a page: a bar of black on cyan across the inside of the frame,
 * so it is never taken for a menu row (white on blue) or the chosen row (black on white).
 * Ronny, 4 December 2026. The help texts are ASCII, one byte a column. */
void menu_key_columns(const char *const *keys, const char *const *names, size_t count,
                      char *key_line, char *name_line, size_t cap)
{
    size_t at = 0u;

    if ((keys == NULL) || (names == NULL) || (key_line == NULL) || (name_line == NULL) ||
        (cap == 0u))
    {
        return;
    }
    for (size_t i = 0u; i < count; i++)
    {
        const size_t key = strlen(keys[i]);
        const size_t name = strlen(names[i]);
        const size_t wide = ((key > name) ? key : name) + 2u; /* two blanks between columns */

        if ((at + wide) >= cap)
        {
            break;
        }
        (void)snprintf(&key_line[at], cap - at, "%-*s", (int)wide, keys[i]);
        (void)snprintf(&name_line[at], cap - at, "%-*s", (int)wide, names[i]);
        at += wide;
    }
    key_line[at] = '\0';
    name_line[at] = '\0';
}

/* The two footer lines of the Files page: each F-key over the word for what it does, in
   columns (Ronny, 11 December 2026: one line of "F1plot F2slow ..." was too cramped). */
static void files_footer(char *keys, char *names, size_t cap)
{
    static const char *const k_keys[] = {"F1", "F2", "F3", "F4", "F5",
                                         "F6", "F7", "F8", "F9", "F10"};
    static const char *const k_names[] = {"plot", "slow",   "view",  "send",   "copy",
                                          "rename", "mkdir", "delete", "stick/SD", "kermit"};

    menu_key_columns(k_keys, k_names, sizeof k_keys / sizeof k_keys[0], keys, names, cap);
}

static void box_footer(Writer *w, int row, int col, int width, const char *text)
{
    const int room = width - 2;
    int used = 0;

    writer_cursor(w, row, col);
    writer_text(w, ESC_TEXT "[0;1;37;44m" FRAME_V ESC_TEXT "[0;30;46m ");
    used++;
    for (; (text[used - 1] != '\0') && (used < room); used++)
    {
        writer_bytes(w, &text[used - 1], 1u);
    }
    for (; used < room; used++)
    {
        writer_text(w, " ");
    }
    writer_text(w, ESC_TEXT "[0;1;37;44m" FRAME_V);
}

void menu_box_edge(Writer *w, int row, int col, int width, const char *title)
{
    const bool top = (title != NULL);
    int used = 0;

    writer_cursor(w, row, col);
    writer_text(w, ESC_TEXT "[0;1;37;44m");
    writer_text(w, top ? FRAME_TL FRAME_H " " : FRAME_BL);
    used = top ? 3 : 1;
    for (; top && (title[used - 3] != '\0') && (used < (width - 2)); used++)
    {
        writer_bytes(w, &title[used - 3], 1u);
    }
    if (top && (used < (width - 2)))
    {
        writer_text(w, " ");
        used++;
    }
    for (; used < (width - 1); used++)
    {
        writer_text(w, FRAME_H);
    }
    writer_text(w, top ? FRAME_TR : FRAME_BR);
}

/* The rows of the page where own colours are typed. */
static int own_rows(const Menu *menu, Writer *w, int row, int col, int width)
{
    char text[TEXT_MAX + MENU_LINE_MAX];
    const size_t room = (size_t)(width - 7);
    const size_t length = strlen(menu->line);
    const char *shown = (length > room) ? &menu->line[length - room] : menu->line;

    if (menu->page == MENU_PAGE_COMMAND)
    {
        /* the newest log lines, where the answers go (MENU_COMMAND_ROWS of them) */
        const int first = (menu->log_count > MENU_COMMAND_ROWS) ? (menu->log_count - MENU_COMMAND_ROWS)
                                                                : 0;

        for (int i = 0; i < MENU_COMMAND_ROWS; i++)
        {
            const int at = first + i;

            menu_box_row(w, row + i, col, width,
                         ((menu->log_lines != NULL) && (at < menu->log_count)) ? menu->log_lines[at]
                                                                               : "",
                         false);
        }
        (void)snprintf(text, sizeof text, "> %s_", shown);
        menu_box_row(w, row + MENU_COMMAND_ROWS, col, width, text, true);
        return MENU_COMMAND_ROWS + 1;
    }
    if (menu->page == MENU_PAGE_FILE_NAME)
    {
        if (menu->key == MENU_FILE_MKDIR)
        {
            (void)snprintf(text, sizeof text, "Name of the new folder:");
        }
        else
        {
            (void)snprintf(text, sizeof text, "New name for %s:", chosen_file(menu));
        }
        menu_box_row(w, row, col, width, text, false);
        menu_box_row(w, row + 1, col, width, "  (nothing of that name may be there)", false);
    }
    else if (menu->page == MENU_PAGE_PUSH_EDIT)
    {
        (void)snprintf(text, sizeof text, "P%d, at most %u bytes. A control byte as hex:",
                       menu->slot + 1, (unsigned)rt_term_push_capacity(menu->slot + 1));
        menu_box_row(w, row, col, width, text, false);
        menu_box_row(w, row + 1, col, width, "  <0D> CR  <0A> LF  <1B> ESC  <3C> is <", false);
    }
    else
    {
        menu_box_row(w, row, col, width, "Text colour, then background, as hex:", false);
        menu_box_row(w, row + 1, col, width, "  #00FF88 #001911   #FFBF00 #0A0800", false);
    }
    (void)snprintf(text, sizeof text, "> %s_", shown);
    menu_box_row(w, row + 2, col, width, text, true);
    return 3;
}

/* A page where one line is typed: it has a fixed height. */
static bool page_is_typed(MenuPage page)
{
    return (page == MENU_PAGE_OWN) || (page == MENU_PAGE_PUSH_EDIT) ||
           (page == MENU_PAGE_FILE_NAME) || (page == MENU_PAGE_COMMAND);
}

/* Footer lines of the box: the Files page has its keys over their names. */
static int foot_rows(const Menu *menu)
{
    return (menu->page == MENU_PAGE_FILES) ? 2 : 1;
}

/* Items of a list page shown at once: all of them, or as many as the screen has room for. */
static int list_rows(const Menu *menu, int rows)
{
    const int count = item_count(menu);
    const int feet = foot_rows(menu);

    return ((count + 3 + feet) > (rows - 2)) ? (rows - 5 - feet) : count;
}

int menu_box_height(const Menu *menu, int rows)
{
    if ((menu == NULL) || !menu->open || (rows < 6))
    {
        return 0;
    }
    if (menu->page == MENU_PAGE_OPCOM)
    {
        return rows; /* the tool has its own box (opcom_tool_draw); its page tells it apart */
    }
    if (menu->page == MENU_PAGE_COMMAND)
    {
        return MENU_COMMAND_ROWS + 5;
    }
    return page_is_typed(menu->page) ? 7 : (list_rows(menu, rows) + 3 + foot_rows(menu));
}

size_t menu_draw(const Menu *menu, int rows, int cols, char *buf, size_t cap)
{
    if ((menu == NULL) || (buf == NULL) || (cap == 0u) || !menu->open || (rows < 6) ||
        (cols < 20))
    {
        return 0u;
    }
    if (menu->page == MENU_PAGE_OPCOM)
    {
        /* the tool has its own box; drawn from here so every program shows it as the menu */
        return opcom_tool_draw(menu->opcom_tool, rows, cols, buf, cap);
    }
    /* one byte kept for the 0 at the end: callers and tests read buf as a C string, and
       without it a shorter draw showed the end of a longer one before it */
    Writer w = {buf, cap - 1u, 0u, false};
    const int width = (cols - 2 < BOX_WIDTH) ? (cols - 2) : BOX_WIDTH;
    const bool files = menu->page == MENU_PAGE_FILES;
    const int list = list_rows(menu, rows);
    const bool typing = page_is_typed(menu->page);
    const bool form = (menu->page == MENU_PAGE_CONNECT) || (menu->page == MENU_PAGE_HOST);
    const int top_row = (rows - menu_box_height(menu, rows)) / 2;
    const int col = (cols - width) / 2;
    const int first = (menu->selected < list) ? 0 : (menu->selected - list + 1);
    char text[TEXT_MAX];
    int row = top_row + 1;

    writer_text(&w, ESC_TEXT "[?25l");
    menu_box_edge(&w, top_row, col, width, page_title(menu));
    if (typing)
    {
        row += own_rows(menu, &w, row, col, width);
    }
    for (int i = 0; !typing && (i < list); i++)
    {
        item_text(menu, first + i, text, sizeof text);
        menu_box_row(&w, row, col, width, text, (first + i) == menu->selected);
        row++;
    }
    menu_box_row(&w, row, col, width, menu->message, false);
    if (files)
    {
        char keys[TEXT_MAX];
        char names[TEXT_MAX];

        if (menu->file_pick)
        {
            /* the pick window of the OPCOM tool (docs/c/opcom-tool.md, "Files and loading") */
            static const char *const k_keys[] = {"F9", "Up/Dn", "Return", "Esc"};
            static const char *const k_names[] = {"stick/SD", "file", "pick", "back"};

            menu_key_columns(k_keys, k_names, 4u, keys, names, sizeof keys);
        }
        else
        {
            files_footer(keys, names, sizeof keys);
        }
        box_footer(&w, row + 1, col, width, keys);
        box_footer(&w, row + 2, col, width, names);
        menu_box_edge(&w, row + 3, col, width, NULL);
        writer_text(&w, ESC_TEXT "[0m");
        buf[w.used] = '\0';
        return w.full ? 0u : w.used;
    }
    box_footer(&w, row + 1, col, width,
               (form && (menu->editing != ROW_NONE))
                   ? "Type, then Return   Esc: leave it as it was"
               : form   ? "Up/Down   Left/Right: change   Return: type or take   Esc: back"
               : typing ? "Return: use   Esc: back   F12: close"
               : (menu->page == MENU_PAGE_VIEW) ? "Up/Down PgUp/PgDn Home/End   Esc: back"
                        : "Up/Down, Return   Esc: back   F12: close");
    menu_box_edge(&w, row + 2, col, width, NULL);
    writer_text(&w, ESC_TEXT "[0m");
    buf[w.used] = '\0';
    return w.full ? 0u : w.used;
}
