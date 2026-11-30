"""Prenda entera (TRAJES_ALT, 28/11): la ropa de un modelo de la comunidad (archivo del mod) montada sobre el personaje NATIVO del
jugador, con awo_tools/injertar_ropa.injertar_ropa_multi: la prenda SUSTITUYE la geometria de un draw del anfitrion y su
textura va a resolucion completa en la del anfitrion (mismo tamano), con la rampa de tela del anfitrion.

Tres cosas que el injerto del CaC (trajes_injerto.py) hacia mal y aqui no:
  * traslado SUAVE entre esqueletos: el del modelo de la comunidad no mide lo mismo que el de B3 HD (BADMAN: 17 vs 18 de alto,
    pecho 1 u desplazado). Cada vertice se mueve con la mezcla de los traslados de su hueso y de los vecinos (pesos por
    distancia a las articulaciones), asi la tela se estira entera y no se abre en las costuras entre huesos;
  * seleccion por textura Y hueso (la textura de la camisa del usuario tambien lleva las manos: fuera HAND/ARM2);
  * texturas 1:1: cada pieza dice de que rectangulo de la textura de la fuente sale y a donde va en la del anfitrion.

Receta (dict, del traje.toml [[traje.prenda_entera]]):
  fuente = "modelos/base.amb"        modelo del mod (o "juego:N")
  anfitrion_textura = 9               textura del anfitrion que recibe la prenda (su draw: el que la usa en exclusiva)
  quitar_zonas = ["torso"]            zonas del anfitrion que la prenda sustituye (de ese draw y de los que digan)
  [[...trozo]]                        de donde sale cada parte de la textura nueva:
     textura = 1, rect = [x, y, w, h], destino = [x, y, w, h]   (pixeles; la UV de los triangulos se reubica)
  excluir_huesos = ["HAND", "ARM2"]   triangulos con un vertice en esos huesos, fuera
  camiseta = true                     los triangulos quitados del anfitrion vuelven como camiseta lisa (color `camiseta_color`)
"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
for _p in (HERE, os.path.join(HERE, "cac"), os.path.join(HERE, "..", "awo_tools")):
    if os.path.isdir(_p) and _p not in sys.path:
        sys.path.insert(0, _p)


def _canon(n):
    """nombre de hueso sin el codigo del personaje: VGT_LCHN / MVG_LCHN / XVGT_NW -> LCHN / NW (Majin Vegeta usa MVG)."""
    if "_" not in n:
        return n
    cab, resto = n.split("_", 1)
    return ("X_" if cab.startswith("X") and len(cab) == 4 else "") + resto


def mapa_huesos(donor, host):
    """indice de hueso del donante -> indice del anfitrion (mismo nombre; si no existe, el ancestro que exista)."""
    hidx = {_canon(n): i for i, n in enumerate(host.labels)}
    out = {}
    for i, n in enumerate(donor.labels):
        j, k = i, 0
        while j >= 0 and _canon(donor.labels[j]) not in hidx and k < 64:
            j, k = int(donor.parent[j]), k + 1
        out[i] = (hidx.get(_canon(donor.labels[j])), j) if j >= 0 else (None, None)
    return out   # hueso del donante -> (su par en el anfitrion, el hueso del DONANTE que hace de ancla: el mismo o su ancestro)


def trasladar(donor, host, verts, sigma=0.9):
    """(P, N, huesos) de los vertices `verts` del donante en el espacio de reposo del anfitrion. Traslado suave: cada hueso b
    propone T_b = Wh[b'] . inv(Wd[b]) (b' = su par en el anfitrion); el vertice mezcla las T de su hueso, su padre y sus
    hijos con pesos gaussianos por distancia a la articulacion de cada uno (sigma en unidades del cuerpo)."""
    Wd, Wh = np.asarray(donor.worlds(), float), np.asarray(host.worlds(), float)
    hm = mapa_huesos(donor, host)
    P, N = donor.posed()
    T = {}
    for b, (hb, ancla) in hm.items():
        if hb is not None:   # un hueso que el anfitrion no tiene (faldones WEAR_*) se mueve como su ancestro: T de ESE ancestro
            T[b] = Wh[hb] @ np.linalg.inv(Wd[ancla])
    hijos = {}
    for b, p in enumerate(donor.parent):
        hijos.setdefault(int(p), []).append(b)
    sal_P, sal_N, sal_B = [], [], []
    for v in verts:
        b = int(donor.vbone[v])
        if b not in T:
            raise ValueError("hueso %s del donante sin par en el anfitrion" % donor.labels[b])
        cand = [x for x in {b, int(donor.parent[b]), *hijos.get(b, [])} if x in T and x >= 0]
        p = P[v]
        w = np.array([np.exp(-np.sum((p - Wd[hm[x][1]][:3, 3]) ** 2) / (2 * sigma ** 2)) for x in cand])
        w[cand.index(b)] += 1e-3
        w /= w.sum()
        M = sum(wi * T[x] for wi, x in zip(w, cand))
        sal_P.append(M[:3, :3] @ p + M[:3, 3])
        n = M[:3, :3] @ N[v]
        sal_N.append(n / max(np.linalg.norm(n), 1e-9))
        sal_B.append(hm[b][0])
    return np.asarray(sal_P), np.asarray(sal_N), np.asarray(sal_B, int)


def alfa_tela(rgba):
    """alfa mas comun de una textura del anfitrion (su banda de rampa de tela)."""
    v, c = np.unique(np.asarray(rgba)[..., 3], return_counts=True)
    return int(v[np.argmax(c)])


def superficie(host, tris_idx):
    """(puntos, normales) muestreados de los triangulos `tris_idx` del anfitrion en reposo (centros + vertices)."""
    P, N = host.posed()
    T = host.tris[np.asarray(tris_idx, int)]
    pts = np.concatenate([P[T].mean(1), P[T].reshape(-1, 3)])
    nr = np.concatenate([N[T].mean(1), N[T].reshape(-1, 3)])
    nr /= np.maximum(np.linalg.norm(nr, axis=1, keepdims=True), 1e-9)
    return pts, nr


def por_fuera(Pv, cuerpo, holgura):
    """Empuja hacia fuera los vertices de la prenda que quedan dentro (o a menos de `holgura`) de la superficie del cuerpo
    del anfitrion: la tela siempre por encima de la piel/ropa que tapa (como un 'shrinkwrap' hacia fuera)."""
    from scipy.spatial import cKDTree
    pts, nr = cuerpo
    kd = cKDTree(pts)
    out = np.array(Pv, float)
    for _ in range(3):   # unas pasadas: un vecino puede empujar a otro dentro de otra zona
        _, j = kd.query(out, k=4)
        q, n = pts[j].mean(1), nr[j].mean(1)
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        d = np.einsum("ij,ij->i", out - q, n)
        falta = holgura - d
        m = falta > 0
        out[m] += n[m] * falta[m, None]
    return out


def seleccionar(donor, tris_idx, excluir_huesos=()):
    return [int(i) for i in tris_idx
            if not any(k in donor.labels[int(b)] for b in donor.vbone[donor.tris[i]] for k in excluir_huesos)]


def pieza(donor, host, idx, trozos, tex_host_shape, rgba_base, alfa=None, cuerpo=None, holgura=0.06):
    """Prepara una pieza de injertar_ropa: geometria trasladada y UV reubicadas segun `trozos`; pinta en `rgba_base` (la
    textura nueva del anfitrion, HxWx4 uint8) cada trozo de textura de la fuente en su destino. Triangulos cuyo centro de UV
    no cae en ningun trozo de su textura: fuera (se devuelven aparte)."""
    from PIL import Image
    H, W = tex_host_shape
    vmap, P_l, N_l, B_l, UV_l, T_l, fuera = {}, [], [], [], [], [], []
    for i in idx:
        t = donor.mats[donor.tri_mat[i]]["tex"]
        th, tw = donor.tex[t].shape[:2]
        uvc = donor.uv[donor.tris[i]].mean(0) * [tw, th]
        tz = next((z for z in trozos if z["textura"] == t and z["rect"][0] <= uvc[0] <= z["rect"][0] + z["rect"][2]
                   and z["rect"][1] <= uvc[1] <= z["rect"][1] + z["rect"][3]), None)
        if tz is None:
            fuera.append(i)
            continue
        tri = []
        for v in donor.tris[i]:
            key = (int(v), id(tz))
            if key not in vmap:
                (sx, sy, sw, sh), (dx, dy, dw, dh) = tz["rect"], tz["destino"]
                u = (donor.uv[v][0] * tw - sx) / sw * dw + dx
                q = (donor.uv[v][1] * th - sy) / sh * dh + dy
                vmap[key] = len(UV_l)
                UV_l.append((u / W, q / H))
                P_l.append(int(v))
            tri.append(vmap[key])
        T_l.append(tri)
    for z in trozos:   # pinta los trozos (redimensionados si destino != rect)
        src = (np.clip(donor.tex[z["textura"]], 0, 1) * 255 + .5).astype(np.uint8)
        x, y, w, h = z["rect"]
        dx, dy, dw, dh = z["destino"]
        crop = src[y:y + h, x:x + w]
        if (dw, dh) != (w, h):
            # color y alfa por separado: PIL premultiplica RGBA al redimensionar y en B3 el alfa es la banda de la rampa
            # (vale 0 en la tela), no transparencia: el color salia negro
            rgb = np.asarray(Image.fromarray(np.ascontiguousarray(crop[..., :3])).resize((dw, dh), Image.LANCZOS))
            a = np.asarray(Image.fromarray(np.ascontiguousarray(crop[..., 3])).resize((dw, dh), Image.NEAREST))
            crop = np.dstack([rgb, a])
        bloque = np.asarray(crop, np.uint8).copy()
        if alfa is not None:   # el alfa elige la banda de la rampa: la del anfitrion, no la del donante (otra rampa)
            bloque[..., 3] = alfa
        if z.get("pintar", True):
            rgba_base[dy:dy + dh, dx:dx + dw] = bloque
    Pv, Nv, Bv = trasladar(donor, host, P_l)
    if cuerpo is not None:
        Pv = por_fuera(Pv, cuerpo, holgura)
    return dict(P=Pv, N=Nv, UV=np.asarray(UV_l, float), bones=Bv, tris=np.asarray(T_l, int)), fuera


def bordes(model, tris_idx):
    """vertices en el borde (aristas de un solo triangulo) del conjunto de triangulos."""
    import collections
    cuenta = collections.Counter()
    for i in tris_idx:
        a, b, c = (int(v) for v in model.tris[i])
        for e in ((a, b), (b, c), (c, a)):
            cuenta[tuple(sorted(e))] += 1
    return np.unique([v for e, n in cuenta.items() if n == 1 for v in e]).astype(int)


def soldar(hd, mover, fijos, radio):
    """Suelda costuras: cada vertice de borde de `mover` (indices de triangulos) se lleva a la posicion del vertice de borde de
    `fijos` mas cercano si esta a menos de `radio` (en reposo; se escribe en el marco local de su hueso, como trajes_pintados
    .deformar). Asi una pieza injertada y reescalada vuelve a cerrar con su vecina: sin rendija no hay raya de contorno."""
    import struct
    import model_render as mr
    from scipy.spatial import cKDTree
    m = mr.Model(hd)
    P, _ = m.posed()
    W = np.asarray(m.worlds(), float)
    bm, bf = bordes(m, mover), bordes(m, fijos)
    if not len(bm) or not len(bf):
        return hd, 0
    kd = cKDTree(P[bf])
    d, j = kd.query(P[bm])
    out = bytearray(hd)
    n = 0
    for v, dist, k in zip(bm, d, j):
        if dist < radio and dist > 1e-6:
            Wv = W[m.vbone[v]]
            loc = np.linalg.solve(Wv[:3, :3], P[bf[k]] - Wv[:3, 3])
            struct.pack_into(">3f", out, m.avb.vb0 + int(v) * 44, *loc)
            n += 1
    return bytes(out), n
