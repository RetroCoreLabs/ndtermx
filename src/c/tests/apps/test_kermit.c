/*
 * test_kermit.c - the Kermit engine (kermit.h): checks, quoting, parameters, packets, whole
 * transfers between two engines, a packet lost and a packet spoilt on the way, and the Send-Init
 * auto-detect. Ported from the C# tests in RetroTerm.Core.Protocols.Kermit.Tests.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "test_support.h"

#include <stdio.h>
#include <string.h>

#include "kermit.h"

#define FILE_MAX  65536 /* bytes a test file may have */
#define QUEUE_MAX 65536 /* bytes waiting on one direction of the line */
#define NAME_MAX_ 64

/* ------------------------------------------------------------------------------------------ */
/* A side of the line: a file kept in memory (MemoryFileHandler in the C# tests) and the bytes  */
/* the engine wrote, waiting to be carried to the other side.                                  */
/* ------------------------------------------------------------------------------------------ */

typedef struct
{
    char send_name[NAME_MAX_];
    const uint8_t *send_data;
    uint32_t send_size;
    bool open_for_read;

    char got_name[NAME_MAX_];
    uint8_t got[FILE_MAX];
    size_t got_length;
    bool open_for_write;

    uint8_t queue[QUEUE_MAX];
    size_t queue_length;
    bool strip_high; /* a 7-bit line: bit 7 lost on the way (Kermit7BitChannelTests.cs) */
    int packets;     /* packets written to the line */
    bool error_sent; /* an E packet was written */

    char started[NAME_MAX_];
    char completed[NAME_MAX_];
    bool transfer_done;
    char error[128];
} Side;

static Side s_a;
static Side s_b;
static Kermit s_ka;
static Kermit s_kb;

static void side_send(void *context, const uint8_t *bytes, size_t length)
{
    Side *s = context;

    if ((length > 3u) && ((bytes[3] & 0x7Fu) == KERMIT_TYPE_ERROR))
    {
        s->error_sent = true;
    }
    s->packets++;
    for (size_t i = 0u; (i < length) && (s->queue_length < QUEUE_MAX); i++)
    {
        s->queue[s->queue_length++] = s->strip_high ? (uint8_t)(bytes[i] & 0x7Fu) : bytes[i];
    }
}

static bool side_open_read(void *context, const char *name, uint32_t *size)
{
    Side *s = context;

    if (strcmp(name, s->send_name) != 0)
    {
        return false;
    }
    s->open_for_read = true;
    *size = s->send_size;
    return true;
}

static int side_read(void *context, uint32_t offset, uint8_t *buffer, size_t cap)
{
    Side *s = context;

    if (!s->open_for_read || (offset >= s->send_size))
    {
        return 0;
    }
    size_t n = s->send_size - offset;
    n = (n < cap) ? n : cap;
    memcpy(buffer, &s->send_data[offset], n);
    return (int)n;
}

static bool side_open_write(void *context, const char *name)
{
    Side *s = context;

    (void)snprintf(s->got_name, sizeof s->got_name, "%s", name);
    s->got_length = 0u;
    s->open_for_write = true;
    return true;
}

static void side_write(void *context, const uint8_t *data, size_t length)
{
    Side *s = context;

    if (s->open_for_write && ((s->got_length + length) <= FILE_MAX))
    {
        memcpy(&s->got[s->got_length], data, length);
        s->got_length += length;
    }
}

static void side_close(void *context)
{
    Side *s = context;

    s->open_for_read = false;
    s->open_for_write = false;
}

static void side_started(void *context, const char *name)
{
    Side *s = context;
    (void)snprintf(s->started, sizeof s->started, "%s", name);
}

static void side_completed(void *context, const char *name)
{
    Side *s = context;
    (void)snprintf(s->completed, sizeof s->completed, "%s", name);
}

static void side_done(void *context)
{
    ((Side *)context)->transfer_done = true;
}

static void side_error(void *context, const char *message)
{
    Side *s = context;
    (void)snprintf(s->error, sizeof s->error, "%s", message);
}

static KermitCallbacks callbacks_for(Side *s)
{
    KermitCallbacks cb;

    memset(&cb, 0, sizeof cb);
    cb.context = s;
    cb.send = side_send;
    cb.open_read = side_open_read;
    cb.read = side_read;
    cb.open_write = side_open_write;
    cb.write = side_write;
    cb.close = side_close;
    cb.file_starting = side_started;
    cb.file_completed = side_completed;
    cb.transfer_completed = side_done;
    cb.error = side_error;
    return cb;
}

/* What happens to the sender's packets on the way: the packet number given (counted from 1 for
 * the first D packet) is dropped or has one byte changed, once. */
typedef enum
{
    FAULT_NONE,
    FAULT_DROP,
    FAULT_SPOIL,
    FAULT_REPEAT /* the packet arrives twice, as when the sender repeats it after a lost ACK */
} Fault;

static Fault s_fault;
static int s_fault_data_packet;
static int s_data_packets_seen;

/* Carries the queue of from to the engine to, applying the fault to the first D packet that
 * matches. The queue holds whole packets, as each send call writes one. */
static void carry(Side *from, Kermit *to, uint32_t now)
{
    if (from->queue_length == 0u)
    {
        return;
    }
    if ((from == &s_a) && (s_fault != FAULT_NONE) && (from->queue[3] == KERMIT_TYPE_DATA))
    {
        s_data_packets_seen++;
        if (s_data_packets_seen == s_fault_data_packet)
        {
            if (s_fault == FAULT_DROP)
            {
                from->queue_length = 0u;
                s_fault = FAULT_NONE;
                return;
            }
            if (s_fault == FAULT_REPEAT)
            {
                const size_t len = from->queue_length;
                from->queue_length = 0u;
                s_fault = FAULT_NONE;
                kermit_feed(to, from->queue, len, now);
                kermit_feed(to, from->queue, len, now);
                return;
            }
            from->queue[4] ^= 0x01u; /* a data byte: the check no longer matches */
            s_fault = FAULT_NONE;
        }
    }
    const size_t n = from->queue_length;
    from->queue_length = 0u;
    kermit_feed(to, from->queue, n, now);
}

/* RunExchangeLoop of the C# tests, with a clock: when no side has anything to say, time moves
 * on 1 s so the timeouts of kermit_poll can fire. */
static void run_exchange(int max_rounds)
{
    uint32_t now = 1000u;

    for (int round = 0; round < max_rounds; round++)
    {
        carry(&s_a, &s_kb, now);
        carry(&s_b, &s_ka, now);
        if (kermit_is_done(&s_ka) && kermit_is_done(&s_kb))
        {
            break;
        }
        if ((s_a.queue_length == 0u) && (s_b.queue_length == 0u))
        {
            now += 1000u;
            kermit_poll(&s_ka, now);
            kermit_poll(&s_kb, now);
        }
    }
}

/* A sends name/data to B. B is a receiver, or a server. */
static void run_transfer(const char *name, const uint8_t *data, size_t length,
                         const KermitOptions *opt_a, const KermitOptions *opt_b, bool strip_high,
                         bool server)
{
    memset(&s_a, 0, sizeof s_a);
    memset(&s_b, 0, sizeof s_b);
    (void)snprintf(s_a.send_name, sizeof s_a.send_name, "%s", name);
    s_a.send_data = data;
    s_a.send_size = (uint32_t)length;
    s_a.strip_high = strip_high;
    s_b.strip_high = strip_high;

    KermitCallbacks cb_a = callbacks_for(&s_a);
    KermitCallbacks cb_b = callbacks_for(&s_b);
    CHECK_INT(kermit_init(&s_ka, opt_a, &cb_a), 0);
    CHECK_INT(kermit_init(&s_kb, opt_b, &cb_b), 0);
    if (server)
    {
        CHECK_INT(kermit_begin_serve(&s_kb, 1000u), 0);
    }
    else
    {
        CHECK_INT(kermit_begin_receive(&s_kb, 1000u), 0);
    }
    CHECK_INT(kermit_begin_send(&s_ka, name, 1000u), 0);
    run_exchange(5000);
}

static bool received_equals(const uint8_t *data, size_t length)
{
    return (s_b.got_length == length) && ((length == 0u) || (memcmp(s_b.got, data, length) == 0));
}

static uint8_t s_file[FILE_MAX];

/* ------------------------------------------------------------------------------------------ */
/* KermitConstTests.cs and KermitChecksumTests.cs                                              */
/* ------------------------------------------------------------------------------------------ */

static void test_primitives(void)
{
    CHECK_INT(kermit_tochar(0), ' ');
    CHECK_INT(kermit_tochar(13), '-');
    CHECK_INT(kermit_tochar(63), '_');
    CHECK_INT(kermit_tochar(94), '~');
    CHECK_INT(kermit_unchar('_'), 63);
    for (int i = 0; i <= 94; i++)
    {
        CHECK_INT(kermit_unchar(kermit_tochar(i)), i);
    }
    CHECK_INT(kermit_ctl(0x0D), 'M');
    CHECK_INT(kermit_ctl('M'), 0x0D);
    CHECK_INT(kermit_ctl(127), '?');
    CHECK_INT(kermit_ctl('?'), 127);
    CHECK_INT(kermit_even_parity(0x00u), 0x00);
    CHECK_INT(kermit_even_parity(0x01u), 0x81);
    CHECK_INT(kermit_even_parity(0x03u), 0x03);
    CHECK_INT(kermit_even_parity(0x07u), 0x87);
    for (int i = 0; i < 128; i++)
    {
        int bits = 0;
        for (unsigned v = kermit_even_parity((uint8_t)i); v != 0u; v >>= 1u)
        {
            bits += (int)(v & 0x01u);
        }
        CHECK_INT(bits & 1, 0);
    }
}

static void test_checks(void)
{
    static const uint8_t k_one[] = {100};
    static const uint8_t k_s[] = {35, 32, 83};
    static const uint8_t k_ff[] = {0xFF, 0xFF, 0xFF, 0xFF};
    static const uint8_t k_a[] = {'A'};
    static const uint8_t k_123[] = {1, 2, 3};
    static const uint8_t k_124[] = {1, 2, 4};
    uint8_t ramp[256];

    for (int i = 0; i < 256; i++)
    {
        ramp[i] = (uint8_t)i;
    }
    CHECK_INT(kermit_check1(NULL, 0u), 0);
    CHECK_INT(kermit_check1(k_one, 1u), 37);
    CHECK_INT(kermit_check1(k_s, 3u), 24);
    CHECK(kermit_check1(ramp, 200u) <= 63);
    CHECK_INT(kermit_check2(k_ff, 4u), 1020);
    CHECK_INT(kermit_check3(NULL, 0u), 0);
    CHECK(kermit_check3(k_a, 1u) != 0);
    CHECK(kermit_check3(ramp, 256u) <= 0xFFFF);
    CHECK(kermit_check3(k_123, 3u) != kermit_check3(k_124, 3u));
}

/* ------------------------------------------------------------------------------------------ */
/* KermitEncodingTests.cs                                                                      */
/* ------------------------------------------------------------------------------------------ */

static int enc1(uint8_t b, bool use_8bit, uint8_t *out, size_t *consumed)
{
    return kermit_encode(&b, 1u, out, 16u, '#', '&', use_8bit, consumed);
}

static void test_encode(void)
{
    static const uint8_t k_three[] = {'A', 0x0D, 'B'};
    uint8_t out[16];
    size_t used = 0u;

    CHECK_INT(enc1('A', false, out, &used), 1);
    CHECK_INT(out[0], 'A');
    CHECK_INT(enc1(0x0D, false, out, &used), 2);
    CHECK(used == 1u);
    CHECK((out[0] == '#') && (out[1] == 'M'));
    CHECK_INT(enc1(0x00, false, out, &used), 2);
    CHECK((out[0] == '#') && (out[1] == '@'));
    CHECK_INT(enc1(0x7F, false, out, &used), 2);
    CHECK((out[0] == '#') && (out[1] == '?'));
    CHECK_INT(enc1('#', false, out, &used), 2);
    CHECK((out[0] == '#') && (out[1] == '#'));
    CHECK_INT(enc1(0xC1, true, out, &used), 2);
    CHECK((out[0] == '&') && (out[1] == 'A'));
    CHECK_INT(enc1(0x8D, true, out, &used), 3);
    CHECK((out[0] == '&') && (out[1] == '#') && (out[2] == 'M'));
    CHECK_INT(enc1('&', true, out, &used), 2);
    CHECK((out[0] == '#') && (out[1] == '&'));
    /* 'A' and CR take 3; 'B' would make 4. */
    CHECK_INT(kermit_encode(k_three, 3u, out, 3u, '#', '&', false, &used), 3);
    CHECK(used == 2u);
    CHECK_INT(kermit_encode(NULL, 0u, out, 16u, '#', '&', false, &used), 0);
}

static void test_decode(void)
{
    uint8_t out[16];

    CHECK_INT(kermit_decode((const uint8_t *)"A", 1u, out, sizeof out, '#', '&', false), 1);
    CHECK_INT(out[0], 'A');
    CHECK_INT(kermit_decode((const uint8_t *)"#M", 2u, out, sizeof out, '#', '&', false), 1);
    CHECK_INT(out[0], 0x0D);
    CHECK_INT(kermit_decode((const uint8_t *)"#?", 2u, out, sizeof out, '#', '&', false), 1);
    CHECK_INT(out[0], 0x7F);
    CHECK_INT(kermit_decode((const uint8_t *)"##", 2u, out, sizeof out, '#', '&', false), 1);
    CHECK_INT(out[0], '#');
    CHECK_INT(kermit_decode((const uint8_t *)"&A", 2u, out, sizeof out, '#', '&', true), 1);
    CHECK_INT(out[0], 0xC1);
    CHECK_INT(kermit_decode((const uint8_t *)"&#M", 3u, out, sizeof out, '#', '&', true), 1);
    CHECK_INT(out[0], 0x8D);
    CHECK_INT(kermit_decode((const uint8_t *)"#&", 2u, out, sizeof out, '#', '&', true), 1);
    CHECK_INT(out[0], '&');
}

static void test_round_trip(void)
{
    uint8_t raw[256];
    uint8_t wire[1024];
    uint8_t back[1024];
    size_t used = 0u;

    for (int i = 0; i < 256; i++)
    {
        raw[i] = (uint8_t)i;
    }
    for (int mode = 0; mode < 2; mode++)
    {
        const bool use_8bit = (mode == 1);
        const int n = kermit_encode(raw, 256u, wire, sizeof wire, '#', '&', use_8bit, &used);
        CHECK(used == 256u);
        CHECK_INT(kermit_decode(wire, (size_t)n, back, sizeof back, '#', '&', use_8bit), 256);
        CHECK(memcmp(raw, back, 256u) == 0);
        if (use_8bit)
        {
            for (int i = 0; i < n; i++)
            {
                CHECK(wire[i] < 0x80u);
            }
        }
    }
}

/* ------------------------------------------------------------------------------------------ */
/* KermitParametersTests.cs                                                                    */
/* ------------------------------------------------------------------------------------------ */

static void test_params(void)
{
    KermitParams p;
    KermitParams q;
    KermitOptions o;
    uint8_t buf[16];
    uint8_t prefix = 0u;

    kermit_params_default(&p);
    CHECK_INT(kermit_params_encode(&p, buf), 9);
    CHECK((buf[0] == kermit_tochar(80)) && (buf[1] == kermit_tochar(8)));
    CHECK((buf[2] == kermit_tochar(0)) && (buf[3] == '@') && (buf[4] == kermit_tochar(13)));
    CHECK((buf[5] == '#') && (buf[6] == 'Y') && (buf[7] == '1') && (buf[8] == ' '));

    p.max_packet_length = 90;
    p.timeout = 10;
    p.eighth_bit_quote = '&';
    p.repeat_prefix = '~';
    (void)kermit_params_encode(&p, buf);
    kermit_params_default(&q);
    kermit_params_decode(&q, buf, 9u);
    CHECK_INT(q.max_packet_length, 90);
    CHECK_INT(q.timeout, 10);
    CHECK_INT(q.end_of_line, 13);
    CHECK_INT(q.eighth_bit_quote, '&');
    CHECK_INT(q.repeat_prefix, '~');

    kermit_params_default(&q);
    buf[0] = kermit_tochar(80);
    buf[1] = kermit_tochar(5);
    buf[2] = kermit_tochar(0);
    kermit_params_decode(&q, buf, 3u);
    CHECK_INT(q.timeout, 5);
    CHECK_INT(q.end_of_line, KERMIT_DEFAULT_EOL);
    CHECK_INT(q.control_quote, '#');

    kermit_options_default(&o);
    o.max_receive_packet_size = 90;
    o.timeout = 10;
    o.parity = KERMIT_PARITY_EVEN;
    kermit_params_from_options(&p, &o);
    CHECK_INT(p.max_packet_length, 90);
    CHECK_INT(p.eighth_bit_quote, '&');
    kermit_options_default(&o);
    kermit_params_from_options(&p, &o);
    CHECK_INT(p.eighth_bit_quote, 'N');

    CHECK(kermit_negotiate_8bit('Y', 'Y', &prefix) && (prefix == '&'));
    CHECK(!kermit_negotiate_8bit('Y', 'N', &prefix));
    CHECK(kermit_negotiate_8bit('Y', '&', &prefix) && (prefix == '&'));
    CHECK(kermit_negotiate_8bit('&', '&', &prefix) && (prefix == '&'));
    CHECK(!kermit_negotiate_8bit('&', '~', &prefix));
}

/* ------------------------------------------------------------------------------------------ */
/* KermitEngineTests.cs BuildPacket and Cancel                                                 */
/* ------------------------------------------------------------------------------------------ */

static void test_build_packet(void)
{
    uint8_t buf[128];

    memset(&s_a, 0, sizeof s_a);
    KermitCallbacks cb = callbacks_for(&s_a);
    CHECK_INT(kermit_init(&s_ka, NULL, &cb), 0);
    CHECK_INT(kermit_build_packet(&s_ka, buf, sizeof buf, 0u, 'D', (const uint8_t *)"Hi", 2u), 8);
    CHECK_INT(buf[0], KERMIT_SOH);
    CHECK_INT(buf[1], kermit_tochar(5));
    CHECK_INT(buf[2], kermit_tochar(0));
    CHECK_INT(buf[3], 'D');
    CHECK((buf[4] == 'H') && (buf[5] == 'i'));
    CHECK_INT(buf[6], kermit_tochar(kermit_check1(&buf[1], 5u)));
    CHECK_INT(buf[7], KERMIT_DEFAULT_EOL);
}

static void test_cancel(void)
{
    static const uint8_t k_data[] = {1, 2, 3};

    memset(&s_a, 0, sizeof s_a);
    (void)snprintf(s_a.send_name, sizeof s_a.send_name, "test.txt");
    s_a.send_data = k_data;
    s_a.send_size = 3u;
    KermitCallbacks cb = callbacks_for(&s_a);
    CHECK_INT(kermit_init(&s_ka, NULL, &cb), 0);
    CHECK_INT(kermit_begin_send(&s_ka, "test.txt", 0u), 0);
    CHECK_INT(kermit_begin_send(&s_ka, "test.txt", 0u), -1); /* not idle */
    kermit_cancel(&s_ka);
    CHECK_INT(kermit_state(&s_ka), KERMIT_FAILED);
    CHECK(s_a.error_sent);
}

/* ------------------------------------------------------------------------------------------ */
/* Whole transfers (KermitEngineTests.cs, KermitBlockCheckTests.cs, Kermit7BitChannelTests.cs) */
/* ------------------------------------------------------------------------------------------ */

static void test_transfer_text(void)
{
    static const char k_text[] = "Hello, Kermit!\r\nThis is a test file.\r\n";
    const size_t n = sizeof k_text - 1u;

    run_transfer("dir/hello.txt", (const uint8_t *)k_text, n, NULL, NULL, false, false);
    CHECK_INT(kermit_state(&s_ka), KERMIT_COMPLETED);
    CHECK_INT(kermit_state(&s_kb), KERMIT_COMPLETED);
    CHECK(received_equals((const uint8_t *)k_text, n));
    CHECK_STR(s_b.got_name, "hello.txt"); /* sent without its directory */
    CHECK_STR(s_a.started, "dir/hello.txt");
    CHECK_STR(s_a.completed, "dir/hello.txt");
    CHECK_STR(s_b.started, "hello.txt");
    CHECK_STR(s_b.completed, "hello.txt");
    CHECK(s_a.transfer_done && s_b.transfer_done);
    CHECK_INT(kermit_stats(&s_kb)->file_bytes, n);
}

static void test_transfer_empty(void)
{
    run_transfer("empty.bin", s_file, 0u, NULL, NULL, false, false);
    CHECK_INT(kermit_state(&s_ka), KERMIT_COMPLETED);
    CHECK_INT(kermit_state(&s_kb), KERMIT_COMPLETED);
    CHECK_INT(s_b.got_length, 0);
}

/* Every byte value, many times over, with each check type and with parity. */
static void test_transfer_binary(void)
{
    static const KermitParity k_parity[] = {KERMIT_PARITY_NONE, KERMIT_PARITY_EVEN,
                                            KERMIT_PARITY_ODD, KERMIT_PARITY_MARK,
                                            KERMIT_PARITY_SPACE};
    KermitOptions o;

    for (size_t i = 0u; i < 5000u; i++)
    {
        s_file[i] = (uint8_t)((i * 7u) + (i >> 8u));
    }
    for (int check = 1; check <= 3; check++)
    {
        for (size_t p = 0u; p < sizeof k_parity / sizeof k_parity[0]; p++)
        {
            kermit_options_default(&o);
            o.block_check_type = check;
            o.parity = k_parity[p];
            run_transfer("bin.dat", s_file, 5000u, &o, &o, false, false);
            CHECK_INT(kermit_state(&s_ka), KERMIT_COMPLETED);
            CHECK_INT(kermit_state(&s_kb), KERMIT_COMPLETED);
            CHECK(received_equals(s_file, 5000u));
            CHECK_INT(s_kb.negotiated_check_type, check);
        }
    }
}

/* A line that loses bit 7: 8th-bit quoting forced on both sides carries binary through. */
static void test_transfer_7bit(void)
{
    KermitOptions o;

    for (size_t i = 0u; i < 3000u; i++)
    {
        s_file[i] = (uint8_t)(0x80u | i);
    }
    kermit_options_default(&o);
    o.force_8bit_quoting = true;
    o.block_check_type = 3;
    run_transfer("high.bin", s_file, 3000u, &o, &o, true, false);
    CHECK_INT(kermit_state(&s_ka), KERMIT_COMPLETED);
    CHECK(s_ka.use_8bit_quoting && s_kb.use_8bit_quoting);
    CHECK(received_equals(s_file, 3000u));
}

static void test_negotiation(void)
{
    static const int k_pairs[3][3] = {{3, 1, 1}, {2, 3, 2}, {3, 3, 3}};
    static const char k_text[] = "Negotiation test";
    KermitOptions oa;
    KermitOptions ob;

    for (int i = 0; i < 3; i++)
    {
        kermit_options_default(&oa);
        kermit_options_default(&ob);
        oa.block_check_type = k_pairs[i][0];
        ob.block_check_type = k_pairs[i][1];
        run_transfer("neg.txt", (const uint8_t *)k_text, sizeof k_text - 1u, &oa, &ob, false,
                     false);
        CHECK_INT(kermit_state(&s_ka), KERMIT_COMPLETED);
        CHECK_INT(s_ka.negotiated_check_type, k_pairs[i][2]);
        CHECK_INT(s_kb.negotiated_check_type, k_pairs[i][2]);
        CHECK(received_equals((const uint8_t *)k_text, sizeof k_text - 1u));
    }
}

static void test_server(void)
{
    static const char k_text[] = "Server mode test";

    run_transfer("srv.txt", (const uint8_t *)k_text, sizeof k_text - 1u, NULL, NULL, false, true);
    CHECK_INT(kermit_state(&s_ka), KERMIT_COMPLETED);
    CHECK_INT(kermit_state(&s_kb), KERMIT_COMPLETED);
    CHECK(received_equals((const uint8_t *)k_text, sizeof k_text - 1u));
}

/* A server with nobody talking: NAK(0) at each timeout, for ever, no retry counted (manual
 * section 6.6 Rec_Server_Idle); then a client's send still works. */
static void test_server_idle(void)
{
    static const uint8_t k_data[] = {'o', 'k'};
    uint32_t now = 0u;

    memset(&s_a, 0, sizeof s_a);
    memset(&s_b, 0, sizeof s_b);
    (void)snprintf(s_a.send_name, sizeof s_a.send_name, "idle.txt");
    s_a.send_data = k_data;
    s_a.send_size = sizeof k_data;
    KermitCallbacks cba = callbacks_for(&s_a);
    KermitCallbacks cbb = callbacks_for(&s_b);
    CHECK_INT(kermit_init(&s_ka, NULL, &cba), 0);
    CHECK_INT(kermit_init(&s_kb, NULL, &cbb), 0);
    CHECK_INT(kermit_begin_serve(&s_kb, now), 0);
    for (int i = 0; i < (3 * KERMIT_DEFAULT_MAX_RETRIES); i++)
    {
        now += (uint32_t)KERMIT_DEFAULT_TIMEOUT * 1000u + 1u;
        kermit_poll(&s_kb, now);
    }
    CHECK_INT(kermit_state(&s_kb), KERMIT_SERVING);
    CHECK_INT(s_b.packets, 3 * KERMIT_DEFAULT_MAX_RETRIES);
    CHECK_INT(s_b.queue[3], KERMIT_TYPE_NAK);
    CHECK_INT(s_b.queue[2], 32); /* packet 0 */
    CHECK_INT((int)kermit_stats(&s_kb)->retries, 0);
    s_b.queue_length = 0u; /* nobody heard them */
    CHECK_INT(kermit_begin_send(&s_ka, "idle.txt", now), 0);
    for (int round = 0; (round < 200) && !(kermit_is_done(&s_ka) && kermit_is_done(&s_kb));
         round++)
    {
        carry(&s_a, &s_kb, now);
        carry(&s_b, &s_ka, now);
    }
    CHECK_INT(kermit_state(&s_kb), KERMIT_COMPLETED);
    CHECK(memcmp(s_b.got, k_data, sizeof k_data) == 0);
}

/* A D packet lost on the way: the sender's timeout sends it again. Both sides have the same
 * timeout, so the receiver's repeated ACK also comes; the receiver must still write each D once. */
static void test_lost_packet(void)
{
    for (size_t i = 0u; i < 1000u; i++)
    {
        s_file[i] = (uint8_t)('A' + (i % 26u));
    }
    s_fault = FAULT_DROP;
    s_fault_data_packet = 3;
    s_data_packets_seen = 0;
    run_transfer("lost.txt", s_file, 1000u, NULL, NULL, false, false);
    CHECK_INT(s_fault, FAULT_NONE); /* the fault did happen */
    CHECK_INT(kermit_state(&s_ka), KERMIT_COMPLETED);
    CHECK_INT(kermit_state(&s_kb), KERMIT_COMPLETED);
    CHECK(received_equals(s_file, 1000u));
    CHECK_INT(kermit_stats(&s_ka)->timeouts, 1);
}

/* Bug 1: a D packet that comes twice (its ACK was lost and the sender sent it again) is ACKed
 * again and written only once. */
static void test_repeated_data(void)
{
    for (size_t i = 0u; i < 1000u; i++)
    {
        s_file[i] = (uint8_t)('0' + (i % 10u));
    }
    s_fault = FAULT_REPEAT;
    s_fault_data_packet = 2;
    s_data_packets_seen = 0;
    run_transfer("rep.txt", s_file, 1000u, NULL, NULL, false, false);
    CHECK_INT(s_fault, FAULT_NONE);
    CHECK_INT(kermit_state(&s_ka), KERMIT_COMPLETED);
    CHECK_INT(kermit_state(&s_kb), KERMIT_COMPLETED);
    CHECK(received_equals(s_file, 1000u));
}

/* Bug 1, other wrong number: a D two ahead of the one expected gets a NAK for the expected one
 * and is not written. Bug 2: an S that comes again after the receiver ACKed it gets the same
 * Send-Init ACK again. */
static void test_receiver_sequence(void)
{
    uint8_t s_packet[128];
    uint8_t first_ack[128];
    size_t s_len = 0u;
    size_t ack_len = 0u;

    memset(&s_a, 0, sizeof s_a);
    memset(&s_b, 0, sizeof s_b);
    (void)snprintf(s_a.send_name, sizeof s_a.send_name, "seq.txt");
    KermitCallbacks cb_a = callbacks_for(&s_a);
    KermitCallbacks cb_b = callbacks_for(&s_b);
    CHECK_INT(kermit_init(&s_ka, NULL, &cb_a), 0);
    CHECK_INT(kermit_init(&s_kb, NULL, &cb_b), 0);
    CHECK_INT(kermit_begin_receive(&s_kb, 0u), 0);
    CHECK_INT(kermit_begin_send(&s_ka, "seq.txt", 0u), 0);
    s_len = s_a.queue_length;
    memcpy(s_packet, s_a.queue, s_len);
    s_a.queue_length = 0u;

    kermit_feed(&s_kb, s_packet, s_len, 0u);
    ack_len = s_b.queue_length;
    memcpy(first_ack, s_b.queue, ack_len);
    s_b.queue_length = 0u;
    CHECK_INT(kermit_state(&s_kb), KERMIT_RECEIVING_FILE_HEADER);

    kermit_feed(&s_kb, s_packet, s_len, 0u); /* the ACK was lost: S again */
    CHECK_INT(s_b.queue_length, ack_len);
    CHECK(memcmp(s_b.queue, first_ack, ack_len) == 0);
    CHECK_INT(kermit_state(&s_kb), KERMIT_RECEIVING_FILE_HEADER);
    s_b.queue_length = 0u;

    /* A D with sequence 3 while 1 (the F) is expected: NAK 1. */
    uint8_t d_packet[64];
    const int n = kermit_build_packet(&s_kb, d_packet, sizeof d_packet, 3u, KERMIT_TYPE_DATA,
                                      (const uint8_t *)"xy", 2u);
    CHECK(n > 0);
    kermit_feed(&s_kb, d_packet, (size_t)n, 0u);
    CHECK(s_b.queue_length > 4u);
    CHECK_INT(s_b.queue[3], KERMIT_TYPE_NAK);
    CHECK_INT(kermit_unchar(s_b.queue[2]), 1);
    CHECK_INT(s_b.got_length, 0u);
}

/* Bug 3: one packet fed in two pieces is one packet received; a packet with a bad check is not
 * counted. */
static void test_received_count(void)
{
    uint8_t s_packet[128];
    size_t s_len = 0u;

    memset(&s_a, 0, sizeof s_a);
    memset(&s_b, 0, sizeof s_b);
    (void)snprintf(s_a.send_name, sizeof s_a.send_name, "c");
    KermitCallbacks cb_a = callbacks_for(&s_a);
    KermitCallbacks cb_b = callbacks_for(&s_b);
    CHECK_INT(kermit_init(&s_ka, NULL, &cb_a), 0);
    CHECK_INT(kermit_init(&s_kb, NULL, &cb_b), 0);
    CHECK_INT(kermit_begin_receive(&s_kb, 0u), 0);
    CHECK_INT(kermit_begin_send(&s_ka, "c", 0u), 0);
    s_len = s_a.queue_length;
    memcpy(s_packet, s_a.queue, s_len);

    s_packet[5] ^= 0x01u; /* spoilt */
    kermit_feed(&s_kb, s_packet, s_len, 0u);
    CHECK_INT(kermit_stats(&s_kb)->packets_received, 0u);
    s_packet[5] ^= 0x01u;
    kermit_feed(&s_kb, s_packet, 5u, 0u);
    kermit_feed(&s_kb, &s_packet[5], s_len - 5u, 0u);
    CHECK_INT(kermit_stats(&s_kb)->packets_received, 1u);
}

/* A D packet spoilt on the way: the receiver answers with a NAK and gets it again. */
static void test_spoilt_packet(void)
{
    for (size_t i = 0u; i < 1000u; i++)
    {
        s_file[i] = (uint8_t)('a' + (i % 26u));
    }
    s_fault = FAULT_SPOIL;
    s_fault_data_packet = 2;
    s_data_packets_seen = 0;
    run_transfer("bad.txt", s_file, 1000u, NULL, NULL, false, false);
    CHECK_INT(s_fault, FAULT_NONE);
    CHECK_INT(kermit_state(&s_ka), KERMIT_COMPLETED);
    CHECK_INT(kermit_state(&s_kb), KERMIT_COMPLETED);
    CHECK(received_equals(s_file, 1000u));
    CHECK_INT(kermit_stats(&s_ka)->timeouts, 0);
    CHECK_INT(kermit_stats(&s_ka)->retries, 1);
}

/* No answer at all: max_retries repeats, then the sender fails. */
static void test_no_answer(void)
{
    static const uint8_t k_data[] = {1, 2, 3};
    uint32_t now = 0u;

    memset(&s_a, 0, sizeof s_a);
    (void)snprintf(s_a.send_name, sizeof s_a.send_name, "x");
    s_a.send_data = k_data;
    s_a.send_size = 3u;
    KermitCallbacks cb = callbacks_for(&s_a);
    CHECK_INT(kermit_init(&s_ka, NULL, &cb), 0);
    CHECK_INT(kermit_begin_send(&s_ka, "x", now), 0);
    for (int i = 0; i < 100; i++)
    {
        now += 1000u;
        kermit_poll(&s_ka, now);
    }
    CHECK_INT(kermit_state(&s_ka), KERMIT_FAILED);
    CHECK_INT(s_a.packets, 1 + KERMIT_DEFAULT_MAX_RETRIES);
    CHECK_STR(s_a.error, "Too many retries");
}

/* A receive whose host never sends: a NAK for packet 0 at each timeout, then it gives up
 * (the C# waited for ever; Ronny, 11 December 2026). */
static void test_receive_no_sender(void)
{
    uint32_t now = 0u;

    memset(&s_b, 0, sizeof s_b);
    KermitCallbacks cb = callbacks_for(&s_b);
    CHECK_INT(kermit_init(&s_kb, NULL, &cb), 0);
    CHECK_INT(kermit_begin_receive(&s_kb, now), 0);
    for (int i = 0; i < 200; i++)
    {
        now += 1000u;
        kermit_poll(&s_kb, now);
    }
    CHECK_INT(kermit_state(&s_kb), KERMIT_FAILED);
    CHECK_INT(s_b.packets, KERMIT_DEFAULT_MAX_RETRIES);
    CHECK_STR(s_b.error, "Too many retries");
    /* each one a NAK (type at byte 3) for packet 0 (byte 2 is the number + 32) */
    CHECK_INT(s_b.queue[3], KERMIT_TYPE_NAK);
    CHECK_INT(s_b.queue[2], 32);
}

/* A receive started before the sender: one NAK goes out first, then the transfer is whole. */
static void test_receive_starts_first(void)
{
    static const uint8_t k_data[] = {'h', 'i', '\n'};
    uint32_t now = 0u;

    memset(&s_a, 0, sizeof s_a);
    memset(&s_b, 0, sizeof s_b);
    (void)snprintf(s_a.send_name, sizeof s_a.send_name, "late.txt");
    s_a.send_data = k_data;
    s_a.send_size = sizeof k_data;
    KermitCallbacks cba = callbacks_for(&s_a);
    KermitCallbacks cbb = callbacks_for(&s_b);
    CHECK_INT(kermit_init(&s_ka, NULL, &cba), 0);
    CHECK_INT(kermit_init(&s_kb, NULL, &cbb), 0);
    CHECK_INT(kermit_begin_receive(&s_kb, now), 0);
    now += (uint32_t)KERMIT_DEFAULT_TIMEOUT * 1000u + 1u;
    kermit_poll(&s_kb, now);
    CHECK_INT(s_b.packets, 1); /* the NAK */
    s_b.queue_length = 0u;     /* nobody heard it: the sender was not there yet */
    CHECK_INT(kermit_begin_send(&s_ka, "late.txt", now), 0);
    for (int round = 0; (round < 200) && !(kermit_is_done(&s_ka) && kermit_is_done(&s_kb));
         round++)
    {
        carry(&s_a, &s_kb, now);
        carry(&s_b, &s_ka, now);
    }
    CHECK_INT(kermit_state(&s_kb), KERMIT_COMPLETED);
    CHECK_INT((int)s_b.got_length, (int)sizeof k_data);
    CHECK(memcmp(s_b.got, k_data, sizeof k_data) == 0);
}

/* Kermit Protocol Manual, 6th ed., section 3.4 heuristic 1: in Send_File, Send_Data, Send_Eof
 * and Send_Break a NAK for the next packet counts as the ACK of the current one (its ACK was
 * lost), so the sender goes on without a retry. */
static void test_nak_next_is_ack(void)
{
    static const uint8_t k_data[] = {'A', 'B', 'C'};
    static const uint8_t k_next_type[] = {KERMIT_TYPE_DATA, KERMIT_TYPE_EOF, KERMIT_TYPE_BREAK};
    uint8_t nak[16];

    memset(&s_a, 0, sizeof s_a);
    memset(&s_b, 0, sizeof s_b);
    (void)snprintf(s_a.send_name, sizeof s_a.send_name, "nak.txt");
    s_a.send_data = k_data;
    s_a.send_size = sizeof k_data;
    KermitCallbacks cb_a = callbacks_for(&s_a);
    KermitCallbacks cb_b = callbacks_for(&s_b);
    CHECK_INT(kermit_init(&s_ka, NULL, &cb_a), 0);
    CHECK_INT(kermit_init(&s_kb, NULL, &cb_b), 0);
    CHECK_INT(kermit_begin_receive(&s_kb, 0u), 0);
    CHECK_INT(kermit_begin_send(&s_ka, "nak.txt", 0u), 0);
    carry(&s_a, &s_kb, 0u); /* S to the receiver */
    carry(&s_b, &s_ka, 0u); /* its ACK back: the sender sends F (packet 1) */
    CHECK_INT(s_a.queue[3], KERMIT_TYPE_FILE_HEADER);

    /* F is 1, D 2, Z 3, B 4: each is confirmed by NAK(n+1) only. */
    for (int seq = 1; seq <= 3; seq++)
    {
        s_a.queue_length = 0u;
        const int n = kermit_build_packet(&s_kb, nak, sizeof nak, (uint8_t)(seq + 1),
                                          KERMIT_TYPE_NAK, NULL, 0u);
        CHECK(n > 0);
        kermit_feed(&s_ka, nak, (size_t)n, 0u);
        CHECK_INT(s_a.queue[3], k_next_type[seq - 1]);
        CHECK_INT(kermit_unchar(s_a.queue[2]), seq + 1);
    }
    const int n = kermit_build_packet(&s_kb, nak, sizeof nak, 5u, KERMIT_TYPE_NAK, NULL, 0u);
    CHECK(n > 0);
    kermit_feed(&s_ka, nak, (size_t)n, 0u);
    CHECK_INT(kermit_state(&s_ka), KERMIT_COMPLETED);
    CHECK_INT(kermit_stats(&s_ka)->retries, 0u);
}

/* ------------------------------------------------------------------------------------------ */
/* Auto-detect (TerminalSession.cs ScanForKermitSendInit)                                      */
/* ------------------------------------------------------------------------------------------ */

static void test_scan(void)
{
    uint8_t line[256];
    size_t n = 0u;

    /* A real S packet, as the engine makes it, after some text. */
    memset(&s_a, 0, sizeof s_a);
    (void)snprintf(s_a.send_name, sizeof s_a.send_name, "f");
    KermitCallbacks cb = callbacks_for(&s_a);
    CHECK_INT(kermit_init(&s_ka, NULL, &cb), 0);
    CHECK_INT(kermit_begin_send(&s_ka, "f", 0u), 0);
    memcpy(line, "@kermit send f\r\n", 16u);
    n = 16u;
    memcpy(&line[n], s_a.queue, s_a.queue_length);
    n += s_a.queue_length;
    KermitScan scan;
    kermit_scan_reset(&scan);
    CHECK(kermit_scan_send_init(&scan, line, n));
    kermit_scan_reset(&scan);
    CHECK(!kermit_scan_send_init(&scan, line, n - 3u)); /* cut short */
    kermit_scan_reset(&scan);
    CHECK(!kermit_scan_send_init(&scan, line, 16u));
    /* Bug 4: the same packet split over two pieces is found when the second piece comes. */
    kermit_scan_reset(&scan);
    CHECK(!kermit_scan_send_init(&scan, line, 16u + 6u));
    CHECK(kermit_scan_send_init(&scan, &line[16u + 6u], n - 16u - 6u));
    kermit_scan_reset(&scan);
    line[16u + 5u] ^= 0x01u; /* spoilt */
    CHECK(!kermit_scan_send_init(&scan, line, n));
    CHECK(!kermit_scan_send_init(&scan, NULL, 0u));
    CHECK(!kermit_scan_send_init(NULL, line, n));
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"primitives", test_primitives},       {"checks", test_checks},
        {"encode", test_encode},               {"decode", test_decode},
        {"round_trip", test_round_trip},       {"params", test_params},
        {"build_packet", test_build_packet},   {"cancel", test_cancel},
        {"transfer_text", test_transfer_text}, {"transfer_empty", test_transfer_empty},
        {"transfer_binary", test_transfer_binary}, {"transfer_7bit", test_transfer_7bit},
        {"negotiation", test_negotiation},     {"server", test_server},
        {"lost_packet", test_lost_packet},     {"spoilt_packet", test_spoilt_packet},
        {"no_answer", test_no_answer},         {"scan", test_scan},
        {"repeated_data", test_repeated_data}, {"receiver_sequence", test_receiver_sequence},
        {"received_count", test_received_count}, {"receive_no_sender", test_receive_no_sender},
        {"receive_starts_first", test_receive_starts_first},
        {"server_idle", test_server_idle},
        {"nak_next_is_ack", test_nak_next_is_ack}};

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}
