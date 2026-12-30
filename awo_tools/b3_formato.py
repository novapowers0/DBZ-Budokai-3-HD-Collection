"""b3_formato.py - formato propio de Budokai 3 que comparten el juego y el Kit: AMB, AZT, animaciones (Amm) y guiones (bsk/spx).

Sin tablas ni datos de otros juegos. Antes vivia dentro de b1port.py y sb_tecnicas.py, que ahora van en la descarga aparte
«Herramientas y datos de conversion»; ambos lo reexportan.
"""
import colorsys
import struct

import numpy as np

HR_AT = 4                  # codigo HR en la linea AP tipo 1


def amb_kids(d):
    n, t = struct.unpack("<II", d[0x10:0x18])
    out = []
    for k in range(n):
        o, s, ty, _ = struct.unpack_from("<4I", d, t + 16 * k)
        out.append((d[o:o + s] if s else b"", ty))
    return out


def amb_build(kids):
    """#AMB PS2 (version 3) con hijos [(datos, tipo)] alineados a 16."""
    n = len(kids)
    start = (0x20 + 16 * n + 15) // 16 * 16
    out = bytearray(struct.pack("<8I", 0x424D4123, 0x20, 0, 3, n, 0x20, start, 0))
    out += bytes(start - len(out))
    ents = []
    for data, ty in kids:
        out += bytes((-len(out)) % 16)
        ents.append((len(out) if data else 0, len(data), ty & 0xFFFFFFFF, 0))
        out += data
    for k, e in enumerate(ents):
        struct.pack_into("<4I", out, 0x20 + 16 * k, *e)
    out += bytes((-len(out)) % 16)
    return bytes(out)


def bone_key(name):
    s = name.lstrip("X")
    return (name.startswith("X"), s.split("_", 1)[1] if "_" in s else s)


def reduce_track(tr, rot, tol_rot=32, tol_pos=1e-2):
    """Quita las claves intermedias que la interpolacion lineal de sus vecinas reproduce
    (giro: u16, 65536 = 360 grados, tolerancia 32 = 0.18 grados, invisible; posicion: f32)."""
    head = tr[:12]
    nk = struct.unpack_from("<I", tr, 8)[0]
    ks = 8 if rot else 16
    if nk < 3:
        return tr
    keys = []
    for k in range(nk):
        if rot:
            f, x, y, z = struct.unpack_from("<4H", tr, 12 + 8 * k)
        else:
            f, x, y, z = struct.unpack_from("<I3f", tr, 12 + 16 * k)
        keys.append((f, (x, y, z), tr[12 + ks * k:12 + ks * (k + 1)]))
    def cabe(a, b, c):
        if c[0] == a[0]:
            return False
        t = (b[0] - a[0]) / (c[0] - a[0])
        for i in range(3):
            if rot:
                d1 = (c[1][i] - a[1][i] + 32768) % 65536 - 32768
                if abs((b[1][i] - a[1][i] - d1 * t + 32768) % 65536 - 32768) > tol_rot:
                    return False
            elif abs(b[1][i] - a[1][i] - (c[1][i] - a[1][i]) * t) > tol_pos:
                return False
        return True

    # Cada clave quitada se comprueba contra el tramo entero desde la ultima conservada, no solo
    # contra sus vecinas: antes el error se acumulaba (medido hasta 18 grados, NATIVO/INDICE #3).
    out, quitadas = [keys[0]], []
    for k in range(1, nk - 1):
        tramo = quitadas + [keys[k]]
        if all(cabe(out[-1], b, keys[k + 1]) for b in tramo):
            quitadas = tramo
        else:
            out.append(keys[k])
            quitadas = []
    out.append(keys[-1])
    if len(out) == nk:
        return tr
    return bytes(head[:8]) + struct.pack("<I", len(out)) + b"".join(k[2] for k in out)


class Amm:
    """Animaciones como [ (flags, var, frames, {clave_hueso: [pista giro, pos, escala]}) ]."""

    def __init__(self, b):
        n, t, nb, no = struct.unpack("<4I", b[0x10:0x20])
        self.head = b[:0x20]
        self.names = [b[no + 32 * i:no + 32 * i + 32].split(b"\0")[0].decode("latin1") for i in range(nb)]
        self.anims = []
        for k in range(n):
            flags, var, nf, off = struct.unpack_from("<4I", b, t + 16 * k)
            if not off:
                self.anims.append((flags, var, nf, None))
                continue
            per = 3 if flags & 0x10 else 2
            bones = {}
            for j in range(nb):
                tr = []
                for i in range(per):
                    p = struct.unpack_from("<I", b, off + 4 * (per * j + i))[0]
                    if not p:
                        tr.append(None)
                        continue
                    nk = struct.unpack_from("<I", b, p + 8)[0]
                    ks = 8 if i == 0 else 16
                    tr.append(b[p:p + 12 + ks * nk])
                bones[bone_key(self.names[j])] = tr
            self.anims.append((flags, var, nf, bones))

    def build(self, names, anims, reduce=False):
        """Serializa con la tabla de nombres `names` (las pistas se buscan por sufijo)."""
        keys = [bone_key(n) for n in names]
        nb = len(names)
        out = bytearray(self.head)
        struct.pack_into("<4I", out, 0x10, len(anims), 0x20, nb, 0)
        out += bytes(16 * len(anims))
        for a, (flags, var, nf, bones) in enumerate(anims):
            if bones is None:
                struct.pack_into("<4I", out, 0x20 + 16 * a, flags, var, nf, 0)
                continue
            scale = any(tr and len(tr) > 2 and tr[2] for tr in bones.values())
            per = 3 if scale else 2
            flags = (flags | 0x10) if scale else (flags & ~0x10)
            out += bytes((-len(out)) % 16)
            blk = len(out)
            out += bytes(4 * per * nb)
            for j, key in enumerate(keys):
                tr = bones.get(key)
                if not tr:
                    continue
                for i in range(min(per, len(tr))):
                    if tr[i] is None:
                        continue
                    out += bytes((-len(out)) % 4)
                    struct.pack_into("<I", out, blk + 4 * (per * j + i), len(out))
                    out += reduce_track(tr[i], i == 0) if reduce else tr[i]
            struct.pack_into("<4I", out, 0x20 + 16 * a, flags, var, nf, blk)
        out += bytes((-len(out)) % 16)
        struct.pack_into("<I", out, 0x1C, len(out))
        for n in names:
            out += n.encode("latin1")[:31].ljust(32, b"\0")
        return bytes(out)


def bsk_head(b):
    return struct.unpack("<4I", b[0x10:0x20])        # n, lista, n_hr, hr


def bsk_blocks(b):
    """{direccion: [offsets de sub-bloques de 48 B]} (misma regla que ps2hd.conv_bsk)."""
    n, lst, n_hr, hr = bsk_head(b)
    addrs = sorted({a for a in struct.unpack("<%dI" % n, b[lst:lst + 4 * n]) if a})
    aset = set(addrs)
    out = {}
    for a in addrs:
        s, subs = a, []
        while s + 48 <= hr:
            pad, n_ap, ap_off = struct.unpack("<3I", b[s + 0x24:s + 0x30])
            if pad != 0 or not (0 <= n_ap < 64) or (n_ap and not (hr > ap_off >= 0x20)):
                break
            subs.append(s)
            s += 48
            if s in aset:
                break
        out[a] = subs
    return out


def bsk_code_list(b):
    n, lst, _, _ = bsk_head(b)
    return list(struct.unpack("<%dI" % n, b[lst:lst + 4 * n]))


def bsk_graft(dst, src, codes, anim_map, anim_override=None, code_map=None):
    """Injerta en dst (B1 ya remapeado) los codigos `codes` de src (BSK B3): sub-bloques,
    tablas AP, lineas y bloques HR (renumerados). anim_map(anim) -> anim en el AMM nuevo
    (almacen 3 del donante); anim_override {codigo: anim nueva} usa el bloque de src como
    plantilla con otra animacion. Lo nuevo va delante de la seccion HR (que sigue al final)."""
    anim_override = anim_override or {}
    code_map = code_map or {}
    n, lst, n_hr, hr = bsk_head(dst)
    sn, slst, sn_hr, shr = bsk_head(src)
    src_list = bsk_code_list(src)
    sblocks = bsk_blocks(src)
    head = bytearray(dst[:hr])
    tail_hr = bytearray(dst[hr:hr + 128 * n_hr])
    hr_map = {}
    new_addr = {}

    def hr_new(code):
        if code not in hr_map:
            hr_map[code] = n_hr + len(hr_map)
            tail_hr.extend(src[shr + 128 * code:shr + 128 * code + 128])
        return hr_map[code]

    for code in codes:
        a = src_list[code] if code < sn else 0
        if not a or code_map.get(code, code) >= n:
            continue
        ov = anim_override.get(code)
        key = (a, ov)
        if key not in new_addr:
            subs = sblocks.get(a, [])
            if not subs:
                continue
            # tablas AP y lineas de cada sub-bloque
            new_subs = []
            for s in subs:
                blk = bytearray(src[s:s + 48])
                anim, pool = struct.unpack_from("<HH", blk, 0)
                if pool == 3:
                    struct.pack_into("<H", blk, 0, anim_map(anim) if ov is None else ov)
                _, n_ap, ap_off = struct.unpack_from("<3I", blk, 0x24)
                if n_ap:
                    aps = []
                    for k in range(n_ap):
                        t, nl, do = struct.unpack_from("<HHI", src, ap_off + 8 * k)
                        lines = bytearray(src[do:do + 16 * nl])
                        if t == 1:
                            for ln in range(nl):
                                hc = struct.unpack_from("<H", lines, 16 * ln + HR_AT)[0]
                                if hc != 0xFFFF and hc < sn_hr:
                                    struct.pack_into("<H", lines, 16 * ln + HR_AT, hr_new(hc))
                        head.extend(bytes((-len(head)) % 16))
                        aps.append((t, nl, len(head)))
                        head.extend(lines)
                    head.extend(bytes((-len(head)) % 16))
                    new_ap = len(head)
                    for t, nl, do in aps:
                        head.extend(struct.pack("<HHI", t, nl, do))
                    struct.pack_into("<3I", blk, 0x24, 0, n_ap, new_ap)
                new_subs.append(blk)
            head.extend(bytes((-len(head)) % 16))
            new_addr[key] = len(head)
            for blk in new_subs:
                head.extend(blk)
            # un sub-bloque falso de cierre evita que el lector una dos ataques seguidos
            head.extend(b"\xff" * 48)
        struct.pack_into("<I", head, lst + 4 * code_map.get(code, code), new_addr[key])
    head.extend(bytes((-len(head)) % 16))
    new_hr = len(head)
    struct.pack_into("<4I", head, 0x10, n, lst, n_hr + len(hr_map), new_hr)
    return bytes(head + tail_hr), len(hr_map)


# Las definitivas de B1 son golpes HR tipo 3 que lanzan un guion del #SPX de B1 (ranuras 1-7;
# la 0 es el agarre) con sus propias ordenes: builtin 17 = reproducir un codigo (lado 0 = el
# atacante, 1 = el rival; codigo) y la subrutina 0 = esperar N frames. B3 no las entiende, asi
# que se lee la linea de tiempo del atacante (la rafaga de 16 golpes de 10 f de Zarbon, su
# lanzamiento...) y se reparte sobre los codigos de la cinematica de la definitiva del donante
# (cinematica.py), que pone camara, rival y efectos.
def spx_ins(s, i):
    """(longitud, tipo, valor) de la instruccion en i de un #SPX de PS2 (little-endian)."""
    op = s[i]
    if op == 0x08 and i + 2 < len(s):
        t = s[i + 1]
        if t == 0x10:
            return 3, "push", s[i + 2]
        if t == 0x20:
            return 4, "push", struct.unpack_from("<H", s, i + 2)[0]
        if t == 0x30:
            return 6, "push", struct.unpack_from("<I", s, i + 2)[0]
        if t == 0x5C:
            return 3, "var", s[i + 2]
        return 2, "?", None
    if op == 0x09 and i + 5 < len(s) and s[i + 1] == 0x30:
        return 6, "pushf", struct.unpack_from("<f", s, i + 2)[0]
    if op == 0x01 and i + 2 < len(s):
        t = s[i + 1]
        if t == 0x10:
            return 3, "id", s[i + 2]
        if t == 0x20:
            return 4, "id", struct.unpack_from("<H", s, i + 2)[0]
        if t == 0x30:
            return 6, "id", struct.unpack_from("<I", s, i + 2)[0]
        return 2, "?", None
    if op == 0x02 and i + 2 < len(s):
        return 3, "call", struct.unpack_from("<H", s, i + 1)[0]
    if op in (0x12, 0x13) and i + 2 < len(s):
        return 3, "pop", s[i + 2]
    return 1, "?", None


def cine_call(spx):
    """(capsula, primer codigo 'gana', ?) de la llamada de la ranura 0 de un #SPX de B3 (PS2):
    Goku sub(10, 0x4A0, 12), Nappa (85, 0x49F, 0), Piccolo (62, 0x480, 0)... Las ranuras van
    desde la base de +0x14. None si no se encuentra."""
    try:
        base, t0 = struct.unpack_from("<I", spx, 0x14)[0], struct.unpack_from("<I", spx, 0x20)[0]
    except struct.error:
        return None
    i, args, end = base + t0, [], min(len(spx), base + t0 + 256)
    while i < end:
        n, kind, v = spx_ins(spx, i)
        if kind in ("push", "pushf", "var", "id"):
            args.append((kind, v))
        elif kind == "call":
            vals = [x[1] for x in args if x[0] == "push"]
            if v == 0x273 and len(vals) >= 3:
                return vals[-3:]
            args = []
        elif kind == "pop":
            args = []
        i += n
    return None


def kids(d, e="<"):
    n, t = struct.unpack_from(e + "II", d, 0x10)
    return [(bytes(d[o:o + s]), ty) for o, s, ty, _ in (struct.unpack_from(e + "4I", d, t + 16 * k) for k in range(n))]


def amb_hd(children):
    """#AMB HD (version 2, hijos alineados a 32), el mismo formato que ps2hd.conv_container."""
    n = len(children)
    start = (0x20 + 16 * n + 31) // 32 * 32
    out = bytearray(b"#AMB" + struct.pack(">7I", 0x20, 0, 2, n, 0x20, start, 0))
    out += bytes(start - len(out))
    ents = []
    for data, ty in children:
        out += bytes((-len(out)) % 32)
        ents.append((len(out) if data else 0, len(data), ty, 0))
        out += data
    out += bytes((-len(out)) % 32)
    for k, ent in enumerate(ents):
        struct.pack_into(">4I", out, 0x20 + 16 * k, *ent)
    return bytes(out)


def hue_image(img, hue):
    a = img[..., :3].astype(np.float32) / 255.0
    mx, mn = a.max(-1), a.min(-1)
    s = np.where(mx > 0, (mx - mn) / np.maximum(mx, 1e-6), 0)
    # tono nuevo, misma saturacion y valor (vectorizado: HSV -> RGB)
    h = np.full_like(mx, hue / 60.0)
    i = np.floor(h).astype(int) % 6
    f = h - np.floor(h)
    p, q, t = mx * (1 - s), mx * (1 - s * f), mx * (1 - s * (1 - f))
    sel = [(mx, t, p), (q, mx, p), (p, mx, t), (p, q, mx), (t, p, mx), (mx, p, q)]
    out = np.zeros_like(a)
    for k, (r, g, b) in enumerate(sel):
        m = i == k
        out[..., 0][m], out[..., 1][m], out[..., 2][m] = r[m], g[m], b[m]
    res = img.copy()
    res[..., :3] = np.clip(np.round(out * 255), 0, 255).astype(np.uint8)
    return res


def img_saturated(img):
    a = img.astype(np.float32)
    vis = a[..., 3] > 20
    if not vis.any():
        return False
    return float((a[..., :3].max(-1) - a[..., :3].min(-1))[vis].mean()) > 40


def azt_entries(z):
    n, idx = struct.unpack(">II", z[0x10:0x18])
    offs = [struct.unpack_from(">I", z, idx + 4 * k)[0] for k in range(n)]
    # El juego busca la textura por su NUMERO (+0 de la ficha), no por la posicion. En Yamcha, Satan, Ginew, Recoome, A-16 y
    # Dabura la tabla empieza en el numero 11 o 12: se devuelve con los huecos delante para que posicion = numero.
    k = next((k for k, o in enumerate(offs) if o), 0)
    return [0] * (struct.unpack_from(">I", z, offs[k])[0] - k if offs and offs[k] else 0) + offs


def azt_image(z, k):
    """Textura k del #AZT HD a resolucion HD (DDS DXT3 o A8R8G8B8) -> RGBA."""
    import io  # noqa: PLC0415
    from PIL import Image  # noqa: PLC0415
    o = azt_entries(z)[k]
    do, dl = struct.unpack_from(">II", z, o + 0x14)
    return np.array(Image.open(io.BytesIO(bytes(z[do:do + dl]))).convert("RGBA"))


def azt_append(z, items):
    """Anade texturas al #AZT HD sin mover las nativas (las HD del juego no salen de ps2hd:
    algunas van a 128x128 sin comprimir): datos DXT3 alineados a 0x80, entradas copiadas de
    una plantilla y una tabla indice nueva al final (como roster_build.azt_append).
    items = [(rgba, indice plantilla, (ancho, alto) logicos)] -> (#AZT, [indices nuevos])."""
    import amt_ps2  # noqa: PLC0415
    from texture_b3 import encode_dxt3  # noqa: PLC0415
    offs = azt_entries(z)
    n = len(offs)
    out = bytearray(z)
    last = max(o for o in offs if o)
    vram = struct.unpack_from(">I", z, last + 0x24)[0]
    ents = []
    for k, (img, tpl, (lw, lh)) in enumerate(items):
        h, w = img.shape[:2]
        blob = amt_ps2.dds_dxt3_header(w, h) + encode_dxt3(img)
        out += bytes((-len(out)) % 0x80)
        ent = bytearray(z[offs[tpl]:offs[tpl] + 0x30])
        log2 = lambda v: max(0, (v - 1).bit_length())    # noqa: E731
        struct.pack_into(">3I2H2H2I", ent, 0, n + k, struct.unpack_from(">I", ent, 4)[0], (w << 16) | h,
                         log2(lw), log2(lh), lw, lh, len(out), len(blob))
        vram += len(blob) // 0x20
        struct.pack_into(">I", ent, 0x24, vram)
        out += blob
        ents.append(ent)
    out += bytes((-len(out)) % 0x10)
    new = []
    for ent in ents:
        new.append(len(out))
        out += ent
    new_idx = len(out)
    out += struct.pack(">%dI" % (n + len(ents)), *(offs + new))
    out += bytes((-len(out)) % 0x20)
    # +0x18 = numero de la primera ficha: la tabla nueva se escribe desde la 0 (con el 11 o 12 original, todo salia corrido)
    struct.pack_into(">3I", out, 0x10, n + len(ents), new_idx, 0)
    return bytes(out), list(range(n, n + len(ents)))


def bsk_aps(bsk, code):
    """[(tipo, [lineas 16 B])] del (unico) sub-bloque del codigo (PS2)."""
    a = bsk_code_list(bsk)[code]
    _, nap, apo = struct.unpack_from("<3I", bsk, a + 0x24)
    out = []
    for k in range(nap):
        t, nl, do = struct.unpack_from("<HHI", bsk, apo + 8 * k)
        out.append((t, [bytes(bsk[do + 16 * i:do + 16 * i + 16]) for i in range(nl)]))
    return out


def bsk_put(bsk, items, new_hr=()):
    """BSK (PS2) con los codigos `items` {codigo: (sub-bloque 48 B o None = el actual, aps)}
    escritos de nuevo al final, cada uno con su tabla AP (el juego reubica una tabla por cada
    bloque que la apunta: nunca se comparten) y un cierre 0xFF. La seccion HR sigue al final."""
    n, lst, nhr, hr = bsk_head(bsk)
    L = bsk_code_list(bsk)
    out = bytearray(bsk[:hr])
    for code, (blk, aps) in sorted(items.items()):
        blk = bytearray(blk if blk is not None else bsk[L[code]:L[code] + 48])
        tab = []
        for t, lines in aps:
            out += bytes((-len(out)) % 16)
            tab.append((t, len(lines), len(out)))
            out += b"".join(lines)
        out += bytes((-len(out)) % 16)
        apo = len(out)
        for e in tab:
            out += struct.pack("<HHI", *e)
        out += bytes((-len(out)) % 16)
        struct.pack_into("<3I", blk, 0x24, 0, len(tab), apo if tab else 0)
        struct.pack_into("<I", out, lst + 4 * code, len(out))
        out += blk + b"\xff" * 48
    out += bytes((-len(out)) % 16)
    new_hr_at = len(out)
    out += bsk[hr:hr + 128 * nhr] + b"".join(new_hr)
    struct.pack_into("<4I", out, 0x10, n, lst, nhr + len(new_hr), new_hr_at)
    return bytes(out)
