# Retail UI map — what is where on screen (for rd drivers)

Coordinates are GAME coordinates (what `rd look` PNGs and `rd text` show; click them with `cg:X,Y`). The menus draw
800x600 (the desktop shows them ×1.6 with 32 px bars), the game 1280x1024 (game = client). Each row: the screen, the
element, its position, how it was found (probe run / scenario), and the state that tells the screen is up.

## Main menu (800x600, sprite entries)

| element | game coords | found |
|---|---|---|
| Single Game | 330,288 | rd 2026-11-13 (t1) |
| version text "V1.1" (right-aligned) | 780,570 | rd text |

## Game settings (800x600, labels / values are text)

| element | game coords | found |
|---|---|---|
| Start | 687,561 (text "Start" centred at 689,553) | rd 2026-11-13 |
| Back | ~525,561 (picture) | look |
| values column (centred) | x 625: name 624,117 / surname 624,143 / gender 625,177 / map 625,225 / home town 625,263 / year 625,297 / difficulty 625,363 / objective 625,435 / speed 625,501 | rd text |

## In game (1280x1024)

| element | game coords | found |
|---|---|---|
| top bar: town name (centred) | 498,3 | rd text |
| top bar: money | 1056,3 | rd text |
| top bar: date (right-aligned) | 1250,3 | rd text |
| "Game speed: …" notice | 8,53 | rd text |
