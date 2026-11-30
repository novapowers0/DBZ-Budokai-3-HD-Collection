"""CACPIEZAS: HOJA RESUMEN unica de aprobacion (razas + pelos) para el usuario.
  python tools/cac_piezas/resumen.py [--salida E:/DBZ3HD_trabajo/fabrica/CAC_PIEZAS/RESUMEN_APROBACION.png]
Arriba: conjuntos completos por raza, frente y espalda (fuera del juego, mismo bin que el combate).
Medio: fotos reales en combate (junto al luchador nativo). Abajo: hoja de pelos con el arreglo de cara y nuca."""
import argparse
import sys
import tempfile
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(RAIZ / "mod center hd" / "cac"), str(RAIZ / "mod center hd"), str(RAIZ / "awo_tools")]
import numpy as np                 # noqa: E402
from PIL import Image, ImageDraw   # noqa: E402

D = Path("E:/DBZ3HD_trabajo/fabrica/CAC_PIEZAS")
CONJUNTOS = [
    ("Namek · turbante, bufanda, hombreras de capas, vendas, fajín de Kaioshin", 11, 350,
     dict(tocado=1, cuello=1, torso=3, brazos=3, cintura=1)),
    ("Namek · capa con hombreras, hombreras de Namek, brazaletes, faldón", 11, 351,
     dict(espalda=1, torso=1, brazos=1, cintura=2)),
    ("Freezer IV · cresta de Cooler, hombreras dobles, cola con púas", 27, 184, dict(cresta=1, hombros=4, cola=1)),
    ("Freezer I · corona de cuernos (en I-III cabe una pieza grande)", 27, 181, dict(cresta=3)),
    ("Freezer 100% · cuernos de 2.ª forma, hombreras Ginyu", 27, 185, dict(cuernos=2, hombros=2)),
    ("Majin delgado · capa, chaleco de Buu, cinturón Majin", 35, 133, dict(espalda=1, cintura=2)),
]
COMBATE = [("Namek en combate (opus)", "combate_namek_nativas.png"), ("Freezer I en combate (opus)", "combate_freezer_nativas.png"),
           ("Majin con la capa arreglada (opus)", "combate_majin_capa_arreglo.png")]


def render(m, yaw, size):
    import model_render as mr
    import vista_heroe as vh
    pose = vh.pose_de(m)
    P, _ = m.posed(pose)
    u = np.unique(m.tris.reshape(-1))
    lo, hi = P[u].min(0), P[u].max(0)
    lo[2] = max(lo[2], -4)   # la cola en reposo sale recta hacia atras: no encoger la figura por ella
    ctr = (lo + hi) / 2
    esc = size * .9 / max(hi[1] - lo[1], hi[0] - lo[0], 1e-6)
    im = mr.render(m, (size, size), mr.rot_x(6.0) @ mr.rot_y(yaw), ctr, esc, pose=pose, outline=1.4, ss=2)
    f = Image.new("RGBA", (size, size), (88, 108, 138, 255))
    f.alpha_composite(Image.fromarray(im))
    return f.convert("RGB")


def main():
    import model_render as mr
    import piezas_raza as pr
    import vista_heroe as vh
    ap = argparse.ArgumentParser()
    ap.add_argument("--juego", default="D:/DBZ3HD/rb_b")
    ap.add_argument("--salida", default=str(D / "RESUMEN_APROBACION.png"))
    a = ap.parse_args()
    afs = vh.abrir_afs(None, tempfile.mkdtemp(dir="D:/tmp"), a.juego)
    S = 300
    W = 3 * (2 * S + 20)
    bloques = []
    fila = []
    for titulo, cuerpo, fid, zonas in CONJUNTOS:
        data, r = pr.aplicar_seguro(afs.entry(fid), dict(cuerpo=cuerpo, traje=0, **pr.codificar(pr.CUERPOS[cuerpo], zonas)), afs)
        m = mr.Model(data)
        c = Image.new("RGB", (2 * S + 20, S + 40), (34, 38, 48))
        c.paste(render(m, 20, S), (0, 40))
        c.paste(render(m, 200, S), (S + 20, 40))
        dd = ImageDraw.Draw(c)
        dd.text((4, 2), titulo, fill=(255, 220, 90))
        dd.text((4, 18), "frente / espalda · %d ventanas%s" % (m.avb.n, " · AVISO " + r["aviso"][:60] if r.get("aviso") else ""),
                fill=(200, 220, 255))
        fila.append(c)
        print(titulo, m.avb.n, r.get("aviso", ""), flush=True)
    for i in range(0, len(fila), 3):
        b = Image.new("RGB", (W, S + 40), (34, 38, 48))
        for k, c in enumerate(fila[i:i + 3]):
            b.paste(c, (k * (2 * S + 20), 0))
        bloques.append(b)
    comb = Image.new("RGB", (W, 520), (34, 38, 48))
    dd = ImageDraw.Draw(comb)
    for k, (t, f) in enumerate(COMBATE):
        if (D / f).is_file():
            im = Image.open(D / f).convert("RGB")
            w, h = im.size
            # columna izquierda (heroe): frente y espalda
            sub = Image.new("RGB", (w // 2, h // 2))
            sub.paste(im.crop((0, 0, w // 2, h // 4)), (0, 0))
            sub.paste(im.crop((0, h // 2, w // 2, 3 * h // 4)), (0, h // 4))
            sub.thumbnail((2 * S + 10, 490))
            comb.paste(sub, (k * (2 * S + 20), 26))
        dd.text((k * (2 * S + 20) + 4, 6), t + " · frente y espalda", fill=(255, 220, 90))
    bloques.append(comb)
    pel = D / "hoja_pelos_final.png"
    if pel.is_file():
        im = Image.open(pel).convert("RGB")
        # en dos columnas para que quepa
        w, h = im.size
        # cortar por filas enteras (cabecera de 22 px y 262 px por pelo, ver hoja_pelos.py), nunca a media fila
        filas = (h - 22) // 262
        corte = 22 + ((filas + 1) // 2) * 262
        mitad = Image.new("RGB", (2 * w, corte), (34, 38, 48))
        mitad.paste(im.crop((0, 0, w, corte)), (0, 0))
        mitad.paste(im.crop((0, corte, w, h)), (w, 22))
        mitad.thumbnail((W, 10000))
        cab = Image.new("RGB", (W, 24), (34, 38, 48))
        ImageDraw.Draw(cab).text((4, 4), "PELOS con el arreglo de cara y nuca (primer plano: frente / 3/4 / perfil / espalda)",
                                 fill=(255, 220, 90))
        bloques += [cab, mitad]
    cab = Image.new("RGB", (W, 30), (20, 24, 32))
    ImageDraw.Draw(cab).text((6, 8), "RESUMEN DE APROBACION · piezas de raza del creador y pelos · filas APAGADAS hasta tu visto "
                             "bueno · la malla y la textura salen de tu juego (no se distribuye arte)", fill=(255, 255, 255))
    bloques.insert(0, cab)
    out = Image.new("RGB", (W, sum(b.height for b in bloques)), (34, 38, 48))
    y = 0
    for b in bloques:
        out.paste(b, (0, y))
        y += b.height
    out.save(a.salida)
    print(a.salida, out.size)


if __name__ == "__main__":
    main()
