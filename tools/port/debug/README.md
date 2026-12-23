# Tools for a scenario that plays differently

Small scripts for finding why a ported run differs from retail; each says at its top what it does. They use this checkout's build and run on the
`bunker` target (a second Linux host, hard-coded in them; `slots.py` and `next.py` also hard-code `/mnt/ephemeral/openmare`).
Order that worked: `rhost.py rngdiff SCEN` (first random number drawn differently) or `first.py` (first frame whose picture / state differs) → `dumps.py` + `ddiff.py` (what in the state) or `shots.py` (which picture) →
`rhost.py verify --port shadow@.. --shadow-from F` (every call around that frame) → `hookbisect` when nothing else names it.

| script | what |
|---|---|
| `first.py` | hashes every N frames, retail beside the port: the first frame that differs, by kind |
| `dumps.py`, `ddiff.py` | state dumps of both at given frames; what differs in one |
| `shots.py` | pictures of both, the first that differs, a crop side by side |
| `one.py` | one run with raw rhost arguments |
| `sym.py` | an address of `rhost.exe` → the port's function |
| `slots.py`, `stalecmp.py` | who writes a stack slot retail reads unset; the stale bytes of every ship collision (quirk #121) |
| `next.py` | what the shadow has not judged on the present C, and the cheapest scenarios that reach it |
