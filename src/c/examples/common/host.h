/*
 * host.h - what a window around a terminal does, without the window; for the examples.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef HOST_H
#define HOST_H

#include "pty.h"
#include "retroterm/rt_vk_render.h"

#define HOST_KEYBOARD_PERCENT 100

/** A terminal, its pixels and the command. The pixels are RT_PIXEL_ARGB32. */
typedef struct
{
    RtTerm *term;
    RtModel model;
    Pty pty;
    RtScreen screen;
    RtPainter painter;
    RtLook look;
    RtSelection selection;
    RtVKeyboard keyboard;
    RtSurface screen_surface;
    RtSurface keyboard_surface; /**< no pixels for a VT100, which has no keyboard here */
    bool keyboard_dirty;
    bool keyboard_blinks; /**< a lamp blinks */
    bool blink_on;
    bool selecting;
    bool swallow_text; /**< the key was carried out: its text, if there is one, is not */
    bool ended;
} Host;

/**
 * @brief Start a terminal with a command.
 * @param host    Filled in.
 * @param model   Terminal model.
 * @param command Command, or NULL for the shell.
 * @return 0, or -1. host_close is called in both cases.
 */
int host_open(Host *host, RtModel model, const char *command);

/** @brief End the command and free the memory. @param host Host. */
void host_close(Host *host);

/** @brief Read what the command wrote; sets ended. @param host Host. */
void host_read(Host *host);

/**
 * @brief Draw what changed.
 * @param host   Host.
 * @param now_ms Time.
 * @param screen Set: the screen has new pixels.
 * @param keys   Set: the keyboard has new pixels.
 */
void host_draw(Host *host, uint32_t now_ms, bool *screen, bool *keys);

/**
 * @brief A key of the host's keyboard was pressed.
 * @param host Host.
 * @param key  RT_HOST_ code, 0 for a key that has none.
 * @param mods RT_MOD_ bits.
 */
void host_key(Host *host, int key, unsigned mods);

/** @brief Text was typed. @param host Host. @param text UTF-8. */
void host_text(Host *host, const char *text);

/**
 * @brief The mouse was pressed, moved or let go.
 * @param host Host.
 * @param x    Pixels from the left; the keyboard is below the screen.
 * @param y    Pixels from the top.
 * @param down The button is down.
 * @param move It was down before.
 */
void host_mouse(Host *host, int x, int y, bool down, bool move);

/**
 * @brief Write a picture.
 * @param path    File.
 * @param surface Pixels in RT_PIXEL_ARGB32.
 * @return 0, or -1.
 */
int host_write_ppm(const char *path, const RtSurface *surface);

#endif
