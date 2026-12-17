#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# install.sh - Unified open-source installer for FP5-SailfishOS-OpenSource-Addon
#
# Installs on a Fairphone 5 running Sailfish OS 5:
#   - FP5-AppSupport host daemons (GPU Turnip+ANGLE+4T NEON, dual-camera bridge,
#     GPS, Bluetooth, MCE power governor, Lipstick notifications, audio unity gain)
#   - Wi-Fi 6 (5 GHz) WPA3-SAE + PMF compatibility shim for ConnMan
#   - Reversible proximity & sensor timestamp fix for waydroid-sensord
#   - Official upstream Waydroid Android 13 VANILLA image (downloaded directly
#     from https://ota.waydro.id; pass --gapps only if you choose to fetch the
#     official Waydroid GAPPS variant yourself)
#   - Native Sailfish OS Silica client for Samsung Galaxy Buds3 Pro (harbour-galaxybuds)
#
# Usage from PC over USB Developer Mode:
#   ./install.sh 192.168.2.15
#   ./install.sh 192.168.2.15 --no-galaxybuds
#
# Usage directly on Fairphone 5 (as root / devel-su):
#   devel-su ./install.sh --local
set -euo pipefail

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
TARGET=""
LOCAL_MODE=0
FLAVOR="VANILLA"
INSTALL_BUDS=1
SKIP_WAYDROID_INIT=0

for arg in "$@"; do
    case "$arg" in
        --local)              LOCAL_MODE=1 ;;
        --vanilla)            FLAVOR="VANILLA" ;;
        --gapps)              FLAVOR="GAPPS" ;;
        --no-galaxybuds)      INSTALL_BUDS=0 ;;
        --skip-waydroid-init) SKIP_WAYDROID_INIT=1 ;;
        -h|--help)
            sed -n '3,26p' "$0"
            exit 0
            ;;
        *)
            if [ -z "$TARGET" ]; then
                TARGET="$arg"
            else
                echo "Unknown argument: $arg" >&2
                exit 1
            fi
            ;;
    esac
done

if [ "$LOCAL_MODE" -eq 0 ]; then
    TARGET="${TARGET:-192.168.2.15}"
    EXTRA_FLAGS="--local"
    [ "$FLAVOR" = "GAPPS" ] && EXTRA_FLAGS="$EXTRA_FLAGS --gapps" || EXTRA_FLAGS="$EXTRA_FLAGS --vanilla"
    [ "$INSTALL_BUDS" -eq 0 ] && EXTRA_FLAGS="$EXTRA_FLAGS --no-galaxybuds"
    [ "$SKIP_WAYDROID_INIT" -eq 1 ] && EXTRA_FLAGS="$EXTRA_FLAGS --skip-waydroid-init"

    echo "[1/3] Copying FP5-SailfishOS-OpenSource-Addon to root@${TARGET}..."
    ssh "root@${TARGET}" "mkdir -p /home/defaultuser/.fp5-addon-installer"
    rsync -a --info=progress2 "${SCRIPT_DIR}/" "root@${TARGET}:/home/defaultuser/.fp5-addon-installer/"
    echo "[2/3] Running installer on Fairphone 5..."
    ssh -t "root@${TARGET}" "chmod +x /home/defaultuser/.fp5-addon-installer/install.sh && /home/defaultuser/.fp5-addon-installer/install.sh ${EXTRA_FLAGS}"
    echo "[3/3] Cleaning up temporary installer files..."
    ssh "root@${TARGET}" "rm -rf /home/defaultuser/.fp5-addon-installer"
    exit 0
fi

if [ "$(id -u)" -ne 0 ]; then
    echo "ERROR: Run as root (devel-su $0 --local)" >&2
    exit 1
fi

APP_DIR="${SCRIPT_DIR}/fp5-appsupport"
BUDS_DIR="${SCRIPT_DIR}/harbour-galaxybuds"

echo "=== [1/6] Installing host tools, daemons, GPU/Camera/Wi-Fi shims & Bridge APK ==="
mkdir -p \
    /usr/local/bin \
    /usr/local/lib \
    /etc/systemd/system/waydroid-container.service.d \
    /etc/systemd/system/connman.service.d \
    /usr/share/applications \
    /opt/fp5-appsupport/android \
    /opt/fp5-appsupport/gpu \
    /opt/fp5-appsupport/cam

cp -a "${APP_DIR}/host/bin/"* /usr/local/bin/
chmod 0755 /usr/local/bin/fp5-*

cp -a "${APP_DIR}/host/systemd/"*.service /etc/systemd/system/
cp -a "${APP_DIR}/host/systemd/waydroid-container.service.d/10-after-connman.conf" \
      /etc/systemd/system/waydroid-container.service.d/10-after-connman.conf
mkdir -p /usr/lib/systemd/user /usr/lib/systemd/user/waydroid-session.service.d
cp -a "${APP_DIR}/host/systemd-user/"*.service /usr/lib/systemd/user/
cp -a "${APP_DIR}/host/systemd-user/waydroid-session.service.d/10-fp5-restart.conf" \
      /usr/lib/systemd/user/waydroid-session.service.d/10-fp5-restart.conf
chmod 0644 /usr/lib/systemd/user/fp5-appsupport-mediad.service /usr/lib/systemd/user/waydroid-session.service.d/10-fp5-restart.conf 2>/dev/null || true
cp -a "${APP_DIR}/host/desktop/"*.desktop /usr/share/applications/
chmod 0644 /usr/share/applications/Waydroid.desktop /usr/share/applications/fp5-appsupport.desktop /usr/share/applications/android.hardware.graphics.composer@2.1-service.desktop 2>/dev/null || true

# Sailfish OS Settings -> Waydroid native Bluetooth & Media controls
if [ -d "${APP_DIR}/host/settings" ]; then
    mkdir -p /usr/share/waydroid/settings
    if [ -f /usr/share/waydroid/settings/Waydroid.qml ] && [ ! -f /usr/share/waydroid/settings/Waydroid.qml.orig ]; then
        cp -a /usr/share/waydroid/settings/Waydroid.qml /usr/share/waydroid/settings/Waydroid.qml.orig
    fi
    cp -a "${APP_DIR}/host/settings/Waydroid.qml" /usr/share/waydroid/settings/Waydroid.qml
    cp -a "${APP_DIR}/host/settings/fp5_bt_settings.py" /usr/share/waydroid/settings/fp5_bt_settings.py
    chmod 0644 /usr/share/waydroid/settings/Waydroid.qml /usr/share/waydroid/settings/fp5_bt_settings.py
fi

# Sailfish OS Settings -> Battery hourly usage chart & Top 5 processes
if [ -d "${APP_DIR}/host/settings/battery" ]; then
    mkdir -p /usr/share/jolla-settings/pages/battery /var/lib/fp5-appsupport
    if [ -f /usr/share/jolla-settings/pages/battery/mainpage.qml ] && [ ! -f /usr/share/jolla-settings/pages/battery/mainpage.qml.orig ]; then
        cp -a /usr/share/jolla-settings/pages/battery/mainpage.qml /usr/share/jolla-settings/pages/battery/mainpage.qml.orig
    fi
    cp -a "${APP_DIR}/host/settings/battery/mainpage.qml" /usr/share/jolla-settings/pages/battery/mainpage.qml
    cp -a "${APP_DIR}/host/settings/battery/fp5_battery_stats.py" /usr/share/jolla-settings/pages/battery/fp5_battery_stats.py
    chmod 0644 /usr/share/jolla-settings/pages/battery/mainpage.qml /usr/share/jolla-settings/pages/battery/fp5_battery_stats.py
fi

# Fairphone 5 hardware Double-Tap to Wake (managed safely while display ON by fp5-appsupport-powerd + Settings -> Gestures)
rm -f /etc/mce/60-doubletap-fp5.ini
mcetool --set-doubletap-mode=show-unlock-screen 2>/dev/null || true
mcetool --set-doubletap-wakeup=proximity 2>/dev/null || true
if [ -f "${APP_DIR}/host/settings/gestures/gestures.qml" ]; then
    mkdir -p /usr/share/jolla-settings/pages/gestures
    if [ -f /usr/share/jolla-settings/pages/gestures/gestures.qml ] && [ ! -f /usr/share/jolla-settings/pages/gestures/gestures.qml.orig ]; then
        cp -a /usr/share/jolla-settings/pages/gestures/gestures.qml /usr/share/jolla-settings/pages/gestures/gestures.qml.orig
    fi
    cp -a "${APP_DIR}/host/settings/gestures/gestures.qml" /usr/share/jolla-settings/pages/gestures/gestures.qml
    chmod 0644 /usr/share/jolla-settings/pages/gestures/gestures.qml
fi

# Native Sailfish OS Lockscreen / Home incoming VoIP call UI (WhatsApp / Telegram / Signal)
if [ -d "${APP_DIR}/host/call-ui" ]; then
    mkdir -p /usr/share/fp5-call-ui/qml
    cp -a "${APP_DIR}/host/call-ui/fp5-call-ui.qml" /usr/share/fp5-call-ui/qml/fp5-call-ui.qml
    cp -a "${APP_DIR}/host/call-ui/fp5_call_backend.py" /usr/share/fp5-call-ui/qml/fp5_call_backend.py
    chmod 0644 /usr/share/fp5-call-ui/qml/fp5-call-ui.qml /usr/share/fp5-call-ui/qml/fp5_call_backend.py
fi

cp -a "${APP_DIR}/android-bridge/FP5AppSupportBridge.apk" /opt/fp5-appsupport/android/FP5AppSupportBridge.apk
cp -a "${APP_DIR}/host/prebuilt/gpu/vulkan.adreno.so" /opt/fp5-appsupport/gpu/vulkan.adreno.so
cp -a "${APP_DIR}/host/prebuilt/gpu/libfp5_hwc_mesa.so" /opt/fp5-appsupport/gpu/libfp5_hwc_mesa.so
cp -a "${APP_DIR}/host/prebuilt/gpu/libfp5_gralloc_yuv.so" /opt/fp5-appsupport/gpu/libfp5_gralloc_yuv.so
cp -a "${APP_DIR}/host/prebuilt/cam/libfp5_v4l2_cam.so" /opt/fp5-appsupport/cam/libfp5_v4l2_cam.so
chmod 0644 \
    /opt/fp5-appsupport/android/FP5AppSupportBridge.apk \
    /opt/fp5-appsupport/gpu/vulkan.adreno.so \
    /opt/fp5-appsupport/gpu/libfp5_hwc_mesa.so \
    /opt/fp5-appsupport/gpu/libfp5_gralloc_yuv.so \
    /opt/fp5-appsupport/cam/libfp5_v4l2_cam.so

# Wi-Fi 6 (5 GHz) WPA3-SAE + PMF shim for ConnMan
cp -a "${APP_DIR}/host/prebuilt/wifi/libfp5_connman_wpa3.so" /usr/local/lib/libfp5_connman_wpa3.so
cp -a "${APP_DIR}/host/wifi/10-wpa3-sae.conf" /etc/systemd/system/connman.service.d/10-wpa3-sae.conf
chmod 0644 /usr/local/lib/libfp5_connman_wpa3.so /etc/systemd/system/connman.service.d/10-wpa3-sae.conf
if [ -f /etc/wpa_supplicant/wpa_supplicant.conf ]; then
    grep -q '^pmf=' /etc/wpa_supplicant/wpa_supplicant.conf \
        && sed -i 's/^pmf=.*/pmf=1/' /etc/wpa_supplicant/wpa_supplicant.conf \
        || echo 'pmf=1' >> /etc/wpa_supplicant/wpa_supplicant.conf
    grep -q '^sae_pwe=' /etc/wpa_supplicant/wpa_supplicant.conf \
        && sed -i 's/^sae_pwe=.*/sae_pwe=0/' /etc/wpa_supplicant/wpa_supplicant.conf \
        || echo 'sae_pwe=0' >> /etc/wpa_supplicant/wpa_supplicant.conf
fi

systemctl daemon-reload

echo "=== [2/6] Installing required Sailfish OS / Chum packages (Waydroid, Sensors, QML launcher) ==="
if ! command -v waydroid >/dev/null 2>&1; then
    /usr/local/bin/fp5-appsupport install
fi
if [ "$INSTALL_BUDS" -eq 1 ]; then
    if ! command -v sailfish-qml >/dev/null 2>&1; then
        pkcon -y install libsailfishapp-launcher pyotherside-qml-plugin-python3-qt5 2>/dev/null \
            || zypper --non-interactive install libsailfishapp-launcher pyotherside-qml-plugin-python3-qt5 || true
    fi
fi

echo "=== [3/6] Applying reversible proximity & sensor timestamp fix (waydroid-sensord) ==="
if [ -f /usr/bin/waydroid-sensord ]; then
    pkill -x waydroid-sensord 2>/dev/null || true
    python3 - <<'PY'
import shutil, struct
p = "/usr/bin/waydroid-sensord"
data = bytearray(open(p, "rb").read())
off = 0x12a40
if len(data) > off + 4:
    cur = struct.unpack_from("<I", data, off)[0]
    if cur == 0x9a80d063:
        shutil.copy2(p, p + ".orig")
        struct.pack_into("<I", data, off, 0xd503201f)
        open(p, "wb").write(data)
        print("[OK] Patched waydroid-sensord frozen timestamp instruction (backup saved to waydroid-sensord.orig).")
    elif cur == 0xd503201f:
        print("[OK] waydroid-sensord timestamp fix already applied.")
    else:
        print(f"[INFO] Different waydroid-sensord build detected (0x{cur:08x}); skipping binary patch.")
PY
    chmod 0755 /usr/bin/waydroid-sensord
fi

echo "=== [4/6] Initializing Waydroid (${FLAVOR}) from official upstream & applying FP5 overlays ==="
/usr/local/bin/fp5-appsupport stop >/dev/null 2>&1 || true
if [ "$SKIP_WAYDROID_INIT" -eq 0 ]; then
    if [ "$FLAVOR" = "GAPPS" ]; then
        /usr/local/bin/fp5-appsupport init --gapps
    else
        /usr/local/bin/fp5-appsupport init --vanilla
    fi
fi

mkdir -p /var/lib/waydroid/overlay
cp -a "${APP_DIR}/overlay/"* /var/lib/waydroid/overlay/

# Persist Android 13 Bluetooth Smartphone Class of Device (0x5A020C) & core wearable profiles
if [ -f /var/lib/waydroid/waydroid.cfg ]; then
    python3 - <<'PY'
import configparser
cfg_path = "/var/lib/waydroid/waydroid.cfg"
cp = configparser.ConfigParser()
cp.optionxform = str
cp.read(cfg_path)
if "properties" not in cp:
    cp["properties"] = {}
for k, v in {
    "bluetooth.device.class_of_device": "90,2,12",
    "bluetooth.device.default_name": "Fairphone 5",
    "bluetooth.profile.gatt.enabled": "true",
    "bluetooth.profile.hfp.ag.enabled": "true",
    "bluetooth.profile.hid.host.enabled": "true",
}.items():
    cp["properties"][k] = v
with open(cfg_path, "w") as f:
    cp.write(f)
PY
fi

echo "=== [5/6] Starting FP5-AppSupport container, camera/GPS/BT/power bridges & granting permissions ==="
systemctl enable \
    waydroid-container.service \
    fp5-appsupport-gpsd.service \
    fp5-appsupport-btd.service \
    fp5-appsupport-notifd.service \
    fp5-appsupport-powerd.service \
    fp5-appsupport-camd.service

# Enable Sailfish OS MPRIS2 <-> Android MediaSession bridge for defaultuser (AVRCP headphone controls)
DEF_USER="defaultuser"
[ -d /home/defaultuser ] || DEF_USER="nemo"
DEF_UID="$(id -u "$DEF_USER" 2>/dev/null || echo 100000)"
su - "$DEF_USER" -c "XDG_RUNTIME_DIR=/run/user/${DEF_UID} DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/${DEF_UID}/dbus/user_bus_socket systemctl --user daemon-reload && XDG_RUNTIME_DIR=/run/user/${DEF_UID} DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/${DEF_UID}/dbus/user_bus_socket systemctl --user enable --now fp5-appsupport-mediad.service" 2>/dev/null || true

/usr/local/bin/fp5-appsupport start
for i in $(seq 1 45); do
    bc="$(waydroid shell -- getprop sys.boot_completed 2>/dev/null | tr -d "\r\n" || true)"
    if [ "$bc" = "1" ]; then
        echo "Android booted in $((i*2))s."
        break
    fi
    sleep 2
done
sleep 3
/usr/local/bin/fp5-appsupport grant-bridge

if [ "$INSTALL_BUDS" -eq 1 ] && [ -x "${BUDS_DIR}/install.sh" ]; then
    echo "=== [6/6] Installing native Sailfish OS Galaxy Buds3 Pro Silica app ==="
    "${BUDS_DIR}/install.sh"
else
    echo "=== [6/6] Skipping harbour-galaxybuds (--no-galaxybuds) ==="
fi

echo ""
echo "======================================================================"
echo "INSTALLATION COMPLETE!"
echo "Verify status anytime:  devel-su fp5-appsupport status"
echo "Note: Restart ConnMan or reboot once to activate Wi-Fi 6 WPA3-SAE:"
echo "      devel-su systemctl restart connman && devel-su fp5-appsupport stop && devel-su fp5-appsupport start"
echo "======================================================================"
