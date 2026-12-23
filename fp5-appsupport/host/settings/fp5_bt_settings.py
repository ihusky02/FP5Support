#!/usr/bin/env python3
"""fp5_bt_settings.py - PyOtherSide backend for Sailfish OS Settings -> Waydroid."""

from __future__ import annotations

import json
import os
import socket
import subprocess
import threading
from typing import Any, Dict, Optional, Tuple

try:
    import pyotherside  # type: ignore
except ImportError:
    pyotherside = None

BT_SOCK_PATH = "/run/fp5-appsupport/bt.sock"
NOTIF_CTL_SOCK_PATH = "/run/fp5-appsupport/notif-ctl.sock"
ANDROID_MEDIA_CFG = os.path.expanduser("~/.config/harbour-galaxybuds/android_media_enabled")

_SWITCH_LOCK = threading.Lock()
_FREEZE_LOCK = threading.Lock()
_PAGE_SIZE = os.sysconf("SC_PAGE_SIZE") if hasattr(os, "sysconf") else 4096


def _read_media_enabled() -> bool:
    try:
        if os.path.isfile(ANDROID_MEDIA_CFG):
            with open(ANDROID_MEDIA_CFG, "r", encoding="utf-8") as fh:
                return fh.read().strip().lower() not in ("0", "false", "off", "no")
    except OSError:
        pass
    return True


def _write_media_enabled(enabled: bool) -> None:
    try:
        os.makedirs(os.path.dirname(ANDROID_MEDIA_CFG), exist_ok=True)
        with open(ANDROID_MEDIA_CFG, "w", encoding="utf-8") as fh:
            fh.write("1\n" if enabled else "0\n")
    except OSError:
        pass


def _bt_rpc(req: Dict[str, Any], timeout: float = 4.0) -> Optional[Dict[str, Any]]:
    if not os.path.exists(BT_SOCK_PATH):
        return None
    try:
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.settimeout(timeout)
        s.connect(BT_SOCK_PATH)
        s.sendall((json.dumps(req) + "\n").encode("utf-8"))
        data = b""
        while len(data) < 65536:
            chunk = s.recv(4096)
            if not chunk:
                break
            data += chunk
            if b"\n" in data:
                break
        s.close()
        if data:
            return json.loads(data.decode("utf-8", errors="ignore").splitlines()[0])
    except Exception:
        pass
    return None


def _format_status(resp: Optional[Dict[str, Any]], switching: bool = False) -> Dict[str, Any]:
    media_on = _read_media_enabled()
    if not resp:
        return {
            "bridgeAvailable": False,
            "mode": "shared",
            "powered": False,
            "adapterMac": "",
            "switching": switching,
            "androidMediaControl": media_on,
        }
    mode = str(resp.get("mode", "shared") or "shared")
    powered = bool(resp.get("powered", False))
    mac = ""
    probe = resp.get("hci_probe") or {}
    adapters = probe.get("adapters") or []
    if adapters and isinstance(adapters[0], dict):
        mac = str(adapters[0].get("bdaddr", "") or "")
    return {
        "bridgeAvailable": True,
        "mode": mode,
        "powered": powered,
        "adapterMac": mac,
        "switching": switching,
        "androidMediaControl": media_on,
    }


def _emit(st: Dict[str, Any]) -> None:
    if pyotherside is not None:
        try:
            pyotherside.send("btStatusChanged", st)
        except Exception:
            pass


def get_status() -> Dict[str, Any]:
    resp = _bt_rpc({"cmd": "status"}, timeout=3.0)
    return _format_status(resp, switching=False)


def set_bt_mode(target: str) -> None:
    t = "android" if str(target).strip().lower() == "android" else "sailfish"

    def _worker() -> None:
        with _SWITCH_LOCK:
            cur = _format_status(_bt_rpc({"cmd": "status"}, timeout=2.5), switching=True)
            _emit(cur)
            resp = _bt_rpc({"cmd": "handoff", "target": t}, timeout=20.0)
            if resp is None:
                resp = _bt_rpc({"cmd": "status"}, timeout=3.0)
            _emit(_format_status(resp, switching=False))

    threading.Thread(target=_worker, daemon=True).start()


def set_android_media_control(enabled: bool) -> Dict[str, Any]:
    _write_media_enabled(bool(enabled))
    st = get_status()
    _emit(st)
    return st


def _notif_ctl_rpc(req: Dict[str, Any], timeout: float = 5.0) -> Optional[Dict[str, Any]]:
    if not os.path.exists(NOTIF_CTL_SOCK_PATH):
        return None
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    try:
        s.settimeout(timeout)
        s.connect(NOTIF_CTL_SOCK_PATH)
        s.sendall((json.dumps(req) + "\n").encode("utf-8"))
        data = b""
        while len(data) < 262144:
            chunk = s.recv(4096)
            if not chunk:
                break
            data += chunk
            if b"\n" in data:
                break
        if data:
            return json.loads(data.decode("utf-8", errors="ignore").splitlines()[0])
    except Exception:
        pass
    finally:
        try:
            s.close()
        except Exception:
            pass
    return None


def list_user_apps() -> Dict[str, Any]:
    resp = _notif_ctl_rpc({"cmd": "list_apps"}, timeout=6.0)
    if not resp or not resp.get("ok"):
        return {"ok": False, "apps": []}
    return {"ok": True, "apps": resp.get("apps") or []}


def set_app_notifications(pkg: str, enabled: bool) -> Dict[str, Any]:
    resp = _notif_ctl_rpc({"cmd": "set_app", "pkg": str(pkg or ""), "enabled": bool(enabled)}, timeout=4.0)
    if not resp:
        return {"ok": False, "pkg": pkg, "enabled": bool(enabled)}
    return resp


def _read_cgroup_frozen() -> Optional[bool]:
    for path, frozen_vals, thawed_vals in (
        ("/sys/fs/cgroup/freezer/lxc.payload.waydroid/freezer.state", ("FROZEN", "FREEZING"), ("THAWED",)),
        ("/sys/fs/cgroup/lxc.payload.waydroid/cgroup.freeze", ("1",), ("0",)),
    ):
        try:
            with open(path, "r", encoding="utf-8") as fh:
                val = fh.read().strip().upper()
            if val in frozen_vals:
                return True
            if val in thawed_vals:
                return False
        except OSError:
            continue
    return None


def _count_waydroid_procs_and_mem() -> Tuple[int, int]:
    procs = 0
    mem_mb = 0

    for cg_procs in (
        "/sys/fs/cgroup/freezer/lxc.payload.waydroid/cgroup.procs",
        "/sys/fs/cgroup/lxc.payload.waydroid/cgroup.procs",
    ):
        try:
            with open(cg_procs, "r", encoding="utf-8") as fh:
                lines = [ln for ln in fh.read().splitlines() if ln.strip().isdigit()]
            if lines:
                procs = len(lines)
                break
        except OSError:
            continue

    for mem_path in (
        "/sys/fs/cgroup/memory/lxc.payload.waydroid/memory.usage_in_bytes",
        "/sys/fs/cgroup/lxc.payload.waydroid/memory.current",
    ):
        try:
            with open(mem_path, "r", encoding="utf-8") as fh:
                raw = int(fh.read().strip())
            if raw > 0:
                mem_mb = int(round(raw / (1024.0 * 1024.0)))
                break
        except (OSError, ValueError):
            continue

    if procs > 0 and mem_mb > 0:
        return (procs, mem_mb)

    fallback_procs = 0
    pss_kb = 0
    rss_kb = 0
    used_pss = False
    try:
        entries = os.listdir("/proc")
    except OSError:
        return (procs, mem_mb)
    for name in entries:
        if not name.isdigit():
            continue
        try:
            with open(f"/proc/{name}/cgroup", "r", encoding="utf-8", errors="ignore") as fh:
                cg = fh.read()
        except OSError:
            continue
        if "lxc.payload.waydroid" not in cg:
            continue
        fallback_procs += 1
        if mem_mb == 0:
            got_pss = False
            try:
                with open(f"/proc/{name}/smaps_rollup", "r", encoding="utf-8", errors="ignore") as fh:
                    for line in fh:
                        if line.startswith("Pss:"):
                            parts = line.split()
                            if len(parts) >= 2:
                                pss_kb += int(parts[1])
                                got_pss = True
                                used_pss = True
                            break
            except (OSError, ValueError):
                pass
            if not got_pss:
                try:
                    with open(f"/proc/{name}/statm", "r", encoding="utf-8", errors="ignore") as fh:
                        parts = fh.read().split()
                        if len(parts) >= 2:
                            rss_kb += (int(parts[1]) * _PAGE_SIZE) // 1024
                except (OSError, ValueError):
                    pass
    if procs == 0:
        procs = fallback_procs
    if mem_mb == 0:
        mem_mb = int(round((pss_kb if used_pss else rss_kb) / 1024.0))
    return (procs, mem_mb)


def get_freeze_status(busy: bool = False, error: str = "") -> Dict[str, Any]:
    session_state = "STOPPED"
    container_state = "STOPPED"
    try:
        proc = subprocess.run(
            ["waydroid", "status"],
            capture_output=True,
            text=True,
            timeout=4.0,
            check=False,
        )
        for line in (proc.stdout or "").splitlines():
            low = line.strip().lower()
            if low.startswith("session:"):
                session_state = line.split(":", 1)[1].strip().upper()
            elif low.startswith("container:"):
                container_state = line.split(":", 1)[1].strip().upper()
    except Exception:
        pass

    cg_frozen = _read_cgroup_frozen()
    if cg_frozen is True:
        container_state = "FROZEN"
    elif cg_frozen is False and container_state == "FROZEN":
        container_state = "RUNNING"

    procs, mem_mb = _count_waydroid_procs_and_mem()
    if container_state == "STOPPED" and procs > 0:
        container_state = "FROZEN" if cg_frozen is True else "RUNNING"

    frozen = container_state == "FROZEN"
    running = container_state in ("RUNNING", "FROZEN")
    return {
        "ok": True,
        "sessionState": session_state,
        "containerState": container_state,
        "frozen": frozen,
        "running": running,
        "busy": bool(busy),
        "procs": procs,
        "memMb": mem_mb,
        "error": str(error or ""),
    }


def _emit_freeze(st: Dict[str, Any]) -> None:
    if pyotherside is not None:
        try:
            pyotherside.send("freezeStatusChanged", st)
        except Exception:
            pass


def set_container_frozen(freeze: bool) -> None:
    method = "id.waydro.ContainerManager.Freeze" if bool(freeze) else "id.waydro.ContainerManager.Unfreeze"

    def _worker() -> None:
        with _FREEZE_LOCK:
            _emit_freeze(get_freeze_status(busy=True))
            err = ""
            try:
                res = subprocess.run(
                    [
                        "dbus-send",
                        "--system",
                        "--print-reply",
                        "--dest=id.waydro.Container",
                        "/ContainerManager",
                        method,
                    ],
                    capture_output=True,
                    text=True,
                    timeout=12.0,
                    check=False,
                )
                if res.returncode != 0:
                    err = (res.stderr or res.stdout or "D-Bus call failed").strip().splitlines()[-1]
            except Exception as exc:
                err = str(exc)
            _emit_freeze(get_freeze_status(busy=False, error=err))

    threading.Thread(target=_worker, daemon=True).start()
