/*
 * uuyc_pw_shm_shim.c
 *
 * Drop-in libpipewire-0.3.so.0 proxy for NetEase UU Remote (uuyc-bin) on
 * Linux hosts running PipeWire >= 1.2 + Mutter 51+ + NVIDIA.
 *
 * Root cause fixed:
 *   1. uuyc-bin bundles PipeWire 1.0.4 (client-node protocol v5, no SPA_DATA_SyncObj),
 *      causing PipeWire 1.6+ to log "detected old client version 5".
 *   2. uuyc_server / libstreamer.so offers DMA-BUF video formats (SPA_FORMAT_VIDEO_modifier)
 *      with SPA_PARAM_BUFFERS_dataType = (1 << SPA_DATA_DmaBuf) (= 8) WITHOUT explicit sync
 *      (SPA_DATA_SyncObj). Mutter 51 on NVIDIA refuses DMA-BUF without explicit sync, leaving
 *      buffer type = 8 -> PipeWire logs "invalid memory type 8" and zeros all buffers ->
 *      Gala spams "Invalid buffer data" (~1000/s) and remote control delivers 0 frames.
 *
 * Solution:
 *   - Delegate all PipeWire API calls to the host's /usr/lib/libpipewire-0.3.so.0 (1.6+).
 *   - In pw_stream_connect() and pw_stream_update_params(), strip SPA_FORMAT_VIDEO_modifier
 *     offers and replace SPA_DATA_DmaBuf with SPA_DATA_MemFd so Mutter 51 negotiates clean
 *     zero-error MemFd frames while uuyc_server keeps full CUDA/NVENC hardware encoding.
 */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <pipewire/pipewire.h>
#include <spa/buffer/buffer.h>
#include <spa/param/format.h>
#include <spa/param/param.h>
#include <spa/param/video/raw.h>
#include <spa/pod/builder.h>
#include <spa/pod/iter.h>
#include <spa/pod/pod.h>

#define REAL_LIBPIPEWIRE "/usr/lib/libpipewire-0.3.so.0"

static void *g_pw_handle = NULL;
static pthread_once_t g_pw_once = PTHREAD_ONCE_INIT;

static void init_real_pw(void) {
    g_pw_handle = dlopen(REAL_LIBPIPEWIRE, RTLD_NOW | RTLD_GLOBAL);
    if (!g_pw_handle) {
        fprintf(stderr, "[uuyc-pw-shim] FATAL: dlopen(%s) failed: %s\n",
                REAL_LIBPIPEWIRE, dlerror());
    }
}

static void *resolve_sym(const char *name) {
    pthread_once(&g_pw_once, init_real_pw);
    if (!g_pw_handle) return NULL;
    return dlsym(g_pw_handle, name);
}

#define RESOLVE(ret, name, ...) \
    typedef ret (*fn_##name##_t)(__VA_ARGS__); \
    static fn_##name##_t real_##name = NULL; \
    if (!real_##name) real_##name = (fn_##name##_t)resolve_sym(#name)

/* --- POD rewriting helpers --- */

static bool pod_is_enum_format_with_modifier(const struct spa_pod *p) {
    if (!p || !spa_pod_is_object(p)) return false;
    const struct spa_pod_object *obj = (const struct spa_pod_object *)p;
    if (obj->body.type != SPA_TYPE_OBJECT_Format || obj->body.id != SPA_PARAM_EnumFormat)
        return false;
    return spa_pod_find_prop(p, NULL, SPA_FORMAT_VIDEO_modifier) != NULL;
}

static bool pod_is_enum_format_without_modifier(const struct spa_pod *p) {
    if (!p || !spa_pod_is_object(p)) return false;
    const struct spa_pod_object *obj = (const struct spa_pod_object *)p;
    if (obj->body.type != SPA_TYPE_OBJECT_Format || obj->body.id != SPA_PARAM_EnumFormat)
        return false;
    return spa_pod_find_prop(p, NULL, SPA_FORMAT_VIDEO_modifier) == NULL;
}

static bool pod_is_buffers_with_dmabuf(const struct spa_pod *p) {
    if (!p || !spa_pod_is_object(p)) return false;
    const struct spa_pod_object *obj = (const struct spa_pod_object *)p;
    if (obj->body.type != SPA_TYPE_OBJECT_ParamBuffers || obj->body.id != SPA_PARAM_Buffers)
        return false;
    const struct spa_pod_prop *prop = spa_pod_find_prop(p, NULL, SPA_PARAM_BUFFERS_dataType);
    if (!prop) return false;
    if (prop->value.type == SPA_TYPE_Int) {
        int32_t v = 0;
        if (spa_pod_get_int(&prop->value, &v) == 0 && (v & (1 << SPA_DATA_DmaBuf)))
            return true;
    } else if (prop->value.type == SPA_TYPE_Choice) {
        const struct spa_pod_choice *c = (const struct spa_pod_choice *)&prop->value;
        if (c->body.child.type == SPA_TYPE_Int) {
            uint32_t n = SPA_POD_CHOICE_N_VALUES(c);
            const int32_t *vals = (const int32_t *)SPA_POD_CHOICE_VALUES(c);
            for (uint32_t i = 0; i < n; i++) {
                if (vals[i] & (1 << SPA_DATA_DmaBuf)) return true;
            }
        }
    }
    return false;
}

static const struct spa_pod *rebuild_format_without_modifier(
        const struct spa_pod *orig, uint8_t *buf, size_t buf_size) {
    const struct spa_pod_object *obj = (const struct spa_pod_object *)orig;
    struct spa_pod_builder b = SPA_POD_BUILDER_INIT(buf, (uint32_t)buf_size);
    struct spa_pod_frame f;
    spa_pod_builder_push_object(&b, &f, obj->body.type, obj->body.id);

    const struct spa_pod_prop *prop;
    SPA_POD_OBJECT_FOREACH(obj, prop) {
        if (prop->key == SPA_FORMAT_VIDEO_modifier)
            continue;
        spa_pod_builder_prop(&b, prop->key, prop->flags);
        spa_pod_builder_raw_padded(&b, &prop->value, SPA_POD_SIZE(&prop->value));
    }
    return spa_pod_builder_pop(&b, &f);
}

static const struct spa_pod *rebuild_buffers_shm_only(
        const struct spa_pod *orig, uint8_t *buf, size_t buf_size) {
    const struct spa_pod_object *obj = (const struct spa_pod_object *)orig;
    struct spa_pod_builder b = SPA_POD_BUILDER_INIT(buf, (uint32_t)buf_size);
    struct spa_pod_frame f;
    spa_pod_builder_push_object(&b, &f, obj->body.type, obj->body.id);

    const struct spa_pod_prop *prop;
    SPA_POD_OBJECT_FOREACH(obj, prop) {
        if (prop->key == SPA_PARAM_BUFFERS_dataType) {
            int32_t new_mask = (1 << SPA_DATA_MemFd);
            if (prop->value.type == SPA_TYPE_Int) {
                int32_t v = 0;
                if (spa_pod_get_int(&prop->value, &v) == 0) {
                    new_mask = (v & ~(1 << SPA_DATA_DmaBuf)) | (1 << SPA_DATA_MemFd);
                }
            } else if (prop->value.type == SPA_TYPE_Choice) {
                const struct spa_pod_choice *c = (const struct spa_pod_choice *)&prop->value;
                if (c->body.child.type == SPA_TYPE_Int && SPA_POD_CHOICE_N_VALUES(c) > 0) {
                    const int32_t *vals = (const int32_t *)SPA_POD_CHOICE_VALUES(c);
                    new_mask = (vals[0] & ~(1 << SPA_DATA_DmaBuf)) | (1 << SPA_DATA_MemFd);
                }
            }
            spa_pod_builder_prop(&b, prop->key, prop->flags);
            spa_pod_builder_int(&b, new_mask);
            continue;
        }
        spa_pod_builder_prop(&b, prop->key, prop->flags);
        spa_pod_builder_raw_padded(&b, &prop->value, SPA_POD_SIZE(&prop->value));
    }
    return spa_pod_builder_pop(&b, &f);
}

#define MAX_FILTER_PARAMS 64
#define REWRITE_BUF_SIZE  4096

static uint32_t filter_stream_params(
        const struct spa_pod **in_params, uint32_t n_in,
        const struct spa_pod **out_params,
        uint8_t **allocated_bufs, uint32_t *n_allocs) {
    *n_allocs = 0;
    if (!in_params || n_in == 0) return 0;
    if (n_in > MAX_FILTER_PARAMS) n_in = MAX_FILTER_PARAMS;

    bool has_plain_enum_format = false;
    for (uint32_t i = 0; i < n_in; i++) {
        if (pod_is_enum_format_without_modifier(in_params[i])) {
            has_plain_enum_format = true;
            break;
        }
    }

    uint32_t n_out = 0;
    for (uint32_t i = 0; i < n_in; i++) {
        const struct spa_pod *p = in_params[i];
        if (pod_is_enum_format_with_modifier(p)) {
            if (has_plain_enum_format) {
                continue; /* Drop DMA-BUF modifier offer; keep plain SHM offer */
            }
            uint8_t *buf = (uint8_t *)malloc(REWRITE_BUF_SIZE);
            if (buf) {
                const struct spa_pod *rebuilt = rebuild_format_without_modifier(p, buf, REWRITE_BUF_SIZE);
                if (rebuilt) {
                    allocated_bufs[(*n_allocs)++] = buf;
                    out_params[n_out++] = rebuilt;
                    continue;
                }
                free(buf);
            }
            out_params[n_out++] = p;
        } else if (pod_is_buffers_with_dmabuf(p)) {
            uint8_t *buf = (uint8_t *)malloc(REWRITE_BUF_SIZE);
            if (buf) {
                const struct spa_pod *rebuilt = rebuild_buffers_shm_only(p, buf, REWRITE_BUF_SIZE);
                if (rebuilt) {
                    allocated_bufs[(*n_allocs)++] = buf;
                    out_params[n_out++] = rebuilt;
                    continue;
                }
                free(buf);
            }
            out_params[n_out++] = p;
        } else {
            out_params[n_out++] = p;
        }
    }
    return n_out;
}

static void free_allocs(uint8_t **bufs, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) free(bufs[i]);
}

/* --- Interposed PipeWire functions --- */

int pw_stream_connect(struct pw_stream *stream,
                      enum pw_direction direction,
                      uint32_t target_id,
                      enum pw_stream_flags flags,
                      const struct spa_pod **params,
                      uint32_t n_params) {
    RESOLVE(int, pw_stream_connect,
            struct pw_stream *, enum pw_direction, uint32_t,
            enum pw_stream_flags, const struct spa_pod **, uint32_t);
    if (!real_pw_stream_connect) return -1;

    if (direction == PW_DIRECTION_INPUT && params && n_params > 0 && n_params <= MAX_FILTER_PARAMS) {
        const struct spa_pod *filtered[MAX_FILTER_PARAMS];
        uint8_t *allocs[MAX_FILTER_PARAMS];
        uint32_t n_allocs = 0;
        uint32_t n_out = filter_stream_params(params, n_params, filtered, allocs, &n_allocs);
        int r = real_pw_stream_connect(stream, direction, target_id, flags,
                                       n_out > 0 ? filtered : NULL, n_out);
        free_allocs(allocs, n_allocs);
        return r;
    }
    return real_pw_stream_connect(stream, direction, target_id, flags, params, n_params);
}

int pw_stream_update_params(struct pw_stream *stream,
                            const struct spa_pod **params,
                            uint32_t n_params) {
    RESOLVE(int, pw_stream_update_params,
            struct pw_stream *, const struct spa_pod **, uint32_t);
    if (!real_pw_stream_update_params) return -1;

    if (params && n_params > 0 && n_params <= MAX_FILTER_PARAMS) {
        const struct spa_pod *filtered[MAX_FILTER_PARAMS];
        uint8_t *allocs[MAX_FILTER_PARAMS];
        uint32_t n_allocs = 0;
        uint32_t n_out = filter_stream_params(params, n_params, filtered, allocs, &n_allocs);
        int r = real_pw_stream_update_params(stream, n_out > 0 ? filtered : NULL, n_out);
        free_allocs(allocs, n_allocs);
        return r;
    }
    return real_pw_stream_update_params(stream, params, n_params);
}

/* --- Transparently forwarded PipeWire symbols --- */

void pw_init(int *argc, char **argv[]) {
    RESOLVE(void, pw_init, int *, char ***);
    if (real_pw_init) real_pw_init(argc, argv);
}

void pw_deinit(void) {
    RESOLVE(void, pw_deinit, void);
    if (real_pw_deinit) real_pw_deinit();
}

const char *pw_get_library_version(void) {
    RESOLVE(const char *, pw_get_library_version, void);
    return real_pw_get_library_version ? real_pw_get_library_version() : "1.6.0";
}

struct pw_properties *pw_properties_new(const char *key, ...) {
    RESOLVE(struct pw_properties *, pw_properties_new, const char *, ...);
    RESOLVE(int, pw_properties_set, struct pw_properties *, const char *, const char *);
    if (!real_pw_properties_new) return NULL;
    struct pw_properties *props = real_pw_properties_new(NULL);
    if (!props || !key) return props;

    va_list ap;
    va_start(ap, key);
    const char *k = key;
    while (k) {
        const char *v = va_arg(ap, const char *);
        if (real_pw_properties_set) real_pw_properties_set(props, k, v);
        k = va_arg(ap, const char *);
    }
    va_end(ap);
    return props;
}

int pw_properties_set(struct pw_properties *properties, const char *key, const char *value) {
    RESOLVE(int, pw_properties_set, struct pw_properties *, const char *, const char *);
    return real_pw_properties_set ? real_pw_properties_set(properties, key, value) : -1;
}

void pw_properties_free(struct pw_properties *properties) {
    RESOLVE(void, pw_properties_free, struct pw_properties *);
    if (real_pw_properties_free) real_pw_properties_free(properties);
}

struct pw_context *pw_context_new(struct pw_loop *main_loop, struct pw_properties *props, size_t user_data_size) {
    RESOLVE(struct pw_context *, pw_context_new, struct pw_loop *, struct pw_properties *, size_t);
    return real_pw_context_new ? real_pw_context_new(main_loop, props, user_data_size) : NULL;
}

void pw_context_destroy(struct pw_context *context) {
    RESOLVE(void, pw_context_destroy, struct pw_context *);
    if (real_pw_context_destroy) real_pw_context_destroy(context);
}

struct pw_core *pw_context_connect(struct pw_context *context, struct pw_properties *properties, size_t user_data_size) {
    RESOLVE(struct pw_core *, pw_context_connect, struct pw_context *, struct pw_properties *, size_t);
    return real_pw_context_connect ? real_pw_context_connect(context, properties, user_data_size) : NULL;
}

struct pw_core *pw_context_connect_fd(struct pw_context *context, int fd, struct pw_properties *properties, size_t user_data_size) {
    RESOLVE(struct pw_core *, pw_context_connect_fd, struct pw_context *, int, struct pw_properties *, size_t);
    return real_pw_context_connect_fd ? real_pw_context_connect_fd(context, fd, properties, user_data_size) : NULL;
}

int pw_core_disconnect(struct pw_core *core) {
    RESOLVE(int, pw_core_disconnect, struct pw_core *);
    return real_pw_core_disconnect ? real_pw_core_disconnect(core) : -1;
}

void pw_proxy_add_object_listener(struct pw_proxy *proxy, struct spa_hook *listener, const void *funcs, void *data) {
    RESOLVE(void, pw_proxy_add_object_listener, struct pw_proxy *, struct spa_hook *, const void *, void *);
    if (real_pw_proxy_add_object_listener) real_pw_proxy_add_object_listener(proxy, listener, funcs, data);
}

void pw_proxy_destroy(struct pw_proxy *proxy) {
    RESOLVE(void, pw_proxy_destroy, struct pw_proxy *);
    if (real_pw_proxy_destroy) real_pw_proxy_destroy(proxy);
}

struct pw_stream *pw_stream_new(struct pw_core *core, const char *name, struct pw_properties *props) {
    RESOLVE(struct pw_stream *, pw_stream_new, struct pw_core *, const char *, struct pw_properties *);
    return real_pw_stream_new ? real_pw_stream_new(core, name, props) : NULL;
}

struct pw_stream *pw_stream_new_simple(struct pw_loop *loop, const char *name, struct pw_properties *props, const struct pw_stream_events *events, void *data) {
    RESOLVE(struct pw_stream *, pw_stream_new_simple, struct pw_loop *, const char *, struct pw_properties *, const struct pw_stream_events *, void *);
    return real_pw_stream_new_simple ? real_pw_stream_new_simple(loop, name, props, events, data) : NULL;
}

void pw_stream_destroy(struct pw_stream *stream) {
    RESOLVE(void, pw_stream_destroy, struct pw_stream *);
    if (real_pw_stream_destroy) real_pw_stream_destroy(stream);
}

void pw_stream_add_listener(struct pw_stream *stream, struct spa_hook *listener, const struct pw_stream_events *events, void *data) {
    RESOLVE(void, pw_stream_add_listener, struct pw_stream *, struct spa_hook *, const struct pw_stream_events *, void *);
    if (real_pw_stream_add_listener) real_pw_stream_add_listener(stream, listener, events, data);
}

int pw_stream_disconnect(struct pw_stream *stream) {
    RESOLVE(int, pw_stream_disconnect, struct pw_stream *);
    return real_pw_stream_disconnect ? real_pw_stream_disconnect(stream) : -1;
}

enum pw_stream_state pw_stream_get_state(struct pw_stream *stream, const char **error) {
    RESOLVE(enum pw_stream_state, pw_stream_get_state, struct pw_stream *, const char **);
    return real_pw_stream_get_state ? real_pw_stream_get_state(stream, error) : PW_STREAM_STATE_ERROR;
}

const char *pw_stream_state_as_string(enum pw_stream_state state) {
    RESOLVE(const char *, pw_stream_state_as_string, enum pw_stream_state);
    return real_pw_stream_state_as_string ? real_pw_stream_state_as_string(state) : "unknown";
}

struct pw_buffer *pw_stream_dequeue_buffer(struct pw_stream *stream) {
    RESOLVE(struct pw_buffer *, pw_stream_dequeue_buffer, struct pw_stream *);
    return real_pw_stream_dequeue_buffer ? real_pw_stream_dequeue_buffer(stream) : NULL;
}

int pw_stream_queue_buffer(struct pw_stream *stream, struct pw_buffer *buffer) {
    RESOLVE(int, pw_stream_queue_buffer, struct pw_stream *, struct pw_buffer *);
    return real_pw_stream_queue_buffer ? real_pw_stream_queue_buffer(stream, buffer) : -1;
}

int pw_stream_set_active(struct pw_stream *stream, bool active) {
    RESOLVE(int, pw_stream_set_active, struct pw_stream *, bool);
    return real_pw_stream_set_active ? real_pw_stream_set_active(stream, active) : -1;
}

struct pw_thread_loop *pw_thread_loop_new(const char *name, const struct spa_dict *props) {
    RESOLVE(struct pw_thread_loop *, pw_thread_loop_new, const char *, const struct spa_dict *);
    return real_pw_thread_loop_new ? real_pw_thread_loop_new(name, props) : NULL;
}

void pw_thread_loop_destroy(struct pw_thread_loop *loop) {
    RESOLVE(void, pw_thread_loop_destroy, struct pw_thread_loop *);
    if (real_pw_thread_loop_destroy) real_pw_thread_loop_destroy(loop);
}

struct pw_loop *pw_thread_loop_get_loop(struct pw_thread_loop *loop) {
    RESOLVE(struct pw_loop *, pw_thread_loop_get_loop, struct pw_thread_loop *);
    return real_pw_thread_loop_get_loop ? real_pw_thread_loop_get_loop(loop) : NULL;
}

int pw_thread_loop_start(struct pw_thread_loop *loop) {
    RESOLVE(int, pw_thread_loop_start, struct pw_thread_loop *);
    return real_pw_thread_loop_start ? real_pw_thread_loop_start(loop) : -1;
}

void pw_thread_loop_stop(struct pw_thread_loop *loop) {
    RESOLVE(void, pw_thread_loop_stop, struct pw_thread_loop *);
    if (real_pw_thread_loop_stop) real_pw_thread_loop_stop(loop);
}

void pw_thread_loop_lock(struct pw_thread_loop *loop) {
    RESOLVE(void, pw_thread_loop_lock, struct pw_thread_loop *);
    if (real_pw_thread_loop_lock) real_pw_thread_loop_lock(loop);
}

void pw_thread_loop_unlock(struct pw_thread_loop *loop) {
    RESOLVE(void, pw_thread_loop_unlock, struct pw_thread_loop *);
    if (real_pw_thread_loop_unlock) real_pw_thread_loop_unlock(loop);
}

void pw_thread_loop_signal(struct pw_thread_loop *loop, bool wait_for_accept) {
    RESOLVE(void, pw_thread_loop_signal, struct pw_thread_loop *, bool);
    if (real_pw_thread_loop_signal) real_pw_thread_loop_signal(loop, wait_for_accept);
}

int pw_thread_loop_timed_wait(struct pw_thread_loop *loop, int wait_max_sec) {
    RESOLVE(int, pw_thread_loop_timed_wait, struct pw_thread_loop *, int);
    return real_pw_thread_loop_timed_wait ? real_pw_thread_loop_timed_wait(loop, wait_max_sec) : -1;
}

int pw_thread_loop_get_time(struct pw_thread_loop *loop, struct timespec *abstime, int64_t timeout) {
    RESOLVE(int, pw_thread_loop_get_time, struct pw_thread_loop *, struct timespec *, int64_t);
    return real_pw_thread_loop_get_time ? real_pw_thread_loop_get_time(loop, abstime, timeout) : -1;
}

int pw_thread_loop_timed_wait_full(struct pw_thread_loop *loop, const struct timespec *abstime) {
    RESOLVE(int, pw_thread_loop_timed_wait_full, struct pw_thread_loop *, const struct timespec *);
    return real_pw_thread_loop_timed_wait_full ? real_pw_thread_loop_timed_wait_full(loop, abstime) : -1;
}

struct pw_main_loop *pw_main_loop_new(const struct spa_dict *props) {
    RESOLVE(struct pw_main_loop *, pw_main_loop_new, const struct spa_dict *);
    return real_pw_main_loop_new ? real_pw_main_loop_new(props) : NULL;
}

void pw_main_loop_destroy(struct pw_main_loop *loop) {
    RESOLVE(void, pw_main_loop_destroy, struct pw_main_loop *);
    if (real_pw_main_loop_destroy) real_pw_main_loop_destroy(loop);
}

struct pw_loop *pw_main_loop_get_loop(struct pw_main_loop *loop) {
    RESOLVE(struct pw_loop *, pw_main_loop_get_loop, struct pw_main_loop *);
    return real_pw_main_loop_get_loop ? real_pw_main_loop_get_loop(loop) : NULL;
}

int pw_main_loop_run(struct pw_main_loop *loop) {
    RESOLVE(int, pw_main_loop_run, struct pw_main_loop *);
    return real_pw_main_loop_run ? real_pw_main_loop_run(loop) : -1;
}

int pw_main_loop_quit(struct pw_main_loop *loop) {
    RESOLVE(int, pw_main_loop_quit, struct pw_main_loop *);
    return real_pw_main_loop_quit ? real_pw_main_loop_quit(loop) : -1;
}
