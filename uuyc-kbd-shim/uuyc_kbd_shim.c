/*
 * uuyc_kbd_shim.c
 *
 * Clean, upgrade-safe LD_PRELOAD shim for NetEase UU Remote (uuyc-bin) on Linux
 * Wayland / Mutter hosts.
 *
 * Root cause fixed:
 *   When typing printable ASCII characters (0x20-0x7E) from mobile UU Remote's
 *   system keyboard (`text_input`), uuyc_server converts every codepoint (other
 *   than Tab/LF/CR) into an IBus Ctrl+Shift+U hex sequence via Mutter's
 *   org.gnome.Mutter.RemoteDesktop.Session.NotifyKeyboardKeycode:
 *
 *     LCtrl↓, LShift↓, U↓, U↑, LShift↑, LCtrl↑,
 *     <hex_hi>↓, <hex_hi>↑, <hex_lo>↓, <hex_lo>↑,
 *     Enter↓, Enter↑
 *
 *   In password fields (GDM lockscreen, sudo/polkit prompts, browsers) where
 *   IBus Unicode hex entry is disabled, Ctrl+Shift+U is ignored and the two hex
 *   digits + Enter are typed literally (producing "••" + auto-submit Enter).
 *
 * Solution:
 *   - Loaded into uuyc.service via systemd drop-in Environment=LD_PRELOAD=...
 *   - Because uuyc_service builds a fresh curated envp when execve()'ing
 *     uuyc_server, this shim intercepts execve() ONLY in uuyc_service for paths
 *     ending in "/uuyc_server" (async-signal-safe, zero heap allocation) to
 *     propagate LD_PRELOAD into uuyc_server.
 *   - ONLY in uuyc_server (/proc/self/comm == "uuyc_server"), intercepts
 *     g_dbus_connection_call_sync() for:
 *       interface = "org.gnome.Mutter.RemoteDesktop.Session"
 *       method    = "NotifyKeyboardKeycode"
 *       params    = "(ub)"  (raw Linux evdev keycode, pressed boolean)
 *   - Recognizes the exact 12-event 2-hex-digit burst for printable ASCII
 *     (0x20-0x7E) within a strict inter-event timing window (250 ms) and
 *     replaces it with a direct US-QWERTY evdev key tap ([LShift↓,] key↓, key↑
 *     [, LShift↑]).
 *   - On ANY mismatch, 3rd+ hex digit (e.g. CJK / non-ASCII Unicode), timeout,
 *     out-of-range codepoint, or interleaved non-keyboard session call, flushes
 *     all buffered original events losslessly in exact original order.
 *   - In all other processes, acts as a 100% transparent passthrough.
 */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <gio/gio.h>
#include <linux/input-event-codes.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define DEFAULT_SHIM_PATH "/usr/local/lib/uuyc-kbd-shim/libuuyc_kbd_shim.so"
#define DEFAULT_SHIM_NAME "libuuyc_kbd_shim.so"

#define MUTTER_RD_SESSION_IFACE "org.gnome.Mutter.RemoteDesktop.Session"
#define MUTTER_NOTIFY_KEYCODE   "NotifyKeyboardKeycode"

#define MAX_INTER_EVENT_NS (250ULL * 1000ULL * 1000ULL) /* 250 ms */
#define MAX_BUF_EVENTS     12

typedef enum {
    ROLE_PASSTHROUGH = 0,
    ROLE_UUYC_SERVICE = 1,
    ROLE_UUYC_SERVER = 2,
} ProcRole;

typedef int (*execve_fn)(const char *, char *const[], char *const[]);
typedef GVariant *(*dbus_call_sync_fn)(
    GDBusConnection *connection,
    const gchar *bus_name,
    const gchar *object_path,
    const gchar *interface_name,
    const gchar *method_name,
    GVariant *parameters,
    const GVariantType *reply_type,
    GDBusCallFlags flags,
    gint timeout_msec,
    GCancellable *cancellable,
    GError **error);

/* GLib/GObject functions resolved dynamically so non-GLib processes stay clean */
typedef const gchar *(*fn_g_variant_get_type_string_t)(GVariant *);
typedef void (*fn_g_variant_get_t)(GVariant *, const gchar *, ...);
typedef GVariant *(*fn_g_variant_new_t)(const gchar *, ...);
typedef GVariant *(*fn_g_variant_ref_sink_t)(GVariant *);
typedef void (*fn_g_variant_unref_t)(GVariant *);
typedef GVariantType *(*fn_g_variant_type_copy_t)(const GVariantType *);
typedef void (*fn_g_variant_type_free_t)(GVariantType *);
typedef gpointer (*fn_g_object_ref_t)(gpointer);
typedef void (*fn_g_object_unref_t)(gpointer);
typedef void (*fn_g_error_free_t)(GError *);

static ProcRole g_proc_role = ROLE_PASSTHROUGH;
static bool g_debug = false;
static bool g_glib_ready = false;

static execve_fn g_real_execve = NULL;
static dbus_call_sync_fn g_real_dbus_call_sync = NULL;

static fn_g_variant_get_type_string_t p_g_variant_get_type_string = NULL;
static fn_g_variant_get_t             p_g_variant_get = NULL;
static fn_g_variant_new_t             p_g_variant_new = NULL;
static fn_g_variant_ref_sink_t        p_g_variant_ref_sink = NULL;
static fn_g_variant_unref_t           p_g_variant_unref = NULL;
static fn_g_variant_type_copy_t       p_g_variant_type_copy = NULL;
static fn_g_variant_type_free_t       p_g_variant_type_free = NULL;
static fn_g_object_ref_t              p_g_object_ref = NULL;
static fn_g_object_unref_t            p_g_object_unref = NULL;
static fn_g_error_free_t              p_g_error_free = NULL;

/* Pre-formatted "LD_PRELOAD=..." cached before fork() for async-signal-safe execve() */
static char g_preload_env[512] = "LD_PRELOAD=" DEFAULT_SHIM_PATH;
static char g_preload_val[496] = DEFAULT_SHIM_PATH;

/* --- US-QWERTY ASCII (0x20..0x7E) -> Linux evdev keycode mapping --- */

typedef struct {
    guint32 keycode;
    bool    shift;
} AsciiKeyMap;

static const AsciiKeyMap kAsciiToEvdev[95] = {
    /* 0x20 ' ' */ { KEY_SPACE,      false },
    /* 0x21 '!' */ { KEY_1,          true  },
    /* 0x22 '"' */ { KEY_APOSTROPHE, true  },
    /* 0x23 '#' */ { KEY_3,          true  },
    /* 0x24 '$' */ { KEY_4,          true  },
    /* 0x25 '%' */ { KEY_5,          true  },
    /* 0x26 '&' */ { KEY_7,          true  },
    /* 0x27 ''' */ { KEY_APOSTROPHE, false },
    /* 0x28 '(' */ { KEY_9,          true  },
    /* 0x29 ')' */ { KEY_0,          true  },
    /* 0x2A '*' */ { KEY_8,          true  },
    /* 0x2B '+' */ { KEY_EQUAL,      true  },
    /* 0x2C ',' */ { KEY_COMMA,      false },
    /* 0x2D '-' */ { KEY_MINUS,      false },
    /* 0x2E '.' */ { KEY_DOT,        false },
    /* 0x2F '/' */ { KEY_SLASH,      false },
    /* 0x30 '0' */ { KEY_0,          false },
    /* 0x31 '1' */ { KEY_1,          false },
    /* 0x32 '2' */ { KEY_2,          false },
    /* 0x33 '3' */ { KEY_3,          false },
    /* 0x34 '4' */ { KEY_4,          false },
    /* 0x35 '5' */ { KEY_5,          false },
    /* 0x36 '6' */ { KEY_6,          false },
    /* 0x37 '7' */ { KEY_7,          false },
    /* 0x38 '8' */ { KEY_8,          false },
    /* 0x39 '9' */ { KEY_9,          false },
    /* 0x3A ':' */ { KEY_SEMICOLON,  true  },
    /* 0x3B ';' */ { KEY_SEMICOLON,  false },
    /* 0x3C '<' */ { KEY_COMMA,      true  },
    /* 0x3D '=' */ { KEY_EQUAL,      false },
    /* 0x3E '>' */ { KEY_DOT,        true  },
    /* 0x3F '?' */ { KEY_SLASH,      true  },
    /* 0x40 '@' */ { KEY_2,          true  },
    /* 0x41 'A' */ { KEY_A,          true  },
    /* 0x42 'B' */ { KEY_B,          true  },
    /* 0x43 'C' */ { KEY_C,          true  },
    /* 0x44 'D' */ { KEY_D,          true  },
    /* 0x45 'E' */ { KEY_E,          true  },
    /* 0x46 'F' */ { KEY_F,          true  },
    /* 0x47 'G' */ { KEY_G,          true  },
    /* 0x48 'H' */ { KEY_H,          true  },
    /* 0x49 'I' */ { KEY_I,          true  },
    /* 0x4A 'J' */ { KEY_J,          true  },
    /* 0x4B 'K' */ { KEY_K,          true  },
    /* 0x4C 'L' */ { KEY_L,          true  },
    /* 0x4D 'M' */ { KEY_M,          true  },
    /* 0x4E 'N' */ { KEY_N,          true  },
    /* 0x4F 'O' */ { KEY_O,          true  },
    /* 0x50 'P' */ { KEY_P,          true  },
    /* 0x51 'Q' */ { KEY_Q,          true  },
    /* 0x52 'R' */ { KEY_R,          true  },
    /* 0x53 'S' */ { KEY_S,          true  },
    /* 0x54 'T' */ { KEY_T,          true  },
    /* 0x55 'U' */ { KEY_U,          true  },
    /* 0x56 'V' */ { KEY_V,          true  },
    /* 0x57 'W' */ { KEY_W,          true  },
    /* 0x58 'X' */ { KEY_X,          true  },
    /* 0x59 'Y' */ { KEY_Y,          true  },
    /* 0x5A 'Z' */ { KEY_Z,          true  },
    /* 0x5B '[' */ { KEY_LEFTBRACE,  false },
    /* 0x5C '\' */ { KEY_BACKSLASH,  false },
    /* 0x5D ']' */ { KEY_RIGHTBRACE, false },
    /* 0x5E '^' */ { KEY_6,          true  },
    /* 0x5F '_' */ { KEY_MINUS,      true  },
    /* 0x60 '`' */ { KEY_GRAVE,      false },
    /* 0x61 'a' */ { KEY_A,          false },
    /* 0x62 'b' */ { KEY_B,          false },
    /* 0x63 'c' */ { KEY_C,          false },
    /* 0x64 'd' */ { KEY_D,          false },
    /* 0x65 'e' */ { KEY_E,          false },
    /* 0x66 'f' */ { KEY_F,          false },
    /* 0x67 'g' */ { KEY_G,          false },
    /* 0x68 'h' */ { KEY_H,          false },
    /* 0x69 'i' */ { KEY_I,          false },
    /* 0x6A 'j' */ { KEY_J,          false },
    /* 0x6B 'k' */ { KEY_K,          false },
    /* 0x6C 'l' */ { KEY_L,          false },
    /* 0x6D 'm' */ { KEY_M,          false },
    /* 0x6E 'n' */ { KEY_N,          false },
    /* 0x6F 'o' */ { KEY_O,          false },
    /* 0x70 'p' */ { KEY_P,          false },
    /* 0x71 'q' */ { KEY_Q,          false },
    /* 0x72 'r' */ { KEY_R,          false },
    /* 0x73 's' */ { KEY_S,          false },
    /* 0x74 't' */ { KEY_T,          false },
    /* 0x75 'u' */ { KEY_U,          false },
    /* 0x76 'v' */ { KEY_V,          false },
    /* 0x77 'w' */ { KEY_W,          false },
    /* 0x78 'x' */ { KEY_X,          false },
    /* 0x79 'y' */ { KEY_Y,          false },
    /* 0x7A 'z' */ { KEY_Z,          false },
    /* 0x7B '{' */ { KEY_LEFTBRACE,  true  },
    /* 0x7C '|' */ { KEY_BACKSLASH,  true  },
    /* 0x7D '}' */ { KEY_RIGHTBRACE, true  },
    /* 0x7E '~' */ { KEY_GRAVE,      true  },
};

static int evdev_to_hex(guint32 keycode) {
    switch (keycode) {
        case KEY_0: return 0x0;
        case KEY_1: return 0x1;
        case KEY_2: return 0x2;
        case KEY_3: return 0x3;
        case KEY_4: return 0x4;
        case KEY_5: return 0x5;
        case KEY_6: return 0x6;
        case KEY_7: return 0x7;
        case KEY_8: return 0x8;
        case KEY_9: return 0x9;
        case KEY_A: return 0xA;
        case KEY_B: return 0xB;
        case KEY_C: return 0xC;
        case KEY_D: return 0xD;
        case KEY_E: return 0xE;
        case KEY_F: return 0xF;
        default:    return -1;
    }
}

/* --- Constructor / role detection --- */

static void read_proc_comm(char *buf, size_t cap) {
    buf[0] = '\0';
    int fd = open("/proc/self/comm", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return;
    ssize_t n = read(fd, buf, cap - 1);
    close(fd);
    if (n <= 0) return;
    buf[n] = '\0';
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) {
        buf[--n] = '\0';
    }
}

__attribute__((constructor))
static void uuyc_kbd_shim_init(void) {
    char comm[64];
    read_proc_comm(comm, sizeof(comm));

    g_real_execve = (execve_fn)dlsym(RTLD_NEXT, "execve");

    const char *dbg = getenv("UUYC_KBD_SHIM_DEBUG");
    if (dbg && dbg[0] != '\0' && strcmp(dbg, "0") != 0) {
        g_debug = true;
    }

    if (strcmp(comm, "uuyc_service") == 0) {
        g_proc_role = ROLE_UUYC_SERVICE;
        const char *cur = getenv("LD_PRELOAD");
        if (cur && cur[0] != '\0' && strlen(cur) < sizeof(g_preload_val)) {
            memcpy(g_preload_val, cur, strlen(cur) + 1);
            snprintf(g_preload_env, sizeof(g_preload_env), "LD_PRELOAD=%s", g_preload_val);
        }
        if (g_debug) {
            fprintf(stderr, "[uuyc-kbd-shim] armed execve propagation in uuyc_service (%s)\n",
                    g_preload_env);
        }
        return;
    }

    if (strcmp(comm, "uuyc_server") == 0) {
        g_proc_role = ROLE_UUYC_SERVER;
        g_real_dbus_call_sync = (dbus_call_sync_fn)dlsym(RTLD_NEXT, "g_dbus_connection_call_sync");

        p_g_variant_get_type_string = (fn_g_variant_get_type_string_t)dlsym(RTLD_DEFAULT, "g_variant_get_type_string");
        p_g_variant_get             = (fn_g_variant_get_t)dlsym(RTLD_DEFAULT, "g_variant_get");
        p_g_variant_new             = (fn_g_variant_new_t)dlsym(RTLD_DEFAULT, "g_variant_new");
        p_g_variant_ref_sink        = (fn_g_variant_ref_sink_t)dlsym(RTLD_DEFAULT, "g_variant_ref_sink");
        p_g_variant_unref           = (fn_g_variant_unref_t)dlsym(RTLD_DEFAULT, "g_variant_unref");
        p_g_variant_type_copy       = (fn_g_variant_type_copy_t)dlsym(RTLD_DEFAULT, "g_variant_type_copy");
        p_g_variant_type_free       = (fn_g_variant_type_free_t)dlsym(RTLD_DEFAULT, "g_variant_type_free");
        p_g_object_ref              = (fn_g_object_ref_t)dlsym(RTLD_DEFAULT, "g_object_ref");
        p_g_object_unref            = (fn_g_object_unref_t)dlsym(RTLD_DEFAULT, "g_object_unref");
        p_g_error_free              = (fn_g_error_free_t)dlsym(RTLD_DEFAULT, "g_error_free");

        g_glib_ready = (g_real_dbus_call_sync != NULL &&
                        p_g_variant_get_type_string != NULL &&
                        p_g_variant_get != NULL &&
                        p_g_variant_new != NULL &&
                        p_g_variant_ref_sink != NULL &&
                        p_g_variant_unref != NULL &&
                        p_g_variant_type_copy != NULL &&
                        p_g_variant_type_free != NULL &&
                        p_g_object_ref != NULL &&
                        p_g_object_unref != NULL &&
                        p_g_error_free != NULL);

        if (g_debug) {
            fprintf(stderr, "[uuyc-kbd-shim] armed in uuyc_server (glib_ready=%d)\n",
                    g_glib_ready ? 1 : 0);
        }
    }
}

/* --- Async-signal-safe execve() propagation for uuyc_service -> uuyc_server --- */

static bool path_is_uuyc_server(const char *path) {
    if (!path) return false;
    static const char suffix[] = "/uuyc_server";
    size_t plen = strlen(path);
    size_t slen = sizeof(suffix) - 1;
    if (plen == slen - 1 && strcmp(path, "uuyc_server") == 0) {
        return true;
    }
    return plen >= slen && memcmp(path + plen - slen, suffix, slen) == 0;
}

static bool str_contains(const char *haystack, const char *needle) {
    if (!haystack || !needle) return false;
    size_t nlen = strlen(needle);
    if (nlen == 0) return true;
    for (const char *p = haystack; *p != '\0'; ++p) {
        if (strncmp(p, needle, nlen) == 0) return true;
    }
    return false;
}

int execve(const char *pathname, char *const argv[], char *const envp[]) {
    execve_fn real_fn = g_real_execve;
    if (!real_fn) {
        real_fn = (execve_fn)dlsym(RTLD_NEXT, "execve");
        g_real_execve = real_fn;
    }
    if (!real_fn) {
        errno = ENOSYS;
        return -1;
    }

    if (g_proc_role != ROLE_UUYC_SERVICE || !path_is_uuyc_server(pathname)) {
        return real_fn(pathname, argv, envp);
    }

    /* Build augmented envp strictly on stack (async-signal-safe after fork) */
    char *new_envp[1024];
    char merged_preload[1024];
    size_t count = 0;
    bool has_preload = false;

    if (envp) {
        while (envp[count] != NULL) {
            if (count >= 1022) {
                /* Fallback: envp unexpectedly huge, do not truncate */
                return real_fn(pathname, argv, envp);
            }
            char *entry = envp[count];
            if (strncmp(entry, "LD_PRELOAD=", 11) == 0) {
                has_preload = true;
                if (str_contains(entry + 11, DEFAULT_SHIM_NAME)) {
                    new_envp[count] = entry;
                } else {
                    size_t prefix_len = strlen(g_preload_val);
                    size_t old_len = strlen(entry + 11);
                    if (11 + prefix_len + 1 + old_len + 1 <= sizeof(merged_preload)) {
                        memcpy(merged_preload, "LD_PRELOAD=", 11);
                        memcpy(merged_preload + 11, g_preload_val, prefix_len);
                        size_t pos = 11 + prefix_len;
                        if (old_len > 0) {
                            merged_preload[pos++] = ':';
                            memcpy(merged_preload + pos, entry + 11, old_len);
                            pos += old_len;
                        }
                        merged_preload[pos] = '\0';
                        new_envp[count] = merged_preload;
                    } else {
                        new_envp[count] = entry;
                    }
                }
            } else {
                new_envp[count] = entry;
            }
            count++;
        }
    }

    if (!has_preload) {
        new_envp[count++] = g_preload_env;
    }
    new_envp[count] = NULL;

    return real_fn(pathname, argv, new_envp);
}

/* --- Sequence state machine for uuyc_server NotifyKeyboardKeycode --- */

typedef struct {
    GDBusConnection *connection;
    char            *bus_name;
    char            *object_path;
    char            *interface_name;
    char            *method_name;
    guint32          keycode;
    gboolean         pressed;
    GVariantType    *reply_type;
    GDBusCallFlags   flags;
    gint             timeout_msec;
    GCancellable    *cancellable;
} BufferedCall;

typedef struct {
    BufferedCall buf[MAX_BUF_EVENTS];
    size_t       len;
    uint64_t     last_ns;
    guint32      hex_hi_keycode;
    uint8_t      hex_hi_val;
    guint32      hex_lo_keycode;
    uint8_t      hex_lo_val;
} SeqState;

static pthread_mutex_t g_seq_mutex = PTHREAD_MUTEX_INITIALIZER;
static SeqState g_seq = {0};

static uint64_t monotonic_now_ns(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0;
    }
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static void consume_variant(GVariant *v) {
    if (v) {
        p_g_variant_ref_sink(v);
        p_g_variant_unref(v);
    }
}

static GVariant *make_empty_reply(void) {
    return p_g_variant_ref_sink(p_g_variant_new("()"));
}

static void free_buffered_call(BufferedCall *c) {
    if (c->connection) p_g_object_unref(c->connection);
    free(c->bus_name);
    free(c->object_path);
    free(c->interface_name);
    free(c->method_name);
    if (c->reply_type) p_g_variant_type_free(c->reply_type);
    if (c->cancellable) p_g_object_unref(c->cancellable);
    memset(c, 0, sizeof(*c));
}

static void clear_buffer_locked(void) {
    for (size_t i = 0; i < g_seq.len; ++i) {
        free_buffered_call(&g_seq.buf[i]);
    }
    g_seq.len = 0;
    g_seq.last_ns = 0;
    g_seq.hex_hi_keycode = 0;
    g_seq.hex_hi_val = 0;
    g_seq.hex_lo_keycode = 0;
    g_seq.hex_lo_val = 0;
}

static bool push_buffered_locked(
    GDBusConnection *connection,
    const gchar *bus_name,
    const gchar *object_path,
    const gchar *interface_name,
    const gchar *method_name,
    guint32 keycode,
    gboolean pressed,
    const GVariantType *reply_type,
    GDBusCallFlags flags,
    gint timeout_msec,
    GCancellable *cancellable,
    uint64_t now_ns)
{
    if (g_seq.len >= MAX_BUF_EVENTS) return false;

    BufferedCall *c = &g_seq.buf[g_seq.len];
    memset(c, 0, sizeof(*c));

    c->bus_name = bus_name ? strdup(bus_name) : NULL;
    c->object_path = object_path ? strdup(object_path) : NULL;
    c->interface_name = interface_name ? strdup(interface_name) : NULL;
    c->method_name = method_name ? strdup(method_name) : NULL;

    if ((bus_name && !c->bus_name) ||
        (object_path && !c->object_path) ||
        (interface_name && !c->interface_name) ||
        (method_name && !c->method_name)) {
        free_buffered_call(c);
        return false;
    }

    if (reply_type) {
        c->reply_type = p_g_variant_type_copy(reply_type);
        if (!c->reply_type) {
            free_buffered_call(c);
            return false;
        }
    }

    c->connection = connection ? (GDBusConnection *)p_g_object_ref(connection) : NULL;
    c->cancellable = cancellable ? (GCancellable *)p_g_object_ref(cancellable) : NULL;
    c->keycode = keycode;
    c->pressed = pressed;
    c->flags = flags;
    c->timeout_msec = timeout_msec;

    g_seq.len++;
    g_seq.last_ns = now_ns;
    return true;
}

static void flush_buffer_locked(dbus_call_sync_fn real_fn, GError **out_error) {
    if (g_seq.len == 0) return;

    if (g_debug) {
        fprintf(stderr, "[uuyc-kbd-shim] flushing %zu buffered events verbatim\n", g_seq.len);
    }

    for (size_t i = 0; i < g_seq.len; ++i) {
        BufferedCall *c = &g_seq.buf[i];
        GError *tmp_err = NULL;
        GVariant *params = p_g_variant_new("(ub)", c->keycode, c->pressed);
        GVariant *ret = real_fn(
            c->connection,
            c->bus_name,
            c->object_path,
            c->interface_name,
            c->method_name,
            params,
            c->reply_type,
            c->flags,
            c->timeout_msec,
            c->cancellable,
            &tmp_err);
        if (ret) {
            p_g_variant_unref(ret);
        }
        if (tmp_err) {
            if (out_error && *out_error == NULL) {
                *out_error = tmp_err;
            } else {
                p_g_error_free(tmp_err);
            }
        }
    }

    clear_buffer_locked();
}

static GVariant *emit_direct_ascii_locked(
    dbus_call_sync_fn real_fn,
    GDBusConnection *connection,
    const gchar *bus_name,
    const gchar *object_path,
    const gchar *interface_name,
    const gchar *method_name,
    const GVariantType *reply_type,
    GDBusCallFlags flags,
    gint timeout_msec,
    GCancellable *cancellable,
    GError **error,
    uint8_t ascii_ch)
{
    AsciiKeyMap m = kAsciiToEvdev[ascii_ch - 0x20];
    guint32 codes[4];
    gboolean states[4];
    size_t count = 0;

    if (m.shift) {
        codes[count] = KEY_LEFTSHIFT; states[count] = TRUE;  count++;
        codes[count] = m.keycode;     states[count] = TRUE;  count++;
        codes[count] = m.keycode;     states[count] = FALSE; count++;
        codes[count] = KEY_LEFTSHIFT; states[count] = FALSE; count++;
    } else {
        codes[count] = m.keycode;     states[count] = TRUE;  count++;
        codes[count] = m.keycode;     states[count] = FALSE; count++;
    }

    if (g_debug) {
        fprintf(stderr, "[uuyc-kbd-shim] translated U+%04X ('%c') -> evdev=%u shift=%d\n",
                (unsigned)ascii_ch, (char)ascii_ch, m.keycode, m.shift ? 1 : 0);
    }

    GError *first_err = NULL;
    GVariant *last_ret = NULL;

    for (size_t i = 0; i < count; ++i) {
        GError *tmp_err = NULL;
        GVariant *params = p_g_variant_new("(ub)", codes[i], states[i]);
        GVariant *ret = real_fn(
            connection,
            bus_name,
            object_path,
            interface_name,
            method_name,
            params,
            reply_type,
            flags,
            timeout_msec,
            cancellable,
            &tmp_err);
        if (tmp_err) {
            if (!first_err) {
                first_err = tmp_err;
            } else {
                p_g_error_free(tmp_err);
            }
        }
        if (i + 1 < count) {
            if (ret) p_g_variant_unref(ret);
        } else {
            last_ret = ret;
        }
    }

    if (first_err) {
        if (last_ret) {
            p_g_variant_unref(last_ret);
            last_ret = NULL;
        }
        if (error && *error == NULL) {
            *error = first_err;
        } else {
            p_g_error_free(first_err);
        }
        return NULL;
    }

    return last_ret ? last_ret : make_empty_reply();
}

static dbus_call_sync_fn get_real_dbus_call_sync(void) {
    dbus_call_sync_fn fn = __atomic_load_n(&g_real_dbus_call_sync, __ATOMIC_ACQUIRE);
    if (__builtin_expect(fn == NULL, 0)) {
        fn = (dbus_call_sync_fn)dlsym(RTLD_NEXT, "g_dbus_connection_call_sync");
        __atomic_store_n(&g_real_dbus_call_sync, fn, __ATOMIC_RELEASE);
    }
    return fn;
}

GVariant *g_dbus_connection_call_sync(
    GDBusConnection *connection,
    const gchar *bus_name,
    const gchar *object_path,
    const gchar *interface_name,
    const gchar *method_name,
    GVariant *parameters,
    const GVariantType *reply_type,
    GDBusCallFlags flags,
    gint timeout_msec,
    GCancellable *cancellable,
    GError **error)
{
    dbus_call_sync_fn real_fn = get_real_dbus_call_sync();
    if (!real_fn) {
        return NULL;
    }

    if (__builtin_expect(g_proc_role != ROLE_UUYC_SERVER || !g_glib_ready, 1)) {
        return real_fn(connection, bus_name, object_path, interface_name,
                       method_name, parameters, reply_type, flags,
                       timeout_msec, cancellable, error);
    }

    /* Only inspect Mutter RemoteDesktop Session calls */
    if (!interface_name || strcmp(interface_name, MUTTER_RD_SESSION_IFACE) != 0) {
        return real_fn(connection, bus_name, object_path, interface_name,
                       method_name, parameters, reply_type, flags,
                       timeout_msec, cancellable, error);
    }

    /* Flush pending key sequence before any non-NotifyKeyboardKeycode session call
     * (e.g. NotifyPointerButton/Motion/Axis so Ctrl+Click / Ctrl+Scroll work cleanly). */
    if (!method_name || strcmp(method_name, MUTTER_NOTIFY_KEYCODE) != 0) {
        pthread_mutex_lock(&g_seq_mutex);
        if (g_seq.len > 0) {
            flush_buffer_locked(real_fn, NULL);
        }
        pthread_mutex_unlock(&g_seq_mutex);
        return real_fn(connection, bus_name, object_path, interface_name,
                       method_name, parameters, reply_type, flags,
                       timeout_msec, cancellable, error);
    }

    /* Verify exact parameter signature "(ub)" */
    if (!parameters) {
        pthread_mutex_lock(&g_seq_mutex);
        if (g_seq.len > 0) {
            flush_buffer_locked(real_fn, NULL);
        }
        pthread_mutex_unlock(&g_seq_mutex);
        return real_fn(connection, bus_name, object_path, interface_name,
                       method_name, parameters, reply_type, flags,
                       timeout_msec, cancellable, error);
    }

    const gchar *type_str = p_g_variant_get_type_string(parameters);
    if (!type_str || strcmp(type_str, "(ub)") != 0) {
        pthread_mutex_lock(&g_seq_mutex);
        if (g_seq.len > 0) {
            flush_buffer_locked(real_fn, NULL);
        }
        pthread_mutex_unlock(&g_seq_mutex);
        return real_fn(connection, bus_name, object_path, interface_name,
                       method_name, parameters, reply_type, flags,
                       timeout_msec, cancellable, error);
    }

    guint32 keycode = 0;
    gboolean pressed = FALSE;
    p_g_variant_get(parameters, "(ub)", &keycode, &pressed);

    uint64_t now_ns = monotonic_now_ns();

    pthread_mutex_lock(&g_seq_mutex);

    /* If a sequence is in progress, check burst timeout and session identity */
    if (g_seq.len > 0) {
        bool timed_out = (now_ns >= g_seq.last_ns) &&
                         ((now_ns - g_seq.last_ns) > MAX_INTER_EVENT_NS);
        bool diff_conn = (g_seq.buf[0].connection != connection);
        bool diff_path = (!object_path || !g_seq.buf[0].object_path ||
                          strcmp(object_path, g_seq.buf[0].object_path) != 0);
        if (timed_out || diff_conn || diff_path) {
            flush_buffer_locked(real_fn, NULL);
        }
    }

    /* Fast path: idle and not LCtrl↓ -> zero buffering, immediate pass-through */
    if (g_seq.len == 0 && !(keycode == KEY_LEFTCTRL && pressed)) {
        pthread_mutex_unlock(&g_seq_mutex);
        return real_fn(connection, bus_name, object_path, interface_name,
                       method_name, parameters, reply_type, flags,
                       timeout_msec, cancellable, error);
    }

    /* Match expected event at current state g_seq.len:
     *   0: LCtrl↓    (29, TRUE)
     *   1: LShift↓   (42, TRUE)
     *   2: U↓        (22, TRUE)
     *   3: U↑        (22, FALSE)
     *   4: LShift↑   (42, FALSE)
     *   5: LCtrl↑    (29, FALSE)
     *   6: hex_hi↓   (0x2..0x7, TRUE)
     *   7: hex_hi↑   (same, FALSE)
     *   8: hex_lo↓   (0x0..0xF, TRUE)
     *   9: hex_lo↑   (same, FALSE)
     *  10: Enter↓    (28, TRUE)
     *  11: Enter↑    (28, FALSE)
     */
    bool matched = false;
    switch (g_seq.len) {
        case 0:
            matched = (keycode == KEY_LEFTCTRL && pressed);
            break;
        case 1:
            matched = (keycode == KEY_LEFTSHIFT && pressed);
            break;
        case 2:
            matched = (keycode == KEY_U && pressed);
            break;
        case 3:
            matched = (keycode == KEY_U && !pressed);
            break;
        case 4:
            matched = (keycode == KEY_LEFTSHIFT && !pressed);
            break;
        case 5:
            matched = (keycode == KEY_LEFTCTRL && !pressed);
            break;
        case 6: {
            int nib = pressed ? evdev_to_hex(keycode) : -1;
            /* Printable ASCII 0x20..0x7E always has high nibble in 0x2..0x7 */
            if (nib >= 0x2 && nib <= 0x7) {
                g_seq.hex_hi_keycode = keycode;
                g_seq.hex_hi_val = (uint8_t)nib;
                matched = true;
            }
            break;
        }
        case 7:
            matched = (!pressed && keycode == g_seq.hex_hi_keycode);
            break;
        case 8: {
            int nib = pressed ? evdev_to_hex(keycode) : -1;
            if (nib >= 0x0 && nib <= 0xF) {
                g_seq.hex_lo_keycode = keycode;
                g_seq.hex_lo_val = (uint8_t)nib;
                matched = true;
            }
            break;
        }
        case 9:
            matched = (!pressed && keycode == g_seq.hex_lo_keycode);
            break;
        case 10:
            matched = (keycode == KEY_ENTER && pressed);
            break;
        case 11:
            matched = (keycode == KEY_ENTER && !pressed);
            break;
        default:
            matched = false;
            break;
    }

    if (!matched) {
        /* Losslessly flush all buffered original events, then forward current event */
        flush_buffer_locked(real_fn, NULL);
        pthread_mutex_unlock(&g_seq_mutex);
        return real_fn(connection, bus_name, object_path, interface_name,
                       method_name, parameters, reply_type, flags,
                       timeout_msec, cancellable, error);
    }

    /* Sequence complete at step 11 (Enter↑) */
    if (g_seq.len == 11) {
        uint8_t cp = (uint8_t)((g_seq.hex_hi_val << 4) | g_seq.hex_lo_val);
        if (cp >= 0x20 && cp <= 0x7E) {
            clear_buffer_locked();
            consume_variant(parameters);
            GVariant *ret = emit_direct_ascii_locked(
                real_fn, connection, bus_name, object_path, interface_name,
                method_name, reply_type, flags, timeout_msec, cancellable,
                error, cp);
            pthread_mutex_unlock(&g_seq_mutex);
            return ret;
        }
        /* Out of printable ASCII range (e.g. 0x7F DEL): flush verbatim */
        flush_buffer_locked(real_fn, NULL);
        pthread_mutex_unlock(&g_seq_mutex);
        return real_fn(connection, bus_name, object_path, interface_name,
                       method_name, parameters, reply_type, flags,
                       timeout_msec, cancellable, error);
    }

    /* Buffer steps 0..10 and return synthetic empty tuple reply */
    if (!push_buffered_locked(connection, bus_name, object_path, interface_name,
                              method_name, keycode, pressed, reply_type, flags,
                              timeout_msec, cancellable, now_ns)) {
        /* Allocation failure fallback: flush and forward untouched */
        flush_buffer_locked(real_fn, NULL);
        pthread_mutex_unlock(&g_seq_mutex);
        return real_fn(connection, bus_name, object_path, interface_name,
                       method_name, parameters, reply_type, flags,
                       timeout_msec, cancellable, error);
    }

    consume_variant(parameters);
    GVariant *reply = make_empty_reply();
    pthread_mutex_unlock(&g_seq_mutex);
    return reply;
}
