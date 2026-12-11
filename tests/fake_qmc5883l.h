// SPDX-License-Identifier: MIT
// A fake QMC5883L on a fake I2C bus for the host tests: register file with the chip ID, soft reset,
// data ready that clears when the data is read, overflow and skipped-data flags, a log of every
// register write, and switches to make the bus fail. The same fake stands in for an HMC5883L or a
// QMC5883P (other address, other ID registers) for the detect tests.
#pragma once
#include <cstdint>
#include <cstring>
#include <vector>

#include "qmc5883l_core.h"

struct FakeQmc5883l {
  uint8_t address = QMC5883L_ADDRESS;
  uint8_t regs[256] = {};
  bool present = true;
  int failReadAt = -1;   // n-th read fails (0-based), -1 = never
  int failWriteAt = -1;
  int reads = 0, writes = 0, resets = 0;
  uint32_t sleptMs = 0;
  struct Write { uint8_t reg, value; };
  std::vector<Write> log;

  FakeQmc5883l() { regs[QMC5883L_REG_CHIP_ID] = QMC5883L_CHIP_ID; }

  static FakeQmc5883l hmc5883l() {
    FakeQmc5883l f;
    f.address = 0x1E;
    f.regs[QMC5883L_REG_CHIP_ID] = 0;
    f.regs[0x0A] = 'H'; f.regs[0x0B] = '4'; f.regs[0x0C] = '3';
    return f;
  }
  static FakeQmc5883l qmc5883p() {
    FakeQmc5883l f;
    f.address = 0x2C;
    f.regs[QMC5883L_REG_CHIP_ID] = 0;
    f.regs[0x00] = 0x80;
    return f;
  }

  // A new sample: data registers, data ready, and the overflow / skipped flags.
  void sample(int16_t x, int16_t y, int16_t z, bool overflow = false, bool skipped = false) {
    put(0, x); put(2, y); put(4, z);
    regs[QMC5883L_REG_STATUS] = static_cast<uint8_t>(QMC5883L_STATUS_DRDY | (overflow ? QMC5883L_STATUS_OVL : 0) |
                                                     (skipped ? QMC5883L_STATUS_DOR : 0));
  }
  bool continuous() const { return (regs[QMC5883L_REG_CTRL1] & 0x03) == 0x01; }

  qmc5883l_bus bus() { return qmc5883l_bus{&FakeQmc5883l::rd, &FakeQmc5883l::wr, &FakeQmc5883l::sleep, this}; }

 private:
  void put(int at, int16_t v) {
    regs[at] = static_cast<uint8_t>(static_cast<uint16_t>(v) & 0xFF);
    regs[at + 1] = static_cast<uint8_t>(static_cast<uint16_t>(v) >> 8);
  }

  static int rd(void* ctx, uint8_t addr, uint8_t reg, uint8_t* buf, uint8_t len) {
    auto* f = static_cast<FakeQmc5883l*>(ctx);
    if (f->failReadAt == f->reads++) return 1;
    if (!f->present || addr != f->address) return 1;  // no ACK
    bool data = false;
    for (uint8_t i = 0; i < len; ++i) {
      uint8_t r = static_cast<uint8_t>(reg + i);
      buf[i] = f->regs[r];
      if (r <= 0x05) data = true;
    }
    // datasheet: DRDY (and DOR) clear once the data registers are read
    if (data) f->regs[QMC5883L_REG_STATUS] &= static_cast<uint8_t>(~(QMC5883L_STATUS_DRDY | QMC5883L_STATUS_DOR));
    return 0;
  }
  static int wr(void* ctx, uint8_t addr, uint8_t reg, uint8_t value) {
    auto* f = static_cast<FakeQmc5883l*>(ctx);
    if (f->failWriteAt == f->writes++) return 1;
    if (!f->present || addr != f->address) return 1;
    f->log.push_back({reg, value});
    if (reg == QMC5883L_REG_CTRL2 && (value & 0x80)) {  // soft reset: control registers back to 0
      ++f->resets;
      f->regs[QMC5883L_REG_CTRL1] = f->regs[QMC5883L_REG_CTRL2] = f->regs[QMC5883L_REG_PERIOD] = 0;
      f->regs[QMC5883L_REG_STATUS] = 0;
      return 0;
    }
    f->regs[reg] = value;
    return 0;
  }
  static void sleep(void* ctx, uint32_t ms) { static_cast<FakeQmc5883l*>(ctx)->sleptMs += ms; }
};
