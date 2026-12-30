#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""repartir_peso_awg.py - Reasigna vertices de un hueso a los de pierna sin mover la malla.

Caso: la prenda de cintura de Sealas (sdbh_sla_rescate, forma 2) tiene 5 vertices del bajo
(Y local ~ -8,2, a la altura del tobillo) pesados 100 % a VGT_WAIST: en reposo se hunden
0,9 m bajo el suelo porque la cadera baja y la prenda no sigue a las piernas.

Cada ventana de 44 B guarda pos/nrm EN EL MARCO DEL HUESO (pos = inv(world[hueso]).modelo) y
un SLOT DE PALETA en el byte bajo de +16 (ver skin_slots.py). Cambiar solo el slot movería el
vertice en el bind-pose, asi que se reescriben tambien pos y nrm en el marco del hueso nuevo:
la posicion en el modelo no cambia (error < 1e-4) y solo se tocan los campos pos, nrm y slot
de las ventanas elegidas. No cambia N, el IB, la tabla de draws, los pesos ni la TABLA DE
PALETA: el slot destino debe existir ya en ella (si no, se aborta; ampliar la paleta exige
mover el IB y esta herramienta no lo hace).

Reparto: lado por la X del modelo (la cadera mas cercana, L/R) y altura por la Y del modelo
(LEG1 si queda por encima de la rodilla = origen de LEG2; LEG2 si queda por debajo).

Uso:
  python repartir_peso_awg.py <entrada.bin> <salida.bin> [--vertices 2487,2522,...]
         [--desde WAIST] [--max-y -7.5] [--awg 0]
  python repartir_peso_awg.py --selftest

Sin --vertices se eligen los vertices usados por el IB del hueso --desde con Y local <= --max-y.
"""
import os
import struct
import sys

import numpy as np

try:
    from awg_vertex_buffer import AwgVertexBuffer
    from skin_slots import SkinSlots
except ImportError:  # uso suelto fuera de awo_tools
    sys.path.insert(0, os.environ.get(
        "AWO_TOOLS", os.path.dirname(os.path.abspath(__file__))))
    from awg_vertex_buffer import AwgVertexBuffer
    from skin_slots import SkinSlots

DESTINOS = ("LLEG1", "RLEG1", "LLEG2", "RLEG2")


def _hueso(labels, nombre):
    """Indice del hueso cuya etiqueta es `nombre` o termina en `_nombre` (VGT_WAIST -> WAIST)."""
    for i, lab in enumerate(labels):
        if lab == nombre or lab.endswith("_" + nombre):
            return i
    raise ValueError("hueso %s no existe en el modelo" % nombre)


def repartir_peso(data, vertices=None, desde="WAIST", max_y=None, hacia=DESTINOS, awg=0):
    """Devuelve (bytes_nuevos, informe). `data` = contenido del bin; no se modifica."""
    avb = AwgVertexBuffer._parse(bytearray(data), awg)
    ss = SkinSlots(avb)
    labels = avb.bone_labels()
    W = np.array(avb.bind_worlds()[0], dtype=np.float64)
    d = _hueso(labels, desde)
    lado = {s: _hueso(labels, s + "LEG1") for s in "LR"}
    rodilla = {s: _hueso(labels, s + "LEG2") for s in "LR"}
    for s in "LR":
        for nom in (s + "LEG1", s + "LEG2"):
            if nom not in hacia:
                raise ValueError("falta %s en 'hacia'" % nom)
    if d not in ss.slot_of:
        raise ValueError("%s no tiene slot de paleta" % desde)
    n = avb.n
    vb0 = avb.vb0
    buf = avb.data
    raw = bytes(buf[vb0:vb0 + n * 44])
    f = np.frombuffer(raw, dtype=">f4").reshape(n, 11).astype(np.float64)
    u = np.frombuffer(raw, dtype=">u4").reshape(n, 11)
    if vertices is None:
        if max_y is None:
            raise ValueError("sin --vertices hace falta --max-y")
        usados = set(int(i) for i in np.unique(avb.indices()))
        vertices = [v for v in range(n) if v in usados and int(u[v, 4]) & 0xFF == ss.slot_of[d]
                    and f[v, 1] <= max_y]
    cambios = []
    for v in sorted(set(vertices)):
        if not 0 <= v < n:
            raise ValueError("vertice %d fuera de [0,%d)" % (v, n))
        if int(u[v, 4]) & 0xFF != ss.slot_of[d]:
            raise ValueError("vertice %d no esta pesado a %s (slot %d)" % (v, desde, int(u[v, 4]) & 0xFF))
        if abs(f[v, 3] - 1.0) > 1e-6:
            raise ValueError("vertice %d con peso %.3f != 1" % (v, f[v, 3]))
        M = W[d][:3, :3] @ f[v, 0:3] + W[d][:3, 3]            # posicion en el modelo (bind)
        Nm = W[d][:3, :3] @ f[v, 5:8]
        s = min("LR", key=lambda k: abs(W[lado[k]][0, 3] - M[0]))
        b = lado[s] if M[1] >= W[rodilla[s]][1, 3] else rodilla[s]
        if b not in ss.slot_of:
            raise ValueError("%s no esta en la TABLA DE PALETA (slots: %s)" % (labels[b], sorted(ss.bone_of)))
        Wi = np.linalg.inv(W[b])
        p = Wi[:3, :3] @ M + Wi[:3, 3]
        nn = np.linalg.inv(W[b][:3, :3]) @ Nm
        nn *= np.linalg.norm(f[v, 5:8]) / (np.linalg.norm(nn) or 1.0)
        o = vb0 + v * 44
        struct.pack_into(">3f", buf, o, *p)
        struct.pack_into(">3f", buf, o + 20, *nn)
        struct.pack_into(">I", buf, o + 16, (int(u[v, 4]) & ~0xFF) | ss.slot_of[b])
        Mn = W[b][:3, :3] @ np.array(struct.unpack_from(">3f", buf, o)) + W[b][:3, 3]
        err = float(np.abs(Mn - M).max())
        if err > 1e-4:
            raise ValueError("vertice %d se movio %.6f en el modelo" % (v, err))
        cambios.append({"vertice": v, "modelo": [round(float(x), 4) for x in M], "de": labels[d],
                        "a": labels[b], "slot": ss.slot_of[b], "error_modelo": err})
    return bytes(buf), {"vertices": cambios, "n_ventanas": n, "tabla": ss.source}


def verificar(antes, despues, informe):
    """Solo cambian pos, nrm y slot de las ventanas informadas; el resto es byte a byte igual."""
    assert len(antes) == len(despues)
    a = AwgVertexBuffer._parse(bytearray(antes), 0)
    ven = {c["vertice"] for c in informe["vertices"]}
    diff = [i for i in range(len(antes)) if antes[i] != despues[i]]
    for i in diff:
        assert a.vb0 <= i < a.vb0 + a.n * 44, "cambio fuera de las ventanas en %#x" % i
        v, off = divmod(i - a.vb0, 44)
        assert v in ven, "ventana %d cambiada sin estar en el informe" % v
        assert off in range(0, 12) or off == 19 or off in range(20, 32), "campo +%d tocado" % off
    return len(diff)


def main(argv=None):
    import argparse
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("entrada", nargs="?")
    ap.add_argument("salida", nargs="?")
    ap.add_argument("--vertices", help="indices de ventana separados por comas")
    ap.add_argument("--desde", default="WAIST")
    ap.add_argument("--max-y", type=float)
    ap.add_argument("--awg", type=int, default=0)
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args(argv)
    if a.selftest:
        return selftest()
    if not (a.entrada and a.salida):
        ap.print_help()
        return 2
    antes = open(a.entrada, "rb").read()
    vs = [int(x) for x in a.vertices.split(",")] if a.vertices else None
    despues, inf = repartir_peso(antes, vs, a.desde, a.max_y, awg=a.awg)
    nb = verificar(antes, despues, inf)
    open(a.salida, "wb").write(despues)
    for c in inf["vertices"]:
        print("vert %5d  %-10s -> %-10s slot %2d  modelo %s  err %.1e" % (
            c["vertice"], c["de"], c["a"], c["slot"], c["modelo"], c["error_modelo"]))
    print("%d ventanas reasignadas, %d bytes cambiados, resto identico" % (len(inf["vertices"]), nb))
    return 0


def selftest():
    """Con un bin dado en AWO_SELFTEST_BIN: reparte y comprueba invariantes; sin el, solo importa."""
    p = os.environ.get("AWO_SELFTEST_BIN")
    if not p:
        print("selftest: sin AWO_SELFTEST_BIN (solo import OK)")
        return 0
    antes = open(p, "rb").read()
    despues, inf = repartir_peso(antes, max_y=-7.5)
    assert inf["vertices"], "no eligio ningun vertice"
    verificar(antes, despues, inf)
    print("selftest OK: %d vertices" % len(inf["vertices"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
