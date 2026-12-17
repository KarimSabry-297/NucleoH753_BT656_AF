/**
 * @file    syscalls.c
 * @brief   Minimal newlib system call stubs.
 *
 * The firmware never uses stdio or malloc; these stubs only exist so that the
 * C library links cleanly. _write() is routed to the VCP UART so a stray
 * printf() would at least produce output (integers only, no float support).
 */
#include "mcal_uart.h"
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>

int _write(int file, char *ptr, int len)
{
  if (((file == 1) || (file == 2)) && (ptr != NULL) && (len > 0))
  {
    return (mcal_uart_write((const uint8_t *)ptr, (size_t)len) == 0)
             ? len : -1;
  }
  errno = EBADF;
  return -1;
}

int _read(int file, char *ptr, int len)
{
  (void)file;
  (void)ptr;
  (void)len;
  return 0;
}

int _close(int file)
{
  (void)file;
  return -1;
}

int _lseek(int file, int ptr, int dir)
{
  (void)file;
  (void)ptr;
  (void)dir;
  return 0;
}

int _fstat(int file, struct stat *st)
{
  (void)file;
  if (st != NULL)
  {
    st->st_mode = S_IFCHR;
    return 0;
  }
  errno = EFAULT;
  return -1;
}

int _isatty(int file)
{
  (void)file;
  return 1;
}

int _getpid(void)
{
  return 1;
}

int _kill(int pid, int sig)
{
  (void)pid;
  (void)sig;
  errno = EINVAL;
  return -1;
}

void _exit(int status)
{
  (void)status;
  for (;;)
  {
  }
}

/* No heap is provided. */
void *_sbrk(ptrdiff_t incr)
{
  (void)incr;
  errno = ENOMEM;
  return (void *)-1;
}
