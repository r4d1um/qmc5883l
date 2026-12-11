// SPDX-License-Identifier: MIT
#ifdef ARDUINO
#include "Qmc5883l.h"

namespace qmc5883l {

int Qmc5883l::busRead(void* ctx, uint8_t addr, uint8_t reg, uint8_t* buf, uint8_t len) {
  TwoWire& w = *static_cast<TwoWire*>(ctx);
  w.beginTransmission(addr);
  w.write(reg);
  if (w.endTransmission(false) != 0) return 1;  // repeated start
  if (w.requestFrom(addr, len) != len) return 1;
  for (uint8_t i = 0; i < len; ++i) buf[i] = static_cast<uint8_t>(w.read());
  return 0;
}

int Qmc5883l::busWrite(void* ctx, uint8_t addr, uint8_t reg, uint8_t value) {
  TwoWire& w = *static_cast<TwoWire*>(ctx);
  w.beginTransmission(addr);
  w.write(reg);
  w.write(value);
  return w.endTransmission() == 0 ? 0 : 1;
}

void Qmc5883l::busDelay(void*, uint32_t ms) { delay(ms); }

static qmc5883l_config makeConfig(Rate rate, Range range, Oversampling osr) {
  return qmc5883l_config{static_cast<qmc5883l_odr>(rate), static_cast<qmc5883l_range>(range),
                         static_cast<qmc5883l_osr>(osr)};
}

bool Qmc5883l::begin(Rate rate, Range range, Oversampling osr) {
  const qmc5883l_bus b = bus();
  const qmc5883l_config c = makeConfig(rate, range, osr);
  lastError_ = qmc5883l_init(&dev_, &b, &c);
  return lastError_ == QMC5883L_OK;
}

bool Qmc5883l::configure(Rate rate, Range range, Oversampling osr) {
  const qmc5883l_config c = makeConfig(rate, range, osr);
  lastError_ = qmc5883l_configure(&dev_, &c);
  return lastError_ == QMC5883L_OK;
}

bool Qmc5883l::read(Reading& out) {
  qmc5883l_raw r;
  lastError_ = qmc5883l_read(&dev_, &r);
  if (lastError_ != QMC5883L_OK) return false;
  const qmc5883l_range range = dev_.config.range;
  out.rawX = r.x;
  out.rawY = r.y;
  out.rawZ = r.z;
  out.x = qmc5883l_to_ut(r.x, range);
  out.y = qmc5883l_to_ut(r.y, range);
  out.z = qmc5883l_to_ut(r.z, range);
  out.overflow = r.overflow != 0;
  out.skipped = r.skipped != 0;
  return true;
}

bool Qmc5883l::standby() {
  lastError_ = qmc5883l_standby(&dev_);
  return lastError_ == QMC5883L_OK;
}

Chip Qmc5883l::detect() {
  const qmc5883l_bus b = bus();
  return static_cast<Chip>(qmc5883l_detect(&b));
}

}  // namespace qmc5883l

#endif  // ARDUINO
