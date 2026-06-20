# OpenMare native Trace Studio — viewer.exe. Build via `nix develop --command make`.
# Dear ImGui from $IMGUI_SRC (flake-pinned); 32-bit (i686) so the process matches the
# real 32-bit SGL renderer the replay core loads. d3d9 hosts the UI; the SGL replay
# core (replay_core.c + the port's sgl.c + winhook.c) reconstructs frames on demand.
CXX    := i686-w64-mingw32-g++
CC     := i686-w64-mingw32-gcc
IMGUI  ?= $(IMGUI_SRC)
SRCDIR := ../../../src
REPLAY := ../replay

CXXFLAGS := -O2 -g -std=c++17 -Wall -Wno-unused-variable -Wno-unused-function \
            -I. -I$(IMGUI) -I$(IMGUI)/backends -I$(REPLAY) -I../format -I$(SRCDIR) \
            -DWINVER=0x0601 -D_WIN32_WINNT=0x0601
CCFLAGS  := -O2 -g -std=c11 -Wall -Wno-unused-variable -Wno-unused-function \
            -I../format -I$(SRCDIR) -I$(REPLAY) -DWINVER=0x0500 -D_WIN32_WINNT=0x0500
# -mwindows = GUI subsystem (no console window when launched from the desktop /
# Start-Menu shortcut; main() reattaches to a parent console for dev/--shot runs).
LIBS := -mwindows -ld3d9 -lgdi32 -ldwmapi -limm32 -luser32 -lole32 -loleaut32 \
        -static -static-libgcc -static-libstdc++

IMGUI_SRCS := $(IMGUI)/imgui.cpp $(IMGUI)/imgui_draw.cpp $(IMGUI)/imgui_tables.cpp \
              $(IMGUI)/imgui_widgets.cpp \
              $(IMGUI)/backends/imgui_impl_dx9.cpp $(IMGUI)/backends/imgui_impl_win32.cpp
IMGUI_OBJ  := $(notdir $(IMGUI_SRCS:.cpp=.o))
VPATH := $(IMGUI):$(IMGUI)/backends

all: viewer.exe

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c -o $@ $<
replay_core.o: $(REPLAY)/replay_core.c $(REPLAY)/replay_core.h
	$(CC) $(CCFLAGS) -c -o $@ $<
sgl.o: $(SRCDIR)/sgl.c $(SRCDIR)/sgl.h
	$(CC) $(CCFLAGS) -c -o $@ $<
winhook.o: $(SRCDIR)/winhook.c $(SRCDIR)/winhook.h
	$(CC) $(CCFLAGS) -c -o $@ $<

viewer.exe: viewer.cpp $(IMGUI_OBJ) replay_core.o sgl.o winhook.o
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LIBS)

clean:
	rm -f viewer.exe $(IMGUI_OBJ) replay_core.o sgl.o winhook.o
.PHONY: all clean
