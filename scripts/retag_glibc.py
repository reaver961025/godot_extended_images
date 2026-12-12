#!/usr/bin/env python3
"""Retag_glibc.py — reasigna el índice de versión de los símbolos UND de un
.so Linux para que referencien versiones de glibc que existen en 2.31.

Contexto: el linker del CI moderno resuelve las referencias de
libstdc++.a/libgcc_eh.a/dav1d contra la glibc del host y emite
pthread_*@GLIBC_2.34, dlsym@GLIBC_2.34, pthread_getaffinity_np@GLIBC_2.32.
En un host con glibc 2.31 (Debian 11 / Ubuntu 20.04) esas versiones no
existen y dlopen falla con "version GLIBC_2.34 not found", aunque los
símbolos en sí existen ahí con la versión histórica GLIBC_2.2.5 (era el
índice de libpthread.so.0, que 2.31 todavía carga como lib aparte).

La reparación es quirúrgica: cada entrada del array .gnu.version (u16 por
símbolo del .dynsym) cuyo símbolo UND está en TARGETS se repuntea al índice
de la versión antigua ya presente en .gnu.version_r. No se añaden secciones
ni se re-localiza nada: solo cambia a qué Verdaux apunta cada entrada.

Uso: retag_glibc.py <in.so> <out.so>
"""
import struct
import sys

from elftools.elf.elffile import ELFFile

TARGETS = {
    "dlsym": "GLIBC_2.2.5",
    "pthread_attr_setstacksize": "GLIBC_2.2.5",
    "pthread_create": "GLIBC_2.2.5",
    "pthread_detach": "GLIBC_2.2.5",
    "pthread_getspecific": "GLIBC_2.2.5",
    "pthread_join": "GLIBC_2.2.5",
    "pthread_key_create": "GLIBC_2.2.5",
    "pthread_key_delete": "GLIBC_2.2.5",
    "pthread_once": "GLIBC_2.2.5",
    "pthread_setspecific": "GLIBC_2.2.5",
    # fstat@GLIBC_2.33 no está en la lista: el shim ya lo define como
    # wrapper fuerte que llama a __fxstat (que sí existe en 2.31).
}


def main(src, dst):
    with open(src, "rb") as f:
        data = bytearray(f.read())
    elf = ELFFile(open(src, "rb"))

    ver_r = elf.get_section_by_name(".gnu.version_r")
    ver = elf.get_section_by_name(".gnu.version")
    dynsym = elf.get_section_by_name(".dynsym")
    dynstr = elf.get_section_by_name(".dynstr")
    if not (ver_r and ver and dynsym and dynstr):
        sys.exit("faltan secciones de versionado dinámico")

    # ── 1) mapear nombre de versión → índice con la API de pyelftools ──
    # (una misma versión puede aparecer en varios Verneed: p. ej.
    # GLIBC_2.2.5 bajo libm y bajo libc; el que importa es el de libc
    # porque los símbolos pthread_*/dlsym los resuelve libc/libpthread.)
    idx_by_name = {}
    libc_idx_by_name = {}
    for vn, aux_list in ver_r.iter_versions():
        for aux in aux_list:
            idx_by_name.setdefault(aux.name, aux.entry.vna_other)
            if vn.name == "libc.so.6":
                libc_idx_by_name.setdefault(aux.name, aux.entry.vna_other)
    idx_by_name = {**idx_by_name, **libc_idx_by_name}
    print("versiones disponibles:", sorted(idx_by_name))

    # ── 2) repuntear las entradas .gnu.version de los UND objetivo ──
    ver_off = ver["sh_offset"]
    changed = 0
    for i, sym in enumerate(dynsym.iter_symbols()):
        if sym.name in TARGETS and sym["st_shndx"] == "SHN_UNDEF":
            want_name = TARGETS[sym.name]
            if want_name not in idx_by_name:
                sys.exit(f"la versión {want_name} no está en .gnu.version_r")
            want = idx_by_name[want_name]
            entry = ver_off + 2 * i
            cur = struct.unpack_from("<H", data, entry)[0] & 0x7FFF
            if cur != want:
                struct.pack_into("<H", data, entry, want | 0x8000)
                changed += 1
                print(f"  {sym.name}: versión #{cur} → #{want} ({want_name})")
    print(f"símbolos repunteados: {changed}")

    with open(dst, "wb") as f:
        f.write(data)
    print(f"escrito: {dst}")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
