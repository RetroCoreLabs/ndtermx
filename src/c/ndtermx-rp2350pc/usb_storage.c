/*
 * usb_storage.c - a USB stick or the microSD card as files (usb_storage.h): FatFs's disk
 * functions (diskio.h). Drive 0 is the stick, on TinyUSB's mass storage host driver
 * (src/class/msc/msc_host.h, TinyUSB at tinyusb-version.txt); drive 1 is the card, on
 * board_sd.c. Files go to the stick when one is mounted, else to the card (Ronny, 7 and
 * 10 December 2026). Debug build only.
 *
 * TinyUSB reads the stick's size (READ CAPACITY) before it calls tuh_msc_mount_cb (msc_host.c,
 * config_read_capacity_complete), so the block count and size are known there. The callback
 * runs inside the USB interrupt (usb_host_task.h) and only notes the stick: mounting reads the
 * stick, which needs tuh_task, and the interrupt can not wait for itself. usb_storage_poll
 * mounts it from the main loop.
 *
 * A read or write starts the transfer under usb_host_lock, lets the lock go, and waits for its
 * callback flag while the USB interrupt runs tuh_task. Other USB devices are served meanwhile:
 * their callbacks only note what came (keys, line bytes, log lines), they never call back in
 * here. The wait has a time limit, unlike the copies in the
 * projects looked at (reload-emulator's msc_app.c, rp2350-modules' msc_handler.c, which wait
 * for ever and never check the result): a stick that stops answering is given up until it is
 * plugged in again, and the watchdog is fed during the wait so a slow stick is not a hang.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "usb_storage.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ff.h"
#include "diskio.h"
#include "board_sd.h"
#include "hardware/watchdog.h"
#include "pico/time.h"
#include "usb_devices.h"
#include "usb_host_task.h"
#include "tusb.h"

#include "debug_log.h"

#define SECTOR_BYTES 512u
#define LUN          0u /* the first unit: a stick has one */
/* A transfer that takes longer is taken as a dead stick. A choice, not measured: a slow stick
   writes a few hundred KB a second, a 512-byte sector in well under this. */
#define TRANSFER_MS 1500u

typedef enum
{
    STICK_NONE,    /* nothing plugged in */
    STICK_CAME,    /* plugged in; usb_storage_poll mounts it */
    STICK_READY,   /* mounted */
    STICK_FAILED   /* did not mount, or stopped answering: waits to be plugged in again */
} StickState;

#define DRIVE_STICK 0u /* FatFs drive of the first stick; the second is DRIVE_STICK2 */
#define DRIVE_SD    1u
#define DRIVE_STICK2 2u
#define STICKS      2 /* sticks at a time (Ronny, 11 December 2026: "up to 2 sticks") */
#define SD_EVERY_MS 10000u /* the card is looked for (or checked) this often */

/* The card's file system: none (no card), mounted, or a card that is not FAT. */
typedef enum
{
    SD_NONE,
    SD_READY,
    SD_NOT_FAT
} SdState;

/* A stick: its USB address, how it stands, and its FAT state. */
typedef struct
{
    volatile StickState state; /* the USB interrupt sets CAME and NONE (tuh_msc_*mount_cb) */
    uint8_t address;
    FATFS fs;
} Stick;

static Stick s_sticks[STICKS]; /* [0] is FatFs drive 0, [1] drive 2 */
static SdState s_sd_state;
static FATFS s_sd_fs;
static uint32_t s_sd_serial;     /* CID serial of the card s_sd_state is about */
static uint32_t s_sd_next_ms;    /* next look at the card */
static bool s_sd_dirty = true;   /* written since the count below: count again */
static uint32_t s_sd_files;      /* files on the card, all folders */
static uint64_t s_sd_used;       /* bytes in use */
static uint64_t s_sd_total;      /* bytes the file system holds */
static char s_sd_why[64];
static char s_format_said[64];   /* the last format's result, for the Hardware page */        /* what is on a card that is not FAT (sd_tell_format) */
static BYTE s_file_drive;        /* drive of s_file */
static UsbStorageProgress s_progress; /* set while the card is formatted */
static uint32_t s_progress_done;
static uint32_t s_progress_total;

static const char *volume(void);
static int checked(FRESULT result, const char *what, const char *name);
static FIL s_file;
static volatile bool s_file_open; /* tuh_msc_umount_cb, in the USB interrupt, clears it */
static bool s_busy;            /* inside a file call: no second one */
static volatile bool s_done;   /* the transfer's callback came (in the USB interrupt) */
static volatile bool s_transfer_ok; /* set before s_done */

/* The FatFs drive of stick slot i. */
static BYTE stick_drive(int i)
{
    return (i == 0) ? DRIVE_STICK : DRIVE_STICK2;
}

/* The stick of a FatFs drive, or NULL for the card or a drive that is not a stick. */
static Stick *stick_of(BYTE drive)
{
    return (drive == DRIVE_STICK) ? &s_sticks[0] : ((drive == DRIVE_STICK2) ? &s_sticks[1] : NULL);
}

void tuh_msc_mount_cb(uint8_t address)
{
    for (int i = 0; i < STICKS; i++)
    {
        Stick *const st = &s_sticks[i];

        if (st->state != STICK_NONE)
        {
            continue;
        }
        st->address = address;
        st->state = STICK_CAME;
        usb_devices_mark(address, USB_KIND_STICK);
        LOG(LOG_CAT_STORE, LOG_INFO, "stick %d: device %u came, %lu blocks of %lu bytes", i + 1,
            (unsigned)address, (unsigned long)tuh_msc_get_block_count(address, LUN),
            (unsigned long)tuh_msc_get_block_size(address, LUN));
        return;
    }
    LOG(LOG_CAT_STORE, LOG_WARN, "stick: device %u ignored, %d sticks at a time",
        (unsigned)address, STICKS);
}

void tuh_msc_umount_cb(uint8_t address)
{
    for (int i = 0; i < STICKS; i++)
    {
        Stick *const st = &s_sticks[i];

        if ((st->state == STICK_NONE) || (address != st->address))
        {
            continue;
        }
        st->state = STICK_NONE;
        if (s_file_drive == stick_drive(i))
        {
            s_file_open = false; /* the FIL is dead with the stick; nothing to close */
        }
        LOG(LOG_CAT_STORE, LOG_INFO, "stick %d: device %u went", i + 1, (unsigned)address);
    }
}

/* A transfer of tuh_msc_read10 or tuh_msc_write10 is over. */
static bool on_transfer_done(uint8_t address, const tuh_msc_complete_data_t *data)
{
    (void)address;
    s_transfer_ok = (data->csw != NULL) && (data->csw->status == MSC_CSW_STATUS_PASSED);
    s_done = true;
    return true;
}

/* Wait until the transfer is over, the stick goes, or the time is up; the USB interrupt runs
   tuh_task meanwhile, so the lock must not be held here. */
static DRESULT wait_transfer(Stick *st)
{
    const uint32_t start_ms = to_ms_since_boot(get_absolute_time());

    while (!s_done)
    {
        if (st->state == STICK_NONE)
        {
            return RES_NOTRDY; /* pulled out during the transfer */
        }
        if ((to_ms_since_boot(get_absolute_time()) - start_ms) > TRANSFER_MS)
        {
            st->state = STICK_FAILED;
            LOG(LOG_CAT_STORE, LOG_ERROR, "stick: no answer in %u ms, given up until replugged",
                TRANSFER_MS);
            return RES_ERROR;
        }
        watchdog_update();
    }
    return s_transfer_ok ? RES_OK : RES_ERROR;
}

static bool is_usable(const Stick *st)
{
    return (st != NULL) && ((st->state == STICK_CAME) || (st->state == STICK_READY));
}

DSTATUS disk_status(BYTE drive)
{
    if (drive == DRIVE_SD)
    {
        return board_sd_is_open() ? 0u : STA_NOINIT;
    }
    return is_usable(stick_of(drive)) ? 0u : STA_NOINIT;
}

/* Progress of a format, per block (board_sd_write_blocks calls it). */
static uint32_t s_run_start; /* s_progress_done when the run began */

static void block_written(uint32_t written)
{
    s_progress_done = s_run_start + written;
    if ((s_progress != NULL) && ((s_progress_done % 64u) == 0u))
    {
        s_progress(s_progress_done, s_progress_total);
    }
}

/* Reads one block at a time; writes as one run (CMD25). */
static DRESULT sd_transfer(bool write, BYTE *buffer, LBA_t sector, UINT count)
{
    if (write)
    {
        s_run_start = s_progress_done;
        if (board_sd_write_blocks((uint32_t)sector, buffer, (uint32_t)count, block_written) != 0)
        {
            LOG(LOG_CAT_STORE, LOG_ERROR, "card: write of %u blocks at %lu failed: %s",
                (unsigned)count, (unsigned long)sector, board_sd_failed());
            s_sd_next_ms = 0u; /* look at the card again at once */
            return RES_ERROR;
        }
        return RES_OK;
    }
    for (UINT i = 0u; i < count; i++)
    {
        const int result = board_sd_read((uint32_t)(sector + i), buffer);

        if (result != 0)
        {
            LOG(LOG_CAT_STORE, LOG_ERROR, "card: read of block %lu failed",
                (unsigned long)(sector + i));
            s_sd_next_ms = 0u; /* look at the card again at once */
            return RES_ERROR;
        }
        buffer += SECTOR_BYTES;
    }
    return RES_OK;
}

DSTATUS disk_initialize(BYTE drive)
{
    return disk_status(drive); /* TinyUSB has set the stick up before tuh_msc_mount_cb */
}

/* The stick's block count and size from TinyUSB, under the lock (main loop). */
static uint32_t block_count_of(uint8_t address)
{
    usb_host_lock();
    const uint32_t count = tuh_msc_get_block_count(address, LUN);

    usb_host_unlock();
    return count;
}

static uint32_t block_size_of(uint8_t address)
{
    usb_host_lock();
    const uint32_t size = tuh_msc_get_block_size(address, LUN);

    usb_host_unlock();
    return size;
}

/* Sectors in steps of at most 0xFFFF: tuh_msc_read10 and tuh_msc_write10 take a uint16_t count
   (msc_host.h). */
static DRESULT transfer(Stick *st, bool write, BYTE *buffer, LBA_t sector, UINT count)
{
    while (count > 0u)
    {
        const uint16_t step = (count > 0xFFFFu) ? 0xFFFFu : (uint16_t)count;
        bool started = false;

        s_done = false;
        usb_host_lock(); /* only to start it: the wait below is without the lock */
        if (write)
        {
            started = tuh_msc_write10(st->address, LUN, buffer, sector, step, on_transfer_done, 0u);
        }
        else
        {
            started = tuh_msc_read10(st->address, LUN, buffer, sector, step, on_transfer_done, 0u);
        }
        usb_host_unlock();
        if (!started)
        {
            return RES_ERROR;
        }
        const DRESULT result = wait_transfer(st);

        if (result != RES_OK)
        {
            LOG(LOG_CAT_STORE, LOG_ERROR, "stick: %s of %u sectors at %lu failed",
                write ? "write" : "read", (unsigned)step, (unsigned long)sector);
            return result;
        }
        buffer += (size_t)step * SECTOR_BYTES;
        sector += step;
        count -= step;
    }
    return RES_OK;
}

DRESULT disk_read(BYTE drive, BYTE *buffer, LBA_t sector, UINT count)
{
    if (drive == DRIVE_SD)
    {
        return board_sd_is_open() ? sd_transfer(false, buffer, sector, count) : RES_NOTRDY;
    }
    if (!is_usable(stick_of(drive)))
    {
        return RES_NOTRDY;
    }
    return transfer(stick_of(drive), false, buffer, sector, count);
}

DRESULT disk_write(BYTE drive, const BYTE *buffer, LBA_t sector, UINT count)
{
    if (drive == DRIVE_SD)
    {
        s_sd_dirty = true;
        return board_sd_is_open()
                   ? sd_transfer(true, (BYTE *)(uintptr_t)buffer, sector, count)
                   : RES_NOTRDY;
    }
    if (!is_usable(stick_of(drive)))
    {
        return RES_NOTRDY;
    }
    /* tuh_msc_write10 takes a const buffer; transfer() is shared with reading. */
    return transfer(stick_of(drive), true, (BYTE *)(uintptr_t)buffer, sector, count);
}

DRESULT disk_ioctl(BYTE drive, BYTE command, void *buffer)
{
    if (drive == DRIVE_SD)
    {
        if (!board_sd_is_open())
        {
            return RES_NOTRDY;
        }
        switch (command)
        {
        case CTRL_SYNC:
            return RES_OK; /* board_sd_write waits until the card has the block */
        case GET_SECTOR_COUNT:
            *(LBA_t *)buffer = (LBA_t)board_sd_blocks();
            return RES_OK;
        case GET_SECTOR_SIZE:
            *(WORD *)buffer = (WORD)SECTOR_BYTES;
            return RES_OK;
        case GET_BLOCK_SIZE:
            *(DWORD *)buffer = 1u;
            return RES_OK;
        default:
            return RES_PARERR;
        }
    }
    if (!is_usable(stick_of(drive)))
    {
        return RES_NOTRDY;
    }
    switch (command)
    {
    case CTRL_SYNC:
        return RES_OK; /* every write has finished before disk_write returns */
    case GET_SECTOR_COUNT:
        *(LBA_t *)buffer = (LBA_t)block_count_of(stick_of(drive)->address);
        return RES_OK;
    case GET_SECTOR_SIZE:
        *(WORD *)buffer = (WORD)SECTOR_BYTES;
        return RES_OK;
    case GET_BLOCK_SIZE:
        *(DWORD *)buffer = 1u; /* erase block not known */
        return RES_OK;
    default:
        return RES_PARERR;
    }
}

/* Count the files below a folder and add them to s_sd_files; at most 4 folders deep, so the
   stack stays small (a DIR and a FILINFO per level). */
static void count_files(char *path, size_t cap, int depth)
{
    DIR dir;
    FILINFO info;
    const size_t end = strlen(path);

    if ((depth > 4) || (f_opendir(&dir, path) != FR_OK))
    {
        return;
    }
    while ((f_readdir(&dir, &info) == FR_OK) && (info.fname[0] != '\0'))
    {
        if ((info.fattrib & AM_DIR) == 0u)
        {
            s_sd_files++;
            continue;
        }
        if ((int)snprintf(&path[end], cap - end, "/%s", info.fname) < (int)(cap - end))
        {
            count_files(path, cap, depth + 1);
        }
        path[end] = '\0';
        watchdog_update();
    }
    (void)f_closedir(&dir);
}

/* Files and space on the card, after a write or a new card. */
static void sd_count(void)
{
    char path[64] = "1:";
    DWORD free_clusters = 0u;
    FATFS *fs = NULL;

    s_sd_files = 0u;
    count_files(path, sizeof path, 0);
    if (f_getfree("1:", &free_clusters, &fs) == FR_OK)
    {
        const uint64_t cluster = (uint64_t)fs->csize * SECTOR_BYTES;

        s_sd_total = (uint64_t)(fs->n_fatent - 2u) * cluster;
        s_sd_used = s_sd_total - ((uint64_t)free_clusters * cluster);
    }
    s_sd_dirty = false;
}

/* A card FatFs did not mount: log what is on it, read from the card itself - the first
   partition's type in the MBR (offset 0x1BE + 4; 0x0B/0x0C FAT32, 0x07 exFAT or NTFS, 0xEE GPT)
   and the name in that partition's first block (offset 3, 8 characters: "EXFAT   ", "NTFS    ",
   "MSDOS5.0" ...). */
static void sd_tell_format(void)
{
    static uint8_t block[SECTOR_BYTES];
    char name[9];

    (void)snprintf(s_sd_why, sizeof s_sd_why, "not FAT (FAT32 needed)");
    if (board_sd_read(0u, block) != 0)
    {
        LOG(LOG_CAT_STORE, LOG_WARN, "card: block 0 could not be read");
        return;
    }
    const uint8_t type = block[0x1BEu + 4u];
    const uint32_t first = (uint32_t)block[0x1C6u] | ((uint32_t)block[0x1C7u] << 8u) |
                           ((uint32_t)block[0x1C8u] << 16u) | ((uint32_t)block[0x1C9u] << 24u);

    LOG(LOG_CAT_STORE, LOG_WARN, "card: block 0 ends %02X %02X, partition 1 type %02X at block %lu",
        block[510], block[511], type, (unsigned long)first);
    /* partition type names: the usual MBR type list (0x83 Linux, 0x07 NTFS or exFAT, ...) */
    (void)snprintf(s_sd_why, sizeof s_sd_why, "not FAT: partition 1 type %02X%s", type,
                   (type == 0x83u)   ? " (Linux)"
                   : (type == 0x07u) ? " (NTFS or exFAT)"
                   : (type == 0xEEu) ? " (GPT)"
                   : (type == 0x00u) ? " (none)"
                                     : "");
    if ((first == 0u) || (board_sd_read(first, block) != 0))
    {
        if (first != 0u)
        {
            LOG(LOG_CAT_STORE, LOG_WARN, "card: block %lu could not be read", (unsigned long)first);
        }
        return;
    }
    for (int i = 0; i < 8; i++)
    {
        const char c = (char)block[3 + i];

        name[i] = ((c >= ' ') && (c <= '~')) ? c : '?';
    }
    name[8] = '\0';
    LOG(LOG_CAT_STORE, LOG_WARN, "card: partition 1 says \"%s\"", name);
}

/* Look for the card every SD_EVERY_MS: mount a new one, drop one that went. */
static void sd_poll(void)
{
    const uint32_t now = to_ms_since_boot(get_absolute_time());
    BoardSd card;

    if (s_busy || s_file_open || ((int32_t)(now - s_sd_next_ms) < 0))
    {
        return;
    }
    s_sd_next_ms = now + SD_EVERY_MS;
    board_sd_probe(&card); /* a started card: only asked if it is still there */
    if (!board_sd_is_open())
    {
        if (s_sd_state == SD_READY)
        {
            (void)f_mount(NULL, "1:", 0u);
            LOG(LOG_CAT_STORE, LOG_INFO, "card: went");
        }
        s_sd_state = SD_NONE;
        return;
    }
    if ((s_sd_state != SD_NONE) && (card.serial == s_sd_serial))
    {
        if ((s_sd_state == SD_READY) && s_sd_dirty)
        {
            s_busy = true;
            sd_count();
            s_busy = false;
        }
        return;
    }
    s_sd_serial = card.serial;
    s_busy = true;
    const FRESULT result = f_mount(&s_sd_fs, "1:", 1u);

    s_sd_state = (result == FR_OK) ? SD_READY : SD_NOT_FAT;
    if (result == FR_OK)
    {
        sd_count();
        LOG(LOG_CAT_STORE, LOG_INFO, "card: mounted, %lu files, %lu KB used",
            (unsigned long)s_sd_files, (unsigned long)(s_sd_used / 1024u));
    }
    else
    {
        LOG(LOG_CAT_STORE, LOG_WARN, "card: not mounted, FatFs result %d (13 = not FAT12/16/32)",
            (int)result);
        sd_tell_format();
    }
    s_busy = false;
}

int usb_storage_sd_format(UsbStorageProgress progress)
{
    /* FAT32 with two FATs and 32 KB clusters, what Windows uses for a card of this size; a
       partition table first (no FM_SFD), so a PC reads it as any card (FatFs ff.h, MKFS_PARM) */
    static const MKFS_PARM k_parm = {FM_FAT32, 2u, 0u, 0u, 32768u};
    /* 16 KB: f_mkfs writes the FATs in runs of the work buffer's size (ff.c, sz_buf), so 32
       blocks per CMD25. From the heap only while formatting; the terminals are in PSRAM, so the
       heap has room. Without it, one block per write as before. */
    enum
    {
        WORK_BYTES = 16384
    };
    static BYTE small[FF_MAX_SS];
    BYTE *const big = malloc(WORK_BYTES);
    BYTE *const work = (big != NULL) ? big : small;
    const UINT work_bytes = (big != NULL) ? WORK_BYTES : (UINT)sizeof small;
    BoardSd card;

    if (s_busy || s_file_open)
    {
        (void)snprintf(s_format_said, sizeof s_format_said, "last format: not started (%s)",
                       s_busy ? "busy" : "a file open");
        free(big);
        return -1;
    }
    board_sd_probe(&card);
    if (!board_sd_is_open())
    {
        LOG(LOG_CAT_STORE, LOG_ERROR, "card: format: no card");
        (void)snprintf(s_format_said, sizeof s_format_said, "last format: no card");
        free(big);
        return -1;
    }
    /* Blocks written, roughly: two FATs of 4 bytes a cluster, the first cluster, the start. Only
       for the progress bar; the bar stops at 99% until f_mkfs is done. */
    const uint32_t clusters = board_sd_blocks() / 64u;

    s_progress_total = (2u * (((clusters + 2u) * 4u + 511u) / 512u)) + 64u + 32u;
    s_progress_done = 0u;
    s_progress = progress;
    s_busy = true;
    (void)f_mount(NULL, "1:", 0u);
    s_sd_state = SD_NONE;
    LOG(LOG_CAT_STORE, LOG_INFO, "card: format FAT32 started, about %lu blocks to write, %u "
        "per write", (unsigned long)s_progress_total, (unsigned)(work_bytes / SECTOR_BYTES));
    const uint32_t start_ms = to_ms_since_boot(get_absolute_time());
    const FRESULT result = f_mkfs("1:", &k_parm, work, work_bytes);
    const uint32_t took_ms = to_ms_since_boot(get_absolute_time()) - start_ms;

    free(big);

    s_busy = false;
    s_progress = NULL;
    s_sd_serial = 0u;
    s_sd_next_ms = 0u; /* sd_poll mounts it at once */
    s_sd_dirty = true;
    LOG(LOG_CAT_STORE, LOG_INFO, "card: format %s, FatFs result %d, %lu blocks written in %lu ms",
        (result == FR_OK) ? "done" : "FAILED", (int)result, (unsigned long)s_progress_done,
        (unsigned long)took_ms);
    (void)snprintf(s_format_said, sizeof s_format_said,
                   "last format: FatFs result %d, %lu blocks, %lu ms, buffer %u blocks",
                   (int)result, (unsigned long)s_progress_done, (unsigned long)took_ms,
                   (unsigned)(work_bytes / SECTOR_BYTES));
    return (result == FR_OK) ? 0 : -1;
}

int usb_storage_list(void)
{
    DIR dir;
    FILINFO info;
    const char *const drive = volume();
    int count = 0;

    if ((drive == NULL) || s_busy)
    {
        LOG(LOG_CAT_STORE, LOG_INFO, "list: no stick or FAT card");
        return -1;
    }
    s_busy = true;
    if (f_opendir(&dir, drive) != FR_OK)
    {
        s_busy = false;
        LOG(LOG_CAT_STORE, LOG_ERROR, "list: %s could not be opened", drive);
        return -1;
    }
    LOG(LOG_CAT_STORE, LOG_INFO, "list of %s (%s):", drive, (drive[0] == '1') ? "card" : "stick");
    while ((f_readdir(&dir, &info) == FR_OK) && (info.fname[0] != '\0'))
    {
        LOG(LOG_CAT_STORE, LOG_INFO, "  %-12s %10lu%s", info.fname, (unsigned long)info.fsize,
            ((info.fattrib & AM_DIR) != 0u) ? "  <folder>" : "");
        count++;
    }
    (void)f_closedir(&dir);
    s_busy = false;
    LOG(LOG_CAT_STORE, LOG_INFO, "list: %d entries", count);
    return count;
}

int usb_storage_cat(const char *name, size_t most)
{
    static char chunk[128];
    const char *const drive = volume();
    char path[USB_STORAGE_PATH_MAX + 4];
    FIL file;
    UINT got = 0u;
    size_t done = 0u;
    char row[100];
    size_t used = 0u;

    if ((drive == NULL) || (name == NULL) || s_busy || s_file_open)
    {
        LOG(LOG_CAT_STORE, LOG_INFO, "cat: no stick or FAT card");
        return -1;
    }
    (void)snprintf(path, sizeof path, "%s%s", drive, name);
    s_busy = true;
    FRESULT result = f_open(&file, path, FA_READ);

    if (result != FR_OK)
    {
        s_busy = false;
        LOG(LOG_CAT_STORE, LOG_INFO, "cat: %s: FatFs result %d (4 = no such file)", name,
            (int)result);
        return -1;
    }
    LOG(LOG_CAT_STORE, LOG_INFO, "cat %s, %lu bytes:", name, (unsigned long)f_size(&file));
    /* text lines as they are; other bytes as '?'; at most "most" bytes */
    while ((done < most) && (f_read(&file, chunk, sizeof chunk, &got) == FR_OK) && (got > 0u))
    {
        for (UINT i = 0u; (i < got) && (done < most); i++, done++)
        {
            const char c = chunk[i];

            if ((c == '\n') || (used >= (sizeof row - 1u)))
            {
                row[used] = '\0';
                LOG(LOG_CAT_STORE, LOG_INFO, "| %s", row);
                used = 0u;
            }
            if ((c != '\n') && (c != '\r'))
            {
                row[used++] = ((c >= ' ') && (c <= '~')) ? c : '?';
            }
        }
        watchdog_update();
    }
    if (used > 0u)
    {
        row[used] = '\0';
        LOG(LOG_CAT_STORE, LOG_INFO, "| %s", row);
    }
    (void)f_close(&file);
    s_busy = false;
    return 0;
}

int usb_storage_roll(const char *name, const char *old, uint32_t most)
{
    static FILINFO info; /* static: off the 8 KB stack */
    char path[USB_STORAGE_PATH_MAX + 4];
    char old_path[24];
    const char *const drive = volume();

    if ((drive == NULL) || (name == NULL) || (old == NULL) || s_busy || s_file_open)
    {
        return -1;
    }
    (void)snprintf(path, sizeof path, "%s%s", drive, name);
    (void)snprintf(old_path, sizeof old_path, "%s%s", drive, old);
    s_busy = true;
    FRESULT result = f_stat(path, &info);

    if ((result != FR_OK) || (info.fsize <= (FSIZE_t)most))
    {
        s_busy = false;
        return 0; /* not there, or small enough */
    }
    (void)f_unlink(old_path); /* the one before; FR_NO_FILE when there is none */
    result = f_rename(path, old_path);
    s_busy = false;
    s_sd_dirty = true;
    LOG(LOG_CAT_STORE, LOG_INFO, "%s over %lu bytes: now %s, FatFs result %d", name,
        (unsigned long)most, old, (int)result);
    return (result == FR_OK) ? 0 : -1;
}

int usb_storage_remove(const char *name)
{
    const char *const drive = volume();
    char path[USB_STORAGE_PATH_MAX + 4];

    if ((drive == NULL) || (name == NULL) || s_busy || s_file_open)
    {
        return -1;
    }
    (void)snprintf(path, sizeof path, "%s%s", drive, name);
    s_busy = true;
    const FRESULT result = f_unlink(path);

    s_busy = false;
    s_sd_dirty = true;
    LOG(LOG_CAT_STORE, LOG_INFO, "rm %s: FatFs result %d (0 = removed, 4 = no such file)", name,
        (int)result);
    return (result == FR_OK) ? 0 : -1;
}

int usb_storage_read_all(const char *name, UsbStorageChunk chunk, void *context)
{
    static uint8_t data[512];
    const char *const drive = volume();
    char path[USB_STORAGE_PATH_MAX + 4];
    FIL file;
    UINT got = 0u;
    long total = 0;

    if ((drive == NULL) || (name == NULL) || (chunk == NULL) || s_busy || s_file_open)
    {
        return -1;
    }
    (void)snprintf(path, sizeof path, "%s%s", drive, name);
    s_busy = true;
    if (f_open(&file, path, FA_READ) != FR_OK)
    {
        s_busy = false;
        LOG(LOG_CAT_STORE, LOG_INFO, "read %s: no such file", name);
        return -1;
    }
    while ((f_read(&file, data, sizeof data, &got) == FR_OK) && (got > 0u))
    {
        s_busy = false; /* the chunk may paint; it does not call in here */
        chunk(context, data, (size_t)got);
        s_busy = true;
        total += (long)got;
        watchdog_update();
    }
    (void)f_close(&file);
    s_busy = false;
    return (int)total;
}

long usb_storage_read_at(const char *name, uint32_t offset, uint8_t *out, size_t cap)
{
    const char *const drive = volume();
    char path[USB_STORAGE_PATH_MAX + 4];
    FIL file;
    UINT got = 0u;

    if ((drive == NULL) || (name == NULL) || (out == NULL) || s_busy || s_file_open)
    {
        return -1;
    }
    (void)snprintf(path, sizeof path, "%s%s", drive, name);
    s_busy = true;
    FRESULT result = f_open(&file, path, FA_READ);

    if (result == FR_OK)
    {
        result = f_lseek(&file, (FSIZE_t)offset);
        if (result == FR_OK)
        {
            result = f_read(&file, out, (UINT)cap, &got);
        }
        (void)f_close(&file);
    }
    s_busy = false;
    return (result == FR_OK) ? (long)got : -1;
}

bool usb_storage_exists(const char *name)
{
    static FILINFO info; /* static: off the 8 KB stack */
    char path[USB_STORAGE_PATH_MAX + 4];
    const char *const drive = volume();

    if ((drive == NULL) || (name == NULL) || s_busy)
    {
        return false;
    }
    (void)snprintf(path, sizeof path, "%s%s", drive, name);
    s_busy = true;
    const bool there = f_stat(path, &info) == FR_OK;

    s_busy = false;
    return there;
}

int usb_storage_create(const char *name)
{
    const char *const drive = volume();
    char path[USB_STORAGE_PATH_MAX + 4]; /* "DOWNLOADS/" and a long name from Kermit */

    if ((drive == NULL) || (name == NULL) || s_busy || s_file_open)
    {
        return -1;
    }
    (void)snprintf(path, sizeof path, "%s%s", drive, name);
    s_busy = true;
    const FRESULT result = f_open(&s_file, path, FA_WRITE | FA_CREATE_ALWAYS);

    s_busy = false;
    if (checked(result, "create", name) != 0)
    {
        return -1;
    }
    s_file_open = true;
    s_file_drive = (BYTE)(drive[0] - '0');
    return 0;
}

int usb_storage_test(void)
{
    static const char k_text[] = "RP2350pc storage test: written and read back\r\n";
    static char back[sizeof k_text];
    const char *const drive = volume();
    char path[USB_STORAGE_PATH_MAX + 4];
    FIL file;
    UINT got = 0u;

    if (drive == NULL)
    {
        LOG(LOG_CAT_STORE, LOG_INFO, "test: no stick or FAT card");
        return -1;
    }
    if (usb_storage_append("TEST.TXT", k_text, sizeof k_text - 1u) != 0)
    {
        LOG(LOG_CAT_STORE, LOG_ERROR, "test: write to TEST.TXT failed");
        return -1;
    }
    (void)snprintf(path, sizeof path, "%sTEST.TXT", drive);
    s_busy = true;
    FRESULT result = f_open(&file, path, FA_READ);

    if (result == FR_OK)
    {
        const FSIZE_t size = f_size(&file);

        result = f_lseek(&file, size - (FSIZE_t)(sizeof k_text - 1u));
        if (result == FR_OK)
        {
            result = f_read(&file, back, sizeof k_text - 1u, &got);
        }
        (void)f_close(&file);
    }
    s_busy = false;
    back[got] = '\0';
    const bool same = (result == FR_OK) && (got == sizeof k_text - 1u) &&
                      (memcmp(back, k_text, got) == 0);

    LOG(LOG_CAT_STORE, same ? LOG_INFO : LOG_ERROR, "test: %s TEST.TXT on %s, read back %s "
        "(FatFs %d, %u bytes)", "appended to", drive, same ? "the same" : "DIFFERENT",
        (int)result, (unsigned)got);
    return same ? 0 : -1;
}

const char *usb_storage_format_text(void)
{
    return s_format_said;
}

int usb_storage_sd_text(char *out, size_t cap)
{
    static const char *const k_types[] = {"?", "FAT12", "FAT16", "FAT32", "exFAT"};

    if ((out == NULL) || (cap == 0u))
    {
        return -1;
    }
    if ((s_sd_state == SD_READY) && s_sd_dirty && !s_busy && !s_file_open)
    {
        /* written since the last count: count now, so the text is never behind */
        s_busy = true;
        sd_count();
        s_busy = false;
    }
    switch (s_sd_state)
    {
    case SD_READY:
        (void)snprintf(out, cap, "%s, %lu files, %lu MB used of %lu MB",
                       k_types[(s_sd_fs.fs_type <= 4u) ? s_sd_fs.fs_type : 0u],
                       (unsigned long)s_sd_files, (unsigned long)(s_sd_used / 1000000u),
                       (unsigned long)(s_sd_total / 1000000u));
        return 0;
    case SD_NOT_FAT:
        (void)snprintf(out, cap, "%s; F12 Information, Format SD card", s_sd_why);
        return 0;
    default:
        out[0] = '\0';
        return -1;
    }
}

void usb_storage_poll(void)
{
    static const char *const k_paths[STICKS] = {"0:", "2:"};

    sd_poll();
    for (int i = 0; (i < STICKS) && !s_busy; i++)
    {
        Stick *const st = &s_sticks[i];

        if (st->state != STICK_CAME)
        {
            continue;
        }
        const uint32_t block_bytes = block_size_of(st->address);

        if (block_bytes != SECTOR_BYTES)
        {
            st->state = STICK_FAILED;
            LOG(LOG_CAT_STORE, LOG_ERROR, "stick %d: blocks of %lu bytes, only %u can be used", i + 1,
                (unsigned long)block_bytes, SECTOR_BYTES);
            continue;
        }
        s_busy = true;
        const FRESULT result = f_mount(&st->fs, k_paths[i], 1u);

        s_busy = false;
        if (result != FR_OK)
        {
            if (st->state == STICK_CAME)
            {
                st->state = STICK_FAILED;
            }
            /* FR_NO_FILESYSTEM (13): not FAT or exFAT, e.g. NTFS (ffconf.h). */
            LOG(LOG_CAT_STORE, LOG_ERROR,
                "stick %d: not mounted, FatFs result %d (13 = not FAT or exFAT)", i + 1, (int)result);
            continue;
        }
        if (st->state == STICK_CAME)
        {
            st->state = STICK_READY;
            LOG(LOG_CAT_STORE, LOG_INFO, "stick %d: mounted as drive %s", i + 1, k_paths[i]);
        }
    }
}

/* The drive files go to: the stick when mounted, else the card; NULL for none. */
static int s_preferred = USB_STORAGE_STICK; /* the setting "storage" (usb_storage_prefer) */

/* The drive in use: the preferred one when it is there, else the other one. */
static const char *volume(void)
{
    const bool card = s_sd_state == SD_READY;

    if ((s_preferred == USB_STORAGE_CARD) && card)
    {
        return "1:";
    }
    if (s_sticks[0].state == STICK_READY)
    {
        return "0:";
    }
    if (s_sticks[1].state == STICK_READY)
    {
        return "2:";
    }
    return card ? "1:" : NULL;
}

void usb_storage_prefer(int drive)
{
    s_preferred = (drive == USB_STORAGE_CARD) ? USB_STORAGE_CARD : USB_STORAGE_STICK;
}

int usb_storage_drive_in_use(void)
{
    const char *const drive = volume();

    return (drive == NULL) ? -1 : (drive[0] - '0');
}

const char *usb_storage_drive_name(void)
{
    const char *const drive = volume();

    return (drive == NULL) ? "none" : ((drive[0] == '1') ? "card" : ((drive[0] == '0') ? "stick" : "stick 2"));
}

bool usb_storage_is_ready(void)
{
    return volume() != NULL;
}

/* A FatFs result as 0 or -1, logged when it failed. */
static int checked(FRESULT result, const char *what, const char *name)
{
    if (result == FR_OK)
    {
        return 0;
    }
    LOG(LOG_CAT_STORE, LOG_ERROR, "%s: %s %s failed, FatFs result %d",
        usb_storage_drive_name(), what, name, (int)result);
    return -1;
}

int usb_storage_append(const char *name, const void *data, size_t length)
{
    FIL file;
    UINT written = 0u;

    if ((name == NULL) || (data == NULL) || !usb_storage_is_ready() || s_busy)
    {
        return -1;
    }
    char path[USB_STORAGE_PATH_MAX + 4];

    (void)snprintf(path, sizeof path, "%s%s", volume(), name);
    s_busy = true;
    int result = checked(f_open(&file, path, FA_WRITE | FA_OPEN_APPEND), "open", name);

    if (result == 0)
    {
        result = checked(f_write(&file, data, (UINT)length, &written), "write", name);
        if ((result == 0) && (written != (UINT)length))
        {
            result = checked(FR_DENIED, "write (stick full?)", name);
        }
        const int closed = checked(f_close(&file), "close", name);

        result = (result == 0) ? closed : result;
    }
    s_busy = false;
    return result;
}

int usb_storage_folder(const char *folder)
{
    char path[USB_STORAGE_PATH_MAX + 4];
    const char *const drive = volume();

    if ((folder == NULL) || (drive == NULL) || s_busy)
    {
        return -1;
    }
    (void)snprintf(path, sizeof path, "%s%s", drive, folder);
    s_busy = true;
    const FRESULT result = f_mkdir(path);

    s_busy = false;
    if (result == FR_OK)
    {
        s_sd_dirty = true;
        LOG(LOG_CAT_STORE, LOG_INFO, "folder %s made", path);
    }
    /* FR_EXIST: there already, which is what is wanted */
    return ((result == FR_OK) || (result == FR_EXIST)) ? 0 : -1;
}

int usb_storage_create_numbered(const char *folder, const char *stem, const char *ext,
                                char *name, size_t cap)
{
    if ((folder == NULL) || (stem == NULL) || (ext == NULL) || (name == NULL) ||
        (strlen(stem) > 4u) || (strlen(ext) > 3u) || (cap < (strlen(folder) + 14u)) ||
        !usb_storage_is_ready() || s_busy || s_file_open)
    {
        return -1;
    }
    if ((folder[0] != '\0') && (usb_storage_folder(folder) != 0))
    {
        return -1; /* the folder is made before the file (Ronny, 11 December 2026) */
    }
    const char *const drive = volume();
    char path[USB_STORAGE_PATH_MAX + 4];

    s_busy = true;
    FRESULT result = FR_EXIST;

    /* The first free number. A linear search: a few hundred files at most on a debug stick. */
    for (unsigned n = 1u; (n <= 9999u) && (result == FR_EXIST) && usb_storage_is_ready(); n++)
    {
        (void)snprintf(name, cap, "%s%s%s%04u.%s", folder, (folder[0] != '\0') ? "/" : "", stem,
                       n, ext); /* fits: cap was checked above */
        (void)snprintf(path, sizeof path, "%s%s", drive, name);
        result = f_open(&s_file, path, FA_WRITE | FA_CREATE_NEW);
    }
    s_busy = false;
    if (checked(result, "create", name) != 0)
    {
        return -1;
    }
    s_file_open = true;
    s_file_drive = (BYTE)(drive[0] - '0');
    return 0;
}

int usb_storage_write(const void *data, size_t length)
{
    UINT written = 0u;

    if ((data == NULL) || !s_file_open || s_busy || !usb_storage_is_ready())
    {
        return -1;
    }
    s_busy = true;
    int result = checked(f_write(&s_file, data, (UINT)length, &written), "write", "file");

    if ((result == 0) && (written != (UINT)length))
    {
        result = checked(FR_DENIED, "write (stick full?)", "file");
    }
    s_busy = false;
    return result;
}

int usb_storage_close(void)
{
    if (!s_file_open || s_busy)
    {
        return -1;
    }
    s_busy = true;
    s_file_open = false;
    const int result = checked(f_close(&s_file), "close", "file");

    s_busy = false;
    return result;
}

/* ---- calls that name their drive (the file browser) ---- */

bool usb_storage_drive_ready(int drive)
{
    if (drive == USB_STORAGE_CARD)
    {
        return s_sd_state == SD_READY;
    }
    const Stick *const st = (drive >= 0) ? stick_of((BYTE)drive) : NULL;

    return (st != NULL) && (st->state == STICK_READY);
}

/* "0:PATH" for a path from the root ("DIR/NAME.TXT", "" for the root itself); false when the
   drive is not there, a call is going on, or the path does not fit. */
static bool path_on(int drive, const char *name, char *path, size_t cap)
{
    if (!usb_storage_drive_ready(drive) || s_busy || s_file_open || (name == NULL))
    {
        return false;
    }
    const int n = snprintf(path, cap, "%d:%s", drive, name);

    return (n > 0) && ((size_t)n < cap);
}

int usb_storage_entries(int drive, const char *folder, UsbStorageEntry *out, int cap)
{
    DIR dir;
    FILINFO info;
    char path[USB_STORAGE_PATH_MAX + 4];
    int count = 0;

    if ((out == NULL) || !path_on(drive, (folder != NULL) ? folder : "", path, sizeof path))
    {
        return -1;
    }
    s_busy = true;
    if (f_opendir(&dir, path) != FR_OK)
    {
        s_busy = false;
        return -1;
    }
    while ((count < cap) && (f_readdir(&dir, &info) == FR_OK) && (info.fname[0] != '\0'))
    {
        if (strlen(info.fname) >= sizeof out[count].name)
        {
            continue; /* too long for the list */
        }
        (void)snprintf(out[count].name, sizeof out[count].name, "%s", info.fname);
        out[count].size = (uint32_t)info.fsize;
        out[count].folder = (info.fattrib & AM_DIR) != 0u;
        count++;
    }
    (void)f_closedir(&dir);
    s_busy = false;
    return count;
}

long usb_storage_read_on(int drive, const char *name, uint32_t offset, uint8_t *out, size_t cap)
{
    char path[USB_STORAGE_PATH_MAX + 4];
    FIL file;
    UINT got = 0u;

    if ((out == NULL) || !path_on(drive, name, path, sizeof path))
    {
        return -1;
    }
    s_busy = true;
    FRESULT result = f_open(&file, path, FA_READ);

    if (result == FR_OK)
    {
        result = f_lseek(&file, (FSIZE_t)offset);
        if (result == FR_OK)
        {
            result = f_read(&file, out, (UINT)cap, &got);
        }
        (void)f_close(&file);
    }
    s_busy = false;
    return (result == FR_OK) ? (long)got : -1;
}

int usb_storage_mkdir_on(int drive, const char *name)
{
    char path[USB_STORAGE_PATH_MAX + 4];

    if (!path_on(drive, name, path, sizeof path))
    {
        return -1;
    }
    s_busy = true;
    const FRESULT result = f_mkdir(path);

    s_busy = false;
    s_sd_dirty = true;
    LOG(LOG_CAT_STORE, LOG_INFO, "mkdir %s: FatFs result %d", path, (int)result);
    return (result == FR_OK) ? 0 : -1;
}

/* Cut the last part off a path: "1:A/B" becomes "1:A". */
static void path_up(char *path)
{
    char *const slash = strrchr(path, '/');
    char *const colon = strchr(path, ':');

    if ((slash != NULL) && ((colon == NULL) || (slash > colon)))
    {
        *slash = '\0';
    }
}

int usb_storage_remove_on(int drive, const char *name)
{
    static char path[USB_STORAGE_PATH_MAX + 4]; /* static: off the 8 KB stack */
    static FILINFO info;
    DIR dir;
    int removed = 0;

    if (!path_on(drive, name, path, sizeof path))
    {
        return -1;
    }
    const size_t top = strlen(path);

    s_busy = true;
    /* A folder is emptied from the deepest level up, with one folder open at a time (no
       recursion: core 0 has an 8 KB stack): open the folder in path; a file in it is deleted;
       a folder in it is gone into; an empty folder is deleted and path goes up one level. It
       ends when the folder asked for itself is deleted, or at a plain file at once. */
    for (;;)
    {
        if (f_stat(path, &info) != FR_OK)
        {
            break;
        }
        if ((info.fattrib & AM_DIR) == 0u)
        {
            removed += (f_unlink(path) == FR_OK) ? 1 : 0;
            if (strlen(path) <= top)
            {
                break; /* the file asked for */
            }
            path_up(path);
            continue;
        }
        if (f_opendir(&dir, path) != FR_OK)
        {
            break;
        }
        const FRESULT got = f_readdir(&dir, &info);

        (void)f_closedir(&dir);
        if ((got == FR_OK) && (info.fname[0] != '\0'))
        {
            const size_t used = strlen(path);
            const size_t length = strlen(info.fname);

            if ((used + 1u + length) >= sizeof path)
            {
                break; /* too deep for the path: stop rather than delete half */
            }
            path[used] = '/';
            memcpy(&path[used + 1u], info.fname, length + 1u);
            continue;
        }
        const bool done = strlen(path) <= top;

        removed += (f_unlink(path) == FR_OK) ? 1 : 0; /* the folder, empty now */
        if (done)
        {
            break;
        }
        path_up(path);
    }
    s_busy = false;
    s_sd_dirty = true;
    path[top] = '\0';
    const bool gone = f_stat(path, &info) == FR_NO_FILE;

    LOG(LOG_CAT_STORE, LOG_INFO, "rm %s: %d removed, %s", path, removed, gone ? "gone" : "NOT gone");
    return gone ? 0 : -1;
}

int usb_storage_rename_on(int drive, const char *from, const char *to)
{
    char old_path[USB_STORAGE_PATH_MAX + 4];
    char new_path[USB_STORAGE_PATH_MAX + 4];

    if (!path_on(drive, from, old_path, sizeof old_path) ||
        !path_on(drive, to, new_path, sizeof new_path))
    {
        return -1;
    }
    s_busy = true;
    const FRESULT result = f_rename(old_path, new_path);

    s_busy = false;
    s_sd_dirty = true;
    LOG(LOG_CAT_STORE, LOG_INFO, "rename %s %s: FatFs result %d", old_path, new_path, (int)result);
    return (result == FR_OK) ? 0 : -1;
}

long usb_storage_copy(int from, const char *name, int to)
{
    static uint8_t data[512];
    static char src_path[USB_STORAGE_PATH_MAX + 4]; /* static: off the 8 KB stack */
    static char dst_path[USB_STORAGE_PATH_MAX + 4];
    static FIL src;
    static FIL dst;
    long total = 0;
    UINT got = 0u;
    UINT put = 0u;

    if ((name == NULL) || (from == to))
    {
        return -1;
    }
    const char *const slash = strrchr(name, '/');
    const char *const base = (slash != NULL) ? (slash + 1) : name;

    if (!path_on(from, name, src_path, sizeof src_path) ||
        !path_on(to, base, dst_path, sizeof dst_path))
    {
        return -1;
    }
    s_busy = true;
    FRESULT result = f_open(&src, src_path, FA_READ);

    if (result == FR_OK)
    {
        result = f_open(&dst, dst_path, FA_WRITE | FA_CREATE_ALWAYS);
        const bool dst_open = (result == FR_OK);

        while (result == FR_OK)
        {
            result = f_read(&src, data, sizeof data, &got);
            if ((result != FR_OK) || (got == 0u))
            {
                break;
            }
            result = f_write(&dst, data, got, &put);
            result = ((result == FR_OK) && (put != got)) ? FR_DENIED : result; /* full */
            total += (long)put;
            watchdog_update(); /* a big file takes many seconds */
        }
        const FRESULT closed = dst_open ? f_close(&dst) : FR_OK;

        result = (result == FR_OK) ? closed : result;
        (void)f_close(&src);
    }
    s_busy = false;
    s_sd_dirty = true;
    LOG(LOG_CAT_STORE, LOG_INFO, "copy %s to %s: %ld bytes, FatFs result %d", src_path, dst_path,
        total, (int)result);
    return (result == FR_OK) ? total : -1;
}
