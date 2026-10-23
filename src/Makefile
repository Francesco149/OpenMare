# OpenMare — 32-bit Win32 PE build via i686-w64-mingw32-gcc.
# Invoke from inside `nix develop`. The mingw32 toolchain is on PATH.
#
# Single-translation-unit build per output: one gcc invocation compiles
# every .c in this directory directly into the .exe. No intermediate
# .o / .d files; every `make` is a full rebuild. C compiles fast enough
# that this is cheap, and it makes a whole category of "stale .o" bugs
# disappear.
#
# Two outputs from the same .c set:
#   openmare.exe       — GUI subsystem (-mwindows). The distributable
#                        binary. No console window on launch; stdio is
#                        unwired to anything visible.
#   openmare-debug.exe — Console subsystem (no -mwindows). Same code,
#                        different PE header subsystem field. WSL/cmd/etc.
#                        wires stdin/out/err to the launching shell's TTY,
#                        so fprintf actually shows up.

CC = i686-w64-mingw32-gcc

# WINVER 0x0500 = Windows 2000 — same era as MSVC 6 / Patrician 3 build.
CFLAGS  ?= -std=gnu11 -O2 -g \
           -Wall -Wextra -Wno-unused-parameter \
           -DUNICODE=0 -D_UNICODE=0 \
           -DWINVER=0x0500 -D_WIN32_WINNT=0x0500
# --image-base 0x400000 + --disable-dynamicbase: match retail
# Patrician3.exe's MSVC 6 preferred load address AND disable ASLR so
# we actually load there.  Without this:
#   - mingw's default 32-bit PE base is around 0xf40000, making the
#     MFC-style class name "Afx:<hInst>:..." prefix-mismatch retail
#   - mingw enables DLL characteristics dynamicbase by default, so even
#     with --image-base=0x400000 the OS slides us (saw 0x480000 in
#     v7 — ASLR's +0x80000 jitter)
# Hypothesis under test: the wrapper DDRAW.dll's window-discovery
# may key on the exact hInst hex.  See PROGRESS 2026-05-24 middle-
# probe mystery.
LDFLAGS ?= -static-libgcc -Wl,--image-base,0x400000 -Wl,--disable-dynamicbase
LIBS    ?= -lwinmm -lgdi32 -luser32 -lkernel32 \
           -ladvapi32 -lshell32 -lole32

SRCS := $(wildcard *.c)

OUT       ?= ../build/openmare.exe
OUT_DEBUG ?= ../build/openmare-debug.exe

.PHONY: all clean
all: $(OUT) $(OUT_DEBUG)

# Force every invocation to recompile (.PHONY on the outputs would work
# too, but we keep them as file rules so make still creates ../build/
# only as needed).
.PHONY: $(OUT) $(OUT_DEBUG)

$(OUT): $(SRCS)
	@mkdir -p $(dir $@)
	@rm -f $@   # bust the Windows kernel's binary image cache (WSL2 reuses
	@           # the old mapping for the same path/inode otherwise)
	$(CC) -mwindows $(CFLAGS) $(LDFLAGS) -o $@ $(SRCS) $(LIBS)

$(OUT_DEBUG): $(SRCS)
	@mkdir -p $(dir $@)
	@rm -f $@
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(SRCS) $(LIBS)

clean:
	rm -f $(OUT) $(OUT_DEBUG) *.o *.d
