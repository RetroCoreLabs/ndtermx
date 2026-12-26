/*
 * hdmi.h - the RP2350pc's HDMI socket from a 1-bit picture in RAM, through the RP2350's HSTX
 * block (PLAN.md phase 9, docs/c/rp2350pc/port-analysis.md). Two modes: 640 x 480 at 60 Hz and
 * the PC text mode 720 x 400 at 70 Hz, which leaves a margin around 80 columns of 8 dots.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef HDMI_H
#define HDMI_H

#include <stdbool.h>
#include <stdint.h>

/** The signal sent. */
typedef enum
{
    HDMI_MODE_640X480, /**< 640 x 480 at 60 Hz */
    HDMI_MODE_720X400, /**< 720 x 400 at 70 Hz, the PC text mode */
    HDMI_MODE_720X480, /**< 720 x 480 at 60 Hz, the TV mode 480p */
    HDMI_MODE_640X400, /**< 640 x 400 at 70 Hz; not every monitor takes it */
    HDMI_MODE_COUNT
} HdmiMode;

/** A mode's numbers. */
typedef struct
{
    int width;             /**< visible dots across */
    int height;            /**< visible lines */
    uint32_t sys_clock_khz; /**< clk_sys (= clk_hstx) for the mode: 10 x the pixel clock / 2 */
    uint32_t h_front;       /**< dots */
    uint32_t h_sync;
    uint32_t h_back;
    uint32_t v_front;       /**< lines */
    uint32_t v_sync;
    uint32_t v_back;
    bool h_sync_high;       /**< true: the sync pulse is high (positive polarity) */
    bool v_sync_high;
} HdmiTiming;

/** Bytes of the largest picture of any mode (720 x 480 at 1 bit a dot). */
#define HDMI_PICTURE_BYTES (720u * 480u / 8u)

/**
 * @brief The name of a mode in the settings ("video = 640x480").
 * @param mode The mode; an unknown value gives the name of 640 x 480.
 * @return "640x480", "720x400", "720x480" or "640x400"; never NULL.
 */
const char *hdmi_mode_name(HdmiMode mode);

/**
 * @brief The mode of a name of hdmi_mode_name.
 * @param name The name, or NULL.
 * @param mode Set when the name is known.
 * @return true when it is.
 */
bool hdmi_mode_of_name(const char *name, HdmiMode *mode);

/**
 * @brief The numbers of a mode.
 * @param mode The mode; an unknown value gives 640 x 480.
 * @return The timing, never NULL.
 */
const HdmiTiming *hdmi_timing(HdmiMode mode);

/**
 * @brief Start sending; from then on the picture is read every frame by DMA. clk_sys must
 *        already be hdmi_timing(mode)->sys_clock_khz (set_sys_clock_khz), as the HSTX runs
 *        from it. Takes core 1 (multicore_launch_core1) and two DMA channels until hdmi_stop.
 * @param mode       The signal.
 * @param picture    width / 8 * height bytes of the mode, 1 bit a dot, leftmost dot in the
 *                   highest bit of a byte (RT_PIXEL_MONO1); kept, not owned. Draw into it at any
 *                   time.
 * @param foreground The colour of a 1 bit, 0xRRGGBB; a 0 bit is black.
 */
void hdmi_start(HdmiMode mode, const uint8_t *picture, uint32_t foreground);

/**
 * @brief Stop sending: core 1, the two DMA channels and the HSTX are free again, and hdmi_start
 *        can be called with another mode. The monitor has no signal meanwhile. Nothing when
 *        hdmi_start has not been called.
 */
void hdmi_stop(void);

/**
 * @brief Change the colours while sending: the colour of a 1 bit and of a 0 bit, 0xRRGGBB
 *        (a higher byte is left out). Each is cut to RGB332, 256 colours.
 * @param foreground The colour of a 1 bit.
 * @param background The colour of a 0 bit.
 */
void hdmi_set_colours(uint32_t foreground, uint32_t background);

/**
 * @brief Frames sent since hdmi_start: counts up at the mode's frame rate while the DMA runs.
 * @return The count.
 */
uint32_t hdmi_frames(void);

/** What the DMA interrupt saw since start (measurement, 7 December 2026). */
typedef struct
{
    uint32_t irqs;         /**< interrupts handled; one a line when right */
    uint32_t none;         /**< neither channel's flag was set */
    uint32_t both;         /**< both channels' flags were set */
    uint32_t other;        /**< the expected channel's flag was not set */
    uint32_t short_frames; /**< frames shorter than 3/4 of the mode's frame time */
} HdmiCounts;

/**
 * @brief The counts of the DMA interrupt.
 * @param counts Set.
 */
void hdmi_counts(HdmiCounts *counts);

/**
 * @brief The HSTX FIFO status register (RP2350 datasheet, HSTX_FIFO STAT): bit WOF is set when
 *        a write found the FIFO full, and is cleared by this call.
 * @return The register as read.
 */
uint32_t hdmi_fifo_status(void);

#endif
