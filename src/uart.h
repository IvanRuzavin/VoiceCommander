/* Interrupt-fed UART receive, polled transmit, on the RA8 SCI_B channels. */
#ifndef VC_UART_H
#define VC_UART_H

#include <stddef.h>
#include <stdint.h>
#include "mcu.h"

typedef struct {
    R_SCI_B0_Type *reg;
    volatile uint32_t head, tail, overruns;
    uint8_t *ring;
    uint32_t mask;          /* ring size - 1, size is a power of two */
    int slot;
} uart_t;

/* The caller configures the pins and starts the module clock. */
void uart_init(uart_t *u, R_SCI_B0_Type *reg, uint32_t baud, unsigned rxi_event,
               void (*isr)(void), uint8_t *ring, uint32_t ring_size);
void uart_isr(uart_t *u);
void uart_write(uart_t *u, const void *data, size_t len);
size_t uart_read(uart_t *u, void *data, size_t max);
void uart_flush_rx(uart_t *u);

#endif
