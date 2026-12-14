/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2026-12-12     SecondHandCoder       minimal newlib syscall stubs to silence libnosys warnings.
 */

#include <errno.h>
#include <sys/stat.h>

/**
 * @brief Stub for newlib _close syscall.
 *
 * @param file File descriptor.
 *
 * @return -1 (unsupported).
 */
int _close(int file)
{
    (void)file;
    errno = ENOSYS;
    return -1;
}

/**
 * @brief Stub for newlib _fstat syscall.
 *
 * @param file File descriptor.
 * @param st   Pointer to stat structure.
 *
 * @return -1 (unsupported).
 */
int _fstat(int file, struct stat *st)
{
    (void)file;
    (void)st;
    errno = ENOSYS;
    return -1;
}

/**
 * @brief Stub for newlib _getpid syscall.
 *
 * @return Process ID (1).
 */
int _getpid(void)
{
    return 1;
}

/**
 * @brief Stub for newlib _isatty syscall.
 *
 * @param file File descriptor.
 *
 * @return 0 (not a terminal).
 */
int _isatty(int file)
{
    (void)file;
    errno = ENOSYS;
    return 0;
}

/**
 * @brief Stub for newlib _kill syscall.
 *
 * @param pid Process ID.
 * @param sig Signal number.
 *
 * @return -1 (unsupported).
 */
int _kill(int pid, int sig)
{
    (void)pid;
    (void)sig;
    errno = ENOSYS;
    return -1;
}

/**
 * @brief Stub for newlib _lseek syscall.
 *
 * @param file   File descriptor.
 * @param ptr    Byte offset.
 * @param dir    Seek origin.
 *
 * @return -1 (unsupported).
 */
int _lseek(int file, int ptr, int dir)
{
    (void)file;
    (void)ptr;
    (void)dir;
    errno = ENOSYS;
    return -1;
}

/**
 * @brief Stub for newlib _read syscall.
 *
 * @param file File descriptor.
 * @param ptr  Destination buffer.
 * @param len  Requested byte count.
 *
 * @return -1 (unsupported).
 */
int _read(int file, char *ptr, int len)
{
    (void)file;
    (void)ptr;
    (void)len;
    errno = ENOSYS;
    return -1;
}

/**
 * @brief Stub for newlib _write syscall.
 *
 * @param file File descriptor.
 * @param ptr  Source buffer.
 * @param len  Byte count.
 *
 * @return -1 (unsupported).
 */
int _write(int file, const char *ptr, int len)
{
    (void)file;
    (void)ptr;
    (void)len;
    errno = ENOSYS;
    return -1;
}
