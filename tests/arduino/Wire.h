// SPDX-License-Identifier: MIT
// A TwoWire stand-in for the host adapter test: it turns the adapter's I2C transactions back into
// register reads and writes on a qmc5883l_bus (the fake chip of tests/fake_qmc5883l.h), the way a real
// QMC5883L sees them: [addr W] reg value (a write), or [addr W] reg, repeated start, [addr R] n bytes.
#pragma once
#include <cstdint>
#include <vector>

#include "qmc5883l_core.h"

class TwoWire {
 public:
  qmc5883l_bus target{};
  int endCalls = 0, repeatedStarts = 0;

  void beginTransmission(uint8_t addr) { addr_ = addr; out_.clear(); }
  size_t write(uint8_t b) { out_.push_back(b); return 1; }
  uint8_t endTransmission(bool stop = true) {
    ++endCalls;
    if (out_.empty()) return 4;
    if (out_.size() == 1) {  // register pointer only: a read follows
      if (stop) return 4;     // the QMC5883L needs a repeated start here, the adapter must not stop
      ++repeatedStarts;
      reg_ = out_[0];
      uint8_t probe;
      return target.read(target.ctx, addr_, reg_, &probe, 0) ? 2 : 0;  // NACK on the address
    }
    for (size_t i = 1; i < out_.size(); ++i)
      if (target.write(target.ctx, addr_, static_cast<uint8_t>(out_[0] + i - 1), out_[i])) return 2;
    return 0;
  }
  uint8_t requestFrom(uint8_t addr, uint8_t n) {
    in_.assign(n, 0);
    pos_ = 0;
    if (target.read(target.ctx, addr, reg_, in_.data(), n)) {
      in_.clear();
      return 0;
    }
    return n;
  }
  int read() { return pos_ < in_.size() ? in_[pos_++] : -1; }

 private:
  uint8_t addr_ = 0, reg_ = 0;
  std::vector<uint8_t> out_, in_;
  size_t pos_ = 0;
};

extern TwoWire Wire;
