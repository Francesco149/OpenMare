# The mod loader: winmm.dll for the folder of Patrician3.exe.  nix develop --command make -C loader [B=OUT_DIR]   ->  build/loader/winmm.dll
CC   := i686-w64-mingw32-gcc
CXX  := i686-w64-mingw32-g++
B    ?= ../build/loader
OBJ  := $(B)/obj
PARTS := core display host ui
# LuaJIT (MIT, third_party/luajit/COPYRIGHT): $(LUAJIT_SRC) of the flake, built for the game: interpreter and FFI, no JIT compiler
LJ   := $(B)/luajit
LJLIB := $(LJ)/src/libluajit.a
KB   := ../kb
SRC  := $(foreach p,$(PARTS),$(wildcard $(p)/*.c))
SRCX := $(foreach p,$(PARTS),$(wildcard $(p)/*.cpp))
MH   := $(wildcard third_party/minhook/src/*.c) third_party/minhook/src/hde/hde32.c
O    := $(SRC:%.c=$(OBJ)/%.o) $(SRCX:%.cpp=$(OBJ)/%.o) $(MH:%.c=$(OBJ)/%.o) $(OBJ)/winmm_exports.o $(OBJ)/host/embed.o
WARN := -Wall -Wextra -Werror
CFLAGS := -std=gnu11 -O2 -Icore -Ithird_party/minhook/include -Ithird_party/minhook/src -isystem $(LJ)/src -DLUAJIT_DISABLE_JIT -MMD
CXXFLAGS := -std=c++17 -O2 -Icore -fno-exceptions -fno-rtti -MMD
# no time stamp and a fixed base (else it follows from the output's path): the same commit gives the same bytes; the map says what of the toolchain's libraries is inside (tools/pack.py)
LDFLAGS = -shared -static -static-libgcc -static-libstdc++ -s -Wl,--kill-at -Wl,--enable-stdcall-fixup -Wl,--no-insert-timestamp -Wl,--image-base,0x6c280000 -Wl,-Map,$(B)/winmm.map
LIBS := -ladvapi32 -luser32 -lgdi32 -lws2_32

all: $(B)/winmm.dll $(B)/pictures.dat
$(B)/winmm.dll: $(O) $(OBJ)/winmm.def $(LJLIB)
	$(CXX) $(LDFLAGS) -o $@ $(O) $(OBJ)/winmm.def $(LJLIB) $(LIBS)
$(OBJ)/winmm_exports.S $(OBJ)/winmm.def &: tools/gen_winmm.py core/winmm.names
	@mkdir -p $(OBJ)
	python3 $^ $(OBJ)/winmm_exports.S $(OBJ)/winmm.def
$(OBJ)/winmm_exports.o: $(OBJ)/winmm_exports.S
	$(CC) -c -o $@ $<
$(LJLIB):
	rm -rf $(LJ) && mkdir -p $(B) && cp -r $(LUAJIT_SRC) $(LJ) && chmod -R u+w $(LJ)
	$(MAKE) -C $(LJ)/src libluajit.a HOST_CC="$(LUAJIT_HOST_CC)" CROSS=i686-w64-mingw32- TARGET_SYS=Windows BUILDMODE=static XCFLAGS="-DLUAJIT_DISABLE_JIT"
$(filter $(OBJ)/host/%,$(O)): | $(LJLIB)
$(OBJ)/sym.bin $(OBJ)/types.min.h &: tools/gen_sym.py $(KB)/names.tsv $(KB)/this.tsv $(KB)/types.h
	@mkdir -p $(OBJ)
	python3 tools/gen_sym.py $(KB) $(OBJ)
$(OBJ)/host/embed.o: host/embed.S host/lua/api.lua host/lua/game.lua host/lua/window.lua host/lua/targets.lua host/lua/rows.lua host/lua/places.lua $(OBJ)/sym.bin $(OBJ)/types.min.h
	@mkdir -p $(dir $@)
	$(CC) -c -I$(OBJ) -o $@ $<
# what display/fine.cpp enlarges pictures with: a file beside the settings.  pictures.net: `realesr-general-x4v3` of Real-ESRGAN, Copyright (c) 2021 Xintao Wang, BSD-3-Clause (weights/LICENSE-Real-ESRGAN.txt,
# goes into the zip), its numbers rounded to 16 bits by tools/pictures/export.py; origin and checksums: docs/findings/larger-pictures.md.  edges16.net: the outlines, ours (tools/pictures/train_edges.py)
$(B)/pictures.dat: display/weights/pictures.net display/weights/edges16.net
	@mkdir -p $(B)
	cat $^ > $@
$(OBJ)/third_party/%.o: third_party/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -w -c -o $@ $<
$(OBJ)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(WARN) -c -o $@ $<
$(OBJ)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(WARN) -c -o $@ $<
# the example that is a DLL, as a folder to put into openmare\mods
examples: $(B)/native-hello/native-hello.dll
$(B)/native-hello/native-hello.dll: examples/native-hello/native-hello.c host/openmare_mod.h
	@mkdir -p $(dir $@)
	cp examples/native-hello/mod.toml $(dir $@)
	$(CC) -O2 $(WARN) -shared -static-libgcc -s -Ihost -o $@ $<
# do the shaders draw what they should on this machine's Direct3D?  tests/shader_check.cpp; the SGL's formulas in C come from the port
shader-check: $(B)/shader_check.exe $(B)/pictures.dat
$(B)/shader_check.exe: tests/shader_check.cpp tests/mirror_check.h display/mirror_card.cpp display/fine.cpp display/mirror.h display/shaders.h $(wildcard ../src/p3/manual/sgl_*)
	@mkdir -p $(OBJ)/check
	for f in blit stretch fill; do $(CC) -std=gnu11 -O2 -fno-strict-aliasing -w -c -o $(OBJ)/check/$$f.o ../src/p3/manual/sgl_$$f.c || exit 1; done
	$(CXX) -std=c++17 -O2 -static -s -Icore -Idisplay -Wl,--no-insert-timestamp -o $@ tests/shader_check.cpp display/fine.cpp $(OBJ)/check/blit.o $(OBJ)/check/stretch.o $(OBJ)/check/fill.o -luuid
clean:
	rm -rf $(B)
-include $(O:.o=.d)
.PHONY: all examples shader-check clean
