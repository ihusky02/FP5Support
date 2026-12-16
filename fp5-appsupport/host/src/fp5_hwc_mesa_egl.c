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
#define PROT_WRITE  2
#define MAP_SHARED  1
#define MAP_FAILED  ((void *)-1L)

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
extern long read(int fd, void *buf, size_t count);
extern int open(const char *pathname, int flags, ...);
extern int stat(const char *pathname, struct linux_aarch64_stat *st);
extern int ftruncate(int fd, long length);
extern long syscall(long number, ...);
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

/* Snapshot metadata from the most recent NEON-blitted frame (used to freeze minimized covers) */
static const uint8_t *g_last_shm_data  = 0;
static uint32_t       g_last_shm_w     = 0;
static uint32_t       g_last_shm_h     = 0;
static size_t         g_last_shm_size  = 0;
static const void    *g_wl_buffer_iface = 0;

static void fp5_fast_update_shm_buffer(void *display, struct waydroid_buffer *buf) {
    if (!buf || !buf->handle || !buf->shm_data || buf->handle->numFds < 1 || buf->width == 0 || buf->height == 0) {
        if (g_orig_update_shm) g_orig_update_shm(display, buf);
        return;
    }

    if (buf->wl_buffer && !g_wl_buffer_iface) {
        g_wl_buffer_iface = *(const void *const *)buf->wl_buffer;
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

    if (buf->height >= 256) {
        g_last_shm_data = (const uint8_t *)buf->shm_data;
        g_last_shm_w    = buf->width;
        g_last_shm_h    = buf->height;
        g_last_shm_size = (size_t)dst_stride_bytes * (size_t)buf->height;
    }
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
 * 5. Sailfish OS Lipstick Per-App Independent Wayland Window Multiplexer
 *    (wl_shell_surface::set_class + qt_extended_surface + cover snapshots)
 * ============================================================================ */

#define FP5_AF_UNIX        1
#define FP5_SOCK_STREAM    1
#define FP5_SOCK_NONBLOCK  0x800
#define FP5_SOCK_CLOEXEC   0x80000
#define FP5_O_RDONLY       0
#define FP5_O_CLOEXEC      0x80000
#define FP5_SYS_MEMFD      279
#define FP5_MFD_CLOEXEC    1
#define FP5_MAX_APP_WINS   8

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

struct fp5_wl_shell_surface_listener {
    void (*ping)(void *data, void *shell_surface, uint32_t serial);
    void (*configure)(void *data, void *shell_surface, uint32_t edges,
                      int32_t width, int32_t height);
    void (*popup_done)(void *data, void *shell_surface);
};

struct fp5_qt_extended_surface_listener {
    void (*onscreen_visibility)(void *data, void *ext_surf, int32_t visibility);
    void (*set_generic_property)(void *data, void *ext_surf, const char *name, void *value);
    void (*close)(void *data, void *ext_surf);
};

typedef int (*wl_add_listener_fn_t)(void *, void (**)(void), void *);
typedef void (*wl_proxy_destroy_fn_t)(void *);
typedef void (*wl_proxy_set_ud_fn_t)(void *, void *);
typedef void (*wl_proxy_marshal_fn_t)(void *, uint32_t, ...);
typedef void *(*wl_marshal_ctor_fn_t)(void *, uint32_t, const void *, ...);
typedef void *(*wl_marshal_ctor_ver_fn_t)(void *, uint32_t, const void *, uint32_t, ...);
typedef int (*wl_display_flush_fn_t)(void *);
typedef void (*attach_buffer_fn_t)(void *ctx, struct waydroid_buffer *buf);

static wl_add_listener_fn_t     g_real_wl_add_listener     = 0;
static wl_proxy_destroy_fn_t    g_real_wl_proxy_destroy    = 0;
static wl_proxy_set_ud_fn_t     g_real_wl_set_ud           = 0;
static wl_proxy_marshal_fn_t    g_real_wl_marshal          = 0;
static wl_marshal_ctor_fn_t     g_real_wl_marshal_ctor     = 0;
static wl_marshal_ctor_ver_fn_t g_real_wl_marshal_ctor_ver = 0;
static wl_display_flush_fn_t    g_real_wl_display_flush    = 0;
static attach_buffer_fn_t       g_real_attach_buffer       = 0;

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

static void ensure_wl_syms(void) {
    if (!g_real_wl_add_listener)
        g_real_wl_add_listener = (wl_add_listener_fn_t)resolve_hwc_sym("wl_proxy_add_listener");
    if (!g_real_wl_proxy_destroy)
        g_real_wl_proxy_destroy = (wl_proxy_destroy_fn_t)resolve_hwc_sym("wl_proxy_destroy");
    if (!g_real_wl_set_ud)
        g_real_wl_set_ud = (wl_proxy_set_ud_fn_t)resolve_hwc_sym("wl_proxy_set_user_data");
    if (!g_real_wl_marshal)
        g_real_wl_marshal = (wl_proxy_marshal_fn_t)resolve_hwc_sym("wl_proxy_marshal");
    if (!g_real_wl_marshal_ctor)
        g_real_wl_marshal_ctor = (wl_marshal_ctor_fn_t)resolve_hwc_sym("wl_proxy_marshal_constructor");
    if (!g_real_wl_marshal_ctor_ver)
        g_real_wl_marshal_ctor_ver = (wl_marshal_ctor_ver_fn_t)resolve_hwc_sym("wl_proxy_marshal_constructor_versioned");
    if (!g_real_wl_display_flush)
        g_real_wl_display_flush = (wl_display_flush_fn_t)resolve_hwc_sym("wl_display_flush");
}

static size_t str_len(const char *s) {
    size_t n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

static void str_copy(char *dst, const char *src, size_t cap) {
    if (!dst || cap == 0) return;
    size_t i = 0;
    if (src) {
        for (; i + 1 < cap && src[i]; i++) {
            dst[i] = src[i];
        }
    }
    dst[i] = '\0';
}

static uint64_t parse_u64(const char *s) {
    uint64_t v = 0;
    if (!s) return 0;
    while (*s >= '0' && *s <= '9') {
        v = v * 10ULL + (uint64_t)(*s - '0');
        s++;
    }
    return v;
}

static size_t append_str(char *dst, size_t pos, size_t cap, const char *src) {
    if (!src) return pos;
    while (*src && pos + 1 < cap) {
        dst[pos++] = *src++;
    }
    dst[pos] = '\0';
    return pos;
}

static size_t append_u64(char *dst, size_t pos, size_t cap, uint64_t v) {
    char tmp[24];
    size_t n = 0;
    if (v == 0) {
        tmp[n++] = '0';
    } else {
        while (v > 0 && n < sizeof(tmp)) {
            tmp[n++] = (char)('0' + (v % 10ULL));
            v /= 10ULL;
        }
    }
    while (n > 0 && pos + 1 < cap) {
        dst[pos++] = tmp[--n];
    }
    dst[pos] = '\0';
    return pos;
}

static void neon_copy_bytes(uint8_t *dst, const uint8_t *src, size_t n) {
    size_t i = 0;
    size_t n64 = n & ~(size_t)63;
    for (; i < n64; i += 64) {
        uint8x16_t v0 = vld1q_u8(src + i);
        uint8x16_t v1 = vld1q_u8(src + i + 16);
        uint8x16_t v2 = vld1q_u8(src + i + 32);
        uint8x16_t v3 = vld1q_u8(src + i + 48);
        vst1q_u8(dst + i, v0);
        vst1q_u8(dst + i + 16, v1);
        vst1q_u8(dst + i + 32, v2);
        vst1q_u8(dst + i + 48, v3);
    }
    for (; i < n; i++) {
        dst[i] = src[i];
    }
}

/* Wayland interface descriptors */
static const struct fp5_wl_interface *kNullTypes6[6] = { 0, 0, 0, 0, 0, 0 };

static const struct fp5_wl_message kQtExtSurfaceRequests[5] = {
    { "update_generic_property",      "sa", kNullTypes6 },
    { "set_content_orientation_mask", "i",  kNullTypes6 },
    { "set_window_flags",             "i",  kNullTypes6 },
    { "raise",                        "",   kNullTypes6 },
    { "lower",                        "",   kNullTypes6 },
};

static const struct fp5_wl_message kQtExtSurfaceEvents[3] = {
    { "onscreen_visibility",  "i",  kNullTypes6 },
    { "set_generic_property", "sa", kNullTypes6 },
    { "close",                "",   kNullTypes6 },
};

static const struct fp5_wl_interface kQtExtSurfaceInterface = {
    "qt_extended_surface", 1,
    5, kQtExtSurfaceRequests,
    3, kQtExtSurfaceEvents,
};

static const struct fp5_wl_interface *g_get_ext_types[2] = {
    &kQtExtSurfaceInterface,
    0,
};

static const struct fp5_wl_message kQtSurfaceExtRequests[1] = {
    { "get_extended_surface", "no", g_get_ext_types },
};

static const struct fp5_wl_interface kQtSurfaceExtInterface = {
    "qt_surface_extension", 1,
    1, kQtSurfaceExtRequests,
    0, 0,
};

static const struct fp5_wl_message kWlBufferRequests[1] = {
    { "destroy", "", kNullTypes6 },
};
static const struct fp5_wl_message kWlBufferEvents[1] = {
    { "release", "", kNullTypes6 },
};
static const struct fp5_wl_interface kFallbackWlBufferInterface = {
    "wl_buffer", 1,
    1, kWlBufferRequests,
    1, kWlBufferEvents,
};

static const struct fp5_wl_interface *g_create_buf_types[6] = {
    &kFallbackWlBufferInterface, 0, 0, 0, 0, 0
};
static const struct fp5_wl_message kWlShmPoolRequests[3] = {
    { "create_buffer", "niiiiu", g_create_buf_types },
    { "destroy",       "",       kNullTypes6 },
    { "resize",        "i",      kNullTypes6 },
};
static const struct fp5_wl_interface kWlShmPoolInterface = {
    "wl_shm_pool", 1,
    3, kWlShmPoolRequests,
    0, 0,
};

/* Core Wayland globals & hwcomposer window handle */
static struct fp5_wl_registry_listener g_orig_registry;
static void    *g_qt_surface_ext      = 0;
static uint32_t g_qt_surface_ext_name = 0;

static void    *g_hwc_win             = 0;
static void    *g_hwc_surface         = 0;
static void    *g_hwc_shell_surf      = 0;
static void   **g_hwc_layer_ctx       = 0;
static int      g_hwc_unmapped        = 0;

static void    *g_wl_display          = 0;
static void    *g_wl_compositor       = 0;
static void    *g_wl_shell            = 0;
static void    *g_wl_shm              = 0;
static const struct fp5_wl_interface *g_wl_surface_iface       = 0;
static const struct fp5_wl_interface *g_wl_shell_surface_iface = 0;

struct fp5_app_win {
    int      in_use;
    int      mapped;
    int      want_close;
    int      visible_state;
    uint64_t last_used_stamp;
    char     pkg[128];
    char     title[128];
    void    *wl_surface;
    void    *wl_shell_surface;
    void    *ext_surface;
    /* Dedicated frozen cover snapshot buffer (detached from hwcomposer's live shm ring) */
    int      snap_fd;
    void    *snap_map;
    size_t   snap_size;
    uint32_t snap_w;
    uint32_t snap_h;
    void    *snap_pool;
    void    *snap_buf;
};

static bionic_mutex_t     g_mw_mtx;
static int                g_mw_mtx_init        = 0;
static struct fp5_app_win g_app_wins[FP5_MAX_APP_WINS];
static int                g_active_slot        = -1;
static int                g_pending_focus_slot = -1;
static uint64_t           g_use_stamp          = 1;
static uint64_t           g_seen_target_seq    = 0;
static uint64_t           g_local_focus_seq    = 1000000000ULL;
static uint64_t           g_gate_seq           = 0;
static int64_t            g_gate_until_ns      = 0;
static int64_t            g_last_target_mtime  = 0;
static int64_t            g_last_target_nsec   = 0;

static void ensure_mw_mtx(void) {
    if (!g_mw_mtx_init) {
        pthread_mutex_init(&g_mw_mtx, 0);
        g_mw_mtx_init = 1;
    }
}

static void send_poke_cmd(const char *cmd) {
    if (!cmd || !cmd[0]) return;
    int fd = socket(FP5_AF_UNIX, FP5_SOCK_STREAM | FP5_SOCK_NONBLOCK | FP5_SOCK_CLOEXEC, 0);
    if (fd < 0) return;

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
        (void)write(fd, cmd, str_len(cmd));
    }
    close(fd);
}

static int read_small_file(const char *path, char *buf, size_t cap) {
    int fd = open(path, FP5_O_RDONLY | FP5_O_CLOEXEC);
    if (fd < 0) return 0;
    long n = read(fd, buf, cap - 1);
    close(fd);
    if (n <= 0) return 0;
    buf[n] = '\0';
    return 1;
}

static int parse_target_app(char *pkg_out, size_t pkg_cap,
                            char *title_out, size_t title_cap,
                            uint64_t *seq_out) {
    char raw[320];
    if (!read_small_file("/run/fp5-appsupport/target_app", raw, sizeof(raw))) {
        return 0;
    }
    /* Format: pkg\ttitle\tseq\n */
    size_t i = 0, p = 0;
    while (raw[i] && raw[i] != '\t' && raw[i] != '\n' && raw[i] != '\r') {
        if (p + 1 < pkg_cap) pkg_out[p++] = raw[i];
        i++;
    }
    pkg_out[p] = '\0';
    if (p == 0) return 0;
    if (raw[i] == '\t') i++;

    size_t t = 0;
    while (raw[i] && raw[i] != '\t' && raw[i] != '\n' && raw[i] != '\r') {
        if (t + 1 < title_cap) title_out[t++] = raw[i];
        i++;
    }
    title_out[t] = '\0';
    if (t == 0) str_copy(title_out, pkg_out, title_cap);
    if (raw[i] == '\t') i++;

    *seq_out = parse_u64(raw + i);
    return 1;
}

static int check_ready_seq(uint64_t want_seq) {
    char raw[256];
    if (!read_small_file("/run/fp5-appsupport/ready_app", raw, sizeof(raw))) {
        return 0;
    }
    size_t i = 0;
    while (raw[i] && raw[i] != '\t' && raw[i] != '\n') i++;
    if (raw[i] != '\t') return 0;
    uint64_t got = parse_u64(raw + i + 1);
    return got == want_seq;
}

static void free_app_snapshot_locked(struct fp5_app_win *w) {
    if (w->snap_buf && g_real_wl_marshal && g_real_wl_proxy_destroy) {
        g_real_wl_marshal(w->snap_buf, 0U); /* wl_buffer::destroy */
        g_real_wl_proxy_destroy(w->snap_buf);
    }
    w->snap_buf = 0;
    if (w->snap_pool && g_real_wl_marshal && g_real_wl_proxy_destroy) {
        g_real_wl_marshal(w->snap_pool, 1U); /* wl_shm_pool::destroy */
        g_real_wl_proxy_destroy(w->snap_pool);
    }
    w->snap_pool = 0;
    if (w->snap_map && w->snap_size > 0) {
        munmap(w->snap_map, w->snap_size);
    }
    w->snap_map = 0;
    w->snap_size = 0;
    w->snap_w = 0;
    w->snap_h = 0;
    if (w->snap_fd >= 0) {
        close(w->snap_fd);
        w->snap_fd = -1;
    }
}

static void snapshot_app_win_locked(int slot) {
    if (slot < 0 || slot >= FP5_MAX_APP_WINS) return;
    struct fp5_app_win *w = &g_app_wins[slot];
    if (!w->in_use || !w->mapped || w->want_close || !w->wl_surface) return;
    if (!g_last_shm_data || g_last_shm_w == 0 || g_last_shm_h == 0 || g_last_shm_size == 0) return;
    if (!g_wl_shm || !g_real_wl_marshal_ctor || !g_real_wl_marshal) return;

    uint32_t width = g_last_shm_w;
    uint32_t height = g_last_shm_h;
    size_t sz = g_last_shm_size;

    if (!w->snap_buf || w->snap_w != width || w->snap_h != height || w->snap_size != sz) {
        free_app_snapshot_locked(w);
        int fd = (int)syscall(FP5_SYS_MEMFD, "fp5_snap", FP5_MFD_CLOEXEC);
        if (fd < 0) return;
        if (ftruncate(fd, (long)sz) != 0) {
            close(fd);
            return;
        }
        void *map = mmap(0, sz, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (map == MAP_FAILED) {
            close(fd);
            return;
        }
        const struct fp5_wl_interface *buf_iface =
            g_wl_buffer_iface ? (const struct fp5_wl_interface *)g_wl_buffer_iface : &kFallbackWlBufferInterface;
        g_create_buf_types[0] = buf_iface;

        void *pool = g_real_wl_marshal_ctor(
            g_wl_shm, 0U, &kWlShmPoolInterface, (void *)0, fd, (int32_t)sz);
        if (!pool) {
            munmap(map, sz);
            close(fd);
            return;
        }
        void *sbuf = g_real_wl_marshal_ctor(
            pool, 0U, buf_iface, (void *)0,
            (int32_t)0, (int32_t)width, (int32_t)height, (int32_t)(width * 4U), (uint32_t)1U /* XRGB8888 */);
        if (!sbuf) {
            g_real_wl_marshal(pool, 1U);
            g_real_wl_proxy_destroy(pool);
            munmap(map, sz);
            close(fd);
            return;
        }
        w->snap_fd = fd;
        w->snap_map = map;
        w->snap_size = sz;
        w->snap_w = width;
        w->snap_h = height;
        w->snap_pool = pool;
        w->snap_buf = sbuf;
    }

    neon_copy_bytes((uint8_t *)w->snap_map, g_last_shm_data, sz);
    g_real_wl_marshal(w->wl_surface, 1U /* attach */, w->snap_buf, (int32_t)0, (int32_t)0);
    g_real_wl_marshal(w->wl_surface, 2U /* damage */, (int32_t)0, (int32_t)0, (int32_t)width, (int32_t)height);
    g_real_wl_marshal(w->wl_surface, 6U /* commit */);
    if (g_wl_display && g_real_wl_display_flush) {
        g_real_wl_display_flush(g_wl_display);
    }
}

static void destroy_app_win_locked(int slot) {
    if (slot < 0 || slot >= FP5_MAX_APP_WINS) return;
    struct fp5_app_win *w = &g_app_wins[slot];
    if (!w->in_use) return;

    if (g_hwc_layer_ctx && *g_hwc_layer_ctx == w->wl_surface) {
        *g_hwc_layer_ctx = g_hwc_surface;
    }
    if (w->ext_surface && g_real_wl_proxy_destroy) {
        g_real_wl_proxy_destroy(w->ext_surface);
    }
    w->ext_surface = 0;

    if (w->wl_shell_surface && g_real_wl_proxy_destroy) {
        g_real_wl_proxy_destroy(w->wl_shell_surface);
    }
    w->wl_shell_surface = 0;

    if (w->wl_surface) {
        if (g_real_wl_set_ud) g_real_wl_set_ud(w->wl_surface, 0);
        if (g_real_wl_marshal) g_real_wl_marshal(w->wl_surface, 0U /* destroy */);
        if (g_real_wl_proxy_destroy) g_real_wl_proxy_destroy(w->wl_surface);
    }
    w->wl_surface = 0;

    free_app_snapshot_locked(w);

    w->in_use = 0;
    w->mapped = 0;
    w->want_close = 0;
    w->visible_state = 0;
    w->pkg[0] = '\0';
    w->title[0] = '\0';

    if (g_active_slot == slot) {
        g_active_slot = -1;
    }
    if (g_pending_focus_slot == slot) {
        g_pending_focus_slot = -1;
    }
    if (g_wl_display && g_real_wl_display_flush) {
        g_real_wl_display_flush(g_wl_display);
    }
}

static void fp5_app_shell_ping(void *data, void *shell_surface, uint32_t serial) {
    (void)data;
    if (g_real_wl_marshal && shell_surface) {
        g_real_wl_marshal(shell_surface, 0U /* pong */, serial);
        if (g_wl_display && g_real_wl_display_flush) {
            g_real_wl_display_flush(g_wl_display);
        }
    }
}

static void fp5_app_shell_configure(void *data, void *shell_surface, uint32_t edges,
                                    int32_t width, int32_t height) {
    (void)data; (void)shell_surface; (void)edges; (void)width; (void)height;
}

static void fp5_app_shell_popup_done(void *data, void *shell_surface) {
    (void)data; (void)shell_surface;
}

static struct fp5_wl_shell_surface_listener g_app_shell_listener = {
    fp5_app_shell_ping,
    fp5_app_shell_configure,
    fp5_app_shell_popup_done,
};

static void fp5_app_ext_visibility(void *data, void *ext_surf, int32_t visibility) {
    (void)ext_surf;
    int slot = (int)(uintptr_t)data;
    if (slot < 0 || slot >= FP5_MAX_APP_WINS) return;

    char cmd[200];
    cmd[0] = '\0';

    ensure_mw_mtx();
    pthread_mutex_lock(&g_mw_mtx);
    struct fp5_app_win *w = &g_app_wins[slot];
    if (w->in_use && !w->want_close) {
        w->visible_state = visibility;
        /* QtQuick.Window.FullScreen == 5: user tapped this card in Sailfish OS Switcher */
        if (visibility == 5 && slot != g_active_slot) {
            g_pending_focus_slot = slot;
            uint64_t seq = ++g_local_focus_seq;
            g_gate_seq = seq;
            g_gate_until_ns = real_monotonic_ns() + 450000000LL;
            size_t pos = 0;
            pos = append_str(cmd, pos, sizeof(cmd), "FOCUS_APP ");
            pos = append_str(cmd, pos, sizeof(cmd), w->pkg);
            pos = append_str(cmd, pos, sizeof(cmd), " ");
            pos = append_u64(cmd, pos, sizeof(cmd), seq);
            (void)append_str(cmd, pos, sizeof(cmd), "\n");
        }
    }
    pthread_mutex_unlock(&g_mw_mtx);

    if (cmd[0]) {
        send_poke_cmd(cmd);
    }
}

static void fp5_app_ext_generic_prop(void *data, void *ext_surf, const char *name, void *value) {
    (void)data; (void)ext_surf; (void)name; (void)value;
}

static void fp5_app_ext_close(void *data, void *ext_surf) {
    (void)ext_surf;
    int slot = (int)(uintptr_t)data;
    if (slot < 0 || slot >= FP5_MAX_APP_WINS) return;

    char cmd[200];
    cmd[0] = '\0';

    ensure_mw_mtx();
    pthread_mutex_lock(&g_mw_mtx);
    struct fp5_app_win *w = &g_app_wins[slot];
    if (w->in_use && !w->want_close) {
        w->want_close = 1;
        uint64_t remaining = 0;
        int best_rem = -1;
        uint64_t best_stamp = 0;
        for (int i = 0; i < FP5_MAX_APP_WINS; i++) {
            if (g_app_wins[i].in_use && !g_app_wins[i].want_close) {
                remaining++;
                if (g_app_wins[i].last_used_stamp >= best_stamp) {
                    best_stamp = g_app_wins[i].last_used_stamp;
                    best_rem = i;
                }
            }
        }
        size_t pos = 0;
        pos = append_str(cmd, pos, sizeof(cmd), "CLOSE_APP ");
        pos = append_str(cmd, pos, sizeof(cmd), w->pkg);
        pos = append_str(cmd, pos, sizeof(cmd), " ");
        pos = append_u64(cmd, pos, sizeof(cmd), remaining);
        if (best_rem >= 0) {
            pos = append_str(cmd, pos, sizeof(cmd), " ");
            pos = append_str(cmd, pos, sizeof(cmd), g_app_wins[best_rem].pkg);
        }
        (void)append_str(cmd, pos, sizeof(cmd), "\n");
    }
    pthread_mutex_unlock(&g_mw_mtx);

    if (cmd[0]) {
        send_poke_cmd(cmd);
    }
}

static struct fp5_qt_extended_surface_listener g_app_ext_listener = {
    fp5_app_ext_visibility,
    fp5_app_ext_generic_prop,
    fp5_app_ext_close,
};

static int find_or_create_app_win_locked(const char *pkg, const char *title, int *was_existing) {
    if (was_existing) *was_existing = 0;
    if (!pkg || !pkg[0]) return -1;

    for (int i = 0; i < FP5_MAX_APP_WINS; i++) {
        if (g_app_wins[i].in_use && !g_app_wins[i].want_close && str_eq(g_app_wins[i].pkg, pkg)) {
            if (was_existing) *was_existing = 1;
            g_app_wins[i].last_used_stamp = ++g_use_stamp;
            return i;
        }
    }

    if (!g_wl_compositor || !g_wl_shell || !g_wl_surface_iface || !g_wl_shell_surface_iface ||
        !g_real_wl_marshal_ctor || !g_real_wl_marshal || !g_real_wl_add_listener) {
        return -1;
    }

    int slot = -1;
    for (int i = 0; i < FP5_MAX_APP_WINS; i++) {
        if (!g_app_wins[i].in_use) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        /* Evict oldest inactive slot */
        uint64_t oldest = ~0ULL;
        for (int i = 0; i < FP5_MAX_APP_WINS; i++) {
            if (i != g_active_slot && g_app_wins[i].last_used_stamp < oldest) {
                oldest = g_app_wins[i].last_used_stamp;
                slot = i;
            }
        }
        if (slot < 0) slot = 0;
        destroy_app_win_locked(slot);
    }

    void *surf = g_real_wl_marshal_ctor(g_wl_compositor, 0U /* create_surface */, g_wl_surface_iface, (void *)0);
    if (!surf) return -1;
    if (g_real_wl_set_ud && g_hwc_win) {
        g_real_wl_set_ud(surf, g_hwc_win);
    }

    void *shell_surf = g_real_wl_marshal_ctor(
        g_wl_shell, 0U /* get_shell_surface */, g_wl_shell_surface_iface, (void *)0, surf);
    if (!shell_surf) {
        g_real_wl_marshal(surf, 0U);
        g_real_wl_proxy_destroy(surf);
        return -1;
    }

    g_real_wl_add_listener(shell_surf, (void (**)(void))&g_app_shell_listener, (void *)(uintptr_t)slot);
    g_real_wl_marshal(shell_surf, 3U /* set_toplevel */);
    g_real_wl_marshal(shell_surf, 8U /* set_title */, (title && title[0]) ? title : pkg);
    g_real_wl_marshal(shell_surf, 9U /* set_class */, pkg);

    void *ext_surf = 0;
    if (g_qt_surface_ext) {
        g_get_ext_types[1] = g_wl_surface_iface;
        ext_surf = g_real_wl_marshal_ctor(
            g_qt_surface_ext, 0U /* get_extended_surface */, &kQtExtSurfaceInterface, (void *)0, surf);
        if (ext_surf) {
            g_real_wl_add_listener(ext_surf, (void (**)(void))&g_app_ext_listener, (void *)(uintptr_t)slot);
        }
    }

    g_real_wl_marshal(surf, 6U /* commit */);
    if (g_wl_display && g_real_wl_display_flush) {
        g_real_wl_display_flush(g_wl_display);
    }

    struct fp5_app_win *w = &g_app_wins[slot];
    w->in_use = 1;
    w->mapped = 0;
    w->want_close = 0;
    w->visible_state = 5;
    w->last_used_stamp = ++g_use_stamp;
    str_copy(w->pkg, pkg, sizeof(w->pkg));
    str_copy(w->title, (title && title[0]) ? title : pkg, sizeof(w->title));
    w->wl_surface = surf;
    w->wl_shell_surface = shell_surf;
    w->ext_surface = ext_surf;
    w->snap_fd = -1;
    w->snap_map = 0;
    w->snap_size = 0;
    w->snap_w = 0;
    w->snap_h = 0;
    w->snap_pool = 0;
    w->snap_buf = 0;

    return slot;
}

static void poll_target_app_locked(void) {
    struct linux_aarch64_stat st;
    if (stat("/run/fp5-appsupport/target_app", &st) != 0) {
        return;
    }
    if (st.st_mtime_sec == g_last_target_mtime && st.st_mtime_nsec == g_last_target_nsec) {
        return;
    }

    char pkg[128];
    char title[128];
    uint64_t seq = 0;
    if (!parse_target_app(pkg, sizeof(pkg), title, sizeof(title), &seq)) {
        return;
    }
    g_last_target_mtime = st.st_mtime_sec;
    g_last_target_nsec = st.st_mtime_nsec;

    if (seq != 0 && seq == g_seen_target_seq) {
        return;
    }
    g_seen_target_seq = seq;

    int was_existing = 0;
    int prev_slot = g_active_slot;
    int slot = find_or_create_app_win_locked(pkg, title, &was_existing);
    if (slot < 0) return;

    if (prev_slot >= 0 && prev_slot != slot) {
        snapshot_app_win_locked(prev_slot);
    }
    g_active_slot = slot;
    g_pending_focus_slot = -1;

    if (was_existing && g_app_wins[slot].ext_surface && g_real_wl_marshal) {
        g_real_wl_marshal(g_app_wins[slot].ext_surface, 3U /* qt_extended_surface::raise */);
        if (g_wl_display && g_real_wl_display_flush) {
            g_real_wl_display_flush(g_wl_display);
        }
    }

    if (seq != 0 && !check_ready_seq(seq)) {
        g_gate_seq = seq;
        g_gate_until_ns = real_monotonic_ns() + 650000000LL;
    } else {
        g_gate_seq = 0;
    }
}

/* Interpose surface_context::attach_buffer(buffer&) on HWC render thread */
void _ZN15surface_context13attach_bufferER6buffer(void *ctx, struct waydroid_buffer *buf) {
    if (!g_real_attach_buffer) {
        g_real_attach_buffer = (attach_buffer_fn_t)resolve_hwc_sym("_ZN15surface_context13attach_bufferER6buffer");
    }
    if (!g_real_attach_buffer) return;
    if (!ctx || !buf) {
        g_real_attach_buffer(ctx, buf);
        return;
    }

    ensure_wl_syms();
    ensure_mw_mtx();
    pthread_mutex_lock(&g_mw_mtx);

    void **surf_slot = (void **)ctx;
    void *cur = *surf_slot;
    int is_managed = (g_hwc_surface != 0 && cur == g_hwc_surface);
    if (!is_managed && cur) {
        for (int i = 0; i < FP5_MAX_APP_WINS; i++) {
            if (g_app_wins[i].in_use && g_app_wins[i].wl_surface == cur) {
                is_managed = 1;
                break;
            }
        }
    }

    if (!is_managed) {
        pthread_mutex_unlock(&g_mw_mtx);
        g_real_attach_buffer(ctx, buf);
        return;
    }

    g_hwc_layer_ctx = surf_slot;

    /* 1. Safely destroy any cards closed by Sailfish OS Lipstick on the HWC thread */
    for (int i = 0; i < FP5_MAX_APP_WINS; i++) {
        if (g_app_wins[i].in_use && g_app_wins[i].want_close) {
            destroy_app_win_locked(i);
        }
    }

    /* 2. Apply pending switcher card focus request */
    if (g_pending_focus_slot >= 0) {
        int tgt = g_pending_focus_slot;
        g_pending_focus_slot = -1;
        if (tgt < FP5_MAX_APP_WINS && g_app_wins[tgt].in_use && !g_app_wins[tgt].want_close && tgt != g_active_slot) {
            if (g_active_slot >= 0) {
                snapshot_app_win_locked(g_active_slot);
            }
            g_active_slot = tgt;
            g_app_wins[tgt].last_used_stamp = ++g_use_stamp;
        }
    }

    /* 3. Poll for new OPEN_APP target_app launch */
    poll_target_app_locked();

    /* 4. Unmap hwcomposer's dummy calibration surface once our real per-app card is active */
    if (!g_hwc_unmapped && g_active_slot >= 0 && g_hwc_surface && g_real_wl_marshal) {
        g_real_wl_marshal(g_hwc_surface, 1U /* attach */, (void *)0, (int32_t)0, (int32_t)0);
        g_real_wl_marshal(g_hwc_surface, 6U /* commit */);
        g_hwc_unmapped = 1;
    }

    /* 5. Check brief transition gate so outgoing app never flashes on incoming card */
    if (g_gate_seq != 0) {
        if (check_ready_seq(g_gate_seq) || real_monotonic_ns() >= g_gate_until_ns) {
            g_gate_seq = 0;
        }
    }

    if (g_active_slot < 0 || !g_app_wins[g_active_slot].in_use || g_gate_seq != 0) {
        /* Route damage+commit to unmapped dummy surface (harmless no-op) */
        *surf_slot = g_hwc_surface;
        pthread_mutex_unlock(&g_mw_mtx);
        return;
    }

    *surf_slot = g_app_wins[g_active_slot].wl_surface;
    g_app_wins[g_active_slot].mapped = 1;
    pthread_mutex_unlock(&g_mw_mtx);

    g_real_attach_buffer(ctx, buf);
}

static void fp5_registry_global(void *data, void *wl_registry, uint32_t name,
                                const char *interface, uint32_t version) {
    if (g_orig_registry.global) {
        g_orig_registry.global(data, wl_registry, name, interface, version);
    }
    if (interface && str_eq(interface, "qt_surface_extension") && !g_qt_surface_ext) {
        ensure_wl_syms();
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

static void register_hwc_window(void *wl_shell_surf, void *win_data) {
    if (!wl_shell_surf || !win_data) return;
    /* Waydroid struct window layout (verified in hwcomposer.waydroid.so):
     *   [0] (+0x00) = struct display *
     *   [1] (+0x08) = wl_shell_surface *
     *   [5] (+0x28) = wl_surface *
     * Waydroid struct display layout:
     *   [1] (+0x08) = wl_display *
     *   [3] (+0x18) = wl_compositor *
     *   [6] (+0x30) = wl_shell *
     *   [7] (+0x38) = wl_shm *
     */
    void **w = (void **)win_data;
    if (w[1] != wl_shell_surf || !w[5] || !w[0]) return;
    void *wl_surf = w[5];
    const struct fp5_wl_interface *s_iface = *(const struct fp5_wl_interface **)wl_surf;
    const struct fp5_wl_interface *ss_iface = *(const struct fp5_wl_interface **)wl_shell_surf;
    if (!s_iface || !s_iface->name || !str_eq(s_iface->name, "wl_surface")) return;
    if (!ss_iface || !ss_iface->name || !str_eq(ss_iface->name, "wl_shell_surface")) return;

    void **disp = (void **)w[0];
    void *comp = disp[3];
    void *shell = disp[6];
    void *shm = disp[7];
    if (comp) {
        const struct fp5_wl_interface *ci = *(const struct fp5_wl_interface **)comp;
        if (!ci || !ci->name || !str_eq(ci->name, "wl_compositor")) comp = 0;
    }
    if (shell) {
        const struct fp5_wl_interface *si = *(const struct fp5_wl_interface **)shell;
        if (!si || !si->name || !str_eq(si->name, "wl_shell")) shell = 0;
    }
    if (shm) {
        const struct fp5_wl_interface *mi = *(const struct fp5_wl_interface **)shm;
        if (!mi || !mi->name || !str_eq(mi->name, "wl_shm")) shm = 0;
    }

    ensure_mw_mtx();
    pthread_mutex_lock(&g_mw_mtx);
    g_hwc_win = win_data;
    g_hwc_surface = wl_surf;
    g_hwc_shell_surf = wl_shell_surf;
    g_hwc_layer_ctx = 0;
    g_hwc_unmapped = 0;
    g_wl_display = disp[1];
    if (comp) g_wl_compositor = comp;
    if (shell) g_wl_shell = shell;
    if (shm) g_wl_shm = shm;
    g_wl_surface_iface = s_iface;
    g_wl_shell_surface_iface = ss_iface;
    g_last_target_mtime = 0;
    g_last_target_nsec = 0;
    g_seen_target_seq = 0;
    pthread_mutex_unlock(&g_mw_mtx);
}

void wl_proxy_destroy(void *proxy) {
    ensure_wl_syms();
    if (proxy && g_hwc_shell_surf && (proxy == g_hwc_shell_surf || proxy == g_hwc_surface)) {
        ensure_mw_mtx();
        pthread_mutex_lock(&g_mw_mtx);
        if (g_hwc_layer_ctx && g_hwc_surface) {
            *g_hwc_layer_ctx = g_hwc_surface;
        }
        if (g_hwc_win && g_hwc_surface) {
            ((void **)g_hwc_win)[5] = g_hwc_surface;
        }
        for (int i = 0; i < FP5_MAX_APP_WINS; i++) {
            if (g_app_wins[i].in_use) {
                destroy_app_win_locked(i);
            }
        }
        if (proxy == g_hwc_shell_surf) {
            g_hwc_shell_surf = 0;
        }
        if (proxy == g_hwc_surface) {
            g_hwc_surface = 0;
            g_hwc_win = 0;
            g_hwc_layer_ctx = 0;
            g_hwc_unmapped = 0;
        }
        g_active_slot = -1;
        g_pending_focus_slot = -1;
        g_gate_seq = 0;
        pthread_mutex_unlock(&g_mw_mtx);
    }
    if (g_real_wl_proxy_destroy) {
        g_real_wl_proxy_destroy(proxy);
    }
}

int wl_proxy_add_listener(void *proxy, void (**implementation)(void), void *data) {
    ensure_wl_syms();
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
                    register_hwc_window(proxy, data);
                }
                return ret;
            }
        }
    }

    return g_real_wl_add_listener(proxy, implementation, data);
}
