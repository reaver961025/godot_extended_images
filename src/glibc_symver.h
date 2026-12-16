/* glibc_symver.h — incluido forzosamente (-include) en cada TU para que
 * las referencias a glibc se emitan con versiones históricas
 * (GLIBC_2.2.5) que existen en glibc 2.31 (Debian 11 / Ubuntu 20.04),
 * no con las por defecto del host de compilación (2.32+).
 * fstat/lstat/stat y pthread_getaffinity_np NO van aquí: sus ABIs
 * cambiaron (fstat como símbolo es 2.33+; __fxstat versionado ya no
 * existe en la glibc de algunos runners); los cubre src/glibc_compat.c
 * con wrappers. Los inexistentes en 2.31 (__libc_single_threaded,
 * __isoc23_*, _dl_find_object, arc4random) también van al shim. */
#pragma once
#if defined(__linux__) && defined(__ELF__) && !defined(__APPLE__)
__asm__(".symver dlsym,dlsym@GLIBC_2.2.5");
__asm__(".symver dlerror,dlerror@GLIBC_2.2.5");
__asm__(".symver hypotf,hypotf@GLIBC_2.2.5");
/* v2.0.0: the libjxl ENCODER pulls double-precision math with the host's
 * default tags (hypot@2.35, fmod@2.38 on modern runners); retag them so
 * the release .so keeps loading on glibc 2.29-2.31 hosts. */
__asm__(".symver hypot,hypot@GLIBC_2.2.5");
__asm__(".symver fmod,fmod@GLIBC_2.2.5");
__asm__(".symver fmodf,fmodf@GLIBC_2.2.5");
__asm__(".symver pthread_attr_setstacksize,pthread_attr_setstacksize@GLIBC_2.2.5");
__asm__(".symver pthread_create,pthread_create@GLIBC_2.2.5");
__asm__(".symver pthread_detach,pthread_detach@GLIBC_2.2.5");
__asm__(".symver pthread_getspecific,pthread_getspecific@GLIBC_2.2.5");
__asm__(".symver pthread_join,pthread_join@GLIBC_2.2.5");
__asm__(".symver pthread_key_create,pthread_key_create@GLIBC_2.2.5");
__asm__(".symver pthread_key_delete,pthread_key_delete@GLIBC_2.2.5");
__asm__(".symver pthread_once,pthread_once@GLIBC_2.2.5");
__asm__(".symver pthread_setspecific,pthread_setspecific@GLIBC_2.2.5");
__asm__(".symver pthread_mutexattr_settype,pthread_mutexattr_settype@GLIBC_2.2.5");
#endif
