"""CACPIEZAS: primer plano de piezas (cabeza / torso / cola) para revisar forma y color.
  python tools/cac_piezas/cerca.py <cuerpo> <fid> <clave,clave> [--zona HEAD|CHEST|T_TAIL3] [--salida png]"""
import argparse, sys, tempfile
from pathlib import Path
RAIZ = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(RAIZ / "mod center hd" / "cac"), str(RAIZ / "mod center hd"), str(RAIZ / "awo_tools")]
import numpy as np
from PIL import Image

def main():
    import model_render as mr, piezas_raza as pr, vista_heroe as vh
    ap = argparse.ArgumentParser()
    ap.add_argument("cuerpo", type=int); ap.add_argument("fid", type=int); ap.add_argument("claves")
    ap.add_argument("--zona", default="HEAD"); ap.add_argument("--radio", type=float, default=3.2)
    ap.add_argument("--juego", default="D:/DBZ3HD/rb_b"); ap.add_argument("--salida", default="D:/tmp/cacpiezas/cerca.png")
    a = ap.parse_args()
    raza = pr.CUERPOS[a.cuerpo]
    zonas = {}
    for c in a.claves.split(","):
        if c:
            f = next(x for x in pr.catalogo() if x[3] == c); zonas[f[1]] = f[2]
    afs = vh.abrir_afs(None, tempfile.mkdtemp(dir="D:/tmp"), a.juego)
    data, r = pr.aplicar(afs.entry(a.fid), afs=afs, ficha=dict(cuerpo=a.cuerpo, traje=0, **pr.codificar(raza, zonas)))
    m = mr.Model(data)
    pose = vh.pose_de(m)
    W = np.asarray(m.worlds(pose)); b = m.bone(a.zona)
    ctr = W[b][:3, 3] + np.array([0, .6 if a.zona == "HEAD" else 0, 0])
    esc = 400 * .9 / (2 * a.radio)
    out = Image.new("RGB", (1600, 400), (88, 108, 138))
    for k, y in enumerate((0, 45, 90, 180)):
        im = mr.render(m, (400, 400), mr.rot_x(6.0) @ mr.rot_y(y), ctr, esc, pose=pose, outline=1.4, ss=2)
        f = Image.new("RGBA", (400, 400), (88, 108, 138, 255)); f.alpha_composite(Image.fromarray(im))
        out.paste(f.convert("RGB"), (k * 400, 0))
    out.save(a.salida); print(a.salida, {k: v for k, v in r.items() if k in ("anfitriones", "escala", "quitados", "ventanas")})

main()
