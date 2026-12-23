# Hidden things: the evidence

Cut content, leftovers and rules the game never tells, found on 23 December 2026 in the English GOG build. The web page tells them in plain words
([`site/hidden.md`](../../site/hidden.md)); this file says how each is known. "Unused" means: every reference in the exe, the DLLs, the ini files and the mission
files was searched, name patterns included. *sure* = read in the assembly or every reference searched; *likely* = the text says what is missing. "Nothing found" about earlier reports rests on a few web searches.

## In the code

### The developers' debug window is still in the game, and it still works
*leftover; sure; known: nothing found (web, P3Modding wiki, The Cutting Room Floor)*

creator `debug_wnd_create@0x4105d0`, constructor `debug_wnd_ctor@0x4103d0`: no call (E8/E9 scan of .text), no pointer in the file to 0x4105d0; 0x4103d0 only in the CRuntimeClass 0x66b3d0, which only its own getter 0x410470 refers to; vtable 0x66bb58 only in constructor / destructor. So no single variable opens it: two calls are needed. Menu = resource 133 (0x85); message map 0x66b3e8 (row size 24); 29 cases in the paint switch `debug_wnd_paint@0x4106c0`, 0..0x1c. Dialogs: resources 142, 143/158, 153, 155.
Run: headless host, `rd-alderman-powers` end state, wine with a virtual X screen, call `0x4103d0()`, then `0x4105d0(this)`; 23 menu pages sent by WM_COMMAND, all drew except "Betriebecheck" (blank for this save) and "Gebäude im Bau" (header only). The pictures on the page are screenshots of that window (frame and fonts are wine's).
The page count for the text: 23 entries in the menu "Ansicht" besides "Weiter" (next page); the switch has 29 cases; 10..14 and 17 have no menu entry of their own ("Weiter", next page, `0x414010`, leads through 10..28; all draw).
`openmare-standalone.exe --debug-window` opens it beside a running game (`tools/product/debugwin.c`); "Bauplätze" (page 16) looks empty until the arrow keys scroll its map into view.

### Its cheat menu: fire, plague, siege, alderman at a click
*hidden control; sure; known: nothing found*

run as above: town status +0x2c8 of Lübeck 0x4200e0 → 0x4280e0 (fire bit 0x8000) → 0x44280e0 (ice 0x4000000); fog = bit 0 of town +0x9c4. Tried live: fire, plague (no visible effect within 400 frames), ice, fog; the others read in the code only. Handlers: mayor 0x41ad50 (op 70), good / lousy 0x41ae10 / 0x41ae60 (floor 0x3c, ceiling -20 at town +0x300), fire 0x41aeb0 (op 125), plague 0x41af90 (op 124), weapons 0x41b090, map 0x41b0e0 (letter 69), pirates 0x41b1a0 (op 130), siege 0x41b230 (op 142), new town 0x41b290 (op 175), beer 0x41b310 (op 58), captain 0x41b3d0, broker 0x41b420 (letter 33), candidate 0x41b520, alderman 0x41b5d0 (writes 0x6de52d), gift 0x41b660, building 0x41b6d0, ice 0x41bab0, fog 0x41bb00, wall 0x41bb80, overland 0x41bce0; missions 0x41bf70..0x41bfb0 → 0x41be70 (finds the type 27 record of script 4 / 22 / 10 / 7 / 21, due = now + 256). "Ratsherren" (0x41bfc0) and "Netzwertneustart" (sic, 0x41b220) are empty functions; "Nur im Netzwerktest!!", "Händlerliste" and "Symbolleiste" have no handler here. In a network client's game most entries are greyed (0x6df2f0 & 0xc).

### Nine finished statistics pages that no button opens
(What each shows, and the mod that opens them: [`statistics-pages.md`](statistics-pages.md).)

*cut feature; sure; known: nothing found*

tab names, pointer table 0x6c151c ("town data", "town comparison", "company overview", "competition", "Debug A", "Debug B"); `ui_menu_statistics_tick@0x496560` tests 4 tab buttons only. First page per tab, bytes +0xb4..+0xba of the menu object 0x6ce6d8, set at 0x495e0a..0x495e34: 0, 6, 11, 16, 19, 22, 28. Page names 0x6cc830 (filled at 0x46c071). `ui_chart_window_set_page@0x4a5dd0` and `ui_chart_window_collect@0x49e850` have cases 0x13..0x1b.
Run on the headless host: 0x6ce790 (= +0xb8) 0x13 → 0x17: pages 16..22; bytes +0xb7 / +0xb8 = 0x17 / 0x1c: pages 23..27. All nine drew real data. In the file the constant is at offset 0x95e2c (instruction `c6 86 b8 00 00 00 13` at 0x495e26): changing it there was not tried. The label "producktion" (0x6c204c) is used by the label table 0x6c2078 only, read at 0x4a4a64 in case 0x14 (page 20) only: no reachable page shows it.

### The command line: five network switches, and one that does nothing any more
*hidden control; sure (code; the network ones were not run); known: /nointro is well known ([CodeWeavers forum](https://www.codeweavers.com/compatibility/crossover/forum/patrician-iii-rise-of-the-hanse?msg=241750)); for the others nothing found*

`app_init_instance@0x463240`: strstr for "/server", "/ip:", "/name:", "/players:", "/password:" before `_strlwr` (0x463495), "/norescheck", "/nointro", "/lowintro" after it. /lowintro: `/d408` for binkplay.exe instead of `/d508`, also in the later film player 0x469af0. Patch 1: 0x4634b7 `85 c0 90 90 6a 01`: `test eax, eax`, then two NOPs where the conditional jump stood; so 0x402de0 always marks all six modes as good. Patch 2: `ui_options_load@0x45ce70`: `33 c0 1b c0 .. 40`: `xor eax, eax; sbb eax, eax; inc eax` = always 1, where a compiler writes `neg eax` (f7 d8). GOG made both: the code in Steam's exe, once its wrapper has decrypted it, has the jump and the `neg eax` ([`editions.md`](editions.md)).

### The programmers' own names for 58 events and 133 letters
*trivia; sure; known: nothing found*

pointer tables 0x693990 (EREIGNIS_*, index = scheduler type 0..57) and 0x6947f8 (BRIEFSINN_*, index = letter code 0..132), used by `debug_wnd_page_sched@0x4185c0` and `debug_wnd_page_letters@0x413560`. PFEFFER = type 0, handler 0x4db330; GEBURTSTAG = type 12, handler 0x4e38b4. That the names were kept from older plans is `likely`: the table and the handlers are certain, the reason is not.

### "Stadt-Datei im Arsch!!!" and a hundred other messages nobody was meant to read
*easter egg; sure; known: nothing found*

strings without any 32-bit reference in the exe: 0x6c4cd0, 0x6c4ce8, 0x6c4d10, 0x6c4d28; 0x6c3d30, 0x6c405c, 0x6c4098, 0x6c4238; 0x6bb050, 0x6bb060. The scan looked for a dword pointing at the first 12 bytes of each string.

### A registration dialog from the beta test of the Patrizier II add-on
*leftover; sure; known: nothing found*

dialog resource 144; `dlg_beta_registration_ctor@0x408e10` (CDialog with template 0x90) has no caller (`dead.py -l`, with 0x408e90..0x408f50); link handler at 0x408ee0 (ShellExecute "mailto:.."). The dialog holds a person's mail address: do not repeat it. Paths: 0x698798 and 2DLib files; `app` drive check 0x464800; message 0x69a4e8.

### Rival merchants were meant to marry
*cut feature; sure; known: nothing found*

quirk #115; `sched_run_broker@0x4e8234`: `mov edx, offset 0x4f3690; test edx, edx; jnz 0x4e8618` at 0x4e8339, re-read for this entry.

### A 3D engine that never draws a scene
*leftover; sure; known: nothing found*

`ddraw_Dll.dll`, link time 2001-10-18; `dead.py -t sgl -l`: 1,235 of 2,915 functions, 145,020 bytes; `sgl_CreateWorld`, `sgl_SetActiveWorld` without caller, world pointer 0x506e928 stays 0 (docs/findings/sgl-renderer.md). The exe looks up all exports by name, so a name in the exe is no sign of use.

## In the files

### A stone circle stands outside Edinburgh
*easter egg; sure; known: nothing found*

tiles 494..499 (`iso\let\stonehedge_*.let`, type 15) in layer 1 of `19.town` at columns 49..53, rows 9..20 (all six kinds). Also in 7, 9, 12, 15, 17, 20, 22, 25, 27, 251, 253, 254 and 135, 137, 140, 143, 145, 147, 148, 150. Town to map: tables `0x6de4b8` / `0x6de4e0` in a memory dump of `rh-newgame` (Edinburgh 19, London 15, Scarborough 20, Bergen 12, Novgorod 9, Ripen 22, Torun 17, Bremen 7).

### A snowman that nobody ever built
*cut feature; sure (loaded, never placed); known: nothing found*

`iso\let\schneemann.let`, id 923, type 15; `schneemann.aim`, `Schnee_Schneemann.aim` (the shadow). No cell with id 923 in any `.town` / `.editor` / `.tow` / `.spawn`. The number 923 / 39Bh does not occur in the exe's disassembly. Placement by type (`sub_590680` -> `sub_5928a0`): no caller passes type 15 and the building table `0x672fc0` has no 15; the other setter `0x59b620` places road edges (type 23) only.

### The wild boar and her piglets
*cut feature; sure; known: nothing found*

`images\creatures\_X_wildschwein_tp1.aim` (256 x 1280), `_X_Wildschwein_S_TP.aim` (384 x 896). No `.lcr` names them; `iso\lcr\files.lst` has only `baer`, `fuchs`, `hase`, `rehbock` of type 16 (forest animal). "wildschwein" occurs in no exe, DLL or ini.

### The Prince's squire is a sheet of numbers
*cut feature; sure; known: nothing found*

creature type 36, class `CKnappe`, `iso\lcr\knappe.lcr` -> `images\creatures\_X_knappe.bmp`. `creature_squire_*@0x56ee50..0x56f8c0` is reachable through the factory `creature_create@0x557d10` only. All calls of the factory and of `town_view_spawn_creature@0x590610` were read: the prince (35) is created in the siege code, 36 never. `creature_squire_spawn@0x56f0b0` and `_update@0x56f1a0` ran in none of the recorded games.

### "What the hell, you don't have to test that!"
*leftover; sure; known: nothing found*

string `0x69d734`, only pointer at `0x69da64`; no instruction refers to `0x69da64`, while its neighbours `0x69da60` and `0x69da68` are read (`0x5d2162`, `0x5d3c21`). `0x6c4cd0`, `0x6c4ce8`, `0x6c4d10`, `0x6c4d28`: the addresses occur nowhere in the exe.

### "This text should never be readable"
*easter egg; sure; known: nothing found*

`scripts\missions_eng.ini`, `[Campaign_0] Text=`. `ui_campaign_load@0x430020` reads `Text` in a loop that starts with Campaign_1; `ui_tutorial_screen_open@0x4ab420` reads only `QuestCount`, `QuestName_n`, `QuestText_n`, `QuestTexture_n`.

### sound.cp0 is not a sound: it is the Alderman's banquet
*trivia; sure; known: nothing found*

first bytes `BIKi`. `ui_event_window_start@0x469af0`, event 37: finds `sound.cp0` and `binkplay.exe` (`0x464730`), runs `%s %s /k /r /c /u1 %s`. Only caller with 37: `sched_run_diet@0x4dbbd0`, for the local player, if the merchant's word at +8 is 0 (meaning of that field not checked); other players' Aldermen get event 6 (`eldermann.sks`).

### The treasure film has one frame
*cut feature; sure for the files, likely for the reason; known: nothing found*

`scripts\animation.ini` `[Video] Name29=Videos/Schatz_Gefunden.sks`; no such file in folder or archives. `schatz.sks`: header `SK10`, 400 x 300, frame count 1, one JPEG. `sound.ini` `Video29=musik\Rendering\Video6.mp3`; `schatz.mp3` and `schatz.sks` are named nowhere. When the film does not open, `0x469af0` clears its film flag and the still remains.

### The whole mission set of Patrizier II is still aboard
*leftover; sure; known: nothing found*

`missions\*.p2m` (107) and `missions\Beschreibung.txt`. The exe has the string `missions_addon/` once and `missions/` never; file names come from `[Missions]` in `missions_eng.ini`, which lists none of them. `missav\0100..0104.pat`, `0200..0204.pat`: no ini or exe text has these names; a campaign loads `%u` (1..7). Texts: `000001_s.p2m`, `010002_k.p2m`.

### The Prince's demand: a siege you could buy off
*cut feature; sure that it is unused, likely that nothing replaced it; known: nothing found*

`missions\000005_s.p2m` and its line in `Beschreibung.txt`. The words "local Lord" occur in no file of `missions_addon` and not in the exe. By word comparison none of its letters has a counterpart (best match 24 %, a thank-you letter in `Eskorte.p2m`).

### The stranger in the long black habit
*cut feature; sure for the old script, likely for its absence today; known: nothing found*

`missions\020201_k.p2m` (2,293 bytes, four letters). The closest text in `Kampagne2.p2m` shares 17 % of the words; "offends" and "madness" occur in no `missions_addon` file. What the script does after each answer was not decoded.

### The beekeeper's other noise
*easter egg; sure for the list, likely that you can hear it; known: nothing found*

`scripts\sound.ini`, `[SoundList10890]` (Count=11), `[SAMPLE10893] SampleFile=musik\StadtkarteWaves\furz2.wav, Loudness=10`; `iso.ini`: sound list = 10000 + 10 x building type, 89 = apiary. The file was opened in a logged run. `furz1.wav` is named nowhere. That it is heard was not tested.

### It is always summer off Novgorod
*leftover; sure for the names, likely for what you see; known: nothing found*

`iso\towns\137-winter_1..4.aim`; no `137_winter_*`. `town_view_load_ground_texture@0x58f1b0` builds `%s%u_winter_%u.%s` and counts the number down to the plain name when loading fails. The map number is the town's number with bit 7 kept. Not seen in a live game.

### A test ship from before the ships
*leftover; sure (loaded, never placed); known: nothing found*

tiles 403, 412, 413 (`testschiff_*.let`, type 15); no cell in any `.town`, `.editor`, `.tow`, `.spawn`; no code reference. `holk_0..4`, `kogge_0..4`, `kreier_0..4`, `schnigge_0..4.lcr` are not in `iso\lcr\files.lst`; used are `*_schadenNN_segelNN`.

### The map editor is a debug build
*trivia; sure; known: nothing found*

import table of `Mapeditor.exe`; debug path `C:\Projekte\Karteneditor\Debug\Karteneditor.pdb`; link dates in the PE headers. `strings.dat`: `g_mainFrmMes0`, `g_mainFrmMes6`, `g_stadt0`.

### Three faces missing from the English credits
*leftover; sure; known: nothing found*

`scripts\credits.ini` (TEXLIST40000 Count=19, TotalTime=80000) against `credits_eng.ini` (16, 97000). Textures 40016..40018 are listed by `credits.ini` only. The exe contains `credits_eng.ini` and `tutorial_eng.ini`, never the names without `_eng`.

### Ships called Tipanic
*easter egg; sure; known: nothing found*

`scripts\NamenSchiffe_eng.txt` (named in `Namen_eng.ini`, Schiffsnamen=300) and `scripts\NamenSchiffe.txt` (named nowhere).

### File names remember older plans
*trivia; sure for the names, likely for the history; known: nothing found*

`iso\let\steinbruch.let` refers to `8bit_steinbruch.aim`, `Steinbruch_Steinmetz_TP.aim`, `Schnee_Ziegelei_AddOn_1..4.aim`; `tongrube.let` to `8bitkomplett_tongrube.aim`, `Geruest_Toepfer.aim`, `Schnee_Toepfer_AddOn_1..4.aim`; `maulwurflinks.let` to `Bergwerk_links_Lampe_TP.aim`.

## Rules

### The computer merchants are paid 20 % more than you
*hidden rule; sure; known: nothing found*

sales `lea edx,[ecx+ecx*2]; add edx,edx; imul 66666667h; sar 1` (x6/5) after the price call at 0x51988f (`ship_ai_sell_cargo@0x5196b0`), 0x519616 (`ship_ai_trade_office@0x5193f0`), 0x51936d (`ship_ai_unload_office@0x519280`). Purchase x-5/6 at 0x519ae3..0x519b09 (`ship_ai_buy_cargo@0x519920`). Office surplus: `office_ai_trade_surplus@0x4ffa30`. Wear: `convoy_move_step@0x502110`, `tick & 3 == 0` for a human, `tick & 7Fh` in {28h, 50h, 78h} otherwise, branch at 0x502235. Single ship: 0x516cf6.

### The length of your first name decides how many children you can have
*hidden rule; sure; known: nothing found*

`merchant_try_child@0x4f69b0`: length loop 0x4f6a18..25, `idiv 3`, `add edx,2`, compare with `merchant+36h` (0x4f6a2f..46); 0x11700 ticks. Lottery `sched_run_world10@0x4dda40`. Names from `names_first@0x512a60`. Reputation: `merchant_daily@0x4f7bb0` adds `merchant+32h` (spouse) only. Readers of `child_count`: 0x4f69b0, `ui_office`, `ui_guild`, save, load, reset. Manual ch. 12 ("Having children definitely helps to raise your social standing").

### Give the Prince one single gold coin
*easter egg; sure; known: nothing found*

`prince_add_present@0x6348e0`: `cmp esi,1`; `and eax,0F000h; dec eax`, skipped at or below 0FFFh; otherwise gold*256/3125, cap 4FFFh, 3D090h = 250,000. Window: `ui_town_gate`, after submitting operation 136, `if amount == 1` text 67, else 26. String in the exe's data. Taken from the coffers: operation 136 in `op_dispatch@0x535760`.

### Some of your rivals are kept level with you
*hidden rule; sure; known: nothing found*

marking: `op_new_game_finish@0x543810` passes options+0Eh plus 1 to `game_world_finish_new_game@0x532420`, which sets flag 8 and a start factor of 2.0. Update: `merchant_flagged_turn@0x4f42b0` with floats 0x672db8 = 0.7, 1.2, 0.05, called by `sched_run_merchant_turn@0x4dfc94`. In multiplayer the best human counts. Factor = `merchant+464h`. Human factors 0x672e04 = 1.3, 1.0, 0.7 (`merchant_set_reputation_factor@0x4f9550`).

### A pirate never attacks an empty ship
*hidden rule; sure; known: nothing found (forum advice only)*

`pirate_decide_attack@0x515360`: rank + options+13h >= 2 (0x515420..3e); hired, 0x515453; speeds 19*v <= 20*v'; 7*(...) <= 10*(...) (0x515637..54); load and 2,000 free. `ships_near_safe_zone@0x50e340`, rectangles at 0x673564: (442,1521)-(658,1691), (2265,147)-(2332,453), (1497,1263)-(1578,1444); against `scripts\StadtDaten.ini` they hold exactly Cologne, Novgorod and Torun. The speed is `battle_ship_speed@0x612930` (load, hull and captain count).

### Storms never move, and winter storms never reach the Baltic
*hidden rule; sure; known: nothing found*

Corrected since: the harmless kind of summer storm falls on days divisible by 9 all season, not "until late May" (quirk #147), and storms hardly slow a ship (quirk #77).

`ships_storm_tick@0x5053c0` never writes a storm's position; `storm_avoid@0x505290` only for a ship with a captain. Damage `max_health >> 6` / `>> 5`; the floor of 1 is applied to convoy members, not to a ship sailing alone. Duration 2,560 + 0..1,280. `sched_spawn_winter_storm@0x4e43e4`: `add ebp,2` over 14-byte records at 0x6727d0 until 0x6727e0. The windows with a chance above 0, in sea units: x 68..524 y 68..176; x 68..176 y 524..632; x 524..632 y 176..446; x 338..545 y 1160..1271 (chances 30, 90, 330, 152 of 1,024, every third day). Bergen (686,120), Edinburgh (115,715), Harlingen (567,1374).

### When a town falls, only human merchants are robbed
*hidden rule; sure; known: nothing found*

`town_side_plunder@0x633db0`: `merchant_at` then `cmp word [eax+8],0; jnz` (0x633fda..e4, +8 = AI flags); barrel table 0x672c14 (0x63400e); ceiling 16*(poor+2*(wealthy+2*rich)) at 0x633e1c..42; `add edx,0Eh` days. The same function serves a convoy that plunders a town; a merchant's convoy has no ceiling.

### The Lord Mayor's election has no luck in it
*hidden rule; sure; known: nothing found*

`town_mayor_election@0x528e60`: pool 78h, +3/-3 per bribe (0x528f55..9f), share 0x528fb1..bd; `town_mayor_candidates@0x528cf0` (guild, home town, rank >= 5); citizens' table 0x6737b4 = 3B 41 46 50. Thresholds computed by replaying the integer arithmetic against the four citizens; other merchants standing change them. (The game guide says 70 for two bribes: 67.)

### Your standing with the Hanse counts one town twice, and it is not your home town
*hidden rule; likely (that the home town was meant is our reading); known: nothing found*

`merchant_hanse_score@0x4f73d0`: starts from `[ecx+2FCh]` (reputation, town index 0) less `+11Ch, +124h, +120h`, doubled, then the loop over all towns. `sched_run_diet@0x4dbbd0`: 38 less the bribed and the players' own votes, 200*(population - low/2)/(high - low/2). Same as quirk #111. Not checked which town has index 0 on the standard map.

### The dowry is measured by your fleet on the wedding day
*hidden rule; sure; known: nothing found*

`sched_run_wedding@0x4e7c74`: sum of `capacity / 40000` (0x4e7dd6..df0), less payload byte 11; jump table 0x4e7e08; types 0..3 to `ships_grant_ship@0x50e000`; hull = max/32 * (3*(rep - r) + 23), r = 0..3 random (14/32..29/32). Reputation 0..2 = `% 3` in `sched_run_bride_letter@0x4e8684`; added as `merchant+32h` in `merchant_daily`.

### The Prince besieges you by the calendar
*hidden rule; sure; known: nothing found (army tables: [P3Modding](https://p3modding.github.io/towns/sieges/initialization.html))*

`prince_init@0x635170` (3FFFh); `prince_daily_tick@0x6349f0`: (4121 - 1638400/population)/50, 41 up to 800 inhabitants or where no human lives, then x7/10, x1, x3/2 (0x634a83..ae6); `prince_run_agreements@0x635440`; `siege_start@0x629c60`: population*(765*(setting+2) + 2*rand255)/2550 times table 0x67b5c8, limits 0x67b604 = 40, 22, 18, 15, 6; `prince_reset_mood@0x634c50`. At zero the siege can be put off while the region already has one.

### Plague and fire: one town, one roll, and wells, hospitals and paving
*hidden rule; sure; known: nothing found*

`sched_world10_town_op@0x4dca90` (100*[+790h] < 75*[+792h]; 50000*([+773h]+[+771h]) < 8*population; `rand % 100 < 2n+1`; days 10n + 1..13); `sched_world10_building_op@0x4dcbf0` (5000*[+789h] < 8*population; 1 or 5; divisors 1B4E81B5h/sar 5 = 300 when the chance is 1, 51EB851Fh/sar 8 = 800 otherwise). Counters 0 and 1 of the ten-day step 0x4dda40. Building types 40, 41, 44 = well, hospital, chapel by table 0x672fbf. Mission scripts can start both on their own (`mission_script.c` interpreter).

### A famine is about grain and nothing else
*hidden rule; sure; known: nothing found*

`town_consume_goods@0x527d40`: stock[0] at 0x527ec7, counter `town+2C3h` 0x527ed2..f14 (`cmp cl,50h; jbe`), meat against its second threshold (+504h), fish against its first (+510h), -8 and `< 0Ah` at 0x52800b..3d; x13/10 for goods 1..3 when grain is under one day's need; `merchant_book_sale@0x4f8690` (flag 1000h).

### A ship with 70 % of its hull is as fast as a new one
*hidden rule; sure; known: nothing found*

`ship_speed@0x5170f0`: 130*hull/max + 165, held between 0CCh and 100h; 614/4096 for the load; types 0x67366c = 635, 693, 520, 578. `convoy_resync@0x501be0` (minimum). `shipyard_repair_cost@0x52a9e0`: rates 14Ah, 13Bh, 12Ch, 10Eh and 11Dh (over 20.0), floor max/100. Speed is recomputed at waypoints. Battle speed has a formula of its own (0x612930).

### What makes citizens happy besides goods
*hidden rule; sure for the numbers, likely for the wall and tower labels; known: goods, base values and penalties are in [P3Modding](https://p3modding.github.io/towns/population/satisfaction.html), which lists the rest as unknown*

`town_update_mood@0x51c830`, 0x51c90a..0x51ca9c: +789h; +773h/+771h; +790h/+792h; (tick - [+2D0h])/1792; +998h; +78Ch/+78Eh; (+788h, +3 when `patrol_ship` is set)/3; 50*(+999h..+99Bh)/[+786h]; +7A3h - [+6F8h]^2/20 + 9. Weights 0x672938. Three terms give 4 where the scale before it ends at 3. Which weapon the first kind (+998h) carries was not checked. +78Ch/+78Eh: `town_buildings` counts buildings below type 21 whose tile has bit 80h, against all of them; `town_council_daily@0x51e070` asks for a wall extension when more than 15..19 are without it, hence "inside the wall" (likely). +788h: `town_tower_change@0x524b70`, types 48..51.

### Which dice are already cast when you load a save
*hidden rule; sure; known: loans: [P3Modding](https://p3modding.github.io/towns/money-lender.html); the rest nothing found*

`sched_run_trial@0x4e5b84`: rolls at 0x4e5d9c..dd1, delay ((due & 7) + 8) days, bribes 0x4e5e20..64, `cmp 4E20h` (20,001 of 32,768); fines 2..80 per mille of max(value, 5,000). `town_bank_decide_default@0x51d270`. `sched_freeze_step@0x4e45c4` seeds the generator 0x46c320 with towns[0]+14h (stock of good 4, salt), [3]+2E0h, [7]+31Ch, [9]+304h. `_srand(timeGetTime())` has two callers: 0x463240 (start) and `new_game_start@0x547f10`; none in `save_game`.

### A good trader saves you up to a tenth, but only when buying
*hidden rule; sure; known: nothing found*

`office_manager_trade@0x4ff780`: 2*(50 - skill/43) percent (0x4ff7e8..803), used in the purchase branch (0x4ff944..72), not in the sale branch (0x4ff894). The same formula in `trade_route.c` for a captain (`skills[1]`). Limit: `price_buy_amount_for_limit@0x52ec50` before the discount; for a captain the skill is passed to it as well (not followed further).

### Boarding is won by rested crews
*hidden rule; sure; known: nothing found*

`battle_unit_boarding_tick@0x61f1bf`: crew + min(cutlasses, crew); (mood + 18)/20, mood = high byte of `ship+3Eh`, 0..4; options+12h gives +2 / -2 only where the merchant's AI flags are 0; captain 100 + 6*skill/17 percent (skill is a byte). `battle_unit_wants_boarding@0x61f02f`. Sea: `convoy_move_step` 0x50238f, once in 32 ticks; yard: `yard_daily_work@0x508aa0`, +256 a day.

### What the difficulty settings really change
*hidden rule; sure; known: needs of the citizens and trade: [P3Modding](https://p3modding.github.io/towns/population/satisfaction.html); the rest nothing found*

0x6739fc = 2.2, 2.0, 1.8 (`price_set_difficulty@0x52e1a0`; `price_buy@0x52e430` never reads it); 0x672e04; 0x6736a0 and 0x6736ac; `new_game_apply_difficulty@0x54a480` (`lea ebx,[edx+edx+1]`, five slots); 0x673658 = 4, 8, 16 (`pirate_fleet_top_up@0x5144a0`); `merchant_crime_penalty@0x4f8f10` has no factor; church `12000*([0x6de52c] + 1)`. Sea battles: options+12h in 0x61f1bf, 0x620f0b, 0x6214cb, 0x5fe080 and `ship_reset@0x515750` (guns x(setting+4)/4). 0x54a480 is skipped in network games.

## Looked at and dropped

Candidates for the quirks list that did not hold or could not be settled:

- "Neglect makes guns weaker, but levels 0 and 1 are the same" (wiki, damage formula): the assembly of `battle_unit_fire_gun@0x6214cb` gives -5 % at 0, nothing at 1 and 2, then +5 % per step. The wiki's Python is wrong here; no quirk.
- A Shopkeeper can never take a town-hall contract: true (`0x5e775c` wants reliability 20, `merchant_daily@0x4f7bb0` steers it to 20 x rank), but it reads like a rule, and the guide already states it.
- Founding a town counts as two Alderman missions (`0x4ec3b9` and again in the case for kind 0): true, probably a deliberate bonus.
- The letter about a new town calls the region of Flensburg "Baltic Sea" and that of Memel "East", `StadtDaten.ini` says North Sea (2) and Baltic (3): true (fixed thresholds in `0x5e6730`), too small for an entry.
- The guild fee is taken from the order without a check (wiki): not re-checked in the assembly; a matter of trust between network players, not of play.
- The success of a loan is rolled again when the interest buttons are clicked (wiki): not re-checked; nothing visible to the player.
- An AI merchant's house can be put up for auction by clicking an own house first (forum tip): not proven. `op_building_auction_at@0x53d190` searches the buildings of the merchant named in the order; how the menu would name the other one was not found.
- Crash of the message window when the type is switched, crash of the "patrol a route" job (forum tips): no crash seen in our recordings, no cause found in the code.
- One-town automatic routes do not start (forum tip): not reproduced, no cause looked for.
- A town index equal to the trader count is taken for a trader in the Diet (`jbe`): that index never occurs.
- The random-map generator starts its second search at 4 and so skips the hunting lodge: true (`0x5457b3`), no effect found worth an entry.
- Statistics fields that are never reset, unaligned storm table, siege ship index, wishes of the Prince: already in 109, 75, 116, 120.
