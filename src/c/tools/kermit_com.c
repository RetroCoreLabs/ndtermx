/*
 * kermit_com.c - Kermit with the RP2350pc over its USB-PGM1 port (COMn on Windows), for testing
 * shared/ui/kermit.c against the board (Ronny, 11 December 2026).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The program sends the board command "! kermit cdc receive" or "! kermit cdc send NAME" (the
 * board's command line, usb_log_device.c), after which the port carries Kermit packets until
 * the transfer ends; then the board is a log port again. Log lines that arrive before the
 * switch are skipped by the engine, which looks for the packet mark (SOH).
 *
 * Built from src/c/ with mingw in WSL:
 *   x86_64-w64-mingw32-gcc -std=gnu11 -O2 -Wall -Wextra -I shared/ui \
 *       tools/kermit_com.c shared/ui/kermit.c -o build-win/kermit_com.exe
 * Use (on Windows, with nothing else holding the port, e.g. no rp2350pc_log.py):
 *   kermit_com COM25 send LOCALFILE      the board saves it in DOWNLOADS
 *   kermit_com COM25 get BOARDPATH       the board sends it; saved here under its name
 */
#include "kermit.h"

#include <stdio.h>
#include <string.h>
#include <windows.h>

static HANDLE s_port = INVALID_HANDLE_VALUE;
static FILE *s_file;
static int s_done_ok;

static uint32_t now_ms(void)
{
    return (uint32_t)GetTickCount();
}

static void port_write(const uint8_t *bytes, size_t length)
{
    DWORD put = 0;

    (void)WriteFile(s_port, bytes, (DWORD)length, &put, NULL);
}

static void on_send(void *context, const uint8_t *bytes, size_t length)
{
    (void)context;
    port_write(bytes, length);
}

static bool on_open_read(void *context, const char *name, uint32_t *size)
{
    long end = 0;

    (void)context;
    s_file = fopen(name, "rb");
    if (s_file == NULL)
    {
        return false;
    }
    (void)fseek(s_file, 0L, SEEK_END);
    end = ftell(s_file);
    *size = (end > 0L) ? (uint32_t)end : 0u;
    return true;
}

static int on_read(void *context, uint32_t offset, uint8_t *buffer, size_t cap)
{
    (void)context;
    if ((s_file == NULL) || (fseek(s_file, (long)offset, SEEK_SET) != 0))
    {
        return -1;
    }
    return (int)fread(buffer, 1u, cap, s_file);
}

static bool on_open_write(void *context, const char *name)
{
    (void)context;
    s_file = fopen(name, "wb");
    printf("receiving %s: %s\n", name, (s_file != NULL) ? "open" : "could not make it");
    return s_file != NULL;
}

static void on_write(void *context, const uint8_t *data, size_t length)
{
    (void)context;
    if (s_file != NULL)
    {
        (void)fwrite(data, 1u, length, s_file);
    }
}

static void on_close(void *context)
{
    (void)context;
    if (s_file != NULL)
    {
        (void)fclose(s_file);
        s_file = NULL;
    }
}

static void on_completed(void *context, const char *name)
{
    (void)context;
    printf("file done: %s\n", name);
}

static void on_transfer(void *context)
{
    (void)context;
    s_done_ok = 1;
}

static void on_error(void *context, const char *message)
{
    (void)context;
    printf("error: %s\n", message);
}

/* COMn at 115200 8N1 (a USB serial port takes any speed; never 1200, which restarts the board
   into its boot loader), reads that come back after 20 ms with what there is. */
static int port_open(const char *name)
{
    char path[32];
    DCB dcb;
    COMMTIMEOUTS timeouts = {MAXDWORD, 0, 20, 0, 500};

    (void)snprintf(path, sizeof path, "\\\\.\\%s", name);
    s_port = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (s_port == INVALID_HANDLE_VALUE)
    {
        return -1;
    }
    memset(&dcb, 0, sizeof dcb);
    dcb.DCBlength = sizeof dcb;
    (void)GetCommState(s_port, &dcb);
    dcb.BaudRate = 115200;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE; /* the board sends only to a port that is open */
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    (void)SetCommState(s_port, &dcb);
    (void)SetCommTimeouts(s_port, &timeouts);
    return 0;
}

int main(int argc, char **argv)
{
    static Kermit k; /* static: about 7.7 KB */
    KermitCallbacks cb = {0};
    char command[160];
    uint8_t data[512];
    DWORD got = 0;

    if ((argc != 4) || ((strcmp(argv[2], "send") != 0) && (strcmp(argv[2], "get") != 0)))
    {
        printf("use: kermit_com COMn send LOCALFILE | kermit_com COMn get BOARDPATH\n");
        return 2;
    }
    if (port_open(argv[1]) != 0)
    {
        printf("cannot open %s (another program has it?)\n", argv[1]);
        return 1;
    }
    cb.send = on_send;
    cb.open_read = on_open_read;
    cb.read = on_read;
    cb.open_write = on_open_write;
    cb.write = on_write;
    cb.close = on_close;
    cb.file_completed = on_completed;
    cb.transfer_completed = on_transfer;
    cb.error = on_error;
    if (kermit_init(&k, NULL, &cb) != 0)
    {
        return 1;
    }
    const bool sending = strcmp(argv[2], "send") == 0;

    (void)snprintf(command, sizeof command, "! kermit cdc %s%s\n",
                   sending ? "receive" : "send ", sending ? "" : argv[3]);
    port_write((const uint8_t *)command, strlen(command));
    if (sending)
    {
        Sleep(300); /* the board takes the command on its next pass */
        if (kermit_begin_send(&k, argv[3], now_ms()) != 0)
        {
            printf("cannot send %s\n", argv[3]);
            return 1;
        }
    }
    else if (kermit_begin_receive(&k, now_ms()) != 0)
    {
        return 1;
    }
    const uint32_t start = now_ms();

    while (!kermit_is_done(&k))
    {
        if (ReadFile(s_port, data, sizeof data, &got, NULL) && (got > 0u))
        {
            kermit_feed(&k, data, got, now_ms());
        }
        kermit_poll(&k, now_ms());
    }
    const KermitStats *const st = kermit_stats(&k);

    printf("%s: %lu file bytes, %lu packets sent, %lu received, %lu retries, %lu ms\n",
           s_done_ok ? "done" : "FAILED", (unsigned long)st->file_bytes,
           (unsigned long)st->packets_sent, (unsigned long)st->packets_received,
           (unsigned long)st->retries, (unsigned long)(now_ms() - start));
    on_close(NULL);
    CloseHandle(s_port);
    return s_done_ok ? 0 : 1;
}
