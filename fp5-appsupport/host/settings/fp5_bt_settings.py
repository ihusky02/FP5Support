#!/usr/bin/env python3
"""fp5_bt_settings.py - PyOtherSide backend for Sailfish OS Settings -> Waydroid."""

from __future__ import annotations

import json
import os
import socket
import threading
from typing import Any, Dict, Optional

try:
    import pyotherside  # type: ignore
except ImportError:
    pyotherside = None

BT_SOCK_PATH = "/run/fp5-appsupport/bt.sock"
NOTIF_CTL_SOCK_PATH = "/run/fp5-appsupport/notif-ctl.sock"
ANDROID_MEDIA_CFG = os.path.expanduser("~/.config/harbour-galaxybuds/android_media_enabled")

_SWITCH_LOCK = threading.Lock()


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
