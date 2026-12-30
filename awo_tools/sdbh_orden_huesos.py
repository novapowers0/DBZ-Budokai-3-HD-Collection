#!/usr/bin/env python3
"""reordenar_dfs.py - deja los huesos de un modelo B3 HD (#AMB con #AWO) en ORDEN DE RECORRIDO.

Causa (TRF, 16/12): el motor recorre el arbol de huesos en profundidad (hijo/hermano) y consume en ese orden
una lista que viene en orden de ARRAY; los 148 modelos nativos del roster cumplen indice == orden de recorrido.
TRF anadia JACKETCHEST/JACKETSTMC/SCARF al final del array siendo hijos del torso: el recorrido las visita
antes que las piernas y las piernas reciben las matrices de otros huesos (piernas encogidas, pie torcido).

Cambia SOLO el orden de los huesos (los datos de cada hueso no cambian):
  AWO : registros de hueso (indice, punteros hijo/hermano/padre), nombres, lista por hueso (gid + puntero al eje).
  AWG0: ejes de 80 B (+ enlaces), registros 'arm' (indice), etiquetas y TABLA DE PALETA (hueso por ranura).
Las ranuras de paleta (campo bone de los vertices) no cambian: solo a que hueso apunta cada una.
Uso: reordenar_dfs.py <entrada.bin> <salida.bin>   |   reordenar_dfs.py --info <bin>
"""
import struct
import sys


def be(b, o):
    return struct.unpack_from('>I', b, o)[0]


def put(b, o, v):
    struct.pack_into('>I', b, o, v & 0xFFFFFFFF)


def leer(data):
    a = 0x40
    assert data[:4] == b'#AMB' and data[a:a + 4] == b'#AWO', 'no es #AMB HD con #AWO en 0x40'
    nb, bones, namg, tbl, nlist, names = struct.unpack_from('>6I', data, a + 0x10)
    awgs = [a + be(data, a + tbl + 4 * k) for k in range(namg)]
    g0 = awgs[0]
    assert data[g0:g0 + 4] == b'#AWG' and be(data, g0 + 0x10) == nb
    return dict(a=a, nb=nb, bones=bones, namg=namg, tbl=tbl, nlist=nlist, names=names, g0=g0,
                axes=g0 + be(data, g0 + 0x14), labels=g0 + be(data, g0 + 0x1C),
                pal=g0 + be(data, g0 + 0x38), npal=be(data, g0 + 0x3C))


def arbol_awg(data, m):
    """(hijo, hermano, padre) por hueso, leidos de los ejes del AWG0 (None = sin enlace)."""
    nb, ax, g0 = m['nb'], m['axes'], m['g0']

    def idx(p):
        if not p:
            return None
        d = g0 + p - ax
        assert d % 80 == 0 and 0 <= d // 80 < nb, 'puntero de eje fuera de rango'
        return d // 80
    return ([idx(be(data, ax + 80 * i + 0x38)) for i in range(nb)],
            [idx(be(data, ax + 80 * i + 0x3C)) for i in range(nb)],
            [idx(be(data, ax + 80 * i + 0x40)) for i in range(nb)])


def arbol_awo(data, m):
    nb, bn, a = m['nb'], m['bones'], m['a']

    def idx(p):
        if not p:
            return None
        assert (p - bn) % 0x20 == 0 and 0 <= (p - bn) // 0x20 < nb
        return (p - bn) // 0x20
    rec = [struct.unpack_from('>8I', data, a + bn + 0x20 * i) for i in range(nb)]
    return ([idx(r[2]) for r in rec], [idx(r[3]) for r in rec], [idx(r[4]) for r in rec]), rec


def recorrido(hijo, hermano, padre):
    nb = len(hijo)
    orden = []

    def visita(i):
        orden.append(i)
        c = hijo[i]
        while c is not None:
            visita(c)
            c = hermano[c]
    for r in [i for i in range(nb) if padre[i] is None or padre[i] == i]:
        visita(r)
    assert sorted(orden) == list(range(nb)), 'el arbol no cubre todos los huesos'
    return orden


def info(data):
    m = leer(data)
    ta = arbol_awg(data, m)
    to, _ = arbol_awo(data, m)
    oa, oo = recorrido(*ta), recorrido(*to)
    mov = sum(1 for k, b in enumerate(oa) if k != b)
    return m, oa, oo, mov


def reordenar(data):
    m, orden, orden_awo, mov = info(data)
    assert orden == orden_awo, 'el arbol del AWO y el del AWG0 no coinciden'
    if not mov:
        return bytes(data), orden, 0
    nb, a, g0, ax = m['nb'], m['a'], m['g0'], m['axes']
    nuevo = {v: k for k, v in enumerate(orden)}           # indice viejo -> indice nuevo
    out = bytearray(data)

    # ---------------- AWG0
    hijo, hermano, padre = arbol_awg(data, m)
    ejes = [bytearray(data[ax + 80 * i:ax + 80 * i + 80]) for i in range(nb)]
    arms = [be(data, ax + 80 * i + 0x34) for i in range(nb)]
    base_arm = arms[0]
    assert all(arms[i] == base_arm + 0x14 * i for i in range(nb)), 'registros arm no contiguos en orden de hueso'
    reg_arm = [bytearray(data[g0 + base_arm + 0x14 * i:g0 + base_arm + 0x14 * i + 0x14]) for i in range(nb)]
    assert all(be(reg_arm[i], 0) == i for i in range(nb)), 'arm[0] no es el indice de hueso'
    etiq = [bytes(data[m['labels'] + 32 * i:m['labels'] + 32 * i + 32]) for i in range(nb)]
    for j, v in enumerate(orden):
        e = bytearray(ejes[v])
        for f, viejo in ((0x38, hijo[v]), (0x3C, hermano[v]), (0x40, padre[v])):
            put(e, f, 0 if viejo is None else (ax - g0) + 80 * nuevo[viejo])
        put(e, 0x34, base_arm + 0x14 * j)
        out[ax + 80 * j:ax + 80 * j + 80] = e
        r = bytearray(reg_arm[v])
        put(r, 0, j)
        out[g0 + base_arm + 0x14 * j:g0 + base_arm + 0x14 * j + 0x14] = r
        out[m['labels'] + 32 * j:m['labels'] + 32 * j + 32] = etiq[v]
    for k in range(m['npal']):                          # tabla de paleta: hueso por ranura
        t = be(data, m['pal'] + 4 * k)
        if t != 0xFFFFFFFF:
            put(out, m['pal'] + 4 * k, nuevo[t])

    # ---------------- AWO
    (ahijo, ahermano, apadre), rec = arbol_awo(data, m)
    bn, nl = m['bones'], m['nlist']
    nom = [bytes(data[a + m['names'] + 32 * i:a + m['names'] + 32 * i + 32]) for i in range(nb)]

    def rp(i):
        return 0 if i is None else bn + 0x20 * nuevo[i]
    for j, v in enumerate(orden):
        r = list(rec[v])
        assert r[0] == v
        r[0] = j
        r[2], r[3], r[4] = rp(ahijo[v]), rp(ahermano[v]), rp(apadre[v])
        struct.pack_into('>8I', out, a + bn + 0x20 * j, *r)
        out[a + m['names'] + 32 * j:a + m['names'] + 32 * j + 32] = nom[v]
        # lista por hueso (bloques en su sitio, los apunta w1): las entradas del AWG0 llevan gid = indice y
        # puntero a su eje
        lo = a + rec[v][1]
        for q in range(nl):
            k, gid, ptr, z = struct.unpack_from('>4I', data, lo + 16 * q)
            if k == 0:
                assert gid == v and ptr == (g0 - a) + (ax - g0) + 80 * v, 'lista de AWG0 inesperada'
                struct.pack_into('>4I', out, lo + 16 * q, 0, j, (ax - a) + 80 * j, z)
    return bytes(out), orden, mov


def desplazados(data):
    """Huesos fuera de orden de recorrido (0 = bien) o None si no es un #AMB HD con #AWO/#AWG0 analizable."""
    try:
        return info(data)[3]
    except (AssertionError, struct.error, IndexError, RecursionError):
        return None


def en_orden(data):
    """bytes del modelo con los huesos en orden de recorrido (identico si ya lo estaba). Lo llama la fabrica."""
    return reordenar(data)[0]


if __name__ == '__main__':
    if sys.argv[1] == '--info':
        m, oa, oo, mov = info(open(sys.argv[2], 'rb').read())
        print(sys.argv[2], 'huesos', m['nb'], 'movidos', mov, 'igual AWO/AWG0', oa == oo)
    else:
        res, orden, mov = reordenar(open(sys.argv[1], 'rb').read())
        open(sys.argv[2], 'wb').write(res)
        print(sys.argv[1], '->', sys.argv[2], 'huesos movidos', mov)
