/*
 * opcom.h - talks to OPCOM, the operator program in the microcode of an ND-100 / ND-110 /
 * ND-120, over the console line: read and write memory and registers, dump them, STOP, MACL,
 * single step, start, ESC.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Ported from the C# RetroTerm (RetroTerm.Core/Opcom/OpcomProtocol.cs). Every rule of the line
 * below is from that file, which took it from a real ND-120/CX on COM11, 9600 7E1, in
 * September 2026; the comments in opcom.c give the line of the C# file for each.
 *
 * - One character is sent, and the next only when OPCOM has echoed it (OpcomProtocol.cs:47).
 * - All numbers are octal.
 * - An echo of '?' means OPCOM refused the command (OpcomProtocol.cs:817).
 *
 * No operating system: the program gives received bytes to opcom_feed, the time to opcom_tick,
 * and sends what the send callback gets. The callback must NOT feed bytes back from inside
 * itself; a real line answers later. One Opcom is used by one thread.
 */
#ifndef OPCOM_H
#define OPCOM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OPCOM_QUEUE_MAX  16  /**< commands that can wait */
#define OPCOM_DUMP_MAX   256 /**< words a memory dump keeps */
#define OPCOM_LEVELS     16  /**< program levels, 0 to 17 octal (OpcomRegisters.cs:132) */
#define OPCOM_REGS       8   /**< working registers of a level (OpcomRegisters.cs:15) */
#define OPCOM_INTERNALS  16  /**< internal register codes 0 to 17 octal (ND-06.015.02 7.2.3.3.1) */
/** Values an IRD dump prints: "The 16 internal registers are printed out" (ND-06.015.02
    ND-100 Functional Description, 7.2.3.3.3). RetroTerm measured 15 on an ND-120/CX
    (OpcomRegisters.cs:43); a dump that brings only OPCOM_IRD_WORDS_OLD ends on quiet. */
#define OPCOM_IRD_WORDS     16
#define OPCOM_IRD_WORDS_OLD 15 /**< the older measurement (OpcomRegisters.cs:43) */
#define OPCOM_LOG_LINES  32  /**< text lines kept for the menu */
#define OPCOM_LOG_LEN    72  /**< longest line, with the NUL */
#define OPCOM_TIMEOUT_MS 2000u /**< silence that fails a command (OpcomProtocol.cs:127) */
#define OPCOM_SETTLE_MS  150u  /**< quiet that ends a dump (OpcomProtocol.cs:146) */

/** The commands. */
typedef enum
{
    OPCOM_READ_MEMORY,  /**< address */
    OPCOM_WRITE_MEMORY, /**< address, value; deposits with CR, the CPU must be stopped */
    OPCOM_READ_REG,     /**< level, reg (0..7 = S D P B L A T X) */
    OPCOM_WRITE_REG,    /**< level, reg, value */
    OPCOM_DUMP_REGS,    /**< level: the eight registers of that level */
    OPCOM_DUMP_MEMORY,  /**< address, count words (at most OPCOM_DUMP_MAX) */
    OPCOM_STOP,
    OPCOM_MACL,         /**< master clear */
    OPCOM_STEP,         /**< count instructions (1 or more) */
    OPCOM_START,        /**< address */
    OPCOM_ESC,          /**< leave OPCOM */
    OPCOM_READ_INTERNAL,  /**< reg: examine code 0..17 octal, typed "I<reg octal>/" */
    OPCOM_WRITE_INTERNAL, /**< reg, value: deposit code (ND-06.015.02 7.2.3.3.2), typed
                               "I<reg octal>/" then the value; the value OPCOM shows first is
                               that of the examine register of the same code */
    OPCOM_DUMP_INTERNAL,  /**< IRD: all internal registers into internal[] */
    OPCOM_BREAK,          /**< address: "addr." - this RUNS the CPU until address is reached */
    OPCOM_IOX,            /**< address = device: "devIO/" runs an IOX and reads its value */
    OPCOM_WRITE_OPR,      /**< value into OPR ("OPR/" value CR): the data of an output IOX */
    OPCOM_BOOT,           /**< value: "value&" loads from the device (ALD form); the CPU runs */
    OPCOM_RAW,            /**< text: typed one byte at a time on the echo; done when echoed */
    OPCOM_DUMP_SCRATCH,   /**< level to last_level: the 8 scratch registers each ("RDE") */
    OPCOM_KIND_COUNT      /**< not a command: the number of kinds */
} OpcomKind;

/** One command. Fields a kind does not use are ignored. */
typedef struct
{
    OpcomKind kind;
    uint16_t address;
    uint16_t value;
    int level;
    int reg;
    int count;
    int last_level; /**< OPCOM_DUMP_REGS: the last level; below level means level only */
    int tag;        /**< not used by the engine: given back to the done callback */
    char text[24];  /**< OPCOM_RAW: what to type, ended with NUL */
} OpcomCommand;

/** Where the engine is in a command. */
typedef enum
{
    OPCOM_STATE_IDLE,
    OPCOM_STATE_ECHO,        /**< waiting for the echo of the byte sent */
    OPCOM_STATE_READING,     /**< collecting an examined value */
    OPCOM_STATE_PROMPT,      /**< waiting for '#' (or the end of an advance line) */
    OPCOM_STATE_DUMP_MEMORY,
    OPCOM_STATE_DUMP_REGS,
    OPCOM_STATE_MACL,        /**< waiting for the two '#' of MACL */
    OPCOM_STATE_DRAIN        /**< dump complete; waiting for the line to go quiet */
} OpcomState;

/** Sends bytes on the line. */
typedef void (*OpcomSendFn)(void *ctx, const uint8_t *data, size_t length);

struct Opcom;

/** Every byte that comes or goes, before the engine reads it: received true for a byte from
    the line. */
typedef void (*OpcomRawFn)(void *ctx, const uint8_t *data, size_t length, bool received);

/** A line has been added to the text log (opcom_log_line); line is the text as kept. */
typedef void (*OpcomLineFn)(void *ctx, const char *line);

/** A command has finished; the results of the engine (dump, regs, internal) are those of this
    command while it runs. It may queue commands; it must not feed, reset or tick the engine. */
typedef void (*OpcomDoneFn)(void *ctx, const struct Opcom *opcom, const OpcomCommand *command,
                            bool ok, uint16_t value);

/** The engine. Set up with opcom_init; the fields are for reading. */
typedef struct Opcom
{
    OpcomSendFn send;
    void *send_ctx;
    OpcomDoneFn done_fn; /**< opcom_set_done; NULL: none */
    void *done_ctx;
    OpcomRawFn raw_fn; /**< opcom_set_raw; NULL: none */
    void *raw_ctx;
    OpcomLineFn line_fn; /**< opcom_set_line; NULL: none */
    void *line_ctx;
    OpcomCommand queue[OPCOM_QUEUE_MAX];
    int queue_head;
    int queue_count;
    OpcomCommand current;
    bool busy;        /**< current is running and has no result yet */
    OpcomState state;
    char out[24];     /**< bytes of the command being typed */
    size_t out_length;
    size_t out_at;    /**< next byte to be echoed */
    char digits[8];   /**< octal digits of a value being read */
    size_t digit_count;
    bool cancel_pending;   /**< the space that leaves examine mode is out (cs:106) */
    bool write_phase;      /**< the value of a write is being typed (cs:107) */
    bool exit_pending;     /**< memory deposit: skip the advance line to its space (cs:108) */
    bool cpu_running;      /**< after START; a write then ends with DEP, not CR (cs:992) */
    int macl_hashes;
    bool at_line_start;    /**< dump scanner (cs:1150) */
    bool run_is_label;
    int dump_left;         /**< values still due in a dump */
    int reg_index;         /**< value of a register dump, counted from the first */
    uint64_t now_ms;       /**< of the last opcom_tick */
    bool watchdog_on;
    uint64_t watchdog_ms;  /**< when the watchdog was last armed */
    uint64_t settle_ms;    /**< last byte while draining */
    /* Results. */
    int done;              /**< commands finished, with or without success */
    bool last_ok;
    uint16_t last_value;   /**< of a read, or the value a write deposited */
    char last_error[OPCOM_LOG_LEN];
    uint16_t regs[OPCOM_LEVELS][OPCOM_REGS];
    uint16_t scratch[OPCOM_LEVELS][OPCOM_REGS]; /**< R0 to R7 of each level, from RDE */
    uint16_t internal[OPCOM_INTERNALS]; /**< by examine code: PANS STS OPR PSR PVL ... */
    uint16_t dump[OPCOM_DUMP_MAX];
    uint16_t dump_start;
    int dump_count;
    char log[OPCOM_LOG_LINES][OPCOM_LOG_LEN];
    int log_first;         /**< oldest line in the ring */
    int log_count;
    uint32_t log_serial;   /**< goes up with each line, so a menu knows to draw again */
} Opcom;

/**
 * @brief Set up an idle engine with nothing queued.
 * @param opcom The engine.
 * @param send  Sends bytes on the line; must not feed bytes back from inside itself.
 * @param ctx   Given to send.
 * @return 0, or -1 for a NULL pointer.
 */
int opcom_init(Opcom *opcom, OpcomSendFn send, void *ctx);

/**
 * @brief Be told of each finished command, in order.
 * @param opcom The engine.
 * @param done  Called as each command ends (OpcomDoneFn); NULL: nothing is called.
 * @param ctx   Given to done.
 */
void opcom_set_done(Opcom *opcom, OpcomDoneFn done, void *ctx);

/**
 * @brief Be shown every byte that is sent and received (the console and the log of a tool).
 * @param opcom The engine.
 * @param raw   Called for each block of bytes; NULL: nothing is called.
 * @param ctx   Given to raw.
 */
void opcom_set_raw(Opcom *opcom, OpcomRawFn raw, void *ctx);

/**
 * @brief Be given each new line of the text log as it is added (the OPCOM tool's log to a file).
 * @param opcom The engine.
 * @param line  Called for each line; NULL: nothing is called.
 * @param ctx   Given to line.
 */
void opcom_set_line(Opcom *opcom, OpcomLineFn line, void *ctx);

/**
 * @brief Send bytes as they are, outside any command (a speed loader frame). The engine must
 *        be idle; what comes back is not read by it.
 * @param opcom  The engine.
 * @param data   The bytes.
 * @param length How many.
 * @return 0, or -1 for a NULL pointer or an engine that is not idle.
 */
int opcom_send_raw(Opcom *opcom, const uint8_t *data, size_t length);

/**
 * @brief The CPU is known to be stopped in OPCOM again (the speed loader ran a WAIT): a write
 *        deposits with CR again, not with DEP (cs:990-992).
 * @param opcom The engine.
 */
void opcom_cpu_stopped(Opcom *opcom);

/**
 * @brief Forget the text log (the Log page's Del).
 * @param opcom The engine.
 */
void opcom_log_clear(Opcom *opcom);

/**
 * @brief Queue a command; it starts at once when the engine is idle.
 * @param opcom   The engine.
 * @param command The command.
 * @return 0, or -1 for a NULL pointer, a bad field or a full queue.
 */
int opcom_queue(Opcom *opcom, const OpcomCommand *command);

/**
 * @brief Bytes received from the line. Bit 7 is stripped (7E1, OpcomProtocol.cs:421).
 * @param opcom  The engine.
 * @param data   The bytes.
 * @param length How many.
 */
void opcom_feed(Opcom *opcom, const uint8_t *data, size_t length);

/**
 * @brief The clock: a silent line fails a command after OPCOM_TIMEOUT_MS, and a dump ends after
 *        OPCOM_SETTLE_MS of quiet.
 * @param opcom  The engine.
 * @param now_ms A clock in milliseconds that only goes forward.
 */
void opcom_tick(Opcom *opcom, uint64_t now_ms);

/**
 * @brief Drop the queue and the running command, without sending anything; the engine is idle.
 * @param opcom The engine.
 */
void opcom_reset(Opcom *opcom);

/**
 * @brief A line of the text log, oldest first.
 * @param opcom The engine.
 * @param index 0 for the oldest of opcom->log_count lines.
 * @return The line, or "" out of range.
 */
const char *opcom_log_line(const Opcom *opcom, int index);

/**
 * @brief The name of a working register: "S" "D" "P" "B" "L" "A" "T" "X"
 *        (OpcomRegisters.cs:21).
 * @param reg 0 to 7.
 * @return The name, or "?".
 */
const char *opcom_reg_name(int reg);

/**
 * @brief The name of a working register as shown: "STS" for the status register, else as
 *        opcom_reg_name.
 * @param reg 0..7 in the order S D P B L A T X of the engine.
 * @return The name, or "?" when reg is out of range.
 */
const char *opcom_reg_label(int reg);

#endif
