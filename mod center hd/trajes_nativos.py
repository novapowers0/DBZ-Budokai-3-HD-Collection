"""Trajes con PIEZAS NATIVAS de B3 HD como RECETA (TRAJES_ALT, 29/11): el mod solo trae su traje.toml (y, si acaso, arte
propio del autor, p. ej. el rotulo BADMAN de Nova); los modelos se montan en el PC de quien lo instala, con SU juego
(roster_build.preparar_forma_traje), cosiendo piezas que ya estan en su data_cmn. Nada del juego viaja en el mod.

traje.toml:
  [traje]
  personaje = 10
  modelos = ["juego:327"]                 # el modelo nativo de cada forma (como siempre)
  [[traje.nativo]]                        # una o varias operaciones, en orden, sobre cada forma "juego:N"
  op = "cabeza_pelo"                      # cabeza (cara con boca) y pelo de otro modelo del MISMO esqueleto
  donante = 328
  cabeza_host = 5                         # draw de la piel de la cabeza del anfitrion y del donante
  cabeza_donante = 7
  pelo = 8                                # draw del pelo del donante (rigido a la cabeza, con su material)
  [[traje.nativo]]
  op = "parches"                          # parches (p. ej. el kanji 亀 del gi de Yamcha) rigidos al pecho, sobre el gi
  donante = 445
  draws = [16, 15]
  [[traje.nativo]]
  op = "badman"                           # camisa BADMAN: camiseta del gi de un donante + capas (rosa, V blanca, rotulo)
  rotulo = "rotulo_badman.png"            # arte del autor del mod (no del juego)
  modelos_op = [0, 1, 2, 4]               # (opcional, en cualquier op) solo esas formas
Prueba: python trajes_nativos.py --prueba (comprueba la lectura de recetas y los errores, sin juego)."""
import collections
import os
import struct
import sys

import numpy as np
from PIL import Image

_AQUI = os.path.dirname(os.path.abspath(__file__))
for _p in (os.path.join(_AQUI, "cac"), _AQUI, os.path.join(_AQUI, "..", "awo_tools")):
    if _p not in sys.path:
        sys.path.insert(0, _p)

TINTA = (24, 18, 28)
OPS = ("cabeza_pelo", "parches", "accesorio", "badman")


def _vh():
    import vista_heroe as vh  # noqa: PLC0415
    return vh


def _draws(model):
    import injertar_pelo as ip  # noqa: PLC0415
    return np.array([d for d, _ in ip.triangulos_por_draw(model)])


# ------------------------------------------------------------------ cabeza y pelo de otro modelo del mismo personaje
def cabeza_pelo(hd, entry, donante, cabeza_host=None, cabeza_donante=None, pelo=None):
    """Krilin con pelo (327 + 328): la piel de la cabeza del donante (con boca y mandibula: va por injertar_ropa, con sus
    huesos) en lugar de la del anfitrion, y el pelo del donante rigido a la cabeza con su material propio."""
    import injertar_pelo as ip  # noqa: PLC0415
    import injertar_ropa as ir  # noqa: PLC0415
    import prenda_entera as pe  # noqa: PLC0415
    vh = _vh()
    db = bytes(entry(int(donante)))
    hm, dm = vh.mr.Model(hd), vh.mr.Model(db)
    dd_ = _draws(dm)
    if cabeza_host is not None and cabeza_donante is not None:
        hd_ = _draws(hm)
        th_ = hm.mats[hm.tri_mat[np.flatnonzero(hd_ == cabeza_host)[0]]]["tex"]
        td_ = dm.mats[dm.tri_mat[np.flatnonzero(dd_ == cabeza_donante)[0]]]["tex"]
        Hh, Wh = hm.tex[th_].shape[:2]
        Hd, Wd = dm.tex[td_].shape[:2]
        rgba_h = (np.clip(hm.tex[th_], 0, 1) * 255 + .5).astype(np.uint8).copy()
        pz, _ = pe.pieza(dm, hm, [int(i) for i in np.flatnonzero(dd_ == cabeza_donante)],
                         [dict(textura=td_, rect=[0, 0, Wd, Hd], destino=[0, 0, Wh, Hh])], (Hh, Wh), rgba_h)
        hd, _ = ir.injertar_ropa_multi(hd, hm, [dict(zona="cabeza", host=int(cabeza_host), quitar=(hd_ == cabeza_host),
                                                     rgba=rgba_h, **pz)])
        hm = vh.mr.Model(hd)
    if pelo is None:
        return hd
    Pd, Nd = dm.posed(vh.pose_de(dm))
    dh, hh = dm.bone("HEAD"), hm.bone("HEAD")
    if dh is None or hh is None:
        raise ValueError("cabeza_pelo: sin hueso HEAD")
    M = np.asarray(hm.worlds(vh.pose_de(hm)))[hh] @ np.linalg.inv(np.asarray(dm.worlds(vh.pose_de(dm)))[dh])
    Pp, Nn, UU, tt = [], [], [], []
    for i in np.flatnonzero(dd_ == int(pelo)):
        v = dm.tris[i]
        b0 = len(Pp)
        Pp += list(Pd[v] @ M[:3, :3].T + M[:3, 3])
        n = Nd[v] @ M[:3, :3].T
        Nn += list(n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9))
        UU += [tuple(dm.uv[k]) for k in v]
        tt.append((b0, b0 + 1, b0 + 2))
    if not tt:
        raise ValueError("cabeza_pelo: el donante %s no tiene el draw %s" % (donante, pelo))
    out, r = ip.injertar_nativo(hd, {"P": np.array(Pp), "N": np.array(Nn, float), "UV": np.array(UU, float), "tris": tt},
                                db, int(pelo))
    if out == hd:
        raise ValueError("cabeza_pelo: pelo no injertado (%s)" % r)
    return out


# ------------------------------------------------------------------ parches rigidos sobre el gi
def _naranja(px):
    mx, mn = px.max(-1), px.min(-1)
    return ((mx - mn) / np.maximum(mx, 1) > 0.5) & (px[..., 0] > px[..., 2] + 40)


def parches(hd, entry, donante, draws, holgura=0.02, radio=0.35):
    """Goku con el 亀 (parches del gi de Yamcha): cada parche entero, rigido al pecho (forma del donante a escala),
    apoyado sobre el gi del anfitrion (profundidad = el gi mas saliente en un radio + holgura), con la rampa del gi de
    ESTA forma y su fondo naranja al color del gi de esta forma (los SSJ llevan el gi en otra textura)."""
    import injertar_pelo as ip  # noqa: PLC0415
    import prenda_entera as pe  # noqa: PLC0415
    import trajes_pintados as tp  # noqa: PLC0415
    from scipy.spatial import cKDTree  # noqa: PLC0415
    vh = _vh()
    db = bytes(entry(int(donante)))
    host, donor = vh.mr.Model(hd), vh.mr.Model(db)
    Ph, _ = host.posed()
    Pd, Nd = donor.posed()
    hd_, dd_ = _draws(host), _draws(donor)
    hz = np.asarray(vh._zonas_pieza_b3(host))
    s = np.ptp(Ph[:, 1]) / np.ptp(Pd[:, 1])
    esc = np.ptp(Ph[:, 1]) / 18.0
    pecho = {n.split("_", 1)[-1]: i for i, n in enumerate(host.labels)}["CHEST"]
    torso = [i for i in range(len(host.tris)) if hz[i] == "torso"]
    sup = pe.superficie(host, torso)
    d_gi = collections.Counter(int(hd_[i]) for i in torso).most_common(1)[0][0]
    mat_gi = host.mats[host.tri_mat[np.flatnonzero(hd_ == d_gi)[0]]]
    rampa = int(mat_gi["shader"])
    g_px = tp.rgba(hd, int(mat_gi["tex"]))[..., :3].astype(float)
    cambios = {}
    if _naranja(g_px).any():
        c_gi = np.median(g_px[_naranja(g_px)], 0)
        for d in draws:
            t = int(donor.mats[donor.tri_mat[np.flatnonzero(dd_ == d)[0]]]["tex"])
            im = tp.rgba(db, t).copy()
            px = im[..., :3].astype(float)
            m_ = _naranja(px)
            if m_.any() and t not in cambios:
                px[m_] = np.clip(px[m_] * (c_gi / np.maximum(np.median(px[m_], 0), 1)), 0, 255)
                im[..., :3] = px.astype(np.uint8)
                cambios[t] = im
    if cambios:
        db = tp.escribir(db, cambios)
    out = hd
    for d in draws:
        tr = np.flatnonzero(dd_ == d)
        if not len(tr):
            raise ValueError("parches: el donante %s no tiene el draw %s" % (donante, d))
        vs = np.unique(donor.tris[tr])
        Pt, _, _ = pe.trasladar(donor, host, list(vs))
        P = Pt.mean(0) + (Pd[vs] - Pd[vs].mean(0)) * s
        zdir = np.sign(Nd[vs].mean(0)[2])
        sp = sup[0][np.sign(sup[1][:, 2]) == zdir]
        kd = cKDTree(sp[:, :2])
        r_ = radio * esc
        zs = np.array([(max if zdir > 0 else min)(sp[kd.query_ball_point(p, r_) or [kd.query(p)[1]], 2]) for p in P[:, :2]])
        P[:, 2] = zs + zdir * holgura * esc
        rm = {int(v): k for k, v in enumerate(vs)}
        Pp, Nn, UU, tt = [], [], [], []
        for i in tr:
            b0 = len(Pp)
            for v in donor.tris[i]:
                Pp.append(P[rm[int(v)]])
                Nn.append(Nd[v])
                UU.append(tuple(donor.uv[v]))
            tt.append((b0, b0 + 1, b0 + 2))
        ex = {"P": np.array(Pp), "N": np.array(Nn, float), "UV": np.array(UU, float), "tris": tt,
              "huesos": np.full(len(Pp), pecho)}
        nuevo, r = ip.injertar_nativo(out, ex, db, int(d), ramp_forzada=rampa)
        if nuevo == out:
            raise ValueError("parches: draw %s no injertado (%s)" % (d, r))
        out = nuevo
    return out


def accesorio(hd, entry, donante, draws, hueso="CHEST", escala=None, desplaza=(0, 0, 0), ramp_forzada=None, color=None):
    """Piezas de otro modelo (turbante, capa...) rigidas a un hueso del anfitrion (HEAD, CHEST...), con su material propio.
    `desplaza` = [x, y, z] en unidades de un cuerpo de 18 de alto (se escala a la altura del anfitrion).
    `color` = "#rrggbb" o [r, g, b] tiñe la pieza conservando su dibujo (turbante lila, capa azul...).
    Se llevan del marco del hueso del donante al del anfitrion y se escalan por la altura de ambos (o `escala`)."""
    import injertar_pelo as ip  # noqa: PLC0415
    vh = _vh()
    db = bytes(entry(int(donante)))
    hm, dm = vh.mr.Model(hd), vh.mr.Model(db)
    Ph, _ = hm.posed(vh.pose_de(hm))
    Pd, Nd = dm.posed(vh.pose_de(dm))
    if color is not None:
        import trajes_pintados as tp  # noqa: PLC0415
        dd_ = _draws(dm)
        cambios = {}
        for t in {dm.mats[dm.tri_mat[k]]["tex"] for d in draws for k in np.flatnonzero(dd_ == int(d))[:1]}:
            im = tp.rgba(db, t).copy()
            luz = im[..., :3].astype(float).max(-1)
            usada = luz[luz > 60]
            im[..., :3] = np.clip(luz / (np.percentile(usada, 80) if usada.size else 255), 0, 1.1)[..., None].dot(
                np.asarray(tp._color(color), float)[None]).clip(0, 255)
            cambios[t] = im
        db = tp.escribir(db, cambios)
        if ramp_forzada is None:                         # sin esto cada forma le pone su rampa y cambia el color
            ramp_forzada = tp._rampas_tipicas(hm)[0]
    s = float(escala) if escala else float(np.ptp(Ph[:, 1]) / np.ptp(Pd[:, 1]))
    dh, hh = dm.bone(hueso), hm.bone(hueso)
    if dh is None or hh is None:
        raise ValueError("accesorio: sin hueso %s" % hueso)
    Wd = np.asarray(dm.worlds(vh.pose_de(dm)))[dh]
    Wh = np.asarray(hm.worlds(vh.pose_de(hm)))[hh]
    Mi = np.linalg.inv(Wd)
    dz = np.asarray(desplaza, float) * (np.ptp(Ph[:, 1]) / 18.0)
    dd_ = _draws(dm)
    # los draws con el MISMO material (textura y rampa) van juntos en un solo injerto: la textura se copia una vez
    grupos = collections.OrderedDict()
    for d in draws:
        tr = np.flatnonzero(dd_ == int(d))
        if not len(tr):
            raise ValueError("accesorio: el donante %s no tiene el draw %s" % (donante, d))
        mt = dm.mats[dm.tri_mat[tr[0]]]
        grupos.setdefault((mt["tex"], mt["shader"]), []).append((int(d), tr))
    out = hd
    for lista in grupos.values():
        Pp, Nn, UU, tt = [], [], [], []
        for _d, tr in lista:
            for i in tr:
                v = dm.tris[i]
                b0 = len(Pp)
                loc = Pd[v] @ Mi[:3, :3].T + Mi[:3, 3]
                Pp += list(loc * s @ Wh[:3, :3].T + Wh[:3, 3] + dz)
                n = Nd[v] @ Mi[:3, :3].T @ Wh[:3, :3].T
                Nn += list(n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9))
                UU += [tuple(dm.uv[k]) for k in v]
                tt.append((b0, b0 + 1, b0 + 2))
        ex = {"P": np.array(Pp), "N": np.array(Nn, float), "UV": np.array(UU, float), "tris": tt}
        nuevo, r = ip.injertar_nativo(out, ex, db, lista[0][0], ramp_forzada=ramp_forzada)
        if nuevo == out:   # sin hueco para la textura entera: solo el trozo que usan las UV de la pieza
            tx = dm.tex[dm.mats[dm.tri_mat[lista[0][1][0]]]["tex"]]
            h_, w_ = tx.shape[:2]
            uv = ex["UV"]
            x0, x1 = int(np.floor(uv[:, 0].min() * w_ / 4)) - 1, int(np.ceil(uv[:, 0].max() * w_ / 4)) + 1
            y0, y1 = int(np.floor(uv[:, 1].min() * h_ / 4)) - 1, int(np.ceil(uv[:, 1].max() * h_ / 4)) + 1
            x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, w_ // 4), min(y1, h_ // 4)
            nuevo, r = ip.injertar_nativo(out, ex, db, lista[0][0], recorte=(x0, y0, x1 - x0, y1 - y0),
                                          ramp_forzada=ramp_forzada)
        if nuevo == out:
            raise ValueError("accesorio: draws %s no injertados (%s)" % ([x[0] for x in lista], r))
        out = nuevo
    return out


# ------------------------------------------------------------------ BADMAN (camisa rosa) sobre Vegeta
def _sin_munequeras(hd):
    """Las manos de Goku traen munequera azul: se pinta del color de piel (BADMAN va sin munequeras)."""
    import trajes_pintados as tp  # noqa: PLC0415
    vh = _vh()
    m = vh.mr.Model(hd)
    z_ = np.asarray(vh._zonas_pieza_b3(m))
    cambios = {}
    for t in {m.mats[m.tri_mat[i]]["tex"] for i in range(len(m.tris)) if z_[i] == "guantes"}:
        if t >= len(m.tex):
            continue
        img = tp.rgba(hd, t).copy()
        hsv = np.asarray(Image.fromarray(img[..., :3]).convert("HSV")).astype(float)
        hh = hsv[..., 0] / 256 * 360
        azul = (hh > 195) & (hh < 265) & (hsv[..., 1] > 70)
        if azul.any():
            v = img[..., :3].max(-1).astype(float)
            rel = np.clip(v / max(np.median(v[azul]), 1), 0.6, 1.1)[..., None]
            claro = (~azul) & (v > 150)
            base = np.median(img[..., :3][claro], axis=0) if claro.any() else np.array(tp.PIEL)
            img[..., :3][azul] = np.clip(base[None] * rel[azul], 0, 255).astype(np.uint8)
            img[..., :3][azul & (v < 60)] = TINTA
            cambios[t] = img
    return tp.escribir(hd, cambios) if cambios else hd


def _cana_pantalon(hd, rgb_pantalon):
    """la cana de la bota (y su vuelta) del color del pantalon: queda un zapato bajo."""
    import trajes_pintados as tp  # noqa: PLC0415
    vh = _vh()
    m = vh.mr.Model(hd)
    P_, N_ = m.posed()
    z_ = np.asarray(vh._zonas_pieza_b3(m))
    tb = collections.Counter(m.mats[m.tri_mat[i]]["tex"] for i in range(len(m.tris)) if z_[i] == "botas").most_common(1)[0][0]
    d_ = tp.texeles(m, tb, P_, N_)
    ys = d_["P"][:, 1]
    suelo = P_[:, 1].min()
    alto_pie = 0.9 * np.ptp(P_[:, 1]) / 18.0
    img = tp.rgba(hd, tb).copy()
    cana = ys > suelo + alto_pie
    r_, c_ = d_["ij"]
    o = img[r_[cana], c_[cana], :3].astype(float)
    lum = o.max(-1, keepdims=True) / max(np.median(o.max(-1)), 1)
    img[r_[cana], c_[cana], :3] = np.clip(np.asarray(rgb_pantalon)[None] * np.clip(lum, 0.55, 1.1), 0, 255).astype(np.uint8)
    borde = np.abs(ys - (suelo + alto_pie)) < 0.04 * np.ptp(P_[:, 1]) / 18.0
    img[r_[borde], c_[borde], :3] = TINTA
    return tp.escribir(hd, {tb: img})


def _holgura_piernas(hd, cuanto, abajo):
    """Pantalon holgado: los vertices de las piernas se separan de SU eje de pierna en horizontal."""
    vh = _vh()
    m = vh.mr.Model(hd)
    P_, _ = m.posed()
    W_ = np.asarray(m.worlds(), float)
    e_ = np.ptp(P_[:, 1]) / 18.0
    z_ = np.asarray(vh._zonas_pieza_b3(m))
    suelo = P_[:, 1].min()
    lab_ = {n.split("_", 1)[-1]: i for i, n in enumerate(m.labels)}
    vs = np.unique(m.tris[np.isin(z_, ["piernas", "botas"])])
    vs = vs[P_[vs, 1] > suelo + 0.9 * e_]
    zv = z_[[np.flatnonzero((m.tris == v).any(1))[0] for v in vs]]
    bota_v = zv == "botas"
    keep = P_[vs, 1] < 1.0 * e_
    vs, bota_v = vs[keep], bota_v[keep]
    Q = P_.copy()
    for lado, L in ((1, "L"), (-1, "R")):
        sel = np.sign(P_[vs, 0]) == lado
        ls = vs[sel]
        a = W_[lab_[L + "LEGROT"], :3, 3]
        b = W_[lab_[L + "FOOT1"], :3, 3]
        ax = (b - a) / np.linalg.norm(b - a)
        t = np.clip(((P_[ls] - a) @ ax) / np.linalg.norm(b - a), 0, 1)
        pie = a + np.outer(t * np.linalg.norm(b - a), ax)
        d = P_[ls] - pie
        d -= np.outer(d @ ax, ax)
        d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-6)
        s_ = (cuanto + abajo * t) * e_ * np.clip((t - 0.08) / 0.25, 0, 1)
        bo = bota_v[sel]
        dentro = np.clip(-d[:, 0] * lado, 0, 1)
        Q[ls[~bo]] += (d * (s_ * (1 - 0.75 * dentro))[:, None])[~bo]
        if bo.any() and (~bo).any():
            def rad(X, tt):
                c = X - (a + np.outer(tt * np.linalg.norm(b - a), ax))
                return np.linalg.norm(c - np.outer(c @ ax, ax), axis=1)
            tp_ = t[~bo]
            anillo = (~bo).nonzero()[0][tp_ >= np.percentile(tp_, 88)]
            ra = rad(Q[ls[anillo]], t[anillo])
            aa = np.arctan2(d[anillo][:, 2], d[anillo][:, 0])
            ib = bo.nonzero()[0]
            dif = np.abs((np.arctan2(d[ib][:, 2], d[ib][:, 0])[:, None] - aa[None, :] + np.pi) % (2 * np.pi) - np.pi)
            r0 = rad(P_[ls[ib]], t[ib])
            Q[ls[ib]] += d[ib] * np.maximum(ra[dif.argmin(1)] - r0, 0)[:, None]
    out_ = bytearray(hd)
    Wv = W_[m.vbone]
    for i in vs:
        loc = np.linalg.solve(Wv[i, :3, :3], Q[i] - Wv[i, :3, 3])
        struct.pack_into(">3f", out_, m.avb.vb0 + int(i) * 44, *loc)
    return bytes(out_)


def badman(hd, entry, rotulo, donante=264, draw=9, rosa=(250, 160, 230), amarillo=(246, 206, 70), holgura=0.12,
           bajo_camisa=0.25, manga=0.55, manga_cierre=0.35, txt_ancho=2.2, txt_bajo=1.3, v_punta=3.7, franja=64):
    """Camisa BADMAN (Vegeta, saga de Buu) con piezas nativas: la camiseta del gi del donante (Goku 264 draw 9) cosida
    sobre el torso, tenida de rosa conservando su sombreado; media manga a lo largo del brazo; faldon por fuera; espalda
    propia en una tira de la textura con el rotulo (`rotulo`: imagen RGB del autor); camiseta blanca en la V (el pecho
    nativo); pantalon nativo en amarillo y holgado, bota baja, manos sin munequera; tira y botones pintados."""
    import injertar_ropa as ir  # noqa: PLC0415
    import prenda_entera as pe  # noqa: PLC0415
    import trajes_pintados as tp  # noqa: PLC0415
    vh = _vh()
    BL, BLANCO, FRANJA = 16, (246, 246, 240), int(franja)
    host_b = hd
    host = vh.mr.Model(host_b)
    Ph, Nh = host.posed()
    hz = np.asarray(vh._zonas_pieza_b3(host))
    piel = vh._es_piel(host)
    draws = _draws(host)
    esc = np.ptp(Ph[:, 1]) / 18.0
    donor = vh.mr.Model(bytes(entry(int(donante))))
    d_draws = _draws(donor)
    idx = [int(i) for i in np.flatnonzero(d_draws == draw)]
    t_d = collections.Counter(donor.mats[donor.tri_mat[i]]["tex"] for i in idx).most_common(1)[0][0]

    def tex_zona(zona):
        c = collections.Counter(int(draws[i]) for i in range(len(host.tris)) if hz[i] == zona)
        for d_, _n in c.most_common():
            if ir.textura_exclusiva(host, list(draws), d_):
                return host.mats[host.tri_mat[list(draws).index(d_)]]["tex"], d_
        raise ValueError("badman: sin textura propia de %s" % zona)

    TEX_T, d_t = tex_zona("torso")
    TEX_P, d_p = tex_zona("piernas")
    Ht, Wt = host.tex[TEX_T].shape[:2]
    th, tw = donor.tex[t_d].shape[:2]
    rgba_t = (np.clip(host.tex[TEX_T], 0, 1) * 255 + .5).astype(np.uint8).copy()
    a_t = pe.alfa_tela(rgba_t)
    cuerpo = pe.superficie(host, [i for i in range(len(host.tris)) if draws[i] != d_t and hz[i] in ("torso", "piernas", "cara")])
    pz, _ = pe.pieza(donor, host, idx, [dict(textura=t_d, rect=[0, 0, tw, th], destino=[0, 0, Wt, Ht - FRANJA])], (Ht, Wt),
                     rgba_t, a_t, cuerpo, holgura * esc)
    W0 = np.asarray(host.worlds(), float)
    lab = {n.split("_", 1)[-1]: i for i, n in enumerate(host.labels)}
    y_pecho = W0[lab["CHEST"], 1, 3]
    y_bajo = pz["P"][:, 1].min()
    k = (y_pecho - bajo_camisa * esc) / max(y_pecho - y_bajo, 1e-6)
    for lado, L in ((1, "L"), (-1, "R")):   # media manga a lo largo del brazo, boca cerrada hacia el brazo
        S_, E_ = W0[lab[L + "ARM1"], :3, 3], W0[lab[L + "ARM2"], :3, 3]
        a_ = (E_ - S_) / np.linalg.norm(E_ - S_)
        lb_ = np.linalg.norm(E_ - S_)
        sel_ = np.sign(pz["P"][:, 0]) == lado
        t_ = (pz["P"][sel_] - S_) @ a_
        if t_.max() <= 0:
            continue
        k_m = manga * lb_ / t_.max()
        pz["P"][sel_] += np.outer(np.where(t_ > 0, t_ * (k_m - 1), 0.0), a_)
        Q_ = pz["P"][sel_]
        t2 = (Q_ - S_) @ a_
        rad = (Q_ - S_) - np.outer(t2, a_)
        cierre = 1 - manga_cierre * np.clip(t2 / max(t2.max(), 1e-6), 0, 1)
        pz["P"][sel_] = S_ + np.outer(t2, a_) + rad * cierre[:, None]
    abajo = pz["P"][:, 1] < y_pecho
    pz["P"][abajo, 1] = y_pecho - (y_pecho - pz["P"][abajo, 1]) * k
    pz["P"] = pe.por_fuera(pz["P"], pe.superficie(host, [i for i in range(len(host.tris)) if draws[i] != d_t and hz[i] in ("torso", "piernas")]),
                           holgura * esc + 0.15 * esc * (pz["P"][:, 1] < y_pecho - 1.0 * esc)[:, None].mean())
    # tenido rosa conservando el sombreado pintado y la tinta
    hsv = np.asarray(Image.fromarray(rgba_t[..., :3]).convert("HSV")).astype(float)
    h, s, v = hsv[..., 0] / 256 * 360, hsv[..., 1] / 255, hsv[..., 2] / 255
    tela = (s > 0.25) & (v > 0.18)
    tono = np.median(h[tela])
    tela &= np.abs((h - tono + 180) % 360 - 180) < 40
    rel = np.clip(v / max(np.percentile(v[tela], 80), 1e-3), 0.3, 1.1)[..., None]
    rgba_t[..., :3][tela] = np.clip(np.asarray(rosa, float)[None] * rel[tela], 0, 255).astype(np.uint8)
    # espalda propia en la tira libre, con el rotulo
    rot = np.asarray(rotulo)[..., :3]
    PP, TT = pz["P"], pz["tris"]
    fnz = np.cross(PP[TT[:, 1]] - PP[TT[:, 0]], PP[TT[:, 2]] - PP[TT[:, 0]])
    fnz = fnz[:, 2] / np.maximum(np.linalg.norm(fnz, axis=1), 1e-9)
    cen = PP[TT].mean(1)
    an = txt_ancho * esc
    al = an * rot.shape[0] / rot.shape[1]
    y_txt = PP[:, 1].max() - txt_bajo * esc
    mx, my = 0.9 * esc, 0.7 * esc
    bx0, bx1, by0, by1 = -an / 2 - mx, an / 2 + mx, y_txt - al - my, y_txt + my
    sel_b = (fnz < -0.2) & (cen[:, 0] > bx0) & (cen[:, 0] < bx1) & (cen[:, 1] > by0) & (cen[:, 1] < by1)
    espejo = -1.0

    def uv_b(p):
        return ((6 + (0.5 + espejo * p[0] / (bx1 - bx0)) * (Wt - BL - 12)) / Wt,
                ((Ht - FRANJA) + 4 + (by1 - p[1]) / (by1 - by0) * (FRANJA - 8)) / Ht)
    nuevos = {}
    for kk in np.flatnonzero(sel_b):
        for j in range(3):
            o = int(TT[kk, j])
            if o not in nuevos:
                nuevos[o] = len(pz["P"]) + len(nuevos)
            TT[kk, j] = nuevos[o]
    orden = sorted(nuevos, key=nuevos.get)
    pz["P"] = np.vstack([pz["P"], pz["P"][orden]])
    pz["N"] = np.vstack([pz["N"], pz["N"][orden]])
    pz["bones"] = np.concatenate([pz["bones"], pz["bones"][orden]])
    pz["UV"] = np.vstack([pz["UV"], np.array([uv_b(p) for p in pz["P"][len(pz["P"]) - len(orden):]])])
    pz["tris"] = TT
    rgba_t[Ht - FRANJA:, Wt - BL:, :3] = BLANCO
    fr_ = rgba_t[Ht - FRANJA:, :Wt - BL, :3]
    fr_[:] = rosa
    yy, xx = np.mgrid[0:FRANJA, 0:Wt - BL]
    Xw = ((xx - 6) / (Wt - BL - 12) - 0.5) / espejo * (bx1 - bx0)
    Yw = by1 - (yy - 4) / (FRANJA - 8) * (by1 - by0)
    dentro = (np.abs(Xw) < an / 2) & (Yw < y_txt) & (Yw > y_txt - al)
    uu = ((an / 2 - Xw) / an * (rot.shape[1] - 1)).astype(int).clip(0, rot.shape[1] - 1)
    vv = ((y_txt - Yw) / al * (rot.shape[0] - 1)).astype(int).clip(0, rot.shape[0] - 1)
    pxl = rot[vv, uu]
    fondo = (pxl[..., 0] > 235) & (pxl[..., 2] > 220) & (pxl[..., 1] < 205)
    fr_[dentro & ~fondo] = pxl[dentro & ~fondo]
    # camiseta blanca: el pecho nativo dentro de la V, un poco hacia dentro, al bloque blanco
    y_tip = v_punta * esc
    tee = [i for i in np.flatnonzero(draws == d_t)
           if Nh[host.tris[i]].mean(0)[2] > 0.1 and Ph[host.tris[i]].mean(0)[1] > y_tip - 0.4 * esc
           and abs(Ph[host.tris[i]].mean(0)[0]) < 1.6 * esc]
    tv = np.unique(host.tris[tee])
    rm = {int(x): kk for kk, x in enumerate(tv)}
    base = len(pz["P"])
    pz["P"] = np.vstack([pz["P"], Ph[tv] - Nh[tv] * 0.03 * esc])
    pz["N"] = np.vstack([pz["N"], Nh[tv]])
    pz["bones"] = np.concatenate([pz["bones"], host.vbone[tv]])
    pz["UV"] = np.vstack([pz["UV"], np.tile([(Wt - BL / 2) / Wt, (Ht - FRANJA + 6) / Ht], (len(tv), 1))])
    pz["tris"] = np.vstack([pz["tris"], np.array([[rm[int(x)] + base for x in host.tris[i]] for i in tee])])
    # fuera del anfitrion: su torso y la piel del brazo bajo la manga
    manga_x = np.abs(pz["P"][:, 0]).max()
    brazo = np.array([piel[i] and hz[i] == "torso" and draws[i] not in (d_t, d_p)
                      and np.abs(Ph[host.tris[i]][:, 0]).max() < manga_x - 0.25 * esc
                      and Ph[host.tris[i]][:, 1].min() < pz["P"][:, 1].max() - 0.6 * esc for i in range(len(host.tris))])
    out, _ = ir.injertar_ropa_multi(host_b, host, [dict(zona="camisa", host=d_t, quitar=(draws == d_t) | brazo, rgba=rgba_t, **pz)])
    # pantalon nativo en amarillo, holgado; bota baja; manos sin munequera
    rgba_p = tp.rgba(out, TEX_P).copy()
    hp = np.asarray(Image.fromarray(rgba_p[..., :3]).convert("HSV")).astype(float)
    az = (hp[..., 0] / 256 * 360 > 175) & (hp[..., 0] / 256 * 360 < 285) & (hp[..., 1] > 50)
    if az.any():
        relp = np.clip(hp[..., 2] / max(np.median(hp[..., 2][az]), 1), 0.35, 1.15)[..., None]
        rgba_p[..., :3][az] = np.clip(np.asarray(amarillo, float)[None] * relp[az], 0, 255).astype(np.uint8)
        out = tp.escribir(out, {TEX_P: rgba_p})
    out = _sin_munequeras(out)
    out = _cana_pantalon(out, amarillo)
    out = _holgura_piernas(out, 0.15, 0.25)
    # tira de botones y botones
    m3 = vh.mr.Model(out)
    P3, N3 = m3.posed()
    d = tp.texeles(m3, TEX_T, P3, N3)
    img = tp.rgba(out, TEX_T).copy()
    r_, c_ = d["ij"]
    X, Y, NZ = d["P"][:, 0], d["P"][:, 1], d["N"][:, 2]
    fr = NZ > 0.2
    y_hem = Y.min()
    tira = fr & (np.abs(X - 0.18 * esc) < 0.035 * esc) & (Y < y_tip) & (Y > y_hem + 0.15 * esc)
    img[r_[tira], c_[tira], :3] = TINTA
    for yb in np.linspace(y_tip - 0.55 * esc, y_hem + 0.6 * esc, 4):
        dd = np.hypot(X, Y - yb)
        anillo, punto = fr & (dd < 0.15 * esc), fr & (dd < 0.10 * esc)
        img[r_[anillo], c_[anillo], :3] = TINTA
        img[r_[punto], c_[punto], :3] = BLANCO
    return tp.escribir(out, {TEX_T: img})


# ------------------------------------------------------------------ receta
def validar(ops, carpeta=None):
    """Errores de una lista [[traje.nativo]] (lista vacia = valida)."""
    err = []
    if not isinstance(ops, list):
        return ["[[traje.nativo]] debe ser una lista de tablas"]
    for k, o in enumerate(ops):
        if not isinstance(o, dict) or o.get("op") not in OPS:
            err.append("operacion %d: op debe ser una de %s" % (k, ", ".join(OPS)))
            continue
        if o["op"] in ("cabeza_pelo", "parches", "accesorio") and not isinstance(o.get("donante"), int):
            err.append("operacion %d (%s): falta donante (modelo del juego)" % (k, o["op"]))
        if o["op"] in ("parches", "accesorio") and not (isinstance(o.get("draws"), list) and o["draws"]):
            err.append("operacion %d (parches): falta draws" % k)
        if o["op"] == "badman":
            f = o.get("rotulo")
            if not isinstance(f, str) or os.path.isabs(f) or ".." in f.replace("\\", "/").split("/"):
                err.append("operacion %d (badman): rotulo debe ser un archivo del mod" % k)
            elif carpeta is not None and not os.path.isfile(os.path.join(carpeta, f)):
                err.append("operacion %d (badman): no existe %s" % (k, f))
    return err


def aplicar(hd, ops, entry, carpeta, n_mod=None):
    """Aplica las operaciones [[traje.nativo]] a los bytes del modelo nativo de una forma; `entry(fid)` lee el data_cmn del
    jugador. Devuelve (bytes, [descripciones])."""
    err = validar(ops, carpeta)
    if err:
        raise ValueError("; ".join(err))
    hechas = []
    for o in ops:
        if n_mod is not None and "modelos_op" in o and n_mod not in o["modelos_op"]:
            continue
        p = {k: v for k, v in o.items() if k not in ("op", "modelos_op")}
        if o["op"] == "cabeza_pelo":
            hd = cabeza_pelo(hd, entry, **p)
        elif o["op"] == "parches":
            hd = parches(hd, entry, **p)
        elif o["op"] == "accesorio":
            hd = accesorio(hd, entry, **p)
        else:
            p["rotulo"] = np.asarray(Image.open(os.path.join(carpeta, p["rotulo"])).convert("RGB"))
            hd = badman(hd, entry, **p)
        hechas.append("%s%s" % (o["op"], " (juego:%s)" % o["donante"] if "donante" in o else ""))
    return hd, hechas


def _prueba():
    assert validar([]) == []
    assert validar([{"op": "parches", "donante": 445, "draws": [16, 15]}]) == []
    assert validar([{"op": "nada"}]) and validar({"op": "parches"})
    assert validar([{"op": "parches", "donante": 445}]) and validar([{"op": "accesorio", "donante": 352}])
    assert validar([{"op": "accesorio", "donante": 352, "draws": [8]}]) == []
    assert validar([{"op": "badman", "rotulo": "../x.png"}]) and validar([{"op": "badman", "rotulo": "C:/x.png"}])
    print("trajes_nativos: prueba OK")


if __name__ == "__main__" and "--prueba" in sys.argv:
    _prueba()
