# The statistics menu and its nine pages without a button

For `mods/statistics`. Found on 2026-12-23 ([`hidden-things.md`](hidden-things.md)); this is what each page shows and whether it is safe. The menu is `0x6ce6d8`, the window with the chart lies in it at +0xc0.

## How a tab finds its pages
Four tab buttons (+0x2ab8, every 0xe8 bytes), the chosen one at +0xb0. Seven bytes at +0xb4, set once by `ui_menu_statistics_load@0x495c10`: 0, 6, 11, 16, 19, 22, 28. Tab `i` has the pages from byte `i` up to byte `i + 1`;
up to seven buttons are named from the table 0x6cc830. The tabs 4 and 5 are called "Debug A" and "Debug B" (`0x6c151c`) and have no button. `ui_menu_statistics_tick@0x496560` reads the bytes when a tab is clicked,
so writing them just before is enough. The menu always opens with tab 2, which needs the original bytes.

| page | button | shows |
|---|---|---|
| 19 | consumption | what a town uses of up to four goods |
| 20 | overview of goods | one good in one town: stock, production ("producktion", so in the game), consumption, import and export, with the latest figures |
| 21 | consumption | one good in up to four towns |
| 22 | number of workers | up to four traders, the competitors included; below, the averages of all traders |
| 23 | sailors | the same |
| 24 | ships | the same |
| 25 | business | the same: number of workshops |
| 26 | houses | the same |
| 27 | social standing | the same, in one town |

They look finished: titles, axes, colours, buttons to choose goods, town and trader, and the periods work like on the other pages.

## Safe?
- They read `g_stats`, which every game keeps and saves (`.pst`). They submit no operation. Like every page of this menu they slow the game down while it is open in a single game.
- **Page 20 is not safe without statistics:** it reads the latest weekly sample of the town (`0x6dfca0`) without asking whether there is one or whether the town is in it. A new game starts with samples; a game whose
  `.pst` was not accepted (the tutorials, [quirk 95](engine-quirks.md)) has none: it crashes at 0x4a4b66 (*seen* in a tutorial, called without the mod's check). The mod shows page 19 instead then. All the other pages ask.
- Tried: all 28 pages in all four periods with three towns and goods (336 pictures) in a new game and, with the check, in a tutorial without statistics, without a crash; some of them also in a game of three years.
- They tell nothing a player could not get at: value, loading capacity and popularity of the competitors, and stock and production of any town, are on pages that have a button.
