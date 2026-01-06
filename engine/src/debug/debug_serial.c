#include <stddef.h>
#include <dos.h>
#include <conio.h>
#include <i86.h>

#include "retro/debug.h"

#define UART_TXRX   0
#define UART_IER    1
#define UART_FCR    2
#define UART_LCR    3
#define UART_MCR    4
#define UART_LSR    5

#define UART_LCR_DLAB   0x80
#define UART_LCR_8N1    0x03
#define UART_MCR_ENABLE 0x0B /* DTR | RTS | OUT2 */
#define UART_LSR_TXRDY  0x20

static bool g_serial_ready = false;

static inline void retro_debug_uart_wait_tx(void)
{
    while ((inp(RETRO_DEBUG_COM1_BASE + UART_LSR) & UART_LSR_TXRDY) == 0) {
        /* busy wait */
    }
}

void retro_debug_serial_init(uint16_t divisor)
{
    if (divisor == 0) {
        divisor = RETRO_DEBUG_SERIAL_DIV_9600;
    }

    outp(RETRO_DEBUG_COM1_BASE + UART_IER, 0x00);   /* Disable interrupts */
    outp(RETRO_DEBUG_COM1_BASE + UART_LCR, UART_LCR_DLAB);
    outp(RETRO_DEBUG_COM1_BASE + UART_TXRX, (uint8_t)(divisor & 0xFF));
    outp(RETRO_DEBUG_COM1_BASE + UART_IER, (uint8_t)(divisor >> 8));
    outp(RETRO_DEBUG_COM1_BASE + UART_LCR, UART_LCR_8N1);
    outp(RETRO_DEBUG_COM1_BASE + UART_FCR, 0xC7);   /* Enable FIFO, clear */
    outp(RETRO_DEBUG_COM1_BASE + UART_MCR, UART_MCR_ENABLE);

    g_serial_ready = true;
}

void retro_debug_serial_putc(char ch)
{
    if (!g_serial_ready) {
        return;
    }

    if (ch == '\n') {
        retro_debug_serial_putc('\r');
    }

    retro_debug_uart_wait_tx();
    outp(RETRO_DEBUG_COM1_BASE + UART_TXRX, (uint8_t)ch);
}

void retro_debug_serial_write(const char *str)
{
    if (!g_serial_ready || str == NULL) {
        return;
    }

    while (*str != '\0') {
        retro_debug_serial_putc(*str++);
    }
}

static char retro_debug_hex_nibble(uint8_t nibble)
{
    nibble &= 0x0F;
    return (nibble < 10) ? (char)('0' + nibble) : (char)('A' + (nibble - 10));
}

void retro_debug_serial_write_hex16(uint16_t value)
{
    char buffer[5];
    buffer[0] = retro_debug_hex_nibble((uint8_t)(value >> 12));
    buffer[1] = retro_debug_hex_nibble((uint8_t)(value >> 8));
    buffer[2] = retro_debug_hex_nibble((uint8_t)(value >> 4));
    buffer[3] = retro_debug_hex_nibble((uint8_t)value);
    buffer[4] = '\0';
    retro_debug_serial_write(buffer);
}
