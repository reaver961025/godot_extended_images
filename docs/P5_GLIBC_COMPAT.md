# P5 — GDExtension rota en Linux: diagnóstico y fix

## Causa raíz (verificada)
El .so del release v1.3.0 **requiere GLIBC_2.32–2.38**:
- `pthread_create/join/key_*@GLIBC_2.34` (libstdc++.a/libgcc_eh.a/dav1d precompiladas por el gcc del CI)
- `__libc_single_threaded@2.32` (headers glibc ≥2.32 la inyectan vía malloc.h en cada TU)
- `arc4random@GLIBC_2.36` (libstdc++.a random.o — std::random_device)
- `__isoc23_strtol@2.38` (gcc 14 emite isoc23 en vez de isoc99)
- `fstat@2.33` (libstdc++.a basic_file.o)
- `_dl_find_object@2.35` (unwinding de libgcc)

En Debian 11 / Ubuntu 20.04 (glibc 2.31) el dlopen falla con
"version GLIBC_2.34 not found". El símbolo `_kBrotliPrefixCodeRanges` que
reportó el usuario es un falso síntoma: está DEFINIDO dentro del .so
(verificado con readelf); la herramienta de diagnóstico lo señaló sin precisión.

## Fix (3 partes, todas integradas en el repo)
1. **src/glibc_compat.c** (shim enlazado primero): stubs débiles para los
   símbolos que no existen en 2.31 (arc4random, __isoc23_*, _dl_find_object,
   __libc_single_threaded) + wrapper fstat→__fxstat + pthread_getaffinity_np→sched_getaffinity.
2. **-include src/glibc_symver.h** global en CMakeLists (thirdparty cmake)
   + `-Dc_args` inyectado a dav1d en LocalDav1d.cmake (meson): las refs
   que sí existen en 2.31 se emiten como @GLIBC_2.2.5 desde el origen.
3. **scripts/retag_glibc.py** (post-link, integrado en build-linux.sh):
   repuntea las referencias versionadas que las .a precompiladas dejan
   (@2.34 → índice GLIBC_2.2.5 existente en toda glibc). Verificado:
   índices .gnu.version cambiados, RTLD_GLOBAL carga OK.
Además `-Wl,-Bsymbolic` para que los símbolos internos (brotli/jxl/…)
no sean interponibles.

## Verificación
- dlopen(RTLD_GLOBAL) OK (Godot carga así las GDExtensions)
- entry point extended_images_library_init exportado
- dynsym: cero UND con GLIBC > 2.31
- check: scripts/check-linux-compat.sh

## Windows (chequeado, estático)
El .dll del release importa solo KERNEL32 + api-ms-win-crt-* (UCRT) =
mismo baseline que Godot 4 (Win10+ nativo, Win7/8.1 con UCRT redist).
Sin equivalente de version-symbols. Riesgo residual: 294 exports de
thirdparty expuestos (Brotli*/Jxl*/heif_*) — mismo problema de superficie
que Linux tenía; recomendación para v2: version script de exports mínimos
en el CI Windows.


## Correcciones post-VERIFICACIÓN (commits b2b3c82 + 57a2ab7)
- El redirect `.symver fstat,__fxstat@2.2.5` rompía el link en el CI
  (glibc 2.35 del runner ya no exporta el nodo versionado __fxstat):
  se quitó del header; el wrapper de src/glibc_compat.c lo cubre.
- `pthread_getaffinity_np` tampoco va en el header (sus versiones no
  existen como Verneed); cubierto por wrapper vía sched_getaffinity.
- El shim completo quedó protegido con `#if __linux__` (rompía el
  cross-compile de Windows: pthread_t/cpu_set_t no existen en MinGW).
- CI: Linux verde tras b2b3c82; Windows requiere 57a2ab7 (en marcha al
  escribir esto — el .dll de Windows no cambia: su problema no era
  glibc sino solo la superficie de exports, documentada para v2).

## Entregables
- download/compat_v131/libgodot_extended_images.linux.template_{debug,release}.x86_64.so
  — verificados: dlopen(RTLD_GLOBAL) OK, entry point exportado, cero
  referencias UND con GLIBC > 2.31 en .dynsym.
- download/godot_extended_images_addon_v1.3.1_compat.zip — addon completo
  con esos binarios.
- Repo: scripts/check-linux-compat.sh (gate), scripts/retag_glibc.py
  (integrado en scripts/build-linux.sh), src/glibc_compat.c,
  src/glibc_symver.h, docs/P5_GLIBC_COMPAT.md.


## Estado final (784137b, CI verde + prueba en Godot real)

Piso de compatibilidad efectivo del .so corregido:
- Verneed: máximo GLIBC_2.29 → requiere glibc >= 2.29
- Objetivo declarado: glibc 2.31 (Debian 11, Ubuntu 20.04+)
- **Ubuntu 22.04 (glibc 2.35) cubierto** — y también 24.04, Fedora, etc.

Comparativa con lo anterior:
| binario | exigía | resultado en Ubuntu 22.04 |
|---|---|---|
| v1.3.0 release (CI) | GLIBC_2.35 | al límite, margen 0 |
| v1.3.0 zip local (sandbox) | GLIBC_2.38 | ROTO ← probablemente el que probaste |
| v1.3.1_compat (este) | GLIBC_2.29 | OK |

Últimos ajustes (784137b):
- libstdc++ del CI (gcc-11, LFS) arrastra fstat64@GLIBC_2.33 → el shim
  ahora define fstat64 → fstat → __fxstat (el alias fstat64@2.2.5 ya no
  existe en glibc nuevas, así que el retag no era suficiente).
- retag_glibc.py (ahora puro stdlib, sin pyelftools) también renombra
  los Verneed residuales > 2.31: el loader valida la tabla completa al
  cargar, aunque ningún símbolo la use.
- Corregido bug de offset al escribir vna_name (+8, no +12: +12 es
  vna_next y partía la cadena).

Verificación final en Godot 4.7.2 (headless, proyecto de test):
  extension cargada (ExtendedImageInfo): true
  JXL OK 403x302 / AVIF OK 256x64 / HEIC OK 128x128 / QOI OK 16x16
  RESULTADO: PASS

En la práctica el piso lo marca el propio editor oficial de Godot
(compilado contra glibc 2.31): el addon ya no es el cuello de botella.
