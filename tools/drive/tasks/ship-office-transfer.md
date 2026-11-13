# ship-office-transfer — goods Office (Kontor) → ship → Office, and a purchase limited by money

start: fresh

New Single Game with the defaults (DRIVER.md: wait ~300 ticks after Start before checkpoints). Buy a few barrels of a
cheap good into the Office (Space trade window). Then select the ship (Tab) and open the trade window with the ship
selected (the dock crane: guide §3/§7, "office-ship transfer"): move goods from the Office onto the ship, then move
some back. Finally try to BUY MORE than you can pay for (Max on an expensive good, e.g. cloth or wine, onto the ship)
and record what the game does (clamps the amount? refuses?).

steps:
- ticking == 1
- ship_cargo0 >= 0 and money < 30000          # something bought
forbid:
- money < 0

Write the steps you can prove as extra predicates in your report: "office stock of good G fell by N and the ship's
cargo of G rose by N" (name the ship cargo array: ships-convoys.md, SHIPS +4 stride 0x180; `ship_cargo0`), and the
affordability case ("money after the Max purchase < price of one more unit"). Record the transfer UI (which tab /
buttons move ship ↔ office, coordinates) in your report.
