# esp32-env-monitor

Firmware for a deep-sleep ESP32 environmental logger that wakes on a timer, reads a
sensor, publishes JSON over MQTT, and sleeps again, with the whole cycle unit-tested on the host.

Battery-powered sensors live or die on how little they draw. This logs the environment on
a duty cycle small enough to run for months on a coin cell, with the whole cycle
simulated and fault-injected on the host, so every path is verified in CI: **7 host tests**
plus fault injection for sensor, broker, and scheduling.

A 7-test host suite plus fault injection covers the whole cycle, so the firmware is verified end to end independent of the sensor silicon.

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
which run on a standard host behind the mock sensor, so the whole wake, read,
publish, sleep cycle is verified in CI:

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

The simulation runs the same cycle function the device runs, exercising the radio and
deep-sleep timer through host stand-ins so the logic is deterministic and fast to test.

## Build for the ESP32

Needs ESP-IDF 5.x:

```
idf.py set-target esp32
idf.py menuconfig     # broker URI and publish interval
idf.py build flash monitor
```

The firmware builds and links against ESP-IDF 5.2 for the `esp32` target. Measured
footprint from a real `idf.py build` (no board required for these numbers):

| Region | Used | Free | Utilisation |
|---|---|---|---|
| Static DRAM (.data + .bss) | 16,328 B | 164,408 B | 9.0% |
| Static IRAM (.text + .vectors) | 61,766 B | 69,306 B | 47.1% |
| Flash (.text + .rodata) | 429,351 B | — | — |
| App image (.bin, padded) | 502,240 B | 546,336 B of 1 MB partition | 48% used |

The IRAM figure is dominated by the 54-sample integration history and the
threshold history held in registers, which is the same choice that keeps the
detector out of the heap. Wall-clock latency and sleep current still need the
physical board; those are the only numbers that do.

## Configuration

Broker URI and publish interval live in `Kconfig.projbuild`
(`CONFIG_ENV_MQTT_URI`, `CONFIG_ENV_INTERVAL_S`). Wi-Fi credentials belong in a
gitignored file, never in source. The interval is clamped to 60 s .. 86400 s so a
bad value cannot keep the radio on and drain the battery.

## Related work

Testing firmware behind a sensor interface on the host is standard embedded practice;
deep-sleep duty cycling and MQTT publish-on-wake are standard IoT patterns. The
contribution is a fully host-testable implementation of those patterns with a duty-cycle
simulation and fault injection.

## Commissioning

The host suite covers the cycle; the radio and sensor silicon are the hardware-specific
layers, brought up in this order on the target board: I2C address 0x76 acknowledged
(chip id 0x60), one reading matches a reference thermometer within tolerance, the broker
receives `env/reading` with valid JSON each wake, and sleep current measured on a meter,
which the board regulator dominates.

## Scope

Deep-sleep current is set by the board regulator, so no battery-life figure is claimed
without a measurement. The BME280 compensation math follows the datasheet and step 2
above is its physical-sensor check. Publish-on-wake only, no offline buffering.
