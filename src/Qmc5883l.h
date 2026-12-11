// SPDX-License-Identifier: MIT
//
// Arduino adapter for the qmc5883l core: a QST QMC5883L magnetometer on TwoWire, continuous mode.
//
//   #include <Wire.h>
//   #include <Qmc5883l.h>
//   qmc5883l::Qmc5883l mag;          // uses Wire
//   Wire.begin();  mag.begin();      // 50 Hz, +-200 uT, oversampling 512
//   qmc5883l::Reading r;  if (mag.read(r)) Serial.println(r.x);   // microtesla
#pragma once
#ifdef ARDUINO

#include <Arduino.h>
#include <Wire.h>

#include "qmc5883l_core.h"

namespace qmc5883l {

enum class Rate : uint8_t { Hz10 = 0, Hz50 = 1, Hz100 = 2, Hz200 = 3 };
enum class Range : uint8_t { G2 = 0, G8 = 1 };  // +-200 uT / +-800 uT
enum class Oversampling : uint8_t { X512 = 0, X256 = 1, X128 = 2, X64 = 3 };
enum class Chip : uint8_t { None = 0, Qmc5883l = 1, Hmc5883l = 2, Qmc5883p = 3 };

struct Reading {
  float x, y, z;           // microtesla
  int16_t rawX, rawY, rawZ;
  bool overflow;           // an axis was outside the range: the values are not usable
  bool skipped;            // the chip dropped a sample before this one
};

class Qmc5883l {
 public:
  static constexpr uint8_t ADDRESS = QMC5883L_ADDRESS;

  explicit Qmc5883l(TwoWire& wire = Wire) : wire_(wire) {}

  // Checks the chip ID, resets the chip and starts continuous mode. Call Wire.begin() first.
  // Returns false if no QMC5883L answers at 0x0D (detect() says what is there instead).
  bool begin(Rate rate = Rate::Hz50, Range range = Range::G2, Oversampling osr = Oversampling::X512);

  bool configure(Rate rate, Range range, Oversampling osr);

  // The newest sample. False with lastError() == QMC5883L_E_NOT_READY when there is no new one
  // yet (polling faster than the rate); with QMC5883L_E_BUS call begin() again.
  bool read(Reading& out);

  bool standby();

  bool found() const { return dev_.found != 0; }
  int lastError() const { return lastError_; }  // QMC5883L_OK / QMC5883L_E_*
  const ::qmc5883l_dev& core() const { return dev_; }

  // Which magnetometer answers on this bus (QMC5883L, HMC5883L, QMC5883P or none); reads only.
  Chip detect();

  static float heading(float x, float y) { return qmc5883l_heading_deg(x, y); }

 private:
  static int busRead(void* ctx, uint8_t addr, uint8_t reg, uint8_t* buf, uint8_t len);
  static int busWrite(void* ctx, uint8_t addr, uint8_t reg, uint8_t value);
  static void busDelay(void* ctx, uint32_t ms);
  qmc5883l_bus bus() { return qmc5883l_bus{busRead, busWrite, busDelay, &wire_}; }

  TwoWire& wire_;
  ::qmc5883l_dev dev_{};
  int lastError_ = QMC5883L_E_NOT_INIT;
};

}  // namespace qmc5883l

#endif  // ARDUINO
