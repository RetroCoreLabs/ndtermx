/*
 * rt_listen.h - a TCP listener on 127.0.0.1 and the peers it takes: what the MCP server of the
 * programs answers on. Only this machine can connect: the address is 127.0.0.1, never all
 * addresses.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Nothing here waits: accept, read and write give back at once (a write waits at most
 * RT_FD_WRITE_WAIT_MS for a peer that does not take its bytes). One thread.
 */
#ifndef RT_LISTEN_H
#define RT_LISTEN_H

#include <stddef.h>
#include <stdint.h>

typedef struct RtListener RtListener;
typedef struct RtPeer RtPeer;

/**
 * @brief Listen on 127.0.0.1.
 * @param port  TCP port, 1 to 65535.
 * @param error Gets why it failed (port in use ...); may be NULL.
 * @param cap   Room in error.
 * @return The listener, or NULL.
 */
RtListener *rt_listen_open(int port, char *error, size_t cap);

/**
 * @brief Take a peer that connected.
 * @param listener The listener.
 * @return The peer, or NULL when none is waiting.
 */
RtPeer *rt_listen_accept(RtListener *listener);

/**
 * @brief Read what a peer sent.
 * @return Bytes read; 0 when nothing has come; RT_CONN_E_CLOSED when the peer closed;
 *         RT_CONN_E_IO on an error.
 */
int rt_peer_read(RtPeer *peer, uint8_t *data, size_t cap);

/**
 * @brief Write all bytes to a peer.
 * @return 0, or RT_CONN_E_IO.
 */
int rt_peer_write(RtPeer *peer, const uint8_t *data, size_t length);

/** @brief Close a peer; NULL is ignored. */
void rt_peer_close(RtPeer *peer);

/** @brief Close a listener; NULL is ignored. Its peers stay open. */
void rt_listen_close(RtListener *listener);

#endif
