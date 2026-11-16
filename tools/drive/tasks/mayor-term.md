# mayor-term — a term as Lord Mayor of Lübeck: council motions, defences, troops, the Prince

start: save:fbb3a1d6e85b

The end disk of rd-mayor: a free game, Lübeck (home), **Lord Mayor** since 21 Jan 1347 (`lub_mayor == me`, home rank
byte 6), 1 Feb 1347, ~930k gold, 7 ships. Read first: economy-records.md "The mayor election" + "As mayor", the council
meeting notes (grep "Council Meeting" / "type-46" in docs/findings: rd-council-meeting proposed + passed a tax motion as
a Councillor), the town gate / Prince notes (grep "town gate", "Prince"), game-guide §2 "Lord Mayor". The load: main
menu `cg:290,370` → the row → Load `cg:670,542` (DRIVER.md); check the date reads 1347 and money ~0.93M first.

Plan (one look + one action each; checkpoint before each so a refusal can be read and retried):
1. Town hall → the mayor's options: build a **defence tower** and/or extend the **town walls** from the coffers (Donate
   gold first if the coffers can't pay). mark / diff around the order: where the order lands (a scheduler record? town
   bytes?), what it costs, when it completes.
2. **Armoury**: create one troop unit (5 weapons / unit from the coffers, workers, 1 week training). Name the state.
3. **A council motion as mayor** (any of the four: walls / military / head tax / extra tax on rich merchants): propose,
   wait for the meeting (`rd wait R --until EXPR`), vote — the mayor has 2 votes: confirm the count in state. The
   type-46 record and the meeting `0x4e9a94` are already read; what differs for a mayor?
4. **A gift to the Prince** at the town gate (Presents, mayor-only): the Prince record `[0x6df270]` field it moves.

steps:
- ticking == 1
- lub_mayor == me
forbid:
- money < 0

Keep the fleet on `rd pilot` between steps (money ≥ 0). Report per step: the state written (address + meaning + how
validated), the costs (coffers lines before / after: `lub_coffers`, `lub_coffer_month`), the UI coords for ui-map.md,
the letters / popups verbatim. Save IN GAME at the end (name it mayor-term), `rd endsave` as the LAST command, give the
save SHA.
