/**
 * @file    syscalls.c
 * @ingroup core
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

/** @addtogroup core
 *  @{
 */

/**
 * @brief Write bytes to stdout/stderr through the VCP UART.
 * @param file File descriptor (1 = stdout, 2 = stderr are forwarded).
 * @param ptr  Byte buffer.
 * @param len  Number of bytes.
 * @return Number of bytes written, or -1 on error.
 */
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

/**
 * @brief Unsupported read stub (no stdin).
 * @param file Ignored descriptor.
 * @param ptr  Ignored destination buffer.
 * @param len  Ignored byte count.
 * @return Always 0 (EOF).
 */
int _read(int file, char *ptr, int len)
{
  (void)file;
  (void)ptr;
  (void)len;
  return 0;
}

/**
 * @brief Unsupported close stub.
 * @param file Ignored descriptor.
 * @return Always -1.
 */
int _close(int file)
{
  (void)file;
  return -1;
}

/**
 * @brief No-op seek stub.
 * @param file Ignored descriptor.
 * @param ptr  Ignored offset.
 * @param dir  Ignored whence selector.
 * @return Always 0.
 */
int _lseek(int file, int ptr, int dir)
{
  (void)file;
  (void)ptr;
  (void)dir;
  return 0;
}

/**
 * @brief Report descriptors as character devices (no filesystem).
 * @param file Ignored descriptor.
 * @param st   Destination stat buffer.
 * @return 0 on success, -1 if @p st is NULL.
 */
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

/**
 * @brief Report every descriptor as a TTY.
 * @param file Ignored descriptor.
 * @return Always 1.
 */
int _isatty(int file)
{
  (void)file;
  return 1;
}

/** @brief Return a fixed process id for newlib. @return Always 1. */
int _getpid(void)
{
  return 1;
}

/**
 * @brief Unsupported signal stub.
 * @param pid Ignored process id.
 * @param sig Ignored signal number.
 * @return Always -1 with @c errno = EINVAL.
 */
int _kill(int pid, int sig)
{
  (void)pid;
  (void)sig;
  errno = EINVAL;
  return -1;
}

/**
 * @brief Newlib exit hook: halt forever (there is no OS to return to).
 * @param status Ignored exit code.
 */
void _exit(int status)
{
  (void)status;
  for (;;)
  {
  }
}

/**
 * @brief Heap allocation is disabled on this bare-metal target.
 * @param incr Ignored increment in bytes.
 * @return Always @c (void *)-1 with @c errno = ENOMEM.
 */
void *_sbrk(ptrdiff_t incr)
{
  (void)incr;
  errno = ENOMEM;
  return (void *)-1;
}

/** @} */
