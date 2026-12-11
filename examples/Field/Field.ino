// SPDX-License-Identifier: MIT
// Prints the magnetic field (microtesla) and a compass heading five times a second.
// Wiring (D1 mini): VCC -> 3V3, GND -> G, SDA -> D2, SCL -> D1.
#include <Wire.h>
#include <Qmc5883l.h>

qmc5883l::Qmc5883l mag;

void setup() {
  Serial.begin(115200);
  Wire.begin();
  if (!mag.begin()) {
    switch (mag.detect()) {
      case qmc5883l::Chip::Hmc5883l: Serial.println("this board has an HMC5883L (0x1E), not a QMC5883L"); break;
      case qmc5883l::Chip::Qmc5883p: Serial.println("this board has a QMC5883P (0x2C), not a QMC5883L"); break;
      default: Serial.println("no QMC5883L at 0x0D: check the wiring"); break;
    }
  }
}

void loop() {
  qmc5883l::Reading r;
  if (mag.read(r)) {
    Serial.printf("x %7.2f  y %7.2f  z %7.2f uT  heading %5.1f%s\n", r.x, r.y, r.z,
                  qmc5883l::Qmc5883l::heading(r.x, r.y), r.overflow ? "  (overflow)" : "");
  } else if (mag.lastError() == QMC5883L_E_BUS) {
    mag.begin();  // loose wire: look for it again
  }
  delay(200);
}
