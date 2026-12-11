// SPDX-License-Identifier: MIT
// Host test of the Arduino adapter (src/Qmc5883l.cpp) against the fake chip through a TwoWire
// stand-in (tests/arduino): the I2C transactions it makes, units, errors, configure and detect.
#include <cmath>
#include <cstdio>

#include "Arduino.h"
#include "Qmc5883l.h"
#include "Wire.h"
#include "fake_qmc5883l.h"

uint32_t fakeMillis = 0;
TwoWire Wire;

static int failures = 0;
#define CHECK(c)                                                    \
  do {                                                              \
    if (!(c)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c);      \
      ++failures;                                                   \
    }                                                               \
  } while (0)

static bool near(float a, float b, float tol) { return std::fabs(a - b) <= tol; }

int main() {
  FakeQmc5883l chip;
  Wire.target = chip.bus();
  qmc5883l::Qmc5883l mag;  // on Wire

  CHECK(!mag.found());
  qmc5883l::Reading r{};
  CHECK(!mag.read(r));
  CHECK(mag.lastError() == QMC5883L_E_NOT_INIT);

  CHECK(mag.begin());
  CHECK(mag.found());
  CHECK(mag.lastError() == QMC5883L_OK);
  CHECK(chip.regs[QMC5883L_REG_CTRL1] == 0x05);
  CHECK(Wire.repeatedStarts > 0);  // register reads use a repeated start, not a stop
  CHECK(fakeMillis >= 1);          // waited after the soft reset

  // no sample yet
  CHECK(!mag.read(r));
  CHECK(mag.lastError() == QMC5883L_E_NOT_READY);

  // 6000 counts = 0.5 G = 50 uT at 2 G
  chip.sample(6000, -12000, 120);
  CHECK(mag.read(r));
  CHECK(near(r.x, 50.0f, 1e-3f));
  CHECK(near(r.y, -100.0f, 1e-3f));
  CHECK(near(r.z, 1.0f, 1e-3f));
  CHECK(r.rawX == 6000 && r.rawY == -12000 && r.rawZ == 120);
  CHECK(!r.overflow && !r.skipped);

  // 8 G range: 3000 counts per gauss
  CHECK(mag.configure(qmc5883l::Rate::Hz10, qmc5883l::Range::G8, qmc5883l::Oversampling::X64));
  CHECK(chip.regs[QMC5883L_REG_CTRL1] == ((3 << 6) | (1 << 4) | (0 << 2) | 1));
  chip.sample(3000, 0, -1500, true, false);
  CHECK(mag.read(r));
  CHECK(near(r.x, 100.0f, 1e-3f));
  CHECK(near(r.z, -50.0f, 1e-3f));
  CHECK(r.overflow);

  CHECK(mag.standby());
  CHECK(!chip.continuous());

  // a loose wire: read fails with a bus error, begin() finds it again
  chip.present = false;
  chip.sample(1, 1, 1);
  CHECK(!mag.read(r));
  CHECK(mag.lastError() == QMC5883L_E_BUS);
  CHECK(!mag.begin());
  CHECK(mag.lastError() == QMC5883L_E_NOT_FOUND);
  chip.present = true;
  CHECK(mag.begin(qmc5883l::Rate::Hz100));
  CHECK(chip.regs[QMC5883L_REG_CTRL1] == ((0 << 6) | (0 << 4) | (2 << 2) | 1));

  // detect, also for the boards that carry another chip
  CHECK(mag.detect() == qmc5883l::Chip::Qmc5883l);
  FakeQmc5883l hmc = FakeQmc5883l::hmc5883l();
  Wire.target = hmc.bus();
  CHECK(mag.detect() == qmc5883l::Chip::Hmc5883l);
  CHECK(!mag.begin());
  FakeQmc5883l p = FakeQmc5883l::qmc5883p();
  Wire.target = p.bus();
  CHECK(mag.detect() == qmc5883l::Chip::Qmc5883p);
  FakeQmc5883l gone;
  gone.present = false;
  Wire.target = gone.bus();
  CHECK(mag.detect() == qmc5883l::Chip::None);

  CHECK(near(qmc5883l::Qmc5883l::heading(0, 1), 90.0f, 1e-3f));

  if (failures) {
    std::printf("%d failure(s)\n", failures);
    return 1;
  }
  std::printf("qmc5883l adapter: all tests passed\n");
  return 0;
}
