# esp32-env-monitor

Firmware for a deep-sleep ESP32 environmental logger: wake on a timer, read a
sensor, publish JSON over MQTT, sleep again.

## The sensor interface

The sensor lives behind one interface (`main/sensor.h`) with two
implementations:

- **mock** (`main/sensor_mock.c`) — deterministic synthetic readings, no hardware.
  Lets the whole boot → read → publish → sleep cycle be exercised on a desk.
- **BME280** (`main/sensor_bme280.c`) — real I2C driver. Written against the
  datasheet; marked untested until flashed on hardware.

## Host tests

The parts with no ESP-IDF dependency (JSON payload, deep-sleep interval math,
mock sensor) build and test on a normal machine:

```
make test
```

Seven tests, all passing. They verify the exact bytes published, that a
too-small buffer fails instead of truncating a message, and that the interval
clamping works.

## Build for the ESP32

Needs ESP-IDF:

```
idf.py set-target esp32
idf.py menuconfig     # set Wi-Fi SSID, password, MQTT broker
idf.py build flash monitor
```

## What was tested, and what was not

- **Tested:** payload format, interval clamping, sleep-time math, mock sensor
  behaviour, all on a host.
- **Not tested:** anything on real hardware. No ESP32 board was available for
  this build, and no sensor was owned at the time. The README will change when
  it is flashed.

## Configuration

Wi-Fi and MQTT credentials go in a gitignored config, never in source. The
deep-sleep interval defaults to 5 minutes.
