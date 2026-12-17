/**
 * @file    mcal_uart.h
 * @brief   MCAL: USART3 VCP driver (921600 8N1, interrupt-driven RX ring).
 *
 * Pins (NUCLEO-H753ZI VCP): PD8 = USART3_TX, PD9 = USART3_RX, AF7.
 */
#ifndef MCAL_UART_H
#define MCAL_UART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * @brief Initialise USART3 and its RX interrupt.
 * @param baud Baud rate in bit/s (921600 by default).
 * @return 0 on success, negative on error.
 */
int mcal_uart_init(uint32_t baud);

/** Blocking transmit of a byte buffer. Returns 0 on success. */
int mcal_uart_write(const uint8_t *data, size_t len);

/** Blocking transmit of a NUL-terminated string. */
int mcal_uart_puts(const char *str);

/** @return true if at least one received byte is available. */
bool mcal_uart_rx_available(void);

/** Pop one received byte from the ring buffer (call only if available). */
uint8_t mcal_uart_read_byte(void);

/** @return number of bytes dropped because the RX ring was full. */
uint32_t mcal_uart_rx_overruns(void);

/** @return number of UART errors (framing/noise/overrun) seen. */
uint32_t mcal_uart_rx_errors(void);

/** USART3 interrupt entry point (called from stm32h7xx_it.c). */
void mcal_uart_irq_handler(void);

#endif /* MCAL_UART_H */
