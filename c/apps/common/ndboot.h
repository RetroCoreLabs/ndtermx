/*
 * ndboot.h - the host side of the NDBoot console download protocol, version 1: the frames the
 * OPCOM tool's fast load sends to the speed loader on the ND, and the replies it reads.
 * Ported from RetroTerm's NdBootProtocol.cs (RetroTerm.Core/Opcom), which follows NDBoot
 * docs/PROTOCOL.md; the comments in ndboot.c name the lines.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * A frame is SOH, a command letter, then 16-bit words of three characters each from 0x30 to
 * 0x6F, the last word a CRC-16/XMODEM of the words before it. A reply is ACK or NAK, the
 * command letter and words. All of it is 7-bit, so the line stays 7E1. No operating system:
 * the caller feeds received bytes and sends the frames built here.
 */
#ifndef NDBOOT_H
#define NDBOOT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NDBOOT_SOH       0x01u /**< starts a frame (NdBootProtocol.cs Soh) */
#define NDBOOT_ACK       0x06u
#define NDBOOT_NAK       0x15u
#define NDBOOT_BLOCK     128 /**< words of one WRITE or READ at most (MaxBlockWords) */
#define NDBOOT_FRAME_MAX (2 + ((NDBOOT_BLOCK + 4) * 3)) /**< bytes of the longest frame */
#define NDBOOT_RX_MAX    1024               /**< received bytes kept until a reply is complete */
#define NDBOOT_REPLY_MAX (NDBOOT_BLOCK + 3) /**< words of the longest reply (READ) */

/** Received bytes not yet read as a reply. Zero it before use. */
typedef struct
{
    uint8_t pending[NDBOOT_RX_MAX];
    size_t length;
} NdbootRx;

/**
 * @brief CRC-16/XMODEM of words, high byte first (NdBootProtocol.cs Crc16).
 * @param words The words.
 * @param count How many.
 * @return The CRC; that of the words and their CRC is 0.
 */
uint16_t ndboot_crc16(const uint16_t *words, int count);

/**
 * @brief One word as three characters: 0x30 + bits 15-12, + bits 11-6, + bits 5-0.
 * @param word The word.
 * @param out  Gets the three characters.
 */
void ndboot_encode(uint16_t word, uint8_t out[3]);

/**
 * @brief Three characters back to a word.
 * @param in   The characters.
 * @param word Gets the word.
 * @return 0, or -1 for a character outside 0x30 to 0x6F.
 */
int ndboot_decode(const uint8_t in[3], uint16_t *word);

/**
 * @brief Build a frame: SOH, the command, the words and their CRC (BuildFrame).
 * @param command 'P' ping, 'W' write, 'R' read, 'G' go.
 * @param words   The words; NULL when count is 0.
 * @param count   How many, at most NDBOOT_BLOCK + 3.
 * @param out     Gets the bytes.
 * @param cap     Room in out.
 * @return Bytes, or 0 when it does not fit.
 */
size_t ndboot_frame(char command, const uint16_t *words, int count, uint8_t *out, size_t cap);

/**
 * @brief Keep received bytes (bit 7 stripped); the oldest are dropped when full.
 * @param rx     The bytes kept.
 * @param data   New bytes.
 * @param length How many.
 */
void ndboot_rx_feed(NdbootRx *rx, const uint8_t *data, size_t length);

/**
 * @brief Forget what was received (ClearPending, before a new command).
 * @param rx The bytes kept.
 */
void ndboot_rx_clear(NdbootRx *rx);

/**
 * @brief Look for a text, the loader's banner "enabled!" (WaitForTextAsync); what is up to its
 *        end is dropped when it is found.
 * @param rx   The bytes kept.
 * @param text The text.
 * @return true when it came.
 */
bool ndboot_rx_text(NdbootRx *rx, const char *text);

/**
 * @brief Read a complete reply to a command, if it is there (TryParseReply): ACK and the words
 *        the command answers with (P 3, W 1, G 1, R 2 + n + 1 with its CRC), or NAK and one
 *        word, the last block written that was taken. The reply is dropped from rx.
 * @param rx      The bytes kept.
 * @param command The command letter.
 * @param words   Gets the words.
 * @param cap     Room in words; at least NDBOOT_REPLY_MAX for a read.
 * @param nak     Gets true for a NAK.
 * @return Words read; -1 while the reply is not complete; -2 for a reply that cannot be read
 *         (a character outside the alphabet, or more words than cap), which is dropped.
 */
int ndboot_rx_reply(NdbootRx *rx, char command, uint16_t *words, int cap, bool *nak);

/**
 * @brief The words of an ACK reply to a command that have come so far, the reply left in rx:
 *        for showing a READ word by word while it comes.
 * @param rx      The bytes kept.
 * @param command The command letter.
 * @param words   Gets the words: every complete group of three characters up to the first that
 *                cannot be read.
 * @param cap     Room in words.
 * @return Words read, 0 or more; -1 when no ACK of that command is there (a NAK included).
 */
int ndboot_rx_peek(const NdbootRx *rx, char command, uint16_t *words, int cap);

#endif
