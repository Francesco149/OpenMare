# OpenMare native Trace Studio — replay.exe. Build via `nix develop --command make`.
# Reuses the port's sgl.c (SGL fn-ptr table) + winhook.c (windowed override) so
# the replay's SGL screen is brought up byte-identically to the port's.
CC     := i686-w64-mingw32-gcc
SRCDIR := ../../../src
CFLAGS := -O2 -g -std=c11 -Wall -Wno-unused-variable -Wno-unused-function \
          -DWINVER=0x0500 -D_WIN32_WINNT=0x0500 -I$(SRCDIR) -I../format -I.
LIBS   := -luser32 -lgdi32 -static -static-libgcc
SRCS   := replay.c replay_core.c $(SRCDIR)/sgl.c $(SRCDIR)/winhook.c

all: replay.exe

replay.exe: $(SRCS) replay_core.h ../format/sgltrace_format.h $(SRCDIR)/sgl.h $(SRCDIR)/winhook.h
	$(CC) $(CFLAGS) -o $@ $(SRCS) $(LIBS)

clean:
	rm -f replay.exe
.PHONY: all clean
