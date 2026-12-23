# The mod loader: winmm.dll for the folder of Patrician3.exe.  nix develop --command make -C loader [B=OUT_DIR]   ->  build/loader/winmm.dll
CC   := i686-w64-mingw32-gcc
CXX  := i686-w64-mingw32-g++
B    ?= ../build/loader
OBJ  := $(B)/obj
PARTS := core display host ui
SRC  := $(foreach p,$(PARTS),$(wildcard $(p)/*.c))
SRCX := $(foreach p,$(PARTS),$(wildcard $(p)/*.cpp))
MH   := $(wildcard third_party/minhook/src/*.c) third_party/minhook/src/hde/hde32.c
O    := $(SRC:%.c=$(OBJ)/%.o) $(SRCX:%.cpp=$(OBJ)/%.o) $(MH:%.c=$(OBJ)/%.o) $(OBJ)/winmm_exports.o
WARN := -Wall -Wextra -Werror
CFLAGS := -std=gnu11 -O2 -Icore -Ithird_party/minhook/include -MMD
CXXFLAGS := -std=c++17 -O2 -Icore -fno-exceptions -fno-rtti -MMD
LDFLAGS := -shared -static -static-libgcc -static-libstdc++ -s -Wl,--kill-at -Wl,--enable-stdcall-fixup
LIBS := -luser32 -lgdi32

all: $(B)/winmm.dll
$(B)/winmm.dll: $(O) $(OBJ)/winmm.def
	$(CXX) $(LDFLAGS) -o $@ $(O) $(OBJ)/winmm.def $(LIBS)
$(OBJ)/winmm_exports.S $(OBJ)/winmm.def &: tools/gen_winmm.py core/winmm.names
	@mkdir -p $(OBJ)
	python3 $^ $(OBJ)/winmm_exports.S $(OBJ)/winmm.def
$(OBJ)/winmm_exports.o: $(OBJ)/winmm_exports.S
	$(CC) -c -o $@ $<
$(OBJ)/third_party/%.o: third_party/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -w -c -o $@ $<
$(OBJ)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(WARN) -c -o $@ $<
$(OBJ)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(WARN) -c -o $@ $<
clean:
	rm -rf $(B)
-include $(O:.o=.d)
.PHONY: all clean
