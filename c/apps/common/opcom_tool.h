/*
 * opcom_tool.h - the OPCOM tool: the screens over the OPCOM engine (opcom.h) that read, set,
 * step and start an ND-100 through the OPCOM console microcode. The same in ndterm, ndtermx
 * and the RP2350pc board; the screen and its keys are decided in c/docs/opcom-tool.md.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * No operating system. The program opens the tool with the engine running (app_opcom), gives
 * it the keys (opcom_tool_event) and the clock (opcom_tool_tick), and writes the box that
 * opcom_tool_draw gives over the screen. The tool reads nothing by itself: a value is read when
 * the user presses Space or Return, or again after a step (c/docs/opcom-tool.md, "The machine
 * states"). After a start every value counts as unknown and is drawn as "------".
 *
 * One OpcomTool is used by one thread, with its engine.
 */
#ifndef OPCOM_TOOL_H
#define OPCOM_TOOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "keys_in.h"
#include "nd_memory.h"
#include "ndboot.h"
#include "opcom.h"
#include "opcom_file.h"

#define OPCOM_TOOL_INT_WRITES 11 /**< deposit codes of the Int write page, spares left out
                                     (ND-06.015.02 7.2.3.3.2) */
#define OPCOM_TOOL_MEM_ROWS   16 /**< rows of the Memory page */
#define OPCOM_TOOL_MEM_COLS   8  /**< words in a row of the Memory page */
#define OPCOM_TOOL_MEM_WORDS  (OPCOM_TOOL_MEM_ROWS * OPCOM_TOOL_MEM_COLS)
#define OPCOM_TOOL_CODE_WORDS 15 /**< lines of the Code page */
#define OPCOM_TOOL_AROUND     8  /**< words around P on the Debug page: P-3 to P+4 */
#define OPCOM_TOOL_CLOCK_MAX  12 /**< "12:41:05" and the NUL */
#define OPCOM_TOOL_DETAIL_MAX                                                                      \
    (OPCOM_LOG_LEN + 8)             /**< the top line detail: "failed: " and an error */
#define OPCOM_TOOL_EDIT_MAX  7      /**< octal digits typed on the edit line: 6, and the NUL */
#define OPCOM_TOOL_CON_LINES 32     /**< lines of the Console page kept */
#define OPCOM_TOOL_CON_LEN   72     /**< longest console line, with the NUL */
#define OPCOM_TOOL_TYPED_MAX 23     /**< a typed console line, with the NUL and room for CR */
#define OPCOM_TOOL_HISTORY   8      /**< earlier console lines for Up and Down */
#define OPCOM_TOOL_RAW_MAX   1024   /**< bytes both ways kept for the hex view of the Log page */
#define OPCOM_TOOL_FILE_MAX  65536u /**< bytes of the one file buffer (load, save) */
#define OPCOM_TOOL_NAME_MAX  64     /**< a file name, with the NUL */
#define OPCOM_TOOL_LOG_OUT   2048   /**< log text waiting to be appended to OPCOM.LOG */
#define OPCOM_TOOL_LOG_FILE  "OPCOM.LOG" /**< the file of the Log page (F and L) */

/** The pages, in the order of the list on the left. */
typedef enum
{
    OPCOM_TOOL_DEBUG,
    OPCOM_TOOL_REGISTERS,
    OPCOM_TOOL_SCRATCH,
    OPCOM_TOOL_INT_READ,  /**< the 16 examine codes (ND-06.015.02 7.2.3.3.1) */
    OPCOM_TOOL_INT_WRITE, /**< the deposit codes (ND-06.015.02 7.2.3.3.2) */
    OPCOM_TOOL_MEMORY,
    OPCOM_TOOL_CODE,
    OPCOM_TOOL_IOX,
    OPCOM_TOOL_BOOT,
    OPCOM_TOOL_FILES,
    OPCOM_TOOL_CONSOLE,
    OPCOM_TOOL_LOG,
    OPCOM_TOOL_PAGES /**< not a page: how many */
} OpcomToolPage;

/** What the machine is doing while the tool is open; Running means the tool has closed. */
typedef enum
{
    OPCOM_TOOL_STOPPED,     /**< OPCOM answers */
    OPCOM_TOOL_SPEED_LOADER /**< NDBoot runs (fast load); OPCOM does not answer */
} OpcomToolMachine;

/** When the values of a page were read, for the right of the top line. */
typedef enum
{
    OPCOM_TOOL_NOT_READ,            /**< never read while the tool was open */
    OPCOM_TOOL_READ_AT,             /**< read at OpcomTool.read_clock */
    OPCOM_TOOL_READ_AFTER_STEP,     /**< read again after a step */
    OPCOM_TOOL_NOT_READ_SINCE_START /**< the CPU was started since: every value unknown */
} OpcomToolRead;

/** What the program does after an event or a tick. */
typedef enum
{
    OPCOM_TOOL_STAY,       /**< nothing; draw again */
    OPCOM_TOOL_LEAVE,      /**< the tool closed: stop OPCOM mode and give the terminal back */
    OPCOM_TOOL_SAVE,       /**< write opcom_tool_buffer (save_length bytes) as save_name, then call
                           opcom_tool_saved */
    OPCOM_TOOL_PICK,       /**< open the file list in pick mode; the program reads the file
                                chosen into opcom_tool_buffer and calls opcom_tool_file */
    OPCOM_TOOL_LEAVE_CLEAR /**< as LEAVE, and clear the terminal's screen first (a program
                                started after a fast load, spec "Files and loading") */
} OpcomToolAction;

/** The tool. Zero it before the first opcom_tool_open; the fields are for reading. */
typedef struct
{
    bool open;
    Opcom *opcom;
    OpcomToolMachine machine;
    OpcomToolPage page;
    bool in_page; /**< the keys go to the page; false: to the list of pages on the left */
    bool leaving; /**< a start was sent: leave once its bytes are out (opcom_tool_tick) */
    char detail[OPCOM_TOOL_DETAIL_MAX]; /**< top line: "CPU stopped", "stepped to 170005" */
    char clock[OPCOM_TOOL_CLOCK_MAX];   /**< the time of the last opcom_tool_tick */
    OpcomToolRead read[OPCOM_TOOL_PAGES];
    char read_clock[OPCOM_TOOL_PAGES][OPCOM_TOOL_CLOCK_MAX];
    /* The values, kept here and not in the engine: opcom_init clears the engine each time the
       tool opens, and the values must outlive that until a start. */
    uint16_t regs[OPCOM_LEVELS][OPCOM_REGS]; /**< S D P B L A T X, as opcom.h */
    bool regs_known[OPCOM_LEVELS][OPCOM_REGS];
    uint16_t scratch[OPCOM_LEVELS][OPCOM_REGS]; /**< Scratch: R0 to R7 of each level (RDE) */
    bool scratch_known[OPCOM_LEVELS][OPCOM_REGS];
    int scratch_level; /**< Scratch: the level row, 0 to 15 */
    int scratch_col;   /**< Scratch: R0 to R7 */
    uint16_t internal[OPCOM_INTERNALS]; /**< Int read: by examine code, 0 to 17 octal */
    bool internal_known[OPCOM_INTERNALS];
    uint16_t int_write[OPCOM_TOOL_INT_WRITES]; /**< Int write: the last value the tool wrote */
    bool int_write_known[OPCOM_TOOL_INT_WRITES];
    /* The machine's memory words, one store for the Memory and the Code page: a word read or
       written on one page is known on the other (Ronny, 22 December 2026). Every read (OPCOM
       or speed loader) and every write puts its words in; opcom_tool.c says what forgets. */
    NdMemory memory;
    uint16_t mem_base;  /**< Memory: the address of its first word */
    uint16_t code_base; /**< Code: the address of its first line */
    uint16_t around_base;
    uint16_t around[OPCOM_TOOL_AROUND];
    bool around_known;
    /* Where the user is on each page. */
    int reg_level;    /**< Registers: the level row, 0 to 15 */
    int reg_col;      /**< Registers: the column, 0 to 7 in the order P X T A D L S B */
    int int_read_sel;  /**< Int read: the examine code */
    int int_write_sel; /**< Int write: the entry, 0 to OPCOM_TOOL_INT_WRITES - 1 */
    int mem_sel;      /**< Memory: the word, 0 to OPCOM_TOOL_MEM_WORDS - 1 */
    int code_sel;     /**< Code: the line */
    int debug_sel;    /**< Debug: 0 step count, 1 break at, 2 run from */
    int step_count;
    uint16_t break_at;
    uint16_t run_from;
    /* IOX page */
    uint16_t iox_device;
    uint16_t iox_read; /**< the value the last IOX showed */
    bool iox_known;
    uint16_t iox_write; /**< the word an output IOX sends (through OPR) */
    int iox_sel;        /**< 0 device, 1 write value */
    /* Boot page */
    int boot_preset; /**< index of the device (opcom_tool_boot_preset) */
    int boot_button; /**< 0 [boot], 1 [master clear + boot] */
    int ask;         /**< a question box over the page: 0 none, else what it asks (opcom_tool.c) */
    bool ask_yes;    /**< Yes is chosen in it (Cancel otherwise) */
    /* Console page */
    char con[OPCOM_TOOL_CON_LINES][OPCOM_TOOL_CON_LEN]; /**< what came back, a ring */
    int con_first;
    int con_count;
    char typed[OPCOM_TOOL_TYPED_MAX];
    char history[OPCOM_TOOL_HISTORY][OPCOM_TOOL_TYPED_MAX];
    int history_count;
    int history_at; /**< Up and Down: how far back; 0 the line being typed */
    /* Log page */
    uint16_t raw[OPCOM_TOOL_RAW_MAX]; /**< the bytes, a ring; bit 8 set for a received one */
    int raw_first;
    int raw_count;
    bool log_hex;         /**< H: the bytes in hex, not the text log */
    bool log_hold;        /**< A: the view stays where it is; false: the newest line is in sight */
    int log_top;          /**< the first line shown while log_hold */
    bool log_to_file;     /**< L: each new text line is appended to OPCOM_TOOL_LOG_FILE */
    char log_out[OPCOM_TOOL_LOG_OUT]; /**< lines waiting for the program (opcom_tool_log_text) */
    size_t log_out_length;
    OpcomToolAction want; /**< what the event or tick being taken gives back (save, pick) */
    /* Files page */
    char file_name[OPCOM_TOOL_NAME_MAX]; /**< the file picked; "" none */
    bool file_ok;                        /**< it parsed; file holds it */
    OpcomFile file;
    int file_sel; /**< the field the keys go to (opcom_tool.c FILE_PICK ... FILE_LOADER) */
    /* No slow/fast choice: while the speed loader runs every upload and download goes through
       it, else through OPCOM (Ronny, 21 December 2026). */
    int after_start;       /**< what follows a start of the speed loader (opcom_tool.c THEN_) */
    uint32_t slow_up_us;   /**< microseconds a word of the last slow upload took; 0 none yet */
    uint32_t slow_down_us; /**< the same for the last slow download */
    char last_job[OPCOM_TOOL_DETAIL_MAX]; /**< how the last upload, download, start or stop of
                                               the speed loader ended; "" none */
    int job_seen; /**< the job at the end of the last tick: a job that ended since is noted in
                       last_job */
    uint16_t save_from;
    uint16_t save_to;
    char save_as[OPCOM_TOOL_NAME_MAX];
    /* A read of a page that runs (Space, or the reads after a step): shown as a bar above the
       key bar until every value has come (Ronny, 20 December 2026) */
    int read_total; /**< values the read waits for in all; 0: no read runs */
    unsigned loader_version; /**< the speed loader's version, from its PING answer */
    bool con_hex;            /**< Console: every byte both ways in hex (F2) */
    int read_done;  /**< values of the read's finished commands */
    /* A transfer that runs: a load or a save */
    int job;         /**< 0 none, else what runs (opcom_tool.c) */
    bool job_cancel; /**< Del: no more is sent; it ends when the queue is empty */
    int job_next;    /**< words given to the engine */
    int job_done;    /**< words done */
    int job_total;   /**< words in all */
    uint64_t job_start_ms;
    size_t job_at;             /**< save: bytes in the buffer so far */
    uint16_t job_sum;          /**< save: the sum of the words */
    uint64_t now_ms;           /**< of the last opcom_tool_tick */
    const uint16_t *job_words; /**< slow load: the words, from job_load on */
    uint16_t job_load;
    /* Fast load through the speed loader, and stopping it (opcom_tool.c) */
    int fast_phase;
    uint64_t fast_ms; /**< when the phase began or the loader last answered */
    int f1_done;      /**< step 1: words of the loader put in through OPCOM */
    int f1_total;
    bool f1_skipped; /**< the loader was there already */
    int f2_done;     /**< step 2: words sent and taken */
    int f2_blocks;
    int f2_acked;          /**< blocks taken */
    int f2_sent;           /**< frames sent, resends counted */
    int f2_silent;         /**< failed tries of the block being sent, in a row */
    bool leave_after_stop; /**< F12 in the speed loader state: leave once it is stopped */
    uint16_t loader_base;  /**< from the loader's PING: what it keeps for itself */
    uint16_t loader_top;
    NdbootRx rx; /**< what the speed loader sent */
    char lreq;   /**< the command letter of the one request to the speed loader that waits for
                      its answer; 0 none (opcom_tool.c loader_send) */
    /* A request of a page to the speed loader: a READ of words, a WRITE of one word, a GO
       (opcom_tool.c, "pages through the speed loader") */
    int lop;              /**< 0 none, else what runs (opcom_tool.c) */
    OpcomToolPage lop_page;  /**< the page it is for: Memory, Code or Debug */
    uint16_t lop_address; /**< the first word of the READ out, the word written, or where GO goes */
    int lop_left;         /**< words still to read, those of the READ out included */
    int lop_asked;        /**< words of the READ out */
    int lop_shown;        /**< words of it on the page so far */
    bool lop_whole;       /**< a read of the whole page (Space): its bar, and the time stamped */
    uint16_t lop_value;   /**< the word written */
    uint16_t lop_seq;     /**< the number of the WRITE out */
    int lop_tries;        /**< failed tries in a row */
    uint16_t loader_seq;  /**< the number of the last single WRITE */
    bool stop_wanted;     /**< F12 or S while a request runs: stop the loader when it ends */
    /* For the Files page while a fast load or a download through the loader runs: where a stuck
       transfer stopped (Ronny, 21 December 2026) */
    uint32_t line_sent;     /**< bytes sent on the line since the transfer began */
    uint32_t line_received; /**< bytes received on the line since the transfer began */
    char loader_last[16];   /**< the last answer of the loader: "ACK W 000003"; "" none */
    /* Saving (OPCOM_TOOL_SAVE) */
    char save_name[OPCOM_TOOL_NAME_MAX];
    size_t save_length;
    /* The edit line: a value or an address being typed. */
    int edit;                            /**< 0 none, else what is typed (opcom_tool.c) */
    char edit_text[OPCOM_TOOL_EDIT_MAX]; /**< the octal digits */
} OpcomTool;

/**
 * @brief Open the tool on the Debug page. The values read before stay, unless the CPU was
 *        started since. The engine is to be set up (opcom_init) just before: the tool sets its
 *        done callback.
 * @param tool  The tool.
 * @param opcom The engine, running in OPCOM mode.
 */
void opcom_tool_open(OpcomTool *tool, Opcom *opcom);

/**
 * @brief Take one key or typed character.
 * @param tool  The tool.
 * @param event The event.
 * @return OPCOM_TOOL_LEAVE when the tool closed (F12, or Esc of OPCOM), else OPCOM_TOOL_STAY.
 */
OpcomToolAction opcom_tool_event(OpcomTool *tool, const KeyEvent *event);

/**
 * @brief The clock: a load or save goes on, and after a start the tool leaves when the engine
 *        has sent it.
 * @param tool   The tool.
 * @param now_ms A clock in milliseconds that only goes forward (time left of a transfer).
 * @param clock  The time of day as "HH:MM:SS", for the "read" note of the top line.
 * @return OPCOM_TOOL_LEAVE when the tool closed, OPCOM_TOOL_SAVE when a save has its bytes,
 *         else OPCOM_TOOL_STAY.
 */
OpcomToolAction opcom_tool_tick(OpcomTool *tool, uint64_t now_ms, const char *clock);

/**
 * @brief Write the tool over the screen, as ANSI codes and UTF-8, in the menu's box.
 * @param tool The tool.
 * @param rows Rows the box may use from the top.
 * @param cols Columns of the window.
 * @param buf  Gets the bytes, and a 0 after them.
 * @param cap  Room in buf, the 0 included.
 * @return Number of bytes, the 0 not counted; 0 when closed, the box did not fit or for a NULL
 *         pointer.
 */
/**
 * @brief How many values of the running page read have come.
 * @param tool The tool.
 * @return The count, or -1 when no read runs.
 */
int opcom_tool_read_shown(const OpcomTool *tool);

/**
 * @brief A number that changes whenever a running read, upload, download or speed loader
 *        request moves on, for knowing when to draw again.
 * @param tool The tool.
 * @return The number; -1 for a NULL pointer.
 */
int opcom_tool_progress(const OpcomTool *tool);

size_t opcom_tool_draw(const OpcomTool *tool, int rows, int cols, char *buf, size_t cap);

/**
 * @brief A boot device of the Boot page: RetroTerm's OpcomAldDecoder.cs BootPresets.
 * @param index 0 to opcom_tool_boot_presets() - 1.
 * @param name  Gets the name ("floppy 1560, BPUN, load only"); may be NULL.
 * @return The octal value typed before '&', or -1 out of range.
 */
int opcom_tool_boot_preset(int index, const char **name);

/**
 * @brief How many boot devices the Boot page has.
 * @return The count.
 */
int opcom_tool_boot_presets(void);

/**
 * @brief The one file buffer of the tool: a file read for loading, or bytes to be saved.
 * @param cap Gets its size in bytes; may be NULL.
 * @return The buffer, aligned for 16-bit words.
 */
uint8_t *opcom_tool_buffer(size_t *cap);

/**
 * @brief The file picked (OPCOM_TOOL_PICK) is in opcom_tool_buffer: parse it for loading.
 * @param tool   The tool.
 * @param name   Its name, for the Files page.
 * @param length Its bytes, or -1 when it could not be read.
 */
void opcom_tool_file(OpcomTool *tool, const char *name, long length);

/**
 * @brief The program wrote the file of OPCOM_TOOL_SAVE, or could not.
 * @param tool The tool.
 * @param ok   true when it was written.
 */
void opcom_tool_saved(OpcomTool *tool, bool ok);

/**
 * @brief The log lines that came since the last call while "To file" is on, CR LF after each,
 *        for the program to append to OPCOM_TOOL_LOG_FILE; then call opcom_tool_log_written.
 * @param tool   The tool.
 * @param length Gets the number of bytes; 0 when nothing waits.
 * @return The text; valid until the next call into the tool.
 */
const char *opcom_tool_log_text(OpcomTool *tool, size_t *length);

/**
 * @brief The program appended the text of opcom_tool_log_text, or could not: then "To file"
 *        goes off and the top line says so.
 * @param tool The tool.
 * @param ok   true when it was written.
 */
void opcom_tool_log_written(OpcomTool *tool, bool ok);

/**
 * @brief Tell if a page can be used in a machine state; one that cannot is marked in the list.
 * @param machine The state.
 * @param page    The page.
 * @return true when it can.
 */
bool opcom_tool_page_allowed(OpcomToolMachine machine, OpcomToolPage page);

/**
 * @brief The program level the CPU is on: bits 8 to 11 of STS (nd100x src/cpu/cpu_types.h:642,
 *        CURR_LEVEL).
 * @param sts The STS register (internal register I1).
 * @return 0 to 15.
 */
int opcom_tool_pil(uint16_t sts);

/**
 * @brief ALD (internal register I12) as words: "bootstrap from device 500, load and run"
 *        (RetroTerm OpcomAldDecoder.cs Decode).
 * @param ald  The value.
 * @param text Gets the words.
 * @param cap  Room in text.
 */
void opcom_tool_ald_text(uint16_t ald, char *text, size_t cap);

#endif
