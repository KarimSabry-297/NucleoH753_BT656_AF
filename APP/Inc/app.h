/**
 * @file    app.h
 * @ingroup app
 * @brief   APP: top-level application entry points.
 */
#ifndef APP_H
#define APP_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup app_core Application lifecycle
 * @ingroup app
 * @brief Firmware entry point, initialisation order and the non-blocking superloop.
 * @{
 */

/**
 * @brief Initialise board services, capture, motor, CLI and print the banner.
 *
 * Initialises LEDs, the VCP UART, the motor abstraction, the DCMI capture
 * service and the sweep engine, then runs the built-in self-tests and reports
 * the result on the console.
 *
 * @return 0 on success (camera absence is reported but is not fatal).
 */
int app_init(void);

/**
 * @brief Run the application superloop forever.
 *
 * Each iteration polls the CLI, advances the autofocus sweep, optionally
 * streams periodic FRAME telemetry, updates LEDs and sleeps until the next
 * interrupt (@c __WFI).
 */
void app_run(void);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* APP_H */
