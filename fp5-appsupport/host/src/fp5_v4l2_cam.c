/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * libfp5_v4l2_cam.so - Userspace V4L2 virtual camera preload shim for Waydroid
 *                      (32-bit ARM Android Bionic, preloaded ONLY into
 *                      android.hardware.camera.provider@2.7-external-service)
 *
 * Exposes Fairphone 5's real Rear (/dev/video10) and Front (/dev/video11)
 * cameras to Android Camera2/Camera1 apps via Android's ExternalCameraProvider
 * HAL without requiring any kernel module (v4l2loopback).
 *
 * Architecture:
 * - Intercepts opendir("/dev")/readdir/closedir to inject "video10" and "video11".
 * - Intercepts open/__open_2 on "/dev/video10" and "/dev/video11" and returns
 *   real Linux memfd file descriptors (100% compatible with Android fdsan,
 *   mmap/munmap, dup, and close).
 * - Implements V4L2 ioctl() commands (QUERYCAP, ENUM_FMT, ENUM_FRAMESIZES,
 *   ENUM_FRAMEINTERVALS, G_FMT/S_FMT/TRY_FMT, G_PARM/S_PARM, REQBUFS,
 *   QUERYBUF, QBUF, DQBUF, STREAMON, STREAMOFF) backed by YUYV frames streamed
 *   on demand from Sailfish OS host daemon /run/fp5-appsupport/cam/cam.sock.
 *
 * Build (32-bit ARM Android 13 Bionic):
 *   clang --target=armv7a-linux-androideabi33 -shared -fPIC -O2 -Wall -Wextra \
 *       -nostdlib -nodefaultlibs -fuse-ld=$ANDROID_SDK_ROOT/build-tools/36.0.0/lld \
 *       -Wl,-soname,libfp5_v4l2_cam.so -Wl,--no-undefined \
 *       fp5_v4l2_cam.c -L<bionic32_dir> -lc -ldl -o libfp5_v4l2_cam.so
 */

#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>

/* Android Bionic libc declarations (avoiding host glibc header ABI mismatches) */
extern int *__errno(void);
#define B_ERRNO (*__errno())

#define B_EINVAL   22
#define B_ENOMEM   12
#define B_EAGAIN   11
#define B_EIO      5
#define B_EBADF    9

#define B_DT_CHR   2
#define B_AF_UNIX  1
#define B_SOCK_STREAM 1
#define B_CLOCK_MONOTONIC 1

#define B_MAP_SHARED  0x01
#define B_PROT_READ   0x01
#define B_PROT_WRITE  0x02
#define B_MAP_FAILED  ((void *)-1)

#define B_RTLD_NEXT   ((void *)(uintptr_t)0xfffffffeU)  /* 32-bit ARM Android Bionic RTLD_NEXT */
#define B_RTLD_NOW    0x00002
#define B_RTLD_NOLOAD 0x00004
#define B_SYS_memfd_create 385  /* ARM EABI __NR_memfd_create */
#define B_MFD_CLOEXEC 1

typedef int32_t b_ssize_t;
typedef int32_t b_off_t;

struct b_timespec {
    int32_t tv_sec;
    int32_t tv_nsec;
};

struct b_timeval {
    int32_t tv_sec;
    int32_t tv_usec;
};

/* Android Bionic 32-bit struct dirent (64-bit d_ino & d_off!) */
struct b_dirent {
    uint64_t d_ino;
    int64_t  d_off;
    uint16_t d_reclen;
    uint8_t  d_type;
    char     d_name[256];
};

struct b_sockaddr_un {
    uint16_t sun_family;
    char     sun_path[108];
};

typedef struct { int32_t value; } b_pthread_mutex_t;

extern void *dlopen(const char *filename, int flags);
extern void *dlsym(void *handle, const char *symbol);
extern void *malloc(size_t size);
extern void *calloc(size_t nmemb, size_t size);
extern void  free(void *ptr);
extern void *memcpy(void *dst, const void *src, size_t n);
extern void *memset(void *s, int c, size_t n);
extern int   strcmp(const char *a, const char *b);
extern size_t strlen(const char *s);
extern char *strncpy(char *dst, const char *src, size_t n);
extern int   pthread_mutex_lock(b_pthread_mutex_t *m);
extern int   pthread_mutex_unlock(b_pthread_mutex_t *m);
extern long  syscall(long number, ...);
extern int   ftruncate(int fd, b_off_t length);
extern void *mmap(void *addr, size_t len, int prot, int flags, int fd, b_off_t off);
extern int   munmap(void *addr, size_t len);
extern int   socket(int domain, int type, int protocol);
extern int   connect(int sockfd, const void *addr, uint32_t addrlen);
extern b_ssize_t send(int sockfd, const void *buf, size_t len, int flags);
extern b_ssize_t recv(int sockfd, void *buf, size_t len, int flags);
extern int   clock_gettime(int clk_id, struct b_timespec *tp);

/* --- Exact Linux 32-bit ARM V4L2 ABI definitions --- */
#define V4L2_CAP_VIDEO_CAPTURE  0x00000001U
#define V4L2_CAP_STREAMING      0x04000000U
#define V4L2_CAP_DEVICE_CAPS    0x80000000U

#define V4L2_BUF_TYPE_VIDEO_CAPTURE 1U
#define V4L2_MEMORY_MMAP            1U
#define V4L2_FIELD_NONE             1U
#define V4L2_COLORSPACE_SRGB        8U
#define V4L2_FRMSIZE_TYPE_DISCRETE  1U
#define V4L2_FRMIVAL_TYPE_DISCRETE  1U
#define V4L2_BUF_FLAG_MAPPED        0x00000001U
#define V4L2_BUF_FLAG_QUEUED        0x00000002U
#define V4L2_BUF_FLAG_DONE          0x00000004U
#define V4L2_BUF_FLAG_TIMESTAMP_MONOTONIC 0x00002000U

#define V4L2_PIX_FMT_MJPEG 0x47504a4dU  /* 'MJPG' */

struct v4l2_capability {
    uint8_t  driver[16];
    uint8_t  card[32];
    uint8_t  bus_info[32];
    uint32_t version;
    uint32_t capabilities;
    uint32_t device_caps;
    uint32_t reserved[3];
};

struct v4l2_fmtdesc {
    uint32_t index;
    uint32_t type;
    uint32_t flags;
    uint8_t  description[32];
    uint32_t pixelformat;
    uint32_t mbus_code;
    uint32_t reserved[3];
};

struct v4l2_fract {
    uint32_t numerator;
    uint32_t denominator;
};

struct v4l2_frmsize_discrete {
    uint32_t width;
    uint32_t height;
};

struct v4l2_frmsizeenum {
    uint32_t index;
    uint32_t pixel_format;
    uint32_t type;
    union {
        struct v4l2_frmsize_discrete discrete;
        uint32_t pad[6];
    };
    uint32_t reserved[2];
};

struct v4l2_frmivalenum {
    uint32_t index;
    uint32_t pixel_format;
    uint32_t width;
    uint32_t height;
    uint32_t type;
    union {
        struct v4l2_fract discrete;
        uint32_t pad[6];
    };
    uint32_t reserved[2];
};

struct v4l2_pix_format {
    uint32_t width;
    uint32_t height;
    uint32_t pixelformat;
    uint32_t field;
    uint32_t bytesperline;
    uint32_t sizeimage;
    uint32_t colorspace;
    uint32_t priv;
    uint32_t flags;
    uint32_t ycbcr_enc;
    uint32_t quantization;
    uint32_t xfer_func;
};

struct v4l2_format {
    uint32_t type;
    union {
        struct v4l2_pix_format pix;
        uint8_t raw_data[200];
    } fmt;
};

struct v4l2_captureparm {
    uint32_t capability;
    uint32_t capturemode;
    struct v4l2_fract timeperframe;
    uint32_t extendedmode;
    uint32_t readbuffers;
    uint32_t reserved[4];
};

struct v4l2_streamparm {
    uint32_t type;
    union {
        struct v4l2_captureparm capture;
        uint8_t raw_data[200];
    } parm;
};

struct v4l2_requestbuffers {
    uint32_t count;
    uint32_t type;
    uint32_t memory;
    uint32_t capabilities;
    uint32_t reserved[1];
};

struct v4l2_timecode {
    uint32_t type;
    uint32_t flags;
    uint8_t  frames;
    uint8_t  seconds;
    uint8_t  minutes;
    uint8_t  hours;
    uint8_t  userbits[4];
};

/* 32-bit ARM Linux struct v4l2_buffer (exact 68 bytes) */
struct v4l2_buffer {
    uint32_t index;
    uint32_t type;
    uint32_t bytesused;
    uint32_t flags;
    uint32_t field;
    struct b_timeval timestamp;
    struct v4l2_timecode timecode;
    uint32_t sequence;
    uint32_t memory;
    union {
        uint32_t offset;
        uint32_t userptr;
        void    *planes;
        int32_t  fd;
    } m;
    uint32_t length;
    uint32_t reserved2;
    uint32_t request_fd;
};

/* V4L2 ioctl numbers on 32-bit ARM Linux */
#define VIDIOC_QUERYCAP          0x80685600U
#define VIDIOC_ENUM_FMT          0xc0405602U
#define VIDIOC_G_FMT             0xc0cc5604U
#define VIDIOC_S_FMT             0xc0cc5605U
#define VIDIOC_REQBUFS           0xc0145608U
#define VIDIOC_QUERYBUF          0xc0445609U
#define VIDIOC_QBUF              0xc044560fU
#define VIDIOC_DQBUF             0xc0445611U
#define VIDIOC_STREAMON          0x40045612U
#define VIDIOC_STREAMOFF         0x40045613U
#define VIDIOC_G_PARM            0xc0cc5615U
#define VIDIOC_S_PARM            0xc0cc5616U
#define VIDIOC_TRY_FMT           0xc0cc5640U
#define VIDIOC_ENUM_FRAMESIZES   0xc02c564aU
#define VIDIOC_ENUM_FRAMEINTERVALS 0xc034564bU

/* --- Real libc function pointers --- */
static void *(*real_opendir)(const char *) = NULL;
static struct b_dirent *(*real_readdir)(void *) = NULL;
static int (*real_closedir)(void *) = NULL;
static int (*real_open)(const char *, int, ...) = NULL;
static int (*real_open_2)(const char *, int) = NULL;
static int (*real_close)(int) = NULL;
static int (*real_fdsan_close)(int, uint64_t) = NULL;
static int (*real_dup)(int) = NULL;
static int (*real_ioctl)(int, int, ...) = NULL;

static volatile int g_resolved = 0;

static void resolve_real(void) {
    if (g_resolved) return;
    void *h = dlopen("libc.so", B_RTLD_NOW | B_RTLD_NOLOAD);
    if (!h) h = B_RTLD_NEXT;
    real_opendir     = dlsym(h, "opendir");
    real_readdir     = dlsym(h, "readdir");
    real_closedir    = dlsym(h, "closedir");
    real_open        = dlsym(h, "open");
    real_open_2      = dlsym(h, "__open_2");
    real_close       = dlsym(h, "close");
    real_fdsan_close = dlsym(h, "android_fdsan_close_with_tag");
    real_dup         = dlsym(h, "dup");
    real_ioctl       = dlsym(h, "ioctl");
    g_resolved = 1;
}

/* --- Virtual /dev directory wrapper (injects video10 and video11) --- */
#define DEV_WRAP_MAGIC 0x46503544U
struct dev_dir_wrap {
    uint32_t magic;
    void *real_dir;
    int synthetic_idx; /* 0 = video10, 1 = video11, 2 = done */
    struct b_dirent synth_ent;
};

#define MAX_DEV_WRAPS 16
static struct dev_dir_wrap *g_dev_wraps[MAX_DEV_WRAPS];
static b_pthread_mutex_t g_lock = {0};

static int is_dev_wrap(void *dirp) {
    for (int i = 0; i < MAX_DEV_WRAPS; i++) {
        if (g_dev_wraps[i] == (struct dev_dir_wrap *)dirp) return i;
    }
    return -1;
}

void *opendir(const char *name) {
    resolve_real();
    void *d = real_opendir(name);
    if (!d) return NULL;
    if (name && (strcmp(name, "/dev") == 0 || strcmp(name, "/dev/") == 0)) {
        struct dev_dir_wrap *w = calloc(1, sizeof(*w));
        if (w) {
            w->magic = DEV_WRAP_MAGIC;
            w->real_dir = d;
            w->synthetic_idx = 0;
            pthread_mutex_lock(&g_lock);
            int placed = 0;
            for (int i = 0; i < MAX_DEV_WRAPS; i++) {
                if (!g_dev_wraps[i]) {
                    g_dev_wraps[i] = w;
                    placed = 1;
                    break;
                }
            }
            pthread_mutex_unlock(&g_lock);
            if (placed) return (void *)w;
            free(w);
        }
    }
    return d;
}

struct b_dirent *readdir(void *dirp) {
    resolve_real();
    pthread_mutex_lock(&g_lock);
    int idx = is_dev_wrap(dirp);
    struct dev_dir_wrap *w = (idx >= 0) ? g_dev_wraps[idx] : NULL;
    pthread_mutex_unlock(&g_lock);

    if (!w) return real_readdir(dirp);

    if (w->synthetic_idx == 0) {
        struct b_dirent *e = real_readdir(w->real_dir);
        if (e) return e;
    }
    if (w->synthetic_idx < 2) {
        memset(&w->synth_ent, 0, sizeof(w->synth_ent));
        w->synth_ent.d_ino = 90010ULL + (uint64_t)w->synthetic_idx;
        w->synth_ent.d_off = 90010LL + (int64_t)w->synthetic_idx;
        w->synth_ent.d_reclen = sizeof(w->synth_ent);
        w->synth_ent.d_type = B_DT_CHR;
        if (w->synthetic_idx == 0) {
            strncpy(w->synth_ent.d_name, "video10", sizeof(w->synth_ent.d_name) - 1);
        } else {
            strncpy(w->synth_ent.d_name, "video11", sizeof(w->synth_ent.d_name) - 1);
        }
        w->synthetic_idx++;
        return &w->synth_ent;
    }
    return NULL;
}

int closedir(void *dirp) {
    resolve_real();
    pthread_mutex_lock(&g_lock);
    int idx = is_dev_wrap(dirp);
    struct dev_dir_wrap *w = NULL;
    if (idx >= 0) {
        w = g_dev_wraps[idx];
        g_dev_wraps[idx] = NULL;
    }
    pthread_mutex_unlock(&g_lock);
    if (w) {
        int rc = real_closedir(w->real_dir);
        free(w);
        return rc;
    }
    return real_closedir(dirp);
}

/* --- Virtual V4L2 camera device state --- */
#define MAX_VCAMS 16
#define MAX_BUFS  4
#define CAM_SOCK_PATH "/run/fp5-appsupport/cam/cam.sock"
#define CMD_START 1U
#define CMD_STOP  2U
#define FRAME_MAGIC 0x46503543U

struct vcam_state {
    int refcount;
    int cam_id;       /* 0 = rear, 1 = front */
    int memfd;        /* backing memfd */
    uint32_t width;
    uint32_t height;
    uint32_t fps;
    uint32_t buf_count;
    uint32_t slot_size;
    uint8_t *mapped;
    size_t   mapped_len;
    int streaming;
    int sock_fd;
    uint32_t seq;
    /* Simple FIFO queue of queued buffer indices */
    uint32_t q[MAX_BUFS * 2];
    int q_head;
    int q_tail;
    int q_len;
    b_pthread_mutex_t io_lock;
};

struct fd_entry {
    int fd;
    struct vcam_state *st;
};

static struct fd_entry g_fds[MAX_VCAMS];

static struct vcam_state *find_vcam_locked(int fd) {
    for (int i = 0; i < MAX_VCAMS; i++) {
        if (g_fds[i].st && g_fds[i].fd == fd) return g_fds[i].st;
    }
    return NULL;
}

static struct vcam_state *get_vcam(int fd) {
    pthread_mutex_lock(&g_lock);
    struct vcam_state *st = find_vcam_locked(fd);
    pthread_mutex_unlock(&g_lock);
    return st;
}

static int parse_vcam_path(const char *path) {
    if (!path) return -1;
    if (strcmp(path, "/dev/video10") == 0) return 0;
    if (strcmp(path, "/dev/video11") == 0) return 1;
    return -1;
}

static int open_vcam(int cam_id) {
    int fd = (int)syscall(B_SYS_memfd_create, cam_id == 0 ? "fp5_cam_rear" : "fp5_cam_front", B_MFD_CLOEXEC);
    if (fd < 0) return -1;

    struct vcam_state *st = calloc(1, sizeof(*st));
    if (!st) {
        real_close(fd);
        B_ERRNO = B_ENOMEM;
        return -1;
    }
    st->refcount = 1;
    st->cam_id = cam_id;
    st->memfd = fd;
    st->width = 640;
    st->height = 480;
    st->fps = 30;
    st->sock_fd = -1;

    pthread_mutex_lock(&g_lock);
    int placed = 0;
    for (int i = 0; i < MAX_VCAMS; i++) {
        if (!g_fds[i].st) {
            g_fds[i].fd = fd;
            g_fds[i].st = st;
            placed = 1;
            break;
        }
    }
    pthread_mutex_unlock(&g_lock);
    if (!placed) {
        free(st);
        real_close(fd);
        B_ERRNO = B_ENOMEM;
        return -1;
    }
    return fd;
}

static void vcam_stop_stream_locked(struct vcam_state *st) {
    if (st->sock_fd >= 0) {
        uint32_t msg[4] = { CMD_STOP, (uint32_t)st->cam_id, 0, 0 };
        (void)send(st->sock_fd, msg, sizeof(msg), 0);
        real_close(st->sock_fd);
        st->sock_fd = -1;
    }
    st->streaming = 0;
    st->q_head = st->q_tail = st->q_len = 0;
}

static void vcam_release_fd(int fd) {
    struct vcam_state *st = NULL;
    int last_ref = 0;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < MAX_VCAMS; i++) {
        if (g_fds[i].st && g_fds[i].fd == fd) {
            st = g_fds[i].st;
            g_fds[i].st = NULL;
            g_fds[i].fd = -1;
            st->refcount--;
            if (st->refcount <= 0) last_ref = 1;
            break;
        }
    }
    pthread_mutex_unlock(&g_lock);

    if (st && last_ref) {
        pthread_mutex_lock(&st->io_lock);
        vcam_stop_stream_locked(st);
        if (st->mapped && st->mapped != B_MAP_FAILED) {
            munmap(st->mapped, st->mapped_len);
            st->mapped = NULL;
            st->mapped_len = 0;
        }
        pthread_mutex_unlock(&st->io_lock);
        free(st);
    }
}

int __open_2(const char *pathname, int flags) {
    resolve_real();
    int cam_id = parse_vcam_path(pathname);
    if (cam_id >= 0) return open_vcam(cam_id);
    return real_open_2(pathname, flags);
}

int open(const char *pathname, int flags, ...) {
    resolve_real();
    int cam_id = parse_vcam_path(pathname);
    if (cam_id >= 0) return open_vcam(cam_id);
    uint32_t mode = 0;
    if (flags & 0100) { /* O_CREAT */
        va_list ap;
        va_start(ap, flags);
        mode = va_arg(ap, uint32_t);
        va_end(ap);
        return real_open(pathname, flags, mode);
    }
    return real_open(pathname, flags);
}

int dup(int oldfd) {
    resolve_real();
    int newfd = real_dup(oldfd);
    if (newfd >= 0) {
        pthread_mutex_lock(&g_lock);
        struct vcam_state *st = find_vcam_locked(oldfd);
        if (st) {
            for (int i = 0; i < MAX_VCAMS; i++) {
                if (!g_fds[i].st) {
                    g_fds[i].fd = newfd;
                    g_fds[i].st = st;
                    st->refcount++;
                    break;
                }
            }
        }
        pthread_mutex_unlock(&g_lock);
    }
    return newfd;
}

int close(int fd) {
    resolve_real();
    vcam_release_fd(fd);
    return real_close(fd);
}

int android_fdsan_close_with_tag(int fd, uint64_t tag) {
    resolve_real();
    vcam_release_fd(fd);
    if (real_fdsan_close) return real_fdsan_close(fd, tag);
    return real_close(fd);
}

static int recv_exact_fd(int sfd, void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    size_t got = 0;
    while (got < n) {
        b_ssize_t r = recv(sfd, p + got, n - got, 0);
        if (r <= 0) return -1;
        got += (size_t)r;
    }
    return 0;
}

static int vcam_connect_stream(struct vcam_state *st) {
    int sfd = socket(B_AF_UNIX, B_SOCK_STREAM, 0);
    if (sfd < 0) return -1;

    struct b_sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = B_AF_UNIX;
    strncpy(addr.sun_path, CAM_SOCK_PATH, sizeof(addr.sun_path) - 1);

    if (connect(sfd, &addr, (uint32_t)(2 + strlen(addr.sun_path) + 1)) < 0) {
        real_close(sfd);
        return -1;
    }

    uint32_t cmd[4] = { CMD_START, (uint32_t)st->cam_id, st->width, st->height };
    if (send(sfd, cmd, sizeof(cmd), 0) != (b_ssize_t)sizeof(cmd)) {
        real_close(sfd);
        return -1;
    }
    return sfd;
}

static uint32_t align_page(uint32_t sz) {
    return (sz + 4095U) & ~4095U;
}

static int handle_vcam_ioctl(struct vcam_state *st, uint32_t req, void *arg) {
    switch (req) {
    case VIDIOC_QUERYCAP: {
        struct v4l2_capability *cap = (struct v4l2_capability *)arg;
        memset(cap, 0, sizeof(*cap));
        strncpy((char *)cap->driver, "fp5-cam", sizeof(cap->driver) - 1);
        strncpy((char *)cap->card, st->cam_id == 0 ? "FP5 Rear Camera" : "FP5 Front Camera", sizeof(cap->card) - 1);
        strncpy((char *)cap->bus_info, st->cam_id == 0 ? "platform:fp5-cam0" : "platform:fp5-cam1", sizeof(cap->bus_info) - 1);
        cap->version = 0x00050400U;
        cap->capabilities = V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_STREAMING | V4L2_CAP_DEVICE_CAPS;
        cap->device_caps = V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_STREAMING;
        return 0;
    }
    case VIDIOC_ENUM_FMT: {
        struct v4l2_fmtdesc *f = (struct v4l2_fmtdesc *)arg;
        if (f->type != V4L2_BUF_TYPE_VIDEO_CAPTURE || f->index > 0) {
            B_ERRNO = B_EINVAL;
            return -1;
        }
        f->flags = 1; /* V4L2_FMT_FLAG_COMPRESSED */
        f->pixelformat = V4L2_PIX_FMT_MJPEG;
        strncpy((char *)f->description, "Motion-JPEG", sizeof(f->description) - 1);
        return 0;
    }
    case VIDIOC_ENUM_FRAMESIZES: {
        struct v4l2_frmsizeenum *fs = (struct v4l2_frmsizeenum *)arg;
        if (fs->pixel_format != V4L2_PIX_FMT_MJPEG) {
            B_ERRNO = B_EINVAL;
            return -1;
        }
        fs->type = V4L2_FRMSIZE_TYPE_DISCRETE;
        if (fs->index == 0) {
            fs->discrete.width = 320;
            fs->discrete.height = 240;
            return 0;
        } else if (fs->index == 1) {
            fs->discrete.width = 640;
            fs->discrete.height = 480;
            return 0;
        } else if (fs->index == 2) {
            fs->discrete.width = 1280;
            fs->discrete.height = 720;
            return 0;
        }
        B_ERRNO = B_EINVAL;
        return -1;
    }
    case VIDIOC_ENUM_FRAMEINTERVALS: {
        struct v4l2_frmivalenum *fi = (struct v4l2_frmivalenum *)arg;
        if (fi->pixel_format != V4L2_PIX_FMT_MJPEG) {
            B_ERRNO = B_EINVAL;
            return -1;
        }
        fi->type = V4L2_FRMIVAL_TYPE_DISCRETE;
        if (fi->index == 0) {
            fi->discrete.numerator = 1;
            fi->discrete.denominator = 30;
            return 0;
        } else if (fi->index == 1) {
            fi->discrete.numerator = 1;
            fi->discrete.denominator = 15;
            return 0;
        }
        B_ERRNO = B_EINVAL;
        return -1;
    }
    case VIDIOC_G_FMT:
    case VIDIOC_S_FMT:
    case VIDIOC_TRY_FMT: {
        struct v4l2_format *fmt = (struct v4l2_format *)arg;
        if (fmt->type != V4L2_BUF_TYPE_VIDEO_CAPTURE) {
            B_ERRNO = B_EINVAL;
            return -1;
        }
        pthread_mutex_lock(&st->io_lock);
        uint32_t w = st->width, h = st->height;
        if (req != VIDIOC_G_FMT) {
            if (fmt->fmt.pix.width >= 1280 && fmt->fmt.pix.height >= 720) {
                w = 1280; h = 720;
            } else if (fmt->fmt.pix.width <= 352 && fmt->fmt.pix.height <= 288) {
                w = 320; h = 240;
            } else {
                w = 640; h = 480;
            }
            if (req == VIDIOC_S_FMT) {
                st->width = w;
                st->height = h;
            }
        }
        fmt->fmt.pix.width = w;
        fmt->fmt.pix.height = h;
        fmt->fmt.pix.pixelformat = V4L2_PIX_FMT_MJPEG;
        fmt->fmt.pix.field = V4L2_FIELD_NONE;
        fmt->fmt.pix.bytesperline = 0;
        fmt->fmt.pix.sizeimage = w * h * 2U;
        fmt->fmt.pix.colorspace = V4L2_COLORSPACE_SRGB;
        pthread_mutex_unlock(&st->io_lock);
        return 0;
    }
    case VIDIOC_G_PARM:
    case VIDIOC_S_PARM: {
        struct v4l2_streamparm *sp = (struct v4l2_streamparm *)arg;
        if (sp->type != V4L2_BUF_TYPE_VIDEO_CAPTURE) {
            B_ERRNO = B_EINVAL;
            return -1;
        }
        pthread_mutex_lock(&st->io_lock);
        if (req == VIDIOC_S_PARM && sp->parm.capture.timeperframe.numerator > 0 &&
            sp->parm.capture.timeperframe.denominator > 0) {
            st->fps = (sp->parm.capture.timeperframe.denominator >= 22U * sp->parm.capture.timeperframe.numerator) ? 30U : 15U;
        }
        sp->parm.capture.capability = 0x1000; /* V4L2_CAP_TIMEPERFRAME */
        sp->parm.capture.timeperframe.numerator = 1;
        sp->parm.capture.timeperframe.denominator = st->fps ? st->fps : 30;
        pthread_mutex_unlock(&st->io_lock);
        return 0;
    }
    case VIDIOC_REQBUFS: {
        struct v4l2_requestbuffers *rb = (struct v4l2_requestbuffers *)arg;
        if (rb->type != V4L2_BUF_TYPE_VIDEO_CAPTURE || rb->memory != V4L2_MEMORY_MMAP) {
            B_ERRNO = B_EINVAL;
            return -1;
        }
        pthread_mutex_lock(&st->io_lock);
        if (st->mapped && st->mapped != B_MAP_FAILED) {
            munmap(st->mapped, st->mapped_len);
            st->mapped = NULL;
            st->mapped_len = 0;
        }
        if (rb->count == 0) {
            vcam_stop_stream_locked(st);
            st->buf_count = 0;
            pthread_mutex_unlock(&st->io_lock);
            return 0;
        }
        uint32_t cnt = rb->count;
        if (cnt > MAX_BUFS) cnt = MAX_BUFS;
        uint32_t slot = align_page(st->width * st->height * 2U);
        size_t total = (size_t)slot * cnt;
        if (ftruncate(st->memfd, (b_off_t)total) < 0) {
            pthread_mutex_unlock(&st->io_lock);
            B_ERRNO = B_ENOMEM;
            return -1;
        }
        void *ptr = mmap(NULL, total, B_PROT_READ | B_PROT_WRITE, B_MAP_SHARED, st->memfd, 0);
        if (ptr == B_MAP_FAILED) {
            pthread_mutex_unlock(&st->io_lock);
            B_ERRNO = B_ENOMEM;
            return -1;
        }
        st->mapped = (uint8_t *)ptr;
        st->mapped_len = total;
        st->slot_size = slot;
        st->buf_count = cnt;
        st->q_head = st->q_tail = st->q_len = 0;
        rb->count = cnt;
        pthread_mutex_unlock(&st->io_lock);
        return 0;
    }
    case VIDIOC_QUERYBUF: {
        struct v4l2_buffer *b = (struct v4l2_buffer *)arg;
        pthread_mutex_lock(&st->io_lock);
        if (b->index >= st->buf_count) {
            pthread_mutex_unlock(&st->io_lock);
            B_ERRNO = B_EINVAL;
            return -1;
        }
        b->type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        b->memory = V4L2_MEMORY_MMAP;
        b->length = st->width * st->height * 2U;
        b->bytesused = 0;
        b->flags = V4L2_BUF_FLAG_MAPPED;
        b->field = V4L2_FIELD_NONE;
        b->m.offset = b->index * st->slot_size;
        pthread_mutex_unlock(&st->io_lock);
        return 0;
    }
    case VIDIOC_QBUF: {
        struct v4l2_buffer *b = (struct v4l2_buffer *)arg;
        pthread_mutex_lock(&st->io_lock);
        if (b->index >= st->buf_count || st->q_len >= MAX_BUFS * 2) {
            pthread_mutex_unlock(&st->io_lock);
            B_ERRNO = B_EINVAL;
            return -1;
        }
        st->q[st->q_tail] = b->index;
        st->q_tail = (st->q_tail + 1) % (MAX_BUFS * 2);
        st->q_len++;
        b->flags = V4L2_BUF_FLAG_MAPPED | V4L2_BUF_FLAG_QUEUED;
        pthread_mutex_unlock(&st->io_lock);
        return 0;
    }
    case VIDIOC_STREAMON: {
        pthread_mutex_lock(&st->io_lock);
        if (!st->streaming) {
            int sfd = vcam_connect_stream(st);
            if (sfd < 0) {
                pthread_mutex_unlock(&st->io_lock);
                B_ERRNO = B_EIO;
                return -1;
            }
            st->sock_fd = sfd;
            st->streaming = 1;
            st->seq = 0;
        }
        pthread_mutex_unlock(&st->io_lock);
        return 0;
    }
    case VIDIOC_STREAMOFF: {
        pthread_mutex_lock(&st->io_lock);
        vcam_stop_stream_locked(st);
        pthread_mutex_unlock(&st->io_lock);
        return 0;
    }
    case VIDIOC_DQBUF: {
        struct v4l2_buffer *b = (struct v4l2_buffer *)arg;
        pthread_mutex_lock(&st->io_lock);
        if (!st->streaming || st->sock_fd < 0 || st->q_len == 0 || !st->mapped) {
            pthread_mutex_unlock(&st->io_lock);
            B_ERRNO = B_EAGAIN;
            return -1;
        }
        uint32_t idx = st->q[st->q_head];
        st->q_head = (st->q_head + 1) % (MAX_BUFS * 2);
        st->q_len--;
        int sfd = st->sock_fd;
        uint8_t *slot_ptr = st->mapped + (size_t)idx * st->slot_size;
        uint32_t max_len = st->width * st->height * 2U;
        pthread_mutex_unlock(&st->io_lock);

        uint32_t fhdr[4];
        if (recv_exact_fd(sfd, fhdr, sizeof(fhdr)) < 0 || fhdr[0] != FRAME_MAGIC) {
            B_ERRNO = B_EIO;
            return -1;
        }
        uint32_t flen = fhdr[3];
        uint32_t read_len = flen <= max_len ? flen : max_len;
        if (recv_exact_fd(sfd, slot_ptr, read_len) < 0) {
            B_ERRNO = B_EIO;
            return -1;
        }
        if (flen > read_len) {
            uint8_t sink_buf[1024];
            uint32_t rem = flen - read_len;
            while (rem > 0) {
                uint32_t chunk = rem > sizeof(sink_buf) ? sizeof(sink_buf) : rem;
                if (recv_exact_fd(sfd, sink_buf, chunk) < 0) break;
                rem -= chunk;
            }
        }

        struct b_timespec ts;
        ts.tv_sec = 0; ts.tv_nsec = 0;
        clock_gettime(B_CLOCK_MONOTONIC, &ts);

        b->index = idx;
        b->type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        b->memory = V4L2_MEMORY_MMAP;
        b->bytesused = read_len;
        b->length = max_len;
        b->flags = V4L2_BUF_FLAG_MAPPED | V4L2_BUF_FLAG_DONE | V4L2_BUF_FLAG_TIMESTAMP_MONOTONIC;
        b->field = V4L2_FIELD_NONE;
        b->timestamp.tv_sec = ts.tv_sec;
        b->timestamp.tv_usec = ts.tv_nsec / 1000;
        b->sequence = ++st->seq;
        b->m.offset = idx * st->slot_size;
        return 0;
    }
    default:
        B_ERRNO = B_EINVAL;
        return -1;
    }
}

int ioctl(int fd, int request, ...) {
    resolve_real();
    va_list ap;
    va_start(ap, request);
    void *arg = va_arg(ap, void *);
    va_end(ap);

    struct vcam_state *st = get_vcam(fd);
    if (st) {
        return handle_vcam_ioctl(st, (uint32_t)request, arg);
    }
    return real_ioctl(fd, request, arg);
}
