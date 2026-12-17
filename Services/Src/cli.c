/**
 * @file    cli.c
 * @ingroup cli
 * @brief   Services: small line-oriented command parser.
 */
#include "cli.h"
#include "app_config.h"
#include "mcal_uart.h"
#include "telemetry.h"
#include <string.h>

static const cli_command_t *s_commands;
static size_t s_command_count;
static char s_line[CLI_LINE_MAX];
static size_t s_len;
static bool s_overflow;

void cli_init(const cli_command_t *commands, size_t count)
{
  s_commands = commands;
  s_command_count = count;
  s_len = 0u;
  s_overflow = false;
}

int cli_parse_i32(const char *text, int32_t *out)
{
  int64_t value = 0;
  bool negative = false;
  bool digits = false;

  if ((text == NULL) || (out == NULL) || (*text == '\0'))
  {
    return -1;
  }
  if ((*text == '-') || (*text == '+'))
  {
    negative = (*text == '-');
    text++;
  }
  while (*text != '\0')
  {
    if ((*text < '0') || (*text > '9'))
    {
      return -1;
    }
    digits = true;
    value = (value * 10) + (int64_t)(*text - '0');
    if (value > 2147483648LL)
    {
      return -1;
    }
    text++;
  }
  if (!digits)
  {
    return -1;
  }
  if (negative)
  {
    value = -value;
  }
  if ((value < INT32_MIN) || (value > INT32_MAX))
  {
    return -1;
  }
  *out = (int32_t)value;
  return 0;
}

int cli_parse_bool(const char *text, bool *out)
{
  if ((text == NULL) || (out == NULL))
  {
    return -1;
  }
  if ((strcmp(text, "on") == 0) || (strcmp(text, "true") == 0) ||
      (strcmp(text, "1") == 0))
  {
    *out = true;
    return 0;
  }
  if ((strcmp(text, "off") == 0) || (strcmp(text, "false") == 0) ||
      (strcmp(text, "0") == 0))
  {
    *out = false;
    return 0;
  }
  return -1;
}

void cli_print_help(void)
{
  telemetry_line_t line;

  if (s_commands == NULL)
  {
    return;
  }

  tel_begin(&line);
  tel_str(&line, "USAGE: <command> [args], commands are case-sensitive");
  tel_send(&line);

  for (size_t i = 0u; i < s_command_count; i++)
  {
    const cli_command_t *cmd = &s_commands[i];
    tel_begin(&line);
    tel_str(&line, "  ");
    tel_str(&line, (cmd->usage != NULL) ? cmd->usage : cmd->name);
    if (cmd->help != NULL)
    {
      tel_str(&line, " - ");
      tel_str(&line, cmd->help);
    }
    tel_send(&line);
  }
}

static void cli_execute(char *line)
{
  char *argv[CLI_MAX_TOKENS];
  int argc = 0;
  char *p = line;

  while ((*p != '\0') && (argc < (int)CLI_MAX_TOKENS))
  {
    while ((*p == ' ') || (*p == '\t'))
    {
      *p++ = '\0';
    }
    if (*p == '\0')
    {
      break;
    }
    argv[argc++] = p;
    while ((*p != '\0') && (*p != ' ') && (*p != '\t'))
    {
      p++;
    }
  }

  if (argc == 0)
  {
    return;
  }

  if ((s_commands != NULL) && (strcmp(argv[0], "help") == 0))
  {
    cli_print_help();
    return;
  }

  for (size_t i = 0u; i < s_command_count; i++)
  {
    if (strcmp(argv[0], s_commands[i].name) == 0)
    {
      (void)s_commands[i].fn(argc, argv);
      return;
    }
  }

  {
    telemetry_line_t out;
    tel_begin(&out);
    tel_str(&out, "ERR unknown command '");
    tel_str(&out, argv[0]);
    tel_str(&out, "', type help");
    tel_send(&out);
  }
}

void cli_poll(void)
{
  while (mcal_uart_rx_available())
  {
    uint8_t c = mcal_uart_read_byte();

    if ((c == '\r') || (c == '\n'))
    {
      if (s_overflow)
      {
        tel_text("ERR line too long");
        s_overflow = false;
        s_len = 0u;
      }
      else if (s_len > 0u)
      {
        s_line[s_len] = '\0';
        cli_execute(s_line);
        s_len = 0u;
      }
      else
      {
        /* empty line */
      }
    }
    else if ((c == 8u) || (c == 127u))
    {
      if (s_len > 0u)
      {
        s_len--;
      }
    }
    else if ((c >= 32u) && (c < 127u))
    {
      if (s_len < (sizeof(s_line) - 1u))
      {
        s_line[s_len++] = (char)c;
      }
      else
      {
        s_overflow = true;
      }
    }
    else
    {
      /* ignore other control characters */
    }
  }
}
