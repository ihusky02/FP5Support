/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * fp5-bluetooth-hal.c - Android 13 HIDL android.hardware.bluetooth@1.0::IBluetoothHci
 * service bridging Waydroid's native Bluetooth stack (com.android.bluetooth / Fluoride)
 * to Fairphone 5's physical Qualcomm WCN6856 HCI adapter via host fp5-bt-hci-proxy.
 *
 * Links directly against Waydroid Android 13 Bionic + system HIDL libraries:
 *   android.hardware.bluetooth@1.0.so, libhidlbase.so, libutils.so, liblog.so, libc.so
 */

#include <stdint.h>
#include <stddef.h>
#include <string.h>

/* ---- Android Bionic / Linux ABI declarations (zero glibc header coupling) ---- */

#define AF_UNIX      1
#define SOCK_STREAM  1
#define SOCK_CLOEXEC 02000000
#define SHUT_RDWR    2
#define MSG_WAITALL  0x100
#define EINTR        4
#define ENOENT       2
#define SIGPIPE      13

#define ANDROID_LOG_DEBUG 3
#define ANDROID_LOG_INFO  4
#define ANDROID_LOG_WARN  5
#define ANDROID_LOG_ERROR 6

#define HCI_SOCK_PATH "/run/fp5-appsupport/bt-hci.sock"

#define H4_CMD 0x01
#define H4_ACL 0x02
#define H4_SCO 0x03
#define H4_EVT 0x04

#define BT_STATUS_SUCCESS              0
#define BT_STATUS_TRANSPORT_ERROR      1
#define BT_STATUS_INITIALIZATION_ERROR 2

struct sockaddr_un_abi {
    uint16_t sun_family;
    char     sun_path[108];
};

/* Generously padded opaque pthread types so we never depend on glibc vs Bionic sizeof */
typedef struct { uint64_t opaque[16]; } bionic_mutex_t;
typedef uint64_t bionic_thread_t;

extern int *__errno(void);
extern int socket(int domain, int type, int protocol);
extern int connect(int sockfd, const void *addr, uint32_t addrlen);
extern int shutdown(int sockfd, int how);
extern int close(int fd);
extern long write(int fd, const void *buf, size_t count);
extern long recv(int sockfd, void *buf, size_t len, int flags);
extern int usleep(uint32_t usec);
extern void *malloc(size_t size);
extern void free(void *ptr);
extern void (*signal(int signum, void (*handler)(int)))(int);

extern int pthread_mutex_init(bionic_mutex_t *mutex, const void *attr);
extern int pthread_mutex_lock(bionic_mutex_t *mutex);
extern int pthread_mutex_unlock(bionic_mutex_t *mutex);
extern int pthread_create(bionic_thread_t *thread, const void *attr,
                          void *(*start_routine)(void *), void *arg);
extern int pthread_join(bionic_thread_t thread, void **retval);

extern int __android_log_print(int prio, const char *tag, const char *fmt, ...);

#define LOGI(fmt, ...) __android_log_print(ANDROID_LOG_INFO,  "FP5BtHal", fmt, ##__VA_ARGS__)
#define LOGW(fmt, ...) __android_log_print(ANDROID_LOG_WARN,  "FP5BtHal", fmt, ##__VA_ARGS__)
#define LOGE(fmt, ...) __android_log_print(ANDROID_LOG_ERROR, "FP5BtHal", fmt, ##__VA_ARGS__)

/* ---- Android 13 HIDL / RefBase / libc++ ABI types ---- */

/* std::__1::string on AArch64 Android 13 libc++ (24 bytes, SSO bit0==0, len<<1 in byte 0) */
typedef struct {
    uint8_t bytes[24];
} LibcxxString;

/* android::hardware::hidl_vec<uint8_t> (16 bytes) */
typedef struct {
    uint8_t *mBuffer;
    uint32_t mSize;
    uint8_t  mOwnsBuffer;
    uint8_t  _pad[3];
} HidlVecU8;

/* android::hardware::Return<void> / details::return_status (40 bytes, returned in x8 sret) */
typedef struct {
    int32_t  mException;     /* +0x00: 0 = EX_NONE */
    int32_t  _pad0;          /* +0x04 */
    uint8_t  mMessage[24];   /* +0x08: std::__1::string */
    uint8_t  mCheckedStatus; /* +0x20: 1 = checked */
    uint8_t  _pad1[7];       /* +0x21..0x27 */
} HidlReturnVoid;

typedef struct {
    void **vptr_iface;    /* +0x00: &g_vtable[3] */
    void **vptr_refbase;  /* +0x08: &g_vtable[28] */
    void  *refbase_mRefs; /* +0x10: initialized by android::RefBase::RefBase() */
} Fp5BluetoothHci;

/* Symbols from android.hardware.bluetooth@1.0.so, libhidlbase.so, libutils.so */
extern void *_ZTVN7android8hardware9bluetooth4V1_013IBluetoothHciE[];
extern int32_t _ZN7android8hardware9bluetooth4V1_013IBluetoothHci17registerAsServiceERKNSt3__112basic_stringIcNS4_11char_traitsIcEENS4_9allocatorIcEEEE(
    void *self, const LibcxxString *service_name);

extern void _ZN7android8hardware22configureRpcThreadpoolEmb(size_t maxThreads, uint8_t callerWillJoin);
extern void _ZN7android8hardware17joinRpcThreadpoolEv(void);
extern void _ZN7android8hardware7details13return_statusD2Ev(HidlReturnVoid *self);

extern void _ZN7android7RefBaseC2Ev(void *refbase_ptr);
extern void _ZNK7android7RefBase9incStrongEPKv(const void *refbase_ptr, const void *id);
extern void _ZNK7android7RefBase9decStrongEPKv(const void *refbase_ptr, const void *id);

/* ---- RefBase helpers for virtual-base IBluetoothHciCallbacks ---- */

static int g_cb_owner_tag = 0;

static inline void *iface_to_refbase(void *iface) {
    int64_t *vptr = *(int64_t **)iface;
    int64_t vbase_off = vptr[-3]; /* vtable[-0x18] = virtual base offset for RefBase */
    return (void *)((uint8_t *)iface + vbase_off);
}

static void cb_inc_strong(void *cb) {
    if (cb) {
        _ZNK7android7RefBase9incStrongEPKv(iface_to_refbase(cb), &g_cb_owner_tag);
    }
}

static void cb_dec_strong(void *cb) {
    if (cb) {
        _ZNK7android7RefBase9decStrongEPKv(iface_to_refbase(cb), &g_cb_owner_tag);
    }
}

/* ---- Callbacks virtual dispatch (offsets verified from android.hardware.bluetooth@1.0.so) ---- */

typedef HidlReturnVoid (*cb_init_complete_fn)(void *cb, int32_t status);
typedef HidlReturnVoid (*cb_packet_fn)(void *cb, const HidlVecU8 *pkt);

static void call_cb_init_complete(void *cb, int32_t status) {
    if (!cb) return;
    void **vptr = *(void ***)cb;
    cb_init_complete_fn fn = (cb_init_complete_fn)vptr[0x68 / 8];
    HidlReturnVoid ret = fn(cb, status);
    ret.mCheckedStatus = 1;
    _ZN7android8hardware7details13return_statusD2Ev(&ret);
}

static int call_cb_packet(void *cb, uint8_t h4_type, uint8_t *data, uint32_t len) {
    if (!cb) return -1;
    void **vptr = *(void ***)cb;
    size_t slot = 0;
    if (h4_type == H4_EVT)      slot = 0x70 / 8;
    else if (h4_type == H4_ACL) slot = 0x78 / 8;
    else if (h4_type == H4_SCO) slot = 0x80 / 8;
    else return 0;

    HidlVecU8 vec;
    vec.mBuffer = data;
    vec.mSize = len;
    vec.mOwnsBuffer = 0;
    vec._pad[0] = vec._pad[1] = vec._pad[2] = 0;

    cb_packet_fn fn = (cb_packet_fn)vptr[slot];
    HidlReturnVoid ret = fn(cb, &vec);
    int ok = (ret.mException == 0);
    ret.mCheckedStatus = 1;
    _ZN7android8hardware7details13return_statusD2Ev(&ret);
    return ok ? 0 : -1;
}

static inline HidlReturnVoid make_ok_return(void) {
    HidlReturnVoid r;
    memset(&r, 0, sizeof(r));
    return r;
}

/* ---- HAL transport state ---- */

static bionic_mutex_t g_state_lock;
static bionic_mutex_t g_tx_lock;
static int g_hci_fd = -1;
static void *g_cb = NULL;
static int g_rx_active = 0;
static bionic_thread_t g_rx_thread = 0;

static int write_all_fd(int fd, const uint8_t *buf, size_t len) {
    size_t off = 0;
    while (off < len) {
        long n = write(fd, buf + off, len - off);
        if (n < 0) {
            if (*__errno() == EINTR) continue;
            return -1;
        }
        if (n == 0) return -1;
        off += (size_t)n;
    }
    return 0;
}

static int recv_all_fd(int fd, uint8_t *buf, size_t len) {
    size_t off = 0;
    while (off < len) {
        long n = recv(fd, buf + off, len - off, MSG_WAITALL);
        if (n < 0) {
            if (*__errno() == EINTR) continue;
            return -1;
        }
        if (n == 0) return -1;
        off += (size_t)n;
    }
    return 0;
}

static void *rx_thread_main(void *arg) {
    (void)arg;
    uint8_t buf[4096];

    pthread_mutex_lock(&g_state_lock);
    int fd = g_hci_fd;
    void *cb = g_cb;
    if (cb) cb_inc_strong(cb);
    pthread_mutex_unlock(&g_state_lock);

    LOGI("HCI RX thread started (fd=%d)", fd);

    while (fd >= 0) {
        uint8_t hdr[2];
        if (recv_all_fd(fd, hdr, 2) < 0) {
            break;
        }
        uint32_t plen = ((uint32_t)hdr[0] << 8) | (uint32_t)hdr[1];
        if (plen < 2 || plen > sizeof(buf)) {
            LOGW("Invalid HCI frame length %u, closing RX", plen);
            break;
        }
        if (recv_all_fd(fd, buf, plen) < 0) {
            break;
        }
        uint8_t h4_type = buf[0];
        if (call_cb_packet(cb, h4_type, buf + 1, plen - 1) < 0) {
            LOGW("Callback transaction failed for H4 type 0x%02x", h4_type);
            break;
        }
    }

    LOGI("HCI RX thread exiting (fd=%d)", fd);
    cb_dec_strong(cb);
    return NULL;
}

static void close_session_locked(void) {
    int fd = g_hci_fd;
    g_hci_fd = -1;
    int had_rx = g_rx_active;
    bionic_thread_t tid = g_rx_thread;
    g_rx_active = 0;
    g_rx_thread = 0;
    void *old_cb = g_cb;
    g_cb = NULL;

    if (fd >= 0) {
        shutdown(fd, SHUT_RDWR);
        close(fd);
    }

    /* Unlock while joining RX thread so it doesn't deadlock if touching state */
    pthread_mutex_unlock(&g_state_lock);
    if (had_rx) {
        pthread_join(tid, NULL);
    }
    cb_dec_strong(old_cb);
    pthread_mutex_lock(&g_state_lock);
}

static int connect_hci_proxy(void) {
    struct sockaddr_un_abi addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, HCI_SOCK_PATH, sizeof(addr.sun_path) - 1);

    for (int attempt = 0; attempt < 5; attempt++) {
        int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd < 0) return -1;
        if (connect(fd, &addr, (uint32_t)sizeof(addr)) == 0) {
            return fd;
        }
        int err = *__errno();
        close(fd);
        if (err == ENOENT) {
            /* Host is in shared Sailfish mode; do not stall */
            return -1;
        }
        usleep(100000);
    }
    return -1;
}

static int send_h4_packet(uint8_t h4_type, const HidlVecU8 *vec) {
    if (!vec || !vec->mBuffer || vec->mSize == 0 || vec->mSize > 4092) {
        return -1;
    }

    uint8_t stack_buf[4096];
    uint32_t total_payload = 1 + vec->mSize;
    stack_buf[0] = (uint8_t)((total_payload >> 8) & 0xFF);
    stack_buf[1] = (uint8_t)(total_payload & 0xFF);
    stack_buf[2] = h4_type;
    memcpy(stack_buf + 3, vec->mBuffer, vec->mSize);

    pthread_mutex_lock(&g_tx_lock);
    int fd = g_hci_fd;
    int rc = -1;
    if (fd >= 0) {
        rc = write_all_fd(fd, stack_buf, (size_t)(total_payload + 2));
    }
    pthread_mutex_unlock(&g_tx_lock);
    return rc;
}

/* ---- IBluetoothHci vtable overrides ---- */

static HidlReturnVoid fp5_initialize(void *self, void **sp_cb) {
    (void)self;
    void *cb = sp_cb ? *sp_cb : NULL;
    LOGI("initialize() called (cb=%p)", cb);

    pthread_mutex_lock(&g_state_lock);
    close_session_locked();

    if (!cb) {
        pthread_mutex_unlock(&g_state_lock);
        return make_ok_return();
    }

    int fd = connect_hci_proxy();
    if (fd < 0) {
        LOGW("Cannot connect to %s (errno=%d) - host likely in Sailfish shared BT mode",
             HCI_SOCK_PATH, *__errno());
        pthread_mutex_unlock(&g_state_lock);
        call_cb_init_complete(cb, BT_STATUS_INITIALIZATION_ERROR);
        return make_ok_return();
    }

    cb_inc_strong(cb);
    g_hci_fd = fd;
    g_cb = cb;

    if (pthread_create(&g_rx_thread, NULL, rx_thread_main, NULL) != 0) {
        LOGE("pthread_create failed for HCI RX thread");
        close_session_locked();
        pthread_mutex_unlock(&g_state_lock);
        call_cb_init_complete(cb, BT_STATUS_INITIALIZATION_ERROR);
        return make_ok_return();
    }
    g_rx_active = 1;
    cb_inc_strong(cb); /* Local ref for init_complete outside lock */
    pthread_mutex_unlock(&g_state_lock);

    LOGI("Connected to host %s (fd=%d), reporting INITIALIZATION_SUCCESS", HCI_SOCK_PATH, fd);
    call_cb_init_complete(cb, BT_STATUS_SUCCESS);
    cb_dec_strong(cb);
    return make_ok_return();
}

static HidlReturnVoid fp5_sendHciCommand(void *self, const HidlVecU8 *command) {
    (void)self;
    if (send_h4_packet(H4_CMD, command) < 0) {
        LOGW("sendHciCommand failed (len=%u)", command ? command->mSize : 0);
    }
    return make_ok_return();
}

static HidlReturnVoid fp5_sendAclData(void *self, const HidlVecU8 *data) {
    (void)self;
    if (send_h4_packet(H4_ACL, data) < 0) {
        LOGW("sendAclData failed (len=%u)", data ? data->mSize : 0);
    }
    return make_ok_return();
}

static HidlReturnVoid fp5_sendScoData(void *self, const HidlVecU8 *data) {
    (void)self;
    if (send_h4_packet(H4_SCO, data) < 0) {
        LOGW("sendScoData failed (len=%u)", data ? data->mSize : 0);
    }
    return make_ok_return();
}

static HidlReturnVoid fp5_close(void *self) {
    (void)self;
    LOGI("close() called");
    pthread_mutex_lock(&g_state_lock);
    close_session_locked();
    pthread_mutex_unlock(&g_state_lock);
    return make_ok_return();
}

static void fp5_noop_dtor(void *self) {
    (void)self;
}

/* ---- Service initialization & Bionic _start ---- */

static void *g_vtable[34];
static Fp5BluetoothHci g_service;

int main(int argc, char **argv, char **envp) {
    (void)argc;
    (void)argv;
    (void)envp;

    signal(SIGPIPE, (void (*)(int))1);
    pthread_mutex_init(&g_state_lock, NULL);
    pthread_mutex_init(&g_tx_lock, NULL);

    /* Clone android::hardware::bluetooth::V1_0::IBluetoothHci vtable verbatim */
    memcpy(g_vtable, _ZTVN7android8hardware9bluetooth4V1_013IBluetoothHciE, sizeof(g_vtable));

    /* Override the 5 pure-virtual IBluetoothHci methods (+0x68..+0x88 from vptr = idx 16..20) */
    g_vtable[14] = (void *)fp5_noop_dtor;
    g_vtable[15] = (void *)fp5_noop_dtor;
    g_vtable[16] = (void *)fp5_initialize;
    g_vtable[17] = (void *)fp5_sendHciCommand;
    g_vtable[18] = (void *)fp5_sendAclData;
    g_vtable[19] = (void *)fp5_sendScoData;
    g_vtable[20] = (void *)fp5_close;
    g_vtable[28] = (void *)fp5_noop_dtor;
    g_vtable[29] = (void *)fp5_noop_dtor;

    /* Construct RefBase subobject at +0x08, then install our vptrs */
    memset(&g_service, 0, sizeof(g_service));
    _ZN7android7RefBaseC2Ev(&g_service.vptr_refbase);
    g_service.vptr_iface = &g_vtable[3];
    g_service.vptr_refbase = &g_vtable[28];

    /* Keep permanent strong reference on singleton service */
    _ZNK7android7RefBase9incStrongEPKv(&g_service.vptr_refbase, &g_service);

    _ZN7android8hardware22configureRpcThreadpoolEmb(2, 1);

    /* std::__1::string("default") in AArch64 libc++ SSO representation */
    LibcxxString svc_name;
    memset(&svc_name, 0, sizeof(svc_name));
    svc_name.bytes[0] = (uint8_t)(7 << 1);
    memcpy(&svc_name.bytes[1], "default", 8);

    int32_t st = _ZN7android8hardware9bluetooth4V1_013IBluetoothHci17registerAsServiceERKNSt3__112basic_stringIcNS4_11char_traitsIcEENS4_9allocatorIcEEEE(
        &g_service, &svc_name);
    if (st != 0) {
        LOGE("registerAsService(\"default\") failed: %d", st);
        return 1;
    }

    LOGI("Registered android.hardware.bluetooth@1.0::IBluetoothHci/default (FP5 HCI Bridge)");
    _ZN7android8hardware17joinRpcThreadpoolEv();
    return 0;
}

struct bionic_structors {
    void (**preinit_array)(void);
    void (**init_array)(void);
    void (**fini_array)(void);
};

extern void __libc_init(void *raw_args, void (*onexit)(void),
                        int (*slingshot)(int, char **, char **),
                        const struct bionic_structors *structors) __attribute__((noreturn));

static void _start_main(void *raw_args) __attribute__((used, noreturn));
static void _start_main(void *raw_args) {
    static void (*empty_arr[2])(void) = { (void (*)(void))-1, (void (*)(void))0 };
    static const struct bionic_structors s = { empty_arr, empty_arr, empty_arr };
    __libc_init(raw_args, NULL, main, &s);
}

__asm__(
    ".text\n"
    ".global _start\n"
    ".type _start, %function\n"
    "_start:\n"
    "  mov x29, #0\n"
    "  mov x30, #0\n"
    "  mov x0, sp\n"
    "  b _start_main\n"
);
