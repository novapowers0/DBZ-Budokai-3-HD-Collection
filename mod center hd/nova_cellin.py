"""Cellin (Budokai 1) desde el Cell Jr. NATIVO de B3 HD (160): sin nariz, repintado, cupula con puntos y 亀.
UV y huesos nativos (solo mueve la punta de la nariz). Lo llama nova_recetas.py con las rutas lib y awo_tools puestas."""
import io
import struct

import numpy as np
from PIL import Image

import colores
import model_render as mr
from scipy.ndimage import binary_dilation, binary_opening
import injertar_pelo as ip
from texture_b3 import encode_dxt3

PIEL = (242, 198, 152)


def _tex(b, itex):
    o, dl = colores._azt_texturas(bytes(b))[itex]
    return o, dl, np.array(Image.open(io.BytesIO(bytes(b[o:o + dl]))).convert("RGBA"))


def _pon(b, itex, img):
    o, dl, _ = _tex(b, itex)
    data = bytes(b[o:o + 128]) + encode_dxt3(img)
    assert len(data) <= dl, itex
    b[o:o + len(data)] = data


def _hsv(rgb):
    x = rgb.astype(float) / 255
    mx, mn = x.max(-1), x.min(-1)
    d = mx - mn
    r, g, bl = x[..., 0], x[..., 1], x[..., 2]
    h = np.zeros_like(mx)
    n = d > 1e-6
    for cond, val in ((mx == bl, (r - g) / np.maximum(d, 1e-6) + 4), (mx == g, (bl - r) / np.maximum(d, 1e-6) + 2),
                      (mx == r, ((g - bl) / np.maximum(d, 1e-6)) % 6)):
        h[cond & n] = val[cond & n]
    return h * 60, np.where(mx > 0, d / np.maximum(mx, 1e-6), 0), mx


def _tono(img, mascara, color, v_ref):
    """Pinta `color` conservando la luz relativa (tinta y antialias) del original."""
    v = img[..., :3].max(-1).astype(float) / 255
    img[mascara, :3] = np.clip(np.asarray(color, float) * np.minimum(v[mascara] / v_ref, 1.08)[:, None], 0, 255)


def cara(img, filas):
    h, s, v = _hsv(img[..., :3].copy())
    azul = (h > 195) & (h < 232) & (s > 0.05) & (s < 0.3) & (v > 0.25)
    morado = (h > 248) & (h < 300) & (s > 0.3) & (v > 0.2)
    iris = (h > 300) & (h < 350) & (s > 0.08) & (s < 0.45) & (v > 0.35)
    amarillo = (h > 40) & (h < 65) & (s > 0.4)
    marino = (h > 215) & (h < 250) & (s > 0.55) & (v < 0.45)
    _tono(img, azul, PIEL, 0.957)
    _tono(img, morado, PIEL, 0.58)
    _tono(img, iris, (176, 122, 214), 0.757)
    _tono(img, amarillo, (248, 214, 38), 0.882)
    _tono(img, marino, (62, 32, 100), 0.33)
    # mejillas bajo los ojos (`filas`): fuera la tinta que separaba el morado de la piel y sus restos
    zona = np.zeros(h.shape, bool)
    for y0, y1 in filas:
        zona[y0:y1, 22:150] = True
    zona[:, 74:96] = False                                      # nariz y boca
    zona &= binary_dilation(morado | azul, iterations=3) & ~binary_dilation(binary_opening(amarillo, np.ones((3, 3))), iterations=2)
    zona &= ~binary_dilation((s < 0.05) & (v > 0.8), iterations=2)     # blanco del ojo y su trazo
    img[zona, :3] = PIEL
    for y0, y1 in filas:                                        # motas lila sueltas junto al ojo
        z = img[y0:y1, 22:150]
        hz, sz, vz = _hsv(z[..., :3].copy())
        z[(hz > 240) & (hz < 350) & (sz > 0.08) & (vz > 0.5), :3] = PIEL
    if filas[0][0] == 72:                                       # brillo gris de la barbilla nativa (solo la cara principal)
        z = img[108:118, 70:100]
        _, sz, vz = _hsv(z[..., :3].copy())
        z[(sz < 0.2) & (vz > 0.2) & (vz < 0.93), :3] = PIEL


def sin_trazo_nariz(img, y0):
    """Borra la «U» de la nariz (trazo oscuro pequeno entre los ojos y la boca)."""
    z = img[y0:y0 + 15, 76:94, :3]
    z[z.max(-1) < 225] = PIEL


def manos(img):
    h, s, v = _hsv(img[..., :3].copy())
    _tono(img, (h > 195) & (h < 232) & (s > 0.05) & (s < 0.3) & (v > 0.25), PIEL, 0.957)
    _tono(img, (h > 215) & (h < 250) & (s > 0.4), (26, 20, 30), 0.33)


def por_luz(img, puntos):
    x = img[..., :3].astype(float)
    lum = x @ (0.3, 0.59, 0.11)
    xs = [p[0] for p in puntos]
    for c in range(3):
        img[..., c] = np.interp(lum, xs, [p[1][c] for p in puntos])


def bandas_y_pies(img):
    h, s, v = _hsv(img[..., :3].copy())
    amarillo = (h > 35) & (h < 65) & (s > 0.4)
    marino = (h > 215) & (h < 248) & (s > 0.55)
    morado = (h >= 248) & (h < 330) & (s > 0.2)
    gris = (s <= 0.12) & (v > 0.2) & (v < 0.45)
    _tono(img, amarillo, (158, 134, 62), 0.882)
    _tono(img, marino, (62, 34, 98), 0.33)
    _tono(img, morado, (104, 62, 140), 0.48)
    _tono(img, gris, (84, 58, 112), 0.34)


def rampa_piel(img):
    """Sombra calida (la rampa resta): oscuro, medio y luz, mismos cortes que la nativa."""
    fila = img[0, :, 0].astype(int)
    out = np.zeros((len(fila), 3))
    out[fila >= 70] = (42, 80, 96)
    out[(fila >= 25) & (fila < 70)] = (28, 56, 70)
    img[..., :3] = out[None]


def nariz(b, m):
    n = 0
    for k in [0] + list(range(11, 17)):
        a = m if k == 0 else mr.Model(bytes(b), awg=k)
        p = a.pos
        for v in np.flatnonzero((np.abs(p[:, 0]) < 0.03) & (p[:, 1] > 0.0) & (p[:, 1] < 0.1) & (p[:, 2] > 1.45)):
            o = a.avb.vb0 + 44 * int(v)
            struct.pack_into(">f", b, o + 8, 1.385)
            struct.pack_into(">3f", b, o + 20, 0.0, 0.0, 1.0)
            n += 1
    return n


def cupula(b):
    """El draw del domo pasa del reflejo (no admite pintura) al material 4 (tex7, rampa lisa) con uv propias en un hueco."""
    m = mr.Model(bytes(b))
    P, _ = m.posed()
    tris = [t for d, t in ip.triangulos_por_draw(m) if d == 4]
    vs = sorted({v for t in tris for v in t})
    d = P[vs] - (0, 5.6, 0)
    phi = np.arccos(np.clip(d[:, 1] / np.linalg.norm(d, axis=1), -1, 1))
    th = np.arctan2(d[:, 0], d[:, 2])
    rho = phi / phi.max()
    uv = np.c_[146 + (0.5 + 0.5 * rho * np.sin(th)) * 106, 146 + (0.5 + 0.5 * rho * np.cos(th)) * 106] / 256
    for v, q in zip(vs, uv):
        struct.pack_into(">2f", b, m.avb.vb0 + 44 * int(v) + 36, *q)
    dr = m.table.draws[4]
    viejo = struct.unpack_from(">I", b, dr["abs"] + 0x24)[0]
    struct.pack_into(">I", b, dr["abs"] + 0x24, (4 << 16) | (viejo & 0xFFFF))
    _, _, img = _tex(b, 7)
    zona = img[141:, 141:]
    zona[..., :3] = (86, 50, 128)
    idx = {v: k for k, v in enumerate(vs)}
    pos, paso = {}, {}
    puntos = [(x, y) for x in (-0.2, 0.2) for y in (6.12, 6.42, 6.72)]
    for t in tris:
        q = uv[[idx[v] for v in t]] * 256
        T = np.array([q[1] - q[0], q[2] - q[0]]).T
        if abs(np.linalg.det(T)) < 1e-9:
            continue
        x0, y0 = np.floor(q.min(0)).astype(int)
        x1, y1 = np.ceil(q.max(0)).astype(int)
        X, Y = np.meshgrid(np.arange(x0, x1 + 1), np.arange(y0, y1 + 1))
        l = np.linalg.solve(T, np.c_[X.ravel() + 0.5 - q[0, 0], Y.ravel() + 0.5 - q[0, 1]].T).T
        dentro = (l[:, 0] >= -0.05) & (l[:, 1] >= -0.05) & (l.sum(1) <= 1.05)
        if not dentro.any():
            continue
        l, X, Y = l[dentro], X.ravel()[dentro], Y.ravel()[dentro]
        A = P[list(t)]
        W = A[0] + l[:, :1] * (A[1] - A[0]) + l[:, 1:] * (A[2] - A[0])
        for k, (x, y) in enumerate(zip(X, Y)):
            pos[(x, y)] = W[k]
            paso[(x, y)] = (A[1] - A[0], A[2] - A[0], np.linalg.inv(T))
    # color por texel con 4x4 muestras (bordes suaves)
    sub = (np.arange(4) + 0.5) / 4 - 0.5
    for (x, y), w0 in pos.items():
        e1, e2, Ti = paso[(x, y)]
        d_ = np.array([(sx, sy) for sx in sub for sy in sub]) @ Ti.T
        W = w0 + d_[:, :1] * e1 + d_[:, 1:] * e2
        front = W[:, 2] > 0.2
        brillo = front & (((W[:, 0] + 0.52) / 0.1) ** 2 + ((W[:, 1] - 6.5) / 0.36) ** 2 < 1)
        punto = front & np.any([np.hypot(W[:, 0] - px, W[:, 1] - py) < 0.08 for px, py in puntos], axis=0)
        col = np.tile(img[y, x, :3].astype(float), (16, 1))
        col[brillo] = (128, 90, 172)
        col[punto] = (226, 204, 240)
        img[y, x, :3] = col.mean(0)
    _pon(b, 7, img)


def tortuga(hd, donante, centro=(0.70, 3.14), radio=0.31):
    """Disco con el 亀 del gi de Yamcha (solo el circulo de su textura) pegado al pectoral izquierdo (+x)."""
    m = mr.Model(hd)
    P, N = m.posed()
    T = m.tris
    A, B, C = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]

    def frente(x, y):
        e1, e2 = (B - A)[:, :2], (C - A)[:, :2]
        det = e1[:, 0] * e2[:, 1] - e1[:, 1] * e2[:, 0]
        ok = np.abs(det) > 1e-9
        w = np.array([x, y]) - A[:, :2]
        l1 = (w[:, 0] * e2[:, 1] - w[:, 1] * e2[:, 0]) / np.where(ok, det, 1)
        l2 = (e1[:, 0] * w[:, 1] - e1[:, 1] * w[:, 0]) / np.where(ok, det, 1)
        ok &= (l1 >= -1e-6) & (l2 >= -1e-6) & (l1 + l2 <= 1 + 1e-6)
        z = A[:, 2] + l1 * (B - A)[:, 2] + l2 * (C - A)[:, 2]
        k = np.flatnonzero(ok)
        k = k[np.argmax(z[k])]
        n = (1 - l1[k] - l2[k]) * N[T[k, 0]] + l1[k] * N[T[k, 1]] + l2[k] * N[T[k, 2]]
        return z[k], n / np.linalg.norm(n)

    seg, anillos = 16, (0.34, 0.67, 1.0)
    pts = [(0.0, 0.0)] + [(r * np.cos(a), r * np.sin(a)) for r in anillos for a in np.linspace(0, 2 * np.pi, seg, endpoint=False)]
    Pv, Nv, UV = [], [], []
    for dx, dy in pts:
        z, n = frente(centro[0] + dx * radio, centro[1] + dy * radio)
        Pv.append((centro[0] + dx * radio, centro[1] + dy * radio, z + 0.035))
        Nv.append(n)
        UV.append((0.5 + dx * 0.182, 0.5 - dy * 0.182))
    tris = [(0, 1 + i, 1 + (i + 1) % seg) for i in range(seg)]
    for r in range(len(anillos) - 1):
        a0, a1 = 1 + r * seg, 1 + (r + 1) * seg
        for i in range(seg):
            j = (i + 1) % seg
            tris += [(a0 + i, a1 + i, a1 + j), (a0 + i, a1 + j, a0 + j)]
    pecho = {n.split("_", 1)[-1]: i for i, n in enumerate(m.labels)}["CHEST"]
    ex = {"P": np.array(Pv), "N": np.array(Nv), "UV": np.array(UV), "tris": tris, "huesos": np.full(len(Pv), pecho)}
    out, r = ip.injertar_nativo(hd, ex, donante, 15, ramp_forzada=int(m.mats[4]["shader"]), recorte=(8, 8, 16, 16))
    assert out != hd, r
    return out


def cellin(hd, donante):
    b = bytearray(hd)
    m = mr.Model(bytes(b))
    print("nariz: vertices movidos", nariz(b, m))
    marcos = ((52, 84), (136, 168), (220, 252))
    for i, y0, filas in ((0, (79,), ((72, 116),)), (9, (60, 144, 228), marcos), (10, (60, 144, 228), marcos)):
        _, _, img = _tex(b, i)
        cara(img, filas)
        for y in y0:
            sin_trazo_nariz(img, y)
        _pon(b, i, img)
    for i, f in ((8, manos), (7, bandas_y_pies), (1, rampa_piel),
                 (3, lambda g: por_luz(g, [(0, (0, 0, 0)), (90, (46, 22, 40)), (112, (172, 86, 16)),
                                           (166, (228, 126, 26)), (255, (255, 196, 112))])),
                 (5, lambda g: por_luz(g, [(0, (0, 0, 0)), (46, (54, 28, 86)), (82, (84, 50, 124)), (100, (104, 68, 144)),
                                           (175, (168, 142, 206)), (255, (232, 222, 248))]))):
        _, _, img = _tex(b, i)
        f(img)
        _pon(b, i, img)
    cupula(b)
    return tortuga(bytes(b), donante)
