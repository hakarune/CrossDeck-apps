# Builds every CrossDeck app with the RISC-V compiler from CrossDeck's runtime SDK.
# Usage: make [CROSSDECK=../CrossDeck] [test|test-logic|test-screens|test-layout|packages|clean]

CROSSDECK ?= ../CrossDeck
SDK ?= $(CROSSDECK)/runtime/sdk
DECK_RUN ?= $(CROSSDECK)/build/runtime-tests/deck-run
PYTHON ?= python3

TOOLCHAIN_DIR ?= $(shell echo $$HOME)/.platformio/packages/toolchain-riscv32-esp/bin
RISCV_GCC ?= $(shell command -v riscv32-esp-elf-gcc 2>/dev/null || echo $(TOOLCHAIN_DIR)/riscv32-esp-elf-gcc)
RISCV_GXX ?= $(shell command -v riscv32-esp-elf-g++ 2>/dev/null || echo $(TOOLCHAIN_DIR)/riscv32-esp-elf-g++)
RISCV_OBJCOPY ?= $(shell command -v riscv32-esp-elf-objcopy 2>/dev/null || echo $(TOOLCHAIN_DIR)/riscv32-esp-elf-objcopy)
HOST_CC ?= gcc
HOST_CXX ?= g++

CFLAGS = -march=rv32im -mabi=ilp32 -Os -ffreestanding -nostdlib -ffunction-sections -fdata-sections \
         -fno-builtin -Wall -Wextra -I$(SDK) -Icommon
# C++ apps: no exceptions, no RTTI, and no global constructors (start.S runs none).
CXXFLAGS = $(CFLAGS) -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-use-cxa-atexit
LDFLAGS = -Wl,--gc-sections -Wl,--build-id=none -Wl,--no-warn-rwx-segments
# The memory layout, for an app in memory or a paged one (see app_cache below).
PLAIN_LDFLAGS = $(if $(wildcard apps/$*/app_cache),-DDECK_PAGED -T $(SDK)/paged.ld -Xlinker --defsym=APP_CACHE=$(shell cat apps/$*/app_cache),-T $(SDK)/app.ld) $(LDFLAGS)
# libgcc for the helpers the compiler calls itself, such as 64-bit shifts. The
# toolchain has no plain rv32im build of it, and its default one uses compressed
# instructions the runtime does not run, so take the uncompressed rv32i one.
LIBGCC ?= $(shell $(RISCV_GCC) -march=rv32i_zicsr_zifencei -mabi=ilp32 -print-libgcc-file-name)
# Multiplying, dividing and fractions with the reader's real instructions; before libgcc.
ARITH = build/common/arith.o
LDLIBS = $(ARITH) $(LIBGCC)
HOST_CFLAGS = -std=c11 -O2 -Wall -Wextra
HOST_CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -Icommon -Icommon/retro/src/apps_local/link

APPS := $(notdir $(wildcard apps/*))

# Apps that keep CrossRetro's own screens (a ui/ folder): the C++ library
# built without compressed instructions, FreeInkUI from CrossDeck's
# freeink-sdk, and common/retro. app_mem and app_stack set their memory,
# app_flags its compiler flags. An app with an app_cache file is a paged image
# (CrossDeck's docs/runtime/spec.md, 1.6): its code stays on the card, and
# app_cache is the memory for the pages being used.
RETRO := common/retro
FREEINK ?= $(CROSSDECK)/freeink-sdk/libs
RETRO_LIB = $(dir $(shell $(RISCV_GCC) -march=rv32i_zicsr_zifencei -mabi=ilp32 -print-file-name=libstdc++.a))
RETRO_CXXFLAGS = -march=rv32im -mabi=ilp32 -Os -flto -ffunction-sections -fdata-sections -Wall -Wextra -std=gnu++20 \
         -fno-exceptions -fno-rtti -fno-threadsafe-statics -I$(SDK) -Icommon -I$(RETRO)/include \
         -I$(RETRO)/src/apps_local/link -I$(RETRO)/lib/GfxRenderer -isystem $(FREEINK)/ui/FreeInkUI/include \
         -isystem $(FREEINK)/assets/Icons/include
RETRO_LDFLAGS = -nostdlib -nostartfiles -Wl,--gc-sections -Wl,--build-id=none -Wl,--no-warn-rwx-segments
RETRO_LIBS = $(ARITH) -L$(RETRO_LIB) -Wl,--start-group -lstdc++ -lc -lm $(LIBGCC) -Wl,--end-group

RETRO_SOURCES = $(wildcard $(FREEINK)/ui/FreeInkUI/src/*.cpp) $(filter-out apps/$*/test_logic.cpp,$(wildcard apps/$*/*.cpp)) \
         $(wildcard apps/$*/ui/*.cpp apps/$*/ui/*/*.cpp)

.SECONDEXPANSION:

all: $(foreach app,$(APPS),build/$(app)/app.bin)

SDK_DEPS := $(SDK)/start.S $(SDK)/app.ld $(SDK)/paged.ld $(SDK)/deck.h $(SDK)/deck_calls.h $(SDK)/deck_types.h $(SDK)/deck_util.h
COMMON := $(wildcard common/*.h common/*.cpp common/*/*.h)
RETRO_DEPS := $(RETRO)/runtime.cpp $(RETRO)/retro.ld $(RETRO)/paged.ld $(shell find $(RETRO) -name '*.h')

# An app is app.c (C) or app.cpp (C++), with its rules in logic.h and their
# host test in test_logic.c or test_logic.cpp. A C++ app's other .cpp files are
# built into both the app and its host test.
$(ARITH): common/arith.c
	@mkdir -p $(@D)
	$(RISCV_GCC) $(CFLAGS) -O2 -c $< -o $@

build/%/app.bin: $(ARITH) $$(wildcard apps/%/*.c apps/%/*.cpp apps/%/*.h apps/%/app_* apps/%/ui/* apps/%/ui/*/*) $(SDK_DEPS) $(COMMON) $$(if $$(wildcard apps/%/ui),$(RETRO_DEPS))
	@mkdir -p build/$*
	@if [ -d apps/$*/ui ]; then \
	  echo "$(RISCV_GXX) apps/$*/ui"; \
	  $(RISCV_GXX) $(RETRO_CXXFLAGS) $(if $(wildcard apps/$*/app_flags),$(shell cat apps/$*/app_flags)) -Iapps/$* $(RETRO_LDFLAGS) \
	    $(if $(wildcard apps/$*/app_cache),-DDECK_PAGED -T $(RETRO)/paged.ld -Xlinker --defsym=APP_CACHE=$(shell cat apps/$*/app_cache),-T $(RETRO)/retro.ld) \
	    $(if $(wildcard apps/$*/app_mem),-Xlinker --defsym=APP_MEM=$(shell cat apps/$*/app_mem)) \
	    $(if $(wildcard apps/$*/app_stack),-Xlinker --defsym=APP_STACK=$(shell cat apps/$*/app_stack)) \
	    $(SDK)/start.S $(RETRO)/runtime.cpp $(RETRO_SOURCES) $(RETRO_LIBS) -o build/$*/app.elf || exit 1; \
	elif [ -f apps/$*/app.cpp ]; then \
	  echo "$(RISCV_GXX) apps/$*/app.cpp"; \
	  $(RISCV_GXX) $(CXXFLAGS) $(if $(wildcard apps/$*/app_flags),$(shell cat apps/$*/app_flags)) -Iapps/$* $(PLAIN_LDFLAGS) $(if $(wildcard apps/$*/app_mem),-Xlinker --defsym=APP_MEM=$(shell cat apps/$*/app_mem)) $(SDK)/start.S common/libc.cpp \
	    $(filter-out apps/$*/test_logic.cpp,$(wildcard apps/$*/*.cpp)) $(LDLIBS) -o build/$*/app.elf || exit 1; \
	else \
	  echo "$(RISCV_GCC) apps/$*/app.c"; \
	  $(RISCV_GCC) $(CFLAGS) -Iapps/$* $(PLAIN_LDFLAGS) $(if $(wildcard apps/$*/app_mem),-Xlinker --defsym=APP_MEM=$(shell cat apps/$*/app_mem)) $(SDK)/start.S apps/$*/app.c $(LDLIBS) -o build/$*/app.elf || exit 1; \
	fi
	$(RISCV_OBJCOPY) -O binary build/$*/app.elf build/$*/app.bin
	$(if $(wildcard apps/$*/app_cache),$(PYTHON) tools/pad_paged.py build/$*/app.bin)

build/tests/%: $$(wildcard apps/%/test_logic.c apps/%/test_logic.cpp apps/%/*.h) $(COMMON)
	@mkdir -p build/tests
	@if [ -f apps/$*/test_logic.cpp ]; then \
	  $(HOST_CXX) $(HOST_CXXFLAGS) -Iapps/$* \
	    $(filter-out apps/$*/app.cpp,$(wildcard apps/$*/*.cpp)) -o $@ || exit 1; \
	else \
	  $(HOST_CC) $(HOST_CFLAGS) -Iapps/$* apps/$*/test_logic.c -o $@ || exit 1; \
	fi

build/tests/arith: tests/test_arith.c common/arith.c
	@mkdir -p build/tests
	$(HOST_CC) $(HOST_CFLAGS) $< -o $@

# An app with a tests folder has several test programs (tools/run_host_tests.py).
SUITES := $(patsubst apps/%/tests,%,$(wildcard apps/*/tests))
SINGLE := $(filter-out $(SUITES),$(APPS))

test-logic: build/tests/arith $(foreach app,$(SINGLE),build/tests/$(app)) $(foreach app,$(SUITES),test-suite-$(app))
	@for app in $(SINGLE); do echo "logic $$app"; ./build/tests/$$app || exit 1; done
	@echo "logic tests: passed"

test-suite-%:
	$(PYTHON) tools/run_host_tests.py --app $* --cxx "$(HOST_CXX) $(HOST_CXXFLAGS) -std=gnu++20 -Iapps/$*/ui -Iapps/$*/ui/include -iquote apps/$*/tests/stubs -I$(if $(wildcard apps/$*/tests/stubs),apps/$*/tests/stubs,.) -idirafter $(RETRO)/include \
	  -isystem $(FREEINK)/ui/FreeInkUI/include -isystem $(FREEINK)/assets/Icons/include"

test-screens: all
	$(PYTHON) tools/check_memory.py --build build
	$(PYTHON) tests/run_screens.py --runner "$(DECK_RUN)" --build build --apps $(APPS)

test: test-logic test-screens

# Not part of test: it takes minutes.
test-layout: all
	$(PYTHON) tools/check_layout.py --runner "$(DECK_RUN)" --crossdeck "$(CROSSDECK)" --build build

# Remakes Sudoku's puzzle bank with its own generator (see apps/sudoku/bank.h).
sudoku-bank:
	@mkdir -p build/tools
	$(HOST_CXX) $(HOST_CXXFLAGS) -Iapps/sudoku tools/sudoku/make_bank.cpp apps/sudoku/SudokuCore.cpp -o build/tools/make_bank
	./build/tools/make_bank 96 apps/sudoku/bank_data.h

packages: all
	$(PYTHON) tools/make_catalog.py --build build --out dist
	$(PYTHON) tools/make_pages.py

# The GitHub Pages site in docs/, from each app's manifest.json and about.html.
pages:
	$(PYTHON) tools/make_pages.py

clean:
	rm -rf build dist

.PHONY: all test test-logic test-screens test-layout packages pages sudoku-bank clean
