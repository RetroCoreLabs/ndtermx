/*
 * opcom_tool.c - the OPCOM tool (opcom_tool.h): pages, keys and the box.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The screen is c/docs/opcom-tool.md; "spec" in a comment is that page. The OPCOM commands are
 * the engine's (opcom.c), which names the line of RetroTerm's OpcomProtocol.cs for each.
 */
#include "opcom_tool.h"

#include <stdio.h>
#include <string.h>

#include "menu.h"
#include "retroterm/rt_keys.h"
#include "writer.h"

#define BOX_COLS  80 /* spec "The screen": 80 x 25 */
#define BODY_ROWS 18 /* rows between the top line and the key bar */
#define LIST_COLS 10 /* the page list on the left, its marker included */
#define LINE_MAX  200u
#define KEYS_MAX  9
#define ESC_TEXT  "\x1b"
#define MARK      "\xe2\x96\xb6" /* black right-pointing triangle: the chosen item */
#define DOT       "\xc2\xb7"     /* middle dot: a page the state does not allow (spec) */
#define DASHES    "------"       /* a value not known (spec "The machine states") */
#define F12       (RT_HOST_F1 + 11)
#define STS_ROW   1 /* rows of the Internal page (k_internal) */
#define PVL_ROW   4
#define ALD_ROW   10

/* What a queued command is for, in OpcomCommand.tag with an argument above bit 8. */
enum
{
    TAG_NONE,
    TAG_REGS,          /* a register dump for the Registers page */
    TAG_REG_ONE,       /* one working register */
    TAG_INTERNAL,      /* one internal register; argument: row */
    TAG_TRR,           /* a write of an internal register; argument: row */
    TAG_IRD,           /* all internal registers */
    TAG_MEM,           /* a dump for the Memory page */
    TAG_MEM_ONE,       /* one word of the Memory page */
    TAG_CODE,          /* a dump for the Code page */
    TAG_CODE_ONE,      /* one word of the Code page */
    TAG_AROUND,        /* the words around P on the Debug page */
    TAG_STEP,          /* a step: the reads of after a step follow */
    TAG_STEP_REGS,     /* all 16 levels after a step */
    TAG_STEP_INTERNAL, /* STS and PVL after a step; argument: row */
    TAG_DEBUG_STS,     /* STS for the Debug page: the level's registers follow */
    TAG_DEBUG_REGS,    /* the registers of that level: the words around P follow */
    TAG_MACL           /* master clear */
};

/* What the edit line types (OpcomTool.edit). */
enum
{
    EDIT_NONE,
    EDIT_VALUE,  /* a new value for the chosen word, register or field */
    EDIT_ADDRESS /* the first address of the Memory or Code page (F) */
};

/* The rows of the Internal page: the name, the slot read as I<n>/ (TRA side), the slot written
   (TRR side), -1 for none. The TRA names and slots are RetroTerm's InternalRegisterDefs
   (OpcomRegisters.cs:47-63, PGS as OpcomDebugWindow.axaml.cs:413); the TRR names and slots
   are OpcomDebugWindow.axaml.cs:237-238, where the comment says a deposit into slot n writes
   the TRR register of n. Unverified on a real ND-100 by this program. */
typedef struct
{
    const char *name;
    int read_slot;
    int write_slot;
} InternalRow;

static const InternalRow k_internal[OPCOM_TOOL_INTERNALS] = {
    {"PANS", 0, -1}, {"STS", 1, 1},   {"OPR", 2, -1},  {"PGS", 3, -1},   {"PVL", 4, -1},
    {"IIC", 5, -1},  {"PID", 6, 6},   {"PIE", 7, 7},   {"CSR", 8, -1},   {"ACTL", 9, -1},
    {"ALD", 10, -1}, {"PES", 11, -1}, {"PCR", 12, 3},  {"PEA", 13, -1},  {"PANC", -1, 0},
    {"IIE", -1, 5},  {"CCL", -1, 8},  {"LCIL", -1, 9}, {"UCIL", -1, 10}, {"LMP", -1, 2}};

static const char *const k_page_names[OPCOM_TOOL_PAGES] = {
    "Debug", "Registers", "Internal", "Memory", "Code", "IOX", "Boot", "Files", "Console", "Log"};

/* The Registers page shows P X T A D L S B (the design, all3.py); the engine keeps
   S D P B L A T X (opcom.h). */
static const int k_reg_order[OPCOM_REGS] = {2, 7, 6, 5, 1, 4, 0, 3};

static void on_done(void *ctx, const Opcom *opcom, const OpcomCommand *command, bool ok,
                    uint16_t value);

int opcom_tool_pil(uint16_t sts)
{
    return (int)((sts & 0x0F00u) >> 8u); /* nd100x cpu_types.h:642 CURR_LEVEL */
}

/* Devices of RetroTerm's OpcomAldDecoder.cs KnownDevices, by octal address. */
static const char *ald_device(unsigned device)
{
    switch (device)
    {
    case 0400u:
        return "paper tape reader";
    case 0500u:
        return "winchester disk";
    case 01540u:
        return "SMD disk";
    case 01560u:
        return "floppy 1";
    case 01570u:
        return "floppy 2";
    case 01600u:
        return "HDLC";
    default:
        return "device";
    }
}

void opcom_tool_ald_text(uint16_t ald, char *text, size_t cap)
{
    /* OpcomAldDecoder.cs Decode: bit 15 load on power-up, bit 13 bootstrap (else BPUN),
       bits 12-0 the device; it runs what it loads when bit 15 is clear */
    const unsigned device = (unsigned)ald & 0x1FFFu;
    const bool power_up = (ald & 0x8000u) != 0u;
    const bool bootstrap = (ald & 0x2000u) != 0u;

    if ((text == NULL) || (cap == 0u))
    {
        return;
    }
    if (device == 0u)
    {
        (void)snprintf(text, cap, "stop, no load");
        return;
    }
    (void)snprintf(text, cap, "%s from %s %o, %s", bootstrap ? "bootstrap" : "BPUN",
                   ald_device(device), device, power_up ? "load only" : "load and run");
}

bool opcom_tool_page_allowed(OpcomToolMachine machine, OpcomToolPage page)
{
    if (machine == OPCOM_TOOL_SPEED_LOADER)
    {
        /* the loader answers only W R G P (spec): only loading and the log make sense */
        return (page == OPCOM_TOOL_FILES) || (page == OPCOM_TOOL_LOG);
    }
    return (unsigned)page < (unsigned)OPCOM_TOOL_PAGES;
}

/* ---- values ---------------------------------------------------------------------------- */

/* Every value unknown: after a start (spec "The machine states"). */
static void forget_all(OpcomTool *tool)
{
    memset(tool->regs_known, 0, sizeof tool->regs_known);
    memset(tool->internal_known, 0, sizeof tool->internal_known);
    memset(tool->mem_known, 0, sizeof tool->mem_known);
    memset(tool->code_known, 0, sizeof tool->code_known);
    tool->around_known = false;
    for (int i = 0; i < OPCOM_TOOL_PAGES; i++)
    {
        tool->read[i] = OPCOM_TOOL_NOT_READ_SINCE_START;
    }
}

static void stamp(OpcomTool *tool, OpcomToolPage page)
{
    tool->read[page] = OPCOM_TOOL_READ_AT;
    (void)snprintf(tool->read_clock[page], sizeof tool->read_clock[page], "%s", tool->clock);
}

static bool sts_known(const OpcomTool *tool)
{
    return tool->internal_known[STS_ROW];
}

static int pil(const OpcomTool *tool)
{
    return opcom_tool_pil(tool->internal[STS_ROW]);
}

static int queue(OpcomTool *tool, OpcomCommand c, int tag, int argument)
{
    c.tag = tag | (argument << 8u);
    if (opcom_queue(tool->opcom, &c) != 0)
    {
        (void)snprintf(tool->detail, sizeof tool->detail, "too many commands waiting");
        return -1;
    }
    return 0;
}

static int queue_kind(OpcomTool *tool, OpcomKind kind, int tag, int argument)
{
    const OpcomCommand c = {.kind = kind};

    return queue(tool, c, tag, argument);
}

static int queue_internal(OpcomTool *tool, int row, int tag)
{
    const OpcomCommand c = {.kind = OPCOM_READ_INTERNAL, .reg = k_internal[row].read_slot};

    return (k_internal[row].read_slot < 0) ? 0 : queue(tool, c, tag, row);
}

static int queue_dump(OpcomTool *tool, uint16_t address, int count, int tag)
{
    const OpcomCommand c = {.kind = OPCOM_DUMP_MEMORY, .address = address, .count = count};

    return queue(tool, c, tag, 0);
}

static int queue_regs(OpcomTool *tool, int first, int last, int tag)
{
    const OpcomCommand c = {.kind = OPCOM_DUMP_REGS, .level = first, .last_level = last};

    return queue(tool, c, tag, 0);
}

/* The words of a memory dump into a window of the tool, where they fall in it. */
static void take_words(const Opcom *opcom, uint16_t base, uint16_t *words, bool *known, int size)
{
    for (int i = 0; i < opcom->dump_count; i++)
    {
        const int at = (int)(uint16_t)((unsigned)opcom->dump_start + (unsigned)i - base);

        if (at < size)
        {
            words[at] = opcom->dump[i];
            known[at] = true;
        }
    }
}

static void take_word(uint16_t address, uint16_t value, uint16_t base, uint16_t *words, bool *known,
                      int size)
{
    const int at = (int)(uint16_t)(address - base);

    if (at < size)
    {
        words[at] = value;
        known[at] = true;
    }
}

static void take_regs(OpcomTool *tool, const Opcom *opcom, const OpcomCommand *c)
{
    const int last = (c->last_level > c->level) ? c->last_level : c->level;

    for (int level = c->level; level <= last; level++)
    {
        memcpy(tool->regs[level], opcom->regs[level], sizeof tool->regs[level]);
        for (int r = 0; r < OPCOM_REGS; r++)
        {
            tool->regs_known[level][r] = true;
        }
    }
}

/* After a step: the working registers of all 16 levels, STS and PVL (spec). */
static void after_step(OpcomTool *tool)
{
    memset(tool->regs_known, 0, sizeof tool->regs_known);
    tool->internal_known[STS_ROW] = false;
    tool->internal_known[PVL_ROW] = false;
    tool->around_known = false; /* P moved; the words are read again only by Space */
    (void)queue_regs(tool, 0, OPCOM_LEVELS - 1, TAG_STEP_REGS); /* 0<17RD */
    /* Which OPCOM command reads STS and PVL is unverified (spec "Unverified"): I1 and I4 are
       RetroTerm's slots (OpcomRegisters.cs:49, 52). */
    (void)queue_internal(tool, STS_ROW, TAG_STEP_INTERNAL);
    (void)queue_internal(tool, PVL_ROW, TAG_STEP_INTERNAL);
}

/* The Debug page's chain: STS gives the level, the level's P gives the words around P. */
static void debug_next(OpcomTool *tool, int tag)
{
    if (tag == TAG_DEBUG_STS)
    {
        (void)queue_regs(tool, pil(tool), pil(tool), TAG_DEBUG_REGS);
        return;
    }
    tool->around_base = (uint16_t)(tool->regs[pil(tool)][2] - 3u); /* P-3 to P+4 */
    (void)queue_dump(tool, tool->around_base, OPCOM_TOOL_AROUND, TAG_AROUND);
}

static void on_internal(OpcomTool *tool, const Opcom *opcom, int tag, int row)
{
    tool->internal[row] = opcom->internal[k_internal[row].read_slot];
    tool->internal_known[row] = true;
    if (tag == TAG_DEBUG_STS)
    {
        debug_next(tool, tag);
    }
    else if (tag == TAG_STEP_INTERNAL)
    {
        tool->read[OPCOM_TOOL_DEBUG] = OPCOM_TOOL_READ_AFTER_STEP;
        if ((row == PVL_ROW) && sts_known(tool) && tool->regs_known[pil(tool)][2])
        {
            (void)snprintf(tool->detail, sizeof tool->detail, "stepped to %06o",
                           (unsigned)tool->regs[pil(tool)][2]);
        }
    }
    else
    {
        stamp(tool, OPCOM_TOOL_INTERNAL);
    }
}

static void on_ird(OpcomTool *tool, const Opcom *opcom)
{
    for (int row = 0; row < OPCOM_TOOL_INTERNALS; row++)
    {
        if (k_internal[row].read_slot >= 0)
        {
            tool->internal[row] = opcom->internal[k_internal[row].read_slot];
            tool->internal_known[row] = true;
        }
    }
    stamp(tool, OPCOM_TOOL_INTERNAL);
}

/* size exemption: one case per tag */
static void on_done(void *ctx, const Opcom *opcom, const OpcomCommand *command, bool ok,
                    uint16_t value)
{
    OpcomTool *const tool = ctx;
    const int tag = command->tag & 0xFF;
    const int argument = command->tag >> 8u;

    if (!ok)
    {
        (void)snprintf(tool->detail, sizeof tool->detail, "failed: %s", opcom->last_error);
        return;
    }
    switch (tag)
    {
    case TAG_REGS:
    case TAG_STEP_REGS:
    case TAG_DEBUG_REGS:
        take_regs(tool, opcom, command);
        if (tag == TAG_REGS)
        {
            stamp(tool, OPCOM_TOOL_REGISTERS);
        }
        else if (tag == TAG_STEP_REGS)
        {
            tool->read[OPCOM_TOOL_REGISTERS] = OPCOM_TOOL_READ_AFTER_STEP;
        }
        else
        {
            debug_next(tool, tag);
        }
        break;
    case TAG_REG_ONE:
        tool->regs[command->level][command->reg] = opcom->regs[command->level][command->reg];
        tool->regs_known[command->level][command->reg] = true;
        stamp(tool, OPCOM_TOOL_REGISTERS);
        break;
    case TAG_INTERNAL:
    case TAG_STEP_INTERNAL:
    case TAG_DEBUG_STS:
        on_internal(tool, opcom, tag, argument);
        break;
    case TAG_TRR:
        if (k_internal[argument].read_slot < 0)
        {
            /* a TRR register cannot be read back (OpcomDebugWindow.axaml.cs:263): the value
               written is what is shown */
            tool->internal[argument] = value;
            tool->internal_known[argument] = true;
        }
        break;
    case TAG_IRD:
        on_ird(tool, opcom);
        break;
    case TAG_MEM:
        take_words(opcom, tool->mem_base, tool->mem, tool->mem_known, OPCOM_TOOL_MEM_WORDS);
        stamp(tool, OPCOM_TOOL_MEMORY);
        break;
    case TAG_MEM_ONE:
        take_word(command->address, value, tool->mem_base, tool->mem, tool->mem_known,
                  OPCOM_TOOL_MEM_WORDS);
        break;
    case TAG_CODE:
        take_words(opcom, tool->code_base, tool->code, tool->code_known, OPCOM_TOOL_CODE_WORDS);
        stamp(tool, OPCOM_TOOL_CODE);
        break;
    case TAG_CODE_ONE:
        take_word(command->address, value, tool->code_base, tool->code, tool->code_known,
                  OPCOM_TOOL_CODE_WORDS);
        break;
    case TAG_AROUND:
        if (opcom->dump_count == OPCOM_TOOL_AROUND)
        {
            memcpy(tool->around, opcom->dump, sizeof tool->around);
            tool->around_known = true;
        }
        stamp(tool, OPCOM_TOOL_DEBUG);
        break;
    case TAG_STEP:
        after_step(tool);
        break;
    case TAG_MACL:
        /* what master clear leaves in the registers is not known here: read them again */
        forget_all(tool);
        (void)snprintf(tool->detail, sizeof tool->detail, "master clear");
        break;
    case TAG_NONE:
    default:
        break;
    }
}

/* ---- opening, starting, leaving -------------------------------------------------------- */

void opcom_tool_open(OpcomTool *tool, Opcom *opcom)
{
    if ((tool == NULL) || (opcom == NULL))
    {
        return;
    }
    tool->open = true;
    tool->opcom = opcom;
    tool->machine = OPCOM_TOOL_STOPPED;
    tool->page = OPCOM_TOOL_DEBUG;
    tool->in_page = false;
    tool->leaving = false;
    tool->edit = EDIT_NONE;
    if (tool->step_count < 1)
    {
        tool->step_count = 1;
    }
    (void)snprintf(tool->detail, sizeof tool->detail, "CPU stopped");
    opcom_set_done(opcom, on_done, tool);
}

/* A start was typed: the CPU runs, every value is unknown, and the tool leaves once the
   engine has sent the command (spec: "the command is sent, the tool closes"). */
static void start_cpu(OpcomTool *tool, OpcomKind kind, uint16_t address)
{
    const OpcomCommand c = {.kind = kind, .address = address};

    if (queue(tool, c, TAG_NONE, 0) == 0)
    {
        forget_all(tool);
        tool->leaving = true;
    }
}

static OpcomToolAction leave(OpcomTool *tool)
{
    tool->open = false;
    tool->leaving = false;
    tool->edit = EDIT_NONE;
    return OPCOM_TOOL_LEAVE;
}

OpcomToolAction opcom_tool_tick(OpcomTool *tool, const char *clock)
{
    if ((tool == NULL) || !tool->open)
    {
        return OPCOM_TOOL_STAY;
    }
    if (clock != NULL)
    {
        (void)snprintf(tool->clock, sizeof tool->clock, "%s", clock);
    }
    if (tool->leaving && !tool->opcom->busy && (tool->opcom->queue_count == 0) &&
        (tool->opcom->state == OPCOM_STATE_IDLE))
    {
        return leave(tool);
    }
    return OPCOM_TOOL_STAY;
}

/* ---- keys ------------------------------------------------------------------------------ */

static bool is_octal_digit(uint32_t c)
{
    return (c >= (uint32_t)'0') && (c <= (uint32_t)'7');
}

static uint16_t edit_value(const OpcomTool *tool)
{
    uint32_t value = 0u;

    for (size_t i = 0u; tool->edit_text[i] != '\0'; i++)
    {
        value = (value << 3u) | (uint32_t)(tool->edit_text[i] - '0');
    }
    return (uint16_t)(value & 0xFFFFu);
}

static void edit_start(OpcomTool *tool, int kind, uint32_t first)
{
    tool->edit = kind;
    tool->edit_text[0] = (first != 0u) ? (char)first : '\0';
    tool->edit_text[(first != 0u) ? 1 : 0] = '\0';
}

static void edit_add(OpcomTool *tool, uint32_t c)
{
    const size_t length = strlen(tool->edit_text);

    if (length < (sizeof tool->edit_text - 1u))
    {
        tool->edit_text[length] = (char)c;
        tool->edit_text[length + 1u] = '\0';
    }
}

/* Write the chosen word and read it back (spec: "Return writes and reads back"). */
static void write_word(OpcomTool *tool, uint16_t address, uint16_t value, int read_tag)
{
    const OpcomCommand w = {.kind = OPCOM_WRITE_MEMORY, .address = address, .value = value};
    const OpcomCommand r = {.kind = OPCOM_READ_MEMORY, .address = address};

    if (queue(tool, w, TAG_NONE, 0) == 0)
    {
        (void)queue(tool, r, read_tag, 0);
    }
}

static void write_reg(OpcomTool *tool, uint16_t value)
{
    const int reg = k_reg_order[tool->reg_col];
    const OpcomCommand w = {
        .kind = OPCOM_WRITE_REG, .level = tool->reg_level, .reg = reg, .value = value};
    const OpcomCommand r = {.kind = OPCOM_READ_REG, .level = tool->reg_level, .reg = reg};

    if (queue(tool, w, TAG_NONE, 0) == 0)
    {
        (void)queue(tool, r, TAG_REG_ONE, 0);
    }
}

static void write_internal(OpcomTool *tool, uint16_t value)
{
    const int row = tool->internal_sel;
    const OpcomCommand w = {
        .kind = OPCOM_WRITE_INTERNAL, .reg = k_internal[row].write_slot, .value = value};

    if (queue(tool, w, TAG_TRR, row) == 0)
    {
        (void)queue_internal(tool, row, TAG_INTERNAL);
    }
}

static void set_debug_field(OpcomTool *tool, uint16_t value)
{
    if (tool->debug_sel == 0)
    {
        tool->step_count = (value > 0u) ? (int)value : 1;
    }
    else if (tool->debug_sel == 1)
    {
        tool->break_at = value;
    }
    else
    {
        tool->run_from = value;
    }
}

/* Return on the edit line. */
static void edit_take(OpcomTool *tool)
{
    const uint16_t value = edit_value(tool);
    const bool address = tool->edit == EDIT_ADDRESS;

    tool->edit = EDIT_NONE;
    if (tool->edit_text[0] == '\0')
    {
        return;
    }
    switch (tool->page)
    {
    case OPCOM_TOOL_DEBUG:
        set_debug_field(tool, value);
        break;
    case OPCOM_TOOL_REGISTERS:
        write_reg(tool, value);
        break;
    case OPCOM_TOOL_INTERNAL:
        write_internal(tool, value);
        break;
    case OPCOM_TOOL_MEMORY:
        if (address)
        {
            tool->mem_base = value;
            memset(tool->mem_known, 0, sizeof tool->mem_known);
            tool->mem_sel = 0;
            tool->read[OPCOM_TOOL_MEMORY] = OPCOM_TOOL_NOT_READ;
        }
        else
        {
            write_word(tool, (uint16_t)(tool->mem_base + (unsigned)tool->mem_sel), value,
                       TAG_MEM_ONE);
        }
        break;
    case OPCOM_TOOL_CODE:
        if (address)
        {
            tool->code_base = value;
            memset(tool->code_known, 0, sizeof tool->code_known);
            tool->code_sel = 0;
            tool->read[OPCOM_TOOL_CODE] = OPCOM_TOOL_NOT_READ;
        }
        else
        {
            write_word(tool, (uint16_t)(tool->code_base + (unsigned)tool->code_sel), value,
                       TAG_CODE_ONE);
        }
        break;
    default:
        break;
    }
}

/* A key while the edit line is open: digits, Backspace, Return, Esc. */
static void edit_event(OpcomTool *tool, const KeyEvent *event)
{
    if (event->kind == KEY_EVENT_TEXT)
    {
        if (is_octal_digit(event->codepoint))
        {
            edit_add(tool, event->codepoint);
        }
        return;
    }
    if (event->host == RT_HOST_RETURN)
    {
        edit_take(tool);
    }
    else if (event->host == RT_HOST_ESCAPE)
    {
        tool->edit = EDIT_NONE;
    }
    else if (event->host == RT_HOST_BACKSPACE)
    {
        const size_t length = strlen(tool->edit_text);

        if (length > 0u)
        {
            tool->edit_text[length - 1u] = '\0';
        }
    }
    else
    {
        /* other keys do nothing on the edit line */
    }
}

/* Space: read the page again (spec: there is no automatic refresh). */
static void refresh(OpcomTool *tool)
{
    switch (tool->page)
    {
    case OPCOM_TOOL_DEBUG:
        /* STS gives the level, then its registers, then the words around its P */
        (void)queue_internal(tool, STS_ROW, TAG_DEBUG_STS);
        (void)queue_internal(tool, PVL_ROW, TAG_INTERNAL);
        break;
    case OPCOM_TOOL_REGISTERS:
        (void)queue_regs(tool, 0, OPCOM_LEVELS - 1, TAG_REGS);
        break;
    case OPCOM_TOOL_INTERNAL:
        (void)queue_kind(tool, OPCOM_DUMP_INTERNAL, TAG_IRD, 0);
        break;
    case OPCOM_TOOL_MEMORY:
        (void)queue_dump(tool, tool->mem_base, OPCOM_TOOL_MEM_WORDS, TAG_MEM);
        break;
    case OPCOM_TOOL_CODE:
        (void)queue_dump(tool, tool->code_base, OPCOM_TOOL_CODE_WORDS, TAG_CODE);
        break;
    default:
        break;
    }
}

/* Return without an edit line: read the one chosen value. */
static void read_one(OpcomTool *tool)
{
    if (tool->page == OPCOM_TOOL_REGISTERS)
    {
        const OpcomCommand r = {
            .kind = OPCOM_READ_REG, .level = tool->reg_level, .reg = k_reg_order[tool->reg_col]};

        (void)queue(tool, r, TAG_REG_ONE, 0);
    }
    else if (tool->page == OPCOM_TOOL_INTERNAL)
    {
        (void)queue_internal(tool, tool->internal_sel, TAG_INTERNAL);
    }
    else
    {
        /* the other pages read with Space */
    }
}

static void debug_letter(OpcomTool *tool, uint32_t c)
{
    if (c == (uint32_t)'z')
    {
        const OpcomCommand s = {.kind = OPCOM_STEP, .count = tool->step_count};

        (void)queue(tool, s, TAG_STEP, 0);
    }
    else if (c == (uint32_t)'b')
    {
        start_cpu(tool, OPCOM_BREAK, tool->break_at);
    }
    else if (c == (uint32_t)'r')
    {
        start_cpu(tool, OPCOM_START, tool->run_from);
    }
    else if (c == (uint32_t)'m')
    {
        (void)queue_kind(tool, OPCOM_MACL, TAG_MACL, 0);
    }
    else if (c == (uint32_t)'e')
    {
        /* ESC leaves OPCOM's examine and command state; what the CPU then holds is
           unverified, so every value counts as unknown, as after master clear; the tool
           stays (decided by Ronny's design: only run, break and boot close it) */
        if (queue_kind(tool, OPCOM_ESC, TAG_NONE, 0) == 0)
        {
            forget_all(tool);
            (void)snprintf(tool->detail, sizeof tool->detail, "ESC sent");
        }
    }
    else
    {
        /* no other letter on the Debug page */
    }
}

/* Can a value be typed where the user is? */
static bool can_edit(const OpcomTool *tool)
{
    switch (tool->page)
    {
    case OPCOM_TOOL_DEBUG:
    case OPCOM_TOOL_REGISTERS:
    case OPCOM_TOOL_MEMORY:
    case OPCOM_TOOL_CODE:
        return true;
    case OPCOM_TOOL_INTERNAL:
        return k_internal[tool->internal_sel].write_slot >= 0;
    default:
        return false;
    }
}

/* A typed character outside the edit line. */
static void text_event(OpcomTool *tool, uint32_t codepoint)
{
    const uint32_t c = ((codepoint >= (uint32_t)'A') && (codepoint <= (uint32_t)'Z'))
                           ? (codepoint + 0x20u)
                           : codepoint;

    if (is_octal_digit(c) && can_edit(tool))
    {
        edit_start(tool, EDIT_VALUE, c);
    }
    else if (c == (uint32_t)' ')
    {
        refresh(tool);
    }
    else if ((c == (uint32_t)'f') &&
             ((tool->page == OPCOM_TOOL_MEMORY) || (tool->page == OPCOM_TOOL_CODE)))
    {
        edit_start(tool, EDIT_ADDRESS, 0u);
    }
    else if ((tool->page == OPCOM_TOOL_REGISTERS) && ((c == (uint32_t)'+') || (c == (uint32_t)'-')))
    {
        tool->reg_level =
            (tool->reg_level + ((c == (uint32_t)'+') ? 1 : (OPCOM_LEVELS - 1))) % OPCOM_LEVELS;
    }
    else if (tool->page == OPCOM_TOOL_DEBUG)
    {
        debug_letter(tool, c);
    }
    else
    {
        /* nothing for this character here */
    }
}

static int clamp(int value, int low, int high)
{
    return (value < low) ? low : ((value > high) ? high : value);
}

/* Move a window of words: the values that stay in sight move with it; the rest are unknown. */
static void scroll_words(uint16_t *base, uint16_t *words, bool *known, int size, int by)
{
    uint16_t moved[OPCOM_TOOL_MEM_WORDS];
    bool moved_known[OPCOM_TOOL_MEM_WORDS];

    for (int i = 0; i < size; i++)
    {
        const int from = i + by;
        const bool inside = (from >= 0) && (from < size);

        moved[i] = inside ? words[from] : 0u;
        moved_known[i] = inside && known[from];
    }
    memcpy(words, moved, (size_t)size * sizeof words[0]);
    memcpy(known, moved_known, (size_t)size * sizeof known[0]);
    *base = (uint16_t)((unsigned)*base + (unsigned)by);
}

/* size exemption: one case per key */
static void move_key(OpcomTool *tool, int host)
{
    const int dx = (host == RT_HOST_LEFT) ? -1 : ((host == RT_HOST_RIGHT) ? 1 : 0);
    const int dy = (host == RT_HOST_UP) ? -1 : ((host == RT_HOST_DOWN) ? 1 : 0);
    const int dp = (host == RT_HOST_PAGEUP) ? -1 : ((host == RT_HOST_PAGEDOWN) ? 1 : 0);

    switch (tool->page)
    {
    case OPCOM_TOOL_DEBUG:
        tool->debug_sel = clamp(tool->debug_sel + dy, 0, 2);
        break;
    case OPCOM_TOOL_REGISTERS:
        tool->reg_level = clamp(tool->reg_level + dy, 0, OPCOM_LEVELS - 1);
        tool->reg_col = clamp(tool->reg_col + dx, 0, OPCOM_REGS - 1);
        break;
    case OPCOM_TOOL_INTERNAL:
        /* four to a row, as drawn */
        tool->internal_sel = clamp(tool->internal_sel + dx + (4 * dy), 0, OPCOM_TOOL_INTERNALS - 1);
        break;
    case OPCOM_TOOL_MEMORY:
        if ((dx == 0) && (dy == 0) && (dp == 0))
        {
            break;
        }
        if (dp != 0)
        {
            scroll_words(&tool->mem_base, tool->mem, tool->mem_known, OPCOM_TOOL_MEM_WORDS,
                         dp * OPCOM_TOOL_MEM_WORDS); /* spec: 128 words */
        }
        else
        {
            const int step = dx + (OPCOM_TOOL_MEM_COLS * dy);
            const int to = tool->mem_sel + step;

            if ((to < 0) || (to >= OPCOM_TOOL_MEM_WORDS))
            {
                /* the window moves a row; the chosen word stays in its place on the screen */
                scroll_words(&tool->mem_base, tool->mem, tool->mem_known, OPCOM_TOOL_MEM_WORDS,
                             (to < 0) ? -OPCOM_TOOL_MEM_COLS : OPCOM_TOOL_MEM_COLS);
                tool->mem_sel = clamp(to + ((to < 0) ? OPCOM_TOOL_MEM_COLS : -OPCOM_TOOL_MEM_COLS),
                                      0, OPCOM_TOOL_MEM_WORDS - 1);
            }
            else
            {
                tool->mem_sel = to;
            }
        }
        break;
    case OPCOM_TOOL_CODE:
        if (dp != 0)
        {
            scroll_words(&tool->code_base, tool->code, tool->code_known, OPCOM_TOOL_CODE_WORDS,
                         dp * OPCOM_TOOL_CODE_WORDS);
        }
        else if (dy != 0)
        {
            const int to = tool->code_sel + dy;

            if ((to < 0) || (to >= OPCOM_TOOL_CODE_WORDS))
            {
                scroll_words(&tool->code_base, tool->code, tool->code_known, OPCOM_TOOL_CODE_WORDS,
                             dy);
            }
            else
            {
                tool->code_sel = to;
            }
        }
        else
        {
            /* Left and Right do nothing on the Code page */
        }
        break;
    default:
        break;
    }
}

/* The list of pages has the keys (layout C of the design): Up and Down choose a page, Right
   (or Return) goes into it, if the state allows it. */
static void list_key(OpcomTool *tool, const KeyEvent *event)
{
    if (event->kind != KEY_EVENT_KEY)
    {
        return;
    }
    if ((event->host == RT_HOST_UP) || (event->host == RT_HOST_DOWN))
    {
        tool->page = (OpcomToolPage)clamp((int)tool->page + ((event->host == RT_HOST_UP) ? -1 : 1),
                                          0, OPCOM_TOOL_PAGES - 1);
    }
    else if (((event->host == RT_HOST_RIGHT) || (event->host == RT_HOST_RETURN)) &&
             opcom_tool_page_allowed(tool->machine, tool->page))
    {
        tool->in_page = true;
    }
    else
    {
        /* other keys do nothing in the list */
    }
}

/* Left goes back to the list only where it does not move a cursor in the page. */
static bool at_left_edge(const OpcomTool *tool)
{
    switch (tool->page)
    {
    case OPCOM_TOOL_REGISTERS:
        return tool->reg_col == 0;
    case OPCOM_TOOL_INTERNAL:
        return (tool->internal_sel % 4) == 0;
    case OPCOM_TOOL_MEMORY:
        return (tool->mem_sel % OPCOM_TOOL_MEM_COLS) == 0;
    default:
        return true;
    }
}

OpcomToolAction opcom_tool_event(OpcomTool *tool, const KeyEvent *event)
{
    if ((tool == NULL) || (event == NULL) || !tool->open)
    {
        return OPCOM_TOOL_STAY;
    }
    const bool is_key = (event->kind == KEY_EVENT_KEY);

    if (is_key && (event->host == F12))
    {
        return leave(tool); /* spec: F12 leaves the tool from every page */
    }
    if (tool->leaving)
    {
        return OPCOM_TOOL_STAY; /* a start is going out; the tool closes when it is sent */
    }
    if (tool->edit != EDIT_NONE)
    {
        edit_event(tool, event);
        return OPCOM_TOOL_STAY;
    }
    if (!tool->in_page)
    {
        list_key(tool, event);
        return OPCOM_TOOL_STAY;
    }
    if (is_key &&
        ((event->host == RT_HOST_ESCAPE) || ((event->host == RT_HOST_LEFT) && at_left_edge(tool))))
    {
        tool->in_page = false; /* back to the list of pages (layout C) */
        return OPCOM_TOOL_STAY;
    }
    if (event->kind == KEY_EVENT_TEXT)
    {
        if ((event->codepoint >= 0x20u) && (event->codepoint < 0x7Fu))
        {
            text_event(tool, event->codepoint);
        }
        return OPCOM_TOOL_STAY;
    }
    if (event->host == RT_HOST_RETURN)
    {
        read_one(tool);
    }
    else
    {
        move_key(tool, event->host);
    }
    return OPCOM_TOOL_STAY;
}

/* ---- drawing --------------------------------------------------------------------------- */

static void value_text(bool known, uint16_t value, char *text, size_t cap)
{
    if (known)
    {
        (void)snprintf(text, cap, "%06o", (unsigned)value);
    }
    else
    {
        (void)snprintf(text, cap, DASHES);
    }
}

/* Append to a line; text past the end is left out. */
static void add(char *line, size_t cap, const char *text)
{
    /* a bounded copy, as opcom.c add_log: snprintf here draws a truncation warning from the
       board's compiler */
    const size_t at = strlen(line);
    size_t length = strlen(text);

    if (at >= cap)
    {
        return;
    }
    if (length > (cap - at - 1u))
    {
        length = cap - at - 1u;
    }
    memcpy(&line[at], text, length);
    line[at + length] = '\0';
}

static void add_value(char *line, size_t cap, bool chosen, bool known, uint16_t value)
{
    char v[8];

    value_text(known, value, v, sizeof v);
    add(line, cap, chosen ? MARK : " ");
    add(line, cap, v);
}

/* The working registers of one level, in two rows, as the Debug page shows them. */
static void debug_regs(const OpcomTool *tool, char lines[][LINE_MAX])
{
    const int level = sts_known(tool) ? pil(tool) : -1;

    for (int half = 0; half < 2; half++)
    {
        char *const line = lines[half];

        (void)snprintf(line, LINE_MAX, " ");
        for (int i = 0; i < 4; i++)
        {
            const int reg = k_reg_order[(half * 4) + i];
            char v[8];
            char part[24];

            value_text((level >= 0) && tool->regs_known[level][reg],
                       (level >= 0) ? tool->regs[level][reg] : 0u, v, sizeof v);
            (void)snprintf(part, sizeof part, " %s %s ", opcom_reg_name(reg), v);
            add(line, LINE_MAX, part);
        }
    }
}

static int debug_page(const OpcomTool *tool, char lines[][LINE_MAX])
{
    char pil_text[8];
    char pvl_text[8];

    (void)snprintf(lines[0], LINE_MAX, "%sStep count %o  %sBreak at %06o  %sRun from %06o",
                   (tool->debug_sel == 0) ? MARK : " ", (unsigned)tool->step_count,
                   (tool->debug_sel == 1) ? MARK : " ", (unsigned)tool->break_at,
                   (tool->debug_sel == 2) ? MARK : " ", (unsigned)tool->run_from);
    lines[1][0] = '\0';
    if (sts_known(tool))
    {
        /* decimal, as the level rows of the Registers page (spec: levels 0-15) */
        (void)snprintf(pil_text, sizeof pil_text, "%d", pil(tool));
    }
    else
    {
        (void)snprintf(pil_text, sizeof pil_text, "--");
    }
    /* how PVL holds the level is unverified (spec): the register is shown as it is */
    value_text(tool->internal_known[PVL_ROW], tool->internal[PVL_ROW], pvl_text, sizeof pvl_text);
    (void)snprintf(lines[2], LINE_MAX, "  PIL %s   PVL %s", pil_text, pvl_text);
    debug_regs(tool, &lines[3]);
    lines[5][0] = '\0';
    (void)snprintf(lines[6], LINE_MAX, " Around P");
    for (int i = 0; i < OPCOM_TOOL_AROUND; i++)
    {
        char v[8];
        const uint16_t address = (uint16_t)(tool->around_base + (unsigned)i);
        const bool at_p =
            tool->around_known && sts_known(tool) && (address == tool->regs[pil(tool)][2]);

        value_text(tool->around_known, tool->around[i], v, sizeof v);
        if (tool->around_known)
        {
            (void)snprintf(lines[7 + i], LINE_MAX, " %s%06o  %s", at_p ? MARK : " ",
                           (unsigned)address, v);
        }
        else
        {
            (void)snprintf(lines[7 + i], LINE_MAX, "  " DASHES "  " DASHES);
        }
    }
    return 7 + OPCOM_TOOL_AROUND;
}

static int registers_page(const OpcomTool *tool, char lines[][LINE_MAX])
{
    (void)snprintf(lines[0], LINE_MAX, " Lvl  ");
    for (int c = 0; c < OPCOM_REGS; c++)
    {
        char part[12];

        (void)snprintf(part, sizeof part, "%-7s", opcom_reg_name(k_reg_order[c]));
        add(lines[0], LINE_MAX, part);
    }
    for (int level = 0; level < OPCOM_LEVELS; level++)
    {
        char *const line = lines[1 + level];

        (void)snprintf(line, LINE_MAX, "  %2d ", level); /* spec: levels 0-15 */
        for (int c = 0; c < OPCOM_REGS; c++)
        {
            const int reg = k_reg_order[c];

            add_value(line, LINE_MAX, (level == tool->reg_level) && (c == tool->reg_col),
                      tool->regs_known[level][reg], tool->regs[level][reg]);
        }
    }
    return 1 + OPCOM_LEVELS;
}

static int internal_page(const OpcomTool *tool, char lines[][LINE_MAX])
{
    int row = 0;

    for (int i = 0; i < OPCOM_TOOL_INTERNALS; i += 4)
    {
        char *const line = lines[row];

        line[0] = '\0';
        for (int k = i; (k < (i + 4)) && (k < OPCOM_TOOL_INTERNALS); k++)
        {
            char part[24];
            char v[8];

            value_text(tool->internal_known[k], tool->internal[k], v, sizeof v);
            (void)snprintf(part, sizeof part, "%s%-5s %s  ", (k == tool->internal_sel) ? MARK : " ",
                           k_internal[k].name, v);
            add(line, LINE_MAX, part);
        }
        row++;
    }
    lines[row][0] = '\0';
    row++;
    if (tool->internal_known[ALD_ROW])
    {
        char ald[64];

        opcom_tool_ald_text(tool->internal[ALD_ROW], ald, sizeof ald);
        (void)snprintf(lines[row], LINE_MAX, " ALD %06o = %s", (unsigned)tool->internal[ALD_ROW],
                       ald);
    }
    else
    {
        (void)snprintf(lines[row], LINE_MAX, " ALD " DASHES);
    }
    return row + 1;
}

static int memory_page(const OpcomTool *tool, char lines[][LINE_MAX])
{
    (void)snprintf(lines[0], LINE_MAX, " From %06o", (unsigned)tool->mem_base);
    for (int r = 0; r < OPCOM_TOOL_MEM_ROWS; r++)
    {
        char *const line = lines[1 + r];

        (void)snprintf(line, LINE_MAX, " %06o",
                       (unsigned)(uint16_t)(tool->mem_base + (unsigned)(r * OPCOM_TOOL_MEM_COLS)));
        for (int c = 0; c < OPCOM_TOOL_MEM_COLS; c++)
        {
            const int at = (r * OPCOM_TOOL_MEM_COLS) + c;

            add_value(line, LINE_MAX, at == tool->mem_sel, tool->mem_known[at], tool->mem[at]);
        }
    }
    return 1 + OPCOM_TOOL_MEM_ROWS;
}

static int code_page(const OpcomTool *tool, char lines[][LINE_MAX])
{
    (void)snprintf(lines[0], LINE_MAX, " From %06o", (unsigned)tool->code_base);
    (void)snprintf(lines[1], LINE_MAX, " Address Octal   Instruction");
    for (int i = 0; i < OPCOM_TOOL_CODE_WORDS; i++)
    {
        char v[8];

        /* the instruction column stays empty: the disassembler is not decided (spec) */
        value_text(tool->code_known[i], tool->code[i], v, sizeof v);
        (void)snprintf(lines[2 + i], LINE_MAX, "%s%06o  %s", (i == tool->code_sel) ? MARK : " ",
                       (unsigned)(uint16_t)(tool->code_base + (unsigned)i), v);
    }
    return 2 + OPCOM_TOOL_CODE_WORDS;
}

/* The edit line (spec: "Edit <address>  old <value>  new <typed>"). */
static void edit_line(const OpcomTool *tool, char *line)
{
    char what[24];
    char old[8];
    bool known = false;
    uint16_t value = 0u;

    if (tool->edit == EDIT_ADDRESS)
    {
        (void)snprintf(line, LINE_MAX, " From %s_", tool->edit_text);
        return;
    }
    switch (tool->page)
    {
    case OPCOM_TOOL_REGISTERS:
    {
        const int reg = k_reg_order[tool->reg_col];

        (void)snprintf(what, sizeof what, "%d %s", tool->reg_level, opcom_reg_name(reg));
        known = tool->regs_known[tool->reg_level][reg];
        value = tool->regs[tool->reg_level][reg];
        break;
    }
    case OPCOM_TOOL_INTERNAL:
        (void)snprintf(what, sizeof what, "%s", k_internal[tool->internal_sel].name);
        known = tool->internal_known[tool->internal_sel];
        value = tool->internal[tool->internal_sel];
        break;
    case OPCOM_TOOL_MEMORY:
        (void)snprintf(what, sizeof what, "%06o",
                       (unsigned)(uint16_t)(tool->mem_base + (unsigned)tool->mem_sel));
        known = tool->mem_known[tool->mem_sel];
        value = tool->mem[tool->mem_sel];
        break;
    case OPCOM_TOOL_CODE:
        (void)snprintf(what, sizeof what, "%06o",
                       (unsigned)(uint16_t)(tool->code_base + (unsigned)tool->code_sel));
        known = tool->code_known[tool->code_sel];
        value = tool->code[tool->code_sel];
        break;
    default:
    {
        static const char *const k_fields[] = {"Step count", "Break at", "Run from"};
        const uint16_t k_values[] = {(uint16_t)tool->step_count, tool->break_at, tool->run_from};

        (void)snprintf(what, sizeof what, "%s", k_fields[tool->debug_sel]);
        known = true;
        value = k_values[tool->debug_sel];
        break;
    }
    }
    value_text(known, value, old, sizeof old);
    (void)snprintf(line, LINE_MAX, " Edit %s   old %s   new %s_", what, old, tool->edit_text);
}

static int page_lines(const OpcomTool *tool, char lines[][LINE_MAX])
{
    switch (tool->page)
    {
    case OPCOM_TOOL_DEBUG:
        return debug_page(tool, lines);
    case OPCOM_TOOL_REGISTERS:
        return registers_page(tool, lines);
    case OPCOM_TOOL_INTERNAL:
        return internal_page(tool, lines);
    case OPCOM_TOOL_MEMORY:
        return memory_page(tool, lines);
    case OPCOM_TOOL_CODE:
        return code_page(tool, lines);
    default:
        return 0; /* IOX, Boot, Files, Console, Log: not built yet */
    }
}

/* The keys of the bar for the page (spec "The pages", the design all3.py K). */
static size_t bar_keys(const OpcomTool *tool, const char **keys, const char **names)
{
    static const char *const k_edit[][2] = {
        {"0-7", "digit"}, {"Return", "write"}, {"Esc", "cancel"}, {"F12", "exit"}};
    static const char *const k_debug[][2] = {
        {"Z", "step"},        {"B", "break"},     {"R", "run from"}, {"M", "macl"},  {"E", "esc"},
        {"Space", "refresh"}, {"Up/Dn", "field"}, {"Left", "list"},  {"F12", "exit"}};
    static const char *const k_regs[][2] = {
        {"Space", "refresh"}, {"arrows", "pick"}, {"Return", "read one"}, {"0-7 Ret", "set"},
        {"+ -", "level"},     {"Left", "list"},   {"F12", "exit"}};
    static const char *const k_internal_keys[][2] = {{"Space", "refresh"},   {"arrows", "pick"},
                                                     {"Return", "read one"}, {"0-7 Ret", "set"},
                                                     {"Left", "list"},       {"F12", "exit"}};
    static const char *const k_memory[][2] = {
        {"Space", "refresh"}, {"arrows", "move"}, {"PgUp/Dn", "page"}, {"F", "address"},
        {"0-7 Ret", "set"},   {"Left", "list"},   {"F12", "exit"}};
    static const char *const k_code[][2] = {
        {"Space", "refresh"}, {"Up/Dn", "line"}, {"PgUp/Dn", "page"}, {"F", "address"},
        {"0-7 Ret", "set"},   {"Left", "list"},  {"F12", "exit"}};
    static const char *const k_other[][2] = {{"Left", "list"}, {"F12", "exit"}};
    static const char *const k_list[][2] = {{"Up/Dn", "page"}, {"Right", "open"}, {"F12", "exit"}};
    const char *const(*table)[2] = k_other;
    size_t count = sizeof k_other / sizeof k_other[0];

    if (!tool->in_page)
    {
        table = k_list;
        count = sizeof k_list / sizeof k_list[0];
    }
    else if (tool->edit != EDIT_NONE)
    {
        table = k_edit;
        count = sizeof k_edit / sizeof k_edit[0];
    }
    else if (tool->page == OPCOM_TOOL_DEBUG)
    {
        table = k_debug;
        count = sizeof k_debug / sizeof k_debug[0];
    }
    else if (tool->page == OPCOM_TOOL_REGISTERS)
    {
        table = k_regs;
        count = sizeof k_regs / sizeof k_regs[0];
    }
    else if (tool->page == OPCOM_TOOL_INTERNAL)
    {
        table = k_internal_keys;
        count = sizeof k_internal_keys / sizeof k_internal_keys[0];
    }
    else if (tool->page == OPCOM_TOOL_MEMORY)
    {
        table = k_memory;
        count = sizeof k_memory / sizeof k_memory[0];
    }
    else if (tool->page == OPCOM_TOOL_CODE)
    {
        table = k_code;
        count = sizeof k_code / sizeof k_code[0];
    }
    else
    {
        /* the pages not built yet: only Tab and F12 */
    }
    for (size_t i = 0u; (i < count) && (i < KEYS_MAX); i++)
    {
        keys[i] = table[i][0];
        names[i] = table[i][1];
    }
    return (count < KEYS_MAX) ? count : KEYS_MAX;
}

/* The top line: "OPCOM  <state>  <detail>", and on the right when the page was read. */
static void top_line(const OpcomTool *tool, int inside, char *line)
{
    char right[32];
    const int room = inside - 4;

    switch (tool->read[tool->page])
    {
    case OPCOM_TOOL_READ_AT:
        (void)snprintf(right, sizeof right, "read %s", tool->read_clock[tool->page]);
        break;
    case OPCOM_TOOL_READ_AFTER_STEP:
        (void)snprintf(right, sizeof right, "read after step");
        break;
    case OPCOM_TOOL_NOT_READ_SINCE_START:
        (void)snprintf(right, sizeof right, "not read since start");
        break;
    case OPCOM_TOOL_NOT_READ:
    default:
        (void)snprintf(right, sizeof right, "not read");
        break;
    }
    const int length = snprintf(
        line, LINE_MAX, "OPCOM  %-12s %s",
        (tool->machine == OPCOM_TOOL_SPEED_LOADER) ? "Speed loader" : "Stopped", tool->detail);
    const int at = (length < 0) ? 0 : ((length > room) ? room : length);
    const int width = (int)strlen(right);

    (void)snprintf(&line[at], LINE_MAX - (size_t)at, "%*s",
                   ((room - at) > width) ? (room - at) : width, right);
}

/* One body row: the page list on the left, a line of the page on the right. */
static void body_row(const OpcomTool *tool, int i, const char *page_text, char *line)
{
    char left[32];

    if (i < OPCOM_TOOL_PAGES)
    {
        const bool allowed = opcom_tool_page_allowed(tool->machine, (OpcomToolPage)i);
        const int pad = (LIST_COLS - 1) - (int)strlen(k_page_names[i]) - (allowed ? 0 : 1);

        (void)snprintf(left, sizeof left, "%s%s%s%*s", (i == (int)tool->page) ? MARK : " ",
                       allowed ? "" : DOT, k_page_names[i], (pad > 0) ? pad : 0, "");
    }
    else
    {
        (void)snprintf(left, sizeof left, "%*s", LIST_COLS, "");
    }
    (void)snprintf(line, LINE_MAX, "%s\xe2\x94\x82", left);
    add(line, LINE_MAX, page_text);
}

size_t opcom_tool_draw(const OpcomTool *tool, int rows, int cols, char *buf, size_t cap)
{
    if ((tool == NULL) || (buf == NULL) || (cap == 0u) || !tool->open || (rows < 12) || (cols < 40))
    {
        return 0u;
    }
    Writer w = {buf, cap - 1u, 0u, false}; /* one byte kept for the 0, as menu_draw */
    const int width = (cols < BOX_COLS) ? cols : BOX_COLS;
    const int body = ((rows - 5) < BODY_ROWS) ? (rows - 5) : BODY_ROWS;
    const int top = (rows - (body + 5)) / 2;
    const int col = (cols - width) / 2;
    static char lines[BODY_ROWS][LINE_MAX]; /* static: too big for the board's stack */
    char line[LINE_MAX];
    char key_line[LINE_MAX];
    char name_line[LINE_MAX];
    const char *keys[KEYS_MAX];
    const char *names[KEYS_MAX];

    memset(lines, 0, sizeof lines);
    (void)page_lines(tool, lines);
    if (tool->edit != EDIT_NONE)
    {
        edit_line(tool, lines[body - 1]);
    }
    writer_text(&w, ESC_TEXT "[?25l");
    menu_box_edge(&w, top, col, width, "OPCOM");
    top_line(tool, width, line);
    menu_box_row(&w, top + 1, col, width, line, true);
    for (int i = 0; i < body; i++)
    {
        body_row(tool, i, lines[i], line);
        menu_box_row(&w, top + 2 + i, col, width, line, false);
    }
    const size_t count = bar_keys(tool, keys, names);

    menu_key_columns(keys, names, count, key_line, name_line, sizeof key_line);
    menu_box_row(&w, top + 2 + body, col, width, key_line, true);
    menu_box_row(&w, top + 3 + body, col, width, name_line, true);
    menu_box_edge(&w, top + 4 + body, col, width, NULL);
    writer_text(&w, ESC_TEXT "[0m");
    buf[w.used] = '\0';
    return w.full ? 0u : w.used;
}
