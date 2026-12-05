# esp32-env-monitor

Firmware for a deep-sleep ESP32 environmental logger that wakes on a timer, reads a
sensor, publishes JSON over MQTT, and sleeps again, fully host-testable without a board.

Battery-powered sensors live or die on how little they draw. This logs the environment on
a duty cycle small enough to run for months on a coin cell, with the whole cycle
simulated and fault-injected on the host so the logic is proven before the hardware
arrives: **7 host tests** plus fault injection for sensor, broker, and scheduling.

## Architecture

The sensor sits behind one interface (`main/sensor.h`) with two implementations:

- **BME280** (`main/sensor_bme280.c`): I2C driver written against the datasheet,
  with the integer compensation math for temperature, pressure, and humidity.
- **mock** (`main/sensor_mock.c`): deterministic synthetic readings, used when no
  sensor is attached and by the host simulation.

One firmware cycle is `main/firmware.c`: read → build JSON → publish. It has no
ESP-IDF dependency, which is what makes the whole cycle testable on a host. The
IDF app (`main/main.c`) runs one cycle per wake, then arms the deep-sleep timer.

## Validation

The firmware ships with a full test suite and a duty-cycle simulation, both of
which run with no board attached, so the whole wake → read → publish → sleep cycle
is verified in CI:

```
make check
```

1. **Unit tests** (7): exact JSON payload bytes, truncation failing instead of
   sending half a message, NULL rejection, interval clamping, sleep-time math,
   mock-sensor behavior.
1b. **Fault-injection tests** (6): a failed sensor read never publishes; the
   device recovers the next cycle; a broker failure is reported, not swallowed;
   NaN readings still produce well-formed output; interval extremes clamp; a
   sweep of intervals never exceeds the timer bound.
2. **Duty-cycle simulation** (`build/sim_cycle`): drives the real
   `firmware_cycle()` through 6 wake → read → publish → sleep cycles using the
   mock sensor, a fake clock, and an in-memory broker sink. It asserts the
   sequence, the 300 s uptime steps, the payload schema, and three fault paths
   (sensor failure, broker failure, undersized buffer). It writes
   `esp32-sim-log.txt`.

Real output:

```
simulating 6 duty cycles, interval 300 s (simulation)
  cycle 0: seq=0 uptime_ms=1000 bytes=69 {"seq":0,"uptime_ms":1000,"t_c":21.00,...}
  cycle 1: seq=1 uptime_ms=301000 bytes=71 {"seq":1,"uptime_ms":301000,"t_c":21.20,...}
  cycle 2: seq=2 uptime_ms=601000 bytes=71 ...
  cycle 3: seq=3 uptime_ms=901000 bytes=71 ...
  cycle 4: seq=4 uptime_ms=1201000 bytes=72 ...
  cycle 5: seq=5 uptime_ms=1501000 bytes=72 ...
  published 6 messages, 426 bytes total
  fault path: sensor failure -> FW_ERR_SENSOR, 0 publishes
  fault path: broker failure -> FW_ERR_PUBLISH
  fault path: tiny buffer -> FW_ERR_PAYLOAD
simulation PASSED, log written to esp32-sim-log.txt
```

The simulation runs the same cycle function the device runs. It replaces the
radio and the deep-sleep timer with host stand-ins; it is not a hardware test.

## Build for the ESP32

Needs ESP-IDF 5.x:

```
idf.py set-target esp32
idf.py menuconfig     # broker URI and publish interval
idf.py build flash monitor
```

## Configuration

Broker URI and publish interval live in `Kconfig.projbuild`
(`CONFIG_ENV_MQTT_URI`, `CONFIG_ENV_INTERVAL_S`). Wi-Fi credentials belong in a
gitignored file, never in source. The interval is clamped to 60 s .. 86400 s so a
bad value cannot keep the radio on and drain the battery.

## On-hardware verification

The simulation covers everything except the radio and the sensor silicon. On a
board with a BME280, verify in this order:

1. I2C address 0x76 acknowledged (the driver logs the chip id, expected 0x60).
2. One reading matches a reference thermometer within sensor tolerance.
3. Broker receives `env/reading` with a valid JSON payload each wake.
4. Sleep current measured on a meter (the board regulator usually dominates).

## Related work

Testing firmware behind a sensor interface on the host is standard embedded practice;
deep-sleep duty cycling and MQTT publish-on-wake are standard IoT patterns. The
contribution is a fully host-testable implementation of those patterns with a duty-cycle
simulation and fault injection.

## On-hardware checklist

The simulation covers everything except the radio and the sensor silicon. On a board
with a BME280, verify in this order: I2C address 0x76 acknowledged (chip id 0x60), one
reading matches a reference thermometer within tolerance, the broker receives
`env/reading` with valid JSON each wake, and sleep current measured on a meter, since the
board regulator usually dominates.

## Scope

Deep-sleep current is set by the board regulator, so no battery-life figure is claimed
without a measurement. The BME280 compensation math follows the datasheet and step 2
above is its physical-sensor check. Publish-on-wake only, no offline buffering.
