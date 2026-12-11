// SPDX-License-Identifier: MIT
// Host tests (make test): the pure functions and the driver against a fake chip (tests/fake_qmc5883l.h).
#include <cmath>
#include <cstdio>

#include "fake_qmc5883l.h"
#include "qmc5883l_core.h"

static int failures = 0;

#define CHECK(c)                                                    \
  do {                                                              \
    if (!(c)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c);      \
      ++failures;                                                   \
    }                                                               \
  } while (0)

#define CHECK_EQ(actual, expected)                                                          \
  do {                                                                                      \
    long a_ = (long)(actual), e_ = (long)(expected);                                        \
    if (a_ != e_) {                                                                         \
      std::printf("FAIL %s:%d  %s = %ld, expected %ld\n", __FILE__, __LINE__, #actual, a_, e_); \
      ++failures;                                                                           \
    }                                                                                       \
  } while (0)

#define CHECK_NEAR(actual, expected, tol)                                                   \
  do {                                                                                      \
    double a_ = (actual), e_ = (expected);                                                  \
    if (!(std::fabs(a_ - e_) <= (tol))) {                                                   \
      std::printf("FAIL %s:%d  %s = %.6f, expected %.6f (+-%g)\n", __FILE__, __LINE__,     \
                  #actual, a_, e_, (double)(tol));                                          \
      ++failures;                                                                           \
    }                                                                                       \
  } while (0)

static void testCtrl1() {
  // every valid combination: OSR[7:6] RNG[5:4] ODR[3:2] MODE=01
  for (int osr = 0; osr < 4; ++osr)
    for (int rng = 0; rng < 2; ++rng)
      for (int odr = 0; odr < 4; ++odr) {
        qmc5883l_config c = {static_cast<qmc5883l_odr>(odr), static_cast<qmc5883l_range>(rng),
                             static_cast<qmc5883l_osr>(osr)};
        CHECK_EQ(qmc5883l_ctrl1(&c), (osr << 6) | (rng << 4) | (odr << 2) | 1);
      }
  qmc5883l_config def = qmc5883l_default_config();
  CHECK_EQ(qmc5883l_ctrl1(&def), 0x05);  // OSR 512, 2 G, 50 Hz, continuous
  qmc5883l_config bad = {static_cast<qmc5883l_odr>(4), QMC5883L_RANGE_2G, QMC5883L_OSR_512};
  CHECK_EQ(qmc5883l_ctrl1(&bad), 0);
  bad = qmc5883l_config{QMC5883L_ODR_10HZ, static_cast<qmc5883l_range>(2), QMC5883L_OSR_512};
  CHECK_EQ(qmc5883l_ctrl1(&bad), 0);
  CHECK_EQ(qmc5883l_ctrl1(nullptr), 0);
}

static void testParse() {
  const uint8_t d[6] = {0x34, 0x12, 0xFF, 0xFF, 0x00, 0x80};  // 0x1234, -1, -32768
  qmc5883l_raw r = qmc5883l_parse(d, QMC5883L_STATUS_DRDY);
  CHECK_EQ(r.x, 0x1234);
  CHECK_EQ(r.y, -1);
  CHECK_EQ(r.z, -32768);
  CHECK_EQ(r.overflow, 0);
  CHECK_EQ(r.skipped, 0);
  r = qmc5883l_parse(d, QMC5883L_STATUS_DRDY | QMC5883L_STATUS_OVL | QMC5883L_STATUS_DOR);
  CHECK_EQ(r.overflow, 1);
  CHECK_EQ(r.skipped, 1);
}

static void testUnits() {
  CHECK_EQ(qmc5883l_lsb_per_gauss(QMC5883L_RANGE_2G), 12000);
  CHECK_EQ(qmc5883l_lsb_per_gauss(QMC5883L_RANGE_8G), 3000);
  // 12000 counts = 1 G = 100 uT = 100000 nT at 2 G
  CHECK_EQ(qmc5883l_to_nt(12000, QMC5883L_RANGE_2G), 100000);
  CHECK_EQ(qmc5883l_to_nt(-12000, QMC5883L_RANGE_2G), -100000);
  CHECK_EQ(qmc5883l_to_nt(3000, QMC5883L_RANGE_8G), 100000);
  CHECK_EQ(qmc5883l_to_nt(1, QMC5883L_RANGE_2G), 8);    // 8.33
  CHECK_EQ(qmc5883l_to_nt(2, QMC5883L_RANGE_2G), 17);   // 16.67, rounded
  CHECK_EQ(qmc5883l_to_nt(-2, QMC5883L_RANGE_2G), -17);
  CHECK_EQ(qmc5883l_to_nt(32767, QMC5883L_RANGE_8G), 1092233);  // no overflow at the ends
  CHECK_EQ(qmc5883l_to_nt(-32768, QMC5883L_RANGE_8G), -1092267);
  // every count: integer and float conversion agree to half a nanotesla
  for (int c = -32768; c <= 32767; c += 7) {
    for (int rng = 0; rng < 2; ++rng) {
      auto range = static_cast<qmc5883l_range>(rng);
      CHECK_NEAR(qmc5883l_to_nt(static_cast<int16_t>(c), range),
                 qmc5883l_to_ut(static_cast<int16_t>(c), range) * 1000.0, 0.5 + std::fabs(c) * 1e-4);
    }
  }
  CHECK_NEAR(qmc5883l_to_ut(6000, QMC5883L_RANGE_2G), 50.0, 1e-4);
}

static void testHeading() {
  CHECK_NEAR(qmc5883l_heading_deg(1, 0), 0, 1e-3);
  CHECK_NEAR(qmc5883l_heading_deg(0, 1), 90, 1e-3);
  CHECK_NEAR(qmc5883l_heading_deg(-1, 0), 180, 1e-3);
  CHECK_NEAR(qmc5883l_heading_deg(0, -1), 270, 1e-3);
  CHECK_NEAR(qmc5883l_heading_deg(1, -1), 315, 1e-3);
  float h = qmc5883l_heading_deg(1, -1e-9f);
  CHECK(h >= 0.0f && h < 360.0f);
}

static void testInit() {
  FakeQmc5883l chip;
  qmc5883l_bus bus = chip.bus();
  qmc5883l_dev dev{};
  CHECK_EQ(qmc5883l_init(&dev, &bus, nullptr), QMC5883L_OK);
  CHECK_EQ(dev.found, 1);
  // order: soft reset, wait, SET/RESET period, then continuous mode with the default
  CHECK_EQ(chip.log.size(), 3);
  if (chip.log.size() == 3) {
    CHECK_EQ(chip.log[0].reg, QMC5883L_REG_CTRL2);
    CHECK_EQ(chip.log[0].value, 0x80);
    CHECK_EQ(chip.log[1].reg, QMC5883L_REG_PERIOD);
    CHECK_EQ(chip.log[1].value, 0x01);
    CHECK_EQ(chip.log[2].reg, QMC5883L_REG_CTRL1);
    CHECK_EQ(chip.log[2].value, 0x05);
  }
  CHECK(chip.sleptMs >= 1);
  CHECK(chip.continuous());

  // own config
  FakeQmc5883l c2;
  bus = c2.bus();
  qmc5883l_config cfg = {QMC5883L_ODR_200HZ, QMC5883L_RANGE_8G, QMC5883L_OSR_64};
  CHECK_EQ(qmc5883l_init(&dev, &bus, &cfg), QMC5883L_OK);
  CHECK_EQ(c2.regs[QMC5883L_REG_CTRL1], 0xDD);
  CHECK_EQ(dev.config.range, QMC5883L_RANGE_8G);

  // invalid config: nothing written
  FakeQmc5883l c3;
  bus = c3.bus();
  qmc5883l_config bad = {QMC5883L_ODR_10HZ, static_cast<qmc5883l_range>(3), QMC5883L_OSR_512};
  CHECK_EQ(qmc5883l_init(&dev, &bus, &bad), QMC5883L_E_ARG);
  CHECK_EQ(c3.log.size(), 0);
  CHECK_EQ(dev.found, 0);

  // missing callbacks
  qmc5883l_bus none = {nullptr, nullptr, nullptr, nullptr};
  CHECK_EQ(qmc5883l_init(&dev, &none, nullptr), QMC5883L_E_ARG);
  CHECK_EQ(qmc5883l_init(nullptr, &bus, nullptr), QMC5883L_E_ARG);
}

static void testNotFound() {
  qmc5883l_dev dev{};
  // nothing on the bus
  FakeQmc5883l gone;
  gone.present = false;
  qmc5883l_bus bus = gone.bus();
  CHECK_EQ(qmc5883l_init(&dev, &bus, nullptr), QMC5883L_E_NOT_FOUND);
  CHECK_EQ(dev.found, 0);
  // a chip at 0x0D with a wrong ID: never written to
  FakeQmc5883l other;
  other.regs[QMC5883L_REG_CHIP_ID] = 0x42;
  bus = other.bus();
  CHECK_EQ(qmc5883l_init(&dev, &bus, nullptr), QMC5883L_E_NOT_FOUND);
  CHECK_EQ(other.log.size(), 0);
  // an HMC5883L board: not this driver's chip
  FakeQmc5883l hmc = FakeQmc5883l::hmc5883l();
  bus = hmc.bus();
  CHECK_EQ(qmc5883l_init(&dev, &bus, nullptr), QMC5883L_E_NOT_FOUND);
  CHECK_EQ(hmc.log.size(), 0);
}

static void testBusErrorsInInit() {
  // each of the three writes failing gives a bus error and leaves the device not found
  for (int at = 0; at < 3; ++at) {
    FakeQmc5883l chip;
    chip.failWriteAt = at;
    qmc5883l_bus bus = chip.bus();
    qmc5883l_dev dev{};
    CHECK_EQ(qmc5883l_init(&dev, &bus, nullptr), QMC5883L_E_BUS);
    CHECK_EQ(dev.found, 0);
  }
}

static void testRead() {
  FakeQmc5883l chip;
  qmc5883l_bus bus = chip.bus();
  qmc5883l_dev dev{};
  qmc5883l_raw r{};
  CHECK_EQ(qmc5883l_read(&dev, &r), QMC5883L_E_NOT_INIT);
  CHECK_EQ(qmc5883l_init(&dev, &bus, nullptr), QMC5883L_OK);

  // nothing measured yet
  CHECK_EQ(qmc5883l_read(&dev, &r), QMC5883L_E_NOT_READY);

  chip.sample(1200, -2400, 32767);
  CHECK_EQ(qmc5883l_read(&dev, &r), QMC5883L_OK);
  CHECK_EQ(r.x, 1200);
  CHECK_EQ(r.y, -2400);
  CHECK_EQ(r.z, 32767);
  CHECK_EQ(r.overflow, 0);
  CHECK_EQ(r.skipped, 0);

  // the same sample is not returned twice
  CHECK_EQ(qmc5883l_read(&dev, &r), QMC5883L_E_NOT_READY);

  chip.sample(-5, 6, -7, true, true);
  CHECK_EQ(qmc5883l_read(&dev, &r), QMC5883L_OK);
  CHECK_EQ(r.x, -5);
  CHECK_EQ(r.overflow, 1);
  CHECK_EQ(r.skipped, 1);

  // a read error on the status or on the data
  chip.sample(1, 2, 3);
  chip.failReadAt = chip.reads;
  CHECK_EQ(qmc5883l_read(&dev, &r), QMC5883L_E_BUS);
  chip.failReadAt = chip.reads + 1;
  CHECK_EQ(qmc5883l_read(&dev, &r), QMC5883L_E_BUS);

  // a loose wire: bus error, then init again works
  chip.failReadAt = -1;
  chip.present = false;
  chip.sample(1, 2, 3);
  CHECK_EQ(qmc5883l_read(&dev, &r), QMC5883L_E_BUS);
  chip.present = true;
  CHECK_EQ(qmc5883l_init(&dev, &bus, nullptr), QMC5883L_OK);
  chip.sample(9, 8, 7);
  CHECK_EQ(qmc5883l_read(&dev, &r), QMC5883L_OK);
  CHECK_EQ(r.x, 9);

  CHECK_EQ(qmc5883l_read(&dev, nullptr), QMC5883L_E_ARG);
}

static void testConfigureAndStandby() {
  FakeQmc5883l chip;
  qmc5883l_bus bus = chip.bus();
  qmc5883l_dev dev{};
  qmc5883l_config cfg = {QMC5883L_ODR_10HZ, QMC5883L_RANGE_8G, QMC5883L_OSR_256};
  CHECK_EQ(qmc5883l_configure(&dev, &cfg), QMC5883L_E_NOT_INIT);
  CHECK_EQ(qmc5883l_standby(&dev), QMC5883L_E_NOT_INIT);
  CHECK_EQ(qmc5883l_init(&dev, &bus, nullptr), QMC5883L_OK);

  CHECK_EQ(qmc5883l_standby(&dev), QMC5883L_OK);
  CHECK_EQ(chip.regs[QMC5883L_REG_CTRL1], 0x00);
  CHECK(!chip.continuous());

  CHECK_EQ(qmc5883l_configure(&dev, &cfg), QMC5883L_OK);
  CHECK_EQ(chip.regs[QMC5883L_REG_CTRL1], (1 << 6) | (1 << 4) | (0 << 2) | 1);
  CHECK_EQ(dev.config.osr, QMC5883L_OSR_256);
  CHECK(chip.continuous());

  // an invalid setting keeps the old one
  qmc5883l_config bad = {static_cast<qmc5883l_odr>(9), QMC5883L_RANGE_2G, QMC5883L_OSR_512};
  CHECK_EQ(qmc5883l_configure(&dev, &bad), QMC5883L_E_ARG);
  CHECK_EQ(dev.config.range, QMC5883L_RANGE_8G);

  // a failed write keeps the old setting too
  chip.failWriteAt = chip.writes;
  qmc5883l_config two = qmc5883l_default_config();
  CHECK_EQ(qmc5883l_configure(&dev, &two), QMC5883L_E_BUS);
  CHECK_EQ(dev.config.range, QMC5883L_RANGE_8G);
}

static void testDetect() {
  FakeQmc5883l qmc;
  qmc5883l_bus bus = qmc.bus();
  CHECK_EQ(qmc5883l_detect(&bus), QMC5883L_CHIP_QMC5883L);
  FakeQmc5883l hmc = FakeQmc5883l::hmc5883l();
  bus = hmc.bus();
  CHECK_EQ(qmc5883l_detect(&bus), QMC5883L_CHIP_HMC5883L);
  FakeQmc5883l p = FakeQmc5883l::qmc5883p();
  bus = p.bus();
  CHECK_EQ(qmc5883l_detect(&bus), QMC5883L_CHIP_QMC5883P);
  FakeQmc5883l gone;
  gone.present = false;
  bus = gone.bus();
  CHECK_EQ(qmc5883l_detect(&bus), QMC5883L_CHIP_NONE);
  CHECK_EQ(qmc5883l_detect(nullptr), QMC5883L_CHIP_NONE);
  // detect only reads
  CHECK_EQ(qmc.log.size() + hmc.log.size() + p.log.size(), 0);
}

int main() {
  testCtrl1();
  testParse();
  testUnits();
  testHeading();
  testInit();
  testNotFound();
  testBusErrorsInInit();
  testRead();
  testConfigureAndStandby();
  testDetect();
  if (failures) {
    std::printf("%d failure(s)\n", failures);
    return 1;
  }
  std::printf("qmc5883l core: all tests passed\n");
  return 0;
}
