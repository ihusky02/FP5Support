# FP5Support

Open-source Android compatibility layer (`FP5-AppSupport`), Adreno 643L GPU acceleration, dual-camera bridge, Wi-Fi 6 WPA3-SAE fix, and native Galaxy Buds3 Pro Silica app for the **Fairphone 5 running Sailfish OS 5**.

> **Development Version (`v0.1.3`):** This project is under active development. Core everyday features are tested on real Fairphone 5 hardware, but it is still a work-in-progress community release—back up important data before installing and expect occasional rough edges or breaking updates.
>
> **Latest Update (`v0.1.3` — December 16, 2026):** Android apps now run as independent cards in the Sailfish OS multitasking switcher—you can keep multiple Android apps open side by side, each with its own icon, title, and frozen preview thumbnail, and switch between or close them individually without Waydroid's stock launcher window popping up. This release also adds missing standard Fairphone 5 hardware feature declarations (`bluetooth_le`, `multitouch`, and `telephony`) so companion apps like Zepp install properly, and includes `harbour-galaxybuds` `v0.2.0` (dependency-free BlueZ fallback and double/triple-pinch track controls). To update an existing install without wiping Android, run `git pull` inside your `FP5Support` folder and execute `./install.sh 192.168.2.15 --skip-waydroid-init` from your PC (or `devel-su ./install.sh --local --skip-waydroid-init` on the phone).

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
- `--skip-waydroid-init` — update host drivers, shims, and daemons only without re-initializing Waydroid.

After installation, reboot once (or restart ConnMan) to activate 5 GHz Wi-Fi 6 WPA3-SAE. You can check the status anytime with:

```bash
devel-su fp5-appsupport status
```

*(A full Polish step-by-step guide is also available in [`INSTALACJA_KROK_PO_KROKU.md`](INSTALACJA_KROK_PO_KROKU.md).)*

---

## What to Expect in Daily Use

### What Works Smoothly
- **Hardware GPU & video playback:** Android runs on the Fairphone 5's Adreno 643L via Mesa Turnip Vulkan + Google ANGLE + a 4-thread ARMv8 NEON blitter. Videos (Facebook, YouTube, WhatsApp) and camera previews play with proper colors and no green frames.
- **Natural touch & clean app closing:** Touch scrolling feels predictable without sudden runaway flings. Closing an Android app card in Sailfish OS (via `X` or top-edge swipe) stops the app and its video/music audio immediately—while still letting push notifications (like WhatsApp) wake up later. Minimizing a card keeps music playing in the background.
- **Native Sailfish integration:** Android apps get their own icons in the Sailfish launcher and open as **independent cards** in the Sailfish multitasking switcher (with individual frozen cover previews and per-app closing), launch cleanly (including when an Android PIN lockscreen is enabled), share Downloads/Pictures/Documents/Music/Videos two-way, forward notifications to Lipstick, and use real hardware GPS, proximity/motion sensors, and both Fairphone 5 cameras on demand.
- **Battery & connectivity:** When the screen turns off, `fp5-appsupport-powerd` moves Android onto LITTLE cores and enables Deep Doze (push-whitelisted) for very low idle drain. 5 GHz Wi-Fi 6 WPA3-SAE and shared Sailfish/Android Bluetooth work out of the box.

### Limitations & Caveats to Know
- **Full-screen cards (no freeform desktop windows):** Sailfish OS Lipstick lacks `wl_subcompositor`, so independent Android cards run full-screen and freeze their thumbnail preview while minimized in the switcher.
- **Frame rate ceiling:** Lipstick lacks `zwp_linux_dmabuf_v1`, so finished frames are copied via `wl_shm` (~53 ms median frame time on the full `1224×2700` display). Everyday apps, video, and messaging feel responsive, though heavy 3D gaming won't match native Android 120 Hz.
- **Keep Android auto-rotation off:** Auto-rotation inside Android is intentionally disabled to avoid a `system_server` crash under hardware Vulkan acceleration.
- **Strict banking / Play Integrity apps:** Apps requiring official hardware-backed Google Play Integrity may still refuse to run depending on your Android image setup.
- **Manage via `fp5-appsupport`:** Avoid running raw `waydroid init` manually after installation, as it can overwrite binder isolation and GPU settings.

---

## Technical Documentation

Detailed architecture notes and changelogs (including the December 16, 2026 updates) are in [`TECHNICAL_DOCUMENTATION.md`](TECHNICAL_DOCUMENTATION.md).

---

## License

- All original code, scripts, daemons, C preload shims, bridge APK sources, and documentation in **FP5Support** are licensed under the **GNU General Public License v3.0 or later (`GPL-3.0-or-later`)** — see [`LICENSE`](LICENSE).
- Bundled Mesa Turnip (`vulkan.adreno.so`) is licensed under the **MIT License** — see [`LICENSES/MIT-Mesa.txt`](LICENSES/MIT-Mesa.txt) and [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).
- No proprietary Sailfish OS images, vendor blobs, Waydroid images, or Google Apps are included in this repository. Provided **"as is"** without warranty.
