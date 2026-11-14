# plague-play — play the Black Death mission for two to three weeks

start: save:80e4801df1a6

The end save of rd-campaign-blackdeath: "Mission: The Black Death" (Gdansk, 9 Mar 1349; game-guide.md §2 row 7: the
plague spreads from London to Cologne, Hamburg, Bremen, Lübeck, Rostock, Gdansk; supply the towns, build hospitals /
chapels, restore the population). Load it (Load screen, Campaign tab), read the mission goal / status screens, and play
2–3 game weeks with F12: follow the plague (which towns get it, when — event popups / letters verbatim), the
population of an infected town (find the town's population fields: the inhabitants panel / `rd text`; economy-records.md
town map), and do one helpful act (deliver grain / beer to an infected town, or donate / build if the menu allows).

steps:
- ticking == 1
forbid:
- money < 0

Name: the plague state per town (a flag / counter in the town record that turns on with the popup: `rd ram mark` /
`diff` over the town range around the event), population before / after, what the delivery or building changed.
Predicates "town T infected", "population dropped". Save IN GAME at the end, `rd endsave`.
