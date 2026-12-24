CC ?= cc
MAKEFILE_DIR := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
REPO_ROOT := $(abspath $(MAKEFILE_DIR)/../..)
DRACONIS_INCLUDE_DIR ?= $(REPO_ROOT)/c-api/include
DRACONIS_LIB_DIR ?= $(REPO_ROOT)/out/lib
LUA ?= lua
PKG_CONFIG ?= pkg-config
LUA_CFLAGS ?= $(shell $(PKG_CONFIG) --cflags lua5.4 2>/dev/null || $(PKG_CONFIG) --cflags lua 2>/dev/null || echo -I$(shell dirname $$(dirname $$(command -v $(LUA))))/include)
CFLAGS ?= -O2 -Wall -Wextra

LIB_DIR := $(abspath $(DRACONIS_LIB_DIR))
INCLUDE_DIR := $(abspath $(DRACONIS_INCLUDE_DIR))
BUILD_DIR := $(MAKEFILE_DIR)build
MODULE := $(BUILD_DIR)/draconis.so

all: $(MODULE)

$(MODULE): $(MAKEFILE_DIR)src/bindings.c $(INCLUDE_DIR)/draconis_c.h
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -fPIC -shared $(LUA_CFLAGS) -I$(INCLUDE_DIR) $(MAKEFILE_DIR)src/bindings.c \
		-L$(LIB_DIR) -ldraconis_c -Wl,-rpath,$(LIB_DIR) -o $@

test: $(MODULE)
	LUA_CPATH="$(BUILD_DIR)/?.so;;" $(LUA) -e 'local d=require("draconis"); local s=d.SystemInfo.new(); assert(s:get_mem_info().total_bytes > 0)'

example: $(MODULE)
	LUA_CPATH="$(BUILD_DIR)/?.so;;" $(LUA) $(MAKEFILE_DIR)examples/demo.lua

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all test example clean
