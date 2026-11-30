"""CACPIEZAS: cuerpo de referencia LOCAL para modelar piezas propias en Blender.

  python tools/cac_piezas/ref.py 350 184 [--juego D:/DBZ3HD/rb_b] [--salida D:/tmp/cacpiezas/ref]

Escribe ref_<fid>.obj (malla en bind, un grupo por hueso) y ref_<fid>.json (huesos: mundo 4x4 y padre).
Solo lee el data_cmn.afs del jugador; la salida es de trabajo, nunca se distribuye."""
import argparse
import json
import sys
import tempfile
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(RAIZ / "mod center hd" / "cac"), str(RAIZ / "mod center hd"), str(RAIZ / "awo_tools")]


def exportar(fid, juego, salida):
    import numpy as np
    import model_render as mr
    import vista_heroe as vh
    afs = vh.abrir_afs(None, tempfile.mkdtemp(dir="D:/tmp"), juego)
    m = mr.Model(afs.entry(fid))
    P, N = m.posed()
    W = np.asarray(m.worlds())
    salida.mkdir(parents=True, exist_ok=True)
    corto = [lab.lstrip("X").split("_", 1)[-1] for lab in m.labels]
    with open(salida / f"ref_{fid}.obj", "w") as o:
        for p in P:
            o.write("v %.5f %.5f %.5f\n" % tuple(p))
        for n in N:
            o.write("vn %.5f %.5f %.5f\n" % tuple(n))
        por_hueso = {}
        for t in m.tris:
            por_hueso.setdefault(int(np.bincount(m.vbone[t]).argmax()), []).append(t)
        for b, ts in sorted(por_hueso.items()):
            o.write(f"g {corto[b]}\n")
            for t in ts:
                o.write("f %d//%d %d//%d %d//%d\n" % tuple(int(x) + 1 for v in t for x in (v, v)))
    (salida / f"ref_{fid}.json").write_text(json.dumps(dict(
        fid=fid, huesos=corto, padres=[int(p) for p in m.parent],
        mundo=[w.tolist() for w in W], vbone=m.vbone.tolist())), encoding="utf-8")
    return salida / f"ref_{fid}.obj"


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("fids", nargs="+", type=int)
    ap.add_argument("--juego", default="D:/DBZ3HD/rb_b")
    ap.add_argument("--salida", type=Path, default=Path("D:/tmp/cacpiezas/ref"))
    a = ap.parse_args()
    for f in a.fids:
        print(exportar(f, a.juego, a.salida))
