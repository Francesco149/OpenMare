// web/components/CheatSheet.mjs — a collapsible workflow cheatsheet pinned to the
// bottom of the studio page. OpenMare edition: the divergence-flagging flow for the
// drop-in port (no phase/RNG pins yet — those arrive with the S3/S4 plan phases).
import { html } from "/vendor/htm-preact-standalone.mjs";

export function CheatSheet() {
  return html`<details class="cheatsheet">
    <summary>📋 studio cheatsheet <span class="dim">— the port↔retail parity flow</span></summary>
    <div class="cheat-body">

      <h4>A · The standard loop</h4>
      <ol>
        <li><b>Capture</b> both targets:
          <code>trace_studio.py capture &lt;spec&gt; --target both</code>
          (a spec = tests/studio/&lt;name&gt;.spec.json: retail trace + anchor window
          + port args). The window is anchor-relative — both sides capture the
          same labels, paired ordinally.</li>
        <li><b>Scrub.</b> Filmstrip + ←/→; the diff ribbon (white = |port−retail|
          amplified) jumps to hot frames. The port renders 16-bit 565 vs retail
          32-bit, so faint noise everywhere is the known global gap — look for
          STRUCTURE: missing widgets, offsets, wrong colors.</li>
        <li><b>Mark</b> divergences: ⚠ divergence at the frame (+ drag a box for a
          crop ref), ✓ confirmed-1:1 for human-verified parity (cite in
          findings/verified-parity.md), ✎ note for the rest.</li>
        <li><b>Apply</b> → <code>worklist.md</code> in the session dir — the
          actionable list a Claude session picks up.</li>
        <li><b>Fix the port</b> (src/ change) → <b>⟳ port only</b> re-capture
          (run-openmare.sh rebuilds first, retail capture is reused) → re-scrub →
          confirm. That's the whole loop.</li>
      </ol>

      <h4>B · Reading the verdict (anchor parity, v1)</h4>
      <ul>
        <li><span class="ok">ANCHOR-PARITY CLEAN</span> — both sides fired the
          window anchor; kept-counts match; (non-forced) the anchor path matches.</li>
        <li><span class="warn">FORCED STATE</span> — the port was JUMPED to the
          state via spec port.args (e.g. <code>--render-town</code> for INGAME)
          because it can't replay there yet. The pixel comparison is still valid;
          the path isn't being tested.</li>
        <li><span class="bad">DIVERGED: … never fired</span> — that side never
          reached the window anchor (port: screen not ported / args missing;
          retail: trace or max_frames too short).</li>
        <li><span class="bad">kept-count mismatch</span> — a side missed window
          frames (run length vs anchor + last label) ⇒ ordinal pairing unreliable.</li>
      </ul>

      <h4>C · Known port-wide gaps (don't re-flag)</h4>
      <ul>
        <li><b>16-bit 565 vs 32-bit</b> — global low-amplitude diff everywhere
          (findings/ingame-ui-frame.md §565).</li>
        <li><b>Animation</b> — retail animates (water, flags, sprites); the port's
          INGAME is a static render, so animated regions pulse in the diff.</li>
        <li><b>Unported widgets</b> — see the docs/archive/ROADMAP.md M2 widget list before
          flagging a missing panel element.</li>
        <li>Check <code>findings/verified-parity.md</code> before flagging an
          element that's already human-confirmed 1:1.</li>
      </ul>

      <h4>D · Drill + window math</h4>
      <p>An OVERVIEW (stride N&gt;1) scrubs cheap; <b>drill</b> recaptures
        <code>label = start + idx·stride</code> dense (spec stays, window
        overridden). Labels ARE the frame filenames on both sides
        (<code>frame_&lt;label&gt;.png</code>) — cite them in worklist/findings.</p>

      <h4>E · Commands</h4>
      <pre>trace_studio.py capture &lt;spec&gt;                 # tests/studio/&lt;name&gt;.spec.json
trace_studio.py recapture &lt;session&gt;            # re-drive from the session's spec.json
trace_studio.py recapture &lt;session&gt; --only port # the fast port-fix loop
trace_studio.py drill &lt;session&gt; --at IDX        # dense child session
trace_studio.py apply &lt;session&gt;                # marks → worklist.md</pre>

    </div>
  </details>`;
}
