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
