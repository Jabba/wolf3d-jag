/* jag_syscalls.c: the system calls newlib needs on a machine without an OS.
 * The heap runs from the end of .bss (__heap_start) up to __heap_end
 * (rom.ld), below the stack. stdout/stderr go to the debug console.
 * (This newlib build calls the plain names: sbrk, write, ...)
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include <errno.h>
#include <stddef.h>
#include <sys/stat.h>
#include "jag.h"

extern char __heap_start[], __heap_end[];
static char *heap_top = __heap_start;

void *sbrk(ptrdiff_t incr)
{
    char *prev = heap_top;
    if (heap_top + incr > __heap_end)
    {
        errno = ENOMEM;
        return (void *)-1;
    }
    heap_top += incr;
    return prev;
}

/* bytes of heap not yet handed to malloc */
size_t jag_heap_free(void)
{
    return (size_t)(__heap_end - heap_top);
}

int write(int fd, const char *buf, int len)
{
    if (fd == 1 || fd == 2)
    {
        char tmp[81];
        int done = 0;
        while (done < len)
        {
            int n = len - done > 80 ? 80 : len - done;
            for (int i = 0; i < n; i++)
                tmp[i] = buf[done + i];
            tmp[n] = 0;
            jag_con_puts(tmp);
            done += n;
        }
        return len;
    }
    errno = EBADF;
    return -1;
}

int read(int fd, char *buf, int len)   { (void)fd; (void)buf; (void)len; errno = EBADF; return -1; }
int open(const char *p, int f, ...)    { (void)p; (void)f; errno = ENOENT; return -1; }
int close(int fd)                      { (void)fd; return -1; }
int lseek(int fd, int off, int whence) { (void)fd; (void)off; (void)whence; return -1; }
int isatty(int fd)                     { return fd <= 2; }
int getpid(void)                       { return 1; }
int kill(int pid, int sig)             { (void)pid; (void)sig; errno = EINVAL; return -1; }

int fstat(int fd, struct stat *st)
{
    (void)fd;
    st->st_mode = S_IFCHR;
    return 0;
}

void _exit(int code)
{
    (void)code;
    jag_fatal("exit() called");
}

/* file-system calls the game references on the host side only */
int stat(const char *p, struct stat *st) { (void)p; (void)st; errno = ENOENT; return -1; }
int mkdir(const char *p, mode_t mode)    { (void)p; (void)mode; errno = ENOSYS; return -1; }
int unlink(const char *p)                { (void)p; errno = ENOENT; return -1; }
