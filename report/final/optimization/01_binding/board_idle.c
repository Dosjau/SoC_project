/* Standalone Zynq BSP startup supplies the translation table and ARM caches.
 * The existing OCM benchmark uses the global timer at half the ARM frequency.
 * Boot this only during a dedicated bare-metal session, after Linux shutdown.
 */
#include <stdint.h>

int main(void)
{
    volatile uint32_t *timer_control = (volatile uint32_t *)0xf8f00208u;
    *timer_control = 1u;
    __asm__ volatile ("dsb sy" ::: "memory");
    for (;;) {
        __asm__ volatile ("nop");
    }
}
