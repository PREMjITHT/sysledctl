CC       ?= gcc
AR       ?= ar
CFLAGS   ?= -O2 -Wall -Wextra -Werror -Wpedantic -std=c11 -fPIC

LIB_CPPFLAGS := -Iinclude -Isrc
CLI_CPPFLAGS := -Iinclude

BUILD_DIR  := build
OBJ_DIR    := $(BUILD_DIR)/obj
LIB_DIR    := $(BUILD_DIR)/lib
BIN_DIR    := $(BUILD_DIR)/bin
TEST_DIR   := $(BUILD_DIR)/tests

LIB_STATIC := $(LIB_DIR)/libsysled.a
LIB_SHARED := $(LIB_DIR)/libsysled.so
CLI_BIN    := $(BIN_DIR)/sysledctl

TEST_DISCOVERY  := $(TEST_DIR)/test_discovery
TEST_SOLO       := $(TEST_DIR)/test_solo
TEST_BRIGHTNESS := $(TEST_DIR)/test_brightness
TEST_MULTICOLOR := $(TEST_DIR)/test_multicolor
TEST_PATTERN    := $(TEST_DIR)/test_pattern
TEST_BINS       := $(TEST_DISCOVERY) $(TEST_SOLO) $(TEST_BRIGHTNESS) \
                   $(TEST_MULTICOLOR) $(TEST_PATTERN)

LIB_SRCS := src/sysfs.c \
            src/sysled.c \
            src/discovery/discover.c \
            src/discovery/classify.c \
            src/control/brightness.c \
            src/control/multicolor.c \
            src/control/pattern.c
LIB_OBJS := $(patsubst src/%.c,$(OBJ_DIR)/lib/%.o,$(LIB_SRCS))

CLI_SRCS := tools/sysledctl/sysledctl.c
CLI_OBJS := $(patsubst tools/sysledctl/%.c,$(OBJ_DIR)/cli/%.o,$(CLI_SRCS))

PUBLIC_HDRS := include/sysled/sysled.h
LIB_HDRS    := $(PUBLIC_HDRS) src/internal.h

.PHONY: all lib cli test clean

all: lib cli

lib: $(LIB_STATIC) $(LIB_SHARED)

cli: $(CLI_BIN)

$(OBJ_DIR)/lib/%.o: src/%.c $(LIB_HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(LIB_CPPFLAGS) $(CFLAGS) -c $< -o $@

$(LIB_STATIC): $(LIB_OBJS)
	@mkdir -p $(dir $@)
	$(AR) rcs $@ $^

$(LIB_SHARED): $(LIB_OBJS)
	@mkdir -p $(dir $@)
	$(CC) -shared -o $@ $^

$(OBJ_DIR)/cli/%.o: tools/sysledctl/%.c $(PUBLIC_HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CLI_CPPFLAGS) $(CFLAGS) -c $< -o $@

$(CLI_BIN): $(CLI_OBJS) $(LIB_STATIC)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(CLI_OBJS) $(LIB_STATIC) -o $@

$(TEST_DIR)/%: tests/%.c $(LIB_STATIC)
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(LIB_CPPFLAGS) $(CFLAGS) $< $(LIB_STATIC) -o $@

test: $(TEST_BINS)
	./$(TEST_DISCOVERY)
	./$(TEST_SOLO)
	./$(TEST_BRIGHTNESS)
	./$(TEST_MULTICOLOR)
	./$(TEST_PATTERN)

clean:
	rm -rf $(BUILD_DIR)
