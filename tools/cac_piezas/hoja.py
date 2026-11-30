"""CACPIEZAS: hoja de contacto fuera del juego (mismo bin que el combate: piezas_raza.aplicar sobre el modelo nativo).

  python tools/cac_piezas/hoja.py namek  [--claves a,b] [--salida E:/DBZ3HD_trabajo/fabrica/CAC_PIEZAS/hoja_namek.png]
  python tools/cac_piezas/hoja.py freezer
  python tools/cac_piezas/hoja.py majin_g      (Buu gordo, cuerpo 34)  ·  majin_d (delgados 35/36)

Por pieza: 4 vistas (frente, 3/4, perfil, espalda) sobre el modelo de referencia y una tira 3/4 por cada modelo de la
raza (trajes de Piccolo; formas I..100% y Cooler). Cuenta ventanas (tope 3261) y triangulos quitados."""
import argparse
import sys
import tempfile
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(RAIZ / "mod center hd" / "cac"), str(RAIZ / "mod center hd"), str(RAIZ / "awo_tools"),
                str(RAIZ / "tools" / "pruebas_heroe")]
import numpy as np                 # noqa: E402
from PIL import Image, ImageDraw   # noqa: E402

MODELOS = {"namek": (11, [350, 351, 352, 353]), "freezer": (27, [181, 182, 183, 184, 185, 186, 166, 168]),
           "majin_g": (34, [128, 129]), "majin_d": (35, [133, 134, 141, 142])}
VISTAS = (0, 45, 90, 180)


def vistas(model, size, giros, ctr=None, esc=None):
    import model_render as mr
    import vista_heroe as vh
    pose = vh.pose_de(model)
    P, _ = model.posed(pose)
    usados = np.unique(model.tris.reshape(-1))
    lo, hi = P[usados].min(0), P[usados].max(0)
    if ctr is None:
        ctr = (lo + hi) / 2
        esc = size * 0.9 / max(hi[1] - lo[1], np.linalg.norm([hi[0] - lo[0], hi[2] - lo[2]]), 1e-6)
    return [mr.render(model, (size, size), mr.rot_x(6.0) @ mr.rot_y(y), ctr, esc, pose=pose, outline=1.4, ss=2)
            for y in giros], ctr, esc


def main():
    import model_render as mr
    import piezas_raza as pr
    import vista_heroe as vh
    ap = argparse.ArgumentParser()
    ap.add_argument("raza")
    ap.add_argument("--claves", default="")
    ap.add_argument("--juego", default="D:/DBZ3HD/rb_b")
    ap.add_argument("--salida")
    ap.add_argument("--size", type=int, default=220)
    a = ap.parse_args()
    cuerpo, fids = MODELOS[a.raza]
    pr.catalogo.cache_clear()
    pr.cargar.cache_clear()
    raza = a.raza.split("_")[0]
    filas = [f for f in pr.catalogo() if f[0] == raza and (not a.claves or f[3] in a.claves.split(","))
             and cuerpo in pr.cargar(f[3]).get("cuerpos", (cuerpo,))]
    afs = vh.abrir_afs(None, tempfile.mkdtemp(dir="D:/tmp"), a.juego)
    S, s2 = a.size, a.size * 3 // 4
    W = S * 4 + s2 * len(fids)
    hoja = Image.new("RGB", (W, (S + 22) * len(filas) + 4), (34, 38, 48))
    d = ImageDraw.Draw(hoja)
    log = []
    for k, (_r, zona, idx, clave, nombre, _en) in enumerate(filas):
        y0 = k * (S + 22)
        ficha = dict(cuerpo=cuerpo, traje=0, **pr.codificar(raza, {zona: idx}))
        ref = pr.cargar(clave).get("ref_fid", {"namek": 350, "freezer": 184}.get(a.raza, fids[0]))
        texto = []
        for j, fid in enumerate([ref] + fids):
            base = afs.entry(fid)
            try:
                data, r = pr.aplicar(base, ficha, afs)
                m = mr.Model(data)
                texto.append("%d:%dv" % (fid, m.avb.n))
            except Exception as e:   # noqa: BLE001
                texto.append("%d:FALLO" % fid)
                log.append("%s %d FALLO %s: %s" % (clave, fid, type(e).__name__, e))
                continue
            if j == 0:
                imgs, _, _ = vistas(m, S, VISTAS)
                for v, im in enumerate(imgs):
                    fondo = Image.new("RGBA", (S, S), (88, 108, 138, 255))
                    fondo.alpha_composite(Image.fromarray(im))
                    hoja.paste(fondo.convert("RGB"), (v * S, y0 + 20))
            else:
                imgs, _, _ = vistas(m, s2, (35,))
                fondo = Image.new("RGBA", (s2, s2), (70, 86, 110, 255))
                fondo.alpha_composite(Image.fromarray(imgs[0]))
                hoja.paste(fondo.convert("RGB"), (4 * S + (j - 1) * s2, y0 + 20 + (S - s2)))
                d.text((4 * S + (j - 1) * s2 + 3, y0 + 20 + S - s2), str(fid), fill=(255, 255, 255))
        d.text((4, y0 + 4), "%s (%s %d) · %s" % (nombre, zona, idx, "  ".join(texto)), fill=(255, 220, 90))
        log.append("%s %s" % (clave, " ".join(texto)))
    salida = Path(a.salida or "E:/DBZ3HD_trabajo/fabrica/CAC_PIEZAS/hoja_%s.png" % a.raza)
    salida.parent.mkdir(parents=True, exist_ok=True)
    hoja.save(salida)
    print("\n".join(log))
    print(salida)


if __name__ == "__main__":
    main()
