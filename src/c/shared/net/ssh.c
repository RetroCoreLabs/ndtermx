/*
 * ssh.c - an SSH connection as a byte line, with libssh2 (src/c/external/libssh2, release 1.11.1).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * libssh2 does not touch the socket itself: its send and receive callbacks
 * (libssh2_session_callback_set2, LIBSSH2_CALLBACK_SEND and _RECV, libssh2.h) go through the TCP
 * line of tcp_posix.c or tcp_win.c, so this file has no code of its own for any system. The
 * session is non-blocking (libssh2_session_set_blocking 0); a call that gives
 * LIBSSH2_ERROR_EAGAIN is called again after rt_line_wait, until the time of the connect is used.
 *
 * Steps, in the order of RFC 4253 and RFC 4252:
 *   1. TCP, then the SSH handshake.
 *   2. The host key against known_hosts of OpenSSH (~/.ssh/known_hosts, %USERPROFILE% on
 *      Windows): the same file the ssh program uses, so a host known to one is known to the
 *      other. A key that differs from the file is refused. An unknown host is asked about
 *      (RT_CONN_ASK_HOSTKEY, with the SHA256 fingerprint as ssh shows it) and kept on "yes".
 *   3. Log in: the ssh-agent, then the key files ~/.ssh/id_ed25519, id_ecdsa and id_rsa without
 *      a pass phrase, then a password (RT_CONN_ASK_PASSWORD) by "password" or
 *      "keyboard-interactive", as the server lists them (libssh2_userauth_list).
 *   4. A session channel with a pseudo terminal of the terminal type and window size, and a
 *      shell (RFC 4254, 6.2 and 6.5).
 */
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libssh2.h>

#include "conn_internal.h"

#define STEP_MS    10   /* wait between two tries of a call that gave EAGAIN */
#define WRITE_MS   5000 /* longest wait for the host to take bytes, as RT_FD_WRITE_WAIT_MS */
#define TIMEOUT_MS 10000
#define PATH_MAX_B 512u
#define ANSWER_MAX 256u
#define USER_MAX   (RT_CONN_USER_MAX + 1u)

typedef struct
{
    RtLine tcp;
    LIBSSH2_SESSION *session;
    LIBSSH2_CHANNEL *channel;
    int budget_ms;             /* time left of the connect */
    char password[ANSWER_MAX]; /* for keyboard-interactive; wiped after the login */
} SshLine;

/* ---------------------------------------------------------------- the TCP line under it */

/* libssh2 asks for bytes: those of the TCP line. 0 there means "nothing now", which libssh2
   knows as -EAGAIN; a closed line is 0 to libssh2, as recv gives it. */
static LIBSSH2_RECV_FUNC(on_recv)
{
    SshLine *ssh = *abstract;
    const int got = ssh->tcp.ops->read(ssh->tcp.line, buffer, length);

    (void)socket;
    (void)flags;
    if (got > 0)
    {
        return got;
    }
    if (got == 0)
    {
        return -EAGAIN;
    }
    return (got == RT_CONN_E_CLOSED) ? 0 : -EIO;
}

static LIBSSH2_SEND_FUNC(on_send)
{
    SshLine *ssh = *abstract;

    (void)socket;
    (void)flags;
    /* The TCP line waits until all bytes are taken (or gives up after RT_FD_WRITE_WAIT_MS). */
    return (ssh->tcp.ops->write(ssh->tcp.line, buffer, length) == 0) ? (ssize_t)length : -EIO;
}

/* true when a call gave EAGAIN and there is time left to try it again, after a wait. */
static bool again(SshLine *ssh, int rc)
{
    if ((rc != LIBSSH2_ERROR_EAGAIN) || (ssh->budget_ms <= 0))
    {
        return false;
    }
    rt_line_wait(&ssh->tcp, STEP_MS);
    ssh->budget_ms -= STEP_MS;
    return true;
}

/* "what: the text libssh2 gives for its last error". */
static void ssh_error(SshLine *ssh, char *error, size_t cap, const char *what)
{
    char *text = NULL;

    (void)libssh2_session_last_error(ssh->session, &text, NULL, 0);
    (void)snprintf(error, cap, "%s: %s", what,
                   (ssh->budget_ms <= 0) ? "no answer in time"
                                         : (((text != NULL) && (text[0] != '\0')) ? text : "?"));
}

/* ---------------------------------------------------------------- the host key */

/* Base64 without the = at the end, as ssh prints a SHA256 fingerprint. */
static void base64(const unsigned char *data, size_t length, char *out, size_t cap)
{
    static const char k_digits[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t used = 0u;

    for (size_t i = 0u; (i < length) && ((used + 5u) < cap); i += 3u)
    {
        const uint32_t b0 = data[i];
        const uint32_t b1 = ((i + 1u) < length) ? data[i + 1u] : 0u;
        const uint32_t b2 = ((i + 2u) < length) ? data[i + 2u] : 0u;
        const uint32_t all = (b0 << 16u) | (b1 << 8u) | b2;

        out[used++] = k_digits[(all >> 18u) & 0x3Fu];
        out[used++] = k_digits[(all >> 12u) & 0x3Fu];
        if ((i + 1u) < length)
        {
            out[used++] = k_digits[(all >> 6u) & 0x3Fu];
        }
        if ((i + 2u) < length)
        {
            out[used++] = k_digits[all & 0x3Fu];
        }
    }
    out[used] = '\0';
}

/* A file in the .ssh folder of the user; false when there is no home. */
static bool ssh_file(const char *name, char *path, size_t cap)
{
#ifdef _WIN32
    const char *home = getenv("USERPROFILE");
#else
    const char *home = getenv("HOME");
#endif
    if ((home == NULL) || (home[0] == '\0'))
    {
        return false;
    }
    const int length = snprintf(path, cap, "%s/.ssh/%s", home, name);

    return (length > 0) && ((size_t)length < cap);
}

/* The key type of known_hosts for a host key type of the session. */
static int known_type(int type)
{
    switch (type)
    {
    case LIBSSH2_HOSTKEY_TYPE_RSA:
        return LIBSSH2_KNOWNHOST_KEY_SSHRSA;
    case LIBSSH2_HOSTKEY_TYPE_ECDSA_256:
        return LIBSSH2_KNOWNHOST_KEY_ECDSA_256;
    case LIBSSH2_HOSTKEY_TYPE_ECDSA_384:
        return LIBSSH2_KNOWNHOST_KEY_ECDSA_384;
    case LIBSSH2_HOSTKEY_TYPE_ECDSA_521:
        return LIBSSH2_KNOWNHOST_KEY_ECDSA_521;
    case LIBSSH2_HOSTKEY_TYPE_ED25519:
        return LIBSSH2_KNOWNHOST_KEY_ED25519;
    default:
        return LIBSSH2_KNOWNHOST_KEY_UNKNOWN;
    }
}

/* Ask the user about a host that known_hosts does not have; keep its key on "yes". */
static int trust_new_host(SshLine *ssh, LIBSSH2_KNOWNHOSTS *known, const RtConnAddress *address,
                          const RtConnOptions *options, const char *key, size_t key_length,
                          int type, const char *file, char *error, size_t cap)
{
    const unsigned char *hash =
        (const unsigned char *)libssh2_hostkey_hash(ssh->session, LIBSSH2_HOSTKEY_HASH_SHA256);
    char fingerprint[64] = "?";
    char text[RT_CONN_TEXT_MAX + 128u];
    char answer[ANSWER_MAX] = "";
    char name[RT_CONN_HOST_MAX + 16u];

    if (hash != NULL)
    {
        base64(hash, 32u, fingerprint, sizeof fingerprint); /* SHA256: 32 bytes */
    }
    (void)snprintf(text, sizeof text,
                   "The host %.120s is not known. Its key is SHA256:%s. Trust it and keep it?",
                   address->host, fingerprint);
    if ((options->ask == NULL) ||
        (options->ask(options->ask_ctx, RT_CONN_ASK_HOSTKEY, text, answer, sizeof answer) != 0) ||
        (strcmp(answer, "yes") != 0))
    {
        (void)snprintf(error, cap,
                       "the host key of %s is not known and was not trusted (SHA256:%s)",
                       address->host, fingerprint);
        return RT_CONN_E_IO;
    }
    /* OpenSSH writes a host on another port than 22 as [host]:port (sshd(8), SSH_KNOWN_HOSTS
       FILE FORMAT); libssh2_knownhost_checkp looks it up the same way. */
    if (address->port == 22)
    {
        (void)snprintf(name, sizeof name, "%s", address->host);
    }
    else
    {
        (void)snprintf(name, sizeof name, "[%s]:%d", address->host, address->port);
    }
    if ((libssh2_knownhost_addc(known, name, NULL, key, key_length, NULL, 0,
                                LIBSSH2_KNOWNHOST_TYPE_PLAIN | LIBSSH2_KNOWNHOST_KEYENC_RAW |
                                    known_type(type),
                                NULL) != 0) ||
        (libssh2_knownhost_writefile(known, file, LIBSSH2_KNOWNHOST_FILE_OPENSSH) != 0))
    {
        /* The connection goes on: the user said yes; it is asked again next time. */
        (void)snprintf(error, cap, "the host key could not be kept in %s", file);
    }
    return 0;
}

static int check_host(SshLine *ssh, const RtConnAddress *address, const RtConnOptions *options,
                      char *error, size_t cap)
{
    size_t key_length = 0u;
    int type = 0;
    char file[PATH_MAX_B];
    const char *key = libssh2_session_hostkey(ssh->session, &key_length, &type);
    LIBSSH2_KNOWNHOSTS *known = libssh2_knownhost_init(ssh->session);
    int result = 0;

    if ((key == NULL) || (known == NULL) || !ssh_file("known_hosts", file, sizeof file))
    {
        libssh2_knownhost_free(known);
        (void)snprintf(error, cap, "the host key can not be checked (no key, or no home folder)");
        return RT_CONN_E_IO;
    }
    (void)libssh2_knownhost_readfile(known, file, LIBSSH2_KNOWNHOST_FILE_OPENSSH); /* may be new */
    switch (libssh2_knownhost_checkp(known, address->host, address->port, key, key_length,
                                     LIBSSH2_KNOWNHOST_TYPE_PLAIN | LIBSSH2_KNOWNHOST_KEYENC_RAW,
                                     NULL))
    {
    case LIBSSH2_KNOWNHOST_CHECK_MATCH:
        break;
    case LIBSSH2_KNOWNHOST_CHECK_NOTFOUND:
        result =
            trust_new_host(ssh, known, address, options, key, key_length, type, file, error, cap);
        break;
    case LIBSSH2_KNOWNHOST_CHECK_MISMATCH:
        (void)snprintf(error, cap,
                       "THE HOST KEY OF %s HAS CHANGED since it was kept in %s - not connected",
                       address->host, file);
        result = RT_CONN_E_IO;
        break;
    default:
        (void)snprintf(error, cap, "the host key of %s could not be checked", address->host);
        result = RT_CONN_E_IO;
        break;
    }
    libssh2_knownhost_free(known);
    return result;
}

/* ---------------------------------------------------------------- the login */

static bool by_agent(SshLine *ssh, const char *user)
{
    LIBSSH2_AGENT *agent = libssh2_agent_init(ssh->session);
    struct libssh2_agent_publickey *identity = NULL;
    bool in = false;

    if ((agent == NULL) || (libssh2_agent_connect(agent) != 0) ||
        (libssh2_agent_list_identities(agent) != 0))
    {
        libssh2_agent_free(agent);
        return false;
    }
    while (!in && (libssh2_agent_get_identity(agent, &identity, identity) == 0))
    {
        int rc = 0;

        do
        {
            rc = libssh2_agent_userauth(agent, user, identity);
        } while (again(ssh, rc));
        in = (rc == 0);
    }
    (void)libssh2_agent_disconnect(agent);
    libssh2_agent_free(agent);
    return in;
}

static bool by_key_files(SshLine *ssh, const char *user)
{
    static const char *const k_keys[] = {"id_ed25519", "id_ecdsa", "id_rsa"};
    char path[PATH_MAX_B];

    for (size_t i = 0u; i < (sizeof k_keys / sizeof k_keys[0]); i++)
    {
        FILE *file = ssh_file(k_keys[i], path, sizeof path) ? fopen(path, "r") : NULL;
        int rc = 0;

        if (file == NULL)
        {
            continue;
        }
        (void)fclose(file); /* only to know that it is there */
        do
        {
            rc = libssh2_userauth_publickey_fromfile_ex(ssh->session, user,
                                                        (unsigned int)strlen(user), NULL, path, "");
        } while (again(ssh, rc));
        if (rc == 0)
        {
            return true;
        }
    }
    return false;
}

/* keyboard-interactive: the password for every prompt the server sends. The answer is
   allocated with malloc, which libssh2 frees (libssh2.h, above
   libssh2_userauth_keyboard_interactive_ex: "client must allocate and fill"). */
static LIBSSH2_USERAUTH_KBDINT_RESPONSE_FUNC(on_prompts)
{
    const SshLine *ssh = *abstract;
    const size_t length = strlen(ssh->password);

    (void)name;
    (void)name_len;
    (void)instruction;
    (void)instruction_len;
    (void)prompts;
    for (int i = 0; i < num_prompts; i++)
    {
        responses[i].text = malloc(length + 1u);
        responses[i].length = (responses[i].text != NULL) ? (unsigned int)length : 0u;
        if (responses[i].text != NULL)
        {
            memcpy(responses[i].text, ssh->password, length + 1u);
        }
    }
}

static bool by_password(SshLine *ssh, const char *user, const RtConnAddress *address,
                        const RtConnOptions *options, const char *methods)
{
    char text[RT_CONN_TEXT_MAX + 32u];
    int rc = 0;

    (void)snprintf(text, sizeof text, "Password for %.60s@%.100s", user, address->host);
    if ((options->ask == NULL) || (options->ask(options->ask_ctx, RT_CONN_ASK_PASSWORD, text,
                                                ssh->password, sizeof ssh->password) != 0))
    {
        return false;
    }
    if (strstr(methods, "password") != NULL)
    {
        do
        {
            rc = libssh2_userauth_password_ex(ssh->session, user, (unsigned int)strlen(user),
                                              ssh->password, (unsigned int)strlen(ssh->password),
                                              NULL);
        } while (again(ssh, rc));
    }
    if (((rc != 0) || (strstr(methods, "password") == NULL)) &&
        (strstr(methods, "keyboard-interactive") != NULL))
    {
        do
        {
            rc = libssh2_userauth_keyboard_interactive_ex(ssh->session, user,
                                                          (unsigned int)strlen(user), on_prompts);
        } while (again(ssh, rc));
    }
    return rc == 0;
}

static int log_in(SshLine *ssh, const RtConnAddress *address, const RtConnOptions *options,
                  char *error, size_t cap)
{
    char user[USER_MAX];
    const char *methods = NULL;
#ifdef _WIN32
    const char *own = getenv("USERNAME");
#else
    const char *own = getenv("USER");
#endif

    (void)snprintf(user, sizeof user, "%s",
                   (address->user[0] != '\0') ? address->user : ((own != NULL) ? own : ""));
    do
    {
        methods = libssh2_userauth_list(ssh->session, user, (unsigned int)strlen(user));
    } while ((methods == NULL) && again(ssh, libssh2_session_last_errno(ssh->session)));
    if ((methods == NULL) && libssh2_userauth_authenticated(ssh->session))
    {
        return 0; /* the server let the user in with "none" */
    }
    methods = (methods != NULL) ? methods : "";
    const bool keys = (strstr(methods, "publickey") != NULL);
    const bool in = (keys && by_agent(ssh, user)) || (keys && by_key_files(ssh, user)) ||
                    by_password(ssh, user, address, options, methods);

    memset(ssh->password, 0, sizeof ssh->password); /* not kept in memory after the login */
    if (!in)
    {
        ssh_error(ssh, error, cap, "login failed");
        return RT_CONN_E_IO;
    }
    return 0;
}

/* ---------------------------------------------------------------- the shell */

static int open_shell(SshLine *ssh, const RtConnOptions *options, char *error, size_t cap)
{
    const char *term = (options->terminal_type != NULL) ? options->terminal_type : "vt100";
    int rc = 0;

    do
    {
        ssh->channel = libssh2_channel_open_session(ssh->session);
    } while ((ssh->channel == NULL) && again(ssh, libssh2_session_last_errno(ssh->session)));
    if (ssh->channel == NULL)
    {
        ssh_error(ssh, error, cap, "no session channel");
        return RT_CONN_E_IO;
    }
    do
    {
        rc = libssh2_channel_request_pty_ex(ssh->channel, term, (unsigned int)strlen(term), NULL, 0,
                                            (options->cols > 0) ? options->cols : 80,
                                            (options->rows > 0) ? options->rows : 24, 0, 0);
    } while (again(ssh, rc));
    if (rc == 0)
    {
        do
        {
            rc = libssh2_channel_shell(ssh->channel);
        } while (again(ssh, rc));
    }
    if (rc != 0)
    {
        ssh_error(ssh, error, cap, "no shell");
        return RT_CONN_E_IO;
    }
    return 0;
}

/* ---------------------------------------------------------------- the line */

static int ssh_read(void *line, uint8_t *data, size_t cap)
{
    SshLine *ssh = line;
    const ssize_t got = libssh2_channel_read(ssh->channel, (char *)data, cap);

    if (got > 0)
    {
        return (int)got;
    }
    if ((got == 0) || (got == LIBSSH2_ERROR_EAGAIN))
    {
        return libssh2_channel_eof(ssh->channel) ? RT_CONN_E_CLOSED : 0;
    }
    return RT_CONN_E_IO;
}

static int ssh_write(void *line, const uint8_t *data, size_t length)
{
    SshLine *ssh = line;
    size_t done = 0u;

    ssh->budget_ms = WRITE_MS;
    while (done < length)
    {
        const ssize_t put =
            libssh2_channel_write(ssh->channel, (const char *)&data[done], length - done);

        if (put > 0)
        {
            done += (size_t)put;
        }
        else if (!again(ssh, (int)put))
        {
            return RT_CONN_E_IO;
        }
        else
        {
            /* the window of the channel is full: tried again after a wait */
        }
    }
    return 0;
}

/* RFC 4335 has a "break" request; libssh2 1.11.1 has no call for it. */
static int ssh_break(void *line)
{
    (void)line;
    return RT_CONN_E_UNSUPPORTED;
}

static int ssh_handle(const void *line)
{
    const SshLine *ssh = line;

    return ssh->tcp.ops->handle(ssh->tcp.line);
}

static int ssh_resize(void *line, int cols, int rows)
{
    SshLine *ssh = line;
    int rc = 0;

    ssh->budget_ms = WRITE_MS;
    do
    {
        rc = libssh2_channel_request_pty_size(ssh->channel, cols, rows);
    } while (again(ssh, rc));
    return (rc == 0) ? 0 : RT_CONN_E_IO;
}

static void ssh_close(void *line)
{
    SshLine *ssh = line;

    /* Non-blocking: these send their messages once and do not wait for the answers. */
    if (ssh->channel != NULL)
    {
        (void)libssh2_channel_close(ssh->channel);
        (void)libssh2_channel_free(ssh->channel);
    }
    if (ssh->session != NULL)
    {
        (void)libssh2_session_disconnect(ssh->session, "closed by the user");
        (void)libssh2_session_free(ssh->session);
    }
    ssh->tcp.ops->close(ssh->tcp.line);
    free(ssh);
}

static const RtLineOps k_ssh_ops = {ssh_read,   ssh_write, ssh_break,
                                    ssh_handle, ssh_close, ssh_resize};

/* Steps 1 to 4 on an open TCP line. */
static int start(SshLine *ssh, const RtConnAddress *address, const RtConnOptions *options,
                 char *error, size_t cap)
{
    int rc = 0;

    ssh->session = libssh2_session_init_ex(NULL, NULL, NULL, ssh);
    if (ssh->session == NULL)
    {
        (void)snprintf(error, cap, "out of memory");
        return RT_CONN_E_IO;
    }
    (void)libssh2_session_callback_set2(ssh->session, LIBSSH2_CALLBACK_RECV,
                                        (libssh2_cb_generic *)on_recv);
    (void)libssh2_session_callback_set2(ssh->session, LIBSSH2_CALLBACK_SEND,
                                        (libssh2_cb_generic *)on_send);
    libssh2_session_set_blocking(ssh->session, 0);
    do
    {
        rc = libssh2_session_handshake(ssh->session, 0); /* the socket is never used: callbacks */
    } while (again(ssh, rc));
    if (rc != 0)
    {
        ssh_error(ssh, error, cap, "SSH handshake failed");
        return RT_CONN_E_IO;
    }
    rc = check_host(ssh, address, options, error, cap);
    if (rc == 0)
    {
        rc = log_in(ssh, address, options, error, cap);
    }
    if (rc == 0)
    {
        rc = open_shell(ssh, options, error, cap);
    }
    return rc;
}

int rt_ssh_open(const RtConnAddress *address, const RtConnOptions *options, RtLine *line,
                char *error, size_t cap)
{
    static bool s_started = false;
    const int timeout = (options->timeout_ms > 0) ? options->timeout_ms : TIMEOUT_MS;

    /* libssh2_init once: it sets up the crypto library; never undone while the program runs. */
    if (!s_started && (libssh2_init(0) != 0))
    {
        (void)snprintf(error, cap, "libssh2 could not be started");
        return RT_CONN_E_IO;
    }
    s_started = true;
    SshLine *ssh = calloc(1u, sizeof *ssh);

    if (ssh == NULL)
    {
        (void)snprintf(error, cap, "out of memory");
        return RT_CONN_E_IO;
    }
    if (rt_tcp_open(address->host, address->port, timeout, &ssh->tcp, error, cap) != 0)
    {
        free(ssh);
        return RT_CONN_E_IO;
    }
    ssh->budget_ms = timeout;
    if (start(ssh, address, options, error, cap) != 0)
    {
        ssh_close(ssh);
        return RT_CONN_E_IO;
    }
    line->ops = &k_ssh_ops;
    line->line = ssh;
    return 0;
}
