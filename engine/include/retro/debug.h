/**
 * Minimal serial-port based debugging helpers.
 * Allows DOS programs running under emulation (e.g. DOSBox with serial1=stdio)
 * to emit log text without leaving graphics mode.
 */
#ifndef RETRO_DEBUG_H
#define RETRO_DEBUG_H

#include "retro/base_types.h"

#define RETRO_DEBUG_COM1_BASE       0x3F8
#define RETRO_DEBUG_SERIAL_DIV_115200   1
#define RETRO_DEBUG_SERIAL_DIV_57600    2
#define RETRO_DEBUG_SERIAL_DIV_38400    3
#define RETRO_DEBUG_SERIAL_DIV_19200    6
#define RETRO_DEBUG_SERIAL_DIV_9600    12

void retro_debug_serial_init(uint16_t divisor);
void retro_debug_serial_putc(char ch);
void retro_debug_serial_write(const char *str);
void retro_debug_serial_write_hex16(uint16_t value);

#endif /* RETRO_DEBUG_H */
