# The test programs of the mirror (docs/plans/gpu-renderer.md); nothing of it goes into winmm.dll.   nix develop --command make -C loader/display/mirror
B    ?= ../../../build/mirror
MH   := ../../third_party/minhook
all: $(B)/record.dll $(B)/replay.exe
$(B)/record.dll: record.c stream.h
	@mkdir -p $(B)
	printf 'EXPORTS\n Start @1000 NONAME\n' > $(B)/record.def
	i686-w64-mingw32-gcc -std=gnu11 -O2 -Wall -Wextra -I$(MH)/include -shared -static-libgcc -s -o $@ record.c $(B)/record.def $(MH)/src/*.c $(MH)/src/hde/hde32.c
$(B)/replay.exe: replay.cpp mirror.hlsl stream.h
	@mkdir -p $(B)
	i686-w64-mingw32-g++ -std=c++17 -O2 -Wall -Wextra -static -s -o $@ replay.cpp -ld3d11 -ld3dcompiler_47 -ldxguid
	cp mirror.hlsl $(B)/
.PHONY: all
