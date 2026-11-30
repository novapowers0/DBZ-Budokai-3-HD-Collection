"""Juez determinista de pantallas Héroe (MOD2-COLECCION): sin modelo, sin azar; misma entrada = misma nota.

Entrada: una lámina con la maqueta a la izquierda y la captura del juego a la derecha (`juez*_her05.png`), o dos
archivos (--maqueta, --captura). Compara en una rejilla fija 16x9: (1) estructura = mapa de bordes (dónde hay UI),
(2) tono = luminosidad media, (3) color = croma medio. El texto concreto no cuenta: el contenido cambia entre partidas.
Salida: nota 0-10 (calibrada: la lámina de Evolución aceptada 8/10 da ~8) y las 6 celdas que más se alejan, con su
posición en porcentaje del ancho/alto, para arreglar lo que de verdad falla. Uso:
  python tools/pruebas_heroe/juez_det.py LAMINA.png [--json salida.json]
  python tools/pruebas_heroe/juez_det.py --maqueta M.png --captura C.png
"""
import argparse, json, sys
import numpy as np
from PIL import Image

GX, GY, W, H = 16, 9, 960, 540


def _mapas(im):
    im = im.convert("RGB").resize((W, H), Image.BILINEAR)
    a = np.asarray(im, np.float32) / 255.0
    lum = a @ np.array([0.299, 0.587, 0.114], np.float32)
    gy, gx = np.gradient(lum)
    borde = np.hypot(gx, gy)
    croma = a.max(2) - a.min(2)
    def celdas(m):
        return m.reshape(GY, H // GY, GX, W // GX).mean((1, 3))
    return celdas(borde), celdas(lum), celdas(croma)


def comparar(maq, cap):
    mb, ml, mc = _mapas(maq)
    cb, cl, cc = _mapas(cap)
    esc = max(mb.max(), cb.max(), 1e-6)
    d_b = np.abs(mb - cb) / esc                       # estructura
    d_l = np.abs(ml - cl)                             # tono
    d_c = np.abs(mc - cc)                             # color
    d = 0.5 * d_b + 0.3 * d_l + 0.2 * d_c             # pesos fijos
    nota = float(np.clip(10.0 - 28.0 * d.mean(), 0, 10))   # 28 = calibración con Evolución 8/10
    orden = np.dstack(np.unravel_index(np.argsort(-d, axis=None), d.shape))[0][:6]
    peores = [{"x_pct": round(100 * x / GX), "y_pct": round(100 * y / GY), "desv": round(float(d[y, x]), 3),
               "mayor": ["estructura", "tono", "color"][int(np.argmax([0.5 * d_b[y, x], 0.3 * d_l[y, x], 0.2 * d_c[y, x]]))]}
              for y, x in orden]
    return round(nota, 2), peores


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("lamina", nargs="?")
    ap.add_argument("--maqueta"); ap.add_argument("--captura"); ap.add_argument("--json")
    a = ap.parse_args()
    if a.lamina:
        im = Image.open(a.lamina); w = im.width // 2
        maq, cap = im.crop((0, 0, w, im.height)), im.crop((w, 0, im.width, im.height))
    elif a.maqueta and a.captura:
        maq, cap = Image.open(a.maqueta), Image.open(a.captura)
    else:
        ap.error("falta la lámina o --maqueta y --captura")
    nota, peores = comparar(maq, cap)
    out = {"nota": nota, "peores_celdas": peores}
    print(json.dumps(out, ensure_ascii=False))
    if a.json:
        open(a.json, "w", encoding="utf-8").write(json.dumps(out, ensure_ascii=False, indent=1))


if __name__ == "__main__":
    sys.exit(main())
