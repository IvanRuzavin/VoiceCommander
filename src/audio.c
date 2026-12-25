/*
 * The MIC board has no master clock for the DA7218, so the MCU makes all of
 * them: GPT2 divides PCLKD down to the 64 fs bit clock, SSIE0 drives BCLK and
 * LRCK from it, and the codec's PLL locks to LRCK (its "SRM" mode).
 */
#include "audio.h"
#include "hw.h"
#include "i2c.h"

#define CODEC_ADDR      0x1A
#define EVENT_SSI0_RXI  0x074
#define BLOCK           16U     /* FIFO halfwords per interrupt, 8 frames */
#define RING_FRAMES     8192U   /* half a second */

static audio_frame_t ring[RING_FRAMES];
static volatile uint32_t head, tail, overruns;
static const uint8_t *volatile play_pos;
static volatile size_t play_left;
static int rx_slot;

uint8_t codec_read(uint8_t reg)
{
    uint8_t v = 0;
    i2c_read_reg(CODEC_ADDR, reg, &v);
    return v;
}

bool codec_write(uint8_t reg, uint8_t value) { return i2c_write_reg(CODEC_ADDR, reg, value); }

int16_t mulaw_decode(uint8_t ulaw)
{
    ulaw = (uint8_t)~ulaw;
    int v = ((((ulaw & 15) << 3) + 132) << ((ulaw >> 4) & 7)) - 132;
    return (int16_t)(ulaw & 0x80 ? -v : v);
}

static void ssi_isr(void)
{
    irq_ack(rx_slot);
    while (((R_SSI0->SSIFSR >> 8) & 0x3FU) >= BLOCK) {
        for (unsigned i = 0; i < BLOCK / 2U; ++i) {
            audio_frame_t f;
            f.left = (int16_t)R_SSI0->SSIFRDR16;
            f.right = (int16_t)R_SSI0->SSIFRDR16;
            uint32_t next = (head + 1U) % RING_FRAMES;
            if (next == tail) {
                overruns++;
            } else {
                ring[head] = f;
                head = next;
            }
            /* Transmit runs on the same clock, so it is refilled in step. */
            int16_t out = 0;
            if (play_left) {
                out = mulaw_decode(*play_pos++);
                play_left--;
            }
            R_SSI0->SSIFTDR16 = (uint16_t)out;
            R_SSI0->SSIFTDR16 = (uint16_t)out;
        }
    }
    R_SSI0->SSIFSR &= ~((1U << 0) | (1U << 16));
}

static void bit_clock_start(void)
{
    /* PCLKD 60 -> 120 MHz (its maximum) for a finer divider. */
    R_SYSTEM->PRCR = 0xA501;
    R_SYSTEM->SCKDIVCR = (R_SYSTEM->SCKDIVCR & ~0xFUL) | 2U;
    (void)R_SYSTEM->SCKDIVCR;
    R_SYSTEM->PRCR = 0xA500;

    R_MSTP->MSTPCRE &= ~(1U << 29);
    (void)R_MSTP->MSTPCRE;
    R_GPT2->GTWP = 0xA500;
    R_GPT2->GTCR = 0;                       /* saw-tooth PWM, PCLKD / 1 */
    R_GPT2->GTUDDTYC = 1;                   /* count up */
    R_GPT2->GTPR = 117U - 1U;               /* 120 MHz / 117 = 64 * 16026 Hz */
    R_GPT2->GTCNT = 0;
    R_GPT2->GTCCR[0] = 58;
    R_GPT2->GTCCR[2] = 58;
    R_GPT2->GTIOR = 0x06U | (1U << 8);      /* GTIOC2A, internal only: no pin selected */
    R_GPT2->GTCR = 1;
}

static void i2s_start(void)
{
    R_MSTP->MSTPCRC &= ~(1U << 8);
    (void)R_MSTP->MSTPCRC;
    for (unsigned bit = 12; bit <= 15; ++bit) {
        pin_config(PIN(1, bit), PFS_PERIPH(0x12) | PFS_DRIVE_HIGH);
    }
    R_SSI0->SSICR = 0;
    R_SSI0->SSIFCR = (1U << 16) | 3U;
    while (!(R_SSI0->SSIFCR & (1U << 16))) { }
    R_SSI0->SSIFCR = 3U;
    while (R_SSI0->SSIFCR & (1U << 16)) { }

    R_SSI0->SSICR = (1U << 30) |            /* clock from GTIOC2A */
                    (1U << 14) |            /* drive BCLK and LRCK */
                    (3U << 16) | (1U << 19);/* 32-bit slots, 16-bit data, I2S framing */
    R_SSI0->SSIOFR = 1U << 8;
    R_SSI0->SSISCR = (BLOCK - 1U);
    R_SSI0->SSIFCR = 1U << 31;              /* FIFOs out of reset, clock on */
    /* Two blocks: one is still queued when the receive interrupt adds the next. If the
     * transmitter ever runs dry it stays silent until it is restarted. */
    for (unsigned i = 0; i < 2U * BLOCK; ++i) R_SSI0->SSIFTDR16 = 0;

    rx_slot = irq_attach(EVENT_SSI0_RXI, ssi_isr, 1);
    R_SSI0->SSIFCR |= 1U << 2;              /* RIE */
    R_SSI0->SSICR |= 3U;                    /* REN and TEN together */
}

static bool codec_start(void)
{
    if (codec_read(0x04) != 0x23 || codec_read(0x05) != 0x39) return false;
    codec_write(0x09, 0x80);                /* soft reset */
    delay_ms(20);
    codec_write(0x00, 0x01);                /* system active */
    codec_write(0xDC, 0x08);                /* references */
    codec_write(0xE1, 0x80);                /* digital LDO */
    delay_ms(20);
    codec_write(0x0B, 0x55);                /* ADC and DAC at 16 kHz */
    codec_write(0x90, 0x01);                /* clock slave, 64 BCLK per frame */
    codec_write(0x8C, 0xA0);                /* DAI on: I2S, 16 bit, 2 channels */
    codec_write(0x92, 0x00);
    codec_write(0x93, 0x00);
    codec_write(0x94, 0x20);
    codec_write(0x91, 0x82);                /* PLL locked to LRCK */
    codec_write(0x98, 0x40);                /* calibrate the reference oscillator */
    codec_write(0x98, 0xC0);
    codec_write(0x0C, 0x02);                /* sample engine follows the DAI */

    /* Microphones: DMIC1 left/right -> input filters 1L/1R -> DAI. */
    codec_write(0xFC, 0x55);
    codec_write(0xFD, 0x11);                /* microphone supplies */
    codec_write(0xF0, 0xC0);
    codec_write(0xBC, 0x80);                /* high-pass removes the DC offset */
    codec_write(0x18, 0x80);
    codec_write(0x19, 0x80);
    codec_write(0x5C, 0x01);
    codec_write(0x64, 0x02);

    /* Playback: DAI left/right -> output filters -> mixout -> headphone amp. */
    codec_write(0x6C, 0x20);
    codec_write(0x74, 0x40);
    codec_write(0xE8, 0x01);
    codec_write(0xE9, 0x02);
    codec_write(0x20, 0x80);
    codec_write(0x21, 0x80);
    codec_write(0xAC, 0xE0);                /* charge pump */
    codec_write(0xCC, 0x80);
    codec_write(0xCE, 0x80);
    audio_set_volume(-6);                  /* above 0 dB the amplifier overloads */
    codec_write(0xD0, 0xA8);
    codec_write(0xD2, 0xA8);

    for (int i = 0; i < 50; ++i) {
        if (codec_read(0x95) & 0x80) return true;
        delay_ms(10);
    }
    return false;
}

bool audio_init(void)
{
    i2c_init();
    bit_clock_start();
    i2s_start();
    return codec_start();
}

size_t audio_read(audio_frame_t *frames, size_t max)
{
    size_t n = 0;
    while (n < max && tail != head) {
        frames[n++] = ring[tail];
        tail = (tail + 1U) % RING_FRAMES;
    }
    return n;
}

void audio_discard(void) { tail = head; }
uint32_t audio_overruns(void) { return overruns; }

void audio_play(const uint8_t *mulaw, size_t samples)
{
    play_left = 0;
    play_pos = mulaw;
    play_left = samples;
}

bool audio_playing(void) { return play_left != 0; }

void audio_set_volume(int db)
{
    if (db < -57) db = -57;
    if (db > 6) db = 6;
    uint8_t gain = (uint8_t)(db + 57);
    codec_write(0xD1, gain);
    codec_write(0xD3, gain);
}
