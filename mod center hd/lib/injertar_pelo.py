#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""injertar_pelo.py - Injerta un peinado UT (pieza convertida) en el bin #AMB HD de un cuerpo, para el COMBATE.

El skinning de B3 HD es "un hueso por ventana" (campo `bone` = slot de la tabla de paleta). Aqui el peinado se
pega RIGIDO a la cabeza: todas sus ventanas llevan el slot del hueso *_HEAD y la posicion/normal en el espacio
local de ese hueso (inv(world_bind[HEAD]) . modelo), asi que sigue a la cabeza en cada animacion.

Pasos (todo sobre el AWG0, sin mover texturas):
  1. Los triangulos de pelo NATIVO (los que decide el que llama: la misma regla que la vista previa) se quitan del IB
     de su draw (se reescribe el IB de los draws tocados en una zona nueva, al final).
  2. El peinado nuevo (vertices ya ajustados al cuerpo, en espacio modelo) entra en el draw que mas pelo nativo tenia
     ("anfitrion", se queda con su material): sus UV apuntan a un texel del pelo nativo de ESA textura (que
     `combate_bin` ya tino con el color de pelo de la ficha), asi el color sale igual que el de la vista previa.
  3. Las ventanas que solo usaba el pelo nativo se reutilizan; lo que falte se anade (awg_vertex_buffer.grow, que
     mueve la tabla de paleta pegada al IB). Tope: WINDOW_BUDGET ventanas (combate tolera 3261; mas = cuerpo invisible):
     si no cabe, se agrupan vertices (decimacion por rejilla).

API: injertar(amb, model, pelo_mask, Q, QN, tris_ut, ...) -> (bytes, resumen). Lint: draw_oracle.py y
comprobar_assets.py (ver `python injertar_pelo.py --selftest <bin_cuerpo> <bin_pelo>`).
"""
import collections
import io
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
for _p in (HERE, os.path.join(HERE, "..", "awo_tools"), os.path.join(HERE, "..", "mod center hd"),
           os.path.join(HERE, "..")):
    if os.path.isdir(_p) and _p not in sys.path:
        sys.path.append(_p)

from awg_vertex_buffer import AwgVertexBuffer, WINDOW, minv_affine, set32  # noqa: E402
from b3_gateway import DrawTable, strip_tri, stripify, WINDOW_BUDGET  # noqa: E402
from skin_slots import SkinSlots  # noqa: E402


def triangulos_por_draw(model):
    """[(indice de draw, triangulo)] en el MISMO orden que model_render.Model.tris (misma regla de filtrado)."""
    avb, table = model.avb, model.table
    ib = avb.indices()
    nv = avb.n
    out = []
    for di, d in enumerate(table.draws):
        s, c = d["B"]
        mat = table.materials[d["material"]]
        if not c or (mat["tex"] >= len(model.tex) and mat["tex"] != 0xFFFFFFFF):
            continue
        seq = ib[s:s + c + 2] if d["prim"] == 5 else ib[s:s + 3 * c]
        tt = [strip_tri(seq, i) for i in range(len(seq) - 2)] if d["prim"] == 5 else \
            [tuple(seq[i:i + 3]) for i in range(0, len(seq) - 2, 3)]
        for t in tt:
            if len(set(t)) != 3 or max(t) >= nv:
                continue
            out.append((di, t))
    return out


def _rango_draw(avb, d):
    s, c = d["B"]
    ib = avb.indices()
    if not c:
        return []
    return ib[s:s + c + 2] if d["prim"] == 5 else ib[s:s + 3 * c]


def _hueso_cabeza(labels):
    """Indice del hueso <PFX>_HEAD (sin la X de los huesos auxiliares)."""
    for i, l in enumerate(labels):
        if l.endswith("_HEAD") and not l.startswith("X"):
            return i
    return None


def _texel_pelo(tx, uvs, objetivo=None, tris_uv=None):
    """(u, v) de un texel representativo del pelo nativo: de entorno liso (para que el filtrado bilineal/los bloques
    DXT no lo mezclen con un vecino de otro color) y, con `objetivo` (RGB 0..1), el mas parecido a ese color (el que
    `tenir` dejo en la textura); sin objetivo, de brillo medio. tris_uv: triangulos del pelo nativo en uv (rasteriza
    la zona de pelo de la textura: solo se eligen texeles de ahi)."""
    from PIL import Image, ImageDraw  # noqa: PLC0415
    h, w = tx.shape[:2]
    mask = None
    if tris_uv:
        im = Image.new("L", (w, h), 0)
        d = ImageDraw.Draw(im)
        for tri in tris_uv:
            d.polygon([(float((u % 1) * w), float((v % 1) * h)) for u, v in tri], fill=1)
        mask = np.asarray(im) > 0
        _texel_pelo.mask = mask
    cand = []
    pts = [(x, y) for y, x in zip(*np.nonzero(mask))] if mask is not None and mask.any() else         [(int(np.clip((u % 1) * w, 0, w - 1)), int(np.clip((v % 1) * h, 0, h - 1))) for u, v in uvs]
    for x, y in pts[::max(1, len(pts) // 4000)]:
        ys = [(y + k) % h for k in range(-2, 3)]
        xs = [(x + k) % w for k in range(-2, 3)]
        blk = tx[np.ix_(ys, xs)][..., :3]
        luma = float(blk[2, 2] @ np.array([0.299, 0.587, 0.114]))
        std = float(blk.std(axis=(0, 1)).sum())
        dist = float(np.abs(blk[2, 2] - np.array(objetivo)).sum()) if objetivo is not None else 0.0
        cand.append((dist, std, luma, (x + 0.5) / w, (y + 0.5) / h))
    if not cand:
        return 0.5, 0.5
    if objetivo is not None:
        best = min(cand, key=lambda c: c[0] + 0.7 * c[1])
        return best[3], best[4]
    lumas = sorted(c[2] for c in cand)
    lo, hi = lumas[len(lumas) // 4], lumas[(3 * len(lumas)) // 4]
    medio = [c for c in cand if lo <= c[2] <= hi] or cand
    best = min(medio, key=lambda c: c[1])
    return best[3], best[4]


def _bloque_libre(tx, mask, excluir, ancho=4):
    """Texel (u, v) del centro de un bloque 4x4 alineado, entero dentro de `mask`, distinto del bloque `excluir` (bx, by)."""
    h, w = tx.shape[:2]
    excl = excluir if isinstance(excluir, (set, frozenset)) else {excluir}
    for by in range(0, h // ancho):
        for bx in range(0, w // ancho):
            if (bx, by) not in excl and mask[by * ancho:(by + 1) * ancho, bx * ancho:(bx + 1) * ancho].all():
                return bx, by
    return None


def _pintar_bloque_dxt3(data, tex, bx, by, rgb, alfa=None):
    """Pone el bloque (bx, by) de la textura DXT3 `tex` del #AMB `data` (bytearray) a un color liso (conserva el alfa,
    salvo con `alfa` = nibble 0..15: solo 15 cambia algo: sin sombrear)."""
    import texture_b3 as tb  # noqa: PLC0415
    _, texs = tb.parse_azt(bytes(data))
    t = next(x for x in texs if x["idx"] == tex)
    w, h = t["w"], t["h"]
    if t["size"] - 128 != w * h:
        return False
    o = t["bitmap_abs"] + (by * (w // 4) + bx) * 16
    c = ((int(round(rgb[0] * 31)) << 11) | (int(round(rgb[1] * 63)) << 5) | int(round(rgb[2] * 31))) & 0xFFFF
    data[o + 8:o + 16] = struct.pack("<HHI", c, c, 0)
    if alfa is not None:
        data[o:o + 8] = bytes([(alfa << 4) | alfa]) * 8
    return True


def _bloques_calvo(model, tex_idx, tx, n):
    """Calvos (sin pelo nativo): `n` bloques 4x4 de la textura `tex_idx` que ningun triangulo del cuerpo cubre (ni a un bloque
    de distancia: el filtrado no los mezcla con la piel), y el nibble de alfa (sombreado o no) mas comun de los texeles cubiertos.
    Devuelve ([(bx, by)], alfa_nibble) (menos de n bloques si no hay sitio)."""
    from PIL import Image, ImageDraw  # noqa: PLC0415
    h, w = tx.shape[:2]
    im = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(im)
    for i, tri in enumerate(model.tris):
        if model.mats[model.tri_mat[i]]["tex"] == tex_idx:
            d.polygon([(float((u % 1) * w), float((v % 1) * h)) for u, v in model.uv[tri]], fill=1)
    cub = np.asarray(im) > 0
    bh, bw = h // 4, w // 4
    blk = cub[:bh * 4, :bw * 4].reshape(bh, 4, bw, 4).any(axis=(1, 3))
    gr = blk.copy()
    for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0), (1, 1), (-1, -1), (1, -1), (-1, 1)):
        gr |= np.roll(blk, (dy, dx), (0, 1))
    libres = [(int(x), int(y)) for y, x in zip(*np.nonzero(~gr))]
    libres = libres[::-1][:n]                       # los del final de la textura (suelen ser relleno)
    alfas = (tx[..., 3][cub] * 15 + 0.5).astype(int) if tx.shape[2] > 3 and cub.any() else np.array([8])
    return libres, int(np.bincount(alfas, minlength=16).argmax())


def _decimar(P, N, tris, limite):
    """Agrupa vertices por rejilla hasta que quepan en `limite` ventanas. Devuelve (P, N, tris)."""
    lo, hi = P.min(0), P.max(0)
    ext = float(max(hi - lo))
    for celdas in range(int(np.sqrt(limite) * 2.2), 4, -2):
        paso = ext / celdas
        clave = {}
        rep = np.zeros(len(P), int)
        for i, p in enumerate(P):
            k = tuple(np.floor((p - lo) / paso).astype(int))
            rep[i] = clave.setdefault(k, len(clave))
        if len(clave) <= limite:
            break
    nP = np.zeros((len(clave), 3))
    nN = np.zeros((len(clave), 3))
    cnt = np.zeros(len(clave))
    for i, r in enumerate(rep):
        nP[r] += P[i]
        nN[r] += N[i]
        cnt[r] += 1
    nP /= cnt[:, None]
    nN /= np.maximum(np.linalg.norm(nN, axis=1), 1e-9)[:, None]
    nt = [t for t in ((rep[a], rep[b], rep[c]) for a, b, c in tris) if len(set(t)) == 3]
    return nP, nN, nt


def _soldar(ex):
    """Suelda los vertices iguales (posicion + normal) de una pieza extra: una caja de 36 pasa a 24."""
    P, N, uniq, idx = np.asarray(ex["P"], float), np.asarray(ex["N"], float), {}, []
    for p_, n_ in zip(P, N):
        idx.append(uniq.setdefault((tuple(np.round(p_, 4)), tuple(np.round(n_, 2))), len(uniq)))
    nP, nN = np.zeros((len(uniq), 3)), np.zeros((len(uniq), 3))
    for i, r in enumerate(idx):
        nP[r], nN[r] = P[i], N[i]
    tris = [tuple(idx[v] for v in t) for t in ex["tris"]]
    return {"P": nP, "N": nN, "tris": tris, "rgb": ex["rgb"]}


def injertar(amb, model, pelo_mask, Q, QN, tris_ut, presupuesto=WINDOW_BUDGET, rgb1=None, rgb2=None, cara_mask=None,
             extras=None, uvs=None, tex_destino=None, tex_rgba=None):
    """amb: #AMB del cuerpo (bytes, con las texturas ya tenidas). model: model_render.Model del cuerpo (del bin
    ORIGINAL; fija el orden de triangulos de pelo_mask). pelo_mask: bool por triangulo de model.tris (True = pelo
    nativo, se quita). Q/QN: posiciones/normales (n x 3, espacio modelo del cuerpo) de los vertices de la pieza y
    tris_ut: sus triangulos (indices a Q). rgb1/rgb2: colores objetivo (0..1) del pelo 1 (base) y 2 (puntas, el 40 %
    de arriba) ya cocidos en la textura; None = el que haya. cara_mask: bool por triangulo (zona "cara"): si el cuerpo es
    CALVO (sin pelo nativo) el peinado va al draw de la cara y su color se pinta en un bloque libre de esa textura.
    extras: piezas rigidas a la cabeza ademas del pelo (scouter): [{"P", "N", "tris", "rgb"}] (espacio modelo, color liso
    en un bloque libre de la textura del anfitrion). Sin pieza de pelo (tris_ut vacio) no se quita ni se anade pelo.
    uvs (27/10 DS111): UV por vertice de Q (n x 2) en la textura del anfitrion: se usa tal cual en las ventanas
    (a trozos en las costuras de UV) en vez del texel unico del pelo. tex_destino/tex_rgba: textura del #AZT que
    recibe `rgba` (h,w,4 uint8, misma resolucion) y a la que se reapunta el material del anfitrion; sirve para llevar
    el ATLAS del pelo del donante con sus lineas oscuras (Trunks) sin pintar un bloque liso. Devuelve (bytes, resumen)."""
    import model_render as mr  # noqa: PLC0415
    td = triangulos_por_draw(model)
    assert len(td) == len(model.tris), "orden de triangulos distinto del Model (%d != %d)" % (len(td), len(model.tris))
    pelo_mask = np.asarray(pelo_mask, bool)
    if not len(tris_ut):
        pelo_mask = np.zeros_like(pelo_mask)   # sin peinado nuevo el nativo se queda
    avb = AwgVertexBuffer._parse(bytes(amb))
    dt = DrawTable(avb)
    ss = SkinSlots(avb)
    world, parents = avb.bind_worlds()
    invw = [minv_affine(w) for w in world]
    labels = avb.bone_labels()
    resumen = {}

    quitados = collections.defaultdict(list)    # draw -> triangulos de pelo nativo
    kept = collections.defaultdict(list)        # draw -> triangulos que se quedan
    for (di, t), es in zip(td, pelo_mask):
        (quitados if es else kept)[di].append(t)
    extras = [_soldar(ex) for ex in (extras or [])]
    n_extra = sum(len(ex["P"]) for ex in extras)
    calvo = False
    if not quitados:
        cuenta = collections.Counter(di for (di, _), es in zip(td, cara_mask if cara_mask is not None else []) if es)
        if not cuenta:
            return bytes(amb), {"pelo": "el cuerpo no tiene pelo propio ni cara: sin injerto en combate (calvo)"}
        calvo = True
        quitados[cuenta.most_common(1)[0][0]] = []
    host = max(quitados, key=lambda d: len(quitados[d])) if not calvo else next(iter(quitados))
    hd = dt.draws[host]

    # --- hueso y espacio local del injerto
    if hd["prim"] == 5 or hd["group_bone"] == 0:
        cab = _hueso_cabeza(labels)
        if cab is None:
            return bytes(amb), {"pelo": "sin hueso HEAD"}
        eff, seen = cab, set()
        while eff not in ss.slot_of and eff >= 0 and eff not in seen:   # sube al ancestro con slot
            seen.add(eff)
            eff = parents[eff]
        if eff not in ss.slot_of:
            return bytes(amb), {"pelo": "HEAD sin slot de paleta"}
        slot = ss.slot_of[eff]
    else:                                   # lista rigida de un hueso propio (pelo de Vegeta: XVGT_HAIR)
        eff, slot = hd["group_bone"], 0
    inv = invw[eff]
    resumen["anfitrion"] = "draw %d (%s, prim %d, hueso %s, slot %d)" % (host, labels[hd["group_bone"]], hd["prim"],
                                                                      labels[eff], slot)

    # --- UV: texel del pelo nativo de la textura del anfitrion (ya tenida)
    m2 = mr.Model(bytes(amb))
    mat = dt.materials[hd["material"]]
    u2 = v2 = None
    atlas = tex_rgba is not None and tex_destino is not None and uvs is not None and not calvo
    if atlas:
        # 27/10 DS111: UV por vertice (atlas del donante con sus lineas); el material del anfitrion pasa a la textura
        # nueva. No se pinta ningun bloque: los colores van cocidos en el atlas.
        u0 = v0 = 0.5
        resumen["atlas"] = "tex %d %dx%d" % (int(tex_destino), np.asarray(tex_rgba).shape[1], np.asarray(tex_rgba).shape[0])
    elif calvo:                      # sin pelo nativo: bloques libres de la textura de la cara, pintados lisos
        u0 = v0 = 0.5
        tx = m2.tex[mat["tex"]] if mat["tex"] < len(m2.tex) else None
        col1 = rgb1 or (0.13, 0.09, 0.06)
        if tx is not None:
            h_, w_ = tx.shape[:2]
            usadas = (2 if rgb2 is not None else 1) if len(tris_ut) else 0
            bls, alfa = _bloques_calvo(model, mat["tex"], tx, usadas)
            if not usadas:
                pass
            elif bls and _pintar_bloque_dxt3(avb.data, mat["tex"], bls[0][0], bls[0][1], col1, alfa):
                u0, v0 = (bls[0][0] * 4 + 2) / w_, (bls[0][1] * 4 + 2) / h_
                resumen["calvo"] = "bloque liso %s alfa %d" % (bls[0], alfa)
                if rgb2 is not None and len(bls) > 1 and _pintar_bloque_dxt3(avb.data, mat["tex"], bls[1][0], bls[1][1], rgb2, alfa):
                    u2, v2 = (bls[1][0] * 4 + 2) / w_, (bls[1][1] * 4 + 2) / h_
            else:
                resumen["calvo"] = "SIN bloque libre / textura no DXT3: color de la piel"
    elif mat["tex"] < len(m2.tex):
        tris_h = quitados[host]
        uvs = [tuple(model.uv[v]) for t in tris_h for v in t]
        tuv = [[tuple(model.uv[v]) for v in t] for t in tris_h]
        u0, v0 = _texel_pelo(m2.tex[mat["tex"]], uvs, rgb1, tuv)
        if rgb1 is not None:   # 25/10: la textura no tiene ese color (rubio SSJ o lila de Trunks sobre el negro de Goku): bloque liso
            tx = m2.tex[mat["tex"]]
            h_, w_ = tx.shape[:2]
            got = tx[min(int(v0 * h_), h_ - 1), min(int(u0 * w_), w_ - 1), :3]
            mask = getattr(_texel_pelo, "mask", None)
            # exacto: con un texel "parecido" el rubio SSJ salia blanco (brillo) o color piel (borde de la zona)
            if float(np.abs(got - np.array(rgb1)).sum()) > 0.06 and mask is not None:
                bl = _bloque_libre(tx, mask, set())
                if bl and _pintar_bloque_dxt3(avb.data, mat["tex"], bl[0], bl[1], rgb1):
                    u0, v0 = (bl[0] * 4 + 2) / w_, (bl[1] * 4 + 2) / h_
                    resumen["base_pintada"] = True
        if rgb2 is not None:
            u2, v2 = _texel_pelo(m2.tex[mat["tex"]], uvs, rgb2, tuv)
            tx = m2.tex[mat["tex"]]
            h_, w_ = tx.shape[:2]
            got = tx[min(int(v2 * h_), h_ - 1), min(int(u2 * w_), w_ - 1), :3]
            if float(np.abs(got - np.array(rgb2)).sum()) > 0.45:     # la textura no tiene ese color: se pinta un bloque
                mask = getattr(_texel_pelo, "mask", None)
                bl = _bloque_libre(tx, mask, (int(u0 * w_) // 4, int(v0 * h_) // 4)) if mask is not None else None
                if bl and _pintar_bloque_dxt3(avb.data, mat["tex"], bl[0], bl[1], rgb2):
                    u2, v2 = (bl[0] * 4 + 2) / w_, (bl[1] * 4 + 2) / h_
                    resumen["puntas_pintadas"] = True
    else:
        u0, v0 = 0.5, 0.5
    resumen["uv"] = tuple(round(float(x), 4) for x in ((u0, v0) + (() if u2 is None else (u2, v2))))
    uv_extra = []
    if atlas and extras:           # DS111: piezas extra (calva) -> bloques 4x4 en la banda reservada del ATLAS
        _a = np.asarray(tex_rgba, np.uint8)
        _lado = int(_a.shape[0])
        _med = np.median(_a[:_lado - 16, :, :3].reshape(-1, 3), 0)   # color medio del atlas (piel/pelo cocidos)
        for k in range(len(extras)):
            bx, by = 4 * k, _lado - 8
            col = np.clip(np.asarray(extras[k]["rgb"], float), 0.0, 1.0)
            if col.min() > 0.80:   # la piel de B3 es blanca y el tono lo ponía la rampa: en el atlas (banda 15) seria blanca
                col = np.clip(_med / 255.0, 0.0, 1.0)
            _a[by:by + 4, bx:bx + 4, :3] = np.clip(np.round(col * 255), 0, 255).astype(np.uint8)
            _a[by:by + 4, bx:bx + 4, 3] = 255
            uv_extra.append(((bx + 2) / _lado, (by + 2) / _lado))
    if extras and not atlas:       # color liso de cada pieza extra (scouter): bloques libres de la textura del anfitrion
        tx = m2.tex[mat["tex"]] if mat["tex"] < len(m2.tex) else None
        usadas = (2 if rgb2 is not None else 1) if (calvo and len(tris_ut)) else 0
        bls = []
        if tx is not None:
            h_, w_ = tx.shape[:2]
            todos, alfa = _bloques_calvo(model, mat["tex"], tx, usadas + len(extras))
            bls = todos[usadas:]
            mask = getattr(_texel_pelo, "mask", None)
            if len(bls) < len(extras) and mask is not None and not calvo:   # textura llena: bloques DENTRO del pelo nativo
                ocu = {(int(u0 * w_) // 4, int(v0 * h_) // 4)} | ({(int(u2 * w_) // 4, int(v2 * h_) // 4)} if u2 is not None else set())
                while len(bls) < len(extras):
                    b_ = _bloque_libre(tx, mask, ocu)
                    if not b_:
                        break
                    ocu.add(b_)
                    bls.append(b_)
                alfa = 0
        for k, ex in enumerate(extras):
            uv = (0.5, 0.5)
            if k < len(bls) and _pintar_bloque_dxt3(avb.data, mat["tex"], bls[k][0], bls[k][1], ex["rgb"], alfa):
                uv = ((bls[k][0] * 4 + 2) / w_, (bls[k][1] * 4 + 2) / h_)
            else:
                resumen["extra%d" % k] = "SIN bloque libre / no DXT3: color de la piel"
            uv_extra.append(uv)

    # --- vertices del injerto en el espacio local del hueso, soldados (pos + normal)
    Q = np.asarray(Q, float)
    QN = np.asarray(QN, float)
    usados = np.unique(np.asarray(tris_ut, int).reshape(-1))
    remap0 = {int(o): i for i, o in enumerate(usados)}
    Pu, Nu = Q[usados], QN[usados]
    tu = [tuple(remap0[int(v)] for v in t) for t in tris_ut]
    tu = [t for t in tu if len(set(t)) == 3]
    uv_u = np.asarray(uvs, float)[usados] if (atlas and uvs is not None) else None
    uniq, keys = {}, []
    rep = np.zeros(len(Pu), int)
    for i in range(len(Pu)):
        k = (tuple(np.round(Pu[i], 4)), tuple(np.round(Nu[i], 2)),
             (round(float(uv_u[i][0]), 5), round(float(uv_u[i][1]), 5)) if uv_u is not None else None)
        rep[i] = uniq.setdefault(k, len(uniq))
    nP = np.zeros((len(uniq), 3))
    nN = np.zeros((len(uniq), 3))
    nUV = np.zeros((len(uniq), 2)) if uv_u is not None else None
    for i, r in enumerate(rep):
        nP[r], nN[r] = Pu[i], Nu[i]
        if nUV is not None:
            nUV[r] = uv_u[i]
    tu = [t for t in ((rep[a], rep[b], rep[c]) for a, b, c in tu) if len(set(t)) == 3]

    # --- reparto de ventanas: refs tras quitar el pelo nativo
    ib_old = avb.indices()
    refs_final = set()
    for di, d in enumerate(dt.draws):
        if di in quitados:
            for t in kept[di]:
                refs_final.update(t)
        else:
            refs_final.update(v for v in _rango_draw(avb, d) if v != 0xFFFF)
    libres = sorted({v for di in quitados for t in quitados[di] for v in t} - refs_final)
    tope = max(presupuesto, avb.n)
    lim = tope - (avb.n - len(libres)) - n_extra      # ventanas de pelo que caben sin pasar el tope
    nP0, nN0, tu0 = nP, nN, tu
    for _ in range(8):   # decima y, si el reparto en dos colores (vertices duplicados) pasa el tope, vuelve a decimar
        nP, nN, tu = nP0, nN0, tu0
        if len(nP) > max(lim, 64):
            nP, nN, tu = _decimar(nP, nN, tu, max(lim, 64))
            resumen["decimado"] = len(nP)
        grupo = np.zeros(len(nP), int)       # 0 = pelo 1 (base), 1 = pelo 2 (puntas)
        if u2 is not None and len(nP):
            y = nP[:, 1]
            corte = y.min() + 0.6 * (y.max() - y.min())
            dup, nt2, nP2, nN2, g2 = {}, [], [], [], []
            for t in tu:
                g = 1 if np.mean([y[i] for i in t]) > corte else 0
                tri = []
                for i in t:
                    k = (i, g)
                    if k not in dup:
                        dup[k] = len(nP2)
                        nP2.append(nP[i]); nN2.append(nN[i]); g2.append(g)
                    tri.append(dup[k])
                nt2.append(tuple(tri))
            nP, nN, tu, grupo = np.array(nP2), np.array(nN2), nt2, np.array(g2)
        exceso = avb.n + max(0, len(nP) + n_extra - len(libres)) - tope
        if exceso <= 0 or lim <= 64:
            break
        lim -= exceso
    resumen['puntas'] = int(grupo.sum())
    for k, ex in enumerate(extras or []):      # piezas extra: grupo 2+k
        eP, eN = np.asarray(ex["P"], float), np.asarray(ex["N"], float)
        base = len(nP)
        nP = np.concatenate([nP, eP]) if len(nP) else eP
        nN = np.concatenate([nN, eN]) if len(nN) else eN
        tu = list(tu) + [tuple(int(v) + base for v in t) for t in ex["tris"]]
        grupo = np.concatenate([grupo, np.full(len(eP), 2 + k, int)])
        resumen["extra_ventanas"] = resumen.get("extra_ventanas", 0) + len(eP)
    # coordenadas locales
    R = np.array(inv)[:3, :3]
    loc = (nP @ R.T) + np.array(inv)[:3, 3]
    nl = nN @ R.T
    nl /= np.maximum(np.linalg.norm(nl, axis=1), 1e-9)[:, None]
    H = len(loc)
    ventanas = []
    for i in range(H):
        if nUV is not None and i < len(nUV):
            uv_i = (float(nUV[i][0]), float(nUV[i][1]))
        else:
            uv_i = (u0, v0) if grupo[i] == 0 else (u2, v2) if grupo[i] == 1 else uv_extra[grupo[i] - 2]
        ventanas.append({"pos": tuple(loc[i]), "w": 1.0, "bone": slot, "nrm": tuple(nl[i]), "uv": uv_i})
    destino = list(libres[:H])
    n_nuevas = max(0, H - len(destino))
    base_nueva = avb.n
    destino += list(range(base_nueva, base_nueva + n_nuevas))
    resumen["ventanas"] = {"pelo": H, "reutilizadas": min(H, len(libres)), "nuevas": n_nuevas,
                           "total": avb.n + n_nuevas}
    # --- IB nuevo para los draws tocados (al final)
    seqs = {}
    tri_pelo = [tuple(destino[i] for i in t) for t in tu]
    for di in sorted(quitados):
        tris = list(kept[di]) + (tri_pelo if di == host else [])
        d = dt.draws[di]
        if d["prim"] == 5:
            seq = stripify(tris) if tris else []
        else:
            seq = [i for t in tris for i in t]
        seqs[di] = seq
    add_ib = sum(len(s) for s in seqs.values())
    new_n = avb.n + n_nuevas
    new_nib = avb.n_ib + add_ib
    obj = avb.grow(new_n, new_nib) if (n_nuevas or add_ib) else avb
    dt2 = DrawTable(obj)
    b = obj.data
    if atlas:
        import injertar_ropa as _ir  # noqa: PLC0415
        wh = _ir._escribir_textura(b, int(tex_destino), np.asarray(tex_rgba, np.uint8))
        dt2.set_material(hd["material"], tex=int(tex_destino))
        resumen["atlas"] = "tex %d %dx%d (material %d)" % (int(tex_destino), wh[0], wh[1], hd["material"])
    for i, w in enumerate(ventanas):
        o = obj.vb0 + destino[i] * WINDOW
        b[o:o + WINDOW] = AwgVertexBuffer.pack_window(w)
    cur = avb.n_ib
    for di in sorted(seqs):
        seq = seqs[di]
        d = dt2.draws[di]
        for k, v in enumerate(seq):
            struct.pack_into(">H", b, obj.ib_abs + (cur + k) * 2, int(v) & 0xFFFF)
        n_prim = max(0, len(seq) - 2) if d["prim"] == 5 else len(seq) // 3
        a0, ac = d["A"]
        if di == host and seq:
            idx = [v for v in seq]
            lo, hi = min(idx), max(idx)
            a0, ac = min(a0, lo), max(a0 + ac, hi + 1) - min(a0, lo)
        dt2.set_range(d, a0, ac, cur, n_prim)
        cur += len(seq)
    # Rampa toon: la del pelo nativo de Goku es casi negra en sombra (el color 1 se ve negro menos en las puntas). Si el
    # material del anfitrion solo lo usan draws de pelo, pasa a la rampa mas usada por el resto del cuerpo (sombra suave).
    usan = [i for i, d in enumerate(dt.draws) if d["material"] == hd["material"]]
    if all(i in quitados for i in usan) and all(not kept[i] for i in usan if i != host):
        cuenta = collections.Counter(m["shader"] for i, m in enumerate(dt.materials)
                                     if i != hd["material"] and m["shader"] != 0xFFFFFFFF)
        # 25/10: solo rampas GRISES (las de la ropa). El toon RESTA la rampa a la base y la de la piel es azul: el pelo
        # lila de Trunks (y cualquier color claro) salia color carne y el heroe parecia calvo
        def gris(r):
            tx = m2.tex[r] if r < len(m2.tex) else None
            if tx is None:
                return False
            rgb = np.asarray(tx[..., :3], float)
            return float((rgb.max(-1) - rgb.min(-1)).mean()) < 0.06
        cuenta = collections.Counter({r: c for r, c in cuenta.items() if gris(r)}) or cuenta
        if cuenta:
            ramp = cuenta.most_common(1)[0][0]
            dt2.set_material(hd["material"], ramp=ramp)
            resumen["rampa"] = "material %d: rampa %d -> %d" % (hd["material"], mat["shader"], ramp)
    # el relleno de alineacion del IB (grow) ya es 0xFFFF
    resumen["triangulos_pelo"] = len(tri_pelo)
    resumen["quitados"] = sum(len(v) for v in quitados.values())
    return bytes(b), resumen


def _tex_usadas(amb):
    """Texturas del #AZT que algun material de algun AWG usa como imagen O como rampa toon (campo shader)."""
    be = lambda o: struct.unpack(">I", amb[o:o + 4])[0]  # noqa: E731
    awo = 0x40
    n_awg, tbl = be(awo + 0x18), awo + be(awo + 0x1C)
    usadas = set()
    for k in range(n_awg):
        a = awo + be(tbl + 4 * k)
        n_mat, mt = be(a + 0x24), a + be(a + 0x20)
        for i in range(min(n_mat, 256)):
            usadas.update(v for v in (be(mt + i * 0x50 + 0x30), be(mt + i * 0x50 + 0x34)) if v != 0xFFFFFFFF)
    return usadas


RIGIDO = False   # 9/11: scouter como lista rigida de un hueso hijo de la cabeza (como el original); False = lista del hueso 0


def _recolor_rampa(donor, src, rsrc, amb, candidatas, tinte=None):
    """CAC-15: elige entre las rampas `candidatas` (texturas del cuerpo del tamano de la del donante) la que deja el color
    de la pieza mas fiel y devuelve (donor con la textura `src` (DXT3 sin mips) corregida para esa rampa, su indice).
    Formula "resta" del juego: final = rgb - K * rampa fila 0 (el alfa 15 no se sombrea); la correccion se
    recorta a 0..1, y por eso se elige la rampa de menor error.
    ponytail: solo la columna clara; el tono de las sombras sigue el de la rampa del cuerpo."""
    import io  # noqa: PLC0415
    from PIL import Image  # noqa: PLC0415
    import model_render as mr  # noqa: PLC0415
    import texture_b3 as tb  # noqa: PLC0415
    dec = lambda d, t: np.asarray(Image.open(io.BytesIO(bytes(d[t["bitmap_abs"] - 128:t["bitmap_abs"] + t["w"] * t["h"]]))).convert("RGBA"), np.float32) / 255.0  # noqa: E731

    def filas(d, t, col=-1):   # el juego solo lee la fila 0: la misma resta para los 16 niveles de alfa
        out = np.tile(dec(d, t)[mr.FILA_TOON, col % t["w"], :3], (16, 1))
        out[15] = 0.0   # sin sombrear: ni se resta ni se suma
        return out
    im = dec(donor, src)
    band = np.clip(np.round(im[..., 3] * 15), 0, 15).astype(int)
    rd, rw = filas(donor, rsrc), rsrc["w"]
    mejor = None
    for t in candidatas:
        rh = filas(amb, t)
        rgb = np.where(band[..., None] >= 15, im[..., :3], np.clip(im[..., :3] - mr.RAMP_K * (rd - rh)[band], 0, 1))
        err = 0.0   # error medio en 5 columnas (luz llena ... sombra): una rampa oscura en la sombra dejaba manchas negras
        for col in (0, rw // 4, rw // 2, 3 * rw // 4, rw - 1):
            fd, fh = filas(donor, rsrc, col), filas(amb, t, col)
            err += float(np.abs(np.where(band[..., None] >= 15, rgb, rgb - mr.RAMP_K * fh[band]) -
                                np.where(band[..., None] >= 15, im[..., :3], im[..., :3] - mr.RAMP_K * fd[band])).mean())
        if mejor is None or err < mejor[0]:
            mejor = (err, t, rgb)
    rgb_f = mejor[2]
    if tinte is not None:   # color medido del pelo (SSJ_PELO_RGB): la parte clara de la textura a ese tono, las lineas siguen oscuras
        claro = rgb_f.mean(-1) > 0.55
        if claro.any():
            rgb_f = np.clip(rgb_f * (np.asarray(tinte, np.float32) / np.maximum(np.median(rgb_f[claro], axis=0), 0.05)), 0, 1)
    nuevo = tb.encode_dxt3((np.concatenate([rgb_f, im[..., 3:4]], 2) * 255 + 0.5).astype(np.uint8))
    d = bytearray(donor)
    d[src["bitmap_abs"]:src["bitmap_abs"] + src["w"] * src["h"]] = nuevo
    return bytes(d), mejor[1]["idx"]


def _huella_uv(uv, w, h):
    """Interpolar antes de aplicar wrap; proteger vecinos del filtro bilineal."""
    from itertools import product
    from PIL import Image, ImageDraw, ImageFilter

    im = Image.new('L', (w, h), 0)
    d = ImageDraw.Draw(im)
    for tri in np.asarray(uv, float):
        if not np.isfinite(tri).all():
            return np.ones((h, w), bool)
        lo, hi = np.floor(tri.min(0)).astype(int), np.floor(tri.max(0)).astype(int)
        if (hi - lo > 2).any():
            return np.ones((h, w), bool)
        # Un texel extra que cruza 0/1 alcanza también el lado opuesto.
        for x, y in product(range(lo[0] - 1, hi[0] + 2), range(lo[1] - 1, hi[1] + 2)):
            px = (tri - [x, y]) * [w, h] - 0.5
            if np.any(px.max(0) < -1) or np.any(px.min(0) > [w, h]):
                continue
            d.polygon(list(map(tuple, px)), fill=255)
            # ImageDraw no deja rastro si el polígono cae justo fuera.
            q = np.clip(px, [0, 0], [w - 1, h - 1])
            for xx, yy in q:
                d.point((int(xx), int(yy)), fill=255)
    return np.asarray(im.filter(ImageFilter.MaxFilter(3))) != 0


def injertar_nativo(amb, ex, donor, ddraw, recorte=None, rampa_nueva=False, tinte=None, ramp_forzada=None, *, material_host=None):
    """1/11 Scouter NATIVO: anade al cuerpo un DRAW NUEVO con el material PROPIO del donante (textura + rampa + flags del
    material del draw `ddraw` del #AMB `donor`, p. ej. el XGOK_SCOUT1 del modelo 281). El resto del injerto comparte el
    material del anfitrion (y su rampa), y por eso el color salia como el del cuerpo.
    ex: {"P","N","UV","tris"} en espacio modelo del cuerpo (como las piezas extra). Es una lista rigida del grupo BODY con el
    slot de la cabeza (igual que el pelo de Jeice): un draw mas en el array del hueso 0, ventanas nuevas, y los bloques DXT3
    de la textura del donante copiados a un hueco libre de una textura del cuerpo (rampa identica o la mas parecida). La
    tabla de draws del hueso 0 y la de materiales se REUBICAN en bytes insertados al final de la cabecera del AWG0.
    Devuelve (bytes, resumen); sin textura libre / rampa identica / cabeza devuelve el #AMB intacto con la causa.
    CAC-07a (accesorios): ex["huesos"] (opcional) = hueso del CUERPO de cada vertice de ex["P"] (rigido a el, por su slot
    de paleta: lista del grupo BODY); recorte = (bx, by, bw, bh) en bloques 4x4 de la textura del donante: solo se copia
    ese trozo (ex["UV"] siguen en 0..1 de la textura entera del donante)."""
    import texture_b3 as tb  # noqa: PLC0415
    amb, donor = bytes(amb), bytes(donor)
    be = lambda d, o: struct.unpack(">I", d[o:o + 4])[0]  # noqa: E731
    avb = AwgVertexBuffer._parse(amb)
    dt = DrawTable(avb)
    if material_host is None:
        davb = AwgVertexBuffer._parse(donor)
        ddt = DrawTable(davb)
        dd = ddt.draws[ddraw]
        dmat = ddt.materials[dd["material"]]
    else:
        # La tapa de cráneo usa exactamente el material de piel del anfitrión.
        dmat = {"tex": 0xFFFFFFFF, "shader": 0xFFFFFFFF}
    labels = avb.bone_labels()
    ss = SkinSlots(avb)
    world, parents = avb.bind_worlds()
    # 9/11: el scouter original es una LISTA RIGIDA del hueso XGOK_SCOUT1 (hijo de la cabeza), no una lista del hueso 0 con
    # slot de paleta. El cuerpo no tiene ese hueso: se usa el grupo rigido de un hueso hijo de la cabeza que ya tenga su
    # array de draws (los dientes superiores, XGOK_M_UTEETH, estaticos respecto a la cabeza). Sin el: la via antigua (hueso 0).
    cab = _hueso_cabeza(labels)
    gb = next((d["group_bone"] for d in dt.draws if d["group_bone"] > 0 and d["prim"] == 4 and parents[d["group_bone"]] == cab
               and "UTEETH" in labels[d["group_bone"]]), None) if (RIGIDO and cab is not None) else None
    huesos_v = ex.get("huesos")
    if huesos_v is not None:
        gb = None
    if gb is not None:
        d0 = [d for d in dt.draws if d["group_bone"] == gb]
        slot, inv = 0, np.array(minv_affine(world[gb]))
    else:
        d0 = [d for d in dt.draws if d["group_bone"] == 0]
        if len(d0) < 2:
            return amb, {"scouter": "sin array de draws del grupo BODY"}
        def con_slot(h):
            seen = set()
            while h is not None and h not in ss.slot_of and h >= 0 and h not in seen:
                seen.add(h)
                h = parents[h]
            return h if h in ss.slot_of else None
        if huesos_v is not None:
            effs = [con_slot(int(h)) for h in huesos_v]
            if any(e is None for e in effs):
                return amb, {"scouter": "hueso del accesorio sin slot de paleta"}
            slot, inv = None, None
        else:
            eff = con_slot(cab) if cab is not None else None
            if eff is None:
                return amb, {"scouter": "sin hueso HEAD / slot de paleta"}
            slot, inv = ss.slot_of[eff], np.array(minv_affine(world[eff]))
    # --- textura del donante (bloques DXT3 copiados tal cual) -> hueco libre 16x16 bloques (+1 de margen) de una textura
    # grande del cuerpo que ningun triangulo de ningun AWG cubre; rampa identica (o la mas parecida) ya presente en el cuerpo
    _, th = tb.parse_azt(amb)
    _, td = tb.parse_azt(donor) if material_host is None else (None, [])
    Td = {t["idx"]: t for t in td}
    nulo = 0xFFFFFFFF  # ausencia de textura/rampa; no es un ID del atlas
    src, rsrc = Td.get(dmat["tex"]), Td.get(dmat["shader"])
    if (src is None and dmat["tex"] != nulo) or (rsrc is None and dmat["shader"] != nulo):
        return amb, {"scouter": "material del donante apunta fuera del atlas"}
    bits = lambda d, t: bytes(d[t["bitmap_abs"]:t["bitmap_abs"] + t["w"] * t["h"]])  # noqa: E731
    if src is not None and (src["size"] - 128 != src["w"] * src["h"] or src["w"] % 4 or src["h"] % 4):
        return amb, {"scouter": "textura del donante no DXT3 sin mips"}
    if float(np.min(ex["UV"])) < -0.001 or float(np.max(ex["UV"])) > 1.001:
        return amb, {"scouter": "UV del scouter fuera de 0..1"}
    sbw, sbh = (src["w"] // 4, src["h"] // 4) if src is not None else (0, 0)
    usadas_shader = set()
    for m_ in dt.materials:
        if m_["shader"] != 0xFFFFFFFF:
            usadas_shader.add(m_["shader"])
    if src is not None:
        # Los AWG de expresiones/manos usan el mismo AZT; una rampa suya no
        # es un hueco aunque no haya UV del cuerpo que apunten a ella.
        usadas_shader |= {t['idx'] for t in th if t['w'] <= 32 or t['h'] <= 32}
    rb_ = bits(donor, rsrc) if rsrc is not None else None
    same = [t for t in th if (t["w"], t["h"], t["size"]) == (rsrc["w"], rsrc["h"], rsrc["size"]) and t["idx"] in usadas_shader] if rsrc is not None else []
    ident = [t for t in same if bits(amb, t) == rb_]
    if rsrc is None:
        ramp, ident = nulo, [{"idx": nulo}]
    elif ramp_forzada is not None:   # CAC-15: piel de la capa con la rampa de piel del cuerpo (mano/brazo del mismo tono)
        ramp, ident = int(ramp_forzada), [{"idx": int(ramp_forzada)}]
    elif ident:
        ramp = ident[0]["idx"]
    elif same:     # sin la identica: la rampa del cuerpo mas parecida (mismo tamano)
        ra = np.frombuffer(rb_, np.uint8).astype(int)
        ramp = min(same, key=lambda t: int(np.abs(np.frombuffer(bits(amb, t), np.uint8).astype(int) - ra).sum()))["idx"]
    else:
        return amb, {"scouter": "el cuerpo no tiene rampa de %dx%d" % (rsrc["w"], rsrc["h"])}
    if src is not None and rsrc is not None and rampa_nueva and ramp_forzada is None and (not ident or tinte is not None):   # CAC-15 (via Libre)
        donor, ramp = _recolor_rampa(donor, src, rsrc, amb, same if not ident else ident, tinte)
        sbw, sbh = src["w"] // 4, src["h"] // 4
    src0 = src
    if src is None:
        recorte = None
    if recorte is not None:   # solo el trozo de la textura que usa la pieza: UV de la textura entera -> del trozo
        rx, ry, rw, rh = recorte
        full = bits(donor, src)
        blq0 = lambda by, bx: full[(by * sbw + bx) * 16:(by * sbw + bx) * 16 + 16]  # noqa: E731
        trozo = b"".join(blq0(ry + r_, rx + c_) for r_ in range(rh) for c_ in range(rw))
        UVr = np.asarray(ex["UV"], float).copy()
        UVr[:, 0] = (UVr[:, 0] * src["w"] - rx * 4) / (rw * 4)
        UVr[:, 1] = (UVr[:, 1] * src["h"] - ry * 4) / (rh * 4)
        ex = dict(ex, UV=UVr)
        src = dict(src, w=rw * 4, h=rh * 4)
        sbw, sbh = rw, rh
    cub = {t["idx"]: np.zeros((t["h"] // 4, t["w"] // 4), bool) for t in th if t["size"] - 128 == t["w"] * t["h"]}
    n_awg = be(amb, 0x40 + 0x18)
    from PIL import Image  # noqa: PLC0415
    import model_render as mr  # noqa: PLC0415
    for k in range(n_awg if src is not None else 0):
        try:
            mk = mr.Model(amb, awg=k)
        except (RuntimeError, ValueError, IndexError, struct.error) as exc:
            return amb, {"scouter": "no se conoce el uso del atlas del AWG %d: %s" % (k, exc)}
        usadas_shader.update(m["shader"] for m in mk.mats if m["shader"] != nulo)
        por_tex = {}
        for i, tri in enumerate(mk.tris):
            por_tex.setdefault(mk.mats[mk.tri_mat[i]]["tex"], []).append(tri)
        for ti, tris_ in por_tex.items():
            if ti not in cub:
                continue
            bh_, bw_ = cub[ti].shape
            im = _huella_uv(mk.uv[tris_], bw_ * 4, bh_ * 4)
            cub[ti] |= im.reshape(bh_, 4, bw_, 4).any(axis=(1, 3))
    def buscar(need_w, need_h):
        for t in sorted((t for t in th if t["idx"] in cub and t["idx"] not in usadas_shader and t["w"] // 4 >= need_w
                         and t["h"] // 4 >= need_h), key=lambda t: -(cub[t["idx"]].size - int(cub[t["idx"]].sum()))):
            c_ = cub[t["idx"]]
            ii = np.pad(np.cumsum(np.cumsum(c_.astype(int), 0), 1), ((1, 0), (1, 0)))
            bh_, bw_ = c_.shape
            for y0 in range(bh_ - need_h, -1, -1):          # de abajo arriba: relleno del final de la textura
                for x0 in range(bw_ - need_w + 1):
                    if ii[y0 + need_h, x0 + need_w] - ii[y0, x0 + need_w] - ii[y0 + need_h, x0] + ii[y0, x0] == 0:
                        return t, x0 + 1, y0 + 1
        return None
    sb = trozo if recorte is not None else bits(donor, src) if src is not None else b""
    if src is not None and rsrc is None and tinte is not None:
        import io
        at = src0["bitmap_abs"]
        hdr = bytearray(donor[at - 128:at])
        struct.pack_into("<III", hdr, 12, src["h"], src["w"], src["h"] * src["w"])
        im4 = np.asarray(Image.open(io.BytesIO(bytes(hdr) + sb)).convert("RGBA")).copy()
        luz = im4[..., :3].max(-1) / 255.0
        ref = max(0.05, float(np.percentile(luz[luz > 0.02], 85)) if (luz > 0.02).any() else 1.0)
        im4[..., :3] = np.rint(255 * np.clip((0.72 + 0.40 * np.clip(luz / ref, 0, 1))[..., None] * tinte, 0, 1))
        sb = tb.encode_dxt3(im4)
    sitio = buscar(sbw + 2, sbh + 2) if src is not None else None
    if src is not None and sitio is None and recorte is None and sbw % 2 == 0 and sbh % 2 == 0:   # sin hueco entero: la textura a la mitad
        import io  # noqa: PLC0415
        a_ = src["bitmap_abs"]   # con la cabecera DDS del propio #AZT (la de texture_b3.decode_dxt3_bitmap falla con Pillow 11+)
        im4 = np.asarray(Image.open(io.BytesIO(donor[a_ - 128:a_ + src["w"] * src["h"]])).convert("RGBA"), np.float32)
        im4 = im4.reshape(src["h"] // 2, 2, src["w"] // 2, 2, 4).mean(axis=(1, 3))
        sb = tb.encode_dxt3(np.clip(im4 + 0.5, 0, 255).astype(np.uint8))
        src = dict(src, w=src["w"] // 2, h=src["h"] // 2)
        sbw, sbh = sbw // 2, sbh // 2
        sitio = buscar(sbw + 2, sbh + 2)
        mitad = True
    elif sitio is None and recorte is not None and rampa_nueva:   # CAC-15: el trozo recortado, a la mitad hasta 2 veces
        import io  # noqa: PLC0415
        mitad = 0
        while sitio is None and mitad < 2 and max(sbw, sbh) > 4:
            hdr = bytearray(donor[src0["bitmap_abs"] - 128:src0["bitmap_abs"]])   # cabecera DDS del #AZT con el tamano del trozo
            struct.pack_into("<III", hdr, 12, src["h"], src["w"], src["w"] * src["h"])
            im4 = Image.open(io.BytesIO(bytes(hdr) + sb)).convert("RGBA")
            nw, nh = max(4, -(-src["w"] // 8) * 4), max(4, -(-src["h"] // 8) * 4)
            im4 = np.asarray(im4)   # canal a canal: el alfa marca sin sombrear, y con RGBA Pillow premultiplica (RGB 0 donde alfa 0)
            im4 = np.stack([np.asarray(Image.fromarray(np.ascontiguousarray(im4[..., c]), "L").resize((nw, nh), Image.Resampling.BOX))
                            for c in range(4)], 2)
            sb = tb.encode_dxt3(im4)
            src = dict(src, w=nw, h=nh)
            sbw, sbh = nw // 4, nh // 4
            sitio = buscar(sbw + 2, sbh + 2)
            mitad += 1
    else:
        mitad = False
    if src is not None and sitio is None:
        return amb, {"scouter": "sin hueco libre de %dx%d bloques en ninguna textura del cuerpo" % (sbw + 2, sbh + 2)}
    dest, bx0, by0 = nulo, 0, 0
    if sitio is not None:
        tdst, bx0, by0 = sitio
        dest = tdst["idx"]
        wd, hd_ = tdst["w"], tdst["h"]
        UVn = np.asarray(ex["UV"], float).copy()
        UVn[:, 0] = (bx0 * 4 + UVn[:, 0] * src["w"]) / wd
        UVn[:, 1] = (by0 * 4 + UVn[:, 1] * src["h"]) / hd_
        ex = dict(ex, UV=UVn)
    # --- geometria soldada (pos + normal + uv) en el espacio local de la cabeza
    P, N, UV = np.asarray(ex["P"], float), np.asarray(ex["N"], float), np.asarray(ex["UV"], float)
    HV = np.asarray(effs if huesos_v is not None else [-1] * len(P), int)
    uniq, idx = {}, []
    for p_, n_, u_, h_ in zip(P, N, UV, HV):
        idx.append(uniq.setdefault((tuple(np.round(p_, 4)), tuple(np.round(n_, 2)), tuple(np.round(u_, 5)), int(h_)),
                                   len(uniq)))
    nv = len(uniq)
    nP, nN, nU, nH = np.zeros((nv, 3)), np.zeros((nv, 3)), np.zeros((nv, 2)), np.zeros(nv, int)
    for i, r in enumerate(idx):
        nP[r], nN[r], nU[r], nH[r] = P[i], N[i], UV[i], HV[i]
    tris = [tuple(idx[v] for v in t) for t in ex["tris"]]
    tris = [t for t in tris if len(set(t)) == 3]
    if huesos_v is not None:   # cada vertice en el marco de SU hueso
        invs = {h: np.array(minv_affine(world[h])) for h in set(nH.tolist())}
        loc = np.array([invs[h][:3, :3] @ p_ + invs[h][:3, 3] for p_, h in zip(nP, nH)])
        nl = np.array([invs[h][:3, :3] @ n_ for n_, h in zip(nN, nH)])
        slots_v = [ss.slot_of[h] for h in nH]
    else:
        R = inv[:3, :3]
        loc = nP @ R.T + inv[:3, 3]
        nl = nN @ R.T
        slots_v = [slot] * nv
    nl /= np.maximum(np.linalg.norm(nl, axis=1), 1e-9)[:, None]
    # --- espacio: ventanas + indices + (draws del hueso 0 + materiales) reubicados
    n_mat, nd = len(dt.materials), len(d0)
    need = 0x60 * (nd + 1) + 0x50 * (n_mat + 1) + 16
    pre = -(-need // 16) * 16
    new_n, new_nib = avb.n + nv, avb.n_ib + 3 * len(tris)
    obj = avb.grow(new_n, new_nib, pre=pre)   # `pre` bytes al final de la cabecera del AWG0 (mesh group): ahi van las tablas
    b, a0 = obj.data, obj.awg0
    for i in range(nv):
        o = obj.vb0 + (avb.n + i) * WINDOW
        b[o:o + WINDOW] = AwgVertexBuffer.pack_window(
            {"pos": tuple(loc[i]), "w": 1.0, "bone": slots_v[i], "nrm": tuple(nl[i]), "uv": (float(nU[i][0]), float(nU[i][1]))})
    cur = avb.n_ib
    for k, v in enumerate(v for t in tris for v in t):
        struct.pack_into(">H", b, obj.ib_abs + (cur + k) * 2, (avb.n + int(v)) & 0xFFFF)
    # bloques de la textura del donante + anillo de margen (copia del borde) en el hueco elegido
    if sitio is not None:
        t_dst = next(t for t in tb.parse_azt(bytes(b))[1] if t["idx"] == dest)   # el #AZT se desplazo con grow
        bwd = wd // 4
        blq = lambda by, bx: sb[(by * sbw + bx) * 16:(by * sbw + bx) * 16 + 16]  # noqa: E731
        for r_ in range(-1, sbh + 1):
            for c_ in range(-1, sbw + 1):
                o = t_dst["bitmap_abs"] + ((by0 + r_) * bwd + bx0 + c_) * 16
                b[o:o + 16] = blq(min(max(r_, 0), sbh - 1), min(max(c_, 0), sbw - 1))
    # array de draws del hueso 0 (+1) y tabla de materiales (+1) reubicados tras las ventanas
    tab = avb.vb0                                  # donde empezaban las ventanas: ahora es el hueco de la cabecera
    axes = a0 + be(b, a0 + 0x14)
    arm = be(b, axes + (gb or 0) * 80 + 0x34)
    hdr = a0 + be(b, a0 + arm + 4)
    assert be(b, hdr) == nd, "el array de draws del hueso %d no tiene los %d draws esperados" % (gb or 0, nd)
    plan = hdr + 0x60 * (nd - 1 if gb is not None else 1)   # plantilla: la lista rigida del grupo / draw 1 (lista BODY)
    nuevo = bytearray(b[hdr:hdr + 0x60 * nd]) + bytearray(b[plan:plan + 0x60])
    struct.pack_into(">I", nuevo, 0, nd + 1)
    o = 0x60 * nd
    if gb is not None:     # rigido: centro y radio en el espacio local del hueso (como el draw original del scouter)
        c = (loc.min(0) + loc.max(0)) / 2
        rad = float(np.max(np.linalg.norm(loc - c, axis=1)))
    else:
        c, rad = (nP.min(0) + nP.max(0)) / 2, 0.0
    struct.pack_into(">3f", nuevo, o + 0x10, *c)
    struct.pack_into(">f", nuevo, o + 0x20, rad)
    struct.pack_into(">I", nuevo, o + 0x24, (n_mat if material_host is None else material_host) << 16)
    struct.pack_into(">I", nuevo, o + 0x30, 4)                          # prim 4 = lista de triangulos
    struct.pack_into(">4I", nuevo, o + 0x38, avb.n, nv, cur, len(tris))
    b[tab:tab + len(nuevo)] = nuevo
    set32(b, a0 + arm + 4, tab - a0)
    if material_host is not None:
        return bytes(b), {"scouter": "cráneo, material de piel %d, %d ventanas, %d triángulos" % (material_host, nv, len(tris)),
                          "ventanas_total": new_n, "rampa_identica": True}
    tab2 = (tab + len(nuevo) + 15) & ~15
    mt = a0 + be(b, a0 + 0x20)
    mats = bytearray(b[mt:mt + 0x50 * n_mat]) + bytearray(donor[davb.awg0 + be(donor, davb.awg0 + 0x20) + dd["material"] * 0x50:][:0x50])
    struct.pack_into(">II", mats, 0x50 * n_mat + 0x30, dest, ramp)
    if dest == nulo and tinte is not None:
        struct.pack_into(">3f", mats, 0x50 * n_mat, *tinte)
    b[tab2:tab2 + len(mats)] = mats
    assert tab2 + len(mats) <= obj.vb0, "las tablas no caben en la cabecera ampliada"
    set32(b, a0 + 0x20, tab2 - a0)
    set32(b, a0 + 0x24, n_mat + 1)
    set32(b, a0 + 0x18, max([be(b, a0 + 0x18)] + [i + 1 for i in (dest, ramp) if i != nulo]))
    return bytes(b), {"scouter": "draw %d material %d (tex %d bloque %d,%d%s, rampa %d%s), %d ventanas, %d triangulos" % (
        nd, n_mat, dest, bx0, by0, " a la mitad" if mitad else "", ramp, "" if ident else " PARECIDA", nv, len(tris)),
        "ventanas_total": new_n, "rampa_identica": bool(ident)}


def _selftest(cuerpo, pelo, salida):
    import model_render as mr  # noqa: PLC0415
    import vista_heroe as vh  # noqa: PLC0415
    amb = open(cuerpo, "rb").read()
    out, r = vh.injertar_ficha(amb, pelo, mr.Model(amb))
    open(salida, "wb").write(out)
    print(r)


if __name__ == "__main__":
    if len(sys.argv) >= 5 and sys.argv[1] == "--selftest":
        _selftest(sys.argv[2], sys.argv[3], sys.argv[4])
    else:
        print(__doc__)
