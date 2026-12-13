/*
 * opcom.c - talks to OPCOM over the console line (opcom.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * "cs:N" in a comment is line N of RetroTerm.Core/Opcom/OpcomProtocol.cs in the C# RetroTerm,
 * where the rule was ported from; that file names the measurement on the real machine.
 */
#include "opcom.h"

#include <stdio.h>
#include <string.h>

static const char *const k_reg_names[OPCOM_REGS] = {"S", "D", "P", "B", "L", "A", "T", "X"};

static void start_next(Opcom *opcom);

const char *opcom_reg_name(int reg)
{
    return ((reg >= 0) && (reg < OPCOM_REGS)) ? k_reg_names[reg] : "?";
}

/* Octal without leading zeros, "0" for zero (OctalHelper.cs:32 ToOctalTrimmed). */
static void octal_trimmed(unsigned value, char *text, size_t cap)
{
    (void)snprintf(text, cap, "%o", value & 0xFFFFu);
}

static void add_log(Opcom *opcom, const char *text)
{
    int at = 0;
    size_t length = 0u;

    if (opcom->log_count < OPCOM_LOG_LINES)
    {
        at = (opcom->log_first + opcom->log_count) % OPCOM_LOG_LINES;
        opcom->log_count++;
    }
    else
    {
        at = opcom->log_first;
        opcom->log_first = (opcom->log_first + 1) % OPCOM_LOG_LINES;
    }
    /* cut to the line on purpose: a bounded copy, as snprintf here draws a truncation warning
       from the board's compiler */
    length = strlen(text);
    if (length >= sizeof opcom->log[at])
    {
        length = sizeof opcom->log[at] - 1u;
    }
    memcpy(opcom->log[at], text, length);
    opcom->log[at][length] = '\0';
    opcom->log_serial++;
}

const char *opcom_log_line(const Opcom *opcom, int index)
{
    if ((opcom == NULL) || (index < 0) || (index >= opcom->log_count))
    {
        return "";
    }
    return opcom->log[(opcom->log_first + index) % OPCOM_LOG_LINES];
}

int opcom_init(Opcom *opcom, OpcomSendFn send, void *ctx)
{
    if ((opcom == NULL) || (send == NULL))
    {
        return -1;
    }
    memset(opcom, 0, sizeof *opcom);
    opcom->send = send;
    opcom->send_ctx = ctx;
    opcom->state = OPCOM_STATE_IDLE;
    return 0;
}

void opcom_reset(Opcom *opcom)
{
    if (opcom == NULL)
    {
        return;
    }
    opcom->queue_count = 0;
    opcom->busy = false;
    opcom->cancel_pending = false;
    opcom->write_phase = false;
    opcom->exit_pending = false;
    opcom->watchdog_on = false;
    opcom->state = OPCOM_STATE_IDLE;
}

static void send_byte(Opcom *opcom, uint8_t byte)
{
    opcom->send(opcom->send_ctx, &byte, 1u);
}

static void arm_watchdog(Opcom *opcom)
{
    opcom->watchdog_on = true;
    opcom->watchdog_ms = opcom->now_ms;
}

/* The next byte of the command, armed by the watchdog (cs:752 SendNextByte). */
static void send_next(Opcom *opcom)
{
    if (opcom->out_at < opcom->out_length)
    {
        send_byte(opcom, (uint8_t)opcom->out[opcom->out_at]);
        arm_watchdog(opcom);
    }
}

/* Type a command one byte at a time, each after the echo of the one before (cs:744). */
static void type_text(Opcom *opcom, const char *text)
{
    (void)snprintf(opcom->out, sizeof opcom->out, "%s", text);
    opcom->out_length = strlen(opcom->out);
    opcom->out_at = 0u;
    opcom->state = OPCOM_STATE_ECHO;
    send_next(opcom);
}

/* A line for the log saying what the command was. */
static void describe(const OpcomCommand *c, char *text, size_t cap)
{
    switch (c->kind)
    {
    case OPCOM_READ_MEMORY:
    case OPCOM_WRITE_MEMORY:
        (void)snprintf(text, cap, "%06o", (unsigned)c->address);
        break;
    case OPCOM_READ_REG:
    case OPCOM_WRITE_REG:
        (void)snprintf(text, cap, "level %o %s", (unsigned)c->level, opcom_reg_name(c->reg));
        break;
    case OPCOM_DUMP_REGS:
        (void)snprintf(text, cap, "registers of level %o", (unsigned)c->level);
        break;
    case OPCOM_DUMP_MEMORY:
        (void)snprintf(text, cap, "dump %06o, %d words", (unsigned)c->address, c->count);
        break;
    case OPCOM_STOP:
        (void)snprintf(text, cap, "STOP");
        break;
    case OPCOM_MACL:
        (void)snprintf(text, cap, "MACL");
        break;
    case OPCOM_STEP:
        (void)snprintf(text, cap, "step %d", c->count);
        break;
    case OPCOM_START:
        (void)snprintf(text, cap, "start at %06o", (unsigned)c->address);
        break;
    case OPCOM_ESC:
    default:
        (void)snprintf(text, cap, "ESC");
        break;
    }
}

/* The result of the running command, into the results and the log. The engine is not made
   idle here: a read still has its cancelling space to send (cs:1020). */
static void finish(Opcom *opcom, bool ok, uint16_t value, const char *error)
{
    char what[48];
    char line[OPCOM_LOG_LEN + 48];
    const OpcomKind kind = opcom->current.kind;
    const bool has_value = (kind == OPCOM_READ_MEMORY) || (kind == OPCOM_WRITE_MEMORY) ||
                           (kind == OPCOM_READ_REG) || (kind == OPCOM_WRITE_REG);

    if (!opcom->busy)
    {
        return;
    }
    opcom->busy = false;
    opcom->done++;
    opcom->last_ok = ok;
    opcom->last_value = value;
    (void)snprintf(opcom->last_error, sizeof opcom->last_error, "%s", ok ? "" : error);
    describe(&opcom->current, what, sizeof what);
    if (!ok)
    {
        (void)snprintf(line, sizeof line, "%s FAILED: %s", what, error);
    }
    else if (has_value)
    {
        (void)snprintf(line, sizeof line, "%s%s %06o", what,
                       ((kind == OPCOM_WRITE_MEMORY) || (kind == OPCOM_WRITE_REG)) ? " :=" : " =",
                       (unsigned)value);
    }
    else
    {
        (void)snprintf(line, sizeof line, "%s done", what);
    }
    add_log(opcom, line);
}

/* Finish, go idle and start the next queued command (cs:1540 CompleteCurrentCommand). */
static void complete(Opcom *opcom, bool ok, uint16_t value, const char *error)
{
    opcom->watchdog_on = false;
    finish(opcom, ok, value, error);
    opcom->state = OPCOM_STATE_IDLE;
    start_next(opcom);
}

/* A write reports the value it deposited, not zero (cs:1534 CompleteOk). */
static void complete_ok(Opcom *opcom)
{
    complete(opcom, true, opcom->current.value, "");
}

/* The text a command types (cs:573-738). */
static void command_text(const Opcom *opcom, const OpcomCommand *c, char *text, size_t cap)
{
    char a[8];
    char b[8];

    switch (c->kind)
    {
    case OPCOM_READ_MEMORY:
    case OPCOM_WRITE_MEMORY:
        octal_trimmed(c->address, a, sizeof a);
        (void)snprintf(text, cap, "%s/", a); /* cs:577 */
        break;
    case OPCOM_READ_REG:
    case OPCOM_WRITE_REG:
        /* "[level]name/": the level only when not 0 (cs:594) */
        octal_trimmed((unsigned)c->level, a, sizeof a);
        (void)snprintf(text, cap, "%s%s/", (c->level > 0) ? a : "", opcom_reg_name(c->reg));
        break;
    case OPCOM_DUMP_REGS:
        octal_trimmed((unsigned)c->level, a, sizeof a);
        (void)snprintf(text, cap, "%s<%sRD\r", a, a); /* "from<toRD" CR, cs:618-620 */
        break;
    case OPCOM_DUMP_MEMORY:
        /* "start<END" CR, END as six digits (cs:589) */
        octal_trimmed(c->address, a, sizeof a);
        (void)snprintf(text, cap, "%s<%06o\r", a,
                       (unsigned)((c->address + (unsigned)c->count - 1u) & 0xFFFFu));
        break;
    case OPCOM_STOP:
        (void)snprintf(text, cap, "STOP\r"); /* without CR nothing answers, cs:649 */
        break;
    case OPCOM_MACL:
        (void)snprintf(text, cap, "MACL\r"); /* "MCL" is refused with '?', cs:659 */
        break;
    case OPCOM_STEP:
        /* "Z" CR, or "nZ" CR for more than one (cs:681) */
        octal_trimmed((unsigned)c->count, b, sizeof b);
        (void)snprintf(text, cap, "%sZ\r", (c->count > 1) ? b : "");
        break;
    case OPCOM_START:
    case OPCOM_ESC: /* never typed: start_next sends ESC itself */
    default:
        octal_trimmed(c->address, a, sizeof a);
        (void)snprintf(text, cap, "%s!", a); /* cs:669 */
        break;
    }
    (void)opcom;
}

/* Take the next command off the queue and start it (cs:544 TryStartNextCommand). */
static void start_next(Opcom *opcom)
{
    char text[sizeof opcom->out];

    if ((opcom->state != OPCOM_STATE_IDLE) || opcom->busy || (opcom->queue_count == 0))
    {
        return;
    }
    opcom->current = opcom->queue[opcom->queue_head];
    opcom->queue_head = (opcom->queue_head + 1) % OPCOM_QUEUE_MAX;
    opcom->queue_count--;
    opcom->busy = true;
    opcom->digit_count = 0u;
    opcom->at_line_start = true;
    opcom->run_is_label = false;
    opcom->reg_index = 0;
    opcom->macl_hashes = 0; /* cs:658 */
    if (opcom->current.kind == OPCOM_ESC)
    {
        /* ESC is sent and done; nothing is waited for (cs:703-705) */
        send_byte(opcom, 0x1Bu);
        opcom->cpu_running = false;
        complete(opcom, true, 0u, "");
        return;
    }
    if (opcom->current.kind == OPCOM_DUMP_MEMORY)
    {
        opcom->dump_start = opcom->current.address;
        opcom->dump_count = 0;
        opcom->dump_left = opcom->current.count; /* set before sending, cs:586 */
    }
    else if (opcom->current.kind == OPCOM_DUMP_REGS)
    {
        opcom->dump_left = OPCOM_REGS; /* one level: eight values (cs:1291) */
    }
    else
    {
        /* no count for the other commands */
    }
    command_text(opcom, &opcom->current, text, sizeof text);
    type_text(opcom, text);
}

int opcom_queue(Opcom *opcom, const OpcomCommand *command)
{
    if ((opcom == NULL) || (command == NULL) || (opcom->queue_count >= OPCOM_QUEUE_MAX))
    {
        return -1;
    }
    const bool reg = (command->kind == OPCOM_READ_REG) || (command->kind == OPCOM_WRITE_REG);
    const bool level = reg || (command->kind == OPCOM_DUMP_REGS);

    if ((reg && ((command->reg < 0) || (command->reg >= OPCOM_REGS))) ||
        (level && ((command->level < 0) || (command->level >= OPCOM_LEVELS))) ||
        ((command->kind == OPCOM_DUMP_MEMORY) &&
         ((command->count < 1) || (command->count > OPCOM_DUMP_MAX))) ||
        ((command->kind == OPCOM_STEP) && (command->count < 1)) ||
        ((unsigned)command->kind > (unsigned)OPCOM_ESC))
    {
        return -1;
    }
    opcom->queue[(opcom->queue_head + opcom->queue_count) % OPCOM_QUEUE_MAX] = *command;
    opcom->queue_count++;
    start_next(opcom); /* cs:533 OnCommandEnqueued: starts at once when idle */
    return 0;
}

/* Send the space that leaves examine mode. The real machine only echoes it and sends no '#',
   so the echo is what lets the flow go on (cs:1049 SendCancelSpace). */
static void send_cancel_space(Opcom *opcom)
{
    opcom->cancel_pending = true;
    type_text(opcom, " ");
}

/* After the write value has been echoed (cs:857-890). */
static void after_write(Opcom *opcom)
{
    opcom->write_phase = false;
    /* A memory deposit with CR in STOP mode answers CR LF '#' VALUE SPACE: the '#' starts the
       advance line and is no prompt (cs:874-883). A register deposit answers CR LF '#'. */
    opcom->exit_pending = (opcom->current.kind == OPCOM_WRITE_MEMORY) && !opcom->cpu_running;
    opcom->state = OPCOM_STATE_PROMPT;
}

/* The whole command has been echoed (cs:831 TransitionAfterCommandSent). */
static void after_echo(Opcom *opcom)
{
    if (opcom->cancel_pending)
    {
        /* the cancelling space came back: go on at once (cs:841-851) */
        opcom->cancel_pending = false;
        if (opcom->busy)
        {
            complete_ok(opcom);
            return;
        }
        opcom->state = OPCOM_STATE_IDLE;
        opcom->watchdog_on = false;
        start_next(opcom);
        return;
    }
    if (!opcom->busy)
    {
        return;
    }
    if (opcom->write_phase)
    {
        after_write(opcom);
        return;
    }
    switch (opcom->current.kind)
    {
    case OPCOM_READ_MEMORY:
    case OPCOM_WRITE_MEMORY:
    case OPCOM_READ_REG:
    case OPCOM_WRITE_REG:
        opcom->state = OPCOM_STATE_READING; /* a write reads the old value first, cs:905 */
        opcom->digit_count = 0u;
        break;
    case OPCOM_DUMP_MEMORY:
        opcom->state = OPCOM_STATE_DUMP_MEMORY;
        break;
    case OPCOM_DUMP_REGS:
        opcom->state = OPCOM_STATE_DUMP_REGS;
        break;
    case OPCOM_MACL:
        opcom->state = OPCOM_STATE_MACL;
        break;
    case OPCOM_START:
        opcom->cpu_running = true; /* no prompt follows a start (cs:936-940) */
        complete(opcom, true, 0u, "");
        break;
    case OPCOM_STOP:
        opcom->cpu_running = false; /* cs:927-929 */
        opcom->state = OPCOM_STATE_PROMPT;
        break;
    case OPCOM_STEP:
    case OPCOM_ESC:
    default:
        opcom->state = OPCOM_STATE_PROMPT;
        break;
    }
}

/* An echo (cs:794 HandleEcho): the expected byte moves on, '?' fails, anything else is
   ignored as noise or late output (cs:823-828). */
static void on_echo(Opcom *opcom, uint8_t b)
{
    if (opcom->out_at >= opcom->out_length)
    {
        after_echo(opcom);
        return;
    }
    if (b == (uint8_t)opcom->out[opcom->out_at])
    {
        opcom->out_at++;
        if (opcom->out_at >= opcom->out_length)
        {
            after_echo(opcom);
        }
        else
        {
            send_next(opcom);
        }
    }
    else if (b == (uint8_t)'?')
    {
        opcom->cancel_pending = false;
        opcom->write_phase = false;
        complete(opcom, false, 0u, "OPCOM rejected input (got '?')");
    }
    else
    {
        /* not the echo: wait for it */
    }
}

static bool is_octal(uint8_t b)
{
    return (b >= (uint8_t)'0') && (b <= (uint8_t)'7');
}

/* The digits collected so far as a 16-bit word (OctalHelper.cs:137 TryParseOctalBytes). */
static uint16_t digits_value(const Opcom *opcom)
{
    uint32_t value = 0u;

    for (size_t i = 0u; i < opcom->digit_count; i++)
    {
        value = (value << 3u) | (uint32_t)(opcom->digits[i] - '0');
    }
    return (uint16_t)(value & 0xFFFFu);
}

static void add_digit(Opcom *opcom, uint8_t b)
{
    if (opcom->digit_count < sizeof opcom->digits)
    {
        opcom->digits[opcom->digit_count] = (char)b;
        opcom->digit_count++;
    }
}

/* An examined value has been read (cs:959-1040). */
static void value_read(Opcom *opcom, uint16_t value)
{
    const OpcomCommand *const c = &opcom->current;
    const bool reg = (c->kind == OPCOM_READ_REG) || (c->kind == OPCOM_WRITE_REG);
    char text[sizeof opcom->out];
    char v[8];

    if (reg)
    {
        opcom->regs[c->level][c->reg] = value; /* cs:1072-1083 */
    }
    if ((c->kind == OPCOM_WRITE_MEMORY) || (c->kind == OPCOM_WRITE_REG))
    {
        /* now the new value: CR in STOP mode, DEP while running (cs:990-992) */
        octal_trimmed(c->value, v, sizeof v);
        (void)snprintf(text, sizeof text, "%s%s", v, opcom->cpu_running ? "DEP" : "\r");
        opcom->write_phase = true;
        type_text(opcom, text);
        return;
    }
    /* a pure read: the result now, then the space that leaves examine mode (cs:1020-1039) */
    finish(opcom, true, value, "");
    send_cancel_space(opcom);
}

static void on_reading(Opcom *opcom, uint8_t b)
{
    if (is_octal(b))
    {
        add_digit(opcom, b);
    }
    else if ((b == (uint8_t)' ') || (b == (uint8_t)'\r') || (b == (uint8_t)'\n'))
    {
        value_read(opcom, digits_value(opcom)); /* no digits: 0, as cs:962-966 */
        opcom->digit_count = 0u;
    }
    else
    {
        /* other characters are formatting (cs:1041) */
    }
}

/* One byte of dump output; true when a VALUE has just ended (cs:1165 ScanDumpByte). Each line is
   "AAAAAA /VVVVVV VVVVVV ... " after CR LF; the first digit run of a line is its address. */
static bool scan_dump(Opcom *opcom, uint8_t b)
{
    if (is_octal(b))
    {
        if (opcom->digit_count == 0u)
        {
            opcom->run_is_label = opcom->at_line_start;
            opcom->at_line_start = false;
        }
        add_digit(opcom, b);
        return false;
    }
    const bool newline = (b == (uint8_t)'\r') || (b == (uint8_t)'\n');

    if (newline)
    {
        opcom->at_line_start = true;
    }
    if (!newline && (b != (uint8_t)' '))
    {
        return false; /* '/', '#' and the rest are formatting */
    }
    if (opcom->digit_count == 0u)
    {
        return false;
    }
    if (opcom->run_is_label)
    {
        opcom->digit_count = 0u;
        return false;
    }
    return true;
}

/* All values are in, but OPCOM may still be printing: wait for quiet (cs:273 BeginDrain). A
   register dump prints the start of one more line after its last value (cs:133-141). */
static void begin_drain(Opcom *opcom)
{
    opcom->watchdog_on = false;
    opcom->settle_ms = opcom->now_ms;
    opcom->state = OPCOM_STATE_DRAIN;
}

/* One value of a dump has ended; keep it (cs:1255 FlushDumpValue, cs:1328 FlushRegValue). */
static void dump_value(Opcom *opcom)
{
    const uint16_t value = digits_value(opcom);

    opcom->digit_count = 0u;
    if (opcom->dump_left <= 0)
    {
        return;
    }
    opcom->dump_left--;
    if (opcom->state == OPCOM_STATE_DUMP_MEMORY)
    {
        opcom->dump[opcom->dump_count] = value;
        opcom->dump_count++;
        return;
    }
    if (opcom->reg_index < OPCOM_REGS)
    {
        opcom->regs[opcom->current.level][opcom->reg_index] = value; /* S D P B L A T X */
        opcom->reg_index++;
    }
}

static void on_dump(Opcom *opcom, uint8_t b)
{
    const int expected = (opcom->state == OPCOM_STATE_DUMP_MEMORY) ? opcom->current.count
                                                                    : OPCOM_REGS;

    if ((b == (uint8_t)'#') && (opcom->dump_left < expected))
    {
        /* a prompt after data ends it; the real machine's '#' comes before (cs:1212, 1297) */
        if (opcom->digit_count > 0u)
        {
            dump_value(opcom);
        }
        begin_drain(opcom);
        return;
    }
    if (scan_dump(opcom, b))
    {
        dump_value(opcom);
        if (opcom->dump_left <= 0)
        {
            begin_drain(opcom); /* counting is the only end marker (cs:1224-1229) */
        }
    }
}

/* The register line for the log after a register dump. */
static void log_regs(Opcom *opcom)
{
    char line[OPCOM_LOG_LEN + 16];
    size_t at = 0u;
    const uint16_t *const r = opcom->regs[opcom->current.level];

    for (int i = 0; (i < OPCOM_REGS) && (at < (sizeof line - 1u)); i++)
    {
        const int n = snprintf(&line[at], sizeof line - at, "%s%s=%06o", (i > 0) ? " " : "",
                               k_reg_names[i], (unsigned)r[i]);

        at += (n > 0) ? (size_t)n : 0u;
    }
    add_log(opcom, line);
}

/* The prompt state: '#' ends the command, except after a memory deposit, where the advance line
   "#VALUE " is skipped to its space and a cancelling space is sent (cs:476-504). */
static void on_prompt(Opcom *opcom, uint8_t b)
{
    if (opcom->exit_pending)
    {
        if (b == (uint8_t)' ')
        {
            opcom->exit_pending = false;
            send_cancel_space(opcom);
        }
        return;
    }
    if (b == (uint8_t)'#')
    {
        complete_ok(opcom);
    }
}

/* MACL answers CR LF '#' '#' (cs:659-664); two in a row end it (cs:1372). */
static void on_macl(Opcom *opcom, uint8_t b)
{
    if (b != (uint8_t)'#')
    {
        opcom->macl_hashes = 0;
        return;
    }
    opcom->macl_hashes++;
    if (opcom->macl_hashes >= 2)
    {
        opcom->cpu_running = false;
        complete(opcom, true, 0u, "");
    }
}

/* One received byte, by state (cs:443 ProcessByte). */
static void on_byte(Opcom *opcom, uint8_t b)
{
    switch (opcom->state)
    {
    case OPCOM_STATE_IDLE:
        if (b == (uint8_t)'#')
        {
            start_next(opcom); /* a prompt: a waiting command may go (cs:448-452) */
        }
        break;
    case OPCOM_STATE_ECHO:
        on_echo(opcom, b);
        break;
    case OPCOM_STATE_READING:
        on_reading(opcom, b);
        break;
    case OPCOM_STATE_PROMPT:
        on_prompt(opcom, b);
        break;
    case OPCOM_STATE_DUMP_MEMORY:
    case OPCOM_STATE_DUMP_REGS:
        on_dump(opcom, b);
        break;
    case OPCOM_STATE_MACL:
        on_macl(opcom, b);
        break;
    case OPCOM_STATE_DRAIN:
    default:
        break; /* dropped; the quiet ends the dump (cs:516-518) */
    }
}

void opcom_feed(Opcom *opcom, const uint8_t *data, size_t length)
{
    if ((opcom == NULL) || (data == NULL))
    {
        return;
    }
    for (size_t i = 0u; i < length; i++)
    {
        on_byte(opcom, (uint8_t)(data[i] & 0x7Fu)); /* strip parity, cs:421 */
    }
    if (opcom->state == OPCOM_STATE_DRAIN)
    {
        opcom->settle_ms = opcom->now_ms; /* still printing: quiet counts from now (cs:425) */
    }
    else if (opcom->state != OPCOM_STATE_IDLE)
    {
        arm_watchdog(opcom); /* the machine talks: the full timeout again (cs:431-435) */
    }
    else
    {
        opcom->watchdog_on = false;
    }
}

/* The dump has gone quiet: finish it (cs:284 OnSettled). */
static void settled(Opcom *opcom)
{
    char line[OPCOM_LOG_LEN];

    if (opcom->current.kind == OPCOM_DUMP_REGS)
    {
        log_regs(opcom);
    }
    else
    {
        for (int i = 0; i < opcom->dump_count; i += 4)
        {
            const int n = opcom->dump_count - i;

            (void)snprintf(line, sizeof line, "%06o/ %06o %06o %06o %06o",
                           (unsigned)((opcom->dump_start + (unsigned)i) & 0xFFFFu),
                           (unsigned)opcom->dump[i], (n > 1) ? (unsigned)opcom->dump[i + 1] : 0u,
                           (n > 2) ? (unsigned)opcom->dump[i + 2] : 0u,
                           (n > 3) ? (unsigned)opcom->dump[i + 3] : 0u);
            if (n < 4)
            {
                line[7 + (7 * n)] = '\0'; /* "AAAAAA/" and " VVVVVV" each */
            }
            add_log(opcom, line);
        }
    }
    complete(opcom, true, 0u, "");
}

/* The line went silent in a command: fail it, send a space to cancel what OPCOM was doing,
   and go on with the queue (cs:305-335). */
static void timed_out(Opcom *opcom)
{
    char error[OPCOM_LOG_LEN];

    (void)snprintf(error, sizeof error, "no response for %u ms (byte %u of %u)",
                   OPCOM_TIMEOUT_MS, (unsigned)opcom->out_at, (unsigned)opcom->out_length);
    opcom->cancel_pending = false;
    opcom->exit_pending = false;
    opcom->write_phase = false;
    opcom->digit_count = 0u;
    send_byte(opcom, (uint8_t)' ');
    if (!opcom->busy)
    {
        /* only the cancelling space of a finished read was lost: just go on */
        opcom->watchdog_on = false;
        opcom->state = OPCOM_STATE_IDLE;
        start_next(opcom);
        return;
    }
    complete(opcom, false, 0u, error);
}

void opcom_tick(Opcom *opcom, uint64_t now_ms)
{
    if (opcom == NULL)
    {
        return;
    }
    opcom->now_ms = now_ms;
    if (opcom->state == OPCOM_STATE_DRAIN)
    {
        if ((now_ms - opcom->settle_ms) >= OPCOM_SETTLE_MS)
        {
            settled(opcom);
        }
        return;
    }
    if (opcom->watchdog_on && (opcom->state != OPCOM_STATE_IDLE) &&
        ((now_ms - opcom->watchdog_ms) >= OPCOM_TIMEOUT_MS))
    {
        timed_out(opcom);
    }
}
