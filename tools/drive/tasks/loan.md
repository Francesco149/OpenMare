# loan — take out a loan at the money lender, let interest run, repay it

start: fresh

New Single Game with the defaults (DRIVER.md: play `.300` after Start before checkpoints). Open the money lender
(Lübeck town view, ui-map.md: Lender at 470,450; menu "Take out loan" 411, "Repay" 438). Take the smallest loan the
dialog offers, note the amount, term and interest it shows, let a few game days pass (F12 + `--until`), then repay
it (all of it if the dialog allows, else as much as it allows) and record what the money changed by.

steps:
- ticking == 1
- money > 30000                # the loan paid out
forbid:
- money < 0

Name the loan record (where the player's open loans live: `rd ram mark` → take the loan → `diff`; the money lender
`0x...` code via `tools/ida/show.py` xrefs of what you find): amount, interest, due date, lender. Add predicates
"a loan is open" / "no loan is open" and their frames. Record the lender dialogs' layout (ui-map style). If the
lender refuses (reputation, rank), report its exact message — that is a valid result.
