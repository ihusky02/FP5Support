# Licensing, Third-Party Notices & Legal Disclaimer

## 1. Original Project License (GPL-3.0-or-later)

All original source code, shell scripts, Python daemons, C preload shims, Android bridge Java sources, systemd service units, desktop launcher definitions, icons, and documentation included in **FP5Support** (`FP5-SailfishOS-OpenSource-Addon`) are licensed under the **GNU General Public License v3.0 or later (GPL-3.0-or-later)**.

See [`LICENSE`](LICENSE) for the complete license text.

Corresponding source code is bundled directly inside this repository for every compiled custom binary:
- `fp5-appsupport/host/prebuilt/gpu/libfp5_hwc_mesa.so` ← `fp5-appsupport/host/src/fp5_hwc_mesa_egl.c`
- `fp5-appsupport/host/prebuilt/gpu/libfp5_gralloc_yuv.so` ← `fp5-appsupport/host/src/fp5_gralloc_yuv.c`
- `fp5-appsupport/host/prebuilt/cam/libfp5_v4l2_cam.so` ← `fp5-appsupport/host/src/fp5_v4l2_cam.c`
- `fp5-appsupport/host/prebuilt/wifi/libfp5_connman_wpa3.so` ← `fp5-appsupport/host/src/fp5_connman_wpa3.c`
- `fp5-appsupport/host/bin/fp5-bt-hci-proxy` ← `fp5-appsupport/host/src/bt-hci-proxy/`
- `fp5-appsupport/overlay/system/bin/hw/android.hardware.bluetooth@1.0-service.fp5` ← `fp5-appsupport/host/src/bt-hal/fp5-bluetooth-hal.c`
- `fp5-appsupport/android-bridge/FP5AppSupportBridge.apk` ← `fp5-appsupport/android-bridge/src/`

---

## 2. Included Third-Party Open-Source Components

### Mesa 3D / Freedreno Turnip (`vulkan.adreno.so`)
- **Component:** `fp5-appsupport/host/prebuilt/gpu/vulkan.adreno.so`
- **Version:** Mesa 26.0.0-devel (`git-5ac41be677`, Freedreno Turnip KGSL Vulkan driver for Qualcomm Adreno 643L)
- **License:** MIT License (see [`LICENSES/MIT-Mesa.txt`](LICENSES/MIT-Mesa.txt))
- **Upstream source:** https://gitlab.freedesktop.org/mesa/mesa

### AOSP Android 13 Bluetooth System Service (`com.android.btservices`)
- **Components:** `fp5-appsupport/overlay/system/apex/com.android.btservices/app/Bluetooth/Bluetooth.apk` and `lib64/libbluetooth_jni.so` (patched in 3 `timerfd_create` call sites from `CLOCK_BOOTTIME_ALARM` to `CLOCK_BOOTTIME` for unprivileged LXC execution)
- **Version:** AOSP Android 13 (`API 33`, `arm64-v8a`)
- **License:** Apache License 2.0 (`Apache-2.0`)
- **Upstream source:** https://android.googlesource.com/platform/packages/modules/Bluetooth

### GalaxyBudsClient Protocol Reference (`harbour-galaxybuds`)
- **Component:** `harbour-galaxybuds/`
- **Attribution:** Samsung Galaxy Buds binary SPP framing, CRC16-CCITT lookup table, service UUIDs, and Buds3 Pro status packet layout are based on the open-source **GalaxyBudsClient** project by Tim Schneeberger and contributors.
- **License:** GNU General Public License v3.0 (GPL-3.0)
- **Upstream project:** https://github.com/TimSchneeb/GalaxyBudsClient

---

## 3. Components Explicitly NOT Included in This Archive

To comply with proprietary EULAs, vendor binary redistribution restrictions, and GPL binary-distribution obligations, this package intentionally **does NOT include**:

1. **Sailfish OS system images (`sailfish.img001`, boot/vendor/dtbo images) or Jolla proprietary packages** — users must install the base Fairphone 5 Sailfish OS community port directly from its official release channel under its applicable terms.
2. **Waydroid / LineageOS Android images (`system.img`, `vendor.img`)** — downloaded directly by the end user's device during installation from official upstream Waydroid servers (`https://ota.waydro.id`, upstream sources at https://github.com/waydroid and https://github.com/LineageOS).
3. **Google Apps (GApps / Google Play Services / Google Play Store)** — proprietary Google software is strictly excluded from this archive. Any optional installation of third-party Android images or app stores is performed independently by the user on their own device.
4. **Sailfish OS RPM packages (`waydroid`, `waydroid-sensors`, `waydroid-gbinder-config-hybris`, `libsailfishapp-launcher`, `pyotherside`)** — installed directly by the user from official Sailfish OS / SailfishOS:Chum repositories.
5. **Qualcomm / Fairphone proprietary firmware or vendor blobs.**

---

## 4. Trademark & Non-Affiliation Notice

This is an independent, unofficial open-source community project. It is **not affiliated with, endorsed by, sponsored by, or officially supported by**:
- **Fairphone B.V.** (*Fairphone*, *Fairphone 5*)
- **Jolla Ltd. / Jollyboys Oy** (*Sailfish OS*, *Silica*, *AppSupport*)
- **Google LLC** (*Android*, *Google Play*, *Google Play Services*, *ANGLE*)
- **Qualcomm Technologies, Inc.** (*Qualcomm*, *Adreno*)
- **Samsung Electronics Co., Ltd.** (*Samsung*, *Galaxy Buds*, *Galaxy Buds3 Pro*)
- **Waydroid** or **LineageOS**

All product names, logos, and trademarks are the property of their respective owners and are used strictly for descriptive compatibility purposes.

---

## 5. Warranty Disclaimer

THIS SOFTWARE IS PROVIDED **"AS IS"**, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE, AND NON-INFRINGEMENT. Modifying system partitions, unlocking a device bootloader, or running container compatibility layers is done entirely at your own risk. The authors and contributors shall not be liable for any data loss, device malfunction, warranty voiding, or damages arising from the use of this software.
