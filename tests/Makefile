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
CFLAGS  := -std=c11 -g -O1 -Wall -Wextra -Wno-unused-parameter \
           -I host_inc -I ../src -I . \
           -DOPENMARE_ROOT=\"$(abspath ..)\" \
           $(SAN) -MMD -MP
LDFLAGS := $(SAN)

# Production .c files under test.  Add new ones here as portable
# coverage grows.
SRCS_PROD  := ../src/glcfg.c

# Test sources + the host-only shim implementations.
SRCS_TESTS := test_glcfg.c host_compat.c

OBJS := $(addprefix build/, $(notdir $(SRCS_PROD:.c=.o)) $(SRCS_TESTS:.c=.o))
DEPS := $(OBJS:.o=.d)
OUT  := build/run_tests

.PHONY: all run clean
all: $(OUT)

run: $(OUT)
	./$(OUT)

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

$(OUT): $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $(OBJS)

build:
	@mkdir -p $@

clean:
	rm -rf build

-include $(DEPS)
