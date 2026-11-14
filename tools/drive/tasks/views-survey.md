# views-survey — the statistics window (4 tabs), the chronicle, the inhabitants panel, news filters

start: save:15af646f453a

The end disk of rd-grant-loan (Lübeck, Jan 1347, a Trader). game-guide.md's checklist "Views": statistics (4 tabs),
chronicle, own-buildings filter, inhabitants panel, news (F7; three filters; Del), mini-map toggle (F5), ship list (F6).
Open each, page through every tab, and record its layout (ui-map.md style: what is where, which button opens what) and
the numbers it shows, cross-checked against state you can name (merchant / town records: economy-records.md). Delete
one news item (Del).

steps:
- ticking == 1
forbid:
- money < 0

Name: which window object each view is (`parch_vt` / the vtables ui-map.md lists), the source fields of the statistics
numbers (find them with `rd ram` / the records), the chronicle's pool (0x6dd730?) and what a news delete changes.
Predicates "statistics open", "chronicle open". Save IN GAME at the end, `rd endsave` as the LAST command.
