/*
 * SPDX-License-Identifier: MIT
 *
 * qmc5883l_core - driver core for the QST QMC5883L 3-axis magnetometer, C99.
 *
 * The core knows the chip (chip ID, soft reset, SET/RESET period, control register, status,
 * data registers) but no hardware: the caller passes a bus with three callbacks (register read,
 * register write, delay). The Arduino adapter Qmc5883l.h wires it to TwoWire. No malloc.
 * Floats only in the optional helpers at the end.
 *
 * Continuous mode: the chip measures at the output data rate (10/50/100/200 Hz) and the caller
 * reads the newest sample. Typical use: a compass, or counting the turns of a magnet (the last
 * digit roll of a gas meter) from the rising and falling field.
 *
 * Many "HMC5883L" breakouts (GY-271) carry a QMC5883L (0x0D) instead, some a QMC5883P (0x2C);
 * the three chips have different registers. qmc5883l_detect() says which one answers.
 */
#ifndef QMC5883L_CORE_H
#define QMC5883L_CORE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define QMC5883L_VERSION "1.0.0"

#define QMC5883L_ADDRESS  0x0Du /* fixed */
#define QMC5883L_CHIP_ID  0xFFu /* register 0x0D */

/* Registers (datasheet 9.2) */
#define QMC5883L_REG_DATA     0x00u /* X LSB, X MSB, Y LSB, Y MSB, Z LSB, Z MSB */
#define QMC5883L_REG_STATUS   0x06u
#define QMC5883L_REG_TEMP     0x07u /* LSB, MSB: relative only, 100 LSB/degC, offset not trimmed */
#define QMC5883L_REG_CTRL1    0x09u /* OSR[7:6] RNG[5:4] ODR[3:2] MODE[1:0] */
#define QMC5883L_REG_CTRL2    0x0Au /* SOFT_RST[7] ROL_PNT[6] INT_ENB[0] */
#define QMC5883L_REG_PERIOD   0x0Bu /* SET/RESET period, datasheet: write 0x01 */
#define QMC5883L_REG_CHIP_ID  0x0Du

#define QMC5883L_STATUS_DRDY  0x01u /* new data */
#define QMC5883L_STATUS_OVL   0x02u /* a value was outside the range */
#define QMC5883L_STATUS_DOR   0x04u /* data skipped: a sample was not read in time */

/* Errors (negative), 0 = success */
#define QMC5883L_OK           0
#define QMC5883L_E_BUS       -1 /* the bus callback failed (no ACK, short read) */
#define QMC5883L_E_NOT_FOUND -2 /* no QMC5883L at 0x0D (see qmc5883l_detect) */
#define QMC5883L_E_NOT_READY -3 /* no new sample since the last read: read again later */
#define QMC5883L_E_NOT_INIT  -4 /* qmc5883l_init() did not succeed */
#define QMC5883L_E_ARG       -5 /* a setting outside its range */

typedef enum { QMC5883L_ODR_10HZ = 0, QMC5883L_ODR_50HZ = 1, QMC5883L_ODR_100HZ = 2, QMC5883L_ODR_200HZ = 3 } qmc5883l_odr;
typedef enum { QMC5883L_RANGE_2G = 0, QMC5883L_RANGE_8G = 1 } qmc5883l_range; /* +-200 uT / +-800 uT */
typedef enum { QMC5883L_OSR_512 = 0, QMC5883L_OSR_256 = 1, QMC5883L_OSR_128 = 2, QMC5883L_OSR_64 = 3 } qmc5883l_osr;

/* What answered on the bus (qmc5883l_detect). */
typedef enum {
    QMC5883L_CHIP_NONE = 0,
    QMC5883L_CHIP_QMC5883L = 1, /* 0x0D, register 0x0D = 0xFF: this driver */
    QMC5883L_CHIP_HMC5883L = 2, /* 0x1E, identification "H43" at 0x0A: Honeywell, other registers */
    QMC5883L_CHIP_QMC5883P = 3  /* 0x2C, chip ID 0x80 at 0x00: QST's successor, other registers */
} qmc5883l_chip;

typedef struct {
    /* Read len bytes starting at register reg of the device at addr (I2C: write reg, repeated
     * start, read). Returns 0 on success, non-zero on a bus error. */
    int (*read)(void *ctx, uint8_t addr, uint8_t reg, uint8_t *buf, uint8_t len);
    /* Write one byte to register reg. Returns 0 on success. */
    int (*write)(void *ctx, uint8_t addr, uint8_t reg, uint8_t value);
    /* Wait at least ms milliseconds. */
    void (*delay_ms)(void *ctx, uint32_t ms);
    void *ctx;
} qmc5883l_bus;

typedef struct {
    qmc5883l_odr   odr;
    qmc5883l_range range;
    qmc5883l_osr   osr;
} qmc5883l_config;

/* One sample, raw counts: 12000 LSB/G at 2 G, 3000 LSB/G at 8 G (1 G = 100 uT). */
typedef struct {
    int16_t x, y, z;
    uint8_t overflow; /* 1: at least one axis was outside the range, its value is not usable */
    uint8_t skipped;  /* 1: the chip dropped a sample before this one (read faster or lower the rate) */
} qmc5883l_raw;

typedef struct {
    qmc5883l_bus    bus;
    uint8_t         found; /* 1 after a successful init */
    qmc5883l_config config;
} qmc5883l_dev;

/* Default: 50 Hz, 2 G (+-200 uT), oversampling 512 (the least noise). */
qmc5883l_config qmc5883l_default_config(void);

/* Checks the chip ID at 0x0D, soft-resets the chip, writes the SET/RESET period and starts
 * continuous mode with cfg (NULL = default). Returns QMC5883L_OK or an error. */
int qmc5883l_init(qmc5883l_dev *dev, const qmc5883l_bus *bus, const qmc5883l_config *cfg);

/* Changes rate, range and oversampling; written to the chip at once. */
int qmc5883l_configure(qmc5883l_dev *dev, const qmc5883l_config *cfg);

/* Reads the newest sample. QMC5883L_E_NOT_READY when the chip has no new one since the last
 * read (normal when polling faster than the data rate). On QMC5883L_E_BUS call init again. */
int qmc5883l_read(qmc5883l_dev *dev, qmc5883l_raw *out);

/* Stops measuring (standby, lowest current); qmc5883l_configure() starts it again. */
int qmc5883l_standby(qmc5883l_dev *dev);

/* Which magnetometer answers on the bus: QMC5883L (0x0D), HMC5883L (0x1E) or QMC5883P (0x2C).
 * Reads only, writes nothing. For a clear message when a breakout carries another chip. */
qmc5883l_chip qmc5883l_detect(const qmc5883l_bus *bus);

/* --- pure functions, exposed for tests and custom buses ------------------------------------- */

/* Control register 1 for continuous mode with cfg; 0 = not a valid cfg (0 is standby). */
uint8_t qmc5883l_ctrl1(const qmc5883l_config *cfg);
/* 6 data bytes (little endian X, Y, Z) and the status byte to a sample. */
qmc5883l_raw qmc5883l_parse(const uint8_t data[6], uint8_t status);
/* Counts per gauss for a range: 12000 (2 G) or 3000 (8 G). */
int32_t qmc5883l_lsb_per_gauss(qmc5883l_range range);
/* Raw counts to nanotesla (exact for both ranges: 2 G -> 25/3 nT per count, 8 G -> 100/3). */
int32_t qmc5883l_to_nt(int16_t counts, qmc5883l_range range);

/* --- float helpers ---------------------------------------------------------------------------- */

float qmc5883l_to_ut(int16_t counts, qmc5883l_range range); /* microtesla */
/* Compass heading in degrees 0..360 from X and Y (sensor flat, no tilt or declination). */
float qmc5883l_heading_deg(float x, float y);

#ifdef __cplusplus
}
#endif

#endif /* QMC5883L_CORE_H */
