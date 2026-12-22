# Retired and superseded tools

Kept for reference. Never run, extend or link them; `CLAUDE.md` names them in one line and points here.

**Retired (owner decision 2026-10-23)**, replaced by rhost (`docs/audits/2026-10-23-rhost-methodology.md`):
- the Frida retail drive: `tools/frida_capture.py`, `tools/frida/`, the remote frida-server, the anchor traces in `traces/`, `scenario-test.py --target retail`,
  `retail_capture.py`; the `scenario.yaml` specs of the `new-game` / `title` scenario directories;
- the live-probe MCP: `tools/openmare_mcp.py`, `tools/probe_daemon.py` (`.mcp.json` removed) and its client `tools/xcheck/`.

**Superseded:**
- the Ghidra exports (`tools/ghidra-*`, `docs/decompiled*/`): the IDA export and `tools/ida/show.py`;
- the browser Trace Studio (`tools/trace_studio.py`, `docs/plans/trace-studio.md`): the native viewer, `tools/trace_studio_native/`;
- the from-scratch front end `openmare.exe` (`sgl.c`, `menu.c`, `view.c` …; `nix develop --command make -C src` → `build/openmare.exe` + `openmare-debug.exe`,
  on Windows `tools/run-openmare.sh`): the product is the standalone, the engine is the generated port (`docs/plans/mass-port.md`).
