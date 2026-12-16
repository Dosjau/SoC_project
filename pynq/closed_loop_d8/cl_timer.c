/* cl_timer.c - Cortex-A9 global timer read from user space.
 *
 * Same timer as P2's bare-metal benchmark: 325 MHz on the PYNQ-Z1
 * (ARM 650 MHz, global timer = ARM clock / 2, prescaler 0).
 * Reading it costs tens of ns, unlike clock_gettime on 32-bit ARM.
 * Falls back to CLOCK_MONOTONIC (ns) if /dev/mem cannot be mapped
 * (e.g. when testing on a laptop).
 *
 * Skeleton drafted with AI assistance (Claude) - disclose in the report.
 */
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdint.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include "cl.h"

#define GTIMER_PAGE   0xF8F00000u
#define GTIMER_LO_OFF 0x200u          /* counter, lower 32 bits */
#define GTIMER_HZ     325000000.0     /* TODO: confirm 650 MHz ARM on your board */

static volatile uint32_t *g_timer = 0;   /* points at the page, or NULL */

int timer_init(void)
{
    if (g_timer) return 0;
    int fd = open("/dev/mem", O_RDONLY | O_SYNC);
    if (fd >= 0) {
        void *p = mmap(0, 0x1000, PROT_READ, MAP_SHARED, fd, GTIMER_PAGE);
        close(fd);
        if (p != MAP_FAILED) { g_timer = (volatile uint32_t *)p; return 0; }
    }
    return 1;   /* fallback */
}

uint32_t timer_now(void)
{
    if (g_timer) return g_timer[GTIMER_LO_OFF / 4];   /* wraps after ~13 s: fine for intervals */
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000000000ull + ts.tv_nsec);
}

double timer_hz(void) { return g_timer ? GTIMER_HZ : 1e9; }
