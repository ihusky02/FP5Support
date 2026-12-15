/*
 * libfp5_gralloc_yuv.so - YUV / Adreno 643L alignment & plane-layout fix shim
 *                         for Fairphone 5 Sailfish OS (FP5-AppSupport / Waydroid)
 *
 * Preloaded ONLY into android.hardware.graphics.allocator@4.0-service.minigbm_gbm_mesa:
 *
 * Fixes two root-cause bugs in Waydroid's minigbm_gbm_mesa allocator that break
 * Android video playback (Facebook, YouTube, WhatsApp) and Camera SurfaceView on
 * Qualcomm Adreno 643L (Mesa Turnip Vulkan + Google ANGLE):
 *
 * 1. Broken HAL_PIXEL_FORMAT_YV12 (DRM_FORMAT_YVU420_ANDROID = 0x37393939):
 *    Upstream gbm_mesa_bo_create() AND gbm_mesa_bo_import() (in every client process)
 *    special-case DRM_FORMAT_YVU420_ANDROID by overwriting bo->meta.num_planes = 1
 *    (DRM_FORMAT_R8) and calling drv_bo_from_format(..., DRM_FORMAT_R8). This leaves
 *    planes 1 & 2 (V, U) with strides=0, fds=-1, and garbage offsets, causing:
 *      - solid green / striped video playback (OMX.google.h264.decoder outputs YV12),
 *      - solid green / striped camera SurfaceView preview and ExtCamOut SIGSEGV,
 *      - Turnip Vulkan rejecting import or reading chroma at offset 0.
 *    Rewriting DRM_FORMAT_YVU420_ANDROID -> standard DRM_FORMAT_YVU420 ('YV12',
 *    0x32315659) routes YV12 through the clean 3-plane 1D R8 backing path in both
 *    allocator and client gbm_mesa_bo_import(), while mapper4 and Turnip natively
 *    handle DRM_FORMAT_YVU420 (including Turnip's V<->U plane swap).
 *
 * 2. Adreno 6xx 64-byte linear pitch alignment for YCbCr_420_888 (NV12/NV21) & YV12:
 *    Upstream drv_bo_from_format() uses unaligned width as rowStride (e.g. 720 for
 *    720x1280 or 854 for 854x480 vertical videos). Mesa Turnip's fdl6_layout_image()
 *    requires 64-byte linear pitch alignment on Adreno 6xx and rejects unaligned buffers
 *    with VK_ERROR_INVALID_DRM_FORMAT_MODIFIER_PLANE_LAYOUT_EXT (-1000158000).
 *    We align NV12/NV21 stride to 64 bytes and 3-plane YUV420/YVU420 stride to
 *    128 bytes (so half-width U/V planes are 64-byte and 16-byte aligned).
 *
 * 3. Fix bogus pixel_stride=4096 & duplicate prime_fds in 1D R8 fallback:
 *    Sets priv->map_stride = bo->strides[0] so GraphicBuffer::getStride() returns
 *    the real Y row stride instead of the internal 4096-byte 1D texture width, and
 *    dup()s plane fds 1..num_planes-1 if gbm_mesa_bo_create() aliased prime_fds[0].
 *
 * Build (cross-compiled against Android 13 Bionic libc.so & libdl.so):
 *   aarch64-linux-gnu-gcc -shared -fPIC -O2 -mno-outline-atomics -Wall -Wextra \
 *       -nostdlib -nodefaultlibs -Wl,-soname,libfp5_gralloc_yuv.so \
 *       -Wl,--allow-shlib-undefined fp5_gralloc_yuv.c -L<bionic_dir> -lc -ldl \
 *       -o libfp5_gralloc_yuv.so
 */

#include <stdint.h>
#include <stddef.h>

#define RTLD_NEXT ((void *)-1L)

#define DRM_FORMAT_NV12            0x3231564EU /* 'NV12' */
#define DRM_FORMAT_NV21            0x3132564EU /* 'NV21' */
#define DRM_FORMAT_YUV420          0x32315559U /* 'YU12' */
#define DRM_FORMAT_YVU420          0x32315659U /* 'YV12' */
#define DRM_FORMAT_YVU420_ANDROID  0x37393939U /* '9979' */

/* Verified against /vendor/lib64/libminigbm_gralloc_gbm_mesa.so (size=168 bytes) */
struct minigbm_bo {
    void     *drv;            /* +0x00 */
    uint32_t  width;          /* +0x08 */
    uint32_t  height;         /* +0x0c */
    uint32_t  format;         /* +0x10 */
    uint32_t  _pad14;         /* +0x14 */
    uint64_t  num_planes;     /* +0x18 */
    uint32_t  offsets[4];     /* +0x20 */
    uint32_t  sizes[4];       /* +0x30 */
    uint32_t  strides[4];     /* +0x40 */
    uint64_t  format_modifier;/* +0x50 */
    uint64_t  use_flags;      /* +0x58 */
    uint64_t  total_size;     /* +0x60 */
    uint32_t  tiling;         /* +0x68 */
    uint8_t   _pad6c[0x80 - 0x6c];
    uint64_t  handles[4];     /* +0x80 */
    void     *priv;           /* +0xa0 */
};

/* Verified against gbm_mesa_bo_create / gbm_mesa_bo_destroy / gbm_mesa_bo_get_plane_fd */
struct gbm_mesa_priv {
    uint8_t  _head[0x10];
    uint32_t map_stride;      /* +0x10 */
    int      prime_fds[4];    /* +0x14, +0x18, +0x1c, +0x20 */
};

extern void *dlsym(void *handle, const char *symbol);
extern int dup(int oldfd);

static inline uint32_t align_up(uint32_t val, uint32_t align) {
    return (val + align - 1U) & ~(align - 1U);
}

static inline int is_yuv_planar(uint32_t fmt) {
    return fmt == DRM_FORMAT_NV12 || fmt == DRM_FORMAT_NV21 ||
           fmt == DRM_FORMAT_YUV420 || fmt == DRM_FORMAT_YVU420 ||
           fmt == DRM_FORMAT_YVU420_ANDROID;
}

int drv_bo_from_format(struct minigbm_bo *bo, uint32_t width, uint32_t height, uint32_t format) {
    typedef int (*fn_t)(struct minigbm_bo *, uint32_t, uint32_t, uint32_t);
    static fn_t real_fn = 0;
    if (!real_fn) {
        real_fn = (fn_t)dlsym(RTLD_NEXT, "drv_bo_from_format");
    }
    if (!real_fn) {
        return -1;
    }

    uint32_t aligned_w = width;
    if (format == DRM_FORMAT_NV12 || format == DRM_FORMAT_NV21) {
        aligned_w = align_up(width, 64U);
    } else if (format == DRM_FORMAT_YUV420 || format == DRM_FORMAT_YVU420 ||
               format == DRM_FORMAT_YVU420_ANDROID) {
        aligned_w = align_up(width, 128U);
    }

    int rc = real_fn(bo, aligned_w, height, format);
    if (rc == 0 && bo) {
        /* Clear unused plane slots so uninitialized stack data never leaks into cros_gralloc_handle */
        uint64_t np = bo->num_planes;
        for (uint64_t i = np; i < 4; i++) {
            bo->strides[i] = 0;
            bo->offsets[i] = 0;
            bo->sizes[i] = 0;
        }
    }
    return rc;
}

struct minigbm_bo *drv_bo_create(void *drv, uint32_t width, uint32_t height,
                                 uint32_t format, uint64_t use_flags) {
    typedef struct minigbm_bo *(*fn_t)(void *, uint32_t, uint32_t, uint32_t, uint64_t);
    static fn_t real_fn = 0;
    if (!real_fn) {
        real_fn = (fn_t)dlsym(RTLD_NEXT, "drv_bo_create");
    }
    if (!real_fn) {
        return 0;
    }

    if (format == DRM_FORMAT_YVU420_ANDROID) {
        format = DRM_FORMAT_YVU420;
    }

    struct minigbm_bo *bo = real_fn(drv, width, height, format, use_flags);
    if (!bo) {
        return 0;
    }

    if (is_yuv_planar(bo->format) && bo->priv) {
        struct gbm_mesa_priv *priv = (struct gbm_mesa_priv *)bo->priv;

        /* Expose true Y row stride instead of the internal 4096-byte 1D R8 texture width */
        if (bo->strides[0] > 0) {
            priv->map_stride = bo->strides[0];
        }

        /* Ensure each plane owns a distinct fd so gbm_mesa_bo_destroy() never double-closes */
        int fd0 = priv->prime_fds[0];
        if (fd0 >= 0 && bo->num_planes > 1 && bo->num_planes <= 4) {
            for (uint64_t i = 1; i < bo->num_planes; i++) {
                if (priv->prime_fds[i] == fd0) {
                    int d = dup(fd0);
                    if (d >= 0) {
                        priv->prime_fds[i] = d;
                    }
                }
            }
        }
    }

    return bo;
}
