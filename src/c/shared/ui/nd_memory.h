/*
 * nd_memory.h - the words of the ND machine's memory that the OPCOM tool has read or written,
 * kept once for all its pages: a word read on the Memory page is known on the Code page and
 * the other way round (Ronny, 22 December 2026).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * No allocation and a fixed size, for the RP2350pc board: ND_MEMORY_BLOCKS blocks of
 * ND_MEMORY_BLOCK_WORDS words, each block with the address of its first word and one "known"
 * bit per word. A block whose words are all unknown is free. When no block is free the one
 * filled least recently (by nd_memory_put) is taken for the new address; reading with
 * nd_memory_get does not count, so a page can be drawn from a const store.
 *
 * One NdMemory is used by one thread. A zeroed NdMemory is empty.
 */
#ifndef ND_MEMORY_H
#define ND_MEMORY_H

#include <stdbool.h>
#include <stdint.h>

#define ND_MEMORY_BLOCK_WORDS 64 /**< words of a block: one bit each in a uint64_t */
/** Blocks in all. The Memory page shows 128 words (3 blocks at most), the Code page 15 (2 at
    most); 32 blocks keep 2048 words, so pages looked at before stay known as well. RAM:
    32 x (64 x 2 bytes of words + 8 known bits + 4 stamp + 2 tag + 2 padding) = 32 x 144 =
    4608 bytes, and the clock with its padding 8: 4616 bytes on the PC and the board (sizeof
    checked in test_opcom.c). */
#define ND_MEMORY_BLOCKS 32

/** One block: ND_MEMORY_BLOCK_WORDS words from address tag * ND_MEMORY_BLOCK_WORDS. */
typedef struct
{
    uint64_t known; /**< bit i: words[i] holds the machine's word; 0: the block is free */
    uint32_t stamp; /**< NdMemory.clock when last filled; the smallest is taken first */
    uint16_t tag;   /**< the address of words[0] divided by ND_MEMORY_BLOCK_WORDS */
    uint16_t words[ND_MEMORY_BLOCK_WORDS];
} NdMemoryBlock;

/** The store. Zero it before use (or call nd_memory_forget_all). */
typedef struct
{
    NdMemoryBlock blocks[ND_MEMORY_BLOCKS];
    uint32_t clock; /**< counts the puts, for NdMemoryBlock.stamp */
} NdMemory;

/**
 * @brief The word at an address, if it is known.
 * @param mem     The store.
 * @param address The ND address.
 * @param value   Gets the word when it is known (left alone otherwise); may be NULL.
 * @return true when the word is known.
 */
bool nd_memory_get(const NdMemory *mem, uint16_t address, uint16_t *value);

/**
 * @brief The machine holds this word at this address now (it was read, or written).
 * @param mem     The store.
 * @param address The ND address.
 * @param value   The word.
 */
void nd_memory_put(NdMemory *mem, uint16_t address, uint16_t value);

/**
 * @brief Words from `from` on are unknown from now; the range wraps at 0177777.
 * @param mem   The store.
 * @param from  The first address.
 * @param count Words, 0 to 65536.
 */
void nd_memory_forget_range(NdMemory *mem, uint16_t from, uint32_t count);

/**
 * @brief Every word is unknown from now.
 * @param mem The store.
 */
void nd_memory_forget_all(NdMemory *mem);

#endif
