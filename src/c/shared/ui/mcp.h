/*
 * mcp.h - the MCP server of ndterm and ndtermx: an AI drives the terminal over HTTP on
 * 127.0.0.1 while Ronny watches the screen.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The tools have the names and arguments of the C# RetroTerm MCP server
 * (RetroTerm.Mcp/RetroTermToolProvider.cs and the commands in
 * RetroTerm.Core/Commands/Builtin, read 4 December 2026), so a script or a prompt written for
 * one works on the other:
 *   terminal_connect     name | host, port, protocol | port_name, baud, data_bits, parity,
 *                        stop_bits
 *   terminal_disconnect
 *   terminal_send        text, with the escapes \r \n \t \e \xHH \NNN of SEND
 *   terminal_sendkey     key (TDV.HJELP, HJELP, G53), shift
 *   terminal_readscreen  strip
 *   terminal_waitfor     pattern, where (tail or screen), timeout, tailrows
 *   terminal_build       which build this is
 * ndterm has one session, so the sessionId of the C# tools is taken and not looked at.
 *
 * Transport: the streamable HTTP of MCP (specification 2025-06-18, "Transports"): a JSON-RPC
 * request is POSTed to /mcp and answered with one JSON body. No event stream, no session id.
 * A request that carries an Origin header other than a localhost one is refused, as the
 * specification asks, so a web page in a browser can not drive the terminal.
 *
 *   claude mcp add --transport http ndterm http://127.0.0.1:PORT/mcp
 */
#ifndef MCP_H
#define MCP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "app.h"
#include "rtnet/rt_listen.h"
#include "writer.h"

#define MCP_CLIENTS     4       /**< HTTP connections at one time */
#define MCP_REQUEST_MAX 65536u  /**< longest HTTP request, headers and body */
#define MCP_ANSWER_MAX  131072u /**< longest answer body */
#define MCP_ID_MAX      64u     /**< longest JSON-RPC id, as its JSON text */
#define MCP_PATTERN_MAX 256u    /**< longest pattern of terminal_waitfor */

/** A terminal_waitfor that has not been answered yet. */
typedef struct
{
    bool active;
    char id[MCP_ID_MAX + 1u]; /**< the id of the request, as its JSON text */
    char pattern[MCP_PATTERN_MAX + 1u];
    bool tail;    /**< where=tail: the last non-blank rows; false: the whole screen */
    int tailrows; /**< rows of the tail */
    uint64_t started_ms;
    uint64_t deadline_ms;
} McpWait;

/** One HTTP connection. */
typedef struct
{
    RtPeer *peer; /**< NULL: the place is free */
    size_t used;  /**< bytes in request */
    McpWait wait;
    char request[MCP_REQUEST_MAX];
} McpClient;

/** The server. */
typedef struct Mcp
{
    RtListener *listener;
    int port;
    McpClient clients[MCP_CLIENTS];
    char answer[MCP_ANSWER_MAX];
} Mcp;

/**
 * @brief Answer one JSON-RPC message, without HTTP. A terminal_waitfor that is not met at once
 *        is kept in wait and answered later by mcp_wait_poll.
 * @param app    The program the tools act on.
 * @param body   The JSON text.
 * @param length Its length.
 * @param now_ms Clock of app_tick.
 * @param wait   Gets a wait that has not been answered yet.
 * @param out    Gets the JSON answer.
 * @return 1 when an answer was written, 0 when there is none (a notification, or a wait).
 */
int mcp_answer(App *app, const char *body, size_t length, uint64_t now_ms, McpWait *wait,
               Writer *out);

/**
 * @brief Answer a wait once its pattern is on the screen, it timed out or the connection was
 *        lost.
 * @param app    The program.
 * @param wait   The wait; made inactive when answered.
 * @param now_ms Clock of app_tick.
 * @param out    Gets the JSON answer.
 * @return true when an answer was written.
 */
bool mcp_wait_poll(App *app, McpWait *wait, uint64_t now_ms, Writer *out);

/**
 * @brief Where an HTTP request ends, and what it is.
 * @param data   Bytes received.
 * @param used   How many.
 * @param body   Gets where the body starts.
 * @param length Gets the length of the body.
 * @param status Gets 0 for a POST to /mcp that may be answered, or the HTTP status to refuse it
 *               with (403 for a foreign Origin, 404, 405).
 * @return Bytes of the whole request; 0 when it is not all there yet; -1 when it can not be read
 *         or is longer than MCP_REQUEST_MAX.
 */
long mcp_http_request(const char *data, size_t used, const char **body, size_t *length,
                      int *status);

/**
 * @brief Listen on 127.0.0.1.
 * @param mcp   Zeroed here.
 * @param port  TCP port.
 * @param error Gets why it failed.
 * @param cap   Room in error.
 * @return 0, or -1.
 */
int mcp_open(Mcp *mcp, int port, char *error, size_t cap);

/**
 * @brief Take new connections, read requests and answer them; call it from app_tick.
 * @param mcp    The server; NULL does nothing.
 * @param app    The program.
 * @param now_ms Clock.
 */
void mcp_poll(Mcp *mcp, App *app, uint64_t now_ms);

/** @brief Close the server and its connections; NULL is ignored. */
void mcp_close(Mcp *mcp);

#endif
