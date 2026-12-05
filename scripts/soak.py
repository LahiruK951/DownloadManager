"""Soak test: run a FluxDM build for a long time against a local server and record how it holds up.

    python scripts/soak.py --exe build/sandbox/FluxDM.exe --url http://127.0.0.1:8790/big.zip
                           --minutes 45 --tab 0 --out <dir>

Uses a throwaway profile in <out>/profile (FLUXDM_DATA_DIR) and runs offscreen (no window, no tray
icon on the desktop). The first launch adds the download through the app's single-instance
channel; the second launch (FLUXDM_DEV_OPEN=panel) selects it and opens the bottom panel on --tab
(0 General, 1 Files, 2 Log), so the details view is live the whole time.

Every --interval seconds a row goes to <out>/samples.csv: private bytes, working set, handles,
GDI/USER objects, threads, CPU seconds, how long the UI thread takes to answer a ping on the
channel, log lines written, and the download's segment count and progress (from the database).
At the end the app is terminated and the downloaded part file is deleted.
"""
import argparse
import csv
import ctypes
import ctypes.wintypes as wt
import json
import os
import shutil
import sqlite3
import subprocess
import sys
import threading
import time

k32 = ctypes.WinDLL("kernel32", use_last_error=True)
psapi = ctypes.WinDLL("psapi", use_last_error=True)
user32 = ctypes.WinDLL("user32", use_last_error=True)


class PMC(ctypes.Structure):
    _fields_ = [("cb", wt.DWORD), ("PageFaultCount", wt.DWORD), ("PeakWorkingSetSize", ctypes.c_size_t),
                ("WorkingSetSize", ctypes.c_size_t), ("QuotaPeakPagedPoolUsage", ctypes.c_size_t),
                ("QuotaPagedPoolUsage", ctypes.c_size_t), ("QuotaPeakNonPagedPoolUsage", ctypes.c_size_t),
                ("QuotaNonPagedPoolUsage", ctypes.c_size_t), ("PagefileUsage", ctypes.c_size_t),
                ("PeakPagefileUsage", ctypes.c_size_t), ("PrivateUsage", ctypes.c_size_t)]


class THREADENTRY32(ctypes.Structure):
    _fields_ = [("dwSize", wt.DWORD), ("cntUsage", wt.DWORD), ("th32ThreadID", wt.DWORD),
                ("th32OwnerProcessID", wt.DWORD), ("tpBasePri", wt.LONG), ("tpDeltaPri", wt.LONG),
                ("dwFlags", wt.DWORD)]


PROCESS_QUERY_INFORMATION = 0x0400
PROCESS_VM_READ = 0x0010


def proc_metrics(pid):
    h = k32.OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, False, pid)
    if not h:
        return None
    try:
        pmc = PMC()
        pmc.cb = ctypes.sizeof(PMC)
        psapi.GetProcessMemoryInfo(h, ctypes.byref(pmc), pmc.cb)
        handles = wt.DWORD()
        k32.GetProcessHandleCount(h, ctypes.byref(handles))
        gdi = user32.GetGuiResources(h, 0)
        usr = user32.GetGuiResources(h, 1)
        c, e, kt, ut = wt.FILETIME(), wt.FILETIME(), wt.FILETIME(), wt.FILETIME()
        k32.GetProcessTimes(h, ctypes.byref(c), ctypes.byref(e), ctypes.byref(kt), ctypes.byref(ut))
        cpu = ((kt.dwHighDateTime << 32 | kt.dwLowDateTime) + (ut.dwHighDateTime << 32 | ut.dwLowDateTime)) / 1e7
    finally:
        k32.CloseHandle(h)
    return {"private_mb": pmc.PrivateUsage / 2**20, "ws_mb": pmc.WorkingSetSize / 2**20, "handles": handles.value,
            "gdi": gdi, "user": usr, "cpu_s": cpu, "threads": thread_count(pid)}


def thread_count(pid):
    snap = k32.CreateToolhelp32Snapshot(0x4, 0)  # TH32CS_SNAPTHREAD
    if snap in (0, -1):
        return -1
    te = THREADENTRY32()
    te.dwSize = ctypes.sizeof(te)
    n = 0
    ok = k32.Thread32First(snap, ctypes.byref(te))
    while ok:
        if te.th32OwnerProcessID == pid:
            n += 1
        ok = k32.Thread32Next(snap, ctypes.byref(te))
    k32.CloseHandle(snap)
    return n


def list_pipes():
    try:
        return {p for p in os.listdir("\\\\.\\pipe\\") if p.startswith("FluxDM-")}
    except OSError:
        return set()


def channel_request(pipe, obj, timeout=20.0):
    """Send one JSON line on the app's channel; returns (seconds, reply) or (None, error)."""
    result = {}

    def run():
        t0 = time.perf_counter()
        try:
            with open("\\\\.\\pipe\\" + pipe, "r+b", buffering=0) as f:
                f.write((json.dumps(obj) + "\n").encode())
                buf = b""
                while not buf.endswith(b"\n"):
                    b = f.read(4096)
                    if not b:
                        break
                    buf += b
            result["t"] = time.perf_counter() - t0
            result["r"] = buf.decode(errors="replace").strip()
        except OSError as e:
            result["r"] = str(e)

    th = threading.Thread(target=run, daemon=True)
    th.start()
    th.join(timeout)
    if th.is_alive():
        return None, "timeout"
    return result.get("t"), result.get("r")


def launch(exe, profile, dev_open, extra_env=None):
    env = dict(os.environ)
    env.update(extra_env or {})
    env.update({"FLUXDM_DATA_DIR": profile, "QT_QPA_PLATFORM": "offscreen",
                "QT_QPA_FONTDIR": os.path.join(os.environ.get("WINDIR", "C:\\Windows"), "Fonts")})
    if dev_open:
        env["FLUXDM_DEV_OPEN"] = dev_open
    else:
        env.pop("FLUXDM_DEV_OPEN", None)
    before = list_pipes()
    p = subprocess.Popen([exe], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                         creationflags=0x08000000)  # CREATE_NO_WINDOW
    pipe = None
    for _ in range(120):
        time.sleep(0.5)
        new = list_pipes() - before
        if new:
            pipe = sorted(new)[0]
            break
        if p.poll() is not None:
            break
    if not pipe:
        p.kill()
        sys.exit("the app did not open its channel (exit code %s)" % p.poll())
    # Never talk to the user's own instance: dev profiles always carry a hash suffix.
    assert pipe.count("-") >= 2, pipe
    return p, pipe


def db_state(profile):
    path = os.path.join(profile, "db.sqlite")
    try:
        c = sqlite3.connect(f"file:{path}?mode=ro", uri=True, timeout=2)
        row = c.execute("select receivedBytes, totalBytes, resumeData, state from downloads order by id desc limit 1").fetchone()
        c.close()
    except sqlite3.Error:
        return {}
    if not row:
        return {}
    segs = -1
    if row[2]:
        try:
            segs = len(json.loads(row[2]).get("segments", []))
        except (ValueError, AttributeError):
            pass
    return {"received_mb": (row[0] or 0) / 2**20, "segments": segs, "state": row[3]}


class LogCounter:
    def __init__(self, logdir):
        self.path = os.path.join(logdir, "fluxdm.log")
        self.pos = 0
        self.size = 0

    def new_lines(self):
        try:
            size = os.path.getsize(self.path)
        except OSError:
            return 0
        n = 0
        if size < self.pos:  # rotated: the rest of the old file is fluxdm.1.log
            n += self._count(self.path.replace("fluxdm.log", "fluxdm.1.log"), self.pos)
            self.pos = 0
        n += self._count(self.path, self.pos)
        return n

    def _count(self, path, start):
        try:
            with open(path, "rb") as f:
                f.seek(start)
                data = f.read()
                if path == self.path:
                    self.pos = start + len(data)
                return data.count(b"\n")
        except OSError:
            return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    ap.add_argument("--url", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--minutes", type=float, default=45)
    ap.add_argument("--interval", type=float, default=30)
    ap.add_argument("--tab", type=int, default=0, help="bottom panel tab: 0 General, 1 Files, 2 Log, -1 panel closed")
    ap.add_argument("--keep", action="store_true", help="keep the profile and downloaded data")
    ap.add_argument("--env", action="append", default=[], metavar="NAME=VALUE",
                    help="extra environment for the app, e.g. FLUXDM_DEV_DEMO=1 for demo:// links")
    a = ap.parse_args()

    exe = os.path.abspath(a.exe)
    out = os.path.abspath(a.out)
    profile = os.path.join(out, "profile")
    dl = os.path.join(out, "dl")
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(profile)
    os.makedirs(dl)
    with open(os.path.join(profile, "settings.ini"), "w", encoding="utf-8") as f:
        f.write("[General]\n")
        f.write("defaultFolder=" + dl.replace("\\", "\\\\") + "\n")
        f.write("bottomPanelOpened=%s\n" % ("false" if a.tab < 0 else "true"))
        f.write("bottomPanelCurrentTab=%d\n" % max(0, a.tab))
        f.write("trayHintShown=true\nautoCheckUpdates=false\n")

    extra = dict(e.split("=", 1) for e in a.env)

    # 1) add the download, let it get going, stop
    p, pipe = launch(exe, profile, None, extra)
    t, r = channel_request(pipe, {"cmd": "download", "url": a.url, "silent": True})
    print("add:", r, flush=True)
    time.sleep(8)
    p.kill()
    p.wait()
    time.sleep(1)

    # 2) the measured run, with the download selected and the panel open
    dev_open = {0: "panel", 1: "panel-files", 2: "panel-log"}.get(a.tab, "")
    p, pipe = launch(exe, profile, dev_open or None, extra)
    if not dev_open:  # panel closed: nothing to open
        pass
    logs = LogCounter(os.path.join(profile, "logs"))
    logs.new_lines()
    csv_path = os.path.join(out, "samples.csv")
    fields = ["t_min", "private_mb", "ws_mb", "handles", "gdi", "user", "threads", "cpu_s", "cpu_pct",
              "ping_ms", "log_lines", "segments", "received_mb", "state"]
    t0 = time.monotonic()
    last_cpu, last_t = None, t0
    with open(csv_path, "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        while True:
            now = time.monotonic()
            m = proc_metrics(p.pid)
            if m is None or p.poll() is not None:
                print("the app exited (code %s)" % p.poll(), flush=True)
                break
            ping, reply = channel_request(pipe, {"cmd": "ping"})
            row = {"t_min": round((now - t0) / 60, 2), **{k: round(v, 1) if isinstance(v, float) else v for k, v in m.items()},
                   "ping_ms": round(ping * 1000, 1) if ping is not None else -1,
                   "log_lines": logs.new_lines(), **db_state(profile)}
            row["cpu_pct"] = round(100 * (m["cpu_s"] - last_cpu) / (now - last_t), 1) if last_cpu is not None else 0
            last_cpu, last_t = m["cpu_s"], now
            row = {k: (round(v, 1) if isinstance(v, float) else v) for k, v in row.items()}
            w.writerow(row)
            f.flush()
            print(" ".join(f"{k}={row.get(k)}" for k in fields), flush=True)
            if now - t0 >= a.minutes * 60:
                break
            time.sleep(max(1.0, a.interval - (time.monotonic() - now)))
    if p.poll() is None:
        p.kill()
        p.wait()
    if not a.keep:
        time.sleep(1)
        shutil.rmtree(dl, ignore_errors=True)
    print("samples:", csv_path, flush=True)


if __name__ == "__main__":
    main()
