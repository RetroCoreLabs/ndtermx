/*
 * nd_memory.c - the one store of known ND memory words of the OPCOM tool (nd_memory.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "nd_memory.h"

#include <stddef.h>
#include <string.h>

/* The index of the block that holds address, or -1. A free block (known == 0) holds nothing,
   whatever its tag says. */
static int find_block(const NdMemory *mem, uint16_t address)
{
    const uint16_t tag = (uint16_t)(address / ND_MEMORY_BLOCK_WORDS);

    for (int i = 0; i < ND_MEMORY_BLOCKS; i++)
    {
        if ((mem->blocks[i].known != 0u) && (mem->blocks[i].tag == tag))
        {
            return i;
        }
    }
    return -1;
}

/* A block to hold a new address: a free one, else the one filled least recently. */
static NdMemoryBlock *take_block(NdMemory *mem)
{
    NdMemoryBlock *oldest = &mem->blocks[0];

    for (int i = 0; i < ND_MEMORY_BLOCKS; i++)
    {
        NdMemoryBlock *const block = &mem->blocks[i];

        if (block->known == 0u)
        {
            return block;
        }
        /* unsigned difference: still right after the clock wraps at 2^32 puts */
        if ((uint32_t)(mem->clock - block->stamp) > (uint32_t)(mem->clock - oldest->stamp))
        {
            oldest = block;
        }
    }
    oldest->known = 0u;
    return oldest;
}

bool nd_memory_get(const NdMemory *mem, uint16_t address, uint16_t *value)
{
    const unsigned at = (unsigned)address % ND_MEMORY_BLOCK_WORDS;
    int index = -1;

    if (mem == NULL)
    {
        return false;
    }
    index = find_block(mem, address);
    if ((index < 0) || ((mem->blocks[index].known & ((uint64_t)1u << at)) == 0u))
    {
        return false;
    }
    if (value != NULL)
    {
        *value = mem->blocks[index].words[at];
    }
    return true;
}

void nd_memory_put(NdMemory *mem, uint16_t address, uint16_t value)
{
    NdMemoryBlock *block = NULL;
    const unsigned at = (unsigned)address % ND_MEMORY_BLOCK_WORDS;
    int index = -1;

    if (mem == NULL)
    {
        return;
    }
    index = find_block(mem, address);
    if (index >= 0)
    {
        block = &mem->blocks[index];
    }
    else
    {
        block = take_block(mem);
        block->tag = (uint16_t)(address / ND_MEMORY_BLOCK_WORDS);
    }
    mem->clock++;
    block->stamp = mem->clock;
    block->words[at] = value;
    block->known |= (uint64_t)1u << at;
}

void nd_memory_forget_range(NdMemory *mem, uint16_t from, uint32_t count)
{
    if (mem == NULL)
    {
        return;
    }
    if (count >= 65536u)
    {
        nd_memory_forget_all(mem);
        return;
    }
    /* each known word of each block: block by block rather than word by word, so a range of
       64K words costs ND_MEMORY_BLOCKS x ND_MEMORY_BLOCK_WORDS steps, not 64K searches */
    for (int i = 0; i < ND_MEMORY_BLOCKS; i++)
    {
        NdMemoryBlock *const block = &mem->blocks[i];
        const unsigned first = (unsigned)block->tag * ND_MEMORY_BLOCK_WORDS;

        for (unsigned w = 0u; (w < ND_MEMORY_BLOCK_WORDS) && (block->known != 0u); w++)
        {
            /* the distance from `from`, modulo 64K: the range wraps at 0177777 */
            const uint16_t distance = (uint16_t)(first + w - (unsigned)from);

            if ((uint32_t)distance < count)
            {
                block->known &= ~((uint64_t)1u << w);
            }
        }
    }
}

void nd_memory_forget_all(NdMemory *mem)
{
    if (mem == NULL)
    {
        return;
    }
    memset(mem, 0, sizeof *mem);
}
