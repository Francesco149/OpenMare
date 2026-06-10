"""cli.py — thin argparse → orchestrator for the trace_studio package.

  capture    drive port(+retail) → aligned scrub videos + a v2 segmented session
  recapture  re-drive an existing session from its own spec.json
  drill      recapture one sub-window of an OVERVIEW dense
  triage     rank a session's labels by divergence (find the worst frames fast)
  serve      local http viewer (scrub videos in lockstep, mark loop)
  apply      turn viewer marks (edits.jsonl) into the session worklist
  feed       render a label's NEAREST port|retail|Δ zoom + push to the llm-feed

The user-facing entry point is the launcher tools/trace_studio.py.
"""
from __future__ import annotations

import argparse
import sys

from .capture import CaptureConfig, run_capture
from .paths import DEFAULT_REMOTE, SESS_ROOT, WEB_DIR


def cmd_capture(args) -> int:
    return run_capture(CaptureConfig(
        spec=args.spec, session=args.session, target=args.target,
        caprange=args.caprange, capstride=args.capstride,
        remote=args.remote, only=args.only, amp=args.amp))


def cmd_recapture(args) -> int:
    """Re-drive an EXISTING session from its OWN spec.json — the tweak→inspect
    loop. Edit the spec (or just fix port code; run-openmare rebuilds), then
    `recapture <session>`, refresh the SPA. `--only port` re-runs just the port
    and reuses the cached retail (the fast port-fixing loop)."""
    import json

    sess_dir = SESS_ROOT / args.session
    own = sess_dir / "spec.json"
    if not own.exists():
        raise SystemExit(f"trace_studio: session {args.session} has no spec.json "
                         f"— `capture` it first")
    mf = sess_dir / "session.json"
    m = json.loads(mf.read_text()) if mf.exists() else {}
    target = args.target or m.get("target", "both")
    print(f"trace_studio: RECAPTURE {args.session} (target={target}, "
          f"only={args.only}) from spec.json")
    return run_capture(CaptureConfig(
        spec=str(own), session=args.session, target=target,
        only=args.only, remote=args.remote))


def cmd_drill(args) -> int:
    """DRILL: recapture one sub-window of an OVERVIEW session at DENSE cadence.
    Maps viewer index --at → label window.start + at*stride (model/drill)."""
    import json

    from .model.drill import drill_window
    sess_dir = SESS_ROOT / args.session
    mf = sess_dir / "session.json"
    if not mf.exists():
        raise SystemExit(f"trace_studio: no session {args.session} under {SESS_ROOT}")
    m = json.loads(mf.read_text())
    try:
        start, span, default_child = drill_window(m, args.session, args.at, args.span)
    except ValueError as e:
        raise SystemExit(f"trace_studio: session {args.session} {e}")
    child = args.session_out or default_child
    print(f"trace_studio: DRILL {args.session} @ viewer idx {args.at} "
          f"(stride {int(m.get('stride', 1) or 1)}) → label window "
          f"[{start},{span}] dense → session {child}")
    return run_capture(CaptureConfig(
        spec=str(sess_dir / "spec.json"), session=child,
        target=args.target or m.get("target", "both"),
        caprange=f"{start},{span}", capstride=1, remote=args.remote))


def cmd_triage(args) -> int:
    """TRIAGE: rank a session's labels by divergence (analysis/triage) so the
    worst frames surface without scrubbing the whole ribbon. Default metric is
    gt8 (pixels >8/ch — the structural-divergence count that sees through the
    565 noise floor); reports the static floor + each label's excess above it,
    and prints `drill --at` commands for the frame-specific outliers."""
    import json

    from .analysis.triage import outliers, rank_labels
    sess_dir = SESS_ROOT / args.session
    mf = sess_dir / "session.json"
    if not mf.exists():
        raise SystemExit(f"trace_studio: no session {args.session} under {SESS_ROOT}")
    m = json.loads(mf.read_text())
    per = m.get("diff", {}).get("per_frame", [])
    if not per:
        raise SystemExit(f"trace_studio: session {args.session} has no diff curve "
                         f"— capture with target=both first")
    rows, floor = rank_labels(per, args.metric)
    if args.json:
        print(json.dumps({"metric": args.metric, "floor": floor, "rows": rows}))
        return 0

    peak = max((r["excess"] for r in rows), default=0) or 1
    shown = rows[: args.top] if args.top else rows
    print(f"trace_studio: TRIAGE {args.session} — {len(rows)} labels by "
          f"{args.metric} (pixels >8/ch == structural divergence)")
    print(f"  static floor: {args.metric}={floor}  (the constant divergence — "
          f"unported widgets + the global 565 noise)\n")
    print(f"  {'rank':>4} {'ord':>4} {'label':>6} {'gt8':>9} {'meanabs':>8} "
          f"{'+floor':>9}  above-floor")
    for i, r in enumerate(shown, 1):
        bar = "█" * int(round(20 * r["excess"] / peak))
        print(f"  {i:>4} {r['ordinal']:>4} {r['label']:>6} {r['gt8']:>9} "
              f"{r['meanabs']:>8.2f} {r['excess']:>+9}  {bar}")
    outs = outliers(rows, floor)
    if outs:
        print(f"\n  {len(outs)} label(s) rise >5% above the floor — drill them:")
        for r in outs[: args.top or 8]:
            print(f"    trace_studio.py drill {args.session} --at {r['ordinal']}"
                  f"   # label {r['label']}, {args.metric} +{r['excess']}")
    else:
        print("\n  no frame-specific outliers — divergence is uniform across the "
              "window\n  (a static port render); the floor itself is the gap to close.")
    return 0


def cmd_serve(args) -> int:
    from .server.app import serve
    sess_dir = SESS_ROOT / args.session if args.session else None
    if sess_dir and not sess_dir.exists():
        raise SystemExit(f"trace_studio: no session {args.session} under {SESS_ROOT}")
    serve(SESS_ROOT, WEB_DIR, host=args.host, port=args.port,
          default_session=args.session, remote=args.remote)
    return 0


def cmd_apply(args) -> int:
    from .edits.apply import apply
    sess_dir = SESS_ROOT / args.session
    if not sess_dir.exists():
        raise SystemExit(f"trace_studio: no session {args.session}")
    res = apply(sess_dir, dry_run=args.dry_run)
    print(f"trace_studio: {res}")
    return 0


def cmd_feed(args) -> int:
    """FEED: render a NEAREST port|retail|Δ zoom for a captured label (+ optional
    box) and push it to the llm-feed (analysis/feed) so the user can make the
    parity call on their phone. The zoom always lands on disk; the push is
    best-effort (feed down → reported, not fatal). Box renders honour the
    zoom-3to1 rule (≥3× NEAREST)."""
    from .analysis.feed import push_zoom
    sess_dir = SESS_ROOT / args.session
    if not (sess_dir / "session.json").is_file():
        raise SystemExit(f"trace_studio: no session {args.session} under {SESS_ROOT}")
    box = None
    if args.box:
        try:
            box = [int(v) for v in args.box.split(",")]
            if len(box) != 4:
                raise ValueError
        except ValueError:
            raise SystemExit("trace_studio: --box wants X0,Y0,X1,Y1 (native px)")
    res = push_zoom(sess_dir, args.label, box=box, factor=args.factor,
                    note=args.note, title=args.title, diff=not args.no_diff)
    if not res.get("ok"):
        raise SystemExit(f"trace_studio: {res.get('error')}")
    where = f"box {args.box}" if box else "full frame"
    dpart = "" if res.get("ndiff") is None else f", Δ {res['ndiff']} px"
    print(f"trace_studio: FEED {args.session} label {res['label']} {where} → "
          f"{res['rel']} ({res['width']}x{res['height']}, x{res['factor']}{dpart})")
    if res.get("pushed"):
        print(f"  pushed to llm-feed → {res['feed_url']}")
    else:
        print(f"  NOT pushed ({res.get('feed_error', 'feed unavailable')}); "
              f"zoom is on disk at {res['path']}")
    return 0


def build_parser() -> argparse.ArgumentParser:
    ap = argparse.ArgumentParser(
        prog="trace_studio",
        description="Run port + retail side by side; scrub, diff, mark, recapture.",
        formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    c = sub.add_parser("capture", help="drive port+retail → aligned scrub videos")
    c.add_argument("spec", help="spec.json path OR a tests/studio/<name> spec name")
    c.add_argument("--session", help="session name (default: <spec>-<ts>)")
    c.add_argument("--target", choices=("both", "openmare"), default="both")
    c.add_argument("--caprange", help="START,COUNT window override (labels)")
    c.add_argument("--capstride", type=int, default=None, metavar="N",
                   help="stride override (1 = dense)")
    c.add_argument("--only", choices=("both", "port", "retail"), default="both",
                   help="'port' re-runs only the port and REUSES the cached "
                        "retail capture (the fast port-fixing loop)")
    c.add_argument("--amp", type=float, default=None,
                   help="white-diff amplification (default: spec.amp)")
    c.add_argument("--remote", default=DEFAULT_REMOTE)
    c.set_defaults(func=cmd_capture)

    r = sub.add_parser("recapture",
                       help="re-drive an existing session from its spec.json")
    r.add_argument("session")
    r.add_argument("--only", choices=("both", "port", "retail"), default="both",
                   help="'port' re-runs only the port + reuses cached retail")
    r.add_argument("--target", choices=("both", "openmare"))
    r.add_argument("--remote", default=DEFAULT_REMOTE)
    r.set_defaults(func=cmd_recapture)

    d = sub.add_parser("drill", help="recapture one OVERVIEW sub-window dense")
    d.add_argument("session", help="the OVERVIEW session to drill into")
    d.add_argument("--at", type=int, required=True, metavar="IDX",
                   help="viewer index in the overview "
                        "(→ label window.start + IDX*stride)")
    d.add_argument("--span", type=int, default=24, metavar="N",
                   help="dense frames from there (default 24; engine slots cap)")
    d.add_argument("--session-out", help="child session name")
    d.add_argument("--target", choices=("both", "openmare"))
    d.add_argument("--remote", default=DEFAULT_REMOTE)
    d.set_defaults(func=cmd_drill)

    t = sub.add_parser("triage", help="rank a session's labels by divergence")
    t.add_argument("session")
    t.add_argument("--metric", choices=("gt8", "meanabs", "differ"), default="gt8",
                   help="divergence metric to rank by (default gt8: pixels >8/ch)")
    t.add_argument("--top", type=int, default=None, metavar="N",
                   help="show only the top N labels (default: all)")
    t.add_argument("--json", action="store_true",
                   help="emit machine-readable JSON instead of the table")
    t.set_defaults(func=cmd_triage)

    s = sub.add_parser("serve", help="open the scrubbing viewer")
    s.add_argument("--session", help="session to open by default")
    s.add_argument("--host", default="127.0.0.1")
    # 8778 = openrecet's studio, 8780 = OpenLords2's — the sibling projects
    # run their studios side by side; 8781 is OpenMare's.
    s.add_argument("--port", type=int, default=8781)
    s.add_argument("--remote", default=DEFAULT_REMOTE,
                   help="frida host:port the record panel attaches to")
    s.set_defaults(func=cmd_serve)

    a = sub.add_parser("apply", help="marks (edits.jsonl) → session worklist.md")
    a.add_argument("session")
    a.add_argument("--dry-run", action="store_true")
    a.set_defaults(func=cmd_apply)

    f = sub.add_parser("feed",
                       help="render a label's port|retail|Δ zoom + push to llm-feed")
    f.add_argument("session")
    f.add_argument("--label", type=int, required=True,
                   help="anchor-relative frame label (the frame_<label>.png index)")
    f.add_argument("--box", metavar="X0,Y0,X1,Y1",
                   help="crop rect in native frame px (default: the whole frame)")
    f.add_argument("--factor", type=int, default=None,
                   help="NEAREST upscale (default 6 with a box, floored at 3; "
                        "1 for a full frame)")
    f.add_argument("--no-diff", action="store_true",
                   help="omit the red-tinted Δ panel")
    f.add_argument("--note", default="", help="llm-feed note (default: Δ + zoom)")
    f.add_argument("--title", default="", help="llm-feed title (default: auto)")
    f.set_defaults(func=cmd_feed)
    return ap


def main(argv=None) -> int:
    args = build_parser().parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
