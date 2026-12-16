/* cl_bare.h - additions to cl.h for the bare-metal build. AI-assisted (Claude). */
#ifndef CL_BARE_H
#define CL_BARE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define CL_TIMER_HZ 325000000u   /* ARM 650 MHz / 2, checked in main.cpp at start-up */
void hw_set_posted_writes(uint32_t base_addr, int posted);
#ifdef __cplusplus
}
#endif
#endif
