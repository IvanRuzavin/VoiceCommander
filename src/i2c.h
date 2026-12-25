/* Bit-banged I2C master (about 100 kHz) for the codec's control port. */
#ifndef VC_I2C_H
#define VC_I2C_H
#include <stdbool.h>
#include <stdint.h>
void i2c_init(void);
bool i2c_probe(uint8_t addr);
bool i2c_write_reg(uint8_t addr, uint8_t reg, uint8_t value);
bool i2c_read_reg(uint8_t addr, uint8_t reg, uint8_t *value);
#endif
