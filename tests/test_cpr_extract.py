"""Smoke tests for tools/extract/cpr.py.

These tests use the user's actual GOG CPR archives (linked via
`tools/setup.sh` into `vendor/original/`). They're skipped if those files
aren't present — anyone who clones the repo without running setup.sh gets
a clean skip rather than a hard failure.

Run with:
    nix develop --command pytest tests/test_cpr_extract.py -v
"""

from __future__ import annotations

import hashlib
import sys
from pathlib import Path

import pytest


ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "extract"))

import cpr  # noqa: E402


VENDOR = ROOT / "vendor" / "original"
SMALL_CPR = VENDOR / "p2arch1_eng.cpr"   # 7.7 KB, single .p2m
LARGE_CPR = VENDOR / "p2arch0_eng.cpr"   # 248 MB, 6485 files


needs_vendor = pytest.mark.skipif(
    not VENDOR.exists() or not SMALL_CPR.exists(),
    reason="vendor/original/ not populated (run tools/setup.sh)")


@needs_vendor
def test_small_archive_has_one_entry():
    blob, holder = cpr.open_cpr(SMALL_CPR)
    try:
        entries = list(cpr.iter_entries(blob))
    finally:
        if holder is not None:
            holder.close()
    assert len(entries) == 1
    chunk_idx, hdr, ent = entries[0]
    assert chunk_idx == 0
    assert hdr.files == 1
    assert hdr.index_size == 0x1000
    assert ent.offset == 0x1020
    assert ent.size == 3572
    assert ent.path == r"missions_addon\WettbewerbRennen.p2m"


@needs_vendor
def test_small_archive_payload_matches_raw_bytes():
    """Bit-identity: bytes we'd extract == bytes at the offset in the CPR."""
    blob, holder = cpr.open_cpr(SMALL_CPR)
    try:
        entries = list(cpr.iter_entries(blob))
        _, _, ent = entries[0]
        extracted = bytes(blob[ent.offset:ent.offset + ent.size])
    finally:
        if holder is not None:
            holder.close()

    sha = hashlib.sha256(extracted).hexdigest()
    assert sha == "aea3f8cb4f6c275ed28723500efa946137c560e9a66f3c8766d435fdbc159143"
    assert len(extracted) == 3572


@needs_vendor
def test_small_archive_extract_writes_correct_bytes(tmp_path):
    import argparse
    args = argparse.Namespace(
        input=SMALL_CPR, output=tmp_path, verbose=False)
    rc = cpr.cmd_extract(args)
    assert rc == 0
    out = tmp_path / "missions_addon" / "WettbewerbRennen.p2m"
    assert out.exists()
    assert out.stat().st_size == 3572
    sha = hashlib.sha256(out.read_bytes()).hexdigest()
    assert sha == "aea3f8cb4f6c275ed28723500efa946137c560e9a66f3c8766d435fdbc159143"


@needs_vendor
@pytest.mark.skipif(not LARGE_CPR.exists(),
                    reason="large CPR not present")
def test_large_archive_invariants():
    """The whole 248 MB archive parses without bounds errors or overlaps."""
    blob, holder = cpr.open_cpr(LARGE_CPR)
    try:
        n = len(blob)
        spans = []
        count = 0
        chunks = set()
        for chunk_idx, _hdr, ent in cpr.iter_entries(blob):
            assert ent.offset >= 0
            assert ent.offset + ent.size <= n, (
                f"entry escapes file: {ent.path!r} at {ent.offset:#x}+{ent.size}")
            assert "\x00" not in ent.path, "path contains embedded NUL"
            spans.append((ent.offset, ent.offset + ent.size))
            chunks.add(chunk_idx)
            count += 1
    finally:
        if holder is not None:
            holder.close()
    assert count == 6485, f"expected 6485 entries, got {count}"
    assert len(chunks) == 86, f"expected 86 chunks, got {len(chunks)}"

    # No overlap between any two payload spans.
    spans.sort()
    for i in range(1, len(spans)):
        a_lo, a_hi = spans[i-1]
        b_lo, b_hi = spans[i]
        assert b_lo >= a_hi, f"overlap at index {i}"


@needs_vendor
def test_path_escape_blocked(tmp_path):
    """The extractor refuses to write outside the target directory."""
    with pytest.raises(ValueError, match="escapes target dir"):
        cpr._safe_target(tmp_path, "..\\..\\evil.txt")
    with pytest.raises(ValueError, match="escapes target dir"):
        cpr._safe_target(tmp_path, "/etc/passwd")
