#include "i2c.h"
#include "hw.h"

static void scl(bool v) { pin_write(PIN_CODEC_SCL, v); delay_us(4); }
static void sda(bool v) { pin_write(PIN_CODEC_SDA, v); delay_us(2); }

void i2c_init(void)
{
    pin_config(PIN_CODEC_SCL, PFS_OUT | PFS_OPEN_DRAIN | PFS_HIGH);
    pin_config(PIN_CODEC_SDA, PFS_OUT | PFS_OPEN_DRAIN | PFS_HIGH);
    for (int i = 0; i < 9; ++i) { scl(false); scl(true); }  /* release a stuck slave */
}

static void start(void) { sda(true); scl(true); sda(false); delay_us(4); scl(false); }
static void stop(void)  { sda(false); scl(true); sda(true); delay_us(4); }

static bool put(uint8_t byte)
{
    for (int i = 0; i < 8; ++i, byte <<= 1) { sda(byte & 0x80); scl(true); scl(false); }
    sda(true);
    scl(true);
    bool ack = !pin_read(PIN_CODEC_SDA);
    scl(false);
    return ack;
}

static uint8_t get_nack(void)
{
    uint8_t v = 0;
    sda(true);
    for (int i = 0; i < 8; ++i) { scl(true); v = (uint8_t)((v << 1) | pin_read(PIN_CODEC_SDA)); scl(false); }
    scl(true); scl(false);
    return v;
}

bool i2c_probe(uint8_t addr)
{
    start();
    bool ok = put((uint8_t)(addr << 1));
    stop();
    return ok;
}

bool i2c_write_reg(uint8_t addr, uint8_t reg, uint8_t value)
{
    start();
    bool ok = put((uint8_t)(addr << 1)) && put(reg) && put(value);
    stop();
    return ok;
}

bool i2c_read_reg(uint8_t addr, uint8_t reg, uint8_t *value)
{
    start();
    bool ok = put((uint8_t)(addr << 1)) && put(reg);
    if (ok) {
        start();
        ok = put((uint8_t)((addr << 1) | 1));
        if (ok) *value = get_nack();
    }
    stop();
    return ok;
}
