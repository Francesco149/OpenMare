# Multiplayer: hot seat, network transport, player offers and shares

Network transport, hot seat, offers between players and company shares. `Patrician3.exe` and `Schnelltransfer.dll`; from
disassembly and from runs of the game with `rd`, two of them networked. Screens and coordinates: `ui-map.md`.

## Network transport (Patrician3.exe + Schnelltransfer.dll)

- All sockets live in `Schnelltransfer.dll` (game dir, WS2_32). The exe imports its `Network_*` C++ functions at IAT
  `0x66a2f0..0x66a334`: Initialize, InitializeCom, Shutdown, ShutdownCom, StartGame, StartRequestListening,
  StopRequestListening, CheckForNewClients, InitConnect, JoinServer, ConnectSettings, CloseConnect, SendMessage,
  ReceiveMessage, SearchForLanGames, GetIPAddress, GetInfoBlock, UpdateInfoBlock.
- Host: `Network_StartGame(com, name, 100, 0x4890, 0x4893)` then `StartRequestListening` and the worker thread
  `0x54a980` (AfxBeginThread). The port numbers reach the wire byte-swapped: the host listens on **TCP 36936**
  (`0x9048`) and **UDP 37704** (`0x9348`), on 0.0.0.0 (seen with `ss`).
- Worker `net_thread_main@0x54a980`, by the state dword at `+0x2c`: `0` = in a session (`net_server_accept@0x54b500` accepts clients, then receive /
  send); `-1` = browsing (every 5000 ms of game frame time `Network_SearchForLanGames(.., 6000, &count, 0x4893)`);
  other = joining (`0x54ae50`: InitConnect, JoinServer, ConnectSettings). Outgoing operations: `op_submit@0x54aa70` (spins with
  `Sleep(1)` at 52 pending).

**Random numbers**: each machine has a stream of its own; what the world needs is drawn by slot 0 and sent as an operation ([town-scrolling.md](town-scrolling.md) "Zoom and the random numbers").

## Playing two sides on one machine

The bunker sandbox shares the host network (`--share-net`), so two `rd` sessions there are two players:

1. Host: Multiplayer → Network → Create game → settings OK. The lobby prints the host's IP address.
2. Client: Multiplayer → **Internet** → Join game → **click the address field**, type the IP, OK. (Typing without the
   click gives "IP-address Invalid".) LAN → Join → Search found no game (cause not looked into).
3. A session only runs while it is stepped: keep the other one stepping in a background loop
   (`rd play OTHER ".20"` repeatedly) whenever one of them plays.
4. Client fills name / home town → Use → Ready. Host clicks the markers of the unused slots to "not available";
   only then is Start enabled.

Reached: both sides loaded the game (host Luebeck, client Rostock), chat in the lobby and in game (Enter) arrived on the
other side, both clocks showed the same `tick`. Stop both sessions afterwards: the host listens on the LAN.

## Open: a replayable network scenario

The movie holds only inputs. Packets and their arrival frames come from the other process, so `rd verify` / corpus
replay cannot reproduce a network run, and none is filed. To build it: hook the `Network_*` imports in rhost, log every
return value and filled buffer with its frame while recording, and feed them back on replay (no socket, no second
process, one side per scenario). Pin `Network_GetIPAddress` too: the lobby draws the host's address, so frame hashes
differ per host.

## Hot seat

- One human per turn; "End turn" replaces fast forward. All turns of a round = one game day; who goes first changes
  from day to day (read `me`). `ticking` is 0 while a player has the turn.
- Lobby: up to 8 traders. The same home town for two humans is allowed, and is what makes offers possible: "Send
  offer" needs the other human listed in the town's "Competition" building (greyed for AI traders).
- Loading a multiplayer save: Multiplayer → Hotseat → Load game. The lobby then has **Trader list**: a further human
  takes over an AI merchant (name, town, ships, money).

## Player offers

Competition → pick the human → Send offer → Offer: gold, a good from your office in that town, or one of your ships,
against an amount of gold (+ counts up while held, about 1 per 4 ticks). The other player finds "Offer" under F7 →
Personal letters (Accept / Reject); the sender keeps a "Memo" copy with **Take back**. Accepting moves gold / ship at
once.

## Company shares (money lender)

Each lot is a scheduler record of type 24, handler `0x4e8804`.

- Record payload (offsets in the 24-byte record): `+16` company (merchant index), `+17` holder (`0xff` = the market),
  `+18` percent, `+19` percent listed for sale.
- Sell shares lists what the lender will take now (`0x4d9620`): for your own company
  `5 * ((bits(float(tick >> 10) / 1987.0) & 0xF) / 3)` percent, capped at 25 and at (owned − 55). It changes every
  4 days and is 0 for some of them ("Nobody is interested").
- Selling creates a record with `+17 = 0xff`; the handler sets `+19` after 21..42 days (measured 35).
  Then Buy shares (`0x4d9320`) lists it for every human, the seller included (buy back).
- Dividend: on four fixed days a year (table `0x672d78`) the company pays the holder `growth * percent / 400`, growth being the rise
  of its value (`merchant+0x46c`) since the last payment (kept at record `+12`). A company without the money gets a debt record instead.
