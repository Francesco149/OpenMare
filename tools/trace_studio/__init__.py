"""trace_studio — the OpenMare port↔retail side-by-side workhorse.

Adapted from openrecet's trace_studio package (the canonical reference; see
docs/plans/trace-studio.md for the OpenMare deltas). Capture a session = drive
the port and retail through the same scenario, capture an anchor-relative
window of frames on both, pair them ordinally, diff per label, encode scrub
videos, and serve a browser UI to scrub / mark / recapture.
"""
