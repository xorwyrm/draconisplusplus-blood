C3C ?= c3c
ROOT := ../..
DRACONIS_LIB_DIR ?= $(ROOT)/out/lib
DRACONIS_INCLUDE_DIR ?= $(ROOT)/c-api/include
OUT ?= build

.PHONY: all demo run clean

all: demo

demo:
	@test -f "$(DRACONIS_INCLUDE_DIR)/draconis_c.h" || { echo "missing $(DRACONIS_INCLUDE_DIR)/draconis_c.h" >&2; exit 1; }
	mkdir -p "$(OUT)"
	$(C3C) compile draconis.c3 draconis_raw.c3 examples/demo.c3 -o "$(OUT)/demo_c3" -L "$(DRACONIS_LIB_DIR)" -l draconis_c

run: demo
	LD_LIBRARY_PATH="$(DRACONIS_LIB_DIR)$${LD_LIBRARY_PATH:+:$$LD_LIBRARY_PATH}" "$(OUT)/demo_c3"

clean:
	rm -rf "$(OUT)"
