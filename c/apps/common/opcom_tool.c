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
#include "nd100dis/decode.h"
#include "ndboot_image.h"
#include "retroterm/rt_keys.h"
#include "writer.h"

#define BOX_COLS  80 /* spec "The screen": 80 x 25 */
#define BODY_ROWS 18 /* rows between the top line and the key bar */
#define LIST_COLS 10 /* the page list on the left, its marker included */
#define LINE_MAX  200u
#define KEYS_MAX  9
#define ESC_TEXT  "\x1b"
/* The chosen item is drawn black on white, as in the menu: MARK, the item, OFF. A triangle in
   front of it came out as an empty box: the TDV font has none (Ronny, 14 December 2026). */
#define MARK    " " MENU_ROW_ON
#define OFF     MENU_ROW_OFF
#define UNKNOWN "......" /* a value not known; dashes ran together into one line */
#define F12       (RT_HOST_F1 + 11)
/* Examine codes (ND-06.015.02 7.2.3.3.1), here and in OpcomTool.internal as numbers: the
   manual's codes are octal, so ALD, code 12 octal, is 10. */
#define STS_CODE      1
#define PVL_CODE      4
#define ALD_CODE      10 /* 12 octal */
#define SPARE_CODE    14 /* 16 and 17 octal: "Spare. Do not use." */
#define INT_PER_ROW   3  /* registers in a row of the Int read and Int write pages */
#define ASK_INNER 52 /* columns inside the frame of a question box */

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
    TAG_MACL,          /* master clear */
    TAG_IOX,           /* the value an IOX showed */
    TAG_LOAD,          /* a word of a slow load */
    TAG_SAVE,          /* a dump of a save to BPUN */
    TAG_FAST_CHECK,    /* the first words at 170000: is the loader there? */
    TAG_FAST_WORD,     /* a word of the loader put in */
    TAG_FAST_START,    /* 170000! has gone out */
    TAG_SCRATCH        /* the scratch registers of all levels (RDE) */
};

/* What runs (OpcomTool.job). */
enum
{
    JOB_NONE,
    JOB_SLOW, /* slow load: word by word through OPCOM (spec "Files and loading") */
    JOB_SAVE, /* memory from A to B read and written as BPUN */
    JOB_FAST, /* fast load through the speed loader (fast_phase) */
    JOB_STOP, /* stopping the speed loader with WAIT */
    JOB_LOADER_SAVE /* as JOB_SAVE, read with READ while the speed loader runs */
};

/* The phases of a fast load and of a stop (OpcomTool.fast_phase). */
enum
{
    FP_PROBE,   /* a PING first: does the loader run already? (OPCOM then does not answer) */
    FP_CHECK,   /* step 1: is the loader still in memory? the first words at 170000 */
    FP_DEPOSIT, /* step 1: put it in through OPCOM, word by word */
    FP_START,   /* 170000! */
    FP_BANNER,  /* wait for "enabled!" (NdBootProtocol.cs WaitForTextAsync, 3000 ms) */
    FP_PING,    /* PING: version, base, top */
    FP_SEND,    /* step 2: the file in checked blocks, go-back-N */
    FP_READ,    /* step 3: read back and compare */
    FP_GO,      /* GO to the entry, after Yes */
    SP_WRITE,   /* stop: WAIT written at 171100 */
    SP_GO       /* stop: GO 171100 */
};

#define FINGERPRINT  10       /* words compared to see the loader is there (window.cs:1101) */
#define REPLY_MS     3000u    /* a reply to a frame (NdBootProtocol.cs TimeoutMs) */
#define BANNER_MS    3000u    /* the banner after the start (window.cs EnsureMonitorAsync) */
#define PING_MS      2000u    /* PING after the start (window.cs EnsureMonitorAsync) */
/* One request to the loader at a time (loader_send). RetroTerm sends 4 blocks before one is
   taken (window.cs SendImageAsync); at 115200 on the ND-120 the loader, which reads the console a
   character at a time and writes each block before it reads on, lost the blocks after the first:
   answers W001 W002 W002 W005 (Ronny's screenshot, 21 December 2026). So: send, wait for its
   answer, send the next. */
#define SILENT_MAX   5        /* failed tries of a block in a row before the send gives up
                                 (SendImageAsync) */
#define STOP_ADDRESS 0171100u /* where WAIT is written to stop the loader (spec) */
#define WAIT_WORD    0151000u /* WAIT (spec; nd100x src/cpu/cpu_instr.c do_wait) */

#define JOB_QUEUE  4   /* commands of a transfer waiting in the engine at most */
#define SAVE_CHUNK 128 /* words a save reads with one dump */

/* A request of a page to the speed loader (OpcomTool.lop). */
enum
{
    LOP_NONE,
    LOP_READ,  /* READ of the Memory or Code page, up to NDBOOT_BLOCK words a frame */
    LOP_WRITE, /* WRITE of one word, then a READ of it */
    LOP_GO     /* GO: Run from on the Debug page */
};

/* The Files page fields (OpcomTool.file_sel), top to bottom: the UPLOAD block, the DOWNLOAD
   block, the speed loader line (layout A of the Files page review, 21 December 2026). */
enum
{
    FILE_PICK,      /* [ choose file ] */
    FILE_LOAD,      /* [ upload ] */
    FILE_SAVE_FROM, /* download from */
    FILE_SAVE_TO,   /* download to */
    FILE_SAVE_AS,   /* the name of the file the download is written as */
    FILE_SAVE,      /* [ download ] */
    FILE_LOADER,    /* the speed loader line: [ start ] or [ stop ] */
    FILE_FIELDS
};

/* What follows when the speed loader has been started and answers its PING
   (OpcomTool.after_start): no slow/fast choice, the state decides (Ronny, 21 December 2026). */
enum
{
    THEN_NOTHING,  /* [ start ] or S: only start it */
    THEN_UPLOAD,   /* an upload, sent through the loader */
    THEN_DOWNLOAD  /* a download, read through the loader */
};

/* Slow, through OPCOM, an upload or download of more than this many words gets the time it would
   take on the page and a question before it starts (Ronny, 21 December 2026). */
#define SLOW_WARN_WORDS 512
/* The time a word takes slow, in microseconds, until a slow job of the same kind has run and
   measured its own (OpcomTool.slow_up_us, slow_down_us). ESTIMATES, not measured on a machine:
   at 9600 baud 7E1 a character is 1.04 ms (10 bits, PROTOCOL.md 8.1). An upload word is a
   deposit, "170000/" typed and echoed, "000000 " back, "177777" CR typed and echoed, CR LF "#"
   back: about 29 characters one after the other (the exchange of test_tool_files in
   c/apps/tests/test_opcom.c), so 30 ms. A download word is "177777 " of a dump, 7 characters,
   and a line head "170000 / " every 8 words: about 8.5 characters, so 9 ms. A faster line
   makes these too long. */
#define SLOW_UP_US   30000u
#define SLOW_DOWN_US 9000u

/* What the question box asks (OpcomTool.ask). */
enum
{
    ASK_NONE,
    ASK_BOOT,      /* "Boot from ...? Yes / Cancel" (spec, Boot page) */
    ASK_MACL_BOOT, /* the same, with master clear first */
    ASK_START,     /* "Start at <entry>? Yes / Cancel" after a fast load (spec) */
    ASK_SLOW,      /* "Slow: about M:SS. Start the speed loader first?" before a long slow
                      upload or download (Ronny, 21 December 2026); OpcomTool.after_start says
                      which */
    ASK_WARN       /* the speed loader runs: the one sentence of the tool (spec), OK */
};

/* The boot devices: OpcomAldDecoder.cs BootPresets, the value typed before '&' and its name. */
typedef struct
{
    uint16_t value;
    const char *name;
} BootPreset;

static const BootPreset k_boot[] = {{0400u, "paper tape 400, BPUN, load only"},
                                    {01560u, "floppy 1560, BPUN, load only"},
                                    {01570u, "floppy 2 1570, BPUN, load only"},
                                    {01600u, "HDLC 1600, BPUN, load only"},
                                    {020500u, "winchester 500, bootstrap, load and run"},
                                    {021540u, "SMD disk 1540, bootstrap, load and run"},
                                    {021560u, "SCSI/floppy 1560, bootstrap, load and run"},
                                    {0100400u, "paper tape 400, binary, load only"},
                                    {0101560u, "SCSI/floppy 1560, binary, load only"},
                                    {0101600u, "HDLC 1600, binary, load only"},
                                    {0120500u, "winchester 500, mass storage, load only"},
                                    {0121540u, "SMD disk 1540, mass storage, load only"},
                                    {0121560u, "SCSI/floppy 1560, mass storage, load only"}};

#define BOOT_PRESETS ((int)(sizeof k_boot / sizeof k_boot[0]))

/* What the edit line types (OpcomTool.edit). */
enum
{
    EDIT_NONE,
    EDIT_VALUE,   /* a new value for the chosen word, register or field */
    EDIT_ADDRESS, /* the first address of the Memory or Code page (F) */
    EDIT_NAME     /* the name a save is written as (Files page) */
};

/* The Int read page: the names of the examine codes 0 to 17 octal, by code (ND-06.015.02 ND-100
   Functional Description, 7.2.3.3.1). I3 is PSR there, where RetroTerm has PGS
   (OpcomRegisters.cs). The panel's ACT pseudo register is not read: "ACT/" got no answer on the
   real ND-120 (Ronny, 20 December 2026). */
static const char *const k_int_read[OPCOM_INTERNALS] = {
    "PANS", "STS", "OPR", "PSR", "PVL", "IIC", "PID", "PIE",
    "CSR",  "ACTL", "ALD", "PES", "PCR", "PEA", "spare", "spare"};

/* The Int write page: the deposit codes and their names (ND-06.015.02 7.2.3.3.2); the spares
   4, 13, 14, 16 and 17 octal are left out. A deposit follows the examine of the same code, so
   the value OPCOM shows on "I<code>/" is that of the read register, not of this one. */
typedef struct
{
    int code; /* as a number: the manual's octal code */
    const char *name;
} IntWrite;

static const IntWrite k_int_write[OPCOM_TOOL_INT_WRITES] = {
    {0, "PANC"}, {1, "STS"},   {2, "LMP"},    {3, "PCR"},     {5, "IIE"}, {6, "PID"},
    {7, "PIE"},  {8, "CCLR"}, {9, "LCILR"}, {10, "UCILR"}, {13, "ECCR"}};

static const char *const k_page_names[OPCOM_TOOL_PAGES] = {
    "Debug", "Registers", "Scratch", "Int read", "Int write", "Memory", "Code", "IOX", "Boot", "Files", "Console", "Log"};

/* The Registers page shows P X T A D L S B (the design, all3.py); the engine keeps
   S D P B L A T X (opcom.h). */
static const int k_reg_order[OPCOM_REGS] = {2, 7, 6, 5, 1, 4, 0, 3};

static void on_done(void *ctx, const Opcom *opcom, const OpcomCommand *command, bool ok,
                    uint16_t value);
static void on_raw(void *ctx, const uint8_t *data, size_t length, bool received);
static void on_line(void *ctx, const char *line);
static void fast_checked(OpcomTool *tool, const Opcom *opcom);

static const char k_no_answer[] = "no answer";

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

static void on_raw_char(char *line, uint8_t b)
{
    const size_t length = strlen(line);

    line[length] = (char)b;
    line[length + 1u] = '\0';
}

/* The one buffer for a file: bytes read or written, and the words parsed from them in place
   (opcom_file.c). A union, so it is aligned for the words. */
static union
{
    uint8_t bytes[OPCOM_TOOL_FILE_MAX];
    uint16_t words[OPCOM_TOOL_FILE_MAX / 2u];
} s_file;

uint8_t *opcom_tool_buffer(size_t *cap)
{
    if (cap != NULL)
    {
        *cap = sizeof s_file.bytes;
    }
    return s_file.bytes;
}

int opcom_tool_boot_presets(void)
{
    return BOOT_PRESETS;
}

int opcom_tool_boot_preset(int index, const char **name)
{
    if ((index < 0) || (index >= BOOT_PRESETS))
    {
        return -1;
    }
    if (name != NULL)
    {
        *name = k_boot[index].name;
    }
    return (int)k_boot[index].value;
}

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
        /* the loader answers only W R G P (spec): memory is read and written with R and W,
           files are loaded and saved with them, Run from on the Debug page is a GO; the log is
           the tool's own */
        return (page == OPCOM_TOOL_DEBUG) || (page == OPCOM_TOOL_MEMORY) || (page == OPCOM_TOOL_CODE) ||
               (page == OPCOM_TOOL_FILES) || (page == OPCOM_TOOL_LOG);
    }
    return (unsigned)page < (unsigned)OPCOM_TOOL_PAGES;
}

/* ---- values ---------------------------------------------------------------------------- */

/* Every value unknown: after a start (spec "The machine states"). */
static void forget_all(OpcomTool *tool)
{
    memset(tool->regs_known, 0, sizeof tool->regs_known);
    memset(tool->internal_known, 0, sizeof tool->internal_known);
    memset(tool->int_write_known, 0, sizeof tool->int_write_known);
    memset(tool->mem_known, 0, sizeof tool->mem_known);
    tool->iox_known = false;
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
    return tool->internal_known[STS_CODE];
}

static int pil(const OpcomTool *tool)
{
    return opcom_tool_pil(tool->internal[STS_CODE]);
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

/* Read one examine code with "I<code>/". */
static int queue_internal(OpcomTool *tool, int code, int tag)
{
    const OpcomCommand c = {.kind = OPCOM_READ_INTERNAL, .reg = code};

    return queue(tool, c, tag, code);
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

/* Levels of a register set of the engine (regs or scratch) into the tool's, known from now. */
static void take_levels(uint16_t to[][OPCOM_REGS], bool known[][OPCOM_REGS],
                        const uint16_t from[][OPCOM_REGS], int first, int count)
{
    for (int level = first; (level < (first + count)) && (level < OPCOM_LEVELS); level++)
    {
        memcpy(to[level], from[level], sizeof to[level]);
        for (int r = 0; r < OPCOM_REGS; r++)
        {
            known[level][r] = true;
        }
    }
}

/* Levels a register or scratch dump covers: level to last_level, or level alone (opcom.c). */
static int levels_of(const OpcomCommand *c)
{
    return (c->last_level > c->level) ? ((c->last_level - c->level) + 1) : 1;
}

static void take_regs(OpcomTool *tool, const Opcom *opcom, const OpcomCommand *c)
{
    take_levels(tool->regs, tool->regs_known, opcom->regs, c->level, levels_of(c));
}

/* Values one command brings: a dump its count, anything else one. */
static int values_of(const OpcomCommand *c)
{
    switch (c->kind)
    {
    case OPCOM_DUMP_REGS:
    case OPCOM_DUMP_SCRATCH:
        return OPCOM_REGS * levels_of(c);
    case OPCOM_DUMP_INTERNAL:
        return OPCOM_IRD_WORDS;
    case OPCOM_DUMP_MEMORY:
        return c->count;
    default:
        return 1;
    }
}

/* A read of the page starts: the bar waits for total values. */
static void read_begin(OpcomTool *tool, int total)
{
    tool->read_total = total;
    tool->read_done = 0;
}

/* Values come now: those of finished commands and those of a dump that is coming in. */
static int read_now(const OpcomTool *tool)
{
    const Opcom *const o = tool->opcom;
    int now = tool->read_done;

    if ((o != NULL) && o->busy)
    {
        const OpcomKind k = o->current.kind;

        /* the scratch dump too: without it the Scratch bar stayed at 0 % and then jumped */
        if ((k == OPCOM_DUMP_REGS) || (k == OPCOM_DUMP_SCRATCH) || (k == OPCOM_DUMP_INTERNAL) ||
            (k == OPCOM_DUMP_MEMORY))
        {
            now += values_of(&o->current) - ((o->dump_left > 0) ? o->dump_left : 0);
        }
    }
    if (tool->lop_whole && (tool->lop == LOP_READ))
    {
        now += tool->lop_shown; /* the words of the READ out that have come */
    }
    return (now < tool->read_total) ? now : tool->read_total;
}

/* After a step: the working registers of all 16 levels, STS and PVL (spec). */
static void after_step(OpcomTool *tool)
{
    memset(tool->regs_known, 0, sizeof tool->regs_known);
    tool->internal_known[STS_CODE] = false;
    tool->internal_known[PVL_CODE] = false;
    tool->around_known = false; /* P moved; the words are read again only by Space */
    read_begin(tool, (OPCOM_REGS * OPCOM_LEVELS) + 2);
    (void)queue_regs(tool, 0, OPCOM_LEVELS - 1, TAG_STEP_REGS); /* 0<17RD */
    /* STS is examine code 1 and PVL code 4 (ND-06.015.02 7.2.3.3.1) */
    (void)queue_internal(tool, STS_CODE, TAG_STEP_INTERNAL);
    (void)queue_internal(tool, PVL_CODE, TAG_STEP_INTERNAL);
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

static void on_internal(OpcomTool *tool, const Opcom *opcom, int tag, int code)
{
    tool->internal[code] = opcom->internal[code];
    tool->internal_known[code] = true;
    if (tag == TAG_DEBUG_STS)
    {
        debug_next(tool, tag);
    }
    else if (tag == TAG_STEP_INTERNAL)
    {
        tool->read[OPCOM_TOOL_DEBUG] = OPCOM_TOOL_READ_AFTER_STEP;
        if ((code == PVL_CODE) && sts_known(tool) && tool->regs_known[pil(tool)][2])
        {
            (void)snprintf(tool->detail, sizeof tool->detail, "stepped to %06o",
                           (unsigned)tool->regs[pil(tool)][2]);
        }
    }
    else
    {
        stamp(tool, OPCOM_TOOL_INT_READ);
    }
}

/* The values of an IRD that have come, in code order: all 16, or 15 when the machine prints
   only those (opcom.h OPCOM_IRD_WORDS_OLD) and the last stays as it was. */
static void take_ird(OpcomTool *tool, const Opcom *opcom)
{
    const int count = (opcom->reg_index < OPCOM_INTERNALS) ? opcom->reg_index : OPCOM_INTERNALS;

    for (int code = 0; code < count; code++)
    {
        tool->internal[code] = opcom->internal[code];
        tool->internal_known[code] = true;
    }
}

/* Words of a save have come (an OPCOM dump or a READ of the speed loader): they go into the
   BPUN being built. */
static void save_words(OpcomTool *tool, const uint16_t *words, int count)
{
    for (int i = 0; i < count; i++)
    {
        tool->job_at =
            opcom_file_put_word(s_file.bytes, sizeof s_file.bytes, tool->job_at, words[i]);
        tool->job_sum = (uint16_t)(tool->job_sum + words[i]);
    }
    tool->job_done += count;
}

/* size exemption: one case per tag */
static void on_done(void *ctx, const Opcom *opcom, const OpcomCommand *command, bool ok,
                    uint16_t value)
{
    OpcomTool *const tool = ctx;
    const int tag = command->tag & 0xFF;
    const int argument = command->tag >> 8u;

    if (tool->read_total > 0)
    {
        tool->read_done += values_of(command);
        if (!ok || (tool->read_done >= tool->read_total))
        {
            tool->read_total = 0; /* every value has come, or the read failed: the bar goes */
        }
    }
    if (!ok)
    {
        /* nothing came back (opcom.c, the watchdog): the CPU runs, or it is not the console line */
        if ((strncmp(opcom->last_error, "no response", 11u) == 0) && opcom->cpu_running)
        {
            /* the last known action was a start: whether the CPU runs or stopped is not known */
            (void)snprintf(tool->detail, sizeof tool->detail, "%s, CPU state unknown (started)",
                           k_no_answer);
        }
        else if (strncmp(opcom->last_error, "no response", 11u) == 0)
        {
            (void)snprintf(tool->detail, sizeof tool->detail, "%s", k_no_answer);
        }
        else
        {
            (void)snprintf(tool->detail, sizeof tool->detail, "failed: %s", opcom->last_error);
        }
        if ((tag == TAG_LOAD) || (tag == TAG_SAVE))
        {
            tool->job_cancel = true; /* a failed word ends the transfer */
        }
        if ((tag == TAG_FAST_CHECK) || (tag == TAG_FAST_WORD) || (tag == TAG_FAST_START))
        {
            tool->job = JOB_NONE; /* the fast load stops; the reason is on the top line */
        }
        return;
    }
    if (strncmp(tool->detail, k_no_answer, sizeof k_no_answer - 1u) == 0)
    {
        tool->detail[0] = '\0'; /* it answers again */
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
        /* a deposit register is not read back: what OPCOM shows on "I<code>/" is the examine
           register of that code (ND-06.015.02 7.2.3.3.2), so the page shows the value written */
        tool->int_write[argument] = value;
        tool->int_write_known[argument] = true;
        break;
    case TAG_IRD:
        take_ird(tool, opcom);
        stamp(tool, OPCOM_TOOL_INT_READ);
        break;
    case TAG_SCRATCH:
        take_levels(tool->scratch, tool->scratch_known, opcom->scratch, command->level,
                    levels_of(command));
        stamp(tool, OPCOM_TOOL_SCRATCH);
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
    case TAG_LOAD:
        tool->job_done++;
        break;
    case TAG_FAST_CHECK:
        fast_checked(tool, opcom);
        break;
    case TAG_FAST_WORD:
        tool->f1_done++;
        break;
    case TAG_FAST_START:
        /* "170000!" is out: the CPU runs the loader from now, so OPCOM does not answer, also
           when the PING that follows fails (Ronny, on the real ND-120, 20 December 2026) */
        tool->machine = OPCOM_TOOL_SPEED_LOADER;
        ndboot_rx_clear(&tool->rx);
        tool->fast_phase = FP_BANNER;
        tool->fast_ms = tool->now_ms;
        break;
    case TAG_SAVE:
        save_words(tool, opcom->dump, opcom->dump_count);
        break;
    case TAG_IOX:
        tool->iox_read = value;
        tool->iox_known = true;
        stamp(tool, OPCOM_TOOL_IOX);
        break;
    case TAG_NONE:
    default:
        break;
    }
}

/* ---- the console and the byte log ----------------------------------------------------- */

static char *con_line(OpcomTool *tool, int index)
{
    return tool->con[(tool->con_first + index) % OPCOM_TOOL_CON_LINES];
}

static void con_new_line(OpcomTool *tool)
{
    if (tool->con_count < OPCOM_TOOL_CON_LINES)
    {
        tool->con_count++;
    }
    else
    {
        tool->con_first = (tool->con_first + 1) % OPCOM_TOOL_CON_LINES;
    }
    con_line(tool, tool->con_count - 1)[0] = '\0';
}

/* A received byte on the Console page: printable text goes on the last line, CR or LF starts a
   new one; parity is stripped as the engine does (OpcomProtocol.cs:421). */
static void con_byte(OpcomTool *tool, uint8_t byte)
{
    const uint8_t b = (uint8_t)(byte & 0x7Fu);

    if (tool->con_count == 0)
    {
        con_new_line(tool);
    }
    char *const line = con_line(tool, tool->con_count - 1);
    const size_t length = strlen(line);

    if ((b == (uint8_t)'\r') || (b == (uint8_t)'\n'))
    {
        if (length > 0u)
        {
            con_new_line(tool);
        }
        return;
    }
    if ((b < 0x20u) || (b > 0x7Eu))
    {
        return;
    }
    if (length >= (OPCOM_TOOL_CON_LEN - 1u))
    {
        con_new_line(tool);
        on_raw_char(con_line(tool, tool->con_count - 1), b);
        return;
    }
    on_raw_char(line, b);
}

static void on_raw(void *ctx, const uint8_t *data, size_t length, bool received)
{
    OpcomTool *const tool = ctx;

    if (received)
    {
        tool->line_received += (uint32_t)length;
    }
    else
    {
        tool->line_sent += (uint32_t)length;
    }
    for (size_t i = 0u; i < length; i++)
    {
        const int at = (tool->raw_first + tool->raw_count) % OPCOM_TOOL_RAW_MAX;

        tool->raw[at] = (uint16_t)(data[i] | (received ? 0x100u : 0u));
        if (tool->raw_count < OPCOM_TOOL_RAW_MAX)
        {
            tool->raw_count++;
        }
        else
        {
            tool->raw_first = (tool->raw_first + 1) % OPCOM_TOOL_RAW_MAX;
        }
        if (received)
        {
            con_byte(tool, data[i]);
        }
    }
    if (received && ((tool->job == JOB_FAST) || (tool->job == JOB_STOP) || (tool->lreq != 0)))
    {
        ndboot_rx_feed(&tool->rx, data, length); /* the speed loader's answers */
    }
}

/* ---- loading and saving ------------------------------------------------------------- */

/* The Files page's line counts and last answer start again with a transfer. */
static void line_reset(OpcomTool *tool)
{
    tool->line_sent = 0u;
    tool->line_received = 0u;
    tool->loader_last[0] = '\0';
}

static void job_start(OpcomTool *tool, int job, int total)
{
    tool->job = job;
    tool->job_seen = job; /* a job that ends in the next tick is noted (opcom_tool_tick) */
    tool->job_cancel = false;
    tool->job_next = 0;
    tool->job_done = 0;
    tool->job_total = total;
    tool->job_start_ms = tool->now_ms;
    line_reset(tool);
}

/* The engine has nothing left of the transfer. */
static bool job_drained(const OpcomTool *tool)
{
    return !tool->opcom->busy && (tool->opcom->queue_count == 0);
}

/* The end of a save: the checksum, and the program is asked to write the file. */
static void save_end(OpcomTool *tool)
{
    tool->job_at =
        opcom_file_bpun_tail(s_file.bytes, sizeof s_file.bytes, tool->job_at, tool->job_sum);
    (void)snprintf(tool->save_name, sizeof tool->save_name, "%s", tool->save_as);
    tool->save_length = tool->job_at;
    tool->want = OPCOM_TOOL_SAVE;
    tool->file_ok = false; /* the buffer of the file now holds the save */
    tool->file_name[0] = '\0';
}

static void fast_tick(OpcomTool *tool);
static void loader_save_tick(OpcomTool *tool);

/* The end of a transfer: the file is saved, or the top line says how far it came; a failure
   already on the top line stays. */
static void job_end(OpcomTool *tool)
{
    if (((tool->job == JOB_SLOW) || (tool->job == JOB_SAVE)) && (tool->job_done > 0))
    {
        /* the job's own rate replaces the estimate for the next warning (SLOW_UP_US) */
        const uint64_t spent_ms = tool->now_ms - tool->job_start_ms;
        const uint64_t us = (spent_ms * 1000u) / (uint64_t)tool->job_done;
        const uint32_t rate = (us > 0xFFFFFFFFu) ? 0xFFFFFFFFu : (uint32_t)us;

        if (tool->job == JOB_SLOW)
        {
            tool->slow_up_us = rate;
        }
        else
        {
            tool->slow_down_us = rate;
        }
    }
    if (!tool->job_cancel && (tool->job_done >= tool->job_total))
    {
        if ((tool->job == JOB_SAVE) || (tool->job == JOB_LOADER_SAVE))
        {
            save_end(tool);
        }
        else
        {
            (void)snprintf(tool->detail, sizeof tool->detail, "loaded %d words", tool->job_done);
        }
    }
    else if (strncmp(tool->detail, "failed", 6u) != 0)
    {
        (void)snprintf(tool->detail, sizeof tool->detail, "cancelled at %d of %d words",
                       tool->job_done, tool->job_total);
    }
    else
    {
        /* the failure stays on the top line */
    }
    tool->job = JOB_NONE;
}

/* One pass of a running transfer: keep a few commands waiting, see if it is done. */
static void job_tick(OpcomTool *tool)
{
    if (tool->job == JOB_NONE)
    {
        return;
    }
    if ((tool->job == JOB_FAST) || (tool->job == JOB_STOP))
    {
        fast_tick(tool);
        return;
    }
    if (tool->job == JOB_LOADER_SAVE)
    {
        loader_save_tick(tool);
        return;
    }
    while (!tool->job_cancel && (tool->job_next < tool->job_total) &&
           (tool->opcom->queue_count < JOB_QUEUE))
    {
        const int left = tool->job_total - tool->job_next;
        OpcomCommand c = {.kind = OPCOM_WRITE_MEMORY};

        if (tool->job == JOB_SLOW)
        {
            c.address = (uint16_t)(tool->job_load + (unsigned)tool->job_next);
            c.value = tool->job_words[tool->job_next];
            tool->job_next += (queue(tool, c, TAG_LOAD, 0) == 0) ? 1 : left;
        }
        else
        {
            const int n = (left < SAVE_CHUNK) ? left : SAVE_CHUNK;

            c.kind = OPCOM_DUMP_MEMORY;
            c.address = (uint16_t)(tool->save_from + (unsigned)tool->job_next);
            c.count = n;
            tool->job_next += (queue(tool, c, TAG_SAVE, 0) == 0) ? n : left;
        }
    }
    if (job_drained(tool))
    {
        job_end(tool);
    }
}

/* The speed loader's words, parsed once from its BPUN image (ndboot_image.c). */
static union
{
    uint8_t bytes[NDBOOT_IMAGE_BYTES];
    uint16_t words[NDBOOT_IMAGE_BYTES / 2];
} s_loader;
static OpcomFile s_loader_file;

static bool loader_words(void)
{
    if (s_loader_file.count == 0u)
    {
        memcpy(s_loader.bytes, g_ndboot_image, sizeof s_loader.bytes);
        if (opcom_file_parse(s_loader.bytes, sizeof s_loader.bytes, &s_loader_file) != 0)
        {
            return false;
        }
    }
    return s_loader_file.count == NDBOOT_IMAGE_WORDS;
}

static void fast_fail(OpcomTool *tool, const char *why)
{
    (void)snprintf(tool->detail, sizeof tool->detail, "%s: %s",
                   (tool->after_start == THEN_UPLOAD) ? "fast load" : "speed loader", why);
    tool->job = JOB_NONE;
}

/* ---- the speed loader: one request at a time --------------------------------------------- */

/* What came for the request in flight (loader_answer). */
typedef enum
{
    ANSWER_WAIT,  /* nothing yet, and its time is not up */
    ANSWER_ACK,   /* ACK and the words the command answers with (PROTOCOL.md 5) */
    ANSWER_NAK,   /* NAK and lastok (PROTOCOL.md 5A.5) */
    ANSWER_BAD,   /* a reply that could not be read: a character outside the alphabet */
    ANSWER_SILENT /* no answer in its time */
} Answer;

/* The top line when a request to the loader gets no answer in its time; the machine state
   stays SPEED_LOADER: the tool does not know that the loader has gone (Ronny, 21 December
   2026). */
static const char k_loader_silent[] = "no answer from the speed loader";

/* Send a request to the loader. It is the one in flight (OpcomTool.lreq) until loader_answer
   gives its answer, and nothing else is sent until then: at 115200 on the ND-120 the loader
   lost frames sent while it was busy (Ronny's screenshot of 21 December 2026), and
   PROTOCOL.md 5 says the host must not send while a PING, READ or GO reply comes. What came
   before is dropped: the answer to this request can only come after it. The engine is idle
   while the loader runs, so the bytes go out raw. Returns 0, or -1 when it could not be sent. */
static int loader_send(OpcomTool *tool, char command, const uint16_t *words, int count)
{
    uint8_t frame[NDBOOT_FRAME_MAX];
    const size_t length = ndboot_frame(command, words, count, frame, sizeof frame);

    ndboot_rx_clear(&tool->rx);
    tool->lreq = 0;
    if ((length == 0u) || (opcom_send_raw(tool->opcom, frame, length) != 0))
    {
        return -1;
    }
    tool->lreq = command;
    tool->fast_ms = tool->now_ms;
    return 0;
}

/* The answer to the request in flight, if it has come, or its time is up. Any answer but WAIT
   ends the request (lreq 0). count gets the words of an ACK or NAK. */
static Answer loader_answer(OpcomTool *tool, uint16_t *w, int *count, uint32_t wait_ms)
{
    bool nak = false;
    const int got = (tool->lreq != 0)
                        ? ndboot_rx_reply(&tool->rx, tool->lreq, w, NDBOOT_REPLY_MAX, &nak)
                        : -1;

    *count = (got > 0) ? got : 0;
    if (tool->lreq == 0)
    {
        return ANSWER_WAIT; /* nothing in flight: the callers send first */
    }
    if (got > 0)
    {
        /* the letter and the first word: the block number of a WRITE, lastok of a NAK, the
           address of a READ or GO, the version of a PING (PROTOCOL.md 5) */
        (void)snprintf(tool->loader_last, sizeof tool->loader_last, "%s %c %06o",
                       nak ? "NAK" : "ACK", tool->lreq, (unsigned)w[0]);
        tool->lreq = 0;
        tool->fast_ms = tool->now_ms;
        return nak ? ANSWER_NAK : ANSWER_ACK;
    }
    if (got == -2)
    {
        tool->lreq = 0;
        return ANSWER_BAD;
    }
    if ((tool->now_ms - tool->fast_ms) >= wait_ms)
    {
        tool->lreq = 0;
        return ANSWER_SILENT;
    }
    return ANSWER_WAIT;
}

/* The time a READ of count words may take: REPLY_MS and 10 ms a word. A word is 3 characters,
   3.1 ms at 9600 baud 7E1 (PROTOCOL.md 8.1: 10 bits a character), so this is more than three
   times the line time. */
static uint32_t read_wait_ms(int count)
{
    return REPLY_MS + ((uint32_t)count * 10u);
}

/* A READ answer is right: its echo of address and count, all its words, and its CRC
   (PROTOCOL.md 5A.3: the CRC of addr, n, data and crc is 0). */
static bool read_ok(const uint16_t *w, int got, uint16_t address, int count)
{
    return (got == (count + 3)) && (w[0] == address) && ((int)w[1] == count) &&
           (ndboot_crc16(w, got) == 0u);
}

/* A fast load or stop whose request got no answer: it ends, the state stays SPEED_LOADER. */
static void fast_silent(OpcomTool *tool)
{
    (void)snprintf(tool->detail, sizeof tool->detail, "%s", k_loader_silent);
    tool->job = JOB_NONE;
}

static void fast_phase(OpcomTool *tool, int phase)
{
    tool->fast_phase = phase;
    tool->fast_ms = tool->now_ms;
}

static void send_ping(OpcomTool *tool)
{
    fast_phase(tool, FP_PING);
    if (loader_send(tool, 'P', NULL, 0) != 0)
    {
        fast_fail(tool, "the frame could not be sent");
    }
}

/* The fingerprint through OPCOM: the first words at 170000 (fast_checked). */
static void fast_check(OpcomTool *tool)
{
    const OpcomCommand check = {
        .kind = OPCOM_DUMP_MEMORY, .address = NDBOOT_IMAGE_LOAD, .count = FINGERPRINT};

    fast_phase(tool, FP_CHECK);
    if (queue(tool, check, TAG_FAST_CHECK, 0) != 0)
    {
        tool->job = JOB_NONE;
    }
}

/* Start the speed loader, and then do what `then` says (THEN_): [ start ] on the Files page,
   an upload or download while it runs, or Yes to "Start the speed loader first?". Step 1 is
   skipped when the loader runs. When the tool thinks the CPU is stopped, a PING goes first:
   the loader may run although the tool does not know it, and a dump through OPCOM then failed
   with no response (Ronny, on the real ND-120, 20 December 2026). Only when the PING gets no
   answer is the fingerprint dumped. What OPCOM does with the bytes of a PING frame is
   unverified on a real machine. */
static void loader_start(OpcomTool *tool, int then)
{
    tool->after_start = then;
    if (!loader_words())
    {
        (void)snprintf(tool->detail, sizeof tool->detail, "speed loader: its image is bad");
        return;
    }
    job_start(tool, JOB_FAST, (then == THEN_UPLOAD) ? (int)tool->file.count : 0);
    tool->f1_done = 0;
    tool->f1_total = NDBOOT_IMAGE_WORDS;
    tool->f1_skipped = false;
    tool->f2_done = 0;
    tool->f2_blocks = (then == THEN_UPLOAD)
                          ? (((int)tool->file.count + NDBOOT_BLOCK - 1) / NDBOOT_BLOCK)
                          : 0;
    tool->f2_acked = 0;
    tool->f2_sent = 0;
    tool->f2_silent = 0;
    tool->f3_done = 0;
    tool->f1_skipped = true; /* until the PING of the probe is found silent */
    send_ping(tool);
    if (tool->machine != OPCOM_TOOL_SPEED_LOADER)
    {
        tool->fast_phase = FP_PROBE;
    }
}

/* The first words at 170000 are those of the loader: it is still there, only start it
   (OpcomDebugWindow.axaml.cs EnsureMonitorAsync, the fingerprint). */
static void fast_checked(OpcomTool *tool, const Opcom *opcom)
{
    int same = 0;

    for (int i = 0; (i < opcom->dump_count) && (i < FINGERPRINT); i++)
    {
        same += (opcom->dump[i] == s_loader.words[i]) ? 1 : 0;
    }
    tool->f1_skipped = (same == FINGERPRINT);
    fast_phase(tool, tool->f1_skipped ? FP_START : FP_DEPOSIT);
}

static void save_begin(OpcomTool *tool);

/* The PING answer: version 1 only (NdBootVersions). Then what the start was for: an upload,
   whose file must not lie over the loader (window.cs DoUploadBpunBinary), a download, or
   nothing more. */
static void fast_pinged(OpcomTool *tool, const uint16_t *w)
{
    const unsigned load = tool->file.load;
    const unsigned end = load + tool->file.count;

    tool->machine = OPCOM_TOOL_SPEED_LOADER;
    tool->loader_version = w[0];
    tool->loader_base = w[1];
    tool->loader_top = w[2];
    (void)snprintf(tool->detail, sizeof tool->detail, "running at %06o", (unsigned)w[1]);
    if (w[0] != 1u)
    {
        fast_fail(tool, "the loader speaks another version");
        return;
    }
    if (tool->after_start == THEN_DOWNLOAD)
    {
        tool->job = JOB_NONE;
        save_begin(tool); /* the machine state is the loader's now: read with READ */
        return;
    }
    if (tool->after_start != THEN_UPLOAD)
    {
        tool->job = JOB_NONE;
        (void)snprintf(tool->detail, sizeof tool->detail, "speed loader running at %06o",
                       (unsigned)w[1]);
        return;
    }
    if ((load < w[2]) && (end > w[1]))
    {
        fast_fail(tool, "the file lies over the loader");
        return;
    }
    ndboot_rx_clear(&tool->rx);
    fast_phase(tool, FP_SEND);
}

/* Send block f2_acked + 1 (blocks count from 1, NdBootProtocol.cs SendImageAsync). */
static void send_block(OpcomTool *tool)
{
    uint16_t payload[NDBOOT_BLOCK + 3];
    const int count = (int)tool->file.count;
    const int block = tool->f2_acked + 1;
    const int off = (block - 1) * NDBOOT_BLOCK;
    const int n = ((count - off) < NDBOOT_BLOCK) ? (count - off) : NDBOOT_BLOCK;

    payload[0] = (uint16_t)block;
    payload[1] = (uint16_t)(tool->file.load + (unsigned)off);
    payload[2] = (uint16_t)n;
    memcpy(&payload[3], &s_file.words[off], (size_t)n * sizeof payload[0]);
    if (loader_send(tool, 'W', payload, n + 3) != 0)
    {
        fast_fail(tool, "the frame could not be sent");
        return;
    }
    tool->f2_sent++;
}

/* Step 2: the WRITE blocks one at a time, each sent when the one before is taken (loader_send).
   An ACK with the block's number takes it. A NAK, an answer that cannot be read, an ACK of
   another block or no answer sends the same block again: the loader writes a block where its
   address says, so a block written twice does no harm (PROTOCOL.md 7.2). SILENT_MAX of those
   in a row end the load. */
static void fast_send(OpcomTool *tool)
{
    uint16_t w[NDBOOT_REPLY_MAX];
    int got = 0;
    const int count = (int)tool->file.count;

    if (tool->lreq == 0)
    {
        send_block(tool);
        return;
    }
    const Answer answer = loader_answer(tool, w, &got, REPLY_MS);

    if (answer == ANSWER_WAIT)
    {
        return;
    }
    if ((answer == ANSWER_ACK) && ((int)w[0] == (tool->f2_acked + 1)))
    {
        tool->f2_acked++;
        tool->f2_silent = 0;
    }
    else
    {
        tool->f2_silent++;
        if ((tool->f2_silent >= SILENT_MAX) && (answer == ANSWER_SILENT))
        {
            fast_silent(tool);
            return;
        }
        if (tool->f2_silent >= SILENT_MAX)
        {
            fast_fail(tool, "the loader did not take a block");
            return;
        }
    }
    tool->f2_done =
        ((tool->f2_acked * NDBOOT_BLOCK) < count) ? (tool->f2_acked * NDBOOT_BLOCK) : count;
    if (tool->f2_acked >= tool->f2_blocks)
    {
        fast_phase(tool, FP_READ);
        return;
    }
    send_block(tool);
}

/* Step 3: READ each block back; the echo, the CRC and every word must be right
   (NdBootProtocol.cs ReadAsync). The step is the spec's; RetroTerm's window does not do it. */
static void fast_read(OpcomTool *tool)
{
    uint16_t w[NDBOOT_REPLY_MAX];
    int got = 0;
    const int off = tool->f3_done;
    const int left = (int)tool->file.count - off;
    const int n = (left < NDBOOT_BLOCK) ? left : NDBOOT_BLOCK;
    const uint16_t address = (uint16_t)(tool->file.load + (unsigned)off);

    if (left <= 0)
    {
        tool->job = JOB_NONE;
        tool->ask = ASK_START;
        tool->ask_yes = false;
        (void)snprintf(tool->detail, sizeof tool->detail, "loaded %u words, read back ok",
                       (unsigned)tool->file.count);
        return;
    }
    if (tool->lreq == 0)
    {
        const uint16_t ask[2] = {address, (uint16_t)n};

        if (loader_send(tool, 'R', ask, 2) != 0)
        {
            fast_fail(tool, "the frame could not be sent");
        }
        return;
    }
    const Answer answer = loader_answer(tool, w, &got, read_wait_ms(n));

    if (answer == ANSWER_WAIT)
    {
        return;
    }
    if (answer == ANSWER_SILENT)
    {
        fast_silent(tool);
        return;
    }
    if ((answer != ANSWER_ACK) || !read_ok(w, got, address, n))
    {
        fast_fail(tool, "a read came back wrong");
        return;
    }
    for (int i = 0; i < n; i++)
    {
        if (w[2 + i] != s_file.words[off + i])
        {
            fast_fail(tool, "a word read back is not the one sent");
            return;
        }
    }
    tool->f3_done += n;
}

/* A download while the speed loader runs: READ blocks of up to NDBOOT_BLOCK words, one at a
   time (loader_send), each checked (read_ok) and added to the BPUN. A NAK or a wrong answer
   reads the same block again, SILENT_MAX times in a row at most; no answer ends it with "no
   answer from the speed loader". Del ends it once the READ out has its answer. */
static void loader_save_tick(OpcomTool *tool)
{
    uint16_t w[NDBOOT_REPLY_MAX];
    int got = 0;
    const int left = tool->job_total - tool->job_done;
    const int n = (left < NDBOOT_BLOCK) ? left : NDBOOT_BLOCK;
    const uint16_t address = (uint16_t)(tool->save_from + (unsigned)tool->job_done);

    if (tool->lreq != 0)
    {
        const Answer answer = loader_answer(tool, w, &got, read_wait_ms(n));

        if (answer == ANSWER_WAIT)
        {
            return;
        }
        if (answer == ANSWER_SILENT)
        {
            (void)snprintf(tool->detail, sizeof tool->detail, "%s", k_loader_silent);
            tool->job = JOB_NONE;
            return;
        }
        if ((answer == ANSWER_ACK) && read_ok(w, got, address, n))
        {
            save_words(tool, &w[2], n);
            tool->f2_silent = 0;
        }
        else if (++tool->f2_silent >= SILENT_MAX)
        {
            (void)snprintf(tool->detail, sizeof tool->detail,
                           "failed: the speed loader did not take a read");
            tool->job = JOB_NONE;
            return;
        }
        else
        {
            /* the same block is read again below */
        }
    }
    if (tool->job_cancel || (tool->job_done >= tool->job_total))
    {
        job_end(tool);
        return;
    }
    const int next = tool->job_total - tool->job_done;
    const uint16_t ask[2] = {(uint16_t)(tool->save_from + (unsigned)tool->job_done),
                             (uint16_t)((next < NDBOOT_BLOCK) ? next : NDBOOT_BLOCK)};

    if (loader_send(tool, 'R', ask, 2) != 0)
    {
        (void)snprintf(tool->detail, sizeof tool->detail, "failed: the frame could not be sent");
        tool->job = JOB_NONE;
    }
}

/* The stop's last answer: OPCOM is back (spec "The machine states"; unverified on a real
   ND-100). */
static void stopped(OpcomTool *tool)
{
    tool->job = JOB_NONE;
    tool->machine = OPCOM_TOOL_STOPPED;
    opcom_cpu_stopped(tool->opcom);
    forget_all(tool);
    (void)snprintf(tool->detail, sizeof tool->detail, "speed loader stopped");
    if (tool->leave_after_stop)
    {
        tool->want = OPCOM_TOOL_LEAVE;
    }
}

static void stop_tick(OpcomTool *tool)
{
    uint16_t w[NDBOOT_REPLY_MAX];
    int got = 0;
    const uint16_t go[1] = {STOP_ADDRESS};
    const Answer answer = loader_answer(tool, w, &got, REPLY_MS);

    if (answer == ANSWER_WAIT)
    {
        return;
    }
    if (answer != ANSWER_ACK)
    {
        (void)snprintf(tool->detail, sizeof tool->detail, "%s",
                       (answer == ANSWER_SILENT) ? k_loader_silent
                                                 : "the speed loader did not take the stop");
        tool->job = JOB_NONE;
        tool->want = tool->leave_after_stop ? OPCOM_TOOL_LEAVE : OPCOM_TOOL_STAY;
        return;
    }
    if (tool->fast_phase == SP_WRITE)
    {
        fast_phase(tool, SP_GO);
        if (loader_send(tool, 'G', go, 1) != 0)
        {
            fast_fail(tool, "the frame could not be sent");
        }
        return;
    }
    stopped(tool);
}

/* size exemption: one case per phase */
static void fast_tick(OpcomTool *tool)
{
    uint16_t w[NDBOOT_REPLY_MAX];
    int got = 0;
    const OpcomCommand start = {.kind = OPCOM_START, .address = NDBOOT_IMAGE_LOAD};

    if ((tool->job == JOB_FAST) && tool->job_cancel)
    {
        /* Del ends it at once: in a silent phase nothing would ever drain the engine. The
           machine state stays as it is (Ronny, 20 December 2026). */
        opcom_reset(tool->opcom);
        tool->lreq = 0;
        fast_fail(tool, "cancelled");
        return;
    }
    switch (tool->fast_phase)
    {
    case FP_DEPOSIT:
        /* job_next: the next word of the loader given to the engine */
        while (!tool->job_cancel && (tool->job_next < tool->f1_total) &&
               (tool->opcom->queue_count < JOB_QUEUE))
        {
            const int at = tool->job_next;
            const OpcomCommand c = {.kind = OPCOM_WRITE_MEMORY,
                                    .address = (uint16_t)(NDBOOT_IMAGE_LOAD + (unsigned)at),
                                    .value = s_loader.words[at]};

            if (queue(tool, c, TAG_FAST_WORD, 0) != 0)
            {
                break;
            }
            tool->job_next++;
        }
        if ((tool->f1_done >= tool->f1_total) && job_drained(tool))
        {
            fast_phase(tool, FP_START);
        }
        break;
    case FP_START:
        if (job_drained(tool) && (queue(tool, start, TAG_FAST_START, 0) == 0))
        {
            fast_phase(tool, FP_CHECK); /* waits for TAG_FAST_START */
        }
        break;
    case FP_BANNER:
        if (ndboot_rx_text(&tool->rx, "enabled!") || ((tool->now_ms - tool->fast_ms) >= BANNER_MS))
        {
            send_ping(tool);
        }
        break;
    case FP_PROBE:
    {
        const Answer answer = loader_answer(tool, w, &got, PING_MS);

        if (answer == ANSWER_ACK)
        {
            fast_pinged(tool, w);
        }
        else if (answer != ANSWER_WAIT)
        {
            tool->f1_skipped = false; /* no loader runs: OPCOM answers, step 1 as before */
            ndboot_rx_clear(&tool->rx);
            fast_check(tool);
        }
        else
        {
            /* waiting */
        }
        break;
    }
    case FP_PING:
    {
        const Answer answer = loader_answer(tool, w, &got, PING_MS);

        if (answer == ANSWER_ACK)
        {
            fast_pinged(tool, w);
        }
        else if (answer != ANSWER_WAIT)
        {
            /* the loader was started, so the state stays SPEED_LOADER: OPCOM does not answer
               now; S on the Files page stops it, load stays possible */
            tool->machine = OPCOM_TOOL_SPEED_LOADER;
            fast_fail(tool, "");
            (void)snprintf(tool->detail, sizeof tool->detail,
                           "speed loader started, no answer to PING");
        }
        else
        {
            /* waiting */
        }
        break;
    }
    case FP_SEND:
        fast_send(tool);
        break;
    case FP_READ:
        fast_read(tool);
        break;
    case FP_GO:
    {
        const Answer answer = loader_answer(tool, w, &got, REPLY_MS);

        if (answer == ANSWER_SILENT)
        {
            fast_silent(tool);
        }
        else if ((answer == ANSWER_NAK) || (answer == ANSWER_BAD))
        {
            fast_fail(tool, "the loader did not take GO");
        }
        else if (answer == ANSWER_ACK)
        {
            /* the program runs: every value unknown, the screen cleared, the tool closes */
            tool->job = JOB_NONE;
            tool->machine = OPCOM_TOOL_STOPPED;
            forget_all(tool);
            tool->want = OPCOM_TOOL_LEAVE_CLEAR;
        }
        else
        {
            /* waiting */
        }
        break;
    }
    case SP_WRITE:
    case SP_GO:
        stop_tick(tool);
        break;
    case FP_CHECK:
    default:
        break; /* an OPCOM command is out; on_done moves on */
    }
}

/* S on the Files page, or F12, in the speed loader state: WAIT written at 171100 and jumped to;
   with the interrupt system off WAIT stops the CPU and OPCOM answers again (spec; nd100x
   src/cpu/cpu_instr.c do_wait; unverified on a real ND-100). The block number 1: the loader
   only echoes it and keeps it as lastok (PROTOCOL.md 5A.2), so any number from 1 does. */
static void stop_loader(OpcomTool *tool, bool then_leave)
{
    const uint16_t payload[4] = {1u, STOP_ADDRESS, 1u, WAIT_WORD};

    tool->leave_after_stop = then_leave;
    if (tool->lop != LOP_NONE)
    {
        tool->stop_wanted = true; /* one request at a time: the stop goes when this one ends */
        return;
    }
    tool->job = JOB_STOP;
    tool->job_seen = JOB_STOP;
    tool->job_cancel = false;
    tool->after_start = THEN_NOTHING;
    line_reset(tool);
    tool->leave_after_stop = then_leave;
    fast_phase(tool, SP_WRITE);
    if (loader_send(tool, 'W', payload, 4) != 0)
    {
        fast_fail(tool, "the frame could not be sent");
    }
}

/* The answer to "Start at <entry>?": Yes sends GO and the tool closes when it is taken;
   Cancel stays in the tool with the speed loader running (spec). */
static void start_loaded(OpcomTool *tool, bool yes)
{
    const uint16_t entry[1] = {tool->file.entry};

    if (!yes)
    {
        (void)snprintf(tool->detail, sizeof tool->detail, "loaded, not started");
        return;
    }
    tool->job = JOB_FAST;
    tool->job_seen = JOB_FAST;
    tool->job_cancel = false;
    fast_phase(tool, FP_GO);
    if (loader_send(tool, 'G', entry, 1) != 0)
    {
        fast_fail(tool, "the frame could not be sent");
    }
}

/* ---- pages through the speed loader ------------------------------------------------------ */

/* While the speed loader runs OPCOM does not answer, so the Memory and Code pages read with
   READ and write with WRITE, and Run from on the Debug page is a GO (Ronny, 21 December 2026).
   One request at a time (loader_send); a page request waits while a load or another request
   runs. */

/* The words of the page a request is for. */
typedef struct
{
    uint16_t base;
    uint16_t *words;
    bool *known;
    int size;
} Window;

static Window lop_window(OpcomTool *tool)
{
    if (tool->lop_page == OPCOM_TOOL_CODE)
    {
        return (Window){tool->code_base, tool->code, tool->code_known, OPCOM_TOOL_CODE_WORDS};
    }
    return (Window){tool->mem_base, tool->mem, tool->mem_known, OPCOM_TOOL_MEM_WORDS};
}

/* The loader takes a request from a page now: no load or stop runs and nothing is in flight. */
static bool loader_free(OpcomTool *tool)
{
    if ((tool->job == JOB_NONE) && (tool->lreq == 0) && (tool->lop == LOP_NONE))
    {
        return true;
    }
    (void)snprintf(tool->detail, sizeof tool->detail, "the speed loader is busy");
    return false;
}

static void lop_end(OpcomTool *tool)
{
    tool->lop = LOP_NONE;
    if (tool->lop_whole)
    {
        tool->read_total = 0; /* the bar goes */
        tool->lop_whole = false;
    }
    if (tool->stop_wanted)
    {
        tool->stop_wanted = false;
        stop_loader(tool, tool->leave_after_stop);
    }
}

/* The request failed: why on the top line. Words of a READ shown before its CRC was checked are
   unknown again. */
static void lop_fail(OpcomTool *tool, const char *why)
{
    if (tool->lop == LOP_READ)
    {
        const Window win = lop_window(tool);

        for (int i = 0; i < tool->lop_shown; i++)
        {
            const int at = (int)(uint16_t)((unsigned)tool->lop_address + (unsigned)i - win.base);

            if (at < win.size)
            {
                win.known[at] = false;
            }
        }
    }
    (void)snprintf(tool->detail, sizeof tool->detail, "%s", why);
    lop_end(tool);
}

/* Send the request of tool->lop, the first time or again. */
static void lop_send(OpcomTool *tool)
{
    int sent = -1;

    if (tool->lop == LOP_READ)
    {
        const int n = (tool->lop_left < NDBOOT_BLOCK) ? tool->lop_left : NDBOOT_BLOCK;
        const uint16_t ask[2] = {tool->lop_address, (uint16_t)n};

        tool->lop_asked = n;
        tool->lop_shown = 0;
        sent = loader_send(tool, 'R', ask, 2);
    }
    else if (tool->lop == LOP_WRITE)
    {
        const uint16_t payload[4] = {tool->lop_seq, tool->lop_address, 1u, tool->lop_value};

        sent = loader_send(tool, 'W', payload, 4);
    }
    else
    {
        const uint16_t go[1] = {tool->lop_address};

        sent = loader_send(tool, 'G', go, 1);
    }
    if (sent != 0)
    {
        lop_fail(tool, "the frame could not be sent");
    }
}

/* Read count words from address for page with READ frames; whole: Space, the whole page. */
static void loader_read(OpcomTool *tool, OpcomToolPage page, uint16_t address, int count,
                        bool whole)
{
    if (!loader_free(tool))
    {
        return;
    }
    tool->lop = LOP_READ;
    tool->lop_page = page;
    tool->lop_address = address;
    tool->lop_left = count;
    tool->lop_whole = whole;
    tool->lop_tries = 0;
    if (whole)
    {
        read_begin(tool, count);
    }
    lop_send(tool);
}

/* Write one word with WRITE, then read it back (spec: "Return writes and reads back"). Each
   write has the next number from 1; the loader only echoes it and keeps it as lastok
   (PROTOCOL.md 5A.2: seq 1..65535, 0 reserved). */
static void loader_write(OpcomTool *tool, OpcomToolPage page, uint16_t address, uint16_t value)
{
    if (!loader_free(tool))
    {
        return;
    }
    tool->loader_seq = (uint16_t)(tool->loader_seq + 1u);
    if (tool->loader_seq == 0u)
    {
        tool->loader_seq = 1u;
    }
    tool->lop = LOP_WRITE;
    tool->lop_page = page;
    tool->lop_address = address;
    tool->lop_value = value;
    tool->lop_seq = tool->loader_seq;
    tool->lop_whole = false;
    tool->lop_tries = 0;
    lop_send(tool);
}

/* Run from on the Debug page: GO to the address; when the loader takes it the program runs
   and the tool closes, as after a start through OPCOM (spec "The machine states"). */
static void loader_go(OpcomTool *tool, uint16_t address)
{
    if (!loader_free(tool))
    {
        return;
    }
    tool->lop = LOP_GO;
    tool->lop_page = OPCOM_TOOL_DEBUG;
    tool->lop_address = address;
    tool->lop_whole = false;
    tool->lop_tries = 0;
    lop_send(tool);
}

/* The words of the READ out that have come go on the page as they come, before the CRC is
   checked; lop_fail makes them unknown again if the answer turns out wrong. */
static void lop_show(OpcomTool *tool)
{
    uint16_t w[NDBOOT_REPLY_MAX];
    const int got = ndboot_rx_peek(&tool->rx, 'R', w, NDBOOT_REPLY_MAX);
    const int data = (got > 2) ? (got - 2) : 0; /* address and count first */
    const int have = (data < tool->lop_asked) ? data : tool->lop_asked;
    const Window win = lop_window(tool);

    for (int i = tool->lop_shown; i < have; i++)
    {
        take_word((uint16_t)(tool->lop_address + (unsigned)i), w[2 + i], win.base, win.words,
                  win.known, win.size);
    }
    if (have > tool->lop_shown)
    {
        tool->lop_shown = have;
    }
}

/* An ACK that is the right answer to the request: its words are taken and the next request
   goes. Returns false for an ACK that does not fit (it is sent again). */
static bool lop_took(OpcomTool *tool, const uint16_t *w, int got)
{
    if (tool->lop == LOP_WRITE)
    {
        if (w[0] != tool->lop_seq)
        {
            return false;
        }
        tool->lop = LOP_READ; /* the word is read back */
        tool->lop_left = 1;
        tool->lop_tries = 0;
        lop_send(tool);
        return true;
    }
    if (tool->lop == LOP_GO)
    {
        if (w[0] != tool->lop_address)
        {
            return false;
        }
        tool->lop = LOP_NONE;
        tool->machine = OPCOM_TOOL_STOPPED; /* the program runs; the tool closes */
        forget_all(tool);
        tool->want = OPCOM_TOOL_LEAVE;
        return true;
    }
    if (!read_ok(w, got, tool->lop_address, tool->lop_asked))
    {
        return false;
    }
    const Window win = lop_window(tool);

    for (int i = 0; i < tool->lop_asked; i++)
    {
        take_word((uint16_t)(tool->lop_address + (unsigned)i), w[2 + i], win.base, win.words,
                  win.known, win.size);
    }
    if (tool->lop_whole)
    {
        tool->read_done += tool->lop_asked;
    }
    tool->lop_address = (uint16_t)(tool->lop_address + (unsigned)tool->lop_asked);
    tool->lop_left -= tool->lop_asked;
    tool->lop_shown = 0;
    tool->lop_tries = 0;
    if (tool->lop_left > 0)
    {
        lop_send(tool);
        return true;
    }
    if (tool->lop_whole)
    {
        stamp(tool, tool->lop_page);
    }
    lop_end(tool);
    return true;
}

/* One pass of a page request: the words that came, then its answer. A NAK, an answer that
   cannot be read or one that does not fit sends the same frame again (PROTOCOL.md 5A.5: "for
   PING, READ and GO, simply repeat the frame"; a WRITE carries its address, so twice does no
   harm), SILENT_MAX times in a row at most. */
static void lop_tick(OpcomTool *tool)
{
    uint16_t w[NDBOOT_REPLY_MAX];
    int got = 0;

    if (tool->lop == LOP_NONE)
    {
        return;
    }
    if (tool->lop == LOP_READ)
    {
        lop_show(tool);
    }
    const uint32_t wait_ms = (tool->lop == LOP_READ) ? read_wait_ms(tool->lop_asked) : REPLY_MS;
    const Answer answer = loader_answer(tool, w, &got, wait_ms);

    if (answer == ANSWER_WAIT)
    {
        return;
    }
    if (answer == ANSWER_SILENT)
    {
        lop_fail(tool, k_loader_silent);
        return;
    }
    if ((answer == ANSWER_ACK) && lop_took(tool, w, got))
    {
        return;
    }
    tool->lop_tries++;
    if (tool->lop_tries >= SILENT_MAX)
    {
        lop_fail(tool, "the speed loader did not take it");
        return;
    }
    lop_send(tool);
}

/* The words of the download range From to To; 0 when To is below From. */
static int save_words_total(const OpcomTool *tool)
{
    const int total = (int)tool->save_to - (int)tool->save_from + 1;

    return (total > 0) ? total : 0;
}

/* How long `words` would take slow, in seconds: the rate a slow job of that kind measured last,
   else the estimate (SLOW_UP_US, SLOW_DOWN_US). */
static unsigned slow_seconds(const OpcomTool *tool, int words, bool upload)
{
    uint32_t us = upload ? tool->slow_up_us : tool->slow_down_us;

    if (us == 0u)
    {
        us = upload ? SLOW_UP_US : SLOW_DOWN_US;
    }
    return (unsigned)(((uint64_t)us * (uint64_t)words) / 1000000u);
}

/* The words a job of `upload` or download would move slow, when that is more than
   SLOW_WARN_WORDS and the speed loader does not run; else 0: no warning. */
static int slow_warn_words(const OpcomTool *tool, bool upload)
{
    const int words = upload ? (tool->file_ok ? (int)tool->file.count : 0)
                             : save_words_total(tool);

    if ((tool->machine == OPCOM_TOOL_SPEED_LOADER) || (words <= SLOW_WARN_WORDS))
    {
        return 0;
    }
    return words;
}

/* An upload slow, word by word through OPCOM; the CPU stays stopped (spec). */
static void upload_slow(OpcomTool *tool)
{
    memset(tool->mem_known, 0, sizeof tool->mem_known); /* memory changes */
    memset(tool->code_known, 0, sizeof tool->code_known);
    tool->around_known = false;
    tool->job_words = s_file.words;
    tool->job_load = tool->file.load;
    job_start(tool, JOB_SLOW, (int)tool->file.count);
}

/* Return on [ upload ]: through the speed loader while it runs, else slow through OPCOM; a slow
   upload of more than SLOW_WARN_WORDS asks first whether to start the loader (Ronny,
   21 December 2026). */
static void load_start(OpcomTool *tool)
{
    if (!loader_free(tool))
    {
        return; /* a page's request to the speed loader is out */
    }
    if (!tool->file_ok || (tool->file.count == 0u))
    {
        (void)snprintf(tool->detail, sizeof tool->detail, "upload: no file");
        return;
    }
    if (tool->machine == OPCOM_TOOL_SPEED_LOADER)
    {
        loader_start(tool, THEN_UPLOAD);
        return;
    }
    if (slow_warn_words(tool, true) > 0)
    {
        tool->after_start = THEN_UPLOAD;
        tool->ask = ASK_SLOW;
        tool->ask_yes = true;
        return;
    }
    upload_slow(tool);
}

/* The download starts: the BPUN head, then the words, read with READ while the speed loader
   runs (OPCOM does not answer then), else with dumps through OPCOM. save_start has checked the
   range and the name. */
static void save_begin(OpcomTool *tool)
{
    const int total = save_words_total(tool);

    tool->job_at = opcom_file_bpun_head(s_file.bytes, sizeof s_file.bytes, tool->save_from,
                                        (uint16_t)total, tool->save_from);
    tool->job_sum = 0u;
    tool->f2_silent = 0;
    job_start(tool, (tool->machine == OPCOM_TOOL_SPEED_LOADER) ? JOB_LOADER_SAVE : JOB_SAVE,
              total);
}

/* Return on [ download ]: memory from A to B as a BPUN file with entry A. Through the speed
   loader while it runs, else slow; a slow download of more than SLOW_WARN_WORDS asks first. The
   buffer is not touched before the download starts: it still holds the file to upload. */
static void save_start(OpcomTool *tool)
{
    uint8_t head[32];
    const int total = save_words_total(tool);

    if (!loader_free(tool))
    {
        return; /* a page's request to the speed loader is out */
    }
    if ((total < 1) || (tool->save_as[0] == '\0'))
    {
        (void)snprintf(tool->detail, sizeof tool->detail, "download: from, to and a name");
        return;
    }
    const size_t at = opcom_file_bpun_head(head, sizeof head, tool->save_from, (uint16_t)total,
                                           tool->save_from);

    if ((at == 0u) || ((at + ((size_t)total * 2u) + 4u) > sizeof s_file.bytes))
    {
        (void)snprintf(tool->detail, sizeof tool->detail,
                       "download: too many words for the buffer");
        return;
    }
    if (slow_warn_words(tool, false) > 0)
    {
        tool->after_start = THEN_DOWNLOAD;
        tool->ask = ASK_SLOW;
        tool->ask_yes = true;
        return;
    }
    save_begin(tool);
}

void opcom_tool_file(OpcomTool *tool, const char *name, long length)
{
    if (tool == NULL)
    {
        return;
    }
    (void)snprintf(tool->file_name, sizeof tool->file_name, "%s", (name != NULL) ? name : "");
    tool->file_ok =
        (length >= 0) && (opcom_file_parse(s_file.bytes, (size_t)length, &tool->file) == 0);
    if (!tool->file_ok)
    {
        memset(&tool->file, 0, sizeof tool->file);
        (void)snprintf(tool->detail, sizeof tool->detail, "%s",
                       (length < 0) ? "the file could not be read, or is too big"
                                    : "not a BPUN or a.out16 file");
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
    tool->detail[0] = '\0'; /* nothing is known before the machine has answered */
    opcom_set_done(opcom, on_done, tool);
    opcom_set_raw(opcom, on_raw, tool);
    opcom_set_line(opcom, on_line, tool);
}

/* A start was typed: the CPU runs, every value is unknown, and the tool leaves once the
   engine has sent the command (spec: "the command is sent, the tool closes"). */
static void start_cpu(OpcomTool *tool, OpcomKind kind, uint16_t address)
{
    const OpcomCommand c = {.kind = kind, .address = address, .value = address};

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

/* While a dump of a page runs, what has come so far goes on the page, so the page fills as the
   values come and not all at once at the end (Ronny, 20 December 2026): Registers and Scratch
   a level when its 8 values are in, Memory and Code word by word, Int read register by
   register. The engine keeps them in its results as they come (opcom.c dump_value); on_done
   takes the whole dump at the end as before. */
static void take_partial(OpcomTool *tool)
{
    const Opcom *const o = tool->opcom;
    const OpcomCommand *const c = &o->current;
    const int tag = c->tag & 0xFF;

    if (!o->busy || (o->done_ctx != tool))
    {
        return; /* no command, or not one of the tool's */
    }
    if ((c->kind == OPCOM_DUMP_REGS) &&
        ((tag == TAG_REGS) || (tag == TAG_STEP_REGS) || (tag == TAG_DEBUG_REGS)))
    {
        take_levels(tool->regs, tool->regs_known, o->regs, c->level, o->reg_index / OPCOM_REGS);
    }
    else if ((c->kind == OPCOM_DUMP_SCRATCH) && (tag == TAG_SCRATCH))
    {
        take_levels(tool->scratch, tool->scratch_known, o->scratch, c->level,
                    o->reg_index / OPCOM_REGS);
    }
    else if ((c->kind == OPCOM_DUMP_MEMORY) && (tag == TAG_MEM))
    {
        take_words(o, tool->mem_base, tool->mem, tool->mem_known, OPCOM_TOOL_MEM_WORDS);
    }
    else if ((c->kind == OPCOM_DUMP_MEMORY) && (tag == TAG_CODE))
    {
        take_words(o, tool->code_base, tool->code, tool->code_known, OPCOM_TOOL_CODE_WORDS);
    }
    else if ((c->kind == OPCOM_DUMP_INTERNAL) && (tag == TAG_IRD))
    {
        take_ird(tool, o);
    }
    else
    {
        /* the other commands bring their value at the end */
    }
}

OpcomToolAction opcom_tool_tick(OpcomTool *tool, uint64_t now_ms, const char *clock)
{
    if ((tool == NULL) || !tool->open)
    {
        return OPCOM_TOOL_STAY;
    }
    tool->now_ms = now_ms;
    if (clock != NULL)
    {
        (void)snprintf(tool->clock, sizeof tool->clock, "%s", clock);
    }
    take_partial(tool);
    job_tick(tool);
    lop_tick(tool);
    if ((tool->job_seen != JOB_NONE) && (tool->job == JOB_NONE))
    {
        /* a job ended since the last tick (here, or in on_done): how, on the Last row */
        (void)snprintf(tool->last_job, sizeof tool->last_job, "%s", tool->detail);
    }
    tool->job_seen = tool->job;
    if (tool->want != OPCOM_TOOL_STAY)
    {
        const OpcomToolAction want = tool->want;

        tool->want = OPCOM_TOOL_STAY;
        return want;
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

/* Write the chosen word and read it back (spec: "Return writes and reads back"); through the
   speed loader while it runs. */
static void write_word(OpcomTool *tool, uint16_t address, uint16_t value, int read_tag)
{
    const OpcomCommand w = {.kind = OPCOM_WRITE_MEMORY, .address = address, .value = value};
    const OpcomCommand r = {.kind = OPCOM_READ_MEMORY, .address = address};

    if (tool->machine == OPCOM_TOOL_SPEED_LOADER)
    {
        loader_write(tool, tool->page, address, value);
        return;
    }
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

/* Int write: "I<code>/" then the value (ND-06.015.02 7.2.3.3.2); nothing is read back. */
static void write_internal(OpcomTool *tool, uint16_t value)
{
    const int entry = tool->int_write_sel;
    const OpcomCommand w = {
        .kind = OPCOM_WRITE_INTERNAL, .reg = k_int_write[entry].code, .value = value};

    (void)queue(tool, w, TAG_TRR, entry);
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
    case OPCOM_TOOL_INT_WRITE:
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
    case OPCOM_TOOL_FILES:
        if (tool->file_sel == FILE_SAVE_FROM)
        {
            tool->save_from = value;
        }
        else
        {
            tool->save_to = value;
        }
        break;
    case OPCOM_TOOL_IOX:
        if (tool->iox_sel == 0)
        {
            tool->iox_device = value;
            tool->iox_known = false;
        }
        else
        {
            tool->iox_write = value;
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
/* The name of a save is typed straight into save_as: letters, digits and . - _ (names a FAT
   drive and a PC both take). Return and Esc end it. */
static void name_event(OpcomTool *tool, const KeyEvent *event)
{
    const size_t length = strlen(tool->save_as);
    const uint32_t c = event->codepoint;
    const bool fits = ((c >= 'A') && (c <= 'Z')) || ((c >= 'a') && (c <= 'z')) ||
                      ((c >= '0') && (c <= '9')) || (c == '.') || (c == '-') || (c == '_');

    if (event->kind == KEY_EVENT_TEXT)
    {
        if (fits && (length < (sizeof tool->save_as - 1u)))
        {
            tool->save_as[length] = (char)c;
            tool->save_as[length + 1u] = '\0';
        }
    }
    else if ((event->host == RT_HOST_RETURN) || (event->host == RT_HOST_ESCAPE))
    {
        tool->edit = EDIT_NONE;
    }
    else if ((event->host == RT_HOST_BACKSPACE) && (length > 0u))
    {
        tool->save_as[length - 1u] = '\0';
    }
    else
    {
        /* other keys do nothing on the name */
    }
}

static void edit_event(OpcomTool *tool, const KeyEvent *event)
{
    if (tool->edit == EDIT_NAME)
    {
        name_event(tool, event);
        return;
    }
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

/* Space: read the page again (spec: there is no automatic refresh). While the speed loader
   runs only Memory and Code can be read, with READ. */
static void refresh(OpcomTool *tool)
{
    if (tool->machine == OPCOM_TOOL_SPEED_LOADER)
    {
        if (tool->page == OPCOM_TOOL_MEMORY)
        {
            loader_read(tool, OPCOM_TOOL_MEMORY, tool->mem_base, OPCOM_TOOL_MEM_WORDS, true);
        }
        else if (tool->page == OPCOM_TOOL_CODE)
        {
            loader_read(tool, OPCOM_TOOL_CODE, tool->code_base, OPCOM_TOOL_CODE_WORDS, true);
        }
        else
        {
            /* nothing else can be read through the loader */
        }
        return;
    }
    switch (tool->page)
    {
    case OPCOM_TOOL_DEBUG:
        /* STS gives the level, then its registers, then the words around its P */
        read_begin(tool, 2 + OPCOM_REGS + OPCOM_TOOL_AROUND);
        (void)queue_internal(tool, STS_CODE, TAG_DEBUG_STS);
        (void)queue_internal(tool, PVL_CODE, TAG_INTERNAL);
        break;
    case OPCOM_TOOL_REGISTERS:
        read_begin(tool, OPCOM_REGS * OPCOM_LEVELS);
        (void)queue_regs(tool, 0, OPCOM_LEVELS - 1, TAG_REGS);
        break;
    case OPCOM_TOOL_INT_READ:
        read_begin(tool, OPCOM_IRD_WORDS);
        (void)queue_kind(tool, OPCOM_DUMP_INTERNAL, TAG_IRD, 0);
        break;
    case OPCOM_TOOL_SCRATCH:
    {
        const OpcomCommand c = {
            .kind = OPCOM_DUMP_SCRATCH, .level = 0, .last_level = OPCOM_LEVELS - 1};

        read_begin(tool, OPCOM_REGS * OPCOM_LEVELS);
        (void)queue(tool, c, TAG_SCRATCH, 0);
    }
        break;
    case OPCOM_TOOL_MEMORY:
        read_begin(tool, OPCOM_TOOL_MEM_WORDS);
        (void)queue_dump(tool, tool->mem_base, OPCOM_TOOL_MEM_WORDS, TAG_MEM);
        break;
    case OPCOM_TOOL_CODE:
        read_begin(tool, OPCOM_TOOL_CODE_WORDS);
        (void)queue_dump(tool, tool->code_base, OPCOM_TOOL_CODE_WORDS, TAG_CODE);
        break;
    case OPCOM_TOOL_BOOT:
        (void)queue_internal(tool, ALD_CODE, TAG_INTERNAL); /* "I12/" */
        break;
    default:
        break;
    }
}

/* Whether a page shows values of the machine that a read brings, with the time of the read on
   the top line. Int write is not read: it shows what was written. */
static bool page_has_reads(OpcomToolPage page)
{
    return (page <= OPCOM_TOOL_CODE) && (page != OPCOM_TOOL_INT_WRITE);
}

/* Whether Space reads something on the page; through the speed loader only memory. */
static bool can_read(const OpcomTool *tool)
{
    if (tool->machine == OPCOM_TOOL_SPEED_LOADER)
    {
        return (tool->page == OPCOM_TOOL_MEMORY) || (tool->page == OPCOM_TOOL_CODE);
    }
    return page_has_reads(tool->page) || (tool->page == OPCOM_TOOL_BOOT);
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
    else if (tool->page == OPCOM_TOOL_INT_READ)
    {
        if (tool->int_read_sel < SPARE_CODE) /* a spare: "Do not use" (7.2.3.3.1) */
        {
            (void)queue_internal(tool, tool->int_read_sel, TAG_INTERNAL);
        }
    }
    else if ((tool->page == OPCOM_TOOL_MEMORY) || (tool->page == OPCOM_TOOL_CODE))
    {
        const bool mem = tool->page == OPCOM_TOOL_MEMORY;
        const OpcomCommand r = {
            .kind = OPCOM_READ_MEMORY,
            .address = (uint16_t)(mem ? (tool->mem_base + (unsigned)tool->mem_sel)
                                      : (tool->code_base + (unsigned)tool->code_sel))};

        if (tool->machine == OPCOM_TOOL_SPEED_LOADER)
        {
            loader_read(tool, tool->page, r.address, 1, false); /* READ with count 1 */
            return;
        }
        (void)queue(tool, r, mem ? TAG_MEM_ONE : TAG_CODE_ONE, 0);
    }
    else
    {
        /* the other pages read with Space */
    }
}

static void debug_letter(OpcomTool *tool, uint32_t c)
{
    if (tool->machine == OPCOM_TOOL_SPEED_LOADER)
    {
        /* the loader can only GO: step, break, master clear and ESC need OPCOM */
        if (c == (uint32_t)'r')
        {
            loader_go(tool, tool->run_from);
        }
        return;
    }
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
    case OPCOM_TOOL_INT_WRITE:
    case OPCOM_TOOL_IOX:
        return true;
    default:
        return false;
    }
}

/* R reads the device with an IOX; W puts the word in OPR and runs the IOX, which takes its
   data from OPR (measured on an ND-120/CX, OpcomProtocol.cs:994-1005). The device address is
   used as typed: that an output needs the odd address is RetroTerm's note (cs:1001), not
   checked here. */
static void iox_letter(OpcomTool *tool, uint32_t c)
{
    const OpcomCommand iox = {.kind = OPCOM_IOX, .address = tool->iox_device};
    const OpcomCommand opr = {.kind = OPCOM_WRITE_OPR, .value = tool->iox_write};

    if (c == (uint32_t)'r')
    {
        (void)queue(tool, iox, TAG_IOX, 0);
    }
    else if ((c == (uint32_t)'w') && (queue(tool, opr, TAG_NONE, 0) == 0))
    {
        (void)queue(tool, iox, TAG_IOX, 0);
    }
    else
    {
        /* no other letter on the IOX page */
    }
}

static void start_loaded(OpcomTool *tool, bool yes);

/* Yes in the question box of the Boot page: the load is sent and the tool closes (spec). */
static void boot_now(OpcomTool *tool, bool macl_first)
{
    if (macl_first && (queue_kind(tool, OPCOM_MACL, TAG_NONE, 0) != 0))
    {
        return;
    }
    start_cpu(tool, OPCOM_BOOT, k_boot[tool->boot_preset].value);
}

/* The keys of the question box: Left and Right pick Yes or Cancel, Return does it, Esc is
   Cancel. */
static void ask_event(OpcomTool *tool, const KeyEvent *event)
{
    if (event->kind != KEY_EVENT_KEY)
    {
        return;
    }
    if ((event->host == RT_HOST_LEFT) || (event->host == RT_HOST_RIGHT))
    {
        tool->ask_yes = !tool->ask_yes;
    }
    else if (event->host == RT_HOST_ESCAPE)
    {
        tool->ask = ASK_NONE;
    }
    else if (event->host == RT_HOST_RETURN)
    {
        const int asked = tool->ask;

        tool->ask = ASK_NONE;
        if (tool->ask_yes && ((asked == ASK_BOOT) || (asked == ASK_MACL_BOOT)))
        {
            boot_now(tool, asked == ASK_MACL_BOOT);
        }
        else if (asked == ASK_START)
        {
            start_loaded(tool, tool->ask_yes);
        }
        else if ((asked == ASK_SLOW) && tool->ask_yes)
        {
            loader_start(tool, tool->after_start); /* then the upload or download, fast */
        }
        else if ((asked == ASK_SLOW) && (tool->after_start == THEN_UPLOAD))
        {
            upload_slow(tool); /* Cancel: on slow */
        }
        else if (asked == ASK_SLOW)
        {
            save_begin(tool);
        }
        else
        {
            /* Cancel, or OK of the warning */
        }
    }
    else
    {
        /* other keys do nothing in the box */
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
    else if (tool->page == OPCOM_TOOL_DEBUG)
    {
        debug_letter(tool, c);
    }
    else if (tool->page == OPCOM_TOOL_IOX)
    {
        iox_letter(tool, c);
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
    case OPCOM_TOOL_SCRATCH:
        tool->scratch_level = clamp(tool->scratch_level + dy, 0, OPCOM_LEVELS - 1);
        tool->scratch_col = clamp(tool->scratch_col + dx, 0, OPCOM_REGS - 1);
        break;
    case OPCOM_TOOL_INT_READ:
        /* INT_PER_ROW to a row, as drawn */
        tool->int_read_sel =
            clamp(tool->int_read_sel + dx + (INT_PER_ROW * dy), 0, OPCOM_INTERNALS - 1);
        break;
    case OPCOM_TOOL_INT_WRITE:
        tool->int_write_sel =
            clamp(tool->int_write_sel + dx + (INT_PER_ROW * dy), 0, OPCOM_TOOL_INT_WRITES - 1);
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
    case OPCOM_TOOL_IOX:
        tool->iox_sel = clamp(tool->iox_sel + dy, 0, 1);
        break;
    case OPCOM_TOOL_BOOT:
        tool->boot_preset = (tool->boot_preset + dx + BOOT_PRESETS) % BOOT_PRESETS;
        tool->boot_button = clamp(tool->boot_button + dy, 0, 1);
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

/* The Console page: what is typed goes on the line, Return sends it with CR (an OPCOM command
   line ends with CR, OpcomProtocol.cs:649), Up and Down bring back earlier lines. Esc and Left
   are left to the caller (back to the list). */
static bool console_event(OpcomTool *tool, const KeyEvent *event)
{
    const size_t length = strlen(tool->typed);

    if (event->kind == KEY_EVENT_TEXT)
    {
        if ((event->codepoint >= 0x20u) && (event->codepoint < 0x7Fu) &&
            (length < (sizeof tool->typed - 2u)))
        {
            tool->typed[length] = (char)event->codepoint;
            tool->typed[length + 1u] = '\0';
        }
        return true;
    }
    switch (event->host)
    {
    case RT_HOST_F1 + 1: /* F2 */
        tool->con_hex = !tool->con_hex;
        return true;
    case RT_HOST_BACKSPACE:
        if (length > 0u)
        {
            tool->typed[length - 1u] = '\0';
        }
        return true;
    case RT_HOST_RETURN:
    {
        OpcomCommand c = {.kind = OPCOM_RAW};

        (void)snprintf(c.text, sizeof c.text, "%s\r", tool->typed);
        if ((length > 0u) && (queue(tool, c, TAG_NONE, 0) == 0))
        {
            memmove(&tool->history[1], &tool->history[0],
                    sizeof tool->history - sizeof tool->history[0]);
            (void)snprintf(tool->history[0], sizeof tool->history[0], "%s", tool->typed);
            tool->history_count += (tool->history_count < OPCOM_TOOL_HISTORY) ? 1 : 0;
        }
        tool->typed[0] = '\0';
        tool->history_at = 0;
        return true;
    }
    case RT_HOST_UP:
    case RT_HOST_DOWN:
        tool->history_at = clamp(tool->history_at + ((event->host == RT_HOST_UP) ? 1 : -1), 0,
                                 tool->history_count);
        if (tool->history_at > 0)
        {
            (void)snprintf(tool->typed, sizeof tool->typed, "%s",
                           tool->history[tool->history_at - 1]);
        }
        else
        {
            tool->typed[0] = '\0';
        }
        return true;
    default:
        return false;
    }
}

/* One line of the bytes in hex: a run of one direction, at most 16; "> " sent, "< " received.
   Returns false past the last line. */
static bool hex_line(const OpcomTool *tool, int wanted, char *out, size_t cap)
{
    int line = 0;
    int i = 0;

    while (i < tool->raw_count)
    {
        const uint16_t first = tool->raw[(tool->raw_first + i) % OPCOM_TOOL_RAW_MAX];
        const bool received = (first & 0x100u) != 0u;
        int n = 0;

        if (line == wanted)
        {
            (void)snprintf(out, cap, "%s", received ? " <" : " >");
        }
        while ((i < tool->raw_count) && (n < 16))
        {
            const uint16_t v = tool->raw[(tool->raw_first + i) % OPCOM_TOOL_RAW_MAX];

            if (((v & 0x100u) != 0u) != received)
            {
                break;
            }
            if (line == wanted)
            {
                char part[4];

                (void)snprintf(part, sizeof part, " %02X", (unsigned)(v & 0xFFu));
                add(out, cap, part);
            }
            i++;
            n++;
        }
        if (line == wanted)
        {
            return true;
        }
        line++;
    }
    return false;
}

static int log_lines(const OpcomTool *tool)
{
    char scratch[80];
    int count = 0;

    if (!tool->log_hex)
    {
        return tool->opcom->log_count;
    }
    while (hex_line(tool, count, scratch, sizeof scratch))
    {
        count++;
    }
    return count;
}

static void log_line(const OpcomTool *tool, int index, char *out, size_t cap)
{
    out[0] = '\0';
    if (tool->log_hex)
    {
        (void)hex_line(tool, index, out, cap);
        return;
    }
    (void)snprintf(out, cap, " %s", opcom_log_line(tool->opcom, index));
}

/* A new line of the engine's text log: kept for the program to append to OPCOM.LOG while
   "To file" is on (Log page, L). Only the text lines, not the bytes of the hex view (Ronny,
   20 December 2026). A line that does not fit while the program has not taken the text is
   dropped: the program takes it each tick. */
static void on_line(void *ctx, const char *line)
{
    OpcomTool *const tool = ctx;
    const size_t length = strlen(line);

    if (!tool->log_to_file || ((tool->log_out_length + length + 2u) > sizeof tool->log_out))
    {
        return;
    }
    memcpy(&tool->log_out[tool->log_out_length], line, length);
    tool->log_out_length += length;
    tool->log_out[tool->log_out_length++] = '\r';
    tool->log_out[tool->log_out_length++] = '\n';
}

const char *opcom_tool_log_text(OpcomTool *tool, size_t *length)
{
    if (length != NULL)
    {
        *length = (tool != NULL) ? tool->log_out_length : 0u;
    }
    if (tool == NULL)
    {
        return "";
    }
    tool->log_out_length = 0u; /* the bytes stay in log_out until the next line comes */
    return tool->log_out;
}

void opcom_tool_log_written(OpcomTool *tool, bool ok)
{
    if ((tool == NULL) || ok)
    {
        return;
    }
    tool->log_to_file = false;
    (void)snprintf(tool->detail, sizeof tool->detail, "%s could not be written",
                   OPCOM_TOOL_LOG_FILE);
}

/* F on the Log page: the lines as shown into the file buffer, to be saved as OPCOM.LOG. */
static void log_save(OpcomTool *tool)
{
    const int count = log_lines(tool);
    size_t at = 0u;

    for (int i = 0; i < count; i++)
    {
        char line[LINE_MAX];
        size_t length = 0u;

        log_line(tool, i, line, sizeof line);
        length = strlen(line);
        if ((at + length + 2u) > sizeof s_file.bytes)
        {
            break;
        }
        memcpy(&s_file.bytes[at], line, length);
        at += length;
        s_file.bytes[at++] = (uint8_t)'\r';
        s_file.bytes[at++] = (uint8_t)'\n';
    }
    (void)snprintf(tool->save_name, sizeof tool->save_name, "%s", OPCOM_TOOL_LOG_FILE);
    tool->save_length = at;
    tool->want = OPCOM_TOOL_SAVE;
}

/* The Log page: H hex, A hold or follow, Del clear, F save, L log to the file on or off,
   Up/Down and PgUp/PgDn while held. */
static bool log_event(OpcomTool *tool, const KeyEvent *event)
{
    const uint32_t c = event->codepoint | 0x20u;

    if (event->kind == KEY_EVENT_TEXT)
    {
        if (c == (uint32_t)'h')
        {
            tool->log_hex = !tool->log_hex;
        }
        else if (c == (uint32_t)'a')
        {
            tool->log_hold = !tool->log_hold;
        }
        else if (c == (uint32_t)'f')
        {
            log_save(tool);
        }
        else if (c == (uint32_t)'l')
        {
            tool->log_to_file = !tool->log_to_file;
            tool->log_out_length = 0u; /* from now on, not what came before */
        }
        else
        {
            /* no other letter on the Log page */
        }
        return true;
    }
    if (event->host == RT_HOST_DELETE)
    {
        opcom_log_clear(tool->opcom);
        tool->raw_count = 0;
        tool->log_top = 0;
        return true;
    }
    if ((event->host == RT_HOST_UP) || (event->host == RT_HOST_DOWN) ||
        (event->host == RT_HOST_PAGEUP) || (event->host == RT_HOST_PAGEDOWN))
    {
        const int step = ((event->host == RT_HOST_UP) || (event->host == RT_HOST_DOWN)) ? 1 : 16;
        const int sign = ((event->host == RT_HOST_UP) || (event->host == RT_HOST_PAGEUP)) ? -1 : 1;

        tool->log_hold = true; /* moving the view holds it */
        tool->log_top = clamp(tool->log_top + (sign * step), 0, log_lines(tool));
        return true;
    }
    return false;
}

void opcom_tool_saved(OpcomTool *tool, bool ok)
{
    if (tool == NULL)
    {
        return;
    }
    /* the name cut to 40: the detail has room for an engine error, not a long name */
    (void)snprintf(tool->detail, sizeof tool->detail, "%.40s %s", tool->save_name,
                   ok ? "saved" : "could not be saved");
    (void)snprintf(tool->last_job, sizeof tool->last_job, "download %.40s %s", tool->save_name,
                   ok ? "saved" : "could not be saved");
}

/* S and Return on the speed loader line: start it, or stop it while it runs. */
static void loader_button(OpcomTool *tool)
{
    if (tool->machine == OPCOM_TOOL_SPEED_LOADER)
    {
        stop_loader(tool, false);
    }
    else if (loader_free(tool))
    {
        loader_start(tool, THEN_NOTHING);
    }
    else
    {
        /* busy: loader_free has said so */
    }
}

/* The Files page (spec "The pages"): Up/Down field, Return do, digits set From and To, S starts
   or stops the speed loader, Del cancels a job. Left and Right change no value here and never
   leave the page; Esc goes back to the list (Ronny, 21 December 2026). Returns false for a key
   the caller takes (Esc). */
static bool files_event(OpcomTool *tool, const KeyEvent *event)
{
    if (tool->job != JOB_NONE)
    {
        if ((event->kind == KEY_EVENT_KEY) && (event->host == RT_HOST_DELETE))
        {
            tool->job_cancel = true;
        }
        return true; /* while a transfer runs only Del and F12 */
    }
    if ((event->kind == KEY_EVENT_TEXT) && ((event->codepoint | 0x20u) == (uint32_t)'s'))
    {
        loader_button(tool);
        return true;
    }
    if (event->kind == KEY_EVENT_TEXT)
    {
        if (is_octal_digit(event->codepoint) &&
            ((tool->file_sel == FILE_SAVE_FROM) || (tool->file_sel == FILE_SAVE_TO)))
        {
            edit_start(tool, EDIT_VALUE, event->codepoint);
        }
        return true;
    }
    switch (event->host)
    {
    case RT_HOST_UP:
    case RT_HOST_DOWN:
        tool->file_sel =
            clamp(tool->file_sel + ((event->host == RT_HOST_UP) ? -1 : 1), 0, FILE_FIELDS - 1);
        return true;
    case RT_HOST_LEFT:
    case RT_HOST_RIGHT:
        return true; /* no value on this page is changed with them */
    case RT_HOST_RETURN:
        if (tool->file_sel == FILE_PICK)
        {
            tool->want = OPCOM_TOOL_PICK;
        }
        else if (tool->file_sel == FILE_LOAD)
        {
            load_start(tool);
        }
        else if (tool->file_sel == FILE_SAVE_AS)
        {
            tool->edit = EDIT_NAME;
        }
        else if (tool->file_sel == FILE_SAVE)
        {
            save_start(tool);
        }
        else if (tool->file_sel == FILE_LOADER)
        {
            loader_button(tool);
        }
        else
        {
            /* Return does nothing on From and To: digits set them */
        }
        return true;
    default:
        return false;
    }
}

/* The list of pages has the keys (layout C of the design): Up and Down choose a page, Right
   (or Return) goes into it, if the state allows it. */
static void list_key(OpcomTool *tool, const KeyEvent *event)
{
    if ((event->kind == KEY_EVENT_TEXT) && (event->codepoint == (uint32_t)' ') &&
        opcom_tool_page_allowed(tool->machine, tool->page))
    {
        refresh(tool); /* the page is shown beside the list: no need to go into it first */
        return;
    }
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
    else if ((event->host == RT_HOST_RIGHT) || (event->host == RT_HOST_RETURN))
    {
        tool->ask = ASK_WARN; /* a page the speed loader state does not allow */
        tool->ask_yes = true;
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
    case OPCOM_TOOL_SCRATCH:
        return tool->scratch_col == 0;
    case OPCOM_TOOL_INT_READ:
        return (tool->int_read_sel % INT_PER_ROW) == 0;
    case OPCOM_TOOL_INT_WRITE:
        return (tool->int_write_sel % INT_PER_ROW) == 0;
    case OPCOM_TOOL_MEMORY:
        return (tool->mem_sel % OPCOM_TOOL_MEM_COLS) == 0;
    case OPCOM_TOOL_BOOT:
        return false; /* Left picks the device; Esc goes back to the list */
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
        if ((tool->machine == OPCOM_TOOL_SPEED_LOADER) && (tool->job == JOB_NONE))
        {
            stop_loader(tool, true); /* spec: while the speed loader runs, F12 stops it first */
            return OPCOM_TOOL_STAY;
        }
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
    if (tool->ask != ASK_NONE)
    {
        ask_event(tool, event);
        return OPCOM_TOOL_STAY;
    }
    if (tool->in_page && (tool->page == OPCOM_TOOL_CONSOLE) && console_event(tool, event))
    {
        return OPCOM_TOOL_STAY;
    }
    if (tool->in_page && (tool->page == OPCOM_TOOL_FILES) && files_event(tool, event))
    {
        const OpcomToolAction want = tool->want;

        tool->want = OPCOM_TOOL_STAY;
        return want;
    }
    if (tool->in_page && (tool->page == OPCOM_TOOL_LOG) && log_event(tool, event))
    {
        const OpcomToolAction want = tool->want;

        tool->want = OPCOM_TOOL_STAY;
        return want;
    }
    if (!tool->in_page && (tool->page == OPCOM_TOOL_LOG) &&
        ((event->kind == KEY_EVENT_TEXT) || (event->host == RT_HOST_DELETE)) &&
        log_event(tool, event))
    {
        return OPCOM_TOOL_STAY; /* the Log page's letters work from the list too */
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
    if ((event->host == RT_HOST_RETURN) && (tool->page == OPCOM_TOOL_BOOT))
    {
        tool->ask = (tool->boot_button == 0) ? ASK_BOOT : ASK_MACL_BOOT;
        tool->ask_yes = false; /* Cancel first: a stray Return does not boot */
    }
    else if (event->host == RT_HOST_RETURN)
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

/* In front of an item of a page: the chosen one is marked only while the keys go to the page. */
static const char *mark(const OpcomTool *tool, bool chosen)
{
    return (chosen && tool->in_page) ? MARK : " ";
}

static void value_text(bool known, uint16_t value, char *text, size_t cap)
{
    if (known)
    {
        (void)snprintf(text, cap, "%06o", (unsigned)value);
    }
    else
    {
        (void)snprintf(text, cap, UNKNOWN);
    }
}


static void add_value(const OpcomTool *tool, char *line, bool chosen, bool known, uint16_t value)
{
    char v[8];

    value_text(known, value, v, sizeof v);
    add(line, LINE_MAX, mark(tool, chosen));
    add(line, LINE_MAX, v);
    add(line, LINE_MAX, OFF);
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
            (void)snprintf(part, sizeof part, " %s %s ", opcom_reg_label(reg), v);
            add(line, LINE_MAX, part);
        }
    }
}

static int debug_page(const OpcomTool *tool, char lines[][LINE_MAX])
{
    char pil_text[8];
    char pvl_text[8];

    (void)snprintf(lines[0], LINE_MAX, "%sStep count %o" OFF "  %sBreak at %06o" OFF "  %sRun from %06o" OFF,
                   mark(tool, tool->debug_sel == 0), (unsigned)tool->step_count,
                   mark(tool, tool->debug_sel == 1), (unsigned)tool->break_at,
                   mark(tool, tool->debug_sel == 2), (unsigned)tool->run_from);
    lines[1][0] = '\0';
    if (sts_known(tool))
    {
        /* decimal, as the level rows of the Registers page (spec: levels 0-15) */
        (void)snprintf(pil_text, sizeof pil_text, "%d", pil(tool));
    }
    else
    {
        (void)snprintf(pil_text, sizeof pil_text, "..");
    }
    /* how PVL holds the level is unverified (spec): the register is shown as it is */
    value_text(tool->internal_known[PVL_CODE], tool->internal[PVL_CODE], pvl_text,
               sizeof pvl_text);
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
            (void)snprintf(lines[7 + i], LINE_MAX, " %s%06o  %s", at_p ? ">" : " ",
                           (unsigned)address, v);
        }
        else
        {
            (void)snprintf(lines[7 + i], LINE_MAX, "  " UNKNOWN "  " UNKNOWN);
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

        (void)snprintf(part, sizeof part, "%-7s", opcom_reg_label(k_reg_order[c]));
        add(lines[0], LINE_MAX, part);
    }
    for (int level = 0; level < OPCOM_LEVELS; level++)
    {
        char *const line = lines[1 + level];

        (void)snprintf(line, LINE_MAX, "  %2d ", level); /* spec: levels 0-15 */
        for (int c = 0; c < OPCOM_REGS; c++)
        {
            const int reg = k_reg_order[c];

            add_value(tool, line, (level == tool->reg_level) && (c == tool->reg_col),
                      tool->regs_known[level][reg], tool->regs[level][reg]);
        }
    }
    return 1 + OPCOM_LEVELS;
}

/* The scratch registers R0 to R7 of all 16 levels; they can only be read (OPCOM manual, RDE). */
static int scratch_page(const OpcomTool *tool, char lines[][LINE_MAX])
{
    (void)snprintf(lines[0], LINE_MAX, " Lvl  ");
    for (int c = 0; c < OPCOM_REGS; c++)
    {
        char part[12];

        (void)snprintf(part, sizeof part, "R%-6d", c);
        add(lines[0], LINE_MAX, part);
    }
    for (int level = 0; level < OPCOM_LEVELS; level++)
    {
        char *const line = lines[1 + level];

        (void)snprintf(line, LINE_MAX, "  %2d ", level);
        for (int c = 0; c < OPCOM_REGS; c++)
        {
            add_value(tool, line, (level == tool->scratch_level) && (c == tool->scratch_col),
                      tool->scratch_known[level][c], tool->scratch[level][c]);
        }
    }
    return 1 + OPCOM_LEVELS;
}

/* One register of the Int read or Int write page: "12 ALD   020500", the code in octal. */
static void add_int(const OpcomTool *tool, char *line, bool chosen, int code, const char *name,
                    const char *value)
{
    char part[40];

    (void)snprintf(part, sizeof part, "%s%2o %-5s %s" OFF "  ", mark(tool, chosen),
                   (unsigned)code, name, value);
    add(line, LINE_MAX, part);
}

/* "ALD 021540 = bootstrap from SMD disk 1540, load and run", or the value unknown. */
static void ald_line(const OpcomTool *tool, const char *head, char *line)
{
    if (tool->internal_known[ALD_CODE])
    {
        char ald[64];

        opcom_tool_ald_text(tool->internal[ALD_CODE], ald, sizeof ald);
        (void)snprintf(line, LINE_MAX, "%s%06o = %s", head, (unsigned)tool->internal[ALD_CODE],
                       ald);
    }
    else
    {
        (void)snprintf(line, LINE_MAX, "%s" UNKNOWN, head);
    }
}

/* The 16 examine codes, read only (ND-06.015.02 7.2.3.3.1), and ALD in words. */
static int int_read_page(const OpcomTool *tool, char lines[][LINE_MAX])
{
    int row = 0;

    for (int i = 0; i < OPCOM_INTERNALS; i += INT_PER_ROW)
    {
        lines[row][0] = '\0';
        for (int code = i; (code < (i + INT_PER_ROW)) && (code < OPCOM_INTERNALS); code++)
        {
            char v[8];

            value_text(tool->internal_known[code], tool->internal[code], v, sizeof v);
            add_int(tool, lines[row], code == tool->int_read_sel, code, k_int_read[code], v);
        }
        row++;
    }
    lines[row][0] = '\0';
    row++;
    ald_line(tool, " ALD ", lines[row]);
    return row + 1;
}

/* The deposit codes (ND-06.015.02 7.2.3.3.2): the last value the tool wrote, never read. */
static int int_write_page(const OpcomTool *tool, char lines[][LINE_MAX])
{
    int row = 0;

    for (int i = 0; i < OPCOM_TOOL_INT_WRITES; i += INT_PER_ROW)
    {
        lines[row][0] = '\0';
        for (int k = i; (k < (i + INT_PER_ROW)) && (k < OPCOM_TOOL_INT_WRITES); k++)
        {
            char v[8];

            value_text(tool->int_write_known[k], tool->int_write[k], v, sizeof v);
            add_int(tool, lines[row], k == tool->int_write_sel, k_int_write[k].code,
                    k_int_write[k].name, v);
        }
        row++;
    }
    return row;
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

            add_value(tool, line, at == tool->mem_sel, tool->mem_known[at], tool->mem[at]);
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

        char instruction[64] = "";

        value_text(tool->code_known[i], tool->code[i], v, sizeof v);
        if (tool->code_known[i])
        {
            /* nd100-dis (nd100dis/SOURCE.md) in ND-110 mode: the ND-120 runs the ND-110's
               instructions, VERSN among them (inferred, not checked in a manual) */
            nd100_disasm(tool->code[i], instruction, (int)sizeof instruction, CPU_ND110);
        }
        (void)snprintf(lines[2 + i], LINE_MAX, "%s%06o  %s" OFF "  %s",
                       mark(tool, i == tool->code_sel),
                       (unsigned)(uint16_t)(tool->code_base + (unsigned)i), v, instruction);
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
    if (tool->edit == EDIT_NAME)
    {
        (void)snprintf(line, LINE_MAX, " As file %s_", tool->save_as);
        return;
    }
    switch (tool->page)
    {
    case OPCOM_TOOL_REGISTERS:
    {
        const int reg = k_reg_order[tool->reg_col];

        (void)snprintf(what, sizeof what, "%d %s", tool->reg_level, opcom_reg_label(reg));
        known = tool->regs_known[tool->reg_level][reg];
        value = tool->regs[tool->reg_level][reg];
        break;
    }
    case OPCOM_TOOL_INT_WRITE:
        (void)snprintf(what, sizeof what, "%s", k_int_write[tool->int_write_sel].name);
        known = tool->int_write_known[tool->int_write_sel]; /* "old": the last value written */
        value = tool->int_write[tool->int_write_sel];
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

static int iox_page(const OpcomTool *tool, char lines[][LINE_MAX])
{
    char v[8];

    (void)snprintf(lines[0], LINE_MAX, "%sDevice  : %06o" OFF, mark(tool, tool->iox_sel == 0),
                   (unsigned)tool->iox_device);
    lines[1][0] = '\0';
    value_text(tool->iox_known, tool->iox_read, v, sizeof v);
    (void)snprintf(lines[2], LINE_MAX, " Read    : %s", v);
    (void)snprintf(lines[3], LINE_MAX, "%sWrite   : %06o" OFF, mark(tool, tool->iox_sel == 1),
                   (unsigned)tool->iox_write);
    return 4;
}

/* A box of text and buttons drawn over the page lines from row: one or two lines of text,
   then the buttons, the chosen one marked. */
static void box_edge_line(char *line, bool top)
{
    (void)snprintf(line, LINE_MAX, "        %s", top ? "\xe2\x94\x8c" : "\xe2\x94\x94");
    for (int i = 0; i < ASK_INNER; i++)
    {
        add(line, LINE_MAX, "\xe2\x94\x80");
    }
    add(line, LINE_MAX, top ? "\xe2\x94\x90" : "\xe2\x94\x98");
}

static void box_over(char lines[][LINE_MAX], int row, const char *const *texts, int text_count,
                     const char *const *buttons, int count, int chosen)
{
    char inside[LINE_MAX];
    const int at = row + 1 + text_count; /* the row of the buttons */

    box_edge_line(lines[row], true);
    for (int t = 0; t < text_count; t++)
    {
        (void)snprintf(lines[row + 1 + t], LINE_MAX, "        \xe2\x94\x82  %-*.*s\xe2\x94\x82",
                       ASK_INNER - 2, ASK_INNER - 2, texts[t]);
    }
    inside[0] = '\0';
    for (int i = 0; i < count; i++)
    {
        char part[32];

        (void)snprintf(part, sizeof part, "  %s[ %s ]" OFF, (i == chosen) ? MARK : " ", buttons[i]);
        add(inside, sizeof inside, part);
    }
    (void)snprintf(lines[at], LINE_MAX, "        \xe2\x94\x82");
    add(lines[at], LINE_MAX, inside);
    {
        /* fill to the frame: the bytes that switch the colours take no column */
        int used = 0;

        for (const char *c = inside; *c != '\0'; c++)
        {
            used += ((*c == MENU_ROW_ON[0]) || (*c == MENU_ROW_OFF[0])) ? 0 : 1;
        }

        for (int i = used; i < ASK_INNER; i++)
        {
            add(lines[at], LINE_MAX, " ");
        }
    }
    add(lines[at], LINE_MAX, "\xe2\x94\x82");
    box_edge_line(lines[at + 1], false);
}

static int boot_page(const OpcomTool *tool, char lines[][LINE_MAX])
{
    ald_line(tool, " ALD now  : ", lines[0]);
    lines[1][0] = '\0';
    (void)snprintf(lines[2], LINE_MAX, " Boot from: < %s >",
                   k_boot[tool->boot_preset].name);
    lines[3][0] = '\0';
    (void)snprintf(lines[4], LINE_MAX, "%s[ boot ]" OFF, mark(tool, tool->boot_button == 0));
    lines[5][0] = '\0';
    (void)snprintf(lines[6], LINE_MAX, "%s[ master clear + boot ]" OFF,
                   mark(tool, tool->boot_button == 1));
    if (tool->ask != ASK_NONE)
    {
        static const char *const k_yes_cancel[] = {"Yes", "Cancel"};
        char question[64];

        const char *const name = k_boot[tool->boot_preset].name;
        const char *const comma = strchr(name, ',');
        const int length = (comma != NULL) ? (int)(comma - name) : (int)strlen(name);

        /* the device only: the whole name does not fit in the box */
        (void)snprintf(question, sizeof question, "Boot from %.*s?", length, name);
        const char *const texts[1] = {question};

        box_over(lines, 8, texts, 1, k_yes_cancel, 2, tool->ask_yes ? 0 : 1);
    }
    return 12;
}

/* The bar: the done part as cells drawn black on white, the rest as dots, then the percent.
   The block characters U+2588 and U+2591 are not in the TDV font and came out as empty boxes
   (checked with rt_font_tdv_unicode, 20 December 2026). */
static void progress_bar(int done, int total, char *line)
{
    const int cells = 40;
    const int full = (total > 0) ? ((done * cells) / total) : 0;

    (void)snprintf(line, LINE_MAX, " [" MENU_ROW_ON);
    for (int i = 0; i < cells; i++)
    {
        if (i == full)
        {
            add(line, LINE_MAX, MENU_ROW_OFF);
        }
        add(line, LINE_MAX, (i < full) ? " " : ".");
    }
    if (full >= cells)
    {
        add(line, LINE_MAX, MENU_ROW_OFF);
    }
    {
        char part[24];

        (void)snprintf(part, sizeof part, "]  %3d %%  %d of %d", (total > 0) ? ((done * 100) / total) : 0,
                       done, total);
        add(line, LINE_MAX, part);
    }
}

/* "130 of 412 words   at 000202   4:10 left": the time left from the rate so far. */
static void progress_text(const OpcomTool *tool, uint16_t address, char *line)
{
    const uint64_t spent = tool->now_ms - tool->job_start_ms;
    const int done = tool->job_done;
    const uint64_t left_ms =
        (done > 0) ? ((spent * (uint64_t)(tool->job_total - done)) / (uint64_t)done) : 0u;
    const unsigned seconds = (unsigned)(left_ms / 1000u);

    (void)snprintf(line, LINE_MAX, " %d of %d words   at %06o   %u:%02u left", done,
                   tool->job_total, (unsigned)address, seconds / 60u, seconds % 60u);
}

/* "m:ss left" from the rate so far. */
static void time_left(const OpcomTool *tool, int done, int total, char *out, size_t cap)
{
    const uint64_t spent = tool->now_ms - tool->job_start_ms;
    const uint64_t left_ms =
        (done > 0) ? ((spent * (uint64_t)(total - done)) / (uint64_t)done) : 0u;
    const unsigned seconds = (unsigned)(left_ms / 1000u);

    (void)snprintf(out, cap, "%u:%02u left", seconds / 60u, seconds % 60u);
}

/* "M:SS" of a number of seconds. */
static void min_sec(unsigned seconds, char *out, size_t cap)
{
    (void)snprintf(out, cap, "%u:%02u", seconds / 60u, seconds % 60u);
}

/* The job rows of a start of the speed loader, a fast upload, or a stop: what runs, its bar,
   its numbers; three rows (rows 13 to 15 of the Files page). An upload has three steps (spec
   "Files and loading"): 1 put the loader in, 2 send, 3 check. */
static void fast_lines(const OpcomTool *tool, char lines[][LINE_MAX])
{
    const int phase = tool->fast_phase;
    const int count = (int)tool->file.count;
    const bool upload = tool->after_start == THEN_UPLOAD;
    char left[24];

    if (tool->job == JOB_STOP)
    {
        (void)snprintf(lines[0], LINE_MAX, " Speed loader  stopping");
        return;
    }
    if ((phase == FP_DEPOSIT) && !tool->f1_skipped)
    {
        time_left(tool, tool->f1_done, tool->f1_total, left, sizeof left);
        (void)snprintf(lines[0], LINE_MAX, " %s  put in the speed loader",
                       upload ? "Upload  step 1 of 3" : "Speed loader");
        progress_bar(tool->f1_done, tool->f1_total, lines[1]);
        (void)snprintf(lines[2], LINE_MAX, " %d of %d words  %s", tool->f1_done, tool->f1_total,
                       left);
    }
    else if (phase == FP_SEND)
    {
        time_left(tool, tool->f2_done, count, left, sizeof left);
        (void)snprintf(lines[0], LINE_MAX, " Upload  step 2 of 3  send");
        progress_bar(tool->f2_done, count, lines[1]);
        (void)snprintf(lines[2], LINE_MAX, " %d of %d words  block %d/%d  resent %d  %s",
                       tool->f2_done, count, tool->f2_acked, tool->f2_blocks,
                       (tool->f2_sent > tool->f2_blocks) ? (tool->f2_sent - tool->f2_blocks) : 0,
                       left);
    }
    else if (phase == FP_READ)
    {
        (void)snprintf(lines[0], LINE_MAX, " Upload  step 3 of 3  check");
        progress_bar(tool->f3_done, count, lines[1]);
        (void)snprintf(lines[2], LINE_MAX, " %d of %d words", tool->f3_done, count);
    }
    else if (phase == FP_GO)
    {
        (void)snprintf(lines[0], LINE_MAX, " Start at %06o", (unsigned)tool->file.entry);
    }
    else
    {
        /* PING, the check at 170000, 170000!, the banner */
        (void)snprintf(lines[0], LINE_MAX, " %s  start the speed loader",
                       upload ? "Upload  step 1 of 3" : "Speed loader");
    }
}

/* The UPLOAD block, rows 0 to 5: the file and what it holds, then [ upload ]. */
static void upload_lines(const OpcomTool *tool, char lines[][LINE_MAX])
{
    const OpcomFile *const f = &tool->file;
    const int warn = slow_warn_words(tool, true);

    (void)snprintf(lines[0], LINE_MAX, " UPLOAD");
    (void)snprintf(lines[1], LINE_MAX, " File      %-28.28s%s[ choose file ]" OFF,
                   (tool->file_name[0] != '\0') ? tool->file_name : "-",
                   mark(tool, tool->file_sel == FILE_PICK));
    if (!tool->file_ok)
    {
        (void)snprintf(lines[2], LINE_MAX, " Format    -");
        (void)snprintf(lines[3], LINE_MAX, " Load at   -");
        (void)snprintf(lines[4], LINE_MAX, " Checksum  -");
    }
    else
    {
        (void)snprintf(lines[2], LINE_MAX, " Format    %-10s  Words     %u",
                       opcom_file_format_name(f->format), (unsigned)f->count);
        (void)snprintf(lines[3], LINE_MAX, " Load at   %06o      Start at  %06o", (unsigned)f->load,
                       (unsigned)f->entry);
        if (!f->has_checksum)
        {
            (void)snprintf(lines[4], LINE_MAX, " Checksum  -");
        }
        else if (f->checksum == f->sum)
        {
            (void)snprintf(lines[4], LINE_MAX, " Checksum  ok");
        }
        else
        {
            (void)snprintf(lines[4], LINE_MAX, " Checksum  wrong (file %06o, words %06o)",
                           (unsigned)f->checksum, (unsigned)f->sum);
        }
    }
    (void)snprintf(lines[5], LINE_MAX, "%s[ upload ]" OFF, mark(tool, tool->file_sel == FILE_LOAD));
    if (warn > 0)
    {
        char part[64];
        char time[16];

        /* the one warning of this page: Ronny asked for it (21 December 2026) */
        min_sec(slow_seconds(tool, warn, true), time, sizeof time);
        (void)snprintf(part, sizeof part, "  slow: about %s, speed loader is faster", time);
        add(lines[5], LINE_MAX, part);
    }
}

/* The DOWNLOAD block, rows 7 to 11: from, to, the name, [ download ]. */
static void download_lines(const OpcomTool *tool, char lines[][LINE_MAX])
{
    const int warn = slow_warn_words(tool, false);

    (void)snprintf(lines[7], LINE_MAX, " DOWNLOAD");
    (void)snprintf(lines[8], LINE_MAX, "%sFrom      %06o" OFF,
                   mark(tool, tool->file_sel == FILE_SAVE_FROM), (unsigned)tool->save_from);
    (void)snprintf(lines[9], LINE_MAX, "%sTo        %06o" OFF "    Words  %d",
                   mark(tool, tool->file_sel == FILE_SAVE_TO), (unsigned)tool->save_to,
                   save_words_total(tool));
    (void)snprintf(lines[10], LINE_MAX, "%sName      %s" OFF,
                   mark(tool, tool->file_sel == FILE_SAVE_AS),
                   (tool->save_as[0] != '\0') ? tool->save_as : "-");
    (void)snprintf(lines[11], LINE_MAX, "%s[ download ]" OFF,
                   mark(tool, tool->file_sel == FILE_SAVE));
    if (warn > 0)
    {
        char part[64];
        char time[16];

        min_sec(slow_seconds(tool, warn, false), time, sizeof time);
        (void)snprintf(part, sizeof part, "  slow: about %s, speed loader is faster", time);
        add(lines[11], LINE_MAX, part);
    }
}

/* Row 12: the speed loader, off or running, and its one button (Ronny, 21 December 2026). */
static void loader_line(const OpcomTool *tool, char *line)
{
    const char *const at = mark(tool, tool->file_sel == FILE_LOADER);

    if (tool->machine == OPCOM_TOOL_SPEED_LOADER)
    {
        (void)snprintf(line, LINE_MAX, " Speed loader: version %u at %06o  %s[ stop ]" OFF,
                       (unsigned)tool->loader_version, (unsigned)tool->loader_base, at);
    }
    else
    {
        (void)snprintf(line, LINE_MAX, " Speed loader: off  %s[ start ]" OFF, at);
    }
}

/* The Files page, layout A of the review of 21 December 2026: the UPLOAD block, the DOWNLOAD
   block, then fixed rows: 12 the speed loader, 13 to 15 the job that runs (what, bar, numbers),
   16 the line both ways and the loader's last answer, 17 how the last job ended. */
static int files_page(const OpcomTool *tool, char lines[][LINE_MAX])
{
    upload_lines(tool, lines);
    download_lines(tool, lines);
    loader_line(tool, lines[12]);
    if ((tool->job == JOB_FAST) || (tool->job == JOB_STOP))
    {
        fast_lines(tool, &lines[13]);
    }
    else if (tool->job != JOB_NONE)
    {
        const bool save = (tool->job == JOB_SAVE) || (tool->job == JOB_LOADER_SAVE);
        const uint16_t base = save ? tool->save_from : tool->file.load;

        (void)snprintf(lines[13], LINE_MAX, " %s  %s", save ? "Download" : "Upload",
                       (tool->job == JOB_SLOW) || (tool->job == JOB_SAVE) ? "slow" : "fast");
        progress_bar(tool->job_done, tool->job_total, lines[14]);
        progress_text(tool, (uint16_t)(base + (unsigned)tool->job_done), lines[15]);
    }
    else
    {
        /* no job: rows 13 to 15 stay empty */
    }
    if ((tool->job == JOB_FAST) || (tool->job == JOB_STOP) || (tool->job == JOB_LOADER_SAVE))
    {
        /* the line both ways and the loader's last answer: a stuck transfer shows where it
           stopped (Ronny, 21 December 2026) */
        (void)snprintf(lines[16], LINE_MAX, " Line: sent %lu  received %lu   last %s",
                       (unsigned long)tool->line_sent, (unsigned long)tool->line_received,
                       (tool->loader_last[0] != '\0') ? tool->loader_last : "-");
    }
    (void)snprintf(lines[17], LINE_MAX, " Last  %.60s",
                   (tool->last_job[0] != '\0') ? tool->last_job : "-");
    return BODY_ROWS;
}

static int console_page(const OpcomTool *tool, char lines[][LINE_MAX], int body)
{
    const int shown = body - 1; /* the typed line is the last */

    if (tool->con_hex)
    {
        /* every byte both ways, as the Log page's hex view, the newest at the bottom */
        int count = 0;
        char probe[LINE_MAX];

        while (hex_line(tool, count, probe, sizeof probe))
        {
            count++;
        }
        for (int i = 0; i < shown; i++)
        {
            const int at = (count > shown) ? (count - shown + i) : i;

            lines[i][0] = '\0';
            (void)hex_line(tool, at, lines[i], LINE_MAX);
        }
        (void)snprintf(lines[shown], LINE_MAX, " > %s_", tool->typed);
        return body;
    }
    const int first = (tool->con_count > shown) ? (tool->con_count - shown) : 0;

    for (int i = 0; (i < shown) && ((first + i) < tool->con_count); i++)
    {
        (void)snprintf(lines[i], LINE_MAX, " %s",
                       tool->con[(tool->con_first + first + i) % OPCOM_TOOL_CON_LINES]);
    }
    (void)snprintf(lines[shown], LINE_MAX, " > %s_", tool->typed);
    return body;
}

/* The first row says whether the lines go to the file (L); the log under it. */
static int log_page(const OpcomTool *tool, char lines[][LINE_MAX], int body)
{
    const int shown = body - 1;
    const int count = log_lines(tool);
    const int newest = (count > shown) ? (count - shown) : 0;
    const int first = tool->log_hold ? ((tool->log_top < count) ? tool->log_top : newest) : newest;

    (void)snprintf(lines[0], LINE_MAX, " To file: %s", tool->log_to_file ? "on" : "off");
    for (int i = 0; (i < shown) && ((first + i) < count); i++)
    {
        log_line(tool, first + i, lines[1 + i], LINE_MAX);
    }
    return body;
}

static int page_lines(const OpcomTool *tool, char lines[][LINE_MAX], int body)
{
    switch (tool->page)
    {
    case OPCOM_TOOL_DEBUG:
        return debug_page(tool, lines);
    case OPCOM_TOOL_REGISTERS:
        return registers_page(tool, lines);
    case OPCOM_TOOL_SCRATCH:
        return scratch_page(tool, lines);
    case OPCOM_TOOL_INT_READ:
        return int_read_page(tool, lines);
    case OPCOM_TOOL_INT_WRITE:
        return int_write_page(tool, lines);
    case OPCOM_TOOL_MEMORY:
        return memory_page(tool, lines);
    case OPCOM_TOOL_CODE:
        return code_page(tool, lines);
    case OPCOM_TOOL_IOX:
        return iox_page(tool, lines);
    case OPCOM_TOOL_BOOT:
        return boot_page(tool, lines);
    case OPCOM_TOOL_CONSOLE:
        return console_page(tool, lines, body);
    case OPCOM_TOOL_FILES:
        return files_page(tool, lines);
    case OPCOM_TOOL_LOG:
        return log_page(tool, lines, body);
    default:
        return 0; /* IOX, Boot, Files, Console, Log: not built yet */
    }
}

/* The keys of the bar (spec "The pages", the design all3.py K): key on the first line, its
   word under it. */
typedef struct
{
    const char *const (*keys)[2];
    size_t count;
} KeyBar;

#define KEY_BAR(table) {table, sizeof table / sizeof table[0]}

static const char *const k_bar_list[][2] = {{"Up/Dn", "page"}, {"Right", "open"}, {"F12", "exit"}};
static const char *const k_bar_list_read[][2] = {
    {"Up/Dn", "page"}, {"Right", "open"}, {"Space", "read all"}, {"F12", "exit"}};
static const char *const k_bar_edit[][2] = {
    {"0-7", "digit"}, {"Return", "write"}, {"Esc", "cancel"}, {"F12", "exit"}};
static const char *const k_bar_ask[][2] = {
    {"Lt/Rt", "pick"}, {"Return", "do"}, {"Esc", "cancel"}, {"F12", "exit"}};
static const char *const k_bar_debug[][2] = {
    {"Z", "step"},        {"B", "break"},     {"R", "run from"}, {"M", "clear"},  {"E", "esc"},
    {"Space", "read all"}, {"Up/Dn", "field"}, {"Left", "list"},  {"F12", "exit"}};
static const char *const k_bar_regs[][2] = {
    {"Space", "read all"}, {"arrows", "pick"}, {"Return", "read one"}, {"0-7 Ret", "set"},
    {"Left", "list"},     {"F12", "exit"}};
static const char *const k_bar_scratch[][2] = {
    {"Space", "read all"}, {"arrows", "pick"}, {"Left", "list"}, {"F12", "exit"}};
static const char *const k_bar_int_read[][2] = {{"Space", "read all"},   {"arrows", "pick"},
                                                {"Return", "read one"}, {"Left", "list"},
                                                {"F12", "exit"}};
static const char *const k_bar_int_write[][2] = {
    {"arrows", "pick"}, {"0-7 Ret", "write"}, {"Left", "list"}, {"F12", "exit"}};
static const char *const k_bar_memory[][2] = {
    {"Space", "read all"}, {"arrows", "move"}, {"PgUp/Dn", "page"}, {"F", "address"},
    {"Return", "read one"}, {"0-7 Ret", "set"},   {"Left", "list"},   {"F12", "exit"}};
static const char *const k_bar_code[][2] = {
    {"Space", "read all"}, {"Up/Dn", "line"}, {"PgUp/Dn", "page"}, {"F", "address"},
    {"Return", "read one"}, {"0-7 Ret", "set"},   {"Left", "list"},  {"F12", "exit"}};
static const char *const k_bar_iox[][2] = {{"Up/Dn", "field"}, {"0-7 Ret", "set"}, {"R", "read"},
                                           {"W", "write"},     {"Left", "list"},   {"F12", "exit"}};
static const char *const k_bar_boot[][2] = {
    {"Lt/Rt", "device"}, {"Up/Dn", "button"}, {"Return", "do"}, {"Space", "read ALD"}, {"Esc", "list"}, {"F12", "exit"}};
static const char *const k_bar_files[][2] = {{"Up/Dn", "field"}, {"Return", "do"},
                                             {"0-7 Ret", "set"}, {"S", "start loader"},
                                             {"Esc", "list"},    {"F12", "exit"}};
static const char *const k_bar_job[][2] = {{"Del", "cancel"}, {"F12", "exit"}};
static const char *const k_bar_loader[][2] = {{"Up/Dn", "field"}, {"Return", "do"},
                                              {"0-7 Ret", "set"}, {"S", "stop loader"},
                                              {"Esc", "list"},    {"F12", "stop+exit"}};
/* "Start the speed loader first?": Esc closes the box and does neither */
static const char *const k_bar_ask_slow[][2] = {
    {"Lt/Rt", "pick"}, {"Return", "do"}, {"Esc", "back"}, {"F12", "exit"}};
static const char *const k_bar_warn[][2] = {{"Return", "ok"}, {"F12", "stop+exit"}};
/* Memory and Code while the speed loader runs: the same keys, done with READ and WRITE; F12
   stops the loader first */
static const char *const k_bar_memory_loader[][2] = {
    {"Space", "read all"}, {"arrows", "move"}, {"PgUp/Dn", "page"}, {"F", "address"},
    {"Return", "read one"}, {"0-7 Ret", "set"},   {"Left", "list"},   {"F12", "stop+exit"}};
static const char *const k_bar_debug_loader[][2] = {
    {"R", "run from"}, {"Up/Dn", "field"}, {"0-7 Ret", "set"}, {"Left", "list"},
    {"F12", "stop+exit"}};
static const char *const k_bar_code_loader[][2] = {
    {"Space", "read all"}, {"Up/Dn", "line"}, {"PgUp/Dn", "page"}, {"F", "address"},
    {"Return", "read one"}, {"0-7 Ret", "set"},   {"Left", "list"},  {"F12", "stop+exit"}};
static const char *const k_bar_name[][2] = {{"type", "name"}, {"Return", "done"}, {"F12", "exit"}};
static const char *const k_bar_console[][2] = {
    {"type", "line"}, {"Up/Dn", "earlier"}, {"Return", "send"}, {"F2", "hex"}, {"Esc", "back"},
    {"F12", "exit"}};
static const char *const k_bar_log[][2] = {{"H", "hex"},     {"A", "scroll"},   {"Del", "clear"},
                                           {"F", "save"},    {"L", "to file"},  {"Up/Dn", "move"},
                                           {"Esc", "back"},  {"F12", "exit"}};

static KeyBar page_bar(const OpcomTool *tool)
{
    static const KeyBar k_pages[OPCOM_TOOL_PAGES] = {
        [OPCOM_TOOL_DEBUG] = KEY_BAR(k_bar_debug),
        [OPCOM_TOOL_REGISTERS] = KEY_BAR(k_bar_regs),
        [OPCOM_TOOL_SCRATCH] = KEY_BAR(k_bar_scratch),
        [OPCOM_TOOL_INT_READ] = KEY_BAR(k_bar_int_read),
        [OPCOM_TOOL_INT_WRITE] = KEY_BAR(k_bar_int_write),
        [OPCOM_TOOL_MEMORY] = KEY_BAR(k_bar_memory),
        [OPCOM_TOOL_CODE] = KEY_BAR(k_bar_code),
        [OPCOM_TOOL_IOX] = KEY_BAR(k_bar_iox),
        [OPCOM_TOOL_BOOT] = KEY_BAR(k_bar_boot),
        [OPCOM_TOOL_FILES] = KEY_BAR(k_bar_files),
        [OPCOM_TOOL_CONSOLE] = KEY_BAR(k_bar_console),
        [OPCOM_TOOL_LOG] = KEY_BAR(k_bar_log)};
    static const KeyBar k_list = KEY_BAR(k_bar_list);
    static const KeyBar k_list_read = KEY_BAR(k_bar_list_read);
    static const KeyBar k_edit = KEY_BAR(k_bar_edit);
    static const KeyBar k_ask = KEY_BAR(k_bar_ask);

    static const KeyBar k_loader = KEY_BAR(k_bar_loader);
    static const KeyBar k_warn = KEY_BAR(k_bar_warn);

    if (tool->ask == ASK_WARN)
    {
        return k_warn;
    }
    if (tool->ask == ASK_SLOW)
    {
        static const KeyBar k_ask_slow = KEY_BAR(k_bar_ask_slow);

        return k_ask_slow;
    }
    if (tool->ask != ASK_NONE)
    {
        return k_ask;
    }
    static const KeyBar k_job = KEY_BAR(k_bar_job);
    static const KeyBar k_name = KEY_BAR(k_bar_name);

    if (!tool->in_page)
    {
        return (can_read(tool) && opcom_tool_page_allowed(tool->machine, tool->page)) ? k_list_read
                                                                                      : k_list;
    }
    if (tool->job != JOB_NONE)
    {
        return k_job;
    }
    if (tool->edit == EDIT_NAME)
    {
        return k_name;
    }
    if ((tool->page == OPCOM_TOOL_FILES) && (tool->machine == OPCOM_TOOL_SPEED_LOADER) &&
        (tool->edit == EDIT_NONE))
    {
        return k_loader;
    }
    if ((tool->machine == OPCOM_TOOL_SPEED_LOADER) && (tool->edit == EDIT_NONE))
    {
        static const KeyBar k_memory_loader = KEY_BAR(k_bar_memory_loader);
        static const KeyBar k_code_loader = KEY_BAR(k_bar_code_loader);
        static const KeyBar k_debug_loader = KEY_BAR(k_bar_debug_loader);

        if (tool->page == OPCOM_TOOL_MEMORY)
        {
            return k_memory_loader;
        }
        if (tool->page == OPCOM_TOOL_CODE)
        {
            return k_code_loader;
        }
        if (tool->page == OPCOM_TOOL_DEBUG)
        {
            return k_debug_loader;
        }
    }
    return (tool->edit != EDIT_NONE) ? k_edit : k_pages[tool->page];
}

static size_t bar_keys(const OpcomTool *tool, const char **keys, const char **names)
{
    const KeyBar bar = page_bar(tool);
    const size_t count = (bar.count < KEYS_MAX) ? bar.count : KEYS_MAX;

    for (size_t i = 0u; i < count; i++)
    {
        keys[i] = bar.keys[i][0];
        names[i] = bar.keys[i][1];
    }
    return count;
}

/* The top line: the page, what happened last ("no answer", "stepped to ..."), and on the right
   when the page was read. It never says that the CPU is stopped: the tool can not know. */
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
    if (!page_has_reads(tool->page))
    {
        right[0] = '\0'; /* the other pages hold no values of the machine with a time */
    }
    const int length = snprintf(
        line, LINE_MAX, "%s   %s%s", k_page_names[tool->page],
        (tool->machine == OPCOM_TOOL_SPEED_LOADER) ? "Speed loader  " : "", tool->detail);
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
        const int pad = (LIST_COLS - 1) - (int)strlen(k_page_names[i]);
        /* the first column marks the row: chosen, opened, or not usable now; the name never
           moves (a mark in front of it pushed it right and skewed the list, 21 December 2026) */
        /* no mark for a page that can not be used now: it says so in its own box when it is
           opened, and the box title says SPEED LOADER RUNNING (Ronny, 21 December 2026) */
        const char *const lead = (i == (int)tool->page) ? (tool->in_page ? ">" : MARK) : " ";

        (void)snprintf(left, sizeof left, "%s%s" OFF "%*s", lead, k_page_names[i],
                       (pad > 0) ? pad : 0, "");
    }
    else
    {
        (void)snprintf(left, sizeof left, "%*s", LIST_COLS, "");
    }
    (void)snprintf(line, LINE_MAX, "%s\xe2\x94\x82", left);
    add(line, LINE_MAX, page_text);
}

/* The bar of a read on one screen row, as wide as the box: the done part black on white, the
   rest dots on blue, then how many of how many. */
static void read_bar(Writer *w, int row, int col, int width, int done, int total)
{
    char tail[40];
    const int count = snprintf(tail, sizeof tail, " %3d %%  %d of %d ",
                               (total > 0) ? ((done * 100) / total) : 0, done, total);
    const int cells = width - ((count > 0) ? count : 0) - 2;
    const int full = ((total > 0) && (cells > 0)) ? ((done * cells) / total) : 0;

    writer_cursor(w, row, col);
    writer_text(w, ESC_TEXT "[0;1;37;44m[");
    writer_text(w, ESC_TEXT "[0;30;47m");
    for (int i = 0; i < cells; i++)
    {
        if (i == full)
        {
            writer_text(w, ESC_TEXT "[0;1;37;44m");
        }
        writer_text(w, (i < full) ? " " : ".");
    }
    writer_text(w, ESC_TEXT "[0;1;37;44m]");
    writer_text(w, tail);
}

int opcom_tool_read_shown(const OpcomTool *tool)
{
    return ((tool == NULL) || (tool->read_total <= 0)) ? -1 : read_now(tool);
}

int opcom_tool_progress(const OpcomTool *tool)
{
    if (tool == NULL)
    {
        return -1;
    }
    /* every count a page shows while something runs: the read's values, the words of a slow
       upload or download, the steps of a fast one, a speed loader request. The board draws only
       when this changes; with only the read counted, an upload's bar stood still to the end
       (Ronny, ND-120, 21 December 2026) */
    const int read = (tool->read_total > 0) ? read_now(tool) : 0;

    return read + tool->job_done + tool->f1_done + tool->f2_done + tool->f2_sent +
           tool->f3_done + tool->fast_phase + tool->lop_shown + tool->lop_left;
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
    (void)page_lines(tool, lines, body);
    if (tool->ask == ASK_START)
    {
        static const char *const k_yes_cancel[] = {"Yes", "Cancel"};
        char question[32];
        const char *const texts[1] = {question};

        (void)snprintf(question, sizeof question, "Start at %06o?", (unsigned)tool->file.entry);
        box_over(lines, 3, texts, 1, k_yes_cancel, 2, tool->ask_yes ? 0 : 1);
    }
    else if (tool->ask == ASK_SLOW)
    {
        /* asked for by Ronny (21 December 2026): Yes starts the loader, then the job goes fast;
           Cancel goes on slow */
        static const char *const k_yes_cancel[] = {"Yes", "Cancel"};
        const bool upload = tool->after_start == THEN_UPLOAD;
        char question[64];
        char time[16];
        const char *const texts[1] = {question};

        min_sec(slow_seconds(tool, upload ? (int)tool->file.count : save_words_total(tool), upload),
                time, sizeof time);
        (void)snprintf(question, sizeof question, "Slow: about %s. Start the speed loader first?",
                       time);
        box_over(lines, 3, texts, 1, k_yes_cancel, 2, tool->ask_yes ? 0 : 1);
    }
    else if (tool->ask == ASK_WARN)
    {
        /* the one sentence of the tool (spec "The screen") */
        static const char *const k_ok[] = {"OK"};
        static const char *const k_texts[] = {"The speed loader runs: OPCOM does not answer.",
                                              "Stop it on the Files page first."};

        box_over(lines, 3, k_texts, 2, k_ok, 1, 0);
    }
    else
    {
        /* the Boot page draws its own question */
    }
    if (tool->edit != EDIT_NONE)
    {
        edit_line(tool, lines[body - 1]);
    }
    else
    {
        /* the read's bar is drawn under the box, not in it (below) */
    }
    writer_text(&w, ESC_TEXT "[?25l");
    char title[64];

    /* the box's title says who answers on the line: OPCOM, or the speed loader that took over
       from it (Ronny, 21 December 2026) */
    if (tool->machine == OPCOM_TOOL_SPEED_LOADER)
    {
        (void)snprintf(title, sizeof title, "SPEED LOADER RUNNING - version %u at %06o",
                       (unsigned)tool->loader_version, (unsigned)tool->loader_base);
    }
    else
    {
        (void)snprintf(title, sizeof title, "OPCOM");
    }
    menu_box_edge(&w, top, col, width, title);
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
    if ((tool->read_total > 0) && ((top + 5 + body) < rows))
    {
        /* while a page is read: a bar on the row under the box, between the OPCOM window and
           the program's status bar (Ronny, 20 December 2026) */
        read_bar(&w, top + 5 + body, col, width, read_now(tool), tool->read_total);
    }
    writer_text(&w, ESC_TEXT "[0m");
    buf[w.used] = '\0';
    return w.full ? 0u : w.used;
}
