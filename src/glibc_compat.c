#define _GNU_SOURCE 1
#include <stddef.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#if defined(__linux__) && !defined(__APPLE__)
/* glibc >= 2.32 (2.31 no la tiene). Weak: en hosts nuevos con -Bsymbolic
 * puede resolverse la real; en viejos queda 0 = multi-threaded (seguro). */
__attribute__((weak)) int __libc_single_threaded = 0;
/* gcc 14 emite __isoc23_* para strtol/strtoul; 2.31 solo tiene __isoc99_*.
 * La semántica C23 difiere solo en base "0b" (no usada por las thirdparty). */
__attribute__((weak)) long __isoc23_strtol(const char *nptr, char **endptr, int base) { return strtol(nptr, endptr, base); }
__attribute__((weak)) unsigned long __isoc23_strtoul(const char *nptr, char **endptr, int base) { return strtoul(nptr, endptr, base); }
/* glibc 2.36+: libstdc++.a(random.o) → std::random_device la arrastra. */
__attribute__((weak)) uint32_t arc4random(void) {
    uint32_t v = 0;
    FILE *f = fopen("/dev/urandom", "rb");
    if (f) { if (fread(&v, 1, sizeof v, f) != sizeof v) v = 0; fclose(f); }
    if (v == 0) v = (uint32_t)rand();
    return v;
}
/* glibc 2.35+: unwinding rápido de libgcc. -1 = no encontrado → libgcc
 * usa el unwinder lento (correcto, portable). */
__asm__(".globl _dl_find_object");
int extimg_dl_find_object(void *pc, void *result) {
    (void)pc; (void)result;
    return -1;
}
__asm__(".set _dl_find_object, extimg_dl_find_object");

#include <sys/stat.h>
extern int __fxstat(int ver, int fd, struct stat *buf);
/* glibc 2.33+ expone fstat como símbolo versionado @2.33; en 2.31 el punto
 * de entrada es __fxstat(_STAT_VER=1, ...). Este wrapper fuerte atrapa las
 * referencias de libstdc++.a(basic_file.o) y llama al API que existe en
 * TODAS las glibc (__fxstat@2.2.5 se exporta hasta hoy).
 *
 * LFS: aom cachea -D_FILE_OFFSET_BITS=64 en CMAKE_C_FLAGS_<CONFIG> (global),
 * así que este TU puede compilar con LFS; entonces los headers redirigen
 * fstat -> fstat64 y ESTA definición ya emite el símbolo fstat64 — una
 * segunda definición explícita chocaría en el ensamblador ("symbol fstat64
 * is already defined"). Sin LFS, fstat y fstat64 son símbolos distintos y
 * definimos ambos. */
#if defined(_FILE_OFFSET_BITS) && _FILE_OFFSET_BITS == 64
/* LFS activo: los headers NO redirigen la definición de fstat64 (el
 * redirect toca solo al nombre fstat), así que definimos fstat64 directo
 * y creamos fstat como alias asm — así las llamadas de TUs con y sin LFS
 * quedan las dos enlazadas internamente y no aparece UND fstat@GLIBC_2.33
 * (que rompería el floor de glibc 2.29). */
int fstat64(int fd, struct stat64 *buf) {
    return __fxstat(1, fd, (struct stat *)buf);
}
__asm__(".globl fstat\n\t.set fstat, fstat64");
#else
int fstat(int fd, struct stat *buf) {
    return __fxstat(1, fd, buf);
}
/* Ídem para fstat64 (la variante LFS que arrastra libstdc++ cuando compila
 * con _FILE_OFFSET_BITS=64): en x86_64 struct stat y struct stat64 son la
 * misma ABI, así que delega en el wrapper de arriba. */
int fstat64(int fd, struct stat64 *buf) {
    return fstat(fd, (struct stat *)buf);
}
#endif

#include <sched.h>
#include <pthread.h>
#if defined(__linux__)
#include <sys/prctl.h>
#endif
/* libaom nombra sus threads (pthread_setname_np). Shim fuerte: la
 * referencia queda enlazada internamente sin verneed (2.12 en glibc nueva,
 * y el @GLIBC_2.2.5 que usa el retag no existe para este símbolo).
 * prctl(PR_SET_NAME) es semánticamente equivalente para el thread actual,
 * que es como lo usa aom. */
int pthread_setname_np(pthread_t thread, const char *name) {
    (void)thread;
#if defined(__linux__)
    return prctl(15 /* PR_SET_NAME */, name, 0, 0, 0);
#else
    (void)name;
    return 0;
#endif
}
/* dav1d (cpu.c) usa pthread_getaffinity_np para contar CPUs. Versiones:
 * 2.3.3/2.3.4 (vieja) y 2.32 (nueva) — ninguna combinación es universal
 * como referencia, así que definimos la función llamando a
 * sched_getaffinity (@2.3.4 en todas) con el tid del hilo. */
int pthread_getaffinity_np(pthread_t t, size_t s, cpu_set_t *c) {
    return sched_getaffinity((int)(long)t, s, c);
}
#endif /* __linux__ */
