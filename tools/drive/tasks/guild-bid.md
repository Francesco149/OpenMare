# guild-bid — bid for a ship in a guild auction

start: save:ed2ded57581a

The end save of rd-guild-auction: a Lübeck guild member (merchant +0x468 bit 9) on 1 Sep 1345, one ship left (the
crayer Taggart), money ~13k. AI merchants auction ships too (the guild's Auctions page lists the next auction; the
Auction hall opens the day before — economy-records.md "The guild and a ship auction": the auction is a scheduler event
type 10 in `[0x6dd73c]`). Fast-forward until an auction is announced in a guild you can reach (Lübeck's first; read
the list in other towns' guilds only if Lübeck has none for a long time — membership is per town), enter the Auction
hall on the day, bid (the guide: "Bid more"), and win or be outbid. Money: a loan at the lender if needed (DRIVER.md).

steps:
- ticking == 1
forbid:
- money < 0

Name: where an AI auction appears (the event record: type, ship, town, due), the bidding UI (texts verbatim, the
current-bid field in memory), the outcome (the ship's owner → the player, status, money). Predicates "auction
announced", "bidding", "ship won". If no auction appears within ~3 game months, report what the Auctions page showed
— a valid result. Save IN GAME at the end, `rd endsave`.
