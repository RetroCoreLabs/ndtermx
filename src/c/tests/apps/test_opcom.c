/*
 * test_opcom.c - the OPCOM engine (opcom.h) against a fake OPCOM that answers with the bytes a
 * real ND-120/CX sent. Ported from the C# tests in
 * tests/RetroTerm.Tests/Opcom/OpcomProtocolRealMachineReplayTests.cs, whose replies were read
 * off the protocol trace of COM11, 9600 7E1, 6 and 9 September 2026; they are copied verbatim.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "test_support.h"

#include <stdio.h>
#include <string.h>

#include "opcom.h"
#include "app.h"
#include "app_host.h"
#include "ndboot.h"
#include "ndboot_image.h"
#include "opcom_file.h"
#include "menu.h"
#include "opcom_tool.h"
#include "retroterm/rt_keys.h"

#define FAKE_MAX    4096
#define REPLIES_MAX 8
#define CRLF_HASH   "\r\n#" /* what CR draws after a deposit or a command (replay tests) */

typedef struct
{
    const char *typed;
    const char *reply;
} Reply;

/* The fake machine: bytes sent and not yet answered, what has been typed since the last reply,
   and the recorded replies. Nothing is answered inside the send callback (replay tests: a real
   line replies later). */
static Opcom s_op;
static char s_sent[FAKE_MAX];
static size_t s_sent_len;
static uint8_t s_unanswered[FAKE_MAX];
static size_t s_un_head;
static size_t s_un_len;
static char s_typed[FAKE_MAX];
static size_t s_typed_len;
static Reply s_replies[REPLIES_MAX];
static int s_reply_count;
static bool s_drop_next_slash;
static uint64_t s_now;

static void fake_send(void *ctx, const uint8_t *data, size_t length)
{
    (void)ctx;
    for (size_t i = 0u; i < length; i++)
    {
        if (s_sent_len < (FAKE_MAX - 1u))
        {
            s_sent[s_sent_len++] = (char)data[i];
            s_sent[s_sent_len] = '\0';
        }
        if ((s_un_head + s_un_len) < FAKE_MAX)
        {
            s_unanswered[s_un_head + s_un_len] = data[i];
            s_un_len++;
        }
    }
}

static void fake_reset(void)
{
    s_sent_len = 0u;
    s_sent[0] = '\0';
    s_un_head = 0u;
    s_un_len = 0u;
    s_typed_len = 0u;
    s_reply_count = 0;
    s_drop_next_slash = false;
    s_now = 1000u;
    (void)opcom_init(&s_op, fake_send, NULL);
    opcom_tick(&s_op, s_now);
}

static void reply(const char *typed, const char *answer)
{
    if (s_reply_count < REPLIES_MAX)
    {
        s_replies[s_reply_count].typed = typed;
        s_replies[s_reply_count].reply = answer;
        s_reply_count++;
    }
}

static const char *find_reply(void)
{
    for (int i = 0; i < s_reply_count; i++)
    {
        if ((strlen(s_replies[i].typed) == s_typed_len) &&
            (memcmp(s_replies[i].typed, s_typed, s_typed_len) == 0))
        {
            return s_replies[i].reply;
        }
    }
    return NULL;
}

/* Run the fake until it has nothing to answer: each byte is echoed; when the typed text matches
   a recorded command its reply follows; a space is echoed only (replay tests, Pump). */
static void pump(void)
{
    int guard = 0;

    while ((s_un_len > 0u) && (++guard < 10000))
    {
        const uint8_t b = s_unanswered[s_un_head];

        s_un_head++;
        s_un_len--;
        if (s_typed_len < (FAKE_MAX - 1u))
        {
            s_typed[s_typed_len++] = (char)b;
        }
        if ((b == (uint8_t)'/') && s_drop_next_slash)
        {
            s_drop_next_slash = false; /* the machine goes silent: no echo, nothing */
            s_typed_len = 0u;
            continue;
        }
        opcom_feed(&s_op, &b, 1u);
        const char *const answer = find_reply();

        if (answer != NULL)
        {
            s_typed_len = 0u;
            opcom_feed(&s_op, (const uint8_t *)answer, strlen(answer));
        }
        else if (b == (uint8_t)' ')
        {
            s_typed_len = 0u;
        }
        else
        {
            /* still typing */
        }
    }
    CHECK(guard < 10000);
}

static void wait_ms(uint64_t ms)
{
    s_now += ms;
    opcom_tick(&s_op, s_now);
}

static void queue(OpcomKind kind, uint16_t address, uint16_t value, int level, int reg, int count)
{
    const OpcomCommand c = {kind, address, value, level, reg, count, 0, 0, ""};

    CHECK_INT(opcom_queue(&s_op, &c), 0);
}

/* TwoRegisterReadsInARowBothComplete: no '#' follows the cancelling space. */
static void test_two_register_reads(void)
{
    fake_reset();
    reply("P/", "000004 ");
    reply("A/", "052525 ");
    queue(OPCOM_READ_REG, 0u, 0u, 0, 2, 0);
    queue(OPCOM_READ_REG, 0u, 0u, 0, 5, 0);
    pump();
    CHECK_INT(s_op.done, 2);
    CHECK(s_op.last_ok);
    CHECK_INT(s_op.regs[0][2], 04);
    CHECK_INT(s_op.regs[0][5], 052525);
    CHECK_STR(s_sent, "P/ A/ ");
    CHECK_INT(s_op.state, OPCOM_STATE_IDLE);
}

/* MemoryReadCancelsWithASpaceAndTheNextCommandFollowsAtOnce. */
static void test_memory_reads(void)
{
    fake_reset();
    reply("0/", "114631 ");
    reply("1/", "031463 ");
    queue(OPCOM_READ_MEMORY, 0u, 0u, 0, 0, 0);
    CHECK_STR(s_sent, "0");
    pump();
    CHECK_INT(s_op.done, 1);
    CHECK_INT(s_op.last_value, 0114631);
    CHECK_STR(opcom_log_line(&s_op, 0), "000000 = 114631");
    CHECK_STR(s_sent, "0/ ");
    queue(OPCOM_READ_MEMORY, 1u, 0u, 0, 0, 0);
    pump();
    CHECK_STR(s_sent, "0/ 1/ ");
    CHECK_INT(s_op.last_value, 031463);
    CHECK_STR(opcom_log_line(&s_op, 1), "000001 = 031463");
}

/* MemoryWriteSkipsTheHashOnTheAdvanceLineAndLeavesExamineMode. */
static void test_memory_write(void)
{
    fake_reset();
    reply("0/", "114631 ");
    reply("114631\r", CRLF_HASH "031463 ");
    reply("P/", "000004 ");
    queue(OPCOM_WRITE_MEMORY, 0u, 0114631, 0, 0, 0);
    queue(OPCOM_READ_REG, 0u, 0u, 0, 2, 0);
    pump();
    CHECK_INT(s_op.done, 2);
    CHECK(s_op.last_ok);
    CHECK_STR(opcom_log_line(&s_op, 0), "000000 := 114631"); /* the value written, not 0 */
    CHECK_STR(s_sent, "0/114631\r P/ ");
}

/* RegisterWriteCompletesOnTheHashAfterCr: a deposit in STOP mode ends with CR (ND-06.015.02
   7.2.3.3.2: DEP only while the CPU runs). */
static void test_register_write(void)
{
    fake_reset();
    reply("P/", "000004 ");
    reply("4\r", CRLF_HASH);
    queue(OPCOM_WRITE_REG, 0u, 4u, 0, 2, 0);
    pump();
    CHECK_INT(s_op.done, 1);
    CHECK(s_op.last_ok);
    CHECK_INT(s_op.last_value, 4);
    CHECK_STR(s_sent, "P/4\r");
    CHECK_INT(s_op.state, OPCOM_STATE_IDLE);
}

/* While the CPU runs a deposit ends with DEP, not CR (ND-06.015.02 7.2.3.3.2), for a register,
   an internal register and memory alike. The reply after DEP is taken to be CR LF '#' as after
   CR: not checked on a machine. */
static void test_deposit_while_running(void)
{
    fake_reset();
    reply("P/", "000004 ");
    reply("4DEP", CRLF_HASH);
    reply("I7/", "030013 ");
    reply("0DEP", CRLF_HASH);
    reply("20!", ""); /* a start has no answer */
    queue(OPCOM_START, 020u, 0u, 0, 0, 0);
    queue(OPCOM_WRITE_REG, 0u, 4u, 0, 2, 0);
    queue(OPCOM_WRITE_INTERNAL, 0u, 0u, 0, 7, 0);
    pump();
    CHECK_INT(s_op.done, 3);
    CHECK(s_op.last_ok);
    CHECK_STR(s_sent, "20!P/4DEPI7/0DEP");
}

/* StopIsSentWithACarriageReturn, SingleStepIsSentWithACarriageReturnToo. */
static void test_stop_and_step(void)
{
    fake_reset();
    reply("STOP\r", CRLF_HASH);
    reply("Z\r", CRLF_HASH);
    queue(OPCOM_STOP, 0u, 0u, 0, 0, 0);
    queue(OPCOM_STEP, 0u, 0u, 0, 0, 1);
    pump();
    CHECK_INT(s_op.done, 2);
    CHECK(s_op.last_ok);
    CHECK_STR(s_sent, "STOP\rZ\r");
}

/* MACL CR answers CR LF '#' '#' (OpcomProtocol.cs:659-664); there is no replay test for it, so
   the reply here is taken from that comment. */
static void test_macl(void)
{
    fake_reset();
    reply("MACL\r", "\r\n##");
    queue(OPCOM_MACL, 0u, 0u, 0, 0, 0);
    pump();
    CHECK_INT(s_op.done, 1);
    CHECK(s_op.last_ok);
    CHECK_STR(s_sent, "MACL\r");
}

/* An echo of '?' fails the command (OpcomProtocol.cs:817-822). */
static void test_rejected(void)
{
    fake_reset();
    reply("M", "?"); /* the fake answers '?' right after the echo of 'M' */
    queue(OPCOM_MACL, 0u, 0u, 0, 0, 0);
    pump();
    CHECK_INT(s_op.done, 1);
    CHECK(!s_op.last_ok);
    CHECK_STR(s_sent, "MA"); /* the A went out before the ? came; its echo is ignored */
    CHECK_INT(s_op.state, OPCOM_STATE_IDLE);
}

/* Start at an address: "addr!" and done on the echo (OpcomProtocol.cs:669, 936-940). */
static void test_start(void)
{
    fake_reset();
    queue(OPCOM_START, 020u, 0u, 0, 0, 0);
    pump();
    CHECK_INT(s_op.done, 1);
    CHECK(s_op.cpu_running);
    CHECK_STR(s_sent, "20!");
}

/* MemoryDumpParsesTheAddressLabelledLinesAndCompletesOnTheCount. */
static void test_memory_dump(void)
{
    fake_reset();
    reply("0<000020\r", CRLF_HASH "\r"
                        "000000 /114631 031463 073567 167356 146314 114631 021042 042104 \r\n"
                        "000010 /135673 010421 073567 167356 146314 114631 021042 042104 \r\n"
                        "000020 /135673 ");
    queue(OPCOM_DUMP_MEMORY, 0u, 0u, 0, 0, 17);
    pump();
    CHECK_INT(s_op.state, OPCOM_STATE_DRAIN);
    CHECK_INT(s_op.done, 0);
    wait_ms(OPCOM_SETTLE_MS);
    CHECK_INT(s_op.done, 1);
    CHECK_INT(s_op.dump_count, 17);
    CHECK_INT(s_op.dump[0], 0114631);
    CHECK_INT(s_op.dump[1], 0031463);
    CHECK_INT(s_op.dump[8], 0135673);
    CHECK_INT(s_op.dump[9], 0010421);
    CHECK_INT(s_op.dump[16], 0135673);
    CHECK_STR(opcom_log_line(&s_op, 4), "000020/ 135673");
    CHECK_INT(s_op.state, OPCOM_STATE_IDLE);
}

/* RegisterDumpFillsTwoLevelsAndIgnoresTheDanglingLineStart, here for one level: the recorded
   reply is that of "0<1RD"; the first eight values are level 0. */
static void test_register_dump(void)
{
    fake_reset();
    reply("0<0RD\r", CRLF_HASH "\r"
                     "000000 /000051 177777 000004 170400 000011 073567 000001 000002 \r\n"
                     "000010 /");
    queue(OPCOM_DUMP_REGS, 0u, 0u, 0, 0, 0);
    pump();
    wait_ms(OPCOM_SETTLE_MS);
    CHECK_INT(s_op.done, 1);
    CHECK_INT(s_op.regs[0][0], 0000051);
    CHECK_INT(s_op.regs[0][1], 0177777);
    CHECK_INT(s_op.regs[0][2], 0000004);
    CHECK_INT(s_op.regs[0][7], 0000002);
    CHECK_STR(opcom_log_line(&s_op, 0),
              "S=000051 D=177777 P=000004 B=170400 L=000011 A=073567 T=000001 X=000002");
}

/* RegisterDumpFillsTwoLevelsAndIgnoresTheDanglingLineStart (replay tests): "0<1RD", verbatim,
   with the "000020 /" it leaves hanging. */
static void test_register_dump_two_levels(void)
{
    OpcomCommand c = {OPCOM_DUMP_REGS, 0u, 0u, 0, 0, 0, 1, 0, ""};

    fake_reset();
    reply("0<1RD\r", CRLF_HASH "\r"
                     "000000 /000051 177777 000004 170400 000011 073567 000001 000002 \r\n"
                     "000010 /000000 000000 040440 000000 000000 000000 000000 000000 \r\n"
                     "000020 /");
    CHECK_INT(opcom_queue(&s_op, &c), 0);
    pump();
    wait_ms(OPCOM_SETTLE_MS);
    CHECK_INT(s_op.done, 1);
    CHECK_INT(s_op.regs[0][2], 0000004);
    CHECK_INT(s_op.regs[1][2], 0040440);
    CHECK_INT(s_op.regs[1][7], 0);
    CHECK_STR(s_sent, "0<1RD\r");
}

/* InternalRegisterDumpCompletesAfterFifteenValues (replay tests), verbatim. The manual says 16
   values (ND-06.015.02 7.2.3.3.3); when only 15 come the dump ends on quiet, not failed. */
static void test_internal_dump(void)
{
    fake_reset();
    reply("IRD\r", CRLF_HASH "\r"
                   "000000 /140000 010051 000000 041361 153612 000000 000000 000000 \r\n"
                   "000010 /000014 000001 020500 036000 051766 000000 000000 ");
    queue(OPCOM_DUMP_INTERNAL, 0u, 0u, 0, 0, 0);
    pump();
    CHECK_INT(s_op.state, OPCOM_STATE_DUMP_REGS); /* waits for the sixteenth */
    wait_ms(OPCOM_SETTLE_MS);
    CHECK_INT(s_op.done, 1);
    CHECK(s_op.last_ok);
    CHECK_INT(s_op.internal[0], 0140000); /* PANS */
    CHECK_INT(s_op.internal[1], 0010051); /* STS */
    CHECK_INT(s_op.internal[10], 0020500); /* ALD */
    CHECK_INT(s_op.internal[12], 0051766); /* PCR */
    CHECK_INT(s_op.state, OPCOM_STATE_IDLE);
}

/* An IRD of 16 values, as ND-06.015.02 7.2.3.3.3 says: counted to the end, the last kept. */
static void test_internal_dump_sixteen(void)
{
    fake_reset();
    reply("IRD\r", CRLF_HASH "\r"
                   "000000 /140000 010051 000000 041361 153612 000000 000000 000000 \r\n"
                   "000010 /000014 000001 020500 036000 051766 000000 000000 000017 ");
    queue(OPCOM_DUMP_INTERNAL, 0u, 0u, 0, 0, 0);
    pump();
    CHECK_INT(s_op.state, OPCOM_STATE_DRAIN); /* counted to sixteen */
    wait_ms(OPCOM_SETTLE_MS);
    CHECK_INT(s_op.done, 1);
    CHECK(s_op.last_ok);
    CHECK_INT(s_op.internal[15], 017); /* code 17 octal */
}

/* One internal register: "I<octal>/" (OpcomRegisters.cs:69-80). The replies follow the shape
   of a register examine and deposit (replay tests); no trace of "I12/" itself exists. */
static void test_internal_read_write(void)
{
    fake_reset();
    reply("I12/", "020500 ");
    reply("I1/", "010051 ");
    queue(OPCOM_READ_INTERNAL, 0u, 0u, 0, 10, 0);
    queue(OPCOM_READ_INTERNAL, 0u, 0u, 0, 1, 0);
    pump();
    CHECK_INT(s_op.done, 2);
    CHECK_INT(s_op.internal[10], 0020500);
    CHECK_INT(s_op.internal[1], 0010051);
    CHECK_STR(s_sent, "I12/ I1/ ");
    fake_reset();
    reply("I12/", "020500 ");
    reply("1560\r", CRLF_HASH); /* CR in STOP mode, see test_register_write */
    queue(OPCOM_WRITE_INTERNAL, 0u, 01560u, 0, 10, 0);
    pump();
    CHECK_INT(s_op.done, 1);
    CHECK(s_op.last_ok);
    CHECK_INT(s_op.last_value, 01560);
    CHECK_STR(s_sent, "I12/1560\r");
    CHECK_INT(s_op.state, OPCOM_STATE_IDLE);
}

/* A breakpoint is "addr." and runs the CPU (OpcomProtocol.cs:687-700). */
static void test_break(void)
{
    fake_reset();
    queue(OPCOM_BREAK, 0170006u, 0u, 0, 0, 0);
    pump();
    CHECK_INT(s_op.done, 1);
    CHECK(s_op.cpu_running);
    CHECK_STR(s_sent, "170006.");
}

static int s_done_calls;
static int s_done_tag;
static uint16_t s_done_dump0;

static void on_done(void *ctx, const Opcom *opcom, const OpcomCommand *command, bool ok,
                    uint16_t value)
{
    (void)ctx;
    (void)ok;
    (void)value;
    s_done_calls++;
    s_done_tag = command->tag;
    s_done_dump0 = opcom->dump[0];
}

/* The done callback sees each command with its tag, while the dump is still that command's. */
static void test_done_callback(void)
{
    OpcomCommand c = {OPCOM_DUMP_MEMORY, 0u, 0u, 0, 0, 2, 0, 42, ""};

    fake_reset();
    s_done_calls = 0;
    opcom_set_done(&s_op, on_done, NULL);
    reply("0<000001\r", CRLF_HASH "\r000000 /114631 031463 ");
    CHECK_INT(opcom_queue(&s_op, &c), 0);
    pump();
    wait_ms(OPCOM_SETTLE_MS);
    CHECK_INT(s_done_calls, 1);
    CHECK_INT(s_done_tag, 42);
    CHECK_INT(s_done_dump0, 0114631);
}

/* An IOX write is OPR/ value CR, then the IOX at the device (measured on an ND-120/CX,
   OpcomProtocol.cs:994-1005: "OPR/000000", "0 CR" answers CR LF '#', "401IO/000000 "). */
static void test_iox_write(void)
{
    fake_reset();
    reply("OPR/", "000000 ");
    reply("0\r", CRLF_HASH);
    reply("401IO/", "000000 ");
    queue(OPCOM_WRITE_OPR, 0u, 0u, 0, 0, 0);
    queue(OPCOM_IOX, 0401u, 0u, 0, 0, 0);
    pump();
    CHECK_INT(s_op.done, 2);
    CHECK(s_op.last_ok);
    CHECK_STR(s_sent, "OPR/0\r401IO/ ");
    CHECK_INT(s_op.state, OPCOM_STATE_IDLE);
}

/* Boot: "value&" (OpcomProtocol.cs:735-737); the CPU runs. */
static void test_boot(void)
{
    fake_reset();
    queue(OPCOM_BOOT, 0u, 01560u, 0, 0, 0);
    pump();
    CHECK_INT(s_op.done, 1);
    CHECK(s_op.cpu_running);
    CHECK_STR(s_sent, "1560&");
}

/* ACommandThatGetsNoAnswerFailsWithTheWatchdogAndTheQueueMovesOn. */
static void test_watchdog(void)
{
    fake_reset();
    reply("P/", "000004 ");
    reply("A/", "052525 ");
    s_drop_next_slash = true;
    queue(OPCOM_READ_REG, 0u, 0u, 0, 2, 0);
    queue(OPCOM_READ_REG, 0u, 0u, 0, 5, 0);
    pump();
    CHECK_INT(s_op.done, 0);
    wait_ms(OPCOM_TIMEOUT_MS - 1u);
    CHECK_INT(s_op.done, 0);
    wait_ms(1u);
    CHECK_INT(s_op.done, 1);
    CHECK(!s_op.last_ok);
    CHECK_STR(s_op.last_error, "no response for 2000 ms (byte 1 of 2)");
    pump();
    CHECK_INT(s_op.done, 2);
    CHECK(s_op.last_ok);
    CHECK_INT(s_op.last_value, 052525);
    CHECK_STR(s_sent, "P/ A/ ");
}

/* Bit 7 is stripped (OpcomProtocol.cs:421): the echo of '0' with parity set counts. */
static void test_parity(void)
{
    static const uint8_t k_echo[] = {0xB0u, 0xAFu}; /* '0' '/' with bit 7 */
    static const uint8_t k_value[] = {'0', '0', '0', '0', '0', 0xB7u, ' '};

    fake_reset();
    queue(OPCOM_READ_MEMORY, 0u, 0u, 0, 0, 0);
    opcom_feed(&s_op, k_echo, sizeof k_echo);
    opcom_feed(&s_op, k_value, sizeof k_value);
    CHECK_INT(s_op.done, 1);
    CHECK_INT(s_op.last_value, 7);
}

/* Bad commands are refused. */
static void test_bad_commands(void)
{
    const OpcomCommand reg = {OPCOM_READ_REG, 0u, 0u, 0, 8, 0, 0, 0, ""};
    const OpcomCommand level = {OPCOM_DUMP_REGS, 0u, 0u, 16, 0, 0, 0, 0, ""};
    const OpcomCommand internal = {OPCOM_READ_INTERNAL, 0u, 0u, 0, OPCOM_INTERNALS, 0, 0, 0, ""};
    const OpcomCommand last = {OPCOM_DUMP_REGS, 0u, 0u, 0, 0, 0, OPCOM_LEVELS, 0, ""};
    const OpcomCommand dump = {OPCOM_DUMP_MEMORY, 0u, 0u, 0, 0, OPCOM_DUMP_MAX + 1, 0, 0, ""};

    fake_reset();
    CHECK_INT(opcom_queue(&s_op, &reg), -1);
    CHECK_INT(opcom_queue(&s_op, &level), -1);
    CHECK_INT(opcom_queue(&s_op, &dump), -1);
    CHECK_INT(opcom_queue(&s_op, &internal), -1);
    CHECK_INT(opcom_queue(&s_op, &last), -1);
    CHECK_INT(opcom_queue(NULL, &reg), -1);
    CHECK_STR(s_sent, "");
}

/* ---- files (opcom_file.h), with RetroTerm's test vectors ---------------------------------- */

static union
{
    uint8_t bytes[256];
    uint16_t words[128];
} s_buf;

static size_t buf_fill(const uint8_t *bytes, size_t length)
{
    memcpy(s_buf.bytes, bytes, length);
    return length;
}

/* BpunFileParserTests.cs Parse_SimpleBpun_ParsesCorrectly and Parse_ChecksumMismatch. */
static void test_bpun_parse(void)
{
    static const uint8_t k_simple[] = {'0',  '/',  '1',  '0',  '0',  '!',  0x00, 0x00, 0x00,
                                       0x02, 0x12, 0x34, 0x56, 0x78, 0x68, 0xAC, 0x00, 0x00};
    static const uint8_t k_wrong[] = {'0',  '/',  '!',  0x01, 0x00, 0x00, 0x01,
                                      0xAA, 0xAA, 0x00, 0x00, 0x00, 0x00};
    OpcomFile f;

    CHECK_INT(opcom_file_parse(s_buf.bytes, buf_fill(k_simple, sizeof k_simple), &f), 0);
    CHECK_INT(f.format, OPCOM_FILE_BPUN);
    CHECK_INT(f.load, 0);
    CHECK_INT(f.count, 2);
    CHECK_INT(f.words[0], 0x1234);
    CHECK_INT(f.words[1], 0x5678);
    CHECK(f.has_checksum && (f.checksum == f.sum));
    CHECK_INT(f.entry, 0100); /* BootAddress: the load address of the preamble */
    CHECK_INT(opcom_file_parse(s_buf.bytes, buf_fill(k_wrong, sizeof k_wrong), &f), 0);
    CHECK(f.checksum != f.sum);
    CHECK_INT(f.words[0], 0xAAAA);
    CHECK_INT(f.load, 0x0100);
    CHECK_INT(opcom_file_parse(s_buf.bytes, buf_fill(k_simple, 1u), &f), -1); /* too short */
}

/* Aout16FileParserTests.cs Parse_SimpleAout, Parse_WithEntryPoint, Parse_BadMagic. */
static void test_aout_parse(void)
{
    static const uint8_t k_simple[] = {0x07, 0x01, 0x02, 0x00, 0x01, 0x00, 0x00, 0x00,
                                       0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                       0x34, 0x12, 0x78, 0x56, 0xCD, 0xAB};
    static const uint8_t k_entry[] = {0x07, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                      0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF};
    static const uint8_t k_bad[] = {0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF};
    OpcomFile f;

    CHECK_INT(opcom_file_parse(s_buf.bytes, buf_fill(k_simple, sizeof k_simple), &f), 0);
    CHECK_INT(f.format, OPCOM_FILE_AOUT16);
    CHECK_INT(f.count, 3);
    CHECK_INT(f.words[0], 0x1234);
    CHECK_INT(f.words[1], 0x5678);
    CHECK_INT(f.words[2], 0xABCD);
    CHECK_INT(f.load, 0);
    CHECK_INT(opcom_file_parse(s_buf.bytes, buf_fill(k_entry, sizeof k_entry), &f), 0);
    CHECK_INT(f.load, 0x1000);
    CHECK_INT(f.entry, 0x1000);
    CHECK_INT(opcom_file_parse(s_buf.bytes, buf_fill(k_bad, sizeof k_bad), &f), -1);
}

/* A BPUN written by opcom_file_bpun_head/put_word/tail reads back the same. */
static void test_bpun_write(void)
{
    size_t at = opcom_file_bpun_head(s_buf.bytes, sizeof s_buf.bytes, 0170000u, 2u, 0170002u);
    OpcomFile f;

    CHECK(at > 0u);
    at = opcom_file_put_word(s_buf.bytes, sizeof s_buf.bytes, at, 0134000u);
    at = opcom_file_put_word(s_buf.bytes, sizeof s_buf.bytes, at, 04000u);
    at = opcom_file_bpun_tail(s_buf.bytes, sizeof s_buf.bytes, at, 0140000u);
    CHECK_INT(opcom_file_parse(s_buf.bytes, at, &f), 0);
    CHECK_INT(f.load, 0170000);
    CHECK_INT(f.entry, 0170002);
    CHECK_INT(f.count, 2);
    CHECK_INT(f.words[1], 04000);
    CHECK(f.checksum == f.sum);
}

/* ---- NDBoot (ndboot.h), with RetroTerm's NdBootProtocolTests.cs vectors -------------------- */

static void check_frame(char command, const uint16_t *words, int count, const char *expected)
{
    uint8_t frame[NDBOOT_FRAME_MAX + 1];
    const size_t length = ndboot_frame(command, words, count, frame, NDBOOT_FRAME_MAX);

    CHECK_INT(frame[0], NDBOOT_SOH);
    frame[length] = 0u;
    CHECK_STR((const char *)&frame[1], expected);
}

static void test_ndboot_frames(void)
{
    static const uint16_t k_write[] = {1u, 0x0800u, 2u, 0xAAAAu, 0x5555u};
    static const uint16_t k_read[] = {0x0800u, 2u};
    static const uint16_t k_go[] = {0x0800u};
    uint16_t with_crc[6];
    uint8_t b[3];
    uint16_t w = 0u;

    CHECK_INT(ndboot_crc16(k_write, 5), 0xB2E0); /* octal 131340, PROTOCOL.md's example */
    memcpy(with_crc, k_write, sizeof k_write);
    with_crc[5] = 0xB2E0u;
    CHECK_INT(ndboot_crc16(with_crc, 6), 0);
    ndboot_encode(1u, b);
    CHECK(memcmp(b, "001", 3u) == 0);
    ndboot_encode(0xF000u, b);
    CHECK(memcmp(b, "?00", 3u) == 0);
    ndboot_encode(0xAAAAu, b);
    CHECK(memcmp(b, ":ZZ", 3u) == 0);
    CHECK_INT(ndboot_decode((const uint8_t *)":ZZ", &w), 0);
    CHECK_INT(w, 0xAAAA);
    CHECK_INT(ndboot_decode((const uint8_t *)"0\r0", &w), -1);
    CHECK_INT(ndboot_decode((const uint8_t *)"p00", &w), -1);
    check_frame('W', k_write, 5, "W0010P0002:ZZ5EE;;P");
    check_frame('P', NULL, 0, "P000");
    check_frame('R', k_read, 2, "R0P0002:F1");
    check_frame('G', k_go, 1, "G0P08VY");
}

/* A PING reply, with the banner text before it (Ping_IgnoresBannerTextBeforeReply). */
static void test_ndboot_reply(void)
{
    static NdbootRx rx;
    const char *const text = "170000!\r\nBootstrap enabled!\r\n";
    uint8_t reply_bytes[2 + 9];
    uint16_t words[NDBOOT_REPLY_MAX];
    bool nak = true;

    ndboot_rx_clear(&rx);
    ndboot_rx_feed(&rx, (const uint8_t *)text, strlen(text));
    CHECK(ndboot_rx_text(&rx, "enabled!"));
    reply_bytes[0] = NDBOOT_ACK;
    reply_bytes[1] = (uint8_t)'P';
    ndboot_encode(1u, &reply_bytes[2]);
    ndboot_encode(0xF000u, &reply_bytes[5]);
    ndboot_encode(0xF233u, &reply_bytes[8]);
    ndboot_rx_feed(&rx, reply_bytes, 8u); /* not all yet */
    CHECK_INT(ndboot_rx_reply(&rx, 'P', words, NDBOOT_REPLY_MAX, &nak), -1);
    ndboot_rx_feed(&rx, &reply_bytes[8], 3u);
    CHECK_INT(ndboot_rx_reply(&rx, 'P', words, NDBOOT_REPLY_MAX, &nak), 3);
    CHECK(!nak);
    CHECK_INT(words[0], 1);
    CHECK_INT(words[1], 0xF000);
    CHECK_INT(words[2], 0xF233);
}

/* The embedded loader parses as the BPUN NdBootImage.cs describes: 435 words at 170000. */
static void test_ndboot_image(void)
{
    static union
    {
        uint8_t bytes[NDBOOT_IMAGE_BYTES];
        uint16_t words[NDBOOT_IMAGE_BYTES / 2];
    } image;
    OpcomFile f;

    memcpy(image.bytes, g_ndboot_image, sizeof image.bytes);
    CHECK_INT(opcom_file_parse(image.bytes, sizeof image.bytes, &f), 0);
    CHECK_INT(f.load, 0170000);
    CHECK_INT(f.entry, 0170000);
    CHECK_INT(f.count, NDBOOT_IMAGE_WORDS);
    /* the NDBoot tools wrote its checksum as the sum of the words (023250), not the XOR */
    CHECK_INT(f.checksum, 023250);
    CHECK(f.checksum == f.sum);
}

/* ---- the OPCOM tool (opcom_tool.h): the rules of docs/c/opcom-tool.md --------------------- */

static OpcomTool s_tool;

static void tool_reset(void)
{
    fake_reset();
    memset(&s_tool, 0, sizeof s_tool);
    opcom_tool_open(&s_tool, &s_op);
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:05");
}

/* Word i of the Memory page, from the one memory store: known, and its value (0 unknown). */
static bool mem_known(int i)
{
    return nd_memory_get(&s_tool.memory, (uint16_t)(s_tool.mem_base + (unsigned)i), NULL);
}

static uint16_t mem_word(int i)
{
    uint16_t value = 0u;

    (void)nd_memory_get(&s_tool.memory, (uint16_t)(s_tool.mem_base + (unsigned)i), &value);
    return value;
}

/* Line i of the Code page, from the same store. */
static bool code_known(int i)
{
    return nd_memory_get(&s_tool.memory, (uint16_t)(s_tool.code_base + (unsigned)i), NULL);
}

static OpcomToolAction tool_text(const char *text)
{
    OpcomToolAction action = OPCOM_TOOL_STAY;

    for (size_t i = 0u; text[i] != '\0'; i++)
    {
        const KeyEvent e = {.kind = KEY_EVENT_TEXT, .codepoint = (uint32_t)(uint8_t)text[i]};

        action = opcom_tool_event(&s_tool, &e);
    }
    return action;
}

static OpcomToolAction tool_key(int host)
{
    const KeyEvent e = {.kind = KEY_EVENT_KEY, .host = host};

    return opcom_tool_event(&s_tool, &e);
}

/* Up and Down in the list of pages, then Right into the page (layout C). */
static void tool_page(OpcomToolPage page)
{
    s_tool.in_page = false;
    while (s_tool.page != page)
    {
        (void)tool_key((s_tool.page < page) ? RT_HOST_DOWN : RT_HOST_UP);
    }
    (void)tool_key(RT_HOST_RIGHT);
    CHECK(s_tool.in_page);
}

/* A control character in a text does not move the drawing out of the box: a CR in a log line
   drew the rest over the left edge (14 December 2026). The marks take no column. */
static void test_row_keeps_its_box(void)
{
    static char with[512];
    static char plain[512];
    Writer a = {with, sizeof with - 1u, 0u, false};
    Writer b = {plain, sizeof plain - 1u, 0u, false};

    menu_box_row(&a, 1, 1, 20, "ab\r\ncd", false);
    menu_box_row(&b, 1, 1, 20, "ab..cd", false);
    with[a.used] = '\0';
    plain[b.used] = '\0';
    CHECK(strchr(with, '\r') == NULL);
    CHECK_STR(with, plain);
    a.used = 0u;
    menu_box_row(&a, 1, 1, 20, "a" MENU_ROW_ON "bc" MENU_ROW_OFF "d", false);
    with[a.used] = '\0';
    CHECK(strchr(with, MENU_ROW_ON[0]) == NULL);
    CHECK(strstr(with, "[0;30;47mbc") != NULL);
}

/* The Code page shows each word as an instruction (nd100dis, ND-110 mode). */
static void test_tool_code_instructions(void)
{
    static char buf[16384];

    tool_reset();
    tool_page(OPCOM_TOOL_CODE);
    nd_memory_put(&s_tool.memory, 0u, 0150400u); /* OPCOM, as nd100-dis decodes it */
    nd_memory_put(&s_tool.memory, 1u, 0140133u); /* VERSN, an ND-110 instruction */
    CHECK(opcom_tool_draw(&s_tool, 24, 80, buf, sizeof buf) > 0u);
    CHECK(strstr(buf, "150400") != NULL);
    CHECK(strstr(buf, "OPCOM") != NULL);
    CHECK(strstr(buf, "VERSN") != NULL);
}

/* Scratch: Space dumps R0 to R7 of all levels with RDE. Internal: Space is IRD alone; ACT is
   not read, as "ACT/" got no answer on the real ND-120 (20 December 2026). */
static void test_tool_scratch_and_internal(void)
{
    tool_reset();
    tool_page(OPCOM_TOOL_SCRATCH);
    reply("0<17RDE\r", "\r\n000000 / 000001 000002 000003 000004 000005 000006 000007 000010\r\n");
    (void)tool_text(" ");
    pump();
    CHECK(strstr(s_sent, "0<17RDE\r") != NULL);
    CHECK_INT(s_op.scratch[0][7], 010);
    s_now += OPCOM_TIMEOUT_MS + 1u; /* the other levels do not come in this test */
    opcom_tick(&s_op, s_now);
    tool_reset();
    tool_page(OPCOM_TOOL_INT_READ);
    reply("IRD\r", "\r\n000000 / 000000 000001 000002 000003 000004 000005 000006 000007\r\n"
                   "000010 / 000010 000011 000012 000013 000014 000015 000016\r\n#");
    (void)tool_text(" ");
    pump();
    wait_ms(OPCOM_SETTLE_MS + 1u);
    pump();
    CHECK(strstr(s_sent, "ACT/") == NULL);
    CHECK_INT(s_op.queue_count, 0);
}

/* Int read names the 16 examine codes and reads one with "I<code>/"; Int write names the deposit
   codes without the spares, writes "I<code>/" then the value with CR, reads nothing back and
   shows the value written (ND-06.015.02 7.2.3.3.1, 7.2.3.3.2). */
static void test_tool_int_pages(void)
{
    static char buf[16384];

    tool_reset();
    tool_page(OPCOM_TOOL_INT_READ);
    CHECK(opcom_tool_draw(&s_tool, 24, 80, buf, sizeof buf) > 0u);
    CHECK(strstr(buf, "Int read") != NULL);
    CHECK(strstr(buf, " 0 PANS") != NULL);
    CHECK(strstr(buf, " 3 PSR") != NULL);
    CHECK(strstr(buf, "11 ACTL") != NULL);
    CHECK(strstr(buf, "15 PEA") != NULL);
    CHECK(strstr(buf, "17 spare") != NULL);
    reply("I12/", "021540 ");
    (void)tool_key(RT_HOST_DOWN);
    (void)tool_key(RT_HOST_DOWN);
    (void)tool_key(RT_HOST_DOWN);
    (void)tool_key(RT_HOST_RIGHT); /* code 12 octal, ALD */
    (void)tool_key(RT_HOST_RETURN);
    pump();
    CHECK_STR(s_sent, "I12/ ");
    CHECK(s_tool.internal_known[10]);
    CHECK_INT(s_tool.internal[10], 021540);
    (void)tool_text("5"); /* read only: no edit line */
    CHECK_INT(s_tool.edit, 0);

    tool_reset();
    tool_page(OPCOM_TOOL_INT_WRITE);
    CHECK(opcom_tool_draw(&s_tool, 24, 80, buf, sizeof buf) > 0u);
    CHECK(strstr(buf, " 0 PANC") != NULL);
    CHECK(strstr(buf, " 2 LMP") != NULL);
    CHECK(strstr(buf, "12 UCILR") != NULL);
    CHECK(strstr(buf, "15 ECCR") != NULL);
    CHECK(strstr(buf, "spare") == NULL);
    reply("I12/", "021540 ");      /* the value of ALD, the examine register of code 12 */
    reply("20044\r", CRLF_HASH);
    (void)tool_key(RT_HOST_DOWN);
    (void)tool_key(RT_HOST_DOWN);
    (void)tool_key(RT_HOST_DOWN); /* the 10th entry: UCILR, code 12 octal */
    (void)tool_text("20044");
    (void)tool_key(RT_HOST_RETURN);
    pump();
    CHECK_STR(s_sent, "I12/20044\r"); /* ND-06.015.02 7.2.3.3.2's example, without DEP */
    CHECK(s_tool.int_write_known[9]);
    CHECK_INT(s_tool.int_write[9], 020044);
    CHECK(!s_tool.internal_known[10]); /* 021540 is ALD's, not taken as UCILR */
    CHECK(opcom_tool_draw(&s_tool, 24, 80, buf, sizeof buf) > 0u);
    CHECK(strstr(buf, "UCILR 020044") != NULL);
    (void)tool_text(" "); /* nothing to read on this page */
    CHECK_INT(s_op.queue_count, 0);
    CHECK_INT(s_op.busy, 0);
}

/* A page fills while its dump comes: a level of Registers when its 8 values are in, Memory
   word by word, before the dump has ended. */
static void test_tool_live_values(void)
{
    tool_reset();
    tool_page(OPCOM_TOOL_REGISTERS);
    reply("0<17RD\r", "\r\n000000 / 000004 000000 000005 114631 000000 000000 000000 000000\r\n"
                      "000001 / 000001 000002");
    (void)tool_text(" ");
    pump();
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:06");
    CHECK(s_op.busy); /* the dump has not ended */
    CHECK(s_tool.regs_known[0][2]);
    CHECK_INT(s_tool.regs[0][2], 05);
    CHECK(!s_tool.regs_known[1][0]); /* level 1 has 2 of its 8 values: not yet */

    tool_reset();
    tool_page(OPCOM_TOOL_MEMORY);
    reply("0<000177\r", "\r\n000000 / 000011 000022 000033");
    (void)tool_text(" ");
    pump();
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:07");
    CHECK(s_op.busy);
    CHECK(mem_known(0));
    CHECK(mem_known(1));
    CHECK_INT(mem_word(1), 022);
    CHECK(!mem_known(2)); /* its value has not ended with a space yet */
    CHECK(!mem_known(3));
}

/* L turns logging to a file on from the list too; F2 on the Console shows the bytes in hex. */
static void test_tool_log_and_console_keys(void)
{
    static char buf[16384];
    const KeyEvent f2 = {.kind = KEY_EVENT_KEY, .host = RT_HOST_F1 + 1};

    tool_reset();
    s_tool.in_page = false;
    while (s_tool.page != OPCOM_TOOL_LOG)
    {
        (void)tool_key(RT_HOST_DOWN);
    }
    CHECK(!s_tool.log_to_file);
    (void)tool_text("l");
    CHECK(s_tool.log_to_file);
    tool_page(OPCOM_TOOL_CONSOLE);
    CHECK(!s_tool.con_hex);
    (void)opcom_tool_event(&s_tool, &f2);
    CHECK(s_tool.con_hex);
    CHECK(opcom_tool_draw(&s_tool, 24, 80, buf, sizeof buf) > 0u);
}

/* A read shows a bar above the key bar until every value has come, then the bar goes. */
static void test_tool_read_bar(void)
{
    static char buf[16384];

    tool_reset();
    tool_page(OPCOM_TOOL_REGISTERS);
    (void)tool_text(" ");
    CHECK(opcom_tool_draw(&s_tool, 24, 80, buf, sizeof buf) > 0u);
    CHECK(strstr(buf, "0 of 128") != NULL);
    reply("0<17RD\r", "\r\n000000 / 000004 000000 000000 114631 000000 000000 000000 000000\r\n");
    pump();
    CHECK(opcom_tool_draw(&s_tool, 24, 80, buf, sizeof buf) > 0u);
    CHECK(strstr(buf, "8 of 128") != NULL); /* one level came: 8 of the 128 values */
    s_now += OPCOM_TIMEOUT_MS + 1u;          /* the rest never comes */
    opcom_tick(&s_op, s_now);
    CHECK(opcom_tool_draw(&s_tool, 24, 80, buf, sizeof buf) > 0u);
    CHECK(strstr(buf, "of 128") == NULL);   /* a failed read takes the bar away */
}

/* The Scratch read's bar moves as the values come: it stayed at 0 % and then jumped. */
static void test_tool_scratch_bar(void)
{
    tool_reset();
    tool_page(OPCOM_TOOL_SCRATCH);
    (void)tool_text(" ");
    CHECK_INT(opcom_tool_read_shown(&s_tool), 0);
    reply("0<17RDE\r", "\r\n000000 / 000001 000002 000003 000004 000005 000006 000007 000010\r\n");
    pump();
    CHECK_INT(opcom_tool_read_shown(&s_tool), 8); /* one level of the 128 values */
}

/* A machine that does not reply, because it runs a program: the top line says so, and stops
   saying so when an answer comes. */
static void test_tool_no_answer(void)
{
    static char buf[16384];

    tool_reset();
    tool_page(OPCOM_TOOL_REGISTERS);
    (void)tool_text(" ");
    s_now += OPCOM_TIMEOUT_MS + 1u; /* and nothing came */
    opcom_tick(&s_op, s_now);
    CHECK(opcom_tool_draw(&s_tool, 24, 80, buf, sizeof buf) > 0u);
    CHECK(strstr(buf, "no answer") != NULL);
    CHECK(!s_tool.regs_known[0][2]);
    s_un_len = 0u; /* what was sent meanwhile is lost */
    s_typed_len = 0u;
    reply("P/", "000004 ");
    (void)tool_key(RT_HOST_RETURN); /* read one: P of level 0 */
    pump();
    CHECK(s_tool.regs_known[0][2]);
    CHECK(opcom_tool_draw(&s_tool, 24, 80, buf, sizeof buf) > 0u);
    CHECK(strstr(buf, "no answer") == NULL);
}

/* Nothing is read by itself: opening sends nothing, and every value is "......". */
static void test_tool_reads_nothing_by_itself(void)
{
    static char buf[16384];

    tool_reset();
    CHECK_STR(s_sent, "");
    CHECK(!s_tool.regs_known[0][2]);
    CHECK(opcom_tool_draw(&s_tool, 24, 80, buf, sizeof buf) > 0u);
    CHECK(strstr(buf, "topped") == NULL); /* the tool can not know what the CPU does */
    CHECK(strstr(buf, "......") != NULL);
    CHECK(strstr(buf, "not read") != NULL);
    tool_page(OPCOM_TOOL_REGISTERS);
    CHECK_STR(s_sent, "");
    CHECK_INT(tool_text(" "), OPCOM_TOOL_STAY); /* Space: all 16 levels */
    pump();
    CHECK_STR(s_sent, "0<17RD\r");
}

/* After a step: the registers of all 16 levels, STS and PVL are read again, and only they. */
static void test_tool_step(void)
{
    tool_reset();
    tool_page(OPCOM_TOOL_DEBUG);
    reply("Z\r", CRLF_HASH);
    reply("0<17RD\r", CRLF_HASH "\r"
                      "000000 /000051 177777 000005 170400 000011 073567 000001 000002 \r\n"
                      "#");
    reply("I1/", "000051 ");
    reply("I4/", "000000 ");
    (void)tool_text("z");
    pump();
    wait_ms(OPCOM_SETTLE_MS);
    pump();
    CHECK_STR(s_sent, "Z\r0<17RD\rI1/ I4/ ");
    CHECK(s_tool.regs_known[0][2]);
    CHECK_INT(s_tool.regs[0][2], 05);
    CHECK(s_tool.internal_known[1]);
    CHECK_INT(s_tool.read[OPCOM_TOOL_REGISTERS], OPCOM_TOOL_READ_AFTER_STEP);
    CHECK_INT(s_tool.read[OPCOM_TOOL_DEBUG], OPCOM_TOOL_READ_AFTER_STEP);
    CHECK_INT(s_tool.read[OPCOM_TOOL_MEMORY], OPCOM_TOOL_NOT_READ);
    CHECK_STR(s_tool.detail, "stepped to 000005");
}

/* Run from: the command is sent, the tool closes once it is out, and every value is unknown. */
static void test_tool_run_closes(void)
{
    tool_reset();
    s_tool.regs_known[0][2] = true;
    tool_page(OPCOM_TOOL_DEBUG);
    (void)tool_key(RT_HOST_DOWN);
    (void)tool_key(RT_HOST_DOWN); /* Run from */
    (void)tool_text("170000");
    (void)tool_key(RT_HOST_RETURN);
    CHECK_INT(s_tool.run_from, 0170000);
    CHECK_STR(s_sent, "");
    CHECK_INT(tool_text("r"), OPCOM_TOOL_STAY);
    CHECK(s_tool.leaving);
    CHECK(!s_tool.regs_known[0][2]);
    CHECK_INT(s_tool.read[OPCOM_TOOL_REGISTERS], OPCOM_TOOL_NOT_READ_SINCE_START);
    CHECK_INT(opcom_tool_tick(&s_tool, s_now, "12:41:06"), OPCOM_TOOL_STAY); /* not all out yet */
    pump();
    CHECK_STR(s_sent, "170000!");
    CHECK_INT(opcom_tool_tick(&s_tool, s_now, "12:41:06"), OPCOM_TOOL_LEAVE);
    CHECK(!s_tool.open);
}

/* Editing a word: the first digit opens the edit line, Return writes and reads back. */
static void test_tool_memory_edit(void)
{
    tool_reset();
    reply("0/", "114631 ");
    reply("77\r", CRLF_HASH "000077 ");
    tool_page(OPCOM_TOOL_MEMORY);
    (void)tool_text("77");
    CHECK_STR(s_tool.edit_text, "77");
    (void)tool_key(RT_HOST_RETURN);
    pump();
    CHECK_STR(s_sent, "0/77\r 0/ ");
    CHECK(mem_known(0));
    s_tool.edit = 0;
    (void)tool_text("f");
    (void)tool_text("170000");
    (void)tool_key(RT_HOST_RETURN);
    CHECK_INT(s_tool.mem_base, 0170000);
    CHECK(!mem_known(0)); /* a new address is not read by itself */
}

/* E sends ESC and stays; every value is unknown after it. Left goes back to the list. */
static void test_tool_esc_stays(void)
{
    tool_reset();
    tool_page(OPCOM_TOOL_DEBUG);
    s_tool.regs_known[0][2] = true;
    (void)tool_text("e");
    pump();
    CHECK_STR(s_sent, "\x1b");
    CHECK(!s_tool.leaving);
    CHECK(s_tool.open);
    CHECK(!s_tool.regs_known[0][2]);
    CHECK_INT(opcom_tool_tick(&s_tool, s_now, "12:41:06"), OPCOM_TOOL_STAY);
    (void)tool_key(RT_HOST_LEFT);
    CHECK(!s_tool.in_page);
    (void)tool_key(RT_HOST_DOWN);
    CHECK_INT(s_tool.page, OPCOM_TOOL_REGISTERS);
}

/* IOX page: R reads the device, W writes through OPR. */
static void test_tool_iox(void)
{
    tool_reset();
    reply("300IO/", "000041 ");
    reply("OPR/", "000000 ");
    reply("5\r", CRLF_HASH);
    reply("301IO/", "000000 ");
    tool_page(OPCOM_TOOL_IOX);
    (void)tool_text("300");
    (void)tool_key(RT_HOST_RETURN);
    CHECK_INT(s_tool.iox_device, 0300);
    (void)tool_text("r");
    pump();
    CHECK(s_tool.iox_known);
    CHECK_INT(s_tool.iox_read, 041);
    (void)tool_text("301");
    (void)tool_key(RT_HOST_RETURN);
    (void)tool_key(RT_HOST_DOWN);
    (void)tool_text("5");
    (void)tool_key(RT_HOST_RETURN);
    CHECK_INT(s_tool.iox_write, 5);
    (void)tool_text("w");
    pump();
    CHECK_STR(s_sent, "300IO/ OPR/5\r301IO/ ");
}

/* Boot page: Return asks, Cancel is chosen first; Yes boots and the tool closes. */
static void test_tool_boot(void)
{
    tool_reset();
    tool_page(OPCOM_TOOL_BOOT);
    (void)tool_key(RT_HOST_RIGHT); /* floppy 1560 */
    (void)tool_key(RT_HOST_RETURN);
    CHECK(s_tool.ask != 0);
    (void)tool_key(RT_HOST_RETURN); /* Cancel */
    CHECK_INT(s_tool.ask, 0);
    CHECK_STR(s_sent, "");
    (void)tool_key(RT_HOST_DOWN); /* master clear + boot */
    (void)tool_key(RT_HOST_RETURN);
    (void)tool_key(RT_HOST_LEFT); /* Yes */
    (void)tool_key(RT_HOST_RETURN);
    reply("MACL\r", "\r\n##");
    pump();
    CHECK_STR(s_sent, "MACL\r1560&");
    CHECK_INT(opcom_tool_tick(&s_tool, s_now, "12:41:07"), OPCOM_TOOL_LEAVE);
}

/* Console page: a typed line goes out with CR on the echo; the answers show as lines; Up
   brings the line back. */
static void test_tool_console(void)
{
    tool_reset();
    tool_page(OPCOM_TOOL_CONSOLE);
    reply("A/\r", "\r\n#");
    (void)tool_text("A/");
    (void)tool_key(RT_HOST_RETURN);
    pump();
    CHECK_STR(s_sent, "A/\r");
    CHECK_INT(s_op.done, 1);
    CHECK(s_tool.con_count >= 2);
    CHECK_STR(s_tool.con[0], "A/");
    CHECK_STR(s_tool.typed, "");
    (void)tool_key(RT_HOST_UP);
    CHECK_STR(s_tool.typed, "A/");
}

/* Log page: H shows the bytes in hex by direction; F asks the program to save the log. */
static void test_tool_log(void)
{
    char line[80];

    tool_reset();
    reply("P/", "000004 ");
    queue(OPCOM_READ_REG, 0u, 0u, 0, 2, 0);
    pump();
    tool_page(OPCOM_TOOL_LOG);
    (void)tool_text("h");
    CHECK(s_tool.log_hex);
    CHECK(s_tool.raw_count > 0);
    CHECK_INT(tool_text("f"), OPCOM_TOOL_SAVE);
    CHECK_STR(s_tool.save_name, "OPCOM.LOG");
    CHECK(s_tool.save_length > 0u);
    memcpy(line, opcom_tool_buffer(NULL), 5u);
    line[5] = '\0';
    CHECK_STR(line, " > 50"); /* the P that was sent first */
    opcom_tool_saved(&s_tool, true);
    CHECK_STR(s_tool.detail, "OPCOM.LOG saved");
    (void)tool_key(RT_HOST_DELETE);
    CHECK_INT(s_tool.raw_count, 0);
    CHECK_INT(s_op.log_count, 0);
}

/* Log page, L: while "To file" is on, each new text line waits, with CR LF, for the program to
   append to OPCOM.LOG; off, nothing waits; a failed write turns it off. The PC append adds to
   the end of the file. */
static void test_tool_log_to_file(void)
{
    static char buf[16384];
    static App app;
    size_t length = 0u;
    const char *text = NULL;
    char back[64];
    FILE *file = NULL;

    tool_reset();
    tool_page(OPCOM_TOOL_LOG);
    CHECK(opcom_tool_draw(&s_tool, 24, 80, buf, sizeof buf) > 0u);
    CHECK(strstr(buf, "To file: off") != NULL);
    reply("P/", "000004 ");
    queue(OPCOM_READ_REG, 0u, 0u, 0, 2, 0);
    pump();
    (void)opcom_tool_log_text(&s_tool, &length);
    CHECK_INT((int)length, 0); /* off: nothing waits */
    (void)tool_text("l");
    CHECK(s_tool.log_to_file);
    CHECK(opcom_tool_draw(&s_tool, 24, 80, buf, sizeof buf) > 0u);
    CHECK(strstr(buf, "To file: on") != NULL);
    queue(OPCOM_READ_REG, 0u, 0u, 0, 2, 0);
    pump();
    text = opcom_tool_log_text(&s_tool, &length);
    CHECK_INT((int)length, (int)strlen("level 0 P = 000004\r\n"));
    CHECK(strncmp(text, "level 0 P = 000004\r\n", length) == 0);
    (void)opcom_tool_log_text(&s_tool, &length);
    CHECK_INT((int)length, 0); /* taken */
    opcom_tool_log_written(&s_tool, false);
    CHECK(!s_tool.log_to_file);
    CHECK_STR(s_tool.detail, "OPCOM.LOG could not be written");

    (void)remove(OPCOM_TOOL_LOG_FILE); /* in the folder the test runs in */
    CHECK_INT(app_host_opcom_log(&app, "one\r\n", 5u), 0);
    CHECK_INT(app_host_opcom_log(&app, "two\r\n", 5u), 0);
    file = fopen(OPCOM_TOOL_LOG_FILE, "rb");
    CHECK(file != NULL);
    if (file != NULL)
    {
        length = fread(back, 1u, sizeof back - 1u, file);
        back[length] = '\0';
        (void)fclose(file);
        CHECK_STR(back, "one\r\ntwo\r\n");
    }
    (void)remove(OPCOM_TOOL_LOG_FILE);
}

/* Files page: Return on File asks for the pick window; a picked BPUN loads slowly, word by
   word; a save reads memory and gives a BPUN to write. */
static void test_tool_files(void)
{
    static const uint8_t k_file[] = {'1',  '0',  '/',  '!',  0x00, 0x08, 0x00, 0x02,
                                     0x00, 0x05, 0x00, 0x06, 0x00, 0x0B, 0x00, 0x00};
    size_t cap = 0u;
    uint8_t *const buffer = opcom_tool_buffer(&cap);
    OpcomFile back;

    tool_reset();
    tool_page(OPCOM_TOOL_FILES);
    CHECK_INT(tool_key(RT_HOST_RETURN), OPCOM_TOOL_PICK);
    memcpy(buffer, k_file, sizeof k_file);
    opcom_tool_file(&s_tool, "TEST.BPN", (long)sizeof k_file);
    CHECK(s_tool.file_ok);
    CHECK_INT(s_tool.file.load, 010);
    CHECK_INT(s_tool.file.count, 2);
    reply("10/", "000000 ");
    reply("5\r", CRLF_HASH "000000 ");
    reply("11/", "000000 ");
    reply("6\r", CRLF_HASH "000000 ");
    (void)tool_key(RT_HOST_DOWN); /* [ upload ] */
    (void)tool_key(RT_HOST_RETURN);
    CHECK_INT(s_tool.job, 1);
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:08");
    pump();
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:08");
    CHECK_STR(s_sent, "10/5\r 11/6\r ");
    CHECK_INT(s_tool.job, 0);
    CHECK_STR(s_tool.detail, "loaded 2 words");
    /* save 0 to 1 as M.BPN */
    s_sent_len = 0u;
    s_sent[0] = '\0';
    reply("0<000001\r", CRLF_HASH "\r000000 /114631 031463 ");
    (void)tool_key(RT_HOST_DOWN); /* from 0 */
    (void)tool_key(RT_HOST_DOWN);
    (void)tool_text("1");
    (void)tool_key(RT_HOST_RETURN); /* to 1 */
    (void)tool_key(RT_HOST_DOWN);
    (void)tool_key(RT_HOST_RETURN); /* name */
    (void)tool_text("M.BPN");
    (void)tool_key(RT_HOST_RETURN);
    CHECK_STR(s_tool.save_as, "M.BPN");
    (void)tool_key(RT_HOST_DOWN);
    (void)tool_key(RT_HOST_RETURN); /* [ download ] */
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:09");
    pump();
    wait_ms(OPCOM_SETTLE_MS);
    CHECK_INT(opcom_tool_tick(&s_tool, s_now, "12:41:09"), OPCOM_TOOL_SAVE);
    CHECK_STR(s_tool.save_name, "M.BPN");
    CHECK_INT(opcom_file_parse(buffer, s_tool.save_length, &back), 0);
    CHECK_INT(back.count, 2);
    CHECK_INT(back.words[0], 0114631);
    CHECK(back.checksum == back.sum);
}

static char s_draw[16384]; /* what opcom_tool_draw gave */

/* The fake speed loader answers: ACK, the command, the words. */
static void loader_says(char command, const uint16_t *words, int count)
{
    uint8_t bytes[2 + (NDBOOT_REPLY_MAX * 3)];

    bytes[0] = NDBOOT_ACK;
    bytes[1] = (uint8_t)command;
    for (int i = 0; i < count; i++)
    {
        ndboot_encode(words[i], &bytes[2 + (3 * i)]);
    }
    opcom_feed(&s_op, bytes, 2u + (3u * (size_t)count));
}

static bool sent_frame(char command, const uint16_t *words, int count)
{
    uint8_t frame[NDBOOT_FRAME_MAX + 1];
    const size_t length = ndboot_frame(command, words, count, frame, NDBOOT_FRAME_MAX);

    frame[length] = 0u;
    return strstr(s_sent, (const char *)frame) != NULL;
}

/* Fast load with the speed loader already running: PING, the block, then "Start at" at
   once; Yes sends GO and the tool closes with a clean screen. */
static void test_tool_fast(void)
{
    static const uint8_t k_file[] = {'1',  '0',  '/',  '!',  0x00, 0x08, 0x00, 0x02,
                                     0x00, 0x05, 0x00, 0x06, 0x00, 0x0B, 0x00, 0x00};
    static const uint16_t k_ping[] = {1u, 0xF000u, 0xF233u};
    static const uint16_t k_block[] = {1u, 010u, 2u, 5u, 6u};
    static const uint16_t k_go[] = {010u};
    const uint16_t one[1] = {1u};

    tool_reset();
    s_tool.machine = OPCOM_TOOL_SPEED_LOADER;
    memcpy(opcom_tool_buffer(NULL), k_file, sizeof k_file);
    opcom_tool_file(&s_tool, "TEST.BPN", (long)sizeof k_file);
    tool_page(OPCOM_TOOL_FILES);
    (void)tool_key(RT_HOST_DOWN); /* [ upload ]: the loader runs, so it goes fast by itself */
    (void)tool_key(RT_HOST_RETURN);
    CHECK(sent_frame('P', NULL, 0));
    loader_says('P', k_ping, 3);
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:10");
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:10");
    CHECK(sent_frame('W', k_block, 5));
    loader_says('W', one, 1);
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:10");
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:10");
    /* the last block taken: no read back (the ND-120's loader did not answer it), the
       question comes at once, with the entry from the file's header */
    CHECK(strstr(s_sent, "\001R") == NULL);
    CHECK(s_tool.ask != 0); /* Start at 000010? */
    CHECK(opcom_tool_draw(&s_tool, 25, 80, s_draw, sizeof s_draw) > 0u);
    CHECK(strstr(s_draw, "Start at 000010?") != NULL);
    (void)tool_key(RT_HOST_LEFT); /* Yes */
    (void)tool_key(RT_HOST_RETURN);
    CHECK(sent_frame('G', k_go, 1));
    loader_says('G', k_go, 1);
    CHECK_INT(opcom_tool_tick(&s_tool, s_now, "12:41:11"), OPCOM_TOOL_LEAVE_CLEAR);
}

static void sent_clear(void)
{
    s_sent_len = 0u;
    s_sent[0] = '\0';
}

/* Up to the first field of the Files page, then Down to field n (0 [ choose file ],
   1 [ upload ], 2 from, 3 to, 4 name, 5 [ download ], 6 the speed loader line). */
static void files_field(int n)
{
    for (int i = 0; i < 8; i++)
    {
        (void)tool_key(RT_HOST_UP);
    }
    for (int i = 0; i < n; i++)
    {
        (void)tool_key(RT_HOST_DOWN);
    }
}

/* An upload of the small test file from the Files page; the machine state as the test set. */
static void fast_load_return(void)
{
    static const uint8_t k_file[] = {'1',  '0',  '/',  '!',  0x00, 0x08, 0x00, 0x02,
                                     0x00, 0x05, 0x00, 0x06, 0x00, 0x0B, 0x00, 0x00};

    memcpy(opcom_tool_buffer(NULL), k_file, sizeof k_file);
    opcom_tool_file(&s_tool, "TEST.BPN", (long)sizeof k_file);
    tool_page(OPCOM_TOOL_FILES);
    files_field(1); /* [ upload ] */
    (void)tool_key(RT_HOST_RETURN);
}

/* S on the Files page while the tool thinks the CPU is stopped but the loader runs: a PING goes
   first and is answered, so nothing is dumped through OPCOM and step 1 is skipped (ND-120,
   20 December 2026); nothing is sent after it. */
static void test_tool_fast_probe(void)
{
    static const uint16_t k_ping[] = {1u, 0xF000u, 0xF233u};

    tool_reset();
    tool_page(OPCOM_TOOL_FILES);
    (void)tool_text("s");
    CHECK(sent_frame('P', NULL, 0));
    sent_clear();
    loader_says('P', k_ping, 3);
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:10");
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:10");
    CHECK_INT(s_tool.machine, OPCOM_TOOL_SPEED_LOADER);
    CHECK(s_tool.f1_skipped);
    CHECK_INT(s_tool.job, 0);
    CHECK_INT((int)s_sent_len, 0); /* no dump through OPCOM, no block */
    CHECK_STR(s_tool.last_job, "speed loader running at 170000");
}

/* No loader answers the PING: the fingerprint is dumped through OPCOM; it is the loader, so it
   is started; after "170000!" the state is the speed loader's at once, and stays so when the
   PING then gets no answer; OPCOM pages are blocked. */
static void test_tool_fast_ping_silent(void)
{
    static OpcomFile loader;
    static uint8_t image[NDBOOT_IMAGE_BYTES];
    static char dump[256];

    memcpy(image, g_ndboot_image, sizeof image);
    CHECK_INT(opcom_file_parse(image, sizeof image, &loader), 0);
    (void)snprintf(dump, sizeof dump,
                   "\r\n170000 / %06o %06o %06o %06o %06o %06o %06o %06o \r\n"
                   "170010 / %06o %06o \r\n#",
                   (unsigned)loader.words[0], (unsigned)loader.words[1],
                   (unsigned)loader.words[2], (unsigned)loader.words[3],
                   (unsigned)loader.words[4], (unsigned)loader.words[5],
                   (unsigned)loader.words[6], (unsigned)loader.words[7],
                   (unsigned)loader.words[8], (unsigned)loader.words[9]);
    tool_reset();
    tool_page(OPCOM_TOOL_FILES);
    (void)tool_text("s"); /* start the speed loader */
    CHECK(sent_frame('P', NULL, 0));
    s_un_len = 0u; /* OPCOM answers no PING */
    s_typed_len = 0u;
    s_now += 2001u;
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:10");
    CHECK_INT(s_tool.machine, OPCOM_TOOL_STOPPED);
    reply("170000<170011\r", dump);
    reply("170000!", "");
    pump();
    wait_ms(OPCOM_SETTLE_MS);
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:10"); /* the loader is there: start it */
    pump();
    CHECK(strstr(s_sent, "170000!") != NULL);
    CHECK_INT(s_tool.machine, OPCOM_TOOL_SPEED_LOADER);
    s_now += 3001u; /* no banner */
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:11");
    s_now += 2001u; /* and no answer to the PING */
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:12");
    CHECK_INT(s_tool.job, 0);
    CHECK_INT(s_tool.machine, OPCOM_TOOL_SPEED_LOADER);
    CHECK_STR(s_tool.detail, "speed loader started, no answer to PING");
    (void)tool_key(RT_HOST_ESCAPE);
    while (s_tool.page != OPCOM_TOOL_REGISTERS)
    {
        (void)tool_key(RT_HOST_UP);
    }
    (void)tool_key(RT_HOST_RIGHT);
    CHECK(!s_tool.in_page);
    CHECK(s_tool.ask != 0); /* the warning box */
}

/* Del in a phase where nothing answers ends the fast load at once, the state kept. */
static void test_tool_fast_del(void)
{
    tool_reset();
    s_tool.machine = OPCOM_TOOL_SPEED_LOADER;
    fast_load_return();
    CHECK_INT(s_tool.job, 3); /* JOB_FAST, waiting for the PING */
    (void)tool_key(RT_HOST_DELETE);
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:10");
    CHECK_INT(s_tool.job, 0);
    CHECK_INT(s_tool.machine, OPCOM_TOOL_SPEED_LOADER);
    CHECK_STR(s_tool.detail, "fast load: cancelled");
    CHECK(!s_op.busy);
    CHECK_INT(s_op.queue_count, 0);
}

/* The fake speed loader refuses: NAK, the command, lastok (PROTOCOL.md 5A.5). */
static void loader_naks(char command, uint16_t lastok)
{
    uint8_t bytes[5];

    bytes[0] = NDBOOT_NAK;
    bytes[1] = (uint8_t)command;
    ndboot_encode(lastok, &bytes[2]);
    opcom_feed(&s_op, bytes, sizeof bytes);
}

/* One block at a time: a NAK sends the same block again, not the one after lastok; a block
   that gets no answer is sent again, and after five tries in a row the load ends with "no
   answer from the speed loader", the state still the speed loader's. */
static void test_tool_fast_resend_and_silent(void)
{
    static const uint16_t k_ping[] = {1u, 0xF000u, 0xF233u};

    tool_reset();
    s_tool.machine = OPCOM_TOOL_SPEED_LOADER;
    fast_load_return();
    loader_says('P', k_ping, 3);
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:10");
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:10");
    CHECK_INT(s_tool.f2_sent, 1);
    loader_naks('W', 7u); /* a lastok of an earlier transfer */
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:10");
    CHECK_INT(s_tool.f2_sent, 2);
    CHECK_INT(s_tool.f2_acked, 0);
    for (int i = 0; i < 5; i++)
    {
        s_now += 3001u;
        (void)opcom_tool_tick(&s_tool, s_now, "12:41:11");
    }
    CHECK_INT(s_tool.job, 0);
    CHECK_INT(s_tool.machine, OPCOM_TOOL_SPEED_LOADER);
    CHECK_STR(s_tool.detail, "no answer from the speed loader");
}

/* The fake speed loader's answer to a READ of count words from address, memory word i being
   value + i: ACK R, address, count, the words, the CRC (PROTOCOL.md 5A.3). Gives the bytes. */
static size_t loader_read_answer(uint16_t address, int count, uint16_t value, uint8_t *bytes)
{
    uint16_t w[NDBOOT_REPLY_MAX];

    w[0] = address;
    w[1] = (uint16_t)count;
    for (int i = 0; i < count; i++)
    {
        w[2 + i] = (uint16_t)(value + (unsigned)i);
    }
    w[2 + count] = ndboot_crc16(w, 2 + count);
    bytes[0] = NDBOOT_ACK;
    bytes[1] = (uint8_t)'R';
    for (int i = 0; i < (count + 3); i++)
    {
        ndboot_encode(w[i], &bytes[2 + (3 * i)]);
    }
    return 2u + (3u * ((size_t)count + 3u));
}

/* While the speed loader runs the Memory page reads with READ (128 words, one frame) and the
   words come on the page as they come, with the bar; Return reads one word with READ 1; a value
   and Return writes it with WRITE and reads it back. */
static void test_tool_loader_memory(void)
{
    static uint8_t bytes[2 + (NDBOOT_REPLY_MAX * 3)];
    static const uint16_t k_all[] = {0100u, 128u};
    static const uint16_t k_one[] = {0100u, 1u};
    static const uint16_t k_write[] = {1u, 0100u, 1u, 7u};
    const uint16_t one[1] = {1u};

    tool_reset();
    s_tool.machine = OPCOM_TOOL_SPEED_LOADER;
    s_tool.mem_base = 0100u;
    tool_page(OPCOM_TOOL_MEMORY);
    sent_clear();
    (void)tool_text(" ");
    CHECK(sent_frame('R', k_all, 2));
    CHECK(strstr(s_sent, "0100<") == NULL); /* nothing through OPCOM */
    const size_t length = loader_read_answer(0100u, 128, 01000u, bytes);

    opcom_feed(&s_op, bytes, 2u + (3u * 12u)); /* address, count and 10 words */
    (void)opcom_tool_tick(&s_tool, s_now, "12:42:00");
    CHECK(mem_known(9));
    CHECK(!mem_known(10));
    CHECK_INT(mem_word(9), 01011);
    CHECK_INT(opcom_tool_read_shown(&s_tool), 10);
    opcom_feed(&s_op, &bytes[38], length - 38u);
    (void)opcom_tool_tick(&s_tool, s_now, "12:42:00");
    CHECK(mem_known(127));
    CHECK_INT(mem_word(127), 01177);
    CHECK_INT(opcom_tool_read_shown(&s_tool), -1);
    CHECK_INT(s_tool.read[OPCOM_TOOL_MEMORY], OPCOM_TOOL_READ_AT);
    sent_clear();
    (void)tool_key(RT_HOST_RETURN);
    CHECK(sent_frame('R', k_one, 2));
    opcom_feed(&s_op, bytes, loader_read_answer(0100u, 1, 042u, bytes));
    (void)opcom_tool_tick(&s_tool, s_now, "12:42:01");
    CHECK_INT(mem_word(0), 042);
    sent_clear();
    (void)tool_text("7");
    (void)tool_key(RT_HOST_RETURN);
    CHECK(sent_frame('W', k_write, 4));
    loader_says('W', one, 1);
    (void)opcom_tool_tick(&s_tool, s_now, "12:42:02");
    CHECK(sent_frame('R', k_one, 2));
    opcom_feed(&s_op, bytes, loader_read_answer(0100u, 1, 7u, bytes));
    (void)opcom_tool_tick(&s_tool, s_now, "12:42:02");
    CHECK_INT(mem_word(0), 7);
    CHECK_INT(s_tool.lop, 0);
    CHECK_INT(s_tool.machine, OPCOM_TOOL_SPEED_LOADER);
}

/* A READ of the Code page that gets no answer: "no answer from the speed loader", the words
   unknown, the bar gone, the state still the speed loader's. */
static void test_tool_loader_read_silent(void)
{
    static const uint16_t k_code[] = {0200u, 15u};

    tool_reset();
    s_tool.machine = OPCOM_TOOL_SPEED_LOADER;
    s_tool.code_base = 0200u;
    tool_page(OPCOM_TOOL_CODE);
    sent_clear();
    (void)tool_text(" ");
    CHECK(sent_frame('R', k_code, 2));
    s_now += 10000u;
    (void)opcom_tool_tick(&s_tool, s_now, "12:42:10");
    CHECK_STR(s_tool.detail, "no answer from the speed loader");
    CHECK(!code_known(0));
    CHECK_INT(opcom_tool_read_shown(&s_tool), -1);
    CHECK_INT(s_tool.lop, 0);
    CHECK_INT(s_tool.machine, OPCOM_TOOL_SPEED_LOADER);
}

/* A download while the speed loader runs reads with READ, 128 words a frame, and gives the
   BPUN to write; nothing goes through OPCOM. */
static void test_tool_loader_download(void)
{
    static uint8_t bytes[2 + (NDBOOT_REPLY_MAX * 3)];
    static const uint16_t k_first[] = {0u, 128u};
    static const uint16_t k_second[] = {128u, 72u};
    OpcomFile back;

    tool_reset();
    s_tool.machine = OPCOM_TOOL_SPEED_LOADER;
    tool_page(OPCOM_TOOL_FILES);
    s_tool.save_from = 0u;
    s_tool.save_to = 199u;
    (void)snprintf(s_tool.save_as, sizeof s_tool.save_as, "D.BPN");
    files_field(5); /* [ download ]: the loader runs, so it reads with READ by itself */
    sent_clear();
    (void)tool_key(RT_HOST_RETURN);
    (void)opcom_tool_tick(&s_tool, s_now, "12:43:00");
    CHECK(sent_frame('R', k_first, 2));
    opcom_feed(&s_op, bytes, loader_read_answer(0u, 128, 01000u, bytes));
    (void)opcom_tool_tick(&s_tool, s_now, "12:43:00");
    CHECK_INT(s_tool.job_done, 128);
    /* the Files page shows the line both ways and the loader's last answer: two READ frames of
       11 bytes out, one answer of 11 + 3 * 128 bytes in */
    CHECK(opcom_tool_draw(&s_tool, 25, 80, s_draw, sizeof s_draw) > 0u);
    CHECK(strstr(s_draw, "Line: sent 22  received 395   last ACK R 000000") != NULL);
    CHECK(sent_frame('R', k_second, 2));
    opcom_feed(&s_op, bytes, loader_read_answer(128u, 72, 01200u, bytes));
    CHECK_INT(opcom_tool_tick(&s_tool, s_now, "12:43:01"), OPCOM_TOOL_SAVE);
    CHECK_STR(s_tool.save_name, "D.BPN");
    CHECK(strchr(s_sent, '\r') == NULL); /* no OPCOM command: those end with CR */
    CHECK_INT(opcom_file_parse(opcom_tool_buffer(NULL), s_tool.save_length, &back), 0);
    CHECK_INT(back.count, 200);
    CHECK_INT(back.words[0], 01000);
    CHECK_INT(back.words[199], 01307);
    CHECK(back.checksum == back.sum);
    CHECK_INT(s_tool.machine, OPCOM_TOOL_SPEED_LOADER);
}

/* Run from on the Debug page while the speed loader runs: GO to the address, and when the
   loader takes it the tool closes as after a start; Z sends nothing. A GO with no answer keeps
   the tool open and the state the speed loader's. */
static void test_tool_loader_go(void)
{
    static const uint16_t k_go[] = {04000u};

    tool_reset();
    s_tool.machine = OPCOM_TOOL_SPEED_LOADER;
    s_tool.run_from = 04000u;
    tool_page(OPCOM_TOOL_DEBUG);
    sent_clear();
    (void)tool_text("z");
    CHECK_INT((int)s_sent_len, 0);
    (void)tool_text("r");
    CHECK(sent_frame('G', k_go, 1));
    s_now += 3001u;
    CHECK_INT(opcom_tool_tick(&s_tool, s_now, "12:44:00"), OPCOM_TOOL_STAY);
    CHECK_STR(s_tool.detail, "no answer from the speed loader");
    CHECK_INT(s_tool.machine, OPCOM_TOOL_SPEED_LOADER);
    sent_clear();
    (void)tool_text("r");
    CHECK(sent_frame('G', k_go, 1));
    loader_says('G', k_go, 1);
    CHECK_INT(opcom_tool_tick(&s_tool, s_now, "12:44:01"), OPCOM_TOOL_LEAVE);
    CHECK(!mem_known(0));
}

/* A BPUN of `words` words, word i being i, loaded and started at load, put in the tool as
   the file to upload. */
static void big_file(int words, uint16_t load)
{
    size_t cap = 0u;
    uint8_t *const b = opcom_tool_buffer(&cap);
    size_t at = opcom_file_bpun_head(b, cap, load, (uint16_t)words, load);
    uint16_t sum = 0u;

    for (int i = 0; i < words; i++)
    {
        at = opcom_file_put_word(b, cap, at, (uint16_t)i);
        sum = (uint16_t)(sum + (unsigned)i);
    }
    at = opcom_file_bpun_tail(b, cap, at, sum);
    opcom_tool_file(&s_tool, "BIG.BPN", (long)at);
    CHECK(s_tool.file_ok);
    CHECK_INT(s_tool.file.count, words);
}

/* The speed loader line of the Files page: off with [ start ]; Return starts it (PING) and it
   then shows its version and address with [ stop ]; Return stops it (WAIT written and jumped
   to) and the tool stays open. There is no How field, and Left and Right do not leave the
   page (Ronny, 21 December 2026). */
static void test_tool_loader_button(void)
{
    static const uint16_t k_ping[] = {1u, 0xF000u, 0xF233u};
    static const uint16_t k_wait[] = {1u, 0171100u, 1u, 0151000u};
    static const uint16_t k_go[] = {0171100u};
    const uint16_t one[1] = {1u};

    tool_reset();
    tool_page(OPCOM_TOOL_FILES);
    (void)tool_key(RT_HOST_LEFT);
    (void)tool_key(RT_HOST_RIGHT);
    CHECK(s_tool.in_page);
    files_field(6);
    CHECK(opcom_tool_draw(&s_tool, 25, 80, s_draw, sizeof s_draw) > 0u);
    CHECK(strstr(s_draw, "Speed loader: off") != NULL);
    CHECK(strstr(s_draw, "[ start ]") != NULL);
    CHECK(strstr(s_draw, "How") == NULL);
    CHECK(strstr(s_draw, "UPLOAD") != NULL);
    CHECK(strstr(s_draw, "DOWNLOAD") != NULL);
    (void)tool_key(RT_HOST_RETURN);
    CHECK(sent_frame('P', NULL, 0));
    CHECK(opcom_tool_draw(&s_tool, 25, 80, s_draw, sizeof s_draw) > 0u);
    CHECK(strstr(s_draw, "Speed loader  start the speed loader") != NULL);
    loader_says('P', k_ping, 3);
    (void)opcom_tool_tick(&s_tool, s_now, "12:45:00");
    CHECK_INT(s_tool.machine, OPCOM_TOOL_SPEED_LOADER);
    CHECK_INT(s_tool.job, 0);
    CHECK(opcom_tool_draw(&s_tool, 25, 80, s_draw, sizeof s_draw) > 0u);
    CHECK(strstr(s_draw, "Speed loader: version 1 at 170000") != NULL);
    CHECK(strstr(s_draw, "[ stop ]") != NULL);
    CHECK(strstr(s_draw, "SPEED LOADER RUNNING") != NULL);
    CHECK(strstr(s_draw, "Speed loader at") == NULL); /* not twice */
    sent_clear();
    (void)tool_key(RT_HOST_RETURN);
    CHECK(sent_frame('W', k_wait, 4));
    loader_says('W', one, 1);
    (void)opcom_tool_tick(&s_tool, s_now, "12:45:01");
    CHECK(sent_frame('G', k_go, 1));
    loader_says('G', k_go, 1);
    CHECK_INT(opcom_tool_tick(&s_tool, s_now, "12:45:01"), OPCOM_TOOL_STAY);
    CHECK(s_tool.open);
    CHECK_INT(s_tool.machine, OPCOM_TOOL_STOPPED);
    CHECK_STR(s_tool.last_job, "speed loader stopped");
    CHECK(opcom_tool_draw(&s_tool, 25, 80, s_draw, sizeof s_draw) > 0u);
    CHECK(strstr(s_draw, "Speed loader: off") != NULL);
}

/* An upload of more than 512 words with the loader off: the page shows how long it would take
   slow, [ upload ] asks "Slow: about 0:18. Start the speed loader first?" (600 words at the
   30 ms estimate); Yes starts the loader and the upload then goes fast by itself. */
static void test_tool_slow_ask_yes(void)
{
    static const uint16_t k_ping[] = {1u, 0xF000u, 0xF233u};
    static uint16_t block[NDBOOT_BLOCK + 3];

    tool_reset();
    big_file(600, 01000u);
    tool_page(OPCOM_TOOL_FILES);
    files_field(1);
    CHECK(opcom_tool_draw(&s_tool, 25, 80, s_draw, sizeof s_draw) > 0u);
    CHECK(strstr(s_draw, "slow: about 0:18, speed loader is faster") != NULL);
    (void)tool_key(RT_HOST_RETURN);
    CHECK(s_tool.ask != 0);
    CHECK_INT(s_tool.job, 0);
    CHECK(opcom_tool_draw(&s_tool, 25, 80, s_draw, sizeof s_draw) > 0u);
    CHECK(strstr(s_draw, "Slow: about 0:18. Start the speed loader first?") != NULL);
    CHECK(s_tool.ask_yes);
    (void)tool_key(RT_HOST_RETURN); /* Yes */
    CHECK_INT(s_tool.ask, 0);
    CHECK(sent_frame('P', NULL, 0));
    loader_says('P', k_ping, 3);
    (void)opcom_tool_tick(&s_tool, s_now, "12:46:00");
    (void)opcom_tool_tick(&s_tool, s_now, "12:46:00");
    CHECK_INT(s_tool.machine, OPCOM_TOOL_SPEED_LOADER);
    block[0] = 1u;
    block[1] = 01000u;
    block[2] = NDBOOT_BLOCK;
    for (int i = 0; i < NDBOOT_BLOCK; i++)
    {
        block[3 + i] = (uint16_t)i;
    }
    CHECK(sent_frame('W', block, NDBOOT_BLOCK + 3));
    CHECK(strstr(s_sent, "1000/") == NULL); /* nothing deposited through OPCOM */
    CHECK(opcom_tool_draw(&s_tool, 25, 80, s_draw, sizeof s_draw) > 0u);
    CHECK(strstr(s_draw, "Upload  step 2 of 2  send") != NULL);
}

/* Cancel in the same box goes on slow, through OPCOM; a download of more than 512 words asks
   too, and Cancel there reads with dumps through OPCOM, Yes starts the loader and then reads
   with READ. */
static void test_tool_slow_ask_cancel(void)
{
    static const uint16_t k_ping[] = {1u, 0xF000u, 0xF233u};
    static const uint16_t k_first[] = {0u, 128u};

    tool_reset();
    big_file(600, 01000u);
    tool_page(OPCOM_TOOL_FILES);
    files_field(1);
    (void)tool_key(RT_HOST_RETURN);
    CHECK(s_tool.ask != 0);
    (void)tool_key(RT_HOST_RIGHT); /* Cancel */
    (void)tool_key(RT_HOST_RETURN);
    CHECK_INT(s_tool.ask, 0);
    CHECK_INT(s_tool.job, 1); /* JOB_SLOW */
    (void)opcom_tool_tick(&s_tool, s_now, "12:47:00");
    pump(); /* the fake echoes what is typed */
    CHECK(strstr(s_sent, "1000/") != NULL);
    CHECK(!sent_frame('P', NULL, 0));
    (void)tool_key(RT_HOST_DELETE); /* the words queued fail one by one: no answers */
    for (int i = 0; (i < 10) && (s_tool.job != 0); i++)
    {
        s_now += OPCOM_TIMEOUT_MS + 1u;
        opcom_tick(&s_op, s_now);
        (void)opcom_tool_tick(&s_tool, s_now, "12:47:01");
    }
    CHECK_INT(s_tool.job, 0);
    CHECK(s_tool.last_job[0] != '\0');

    /* a download of 1000 words: Cancel reads through OPCOM */
    tool_reset();
    tool_page(OPCOM_TOOL_FILES);
    s_tool.save_from = 0u;
    s_tool.save_to = 999u;
    (void)snprintf(s_tool.save_as, sizeof s_tool.save_as, "D.BPN");
    files_field(5);
    CHECK(opcom_tool_draw(&s_tool, 25, 80, s_draw, sizeof s_draw) > 0u);
    CHECK(strstr(s_draw, "slow: about 0:09, speed loader is faster") != NULL);
    (void)tool_key(RT_HOST_RETURN);
    CHECK(s_tool.ask != 0);
    (void)tool_key(RT_HOST_LEFT); /* Cancel */
    (void)tool_key(RT_HOST_RETURN);
    CHECK_INT(s_tool.job, 2); /* JOB_SAVE */

    /* the same with Yes: the loader is started, then the download reads with READ */
    tool_reset();
    tool_page(OPCOM_TOOL_FILES);
    s_tool.save_from = 0u;
    s_tool.save_to = 999u;
    (void)snprintf(s_tool.save_as, sizeof s_tool.save_as, "D.BPN");
    files_field(5);
    (void)tool_key(RT_HOST_RETURN);
    (void)tool_key(RT_HOST_RETURN); /* Yes */
    CHECK(sent_frame('P', NULL, 0));
    loader_says('P', k_ping, 3);
    (void)opcom_tool_tick(&s_tool, s_now, "12:48:00");
    (void)opcom_tool_tick(&s_tool, s_now, "12:48:00");
    CHECK_INT(s_tool.job, 5); /* JOB_LOADER_SAVE */
    CHECK(sent_frame('R', k_first, 2));
}

/* A command with no answer after a start: the top line says the CPU state is unknown. */
static void test_tool_state_unknown(void)
{
    tool_reset();
    queue(OPCOM_START, 020u, 0u, 0, 0, 0);
    pump();
    tool_page(OPCOM_TOOL_REGISTERS);
    (void)tool_text(" ");
    s_now += OPCOM_TIMEOUT_MS + 1u;
    opcom_tick(&s_op, s_now);
    CHECK_STR(s_tool.detail, "no answer, CPU state unknown (started)");
}

/* F12 while the speed loader runs: WAIT is written at 171100 and jumped to, then the tool
   leaves (spec "The machine states"). */
static void test_tool_stop_loader(void)
{
    static const uint16_t k_wait[] = {1u, 0171100u, 1u, 0151000u};
    static const uint16_t k_go[] = {0171100u};
    const uint16_t one[1] = {1u};

    tool_reset();
    s_tool.machine = OPCOM_TOOL_SPEED_LOADER;
    CHECK_INT(tool_key(RT_HOST_F1 + 11), OPCOM_TOOL_STAY);
    CHECK(sent_frame('W', k_wait, 4));
    loader_says('W', one, 1);
    (void)opcom_tool_tick(&s_tool, s_now, "12:41:12");
    CHECK(sent_frame('G', k_go, 1));
    loader_says('G', k_go, 1);
    CHECK_INT(opcom_tool_tick(&s_tool, s_now, "12:41:12"), OPCOM_TOOL_LEAVE);
    CHECK_INT(s_tool.machine, OPCOM_TOOL_STOPPED);
}

/* In the speed loader state a page it does not allow shows the warning box. */
static void test_tool_loader_warns(void)
{
    tool_reset();
    s_tool.machine = OPCOM_TOOL_SPEED_LOADER;
    (void)tool_key(RT_HOST_DOWN); /* Registers */
    (void)tool_key(RT_HOST_RIGHT);
    CHECK(!s_tool.in_page);
    CHECK(s_tool.ask != 0);
    (void)tool_key(RT_HOST_RETURN);
    CHECK_INT(s_tool.ask, 0);
}

/* F12 leaves at once from any page. */
static void test_tool_f12(void)
{
    tool_reset();
    tool_page(OPCOM_TOOL_CODE);
    CHECK_INT(tool_key(RT_HOST_F1 + 11), OPCOM_TOOL_LEAVE);
    CHECK(!s_tool.open);
}

/* PIL is STS bits 8-11 (nd100x cpu_types.h:642); ALD as OpcomAldDecoder.cs reads it, with the
   two values its comment names (021540 and 101560). */
static void test_tool_pil_and_ald(void)
{
    char text[64];

    CHECK_INT(opcom_tool_pil(0x0D00u), 13);
    CHECK_INT(opcom_tool_pil(0010051u), 0);
    opcom_tool_ald_text(021540u, text, sizeof text);
    CHECK_STR(text, "bootstrap from SMD disk 1540, load and run");
    opcom_tool_ald_text(0101560u, text, sizeof text);
    CHECK_STR(text, "BPUN from floppy 1 1560, load only");
    opcom_tool_ald_text(0u, text, sizeof text);
    CHECK_STR(text, "stop, no load");
}

/* ---- the one memory store (nd_memory.h) and the pages over it ---------------------------- */

static bool store_has(const NdMemory *mem, uint16_t address, uint16_t want)
{
    uint16_t value = 0u;

    return nd_memory_get(mem, address, &value) && (value == want);
}

/* put and get, unknown words, a range that wraps at 0177777, forget all, and the block filled
   least recently taken when all ND_MEMORY_BLOCKS are in use. */
static void test_nd_memory(void)
{
    static NdMemory mem;
    uint16_t value = 0123u;

    memset(&mem, 0, sizeof mem);
    CHECK_INT(sizeof mem, 4616); /* the RAM written in nd_memory.h */
    CHECK(!nd_memory_get(&mem, 0u, &value));
    CHECK_INT(value, 0123); /* left alone */
    nd_memory_put(&mem, 0100u, 7u);
    CHECK(store_has(&mem, 0100u, 7u));
    CHECK(!nd_memory_get(&mem, 0101u, NULL)); /* same block, not put */
    nd_memory_put(&mem, 0100u, 8u);           /* read again: overwrites */
    CHECK(store_has(&mem, 0100u, 8u));

    nd_memory_put(&mem, 0177776u, 1u);
    nd_memory_put(&mem, 0177777u, 2u);
    nd_memory_put(&mem, 0u, 3u);
    nd_memory_put(&mem, 1u, 4u);
    nd_memory_forget_range(&mem, 0177777u, 2u);
    CHECK(store_has(&mem, 0177776u, 1u));
    CHECK(!nd_memory_get(&mem, 0177777u, NULL));
    CHECK(!nd_memory_get(&mem, 0u, NULL));
    CHECK(store_has(&mem, 1u, 4u));
    nd_memory_forget_all(&mem);
    CHECK(!nd_memory_get(&mem, 1u, NULL));
    CHECK(!nd_memory_get(&mem, 0100u, NULL));

    /* every block in use; block 0 filled again, so block 1 is the oldest */
    for (unsigned b = 0u; b < (unsigned)ND_MEMORY_BLOCKS; b++)
    {
        nd_memory_put(&mem, (uint16_t)(b * ND_MEMORY_BLOCK_WORDS), (uint16_t)b);
    }
    nd_memory_put(&mem, 1u, 0777u);
    nd_memory_put(&mem, 0170000u, 5u);
    CHECK(store_has(&mem, 0170000u, 5u));
    CHECK(!nd_memory_get(&mem, ND_MEMORY_BLOCK_WORDS, NULL)); /* block 1 was taken */
    CHECK(store_has(&mem, 0u, 0u));
    CHECK(store_has(&mem, 1u, 0777u));
    CHECK(store_has(&mem, 2u * ND_MEMORY_BLOCK_WORDS, 2u));
}

/* A word read on the Memory page shows on the Code page with nothing sent, and the other way
   round. */
static void test_tool_pages_share_memory(void)
{
    tool_reset();
    tool_page(OPCOM_TOOL_MEMORY);
    reply("0/", "114631 ");
    (void)tool_key(RT_HOST_RETURN);
    pump();
    CHECK(mem_known(0));
    tool_page(OPCOM_TOOL_CODE);
    sent_clear();
    CHECK(code_known(0));
    CHECK(opcom_tool_draw(&s_tool, 24, 80, s_draw, sizeof s_draw) > 0u);
    CHECK(strstr(s_draw, "114631") != NULL);
    CHECK_INT(s_sent_len, 0);

    tool_reset();
    s_tool.code_base = 5u;
    tool_page(OPCOM_TOOL_CODE);
    reply("5/", "000777 ");
    (void)tool_key(RT_HOST_RETURN);
    pump();
    CHECK(code_known(0));
    tool_page(OPCOM_TOOL_MEMORY);
    sent_clear();
    CHECK(mem_known(5));
    CHECK_INT(mem_word(5), 0777);
    CHECK_INT(s_sent_len, 0);
}

/* A word written on the Memory page is known on the Code page as soon as the write is taken,
   before its read back has come (through the speed loader: WRITE, then READ). */
static void test_tool_write_shared(void)
{
    static const uint16_t k_write[] = {1u, 0100u, 1u, 7u};
    const uint16_t one[1] = {1u};

    tool_reset();
    s_tool.machine = OPCOM_TOOL_SPEED_LOADER;
    s_tool.mem_base = 0100u;
    s_tool.code_base = 0100u;
    tool_page(OPCOM_TOOL_MEMORY);
    sent_clear();
    (void)tool_text("7");
    (void)tool_key(RT_HOST_RETURN);
    CHECK(sent_frame('W', k_write, 4));
    CHECK(!code_known(0));
    loader_says('W', one, 1);
    (void)opcom_tool_tick(&s_tool, s_now, "12:49:00");
    CHECK_INT(s_tool.lop, 1); /* LOP_READ: the read back is out, no answer yet */
    tool_page(OPCOM_TOOL_CODE);
    CHECK(code_known(0));
    CHECK_INT(mem_word(0), 7);
}

/* A slow upload forgets the words of its range and keeps the others; each word it deposits is
   known once OPCOM took it. */
static void test_tool_upload_forgets_range(void)
{
    tool_reset();
    nd_memory_put(&s_tool.memory, 01000u, 042u);
    nd_memory_put(&s_tool.memory, 01003u, 043u);
    nd_memory_put(&s_tool.memory, 0500u, 044u);
    big_file(4, 01000u);
    tool_page(OPCOM_TOOL_FILES);
    files_field(1);
    (void)tool_key(RT_HOST_RETURN);
    CHECK_INT(s_tool.job, 1); /* JOB_SLOW */
    CHECK(!nd_memory_get(&s_tool.memory, 01000u, NULL));
    CHECK(!nd_memory_get(&s_tool.memory, 01003u, NULL));
    CHECK(store_has(&s_tool.memory, 0500u, 044u));
    reply("1000/", "000000 ");
    reply("0\r", CRLF_HASH "001001 ");
    (void)opcom_tool_tick(&s_tool, s_now, "12:50:00");
    pump();
    CHECK(store_has(&s_tool.memory, 01000u, 0u)); /* word 0 of big_file is 0 */
}

/* A fast upload: the words of a block are known once the loader took it. */
static void test_tool_fast_block_known(void)
{
    static const uint8_t k_file[] = {'1',  '0',  '/',  '!',  0x00, 0x08, 0x00, 0x02,
                                     0x00, 0x05, 0x00, 0x06, 0x00, 0x0B, 0x00, 0x00};
    static const uint16_t k_ping[] = {1u, 0xF000u, 0xF233u};
    static const uint16_t k_block[] = {1u, 010u, 2u, 5u, 6u};
    const uint16_t one[1] = {1u};

    tool_reset();
    s_tool.machine = OPCOM_TOOL_SPEED_LOADER;
    nd_memory_put(&s_tool.memory, 010u, 0777u);
    memcpy(opcom_tool_buffer(NULL), k_file, sizeof k_file);
    opcom_tool_file(&s_tool, "TEST.BPN", (long)sizeof k_file);
    tool_page(OPCOM_TOOL_FILES);
    (void)tool_key(RT_HOST_DOWN);
    (void)tool_key(RT_HOST_RETURN);
    CHECK(!nd_memory_get(&s_tool.memory, 010u, NULL)); /* its range forgotten */
    loader_says('P', k_ping, 3);
    (void)opcom_tool_tick(&s_tool, s_now, "12:51:00");
    (void)opcom_tool_tick(&s_tool, s_now, "12:51:00");
    CHECK(sent_frame('W', k_block, 5));
    CHECK(!nd_memory_get(&s_tool.memory, 010u, NULL)); /* sent, not yet taken */
    loader_says('W', one, 1);
    (void)opcom_tool_tick(&s_tool, s_now, "12:51:00");
    CHECK(store_has(&s_tool.memory, 010u, 5u));
    CHECK(store_has(&s_tool.memory, 011u, 6u));
}

/* The stop of the loader: WAIT is known at 171100 once taken; after the GO all is forgotten. */
static void test_tool_stop_wait_known(void)
{
    static const uint16_t k_go[] = {0171100u};
    const uint16_t one[1] = {1u};

    tool_reset();
    s_tool.machine = OPCOM_TOOL_SPEED_LOADER;
    (void)tool_key(RT_HOST_F1 + 11);
    loader_says('W', one, 1);
    (void)opcom_tool_tick(&s_tool, s_now, "12:52:00");
    CHECK(store_has(&s_tool.memory, 0171100u, 0151000u));
    loader_says('G', k_go, 1);
    (void)opcom_tool_tick(&s_tool, s_now, "12:52:00");
    CHECK(!nd_memory_get(&s_tool.memory, 0171100u, NULL));
}

/* The speed loader put in at 170000 through OPCOM: each word deposited is known once OPCOM
   took it. */
static void test_tool_loader_deposit_known(void)
{
    static OpcomFile loader;
    static uint8_t image[NDBOOT_IMAGE_BYTES];
    static char word0[16];

    memcpy(image, g_ndboot_image, sizeof image);
    CHECK_INT(opcom_file_parse(image, sizeof image, &loader), 0);
    (void)snprintf(word0, sizeof word0, "%o\r", (unsigned)loader.words[0]);
    tool_reset();
    tool_page(OPCOM_TOOL_FILES);
    (void)tool_text("s");
    s_un_len = 0u; /* OPCOM answers no PING */
    s_typed_len = 0u;
    s_now += 2001u;
    (void)opcom_tool_tick(&s_tool, s_now, "12:53:00");
    reply("170000<170011\r", "\r\n170000 / 000000 000000 000000 000000 000000 000000 000000 "
                             "000000 \r\n170010 / 000000 000000 \r\n#");
    reply("170000/", "000000 ");
    reply(word0, CRLF_HASH "170001 ");
    pump();
    wait_ms(OPCOM_SETTLE_MS);
    (void)opcom_tool_tick(&s_tool, s_now, "12:53:00"); /* not the loader: deposit it */
    pump();
    CHECK(strstr(s_sent, "170000/") != NULL);
    CHECK(store_has(&s_tool.memory, 0170000u, loader.words[0]));
}

/* Set P of level 0 as known (STS 0: level 0), as after the Debug page's reads. */
static void p_set(uint16_t p)
{
    s_tool.internal[1] = 0u; /* STS, examine code 1 */
    s_tool.internal_known[1] = true;
    s_tool.regs[0][2] = p;
    s_tool.regs_known[0][2] = true;
}

/* The Debug page shows the words around P from the one store: words read on the Memory page
   show there with nothing sent, and words the Debug page read show on the Memory page. */
static void test_tool_debug_shares_memory(void)
{
    tool_reset();
    p_set(0103u);
    nd_memory_put(&s_tool.memory, 0103u, 0123456u); /* as a read on the Memory page puts it */
    tool_page(OPCOM_TOOL_DEBUG);
    sent_clear();
    CHECK(opcom_tool_draw(&s_tool, 25, 80, s_draw, sizeof s_draw) > 0u);
    CHECK(strstr(s_draw, "000103  123456") != NULL);
    CHECK_INT(s_sent_len, 0);

    tool_reset();
    nd_memory_put(&s_tool.memory, 0103u, 0777u); /* known: Space still reads it again */
    tool_page(OPCOM_TOOL_DEBUG);
    reply("I1/", "000000 ");
    reply("I4/", "000000 ");
    reply("0<0RD\r", CRLF_HASH "\r"
                     "000000 /000051 177777 000103 170400 000011 073567 000001 000002 \r\n"
                     "000010 /");
    reply("100<000107\r", "\r\n000100 / 000001 000002 000003 000004 000005 000006 000007 "
                          "000010 \r\n#");
    (void)tool_text(" ");
    for (int i = 0; i < 4; i++)
    {
        pump();
        wait_ms(OPCOM_SETTLE_MS);
        (void)opcom_tool_tick(&s_tool, s_now, "12:54:00");
    }
    CHECK(strstr(s_sent, "100<000107\r") != NULL);
    s_tool.mem_base = 0100u;
    tool_page(OPCOM_TOOL_MEMORY);
    CHECK(mem_known(3));
    CHECK_INT(mem_word(3), 4);
}

/* Space reads the Memory and the Code page again although the store knows the words; the new
   values replace the old. */
static void test_tool_space_reads_again(void)
{
    tool_reset();
    nd_memory_put(&s_tool.memory, 0u, 1u);
    tool_page(OPCOM_TOOL_MEMORY);
    reply("0<000177\r", "\r\n000000 / 000011 000022 000033");
    (void)tool_text(" ");
    pump();
    (void)opcom_tool_tick(&s_tool, s_now, "12:55:00"); /* the words come in as they arrive */
    CHECK(strstr(s_sent, "0<000177\r") != NULL);
    CHECK_INT(mem_word(0), 011);

    tool_reset();
    nd_memory_put(&s_tool.memory, 0u, 1u);
    tool_page(OPCOM_TOOL_CODE);
    reply("0<000016\r", "\r\n000000 / 000044 000055 000066");
    (void)tool_text(" ");
    pump();
    (void)opcom_tool_tick(&s_tool, s_now, "12:55:00"); /* the words come in as they arrive */
    CHECK(strstr(s_sent, "0<000016\r") != NULL);
    CHECK_INT(mem_word(0), 044);
}

/* A console line and a step forget every word: the tool cannot tell what they changed. */
static void test_tool_console_and_step_forget(void)
{
    tool_reset();
    nd_memory_put(&s_tool.memory, 0u, 1u);
    tool_page(OPCOM_TOOL_CONSOLE);
    (void)tool_text("0/");
    (void)tool_key(RT_HOST_RETURN);
    CHECK(!nd_memory_get(&s_tool.memory, 0u, NULL));

    tool_reset();
    nd_memory_put(&s_tool.memory, 0u, 1u);
    tool_page(OPCOM_TOOL_DEBUG);
    reply("Z\r", CRLF_HASH);
    (void)tool_text("z");
    pump();
    CHECK(!nd_memory_get(&s_tool.memory, 0u, NULL));
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"two_register_reads", test_two_register_reads},
        {"memory_reads", test_memory_reads},
        {"memory_write", test_memory_write},
        {"register_write", test_register_write},
        {"deposit_while_running", test_deposit_while_running},
        {"stop_and_step", test_stop_and_step},
        {"macl", test_macl},
        {"rejected", test_rejected},
        {"start", test_start},
        {"memory_dump", test_memory_dump},
        {"register_dump", test_register_dump},
        {"register_dump_two_levels", test_register_dump_two_levels},
        {"internal_dump", test_internal_dump},
        {"internal_dump_sixteen", test_internal_dump_sixteen},
        {"internal_read_write", test_internal_read_write},
        {"break", test_break},
        {"done_callback", test_done_callback},
        {"watchdog", test_watchdog},
        {"parity", test_parity},
        {"bad_commands", test_bad_commands},
        {"tool_reads_nothing_by_itself", test_tool_reads_nothing_by_itself},
        {"tool_no_answer", test_tool_no_answer},
        {"tool_read_bar", test_tool_read_bar},
        {"tool_log_and_console_keys", test_tool_log_and_console_keys},
        {"tool_scratch_bar", test_tool_scratch_bar},
        {"tool_live_values", test_tool_live_values},
        {"tool_int_pages", test_tool_int_pages},
        {"tool_scratch_and_internal", test_tool_scratch_and_internal},
        {"tool_code_instructions", test_tool_code_instructions},
        {"row_keeps_its_box", test_row_keeps_its_box},
        {"tool_step", test_tool_step},
        {"tool_run_closes", test_tool_run_closes},
        {"tool_memory_edit", test_tool_memory_edit},
        {"tool_f12", test_tool_f12},
        {"iox_write", test_iox_write},
        {"boot", test_boot},
        {"tool_iox", test_tool_iox},
        {"tool_boot", test_tool_boot},
        {"tool_console", test_tool_console},
        {"tool_log", test_tool_log},
        {"tool_log_to_file", test_tool_log_to_file},
        {"bpun_parse", test_bpun_parse},
        {"aout_parse", test_aout_parse},
        {"bpun_write", test_bpun_write},
        {"tool_files", test_tool_files},
        {"ndboot_frames", test_ndboot_frames},
        {"ndboot_reply", test_ndboot_reply},
        {"ndboot_image", test_ndboot_image},
        {"tool_fast", test_tool_fast},
        {"tool_loader_button", test_tool_loader_button},
        {"tool_slow_ask_yes", test_tool_slow_ask_yes},
        {"tool_slow_ask_cancel", test_tool_slow_ask_cancel},
        {"tool_fast_probe", test_tool_fast_probe},
        {"tool_fast_ping_silent", test_tool_fast_ping_silent},
        {"tool_fast_del", test_tool_fast_del},
        {"tool_fast_resend_and_silent", test_tool_fast_resend_and_silent},
        {"tool_loader_memory", test_tool_loader_memory},
        {"tool_loader_read_silent", test_tool_loader_read_silent},
        {"tool_loader_download", test_tool_loader_download},
        {"tool_loader_go", test_tool_loader_go},
        {"tool_state_unknown", test_tool_state_unknown},
        {"tool_stop_loader", test_tool_stop_loader},
        {"tool_loader_warns", test_tool_loader_warns},
        {"tool_esc_stays", test_tool_esc_stays},
        {"tool_pil_and_ald", test_tool_pil_and_ald},
        {"nd_memory", test_nd_memory},
        {"tool_pages_share_memory", test_tool_pages_share_memory},
        {"tool_write_shared", test_tool_write_shared},
        {"tool_upload_forgets_range", test_tool_upload_forgets_range},
        {"tool_fast_block_known", test_tool_fast_block_known},
        {"tool_stop_wait_known", test_tool_stop_wait_known},
        {"tool_loader_deposit_known", test_tool_loader_deposit_known},
        {"tool_debug_shares_memory", test_tool_debug_shares_memory},
        {"tool_space_reads_again", test_tool_space_reads_again},
        {"tool_console_and_step_forget", test_tool_console_and_step_forget},
    };

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}
