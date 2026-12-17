/**
 * @file    app.h
 * @brief   APP: top-level application entry points.
 */
#ifndef APP_H
#define APP_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialise board services, capture, motor, CLI and print the banner.
 * @return 0 on success (camera absence is reported but is not fatal).
 */
int app_init(void);

/** Run the superloop forever. */
void app_run(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_H */
