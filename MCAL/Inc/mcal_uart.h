/**
 * @file    mcal_uart.h
 * @ingroup mcal
 * @brief   MCAL: USART3 VCP driver (921600 8N1, interrupt-driven RX ring).
 *
 * Pins (NUCLEO-H753ZI VCP): PD8 = USART3_TX, PD9 = USART3_RX, AF7.
 */
#ifndef MCAL_UART_H
#define MCAL_UART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup mcal_uart USART3 VCP
 * @ingroup mcal
 * @brief Interrupt-driven receive ring and polling transmit on the ST-LINK VCP.
 * @{
 */

/**
 * @brief Initialise USART3 and enable its receive interrupt.
 * @param baud Baud rate in bit/s (default @ref VCP_UART_BAUD = 921600).
 * @return 0 on success, negative on error.
 */
int mcal_uart_init(uint32_t baud);

/**
 * @brief Blocking transmit of a byte buffer.
 * @param data Pointer to the bytes to send.
 * @param len  Number of bytes to send.
 * @return 0 on success, negative on error or timeout.
 */
int mcal_uart_write(const uint8_t *data, size_t len);

/**
 * @brief Blocking transmit of a NUL-terminated string.
 * @param str String to send.
 * @return 0 on success, negative on error.
 */
int mcal_uart_puts(const char *str);

/** @brief Check whether at least one received byte is available. @return true if available. */
bool mcal_uart_rx_available(void);

/** @brief Pop one received byte from the ring buffer. @return Next received byte. */
uint8_t mcal_uart_read_byte(void);

/** @brief Number of bytes dropped because the RX ring was full. @return Overrun count. */
uint32_t mcal_uart_rx_overruns(void);

/** @brief Number of UART framing/noise/overrun errors seen. @return Error count. */
uint32_t mcal_uart_rx_errors(void);

/** @brief USART3 interrupt entry point (called from stm32h7xx_it.c). */
void mcal_uart_irq_handler(void);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* MCAL_UART_H */
