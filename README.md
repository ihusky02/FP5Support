# FP5Support

FP5Support is an open-source community add-on and installer script that brings a full Android 13 compatibility layer (`FP5-AppSupport`)—along with hardware GPU acceleration, dual-camera access, native Bluetooth/BLE, Wi-Fi 6 WPA3-SAE, and a native Galaxy Buds3 Pro client—to Sailfish OS 5. It is built and tested specifically for the Fairphone 5 running Sailfish OS 5.x, tuning Qualcomm Adreno 643L Vulkan graphics, cameras, sensors, power management, and Bluetooth directly for that hardware. In everyday use, you can expect Android apps to open as independent cards in the Sailfish OS switcher with smooth video playback, predictable touch scrolling, forwarded notifications, real GPS and camera access, native Bluetooth/BLE handoff for wearables, and headphone media controls for apps like YouTube Music. Because this is an active development release, you should still expect occasional rough edges, full-screen cards capped by Sailfish Lipstick's `wl_shm` frame copy, and third-party apps that enforce strict hardware Play Integrity checks to remain unsupported. The project is distributed completely free of charge as open-source software under the GNU General Public License v3.0 or later (with bundled Mesa Turnip under MIT and AOSP Bluetooth components under Apache-2.0), provided as-is without any proprietary Sailfish OS, vendor, or Google blobs. Everyone is warmly encouraged to fork this repository, adapt the GPU, camera, Bluetooth, and overlay scripts to other Sailfish OS devices, and share improvements back with the community!

> **Latest Update (`v0.1.5` — December 16, 2026):**
> We hardened boot reliability and LXC mount handling by eliminating systemd ordering cycles, adding automatic `waydroid-session` recovery, and restoring `/run/fp5-appsupport` mounts automatically before every container start. Bluetooth handoff (`fp5-appsupport-btd`) now automatically clears `rfkill` soft-blocks, detects dynamic `hciX` adapters, sets the Android 13 smartphone Class of Device (`0x5A020C`) with HFP/GATT/HID profiles for seamless smartwatch pairing, and prevents Android Bluetooth crash loops in Sailfish `shared` mode. You can now switch between Sailfish OS (`Shared`) and Android (`Bluetooth 5.2 / BLE`) modes—and toggle headphone media controls—directly under **Settings → System → Waydroid**, while `fp5-appsupport-powerd` bridges Android call proximity screen-off to Sailfish MCE and keeps Android `STREAM_MUSIC` at unity gain.
>
> **Updating an existing install (without wiping Android):** Run `git pull` inside your `FP5Support` folder and execute `./install.sh 192.168.2.15 --skip-waydroid-init` from your PC (or `devel-su ./install.sh --local --skip-waydroid-init` on the phone).

### Native Sailfish OS Lock Screen Controls for Android Media Players

Android media players like YouTube Music now integrate directly with the native Sailfish OS Lock Screen through our lightweight MPRIS2 bridge (`fp5-appsupport-mediad`), showing live track title, artist, app name, and responsive Previous / Play-Pause / Next controls. Instead of modifying Lipstick or installing any extra lockscreen widgets, the bridge exposes Android's active `MediaSession` cleanly on the user session D-Bus so Sailfish OS's built-in `Amber.Mpris` lockscreen player and Bluetooth AVRCP headphone gestures both work out of the box. Under the hood, playback queries and commands are dispatched directly via native `lxc-attach` calls for near-instant button response and minimal background overhead, while transient timeouts are debounced so the player never vanishes while the phone is locked. All of this runs seamlessly on the Fairphone 5 with Sailfish OS 5 as part of the open-source `FP5Support` project.

<p align="center">
  <img src="assets/lockscreen-ytmusic.png" alt="YouTube Music playing on the native Sailfish OS 5 Lock Screen on Fairphone 5" width="300" />
</p>

---

## How to Install

### Before You Start
1. Have **Sailfish OS 5** already installed and running on your **Fairphone 5** (with an unlocked bootloader—**never relock the bootloader** on Sailfish OS).
2. Make sure the phone has internet access (needed to download the official upstream Waydroid Android 13 image and SailfishOS:Chum Waydroid packages).
3. On the phone, open **Settings → Developer tools**, enable **Developer mode** and **Remote connection**, and set a root password.

### Option A — From a Linux PC over USB (Recommended)
Connect your Fairphone 5 via USB (default IP is `192.168.2.15`), then run:

```bash
git clone https://github.com/ihusky02/FP5Support.git
cd FP5Support
chmod +x install.sh
./install.sh 192.168.2.15
```

### Option B — Directly on the Fairphone 5
Copy the repository to your phone and run in Terminal:

```bash
cd FP5Support
chmod +x install.sh
devel-su ./install.sh --local
```

### Useful Installer Flags
- `--gapps` — fetch the official Waydroid Android 13 GAPPS variant instead of default `VANILLA` (downloaded directly from official Waydroid servers by your phone; no Google binaries are shipped in this repo).
- `--no-galaxybuds` — skip installing the native Samsung Galaxy Buds3 Pro app.
- `--skip-waydroid-init` — update host drivers, shims, overlays, and daemons only without re-initializing Waydroid.

After installation, reboot once (or restart ConnMan) to activate 5 GHz Wi-Fi 6 WPA3-SAE. You can check the status or switch Bluetooth radio ownership anytime with:

```bash
devel-su fp5-appsupport status
devel-su fp5-appsupport bt-mode android   # Exclusive hardware Bluetooth 5.2 + BLE for Android (Zepp, wearables)
devel-su fp5-appsupport bt-mode shared    # Restore Sailfish OS BlueZ (headphones, Amazfish)
```

*(A full Polish step-by-step guide is also available in [`INSTALACJA_KROK_PO_KROKU.md`](INSTALACJA_KROK_PO_KROKU.md).)*

---

## What to Expect in Daily Use

### What Works Smoothly
- **Hardware GPU & video playback:** Android runs on the Fairphone 5's Adreno 643L via Mesa Turnip Vulkan + Google ANGLE + a 4-thread ARMv8 NEON blitter. Videos (Facebook, YouTube, WhatsApp) and camera previews play with proper colors and no green frames.
- **Independent multi-app cards & clean closing:** Android apps get their own icons in the Sailfish launcher and run as **independent cards** in the Sailfish multitasking switcher with individual frozen cover previews. Closing a card (via `X` or top-edge swipe) stops the app and its audio cleanly while still allowing push notifications (like WhatsApp) to wake it later; minimizing keeps music playing in the background.
- **Native Bluetooth 5.2 + BLE & headphone media controls:** Switch cleanly between Sailfish OS BlueZ (`shared`) and exclusive hardware Android Bluetooth/BLE (`android`) for smartwatch apps like Zepp. In `shared` mode, `fp5-appsupport-mediad` bridges Android `MediaSession` to Sailfish MPRIS2/AVRCP so Galaxy Buds3 Pro stem pinches (1x/2x/3x), auto-pause, and Sailfish lockscreen controls work seamlessly with YouTube Music and other Android players.
- **Battery & connectivity:** When the screen turns off, `fp5-appsupport-powerd` moves Android onto LITTLE cores and enables Deep Doze (push-whitelisted) for very low idle drain. 5 GHz Wi-Fi 6 WPA3-SAE, real hardware GPS, proximity/motion sensors, and both Fairphone 5 cameras work out of the box.

### Limitations & Caveats to Know
- **Full-screen cards (no freeform desktop windows):** Sailfish OS Lipstick lacks `wl_subcompositor`, so independent Android cards run full-screen and freeze their thumbnail preview while minimized in the switcher.
- **Frame rate ceiling:** Lipstick lacks `zwp_linux_dmabuf_v1`, so finished frames are copied via `wl_shm` (~53 ms median frame time on the full `1224×2700` display). Everyday apps, video, and messaging feel responsive, though heavy 3D gaming won't match native Android 120 Hz.
- **Single-owner Bluetooth radio:** Bluetooth hardware can only be owned by either Sailfish BlueZ (`shared`) or Android's native HCI stack (`android`) at one time—switching between them takes ~2 seconds via `fp5-appsupport bt-mode`.
- **Keep Android auto-rotation off:** Auto-rotation inside Android is intentionally disabled to avoid a `system_server` crash under hardware Vulkan acceleration.
- **Strict banking / Play Integrity apps:** Apps requiring official hardware-backed Google Play Integrity may still refuse to run depending on your Android image setup.
- **Manage via `fp5-appsupport`:** Avoid running raw `waydroid init` manually after installation, as it can overwrite binder isolation and GPU settings.

---

## Technical Documentation

Detailed architecture notes and changelogs (including the December 16, 2026 Bluetooth HIDL HAL and MPRIS2 media bridge updates) are in [`TECHNICAL_DOCUMENTATION.md`](TECHNICAL_DOCUMENTATION.md).

---

## License

- All original code, scripts, daemons, C preload shims, Bluetooth HIDL HAL, bridge APK sources, and documentation in **FP5Support** are licensed under the **GNU General Public License v3.0 or later (`GPL-3.0-or-later`)** — see [`LICENSE`](LICENSE).
- Bundled Mesa Turnip (`vulkan.adreno.so`) is licensed under the **MIT License** — see [`LICENSES/MIT-Mesa.txt`](LICENSES/MIT-Mesa.txt) and [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).
- Bundled AOSP Android 13 Bluetooth system service (`com.android.btservices`) is licensed under the **Apache License 2.0** — see [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).
- No proprietary Sailfish OS images, vendor blobs, Waydroid images, or Google Apps are included in this repository. Provided **"as is"** without warranty.
