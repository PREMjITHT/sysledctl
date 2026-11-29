CC       ?= gcc
AR       ?= ar
CFLAGS   ?= -O2 -Wall -Wextra -Werror -Wpedantic -std=c11 -fPIC
CPPFLAGS += -Iinclude -Isrc

BUILD_DIR  := build
OBJ_DIR    := $(BUILD_DIR)/obj
LIB_DIR    := $(BUILD_DIR)/lib
TEST_DIR   := $(BUILD_DIR)/tests

LIB_STATIC := $(LIB_DIR)/libsysled.a
LIB_SHARED := $(LIB_DIR)/libsysled.so
TEST_BIN   := $(TEST_DIR)/test_discovery

LIB_SRCS := src/sysled.c \
            src/discovery/discover.c \
            src/discovery/classify.c
LIB_OBJS := $(patsubst src/%.c,$(OBJ_DIR)/%.o,$(LIB_SRCS))
HDRS     := include/sysled/sysled.h src/discovery/discovery_internal.h

.PHONY: all lib test clean

all: lib

lib: $(LIB_STATIC) $(LIB_SHARED)

$(OBJ_DIR)/%.o: src/%.c $(HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(LIB_STATIC): $(LIB_OBJS)
	@mkdir -p $(dir $@)
	$(AR) rcs $@ $^

$(LIB_SHARED): $(LIB_OBJS)
	@mkdir -p $(dir $@)
	$(CC) -shared -o $@ $^

$(TEST_BIN): tests/test_discovery.c $(LIB_STATIC)
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(LIB_STATIC) -o $@

test: $(TEST_BIN)
	./$(TEST_BIN)

clean:
	rm -rf $(BUILD_DIR)
