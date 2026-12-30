#!/usr/bin/env python3
"""CACPIEZAS (28/11): piezas PROPIAS para los cuerpos de raza del creador (Namekiano 11, raza de Freezer 27/38, Majin 34/35/36).

Cada pieza es una malla nuestra (tools/cac_piezas/modelar.py en Blender) guardada en piezas_raza/<clave>.json:
posiciones en el bind del cuerpo de referencia, hueso por vertice (copiado de la superficie nativa mas cercana) y
una REGION por vertice (piel, tela, clara, faja, placa, gema...). Aqui no viaja arte del juego: en el PC del jugador
  1. la pieza se lleva del esqueleto de referencia al del modelo (base o forma) hueso a hueso, con la escala del hueso
     ancla, y se separa de la superficie lo mismo que en la referencia;
  2. cada region va a un draw nativo del MISMO modelo con ese papel (piel, tela, placas...): toma su material, rampa
     toon, borde y matcap, y su UV apunta a un parche liso de esa textura. Los controles de color del creador la
     tinen junto al resto del traje;
  3. lo que la pieza tapa se quita (antenas bajo el turbante, cuernos bajo la cresta...): las capas sustituyen.
Seleccion: ficha orig1..orig4 = BASES[raza] + a + 16*b (dos zonas por entero, 0 = Base). Ver ZONAS.
Prueba rapida: python piezas_raza.py --prueba (asserts sobre la decodificacion).
"""
from __future__ import annotations

import json
from functools import lru_cache
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent / "piezas_raza"
BASE_ID = 3300
# rango propio por raza: una ficha que cambia de cuerpo no reinterpreta las piezas de otra raza
BASES = {"namek": 3300, "freezer": 3600, "majin": 3700}   # orig <= 3999 (cac.cpp) y 3800+ es Arcosiano: Majin b <= 5
CUERPOS = {11: "namek", 27: "freezer", 38: "freezer", 34: "majin", 35: "majin", 36: "majin"}
# zona -> (entero orig, mitad). El orden fija el guardado: no reordenar.
ZONAS = {
    "namek": ("cabeza", "tocado", "cuello", "espalda", "torso", "brazos", "cintura", "-"),
    "freezer": ("cresta", "cuernos", "pecho", "hombros", "brazos", "cola", "paleta", "-"),
    "majin": ("cabeza", "cara", "cuello", "espalda", "cintura", "piernas", "pies", "-"),
}


def decodificar(ficha):
    """{zona: indice 1..15} de las piezas elegidas (0 = Base, se omite)."""
    raza = CUERPOS.get(int(ficha.get("cuerpo", -1)))
    if raza is None:
        return raza, {}
    out = {}
    for k in range(4):
        v = int(ficha.get("orig%d" % (k + 1), -1)) - BASES[raza]
        if not 0 <= v < 256:
            continue
        a, b = v % 16, v // 16
        for mitad, idx in ((0, a), (1, b)):
            zona = ZONAS[raza][2 * k + mitad]
            if idx and zona != "-":
                out[zona] = idx
    return raza, out


def codificar(raza, zonas):
    """{zona: indice} -> {"orig1".."orig4": valor} (-1 = sin pieza en ese entero)."""
    orden = ZONAS[raza]
    out = {}
    for k in range(4):
        a, b = zonas.get(orden[2 * k], 0), zonas.get(orden[2 * k + 1], 0)
        out["orig%d" % (k + 1)] = BASES[raza] + a + 16 * b if a or b else -1
    return out


@lru_cache(maxsize=None)
def catalogo():
    """[(raza, zona, indice, clave, nombre_es, nombre_en)] de las piezas presentes."""
    filas = []
    for f in sorted(ROOT.glob("*.json")):
        d = json.loads(f.read_text(encoding="utf-8"))
        filas.append((d["raza"], d["zona"], int(d["indice"]), d["clave"], d["nombre_es"], d["nombre_en"]))
    return filas


def seleccion(ficha):
    raza, zonas = decodificar(ficha)
    if not zonas:
        return []
    # Majin: cada pieza existe dos veces (cuerpo grande 34 / delgado 35-36) con la misma zona e indice
    cuerpo = int(ficha["cuerpo"])
    por = {(r, z, i): c for r, z, i, c, _e, _n in catalogo() if cuerpo in cargar(c).get("cuerpos", (cuerpo,))}
    return [por[(raza, z, i)] for z, i in zonas.items() if (raza, z, i) in por]


@lru_cache(maxsize=None)
def cargar(clave):
    d = json.loads((ROOT / (clave + ".json")).read_text(encoding="utf-8"))
    if "nativa" in d:   # receta sobre una parte nativa (sin malla): se monta en aplicar_nativas
        return d
    for k in ("P", "N"):
        d[k] = np.asarray(d[k], float).reshape(-1, 3)
    d["tris"] = np.asarray(d["tris"], int).reshape(-1, 3)
    d["holgura"] = np.asarray(d.get("holgura", np.zeros(len(d["P"]))), float)
    d["ref_mundo"] = {k: np.asarray(v, float) for k, v in d["ref_mundo"].items()}
    return d


# ---------------------------------------------------------------- ajuste al modelo
def _corto(label):
    return label.lstrip("X").split("_", 1)[-1]


def _indices(model):
    return {_corto(lab): i for i, lab in enumerate(model.labels)}


def _medida(model, P, idx, nombre, cache):
    """Tamano del hueso por el ESQUELETO (distancia a su padre; si es nula, sube): no le afecta la ropa de cada traje."""
    if nombre in cache:
        return cache[nombre]
    W = np.asarray(model.worlds())
    i = idx.get(nombre)
    d = None
    while i is not None and i >= 0:
        p = model.parent[i]
        if p == i or p < 0:
            break
        d = float(np.linalg.norm(W[i][:3, 3] - W[p][:3, 3]))
        if d > .05:
            break
        i = p
    cache[nombre] = d
    return d


def ajustar(pieza, model):
    """P/N/bones de la pieza en el bind de `model`. Huesos ausentes: sube por la cadena declarada (HAIR3->HEAD)."""
    idx = _indices(model)
    P0, _ = model.posed()
    W = np.asarray(model.worlds())
    cache = {}
    ancla = pieza["ancla"]
    mt = _medida(model, P0, idx, ancla, cache)
    # ponytail: escala acotada; la cabeza alargada de la forma III mide el doble de cuello a craneo y la pieza se
    # disparaba. Si un cuerpo nuevo necesita mas, medir por el craneo en vez de por el hueso.
    s = float(np.clip(mt / pieza["ref_medida"], .75, 1.3)) if mt else 1.0
    huesos = pieza["hueso"]
    P = np.zeros_like(pieza["P"])
    N = np.zeros_like(pieza["N"])
    B = np.zeros(len(P), int)
    for nombre in sorted(set(huesos)):
        sel = np.array([h == nombre for h in huesos])
        destino = nombre
        while destino not in idx:
            destino = pieza.get("respaldo", {}).get(destino)
            if destino is None:
                raise ValueError("%s: el modelo no tiene el hueso %s" % (pieza["clave"], nombre))
        R = pieza["ref_mundo"][nombre]
        inv = np.linalg.inv(R)
        loc = pieza["P"][sel] @ inv[:3, :3].T + inv[:3, 3]
        nl = pieza["N"][sel] @ inv[:3, :3].T
        if destino != nombre:   # al hueso de respaldo: misma posicion relativa al ancla de referencia
            Rd = pieza["ref_mundo"][destino]
            loc = (pieza["P"][sel] - Rd[:3, 3]) @ Rd[:3, :3]
            nl = pieza["N"][sel] @ Rd[:3, :3]
        Wt = W[idx[destino]]
        P[sel] = (loc * s) @ Wt[:3, :3].T + Wt[:3, 3]
        N[sel] = nl @ Wt[:3, :3].T
        B[sel] = idx[destino]
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    P = _separar(P, pieza["holgura"] * s, model, P0, pieza["tris"])
    return P, N, B, s


def _separar(P, holgura, model, P0, tris):
    """Ningun vertice ceñido queda dentro del cuerpo: si se acerca a la superficie nativa mas que la mitad de su holgura
    de referencia, se empuja por la normal; el empuje se suaviza por la malla de la pieza (sin abollar las placas)."""
    from scipy.spatial import cKDTree
    _, N0 = model.posed()
    usados = np.unique(model.tris.reshape(-1))
    arbol = cKDTree(P0[usados])
    d, j = arbol.query(P)
    q, n = P0[usados][j], N0[usados][j]
    dist = np.einsum("ij,ij->i", P - q, n)
    falta = np.where((holgura < .6) & (d < 1.5), np.maximum(.5 * holgura - dist, 0), 0)
    if not falta.any():
        return P
    vec = [set() for _ in range(len(P))]
    for t in tris:
        for x in t:
            vec[x].update(int(y) for y in t)
    vec = [list(v) for v in vec]
    for _ in range(4):
        falta = np.array([max(falta[v].mean(), falta[i]) if v else falta[i] for i, v in enumerate(vec)])
        n = np.array([n[v].mean(0) if v else n[i] for i, v in enumerate(vec)])
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    return P + n * falta[:, None]


# ---------------------------------------------------------------- papeles de los draws nativos
def _draws_info(model):
    from injertar_pelo import triangulos_por_draw
    td = triangulos_por_draw(model)
    dib = np.asarray([di for di, _ in td])
    tris = np.asarray(model.tris, int)
    out = []
    for di, d in enumerate(model.table.draws):
        sel = dib == di
        mat = model.mats[d["material"]]
        if not sel.any() or d["prim"] != 5 or d["group_bone"] or mat["tex"] >= len(model.tex):
            continue
        uv = model.uv[tris[sel]].reshape(-1, 2)
        T = model.tex[mat["tex"]]
        h, w = T.shape[:2]
        px = T[np.clip((uv[:, 1] % 1 * h).astype(int), 0, h - 1), np.clip((uv[:, 0] % 1 * w).astype(int), 0, w - 1)]
        rampa = model.tex[mat["shader"]] if mat["shader"] < len(model.tex) else None
        luz = rampa[..., :3].reshape(-1, 3).max(0) if rampa is not None else np.ones(3)
        huesos = {}
        for b in model.vbone[tris[sel]].reshape(-1):
            k = _corto(model.labels[b])
            huesos[k] = huesos.get(k, 0) + 1
        out.append(dict(draw=di, tex=int(mat["tex"]), env=bool(mat["env"]), n=int(sel.sum()),
                        color=np.median(px[:, :3], 0) * luz, huesos=huesos))
    return out, dib


def _puntua(info, region, raza):
    """Menor = mejor anfitrion para la region. None = no sirve."""
    c = info["color"]
    h = info["huesos"]
    tot = sum(h.values())
    frac = lambda *ks: sum(h.get(k, 0) for k in ks) / max(tot, 1)  # noqa: E731
    lum, sat = float(c.max()), float(c.max() - c.min())
    verde = c[1] > c[0] * 1.08 and c[1] > c[2] * 1.08
    cabeza = frac("HEAD", "M_JAW")
    if raza == "majin":
        return _puntua_majin(info, region, c, frac, lum, sat)
    if region == "gema":
        return None if not info["env"] else -frac("CHEST", "LCHN", "RCHN", "HEAD") - (sat > .15)
    if region == "placa":
        if raza == "freezer":
            # cascaron: material con reflejo de la cupula (IV/100%) o la concha blanca de la cabeza (I-III)
            return -(cabeza * 2 + info["env"] * 1.5) + (sat < .1 and not info["env"]) * .2 - info["n"] / 2000
        return _puntua(info, "clara", raza)
    if region == "hueso":       # cuernos/puas oseas: la concha clara de la cabeza (sin reflejo)
        return None if info["env"] or lum < .6 else -(cabeza * 2 + lum - sat)
    if region == "piel":
        if raza == "namek":
            return None if not verde or lum < .25 else -frac("HEAD", "RARM2", "LARM2", "LZARM7") - info["n"] / 4000
        return None if info["env"] else -(frac("RARM2", "LARM2", "RARM1", "LARM1", "LLEG2", "RLEG2") * 2 + lum)
    if info["env"] or (raza == "namek" and verde) or cabeza > .5:
        return None
    if region == "tela":        # tela principal del traje: la mayor no verde del torso/piernas
        return -frac("CHEST", "LCHN", "RCHN", "STMC", "LLEG2", "RLEG2") - info["n"] / 1500
    if region == "clara":       # tela clara (capa, bufanda, pantalon blanco); si no hay, la principal
        return None if lum < .6 or sat > .3 else -(lum - sat) * 2 - info["n"] / 3000
    if region == "faja":        # fajin: tela de la cintura
        return -frac("STMC", "WAIST") * 2 - sat
    if region == "oscuro":
        return lum
    return None


def _puntua_majin(info, region, c, frac, lum, sat):
    """Buu: la piel es textura blanca (tinte por rampa) y el pantalon suele ser blanco tambien: se separan por huesos."""
    pierna = frac("LLEGROT", "RLEGROT", "LLEG1", "RLEG1", "LLEG2", "RLEG2", "WAIST")
    torso = frac("CHEST", "LCHN", "RCHN", "STMC", "HEAD", "NECK", "LARM1", "RARM1", "LARM2", "RARM2", "LARMROT", "RARMROT")
    if info["env"] or frac("M_JAW", "L00_FACE") > .3:
        return None
    if region == "piel":
        return None if torso < .6 or lum < .9 or sat > .08 else -info["n"]
    if region in ("tela", "clara"):     # el bombacho
        return None if pierna < .5 or lum < .3 else -pierna - info["n"] / 2000
    if region == "capa":                # capa/cuello nativo de color de Buu gordo; si no hay, el pantalon
        return None if frac("CHEST", "LCHN", "RCHN") < .6 or sat < .2 else -info["n"]
    if region in ("faja", "oscuro"):    # cinturon/chaleco negro
        return None if lum > .35 or frac("LHANDROT", "RHANDROT", "L00_LHAND", "L00_RHAND") > .3 else             -frac("STMC", "WAIST", "CHEST", "LCHN", "RCHN") - info["n"] / 2000
    if region in ("placa", "gema"):     # el dorado de la M y de botas/guantes
        # dorado de botas antes que el de la M: la M comparte textura con el negro y su material lo apaga
        return None if sat < .35 or lum < .5 or c[2] > c[0] * .6 else -info["n"] - 1000 * frac("LFOOT1", "RFOOT1")
    return None


def anfitriones(model, regiones, raza):
    info, dib = _draws_info(model)
    out = {}
    for r in regiones:
        cand = [(p, i["draw"]) for i in info if (p := _puntua(i, r, raza)) is not None]
        for alt in {"clara": ("tela",), "faja": ("tela",), "oscuro": ("tela",), "gema": ("placa", "clara", "tela"), "placa": ("tela",),
                    "capa": ("faja", "tela")}.get(r, ()):   # capa: Majin delgado sin capa nativa -> negro
            if not cand:
                cand = [(p, i["draw"]) for i in info if (p := _puntua(i, alt, raza)) is not None]
        if not cand:
            raise ValueError("el modelo no tiene un material para la region %s" % r)
        out[r] = min(cand)[1]
    return out, {i["draw"]: i for i in info}, dib


def _parche(tex, uv_usadas, muestras=False):
    """UV de un texel liso del color DOMINANTE que el draw usa (no la tinta ni un brillo suelto).
    muestras: el color dominante sale de los texeles que tocan sus UV, no de la caja (Majin: el negro de las botas
    de Kid Buu comparte caja con el dorado y el filtro de oscuros lo descartaba)."""
    h, w = tex.shape[:2]
    rgb = tex[..., :3]
    cost = np.zeros((h, w))
    for ax in (0, 1):
        for d in (1, -1):
            cost += np.linalg.norm(rgb - np.roll(rgb, d, axis=ax), axis=2)
    xs = np.clip((uv_usadas[:, 0] % 1 * w).astype(int), 0, w - 1)
    ys = np.clip((uv_usadas[:, 1] % 1 * h).astype(int), 0, h - 1)
    # todos los texeles dentro de la caja de UV del draw, por cubos de color (sin tinta: alfa alto = banda de tinta)
    # sin el borde de la textura: el filtrado bilineal leeria el texel de al lado (o se saldria)
    x0, x1 = max(xs.min(), 1), min(xs.max() + 1, w - 1)
    y0, y1 = max(ys.min(), 1), min(ys.max() + 1, h - 1)
    if x1 <= x0 or y1 <= y0:
        x0, x1, y0, y1 = 1, w - 1, 1, h - 1
    sub = rgb[y0:y1, x0:x1].reshape(-1, 3)
    ok = (tex[y0:y1, x0:x1, 3].reshape(-1) < .8) & (sub.max(1) > .12)
    if not ok.any():
        ok[:] = True
    q = np.floor(sub * 8).astype(int)
    cubo = q[:, 0] * 64 + q[:, 1] * 8 + q[:, 2]
    dom = np.bincount(cubo[ok]).argmax()
    if muestras:
        qs = np.floor(rgb[ys, xs] * 8).astype(int)
        cs = (qs[:, 0] * 64 + qs[:, 1] * 8 + qs[:, 2])[tex[ys, xs, 3] < .8]
        if len(cs):
            dom = np.bincount(cs).argmax()
            ok = tex[y0:y1, x0:x1, 3].reshape(-1) < .8
    cand = np.flatnonzero(ok & (cubo == dom))
    cy, cx = np.unravel_index(cand, (y1 - y0, x1 - x0))
    k = np.argmin(cost[y0:y1, x0:x1].reshape(-1)[cand])
    return (x0 + cx[k] + .5) / w, (y0 + cy[k] + .5) / h


# ---------------------------------------------------------------- injerto
def _quitar(model, piezas, dib, host_de=None):
    """Triangulos nativos que las piezas tapan: por hueso (antenas, turbante...), por volumen en el marco del hueso o
    por papel (el draw nativo de esa region entero: el pantalon bajo el bombacho; su tinta asomaba por la pieza)."""
    tris = np.asarray(model.tris, int)
    idx = _indices(model)
    P0, _ = model.posed()
    W = np.asarray(model.worlds())
    quitar = np.zeros(len(tris), bool)
    for pz in piezas:
        q = pz.get("quita", {})
        for r in q.get("regiones", ()):
            if host_de and r in host_de:
                quitar |= dib == host_de[r]
        ids = [i for k, i in idx.items() if any(k == x or k.startswith(x) for x in q.get("huesos", ()))]
        if ids:
            quitar |= np.any(np.isin(model.vbone[tris], ids), axis=1)
        for vol in q.get("volumenes", ()):   # {hueso, centro, radio} en el marco del hueso, escalado por la pieza
            if vol["hueso"] not in idx:
                continue
            Wb = W[idx[vol["hueso"]]]
            c = np.asarray(vol["centro"]) * pz["_s"] @ Wb[:3, :3].T + Wb[:3, 3]
            cen = P0[tris].mean(1)
            dentro = np.linalg.norm((cen - c) / (np.asarray(vol["radio"]) * pz["_s"]), axis=1) < 1
            solo = vol.get("solo_hueso", True)
            if solo:
                dentro &= np.all(model.vbone[tris] == idx[vol["hueso"]], axis=1)
            quitar |= dentro
    return quitar


# ---------------------------------------------------------------- recetas sobre partes NATIVAS (29/11)
def _sel_receta(donor, rec):
    """Triangulos del donante que forman la parte: por hueso (prefijos de sufijo), draw y cajas en el marco de un hueso."""
    tris = np.asarray(donor.tris, int)
    corto = np.array([_corto(x) for x in donor.labels])
    vb = corto[donor.vbone[tris]]
    sel = np.ones(len(tris), bool)

    def coincide(lista):
        return np.vectorize(lambda h: any(h == x or h.startswith(x) for x in lista))(vb)
    if rec.get("huesos"):
        ok = coincide(rec["huesos"])
        sel &= ok.all(1) if rec.get("todos", True) else ok.any(1)
    if rec.get("excluir_huesos"):
        sel &= ~coincide(rec["excluir_huesos"]).any(1)
    if rec.get("draws") is not None:
        from injertar_pelo import triangulos_por_draw
        dib = np.asarray([di for di, _ in triangulos_por_draw(donor)])
        sel &= np.isin(dib, rec["draws"])
    if rec.get("color") is not None:   # {"rgb": [r,g,b], "tol": .25}: color de la textura en el centro del triangulo
        uv = donor.uv[tris].mean(1)
        col = np.zeros((len(tris), 3))
        for k in np.flatnonzero(sel):
            T = donor.tex[donor.mats[int(donor.tri_mat[k])]["tex"]] if donor.mats[int(donor.tri_mat[k])]["tex"] < len(donor.tex) else None
            if T is not None:
                h, w = T.shape[:2]
                col[k] = T[int(uv[k, 1] % 1 * h) % h, int(uv[k, 0] % 1 * w) % w, :3]
        sel &= np.linalg.norm(col - np.asarray(rec["color"]["rgb"]), axis=1) < rec["color"].get("tol", .25)
    if rec.get("cajas"):
        W = np.asarray(donor.worlds())
        P, _ = donor.posed()
        for caja in rec["cajas"]:   # {"hueso", "min", "max", "fuera"} en el marco local del hueso del donante
            inv = np.linalg.inv(W[donor.bone(caja["hueso"])])
            c = P[tris].mean(1) @ inv[:3, :3].T + inv[:3, 3]
            dentro = np.all((c >= caja["min"]) & (c <= caja["max"]), axis=1)
            sel &= ~dentro if caja.get("fuera") else dentro
    return np.flatnonzero(sel)


_EJES = {"x": 0, "y": 1, "z": 2}


def _rot(g):
    """Matriz de giro de grados (x, y, z) aplicados en ese orden."""
    rx, ry, rz = np.radians(np.asarray(g, float))
    cx, sx, cy, sy, cz, sz = np.cos(rx), np.sin(rx), np.cos(ry), np.sin(ry), np.cos(rz), np.sin(rz)
    X = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]])
    Y = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    Z = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]])
    return Z @ Y @ X


def _deformar(L, N, cp):
    """Una COPIA de la parte nativa remodelada en el marco del hueso ancla: estrechar, curvar, escalar, girar, mover.
    L, N: (n,3) locales. Devuelve (L, N). Todo es parametrico: la malla sigue siendo la del juego del jugador."""
    L, N = L.copy(), N.copy()
    piv = np.asarray(cp.get("pivote", (0, 0, 0)), float)
    L -= piv
    if "estrecha" in cp:   # {"eje": "y", "desde": 0, "k": -.3}: el corte se encoge (k<0) a lo largo del eje
        e = _EJES[cp["estrecha"]["eje"]]
        f = 1 + cp["estrecha"]["k"] * np.maximum(L[:, e] - cp["estrecha"].get("desde", 0), 0)
        for a in range(3):
            if a != e:
                L[:, a] *= np.maximum(f, .05)
    if "curva" in cp:      # {"eje": "y", "hacia": "z", "k": .3}: dobla el eje hacia otro (radianes por unidad)
        e, h = _EJES[cp["curva"]["eje"]], _EJES[cp["curva"]["hacia"]]
        ang = cp["curva"]["k"] * np.maximum(L[:, e] - cp["curva"].get("desde", 0), 0)
        c, s_ = np.cos(ang), np.sin(ang)
        le, lh = L[:, e].copy(), L[:, h].copy()
        L[:, e], L[:, h] = le * c - lh * s_, le * s_ + lh * c
        ne, nh = N[:, e].copy(), N[:, h].copy()
        N[:, e], N[:, h] = ne * c - nh * s_, ne * s_ + nh * c
    esc = np.asarray(cp.get("escala", (1, 1, 1)), float)
    L *= esc
    N /= np.maximum(np.abs(esc), 1e-3)
    if cp.get("espejo"):
        L[:, 0] *= -1
        N[:, 0] *= -1
    R = _rot(cp.get("giro", (0, 0, 0)))
    L = L @ R.T + piv + np.asarray(cp.get("desplaza", (0, 0, 0)), float)
    N = N @ R.T
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    return L, N


def _ajustar_anclajes(clave, host, wh, idx, P, H):
    """Ajuste en reposo. No usar la longitud del pecho para medir muñecas o clavículas."""
    def centro(nombre):
        return wh[idx[nombre], :3, 3]

    if clave == 'n_capa':
        # El borde del cuello debe quedar entre NECK y HEAD incluso en la talla grande.
        cuello = centro('NECK')[1]
        altura = P[:, 1] - cuello
        P[:, 1] -= .52 * np.maximum(altura, 0.)
    elif clave.endswith('_brazaletes_broly'):
        from skin_slots import SkinSlots
        paleta = SkinSlots(host.avb).slot_of
        p = host.posed()[0]
        vs = np.unique(host.tris)
        for lado in 'LR':
            brazo = lado + 'ARM2'
            if brazo not in idx or lado + 'HANDROT' not in idx:
                continue
            sel = H == idx[brazo]
            if not sel.any():
                continue
            origen = centro(brazo)
            eje = centro(lado + 'HANDROT') - origen
            largo = np.linalg.norm(eje)
            eje /= max(largo, 1.e-6)
            local = P[sel] - origen
            x = local @ eje
            # Recentrar el aro en la línea codo-muñeca y ceñirlo al radio real.
            radial = local - x[:, None] * eje
            radial -= (radial.min(0) + radial.max(0)) / 2
            anclas = [idx[brazo]]
            if idx[brazo] not in paleta:
                # El antebrazo extensible no tiene slot ARM2. Subir al padre
                # deja el aro anclado por encima del codo al entrar en guardia.
                tramos = [i for k, i in idx.items() if k.startswith(lado+'ZARM') and i in paleta
                          and .0 < (wh[i, :3, 3]-origen) @ eje <= largo]
                if tramos:
                    anclas = tramos
                    H[sel] = min(tramos, key=lambda i: abs((wh[i, :3, 3]-origen) @ eje - .8*largo))
            ref = p[vs[np.isin(host.vbone[vs], anclas)]] - origen
            t = ref @ eje
            radio = np.linalg.norm(ref - t[:, None] * eje, axis=1)[(t > .45*largo) & (t < .97*largo)]
            escala = 1.
            if len(radio):
                r = np.median(np.linalg.norm(radial, axis=1))
                escala = np.clip((np.median(radio) + .05) / max(r, 1.e-6), .65, 1.15)
            ancho = max(np.ptp(x), 1.e-6)
            t = .94*largo + (x - x.max()) * min(.36*largo/ancho, 1.)
            P[sel] = origen + t[:, None]*eje + radial*escala
    elif clave == 'f_hombreras_ginyu':
        for lado, signo in [('L', 1), ('R', -1)]:
            sel = P[:, 0]*signo > 0
            if not sel.any() or lado+'ARM1' not in idx:
                continue
            hombro = centro(lado+'ARM1')
            # Asentar la raíz, no la punta, sobre la unión de brazo y clavícula.
            P[sel, 0] += .78*hombro[0] - signo*np.min(P[sel, 0]*signo)
            P[sel, 1] += hombro[1] - np.quantile(P[sel, 1], .23)
            # Una placa rígida por lado. Evitar que la clavícula tire de
            # la raíz mientras la punta se queda con el pecho.
            from skin_slots import SkinSlots
            slots = SkinSlots(host.avb).slot_of
            for nombre in (lado+'SPAT', lado+'CHN', lado+'ARM1'):
                if idx.get(nombre) in slots:
                    H[sel] = idx[nombre]
                    break
            P[sel, 2] += np.clip(hombro[2] - np.median(P[sel, 2]), -.35, .35)
    elif clave == 'n_fajin_kaioshin':
        # Es una sola hoja. La costura central CSKIRT oscila unas centésimas
        # alrededor de x=0: partirla por signo estira las caras entre muslos.
        y = P[:, 1] - centro('WAIST')[1]
        cadera = abs(centro('LLEG1')[0]) if 'LLEG1' in idx else 1.
        bajo = (y < 0) & (P[:, 2] < 0)
        centro_hoja = bajo & (np.abs(P[:, 0]) < .5*cadera)
        H[centro_hoja] = idx['WAIST']
        # Acercar el bajo al contorno trasero en lugar de dejarlo proyectado
        # hacia atrás en el marco original de SKIRT.
        P[bajo, 2] += np.minimum(-y[bajo] * .18, .52*cadera)
        for lado, signo in [('L', 1), ('R', -1)]:
            if lado+'LEG1' in idx:
                sel = bajo & (P[:, 0]*signo >= .5*cadera)
                H[sel] = idx[lado+'LEG1']


def _grupos_receta(host, rec, afs, *, pulido=False):
    """Como vista_heroe._grupos_accesorio, con la seleccion y el ajuste de la receta (escala/desplazamiento en el marco
    de cada hueso, escalado ademas por el esqueleto del cuerpo frente al del donante)."""
    import model_render as mr
    import vista_heroe as vh
    donor = mr.Model(afs.entry(int(rec["fid"])))
    idx = _sel_receta(donor, rec)
    if not len(idx):
        raise ValueError("receta %s: el donante %s no tiene esa parte" % (rec.get("clave"), rec["fid"]))
    dp, dn = donor.posed()
    wd, wh = np.asarray(donor.worlds()), np.asarray(host.worlds())
    hidx = _indices(host)
    mapa_nom = rec.get("mapa", {})
    aj = rec.get("ajuste", {})
    esc = np.asarray(aj.get("escala", (1, 1, 1)), float)
    desp = np.asarray(aj.get("desplaza", (0, 0, 0)), float)
    anc = rec.get("ancla")
    s = 1.0
    if anc and anc in hidx and donor.bone(anc) is not None:
        md = _medida(donor, None, _indices(donor), anc, {})
        mh = _medida(host, None, hidx, anc, {})
        s = float(np.clip(mh / md, .75, 1.3)) if md and mh else 1.0

    def mapa(b):
        cur, seen = int(b), set()
        while 0 <= cur < len(donor.labels) and cur not in seen:
            seen.add(cur)
            nom = _corto(donor.labels[cur])
            h = hidx.get(mapa_nom.get(nom, nom))
            if h is not None:
                return cur, h
            cur = donor.parent[cur]
        return None
    grupos = []
    rp_don, rp_host = vh._piel_rampa(donor), vh._piel_rampa(host)
    for mat in sorted({int(donor.tri_mat[i]) for i in idx}):
        tt = [int(i) for i in idx if int(donor.tri_mat[i]) == mat]
        P3, N3, U3, H3 = [], [], [], []
        for t in tt:
            for v in donor.tris[t]:
                m = mapa(donor.vbone[v])
                if m is None:
                    raise ValueError("hueso de la receta sin pareja en el cuerpo")
                inv = np.linalg.inv(wd[m[0]])
                loc = (inv[:3, :3] @ dp[v] + inv[:3, 3]) * esc * s + desp * s
                nl = (inv[:3, :3] @ dn[v]) / np.maximum(esc, 1e-3)
                P3.append(wh[m[1]][:3, :3] @ loc + wh[m[1]][:3, 3])
                n_ = wh[m[1]][:3, :3] @ nl
                N3.append(n_ / max(np.linalg.norm(n_), 1e-9))
                U3.append(np.clip(donor.uv[v], 0.0, 1.0))
                H3.append(m[1])
        P3, N3, H3 = np.asarray(P3), np.asarray(N3), np.asarray(H3)
        copias = rec.get("copias")
        if copias:
            # marco de las copias: origen del hueso ancla y ejes del cuerpo en reposo (X izquierda, Y arriba, Z delante)
            Wa = np.eye(4)
            Wa[:3, 3] = wh[hidx[rec.get("ancla", "HEAD")]][:3, 3]
            L0 = P3 - Wa[:3, 3]
            N0 = N3.copy()
            Ps, Ns, Us, Hs = [], [], [], []
            anclar_cola = pulido and rec.get('clave') == 'f_cola_puas'
            if anclar_cola:
                # El desplazamiento de la receta es para una longitud de cola
                # concreta. Elegir un aro real y seguir su mismo hueso aun
                # cuando la cadena se doble sobre sí misma en la guardia.
                cuerpo = host.posed()[0]
                usados = np.unique(host.tris)
                cola = np.array(['TAIL' in lab for lab in host.labels])
                usados = usados[cola[host.vbone[usados]]]
                if not len(usados):
                    raise ValueError('no hay cola donde anclar las púas')
                centros = wh[host.vbone[usados], :3, 3]
                dorso = usados[cuerpo[usados, 1] > centros[:, 1]]
                if not len(dorso):
                    raise ValueError('la cola no tiene borde superior')
                z = cuerpo[dorso, 2]
                destinos = np.linspace(np.max(z), np.min(z), len(copias)+2)[1:-1]
            for j, cp in enumerate(copias):
                L, N_ = _deformar(L0, N0, dict(cp, pivote=np.asarray(cp.get("pivote", (0, 0, 0)), float) * s,
                                                desplaza=np.asarray(cp.get("desplaza", (0, 0, 0)), float) * s))
                Ps.append(L @ Wa[:3, :3].T + Wa[:3, 3])
                Ns.append(N_ @ Wa[:3, :3].T)
                Us.append(np.asarray(U3, float))
                Hs.append(np.full(len(L), hidx[cp["hueso"]]) if cp.get("hueso") in hidx else H3)
                if anclar_cola:
                    v = dorso[np.argmin((z-destinos[j])**2 + cuerpo[dorso, 0]**2)]
                    h = host.vbone[v]
                    q = Ps[-1]
                    pie = (q.min(0) + q.max(0)) / 2
                    pie[1] = q[:, 1].min() + .22*np.ptp(q[:, 1])
                    q += np.array([wh[h, 0, 3], cuerpo[v, 1], cuerpo[v, 2]]) - pie
                    Hs[-1] = np.full(len(q), h)
            P3, N3, U3, H3 = np.concatenate(Ps), np.concatenate(Ns), np.concatenate(Us), np.concatenate(Hs)
            tt = tt * len(copias)
        if rec.get("simetrico"):   # la misma pieza al otro lado: X reflejada, triangulos al reves, hueso del cuerpo mas cercano
            from scipy.spatial import cKDTree
            Ph, _ = host.posed()
            usados = np.unique(host.tris.reshape(-1))
            Q = P3 * [-1, 1, 1]
            _, j = cKDTree(Ph[usados]).query(Q)
            Hq = host.vbone[usados][j]
            orden = np.arange(len(Q)).reshape(-1, 3)[:, ::-1].reshape(-1)
            P3 = np.concatenate([P3, Q[orden]])
            N3 = np.concatenate([N3, (N3 * [-1, 1, 1])[orden]])
            U3 = np.concatenate([np.asarray(U3, float), np.asarray(U3, float)[orden]])
            H3 = np.concatenate([H3, Hq[orden]])
            tt = tt * 2
        if pulido or rec.get('clave') in ('n_capa', 'n_fajin_kaioshin', 'f_hombreras_ginyu', 'n_brazaletes_broly'):
            _ajustar_anclajes(rec['clave'], host, wh, hidx, P3, H3)
        if not (pulido and rec['clave'] == 'f_cola_puas'):
            P3 = vh._sobre_el_cuerpo(host, None, np.asarray(P3), holgura=rec.get("holgura", .06), rapido=pulido)
        U3 = np.asarray(U3, float)
        th, tw = donor.tex[donor.mats[mat]["tex"]].shape[:2] if donor.mats[mat]["tex"] < len(donor.tex) else (4, 4)
        bx0 = min(tw // 4 - 1, int(np.floor(U3[:, 0].min() * tw / 4)))
        by0 = min(th // 4 - 1, int(np.floor(U3[:, 1].min() * th / 4)))
        bx1 = max(int(np.ceil(U3[:, 0].max() * tw / 4)), bx0 + 1)
        by1 = max(int(np.ceil(U3[:, 1].max() * th / 4)), by0 + 1)
        es_piel = rp_don is not None and rp_host is not None and donor.mats[mat]["shader"] == rp_don
        grupos.append({"mat": mat, "rampa_piel": rp_host if es_piel else None,
                       "ddraw": next(i for i, d in enumerate(donor.table.draws) if d["material"] == mat),
                       "recorte": (bx0, by0, bx1 - bx0, by1 - by0),
                       "ex": {"P": np.asarray(P3), "N": np.asarray(N3), "UV": U3, "huesos": [int(h) for h in H3],
                              "tris": [(3 * i, 3 * i + 1, 3 * i + 2) for i in range(len(tt))]}})
    return donor, grupos, s


def _colapsar(amb, quitar):
    """Oculta triangulos nativos sin rehacer el bin: las ventanas que SOLO usan triangulos quitados van al origen de su
    hueso (triangulos degenerados, invisibles). No se borra nada ni cambia ningun indice."""
    import struct
    import model_render as mr
    m = mr.Model(bytes(amb))
    tris = np.asarray(m.tris, int)
    usadas = np.zeros(m.avb.n, bool)
    usadas[np.unique(tris[~quitar])] = True
    solo = np.setdiff1d(np.unique(tris[quitar]), np.flatnonzero(usadas))
    data = bytearray(amb)
    for v in solo:
        struct.pack_into(">3f", data, m.avb.vb0 + int(v) * 44, 0.0, 0.0, 0.0)
    return bytes(data), int(len(solo))


def aplicar_nativas(amb, ficha, claves, afs):
    import model_render as mr
    import injertar_pelo as ip
    from injertar_pelo import triangulos_por_draw
    salida = bytes(amb)
    host = mr.Model(salida)
    injertar = ip.injertar_nativo
    if ficha.get('dbz3_cac100_pulido') == 1:
        from atlas_pulido import injertar
    recs = [dict(cargar(c), _s=1.0) for c in claves]
    dib = np.asarray([di for di, _ in triangulos_por_draw(host)])
    quitar = _quitar(host, recs, dib)
    colapsadas = 0
    if quitar.any():
        salida, colapsadas = _colapsar(salida, quitar)
        host = mr.Model(salida)
    resumen = {}
    for r in recs:
        donor, grupos, s = _grupos_receta(host, dict(r["nativa"], clave=r["clave"]), afs,
                                         pulido=ficha.get('dbz3_cac100_pulido') == 1)
        for g in grupos:
            nuevo, info = injertar(salida, g["ex"], bytes(donor.data), g["ddraw"], recorte=g["recorte"],
                                   rampa_nueva=True, ramp_forzada=g["rampa_piel"])
            if nuevo == salida:
                raise ValueError("%s material %d: %s" % (r["clave"], g["mat"], info.get("scouter")))
            salida = nuevo
        resumen[r["clave"]] = dict(donante=r["nativa"]["fid"], materiales=len(grupos), escala=round(s, 3))
    from b3_gateway import WINDOW_BUDGET
    n = mr.Model(salida).avb.n
    if n > WINDOW_BUDGET:   # injertar_nativo no lo comprueba: por encima del tope el cuerpo desaparece en combate
        raise ValueError("las piezas no caben en el tope de ventanas (%d > %d)" % (n, WINDOW_BUDGET))
    return salida, dict(nativas=resumen, colapsadas=colapsadas)


def _antenas_articuladas(m, clave):
    """Diseño propio para este proyecto: lanza o botón, dos cadenas, 34 caras por lado.

    Usa exclusivamente los pivotes de bind para montar el perfil; no escala la cabeza
    ni la malla de cada falange alrededor de un origen diferente.
    """
    idx = _indices(m)
    w = np.asarray(m.worlds())
    pos, normales, huesos, tris = [], [], [], []

    def unidad(v):
        n = np.linalg.norm(v)
        if not np.isfinite(n) or n < 1e-6:
            raise ValueError('Cadena de antena sin longitud')
        return v / n

    for lado in ('L', 'R'):
        cadena = [idx.get(lado + 'HAIR' + str(j)) for j in (1, 2, 3)]
        if None in cadena or not np.isin(m.vbone[m.tris], cadena).any():
            raise ValueError('El traje no tiene antenas sustituibles')
        a, b, c = w[cadena, :3, 3]
        largo = np.linalg.norm(b - a)
        u, v = unidad(b - a), unidad(c - b)
        # Sección hexagonal, radio de referencia ~0,06 para un primer tramo de 0,7.
        radio = largo / 12
        if clave == 'n_antenas_largas':
            centros = (a - u * radio, b, c, c + (c - b) * .55)
            radios = (1.3, 1, .7)
        else:
            centros = (a - u * radio, a + .65 * (b - a), b, b + (c - b) * .3)
            radios = (1.3, .9, 1.65)
        inicio = len(pos)
        lateral = unidad(np.cross(u, v))
        for j, (centro, factor) in enumerate(zip(centros, radios)):
            eje = unidad(centros[j + 1] - centros[max(0, j - 1)])
            for ang in np.arange(6) * (np.pi / 3):
                normal = lateral * np.cos(ang) + np.cross(eje, lateral) * np.sin(ang)
                pos.append(centro + radio * factor * normal)
                normales.append(normal)
                huesos.append((idx['HEAD'], cadena[0], cadena[1])[j])
        pos.append(centros[3])
        normales.append(v)
        huesos.append(cadena[1])
        for j in range(6):
            x, y = inicio + j, inicio + (j + 1) % 6
            for k in (0, 6):
                tris.extend(((x+k, y+k, x+k+6), (x+k+6, y+k, y+k+6)))
            tris.append((x+12, y+12, inicio+18))
        tris.extend((inicio, inicio+j+1, inicio+j) for j in range(1, 5))
    return dict(clave=clave, _P=np.asarray(pos), _N=np.asarray(normales), _B=np.asarray(huesos),
                _s=1., region=['piel'] * len(pos), tris=np.asarray(tris), quita={'huesos': ['LHAIR', 'RHAIR']})


def _ya_en_modelo(amb, clave, afs):
    """No recortar ni volver a insertar el mismo draw. Admitir sólo cambios de atlas."""
    rec = cargar(clave).get('nativa')
    if not rec or not afs or any(rec.get(k) for k in ('copias', 'simetrico', 'ajuste', 'mapa')):
        return False
    origen = afs.entry(int(rec['fid']))
    fin = origen.find(b'#AZT')
    return fin > 0 and amb.find(b'#AZT') == fin and amb[:fin] == origen[:fin]


def aplicar(amb, ficha, afs=None):
    """#AMB del cuerpo (base o forma) + las piezas elegidas (mallas propias y recetas nativas). (bytes, resumen)."""
    claves = seleccion(ficha)
    if not claves:
        return bytes(amb), {}
    nuevas = ficha.get('_formas_b3') == 1
    pulido = ficha.get('dbz3_cac100_pulido') == 1
    presentes, antenas = [], []
    if nuevas:
        presentes = [c for c in claves if _ya_en_modelo(amb, c, afs)]
        claves = [c for c in claves if c not in presentes]
        # El tocado sustituye las antenas, también al importar una ficha antigua.
        if any(cargar(c)['zona'] == 'tocado' for c in claves + presentes):
            claves = [c for c in claves if not c.startswith('n_antenas_')]
        antenas = [c for c in claves if c.startswith('n_antenas_')]
        claves = [c for c in claves if c not in antenas]
        if not claves and not antenas:
            return bytes(amb), dict(piezas_propias=presentes, ya_nativas=presentes)
    rn = {}
    # "region" en la receta: la geometria nativa (remodelada) toma el material del PROPIO cuerpo con ese papel
    # (cuernos y puas en la concha blanca), sin copiar textura del donante; va por el camino de las mallas propias.
    con_region = [c for c in claves if "nativa" in cargar(c) and cargar(c)["nativa"].get("region")]
    nativas = [c for c in claves if "nativa" in cargar(c) and c not in con_region]
    if nativas:
        if afs is None:
            raise ValueError("las piezas sobre partes nativas necesitan el AFS del jugador")
        amb, rn = aplicar_nativas(amb, ficha, nativas, afs)
        claves = [c for c in claves if c not in nativas]
        if not claves and not antenas:
            return amb, dict(rn, piezas_propias=nativas + presentes)
    claves = [c for c in claves if c not in con_region]
    import model_render as mr
    import injertar_ropa as ir
    import texture_b3 as tb
    raza = CUERPOS[int(ficha["cuerpo"])]
    m = mr.Model(bytes(amb))
    piezas = [_antenas_articuladas(m, c) for c in antenas]
    for c in claves:
        pz = dict(cargar(c))
        if nuevas and c.startswith('mj_coleta_'):
            # La coleta es una pieza de cabeza. Al girar el cuello, sus vértices
            # de pecho/clavícula tiraban de ella en sentido contrario al cráneo.
            # Absorciones de Bu: la cadena HAIR es mucho mas larga que la de la pieza y su punta salia como una pua.
            rigidos = ('CHEST', 'LCHN', 'RCHN') + (('HAIR', 'HAIR1', 'HAIR2', 'HAIR3') if '_raza_modelo_forma' in ficha else ())
            pz['hueso'] = ['HEAD' if b in rigidos else b for b in pz['hueso']]
        P, N, B, s = ajustar(pz, m)
        if c == 'mj_cuello_d':
            # El aro rígido anterior abrazaba también los hombros y se despegaba
            # al levantar los brazos. Mantener el escote en el pecho.
            # El patrón abre los picos hasta el hombro. Ceñir la boca al
            # cuello y adaptar la caída y los adornos juntos, sin aplanarlos.
            cuello = m.worlds()[_indices(m)['NECK']][:3, 3]
            altura = np.clip((cuello[1] - P[:, 1]) / (2.4*s), 0., 1.)
            escala = np.column_stack((.79 + .05*altura, .80 + .11*altura))
            P[:, [0, 2]] *= escala
            P[:, 1] += (.06 + .36*altura)*s
            N[:, [0, 2]] /= escala
            N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1.e-9)
            P = _separar(P, pz['holgura'] * s, m, m.posed()[0], pz['tris'])
        pz.update(_P=P, _N=N, _B=B, _s=s)
        piezas.append(pz)
    for c in con_region:
        rec = cargar(c)
        _d, grupos, s = _grupos_receta(m, dict(rec["nativa"], clave=c), afs, pulido=pulido)
        P = np.concatenate([g["ex"]["P"] for g in grupos])
        N = np.concatenate([g["ex"]["N"] for g in grupos])
        B = np.concatenate([np.asarray(g["ex"]["huesos"], int) for g in grupos])
        # una ventana por vertice distinto (posicion y hueso), no tres por triangulo
        clave = np.c_[np.round(P, 4), B]
        _u, primero, inv = np.unique(clave, axis=0, return_index=True, return_inverse=True)
        inv = inv.reshape(-1)
        Nm = np.zeros((len(primero), 3))
        np.add.at(Nm, inv, N)
        Nm /= np.maximum(np.linalg.norm(Nm, axis=1, keepdims=True), 1e-9)
        T = inv.reshape(-1, 3)
        T = T[(T[:, 0] != T[:, 1]) & (T[:, 1] != T[:, 2]) & (T[:, 0] != T[:, 2])]
        piezas.append(dict(rec, _P=P[primero], _N=Nm, _B=B[primero], _s=s,
                           region=[rec["nativa"]["region"]] * len(primero), tris=T))
    claves = claves + con_region
    regiones = sorted({r for pz in piezas for r in pz["region"]})
    host_de, info, dib = anfitriones(m, regiones, raza)
    if pulido and raza == 'majin' and 'capa' in host_de and 'clara' in host_de:
        # En los delgados la capa se resolvía a un negro sin margen de sombra.
        # Recuperar el material de tela del mismo traje y su rampa de luz.
        if host_de['capa'] == host_de.get('faja'):
            host_de['capa'] = host_de['clara']
    quitar = _quitar(m, piezas, dib, host_de)
    # un anfitrion por textura (el injertador no admite dos zonas en la misma textura)
    por_tex = {}
    for r, di in host_de.items():
        por_tex.setdefault(info[di]["tex"], di)
    tris_m = np.asarray(m.tris, int)
    grupos = {}
    for pz in piezas:
        for r in sorted(set(pz["region"])):
            di = por_tex[info[host_de[r]]["tex"]]
            tex = info[di]["tex"]
            uv_draw = m.uv[tris_m[dib == host_de[r]]].reshape(-1, 2)
            uv = _parche(m.tex[tex], uv_draw, muestras=raza == "majin" and r in ("faja", "oscuro", "capa"))
            selv = np.array([x == r for x in pz["region"]])
            tsel = np.all(selv[pz["tris"]], axis=1)
            g = grupos.setdefault(tex, dict(host=di, P=[], N=[], UV=[], bones=[], tris=[], n=0, zonas=[]))
            usados = np.flatnonzero(selv)
            remap = -np.ones(len(selv), int)
            remap[usados] = np.arange(len(usados)) + g["n"]
            g["P"].append(pz["_P"][usados])
            g["N"].append(pz["_N"][usados])
            g["bones"].append(pz["_B"][usados])
            g["UV"].append(np.tile(uv, (len(usados), 1)))
            g["tris"].append(remap[pz["tris"][tsel]])
            g["n"] += len(usados)
            g["zonas"].append("%s:%s" % (pz["clave"], r))
    preparados = []
    for tex, g in grupos.items():
        preparados.append(dict(host=g["host"], quitar=quitar if not preparados else np.zeros(len(quitar), bool),
                               P=np.concatenate(g["P"]), N=np.concatenate(g["N"]), UV=np.concatenate(g["UV"]),
                               bones=np.concatenate(g["bones"]), tris=np.concatenate(g["tris"]),
                               rgba=np.rint(m.tex[tex] * 255).astype(np.uint8), tex_destino=tex,
                               zona="+".join(g["zonas"])))
    if pulido:
        from detalle_raza import ajustar_presupuesto
        detalle = ajustar_presupuesto(m, preparados, quitar, dib)
        if detalle:
            rn['detalle'] = detalle
    nuevo, resumen = ir.injertar_ropa_multi(bytes(amb), m, preparados)
    # el injertador recomprime la textura anfitriona: se devuelven los DDS nativos exactos (no se repinta nada)
    _, antes = tb.parse_azt(bytes(amb))
    _, despues = tb.parse_azt(nuevo)
    data = bytearray(nuevo)
    for a, b in zip(antes, despues):
        if a["idx"] != b["idx"] or a["size"] != b["size"]:
            raise ValueError("el injerto ha cambiado la identidad de una textura")
        na, nb = a["bitmap_abs"] - 128, b["bitmap_abs"] - 128
        data[nb:nb + b["size"]] = amb[na:na + a["size"]]
    resumen.update(rn)
    if nuevas or pulido:
        from b3_gateway import WINDOW_BUDGET
        if mr.Model(bytes(data)).avb.n > WINDOW_BUDGET:
            raise ValueError('las piezas superan el tope de ventanas')
        claves = presentes + antenas + nativas + claves
    resumen.update(piezas_propias=claves, quitados=int(quitar.sum()),
                   anfitriones={r: int(d) for r, d in host_de.items()},
                   escala={pz["clave"]: round(pz["_s"], 3) for pz in piezas})
    return bytes(data), resumen


def aplicar_seguro(amb, ficha, afs=None):
    """Como aplicar, pero si no caben todas prueba quitando piezas desde la ultima (nunca un modelo a medias)."""
    if ficha.get('_formas_b3') == 1 and ficha.get('cuerpo') in (34, 35, 36):
        import razas_b3
        if not razas_b3.experimental() and '_raza_modelo_forma' not in ficha and razas_b3.explicita(ficha):
            # Los dos conjuntos curados usan esqueletos distintos. Resolver la talla
            # antes de leer las claves _d/_g, sin cambiar el cuerpo guardado.
            _, valores = razas_b3.seleccion(ficha)
            ficha = dict(ficha, cuerpo={128: 34, 133: 35}[razas_b3.CUERPOS['majin'][valores[2]]])
    claves = seleccion(ficha)
    if not claves:
        return bytes(amb), {}
    try:
        return aplicar(amb, ficha, afs)
    except Exception as e:   # noqa: BLE001
        if ficha.get('dbz3_cac100_pulido') == 1:
            raise
        primero = "%s: %s" % (type(e).__name__, e)
    raza, zonas = decodificar(ficha)
    for z in reversed(list(zonas)):
        zonas.pop(z)
        f = dict(ficha, **codificar(raza, zonas))
        try:
            data, r = aplicar(amb, f, afs)
            return data, dict(r, aviso="sin sitio para todas: " + primero)
        except Exception:   # noqa: BLE001
            continue
    return bytes(amb), {"piezas_propias": "FALLO " + primero}


if __name__ == "__main__":
    import sys
    if "--prueba" in sys.argv:
        assert decodificar({"cuerpo": 11, "orig1": BASE_ID + 2 + 16 * 1})[1] == {"cabeza": 2, "tocado": 1}
        assert decodificar({"cuerpo": 27, "orig3": 3600 + 16 * 3})[1] == {"cola": 3}
        assert decodificar({"cuerpo": 27, "orig1": BASE_ID + 1})[1] == {}   # pieza namek en cuerpo de Freezer
        assert codificar("freezer", {"cola": 1, "brazos": 2}) == {"orig1": -1, "orig2": -1, "orig3": 3618, "orig4": -1}
        assert decodificar({"cuerpo": 0, "orig1": BASE_ID + 1})[1] == {}
        assert decodificar({"cuerpo": 11, "orig1": 3005})[1] == {}
        assert decodificar({"cuerpo": 35, "orig4": 3700 + 1})[1] == {"pies": 1}
        assert decodificar({"cuerpo": 34, "orig1": 3300 + 1})[1] == {}
        assert max(codificar("majin", {z: 5 for z in ZONAS["majin"] if z != "-"}).values()) < 3800
        print("ok")
