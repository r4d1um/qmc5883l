/* SPDX-License-Identifier: MIT */
#include "qmc5883l_core.h"

#include <math.h>
#include <stddef.h>

#define MODE_CONTINUOUS 0x01u
#define SOFT_RESET      0x80u
#define PERIOD_VALUE    0x01u /* datasheet: "recommended to be 0x01" */
#define RESET_WAIT_MS   2u    /* power-on/reset completes within 350 us */

#define HMC5883L_ADDRESS 0x1Eu
#define QMC5883P_ADDRESS 0x2Cu

qmc5883l_config qmc5883l_default_config(void) {
    qmc5883l_config c = {QMC5883L_ODR_50HZ, QMC5883L_RANGE_2G, QMC5883L_OSR_512};
    return c;
}

static int valid(const qmc5883l_config *c) {
    return (unsigned)c->odr <= 3u && (unsigned)c->range <= 1u && (unsigned)c->osr <= 3u;
}

uint8_t qmc5883l_ctrl1(const qmc5883l_config *cfg) {
    if (cfg == NULL || !valid(cfg)) return 0;
    return (uint8_t)(((unsigned)cfg->osr << 6) | ((unsigned)cfg->range << 4) | ((unsigned)cfg->odr << 2) |
                     MODE_CONTINUOUS);
}

qmc5883l_raw qmc5883l_parse(const uint8_t data[6], uint8_t status) {
    qmc5883l_raw r;
    r.x = (int16_t)(uint16_t)((uint16_t)data[0] | ((uint16_t)data[1] << 8));
    r.y = (int16_t)(uint16_t)((uint16_t)data[2] | ((uint16_t)data[3] << 8));
    r.z = (int16_t)(uint16_t)((uint16_t)data[4] | ((uint16_t)data[5] << 8));
    r.overflow = (status & QMC5883L_STATUS_OVL) ? 1u : 0u;
    r.skipped = (status & QMC5883L_STATUS_DOR) ? 1u : 0u;
    return r;
}

int32_t qmc5883l_lsb_per_gauss(qmc5883l_range range) {
    return range == QMC5883L_RANGE_8G ? 3000 : 12000;
}

int32_t qmc5883l_to_nt(int16_t counts, qmc5883l_range range) {
    /* 1 G = 100000 nT: 100000/12000 = 25/3, 100000/3000 = 100/3; rounded half away from zero */
    int32_t num = (int32_t)counts * (range == QMC5883L_RANGE_8G ? 100 : 25);
    return num >= 0 ? (num + 1) / 3 : -((-num + 1) / 3);
}

static int wr(qmc5883l_dev *dev, uint8_t reg, uint8_t value) {
    return dev->bus.write(dev->bus.ctx, QMC5883L_ADDRESS, reg, value) ? QMC5883L_E_BUS : QMC5883L_OK;
}

int qmc5883l_init(qmc5883l_dev *dev, const qmc5883l_bus *bus, const qmc5883l_config *cfg) {
    qmc5883l_config def = qmc5883l_default_config();
    uint8_t id = 0;
    int err;
    if (dev == NULL) return QMC5883L_E_ARG;
    dev->found = 0; /* a failed init never leaves an old "found" behind */
    if (bus == NULL || bus->read == NULL || bus->write == NULL || bus->delay_ms == NULL) return QMC5883L_E_ARG;
    if (cfg == NULL) cfg = &def;
    if (!valid(cfg)) return QMC5883L_E_ARG;
    dev->bus = *bus;
    dev->config = *cfg;
    if (bus->read(bus->ctx, QMC5883L_ADDRESS, QMC5883L_REG_CHIP_ID, &id, 1)) return QMC5883L_E_NOT_FOUND;
    if (id != QMC5883L_CHIP_ID) return QMC5883L_E_NOT_FOUND;
    if ((err = wr(dev, QMC5883L_REG_CTRL2, SOFT_RESET)) != QMC5883L_OK) return err;
    bus->delay_ms(bus->ctx, RESET_WAIT_MS);
    if ((err = wr(dev, QMC5883L_REG_PERIOD, PERIOD_VALUE)) != QMC5883L_OK) return err;
    if ((err = wr(dev, QMC5883L_REG_CTRL1, qmc5883l_ctrl1(cfg))) != QMC5883L_OK) return err;
    dev->found = 1;
    return QMC5883L_OK;
}

int qmc5883l_configure(qmc5883l_dev *dev, const qmc5883l_config *cfg) {
    int err;
    if (dev == NULL || cfg == NULL || !valid(cfg)) return QMC5883L_E_ARG;
    if (!dev->found) return QMC5883L_E_NOT_INIT;
    if ((err = wr(dev, QMC5883L_REG_CTRL1, qmc5883l_ctrl1(cfg))) != QMC5883L_OK) return err;
    dev->config = *cfg;
    return QMC5883L_OK;
}

int qmc5883l_standby(qmc5883l_dev *dev) {
    if (dev == NULL) return QMC5883L_E_ARG;
    if (!dev->found) return QMC5883L_E_NOT_INIT;
    return wr(dev, QMC5883L_REG_CTRL1, 0x00u);
}

int qmc5883l_read(qmc5883l_dev *dev, qmc5883l_raw *out) {
    uint8_t status = 0, data[6];
    if (dev == NULL || out == NULL) return QMC5883L_E_ARG;
    if (!dev->found) return QMC5883L_E_NOT_INIT;
    if (dev->bus.read(dev->bus.ctx, QMC5883L_ADDRESS, QMC5883L_REG_STATUS, &status, 1)) return QMC5883L_E_BUS;
    if (!(status & QMC5883L_STATUS_DRDY)) return QMC5883L_E_NOT_READY;
    if (dev->bus.read(dev->bus.ctx, QMC5883L_ADDRESS, QMC5883L_REG_DATA, data, 6)) return QMC5883L_E_BUS;
    *out = qmc5883l_parse(data, status);
    return QMC5883L_OK;
}

qmc5883l_chip qmc5883l_detect(const qmc5883l_bus *bus) {
    uint8_t b[3] = {0, 0, 0};
    if (bus == NULL || bus->read == NULL) return QMC5883L_CHIP_NONE;
    if (!bus->read(bus->ctx, QMC5883L_ADDRESS, QMC5883L_REG_CHIP_ID, b, 1) && b[0] == QMC5883L_CHIP_ID)
        return QMC5883L_CHIP_QMC5883L;
    if (!bus->read(bus->ctx, HMC5883L_ADDRESS, 0x0Au, b, 3) && b[0] == 'H' && b[1] == '4' && b[2] == '3')
        return QMC5883L_CHIP_HMC5883L;
    b[0] = 0;
    if (!bus->read(bus->ctx, QMC5883P_ADDRESS, 0x00u, b, 1) && b[0] == 0x80u) return QMC5883L_CHIP_QMC5883P;
    return QMC5883L_CHIP_NONE;
}

float qmc5883l_to_ut(int16_t counts, qmc5883l_range range) {
    return (float)counts * 100.0f / (float)qmc5883l_lsb_per_gauss(range);
}

float qmc5883l_heading_deg(float x, float y) {
    float h = atan2f(y, x) * 57.29577951f;
    if (h < 0.0f) h += 360.0f;
    if (h >= 360.0f) h -= 360.0f;
    return h;
}
