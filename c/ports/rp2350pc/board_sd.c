/*
 * board_sd.c - the microSD socket of the RP2350pc asked who is in it (board_sd.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Wiring (c/docs/rp2350pc/hardware.md, KICAD): CLK GPIO10, CMD GPIO11, DAT0 GPIO24, DAT3/CS
 * GPIO9, SPI mode; the card-detect link R96 is not fitted, so a card is found only by asking.
 * GPIO9/10/11/24 are SPI1 CSn, SCLK, TX and RX (pico-sdk io_bank0.h FUNCSEL values); CS is
 * driven as a plain output, so it stays low over a whole command and its answer.
 *
 * The steps are those of the SD Physical Layer Simplified Specification for SPI mode, from
 * memory, not checked against the document (not downloaded): 74+ clocks with CS high, CMD0
 * (answer 01h), CMD8 with 1AAh (an SD 2.0 card echoes it), ACMD41 with HCS until the answer is
 * 00h, CMD58 for the OCR (bit 30 CCS: SDHC/SDXC), CMD9 for the CSD, CMD10 for the CID. Each
 * step that fails is named in BoardSd.failed, so the board's log shows where it stopped.
 */
#include "board_sd.h"

#include <stdio.h>
#include <string.h>

#include "hardware/gpio.h"
#include "hardware/watchdog.h"
#include "hardware/spi.h"
#include "pico/time.h"

#define SD_CS   9u
#define SD_CLK  10u
#define SD_MOSI 11u
#define SD_MISO 24u

#define SLOW_HZ 400000u   /* a card starts at 400 kHz at most */
/* After the start. 25 MHz is the most a card takes in default speed; 12 MHz is a choice with
   room, as the lines go through the board without series parts tested here (not measured). */
#define FAST_HZ 12000000u
#define WAIT_MS 500u      /* most time a read token or the busy after a write may take (choice) */
#define TRIES   8         /* bytes to wait for an answer (NCR is at most 8) */

static uint8_t xfer(uint8_t byte)
{
    uint8_t in = 0xFFu;

    (void)spi_write_read_blocking(spi1, &byte, &in, 1u);
    return in;
}

static void select_card(bool on)
{
    gpio_put(SD_CS, !on);
    (void)xfer(0xFFu); /* one more byte of clock between commands */
}

/* Send a command; return its first answer byte (R1), 0xFF when none came. CRC is only
   checked by the card for CMD0 and CMD8 in SPI mode; both have their right CRC here. */
static uint8_t command(uint8_t index, uint32_t arg)
{
    const uint8_t crc = (index == 0u) ? 0x95u : ((index == 8u) ? 0x87u : 0x01u);
    const uint8_t frame[6] = {(uint8_t)(0x40u | index), (uint8_t)(arg >> 24u),
                              (uint8_t)(arg >> 16u), (uint8_t)(arg >> 8u), (uint8_t)arg, crc};
    uint8_t r1 = 0xFFu;

    for (size_t i = 0u; i < sizeof frame; i++)
    {
        (void)xfer(frame[i]);
    }
    for (int i = 0; (i < TRIES) && ((r1 & 0x80u) != 0u); i++)
    {
        r1 = xfer(0xFFu);
    }
    return r1;
}

/* A data block after a command (CSD or CID): wait for the start token FEh, read 16 bytes and
   the 2 CRC bytes. */
static bool read_register(uint8_t index, uint8_t out[16])
{
    if (command(index, 0u) != 0x00u)
    {
        return false;
    }
    uint8_t token = 0xFFu;

    for (int i = 0; (i < 1000) && (token == 0xFFu); i++)
    {
        token = xfer(0xFFu);
    }
    if (token != 0xFEu)
    {
        return false;
    }
    for (int i = 0; i < 16; i++)
    {
        out[i] = xfer(0xFFu);
    }
    (void)xfer(0xFFu);
    (void)xfer(0xFFu);
    return true;
}

/* Bits hi..lo of a 128-bit register sent most significant byte first. */
static uint32_t bits(const uint8_t reg[16], int hi, int lo)
{
    uint32_t value = 0u;

    for (int bit = hi; bit >= lo; bit--)
    {
        const int byte = 15 - (bit / 8);

        value = (value << 1u) | ((uint32_t)(reg[byte] >> (bit % 8)) & 1u);
    }
    return value;
}

/* CSD version 2 (SDHC/SDXC): (C_SIZE + 1) x 512 KB. Version 1: (C_SIZE + 1) x
   2^(C_SIZE_MULT + 2) x 2^READ_BL_LEN. */
static uint64_t csd_bytes(const uint8_t csd[16])
{
    if (bits(csd, 127, 126) == 1u)
    {
        return ((uint64_t)bits(csd, 69, 48) + 1u) * 512u * 1024u;
    }
    const uint64_t blocks = ((uint64_t)bits(csd, 73, 62) + 1u) << (bits(csd, 49, 47) + 2u);

    return blocks << bits(csd, 83, 80);
}

static void read_cid(const uint8_t cid[16], BoardSd *sd)
{
    sd->maker = cid[0];
    sd->oem[0] = (char)cid[1];
    sd->oem[1] = (char)cid[2];
    sd->oem[2] = '\0';
    for (int i = 0; i < 5; i++)
    {
        const char c = (char)cid[3 + i];

        sd->name[i] = ((c >= ' ') && (c <= '~')) ? c : '?';
    }
    sd->name[5] = '\0';
    sd->revision = cid[8];
    sd->serial = ((uint32_t)cid[9] << 24u) | ((uint32_t)cid[10] << 16u) |
                 ((uint32_t)cid[11] << 8u) | cid[12];
    sd->year = (uint16_t)(2000u + (((uint32_t)(cid[13] & 0x0Fu) << 4u) | (cid[14] >> 4u)));
    sd->month = cid[14] & 0x0Fu;
}

static bool fail(BoardSd *sd, const char *step)
{
    (void)snprintf(sd->failed, sizeof sd->failed, "%s", step);
    return false;
}

/* Start the card: CMD8, then ACMD41 for up to a second, then CMD58. */
static bool start_card(BoardSd *sd)
{
    uint8_t r7[4] = {0};
    const bool v2 = command(8u, 0x1AAu) == 0x01u;

    for (int i = 0; v2 && (i < 4); i++)
    {
        r7[i] = xfer(0xFFu);
    }
    if (v2 && (r7[3] != 0xAAu))
    {
        return fail(sd, "CMD8 echo");
    }
    const absolute_time_t until = make_timeout_time_ms(1000u);
    uint8_t r1 = 0xFFu;

    while ((r1 != 0x00u) && !time_reached(until))
    {
        (void)command(55u, 0u);
        r1 = command(41u, v2 ? 0x40000000u : 0u);
    }
    if (r1 != 0x00u)
    {
        return fail(sd, "ACMD41");
    }
    if (v2 && (command(58u, 0u) == 0x00u))
    {
        uint8_t ocr[4];

        for (int i = 0; i < 4; i++)
        {
            ocr[i] = xfer(0xFFu);
        }
        sd->high_capacity = (ocr[0] & 0x40u) != 0u;
    }
    return true;
}

static bool s_open;     /* started and kept on after a probe (board_sd.h) */
static char s_why[48];
static uint32_t s_fast_hz = FAST_HZ; /* board_sd_set_speed */
/* Inside a CMD25 run. The progress callback paints the status line, which makes the Hardware
   page again, which probes the card: a CMD13 sent into an open CMD25 broke the format
   (measured 10 December 2026: data response 00 or FF at random blocks; the same format without
   the progress callback worked). A probe now returns what it knows while this is set. */
static bool s_writing;  /* the step the last failed write stopped at (board_sd_failed) */
static BoardSd s_card;  /* what that probe found */

/* Stop using the card: SPI off, CS high. */
static void close_card(void)
{
    if (s_open)
    {
        select_card(false);
        spi_deinit(spi1);
        s_open = false;
    }
}

/* Is the open card still there? CMD13 (SEND_STATUS) answers R2: R1 and one more byte. */
static bool card_answers(void)
{
    const uint8_t r1 = command(13u, 0u);

    (void)xfer(0xFFu);
    return r1 == 0x00u;
}

void board_sd_probe(BoardSd *out)
{
    BoardSd sd;
    uint8_t reg[16];

    if (s_open && (s_writing || card_answers()))
    {
        if (out != NULL)
        {
            *out = s_card;
        }
        return;
    }
    close_card();
    memset(&sd, 0, sizeof sd);
    (void)spi_init(spi1, SLOW_HZ);
    gpio_set_function(SD_CLK, GPIO_FUNC_SPI);
    gpio_set_function(SD_MOSI, GPIO_FUNC_SPI);
    gpio_set_function(SD_MISO, GPIO_FUNC_SPI);
    gpio_pull_up(SD_MISO); /* no card: the line reads FFh, not noise */
    gpio_init(SD_CS);
    gpio_set_dir(SD_CS, GPIO_OUT);
    gpio_put(SD_CS, 1);
    for (int i = 0; i < 10; i++)
    {
        (void)xfer(0xFFu); /* 80 clocks with CS high */
    }
    select_card(true);
    sd.present = command(0u, 0u) == 0x01u;
    if (!sd.present)
    {
        (void)fail(&sd, "no answer to CMD0");
    }
    else if (start_card(&sd))
    {
        sd.ready = true;
        if (read_register(9u, reg))
        {
            sd.bytes = csd_bytes(reg);
        }
        else
        {
            (void)fail(&sd, "CMD9 (CSD)");
        }
        if (read_register(10u, reg))
        {
            read_cid(reg, &sd);
        }
        else
        {
            (void)fail(&sd, "CMD10 (CID)");
        }
    }
    if (sd.ready && (sd.bytes != 0u) && (sd.failed[0] == '\0'))
    {
        /* keep it started for block reads and writes */
        (void)spi_set_baudrate(spi1, s_fast_hz);
        (void)command(16u, 512u); /* SET_BLOCKLEN: SDSC cards; SDHC ignore it (fixed 512) */
        s_card = sd;
        s_open = true;
    }
    else
    {
        select_card(false);
        spi_deinit(spi1);
    }
    if (out != NULL)
    {
        *out = sd;
    }
}

bool board_sd_is_open(void)
{
    return s_open;
}

uint32_t board_sd_blocks(void)
{
    return s_open ? (uint32_t)(s_card.bytes / 512u) : 0u;
}

/* The address a block command takes: the block number on SDHC/SDXC, bytes on SDSC. */
static uint32_t address_of(uint32_t block)
{
    return s_card.high_capacity ? block : (block * 512u);
}

/* Run while the card is busy (board_sd_set_waiting); NULL: nothing. */
static void (*s_waiting)(void);

void board_sd_set_waiting(void (*waiting)(void))
{
    s_waiting = waiting;
}

/* Wait for a byte other than FFh (a token) or for FFh (not busy), up to WAIT_MS. The waiting
   hook runs between the tries: a write to the card kept the main loop for about 37 ms every
   2 s (the log flush, measured 12 December 2026), and in that time USB was not run, so the
   serial adapter was not read and its own buffer ran over (Ronny, the same day). */
static uint8_t wait_for(bool want_ff)
{
    const absolute_time_t until = make_timeout_time_ms(WAIT_MS);
    uint8_t in = xfer(0xFFu);

    while (((in == 0xFFu) != want_ff) && !time_reached(until))
    {
        if (s_waiting != NULL)
        {
            s_waiting();
        }
        in = xfer(0xFFu);
    }
    watchdog_update(); /* a slow card is not a hang */
    return in;
}

int board_sd_read(uint32_t block, uint8_t out[512])
{
    if (!s_open || (out == NULL) || (command(17u, address_of(block)) != 0x00u))
    {
        return -1;
    }
    if (wait_for(false) != 0xFEu) /* start token; 0x0n is a data error token */
    {
        return -1;
    }
    for (int i = 0; i < 512; i++)
    {
        out[i] = xfer(0xFFu);
    }
    (void)xfer(0xFFu); /* CRC, not checked in SPI mode */
    (void)xfer(0xFFu);
    return 0;
}

/* One data packet of a write: token, 512 bytes, CRC (not checked in SPI mode), then the data
   response (05h: accepted) and the busy time. */
static bool send_block(uint8_t token, const uint8_t *data)
{
    (void)xfer(token);
    for (int i = 0; i < 512; i++)
    {
        (void)xfer(data[i]);
    }
    (void)xfer(0xFFu);
    (void)xfer(0xFFu);
    const uint8_t answer = xfer(0xFFu);

    if ((answer & 0x1Fu) != 0x05u)
    {
        /* 0Bh: CRC error, 0Dh: write error (SD spec, data response token) */
        (void)snprintf(s_why, sizeof s_why, "data response %02X", answer);
        return false;
    }
    const uint32_t start_us = time_us_32();

    if (wait_for(true) != 0xFFu) /* the card holds the line low while busy */
    {
        (void)snprintf(s_why, sizeof s_why, "still busy after %lu us",
                       (unsigned long)(time_us_32() - start_us));
        return false;
    }
    return true;
}

uint32_t board_sd_set_speed(uint32_t hz)
{
    s_fast_hz = ((hz >= SLOW_HZ) && (hz <= 25000000u)) ? hz : s_fast_hz;
    return s_open ? spi_set_baudrate(spi1, s_fast_hz) : s_fast_hz;
}

const char *board_sd_failed(void)
{
    return s_why;
}

int board_sd_write_blocks(uint32_t block, const uint8_t *data, uint32_t count,
                          void (*progress)(uint32_t written))
{
    if ((count == 1u) || (data == NULL))
    {
        const int result = board_sd_write(block, data);

        if ((result == 0) && (progress != NULL))
        {
            progress(1u);
        }
        return result;
    }
    if (!s_open || (count == 0u))
    {
        return -1;
    }
    const uint8_t r1 = command(25u, address_of(block));

    if (r1 != 0x00u)
    {
        (void)snprintf(s_why, sizeof s_why, "CMD25 answered %02X", r1);
        return -1;
    }
    (void)xfer(0xFFu);
    bool ok = true;

    s_writing = true;
    uint32_t failed_at = count;

    for (uint32_t i = 0u; ok && (i < count); i++)
    {
        ok = send_block(0xFCu, &data[(size_t)i * 512u]); /* FCh: a block of CMD25 */
        failed_at = ok ? count : i;
        if (ok && (progress != NULL))
        {
            progress(i + 1u);
        }
    }
    (void)xfer(0xFDu); /* stop token, sent after a failed block too, so the card leaves CMD25 */
    (void)xfer(0xFFu);
    const bool idle = wait_for(true) == 0xFFu;

    s_writing = false;
    if (!ok)
    {
        const size_t used = strlen(s_why);

        (void)snprintf(&s_why[used], sizeof s_why - used, ", block %lu of %lu",
                       (unsigned long)(failed_at + 1u), (unsigned long)count);
    }
    else if (!idle)
    {
        (void)snprintf(s_why, sizeof s_why, "busy after the stop token");
    }
    return (ok && idle) ? 0 : -1;
}

int board_sd_write(uint32_t block, const uint8_t data[512])
{
    if (!s_open || (data == NULL))
    {
        return -1;
    }
    const uint8_t r1 = command(24u, address_of(block));

    if (r1 != 0x00u)
    {
        (void)snprintf(s_why, sizeof s_why, "CMD24 answered %02X", r1);
        return -1;
    }
    (void)xfer(0xFFu);
    return send_block(0xFEu, data) ? 0 : -1; /* FEh: the start token of a single block */
}
