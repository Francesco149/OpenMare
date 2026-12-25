#!/usr/bin/env python3
"""build.py — the project's web page: site/ + the repo's own numbers → build/site (plain HTML, no script, Python's standard library only).

  python3 tools/site/build.py [--media DIR] [--out DIR] [--next]     DIR = a checkout of the branch `site-media` (pictures and films of the game; the pages leave them out without it)
  python3 tools/site/build.py --publish-media DIR           replace the branch `site-media` by DIR: one commit without history, pushed by force

Numbers come from docs/port-ledger.json, kb/modules.tsv and tests/scenarios/, quirks from docs/findings/engine-quirks.md: nothing on the pages is counted by hand.
.github/workflows/pages.yml builds and publishes after every push to master.  Texts: site/pages/*.html with {{name}} for a value, site/*.tsv for tables, site/quirks.html for the
stories, site/media.json for captions.
The mod loader's pages: the version from loader/core/om.h, its date and "what is new" from loader/CHANGELOG.md, the mods and their settings from mods/*/mod.toml, the hand-written
words about a mod from site/mods/<mod>.html.  The version, the changelog and the mod.toml files are those of the newest tag loader-v* (what can be downloaded;
CI needs the tags), without one or with --next those of the checkout."""
import argparse
import csv
import datetime
import html
import json
import os
import re
import shutil
import subprocess
import sys
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SITE = ROOT / "site"
GH = "https://github.com/Francesco149/OpenMare"

# the release asset has a fixed name (.github/workflows/loader.yml), so this link always gives the newest release
DOWNLOAD = GH + "/releases/latest/download/openmare-mod-loader.zip"
LATEST = GH + "/releases/latest"
LOADER_PAGES = [("modern", "Mod loader"), ("mods", "The mods"), ("deck", "Steam Deck"), ("help", "Questions")]
ENGINE_PAGES = [("index", "Status"), ("play", "Recordings"), ("hidden", "Hidden things"), ("quirks", "Quirks"), ("method", "Method"), ("games", "Test games"), ("code", "Engine map")]
PAGES = LOADER_PAGES + ENGINE_PAGES
DESC = {
    "modern": "The OpenMare mod loader: play your own GOG or Steam copy of Patrician III on a modern PC or Steam Deck. Free, open source.",
    "mods": "The mods that come with the OpenMare mod loader for Patrician III: what each does, its keys and its settings.",
    "deck": "Patrician III on the Steam Deck and with gamepads, with the OpenMare mod loader: install, buttons, speed, power.",
    "help": "Questions about the OpenMare mod loader for Patrician III, and what is new in each version.",
}
MOD_ORDER = ["time", "camera", "gamepad", "autosave", "overview", "routes", "letters", "statistics", "fixes"]
E = html.escape


def tsv(p):
    with open(p, encoding="utf-8") as f:
        return list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))


def initial(word):
    return f'<span class="i">{E(word[0])}</span>{E(word[1:])}'


def md(s):
    """the little markdown that titles and one-liners use"""
    s = E(s, quote=False)
    s = re.sub(r"`([^`]+)`", r"<code>\1</code>", s)
    s = re.sub(r"\*\*(.+?)\*\*", r"<b>\1</b>", s)
    s = re.sub(r"(?<![\w*])\*([^*]+)\*(?![\w*])", r"<i>\1</i>", s)
    return re.sub(r"\[([^\]]+)\]\(([^)]+)\)", r"\1", s)


# ---- numbers ----
def ledger():
    d = json.loads((ROOT / "docs" / "port-ledger.json").read_text())
    rows = [dict(zip(d["columns"], r)) for r in d["functions"]]
    for r in rows:
        r["va"] = int(r["va"], 16)
    return rows, d["other"]


def count(rows, pred):
    s = [r for r in rows if pred(r)]
    return len(s), sum(r["size"] for r in s)


PRED = {
    "all": lambda r: True,
    "translated": lambda r: r["state"] in ("emitted", "manual"),
    "reached": lambda r: str(r["reached"]) not in ("", "0"),
    "clean": lambda r: r["shadow"] == "clean",
    "diverged": lambda r: r["shadow"] == "diverged",
    "never": lambda r: r["shadow"] == "never",
    "replace": lambda r: r["replace"] == "clean",
    "emu": lambda r: r["emu"] == "pass",
    "emu_bad": lambda r: r["emu"] == "mismatch",
    "emu_no": lambda r: r["emu"] == "unsupported",
    "named": lambda r: "n" in r["doc"],
}


def games():
    text = {r["name"]: r for r in tsv(SITE / "games.tsv")} if (SITE / "games.tsv").exists() else {}
    out = []
    for p in sorted((ROOT / "tests" / "scenarios").glob("*/trace.jsonl")):
        last = n = 0
        for line in open(p, encoding="utf-8"):
            m = re.match(r'\{"frame":\s*(\d+)', line)
            if m:
                last, n = max(last, int(m[1])), n + 1
        t = text.get(p.parent.name, {})
        out.append({"name": p.parent.name, "frames": last, "inputs": n, "group": t.get("group", "Others"), "what": t.get("what", "")})
    return out


def quirks():
    """[{n, title, class, status, play}] from the numbered entries of engine-quirks.md"""
    t = (ROOT / "docs" / "findings" / "engine-quirks.md").read_text(encoding="utf-8")
    out = []
    for m in re.finditer(r"^## (\d+)\. (.+?)\n(.*?)(?=^## |\Z)", t, re.M | re.S):
        line = next((x for x in m[3].splitlines() if x.startswith("**Class:**")), "")
        f = dict((k.lower(), v.strip(" ·")) for k, v in re.findall(r"\*\*(Class|Status|In play):\*\*\s*(.*?)(?=\s*·?\s*\*\*(?:Class|Status|In play):|$)", line))
        out.append({"n": int(m[1]), "title": m[2].strip(), "class": f.get("class", "?"), "status": f.get("status", "?"), "play": f.get("in play", "")})
    return out


# ---- pieces ----
def n(x):
    return f"{x:,}"


def pct(a, b):
    v = 100 * a / b if b else 0
    return "100" if a == b else f"{min(v, 99.9):.1f}"


def chart():
    """bytes of the engine that exist in C, by day; the slow line is hand-written, the jump is the generator"""
    rows = tsv(SITE / "progress.tsv")
    d0, d1 = (datetime.date.fromisoformat(rows[i]["date"]) for i in (0, -1))
    W, H, L, B, T = 620, 170, 34, 18, 10
    x = lambda d: L + (W - L - 12) * (datetime.date.fromisoformat(d) - d0).days / (d1 - d0).days
    y = lambda v: T + (H - T - B) * (1 - v / 100)
    o = [f'<svg class="chart" viewBox="0 0 {W} {H}" role="img" aria-label="Share of the engine that exists as C, by day">']
    for v in (0, 25, 50, 75, 100):
        o.append(f'<path d="M{L} {y(v):.1f}H{W - 12}" stroke="#d8c79a" stroke-width="1"/><text x="{L - 4}" y="{y(v) + 3:.1f}" text-anchor="end" font-size="9" fill="#6e5a3a">{v} %</text>')
    m = d0.replace(day=1)
    while m <= d1:
        if m >= d0:
            o.append(f'<path d="M{x(m.isoformat()):.1f} {T}V{H - B}" stroke="#e6d9b2"/><text x="{x(m.isoformat()) + 2:.1f}" y="{H - 6}" font-size="9" fill="#6e5a3a">{m:%b}</text>')
        m = (m.replace(day=28) + datetime.timedelta(days=7)).replace(day=1)
    for key, col, w in (("generated", "#8a1c10", 2), ("checked", "#5f7f2c", 2), ("hand", "#8c6a34", 2)):
        pts = [(x(r["date"]), y(float(r[key]))) for r in rows if key == "hand" or r["date"] >= "2026-12-21"]
        o.append(f'<polyline fill="none" stroke="{col}" stroke-width="{w}" points="' + " ".join(f"{a:.1f},{b:.1f}" for a, b in pts) + '"/>')
    o.append(f'<text x="{W - 74}" y="{y(100) + 13:.0f}" text-anchor="end" font-size="10" fill="#8a1c10">generated C</text>'
             f'<text x="{W - 74}" y="{y(74):.0f}" text-anchor="end" font-size="10" fill="#5f7f2c">compared with the original, equal</text>'
             f'<text x="{L + 150}" y="{y(14):.0f}" font-size="10" fill="#6e5a3a">written by hand</text></svg>')
    return "".join(o)


def bar(a, b, c=None):
    """a of c in dark, b of c in light behind it"""
    c = c or 1
    pa, pb = round(100 * a / c), round(100 * b / c)
    return f'<span class="bar" title="{pa} % equal beside the original"><i style="width:{pa}%"></i><i class="b" style="width:{max(pb - pa, 0)}%"></i></span>'


def modules_table(rows):
    out = ['<table class="d"><tr><th>address</th><th>module</th><th class="n">KB</th><th class="n">functions</th><th class="n">in C</th><th class="n">played</th><th class="n">equal beside<br>the original</th>'
           '<th class="n">equal in the<br>emulator</th><th class="n">differ</th><th>equal / played</th></tr>']
    for m in tsv(ROOT / "kb" / "modules.tsv"):
        lo, hi = int(m["va_start"], 16), int(m["va_end"], 16)
        r = [q for q in rows if lo <= q["va"] < hi]
        if not r:
            continue
        c = {k: count(r, PRED[k]) for k in PRED}
        out.append(f'<tr><td class="va">{lo:06x}</td><td title="{E(m["doc"])}"><b>{E(m["module"])}</b> <span class="dim">{E(m["title"])}</span></td><td class="n">{c["all"][1] / 1000:.0f}</td><td class="n">{c["all"][0]}</td>'
                   f'<td class="n">{c["translated"][0]}</td><td class="n">{c["reached"][0]}</td><td class="n">{c["clean"][0]}</td><td class="n">{c["emu"][0]}</td><td class="n">{c["diverged"][0] + c["emu_bad"][0] or "-"}</td>'
                   f'<td>{bar(c["clean"][1], c["reached"][1], c["all"][1])}</td></tr>')
    return "\n".join(out) + "</table>"


def games_table(gs):
    out = ['<table class="d"><tr><th>game</th><th>what happens</th><th class="n">inputs</th><th class="n">length</th></tr>']
    groups = {}
    for g in gs:
        groups.setdefault(g["group"], []).append(g)
    for name in sorted(groups, key=lambda k: (k == "Others", k)):
        r = groups[name]
        out.append(f'<tr class="grp"><td colspan="2">{E(name)} ({len(r)})</td><td class="n">{n(sum(g["inputs"] for g in r))}</td><td class="n">{clock(sum(g["frames"] for g in r))}</td></tr>')
        for g in r:
            out.append(f'<tr><td class="nw"><a href="{GH}/tree/master/tests/scenarios/{g["name"]}">{E(g["name"])}</a></td><td>{E(g["what"])}</td><td class="n">{n(g["inputs"])}</td><td class="n">{clock(g["frames"])}</td></tr>')
    return "\n".join(out) + "</table>"


def clock(frames):
    s = frames // 50
    return f"{s // 3600}:{s // 60 % 60:02d}:{s % 60:02d}"


CLASS = {"bug": ("Bugs", "mistakes of the original; the port repeats them"), "oddity": ("Oddities", "works, but strangely"),
         "fact": ("Facts", "how something is built"), "tool": ("Around the engine", "the GOG wrapper, our tools and older work")}


def quirk_table(qs):
    out = ['<table class="d"><tr><th class="n">#</th><th>quirk</th><th>what a player can notice</th></tr>']
    for k, (title, sub) in CLASS.items():
        r = [q for q in qs if q["class"].split()[0] == k]
        if not r:
            continue
        out.append(f'<tr class="grp"><td colspan="3">{title} ({len(r)}): {sub}</td></tr>')
        for q in r:
            a = f'{GH}/blob/master/docs/findings/engine-quirks.md#{anchor(q)}'
            flag = "" if q["status"].startswith("confirmed") or q["status"].startswith("amended") else f' <span class="dim">[{md(q["status"].split("(")[0].strip())}]</span>'
            play = "" if q["play"].lower().startswith(("nothing", "no ")) and len(q["play"]) < 40 else md(q["play"])
            out.append(f'<tr><td class="n">{q["n"]}</td><td><a href="{a}">{md(q["title"])}</a>{flag}</td><td>{play}</td></tr>')
    return "\n".join(out) + "</table>"


TAG = None          # the release the loader's pages describe; None: the checkout


def release_tag():
    r = subprocess.run(["git", "-C", str(ROOT), "tag", "-l", "loader-v*", "--sort=-version:refname"], capture_output=True, text=True, check=True)
    return next(iter(r.stdout.split()), None)


def released(path):
    """a file of the loader or its mods as the newest release has it"""
    if not TAG:
        return (ROOT / path).read_text(encoding="utf-8")
    return subprocess.run(["git", "-C", str(ROOT), "show", f"{TAG}:{path}"], capture_output=True, encoding="utf-8", check=True).stdout


def changelog():
    """[(version, date or "", text)] from loader/CHANGELOG.md; a heading is `## 0.1.0 (25 December 2026)`, anything else in the brackets means no date"""
    t = released("loader/CHANGELOG.md")
    out = []
    for m in re.finditer(r"^## +v?([\d.]+\S*)[^\S\n]*(?:\(([^)\n]*)\))?.*?\n(.*?)(?=^## |\Z)", t, re.M | re.S):
        date = (m[2] or "").strip()
        out.append((m[1], date if re.fullmatch(r"\d{1,2} [A-Z][a-z]+ \d{4}|\d{4}-\d\d-\d\d", date) else "", m[3].strip()))
    return out


def notes(text):
    """the body of one version: paragraphs, **headings** on a line of their own, lists.  A paragraph that only points at these pages is for the release's own text."""
    out, items = [], []
    flush = lambda: (out.append("<ul>" + "".join(f"<li>{x}</li>" for x in items) + "</ul>"), items.clear()) if items else None
    for line in text.splitlines():
        line = line.strip()
        if line.startswith("- "):
            items.append(md(line[2:]))
            continue
        flush()
        if not line or "francesco149.github.io/OpenMare" in line:
            continue
        head = re.fullmatch(r"\*\*([^*]+)\*\*", line)
        out.append(f"<h4>{md(head[1])}</h4>" if head else f"<p>{md(line)}</p>")
    flush()
    return "\n".join(out)


def loader_values():
    ver = re.search(r'^#define OM_VERSION "([^"]+)"', released("loader/core/om.h"), re.M)[1]
    log = changelog()
    date = next((d for x, d, _ in log if x == ver), "")
    when = f"version {E(ver)}" + (f", {E(date)}" if date else "")
    button = f'<a class="dl" href="{DOWNLOAD}">Download the mod loader {E(ver)}</a>'
    whole = "".join(f'<h3 id="v{slug(x)}">Version {E(x)}' + (f' <span class="dim">({E(d)})</span>' if d else "") + f"</h3>{notes(t)}" for x, d, t in log)
    newest = f'<b>Version {E(log[0][0])}</b><br>' + (f"{E(log[0][1])}<br>" if log[0][1] else "") + f'<a href="help.html#new">What is new</a>'
    return {"version": E(ver), "released": when, "button": button, "latest": LATEST, "changelog": whole, "newest": newest,
            "download": f'<div class="get">{button}<div>{when} &middot; zip &middot; <a href="{LATEST}">release notes and checksum</a></div></div>',
            "loader_figures": '<table class="kv">' + "".join(f"<tr><td>{a}</td><td>{b}</td></tr>" for a, b in (
                ("version", E(ver)), *([("released", E(date))] if date else []), ("mods", len(mod_list())), ("switches for<br>mistakes", len(mod_list()["fixes"]["config"])))) + "</table>"}


def mod_list():
    """{folder: its mod.toml}, in the order of MOD_ORDER, new ones at the end"""
    if TAG:
        r = subprocess.run(["git", "-C", str(ROOT), "ls-tree", "-r", "--name-only", TAG, "mods"], capture_output=True, text=True, check=True).stdout.split()
    else:
        r = [p.relative_to(ROOT).as_posix() for p in (ROOT / "mods").glob("*/mod.toml")]
    dirs = sorted((p.split("/")[1] for p in r if re.fullmatch(r"mods/[^/]+/mod\.toml", p)), key=lambda k: (MOD_ORDER.index(k) if k in MOD_ORDER else len(MOD_ORDER), k))
    return {k: tomllib.loads(released(f"mods/{k}/mod.toml")) for k in dirs}


def default(s):
    """the value a setting has when nobody has touched it, as the game's options show it"""
    d = s["default"]
    if s["type"] == "bool":
        return "on" if d else "off"
    if "labels" in s:
        others = ", ".join(E(x) for x, val in zip(s["labels"], s["values"]) if val != d)
        return f'<b>{E(s["labels"][s["values"].index(d)])}</b><br><span class="dim">or {others}</span>'
    unit = E(s.get("unit", ""))
    return f"<b>{d}{unit}</b>" + (f'<br><span class="dim">{s["min"]} to {s["max"]}{unit}</span>' if "min" in s else "")


def mods_page():
    """every mod of mods/: the mod's own name and description, our words and pictures from site/mods/, its settings"""
    mods = mod_list()
    out = ["<p>" + " &middot; ".join(f'<a href="#{k}">{E(t["mod"]["name"])}</a>' for k, t in mods.items()) + "</p>"]
    for k, t in mods.items():
        words = SITE / "mods" / f"{k}.html"
        out.append(f'<h2 id="{k}">{E(t["mod"]["name"])}</h2>\n<p><b>{md(t["mod"]["description"])}</b></p>')
        out.append(words.read_text(encoding="utf-8") if words.exists() else "")
        if k != "fixes" and t.get("config"):     # the fixes have their own two lists, in site/mods/fixes.html
            out.append('<table class="d set"><tr><th style="width:27%">setting</th><th>what it does</th><th style="width:22%">as it comes</th></tr>' +
                       "".join(f'<tr><td><b>{E(s["label"])}</b></td><td>{md(s.get("description", ""))}</td><td>{default(s)}</td></tr>' for s in t["config"].values()) + "</table>")
    return "\n".join(out)


def fix_lists(qs):
    """the switches of mods/fixes, in the words of the mod itself"""
    cfg = tomllib.loads(released("mods/fixes/mod.toml"))["config"]
    by = {q["n"]: q for q in qs}
    on, off = [], []
    for s in cfg.values():
        num = int(re.search(r"#(\d+)$", s["description"])[1])
        text = re.sub(r"\s*(Changes no rule\.|Differs from the original\.)?\s*#\d+$", "", s["description"])
        link = f'<a href="{GH}/blob/master/docs/findings/engine-quirks.md#{anchor(by[num])}">#{num}</a>' if num in by else f"#{num}"
        (on if s["default"] else off).append((E(s["label"]), E(text), link))
    table = lambda r: '<table class="d">' + "".join(f'<tr><td style="width:30%"><b>{a}</b></td><td>{b}</td><td class="n">{c}</td></tr>' for a, b, c in r) + "</table>"
    short = "<ul>" + "".join(f"<li><b>{a}</b> ({c}): {b}</li>" for a, b, c in off) + "</ul>"
    crashes, freezes = (sum(x["label"].startswith(w) for x in cfg.values()) for w in ("No crash", "No freeze"))
    return {"nfix": str(len(on) + len(off)), "nfix_on": str(len(on)), "nfix_off": str(len(off)), "fixes_on": table(on), "fixes_off": short, "ncrash": str(crashes), "nfreeze": str(freezes)}


def shot(m):
    """a picture of its own line or cell; `large` names a bigger one it links to"""
    f = m["file"]
    return (f'<div class="fig shot" style="max-width:{m["width"]}px"><a href="media/{E(m.get("large", f))}"><img src="media/{E(f)}" alt="{E(re.sub("[*`]", "", m["caption"]))}" loading="lazy"></a>'
            f'{md(m["caption"])}</div>')


def anchor(q):
    s = f'{q["n"]}. {q["title"]}'.lower()
    return re.sub(r"[^\w\- ]", "", s).replace(" ", "-")


def figure(m, size, thumb=False):
    cap = f'{md(m["caption"])} <span class="dim">({E(m["scenario"])}{", " + E(m["speed"]) if m.get("speed") else ""})</span>'
    if m["file"].endswith(".mp4"):
        return f'<div class="fig"><video controls preload="none" playsinline loop muted poster="media/{E(m["poster"])}" width="{size[0]}" height="{size[1]}"><source src="media/{E(m["file"])}" type="video/mp4"></video>{cap}</div>'
    src = m.get("thumb", m["file"]) if thumb else m["file"]
    return f'<div class="fig"><a href="media/{E(m["file"])}"><img src="media/{E(src)}" width="{size[0]}" height="{size[1]}" alt="{E(re.sub("[*`]", "", m["caption"]))}" loading="lazy"></a>{cap}</div>'


def plate(m, width=None):
    """a picture beside the text"""
    w = int(width or m.get("width", 300))
    f = m["file"]
    if f.endswith(".mp4"):
        return f'<div class="plate" style="width:{w}px">{figure(m, (960, 768))}</div>'
    return f'<div class="plate" style="width:{w}px"><div class="fig"><a href="media/{E(f)}"><img src="media/{E(f)}" alt="{E(re.sub("[*`]", "", m["caption"]))}" loading="lazy"></a>{md(m["caption"])}</div></div>'


def gallery(items, cols, size, thumb=False):
    if not items:
        return '<p class="dim">(the pictures are not part of this build)</p>'
    out = [f'<table class="gal{" s" if cols > 2 else ""}">']
    for i in range(0, len(items), cols):
        out.append("<tr>" + "".join(f"<td>{figure(m, size, thumb)}</td>" for m in items[i:i + cols]) + "<td></td>" * (cols - len(items[i:i + cols])) + "</tr>")
    return "\n".join(out) + "</table>"


def stories(name):
    """site/<name>.md → (the entries as boxes, a list of links).  An entry: `## Title`, then `key: value` lines (tag, quirk, pic, src), an empty line, paragraphs in the small markdown of md()"""
    p = SITE / f"{name}.md"
    if not p.exists():
        return "", ""
    out, idx, group = [], [], None
    for m in re.finditer(r"^(#{1,2}) (.+?)\n(.*?)(?=^#{1,2} |\Z)", p.read_text(encoding="utf-8"), re.M | re.S):
        if len(m[1]) == 1:
            group = m[2].strip()
            out.append(f'<h2 id="{slug(group)}">{E(group)}</h2>')
            out += [f"<p>{md(x)}</p>" for x in m[3].strip().split("\n\n") if x]
            idx.append(f'<b>{E(group)}</b><br>')
            continue
        head, _, text = m[3].strip().partition("\n\n")
        f = dict(x.split(": ", 1) for x in head.splitlines())
        a = slug(m[2])
        idx.append(f'<a href="#{a}">{md(m[2])}</a><br>')
        no = f'<span class="no"><a href="{GH}/blob/master/docs/findings/engine-quirks.md">#{f["quirk"]}</a></span>' if "quirk" in f else ""
        tag = f'<span class="no">{E(f["tag"])}</span>' if "tag" in f else ""
        pic = "".join(f'{{{{plate:{x.strip()}}}}}' for x in f.get("pic", "").split(",") if x.strip())
        src = f'<p class="src">{md(f["src"])}</p>' if "src" in f else ""
        out.append(f'<div class="q" id="{a}"><h3>{no or tag}{md(m[2])}</h3><div>{pic}' + "".join(f"<p>{md(x)}</p>" for x in text.strip().split("\n\n")) + f'{src}<br style="clear:both;line-height:0"></div></div>')
    return "\n".join(out), '<div class="small">' + "\n".join(idx) + "</div>"


def slug(s):
    return re.sub(r"[^a-z0-9]+", "-", re.sub(r"[`*]", "", s).lower()).strip("-")


def page(key, title, body, v, media):
    links = lambda pages: "\n".join(f'<a href="{k}.html"{" class=here" if k == key else ""}>{initial(t)}</a>' for k, t in pages)
    body = re.sub(r"<h2([^>]*)>([^<])([^<]*)</h2>", lambda m: f'<h2{m[1]}><span class="i">{m[2]}</span>{m[3]}</h2>', body)
    main, _, side = body.partition("<!--side-->")
    ban = ' style="background-image:url(media/banner.jpg)"' if media and (media / "banner.jpg").exists() else ""
    loader = key in dict(LOADER_PAGES)
    sub = "Patrician III: Rise of the Hanse (Ascaron, 2003)<br>" + ("your own copy, on a modern PC" if loader else "running on a new engine, checked against the old one")
    badge = "NO GAME FILE<br>CHANGED" if loader else "ORIGINAL CODE<br>0 BYTES RUN"
    desc = DESC.get(key, "A new engine for Patrician III (2003), translated to C from the machine code and compared with the original function by function.")
    head = f"{E(title)} - OpenMare, " + ("mod loader for Patrician III" if loader else "the Patrician III engine in C")
    figures = f'<div class="box"><h4>The loader</h4><div class="small">{v["loader_figures"]}</div></div>' if loader else f'<div class="box"><h4>In figures</h4><div class="small">{v["figures"]}</div></div>'
    others = '<div class="box others"><h4>Our other mod loaders</h4><div class="small">' + "<br>".join(f'<a href="https://francesco149.github.io/{r}-mod-loader/">{t}</a>' for r, t in (
        ("recettear", "Recettear"), ("sotes", "Fortune Summoners"), ("chantelise", "Chantelise"))) + "</div></div>" if loader else ""
    card = f'<meta property="og:image" content="https://francesco149.github.io/OpenMare/media/card.jpg">' if media and (media / "card.jpg").exists() else ""
    return f"""<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>{head}</title><meta name="description" content="{desc}">
<meta property="og:title" content="OpenMare: {E(title)}"><meta property="og:description" content="{desc}">{card}
<link rel="stylesheet" href="style.css"><link rel="icon" href="icon.png"></head><body>
<div id="page"><div id="banner"{ban}><div class="t"><span class="i">O</span>penMare</div><div class="s">{sub}</div></div>
<table id="cols"><tr><td class="nav"><div class="box menu"><h4>Mod loader</h4><div>{links(LOADER_PAGES)}</div></div>
<div class="box menu"><h4>New engine</h4><div>{links(ENGINE_PAGES)}</div></div>
<div class="box"><h4>Elsewhere</h4><div class="small"><a href="{GH}">Source code</a><br><a href="{GH}/blob/master/README.md">Read me</a><br><a href="{GH}/blob/master/docs/STATUS.md">Raw status</a><br><a href="{GH}/blob/master/docs/findings/INDEX.md">Findings</a><br><a href="{GH}/blob/master/docs/reference/game-guide.md">Game guide</a><br><a href="{GH}/blob/master/docs/PROGRESS.md">Work log</a><br><a href="https://p3modding.github.io/">P3Modding wiki</a><br><a href="https://www.gog.com/en/game/patrician_3">Buy the game (GOG)</a></div></div>
{figures}
{others}<div class="b88"><span style="background:#8a1c10;color:#f5cf62">{badge}</span><span style="background:#1d3a5f;color:#fff">BEST VIEWED IN<br>1280 x 1024</span><span style="background:#2f4a1a;color:#e8f2c8">MIT<br>LICENSE</span><span style="background:#efe5cb;color:#1f140a">BRING YOUR<br>OWN COPY</span></div></td>
<td class="main">{main}</td>{'<td class="side">' + side + "</td>" if side.strip() else ""}</tr></table>
<div id="foot">Built {v["built"]} from commit <a href="{GH}/commit/{v["commit"]}">{v["commit"]}</a>. OpenMare is free software (MIT) by volunteers and contains nothing of the game. Pictures show the game itself: Patrician III is the property of its
owners, who have nothing to do with this project.</div></div></body></html>
"""


def build(out, media):
    rows, other = ledger()
    c = {k: count(rows, PRED[k]) for k in PRED}
    fns, size = c["all"]
    gs = games()
    qs = quirks()
    git = lambda *a: subprocess.run(["git", "-C", str(ROOT), *a], capture_output=True, text=True).stdout.strip()
    v = {"built": datetime.date.today().isoformat(), "commit": git("rev-parse", "--short", "HEAD") or "?", "fns": n(fns), "kb": n(round(size / 1000)), "bytes": n(size),
         "games": str(len(gs)), "hours": f"{sum(g['frames'] for g in gs) / 180000:.1f}", "inputs": n(sum(g["inputs"] for g in gs)), "frames": n(sum(g["frames"] for g in gs)),
         "quirks": str(len(qs)), "bugs": str(sum(q["class"].startswith("bug") for q in qs)), "chart": chart(), "modules": modules_table(rows), "games_table": games_table(gs), "quirk_table": quirk_table(qs),
         "gh": GH, "nmodules": str(len(tsv(ROOT / "kb" / "modules.tsv")))}
    for k, (a, b) in c.items():
        v[k], v[k + "_pct"], v[k + "_kb"] = n(a), pct(b, size), n(round(b / 1000))
    v["emu_tried"] = n(c["emu"][0] + c["emu_bad"][0] + c["emu_no"][0])
    v["figures"] = '<table class="kv">' + "".join(f"<tr><td>{a}</td><td>{b}</td></tr>" for a, b in (
        ("engine functions", v["fns"]), ("translated", v["translated"]), ("machine code", v["kb"] + " KB"), ("equal beside<br>the original", v["clean"]), ("different", v["diverged"]), ("test games", v["games"]),
        ("game time", v["hours"] + " h"), ("known quirks", v["quirks"]))) + "</table>"
    v.update(loader_values())
    v.update(fix_lists(qs))
    v["mods"], v["nmods"] = mods_page(), str(len(mod_list()))
    dll = {"sgl": "ddraw_Dll.dll (renderer)", "archiver": "Archiver.dll", "aim": "AIM.dll (images)", "vto": "Vto.dll (video)"}
    v["dlls"] = "".join(f'<tr><td>{name}</td><td class="n">{n(other[k][0])}</td><td class="n">{other[k][1] / 1000:.0f}</td><td class="n">{n(other[k][2])}</td><td class="n">{n(other[k][4])}</td><td class="n">{n(other[k][5])}</td></tr>' for k, name in dll.items() if k in other)
    v["news"] = '<ul class="log">' + "".join(f'<li><b>{r["date"]}</b>{md(r["text"])}</li>' for r in tsv(SITE / "news.tsv")) + "</ul>"
    for k in ("quirks", "hidden"):
        v[k + "_stories"], v[k + "_index"] = stories(k)
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    items = []
    if media:
        shutil.copytree(media, out / "media", ignore=shutil.ignore_patterns(".git", "sheet-*"))
        items = [m for m in json.loads((SITE / "media.json").read_text()) if (media / m["file"]).exists()]
    clips, stills = ([m for m in items if m["file"].endswith(".mp4")], [m for m in items if not m["file"].endswith(".mp4") and m.get("kind") != "plate"])
    by = {m["file"]: m for m in items}
    v["clips"], v["stills"] = gallery(clips, 2, (960, 768)), gallery(stills, 4, (320, 256), True)
    v["front_clip"] = figure(clips[0], (960, 768)) if clips else ""
    v["front_stills"] = gallery([m for m in stills if m.get("front")][:3], 3, (320, 256), True) if stills else ""
    for f in ("style.css", "wood.png", "paper.png", "icon.png"):
        if (SITE / f).exists():
            shutil.copy(SITE / f, out / f)
    for key, title in PAGES:
        body = (SITE / "pages" / f"{key}.html").read_text(encoding="utf-8")
        body = re.sub(r"\{\{still:([^}]+)\}\}", lambda m: figure(by[m[1]], (320, 256), True) if m[1] in by else "", body)
        for _ in range(3):                      # a value may name another one
            body = re.sub(r"\{\{(\w+)\}\}", lambda m: v[m[1]], body)
        body = re.sub(r"\{\{shot:([^}]+)\}\}", lambda m: shot(by[m[1]]) if m[1] in by else "", body)
        body = re.sub(r"\{\{plate:([^}|]+)(?:\|(\d+))?\}\}", lambda m: plate(by[m[1]], m[2]) if m[1] in by else "", body)
        (out / f"{key}.html").write_text(page(key, title, body, v, media), encoding="utf-8")
    left = [p.name for p in out.glob("*.html") if "{{" in p.read_text(encoding="utf-8")]
    if left:
        sys.exit(f"unfilled values in {left}")
    print(f"{out}: {len(PAGES)} pages, {len(clips)} films, {len(stills)} pictures, {len(qs)} quirks, {len(gs)} games")


def publish_media(d):
    """one commit without parent on `site-media`, so replaced films leave no history"""
    d = Path(d).resolve()
    env = dict(os.environ, GIT_DIR=str(ROOT / ".git"), GIT_WORK_TREE=str(d), GIT_INDEX_FILE=str(ROOT / ".git" / "index.site-media"))
    big = [p for p in d.rglob("*") if p.is_file() and p.stat().st_size > 6_000_000]
    if big:
        sys.exit(f"too big for the page: {big}")
    run = lambda *a: subprocess.run(["git", *a], env=env, cwd=d, check=True, capture_output=True, text=True).stdout.strip()
    try:
        run("add", "-A", "-f", ".")
        tree = run("write-tree")
        commit = run("commit-tree", tree, "-m", "Pictures and films for the web page (generated from replays; no game files)")
        run("push", "-f", "origin", f"{commit}:refs/heads/site-media")
        print("site-media =", commit)
    finally:
        Path(env["GIT_INDEX_FILE"]).unlink(missing_ok=True)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--media", type=Path)
    ap.add_argument("--out", type=Path, default=ROOT / "build" / "site")
    ap.add_argument("--publish-media", metavar="DIR")
    ap.add_argument("--next", action="store_true", help="the loader's pages from the checkout, not from the newest release tag")
    a = ap.parse_args()
    TAG = None if a.next else release_tag()
    if a.publish_media:
        publish_media(a.publish_media)
    else:
        build(a.out, a.media if a.media and a.media.exists() else None)
