# Letters, and what interrupts the player

For `mods/letters`. From the disassembly; what is marked *seen* was also watched in the running game (both editions are the same code), 2026-12-23.

## What the original offers
**News (F7, or the button with the letter) -> the button with the question mark, "Configure letter files"** (`ui_letter_settings_*`, 0x409050 on). For each of the three kinds, official
writings, personal information, trade information:
- how long letters are kept: never delete, 40, 20, 10, 5 days, or delete immediately (`k_letter_keep@0x6c0220`);
- show a notice (the line at the top right), play a sound.

Below: the sound of events. The choice belongs to the player's merchant and is saved with the game (`merchant +0x38`, `+0x26`; operation 0x70), and written to `P2.CFG` as the start for new games.
**Options -> event videos**: windows with a film, all of them or none; without them the news are a line at the top left.
**In the list**: three tabs, one for each kind; Del deletes the open letter (operation 0x6f). There is no filter by a single kind of letter and no "delete all".

What follows from it:
- A letter **never** opens a window and never stops the time or the fast forward (*seen*: 230 days with some 160 letters). It is a line for 12 seconds and a sound.
- "Delete immediately" drops a letter before it is posted (`chron_post_to@0x4d6680`): it is neither announced nor in the list, whatever it says, a loan that is due included. The exceptions are the tax bill (17), which is always kept a week, and the map (70), always kept.
- Letters that are too old go when News is opened, and every ten days (`chron_trim_merchant@0x4d6780`).

## Kinds
`k_letter_kind@0x6c0198`, a byte per letter code: 1 official, 2 personal, 3 trade, 4 kept but never listed (chronicle, missions). Titles: `s_letter_titles@0x6a52d0`; 60 to 64 bring their own at record +0xc.
The programmers' names of the codes: `kb/types.h`, `letter_code_t`.

`chron_announce@0x4d7b10` makes the sound and the line, for the local player only (`ui_game_screen_add_letter_notice@0x42bb20`: five lines at most, the oldest goes; in the game screen their
number at +0x7b4, the texts from +0x530 every 0xa0, their ends from +0x7e8, in ascending order because only the first is looked at). In a shared-computer game letters to the others wait with bit 6 of the month
until their turn (`chron_announce_pending@0x4d7d50`).

**What matters** (the mod never holds these back, and announces them even if the lines of their kind are off), because it

| why | letters |
|---|---|
| wants an answer | offers of traders 30, 31; marriage 33, 34; captains 80, 81; the prince 100, 101; missions 61, 62, 63, 128 |
| has a date | loan due 18, 121; contract taken 26; wedding 51; elections 71; boycott 72, 76; council 107; Hanse Day 119, 120; tasks of the Alderman 109 to 112; pirate hunts 65, 66; hideout 132 |
| is the law, or money taken | charge, trial, verdict 10, 25, 75; impounded 19, 131; siege tax, extra tax, town wall 55, 108, 47 |
| is a loss, or needs a hand | no repair 2; ship lost 27; contract broken 91; overland goods lost 103 to 105; theft and fire 115, 116; office too full 117 |

**Good news** (counted together in one line for each kind): 0, 1, 3, 7, 17, 38, 39, 49, 50, 77, 90, 96, 97, 98, 102, 124: launching, shipyard order, building finished, route report, taxes, loan repaid to the player,
dividends, convoy paid, captain and manager promoted, contract fulfilled, office ready or enlarged, overland goods arrived. Everything else comes as in the original.

## Windows with a film
What does interrupt. `ui_event_window_can_start@0x469380` opens the empty window (or notes at +0x3ea that another one is open), then `ui_event_window_start@0x469af0(event, a, b, title, text)` fills it. With the
option off (options record +0x26) the same function closes the window again and prints the text (`ui_game_screen_add_message`).

| event | to whom |
|---|---|
| 0..5 a new rank, 10..13 a ship is finished (asks for its name), 14 wedding, 29 treasure, 31..36 tasks | the player concerned |
| 9 a feast, 17 famine, 18 plague, 19 fire, 21 siege | his feast; his home town (the siege also to its mayor) |
| 6 a new Alderman, 7 America, 8 transhipment place, 23 blockade, 24 Indian village, 30 Hanse Day | all, or those who take part |
| **20 "X has struck again"** | everybody except who hired the pirate; by far the most frequent |
| 15, 16, 25, 26, 37 the end of the game | always a window or a film, whatever the option |

- **The fast forward ends** with each of them in a single game, *also with the videos off* (*seen*): the function submits operation 0xc8 with mode 0 when the game type (options +0x0d) is 3 or more.
- In a single game **the clock stands still while the window is open** (*seen*, before and after the film's end), and only its X closes it, no key. The pause of `mods/time` can begin and end under it and holds after
  it is closed; the next event in the queue opens as usual (*seen*).
- An event as text **closes a film that is on for another event**, because it takes the open window for its own. With the option off for all that cannot happen; who mixes the two has to hide the open window from
  the function for that call (+0x48 visible, +0x380 the film runs).
- In the fast forward the lines at the top right are not drawn, but their time runs out: a letter that came more than 12 seconds before its end is never seen to be announced. The mod holds the time.

## Does the mod change the world?
Compared in rhost with `--sim-rng`, from one save: money, titles, inhabitants and stocks of all traders and towns, once a day.
- One line for good news, announcing what matters: **the same world for 524 days**, with fast forward, the original's windows left alone.
- Windows as a line: the game is not stopped, so it goes on at another moment. The world is the same up to a point (43 days, two windows), then it differs. **So it does without any mod** when the player closes a
  window 7 frames earlier or 27 frames later (13 and 15 days): when time stops and goes on is part of the original's input.

## Left out on purpose
"Delete all read letters": the original's "delete after 5 days" does it. Letters that end the fast forward: it would be more interruptions, not fewer. Letters thrown away by "delete immediately" are not brought back: that would change the
save; the mod prints a line for those that matter.
