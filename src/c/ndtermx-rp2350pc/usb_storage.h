/*
 * usb_storage.h - a USB stick on the RP2350pc's USB-A sockets, as files: FatFs over TinyUSB's
 * mass storage host driver. Debug build only (CMake option RP2350PC_DEBUG, debug_log.h); it uses
 * the USB host started by usb_keyboard_start. The stick instead of the SD card: Ronny, 7 December
 * 2026, "use usb stick preferable instead of sdcard as this pi pc has usb".
 *
 * Every call here runs USB until the stick answers (TinyUSB's tuh_task), so it is made from the
 * main loop only, never from a USB callback. One file is open at a time.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef USB_STORAGE_H
#define USB_STORAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * @brief The card's file system for the Hardware page: "FAT32, 12 files, 3 MB used of 7948 MB",
 *        or that it is not FAT.
 * @param out Gets the text; "" when no card is in.
 * @param cap Size of out.
 * @return 0, or -1 when no card is in.
 */
int usb_storage_sd_text(char *out, size_t cap);

/** The drives, as FatFs numbers them (ffconf.h FF_VOLUMES), for the calls that name one (the
    file browser, Ronny 11 December 2026: up to 2 sticks and the card). */
enum
{
    USB_STORAGE_STICK = 0,  /**< FatFs drive 0: the first USB stick */
    USB_STORAGE_CARD = 1,   /**< FatFs drive 1: the microSD card */
    USB_STORAGE_STICK2 = 2, /**< FatFs drive 2: the second USB stick */
    USB_STORAGE_DRIVES = 3
};

#define USB_STORAGE_PATH_MAX 160 /* a path from the root, "DIR/SUB/NAME.TXT" */

/** A file or folder of a folder (usb_storage_entries). */
typedef struct
{
    char name[64]; /**< its name; a longer one is left out of the list */
    uint32_t size; /**< bytes */
    bool folder;
} UsbStorageEntry;

/**
 * @brief Which drive logs, screenshots and downloads go to (the setting "storage", Ronny
 *        11 December 2026): the card, or the first stick that is in; with only one drive in,
 *        that one is used.
 * @param drive USB_STORAGE_STICK (the default) or USB_STORAGE_CARD.
 */
void usb_storage_prefer(int drive);

/**
 * @brief The drive in use now (usb_storage_prefer, and which drives are in).
 * @return USB_STORAGE_STICK, USB_STORAGE_CARD, USB_STORAGE_STICK2, or -1 when none is in.
 */
int usb_storage_drive_in_use(void);

/**
 * @brief Whether a drive is there and mounted (FAT or exFAT).
 * @param drive USB_STORAGE_STICK, USB_STORAGE_CARD or USB_STORAGE_STICK2.
 * @return true when it can be used.
 */
bool usb_storage_drive_ready(int drive);

/**
 * @brief The files and folders of a folder, in the order of the folder.
 * @param drive  A USB_STORAGE_ drive.
 * @param folder Path from the root ("" or NULL for the root, "PLOTS/OLD").
 * @param out    Filled.
 * @param cap    Room in out; more entries are left out.
 * @return Entries put in out, or -1 (no such drive or folder, busy).
 */
int usb_storage_entries(int drive, const char *folder, UsbStorageEntry *out, int cap);

/**
 * @brief Read part of a file of a named drive.
 * @param drive  A USB_STORAGE_ drive.
 * @param name   Path from the root.
 * @param offset Byte to start at.
 * @param out    Gets the bytes.
 * @param cap    Bytes at most.
 * @return Bytes read (0 at the end), or -1.
 */
long usb_storage_read_on(int drive, const char *name, uint32_t offset, uint8_t *out, size_t cap);

/**
 * @brief Make a folder.
 * @param drive A USB_STORAGE_ drive.
 * @param name  Path from the root of the new folder.
 * @return 0, or -1.
 */
int usb_storage_mkdir_on(int drive, const char *name);

/**
 * @brief Delete a file, or a folder with everything in it (Ronny, 11 December 2026: "delete
 *        all, after asking"; the asking is the caller's).
 * @param drive A USB_STORAGE_ drive.
 * @param name  Path from the root.
 * @return 0 when it is gone, or -1.
 */
int usb_storage_remove_on(int drive, const char *name);

/**
 * @brief Give a file or folder a new name (or move it to another folder of the same drive).
 * @param drive A USB_STORAGE_ drive.
 * @param from  Path it has.
 * @param to    Path it gets; nothing of that name may be there.
 * @return 0, or -1.
 */
int usb_storage_rename_on(int drive, const char *from, const char *to);

/**
 * @brief Copy a file to the root folder of another drive, under its own name (an old one there
 *        is replaced). It runs to the end before it returns.
 * @param from A USB_STORAGE_ drive: the one the file is on.
 * @param name Path of the file from the root.
 * @param to   A USB_STORAGE_ drive, not from.
 * @return Bytes copied, or -1.
 */
long usb_storage_copy(int from, const char *name, int to);

/**
 * @brief Log the files in the root folder of the drive in use (stick first, else card).
 * @return Entries, or -1 when no drive is mounted.
 */
int usb_storage_list(void);

/** Gets a file's bytes, part by part (usb_storage_read_all). */
typedef void (*UsbStorageChunk)(void *context, const uint8_t *data, size_t length);

/**
 * @brief Read a whole file of the drive in use and give it to chunk, 512 bytes at a time.
 * @param name    8.3 name in the root folder.
 * @param chunk   Gets each part.
 * @param context Given to chunk.
 * @return Bytes read, or -1 (no drive, no such file).
 */
int usb_storage_read_all(const char *name, UsbStorageChunk chunk, void *context);

/**
 * @brief Read part of a file of the drive in use.
 * @param name   Name in the root folder.
 * @param offset Byte to start at.
 * @param out    Gets the bytes.
 * @param cap    Bytes at most.
 * @return Bytes read (0 at the end), or -1 (no drive, no such file, busy).
 */
long usb_storage_read_at(const char *name, uint32_t offset, uint8_t *out, size_t cap);

/**
 * @brief Whether a file or folder of this name is on the drive in use (root folder).
 * @param name Path from the root.
 * @return true when it is there; false when not, or no drive, or busy.
 */
bool usb_storage_exists(const char *name);

/**
 * @brief Make a file (an old one of that name is replaced) and open it for usb_storage_write;
 *        usb_storage_close ends it.
 * @param name Path from the root; its folder must be there (usb_storage_folder).
 * @return 0, or -1.
 */
int usb_storage_create(const char *name);

/**
 * @brief Log a file of the drive in use, line by line (other bytes as '?').
 * @param name 8.3 name in the root folder.
 * @param most Bytes at most.
 * @return 0, or -1 (no drive, no such file).
 */
int usb_storage_cat(const char *name, size_t most);

/**
 * @brief Delete a file of the drive in use; the log says how it went.
 * @param name 8.3 name in the root folder.
 * @return 0, or -1.
 */
int usb_storage_remove(const char *name);

/**
 * @brief Keep a growing file small: when name on the drive in use is over most bytes, it
 *        becomes old (an old one of that name is deleted first), and the next write starts
 *        name afresh.
 * @param name 8.3 name in the root folder, e.g. "LOG.TXT".
 * @param old  8.3 name it gets, e.g. "LOG.OLD".
 * @param most Bytes name may have.
 * @return 0 (also when nothing had to be done), or -1.
 */
int usb_storage_roll(const char *name, const char *old, uint32_t most);

/**
 * @brief Add a line to TEST.TXT on the drive in use, read it back and compare; the log says
 *        how it went.
 * @return 0 when the same came back, -1 otherwise.
 */
int usb_storage_test(void);

/**
 * @brief The result of the last format since start, for the Hardware page.
 * @return "" when none was tried.
 */
const char *usb_storage_format_text(void);

/** Called while the card is formatted: blocks written so far and about how many in all. */
typedef void (*UsbStorageProgress)(uint32_t done, uint32_t total);

/**
 * @brief Wipe the microSD card and make it FAT32 (a partition table, two FATs, 32 KB clusters).
 *        Blocks until done: tens of seconds on a large card (one block per write).
 * @param progress Called every 64 blocks written; NULL for none.
 * @return 0, or -1 (no card, a file open, or FatFs failed: the log says which).
 */
int usb_storage_sd_format(UsbStorageProgress progress);

/** @brief Mount a stick or a card that came; call from the main loop. */
void usb_storage_poll(void);

/**
 * @brief Where files go now, for the log: "stick", "card" or "none".
 * @return The name.
 */
const char *usb_storage_drive_name(void);

/**
 * @brief Is a stick or a card mounted and working (files go to the stick first)?
 * @return true when files can be written.
 */
bool usb_storage_is_ready(void);

/**
 * @brief Add bytes at the end of a file, made when it is not there; closed again after, so a
 *        crash loses nothing that was written.
 * @param name   An 8.3 name in the stick's top folder, e.g. "LOG.TXT".
 * @param data   The bytes.
 * @param length How many.
 * @return 0, or -1 (no stick, or the stick failed).
 */
int usb_storage_append(const char *name, const void *data, size_t length);

/** The folder screenshots go in, on the drive in use (Ronny, 11 December 2026). */
#define USB_STORAGE_SHOTS     "SCREENSHOTS"
/** The folder files received by Kermit go in, on the drive in use (Ronny, 11 December 2026). */
#define USB_STORAGE_DOWNLOADS "DOWNLOADS"

/**
 * @brief Make a folder in the root of the drive in use unless it is there already.
 * @param folder Its name.
 * @return 0 when it is there now, or -1.
 */
int usb_storage_folder(const char *folder);

/**
 * @brief Make a new file with the first free number, "SHOT0001.BMP" and up, in a folder of the
 *        drive in use, and open it for usb_storage_write; the folder is made first when it is
 *        not there.
 * @param folder Folder from the root ("" for the root itself).
 * @param stem   Up to 4 letters.
 * @param ext    Up to 3 letters.
 * @param name   Gets the path of the file made, "SCREENSHOTS/SHOT0001.BMP".
 * @param cap    Room in name: at least strlen(folder) + 14.
 * @return 0, or -1.
 */
int usb_storage_create_numbered(const char *folder, const char *stem, const char *ext,
                                char *name, size_t cap);

/**
 * @brief Write bytes to the file of usb_storage_create_numbered.
 * @param data   The bytes.
 * @param length How many.
 * @return 0, or -1.
 */
int usb_storage_write(const void *data, size_t length);

/**
 * @brief Close the file of usb_storage_create_numbered.
 * @return 0, or -1.
 */
int usb_storage_close(void);

#endif
