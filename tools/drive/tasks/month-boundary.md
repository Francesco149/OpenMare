# month-boundary — let the date pass the 1st of August (the monthly checks run)

start: save:9186aa9b3eef

The tour save (Lübeck, July 1345, docs/findings/ui-map.md). Raise the game speed as far as it goes (keypad +, and find
the fast-forward: guide §7 says F12) and let the world run until the date is past 1 August, then a few days more. Do
not trade. Look at the news (F7) after the 1st and record what the month change produced.

steps:
- ticking == 1
- month == 6
- month == 7 and day >= 3
forbid:
- money < 0

Find and name: the frames per game day at each speed setting (normal, very fast, fast-forward) and the state that
selects it; what changes on the 1st (favour floats merchant +0x124 + town*12 — `favour_luebeck` — before and after:
the favour decay `0x4f9220`; rank / reputation fields; news entries). Keep the movie as short as the speeds allow.
