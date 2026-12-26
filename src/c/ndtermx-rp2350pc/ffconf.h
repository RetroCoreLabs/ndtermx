/*
 * ffconf.h - FatFs settings of the RP2350pc debug build (CMake option RP2350PC_DEBUG): the log
 * file and screenshots on a USB stick (usb_storage.c). FatFs is fetched by the build at the
 * commit in fatfs-version.txt (R0.16 patch 1); the build copies ff.c, ff.h and diskio.h next to
 * this file, because ff.h takes the ffconf.h of its own folder first.
 *
 * Every option of FatFs's own source/ffconf.h of that commit is here, each with its meaning in
 * that file; only the values differ where a comment says why.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef FFCONF_DEF

#define FFCONF_DEF 80386 /* must equal FF_DEFINED of ff.h R0.16 */

#define FF_FS_READONLY  0 /* the log and screenshots are written */
#define FF_FS_MINIMIZE  0
#define FF_USE_FIND     0
#define FF_USE_MKFS     1 /* the microSD card can be formatted from the F12 menu */
#define FF_USE_FASTSEEK 0
#define FF_USE_EXPAND   0
#define FF_USE_CHMOD    0
#define FF_USE_LABEL    0
#define FF_USE_FORWARD  0
#define FF_USE_STRFUNC  0
#define FF_PRINT_LLI    0
#define FF_PRINT_FLOAT  0
#define FF_STRF_ENCODE  0

/* US code page: names are plain ASCII (LOG.TXT, SHOT0001.BMP). */
#define FF_CODE_PAGE 437

/* Long names, which exFAT needs (Ronny, 11 December 2026: "enable exfat for usb stick"); the
   name buffer is static (1), not on the 8 KB stack of core 0 (2). ffunicode.c is built with
   ff.c (CMakeLists.txt). */
#define FF_USE_LFN     1
#define FF_MAX_LFN     255
#define FF_LFN_UNICODE 0
#define FF_LFN_BUF     255
#define FF_SFN_BUF     12
#define FF_FS_RPATH    0
#define FF_PATH_DEPTH  10

/* 0: the first USB stick, 1: the microSD card, 2: the second stick (usb_storage.c) */
#define FF_VOLUMES         3
#define FF_STR_VOLUME_ID   0
#define FF_VOLUME_STRS     "RAM", "NAND", "CF", "SD", "SD2", "USB", "USB2", "USB3"
#define FF_MULTI_PARTITION 0

/* 512-byte sectors only; usb_storage.c refuses a stick with other blocks. */
#define FF_MIN_SS 512
#define FF_MAX_SS 512

#define FF_LBA64   0
#define FF_MIN_GPT 0x10000000
#define FF_USE_TRIM 0

#define FF_FS_TINY  0
/* FAT12/16/32 and exFAT (most sticks over 32 GB are exFAT; Ronny's 62 GB stick is). */
#define FF_FS_EXFAT 1

/* The board has no clock: files get this fixed date. */
#define FF_FS_NORTC   1
#define FF_NORTC_MON  1
#define FF_NORTC_MDAY 1
#define FF_NORTC_YEAR 2026

#define FF_FS_CRTIME   0
#define FF_FS_NOFSINFO 0
#define FF_FS_LOCK     0
/* One thread (core 0's main loop) uses FatFs. */
#define FF_FS_REENTRANT 0
#define FF_FS_TIMEOUT   1000

#endif
