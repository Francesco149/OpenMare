# OpenMare — 32-bit Win32 PE build via i686-w64-mingw32-gcc.
# Invoke from inside `nix develop`. The mingw32 toolchain is on PATH.
#
# Two PE outputs from the same .o set:
#   openmare.exe       — GUI subsystem (-mwindows). The distributable
#                        binary. No console window on launch; stdio is
#                        unwired to anything visible.
#   openmare-debug.exe — Console subsystem (no -mwindows). Same code,
#                        different PE header subsystem field. WSL/cmd/etc.
#                        wires stdin/out/err to the launching shell's TTY,
#                        so fprintf actually shows up. Use this for
#                        interactive dev runs when you want to see the log.

CC      = i686-w64-mingw32-gcc
WINDRES = i686-w64-mingw32-windres
STRIP   = i686-w64-mingw32-strip

# WINVER 0x0500 = Windows 2000 — same era as MSVC 6 / Patrician 3 build.
# Retail likely targets even older Win32, but 0x0500 is the minimum that
# gives us a sane Win32 API without dragging in modern surface area.
CFLAGS  ?= -std=c11 -O2 -g \
           -Wall -Wextra -Wno-unused-parameter \
           -DUNICODE=0 -D_UNICODE=0 \
           -DWINVER=0x0500 -D_WIN32_WINNT=0x0500 \
           -MMD -MP
LDFLAGS ?= -static-libgcc
LIBS    ?= -lwinmm -lgdi32 -luser32 -lkernel32 \
           -ladvapi32 -lshell32 -lole32

SRCS    := $(wildcard *.c)
OBJS    := $(SRCS:.c=.o)
DEPS    := $(OBJS:.o=.d)

OUT       ?= ../build/openmare.exe
OUT_DEBUG ?= ../build/openmare-debug.exe

.PHONY: all clean
all: $(OUT) $(OUT_DEBUG)

$(OUT): $(OBJS)
	@mkdir -p $(dir $@)
	$(CC) -mwindows $(LDFLAGS) -o $@ $(OBJS) $(LIBS)

$(OUT_DEBUG): $(OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(LDFLAGS) -o $@ $(OBJS) $(LIBS)

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f $(OBJS) $(DEPS) $(OUT) $(OUT_DEBUG)

-include $(DEPS)
