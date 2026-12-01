# Host-side build of the portable ESP32 firmware logic.
#
# The real firmware is built with ESP-IDF (`idf.py build`) and needs the ESP32
# toolchain. This Makefile compiles the parts that carry no ESP-IDF dependency
# (JSON payload, duty-cycle math, mock sensor) against small stubs, so the
# message format and scheduling logic are tested on a normal machine.

CC      ?= cc
CFLAGS  := -std=c17 -O2 -Wall -Wextra -Wpedantic
INCLUDES := -Imain -Ihost/stubs

SRCS := main/payload.c main/duty.c main/sensor_mock.c host/stubs/host_shim.c
TEST := build/test_host

.PHONY: all test clean

all: $(TEST)

$(TEST): tests/test_host.c $(SRCS) main/payload.h main/duty.h main/sensor.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) -o $@ tests/test_host.c $(SRCS) -lm

test: $(TEST)
	./$(TEST)

clean:
	rm -rf build
