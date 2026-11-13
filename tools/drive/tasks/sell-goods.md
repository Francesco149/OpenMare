# sell-goods — buy, then sell back, in Lübeck's trade window (settles which merchant field is buy / sale turnover)

start: fresh

New Single Game with the defaults (DRIVER.md facts: Single Game, Start; wait ~300 ticks after Start before any
checkpoint). Open the trade window (Space), buy some barrels of a good into the Office, then SELL them back to the
town with the sell-price buttons. Use SALT (good 4: office stock `s32(my_office + 4 + 4*4)`, 200 units per barrel). Use the 1 / 5 / 50 / Max quantity buttons at least once each.

steps:
- ticking == 1
- s32(my_office + 20) >= 1000   # at least 5 barrels of salt bought into the office
- s32(my_office + 20) == 0      # all sold back
forbid:
- money < 0

Find and name (report address, type, how validated): the merchant's SALE turnover field and whether +0x4a0 is buy or
sale turnover (docs/findings/economy-records.md "Correction candidate"); the price the town pays per unit as shown;
whether selling moves the per-town favour float (merchant +0x124 + town*12). Record any new UI elements with game
coordinates.
