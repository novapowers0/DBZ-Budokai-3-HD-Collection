#!/usr/bin/env python3
"""vista_vuelo_ar.py - malla (.sk) y banco de vuelo (.tk) de un luchador de mod para el mapa de Another Road.

Su modelo vive suelto en mods/_roster, fuera del data_cmn.afs que leen vista_b2.py y vista_tactics.py. Aquí sólo
se les da un lector que ve las dos cosas. --b3 es el luchador nativo que presta el vuelo (mismos huesos y padres).
Uso: python vista_vuelo_ar.py --juego <carpeta> --fid 5888 --b3 11 [--us <carpeta us>]
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, "cac"), HERE]
import numpy as np  # noqa: E402
import vista_b2  # noqa: E402
import vista_heroe  # noqa: E402
import vista_tactics  # noqa: E402


def soltar_antebrazo(m):
    """Con el molde de Piccolo (sin LARM2 en su paleta) la fábrica deja el antebrazo pegado a ARM1 y el codo no dobla
    (el mismo caso que corrige awo_tools/dae_a_b3.py). Aquí, lo que pasa del codo se cuelga de ARM2."""
    nom = [x.split("_", 2)[-1] for x in m.labels]
    for lado in "LR":
        a1, a2 = (next((i for i, n in enumerate(nom) if n == lado + h), None) for h in ("ARM1", "ARM2"))
        if a1 is None or a2 is None or m.parent[a2] != a1:
            continue
        antebrazo = [a2] + [i for i, n in enumerate(nom) if n in [lado + "ZARM%d" % k for k in range(4, 8)]]
        usados = np.unique(m.tris)
        if np.isin(m.vbone[usados], antebrazo).any():
            continue
        L = np.asarray(m.local[a2], float)
        codo = L[:3, 3]
        v = np.where((m.vbone == a1) & (m.pos @ codo > 0.9 * (codo @ codo)))[0]
        m.pos[v] = (m.pos[v] - codo) @ L[:3, :3]
        m.nrm[v] = m.nrm[v] @ L[:3, :3]
        m.vbone[v] = a2
        print("vista_vuelo_ar: codo %s, %d vertices a ARM2" % (lado, len(v)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--juego", required=True)
    ap.add_argument("--fid", type=int, required=True)
    ap.add_argument("--b3", type=int, required=True)
    ap.add_argument("--us", default=None)
    a = ap.parse_args()

    class Afs(vista_heroe.AfsRoster):
        roster_us = os.path.join(a.juego, "mods", "_roster", "us")

    vista_heroe.rb.Afs = Afs
    exportar = vista_b2.exportar_sk
    vista_b2.exportar_sk = lambda m, *r: (soltar_antebrazo(m), exportar(m, *r))[1]
    comunes = ["--juego", a.juego, "--fid", str(a.fid), "--id", str(a.b3)] + (["--us", a.us] if a.us else [])
    for modulo, extra in ((vista_b2, []), (vista_tactics, ["--vuelo-ar", "--b3", str(a.b3)])):
        sys.argv = [modulo.__file__, *comunes, *extra]
        fallo = modulo.main()
        if fallo:
            return fallo
    return 0


if __name__ == "__main__":
    sys.exit(main())
