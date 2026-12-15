/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * libfp5_connman_wpa3.so - Enable WPA3-SAE transition mode in Sailfish OS ConnMan
 *
 * Sailfish OS ConnMan 1.38 (libgsupplicant.so.1) only sends key_mgmt="WPA-PSK"
 * to wpa_supplicant over D-Bus, even when the AP advertises WPA2/WPA3-Transition
 * (PSK + SAE + MFP-capable) or WPA3-Personal (SAE). On Qualcomm qca_cld3_wlan,
 * modern 5 GHz routers (e.g. modern dual-band ISP ONT routers) reject MFPC=0 with
 * status_code=30, while enabling pmf=1 without SAE causes qca_cld3_wlan to emit
 * AKM 00-0f-ac:08 (SAE) which wpa_supplicant rejects with reason=20.
 *
 * Preloaded ONLY into connmand (via connman.service.d/10-wpa3-sae.conf) together
 * with pmf=1 and sae_pwe=2 in /etc/wpa_supplicant/wpa_supplicant.conf, this
 * shim upgrades key_mgmt="WPA-PSK" -> "WPA-PSK SAE" in libgsupplicant's GVariant
 * AddNetwork payload so wpa_supplicant v2.11 negotiates WPA3-SAE + PMF on
 * WPA3/transition APs while seamlessly using WPA2-PSK on legacy WPA2 APs.
 *
 * Build (cross-compiled against Sailfish OS glibc libdl.so.2):
 *   aarch64-linux-gnu-gcc -shared -fPIC -O2 -mno-outline-atomics -Wall -Wextra \
 *       -nostdlib -nodefaultlibs -Wl,-soname,libfp5_connman_wpa3.so -Wl,--no-undefined \
 *       fp5_connman_wpa3.c -L<sfos_libs> -ldl -o libfp5_connman_wpa3.so
 */

#define RTLD_NEXT ((void *)-1L)

extern void *dlsym(void *handle, const char *symbol);

static int str_eq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        if (*a != *b) return 0;
        a++;
        b++;
    }
    return *a == *b;
}

void *g_variant_new_string(const char *str) {
    typedef void *(*fn_t)(const char *);
    static fn_t real_fn = 0;
    if (!real_fn) {
        real_fn = (fn_t)dlsym(RTLD_NEXT, "g_variant_new_string");
    }
    if (str_eq(str, "WPA-PSK")) {
        str = "WPA-PSK SAE";
    }
    return real_fn ? real_fn(str) : 0;
}
