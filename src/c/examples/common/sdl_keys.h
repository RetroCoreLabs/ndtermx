/*
 * sdl_keys.h - keys of SDL as RT_HOST_ codes. Included after the header of SDL 2 or 3, whose scan
 * codes have the same names.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef SDL_KEYS_H
#define SDL_KEYS_H

#include "retroterm/rt_keys.h"

/** RT_HOST_ code of a scan code, 0 for none. Letters and digits are those of a US keyboard. */
static int sdl_host_key(int scancode)
{
    static const struct
    {
        int scancode;
        int host;
    } k_keys[] = {
        {SDL_SCANCODE_BACKSPACE, RT_HOST_BACKSPACE},
        {SDL_SCANCODE_TAB, RT_HOST_TAB},
        {SDL_SCANCODE_RETURN, RT_HOST_RETURN},
        {SDL_SCANCODE_ESCAPE, RT_HOST_ESCAPE},
        {SDL_SCANCODE_SPACE, RT_HOST_SPACE},
        {SDL_SCANCODE_PAGEUP, RT_HOST_PAGEUP},
        {SDL_SCANCODE_PAGEDOWN, RT_HOST_PAGEDOWN},
        {SDL_SCANCODE_END, RT_HOST_END},
        {SDL_SCANCODE_HOME, RT_HOST_HOME},
        {SDL_SCANCODE_LEFT, RT_HOST_LEFT},
        {SDL_SCANCODE_UP, RT_HOST_UP},
        {SDL_SCANCODE_RIGHT, RT_HOST_RIGHT},
        {SDL_SCANCODE_DOWN, RT_HOST_DOWN},
        {SDL_SCANCODE_PRINTSCREEN, RT_HOST_PRINT},
        {SDL_SCANCODE_INSERT, RT_HOST_INSERT},
        {SDL_SCANCODE_DELETE, RT_HOST_DELETE},
        {SDL_SCANCODE_0, '0'},
        {SDL_SCANCODE_KP_0, RT_HOST_PAD_0},
        {SDL_SCANCODE_KP_MULTIPLY, RT_HOST_PAD_MULTIPLY},
        {SDL_SCANCODE_KP_PLUS, RT_HOST_PAD_PLUS},
        {SDL_SCANCODE_KP_MINUS, RT_HOST_PAD_MINUS},
        {SDL_SCANCODE_KP_PERIOD, RT_HOST_PAD_PERIOD},
        {SDL_SCANCODE_KP_DIVIDE, RT_HOST_PAD_DIVIDE},
        {SDL_SCANCODE_KP_ENTER, RT_HOST_PAD_ENTER},
    };

    if ((scancode >= SDL_SCANCODE_A) && (scancode <= SDL_SCANCODE_Z))
    {
        return 'A' + (scancode - SDL_SCANCODE_A);
    }
    if ((scancode >= SDL_SCANCODE_1) && (scancode <= SDL_SCANCODE_9))
    {
        return '1' + (scancode - SDL_SCANCODE_1);
    }
    if ((scancode >= SDL_SCANCODE_F1) && (scancode <= SDL_SCANCODE_F12))
    {
        return RT_HOST_F1 + (scancode - SDL_SCANCODE_F1);
    }
    if ((scancode >= SDL_SCANCODE_KP_1) && (scancode <= SDL_SCANCODE_KP_9))
    {
        return RT_HOST_PAD_0 + 1 + (scancode - SDL_SCANCODE_KP_1);
    }
    for (unsigned i = 0; i < (sizeof k_keys / sizeof k_keys[0]); i++)
    {
        if (k_keys[i].scancode == scancode)
        {
            return k_keys[i].host;
        }
    }
    return 0;
}

#endif
