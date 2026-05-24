"""
test_glcfg.py — runs the native C unit test (tests/test_glcfg.c) under
mingw + WSLInterop and parses its stderr for pass/fail counts.

The test binary lives in /tmp (built per-pytest-invocation) so we don't
pollute build/ with test artefacts.  Requires `nix develop` env or
i686-w64-mingw32-gcc on PATH.
"""
from __future__ import annotations

import os
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "src"
TEST_C = ROOT / "tests" / "test_glcfg.c"


@pytest.fixture(scope="module")
def test_exe(tmp_path_factory):
    cc = shutil.which("i686-w64-mingw32-gcc")
    if cc is None:
        pytest.skip("i686-w64-mingw32-gcc not on PATH (need `nix develop`)")
    out = tmp_path_factory.mktemp("glcfg") / "test_glcfg.exe"
    subprocess.run(
        [cc, "-I", str(SRC), str(TEST_C), str(SRC / "glcfg.c"),
         "-DUNICODE=0", "-D_UNICODE=0",
         "-DWINVER=0x0500", "-D_WIN32_WINNT=0x0500",
         "-static-libgcc",
         "-o", str(out),
         "-lkernel32", "-ladvapi32"],
        check=True,
    )
    yield out


def test_glcfg_native(test_exe):
    """Run the native glcfg test binary; assert all-pass."""
    # WSLInterop runs the .exe directly. The binary returns 0 on
    # full pass, 1 on any failure, 2 on setup error.
    r = subprocess.run([str(test_exe)],
                       capture_output=True, text=True,
                       timeout=30)
    summary = r.stderr.strip().splitlines()[-1] if r.stderr else ""
    assert r.returncode == 0, (
        f"glcfg test failed (rc={r.returncode}, summary={summary!r}):\n"
        f"--- stderr ---\n{r.stderr}\n"
        f"--- stdout ---\n{r.stdout}\n")
    assert "0 failed" in r.stderr
