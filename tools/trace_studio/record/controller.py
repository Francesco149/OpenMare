"""record/controller.py — subprocess controllers for the browser self-service loop.

  RecordController   owns the `frida_capture.py --record-input` subprocess (the
                     retail recorder), paranoid about never leaving a stray.
  CaptureController  runs `trace_studio.py capture` so the browser can drive
                     the record→view→mark→re-capture loop without the CLI.

OpenMare deltas vs openrecet: the recorder runs retail VISIBLE at wall clock
(--force-windowed --keep-window-style, no turbo — the user is playing), and
the recording (input.jsonl) is line-buffered LIVE into the run dir, so
"recovery" is just using the streamed file; on stop we SIGINT (the harness
finalizes + writes run.json), then copy input.jsonl + anchors.jsonl to
runs/recordings/<name>[.anchors].jsonl.
"""
from __future__ import annotations

import json
import os
import re
import shutil
import signal
import subprocess
import sys
import threading
import time
from pathlib import Path

from ..paths import ROOT


def _argv_is_capture(parts: list[str]) -> bool:
    """True iff argv is a `trace_studio.py capture …` invocation (also covers
    recapture/drill, which run as `capture`). Must NOT match the `serve`
    process, else cancel would kill the studio server."""
    idx = next((k for k, p in enumerate(parts)
                if p.endswith("trace_studio.py")), None)
    return idx is not None and idx + 1 < len(parts) and parts[idx + 1] == "capture"


def _orphan_capture_pgids() -> list[int]:
    """Process groups of `trace_studio.py capture` subprocesses currently alive
    (/proc scan) — reaps a capture a PRIOR server instance spawned."""
    pgids: set[int] = set()
    proc_root = Path("/proc")
    if not proc_root.is_dir():
        return []
    for pid_dir in proc_root.iterdir():
        if not pid_dir.name.isdigit():
            continue
        try:
            parts = [p.decode("utf-8", "replace") for p in
                     (pid_dir / "cmdline").read_bytes().split(b"\0") if p]
        except (FileNotFoundError, ProcessLookupError, PermissionError, OSError):
            continue
        if not _argv_is_capture(parts):
            continue
        try:
            pgids.add(os.getpgid(int(pid_dir.name)))
        except (ProcessLookupError, PermissionError, ValueError, OSError):
            pass
    return sorted(pgids)


class RecordController:
    """Owns the `frida_capture.py --record-input` subprocess driven by the
    studio record panel. Own process group so the WHOLE group can be
    signalled; stop() SIGINTs (the harness finalizes on SIGINT), escalates,
    and a process-exit hook force-kills any survivor."""

    PIDFILE = ROOT / "runs" / "recordings" / ".studio_recorder.json"

    def __init__(self, remote: str):
        self.remote = remote
        self.lock = threading.Lock()
        self.proc: subprocess.Popen | None = None
        self.pgid: int | None = None
        self.name: str | None = None
        self.out: Path | None = None
        self.log: Path | None = None
        self.run_dir: Path | None = None
        self.started: float = 0.0

    @classmethod
    def reap_orphan(cls) -> None:
        try:
            info = json.loads(cls.PIDFILE.read_text())
        except (FileNotFoundError, json.JSONDecodeError):
            return
        pgid = info.get("pgid")
        try:
            if pgid:
                os.killpg(pgid, signal.SIGKILL)
                print(f"trace_studio: reaped orphaned recorder pgid={pgid}",
                      flush=True)
        except (ProcessLookupError, PermissionError):
            pass
        cls.PIDFILE.unlink(missing_ok=True)

    def _clear_pidfile(self) -> None:
        self.PIDFILE.unlink(missing_ok=True)

    def _alive(self) -> bool:
        return self.proc is not None and self.proc.poll() is None

    def start(self, name: str) -> dict:
        with self.lock:
            if self._alive():
                return {"ok": False, "error": f"already recording '{self.name}'"}
            safe = re.sub(r"[^\w.-]", "_", name) or time.strftime("rec-%Y%m%d-%H%M%S")
            rec_dir = ROOT / "runs" / "recordings"
            rec_dir.mkdir(parents=True, exist_ok=True)
            out = rec_dir / f"{safe}.jsonl"
            log = rec_dir / f"{safe}.reclog.txt"
            run_dir = rec_dir / f"_rt_{safe}"
            cmd = [sys.executable, str(ROOT / "tools" / "frida_capture.py"),
                   "--remote", self.remote,
                   "--run-dir", str(run_dir),
                   "--record-input", "--anchor-trace",
                   "--force-windowed", "--keep-window-style",
                   "--max-frames", "2000000",
                   "--duration-ms", str(60 * 60 * 1000)]
            logf = log.open("w")
            try:
                self.proc = subprocess.Popen(
                    cmd, cwd=str(ROOT), stdout=logf, stderr=subprocess.STDOUT,
                    start_new_session=True)
            except Exception as e:                       # noqa: BLE001
                logf.close()
                return {"ok": False, "error": f"spawn failed: {e!r}"}
            self.pgid = os.getpgid(self.proc.pid)
            self.name, self.out, self.log = safe, out, log
            self.run_dir = run_dir
            self.started = time.time()
            try:
                self.PIDFILE.write_text(json.dumps(
                    {"pid": self.proc.pid, "pgid": self.pgid, "name": safe}))
            except OSError:
                pass
            return {"ok": True, "name": safe, "out": str(out),
                    "pid": self.proc.pid}

    def _live_input(self) -> Path | None:
        if self.run_dir:
            p = self.run_dir / "input.jsonl"
            if p.exists() and p.stat().st_size > 0:
                return p
        return None

    def stop(self, grace_s: float = 60.0) -> dict:
        """SIGINT → wait for the harness to finalize → copy the live-streamed
        input.jsonl (+ anchors.jsonl) to runs/recordings/<name>[.anchors].jsonl.
        The stream is line-buffered the whole run, so even a hung finalize
        loses at most the final partial line."""
        with self.lock:
            if self.proc is None:
                return {"ok": False, "error": "not recording"}
            name, out, run_dir = self.name, self.out, self.run_dir

            if self.proc.poll() is None:
                self._signal_group(signal.SIGINT)
                deadline = time.time() + grace_s
                while time.time() < deadline:
                    if self.proc.poll() is not None:
                        break
                    time.sleep(0.3)

            # Make sure nothing is left running — graceful first, then hard.
            if self.proc.poll() is None:
                self._signal_group(signal.SIGTERM)
                time.sleep(2.0)
            if self.proc.poll() is None:
                self._signal_group(signal.SIGKILL)
                time.sleep(0.5)

            written = False
            src = self._live_input()
            if src and out:
                shutil.copyfile(src, out)
                written = True
                anchors = run_dir / "anchors.jsonl" if run_dir else None
                if anchors and anchors.exists():
                    shutil.copyfile(
                        anchors, out.with_name(f"{out.stem}.anchors.jsonl"))

            res = {"ok": True, "name": name, "out": str(out) if out else None,
                   "written": written,
                   "bytes": (out.stat().st_size if (out and out.exists()) else 0)}
            self.proc = None
            self.pgid = None
            self.run_dir = None
            self._clear_pidfile()
            return res

    def _signal_group(self, sig) -> None:
        try:
            if self.pgid is not None:
                os.killpg(self.pgid, sig)
        except ProcessLookupError:
            pass
        except Exception:                                # noqa: BLE001
            try:
                if self.proc:
                    self.proc.send_signal(sig)
            except Exception:                            # noqa: BLE001
                pass

    def status(self) -> dict:
        with self.lock:
            running = self._alive()
            tail = ""
            if self.log and self.log.exists():
                lines = self.log.read_text(errors="replace").splitlines()
                tail = "\n".join(lines[-8:])
            live = self._live_input()
            return {
                "running": running,
                "name": self.name,
                "elapsed_s": round(time.time() - self.started, 1) if self.started else 0,
                "out": str(self.out) if self.out else None,
                "exists": bool(self.out and self.out.exists()),
                "bytes": (live.stat().st_size if live else
                          (self.out.stat().st_size
                           if (self.out and self.out.exists()) else 0)),
                "remote": self.remote,
                "log_tail": tail,
            }

    def force_cleanup(self) -> None:
        if self._alive():
            self._signal_group(signal.SIGINT)
            time.sleep(1.0)
            if self._alive():
                self._signal_group(signal.SIGKILL)
        self._clear_pidfile()


class CaptureController:
    """Runs a capture/re-capture as a background subprocess so the browser can
    drive the loop without the CLI. One at a time."""

    def __init__(self, remote: str, sess_root: Path):
        self.remote = remote
        self.sess_root = sess_root
        self.lock = threading.Lock()
        self.proc: subprocess.Popen | None = None
        self.session: str | None = None
        self.log: Path | None = None
        self.started: float = 0.0
        self.last_rc: int | None = None
        self.kind: str = "capture"        # capture | recapture | drill

    def _alive(self) -> bool:
        return self.proc is not None and self.proc.poll() is None

    def start(self, spec: str, session: str, target: str,
              caprange: str | None = None, only: str = "both",
              kind: str = "capture",
              extra_args: list[str] | None = None) -> dict:
        with self.lock:
            if self._alive():
                return {"ok": False, "error": f"a capture is already running "
                        f"({self.session})"}
            self.sess_root.mkdir(parents=True, exist_ok=True)
            log = self.sess_root / f".capture-{re.sub(r'[^\w.-]', '_', session)}.log"
            cmd = [sys.executable, str(ROOT / "tools" / "trace_studio.py"),
                   "capture", spec, "--session", session, "--target", target,
                   "--remote", self.remote]
            if caprange:
                cmd += ["--caprange", caprange]
            if only and only != "both":
                cmd += ["--only", only]
            if extra_args:
                cmd += list(extra_args)
            logf = log.open("w")
            try:
                self.proc = subprocess.Popen(
                    cmd, cwd=str(ROOT), stdout=logf, stderr=subprocess.STDOUT,
                    start_new_session=True)
            except Exception as e:                       # noqa: BLE001
                logf.close()
                return {"ok": False, "error": f"spawn failed: {e!r}"}
            self.session, self.log, self.started = session, log, time.time()
            self.last_rc = None
            self.kind = kind
            return {"ok": True, "session": session}

    def status(self) -> dict:
        with self.lock:
            running = self._alive()
            if not running and self.proc is not None:
                self.last_rc = self.proc.poll()
            tail = ""
            if self.log and self.log.exists():
                lines = [l for l in self.log.read_text(errors="replace").splitlines()
                         if l.strip()]
                tail = lines[-1] if lines else ""
            return {"running": running, "session": self.session,
                    "elapsed_s": round(time.time() - self.started, 1) if self.started else 0,
                    "last_rc": self.last_rc, "log_tail": tail}

    def cancel(self) -> dict:
        """Abort the running capture (the JobTray ✕) + reap orphans from prior
        server instances. Signals OUTSIDE the lock so /api/jobs isn't blocked."""
        with self.lock:
            pgid = None
            sess = self.session
            if self.proc is not None and self.proc.poll() is None:
                try:
                    pgid = os.getpgid(self.proc.pid)
                except (ProcessLookupError, OSError):
                    pgid = None

        targets = set(_orphan_capture_pgids())
        if pgid is not None:
            targets.add(pgid)
        if not targets:
            return {"ok": False, "error": "no capture running"}

        def _killpg(pg, sig) -> None:
            try:
                os.killpg(pg, sig)
            except (ProcessLookupError, OSError):
                pass

        for pg in targets:
            _killpg(pg, signal.SIGTERM)
        time.sleep(1.0)
        for pg in targets:
            _killpg(pg, signal.SIGKILL)

        with self.lock:
            if self.proc is not None:
                self.last_rc = self.proc.poll()
        return {"ok": True, "session": sess, "killed_pgids": sorted(targets)}

    def force_cleanup(self) -> None:
        if self._alive():
            try:
                os.killpg(os.getpgid(self.proc.pid), signal.SIGKILL)
            except Exception:                            # noqa: BLE001
                pass
