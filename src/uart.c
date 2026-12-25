#include "uart.h"
#include "hw.h"

#define SCICLK_HZ 48000000U     /* HOCO, see SCICKCR in the board setup */

void uart_init(uart_t *u, R_SCI_B0_Type *reg, uint32_t baud, unsigned rxi_event,
               void (*isr)(void), uint8_t *ring, uint32_t ring_size)
{
    u->reg = reg;
    u->ring = ring;
    u->mask = ring_size - 1U;
    u->head = u->tail = u->overruns = 0;

    reg->CCR0 = 0;
    while (reg->CCR0 & ((1U << 0) | (1U << 4))) { }
    reg->CCR1 = (1U << 4) | (1U << 5);                      /* TXD idles high */
    reg->CCR2 = (0xFFU << 24) | (1U << 4) |                 /* BGDM: 16 clocks per bit */
                (((SCICLK_HZ + 8U * baud) / (16U * baud) - 1U) << 8);
    reg->CCR3 = (2U << 8) | (1U << 12) | (1U << 15);        /* 8N1, LSB first, start on edge */
    reg->CCR4 = 0;
    reg->CFCLR = 0xFFFFFFFFU;

    u->slot = irq_attach(rxi_event, isr, 2);
    reg->CCR0 = (1U << 0) | (1U << 4) | (1U << 16);         /* RE, TE, RIE */
}

void uart_isr(uart_t *u)
{
    irq_ack(u->slot);
    uint32_t status = u->reg->CSR;
    if (status & (1U << 31)) {
        uint8_t byte = (uint8_t)u->reg->RDR;
        uint32_t next = (u->head + 1U) & u->mask;
        if (next == u->tail) {
            u->overruns++;
        } else {
            u->ring[u->head] = byte;
            u->head = next;
        }
        u->reg->CFCLR = 1U << 31;
    }
    if (status & ((1U << 24) | (1U << 27) | (1U << 28))) {
        u->reg->CFCLR = (1U << 24) | (1U << 27) | (1U << 28);
    }
}

void uart_write(uart_t *u, const void *data, size_t len)
{
    const uint8_t *p = data;
    while (len--) {
        while (!(u->reg->CSR & (1U << 29))) { }
        u->reg->TDR = 0xFFFFFC00U | *p++;
    }
}

size_t uart_read(uart_t *u, void *data, size_t max)
{
    uint8_t *p = data;
    size_t n = 0;
    /* Errors raise no receive interrupt, and block reception until they are cleared.
     * The ESP8266 always causes some: its boot messages come at 74880 baud. */
    const uint32_t errors = (1U << 24) | (1U << 27) | (1U << 28);
    if (u->reg->CSR & errors) {
        (void)u->reg->RDR;
        u->reg->CFCLR = errors | (1U << 31);
    }
    while (n < max && u->tail != u->head) {
        p[n++] = u->ring[u->tail];
        u->tail = (u->tail + 1U) & u->mask;
    }
    return n;
}

void uart_flush_rx(uart_t *u)
{
    u->tail = u->head;
}
