#!/usr/bin/env python3
"""fp5_battery_stats.py - On-demand Sailfish OS Settings -> Battery analytics backend.

Imported by /usr/share/jolla-settings/pages/battery/mainpage.qml via PyOtherSide.
Consumes 0 MB RAM when Settings -> Battery is closed and requires zero root privileges:
  - Reads live battery telemetry from /sys/class/power_supply/battery/*
  - Reads persistent 48h event-driven battery history from
    /var/lib/fp5-appsupport/battery_history.json (maintained by fp5-appsupport-powerd)
  - Computes 24-hour hourly battery usage buckets & Top 5 battery-impacting processes
    across both Sailfish OS and Waydroid/Android.
"""

from __future__ import annotations

import json
import os
import re
import time
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

BATTERY_DIR = Path("/sys/class/power_supply/battery")
HISTORY_FILE = Path("/var/lib/fp5-appsupport/battery_history.json")
USER_APPS_DIR = Path.home() / ".local" / "share" / "applications"

_APP_NAME_CACHE: Dict[str, str] = {}

_KERNEL_SKIP_PREFIXES = (
    "kworker",
    "ksoftirqd",
    "rcu",
    "migration",
    "cpuhp",
    "kswapd",
    "kcompactd",
    "khugepaged",
    "kthreadd",
    "idle_inject",
    "watchdog",
    "irq/",
    "scsi_",
    "dm_",
    "jbd2/",
    "ext4-",
    "mmc",
    "msm_",
    "kgsl",
    "mdss",
    "rotator",
    "sde_",
    "binder",
    "loop",
    "zram",
)


def _is_polish() -> bool:
    lang = (os.environ.get("LC_ALL") or os.environ.get("LC_MESSAGES") or os.environ.get("LANG") or "").lower()
    if not lang or lang in ("c", "posix"):
        for p in (Path("/etc/locale.conf"), Path("/var/lib/environment/nemo/locale.conf")):
            try:
                if p.is_file():
                    for line in p.read_text(encoding="utf-8", errors="ignore").splitlines():
                        s = line.strip()
                        if s.startswith("LANG="):
                            lang = s.split("=", 1)[1].strip().strip('"').strip("'").lower()
                            break
            except OSError:
                pass
            if lang:
                break
    return lang.startswith("pl")


def _read_text(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8", errors="ignore").strip()
    except OSError:
        return ""


def _read_int(path: Path, default: int = 0) -> int:
    s = _read_text(path)
    try:
        return int(s)
    except (ValueError, TypeError):
        return default


def _format_duration_s(sec: float, pl: bool) -> str:
    sec_i = max(0, int(round(sec)))
    if sec_i < 60:
        return f"{sec_i} s"
    mins = sec_i // 60
    if mins < 60:
        return f"{mins} min"
    hrs = mins // 60
    rem_m = mins % 60
    if hrs < 24:
        return f"{hrs} h {rem_m} min" if rem_m else f"{hrs} h"
    days = hrs // 24
    rem_h = hrs % 24
    if pl:
        return f"{days} d {rem_h} h"
    return f"{days}d {rem_h}h"


def _resolve_desktop_name(pkg: str) -> str:
    if pkg in _APP_NAME_CACHE:
        return _APP_NAME_CACHE[pkg]
    candidates = [
        USER_APPS_DIR / f"fp5-android-{pkg}.desktop",
        USER_APPS_DIR / f"waydroid.{pkg}.desktop",
        Path("/usr/share/applications") / f"{pkg}.desktop",
    ]
    for p in candidates:
        if not p.is_file():
            continue
        try:
            for line in p.read_text(encoding="utf-8", errors="ignore").splitlines():
                if line.startswith("Name="):
                    val = line.split("=", 1)[1].strip()
                    if val:
                        _APP_NAME_CACHE[pkg] = val
                        return val
        except OSError:
            pass
    _APP_NAME_CACHE[pkg] = ""
    return ""


def _classify_process(comm: str, cmd: str, in_wd: bool, pl: bool) -> Tuple[str, str, str, str]:
    """Return (group_key, display_name, subtitle, platform) for a process."""
    low_comm = comm.lower()
    low_cmd = cmd.lower()

    # Waydroid / Android system & graphics
    if "composer@2.1" in low_comm or "composer@2.1" in low_cmd:
        return (
            "wd:composer",
            "Grafika Android (Waydroid)" if pl else "Android Graphics (Waydroid)",
            "composer@2.1-service",
            "Android",
        )
    if low_comm == "surfaceflinger" or "/surfaceflinger" in low_cmd:
        return (
            "wd:surfaceflinger",
            "Kompozytor Android" if pl else "Android Compositor",
            "surfaceflinger",
            "Android",
        )
    if low_comm == "system_server" or low_cmd == "system_server":
        return (
            "wd:system_server",
            "System Android (Waydroid)" if pl else "Android System (Waydroid)",
            "system_server",
            "Android",
        )
    if "android.systemui" in low_cmd or "ndroid.systemui" in low_comm:
        return (
            "wd:systemui",
            "Interfejs Android" if pl else "Android System UI",
            "com.android.systemui",
            "Android",
        )
    if "com.google.android.gms" in low_cmd or "gle.android.gms" in low_comm:
        return (
            "wd:gms",
            "Usługi Google Play" if pl else "Google Play Services",
            "com.google.android.gms",
            "Android",
        )

    # Audio stack (Sailfish PulseAudio + Android audio HAL)
    if low_comm in ("pulseaudio", "audioserver") or "hardware.audio.service" in low_cmd:
        return (
            "sys:audio",
            "System dźwięku (Audio)" if pl else "Audio System (PulseAudio)",
            "pulseaudio / audioserver",
            "Sailfish OS",
        )

    # Sensors stack (SensorFW + QTI Sensors HAL + waydroid-sensord)
    if (
        low_comm in ("sensorfwd", "waydroid-sensor", "sensors.qti")
        or "hardware.sensors@" in low_cmd
        or "waydroid-sensord" in low_cmd
    ):
        return (
            "sys:sensors",
            "Czujniki telefonu" if pl else "Device Sensors",
            "sensorfwd / Sensors HAL",
            "Sailfish OS",
        )

    # Display / Lipstick compositor
    if low_comm == "lipstick" or "/usr/bin/lipstick" in low_cmd:
        return (
            "sf:lipstick",
            "Interfejs Sailfish OS" if pl else "Sailfish OS UI (Lipstick)",
            "lipstick",
            "Sailfish OS",
        )
    if "display.composer-service" in low_cmd or low_comm == "composer-servic":
        return (
            "sf:display_hal",
            "Wyświetlacz OLED (HAL)" if pl else "Display Composer (HAL)",
            "qti.display.composer",
            "Sailfish OS",
        )

    # Sailfish Phone / Messaging / Browser
    if low_comm == "voicecall-ui" or "/voicecall-ui" in low_cmd:
        return (
            "sf:voicecall",
            "Telefon (Połączenia)" if pl else "Phone (voicecall-ui)",
            "voicecall-ui",
            "Sailfish OS",
        )
    if low_comm == "sailfish-browse" or "sailfish-browser" in low_cmd:
        return (
            "sf:browser",
            "Przeglądarka Sailfish" if pl else "Sailfish Browser",
            "sailfish-browser",
            "Sailfish OS",
        )
    if "fishmessage" in low_cmd or "jolla-messages" in low_cmd:
        return (
            "sf:messages",
            "Wiadomości" if pl else "Messages",
            comm,
            "Sailfish OS",
        )

    # Bluetooth stack
    if low_comm in ("bluebinder", "bluetoothd") or "fp5-appsupport-btd" in low_cmd or "bt-hci-proxy" in low_cmd:
        return (
            "sys:bluetooth",
            "Bluetooth",
            "bluebinder / BlueZ",
            "Sailfish OS",
        )

    # Connectivity / Network
    if low_comm in ("connmand", "wpa_supplicant", "ofonod"):
        return (
            "sys:network",
            "Sieć komórkowa i Wi-Fi" if pl else "Mobile Network & Wi-Fi",
            "connmand / ofonod",
            "Sailfish OS",
        )

    # D-Bus & systemd
    if low_comm == "dbus-daemon":
        return (
            "sys:dbus",
            "Magistrala systemowa (D-Bus)" if pl else "System Bus (D-Bus)",
            "dbus-daemon",
            "Sailfish OS",
        )
    if low_comm in ("systemd-logind", "systemd-journal", "systemd-udevd", "mce"):
        return (
            f"sf:{low_comm}",
            "Usługi systemowe Sailfish" if pl else "Sailfish System Services",
            low_comm,
            "Sailfish OS",
        )

    # FP5-AppSupport bridges
    m_fp5 = re.search(r"(fp5-appsupport-[a-z0-9-]+)", low_cmd)
    if m_fp5:
        svc = m_fp5.group(1)
        return (f"fp5:{svc}", f"FP5 Bridge ({svc.replace('fp5-appsupport-', '')})", svc, "Sailfish OS")

    # Android user apps (package name in cmdline, e.g. com.whatsapp, com.facebook.katana:push)
    if in_wd:
        first_arg = cmd.split()[0] if cmd else comm
        pkg = first_arg.split(":", 1)[0].strip()
        if "." in pkg and not pkg.startswith("/"):
            nice = _resolve_desktop_name(pkg)
            if not nice:
                tail = pkg.rsplit(".", 1)[-1]
                nice = tail.replace("_", " ").capitalize()
            return (f"wd:{pkg}", nice, pkg, "Android")
        return (f"wd:{comm}", comm, os.path.basename(first_arg) or comm, "Android")

    # Generic Sailfish process
    first_arg = os.path.basename(cmd.split()[0]) if cmd else comm
    nice = _resolve_desktop_name(first_arg) or first_arg or comm
    return (f"sf:{first_arg or comm}", nice, comm, "Sailfish OS")


def _read_proc_snapshot() -> Dict[int, Tuple[int, float, str, str, bool]]:
    """Return pid -> (cpu_ticks, rss_mb, comm, cmd, in_waydroid)."""
    out: Dict[int, Tuple[int, float, str, str, bool]] = {}
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        pid = int(entry)
        try:
            stat_s = Path(f"/proc/{pid}/stat").read_text(encoding="utf-8", errors="ignore")
            i1 = stat_s.find("(")
            i2 = stat_s.rfind(")")
            if i1 < 0 or i2 <= i1:
                continue
            comm = stat_s[i1 + 1 : i2]
            rest = stat_s[i2 + 2 :].split()
            if len(rest) < 22:
                continue
            ticks = int(rest[11]) + int(rest[12])
            rss_mb = (int(rest[21]) * 4.0) / 1024.0
            try:
                raw_cmd = Path(f"/proc/{pid}/cmdline").read_bytes()
                cmd = raw_cmd.replace(b"\x00", b" ").decode("utf-8", errors="ignore").strip()
            except OSError:
                cmd = ""
            # Skip pure kernel threads (empty cmdline & kernel thread prefix)
            if not cmd:
                if any(comm.startswith(pfx) for pfx in _KERNEL_SKIP_PREFIXES):
                    continue
                if rss_mb == 0.0:
                    continue
            try:
                cg = Path(f"/proc/{pid}/cgroup").read_text(encoding="utf-8", errors="ignore")
                in_wd = ("waydroid" in cg) or ("lxc" in cg)
            except OSError:
                in_wd = False
            out[pid] = (ticks, rss_mb, comm, cmd[:120], in_wd)
        except Exception:
            continue
    return out


def _compute_top_processes(limit: int = 5, pl: bool = True) -> List[Dict[str, Any]]:
    hz = float(os.sysconf("SC_CLK_TCK") or 100)
    s1 = _read_proc_snapshot()
    sample_dt = 0.15
    time.sleep(sample_dt)
    s2 = _read_proc_snapshot()

    groups: Dict[str, Dict[str, Any]] = {}
    total_cpu_s = 0.0

    for pid, (t2, rss_mb, comm, cmd, in_wd) in s2.items():
        # Skip jolla-settings itself while user is viewing battery stats
        if comm in ("jolla-settings", "python3") and "jolla-settings" in cmd:
            continue
        t1 = s1.get(pid, (t2,))[0]
        cpu_s = t2 / hz
        live_pct = max(0.0, (t2 - t1) / hz / sample_dt * 100.0)
        if cpu_s < 0.5 and live_pct < 0.5:
            continue
        gkey, name, subtitle, platform = _classify_process(comm, cmd, in_wd, pl)
        total_cpu_s += cpu_s
        g = groups.get(gkey)
        if g is None:
            groups[gkey] = {
                "key": gkey,
                "name": name,
                "subtitle": subtitle,
                "platform": platform,
                "cpuSec": cpu_s,
                "livePct": live_pct,
                "rssMb": rss_mb,
            }
        else:
            g["cpuSec"] += cpu_s
            g["livePct"] += live_pct
            g["rssMb"] += rss_mb

    if not groups:
        return []

    ranked = sorted(groups.values(), key=lambda x: x["cpuSec"], reverse=True)
    denom = max(1.0, total_cpu_s)
    top: List[Dict[str, Any]] = []
    for idx, item in enumerate(ranked[:limit], start=1):
        share = min(100.0, (item["cpuSec"] / denom) * 100.0)
        top.append({
            "rank": idx,
            "name": item["name"],
            "subtitle": item["subtitle"],
            "platform": item["platform"],
            "sharePct": round(share, 1),
            "cpuTimeText": _format_duration_s(item["cpuSec"], pl),
            "liveCpuPct": round(item["livePct"], 1),
            "rssMb": int(round(item["rssMb"])),
        })
    return top


def _load_history_samples(live_cap: int, live_chg: bool, live_cur_ma: int, live_temp_dc: int) -> List[Dict[str, int]]:
    samples: List[Dict[str, int]] = []
    try:
        if HISTORY_FILE.is_file():
            raw = json.loads(HISTORY_FILE.read_text(encoding="utf-8", errors="ignore"))
            if isinstance(raw, dict) and isinstance(raw.get("samples"), list):
                for s in raw["samples"]:
                    if isinstance(s, dict) and "ts" in s and "cap" in s:
                        samples.append({
                            "ts": int(s["ts"]),
                            "cap": max(0, min(100, int(s["cap"]))),
                            "chg": 1 if s.get("chg") else 0,
                            "cur": int(s.get("cur", 0)),
                            "temp": int(s.get("temp", 0)),
                        })
    except Exception:
        samples = []

    now_ts = int(time.time())
    live_sample = {
        "ts": now_ts,
        "cap": max(0, min(100, live_cap)),
        "chg": 1 if live_chg else 0,
        "cur": live_cur_ma,
        "temp": live_temp_dc,
    }
    if not samples or (now_ts - samples[-1]["ts"]) >= 20 or samples[-1]["cap"] != live_sample["cap"]:
        samples.append(live_sample)
    samples.sort(key=lambda s: s["ts"])
    return samples


def _build_hourly_buckets(samples: List[Dict[str, int]], hours: int = 24) -> Tuple[List[Dict[str, Any]], int, int]:
    """Group battery samples into `hours` clock-hour buckets ending with the current hour."""
    now = time.time()
    lt = time.localtime(now)
    # Start of current clock hour (epoch seconds)
    cur_hour_start = int(time.mktime((lt.tm_year, lt.tm_mon, lt.tm_mday, lt.tm_hour, 0, 0, lt.tm_wday, lt.tm_yday, lt.tm_isdst)))
    first_hour_start = cur_hour_start - (hours - 1) * 3600

    # Keep samples relevant to window (including one sample just before window for baseline)
    baseline: Optional[Dict[str, int]] = None
    in_window: List[Dict[str, int]] = []
    for s in samples:
        if s["ts"] < first_hour_start:
            baseline = s
        else:
            in_window.append(s)

    by_slot: List[List[Dict[str, int]]] = [[] for _ in range(hours)]
    for s in in_window:
        idx = (s["ts"] - first_hour_start) // 3600
        if 0 <= idx < hours:
            by_slot[idx].append(s)

    first_data_idx = -1
    for i in range(hours):
        if by_slot[i]:
            first_data_idx = i
            break

    buckets: List[Dict[str, Any]] = []
    prev_level: Optional[int] = baseline["cap"] if baseline is not None else None
    prev_chg: bool = bool(baseline["chg"]) if baseline is not None else False
    recorded_hours = 0

    for i in range(hours):
        h_start = first_hour_start + i * 3600
        h_lt = time.localtime(h_start)
        h_next_lt = time.localtime(h_start + 3600)
        label = f"{h_lt.tm_hour:02d}:00"
        range_label = f"{h_lt.tm_hour:02d}:00 – {h_next_lt.tm_hour:02d}:00"
        short_label = f"{h_lt.tm_hour:02d}"
        slot = by_slot[i]

        if slot:
            caps = [s["cap"] for s in slot]
            start_lvl = prev_level if prev_level is not None else caps[0]
            end_lvl = caps[-1]
            avg_lvl = int(round(sum(caps) / len(caps)))
            chg_votes = sum(1 for s in slot if s["chg"])
            charging = (chg_votes * 2 >= len(slot)) or (end_lvl > start_lvl)
            delta = end_lvl - start_lvl
            buckets.append({
                "index": i,
                "hour": h_lt.tm_hour,
                "label": label,
                "rangeLabel": range_label,
                "shortLabel": short_label,
                "hasData": True,
                "interpolated": False,
                "startLevel": start_lvl,
                "endLevel": end_lvl,
                "avgLevel": avg_lvl,
                "minLevel": min(caps),
                "maxLevel": max(caps),
                "delta": delta,
                "drain": max(0, -delta),
                "charging": charging,
                "samples": len(slot),
            })
            prev_level = end_lvl
            prev_chg = charging
            recorded_hours += 1
        elif prev_level is not None and (baseline is not None or (first_data_idx >= 0 and i > first_data_idx)):
            # Smooth continuity during deep sleep hours when battery stayed flat
            next_lvl = prev_level
            next_idx = i
            for j in range(i + 1, hours):
                if by_slot[j]:
                    next_lvl = by_slot[j][0]["cap"]
                    next_idx = j
                    break
            span = max(1, next_idx - (i - 1))
            est_lvl = int(round(prev_level + (next_lvl - prev_level) / span))
            delta = est_lvl - prev_level
            buckets.append({
                "index": i,
                "hour": h_lt.tm_hour,
                "label": label,
                "rangeLabel": range_label,
                "shortLabel": short_label,
                "hasData": True,
                "interpolated": True,
                "startLevel": prev_level,
                "endLevel": est_lvl,
                "avgLevel": est_lvl,
                "minLevel": min(prev_level, est_lvl),
                "maxLevel": max(prev_level, est_lvl),
                "delta": delta,
                "drain": max(0, -delta),
                "charging": prev_chg if delta >= 0 else False,
                "samples": 0,
            })
            prev_level = est_lvl
            recorded_hours += 1
        else:
            buckets.append({
                "index": i,
                "hour": h_lt.tm_hour,
                "label": label,
                "rangeLabel": range_label,
                "shortLabel": short_label,
                "hasData": False,
                "interpolated": False,
                "startLevel": -1,
                "endLevel": -1,
                "avgLevel": -1,
                "minLevel": -1,
                "maxLevel": -1,
                "delta": 0,
                "drain": 0,
                "charging": False,
                "samples": 0,
            })

    return buckets, recorded_hours, len(in_window)


def get_battery_report(hours: int = 24) -> Dict[str, Any]:
    """Return full live battery summary, 24h hourly buckets, and Top 5 processes."""
    pl = _is_polish()
    cap = max(0, min(100, _read_int(BATTERY_DIR / "capacity", 0)))
    raw_status = _read_text(BATTERY_DIR / "status") or "Unknown"
    status_low = raw_status.lower()
    charging = status_low in ("charging", "full")

    if pl:
        status_map = {
            "charging": "Ładowanie",
            "discharging": "Rozładowywanie",
            "full": "Naładowana",
            "not charging": "Podłączona (nie ładuje)",
        }
    else:
        status_map = {
            "charging": "Charging",
            "discharging": "Discharging",
            "full": "Full",
            "not charging": "Plugged in (not charging)",
        }
    status_label = status_map.get(status_low, raw_status)

    cur_ua = _read_int(BATTERY_DIR / "current_now", 0)
    volt_uv = _read_int(BATTERY_DIR / "voltage_now", 0)
    temp_dc = _read_int(BATTERY_DIR / "temp", 0)
    charge_full_uah = _read_int(BATTERY_DIR / "charge_full", 0)
    cycles = _read_int(BATTERY_DIR / "cycle_count", -1)

    cur_ma = int(round(cur_ua / 1000.0))
    volt_v = round(volt_uv / 1_000_000.0, 2) if volt_uv > 0 else 0.0
    power_w = round((abs(cur_ua) / 1_000_000.0) * (volt_uv / 1_000_000.0), 2) if volt_uv > 0 else 0.0
    temp_c = round(temp_dc / 10.0, 1)
    full_mah = int(round(charge_full_uah / 1000.0)) if charge_full_uah > 0 else 0

    try:
        uptime_s = float(Path("/proc/uptime").read_text(encoding="utf-8").split()[0])
    except Exception:
        uptime_s = 0.0

    samples = _load_history_samples(cap, charging, cur_ma, temp_dc)
    buckets, recorded_hours, sample_count = _build_hourly_buckets(samples, hours=max(6, min(48, int(hours))))
    top_procs = _compute_top_processes(limit=5, pl=pl)

    return {
        "ok": True,
        "pl": pl,
        "capacity": cap,
        "status": status_label,
        "charging": charging,
        "currentMa": cur_ma,
        "voltageV": volt_v,
        "powerW": power_w,
        "tempC": temp_c,
        "fullMah": full_mah,
        "cycles": cycles,
        "uptimeText": _format_duration_s(uptime_s, pl),
        "hourly": buckets,
        "recordedHours": recorded_hours,
        "sampleCount": sample_count,
        "topProcesses": top_procs,
        "updatedAt": time.strftime("%H:%M:%S"),
    }
