"""CACPIEZAS: bruto de Blender -> mod center hd/cac/piezas_raza/<clave>.json (lo que se distribuye: solo NUESTRA malla).

  python tools/cac_piezas/construir.py [--bruto D:/tmp/cacpiezas/bruto] [--juego D:/DBZ3HD/rb_b] [claves...]

Por vertice: region (se duplica en las costuras entre regiones), normal suave por region, hueso (el de Blender o, si
viene vacio, el del vertice nativo mas cercano de la referencia = pesos copiados de la superficie) y holgura (distancia
a la superficie nativa por su normal, para separarla igual en otras formas)."""
import argparse
import json
import sys
import tempfile
from pathlib import Path

import numpy as np

RAIZ = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(RAIZ / "mod center hd" / "cac"), str(RAIZ / "mod center hd"), str(RAIZ / "awo_tools")]
DESTINO = RAIZ / "mod center hd" / "cac" / "piezas_raza"
# huesos que no sirven de ancla automatica (rigidos de cara/boca/manos)
NO_ANCLA = ("M_", "L00_", "N")


def construir(bruto, afs, modelos):
    import model_render as mr
    import piezas_raza as pr
    from scipy.spatial import cKDTree
    b = json.loads(bruto.read_text(encoding="utf-8"))
    fid = int(b["ref_fid"])
    if fid not in modelos:
        modelos[fid] = mr.Model(afs.entry(fid))
    m = modelos[fid]
    P0, N0 = m.posed()
    corto = [pr._corto(x) for x in m.labels]
    usados = np.unique(m.tris.reshape(-1))
    validos = np.array([v for v in usados if not corto[m.vbone[v]].startswith(NO_ANCLA)])
    arbol = cKDTree(P0[validos])
    P = np.asarray(b["P"], float)
    tris = np.asarray(b["tris"], int)
    reg = b["region_cara"]
    # duplicar vertices en costuras de region
    clave_v, nuevos, T = {}, [], []
    for t, r in zip(tris, reg):
        fila = []
        for v in t:
            k = (int(v), r)
            if k not in clave_v:
                clave_v[k] = len(nuevos)
                nuevos.append(k)
            fila.append(clave_v[k])
        T.append(fila)
    T = np.asarray(T, int)
    src = np.array([v for v, _ in nuevos])
    Pn = P[src]
    region = [r for _, r in nuevos]
    fn = np.cross(Pn[T[:, 1]] - Pn[T[:, 0]], Pn[T[:, 2]] - Pn[T[:, 0]])
    keep = np.linalg.norm(fn, axis=1) > 1e-9
    T, fn = T[keep], fn[keep]
    N = np.zeros_like(Pn)
    for j in range(3):
        np.add.at(N, T[:, j], fn)
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    d, j = arbol.query(Pn)
    q = validos[j]
    hueso = [b["hueso"][s] or corto[m.vbone[qq]] for s, qq in zip(src, q)]
    holgura = np.einsum("ij,ij->i", Pn - P0[q], N0[q])
    holgura = np.where(d < 1.5, np.maximum(holgura, .04), 9.0)
    idx = {c: i for i, c in enumerate(corto)}
    W = np.asarray(m.worlds())
    mundo, respaldo = {}, {}
    for h in set(hueso) | {b["ancla"]}:
        i = idx[h]
        while True:
            mundo[corto[i]] = W[i].round(5).tolist()
            p = m.parent[i]
            if p == i or p < 0:
                break
            respaldo.setdefault(corto[i], corto[p])
            i = p
    medida = pr._medida(m, P0, idx, b["ancla"], {})
    out = {k: b[k] for k in ("clave", "raza", "zona", "indice", "nombre_es", "nombre_en", "ancla", "quita", "ref_fid")}
    if "cuerpos" in b:   # Majin: la misma pieza modelada por cuerpo (grande / delgado)
        out["cuerpos"] = b["cuerpos"]
    out.update(P=Pn.round(4).tolist(), N=N.round(4).tolist(), tris=T.tolist(), region=region, hueso=hueso,
               holgura=holgura.round(3).tolist(), ref_mundo=mundo, ref_medida=round(medida, 5),
               respaldo=respaldo, licencia="Malla propia del proyecto (CACPIEZAS); sin arte de terceros")
    DESTINO.mkdir(parents=True, exist_ok=True)
    (DESTINO / (out["clave"] + ".json")).write_text(json.dumps(out, separators=(",", ":")), encoding="utf-8")
    print("%-20s %4d ventanas %4d triangulos regiones %s" % (out["clave"], len(Pn), len(T), sorted(set(region))))


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("claves", nargs="*")
    ap.add_argument("--bruto", type=Path, default=Path("D:/tmp/cacpiezas/bruto"))
    ap.add_argument("--juego", default="D:/DBZ3HD/rb_b")
    a = ap.parse_args()
    import vista_heroe as vh
    afs = vh.abrir_afs(None, tempfile.mkdtemp(dir="D:/tmp"), a.juego)
    modelos = {}
    for f in sorted(a.bruto.glob("*.json")):
        if not a.claves or f.stem in a.claves:
            construir(f, afs, modelos)
