# Changelog

## 1.0.0

- First release: QMC5883L on I2C (0x0D), chip ID check, soft reset, SET/RESET period, continuous mode at
  10/50/100/200 Hz, range +-2 G / +-8 G, oversampling 512/256/128/64, standby; raw counts with overflow and
  skipped-data flags, exact nanotesla and float microtesla conversion, compass heading helper.
- `qmc5883l_detect()`: says whether a QMC5883L, an HMC5883L or a QMC5883P answers, for GY-271 boards
  that carry another chip than printed (reads only).
- C99 core without Arduino headers, precompiled for ESP8266, ESP32, RP2040 (Cortex-M0+), ATmega328P and
  ATmega2560; Arduino adapter `qmc5883l::Qmc5883l` on TwoWire as source.
- Host tests: the core against a fake chip (register order of init, every control register value, data
  ready clearing, overflow and skipped flags, bus errors at every step, a loose wire, detect of the three
  chips) and the adapter through a TwoWire stand-in (repeated start, units in both ranges).
