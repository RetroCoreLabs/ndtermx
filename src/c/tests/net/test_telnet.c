/*
 * test_telnet.c - the telnet protocol against a host that is written out in the tests.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Each test feeds the bytes a host would send and checks the data that comes out and the bytes
 * that are answered, both as hex. The RFC that decides is named at the test.
 */
#include "test_support.h"

#include <stdio.h>
#include <string.h>

#include "rtnet/rt_telnet.h"

/* What was answered to the host, as hex. */
typedef struct
{
    char hex[512];
} Answers;

static void on_send(void *ctx, const uint8_t *data, size_t length)
{
    Answers *answers = ctx;
    size_t used = strlen(answers->hex);

    for (size_t i = 0u; (i < length) && ((used + 3u) < sizeof answers->hex); i++)
    {
        used += (size_t)snprintf(&answers->hex[used], sizeof answers->hex - used, "%02x", data[i]);
    }
}

/* Feed bytes, given as hex, and give the data that came out as hex. */
static const char *feed(RtTelnet *telnet, const char *hex)
{
    static char data_hex[256];
    uint8_t bytes[64];
    size_t length = 0u;
    unsigned byte = 0u;

    for (; (length < sizeof bytes) && (sscanf(hex, "%2x", &byte) == 1); hex += 2)
    {
        bytes[length] = (uint8_t)byte;
        length++;
    }
    const int got = rt_telnet_receive(telnet, bytes, length, bytes, sizeof bytes);

    data_hex[0] = '\0';
    for (int i = 0; i < got; i++)
    {
        (void)snprintf(&data_hex[(size_t)i * 2u], 3u, "%02x", bytes[i]);
    }
    return (got >= 0) ? data_hex : "error";
}

static RtTelnet open_telnet(Answers *answers)
{
    RtTelnet telnet;

    answers->hex[0] = '\0';
    CHECK_INT(rt_telnet_init(&telnet, "TDV2200", 80, 25, on_send, answers), 0);
    return telnet;
}

/* Data passes; IAC IAC is the byte FF (RFC 854). */
static void test_data(void)
{
    Answers answers;
    RtTelnet telnet = open_telnet(&answers);

    CHECK_STR(feed(&telnet, "414243"), "414243");
    CHECK_STR(feed(&telnet, "41ffff42"), "41ff42");
    CHECK_STR(feed(&telnet, "0d0a00"), "0d0a00");
    CHECK_STR(answers.hex, "");
}

/* The host's ECHO and SUPPRESS-GO-AHEAD are accepted, any other option of the host refused. */
static void test_host_options(void)
{
    Answers answers;
    RtTelnet telnet = open_telnet(&answers);

    CHECK_STR(feed(&telnet, "fffb01"), ""); /* WILL ECHO */
    CHECK_STR(answers.hex, "fffd01");       /* DO ECHO */
    CHECK(telnet.host_echoes);
    answers.hex[0] = '\0';
    CHECK_STR(feed(&telnet, "fffb03"), ""); /* WILL SGA */
    CHECK_STR(answers.hex, "fffd03");
    answers.hex[0] = '\0';
    CHECK_STR(feed(&telnet, "fffb05"), ""); /* WILL STATUS */
    CHECK_STR(answers.hex, "fffe05");       /* DONT STATUS */
    answers.hex[0] = '\0';
    CHECK_STR(feed(&telnet, "fffc05"), ""); /* WONT STATUS: nothing to answer */
    CHECK_STR(answers.hex, "");
}

/* RFC 1143: no answer to what already is; a WONT for an agreed option is answered. */
static void test_no_loop(void)
{
    Answers answers;
    RtTelnet telnet = open_telnet(&answers);

    (void)feed(&telnet, "fffb01");
    answers.hex[0] = '\0';
    CHECK_STR(feed(&telnet, "fffb01"), ""); /* WILL ECHO once more */
    CHECK_STR(answers.hex, "");
    (void)feed(&telnet, "fffc01"); /* WONT ECHO */
    CHECK_STR(answers.hex, "fffe01");
    CHECK(!telnet.host_echoes);
    answers.hex[0] = '\0';
    (void)feed(&telnet, "fffc01");
    CHECK_STR(answers.hex, "");
}

/* RFC 1091: WILL on DO, the name on SEND and only then. */
static void test_terminal_type(void)
{
    Answers answers;
    RtTelnet telnet = open_telnet(&answers);

    CHECK_STR(feed(&telnet, "fffa1801fff0"), ""); /* SEND before it is agreed */
    CHECK_STR(answers.hex, "");
    (void)feed(&telnet, "fffd18"); /* DO TERMINAL-TYPE */
    CHECK_STR(answers.hex, "fffb18");
    answers.hex[0] = '\0';
    CHECK_STR(feed(&telnet, "41fffa1801fff042"), "4142");
    CHECK_STR(answers.hex, "fffa1800"
                           "54445632323030"
                           "fff0"); /* IS TDV2200 */
    answers.hex[0] = '\0';
    (void)feed(&telnet, "fffe18"); /* DONT TERMINAL-TYPE */
    CHECK_STR(answers.hex, "fffc18");
}

/* RFC 1073: WILL, then the size; a new size is sent only while agreed; FF is doubled. */
static void test_window_size(void)
{
    Answers answers;
    RtTelnet telnet = open_telnet(&answers);

    CHECK_INT(rt_telnet_resize(&telnet, 132, 24), 0);
    CHECK_STR(answers.hex, "");    /* kept */
    (void)feed(&telnet, "fffd1f"); /* DO NAWS */
    CHECK_STR(answers.hex, "fffb1f"
                           "fffa1f00840018fff0");
    answers.hex[0] = '\0';
    CHECK_INT(rt_telnet_resize(&telnet, 255, 25), 0);
    CHECK_STR(answers.hex, "fffa1f00ffff0019fff0");
    answers.hex[0] = '\0';
    (void)feed(&telnet, "fffe1f"); /* DONT NAWS */
    CHECK_STR(answers.hex, "fffc1f");
    answers.hex[0] = '\0';
    CHECK_INT(rt_telnet_resize(&telnet, 80, 25), 0);
    CHECK_STR(answers.hex, "");
    CHECK_INT(rt_telnet_resize(&telnet, 0, 25), -1);
}

/* Options this side is asked to do and does not have are refused. */
static void test_refused(void)
{
    Answers answers;
    RtTelnet telnet = open_telnet(&answers);

    (void)feed(&telnet, "fffd22"); /* DO LINEMODE */
    CHECK_STR(answers.hex, "fffc22");
    answers.hex[0] = '\0';
    (void)feed(&telnet, "fffd01"); /* DO ECHO: the terminal does not echo for the host */
    CHECK_STR(answers.hex, "fffc01");
}

/* A command cut anywhere by the network gives the same as in one piece. */
static void test_cut(void)
{
    static const char *const k_stream = "41fffb01fffd18fffa1801fff042ffff43fff144";
    Answers whole;
    RtTelnet telnet = open_telnet(&whole);
    char data[64];

    (void)snprintf(data, sizeof data, "%s", feed(&telnet, k_stream));
    CHECK_STR(data, "4142ff4344");
    for (size_t cut = 2u; cut < strlen(k_stream); cut += 2u)
    {
        Answers parts;
        RtTelnet other = open_telnet(&parts);
        char first[64];
        char both[64];

        (void)snprintf(first, sizeof first, "%.*s", (int)cut, k_stream);
        (void)snprintf(both, sizeof both, "%s", feed(&other, first));
        (void)snprintf(&both[strlen(both)], sizeof both - strlen(both), "%s",
                       feed(&other, &k_stream[cut]));
        CHECK_STR(both, data);
        CHECK_STR(parts.hex, whole.hex);
    }
}

/* A subnegotiation of another option, with FF in it, is passed over. */
static void test_other_sub(void)
{
    Answers answers;
    RtTelnet telnet = open_telnet(&answers);

    CHECK_STR(feed(&telnet, "41fffa2001ffff02fff042"), "4142");
    CHECK_STR(answers.hex, "");
}

static void test_to_host(void)
{
    static const uint8_t k_data[4] = {0x41u, 0xFFu, 0x0Du, 0xFFu};
    Answers answers;
    RtTelnet telnet = open_telnet(&answers);
    uint8_t out[8];
    size_t used = 9u;

    CHECK_INT(rt_telnet_escape(k_data, sizeof k_data, &used, out, sizeof out), 6);
    CHECK_INT(used, 4);
    CHECK(memcmp(out, "\x41\xff\xff\x0d\xff\xff", 6) == 0);
    CHECK_INT(rt_telnet_escape(k_data, sizeof k_data, &used, out, 2u), 1); /* FF does not fit */
    CHECK_INT(used, 1);
    CHECK_INT(rt_telnet_escape(NULL, 1u, &used, out, sizeof out), 0);
    CHECK_INT(used, 0);
    CHECK_INT(rt_telnet_break(&telnet), 0);
    CHECK_STR(answers.hex, "fff3");
}

static void test_arguments(void)
{
    RtTelnet telnet;
    uint8_t byte = 0u;

    CHECK_INT(rt_telnet_init(NULL, "VT100", 80, 24, NULL, NULL), -1);
    CHECK_INT(rt_telnet_init(&telnet, NULL, 80, 24, NULL, NULL), -1);
    CHECK_INT(rt_telnet_init(&telnet, "", 80, 24, NULL, NULL), -1);
    CHECK_INT(
        rt_telnet_init(&telnet, "12345678901234567890123456789012345678901", 80, 24, NULL, NULL),
        -1);
    CHECK_INT(rt_telnet_init(&telnet, "VT100", 0, 24, NULL, NULL), -1);
    CHECK_INT(rt_telnet_init(&telnet, "VT100", 80, 65536, NULL, NULL), -1);
    CHECK_INT(rt_telnet_init(&telnet, "VT100", 80, 24, NULL, NULL), 0);
    CHECK_STR(feed(&telnet, "fffd18"), ""); /* an answer with nowhere to go is dropped */
    CHECK_INT(rt_telnet_receive(NULL, &byte, 1u, &byte, 1u), -1);
    CHECK_INT(rt_telnet_receive(&telnet, NULL, 1u, &byte, 1u), -1);
    CHECK_INT(rt_telnet_receive(&telnet, &byte, 1u, NULL, 1u), -1);
    CHECK_INT(rt_telnet_receive(&telnet, &byte, 1u, &byte, 0u), -1);
    CHECK_INT(rt_telnet_break(NULL), -1);
    CHECK_INT(rt_telnet_resize(NULL, 80, 24), -1);
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"data", test_data},
        {"host_options", test_host_options},
        {"no_loop", test_no_loop},
        {"terminal_type", test_terminal_type},
        {"window_size", test_window_size},
        {"refused", test_refused},
        {"cut", test_cut},
        {"other_sub", test_other_sub},
        {"to_host", test_to_host},
        {"arguments", test_arguments},
    };

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}
