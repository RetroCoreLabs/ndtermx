/*
 * kermit.c - the Kermit file transfer protocol engine (kermit.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * A line-for-line port of RetroTerm's C# KermitEngine.cs and its helpers; the names of the C#
 * methods are given at each function so the two can be read side by side. Packet layout
 * (KermitPacket.cs, short packets only):
 *   MARK LEN SEQ TYPE DATA... CHECK EOL
 * LEN = tochar(data + 2 + check bytes). The check covers LEN through the last data byte.
 */
#include "kermit.h"

#include <stdio.h>
#include <string.h>

/* ckcfn2.c crcta[] / crctb[] in hex, as KermitChecksum.cs has them. */
static const uint16_t k_crc_high[16] = {0x0000u, 0x1081u, 0x2102u, 0x3183u, 0x4204u, 0x5285u,
                                        0x6306u, 0x7387u, 0x8408u, 0x9489u, 0xA50Au, 0xB58Bu,
                                        0xC60Cu, 0xD68Du, 0xE70Eu, 0xF78Fu};
static const uint16_t k_crc_low[16] = {0x0000u, 0x1189u, 0x2312u, 0x329Bu, 0x4624u, 0x57ADu,
                                       0x6536u, 0x74BFu, 0x8C48u, 0x9DC1u, 0xAF5Au, 0xBED3u,
                                       0xCA6Cu, 0xDBE5u, 0xE97Eu, 0xF8F7u};

/* ------------------------------------------------------------------------------------------ */
/* Primitives (KermitConst.cs)                                                                 */
/* ------------------------------------------------------------------------------------------ */

static bool is_control(uint8_t b)
{
    return (b < 32u) || (b == 127u);
}

/* 63..95 ('?' to '_') after a control prefix is a ctl()-made control character
 * (KermitConst.cs IsCtlEncoded). */
static bool is_ctl_encoded(uint8_t b)
{
    const int v = b & 0x7F;
    return (v >= 63) && (v <= 95);
}

uint8_t kermit_even_parity(uint8_t b)
{
    const unsigned v = b & 0x7Fu;
    unsigned bits = 0u;

    for (unsigned m = v; m != 0u; m >>= 1u)
    {
        bits += m & 0x01u;
    }
    return (uint8_t)(v | ((bits & 0x01u) << 7u));
}

void kermit_options_default(KermitOptions *options)
{
    if (options == NULL)
    {
        return;
    }
    memset(options, 0, sizeof *options);
    options->max_receive_packet_size = KERMIT_DEFAULT_PACKET_SIZE;
    options->timeout = KERMIT_DEFAULT_TIMEOUT;
    options->max_retries = KERMIT_DEFAULT_MAX_RETRIES;
    options->padding_count = 0;
    options->padding_char = 0u;
    options->end_of_line = KERMIT_DEFAULT_EOL;
    options->control_quote = KERMIT_DEFAULT_CTL_QUOTE;
    options->eighth_bit_quote = KERMIT_DEFAULT_8BIT_QUOTE;
    options->parity = KERMIT_PARITY_NONE;
    options->force_8bit_quoting = false;
    options->mark = KERMIT_SOH;
    options->block_check_type = 1;
    options->delay = 0;
}

bool kermit_options_use_8bit(const KermitOptions *options)
{
    return (options != NULL) &&
           (options->force_8bit_quoting || (options->parity != KERMIT_PARITY_NONE));
}

/* ------------------------------------------------------------------------------------------ */
/* Block checks (KermitChecksum.cs, from ckcfn2.c)                                             */
/* ------------------------------------------------------------------------------------------ */

int kermit_check1(const uint8_t *data, size_t length)
{
    int sum = 0;

    for (size_t i = 0u; i < length; i++)
    {
        sum += data[i];
    }
    return (sum + ((sum & 0xC0) >> 6u)) & 0x3F;
}

int kermit_check2(const uint8_t *data, size_t length)
{
    int sum = 0;

    for (size_t i = 0u; i < length; i++)
    {
        sum += data[i];
    }
    return sum & 0x0FFF;
}

int kermit_check3(const uint8_t *data, size_t length)
{
    unsigned crc = 0u;

    for (size_t i = 0u; i < length; i++)
    {
        const unsigned c = crc ^ data[i];
        crc = (crc >> 8u) ^ k_crc_high[(c & 0xF0u) >> 4u] ^ k_crc_low[c & 0x0Fu];
    }
    return (int)(crc & 0xFFFFu);
}

/* Bytes the block check of a type takes: 1, 2 or 3. */
static int check_length(int type)
{
    if (type == 3)
    {
        return 3;
    }
    return (type == 2) ? 2 : 1;
}

/* Writes the check bytes of a type over cover (KermitEngine.cs BuildPacket and TryExtractPacket
 * share this layout): type 3 is 4 + 6 + 6 bits, type 2 is 6 + 6, type 1 one 6-bit byte. */
static int put_check(uint8_t *out, int type, const uint8_t *cover, size_t length)
{
    if (type == 3)
    {
        const int crc = kermit_check3(cover, length);
        out[0] = kermit_tochar((crc >> 12u) & 0x0F);
        out[1] = kermit_tochar((crc >> 6u) & 0x3F);
        out[2] = kermit_tochar(crc & 0x3F);
        return 3;
    }
    if (type == 2)
    {
        const int chk = kermit_check2(cover, length);
        out[0] = kermit_tochar((chk >> 6u) & 0x3F);
        out[1] = kermit_tochar(chk & 0x3F);
        return 2;
    }
    out[0] = kermit_tochar(kermit_check1(cover, length));
    return 1;
}

/* ------------------------------------------------------------------------------------------ */
/* Quoting (KermitEncoding.cs, from ckcfns.c getpkt and decode)                                */
/* ------------------------------------------------------------------------------------------ */

int kermit_encode(const uint8_t *input, size_t in_length, uint8_t *output, size_t max_output,
                  uint8_t ctl_quote, uint8_t ebq_quote, bool use_8bit, size_t *consumed)
{
    size_t out = 0u;
    size_t in = 0u;

    if (((input == NULL) && (in_length > 0u)) || ((output == NULL) && (max_output > 0u)))
    {
        return -1;
    }
    for (; in < in_length; in++)
    {
        uint8_t b = input[in];
        bool need_ebq = false;
        size_t needed = 1u;

        /* Count the bytes first, so a character is written whole or not at all. */
        if (use_8bit && ((b & 0x80u) != 0u))
        {
            need_ebq = true;
            b = (uint8_t)(b & 0x7Fu);
            needed++;
        }
        if (is_control(b) || (b == ctl_quote) || (use_8bit && (b == ebq_quote)))
        {
            needed++;
        }
        if ((out + needed) > max_output)
        {
            break;
        }
        if (need_ebq)
        {
            output[out++] = ebq_quote;
        }
        if (is_control(b))
        {
            output[out++] = ctl_quote;
            output[out++] = kermit_ctl(b);
        }
        else if ((b == ctl_quote) || (use_8bit && (b == ebq_quote)))
        {
            output[out++] = ctl_quote;
            output[out++] = b;
        }
        else
        {
            output[out++] = b;
        }
    }
    if (consumed != NULL)
    {
        *consumed = in;
    }
    return (int)out;
}

int kermit_decode(const uint8_t *input, size_t in_length, uint8_t *output, size_t cap,
                  uint8_t ctl_quote, uint8_t ebq_quote, bool use_8bit)
{
    size_t out = 0u;
    size_t i = 0u;

    if (((input == NULL) && (in_length > 0u)) || (output == NULL))
    {
        return -1;
    }
    while ((i < in_length) && (out < cap))
    {
        uint8_t b = input[i++];
        uint8_t high = 0u;

        if (use_8bit && (b == ebq_quote))
        {
            if (i >= in_length)
            {
                break;
            }
            high = 0x80u;
            b = input[i++];
        }
        if (b == ctl_quote)
        {
            if (i >= in_length)
            {
                break;
            }
            b = input[i++];
            /* Outside 63..95 it is a quoted literal such as "##" or "#&" (KermitEncoding.cs). */
            if (is_ctl_encoded(b))
            {
                b = kermit_ctl(b);
            }
        }
        output[out++] = (uint8_t)(b | high);
    }
    return (int)out;
}

/* ------------------------------------------------------------------------------------------ */
/* Parameters (KermitParameters.cs)                                                            */
/* ------------------------------------------------------------------------------------------ */

void kermit_params_default(KermitParams *params)
{
    if (params == NULL)
    {
        return;
    }
    params->max_packet_length = KERMIT_DEFAULT_PACKET_SIZE;
    params->timeout = KERMIT_DEFAULT_TIMEOUT;
    params->padding_count = 0;
    params->padding_char = 0u;
    params->end_of_line = KERMIT_DEFAULT_EOL;
    params->control_quote = KERMIT_DEFAULT_CTL_QUOTE;
    params->eighth_bit_quote = 'Y';
    params->check_type = '1';
    params->repeat_prefix = ' ';
}

void kermit_params_from_options(KermitParams *params, const KermitOptions *options)
{
    if ((params == NULL) || (options == NULL))
    {
        return;
    }
    params->max_packet_length = options->max_receive_packet_size;
    params->timeout = options->timeout;
    params->padding_count = options->padding_count;
    params->padding_char = options->padding_char;
    params->end_of_line = options->end_of_line;
    params->control_quote = options->control_quote;
    params->eighth_bit_quote = kermit_options_use_8bit(options) ? options->eighth_bit_quote : 'N';
    params->check_type = (uint8_t)('0' + options->block_check_type);
    params->repeat_prefix = ' ';
}

int kermit_params_encode(const KermitParams *params, uint8_t *out)
{
    if ((params == NULL) || (out == NULL))
    {
        return -1;
    }
    out[0] = kermit_tochar(params->max_packet_length);
    out[1] = kermit_tochar(params->timeout);
    out[2] = kermit_tochar(params->padding_count);
    out[3] = kermit_ctl(params->padding_char);
    out[4] = kermit_tochar(params->end_of_line);
    out[5] = params->control_quote;
    out[6] = params->eighth_bit_quote;
    out[7] = params->check_type;
    out[8] = params->repeat_prefix;
    return KERMIT_PARAMS_LENGTH;
}

void kermit_params_decode(KermitParams *params, const uint8_t *data, size_t length)
{
    if ((params == NULL) || (data == NULL))
    {
        return;
    }
    if (length >= 1u)
    {
        params->max_packet_length = kermit_unchar(data[0]);
    }
    if (length >= 2u)
    {
        params->timeout = kermit_unchar(data[1]);
    }
    if (length >= 3u)
    {
        params->padding_count = kermit_unchar(data[2]);
    }
    if (length >= 4u)
    {
        params->padding_char = kermit_ctl(data[3]);
    }
    if (length >= 5u)
    {
        params->end_of_line = (uint8_t)kermit_unchar(data[4]);
    }
    if (length >= 6u)
    {
        params->control_quote = data[5];
    }
    if (length >= 7u)
    {
        params->eighth_bit_quote = data[6];
    }
    if (length >= 8u)
    {
        params->check_type = data[7];
    }
    if (length >= 9u)
    {
        params->repeat_prefix = data[8];
    }
}

bool kermit_negotiate_8bit(uint8_t local, uint8_t remote, uint8_t *prefix)
{
    uint8_t p = KERMIT_DEFAULT_8BIT_QUOTE;
    bool on = false;

    if ((local == 'N') || (remote == 'N'))
    {
        on = false;
    }
    else if ((local == 'Y') && (remote == 'Y'))
    {
        on = true;
    }
    else if (local == 'Y')
    {
        p = remote;
        on = true;
    }
    else if (remote == 'Y')
    {
        p = local;
        on = true;
    }
    else if (local == remote)
    {
        p = local;
        on = true;
    }
    if (prefix != NULL)
    {
        *prefix = p;
    }
    return on;
}

/* ------------------------------------------------------------------------------------------ */
/* Engine helpers                                                                              */
/* ------------------------------------------------------------------------------------------ */

static uint8_t next_sequence(uint8_t seq)
{
    return (uint8_t)((seq + 1u) % KERMIT_SEQUENCE_MODULO);
}

static uint8_t strip_if_needed(const Kermit *k, uint8_t b)
{
    return (k->options.parity != KERMIT_PARITY_NONE) ? (uint8_t)(b & 0x7Fu) : b;
}

/* KermitEngine.cs ApplyParity. */
static uint8_t apply_parity(const Kermit *k, uint8_t b)
{
    switch (k->options.parity)
    {
    case KERMIT_PARITY_EVEN:
        return kermit_even_parity(b);
    case KERMIT_PARITY_SPACE:
        return (uint8_t)(b & 0x7Fu);
    case KERMIT_PARITY_MARK:
        return (uint8_t)(b | 0x80u);
    case KERMIT_PARITY_ODD:
        return (uint8_t)(kermit_even_parity(b) ^ 0x80u);
    case KERMIT_PARITY_NONE:
        /* fall through */
    default:
        return b;
    }
}

/* Check type of a packet: S and I packets and the ACK of the S use type 1; the agreed type only
 * after the S/ACK exchange (KermitEngine.cs BuildPacket and TryExtractPacket). */
static int packet_check_type(const Kermit *k, uint8_t type)
{
    const bool is_init = (type == KERMIT_TYPE_SEND_INIT) || (type == KERMIT_TYPE_INIT);
    return (k->check_type_negotiated && !is_init) ? k->negotiated_check_type : 1;
}

static void report_progress(Kermit *k)
{
    k->stats.elapsed_ms = k->now_ms - k->start_ms;
    if (k->cb.progress != NULL)
    {
        k->cb.progress(k->cb.context, &k->stats);
    }
}

/* The timer of KermitFileTransfer.cs ResetTimeoutTimer: restarted on every packet sent and every
 * piece received. A timeout of 0 means no timer, as there. */
static void restart_timer(Kermit *k)
{
    if (k->options.timeout <= 0)
    {
        return;
    }
    k->deadline_ms = k->now_ms + ((uint32_t)k->options.timeout * 1000u);
    k->timer_armed = true;
}

/* KermitEngine.cs EmitData, with the counting and timer of KermitFileTransfer.cs
 * OnEngineDataToSend. */
static void emit(Kermit *k, const uint8_t *bytes, size_t length)
{
    k->cb.send(k->cb.context, bytes, length);
    k->stats.chars_sent += (uint32_t)length;
    k->stats.packets_sent++;
    restart_timer(k);
    report_progress(k);
}

static void close_file(Kermit *k)
{
    if (k->cb.close != NULL)
    {
        k->cb.close(k->cb.context);
    }
}

/* KermitEngine.cs SendPacket (save_last true) and SendNak / SendError (false). */
static void send_packet(Kermit *k, uint8_t seq, uint8_t type, const uint8_t *data, size_t length,
                        bool save_last)
{
    const int n = kermit_build_packet(k, k->send_buffer, sizeof k->send_buffer, seq, type, data,
                                      length);
    if (n <= 0)
    {
        return;
    }
    if (save_last)
    {
        memcpy(k->last_sent, k->send_buffer, (size_t)n);
        k->last_sent_length = (size_t)n;
    }
    emit(k, k->send_buffer, (size_t)n);
}

/* KermitEngine.cs SendError: the text cut at 80 bytes, sent with the current sequence. */
static void send_error(Kermit *k, const char *text)
{
    size_t n = strlen(text);

    if (n > KERMIT_ERROR_TEXT_MAX)
    {
        n = KERMIT_ERROR_TEXT_MAX;
    }
    send_packet(k, k->sequence, KERMIT_TYPE_ERROR, (const uint8_t *)text, n, false);
}

/* KermitEngine.cs Fail. */
static void fail(Kermit *k, const char *reason)
{
    close_file(k);
    k->state = KERMIT_FAILED;
    k->timer_armed = false;
    if (k->cb.error != NULL)
    {
        k->cb.error(k->cb.context, reason);
    }
}

static void complete(Kermit *k)
{
    k->state = KERMIT_COMPLETED;
    k->timer_armed = false;
    if (k->cb.transfer_completed != NULL)
    {
        k->cb.transfer_completed(k->cb.context);
    }
}

/* KermitEngine.cs RetryOrFail. The C# never counts retries (AddRetry is not called anywhere);
 * here each repeat of a packet is counted, which changes nothing on the line. */
static void retry_or_fail(Kermit *k)
{
    if (k->state == KERMIT_SERVING)
    {
        /* A server waiting for a command NAKs packet 0 at each timeout and waits on: no retry
         * is counted and it never gives up (Kermit Protocol Manual, F. da Cruz, 6th ed.,
         * section 6.6, Rec_Server_Idle: "Timeout | Send NAK(0) | Rec_Server_Idle"; Ronny,
         * 11 December 2026). */
        send_packet(k, 0u, KERMIT_TYPE_NAK, NULL, 0u, false);
        return;
    }
    k->retry_count++;
    if (k->retry_count > k->options.max_retries)
    {
        fail(k, "Too many retries");
        return;
    }
    k->stats.retries++;
    if ((k->state == KERMIT_RECEIVING_INIT) && (k->last_sent_length == 0u))
    {
        /* A receiver that has sent nothing yet NAKs the S packet it waits for, so a sender that
         * waits for a NAK starts, and so the wait ends after max_retries (Kermit Protocol
         * Manual, F. da Cruz, 6th ed., "Timeouts, NAKs, and Retries"). The C# waited for ever
         * here; fixed in both, Ronny 11 December 2026. */
        send_packet(k, 0u, KERMIT_TYPE_NAK, NULL, 0u, false);
        return;
    }
    if (k->last_sent_length > 0u)
    {
        emit(k, k->last_sent, k->last_sent_length);
    }
}

/* Name as text: bytes above 127 become '?', as .NET Encoding.ASCII does both ways. */
static void copy_ascii_name(char *out, const uint8_t *in, size_t length)
{
    size_t n = (length < (KERMIT_NAME_MAX - 1u)) ? length : (KERMIT_NAME_MAX - 1u);

    for (size_t i = 0u; i < n; i++)
    {
        out[i] = (in[i] > 127u) ? '?' : (char)in[i];
    }
    out[n] = '\0';
}

/* The name without its directory (Path.GetFileName in KermitEngine.cs HandleSendingInit). '/',
 * '\' and ':' all end a directory part here: the board's names look like "0:/DIR/FILE". */
static const char *base_name(const char *path)
{
    const char *base = path;

    for (const char *p = path; *p != '\0'; p++)
    {
        if ((*p == '/') || (*p == '\\') || (*p == ':'))
        {
            base = p + 1;
        }
    }
    return base;
}

/* ------------------------------------------------------------------------------------------ */
/* Packet building and parsing                                                                 */
/* ------------------------------------------------------------------------------------------ */

int kermit_build_packet(const Kermit *k, uint8_t *out, size_t cap, uint8_t seq, uint8_t type,
                        const uint8_t *data, size_t length)
{
    const int check_type = (k != NULL) ? packet_check_type(k, type) : 1;
    const size_t check_len = (size_t)check_length(check_type);
    size_t pos = 0u;

    if ((k == NULL) || (out == NULL) || ((data == NULL) && (length > 0u)))
    {
        return -1;
    }
    /* LEN must stay a printable byte; the C# writes it without a test (tochar & 0xFF). */
    if (((length + 2u + check_len) > 255u - KERMIT_SP) || ((length + 5u + check_len) > cap))
    {
        return -1;
    }
    out[pos++] = k->options.mark;
    out[pos++] = kermit_tochar((int)(length + 2u + check_len));
    out[pos++] = kermit_tochar(seq);
    out[pos++] = type;
    if (length > 0u)
    {
        memcpy(&out[pos], data, length);
        pos += length;
    }
    pos += (size_t)put_check(&out[pos], check_type, &out[1], pos - 1u);
    out[pos++] = k->remote_eol;
    if (k->options.parity != KERMIT_PARITY_NONE)
    {
        for (size_t i = 0u; i < pos; i++)
        {
            out[i] = apply_parity(k, out[i]);
        }
    }
    return (int)pos;
}

static void compact_receive(Kermit *k, size_t offset)
{
    const size_t remaining = (offset < k->receive_length) ? (k->receive_length - offset) : 0u;

    if (remaining > 0u)
    {
        memmove(k->receive_buffer, &k->receive_buffer[offset], remaining);
    }
    k->receive_length = remaining;
}

/* KermitEngine.cs TryExtractPacket: finds MARK, waits for LEN bytes, checks and takes one
 * packet out of the buffer, with the EOL after it when that is there. */
static bool extract_packet(Kermit *k, KermitPacket *packet)
{
    size_t soh = k->receive_length;
    uint8_t *buf = k->receive_buffer;

    for (size_t i = 0u; i < k->receive_length; i++)
    {
        if (strip_if_needed(k, buf[i]) == k->options.mark)
        {
            soh = i;
            break;
        }
    }
    if (soh == k->receive_length)
    {
        k->receive_length = 0u; /* no MARK: nothing here is worth keeping */
        return false;
    }
    compact_receive(k, soh);
    if (k->receive_length < 4u)
    {
        return false;
    }
    const int len = kermit_unchar(strip_if_needed(k, buf[1]));
    const size_t packet_end = 2u + (size_t)len;
    if (k->receive_length < packet_end)
    {
        return false;
    }
    /* Every byte of the packet is taken out below, so stripping parity in place is the same as
     * the stripped copies the C# makes. */
    for (size_t i = 1u; i < packet_end; i++)
    {
        buf[i] = strip_if_needed(k, buf[i]);
    }
    const uint8_t type = buf[3];
    const int check_type = packet_check_type(k, type);
    const int check_len = check_length(check_type);
    const int data_len = ((len - 2 - check_len) > 0) ? (len - 2 - check_len) : 0;
    const int cover_len = 1 + len - check_len; /* LEN + SEQ + TYPE + DATA */

    packet->sequence = (uint8_t)kermit_unchar(buf[2]);
    packet->type = type;
    memcpy(k->packet_data, &buf[4], (size_t)data_len);
    packet->data = k->packet_data;
    packet->length = (size_t)data_len;
    /* A LEN too small to hold the check: the C# would fail on a negative stackalloc. Here the
     * packet is only a bad one, answered with a NAK. */
    packet->check_valid = false;
    if (cover_len >= 1)
    {
        uint8_t want[3];
        (void)put_check(want, check_type, &buf[1], (size_t)cover_len);
        packet->check_valid = (memcmp(want, &buf[1 + cover_len], (size_t)check_len) == 0);
    }
    size_t consume = packet_end;
    if (consume < k->receive_length)
    {
        const uint8_t next = strip_if_needed(k, buf[consume]);
        if ((next == k->remote_eol) || (next == KERMIT_DEFAULT_EOL))
        {
            consume++;
        }
    }
    compact_receive(k, consume);
    return true;
}

/* KermitEngine.cs ApplyRemoteParameters. */
static void apply_remote_parameters(Kermit *k, const uint8_t *data, size_t length)
{
    kermit_params_default(&k->remote_params);
    kermit_params_decode(&k->remote_params, data, length);
    if ((k->remote_params.end_of_line > 0u) && (k->remote_params.end_of_line < 32u))
    {
        k->remote_eol = k->remote_params.end_of_line;
    }
    k->ctl_prefix = k->remote_params.control_quote;
    k->use_8bit_quoting = kermit_negotiate_8bit(k->local_params.eighth_bit_quote,
                                                k->remote_params.eighth_bit_quote, &k->ebq_prefix);
    /* The lower of the two check types; anything else than 1..3 from the other side is 1. */
    int remote_check = k->remote_params.check_type - '0';
    if ((remote_check < 1) || (remote_check > 3))
    {
        remote_check = 1;
    }
    int chk = (k->options.block_check_type < remote_check) ? k->options.block_check_type
                                                            : remote_check;
    if ((chk < 1) || (chk > 3))
    {
        chk = 1;
    }
    k->negotiated_check_type = chk;
    /* check_type_negotiated is set by the callers after the S/ACK exchange, so the ACK of the S
     * still has a type 1 check (KermitEngine.cs). */
    const int check_len = check_length(chk);
    int max = k->remote_params.max_packet_length - 2 - check_len;
    if (max > KERMIT_MAX_SHORT_LENGTH - 2 - check_len)
    {
        max = KERMIT_MAX_SHORT_LENGTH - 2 - check_len;
    }
    k->max_send_data_length = (max < 10) ? 10 : max;
    k->stats.use_8bit_quoting = k->use_8bit_quoting;
    k->stats.max_send_data_length = k->max_send_data_length;
}

/* ------------------------------------------------------------------------------------------ */
/* Sender (KermitEngine.cs Handle* of the sending states)                                      */
/* ------------------------------------------------------------------------------------------ */

/* A NAK, or an ACK of another packet, repeats ours; anything else that is not an ACK is let
 * go. Returns true when it is the ACK we wait for.
 *
 * nak_next_is_ack: true in Send_File, Send_Data, Send_Eof and Send_Break. Kermit Protocol
 * Manual, F. da Cruz, 6th ed., section 3.4 heuristic 1: a NAK for packet n+1 (modulo 64) while
 * waiting for the ACK of packet n means the receiver got n and its ACK was lost, so it counts
 * as that ACK. Taken as a plain NAK, packet n would be sent again until max_retries, because
 * the receiver keeps asking for n+1. Not used for the S packet, whose ACK carries the
 * receiver's parameters, which a NAK does not. */
static bool is_our_ack(Kermit *k, const KermitPacket *p, bool nak_next_is_ack)
{
    if (nak_next_is_ack && (p->type == KERMIT_TYPE_NAK) &&
        (p->sequence == next_sequence(k->sequence)))
    {
        return true;
    }
    if ((p->type == KERMIT_TYPE_NAK) ||
        ((p->type == KERMIT_TYPE_ACK) && (p->sequence != k->sequence)))
    {
        retry_or_fail(k);
        return false;
    }
    return p->type == KERMIT_TYPE_ACK;
}

/* KermitEngine.cs SendNextDataPacket. */
static void send_next_data(Kermit *k)
{
    if (k->file_read_offset >= k->file_read_length)
    {
        k->file_read_length = k->cb.read(k->cb.context, k->file_offset, k->file_buffer,
                                         sizeof k->file_buffer);
        k->file_read_offset = 0;
        if (k->file_read_length > 0)
        {
            /* Counted where the C# counts it: KermitFileTransfer.cs ReadFile. */
            k->file_offset += (uint32_t)k->file_read_length;
            k->stats.file_bytes += (uint32_t)k->file_read_length;
        }
    }
    if (k->file_read_length <= 0)
    {
        send_packet(k, k->sequence, KERMIT_TYPE_EOF, NULL, 0u, true);
        k->state = KERMIT_SENDING_EOF;
        return;
    }
    size_t consumed = 0u;
    const int n = kermit_encode(&k->file_buffer[k->file_read_offset],
                                (size_t)(k->file_read_length - k->file_read_offset),
                                k->encode_buffer, (size_t)k->max_send_data_length, k->ctl_prefix,
                                k->ebq_prefix, k->use_8bit_quoting, &consumed);
    k->file_read_offset += (int)consumed;
    send_packet(k, k->sequence, KERMIT_TYPE_DATA, k->encode_buffer, (size_t)((n > 0) ? n : 0),
                true);
    k->state = KERMIT_SENDING_DATA;
}

static void handle_sending_init(Kermit *k, const KermitPacket *p)
{
    char text[KERMIT_ERROR_TEXT_MAX + 1];

    if (!is_our_ack(k, p, false))
    {
        return;
    }
    apply_remote_parameters(k, p->data, p->length);
    k->check_type_negotiated = true;
    k->file_size = 0u;
    if (!k->cb.open_read(k->cb.context, k->file_name, &k->file_size))
    {
        (void)snprintf(text, sizeof text, "Cannot open file: %.62s", k->file_name);
        send_error(k, text);
        k->state = KERMIT_FAILED;
        k->timer_armed = false;
        return;
    }
    if (k->cb.file_starting != NULL)
    {
        k->cb.file_starting(k->cb.context, k->file_name);
    }
    k->sequence = next_sequence(k->sequence);
    /* Path.GetFileName, then Encoding.ASCII.GetBytes: bytes above 127 become '?'. */
    const char *base = base_name(k->file_name);
    uint8_t name[KERMIT_NAME_MAX];
    const size_t name_len = strlen(base);
    for (size_t i = 0u; i < name_len; i++)
    {
        name[i] = ((uint8_t)base[i] > 127u) ? (uint8_t)'?' : (uint8_t)base[i];
    }
    const int n = kermit_encode(name, name_len, k->encode_buffer,
                                (size_t)k->max_send_data_length, k->ctl_prefix, k->ebq_prefix,
                                k->use_8bit_quoting, NULL);
    send_packet(k, k->sequence, KERMIT_TYPE_FILE_HEADER, k->encode_buffer,
                (size_t)((n > 0) ? n : 0), true);
    k->state = KERMIT_SENDING_FILE_HEADER;
}

/* SendingFileHeader and SendingData: the ACK sends the next D (or Z at the end). */
static void handle_sending_next(Kermit *k, const KermitPacket *p)
{
    if (!is_our_ack(k, p, true))
    {
        return;
    }
    k->sequence = next_sequence(k->sequence);
    send_next_data(k);
}

static void handle_sending_eof(Kermit *k, const KermitPacket *p)
{
    if (!is_our_ack(k, p, true))
    {
        return;
    }
    close_file(k);
    if (k->cb.file_completed != NULL)
    {
        k->cb.file_completed(k->cb.context, k->file_name);
    }
    k->sequence = next_sequence(k->sequence);
    send_packet(k, k->sequence, KERMIT_TYPE_BREAK, NULL, 0u, true);
    k->state = KERMIT_SENDING_BREAK;
}

static void handle_sending_break(Kermit *k, const KermitPacket *p)
{
    if (!is_our_ack(k, p, true))
    {
        return;
    }
    complete(k);
}

/* ------------------------------------------------------------------------------------------ */
/* Receiver and server                                                                         */
/* ------------------------------------------------------------------------------------------ */

static void send_ack(Kermit *k, uint8_t seq, const uint8_t *data, size_t length)
{
    send_packet(k, seq, KERMIT_TYPE_ACK, data, length, true);
}

/* The ACK of an S packet carries our Send-Init parameters. */
static void send_init_ack(Kermit *k, uint8_t seq)
{
    uint8_t params[KERMIT_PARAMS_LENGTH];

    (void)kermit_params_encode(&k->local_params, params);
    send_ack(k, seq, params, sizeof params);
}

/* Sequence number test of the receiver, for every packet after the S. Kermit Protocol Manual
 * (Frank da Cruz, 6th ed.), the sections on sequence numbers and on retransmission: a packet
 * with the number before the one expected is a repeat, sent again because our ACK was lost; it
 * is ACKed again and its contents are NOT used a second time. Any other wrong number gets a NAK
 * for the packet expected. The repeat of the S itself is answered with the same Send-Init ACK,
 * same parameters, since the sender is still waiting for that ACK.
 * Returns true when p is the packet expected and should be handled. */
static bool receiver_sequence_ok(Kermit *k, const KermitPacket *p)
{
    if (p->sequence == k->sequence)
    {
        return true;
    }
    if (p->sequence == ((k->sequence + KERMIT_SEQUENCE_MODULO - 1u) % KERMIT_SEQUENCE_MODULO))
    {
        if (p->type == KERMIT_TYPE_SEND_INIT)
        {
            send_init_ack(k, p->sequence);
        }
        else
        {
            send_ack(k, p->sequence, NULL, 0u);
        }
        return false;
    }
    send_packet(k, k->sequence, KERMIT_TYPE_NAK, NULL, 0u, false);
    return false;
}

static void handle_receiving_init(Kermit *k, const KermitPacket *p)
{
    if (p->type != KERMIT_TYPE_SEND_INIT)
    {
        return;
    }
    apply_remote_parameters(k, p->data, p->length);
    send_init_ack(k, p->sequence);
    k->check_type_negotiated = true;
    k->sequence = next_sequence(p->sequence);
    k->state = KERMIT_RECEIVING_FILE_HEADER;
}

static void handle_receiving_file_header(Kermit *k, const KermitPacket *p)
{
    char text[KERMIT_ERROR_TEXT_MAX + 1];

    if (!receiver_sequence_ok(k, p))
    {
        return;
    }
    if (p->type == KERMIT_TYPE_BREAK)
    {
        send_ack(k, p->sequence, NULL, 0u);
        complete(k);
        return;
    }
    if (p->type != KERMIT_TYPE_FILE_HEADER)
    {
        return;
    }
    const int n = kermit_decode(p->data, p->length, k->decode_buffer, sizeof k->decode_buffer,
                                k->ctl_prefix, k->ebq_prefix, k->use_8bit_quoting);
    copy_ascii_name(k->file_name, k->decode_buffer, (size_t)((n > 0) ? n : 0));
    if (!k->cb.open_write(k->cb.context, k->file_name))
    {
        (void)snprintf(text, sizeof text, "Cannot create file: %.60s", k->file_name);
        send_error(k, text);
        k->state = KERMIT_FAILED;
        k->timer_armed = false;
        return;
    }
    if (k->cb.file_starting != NULL)
    {
        k->cb.file_starting(k->cb.context, k->file_name);
    }
    send_ack(k, p->sequence, NULL, 0u);
    k->sequence = next_sequence(p->sequence);
    k->state = KERMIT_RECEIVING_DATA;
}

/* KermitEngine.cs HandleReceivingData. The sequence number is tested first, so a D sent again
 * after a lost ACK is ACKed again and not written twice (receiver_sequence_ok). */
static void handle_receiving_data(Kermit *k, const KermitPacket *p)
{
    if (!receiver_sequence_ok(k, p))
    {
        return;
    }
    if (p->type == KERMIT_TYPE_EOF)
    {
        close_file(k);
        if (k->cb.file_completed != NULL)
        {
            k->cb.file_completed(k->cb.context, k->file_name);
        }
        send_ack(k, p->sequence, NULL, 0u);
        k->sequence = next_sequence(p->sequence);
        k->state = KERMIT_RECEIVING_FILE_HEADER;
        return;
    }
    if (p->type != KERMIT_TYPE_DATA)
    {
        return;
    }
    const int n = kermit_decode(p->data, p->length, k->decode_buffer, sizeof k->decode_buffer,
                                k->ctl_prefix, k->ebq_prefix, k->use_8bit_quoting);
    if (n > 0)
    {
        k->cb.write(k->cb.context, k->decode_buffer, (size_t)n);
        k->stats.file_bytes += (uint32_t)n; /* KermitFileTransfer.cs WriteFile */
    }
    send_ack(k, p->sequence, NULL, 0u);
    k->sequence = next_sequence(p->sequence);
}

static void handle_serving(Kermit *k, const KermitPacket *p)
{
    if (p->type == KERMIT_TYPE_SEND_INIT)
    {
        handle_receiving_init(k, p);
        return;
    }
    if (p->type == KERMIT_TYPE_GENERIC)
    {
        /* G F (Finish) and G L (Bye) end the server. */
        if ((p->length > 0u) && ((p->data[0] == 'F') || (p->data[0] == 'L')))
        {
            send_ack(k, p->sequence, NULL, 0u);
            complete(k);
            return;
        }
        send_error(k, "Unknown server command");
        return;
    }
    send_packet(k, p->sequence, KERMIT_TYPE_NAK, NULL, 0u, false);
}

/* KermitEngine.cs ProcessPacket. */
static void process_packet(Kermit *k, const KermitPacket *p)
{
    if (p->type == KERMIT_TYPE_ERROR)
    {
        /* The text is taken as it came, not unquoted, as in the C#. It is kept in the engine,
         * not on the stack (the board's core 0 has an 8 KB stack). */
        copy_ascii_name(k->error_text, p->data, p->length);
        fail(k, (p->length > 0u) ? k->error_text : "Remote error");
        return;
    }
    switch (k->state)
    {
    case KERMIT_SENDING_INIT:
        handle_sending_init(k, p);
        break;
    case KERMIT_SENDING_FILE_HEADER:
        /* fall through */
    case KERMIT_SENDING_DATA:
        handle_sending_next(k, p);
        break;
    case KERMIT_SENDING_EOF:
        handle_sending_eof(k, p);
        break;
    case KERMIT_SENDING_BREAK:
        handle_sending_break(k, p);
        break;
    case KERMIT_RECEIVING_INIT:
        handle_receiving_init(k, p);
        break;
    case KERMIT_RECEIVING_FILE_HEADER:
        handle_receiving_file_header(k, p);
        break;
    case KERMIT_RECEIVING_DATA:
        handle_receiving_data(k, p);
        break;
    case KERMIT_SERVING:
        handle_serving(k, p);
        break;
    default:
        break;
    }
}

/* ------------------------------------------------------------------------------------------ */
/* Public engine                                                                               */
/* ------------------------------------------------------------------------------------------ */

int kermit_init(Kermit *k, const KermitOptions *options, const KermitCallbacks *callbacks)
{
    if ((k == NULL) || (callbacks == NULL) || (callbacks->send == NULL))
    {
        return -1;
    }
    memset(k, 0, sizeof *k);
    if (options != NULL)
    {
        k->options = *options;
    }
    else
    {
        kermit_options_default(&k->options);
    }
    k->cb = *callbacks;
    kermit_params_from_options(&k->local_params, &k->options);
    kermit_params_default(&k->remote_params);
    k->ctl_prefix = k->options.control_quote;
    k->ebq_prefix = k->options.eighth_bit_quote;
    k->use_8bit_quoting = kermit_options_use_8bit(&k->options);
    k->remote_eol = k->options.end_of_line;
    k->max_send_data_length = KERMIT_DEFAULT_PACKET_SIZE - 3;
    k->negotiated_check_type = 1;
    k->state = KERMIT_IDLE;
    /* KermitFileTransfer.cs shows the check type asked for, not the agreed one. */
    k->stats.block_check_type = k->options.block_check_type;
    k->stats.max_send_data_length = k->max_send_data_length;
    return 0;
}

void kermit_reset(Kermit *k)
{
    if (k == NULL)
    {
        return;
    }
    /* KermitEngine.Reset clears only these; the agreed prefixes and EOL stay, as there. */
    k->state = KERMIT_IDLE;
    k->sequence = 0u;
    k->retry_count = 0;
    k->receive_length = 0u;
    k->file_read_offset = 0;
    k->file_read_length = 0;
    k->file_offset = 0u;
    k->file_name[0] = '\0';
    k->negotiated_check_type = 1;
    k->check_type_negotiated = false;
    k->timer_armed = false;
    memset(&k->stats, 0, sizeof k->stats);
    /* KermitFileTransfer.cs shows the check type asked for, not the agreed one. */
    k->stats.block_check_type = k->options.block_check_type;
}

/* What BeginSend, BeginReceive and BeginServe share. KermitTransferStatistics starts its clock
 * when the engine is made (KermitFileTransfer.cs CreateEngine), so the clock starts here. */
static int begin(Kermit *k, KermitState state, uint32_t now_ms)
{
    if ((k == NULL) || (k->state != KERMIT_IDLE))
    {
        return -1;
    }
    k->now_ms = now_ms;
    k->start_ms = now_ms;
    k->sequence = 0u;
    k->retry_count = 0;
    k->last_sent_length = 0u; /* nothing of a transfer before is sent again (retry_or_fail) */
    kermit_params_from_options(&k->local_params, &k->options);
    k->state = state;
    return 0;
}

int kermit_begin_send(Kermit *k, const char *name, uint32_t now_ms)
{
    uint8_t params[KERMIT_PARAMS_LENGTH];

    if ((name == NULL) || (k == NULL) || (k->cb.open_read == NULL) || (k->cb.read == NULL) ||
        (strlen(name) >= KERMIT_NAME_MAX))
    {
        return -1;
    }
    if (begin(k, KERMIT_SENDING_INIT, now_ms) != 0)
    {
        return -1;
    }
    memcpy(k->file_name, name, strlen(name) + 1u);
    k->file_read_offset = 0;
    k->file_read_length = 0;
    k->file_offset = 0u;
    (void)kermit_params_encode(&k->local_params, params);
    send_packet(k, k->sequence, KERMIT_TYPE_SEND_INIT, params, sizeof params, true);
    return 0;
}

int kermit_begin_receive(Kermit *k, uint32_t now_ms)
{
    if ((k == NULL) || (k->cb.open_write == NULL) || (k->cb.write == NULL))
    {
        return -1;
    }
    if (begin(k, KERMIT_RECEIVING_INIT, now_ms) != 0)
    {
        return -1;
    }
    restart_timer(k); /* the wait for S has a timeout too (retry_or_fail NAKs it) */
    return 0;
}

int kermit_begin_serve(Kermit *k, uint32_t now_ms)
{
    if ((k == NULL) || (k->cb.open_write == NULL) || (k->cb.write == NULL))
    {
        return -1;
    }
    if (begin(k, KERMIT_SERVING, now_ms) != 0)
    {
        return -1;
    }
    restart_timer(k); /* the idle wait NAKs packet 0 at each timeout (retry_or_fail) */
    return 0;
}

bool kermit_is_done(const Kermit *k)
{
    return (k != NULL) && ((k->state == KERMIT_COMPLETED) || (k->state == KERMIT_FAILED));
}

void kermit_cancel(Kermit *k)
{
    if ((k == NULL) || (k->state == KERMIT_IDLE) || kermit_is_done(k))
    {
        return;
    }
    send_error(k, "Transfer cancelled");
    close_file(k);
    k->state = KERMIT_FAILED;
    k->timer_armed = false;
}

void kermit_notify_timeout(Kermit *k)
{
    if ((k == NULL) || (k->state == KERMIT_IDLE) || kermit_is_done(k))
    {
        return;
    }
    retry_or_fail(k);
}

/* The packets now in the buffer (the loop of KermitEngine.ProcessReceivedData). Returns false
 * when the transfer ended. */
static bool process_buffer(Kermit *k)
{
    KermitPacket packet;

    while (extract_packet(k, &packet))
    {
        if (!packet.check_valid)
        {
            send_packet(k, k->sequence, KERMIT_TYPE_NAK, NULL, 0u, false);
            k->retry_count++;
            if (k->retry_count > k->options.max_retries)
            {
                fail(k, "Too many checksum errors");
                return false;
            }
            continue;
        }
        /* Only a whole packet with a good check is counted: one piece from the line may hold
         * part of a packet, or several. */
        k->stats.packets_received++;
        k->retry_count = 0;
        process_packet(k, &packet);
        if (kermit_is_done(k))
        {
            return false;
        }
    }
    return true;
}

void kermit_feed(Kermit *k, const uint8_t *bytes, size_t length, uint32_t now_ms)
{
    size_t done = 0u;

    if ((k == NULL) || ((bytes == NULL) && (length > 0u)))
    {
        return;
    }
    k->now_ms = now_ms;
    /* KermitFileTransfer.cs ProcessIncomingData: timer restarted and the piece counted before
     * the engine sees it, also when no transfer runs. */
    restart_timer(k);
    k->stats.chars_received += (uint32_t)length;
    /* The C# copies what fits in its 1024-byte buffer and drops the rest of a bigger piece.
     * Here a big piece is taken in parts with the packets taken out between, so a long burst
     * from the line loses nothing; for pieces that fit, the two are the same. */
    while (done < length)
    {
        const size_t room = sizeof k->receive_buffer - k->receive_length;
        const size_t n = ((length - done) < room) ? (length - done) : room;
        if (n == 0u)
        {
            break;
        }
        memcpy(&k->receive_buffer[k->receive_length], &bytes[done], n);
        k->receive_length += n;
        done += n;
        if (!process_buffer(k))
        {
            break;
        }
    }
    report_progress(k);
}

void kermit_poll(Kermit *k, uint32_t now_ms)
{
    if (k == NULL)
    {
        return;
    }
    k->now_ms = now_ms;
    if (!k->timer_armed || ((int32_t)(now_ms - k->deadline_ms) < 0))
    {
        return;
    }
    /* KermitFileTransfer.cs OnTimeoutFired: a one-shot timer, counted only while a transfer
     * runs; a packet sent again starts it once more. */
    k->timer_armed = false;
    if ((k->state == KERMIT_IDLE) || kermit_is_done(k))
    {
        return;
    }
    k->stats.timeouts++;
    kermit_notify_timeout(k);
    report_progress(k);
}

KermitState kermit_state(const Kermit *k)
{
    return (k != NULL) ? k->state : KERMIT_IDLE;
}

const char *kermit_state_name(KermitState state)
{
    switch (state)
    {
    case KERMIT_IDLE:
        return "Idle";
    case KERMIT_SENDING_INIT:
        return "SendingInit";
    case KERMIT_SENDING_FILE_HEADER:
        return "SendingFileHeader";
    case KERMIT_SENDING_DATA:
        return "SendingData";
    case KERMIT_SENDING_EOF:
        return "SendingEof";
    case KERMIT_SENDING_BREAK:
        return "SendingBreak";
    case KERMIT_RECEIVING_INIT:
        return "ReceivingInit";
    case KERMIT_RECEIVING_FILE_HEADER:
        return "ReceivingFileHeader";
    case KERMIT_RECEIVING_DATA:
        return "ReceivingData";
    case KERMIT_SERVING:
        return "Serving";
    case KERMIT_COMPLETED:
        return "Completed";
    case KERMIT_FAILED:
        return "Failed";
    default:
        return "Unknown";
    }
}

const KermitStats *kermit_stats(const Kermit *k)
{
    return (k != NULL) ? &k->stats : NULL;
}

uint32_t kermit_effective_baud(const KermitStats *stats)
{
    if ((stats == NULL) || (stats->elapsed_ms < 1u))
    {
        return 0u;
    }
    /* bytes * 10 / seconds, in 64 bits so a big file does not overflow. */
    return (uint32_t)(((uint64_t)stats->file_bytes * 10000u) / stats->elapsed_ms);
}

/* ------------------------------------------------------------------------------------------ */
/* Auto-detect (TerminalSession.cs ScanForKermitSendInit)                                      */
/* ------------------------------------------------------------------------------------------ */

void kermit_scan_reset(KermitScan *scan)
{
    if (scan != NULL)
    {
        scan->length = 0u;
    }
}

/* One byte at a time, so a packet split over several pieces is found: the part of a packet seen
 * so far is kept in scan->packet. A SOH always starts a new packet; it cannot be inside a good
 * one, as control bytes in a packet are quoted. */
bool kermit_scan_send_init(KermitScan *scan, const uint8_t *data, size_t length)
{
    if ((scan == NULL) || (data == NULL))
    {
        return false;
    }
    for (size_t i = 0u; i < length; i++)
    {
        const uint8_t b = data[i];
        if (b == KERMIT_SOH)
        {
            scan->packet[0] = b;
            scan->length = 1u;
            continue;
        }
        if (scan->length == 0u)
        {
            continue; /* text between packets */
        }
        scan->packet[scan->length] = b;
        scan->length++;
        const int len_field = (int)scan->packet[1] - KERMIT_SP;
        /* LEN must cover at least SEQ + TYPE + CHECK and fit a short packet. */
        if ((len_field < 3) || (len_field > KERMIT_MAX_SHORT_LENGTH))
        {
            scan->length = 0u;
            continue;
        }
        if ((scan->length == 4u) && (scan->packet[3] != KERMIT_TYPE_SEND_INIT))
        {
            scan->length = 0u;
            continue;
        }
        if (scan->length < (2u + (size_t)len_field))
        {
            continue;
        }
        /* Whole packet: type 1 check over LEN through the last data byte. */
        const int want = kermit_check1(&scan->packet[1], (size_t)len_field);
        const int got = (int)scan->packet[1u + (size_t)len_field] - KERMIT_SP;
        scan->length = 0u;
        if (want == got)
        {
            return true;
        }
    }
    return false;
}
