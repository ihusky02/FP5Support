# Fairphone 5 Sailfish OS 5.0.0.72 and Android AppSupport Layer — Technical Documentation

## 1. Purpose and Release Structure

This release provides a clean, ready-to-deploy software setup for running Sailfish OS 5.0.0.72 on the Fairphone 5 alongside a stable, open-source Android 13 compatibility layer. The package is deliberately divided into two independent parts so that the base mobile operating system and the Android runtime can be flashed, maintained, backed up, or reinstalled separately.

The first part is the flashable Sailfish OS system image, rebuilt directly from the Fairphone 5 community alpha3 release with all system-level enhancements integrated into the root filesystem. The second part is a standalone, offline Android AppSupport bundle containing the clean Android 13 system and vendor images, the graphics and microG overlays, the companion applications, the host integration daemons, and an automated installer.

Both packages are completely clean. They contain no personal Google accounts, no application chats or user media, no embedded SSH keys, and no pre-set user passwords. All files are verified with checksums so integrity can be confirmed before flashing or installation.

---

## 2. How This Sailfish OS Build Differs from Stock Alpha 3

The upstream Fairphone 5 Sailfish OS alpha3 image provides a working base port, but it ships with tight root partition headroom, no pre-configured community software stores, no cloud storage integration, and no turnkey Android compatibility layer. This custom build addresses those gaps directly inside the root logical volume so that every addition survives Sailfish OS's first-boot home directory encryption without manual recovery.

### Expanded System Partition and Filesystem Hygiene

The original Sailfish OS root logical volume is expanded by 200 megabytes inside the logical volume image before repacking into the Android sparse format. This provides enough space for the bundled tools, drivers, local packages, and future system updates without running out of space on the root filesystem. Before repacking, both root and home filesystems undergo full integrity checks, and the shadow password file is verified to ensure no passwords are baked into the image.

### Community Stores, Wearable Support, and Cloud Integration

To make a fresh installation immediately useful, the image pre-bundles verified local RPM packages for the SailfishOS Chum repository configuration, the Chum graphical store, the Storeman installer, and Amazfish 3.0.0 with Zepp OS smartwatch support. A post-installation helper script is included to configure regional settings, Polish keyboard and browser defaults, and recommended Fairphone 5 packages in one pass.

For users relying on Google cloud services without wanting heavy background frameworks inside Sailfish OS itself, the image includes a statically compiled ARM64 build of rclone along with user services for mounting Google Drive, performing periodic two-way photo synchronization over Wi-Fi, and opening eight Google web applications via clean PNG icons rendered properly by the Sailfish launcher.

### Networking Fixes for Container Compatibility

Two host networking conflicts affect Sailfish OS when running an LXC Android container:

- **System `dnsmasq` disabled cleanly:** Sailfish OS already resolves host DNS via ConnMan and Waydroid starts its own private `dnsmasq` instance on `waydroid0`. Disabling the redundant system `dnsmasq.service` eliminates both port-53 conflicts and a known 100%-CPU-core loop on `127.0.0.1:53`.
- **ConnMan interface blacklisting and boot ordering:** By default, Sailfish OS's ConnMan prioritizes `ethernet` above `wifi` and `cellular` and auto-connects to new Ethernet-like interfaces. Without blacklisting, ConnMan treats Waydroid's virtual `veth*` link as a "Wired" connection, assigns a link-local address (`169.254.x.x`), replaces the default route with `veth*`, drops Wi-Fi/cellular routing, and clears `/etc/resolv.conf`—breaking DNS and internet access for Aurora Store, WhatsApp, and microG. FP5-AppSupport automatically adds `waydroid0,veth` to `NetworkInterfaceBlacklist` in `/etc/connman/main-custom.conf` and `/etc/connman/main.conf`, and installs a systemd drop-in (`waydroid-container.service.d/10-after-connman.conf`) so `waydroid-container.service` starts after `connman.service` and retains its `iptables` `MASQUERADE` NAT rule.
- **Wi-Fi 6 (5 GHz) WPA3-SAE & PMF Support:** Sailfish OS's ConnMan 1.38 (`libgsupplicant.so.1`) only sends `key_mgmt="WPA-PSK"` to `wpa_supplicant` and ships with `pmf=0`. Modern 5 GHz WPA2/WPA3-Transition routers (such as Huawei ONT / Netiaspot 5 GHz) reject non-PMF associations with IEEE 802.11 `status_code=30`, while enabling `pmf=1` alone triggers a Qualcomm `qca_cld3_wlan` AKM upgrade to `00-0f-ac:08` (`SAE`) that `wpa_supplicant` rejects with `reason=20 (AKMP_NOT_VALID)`. Preloading a lightweight shim (`libfp5_connman_wpa3.so` via `connman.service.d/10-wpa3-sae.conf`) to upgrade `"WPA-PSK"` to `"WPA-PSK SAE"`, combined with `pmf=1` and `sae_pwe=0` in `/etc/wpa_supplicant/wpa_supplicant.conf`, enables seamless Wi-Fi 6 5 GHz 160 MHz WPA3-SAE connectivity (verified at up to ~2.04 Gbps RX / ~1.44 Gbps TX) while maintaining full backward compatibility with legacy WPA2-PSK 2.4 GHz networks.

### Built-In Host Infrastructure for Android Compatibility

All host-side components of the open-source FP5-AppSupport layer are built directly into the Sailfish OS root filesystem. This includes the management utility (`fp5-appsupport`), the Sailfish MCE/cgroup power and CPU governor (`fp5-appsupport-powerd`), the screen-aware GNSS location bridge (`fp5-appsupport-gpsd`), the dual-mode Bluetooth bridge and native C hardware proxy (`fp5-appsupport-btd`, `fp5-bt-hci-proxy`), the event-driven Lipstick notification and app-sync daemon (`fp5-appsupport-notifd`), the Mesa Turnip Vulkan driver (`/opt/fp5-appsupport/gpu/vulkan.adreno.so`), the per-process split-EGL and multi-threaded ARMv8 NEON Wayland presentation shim (`/opt/fp5-appsupport/gpu/libfp5_hwc_mesa.so`, source `fp5_hwc_mesa_egl.c`), and the companion Android bridge application (`FP5AppSupportBridge.apk`).

---

## 3. Architecture of the Standalone Android AppSupport Layer

Official Jolla AppSupport is proprietary and licensed exclusively for selected commercial devices, yet architecturally it consists of an isolated Android container paired with tight host integration into Sailfish OS. The standalone Android layer in this release follows that same principle using entirely open-source software, while resolving several Fairphone 5-specific hardware and software conflicts.

### Lightweight Android 13 Base

Instead of a heavy Google Apps image that consumes substantial memory and background processor time, this layer uses a clean LineageOS 20 Vanilla Android 13 image paired with the Waydroid mainline vendor image. On the Fairphone 5, the container completes a full cold boot in roughly fourteen to sixteen seconds and leaves considerably more free memory for both Sailfish OS and Android applications.

### Hardware GPU Acceleration and Stability on Qualcomm Adreno 643

A major obstacle on the Fairphone 5 is that the Sailfish OS host runs on Android 14 vendor firmware, while the Waydroid container runs Android 13. Mounting the host's proprietary Android 14 Adreno graphics libraries directly into an Android 13 container causes binary incompatibilities and crashes, whereas pure CPU software rendering (`llvmpipe`) at `1224x2700` bottlenecks apps to ~8 FPS (117 ms median frame time) and over 70% CPU usage.

This release resolves performance, visual correctness, memory stability, and Lipstick window-raising issues using a **Split-EGL Hardware GPU + Multi-threaded ARMv8 NEON Blitter** architecture:

- **Hardware Vulkan 1.3 via Mesa Turnip KGSL (`vulkan.adreno.so`) with `TU_DEBUG=noubwc,sysmem,nolrz`:** Disabling UBWC, GMEM binning (`sysmem`), and LRZ (`nolrz`) completely eliminates Adreno 643L `kgsl-3d0` `GPU PAGE FAULT` (`addr = 0`, `UCHE: Not HLSQ`) GPU hangs and `GrContext is abandoned/device lost` crashes in WhatsApp and SystemUI, while keeping all `FramebufferSurface` dmabufs strictly linear (`DRM_FORMAT_MOD_LINEAR`).
- **Google ANGLE (`ro.hardware.egl=angle`) over Turnip Vulkan for SurfaceFlinger RenderEngine & GLES apps + SkiaVK (`debug.hwui.renderer=skiavk`) for HWUI apps:** Mesa Zink on Mesa 26.0.8 + `minigbm_gbm_mesa` suffered from both black-frame (`0,0,0,0`) rendering and a severe `surfaceflinger` native heap leak (~73 MB per 16 swipes, growing past 1.15 GB and triggering `lowmemorykiller`). Running `SurfaceFlinger` (`debug.renderengine.backend=skiaglthreaded`) on Google ANGLE over Turnip Vulkan compiles all 75 boot shaders in **~900 ms** (vs 52.5 s on `llvmpipe`), keeps `surfaceflinger` memory strictly flat at **~45 MB PSS (19 MB Native Heap, 0 leak)**, and renders frames in **1 ms GPU time**.
- **Custom C Driver Shim (`libfp5_hwc_mesa.so`, preloaded exclusively into `vendor.hwcomposer-2-1` via `init.waydroid.rc`):**
  - Overrides `ro.hardware.egl` to `"mesa"` inside `vendor.hwcomposer-2-1` alone, completely preventing `libGLESv2_angle.so`'s `egl::Image::onDestroy` NULL-pointer crash during Wayland presentation while requiring zero binary patches to Waydroid.
  - Interposes `gralloc_handler::gralloc_handler(display*)` and replaces Waydroid's slow `llvmpipe` `egl_render_to_pixels` / single-threaded `Normal-NC` readback (~70–150 ms) with a cached `(fd, st_ino)` direct `dmabuf` `mmap()` + `DMA_BUF_IOCTL_SYNC` + **4-thread dynamic work-stealing ARMv8 NEON `vqtbl1q_u8` RGBA8888->BGRA8888 blitter** (`ROW_CHUNK=64`) running under `task_profiles ProcessCapacityHigh HighPerformance`—cutting WhatsApp median frame time from **400 ms (`llvmpipe`) / 150 ms (single-thread)** down to **~53 ms** (~7.5× faster than `llvmpipe`), with **~14–15 s** container cold boot and verified non-black pixels on Sailfish OS Lipstick.
- **Reliable Sailfish OS App Launching (`fp5-appsupport-launch` & hidden `.desktop` hints):** Removed the racing parallel `waydroid show-full-ui` call in `fp5-appsupport-launch` (which fought `waydroid app launch` over `waydroid.active_apps` and `policy_control`, causing immediate minimizes/spinner drops) and added hidden (`NoDisplay=true`) `Waydroid.desktop` and `android.hardware.graphics.composer@2.1-service.desktop` entries so Lipstick reliably maps and focuses the Waydroid Wayland window on every launch and app switch.
- **Isolated linear Gralloc4 allocator:** The `minigbm_gbm_mesa` allocator service stays isolated on linear software allocation (`GBM_ALWAYS_SOFTWARE=1`, `llvmpipe`), guaranteeing matching linear buffer strides across Android, SurfaceFlinger, and Sailfish OS's Lipstick compositor without micro-tiling distortion.
- **Safe software fallback and shader cache hygiene:** Pure software rendering (`llvmpipe` + `SkiaGL`) can be forced at any time by creating `/etc/fp5-appsupport-software-gpu` before running `fp5-appsupport start`. Whenever switching renderers (`SkiaVK` ↔ `SkiaGL`), stale per-app shader caches (`/data/user_de/0/*/code_cache/*shaders_cache*`) must be cleared to prevent `android::BlobCache::clean()` `SIGSEGV` crashes on launch.

### Binder Isolation and Host Sensor Forwarding

Because Sailfish OS uses libhybris to communicate with the Fairphone 5's Android 14 hardware abstraction layers over the primary binder devices, the Android container must never touch those host binder nodes. The management tool enforces dedicated binderfs nodes exclusively for the container and ensures the host sensor bridge attaches to the container's hardware binder rather than the host's. As a result, real accelerometer, gyroscope, magnetometer, ambient light, proximity, and barometer readings flow cleanly from Sailfish OS into Android.

### microG, Aurora Store, and F-Droid

To support applications that expect Google services without installing proprietary Google Play Services, the Android overlay embeds microG Services and microG Companion as privileged system applications, complete with a full privileged-permissions allowlist so Android 13's strict package manager starts cleanly without boot loops. Aurora Store and F-Droid are pre-installed with package installation permissions already granted, giving immediate access to both mainstream Play Store apps and open-source Android software.

### Native Sailfish OS Integration

Several targeted adjustments make Android applications feel integrated with Sailfish OS rather than bolted on as a separate phone-within-a-phone:

- **Native app icons with automatic sync:** A background host service monitors installed Android packages and automatically creates or removes native Sailfish launcher entries using each app's real icon while hiding redundant stock Android duplicates such as the Android clock, calculator, gallery, and dialer. Newly installed apps from Aurora Store or F-Droid appear automatically on the Sailfish app grid within seconds.
- **Direct app launching without Android clutter:** Android's own lockscreen is permanently disabled and its top status bar is hidden so Sailfish OS never shows duplicate clocks, battery icons, or double unlock screens. Tapping an Android app icon on the Sailfish home screen opens straight into that application.
- **Two-way shared user folders:** Sailfish OS's Downloads, Pictures, Documents, Music, and Videos directories are shared bidirectionally with Android's internal storage without copying files. Photos, downloads, and documents created on either side are immediately visible on the other, even when the Android container is stopped.
- **Event-driven Sailfish notifications and app sync (0% idle CPU):** `FP5AppSupportBridge.apk` embeds a native `NotificationListenerService` (`FP5NotificationListener`) and `PackageChangeReceiver` that push Android notifications and install/uninstall events directly over TCP (`192.168.240.1:29472`) to `fp5-appsupport-notifd.service`. This eliminates periodic `waydroid shell` polling in idle while delivering instant Sailfish OS Lipstick banners with `chat_exists` feedback and on-demand native icon syncing.
- **Background reliability for messaging and stores:** Key applications (`com.whatsapp`, `com.aurora.store`, `com.google.android.gms`, and `com.fp5.appsupport.bridge`) are added to Android's `deviceidle` (Doze) whitelist with `RUN_IN_BACKGROUND` and `RUN_ANY_IN_BACKGROUND` allowed so push connections and downloads stay active reliably.
- **Polish keyboard and regional defaults:** The Android keyboard is pre-configured with Polish active alongside English for quick switching and full access to Polish diacritical characters, and the container time zone is aligned to Europe/Warsaw.
- **Background stability cleanup:** Android's built-in NFC service, which otherwise crashes every few seconds due to the absence of a container NFC hardware layer and causes periodic micro-stutters across the system, is cleanly masked out in the system overlay.

### Battery and Power Optimization Architecture

Running a full Android container alongside Sailfish OS can severely impact standby battery life if background Android tasks wake high-frequency CPU cores, keep the GNSS receiver powered, or poll container services continuously. FP5-AppSupport eliminates those standby drains through four coordinated mechanisms:

1. **MCE-driven CPU, cgroup, and Doze governor (`fp5-appsupport-powerd`):**
   - Monitors Sailfish OS display state asynchronously via `com.nokia.mce` D-Bus signals (`display_status_ind`, zero idle polling) and publishes the current state to `/run/fp5-appsupport/display_state`.
   - Exploits the Fairphone 5 Qualcomm QCM6490 tri-cluster CPU topology (**LITTLE** `cpu0–3` @ 1.96 GHz, **BIG** `cpu4–6` @ 2.40 GHz, **PRIME** `cpu7` @ 2.71 GHz) together with Android's `cpuset` sub-cgroups and `schedutil` `cpu.uclamp.max` ceilings under `/sys/fs/cgroup/*/lxc.payload.waydroid`:

   | Sailfish Display State | `top-app` | `foreground` / `camera` | `system-background` / `restricted` | `background` | `cpu.uclamp.max` | Android Doze (`deviceidle`) |
   | --- | --- | --- | --- | --- | --- | --- |
   | **`on`** (active use) | `0-7` (all 8 cores) | `0-6` | `0-3` (LITTLE only) | `0-1` (2 LITTLE) | `max` (100%) | Unforced (normal) |
   | **`dimmed`** | `0-6` | `0-3` | `0-3` | `0-1` | `60` | Pending |
   | **`off`** (standby) | `0-3` (LITTLE only) | `0-3` | `0-3` | `0-1` | `35` (low freq) | `force-idle` after 15 s (push whitelisted) |

   - Because `com.whatsapp`, `com.google.android.gms` (microG), `com.android.vending`, `com.aurora.store`, and `com.fp5.appsupport.bridge` are whitelisted in `deviceidle`, incoming messages and push notifications wake promptly even in Deep Doze while background Android jobs cannot spin up the power-hungry 2.4–2.7 GHz cores.
   - Automatically re-applies the active profile if the Waydroid container restarts and resets its cgroups back to `0-7`.

2. **Zero-polling notifications and package sync (`fp5-appsupport-notifd` + `FP5NotificationListener`):**
   - Replaces 4-second `waydroid shell -- dumpsys notification` polling with an event-driven TCP listener (`:29472`) fed by `FP5NotificationListener` and `PackageChangeReceiver` inside `FP5AppSupportBridge.apk`. Once connected, host polling is disabled completely (0% CPU in standby).

3. **Screen-aware GNSS hardware sleep (`fp5-appsupport-gpsd`) and BlueZ throttling (`fp5-appsupport-btd`):**
   - `fp5-appsupport-gpsd` drops privileges directly via `os.setgid`/`os.setuid` instead of invoking `su` (eliminating 60–120 PAM/systemd-logind sessions per minute). When no Android client is connected—or when the screen is `off` without an active GPS navigation fix—it stops calling `AddReference` and GeoClue queries altogether so the physical Qualcomm QTI GNSS hardware can power down completely, sending only a lightweight 20-second keepalive heartbeat. While the screen is `on` without a fix, polling backs off to 3 seconds and resumes 1-second updates as soon as a valid fix is active.
   - `fp5-appsupport-btd` reads `/run/fp5-appsupport/display_state` and skips periodic BlueZ `gdbus` / `fp5-bt-hci-proxy --probe` invocations while the screen is `off`, keeping connections alive with cached state every 25 seconds.

4. **Elimination of background host CPU leaks:**
   - Disabling the redundant system `dnsmasq.service` eliminates a 100%-CPU-core spin loop on `127.0.0.1:53` (12.5% total CPU, constant heat and battery drain) while Waydroid continues using its private `waydroid0` `dnsmasq` instance.
   - In live verification on the Fairphone 5 with Waydroid, WhatsApp, Aurora Store, microG, GPS, Bluetooth, notification, and power daemons all active, measured idle host CPU dropped to **0.0% user / ~94.7% idle**.

### GPS and Bluetooth Bridges

Hardware location and Bluetooth remain fully functional across Sailfish OS and Android:

- **GPS and GNSS:** A host daemon reads live satellite fixes from the Fairphone 5's Qualcomm QTI GNSS receiver through Sailfish OS's GeoClue Hybris provider and streams position, altitude, speed, heading, and accuracy to the companion bridge app inside Android, which injects them natively into Android's GPS and network location providers.
- **Dual-mode Bluetooth:** In the default shared mode, Sailfish OS retains ownership of the Bluetooth radio through BlueZ 5 so car hands-free audio, wireless headphones, and a smartwatch via Amazfish all work simultaneously alongside Android audio through PulseAudio, while device visibility and scanning are exposed to the Android bridge panel. When an Android application requires raw Bluetooth controller access (for example, smartwatch firmware updates, BLE GATT peripherals, or diagnostic adapters), the user can switch into hardware handoff mode, which cleanly pauses the host Bluetooth stack and passes raw HCI frames to Android via a lightweight native proxy until switched back to shared mode.

---

## 4. What Works Well

In testing on the Fairphone 5, the following features have been verified and work reliably:

- Clean cold boot of Sailfish OS 5.0.0.72 with home encryption enabled and all custom tools surviving intact.
- Fast Android 13 Vanilla container startup (~14–15 seconds) with hardware Adreno 643L rendering (**Google ANGLE** over `Turnip` + `TU_DEBUG=noubwc,sysmem,nolrz` + `SkiaVK` + `libfp5_hwc_mesa.so` 4-thread work-stealing ARMv8 NEON blitter): **~53 ms** median frame time in WhatsApp (1 ms GPU, ~7.5× faster than `llvmpipe`), **~45 MB** flat `surfaceflinger` PSS (zero memory leak), zero black screens, zero `kgsl` page faults, and zero crashes.
- Low-power standby operation via `fp5-appsupport-powerd` (`cpuset` LITTLE-core confinement + `uclamp` + Android Deep Doze), event-driven `FP5NotificationListener`, and screen-aware GNSS/BlueZ sleep: **0.0% user / ~94.7% idle host CPU** with Waydroid and all bridges running.
- Stable host and container networking with `waydroid0,veth` blacklisted in ConnMan, validated DNS/internet access inside Waydroid, and persistent `MASQUERADE` NAT across reboots.
- WhatsApp, Aurora Store, F-Droid, and microG Services running stably, including Google device registration, Cloud Messaging (`mtalk.google.com:5228`) push support, and WhatsApp Google Drive cloud backups once account visibility is enabled.
- Automatic native Sailfish launcher icons for newly installed Android apps and direct launching without an Android lockscreen or double status bar.
- Seamless two-way file sharing across Downloads, Pictures, Documents, Music, and Videos between Sailfish OS and Android.
- Native Sailfish OS notification banners and chat notification sounds forwarded from Android applications.
- Live hardware GPS fixes forwarded from Qualcomm GNSS into Android apps, plus working host sensors including accelerometer, gyroscope, magnetometer, proximity, ambient light, and barometer.
- Dual-mode Bluetooth supporting simultaneous car audio and Zepp OS smartwatch connectivity in Sailfish OS, with optional full HCI handoff to Android when needed.
- Polish diacritical characters on the Android keyboard alongside English layout switching.

---

## 5. Known Limitations and What to Watch Out For

Because this setup bridges a community Sailfish OS port running on Android 14 firmware with an Android 13 container, there are several important technical boundaries and practical caveats to keep in mind.

### Bootloader and Base Firmware Safety

Never relock the Fairphone 5 bootloader after installing Sailfish OS. Relocking the bootloader on an unofficial operating system will brick the device. Before flashing Sailfish OS for the first time, always update the phone to the latest official Fairphone OS Android release and boot it once so that modem, DSP, and low-level firmware partitions are up to date.

### Display Copy Overhead and Frame Rate Ceiling

Although the Adreno 643L GPU renders Android frames in about one millisecond via `Turnip` (`SkiaVK` + `Google ANGLE`), Sailfish OS's Lipstick compositor does not expose standard Linux DMA-BUF buffer sharing (`zwp_linux_dmabuf_v1`) or Wayland viewport scaling to Wayland clients. As a result, Android's hardware composer must copy each finished full-resolution frame (`1224×2700`, ~13.8 MB) from uncached linear `dmabuf` memory into Wayland `wl_shm` before Lipstick uploads it to the display. The custom `libfp5_hwc_mesa.so` shim accelerates this unavoidable readback using a cached `dmabuf` `mmap` and 4-thread work-stealing ARMv8 NEON `vqtbl1q_u8` blitter (~53 ms median total frame time in WhatsApp vs ~400 ms on pure `llvmpipe`), while keeping `surfaceflinger` flat at ~45 MB RAM with zero leak. If pure software rendering is ever desired for troubleshooting, create `/etc/fp5-appsupport-software-gpu` before running `fp5-appsupport start`.

Attempting to lower Android's display resolution to reduce that copy size does not work reliably under Lipstick: because Lipstick lacks Wayland viewport scaling and expects buffers matching the physical display size, forcing a smaller resolution causes Android's hardware composer to fail and prevents Android windows from appearing. Keep the container at the native display resolution.

### Independent Per-App Cards via Wayland Multiplexing (No Freeform Subsurfaces)

Sailfish OS's Lipstick compositor does not expose `wl_subcompositor`, so Waydroid's stock freeform `multi_windows` mode cannot be used directly. Instead, `libfp5_hwc_mesa.so` keeps SurfaceFlinger's fast single-buffer GPU composition pipeline and multiplexes it across dedicated per-application Sailfish OS Wayland windows (`wl_surface` + `wl_shell_surface` + `qt_extended_surface`). Each open Android app therefore gets its own independent card, icon, title, and frozen screenshot cover in the Sailfish multitasking switcher without requiring `wl_subcompositor` (see Section 9 for details).

### Keep Android Auto-Rotation Disabled

Android's `ScreenRotationAnimation` attempts a direct CPU read of hardware-backed `/dev/kgsl-3d0` buffers to sample border luminance, which can trigger a `SIGSEGV (SEGV_ACCERR)` crash in `system_server` when the screen rotates under hardware Vulkan acceleration. Auto-rotation inside Android is intentionally disabled and locked to portrait orientation for both stability and consistent presentation under Lipstick. Do not re-enable auto-rotation inside Android settings.

### ConnMan Blacklist and Firewall Restarts

Keep `waydroid0,veth` present in `NetworkInterfaceBlacklist` inside `/etc/connman/main-custom.conf` (and `/etc/connman/main.conf`). Note also that restarting `connman.service` on Sailfish OS flushes the kernel `iptables` `nat` table; if ConnMan is restarted manually while Android is running, restart `waydroid-container.service` (or run `devel-su fp5-appsupport stop && devel-su fp5-appsupport start`) so `waydroid-net.sh` restores the `192.168.240.0/24` `MASQUERADE` rule.

### microG First-Time Account Setup Order

When configuring microG on a fresh installation, open microG Services before adding a Google account and enable Google device registration, Cloud Messaging, Device Attestation, and—crucially—the option inside Google Accounts that allows apps to find accounts. If a Google account is added while account visibility is still turned off, Android records the account as hidden from third-party apps; apps like WhatsApp will then believe no Google account exists on the phone, redirect back to microG's login screen, and hit an error stating that the account already exists. Enabling visibility beforehand prevents this completely.

### Strict Play Integrity and Banking Apps

microG combined with Aurora Store handles most everyday applications, push notifications, and cloud backups smoothly, but applications that enforce strict hardware-backed Google Play Integrity attestation—most notably certain banking, payment, or DRM-restricted apps—may still detect the absence of official certified Google Play Services and refuse to operate.

### Bluetooth Radio Exclusivity in Hardware Mode

The phone has a single physical Bluetooth controller. In default shared mode, Sailfish OS owns the radio and both Sailfish OS and Android audio work smoothly together. Switching into full Android hardware handoff mode temporarily stops Sailfish OS Bluetooth so Android can take exclusive control of the radio; Sailfish Bluetooth devices (such as a car kit or Amazfish smartwatch) will disconnect until you switch back to shared mode.

### Shared Folder Mounting Direction

Android 13's FUSE storage layer performs a non-recursive bind of its internal media directory, which means mounts placed inside Android's media subfolders are invisible to Android apps. For this reason, the integration mounts Android's media folders outward onto Sailfish OS's user folders rather than the other way around. Do not reverse those mounts manually, or files written on Sailfish OS will disappear from Android's storage view.

### Avoiding Raw Waydroid Re-Initialization

Running a manual stock Waydroid initialization or upgrade directly can reset the binder configuration back to the host binder devices and revert graphics settings to software rendering. Whenever starting, stopping, or maintaining the Android layer, use the bundled FP5-AppSupport control utility or the included offline installer so that binder isolation, sensor forwarding, GPU overlays, and shared folder mounts stay properly configured.

---

## 6. 5 GHz Wi-Fi 6 and WPA3-SAE Compatibility

Modern dual-band ISP routers—such as Huawei optical network terminals operating 5 GHz Wi-Fi 6 networks in WPA2/WPA3 transition mode—frequently enable both traditional WPA2 pre-shared key authentication and WPA3 Simultaneous Authentication of Equals alongside Protected Management Frames. Out of the box, Sailfish OS's network manager only advertises legacy WPA2 authentication to the wireless supplicant and keeps Protected Management Frames turned off. On the Fairphone 5 Qualcomm wireless driver, this mismatch causes modern 5 GHz access points to reject association attempts altogether, while enabling Protected Management Frames alone leads the driver and the wireless supplicant to disagree on the negotiated security mode and immediately drop the connection.

To resolve this transparently across the entire operating system, this release adds a lightweight compatibility layer for the Sailfish OS network manager together with updated wireless supplicant defaults. When connecting to any password-protected Wi-Fi network from the standard Sailfish OS settings interface, the network manager now allows both WPA2 and WPA3 authentication with optional Protected Management Frames and standard hunting-and-pecking password derivation, which avoids association rejections on routers that do not accept Hash-to-Element extensions.

As a result, the Fairphone 5 connects reliably to 5 GHz Wi-Fi 6 networks using WPA3 and Protected Management Frames at full 160 MHz channel bandwidth (verified above 2 Gbit/s receive and 1.4 Gbit/s transmit link rates), while remaining fully backward-compatible with older 2.4 GHz WPA2-only access points and allowing seamless switching between both bands for both Sailfish OS and the Android compatibility layer.


---

## 7. Camera Bridge, Proximity Sensor Repair, Clean Android Packaging, and Native Galaxy Buds Client

### On-Demand Dual-Camera Bridge for Android Applications

Android's container runtime expects standard Video4Linux capture devices, whereas the Fairphone 5 exposes its rear and front sensors through Qualcomm's camera stack managed by Sailfish OS's Android compatibility media layer. Rather than introducing fragile out-of-tree kernel modules, this release bridges both cameras entirely in userspace. A lightweight Sailfish host daemon listens for capture requests and opens the native Fairphone 5 camera pipeline only while an Android application is actively streaming video or taking a photo, immediately releasing the hardware as soon as the Android camera closes so the native Sailfish Camera application continues working without conflict and idle battery draw remains zero. Inside the Android container, a small preload shim attached exclusively to the external camera provider exposes both the rear and front sensors as standard capture devices, making both cameras visible to Android Camera2 and Camera1 applications automatically.

### Proximity Sensor and Sensor Timestamp Fix

Sensor forwarding between Sailfish OS and Android relies on the host sensor daemon reading Sailfish's sensor framework and forwarding accelerometer, gyroscope, ambient light, orientation, and proximity events into Android. Analysis of live sensor diagnostics revealed a defect in the upstream sensor daemon where a single inverted comparison clamped every sensor timestamp after initial startup to a frozen boot-time value. Because Android applications rely on advancing monotonic timestamps to accept sensor changes—especially proximity near and far transitions during voice playback and calls—stale timestamps caused applications to ignore valid sensor updates. The installer applies a minimal, reversible correction to the sensor daemon so that all forwarded sensors, including the proximity sensor, report accurate live boot-time timestamps.

### Clean GApps-Free Android Layer with Optional GApps Stability Tuning

To keep the offline release completely clean and free of proprietary Google binaries, the Android compatibility layer ships with the open-source vanilla Android system image and excludes Google Apps, microG, and third-party app stores. Users who choose to download the official Waydroid Google Apps variant directly onto their own device automatically benefit from built-in stability tuning: Google Play Services, Google Services Framework, and Google Play Store are exempted from aggressive background Doze suspension, assigned active standby status, granted essential runtime permissions, and provided with expanded runtime heap headroom so account sign-in, background notifications, and app updates run reliably without crashes or stalls. Android internal audio streams are also normalized to unity gain so Sailfish OS hardware volume buttons control the full dynamic range directly, and repetitive media-player track notifications are filtered out while real messaging notifications remain active.

### Native Sailfish OS Client for Samsung Galaxy Buds3 Pro

Alongside the Android compatibility layer, the release includes a standalone native Sailfish OS Silica application for Samsung Galaxy Buds3 Pro (and compatible Galaxy Buds models). Written in QML Silica with a Python Bluetooth serial-port backend talking directly to Sailfish OS's BlueZ stack, the application provides live battery and charging status for left earbud, right earbud, and charging case, an Active Cover with quick noise-control cycling, noise cancellation and ambient sound controls including voice and siren detection, equalizer presets, low-latency gaming mode, touch-control lock, auto-pause, call sidetone, and Find My Earbuds without needing Android or proprietary companion software.

---

## 8. Video Playback, App Launching, Touch Scrolling, and Clean App Closing (December 15, 2026)

### Hardware YUV Video and Camera Buffer Repair (`libfp5_gralloc_yuv.so`)

Under hardware Vulkan acceleration on Adreno 643L, video playback in apps like Facebook, YouTube, and WhatsApp—as well as live camera previews—previously rendered as solid green frames or distorted stripes. The root cause lived in Waydroid's `minigbm_gbm_mesa` Gralloc4 allocator and mapper: planar YUV buffers (`YV12` / `YCbCr_420_888`) were either collapsed into a broken single-plane `R8` layout, allocated with linear row strides that did not satisfy Adreno's 64-byte (`NV12`/`NV21`) and 128-byte (3-plane `YUV420`/`YVU420`) pitch alignment rules, or mapped with swapped `Cb`/`Cr` chroma plane descriptors.

A lightweight preload shim (`libfp5_gralloc_yuv.so`, preloaded exclusively into `vendor.graphics.allocator-4-0`) now normalizes `DRM_FORMAT_YVU420_ANDROID` to proper 3-plane `DRM_FORMAT_YVU420`, enforces Adreno-compatible linear row alignment across all YUV planes, fixes `map_stride` reporting, and safely duplicates shared DMA-BUF plane descriptors so buffers are never double-closed. Alongside this, `fp5-appsupport` automatically applies a small, verified in-place fix to the user's 64-bit and 32-bit Gralloc4 mapper libraries so `Cb` and `Cr` plane offsets match the actual buffer layout. Every YUV video and camera buffer now binds cleanly in Turnip Vulkan with accurate colors and geometry.

### Reliable App Launching, Launcher Icon Isolation, and Android Lockscreen Support

Two everyday rough edges affected starting Android apps from the Sailfish OS home screen. First, because every generated Android `.desktop` entry pointed to the same launcher helper binary, Sailfish OS's Lipstick shell sometimes matched the wrong app icon or animated an unrelated app (for example, showing a banking app when opening WhatsApp). Second, if a user configured an Android PIN or pattern lockscreen, launching an app could leave the screen stuck invisible because `hwcomposer` hid the Wayland window while the Android keyguard was active.

The icon sync tool (`fp5-appsupport-launcher-sync`) now creates a dedicated per-package symlink for each Android application so Lipstick treats every icon independently. Before launching an app, `fp5-appsupport-launch` coordinates with `fp5-appsupport-notifd` (`PREPARE`): when Android is unlocked, any previously focused app is cleanly moved to the background so it never flashes behind the requested app or pops up when pressing Back; when the Android PIN lockscreen is active, the window filter automatically opens for the keyguard so the unlock prompt appears immediately and flows straight into the requested app.

### Smooth, Predictable Touch Scrolling (`libfp5_hwc_mesa.so`)

Users occasionally experienced sudden, runaway scroll flings after barely brushing the touchscreen. Inspection of Android's input queue showed that Waydroid's `hwcomposer` stamped incoming Wayland touch packets with `clock_gettime()` at the moment it drained the socket rather than using the real touch timestamps from Sailfish OS. Whenever several touch samples arrived together in a single socket burst, they were recorded only 6–80 microseconds apart, causing Android's `VelocityTracker` to calculate an artificially huge swipe speed.

`libfp5_hwc_mesa.so` now intercepts the `wl_touch` listener and maps Sailfish OS's genuine hardware millisecond timestamps (from the `goodix_ts` touchscreen controller) into Android's monotonic clock, while coalescing sub-4 ms socket bursts and flushing the final finger position cleanly on touch release. Scrolling, dragging, and flinging now respond smoothly and predictably to actual finger speed.

### Complete App and Media Closing from Sailfish OS (`qt_extended_surface::close`)

Closing an Android app card in Sailfish OS previously left video or music audio playing in the background. Sailfish OS's Lipstick compositor does not implement the `xdg_wm_base` shell protocol (`xdg_toplevel::close`); instead, it closes windows through `qt_surface_extension` (`qt_extended_surface::close`). Because Waydroid's `hwcomposer` never bound `qt_surface_extension`, Lipstick removed the card visually without ever notifying Android that the window had been closed.

`libfp5_hwc_mesa.so` now binds `qt_surface_extension`, attaches a `qt_extended_surface` object to each Waydroid window, and cleans it up automatically when the window is destroyed. When you close an Android app in Sailfish OS—either with the `X` button in the multitasking switcher or with the top-edge close gesture—Lipstick delivers `qt_extended_surface::close`, which immediately signals `fp5-appsupport-notifd` (`CLOSE_APP`). The daemon closes the Wayland surface cleanly, dispatches media stop, returns Android to Home, and stops the closed app (and any user app actively playing media) using Android 13's `cmd activity stop-app`. Unlike `force-stop`, `stop-app` halts all activities, foreground services, and audio playback immediately without marking the app as permanently stopped, so messaging apps like WhatsApp still receive push notifications normally. Minimizing an Android app to the Sailfish switcher continues to leave it running in the background if you want music to keep playing.

---

## 9. Independent Multi-App Android Cards in Sailfish OS (December 16, 2026)

### Per-App Wayland Window Multiplexer (`libfp5_hwc_mesa.so`)

Previously, all Android apps shared a single Sailfish OS switcher card because Sailfish OS Lipstick lacks `wl_subcompositor`, which Waydroid's stock `multi_windows` mode requires. Starting with `v0.1.3`, `libfp5_hwc_mesa.so` implements a lightweight per-application Wayland window multiplexer directly on top of our hardware-accelerated compositing pipeline—allowing multiple Android apps (up to 8 at once) to run as completely independent cards in the Sailfish OS multitasking switcher.

Whenever you launch a new Android app from the Sailfish app grid, the shim creates a dedicated `wl_surface`, `wl_shell_surface`, and `qt_extended_surface` for that package, setting its Wayland class (`wl_shell_surface::set_class`) to the Android package name and its window title to the app's display name. Before switching frames to the newly opened app, the shim copies the outgoing app's last rendered frame into a dedicated `wl_shm` snapshot buffer using ARMv8 NEON so the minimized card keeps its own frozen screenshot instead of being overwritten. A brief transition gate prevents the previous app from flashing on the incoming card while Android brings the requested activity to the front.

### Native Lipstick Matching, Focus Switching, and Selective App Closing

Each generated Android `.desktop` launcher (`fp5-appsupport-launcher-sync`) now includes `X-apkd-packageName` and `StartupWMClass` matching the app's Wayland class name. Sailfish OS Lipstick natively maps every Android icon to its own switcher card, eliminating cross-app icon confusion and preventing unrelated apps from animating or popping up during launch.

Tapping a minimized Android card in the Sailfish switcher triggers `qt_extended_surface::onscreen_visibility(FullScreen)`, which signals `fp5-appsupport-notifd` (`FOCUS_APP`) to resume that exact Android task cleanly where you left off. Closing a single card (`X` or top-edge swipe) destroys only that card's Wayland surface and stops only that package via `cmd activity stop-app`, handing Android focus directly to the remaining open Android app so Waydroid's stock launcher window never pops up unexpectedly. Closing the final open Android card cleans up any remaining media playback and returns the container cleanly to idle (`open_windows=0`).

### Complete Fairphone 5 Hardware Feature Declarations (`bluetooth_le`, `multitouch`, `telephony`)

Waydroid's generic vendor image omits standard AOSP hardware feature XML files for Bluetooth Low Energy (`android.hardware.bluetooth_le`), multi-finger touchscreens (`android.hardware.touchscreen.multitouch`, `multitouch.distinct`, `multitouch.jazzhand`), and GSM telephony (`android.hardware.telephony`, `telephony.gsm`), even though the Fairphone 5 physically includes all of these capabilities. Because companion apps such as Zepp, smartwatch managers, and several mapping or fitness apps require those features in their manifests, Play Store previously marked them as incompatible. Adding the standard AOSP XML declarations to `/vendor/etc/permissions/` via the overlay and `fp5-appsupport` ensures PackageManager accurately reports the Fairphone 5's real hardware capabilities so those apps install and run normally.

---

## 10. Full Native Android 13 Bluetooth 5.2 / BLE Bridge & MPRIS2 Media Controls (December 16, 2026)

### Native Android 13 Bluetooth 5.2 + BLE Hardware Bridge (`android.hardware.bluetooth@1.0-service.fp5`)

Waydroid's LineageOS 20 image ships `framework-bluetooth.jar` and `service-bluetooth.jar` inside `/system/apex/com.android.btservices/`, but omits both a Bluetooth HIDL HAL and the `com.android.bluetooth` system service APK—causing `BluetoothManagerService` to fail with `Fail to bind to: Intent { act=android.bluetooth.IBluetooth }` whenever apps such as Zepp attempt to enable Bluetooth or scan BLE devices.

Starting with `v0.1.4`, `FP5Support` provides a complete, hardware-backed Android 13 Bluetooth 5.2 + BLE stack bridged directly to Fairphone 5's physical Qualcomm WCN6856 controller:

- **Custom HIDL HAL (`fp5-appsupport/host/src/bt-hal/fp5-bluetooth-hal.c` → `/system/bin/hw/android.hardware.bluetooth@1.0-service.fp5`):** A lightweight native ARM64 Bionic service that registers `android.hardware.bluetooth@1.0::IBluetoothHci/default` on `hwbinder` (declared via `/vendor/etc/vintf/manifest/android.hardware.bluetooth@1.0.xml` and started by `/system/etc/init/android.hardware.bluetooth@1.0-service.fp5.rc` under `user bluetooth`). On `initialize()`, it connects to `/run/fp5-appsupport/bt-hci.sock` and tunnels framed H4 packets (`CMD`, `ACL`, `SCO`, `EVT`) bidirectionally between Android's Fluoride/GD Bluetooth stack and the host `fp5-bt-hci-proxy` (`HCI_CHANNEL_USER` on `hci0`, socket permissions `0666`). When the host is in Sailfish `shared` mode and the socket is absent, `initialize()` cleanly reports `INITIALIZATION_ERROR` without crashing.
- **AOSP Android 13 `com.android.btservices` Overlay:** Bundles the matching open-source AOSP Android 13 (API 33, `arm64-v8a`) `Bluetooth.apk` and `libbluetooth_jni.so` under `/system/apex/com.android.btservices/`, along with `/system/etc/default-permissions/default-permissions-fp5-bt.xml` for automatic runtime permission grants (`BLUETOOTH_CONNECT`, `BLUETOOTH_SCAN`, `BLUETOOTH_ADVERTISE`, location, notifications). In `libbluetooth_jni.so`, the three `timerfd_create(CLOCK_BOOTTIME_ALARM, 0)` call sites inside `os::Alarm`, `os::RepeatingAlarm`, and `bt_common::time::Alarm::new` are patched to `CLOCK_BOOTTIME` (`mov w0, #9` → `mov w0, #7`) so `com.android.bluetooth` runs reliably inside Waydroid's LXC container without requiring `CAP_WAKE_ALARM`.
- **Automatic Radio Handoff (`fp5-appsupport-btd`):** Running `fp5-appsupport bt-mode android` stops Sailfish OS's `bluetooth.service`, keeps `bluebinder.service` active, binds `hci0` via `fp5-bt-hci-proxy`, grants any missing runtime permissions, and enables Android Bluetooth (`svc bluetooth enable`), bringing the real hardware MAC (`state: ON`, full BLE 5.2 advertising/scanning/GATT) online in ~2 seconds. Switching back via `fp5-appsupport bt-mode shared` disables Android Bluetooth first (`svc bluetooth disable`) so the HAL closes cleanly, then stops `fp5-bt-hci-proxy` and restores and powers on Sailfish OS BlueZ automatically.

### Android MediaSession ↔ Sailfish OS MPRIS2 / BlueZ AVRCP Bridge (`fp5-appsupport-mediad` & `harbour-galaxybuds` `v0.3.0`)

Because Android apps inside Waydroid do not publish MPRIS2 services on the Sailfish OS session D-Bus, BlueZ's `mpris-proxy` previously could not route physical Bluetooth headphone AVRCP gestures (such as Samsung Galaxy Buds3 Pro single/double/triple stem pinches) to Android media apps like YouTube Music or Spotify.

- **Host Media Control Socket (`/run/fp5-appsupport/media.sock` in `fp5-appsupport-notifd`):** Provides an unprivileged (`0666`) JSON-line UNIX socket that parses active Android `dumpsys media_session` metadata (app name, title, artist, album, `Playing`/`Paused`/`Stopped` state) and dispatches playback commands (`play-pause`, `play`, `pause`, `next`, `previous`, `stop`) directly via `cmd media_session dispatch`.
- **Background Sailfish MPRIS2 Daemon (`fp5-appsupport-mediad` / `fp5-appsupport-mediad.service`):** Runs in the `defaultuser` session alongside `mpris-proxy.service`. Whenever an Android media session is active (and no native Sailfish OS MPRIS2 player is playing), it publishes `org.mpris.MediaPlayer2.fp5_android` on the user session D-Bus. BlueZ's `mpris-proxy` automatically forwards Galaxy Buds3 Pro stem pinches (1x Play/Pause, 2x Next, 3x Previous)—and Sailfish OS Lockscreen / Events View controls—straight to YouTube Music and other Android players, even while the screen is off or `harbour-galaxybuds` is closed.
- **`harbour-galaxybuds` `v0.3.0`:** Adds a live **Android & media playback** control card (Now Playing metadata + Previous / Play-Pause / Next buttons on both the Main Page and Active Cover), a persistent **Control Android media players** toggle shared with `fp5-appsupport-mediad`, and automatic pausing of Android playback when an earbud is removed from the ear (`autoPause`).

### Stale Launch-State Cleanup on Container Restart

`fp5-appsupport start` and `fp5-appsupport stop` now clear `/run/fp5-appsupport/target_app` and `/run/fp5-appsupport/ready_app`, ensuring a restarted Waydroid `hwcomposer` never maps a stale fullscreen black Wayland surface over the Sailfish OS desktop before a user launches an Android app.

### Boot, LXC Mount, and Bluetooth Handoff Hardening (`v0.1.5` — December 16, 2026)

Several subtle failure modes that could prevent Waydroid or Bluetooth handoff from starting reliably after a reboot or radio toggle have been permanently fixed:

- **Eliminated systemd boot ordering cycles:** `fp5-appsupport-camd.service`, `fp5-appsupport-notifd.service`, and `fp5-appsupport-powerd.service` no longer declare circular `After=graphical.target` / `After=waydroid-container.service` dependencies while installed under `multi-user.target`, preventing systemd from dropping host bridges on reboot. `waydroid-container.service` now orders after and `Wants=` all five host daemons cleanly, and `waydroid-session.service` gets a `Restart=on-failure` drop-in (`10-fp5-restart.conf`) to recover automatically from boot races.
- **Self-healing LXC mounts (`fp5-appsupport ensure-mounts`):** Whenever Waydroid regenerates `config_nodes`, `ExecStartPre=/usr/local/bin/fp5-appsupport ensure-mounts` (plus a dedicated `config_fp5` include) automatically restores the `/run/fp5-appsupport` bind mount and clears stale `target_app`/`ready_app` before LXC boots. `fp5-appsupport-launch` also falls back to direct `waydroid app launch` if `poke.sock` is unavailable.
- **Hardened Bluetooth handoff (`fp5-appsupport-btd`):**
  - Unblocks Linux Bluetooth `rfkill` soft-blocks before opening `HCI_CHANNEL_USER` (preventing `ERFKILL` when Sailfish Bluetooth was toggled off) and detects the active `hciX` adapter index dynamically instead of assuming `hci0`.
  - Redirects `fp5-bt-hci-proxy` logs to `/run/fp5-appsupport/bt-hci-proxy.log` (eliminating unread `stderr` pipe stalls), checks real `lxc-info` + `sys.boot_completed` state before invoking `waydroid shell`, and runs Android BT enable asynchronously outside the RPC lock.
  - Adds a watchdog that keeps Android's `settings global bluetooth_on` synchronized with `shared` mode (`0`), preventing `com.android.bluetooth` from entering a `HidlStatus::SUCCESS` crash loop and triggering Android `RescueParty` / `zygote` restarts when `bt-hci.sock` is absent.
- **Native Sailfish OS Settings → Waydroid UI (`/usr/share/waydroid/settings/Waydroid.qml` + `fp5_bt_settings.py`):** Extends Sailfish OS's built-in **Settings → System → Waydroid** page with a native Silica **Bluetooth mode** selector (`Sailfish OS (Shared)` ↔ `Android (Bluetooth 5.2 / BLE)`), live radio/MAC status via `/run/fp5-appsupport/bt.sock` (no root password required), and an **Android media controls (AVRCP)** toggle.
- **Android 13 Smartphone Bluetooth Class of Device & Wearable Profiles (December 16, 2026):** Without explicit Android 13 `bluetooth.device.class_of_device` and `bluetooth.profile.*.enabled` properties, Waydroid advertised `Class of Device = 0x000000` (`BluetoothClass: null`) with only `GattService` active, causing dual-mode smartwatches (such as Amazfit / Zepp OS watches) to reject incoming Classic `HCI_Create_Connection` requests with LMP `0x0F` (`CONNECTION_REJECTED_UNACCEPTABLE_BD_ADDR`). Both `fp5-appsupport-btd` and `install.sh` (`/var/lib/waydroid/waydroid.cfg`) now configure the standard smartphone Class of Device (`90,2,12` → `0x5A020C`), default adapter name (`Fairphone 5`), and safe core profiles (`gatt`, `hfp.ag`, `hid.host`), enabling clean dual-mode bonding, HFP connection, and battery reporting.
- **Android Proximity Screen-Off → Sailfish OS MCE Bridge (`fp5-appsupport-powerd`, December 16, 2026):** Although `waydroid-sensord` already forwards Fairphone 5 proximity events to Android's `DisplayPowerController`, Waydroid's virtual display state changes did not turn off Sailfish OS's physical OLED screen or touchscreen during earpiece calls. `fp5-appsupport-powerd` now monitors Android `DisplayManagerService` / `DisplayPowerController[0]` display transitions over `lxc-attach` (~8 MB total cgroup RAM, 0% idle CPU); when an Android VoIP or messaging app (WhatsApp, Telegram, Signal, Messenger) triggers `mScreenOffBecauseOfProximity=true` via `PROXIMITY_SCREEN_OFF_WAKE_LOCK`, `powerd` blanks the physical display and touch panel via Sailfish MCE (`req_display_state_off`), holds MCE `req_cpu_keepalive_start`, and skips Deep Doze / CPU throttling to preserve call audio, then restores the display (`req_display_state_on`) as soon as proximity clears or the call ends.
- **Android `STREAM_MUSIC` Unity-Gain Guard (`fp5-appsupport-powerd` & `fp5-appsupport-btd`, December 16, 2026):** Because Sailfish OS PulseAudio already controls physical speaker and Bluetooth A2DP volume, any unintended drop in Android's internal `STREAM_MUSIC` mixer (e.g. to `3/15` = `-40 dB` after Bluetooth HFP/mode switches) caused silent double-attenuation. Both `fp5-appsupport-powerd` (on boot, screen wake, and periodic active checks via native `/system/bin/dumpsys` + `/system/bin/cmd` over `lxc-attach`) and `fp5-appsupport-btd` (when returning to `shared` mode) now silently keep Android `STREAM_MUSIC` at unity gain (`15/15` = `0 dB`) so Sailfish OS acts as the single volume control.
- **Native Sailfish OS Lockscreen Media Controls for Android Players (`fp5-appsupport-mediad` & `fp5-appsupport-notifd`, December 16, 2026):** Fixed the MPRIS2 startup race condition by populating track metadata and playback state before claiming `org.mpris.MediaPlayer2.fp5_android`, added `CanSetFullscreen`/`Fullscreen` and incrementing `mpris:trackid` for full `Amber.Mpris` compatibility, debounced transient unpublishes while the screen is off, and switched `media.sock` queries/dispatches in `fp5-appsupport-notifd` to direct native `lxc-attach` (`/system/bin/dumpsys media_session` and `/system/bin/cmd media_session dispatch`). Android players such as YouTube Music now render natively on the Sailfish OS Lock Screen with instant Previous / Play-Pause / Next controls alongside Bluetooth AVRCP gestures.
- **Native Sailfish OS Lockscreen / Home Incoming Call UI for WhatsApp & VoIP Apps (`FP5AppSupportBridge` `v1.1.0`, `fp5-call-ui`, `fp5-appsupport-notifd`, `fp5-appsupport-powerd`, December 16, 2026):** Upgraded `FP5NotificationListener` to intercept Android `CallStyle` and `CATEGORY_CALL` incoming/active call notifications (with bounded state maps and strict lifecycle cleanup), extracting native Answer/Decline/Hangup `PendingIntent`s and handling `CALL_ACTION` broadcasts via `lxc-attach`. On incoming calls, `fp5-appsupport-notifd` unforces Android Deep Doze, wakes the Sailfish OS screen via MCE (`req_display_state_on` + `notification_begin_req`), and launches an on-demand, single-instance native Sailfish Silica overlay (`fp5-call-ui` using `SystemDialogWindow { category: SystemDialogWindow.Call }` on Lipstick's `alarmLayer`, visible over both the Home Screen and Lock Screen without bypassing device PIN security). Once answered or ended, `fp5-call-ui` exits completely to `0 MB` idle RAM, and `fp5-appsupport-powerd` automatically whitelists installed VoIP apps (WhatsApp, Telegram, Signal, Viber, Discord) from Android Deep Doze so calls arrive reliably even when the screen has been off.
- **Reliable WhatsApp Reactions, Persistent Sailfish OS Events View Notifications & Per-App Notification Controls (`FP5AppSupportBridge` `v1.2.0`, `fp5-appsupport-notifd`, `Settings → Waydroid`, December 17, 2026):**
  - Upgraded `FP5NotificationListener` to extract the latest message text, sender, and timestamp directly from Android `MessagingStyle` (`Notification.EXTRA_MESSAGES`) and `EXTRA_TEXT_LINES` (fixing missed WhatsApp message reactions and multi-message conversation updates), and to emit `notif_removed` so notifications read on Android auto-clear from Sailfish OS.
  - Switched `fp5-appsupport-notifd` to persistent Sailfish OS Events View notifications (`expire_timeout = 0`, `transient = false`, `x-nemo-user-removable = true`, `replaces_id` per Android notification key) and reduced the duplicate burst window from `60s` to `2.5s` (keyed by exact message timestamp).
  - Added `/run/fp5-appsupport/notif-ctl.sock` (`0666`) and a native **Aplikacje** section inside **Settings → System → Waydroid** (`Waydroid.qml` + `fp5_bt_settings.py`) listing only user-installed Android apps (`cmd package list packages -3`, excluding system/helper packages) with a left-side circular toggle indicator (highlighted = enabled, dimmed grey = disabled) persisted in `/etc/fp5-appsupport-notif-ignore.conf`.

### Deep-Sleep Battery Optimization & Native Sailfish OS Battery Analytics (`v0.1.7` — December 17, 2026)

Profiling a 32-hour Fairphone 5 uptime revealed four continuous idle drains that were preventing deep sleep (`sensorfwd_pass_data` blocking suspend for 2.62 hours with 472k wakeups, ~129,600 daily subprocess forks in `fp5-appsupport-btd`, constant GNSS polling in `fp5-appsupport-gpsd` despite zero active Android listeners, and 6-second overnight polling in `fp5-appsupport-mediad`). All four were eliminated and paired with a native Sailfish OS Settings → Battery dashboard:

- **Screen-Off Android Sensor Suspension & Tighter Doze (`fp5-appsupport-powerd`):** Five seconds after Sailfish MCE reports `display_state == off` (and no VoIP call or proximity session is active), `powerd` runs `dumpsys sensorservice restrict com.fp5.appsupport.bridge` via fast direct `lxc-attach`, dropping `waydroid-sensord`, `sensorfwd`, and `android.hardware.sensors@2.0-service.multihal` to `0.00%` idle CPU and zero `sensorfwd_pass_data` wakelocks; sensors are restored immediately (`dumpsys sensorservice enable`) on display wake or incoming call. Screen-off `cpu.uclamp.max` was tightened from `35%` to `20%`, `_run_deviceidle` switched from `waydroid shell` to direct `lxc-attach`, and 1-second/5-second idle loops were replaced with event-driven waits.
- **Zero-Fork Idle Bluetooth Watchdog (`fp5-appsupport-btd`):** Switched container checks to cgroup PID inspection + direct `lxc-attach`, checking `settings get global bluetooth_on` once per Waydroid container boot instead of every 2 seconds, caching `fp5-bt-hci-proxy --probe`, using native D-Bus for adapter power checks, and replacing 1-second `accept()` timeouts with a `select()` wakeup pipe (`1.3–1.6%` → `0.00%` idle CPU).
- **Strictly On-Demand GNSS (`fp5-appsupport-gpsd`):** Inspects Android `dumpsys location` (`Location Providers:` `gps` and `fused` `ProviderRequest`) and only acquires `org.freedesktop.Geoclue.AddReference` when an Android app actively requests location, calling `RemoveReference` immediately when idle so `geoclue-hybris` and `geoclue-mlsdb` shut down completely and Qualcomm GNSS hardware stays off (`0.67%` → `0.00%` idle CPU, zero overnight TCP wakeups).
- **Reduced Idle Polling (`fp5-appsupport-mediad` & `fp5-appsupport-camd`):** Stretched screen-off idle media polling from `6s` to `30s` when no Android player is active (keeping fast `2–4s` updates during playback and instant D-Bus AVRCP dispatch) and replaced `camd`'s 1-second `accept()` timeout with blocking `select()`.
- **Native Sailfish OS Settings → Battery Hourly Chart & Top 5 Processes (`/usr/share/jolla-settings/pages/battery/mainpage.qml` + `fp5_battery_stats.py`):**
  - `fp5-appsupport-powerd` records compact 48-hour battery history samples to `/var/lib/fp5-appsupport/battery_history.json` (`0644`) directly from existing MCE D-Bus signals (`battery_level_ind`, `charger_state_ind`, `display_status_ind`) with zero extra daemons or timers.
  - `mainpage.qml` preserves all stock Sailfish OS battery-saving and charging-threshold controls while adding a live telemetry header (`%`, `W`, `mA`, `°C`, uptime), an interactive 24-hour `Canvas` chart (hourly bars + trend curve, charging vs. discharging colors, tap-to-inspect any hour), and a **Top 5 battery-impacting processes** list spanning both Sailfish OS and Waydroid/Android (`0 MB` RAM when Settings is closed; stock `mainpage.qml` backed up to `mainpage.qml.orig`).
- **Bundled `harbour-galaxybuds` synced to `v0.3.1`:** Includes the built-in pure-Python Bluetooth L2CAP SDP client and BlueZ `Profile1` race protection fixing immediate SPP disconnects on stock Sailfish OS devices.

### Hardware Double-Tap to Wake & Dynamic System Language Sync (`v0.1.8` — December 17, 2026)

- **Fairphone 5 Goodix GT9897S Hardware Double-Tap to Wake (`fp5-appsupport-powerd` + `Settings → System → Gestures`):**
  - Fairphone 5's `goodix_ts` kernel driver exposes `/sys/devices/platform/goodix_ts.0/gesture/double_en` and emits `EV_KEY=143` (`KEY_WAKEUP`) on `/dev/input/event4` upon hardware double-tap detection (`gsx_gesture_ist: get DOUBLE-TAP gesture`). Because Goodix's `goodix_ts_suspend` / `goodix_ts_resume` require `double_en` to be configured *before* display suspend (otherwise `enable_irq_wake`/`disable_irq_wake` become unbalanced and SPI resume fails), `fp5-appsupport-powerd` monitors MCE's `config_change_ind ('/system/osso/dsm/doubletap/mode', ...)` signal and writes `double_en` (`1`/`0`) strictly while `display_state == "on"`.
  - When the display turns off with DT2W enabled, `fp5-appsupport-powerd` opens the `goodix_ts` event node read-only and blocks in `select()` (0% CPU, zero wakeups until a real hardware double-tap occurs), waking Sailfish OS immediately via MCE `req_display_state_on` on `KEY_WAKEUP` (`143`) and closing the event node whenever the display is on (0 syscalls during active use).
  - Added a native **Double-tap to wake** toggle inside Sailfish OS **Settings → System → Gestures** (`/usr/share/jolla-settings/pages/gestures/gestures.qml`, stock file backed up to `gestures.qml.orig`), bound directly to `displaySettings.doubleTapMode`.
- **Full Sailfish OS ↔ Waydroid & Custom UI Language Synchronization:**
  - `fp5-appsupport-powerd` reads Sailfish OS's active system locale from `/etc/locale.conf` (converting POSIX tags like `pl_PL.utf8` to BCP-47 `pl-PL`) and synchronizes Android's `persist.sys.locale`, `persist.sys.language`, `persist.sys.country`, `settings put system system_locales`, and `/var/lib/waydroid/waydroid.cfg` automatically on container boot or locale change.
  - Localized 100% of custom Sailfish UI surfaces—**Settings → System → Waydroid** (`Waydroid.qml`), **Settings → System → Gestures** (`gestures.qml`), **Settings → Battery** (`mainpage.qml` + `fp5_battery_stats.py`), and the native VoIP incoming call overlay (`fp5-call-ui.qml`)—dynamically to the active Sailfish OS locale (`pl`, `en`, `de`, `fr`, `es`, `it`, `cs`, `fi`, `sv`, `nl`), using cached read-only translation tables and reduced timer intervals for silky-smooth Settings performance.
