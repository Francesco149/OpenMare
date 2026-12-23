# Cut, hidden and left behind

Read in the files of the English GOG version; the pictures come from running games unless noted. "Nobody opens it" means that every reference in the program, its libraries and its scripts was searched. We looked for earlier reports on the web and found none, but that search was short: if you knew one of these, tell us and we will link you.

## The developers' debug window is still there, and it works
tag: hidden
pic: x-debug-window.png, x-debug-merchant.png

The game you bought contains a second window: **"Patrizier 2 Debug Window"**, with a German menu, 29 pages of live tables and four dialogs. Nothing in the game opens it, no key, no switch, no setting. The function that creates it is there, but nobody calls it any more. We called it by hand in a running game, and it came up and worked.

It shows what the game never tells: population and mood of every town by class, stock, consumption and production of the whole Hanse, pirate nests with their ships and crews, all convoys, the town treasuries, your reputation split into its parts, and the queue of coming events. A dialog leafs through all merchants with their cash, ships and businesses. One page is called "Daniels Tabelle", Daniel's table: the best goods to carry from one town to every other.

For those who want to try: start OpenMare with `openmare-standalone.exe --debug-window` and the window opens beside your game (Ctrl+Shift+D brings it back after closing). In the original exe, `0x4103d0` builds the object and `0x4105d0` opens the window.

## Its cheat menu: fire, plague, siege, Alderman at a click
tag: hidden
pic: x-debug-fire.jpg

The menu "Einstellungen" of that window acts on the selected town or on you: mayor, good or lousy quality of life, fire, plague, captain in the tavern, pirate attack, siege, finish the wall, freeze the harbour, fog, treasure map, new town, Alderman, letter from the marriage broker, and more. A second menu brings five missions forward to the next day.

In our test "Feuer" set Lübeck on fire with the usual film, "Hafen einfrieren" brought ice and "Nebel" laid fog over the town, all within seconds of March 1349. "Eldermann" does not bother with an election: it writes your number into the Alderman's seat.

## Nine finished statistics pages that no button opens
tag: cut
pic: x-stats-goods.jpg, x-stats-workers.jpg

The statistics have four tabs. The program knows six; the other two are called "Debug A" and "Debug B" and have no button. Behind them are nine pages: one good in one town with stock, production, consumption, imports and exports in one chart, consumption compared between towns, and workers, sailors, ships, businesses, houses and social standing of four merchants of your choice.

They are translated, the history behind them is recorded in every game, and the charts work. One byte in memory (`0x6ce790`, from 19 to 23) makes four of them appear in the list, as in the pictures. No tester can have seen the chart with the label "producktion".

## A stone circle stands outside Edinburgh
tag: easter egg
pic: x-stone-circle.jpg

Scroll to the top of the Edinburgh map, a little left of the middle, and there is a small Stonehenge among the trees: two gates of three stones, single pillars and a fallen block around a clearing. It does nothing. The files are called `stonehedge_a` to `stonehedge_f`, spelling mistake included.

Only Edinburgh has the whole ring. Some of the stones also stand near London, Scarborough, Bergen, Novgorod, Ripen, Torun and Bremen, and at three of the four pirate hideouts. (Standard map; the picture is drawn from the map file, not taken in play.)

## The snowman that nobody ever built
tag: cut
pic: x-snowman.png

Hat, carrot nose, stick arms and a shadow, 34 by 34 pixels. The snowman is the last of the 923 map tiles, so probably the last one added, and the game loads it every time you enter a town. But it stands on no map, and no code puts it there in winter.

## The wild boar and her piglets
tag: cut
pic: x-wild-boar.jpg

Bear, fox, hare and deer live in the woods around the towns. A fifth animal was drawn: a boar with her piglets, the whole family in one picture, animated for several directions, with its shadows. Only the small file is missing that tells the game how to cut the sheet into frames. Without it the game does not know the animal.

## The Prince's squire is a sheet of numbers
tag: cut
pic: x-squire.png

When a prince besieges a town he can be seen in the field himself. He was to have a squire (*Knappe*) with him, and the squire's code is finished: he can be created, walks, chooses a target and counts among the troops. Nobody drew him. His picture is still the test sheet of the animation, white with "3.1.10", "3.3.8", "3.2.8". The game loads it with the other figures and never sends him out.

## The banquet hidden in sound.cp0
tag: disguise
pic: x-banquet.jpg

`sound.cp0`, 14 MB in the game's folder, is no sound. It is a Bink film under a false name: 30 seconds, trumpeters above a river valley, then a table full of merchants who raise their cups to you. It plays when **you** are elected Alderman, in the player that also shows the intro. To watch it without the election, copy the file and rename the copy to `.bik`.

## The treasure film is one frame long
tag: cut
pic: x-treasure.jpg

Most great moments have a short film. For a treasure the list names `Schatz_Gefunden.sks`, which does not exist. What exists is `schatz.sks`: 20 KB, where the others have megabytes, and exactly one frame. Its music was finished, eleven seconds, and is never played either.

## The Prince's demand: a siege you could buy off
tag: cut

Beside the game's missions lies a second folder with **107 older scripts that nothing opens**: the letters, events and campaigns of Patrizier II before the add-on, already translated to English, with a developers' note in German that explains the numbers.

One of them has no successor. Two or three times a year the local lord, "consumed by jealousy", sends a town an impossible demand. The town divides it among its traders and writes to you what your share is and when it will be collected. If enough comes together, he calms down. If not, there are three angry letters to choose from, and the army comes. The note confirms the plan: whoever has an office in the town can fulfil the demand and so avert the siege.

Another lost scene is from the campaign "The flying trader": a stranger "wearing a long black habit" waits for you in the harbour and offers his help. You could accept or refuse, and he had an answer to both.

## "What the hell, you don't have to test that!"
tag: leftover

Among the English lines spoken in the tavern one was never translated: *"Was soll denn der Scheiß, du mußt das nicht testen!"* It comes right after an excuse of the burglar and looks like a message from a programmer to the testers. No code reads that entry.

The error message for a damaged town map is still there as well, four times, without the code that printed it: *"Stadt-Datei im Arsch!!!"*, roughly "town file is buggered". And the tutorial has a description in the list of campaigns, German in the English version too, which says that it should never be possible to read this text. The author was right.

## The beekeeper's other noise
tag: easter egg

The apiary has a list of eleven sounds: buzzing, some handicraft, and a file called `furz2.wav`. *Furz* is German for fart. It lasts 0.7 seconds and is set to a volume of 10 where the buzzing has 100. A `furz1.wav` is in the archive too, used by nobody.

## It is always summer off Novgorod
tag: slip

Each town landscape has painted ground pictures for summer and four for winter. One set never loads: all others are called like `138_winter_1`, these four `137-winter_1`, with a hyphen where the underscore should be. The game looks for the right name, finds nothing and takes the summer picture. By the numbers this is the coastal landscape of Novgorod.

## A test ship from before the ships
tag: leftover
pic: x-test-ship.jpg

Three map tiles called `testschiff` show a two-masted ship with a red deck from three sides. They are scenery, like a fence or a barrel, probably made to try out how a ship looks in a harbour. The game loads them and no map uses them. Twenty older drawings of the four real types are in the archive as well.

## The command line, and a switch that is always on
tag: hidden

The game reads eight switches. `/nointro` skips the opening films, `/lowintro` plays them with another setting of the player. `/server` starts as the host of a network game and `/ip:1.2.3.4` joins one, together with `/name:"Georg"`, `/players:4` and `/password:"..."`; write these in small letters. The eighth, `/norescheck`, should skip the test of the screen modes. In the version GOG sells it is always on: GOG changed the finished program in two places so that the answer of the test is ignored. Steam sells the same program without that change, and there the switch still does something.

## A 3D engine that never draws a scene
tag: leftover

The game draws flat pictures, but its graphics library can load 3D models, put them into a "world", light them with lamps and sunlight and add fog. The game even calls "draw scene" for every picture; the call returns at once, because nobody ever creates a world. One family of functions is for "Odin meshes"; what Odin was, the files do not say. More than a third of the library is out of reach.

## Patrizier II under the hood
tag: leftover

Patrician III is Patrizier II with its add-on, and inside nobody changed the name. The start-up check looks on every drive for `p2.cd`, an error message sends you to a "P2Setup.exe" that is called P3Setup.exe here, and among the dialogs lies the registration for the beta test of the Patrizier II add-on.

For the debug window the program also carries the programmers' own names for 58 events and 133 letters. The marriage broker is *EREIGNIS_WERBER*, the suitor. New inhabitants come with *EREIGNIS_PFEFFER*, pepper, and the overland transport runs as *EREIGNIS_GEBURTSTAG*, birthday: names of older plans, most likely. Other messages are staff rules for the little people in the streets: "officials walk on one path only", "jugglers can only stand".

## Ships called Tipanic, and other small change
tag: trivia

Among the 300 names for new ships are *Tipanic*, *Unsinkable*, *Moby Dick*, *Santa Claus*, *Shania*, *The Rock* and *Ascarona*. The German list, also on board, had *Hackepeter* (minced pork) and *Bojenschreck* (terror of the buoys).

The map editor was shipped as the programmer's debug build; that is why four debug libraries of Microsoft lie in the game's folder. Its About box says 2001, its file was built on 10 October 2003, five weeks after the game. The brickworks is called "quarry" in the files, the pottery "clay pit", a mine entrance "mole". And the English credits show 16 portraits; three more people are in the archive.

# Rules nobody told you

Numbers from the program itself, not from the manual or from trying things out. One day has 256 ticks. Where the manual says otherwise, the program wins.

## The computer merchants are paid 20 % more than you
tag: trade

When a computer merchant sells to a town, the game works out the same price you would get and then credits him with **six fifths** of it. When he buys, he pays **five sixths**. Goods bought and sold at the same price would earn him 44 %. The ship's own books show the true price; only the purse gets the bonus.

His convoys also last longer: 3 hull points of wear in 128 ticks, against 32 for a ship in yours. None of this depends on the difficulty.

## Some of your rivals are kept level with you
tag: difficulty

At the start of a game a few computer merchants are marked: one for Shopkeeper, two for Trader, up to five for Patrician. The first is one from your home town. Whenever a marked rival takes his turn, the game compares his standing in the Hanse with yours. If he has half of yours or less, everything he does for his name counts 1.2 times (1.4 at Patrician). If he runs ahead, it counts less, down to 0.7. The others are left alone.

## 81 reputation makes you mayor
tag: politics

A town has 120 votes. Every councillor you bribed gives you three outright; the rest are shared among four candidates in proportion to their reputation, and no dice are rolled. Your usual opponents are four citizens whose reputation never changes: 80, 70, 65 and 59.

So you can calculate: you need a reputation of **81 without bribes, 75 with one, 67 with two, 60 with three**. If other merchants stand, the numbers shift a little. Loading the game before the election and holding it again gives the same mayor.

## The Prince besieges you by the calendar
tag: politics

He needs no reason. In a town where a player lives his patience starts at 16,383 points and falls every day, faster in a larger town. At zero he marches. For 3,000 inhabitants that is 230 days on normal, 327 on low, 153 on high. About 870 gold in presents a day would hold him off for good.

His army is worked out from the number of inhabitants and the difficulty. **Your walls and troops are not looked at**: making them stronger never brings a larger army.

## Never send the Prince one gold coin
tag: easter egg

As Lord Mayor you can send the Prince a present. Type the amount 1, and there is an answer kept for this one case: his emissary is "very angry at being insulted like this". It is not only a text. His mood drops by one full step. Two coins are no insult; they are rounded down to nothing.

## A pirate never attacks an empty ship
tag: sea

A free pirate goes through a list, and one "no" sends him away. The target must carry something. Its slowest ship must not be more than about 5 % faster than his fastest. You must be of some rank: Merchant if pirates are set to low, Trader on normal; on high nobody is spared. You must not be too strong: for each ship he takes the crew or the weapons, whichever is larger, and adds the crew again; if you have more than 10/7 of his sum, he leaves. And three waters are closed to him: the rivers at Cologne, Torun and Novgorod.

## When a town falls, only human merchants are robbed
tag: war

Besiegers who take a town empty its coffers and then go from office to office. At each door the game asks whether the owner is a computer merchant. If so, they walk on. Yours is searched, the most valuable goods first, but only goods in barrels: timber, grain, bricks and everything else that trades by the load stays.

There is a ceiling: 16 gold for each poor citizen, 32 for each wealthy and 64 for each rich one, with the money from the coffers counted in. A full town chest protects your warehouse.

## Nine points of dowry are worse than eight
tag: family

What your bride or groom brings depends on **your** fleet on the wedding day: one point for every full 200 barrels of hold in each ship. A snaikka counts nothing, a cog usually two. The spouse's own reputation, 0 to 2, is taken off. Up to 5 points you get a snaikka, for 6 a crayer, for 7 a cog, for 8 a crayer and a snaikka, for 9 only a cog again, for 10 a cog and a snaikka, from 11 a cog and a crayer. Nobody ever brings a hulk.

## A famine is about grain and nothing else
tag: towns

A town can be without meat, fish and beer for a year and there is no famine. The counter moves only on days when the last grain has been eaten: one point, one more if meat is short, one more if fish is short. Past 80 the famine is announced, after 27 to 81 days. Any grain left in the evening turns it around, eight points a day. While it lasts, selling grain earns double favour.

## Plague and fire: one town, one roll
tag: towns

Every 30 days the game picks **one** town and rolls for the plague: 1 in 100. Add 2 if less than three quarters of the streets are paved, 2 more with less than one hospital or chapel for 6,250 people. Ten days later another town is rolled for fire: 1 in 100, or 5 with less than one well for 625 people. So nobody is safe, and nobody is unlucky for long.

One detail looks like a mistake. A fire in a town with enough wells may take a building for every 300 inhabitants, in a town without them only one for every 800. The two numbers seem to be swapped.

## A ship with 70 % of its hull is as fast as a new one
tag: sea

Damage slows a ship only below about 70 %. At 30 % it has lost a fifth of its speed, and it never gets slower than that. A full hold costs 15 %. The crayer is the fastest type (693 on the game's scale), then the snaikka (635), the hulk (578) and last the cog (520): the hulk beats the cog, empty or full.

## Which dice are cast before you save
tag: chance

The random numbers behind a **trial** are drawn when the letter of accusation arrives, 8 to 15 days before the court sits. Two bribed councillors mean an acquittal, one gives 61 %, none means guilty. Whether a **debtor** will pay is settled before you hand over the money. **Harbour ice** is worked out from a few figures of the towns, one of them a town's stock of salt. Loading an older game changes none of these. Storms, plagues and fires are real dice: their generator starts from the clock and is not saved.

## Boarding is won by rested crews
tag: battle

A sailor counts one, with a cutlass two. The crew's mood counts up to four steps of 5 %: one step up for each day in port or in the yard, one down for 32 days at sea. The captain's fighting skill adds up to 90 %, more than anything else. The difficulty "sea battles" works through the mood: two steps up on low, two down on high, for human players only.

## What "difficulty" changes, exactly
tag: difficulty

**Trade:** one number. A town that has nothing of a good pays you 2.2, 2.0 or 1.8 times the base price. What you pay stays the same. **Reputation:** your deeds count 1.3, 1.0 or 0.7 times. **Needs:** contentment rises by 3, 2 or 1 a day and falls by 1, 1 or 2. **Pirates:** 1, 3 or 5 hideouts with 4, 8 or 16 ships in reserve. **Prince:** his patience runs at 0.7, 1 or 1.5 times the pace. The name of the level itself sets how many rivals are kept level with you, and how much a church will accept: 12,000 gold for each step.

## Other people's ships lie to you
quirk: 21

Click on a ship that is not yours, and the figures you see are wrong on purpose: up to about 10 % for artillery and condition, 20 % for the crew, 35 % for the load. The error depends on the ship's number in the game's list, so the same ship is always wrong by the same share, and looking again does not help.

## Bad news travels slowly, good news at once
quirk: 97

When a famine or a siege begins in a distant town, you hear of it days later. The game keeps the state of every town for the last 16 days and knows how old your news from each town is. An office or a docking ship brings fresh news. But the end of a disaster shows immediately, however far away it is: the map shows a trouble only if it was there in the old picture *and* is still there today.

