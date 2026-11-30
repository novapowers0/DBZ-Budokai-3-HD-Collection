"""Trajes por injerto (TRAJES_ALT, 28/11): el personaje NATIVO del jugador (cabeza, pelo, cara, expresiones y formas de B3 HD)
vestido con prendas de otro modelo: el de un traje de la comunidad (archivo del mod) o el de otro personaje del juego. Usa
la maquinaria de capas del creador (cac/vista_heroe.py: injertar_accesorio_b3 + _recortar_base_capas).

traje.toml:
  modelos = ["juego:416", ...]            el modelo nativo de cada forma (el anfitrion)
  injerto_modelos = [0, 1, 2, 4]          formas que se visten (por defecto todas)
  ocultar = ["piernas", "botas", "guantes", "mangas"]   partes del anfitrion que la ropa nueva sustituye
  camiseta = [246, 246, 240]              (opcional) el pecho del anfitrion de ese color: la camiseta bajo una camisa abierta
  [[traje.injerto]]
  fuente = "modelos/base.amb" | "juego:225"
  parte = "camisa" | "pantalon" | "zapatos" | "manos"
  colores = [...]                         (opcional) recolor de la fuente antes de injertar (colores.recolor_regiones)
"""
import os
import sys

import numpy as np

PARTES = ("camisa", "pantalon", "zapatos", "manos")
OCULTABLES = ("piernas", "botas", "guantes", "mangas")


def _vh():
    cac = os.path.join(os.path.dirname(os.path.abspath(__file__)), "cac")
    if cac not in sys.path:
        sys.path.insert(0, cac)
    import vista_heroe
    return vista_heroe


def _hsv(vh, model, i):
    c = np.asarray(vh._color_tri(model, i)[:3], float)
    if c.max() > 1.5:
        c = c / 255.0
    h, s, v = vh._rgb_hsv(c[None])
    return float(h[0]), float(s[0]), float(v[0])


def _por_textura(vh, donor, z, parte):
    """Camisa / pantalon de un modelo de la comunidad: las TEXTURAS enteras cuyos triangulos de color son rosas-rojos-claros
    (camisa) o azules (pantalon); asi entran tambien letras, parches y costuras de esa prenda."""
    piel = vh._es_piel(donor)
    votos = {}
    for i in range(len(donor.tris)):
        if piel[i] or z[i] in ("cara", "pelo"):
            continue
        h, s, _v = _hsv(vh, donor, i)
        clase = "camisa" if ((h >= 280 or h <= 20) and s > 0.12) else "pantalon" if (200 <= h < 280 and s > 0.25) else None
        if clase:
            t = donor.mats[donor.tri_mat[i]]["tex"]
            votos.setdefault(t, {}).setdefault(clase, 0)
            votos[t][clase] += 1
    texs = {t: max(v, key=v.get) for t, v in votos.items()}

    def sel(cl):
        return [i for i in range(len(donor.tris)) if not piel[i] and z[i] not in ("cara", "pelo")
                and texs.get(donor.mats[donor.tri_mat[i]]["tex"]) == cl]
    idx = sel(parte)
    if parte == "pantalon":   # la cintura del pantalon queda bajo la camisa: por detras, fuera lo que sube por encima del bajo
        P, _ = donor.posed()
        cam = sel("camisa")
        bajo = min(P[donor.tris[i]].mean(0)[1] for i in cam) if cam else 1e9
        idx = [i for i in idx if P[donor.tris[i]].mean(0)[1] < bajo + 0.25 or P[donor.tris[i]].mean(0)[2] > 0]
    return np.asarray(idx, int)


def _tris_parte(vh, orig):
    def f(donor, dz, parte):
        z = np.asarray(dz)
        if parte in ("camisa", "pantalon"):
            return _por_textura(vh, donor, z, parte)
        if parte == "zapatos":
            return np.flatnonzero(z == "botas")
        if parte == "manos":
            return np.flatnonzero((z == "guantes") & vh._es_piel(donor))
        return orig(donor, dz, parte)
    return f


def vestir(host, injertos, fuente, ocultar=OCULTABLES, camiseta=None):
    """host = bin HD nativo de la forma; injertos = [{"fuente", "parte", "colores"?}]; fuente(str) -> bin HD de la fuente.
    -> bin vestido. Nunca a medias: un fallo lanza la excepcion (roster_build omite el traje)."""
    vh = _vh()
    import injertar_pelo as ip
    if camiseta:
        import trajes_pintados as tp
        host = tp.pintar(host, [{"zona": "torso", "color": list(camiseta), "lineas": True}])
    base = vh.mr.Model(host)
    hz = np.asarray(vh._zonas_pieza_b3(base))
    piel = vh._es_piel(base)
    por_parte = {p: hz == p for p in ocultar if p in ("piernas", "botas", "guantes")}
    if "mangas" in ocultar:   # la tela del brazo del anfitrion (las mangas nuevas la tapan; asomaba por los hombros)
        por_parte["mangas"] = np.array([hz[i] == "torso" and not piel[i] and any(
            ("ARM1" in base.labels[int(b)] or "ARMROT" in base.labels[int(b)]) for b in base.vbone[base.tris[i]])
            for i in range(len(base.tris))])
    por_draw = ip.triangulos_por_draw(base)
    fuentes, falsos = {}, {}
    for k, inj in enumerate(injertos):
        if inj.get("parte") not in PARTES:
            raise ValueError("parte de injerto desconocida %r (hay %s)" % (inj.get("parte"), ", ".join(PARTES)))
        clave = (inj["fuente"], repr(inj.get("colores")))
        if clave not in falsos:
            datos = fuente(inj["fuente"])
            if inj.get("colores"):
                import colores
                datos, _ = colores.recolor_regiones(datos, inj["colores"])
            falsos[clave] = 990000 + len(falsos)
            fuentes[falsos[clave]] = datos

    class _Afs:
        def entry(self, f):
            return fuentes[f]
    orig = vh._tris_parte
    vh._tris_parte = _tris_parte(vh, orig)
    try:
        out = host
        for inj in injertos:
            out, _r = vh.injertar_accesorio_b3(out, falsos[(inj["fuente"], repr(inj.get("colores")))], _Afs(),
                                               inj["parte"], libre=True)
    finally:
        vh._tris_parte = orig
    out, _ocultos = vh._recortar_base_capas(out, base, por_parte, set(por_parte), por_draw)
    return out
