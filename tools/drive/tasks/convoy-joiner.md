# convoy-joiner — a public convoy that an AI ship joins; the arrival payment

start: save:e921011bae07

A free game, Lübeck, Councillor, 1 Jan 1346, ~642k gold, 7 ships, guild member. rd-public-convoy (ships-convoys.md "A
public convoy") formed one from the Reorganisation fleet and **no AI ship joined** in the 5-day wait; convoy +0x20 (the
arrival payment?) stayed 0 and +0x24..+0x37 stayed 0xff (perhaps the joiners' record — unvalidated). Here: form public
convoys from Lübeck with a strong lead (weapon strength ≥ 67: buy weapons at the weapon smith) to busy destinations
(read the guild's Convoys page: where do the ~15 AI public convoys go?), and wait for a joiner; try several
destinations / larger escorts on checkpoints. Also try the other side: join one of OUR ships to an AI public convoy (the
guild page / the convoy panel) and see what is paid on arrival. Keep the rest of the fleet on `rd pilot`; money ≥ 0.

Find: what admits a joiner (the AI side: which function puts an AI ship into a public convoy — `rd ram mark` / `diff`
when one joins, `show.py --xrefs` on the convoy fields), convoy +0x20 / +0x24..+0x37's meaning, the payment on arrival
(to whom, how much), any message.

steps:
- ticking == 1
forbid:
- money < 0

Name the joiner fields (`rd ram R define`), predicate "an AI ship in our public convoy". If no joiner comes in ~2 game
months of tries, say what you tried and what the AI join logic requires (read it). Save IN GAME at the end (name it
convoy-joiner), `rd endsave` as the LAST command, give the save SHA.
