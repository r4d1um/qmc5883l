# Qmc5883l

Driver for the QST **QMC5883L** 3-axis magnetometer on I2C (address 0x0D), in continuous mode.

- **Checks the chip ID** (register 0x0D = 0xFF), soft-resets the chip, writes the SET/RESET period the
  datasheet asks for and starts continuous mode.
- **10, 50, 100 or 200 Hz**, range **±2 G** (±200 µT, 12000 counts/G) or **±8 G** (±800 µT, 3000 counts/G),
  oversampling 512/256/128/64. Default: 50 Hz, ±2 G, oversampling 512 (the least noise).
- **Raw counts** with the chip's **overflow** and **skipped-data** flags; exact integer nanotesla and float
  microtesla conversion; a compass heading helper.
- **Says which chip a board really carries.** Many breakouts sold as "HMC5883L" (GY-271) carry a QMC5883L,
  some a QMC5883P; the three have different registers. `detect()` reads (never writes) 0x0D, 0x1E and 0x2C
  and tells you which one answers.

Typical uses: a compass, or counting the turns of a magnet, such as the last digit roll of a gas meter, from
the rising and falling field. The counting itself is not part of this driver.

The chip logic is a precompiled C99 core (`qmc5883l_core.c`: no Arduino, no malloc); the Arduino adapter
`Qmc5883l.cpp` only does `Wire`, so the core also works with ESP-IDF, the Pico SDK or Linux I2C (`/dev/i2c-*`).

## Platforms

| Target | Folder in the Arduino zip | Compiler |
|---|---|---|
| ESP8266 (core 3.1.x) | `src/esp8266/` | xtensa-lx106-elf GCC 10.3 (esp-quick-toolchain, compiler of core 3.1.2) |
| ESP32 (core 2.0.x and 3.x) | `src/esp32/` | xtensa-esp32-elf GCC 8.4 (crosstool-NG esp-2021r2-patch5, compiler of core 2.0.17) |
| Uno / Nano / Pro Mini | `src/atmega328p/` | avr-gcc 7.3 (Ubuntu `gcc-avr`, same GCC as AVR core 1.8.6) |
| Mega 2560 | `src/atmega2560/` | avr-gcc 7.3 (Ubuntu `gcc-avr`, same GCC as AVR core 1.8.6) |
| Pico, Pico W (RP2040; arduino-pico, Arduino mbed) | `src/cortex-m0plus/` | Arm GNU Toolchain 13.2.Rel1 |
| Linux x86_64 (tests, PC tools) | `.tar.gz` | gcc |

Every microcontroller also has a `Qmc5883l-<v>-<target>.tar.gz` (`include/` + `lib/libQmc5883l.a`) for the
pico-sdk, ESP-IDF or CMake. Other targets (STM32, nRF …): build `src/qmc5883l_core.c` and pass a bus with your
I2C functions.

## Wiring (D1 mini)

| GY-271 | D1 mini |
|---|---|
| VCC | 3V3 |
| GND | G |
| SDA | D2 (GPIO4) |
| SCL | D1 (GPIO5) |

Most GY-271 boards have the I2C pull-ups on board. Keep the wires short (a few cm up to about 30 cm at the
default 100 kHz).

## Use it (Arduino)

Download `Qmc5883l-<v>-arduino.zip` from the release `v<v>` and install it as a library
(or pass its folder to `arduino-cli compile --libraries`).

```cpp
#include <Wire.h>
#include <Qmc5883l.h>

qmc5883l::Qmc5883l mag;  // on Wire; qmc5883l::Qmc5883l mag(Wire1) for another bus

void setup() {
  Serial.begin(115200);
  Wire.begin();
  if (!mag.begin()) Serial.println("no QMC5883L at 0x0D");
}

void loop() {
  qmc5883l::Reading r;
  if (mag.read(r)) Serial.printf("%.2f %.2f %.2f uT\n", r.x, r.y, r.z);
  else if (mag.lastError() == QMC5883L_E_BUS) mag.begin();  // loose wire: look for it again
  delay(100);
}
```

| Call | Returns |
|---|---|
| `begin(rate, range, oversampling)` | `true` when a QMC5883L answers; defaults `Rate::Hz50`, `Range::G2`, `Oversampling::X512` |
| `read(Reading&)` | the newest sample: `x`, `y`, `z` in µT, `rawX/Y/Z` counts, `overflow`, `skipped`; `false` with `QMC5883L_E_NOT_READY` when there is no new one yet |
| `configure(rate, range, oversampling)` | changes the setting at once (also after `standby()`) |
| `standby()` | stops measuring (lowest current) |
| `detect()` | `Chip::Qmc5883l`, `Hmc5883l`, `Qmc5883p` or `None`; reads only |
| `lastError()` | `QMC5883L_OK`, `QMC5883L_E_BUS`, `_NOT_FOUND`, `_NOT_READY`, `_NOT_INIT`, `_ARG` |
| `heading(x, y)` | compass heading 0–360° (sensor flat, no tilt or declination) |

## Use it (plain C)

```c
#include "qmc5883l_core.h"

static int my_read(void *ctx, uint8_t addr, uint8_t reg, uint8_t *buf, uint8_t len);  /* 0 = ok */
static int my_write(void *ctx, uint8_t addr, uint8_t reg, uint8_t value);
static void my_delay(void *ctx, uint32_t ms);

qmc5883l_dev dev;
qmc5883l_bus bus = { my_read, my_write, my_delay, NULL };
if (qmc5883l_init(&dev, &bus, NULL) == QMC5883L_OK) {
    qmc5883l_raw r;
    if (qmc5883l_read(&dev, &r) == QMC5883L_OK)
        printf("%ld nT\n", (long)qmc5883l_to_nt(r.x, dev.config.range));
}
```

The pure functions (`qmc5883l_ctrl1`, `qmc5883l_parse`, `qmc5883l_to_nt`) are exported for tests and custom
drivers.

## Notes

- **Polling faster than the data rate** is fine: `read` answers `QMC5883L_E_NOT_READY` until there is a new
  sample. Reading slower than the rate sets `skipped` on the next sample.
- **Overflow:** with ±2 G a strong magnet close to the chip can saturate an axis; `overflow` is then set and
  the values are not usable. Move the chip a little further away or use `Range::G8`.
- **Offsets:** every chip and every board has a hard-iron offset (and the earth's field adds to it). For a
  compass, calibrate by turning the sensor and taking the middle of each axis's min and max; for counting a
  magnet, compare against thresholds between the min and max you see.
- **Temperature:** the chip has a temperature register, but it is only relative (offset not trimmed); this
  driver does not read it.
- **HMC5883L and QMC5883P** are not supported, only detected.

## Build

```sh
make test            # host tests (ASan/UBSan): the core against a fake chip (tests/fake_qmc5883l.h),
                     # the adapter through a TwoWire stand-in (tests/arduino)
make package         # .a per target, Arduino zip, tarballs, SHA256SUMS in build/pkg/
make firmware-check  # real firmware for Uno, Mega, D1 mini, ESP32 and Pico W against the zip (arduino-cli)
make NO_ARM=1 NO_AVR=1 FW_BOARDS=esp8266:esp8266:d1_mini firmware-check   # with fewer compilers
```

Linux only (`ar -D`, `sha256sum`, GNU tar); on a Mac run it in a container, e.g.
`docker run --rm -v "$PWD":/w -w /w gcc:14 make test`.

Toolchains: `tools/toolchains.sh` (ESP compilers, adds nothing to your system outside `~/.cache`),
`sudo apt install gcc-avr avr-libc`, the [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads)
13.2.Rel1 and [arduino-cli](https://arduino.github.io/arduino-cli/) with the cores listed in
`.github/workflows/ci.yml`. The packages are reproducible: the same compilers give byte-identical files.

## Releases

The version lives in `library.properties` (and `QMC5883L_VERSION`, checked by `make version-check`); each
version has a section in `CHANGELOG.md`. When a raised version reaches `main`, CI builds everything and
publishes release `v<version>` with the packages and `SHA256SUMS`.

## License and disclaimer

MIT, see [LICENSE](LICENSE). Provided as is, without warranty. The readings are for hobby use (compass, meter
pulse counting); they are not calibrated measurements and must not be used where an error could harm people
or property.
