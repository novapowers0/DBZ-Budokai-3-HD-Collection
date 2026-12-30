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
from PIL import Image, ImageDraw, ImageFilter, ImageFont


def texeles(model, t, P=None, N=None):
    if P is None:
        P, N = model.posed()
    H, W = model.tex[t].shape[:2]
    tex = np.array([model.mats[k]["tex"] for k in model.tri_mat])
    tris = model.tris[tex == t]
    rows, cols, pts, nrs, hue, mat = [], [], [], [], [], []
    for (a, b, c), mk in zip(tris, np.asarray(model.tri_mat)[tex == t]):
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
        hue.append(np.array([model.vbone[a], model.vbone[b], model.vbone[c]])[L.argmax(1)])
        mat.append(np.full(int(ok.sum()), mk))
    if not rows:
        return None
    r, c = np.concatenate(rows), np.concatenate(cols)
    Pp, Nn = np.concatenate(pts), np.concatenate(nrs)
    # un texel compartido por varios triangulos (costuras): se queda el primero
    k = r * W + c
    _, first = np.unique(k, return_index=True)
    return dict(ij=(r[first], c[first]), P=Pp[first], N=Nn[first],
                B=np.concatenate(hue)[first], M=np.concatenate(mat)[first], H=H, W=W)


def dxt3(rgba):
    """DXT3 para pintura de colores vivos. texture_b3.encode_dxt3 toma por extremos el maximo y el minimo de CADA canal: en
    un bloque amarillo+azul salen blanco y negro, que no estan en el dibujo (manchas pardas en los bordes). Aqui se prueban
    ademas los dos texeles mas distintos y un ajuste por minimos cuadrados, y cada bloque se queda con el de menos error."""
    h, w = rgba.shape[:2]
    b = rgba[:, :, :4].reshape(h // 4, 4, w // 4, 4, 4).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 4)
    a = np.minimum(15, (b[:, :, 3].astype(np.int32) + 8) // 16)
    alpha = (a[:, 0::2] | (a[:, 1::2] << 4)).astype(np.uint8)
    x = b[:, :, :3].astype(np.float32)
    n = np.arange(len(x))

    def probar(e0, e1):
        def a565(c):
            c = np.clip(np.rint(c * np.array([31, 63, 31]) / 255), 0, [31, 63, 31]).astype(np.int32)
            return (c[:, 0] << 11) | (c[:, 1] << 5) | c[:, 2]

        def de(v):
            r, g, z = v >> 11, (v >> 5) & 63, v & 31
            return np.stack([(r << 3) | (r >> 2), (g << 2) | (g >> 4), (z << 3) | (z >> 2)], 1).astype(np.float32)
        c0, c1 = a565(e0), a565(e1)
        c0, c1 = np.maximum(c0, c1), np.minimum(c0, c1)
        p0, p1 = de(c0), de(c1)
        pal = np.stack([p0, p1, (2 * p0 + p1) / 3, (p0 + 2 * p1) / 3], 1)
        d = ((x[:, :, None] - pal[:, None]) ** 2).sum(3)
        i = d.argmin(2)
        return np.take_along_axis(d, i[:, :, None], 2)[:, :, 0].sum(1), c0, c1, i

    d = ((x[:, :, None] - x[:, None]) ** 2).sum(3).reshape(len(x), -1).argmax(1)
    mejor = list(probar(x.max(1), x.min(1)))

    def elegir(nuevo):
        g = nuevo[0] < mejor[0]
        for k in range(4):
            mejor[k] = np.where(g.reshape((-1,) + (1,) * (mejor[k].ndim - 1)), nuevo[k], mejor[k])
    elegir(probar(x[n, d // 16], x[n, d % 16]))
    peso = np.array([1, 0, 2 / 3, 1 / 3], np.float32)[mejor[3]]
    aa, bb, ab = (peso ** 2).sum(1), ((1 - peso) ** 2).sum(1), (peso * (1 - peso)).sum(1)
    det = aa * bb - ab ** 2
    ok = np.abs(det) > 1e-3
    det = np.where(ok, det, 1)
    px, qx = (peso[..., None] * x).sum(1), ((1 - peso)[..., None] * x).sum(1)
    e0 = np.where(ok[:, None], (bb[:, None] * px - ab[:, None] * qx) / det[:, None], x.mean(1))
    e1 = np.where(ok[:, None], (aa[:, None] * qx - ab[:, None] * px) / det[:, None], x.mean(1))
    elegir(probar(np.clip(e0, 0, 255), np.clip(e1, 0, 255)))
    _, c0, c1, i = mejor
    ind = (i[:, 0::4] | (i[:, 1::4] << 2) | (i[:, 2::4] << 4) | (i[:, 3::4] << 6)).astype(np.uint8)
    col = np.stack([c0 & 255, c0 >> 8, c1 & 255, c1 >> 8], 1).astype(np.uint8)
    return np.concatenate([alpha, col, ind], 1).tobytes()


def escribir(hd, cambios):
    """cambios = {indice textura: RGBA uint8 HxWx4} -> bin con esas texturas re-codificadas DXT3 (mismo tamano)."""
    import colores
    b = bytearray(hd)
    for i, (o, dl) in enumerate(colores._azt_texturas(bytes(b))):
        if i in cambios:
            data = bytes(b[o:o + 128]) + dxt3(cambios[i])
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


TIPOS = ("tenir", "banda", "v", "solapa", "linea", "botones", "caja", "texto", "rampa", "poligono", "rayas")
RADIOS = {"cuerpo:pierna": (0.5, 0.72), "cuerpo:muslo": (0.72, 1.0), "cuerpo:piernas": (0.5, 1.0),
          "cuerpo:antebrazo": (0.36, 0.46), "cuerpo:brazo": (0.46, 0.55), "cuerpo:brazos": (0.36, 0.55)}   # miembro sin ropa
FORMAS = ("holgura", "manga", "faldon", "cuello", "ajustar")
PIEL = (240, 196, 150)   # tono de piel de B3 en textura (medido 28/11: la rampa del juego lo sombrea)


def _color(v):
    return np.array(PIEL if v == "piel" else v, float)


def _es_piel(c):
    """texeles de piel humana sin sombrear (blanquecina, algo rosada o tostada) en un (n, 3) de textura."""
    mx, mn = c.max(-1), c.min(-1)
    return (mx > 150) & (c[..., 0] >= c[..., 1]) & (c[..., 1] >= c[..., 2] - 4) & (mx - mn > 8) & (mx - mn < 0.55 * mx)


def _smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


# Zonas por HUESOS ("cuerpo:torso"...): valen igual en cualquier modelo y forma, da igual como reparta sus texturas.
# `v` va de 0 (abajo, o la muneca en el brazo) a 1 (arriba, o el hombro). "brazos" y "piernas" son el tramo entero.
CUERPO = ("pelo", "cuello", "torso", "cintura", "brazo", "antebrazo", "mano", "muslo", "pierna", "pie", "brazos", "piernas")


class _Esqueleto:
    def __init__(self, m):
        W = m.worlds()

        def en(*nombres):
            for n in nombres:
                b = m.bone(n)
                if b is not None:
                    return W[b][:3, 3]
            raise ValueError("este modelo no tiene el hueso %s: usa una base humana del juego / "
                             "this model has no %s bone: use a human base from the game" % (nombres[0], nombres[0]))
        self.hombro, self.codo = en("LARM1", "LARMROT")[0], en("LARM2")[0]
        self.muneca = en("L00_LHAND", "LHAND")[0]
        self.cuello, self.pecho, estomago = en("NECK")[1], en("CHEST")[1], en("STMC")[1]
        self.cadera, self.rodilla, self.tobillo = en("LLEG1", "LLEGROT")[1], en("LLEG2")[1], en("LFOOT1")[1]
        self.suelo = min(m.posed()[0][:, 1].min(), self.tobillo - 0.1)
        # el fajin de los trajes de B3 (Goku, Piccolo) cae justo encima del hueso del estomago
        self.cinto = (self.cadera + 1.0 * (estomago - self.cadera), self.cadera + 1.5 * (estomago - self.cadera))

        def rama(*nombres):
            out = set()
            for n in nombres:
                b = m.bone(n)
                if b is not None:
                    out |= m.descendants(b)
            return out
        self.h_cabeza, self.h_brazo = rama("HEAD"), rama("LARMROT", "RARMROT", "LARM1", "RARM1")
        # la costura del hombro cruza triangulos de clavicula y brazo: se corta por posicion, no por hueso
        self.h_hombro = self.h_brazo | {b for b in map(m.bone, ("CHEST", "LCHN", "RCHN")) if b is not None}
        self.corte = self.hombro + 0.15 * (self.codo - self.hombro)
        self.h_cola = {i for i, n in enumerate(m.labels) if "TAIL" in n}
        self.h_pelo = {i for i, n in enumerate(m.labels) if "HAIR" in n.split("_", 1)[-1]}

    def medir(self, zona, P, B):
        """(que puntos son de la zona, su v). P en reposo (brazos en cruz), B = hueso de cada punto."""
        x, y = np.abs(P[:, 0]), P[:, 1]
        cab = np.isin(B, list(self.h_cabeza))
        bra = np.isin(B, list(self.h_hombro)) & (x > self.corte)
        tronco = ~cab & ~bra & ~np.isin(B, list(self.h_cola))
        c0, c1 = self.cinto

        def tramo(sel, q, a, b):
            return sel, np.clip((q - a) / (b - a), 0, 1)
        if zona == "pelo":
            return tramo(np.isin(B, list(self.h_pelo)), y, self.cuello, max(y.max(), self.cuello + 1))
        if zona == "cuello":
            return tramo(tronco & (y > self.cuello - 0.1) & (x < self.hombro * 0.6), y, self.cuello - 0.1, self.cuello + 0.9)
        if zona == "torso":
            return tramo(tronco & (y >= c1) & ~((y > self.cuello - 0.1) & (x < self.hombro * 0.6)), y, c1, self.cuello)
        if zona == "cintura":
            return tramo(tronco & (y >= c0) & (y < c1), y, c0, c1)
        if zona == "brazo":
            return tramo(bra & (x < self.codo), -x, -self.codo, -self.corte)
        if zona == "antebrazo":
            return tramo(bra & (x >= self.codo) & (x < self.muneca), -x, -self.muneca, -self.codo)
        if zona == "brazos":
            return tramo(bra & (x < self.muneca), -x, -self.muneca, -self.corte)
        if zona == "mano":
            return tramo(bra & (x >= self.muneca), -x, -max(x.max(), self.muneca + 0.1), -self.muneca)
        if zona == "muslo":
            return tramo(tronco & (y < c0) & (y >= self.rodilla), y, self.rodilla, c0)
        if zona == "pierna":
            return tramo(tronco & (y < self.rodilla) & (y >= self.tobillo), y, self.tobillo, self.rodilla)
        if zona == "piernas":
            return tramo(tronco & (y < c0) & (y >= self.tobillo), y, self.tobillo, c0)
        if zona == "pie":
            return tramo(tronco & (y < self.tobillo), y, self.suelo, self.tobillo)
        raise ValueError("zona del cuerpo desconocida %r (hay %s) / unknown body zone" % (zona, ", ".join(CUERPO)))


def _relieve(orig, sel):
    """(luz relativa, tinta) del dibujo nativo dentro de `sel`: conserva pliegues y lineas de la tela principal y borra lo
    que era de OTRO color (emblemas, ribetes, camiseta), para que el traje viejo no asome bajo el nuevo."""
    rgb = orig[..., :3].astype(float)
    lum = np.maximum(rgb.max(-1), 1)
    cro = rgb / lum[..., None]
    claro = sel & (lum > 60)
    if claro.sum() < 8:
        return np.ones(sel.shape), np.zeros(sel.shape, bool)
    q = (cro[claro] * 5).round().astype(int) @ [36, 6, 1]
    cd = np.median(cro[claro][q == np.bincount(q).argmax()], 0)
    otro = np.linalg.norm(cro - cd, axis=-1) > 0.30
    dom = claro & ~otro
    ref = np.percentile(lum[dom], 65)
    rel = np.clip(lum / ref, 0.62, 1.06)
    tinta = sel & (lum < min(70, 0.42 * ref))
    # solo lo fino es linea de tinta; las manchas negras anchas del dibujo viejo pasan a sombra de la tela nueva
    g = Image.fromarray((tinta * 255).astype(np.uint8)).filter(ImageFilter.MinFilter(5)).filter(ImageFilter.MaxFilter(7))
    ancha = tinta & (np.array(g) > 127)
    rel[ancha] = 0.72
    tinta &= ~ancha
    aj = claro & otro
    if aj.any():
        rel[aj] = np.clip(lum[aj] / np.median(lum[aj]), 0.8, 1.05)
        g = Image.fromarray((aj * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(7)).filter(ImageFilter.MinFilter(5))
        g = np.array(g) > 127
        rel[g & tinta] = 1
        tinta &= ~g
    return rel, tinta


def _sangrar(img, puesto, cubierto, n=4):
    """La pintura rebosa unos texeles fuera de la malla: en las costuras no asoma el color viejo al filtrar la textura."""
    puesto = puesto.copy()
    for _ in range(n):
        for eje, paso in ((0, 1), (0, -1), (1, 1), (1, -1)):
            v = np.roll(puesto, paso, eje) & ~puesto & ~cubierto
            img[..., :3][v] = np.roll(img[..., :3], paso, eje)[v]
            puesto |= v


def _rampa_de(m, r):
    """fila iluminada de la rampa r (lo que el juego RESTA a la textura a plena luz)."""
    if r >= len(m.tex):
        return np.zeros(3)
    t = np.asarray(m.tex[r], float)[0, :, :3] * 255
    return t[min(48, len(t) - 1)]


def _rampas_tipicas(m):
    """(rampa de tela, rampa de piel) del modelo; None si no tiene. La de piel resta azul; la de tela, gris hasta cero."""
    usos = {}
    for t in m.mats:
        if t["shader"] < len(m.tex) and t["tex"] < len(m.tex):
            usos[t["shader"]] = usos.get(t["shader"], 0) + 1
    tela = piel = None
    for r in sorted(usos, key=usos.get, reverse=True):
        f = np.asarray(m.tex[r], float)[0, :, :3] * 255
        if f[2][2] > f[2][0] + 60:
            piel = r if piel is None else piel
        elif f[2].max() - f[2].min() < 12 and _rampa_de(m, r).max() < 6 and f[2].max() > 30:
            tela = r if tela is None else tela
    return tela, piel


class _Cuerpo:
    """Modelo nativo medido en reposo: zonas, escala (Vegeta = 1) y coordenadas normalizadas por zona."""

    def __init__(self, hd):
        import model_render as mr
        self.hd = hd
        self.m = mr.Model(hd)
        self.P, self.N = self.m.posed()
        self.esc = (self.P[:, 1].max() - self.P[:, 1].min()) / 18.0
        self.z = None
        self.esq = None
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
        if str(nombre).startswith("cuerpo:"):
            return self._zona_cuerpo(nombre[7:], texturas)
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

    def _zona_cuerpo(self, nombre, texturas):
        if self.esq is None:
            self.esq = _Esqueleto(self.m)
        out = []
        for t in texturas if texturas is not None else sorted({k["tex"] for k in self.m.mats if k["tex"] < len(self.m.tex)}):
            if t not in self.cache:
                self.cache[t] = texeles(self.m, t, self.P, self.N)
            d = self.cache[t]
            if d is None:
                continue
            sel, v = self.esq.medir(nombre, d["P"], d["B"])
            if sel.any():
                e = dict(d, ij=(d["ij"][0][sel], d["ij"][1][sel]), P=d["P"][sel], N=d["N"][sel], B=d["B"][sel], M=d["M"][sel])
                out.append((t, e, v[sel], e["P"][:, 0] / self.esc, e["N"][:, 2] > 0))
        return out

    def exactas(self, capas):
        """Texturas con capas `exacto`: {textura: (lo que resta su rampa a plena luz, rampa nueva o None, lo que restaba la vieja)}.
        Si la mayor parte de lo pintado pasa de piel a tela (o al reves), o el color de tela pedido no cabe en la rampa de
        piel (celeste -> verde), la textura entera cambia a la rampa que toca y lo no pintado se compensa."""
        cuenta, pierde = {}, {}
        tela, piel = _rampas_tipicas(self.m)
        luz = {k: _rampa_de(self.m, mt["shader"]) for k, mt in enumerate(self.m.mats)}
        rampas = {}
        for mt in self.m.mats:
            rampas.setdefault(mt["tex"], set()).add(mt["shader"])
        for cp in capas:
            if cp.get("exacto") and cp.get("tipo", "tenir") == "tenir":
                for t, d, *_ in self.zona(cp.get("zona", "torso"), cp.get("texturas")):
                    c = cuenta.setdefault(t, [0, 0])
                    c[cp.get("color") == "piel"] += len(d["B"])
                    if cp.get("color") != "piel" and len(d["B"]) > 0.08 * len(self.cache[t]["B"]):
                        resta = np.max([luz[k] for k in np.unique(d["M"])], 0)
                        pierde[t] = max(pierde.get(t, 0), (_color(cp["color"]) + resta - 255).max())
        out = {}
        for t, (nt, np_) in cuenta.items():
            viejas = np.array([luz[k] for k in range(len(luz))])[self.cache[t]["M"]]
            total, nueva = len(viejas), None
            if tela is None:                       # Kaioken: el juego enrojece toda la figura; no se compensa
                out[t] = (np.zeros(3), None, viejas)
                continue
            r = next(iter(rampas[t]))
            if viejas.max() > 6 and (nt > 0.6 * total or pierde.get(t, 0) > 25 or (len(rampas[t]) > 1 and nt)):
                nueva = tela
            elif viejas.max() <= 6 and piel is not None and np_ > 0.6 * total:
                nueva = piel
            out[t] = (_rampa_de(self.m, r if nueva is None else nueva), nueva, viejas)
        for cp in capas:             # una banda exacta (bota, puno) sobre una textura que nadie mas tiñe
            if cp.get("exacto") and cp.get("tipo") == "banda":
                for t, *_ in self.zona(cp.get("zona", "torso"), cp.get("texturas")):
                    out.setdefault(t, (_rampa_de(self.m, next(iter(rampas[t]))), None,
                                       np.array(list(luz.values()))[self.cache[t]["M"]]))
        return out

    def vista(self, t):
        """color EN PANTALLA a plena luz de cada texel nativo de la textura t (textura menos rampa de su material)."""
        d = self.cache[t]
        luz = np.array([_rampa_de(self.m, k["shader"]) for k in self.m.mats])
        return rgba(self.hd, t)[d["ij"]][:, :3].astype(float) - luz[d["M"]]

    def piel(self):
        """color en pantalla de la piel del personaje (cuello, brazos y manos nativos), o el de Goku. En B3 la textura de la
        piel suele ser blanca y el tono lo pone la rampa."""
        col = []
        for z in ("cuello", "brazos", "mano"):
            for t, d, *_ in self._zona_cuerpo(z, None):
                r, c = d["ij"]
                v = rgba(self.hd, t)[r, c][:, :3] - np.array([_rampa_de(self.m, k["shader"]) for k in self.m.mats])[d["M"]]
                col.append(v[_es_piel(v)])
        col = np.concatenate(col) if col else np.zeros((0, 3))
        return np.median(col, 0) if len(col) > 200 else np.array([225.0, 195.0, 146.0])

    def vertices(self, nombre, solo_tono=None):
        """indices de vertices de la zona (con solo_tono: solo los de tela de ese tono en su textura original), y su v."""
        if str(nombre).startswith("cuerpo:"):
            if self.esq is None:
                self.esq = _Esqueleto(self.m)
            sel, v = self.esq.medir(nombre[7:], self.P, self.m.vbone)
            return np.intersect1d(np.flatnonzero(sel), np.unique(self.m.tris)), v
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
    exactas = cu.exactas(capas) if any(c.get("exacto") for c in capas) else {}
    rampas.update({t: r for t, (_, r, _v) in exactas.items() if r is not None})
    puestos, relieves, piel = {}, {}, None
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

            if lado == "izquierda" and tipo != "texto":
                L = x > 0
            elif lado == "derecha" and tipo != "texto":
                L = x < 0

            def pinta(msk, rgb=col):
                if t in exactas and rgb is not tinta:   # lo que la rampa resta a plena luz se suma antes: en pantalla sale `rgb`
                    rgb = np.clip(np.asarray(rgb, float) + exactas[t][0], 0, 255)
                img[r[msk], c[msk], :3] = rgb
                puestos.setdefault(t, np.zeros(o.shape[:2], bool))[r[msk], c[msk]] = True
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
                if cp.get("exacto"):
                    a_piel = cp.get("color") == "piel"
                    if a_piel:
                        neutra = _rampas_tipicas(cu.m)[0] is not None      # False: Kaioken, donde la piel es textura blanca
                        if piel is None:
                            piel = cu.piel() if neutra else np.full(3, 255.0)
                        v0 = cu.vista(t) if neutra else o[cu.cache[t]["ij"]][:, :3].astype(float)
                        ya = np.zeros(o.shape[:2], bool)
                        ya[cu.cache[t]["ij"]] = _es_piel(v0) if neutra else v0.min(-1) > 225
                        sel &= ~ya                                          # la piel nativa se queda como esta
                    if t not in relieves:
                        todo = np.zeros(o.shape[:2], bool)
                        todo[cu.cache[t]["ij"]] = True
                        relieves[t] = _relieve(o, todo)
                    rel, tin = relieves[t]
                    base = (piel if a_piel else col) + exactas[t][0]
                    img[..., :3][sel] = np.clip(base[None] * (rel[sel][:, None] if cp.get("lineas", True) else 1), 0, 255)
                    if cp.get("lineas", True) and not a_piel:
                        img[..., :3][sel & tin] = TINTA
                    puestos.setdefault(t, np.zeros(o.shape[:2], bool))[sel] = True
                    if tipo == "banda" and cp.get("borde_abajo"):
                        pinta(L & (np.abs(v - cp.get("v0", 0)) < gv), tinta)
                    continue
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
            elif tipo == "poligono":   # figura cerrada con esquinas [[x, v], ...]: solapas, picos, tirantes, cortes en diagonal
                pts = np.asarray(cp["puntos"], float)
                if pts.ndim != 2 or pts.shape[1] != 2 or len(pts) < 3:
                    raise ValueError("poligono: puntos necesita al menos tres esquinas [x, v]")
                L = L if lado != "ambos" else np.ones_like(fr)
                alto_z = max(np.ptp(d["P"][:, 1]) / esc, 1e-6)
                dentro, borde = np.zeros_like(L), np.zeros_like(L)
                for (xa, va), (xb, vb) in zip(pts, np.roll(pts, -1, 0)):
                    if va != vb:
                        dentro ^= ((v < va) != (v < vb)) & (x < (xb - xa) * (v - va) / (vb - va) + xa)
                    ex, ev = xb - xa, (vb - va) * alto_z
                    s = np.clip(((x - xa) * ex + (v - va) * alto_z * ev) / max(ex * ex + ev * ev, 1e-9), 0, 1)
                    borde |= np.hypot(x - xa - s * ex, (v - va) * alto_z - s * ev) < g
                pinta(L & dentro)
                if cp.get("borde", True):
                    pinta(L & borde, tinta)
            elif tipo == "rayas":   # rayas onduladas en horizontal (tigre): paso y grosor en fraccion de la zona
                paso = float(cp.get("paso", 0.2))
                fase = v + 0.28 * paso * np.sin(3.1 * x + 1.7) + 0.16 * paso * np.sin(7.3 * x)
                k = np.floor(fase / paso)
                hueco = np.abs(np.sin(1.9 * x + 2.4 * k)) > float(cp.get("corte", 0.25))   # se cortan, como en la piel de tigre
                pinta(L & hueco & (v >= cp.get("v0", 0)) & (v <= cp.get("v1", 1)) &
                      (fase / paso - k < float(cp.get("grosor_raya", 0.38))))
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
    for t in exactas:
        if t in puestos:
            cub = np.zeros(puestos[t].shape, bool)
            cub[cu.cache[t]["ij"]] = True
            if exactas[t][1] is not None:      # lo que no se pinta se ve igual con la rampa nueva
                ij = cu.cache[t]["ij"]
                resto = ~puestos[t][ij]
                q = (ij[0][resto], ij[1][resto])
                cambios[t][q[0], q[1], :3] = np.clip(cambios[t][q[0], q[1], :3] + (exactas[t][0] - exactas[t][2][resto]), 0, 255)
            _sangrar(cambios[t], puestos[t], cub)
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
      cuello:  zona torso, cuanto (levanta las solapas/cuello: vertices de delante cerca del cuello)
      ajustar: zona cuerpo:pierna|muslo|piernas|brazo|antebrazo|brazos, radio = [abajo, arriba] (ciñe al miembro lo que
               sobresale: pierna al aire o malla sobre una base de pantalon ancho)"""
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
        if tipo == "ajustar":
            if f.get("zona") not in RADIOS:
                raise ValueError("ajustar: zona debe ser una de %s" % ", ".join(RADIOS))
            abajo, arriba = f.get("radio", RADIOS[f["zona"]])
            pierna = f["zona"] in ("cuerpo:pierna", "cuerpo:muslo", "cuerpo:piernas")
            largo, (a, b) = (1, (0, 2)) if pierna else (0, (1, 2))      # eje del miembro y los dos ejes de su seccion
            for lado in "LR":
                h = [lab[n] for n in ((lado + "LEG1", lado + "LEG2", lado + "FOOT1") if pierna
                                      else (lado + "ARM1", lado + "ARM2", lado + "_" + lado + "HAND")) if n in lab]
                if len(h) < 2:
                    continue
                J = W[h][:, :3, 3]
                J = J[np.argsort(J[:, largo])]
                ls = vs[(P[vs, 0] > 0) == (J[:, 0].mean() > 0)]
                c = np.stack([np.interp(P[ls, largo], J[:, largo], J[:, e]) for e in (a, b)], 1)
                d = P[ls][:, [a, b]] - c
                n = np.maximum(np.linalg.norm(d, axis=1), 1e-6)
                r = np.minimum(1, (abajo + (arriba - abajo) * v[ls]) * esc / n)
                Q[np.ix_(ls, [a, b])] = c + d * r[:, None]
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
    # borde amarillo/azul: el codificador propio no inventa colores (texture_b3 saca blanco y negro)
    from texture_b3 import encode_dxt3
    im = np.zeros((8, 8, 4), np.uint8)
    im[...] = (20, 60, 200, 255)
    im[:, 2:4] = im[:, 6:] = (240, 210, 30, 255)

    def error(datos):
        q = np.frombuffer(datos, np.uint8).reshape(-1, 16)
        c = q[:, 8:12].copy().view("<u2").astype(int)
        p = np.stack([(c >> 11) * 255 / 31, ((c >> 5) & 63) * 255 / 63, (c & 31) * 255 / 31], -1)
        pal = np.concatenate([p, (2 * p[:, :1] + p[:, 1:]) / 3, (p[:, :1] + 2 * p[:, 1:]) / 3], 1)
        i = np.stack([(q[:, 12 + y] >> (2 * x)) & 3 for y in range(4) for x in range(4)], 1)
        b = im[..., :3].reshape(2, 4, 2, 4, 3).transpose(0, 2, 1, 3, 4).reshape(4, 16, 3)
        return np.abs(pal[np.arange(4)[:, None], i] - b).mean()
    assert error(dxt3(im)) < 5 < error(encode_dxt3(im)), (error(dxt3(im)), error(encode_dxt3(im)))
    print("AUTOPRUEBA trajes_pintados OK")


if __name__ == "__main__":
    if sys.argv[1:] == ["autoprueba"]:
        autoprueba()
