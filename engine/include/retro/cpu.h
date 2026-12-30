/**
 * @file cpu.h
 * @brief CPU requirement check
 *
 * The Mode X, font, and sprite assembly is built for the 386. Call
 * retro_require_386() first in main(), before allocating memory or
 * installing interrupt handlers.
 */

#ifndef RETRO_CPU_H
#define RETRO_CPU_H

#include <stdint.h>

/** Return nonzero on a 386 or newer CPU. Runs no 386 instruction. */
uint16_t retro_cpu_is_386(void);
#ifdef __WATCOMC__
#pragma aux retro_cpu_is_386 parm caller [] value [ax] modify [cx]
#endif

/**
 * Check for a 386 or newer CPU and print a message when there is none.
 *
 * @return 1 when the program can run, 0 when main() should exit
 */
int retro_require_386(void);

#endif /* RETRO_CPU_H */
