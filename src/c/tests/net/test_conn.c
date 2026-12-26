/*
 * test_conn.c - addresses as text, and real connections inside the test: telnet to a TCP
 * listener on 127.0.0.1, and a serial port that is one end of a pseudo terminal pair.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * POSIX only, as the lines of rtnet are so far.
 */
/* posix_openpt, grantpt, unlockpt and ptsname are of X/Open; glibc shows them only when asked. */
#define _XOPEN_SOURCE 700
#define _DEFAULT_SOURCE

#include "test_support.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/socket.h>
#include <unistd.h>

#include "rtnet/rt_conn.h"

#define WAIT_MS 2000 /* longest wait for bytes that the other end has already sent */

static const RtConnOptions k_options = {.terminal_type = "TDV2200", .cols = 80, .rows = 25};

/* Parse and give the address back as text; the error name when it can not be read. */
static const char *parsed(const char *text, RtConnKind kind)
{
    static char out[RT_CONN_TEXT_MAX + 1u];
    RtConnAddress address;
    const int result = rt_conn_parse(text, kind, &address);

    if (result != 0)
    {
        return (result == RT_CONN_E_ADDRESS) ? "bad address" : "bad argument";
    }
    (void)rt_conn_describe(&address, out, sizeof out);
    return out;
}

static void test_parse_net(void)
{
    CHECK_STR(parsed("telnet://localhost", RT_CONN_SERIAL), "localhost 23");
    CHECK_STR(parsed("telnet://localhost:2323", RT_CONN_TELNET), "localhost 2323");
    CHECK_STR(parsed("nd100:5001", RT_CONN_TELNET), "nd100 5001");
    CHECK_STR(parsed("nd100", RT_CONN_SSH), "--ssh nd100 22");
    CHECK_STR(parsed("ronny@nd100:2222", RT_CONN_SSH), "--ssh ronny@nd100 2222");
    CHECK_STR(parsed("ssh://ronny@nd100:2222", RT_CONN_TELNET), "--ssh ronny@nd100 2222");
    CHECK_STR(parsed("telnet://[::1]:2323", RT_CONN_TELNET), "::1 2323");
    CHECK_STR(parsed("[fe80::1]", RT_CONN_TELNET), "fe80::1 23");
    CHECK_STR(parsed("fe80::1", RT_CONN_TELNET), "fe80::1 23");
    CHECK_STR(parsed("", RT_CONN_TELNET), "bad address");
    CHECK_STR(parsed("telnet://", RT_CONN_TELNET), "bad address");
    CHECK_STR(parsed("host:", RT_CONN_TELNET), "bad address");
    CHECK_STR(parsed("host:0", RT_CONN_TELNET), "bad address");
    CHECK_STR(parsed("host:65536", RT_CONN_TELNET), "bad address");
    CHECK_STR(parsed("host:23x", RT_CONN_TELNET), "bad address");
    CHECK_STR(parsed("[::1", RT_CONN_TELNET), "bad address");
    CHECK_STR(parsed("[::1]x", RT_CONN_TELNET), "bad address");
    CHECK_STR(parsed("user@host", RT_CONN_TELNET), "bad address"); /* telnet has no user */
    CHECK_STR(parsed("@host", RT_CONN_SSH), "bad address");
}

static void test_parse_serial(void)
{
    CHECK_STR(parsed("serial:/dev/ttyS3", RT_CONN_TELNET), "--serial /dev/ttyS3 9600");
    CHECK_STR(parsed("/dev/ttyUSB0,19200", RT_CONN_SERIAL), "--serial /dev/ttyUSB0 19200");
    CHECK_STR(parsed("/dev/ttyS3,9600,7E1", RT_CONN_SERIAL), "serial:/dev/ttyS3,9600,7E1");
    CHECK_STR(parsed("serial:/dev/ttyS3,9600,7e2", RT_CONN_TELNET), "serial:/dev/ttyS3,9600,7E2");
    CHECK_STR(parsed("serial:", RT_CONN_TELNET), "bad address");
    CHECK_STR(parsed("serial:/dev/ttyS3,", RT_CONN_TELNET), "bad address");
    CHECK_STR(parsed("serial:/dev/ttyS3,fast", RT_CONN_TELNET), "bad address");
    CHECK_STR(parsed("serial:/dev/ttyS3,9600,9N1", RT_CONN_TELNET), "bad address");
    CHECK_STR(parsed("serial:/dev/ttyS3,9600,8X1", RT_CONN_TELNET), "bad address");
    CHECK_STR(parsed("serial:/dev/ttyS3,9600,8N3", RT_CONN_TELNET), "bad address");
    CHECK_STR(parsed("serial:/dev/ttyS3,9600,8N1,", RT_CONN_TELNET), "bad address");
}

/* Read from a connection until some bytes came or the time is up. */
static int read_conn(RtConn *conn, uint8_t *data, size_t cap)
{
    struct pollfd wait = {.fd = rt_conn_handle(conn), .events = POLLIN};
    int got = rt_conn_read(conn, data, cap);

    for (int tries = 0; (got == 0) && (tries < 4) && (poll(&wait, 1, WAIT_MS / 4) >= 0); tries++)
    {
        got = rt_conn_read(conn, data, cap);
    }
    return got;
}

/* Read exactly length bytes from the other end and give them as hex. */
static const char *read_peer(int fd, size_t length)
{
    static char hex[128];
    uint8_t bytes[32];
    size_t have = 0u;
    struct pollfd wait = {.fd = fd, .events = POLLIN};

    hex[0] = '\0';
    while ((have < length) && (length <= sizeof bytes) && (poll(&wait, 1, WAIT_MS) > 0))
    {
        const ssize_t got = read(fd, &bytes[have], length - have);

        if (got <= 0)
        {
            break;
        }
        have += (size_t)got;
    }
    for (size_t i = 0u; i < have; i++)
    {
        (void)snprintf(&hex[i * 2u], 3u, "%02x", bytes[i]);
    }
    return hex;
}

/* A listener on 127.0.0.1 with a port the system picks; returns its socket and sets the port. */
static int listen_local(int *port)
{
    struct sockaddr_in at = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(0x7F000001u)}; /* 127.0.0.1 */
    socklen_t size = sizeof at;
    const int fd = socket(AF_INET, SOCK_STREAM, 0);

    CHECK(fd >= 0);
    CHECK_INT(bind(fd, (const struct sockaddr *)&at, sizeof at), 0);
    CHECK_INT(listen(fd, 1), 0);
    CHECK_INT(getsockname(fd, (struct sockaddr *)&at, &size), 0);
    *port = ntohs(at.sin_port);
    return fd;
}

static void test_telnet_over_tcp(void)
{
    static const uint8_t k_from_host[] = {'A', 0xFFu, 0xFDu, 0x18u, 'B'}; /* A, DO TTYPE, B */
    static const uint8_t k_typed[] = {'x', 0xFFu};
    RtConnAddress address;
    RtConnStatus status;
    char text[64];
    char error[RT_CONN_TEXT_MAX + 1u] = "";
    uint8_t data[16];
    int port = 0;
    const int listener = listen_local(&port);

    (void)snprintf(text, sizeof text, "127.0.0.1:%d", port);
    CHECK_INT(rt_conn_parse(text, RT_CONN_TELNET, &address), 0);
    RtConn *conn = rt_conn_open(&address, &k_options, error, sizeof error);

    CHECK_STR(error, "");
    CHECK(conn != NULL);
    const int host = accept(listener, NULL, NULL);

    CHECK(host >= 0);
    CHECK_INT(rt_conn_read(conn, data, sizeof data), 0); /* nothing has come: no waiting */
    CHECK_INT(write(host, k_from_host, sizeof k_from_host), (long)sizeof k_from_host);
    CHECK_INT(read_conn(conn, data, sizeof data), 2);
    CHECK((data[0] == 'A') && (data[1] == 'B'));
    CHECK_STR(read_peer(host, 3u), "fffb18"); /* WILL TTYPE */
    CHECK_INT(rt_conn_write(conn, k_typed, sizeof k_typed), 0);
    CHECK_STR(read_peer(host, 3u), "78ffff");
    CHECK_INT(rt_conn_break(conn), 0);
    CHECK_STR(read_peer(host, 2u), "fff3");
    CHECK_INT(rt_conn_resize(conn, 132, 24), 0); /* kept: the host has not asked for sizes */
    rt_conn_status(conn, &status);
    CHECK(status.open);
    CHECK_INT(status.sent, 2);
    CHECK_INT(status.received, 2);
    (void)snprintf(text, sizeof text, "127.0.0.1 %d", port);
    CHECK_STR(status.text, text); /* the words of the command line */
    CHECK_INT(close(host), 0);
    CHECK_INT(read_conn(conn, data, sizeof data), RT_CONN_E_CLOSED);
    CHECK_INT(rt_conn_read(conn, data, sizeof data), RT_CONN_E_IO); /* and stays lost */
    CHECK_INT(rt_conn_write(conn, k_typed, sizeof k_typed), RT_CONN_E_IO);
    rt_conn_status(conn, &status);
    CHECK(!status.open);
    CHECK_INT(rt_conn_handle(conn), -1);
    rt_conn_close(conn);
    CHECK_INT(close(listener), 0);
}

/* Nobody listens: no connection, and a line of text that names the host and the port. */
static void test_refused(void)
{
    RtConnAddress address;
    char text[64];
    char error[RT_CONN_TEXT_MAX + 1u] = "";
    int port = 0;
    const int listener = listen_local(&port);

    CHECK_INT(close(listener), 0); /* the port is free again, and nobody has it */
    (void)snprintf(text, sizeof text, "127.0.0.1:%d", port);
    CHECK_INT(rt_conn_parse(text, RT_CONN_TELNET, &address), 0);
    CHECK(rt_conn_open(&address, &k_options, error, sizeof error) == NULL);
    CHECK(strstr(error, "connect to 127.0.0.1 port") != NULL);
#ifdef RT_HAVE_SSH
    /* SSH to the port nobody has: the TCP step of ssh.c gives the same text as telnet. */
    (void)snprintf(text, sizeof text, "127.0.0.1:%d", port);
    CHECK_INT(rt_conn_parse(text, RT_CONN_SSH, &address), 0);
    CHECK(rt_conn_open(&address, &k_options, error, sizeof error) == NULL);
    CHECK(strstr(error, "connect to 127.0.0.1 port") != NULL);
#else
    CHECK_INT(rt_conn_parse("nd100", RT_CONN_SSH, &address), 0);
    CHECK(rt_conn_open(&address, &k_options, error, sizeof error) == NULL);
    CHECK_STR(error, "SSH is not built into this program");
#endif
}

#ifdef RT_HAVE_SSH
/* A host that takes the TCP connection and never says a word: the SSH handshake gives up when
   the time of the connect is used, and says so. libssh2 sends its banner through the TCP line
   (the send callback of ssh.c); the listener gets it. */
static void test_ssh_silent(void)
{
    static const RtConnOptions k_quick = {
        .terminal_type = "VT100", .cols = 80, .rows = 24, .timeout_ms = 300};
    RtConnAddress address;
    char text[64];
    char error[RT_CONN_TEXT_MAX + 1u] = "";
    char banner[64] = "";
    int port = 0;
    const int listener = listen_local(&port);

    (void)snprintf(text, sizeof text, "127.0.0.1:%d", port);
    CHECK_INT(rt_conn_parse(text, RT_CONN_SSH, &address), 0);
    CHECK(rt_conn_open(&address, &k_quick, error, sizeof error) == NULL);
    CHECK_STR(error, "SSH handshake failed: no answer in time");
    const int peer = accept(listener, NULL, NULL);

    CHECK(peer >= 0);
    CHECK(read(peer, banner, sizeof banner - 1u) > 0);
    CHECK(strncmp(banner, "SSH-2.0-libssh2_", 16u) == 0); /* RFC 4253, 4.2 */
    CHECK_INT(close(peer), 0);
    CHECK_INT(close(listener), 0);
}
#endif

static void test_serial(void)
{
    RtConnAddress address;
    char text[RT_CONN_TEXT_MAX + 1u];
    char error[RT_CONN_TEXT_MAX + 1u] = "";
    uint8_t data[16];
    const int master = posix_openpt(O_RDWR | O_NOCTTY);

    CHECK(master >= 0);
    CHECK_INT(grantpt(master), 0);
    CHECK_INT(unlockpt(master), 0);
    (void)snprintf(text, sizeof text, "serial:%s,19200,8N1", ptsname(master));
    CHECK_INT(rt_conn_parse(text, RT_CONN_TELNET, &address), 0);
    RtConn *conn = rt_conn_open(&address, &k_options, error, sizeof error);

    CHECK_STR(error, "");
    CHECK(conn != NULL);
    CHECK_INT(rt_conn_read(conn, data, sizeof data), 0);
    CHECK_INT(rt_conn_write(conn, (const uint8_t *)"a\r\xff", 3u), 0);
    CHECK_STR(read_peer(master, 3u), "610dff"); /* raw: CR stays CR, FF is not doubled */
    CHECK_INT(write(master, "b\n", 2u), 2);
    CHECK_INT(read_conn(conn, data, sizeof data), 2);
    CHECK((data[0] == 'b') && (data[1] == '\n'));
    CHECK_INT(rt_conn_resize(conn, 132, 24), 0);
    rt_conn_close(conn);
    address.baud = 12345; /* not a speed of the system */
    CHECK(rt_conn_open(&address, &k_options, error, sizeof error) == NULL);
    CHECK(strstr(error, "12345 bits per second") != NULL);
    CHECK_INT(rt_conn_parse("serial:/dev/no-such-port", RT_CONN_TELNET, &address), 0);
    CHECK(rt_conn_open(&address, &k_options, error, sizeof error) == NULL);
    CHECK(strstr(error, "open /dev/no-such-port: ") != NULL);
    CHECK_INT(close(master), 0);
}

static void test_arguments(void)
{
    RtConnAddress address;
    RtConnStatus status = {.open = true};
    char text[8];
    uint8_t byte = 0u;

    CHECK_INT(rt_conn_parse(NULL, RT_CONN_TELNET, &address), RT_CONN_E_ARGUMENT);
    CHECK_INT(rt_conn_parse("host", RT_CONN_TELNET, NULL), RT_CONN_E_ARGUMENT);
    CHECK_INT(rt_conn_parse("host", (RtConnKind)9, &address), RT_CONN_E_ARGUMENT);
    CHECK_INT(rt_conn_describe(NULL, text, sizeof text), RT_CONN_E_ARGUMENT);
    CHECK_INT(rt_conn_describe(&address, NULL, 0u), RT_CONN_E_ARGUMENT);
    CHECK(rt_conn_open(NULL, &k_options, NULL, 0u) == NULL);
    CHECK_INT(rt_conn_parse("host", RT_CONN_TELNET, &address), 0);
    CHECK(rt_conn_open(&address, NULL, NULL, 0u) == NULL);
    CHECK_INT(rt_conn_read(NULL, &byte, 1u), RT_CONN_E_ARGUMENT);
    CHECK_INT(rt_conn_write(NULL, &byte, 1u), RT_CONN_E_ARGUMENT);
    CHECK_INT(rt_conn_break(NULL), RT_CONN_E_ARGUMENT);
    CHECK_INT(rt_conn_resize(NULL, 80, 24), RT_CONN_E_ARGUMENT);
    CHECK_INT(rt_conn_handle(NULL), -1);
    rt_conn_status(NULL, &status);
    CHECK(!status.open);
    rt_conn_status(NULL, NULL);
    rt_conn_close(NULL);
}

/* --exec: the address keeps the command line; empty is the user's shell. */
static void test_parse_exec(void)
{
    CHECK_STR(parsed("vttest", RT_CONN_EXEC), "--exec vttest");
    CHECK_STR(parsed("gnuplot -p /tmp/a.gp", RT_CONN_EXEC), "--exec gnuplot -p /tmp/a.gp");
    CHECK_STR(parsed("", RT_CONN_EXEC), "--exec");
}

#ifndef _WIN32
/* A program on a pseudo terminal: its output and its TERM come back, and its end closes the
   line (exec_posix.c). */
static void test_exec(void)
{
    RtConnAddress address;
    char error[RT_CONN_TEXT_MAX + 1u] = "";
    char got[256] = "";
    size_t used = 0u;
    int result = 0;

    CHECK_INT(rt_conn_parse("echo hello $TERM", RT_CONN_EXEC, &address), 0);
    RtConn *const conn = rt_conn_open(&address, &k_options, error, sizeof error);

    CHECK(conn != NULL);
    if (conn == NULL)
    {
        return;
    }
    for (int tries = 0; (tries < 200) && (result >= 0); tries++)
    {
        result = rt_conn_read(conn, (uint8_t *)&got[used], sizeof got - 1u - used);
        if (result > 0)
        {
            used += (size_t)result;
        }
        else if (result == 0)
        {
            struct timespec pause = {0, 10000000}; /* 10 ms */

            (void)nanosleep(&pause, NULL);
        }
    }
    got[used] = '\0';
    CHECK(strstr(got, "hello TDV2200") != NULL); /* TERM is the terminal type of the options */
    CHECK_INT(result, RT_CONN_E_CLOSED);         /* the program ended */
    rt_conn_close(conn);
}
#endif

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"parse_net", test_parse_net},
        {"parse_serial", test_parse_serial},
        {"parse_exec", test_parse_exec},
#ifndef _WIN32
        {"exec", test_exec},
#endif
        {"telnet_over_tcp", test_telnet_over_tcp},
        {"refused", test_refused},
        {"serial", test_serial},
        {"arguments", test_arguments},
#ifdef RT_HAVE_SSH
        {"ssh_silent", test_ssh_silent},
#endif
    };

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}
