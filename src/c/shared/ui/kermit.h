/*
 * kermit.h - the Kermit file transfer protocol: send and receive one file over the line.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Ported from the C# engine of RetroTerm (RetroTerm.Core.Protocols.Kermit: KermitEngine.cs,
 * KermitEncoding.cs, KermitChecksum.cs, KermitParameters.cs, KermitConst.cs, KermitOptions.cs,
 * KermitTransferStatistics.cs, IKermitFileHandler.cs), which was itself ported from C-Kermit
 * (ckcpro.w, ckcfns.c, ckcfn2.c, ckcker.h). The behaviour and the defaults are the C# ones;
 * where this file does something else, the comment at that place says why.
 *
 * The engine has no clock, no thread and no operating system call, and allocates nothing: all
 * buffers are in the Kermit struct (about 7 KB, so do not put one on a small stack). The caller
 * drives it:
 *   - kermit_feed()  with the bytes that came from the line,
 *   - kermit_poll()  now and then, so a reply that never comes is noticed (the timeout),
 *   - the callbacks in KermitCallbacks write to the line, read and write the file, and report.
 * Times are milliseconds from any free-running counter; it may wrap.
 */
#ifndef KERMIT_H
#define KERMIT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* KermitConst.cs */
#define KERMIT_SOH                   0x01u /* start of a packet, Ctrl-A */
#define KERMIT_DEFAULT_EOL           0x0Du /* end of a packet, CR */
#define KERMIT_DEFAULT_CTL_QUOTE     '#'
#define KERMIT_DEFAULT_8BIT_QUOTE    '&'
#define KERMIT_DEFAULT_REPEAT_PREFIX '~' /* not used: the C# sends ' ' (no repeat counts) */
#define KERMIT_SP                    32
#define KERMIT_MAX_SHORT_LENGTH      94
#define KERMIT_DEFAULT_PACKET_SIZE   80
#define KERMIT_SEQUENCE_MODULO       64
#define KERMIT_DEFAULT_TIMEOUT       8 /* seconds */
#define KERMIT_DEFAULT_MAX_RETRIES   10
#define KERMIT_PARAMS_LENGTH         9 /* bytes of the S packet and its ACK (KermitParameters) */

/* KermitEngine.cs BufferSize: every buffer of the engine has this size. */
#define KERMIT_BUFFER_SIZE 1024
/* Longest file name kept, with its ending NUL. The C# has no limit (a .NET string). */
#define KERMIT_NAME_MAX 256
/* Longest text of an E packet the engine sends: KermitEngine.cs SendError cuts at 80. */
#define KERMIT_ERROR_TEXT_MAX 80

/* PacketType.cs */
#define KERMIT_TYPE_SEND_INIT   'S'
#define KERMIT_TYPE_INIT        'I'
#define KERMIT_TYPE_FILE_HEADER 'F'
#define KERMIT_TYPE_DATA        'D'
#define KERMIT_TYPE_EOF         'Z'
#define KERMIT_TYPE_BREAK       'B'
#define KERMIT_TYPE_ACK         'Y'
#define KERMIT_TYPE_NAK         'N'
#define KERMIT_TYPE_ERROR       'E'
#define KERMIT_TYPE_GENERIC     'G'
#define KERMIT_TYPE_TEXT        'X'

/** State of the engine (KermitEnums.cs KermitState). */
typedef enum
{
    KERMIT_IDLE,
    KERMIT_SENDING_INIT,         /**< sent S, waits for its ACK */
    KERMIT_SENDING_FILE_HEADER,  /**< sent F, waits for its ACK */
    KERMIT_SENDING_DATA,         /**< sent D, waits for its ACK */
    KERMIT_SENDING_EOF,          /**< sent Z, waits for its ACK */
    KERMIT_SENDING_BREAK,        /**< sent B, waits for its ACK */
    KERMIT_RECEIVING_INIT,       /**< waits for S */
    KERMIT_RECEIVING_FILE_HEADER, /**< waits for F or B */
    KERMIT_RECEIVING_DATA,       /**< waits for D or Z */
    KERMIT_SERVING,              /**< server: waits for S or a G command */
    KERMIT_COMPLETED,
    KERMIT_FAILED
} KermitState;

/** Parity of the line (KermitEnums.cs ParityMode). */
typedef enum
{
    KERMIT_PARITY_NONE,
    KERMIT_PARITY_EVEN,
    KERMIT_PARITY_ODD,
    KERMIT_PARITY_MARK,
    KERMIT_PARITY_SPACE
} KermitParity;

/** Settings of one side (KermitOptions.cs). kermit_options_default() gives the C# defaults. */
typedef struct
{
    int max_receive_packet_size; /**< longest packet we take; 80 */
    int timeout;                 /**< seconds we wait for a reply; 8 */
    int max_retries;             /**< tries per packet; 10 */
    int padding_count;           /**< 0 */
    uint8_t padding_char;        /**< 0 */
    uint8_t end_of_line;         /**< CR */
    uint8_t control_quote;       /**< '#' */
    uint8_t eighth_bit_quote;    /**< '&' */
    KermitParity parity;         /**< none */
    bool force_8bit_quoting;     /**< ask for 8th-bit quoting on an 8-bit line too */
    uint8_t mark;                /**< start of a packet; SOH */
    int block_check_type;        /**< 1, 2 or 3 */
    int delay;                   /**< seconds before sending; the caller waits, not the engine */
} KermitOptions;

/** What one side says in its S packet or the ACK of it (KermitParameters.cs). */
typedef struct
{
    int max_packet_length;
    int timeout;
    int padding_count;
    uint8_t padding_char;
    uint8_t end_of_line;
    uint8_t control_quote;
    uint8_t eighth_bit_quote; /**< 'Y', 'N' or the prefix character */
    uint8_t check_type;       /**< '1', '2' or '3' */
    uint8_t repeat_prefix;    /**< ' ': no repeat counts */
} KermitParams;

/** Counts of a transfer (KermitTransferStatistics.cs). */
typedef struct
{
    uint32_t chars_sent;
    uint32_t chars_received;
    uint32_t file_bytes;
    uint32_t packets_sent;     /**< writes to the line (each is one packet) */
    uint32_t packets_received; /**< whole packets with a good check */
    uint32_t retries;
    uint32_t timeouts;
    uint32_t elapsed_ms;
    bool use_8bit_quoting;
    int block_check_type;
    int max_send_data_length;
} KermitStats;

/**
 * The program's side of the engine. IKermitFileHandler.cs for the file calls, the events of
 * KermitEngine.cs for the rest. Every call gets context. Any of the report calls may be NULL.
 */
typedef struct
{
    void *context;

    /** Write bytes to the line. The bytes are only valid during the call. */
    void (*send)(void *context, const uint8_t *bytes, size_t length);

    /** Open a file to send; *size gets its length. @return true when it is open. */
    bool (*open_read)(void *context, const char *name, uint32_t *size);
    /** Read from the open file at offset. @return bytes read, 0 at the end, -1 on a fault. */
    int (*read)(void *context, uint32_t offset, uint8_t *buffer, size_t cap);
    /** Create a file to receive into. @return true when it is open. */
    bool (*open_write)(void *context, const char *name);
    /** Append bytes to the file being received. */
    void (*write)(void *context, const uint8_t *data, size_t length);
    /** Close the open file. Called also when no file is open (as the C# does). */
    void (*close)(void *context);

    /** A file starts (FileStarting). */
    void (*file_starting)(void *context, const char *name);
    /** A file is done (FileCompleted). */
    void (*file_completed)(void *context, const char *name);
    /** The whole transfer is done (TransferCompleted). */
    void (*transfer_completed)(void *context);
    /** The transfer failed (ErrorOccurred). */
    void (*error)(void *context, const char *message);
    /** The counts changed (KermitTransferStatistics.Updated). */
    void (*progress)(void *context, const KermitStats *stats);
} KermitCallbacks;

/** One parsed packet (KermitPacket.cs). data points into the engine and lasts until the next
 *  packet. */
typedef struct
{
    uint8_t sequence;
    uint8_t type;
    const uint8_t *data;
    size_t length;
    bool check_valid;
} KermitPacket;

/** The engine. Fields are private: use the functions. */
typedef struct
{
    KermitOptions options;
    KermitCallbacks cb;
    KermitStats stats;

    KermitState state;
    uint8_t sequence;
    int retry_count;
    char file_name[KERMIT_NAME_MAX];
    char error_text[KERMIT_NAME_MAX]; /**< text of an E packet that came */
    uint32_t file_size;

    KermitParams local_params;
    KermitParams remote_params;
    bool use_8bit_quoting;
    uint8_t ebq_prefix;
    uint8_t ctl_prefix;
    uint8_t remote_eol;
    int max_send_data_length;
    int negotiated_check_type;
    bool check_type_negotiated;

    uint8_t receive_buffer[KERMIT_BUFFER_SIZE];
    size_t receive_length;
    uint8_t packet_data[KERMIT_BUFFER_SIZE];
    uint8_t send_buffer[KERMIT_BUFFER_SIZE];
    uint8_t last_sent[KERMIT_BUFFER_SIZE];
    size_t last_sent_length;
    uint8_t encode_buffer[KERMIT_BUFFER_SIZE];
    uint8_t decode_buffer[KERMIT_BUFFER_SIZE];
    uint8_t file_buffer[KERMIT_BUFFER_SIZE];
    int file_read_offset;
    int file_read_length;
    uint32_t file_offset; /**< where the next read of the file starts */

    uint32_t now_ms;
    uint32_t start_ms;
    uint32_t deadline_ms;
    bool timer_armed;
} Kermit;

/* --- The encoding primitives of KermitConst.cs (ckcker.h tochar/unchar/ctl). --- */

/** @brief Number 0..94 to its printable character. @param v Number. @return v + 32. */
static inline uint8_t kermit_tochar(int v)
{
    return (uint8_t)((v + KERMIT_SP) & 0xFF);
}

/** @brief Printable character back to its number. @param c Character. @return c - 32. */
static inline int kermit_unchar(int c)
{
    return (c - KERMIT_SP) & 0xFF;
}

/** @brief Control character to printable and back (XOR 64). @param c Byte. @return c ^ 64. */
static inline uint8_t kermit_ctl(int c)
{
    return (uint8_t)((c ^ 64) & 0xFF);
}

/**
 * @brief Set the C# defaults (KermitOptions.cs).
 * @param options Filled.
 */
void kermit_options_default(KermitOptions *options);

/**
 * @brief Whether 8th-bit quoting is asked for: forced, or any parity (KermitOptions.cs
 *        Use8BitQuoting).
 * @param options The settings.
 * @return true when it is.
 */
bool kermit_options_use_8bit(const KermitOptions *options);

/**
 * @brief Byte with even parity in bit 7 (KermitConst.cs AddEvenParity).
 * @param b Byte; bit 7 is ignored.
 * @return The byte with its parity bit.
 */
uint8_t kermit_even_parity(uint8_t b);

/**
 * @brief Type 1 block check: 6-bit folded sum (ckcfn2.c chk1, KermitChecksum.cs).
 * @param data   LEN through the last data byte.
 * @param length Bytes.
 * @return 0..63.
 */
int kermit_check1(const uint8_t *data, size_t length);

/**
 * @brief Type 2 block check: 12-bit sum (ckcfn2.c chk2).
 * @param data   Bytes.
 * @param length Bytes.
 * @return 0..4095.
 */
int kermit_check2(const uint8_t *data, size_t length);

/**
 * @brief Type 3 block check: CRC-CCITT as C-Kermit does it (ckcfn2.c chk3).
 * @param data   Bytes.
 * @param length Bytes.
 * @return 0..65535.
 */
int kermit_check3(const uint8_t *data, size_t length);

/**
 * @brief Quote raw bytes for a packet's data field (KermitEncoding.cs Encode). Stops before a
 *        byte whose quoted form does not fit in max_output.
 * @param input      Raw bytes.
 * @param in_length  How many.
 * @param output     Quoted bytes; room for max_output.
 * @param max_output Most bytes to write.
 * @param ctl_quote  Control prefix, normally '#'.
 * @param ebq_quote  8th-bit prefix, normally '&'.
 * @param use_8bit   Whether 8th-bit quoting is on.
 * @param consumed   Gets how many input bytes went in. May be NULL.
 * @return Bytes written, or -1 on bad arguments.
 */
int kermit_encode(const uint8_t *input, size_t in_length, uint8_t *output, size_t max_output,
                  uint8_t ctl_quote, uint8_t ebq_quote, bool use_8bit, size_t *consumed);

/**
 * @brief Undo the quoting of a data field (KermitEncoding.cs Decode). A prefix at the very end
 *        is dropped, as in the C#.
 * @param input     Quoted bytes.
 * @param in_length How many.
 * @param output    Raw bytes; room for in_length is always enough.
 * @param cap       Room in output.
 * @param ctl_quote Control prefix.
 * @param ebq_quote 8th-bit prefix.
 * @param use_8bit  Whether 8th-bit quoting is on.
 * @return Bytes written, or -1 on bad arguments.
 */
int kermit_decode(const uint8_t *input, size_t in_length, uint8_t *output, size_t cap,
                  uint8_t ctl_quote, uint8_t ebq_quote, bool use_8bit);

/**
 * @brief The C# defaults of KermitParameters (the 'Y' 8th-bit field and type '1').
 * @param params Filled.
 */
void kermit_params_default(KermitParams *params);

/**
 * @brief What our S packet or ACK says, from our settings (KermitParameters.FromOptions).
 * @param params  Filled.
 * @param options The settings.
 */
void kermit_params_from_options(KermitParams *params, const KermitOptions *options);

/**
 * @brief Write the 9 parameter bytes (KermitParameters.Encode).
 * @param params The values.
 * @param out    Room for KERMIT_PARAMS_LENGTH bytes.
 * @return KERMIT_PARAMS_LENGTH, or -1 on bad arguments.
 */
int kermit_params_encode(const KermitParams *params, uint8_t *out);

/**
 * @brief Read parameter bytes; fields past the end keep what they had (KermitParameters.Decode).
 * @param params Updated.
 * @param data   The data field of an S packet or of its ACK.
 * @param length Bytes.
 */
void kermit_params_decode(KermitParams *params, const uint8_t *data, size_t length);

/**
 * @brief Agree on 8th-bit quoting (KermitParameters.Negotiate8BitQuoting).
 * @param local  Our field: 'Y', 'N' or a prefix.
 * @param remote Theirs.
 * @param prefix Gets the prefix to use ('&' when none is agreed).
 * @return true when 8th-bit quoting is on.
 */
bool kermit_negotiate_8bit(uint8_t local, uint8_t remote, uint8_t *prefix);

/**
 * @brief Make the engine idle with these settings (the KermitEngine constructor).
 * @param k         The engine.
 * @param options   Settings, copied. NULL gives the defaults.
 * @param callbacks The program's side, copied. send is required; the file calls are required
 *                  for the direction used.
 * @return 0, or -1 on bad arguments.
 */
int kermit_init(Kermit *k, const KermitOptions *options, const KermitCallbacks *callbacks);

/**
 * @brief Back to idle for another transfer (KermitEngine.Reset). Settings are kept.
 * @param k The engine.
 */
void kermit_reset(Kermit *k);

/**
 * @brief Start sending a file: the S packet goes out now (KermitEngine.BeginSend).
 * @param k      The engine.
 * @param name   File to send, as open_read knows it. The name sent has no directory.
 * @param now_ms Time now.
 * @return 0, or -1 when not idle or on bad arguments.
 */
int kermit_begin_send(Kermit *k, const char *name, uint32_t now_ms);

/**
 * @brief Wait for the other side's S packet (KermitEngine.BeginReceive).
 * @param k      The engine.
 * @param now_ms Time now.
 * @return 0, or -1 when not idle.
 */
int kermit_begin_receive(Kermit *k, uint32_t now_ms);

/**
 * @brief Server: take files sent to us, and G F / G L to finish (KermitEngine.BeginServe).
 * @param k      The engine.
 * @param now_ms Time now.
 * @return 0, or -1 when not idle.
 */
int kermit_begin_serve(Kermit *k, uint32_t now_ms);

/**
 * @brief Stop: send an E packet, close the file, fail (KermitEngine.Cancel). No error call.
 * @param k The engine.
 */
void kermit_cancel(Kermit *k);

/**
 * @brief Bytes from the line (KermitEngine.ProcessReceivedData). Replies go out through send.
 * @param k      The engine.
 * @param bytes  What came.
 * @param length How many.
 * @param now_ms Time now.
 */
void kermit_feed(Kermit *k, const uint8_t *bytes, size_t length, uint32_t now_ms);

/**
 * @brief Notice a reply that did not come: when the timeout has run out since the last byte
 *        sent or received, the last packet is sent again or the transfer fails
 *        (KermitFileTransfer.cs timeout timer). Call it often, e.g. every 100 ms.
 * @param k      The engine.
 * @param now_ms Time now.
 */
void kermit_poll(Kermit *k, uint32_t now_ms);

/**
 * @brief The timeout ran out: send the last packet again or fail (KermitEngine.NotifyTimeout).
 *        kermit_poll calls it; a caller with its own timer may call it instead.
 * @param k The engine.
 */
void kermit_notify_timeout(Kermit *k);

/**
 * @brief State now.
 * @param k The engine.
 * @return The state.
 */
KermitState kermit_state(const Kermit *k);

/**
 * @brief Whether the transfer is over (completed or failed).
 * @param k The engine.
 * @return true when it is.
 */
bool kermit_is_done(const Kermit *k);

/**
 * @brief Name of a state, as the C# enum names it ("SendingData").
 * @param state The state.
 * @return Text, never NULL.
 */
const char *kermit_state_name(KermitState state);

/**
 * @brief Counts so far.
 * @param k The engine.
 * @return The counts; valid as long as the engine.
 */
const KermitStats *kermit_stats(const Kermit *k);

/**
 * @brief File bytes a second times 10, as KermitTransferStatistics.EffectiveBaud.
 * @param stats The counts.
 * @return Baud, 0 before the first millisecond.
 */
uint32_t kermit_effective_baud(const KermitStats *stats);

/**
 * @brief Make one whole packet with the engine's agreed settings, parity included
 *        (KermitEngine.BuildPacket). Used by the engine; open for tests.
 * @param k      The engine.
 * @param out    Room for length + 8 bytes.
 * @param cap    Room in out.
 * @param seq    Sequence number 0..63.
 * @param type   Packet type.
 * @param data   Data field, already quoted.
 * @param length Bytes in it; at most 91 fit in a short packet.
 * @return Bytes of the packet, or -1 when it does not fit.
 */
int kermit_build_packet(const Kermit *k, uint8_t *out, size_t cap, uint8_t seq, uint8_t type,
                        const uint8_t *data, size_t length);

/** What kermit_scan_send_init keeps between calls: the part of a packet seen so far, so an S
 *  packet split over two pieces of the line is still found. Owned by the caller; clear it with
 *  kermit_scan_reset (or memset to 0) before the first call. */
typedef struct
{
    uint8_t packet[2 + KERMIT_MAX_SHORT_LENGTH]; /**< SOH, LEN and up to 94 more bytes */
    size_t length;                               /**< bytes of it seen so far, 0 = none */
} KermitScan;

/**
 * @brief Forget a part packet kept by kermit_scan_send_init.
 * @param scan The scan state.
 */
void kermit_scan_reset(KermitScan *scan);

/**
 * @brief Look for a whole S packet with a good type 1 check on the line, to start a receive by
 *        itself (TerminalSession.cs ScanForKermitSendInit). The pieces are looked at as one
 *        stream: a packet split over several calls is found when its last byte comes.
 * @param scan   The scan state, kept between calls by the caller.
 * @param data   Bytes from the line.
 * @param length How many.
 * @return true when an S packet ended in this piece.
 */
bool kermit_scan_send_init(KermitScan *scan, const uint8_t *data, size_t length);

#endif
