CC := gcc
AR := ar
CFLAGS := -Wall -Wextra -std=c11 -g -Iinclude
LDFLAGS :=

SRC_DIR := src
BUILD_DIR := build
BIN_DIR := bin
TEST_DIR := tests
TEST_BUILD_DIR := build/tests

LIB := $(BIN_DIR)/libcsv.a

SRCS := $(wildcard $(SRC_DIR)/*.c)
OBJS := $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.o,$(SRCS))
DEPS := $(OBJS:.o=.d)

LIB_OBJS := $(patsubst $(SRC_DIR)/%.c,$(TEST_BUILD_DIR)/%.o,$(SRCS))

TEST_SRCS := $(wildcard $(TEST_DIR)/*.c)
TEST_NAMES := $(patsubst $(TEST_DIR)/%.c,%,$(TEST_SRCS))
TEST_TARGETS := $(patsubst %,$(BIN_DIR)/%,$(TEST_NAMES))
TEST_OBJS := $(patsubst $(TEST_DIR)/%.c,$(TEST_BUILD_DIR)/%.o,$(TEST_SRCS))
TEST_DEPS := $(TEST_OBJS:.o=.d) $(LIB_OBJS:.o=.d)

.PHONY: all clean test

all: $(LIB)

$(LIB): $(OBJS) | $(BIN_DIR)
	$(AR) rcs $@ $(OBJS)

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

test: $(TEST_TARGETS)
	@for t in $(TEST_TARGETS); do \
		echo "--- running $$t ---"; \
		./$$t || exit 1; \
	done

$(BIN_DIR)/%: $(TEST_BUILD_DIR)/%.o $(LIB_OBJS) | $(BIN_DIR)
	$(CC) $< $(LIB_OBJS) -o $@ $(LDFLAGS)

$(TEST_BUILD_DIR)/%.o: $(TEST_DIR)/%.c | $(TEST_BUILD_DIR)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(TEST_BUILD_DIR)/%.o: $(SRC_DIR)/%.c | $(TEST_BUILD_DIR)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD_DIR) $(BIN_DIR) $(TEST_BUILD_DIR):
	mkdir -p $@

clean:
	rm -rf $(BUILD_DIR) $(BIN_DIR)

-include $(DEPS)
-include $(TEST_DEPS)
