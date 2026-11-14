# business-demolish — auction or demolish an own business; where it goes

start: save:1be86c986102

The end disk of rd-production: a Brickworks built in Lübeck producing into the Office (economy-records.md "Production";
the building list, office +0x2ce chain, site grid town +0x80c). game-guide.md's checklist: "demolish / auction a
business". Click the business (or the Office's "Buildings" tab, ui-map.md), find the demolish / auction options, read
each verbatim (price offered, cost), auction it if possible, otherwise demolish. Follow the result a few days (F12): a
buyer (another merchant?), the building's owner byte, the office's production totals +0xc4 / consumption +0x64.

steps:
- ticking == 1
forbid:
- money < 0

Name: the building record before / after (owner +2, type +3, chain links), the office totals, money in / out, the
auction mechanics if any (a scheduler record? days until sold), messages verbatim. Predicates "business offered",
"business gone". Save IN GAME at the end, `rd endsave` as the LAST command.
