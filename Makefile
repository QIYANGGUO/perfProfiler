# perfProfiler Makefile
#
# Builds and runs the perf_profiler test suite.
#
# Targets:
#   make            build the test binary (native)
#   make run        build + run the tests
#   make clean      remove build artifacts
#   make deploy     copy sources to the remote RISC-V board and run there
#
# The backend is selected automatically inside perf_profiler.h:
#   Linux -> perf_event_open(2); bare-metal RISC-V -> raw CSR reads.

CC      ?= gcc
CFLAGS  ?= -O2 -g -std=c11 -Wall -Wextra -Wpedantic -D_GNU_SOURCE
CPPFLAGS += -Iinclude
LDLIBS   ?=

BUILD_DIR := build
TARGET    := $(BUILD_DIR)/test_perf

SRC := src/test_perf.c
HDR := include/perf_profiler.h

# Remote deployment target (SSH host configured in ~/.ssh/config).
REMOTE_HOST ?=        # target_name
REMOTE_DIR  ?= perfProfiler

.PHONY: all run test clean deploy remote-run help

all: $(TARGET)

$(TARGET): $(SRC) $(HDR) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(SRC) -o $@ $(LDLIBS)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

run: $(TARGET)
	./$(TARGET)

test: run

clean:
	rm -rf $(BUILD_DIR)

deploy: remote-run

remote-run:
	ssh $(REMOTE_HOST) "mkdir -p $(REMOTE_DIR)"
	scp -r src include Makefile $(REMOTE_HOST):$(REMOTE_DIR)/
	ssh $(REMOTE_HOST) "make -C $(REMOTE_DIR) clean run"

help:
	@echo "Usage:"
	@echo "  make            - build the test binary"
	@echo "  make run        - build and run tests natively"
	@echo "  make clean      - remove build artifacts"
	@echo "  make deploy     - push sources to $(REMOTE_HOST):$(REMOTE_DIR) and run there"
