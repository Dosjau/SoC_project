/* cl_timer_bare.c - Cortex-A9 global timer, read the same way as P2's benchmark.c.
 * The BSP start-up code has already started the timer with prescaler 0.
 * Host code drafted with AI assistance (Claude) - disclose in the report.
 */
#include "cl.h"
#include "cl_bare.h"

int timer_init(void) { return 0; }

uint32_t timer_now(void)
{
    __asm__ volatile ("dsb sy" ::: "memory");
    uint32_t ticks = *(volatile uint32_t *)0xF8F00200u;
    __asm__ volatile ("isb" ::: "memory");
    return ticks;
}

double timer_hz(void) { return (double)CL_TIMER_HZ; }
