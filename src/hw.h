/* Low-level helpers for the VK-RA8M1: pins, interrupts, console, time. */
#ifndef VC_HW_H
#define VC_HW_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "mcu.h"

#define PIN(port, bit)  (((port) << 8) | (bit))

/* VK-RA8M1 V2 user's manual, table 3. */
#define PIN_LED_RED     PIN(4, 4)
#define PIN_LED_GREEN   PIN(4, 5)
#define PIN_LED_BLUE    PIN(4, 6)
#define PIN_BUTTON      PIN(4, 0)
#define PIN_MIC_BOARD_N PIN(6, 0)   /* low while the MIC board is plugged in */
#define PIN_CODEC_SCL   PIN(2, 5)
#define PIN_CODEC_SDA   PIN(2, 6)

/* PFS register bits. */
#define PFS_HIGH        (1U << 0)
#define PFS_OUT         (1U << 2)
#define PFS_PULLUP      (1U << 4)
#define PFS_OPEN_DRAIN  (1U << 6)
#define PFS_DRIVE_HIGH  (3U << 10)
#define PFS_ANALOG      (1U << 15)
#define PFS_PERIPH(sel) ((1U << 16) | ((uint32_t)(sel) << 24))

void hw_init(void);

void pin_config(unsigned pin, uint32_t pfs);
void pin_write(unsigned pin, bool high);
bool pin_read(unsigned pin);

/* Route an ELC event to a free interrupt slot and enable it. */
typedef void (*irq_handler_t)(void);
int  irq_attach(unsigned elc_event, irq_handler_t handler, unsigned priority);
/* Call first inside every handler attached above. */
void irq_ack(int slot);

/* Stand-in for a smart light: brightness of the green LED, 0..10. */
void lamp_set(uint8_t level);

uint32_t millis(void);
void delay_ms(uint32_t ms);
void delay_us(uint32_t us);

/* Console on the J-Link virtual COM port, 115200 8N1. */
int log_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void console_write(const void *data, size_t len);
int  console_getc(void);    /* -1 when nothing was received */

#endif
