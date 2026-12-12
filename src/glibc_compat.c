#define _GNU_SOURCE 1
#include <stddef.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#if defined(__linux__) && !defined(__APPLE__)
__attribute__((weak)) int __libc_single_threaded = 0;
__attribute__((weak)) long __isoc23_strtol(const char *nptr, char **endptr, int base) { return strtol(nptr, endptr, base); }
__attribute__((weak)) unsigned long __isoc23_strtoul(const char *nptr, char **endptr, int base) { return strtoul(nptr, endptr, base); }
__attribute__((weak)) uint32_t arc4random(void) {
    uint32_t v = 0;
    FILE *f = fopen("/dev/urandom", "rb");
    if (f) { if (fread(&v, 1, sizeof v, f) != sizeof v) v = 0; fclose(f); }
    if (v == 0) v = (uint32_t)rand();
    return v;
}
#endif

#include <sys/stat.h>
extern int __fxstat(int ver, int fd, struct stat *buf);
int fstat(int fd, struct stat *buf) {
    return __fxstat(1, fd, buf);
}

__asm__(".globl _dl_find_object");
int extimg_dl_find_object(void *pc, void *result) {
    (void)pc; (void)result;
    return -1;
}
__asm__(".set _dl_find_object, extimg_dl_find_object");

#include <sched.h>
int pthread_getaffinity_np(pthread_t t, size_t s, cpu_set_t *c) {
    return sched_getaffinity((int)(long)t, s, c);
}
