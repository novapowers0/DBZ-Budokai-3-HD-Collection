"""Trajes pintados (TRAJES_ALT): trajes nuevos SIN ARTE sobre el modelo NATIVO del jugador. El traje.toml solo trae datos:
  [[traje.capa]]  pintura desde posiciones 3D (cada texel sabe su punto del cuerpo en reposo): TIPOS
  [[traje.forma]] volumen moviendo vertices (misma topologia, huesos y pesos): FORMAS
El arte sale del data_cmn de quien lo instala; el codigo vive aqui, con el lanzador. Guia: docs/02_mods/TRAJES_PINTADOS.md.

  traje(hd_bin, capas, formas) -> hd_bin
  python trajes_pintados.py autoprueba
"""
import io
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont


def texeles(model, t, P=None, N=None):
    if P is None:
        P, N = model.posed()
    H, W = model.tex[t].shape[:2]
    tex = np.array([model.mats[k]["tex"] for k in model.tri_mat])
    tris = model.tris[tex == t]
    rows, cols, pts, nrs = [], [], [], []
    for a, b, c in tris:
        uv = model.uv[[a, b, c]]
        x = uv[:, 0] * W - 0.5
        y = uv[:, 1] * H - 0.5
        x0, x1 = int(np.floor(x.min())), int(np.ceil(x.max()))
        y0, y1 = int(np.floor(y.min())), int(np.ceil(y.max()))
        if x1 - x0 > 2 * W or y1 - y0 > 2 * H:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1), np.arange(y0, y1 + 1))
        gx, gy = gx.ravel(), gy.ravel()
        d = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
        if abs(d) < 1e-9:
            continue
        l0 = ((y[1] - y[2]) * (gx - x[2]) + (x[2] - x[1]) * (gy - y[2])) / d
        l1 = ((y[2] - y[0]) * (gx - x[2]) + (x[0] - x[2]) * (gy - y[2])) / d
        l2 = 1 - l0 - l1
        e = -0.6 / max(abs(d) ** 0.5, 1)   # un poco de margen: los bordes del triangulo tambien se pintan
        ok = (l0 >= e) & (l1 >= e) & (l2 >= e)
        if not ok.any():
            continue
        L = np.stack([l0[ok], l1[ok], l2[ok]], 1)
        rows.append(gy[ok] % H); cols.append(gx[ok] % W)
        pts.append(L @ P[[a, b, c]]); nrs.append(L @ N[[a, b, c]])
    if not rows:
        return None
    r, c = np.concatenate(rows), np.concatenate(cols)
    Pp, Nn = np.concatenate(pts), np.concatenate(nrs)
    # un texel compartido por varios triangulos (costuras): se queda el primero
    k = r * W + c
    _, first = np.unique(k, return_index=True)
    return dict(ij=(r[first], c[first]), P=Pp[first], N=Nn[first], H=H, W=W)


def escribir(hd, cambios):
    """cambios = {indice textura: RGBA uint8 HxWx4} -> bin con esas texturas re-codificadas DXT3 (mismo tamano)."""
    import colores
    from texture_b3 import encode_dxt3
    b = bytearray(hd)
    for i, (o, dl) in enumerate(colores._azt_texturas(bytes(b))):
        if i in cambios:
            data = bytes(b[o:o + 128]) + encode_dxt3(cambios[i])
            assert len(data) <= dl, "textura %d no cabe" % i
            b[o:o + len(data)] = data
    return bytes(b)


def rgba(hd, i):
    import colores
    from PIL import Image
    o, dl = colores._azt_texturas(hd)[i]
    return np.array(Image.open(io.BytesIO(hd[o:o + dl])).convert("RGBA"))

TINTA = np.array([20, 16, 24])


def _tenir(img, sel, rgb, orig, lineas=True):
    """color plano con las lineas de tinta del original (lo oscuro del original sigue negro; lineas=False las borra)."""
    lum = orig[..., :3].astype(float).max(-1)
    ref = np.median(lum[sel]) if sel.any() else 128
    rel = np.clip(lum / max(ref, 1), 0.0, 1.25)
    col = np.clip(rgb[None] * np.clip(rel[sel], 0.55, 1.1)[:, None], 0, 255)
    linea = rel[sel] < 0.45
    col[linea] = TINTA if lineas else rgb * 0.78
    img[..., :3][sel] = col


def _texto(txt, w=420, h=110):
    im = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(im)
    for f in ("arialbd.ttf", "Arial Bold.ttf", "DejaVuSans-Bold.ttf"):
        try:
            font = ImageFont.truetype(f, 92); break
        except OSError:
            font = None
    font = font or ImageFont.load_default()
    bx = d.textbbox((0, 0), txt, font=font)
    d.text(((w - (bx[2] - bx[0])) / 2 - bx[0], (h - (bx[3] - bx[1])) / 2 - bx[1]), txt, fill=255, font=font)
    return np.array(im) > 127


TIPOS = ("tenir", "banda", "v", "solapa", "linea", "botones", "caja", "texto", "rampa")
FORMAS = ("holgura", "manga", "faldon", "cuello")
PIEL = (240, 196, 150)   # tono de piel de B3 en textura (medido 28/11: la rampa del juego lo sombrea)


def _color(v):
    return np.array(PIEL if v == "piel" else v, float)


def _smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


class _Cuerpo:
    """Modelo nativo medido en reposo: zonas, escala (Vegeta = 1) y coordenadas normalizadas por zona."""

    def __init__(self, hd):
        import model_render as mr
        self.hd = hd
        self.m = mr.Model(hd)
        self.P, self.N = self.m.posed()
        self.esc = (self.P[:, 1].max() - self.P[:, 1].min()) / 18.0
        self.z = None
        self.cache = {}

    def texs(self, nombre, texturas=None):
        if texturas is not None:
            if (not isinstance(texturas, list) or not texturas or
                    any(type(t) is not int or not 0 <= t < len(self.m.tex) for t in texturas)):
                raise ValueError("texturas debe listar índices válidos del modelo")
            return texturas
        if self.z is None:
            self.z = zonas(self.m, self.P)
        v = self.z[nombre]
        return v if isinstance(v, list) else [v]

    def zona(self, nombre, texturas=None):
        """[(textura, texeles, v 0..1, x en unidades, frente)] de la zona."""
        out = []
        for t in self.texs(nombre, texturas):
            if t not in self.cache:
                self.cache[t] = texeles(self.m, t, self.P, self.N)
            if self.cache[t] is not None:
                out.append(t)
        if not out:
            return []
        y0 = min(self.cache[t]["P"][:, 1].min() for t in out)
        y1 = max(self.cache[t]["P"][:, 1].max() for t in out)
        return [(t, self.cache[t], (self.cache[t]["P"][:, 1] - y0) / max(y1 - y0, 1e-6),
                 self.cache[t]["P"][:, 0] / self.esc, self.cache[t]["N"][:, 2] > 0) for t in out]

    def vertices(self, nombre, solo_tono=None):
        """indices de vertices de la zona (con solo_tono: solo los de tela de ese tono en su textura original), y su v."""
        tex = np.array([self.m.mats[k]["tex"] for k in self.m.tri_mat])
        ts = self.texs(nombre)
        sel = np.isin(tex, ts)
        vs = np.unique(self.m.tris[sel])
        if solo_tono is not None:
            ok = np.zeros(len(self.P), bool)
            for t in ts:
                o = rgba(self.hd, t)
                hsv = np.array(Image.fromarray(o[..., :3]).convert("HSV")).astype(float)
                tri = self.m.tris[tex == t]
                for k in range(3):
                    uv = self.m.uv[tri[:, k]]
                    H, W = o.shape[:2]
                    i = np.clip((uv[:, 1] % 1.0) * H, 0, H - 1).astype(int)
                    j = np.clip((uv[:, 0] % 1.0) * W, 0, W - 1).astype(int)
                    h = hsv[i, j, 0] / 256 * 360
                    a0, a1 = solo_tono
                    bueno = ((h >= a0) & (h <= a1)) | (hsv[i, j, 2] < 60)
                    ok[tri[bueno, k]] = True
            vs = vs[ok[vs]]
        Y = self.P[:, 1]
        allv = np.unique(self.m.tris[sel])
        y0, y1 = Y[allv].min(), Y[allv].max()
        return vs, (Y - y0) / max(y1 - y0, 1e-6)


def pintar(hd, capas, cuerpo=None):
    """Aplica las capas de pintura ([[traje.capa]]) al modelo nativo `hd`. Coordenadas: `v` = fraccion de la altura de la
    zona (0 abajo, 1 arriba); `x` = unidades del cuerpo (Vegeta mide 18), + = izquierda del personaje (la derecha de quien
    lo mira de frente); `lado` = frente | espalda | ambos. Tipos: TIPOS."""
    cu = cuerpo or _Cuerpo(hd)
    esc, cambios, rampas = cu.esc, {}, {}
    for cp in capas:
        tipo = cp.get("tipo", "tenir")
        if tipo not in TIPOS:
            raise ValueError("capa de tipo desconocido %r (hay %s)" % (tipo, ", ".join(TIPOS)))
        if tipo == "rampa":   # la zona pasa a sombrearse con la rampa de otra (piel -> tela: mangas largas, medias...)
            de = set(cu.texs(cp.get("de", "torso")))
            r = next((mt["shader"] for mt in cu.m.mats if mt["tex"] in de), None)
            if r is not None:
                for t in cu.texs(cp.get("zona", "mangas"), cp.get("texturas")):
                    rampas[t] = r
            continue
        col = _color(cp.get("color", (20, 16, 24)))
        tinta = _color(cp.get("color_borde", (20, 16, 24)))
        g = float(cp.get("grosor", 0.04))
        gv = float(cp.get("grosor_v", 0.012))
        for t, d, v, x, fr in cu.zona(cp.get("zona", "torso"), cp.get("texturas")):
            o = rgba(hd, t)
            img = cambios.setdefault(t, o.copy())
            r, c = d["ij"]
            lado = cp.get("lado", "ambos")
            L = fr if lado == "frente" else (~fr if lado == "espalda" else np.ones_like(fr))
            diag = v - float(cp.get("inclinacion", 0)) * x
            ax = np.abs(x)

            def pinta(msk, rgb=col):
                img[r[msk], c[msk], :3] = rgb
            if tipo in ("tenir", "banda"):
                msk = L.copy()
                if tipo == "banda":
                    msk &= (diag >= cp.get("v0", 0)) & (diag <= cp.get("v1", 1))
                    if "x0" in cp:
                        msk &= (x >= cp["x0"]) & (x <= cp["x1"])
                if "solo_tono" in cp:   # solo la tela de ese tono (grados) o muy oscura, no la piel
                    hsv = np.array(Image.fromarray(o[..., :3]).convert("HSV")).astype(float)
                    h = hsv[..., 0] / 256 * 360
                    a0, a1 = cp["solo_tono"]
                    msk &= (((h >= a0) & (h <= a1)) | (hsv[..., 2] < 60))[r, c]
                sel = np.zeros(o.shape[:2], bool)
                sel[r[msk], c[msk]] = True
                if cp.get("textura_entera"):   # toda la textura (guantes: su geometria en reposo no cubre todos los texeles)
                    sel[:] = True
                _tenir(img, sel, col, o, cp.get("lineas", True))
                if tipo == "banda" and cp.get("borde_abajo"):
                    pinta(L & (np.abs(v - cp.get("v0", 0)) < gv), tinta)
            elif tipo == "v":       # escote en V: de la punta (v) a la boca (ancho en x arriba)
                pv, an = cp.get("punta", 0.45), cp.get("ancho", 1.0)
                w = np.clip((v - pv) / (1 - pv), 0, 1) ** cp.get("curva", 0.8) * an
                pinta(fr & (ax < w))
                if cp.get("borde", True):
                    pinta(fr & (np.abs(ax - w) < g) & (v >= pv), tinta)
            elif tipo == "solapa":  # solapas de cuello junto a una V (mismos punta_v/ancho_v que la V)
                pv, an = cp.get("punta_v", 0.45), cp.get("ancho_v", 1.0)
                w = np.clip((v - pv) / (1 - pv), 0, 1) ** cp.get("curva", 0.8) * an
                pt = cp.get("punta", pv + 0.07)
                k = np.clip((v - pt) / (1 - pt), 0, 1)
                ancho = cp.get("base", 0.15) + cp.get("abre", 0.75) * np.sqrt(k)
                sol = fr & (ax >= w) & (ax < w + ancho) & (v > pt)
                pinta(sol)
                pinta(sol & (np.abs(ax - (w + ancho)) < g + 0.005), tinta)
                pinta(fr & (ax >= w) & (ax < w + 0.2) & (np.abs(v - pt) < gv), tinta)
            elif tipo == "linea":   # eje = "x" (vertical, en x = en) o "v" (horizontal, en v = en), con tramo opcional
                if cp.get("eje", "x") == "x":
                    msk = L & (np.abs(x - cp.get("en", 0)) < g) & (v >= cp.get("v0", 0)) & (v <= cp.get("v1", 1))
                else:
                    msk = L & (np.abs(diag - cp.get("en", 0)) < gv) & (x >= cp.get("x0", -99)) & (x <= cp.get("x1", 99))
                pinta(msk)
            elif tipo == "botones":
                alto_z = (d["P"][:, 1].max() - d["P"][:, 1].min()) / esc
                for k in range(int(cp.get("n", 4))):
                    vb = cp.get("v", 0.35) - k * cp.get("paso", 0.12)
                    pinta(L & ((x - cp.get("x", 0.09)) ** 2 + ((v - vb) * alto_z) ** 2 < cp.get("radio", 0.06) ** 2))
            elif tipo == "caja":    # rectangulo (x en unidades, v en fraccion); borde=true solo el contorno
                x0, x1, v0, v1 = cp["x0"], cp["x1"], cp["v0"], cp["v1"]
                dentro = L & (x > x0) & (x < x1) & (v > v0) & (v < v1)
                if cp.get("borde"):
                    dentro &= (x < x0 + g) | (x > x1 - g) | (v < v0 + gv) | (v > v1 - gv)
                pinta(dentro)
                if "linea_v" in cp:  # tapa del bolsillo
                    pinta(L & (x > x0) & (x < x1) & (np.abs(v - cp["linea_v"]) < gv / 2))
            elif tipo == "texto":   # letras (fuente del sistema) en un rectangulo, con fondo opcional
                x0, x1, v0, v1 = cp["x0"], cp["x1"], cp["v0"], cp["v1"]
                sx = -1 if (lado == "espalda" and cp.get("espejo", True)) else 1   # de espaldas la izquierda queda a la derecha
                horizontal = x * sx
                vertical = v
                if lado in ("izquierda", "derecha"):
                    s = 1 if lado == "izquierda" else -1
                    L = (s * x >= cp.get("desde_x", 0)) & (s * d["N"][:, 0] > 0)
                    horizontal = -s * d["P"][:, 2] / esc
                    if cp.get("altura") == "modelo":
                        vertical = d["P"][:, 1] / esc
                    elif cp.get("altura") == "brazo":
                        # Brazos en cruz al aplicar la pintura; el lado exterior
                        # del brazo bajado corresponde a su cara superior en bind.
                        L = (s * x >= cp.get("desde_x", 0)) & (d["N"][:, 1] > 0.25)
                        vertical = -s * x
                u = (horizontal - x0) / (x1 - x0)
                vv = (v1 - vertical) / (v1 - v0)
                dentro = L & (u >= 0) & (u < 1) & (vv >= 0) & (vv < 1)
                if cp.get("ovalo"):
                    radio = (2*u - 1)**2 + (2*vv - 1)**2
                    pinta(dentro & (radio <= 1), tinta)
                    dentro &= radio <= 0.71
                let = _texto(str(cp["texto"]))
                lh, lw = let.shape
                hit = np.zeros_like(dentro)
                hit[dentro] = let[np.clip((vv[dentro] * lh).astype(int), 0, lh - 1),
                                  np.clip((u[dentro] * lw).astype(int), 0, lw - 1)]
                if "fondo" in cp:
                    pinta(dentro & ~hit, _color(cp["fondo"]))
                pinta(hit)
    return _rampas(escribir(hd, cambios), rampas) if rampas else escribir(hd, cambios)


def _rampas(hd, rampas):
    """{textura: rampa}: cambia la rampa (+0x34 del material de 0x50 B) de todo material con esa textura, en TODOS los AWG
    (las manos alternativas usan la misma textura que el antebrazo)."""
    import struct
    import model_render as mr
    out = bytearray(hd)
    base = mr.Model(hd)
    for a in range(base.avb.n_awg):
        m = base if a == 0 else mr.Model(hd, awg=a)
        a0 = m.avb.awg0
        mt = a0 + struct.unpack_from(">I", hd, a0 + 0x20)[0]
        for k, mat in enumerate(m.mats):
            if mat["tex"] in rampas:
                o = mt + k * 0x50 + 0x34
                assert struct.unpack_from(">I", hd, o)[0] == mat["shader"], "material %d del AWG %d sin rampa en +0x34" % (k, a)
                struct.pack_into(">I", out, o, int(rampas[mat["tex"]]))
    return bytes(out)


def deformar(hd, formas, cuerpo=None):
    """Volumen de prenda ([[traje.forma]]) moviendo vertices del modelo nativo: misma topologia, huesos y pesos (como
    cac/partes_originales.py). Medidas en unidades del cuerpo (Vegeta = 18 de alto). Tipos: FORMAS.
      holgura: zona, cuanto (separa la tela del cuerpo en horizontal), abajo (extra hacia el bajo)
      manga:   zona mangas, solo_tono, cuanto (abre la manga hacia el borde: manga corta ancha)
      faldon:  zona pantalon, desde (v del bajo), cuanto (= holgura en la cintura: cuanto + abajo), extra (vuelo en el bajo)
      cuello:  zona torso, cuanto (levanta las solapas/cuello: vertices de delante cerca del cuello)"""
    import struct
    cu = cuerpo or _Cuerpo(hd)
    m, P, esc = cu.m, cu.P, cu.esc
    W = np.asarray(m.worlds(), float)
    lab = {n.split("_", 1)[-1]: i for i, n in enumerate(m.labels)}
    eje = W[lab["CHEST"], :3, 3] if "CHEST" in lab else P.mean(0)
    Q = P.copy()
    for f in formas:
        tipo = f.get("tipo")
        if tipo not in FORMAS:
            raise ValueError("forma de tipo desconocido %r (hay %s)" % (tipo, ", ".join(FORMAS)))
        k = float(f.get("cuanto", 0.2)) * esc
        vs, v = cu.vertices(f.get("zona", {"manga": "mangas", "faldon": "pantalon"}.get(tipo, "torso")),
                            f.get("solo_tono"))
        if not len(vs):
            continue
        if tipo in ("holgura", "faldon"):
            d = P[vs][:, [0, 2]] - eje[[0, 2]]
            d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-6)
            if tipo == "holgura":
                s = k + float(f.get("abajo", 0.0)) * esc * (1 - v[vs])
            else:
                de = f.get("desde", 0.8)
                t = np.clip((v[vs] - de) / max(1 - de, 1e-6), 0, 1)          # 0 en el bajo, 1 en la cintura
                s = (k + float(f.get("extra", 0.0)) * esc * (1 - t)) * _smooth(de - 0.015, de + 0.02, v[vs])
            Q[vs, 0] += d[:, 0] * s
            Q[vs, 2] += d[:, 1] * s
        elif tipo == "manga":   # brazos en cruz (reposo): el eje del brazo va en x; se abre en (y, z) hacia el borde
            for lado in (1, -1):
                ls = vs[np.sign(P[vs, 0]) == lado]
                if not len(ls):
                    continue
                hombro = W[lab["LARM1" if lado > 0 else "RARM1"], :3, 3] if ("LARM1" in lab and "RARM1" in lab) else eje
                ax0 = np.abs(P[ls, 0]).min()
                ax1 = np.abs(P[ls, 0]).max()
                t = _smooth(ax0, ax1, np.abs(P[ls, 0]))
                d = P[ls][:, [1, 2]] - hombro[[1, 2]]
                d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-6)
                Q[ls, 1] += d[:, 0] * k * t
                Q[ls, 2] += d[:, 1] * k * t
        elif tipo == "cuello":
            fr = cu.N[vs, 2] > 0
            cerca = _smooth(f.get("desde", 0.8), 1.0, v[vs])
            Q[vs] += cu.N[vs] * (k * cerca)[:, None] * np.where(fr, 1.0, f.get("atras", 0.6))[:, None]
            Q[vs, 1] += k * 0.5 * cerca
    cambiado = np.linalg.norm(Q - P, axis=1) > 1e-7
    out = bytearray(hd)
    Wv = W[m.vbone]
    for i in np.flatnonzero(cambiado):
        loc = np.linalg.solve(Wv[i, :3, :3], Q[i] - Wv[i, :3, 3])
        struct.pack_into(">3f", out, m.avb.vb0 + int(i) * 44, *loc)
    return bytes(out)


def traje(hd, capas=(), formas=()):
    """Una forma de un traje: primero el volumen (vertices), luego la pintura (las coordenadas son las de reposo nativas)."""
    cu = _Cuerpo(hd)
    out = pintar(hd, capas, cu) if capas else hd
    return deformar(out, formas, cu) if formas else out


def zonas(m, P):
    """Indices de textura por zona, medidos en la pose de reposo (las formas numeran sus texturas distinto)."""
    tex = np.array([m.mats[k]["tex"] for k in m.tri_mat])
    est = {}
    for t in sorted(set(tex)):
        if t >= len(m.tex):
            continue
        c = P[m.tris[tex == t]].mean(1)
        est[t] = dict(n=len(c), y0=c[:, 1].min(), y1=c[:, 1].max(), ax=np.abs(c[:, 0]).max())
    alto = P[:, 1].max() - P[:, 1].min()
    pie, cint, cuello = P[:, 1].min() + 0.1 * alto, P[:, 1].min() + 0.55 * alto, P[:, 1].min() + 0.8 * alto
    p_chest, p_waist = m.bone("CHEST"), m.bone("WAIST")
    bajo, pecho = cint - 0.05 * alto, cuello
    if p_chest is not None and p_waist is not None:
        w = m.worlds()
        pecho = w[p_chest][1, 3]
        # El pelo largo de SSJ2 infla la altura total: la cintura aparente no debe alcanzar la cara.
        bajo = min(bajo, (pecho + w[p_waist][1, 3]) / 2)
    torso = max((t for t, e in est.items() if bajo < e["y0"] <= pecho and e["y1"] < cuello and e["ax"] < 0.15 * alto),
                key=lambda t: est[t]["n"], default=None)
    if torso is None:
        raise ValueError("no se detectó un torso fiable; indica texturas explícitas para este modelo")
    pantalon = [max((t for t, e in est.items() if e["y0"] < pie + 0.15 * alto and e["y1"] > cint - 0.08 * alto and e["ax"] < 0.15 * alto),
                    key=lambda t: est[t]["n"])]
    botas = [max((t for t, e in est.items() if e["y1"] < pie + 0.05 * alto and e["n"] > 60), key=lambda t: est[t]["n"])]
    brazo = P[:, 0].max()
    guantes = [t for t, e in est.items() if e["ax"] > 0.72 * brazo and e["y0"] > cint]
    mangas = [t for t, e in est.items() if t not in guantes and t != torso and e["y0"] > cint and e["y1"] < cuello]   # solo se repinta su azul
    return dict(torso=torso, pantalon=pantalon, botas=botas, guantes=guantes, mangas=mangas)


def autoprueba():
    t = _texto("AB")
    assert t.shape == (110, 420) and t.any() and not t.all()
    print("AUTOPRUEBA trajes_pintados OK")


if __name__ == "__main__":
    if sys.argv[1:] == ["autoprueba"]:
        autoprueba()
