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
    const OpcomCommand c = {kind, address, value, level, reg, count, 0, 0};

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

/* RegisterWriteCompletesOnTheHashAfterCr. */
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
    OpcomCommand c = {OPCOM_DUMP_REGS, 0u, 0u, 0, 0, 0, 1, 0};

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

/* InternalRegisterDumpCompletesAfterFifteenValues (replay tests), verbatim. */
static void test_internal_dump(void)
{
    fake_reset();
    reply("IRD\r", CRLF_HASH "\r"
                   "000000 /140000 010051 000000 041361 153612 000000 000000 000000 \r\n"
                   "000010 /000014 000001 020500 036000 051766 000000 000000 ");
    queue(OPCOM_DUMP_INTERNAL, 0u, 0u, 0, 0, 0);
    pump();
    CHECK_INT(s_op.state, OPCOM_STATE_DRAIN); /* counted to fifteen */
    wait_ms(OPCOM_SETTLE_MS);
    CHECK_INT(s_op.done, 1);
    CHECK(s_op.last_ok);
    CHECK_INT(s_op.internal[0], 0140000); /* PANS */
    CHECK_INT(s_op.internal[1], 0010051); /* STS */
    CHECK_INT(s_op.internal[10], 0020500); /* ALD */
    CHECK_INT(s_op.internal[12], 0051766); /* PCR */
    CHECK_INT(s_op.state, OPCOM_STATE_IDLE);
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
    reply("1560\r", CRLF_HASH);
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
    OpcomCommand c = {OPCOM_DUMP_MEMORY, 0u, 0u, 0, 0, 2, 0, 42};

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
    const OpcomCommand reg = {OPCOM_READ_REG, 0u, 0u, 0, 8, 0, 0, 0};
    const OpcomCommand level = {OPCOM_DUMP_REGS, 0u, 0u, 16, 0, 0, 0, 0};
    const OpcomCommand internal = {OPCOM_READ_INTERNAL, 0u, 0u, 0, OPCOM_INTERNALS, 0, 0, 0};
    const OpcomCommand last = {OPCOM_DUMP_REGS, 0u, 0u, 0, 0, 0, OPCOM_LEVELS, 0};
    const OpcomCommand dump = {OPCOM_DUMP_MEMORY, 0u, 0u, 0, 0, OPCOM_DUMP_MAX + 1, 0, 0};

    fake_reset();
    CHECK_INT(opcom_queue(&s_op, &reg), -1);
    CHECK_INT(opcom_queue(&s_op, &level), -1);
    CHECK_INT(opcom_queue(&s_op, &dump), -1);
    CHECK_INT(opcom_queue(&s_op, &internal), -1);
    CHECK_INT(opcom_queue(&s_op, &last), -1);
    CHECK_INT(opcom_queue(NULL, &reg), -1);
    CHECK_STR(s_sent, "");
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"two_register_reads", test_two_register_reads},
        {"memory_reads", test_memory_reads},
        {"memory_write", test_memory_write},
        {"register_write", test_register_write},
        {"stop_and_step", test_stop_and_step},
        {"macl", test_macl},
        {"rejected", test_rejected},
        {"start", test_start},
        {"memory_dump", test_memory_dump},
        {"register_dump", test_register_dump},
        {"register_dump_two_levels", test_register_dump_two_levels},
        {"internal_dump", test_internal_dump},
        {"internal_read_write", test_internal_read_write},
        {"break", test_break},
        {"done_callback", test_done_callback},
        {"watchdog", test_watchdog},
        {"parity", test_parity},
        {"bad_commands", test_bad_commands},
    };

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}
