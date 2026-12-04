# Host-side build of the portable ESP32 firmware logic.
#
# The deployed firmware is built with ESP-IDF (`idf.py build`) and needs the
# ESP32 toolchain. This Makefile compiles the parts that carry no ESP-IDF
# dependency (JSON payload, duty-cycle math, firmware cycle, mock sensor)
# against small stubs, so the message format, scheduling logic, and full
# wake -> read -> publish -> sleep cycle are exercised on a normal machine.

CC      ?= cc
CFLAGS  := -std=c17 -O2 -Wall -Wextra -Wpedantic
INCLUDES := -Imain -Ihost/stubs

SRCS := main/payload.c main/duty.c main/firmware.c main/sensor_mock.c \
        host/stubs/host_shim.c
HDRS := main/payload.h main/duty.h main/firmware.h main/sensor.h

TEST  := build/test_host
FAULT := build/test_faults
SIM   := build/sim_cycle

.PHONY: all test faults sim check clean

all: $(TEST) $(FAULT) $(SIM)

$(TEST): tests/test_host.c $(SRCS) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) -o $@ tests/test_host.c $(SRCS) -lm

$(SIM): tests/sim_cycle.c $(SRCS) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) -o $@ tests/sim_cycle.c $(SRCS) -lm

test: $(TEST)
	./$(TEST)

$(FAULT): tests/test_faults.c $(SRCS) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) -o $@ tests/test_faults.c $(SRCS) -lm

faults: $(FAULT)
	./$(FAULT)

sim: $(SIM)
	./$(SIM)

check: test faults sim

clean:
	rm -rf build esp32-sim-log.txt
