#!/usr/bin/env bash
# Verificación de compatibilidad del .so de la extensión.
# 1) No hay referencias UND a versiones GLIBC > 2.31 (Debian 11 / Ubuntu 20.04).
# 2) dlopen() funciona.
# 3) El entry point de GDExtension está exportado.
set -uo pipefail
SO="${1:?uso: check_compat.sh <lib>.so}"
fail=0

echo "── 1) UND con GLIBC > 2.31 ──"
# OJO: readelf -s (implícito en -sW) GANA sobre --dyn-syms y lista también el
# .symtab completo (~100k símbolos locales estáticos que no afectan la carga),
# dando falsos FALLO en el build debug. Solo --dyn-syms (+ --wide para formato
# ancho) lee la tabla dinámica real.
bad=$(readelf --wide --dyn-syms "$SO" | awk '$7=="UND"' | grep -E "GLIBC_2\.(3[2-9]|4[0-9])" | grep -v "corrupt" || true)
if [[ -n "$bad" ]]; then echo "FALLO:"; echo "$bad"; fail=1; else echo "OK (ninguna)"; fi

echo "── 2) GLIBC máxima requerida ──"
readelf --wide --dyn-syms "$SO" | awk '$7=="UND"' | grep -oE "GLIBC_[0-9.]+" | sort -uV | tail -1

echo "── 3) dlopen ──"
python3 - "$SO" <<'EOF'
import ctypes, sys
try:
    ctypes.CDLL(sys.argv[1], mode=ctypes.RTLD_GLOBAL)
    print("OK")
except OSError as e:
    print("FALLO:", e)
    sys.exit(1)
EOF
[[ $? -ne 0 ]] && fail=1

echo "── 4) entry point exportado ──"
nm -D --defined-only "$SO" | grep -qw extended_images_library_init && echo "OK" || { echo "FALLO"; fail=1; }

echo "── 5) exports totales (superficie de interposición; era ~5579) ──"
nm -D --defined-only "$SO" | wc -l

exit $fail
