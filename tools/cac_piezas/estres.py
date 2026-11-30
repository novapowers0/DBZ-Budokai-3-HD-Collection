"""CACPIEZAS: piezas en POSES DE COMBATE fuera del juego (la hoja solo ve la pose quieta y esconde los desgarros).

  python tools/cac_piezas/estres.py majin_g --zonas cabeza=2,cuello=1,espalda=1,piernas=1 [--salida png]

Fila por pose (quieto, patada, guardia, giro de cabeza, agachado) x 4 vistas, mismo bin que el combate (piezas_raza.aplicar)."""
import argparse
import sys
import tempfile
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(RAIZ / "mod center hd" / "cac"), str(RAIZ / "mod center hd"), str(RAIZ / "awo_tools"),
                str(RAIZ / "tools" / "cac_piezas")]
import numpy as np                 # noqa: E402
from PIL import Image, ImageDraw   # noqa: E402

GIROS = (0, 45, 90, 180)


def poses(m):
    import model_render as mr
    idx = {mr_c(lab): i for i, lab in enumerate(m.labels)}
    base = m.arms_down()

    def p(**rot):
        out = dict(base)
        for h, R in rot.items():
            if h in idx:
                out[idx[h]] = R @ out.get(idx[h], np.eye(3))
        return out
    return [("quieto", base),
            ("patada", p(LLEG1=mr.rot_x(-75), RLEG1=mr.rot_x(25), LLEG2=mr.rot_x(30))),
            ("zancada", p(LLEG1=mr.rot_x(40), RLEG1=mr.rot_x(-40), RLEG2=mr.rot_x(50), STMC=mr.rot_x(15))),
            ("cabeza", p(HEAD=mr.rot_y(50) @ mr.rot_x(-25), CHEST=mr.rot_y(25))),
            ("abierto", p(LLEG1=mr.rot_z(-35), RLEG1=mr.rot_z(35), LARMROT=mr.rot_z(68), RARMROT=mr.rot_z(-68))),
            # 29/11: golpes inclinados (torso hacia delante / atras sobre la cadera): donde asomaba la capa rigida
            ("inclinado", p(STMC=mr.rot_x(30), CHEST=mr.rot_x(20), LLEG1=mr.rot_x(-30), RLEG1=mr.rot_x(-30))),
            ("atras", p(STMC=mr.rot_x(-25), CHEST=mr.rot_x(-15)))]


def mr_c(lab):
    return lab.lstrip("X").split("_", 1)[-1]


def main():
    import hoja
    import model_render as mr
    import piezas_raza as pr
    import vista_heroe as vh
    ap = argparse.ArgumentParser()
    ap.add_argument("raza")
    ap.add_argument("--zonas", default="")
    ap.add_argument("--fid", type=int)
    ap.add_argument("--juego", default="D:/DBZ3HD/rb_b")
    ap.add_argument("--salida")
    ap.add_argument("--size", type=int, default=200)
    a = ap.parse_args()
    cuerpo, fids = hoja.MODELOS[a.raza]
    raza = a.raza.split("_")[0]
    zonas = {k: int(v) for k, v in (x.split("=") for x in a.zonas.split(",") if x)}
    afs = vh.abrir_afs(None, tempfile.mkdtemp(dir="D:/tmp"), a.juego)
    data, r = pr.aplicar_seguro(afs.entry(a.fid or fids[0]), afs=afs, ficha=dict(cuerpo=cuerpo, traje=0, **pr.codificar(raza, zonas)))
    m = mr.Model(data)
    S = a.size
    lista = poses(m)
    hojaimg = Image.new("RGB", (S * len(GIROS), (S + 16) * len(lista)), (34, 38, 48))
    d = ImageDraw.Draw(hojaimg)
    for k, (nombre, pose) in enumerate(lista):
        P, _ = m.posed(pose)
        usados = np.unique(m.tris.reshape(-1))
        lo, hi = P[usados].min(0), P[usados].max(0)
        ctr = (lo + hi) / 2
        esc = S * .88 / max(hi[1] - lo[1], np.linalg.norm([hi[0] - lo[0], hi[2] - lo[2]]))
        for v, g in enumerate(GIROS):
            im = mr.render(m, (S, S), mr.rot_x(6.0) @ mr.rot_y(g), ctr, esc, pose=pose, outline=1.4, ss=2)
            fondo = Image.new("RGBA", (S, S), (88, 108, 138, 255))
            fondo.alpha_composite(Image.fromarray(im))
            hojaimg.paste(fondo.convert("RGB"), (v * S, k * (S + 16) + 16))
        d.text((4, k * (S + 16) + 2), nombre, fill=(255, 220, 90))
    salida = Path(a.salida or "D:/tmp/cacpiezas/estres_%s.png" % a.raza)
    hojaimg.save(salida)
    print(r.get("piezas_propias"), r.get("aviso", ""))
    print(salida)


if __name__ == "__main__":
    main()
