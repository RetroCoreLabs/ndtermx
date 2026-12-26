/*
 * hdmi.c - HDMI (DVI signalling) from a 1-bit picture through the RP2350 HSTX block.
 *
 * Built on the pico-examples program hstx/dvi_out_hstx_encoder (BSD-3-Clause, Raspberry Pi):
 * the timing, the TMDS control symbols, the HSTX set-up and the two DMA channels that take
 * turns are from there. What differs:
 * - The picture is 1 bit a pixel. The HSTX TMDS encoder can not make a full-bright colour from
 *   one bit (it takes the bits of a lane from bit 7 down, RP2350 datasheet EXPAND_TMDS: one bit
 *   is level 128), so each line is first turned into 640 bytes of RGB332 in a line buffer, one
 *   line ahead of the screen, by a table of 256 entries x 8 pixels.
 * - The clock: the example leaves the HSTX at 125 MHz; pico-sdk 2.3.1 runs the RP2350 at
 *   150 MHz and feeds clk_hstx from clk_sys (runtime_init_clocks.c), so main sets the mode's
 *   clock (HdmiTiming.sys_clock_khz): 2 bits a cycle, 10 bits a dot.
 * - Two modes, with the sync words built for each at start (their sync polarity differs).
 *
 * The pins: HSTX outputs 0..7 are GPIO12..19 (RP2350 datasheet, HSTX). On the RP2350pc D0 is
 * GPIO12/13, CLK GPIO14/15, D2 GPIO16/17, D1 GPIO18/19 (docs/c/rp2350pc/hardware.md, KICAD),
 * the same order as the Pico DVI Sock the example was written for.
 *
 * Core 1 runs the video: its DMA interrupt comes once a line (about 31,000 times a second) and
 * makes the next line, so on core 0 it held up the USB host interrupt every time. Both
 * known-good programs that run video and the USB host together on this kind of chip do the
 * same split: Paul Robson's rp2350-modules for this board (modules/dvi/library/setup.c,
 * multicore_launch_core1(dvi_core1_main)) and reload-emulator (platforms/rp2040/systems/oric/
 * src/oric.c, video interrupt registered from core 1). Seen on the board before the change
 * (6 December 2026): TinyUSB hung while setting up the keyboard and the watchdog restarted it.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "hdmi.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/structs/bus_ctrl.h"
#include "hardware/structs/hstx_ctrl.h"
#include "hardware/structs/hstx_fifo.h"
#include "hardware/timer.h"
#include "pico/multicore.h"

/* TMDS control symbols of lane 0, indexed by (vsync level << 1) | hsync level (DVI 1.0, as in
 * the example); lanes 1 and 2 send symbol 00. */
static const uint32_t k_tmds_ctrl[4] = {0x354u, 0x0abu, 0x154u, 0x2abu};

/* The modes, in the order of HdmiMode. 640 x 480: the example's numbers, both syncs low,
 * 25.2 MHz. 720 x 400 at 70 Hz: Linux drivers/gpu/drm/drm_edid.c, established timing
 * "720x400@70Hz": 28.32 MHz, 720 738 846 900, 400 412 414 449, hsync low, vsync high.
 * 720 x 480 at 60 Hz: the same file, CEA mode 2 "720x480@60Hz 4:3": 27.000 MHz, 720 736 798 858,
 * 480 489 495 525, both syncs low; clk_sys 135 MHz, which the pico-sdk's check_sys_clock_khz
 * reaches with the default REFDIV 1 (VCO 1080 MHz / 4 / 2). 640 x 400 at 70 Hz: the lines of
 * 640 x 480 with the 449 lines and sync directions of 720 x 400, as the VGA's 400-line modes
 * did (from memory, no source read); the 640 x 350 text then fills the most of the screen.
 * Only used when picked (video_mode_at_start). */
static const HdmiTiming k_timings[HDMI_MODE_COUNT] = {
    {640, 480, 126000u, 16u, 96u, 48u, 10u, 2u, 33u, false, false},
    {720, 400, 141600u, 18u, 108u, 54u, 12u, 2u, 35u, false, true},
    {720, 480, 135000u, 16u, 62u, 60u, 9u, 6u, 30u, false, false},
    {640, 400, 126000u, 16u, 96u, 48u, 12u, 2u, 35u, false, true},
};
static const char *const k_names[HDMI_MODE_COUNT] = {"640x480", "720x400", "720x480", "640x400"};

#define MAX_WIDTH 720u

#define HSTX_CMD_RAW_REPEAT (0x1u << 12u)
#define HSTX_CMD_TMDS       (0x2u << 12u)
#define HSTX_CMD_NOP        (0xfu << 12u)

/* The two DMA channels, claimed from the pico-sdk (dma_claim_unused_channel) so nothing else
 * gets them. */
static uint32_t s_ch_ping;
static uint32_t s_ch_pong;

/* Command lists of a blank line (vsync off and on) and the head of an active line, made for the
 * mode by build_lists. */
#define BLANK_WORDS   7u /* the commands of a blank line; the rest of its buffer is NOP */
#define VACTIVE_WORDS 9u
/*
 * Every list is in its own 1 KB-aligned buffer and both channels read in a 1 KB ring
 * (channel_config_set_ring). Why: when the interrupt is late, the chain starts the other
 * channel before it was reloaded, and the RP2350 DMA then runs the same count again from where
 * its read address stopped (RP2350 datasheet 12.6.2.2, "Transfer count"): past the end of the
 * buffer, into other RAM, which the HSTX took as commands. Seen on the board 7 December 2026:
 * lines 3.6 times too short and the monitor black for good. With the ring such a run stays in
 * its own buffer: it sends the NOPs after the list and wraps to its start, one wrong line, and
 * the next reload puts it right.
 *
 * The transfers are the lists' exact lengths, not the whole buffer: an HSTX NOP does take
 * time. Sending all 256 words made each line longer: 58.0 frames a second instead of 60.0,
 * measured on the board the same day.
 */
#define RING_BITS  10u
#define RING_WORDS ((1u << RING_BITS) / 4u)
static uint32_t s_vblank_vsync_off[RING_WORDS] __attribute__((aligned(1u << RING_BITS)));
static uint32_t s_vblank_vsync_on[RING_WORDS] __attribute__((aligned(1u << RING_BITS)));

/* The mode's timing, copied into RAM: the interrupt reads it on every line, and k_timings is in
 * flash. A flash read on core 1 waits whenever core 0 misses the flash cache, and for the whole
 * of a settings save (flash_store.c). Seen on the board 7 December 2026: the interrupt was late
 * about 10 times a second in the keyboard build. */
static HdmiTiming s_timing;
static const HdmiTiming *s_t = &s_timing;
static uint32_t s_total_lines;
static uint32_t s_first_active;
static uint32_t s_stride; /* bytes of a row of the picture */
static const uint8_t *s_picture;
/* 8 RGB332 pixels for each byte of the picture, as two words (little endian: pixel 0 first). */
static uint32_t s_expand[256][2];
/* Two line buffers: one is being sent while the next line is made in the other. Each holds the
 * active line's command list (s_vactive) and then its 640 RGB332 pixels, so that a line is ONE
 * DMA transfer. The example sends the command list and the pixels as two transfers; then the
 * interrupt has only the few microseconds of the command list to reload the channel that
 * finished, and with USB serial running beside it (same interrupt priority) it was late: the
 * channel restarted from stale addresses, the board counted about 207 frames a second instead
 * of 60 (measured 6 December 2026) and the monitor showed nothing. With one transfer a line it
 * has a whole line, about 30 microseconds. */
#define LINE_WORDS (VACTIVE_WORDS + (MAX_WIDTH / 4u))
_Static_assert(LINE_WORDS <= RING_WORDS, "a line fits its ring buffer");
static uint32_t s_line[2][RING_WORDS] __attribute__((aligned(1u << RING_BITS)));
static uint32_t s_line_words; /* of the mode: head and pixels */
static bool s_pong;
static uint32_t s_scanline = 2u;
static bool s_sending; /* between hdmi_start and hdmi_stop */
static volatile uint32_t s_frames; /* written in the DMA interrupt, read by main */
/* What the DMA interrupt saw, for the log (hdmi_counts): measurement, no action. */
static uint32_t s_min_frame_us;   /* three quarters of the mode's frame time */
static uint32_t s_frame_start_us; /* when line 0 last came; 0: not yet */
static volatile HdmiCounts s_count;

/* RGB332 as the example sets up the lanes: bits 7:5, 4:2 and 1:0 go to TMDS lanes 2, 1, 0. Lane 1
 * is green; lanes 2 and 0 are red and blue (the example names them so; not checked on a screen). */
static uint8_t rgb332(uint32_t rgb)
{
    const uint32_t r = (rgb >> 16u) & 0xFFu;
    const uint32_t g = (rgb >> 8u) & 0xFFu;
    const uint32_t b = rgb & 0xFFu;

    return (uint8_t)((r & 0xE0u) | ((g & 0xE0u) >> 3u) | ((b & 0xC0u) >> 6u));
}

/* Line y of the picture into a line buffer. */
static void __not_in_flash_func(expand_line)(uint32_t y, uint32_t *line)
{
    const uint8_t *in = &s_picture[y * s_stride];
    uint32_t *const out = &line[VACTIVE_WORDS];

    for (uint32_t i = 0u; i < s_stride; i++)
    {
        out[(2u * i)] = s_expand[in[i]][0];
        out[(2u * i) + 1u] = s_expand[in[i]][1];
    }
}

/* A DMA channel finished: give it the line after the one the other channel is sending now.
 * An active line y is made into buffer y & 1 here; the other buffer is being sent. */
static void __not_in_flash_func(dma_irq_handler)(void)
{
    const uint32_t ch_num = s_pong ? s_ch_pong : s_ch_ping;
    dma_channel_hw_t *const ch = &dma_hw->ch[ch_num];
    const uint32_t both = (1u << s_ch_ping) | (1u << s_ch_pong);
    const uint32_t done = dma_hw->ints0 & both;

    /* Counted only, to see what happens on the board (hdmi_counts); the handling is the
       example's take-turns as before. */
    s_count.irqs++;
    s_count.none += (done == 0u) ? 1u : 0u;
    s_count.both += (done == both) ? 1u : 0u;
    s_count.other += ((done & (1u << ch_num)) == 0u) ? 1u : 0u;
    dma_hw->intr = 1u << ch_num;
    s_pong = !s_pong;
    if ((s_scanline >= s_t->v_front) && (s_scanline < (s_t->v_front + s_t->v_sync)))
    {
        ch->read_addr = (uintptr_t)s_vblank_vsync_on;
        ch->transfer_count = BLANK_WORDS;
    }
    else if (s_scanline < s_first_active)
    {
        ch->read_addr = (uintptr_t)s_vblank_vsync_off;
        ch->transfer_count = BLANK_WORDS;
    }
    else
    {
        const uint32_t y = s_scanline - s_first_active;

        expand_line(y, s_line[y & 1u]);
        ch->read_addr = (uintptr_t)s_line[y & 1u];
        ch->transfer_count = s_line_words;
    }
    s_scanline = (s_scanline + 1u) % s_total_lines;
    if (s_scanline != 0u)
    {
        return;
    }
    const uint32_t now_us = time_us_32();

    s_count.short_frames +=
        ((s_frame_start_us != 0u) && ((now_us - s_frame_start_us) < s_min_frame_us)) ? 1u : 0u;
    s_frame_start_us = now_us;
    s_frames++;
}

/* The table of 8 pixels a byte: bit 7 is the leftmost pixel (RT_PIXEL_MONO1); a 1 bit is the
 * foreground, a 0 bit the background, each cut to RGB332 (3 bits red and green, 2 blue), so a
 * dark background such as 0x001911 can come out black. */
static void make_table(uint32_t foreground, uint32_t background)
{
    const uint32_t on = rgb332(foreground);
    const uint32_t off = rgb332(background);

    for (uint32_t v = 0u; v < 256u; v++)
    {
        for (uint32_t half = 0u; half < 2u; half++)
        {
            uint32_t word = 0u;

            for (uint32_t p = 0u; p < 4u; p++)
            {
                const uint32_t bit = 7u - ((half * 4u) + p);

                word |= ((((v >> bit) & 1u) != 0u) ? on : off) << (8u * p);
            }
            s_expand[v][half] = word;
        }
    }
}

/* HSTX: RGB332 into the TMDS encoders, the pin pairs, and the serial clock. The example's
 * settings (dvi_out_hstx_encoder.c). */
static void setup_hstx(void)
{
    hstx_ctrl_hw->expand_tmds = (2u << HSTX_CTRL_EXPAND_TMDS_L2_NBITS_LSB) |
                                (0u << HSTX_CTRL_EXPAND_TMDS_L2_ROT_LSB) |
                                (2u << HSTX_CTRL_EXPAND_TMDS_L1_NBITS_LSB) |
                                (29u << HSTX_CTRL_EXPAND_TMDS_L1_ROT_LSB) |
                                (1u << HSTX_CTRL_EXPAND_TMDS_L0_NBITS_LSB) |
                                (26u << HSTX_CTRL_EXPAND_TMDS_L0_ROT_LSB);
    /* Pixels come 4 to a word, 8 bits each; a control symbol is a whole word. */
    hstx_ctrl_hw->expand_shift = (4u << HSTX_CTRL_EXPAND_SHIFT_ENC_N_SHIFTS_LSB) |
                                 (8u << HSTX_CTRL_EXPAND_SHIFT_ENC_SHIFT_LSB) |
                                 (1u << HSTX_CTRL_EXPAND_SHIFT_RAW_N_SHIFTS_LSB) |
                                 (0u << HSTX_CTRL_EXPAND_SHIFT_RAW_SHIFT_LSB);
    /* A clock period of 5 cycles, a pop every 5 cycles, 2 bits out each cycle. */
    hstx_ctrl_hw->csr = 0u;
    hstx_ctrl_hw->csr = HSTX_CTRL_CSR_EXPAND_EN_BITS | (5u << HSTX_CTRL_CSR_CLKDIV_LSB) |
                        (5u << HSTX_CTRL_CSR_N_SHIFTS_LSB) | (2u << HSTX_CTRL_CSR_SHIFT_LSB) |
                        HSTX_CTRL_CSR_EN_BITS;
    /* CLK on outputs 2/3 (GPIO14/15); lanes 0, 1, 2 on outputs 0, 6, 4 (D0 GPIO12/13,
       D1 GPIO18/19, D2 GPIO16/17); the second pin of a pair inverted. */
    static const uint32_t k_lane_to_output_bit[3] = {0u, 6u, 4u};

    hstx_ctrl_hw->bit[2] = HSTX_CTRL_BIT0_CLK_BITS;
    hstx_ctrl_hw->bit[3] = HSTX_CTRL_BIT0_CLK_BITS | HSTX_CTRL_BIT0_INV_BITS;
    for (uint32_t lane = 0u; lane < 3u; lane++)
    {
        const uint32_t bit = k_lane_to_output_bit[lane];
        const uint32_t sel = ((lane * 10u) << HSTX_CTRL_BIT0_SEL_P_LSB) |
                             (((lane * 10u) + 1u) << HSTX_CTRL_BIT0_SEL_N_LSB);

        hstx_ctrl_hw->bit[bit] = sel;
        hstx_ctrl_hw->bit[bit + 1u] = sel | HSTX_CTRL_BIT0_INV_BITS;
    }
    for (uint32_t pin = 12u; pin <= 19u; pin++)
    {
        gpio_set_function(pin, GPIO_FUNC_HSTX);
    }
}

/* Two channels, each one transfer and then the other; the interrupt reloads the one that
 * finished. The interrupt itself is switched on by core 1 (video_core1). */
static void setup_dma(void)
{
    s_ch_ping = (uint32_t)dma_claim_unused_channel(true);
    s_ch_pong = (uint32_t)dma_claim_unused_channel(true);
    for (uint32_t i = 0u; i < 2u; i++)
    {
        const uint32_t ch = (i == 0u) ? s_ch_ping : s_ch_pong;
        dma_channel_config c = dma_channel_get_default_config(ch);

        channel_config_set_chain_to(&c, (i == 0u) ? s_ch_pong : s_ch_ping);
        channel_config_set_dreq(&c, DREQ_HSTX);
        channel_config_set_ring(&c, false, RING_BITS); /* read side: see RING_BITS */
        dma_channel_configure(ch, &c, &hstx_fifo_hw->fifo, s_vblank_vsync_off, BLANK_WORDS,
                              false);
    }
    dma_hw->ints0 = (1u << s_ch_ping) | (1u << s_ch_pong);
    dma_hw->inte0 = (1u << s_ch_ping) | (1u << s_ch_pong);
    bus_ctrl_hw->priority = BUSCTRL_BUS_PRIORITY_DMA_W_BITS | BUSCTRL_BUS_PRIORITY_DMA_R_BITS;
}

/* Core 1: the DMA interrupt is enabled in this core's interrupt controller only (each core has
 * its own NVIC), so the line work never runs on core 0. Then core 1 sleeps between
 * interrupts. */
/*
 * In RAM, as everything core 1 runs: the interrupt handler and its helpers are __not_in_flash,
 * the pico-sdk keeps the interrupt table in RAM, and this loop is here. So core 1 never reads
 * the flash and goes on feeding HDMI while core 0 erases and writes it (flash_store.c), with
 * PICO_FLASH_ASSUME_CORE1_SAFE set in CMakeLists.txt (pico/flash.h). Seen on the board
 * 7 December 2026 before: core 1 was held with its interrupts off during a save
 * (flash_safe_execute_core_init), the DMA ran out and HDMI stopped for good (0 frames a
 * second). The setup calls before the loop run once, before any save.
 */
/* Core 1's stack, in main RAM. The pico-sdk's default puts it at the top of SCRATCH_X
 * (__StackOneTop 20081000, kept ELF of build 20261209-203827-3eb1bb2), right under core 0's
 * stack (SCRATCH_Y, __StackTop 20082000), and core 0's stack grows down into it unchecked. The
 * fault of 9 December 2026 (rp2350pc.log: core 1, cfsr 00000001, pc fffffffe, lr in this
 * loop, sp 20080fd8) is a core 1 exception frame overwritten 40 bytes under that top: inferred
 * to be core 0's stack, not measured. Core 1 runs one interrupt handler and this loop. */
static uint32_t s_core1_stack[512];

static void __not_in_flash_func(video_core1)(void)
{
    irq_set_exclusive_handler(DMA_IRQ_0, dma_irq_handler);
    irq_set_priority(DMA_IRQ_0, 0u); /* highest on this core: nothing may delay the reload */
    irq_set_enabled(DMA_IRQ_0, true);
    dma_channel_start(s_ch_ping);
    for (;;)
    {
        __wfi();
    }
}

uint32_t hdmi_frames(void)
{
    return s_frames;
}

void hdmi_counts(HdmiCounts *counts)
{
    counts->irqs = s_count.irqs;
    counts->none = s_count.none;
    counts->both = s_count.both;
    counts->other = s_count.other;
    counts->short_frames = s_count.short_frames;
}

uint32_t hdmi_fifo_status(void)
{
    const uint32_t stat = hstx_fifo_hw->stat;

    hstx_fifo_hw->stat = HSTX_FIFO_STAT_WOF_BITS; /* write 1 to clear */
    return stat;
}

const HdmiTiming *hdmi_timing(HdmiMode mode)
{
    return ((unsigned)mode < (unsigned)HDMI_MODE_COUNT) ? &k_timings[mode] : &k_timings[0];
}

const char *hdmi_mode_name(HdmiMode mode)
{
    return ((unsigned)mode < (unsigned)HDMI_MODE_COUNT) ? k_names[mode] : k_names[0];
}

bool hdmi_mode_of_name(const char *name, HdmiMode *mode)
{
    if ((name == NULL) || (mode == NULL))
    {
        return false;
    }
    for (int i = 0; i < (int)HDMI_MODE_COUNT; i++)
    {
        if (strcmp(name, k_names[i]) == 0)
        {
            *mode = (HdmiMode)i;
            return true;
        }
    }
    return false;
}

/* The word of a control period: the levels of the two syncs, from "pulse or not" and the
 * mode's polarity. */
static uint32_t sync_word(bool v_pulse, bool h_pulse)
{
    const uint32_t v = (v_pulse == s_t->v_sync_high) ? 1u : 0u;
    const uint32_t h = (h_pulse == s_t->h_sync_high) ? 1u : 0u;

    return k_tmds_ctrl[(v << 1u) | h] | (k_tmds_ctrl[0] << 10u) | (k_tmds_ctrl[0] << 20u);
}

/* The command lists of the mode, as the example's: blank lines, and the head of an active line
 * in front of both line buffers. */
/* The command list of a blank line, vsync on or off. */
static void make_blank(uint32_t *l, bool v)
{
    l[0] = HSTX_CMD_RAW_REPEAT | s_t->h_front;
    l[1] = sync_word(v, false);
    l[2] = HSTX_CMD_RAW_REPEAT | s_t->h_sync;
    l[3] = sync_word(v, true);
    l[4] = HSTX_CMD_RAW_REPEAT | (s_t->h_back + (uint32_t)s_t->width);
    l[5] = sync_word(v, false);
    for (uint32_t i = 6u; i < RING_WORDS; i++)
    {
        l[i] = HSTX_CMD_NOP;
    }
}

/* The head of an active line, in front of its pixels. */
static void make_head(uint32_t *l)
{
    l[0] = HSTX_CMD_RAW_REPEAT | s_t->h_front;
    l[1] = sync_word(false, false);
    l[2] = HSTX_CMD_NOP;
    l[3] = HSTX_CMD_RAW_REPEAT | s_t->h_sync;
    l[4] = sync_word(false, true);
    l[5] = HSTX_CMD_NOP;
    l[6] = HSTX_CMD_RAW_REPEAT | s_t->h_back;
    l[7] = sync_word(false, false);
    l[8] = HSTX_CMD_TMDS | (uint32_t)s_t->width;
}

static void build_lists(void)
{
    const uint32_t pixels_end = VACTIVE_WORDS + ((uint32_t)s_t->width / 4u);

    s_line_words = pixels_end;

    make_blank(s_vblank_vsync_off, false);
    make_blank(s_vblank_vsync_on, true);
    for (uint32_t b = 0u; b < 2u; b++)
    {
        make_head(s_line[b]);
        for (uint32_t i = pixels_end; i < RING_WORDS; i++)
        {
            s_line[b][i] = HSTX_CMD_NOP; /* after the pixels: nothing, in no time */
        }
    }
}

void hdmi_set_colours(uint32_t foreground, uint32_t background)
{
    /* Core 1 reads the table while it is made again: the lines made meanwhile can have the old
       and the new colours mixed, for one frame. */
    make_table(foreground, background);
}

void hdmi_stop(void)
{
    if (!s_sending)
    {
        return;
    }
    const uint32_t both = (1u << s_ch_ping) | (1u << s_ch_pong);

    /* Core 1 first: its interrupt would load the channels again. */
    multicore_reset_core1();
    dma_hw->inte0 &= ~both;
    /* Both switched off before the abort: an aborted channel that is still enabled starts its
       partner through the chain (RP2350 datasheet, erratum E5). */
    hw_clear_bits(&dma_hw->ch[s_ch_ping].al1_ctrl, DMA_CH0_CTRL_TRIG_EN_BITS);
    hw_clear_bits(&dma_hw->ch[s_ch_pong].al1_ctrl, DMA_CH0_CTRL_TRIG_EN_BITS);
    dma_hw->abort = both;
    while (dma_channel_is_busy(s_ch_ping) || dma_channel_is_busy(s_ch_pong))
    {
        tight_loop_contents();
    }
    dma_hw->ints0 = both;
    dma_channel_unclaim(s_ch_ping);
    dma_channel_unclaim(s_ch_pong);
    hstx_ctrl_hw->csr = 0u;
    s_sending = false;
}

void hdmi_start(HdmiMode mode, const uint8_t *picture, uint32_t foreground)
{
    if ((picture == NULL) || s_sending)
    {
        return;
    }
    s_sending = true;
    s_pong = false;
    s_scanline = 2u;
    s_frame_start_us = 0u;
    s_timing = *hdmi_timing(mode);
    s_total_lines = s_t->v_front + s_t->v_sync + s_t->v_back + (uint32_t)s_t->height;
    s_first_active = s_total_lines - (uint32_t)s_t->height;
    s_stride = (uint32_t)s_t->width / 8u;
    {
        /* The frame time: dots of a frame x 5 clk_sys cycles a dot (hdmi.h). */
        const uint32_t dots = (s_t->h_front + s_t->h_sync + s_t->h_back + (uint32_t)s_t->width) *
                              s_total_lines;
        const uint64_t frame_us = ((uint64_t)dots * 5u * 1000u) / s_t->sys_clock_khz;

        s_min_frame_us = (uint32_t)((frame_us * 3u) / 4u);
    }
    s_picture = picture;
    build_lists();
    make_table(foreground, 0u);
    setup_hstx();
    setup_dma();
    multicore_launch_core1_with_stack(video_core1, s_core1_stack, sizeof s_core1_stack);
}
