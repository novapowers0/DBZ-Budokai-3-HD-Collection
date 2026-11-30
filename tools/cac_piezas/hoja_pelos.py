"""Hoja final de aprobacion de los PELOS (capa de pelo nativa con el arreglo de cara y nuca, I1572_CACPELOS):
cada fila = un pelo sobre Goku (traje 0), frente / 3/4 / perfil / espalda, mismo montaje que el combate (cac_juez.lamina).
  python tools/cac_piezas/hoja_pelos.py [--fids 307,266,...] [--salida png]"""
import argparse, sys, tempfile
from pathlib import Path
RAIZ = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(RAIZ / "tools" / "pruebas_heroe"), str(RAIZ / "mod center hd" / "cac"), str(RAIZ / "mod center hd"), str(RAIZ / "awo_tools")]
from PIL import Image, ImageDraw
import cac_juez
NOMBRES = {307: "Gotenks SSJ3", 266: "Goku SSJ", 267: "Goku SSJ2", 268: "Goku SSJ3", 383: "Trunks niño", 417: "Vegeta SSJ",
           419: "Vegeta SSJ2", 445: "Yamcha corto", 75: "Androide 17", 236: "Gohan joven SSJ", 237: "Gohan joven SSJ2",
           298: "Goten", 299: "Goten SSJ", 394: "Trunks futuro", 80: "Androide 18"}
ap = argparse.ArgumentParser()
ap.add_argument("--fids", default=",".join(map(str, NOMBRES)))
ap.add_argument("--juego", default="D:/DBZ3HD/rb_b")
ap.add_argument("--salida", default="E:/DBZ3HD_trabajo/fabrica/CAC_PIEZAS/hoja_pelos_final.png")
a = ap.parse_args()
import numpy as np
import model_render as mr
import vista_heroe as vh
afs = vh.abrir_afs(None, tempfile.mkdtemp(dir="D:/tmp"), a.juego)
base = afs.entry(vh._modelos_traje(0, 0)[0])
filas = []
for f in map(int, a.fids.split(",")):
    try:
        data, r = vh.combate_bin(base, vh.leer_ficha("cuerpo=0;traje=0;capa1=%d:pelo" % f), a.juego, afs)
        m = mr.Model(data)
        pose = vh.pose_de(m)
        W = np.asarray(m.worlds(pose))
        ctr = W[m.bone("HEAD")][:3, 3] + np.array([0, 1.0, 0])
        esc = 240 * .9 / 6.4
        im = Image.new("RGB", (960, 240), (88, 108, 138))
        for k, y in enumerate((0, 45, 90, 180)):
            v = mr.render(m, (240, 240), mr.rot_x(6.0) @ mr.rot_y(y), ctr, esc, pose=pose, outline=1.4, ss=2)
            fo = Image.new("RGBA", (240, 240), (88, 108, 138, 255)); fo.alpha_composite(Image.fromarray(v))
            im.paste(fo.convert("RGB"), (k * 240, 0))
        filas.append((f, im, "%d ventanas" % m.avb.n))
    except Exception as e:
        filas.append((f, None, "FALLO %s" % e))
    print(f, filas[-1][2], flush=True)
W = 240 * 4
hoja = Image.new("RGB", (W, 22 + len(filas) * 262), (34, 38, 48))
d = ImageDraw.Draw(hoja)
d.text((6, 4), "Pelos con arreglo de cara y nuca, primer plano: frente / 3/4 / perfil / espalda (fuera del juego, bin de combate)", fill=(255, 220, 90))
for k, (f, im, txt) in enumerate(filas):
    y = 22 + k * 262
    d.text((6, y + 2), "%d %s  (%s)" % (f, NOMBRES.get(f, ""), txt), fill=(255, 255, 255))
    if im is not None:
        hoja.paste(im, (0, y + 20))
    else:
        d.text((6, y + 40), txt, fill=(255, 120, 120))
hoja.save(a.salida); print(a.salida)
