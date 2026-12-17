/**
 * @file    cli.h
 * @brief   Services: small line-oriented command parser on top of the UART RX
 *          ring buffer.
 */
#ifndef CLI_H
#define CLI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int (*cli_command_fn)(int argc, char **argv);

typedef struct
{
  const char    *name;
  const char    *usage;   /*!< e.g. "motor <position>" */
  const char    *help;    /*!< one-line description */
  cli_command_fn fn;
} cli_command_t;

/** Bind the command table (must stay alive for the program lifetime). */
void cli_init(const cli_command_t *commands, size_t count);

/** Consume pending UART bytes and execute complete lines. */
void cli_poll(void);

/** Print the command table over the telemetry UART. */
void cli_print_help(void);

/** Strict signed 32-bit decimal parser. @return 0 on success. */
int cli_parse_i32(const char *text, int32_t *out);

/** Parse on/off, true/false, 1/0. @return 0 on success. */
int cli_parse_bool(const char *text, bool *out);

#ifdef __cplusplus
}
#endif

#endif /* CLI_H */
