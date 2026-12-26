/*
 * board_sd.h - is a card in the microSD socket of the RP2350pc, what is it, and its blocks read
 * and written (512 bytes each) for FatFs. Files go on the USB stick when one is in, else on the
 * card (Ronny, 7 and 10 December 2026; usb_storage.c chooses).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef BOARD_SD_H
#define BOARD_SD_H

#include <stdbool.h>
#include <stdint.h>

/** What the card said. */
typedef struct
{
    bool present;        /**< a card answered CMD0 */
    bool ready;          /**< it finished its start (ACMD41) */
    bool high_capacity;  /**< SDHC or SDXC (OCR bit 30, CCS) */
    uint64_t bytes;      /**< size from the CSD register; 0 when not read */
    uint8_t maker;       /**< CID manufacturer id */
    char oem[3];         /**< CID OEM id, two characters */
    char name[6];        /**< CID product name, five characters */
    uint8_t revision;    /**< CID product revision, n.m as one byte */
    uint32_t serial;     /**< CID serial number */
    uint16_t year;       /**< CID date made */
    uint8_t month;
    char failed[32];     /**< the step that did not answer, when !ready; empty otherwise */
} BoardSd;

/**
 * @brief Ask the card. Takes a few milliseconds with no card, up to a second with one.
 *        Core 0 only; uses SPI1 on GPIO9 (CS), 10 (clock), 11 (to card), 24 (from card).
 * @param out Gets what the card said.
 */
void board_sd_probe(BoardSd *out);

/*
 * After a probe that found a ready card the card stays started (SPI1 on, at FAST_HZ) and its
 * blocks can be read and written. A later probe then only asks the card's status (CMD13); a
 * card that does not answer is taken as gone and started again from the beginning.
 */

/**
 * @brief Is a card started and ready for block reads and writes?
 * @return true when it is.
 */
bool board_sd_is_open(void);

/**
 * @brief The card's size in 512-byte blocks.
 * @return The count; 0 when no card is open.
 */
uint32_t board_sd_blocks(void);

/**
 * @brief Read one 512-byte block.
 * @param block Block number from 0.
 * @param out   512 bytes.
 * @return 0, or -1 (no card, no answer, or a read error token).
 */
int board_sd_read(uint32_t block, uint8_t out[512]);

/**
 * @brief What runs while the card is busy, so that USB is not held up by a card write.
 * @param waiting Called between the tries of a wait; it must not use the card. NULL: nothing.
 */
void board_sd_set_waiting(void (*waiting)(void));

/**
 * @brief Write one 512-byte block and wait until the card has finished it.
 * @param block Block number from 0.
 * @param data  512 bytes.
 * @return 0, or -1 (no card, the card refused the data, or it stayed busy).
 */
int board_sd_write(uint32_t block, const uint8_t data[512]);

/**
 * @brief The SPI clock after the start (a test of what the card takes; default FAST_HZ).
 * @param hz 400000 to 25000000; other values keep the speed.
 * @return The clock the SPI really runs at (the open card), or the one asked for.
 */
uint32_t board_sd_set_speed(uint32_t hz);

/**
 * @brief Why the last write failed: the step and what the card answered.
 * @return Text; "" before any failure.
 */
const char *board_sd_failed(void);

/**
 * @brief Write blocks that follow each other with one command (CMD25, WRITE_MULTIPLE_BLOCK):
 *        the card's busy time comes once per block, not a whole command per block (the way
 *        carlk3's Pico FatFs driver and Zephyr's SD driver write; 10 December 2026).
 * @param block    First block number.
 * @param data     count x 512 bytes.
 * @param count    Blocks; 1 is written with CMD24.
 * @param progress Called after each block with the blocks written so far; NULL for none.
 * @return 0, or -1 (no card, the card refused a block, or it stayed busy).
 */
int board_sd_write_blocks(uint32_t block, const uint8_t *data, uint32_t count,
                          void (*progress)(uint32_t written));

#endif
