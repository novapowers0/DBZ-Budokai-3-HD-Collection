"""Prendas XV2 -> B3. Solo abre los archivos locales del jugador."""
import html
import copy
import re
import struct
from contextlib import ExitStack
from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image

import xv2_leer as L
import xeno_model as xm

TIPOS = {"Bust": "costume_top", "Pants": "costume_bottom", "Rist": "costume_gloves",
         "Boots": "costume_shoes", "Acc": "accessory"}
RAZAS = {"HUM", "HUF", "NMC", "FRI", "MAM", "MAF"}
ID = re.compile(r"([A-Z0-9]{3})_([0-9]{3,5})_(Bust|Pants|Rist|Boots|Acc)")


def separar(id_pieza):
    m = ID.fullmatch(id_pieza) if isinstance(id_pieza, str) else None
    if not m:
        raise ValueError(f"ID de prenda XV2 inválido: {id_pieza!r}")
    return m.groups()


class Fuente:
    def __init__(self):
        ruta = L.buscar_xv2()
        if not ruta:
            raise FileNotFoundError("Xenoverse 2 no instalado: falta data.cpk (DBZ3_XENO2_CPK)")
        self.ruta = Path(ruta)
        self.stack = ExitStack()

    def __enter__(self):
        def abrir(p):
            return self.stack.enter_context(xm.Cpk(str(p)))
        try:
            self.cpk = abrir(self.ruta)
            uno = self.ruta.with_name("data1.cpk")
            self.msg = abrir(uno) if uno.is_file() else None
            self.modelos = [self.cpk]
            for p in sorted(self.ruta.parent.glob("data*.cpk")):
                if p not in (self.ruta, uno) and not p.stem.endswith("_develop"):
                    self.modelos.append(abrir(p))
            self.entradas = {}
            for c in reversed(self.modelos):
                self.entradas.update(dict.fromkeys(c.toc, c))
            return self
        except BaseException:
            self.stack.close()
            raise

    def __exit__(self, *exc):
        self.stack.close()
        self.pieza.cache_clear()
        self.esk.cache_clear()

    def get(self, ruta, opcional=False):
        c = self.entradas.get(ruta)
        if c is not None:
            return c.get(ruta)
        if not opcional:
            raise ValueError(f"XV2 no contiene {ruta}")
        return None

    def resolver(self, clave):
        raza, item, tipo = separar(clave)
        base = f"data/chara/{raza}/{raza}_{item}_"
        if tipo != "Acc":
            return base + tipo
        # Los accesorios equipables pueden vivir en la ranura de pelo o en una
        # pieza física, en vez de usar el literal Acc. No adivinar si hay dos.
        opciones = [base + t for t in ("Hair", "hair", "Acc") if base + t + ".emd" in self.entradas]
        if len(opciones) != 1:
            raise ValueError(f"{clave}: accesorio sin malla inequívoca ({len(opciones)} candidatas)")
        return opciones[0]

    @lru_cache(maxsize=12)
    def pieza(self, clave, lod="", tinte=0):
        base = self.resolver(clave)
        subs = xm.leer_emd(self.get(base + (f"_LOD{lod}" if lod else "") + ".emd"))
        texturas = xm.leer_emb(self.get(base + ".emb"))
        emm = self.get(base + ".emm", opcional=True)
        mats = {m["nombre"]: m["params"] for m in L.leer_emm(emm)} if emm else {}
        paleta = self.get(base + ".dyt.emb", opcional=True)
        dyes = xm.leer_emb(paleta) if paleta else []
        return subs, texturas, mats, dyes[tinte][1] if dyes and 0 <= tinte < len(dyes) else None

    @lru_cache(maxsize=12)
    def esk(self, raza):
        return xm.Esk(self.get(f"data/chara/{raza}/{raza}_000.esk"))


def leer_msg(b):
    """MSG de nombres: conserva la clave, sin emparejar por ordinal de fila."""
    magic, flags, n, names, _, _, _, lines = struct.unpack_from("<8I", b)
    if magic != 0x47534D23 or names + 16*n > len(b) or lines + 16*n > len(b):
        raise ValueError("MSG de nombres inválido")

    def texto(o, unicode):
        paso = 2 if unicode else 1
        for e in range(o, len(b) - paso + 1, paso):
            if b[e:e+paso] == bytes(paso):
                return html.unescape(b[o:e].decode("utf-16-le" if unicode else "utf-8"))
        raise ValueError("cadena MSG sin cierre")

    return {texto(L._u32(b, names + 16*i), flags & 0xffff):
            texto(L._u32(b, lines + 16*i), flags >> 16) for i in range(n)}


def filas_idb(b):
    n, inicio = struct.unpack_from("<II", b, 8)
    if b[:4] != b"#IDB" or inicio != 16 or not n or (len(b) - inicio) != 784*n:
        raise ValueError("IDB de prendas: tamaño de registro no medido en esta versión")
    for at in range(inicio, len(b), 784):
        yield L._u16(b, at + 48), L._u16(b, at + 4)


def catalogo(f, idioma):
    """Inventario de mallas + nombres demostrables de IDB/BCS y MSG."""
    def msg(tipo):
        ruta = f"data/msg/proper_noun_{tipo}_name_{idioma}.msg"
        return leer_msg(f.msg.get(ruta)) if f.msg and ruta in f.msg.toc else {}

    ropa, acc = msg("costume"), msg("accessory")
    personajes, variantes = msg("character"), msg("variation")
    tablas = {}
    for tipo, idb in TIPOS.items():
        b = f.get(f"data/system/item/{idb}_item.idb", opcional=True)
        nombres = acc if tipo == "Acc" else ropa
        titulo = {}
        if b:
            for modelo, nombre in filas_idb(b):
                q = nombres.get(f"accessory_{nombre:03d}" if tipo == "Acc" else f"wear_cmn_{nombre:03d}")
                if q:
                    titulo.setdefault(modelo, set()).add(q)
        tablas[tipo] = titulo

    por_variante = {}
    for k, nombre in variantes.items():
        m = re.fullmatch(r"variation_([A-Za-z0-9]{3})_(\d+)_(\d+)", k)
        if m:
            r, i, _ = m.groups()
            por_variante.setdefault(r.upper(), {}).setdefault(int(i), set()).add(nombre)

    rx = re.compile(r"data/chara/([A-Z0-9]{3})/([^/]+)\.emd$")
    claves = {m[2] for c in f.modelos for p in c.toc if (m := rx.fullmatch(p))
              and m[2].startswith(m[1] + "_") and ID.fullmatch(m[2])}
    for raza in RAZAS:
        claves.update(f"{raza}_{n:03d}_Acc" for n in tablas["Acc"])
    por_bcs = {}
    for clave in sorted(claves):
        raza, item, tipo = separar(clave)
        if tipo == "Acc":
            try:
                f.resolver(clave)
            except ValueError:
                continue
        nombre_personaje = personajes.get(f"chara_{raza}_000")
        nombres = tablas[tipo].get(int(item), set()) if raza in RAZAS else set()
        if raza not in RAZAS and raza not in por_bcs:
            b = f.get(f"data/chara/{raza}/{raza}.bcs", opcional=True)
            idx = por_bcs[raza] = {}
            if b:
                try:
                    for i, ps in enumerate(L.leer_bcs(b)["partsets"]):
                        for t, p in (ps or {}).items():
                            idx.setdefault((p["modelo"], t), set()).update(por_variante.get(raza, {}).get(i, ()))
                except (ValueError, IndexError, struct.error):
                    pass  # no dar por cierta una asociación no decodificada
        if raza not in RAZAS:
            nombres = por_bcs[raza].get((int(item), tipo), set())
        yield {"xv2": clave, "raza": raza, "tipo": tipo, "nombres_msg": sorted(nombres),
               "nombre": " / ".join(sorted(nombres)) or nombre_personaje or clave,
               "personaje_msg": nombre_personaje}


def es_piel(nombre):
    return "skin" in nombre.lower()


def albedo(sm, texturas, mats, dye, rgb=None, piel=False, intensidad=None):
    """Base + tinta (EMB alfa), sin reflejos ni rampa de iluminación de XV2."""
    if not sm.texdefs or sm.texdefs[0] >= len(texturas) or texturas[sm.texdefs[0]][1] is None:
        raise ValueError(f"textura ausente para {sm.name}")
    img = texturas[sm.texdefs[0]][1]
    p = mats.get(sm.name, {})
    if rgb is None:
        col = [p.get("MatCol0" + ch, 0) for ch in "RGB"]
        if not any(col):
            if dye is None:
                col = [0.55]*3
            else:
                fila = min(len(dye)-1, max(0, 16*int(p.get("MatScale1X", 0))))
                col = dye[fila, int(dye.shape[1]*0.8), :3] / 255
    else:
        col = rgb
    tinta = np.clip(img[..., 3].astype(float) / 255, 0, 1)
    sombra = 1 - (intensidad if intensidad is not None else (0.55 if piel else 0.77)) * tinta
    out = np.zeros_like(img)
    out[..., :3] = np.rint(255*np.clip(np.asarray(col)*sombra[..., None], 0, 1)).astype(np.uint8)
    return out


def miniatura(f, clave, size):
    import model_render as mr

    class PiezaRender:
        def posed(self, pose):
            return self.P, self.N

    subs, tex, mats, dye = f.pieza(clave)
    subs = [sm for sm in subs if len(sm.tris) and (not es_piel(sm.name) or clave.endswith("_Acc"))]
    if not subs:
        raise ValueError("no hay malla de ropa (solo piel)")
    obj = PiezaRender()
    obj.P = np.concatenate([s.pos for s in subs]); obj.N = np.concatenate([s.nrm for s in subs])
    obj.uv = np.concatenate([s.uv for s in subs])
    obj.tris = np.concatenate([s.tris + o for s, o in zip(subs, np.cumsum([0] + [len(s.pos) for s in subs[:-1]]))])
    obj.tri_mat = np.repeat(np.arange(len(subs)), [len(s.tris) for s in subs])
    obj.tex = [albedo(s, tex, mats, dye).astype(np.float32)/255 for s in subs]
    rampa = np.tile(np.linspace(0.24, 0, 32)[None, :, None], (16, 1, 4))
    obj.tex.append(rampa)
    obj.mats = [{"tex": i, "blend": False, "env": False, "shader": len(subs), "diffuse": np.ones(3)}
                for i in range(len(subs))]
    P = obj.P[np.unique(obj.tris)]
    centro = (P.max(0) + P.min(0))/2
    caja = np.ptp(P, axis=0)
    escala = size*.90/max(caja[1], np.linalg.norm(caja[[0, 2]]), 1e-6)
    out = Image.new("RGBA", (size*2, size), (238, 238, 238, 255))
    for i, ang in enumerate((16, 164)):
        rgba = mr.render(obj, (size, size), mr.rot_x(5) @ mr.rot_y(ang), centro, escala, ss=1)
        out.alpha_composite(Image.fromarray(rgba), (i*size, 0))
    return out.convert("RGB")


def formas_receta(c, row, ids, form_ids):
    if c.get("receta") or not isinstance(c.get("personaje"), int):
        raise ValueError("prenda XV2 necesita un personaje nativo, sin receta CaC")
    files = c.get("modelos", [])
    esperadas = row.get("form_models") or [[c["personaje"], 0]]
    if not isinstance(files, list) or len(files) != len(esperadas):
        raise ValueError(f"la receta necesita {len(esperadas)} modelos nativos en el orden de formas")
    for i, (rel, (donante, forma)) in enumerate(zip(files, esperadas)):
        dr = ids.get(donante) or form_ids.get(str(donante)) or {}
        n = max(1, int(dr.get("models_per_costume", 1)))
        if (not isinstance(rel, str) or not re.fullmatch(r"juego:[0-9]+", rel)
                or int(rel[6:]) not in dr.get("models", [])[min(forma, n-1)::n]):
            raise ValueError(f"el modelo {rel!r} no corresponde a la forma nativa {i}")
    indices = c.get("prendas_modelos", list(range(len(files))))
    if (not isinstance(indices, list) or not indices or any(type(i) is not int or not 0 <= i < len(files) for i in indices)
            or len(set(indices)) != len(indices)):
        raise ValueError("prendas_modelos debe contener índices distintos y válidos")
    if not isinstance(c["prenda"], list) or not c["prenda"]:
        raise ValueError("se exige al menos una tabla [[traje.prenda]]")
    return set(indices)


def _retarget(sm, esk, labels, world, zapatos=False, torso=False):
    from ropa_xeno import hueso_b3
    idx = np.unique(sm.tris)
    nombres = [esk.index.get(n, -1) for n in sm.bone_names]
    ib = [hueso_b3(n, labels) for n in sm.bone_names]
    bs = np.array([q if q is not None else -1 for q in ib])
    src = np.asarray(esk.world)
    src_i = np.array(nombres)
    b = sm.bones[idx]
    validos = (bs[b] >= 0) & (src_i[b] >= 0)
    pesos = np.where(validos, sm.weights[idx], 0.)
    if (pesos.sum(1) <= 0).any():
        raise ValueError(f"{sm.name}: vértices sin hueso equivalente en B3")
    # Mezcla los desplazamientos en bind. El formato B3 de este camino sigue
    # usando un único hueso efectivo al animar.
    mov = world[bs[b], :3, 3] - src[src_i[b]]
    P = sm.pos.copy()
    N = sm.nrm.copy()
    H = np.zeros(len(P), dtype=int)
    H[idx] = bs[b[np.arange(len(b)), pesos.argmax(1)]]
    P[idx] += (mov * pesos[..., None]).sum(1) / pesos.sum(1)[:, None]
    if torso:
        # Usar la misma regla espacial para tela, botones y letras: el borde
        # del hueco y su inserto no deben moverse con huesos diferentes.
        centro = idx
        pivotes = [esk.index.get(k) for k in ("b_C_Pelvis", "b_C_Spine1", "b_C_Chest", "b_C_Neck1", "b_C_Head")]
        destino = [hueso_b3(k, labels) for k in ("b_C_Pelvis", "b_C_Spine1", "b_C_Chest", "b_C_Neck1", "b_C_Head")]
        if None not in pivotes + destino:
            py = sm.pos[centro, 1]
            dy = world[destino, 1, 3] - src[pivotes, 1]
            P[centro, 1] = py + np.interp(py, src[pivotes, 1], dy)
            P[centro, 0] = sm.pos[centro, 0]
            P[centro, 2] = sm.pos[centro, 2]
            nivel = np.searchsorted([1.4, 2.05, 5.2, 5.8], py)
            if not es_piel(sm.name):
                nivel = np.minimum(nivel, 2)  # collar de tela unido al torso, no a la cabeza
            H[centro] = np.asarray(destino)[nivel]
    for lado, signo in (("R", -1), ("L", 1)):
        sel = idx[(sm.pos[idx, 0] * signo > 0)]
        srcb = [esk.index.get(f"b_{lado}_{k}") for k in ("Arm1", "Arm2", "Hand")]
        dstb = [hueso_b3(f"b_{lado}_{k}", labels) for k in ("Arm1", "Arm2", "Hand")]
        if None not in srcb + dstb:
            sx = signo * src[srcb, 0]
            dx = signo * world[dstb, 0, 3]
            # Mezcla continua entre el torso y la cadena del brazo. La clavícula
            # B3 no está en el mismo sitio que Shoulder de XV2.
            clav = hueso_b3(f"b_{lado}_Shoulder", labels)
            s = sel if torso else sel[np.isin(H[sel], dstb + [clav])]
            sx = np.r_[.7, sx]
            dx = np.r_[.7, dx]
            xx = sm.pos[s, 0] * signo
            arm_x = signo * np.interp(xx, sx, dx, left=0) + np.where(xx < .7, sm.pos[s, 0], 0)
            rel = np.clip((xx - .7)/max(sx[1]-.7, .01), 0, 1)
            arm_yz = sm.pos[s, 1:] + rel[:, None]*(world[dstb[0], 1:3, 3] - src[srcb[0], 1:3])
            if torso:
                a = np.clip((xx - 1.35)/.95, 0, 1)
                # Una esquina del faldón puede ser tan ancha como el hombro.
                # El bajo de la manga, en cambio, está arriba o lejos del torso.
                alto = np.maximum(np.clip((sm.pos[s, 1] - 2.45)/.95, 0, 1), np.clip((xx - 2.2)/.55, 0, 1))
                a *= alto
                a = a*a*(3 - 2*a)
                P[s] += a[:, None] * (np.c_[arm_x, arm_yz] - P[s])
            else:
                P[s] = np.c_[arm_x, arm_yz]
                alto = np.ones_like(xx)
            H[s] = np.where((xx >= sx[2]) & (alto >= .5), dstb[1],
                            np.where((xx >= 1.83) & (alto >= .5), dstb[0], H[s]))
        if zapatos:
            a, c = (hueso_b3(f"b_{lado}_{k}", labels) for k in ("Foot", "Toe"))
            e = esk.index.get(f"b_{lado}_Foot")
            if None not in (a, c, e):
                P[sel] = sm.pos[sel] + (world[a, :3, 3] - src[e])
                H[sel] = np.where(P[sel, 2] > world[c, 2, 3], c, a)
    return P, N, H


def _compactar(sm, factor, P, N, B):
    usados = np.unique(sm.tris)
    pos, nrm, uv, huesos = P[usados], N[usados], sm.uv[usados], B[usados]
    tris = np.searchsorted(usados, sm.tris)
    base = np.c_[pos, uv, nrm]
    k = np.c_[np.round(base, 4), huesos]
    _, rows, inv = np.unique(k, axis=0, return_index=True, return_inverse=True)
    objetivo = max(32, int(len(rows)*factor))
    # Los EMD repiten ventanas por paleta y por costura. Simplificar sobre el
    # bind sin mezclar UV lejanas, caras opuestas ni huesos distintos.
    paso = .012
    compacto = False
    while len(rows) > objetivo and paso <= 1.6:
        grid = np.c_[np.floor(pos/paso + .5), np.floor(uv/(paso*.14) + .5),
                     np.floor(nrm*.9 + .5), huesos]
        _, rows, inv = np.unique(grid, axis=0, return_index=True, return_inverse=True)
        compacto = True
        paso *= 1.19
    t = inv[tris]
    t = t[np.all(t != np.roll(t, 1, axis=1), axis=1)]
    _, estos = np.unique(np.sort(t, axis=1), axis=0, return_index=True)
    s = copy.copy(sm)
    s.tris = t[np.sort(estos)]
    if compacto:
        def media(a, g, n):
            r = np.zeros((n, a.shape[1]), float)
            np.add.at(r, g, a)
            return r / np.bincount(g, minlength=n)[:, None]
        # Una misma celda espacial conserva su posición a través de costuras
        # UV y de normal. Dejar que el primer vértice de cada isla decidiera
        # la posición abría agujeros entre islas de la misma superficie.
        _, c = np.unique(grid[:, [0, 1, 2, 5, 6, 7, 8]], axis=0, return_inverse=True)
        pos_out = media(pos, c, c.max()+1)[c[rows]]
        s.uv = media(uv, inv, len(rows))
        return s, pos_out, media(nrm, inv, len(rows)), huesos[rows]
    s.uv = uv[rows]
    return s, pos[rows], nrm[rows], huesos[rows]


def _atlas(grupo, dims):
    w, h = dims
    keys = list(dict.fromkeys(k for *_, k, __ in grupo))
    cols = int(np.ceil(np.sqrt(len(keys)*w/h)))
    cols = max(1, min(cols, len(keys)))
    filas = (len(keys) + cols - 1) // cols
    tw, th = w//cols, h//filas
    out = np.zeros((h, w, 4), np.uint8)
    coords = {}
    for i, (k, img) in enumerate({k: img for *_, k, img in grupo}.items()):
        x, y = (i % cols)*tw, (i//cols)*th
        # El alfa de B3 es la fila toon, no opacidad: Pillow premultiplica
        # RGBA en el resize y haría negras las texturas de fila cero.
        dst = np.asarray(Image.fromarray(img[..., :3]).resize((tw-4, th-4), Image.LANCZOS))
        out[y:y+th, x:x+tw, :3] = np.pad(dst, ((2, 2), (2, 2), (0, 0)), mode="edge")
        coords[k] = (np.array([(x+2.5)/w, (y+2.5)/h]), np.array([(tw-5)/w, (th-5)/h]))
    uv = [ori + s.uv.clip([0, -1], [1, 0]) * mul + [0, mul[1]] for s, _, _, _, k, _ in grupo
          for ori, mul in [coords[k]]]
    # EMD también puede usar V positiva (esta familia no necesita envolver tiles).
    for i, (s, _, _, _, k, _) in enumerate(grupo):
        if s.uv[:, 1].min() >= -1e-3:
            ori, mul = coords[k]
            uv[i] = ori + s.uv.clip(0, 1)*mul
    return out, np.concatenate(uv)


def montar(hd, fid, prendas, fuente):
    """Reconstruye un AWG corporal en una pasada, preservando cara/pelo y AWG auxiliares."""
    import injertar_ropa as ir
    import model_render as mr
    import trajes_pintados as tp
    import vista_heroe as vh

    m = mr.Model(hd)
    w, _ = m.avb.bind_worlds()
    world = np.asarray(w)
    draw_tri = np.array([j for j, _ in ir.triangulos_por_draw(m)])
    activos = set(draw_tri)
    preparados, quitados, manos = [], set(), {}
    libres = set(range(len(m.tex))) - vh._texturas_usadas_b3(hd)
    for p in prendas:
        raza, _, tipo = separar(p["xv2"])
        if tipo == "Acc":
            raise ValueError("montaje de accesorios todavía no calibrado; el catálogo sí los muestra")
        subs, tx, mats, dye = fuente.pieza(p["xv2"], str(p.get("lod", "")), p.get("tinte", 0))
        solo = p.get("mallas")
        if solo and set(solo) - {s.name for s in subs}:
            raise ValueError(f"submalla no encontrada en {p['xv2']}")
        subs = [s for s in subs if len(s.tris) and (not solo or s.name in solo)]
        spec = p.get("oculta", {}).get(str(fid), p.get("oculta", {}).get("*"))
        if not spec or not spec.get("tela"):
            raise ValueError(f"{p['xv2']}: falta oculta para juego:{fid} (draws nativos que sustituye)")
        colores = p.get("colores", {})
        tintas = p.get("tinta", {})
        if any(not re.fullmatch(r"#[0-9a-fA-F]{6}", c) for c in colores.values()):
            raise ValueError("colores por submalla: usar #RRGGBB")
        if any(type(v) not in (float, int) or not 0 <= v <= 1 for v in tintas.values()):
            raise ValueError("tinta por submalla: usar una intensidad entre 0 y 1")
        for piel, zona in ((False, "tela"), (True, "piel")):
            ss = [s for s in subs if es_piel(s.name) == piel]
            if piel and "piel" not in spec:
                continue  # usa la piel nativa que queda, no la apila
            draws = spec.get(zona)
            if not ss or not draws or set(draws) - activos or quitados.intersection(draws):
                raise ValueError(f"{p['xv2']} {zona}: draws o submallas ausentes/solapados en juego:{fid}")
            if any(m.table.draws[j]["prim"] != 5 for j in draws):
                raise ValueError(f"solo se sustituyen tiras corporales: juego:{fid}/{draws}")
            quitados.update(draws)
            host = draws[0]
            mat = m.mats[m.table.draws[host]["material"]]
            rampa = int(spec.get("rampa_" + zona, mat["shader"]))
            if rampa >= len(m.tex) or vh._rampa_gris(m, rampa) == piel:
                raise ValueError(f"rampa de {zona} no comprobada en juego:{fid}, draw {host}")
            tex = mat["tex"]
            usos = {j for j, d in enumerate(m.table.draws) if m.mats[d["material"]]["tex"] == tex}
            usos_mat = {j for j, d in enumerate(m.table.draws) if d["material"] == m.table.draws[host]["material"]}
            if usos_mat - set(draws):
                raise ValueError(f"el material del draw {host} se comparte con una zona no oculta")
            if usos - set(draws) or tex >= len(m.tex):
                if not libres:
                    raise ValueError("no hay textura privada para la prenda")
                tex = max(libres, key=lambda x: (m.tex[x].shape[0]*m.tex[x].shape[1], -x))
                libres.remove(tex)
            if spec.get("manos_piel") is not None and piel:
                manos[int(spec["manos_piel"])] = rampa
            grupo = []
            factor = float(p.get("simplificar", 1))
            excepciones = p.get("detalle", [])
            if not 0 < factor <= 1:
                raise ValueError("simplificar: fracción de triángulos en (0, 1]")
            for sm in ss:
                c = colores.get(sm.name, colores.get("*")) if not piel else None
                rgb = [int(c[i:i+2], 16)/255 for i in (1, 3, 5)] if c else ((.99, .97, .95) if piel else None)
                tinta = tintas.get(sm.name, tintas.get("*"))
                a = albedo(sm, tx, mats, dye, rgb, piel, tinta)
                P, N, B = _retarget(sm, fuente.esk(raza), m.labels, world, zapatos=tipo == "Boots",
                                   torso=bool(p.get("ajuste_torso")))
                dz = float(p.get("separar_z", {}).get(sm.name, 0))
                if not -0.15 <= dz <= 0.15:
                    raise ValueError("separar_z: ajuste local máximo de 0.15 unidades B3")
                P[:, 2] += dz
                s, P, N, B = _compactar(sm, 1 if sm.name in excepciones else factor, P, N, B)
                if not len(s.tris):
                    raise ValueError(f"simplificación dejó vacía {sm.name}")
                # Este recorte solo se usa si el modelo conserva cuello/cara nativos.
                if piel and p.get("ajuste_cuello"):
                    ancho = np.abs(P[:, 0]) < .7
                    P[ancho, 1] = np.minimum(P[ancho, 1], float(p["ajuste_cuello"]))
                # EMDs con la misma máscara y tinte pueden compartir casilla.
                clave_atlas = (sm.texdefs[0], c, tinta, tuple(a[0, 0, :3]))
                grupo.append((s, P, N, B, clave_atlas, a))
            h, wi = m.tex[tex].shape[:2]
            rgba, uv = _atlas(grupo, (wi, h))
            ts, offset = [], 0
            for s, P, *_ in grupo:
                ts.append(s.tris + offset)
                offset += len(P)
            preparados.append(dict(host=host, quitar=np.isin(draw_tri, draws), tex_destino=tex, rampa=rampa,
                                    zona=f"{p['xv2']}/{zona}", P=np.concatenate([x[1] for x in grupo]),
                                    N=np.concatenate([x[2] for x in grupo]), bones=np.concatenate([x[3] for x in grupo]),
                                    UV=uv, tris=np.concatenate(ts), rgba=rgba))
    out, detalle = ir.injertar_ropa_multi(hd, m, preparados)
    if manos:
        out = tp._rampas(out, manos)
    return out, detalle
