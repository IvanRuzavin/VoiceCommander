#include "hw.h"
#include "uart.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define CPU_HZ          480000000U
#define IRQ_SLOTS       96
#define FIRST_SLOT      40      /* mikroSDK's HAL owns the slots below */
#define EVENT_SCI0_RXI  0x124

extern void (*const __Vectors[])(void);
extern uint8_t __flash_vectors$$Base[], __flash_vectors$$Limit[];

static void (*vectors[16 + IRQ_SLOTS])(void) __attribute__((aligned(512)));
static int next_slot = FIRST_SLOT;
static volatile uint32_t ticks;

static uart_t console;
static uint8_t console_ring[256];
static void console_isr(void) { uart_isr(&console); }

static volatile uint8_t lamp_level;

/* The lamp (green LED) is dimmed in ten steps at 100 Hz. */
void SysTick_Handler(void)
{
    ticks++;
    pin_write(PIN_LED_GREEN, ticks % 10U < lamp_level);
}

void lamp_set(uint8_t level) { lamp_level = level; }

void pin_config(unsigned pin, uint32_t pfs)
{
    volatile uint32_t *reg = &R_PFS->PORT[pin >> 8].PIN[pin & 15].PmnPFS;
    /* The function select may only change while the pin is a GPIO. */
    *reg = pfs & ~(1U << 16) & 0xFFFFU;
    *reg = pfs & ~(1U << 16);
    *reg = pfs;
}

void pin_write(unsigned pin, bool high)
{
    volatile uint32_t *reg = &R_PFS->PORT[pin >> 8].PIN[pin & 15].PmnPFS;
    *reg = high ? (*reg | PFS_HIGH) : (*reg & ~PFS_HIGH);
}

bool pin_read(unsigned pin)
{
    return (R_PFS->PORT[pin >> 8].PIN[pin & 15].PmnPFS >> 1) & 1U;
}

int irq_attach(unsigned event, irq_handler_t handler, unsigned priority)
{
    int slot = next_slot++;
    vectors[16 + slot] = handler;
    /* The core fetches vectors through the instruction cache, which may already hold
     * this line from an earlier interrupt: write the entry out, then drop the old copy. */
    SCB_CleanDCache_by_Addr((void *)&vectors[16 + slot], sizeof(vectors[0]));
    SCB_InvalidateICache_by_Addr((void *)&vectors[16 + slot], sizeof(vectors[0]));
    R_ICU->IELSR[slot] = event;
    NVIC_SetPriority((IRQn_Type)slot, priority);
    NVIC_ClearPendingIRQ((IRQn_Type)slot);
    NVIC_EnableIRQ((IRQn_Type)slot);
    return slot;
}

void irq_ack(int slot)
{
    R_ICU->IELSR[slot] &= ~(1U << 16);
    (void)R_ICU->IELSR[slot];
    __DSB();
}

uint32_t millis(void) { return ticks; }

void delay_ms(uint32_t ms)
{
    uint32_t start = ticks;
    while (ticks - start < ms) { }      /* no __WFI(): SysTick stops while the core sleeps */
}

void delay_us(uint32_t us)
{
    uint32_t start = DWT->CYCCNT, n = us * (CPU_HZ / 1000000U);
    while (DWT->CYCCNT - start < n) { }
}

void console_write(const void *data, size_t len) { uart_write(&console, data, len); }

int console_getc(void)
{
    uint8_t c;
    return uart_read(&console, &c, 1) ? c : -1;
}

int log_printf(const char *fmt, ...)
{
    char line[256];
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);
    if (n > (int)sizeof(line) - 1) n = sizeof(line) - 1;
    for (int i = 0; i < n; ++i) {
        if (line[i] == '\n') console_write("\r", 1);
        console_write(&line[i], 1);
    }
    return n;
}

void hw_init(void)
{
    memcpy(vectors, (const void *)__flash_vectors$$Base,
           (size_t)(__flash_vectors$$Limit - __flash_vectors$$Base) < sizeof(vectors)
           ? (size_t)(__flash_vectors$$Limit - __flash_vectors$$Base) : sizeof(vectors));
    __disable_irq();
    SCB->VTOR = (uint32_t)vectors;
    __DSB();

    /* The startup code leaves the data cache off. Nothing here uses DMA, so it is safe. */
    SCB_EnableDCache();

    DCB->DEMCR |= DCB_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    SysTick->LOAD = CPU_HZ / 1000U - 1U;
    SysTick->VAL = 0;
    SysTick->CTRL = 7;
    NVIC_SetPriority(SysTick_IRQn, 4);
    __enable_irq();

    /* RA8 runs secure: the pin-function lock is PWPRS, not the PWPR the startup code opens. */
    R_PMISC->PWPRS = 0;
    R_PMISC->PWPRS = 1U << 6;

    pin_config(PIN_LED_RED, PFS_OUT);
    pin_config(PIN_LED_GREEN, PFS_OUT);
    pin_config(PIN_LED_BLUE, PFS_OUT);
    pin_config(PIN_BUTTON, PFS_PULLUP);
    pin_config(PIN_MIC_BOARD_N, PFS_PULLUP);

    R_MSTP->MSTPCRB &= ~(1U << 31);                 /* SCI0 */
    (void)R_MSTP->MSTPCRB;
    pin_config(PIN(6, 9), PFS_PERIPH(4) | PFS_HIGH); /* TXD0 -> J-Link */
    pin_config(PIN(6, 10), PFS_PERIPH(4));           /* RXD0 <- J-Link */
    uart_init(&console, (R_SCI_B0_Type *)R_SCI_B0_BASE, 115200, EVENT_SCI0_RXI,
              console_isr, console_ring, sizeof(console_ring));
}

/* newlib's heap: only printf formatting uses it. */
void *_sbrk(ptrdiff_t increment)
{
    static uint8_t heap[8192] __attribute__((aligned(8)));
    static size_t used;
    if (increment < 0 || used + (size_t)increment > sizeof(heap)) return (void *)-1;
    void *block = &heap[used];
    used += (size_t)increment;
    return block;
}
