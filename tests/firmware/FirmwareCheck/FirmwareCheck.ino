// SPDX-License-Identifier: MIT
// Link check (make firmware-check): the adapter, configure, standby, detect and helpers against the
// packaged library.
#include <Wire.h>
#include <Qmc5883l.h>

qmc5883l::Qmc5883l mag(Wire);

void setup() {
  Serial.begin(115200);
  Wire.begin();
  Serial.println(static_cast<int>(mag.detect()));
  mag.begin(qmc5883l::Rate::Hz10, qmc5883l::Range::G8, qmc5883l::Oversampling::X256);
  mag.configure(qmc5883l::Rate::Hz50, qmc5883l::Range::G2, qmc5883l::Oversampling::X512);
  qmc5883l::Reading r{};
  if (mag.read(r)) Serial.println(qmc5883l::Qmc5883l::heading(r.x, r.y));
  Serial.println(qmc5883l_to_nt(r.rawX, QMC5883L_RANGE_2G));
  mag.standby();
  Serial.println(mag.lastError());
}

void loop() {}
