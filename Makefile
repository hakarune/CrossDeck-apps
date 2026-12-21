# Builds every CrossDeck app with the RISC-V compiler from CrossDeck's runtime SDK.
# Usage: make [CROSSDECK=../CrossDeck] [test|test-logic|test-screens|packages|clean]

CROSSDECK ?= ../CrossDeck
SDK ?= $(CROSSDECK)/runtime/sdk
DECK_RUN ?= $(CROSSDECK)/build/runtime-tests/deck-run
PYTHON ?= python3

TOOLCHAIN_DIR ?= $(shell echo $$HOME)/.platformio/packages/toolchain-riscv32-esp/bin
RISCV_GCC ?= $(shell command -v riscv32-esp-elf-gcc 2>/dev/null || echo $(TOOLCHAIN_DIR)/riscv32-esp-elf-gcc)
RISCV_OBJCOPY ?= $(shell command -v riscv32-esp-elf-objcopy 2>/dev/null || echo $(TOOLCHAIN_DIR)/riscv32-esp-elf-objcopy)
HOST_CC ?= gcc

CFLAGS = -march=rv32im -mabi=ilp32 -Os -ffreestanding -nostdlib -ffunction-sections -fdata-sections \
         -fno-builtin -Wall -Wextra -I$(SDK)
LDFLAGS = -T $(SDK)/app.ld -Wl,--gc-sections -Wl,--build-id=none -Wl,--no-warn-rwx-segments
HOST_CFLAGS = -std=c11 -O2 -Wall -Wextra

APPS := $(notdir $(wildcard apps/*))

all: $(foreach app,$(APPS),build/$(app)/app.bin)

build/%/app.bin: apps/%/app.c apps/%/logic.h $(SDK)/start.S $(SDK)/app.ld $(SDK)/deck.h $(SDK)/deck_calls.h $(SDK)/deck_types.h $(SDK)/deck_util.h
	@mkdir -p build/$*
	$(RISCV_GCC) $(CFLAGS) $(LDFLAGS) $(SDK)/start.S $< -o build/$*/app.elf
	$(RISCV_OBJCOPY) -O binary build/$*/app.elf build/$*/app.bin

build/tests/%: apps/%/test_logic.c apps/%/logic.h
	@mkdir -p build/tests
	$(HOST_CC) $(HOST_CFLAGS) -Iapps/$* $< -o $@

test-logic: $(foreach app,$(APPS),build/tests/$(app))
	@for app in $(APPS); do echo "logic $$app"; ./build/tests/$$app || exit 1; done
	@echo "logic tests: passed"

test-screens: all
	$(PYTHON) tests/run_screens.py --runner "$(DECK_RUN)" --build build --apps $(APPS)

test: test-logic test-screens

packages: all
	$(PYTHON) tools/make_catalog.py --build build --out dist

clean:
	rm -rf build dist

.PHONY: all test test-logic test-screens packages clean
