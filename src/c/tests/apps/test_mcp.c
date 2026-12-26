/*
 * test_mcp.c - the MCP server: JSON, HTTP framing, the JSON-RPC methods, the tools, and one
 * whole round over TCP on 127.0.0.1 with a fake host.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "test_support.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "json.h"
#include "mcp.h"
#include "options.h"
#include "rtnet/rt_conn.h"
#include "rtnet/rt_listen.h"

#define PORT_FIRST 47210 /* ports tried for the listeners of this test, the first that is free */
#define PORT_LAST  47290

static char s_out[MCP_ANSWER_MAX];

static void test_json(void)
{
    static const char k_text[] =
        " {\"a\": 1, \"s\": \"x\\ny\\u00e5\\ud83d\\ude00\", \"o\": {\"t\": true}, "
        "\"l\": [1, {\"z\": null}], \"n\\u0061me\": -7} ";
    JsonValue all;
    JsonValue v;
    char text[64];
    int number = 0;
    bool truth = false;
    size_t offset = 0u;
    int members = 0;

    CHECK(json_parse(k_text, strlen(k_text), &all));
    CHECK(json_member(all, "a", &v) && json_int(v, &number) && (number == 1));
    CHECK(json_member(all, "s", &v));
    CHECK_INT(json_string(v, text, sizeof text), 9);
    CHECK_STR(text, "x\ny\xc3\xa5\xf0\x9f\x98\x80"); /* a with ring, and a face from a pair */
    CHECK(json_member(all, "o", &v) && json_member(v, "t", &v) && json_bool(v, &truth) && truth);
    CHECK(json_member(all, "name", &v) && json_int(v, &number) && (number == -7));
    CHECK(!json_member(all, "z", &v)); /* only members of the object itself */
    while (json_each(all, &offset, text, sizeof text, NULL))
    {
        members++;
    }
    CHECK_INT(members, 5);
    CHECK(!json_parse("{\"a\":1", 6u, &all));
    CHECK(!json_parse("{\"a\":1} x", 9u, &all));
    CHECK(!json_parse("\"a\x01\"", 4u, &all)); /* a control character in a string */
    CHECK(json_parse("12", 2u, &all) && json_int(all, &number) && (number == 12));
    CHECK(json_parse("1.5", 3u, &all) && !json_int(all, &number));

    Writer w = {s_out, sizeof s_out, 0u, false};

    json_put_string(&w, "a\"b\\c\n\x01");
    CHECK_INT((int)w.used, 17);
    CHECK(memcmp(s_out, "\"a\\\"b\\\\c\\n\\u0001\"", 17u) == 0);
}

static void test_http(void)
{
    static const char k_post[] = "POST /mcp HTTP/1.1\r\nHost: x\r\ncontent-length: 2\r\n\r\n{}";
    static const char k_get[] = "GET /mcp HTTP/1.1\r\n\r\n";
    static const char k_other[] = "POST /x HTTP/1.1\r\nContent-Length: 0\r\n\r\n";
    static const char k_web[] =
        "POST /mcp HTTP/1.1\r\nOrigin: http://evil.example\r\nContent-Length: 0\r\n\r\n";
    static const char k_local[] =
        "POST /mcp HTTP/1.1\r\nOrigin: http://localhost:3000\r\nContent-Length: 0\r\n\r\n";
    const char *body = NULL;
    size_t length = 0u;
    int status = -1;

    CHECK_INT((int)mcp_http_request(k_post, sizeof k_post - 3u, &body, &length, &status), 0);
    CHECK_INT((int)mcp_http_request(k_post, sizeof k_post - 1u, &body, &length, &status),
              (int)(sizeof k_post - 1u));
    CHECK_INT(status, 0);
    CHECK_INT((int)length, 2);
    CHECK(memcmp(body, "{}", 2u) == 0);
    CHECK(mcp_http_request(k_get, sizeof k_get - 1u, &body, &length, &status) > 0);
    CHECK_INT(status, 405);
    CHECK(mcp_http_request(k_other, sizeof k_other - 1u, &body, &length, &status) > 0);
    CHECK_INT(status, 404);
    CHECK(mcp_http_request(k_web, sizeof k_web - 1u, &body, &length, &status) > 0);
    CHECK_INT(status, 403); /* a web page in a browser is refused */
    CHECK(mcp_http_request(k_local, sizeof k_local - 1u, &body, &length, &status) > 0);
    CHECK_INT(status, 0);
}

/* One JSON-RPC message to the app; the answer in s_out with a NUL. Returns mcp_answer's value. */
static int ask(App *app, McpWait *wait, uint64_t now_ms, const char *message)
{
    Writer w = {s_out, sizeof s_out - 1u, 0u, false};
    const int result = mcp_answer(app, message, strlen(message), now_ms, wait, &w);

    s_out[w.used] = '\0';
    return result;
}

static int start(App *app, const char *extra)
{
    static char k_name[] = "test_mcp";
    static char k_flag[] = "--mcp";
    char *argv[4] = {k_name, NULL, NULL, NULL};
    char port[8];
    AppOptions options;
    char error[160];
    int argc = 1;

    (void)snprintf(port, sizeof port, "%s", (extra != NULL) ? extra : "");
    if (extra != NULL)
    {
        argv[1] = k_flag;
        argv[2] = port;
        argc = 3;
    }
#ifdef _WIN32
    (void)_putenv_s("XDG_CONFIG_HOME", "test-config");
#else
    (void)setenv("XDG_CONFIG_HOME", "test-config", 1); /* never the user's settings */
#endif
    if (options_parse(argc, argv, &options, error, sizeof error) != 0)
    {
        return -1;
    }
    return app_start(app, "test_mcp", &options, error, sizeof error);
}

static void test_methods(void)
{
    static App app;
    McpWait wait = {0};
    static const uint8_t k_screen[] = "Hello\r\nWorld @";

    CHECK_INT(start(&app, NULL), 0);
    CHECK_INT(ask(&app, &wait, 0u,
                  "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":"
                  "{\"protocolVersion\":\"2025-03-26\",\"capabilities\":{}}}"),
              1);
    CHECK(strstr(s_out, "\"id\":1,") != NULL);
    CHECK(strstr(s_out, "\"protocolVersion\":\"2025-03-26\"") != NULL);
    CHECK(strstr(s_out, "\"tools\":{}") != NULL);
    CHECK_INT(
        ask(&app, &wait, 0u, "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}"), 0);
    CHECK_INT(ask(&app, &wait, 0u, "{\"jsonrpc\":\"2.0\",\"id\":\"b\",\"method\":\"tools/list\"}"),
              1);
    CHECK(strstr(s_out, "\"id\":\"b\"") != NULL);
    CHECK(strstr(s_out, "\"name\":\"terminal_waitfor\"") != NULL);
    CHECK(strstr(s_out, "\"required\":[\"pattern\"]") != NULL);
    CHECK_INT(ask(&app, &wait, 0u, "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"nothing\"}"), 1);
    CHECK(strstr(s_out, "-32601") != NULL);
    CHECK_INT(ask(&app, &wait, 0u, "not json"), 1);
    CHECK(strstr(s_out, "-32700") != NULL);

    /* A name the tool does not have is refused, as BUGS.md B13 of the C# asks; sessionId is
       taken. */
    CHECK_INT(ask(&app, &wait, 0u,
                  "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":"
                  "\"terminal_readscreen\",\"arguments\":{\"sessionId\":\"s\",\"strp\":true}}}"),
              1);
    CHECK(strstr(s_out, "unknown argument 'strp'") != NULL);
    CHECK(strstr(s_out, "\"isError\":true") != NULL);

    /* readscreen: text, cursor from 0, not connected. */
    rt_term_feed(app.session.term, k_screen, sizeof k_screen - 1u);
    CHECK_INT(ask(&app, &wait, 0u,
                  "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/call\",\"params\":{\"name\":"
                  "\"terminal_readscreen\"}}"),
              1);
    CHECK(strstr(s_out, "Hello\\nWorld @\\n[cursor 1,7]") != NULL);
    CHECK(strstr(s_out, "[not connected]") != NULL);

    /* waitfor: met at once; or the connection is not there, so it can never come. */
    CHECK_INT(ask(&app, &wait, 0u,
                  "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"tools/call\",\"params\":{\"name\":"
                  "\"terminal_waitfor\",\"arguments\":{\"pattern\":\"@\"}}}"),
              1);
    CHECK(strstr(s_out, "\"isError\":false") != NULL);
    CHECK_INT(ask(&app, &wait, 0u,
                  "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"tools/call\",\"params\":{\"name\":"
                  "\"terminal_waitfor\",\"arguments\":{\"pattern\":\"Hello\"}}}"),
              1);
    CHECK(strstr(s_out, "Connection lost while waiting") != NULL); /* Hello is not the tail */
    CHECK_INT(
        ask(&app, &wait, 0u,
            "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"tools/call\",\"params\":{\"name\":"
            "\"terminal_waitfor\",\"arguments\":{\"pattern\":\"Hello\",\"where\":\"screen\"}}}"),
        1);
    CHECK(strstr(s_out, "\"isError\":false") != NULL);
    CHECK_INT(ask(&app, &wait, 0u,
                  "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"tools/call\",\"params\":{\"name\":"
                  "\"terminal_send\",\"arguments\":{\"text\":\"x\"}}}"),
              1);
    CHECK(strstr(s_out, "not connected") != NULL);
    CHECK_INT(ask(&app, &wait, 0u,
                  "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"tools/call\",\"params\":{\"name\":"
                  "\"terminal_build\"}}"),
              1);
    CHECK(strstr(s_out, "test_mcp ") != NULL);
    app_stop(&app);
}

/* A listener on the first free port of the range. */
static RtListener *listen_free(int *port)
{
    for (*port = PORT_FIRST; *port <= PORT_LAST; (*port)++)
    {
        RtListener *listener = rt_listen_open(*port, NULL, 0u);

        if (listener != NULL)
        {
            return listener;
        }
    }
    return NULL;
}

/* Read from a peer until text is in what came, or the app has ticked enough. */
static bool read_until(App *app, RtPeer *peer, RtConn *conn, const char *text, char *got,
                       size_t cap, uint64_t *now)
{
    size_t used = 0u;

    for (int i = 0; i < 2000; i++)
    {
        const int n = (peer != NULL) ? rt_peer_read(peer, (uint8_t *)&got[used], cap - 1u - used)
                                     : rt_conn_read(conn, (uint8_t *)&got[used], cap - 1u - used);

        used += (n > 0) ? (size_t)n : 0u;
        got[used] = '\0';
        if ((strstr(got, text) != NULL) || (used >= (cap - 1u)))
        {
            return strstr(got, text) != NULL;
        }
        *now += 1u;
        app_tick(app, *now);
    }
    return false;
}

/* POST a JSON-RPC message over the client connection. */
static void post(RtConn *client, const char *message)
{
    char request[1024];
    const int length = snprintf(request, sizeof request,
                                "POST /mcp HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: "
                                "application/json\r\nContent-Length: %zu\r\n\r\n%s",
                                strlen(message), message);

    CHECK((length > 0) && ((size_t)length < sizeof request));
    CHECK_INT(rt_conn_write(client, (const uint8_t *)request, (size_t)length), 0);
}

/* The whole round over TCP: the AI connects the terminal to a fake host, sends text, and waits
   for what the host answers. */
static void test_tcp(void)
{
    static App app;
    static char got[MCP_ANSWER_MAX];
    char port_text[8];
    char message[512];
    int host_port = 0;
    int mcp_port = 0;
    uint64_t now = 0u;
    RtListener *host = listen_free(&host_port);
    RtListener *probe = listen_free(&mcp_port); /* a free port for the server, given back */

    CHECK((host != NULL) && (probe != NULL));
    rt_listen_close(probe);
    (void)snprintf(port_text, sizeof port_text, "%d", mcp_port);
    CHECK_INT(start(&app, port_text), 0);
    CHECK(app.mcp != NULL);

    /* The test is the MCP client: a telnet connection answers telnet commands only, and the
       server sends none, so it carries HTTP unchanged. */
    RtConnAddress at;
    const RtConnOptions plain = {.terminal_type = "TEST", .cols = 80, .rows = 25};
    char error[160];

    CHECK_INT(rt_conn_parse("127.0.0.1", RT_CONN_TELNET, &at), 0);
    at.port = mcp_port;
    RtConn *client = rt_conn_open(&at, &plain, error, sizeof error);

    CHECK(client != NULL);
    (void)snprintf(message, sizeof message,
                   "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":"
                   "\"terminal_connect\",\"arguments\":{\"host\":\"127.0.0.1\",\"port\":%d}}}",
                   host_port);
    post(client, message);
    CHECK(read_until(&app, NULL, client, "connected:", got, sizeof got, &now));
    CHECK(strstr(got, "HTTP/1.1 200 OK") != NULL);
    RtPeer *peer = NULL;

    for (int i = 0; (i < 1000) && (peer == NULL); i++)
    {
        peer = rt_listen_accept(host);
    }
    CHECK(peer != NULL);

    /* send with escapes: \r becomes CR; the host sees the bytes. */
    got[0] = '\0';
    post(client, "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":"
                 "\"terminal_send\",\"arguments\":{\"text\":\"LOGIN\\\\r\"}}}");
    CHECK(read_until(&app, NULL, client, "\"id\":2", got, sizeof got, &now));
    CHECK(read_until(&app, peer, NULL, "LOGIN\r", got, sizeof got, &now));

    /* waitfor is held until the host writes the prompt, then answered with the screen. */
    got[0] = '\0';
    post(client, "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":"
                 "\"terminal_waitfor\",\"arguments\":{\"pattern\":\"ENTER\",\"timeout\":60000}}}");
    /* Tick until the request has come over the loopback and the wait is held. A fixed 20 ticks
       were too few on the slow NetBSD VM of CI (run 50682386799): the bytes had not arrived yet.
       The limit is the one read_until uses. */
    for (int i = 0; (i < 2000) && !app.mcp->clients[0].wait.active; i++)
    {
        now++;
        app_tick(&app, now);
    }
    CHECK(app.mcp->clients[0].wait.active);
    CHECK_INT(rt_peer_write(peer, (const uint8_t *)"\r\nENTER USER NAME: ", 19u), 0);
    CHECK(read_until(&app, NULL, client, "ENTER USER NAME:", got, sizeof got, &now));
    CHECK(strstr(got, "\"id\":3") != NULL);
    CHECK(strstr(got, "\"isError\":false") != NULL);

    rt_conn_close(client);
    rt_peer_close(peer);
    rt_listen_close(host);
    app_stop(&app);
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"json", test_json}, {"http", test_http}, {"methods", test_methods}, {"tcp", test_tcp}};

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}
