# tests/Makefile — HOST gcc + ASan + UBSan unit tests.
#
# Mirrors openrecet/tests/Makefile's shape (same author, same habits).
# Production code (src/*.c) is Win32-heavy; this runner uses a tiny
# Win32 shim (tests/host_inc/ + tests/host_compat.c) so the same .c
# files compile + run on Linux under sanitizers without source changes.
#
# Run with:
#   nix develop -c make -C tests run
#
# (Or `nix develop -c make -C tests` for just the build.)
#
# To wipe build artefacts:
#   nix develop -c make -C tests clean

CC      ?= gcc
SAN     := -fsanitize=address,undefined -fno-sanitize-recover=all \
           -fno-omit-frame-pointer
CFLAGS  := -std=gnu11 -g -O1 -Wall -Wextra -Wno-unused-parameter \
           -I host_inc -I ../src -I . \
           -DOPENMARE_ROOT=\"$(abspath ..)\" \
           $(SAN) -MMD -MP
LDFLAGS := $(SAN)

# Each test executable is one self-contained test_*.c with its own main()
# linked against the production .c files it exercises.  Add a new test by
# appending its object list + an OUT_* binary below and adding it to
# TEST_BINS; `run` runs them all and stops on the first failure.

# --- test: glcfg (needs the Win32 host shim) ---
OBJS_GLCFG  := build/glcfg.o build/test_glcfg.o build/host_compat.o
OUT_GLCFG   := build/run_glcfg

# --- test: anchor_trace (pure C, no shim) ---
OBJS_ANCHOR := build/anchor_trace.o build/test_anchor_trace.o
OUT_ANCHOR  := build/run_anchor

# --- test: view (needs the Win32 host shim for RECT/SetRectEmpty) ---
OBJS_VIEW   := build/view.o build/test_view.o build/host_compat.o
OUT_VIEW    := build/run_view

# --- test: menu_scene (the Inc-3 scene model, on top of view.c) ---
OBJS_MENUSCENE := build/menu_scene.o build/view.o build/test_menu_scene.o build/host_compat.o
OUT_MENUSCENE  := build/run_menu_scene

# --- test: town (the .town iso terrain-grid parser, pure C) ---
OBJS_TOWN   := build/town.o build/test_town.o
OUT_TOWN    := build/run_town

# --- test: townrec (the .spawn/.nodes record-list parsers, pure C) ---
OBJS_TOWNREC := build/townrec.o build/test_townrec.o
OUT_TOWNREC  := build/run_townrec

# --- test: world (the FUN_0058eb30 world-load core, pure C) ---
OBJS_WORLD  := build/world.o build/town.o build/townrec.o build/test_world.o
OUT_WORLD   := build/run_world

# --- test: navmap (the FUN_00444d30 sea-nav .dat loader, pure C) ---
OBJS_NAVMAP := build/navmap.o build/test_navmap.o
OUT_NAVMAP  := build/run_navmap

# --- test: tow (the FUN_004f9770 .tow town-square parser, pure C) ---
OBJS_TOW    := build/tow.o build/test_tow.o
OUT_TOW     := build/run_tow

# --- test: worldcam (the FUN_0058eb30 camera/scroll tail, pure C) ---
OBJS_WORLDCAM := build/worldcam.o build/test_worldcam.o
OUT_WORLDCAM  := build/run_worldcam

# --- test: input_segtrace (the port-side segtrace replay core, pure C) ---
OBJS_SEGTRACE := build/input_segtrace.o build/test_input_segtrace.o
OUT_SEGTRACE  := build/run_input_segtrace

# --- test: creature (the FUN_00558770 .lcr sprite parser, pure C) ---
OBJS_CREATURE := build/creature.o build/test_creature.o
OUT_CREATURE  := build/run_creature

# --- test: worldsim_obj (the pm64 C30C building-cell render geometry, pure C) ---
OBJS_WORLDSIMOBJ := build/test_worldsim_obj.o
OUT_WORLDSIMOBJ  := build/run_worldsim_obj

# --- test: worldtick (M3 FUN_00546620 accumulator + FUN_00530e80 catch-up loop, pure C) ---
OBJS_WORLDTICK := build/worldtick.o build/test_worldtick.o
OUT_WORLDTICK  := build/run_worldtick

# --- test: ships (M3 SHIPS at-sea core: storms/movement/order-list +
#     cargo/load slice; links economy.o for the shared ware-unit table) ---
OBJS_SHIPS := build/ships.o build/economy.o build/test_ships.o
OUT_SHIPS  := build/run_ships

# --- test: economy (M3 town trade-price model: sell/buy price curves, pure C) ---
OBJS_ECONOMY := build/economy.o build/test_economy.o
OUT_ECONOMY  := build/run_economy

# --- test: office (M3 Kontor directory lookup: the per-town office-chain read
#     path of FUN_005308a0, quirk #89, pure C) ---
OBJS_OFFICE := build/office.o build/test_office.o
OUT_OFFICE  := build/run_office

# --- test: trade_op (M3 buy/sell transaction; composes ships + economy) ---
OBJS_TRADEOP := build/trade_op.o build/ships.o build/economy.o build/test_trade_op.o
OUT_TRADEOP  := build/run_trade_op

# --- test: trade_book (M3 town-side sale/purchase bookkeeping FUN_004f8690/
#     004f8840; round-trips through trade_op via the record_* adapters) ---
OBJS_TRADEBOOK := build/trade_book.o build/trade_op.o build/ships.o \
                  build/economy.o build/test_trade_book.o
OUT_TRADEBOOK  := build/run_trade_book

# --- test: op_queue (M3 synced-op transport + dispatch; routes into trade_op
#     + warehouse + outfitting) ---
OBJS_OPQUEUE := build/op_queue.o build/trade_op.o build/warehouse.o \
                build/outfitting.o build/ships.o build/economy.o \
                build/test_op_queue.o
OUT_OPQUEUE  := build/run_op_queue

# --- test: trade_window (M3 CTradeParchment op-origination; block C of
#     FUN_004a8cf0; builds the op op_queue then dispatches) ---
OBJS_TRADEWIN := build/trade_window.o build/op_queue.o build/trade_op.o \
                 build/warehouse.o build/outfitting.o build/ships.o \
                 build/economy.o build/test_trade_window.o
OUT_TRADEWIN  := build/run_trade_window

# --- test: warehouse (M3 ship/convoy<->office cargo transfer; the SECOND op
#     family, quirk #84; routes through op_queue dispatch) ---
OBJS_WAREHOUSE := build/warehouse.o build/op_queue.o build/trade_op.o \
                  build/outfitting.o build/ships.o build/economy.o \
                  build/test_warehouse.o
OUT_WAREHOUSE  := build/run_warehouse

# --- test: outfitting (M3 ship OUTFITTING transfer; opcode 9, the warehouse
#     family's THIRD op, quirk #85; fittings + aux vs the office inventory) ---
OBJS_OUTFITTING := build/outfitting.o build/op_queue.o build/trade_op.o \
                   build/warehouse.o build/ships.o build/economy.o \
                   build/test_outfitting.o
OUT_OUTFITTING  := build/run_outfitting

# --- test: savegame (M3 save/.rou container codec: the FUN_006387e0 bitstream
#     LZSS decompressor, quirk #90; pure C) ---
OBJS_SAVEGAME := build/savegame.o build/test_savegame.o
OUT_SAVEGAME  := build/run_savegame

# --- test: worldsave (M3 .pat state deserializers: the GAME_WORLD block
#     FUN_0052fb60 + town-record subtree, and the SHIPS block FUN_00504230
#     [ships/convoys/fleets; links ships.o for the reweigh tables];
#     decompresses the shipped mission fixtures in-process via savegame.o) ---
OBJS_WORLDSAVE := build/worldsave.o build/savegame.o build/economy.o \
                  build/ships.o \
                  build/test_worldsave.o
OUT_WORLDSAVE  := build/run_worldsave

# --- test: worldstate (M3 save-state -> runtime-model adapter: maps the
#     worldsave byte images onto gameworld_t/ships_t/econ views and runs
#     the ported trade ops against the loaded missav\1.pat economy) ---
OBJS_WORLDSTATE := build/worldstate.o build/worldsave.o build/savegame.o \
                   build/worldtick.o build/trade_op.o build/economy.o \
                   build/ships.o build/mtrack.o build/op_queue.o \
                   build/warehouse.o build/outfitting.o build/test_worldstate.o
OUT_WORLDSTATE  := build/run_worldstate

# --- test: econ_tick (M3 daily/weekly/monthly town+office economic tick,
#     FUN_005315c0 cluster; synthetic byte-exact + a live day over the
#     loaded missav\1.pat economy — links the full worldstate chain) ---
OBJS_ECONTICK := build/econ_tick.o build/worldtick.o build/worldstate.o \
                 build/worldsave.o build/savegame.o build/trade_op.o \
                 build/economy.o build/ships.o build/mtrack.o \
                 build/test_econ_tick.o
OUT_ECONTICK  := build/run_econ_tick

# --- test: mtrack (M3 daily merchant office-presence tracker, FUN_00535450 +
#     FUN_00535630; synthetic byte-exact + a few days over the loaded
#     missav\1.pat tracker state — links the full worldstate chain) ---
OBJS_MTRACK := build/mtrack.o build/worldtick.o build/worldstate.o \
               build/worldsave.o build/savegame.o build/trade_op.o \
               build/economy.o build/ships.o build/test_mtrack.o
OUT_MTRACK  := build/run_mtrack

# --- test: stats (the daily statistics roll, FUN_0054de90; synthetic world + fake heap) ---
OBJS_STATS := build/stats.o build/worldtick.o build/test_stats.o
OUT_STATS  := build/run_stats

# --- test: career (the Hanse score FUN_004f73d0, the held Alderman mission FUN_004ec694; synthetic world) ---
OBJS_CAREER := build/career.o build/economy.o build/test_career.o
OUT_CAREER  := build/run_career

# --- test: worldwrite (the save writer FUN_00549cc0 / FUN_0054d870 over retail-layout memory; synthetic + a read ->
#     write round trip of retail-written saves through an arena adapter) ---
OBJS_WORLDWRITE := build/worldwrite.o build/worldsave.o build/savegame.o build/economy.o build/ships.o \
                   build/test_worldwrite.o
OUT_WORLDWRITE  := build/run_worldwrite

TEST_BINS := $(OUT_GLCFG) $(OUT_ANCHOR) $(OUT_VIEW) $(OUT_MENUSCENE) \
             $(OUT_TOWN) $(OUT_TOWNREC) $(OUT_WORLD) $(OUT_NAVMAP) $(OUT_TOW) \
             $(OUT_WORLDCAM) $(OUT_SEGTRACE) $(OUT_CREATURE) $(OUT_WORLDSIMOBJ) \
             $(OUT_WORLDTICK) $(OUT_SHIPS) $(OUT_ECONOMY) $(OUT_OFFICE) \
             $(OUT_TRADEOP) $(OUT_TRADEBOOK) $(OUT_OPQUEUE) $(OUT_TRADEWIN) \
             $(OUT_WAREHOUSE) $(OUT_OUTFITTING) $(OUT_SAVEGAME) $(OUT_WORLDSAVE) \
             $(OUT_WORLDSTATE) $(OUT_ECONTICK) $(OUT_MTRACK) $(OUT_STATS) \
             $(OUT_WORLDWRITE) $(OUT_CAREER)
DEPS := $(OBJS_GLCFG:.o=.d) $(OBJS_ANCHOR:.o=.d) $(OBJS_VIEW:.o=.d) \
        $(OBJS_MENUSCENE:.o=.d) $(OBJS_TOWN:.o=.d) $(OBJS_TOWNREC:.o=.d) \
        $(OBJS_WORLD:.o=.d) $(OBJS_NAVMAP:.o=.d) $(OBJS_TOW:.o=.d) \
        $(OBJS_WORLDCAM:.o=.d) $(OBJS_SEGTRACE:.o=.d) $(OBJS_CREATURE:.o=.d) \
        $(OBJS_WORLDSIMOBJ:.o=.d) $(OBJS_WORLDTICK:.o=.d) $(OBJS_SHIPS:.o=.d) \
        $(OBJS_ECONOMY:.o=.d) $(OBJS_OFFICE:.o=.d) $(OBJS_TRADEOP:.o=.d) \
        $(OBJS_TRADEBOOK:.o=.d) $(OBJS_OPQUEUE:.o=.d) $(OBJS_TRADEWIN:.o=.d) \
        $(OBJS_WAREHOUSE:.o=.d) $(OBJS_OUTFITTING:.o=.d) $(OBJS_SAVEGAME:.o=.d) \
        $(OBJS_WORLDSAVE:.o=.d) $(OBJS_WORLDSTATE:.o=.d) $(OBJS_ECONTICK:.o=.d) \
        $(OBJS_MTRACK:.o=.d) $(OBJS_STATS:.o=.d) $(OBJS_WORLDWRITE:.o=.d) $(OBJS_CAREER:.o=.d)

.PHONY: all run clean fixtures ww-fixtures
all: $(TEST_BINS)

run: $(TEST_BINS)
	@for t in $(TEST_BINS); do echo "== $$t =="; ./$$t || exit $$?; done

# Regenerate the extracted-asset test fixtures from the user's GOG CPR.
# These are game bytes (gitignored — see .gitignore); the test_town /
# test_townrec real-fixture blocks skip when they're absent, so this is
# opt-in. Reproducible: all three come straight out of p2arch0_eng.cpr by
# path (the town 0.* triplet — terrain grid + spawn + nodes — for town 0).
TOWN_FIXTURES := fixtures/town/0.town fixtures/town/0.spawn fixtures/town/0.nodes
$(TOWN_FIXTURES): fixtures/town/0.%:
	@mkdir -p $(dir $@) build/_fixtmp
	python3 ../tools/extract/cpr.py extract ../vendor/original/p2arch0_eng.cpr \
		-o build/_fixtmp --pattern '*/0.$*'
	cp build/_fixtmp/iso/towns/0.$* $@
	@rm -rf build/_fixtmp
	@echo "wrote $@"

# The sea-nav map triplet (test_navmap real-fixture block). Same opt-in /
# gitignored convention; all three come straight out of p2arch0_eng.cpr's
# navdata\ by name. The base scenario navmap (the "Navmap0" INI section).
NAVMAP_FIXTURES := fixtures/navmap/nav_matrix.dat fixtures/navmap/nav_vec.dat \
                   fixtures/navmap/matrix_int.dat
$(NAVMAP_FIXTURES): fixtures/navmap/%.dat:
	@mkdir -p $(dir $@) build/_fixtmp
	python3 ../tools/extract/cpr.py extract ../vendor/original/p2arch0_eng.cpr \
		-o build/_fixtmp --pattern '*$*.dat'
	cp build/_fixtmp/navdata/$*.dat $@
	@rm -rf build/_fixtmp
	@echo "wrote $@"

# The town-square layout (test_tow real-fixture block). stadtplatz00.tow is
# the town-0 square; straight out of p2arch0_eng.cpr by path. Same opt-in /
# gitignored convention.
TOW_FIXTURES := fixtures/tow/stadtplatz00.tow
$(TOW_FIXTURES): fixtures/tow/%.tow:
	@mkdir -p $(dir $@) build/_fixtmp
	python3 ../tools/extract/cpr.py extract ../vendor/original/p2arch0_eng.cpr \
		-o build/_fixtmp --pattern '*$*.tow'
	cp build/_fixtmp/iso/towns/$*.tow $@
	@rm -rf build/_fixtmp
	@echo "wrote $@"

# The creature sprites (test_creature real-fixture block). markt = a market
# building (type 5), armbrust = a crossbowman NPC (type 10); straight out of
# p2arch0_eng.cpr's iso\lcr\ by name. Same opt-in / gitignored convention.
LCR_FIXTURES := fixtures/lcr/markt.lcr fixtures/lcr/armbrust.lcr
$(LCR_FIXTURES): fixtures/lcr/%.lcr:
	@mkdir -p $(dir $@) build/_fixtmp
	python3 ../tools/extract/cpr.py extract ../vendor/original/p2arch0_eng.cpr \
		-o build/_fixtmp --pattern '*lcr/$*.lcr'
	cp build/_fixtmp/iso/lcr/$*.lcr $@
	@rm -rf build/_fixtmp
	@echo "wrote $@"

# The shipped mission-save members (test_savegame real-fixture block): the
# compressed .pat main-state + .pst second-half pair, straight out of
# p2arch0_eng.cpr's missav\ by name (a fresh game generates its economy from
# RNG, so these ready-made scenarios are the only deterministic save fixtures).
# Same opt-in / gitignored convention.
SAVEGAME_FIXTURES := fixtures/savegame/1.pat fixtures/savegame/2.pat \
                     fixtures/savegame/7.pat fixtures/savegame/Tut0.pst
$(SAVEGAME_FIXTURES): fixtures/savegame/%:
	@mkdir -p $(dir $@) build/_fixtmp
	python3 ../tools/extract/cpr.py extract ../vendor/original/p2arch0_eng.cpr \
		-o build/_fixtmp --pattern '*missav/$*'
	cp build/_fixtmp/missav/$* $@
	@rm -rf build/_fixtmp
	@echo "wrote $@"

# The retail autosave from the live GOG install — the only v0xb .pst
# source (retail 1.51 writes v0xb; the shipped tutorial members are v8).
# Optional: skipped when no autosave exists; its test is content-agnostic
# (an autosave changes whenever retail runs).
AUTOSAVE_FIXTURES := fixtures/savegame/AUTO.pst fixtures/savegame/AUTO.pat
$(AUTOSAVE_FIXTURES): fixtures/savegame/AUTO.%:
	@mkdir -p $(dir $@)
	@if [ -f "$${OPENMARE_GAME_DIR:-/mnt/c/GOG Games/Patrician 3}/save/Ein/AUTO.$*" ]; then \
		cp "$${OPENMARE_GAME_DIR:-/mnt/c/GOG Games/Patrician 3}/save/Ein/AUTO.$*" $@; \
		echo "wrote $@"; \
	else \
		echo "(no retail autosave found — $@ skipped)"; \
	fi

# Aggregate, defined after all *_FIXTURES vars so the prerequisite list is
# fully expanded at parse time (GNU make expands rule prerequisites as it
# reads each rule — listing the vars before they exist would silently drop
# them, which is why this lives at the foot of the fixtures block).
# Retail-written saves for test_worldwrite's round trip: every .pat/.pst on the scenario corpus's save disks
# (tests/scenarios/_saves — user data, gitignored like every fixture), named <disk hash>-<save name>.
WW_SAVES_SRC ?= scenarios/_saves
ww-fixtures:
	@mkdir -p fixtures/savegame/ww
	@for t in $(WW_SAVES_SRC)/*.disk.tgz; do \
		[ -f "$$t" ] || continue; h=$$(basename $$t | cut -c1-12); \
		tar xzf $$t -C fixtures/savegame/ww --wildcards 'save/*/*.pat' 'save/*/*.pst' \
			--transform "s|.*/|$$h-|" 2>/dev/null || true; \
	done; echo "fixtures/savegame/ww: $$(ls fixtures/savegame/ww | wc -l) files"

fixtures: ww-fixtures $(TOWN_FIXTURES) $(NAVMAP_FIXTURES) $(TOW_FIXTURES) $(LCR_FIXTURES) \
          $(SAVEGAME_FIXTURES) $(AUTOSAVE_FIXTURES)

# Force ASan to fail loudly on any leak (mirrors openrecet).  abort_on_error
# turns leaks/UB into SIGABRT instead of "warning + exit 0" — CI-friendly.
# Override with `ASAN_OPTIONS=... make -C tests run` if you need the
# softer default.
run: export ASAN_OPTIONS  := abort_on_error=1:detect_leaks=1:strict_string_checks=1
run: export UBSAN_OPTIONS := abort_on_error=1:print_stacktrace=1

build/%.o: ../src/%.c | build
	$(CC) $(CFLAGS) -c -o $@ $<

build/%.o: %.c | build
	$(CC) $(CFLAGS) -c -o $@ $<

$(OUT_GLCFG): $(OBJS_GLCFG)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_GLCFG) -lm

$(OUT_ANCHOR): $(OBJS_ANCHOR)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_ANCHOR) -lm

$(OUT_VIEW): $(OBJS_VIEW)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_VIEW) -lm

$(OUT_MENUSCENE): $(OBJS_MENUSCENE)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_MENUSCENE) -lm

$(OUT_TOWN): $(OBJS_TOWN)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_TOWN) -lm

$(OUT_TOWNREC): $(OBJS_TOWNREC)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_TOWNREC) -lm

$(OUT_WORLD): $(OBJS_WORLD)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_WORLD) -lm

$(OUT_NAVMAP): $(OBJS_NAVMAP)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_NAVMAP) -lm

$(OUT_TOW): $(OBJS_TOW)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_TOW) -lm

$(OUT_WORLDCAM): $(OBJS_WORLDCAM)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_WORLDCAM) -lm

$(OUT_SEGTRACE): $(OBJS_SEGTRACE)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_SEGTRACE) -lm

$(OUT_CREATURE): $(OBJS_CREATURE)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_CREATURE) -lm

$(OUT_WORLDSIMOBJ): $(OBJS_WORLDSIMOBJ)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_WORLDSIMOBJ) -lm

$(OUT_WORLDTICK): $(OBJS_WORLDTICK)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_WORLDTICK) -lm

$(OUT_SHIPS): $(OBJS_SHIPS)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_SHIPS) -lm

$(OUT_ECONOMY): $(OBJS_ECONOMY)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_ECONOMY) -lm

$(OUT_OFFICE): $(OBJS_OFFICE)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_OFFICE) -lm

$(OUT_TRADEOP): $(OBJS_TRADEOP)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_TRADEOP) -lm

$(OUT_TRADEBOOK): $(OBJS_TRADEBOOK)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_TRADEBOOK) -lm

$(OUT_OPQUEUE): $(OBJS_OPQUEUE)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_OPQUEUE) -lm

$(OUT_TRADEWIN): $(OBJS_TRADEWIN)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_TRADEWIN) -lm

$(OUT_WAREHOUSE): $(OBJS_WAREHOUSE)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_WAREHOUSE) -lm

$(OUT_OUTFITTING): $(OBJS_OUTFITTING)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_OUTFITTING) -lm

$(OUT_SAVEGAME): $(OBJS_SAVEGAME)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_SAVEGAME) -lm

$(OUT_WORLDSAVE): $(OBJS_WORLDSAVE)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_WORLDSAVE) -lm

$(OUT_WORLDSTATE): $(OBJS_WORLDSTATE)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_WORLDSTATE) -lm

$(OUT_ECONTICK): $(OBJS_ECONTICK)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_ECONTICK) -lm

$(OUT_MTRACK): $(OBJS_MTRACK)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_MTRACK) -lm

$(OUT_STATS): $(OBJS_STATS)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_STATS) -lm

$(OUT_CAREER): $(OBJS_CAREER)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_CAREER) -lm

$(OUT_WORLDWRITE): $(OBJS_WORLDWRITE)
	$(CC) $(LDFLAGS) -o $@ $(OBJS_WORLDWRITE) -lm

build:
	@mkdir -p $@

clean:
	rm -rf build

-include $(DEPS)
