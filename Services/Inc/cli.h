/**
 * @file    cli.h
 * @ingroup services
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

/**
 * @defgroup cli CLI parser
 * @ingroup services
 * @brief Line editing, tokenisation, help output and strict scalar parsers.
 * @{
 */

/** @brief Command handler callback; returns 0 on success, non-zero on error. */
typedef int (*cli_command_fn)(int argc, char **argv);

/** @brief One entry in the command table. */
typedef struct
{
  const char    *name;   /**< Command token, matched case-sensitively */
  const char    *usage;  /**< Usage string, for example "motor &lt;position&gt;" */
  const char    *help;   /**< One-line description printed by help */
  cli_command_fn fn;     /**< Handler invoked as fn(argc, argv) */
} cli_command_t;

/**
 * @brief Bind the command table.
 * @param commands Command array; must stay alive for the program lifetime.
 * @param count    Number of entries in @p commands.
 */
void cli_init(const cli_command_t *commands, size_t count);

/**
 * @brief Consume pending UART bytes and execute every complete line.
 *
 * Supports backspace/delete, ignores non-printable control characters and
 * reports overlong lines. The built-in @c help command is handled here.
 */
void cli_poll(void);

/** @brief Print the bound command table over the telemetry UART. */
void cli_print_help(void);

/**
 * @brief Strictly parse a signed 32-bit decimal integer.
 * @param text Input text (optional leading '+' or '-', digits only).
 * @param out  Destination value.
 * @return 0 on success, -1 on invalid or out-of-range input.
 */
int cli_parse_i32(const char *text, int32_t *out);

/**
 * @brief Parse a boolean token.
 *
 * Accepts "on"/"true"/"1" for true and "off"/"false"/"0" for false,
 * case-sensitively.
 *
 * @param text Input text.
 * @param out  Destination value.
 * @return 0 on success, -1 otherwise.
 */
int cli_parse_bool(const char *text, bool *out);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* CLI_H */
