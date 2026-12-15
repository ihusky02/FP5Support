/*
 * libfp5_hwc_mesa.so - Hardware-accelerated Wayland presentation driver shim
 *                      for Fairphone 5 Sailfish OS (FP5-AppSupport / Waydroid)
 *
 * Preloaded ONLY into vendor.hwcomposer-2-1 (via init.waydroid.rc):
 *
 * 1. Split EGL stack:
 *    Overrides ro.hardware.egl -> "mesa" exclusively inside vendor.hwcomposer-2-1.
 *    This lets SurfaceFlinger RenderEngine and all Android OpenGL ES apps run on
 *    Google ANGLE over Adreno 643L Turnip Vulkan (ro.hardware.egl=angle: ~900 ms
 *    boot shader cache, ~44 MB flat SurfaceFlinger PSS with zero memory leak,
 *    1 ms GPU frame time), while avoiding libGLESv2_angle.so's egl::Image::onDestroy
 *    crash in Waydroid hwcomposer.
 *
 * 2. Direct multi-threaded ARMv8 NEON dmabuf -> wl_shm blitter:
 *    Interposes gralloc_handler::gralloc_handler(display*) to replace the slow
 *    llvmpipe egl_render_to_pixels / single-threaded Normal-NC readback path with
 *    a cached (fd, st_ino) dmabuf mmap() + DMA_BUF_IOCTL_SYNC + 4-thread parallel
 *    ARMv8 NEON vqtbl1q_u8 RGBA8888->BGRA8888 blitter.
 *    Requires zero binary patches to Waydroid's hwcomposer.waydroid.so.
 *
 * 3. Hardware-timestamped Wayland touch input & anti-burst velocity filter:
 *    Interposes wl_proxy_add_listener() for "wl_touch" and clock_gettime() so
 *    Waydroid's touch_handle_down/motion/up use Sailfish OS Lipstick's real
 *    hardware millisecond timestamps (uint32_t time from goodix_ts) instead of
 *    calling clock_gettime() while draining socket bursts (which stamped queued
 *    samples 6-80 us apart and caused Android VelocityTracker to explode into
 *    uncontrollable max-speed flings on a light finger brush).
 *
 * 4. Sailfish OS Lipstick qt_extended_surface close integration:
 *    Lipstick exposes wl_shell + qt_surface_extension (not xdg_wm_base), so
 *    closing an Android app card in Sailfish OS sends qt_extended_surface::close
 *    instead of xdg_toplevel::close. Waydroid's hwcomposer never bound
 *    qt_surface_extension, leaving Android apps running with audio/video playing
 *    after their Sailfish OS card was closed. We bind qt_surface_extension,
 *    attach qt_extended_surface to each Waydroid window surface, and on close
 *    notify fp5-appsupport-notifd (/run/fp5-appsupport/poke.sock -> CLOSE_APP)
 *    to cleanly close the window and stop the Android app & active media.
 *
 * Build (cross-compiled against Android 13 Bionic libc.so & libdl.so):
 *   aarch64-linux-gnu-gcc -shared -fPIC -O3 -mno-outline-atomics -Wall -Wextra \
 *       -nostdlib -nodefaultlibs -Wl,-soname,libfp5_hwc_mesa.so -Wl,--allow-shlib-undefined \
 *       fp5_hwc_mesa_egl.c -L<bionic_dir> -lc -ldl -o libfp5_hwc_mesa.so
 */

#include <stdint.h>
#include <stddef.h>
#include <arm_neon.h>

#define RTLD_NEXT   ((void *)-1L)
#define RTLD_LAZY   0x00001
#define RTLD_NOLOAD 0x00004
#define PROT_READ   1
#define MAP_SHARED 1
#define MAP_FAILED ((void *)-1L)

/* Linux <linux/dma-buf.h> */
#define DMA_BUF_SYNC_READ  (1ULL << 0)
#define DMA_BUF_SYNC_START (0ULL << 2)
#define DMA_BUF_SYNC_END   (1ULL << 2)
#define DMA_BUF_IOCTL_SYNC 0x40086200UL

struct dma_buf_sync {
    uint64_t flags;
};

/* Linux aarch64 asm-generic struct stat (identical in Bionic & Linux ABI, 128 bytes) */
struct linux_aarch64_stat {
    uint64_t st_dev;
    uint64_t st_ino;
    uint32_t st_mode;
    uint32_t st_nlink;
    uint32_t st_uid;
    uint32_t st_gid;
    uint64_t st_rdev;
    uint64_t __pad1;
    int64_t  st_size;
    int32_t  st_blksize;
    int32_t  __pad2;
    int64_t  st_blocks;
    int64_t  st_atime_sec;
    int64_t  st_atime_nsec;
    int64_t  st_mtime_sec;
    int64_t  st_mtime_nsec;
    int64_t  st_ctime_sec;
    int64_t  st_ctime_nsec;
    uint32_t __unused[2];
};

struct native_handle {
    int version;
    int numFds;
    int numInts;
    int data[1];
};

/* Waydroid hwcomposer struct buffer (verified against hwcomposer.waydroid.so) */
struct waydroid_buffer {
    void *wl_buffer;                   /* +0x00 */
    const struct native_handle *handle;/* +0x08 */
    uint32_t height;                   /* +0x10 */
    uint32_t width;                    /* +0x14 */
    uint32_t pixel_stride;             /* +0x18 */
    uint32_t format;                   /* +0x1c */
    uint8_t  is_shm;                   /* +0x20 */
    uint8_t  _pad[7];                  /* +0x21 */
    void    *shm_data;                 /* +0x28 */
    uint32_t size;                     /* +0x30 */
};

/* Oversized 64-byte opaque buffers for Bionic LP64 pthread primitives */
typedef struct { uint64_t opaque[8]; } bionic_mutex_t;
typedef struct { uint64_t opaque[8]; } bionic_cond_t;

extern void *dlopen(const char *filename, int flags);
extern void *dlsym(void *handle, const char *symbol);
extern void *mmap(void *addr, size_t length, int prot, int flags, int fd, long offset);
extern int munmap(void *addr, size_t length);
extern int fstat(int fd, struct linux_aarch64_stat *st);
extern int ioctl(int fd, unsigned long request, ...);
extern int pthread_create(uint64_t *thread, const void *attr, void *(*start_routine)(void *), void *arg);
extern int pthread_mutex_init(bionic_mutex_t *mutex, const void *attr);
extern int pthread_mutex_lock(bionic_mutex_t *mutex);
extern int pthread_mutex_unlock(bionic_mutex_t *mutex);
extern int pthread_cond_init(bionic_cond_t *cond, const void *attr);
extern int pthread_cond_wait(bionic_cond_t *cond, bionic_mutex_t *mutex);
extern int pthread_cond_broadcast(bionic_cond_t *cond);
extern int socket(int domain, int type, int protocol);
extern int connect(int sockfd, const void *addr, uint32_t addrlen);
extern long write(int fd, const void *buf, size_t count);
extern int close(int fd);

static int str_eq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        if (*a != *b) return 0;
        a++;
        b++;
    }
    return *a == *b;
}

/* ============================================================================
 * 1. Per-process ro.hardware.egl -> "mesa" override for vendor.hwcomposer-2-1
 * ============================================================================ */

static const int kFakeEglProp = 0x46503545;

const void *__system_property_find(const char *name) {
    if (str_eq(name, "ro.hardware.egl")) {
        return &kFakeEglProp;
    }
    typedef const void *(*fn_t)(const char *);
    static fn_t real_fn = 0;
    if (!real_fn) {
        real_fn = (fn_t)dlsym(RTLD_NEXT, "__system_property_find");
    }
    return real_fn ? real_fn(name) : 0;
}

void __system_property_read_callback(
    const void *pi,
    void (*callback)(void *cookie, const char *name, const char *value, uint32_t serial),
    void *cookie)
{
    if (pi == &kFakeEglProp) {
        if (callback) {
            callback(cookie, "ro.hardware.egl", "mesa", 1);
        }
        return;
    }
    typedef void (*fn_t)(const void *, void (*)(void *, const char *, const char *, uint32_t), void *);
    static fn_t real_fn = 0;
    if (!real_fn) {
        real_fn = (fn_t)dlsym(RTLD_NEXT, "__system_property_read_callback");
    }
    if (real_fn) {
        real_fn(pi, callback, cookie);
    }
}

int __system_property_get(const char *name, char *value) {
    if (str_eq(name, "ro.hardware.egl") && value) {
        value[0] = 'm';
        value[1] = 'e';
        value[2] = 's';
        value[3] = 'a';
        value[4] = '\0';
        return 4;
    }
    typedef int (*fn_t)(const char *, char *);
    static fn_t real_fn = 0;
    if (!real_fn) {
        real_fn = (fn_t)dlsym(RTLD_NEXT, "__system_property_get");
    }
    return real_fn ? real_fn(name, value) : 0;
}

/* ============================================================================
 * 2. Cached (fd, st_ino) dmabuf mmap() table
 * ============================================================================ */

#define CACHE_SLOTS 16

struct mmap_slot {
    int fd;
    uint64_t ino;
    void *addr;
    size_t size;
    uint32_t stamp;
};

static volatile int g_cache_lock = 0;
static struct mmap_slot g_cache[CACHE_SLOTS];
static uint32_t g_stamp = 1;

static void cache_spin_lock(void) {
    while (__sync_lock_test_and_set(&g_cache_lock, 1)) {
        __asm__ volatile("yield" ::: "memory");
    }
}

static void cache_spin_unlock(void) {
    __sync_lock_release(&g_cache_lock);
}

static void *get_dmabuf_mapping(int fd, size_t min_bytes) {
    struct linux_aarch64_stat st;
    if (fd < 0 || fstat(fd, &st) != 0) {
        return 0;
    }
    if (st.st_size <= 0 || (size_t)st.st_size < min_bytes) {
        return 0;
    }

    uint64_t ino = st.st_ino;
    size_t sz = (size_t)st.st_size;
    void *ptr = 0;

    cache_spin_lock();
    for (int i = 0; i < CACHE_SLOTS; i++) {
        if (g_cache[i].addr && g_cache[i].fd == fd && g_cache[i].ino == ino && g_cache[i].size == sz) {
            ptr = g_cache[i].addr;
            g_cache[i].stamp = ++g_stamp;
            cache_spin_unlock();
            return ptr;
        }
    }
    cache_spin_unlock();

    ptr = mmap(0, sz, PROT_READ, MAP_SHARED, fd, 0);
    if (ptr == MAP_FAILED) {
        return 0;
    }

    void *evict_addr = 0;
    size_t evict_size = 0;

    cache_spin_lock();
    int idx = -1;
    for (int i = 0; i < CACHE_SLOTS; i++) {
        if (!g_cache[i].addr) { idx = i; break; }
    }
    if (idx < 0) {
        uint32_t min_s = 0xFFFFFFFFU;
        for (int i = 0; i < CACHE_SLOTS; i++) {
            if (g_cache[i].stamp < min_s) {
                min_s = g_cache[i].stamp;
                idx = i;
            }
        }
    }
    evict_addr = g_cache[idx].addr;
    evict_size = g_cache[idx].size;
    g_cache[idx].fd = fd;
    g_cache[idx].ino = ino;
    g_cache[idx].addr = ptr;
    g_cache[idx].size = sz;
    g_cache[idx].stamp = ++g_stamp;
    cache_spin_unlock();

    if (evict_addr) {
        munmap(evict_addr, evict_size);
    }
    return ptr;
}

/* ============================================================================
 * 3. 6-thread parallel ARMv8 NEON TBL RGBA8888 -> BGRA8888 blitter
 * ============================================================================ */

#define BLIT_THREADS 4
#define WORKER_COUNT (BLIT_THREADS - 1)
#define ROW_CHUNK    64

struct blit_job {
    const uint8_t *src;
    uint8_t       *dst;
    uint32_t       width;
    uint32_t       height;
    uint32_t       src_stride_bytes;
    uint32_t       dst_stride_bytes;
};

static bionic_mutex_t g_pool_mtx;
static bionic_cond_t  g_pool_cond;
static bionic_cond_t  g_done_cond;
static int            g_pool_ready = 0;
static uint32_t       g_job_gen = 0;
static int            g_workers_remaining = 0;
static volatile uint32_t g_next_row = 0;
static struct blit_job g_job;

static void blit_band_neon(const struct blit_job *job, uint32_t y_start, uint32_t y_end) {
    static const uint8_t kSwizzle[16] = {
        2, 1, 0, 3,  6, 5, 4, 7,  10, 9, 8, 11,  14, 13, 12, 15
    };
    const uint8x16_t tbl = vld1q_u8(kSwizzle);
    const uint32_t w = job->width;
    const uint32_t src_stride = job->src_stride_bytes;
    const uint32_t dst_stride = job->dst_stride_bytes;
    const uint32_t w16 = w & ~15U; /* 16 pixels = 64 bytes per iteration */

    for (uint32_t y = y_start; y < y_end; y++) {
        const uint8_t *s = job->src + (size_t)y * src_stride;
        uint8_t *d = job->dst + (size_t)y * dst_stride;
        uint32_t x = 0;

        for (; x < w16; x += 16) {
            uint8x16_t p0 = vld1q_u8(s);
            uint8x16_t p1 = vld1q_u8(s + 16);
            uint8x16_t p2 = vld1q_u8(s + 32);
            uint8x16_t p3 = vld1q_u8(s + 48);
            s += 64;

            p0 = vqtbl1q_u8(p0, tbl);
            p1 = vqtbl1q_u8(p1, tbl);
            p2 = vqtbl1q_u8(p2, tbl);
            p3 = vqtbl1q_u8(p3, tbl);

            vst1q_u8(d, p0);
            vst1q_u8(d + 16, p1);
            vst1q_u8(d + 32, p2);
            vst1q_u8(d + 48, p3);
            d += 64;
        }

        for (; x < w; x++) {
            uint8_t r = s[0], g = s[1], b = s[2], a = s[3];
            d[0] = b; d[1] = g; d[2] = r; d[3] = a;
            s += 4;
            d += 4;
        }
    }
}

static void blit_steal_chunks(const struct blit_job *job) {
    const uint32_t h = job->height;
    for (;;) {
        uint32_t y0 = __sync_fetch_and_add(&g_next_row, ROW_CHUNK);
        if (y0 >= h) break;
        uint32_t y1 = y0 + ROW_CHUNK;
        if (y1 > h) y1 = h;
        blit_band_neon(job, y0, y1);
    }
}

static void *blit_worker(void *arg) {
    (void)arg;
    uint32_t my_gen = 0;

    for (;;) {
        pthread_mutex_lock(&g_pool_mtx);
        while (g_job_gen == my_gen) {
            pthread_cond_wait(&g_pool_cond, &g_pool_mtx);
        }
        my_gen = g_job_gen;
        struct blit_job job = g_job;
        pthread_mutex_unlock(&g_pool_mtx);

        blit_steal_chunks(&job);

        pthread_mutex_lock(&g_pool_mtx);
        if (--g_workers_remaining == 0) {
            pthread_cond_broadcast(&g_done_cond);
        }
        pthread_mutex_unlock(&g_pool_mtx);
    }
    return 0;
}

static void ensure_pool_init(void) {
    if (g_pool_ready) return;
    pthread_mutex_init(&g_pool_mtx, 0);
    pthread_cond_init(&g_pool_cond, 0);
    pthread_cond_init(&g_done_cond, 0);
    for (uint32_t i = 1; i <= WORKER_COUNT; i++) {
        uint64_t th = 0;
        pthread_create(&th, 0, blit_worker, (void *)(uintptr_t)i);
    }
    g_pool_ready = 1;
}

typedef void (*update_shm_fn_t)(void *display, struct waydroid_buffer *buf);
static update_shm_fn_t g_orig_update_shm = 0;

static void fp5_fast_update_shm_buffer(void *display, struct waydroid_buffer *buf) {
    if (!buf || !buf->handle || !buf->shm_data || buf->handle->numFds < 1 || buf->width == 0 || buf->height == 0) {
        if (g_orig_update_shm) g_orig_update_shm(display, buf);
        return;
    }

    int fd = buf->handle->data[0];
    uint32_t src_stride_bytes = buf->pixel_stride * 4U;
    uint32_t dst_stride_bytes = buf->width * 4U;
    size_t min_bytes = (size_t)src_stride_bytes * (size_t)buf->height;

    const uint8_t *src = (const uint8_t *)get_dmabuf_mapping(fd, min_bytes);
    if (!src) {
        if (g_orig_update_shm) g_orig_update_shm(display, buf);
        return;
    }

    struct dma_buf_sync sync_start = { DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ };
    ioctl(fd, DMA_BUF_IOCTL_SYNC, &sync_start);

    struct blit_job job;
    job.src = src;
    job.dst = (uint8_t *)buf->shm_data;
    job.width = buf->width;
    job.height = buf->height;
    job.src_stride_bytes = src_stride_bytes;
    job.dst_stride_bytes = dst_stride_bytes;

    if (buf->height >= 256) {
        ensure_pool_init();

        pthread_mutex_lock(&g_pool_mtx);
        g_job = job;
        g_next_row = 0;
        g_workers_remaining = WORKER_COUNT;
        g_job_gen++;
        pthread_cond_broadcast(&g_pool_cond);
        pthread_mutex_unlock(&g_pool_mtx);

        /* Main thread steals 64-row chunks concurrently with worker threads */
        blit_steal_chunks(&job);

        pthread_mutex_lock(&g_pool_mtx);
        while (g_workers_remaining > 0) {
            pthread_cond_wait(&g_done_cond, &g_pool_mtx);
        }
        pthread_mutex_unlock(&g_pool_mtx);
    } else {
        /* Tiny buffers (cursors / icons / navbars): copy directly on caller thread */
        blit_band_neon(&job, 0, job.height);
    }

    struct dma_buf_sync sync_end = { DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ };
    ioctl(fd, DMA_BUF_IOCTL_SYNC, &sync_end);
}

/* Interpose gralloc_handler::gralloc_handler(display*) (C1) and forward to C2 inside hwcomposer */
void _ZN15gralloc_handlerC1EP7display(void *self, void *display) {
    typedef void (*ctor_fn_t)(void *, void *);
    static ctor_fn_t real_ctor = 0;
    if (!real_ctor) {
        void *hwc = dlopen("/vendor/lib64/hw/hwcomposer.waydroid.so", RTLD_LAZY | RTLD_NOLOAD);
        if (hwc) {
            real_ctor = (ctor_fn_t)dlsym(hwc, "_ZN15gralloc_handlerC2EP7display");
        }
        if (!real_ctor) {
            real_ctor = (ctor_fn_t)dlsym(RTLD_NEXT, "_ZN15gralloc_handlerC2EP7display");
        }
    }
    if (real_ctor) {
        real_ctor(self, display);
    }
    if (self) {
        void **slots = (void **)self;
        g_orig_update_shm = (update_shm_fn_t)slots[2];
        slots[2] = (void *)&fp5_fast_update_shm_buffer;
    }
}

/* ============================================================================
 * 4. Hardware-timestamped wl_touch input & anti-burst VelocityTracker fix
 * ============================================================================ */

#define CLOCK_MONOTONIC 1

struct linux_timespec {
    int64_t tv_sec;
    int64_t tv_nsec;
};

struct fp5_wl_touch_listener {
    void (*down)(void *data, void *wl_touch, uint32_t serial, uint32_t time,
                 void *surface, int32_t id, int32_t x, int32_t y);
    void (*up)(void *data, void *wl_touch, uint32_t serial, uint32_t time,
               int32_t id);
    void (*motion)(void *data, void *wl_touch, uint32_t time,
                   int32_t id, int32_t x, int32_t y);
    void (*frame)(void *data, void *wl_touch);
    void (*cancel)(void *data, void *wl_touch);
    void (*shape)(void *data, void *wl_touch, int32_t id, int32_t major, int32_t minor);
    void (*orientation)(void *data, void *wl_touch, int32_t id, int32_t orientation);
};

typedef int (*clock_gettime_fn_t)(int, struct linux_timespec *);
static clock_gettime_fn_t g_real_clock_gettime = 0;

static volatile uint64_t      g_override_tpidr = 0;
static struct linux_timespec  g_override_ts    = { 0, 0 };

static struct fp5_wl_touch_listener g_orig_touch;
static int      g_active_fingers     = 0;
static int      g_anchor_valid       = 0;
static uint32_t g_wl_anchor_ms       = 0;
static int64_t  g_mono_anchor_ns     = 0;
static int64_t  g_last_ev_ns         = 0;
static int32_t  g_last_motion_id     = -1;

/* Pending coalesced motion for burst samples arriving < 4 ms apart */
static int      g_has_pending        = 0;
static void    *g_pending_data       = 0;
static void    *g_pending_touch      = 0;
static uint32_t g_pending_time       = 0;
static int32_t  g_pending_id         = -1;
static int32_t  g_pending_x          = 0;
static int32_t  g_pending_y          = 0;

static inline uint64_t get_tpidr_el0(void) {
    uint64_t v;
    __asm__ volatile("mrs %0, tpidr_el0" : "=r"(v));
    return v;
}

static int64_t real_monotonic_ns(void) {
    if (!g_real_clock_gettime) {
        g_real_clock_gettime = (clock_gettime_fn_t)dlsym(RTLD_NEXT, "clock_gettime");
    }
    struct linux_timespec ts = { 0, 0 };
    if (g_real_clock_gettime) {
        g_real_clock_gettime(CLOCK_MONOTONIC, &ts);
    }
    return ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

int clock_gettime(int clk_id, struct linux_timespec *tp) {
    if (clk_id == CLOCK_MONOTONIC && tp && g_override_tpidr != 0 &&
        g_override_tpidr == get_tpidr_el0()) {
        *tp = g_override_ts;
        return 0;
    }
    if (!g_real_clock_gettime) {
        g_real_clock_gettime = (clock_gettime_fn_t)dlsym(RTLD_NEXT, "clock_gettime");
    }
    return g_real_clock_gettime ? g_real_clock_gettime(clk_id, tp) : -1;
}

static void set_override_ns(int64_t ns) {
    g_override_ts.tv_sec  = ns / 1000000000LL;
    g_override_ts.tv_nsec = ns % 1000000000LL;
    if (g_override_ts.tv_nsec < 0) {
        g_override_ts.tv_sec -= 1;
        g_override_ts.tv_nsec += 1000000000LL;
    }
    __sync_synchronize();
    g_override_tpidr = get_tpidr_el0();
}

static void clear_override_ns(void) {
    g_override_tpidr = 0;
    __sync_synchronize();
}

static int64_t map_wl_time_ns(uint32_t wl_time_ms, int64_t now_ns) {
    if (!g_anchor_valid) {
        g_wl_anchor_ms = wl_time_ms;
        g_mono_anchor_ns = now_ns;
        g_anchor_valid = 1;
        return now_ns;
    }
    int32_t delta_ms = (int32_t)(wl_time_ms - g_wl_anchor_ms);
    if (delta_ms < -500 || delta_ms > 60000) {
        g_wl_anchor_ms = wl_time_ms;
        g_mono_anchor_ns = now_ns;
        return now_ns;
    }
    int64_t ev_ns = g_mono_anchor_ns + (int64_t)delta_ms * 1000000LL;
    /* Keep anchor smoothly aligned if compositor timestamp leads wall monotonic clock */
    if (ev_ns > now_ns) {
        g_mono_anchor_ns -= (ev_ns - now_ns);
        ev_ns = now_ns;
    }
    /* Guard against overly stale timestamps (> 250 ms behind wall clock) */
    if (now_ns - ev_ns > 250000000LL) {
        g_wl_anchor_ms = wl_time_ms;
        g_mono_anchor_ns = now_ns;
        ev_ns = now_ns;
    }
    return ev_ns;
}

static void fp5_touch_down(void *data, void *wl_touch, uint32_t serial, uint32_t time,
                           void *surface, int32_t id, int32_t x, int32_t y) {
    int64_t now_ns = real_monotonic_ns();
    if (g_active_fingers <= 0 || !g_anchor_valid || (now_ns - g_last_ev_ns) > 500000000LL) {
        g_wl_anchor_ms = time;
        g_mono_anchor_ns = now_ns;
        g_anchor_valid = 1;
        g_active_fingers = 0;
        g_has_pending = 0;
    }
    int64_t ev_ns = map_wl_time_ns(time, now_ns);
    if (ev_ns <= g_last_ev_ns) {
        ev_ns = (now_ns > g_last_ev_ns) ? now_ns : (g_last_ev_ns + 100000LL);
    }
    g_active_fingers++;
    g_last_ev_ns = ev_ns;
    g_last_motion_id = -1;

    if (g_orig_touch.down) {
        set_override_ns(ev_ns);
        g_orig_touch.down(data, wl_touch, serial, time, surface, id, x, y);
        clear_override_ns();
    }
}

static void fp5_touch_motion(void *data, void *wl_touch, uint32_t time,
                             int32_t id, int32_t x, int32_t y) {
    int64_t now_ns = real_monotonic_ns();
    int64_t ev_ns = map_wl_time_ns(time, now_ns);

    /* Coalesce sub-4ms socket-burst motion samples for the same finger so
     * Android VelocityTracker never divides by dt = 0.006 ms and triggers
     * an uncontrollable max-velocity fling on a light brush. */
    if (id == g_last_motion_id && ev_ns < g_last_ev_ns + 4000000LL) {
        g_has_pending   = 1;
        g_pending_data  = data;
        g_pending_touch = wl_touch;
        g_pending_time  = time;
        g_pending_id    = id;
        g_pending_x     = x;
        g_pending_y     = y;
        return;
    }

    if (ev_ns <= g_last_ev_ns) {
        ev_ns = g_last_ev_ns + 4000000LL;
        if (ev_ns > now_ns) ev_ns = now_ns;
        if (ev_ns <= g_last_ev_ns) ev_ns = g_last_ev_ns + 100000LL;
    }

    g_has_pending = 0;
    g_last_ev_ns = ev_ns;
    g_last_motion_id = id;

    if (g_orig_touch.motion) {
        set_override_ns(ev_ns);
        g_orig_touch.motion(data, wl_touch, time, id, x, y);
        clear_override_ns();
    }
}

static void fp5_touch_up(void *data, void *wl_touch, uint32_t serial, uint32_t time,
                         int32_t id) {
    int64_t now_ns = real_monotonic_ns();
    int64_t ev_ns = map_wl_time_ns(time, now_ns);

    /* If we coalesced a recent motion sample for this finger and enough time
     * (>= 4 ms) has passed since the last emitted sample, emit the final
     * finger position cleanly before UP so taps/drags stay exact. */
    if (g_has_pending && g_pending_id == id) {
        int64_t p_ns = (ev_ns >= g_last_ev_ns + 4000000LL) ? ev_ns : now_ns;
        if (p_ns >= g_last_ev_ns + 4000000LL && g_orig_touch.motion) {
            g_last_ev_ns = p_ns;
            set_override_ns(p_ns);
            g_orig_touch.motion(g_pending_data, g_pending_touch, g_pending_time,
                                g_pending_id, g_pending_x, g_pending_y);
            clear_override_ns();
        }
        g_has_pending = 0;
    }

    if (ev_ns <= g_last_ev_ns) {
        ev_ns = (now_ns > g_last_ev_ns) ? now_ns : (g_last_ev_ns + 100000LL);
    }
    g_last_ev_ns = ev_ns;
    if (g_active_fingers > 0) g_active_fingers--;
    if (g_active_fingers == 0) g_last_motion_id = -1;

    if (g_orig_touch.up) {
        set_override_ns(ev_ns);
        g_orig_touch.up(data, wl_touch, serial, time, id);
        clear_override_ns();
    }
}

static void fp5_touch_frame(void *data, void *wl_touch) {
    if (g_orig_touch.frame) {
        g_orig_touch.frame(data, wl_touch);
    }
}

static void fp5_touch_cancel(void *data, void *wl_touch) {
    g_active_fingers = 0;
    g_has_pending = 0;
    g_last_motion_id = -1;
    if (g_orig_touch.cancel) {
        g_orig_touch.cancel(data, wl_touch);
    }
}

static void fp5_touch_shape(void *data, void *wl_touch, int32_t id, int32_t major, int32_t minor) {
    if (g_orig_touch.shape) {
        g_orig_touch.shape(data, wl_touch, id, major, minor);
    }
}

static void fp5_touch_orientation(void *data, void *wl_touch, int32_t id, int32_t orientation) {
    if (g_orig_touch.orientation) {
        g_orig_touch.orientation(data, wl_touch, id, orientation);
    }
}

static struct fp5_wl_touch_listener g_wrapped_touch = {
    fp5_touch_down,
    fp5_touch_up,
    fp5_touch_motion,
    fp5_touch_frame,
    fp5_touch_cancel,
    fp5_touch_shape,
    fp5_touch_orientation
};

/* ============================================================================
 * 5. Sailfish OS Lipstick qt_surface_extension / qt_extended_surface close
 * ============================================================================ */

#define FP5_AF_UNIX       1
#define FP5_SOCK_STREAM   1
#define FP5_SOCK_NONBLOCK 0x800
#define FP5_SOCK_CLOEXEC  0x80000

struct linux_sockaddr_un {
    uint16_t sun_family;
    char     sun_path[108];
};

struct fp5_wl_message {
    const char *name;
    const char *signature;
    const struct fp5_wl_interface **types;
};

struct fp5_wl_interface {
    const char *name;
    int version;
    int method_count;
    const struct fp5_wl_message *methods;
    int event_count;
    const struct fp5_wl_message *events;
};

struct fp5_wl_registry_listener {
    void (*global)(void *data, void *wl_registry, uint32_t name,
                   const char *interface, uint32_t version);
    void (*global_remove)(void *data, void *wl_registry, uint32_t name);
};

struct fp5_qt_extended_surface_listener {
    void (*onscreen_visibility)(void *data, void *ext_surf, int32_t visibility);
    void (*set_generic_property)(void *data, void *ext_surf, const char *name, void *value);
    void (*close)(void *data, void *ext_surf);
};

typedef int (*wl_add_listener_fn_t)(void *, void (**)(void), void *);
typedef void (*wl_proxy_destroy_fn_t)(void *);
typedef void *(*wl_marshal_ctor_fn_t)(void *, uint32_t, const void *, ...);
typedef void *(*wl_marshal_ctor_ver_fn_t)(void *, uint32_t, const void *, uint32_t, ...);

static wl_add_listener_fn_t     g_real_wl_add_listener     = 0;
static wl_proxy_destroy_fn_t    g_real_wl_proxy_destroy    = 0;
static wl_marshal_ctor_fn_t     g_real_wl_marshal_ctor     = 0;
static wl_marshal_ctor_ver_fn_t g_real_wl_marshal_ctor_ver = 0;

static void *resolve_hwc_sym(const char *name) {
    void *sym = 0;
    void *hwc = dlopen("/vendor/lib64/hw/hwcomposer.waydroid.so", RTLD_LAZY | RTLD_NOLOAD);
    if (hwc) {
        sym = dlsym(hwc, name);
    }
    if (!sym) {
        sym = dlsym(RTLD_NEXT, name);
    }
    return sym;
}

static const struct fp5_wl_interface *kNullTypes[2] = { 0, 0 };

static const struct fp5_wl_message kQtExtSurfaceRequests[5] = {
    { "update_generic_property",      "sa", kNullTypes },
    { "set_content_orientation_mask", "i",  kNullTypes },
    { "set_window_flags",             "i",  kNullTypes },
    { "raise",                        "",   kNullTypes },
    { "lower",                        "",   kNullTypes },
};

static const struct fp5_wl_message kQtExtSurfaceEvents[3] = {
    { "onscreen_visibility",  "i",  kNullTypes },
    { "set_generic_property", "sa", kNullTypes },
    { "close",                "",   kNullTypes },
};

static const struct fp5_wl_interface kQtExtSurfaceInterface = {
    "qt_extended_surface", 1,
    5, kQtExtSurfaceRequests,
    3, kQtExtSurfaceEvents,
};

static const struct fp5_wl_interface *g_get_ext_types[2] = {
    &kQtExtSurfaceInterface,
    0, /* populated with &wl_surface_interface from live wl_surface proxy */
};

static const struct fp5_wl_message kQtSurfaceExtRequests[1] = {
    { "get_extended_surface", "no", g_get_ext_types },
};

static const struct fp5_wl_interface kQtSurfaceExtInterface = {
    "qt_surface_extension", 1,
    1, kQtSurfaceExtRequests,
    0, 0,
};

static struct fp5_wl_registry_listener g_orig_registry;
static void    *g_qt_surface_ext      = 0;
static uint32_t g_qt_surface_ext_name = 0;
static int64_t  g_last_close_req_ns   = 0;

#define EXT_SLOTS 16
struct ext_surface_slot {
    void *wl_surface;
    void *wl_shell_surface;
    void *ext_surface;
};

static volatile int g_ext_lock = 0;
static struct ext_surface_slot g_ext_slots[EXT_SLOTS];

static void ext_spin_lock(void) {
    while (__sync_lock_test_and_set(&g_ext_lock, 1)) {
        __asm__ volatile("yield" ::: "memory");
    }
}

static void ext_spin_unlock(void) {
    __sync_lock_release(&g_ext_lock);
}

static void notify_host_close_app(void) {
    int64_t now_ns = real_monotonic_ns();
    if (now_ns - g_last_close_req_ns < 250000000LL) {
        return;
    }
    g_last_close_req_ns = now_ns;

    int fd = socket(FP5_AF_UNIX, FP5_SOCK_STREAM | FP5_SOCK_NONBLOCK | FP5_SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return;
    }

    static const char kSockPath[] = "/run/fp5-appsupport/poke.sock";
    struct linux_sockaddr_un addr;
    addr.sun_family = FP5_AF_UNIX;
    size_t i = 0;
    for (; i < sizeof(kSockPath) && i < sizeof(addr.sun_path); i++) {
        addr.sun_path[i] = kSockPath[i];
    }
    for (; i < sizeof(addr.sun_path); i++) {
        addr.sun_path[i] = '\0';
    }

    uint32_t addrlen = (uint32_t)(offsetof(struct linux_sockaddr_un, sun_path) + sizeof(kSockPath));
    if (connect(fd, &addr, addrlen) == 0) {
        static const char kCmd[] = "CLOSE_APP\n";
        (void)write(fd, kCmd, sizeof(kCmd) - 1);
    }
    close(fd);
}

static void fp5_ext_onscreen_visibility(void *data, void *ext_surf, int32_t visibility) {
    (void)data;
    (void)ext_surf;
    (void)visibility;
}

static void fp5_ext_set_generic_property(void *data, void *ext_surf, const char *name, void *value) {
    (void)data;
    (void)ext_surf;
    (void)name;
    (void)value;
}

static void fp5_ext_close(void *data, void *ext_surf) {
    (void)data;
    (void)ext_surf;
    notify_host_close_app();
}

static struct fp5_qt_extended_surface_listener g_ext_surface_listener = {
    fp5_ext_onscreen_visibility,
    fp5_ext_set_generic_property,
    fp5_ext_close,
};

static void fp5_registry_global(void *data, void *wl_registry, uint32_t name,
                                const char *interface, uint32_t version) {
    if (g_orig_registry.global) {
        g_orig_registry.global(data, wl_registry, name, interface, version);
    }
    if (interface && str_eq(interface, "qt_surface_extension") && !g_qt_surface_ext) {
        if (!g_real_wl_marshal_ctor_ver) {
            g_real_wl_marshal_ctor_ver = (wl_marshal_ctor_ver_fn_t)resolve_hwc_sym(
                "wl_proxy_marshal_constructor_versioned");
        }
        if (g_real_wl_marshal_ctor_ver) {
            uint32_t ver = (version >= 1U) ? 1U : version;
            g_qt_surface_ext = g_real_wl_marshal_ctor_ver(
                wl_registry, 0U, &kQtSurfaceExtInterface, ver,
                name, kQtSurfaceExtInterface.name, ver, (void *)0);
            g_qt_surface_ext_name = name;
        }
    }
}

static void fp5_registry_global_remove(void *data, void *wl_registry, uint32_t name) {
    if (g_qt_surface_ext && name == g_qt_surface_ext_name) {
        g_qt_surface_ext = 0;
        g_qt_surface_ext_name = 0;
    }
    if (g_orig_registry.global_remove) {
        g_orig_registry.global_remove(data, wl_registry, name);
    }
}

static struct fp5_wl_registry_listener g_wrapped_registry = {
    fp5_registry_global,
    fp5_registry_global_remove,
};

static void attach_qt_extended_surface(void *wl_shell_surf, void *win_data) {
    if (!g_qt_surface_ext || !wl_shell_surf || !win_data) {
        return;
    }
    /* Waydroid struct window layout (verified in hwcomposer.waydroid.so):
     *   [1] (+0x08) = wl_shell_surface *
     *   [5] (+0x28) = wl_surface *
     * Validate both pointer match and wl_surface interface name before use. */
    void **w = (void **)win_data;
    if (w[1] != wl_shell_surf || !w[5]) {
        return;
    }
    void *wl_surf = w[5];
    const struct fp5_wl_interface *surf_iface = *(const struct fp5_wl_interface **)wl_surf;
    if (!surf_iface || !surf_iface->name || !str_eq(surf_iface->name, "wl_surface")) {
        return;
    }

    if (!g_real_wl_marshal_ctor) {
        g_real_wl_marshal_ctor = (wl_marshal_ctor_fn_t)resolve_hwc_sym("wl_proxy_marshal_constructor");
    }
    if (!g_real_wl_marshal_ctor || !g_real_wl_add_listener) {
        return;
    }

    g_get_ext_types[1] = surf_iface;
    void *ext_surf = g_real_wl_marshal_ctor(
        g_qt_surface_ext, 0U, &kQtExtSurfaceInterface, (void *)0, wl_surf);
    if (!ext_surf) {
        return;
    }

    g_real_wl_add_listener(ext_surf, (void (**)(void))&g_ext_surface_listener, wl_surf);

    void *old_ext = 0;
    ext_spin_lock();
    int slot = -1;
    for (int i = 0; i < EXT_SLOTS; i++) {
        if (g_ext_slots[i].wl_surface == wl_surf || g_ext_slots[i].wl_shell_surface == wl_shell_surf) {
            old_ext = g_ext_slots[i].ext_surface;
            slot = i;
            break;
        }
        if (slot < 0 && !g_ext_slots[i].ext_surface) {
            slot = i;
        }
    }
    if (slot < 0) {
        slot = 0;
        old_ext = g_ext_slots[0].ext_surface;
    }
    g_ext_slots[slot].wl_surface = wl_surf;
    g_ext_slots[slot].wl_shell_surface = wl_shell_surf;
    g_ext_slots[slot].ext_surface = ext_surf;
    ext_spin_unlock();

    if (old_ext) {
        if (!g_real_wl_proxy_destroy) {
            g_real_wl_proxy_destroy = (wl_proxy_destroy_fn_t)resolve_hwc_sym("wl_proxy_destroy");
        }
        if (g_real_wl_proxy_destroy) {
            g_real_wl_proxy_destroy(old_ext);
        }
    }
}

void wl_proxy_destroy(void *proxy) {
    if (!g_real_wl_proxy_destroy) {
        g_real_wl_proxy_destroy = (wl_proxy_destroy_fn_t)resolve_hwc_sym("wl_proxy_destroy");
    }
    if (proxy) {
        void *ext_to_free = 0;
        ext_spin_lock();
        for (int i = 0; i < EXT_SLOTS; i++) {
            if (g_ext_slots[i].ext_surface &&
                (g_ext_slots[i].wl_surface == proxy || g_ext_slots[i].wl_shell_surface == proxy)) {
                ext_to_free = g_ext_slots[i].ext_surface;
                g_ext_slots[i].wl_surface = 0;
                g_ext_slots[i].wl_shell_surface = 0;
                g_ext_slots[i].ext_surface = 0;
                break;
            }
        }
        ext_spin_unlock();
        if (ext_to_free && g_real_wl_proxy_destroy) {
            g_real_wl_proxy_destroy(ext_to_free);
        }
    }
    if (g_real_wl_proxy_destroy) {
        g_real_wl_proxy_destroy(proxy);
    }
}

int wl_proxy_add_listener(void *proxy, void (**implementation)(void), void *data) {
    if (!g_real_wl_add_listener) {
        g_real_wl_add_listener = (wl_add_listener_fn_t)resolve_hwc_sym("wl_proxy_add_listener");
    }
    if (!g_real_wl_add_listener) {
        return -1;
    }

    if (proxy && implementation) {
        /* First field of struct wl_proxy is struct wl_object { const struct wl_interface *interface; }
         * and first field of struct wl_interface is const char *name. */
        const char *const *iface = *(const char *const **)proxy;
        if (iface && iface[0]) {
            if (str_eq(iface[0], "wl_touch")) {
                const struct fp5_wl_touch_listener *src = (const struct fp5_wl_touch_listener *)implementation;
                g_orig_touch = *src;
                return g_real_wl_add_listener(proxy, (void (**)(void))&g_wrapped_touch, data);
            }
            if (str_eq(iface[0], "wl_registry")) {
                const struct fp5_wl_registry_listener *src = (const struct fp5_wl_registry_listener *)implementation;
                g_orig_registry = *src;
                return g_real_wl_add_listener(proxy, (void (**)(void))&g_wrapped_registry, data);
            }
            if (str_eq(iface[0], "wl_shell_surface")) {
                int ret = g_real_wl_add_listener(proxy, implementation, data);
                if (ret == 0) {
                    attach_qt_extended_surface(proxy, data);
                }
                return ret;
            }
        }
    }

    return g_real_wl_add_listener(proxy, implementation, data);
}
