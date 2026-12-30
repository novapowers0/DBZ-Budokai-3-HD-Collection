# -*- coding: utf-8 -*-
"""Banda blanca en telas grandes, sin abrir el juego.

El juego pinta de blanco lo que queda casi de canto a la cámara (|normal · mirada| <= 0,109). En un triángulo pequeño
es un filo; en una falda, capa o abrigo de triángulos grandes, que además se estiran al abrir las piernas, es una banda
que aparece y desaparece. Mide, en reposo y en unas posturas de piernas abiertas y desde 24 lados, la mancha blanca
mayor de un solo triángulo de cada material (unidades del juego al cuadrado). Un punto con la normal a cero no brilla:
así se arregla. Es una estimación: no usa los movimientos del personaje.

  python "mod center hd/kit/banda.py" <modelo.bin> [...]
"""
from __future__ import annotations

import os
import sys

MC = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if MC not in sys.path:
    sys.path.insert(0, MC)

FILO = 0.109        # corte del brillo de borde en el juego
LIMITE = 3.0        # los personajes oficiales no pasan de 2,8; las faldas que se veían mal daban de 3,4 a 19
# (pierna derecha, pierna izquierda) = (hacia delante, hacia fuera), en grados
POSTURAS = (((0, 0), (0, 0)), ((60, 35), (-20, 25)), ((-20, 25), (60, 35)), ((95, 0), (-15, 0)), ((-15, 0), (95, 0)),
            ((10, 85), (0, 10)), ((0, 10), (10, 85)))


def _posturas(m):
    """(posiciones, normales sin normalizar) por postura, con el reparto de peso del juego: hueso * w + padre * (1 - w)."""
    import numpy as np  # noqa: PLC0415
    from model_render import rot_x, rot_z  # noqa: PLC0415
    B = np.array(m.worlds())
    inv = np.linalg.inv(B)
    padre = np.array(m.parent)[m.vbone]
    w = np.where(padre < 0, 1, np.clip(m.avb.window_struct()["w"], 0, 1))[:, None, None]
    muslos = [next((i for i, n in enumerate(m.labels) if n.lstrip("X").split("_", 1)[-1] == s), None)
              for s in ("RLEGROT", "LLEGROT")]
    con_piernas = None not in muslos
    for angulos in POSTURAS if con_piernas else POSTURAS[:1]:
        pose = {}
        for i, (delante, fuera) in zip(muslos, angulos) if con_piernas else ():
            pose[i] = rot_z(fuera if B[i][0, 3] > 0 else -fuera) @ rot_x(-delante)
        M = np.array(m.worlds(pose)) @ inv
        A = (M[m.vbone] * w + M[np.maximum(padre, 0)] * (1 - w)) @ B[m.vbone]
        yield (np.einsum("nij,nj->ni", A[:, :3, :3], m.pos) + A[:, :3, 3], np.einsum("nij,nj->ni", A[:, :3, :3], m.nrm))


def medir(datos, limite=LIMITE):
    """[(mancha, material, altura en reposo)] de los materiales que pasan de `limite`, de mayor a menor."""
    import numpy as np  # noqa: PLC0415
    from model_render import Model  # noqa: PLC0415
    m = Model(datos)
    if not len(m.tris):
        return []
    u = np.array([(i, j, 6 - i - j) for i in range(7) for j in range(7 - i)]) / 6
    g = np.radians(np.arange(0, 360, 15))
    V = np.stack([np.sin(g), 0 * g, np.cos(g)])
    peor = np.zeros(len(m.tris))
    for P, N in _posturas(m):
        a, b, c = (P[m.tris[:, i]] for i in range(3))
        G = np.cross(b - a, c - a) / 2
        z = np.flatnonzero(np.linalg.norm(G, axis=1) > limite)      # la mancha nunca supera al triángulo
        G, T = G[z], m.tris[z]
        G *= np.where(np.einsum("ij,ij->i", G, N[T].sum(1)) < 0, -1, 1)[:, None]
        n = np.einsum("qk,tkj->tqj", u, N[T])
        largo = np.linalg.norm(n, axis=2)
        n /= np.maximum(largo, 1e-9)[..., None]
        blanco = ((np.abs(n @ V) <= FILO) & (largo > 1e-6)[..., None]).mean(1)
        peor[z] = np.maximum(peor[z], (blanco * np.maximum(G @ V, 0)).max(1))
    alto = m.posed(None)[0][m.tris][:, :, 1].mean(1)
    out = []
    for k in np.unique(m.tri_mat[peor > limite]):
        i = np.where(m.tri_mat == k, peor, 0).argmax()
        out.append((float(peor[i]), int(k), float(alto[i])))
    return sorted(out, reverse=True)


if __name__ == "__main__":
    for f in sys.argv[1:]:
        with open(f, "rb") as fh:
            r = medir(fh.read())
        print(f, "; ".join("material %d: %.1f (altura %.1f)" % (k, v, y) for v, k, y in r) or "sin banda")
