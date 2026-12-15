/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * fp5-bt-hci-proxy.c - Low-level Bluetooth H4 HCI User-Channel / VHCI Bridge
 * for Fairphone 5 Sailfish OS (FP5-AppSupport).
 *
 * Bridges raw Bluetooth H4 frames between the host's physical hci0 adapter
 * (backed by Qualcomm android.hardware.bluetooth@1.0-service-qti via bluebinder)
 * using Linux HCI_CHANNEL_USER and a UNIX/TCP transport consumed inside the
 * Android container.
 *
 * Built statically for aarch64 so it runs cleanly on Sailfish OS 5.0/5.1 and
 * inside the Android LXC namespace without libc version coupling.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#ifndef AF_BLUETOOTH
#define AF_BLUETOOTH 31
#endif
#ifndef BTPROTO_HCI
#define BTPROTO_HCI 1
#endif
#ifndef HCI_CHANNEL_USER
#define HCI_CHANNEL_USER 1
#endif

#define HCIDEVUP      _IOW('H', 201, int)
#define HCIDEVDOWN    _IOW('H', 202, int)
#define HCIGETDEVLIST _IOR('H', 210, int)
#define HCIGETDEVINFO _IOR('H', 211, int)

struct sockaddr_hci {
    sa_family_t hci_family;
    uint16_t    hci_dev;
    uint16_t    hci_channel;
};

struct hci_dev_req {
    uint16_t dev_id;
    uint32_t dev_opt;
};

struct hci_dev_list_req {
    uint16_t dev_num;
    struct hci_dev_req dev_req[16];
};

struct hci_dev_info {
    uint16_t dev_id;
    char     name[8];
    uint8_t  bdaddr[6];
    uint32_t flags;
    uint8_t  type;
    uint8_t  features[8];
    uint32_t pkt_type;
    uint32_t link_policy;
    uint32_t link_mode;
    uint16_t acl_mtu;
    uint16_t acl_pkts;
    uint16_t sco_mtu;
    uint16_t sco_pkts;
    uint32_t stat[10];
};

static volatile sig_atomic_t g_stop = 0;

static void on_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

static int probe_bluetooth(void) {
    int fd = socket(AF_BLUETOOTH, SOCK_RAW | SOCK_CLOEXEC, BTPROTO_HCI);
    int has_vhci = (access("/dev/vhci", R_OK | W_OK) == 0);
    int has_hwbinder = (access("/dev/hwbinder", R_OK | W_OK) == 0);

    printf("{\"af_bluetooth\":%s,\"vhci\":%s,\"hwbinder\":%s,\"adapters\":[",
           fd >= 0 ? "true" : "false",
           has_vhci ? "true" : "false",
           has_hwbinder ? "true" : "false");

    if (fd >= 0) {
        struct hci_dev_list_req dl;
        memset(&dl, 0, sizeof(dl));
        dl.dev_num = 16;
        if (ioctl(fd, HCIGETDEVLIST, &dl) == 0) {
            for (int i = 0; i < dl.dev_num; i++) {
                struct hci_dev_info di;
                memset(&di, 0, sizeof(di));
                di.dev_id = dl.dev_req[i].dev_id;
                if (ioctl(fd, HCIGETDEVINFO, &di) == 0) {
                    if (i > 0) printf(",");
                    printf("{\"id\":%u,\"name\":\"%.8s\",\"bdaddr\":\"%02X:%02X:%02X:%02X:%02X:%02X\",\"up\":%s}",
                           di.dev_id,
                           di.name,
                           di.bdaddr[5], di.bdaddr[4], di.bdaddr[3],
                           di.bdaddr[2], di.bdaddr[1], di.bdaddr[0],
                           (di.flags & 1) ? "true" : "false");
                }
            }
        }
        close(fd);
    }
    printf("]}\n");
    return 0;
}

static int open_hci_user_channel(uint16_t dev_id) {
    int ctrl = socket(AF_BLUETOOTH, SOCK_RAW | SOCK_CLOEXEC, BTPROTO_HCI);
    if (ctrl < 0) {
        perror("socket(AF_BLUETOOTH)");
        return -1;
    }
    /* Kernel requires device to be DOWN before binding HCI_CHANNEL_USER */
    if (ioctl(ctrl, HCIDEVDOWN, dev_id) < 0 && errno != EALREADY) {
        fprintf(stderr, "warn: HCIDEVDOWN(hci%u): %s\n", dev_id, strerror(errno));
    }
    close(ctrl);

    int fd = socket(AF_BLUETOOTH, SOCK_RAW | SOCK_CLOEXEC, BTPROTO_HCI);
    if (fd < 0) {
        perror("socket(AF_BLUETOOTH user)");
        return -1;
    }
    struct sockaddr_hci addr;
    memset(&addr, 0, sizeof(addr));
    addr.hci_family = AF_BLUETOOTH;
    addr.hci_dev = dev_id;
    addr.hci_channel = HCI_CHANNEL_USER;

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind(HCI_CHANNEL_USER)");
        close(fd);
        return -1;
    }
    return fd;
}

static int write_all(int fd, const uint8_t *buf, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t n = write(fd, buf + off, len - off);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        off += (size_t)n;
    }
    return 0;
}

static void pump_pair(int hci_fd, int peer_fd, int is_vhci_local) {
    uint8_t buf[4096];
    struct pollfd pfds[2];
    pfds[0].fd = hci_fd;
    pfds[0].events = POLLIN;
    pfds[1].fd = peer_fd;
    pfds[1].events = POLLIN;

    while (!g_stop) {
        int r = poll(pfds, 2, 1000);
        if (r < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (r == 0) continue;

        if (pfds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) break;
        if (pfds[1].revents & (POLLERR | POLLHUP | POLLNVAL)) break;

        /* Device -> Peer (framed with uint16 length prefix on stream socket) */
        if (pfds[0].revents & POLLIN) {
            ssize_t n = read(hci_fd, buf + 2, sizeof(buf) - 2);
            if (n <= 0) break;
            if (is_vhci_local && n > 1 && buf[2] == 0xff) {
                /* Skip kernel VHCI vendor notification packet */
                continue;
            }
            buf[0] = (uint8_t)((n >> 8) & 0xFF);
            buf[1] = (uint8_t)(n & 0xFF);
            if (write_all(peer_fd, buf, (size_t)n + 2) < 0) break;
        }

        /* Peer -> Device */
        if (pfds[1].revents & POLLIN) {
            uint8_t hdr[2];
            ssize_t h = recv(peer_fd, hdr, 2, MSG_WAITALL);
            if (h != 2) break;
            size_t plen = ((size_t)hdr[0] << 8) | (size_t)hdr[1];
            if (plen == 0 || plen > sizeof(buf)) break;
            ssize_t b = recv(peer_fd, buf, plen, MSG_WAITALL);
            if (b != (ssize_t)plen) break;
            if (write_all(hci_fd, buf, plen) < 0) break;
        }
    }
}

static int run_server(uint16_t dev_id, const char *sock_path) {
    int hci_fd = open_hci_user_channel(dev_id);
    if (hci_fd < 0) return 1;

    int srv = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (srv < 0) {
        perror("socket(AF_UNIX)");
        close(hci_fd);
        return 1;
    }

    unlink(sock_path);
    struct sockaddr_un un;
    memset(&un, 0, sizeof(un));
    un.sun_family = AF_UNIX;
    snprintf(un.sun_path, sizeof(un.sun_path), "%s", sock_path);

    if (bind(srv, (struct sockaddr *)&un, sizeof(un)) < 0) {
        perror("bind(unix)");
        close(srv);
        close(hci_fd);
        return 1;
    }
    chmod(sock_path, 0660);

    if (listen(srv, 4) < 0) {
        perror("listen");
        close(srv);
        close(hci_fd);
        return 1;
    }

    fprintf(stderr, "[fp5-bt-hci-proxy] Serving hci%u (HCI_CHANNEL_USER) on %s\n", dev_id, sock_path);
    while (!g_stop) {
        struct pollfd p = { .fd = srv, .events = POLLIN };
        int r = poll(&p, 1, 1000);
        if (r <= 0) continue;
        int client = accept4(srv, NULL, NULL, SOCK_CLOEXEC);
        if (client < 0) continue;
        fprintf(stderr, "[fp5-bt-hci-proxy] Container HCI client connected.\n");
        pump_pair(hci_fd, client, 0);
        close(client);
        fprintf(stderr, "[fp5-bt-hci-proxy] Container HCI client disconnected.\n");
    }

    unlink(sock_path);
    close(srv);
    close(hci_fd);
    return 0;
}

static int run_vhci_client(const char *sock_path) {
    int vhci = open("/dev/vhci", O_RDWR | O_CLOEXEC);
    if (vhci < 0) {
        perror("open(/dev/vhci)");
        return 1;
    }
    /* Create primary BR/EDR+LE VHCI controller */
    uint8_t init_pkt[2] = { 0xff, 0x00 };
    if (write(vhci, init_pkt, sizeof(init_pkt)) != sizeof(init_pkt)) {
        perror("vhci init");
        close(vhci);
        return 1;
    }

    int peer = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (peer < 0) {
        perror("socket(AF_UNIX)");
        close(vhci);
        return 1;
    }
    struct sockaddr_un un;
    memset(&un, 0, sizeof(un));
    un.sun_family = AF_UNIX;
    snprintf(un.sun_path, sizeof(un.sun_path), "%s", sock_path);

    if (connect(peer, (struct sockaddr *)&un, sizeof(un)) < 0) {
        perror("connect(unix)");
        close(peer);
        close(vhci);
        return 1;
    }

    fprintf(stderr, "[fp5-bt-hci-proxy] Attached /dev/vhci <-> %s\n", sock_path);
    pump_pair(vhci, peer, 1);
    close(peer);
    close(vhci);
    return 0;
}

static void usage(const char *prog) {
    fprintf(stderr,
            "Usage:\n"
            "  %s --probe\n"
            "  %s --server [--dev 0] [--sock /run/fp5-appsupport/bt-hci.sock]\n"
            "  %s --vhci   [--sock /run/fp5-appsupport/bt-hci.sock]\n",
            prog, prog, prog);
}

int main(int argc, char **argv) {
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    signal(SIGPIPE, SIG_IGN);

    int mode = 0; /* 1=probe, 2=server, 3=vhci */
    uint16_t dev_id = 0;
    const char *sock_path = "/run/fp5-appsupport/bt-hci.sock";

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--probe") == 0) mode = 1;
        else if (strcmp(argv[i], "--server") == 0) mode = 2;
        else if (strcmp(argv[i], "--vhci") == 0) mode = 3;
        else if (strcmp(argv[i], "--dev") == 0 && i + 1 < argc) dev_id = (uint16_t)atoi(argv[++i]);
        else if (strcmp(argv[i], "--sock") == 0 && i + 1 < argc) sock_path = argv[++i];
        else { usage(argv[0]); return 1; }
    }

    if (mode == 1) return probe_bluetooth();
    if (mode == 2) return run_server(dev_id, sock_path);
    if (mode == 3) return run_vhci_client(sock_path);
    usage(argv[0]);
    return 1;
}
