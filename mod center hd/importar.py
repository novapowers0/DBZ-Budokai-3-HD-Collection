#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""importar.py - Asistente de importacion de personajes (lo usa el launcher).

Lee los juegos y colecciones que ya estan en disco (sin extraer nada) y crea el mod fuente
de un personaje nuevo (mods/<carpeta>/personaje.toml + modelos + moveset) con
roster_build.new_char; el montaje (_roster) se hace como siempre al pulsar JUGAR.

Fuentes:
  b1         Budokai 1 (ISO PS2): modelo + moveset + combos + gritos propios (b1port.py)
  b2         Budokai 2 (ISO PS2): modelos (#AMB [AMO, AMT]) con su peluca (pelo + cara) pegada a la
             cabeza; golpes y combos de B2 (b1port.B2) sobre el moveset del donante
  b3         Budokai 3 / mods de la comunidad: .amb y parejas .amo/.amt en "modding resources"
             (y en la carpeta que se pase con --carpeta)
  iw         Infinite World (carpeta del juego PS2): modelos, voces y gritos de IW, y su moveset
             original (golpes, tecnicas, definitiva; tabla del ejecutable, iw_movesets) o el del
             port de la comunidad si lo hay; --golpes-donante = los del donante
  sb1 / sb2  Shin Budokai / Another Road (ISO PSP): el modelo de B3 HD si el personaje existe alli
             (SB_MODELOS_B3; preset solo_modelos: el de SB); si no, modelos BC<XXX>B0n (formas, psp_amo.py);
             golpes, camara y tecnicas de SB si awo_tools/sbport.py y sb_tecnicas.py estan
             listos (si no, los del donante, como b2)
  sdbh       Super Dragon Ball Heroes World Mission (PC): modelos HD model/bc<xxx>/bc<xxx>bNN
             (awo_tools/sdbh_model.py); golpes de SB si el personaje esta en SB y sbport listo
  xv2        Xenoverse 2 (Steam local): importar.py xv2 GOK --sobre 0 (GOK/VGT/PIC)
             Catalogo CaC opcional: importar.py xv2 --cac --juego <carpeta B3>
              modelo base, movimientos B3, mod local desactivable; nunca distribuir el resultado

Modelos de un AFS de PS2: entradas #AMB cuyos dos primeros hijos son #AMO y #AMT; el
prefijo de los huesos (X16G_, XFRZ_...) da el personaje (catalog_b3.cat) y el donante.

Contrato con las herramientas de Shin Budokai (se llaman solo si su fichero tiene __main__;
si fallan, el personaje se importa igual con los golpes del donante y queda un aviso):
  sbport.py --juego sb1|sb2 --personaje XXX --donante ID --salida DIR --modelos m1.bin ...
            -> DIR/anm_forma1.bin + DIR/camara.bin (HD)
  sb_tecnicas.py bsp --personaje XXX --juego sb1|sb2 --donante ID --salida DIR2 -> DIR2/tecnicas.bin
  sb_tecnicas.py aplicar --moveset DIR --personaje XXX --tecnicas DIR2 --donante ID
            -> DIR2/anm_forma1.bin y DIR2/camara.bin si las cambia (si no, se usan las de DIR)
  sdbh_model.py convertir <carpeta bcXXXbNN> <plantilla HD.bin> <salida.bin>
  voces/gritos: clave "sb1:XXX" / "sb2:XXX" si gritos.py o voces.py la entienden.

Uso (salida en lineas TAB para el launcher):
  python importar.py fuentes
  python importar.py lista FUENTE [--carpeta DIR]
  python importar.py importar FUENTE CLAVE --mod CARPETA --nombre NOMBRE [--donante ID]
                     [--id ID] [--despues-de ID] [--carpeta DIR]
  python importar.py traje MOD [--personaje ID] [--nombre N] [--mods DIR]
                     (un port importado tambien como traje de epoca del personaje del juego: traje.toml)
"""
import argparse
import glob
import json
import os
import re
import struct
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path[:0] = [HERE, os.path.join(ROOT, "awo_tools")]
import conversion  # noqa: E402  (aviso claro si falta el paquete de conversion)

import iso  # noqa: E402
PS2 = iso.ps2_root()
RESOURCES = os.path.join(ROOT, "modding resources")
PORTS = os.path.join(RESOURCES, "Infinite World to Budokai 3 Moveset Ports")
CACHE = os.path.join(HERE, "__pycache__", "importar_cache.json")
MAX_COSTUMES = 4

GAMES = [
    # id, nombre, estado por defecto
    ("b1", "Budokai 1", "listo"),
    ("b2", "Budokai 2", "listo"),
    ("b3", "Budokai 3 (mods de la comunidad)", "listo"),
    ("iw", "Infinite World", "listo"),
    ("sb1", "Shin Budokai", "listo"),
    ("sb2", "Shin Budokai: Another Road", "listo"),
    ("sdbh", "Super Dragon Ball Heroes: World Mission", "listo"),
    ("xv2", "Dragon Ball Xenoverse 2", "listo"),
]
NOTES = {
    "b1": "Modelo, golpes, combos y gritos del Budokai 1 original; definitiva de su equivalente en B3.",
    "b2": "Modelo de Budokai 2 con su pelo y cara; golpes y combos de B2; tecnicas, definitiva y voz del donante.",
    "b3": "Modelos de la comunidad (.amb / .amo+.amt); golpes del donante.",
    "iw": "Modelo, voces, gritos, golpes, tecnicas y definitiva de Infinite World (con modo hiper).",
    "sb1": "Modelos de PSP con sus formas; golpes de Shin Budokai (sbport) o del donante.",
    "sb2": "Modelos de PSP con sus formas; golpes de Shin Budokai (sbport) o del donante.",
    "sdbh": "Modelos HD de Heroes (boca, 7 caras, rampas); golpes de Shin Budokai o del donante.",
    "xv2": "Modelos de Dragon Ball Xenoverse 2 de tu copia de Steam (solo lectura); colores del BCS; golpes y voces del donante.",
}

# Budokai 1: registro del ELF -> ID de B3 cuyo moveset sirve de base (agarre, modo hiper...)
B1_NAMES = ["Goku", "Kid Gohan", "Teen Gohan", "Vegeta", "Krillin", "Trunks", "Piccolo", "Tien",
            "Yamcha", "Raditz", "Nappa", "Ginyu", "Recoome", "Zarbon", "Dodoria", "Frieza",
            "Android 16", "Android 17", "Android 18", "Android 19", "Cell", "Hercule",
            "Saibaman", "Cell Jr.", "Great Saiyaman"]
B1_DONOR = [0, 2, 3, 7, 10, 8, 11, 12, 13, 18, 19, 20, 21, 38, 19, 27, 28, 29, 30, 32, 33, 14,
            42, 43, 5]


def str_list(v):
    return "[" + ", ".join('"%s"' % x for x in v) + "]"


def emit(*cols):
    print("\t".join(str(c).replace("\t", " ").replace("\n", " ") for c in cols))


# ---------------------------------------------------------------- utilidades
def find_iso(*patterns):
    for pat in patterns:
        hits = sorted(glob.glob(os.path.join(PS2, pat)))
        if hits:
            return hits[0]
    return None


def iw_dir():
    """Infinite World: '.ruta' elegido por el jugador, carpeta extraida o ISO (cualquier region).
    Misma resolucion que voces.iw_source e iso.find_game; DBZ3_PS2_GAMES sustituye ps2_games (B-02/B-03)."""
    import iso  # noqa: PLC0415
    return iso.find_game("iw", carpetas=True)


def sdbh_dir():
    hits = glob.glob(os.path.join(RESOURCES, "Super Dragon Ball Heroes*"))
    return hits[0] if hits else None


def sdbh_cpks():
    """Los data_*_win.cpk de Heroes (voces en data_07): carpeta de recursos o instalacion de Steam."""
    steam = "steamapps/common/SUPER DRAGON BALL HEROES WORLD MISSION"
    dirs = [os.environ.get('DBZ3_SDBH'), sdbh_dir()] + ["%s:/SteamLibrary/%s" % (c, steam) for c in "CDEFGHIJ"] + [
        os.path.join(os.environ.get("ProgramFiles(x86)", "C:/Program Files (x86)"), "Steam", "steamapps", "common",
                     "SUPER DRAGON BALL HEROES WORLD MISSION")]
    for dd in dirs:
        hits = sorted(glob.glob(os.path.join(dd, "data_*_win.cpk"))) if dd else []
        if hits:
            return sorted(hits, key=lambda h: not h.endswith("data_07_win.cpk"))
    return []


def sdbh_gritos(clave, d, alias=(), max_ms=None):
    """Voces del personaje de Heroes (CueSheet_BC<clave>) -> <mod>/gritos/*.wav (16 kHz). Devuelve cuantas."""
    import wave  # noqa: PLC0415
    import cri  # noqa: PLC0415  (awo_tools/cri.py, ya en sys.path)
    cpks = sdbh_cpks()
    if not cpks:
        return 0
    voices = cri.voces_sdbh(cpks, clave, alias=alias, max_ms=max_ms)
    if voices:
        os.makedirs(os.path.join(d, "gritos"), exist_ok=True)
    for name, x in voices:
        with wave.open(os.path.join(d, "gritos", "%s.wav" % name), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(16000)
            w.writeframes(x.astype("<i2").tobytes())
    return len(voices)


def source_path(game):
    if game == "b1":
        import b1port  # noqa: PLC0415  (cualquier region: '... Budokai (Europe)...', '(USA)'...)
        p = b1port.find_b1_iso()
        return p if os.path.isfile(p) else None
    if game == "b2":
        import iso  # noqa: PLC0415  (cualquier region)
        return iso.find_game("b2")
    if game == "b3":
        return RESOURCES if os.path.isdir(RESOURCES) else None
    if game == "iw":
        return iw_dir()
    if game == "sb1":
        import iso  # noqa: PLC0415
        return iso.find_game("sb1")
    if game == "sb2":
        import iso  # noqa: PLC0415
        return iso.find_game("sb2")
    if game == "sdbh":
        return sdbh_dir()
    if game == "xv2":                    # Registro y bibliotecas Steam del jugador, solo lectura
        from xeno_importar import buscar_xv2  # noqa: PLC0415
        return buscar_xv2()
    return None


def catalog():
    """prefijo de huesos -> nombre (catalog_b3.cat) e ID de B3 que lo usa."""
    names = {}
    with open(os.path.join(HERE, "catalog_b3.cat"), encoding="utf-8") as fh:
        for ln in fh:
            if ln.startswith("#") or "|" not in ln:
                continue
            b, nm, lab, var, j = ln.rstrip("\n").split("|")[:5]
            names.setdefault(lab.split("_")[0], (nm, int(b)))
    import roster_build  # noqa: PLC0415
    by_fid = {}
    for e in roster_build.DB["ids"]:
        for m in e.get("models") or []:
            if m < 0xFFFFFFFF:
                by_fid.setdefault(m, e["id"])
    return {p: (nm, by_fid.get(b)) for p, (nm, b) in names.items()}


EXTRA_NAMES = {  # personajes que B3 no tiene (prefijos de B2 / IW)
    "XBAB": "Babidi", "XGKG": "Goku GT", "XGKT": "Goku GT", "XVGB": "Baby Vegeta",
    "XS17": "Super 17", "XJNB": "Janemba", "XPKN": "Pikkon", "XPAN": "Pan",
    "XGVT": "Vegeta GT", "XGS2": "Great Saiyaman 2", "XBBR": "Broly Super",
    "XGTA": "Gotan", "XVTO": "Vegito", "XGXL": "Gotenks (adulto)", "XGXG": "Gotenks fantasma",
    "XKBT": "Kibito", "XKOK": "Kibito Kai", "BCDBR": "Dabura (alternativo)", "SNR": "Shenron",
    # fusiones de Yamcha y Tenshinhan (render 2026-10-15: tercer ojo, mechon de Yamcha, chaleco de fusion);
    # XYHS es la version delgada de la fusion fallida, como Fat Gotenks. XGTA = GOTAN (Goku + Mr. Satan, el Gokule de los fans;
    # fila 39 del ELF, modelos 185/186): no es Gogeta.
    "XYMH": "Yamhan", "XYHS": "Yamhan (fusion fallida)",
}
EXTRA_DONORS = {"XRCM": ("Recoome", 21), "XSBM": ("Saibaman", 42), "TSH": ("Tenshinhan", 12)}
# sin ID propio en B3 (fusiones, Babidi, Kibito...): el personaje de B3 mas parecido, con modo hiper
# y definitiva si lo hay (sin esto caian en el 21, Recoome)
SIMILAR_DONOR = {"XBAB": 37, "BCDBR": 37, "XGTA": 0, "XVTO": 7, "XGTX": 8, "XGXL": 8, "XGXG": 8,
                 "XKBT": 16, "XKOK": 16, "XYMH": 12, "XYHS": 12}


def cache_load():
    try:
        with open(CACHE, encoding="utf-8") as fh:
            return json.load(fh)
    except (OSError, ValueError):
        return {}


def cache_save(c):
    os.makedirs(os.path.dirname(CACHE), exist_ok=True)
    with open(CACHE, "w", encoding="utf-8") as fh:
        json.dump(c, fh)


class AfsFile:
    """AFS de PS2 leido en su sitio (fichero suelto o dentro de una ISO)."""

    def __init__(self, path, inner=None):
        self.key = "%s|%s" % (path, inner or "")
        if inner:
            import iso  # noqa: PLC0415
            img = iso.Iso(path)
            self.f = img.open(img.find(inner) or inner)      # sin distinguir mayusculas
        else:
            self.f = open(path, "rb")
        st = os.stat(path)
        self.stamp = "%d-%d" % (st.st_size, int(st.st_mtime))
        self.f.seek(4)
        n = struct.unpack("<I", self.f.read(4))[0]
        self.tab = struct.unpack("<%dI" % (2 * n), self.f.read(8 * n))
        self.n = n

    def entry(self, i):
        self.f.seek(self.tab[2 * i])
        return self.f.read(self.tab[2 * i + 1])

    def head(self, i, size=0x60):
        self.f.seek(self.tab[2 * i])
        return self.f.read(size)


BONE_RE = re.compile(rb"([A-Z0-9]{2,5})_(?:WAIST|HIPS|BODY|HEAD)")


def model_prefix(d):
    m = BONE_RE.search(d)
    return m.group(1).decode() if m else None


def scan_models(afs):
    """[(fid, prefijo)] de los modelos (#AMB [AMO, AMT]) de un AFS, con cache en disco."""
    c = cache_load()
    key = afs.key + "|v3"            # (cache anterior: incluia el #AMB v2 de Shenron)
    hit = c.get(key)
    if hit and hit.get("stamp") == afs.stamp:
        return [tuple(x) for x in hit["models"]]
    out = []
    for i in range(afs.n):
        s = afs.tab[2 * i + 1]
        if s < 60000 or s > 4000000:
            continue
        h = afs.head(i)
        # version 3 = la de los luchadores de PS2; Shenron (B2) es un #AMB v2 que el montaje no lee
        if h[:4] != b"#AMB" or struct.unpack_from("<I", h, 0xC)[0] != 3 or struct.unpack_from("<I", h, 0x10)[0] < 2:
            continue
        o0 = struct.unpack_from("<I", h, 0x20)[0]
        o1 = struct.unpack_from("<I", h, 0x30)[0]
        if o0 + 4 > s or o1 + 4 > s:
            continue
        afs.f.seek(afs.tab[2 * i] + o0)
        t0 = afs.f.read(4)
        afs.f.seek(afs.tab[2 * i] + o1)
        t1 = afs.f.read(4)
        if (t0, t1) != (b"#AMO", b"#AMT"):
            continue
        afs.f.seek(afs.tab[2 * i] + o0)
        p = model_prefix(afs.f.read(o1 - o0))
        if p:
            out.append((i, p))
    c[key] = {"stamp": afs.stamp, "models": out}
    cache_save(c)
    return out


def group_by_character(models):
    """Modelos con el mismo prefijo de huesos = un personaje (sus trajes)."""
    cat = catalog()
    groups = {}
    for fid, p in models:
        groups.setdefault(p, []).append(fid)
    out = []
    for p, fids in groups.items():
        nm, donor = cat.get(p) or EXTRA_DONORS.get(p) or (EXTRA_NAMES.get(p), None)
        if donor is None:
            donor = SIMILAR_DONOR.get(p)
        out.append({"clave": p, "nombre": nm or "Modelo %s" % p, "modelos": fids, "donante": donor})
    # mismo nombre (Gohan adulto / joven...): se distinguen por el personaje de B3 que lo usa
    import roster_build  # noqa: PLC0415
    b3 = {e["id"]: e["name"].title() for e in roster_build.DB["ids"]}
    seen = {}
    for e in out:
        seen.setdefault(e["nombre"].lower(), []).append(e)
    for same in seen.values():
        if len(same) > 1:
            for e in same:
                e["nombre"] += " (%s)" % (b3.get(e["donante"]) if e["donante"] is not None else e["clave"])
    out.sort(key=lambda e: e["nombre"].lower())
    return out


def amb_pair(amo, amt):
    """#AMB PS2 de un modelo a partir de su AMO y su AMT (como los de Budokai 1)."""
    import b3_formato  # noqa: PLC0415
    return b3_formato.amb_build([(amo, 1), (amt, 2)])


# ---------------------------------------------------------------- colecciones (b3)
IW_MODELS = os.path.join(RESOURCES, "All Character Models from IW into AMB format")


def community_files(roots):
    out = {}
    for d in roots:
        for dp, _, files in os.walk(d):
            for fn in files:
                low = fn.lower()
                if low.endswith(".amb") or low.endswith(".amo"):
                    out[os.path.join(dp, fn)] = fn
    return out


SKIP = re.compile(r"scouter|hair\.amb|forearms|\[npc\]|\[cutscene|\[select|\[overworld|question mark|"
                  r"shenron \[|bubbles|giru|kamikaze ghost", re.I)
# orden de las formas (el de los movesets por forma de IW y B3); las demas, detras
FORM_ORDER = ("", "kaioken", "ssj", "ssj2", "ssj3", "ssj4", "lssj")


def form_token(name):
    """'Super Saiyan 1 - Goku' / 'SSJ' -> 'ssj'; 'SSJ3' -> 'ssj3'; 'Kaio Ken' -> 'kaioken'."""
    t = re.sub(r"\s*-\s*.*$", "", str(name or "")).lower()
    if "legendary" in t or "lssj" in t:
        return "lssj"
    if "kaio" in t:
        return "kaioken"
    m = re.search(r"(?:super saiyan|ssj)\s*([1-4])?", t)
    if m:
        return "ssj" + (m.group(1) if m.group(1) and m.group(1) != "1" else "")
    return re.sub(r"[^a-z0-9]", "", t)


def form_pretty(name):
    t = form_token(name)
    if t.startswith("ssj"):
        return "Super Saiyan" + (" " + t[3:] if t[3:] else "")
    return {"kaioken": "Kaioken", "lssj": "Legendary Super Saiyan"}.get(t, str(name).strip() or "Transform")


def donor_by_name(name):
    """ID de B3 cuyo nombre (catalogo) aparece en el del modelo (el mas largo gana)."""
    low = name.lower()
    ids = {}
    for nm, did in catalog().values():
        if did is not None and nm:
            ids[nm.lower()] = min(did, ids.get(nm.lower(), did))
    for alias, did in (("hercule", 14), ("frieza", 27), ("tien", 12), ("captain ginyu", 20),
                       ("kid gohan", 2), ("teen gohan", 3), ("adult gohan", 4), ("kid trunks", 9),
                       ("future trunks", 8), ("majin buu", 34), ("kid buu", 36), ("super buu", 35),
                       # sin casilla propia en B3: el mas parecido (modo hiper, agarre, aura)
                       ("babidi", 37), ("gogeta", 0), ("vegito", 7), ("janemba", 10), ("omega shenron", 41),
                       ("pan", 15), ("pikkon", 11), ("recoome", 21), ("saibaman", 42), ("super 17", 29),
                       ("shenron", 41)):
        ids[alias] = did
    hits = [n for n in ids if n in low]
    return ids[max(hits, key=len)] if hits else None


def community_list(roots):
    """Un personaje por modelo base: 'Goku (GT) (Default).amb' con sus formas
    'Goku (GT) (Default) - SSJ.amb'... (la misma pieza en .amb y .amo cuenta una vez)."""
    items = []
    for path, fn in sorted(community_files(roots).items()):
        if fn.lower().endswith(".amo") and not os.path.exists(os.path.splitext(path)[0] + ".amt"):
            continue
        items.append((fn, path))
    return group_models(items)


# ---------------------------------------------------------------- Infinite World desde su disco
# El ejecutable de IW lleva una tabla de juegos de modelos de 0x54 B por ID (+0 inicio y +4 fin de
# sus filas {#AMO, #AMT, puntero, 0} de 16 B, +8 el ID): filas = trajes x formas. Las formas
# extra van en IDs propios (91 SSJ4 de Goku GT, 92 SSJ4 de Vegeta GT). iw_modelos.json da el
# nombre de cada fila (ID -> [nombre por fila]); los modelos salen siempre del disco del usuario.
IW_NAMES = os.path.join(HERE, "iw_modelos.json")
IW_SET_SIZE = 0x54


def iw_model_sets(elf, seg):
    """{ID: [(#AMO, #AMT) por fila]} de la tabla de juegos de modelos del ejecutable de IW."""
    off, va = seg
    u32 = lambda o: struct.unpack_from("<I", elf, o)[0] if 0 <= o <= len(elf) - 4 else None  # noqa: E731
    in_seg = lambda v: va <= (v or 0) < va + len(elf)                                       # noqa: E731
    base = next((p for p in range(0, len(elf) - IW_SET_SIZE * 12, 4)
                 if all(u32(p + IW_SET_SIZE * k + 8) == k and in_seg(u32(p + IW_SET_SIZE * k))
                        for k in (2, 3, 4, 6, 7, 8, 10))), None)
    if base is None:
        raise ValueError("no encuentro la tabla de modelos en el ejecutable de Infinite World")
    out = {}
    for cid in range(128):
        o = base + IW_SET_SIZE * cid
        if o + IW_SET_SIZE > len(elf):
            break
        a, b = u32(o), u32(o + 4)
        if not (in_seg(a) and a < b and b - a < 0x2000):
            continue
        out[cid] = [struct.unpack_from("<2I", elf, r) for r in range(a - va + off, b - va + off, 16)]
    return out


def iso_list(iw):
    """Lista de IW leida del disco (como community_list; ref de cada forma = ('iw', #AMO, #AMT))."""
    import voces  # noqa: PLC0415
    v = voces.IwVoices(iw)
    if not os.path.isfile(IW_NAMES):
        raise SystemExit(conversion.FALTA)
    names = json.load(open(IW_NAMES, encoding="utf-8"))
    afs = iw_afs(iw)
    items = []
    for cid, rows in iw_model_sets(v.elf, v._seg).items():
        for k, (amo, amt) in enumerate(rows):
            nm = (names.get(str(cid)) or [])[k:k + 1]
            if nm and nm[0] and 0 < amo < afs.n and 0 < amt < afs.n:
                items.append((nm[0] + ".amb", ("iw", amo, amt)))
    return group_models(items)


def group_models(items):
    """[(nombre de fichero, ref)] -> personajes {clave, nombre, ficheros (refs por forma), formas}."""
    groups = {}
    for fn, path in items:
        if SKIP.search(fn):
            continue
        stem = re.sub(r"^\d+[a-z]?\.\s*", "", os.path.splitext(fn)[0]).strip()
        parts = stem.split(" - ")    # 'Goku (EoZ) - (Halo) - SSJ': variante (Halo), forma SSJ
        if len(parts) > 1 and re.match(r"alt colou?r pall?ete$", parts[-1], re.I):
            parts = parts[:-1] + ["(%s)" % parts[-1]]       # 'Cooler - ALT Colour Pallete': paleta, no forma
        if len(parts) > 1 and not parts[-1].startswith("("):
            base, form = " - ".join(parts[:-1]), parts[-1]
            m = re.match(r"(.+?)\s*(\(.+\))$", form)    # 'SSJ (ALT Colour Pallete)': forma SSJ de la variante
            if m:
                base, form = base + " - " + m.group(2), m.group(1)
        else:
            base, form = " - ".join(parts), ""
        g = groups.setdefault(base.lower(), {"nombre": base.replace(" - ", " "), "formas": {}})
        g["formas"].setdefault(form.lower(), path)        # duplicados .amb/.amo: el primero
    out = []
    for k, g in sorted(groups.items()):
        fs = sorted(g["formas"], key=lambda f: (FORM_ORDER.index(form_token(f)) if form_token(f) in FORM_ORDER
                                                 else len(FORM_ORDER), f))
        files = [g["formas"][f] for f in fs]
        nm = re.sub(r"\s*\((default|default armour)\)", "", g["nombre"], flags=re.I).strip()
        out.append({"clave": "c:" + k, "nombre": nm, "ficheros": files, "formas": fs, "donante": donor_by_name(nm)})
    return out


def community_model(path):
    if isinstance(path, (tuple, list)):          # ('iw', #AMO, #AMT): modelo del disco de IW
        afs = iw_afs(source_path("iw"))
        return amb_pair(afs.entry(path[1]), afs.entry(path[2]))
    if path.lower().endswith(".amo"):
        return amb_pair(open(path, "rb").read(), open(os.path.splitext(path)[0] + ".amt", "rb").read())
    return open(path, "rb").read()


# ---------------------------------------------------------------- Shin Budokai (PSP) y Heroes (PC)
# codigo de 3 letras (SB y SDBH usan los mismos) -> (nombre, ID de B3 donante: hiper, agarre...)
SB_CHARS = {
    "GOK": ("Goku", 0), "VGT": ("Vegeta", 7), "PIC": ("Piccolo", 11), "KLL": ("Krillin", 10),
    "GHM": ("Teen Gohan", 3), "GHL": ("Adult Gohan", 4), "GHF": ("Future Gohan", 4), "TRX": ("Future Trunks (sword)", 8),
    "TRF": ("Future Trunks (melee)", 8), "FRZ": ("Frieza", 27), "CEL": ("Cell", 33), "COO": ("Cooler", 38),
    "BRL": ("Broly", 40), "18G": ("Android 18", 30), "BUS": ("Kid Buu", 36), "BUL": ("Majin Buu", 34),
    "BUM": ("Super Buu", 35), "BDK": ("Bardock", 39), "DBR": ("Dabura", 37), "GGT": ("Gogeta", 7),
    "VTO": ("Vegito", 7), "GTX": ("Gotenks", 6), "JNB": ("Janemba", 10), "PKH": ("Pikkon", 11),
    # solo en SDBH (identificados por render 2026-10-15; sin golpes de SB: los del donante)
    "GKB": ("Goku Black", 0), "KMS": ("Master Roshi", 10), "BLS": ("Beerus", 16), "ZMS": ("Zamasu", 16),
    "ZMU": ("Fused Zamasu", 16),
}
# Regla del usuario (31/10, igual que IW y B2): el personaje de SB que ya existe en B3 HD lleva de serie el modelo de B3
# HD del mismo traje, forma a forma, con los golpes de SB. Entradas de data_cmn del jugador, comparadas una a una con los
# modelos de SB (BCxxxB00, B01...). Fuera de la tabla (GHF, JNB, PKH), el modelo de SB.
SB_MODELOS_B3 = {
    "GOK": [264, 265, 266, 267, 268], "VGT": [416, 417, 419], "PIC": [350, 350], "KLL": [327],
    "GHM": [235, 236, 237], "GHL": [228, 229, 230], "TRX": [390, 391], "TRF": [394, 395],
    "FRZ": [184, 185], "CEL": [148], "COO": [166, 167, 168], "BRL": [119, 120], "18G": [80],
    "BUS": [141], "BUL": [128], "BUM": [133], "BDK": [99], "DBR": [176], "GGT": [217],
    "VTO": [438, 439], "GTX": [305, 306, 307],
}
SB_MODELO_V = 2
SB_NEW = {"GHF", "TRF", "GGT", "VTO", "GTX", "JNB", "PKH", "GKB", "KMS", "BLS", "ZMS", "ZMU"}  # sin casilla en B3
# El resto de SDBH (solo modelo; golpes del donante). Nombres identificados mirando el render de cada codigo
# (2026-10-15, hojas en <trabajo>\modkit\sdbh\hoja_*.png); variantes dudosas = "Personaje (CODIGO)". Los que
# no estan salen como "Heroes CODIGO" con Goku de donante. Donante: el de su familia (cuerpo y agarre parecidos).
SDBH_CHARS = {
    "16G": ("Android 16", 28), "17G": ("Android 17", 29), "20G": ("Dr. Gero", 32), "21G": ("Android 21", 30),
    "1SD": ("Omega Shenron", 41), "G13": ("Android 13", 29), "G14": ("Android 14", 28), "G15": ("Android 15", 29),
    "G19": ("Android 19", 32), "G2K": ("Dr. Gero (G2K)", 32), "G6K": ("Android 16 (G6K)", 28),
    "G7K": ("Android 17 (G7K)", 29), "G8K": ("Android 18 (G8K)", 30), "HF7": ("Hell Fighter 17", 29),
    "S13": ("Super Android 13", 28), "S17": ("Super 17", 29), "ARL": ("Arale", 1), "BAB": ("Babidi", 14),
    "BIB": ("Bibidi", 14), "BLM": ("Bulma", 15), "BGN": ("Gine", 15), "BVK": ("King Vegeta", 7), "CAB": ("Cabba", 7),
    "CHI": ("Chilled", 27), "CLD": ("King Cold", 27), "CLI": ("Cheelai", 15), "CLJ": ("Cell Jr.", 43),
    "CLO": ("Cell (CLO)", 33), "CLX": ("Cell X", 33), "DBX": ("Dabura (Xeno)", 37), "DDR": ("Dodoria", 19),
    "DMG": ("Demigra", 37), "DSP": ("Dyspo", 0), "FUU": ("Fu", 0), "GAS": ("Spice", 0), "GNY": ("Ginyu", 20),
    "GRD": ("Guldo", 21), "JES": ("Jeice", 20), "ZBN": ("Zarbon", 38), "GS3": ("Great Saiyaman 3", 5),
    "GS4": ("Great Saiyaman 4", 5), "GTN": ("Goten", 6), "GHS": ("Kid Gohan", 2), "GHG": ("Gohan (GHG)", 4),
    "HDG": ("Hirudegarn", 40), "HIT": ("Hit", 0), "HOI": ("Hoi", 32), "JAK": ("Jaco", 10), "JKC": ("Jackie Chun", 10),
    "JNO": ("Xeno Janemba", 10), "JNH": ("Janemba (JNH)", 10), "JBB": ("Janemba (JBB)", 10),
    "JBH": ("Janemba (JBH)", 10), "JBY": ("Janemba (JBY)", 10), "KBT": ("Kibito", 16), "MAI": ("Mai", 15),
    "MRK": ("Marcarita", 15), "NAP": ("Nappa", 19), "PAN": ("Pan", 15), "PCK": ("Kami", 11),
    "PC3": ("Demon King Piccolo", 11), "PKK": ("Super Pikkon", 11), "PUI": ("Pui Pui", 10), "QUI": ("Cui", 7),
    "RAD": ("Raditz", 18), "RCM": ("Recoome", 21), "RUM": ("Rumsshi", 16), "SBM": ("Saibaman", 42),
    "STN": ("Hercule", 14), "TAP": ("Tapion", 8), "TLH": ("Turles", 0), "TLO": ("Turles (TLO)", 0),
    "TLS": ("Turles (TLS)", 0), "TOP": ("Toppo", 21), "TPC": ("Cyborg Tao", 12), "TPI": ("Tao Pai Pai", 12),
    "TRS": ("Kid Trunks", 9), "TRO": ("Trunks (TRO)", 8), "TSH": ("Tien", 12), "TUR": ("Master Shen", 12),
    "TWA": ("Towa", 15), "UUB": ("Uub", 17), "UBL": ("Uub (UBL)", 17), "VBY": ("Baby Vegeta", 7), "VDL": ("Videl", 15),
    "VGO": ("Vegeta (VGO)", 7), "VGS": ("Vegeta (VGS)", 7), "VGX": ("Vegeta (VGX)", 7), "VTX": ("Vegito (VTX)", 7),
    "WIS": ("Whis", 16), "YMC": ("Yamcha", 13), "ZGY": ("Zangya", 15), "ZNO": ("Zeno", 2), "ZRN": ("Jiren", 21),
    "BGK": ("Goku (BGK)", 0), "GKG": ("Goku (GKG)", 0), "GKM": ("Goku (GKM)", 0), "GKO": ("Goku Xeno", 0),
    "GKS": ("Goku (GKS)", 0), "KSA": ("Bardock (KSA)", 39), "KSB": ("Bardock (KSB)", 39), "BRH": ("Broly (BRH)", 40),
    "BUO": ("Dark Demon God Buu", 35), "CBU": ("Kid Buu (CBU)", 36), "FRF": ("Frieza (FRF)", 27),
    "FRO": ("Frieza (FRO)", 27), "FST": ("Frost", 27), "GGO": ("Gogeta Xeno", 7),
    **{"SD%d" % n: ("Shadow Dragon %d-Star" % n, 41) for n in range(1, 8)},
    **{"OS" + c: ("Great Ape (OS%s)" % c, 40) for c in "ABDGHKLMRSTX"},
}
SDBH_IN_B3 = {"16G", "17G", "20G", "1SD", "CLJ", "GNY", "GTN", "GHS", "NAP", "RAD", "RCM", "SBM", "STN", "TRS",
              "TSH", "UUB", "VDL", "YMC", "GRD", "JES", "ZBN", "DDR", "G19"}     # ya en B3: nombre sugerido + " SDBH"
MAX_FORMS = 6


def awo_tool(name):
    """Ruta de una herramienta de awo_tools si ya tiene linea de comandos (__main__); si no, None."""
    p = os.path.join(ROOT, "awo_tools", name)
    try:
        with open(p, encoding="utf-8", errors="replace") as fh:
            return p if "__main__" in fh.read() else None
    except OSError:
        return None


def run_tool(path, args, what):
    """Ejecuta una herramienta (el mismo Python); su salida va al registro. Error -> excepcion."""
    import subprocess  # noqa: PLC0415
    import roster_build as rb  # noqa: PLC0415
    r = subprocess.run([sys.executable, path] + [str(x) for x in args], capture_output=True, text=True,
                       encoding="utf-8", errors="replace", env=dict(os.environ, PYTHONIOENCODING="utf-8"))
    for ln in (r.stdout + r.stderr).strip().splitlines()[-8:]:
        rb.log("   %s: %s" % (what, ln))
    if r.returncode != 0:
        raise RuntimeError("%s fallo (codigo %d)" % (what, r.returncode))


class SbAfs:
    """data_btl_cmn.afs de una ISO de PSP (con tabla de nombres de 48 B), leido en su sitio."""

    def __init__(self, iso_path):
        import iso  # noqa: PLC0415
        img = iso.Iso(iso_path)
        self.f = img.open(img.find("data_btl_cmn.afs"))
        self.f.seek(4)
        n = struct.unpack("<I", self.f.read(4))[0]
        self.tab = [struct.unpack("<II", self.f.read(8)) for _ in range(n)]
        noff, nsz = struct.unpack("<II", self.f.read(8))
        self.names = [""] * n
        if noff and nsz == 48 * n:
            self.f.seek(noff)
            blob = self.f.read(nsz)
            self.names = [blob[48 * i:48 * i + 32].split(b"\0")[0].decode("ascii", "replace") for i in range(n)]

    def entry(self, i):
        self.f.seek(self.tab[i][0])
        return self.f.read(self.tab[i][1])


def sb_list(game):
    """BC<XXX>.amb (moveset), BC<XXX>B0n.amb (modelos: formas) y BC<XXX>M<n>.amb por personaje."""
    afs = SbAfs(source_path(game))
    chars = {}
    for i, nm in enumerate(afs.names):
        m = re.match(r"BC(\w{3})(B\d\d|M\d)?\.amb$", nm, re.I)
        if not m or m.group(1).upper() == "CMN":
            continue
        c = chars.setdefault(m.group(1).upper(), {"modelos": [], "forma_m": [], "moveset": None})
        part = (m.group(2) or "").upper()
        if not part:
            c["moveset"] = i
        else:
            c["modelos" if part.startswith("B") else "forma_m"].append(i)
    out = []
    for code, c in chars.items():
        nm, donor = SB_CHARS.get(code, ("SB %s" % code, None))
        out.append(dict(c, clave=code, nombre=nm, donante=donor, nuevo=code in SB_NEW))
    out.sort(key=lambda e: e["nombre"].lower())
    return out


def sdbh_list():
    """Todos los personajes de SDBH: model/bc<xxx>/bc<xxx>bNN (una carpeta por forma). Antes solo los de SB_CHARS
    (24): Xeno Janemba y los demas solo entraban convirtiendo a mano."""
    root = os.path.join(source_path("sdbh") or "", "model")
    out = []
    for d in sorted(glob.glob(os.path.join(root, "bc*"))):
        code = os.path.basename(d)[2:].upper()
        forms = sorted(glob.glob(os.path.join(d, "bc%sb[0-9][0-9]" % code.lower())))
        if not forms:
            continue
        if code in SB_CHARS:
            (nm, donor), new = SB_CHARS[code], code in SB_NEW
        else:
            (nm, donor), new = SDBH_CHARS.get(code, ("Heroes %s" % code, 0)), code not in SDBH_IN_B3
        out.append({"clave": code, "nombre": nm, "carpetas": forms, "donante": donor, "nuevo": new})
    out.sort(key=lambda e: e["nombre"].lower())
    return out


def sdbh_formas(e, seleccion, limite):
    """bCT: C es la serie de vestuario, T la variante. No saltar a otra serie."""
    if seleccion and '+' in seleccion:
        series = seleccion.split('+')
        if (len(series) > MAX_COSTUMES or len({s[0] for s in series if s}) != len(series)
                or len({len(s.split(',')) for s in series}) != 1):
            raise SystemExit('Heroes: hasta %d trajes distintos con el mismo numero de formas.' % MAX_COSTUMES)
        return [f for s in series for f in sdbh_formas(e, s, limite)]
    por_id = {os.path.basename(d)[-2:]: d for d in e['carpetas']}
    ids = seleccion.split(',') if seleccion else [k for k in por_id if k[0] == min(por_id)[0]][:limite]
    if not ids or any(k not in por_id for k in ids) or len({k[0] for k in ids}) != 1 or len(set(ids)) != len(ids):
        raise SystemExit('Heroes: elige formas distintas de un solo traje con --opcion formas=NN,NN. Disponibles: '
                         + ','.join(por_id))
    if len(ids) > limite:
        raise SystemExit('Heroes: el donante admite %d formas, pediste %d. Elige otro donante o menos formas.' %
                         (limite, len(ids)))
    return [por_id[k] for k in ids]


def sb_moveset_ready():
    return awo_tool("sbport.py") is not None


def sb_game_of(code):
    """Juego de SB que trae el moveset de un codigo (Another Road primero)."""
    for g in ("sb2", "sb1"):
        if source_path(g):
            try:
                if any(x["clave"] == code and x["moveset"] is not None for x in sb_list(g)):
                    return g
            except (OSError, ValueError):
                continue
    return None


def voice_key(sb_game, code):
    """voces = "sb1:XXX" / "sb2:XXX" (voces.py -> sb_voces.py; los gritos siguen a las voces de SB en
    roster_build). Antes se buscaba el texto '"sb1:' en voces.py y SB1 se quedaba sin voces."""
    return '"%s:%s"' % (sb_game, code) if sb_game in ("sb1", "sb2") and code else None


def sb_import(game, e, donor, work, us, solo_modelos=False, golpes_sb=None):
    """Modelos (+ golpes, camara y tecnicas de SB si sbport esta listo) -> (modelos, formas,
    claves toml, {ruta en el mod: fichero})."""
    import roster_build as rb  # noqa: PLC0415
    dn = next(x for x in rb.DB["ids"] if x["id"] == donor)
    models = []
    if game == "xv2":                    # E3: una forma de XV2 = un traje; golpes y voces del donante
        if e["clave"] in ("GOK", "VGT", "PIC"):
            from xeno_importar import convert  # noqa: PLC0415
            out, report, entry = convert(e["clave"], donor, os.path.join(us or rb.default_us(), "data_cmn.afs"), work)
            return [str(out)], 1, {}, {}  # SCD horneadas, no fisica del donante
        sys.path.insert(0, os.path.join(HERE, "xv2"))
        import xv2_fuente  # noqa: PLC0415
        from xeno_importar import fuente_legacy  # noqa: PLC0415
        with fuente_legacy():
            tpl = xv2_fuente.plantilla_donante(donor, us, os.path.join(work, "plantilla.bin"))
            for k, forma in enumerate(e["modelos"][:1]):      # las demas "formas" de XV2 son trajes alternativos, no transformaciones
                out = os.path.join(work, "traje%d.bin" % (k + 1))
                xv2_fuente.convertir_forma(e["clave"], forma, tpl, out)
                models.append(out)
        return models, 1, {"fisica": '"donante"'}, {}
    if game == "sdbh":
        import afs_pair  # noqa: PLC0415
        conv = awo_tool("sdbh_model.py")
        if not conv:
            raise SystemExit("ERROR: el conversor de modelos de Heroes (awo_tools/sdbh_model.py) aun no esta listo")
        tpl = os.path.join(work, "plantilla.bin")      # esqueleto y materiales HD del donante
        with open(tpl, "wb") as fh:
            fh.write(bytes(afs_pair.hd(dn["models"][0], region=us or afs_pair.HD_US)))
        for k, folder in enumerate(e["carpetas"]):
            out = os.path.join(work, "traje%d.bin" % (k + 1))
            # manos en reposo (studies 6/04): el horneado de pose abria la muneca
            extra = ["--manga-lisa"] if e.get("manga_lisa") else []
            run_tool(conv, ["convertir", folder, tpl, out, "--manos", "reposo", *extra], "sdbh_model")
            models.append(out)
    else:
        import psp_amo  # noqa: PLC0415
        afs = SbAfs(source_path(game))
        # "solo_modelos" es la opcion de ver el cuerpo de SB (con B3 HD y golpes del donante seria el nativo repetido)
        nat = None if solo_modelos else SB_MODELOS_B3.get(e["clave"])
        cmn = rb.Afs(os.path.join(us or rb.default_us(), "data_cmn.afs"), work) if nat else None
        for k, i in enumerate(e["modelos"][:MAX_FORMS]):
            if nat and k >= len(nat):
                break
            out = os.path.join(work, "traje%d.bin" % (k + 1))
            with open(out, "wb") as fh:
                fh.write(cmn.entry(nat[k]) if nat else psp_amo.convert_model(afs.entry(i)))
            models.append(out)
        if nat:
            rb.log("modelo de Budokai 3 HD (%s) con los golpes de Shin Budokai" % nat[:len(models)])
    # SB solo necesita los modelos del primer traje; los demas comparten su moveset.
    extras = []
    if game == 'sdbh' and 'por_traje' in e:
        models, extras = models[:e['por_traje']], models[e['por_traje']:]
    keys, files = {}, {}
    code = golpes_sb or e["clave"]
    sbg = (game if game != "sdbh" else sb_game_of(code)) if sb_moveset_ready() and not solo_modelos else None
    if golpes_sb and not sbg:
        raise SystemExit('Heroes: no encuentro los golpes de %s. Comprueba lista sb2 o lista sb1.' % code)
    modelo_b3 = {"modelo_b3": "true"} if game != "sdbh" and not solo_modelos and SB_MODELOS_B3.get(e["clave"]) else {}
    if sbg:
        try:
            out = os.path.join(work, "sbport")
            run_tool(awo_tool("sbport.py"), ["--juego", sbg, "--personaje", code, "--donante", donor,
                                             "--salida", out, "--modelos"] + models, "sbport")
            anm, cam = os.path.join(out, "anm_forma1.bin"), os.path.join(out, "camara.bin")
            if not (os.path.isfile(anm) and os.path.isfile(cam)):
                raise RuntimeError("sbport no dejo anm_forma1.bin y camara.bin en %s" % out)
            tec, evo_anm = awo_tool("sb_tecnicas.py"), []
            if tec:
                try:
                    t = os.path.join(work, "tecnicas")
                    run_tool(tec, ["aplicar", "--personaje", code, "--juego", sbg, "--donante", donor,
                                   "--moveset", out, "--salida", t], "sb_tecnicas")
                    got = [os.path.join(t, n) for n in ("tecnicas.bin", "anm_forma1.bin", "camara.bin")]
                    if not all(os.path.isfile(p) for p in got):
                        raise RuntimeError("sb_tecnicas no dejo tecnicas.bin, anm_forma1.bin y camara.bin")
                    files["moveset/tecnicas.bin"], anm, cam = got     # moveset con las tecnicas aplicadas
                    keys["tecnicas"] = '"moveset/tecnicas.bin"'
                    # tecnicas que evolucionan con la forma: un moveset por forma (anm_formaK)
                    # (las formas que falten usan el de la forma 1: ahi ninguna tecnica cambia)
                    for k in range(2, len(models) + 1):
                        p = os.path.join(t, "anm_forma%d.bin" % k)
                        if not os.path.isfile(p):
                            break
                        evo_anm.append(p)
                    if os.path.isfile(os.path.join(t, "capsulas.toml")):   # nombres oficiales (propuesta)
                        files["capsulas.toml"] = os.path.join(t, "capsulas.toml")
                    if os.path.isfile(os.path.join(t, "definitiva.json")):   # su definitiva, traducida
                        files["moveset/definitiva.json"] = os.path.join(t, "definitiva.json")
                        keys["definitiva_animaciones"] = '"moveset/definitiva.json"'
                except Exception as ex:  # noqa: BLE001
                    rb.log("aviso: tecnicas de SB sin portar, se usan las del donante (%s)" % ex)
            # formas: las del donante como maximo (el runtime no pasa de ellas; sin su P+K+G no se
            # llega a las demas: Androide 18, los Buu); los modelos de mas no se montan
            nf = max(1, min(len(models), int(dn.get("forms") or 1)))
            if nf < len(models):
                rb.log("el donante tiene %d formas: se usan los %d primeros modelos" % (nf, nf))
                models = models[:nf]
                evo_anm = evo_anm[:nf - 1]
            rel = ["moveset/anm_forma1.bin"]
            files.update({rel[0]: anm, "moveset/camara.bin": cam})
            for k, p in enumerate(evo_anm):
                rel.append("moveset/anm_forma%d.bin" % (k + 2))
                files[rel[-1]] = p
            keys.update(moveset=str_list(rel), camara='"moveset/camara.bin"')
            if len(models) > 1:          # claves del agente de formas (docs/03_formatos/FORMAS_Y_KI.md)
                keys.update(formas=str(len(models)), transformacion='"donante"')
            keys["fisica"] = '"donante"'    # colas del cinturon y pelo con la fisica del donante
            keys.update(modelo_b3)
            vk = voice_key(sbg, code) if code == e['clave'] else None
            if vk:
                keys["voces"] = vk
            rb.log("golpes, combos y camara de %s (%s)" % ("Shin Budokai" if sbg == "sb1" else "Another Road",
                                                           code))
            return models + extras, len(models), keys, files
        except Exception as ex:  # noqa: BLE001
            if golpes_sb:
                raise SystemExit('Heroes: no se pudo montar el moveset pedido de %s: %s' % (code, ex)) from ex
            rb.log("aviso: golpes de SB sin portar (%s): se usan los del donante" % ex)
            keys, files = {}, {}
    forms = max(1, min(len(models), int(dn.get("forms") or 1)))   # el runtime solo reduce las del donante
    if forms < len(models):
        rb.log("el donante tiene %d formas: se usan los %d primeros modelos" % (forms, forms))
    return models[:forms] + extras, forms, dict(keys, **modelo_b3), files


def iw_donor_forms(donor, fnames):
    """Formas de combate del donante para las de un personaje de IW (por nombre: SSJ, SSJ3,
    SSJ4...; si no, la siguiente libre) -> ([i0, i1...] = formas_donante, cuantas por nombre).
    La 1a es la normal salvo que su nombre case (Gogeta empieza en SSJ: con su aura dorada)."""
    import roster_build as rb  # noqa: PLC0415
    caps = rb.IDS[donor].get("form_caps") or [0]
    names = rb.b3_cap_names()
    toks = [None] + [form_token(names.get(x) or "") if x else None for x in caps[1:]]
    fd, used, exact = [], set(), 0
    for k, nm in enumerate(fnames):
        t = form_token(nm)
        i = next((i for i in range(1, len(caps)) if i not in used and t and toks[i] == t), None)
        if i is not None:
            exact += 1
        elif k == 0:
            i = 0
        else:
            i = next((i for i in range(1, len(caps)) if i not in used and caps[i]), None)
        if i is None:
            break
        fd.append(i)
        used.add(i)
    return fd, exact


def iw_best_donor(donor, fnames):
    """El donante propuesto si tiene sitio para todas las formas; si no, el personaje de B3 que
    mas formas cubre (y mas por nombre): Gohan adulto con el traje del Gran Saiyaman (SSJ) no
    cabe en el Gran Saiyaman (1 forma) -> Gohan adulto. -> (donante, formas_donante)."""
    import roster_build as rb  # noqa: PLC0415
    fd, exact = iw_donor_forms(donor, fnames)
    if len(fd) >= len(fnames):
        return donor, fd
    best = (len(fd), exact, 1, donor, fd)      # empate: el propuesto; luego el ID mas cercano
    for d in range(44):
        if d == donor or not (rb.IDS.get(d) or {}).get("form_caps") or rb.IDS[d].get("cam") is None:
            continue
        f2, e2 = iw_donor_forms(d, fnames)
        cand = (len(f2), e2, -abs(d - donor) - (d > donor) * 0.5, d, f2)
        if cand[:3] > best[:3]:
            best = cand
    return best[3], best[4]


def sb_transform_caps(donor, forms, nombres=()):
    """Texto TOML de las [[capsula]] de transformacion (formas 1..n-1) con el nombre de las del donante
    (lista de B3); sin `ki`: la plantilla es la capsula nativa del donante para esa forma (sus barras)."""
    import roster_build as rb  # noqa: PLC0415
    dn = next(x for x in rb.DB["ids"] if x["id"] == donor)
    ids = (dn.get("skills") or {}).get("transformaciones") or []
    lst = os.path.join(RESOURCES, "Budokai_3_Capsules_IDs.txt")
    names = rb.read_name_list(lst)[0] if os.path.isfile(lst) else {}
    out = []
    for k in range(1, forms):
        nm = names.get(ids[k - 1] if k - 1 < len(ids) else None) or "Form %d" % (k + 1)
        if nombres:
            nm = nombres[k - 1]
        out.append('\n[[capsula]]\nnombre = %s\ntipo = "transformacion"\nforma = %d\n' % (json.dumps(nm), k))
        rb.log("capsula de transformacion: %s (forma %d)" % (nm, k))
    return "".join(out)


# ---------------------------------------------------------------- fuentes
def b1_list():
    import b1port  # noqa: PLC0415
    b1 = b1port.B1(source_path("b1"))
    out = []
    for i, nm in enumerate(B1_NAMES):
        r = b1.record(i)
        ms = [m for m in dict.fromkeys(r["models"]) if m > 0]
        out.append({"clave": str(i), "nombre": nm, "modelos": ms, "donante": B1_DONOR[i]})
    return out


# Bu absorbido de B2: prefijo de huesos -> (fila del ELF, entrada del paquete en DATA_CMN). Solo el modelo: el moveset, del donante.
BU_ABSORBIDO = {"XBVG": (49, 120), "XBCL": (50, 97), "XBFR": (51, 99), "XBYM": (52, 122)}


def b2_wigs(clave):
    """Pelucas (pelo + cara, huesos X<P>_S0n_WIG) de un personaje de B2: {forma (0 normal, 1 SSJ...): entrada}."""
    import b1port  # noqa: PLC0415
    b2 = b1port.B2(source_path("b2"))
    pre = clave.lstrip("X")
    out = {}
    for i, (p, form) in sorted(b2.wigs().items()):
        if p == pre:
            out.setdefault(form, i)
    return out


def iw_ports():
    """Ports IW -> B3 de la comunidad: {nombre en minusculas: carpeta B3}."""
    out = {}
    for d in sorted(glob.glob(os.path.join(PORTS, "*"))):
        b3 = os.path.join(d, "B3")
        if os.path.isdir(b3):
            out[os.path.basename(d).lower()] = b3
    return out


def port_for(name, ports=None):
    ports = iw_ports() if ports is None else ports
    norm = re.sub(r"[^a-z0-9]", "", re.sub(r"\(alt colou?r pallete\)", "", name.lower()))
    return next((p for k, p in ports.items() if norm == re.sub(r"[^a-z0-9]", "", k)), None)


# Tabla de personajes del ejecutable de IW (SLUS_218.42, USA; RE 2026-10-09): registro de
# 0x190 B por ID de IW con los fids del moveset de cada forma (+0x120, 8 x u32) y la camara
# (+0x140); el BSP de tecnicas en otra tabla por ID. Los ports de la comunidad (Janemba, Pikkon,
# Pan...) son estos mismos bins tal cual, con un hijo #AML en la camara.
IW_REC_SIZE, IW_IDS = 0x190, 80
AML = b"#AML\x03"
_IW_CACHE = {}


def iw_afs(iw):
    """DATA_CMN.AFS de Infinite World, de su carpeta extraida o de su ISO."""
    if os.path.isfile(iw):
        return AfsFile(iw, "/USR/DATA_CMN.AFS")
    usr = next((os.path.join(iw, d) for d in os.listdir(iw) if d.lower() == "usr"), os.path.join(iw, "USR"))
    return AfsFile(next((os.path.join(usr, f) for f in os.listdir(usr) if f.lower() == "data_cmn.afs"),
                        os.path.join(usr, "DATA_CMN.AFS")) if os.path.isdir(usr) else os.path.join(usr, "DATA_CMN.AFS"))


def _kid_magics(afs, i):
    """Magics de los hijos de una entrada #AMB del AFS (sin leerla entera)."""
    head = afs.head(i, 0x40)
    if head[:4] != b"#AMB":
        return set()
    n, tbl = struct.unpack_from("<II", head, 0x10)
    if not 0 < n < 64:
        return set()
    t = afs.head(i, tbl + 16 * n)[tbl:]
    out = set()
    for k in range(n):
        off, size = struct.unpack_from("<II", t, 16 * k)
        if size and off + 4 <= afs.tab[2 * i + 1]:
            afs.f.seek(afs.tab[2 * i] + off)
            out.add(afs.f.read(4))
    return out


def iw_tables(elf, afs):
    """(offset de la tabla de personajes, offset de la tabla de BSP) del ejecutable de IW, por
    contenido (valen la version americana y la europea; en SLUS_218.42 = 0x34FB20 y 0x348D94):
    registro de 0x190 B por ID con id << 16 en +8 (IDs 2, 10, 11, 20 y 40), camara (#AMC) en
    +0x140; la de BSP es la lista de u32 por ID que apunta a #AMB con efectos (#AME)."""
    def u32(o):
        return struct.unpack_from("<I", elf, o)[0] if 0 <= o <= len(elf) - 4 else None
    rec = None
    for p in range(0, len(elf) - IW_REC_SIZE * 41, 4):
        if u32(p + 8 + IW_REC_SIZE * 2) == 2 << 16 and all(
                u32(p + 8 + IW_REC_SIZE * k) == k << 16 for k in (10, 11, 20, 40)):
            rec = p
            break
    if rec is None:
        raise ValueError("no encuentro la tabla de personajes en el ejecutable de Infinite World")
    ids = [k for k in range(IW_IDS) if 0 < (u32(rec + IW_REC_SIZE * k + 0x140) or 0) < afs.n]
    bsp_like = {}

    def is_bsp(v):
        if v not in bsp_like:
            bsp_like[v] = 0 < v < afs.n and b"#AME" in _kid_magics(afs, v)
        return bsp_like[v]
    best, best_n = None, 0
    if not ids:
        raise ValueError("tabla IW sin personajes validos: revisar ELF y AFS de la misma region")
    k0 = ids[0]
    for q in range(0, len(elf) - 4, 4):
        v = u32(q)
        if not (0 < v < afs.n) or not is_bsp(v):
            continue
        t = q - 4 * k0
        n = sum(1 for k in ids[:12] if is_bsp(u32(t + 4 * k) or 0))
        if n > best_n:
            best, best_n = t, n
            if n == len(ids[:12]):
                break
    return rec, best


def iw_movesets(iw=None, *, pulido=False):
    """{ID de IW: {"cam": fid, "anm": [fid por forma], "bsp": fid o None}} (cualquier region,
    carpeta o ISO)."""
    iw = iw or source_path("iw")
    if not iw:
        return {}
    cache_key = (iw, 'pulido') if pulido else iw
    if cache_key in _IW_CACHE:
        return _IW_CACHE[cache_key]
    import voces  # noqa: PLC0415
    files = voces.GameFiles(iw)
    elf = files.elf()
    if not elf:
        return {}
    d = files.read(elf)
    afs = iw_afs(iw)
    rec, bsp_t = iw_tables(d, afs)
    out = {}
    # La fila del moveset k precede a la ficha k+1 (iw_form_data). Para
    # Goku, ficha 0, la primera cámara está antes del ancla, no en la fila
    # vacía 0. Solo el banco v2 amplía la tabla; no desplazar las otras claves.
    for cid in range(-1 if pulido else 0, IW_IDS):
        r = rec + IW_REC_SIZE * cid
        if cid < 0 and (r < 0 or bsp_t is None or bsp_t < 4):
            continue
        cam = struct.unpack_from("<I", d, r + 0x140)[0]
        # por forma (como el anm de B3: la 1a completa, las demas solo #BSK con los golpes que
        # cambian sobre ella); un hueco en medio = la de la forma 1
        anm = [x if 0 < x < afs.n else 0 for x in struct.unpack_from("<8I", d, r + 0x120)]
        while anm and not anm[-1]:
            anm.pop()
        anm = [x or anm[0] for x in anm]
        if not (0 < cam < afs.n and anm) or b"#AMC" not in afs.head(cam, 0x200):
            continue
        bsp = struct.unpack_from("<I", d, bsp_t + 4 * cid)[0] if bsp_t is not None else 0
        if cid < 0 and (not anm[0] or b"#BSK" not in _kid_magics(afs, anm[0]) or
                        not 0 < bsp < afs.n or b"#AME" not in _kid_magics(afs, bsp)):
            continue
        out[cid] = {"cam": cam, "anm": anm, "bsp": bsp if 0 < bsp < afs.n else None}
    _IW_CACHE[cache_key] = out
    return out


def iw_id_of_model(model, iw=None, ms=None):
    """ID de IW de un modelo de la coleccion (#AMB [AMO, AMT]): su #AMO esta en DATA_CMN justo
    antes de la camara de su personaje (modelos, camara, bocas, moveset)."""
    import b3_formato  # noqa: PLC0415
    amo = next((k for k, t in b3_formato.amb_kids(model) if k[:4] == b"#AMO"), None)
    iw = iw or source_path("iw")
    if amo is None or not iw:
        return None
    afs = iw_afs(iw)
    hit = next((i for i in range(afs.n) if afs.tab[2 * i + 1] == len(amo) and afs.head(i, 4096) == amo[:4096]), None)
    if hit is None:
        return None
    ms = iw_movesets(iw) if ms is None else ms
    after = sorted((v["cam"], k) for k, v in ms.items() if v["cam"] > hit)
    return after[0][1] if after else None


# Modelos compartidos: el de Gogeta SSJ4 esta en los juegos 68 y 70; el 70 (Gogeta SS4, moveset 69 + 1) tiene su moveset,
# su guion y sus tecnicas. La camara que sigue al modelo en el AFS es la del 68. ponytail: lista a mano, es el unico caso.
B2_MOVESET_DE = {"YHS": "YMH"}   # modelo de B2 sin moveset propio -> el de su personaje (misma fusion, mismos 51 huesos)
IW_MOVESET_DE = {"c:gogeta ss4": 69, "c:gogeta ss4 (alt colour pallete)": 69}
COLAS = ("LOBI1", "ROBI1", "OBI1")   # raices de las colas del cinturon (OBI1 = Gotenks de SB)


def iw_form_data(cid, iw=None):
    """Datos por forma del ejecutable de IW del personaje `cid` (fila de la tabla: el moveset k de iw_movesets es el de
    cid = k + 1). Decompilado: X+0x1D78 = registro - 0x70, +0xF8 = puntero por forma a {u16 potencia, u16 barras de ki,
    u16, u16}; barras x 1000 = ki al empezar y al que tiende. Antes, en el registro +8, las filas de formas (16 B: u16
    capsula, ID, indice, u8 tipo). Tipos 1/4/7/8 de otro ID = el resto de la fusion; 3 = la fusion, cuyo ki 0 es "baja
    hasta deshacerse" (sin dato para un port normal). -> (barras por forma, IDs ajenos)."""
    iw = iw or source_path("iw")
    import voces  # noqa: PLC0415
    v = voces.IwVoices(iw)
    d, (off, va) = v.elf, v._seg
    r = iw_tables(d, iw_afs(iw))[0] + IW_REC_SIZE * cid
    nf = min(8, struct.unpack_from("<H", d, r + 6)[0])
    filas = [struct.unpack_from("<HHHB", d, r + 8 + 16 * f) for f in range(nf)]
    ajenos = sorted({i for _, i, _, t in filas if i != cid and t in (1, 4, 7, 8)} -
                    {i for _, i, _, t in filas if t in (3, 5, 9)})
    fusion = {i for _, i, _, t in filas if t == 3}
    if fusion:          # todo lo que no es la fusion (tambien el SS4 de Goku o Vegeta, tipo 6) es de otro
        ajenos = sorted({i for _, i, _, _ in filas} - fusion)
    ki = []
    for f, (_, i, _, t) in enumerate(filas):
        p = struct.unpack_from("<I", d, r + 0x88 + 4 * f)[0]
        b = struct.unpack_from("<h", d, p - va + off + 2)[0] if p else 0
        if t not in (3, 4, 7, 8) and i not in ajenos and 1 <= b <= 7:
            ki.append(b)
    return ki, ajenos


def iw_fila_fusion(cid, iw=None):
    """Indice de la fila de formas de la fusion (tipo 3) del personaje `cid`, o None."""
    iw = iw or source_path("iw")
    import voces  # noqa: PLC0415
    d = voces.IwVoices(iw).elf
    r = iw_tables(d, iw_afs(iw))[0] + IW_REC_SIZE * cid
    return next((f for f in range(min(8, struct.unpack_from("<H", d, r + 6)[0]))
                 if d[r + 8 + 16 * f + 6] == 3), None)


def iw_ayudantes(cid, iw=None):
    """[(ID, forma)] de los que ayudan en la definitiva del personaje `cid`: sus filas de tipo 8, como Gohan y el Gran
    Saiyaman en la de Videl. Solo personajes de una forma (en las fusiones el tipo 8 es otra cosa). La de Pan es Giru (106)."""
    iw = iw or source_path("iw")
    import voces  # noqa: PLC0415
    d = voces.IwVoices(iw).elf
    r = iw_tables(d, iw_afs(iw))[0] + IW_REC_SIZE * cid
    filas = [struct.unpack_from("<HHHB", d, r + 8 + 16 * f) for f in range(8)]
    filas = filas[:next((f for f, x in enumerate(filas) if f and not any(x)), 8)]
    if filas[0] != (0, cid, 0, 6) or any(t != 8 for _, _, _, t in filas[1:]):
        return []
    return [(i, forma) for _, i, forma, _ in filas[1:]]


def iw_poner_ayudantes(rb, d, k):
    """Claves `ayudantes` (y `ayudante`, el modelo que B3 no tiene, sacado del disco) del port de IW con moveset k."""
    ay = iw_ayudantes(k + 1)
    pares, claves = [], {}
    for i, forma in ay:
        if rb.IDS.get(i, {}).get("models"):
            pares += [i, forma]
        elif "ayudante" not in claves:
            import voces  # noqa: PLC0415
            v = voces.IwVoices(source_path("iw"))
            amo, amt = iw_model_sets(v.elf, v._seg)[i][forma]
            with open(os.path.join(d, "modelos", "ayudante.amb"), "wb") as fh:
                fh.write(community_model(("iw", amo, amt)))
            claves["ayudante"] = "modelos/ayudante.amb"
            pares += [-1, 0]
    return dict(claves, ayudantes=pares)


def iw_fx_tabla(cid, iw=None):
    """Fila (12 B) del personaje `cid` en la tabla de la orden 0x19C del ejecutable de IW (EU 0x4496E0, USA 0x448EE0;
    se busca por su contenido: las filas de Goku y Vegeta son las de B3). None si no se encuentra."""
    import voces  # noqa: PLC0415
    d = voces.IwVoices(iw or source_path("iw")).elf
    t = d.find(bytes.fromhex("0617071a061807ff00000000"))
    if t < 0 or d[t + 84:t + 88] != bytes.fromhex("061b071f"):
        return None
    return list(d[t + 12 * cid:t + 12 * cid + 12])


def iw_claves_toml(modelo, k=None):
    """Claves de personaje.toml que salen del ejecutable de IW para un modelo suyo ({} si no se encuentra)."""
    k = iw_id_of_model(modelo) if k is None else k
    if k is None:
        return {}
    ki, ajenos = iw_form_data(k + 1)
    claves = {"iw_ajenos": ajenos}
    fila = iw_fila_fusion(k + 1)
    if fila is not None:
        claves["iw_fila"] = fila
    if ki:
        claves["ki_base"] = ki
    fx = iw_fx_tabla(k + 1)
    if fx:
        claves["fx_tabla"] = fx
    return claves


def colgar_colas(rb, d, c, toml):
    """Modelos de SB importados antes: cuelga las colas del cinturon (una vez, los originales van a respaldo/)."""
    import shutil  # noqa: PLC0415
    import altura  # noqa: PLC0415
    n = 0
    for m in c.get("modelos", []):
        p = os.path.join(d, m)
        with open(p, "rb") as fh:
            h = altura.hang_tails(fh.read(), roots=COLAS)
        if h:
            os.makedirs(os.path.join(d, "respaldo"), exist_ok=True)
            shutil.copy2(p, os.path.join(d, "respaldo", os.path.basename(m)))
            with open(p, "wb") as fh:
                fh.write(h)
            n += 1
    rb.set_toml_keys(toml, {"colas_colgadas": "true"})
    if n:
        rb.log("   %s: colas del cinturon colgadas en %d modelos" % (os.path.basename(d), n))


def sb_rehacer_modelo(rb, name, d, cfg, c, toml):
    """Ports de SB importados antes del 31/10 (una vez): los de SB1 tenian el cuerpo sin piel (T-pose, issue #57) y los
    que existen en B3 HD pasan a su modelo. Se rehacen de su receta; el mod anterior queda en mods_respaldo y las claves
    sueltas que anadio el usuario se conservan. Sin la ISO de PSP no se toca nada (se reintenta al montar)."""
    fuente = c.get("origen_fuente")
    if fuente not in ("sb1", "sb2") or "modelo_sb_v" in c:
        return False
    solo = str(c.get("preset", "")).endswith(".solo_modelos") or c.get("origen_golpes_donante")
    if fuente != "sb1" and (solo or c.get("origen_clave") not in SB_MODELOS_B3):
        rb.set_toml_keys(toml, {"modelo_sb_v": str(SB_MODELO_V)})     # SB2 con su modelo: estaba bien
        return False
    if not source_path(fuente):
        return False
    mods = os.path.dirname(d)
    try:
        rehacer(argparse.Namespace(mods=mods, mod=name, carpeta=None, us=None, preset=None, opcion=None))
    except (Exception, SystemExit) as ex:  # noqa: BLE001 -- reimportar ya ha dejado el mod como estaba
        rb.log("aviso: %s sin rehacer con el modelo nuevo (%s)" % (name, ex))
        return False
    with open(toml, "rb") as fh:
        nuevo = rb.tomllib.load(fh).get("personaje", {})
    faltan = {k: toml_value(v) for k, v in c.items() if k not in nuevo and k != "colas_colgadas"}
    if faltan:
        rb.set_toml_keys(toml, faltan)
        nuevo.update({k: c[k] for k in faltan})
    cfg.clear()
    cfg.update(nuevo)
    rb.log("   %s: rehecho (modelo arreglado o de B3 HD); el anterior queda en mods_respaldo" % name)
    return True


def sb_actualizar_nombres(rb, name, c, toml):
    """Nombres oficiales sobre capsulas genericas con su codigo SB; conserva cambios manuales y respaldo."""
    if c.get("origen_fuente") not in ("sb1", "sb2"):
        return
    import shutil  # noqa: PLC0415
    from sb_nombres import actualizar_toml  # noqa: PLC0415
    with open(toml, "r", encoding="utf-8-sig", newline="") as fh:
        text = fh.read()
    updated, count = actualizar_toml(text, c.get("origen_clave", ""), c.get("nombre"))
    if not count:
        return
    parsed = rb.tomllib.loads(updated)      # validar antes de cambiar el archivo del jugador
    backup, i = toml + ".antes_nombres_sb", 1
    while os.path.exists(backup):
        i += 1
        backup = toml + ".antes_nombres_sb.%d" % i
    shutil.copy2(toml, backup)
    with open(toml, "w", encoding="utf-8", newline="") as fh:
        fh.write(updated)
    rb.log("   %s: %d nombres oficiales de SB (configuracion anterior conservada)" % (name, count))
    return parsed.get("capsula", [])


def iw_actualizar_mods(srcs):
    """Ports de IW importados antes de leer estos datos: los anade a su personaje.toml (solo una vez; un ki_base
    escrito a mano se respeta). Sin el juego de IW no hace nada."""
    import roster_build as rb  # noqa: PLC0415
    recetas = oficiales() if os.path.isfile(OFICIALES) else {}
    for name, d, cfg in srcs:
        toml = os.path.join(d, "personaje.toml")
        with open(toml, "rb") as fh:
            c = rb.tomllib.load(fh).get("personaje", {})
        # ki de la receta oficial: si cambia, llega tambien a quien ya lo tenia importado (una vez por valor; despues de
        # eso un cambio a mano se respeta)
        r = next((x for x in recetas.values() if x.get("clave") == c.get("origen_clave") and
                  x.get("fuente") == c.get("origen_fuente")), {})
        ki = (r.get("extra") or {}).get("ki_base")
        if ki and c.get("ki_receta") != ki:
            rb.set_toml_keys(toml, {"ki_base": str(ki), "ki_receta": str(ki)})
            cfg.update(ki_base=ki, ki_receta=ki)
            c.update(ki_base=ki, ki_receta=ki)
            rb.log("   %s: barras de ki de la receta oficial: %s" % (name, ki))
        if sb_rehacer_modelo(rb, name, d, cfg, c, toml):
            with open(toml, "rb") as fh:
                c = rb.tomllib.load(fh).get("personaje", {})
        capsulas_sb = sb_actualizar_nombres(rb, name, c, toml)
        if capsulas_sb is not None:
            cfg["_capsulas"] = capsulas_sb   # source_mods ya habia leido los nombres viejos: usar los nuevos AHORA
        if c.get("origen_fuente") in ("sb1", "sb2") and "colas_colgadas" not in c:
            colgar_colas(rb, d, c, toml)
        if (c.get("origen_fuente") == "iw" and "ayudantes" not in c and c.get("tecnicas") and c.get("modelos")
                and source_path("iw")):
            with open(os.path.join(d, c["modelos"][0]), "rb") as fh:
                k = IW_MOVESET_DE.get(c.get("origen_clave"))
                k = iw_id_of_model(fh.read()) if k is None else k
            claves = iw_poner_ayudantes(rb, d, k) if k is not None else {}
            if claves:
                rb.set_toml_keys(toml, {x: json.dumps(v) for x, v in claves.items()})
                cfg.update(claves)
                if claves["ayudantes"]:
                    rb.log("   %s: ayudantes de su definitiva: %s" % (name, claves["ayudantes"]))
        if (c.get("origen_fuente") != "iw" or ("iw_ajenos" in c and "fx_tabla" in c) or not c.get("modelos")
                or not source_path("iw")):
            continue
        with open(os.path.join(d, c["modelos"][0]), "rb") as fh:
            claves = iw_claves_toml(fh.read(), IW_MOVESET_DE.get(c.get("origen_clave")))
        for ya in ("ki_base", "iw_ajenos", "iw_fila"):
            if ya in c:
                claves.pop(ya, None)
        if claves:
            rb.set_toml_keys(toml, {k: str(v) for k, v in claves.items()})
            cfg.update(claves)             # este montaje ya las usa
            rb.log("   %s: datos de IW al dia (%s)" % (name, ", ".join("%s = %s" % x for x in claves.items())))


def iw_spx_sonidos(spx, delta=-1913):
    """Guion #SPX de Infinite World -> el mismo con los IDs de sonido globales de B3.

    IW reusa el motor y el guion de B3, pero su banco de sonidos globales va 1913 entradas
    mas alla (medido con 5 personajes con moveset compartido: 11399/11385/11371 en IW son
    9486/9472/9458 en B3). Un port de IW se queda con ese #SPX: sus tres golpes de tecnica
    piden IDs que B3 no tiene y la definitiva sale MUDA. Esto reescribe solo el operando de
    cada push previo a un builtin 0 (reproducir sonido). Devuelve (bytes, n_cambios)."""
    if spx[:4] != b"#SPX":
        return spx, 0
    base = struct.unpack_from("<I", spx, 0x14)[0]
    out, i, n, ultimo = bytearray(spx), base, 0, -1
    fin = len(spx)
    while i < fin:
        b = spx[i]
        b1 = spx[i + 1] if i + 1 < fin else -1
        if b == 0x08 and b1 == 0x30:
            ultimo = i
            i += 6
        elif b == 0x08 and b1 in (0x10, 0x20):
            i += 3 if b1 == 0x10 else 4
        elif b == 0x09 and b1 == 0x30:
            i += 6
        elif b == 0x08 and b1 in (0x5B, 0x5C, 0x5E, 0x4B, 0x4C):
            i += 3
        elif b == 0x01 and b1 in (0x10, 0x20, 0x30):
            k = {0x10: 1, 0x20: 2, 0x30: 4}[b1]
            v = int.from_bytes(spx[i + 2:i + 2 + k], "little")
            if spx[i + 2 + k:i + 5 + k] == b"\x02\x80\x02" and v == 0 and ultimo >= 0:
                val = struct.unpack_from("<i", spx, ultimo + 2)[0]
                struct.pack_into("<i", out, ultimo + 2, val + delta)
                n += 1
            ultimo = -1
            i += 5 + k
        elif b == 0x12 and b1 == 0x10:
            i += 3
        elif b == 0x0B:
            ultimo = -1
            i += 1
        else:
            i += 1
    return bytes(out), n


# tipos de las demandas de recurso del #SPX (#AMO modelo, #AMT textura, #AMM animacion)
IW_SPX_TIPO = {0x63: b"#AMO", 0x64: b"#AMT", 0x66: b"#AMM"}


def iw_spx_demandas(cam):
    """{indice del hijo de la raiz del BSP: tipo pedido} de las ordenes 355/356/358 del #SPX
    de una camara #AMB (formato PS2 del disco, tal como lo deja iw_moveset_files)."""
    try:
        import roster_build as rb  # noqa: PLC0415
        n, tbl = struct.unpack_from("<II", cam, 0x10)
        for k in range(n):
            off, size = struct.unpack_from("<II", cam, tbl + 16 * k)
            if cam[off:off + 4] == b"#SPX":
                return {int(m.group(2)[0]): int(m.group(3)[0])
                        for m in rb.SPX_RECURSO.finditer(cam[off:off + size])}
    except (ValueError, struct.error, IndexError):
        pass
    return {}


def iw_bsp_tags(iw, fid):
    """Tipos de los hijos de la raiz de un BSP de IW (PS2 #AMB) o None."""
    try:
        d = iw_afs(iw).entry(fid)
        n, tbl = struct.unpack_from("<II", d, 0x10)
        if d[:4] != b"#AMB" or not 0 < n <= 512 or tbl + 16 * n > len(d):
            return None
        return [d[struct.unpack_from("<I", d, tbl + 16 * k)[0]:][:4] for k in range(n)]
    except (OSError, ValueError, struct.error):
        return None


def iw_bsp_del_guion(cam, bsp, iw):
    """BSP de tecnicas que casa con el guion del personaje. El registro de IW de una fusion
    apunta al BSP de un componente (Gotenks: 848), pero su #SPX pide los recursos por indice en
    otro (822): sin el, la definitiva no carga sus modelos/animaciones y no sale (o cierra).
    Se puntua cada BSP de la tabla por las demandas del guion; solo se cambia si mejora."""
    dem = iw_spx_demandas(cam)
    if not dem or not bsp:
        return bsp
    def score(fid):
        tags = iw_bsp_tags(iw, fid)
        if not tags:
            return -1
        return sum(1 for i, t in dem.items()
                   if i < len(tags) and tags[i] == IW_SPX_TIPO.get(t))
    base = score(bsp)
    if base >= len(dem):
        return bsp
    try:
        import voces  # noqa: PLC0415
        d = voces.IwVoices(iw).elf
        bsp_t = iw_tables(d, iw_afs(iw))[1]
        cands = {struct.unpack_from("<I", d, bsp_t + 4 * c)[0] for c in range(IW_IDS)} if bsp_t else set()
    except (OSError, ValueError, struct.error):
        cands = set()
    best, bs = bsp, base
    for fid in sorted(c for c in cands if 0 < c < iw_afs(iw).n):
        s = score(fid)
        if s > bs:
            best, bs = fid, s
    if best != bsp:
        import roster_build as rb  # noqa: PLC0415
        rb.log("BSP de tecnicas: el del registro no casa con el guion (%d/%d); uso el %d (%d/%d)"
               % (base, len(dem), best, bs, len(dem)))
    return best


def iw_moveset_files(cid, work, iw=None, *, pulido=False):
    """Bins PS2 del moveset de IW del personaje en work -> {"anm": [...], "cam": p, "bsp": p}
    (lo mismo que port_files de un port de la comunidad)."""
    import b3_formato  # noqa: PLC0415
    iw = iw or source_path("iw")
    m = iw_movesets(iw, pulido=pulido).get(cid)
    if not m:
        return {}
    afs = iw_afs(iw)
    out = {"anm": []}
    for k, f in enumerate(m["anm"]):
        p = os.path.join(work, "iw_anm_%d.bin" % f)
        open(p, "wb").write(afs.entry(f))
        out["anm"].append(p)
    ks = b3_formato.amb_kids(afs.entry(m["cam"]))
    if not any(d[:4] == b"#AML" for d, _ in ks):        # B3 lee los hijos de la camara por posicion
        ks = ks[:1] + [(AML, 6)] + ks[1:]
    ks = [(iw_spx_sonidos(d)[0], t) if d[:4] == b"#SPX" else (d, t) for d, t in ks]
    cam = b3_formato.amb_build(ks)
    out["cam"] = os.path.join(work, "iw_camara.bin")
    open(out["cam"], "wb").write(cam)
    bsp = iw_bsp_del_guion(cam, m["bsp"], iw) if m["bsp"] else None
    if bsp:
        out["bsp"] = os.path.join(work, "iw_tecnicas.bin")
        open(out["bsp"], "wb").write(afs.entry(bsp))
    return out


def list_source(game, extra=None):
    if game == "b1":
        return b1_list()
    if game == "b2":
        return group_by_character(scan_models(AfsFile(source_path("b2"), "/USR/DATA_CMN.AFS")))
    if game == "iw":
        # del disco del usuario (ISO o carpeta); la coleccion de la comunidad solo si no se lee
        iw = source_path("iw")
        why = ""
        try:
            lst = iso_list(iw) if iw else []
        except Exception as e:  # noqa: BLE001
            why = str(e)
            print("aviso: modelos de IW sin leer del disco (%s)" % e, file=sys.stderr)
            lst = []
        if not lst and os.path.isdir(IW_MODELS):
            lst = community_list([IW_MODELS])
        if not lst:
            if why:      # el disco esta, pero no se pudo leer (p. ej. falta iw_modelos.json)
                sys.exit("Infinite World: no se pudo leer el disco (%s) / could not read the disc (%s)" % (why, why))
            sys.exit("Infinite World: no encuentro su disco (ISO o carpeta) / Infinite World: "
                     "its disc (ISO or folder) was not found.")
        ports = iw_ports()
        for e in lst:
            e["port"] = port_for(e["nombre"], ports)
        return lst
    if game == "b3":
        return community_list([d for d in (RESOURCES, extra) if d and os.path.isdir(d)])
    if game in ("sb1", "sb2"):
        return [e for e in sb_list(game) if e["modelos"]]
    if game == "sdbh":
        return sdbh_list()
    if game == "xv2":
        sys.path.insert(0, os.path.join(HERE, "xv2"))
        import xv2_fuente  # noqa: PLC0415
        from xeno_importar import fuente_legacy  # noqa: PLC0415
        with fuente_legacy():
            entries = xv2_fuente.lista()
        for e in entries:
            if e["clave"] in ("GOK", "VGT", "PIC"):
                e["donante"] = {"GOK": 0, "VGT": 7, "PIC": 11}[e["clave"]]
        return entries
    raise ValueError("fuente desconocida: %s" % game)


def suggested_name(game, e):
    """El de B3 ya existe: 'Vegeta B1' para distinguirlos en la rueda."""
    if game in ("sb1", "sb2", "sdbh"):
        return e["nombre"] if e.get("nuevo") else "%s %s" % (e["nombre"], game.upper())
    if game in ("b1", "b2") and e.get("donante") is not None:
        same = e["donante"] == B1_DONOR[int(e["clave"])] and int(e["clave"]) not in B1_OWN if game == "b1"             else True
        if same:
            return "%s %s" % (e["nombre"], game.upper())
    if e.get("ficheros"):        # 'Goku (GT) (ALT Colour Pallete)' -> 'Goku GT'
        short = re.sub(r"\s*\((?:alt colou?r pall?ete|default|recolou?r)\)", "", e["nombre"], flags=re.I)
        return re.sub(r"[()]", "", short).strip()
    return e["nombre"]


B1_OWN = (13, 14, 19)          # Zarbon, Dodoria y Androide 19 no estan en B3


def entry_kind(game, e):
    """(clase, cuantos) de la columna del launcher: b1 | trajes | formas | sb (golpes de SB)."""
    if game == "b1":
        return "b1", len(e["modelos"])
    if game in ("sb1", "sb2", "sdbh"):
        n = min(len(e.get("carpetas") or e.get("modelos") or []), MAX_FORMS)
        # (solo los de SB_CHARS pueden traer golpes de SB: los demas de Heroes no leen las ISO de PSP)
        own = sb_moveset_ready() and (game != "sdbh" or (e["clave"] in SB_CHARS and sb_game_of(e["clave"]) is not None))
        return ("sb" if own else "formas"), n
    if e.get("ficheros"):
        return "formas", min(len(e["ficheros"]), 6)
    return "trajes", min(len(e["modelos"]), MAX_COSTUMES)


def note_for(game, e):
    if game == "b1":
        return "%d modelos; golpes, combos y gritos de B1" % len(e["modelos"])
    if game == "iw" and not e.get("port"):
        e = dict(e, port="iw")        # su moveset de IW (iw_movesets)
    if e.get("ficheros"):
        n = min(len(e["ficheros"]), 6)
        extra = ("; golpes y tecnicas de IW" if e.get("port") == "iw" else
                 "; moveset del port de la comunidad" if e.get("port") else "")
        return ("1 traje" if n == 1 else "1 traje, %d formas" % n) + extra
    n = min(len(e["modelos"]), MAX_COSTUMES)
    extra = ("; golpes y tecnicas de IW" if e.get("port") == "iw" else
             "; moveset del port de la comunidad" if e.get("port") else "")
    return "%d trajes%s" % (n, extra)


# ---------------------------------------------------------------- importar
def port_files(b3dir):
    """Ficheros de un port IW->B3 de la comunidad (unnamed_<fid>.bin, fids del personaje que
    sustituia) -> (ID donante, {'anm': [...], 'cam': path, 'bsp': path})."""
    import roster_build  # noqa: PLC0415
    bins = {}
    for fn in os.listdir(b3dir):
        m = re.match(r"(?:unnamed_)?(\d+)\.bin$", fn, re.I)
        if m:
            bins[int(m.group(1))] = os.path.join(b3dir, fn)
    for e in roster_build.DB["ids"]:
        anm = [a for a in (e.get("anm") or []) if a < 0xFFFFFFFF and a]
        if anm and anm[0] in bins:
            return e["id"], {"anm": [bins[a] for a in anm if a in bins], "cam": bins.get(e.get("cam")),
                             "bsp": bins.get(e.get("bsp"))}
    return None, {}


def iw_voice_name(nombre):
    import voces  # noqa: PLC0415
    try:
        iw = voces.IwVoices(source_path("iw"))
    except Exception:  # noqa: BLE001
        return None
    key = re.sub(r"[^a-z0-9]", "", nombre.lower())
    alias = {"janemba": "janenba", "pikkon": "paikuhan", "gokugt": "gtgokou", "vegetagt": "gtvegeta",
             "babyvegeta": "vegetababy", "baby": "vegetababy", "superbabyvegeta2": "vegetababy",
             "superbabyvegeta": "vegetababy", "super17": "superandroidno17", "greatsaiyaman2": "greatsaiyaman2"}
    key = alias.get(key, key)
    for nm in iw.names:
        if re.sub(r"[^a-z0-9]", "", nm.lower()) == key:
            return nm
    return None


PRESETS = os.path.join(HERE, "presets_importar.toml")
PRESET_DEFAULTS = {"golpes": "fuente", "voces": "fuente", "fisica": "auto", "altura": True,
                   "pose_select": True, "combos_tecnica": True}


def presets(game):
    """{nombre: {descripcion, opciones...}} de presets_importar.toml para una fuente."""
    import roster_build as rb  # noqa: PLC0415
    try:
        with open(PRESETS, "rb") as fh:
            return rb.tomllib.load(fh).get(game, {})
    except (OSError, ValueError, TypeError) as exc:
        rb.log("aviso: presets_importar.toml no legible (%s): usando valores por defecto" % exc)
        return {}


def preset_name(game, name=None):
    """Preset pedido (o el primero de la fuente); uno que no existe es un error, no otro en silencio."""
    pre = presets(game)
    if name and name not in pre:
        raise SystemExit("preset '%s' no existe para %s (hay: %s)" % (name, game, ", ".join(pre) or "ninguno"))
    return name or next(iter(pre), "")


PRESET_VALUES = {"golpes": ("fuente", "donante"), "voces": ("fuente", "donante", "ninguna"),
                 "fisica": ("auto", "donante", "ninguna"), "altura": (True, False),
                 "pose_select": (True, False), "combos_tecnica": (True, False)}


def preset_options(game, name=None, overrides=()):
    """Opciones finales: valores por defecto < preset (o el primero de la fuente) < --opcion k=v."""
    opt = dict(PRESET_DEFAULTS)
    opt.update(presets(game).get(preset_name(game, name), {}))
    for kv in overrides or ():
        k, _, v = kv.partition("=")
        k, v = k.strip(), v.strip()
        opt[k] = {"true": True, "false": False}.get(v.lower(), v)
    # una opcion mal escrita no se ignora en silencio (el personaje saldria distinto de lo pedido)
    for k, v in opt.items():
        if game == 'sdbh' and k in ('formas', 'golpes_sb'):
            if not isinstance(v, str) or not re.fullmatch(r'\d\d(?:[,+]\d\d)*' if k == 'formas' else r'[A-Za-z0-9]{3}', v):
                raise SystemExit('Heroes: usa --opcion formas=00,01 o --opcion golpes_sb=XXX')
            continue
        if game == 'sdbh' and k in ('adelante', 'atras', 'definitiva', 'transformaciones', 'alias_voz',
                                    'ki_base', 'aura_formas', 'gritos_ms', 'halos', 'escenas', 'manga', 'poses', 'poses_banco'):
            if not isinstance(v, str) or not v or ';' in v:
                raise SystemExit('Heroes: falta un valor valido en ' + k)
            if k == 'poses' and v != 'no' and not set(v.split(',')) <= {'reposo', 'entrada', 'victoria'}:
                raise SystemExit('Heroes: poses = no o lista de reposo,entrada,victoria')
            if k == 'alias_voz' and not re.fullmatch(r'[A-Za-z0-9_]+(?:,[A-Za-z0-9_]+)*', v):
                raise SystemExit('Heroes: usa alias_voz=XXX,YYY')
            if k == 'gritos_ms' and not (v.isdecimal() and 100 <= int(v) <= 5000):
                raise SystemExit('Heroes: gritos_ms debe estar entre 100 y 5000')
            if k == 'manga' and v not in ('lisa', 'original'):
                raise SystemExit('Heroes: usa manga=lisa o manga=original')
            if k == 'escenas' and v != 'original':
                raise SystemExit('Heroes: usa escenas=original para convertir el guion de los ataques plus')
            if k == 'halos' and not re.fullmatch(r'(?:-|[A-Za-z0-9_]+(?:\+[A-Za-z0-9_]+)?)(?:,(?:-|[A-Za-z0-9_]+(?:\+[A-Za-z0-9_]+)?))*', v):
                raise SystemExit('Heroes: usa halos=-,ARGOK_L01,ARTRF_NEW+SPKTRF_NEW')
            continue
        vals = PRESET_VALUES.get(k, ())
        # booleanos de verdad: un 0/1 del TOML pasaria por `in` (0 == False) y luego se perderia
        ok = isinstance(v, bool) if True in vals else (not isinstance(v, bool) and v in vals)
        if k != "descripcion" and not ok:
            raise SystemExit("opcion no valida: %s=%s (valen: %s)" % (
                k, v, ", ".join("%s=%s" % (o, "/".join(str(x).lower() for x in vals))
                                for o, vals in PRESET_VALUES.items())))
    return opt


def apply_preset(keys, opt):
    """Claves de personaje.toml segun las opciones del preset (sobre lo que puso la fuente)."""
    if opt.get("golpes") == "donante":
        for k in ("moveset", "camara", "tecnicas", "definitiva_animaciones"):
            keys.pop(k, None)
    if opt.get("voces") == "donante":
        keys.pop("voces", None)
        keys.pop("gritos", None)
    elif opt.get("voces") == "ninguna":
        keys["voces"] = '"ninguna"'
    if opt.get("fisica") in ("donante", "ninguna"):
        if opt["fisica"] == "donante":
            keys["fisica"] = '"donante"'
        else:
            keys.pop("fisica", None)
    for k in ("altura", "pose_select", "combos_tecnica"):
        if opt.get(k) is False:
            keys[k] = "false"
    return keys


def do_import(a):
    import roster_build as rb  # noqa: PLC0415
    game = a.fuente
    opt = preset_options(game, getattr(a, "preset", None), getattr(a, "opcion", None))
    ataques = {}
    if game == 'sdbh' and any(k in opt for k in ('adelante', 'atras', 'definitiva')):
        import sdbh_ataques
        try:
            ataques = sdbh_ataques.cargar(sdbh_cpks(), a.clave, opt)
        except (ValueError, OSError, IndexError, struct.error) as ex:
            raise SystemExit('Heroes: %s' % ex) from ex
    if opt.get('golpes_sb'):
        if a.golpes_donante:
            raise SystemExit('Heroes: elige --golpes-donante o golpes_sb, no ambos.')
        opt['golpes'] = 'fuente'
    if opt.get("golpes") == "donante":
        a.golpes_donante = True
    pname = preset_name(game, getattr(a, "preset", None))
    rb.log("preset %s: %s" % (pname, ", ".join("%s=%s" % kv for kv in sorted(opt.items()) if kv[0] != "descripcion")))
    if game == "xv2":
        from xeno_importar import proteger_fuente, MISSING  # noqa: PLC0415
        source = source_path("xv2")
        if not source:
            raise SystemExit(MISSING)
        mods = a.mods or rb.default_mods()
        base = os.environ.get("DBZ3_TMP") or os.path.join(os.path.dirname(os.path.abspath(mods)),
                                                       "user_data", "dbz3", "xv2_conversion")
        proteger_fuente(source, [mods, base])
        os.makedirs(base, exist_ok=True)
        work = tempfile.mkdtemp(prefix="importar_xv2_", dir=base)  # conserva el diagnostico, sin borrado al salir
    else:
        work = rb.work_dir("importar_")
    lst = list_source(game, a.carpeta)
    e = next((x for x in lst if x["clave"] == a.clave), None)
    if e is None and game == "b2" and a.clave in BU_ABSORBIDO:   # no son modelos sueltos: van dentro de su paquete de absorcion
        e = {"clave": a.clave, "nombre": a.nombre, "modelos": [BU_ABSORBIDO[a.clave][1]]}
    if e is None:
        raise SystemExit("ERROR: no encuentro %r en %s" % (a.clave, game))
    donor = a.donante if a.donante is not None else (e.get("donante") if e.get("donante") is not None else 21)
    if a.donante is None and e.get("donante") is None:
        rb.log("aviso: sin donante para %s; se usa Recoome (21). Elige otro con --donante si se ve raro" % a.clave)
    models, keys, port = [], {}, None
    forms = 1
    b2_pairs = False                  # B2: trajes en parejas (peluca normal, peluca transformada)
    ps2_bodies = []                   # B2: el cuerpo PS2 de cada traje (los trajes ya van en HD con su peluca)
    if game == "b1":
        import b1port  # noqa: PLC0415
        b1 = b1port.B1(source_path("b1"))
        for m in e["modelos"][:MAX_COSTUMES]:
            p = os.path.join(work, "traje%d.amb" % (len(models) + 1))
            open(p, "wb").write(amb_pair(b1.entry(m), b1.entry(m + 1)))
            models.append(p)
    elif game in ("sb1", "sb2", "sdbh", "xv2"):  # PSP / Heroes: formas de un traje (+ golpes de SB)
        if game == 'sdbh':
            if donor not in rb.IDS:
                raise SystemExit('Heroes: donante desconocido: %s' % donor)
            limite = min(MAX_FORMS, int(rb.IDS[donor].get('forms') or 1))
            e = dict(e, carpetas=sdbh_formas(e, opt.get('formas'), limite))
            e['por_traje'] = len(e['carpetas']) // (1 + opt.get('formas', '').count('+'))
            if 'transformaciones' in opt:
                nombres = opt['transformaciones'].split(',')
                if len(nombres) != e['por_traje'] - 1 or any(not 1 <= len(s.strip()) <= 40 for s in nombres):
                    raise SystemExit('Heroes: da un nombre de 1..40 caracteres por transformacion, separados por comas.')
            for campo, mx in [('ki_base', 7), ('aura_formas', 5)]:
                if campo in opt:
                    valores = opt[campo].split(',')
                    if len(valores) != e['por_traje'] or any(not x.isdecimal() or int(x) > mx for x in valores):
                        raise SystemExit('Heroes: %s requiere un numero de 0 a %d por forma.' % (campo, mx))
                    keys[campo] = str(list(map(int, valores)))
            rb.log('Heroes: formas ' + ','.join(os.path.basename(f)[-2:] for f in e['carpetas']))
            e['manga_lisa'] = opt.get('manga') == 'lisa'
            if 'halos' in opt and len(opt['halos'].split(',')) != e['por_traje']:
                raise SystemExit('Heroes: indica un halo por forma o - para conservar el del donante')
            if 'escenas' in opt and not ataques:
                raise SystemExit('Heroes: escenas requiere al menos un ataque plus')
        models, forms, sb_keys, sb_files = sb_import(game, e, donor, work, a.us, a.golpes_donante,
                                                   (opt.get('golpes_sb') or '').upper() or None)
        if game == 'sdbh':
            sb_keys.update(formas=str(forms), modelo_forma=str(list(range(forms))))
            if forms > 1:
                sb_keys['transformacion'] = '"donante"'
            if ataques:
                try:
                    sdbh_ataques.montar(ataques, donor, forms, work, a.us, sb_keys, sb_files, models[0])
                except (ValueError, OSError, KeyError, IndexError, StopIteration, struct.error) as ex:
                    raise SystemExit('Heroes: no se pudo adaptar el ataque al donante %d: %s' % (donor, ex)) from ex
            if 'escenas' in opt or 'halos' in opt:
                import sdbh_escena
                try:
                    sdbh_escena.montar(sdbh_cpks(), e['clave'], opt, forms, work, sb_files, ataques, models[0])
                except (ValueError, OSError, KeyError, IndexError, RuntimeError, struct.error) as ex:
                    raise SystemExit('Heroes: error en la escena: %s' % ex) from ex
    elif e.get("ficheros"):            # colecciones: modelo base y sus formas (un traje)
        for f in e["ficheros"][:6]:
            p = os.path.join(work, "traje%d.amb" % (len(models) + 1))
            open(p, "wb").write(community_model(f))
            models.append(p)
        forms = len(models)
        port = e.get("port") or port_for(e["nombre"])
    else:                             # modelos de un AFS: un traje cada uno
        afs = (AfsFile(source_path("b2"), "/USR/DATA_CMN.AFS") if game == "b2"
               else iw_afs(source_path("iw")))
        wigs = b2_wigs(e["clave"]) if game == "b2" else {}
        # B2: pelo y cara van en "pelucas" aparte (S00 normal, S01 Super Saiyan) que se pegan a la
        # cabeza; con las dos, cada traje sale en pareja (normal, transformado) como las formas de B1
        b2_pairs = 0 in wigs and 1 in wigs
        for m in e["modelos"][:MAX_COSTUMES]:
            for w in ([wigs[0], wigs[1]] if b2_pairs else [wigs.get(0)]):
                p = os.path.join(work, "traje%d.amb" % (len(models) + 1))
                data = afs.entry(m)
                if a.clave in BU_ABSORBIDO:   # el primer #AMO grande del paquete es Bu absorbido; su #AMT le sigue
                    import b3_formato  # noqa: PLC0415
                    h = [x for x, _ in b3_formato.amb_kids(data)]
                    k = next(i for i, x in enumerate(h) if x[:4] == b"#AMO" and len(x) > 100000)
                    data = amb_pair(h[k], h[k + 1])
                ps2_bodies.append(data)   # el puerto de golpes lee el esqueleto PS2 (sin peluca)
                if w is not None:
                    import ps2hd  # noqa: PLC0415
                    try:
                        data = ps2hd.convert_with_wigs(data, [afs.entry(w)])
                    except Exception as ex:  # noqa: BLE001
                        rb.log("aviso: sin pelo pegado en el traje %d (%s)" % (len(models) + 1, ex))
                open(p, "wb").write(data)
                models.append(p)
        if wigs.get(0) is not None:
            rb.log("Budokai 2: pelo y cara pegados a la cabeza%s" % (" (normal y transformado)" if b2_pairs else ""))
        port = e.get("port")
    if game in ("b1", "b2", "iw", "sb1", "sb2") and not (game in ("sb1", "sb2") and sb_keys.get("modelo_b3")):
        # colas del cinturon colgadas en el reposo: sin pista en el moveset salian en horizontal
        # (hojas blancas junto a la mano de Fat Gotenks; en SB1 Gogeta, Krillin y Gotenks: la "T" del issue #57);
        # SDBH ya las cuelga sdbh_model
        import altura  # noqa: PLC0415
        hung = 0
        for p in models:
            h = altura.hang_tails(open(p, "rb").read(), roots=COLAS)
            if h:
                open(p, "wb").write(h)
                hung += 1
        if hung:
            rb.log("cinturon: colas colgadas en %d modelos" % hung)
    rb.log("importando %s de %s: %d modelos, donante %d" % (e["nombre"], dict((g, n) for g, n, s in GAMES)[game],
                                                         len(models), donor))
    files, own_donor = {}, donor
    # con golpes del donante (preset "solo_modelos") el port de la comunidad no cambia el donante elegido
    if port and not getattr(a, "golpes_donante", False):
        pd, files = port_files(port)
        if pd is not None and files.get("anm"):
            donor = pd
            rb.log("port de la comunidad: moveset de %s (sustituia al ID %d)" % (os.path.dirname(port), pd))
    if game == "iw" and files.get("cam"):
        # un port de la comunidad sin modo hiper ni aura de IW esta incompleto (el de Pan: 4
        # entradas en su BCM): mejor el moveset original de IW
        try:
            import capsulas  # noqa: PLC0415
            pc = rb.load_bin(files["cam"], work)
            at = capsulas.ccm_child(pc)
            sm = capsulas.bcm_summary(pc[at[0]:at[0] + at[1]]) if at else {}
            pforms = next((x.get("forms") or 1 for x in rb.DB["ids"] if x["id"] == donor), 1)
            oforms = next((x.get("forms") or 1 for x in rb.DB["ids"] if x["id"] == own_donor), 1)
            if not (sm.get("hiper") or sm.get("aura_iw")):
                rb.log("aviso: el port de la comunidad esta incompleto (sin modo hiper): moveset original de IW")
                files, port, donor = {}, None, own_donor
            elif pforms < len(models) <= oforms:
                # el port de Goku GT sustituia a Gohan joven (3 formas): perderia el SSJ4
                rb.log("aviso: el port de la comunidad solo admite %d formas de %d: moveset original de IW"
                       % (pforms, len(models)))
                files, port, donor = {}, None, own_donor
        except Exception as ex:  # noqa: BLE001
            rb.log("aviso: port de la comunidad sin comprobar (%s)" % ex)
    if game == "iw" and not files.get("anm") and models and not a.golpes_donante:
        try:                          # golpes, tecnicas y definitiva originales de IW
            cid = IW_MOVESET_DE.get(e["clave"]) or iw_id_of_model(open(models[0], "rb").read())
            files = iw_moveset_files(cid, work) if cid is not None else {}
            if files.get("anm"):
                port = "iw"
                rb.log("golpes, tecnicas y definitiva de Infinite World (personaje %d de IW)" % cid)
            else:
                rb.log("aviso: sin moveset de IW para este modelo: golpes del donante")
        except Exception as ex:  # noqa: BLE001
            files = {}
            rb.log("aviso: moveset de IW sin leer (%s): golpes del donante" % ex)
    b2_rec = None                     # B2: su moveset (mismo puerto que B1), si el preset lo pide
    if game == "b2" and not a.golpes_donante:
        import b1port  # noqa: PLC0415
        b1 = b1port.B2(source_path("b2"))
        # clave = prefijo de huesos (XGOK). Yamhan fallida (YHS, el delgado de la fusion) no tiene moveset propio en B2: su esqueleto
        # es el mismo de Yamhan (51 huesos iguales, medido) y B2 no trae otros golpes para el, asi que usa el de Yamhan (YMH)
        b2_rec = (b1.movesets().get(B2_MOVESET_DE.get(e["clave"].lstrip("X"), e["clave"].lstrip("X"))) or [None])[0]
        if b2_rec is None:
            rb.log("aviso: %s no tiene moveset propio en Budokai 2: golpes del donante" % e["clave"])
    if game == "b1" or b2_rec is not None:   # golpes, combos (y gritos de B1) sobre el moveset del donante
        import afs_pair  # noqa: PLC0415
        import ps2hd  # noqa: PLC0415
        dn = next(x for x in rb.DB["ids"] if x["id"] == donor)
        rep = []
        b1_ult = {}               # su definitiva de B1 traducida a la cinematica del donante
        anm, cam = b1port.port(b1, b2_rec if game == "b2" else int(e["clave"]), afs_pair.ps2(dn["anm"][0]),
                               afs_pair.ps2(dn["cam"]), rep,
                               ps2_bodies or models, [0x64], b1port.donor_model(dn["anm"][0]), ult_out=b1_ult)
        for ln in rep:
            rb.log("   " + ln)
        # con transformacion (P+K+G) los modelos van de dos en dos: traje 1 normal, traje 1 forma 2...
        if any(ln.startswith("transformacion:") for ln in rep) and len(models) >= 2 and len(models) % 2 == 0 and \
                (game == "b1" or b2_pairs):
            forms = 2
        b1_anm, b1_cam = bytes(ps2hd.convert_block(anm)), bytes(ps2hd.convert_block(cam))
    if b2_pairs and forms == 1:   # sin transformacion en su moveset: solo la peluca normal
        models = models[::2]
    iw_forms = None               # IW con su moveset: sus formas sobre las del donante con el mismo nombre
    if game == "iw" and (port == "iw" or a.golpes_donante) and e.get("formas") and len(models) > 1:
        if a.donante is None:
            nd, fd = iw_best_donor(donor, e["formas"][:len(models)])
            if nd != donor:
                rb.log("donante: %s no tiene sitio para sus %d formas: %s" % (
                    rb.IDS[donor]["name"], len(models), rb.IDS[nd]["name"]))
                donor = nd
        else:
            fd = iw_donor_forms(donor, e["formas"][:len(models)])[0]
        if len(fd) < len(models):
            rb.log("aviso: el donante solo tiene %d formas: se usan los %d primeros modelos" % (len(fd), len(fd)))
            models = models[:len(fd)]
        forms = len(models)
        iw_forms = fd[:forms]
        if files.get("anm"):
            files["anm"] = (files["anm"] + files["anm"][:1] * forms)[:forms]
        keys.update(formas_donante=str(iw_forms), modelo_forma=str(list(range(forms))))
        rb.log("formas: %s sobre las del donante %s" % (
            ", ".join(form_pretty(f) if f else "normal" for f in e["formas"][:forms]), iw_forms))
    if game == "iw" and port == "iw" and not iw_forms:
        keys["formas"] = "1"          # sin transformaciones (si no, las del donante: Baby con las de Vegeta)
    if game in ("sb1", "sb2"):
        keys["colas_colgadas"] = "true"   # ya colgadas arriba
        keys["modelo_sb_v"] = str(SB_MODELO_V)   # sb_rehacer_modelo no lo vuelve a rehacer
    if game == "iw":
        keys["nombre_iw"] = json.dumps(re.sub(r"\s*\(alt colou?r pall?ete\)", "", e["nombre"], flags=re.I))
        keys.update({k: str(v) for k, v in iw_claves_toml(open(models[0], "rb").read(), IW_MOVESET_DE.get(e["clave"])).items()})
    ns = argparse.Namespace(mods=a.mods, us=a.us, mod=a.mod, nombre=a.nombre, donante=donor, id=a.id,
                            modelo=models, cara=None, icono=None, retrato=None, retrato_p1=None,
                            retrato_p2=None, captura=None, despues_de=a.despues_de, por_traje=forms)
    rb.new_char(ns)
    d = os.path.join(a.mods or rb.default_mods(), a.mod)
    toml = os.path.join(d, "personaje.toml")
    os.makedirs(os.path.join(d, "moveset"), exist_ok=True)
    if game == "b1" or b2_rec is not None:
        open(os.path.join(d, "moveset", "anm.bin"), "wb").write(b1_anm)
        open(os.path.join(d, "moveset", "camara.bin"), "wb").write(b1_cam)
        keys.update({"moveset": str_list(["moveset/anm.bin"] * forms), "camara": '"moveset/camara.bin"'})
        if game == "b1":
            keys.update({"gritos": '"b1:%s"' % e["clave"], "voces": '"ninguna"'})
        if b1_ult.get("receta"):
            with open(os.path.join(d, "moveset", "definitiva.json"), "w", encoding="utf-8") as fh:
                json.dump(dict({"_capsulas_b1": b1_ult["capsulas"]}, **b1_ult["receta"]), fh, indent=1)
            keys["definitiva_animaciones"] = '"moveset/definitiva.json"'
        if forms > 1:
            keys["formas"] = str(forms)
    elif game in ("sb1", "sb2", "sdbh", "xv2"):
        import shutil  # noqa: PLC0415
        for rel, src in sb_files.items():
            if rel.startswith("moveset/"):
                shutil.copyfile(src, os.path.join(d, rel))
        keys.update(sb_keys)
    elif files.get("anm"):
        import shutil  # noqa: PLC0415
        rel = []
        if port == "iw":            # IW: uno por forma; las que no tengan, los golpes de la 1a
            files["anm"] = files["anm"][:max(forms, 1)]
        seen = {}
        for k, f in enumerate(files["anm"]):
            if f not in seen:         # el mismo bin en varias formas se copia una vez
                seen[f] = "moveset/anm_forma%d.bin" % (k + 1)
                shutil.copyfile(f, os.path.join(d, seen[f]))
            rel.append(seen[f])
        keys["moveset"] = str_list(rel)
        if files.get("cam"):
            shutil.copyfile(files["cam"], os.path.join(d, "moveset", "camara.bin"))
            keys["camara"] = '"moveset/camara.bin"'
        if files.get("bsp"):
            shutil.copyfile(files["bsp"], os.path.join(d, "moveset", "tecnicas.bin"))
            keys["tecnicas"] = '"moveset/tecnicas.bin"'
    if game in ("iw", "b3"):
        vn = iw_voice_name(e["nombre"]) if source_path("iw") else None
        if vn:
            keys["voces"] = '"iw:%s"' % vn
            rb.log("voces y gritos de Infinite World: %s" % vn)
    if game == "sdbh" and opt['voces'] == 'fuente' and "gritos" not in keys:
        try:
            n = sdbh_gritos(e["clave"], d, opt['alias_voz'].split(',') if 'alias_voz' in opt else (),
                            int(opt['gritos_ms']) if 'gritos_ms' in opt else None)
            if n:
                keys["gritos"] = '"wav:gritos"'
                rb.log("gritos de Heroes: %d voces de %s" % (n, e["clave"]))
        except Exception as ex:  # noqa: BLE001
            rb.log("aviso: gritos del donante (voces de Heroes no leidas: %s)" % ex)
    keys = apply_preset(keys, dict(opt, golpes='fuente') if ataques else opt)
    # de que preset sale el personaje (y lo que se cambio con --opcion): asi se puede rehacer igual
    keys["preset"] = json.dumps("%s.%s" % (game, pname))
    if getattr(a, "opcion", None):
        keys["preset_opciones"] = json.dumps(";".join(a.opcion))
    # receta completa: "importar.py rehacer <mod>" lo vuelve a crear igual (o con otro preset)
    keys.update(origen_fuente=json.dumps(game), origen_clave=json.dumps(a.clave), origen_donante=str(donor))
    if a.despues_de is not None:   # su sitio en la rueda (rehacer lo perdia)
        keys["origen_despues_de"] = str(a.despues_de)
    if getattr(a, "golpes_donante", False) and opt.get("golpes") != "donante":   # --golpes-donante a mano
        keys["origen_golpes_donante"] = "true"
    umbral = getattr(a, "calibrar_altura", None)
    if umbral:
        keys["origen_calibrar_altura"] = str(umbral)
    if keys:
        rb.set_toml_keys(toml, keys)
    if game in ('sdbh', 'sb1', 'sb2', 'b1', 'iw') and keys.get('moveset') and opt.get('altura', True):
        # Solo sobre las copias nuevas del kit; nunca sobre los archivos del donante.
        from pathlib import Path
        import comprobar_anims as control
        carpeta = Path(d)
        if game == 'sdbh' and opt.get('autor', 'destino') == 'destino':
            # NATIVO 3.1: el motor multiplica la cadera por H[yo]/H[autor]. El kit ya deja la cadera a la altura del
            # destino, asi que autor = la propia casilla (factor 1); si no, los clips del donante 8 suben un 18 %.
            import tomllib
            ficha = tomllib.loads(Path(toml).read_text(encoding='utf-8-sig'))['personaje']
            # Sin id fijo (casilla >= 64 o automatica) la pone el montaje: aqui 44 (H 1) y roster_build reetiqueta el
            # autor con la casilla final (solo el numero; la altura del donante ya va horneada).
            yo, bancos = ficha.get('id', 44), ficha.get('moveset', [])
            for rel in sorted({bancos} if isinstance(bancos, str) else set(bancos)):
                if yo is not None and (carpeta / rel).exists():
                    nuevo, cambios, avisos = control.altura.autor_destino(
                        (carpeta / rel).read_bytes(), int(yo), donor, cero_calibrado=bool(opt.get('golpes_sb')))
                    (carpeta / rel).write_bytes(nuevo)
                    rb.log('Autor de cadera %s: %s -> %s, cadera con la altura del donante %s%s' % (
                        rel, cambios, yo, donor, ('; ' + '; '.join(avisos[:5])) if avisos else ''))
            # Golpes del donante con la cadera de SUS piernas: Garlic (pierna corta) con la de Piccolo flotaba al correr.
            # Misma correccion que roster_build.donor_moveset_fixed (largo de pierna + tobillo en reposo), banco a banco con
            # el modelo de SU forma (moveset[f] <-> modelos[f] del traje 1): con el de la forma 1, Garlic gigante quedaba de
            # rodillas. roster_build no vuelve a subir esas formas (forms_height_fixed salta los Heroes con un banco por forma).
            dn = rb.IDS.get(donor) or {}
            modelos = ficha.get('modelos') or []
            lista = [bancos] if isinstance(bancos, str) else list(bancos)
            if dn.get('models') and dn.get('anm') and 0 < dn['anm'][0] < 0xFFFFFFFF and modelos:
                cmn = rb.Afs(os.path.join(a.us or rb.default_us(), 'data_cmn.afs'), rb.work_dir('altura_'))
                d_sk = control.altura.skeleton(cmn.entry(dn['models'][0]))
                d_idle = control.altura.any_tracks(cmn.entry(dn['anm'][0]))
                hechos_b, s1 = set(), None
                for f, rel in enumerate(lista):
                    sf, dyf = control.altura.correccion(
                        control.altura.skeleton((carpeta / modelos[min(f, len(modelos) - 1)]).read_bytes()), d_sk, d_idle)
                    s1 = (sf, dyf) if s1 is None else s1
                    if rel in hechos_b or not (carpeta / rel).exists() or not (abs(sf - 1) >= .03 or abs(dyf) >= .15):
                        continue
                    hechos_b.add(rel)
                    (carpeta / rel).write_bytes(control.altura.scale_hips((carpeta / rel).read_bytes(), sf, dyf))
                    rb.log('Cadera del donante %s al largo de pierna (%s): x%.3f %+.2f' % (donor, rel, sf, dyf))
                s, dy = s1
                if abs(s - 1) >= .03 or abs(dy) >= .15:
                    # Camara del donante (victoria, agarres, tecnicas) encuadrada para SUS piernas: King Cold (x1,4) en la
                    # de Cooler solo dejaba ver el pecho. Igual que roster_build.donor_cam_scaled (#36).
                    cam_rel = ficha.get('camara')
                    if cam_rel and (carpeta / cam_rel).exists():
                        try:
                            sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(rb.__file__)), 'studio'))
                            import studio_core  # noqa: PLC0415
                            cam = studio_core.CamBin((carpeta / cam_rel).read_bytes())
                            for clip in cam.clips:
                                for t in studio_core.VEC:
                                    for k in clip.keys.get(t, []):
                                        if len(k) >= 4:
                                            k[1], k[2], k[3] = k[1] * s, k[2] * s + dy, k[3] * s
                            (carpeta / cam_rel).write_bytes(cam.build())
                            rb.log('Camara del donante escalada x%.3f %+.2f (%d clips)' % (s, dy, len(cam.clips)))
                        except Exception as ex:  # noqa: BLE001
                            rb.log('aviso: camara del donante sin escalar (%s)' % ex)
        pasos = [control.asentar, control.ajustar_apoyos] if game == 'sdbh' else [control.ajustar_apoyos]
        for paso in pasos:
            informes = control.personaje(carpeta)
            for rel in sorted({fila['banco'] for fila in informes}):
                ruta = carpeta / rel
                anm = ruta.read_bytes()
                propuestas = []
                for fila in informes:
                    if fila['banco'] == rel:
                        skel = control.altura.skeleton((carpeta/fila['modelo']).read_bytes())
                        propuestas.append(paso(anm, skel, fila))
                nuevo, cambios = propuestas[0]
                # Trajes que comparten banco: exigir que el ajuste sirva a todos.
                if cambios and all(c.keys() == cambios.keys() and all(abs(c[k]-v) < .05 for k,v in cambios.items())
                                   for _, c in propuestas):
                    ruta.write_bytes(nuevo)
                    rb.log('%s %s: cadera %s' % (paso.__name__, rel, cambios))
        # ASTRA-31: pulido de reposo/guardia/victoria de Heroes (pies clavados, bucle sin salto) sobre el import recien hecho.
        if game == 'sdbh' and opt.get('poses', '') != 'no':
            import sdbh_idle  # noqa: PLC0415  (awo_tools, ya en sys.path)
            for mensaje in sdbh_idle.pulir_mod(carpeta, us=a.us):
                rb.log(mensaje)
        # Fallos repetidos (comprobar_anims): pies flotando o hundidos, tobillo girado, escena que se cortaria.
        for mensaje in sorted({'aviso: %s %s codigo %#x cuadro %d (%.2f): revisar' % (
                x['tipo'], fila['banco'], x['codigos'][0], x['cuadro'], x['valor'])
                for fila in control.personaje(carpeta) for x in fila['avisos']
                if x['tipo'].startswith(('pies_', 'tobillo_', 'indice_'))}):
            rb.log(mensaje)
    if umbral and keys.get('moveset'):   # --calibrar-altura (apagado por defecto): guardia a la altura de Goku HD
        import calibrar_postura  # noqa: PLC0415  (awo_tools, ya en sys.path)
        try:
            calibrar_postura.calibrar_mod(d, us=a.us, umbral=umbral, log=rb.log)
        except (ValueError, KeyError, OSError, IndexError) as ex:
            rb.log('aviso: altura en guardia sin calibrar (%s)' % ex)
    sb_caps = False
    if game in ("sb1", "sb2", "sdbh", "xv2"):    # capsulas: tecnicas con nombre oficial (sb_tecnicas) + formas
        extra = ""
        if sb_files.get("capsulas.toml") and (ataques or not a.golpes_donante):
            with open(sb_files["capsulas.toml"], encoding="utf-8") as fh:
                extra += "\n" + fh.read().strip() + "\n"
            sb_caps = True
            rb.log('capsulas de Heroes' if ataques else 'capsulas de las tecnicas de SB: nombres oficiales (sb_tecnicas)')
        if sb_keys.get("transformacion"):
            try:
                extra += sb_transform_caps(donor, forms, opt['transformaciones'].split(',') if 'transformaciones' in opt else ())
            except Exception as ex:  # noqa: BLE001
                rb.log("aviso: capsulas de transformacion sin crear (%s)" % ex)
        if extra:
            with open(toml, "a", encoding="utf-8") as fh:
                fh.write(extra)
    if keys.get("camara") and not sb_caps:     # capsulas propias desde su moveset (B1 / IW)
        try:
            cap_args = argparse.Namespace(importar="b1" if game == "b1" else "auto", lista=None, catalogo=None)
            with open(toml, "rb") as fh:
                c = rb.tomllib.load(fh).get("personaje", {})
            caps = rb.import_caps(cap_args, toml, c, d)
            # su definitiva: la de B1 traducida (nombre de B1) o la del donante si su capsula
            # chocaba con una de B1 (b1port la paso a la 595)
            cu = b1_ult.get("capsula_donante") if game == "b1" else None
            if cu and (b1_ult.get("receta") or cu != b1_ult.get("capsula_donante_b3")):
                nm = (rb.b1_cap_name(b1_ult["capsulas"][0], "Ultimate") if b1_ult.get("receta") else
                      rb.b3_cap_names().get(b1_ult["capsula_donante_b3"], "Ultimate"))
                caps = (caps or []) + [{"nombre": nm, "tipo": "definitiva", "reemplaza": cu}]
                rb.log("definitiva de Budokai 1 traducida: %s (sobre la cinematica de %s)" % (nm, dn["name"])
                       if b1_ult.get("receta") else "definitiva: %s (la del donante)" % nm)
            if iw_forms:              # sus transformaciones (la plantilla: la del donante en esa forma)
                caps = [{"nombre": form_pretty(f), "tipo": "transformacion", "forma": k}
                        for k, f in enumerate(e["formas"][1:len(iw_forms)], 1)] + (caps or [])
            if caps:
                rb.write_caps(toml, caps)
                rb.log("capsulas propias: %d (renombralas en el editor si quieres)" % len(caps))
        except Exception as ex:  # noqa: BLE001
            rb.log("aviso: capsulas sin importar (%s)" % ex)
    rb.log("listo: %s (se monta al pulsar JUGAR o Reconstruir ahora)" % a.mod)
    return 0


def receta(toml_path):
    """Lo que hace falta para rehacer un import desde su personaje.toml (None si no es importado)."""
    import roster_build as rb  # noqa: PLC0415
    with open(toml_path, "rb") as fh:
        c = rb.tomllib.load(fh).get("personaje", {})
    if "origen_fuente" not in c:
        return None
    pre = str(c.get("preset", "")).partition(".")[2]
    ops = [o for o in str(c.get("preset_opciones", "")).split(";") if o]
    return dict(fuente=c["origen_fuente"], clave=c["origen_clave"], donante=int(c["origen_donante"]),
                id=c.get("id"), nombre=c.get("nombre", ""), preset=pre or None, opcion=ops,
                despues_de=c.get("origen_despues_de", c.get("despues_de")),
                golpes_donante=bool(c.get("origen_golpes_donante", False)),
                calibrar_altura=c.get("origen_calibrar_altura"))


def reimportar(mods, ns):
    """do_import con el mod que hubiera apartado en mods_respaldo/ (nunca se borra); si falla, vuelve."""
    import shutil  # noqa: PLC0415
    import time  # noqa: PLC0415
    import roster_build as rb  # noqa: PLC0415
    d = os.path.join(mods, ns.mod)
    bak = os.path.join(os.path.dirname(os.path.abspath(mods)), "mods_respaldo",
                       "%s_%s" % (ns.mod, time.strftime("%Y%m%d_%H%M%S")))
    n = 1
    while os.path.exists(bak) or os.path.exists(bak + "_fallido"):   # dos en el mismo segundo: no anidar
        bak = bak.rsplit("~", 1)[0] + "~%d" % n
        n += 1
    had = os.path.exists(d)
    if had:
        os.makedirs(os.path.dirname(bak), exist_ok=True)
        shutil.move(d, bak)
        rb.log("respaldo: %s" % bak)
    try:
        return do_import(ns)
    except BaseException:
        # fallo: lo hecho a medias tambien va al respaldo y el mod vuelve como estaba
        if os.path.exists(d):
            os.makedirs(os.path.dirname(bak), exist_ok=True)
            shutil.move(d, bak + "_fallido")
        if had:
            shutil.move(bak, d)
            rb.log("fallo: restaurado el mod anterior")
        raise


def rehacer(a):
    import roster_build as rb  # noqa: PLC0415
    mods = a.mods or rb.default_mods()
    rec = receta(os.path.join(mods, a.mod, "personaje.toml"))
    if rec is None:
        raise SystemExit("ERROR: %s no guarda su receta (importado con una version anterior)" % a.mod)
    ns = argparse.Namespace(fuente=rec["fuente"], clave=rec["clave"], mod=a.mod, nombre=rec["nombre"] or a.mod,
                            donante=rec["donante"], id=rec["id"], despues_de=rec["despues_de"], carpeta=a.carpeta, mods=mods,
                            us=a.us, golpes_donante=rec["golpes_donante"], preset=a.preset or rec["preset"],
                            opcion=rec["opcion"] if a.opcion is None else a.opcion,
                            calibrar_altura=getattr(a, "calibrar_altura", None) or rec["calibrar_altura"])
    rc = reimportar(mods, ns)
    # un port oficial rehecho conserva sus retoques de ports_oficiales.toml (fisica, formas, ki...), que la
    # receta de personaje.toml no guarda
    r = oficiales().get(a.mod, {}) if os.path.isfile(OFICIALES) else {}
    if r.get("extra") and r.get("clave") == rec["clave"] and r.get("fuente") == rec["fuente"]:
        rb.set_toml_keys(os.path.join(mods, a.mod, "personaje.toml"), {k: toml_value(v) for k, v in r["extra"].items()})
    return rc


OFICIALES = os.path.join(HERE, "ports_oficiales.toml")


def oficiales():
    """{mod: receta} de ports_oficiales.toml (los ports del proyecto, para recrearlos con tus discos)."""
    import roster_build as rb  # noqa: PLC0415
    with open(OFICIALES, "rb") as fh:
        return rb.tomllib.load(fh)


def toml_value(v):
    """Valor de Python -> literal TOML (int, texto, lista o booleano) para set_toml_keys."""
    return ("true" if v else "false") if isinstance(v, bool) else json.dumps(v, ensure_ascii=False)


def oficial(a):
    import roster_build as rb  # noqa: PLC0415
    cat = oficiales()
    mods = a.mods or rb.default_mods()
    pedidos = list(cat) if a.todos else list(a.mod)   # uno o varios ids (el pack de IW del lanzador pide varios)
    for mod in pedidos:
        if mod not in cat:
            raise SystemExit("no hay receta oficial '%s' (hay: %s)" % (mod, ", ".join(cat)))
    varios = a.todos or len(pedidos) > 1                # con varios, uno que falle no para a los demas
    hechos, fallos = [], []
    for mod in pedidos:
        r = cat[mod]
        if not source_path(r["fuente"]):
            rb.log("%s: falta el juego de origen (%s); se salta" % (mod, r["fuente"]))
            fallos.append(mod)
            continue
        ns = argparse.Namespace(fuente=r["fuente"], clave=r["clave"], mod=mod, nombre=r["nombre"],
                                donante=r.get("donante"), id=r.get("id"), despues_de=r.get("despues_de"),
                                carpeta=a.carpeta, mods=mods, us=a.us, golpes_donante=False,
                                preset=r.get("preset"), opcion=list(r.get("opciones", [])))
        try:
            reimportar(mods, ns)
            if r.get("extra"):
                rb.set_toml_keys(os.path.join(mods, mod, "personaje.toml"),
                                 {k: toml_value(v) for k, v in r["extra"].items()})
            if r.get("capsulas"):             # [[capsula]] de la receta (p. ej. el nombre de una transformacion)
                with open(os.path.join(mods, mod, "personaje.toml"), "a", encoding="utf-8") as fh:
                    for cap in r["capsulas"]:
                        fh.write("\n[[capsula]]\n" + "".join("%s = %s\n" % (k, toml_value(v)) for k, v in cap.items()))
            hechos.append(mod)
        except (Exception, SystemExit) as ex:  # noqa: BLE001
            if not varios:
                raise
            rb.log("%s: no se pudo crear (%s)" % (mod, ex))
            fallos.append(mod)
    rb.log("ports oficiales: %d creados (%s)%s" % (len(hechos), ", ".join(hechos) or "-",
                                                   "; sin crear: " + ", ".join(fallos) if fallos else ""))
    return 0 if hechos or not fallos else 1


def _relabel_awo(hd, old, new):
    """Cambia el prefijo de los huesos (VGT_ -> MVG_, mismo largo) solo en el #AWO (nombres de huesos, de los
    #AWG y etiquetas de los dibujos); las texturas (#AZT) no se tocan."""
    if len(old) != len(new):
        raise ValueError("prefijos de distinto largo: %s / %s" % (old, new))
    n, tbl = struct.unpack_from(">II", hd, 0x10)
    out = bytearray(hd)
    for k in range(n):
        off, size, _, _ = struct.unpack_from(">4I", hd, tbl + 16 * k)
        if size and hd[off:off + 4] == b"#AWO":
            seg = bytes(out[off:off + size])
            out[off:off + size] = seg.replace(old.encode() + b"_", new.encode() + b"_")
    return bytes(out)


def traje_desde_port(a):
    """Un port ya importado (mods/<mod>/personaje.toml) como traje extra de un personaje del juego
    (mods/<salida>/traje.toml, roster_build.build_trajes). El port sigue igual: no se quita nada."""
    import shutil  # noqa: PLC0415
    import tomllib  # noqa: PLC0415
    import roster_build as rb  # noqa: PLC0415
    mods = a.mods or rb.default_mods()
    src = os.path.join(mods, a.mod)
    cfg = tomllib.load(open(os.path.join(src, "personaje.toml"), "rb")).get("personaje", {})
    cid = a.personaje if a.personaje is not None else cfg.get("donante")
    dn = rb.IDS.get(cid)
    if dn is None or not dn.get("models"):
        raise SystemExit("ERROR: el personaje %r no es del juego" % cid)
    files = cfg.get("modelos", [])
    if not files:
        raise SystemExit("ERROR: %s no tiene modelos" % a.mod)
    work = rb.work_dir("traje_")
    us = a.us or rb.default_us()
    cmn = rb.Afs(os.path.join(us, "data_cmn.afs"), work)
    per = max(1, dn["models_per_costume"])
    forma = cfg.get("modelo_forma") or list(range(len(files)))
    # que modelo usa el juego en cada forma (roster_db form_models: [ID, modelo del traje]); sin el dato, uno por
    # modelo del traje 1
    fm = dn.get("form_models") or [[cid, k] for k in range(per)]
    out_mod = a.salida or ("traje_" + a.mod)
    dst = os.path.join(mods, out_mod)
    os.makedirs(os.path.join(dst, "modelos"), exist_ok=True)
    rels, hechos = [], {}
    for f, (fid_id, mi) in enumerate(fm):
        if fid_id != cid:                 # forma que es otro personaje (Vegeta SSJ4 = ID 92): el del juego tal cual
            otro = rb.DB.get("form_ids", {}).get(str(fid_id), {})
            nat = otro.get("models", [None])[min(mi, max(0, otro.get("models_per_costume", 1) - 1))]
            if nat is not None:
                rels.append("juego:%d" % nat)
                rb.log("traje: forma %d (ID %d) con el modelo del juego %d" % (f, fid_id, nat))
                continue
        if (fid_id, mi) in hechos:        # el juego reutiliza el modelo (SSJ2 de Vegeta = el del SSJ)
            rels.append(hechos[(fid_id, mi)])
            continue
        k = forma[min(f, len(forma) - 1)]  # forma del port mas cercana (sin la suya, la ultima que tenga)
        m = files[min(k, len(files) - 1)]
        hd = rb.to_hd(open(os.path.join(src, m), "rb").read(), work)
        want = rb.prefix(rb.skeleton(rb.to_hd(cmn.entry(dn["models"][min(mi, per - 1)]), work), work)[0])
        have = rb.prefix(rb.skeleton(hd, work)[0])
        if want and have and want != have:
            hd = _relabel_awo(hd, have, want)
            rb.log("traje: forma %d con los huesos de la forma del juego (%s_ -> %s_)" % (f, have, want))
        rel = "modelos/forma%d.bin" % (f + 1)
        open(os.path.join(dst, rel), "wb").write(hd)
        hechos[(fid_id, mi)] = rel
        rels.append(rel)
    nombre = a.nombre or cfg.get("nombre", a.mod)
    with open(os.path.join(dst, "traje.toml"), "w", encoding="utf-8") as fh:
        fh.write("# Traje de epoca creado con importar.py traje desde el port %s (que sigue instalado)\n" % a.mod)
        fh.write("[traje]\npersonaje = %d\nnombre = %s\nmodelos = [%s]\n"
                 % (cid, json.dumps(nombre, ensure_ascii=False), ", ".join('"%s"' % r for r in rels)))
        if not getattr(a, "sin_enlace", False):
            # en combate este traje es el personaje del port: sus golpes, capsulas y color (ficha 07)
            fh.write("enlazado = %s\n" % json.dumps(a.mod))
    shutil.rmtree(work, ignore_errors=True)
    emit("traje", out_mod, cid, nombre, len(rels))
    return 0


def main():
    # Atajo local XV2: no crea un personaje nuevo ni necesita montaje de roster.
    # La interfaz previa del launcher (importar xv2 ...) sigue disponible.
    if len(sys.argv) > 1 and sys.argv[1] == "xv2":
        from xeno_importar import main as xv2_main  # noqa: PLC0415
        return xv2_main(sys.argv[2:])
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("fuentes")
    p = sub.add_parser('ataques-sdbh', help='ataques de Heroes que puedes poner en adelante, atras o definitiva')
    p.add_argument('clave', help='codigo de lista sdbh')
    p = sub.add_parser("lista")
    p.add_argument("fuente")
    p.add_argument("--carpeta")
    i = sub.add_parser("importar")
    i.add_argument("fuente")
    i.add_argument("clave")
    i.add_argument("--mod", required=True)
    i.add_argument("--nombre", required=True)
    i.add_argument("--donante", type=int)
    i.add_argument("--id", type=int)
    i.add_argument("--despues-de", type=int)
    i.add_argument("--carpeta")
    i.add_argument("--mods")
    i.add_argument("--us")
    i.add_argument("--golpes-donante", action="store_true",
                   help="iw: golpes del donante en vez de los de Infinite World")
    i.add_argument("--preset", help="preset de presets_importar.toml (por defecto, el primero de la fuente)")
    i.add_argument("--opcion", action="append", default=[], metavar="CLAVE=VALOR",
                   help="cambia una opcion del preset (golpes, voces, fisica, altura, pose_select...)")
    calibrar = dict(type=float, nargs="?", const=1.5, metavar="UMBRAL",
                    help="iguala la altura en guardia a Goku HD si la cabeza se desvia mas de UMBRAL %% (1.5); "
                         "solo para complexiones parecidas a la suya")
    i.add_argument("--calibrar-altura", **calibrar)
    p = sub.add_parser("presets")
    p.add_argument("fuente")
    r = sub.add_parser("rehacer", help="vuelve a importar un personaje con su receta (personaje.toml)")
    r.add_argument("mod")
    r.add_argument("--mods")
    r.add_argument("--us")
    r.add_argument("--carpeta")
    r.add_argument("--preset", help="otro preset (por defecto, el que uso)")
    r.add_argument("--opcion", action="append", default=None, metavar="CLAVE=VALOR",
                   help="sustituye las opciones guardadas")
    r.add_argument("--calibrar-altura", **calibrar)
    lo = sub.add_parser("oficiales", help="lista los ports oficiales (ports_oficiales.toml)")
    lo.add_argument("--recetas", help="otro catalogo de recetas (p. ej. ports_vision.toml)")
    lo.add_argument("--mods", help="carpeta de mods donde mirar si ya esta instalado")
    t = sub.add_parser("traje", help="un port importado como traje extra de un personaje del juego")
    t.add_argument("mod", help="mod del port (p. ej. vis_iw_vegeta_saiyan)")
    t.add_argument("--personaje", type=int, help="ID del personaje del juego (por defecto, el donante)")
    t.add_argument("--nombre")
    t.add_argument("--salida", help="carpeta del mod nuevo (por defecto traje_<mod>)")
    t.add_argument("--sin-enlace", action="store_true",
                   help="solo el modelo (el traje usa los golpes y capsulas del personaje del juego)")
    t.add_argument("--mods")
    t.add_argument("--us")
    o = sub.add_parser("oficial", help="crea o rehace un port oficial desde tus discos")
    o.add_argument("--recetas", help="otro catalogo de recetas (p. ej. ports_vision.toml)")
    o.add_argument("mod", nargs="*", help="uno o varios ids de receta")
    o.add_argument("--todos", action="store_true")
    o.add_argument("--mods")
    o.add_argument("--us")
    o.add_argument("--carpeta")
    a = ap.parse_args()
    if getattr(a, "recetas", None):
        global OFICIALES
        OFICIALES = a.recetas if os.path.isabs(a.recetas) else os.path.join(HERE, a.recetas)
    if a.cmd == 'ataques-sdbh':
        import sdbh_ataques as sa
        try:
            with sa.abrir(sdbh_cpks()) as cpk:
                cat = sa.catalogo(cpk, a.clave)
                if not cat:
                    raise SystemExit('No hay bancos waza propios con esa clave. Consulta lista sdbh.')
                for code, (path, cam) in sorted(cat.items()):
                    print('%s  %s' % (code, 'con camara de Heroes' if cam else 'camara de B3'))
                print('Usa --opcion adelante=ID, --opcion atras=ID o --opcion definitiva=ID. Opcional: ID:ki:dano:tono:nombre')
        except (ValueError, OSError) as ex:
            raise SystemExit('Heroes: %s' % ex) from ex
        return
    if a.cmd == "rehacer":
        return rehacer(a)
    if a.cmd == "traje":
        return traje_desde_port(a)
    if a.cmd == "oficial":
        if not a.mod and not a.todos:
            ap.error("oficial: di que mod (o --todos)")
        return oficial(a)
    if a.cmd == "oficiales":
        import roster_build as rb  # noqa: PLC0415
        mods = a.mods or rb.default_mods()
        for mod, r in oficiales().items():
            # mod, nombre, fuente, listo|falta (juego de origen), instalado 1|0, preset
            d = os.path.join(mods, mod)   # desactivado (.disabled) tambien cuenta como instalado
            emit("oficial", mod, r["nombre"], r["fuente"], "listo" if source_path(r["fuente"]) else "falta",
                 1 if os.path.isdir(d) or os.path.isdir(d + ".disabled") else 0, "%s.%s" % (r["fuente"], r.get("preset", "")))
        return 0
    if a.cmd == "presets":
        for nm, pre in presets(a.fuente).items():
            o = preset_options(a.fuente, nm)
            emit("preset", nm, pre.get("descripcion", ""),
                 ";".join("%s=%s" % (k, str(v).lower() if isinstance(v, bool) else v)
                          for k, v in sorted(o.items()) if k != "descripcion"))
        return 0
    if a.cmd == "fuentes":
        for g, nm, st in GAMES:
            try:
                path = source_path(g)
            except ModuleNotFoundError:     # el conversor de ese juego no esta en este Kit
                path = None
            if g == "sdbh" and path and not awo_tool("sdbh_model.py"):
                st = "desarrollo"         # el conversor de modelos de Heroes aun no tiene linea de comandos
            emit("fuente", g, nm, st if path else "falta", path or "", NOTES[g])
        return 0
    if a.cmd == "lista":
        for e in list_source(a.fuente, a.carpeta):
            # clave, nombre, donante, clase (b1 | trajes | formas), cuantos, port, nombre sugerido
            kind, n = entry_kind(a.fuente, e)
            emit("personaje", e["clave"], e["nombre"], "" if e.get("donante") is None else e["donante"],
                 kind, n, 1 if e.get("port") else 0, suggested_name(a.fuente, e))
        for nm, pre in presets(a.fuente).items():    # los presets de la fuente (el launcher los lista)
            emit("preset", nm, pre.get("descripcion", ""))
        return 0
    return do_import(a)


if __name__ == "__main__":
    try:   # cronometro de tools/infra.py (INFRA-05); sin el, nada cambia
        sys.path.insert(0, os.path.join(ROOT, "tools"))
        try:
            from infra import cronometro
        finally:
            sys.path.pop(0)
    except Exception:  # noqa: BLE001  (sin tools/infra.py o roto: sin cronometro)
        import contextlib

        def cronometro(*_a, **_k):
            return contextlib.nullcontext()
    with cronometro("importar", detalle=" ".join(sys.argv[1:3])):
        rc = main()
    sys.exit(rc)
