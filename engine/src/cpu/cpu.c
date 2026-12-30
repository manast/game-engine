/**
 * @file cpu.c
 * @brief CPU requirement check
 */

#include <conio.h>
#include <retro/cpu.h>

int retro_require_386(void)
{
    if (retro_cpu_is_386()) return 1;

    cputs("This program needs a 386 or newer CPU.\r\n");
    return 0;
}
