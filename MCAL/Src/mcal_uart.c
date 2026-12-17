/**
 * @file    mcal_uart.c
 * @ingroup mcal_uart
 * @brief   MCAL: USART3 VCP driver (interrupt-driven RX ring, polling TX).
 */
#include "mcal_uart.h"
#include "app_config.h"
#include "mcal_gpio.h"
#include "stm32h7xx_hal.h"
#include <string.h>

/** @brief Polling timeout for one UART transmit buffer, in milliseconds. */
#define UART_TX_TIMEOUT_MS   200u

static UART_HandleTypeDef s_huart;
static uint8_t s_rx_byte;
static volatile uint8_t s_ring[UART_RX_RING_SIZE];
static volatile uint16_t s_ring_head;   /* written by ISR */
static volatile uint16_t s_ring_tail;   /* written by main loop */
static volatile uint32_t s_rx_overruns;
static volatile uint32_t s_rx_errors;

static void uart_rx_arm(void)
{
  (void)HAL_UART_Receive_IT(&s_huart, &s_rx_byte, 1u);
}

static void uart_ring_push(uint8_t byte)
{
  uint16_t next = (uint16_t)((s_ring_head + 1u) % UART_RX_RING_SIZE);
  if (next == s_ring_tail)
  {
    s_rx_overruns++;
    return;
  }
  s_ring[s_ring_head] = byte;
  s_ring_head = next;
}

/**
 * @brief HAL MSP init callback for USART3: clocks, PD8/PD9 AF7 pins and NVIC.
 * @param huart HAL UART handle being initialised.
 */
void HAL_UART_MspInit(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART3)
  {
    __HAL_RCC_USART3_CLK_ENABLE();

    /* PD8 = USART3_TX, PD9 = USART3_RX, AF7 (ST-LINK VCP) */
    mcal_gpio_config_af(GPIOD, GPIO_PIN_8 | GPIO_PIN_9, GPIO_AF7_USART3,
                        GPIO_NOPULL, GPIO_SPEED_FREQ_VERY_HIGH);

    HAL_NVIC_SetPriority(USART3_IRQn, 6, 0);
    HAL_NVIC_EnableIRQ(USART3_IRQn);
  }
}

/**
 * @brief HAL MSP de-init callback for USART3: disables clock, pins and IRQ.
 * @param huart HAL UART handle being de-initialised.
 */
void HAL_UART_MspDeInit(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART3)
  {
    __HAL_RCC_USART3_CLK_DISABLE();
    HAL_GPIO_DeInit(GPIOD, GPIO_PIN_8 | GPIO_PIN_9);
    HAL_NVIC_DisableIRQ(USART3_IRQn);
  }
}

/**
 * @brief HAL RX-complete callback: push the received byte and re-arm RX.
 * @param huart HAL UART handle generating the interrupt.
 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart == &s_huart)
  {
    uart_ring_push(s_rx_byte);
    uart_rx_arm();
  }
}

/**
 * @brief HAL UART error callback: count the error, clear flags and re-arm RX.
 * @param huart HAL UART handle reporting the error.
 */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if (huart == &s_huart)
  {
    s_rx_errors++;
    __HAL_UART_CLEAR_OREFLAG(huart);
    __HAL_UART_CLEAR_FEFLAG(huart);
    __HAL_UART_CLEAR_NEFLAG(huart);
    __HAL_UART_CLEAR_PEFLAG(huart);
    uart_rx_arm();
  }
}

int mcal_uart_init(uint32_t baud)
{
  /* Make sure USART3 kernel clock is PCLK1 (120 MHz). */
  RCC_PeriphCLKInitTypeDef pclk = {0};
  pclk.PeriphClockSelection = RCC_PERIPHCLK_USART3;
  pclk.Usart234578ClockSelection = RCC_USART234578CLKSOURCE_PCLK1;
  if (HAL_RCCEx_PeriphCLKConfig(&pclk) != HAL_OK)
  {
    return -1;
  }

  memset(&s_huart, 0, sizeof(s_huart));
  s_huart.Instance                    = USART3;
  s_huart.Init.BaudRate               = baud;
  s_huart.Init.WordLength             = UART_WORDLENGTH_8B;
  s_huart.Init.StopBits               = UART_STOPBITS_1;
  s_huart.Init.Parity                 = UART_PARITY_NONE;
  s_huart.Init.Mode                   = UART_MODE_TX_RX;
  s_huart.Init.HwFlowCtl              = UART_HWCONTROL_NONE;
  s_huart.Init.OverSampling           = UART_OVERSAMPLING_16;
  s_huart.Init.OneBitSampling         = UART_ONE_BIT_SAMPLE_DISABLE;
  s_huart.Init.ClockPrescaler         = UART_PRESCALER_DIV1;
  s_huart.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&s_huart) != HAL_OK)
  {
    return -2;
  }

  s_ring_head = 0;
  s_ring_tail = 0;
  s_rx_overruns = 0;
  s_rx_errors = 0;
  uart_rx_arm();
  return 0;
}

int mcal_uart_write(const uint8_t *data, size_t len)
{
  if ((data == NULL) || (len == 0u))
  {
    return 0;
  }
  if (HAL_UART_Transmit(&s_huart, (uint8_t *)data, (uint16_t)len, UART_TX_TIMEOUT_MS) != HAL_OK)
  {
    return -1;
  }
  return 0;
}

int mcal_uart_puts(const char *str)
{
  if (str == NULL)
  {
    return 0;
  }
  return mcal_uart_write((const uint8_t *)str, strlen(str));
}

bool mcal_uart_rx_available(void)
{
  return s_ring_head != s_ring_tail;
}

uint8_t mcal_uart_read_byte(void)
{
  uint8_t b = s_ring[s_ring_tail];
  s_ring_tail = (uint16_t)((s_ring_tail + 1u) % UART_RX_RING_SIZE);
  return b;
}

uint32_t mcal_uart_rx_overruns(void)
{
  return s_rx_overruns;
}

uint32_t mcal_uart_rx_errors(void)
{
  return s_rx_errors;
}

void mcal_uart_irq_handler(void)
{
  HAL_UART_IRQHandler(&s_huart);
}
