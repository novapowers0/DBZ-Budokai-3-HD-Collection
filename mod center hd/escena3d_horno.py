#!/usr/bin/env python3
"""escena3d_horno.py - decorado de una escena 3D del modo Héroe, sacado del escenario nativo de data_cmn del jugador.

Lee campanas/escenas3d.toml, coge la zona y las partes del escenario, quita lo que la cámara no ve nunca, parte los
triángulos cercanos (la interfaz pinta las texturas sin perspectiva) y escribe esc_<clave>.sk (HMS3, un solo hueso).
Uso: python escena3d_horno.py --clave ginyu_saga --salida <carpeta> [--us <carpeta us>]   (--clave todas: todas)
     python escena3d_horno.py --prueba
"""
import argparse
import functools
import glob
import os
import struct
import sys
import tempfile
import tomllib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, "cac"), HERE, os.path.join(HERE, "studio"), os.path.join(HERE, "..", "awo_tools")]
import numpy as np  # noqa: E402

DATOS = os.path.join(HERE, "campanas", "escenas3d.toml")
PASO = 0.30      # arista máxima de un triángulo, en proporción a su distancia a la cámara
TOPE = 14000     # triángulos: con las figuras debe caber en una lista de dibujo por tandas


def modelos(b):
    """(zona, parte, Model) de un escenario: #ZDD con objetos (zonas) de varias submallas #AWO y un #AZT por zona."""
    import model_render as mr
    z = b[b.find(b"#ZDD"):]
    u = lambda o: struct.unpack_from(">I", z, o)[0]
    lista = u(0x20)
    for i in range(u(4)):
        ob = u(lista + 4 * i)
        azt, n, a = u(ob + 0xA4), u(ob + 0x90), u(ob + 0xA8)
        for k in range(n):
            w = u(u(a + 4 * k) + 8)
            if not w or z[w:w + 4] != b"#AWO":
                continue
            fin = min([x for x in (z.find(q, w + 4) for q in (b"#AZT", b"#ACM", b"#ACC", b"#ACL", b"#AWO")) if x > 0] + [lista])
            yield i, k, mr.Model(bytes(0x40) + z[w:fin] + z[azt:], awg=0)


def textura(m, mat):
    """Textura del decorado con su transparencia: solo los materiales translúcidos (0x80000000) y de recorte (0x1000)."""
    t = np.asarray(m.tex[mat["tex"]], np.float32) if 0 <= mat["tex"] < len(m.tex) else np.ones((4, 4, 4), np.float32)
    if t.max() > 1.5:
        t = t / 255.0
    t = t.copy()
    if not mat["flags"][0] & 0x80001000:
        t[..., 3] = 1
    return t


def camaras(e, n=5):
    for t in np.linspace(0, 1, n):
        yield [np.array(e[c + "0"], float) * (1 - t) + np.array(e.get(c + "1", e[c + "0"]), float) * t for c in ("ojo", "mira")]


def ejes(ojo, mira):
    f = mira - ojo
    f /= np.linalg.norm(f)
    r = np.cross(f, [0, 1, 0])
    r /= np.linalg.norm(r)
    return np.stack([r, np.cross(r, f), f], 1)


def visibles(P, e):
    """Triángulos (n,3,3) que tocan el cono de alguna posición de la cámara, con margen."""
    ty = np.tan(np.radians(e.get("fov", 40)) / 2) * 1.12
    tx = ty * 16 / 9
    ve = np.zeros(len(P), bool)
    for ojo, mira in camaras(e):
        q = (P - ojo) @ ejes(ojo, mira)
        x, y, z = q[..., 0], q[..., 1], q[..., 2]
        fuera = (z < 1).all(1) | (x > z * tx).all(1) | (x < -z * tx).all(1) | (y > z * ty).all(1) | (y < -z * ty).all(1)
        ve |= ~fuera
    return ve


def partir(T, paso, ojos):
    """T (n,3,8: pos, color, uv). Parte las aristas largas para su distancia. La regla mira solo la arista: sin grietas."""
    for _ in range(9):
        P = T[..., :3]
        a, b = P, np.roll(P, -1, 1)              # aristas 01, 12, 20
        medio = (a + b) / 2
        d = np.min([np.linalg.norm(medio - o, axis=2) for o in ojos], 0)
        largo = np.linalg.norm(a - b, axis=2)
        corta = largo > np.maximum(d * paso, 4.0)
        n = corta.sum(1)
        if not n.any():
            break
        sale = [T[n == 0]]
        M = (T + np.roll(T, -1, 1)) / 2           # medios de 01, 12, 20
        for giro in range(3):                     # una arista cortada: dos trozos
            s = (n == 1) & corta[:, giro]
            i, j, k = giro, (giro + 1) % 3, (giro + 2) % 3
            sale += [np.stack([T[s, i], M[s, i], T[s, k]], 1), np.stack([M[s, i], T[s, j], T[s, k]], 1)]
            s = (n == 2) & ~corta[:, giro]        # dos cortadas (todas menos `giro`): tres trozos
            sale += [np.stack([T[s, k], M[s, k], M[s, j]], 1), np.stack([M[s, k], T[s, i], M[s, j]], 1),
                     np.stack([T[s, i], T[s, j], M[s, j]], 1)]
        s = n == 3
        sale += [np.stack([T[s, 0], M[s, 0], M[s, 2]], 1), np.stack([M[s, 0], T[s, 1], M[s, 1]], 1),
                 np.stack([M[s, 2], M[s, 1], T[s, 2]], 1), np.stack([M[s, 0], M[s, 1], M[s, 2]], 1)]
        T = np.concatenate(sale)
    return T


def decorado(b, e):
    """([(textura rgba, triángulos n,3,8)]) del escenario `b` para la escena `e`."""
    zona, partes = int(e.get("zona", 0)), e.get("partes")
    grupos = {}
    for i, k, m in modelos(b):
        if i != zona or (partes and k not in partes) or not len(m.tris):
            continue
        P, _n = m.posed()
        if e.get("gira") or e.get("centro"):   # el decorado se gira y se centra; la cámara y las figuras, siempre de frente
            g = np.radians(e.get("gira", 0))
            G = np.array([[np.cos(g), 0, np.sin(g)], [0, 1, 0], [-np.sin(g), 0, np.cos(g)]])
            P = (P - np.array(e.get("centro", [0, 0, 0]), float)) @ G
        # La luz del escenario (cielo, sombras pintadas) va en el color ARGB de cada vértice: viaja en el sitio de la normal.
        c = np.asarray(m.avb.window_struct()["marker"], np.uint32)
        C = np.stack([c >> 16 & 255, c >> 8 & 255, c & 255], 1) / 255.0
        V = np.concatenate([P, C, m.uv], 1)[m.tris].astype(np.float32)
        mats = np.asarray(m.tri_mat)
        ve = visibles(V[..., :3], e)
        for mi in np.unique(mats[ve]):
            if int(mi) in e.get("sin_material", {}).get(str(k), []):
                continue
            t = textura(m, m.mats[mi])
            if not 0 <= m.mats[mi]["tex"] < len(m.tex):   # color liso: el del material y la transparencia de sus vértices
                t[..., :3] *= m.mats[mi]["diffuse"]
                t[..., 3] = (c >> 24)[m.tris[mats == mi]].mean() / 255.0
            grupos[(k, int(mi))] = (t, V[ve & (mats == mi)])
    ojos = [c[0] for c in camaras(e, 3)]
    paso = PASO
    while True:
        sale = []
        for t, T in grupos.values():
            T = partir(T, paso, ojos)
            sale.append((t, T[visibles(T[..., :3], e)]))
        if sum(len(T) for _, T in sale) <= TOPE or paso > 2:
            return sale
        paso *= 1.25


def escribir(path, grupos):
    tris = sum(len(T) for _, T in grupos)
    out = bytearray(b"HMS3" + struct.pack("<IIIf", len(grupos), tris, 1, 1.0))
    for t, _ in grupos:
        im = (np.clip(t, 0, 1) * 255 + .5).astype(np.uint8)
        out += struct.pack("<II", im.shape[1], im.shape[0]) + im.tobytes()
    out += struct.pack("<i", -1) + b"ESC".ljust(24, b"\0") + struct.pack("<12f", 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0)
    out += struct.pack("<I9f", 0, 1, 0, 0, 0, 1, 0, 0, 0, 1)
    tipo = np.dtype([("v", [("f", "<f4", 8), ("h", "<u4")], 3), ("tex", "<i4"), ("fl", "<u4")])
    for i, (_, T) in enumerate(grupos):
        r = np.zeros(len(T), tipo)
        r["v"]["f"], r["tex"] = T, i
        out += r.tobytes()
    out += struct.pack("<I", 0) + b"LIP1" + struct.pack("<II", 0, 0)
    with open(path + ".tmp", "wb") as fh:
        fh.write(out)
    os.replace(path + ".tmp", path)
    return tris


@functools.lru_cache(None)
def escenas():
    """{clave: escena} de campanas/escenas3d.toml y de los mods What-If (mods/whatif_x/escenas3d.toml)."""
    todas = {}
    for ruta in [DATOS] + sorted(glob.glob(os.path.join(HERE, "..", "mods", "whatif_*", "escenas3d.toml"))):
        if os.path.isfile(ruta):
            with open(ruta, "rb") as fh:
                todas.update({k: v for k, v in tomllib.load(fh).items() if isinstance(v, dict) and "escenario" in v})
    return todas


def lienzo(grupos, e, W=960, H=540):
    """El decorado visto desde el principio de la escena: matriz (H,W,3) de 0 a 1."""
    ojo, mira = next(camaras(e))
    img, zb = np.zeros((H, W, 3), np.float32), np.full((H, W), 1e9, np.float32)
    foco = H / 2 / np.tan(np.radians(e.get("fov", 40)) / 2)
    R = ejes(ojo, mira)
    for t, T in sorted(grupos, key=lambda g: g[0][..., 3].min() < 1):   # lo translúcido, al final
        q = (T[..., :3] - ojo) @ R
        ok = (q[..., 2] > .5).all(1)      # ponytail: sin recorte contra la cámara; los triángulos cercanos ya vienen partidos
        q, uv, co = q[ok], T[ok][..., 6:8], T[ok][..., 3:6]
        iz = 1 / q[..., 2]
        x, y = W / 2 + q[..., 0] * foco * iz, H / 2 - q[..., 1] * foco * iz
        x0, x1 = np.floor(x.min(1)).clip(0, W).astype(int), np.ceil(x.max(1)).clip(0, W).astype(int)
        y0, y1 = np.floor(y.min(1)).clip(0, H).astype(int), np.ceil(y.max(1)).clip(0, H).astype(int)
        area = (x[:, 1] - x[:, 0]) * (y[:, 2] - y[:, 0]) - (x[:, 2] - x[:, 0]) * (y[:, 1] - y[:, 0])
        for i in np.flatnonzero((x1 > x0) & (y1 > y0) & (abs(area) > 1e-3)):
            Y, X = np.mgrid[y0[i]:y1[i], x0[i]:x1[i]] + .5
            b = ((x[i, 1] - X) * (y[i, 2] - Y) - (x[i, 2] - X) * (y[i, 1] - Y)) / area[i]
            c = ((x[i, 2] - X) * (y[i, 0] - Y) - (x[i, 0] - X) * (y[i, 2] - Y)) / area[i]
            w = np.stack([b, c, 1 - b - c], -1)
            z = 1 / np.maximum(w @ iz[i], 1e-6)
            u = (w * iz[i]) @ uv[i] * z[..., None]
            px = t[(u[..., 1] * t.shape[0]).astype(int) % t.shape[0], (u[..., 0] * t.shape[1]).astype(int) % t.shape[1]]
            zo = np.s_[y0[i]:y1[i], x0[i]:x1[i]]
            m = (w > -1e-4).all(-1) & (z < zb[zo])
            a = (px[..., 3:] * m[..., None])
            img[zo] = img[zo] * (1 - a) + px[..., :3] * ((w * iz[i]) @ co[i] * z[..., None]) * a
            zb[zo] = np.where(m & (px[..., 3] > .5), z, zb[zo])
    return img * np.array(e.get("tinte", [1, 1, 1]), np.float32)[:3]


def fondo(clave, us=None):
    """Imagen 1920x680 del escenario de la escena, sin personajes: lo que se ve mientras carga o si algo falta (campana.py)."""
    from PIL import Image
    carpeta = os.path.join(HERE, "..", "ingame_ui")
    guardada = os.path.join(carpeta, "heroe_escena3d", clave + ".png")
    if not clave.startswith("whatif_") and os.path.isfile(guardada) and os.path.getmtime(guardada) > os.path.getmtime(DATOS):
        return Image.open(guardada).convert("RGB")
    import vista_heroe as vh
    e = escenas()[clave]
    e = {**(e.get("planos") or [{}])[0], **e}   # con cortes, la vista del primer encuadre
    with tempfile.TemporaryDirectory(prefix="escena3d_") as work:
        b = vh.rb.Afs(os.path.join(vh.rb.us_dir(us), "data_cmn.afs"), work).entry(int(e["escenario"]))
    im = Image.fromarray((lienzo(decorado(b, e), e).clip(0, 1) * 255).astype(np.uint8)).resize((1920, 1080), Image.LANCZOS).crop((0, 120, 1920, 800))
    if os.path.isdir(carpeta) and not clave.startswith("whatif_"):   # las tres historias del héroe usan los mismos fondos
        os.makedirs(os.path.dirname(guardada), exist_ok=True)
        im.save(guardada)
    return im


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--clave")
    ap.add_argument("--salida")
    ap.add_argument("--us")
    ap.add_argument("--juego")
    ap.add_argument("--prueba", action="store_true")
    a = ap.parse_args()
    if a.prueba:
        return prueba()
    import vista_heroe as vh
    todas = escenas()
    claves = list(todas) if a.clave == "todas" else [a.clave]
    os.makedirs(a.salida, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="escena3d_") as work:
        afs = vh.rb.Afs(os.path.join(vh.rb.us_dir(a.us), "data_cmn.afs"), work)
        for c in claves:
            e = todas[c]
            planos = e.get("planos")
            if planos:
                # El decorado de reserva usa el primer plano, como el dibujante del juego.
                plano = planos[0]
                e = {**e, "ojo0": plano["ojo0"], "mira0": plano["mira0"],
                     "ojo1": plano.get("ojo1", plano["ojo0"]),
                     "mira1": plano.get("mira1", plano["mira0"]),
                     "fov": min(120.0, max(5.0, plano.get("fov", 36.0)))}
            g = decorado(afs.entry(int(e["escenario"])), e)
            n = escribir(os.path.join(a.salida, "esc_%s.sk" % c), g)
            print("escena3d: %s: %d triángulos, %d texturas" % (c, n, len(g)))
            if not n:
                return 3
    return 0


def prueba():
    """Partir no abre grietas (misma área y aristas compartidas partidas igual) y respeta el paso."""
    T = np.zeros((2, 3, 8), np.float32)
    T[0, :, :3] = [[0, 0, 0], [200, 0, 0], [0, 0, 200]]
    T[1, :, :3] = [[200, 0, 0], [200, 0, 200], [0, 0, 200]]
    ojo = np.array([20., 10., 20.])
    S = partir(T, .3, [ojo])
    area = lambda X: np.linalg.norm(np.cross(X[:, 1, :3] - X[:, 0, :3], X[:, 2, :3] - X[:, 0, :3]), axis=1).sum() / 2
    assert abs(area(S) - area(T)) < 1, (area(S), area(T))
    from collections import Counter
    c = Counter()
    for t in S[..., :3].round(3):
        for i in range(3):
            c[frozenset((tuple(t[i]), tuple(t[(i + 1) % 3])))] += 1
    borde = [k for k, n in c.items() if n == 1]
    assert all(len({p[0] for p in k}) == 1 and next(iter(k))[0] in (0, 200) or
               len({p[2] for p in k}) == 1 and next(iter(k))[2] in (0, 200) for k in borde), "grieta"
    print("escena3d_horno: OK (%d triángulos)" % len(S))
    return 0


if __name__ == "__main__":
    sys.exit(main())
