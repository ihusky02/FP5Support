#!/usr/bin/env python3
"""fp5_call_backend.py - Ultra-lightweight stdlib backend for Sailfish OS VoIP Call UI.

Zero persistent sockets, zero background threads, zero caches: reads atomic
/run/fp5-appsupport/call_state.json and dispatches one-shot JSON actions over
/run/fp5-appsupport/call.sock so memory stays strictly bounded.
"""

from __future__ import annotations

import json
import os
import socket
import time
from pathlib import Path
from typing import Any, Dict

STATE_FILE = Path("/run/fp5-appsupport/call_state.json")
CALL_SOCK = Path("/run/fp5-appsupport/call.sock")
MAX_RINGING_AGE_SEC = 95.0

_LAST_MTIME_NS = -1
_LAST_STATE: Dict[str, Any] = {"state": "ended"}


def read_state() -> Dict[str, Any]:
    global _LAST_MTIME_NS, _LAST_STATE
    try:
        st = os.stat(STATE_FILE)
        if st.st_mtime_ns != _LAST_MTIME_NS:
            raw = STATE_FILE.read_text(encoding="utf-8", errors="ignore").strip()
            data = json.loads(raw) if raw else {"state": "ended"}
            if not isinstance(data, dict):
                data = {"state": "ended"}
            _LAST_MTIME_NS = st.st_mtime_ns
            _LAST_STATE = data
    except FileNotFoundError:
        _LAST_MTIME_NS = -1
        _LAST_STATE = {"state": "ended"}
    except Exception:
        pass

    out = dict(_LAST_STATE)
    state = str(out.get("state") or "ended")
    # Safety TTL: a ringing call cannot legitimately ring forever without updates
    if state == "ringing":
        ts = float(out.get("host_ts") or 0.0)
        if ts > 0.0 and (time.time() - ts) > MAX_RINGING_AGE_SEC:
            out["state"] = "ended"
    return out


def send_action(action: str, key: str = "") -> Dict[str, Any]:
    act = str(action or "").strip().lower()
    if act not in ("answer", "decline", "hangup", "silence"):
        return {"ok": False, "error": "invalid action"}
    if not CALL_SOCK.exists():
        return {"ok": False, "error": "call socket unavailable"}
    sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    try:
        sock.settimeout(2.5)
        sock.connect(str(CALL_SOCK))
        payload = json.dumps({"cmd": act, "key": str(key or "")}) + "\n"
        sock.sendall(payload.encode("utf-8"))
        buf = b""
        while len(buf) < 4096:
            chunk = sock.recv(1024)
            if not chunk:
                break
            buf += chunk
            if b"\n" in buf:
                break
        if buf:
            return json.loads(buf.decode("utf-8", errors="ignore").splitlines()[0])
        return {"ok": True}
    except Exception as exc:
        return {"ok": False, "error": str(exc)}
    finally:
        try:
            sock.close()
        except Exception:
            pass
