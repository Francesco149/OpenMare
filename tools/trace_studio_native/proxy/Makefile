# OpenMare native Trace Studio — proxy ddraw_Dll.dll. Build via `nix develop --command make`.
# Forwards all 198 sgl_* exports to ddraw_Dll_orig.dll except the intercepted set
# (single source of truth: intercept_list.h), whose bodies live in ddraw_proxy.c.
CC   := i686-w64-mingw32-gcc
REAL := ../../../vendor/original/ddraw_Dll.dll

CFLAGS  := -O2 -g -std=c11 -Wall -Wno-unused-function \
           -DWINVER=0x0500 -D_WIN32_WINNT=0x0500
LDFLAGS := -shared -static-libgcc -Wl,--kill-at -Wl,--enable-stdcall-fixup
LIBS    := -luser32 -lgdi32

all: ddraw_Dll.dll

proxy.def ordmap_generated.h: gen_def.py intercept_list.h Makefile
	@python3 gen_def.py '$(REAL)' intercept_list.h \
	    --def proxy.def --ordmap ordmap_generated.h

ddraw_Dll.dll: ddraw_proxy.c proxy.def ordmap_generated.h intercept_list.h ../format/sgltrace_format.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ ddraw_proxy.c proxy.def $(LIBS)
	@echo "  built $@:"; i686-w64-mingw32-objdump -p $@ | grep -cE '\[\s*[0-9]+\]' | sed 's/^/    exports: /'

clean:
	rm -f ddraw_Dll.dll proxy.def ordmap_generated.h

.PHONY: all clean
