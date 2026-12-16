#!/usr/bin/env python3
"""retag_glibc.py — deja un .so Linux compatible con glibc 2.31 en adelante
(Debian 11 / Ubuntu 20.04 / 22.04 / 24.04, Fedora, etc.).

Problema: el linker del CI resuelve las referencias de libstdc++.a /
libgcc_eh.a / dav1d contra la glibc del host y emite símbolos UND con
versiones nuevas (pthread_*@GLIBC_2.34, dlsym@GLIBC_2.34, …). En hosts con
glibc más vieja esas versiones no existen y dlopen falla con
"version GLIBC_2.34 not found", aunque los símbolos existen ahí con la
versión histórica GLIBC_2.2.5 (el índice de la vieja libpthread.so.0).

Reparación quirúrgica (no se re-localiza nada):
  1) Cada entrada de .gnu.version cuyo símbolo UND está en TARGETS se
     repuntea al índice del Verneed de GLIBC_2.2.5 (bajo libc.so.6).
  2) Los Verdaux de .gnu.version_r que piden versiones > 2.31 y que ya no
     usa ningún símbolo se renombran a GLIBC_2.2.5 (se copian el hash y el
     offset de nombre del aux GLIBC_2.2.5 de libc): el loader verifica el
     VERNEED completo al cargar, así que una entrada residual GLIBC_2.34
     haría fallar el dlopen en 2.31 aunque ningún símbolo la referencie.

Puro stdlib: sin dependencias, corre igual en el CI y en local.

Uso: retag_glibc.py <in.so> <out.so>
"""
import struct
import sys

# símbolo → versión destino (existen en TODAS las glibc, 2.31 incluida).
# fstat64 NO va aquí: su alias @2.2.5 ya no existe en glibc nuevas; lo
# cubre el wrapper de src/glibc_compat.c.
TARGETS = {
    "__pthread_key_create": "GLIBC_2.2.5",  # nombre interno que usa libstdc++ (gthreads)
    "dlsym": "GLIBC_2.2.5",
    "dlerror": "GLIBC_2.2.5",
    "pthread_attr_setstacksize": "GLIBC_2.2.5",
    "pthread_attr_getstacksize": "GLIBC_2.2.5",  # libaom (v2.1.0)
    "pthread_create": "GLIBC_2.2.5",
    "pthread_detach": "GLIBC_2.2.5",
    "pthread_getspecific": "GLIBC_2.2.5",
    "pthread_join": "GLIBC_2.2.5",
    "pthread_key_create": "GLIBC_2.2.5",
    "pthread_key_delete": "GLIBC_2.2.5",
    "pthread_mutexattr_settype": "GLIBC_2.2.5",
    "pthread_once": "GLIBC_2.2.5",
    "pthread_setspecific": "GLIBC_2.2.5",
}

# versiones de Verneed que no deben quedar (no existen en glibc 2.31)
BAD_VERSIONS = {"GLIBC_2.32", "GLIBC_2.33", "GLIBC_2.34", "GLIBC_2.35",
                "GLIBC_2.36", "GLIBC_2.38"}

GOOD_VERSION = "GLIBC_2.2.5"

SHT_DYNSYM = 11  # no usado: ubicamos secciones por nombre


def cstr(data, base, rva):
    o = base + rva
    e = data.index(0, o)
    return bytes(data[o:e]).decode("utf-8", "replace")


def main(src, dst):
    with open(src, "rb") as f:
        data = bytearray(f.read())
    if data[:4] != b"\x7fELF" or data[4] != 2 or data[5] != 1:
        sys.exit("no es un ELF64 little-endian")

    e_shoff, = struct.unpack_from("<Q", data, 0x28)
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<HHH", data, 0x3A)
    secs = []
    for i in range(e_shnum):
        fields = struct.unpack_from("<IIQQQQIIQQ", data, e_shoff + i * e_shentsize)
        # (name, type, offset, size, link, entsize)
        secs.append((fields[0], fields[1], fields[4], fields[5], fields[6], fields[9]))
    shstr_base = secs[e_shstrndx][2]
    sec_by_name = {cstr(data, shstr_base, s[0]): s for s in secs}
    dynsym = sec_by_name.get(".dynsym")
    dynstr = sec_by_name.get(".dynstr")
    versym = sec_by_name.get(".gnu.version")
    verneed = sec_by_name.get(".gnu.version_r")
    if not all((dynsym, dynstr, versym, verneed)):
        sys.exit("faltan secciones de versionado dinámico (.dynsym/.gnu.version/.gnu.version_r)")

    str_base = dynstr[2]

    # ── 1) recorrer Verneed: índices por nombre + posición de cada aux ──
    idx_by_name = {}          # nombre → vna_other (índice de versión)
    libc_idx = {}             # igual, solo para libc.so.6 (prioritario)
    aux_pos = []              # (aoff, name, vna_other)
    off = verneed[2]
    while True:
        _ver, cnt, vn_file, vn_aux, vn_next = struct.unpack_from("<HHIII", data, off)
        fname = cstr(data, str_base, vn_file)
        aoff = off + vn_aux
        for _ in range(cnt):
            vna_hash, _flags, vna_other, vna_name, vna_next = struct.unpack_from(
                "<IHHII", data, aoff)
            name = cstr(data, str_base, vna_name)
            aux_pos.append((aoff, name, vna_other, vna_hash, vna_name))
            idx_by_name.setdefault(name, vna_other)
            if fname == "libc.so.6":
                libc_idx.setdefault(name, vna_other)
            if vna_next == 0:
                break
            aoff += vna_next
        if vn_next == 0:
            break
        off += vn_next
    idx_by_name.update(libc_idx)  # ante duplicados manda libc.so.6
    print("versiones en Verneed:", " ".join(sorted(idx_by_name)))

    # plantilla para renombrar: hash + name-offset del aux GLIBC_2.2.5 de libc
    good = next(((h, n) for (a, nm, o, h, n) in aux_pos
                 if nm == GOOD_VERSION and o == libc_idx.get(GOOD_VERSION)), None)
    if good is None:
        good = next(((h, n) for (a, nm, o, h, n) in aux_pos if nm == GOOD_VERSION), None)
    if good is None:
        sys.exit("no hay aux GLIBC_2.2.5 en .gnu.version_r")
    good_hash, good_name_rva = good

    # ── 2) repuntear .gnu.version de los UND en TARGETS ──
    n_syms = dynsym[3] // 24
    vs_base = versym[2]
    changed = 0
    und_left = []  # UND que piden versiones > 2.31 tras el repunteo
    for i in range(min(n_syms, versym[3] // 2)):
        name_rva, _info, _other, shndx, _val, _sz = struct.unpack_from(
            "<IBBHQQ", data, dynsym[2] + i * 24)
        ent = vs_base + 2 * i
        cur = struct.unpack_from("<H", data, ent)[0] & 0x7FFF
        if shndx == 0:  # SHN_UNDEF
            name = cstr(data, str_base, name_rva)
            if name in TARGETS:
                want = idx_by_name[TARGETS[name]]
                if cur != want:
                    struct.pack_into("<H", data, ent, want | 0x8000)
                    changed += 1
                    print(f"  {name}: versión #{cur} → #{want} ({TARGETS[name]})")
                cur = want
            # ¿qué versión pide este UND ahora?
            vname = next((nm for (a, nm, o, h, n) in aux_pos if o == cur), None)
            if vname and (vname in BAD_VERSIONS):
                und_left.append(f"{name}@{vname}")

    # ── 3) renombrar los Verdaux residuales > 2.31 ──
    used = set()
    for i in range(min(n_syms, versym[3] // 2)):
        used.add(struct.unpack_from("<H", data, vs_base + 2 * i)[0] & 0x7FFF)
    renamed = 0
    for aoff, name, other, _h, _n in aux_pos:
        if name in BAD_VERSIONS:
            if other in used:
                print(f"  AVISO: {other} ({name}) aún referenciado por símbolos; "
                      f"no renombrado → {und_left}")
                continue
            struct.pack_into("<I", data, aoff, good_hash)          # vna_hash (+0)
            struct.pack_into("<I", data, aoff + 8, good_name_rva)  # vna_name (+8)
            renamed += 1
    print(f"símbolos repunteados: {changed}; Verneed renombrados: {renamed}")
    if und_left:
        print("AVISO: UND con versión > 2.31 restantes:", ", ".join(sorted(und_left)))
    elif renamed == 0 and changed == 0:
        print("nada que hacer (ya compatible)")

    with open(dst, "wb") as f:
        f.write(data)
    print(f"escrito: {dst}")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
