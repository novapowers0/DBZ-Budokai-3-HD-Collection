#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""roster_build.py - Personajes NUEVOS para B3 HD (US): casillas extra en el select.

Un personaje nuevo es un mod "fuente" con `personaje.toml` (sin numeros de entrada):

    mods/<mod>/personaje.toml
    mods/<mod>/modelos/*.bin|*.amb   (uno por traje: #AMB PS2 de B3, #AMB HD o LZX)
    mods/<mod>/ui/                   (opcional: arte propio, ver *_fuente)

    [personaje]
    nombre = "Guldo"         # rotulo del select
    id = 22                  # opcional: plaza (ID libre: 22-26 y 31 = recortados de fabrica,
                             # 44-63 = plazas extra)
    donante = 21             # moveset, tecnicas, aura, voz y bocas de partida
    modelos = ["modelos/traje1.amb", "modelos/traje2.amb"]
    despues_de = 21          # opcional: ID tras el que aparece en la rueda (por defecto el donante)
    moveset = ["moveset/anm.bin"]  # opcional: moveset propio por forma (si no, el del donante);
                                   # con uno solo, todas las formas usan ese
    formas = 1                     # opcional: numero de formas (si no, las del donante; no mas)
    modelos_por_traje = 4          # opcional: modelos de cada traje (uno por forma: traje1 =
                                   # modelos 1..4, traje2 = 5..8...)
    modelo_forma = [0, 1, 2, 3]    # opcional: modelo (dentro del traje) de cada forma; por
                                   # defecto, si hay tantos modelos por traje como formas, cada
                                   # forma el suyo; si no, el reparto del donante
    ki_base = [3, 4, 4, 5]         # opcional: barras de ki a las que tiende cada forma
    fisica = "donante"             # opcional: pelo y colas del cinturon con la fisica de cadenas
                                   # del donante (o = ID de otro personaje); sin ella, rigidos
    transformacion = "donante"     # opcional: P+K+G y animaciones de transformarse del donante
                                   # (quita la de transformarse que traiga un port)
    camara = "moveset/cam.bin"     # opcional: camara/animaciones especiales propias
    tecnicas = "moveset/bsp.bin"   # opcional: efectos de tecnicas propios
    combos_tecnica = true          # opcional (por defecto si): tecnicas al final de los combos
                                   # (P,P,P,P y E...) como en el donante, para movesets propios
    definitiva_animaciones = "moveset/definitiva.json"  # opcional: la definitiva (cinematica del
                                   # donante) con animaciones propias: {"0x4a0": [anim, desde, hasta]}
                                   # por codigo de la cinematica (awo_tools/cinematica.py)
    aura_color = "morado"          # opcional: color del aura (nombre, "#RRGGBB" o tono 0-359;
                                   # solo cambia el tono: lo blanco o gris se queda igual)
    ki_color = "rojo"              # opcional: color de los efectos de sus tecnicas (ki, rayos)
    aura_de = "gogeta"             # opcional: el aura de otro personaje (ID 0-43 o gogeta,
                                   # gogeta_ssj4, vegito); se puede combinar con aura_color
    aura_formas = [0, 3, 4, 0]     # opcional: tipo de aura de cada forma (0..5; Gohan adulto:
                                   # 0 normal, 3 SSJ, 4 SSJ2 con rayos). Sin la clave, la del donante
    bocas = ["modelos/bocas.bin"]  # opcional: bocas propias (si no, las del donante re-etiquetadas)
    icono_fuente = "modelo"        # modelo (render cel-shading del 1er modelo, por defecto) |
                                   # imagen (ui/cara.png con fondo y aro oficiales) |
                                   # terminado (ui/icono.png tal cual)
    retrato_fuente = "modelo"      # modelo | imagen (ui/retrato.png) | terminado (ui/retrato_p1/p2.png)
    icono_ajuste = [1.0, 0, 0, 12]     # zoom, dx, dy (fraccion), giro (grados)
    retrato_ajuste = [1.0, 0, 0, 50]
    # hud_ajuste = [1.0, 0, 0, 0]  # manual (zoom, dx, dy, giro). Omitir para centrar los ojos por forma; uno por forma: [[], [0.4, 0, 0.1]] ([] = automatico).
    hud_centrado_ps2 = true        # centra la cara en 64/128 px de PS2; false conserva el encuadre 360 antiguo
                                   # ui/hud.png / ui/hud_1.png... terminadas de 256x128 tienen prioridad
    capsulas_nativas = [6, 7]      # opcional: capsulas de B3 que pide el moveset de un port de B3
    voces = "iw:JANENBA"           # opcional: voces de combate (iw:NOMBRE | b3:ID | donante | ninguna)
    gritos = "iw:JANENBA"          # opcional ("wav:gritos" = los .wav de esa carpeta del mod): gritos de los golpes (por defecto, la fuente de `voces`;
                                   # "b1:13" = banco de Budokai 1 del personaje 13 del ELF)

    [[capsula]]                    # opcional, varias: capsulas propias (ver Capsules mas abajo)
    nombre = "Hell Gate"
    tipo = "especial"              # especial | definitiva | transformacion (+ forma = 1)

Un FUSIONADO del juego como personaje suelto (issue #73) es otro personaje.toml SIN modelos:

    [personaje]
    ficha_nativa = 68        # ficha de combate del juego: 64 Gotenks, 68 Gogeta, 72 Vegito, 76 Kibito-shin
    forma_inicial = 3        # opcional: forma fusionada de esa ficha (por defecto la del fusionado;
                             # 64: 3-5, 68: 3, 72: 2-3, 76: 2)
    nombre = "Gogeta"        # opcional; donante (por defecto el de la fila nativa: Goku, Goten, Kibito)
                             # solo da la casilla (sitio en la rueda, partida guardada)

La casilla usa el modelo del juego de esa forma (no se copia: icono, retratos y vista previa
se pintan de el). En combate el runtime la cambia por la ficha nativa en esa forma, como
las filas de sub_821007E8 (ID = ficha, forma minima y maxima = forma, capsulas = la de la
forma): golpes, tecnicas, definitiva y voces son los del juego, sin tiempo de fusion.

Un traje EXTRA para un personaje que ya existe es otro mod fuente, con `traje.toml`:

    [traje]
    personaje = 0            # ID del personaje (0 = Goku)
    nombre = "Armadura Saiyan"
    modelos = ["modelos/base.amb", "modelos/kaioken.amb", ...]  # uno por forma, en el
                             # orden de sus transformaciones (Goku: base, Kaioken, SSJ, SSJ2,
                             # SSJ3, SSJ4); si faltan, se repite el ultimo. "juego:418" = el
                             # modelo del juego tal cual (forma sin modelo propio en el traje)
    (importar.py traje <mod> --personaje ID lo crea desde un port importado)

Los trajes se anaden detras de los del juego (el select los ofrece como uno mas). Las
formas que el juego guarda como otro personaje (Goku SSJ4) reciben su modelo alli.

`construir` junta TODOS los mods fuente activos en un unico mod generado `_roster`:
asigna IDs libres y entradas nuevas de data_cmn (al final del AFS), convierte los
modelos PS2->HD (ps2hd/amo2awo), copia y re-etiqueta las bocas del donante, pinta
iconos y rotulos en el espacio libre de las texturas 11/12 del select (data_usi
#2027), genera los retratos P1/P2 y calcula el encuadre del select con la altura del
esqueleto. El runtime (src/roster_ext.cpp + select_ext.cpp) lee `_roster/roster.toml`.

  python roster_build.py construir [--mods DIR] [--us DIR] [--force]
  python roster_build.py estado [--json]          # plazas libres / ocupadas y por que mod
  python roster_build.py vista --mod cut_guldo [--icono-ajuste 1.1,0,0.02,12] [--guardar]
  python roster_build.py capsulas --mod cut_janemba [--anadir "Hell Gate" especial] [--quitar 0]
  python roster_build.py capsulas --mod cut_janemba --importar [auto|iw|b1|b2|b3] [--lista nombres]
                                  # capsulas desde el moveset del port (nombres del juego de origen)
  python roster_build.py nuevo --mod cut_guldo --nombre Guldo --donante 21 \\
         --modelo a.amb --modelo b.amb [--cara cara.png] [--retrato retrato.png] [--id 22]
         [--captura preview.png]   # collage 3x2 de capturas: cara (celda 1) y retrato (0)

Necesita el runtime con entradas AFS anadidas (AfsVirtualSize, handback 2026-10-03).
"""
import argparse
import glob
import perezoso  # noqa: F401  (S2-01: numpy y PIL solo si hay algo que construir; antes que los demas)
from hornada_support import TreePublish, retire_tree, validate_roster
import hashlib
import io
import itertools
import json
import re
import os
import shutil
import struct
import sys
import tempfile
import threading
import time
import tomllib
import unicodedata
import zlib

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))


def toml_file(path):
    """TOML de un mod: tolera el BOM del Bloc de notas (tomllib lo rechaza); un archivo que no es
    UTF-8 da TOMLDecodeError como cualquier TOML roto (los except ya lo tratan)."""
    with open(path, "rb") as fh:
        data = fh.read()
    if data.startswith(b"\xef\xbb\xbf"):
        data = data[3:]
    try:
        text = data.decode("utf-8")
    except UnicodeDecodeError as exc:
        raise tomllib.TOMLDecodeError("no es UTF-8 (%s)" % exc, "", 0) from exc
    return tomllib.loads(text)
ROOT = os.path.abspath(os.path.join(HERE, ".."))
for p in (os.path.join(HERE, "lib"), os.path.join(ROOT, "awo_tools")):
    if os.path.isdir(p) and p not in sys.path:
        sys.path.append(p)
sys.path.insert(0, HERE)
import ojos_capsulas
import conversion  # noqa: E402,F401  (aviso claro si falta el paquete de conversion)
import swap_b3  # noqa: E402  (LZX + AFS)
import capsulas  # noqa: E402  (catalogo de capsulas, BCM, nombres)
import voces  # noqa: E402  (voces de combate: tabla por ID + ADX nuevos)
import gritos  # noqa: E402  (gritos de los golpes: banco lang_* por personaje)
import colores  # noqa: E402  (color del aura y del ki)

VERSION = 1
OUT_MOD = "_roster"
with open(os.path.join(HERE, "roster_db.json"), encoding="utf-8") as _catalogo:
    DB = json.load(_catalogo)
IDS = {e["id"]: e for e in DB["ids"]}
# La fila de tipo 8 de C-17 carga a C-18 durante la definitiva 107.
ACCEL_DANCE = 107
ACCEL_AYUDANTE = (30, 0)
# Plazas: los 6 IDs recortados de fabrica (22-26, 31) y los 20 IDs extra (44-63), vacios en
# todas las tablas por ID del juego (char96/char372 tienen 105 entradas; 44-63 sin usar).
ALL_IDS = list(DB["free_ids"]) + list(DB.get("extra_ids", []))
LZX = b"\x0f\xf5\x12\xee"
SELECT_ENTRY = 2027            # data_usi: texturas del select (#AZT)
TOURN_ENTRY = 2047             # data_usi: texturas del Torneo (#AZT): tex 14-21 = tiras de 5 iconos 280x56, 28-64 = rotulos x32
TOURN_STRIP_TEX = 14           # plantilla de las tiras de iconos (DDS 512x128 A8R8G8B8)
# El juego lee data_usi (ingles USA) o, con otro idioma, data_eng/spn/fra/ger/ita: las
# cinco tienen la misma estructura (2709 entradas, mismas texturas del select y catalogo).
# Todo lo que se escribe en data_usi se repite en ellas (sin esto, en espanol las casillas
# nuevas salian sin icono y el juego se cerraba al pasar por ellas).
DATA_LANGS = ("eng", "spn", "fra", "ger", "ita", "por", "jpn")   # por/jpn: copias de data_usi (pt y ja, el juego en ingles; ver asegurar_copias_pt_ja)
POSE_CODIGO_BASE = int(os.environ.get("DBZ3_POSE_CODIGO_BASE", "105"))   # primer codigo de pose del select para ids logicos
SELECT_POSES = (3881, 3882)    # data_cmn: poses del select (#ACM, una por ID; #CSK codigo = ID)
ICON_TEX = 11                  # textura 1024x1024 del marco de la rueda (45 % libre)
FONT = "C:/Windows/Fonts/comicbd.ttf"
PORTRAIT_SCALE = 1.3


def work_dir(prefix):
    """Carpeta de trabajo temporal: DBZ3_TMP o tmp/ dentro de la carpeta del juego (antes quedaban carpetas
    importar_* de cientos de MB en %TEMP%); se borra al salir del proceso."""
    import atexit  # noqa: PLC0415
    import afs_pair  # noqa: F401, PLC0415  (carga rutas_locales.ruta en una copia de desarrollo)
    base = os.environ.get("DBZ3_TMP") or os.path.join(ROOT, "tmp")
    os.makedirs(base, exist_ok=True)
    d = tempfile.mkdtemp(prefix=prefix, dir=base)
    atexit.register(shutil.rmtree, d, True)
    return d


AVISOS = []   # (carpeta, texto) de cada "!! carpeta: texto": el launcher los ensena en ese mod


def log(*a):
    txt = " ".join(str(x) for x in a)
    if txt.startswith("!! ") and ": " in txt:
        AVISOS.append(tuple(txt[3:].split(": ", 1)))
    print(*a, flush=True)


def progress(k, n, what):
    """Linea que el launcher convierte en barra de carga ("Preparando personajes")."""
    log("@progreso %d/%d %s" % (k, n, what))


def default_mods():
    for p in (os.path.join(ROOT, "mods"), os.path.join(ROOT, "out", "build", "win-amd64-release", "mods")):
        if os.path.isdir(p):
            return p
    return os.path.join(ROOT, "mods")


def default_us():
    return os.path.dirname(swap_b3.DEFAULT_AFS)


def asegurar_copias_pt_ja(us):
    """pt y ja no son idiomas del juego (lee data_usi en ingles): cada uno tiene su copia de data_usi.afs (data_por / data_jpn)
    para que las escenas propias salgan traducidas. Se crea una vez; el juego la usa si existe (roster_ext.cpp, sub_821D3EB8)."""
    usi = os.path.join(us, "data_usi.afs")
    if not os.path.isfile(usi):
        return
    for lk in ("por", "jpn"):
        dst = os.path.join(us, "data_%s.afs" % lk)
        if not os.path.isfile(dst):
            shutil.copyfile(usi, dst)
            log("copia de idioma creada: data_%s.afs" % lk)


def us_dir(us=None):
    """La carpeta us/ del Budokai 3 HD: `us` si su data_cmn.afs es el bueno; si no, la que encuentre
    swap_b3.find_us (carpeta del launcher, DBZ3/us...). Sin ninguna: swap_b3.NoGameData (mensaje claro)."""
    return os.path.normpath(os.path.dirname(swap_b3.b3_afs(os.path.join(us or default_us(), "data_cmn.afs"))))   # entra en sello_sin_heroe: C:/x y C:\x son la misma


# ---------------------------------------------------------------- AFS / LZX
class Afs:
    def __init__(self, path, work):
        # todos los lectores pasan por aqui: un data_cmn.afs de otro juego (IW, B1, PS2) o cortado se
        # cambia por el bueno o da un error claro (antes: IndexError en la vista previa)
        self.path, self.work = swap_b3.b3_afs(path), work
        self.index = swap_b3.read_afs_index(self.path)
        # Solo el AFS del creador conoce el contexto de la vista. Cargar el
        # adaptador despues de que vista_heroe termine de definir su API.
        if type(self) is not Afs:
            vista = sys.modules.get("vista_heroe")
            if type(self) is getattr(vista, "AfsRoster", None) and not getattr(vista, "_ajuste_ropa_b3", False):
                import importlib.util
                adaptador = os.path.join(os.path.dirname(HERE), "src", "cac", "ajuste_ropa_b3.py")
                if os.path.isfile(adaptador):
                    spec = importlib.util.spec_from_file_location("ajuste_ropa_b3", adaptador)
                    ropa = importlib.util.module_from_spec(spec)
                    spec.loader.exec_module(ropa)
                    ropa.conectar(vista)

    def raw(self, n):
        if not 0 <= n < len(self.index):
            raise IndexError("%s: no tiene la entrada %d (%d entradas)" % (self.path, n, len(self.index)))
        a, s = self.index[n]
        with open(self.path, "rb") as f:
            f.seek(a)
            return f.read(s)

    def entry(self, n):
        return unlzx(self.raw(n), self.work)


# ------------------------------------------------ cache de contenido (LZX / modelos)
# Todo lo pesado y reproducible del montaje (descomprimir LZX, comprimir LZX, convertir
# PS2->HD) se recuerda por CONTENIDO (sha256 de lo que entra): una reconstruccion que no
# cambia un bin no vuelve a llamar a xbcompress/xbdecompress ni a convertir. La clave lleva
# la firma de la herramienta que produce el dato (si cambia, la cache vieja no se usa) y la
# carpeta la pone construir (<juego>/mods_cache, junto a la de retratos).
CACHE_DIR = None
_MEM = {}
_MEM_BYTES = [0]
def _system_ram():
    """(total, libre) en bytes; (0, 0) si el sistema no lo dice."""
    try:
        if os.name == "nt":
            import ctypes

            class _Mem(ctypes.Structure):
                _fields_ = [("dwLength", ctypes.c_ulong), ("dwMemoryLoad", ctypes.c_ulong),
                            ("ullTotalPhys", ctypes.c_ulonglong), ("ullAvailPhys", ctypes.c_ulonglong),
                            ("ullTotalPageFile", ctypes.c_ulonglong), ("ullAvailPageFile", ctypes.c_ulonglong),
                            ("ullTotalVirtual", ctypes.c_ulonglong), ("ullAvailVirtual", ctypes.c_ulonglong),
                            ("ullAvailExtendedVirtual", ctypes.c_ulonglong)]

            m = _Mem()
            m.dwLength = ctypes.sizeof(m)
            if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(m)):
                return int(m.ullTotalPhys), int(m.ullAvailPhys)
            return 0, 0
        total = avail = 0
        with open("/proc/meminfo", encoding="ascii", errors="replace") as fh:
            for line in fh:
                if line.startswith("MemTotal:"):
                    total = int(line.split()[1]) * 1024
                elif line.startswith("MemAvailable:"):
                    avail = int(line.split()[1]) * 1024
        return total, avail
    except Exception:  # noqa: BLE001 (nunca debe impedir el montaje)
        return 0, 0


def _mem_cache_max():
    """Tope de la cache en RAM. En un PC de 4-8 GB 384 MB era demasiado: se escala por
    tramos y nunca pasa de 1/12 de la RAM libre que hay al empezar el montaje."""
    manual = os.environ.get("DBZ3_ROSTER_MEM_MB")
    if manual:
        try:                        # prueba / ajuste manual (no se documenta)
            return max(8, int(manual)) * 1024 * 1024
        except ValueError:
            pass
    total, libre = _system_ram()
    if total <= 0:
        return 384 * 1024 * 1024
    if total <= 5 * 1024 ** 3:
        base = 96 * 1024 * 1024
    elif total <= 7 * 1024 ** 3:
        base = 128 * 1024 * 1024
    elif total <= 9 * 1024 ** 3:
        base = 192 * 1024 * 1024
    else:
        base = 384 * 1024 * 1024
    return min(base, max(48 * 1024 * 1024, libre // 12))


_MEM_MAX = _mem_cache_max()         # tope de la cache en memoria (lo demas, en disco)
_PRUNE = {}
_TAGS = {}


def _file_tag(path):
    """sha256 corto de `path`: la firma de la herramienta que produce el dato cacheado."""
    tag = _TAGS.get(path)
    if tag is None:
        try:
            with open(path, "rb") as fh:
                tag = hashlib.sha256(fh.read()).hexdigest()[:16]
        except OSError:
            tag = "sin-fichero"
        _TAGS[path] = tag
    return tag


def _content_key(prefix, data):
    return "%s-%s" % (prefix, hashlib.sha256(data).hexdigest())


def _mem_store(folder, key, data):
    if len(data) > 8 * 1024 * 1024 or _MEM_BYTES[0] > _MEM_MAX:
        return
    if (folder, key) not in _MEM:
        _MEM[(folder, key)] = data
        _MEM_BYTES[0] += len(data)


def _prune(folder, cap_mb):
    """Poda la cache en disco (si paso del tope) por fecha: el dato se regenera si vuelve a hacer falta."""
    n = _PRUNE[folder] = _PRUNE.get(folder, 0) + 1
    if n % 64 != 1 or not CACHE_DIR:   # la 1a escritura de cada arranque tambien poda: con pocas por sesion la cache crecia sin tope
        return
    d = os.path.join(CACHE_DIR, folder)
    try:
        files = sorted(((e.stat().st_mtime, e.path, e.stat().st_size) for e in os.scandir(d)),
                       key=lambda x: x[0])
    except OSError:
        return
    total = sum(s for _, _, s in files)
    cap = cap_mb * 1024 * 1024
    for _, path, size in files:
        if total <= cap * 8 // 10:
            break
        try:
            os.remove(path)
            total -= size
        except OSError:
            pass


def _cached(folder, key, make, cap_mb=512):
    """Valor de `make()` recordado por contenido: memoria y (si construir dio carpeta) disco."""
    hit = _MEM.get((folder, key))
    if hit is not None:
        return hit
    path = os.path.join(CACHE_DIR, folder, key) if CACHE_DIR else None
    if path:
        try:
            with open(path, "rb") as fh:
                data = fh.read()
            _mem_store(folder, key, data)
            try:
                os.utime(path)   # LRU: leer renueva la fecha, asi _prune (por fecha) poda lo menos usado
            except OSError:
                pass
            return data
        except OSError:
            pass
    data = make()
    _mem_store(folder, key, data)
    if path:
        try:
            d = path.rsplit(os.sep, 1)[0]
            os.makedirs(d, exist_ok=True)
            tmp = "%s.%d.%d.tmp" % (path, os.getpid(), threading.get_ident())
            with open(tmp, "wb") as fh:
                fh.write(data)
            os.replace(tmp, path)
        except OSError:
            pass
        _prune(folder, cap_mb)
    return data


def unlzx(b, work):
    if b[:4] != LZX:
        return bytes(b)
    return _cached("lzx_d", _content_key(swap_b3.base.LZX_EMPAQUETADOR, b),
                   lambda: _unlzx_raw(b, work), cap_mb=2048)


def _unlzx_raw(b, work):
    src, dst = os.path.join(work, "in.lzx"), os.path.join(work, "out.bin")
    open(src, "wb").write(b)
    swap_b3.lzx_decompress(src, dst, work)
    return open(dst, "rb").read()


# Compresion LZX en paralelo durante "construir" (antes, un xbcompress tras otro: el montaje
# tardaba ~10 min). Fuera de construir, write_entry sigue siendo sincrono.
_POOL = None
_PENDING = {}
_SEQ = itertools.count(1)   # next() es atomico: write_entry se llama tambien desde los hilos de idioma


def _file_sha256(path):
    """sha256 leyendo por trozos: no hace falta tener el bin entero en RAM solo para la clave."""
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def _compress(raw, dst, work, key=None, data=None):
    def comprimir():
        if data is not None:           # acierto que la poda borro entre medias: el bin, ahora si, a disco
            with open(raw, "wb") as fh:
                fh.write(data)
        swap_b3.lzx_compress(raw, dst, work)
        with open(dst, "rb") as fh:
            return fh.read()

    # Clave por contenido sin duplicar el bin en memoria (antes se leia entero solo para
    # hashearlo y se tenia otra copia en el llamador).
    if key is None:
        key = "%s-%s" % (swap_b3.base.LZX_EMPAQUETADOR, _file_sha256(raw))
    # El reparto completo comprimido pasa de 600 MB: con 256 cada montaje expulsaba lo del anterior y no acertaba nunca.
    blob = _cached("lzx_c", key, comprimir, cap_mb=1536)
    with open(dst, "wb") as fh:
        fh.write(blob)
    if os.path.exists(raw):
        os.remove(raw)


# INFRA-05: la clave LZX se calcula del bin en memoria (no se relee del disco) y, si ya esta en la
# cache, el bin no se escribe a disco; la salida es la misma (misma clave, mismo blob).
# DBZ3_ROSTER_SIN_CACHE=1 vuelve al camino de antes.
_SIN_ATAJO = os.environ.get("DBZ3_ROSTER_SIN_CACHE") == "1"


_EN_CRUDO = (getattr(swap_b3.base, "lzx_libre", None) is not None and swap_b3.base.lzx_libre.disponible()
             and not (os.environ.get("DBZ3_LZX_COMPRIMIR") and os.path.exists(swap_b3.base.XBCOMPRESS)))


def write_entry(mod_dir, afs, n, data, work):
    d = os.path.join(mod_dir, "us", afs, str(n))
    os.makedirs(d, exist_ok=True)
    dst = os.path.join(d, "geom.bin")
    prev = _PENDING.pop(dst, None)
    if prev is not None:
        prev.result()                  # la misma entrada otra vez: primero la anterior
    if _EN_CRUDO and not _SIN_ATAJO:   # sin compresor no hay nada que recordar: el bin relleno va directo a su sitio
        with open(dst, "wb") as fh:
            fh.write(swap_b3.base.lzx_libre.empaquetar(data))
        return
    raw = os.path.join(work, "raw_%d.bin" % next(_SEQ))
    key, hit = None, None
    if not _SIN_ATAJO:
        key = "%s-%s" % (swap_b3.base.LZX_EMPAQUETADOR, hashlib.sha256(data).hexdigest())
        if ("lzx_c", key) in _MEM or (CACHE_DIR and os.path.isfile(os.path.join(CACHE_DIR, "lzx_c", key))):
            hit = bytes(data)          # acierto: el bin solo hace falta si la poda borra la entrada
    if hit is None:
        with open(raw, "wb") as fh:
            fh.write(data)
    if _POOL is None:
        _compress(raw, dst, work, key, hit)
    else:
        _PENDING[dst] = _POOL.submit(_compress, raw, dst, work, key, hit)


def flush_entries():
    """Espera a que terminen las compresiones pendientes (y relanza su error si lo hubo)."""
    while _PENDING:
        _, f = _PENDING.popitem()
        f.result()


# ---------------------------------------------------------------- poses del select
def _suffix(name):
    return name.split("_", 1)[1] if "_" in name else name


def acm_read(b):
    """#ACM HD -> (nombres, [(flags, var, frames, {sufijo: [pista giro, pista pos]} | None)])."""
    n, t, nb, no = struct.unpack(">4I", b[0x10:0x20])
    names = [b[no + 32 * i:no + 32 * i + 32].split(b"\0")[0].decode("latin1") for i in range(nb)]
    anims = []
    for k in range(n):
        flags, var, nf, off = struct.unpack_from(">4I", b, t + 16 * k)
        if not off:
            anims.append((flags, var, nf, None))
            continue
        per = 3 if flags & 0x10 else 2
        bones = {}
        for j in range(nb):
            tr = []
            for i in range(2):
                p = struct.unpack_from(">I", b, off + 4 * (per * j + i))[0]
                nk = struct.unpack_from(">I", b, p + 8)[0] if p else 0
                tr.append(b[p:p + 12 + (8 if i == 0 else 16) * nk] if p else None)
            bones[_suffix(names[j])] = tr
        anims.append((flags, var, nf, bones))
    return names, anims


def anm_giros_dos_claves(amb):
    """Un giro de UNA clave prolongada deja sin pose esa rama en combate (matrices no finitas entre el primer y el
    ultimo cuadro); si es el cuello, el rival que lo mira pierde ademas la cabeza (Goku Xeno, 21/12). El juego no
    trae ninguno. Se repite la clave en el ultimo cuadro. -> amb (el mismo objeto si no habia nada que tocar)."""
    for k, (off, size, _, _) in enumerate(capsulas.amb_children(amb)):
        if amb[off:off + 4] == b"#ACM":
            break
    else:
        return amb
    b = bytearray(amb[off:off + size])
    n, t, nb, no = struct.unpack_from(">4I", b, 0x10)
    huecos = {}             # puntero a la pista de giro -> cuadros (las tablas pueden compartirse)
    for i in range(n):
        flags, _, nf, tabla = struct.unpack_from(">4I", b, t + 16 * i)
        if not tabla or nf < 2:
            continue
        for j in range(nb):
            h = tabla + 4 * (3 if flags & 0x10 else 2) * j
            p = struct.unpack_from(">I", b, h)[0]
            if p and struct.unpack_from(">I", b, p + 8)[0] == 1:
                huecos[h] = max(nf, huecos.get(h, 0))
    if not huecos:
        return amb
    extra, hechas = bytearray(), {}
    for h, nf in huecos.items():
        p = struct.unpack_from(">I", b, h)[0]
        if (p, nf) not in hechas:
            hechas[p, nf] = no + len(extra)
            extra += b[p:p + 8] + struct.pack(">I", 2) + b[p + 12:p + 20] + struct.pack(">H", nf - 1) + b[p + 14:p + 20]
        struct.pack_into(">I", b, h, hechas[p, nf])
    extra += bytes((-len(extra)) % 32)
    b[no:no] = extra        # la tabla de nombres sigue al final
    struct.pack_into(">I", b, 0x1C, no + len(extra))
    return capsulas.amb_rebuild(amb, {k: bytes(b)})


def acm_append(b, new):
    """#ACM HD con las animaciones `new` [(flags, var, frames, {sufijo: pistas})] anadidas al
    final (las pistas se asignan a los huesos de la tabla por sufijo; sin escala). Si alguna
    pista usa un sufijo ausente de la tabla, ese hueso se anade al final de la tabla."""
    n, t, nb, no = struct.unpack(">4I", b[0x10:0x20])
    names = [b[no + 32 * i:no + 32 * i + 32].split(b"\0")[0].decode("latin1") for i in range(nb)]
    suf = [_suffix(nm) for nm in names]
    pref = names[0].split("_", 1)[0] + "_" if names and "_" in names[0] else ""
    extra = []
    for _, _, _, bones in new:
        for s in sorted(bones):
            if s not in suf and s not in extra:
                extra.append(s)
    names2 = names + [pref + s for s in extra]
    suf2 = suf + extra
    nb2 = len(names2)
    out = bytearray(b[:t])
    out += bytes(16 * (n + len(new)))
    movido = {}
    for k in range(n):
        flags, var, nf, off = struct.unpack_from(">4I", b, t + 16 * k)
        if not off:
            struct.pack_into(">4I", out, t + 16 * k, flags, var, nf, 0)
            continue
        per = 3 if flags & 0x10 else 2
        out += bytes((-len(out)) % 16)
        blk = len(out)
        out += bytes(4 * per * nb2)
        struct.pack_into(">4I", out, t + 16 * k, flags, var, nf, blk)
        for j in range(nb):
            for c in range(per):
                p = struct.unpack_from(">I", b, off + 4 * (per * j + c))[0]
                if not p:
                    continue
                key = (p, c)
                if key not in movido:
                    out += bytes((-len(out)) % 4)
                    movido[key] = len(out)
                    out += b[p:p + 12 + (8 if c == 0 else 16) * struct.unpack_from(">I", b, p + 8)[0]]
                struct.pack_into(">I", out, blk + 4 * (per * j + c), movido[key])
    for k, (flags, var, nf, bones) in enumerate(new):
        out += bytes((-len(out)) % 16)
        blk = len(out)
        out += bytes(8 * nb2)
        for j, s in enumerate(suf2):
            trs = bones.get(s) or [None, None]
            if isinstance(trs, (bytes, bytearray)):
                trs = [trs]
            for i, tr in enumerate(list(trs)[:2]):
                if tr:
                    out += bytes((-len(out)) % 4)
                    struct.pack_into(">I", out, blk + 4 * (2 * j + i), len(out))
                    out += tr
        struct.pack_into(">4I", out, t + 16 * (n + k), flags & ~0x10, var, nf, blk)
    out += bytes((-len(out)) % 16)
    no_new = len(out)
    struct.pack_into(">4I", out, 0x10, n + len(new), t, nb2, no_new)
    for nm in names2:
        out += nm.encode("latin1")[:31].ljust(32, b"\0")
    return bytes(out)


# Bancos base de combate US comprobados en motor. Las huellas corresponden
# al #AMB montado con su relleno de lectura, antes y después de la corrección.
_REPOSO_SDBH_US = {
    ("GXO", 0): ("786f1338789cc46112b85b9f877e5498704d62f35c8e29312a64e8e33d50f8ec",
                   "04741a59121610eb30d4ebaa0468b966597a3e7b15f11693e17a2768823aebba"),
    ("BLS", 0): ("917844003e7508962190f1a19d04127d0c1396e5d75bcafab32c59b336dd95c4",
                   "65c6850d953580b14ce6b50798ad4cf520f4486bf42a8a6851af80ef2d058a1d"),
    ("21G", 30): ("e56709124575ac27a7bc6f8625245906ab7935374ce1b166706763e6a2c862b0",
                   "17daa05c0cf0ab15e59ff74d00c5ea1b681d615776d37c66460e503d3ae856e7"),
    ("TWA", 15): ("85e4d1d10393e99805b7294d7f65aec54618e77730e2567ce4fc290d01798f81",
                   "f7d1b18673081d9455045d937d4e1c1e26002314c7d65f4c3c21c784538cba10"),
}


# C2. Corrección local (x, y, z, w) de las piernas al mezclar reposo y guardia.
# Solo son válidos los bancos indicados arriba. No cambian tiempos ni posiciones.
_APOYO_SDBH_US = {
    "21G": {
        0: {
            "LLEGROT": (-0.0035553654840, -0.1142777772865, -0.0273611747338, 0.9930656147063),
            "LLEG1": (-0.0205069184892, 0.0136538772183, 0.1046743489407, 0.9942013471148),
            "LLEG2": (0.0843554022896, -0.0038857201922, 0.0312802422454, 0.9959370530953),
            "LFOOT1": (0.0069739345275, -0.0503592684777, 0.0249462072998, 0.9983952098528),
            "RLEGROT": (-0.0108785963510, -0.1725447591155, 0.0447817618834, 0.9839230437620),
            "RLEG1": (0.0704957382348, -0.0226315569492, 0.1506261977225, 0.9858143395592),
            "RLEG2": (-0.1981229784161, 0.0389208020369, 0.0654526033675, 0.9772146198787),
            "RFOOT1": (0.0744271117316, 0.0937149626694, 0.0673929249487, 0.9905232478231),
        },
        2: {
            "LLEGROT": (-0.1068740091584, 0.0263678066177, 0.0414611823871, 0.9930577300921),
            "LLEG1": (-0.0240091371982, -0.0475825266435, -0.0043808628135, 0.9985691125457),
            "LLEG2": (-0.1310882849537, 0.0555217955581, -0.0083274583052, 0.9897796952878),
            "LFOOT1": (-0.0257563497537, 0.0343246023325, 0.0105584451637, 0.9990229984129),
            "RLEGROT": (0.2456542226678, 0.1403247779780, -0.1222740922181, 0.9513211896847),
            "RLEG1": (0.0642707351470, 0.1654590566573, -0.0653494336317, 0.9819480763756),
            "RLEG2": (0.2026598200727, -0.1371898905095, 0.0169561102755, 0.9694433565683),
            "RFOOT1": (0.0256639411522, -0.0621595469369, 0.0035126535190, 0.9977300306768),
        },
    },
    "TWA": {
        0: {
            "LLEGROT": (-0.0901652383776, 0.0797347118886, 0.1182813719551, 0.9856582179218),
            "LLEG1": (-0.0952008318407, -0.1199606257029, -0.0827773446729, 0.9847305017652),
            "LLEG2": (-0.0737675137690, 0.0190673542748, 0.0076476884129, 0.9970638408724),
            "LFOOT1": (0.0364665289723, 0.0577651196068, 0.0069471382348, 0.9976397749147),
        },
        2: {
            "LLEGROT": (0.1694402372294, -0.0046609012182, 0.0232621508615, 0.9852548677093),
            "LLEG1": (0.1563769879630, 0.0152719273672, 0.0027576647638, 0.9875755166847),
            "LLEG2": (0.0711264813930, -0.0720834624003, 0.0113574697657, 0.9947944541329),
            "LFOOT1": (-0.0568385220158, -0.0941683106614, -0.0123430639778, 0.9938558046587),
        },
    },
}


def _apoyo_sdbh_us(acm, csk, donante, ajustes):
    """En estos dos bancos el motor escala la cadera según el autor del clip."""
    import math
    import altura

    _, tabla, huesos, nombres = struct.unpack_from(">4I", acm, 16)
    for codigo, giros in ajustes.items():
        indice, = struct.unpack_from(">H", csk, capsulas.csk_block_at(csk, codigo))
        desc = tabla + 16 * indice
        struct.pack_into(">I", acm, desc + 4, donante)
        pistas, = struct.unpack_from(">I", acm, desc + 12)
        for j in range(huesos):
            inicio = nombres + 32 * j
            nombre = acm[inicio:inicio + 32].split(b"\0", 1)[0].decode("latin1")
            ajuste = giros.get(_suffix(nombre))
            if ajuste is None:
                continue
            pista, = struct.unpack_from(">I", acm, pistas + 8 * j)
            n, = struct.unpack_from(">I", acm, pista + 8)
            for pos in range(pista + 14, pista + 14 + 8 * n, 8):
                q = altura.euler(struct.unpack_from(">3H", acm, pos))
                x, y, z, w = altura.qmul(q, ajuste)
                # Volver a Euler Z*Y*X de #ACM, con una vuelta por 65536 unidades.
                rx = math.atan2(2 * (w*x + y*z), 1 - 2 * (x*x + y*y))
                ry = math.asin(max(-1., min(1., 2 * (w*y - z*x))))
                rz = math.atan2(2 * (w*z + x*y), 1 - 2 * (y*y + z*z))
                angulos = [round(a * 32768 / math.pi) & 0xffff for a in (rx, ry, rz)]
                struct.pack_into(">3H", acm, pos, *angulos)


# char96.formas[k]+0 de los personajes del juego cuya identidad de movimientos cambia con la forma; el resto, su propio ID.
_FORMAS_MOV = {7: (7, 7, 7, 93), 27: (27, 94, 95, 96, 97, 96), 33: (33, 99, 100, 100), 38: (38, 102, 38), 40: (40, 104)}
_FORMAS_N = (5, 1, 2, 3, 4, 1, 2, 4, 3, 2, 2, 3, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 1, 6, 1, 1, 1, 1, 1, 4, 1, 1, 1,
             2, 3, 1, 2, 1, 1, 1)


def talla_motor(c, k):
    """ID con el que el motor escala la cadera de la forma k de un clon (la del donante: src/roster_ext.cpp). None: sin donante."""
    de, fd, src = c.get("formas_de") or [], c.get("formas_donante") or [], c.get("donante")
    if len(de) >= 4:
        src, k = de[2 * min(k, len(de) // 2 - 1):][:2]
    elif fd:
        k = fd[min(k, len(fd) - 1)]
    if not isinstance(src, int) or not 0 <= src < len(_FORMAS_N):
        return None
    if fd or len(de) >= 4:
        k = min(k, _FORMAS_N[src] - 1)
    return _FORMAS_MOV.get(src, (src,) * _FORMAS_N[src])[k] if k < _FORMAS_N[src] else 0


def apoyo_sdbh(banco, c, k):
    """Factor de cadera 1 tambien cuando el donante tiene otra talla: autor = el ID que usa el motor."""
    yo = talla_motor(c, k) if c.get("origen_fuente") == "sdbh" else None
    if yo is None:
        return banco
    import altura  # noqa: PLC0415
    return banco if altura.H[yo] == 1 else altura.autor_destino(banco, yo)[0]


def caras_sdbh(banco, modelo):
    """Cara propia en los gestos del donante que el modelo no tiene (Vados se quedaba con los ojos abiertos en la risa de la victoria).
    Tipo 6, grupo 2 del #CSK = cambio de cara. 23 = ojos cerrados de risa -> 1.
    El resto (2, 10, 18, 24, 28, 55) se deja: sin comprobar en el juego."""
    tiene = {int(n) for n in re.findall(rb"_L(\d+)(?:_S\d+)?_FACE", modelo)}
    cambio = {a: b for a, b in ((23, 1),) if a not in tiene and b in tiene}
    i = banco.find(b"#CSK")
    if i < 0 or not cambio:
        return banco
    out, fin = bytearray(banco), len(banco) - i
    for k in range(0x480):
        a, = struct.unpack_from(">I", banco, i + 0x20 + 4 * k)
        if not 0 < a < fin - 48:
            continue
        n, t = struct.unpack_from(">2I", banco, i + a + 0x28)
        if not 0 < n < 40 or not 0 < t < fin - 8 * n:
            continue
        for j in range(n):
            tipo, lineas, off = struct.unpack_from(">2HI", banco, i + t + 8 * j)
            if tipo != 6 or lineas > 200 or off + 16 * lineas > fin:
                continue
            for q in range(i + off, i + off + 16 * lineas, 16):
                grupo, _, cara = struct.unpack_from(">3H", banco, q + 6)
                if grupo == 2 and cara in cambio:
                    struct.pack_into(">H", out, q + 10, cambio[cara])
    return bytes(out)


def _acm_copias(b, copias):
    """#ACM HD con una fila mas por cada (fila, autor) de `copias`: mismas pistas, tabla propia, otro autor."""
    n, t, nb, no = struct.unpack_from(">4I", b, 0x10)
    fin, m = t + 16 * n, 16 * (len(copias) + len(copias) % 2)
    mueve = lambda p: p + m if p >= fin else p
    out = bytearray(b[:fin]) + bytes(m) + b[fin:]
    struct.pack_into(">4I", out, 0x10, n + len(copias), t, nb, mueve(no))
    hechos = set()
    for k in range(n):
        flags, var, nf, off = struct.unpack_from(">4I", b, t + 16 * k)
        if not off:
            continue
        struct.pack_into(">I", out, t + 16 * k + 12, mueve(off))
        if off not in hechos:
            hechos.add(off)
            for j in range(nb * (3 if flags & 0x10 else 2)):
                p, = struct.unpack_from(">I", b, off + 4 * j)
                struct.pack_into(">I", out, mueve(off) + 4 * j, mueve(p) if p else 0)
    for i, (k, autor) in enumerate(copias):
        flags, _, nf, off = struct.unpack_from(">4I", out, t + 16 * k)
        # tabla de punteros propia: el motor la relocaliza una vez POR FILA; compartida, suma la base dos veces y cierra el juego
        out += bytes(-len(out) % 16)
        struct.pack_into(">4I", out, fin + 16 * i, flags, autor, nf, len(out))
        out += out[off:off + 4 * nb * (3 if flags & 0x10 else 2)]
    return bytes(out)


def apoyo_formas(bancos, c):
    """Los clips de todas las formas estan en el banco de la 1 (sub_821093C8) y apoyo_sdbh los firma con la talla de la 1. Si la
    forma k tiene otra (Freezer .72 -> 1.12), el motor le sube la cadera un 56 %: Frost y Golden Freezer flotaban media pierna.
    Se le da a esa forma su propia fila de cada clip que usa, firmada con su ID. bancos = uno por forma, ya con apoyo_sdbh."""
    yos = [talla_motor(c, k) for k in range(len(bancos))] if c.get("origen_fuente") == "sdbh" else [None]
    if None in yos:
        return bancos
    import altura  # noqa: PLC0415
    if all(altura.H[yo] == altura.H[yos[0]] for yo in yos):
        return bancos
    base, res, nuevas = capsulas.amb_children(bancos[0]), list(bancos), {1: {}, 2: {}}
    # Los mods antiguos pueden no tener los dos bancos de clips. Conserva su montaje original.
    if len(base) < 3 or any(tam < 32 or off + tam > len(bancos[0]) or bancos[0][off:off+4] != b"#ACM"
                            for off, tam, *_ in base[1:3]):
        return bancos
    acm = {h: bancos[0][base[h][0]:base[h][0] + base[h][1]] for h in (1, 2)}
    filas = {h: struct.unpack_from(">2I", acm[h], 0x10) for h in (1, 2)}
    for k, yo in enumerate(yos):
        if not k or altura.H[yo] == altura.H[yos[0]] or bancos[k] == bancos[0]:
            continue
        combates = capsulas.csk_child(bancos[k])
        if not combates:
            continue
        _, o, size = combates
        out, vistos = bytearray(bancos[k]), set()
        csk = bancos[k][o:o + size]
        for codigo in range(struct.unpack_from(">I", csk, 0x10)[0]):
            p = capsulas.csk_block_at(csk, codigo)
            if not p or p in vistos:
                continue
            vistos.add(p)
            clip, pool, guardia = *struct.unpack_from(">2H", csk, p), struct.unpack_from(">i", csk, p + 0x20)[0]
            for h, i, donde, forma in ((1, clip if pool == 3 else -1, p, ">H"), (2, guardia, p + 0x20, ">i")):
                n, t = filas[h]
                if 0 <= i < n and struct.unpack_from(">I", acm[h], t + 16 * i + 12)[0]:
                    fila = nuevas[h].setdefault((i, yo), n + len(nuevas[h]))
                    if forma == ">H" and fila >= 0xffff:
                        raise ValueError("Demasiadas animaciones para el índice de la técnica")
                    struct.pack_into(forma, out, o + donde, fila)
        res[k] = bytes(out)
    if nuevas[1] or nuevas[2]:
        res[0] = capsulas.amb_rebuild(res[0], {h: _acm_copias(acm[h], list(nuevas[h])) for h in (1, 2) if nuevas[h]})
    return res


def reposo_sdbh_us(banco, c, us):
    """En reposo un giro con una sola clave pierde la rama animada entre extremos."""
    clave, donante = c.get("origen_clave"), c.get("donante")
    if (c.get("origen_fuente") != "sdbh" or not isinstance(clave, str) or type(donante) is not int
            or os.path.basename(os.path.normpath(us)).lower() != "us"):
        return banco
    par = _REPOSO_SDBH_US.get((clave, donante))
    if not par:
        return banco
    # El empaquetador añade los ceros al final. No aceptar truncados ni otros bancos.
    tam = (len(banco) + 4095) & ~4095
    if hashlib.sha256(banco.ljust(tam, b"\0")).hexdigest() != par[0]:
        return banco
    hijos = capsulas.amb_children(banco)
    if len(banco) not in (sum(hijos[-1][:2]), tam):
        return banco
    inicio, longitud = hijos[0][:2]
    csk = banco[inicio:inicio + longitud]
    indice, grupo = struct.unpack_from(">HH", csk, capsulas.csk_block_at(csk, 0))
    inicio, longitud = hijos[1][:2]
    acm = bytearray(banco[inicio:inicio + longitud])
    _, tabla, huesos, nombres = struct.unpack_from(">4I", acm, 16)
    desc = tabla + 16 * indice
    flags, _, cuadros, pistas = struct.unpack_from(">4I", acm, desc)
    if grupo != 3 or flags != 9 or not 2 <= cuadros <= 65536:
        return banco
    # Tabla privada del código 0 para los giros de una sola clave.
    nueva = acm[pistas:pistas + 8 * huesos]
    for j in range(huesos):
        giro = struct.unpack_from(">I", nueva, 8 * j)[0]
        if giro and struct.unpack_from(">I", acm, giro + 8)[0] == 1:
            struct.pack_into(">I", nueva, 8 * j, nombres + len(nueva))
            nueva += acm[giro:giro + 8] + struct.pack(">I", 2) + acm[giro + 12:giro + 20]
            nueva += struct.pack(">H", cuadros - 1) + acm[giro + 14:giro + 20]
    nueva += bytes(-len(nueva) % 32)
    struct.pack_into(">I", acm, desc + 12, nombres)
    struct.pack_into(">I", acm, 28, nombres + len(nueva))
    acm[nombres:nombres] = nueva
    ajustes = _APOYO_SDBH_US.get(clave)
    if ajustes:
        _apoyo_sdbh_us(acm, csk, donante, ajustes)
    salida = capsulas.amb_rebuild(banco, {1: acm}).ljust(tam, b"\0")
    if hashlib.sha256(salida).hexdigest() != par[1]:
        log("   %s: reposo sin modificar, resultado distinto del verificado" % clave)
        return banco
    if ajustes:
        log("   %s: apoyo corregido en reposo y guardia" % clave)
    log("   %s: reposo de combate con giros constantes en ambos extremos" % clave)
    return salida


def reposo(anm):
    """Animacion de reposo (codigo 0) de un moveset HD: lo unico que select_poses necesita de el. None si no la trae."""
    kids = capsulas.amb_children(anm)
    bsk = anm[kids[0][0]:kids[0][0] + kids[0][1]]
    own = anm[kids[1][0]:kids[1][0] + kids[1][1]]
    a0 = struct.unpack_from(">I", bsk, struct.unpack(">II", bsk[0x10:0x18])[1])[0]
    anim, pool = struct.unpack_from(">HH", bsk, a0)
    if not a0 or pool != 3:
        return None
    pose = acm_read(own)[1][anim]
    return None if pose[3] is None else pose


def select_poses(cmn, poses):
    """Poses del select de los IDs nuevos: el reposo (codigo 0) de su moveset se anade al
    banco comun (#ACM 3881) y el #CSK 3882 apunta el codigo = ID a un bloque como el de Goku.
    Sin pose propia el runtime usa la del donante. poses: [(ID, reposo(anm HD), donante)] -> (acm, csk)."""
    acm, csk = cmn.entry(SELECT_POSES[0]), bytearray(cmn.entry(SELECT_POSES[1]))
    n_acm = struct.unpack(">I", acm[0x10:0x14])[0]
    n, lst, n_hr, hr = struct.unpack(">4I", csk[0x10:0x20])
    tpl = csk[struct.unpack_from(">I", csk, lst)[0]:][:48]
    new, out = [], bytearray(csk[:hr])
    codigos = {}      # id logico (>= n) -> codigo de pose propio en el #CSK (el runtime lo sustituye por el id del proxy)
    libre = POSE_CODIGO_BASE
    for cid, pose, donante in poses:
        if pose is None:
            continue
        code = cid
        if cid >= n:
            # Id logico de la rueda paginada: los proxies cambian de dueno en cada pagina, asi que la pose no puede ir
            # en el codigo del proxy. Codigo propio (fuera de 0..63) que el hook de roster_ext pone en lugar del proxy.
            while libre < n and struct.unpack_from(">I", csk, lst + 4 * libre)[0]:
                libre += 1
            if libre >= n:
                continue
            code = libre
        flags, var, nf, bones = pose
        if cid >= n:
            codigos[cid] = code
            libre += 1
        # autor (campo `var`): el motor escala la cadera con H[quien]/H[autor] y la tabla acaba en 105. En la rueda paginada
        # `quien` es el donante si tiene pose (gancho sub_82136328) y si no el proxy (H 1, como 44); con el codigo 105+
        # se leia fuera de la tabla (Gogeta Xeno flotaba x1,7 y Gotenks Xeno se hundia x0,56).
        autor = code
        if cid >= n:
            autor = donante if 0 <= donante < 64 and struct.unpack_from(">I", csk, lst + 4 * donante)[0] else 44
        new.append((flags, autor, nf, bones))
        blk = bytearray(tpl)
        struct.pack_into(">H", blk, 0, n_acm + len(new) - 1)
        # sin tabla AP: el juego reubica cada tabla una vez por bloque que la usa, y una
        # compartida con la de Goku acababa apuntando a basura (cierre al entrar al select)
        struct.pack_into(">3I", blk, 0x24, 0, 0, 0)
        out += bytes((-len(out)) % 16)
        struct.pack_into(">I", out, lst + 4 * code, len(out))
        out += blk
    if not new:
        return None, None, {}
    out += bytes((-len(out)) % 16)
    struct.pack_into(">I", out, 0x1C, len(out))
    return acm_append(acm, new), bytes(out + csk[hr:]), codigos


_COMMON_FX = None


def common_fx(cmn, min_chars=10):
    """Efectos de banco (AP7 clase 4) que usan >= min_chars personajes nativos: los comunes,
    cargados siempre (0, 4, 5, 16, 300...). Los demas van por grupos (352 Cell/Cooler/Freeza)."""
    global _COMMON_FX
    if _COMMON_FX is None:
        who = {}
        for d in IDS.values():
            for f in d.get("anm", []):
                if not 0 <= f < len(cmn.index):
                    continue
                b = cmn.entry(f)
                cc = capsulas.csk_child(b)
                if cc:
                    for v in capsulas.csk_fx_values(b[cc[1]:cc[1] + cc[2]]):
                        who.setdefault(v, set()).add(d["id"])
        _COMMON_FX = {v for v, ids in who.items() if len(ids) >= min_chars}
    return _COMMON_FX


# ---------------------------------------------------------------- altura
def forms_height_fixed(raws, per, anm, cmn, dn, name):
    """Moveset propio hecho para el modelo de la forma 1 y una forma mucho mas grande o
    pequena (Goku GT nino -> SSJ4 adulto se hundia en el suelo): su cadera en bind sube o
    baja para que el tobillo en reposo quede como el de un cuerpo de su talla (el del donante
    si tiene sus piernas; si no, el de la forma 1 a escala). Modelos PS2. -> raws."""
    import altura  # noqa: PLC0415
    idle = altura.any_tracks(anm)
    if not idle:
        return raws
    sk0 = [altura.skeleton(raws[c0]) for c0 in range(0, len(raws), per)]
    dsk = altura.skeleton(cmn.entry(dn["models"][0])) if dn.get("models") else None
    d_leg = altura.leg(dsk) if dsk else None
    d_ank = altura.ankle(dsk, altura.any_tracks(cmn.entry(dn["anm"][0]))) if d_leg else None
    out = list(raws)
    for i, raw in enumerate(raws):
        if i % per == 0:
            continue
        base = sk0[i // per]
        sk = altura.skeleton(raw)
        l0, l1 = altura.leg(base), altura.leg(sk)
        if not (l0 and l1) or abs(l1 / l0 - 1) < 0.1:
            continue
        now = altura.ankle(sk, idle)
        target = d_ank if d_leg and abs(l1 / d_leg - 1) < 0.03 else altura.ankle(base, idle) * l1 / l0
        dy = target - now
        fixed = altura.lift_waist(raw, dy) if abs(dy) > 0.15 else None
        if fixed:
            out[i] = fixed
            log("   %s: altura: modelo %d (pierna %.2f, la forma 1 %.2f) cadera %+.2f" % (name, i + 1, l1, l0, dy))
    return out


def pies_fixed(raws, per, c, d, cmn, dn, work, name):
    """Importados de B1/B2 (eANI4): nulos NLF/NRF como los del donante y cadera subida para que el nulo en reposo quede
    donde lo deja un nativo; sin eso el IK de pies de B3 dobla las piernas en combate (awo_tools/pies.py, medido).
    Apagado con `pies = false` en el personaje.toml o DBZ3_SIN_PIES=1. Modelos PS2. -> raws."""
    if not c.get("pies", True) or os.environ.get("DBZ3_SIN_PIES") or c.get("origen_fuente") not in ("b1", "b2"):
        return raws
    import pies  # noqa: PLC0415
    glob = pies.global_idle(cmn.entry(pies.GLOBAL_AMM))
    dper = max(1, dn.get("models_per_costume", 1))
    moves = c.get("moveset", [])
    out = list(raws)
    for i, raw in enumerate(raws):
        f = i % per
        dmodel = cmn.entry(dn["models"][min(f, dper - 1, len(dn["models"]) - 1)])
        tr = d_tr = None
        if moves:
            tr = pies.reposo(load_bin(os.path.join(d, moves[min(f, len(moves) - 1)]), work), glob)
        danm = dn["anm"][f] if f < len(dn["anm"]) and 0 < dn["anm"][f] < 0xFFFFFFFF else dn["anm"][0]
        if 0 < danm < 0xFFFFFFFF:
            d_tr = pies.reposo(cmn.entry(danm), glob)
        out[i], info = pies.corregir(raw, dmodel, tr, d_tr, lift=bool(moves))
        if info:
            log("   %s: pies: modelo %d: %s" % (name, i + 1, info))
    return out


IW_APOYO_VERIFICADO = {"c:pan", "c:janemba", "c:super baby vegeta 2"}


def iw_apoyo_verificado(c):
    return c.get("origen_fuente") == "iw" and c.get("origen_clave") in IW_APOYO_VERIFICADO


def anm_pies_fixed(anm_bins, c, cmn, dn, name, model):
    """Adapta los modos de apoyo de SB (eANI4) e IW (I76) al motor de B3."""
    es_iw = iw_apoyo_verificado(c)
    if (not c.get("pies", True) or os.environ.get("DBZ3_SIN_PIES")
            or (not es_iw and c.get("origen_fuente") not in ("sb1", "sb2"))):
        return anm_bins
    import pies  # noqa: PLC0415
    danm = dn["anm"][0] if dn.get("anm") else 0
    if not 0 < danm < 0xFFFFFFFF:
        return anm_bins
    d_anm = cmn.entry(danm)
    out = []
    for b in anm_bins:
        if es_iw:
            fixed = pies.var_reposo_iw(b, d_anm)
            b, cods = fixed, [0] if fixed != b else []
            if model and c.get("altura", True) and c.get("origen_clave") == "c:super baby vegeta 2":
                b, dy = pies.suelo_reposo_iw(b, model, d_anm, cmn.entry(dn["models"][0]))
                if dy:
                    log("   %s: pies: WAIST del reposo %+.3f (punta de pie al suelo B3)" % (name, dy))
        else:
            b, cods = pies.var_como_donante(b, d_anm)
        if cods:
            log("   %s: pies: var de los codigos %s como el donante" % (name, ", ".join(hex(x) for x in cods)))
        out.append(b)
    return out


def donor_b2_moveset(cmn, dn, raws, out_dir, next_fid, work, name, orig_donor=None):
    """Mod de Budokai 2 sin moveset propio: el ANM de B3 del donante es de otro esqueleto y el
    reset del luchador cae leyendo el asset (read 0x20; Fat/Ghost Gotenks). Se porta el moveset
    de B2 del donante (b1port) contra el modelo del mod, como hace importar: el ANM sale con
    los huesos del modelo. -> (anm_fid, anm_hd, cam_hd, next_fid) o None."""
    import afs_pair  # noqa: PLC0415
    import altura  # noqa: PLC0415
    import b1port  # noqa: PLC0415
    import importar  # noqa: PLC0415
    import ps2hd  # noqa: PLC0415
    src = IDS.get(int(orig_donor)) if orig_donor is not None else dn
    if not src or not src.get("models") or not src.get("anm") or src["anm"][0] >= 0xFFFFFFFF or not src.get("cam"):
        return None
    iso = importar.source_path("b2")
    if not iso:
        return None
    labels = [n for n, _q, _p, _par in altura.skeleton(cmn.entry(src["models"][0]))]
    pre = labels[0].lstrip("X").split("_")[0] if labels else ""
    b1 = b1port.B2(iso)
    rec = (b1.movesets().get(pre) or [None])[0]
    if rec is None:
        log("   %s: aviso: %s no tiene moveset en Budokai 2 (sigue el ANM del donante)" % (name, pre))
        return None
    rep, ult = [], {}
    anm, cam = b1port.port(b1, rec, afs_pair.ps2(src["anm"][0]), afs_pair.ps2(src["cam"]), rep,
                           raws, [0x64], b1port.donor_model(src["anm"][0]), ult_out=ult)
    anm_hd, cam_hd = bytes(ps2hd.convert_block(anm)), bytes(ps2hd.convert_block(cam))
    write_entry(out_dir, "data_cmn.afs", next_fid, anm_hd, work)
    afid, next_fid = next_fid, next_fid + 1
    log("   %s: moveset de Budokai 2 del donante %s (el ANM de B3 con este modelo cierra el juego)"
        % (name, src["name"]))
    return afid, anm_hd, cam_hd, next_fid


def cac18_giros(texto, pecho=0):
    import re
    giros = {("CHEST", 1): pecho} if type(pecho) is int and 0 < abs(pecho) <= 45 else {}
    if isinstance(texto, str) and len(texto) <= 4096:
        for token in texto.split("|"):
            m = re.fullmatch(r"([A-Z0-9_]{1,31}),([012]),(-?[0-9]{1,2})", token)
            if m and abs(int(m[3])) <= 45:
                giros[m[1], int(m[2])] = int(m[3])
    return {k: v for k, v in giros.items() if v}


def cac18_idle(anm):
    """Resuelve el código 0 del propio donante, no un índice de otro personaje."""
    import biblioteca_anim as ba
    csk, _ = ba.sc.csk_of(anm)
    acm, _ = ba.sc.anim_pool(anm)
    subs = ba._subbloques(csk, 0) if csk else []
    if not subs or not acm:
        raise ValueError("espera sin banco de animacion")
    anim, pool = struct.unpack_from(">HH", csk, subs[0])
    if pool != 3 or anim >= struct.unpack_from(">I", acm, 0x10)[0]:
        raise ValueError("espera fuera del banco propio")
    return acm, anim


def cac18_postura(anm, giros):
    """Devuelve el ANM privado y las pistas editables; no toca los clips de ataque."""
    import biblioteca_anim as ba
    acm, anim = cac18_idle(anm)
    _, clips = acm_read(acm)
    flags, var, cuadros, huesos = clips[anim]
    if flags & 0x10 or not huesos:
        raise ValueError("espera con escalas o sin pistas")
    editables = {nombre for nombre, (giro, _) in huesos.items() if giro and len(giro) > 12}
    nuevos = dict(huesos)
    for (nombre, eje), grados in giros.items():
        if nombre not in editables:
            continue
        giro, pos = nuevos[nombre]
        nuevo = bytearray(giro)
        delta = round(grados * (65536 / 360))
        for offset in range(14 + eje * 2, len(giro), 8):
            valor, = struct.unpack_from(">H", giro, offset)
            struct.pack_into(">H", nuevo, offset, (valor + delta) & 0xffff)
        nuevos[nombre] = (bytes(nuevo), pos)
    clip = flags, var, cuadros, nuevos
    # Sonda de campaña: ambos consumidores (ANI1 de previa y ANM de combate)
    # reciben la misma espera nativa muestreada, sin depender del reloj de captura.
    fijo = os.environ.get("DBZ3_TEST_CAC18_CUADRO")
    if fijo is not None and nuevos != huesos:
        cuadro = int(fijo)
        if not 0 <= cuadro < cuadros:
            raise ValueError(f"CAC18 cuadro fijo {cuadro} fuera de 0..{cuadros - 1}")
        clip = ba.cambiar_duracion(ba.recortar(clip, cuadro, cuadro), cuadros)
        log(f"CAC18 cuadro fijo {cuadro} del codigo 0 ({cuadros} muestras)")
    return (ba.anm_con_clip(anm, 0, clip)[0] if nuevos != huesos else anm), editables


def donor_moveset_fixed(cmn, dn, model_hd, out_dir, next_fid, work, name, giros=None, apoyo_general=None):
    """Movesets del donante (uno por forma) con la cadera escalada al largo de pierna del
    modelo nuevo (awo_tools/altura.py) -> (fids por forma, next_fid, primero); ([], .., None)
    si ya cuadra (diferencia < 3 % / 0.15)."""
    import altura  # noqa: PLC0415
    fids = [f for f in dn["anm"] if 0 < f < 0xFFFFFFFF]
    if not fids or not dn.get("models"):
        return [], next_fid, None
    base = cmn.entry(fids[0])
    s, dy = altura.correccion(altura.skeleton(model_hd), altura.skeleton(cmn.entry(dn["models"][0])),
                              altura.any_tracks(base))
    ajustar = abs(s - 1.0) >= 0.03 or abs(dy) >= 0.15
    cambios = {}
    if giros:
        for f in dict.fromkeys(fids):
            original = base if f == fids[0] else cmn.entry(f)
            try:
                espera, _ = cac18_postura(original, giros)
            except (ValueError, StopIteration, KeyError, struct.error) as e:
                log("   %s: CAC18 espera original (banco %d: %s)" % (name, f, e))
                continue
            if espera != original:
                cambios[f] = espera
                log("   %s: CAC18 espera (banco %d): %s" % (name, f, giros))
    if apoyo_general:
        try:
            generales, directas = apoyo_donante(cmn, dn, s, dy, ajustar, cambios, apoyo_general)
        except (ValueError, KeyError, IndexError, OSError, ImportError, struct.error) as error:
            log("   %s: apoyo CaC conservado (%s)" % (name, error))
        else:
            if directas:
                escritos, salida = {}, []
                for f, fid in enumerate(dn["anm"]):
                    nuevo = generales[f] if f < len(generales) else None
                    if nuevo is None:
                        if not 0 < fid < 0xFFFFFFFF or (not ajustar and fid not in cambios):
                            salida.append(fid)
                            continue
                        nuevo = cambios[fid] if fid in cambios else cmn.entry(fid)
                        if ajustar:
                            nuevo = altura.scale_hips(nuevo, s, dy)
                    if nuevo not in escritos:
                        write_entry(out_dir, "data_cmn.afs", next_fid, nuevo, work)
                        escritos[nuevo] = next_fid
                        next_fid += 1
                    salida.append(escritos[nuevo])
                log("   %s: apoyo CaC medido en %d órdenes" % (name, len(directas)))
                return salida, next_fid, generales[0]
    if not ajustar and not cambios:
        log("   %s: altura: el moveset del donante ya cuadra (x%.3f %+.2f)" % (name, s, dy))
        return [], next_fid, None
    new, first = {}, None
    for f in fids:
        if f not in new:
            if not ajustar and f not in cambios:
                new[f] = f
                continue
            fixed = cambios[f] if f in cambios else (base if f == fids[0] else cmn.entry(f))
            if ajustar:
                fixed = altura.scale_hips(fixed, s, dy)
            if f == fids[0]:
                first = fixed
            write_entry(out_dir, "data_cmn.afs", next_fid, fixed, work)
            new[f] = next_fid
            next_fid += 1
    if ajustar:
        log("   %s: altura: cadera de las animaciones del donante x%.3f %+.2f" % (name, s, dy))
    return [new.get(f, 0xFFFFFFFF) for f in dn["anm"]], next_fid, first


def apoyo_donante(cmn, dn, s, dy, ajustar, cambios, ficha_cuerpos):
    import altura  # noqa: PLC0415
    import apoyo_cac26  # noqa: PLC0415

    ficha, modelos = ficha_cuerpos
    fids = dn["anm"][:len(modelos)]
    if len(fids) != len(modelos) or any(not 0 < fid < 0xFFFFFFFF for fid in fids):
        raise ValueError("alguna forma comparte banco con un origen implícito")
    fuentes = [cmn.entry(fid) for fid in fids]
    bancos = [cambios.get(fid, raw) for fid, raw in zip(fids, fuentes)]
    if ajustar:
        bancos = [altura.scale_hips(raw, s, dy) for raw in bancos]
    referencias = []
    for f in range(len(modelos)):
        id_ref, modelo_ref = dn["form_models"][f]
        referencias.append(cmn.entry(IDS[id_ref]["models"][modelo_ref]))
    tallas = [talla_motor(ficha, f) for f in range(len(modelos))]
    nuevo, medidas, omitidas = apoyo_cac26.aplicar(
        sys.modules[__name__], cmn.entry(165), bancos, fuentes, modelos, referencias, tallas)
    if omitidas:
        log("   %s: %d órdenes sin apoyo CaC verificable" % (ficha.get("nombre", "?"), len(omitidas)))
    return nuevo, medidas


def donor_cam_scaled(cmn, dn, model_hd, out_dir, next_fid, work, name, cam_base=None):
    """solo_modelos (#36): la camara #ACC del donante esta encuadrada para sus piernas; con el modelo nuevo
    (moveset del donante) la definitiva -Big Bang de Vegeta- pierde al luchador. Se escala igual que la
    cadera: x/z * s e y * s + dy en las pistas ojo/objetivo, sin tocar roll, fov ni los cuadros.
    -> (fid, next_fid) o (None, next_fid) si no hace falta / falla."""
    if not dn.get("cam") or not dn.get("models") or not dn.get("anm") or dn["anm"][0] >= 0xFFFFFFFF:
        return None, next_fid
    try:
        import altura  # noqa: PLC0415
        s, dy = altura.correccion(altura.skeleton(model_hd), altura.skeleton(cmn.entry(dn["models"][0])),
                                  altura.any_tracks(cmn.entry(dn["anm"][0])))
        if abs(s - 1.0) < 0.03 and abs(dy) < 0.15:
            return None, next_fid
        sys.path.insert(0, os.path.join(HERE, "studio"))
        import studio_core  # noqa: PLC0415
        cam = studio_core.CamBin(cmn.entry(dn["cam"]) if cam_base is None else cam_base)
        n = 0
        for clip in cam.clips:
            for t in studio_core.VEC:
                for k in clip.keys.get(t, []):
                    if len(k) >= 4:
                        k[1] = k[1] * s
                        k[2] = k[2] * s + dy
                        k[3] = k[3] * s
            n += 1
        write_entry(out_dir, "data_cmn.afs", next_fid, cam.build(), work)
        log("   %s: camara del donante escalada x%.3f %+.2f (%d clips; #36)" % (name, s, dy, n))
        return next_fid, next_fid + 1
    except Exception as e:  # noqa: BLE001
        log("   %s: aviso: camara del donante sin escalar (%s)" % (name, e))
        return None, next_fid


# ---------------------------------------------------------------- modelos
def _amo_hd(b):
    """#AMB PS2 -> #AMB HD (ps2hd), recordado por contenido (la conversion es lo lento
    de un port: un bin que no cambia no se vuelve a convertir)."""
    import ps2hd  # noqa: PLC0415
    tag = _file_tag(ps2hd.__file__) + _file_tag(os.path.join(ROOT, "awo_tools", "amo2awo.py"))
    return _cached("hd", _content_key(tag, b), lambda: bytes(ps2hd.convert_block(b)), cap_mb=512)


def to_hd(b, work):
    """Bin del modelo -> #AMB HD descomprimido (acepta LZX, #AMB HD o #AMB PS2)."""
    b = unlzx(b, work)
    if b[:4] != b"#AMB":
        raise ValueError("no es un #AMB (%r)" % b[:4])
    if struct.unpack("<I", b[0xC:0x10])[0] == 3:      # PS2 (little-endian, version 3)
        return _amo_hd(b)
    if struct.unpack(">I", b[0xC:0x10])[0] == 2:      # HD
        return bytes(b)
    raise ValueError("version de #AMB desconocida")


def bsp_cst_records(bsp):
    """Offsets de los registros #CST (0xF0 B) de un BSP HD."""
    out = []

    def walk(o):
        mg = bsp[o:o + 4]
        if mg == b"#AMB":
            n, tbl = struct.unpack_from(">II", bsp, o + 0x10)
            for k in range(n):
                off, size = struct.unpack_from(">II", bsp, o + tbl + 16 * k)
                if size:
                    walk(o + off)
        elif mg == b"#CST":
            n = struct.unpack_from(">I", bsp, o + 8)[0]
            out.extend(o + 16 + 0xF0 * r for r in range(n))
    try:
        walk(0)
    except struct.error:
        return []
    return out


CST_BANK_FIELDS = (32, 48, 88, 172, 174)   # tipo (+32) y bancos de los efectos de un #CST; 6 = el de aura de SSJ


def bsp_bank6_fix(bsp, donor_bsp):
    """Ports de IW: registros #CST con efectos del banco 6 (lo usan los nativos de aura Super Saiyan: Goku,
    Vegeta, Gohan...; Yamcha de IW lo pide en sus rafagas 360/361) cuando el donante no lo usa: el juego pedia
    el efecto 12 que no existe y se cerraba al lanzar la tecnica (Yamcha amarillo con capsulas, 2026-10-15).
    Esos registros toman todo (salvo nombre y codigo, bytes 0..20) del primer registro del BSP sin banco 6: con
    solo los efectos el tipo (+32 = 6) seguia pidiendo el banco y el juego se cerraba igual. -> (bsp, n)."""
    def usa6(b, r):
        return any(struct.unpack_from(">h", b, r + o)[0] == 6 for o in CST_BANK_FIELDS)
    if not bsp or any(usa6(donor_bsp, r) for r in bsp_cst_records(donor_bsp)):
        return bsp, 0
    recs = bsp_cst_records(bsp)
    base = next((r for r in recs if not usa6(bsp, r)), None)
    if base is None:
        return bsp, 0
    out, n = bytearray(bsp), 0
    for r in recs:
        if usa6(bsp, r):
            out[r + 20:r + 0xF0] = bsp[base + 20:base + 0xF0]
            n += 1
    return bytes(out), n


def cam_pad_clips(cam, donor_cam):
    """La presentacion del combate (modo 1 del Duelo) pide clips de camara por indice del donante: Vegeta saga
    Saiyan de IW tiene 30 clips y la entrada pedia el 30 (Vegeta tiene 35) -> clip nulo y cierre del juego al
    acabar el vuelo por el escenario (2026-10-15). Los clips que faltan se copian del donante. -> (cam, n)."""
    try:
        sys.path.insert(0, os.path.join(HERE, "studio"))
        import studio_core  # noqa: PLC0415
        mine, theirs = studio_core.CamBin(cam), studio_core.CamBin(donor_cam)
    except Exception:  # noqa: BLE001
        return cam, 0
    n = len(theirs.clips) - len(mine.clips)
    if n <= 0 or mine.e != theirs.e:
        return cam, 0
    mine.clips += theirs.clips[len(mine.clips):]
    return mine.build(), n


IW_CINE = range(0x480, 0x500)
# ports de IW cuyo BSP de tecnicas no prepara los efectos de la definitiva del donante (guion del donante): Baby
# (definitiva de Vegeta: la orden de efecto 13/banco 1 encontraba su objeto sin preparar, +148 = 0, y el juego se
# cerraba en lr 0x820CFF1C; con el BSP de Vegeta la definitiva va entera, R9 2026-10-16)
# 30/10: la causa era el recurso de la raiz que pide el guion (iw_recursos_guion lo copia); Baby ya no necesita la lista
IW_TECNICAS_DONANTE = set()


# Ordenes de IW que B3 no tiene (su fila de la tabla 0x82332670 es mas corta y el interprete no lo mira: caerian en otro
# manejador). Decompilado de IW -> lo que hace falta en B3: valor de retorno fijo (r0) o nada.
# 0x86 nivel por capsulas equipadas y 0x88 nivel de la capsula actual (1 sin capsula; solo escala el dano); 0x35 nivel
# de carga (2 = multiplicador 1.0); 0x37 lee mgr+0x8BEC (0 fuera de sus minijuegos); 0x84 suelo y 0x99 tabla de pareja
# (float en f0 = 0); 0x9A valor con +20 % si la capsula esta activa (devuelve su 3er argumento, [r11+8]); el resto no
# devuelve nada (0x36 mgr+0x8BE8, 0x39 X+0x2094, 0x3A X+0x1AD8.., 0x3B X+0x2068, 0x0E brillo, 0x87 ranuras, 0x1E0).
IW_ORDEN_B3 = {0x86: 1, 0x88: 1, 0x35: 2, 0x37: 0, 0x84: "f", 0x99: "f", 0x9A: "arg",
               0x0E: None, 0x36: None, 0x39: None, 0x3A: None, 0x3B: None, 0x87: None, 0x1E0: None}
_SPX_ORDEN = re.compile(rb"\x01(?:\x10(.)|\x20(..))\x02\x80\x02", re.S)


def iw_spx_traducir(spx):
    """#SPX de IW -> el mismo con cada llamada a una orden de IW_ORDEN_B3 cambiada por instrucciones de la VM del mismo
    largo (los saltos son absolutos): `mov r2, r2` (01 02 02) y `clr r2` (02 02) rellenan. -> (bytes, {orden: n})."""
    out, n = bytearray(spx), {}
    base = struct.unpack_from("<I", spx, 0x14)[0]
    for m in _SPX_ORDEN.finditer(spx, base):
        orden = m.group(1)[0] if m.group(1) is not None else struct.unpack("<H", m.group(2))[0]
        if orden not in IW_ORDEN_B3:
            continue
        v, largo = IW_ORDEN_B3[orden], m.end() - m.start()
        ins = (b"\x04\x00" if v == "f" else            # fclr f0
               b"\x01\x5B\x08\x00" if v == "arg" else  # mov [r11+8], r0
               b"" if v is None else bytes((1, 0x10, v, 0)))   # mov #v, r0
        pad = {0: b"", 2: b"\x02\x02", 3: b"\x01\x02\x02", 4: b"\x02\x02\x02\x02", 5: b"\x01\x02\x02\x02\x02",
               6: b"\x01\x02\x02\x01\x02\x02", 7: b"\x01\x02\x02\x02\x02\x02\x02"}[largo - len(ins)]
        out[m.start():m.end()] = ins + pad
        n[orden] = n.get(orden, 0) + 1
    return bytes(out), n


def iw_guion_propio(cam, definitivas):
    """Ports de IW: su guion, sus camaras y sus animaciones de victima (issue #58: con el guion del donante la definitiva
    de Gogeta pedia 0x4A0-0x4B6 de Goku sobre los codigos de IW, que ahi son otra cosa: su definitiva empieza en 0x492 y
    la 2a en 0x4B0). Traduce las ordenes y pone en la llamada de las ranuras de definitiva (cap, primer codigo, x) la
    capsula de B3 en vez de la de IW. -> (cam, notas)."""
    kids = capsulas.amb_children(cam)
    k = next((i for i, e in enumerate(kids) if e[1] and cam[e[0]:e[0] + 4] == b"#SPX"), None)
    if k is None:
        return cam, []
    spx, n = iw_spx_traducir(cam[kids[k][0]:kids[k][0] + kids[k][1]])
    spx = bytearray(spx)
    base, ns = struct.unpack_from("<II", spx, 0x14)
    usadas = 0
    for t in struct.unpack_from("<%dI" % ns, spx, 0x20):
        # sub(capsula, codigo 0x480-0x4FF, x): 08 20 <capsula>, 08 20 <codigo>, ...
        o = base + t if t != 0xFFFFFFFF else None
        if (o is not None and definitivas and spx[o:o + 2] == b"\x08\x20" and spx[o + 4:o + 6] == b"\x08\x20"
                and 0x480 <= struct.unpack_from("<H", spx, o + 6)[0] < 0x500):
            struct.pack_into("<H", spx, o + 2, definitivas[min(usadas, len(definitivas) - 1)])
            usadas += 1
    notas = ["guion de IW: %s" % (", ".join("orden %#x x%d" % x for x in sorted(n.items())) or "sin ordenes que traducir")]
    return capsulas.amb_rebuild(cam, {k: bytes(spx)}), notas


def iw_baby_voz_definitiva(cam, cid):
    """En el SPX medido de Revenge Death Ball, enlaza las dos frases al ID HD del port."""
    if not 1 <= cid <= 122:
        raise ValueError("ID HD de Baby fuera del rango de voces")
    # Ambas llamadas tienen tres argumentos (actor/ID, situación, retardo) y saltan
    # a la misma rutina de voz (builtin 0xC5). Con actor 0 el guest lee X+2972
    # (identidad del moveset, Vegeta); -45 es el ID explícito de Baby en IW.
    # Un ID negativo de HD selecciona su banco sin cambiar la identidad del moveset.
    fin_llamada = bytes.fromhex("01 30 5e 15 00 00 02 73 02 12 10 0c 0b")
    firmas = (bytes.fromhex("08 10 00 08 10 2d 08 10 3e") + fin_llamada,
              bytes.fromhex("08 10 d3 08 10 2e 08 20 d8 02") + fin_llamada)
    for k, (off, size, _, _) in enumerate(capsulas.amb_children(cam)):
        if cam[off:off + 4] != b"#SPX" or size < 0x20:
            continue
        spx = bytearray(cam[off:off + size])
        base = struct.unpack_from("<I", spx, 0x14)[0]
        rutina = bytes.fromhex("01 20 c5 00 02 80 02 12 10 0c 0b")
        builtin = base + 0x155e + 43
        if spx[builtin:builtin + len(rutina)] != rutina:
            break
        if all(spx.count(firma, base) == 1 for firma in firmas):
            for firma in firmas:
                struct.pack_into("<b", spx, spx.index(firma, base) + 2, -cid)
            return capsulas.amb_rebuild(cam, {k: bytes(spx)})
        break
    raise ValueError("no se reconocen las dos llamadas de voz del SPX de Baby")


def iw_guion_donante(cam, anm_bins, dcam, danm):
    """Ports de IW: guiones (#SPX) y camaras (#ACC, #ACL) del donante, como en los ports de B1 (R9, 2026-10-16).
    El #SPX de IW usa ordenes que B3 no tiene (filas de su tabla mas largas: 0x35-0x37, 0x86-0x88, 0x99-0x9A...):
    la definitiva de Goku GT cerraba el juego o se quedaba colgada. Con el guion del donante, su definitiva
    (ranura 0: sub(capsula, 0x4A0, ...)) y el agarre (20) piden los codigos 0x480-0x4FF del moveset: los que el de
    IW tiene se quedan con su animacion de IW (Goku GT: los mismos codigos y duraciones que Goku); los que faltan se
    injertan del donante con su animacion. Los golpes con guion de una ranura que el donante no tiene (IW 1 y 50)
    pasan a la 0 (la definitiva). Las animaciones de la victima (2o y 3er #ACM) son las del donante, como sus
    guiones. -> (cam, anm_bins, notas)."""
    def kid(b, tag):
        return next((k for k, e in enumerate(capsulas.amb_children(b)) if e[1] and b[e[0]:e[0] + 4] == tag), None)

    def data(b, k):
        e = capsulas.amb_children(b)[k]
        return b[e[0]:e[0] + e[1]]
    rep = []
    swap = {}
    for tag in (b"#ACC", b"#ACL", b"#SPX"):
        k, dk = kid(cam, tag), kid(dcam, tag)
        if k is not None and dk is not None:
            swap[k] = data(dcam, dk)
    cam = capsulas.amb_rebuild(cam, swap)
    spx = swap.get(kid(cam, b"#SPX"))
    ns = struct.unpack_from("<I", spx, 0x18)[0]
    slots = {i for i, x in enumerate(struct.unpack_from("<%dI" % ns, spx, 0x20)) if x != 0xFFFFFFFF}
    rep.append("guiones y camaras del donante (ranuras %s)" % sorted(slots))
    _, dso, dss = capsulas.csk_child(danm)
    dcsk = danm[dso:dso + dss]
    d_acm = [k for k, e in enumerate(capsulas.amb_children(danm)) if e[2] == 3]
    _, d_anims = acm_read(data(danm, d_acm[0]))
    out = []
    for anm in anm_bins:
        k, so, ss = capsulas.csk_child(anm)
        csk = bytearray(anm[so:so + ss])
        n, lst = struct.unpack_from(">II", csk, 0x10)
        nhr, ho = struct.unpack_from(">II", csk, 0x18)
        moved = set()
        for h in range(nhr):
            for ln in range(8):
                st, sl = struct.unpack_from(">HH", csk, ho + 128 * h + 16 * ln + 4)
                if st == 3 and sl not in slots:
                    struct.pack_into(">H", csk, ho + 128 * h + 16 * ln + 6, 0)
                    moved.add(sl)
        acm_k = [i for i, e in enumerate(capsulas.amb_children(anm)) if e[2] == 3]
        if not acm_k:            # forma que solo cambia golpes (#CSK sin #ACM): usa los de la forma 1
            out.append(capsulas.amb_rebuild(anm, {k: bytes(csk)}))
            continue
        acm = data(anm, acm_k[0])
        n_own = len(acm_read(acm)[1])
        new, grafted = [], []
        for code in IW_CINE:
            so_d = capsulas.csk_block_at(dcsk, code)
            if not so_d or capsulas.csk_block_at(csk, code):
                continue
            a, bank = struct.unpack_from(">HH", dcsk, so_d)
            csk = bytearray(capsulas.csk_graft(bytes(csk), code, dcsk, code))
            if bank == 3 and a < len(d_anims) and d_anims[a][3] is not None:
                struct.pack_into(">H", csk, capsulas.csk_block_at(csk, code), n_own + len(new))
                new.append(d_anims[a])
            grafted.append(code)
        repl = {k: bytes(csk)}
        if new:
            repl[acm_k[0]] = acm_append(acm, new)
        for i, j in zip(acm_k[1:], d_acm[1:]):          # victima (2o y 3er #ACM): los del donante
            repl[i] = data(danm, j)
        out.append(capsulas.amb_rebuild(anm, repl))
        if moved:
            rep.append("golpes con guion de las ranuras %s (que el donante no tiene) -> ranura 0" % sorted(moved))
        if grafted:
            rep.append("%d codigos de agarre/definitiva del donante injertados (%s..%s)" % (
                len(grafted), hex(grafted[0]), hex(grafted[-1])))
    return cam, out, rep


# Ordenes del #SPX de B3 que toman un recurso de la ranura de tecnicas del lado (empujan objeto, lado, banco, indice):
# 355 = instancia del modelo (#AWO) en el objeto de efecto (sub_821288E0 -> sub_820CF680, objeto +148), 356 = su
# textura (#AZT), 358 = su animacion (#ACM; sub_82128A38 -> sub_820CFEC8, que lee el +148). Banco 1 = hijo k de la
# raiz del BSP (k >= 2). Medido en los #SPX de Goku (355 1/5, 1/9; 358 1/10) y Vegeta (355 1/12; 358 1/13), 30/10.
SPX_RECURSO = re.compile(rb"\x08\x10([\x00-\x02])\x08\x10(.)\x01\x20([\x63\x64\x66])\x01\x02\x80\x02", re.S)


def iw_recursos_guion(cam, bsp, dbsp):
    """Ports de IW con el guion del donante (iw_guion_donante) y su BSP de tecnicas de IW: las ordenes 355/356/358 del
    guion piden los recursos del donante por su posicion en la raiz de SU BSP. En el de IW en esa posicion hay otra
    cosa (Gogeta/Vegito de IW sobre Goku: un #ACE donde Goku tiene el modelo del Dragon) -> sub_820CF680 devuelve 0, el
    objeto de efecto queda sin modelo (+148 = 0) y la orden 358 cerraba el juego (lr 0x820CFF1C, issues #57/#58; Baby
    en R9). Arreglo: los recursos que pide el guion se copian del BSP del donante al final de la raiz del de IW y el
    guion pasa a pedirlos ahi; los efectos propios de IW no cambian de indice. -> (cam, bsp, notas)."""
    kids = capsulas.amb_children(cam)
    k_spx = next((k for k, e in enumerate(kids) if e[1] and cam[e[0]:e[0] + 4] == b"#SPX"), None)
    if k_spx is None or not bsp or not dbsp:
        return cam, bsp, []
    spx = bytearray(cam[kids[k_spx][0]:kids[k_spx][0] + kids[k_spx][1]])
    top, dtop = capsulas.amb_children(bsp), capsulas.amb_children(dbsp)

    def child(b, e):
        return b[e[0]:e[0] + e[1]]
    nuevos, sitio, otros = [], {}, set()
    for m in SPX_RECURSO.finditer(bytes(spx)):
        banco, idx = m.group(1)[0], m.group(2)[0]
        if banco != 1:
            otros.add((banco, idx))
            continue
        if not 2 <= idx < len(dtop) or not dtop[idx][1]:
            continue
        if idx < len(top) and child(bsp, top[idx]) == child(dbsp, dtop[idx]):
            continue                                   # el mismo recurso en el mismo sitio
        if idx not in sitio:
            sitio[idx] = len(top) + len(nuevos)
            nuevos.append(dtop[idx])
        spx[m.start(2)] = sitio[idx]
    notas = []
    if otros:
        notas.append("aviso: el guion del donante pide recursos de los bancos 0/2 %s (sin copiar)" % sorted(otros))
    if not nuevos:
        return cam, bsp, notas
    if max(sitio.values()) > 0xFF:
        return cam, bsp, notas + ["aviso: recursos del guion del donante sin copiar (indice > 255)"]
    # #AMB con los hijos nuevos al final (cabecera: +0x10 n, +0x14 tabla, +0x18 inicio de los datos)
    n, tbl = struct.unpack_from(">II", bsp, 0x10)
    total = n + len(nuevos)
    start = (tbl + 16 * total + 0x1F) // 0x20 * 0x20
    out = bytearray(bsp[:tbl]) + bytes(start - tbl)
    struct.pack_into(">II", out, 0x10, total, tbl)
    struct.pack_into(">I", out, 0x18, start)
    ents = []
    for b, e in [(bsp, e) for e in top] + [(dbsp, e) for e in nuevos]:
        data = child(b, e) if e[1] else b""
        out += bytes((-len(out)) % 0x20)
        ents.append((len(out) if data else 0, len(data), e[2], e[3]))
        out += data
    out += bytes((-len(out)) % 0x20)
    for k, e in enumerate(ents):
        struct.pack_into(">4I", out, tbl + 16 * k, *e)
    out = bytes(out)
    cam = capsulas.amb_rebuild(cam, {k_spx: bytes(spx)})
    notas.append("definitiva: %d recursos del BSP del donante para su guion (raiz %s -> %s)" % (
        len(nuevos), sorted(sitio), [sitio[k] for k in sorted(sitio)]))
    return cam, out, notas


# Port -> de que otros ports salen sus formas si estan activos (por clave de importar.py; "" = la forma es suya).
FORMAS_PORT_AUTO = {"c:gogeta": ["", "c:gogeta ss4"]}

# Fusionados del juego (ficha_nativa): nombre, donante de la casilla (A de la fila nativa de sub_821007E8),
# modelos data_cmn por forma fusionada (uno por traje: char96[ID del modelo] +8, indice char372 +212+20f +4) y
# bocas (char96 +12). Leido del default.xex US (<trabajo>\kit_07b\us_img.bin, KIT-14). La primera forma
# es la de por defecto.
FICHAS_NATIVAS = {
    64: ("Gotenks", 6, {3: [305, 308], 4: [306, 309], 5: [307, 310]}, 311),
    68: ("Gogeta", 0, {3: [217, 219]}, 221),
    72: ("Vegito", 0, {2: [438, 440], 3: [439, 441]}, 442),
    76: ("Kibito-shin", 16, {2: [334, 335]}, 337),
}


def ficha_nativa(src):
    """personaje.toml con ficha_nativa: completa la casilla (donante, una forma, modelos "juego:N").
    None = personaje normal (nada cambia); False = clave no valida (el mod se omite)."""
    name, _, c = src
    if c.get("ficha_nativa") is None:
        return None
    try:
        ficha = int(c["ficha_nativa"])
        nombre, donante, formas, bocas = FICHAS_NATIVAS[ficha]
        forma = int(c.get("forma_inicial", next(iter(formas))))
        modelos = formas[forma]
    except (KeyError, ValueError, TypeError):
        log("!! %s: ficha_nativa/forma_inicial no validas (fichas %s): omitido" % (
            name, ", ".join("%d %s" % (k, v[0]) for k, v in FICHAS_NATIVAS.items())))
        return False
    c["ficha_nativa"], c["forma_inicial"], c["_bocas_nativas"] = ficha, forma, bocas
    c.setdefault("nombre", nombre)
    c.setdefault("donante", donante)
    c.update(formas=1, modelos_por_traje=1, modelos=["juego:%d" % m for m in modelos])
    return True


def formas_port_toml(mods):
    """Parejas de mas sin tocar el codigo: <mods>/formas_port.toml, [parejas] "c:clave" = ["", "c:otra"] (mismo formato
    que FORMAS_PORT_AUTO) y [ajustes] (fx_mezcla = true, apagado de serie). -> (parejas, ajustes); ({}, {}) sin fichero."""
    p = os.path.join(mods, "formas_port.toml")
    if not os.path.isfile(p):
        return {}, {}
    try:
        with open(p, "rb") as fh:
            t = tomllib.load(fh)
        par = {str(k): [str(x) for x in v] for k, v in t.get("parejas", {}).items() if isinstance(v, list)}
        return par, dict(t.get("ajustes", {}))
    except (OSError, ValueError) as e:
        log("   aviso: formas_port.toml no se lee (%s)" % e)
        return {}, {}


def fx_mezcla(base, otras):
    """Fila de la orden 0x19C (fx_tabla, 12 B = 3 entradas de 4; sub_821262E8 lee id*12 + 4*r4, bytes 0-2): es por ID, no
    por forma, asi que el guion prestado (formas_port) lee la del personaje. Cada entrada vacia (bytes 0-2 a cero) del
    personaje toma la del port de esa forma; las que ya usa el personaje no se tocan. -> fila nueva o None si no cambia."""
    fila = [int(x) & 0xFF for x in base] if len(base or []) == 12 else [0] * 12
    nueva = list(fila)
    for o in otras:
        if len(o or []) != 12:
            continue
        for e in range(3):
            if not any(nueva[4 * e:4 * e + 3]) and any(int(x) & 0xFF for x in o[4 * e:4 * e + 3]):
                nueva[4 * e:4 * e + 4] = [int(x) & 0xFF for x in o[4 * e:4 * e + 4]]
    return nueva if nueva != fila else None


def formas_port(name, c, montados, anm, extra, out_dir, next_fid, work):
    """formas_port = ["", "imp_iw_gogeta_ss4"] en personaje.toml: esa forma lleva el moveset, el guion y las tecnicas de
    otro port ya montado (src/tecnicas_ext.inl los intercambia al transformarse: no comparten indices ni el tope de
    recursos). Sus golpes se ligan a las capsulas propias (misma tecnica: tipo + clave IW o nombre) y recibe la entrada
    de transformarse y sus animaciones de este personaje. -> next_fid; toca anm y extra."""
    pedido = c.get("formas_port") or []
    if not pedido:
        return next_fid
    yo = montados[name]
    tec, gui = [-1] * len(pedido), [-1] * len(pedido)

    def clave(o):
        return (o["tipo"], o.get("iw") if o.get("iw") is not None else o["nombre"])
    for f, mod in enumerate(pedido):
        b = montados.get(mod) if mod else None
        if mod and (not b or b["anm"] is None or b["cam"] is None or not 0 < f < len(anm)):
            log("   %s: aviso: forma %d sin los ficheros de %s (no esta activo, o sin moveset propio)" % (name, f, mod))
        if not mod or not b or b["anm"] is None or b["cam"] is None or not 0 < f < len(anm):
            continue
        cam, banm = b["cam"], b["anm"]
        mias = {clave(o): o["id"] for o in yo["own"]}
        mapa = {o["id"]: mias[clave(o)] for o in b["own"] if clave(o) in mias}
        at = capsulas.ccm_child(cam)
        kids = capsulas.amb_children(cam)
        k_ccm = next(k for k, e in enumerate(kids) if e[0] == at[0] and e[1] == at[1])
        ccm = bytearray(cam[at[0]:at[0] + at[1]])
        n = capsulas.remap_caps(ccm, mapa)
        notas = ["%d golpes ligados a sus capsulas" % n]
        if yo["cam"] is not None and capsulas.has_transform(yo["cam"]):
            ya = capsulas.ccm_child(yo["cam"])
            ccm, rep = capsulas.add_b3_transform(bytes(ccm), yo["cam"][ya[0]:ya[0] + ya[1]])
            notas += rep
            cam = capsulas.amb_rebuild(cam, {k_ccm: bytes(ccm)})
            _, so, ss = capsulas.csk_child(yo["anm"])
            src = yo["anm"][so:so + ss]
            ck, do, ds = capsulas.csk_child(banm)
            csk = banm[do:do + ds]
            for code in capsulas.TRANSFORM_CODES:
                if capsulas.csk_block_at(src, code):
                    csk = capsulas.csk_graft(csk, code, src, code)
            banm = capsulas.amb_rebuild(banm, {ck: csk})
        else:
            cam = capsulas.amb_rebuild(cam, {k_ccm: bytes(ccm)})
        cam = spx_remap_caps(cam, mapa)
        write_entry(out_dir, "data_cmn.afs", next_fid, banm, work)
        anm[f] = next_fid
        write_entry(out_dir, "data_cmn.afs", next_fid + 1, cam, work)
        gui[f] = next_fid + 1
        next_fid += 2
        if b["bsp"] is not None:
            write_entry(out_dir, "data_cmn.afs", next_fid, b["bsp"], work)
            tec[f] = next_fid
            next_fid += 1
        log("   %s: forma %d con moveset, guion y tecnicas de %s (%d recursos; %s)" % (
            name, f, mod, bsp_resources(b["bsp"]) if b["bsp"] else 0, "; ".join(notas)))
    extra[:] = [("anm = %s" % toml_list(anm)) if ln.startswith("anm = ") else ln for ln in extra]
    if c.get("_fx_mezcla"):   # SLOTS_PJ-03, apagado de serie ([ajustes] fx_mezcla = true en formas_port.toml)
        fila = fx_mezcla(c.get("fx_tabla"), [montados[m].get("fx") for m in pedido if m and m in montados])
        if fila:
            extra[:] = [ln for ln in extra if not ln.startswith("fx_tabla = ")] + ["fx_tabla = %s" % toml_list(fila)]
            log("   %s: fx_tabla con las entradas de sus formas prestadas: %s" % (name, fila))
    if any(x >= 0 for x in tec):
        extra.append("tecnicas_forma = %s" % toml_list(tec))
    if any(x >= 0 for x in gui):
        extra.append("cam_forma = %s" % toml_list(gui))
    return next_fid


def spx_remap_caps(cam, mapa):
    """El guion comprueba la capsula de su definitiva: sub(capsula, codigo 0x480-0x4FF, x), como en iw_guion_propio. Con otra
    capsula en el arbol de golpes (formas_port) no coincidiria. No basta: Gogeta en forma SS4 sigue cortandose (0 de 10, 31/10), causa sin encontrar."""
    kids = capsulas.amb_children(cam)
    k = next((i for i, e in enumerate(kids) if e[1] and cam[e[0]:e[0] + 4] == b"#SPX"), None)
    if k is None:
        return cam
    spx = bytearray(cam[kids[k][0]:kids[k][0] + kids[k][1]])
    base, ns = struct.unpack_from("<II", spx, 0x14)
    for t in struct.unpack_from("<%dI" % ns, spx, 0x20):
        o = base + t if t != 0xFFFFFFFF else None
        if (o is not None and spx[o:o + 2] == b" " and spx[o + 4:o + 6] == b" "
                and 0x480 <= struct.unpack_from("<H", spx, o + 6)[0] < 0x500):
            cap = struct.unpack_from("<H", spx, o + 2)[0]
            if cap in mapa:
                struct.pack_into("<H", spx, o + 2, mapa[cap])
    return capsulas.amb_rebuild(cam, {k: bytes(spx)})


def bsp_resources(bsp):
    """Recursos que el juego apunta al procesar un BSP de tecnicas (sub_82126490): hijos de [0] y de [1] y hijos
    de la raiz desde el 2. La ranura tiene sitio para 64."""
    def kids(o):
        n, tbl = struct.unpack_from(">II", bsp, o + 0x10)
        return [struct.unpack_from(">I", bsp, o + tbl + 16 * k)[0] for k in range(n)]
    try:
        top = kids(0)
        sub = sum(len(kids(top[g])) for g in (0, 1) if bsp[top[g]:top[g] + 4] == b"#AMB")
        return sub + max(0, len(top) - 2)
    except (struct.error, IndexError):
        return 0


def bsp_efectos_gaps(bsp):
    """Huecos del BSP de tecnicas, offline: cada enlace #CST (rayos/bolas, 0xF0 B) y #CSE (efectos,
    0xD0 B) debe apuntar a un #ACE, y
    las texturas que piden sus particulas deben existir en el #AZT grande. Es la "textura que falta
    en el banco" del especial de Super 17 (dsPOR #57). -> (huecos, n_texturas, n_efectos).
    Cada ficha guarda primero los TIPOS y despues los INDICES: tipo 0 = hijo del #AMB de los #CSE,
    1 = primer nivel del BSP, 2 = hijo del #AMB de los #CST, 3 o mas = bancos comunes; indice 0 = sin
    enlace. links = (sitio del tipo, sitio del indice)."""
    from colores import _ace_nodes  # noqa: PLC0415
    from b3_formato import azt_entries, kids  # noqa: PLC0415
    top = kids(bsp, ">")
    ambs = [list(kids(top[0][0], ">")), list(kids(top[1][0], ">"))]
    gaps = []

    def tabla(tab, size, code_off, links, which):
        n, s0 = struct.unpack_from(">II", tab, 8)
        for k in range(n):
            o = s0 + k * size
            code = struct.unpack_from(">H", tab, o + code_off)[0]
            for lt, lk in links:
                src, idx = (struct.unpack_from(">H", tab, o + x)[0] for x in (lt, lk))
                tgt = {0: ambs[1], 1: top, 2: ambs[0]}.get(src)
                if tgt is not None and idx >= len(tgt):      # fuera de la tabla de recursos que carga el juego
                    gaps.append("%s %#x: enlace %#x -> %d (solo hay %d)"
                                % (which, code, lk, idx, len(tgt)))
    tabla(ambs[0][0][0], 0xF0, 0x12, ((0x30, 0x36), (0x58, 0x5E), (0x64, 0x6A), (0x72, 0x7A), (0x8E, 0x96), (0xAE, 0xB6)), "rayo/bola")
    tabla(ambs[1][0][0], 0xD0, 0x6A, ((0x54, 0x5E),), "efecto")
    zs = [(None, i) for i, (x, _) in enumerate(top) if x[:4] == b"#AZT"]
    zs += [(a, i) for a in (0, 1) for i, (x, _) in enumerate(ambs[a]) if x[:4] == b"#AZT"]
    ntex = 0
    if zs:
        w = max(zs, key=lambda w: len(azt_entries((top if w[0] is None else ambs[w[0]])[w[1]][0])))
        ntex = len(azt_entries((top if w[0] is None else ambs[w[0]])[w[1]][0]))
    nace = 0
    for a in (0, 1):
        for i, (x, _) in enumerate(ambs[a]):
            if x[:4] != b"#ACE":
                continue
            nace += 1
            for o in _ace_nodes(x):
                if struct.unpack_from(">H", x, o + 4)[0] != 2:
                    continue
                cnt, t = struct.unpack_from(">II", x, o + 0xA0)
                if cnt == 1 and t < 0x10000 and t >= ntex:
                    gaps.append("particula %d/%d: textura %d (hay %d)" % (a, i, t, ntex))
                if o + 0xC8 <= len(x):
                    c2, t2 = struct.unpack_from(">II", x, o + 0xC0)
                    if c2 in (0, 1) and t2 < 0x100 and t2 >= ntex:
                        gaps.append("particula %d/%d: textura2 %d (hay %d)" % (a, i, t2, ntex))
    return gaps, ntex, nace



def radio_piel_0(hdb):
    """#68: deja radio 0 en las partes skinneadas de un #AMB HD (el culling del Rush
    usa centro+radio; los nativos HD ya llevan 0 en el cuerpo). No cambia tamanos:
    solo escribe el float del radio. Los ports PSP ya convertidos quedan arreglados
    al reconstruir, sin reimportar."""
    b = bytearray(hdb)
    if b[:4] != b"#AMB":
        return hdb
    n, tbl = struct.unpack_from(">II", b, 0x10)
    awo = None
    for k in range(n):
        off, size = struct.unpack_from(">II", b, tbl + 16 * k)[:2]
        if size and b[off:off + 4] == b"#AWO":
            awo = off
            break
    if awo is None:
        return hdb
    namg = struct.unpack_from(">I", b, awo + 0x18)[0]
    atbl = struct.unpack_from(">I", b, awo + 0x1C)[0]
    hechos = 0
    for k in range(namg):
        awg = awo + struct.unpack_from(">I", b, awo + atbl + 4 * k)[0]
        nb = struct.unpack_from(">I", b, awg + 0x10)[0]
        axes = struct.unpack_from(">I", b, awg + 0x14)[0]
        for i in range(nb):
            arm = struct.unpack_from(">I", b, awg + axes + 80 * i + 0x34)[0]
            if not arm:
                continue
            g = struct.unpack_from(">I", b, awg + arm + 4)[0] or struct.unpack_from(">I", b, awg + arm + 8)[0]
            if not g:
                continue
            npart = struct.unpack_from(">I", b, awg + g)[0]
            for pi in range(npart):
                rec = awg + g + 16 + 0x60 * pi
                if rec + 0x40 <= len(b) and b[rec + 0x38] == 1:
                    struct.pack_into(">f", b, rec + 0x10, 0.0)
                    hechos += 1
    return bytes(b)


def b3_ramps(hdb, name, c=None):
    """Rampas de sombreado de Budokai 2 (sombra en el alfa, RGB negro y ultima columna blanca) -> estilo B3
    (awo_tools/rampas.py). Sin esto la piel salia sin sombra (muy blanca) y con manchas negras (Tenshinhan B2).
    Los modelos nativos, de IW, SB y SDBH no cambian (se detecta por el formato de la rampa)."""
    try:
        import rampas  # noqa: PLC0415
        out, rep = rampas.convertir(hdb)
    except Exception as e:  # noqa: BLE001
        log("   %s: aviso: rampas sin convertir (%s)" % (name, e))
        return hdb
    if "convertidas" in rep:
        log("   %s: %s" % (name, rep))
    out, n_b1 = rampas.desde_b1(out)          # B1: sin rampas, salia blanco entero (Zarbon B1)
    if n_b1:
        log("   %s: modelo de Budokai 1: %d rampas de sombreado nuevas" % (name, n_b1))
        out, n = rampas.sombrear_planas(out)
        if n:
            log("   %s: %d texturas planas pasan a sombreadas" % (name, n))
    if c is not None and c.get("origen_fuente") == "sdbh":
        out, n = rampas.sombrear_planas(out)      # SDBH: texturas sin sombrear (pelo de Goku gris claro)
        if n:
            log("   %s: %d texturas de SDBH pasan a sombreadas (pelo)" % (name, n))
    if c is not None and c.get("origen_fuente") in ("sb1", "sb2"):
        out = radio_piel_0(out)                   # #68: culling del Rush sobre ports PSP
    return out


def skeleton(hd_bin, work):
    """(etiquetas, altura) del esqueleto en bind (traslaciones de los huesos)."""
    from awg_vertex_buffer import AwgVertexBuffer  # noqa: PLC0415
    p = os.path.join(work, "skel.bin")
    open(p, "wb").write(hd_bin)
    a = AwgVertexBuffer.load(p)
    w, _ = a.bind_worlds()
    ys = [m[1][3] for m in w]
    return a.bone_labels(), max(ys) - min(ys)


def prefix(labels):
    for lab in labels:
        s = lab.decode("latin1") if isinstance(lab, bytes) else str(lab)
        s = s.lstrip("X")
        if "_" in s:
            return s.split("_")[0]
    return None


# ---------------------------------------------------------------- #AZT
def azt_textures(b):
    z = b.find(b"#AZT")
    n, idx = struct.unpack(">II", b[z + 0x10:z + 0x18])
    out = {}
    for t in range(n):
        o = struct.unpack(">I", b[z + idx + 4 * t:z + idx + 4 * t + 4])[0]
        e = struct.unpack(">IIHHHHHH", b[z + o:z + o + 20])
        do, ds = struct.unpack(">II", b[z + o + 20:z + o + 28])
        out[t] = dict(at=z + do, size=ds, hd=(e[2], e[3]), logical=(e[6], e[7]))
    return out


def _dds_rgba(blob):
    """DDS SIN comprimir de 32 bpp con alfa (el formato del select, los retratos y los
    rotulos) -> (alto, ancho, 4) RGBA, EL MISMO resultado byte a byte que Pillow (lo
    comprueba datos/test_igualdad.py sobre las texturas del juego), sin pasar por su
    decodificador (que para 1024x1024 tarda ~1,2 s). None si el DDS no es exactamente ese
    formato (comprimido, mips, cubemap...): entonces lo decodifica Pillow como siempre."""
    if blob[:4] != b"DDS " or len(blob) < 128:
        return None
    size, flags, h, w, pitch, depth, mips = struct.unpack("<7I", blob[4:32])
    pf_flags, fourcc, rgb_bits = struct.unpack("<3I", blob[80:92])
    if (size != 124 or not h or not w or mips not in (0, 1) or fourcc != 0
            or rgb_bits != 32 or pf_flags & 0x41 != 0x41 or pitch not in (0, w * 4)):
        return None
    masks = struct.unpack("<4I", blob[92:108])
    order = {(0xFF0000, 0xFF00, 0xFF, 0xFF000000): (2, 1, 0, 3),
             (0xFF, 0xFF00, 0xFF0000, 0xFF000000): (0, 1, 2, 3)}.get(masks)
    if order is None or struct.unpack("<I", blob[112:116])[0] & 0x200:
        return None
    if len(blob) - 128 < w * h * 4:
        return None
    a = np.frombuffer(blob, np.uint8, count=w * h * 4, offset=128).reshape(h, w, 4)
    return a[..., order] if order != (0, 1, 2, 3) else a.copy()


def azt_read(b, t):
    blob = bytes(b[t["at"]:t["at"] + t["size"]])
    img = _dds_rgba(blob)
    if img is not None:
        return img
    return np.array(Image.open(io.BytesIO(blob)).convert("RGBA"))


def azt_write(b, t, img):
    hdr = bytes(b[t["at"]:t["at"] + 128])
    if struct.unpack("<I", hdr[84:88])[0] != 0:
        raise ValueError("textura comprimida: no soportada")
    data = img[..., [2, 1, 0, 3]].astype(np.uint8).tobytes()
    assert len(data) == t["size"] - 128
    b[t["at"] + 128:t["at"] + t["size"]] = data


NAME_TEX_TEMPLATES = (34, 25)   # rotulos nativos: DDS 256x64 y 512x64 (A8R8G8B8)


def azt_append(b, items):
    """Anade texturas al #AZT SIN desplazar nada: datos DDS, entradas de 0x30 B y una
    tabla indice nueva (n+K) al final; la cabecera (+0x10 n, +0x14 indice) apunta a
    ella. items = [(rgba (H,W,4), (ancho_logico, alto_logico), (ancho_hd, alto_hd), plantilla)].
    Devuelve (bin, [indices nuevos])."""
    z = b.find(b"#AZT")
    n, idx = struct.unpack(">II", b[z + 0x10:z + 0x18])
    offs = [struct.unpack(">I", b[z + idx + 4 * t:z + idx + 4 * t + 4])[0] for t in range(n)]
    out = bytearray(b)
    last = offs[-1]
    vram = struct.unpack(">I", b[z + last + 0x24:z + last + 0x28])[0]
    new = []
    for img, (lw, lh), (cw, ch), tpl in items:
        to = offs[tpl]
        tdo, tds = struct.unpack(">II", b[z + to + 0x14:z + to + 0x1C])
        hdr = bytearray(b[z + tdo:z + tdo + 128])
        H, W = struct.unpack("<II", hdr[12:20])
        assert img.shape[:2] == (H, W)
        out += b"\0" * ((-len(out)) % 0x80)
        data_off = len(out) - z
        out += hdr + img[..., [2, 1, 0, 3]].astype(np.uint8).tobytes()
        ent = bytearray(b[z + to:z + to + 0x30])
        vram += tds // 0x20
        log2 = lambda v: max(0, int(np.ceil(np.log2(max(1, v)))))
        struct.pack_into(">IIHHHHHHII", ent, 0, n + len(new), struct.unpack(">I", ent[4:8])[0],
                         cw, ch, log2(lw), log2(lh), lw, lh, data_off, len(hdr) + img.nbytes)
        struct.pack_into(">I", ent, 0x24, vram)
        new.append(bytes(ent))
    out += b"\0" * ((-len(out)) % 0x10)
    ent_offs = []
    for ent in new:
        ent_offs.append(len(out) - z)
        out += ent
    new_idx = len(out) - z
    out += struct.pack(">%dI" % (n + len(new)), *(offs + ent_offs))
    out += b"\0" * ((-len(out)) % 0x10)
    struct.pack_into(">II", out, z + 0x10, n + len(new), new_idx)
    return out, list(range(n, n + len(new)))


# ---------------------------------------------------------------- franja de ojos (bandeja Ability de Edit Skills)
# data_usi 2064 (#AZT de 10 texturas): las texturas 2 y 3 son atlas de 20 franjas de ojos de 168x40 (logico; 252x60 HD).
# El juego pide la franja por el indice de sprite de la lista 2063 [tabla u8 0x82373D38[ID]]; los personajes nuevos
# usaban la del donante. Aqui se anaden atlas propios (20 franjas por textura) y roster.toml lleva `ojos = [tex, x0,
# y0, x1, y1]`; el gancho de sub_821B8FC8 (roster_ext.cpp) clona el descriptor del donante con esa textura y rect.
OJOS_ENTRY = 2064
OJOS_POR_TEX = 20
OJOS_LOGICO = ojos_capsulas.LOGICO
OJOS_HD = ojos_capsulas.HD


def franja_ojos(ui, nombre):
    try:
        im = ojos_capsulas.preparar(ui)
    except (OSError, ValueError, TypeError, KeyError) as e:
        log("   %s: franja neutra (%s)" % (nombre, e))
        return None
    return np.array(im) if im is not None else None


def ojos_marca(strips, imagen):
    n = len(strips)
    strips.append(imagen)
    return "@o%d" % n


def ojos_variantes(ui, nombre, strips, trajes=True):
    items = []
    for traje, forma, ruta in ojos_capsulas.variantes(ui, trajes):
        franja = franja_ojos(ruta, nombre)
        if franja is not None:
            items.append("[%d, %d, %s]" % (traje, forma, ojos_marca(strips, franja)))
    return ["ojos_variantes = [" + ", ".join(items) + "]"] if items else []


def ojos_toml(toml, tex, n):
    """Convierte cada marcador en la textura y los cuatro límites del corte lógico."""
    def resolver(marker):
        k = int(marker[1])
        if k >= n:
            raise ValueError("franja de ojos fuera del atlas")
        y = OJOS_LOGICO[1] * (k % OJOS_POR_TEX)
        return "%d, 0, %d, %d, %d" % (tex + k // OJOS_POR_TEX, y, OJOS_LOGICO[0], y + OJOS_LOGICO[1])

    return [re.sub(r"@o(\d+)", resolver, ln) if ln.startswith(("ojos = ", "ojos_variantes = ")) else ln
            for ln in toml if tex is not None or not ("@o" in ln and ln.startswith(("ojos = ", "ojos_variantes = ")))]


def ojos_append(afs, out_dir, afs_name, strips, work):
    """Anade a la entrada 2064 los atlas con las franjas (20 por textura, plantilla = la textura 2 si cuadra) y la
    escribe. -> indice de la primera textura nueva o None (sin franjas, o 2064 distinta de la esperada)."""
    if not strips:
        return None
    try:
        b = bytearray(afs.entry(OJOS_ENTRY))
        if len(azt_textures(b)) != 10:
            return None
        items = []
        for k in range(0, len(strips), OJOS_POR_TEX):
            canvas = np.zeros((2048, 256, 4), np.uint8)   # textura real de las nativas (256 x 2048); el contenido es 252 x 1200
            for j, st in enumerate(strips[k:k + OJOS_POR_TEX]):
                canvas[OJOS_HD[1] * j:OJOS_HD[1] * (j + 1), :OJOS_HD[0]] = st
            t = azt_template(b, 2, 256, 2048)
            if t is None:
                return None
            items.append((canvas, (OJOS_LOGICO[0], OJOS_LOGICO[1] * OJOS_POR_TEX),
                          (OJOS_HD[0], OJOS_HD[1] * OJOS_POR_TEX), t))
        b, idx = azt_append(b, items)
        write_entry(out_dir, afs_name, OJOS_ENTRY, bytes(b), work)
        return idx[0]
    except Exception as e:  # noqa: BLE001 (el panel conserva el fondo neutro)
        log("aviso: franjas de ojos (%s): %s" % (afs_name, e))
        return None


def tornament_append(afs, out_dir, afs_name, icons, name_items, work):
    """Torneo (S5-I1, issue #33): anade al #AZT 2047 las tiras con los iconos de las celdas nuevas (5 por tira, plantilla
    la tex 14) y sus rotulos de nombre, y escribe la entrada. -> (indices de tiras, indices de rotulos) o None."""
    if not icons:
        return None
    try:
        tz = bytearray(afs.entry(TOURN_ENTRY))
        if len(azt_textures(tz)) < 40:
            return None
        items = []
        for st in range((len(icons) + 4) // 5):
            canvas = np.zeros((128, 512, 4), np.uint8)
            for j, ic in enumerate(icons[5 * st:5 * st + 5]):
                canvas[:ic.shape[0], 84 * j:84 * j + ic.shape[1]] = ic
            items.append((canvas, (280, 56), (420, 84), TOURN_STRIP_TEX))
        nst = len(items)
        for im, lg, hd, tp in name_items:
            t = azt_template(tz, tp, im.shape[1], im.shape[0])
            if t is None:
                return None
            items.append((im, lg, hd, t))
        tz, idx = azt_append(tz, items)
        write_entry(out_dir, afs_name, TOURN_ENTRY, bytes(tz), work)
        return (idx[:nst], idx[nst:])
    except Exception as e:  # noqa: BLE001 (sin Torneo propio: el cuadro enseña el icono del anfitrion, como antes)
        log("aviso: Torneo (%s): %s" % (afs_name, e))
        return None


# Presupuesto de imagenes residentes, no de personajes. No engordar el destino
# fisico del LZX de 2027, 2047 y 2064 al montar paginas que no estan en pantalla.
RUEDA_RESIDENTES = 128
RUEDA_DISCO = 0x40000000


def imagenes_rueda(out_dir, ic, nm, ojos):
    """Registros de 8 + 64 KiB, sin punteros ni cabeceras guest (select_ext.cpp).
    Icono y rotulo se reutilizan en Torneo; la franja de ojos es opcional."""
    if nm.ndim != 3 or nm.shape[0] != 48 or nm.shape[2] != 4 or not 1 <= nm.shape[1] <= 256 or not nm[..., 3].any():
        raise ValueError('Rótulo de rueda vacío o incompatible con RWD1')
    with open(os.path.join(out_dir, 'rueda.bin'), 'ab') as f:
        if f.tell() % 65544:
            raise ValueError('rueda.bin incompleto, reconstruye el roster')
        def guardar(tipo, img, w, h):
            alto, ancho = img.shape[:2]
            lienzo = np.zeros((h, w, 4), dtype=np.uint8)
            lienzo[:alto, :ancho] = img
            tex = RUEDA_DISCO + f.tell() // 65544
            f.write(struct.pack('>4scBH', b'RWD1', tipo, alto, ancho))
            f.write(lienzo[..., [2, 1, 0, 3]].tobytes())  # BGRA del DDS
            return toml_list([tex, 0, 0, (2 * ancho + 2) // 3, (2 * alto + 2) // 3])

        icono = guardar(b'I', ic, 128, 128)
        rotulo = guardar(b'N', nm, 256, 64)
        lineas = ['icono = ' + icono, 'rotulo = ' + rotulo,
                  'torneo_icono = ' + icono, 'torneo_rotulo = ' + rotulo]
        if ojos is not None:
            lineas.append('ojos = ' + guardar(b'E', ojos, 256, 64))
        return lineas


def indice_textura(ln, indices, offset=0):
    # Un marcador por linea. No recorrer todas las lineas una vez por cada textura.
    return re.sub(r"\[@[sta]?(\d+),", lambda m: "[%d," % indices[offset + int(m[1])], ln, count=1)


def torneo_indices(ln, tor_idx):
    """Cambia los marcadores [@sN, / [@tN, de las lineas torneo_* por los indices reales de textura."""
    if ln.startswith("torneo_icono"):
        return indice_textura(ln, tor_idx[0])
    elif ln.startswith("torneo_rotulo"):
        return indice_textura(ln, tor_idx[1])
    return ln


def azt_template(b, tpl, w, h):
    """Textura del #AZT con DDS sin comprimir de w x h: tpl si cuadra, si no la primera que
    cuadre (los rotulos nativos cambian de ancho segun el idioma). None si no hay."""
    z = b.find(b"#AZT")
    n, idx = struct.unpack(">II", b[z + 0x10:z + 0x18])

    def fits(t):
        to = struct.unpack(">I", b[z + idx + 4 * t:z + idx + 4 * t + 4])[0]
        tdo = struct.unpack(">I", b[z + to + 0x14:z + to + 0x18])[0]
        hdr = b[z + tdo:z + tdo + 128]
        return struct.unpack("<II", hdr[12:20]) == (h, w) and struct.unpack("<I", hdr[84:88])[0] == 0
    return next((t for t in [tpl] + list(range(n)) if fits(t)), None)


ATLAS_LOGICO = (682, 682)
ATLAS_CELDAS = 11     # por lado: 56 logicos + 2 de separacion


def icono_extra(atlas, ic):
    """Coloca un icono en el ultimo atlas extra (RGBA 1024x1024, x1.5). -> (x, y, marcador de textura)."""
    k = 1024 / ATLAS_LOGICO[0]
    if not atlas or atlas[-1]["n"] >= ATLAS_CELDAS ** 2:
        atlas.append(dict(n=0, img=np.zeros((1024, 1024, 4), dtype=np.uint8)))
    a = atlas[-1]
    x, y = 2 + 58 * (a["n"] % ATLAS_CELDAS), 2 + 58 * (a["n"] // ATLAS_CELDAS)
    px, py = int(round(x * k)), int(round(y * k))
    a["img"][py:py + ic.shape[0], px:px + ic.shape[1]] = ic
    a["n"] += 1
    return x, y, "@a%d" % (len(atlas) - 1)


class Packer:
    """Rectangulos LOGICOS libres de una textura (fuera del contenido usado)."""

    def __init__(self, tex, cell_w, cell_h, regions):
        self.k = tex["hd"][0] / tex["logical"][0]     # px HD por unidad logica (1.5)
        self.slots = []
        for x0, y0, x1, y1 in regions:
            y = y0
            while y + cell_h <= y1:
                x = x0
                while x + cell_w <= x1:
                    self.slots.append((x, y))
                    x += cell_w + 2
                y += cell_h + 2

    def take(self):
        if not self.slots:
            raise RuntimeError("no queda espacio libre en la textura del select")
        return self.slots.pop(0)


def free_regions(tex):
    lw, lh = tex["logical"]
    k = tex["hd"][0] / lw
    full = int(1024 / k)             # textura de 1024 px
    return [(lw + 4, 2, full - 2, full - 2), (2, lh + 4, lw, full - 2)]


# ---------------------------------------------------------------- imagenes
def crop_frac(img, cx, cy, side_h, aspect=1.0):
    """Recorte centrado en (cx, cy) (fracciones) de alto side_h*alto y ancho alto*aspect."""
    w, h = img.size
    hh = side_h * h
    ww = hh * aspect
    x0, y0 = cx * w - ww / 2, cy * h - hh / 2
    return img.crop((int(x0), int(y0), int(x0 + ww), int(y0 + hh)))


NAME_MARGIN = 13      # margen izquierdo de los rotulos oficiales (px HD)


def make_name(text, px_h, max_px_w):
    f = capsulas.load_font(FONT, 64)
    tmp = Image.new("RGBA", (64 * len(text) + 60, 120), (0, 0, 0, 0))
    ImageDraw.Draw(tmp).text((15, 15), text, font=f, fill=(255, 255, 255, 255),
                             stroke_width=7, stroke_fill=(0, 0, 0, 255))
    a = np.array(tmp)
    ys, xs = np.where(a[..., 3] > 20)
    crop = tmp.crop((xs.min(), ys.min(), xs.max() + 1, ys.max() + 1))
    th = int(px_h * 0.78)
    tw = min(max_px_w - NAME_MARGIN - 4, int(crop.width * th / crop.height))
    crop = crop.resize((tw, th), Image.LANCZOS)
    out = Image.new("RGBA", (tw + NAME_MARGIN + 4, px_h), (0, 0, 0, 0))
    out.alpha_composite(crop, (NAME_MARGIN, (px_h - th) // 2))
    return out


# ---------------------------------------------------------------- imagenes del select
# Fuente de cada imagen (personaje.toml):
#   icono_fuente   = "modelo" (render del propio modelo, por defecto) | "imagen" (ui/cara.png:
#                    arte del modder, mejor con fondo transparente; se le pone el fondo y el
#                    aro oficiales) | "terminado" (ui/icono.png tal cual)
#   retrato_fuente = "modelo" | "imagen" (ui/retrato.png) | "terminado" (ui/retrato_p1.png y
#                    ui/retrato_p2.png tal cual)
#   icono_ajuste / retrato_ajuste = [zoom, dx, dy, giro[, roll]] (dx/dy fraccion; roll en grados)
ICON_ADJ = [1.0, 0.0, 0.0, 3.0, 0.0]      # zoom, dx, dy, giro, inclinacion del plano
PORTRAIT_ADJ = [1.0, 0.0, 0.0, 35.0, 0.0]


def image_source(c, ui, kind):
    """Fuente de la imagen: la elegida en personaje.toml o, si no hay, las imagenes propias
    del mod (p.ej. las de un port de Infinite World) y si no trae, el render del modelo."""
    src = c.get(kind + "_fuente")
    if src in ("modelo", "imagen", "terminado"):
        return src
    orig = original_sources(ui)
    return orig[0 if kind == "icono" else 1] if orig else "modelo"


def original_sources(ui):
    """Fuentes para «conservar las imagenes originales» de un port (p.ej. Infinite World):
    (icono, retrato) o None si el mod no trae imagenes propias."""
    has = lambda f: os.path.exists(os.path.join(ui, f))  # noqa: E731
    # solo cuentan las imagenes TERMINADAS (icono.png / retrato_p1.png): cara.png y
    # retrato.png sueltos son arte de reserva para cuando el modelo no se puede renderizar
    if not (has("icono.png") or has("retrato_p1.png")):
        return None
    ic = "terminado" if has("icono.png") else "imagen" if has("cara.png") else "modelo"
    por = "terminado" if has("retrato_p1.png") else "imagen" if has("retrato.png") else "modelo"
    return ic, por


def adjust(c, kind):
    base = list(ICON_ADJ if kind == "icono" else PORTRAIT_ADJ)
    v = c.get(kind + "_ajuste")
    if isinstance(v, list):
        for i, x in enumerate(v[:5]):
            base[i] = float(x)
    return base


# aura de cada transformacion (personaje.toml aura_tipos_forma): la fila de tipo de aura (0x82321A38) es la misma
# en todos los personajes para la misma clase de forma (medido: el SSJ y el SSJ2 de Gohan adulto = los de Goku),
# asi que cada nombre es la forma de Goku (ID 0) que se copia; "ninguna" deja la forma sin aura.
AURA_TIPOS = {"base": -3, "ninguna": -1, "normal": 0, "kaioken": 1, "ssj": 2, "ssj2": 3, "ssj3": 4, "ssj4": 5,
              "ssj2_sin_rayos": 19, "ssj3_sin_rayos": 20, "ssj4_sin_rayos": 21}   # +16 = sin rayos (roster_ext.cpp)

CACHE_IMAGENES = None   # carpeta de la cache de iconos/retratos (la pone construir: <juego>/mods_cache/retratos)


def cac_foto(c):
    pose, yaw = c.get("cac_foto_pose"), c.get("cac_foto_yaw")
    if type(pose) is int and pose in (1, 2) and type(yaw) is int and -40 <= yaw <= 40:
        return pose, yaw
    return None


def cac_foto_huesos(model, foto):
    pose = model.arms_down(68.0 if foto[0] == 1 else 28.0)
    pose.update(model.mouth_closed())
    return pose


def select_images(c, ui, hd_model, portrait_size, want=("icono", "retrato"), fetch=None):
    """select_images con cache en disco: el render de iconos y retratos era casi todo el tiempo de un montaje
    completo (12 min con ~25 personajes) y se repetia en cada actualizacion del Kit aunque nada del personaje
    cambiase. La clave son solo las entradas del render (modelo, imagenes del mod, ajustes, model_render.py)."""
    if c.get("origen_fuente") == "sdbh":
        fetch = None   # 27/12: heredan la etiqueta de hueso del donante y se les pegaba su rastreador o el afro de Satan
    if not CACHE_IMAGENES:
        return _select_images(c, ui, hd_model, portrait_size, want, fetch)
    import pickle  # noqa: PLC0415
    h = hashlib.sha1(open(os.path.join(HERE, "model_render.py"), "rb").read())
    h.update(bytes(hd_model))
    if foto := cac_foto(c):
        h.update(repr(("cac-foto1", foto)).encode())
    h.update(json.dumps([image_source(c, ui, "icono"), image_source(c, ui, "retrato"), adjust(c, "icono"),
                         adjust(c, "retrato"), list(portrait_size), list(want), fetch is not None]).encode())
    if os.path.isdir(ui):
        for fn in sorted(os.listdir(ui)):
            p = os.path.join(ui, fn)
            if os.path.isfile(p):
                h.update(fn.encode() + open(p, "rb").read())
    f = os.path.join(CACHE_IMAGENES, h.hexdigest() + ".pkl")
    try:
        with open(f, "rb") as fh:
            return pickle.load(fh)
    except Exception:  # noqa: BLE001  (sin cache o cache rota: se renderiza)
        pass
    r = _select_images(c, ui, hd_model, portrait_size, want, fetch)
    try:
        os.makedirs(CACHE_IMAGENES, exist_ok=True)
        with open(f + ".tmp", "wb") as fh:
            pickle.dump(r, fh)
        os.replace(f + ".tmp", f)
    except OSError:
        pass
    return r


def _select_images(c, ui, hd_model, portrait_size, want=("icono", "retrato"), fetch=None):
    """-> (icono RGBA 84x84, [retrato P1, retrato P2] RGBA alto x ancho o None si
    'terminado' de 512x512, avisos). `fetch(entrada)` lee data_cmn (rastreador de los
    cuerpos nativos y afro de Mr. Satan, que van en un bin aparte)."""
    import model_render as mr  # noqa: PLC0415
    notes = []
    model = None

    def get_model():
        nonlocal model
        if model is None:
            model = mr.Model(hd_model)
            acc = mr.native_accessory(model)
            if acc is not None and fetch is not None:
                model.attach(fetch(acc[0]), acc[1])
        return model
    # icono
    src = image_source(c, ui, "icono") if "icono" in want else "-"
    z, dx, dy, yaw, roll = adjust(c, "icono")
    icon = None
    if src == "-":
        icon = np.zeros((mr.ICON_PX, mr.ICON_PX, 4), np.uint8)
    if src == "terminado":
        icon = np.array(Image.open(os.path.join(ui, "icono.png")).convert("RGBA").resize(
            (mr.ICON_PX, mr.ICON_PX), Image.LANCZOS))
    if icon is None and src == "modelo":
        try:
            icon = mr.make_icon(get_model(), yaw=yaw, roll=roll, zoom=z, dx=dx, dy=dy)
            # en algunos PCs el render sale vacio sin dar error (casillas con el circulo en blanco en la seleccion):
            # casi sin pixeles opacos = fallido, y se usa la imagen como si el render hubiera fallado
            if float((np.asarray(icon)[..., 3] > 32).mean()) < 0.02:
                icon = None
                notes.append("icono: el render del modelo salio vacio; se usa ui/cara.png")
        except Exception as e:  # noqa: BLE001
            notes.append("icono: el modelo no se pudo renderizar (%s); se usa ui/cara.png" % e)
    if icon is None:
        art = os.path.join(ui, "cara.png")
        if not os.path.exists(art):     # con la causa: antes solo "falta ui/cara.png" y no se sabia por que
            raise RuntimeError("falta ui/cara.png para el icono" + ("" if not notes else " (%s)" % notes[-1]))
        icon = mr.make_icon(None, zoom=z, dx=dx, dy=dy, art=Image.open(art))
    # retratos
    src = image_source(c, ui, "retrato") if "retrato" in want else "-"
    z, dx, dy, yaw, roll = adjust(c, "retrato")
    pors = None
    if src == "-":
        return icon, None, notes
    if src == "terminado":
        pors = [None, None]
    if pors is None and src == "modelo":
        try:
            m = get_model()
            foto = cac_foto(c)
            pors = mr.make_portraits(m, portrait_size, yaw=foto[1] if foto else yaw, roll=roll, zoom=z, dx=dx, dy=dy,
                                     pose=cac_foto_huesos(m, foto) if foto else None)
            if pors and all(p is not None and float((np.asarray(p)[..., 3] > 32).mean()) < 0.01 for p in pors):
                pors = None   # render vacio (ver el icono)
                notes.append("retrato: el render del modelo salio vacio; se usa la imagen")
        except Exception as e:  # noqa: BLE001
            notes.append("retrato: el modelo no se pudo renderizar (%s); se usa la imagen" % e)
    if pors is None:
        art = next((os.path.join(ui, f) for f in ("retrato.png", "cara.png")
                    if os.path.exists(os.path.join(ui, f))), None)
        if art is None:
            raise RuntimeError("falta ui/retrato.png para los retratos" + ("" if not notes else " (%s)" % notes[-1]))
        pors = mr.make_portraits(None, portrait_size, zoom=z, dx=dx, dy=dy, art=Image.open(art))
    return icon, pors, notes


def load_bin(path, work):
    """Fichero de datos del personaje -> bin HD (LZX se descomprime; #AMB PS2 se convierte)."""
    b = unlzx(open(path, "rb").read(), work)
    if b[:4] == b"#AMB" and struct.unpack("<I", b[0xC:0x10])[0] == 3:
        b = _amo_hd(b)
    return b


def portrait_ready(template, img):
    """Bin HD de retrato con una imagen ya terminada del tamano de la textura.
    Aplica la mascara alfa de la plantilla nativa (igual que portrait_bin): un PNG
    terminado opaco (p. ej. ui/retrato_p1.png de un mod) no debe saltarse el recorte."""
    h = bytearray(template)
    o = struct.unpack(">I", h[0x20:0x24])[0]
    e = struct.unpack(">3I2H2H7I", h[o:o + 0x30])
    do, ds = e[7], e[8]
    blob = bytes(h[do:do + ds])
    tpl = _dds_rgba(blob)
    if tpl is None:
        tpl = np.array(Image.open(io.BytesIO(blob)).convert("RGBA"))
    H, W = tpl.shape[:2]
    a = np.array(img.convert("RGBA").resize((W, H), Image.LANCZOS))
    a[..., 3] = tpl[..., 3]                    # misma mascara que el retrato nativo
    a[a[..., 3] == 0] = 0
    px = a[..., [2, 1, 0, 3]].tobytes()
    assert len(px) == ds - 128
    h[do + 128:do + ds] = px
    return bytes(h)


def portrait_size(template):
    """(ancho, alto) en px HD de la zona util del retrato (logico x 1,3)."""
    o = struct.unpack(">I", template[0x20:0x24])[0]
    e = struct.unpack(">3I2H2H7I", template[o:o + 0x30])
    return int(round(e[5] * PORTRAIT_SCALE)), int(round(e[6] * PORTRAIT_SCALE))


def portrait_bin(template, content):
    """Bin HD de retrato: plantilla nativa (mascara de medio disco) + contenido RGBA
    (alto x ancho de la zona util, ya con fondo; de model_render.make_portraits)."""
    h = bytearray(template)
    o = struct.unpack(">I", h[0x20:0x24])[0]
    e = struct.unpack(">3I2H2H7I", h[o:o + 0x30])
    do, ds = e[7], e[8]
    blob = bytes(h[do:do + ds])
    tpl = _dds_rgba(blob)
    if tpl is None:
        tpl = np.array(Image.open(io.BytesIO(blob)).convert("RGBA"))
    H, W = tpl.shape[:2]
    ch, cw = content.shape[:2]
    img = np.zeros((H, W, 4), np.uint8)
    img[:min(ch, H), :min(cw, W)] = content[:H, :W]
    img[..., 3] = tpl[..., 3]                  # misma mascara que el retrato nativo
    img[img[..., 3] == 0] = 0
    px = img[..., [2, 1, 0, 3]].tobytes()
    assert len(px) == ds - 128
    h[do + 128:do + ds] = px
    return bytes(h)


def hud_bin(template, imgs):
    """Caras de la barra de vida (*_HUD.amt: #AZT con una textura por forma, DDS 256x128
    A8R8G8B8) con la plantilla nativa del donante: misma entrada para cada forma."""
    n0, idx0 = struct.unpack(">II", template[0x10:0x18])
    e0 = struct.unpack(">I", template[idx0:idx0 + 4])[0]
    ent = bytearray(template[e0:e0 + 0x30])
    do, ds = struct.unpack(">II", ent[0x14:0x1C])
    dds = bytes(template[do:do + 128])
    H, W = struct.unpack("<II", dds[12:20])
    n = len(imgs)
    first = (0x20 + 4 * n + 0xF) // 0x10 * 0x10
    data = (first + 0x30 * n + 0x7F) // 0x80 * 0x80
    out = bytearray(template[:0x20]) + bytes(data - 0x20)
    struct.pack_into(">II", out, 0x10, n, 0x20)
    vram = struct.unpack(">I", ent[0x24:0x28])[0]
    body_at = len(out)
    for k, img in enumerate(imgs):
        a = np.zeros((H, W, 4), np.uint8)
        a[:min(H, img.shape[0]), :min(W, img.shape[1])] = img[:H, :W]
        blob = dds + a[..., [2, 1, 0, 3]].tobytes()
        e = bytearray(ent)
        struct.pack_into(">I", e, 0, k)
        struct.pack_into(">II", e, 0x14, len(out), len(blob))
        struct.pack_into(">I", e, 0x24, vram + k * (len(blob) // 0x20))
        out[first + 0x30 * k:first + 0x30 * k + 0x30] = e
        struct.pack_into(">I", out, 0x20 + 4 * k, first + 0x30 * k)
        out += blob + bytes((-len(blob)) % 0x80)
    struct.pack_into(">I", out, 0x1C, zlib.crc32(bytes(out[body_at:])))
    return bytes(out)


def mr_hud_w():
    import model_render as mr  # noqa: PLC0415
    return mr.HUD_SIZE[0] + 2 * int(mr.HUD_GLOW_SIGMA)


def mr_hud_h():
    import model_render as mr  # noqa: PLC0415
    return mr.HUD_SIZE[1]


def _hud_auto(m, pose, yaw):
    """Centra HEAD en la vista de make_hud. Los ojos quedan unos 8 px por encima
    del pivote, en la franja central del HUD oficial (y ~60 de 120 px HD).
    En algunos ports la caja del craneo incluye pelo hasta las piernas, por
    lo que su minimo no sirve de menton ni se puede limitar la correccion."""
    import model_render as mr  # noqa: PLC0415
    lo, hi, hb = mr.head_info(m, pose, core=True)
    if hb is None:
        return 0.0, 0.0   # sin pivote, mantener el encuadre geometrico
    view = mr.rot_x(mr.HUD_PITCH) @ mr.rot_y(yaw)
    head = view @ m.worlds(pose)[hb][:3, 3]
    if not np.isfinite(head).all():
        return 0.0, 0.0
    # make_hud fija el centro X de la caja y su minimo Y antes de aplicar
    # dx/dy. Compensar en pixeles de camara conserva el eje 96 (o 91 en 360).
    w, h = mr.HUD_SIZE
    dx = ((lo[0] + hi[0]) / 2 - head[0]) * mr.HUD_PX_PER_UNIT
    dy = h / 2 + 8.0 - mr.HUD_CHIN_Y + (head[1] - lo[1]) * mr.HUD_PX_PER_UNIT
    return float(dx / w), float(dy / h)


def hud_boca(m):
    """Boca cerrada para la cara del marcador. En las caras cortas (Goku GT, Goku Super, Trunks nino) mouth_closed se
    rinde por angulo excesivo y la boca quedaba como una raya negra: con un giro corto basta y no aplasta la barbilla."""
    return m.mouth_closed() or m.mouth_closed(0.15)


def hud_tonos(m):
    """Las caras oficiales pintan al Super Saiyan con la piel normal y el pelo amarillo. Los modelos de Infinite World
    traen la rampa "encendida" (la luz casi no resta) y la cara salia blanca. True si ha cambiado algo."""
    nuevas = {((90, 154, 206), (0, 16, 33)): ((74, 138, 189), (54, 106, 156), (30, 60, 109)),   # piel
              ((132, 166, 231), (0, 4, 33)): ((49, 93, 214), (30, 60, 170), (0, 16, 123))}      # pelo rubio
    hecho = False
    for i in {x["shader"] for x in m.mats}:
        if i < len(m.tex):
            fila = m.tex[i][0, :, :3]
            tono = nuevas.get(tuple(tuple(int(v * 255 + 0.01) for v in fila[x]) for x in (0, -1)))
            if tono:
                t = m.tex[i] = m.tex[i].copy()
                n = t.shape[1]
                for a, b, rgb in zip((0, n // 4, 3 * n // 4), (n // 4, 3 * n // 4, n), tono):
                    t[0, a:b, :3] = np.array(rgb) / 255.0
                hecho = True
    return hecho


def _hud_cambia(form_models):
    """Alguna de estas formas necesita hud_tonos o el cierre corto de hud_boca: su cara guardada de antes no vale."""
    import model_render as mr  # noqa: PLC0415
    ms = [mr.Model(x) for x in form_models]
    return any(hud_tonos(m) or (not m.mouth_closed() and m.mouth_closed(0.15)) for m in ms)


def _hud_bordes(imgs):
    """Funde los lados de la cara: un pelo largo (Super Saiyan 3) llega al borde de la imagen y se veia cortado en recto."""
    import model_render as mr  # noqa: PLC0415
    w = mr.HUD_SIZE[0]
    x = np.arange(mr.HUD_CANVAS[0]) + 0.5
    k = np.clip(np.minimum(x, w - x) / 48.0, 0, 1)
    for im in imgs:
        if im[:, 0, 3].max() > 8:   # las que no tocan el borde se quedan como estaban
            im[..., 3] = im[..., 3] * (k * k * (3 - 2 * k)) + 0.5
    return imgs


def hud_images(c, ui, form_models, fetch=None):
    """Caras de la barra de vida, una por forma: ui/hud.png (o hud_1.png, hud_2.png... por
    forma) terminadas de 256x128, o render de cada modelo (hud_ajuste = [zoom, dx, dy, giro]).
    Con cache en disco (como los iconos/retratos): el render se repite en cada montaje."""
    if c.get("origen_fuente") == "sdbh":
        fetch = None   # 27/12: heredan la etiqueta de hueso del donante y se les pegaba su rastreador o el afro de Satan
    # la cache guarda la cara sin fundir; una imagen terminada del autor del mod no se toca
    fundir = (lambda r: r) if glob.glob(os.path.join(glob.escape(ui), "hud*.png")) else _hud_bordes
    if CACHE_IMAGENES:
        import pickle  # noqa: PLC0415
        h = hashlib.sha1(open(os.path.join(HERE, "model_render.py"), "rb").read())
        h.update(b"hud-head-v1")  # no reutilizar recortes anteriores basados en el menton
        h.update(b"".join(form_models))
        if foto := cac_foto(c):
            h.update(repr(("cac-foto1", foto)).encode())
        h.update(json.dumps([c.get("hud_ajuste"), c.get("hud_centrado_ps2", True), fetch is not None]).encode())
        if os.path.isdir(ui):
            for fn in sorted(os.listdir(ui)):
                p = os.path.join(ui, fn)
                if os.path.isfile(p) and fn.startswith("hud"):
                    h.update(fn.encode() + open(p, "rb").read())
        vieja = os.path.join(CACHE_IMAGENES, "hud_" + h.hexdigest()[:24] + ".pkl")
        h.update(b"cara-v2")   # 23/12: tono y boca; lo guardado antes sigue valiendo para quien no los necesita
        f = os.path.join(CACHE_IMAGENES, "hud_" + h.hexdigest()[:24] + ".pkl")
        for g in (f, vieja):
            try:
                if g == f or (os.path.isfile(g) and not _hud_cambia(form_models)):
                    with open(g, "rb") as fh:
                        r = pickle.load(fh)
                    if g != f:
                        shutil.copyfile(g, f)
                    return fundir(r)
            except Exception:  # noqa: BLE001  (sin cache o cache rota: se renderiza)
                pass
    else:
        f = None
    out = _hud_images(c, ui, form_models, fetch)
    if f:
        try:
            os.makedirs(CACHE_IMAGENES, exist_ok=True)
            with open(f + ".tmp", "wb") as fh:
                pickle.dump(out, fh)
            os.replace(f + ".tmp", f)
        except OSError:
            pass
    return fundir(out)


def _hud_images(c, ui, form_models, fetch=None):
    import model_render as mr  # noqa: PLC0415
    ajuste = c.get("hud_ajuste")
    por_forma = isinstance(ajuste, list) and any(isinstance(x, list) for x in ajuste)
    out, cache = [], {}
    center_ps2 = c.get("hud_centrado_ps2", True) is not False
    for f, hd in enumerate(form_models):
        ready = next((os.path.join(ui, n) for n in ("hud_%d.png" % (f + 1), "hud.png")
                      if os.path.exists(os.path.join(ui, n))), None)
        if ready:
            out.append(np.array(Image.open(ready).convert("RGBA").resize(mr.HUD_CANVAS, Image.LANCZOS)))
            continue
        # Ajuste por forma: monstruos con los ojos lejos del pivote o muy separados (Shenron 7,
        # Rumsshi, Janemba...) no los ensenan en la ventana del marcador con el encuadre automatico.
        v = ((ajuste[f] if f < len(ajuste) else []) or None) if por_forma else ajuste
        z, dx, dy, yaw = 1.0, 0.0, 0.0, 0.0
        if isinstance(v, list):
            z, dx, dy, yaw = ([float(x) for x in v] + [1.0, 0.0, 0.0, 0.0][len(v):])[:4]
        clave = (id(hd), repr(v))
        if clave not in cache:
            m = mr.Model(hd)
            acc = mr.native_accessory(m)
            if acc is not None and fetch is not None:
                m.attach(fetch(acc[0]), acc[1])
            foto = cac_foto(c)
            hud_tonos(m)
            giro = foto[1] if foto else yaw
            pose = cac_foto_huesos(m, foto) if foto else None
            if pose is None:
                pose = m.arms_down()
                pose.update(hud_boca(m))
            if not isinstance(v, list):
                dx, dy = _hud_auto(m, pose, giro)
            cache[clave] = mr.make_hud(m, yaw=giro, zoom=z, dx=dx, dy=dy,
                                       pose=pose, center_ps2=center_ps2)
        out.append(cache[clave])
    return out


# ---------------------------------------------------------------- trajes extra
def mod_off(mods_dir, name):
    """Igual que ListMods y el runtime: marcador .disabled, carpeta X.disabled o .carpeta
    (zip a medio instalar, copias internas)."""
    return (name.startswith(".") or name.endswith(".disabled") or
            os.path.exists(os.path.join(mods_dir, name, ".disabled")))


def traje_mods(mods_dir):
    out = []
    for name in sorted(os.listdir(mods_dir)):
        d = os.path.join(mods_dir, name)
        f = os.path.join(d, "traje.toml")
        if name == OUT_MOD or not os.path.isfile(f) or mod_off(mods_dir, name):
            continue
        try:
            cfg = dict(toml_file(f).get("traje", {}))
        except (OSError, ValueError, TypeError) as exc:
            log("!! %s: traje.toml no valido (%s): omitido" % (name, exc))
            continue
        out.append((name, d, cfg))
    return out


def fisica_traje(c):
    """fisica_modelo = FID en traje.toml: el traje lleva la tela y los colgantes de ese modelo (src/roster_ext.cpp, FisicaDeTraje)."""
    return ["%s = %s" % (k, toml_list(v) if isinstance(v, list) else v) for k, v in c.items()
            if k.startswith(("fisica_", "capa_")) and all(type(x) in (int, float) for x in (v if isinstance(v, list) else [v]))] if "fisica_modelo" in c else []


def cara_armadura_ar(cmn, modelos):
    """La forma avanzada de Trunks comparte el segundo modelo con el Super Saiyan."""
    import model_render as mr
    plantilla = cmn.entry(IDS[8]["hud_face"])
    n = len(azt_textures(plantilla))
    if n not in (2, 3) or len(modelos) != 2:
        raise ValueError("formas incompatibles en la cara de armadura")
    caras = []
    for datos, material in zip(modelos, (21, 20)):
        modelo = mr.Model(datos)
        # En las dos mallas verificadas el flequillo fino comparte material con
        # todo el pelo. Dibujar solo los dos mechones en la pasada sin contorno
        # evita que el borde negro tape las cejas. No cambia la malla de juego.
        x, y, z = modelo.posed()[0].T
        frente = (np.abs(x) < .46) & (z > 1.16) & (y < 7.15)
        mechones = (modelo.tri_mat == material) & frente[modelo.tris].all(axis=1)
        modelo.tri_mat[mechones] = len(modelo.mats)
        modelo.mats.append(dict(modelo.mats[material], blend=True))
        caras.append(mr.make_hud(modelo, zoom=1.15))
    return hud_bin(plantilla, [caras[min(i, 1)] for i in range(n)])


def traje_hud(d, dn, cmn, out_dir, next_fid, work, name):
    """Cara de la barra de vida propia de un traje extra, si el autor la puso en su carpeta (o en su ui/):
    hud.png (todas las formas) y/o hud_1.png..hud_8.png (por forma; hud_1 = forma 0). Imagen de 256x128 RGBA
    terminada -> se usa tal cual (como ui/hud.png de un personaje anadido); otro tamano -> model_render.make_hud
    le pone encuadre 192x120, elipse, halo azul, alfa 205 y fundido. Las formas sin imagen propia conservan su
    textura nativa (plantilla = hoja _HUD.amt del personaje). Hoja nueva con hud_bin en data_cmn (out_dir).
    Devuelve (next_fid, fid de la hoja) o (next_fid, None) si no hay imagenes (todo igual que hoy)."""
    def _busca(nombre):
        for base in (os.path.join(d, "ui"), d):
            p = os.path.join(base, nombre)
            if os.path.isfile(p):
                return p
        return None
    general = _busca("hud.png")
    por_forma = [_busca("hud_%d.png" % (f + 1)) for f in range(8)]
    if general is None and not any(por_forma):
        return next_fid, None
    tpl = dn.get("hud_face")
    if not tpl:
        log("!! %s: cara de barra de vida del traje: el personaje no tiene hoja nativa (hud_face); se queda la de fabrica" % name)
        return next_fid, None
    template = cmn.entry(int(tpl))
    texs = azt_textures(template)
    nf = len(texs)
    if not 1 <= nf <= 8:
        raise ValueError("la hoja nativa %s no es un #AZT de caras (texturas %d)" % (tpl, nf))
    import model_render as mr  # noqa: PLC0415
    imgs, hechas = [], []
    for f in range(nf):
        p = (por_forma[f] if f < len(por_forma) else None) or general
        if p is None:
            imgs.append(azt_read(template, texs[f]))
            continue
        im = Image.open(p).convert("RGBA")
        if im.size == mr.HUD_CANVAS:
            imgs.append(np.array(im))
        else:
            imgs.append(mr.make_hud(None, art=im))
        hechas.append("%d:%s" % (f, os.path.basename(p)))
    write_entry(out_dir, "data_cmn.afs", next_fid, hud_bin(template, imgs), work)
    log("   %s: cara de barra de vida propia del traje (data_cmn %d, %d forma(s); %s)" % (name, next_fid, nf, ", ".join(hechas)))
    return next_fid + 1, next_fid


def build_trajes(trajes, cmn, out_dir, next_fid, work, toml, manifest, ojos_strips, ids=None, *, rueda_ar=False):
    """Trajes extra: un modelo por forma (en el orden de las formas del personaje). El
    runtime coloca cada uno donde lo busca el juego (incluidas las formas que son otro
    ID, como Goku SSJ4 = ID 91) y suma el traje al select."""
    extra_n = {}
    armadura_ar = None
    for name, d, c in trajes:
        privado_ar = name.casefold() == "ar_trunks20"
        if privado_ar and (armadura_ar is not None or type(c.get("personaje")) is not int or
                           c.get("personaje") != 8 or
                           c.get("enlazado") or c.get("receta") or "prenda" in c):
            log("!! %s: traje de campaña incompatible o repetido, omitido" % name)
            continue
        mod_char = isinstance(c.get("personaje"), str)    # personaje = "<carpeta del mod>": un port/mod como personaje propio
        if mod_char:
            cid = (ids or {}).get(c["personaje"])
            if cid is None:
                log("!! %s: traje para el personaje de mod %r, que no esta montado: omitido" % (name, c["personaje"]))
                continue
            try:
                pc = dict(toml_file(os.path.join(os.path.dirname(d), c["personaje"], "personaje.toml")).get("personaje", {}))
                dn = {"name": str(pc.get("nombre", c["personaje"])),
                      "costumes": max(1, len(pc.get("modelos", [])) // max(1, int(pc.get("modelos_por_traje", 1))))}
                # El traje de GHF necesita la hoja de cuatro caras del donante, como su personaje base.
                if c["personaje"] == "GHF" and pc.get("donante") == 4:
                    dn["hud_face"] = IDS[4].get("hud_face")
            except (OSError, ValueError, TypeError) as exc:
                log("!! %s: no leo el personaje.toml de %r (%s): omitido" % (name, c["personaje"], exc))
                continue
        else:
            cid = int(c.get("personaje", -1))
            if cid not in IDS or not IDS[cid].get("models"):
                log("!! %s: traje para el personaje %r, que no es del juego original: omitido "
                    "(los trajes extra solo van sobre personajes del juego o de mods por carpeta)" % (name, cid))
                continue
            dn = IDS[cid]
        if "prenda" in c and c.get("receta"):
            log("!! %s: no se mezclan receta CaC y prendas XV2: omitido" % name)
            continue
        if c.get("receta"):
            # CAC-09: traje de una receta del creador (sin arte): los bins se montan con el juego de quien lo abre
            try:
                rdir = os.path.join(os.path.dirname(os.path.abspath(__file__)), "cac")
                if rdir not in sys.path:
                    sys.path.insert(0, rdir)
                import recetas  # noqa: PLC0415
                if not recetas.montaje_vigente(d):
                    import subprocess  # noqa: PLC0415
                    cmd = [sys.executable, os.path.join(rdir, "recetas.py"), "--juego", os.path.dirname(os.path.dirname(d)), "--montar", d]
                    if subprocess.run(cmd, capture_output=True, timeout=900).returncode != 0:
                        log("!! %s: no se pudo montar la receta (ingame_ui/heroe_vista/recetas.json): traje omitido" % name)
                        continue
                    c = dict(toml_file(os.path.join(d, "traje.toml")).get("traje", {}))   # el traje.toml acaba de rehacerse
            except Exception as exc:  # noqa: BLE001 -- error del mod
                log("!! %s: receta no valida (%s): traje omitido" % (name, exc))
                continue
        files = c.get("modelos", [])
        if not files:
            log("!! %s: sin modelos" % name)
            continue
        # Preparar TODO el traje antes de publicar modelos o referencias TOML.
        preparados, cache = [], {}
        try:
            from contextlib import ExitStack
            with ExitStack() as pila:
                prendas = set()
                if "prenda" in c:
                    xv = import_traje_xv2()
                    prendas = xv.formas_receta(c, dn, IDS, DB.get("form_ids", {}))
                    fuente = pila.enter_context(xv.Fuente())
                for n_mod, rel in enumerate(files):
                    key, nat = preparar_forma_traje(c, d, files, n_mod, rel, cmn, work, name, cache,
                                                  (xv, fuente) if n_mod in prendas else None)
                    preparados.append((key, nat))
            if privado_ar and (len(preparados) != 3 or any(k is None for k, _ in preparados)
                               or preparados[0][0] == preparados[1][0] or preparados[1][0] != preparados[2][0]
                               or type(next_fid) is not int or not 0 < next_fid < (65534 if rueda_ar else 8191)):
                raise ValueError("se requieren dos modelos de campaña, base y transformado repetido")
        except Exception as exc:  # noqa: BLE001 -- error del mod, no fallo de escritura
            log("!! %s: traje omitido ANTES de publicar referencias (%s)" % (name, exc))
            continue
        fids, publicados = [], {}
        for key, nat in preparados:
            if key is None:
                fids.append(nat)
                continue
            if key not in publicados:
                # Si falla escribir, aborta TreePublish: nunca se publica un roster parcial.
                if privado_ar and os.path.isdir(os.path.join(d, "combate")) and os.path.isfile(swap_b3.base.XBCOMPRESS):
                    import ar_remate21
                    ar_remate21.escribir_lzx(out_dir, next_fid, cache[key], work, swap_b3.base.XBCOMPRESS)
                else:
                    write_entry(out_dir, "data_cmn.afs", next_fid, cache[key], work)
                publicados[key] = next_fid
                next_fid += 1
            fids.append(publicados[key])
        if privado_ar:
            # El puente de Another Road instala la tabla sólo durante el duelo.
            # No consumir un número de traje ni desviar enlaces de VS o de IW.
            armadura_ar = fids
            manifest.append("Another Road (id 8): traje privado, modelos por forma %s" % fids)
            log("+ " + manifest[-1])
            continue
        numero = dn.get("costumes", 1) + extra_n.get(cid, 0)     # numero del traje en el select (0 = el 1.o)
        extra_n[cid] = extra_n.get(cid, 0) + 1
        link = []
        enl = c.get("enlazado")
        if enl:
            # traje de epoca con golpes, capsulas y color propios: al combatir con este traje, el juego carga el
            # personaje del mod enlazado (src/ports_guard.cpp, peticion de la escena 25)
            tid = (ids or {}).get(enl)
            if tid is None:
                log("!! %s: enlazado = %r no es un personaje montado: traje sin enlace" % (name, enl))
            else:
                link = ["traje_enlazado = [%d, %d]" % (numero, tid)]
                log("   %s: traje %d de %s enlazado al personaje %d (%s)" % (name, numero + 1, dn["name"], tid, enl))
        ui = os.path.join(d, "ui")
        franja = franja_ojos(ui, name)
        ojos = ["ojos = [%s]" % ojos_marca(ojos_strips, franja)] if franja is not None else []
        ojos += ojos_variantes(ui, name, ojos_strips, trajes=False)
        cara = []
        try:
            next_fid, cara_fid = traje_hud(d, dn, cmn, out_dir, next_fid, work, name)
            if cara_fid is not None:
                cara = ["traje_cara = %d" % cara_fid]
        except Exception as exc:  # noqa: BLE001 -- error del mod: el traje sale como siempre, sin cara propia
            log("!! %s: cara de barra de vida del traje omitida (%s)" % (name, exc))
        toml += ["[[personaje]]", "# %s: traje extra (mod %s)" % (dn["name"], name), "id = %d" % cid,
                 "traje_formas = %s" % toml_list(fids),
                 "traje_nombre = %s" % json.dumps(str(c.get("nombre", ""))[:40], ensure_ascii=False)] + link + fisica_traje(c) + ojos + cara
        if c.get("premio_de"):   # traje que se gana en una historia What-If: bloqueado hasta completarla (src/roster_ext.cpp)
            toml.append("traje_premio = %s" % json.dumps(str(c["premio_de"])))
        toml.append("")
        manifest.append("%s (id %d): traje extra %s, modelos por forma %s"
                        % (dn["name"], cid, c.get("nombre", name), fids))
        log("+ " + manifest[-1])
    if armadura_ar is not None:
        toml += ["[ar_trunks20]", "modelos_ar = %s" % toml_list(armadura_ar), ""]
    return next_fid


def import_traje_xv2():
    for sub in ("xv2", "cac"):
        p = os.path.join(os.path.dirname(os.path.abspath(__file__)), sub)
        if p not in sys.path:
            sys.path.insert(0, p)
    import traje_xv2
    return traje_xv2


def preparar_forma_traje(c, d, files, n_mod, rel, cmn, work, name, cache, conversion=None):
    nat = rel if isinstance(rel, int) else (int(rel[6:]) if str(rel).startswith("juego:") else None)
    tono, regs = c.get("tono"), c.get("colores")
    if regs:
        regs = [{k: v for k, v in x.items() if k != "modelo"} for x in regs if x.get("modelo", n_mod) == n_mod] or None
    pint = (c.get("capa", []), c.get("forma", [])) if (c.get("capa") or c.get("forma")) and n_mod in c.get("pintura_modelos", range(len(files))) else None
    # pelo_formas = {"1": 417, ...}: el modelo del mod (archivo) en esa forma lleva el pelo de ese modelo NATIVO, que sustituye
    # al suyo (capa de pelo del creador, cac/vista_heroe.py): las formas SSJ de un traje de la comunidad sin meter pelo del juego
    pelo = (c.get("pelo_formas") or {}).get(str(n_mod)) if nat is None else None
    # [[traje.injerto]] (trajes_injerto.py): el modelo nativo de la forma vestido con prendas de otro modelo (del mod o del juego)
    inj = c.get("injerto") if (nat is not None and c.get("injerto") and n_mod in c.get("injerto_modelos", range(len(files)))) else None
    # [[traje.nativo]] (trajes_nativos.py, 29/11): piezas nativas de otros modelos del juego cosidas al modelo de la forma
    nativo = c.get("nativo") if nat is not None else None
    if nat is not None and tono is None and not regs and not pint and not conversion and not inj and not nativo:
        return None, nat
    key = (nat, str(rel), json.dumps([tono, regs, pint, pelo, inj, c.get("ocultar"), c.get("camiseta")] if inj else
                                     [tono, regs, pint, pelo] + ([nativo, n_mod] if nativo else []), sort_keys=True),
           bool(conversion))
    if key not in cache:
        import colores
        if nat is not None:
            hd = cmn.entry(nat)
            if regs:
                hd, _ = colores.recolor_regiones(hd, regs)
            elif tono is not None:
                hd, _ = colores.retint_modelo(hd, float(tono))
            if pint:
                import trajes_pintados
                hd = trajes_pintados.traje(hd, *pint)
            if inj:
                import trajes_injerto

                def fuente(f):
                    if str(f).startswith("juego:"):
                        return cmn.entry(int(str(f)[6:]))
                    with open(os.path.join(d, f), "rb") as fh:
                        return b3_ramps(to_hd(fh.read(), work), name)
                hd = trajes_injerto.vestir(hd, inj, fuente, c.get("ocultar", trajes_injerto.OCULTABLES), c.get("camiseta"))
                log("   %s: juego:%d vestido con %s" % (name, nat, ", ".join("%s de %s" % (x["parte"], x["fuente"]) for x in inj)))
            if nativo:
                import trajes_nativos  # noqa: PLC0415
                hd, hechas = trajes_nativos.aplicar(hd, nativo, cmn.entry, d, n_mod)
                if hechas:
                    log("   %s: juego:%d con piezas nativas: %s" % (name, nat, ", ".join(hechas)))
            if conversion:
                xv, fuente = conversion
                hd, detalle = xv.montar(hd, nat, c["prenda"], fuente)
                log("   %s: juego:%d, injerto XV2: %s" % (name, nat, detalle["ventanas"]))
        else:
            with open(os.path.join(d, rel), "rb") as modelo:
                hd = b3_ramps(to_hd(modelo.read(), work), name)
            if regs:
                hd, _ = colores.recolor_regiones(hd, regs)
            if pelo is not None:
                cac = os.path.join(os.path.dirname(os.path.abspath(__file__)), "cac")
                if cac not in sys.path:
                    sys.path.insert(0, cac)
                import vista_heroe  # noqa: PLC0415
                hd, r = vista_heroe.injertar_capas_b3(hd, [(int(pelo), "pelo", 1)], cmn, {"capa1": "%d:pelo" % int(pelo)})
                if not any(isinstance(x, dict) and x.get("parte") == "pelo" for x in r):
                    raise ValueError("pelo de la forma %d (juego:%s) no injertado: %s" % (n_mod, pelo, r))
                log("   %s: forma %d con el pelo nativo de juego:%s" % (name, n_mod, pelo))
        cache[key] = hd
    return key, None


# ---------------------------------------------------------------- construir
def source_mods(mods_dir):
    out = []
    for name in sorted(os.listdir(mods_dir)):
        d = os.path.join(mods_dir, name)
        f = os.path.join(d, "personaje.toml")
        if name == OUT_MOD or not os.path.isfile(f) or mod_off(mods_dir, name):
            continue
        try:
            doc = toml_file(f)
            cfg = dict(doc.get("personaje", {}))
        except (OSError, ValueError, TypeError) as exc:
            log("!! %s: personaje.toml no valido (%s): omitido" % (name, exc))
            continue
        if "biblioteca" in doc:   # El índice del perfil proporciona la carpeta de datos.
            if not os.environ.get("DBZ3_CATALOGO_PERSONAJES"):
                raise ValueError(f"{name} necesita el acceso con biblioteca local o desactivar su ficha.")
            continue
        cfg["_capsulas"] = doc.get("capsula", [])
        out.append((name, d, cfg))
    return out


FREE_NAMES = {22: "Guldo", 23: "Jeice", 24: "Burter", 25: "Zarbon", 26: "Dodoria", 31: "Androide 19"}


def slot_name(i):
    return FREE_NAMES.get(i, "extra %d" % (i - 43))


def assign_ids(srcs):
    """Plaza (ID libre) de cada mod fuente activo: primero las pedidas (en orden de
    carpeta; si dos piden la misma, gana la primera), luego la primera libre (antes las
    6 de los recortados, despues las 20 extra)."""
    free = ALL_IDS
    used, ids = set(), {}
    for name, _, c in srcs:
        if c.get("id") in free and c.get("id") not in used:
            ids[name] = c["id"]
            used.add(c["id"])
    for name, _, c in srcs:
        if name not in ids:
            ids[name] = next((i for i in free if i not in used), None)
            used.add(ids[name])
    return ids


# ---------------------------------------------------------------- reparto persistente de IDs
# mods/roster_ids.toml (fuera de _roster, que se regenera): carpeta -> ID de cada personaje nuevo
# y orden de los trajes extra. Reglas (INFORME R7/slots):
#  1. un mod ya apuntado conserva su ID aunque se anadan o quiten otros;
#  2. un `id` pedido en personaje.toml se respeta si nadie activo lo tiene (nunca desplaza a otro);
#  3. un mod nuevo toma el primer ID libre que no este reservado;
#  4. un mod desactivado o quitado RESERVA su ID (vuelve con el mismo). La reserva solo se libera
#     cuando no queda ningun ID libre: primero la de mods cuya carpeta ya no existe, luego la de
#     desactivados (con aviso). Sin archivo (primera vez) se toma el reparto del _roster actual.
IDS_FILE = "roster_ids.toml"
AVISOS_FILE = "roster_avisos.txt"
MAX_CELDAS = 24        # casillas nuevas de la rueda (src/roster_ext.h kMaxVirtualCells = 64 - 40)
# Mas personajes que casillas: los primeros FIJOS conservan ID y casilla y el resto van por paginas (L1/R1 en la rueda).
# Un ID >= LOGICO_BASE no es una fila del juego: el runtime lo presta a una plaza libre mientras su pagina esta activa
# (src/ids_registry.h). Los que necesitan un ID estable (Heroe sin celda, equipos) van siempre entre los fijos.
FIJOS = 14
LOGICO_BASE = 10000


def sin_plaza(n, c):
    """Absorciones de Bu: solo prestan sus archivos (src/fusion.cpp). Numero logico: ni gastan plaza ni cuentan en FIJOS."""
    return c.get("celda") is False and n.startswith(("bu_abs_", "nova_bu_"))


def ids_del_roster(mods_dir):
    """Migracion: carpeta -> ID del _roster ya montado (lineas '# Nombre (mod X)' + 'id = N')."""
    out, mod = {}, None
    try:
        lines = open(os.path.join(mods_dir, OUT_MOD, "roster.toml"), encoding="utf-8").read().splitlines()
    except OSError:
        return out
    for ln in lines:
        if ln.startswith("# ") and ln.endswith(")") and "(mod " in ln and "traje extra" not in ln:
            mod = ln[ln.rindex("(mod ") + 5:-1]
        elif mod and ln.startswith("id = "):
            out.setdefault(mod, int(ln[5:]))
            mod = None
    return out


def plan_ids_paginas(srcs, mapa, trajes):
    """Mas personajes que casillas (ver FIJOS): mismos 3 retornos que plan_ids. Quien tiene ID y cabe lo conserva."""
    log("%d personajes: mas que casillas (%d): los que pasan de %d van por paginas (L1/R1 en la rueda)" % (
        len(srcs), MAX_CELDAS, FIJOS))
    orden = sorted(srcs, key=lambda s: (s[2].get("celda") is not False and not s[2].get("equipo"),
                                        s[0] not in mapa or mapa[s[0]] not in ALL_IDS))
    ids, usados, fijos = {}, set(), 0
    # Quien ya tiene plaza la conserva SIEMPRE, por muchos ocultos que lleguen. Solo la primera vez que se pasa a paginas
    # (ningun logico en el mapa) los que exceden FIJOS dejan la suya: sin eso no quedaria ninguna para prestar.
    en_paginas = any(v >= LOGICO_BASE for v in mapa.values())
    for n, _, c in orden if en_paginas else ():
        i = mapa.get(n)
        if i in ALL_IDS and i not in usados:
            ids[n] = i
            usados.add(i)
            fijos += n != "heroe_propio" and not sin_plaza(n, c)
    # Las listas Custom, los favoritos y el online guardan el ID: crear el Heroe no puede correr a los demas.
    # No toma un ID ya repartido, el Heroe no gasta sitio de FIJOS y un ID logico no vuelve a ser fisico.
    ocupados = {i for i in mapa.values() if i in ALL_IDS}
    activos = {mapa.get(n) for n, _, _ in srcs}
    for n, _, c in orden:
        i = mapa.get(n)
        necesita = n == "heroe_propio" or c.get("equipo")
        if n in ids or sin_plaza(n, c) or (not necesita and (fijos >= FIJOS or (i or 0) >= LOGICO_BASE)):
            continue
        if i not in ALL_IDS or i in usados:
            i = next((x for x in ALL_IDS if x not in usados | ocupados), None)
            if i is None and necesita:   # solo a un mod ausente
                i = next((x for x in ALL_IDS if x not in usados | activos), None)
        if i is not None:
            ids[n] = i
            usados.add(i)
            fijos += n != "heroe_propio"
    logicos = {v for v in mapa.values() if v >= LOGICO_BASE}
    siguiente = max(logicos, default=LOGICO_BASE - 1) + 1
    for n, _, _ in orden:
        if n in ids:
            continue
        i = mapa.get(n, 0)
        if i < LOGICO_BASE:
            i, siguiente = siguiente, siguiente + 1
        ids[n] = i
    nuevo = dict(mapa)
    nuevo.update(ids)
    return ids, nuevo, trajes


def rueda_ampliada(mods_dir):
    try:
        return toml_file(os.path.join(os.path.dirname(os.path.abspath(mods_dir)),
                                      'dbz3_user.toml')).get('dbz3_rueda_sin_topes') is True
    except (OSError, ValueError):
        return False


def plan_rueda(srcs, mapa, trajes):
    """Reservar espacio para los dos equipos. Un lógico no vuelve a ser físico al quitar otros mods."""
    heroes = {n for n, d, c in srcs if c.get('escenas_heroes') or os.path.isfile(os.path.join(d, 'moveset', 'heroes.sdb'))}
    miembros = {i for _, _, c in srcs for i in (c.get('equipo') or []) if i in ALL_IDS}
    grandes = len(srcs) > MAX_CELDAS or len(heroes) > 20 or any(mapa.get(n, 0) >= LOGICO_BASE for n, _, _ in srcs)
    # Con mas de 24 dejar como minimo 14 bancos de voz disponibles (10 anclados + 4 visibles).
    fijos = 6 if grandes else MAX_CELDAS
    def requiere_fila(c, i):
        # La voz de la definitiva de este port lleva el ID fisico en un argumento s8 del guion.
        return ((c.get('celda') is False and (i or 0) < LOGICO_BASE) or i in miembros or
                (c.get('origen_fuente') == 'iw' and c.get('origen_clave') == 'c:super baby vegeta 2'))

    def prioridad(fila):
        n, _, c = fila
        i = mapa.get(n, c.get('id'))
        return (n not in mapa, not requiere_fila(c, i), n not in heroes if not grandes else n in heroes,
                i not in ALL_IDS)

    ids, usados = {}, set()
    reservas = {i for i in mapa.values() if i in ALL_IDS}
    reservados = {i for i in mapa.values() if LOGICO_BASE <= i <= 0x7fffffff}
    reservados.update(c['id'] for _, _, c in srcs if isinstance(c.get('id'), int) and c['id'] >= LOGICO_BASE)
    siguiente = LOGICO_BASE
    for n, _, c in sorted(srcs, key=prioridad):
        anterior = mapa.get(n, c.get('id'))
        estable = requiere_fila(c, anterior) and not sin_plaza(n, c)
        i = None
        if n in mapa and anterior in ALL_IDS and anterior not in usados:
            i = anterior        # un numero ya repartido no se mueve: listas Custom, favoritos y online lo guardan
        elif not estable and isinstance(anterior, int) and LOGICO_BASE <= anterior <= 0x7fffffff and anterior not in usados:
            i = anterior
        elif not sin_plaza(n, c) and (len(usados.intersection(ALL_IDS)) < fijos or (estable and len(usados.intersection(ALL_IDS)) < 16)):
            libres = [x for x in ALL_IDS if x not in usados and (n not in heroes or x >= 44)]
            if anterior in libres:
                i = anterior
            elif libres:
                i = next((x for x in libres if x not in reservas), libres[0] if estable else None)
        if i is None:
            while siguiente in reservados:
                siguiente += 1
            if siguiente > 0x7fffffff:
                raise ValueError('Revisar IDs fuera de rango en roster_ids.toml')
            i, siguiente = siguiente, siguiente + 1
        usados.add(i)
        ids[n] = i
    return ids, {**mapa, **ids}, trajes


def inicio_cmn_rueda(mods_dir):
    """Los mapas y los personajes crecen en el mismo AFS. Saltar sus entradas en ambas regiones."""
    ultimo = -1
    for mod in os.scandir(mods_dir):
        if mod.name == OUT_MOD or not mod.is_dir() or mod_off(mods_dir, mod.name):
            continue
        for region in ('us', 'eu'):
            d = os.path.join(mod.path, region, 'data_cmn.afs')
            if os.path.isdir(d):
                for nombre in os.listdir(d):
                    if nombre.isascii() and nombre.isdecimal() and int(nombre) < 0xffff:
                        ultimo = max(ultimo, int(nombre))
    return ultimo + 1


def plan_ids(mods_dir, srcs):
    """(ids {carpeta activa: ID o None}, mapa nuevo {carpeta: ID} en orden de llegada, orden de trajes)."""
    path = os.path.join(mods_dir, IDS_FILE)
    doc = None
    if os.path.isfile(path):
        try:
            doc = toml_file(path)
        except (OSError, ValueError) as exc:
            log("aviso: %s no valido (%s): se rehace desde el _roster actual" % (IDS_FILE, exc))
    if doc is None:
        mapa = ids_del_roster(mods_dir)
        trajes = {}
    else:
        mapa = {str(k): v for k, v in doc.get("ids", {}).items() if isinstance(v, int)}
        trajes = {str(k): v for k, v in doc.get("trajes", {}).items() if isinstance(v, int)}
    activos = [n for n, _, _ in srcs]
    if rueda_ampliada(mods_dir):
        return plan_rueda(srcs, mapa, trajes)
    if len(activos) > MAX_CELDAS or any(i >= LOGICO_BASE for i in mapa.values()):   # quitar mods tampoco los mueve
        return plan_ids_paginas(srcs, mapa, trajes)
    mapa = {k: v for k, v in mapa.items() if v in ALL_IDS}
    req = {n: c.get("id") for n, _, c in srcs if c.get("id") in ALL_IDS}
    ids, dueno = {}, {}
    for n in sorted(activos, key=lambda n: list(mapa).index(n) if n in mapa else len(mapa)):
        i = mapa.get(n)                                  # 1. su ID de siempre
        if i is not None and req.get(n, i) == i and i not in dueno:
            ids[n], dueno[i] = i, n
    for n in activos:                                    # 2. ID pedido por el mod
        r = req.get(n)
        if n in ids or r is None:
            continue
        if r in dueno:
            log("!! %s: pide el ID %d, que ya usa %s: se le da otro libre" % (n, r, dueno[r]))
        else:
            ids[n], dueno[r] = r, n
    reserva = {i: n for n, i in mapa.items() if n not in activos and i not in dueno}
    for n in sorted(activos, key=lambda n: n not in mapa):   # 3. su ID o el primer libre; 4. reservas
        if n in ids:
            continue
        i = mapa.get(n)
        if i is None or i in dueno:
            i = next((i for i in ALL_IDS if i not in dueno and i not in reserva), None)
        if i is None and reserva and len(dueno) < MAX_CELDAS:   # sin casilla no vale la pena liberar
            i = min(reserva, key=lambda i: (os.path.isdir(os.path.join(mods_dir, reserva[i])) or
                                            os.path.isdir(os.path.join(mods_dir, reserva[i] + ".disabled")), i))
            log("   %s: ID %d liberado de %s (quitado o desactivado) por falta de IDs" % (n, i, reserva[i]))
            del mapa[reserva.pop(i)]
        if i is None:
            log("!! %s: no quedan plazas (maximo %d personajes nuevos a la vez; los mods quitados o "
                "desactivados guardan la suya): desactiva otro personaje para jugar con este" % (n, MAX_CELDAS))
            ids[n] = None
            continue
        ids[n], dueno[i] = i, n
    nuevo = {k: (ids[k] if ids.get(k) is not None else v) for k, v in mapa.items()
             if ids.get(k) is not None or (k not in ids and v not in dueno)}
    for n in activos:
        if ids[n] is not None and n not in nuevo:
            nuevo[n] = ids[n]
    # rueda: 24 casillas nuevas; si hay mas, se quedan fuera los ultimos en llegar
    con_id = [n for n in nuevo if ids.get(n) is not None]
    for n in con_id[MAX_CELDAS:]:
        log("!! %s: no cabe en la rueda del select (maximo %d personajes nuevos a la vez): "
            "desactiva otro personaje para jugar con este" % (n, MAX_CELDAS))
        ids[n] = None
    return ids, nuevo, trajes


def ordenar_trajes(trajes, orden):
    """Trajes extra en orden de llegada (antes alfabetico: un mod nuevo movia el numero de los otros)."""
    orden = dict(orden)
    for name, _, _ in sorted(trajes, key=lambda t: t[0]):
        if name not in orden:
            orden[name] = max(orden.values(), default=0) + 1
    return sorted(trajes, key=lambda t: (orden[t[0]], t[0])), orden


# S7-09: capsulas que solo cambiaron de nombre: conservan su numero, que es lo que guarda la partida.
CAPSULAS_ALIAS = {
    "fab_bgn_127|especial|Energy Shot": "fab_bgn_127|especial|Ki Shot",
    "fab_hoi_152|especial|Dark Rush": "fab_hoi_152|especial|Dark Blast",
    "fab_ner_190|especial|Namekian Rush": "fab_ner_190|especial|Namekian Blast",
    "sdbh_gohan_xeno|especial|Unrelenting Barrage": "sdbh_gohan_xeno|especial|Masenko",
    "sdbh_hit|especial|Ultimate Time Skip": "sdbh_hit|especial|Zekku",
    "sdbh_pikkon|especial|Hyper Tornado": "sdbh_pikkon|especial|Thunder Flash",
    "sdbh_piccolo_daimaku|especial|Light Grenade": "sdbh_piccolo_daimaku|especial|Destructive Wave",
    "sdbh_jiren|definitiva|Meteor Impact a plena potencia": "sdbh_jiren|definitiva|Meteor Impact",
    "sdbh_v2_cooler_metal|transformacion|Forma 3": "sdbh_v2_cooler_metal|transformacion|Meta-Cooler",
    "sdbh_v2_golden_freezer|transformacion|Forma 6": "sdbh_v2_golden_freezer|transformacion|Mecha Frieza",
    "sdbh_piccolo_daimaku|transformacion|Demon King Piccolo": "sdbh_piccolo_daimaku|transformacion|Youth Restored",
    "sdbh_towa|transformacion|Towa": "sdbh_towa|transformacion|Dark Towa",
    "sdbh_towa|transformacion|Towa#2": "sdbh_towa|transformacion|Demon Goddess Towa",
    "sdbh_demigra|transformacion|Demigra": "sdbh_demigra|transformacion|Demon God Demigra",
    "sdbh_broly_super|transformacion|Base": "sdbh_broly_super|transformacion|Super Saiyan",
    "sdbh_a21|transformacion|Android 21": "sdbh_a21|transformacion|Android 21 (Transformed)",
    "sdbh_goku_xeno_gko|especial|TELEPO KAME": "sdbh_goku_xeno_gko|especial|Instant Transmission Kamehameha",
    "sdbh_goku_xeno_gko|especial|TELE 10KAME": "sdbh_goku_xeno_gko|especial|Super Dragon Fist",
    "GJR|especial|Impacto oscuro": "GJR|especial|Dark Impact",
    "GJR|especial|Danza oscura": "GJR|especial|Darkness Dance",
    "GJR|definitiva|Zona muerta": "GJR|definitiva|Dead Zone",
    "GJR|definitiva|Zona muerta#2": "GJR|definitiva|Dead Zone#2",
}


def capsulas_del_roster(mods_dir):
    """Migracion: "carpeta|tipo|nombre" -> ID de capsula del _roster ya montado (el tipo sale de su registro)."""
    try:
        with open(os.path.join(mods_dir, OUT_MOD, "roster.toml"), encoding="utf-8") as f:
            lines = f.read().splitlines()
    except OSError:
        return {}
    dueno, caps, mod, nombre, nid = {}, {}, None, None, None
    for ln in lines:
        if ln.startswith("# "):
            nombre = ln[2:].strip()
            if ln.endswith(")") and "(mod " in ln:
                mod = ln[ln.rindex("(mod ") + 5:-1]
        elif ln.startswith("capsulas = ["):
            for i in ln[12:-1].split(","):
                if i.strip().isdigit():
                    dueno.setdefault(int(i), mod)
        elif ln.startswith("id = "):
            nid = int(ln[5:])
        elif ln.startswith('registro = "') and nid in dueno:
            r = bytes.fromhex(ln[12:-1])
            tipo = "definitiva" if r[20] == 0x45 else "transformacion" if r[20] == 0 else "especial"
            clave, base, k = "%s|%s|%s" % (dueno[nid], tipo, nombre), "%s|%s|%s" % (dueno[nid], tipo, nombre), 2
            while clave in caps:
                clave, k = "%s#%d" % (base, k), k + 1
            caps[clave] = nid
    return caps


def capsulas_fijas(mods_dir):
    """[capsulas] de roster_ids.toml: "carpeta|tipo|nombre" -> ID de capsula (peticion d)."""
    try:
        doc = toml_file(os.path.join(mods_dir, IDS_FILE))
    except (OSError, ValueError):
        doc = {}
    caps = {str(k): v for k, v in doc.get("capsulas", {}).items() if isinstance(v, int)} or capsulas_del_roster(mods_dir)
    for viejo, nuevo in CAPSULAS_ALIAS.items():
        if viejo in caps and nuevo not in caps:
            caps[nuevo] = caps.pop(viejo)
    return caps


def guardar_reparto(mods_dir, mapa, orden, caps=None):
    if caps is None:    # quien no las trae no las borra: la partida guarda las capsulas por este numero
        caps = capsulas_fijas(mods_dir)
    txt = "\n".join(["# GENERADO por roster_build.py: ID fijo de cada personaje nuevo y orden de los trajes extra.",
                     "# No cambia al anadir o quitar mods (un mod quitado reserva su ID). Editar a mano solo",
                     "# para mover a alguien a proposito (con una copia de la partida guardada).",
                     "version = 1", "", "[ids]"] +
                    ["%s = %d" % (json.dumps(k), v) for k, v in mapa.items()] + ["", "[trajes]"] +
                    ["%s = %d" % (json.dumps(k), v) for k, v in orden.items()] +
                    (["", "[capsulas]"] + ["%s = %d" % (json.dumps(k), v) for k, v in caps.items()] if caps else [])) + "\n"
    path = os.path.join(mods_dir, IDS_FILE)
    try:
        if open(path, encoding="utf-8").read() == txt:
            return
    except OSError:
        pass
    with open(path + ".tmp", "w", encoding="utf-8") as f:
        f.write(txt)
    os.replace(path + ".tmp", path)


def guardar_avisos(mods_dir):
    """mods/roster_avisos.txt: 'carpeta<TAB>texto' (src/mods.cpp lo ensena como problema del mod)."""
    with open(os.path.join(mods_dir, AVISOS_FILE), "w", encoding="utf-8") as f:
        f.write("".join("%s\t%s\n" % a for a in dict.fromkeys(AVISOS)))


def all_source_mods(mods_dir):
    """Todos los mods fuente (activos o no): [(carpeta, ruta, cfg, activo)]."""
    out = []
    for name in sorted(os.listdir(mods_dir)):
        d = os.path.join(mods_dir, name)
        f = os.path.join(d, "personaje.toml")
        if name == OUT_MOD or name.startswith(".") or not os.path.isfile(f):
            continue
        try:
            cfg = toml_file(f).get("personaje", {})
        except (OSError, tomllib.TOMLDecodeError):
            cfg = {}
        out.append((name, d, cfg, not mod_off(mods_dir, name)))
    return out


def status(a):
    """Estado de las plazas (IDs libres): libre / ocupada por que mod (JSON)."""
    mods = a.mods or default_mods()
    allm = all_source_mods(mods)
    import contextlib  # noqa: PLC0415
    import io  # noqa: PLC0415
    with contextlib.redirect_stdout(io.StringIO()):    # sus avisos no van en la salida JSON
        ids, mapa, _ = plan_ids(mods, [(n, d, c) for n, d, c, on in allm if on])   # = construir
    by_id = {v: k for k, v in mapa.items()}           # reservadas (mod quitado o desactivado) tambien
    by_id.update({v: k for k, v in ids.items() if v is not None})
    names = {n: c.get("nombre", n) for n, _, c, _ in allm}
    out = {"max": len(ALL_IDS), "plazas": [], "personajes": []}
    for i in ALL_IDS:
        m = by_id.get(i)
        out["plazas"].append({"id": i, "original": slot_name(i), "estado": ("ocupada" if ids.get(m) == i else "reservada") if m else "libre",
                              "mod": m or "", "nombre": names.get(m, "") if m else ""})
    for n, _, c, on in allm:
        req = c.get("id")
        got = ids.get(n) if on else None
        out["personajes"].append({"mod": n, "nombre": c.get("nombre", n), "activo": on,
                                  "id_pedido": req if isinstance(req, int) else None, "id": got,
                                  "conflicto": bool(on and isinstance(req, int) and got != req),
                                  "sin_plaza": bool(on and got is None)})
    txt = json.dumps(out, ensure_ascii=False, indent=1)
    if a.json:
        print(txt)
    else:
        for p in out["plazas"]:
            log("plaza %2d (%s): %s" % (p["id"], p["original"],
                                        "%s por %s (%s)" % (p["estado"], p["mod"], p["nombre"]) if p["mod"] else "libre"))
        for p in out["personajes"]:
            if p["conflicto"] or p["sin_plaza"]:
                log("!! %s pide la plaza %s: %s" % (p["mod"], p["id_pedido"],
                                                     "sin plaza libre" if p["sin_plaza"] else "ocupada; usa %s" % p["id"]))
    return 0


def set_toml_keys(path, values):
    """Escribe/actualiza claves `k = v` en la seccion [personaje] (v ya en sintaxis TOML;
    None borra la clave)."""
    original = open(path, encoding="utf-8").read()
    lines = original.splitlines()
    sec, end = None, len(lines)
    for i, ln in enumerate(lines):
        s = ln.strip()
        if s.startswith("["):
            if s == "[personaje]":
                sec = i
            elif sec is not None and end == len(lines):
                end = i
    if sec is None:
        lines.insert(0, "[personaje]")
        sec, end = 0, end + 1
    for k, v in values.items():
        hit = None
        for i in range(sec + 1, end):
            if lines[i].split("=")[0].strip() == k:
                hit = i
                break
        if v is None:
            if hit is not None:
                del lines[hit]
                end -= 1
        elif hit is not None:
            lines[hit] = "%s = %s" % (k, v)
        else:
            lines.insert(end, "%s = %s" % (k, v))
            end += 1
    text = "\n".join(lines) + "\n"
    if text == original:
        return
    # copia del anterior en mods_respaldo (son ajustes del usuario: nunca se pierden)
    mod_dir = os.path.dirname(os.path.abspath(path))
    bak_dir = os.path.join(os.path.dirname(os.path.dirname(mod_dir)), "mods_respaldo")
    os.makedirs(bak_dir, exist_ok=True)
    import uuid  # noqa: PLC0415
    shutil.copyfile(path, os.path.join(bak_dir, "%s_%s_%s_%s" % (
        os.path.basename(mod_dir), time.strftime("%Y%m%d_%H%M%S"), uuid.uuid4().hex[:8], os.path.basename(path))))
    open(path, "w", encoding="utf-8").write(text)


def write_rgba(path, img):
    """Imagen cruda para el launcher: u32 ancho, u32 alto (LE) + RGBA8."""
    h, w = img.shape[:2]
    with open(path, "wb") as f:
        f.write(struct.pack("<II", w, h))
        f.write(np.ascontiguousarray(img[..., :4], dtype=np.uint8).tobytes())


class VistaError(RuntimeError):
    """Vista previa fallida, con un mensaje claro (main lo deja como ultima linea, sin traceback suelto)."""


def preview(a):
    """Vista previa de icono, rotulo y retratos de un mod fuente (sin construir nada)
    en <mod>/ui/_vista/ (PNG + .rgba). --guardar escribe los ajustes en personaje.toml."""
    mods = a.mods or default_mods()
    d = os.path.join(mods, a.mod)
    tf = os.path.join(d, "personaje.toml")
    c = toml_file(tf).get("personaje", {})
    edits = {}
    ui = os.path.join(d, "ui")
    os.makedirs(ui, exist_ok=True)
    # importar arte propio (lo copia a ui/ y cambia la fuente de esa imagen)
    for src, dst, key, val in ((a.cara, "cara.png", "icono_fuente", "imagen"),
                               (a.icono, "icono.png", "icono_fuente", "terminado"),
                               (a.retrato, "retrato.png", "retrato_fuente", "imagen")):
        if src:
            Image.open(src).convert("RGBA").save(os.path.join(ui, dst))
            setattr(a, key, getattr(a, key) or val)
    if getattr(a, "imagenes", None):     # originales del port / modelo 3D (estilo B3)
        orig = original_sources(ui) if a.imagenes == "originales" else None
        if a.imagenes == "originales" and orig is None:
            raise SystemExit("el mod no trae imagenes originales en ui/")
        a.icono_fuente, a.retrato_fuente = orig or ("modelo", "modelo")
    for key, val in (("icono_fuente", a.icono_fuente), ("retrato_fuente", a.retrato_fuente)):
        if val:
            c[key] = val
            edits[key] = '"%s"' % val
    for key, val in (("icono_ajuste", a.icono_ajuste), ("retrato_ajuste", a.retrato_ajuste)):
        if val:
            v = [float(x) for x in val.split(",")]
            c[key] = v
            edits[key] = toml_list(v)
    if a.id is not None:
        c["id"] = a.id
        edits["id"] = str(a.id) if a.id in ALL_IDS else None
    if a.nombre:
        c["nombre"] = a.nombre
        edits["nombre"] = '"%s"' % a.nombre.replace('"', "")
    if a.despues_de is not None:
        edits["despues_de"] = str(a.despues_de) if a.despues_de >= 0 else None
    if a.guardar and edits:
        set_toml_keys(tf, edits)
    work = work_dir("roster_v_")
    try:
        return _preview(a, c, d, ui, work)
    except swap_b3.NoGameData as e:      # sin el data_cmn.afs bueno (el icono y el rotulo ya estan hechos)
        raise VistaError(str(e)) from None
    except Exception as e:  # noqa: BLE001  (el detalle en el registro y una ultima linea clara)
        import traceback  # noqa: PLC0415
        traceback.print_exc()
        raise VistaError("ERROR: vista previa: %s: %s" % (type(e).__name__, e)) from None
    finally:
        shutil.rmtree(work, ignore_errors=True)


def _preview(a, c, d, ui, work):
    """Cuerpo de preview() (con la carpeta temporal ya creada)."""
    # sin los datos del juego (data_cmn.afs) no hay plantillas de retrato ni accesorios nativos,
    # pero el icono y el rotulo salen igual; los retratos dan el mensaje claro de swap_b3.
    missing = None
    try:
        cmn = Afs(os.path.join(a.us or default_us(), "data_cmn.afs"), work)
    except swap_b3.NoGameData as e:
        cmn, missing = None, e
        if a.solo == "icono":
            log("aviso: %s" % str(e).replace("ERROR: ", "", 1))
    dn = IDS[int(c.get("donante", 21))]
    tpl_fids = DB["data_cmn_portrait_by_slot"][dn["slot"] if dn["slot"] < 39 else 21]
    tpls = [cmn.entry(tpl_fids[v] & 0xFFFF) for v in (0, 1)] if cmn else None
    fetch = cmn.entry if cmn else None
    files = c.get("modelos", [])
    out = os.path.join(ui, "_vista")
    os.makedirs(out, exist_ok=True)
    hd = None
    if files:   # cache del modelo convertido (la conversion PS2->HD es lo mas lento)
        src = os.path.join(d, files[0])
        st = os.stat(src)
        key = "%s|%d|%d|rampas5" % (files[0], st.st_size, int(st.st_mtime))   # rampas3: B2 y SDBH con sombra
        cache, ckey = os.path.join(out, ".modelo_hd.bin"), os.path.join(out, ".modelo_hd.key")
        if os.path.exists(cache) and os.path.exists(ckey) and open(ckey, encoding="utf-8").read() == key:
            hd = open(cache, "rb").read()
        else:
            hd = b3_ramps(to_hd(open(src, "rb").read(), work), a.mod, c)
            # H8 24/10: caché con .tmp + os.replace (si se corta a mitad no queda un .bin roto)
            open(cache + ".tmp", "wb").write(hd)
            os.replace(cache + ".tmp", cache)
            open(ckey + ".tmp", "w", encoding="utf-8").write(key)
            os.replace(ckey + ".tmp", ckey)
    want = ("icono", "retrato") if not a.solo else (a.solo,)
    if tpls is None:
        want = tuple(w for w in want if w != "retrato")
    size = portrait_size(tpls[0]) if tpls else (0, 0)
    ic, pors, notes = select_images(c, ui, hd, size, want, fetch)
    imgs = {"rotulo": np.array(make_name(c.get("nombre", a.mod), 48, 504))}
    if "icono" in want:
        imgs["icono"] = ic
    cw, ch = size
    for v in ((0, 1) if "retrato" in want else ()):
        ready = os.path.join(ui, "retrato_p%d.png" % (v + 1))
        raw = portrait_ready(tpls[v], Image.open(ready)) if pors[v] is None else portrait_bin(tpls[v], pors[v])
        o = struct.unpack(">I", raw[0x20:0x24])[0]
        e = struct.unpack(">3I2H2H7I", raw[o:o + 0x30])
        blob = bytes(raw[e[7]:e[7] + e[8]])
        full = _dds_rgba(blob)
        if full is None:
            full = np.array(Image.open(io.BytesIO(blob)).convert("RGBA"))
        imgs["retrato_p%d" % (v + 1)] = full[:ch, :cw]
    if not a.solo and (hd is not None or os.path.exists(os.path.join(ui, "hud.png"))):
        try:                  # cara de la barra de vida (forma base)
            imgs["hud"] = hud_images(c, ui, [hd], fetch)[0][:mr_hud_h(), :mr_hud_w()]
        except Exception as e:  # noqa: BLE001
            notes.append("cara de la barra de vida: %s" % e)
    for k_, img in imgs.items():
        Image.fromarray(img).save(os.path.join(out, k_ + ".png"))
        write_rgba(os.path.join(out, k_ + ".rgba"), img)
    for n_ in notes:
        log("aviso: " + n_)
    log("vista previa -> %s" % out)
    if missing is not None and a.solo != "icono":
        raise missing           # icono y rotulo hechos; los retratos necesitan el juego
    return 0


def inputs_hash(srcs):
    h = hashlib.sha1(("v%d" % VERSION).encode())
    h.update(open(os.path.join(HERE, "roster_db.json"), "rb").read())
    h.update(open(os.path.abspath(__file__), "rb").read())
    h.update(open(os.path.join(HERE, "ojos_capsulas.py"), "rb").read())
    h.update(open(os.path.join(HERE, "model_render.py"), "rb").read())
    h.update(open(os.path.join(HERE, "voces.py"), "rb").read())
    h.update(open(os.path.join(HERE, "gritos.py"), "rb").read())
    h.update(open(os.path.join(HERE, "capsulas.py"), "rb").read())
    for extra in (os.path.join(HERE, "ghf_compat.py"), os.path.join(HERE, "colores.py"), os.path.join(ROOT, "awo_tools", "altura.py"),
                  os.path.join(ROOT, "awo_tools", "pies.py"), os.path.join(ROOT, "awo_tools", "rampas.py")):
        if os.path.isfile(extra):        # tambien cambian el resultado (efectos, pies al suelo)
            h.update(open(extra, "rb").read())
    for name, d, _ in srcs:
        for base, _, files in sorted(os.walk(d)):
            if "_vista" in os.path.relpath(base, d).split(os.sep):
                continue              # vistas previas: no cambian el mod generado
            for fn in sorted(files):
                p = os.path.join(base, fn)
                st = os.stat(p)
                h.update(("%s|%d|%d" % (os.path.relpath(p, d), st.st_size, int(st.st_mtime))).encode())
    return h.hexdigest()


def toml_list(v):
    return "[" + ", ".join(("%.4g" % x) if isinstance(x, float) else str(x) for x in v) + "]"


# ---------------------------------------------------------------- capsulas
# [[capsula]] en personaje.toml (opcional; sin ninguna, el personaje usa las del donante):
#   nombre = "Hell Gate"      # texto en combate y en los menus
#   tipo = "especial"         # especial | definitiva | transformacion
#   forma = 1                 # (transformacion) forma a la que lleva: 1 = la primera
#   ki = 4                    # (transformacion) barras EXIGIDAS, 0..7 (no se gastan; por defecto
#                             # las de la capsula nativa del donante para esa forma, si no 5).
#                             # Cada transformacion exige la anterior de la lista (SSJ2 pide SSJ)
#   equipada = true           # entra en su lista por defecto ("Original"), maximo 7
#   reemplaza = 0x8D          # opcional: capsula del donante que sustituye en su moveset
#   descripcion = "..."       # opcional: panel de descripcion de "Edit Skills" (tambien
#   botones = "..."           #   quien / nota); sin ellos se escribe al estilo de las nativas
# Un port de Infinite World (BCM sin modo hiper) se adapta a la mecanica de B3: su
# "aura burst" pasa a ser el modo hiper (LT/L2: Dragon Rush y definitivos) y sus
# especiales/definitivos se ligan, en orden, a sus capsulas de tipo especial/definitiva.
CAP_TEMPLATES = {"especial": 13, "definitiva": 10, "transformacion": 140}
EVERYONE = 0xFFFFFFFFFFF      # objetos comunes: bits de los IDs 0..43
DEFINITIVA_BASE_CAC = {
    11: (62, 'Special Beam Cannon', 0x04, 40, '3db5841538cfa7cecbb2c6373ab4532901e884e88b38e685aa5642ea6488f173'),
    27: (102, 'Death Ball', 0x38, 50, '19c5ed722239e8c268e82963d3b0cb077d89f911d09d6ade74f21df3cbee28f7'),
    38: (136, 'Supernova', 0x06, 50, 'c044cd1fd1b8aef1e50dec1364a2f44927f186ffa05bc9b38ccd20364d6abec6'),
}


def spx_definitiva_base_cac(cam, capsula, nueva):
    """Publicar el prólogo de la ranura 0 con el ID nuevo y su subrutina nativa."""
    k, off, tam = next((k, o, s) for k, (o, s, _, _) in enumerate(capsulas.amb_children(cam))
                      if s and cam[o:o + 4] == b'#SPX')
    spx = bytearray(cam[off:off + tam])
    base, = struct.unpack_from('<I', spx, 20)
    ranura, = struct.unpack_from('<I', spx, 32)
    inicio = base + ranura
    anterior = bytes((8, 16, capsula)) if capsula < 128 else struct.pack('<BBH', 8, 32, capsula)
    p = inicio + len(anterior)
    sufijo = spx[p:p + 21]
    if (spx[inicio:p] != anterior or sufijo[:2] != b'\x08\x20' or sufijo[4:9] != b'\x08\x10\x00\x01\x30'
            or sufijo[13:] != b'\x02\x73\x02\x12\x10\x0c\x0b\x76'):
        raise ValueError('Prólogo de definitiva de CaC desconocido')
    struct.pack_into('<I', spx, 32, len(spx) - base)
    literal = struct.pack('<BBH', 8, 32, nueva) if nueva < 32768 else struct.pack('<BBI', 8, 48, nueva)
    spx += literal + sufijo
    return capsulas.amb_rebuild(cam, {k: bytes(spx)})


class Capsules:
    """IDs nuevos (596+), registros del catalogo, bancos de nombres y lineas de roster.toml."""

    def __init__(self, usi, cmn=None, fijas=None, sin_tope=False, rueda=False, dispersas=()):
        self.usi = usi
        self.cmn = cmn
        self.recs = capsulas.skc_records(usi.entry(capsulas.SKC_ENTRY))
        self.next_id = len(self.recs)   # primera ID nueva (clean_custom_lists)
        # SLOTS_PJ-06: mas alla de las 1388 de siempre (requiere dbz3_capsulas_sin_tope en el juego)
        self.sin_tope = bool(sin_tope or rueda)
        # peticion d: ID fija por capsula ("carpeta|tipo|nombre" -> ID, en roster_ids.toml [capsulas]); una capsula
        # conserva su ID aunque se anadan o quiten otros personajes (la partida guarda inventario y listas Custom por ID)
        self.limite = 0xffff if rueda else (capsulas.ID_MAX_SIN_TOPE if sin_tope else capsulas.ID_MAX_NUEVA)
        self.dispersas = set(dispersas)   # numero fijo en el exe (Prilin): si otra capsula ya lo tenia, ella cambia
        self.fijas = {k: v for k, v in (fijas or {}).items()
                      if isinstance(v, int) and self.next_id <= v < self.limite and v not in capsulas.UNIFICADAS
                      and v not in self.dispersas}
        reservas = set(self.fijas.values())
        self._libres = (i for i in range(self.next_id, self.limite)
                        if i not in capsulas.UNIFICADAS and i not in reservas and i not in self.dispersas
                        and i not in self.usadas)
        self._reserva = iter(sorted(reservas))
        self.usadas = set()
        self._claves = set()
        self.new = []                 # [(id, registro, nombre)]
        self.next_usi = len(usi.index)
        self.banks = []               # [(fid data_usi, bytes | f(afs, idioma) -> bytes)]
        self._names = {}
        self._owner_banks = {}        # banco nativo de un dueno ajeno (fusion_de) -> {capsula: rotulo}: sin el, su lista de Edit Skills la dibuja sin nombre
        self.hyper = None             # (suelo, aire) del modo hiper convertido de un port IW
        self.grafts = {}              # forma -> {codigo: codigo de su variante} (IW, 0x1000)
        self.nforms = 1
        self.desc = {}                # id -> fid data_usi del panel de descripcion
        self.buu_rotulos = {}
        self.buu_extra = set()        # capsulas que Super Bu hereda al absorber (src/fusion.cpp): su banco no trae sus nombres

    def _id_fija(self, mod, kind, cc):
        """ID de la capsula: la de siempre (roster_ids.toml) o la primera libre que nadie tenga reservada."""
        base = "%s|%s|%s" % (mod, kind, str(cc.get("nombre") or "").strip())
        clave, k = base, 2
        while clave in self._claves:
            clave, k = "%s#%d" % (base, k), k + 1
        self._claves.add(clave)
        # paquete que aun trae el nombre antiguo: capsulas_fijas ya paso su numero al nuevo; se conserva ese
        nid = self.fijas.get(clave, self.fijas.get(CAPSULAS_ALIAS.get(clave)))
        if nid is None or nid in self.usadas:
            nid = next(self._libres, None)
            # sin hueco libre: se reutiliza la reserva de una capsula que ya no esta (mod quitado o desactivado)
            if nid is None:
                nid = next((i for i in self._reserva if i not in self.usadas), None)
            if nid is None:
                return None
        self.fijas[clave] = nid
        self.usadas.add(nid)
        return nid

    @staticmethod
    def _bank_ids(b):
        out = {}
        for k, o in enumerate(capsulas.azt_entries(b)):
            if o:
                out[struct.unpack(">I", b[o:o + 4])[0]] = k
        return out

    def _native_name(self, cap, banks):
        for b, ids in banks:
            if cap in ids:
                return capsulas.azt_read(b, ids[cap])
        return None

    def graft_hyper(self, anm, donor, cmn, anim_from=None, base_anm=None):
        """Injerta en el moveset (forma 1) el bloque del modo hiper del donante en los codigos
        que usa la entrada hiper convertida. anim_from = {codigo: codigo propio} hace que el
        bloque reproduzca la animacion propia (el aura burst de IW) y no la del donante.
        Los deltas de forma sin ese codigo heredan el aura del moveset base, como en juego."""
        dn = IDS[donor]
        dcam = cmn.entry(dn["cam"])
        at = capsulas.ccm_child(dcam)
        src_codes = capsulas.hyper_codes(bytearray(dcam[at[0]:at[0] + at[1]]))
        if not src_codes:
            raise ValueError("el donante no tiene modo hiper")
        damn = cmn.entry(dn["anm"][0])
        _, so, ss = capsulas.csk_child(damn)
        src = damn[so:so + ss]
        k, do, ds = capsulas.csk_child(anm)
        csk = anm[do:do + ds]
        own = bytes(csk)
        _, bo, bs = capsulas.csk_child(base_anm or anm)
        base_own = (base_anm or anm)[bo:bo + bs]
        for dst_code, src_code in zip(self.hyper, src_codes):
            csk = capsulas.csk_graft(csk, dst_code, src, src_code)
        csk = bytearray(csk)
        for dst_code, own_code in (anim_from or {}).items():
            anim_src = own if capsulas.csk_block_at(own, own_code) else base_own
            # con la animacion propia (aura burst de IW, 60 fotogramas) los eventos del bloque
            # de B3 (120) se comprimen a su duracion: los de f88/f100 terminan de entrar en
            # modo hiper y sin ellos se quedaba en la pantalla oscura (Goku GT, 2026-10-10)
            if capsulas.csk_set_anim(csk, dst_code, anim_src, own_code):
                capsulas.csk_fit_frames(csk, dst_code, capsulas.csk_last_frame(anim_src, own_code))
        return capsulas.amb_rebuild(anm, {k: bytes(csk)})

    @staticmethod
    def graft_transform(cam, anm_bins, donor, cmn):
        """transformacion = "donante": la entrada P+K+G del donante en el BCM propio (quita la
        de transformarse que traiga el port) y sus animaciones 0x2E0/0x3E0 (con su empujon)
        en cada moveset propio. -> (cam, anm_bins, notas)."""
        dn = IDS[donor]
        rep = []
        if cam is not None:             # sin BCM propio, el del donante ya la tiene
            dcam = cmn.entry(dn["cam"])
            at, dat = capsulas.ccm_child(cam), capsulas.ccm_child(dcam)
            ccm, rep = capsulas.add_b3_transform(cam[at[0]:at[0] + at[1]], dcam[dat[0]:dat[0] + dat[1]])
            cam = capsulas.amb_rebuild(cam, {next(k for k, e in enumerate(capsulas.amb_children(cam))
                                                  if e[0] == at[0] and e[1] == at[1]): ccm})
        damn = cmn.entry(dn["anm"][0])
        _, so, ss = capsulas.csk_child(damn)
        src = damn[so:so + ss]
        out = []
        for anm in anm_bins:
            k, do, ds = capsulas.csk_child(anm)
            csk = anm[do:do + ds]
            for code in capsulas.TRANSFORM_CODES:
                if capsulas.csk_block_at(src, code):
                    csk = capsulas.csk_graft(csk, code, src, code)
            out.append(capsulas.amb_rebuild(anm, {k: csk}))
        if out:
            rep.append("animaciones %s del donante en %d moveset(s)" % (
                "/".join("%#x" % x for x in capsulas.TRANSFORM_CODES), len(out)))
        return cam, out, rep

    def character(self, mod, cid, donor, c, cam, cmn):
        """-> (lineas de roster.toml, bin de camara (propio o None), notas)."""
        dn = IDS[donor]
        self.hyper = None
        self.grafts = {}
        notes, lines = [], []
        own = []
        last_tr = 0
        dforms = dn.get("form_caps", [])
        if c.get("formas_donante"):     # formas elegidas del donante (Goku GT: sin Kaioken ni SSJ2)
            dforms = [dforms[int(i)] if 0 <= int(i) < len(dforms) else 0 for i in c["formas_donante"]]
        # Filas de arranque alternativo del donante (Mecha Freezer 405, Metal Cooler 406: solo desde la base) metidas
        # en la cadena con formas_donante: la decision nativa se paraba ahi (Golden Freezer no llegaba a Golden). Cada
        # una pasa a una capsula propia que se usa desde las formas anteriores, con el ki de la anterior.
        propias, sueltas = list(c.get("_capsulas", [])), set()
        definitiva_base = c.get('cac_definitiva_base')
        bloqueadas = set()
        if definitiva_base is not None:
            nativo = DEFINITIVA_BASE_CAC.get(donor)
            if (not nativo or definitiva_base != nativo[0] or not mod.startswith('heroe_')
                    or c.get('celda') is False or self.nforms != 1 or c.get('formas') != 1
                    or definitiva_base not in c.get('capsulas_nativas', ()) or propias or cam is not None
                    or os.path.basename(os.path.dirname(cmn.path)).lower() != 'us'
                    or any(c.get(k) for k in ('camara', 'moveset', 'origen_fuente', 'formas_de',
                                               'formas_donante', 'equipo', 'ficha_nativa', 'marea20'))):
                raise ValueError('Definitiva de base fuera de una exportación CaC US compatible')
            _, nombre_base, mascara, coste, huella_cam = nativo
            cam_base = cmn.entry(dn['cam'])
            ficha_base = self.recs[definitiva_base]
            if (hashlib.sha256(cam_base).hexdigest() != huella_cam or ficha_base[8] != 33
                    or ficha_base[14:16] != bytes((mascara, coste))):
                raise ValueError('La cámara o la cápsula nativa cambió desde la comprobación de CaC')
            bloqueadas = set(dforms)
            bloqueadas.update(i for i in dn['skills']['ataques'] if not self.recs[i][14] & 1)
            propias.append(dict(tipo='definitiva', reemplaza=definitiva_base, nombre=nombre_base,
                                ki=coste // 10, formas=[1]))
        declaradas = {int(cc.get("forma", 1)) for cc in propias if cc.get("tipo") == "transformacion"}
        cadena = []
        for f in range(1, len(dforms) if c.get("formas_donante") else 0):
            n = dforms[f]
            if 0 < n < len(self.recs) and f not in declaradas and not self.recs[n][14] >> (f - 1) & 1:
                antes = dforms[f - 1] or next((x for x in reversed(dforms[:f]) if x), 0)
                cadena.append(dict(tipo="transformacion", forma=f, nombre=(list(c.get("nombres_forma", ())) + [""] * (f + 1))[f] or "Forma %d" % (f + 1),
                                   ki=(self.recs[antes][15] // 10 if antes else 5)))
                sueltas.add(n)
                dforms = dforms[:f] + [0] + dforms[f + 1:]
        for cc in cadena + propias:
            kind = cc.get("tipo", "especial")
            # ASTRA-30 I: la definitiva de Heroes que ocupa la ranura de una nativa cuesta lo mismo que ella
            # (Garlic 62 y Turles 139 = 4 barras), sin tocar la ficha base (opcion apagada).
            rz = cc.get('reemplaza')
            if c.get('_heroes_spx') and kind == 'definitiva' and isinstance(rz, int) and 0 < rz < len(self.recs):
                # 595 es UNUSED_CAP (registro vacio): copiar su +15 deja coste 0.
                # Solo heredar el coste si la capsula sustituida tiene coste real.
                if self.recs[rz][15] > 0:
                    cc = dict(cc, ki=self.recs[rz][15] // 10)
            if kind not in CAP_TEMPLATES:
                notes.append("capsula '%s': tipo desconocido (%s)" % (cc.get("nombre"), kind))
                continue
            nid = self._id_fija(mod, kind, cc)
            if nid is None:
                tope = self.limite
                notes.append("capsula '%s' omitida: sin IDs libres (hasta %d; activa [ajustes] capsulas_sin_tope)"
                             % (cc.get("nombre"), tope - 1))
                continue
            req = last_tr if kind == "transformacion" else 0
            forma = int(cc.get("forma", 1))
            tpl = CAP_TEMPLATES[kind]
            if definitiva_base is not None:
                tpl = definitiva_base
            if kind == "transformacion" and 0 < forma < len(dforms) and 0 < dforms[forma] < len(self.recs):
                tpl = dforms[forma]               # la nativa del donante para esa forma (rareza, ki)
            # un ID de pagina (>= LOGICO_BASE) no cabe en la mascara de dueno: el runtime pone el bit de la plaza (hereda)
            # fusion_de = [IDs]: capsula de fusion que equipan otros personajes (src/fusion.cpp); tambien es de ellos
            rec = bytearray(capsulas.make_record(self.recs[tpl], ([cid] if cid < LOGICO_BASE else []) + [int(x) for x in cc.get("fusion_de", [])], req))
            ki = None
            if cc.get("fusion_de"):
                rec[8] = 0x17                     # clase de las fusiones nativas (Vegito: 187)
            if kind == "transformacion":
                rec[20:28] = bytes(8)             # +20 sin RE (Freeza/Cooler 0x0b, Trunks 0x0e...):
                #                                   0 como Goku, Gohan, Vegeta y la plantilla 140
                rec[14] = (1 << forma) - 1        # formas desde las que se puede usar
                if cc.get("ki") is not None:      # barras EXIGIDAS (no se gastan), 0..7
                    rec[15] = 10 * max(0, min(7, int(cc["ki"])))
                ki = (rec[15] + 5) // 10
                last_tr = nid
            else:
                # formas que pueden usarla (1 = normal) y ki que GASTA, como las nativas
                fs = cc.get("formas")
                rec[14] = sum(1 << (int(f) - 1) for f in fs) & 0xFF if fs else 0xFF
                if cc.get("ki") is not None:
                    rec[15] = 10 * max(0, min(7, int(cc["ki"])))
                    ki = int(cc["ki"])
            nm = str(cc.get("nombre") or "").strip()
            if not nm or re.fullmatch(r"\?+|(special|ultimate|transformation|especial|definitiva)( ?\d+)?", nm, re.I):
                # sin nombre propio (importaciones sin lista de nombres): el del dueno + el generico, nunca un hueco ni "?"
                nm = ("%s %s" % (c.get("nombre") or mod, nm.strip("?") or {"transformacion": "Transformation", "definitiva": "Ultimate"}.get(kind, "Special"))).strip()
            own_owners = [int(x) for x in cc.get("fusion_de", [])]
            own.append(dict(id=nid, tipo=kind, nombre=nm[:40], forma=forma, ki=ki, fusion=bool(cc.get("fusion_de")), duenos=own_owners,
                            equipada=bool(cc.get("equipada", True)), reemplaza=cc.get("reemplaza"), iw=cc.get("iw"),
                            textos={k: cc[k] for k in ("quien", "descripcion", "botones", "nota") if cc.get(k)}))
            self.new.append((nid, bytes(rec), own[-1]["nombre"]))
        self.own = own
        # moveset: BCM propio (port) o el del donante
        iw = False
        if cam is not None:
            at = capsulas.ccm_child(cam)
            if at:
                ccm = bytearray(cam[at[0]:at[0] + at[1]])
                summ = capsulas.bcm_summary(ccm)
                if summ["aura_iw"] and not summ["hiper"]:
                    iw = True
                    # cada tecnica de IW con su capsula: por su clave (iw = ...) o, en los
                    # personajes importados antes, por orden
                    skill_caps = {}
                    key_map = {}
                    for kind in ("especial", "definitiva"):
                        mine = [o for o in own if o["tipo"] == kind]
                        keys = [sk["clave"] for sk in capsulas.iw_skills(ccm, c.get("iw_fila"))
                                if sk["tipo"] == kind]
                        for k, o in enumerate(mine):
                            bcm_key = keys[k] if k < len(keys) else None
                            # la clave declarada (iw = ...) manda; sin ella, la del BCM
                            real = int(o["iw"]) if o.get("iw") is not None else bcm_key
                            if real is None:
                                continue
                            if bcm_key is not None and bcm_key != real:
                                key_map[bcm_key] = real
                            # (tipo, clave): un especial y una definitiva pueden compartir ID en IW
                            skill_caps.setdefault((kind, int(real)), o["id"])
                    ccm, self.grafts, rep = capsulas.adapt_iw_bcm(ccm, skill_caps, self.nforms, key_map,
                                                                  {int(x) for x in c.get("iw_ajenos", [])}, c.get("iw_fila"))
                    notes += ["BCM de Infinite World adaptado: " + r for r in rep]
                    dsrc = cmn.entry(dn["cam"])
                    dat = capsulas.ccm_child(dsrc)
                    ccm = bytearray(ccm)
                    if dat and capsulas.hyper_tail_from(ccm, bytearray(dsrc[dat[0]:dat[0] + dat[1]])):
                        notes.append("modo hiper: parametros de la entrada del donante")
                    ccm = bytes(ccm)
                    self.hyper = capsulas.hyper_codes(ccm)
                    cam = capsulas.amb_rebuild(cam, {next(k for k, e in enumerate(capsulas.amb_children(cam))
                                                          if e[0] == at[0] and e[1] == at[1]): ccm})
        repl = {int(o["reemplaza"]): o["id"] for o in own if o.get("reemplaza") is not None}
        # dos propias sobre la misma nativa: los golpes solo piden una (la ultima); el juego cambia las otras por ella al
        # empezar el combate (roster_ext.cpp, CapsulaGemela). Tambien sus numeros antiguos "nombre#2".
        gemelas = []
        for o in own:
            g = repl.get(int(o["reemplaza"])) if o.get("reemplaza") is not None else None
            if g is None or g == o["id"] or o["tipo"] == "transformacion":
                continue
            raiz = "%s|%s|%s#" % (mod, o["tipo"], o["nombre"])
            for x in [o["id"]] + [n for clave, n in self.fijas.items() if clave.startswith(raiz)]:
                if x != g and x not in gemelas[::2]:
                    gemelas += [x, g]
        if gemelas:
            lines.append("capsulas_gemelas = %s" % toml_list(gemelas))
            notes.append("capsulas con la misma nativa: %s" % gemelas)
        if definitiva_base is not None:
            if definitiva_base not in repl:
                raise ValueError('Sin ID libre para la definitiva de base de CaC')
            lines.append('cac_capsula_base = %d' % repl[definitiva_base])
        for o in own:      # su transformacion sustituye a la del donante en esa forma
            if o["tipo"] == "transformacion" and 0 < o["forma"] < len(dforms) and dforms[o["forma"]]:
                repl.setdefault(dforms[o["forma"]], o["id"])
        if repl:
            if definitiva_base is not None:
                src = cam_base
            else:
                src = cam if cam is not None else (cmn.entry(dn["cam"]) if dn.get("cam") is not None else None)
            at = capsulas.ccm_child(src) if src is not None else None
            if at:
                ccm = bytearray(src[at[0]:at[0] + at[1]])
                k = capsulas.remap_caps(ccm, repl)
                if k:          # copia propia del moveset solo si cambia algun golpe
                    cam = bytearray(src)
                    cam[at[0]:at[0] + at[1]] = ccm
                    cam = bytes(cam)
                    notes.append("%d golpes ligados a sus capsulas propias" % k)
            # ASTRA-30 H: la entrada 0 del SPX de Heroes pide el ID de su capsula; sin esto recibe el anterior.
            if c.get('_heroes_spx') and cam is not None:
                cam = spx_remap_caps(bytes(cam), repl)
                notes.append("SPX de Heroes con sus capsulas propias")
            if definitiva_base is not None:
                cam = spx_definitiva_base_cac(cam, definitiva_base, repl[definitiva_base])
                notes.append('definitiva de base CaC: nativa %d -> privada %d' % (definitiva_base, repl[definitiva_base]))
        # capsulas del donante que tambien son suyas (si usa su moveset)
        inherit = []
        if not iw:
            inherit = [i for i, r in enumerate(self.recs)
                       if capsulas.skc_owner(r) >> donor & 1 and bin(capsulas.skc_owner(r)).count("1") < 40
                       and i not in repl and i not in bloqueadas]
        # con moveset propio, los golpes y transformaciones del donante ya no existen: no
        # se heredan sus capsulas (se podian equipar pero no hacian nada)
        dmoves = set()
        if c.get("camara") and dn.get("cam") is not None:
            dsrc = cmn.entry(dn["cam"])
            dat = capsulas.ccm_child(dsrc)
            if dat:
                dccm = dsrc[dat[0]:dat[0] + dat[1]]
                dmoves = {capsulas.w(dccm, o, 8) for o, _ in capsulas.ccm_blocks(dccm)}
                dmoves |= set(dn.get("form_caps", []))
                dmoves -= {0}
                # las que su moveset propio sigue usando (la definitiva del donante que b1port
                # injerta) si se heredan: sin ellas no se podria equipar
                oat = capsulas.ccm_child(cam) if cam is not None else None
                if oat:
                    occm = cam[oat[0]:oat[0] + oat[1]]
                    dmoves -= {capsulas.w(occm, o, 8) for o, _ in capsulas.ccm_blocks(occm)}
                dropped = [i for i in inherit if i in dmoves]
                inherit = [i for i in inherit if i not in dmoves]
                if dropped:
                    notes.append("no hereda las tecnicas del donante %s" % dropped)
        # capsulas de B3 que pide el moveset de un port de B3 (capsulas --importar b3)
        nativas = [int(x) for x in c.get("capsulas_nativas", [])
                   if 0 < int(x) < len(self.recs) and int(x) not in sueltas and int(x) not in bloqueadas]
        inherit = [x for x in inherit if x not in sueltas]
        if c.get("origen_clave") in BU_ABSORBIDO_CLAVES or (mod.startswith("bu_abs_") and c.get("celda") is False):
            self.buu_extra |= set(nativas)
            if mod.startswith("bu_abs_") and c.get("celda") is False:
                sk = dn.get("skills") or {}
                for cap in nativas:
                    if cap in sk.get("ataques", []) and cap not in IDS[35]["skills"]["ataques"]:
                        self.buu_rotulos[cap] = donor
        inherit += [x for x in nativas if x not in inherit]
        if not own and not iw and capsulas.UNUSED_CAP in nativas and cam and dn.get("cam") is not None:
            # Port de B2 sin capsula propia: su definitiva quedo en la capsula vacia 595 (coste 0, nadie la lleva) y no salia
            # nunca (Goku B2, 31/10). Va con la definitiva del donante, cuya cinematica usa.
            dsrc = cmn.entry(dn["cam"])
            dat, at = capsulas.ccm_child(dsrc), capsulas.ccm_child(cam)
            ult = lambda ccm, o: capsulas.w(ccm, o, 5) & 8 and capsulas.w(ccm, o, 6) & 0x8000
            if dat and at:
                dccm, occm = dsrc[dat[0]:dat[0] + dat[1]], cam[at[0]:at[0] + at[1]]
                duct = next((capsulas.w(dccm, o, 8) for o, _ in capsulas.ccm_blocks(dccm) if ult(dccm, o)), None)
                if duct:
                    cam = bytearray(cam)
                    for o, _ in capsulas.ccm_blocks(occm):
                        if ult(occm, o) and capsulas.w(occm, o, 8) == capsulas.UNUSED_CAP:
                            struct.pack_into(">H", cam, at[0] + o + 16, duct)
                    cam = bytes(cam)
                    nativas = [x for x in nativas if x != capsulas.UNUSED_CAP]
                    inherit = [x for x in inherit if x != capsulas.UNUSED_CAP]
                    notes.append("definitiva con la capsula del donante (%d)" % duct)
        if not own and not iw:
            # con una sola forma (formas = 1: Fat Gotenks, Ghost Gotenks, sin modelo de Super Saiyan) las
            # transformaciones del donante no se heredan: se podian equipar y "transformaban" sin cambiar de modelo
            one_form = int(self.nforms or 1) == 1
            trans = {x for x in dn.get("form_caps", []) if x} if one_form else set()
            limitar_formas = bool(trans)
            if (one_form and donor == 29 and ACCEL_DANCE in nativas
                    and c.get("ayudantes") == list(ACCEL_AYUDANTE) and cam is None
                    and not any(c.get(k) for k in ("camara", "moveset", "formas_de", "formas_donante", "equipo", "ficha_nativa"))):
                trans.discard(ACCEL_DANCE)
            inherit = [x for x in inherit if x not in trans]
            lines.append("hereda = %s" % toml_list(inherit))
            if nativas or trans:
                dflt = [x for x in (nativas + [x for x in dn.get("caps", []) if x not in nativas]) if x not in trans][:7]
                lines.append("capsulas = %s" % toml_list(dflt))
            if limitar_formas:
                lines.append("capsulas_forma = [0]")
                if trans:
                    notes.append("sin las transformaciones del donante %s (una sola forma)" % sorted(trans))
            elif int(self.nforms or 1) > 1 and dn.get("form_caps") and not c.get("absorciones_nativas"):
                # lo que ya hace el juego (roster_ext.cpp): copia la fila del donante y la corta en `formas`
                n = int(self.nforms)
                lines.append("capsulas_forma = %s" % toml_list([0] + (list(dn["form_caps"]) + [0] * n)[1:n]))
            if dn.get("skills"):        # su ficha de habilidades (pausa y rotulos en combate)
                lines.append("habilidades_indice = %d" % dn["skills"]["indice"])
            notes.append("capsulas: las del donante (%s)" % dn["name"])
            # sin banco propio usaria el del donante, que no trae las que hereda de otros (Tenshinhan B2, Yamhan: sin rotulo)
            bk = dn.get("bank", 0xFFFF)
            if bk != 0xFFFF and not set(inherit) <= set(self._bank_ids(self.usi.entry(bk))):
                self._add_hud(lines, dn, cid, set(inherit) | set(dn.get("caps", [])) | set(dn.get("form_caps", [])), todo_donante=True)
                notes.append("banco de nombres propio: heredaba capsulas que el del donante no trae")
            return lines, cam, notes
        # solo caben 7: primero transformaciones y definitivas (Goku GT: 3 + 2 + 3 especiales;
        # sin esto la Spirit Bomb, la unica definitiva en SSJ4, quedaba fuera)
        prio = {"transformacion": 0, "definitiva": 1, "especial": 2}
        # capsula propia de transformacion para una forma que el personaje no tiene: se descartaba su
        # fila de capsulas_forma pero seguia equipada en la lista por defecto (no hacia nada). Ahora
        # se quita tambien de defaults/inherit y se avisa.
        nfc = max(1, int(self.nforms or 1))
        sin_forma = [o for o in own if o["tipo"] == "transformacion" and not 1 <= o["forma"] < nfc]
        drop = {o["id"] for o in sin_forma}
        defaults = [o["id"] for o in sorted((o for o in own if o["equipada"]), key=lambda o: prio[o["tipo"]])
                    if o["id"] not in drop] + [x for x in nativas if x not in drop]
        if not iw:
            defaults += [repl.get(x, x) for x in dn.get("caps", [])
                         if x not in bloqueadas and repl.get(x, x) not in defaults and repl.get(x, x) not in drop]
        # Vegeta tiene dos especiales en la misma direccion (38 y 39, adelante): si la propia reemplaza la 39, la 38
        # heredada le gana y sale "Canon Galick". Fuera de serie las del donante que pisan una especial propia.
        propias = {o["id"] for o in own}
        occ = capsulas.ccm_child(cam) if cam is not None else None
        if occ:
            occm, dirs = cam[occ[0]:occ[0] + occ[1]], {}
            for off, ini in capsulas.ccm_blocks(occm):
                if ini and capsulas.w(occm, off, 1) == 8:       # filas iniciales con el boton de energia
                    dirs.setdefault(capsulas.w(occm, off, 8), capsulas.w(occm, off, 0))
            mias = {dirs.get(o["id"]) for o in own if o["equipada"] and o["tipo"] == "especial"} - {None}
            defaults = [x for x in defaults if x in propias or dirs.get(x) not in mias]
        defaults = [x for x in defaults if x not in dmoves or x in propias][:7]
        fcaps = [repl.get(x, x) for x in dforms] or [0]
        fcaps[0] = 0                # la forma inicial no exige capsula (Gogeta: el SSJ del donante)
        # nunca mas capsulas de forma que formas tiene el personaje: las que sobran del donante
        # dejaban una transformacion en su ficha (Super 17: 107) para una forma que no existe
        fcaps = (fcaps + [0] * nfc)[:nfc]
        if sin_forma:
            notes.append("sin las transformaciones propias para formas que no tiene %s (formas = %d)"
                         % (sorted(o["nombre"] for o in sin_forma), nfc))
        for o in own:
            if o["tipo"] == "transformacion" and 1 <= o["forma"] < nfc:
                while len(fcaps) <= o["forma"]:
                    fcaps.append(0)
                fcaps[o["forma"]] = o["id"]
        # Las transformaciones nativas declaradas en `capsulas_nativas` van puestas de serie: si no, no pasa de la primera forma
        faltan = [x for x in fcaps[1:] if x in nativas and x not in defaults]
        defaults = (faltan + defaults)[:7]
        # Tecnica de serie solo en formas altas (Krillin SB1: definitiva en la forma 2): sin su transformacion de serie no sale nunca
        for cc in c.get("_capsulas", []):
            fs = [int(f) for f in cc.get("formas", [])]
            if cc.get("equipada", True) and fs and 1 not in fs:
                faltan = [x for x in fcaps[1:min(fs)] if x and x not in defaults]
                if faltan:
                    defaults = (faltan + defaults)[:7]
                    notes.append("capsula '%s' (formas %s): de serie tambien %s" % (cc.get("nombre"), fs, faltan))
        # La tecnica de serie que no cabe entre las siete (Broly: 5 transformaciones; Gohan GT: 6) no salia nunca. Pasa a ser
        # propia del personaje, como las nativas 169-190: con #SKC +30 = 1 y +32 = su identidad (X+2972), sub_82112088 la da
        # por puesta sin gastar hueco, y conserva su nombre, su ki y su efecto.
        fuera = {o["id"]: o["nombre"] for o in own if o["equipada"] and o["tipo"] == "especial" and not o["duenos"] and o["id"] not in drop
                 and o["id"] not in defaults}
        if fuera and not iw:        # los de Infinite World traen mas especiales que botones: esos se eligen en Edit Skills
            # Freezer cambia de identidad en cada forma (X+2972) y solo la daba por puesta en la 1 y la 7: va colgada de su
            # primera transformacion, que es de serie (+30 = 5 y +32 = esa capsula, como las nativas 178 y 184).
            tr = next((x for x in fcaps[1:] if x and x in defaults), 0) if donor == 27 else 0
            liga = struct.pack(">HH", 5, tr) if tr else struct.pack(">HH", 1, donor)
            self.new = [(i, r[:30] + liga + r[34:] if i in fuera else r, n) for i, r, n in self.new]
            notes.append("siempre puestas, sin gastar hueco: %s" % ", ".join(fuera.values()))
        lines += ["capsulas = %s" % toml_list(defaults), "capsulas_forma = %s" % toml_list(fcaps)]
        if cid >= LOGICO_BASE:
            inherit += [o["id"] for o in own if o["id"] not in drop]
        if inherit:
            lines.append("hereda = %s" % toml_list(inherit))
        # banco de nombres propio: [base .. id mas alto] con todo lo que puede llevar (tambien las de la lista por defecto
        # y las de cada forma: antes, una nativa ajena al personaje, como el Kaio Ken de Goku B1, salia sin rotulo)
        own_imgs = {}
        for o in own:
            own_imgs[o["id"]] = capsulas.render_name(o["nombre"])
            self._names[o["id"]] = own_imgs[o["id"]]
            for ow in o.get("duenos", []):      # el banco del dueno nativo (Goku, Satan...) lleva tambien su nombre
                bk = IDS.get(ow, {}).get("bank", 0xFFFF) if ow != cid else 0xFFFF
                if bk != 0xFFFF:
                    self._owner_banks.setdefault(bk, {})[o["id"]] = own_imgs[o["id"]]
        self._add_hud(lines, dn, cid, set(inherit) | {o["id"] for o in own} | set(defaults) | set(fcaps), own_imgs)
        lines += self._skills(dn, own, iw, repl, fcaps, cam, dmoves | bloqueadas)
        # panel de descripcion de "Edit Skills" (textos propios o al estilo de las nativas)
        who = str(c.get("nombre") or mod)
        for o in own:
            ki = o["ki"] if o["ki"] is not None else (
                capsulas.KI.get(o["id"]) or {"especial": 1, "definitiva": 4, "transformacion": 3}[o["tipo"]])
            fid = self.next_usi
            self.next_usi += 1
            self.banks.append((fid, lambda afs, lang, o=o, ki=ki: capsulas.build_desc(
                o["nombre"], *capsulas.desc_texts(o["tipo"], o["nombre"], who, ki, o["textos"], lang))))
            self.desc[o["id"]] = fid
        for o in own:
            notes.append("capsula %d: %s (%s%s)" % (o["id"], o["nombre"], o["tipo"],
                                                     " forma %d" % o["forma"] if o["tipo"] == "transformacion" else ""))
        return lines, cam, notes

    def _add_hud(self, lines, dn, cid, mine, own_imgs=None, todo_donante=False):
        """Banco de nombres de combate propio del personaje (linea `hud`): los rotulos nativos (de su idioma)
        de `mine` + los de las capsulas propias. todo_donante: tambien todo lo que trae el banco del donante."""
        mine = {int(i) for i in mine if i}
        for i, r in enumerate(self.recs):
            m = capsulas.skc_owner(r)
            if m >> cid & 1 or (m & EVERYONE) == EVERYONE:
                mine.add(i)
        bank = dn.get("bank", 0xFFFF)
        if todo_donante and bank != 0xFFFF:
            mine |= set(self._bank_ids(self.usi.entry(bank)))
        mine.discard(0)
        if not mine:
            return
        base = min(mine)
        own_imgs = own_imgs or {}

        def hud_bank(afs, lang, mine=sorted(mine), bank=bank, base=base, own_imgs=own_imgs):
            # los rotulos de las capsulas nativas, del data del MISMO idioma (antes, siempre
            # los ingleses de data_usi en todos los idiomas)
            srcb = []
            if bank != 0xFFFF:
                b = afs.entry(bank)
                srcb.append((b, self._bank_ids(b)))
            b = afs.entry(capsulas.NAMES_SHORT)
            srcb.append((b, self._bank_ids(b)))
            items = {}
            for i in mine:
                if i < len(self.recs):
                    img = self._native_name(i, srcb)
                    if img is not None:
                        items[i] = img
            items.update(own_imgs)
            return capsulas.build_bank(base, items)
        fid = self.next_usi
        self.next_usi += 1
        self.banks.append((fid, hud_bank))
        lines.append("hud = %s" % toml_list([fid >> 8, fid & 0xFF]))

    def _skills(self, dn, own, iw, repl, fcaps, cam, dmoves=()):
        """Ficha de habilidades propia (data_usi nueva): nombres + condicion y botones,
        copiando del donante lo equivalente (mismo tipo y orden)."""
        sk = dn.get("skills")
        if not sk:
            return []
        dimgs, drows = capsulas.scm_parts(self.usi.entry(sk["scm"]))
        dorder = list(sk["transformaciones"]) + list(sk["ataques"])
        dult = set()
        dcam = cam if cam is not None else (None if dn.get("cam") is None else self.cmn.entry(dn["cam"]))
        if dcam is not None and not iw:
            at = capsulas.ccm_child(dcam)
            if at:
                dult = set(capsulas.bcm_summary(bytearray(dcam[at[0]:at[0] + at[1]]))["definitivos"])
        if iw:
            dcam2 = self.cmn.entry(dn["cam"])
            at = capsulas.ccm_child(dcam2)
            dult = set(capsulas.bcm_summary(bytearray(dcam2[at[0]:at[0] + at[1]]))["definitivos"])
        dkind = {c: ("transformacion" if c in sk["transformaciones"] else
                     "definitiva" if c in dult else "especial") for c in dorder}
        trans = [c for c in fcaps[1:] if c]
        attacks = [o["id"] for o in own if o["tipo"] == "especial"] +                   [o["id"] for o in own if o["tipo"] == "definitiva"]
        if not iw:
            # las del donante solo si su moveset las tiene (con BCM propio, no)
            attacks += [repl.get(c, c) for c in sk["ataques"] if repl.get(c, c) not in attacks and c not in dmoves]
        ownby = {o["id"]: o for o in own}
        used = {"transformacion": 0, "especial": 0, "definitiva": 0}
        plan, rows = [], []           # plan: (capsula, tipo, indice en la ficha del donante)
        for c in trans + attacks:
            kind = ownby[c]["tipo"] if c in ownby else (
                "transformacion" if c in trans else dkind.get(c, "especial"))
            if c in dorder:                       # capsula del donante: tal cual
                src = c
            else:                                 # propia: la equivalente del donante
                cands = [x for x in dorder if dkind[x] == kind]
                src = cands[min(used[kind], len(cands) - 1)] if cands else None
                used[kind] += 1
            i = dorder.index(src) if src in dorder else None
            plan.append((c, kind, i))
            # botones: los de su propio BCM (como las fichas nativas); si no hay ruta, los del donante
            own_rows = capsulas.skill_rows(cam, c) if c in ownby and cam is not None else []
            rows += own_rows
            for r in drows if not own_rows else ():
                rc = struct.unpack(">I", r[:4])[0]
                if src is not None and rc == src:
                    rows.append(struct.pack(">I", c) + r[4:])
        if trans:
            rows = [r for r in drows if r[:4] == bytes([255] * 4)] + rows
        if not plan:                  # ninguna capsula (un port de IW sin especiales): la del donante
            return []

        def scm(afs, lang, plan=plan, rows=rows, scm_entry=sk["scm"]):
            # rotulos de la ficha en el idioma de ese data (los del donante salen de su propio
            # data; los textos de coste de las propias, traducidos)
            dimgs = capsulas.scm_parts(afs.entry(scm_entry))[0]
            blue = (150, 205, 255, 255)
            imgs = []
            for c, kind, i in plan:
                if c in ownby:
                    name = capsulas.render_name(ownby[c]["nombre"], 24)
                elif i is not None and 2 * i < len(dimgs):
                    name = dimgs[2 * i]
                else:   # la ficha del donante tiene menos rotulos que capsulas (Androide 18)
                    sh = afs.entry(capsulas.NAMES_SHORT)         # su rotulo nativo (de este idioma) y, si no, el nombre del texto/dueno
                    sids = self._bank_ids(sh)
                    name = capsulas.azt_read(sh, sids[c]) if c in sids else None
                    if name is None:
                        name = capsulas.render_name(b3_cap_names().get(c) or "%s %d" % (dn["name"], c), 24)
                if c in ownby:                        # propia: su coste, sin notas del donante
                    kk = ownby[c]["ki"] if ownby[c]["ki"] is not None else (
                        capsulas.KI.get(c) or {"especial": 1, "definitiva": 4}.get(kind, 3))
                    txt = capsulas.text("over", lang, kk) if kind == "transformacion" else capsulas.ki_text(kk, lang)
                    cond = capsulas.render_name(txt, 24, blue)
                else:
                    cond = dimgs[2 * i + 1] if i is not None and 2 * i + 1 < len(dimgs) else \
                        capsulas.render_name(capsulas.ki_text(1, lang), 24, blue)
                imgs += [name, cond]
            return capsulas.build_scm(imgs, rows)
        fid = self.next_usi
        self.next_usi += 1
        self.banks.append((fid, scm))
        return ["habilidades = %d" % fid, "habilidades_ataques = %s" % toml_list(attacks),
                "habilidades_transformaciones = %s" % toml_list(trans)]

    ESTADO = ("usadas", "_claves", "new", "next_usi", "_names", "_owner_banks", "desc", "buu_extra", "buu_rotulos")

    def escribir_bancos(self, out_dir, work, data_langs=()):
        """Escribe (en todos los idiomas) los bancos de los personajes vistos hasta ahora, una sola vez."""
        for afs_name, afs in [("data_usi.afs", self.usi)] + list(data_langs):
            lang = capsulas.lang_of(afs_name)
            for fid, b in self.banks:      # bytes, o una funcion (afs, idioma) -> bytes
                write_entry(out_dir, afs_name, fid, b(afs, lang) if callable(b) else b, work)
        self.banks = []

    def finish(self, out_dir, work, data_langs=()):
        """Bancos de nombres, nombres en los menus y registros del catalogo.
        data_langs: [(nombre del afs, Afs)] de los otros idiomas, que reciben lo mismo."""
        self.escribir_bancos(out_dir, work, data_langs)
        for afs_name, afs in [("data_usi.afs", self.usi)] + list(data_langs):
            if self.buu_rotulos:
                # El juego toma el nombre en combate de la pareja de imágenes
                # de cada ataque en la ficha de pausa, no del banco de menús.
                fid = IDS[35]["skills"]["scm"]
                imgs, rows = capsulas.scm_parts(afs.entry(fid))
                for cap, donor in sorted(self.buu_rotulos.items()):
                    sk = IDS[donor]["skills"]
                    origen, botones = capsulas.scm_parts(afs.entry(sk["scm"]))
                    i = 2 * (len(sk["transformaciones"]) + sk["ataques"].index(cap))
                    if len(origen) < i + 2:
                        raise ValueError("Ficha incompleta del donante de Bu")
                    imgs.extend(origen[i:i + 2])
                    rows.extend(r for r in botones if struct.unpack(">I", r[:4])[0] == cap)
                write_entry(out_dir, afs_name, fid, capsulas.build_scm(imgs, rows), work)
            if self.buu_extra:     # Bu absorbido pide sus capsulas ajenas: banco nativo + sus rotulos (del mismo idioma)
                b, sh = afs.entry(BU_BANCO), afs.entry(capsulas.NAMES_SHORT)
                ids, sids = self._bank_ids(b), self._bank_ids(sh)
                items = {i: capsulas.azt_read(b, k) for i, k in ids.items()}
                items.update({i: capsulas.azt_read(sh, sids[i]) for i in self.buu_extra if i in sids and i not in items})
                write_entry(out_dir, afs_name, BU_BANCO, capsulas.build_bank(min(items), items), work)
            for bk, items in self._owner_banks.items():   # banco nativo del dueno de una fusion + el nombre de la capsula
                write_entry(out_dir, afs_name, bk, capsulas.extend_bank(afs.entry(bk), items), work)
            if self._names:
                for e in (capsulas.NAMES_SHORT, capsulas.NAMES_LONG):
                    write_entry(out_dir, afs_name, e,
                                capsulas.extend_bank(afs.entry(e), self._names), work)
        out = []
        # huecos de capsulas reservadas de mods quitados: registro sin dueno (nadie la ve ni la equipa)
        hueco = capsulas.make_record(self.recs[CAP_TEMPLATES["especial"]], [])
        for nid in range(self.next_id, max(self.usadas, default=0)):
            if nid in self.usadas or nid in capsulas.UNIFICADAS or nid in self.dispersas:
                continue
            out += ["[[capsula]]", "# hueco reservado", "id = %d" % nid, 'registro = "%s"' % hueco.hex(), ""]
        for nid, rec, nm in self.new:
            out += ["[[capsula]]", "# %s" % nm, "id = %d" % nid, 'registro = "%s"' % rec.hex()]
            # la rejilla enseña el nombre de la transformación; uno de relleno no dice nada
            if rec[20] == 0 and not re.search(r"\bTransformation$|^Forma? \d+$", nm):
                out.append("nombre = %s" % json.dumps(nm, ensure_ascii=False))
            if nid in self.desc:
                out.append("descripcion = %d" % self.desc[nid])
            out.append("")
        return out


BU_ABSORBIDO_CLAVES = ("XBVG", "XBCL", "XBFR", "XBYM")   # importar.BU_ABSORBIDO: Bu absorbiendo a Vegeta, Cell, Freezer, Ten+Yamcha
BU_BANCO = 2667                                         # banco de nombres de combate de Super Bu (IDs 123+)


def csk_copy_codes(anm, moves):
    """Moveset con el bloque de cada codigo viejo copiado tambien en el nuevo {nuevo: viejo}
    (si el moveset lo tiene: las formas solo traen los que cambian)."""
    k, do, ds = capsulas.csk_child(anm)
    csk = anm[do:do + ds]
    n, lst = struct.unpack(">II", csk[0x10:0x18])
    src = bytes(csk)
    for new, old in sorted(moves.items()):
        if old < n and struct.unpack_from(">I", src, lst + 4 * old)[0]:
            csk = capsulas.csk_graft(csk, new, src, old)
    return capsulas.amb_rebuild(anm, {k: csk})


def form_variants(anm_rels, uniq, anm_bins, grafts):
    """Injerta en el moveset de cada forma (copia propia si lo comparte con otra) los codigos
    de sus variantes {forma: {codigo: codigo origen}}, con el bloque de la forma 1 (completa).
    -> (anm_rels, uniq, anm_bins, informe)."""
    anm_rels = list(anm_rels) or [uniq[0]]
    base = anm_bins[uniq.index(anm_rels[0])]
    _, so, ss = capsulas.csk_child(base)
    src = base[so:so + ss]
    rep = []
    for f, pairs in sorted(grafts.items()):
        while len(anm_rels) <= f:
            anm_rels.append(anm_rels[0])
        rel = anm_rels[f]
        b = anm_bins[uniq.index(rel)]
        k, do, ds = capsulas.csk_child(b)
        csk = b[do:do + ds]
        for dst, sc in sorted(pairs.items()):
            csk = capsulas.csk_graft(csk, dst, src, sc)
        nrel = "%s#forma%d" % (rel, f + 1)
        uniq.append(nrel)
        anm_bins.append(capsulas.amb_rebuild(b, {k: csk}))
        anm_rels[f] = nrel
        rep.append("forma %d: %d golpes con su variante de IW (%s)" % (
            f + 1, len(pairs), ", ".join("%#x<-%#x" % x for x in sorted(pairs.items()))))
    return anm_rels, uniq, anm_bins, rep


def forms_config(c, dn, per, donor, name):
    """Formas de un personaje nuevo -> (n de formas, modelo de cada forma, lineas de roster.toml).
      formas = N            no mas que las del donante (el runtime copia sus registros por forma)
      formas_donante = [..] que formas de combate del donante (indices), en que orden
      modelo_forma = [..]   modelo DENTRO del traje de cada forma (0 = el 1o). Por defecto, con
                            tantos modelos por traje como formas, cada forma el suyo; si no, el
                            reparto del donante (Gohan adulto: [0, 1, 1, 2], el SSJ2 = modelo SSJ)
      ki_base = [..]        nivel de ki en barras al que tiende cada forma (por defecto el del donante)
      aura_formas = [..]    tipo de aura de cada forma (0..5; por defecto la del donante)
      fisica = "donante"    cadenas de fisica (pelo, colas del cinturon) del donante, o = ID de
                            otro personaje; sin la clave, ninguna (el modelo queda rigido)"""
    nforms = max(1, int(dn.get("forms") or 1))
    absorciones = bool(c.get("absorciones_nativas")) and donor == 35 and per >= 8
    if absorciones:
        nforms = 8  # una forma ordinaria, mas las filas especiales nativas de Bu
    fdon = [int(x) for x in c.get("formas_donante", [])][:8]
    fde = [int(x) for x in c.get("formas_de", [])][:16]
    if fde:       # Tag Team: formas_de = [ID, forma, ID, forma...]: cada forma de un personaje
        nforms = len(fde) // 2
        lines = ["formas_de = %s" % toml_list(fde),          # "formas = N" lo pone el bucle (formas en el toml)
                 "modelo_forma = %s" % toml_list(list(range(nforms)))]
        af = [max(0, min(5, int(x))) for x in c.get("aura_formas", [])][:nforms]
        if af:
            lines.append("aura_formas = %s" % toml_list(af))
        if c.get("equipo"):
            lines.append("equipo = %s" % toml_list([int(x) for x in c["equipo"]]))
        return nforms, list(range(nforms)), lines
    if fdon:      # formas_donante = [0, 2, 4, 5]: las formas de combate del donante, en ese orden
        bad = [x for x in fdon if not 0 <= x < len(dn.get("form_caps") or [0])]
        if bad:
            log("   %s: aviso: formas_donante %s: %s no tiene esas formas" % (name, bad, dn["name"]))
        nforms = len(fdon)
    elif c.get("formas"):
        want = max(1, int(c["formas"]))
        if want > 8:   # dato del juego: filas, modelos y codigos de transformacion son 8 (studies 5/ESTUDIO_SLOTS/INFORME.md)
            log("   %s: aviso: formas = %d: el juego admite 8; para mas, un traje enlazado (traje.toml enlazado)" % (name, want))
            want = 8
        if want > nforms:
            log("   %s: aviso: formas = %d pero %s solo tiene %d" % (name, want, dn["name"], nforms))
        nforms = min(want, nforms)
    if not (c.get("formas") or c.get("formas_donante") or c.get("formas_de")):
        # sin formas declaradas. Un traje de un solo modelo y sin reparto (modelo_forma) no puede
        # tener formas: se deja 1 (Super 17: el Androide 17 le dejaba una segunda forma y su capsula
        # de transformar 107 sin modelo detras). Con 2+ modelos NO se recorta: las formas comparten
        # el ultimo modelo (el runtime limita el modelo de cada forma al ultimo del traje,
        # src/roster_ext.cpp) y el resto se declara con "formas". Antes se recortaba a los modelos y
        # se perdian formas legitimas (contrato de docs/03_formatos/FORMAS_Y_KI.md).
        per_n = max(1, int(per or 1))
        if nforms > per_n:
            if per_n == 1 and len(c.get("modelo_forma") or []) < 2:
                log("   %s: aviso: %s tiene %d formas y el traje 1 modelo; sin 'formas' se usa 1 "
                    "(declara formas/modelo_forma si comparten modelo)" % (name, dn["name"], nforms))
                nforms = 1
            else:
                log("   %s: aviso: hereda %d formas de %s con %d modelos por traje; las formas comparten "
                    "el ultimo modelo (declara formas = X para fijarlo)" % (name, nforms, dn["name"], per_n))
    mforma = [int(x) for x in c.get("modelo_forma", [])][:nforms]
    if not mforma and per == nforms > 1:
        mforma = list(range(nforms))
    if any(not 0 <= m < per for m in mforma):
        log("   %s: aviso: modelo_forma %s fuera de 0..%d (modelos_por_traje)" % (name, mforma, per - 1))
        mforma = [max(0, min(per - 1, m)) for m in mforma]
    lines = ["modelo_forma = %s" % toml_list(mforma)] if mforma else []
    if absorciones:
        lines.append("absorciones_nativas = true")
    if fdon:
        lines.append("formas_donante = %s" % toml_list(fdon))
    kib = [max(0, min(7, int(x))) for x in c.get("ki_base", [])][:nforms]
    if kib:
        lines.append("ki_base = %s" % toml_list(kib))
    if len(c.get("fx_tabla", [])) == 12:
        lines.append("fx_tabla = %s" % toml_list([int(x) & 0xFF for x in c["fx_tabla"]]))
    af = [max(0, min(5, int(x))) for x in c.get("aura_formas", [])][:nforms]
    if af:
        lines.append("aura_formas = %s" % toml_list(af))
    fis = c.get("fisica")
    fid = donor if str(fis).lower() == "donante" else fis if type(fis) is int else None
    if fid is not None and (fid not in IDS or not IDS[fid].get("models")):
        log("   %s: aviso: fisica = %r: personaje sin modelos, sin fisica" % (name, fis))
        fid = None
    if fid is not None:
        lines.append("fisica = %d" % fid)
        if type(c.get("fisica_traje")) is int and "fisica_modelo" not in c:   # y de cual de sus trajes: el cinturon con cola de Goku solo esta en el 3
            lines.append("fisica_traje = %d" % c["fisica_traje"])
    lines += fisica_traje(c)   # capa ajustada al cuerpo: fisica_modelo + fisica_talla
    if c.get("cola_cinturon") is True:
        lines.append("cola_cinturon = true")
    return nforms, mforma, lines


def _aviso_dlcb1(accion, escribir):
    try:
        escribir()
    except OSError as exc:
        try:
            log("aviso DLC B1: %s (%s)" % (accion, exc))
        except OSError:  # el canal de informes también puede no estar disponible
            pass


def reparar_retratos_mods(mods, us):
    """Campanas con `[retratos_reparar]` en su campana.toml (p. ej. Historia de Freezer: retratos 1464/1465 sin
    terminar): el zip lleva solo la receta y el retrato se rehace aqui con el data_cmn del propio jugador."""
    import tempfile  # noqa: PLC0415
    try:
        names = [n for n in sorted(os.listdir(mods)) if n != OUT_MOD and not mod_off(mods, n)
                 and os.path.isfile(os.path.join(mods, n, "campana.toml"))]
        todo = [n for n in names if "retratos_reparar" in open(os.path.join(mods, n, "campana.toml"), encoding="utf-8").read()]
        if not todo:
            return
        import campana  # noqa: PLC0415
        work = tempfile.mkdtemp(prefix="repretr_")
        try:
            for n in todo:
                k = campana.reparar_retratos(os.path.join(mods, n), us, work)
                log("retratos reparados de %s: %d" % (n, k))
        finally:
            shutil.rmtree(work, ignore_errors=True)
    except Exception as exc:  # noqa: BLE001  (no frena la construccion del roster)
        log("!! reparar retratos: %s" % exc)


# ---------------------------------------------------------------- montar solo al Heroe
# El personaje del Heroe se monta el ultimo y, justo antes, se guarda como iba el montaje (mods_cache/sin_heroe.pkl). Si solo
# cambia el (crear, editar o borrar un heroe) se parte de ahi: los demas archivos se enlazan del _roster anterior.
HEROE = "heroe_propio"


def sello_sin_heroe(srcs, trajes, ids, fijas, *extras):
    """Todo lo que decide el montaje de los demas. `fijas`: numeros de capsula, sin los del Heroe."""
    h = hashlib.sha1(inputs_hash([s for s in srcs if s[0] != HEROE] + [(n, d, None) for n, d, _ in trajes]).encode())
    for pieza in ("nimba_editor21.py", "nimba_curvas21.json", "apoyo_cac26.py", "remate_cac26.py", "hornada_support.py"):
        h.update(_file_tag(os.path.join(HERE, pieza)).encode())
    h.update(repr([sorted((k, v) for k, v in ids.items() if k != HEROE and v is not None),
                   sorted((k, v) for k, v in fijas.items() if not k.startswith(HEROE + "|")),
                   [t[0] for t in trajes], _EN_CRUDO, extras]).encode())
    return h.hexdigest()


def leer_sin_heroe(sello, publicado):
    """Estado guardado, si es de este mismo montaje y sus archivos siguen intactos en el _roster publicado; si no, None."""
    if os.environ.get("DBZ3_ROSTER_SIN_CACHE") == "1":
        return None
    try:
        import pickle  # noqa: PLC0415
        with open(os.path.join(CACHE_DIR, "sin_heroe.pkl"), "rb") as fh:
            if fh.read(40).decode("ascii") != sello:
                return None
            est = pickle.load(fh)
        for rel, tam, mt in est["archivos"]:
            st = os.stat(os.path.join(publicado, rel))
            if (st.st_size, st.st_mtime_ns) != (tam, mt):
                return None
        return est
    except Exception as exc:  # noqa: BLE001 (sin estado o roto: montaje completo)
        log("montaje completo: sin estado previo (%s)" % type(exc).__name__)
        return None


def guardar_sin_heroe(sello, est, out_dir):
    import pickle  # noqa: PLC0415
    flush_entries()
    est["archivos"] = []
    for base, _, files in os.walk(out_dir):
        for fn in files:
            p = os.path.join(base, fn)
            st = os.stat(p)
            est["archivos"].append((os.path.relpath(p, out_dir), st.st_size, st.st_mtime_ns))
    try:
        os.makedirs(CACHE_DIR, exist_ok=True)
        tmp = os.path.join(CACHE_DIR, "sin_heroe.tmp")
        with open(tmp, "wb") as fh:
            fh.write(sello.encode("ascii"))
            pickle.dump(est, fh, pickle.HIGHEST_PROTOCOL)
        os.replace(tmp, os.path.join(CACHE_DIR, "sin_heroe.pkl"))
    except (OSError, pickle.PicklingError, TypeError) as exc:
        log("aviso: el proximo cambio del Heroe rehara todo el plantel (%s)" % exc)


def enlazar_sin_heroe(est, publicado, out_dir):
    """Los archivos de los demas, del _roster publicado al nuevo: enlace duro (sin ocupar) o copia si el disco no lo admite.
    rueda.bin se copia: el montaje le anade registros al final. Lo demas no se vuelve a escribir."""
    def poner(rel):
        a, b = os.path.join(publicado, rel), os.path.join(out_dir, rel)
        os.makedirs(os.path.dirname(b), exist_ok=True)
        if rel != "rueda.bin":
            try:
                return os.link(a, b)
            except OSError:
                pass
        shutil.copy2(a, b)
    list(_POOL.map(poner, [x[0] for x in est["archivos"]]))


def build(a):
    global CACHE_IMAGENES, CACHE_DIR
    mods = a.mods or default_mods()
    us = a.us or default_us()
    coherente = getattr(a, "dlcb1_coherente", False)
    out_dir = os.path.join(mods, OUT_MOD)
    CACHE_IMAGENES = os.path.join(os.path.dirname(os.path.abspath(mods)), "mods_cache", "retratos")
    CACHE_DIR = os.path.join(os.path.dirname(os.path.abspath(mods)), "mods_cache")
    gritos.PACKETS_DIR = os.path.join(CACHE_DIR, "gritos")
    import sb_voces  # noqa: PLC0415  (ADX de las voces de SB/IW: misma cache por contenido)
    sb_voces.CACHE_DIR = os.path.join(CACHE_DIR, "adx")
    reparar_retratos_mods(mods, us)
    srcs = source_mods(mods)
    biblioteca = os.environ.get("DBZ3_CATALOGO_PERSONAJES")
    lecturas = set()
    escenas_biblioteca = []
    if biblioteca:
        import biblioteca_personajes
        prestados, firma_biblioteca = biblioteca_personajes.consultar(mods, biblioteca)
        lecturas = {n for n, _, _ in prestados}
        srcs.extend(prestados)
        log("Biblioteca local en lectura: " + ", ".join(sorted(lecturas)))
    srcs = [s for s in srcs if ficha_nativa(s) is not False]
    trajes = traje_mods(mods)
    import prilin20
    danza = prilin20.preparar(mods, mod_off)
    if not srcs and not trajes and not danza:
        # Fuentes presentes pero ilegibles: no retirar el roster que funcionaba.
        if any(not mod_off(mods, n) and
               any(os.path.isfile(os.path.join(mods, n, f)) for f in
                   ("personaje.toml", "traje.toml")) for n in os.listdir(mods) if n != OUT_MOD):
            raise ValueError("ninguna fuente valida: _roster anterior conservado")
        if os.path.isdir(out_dir):
            sin_reparto = not os.path.isfile(os.path.join(mods, IDS_FILE))
            if coherente:
                reservas = ids_del_roster(mods) if sin_reparto else None
                caps_previas = capsulas_del_roster(mods)    # antes de apartar el _roster
                retiro = TreePublish(out_dir)
                try:
                    retiro.retire(lambda: guardar_reparto(mods, reservas, {}, caps_previas) if sin_reparto else None)
                finally:
                    retiro.finish()
            else:
                if sin_reparto:
                    guardar_reparto(mods, ids_del_roster(mods), {})
                retire_tree(out_dir)
                log("sin personajes nuevos activos: _roster apartado en mods_respaldo")
        elif not coherente:
            log("sin personajes nuevos activos")
        if coherente:
            _aviso_dlcb1("no se pudieron guardar los avisos", lambda: guardar_avisos(mods))
        else:
            guardar_avisos(mods)
        return 0
    ids, mapa, orden = plan_ids(mods, srcs)
    trajes, orden = ordenar_trajes(trajes, orden)
    try:      # ports de IW importados antes: barras de ki y golpes ajenos del ejecutable de IW (una vez, queda en su toml)
        import importar  # noqa: PLC0415
        importar.iw_actualizar_mods([s for s in srcs if s[0] not in lecturas])
    except Exception as e:  # noqa: BLE001
        log("aviso: datos de IW sin actualizar (%s)" % e)
    digest = inputs_hash(srcs + [(n, d, None) for n, d, _ in trajes])
    if biblioteca:
        digest = hashlib.sha1(f"{digest}|biblioteca:{firma_biblioteca}".encode()).hexdigest()
    if danza:
        if not os.path.isfile(os.path.join(us_dir(us), 'data_usi.afs')):
            raise ValueError('Prilin requiere la versión US. Desactiva el paquete para jugar en otra región.')
        digest = prilin20.huella(digest, danza[1])
    # La técnica es opcional. build_trajes sigue siendo el único dueño del traje.
    privado_ar = None
    if any(n.casefold() == "ar_trunks20" for n, _, _ in trajes + srcs):
        import ar_remate21
        try:
            privado_ar = ar_remate21.preparar(trajes, srcs)
            if privado_ar and not os.path.isfile(swap_b3.base.XBCOMPRESS):
                raise ValueError("falta el compresor LZX local")
        except Exception as exc:  # noqa: BLE001 (pieza opcional: sin técnica, el elenco sigue)
            log("aviso: ar_trunks20 sin Burning Attack (%s)" % exc)
            privado_ar = None
        if privado_ar:
            inicio_ar = inicio_cmn_rueda(mods)
            digest = ar_remate21.huella(digest, inicio_ar)
    rueda = rueda_ampliada(mods)
    # ACTA_9 (F2): saltar las entradas de data_cmn que ya usan otros mods (los mapas B2/IW ocupan 5000-5171). Antes solo con la
    # rueda ancha: con ~100 paquetes los personajes de la ultima pagina caian en 5000-5008/5023/5031/5068 y el juego cargaba el
    # fichero de un mapa en vez de su retrato/modelo (retrato sin cabecera #AZT -> cierre 0xC0000005 al pasar el cursor por ellos).
    # Solo con rueda ancha o roster paginado (>MAX_CELDAS): en lotes pequenos no hay colision y el reparto de siempre se conserva (BDK_final lo exige).
    # Nunca antes de 8192: 6000-8191 es de las historias del Heroe (campana.py CMN_HI). Si el reparto dependiera de donde caen,
    # crear un heroe moveria los numeros de todos y obligaria a rehacer el plantel entero.
    inicio_cmn = max(8192, inicio_cmn_rueda(mods)) if (rueda or len(srcs) > MAX_CELDAS) else 0
    # El juego enciende la rueda sin topes si un recurso no cabe en 8192 (roster_ext.cpp): con data_cmn desde 8192 el traje AR tambien.
    ancha = rueda or bool(inicio_cmn)
    if rueda or inicio_cmn:
        digest = hashlib.sha1((digest + f'|rueda=3:{inicio_cmn}').encode()).hexdigest()
    escenas_heroes = False
    if any(os.path.isfile(os.path.join(d, 'moveset', 'heroes.sdb')) for _, d, _ in srcs):
        escenas_heroes = True  # de serie encendidas, igual que el cvar de sdbh.inl; solo las apaga el jugador
        try:
            cfg = toml_file(os.path.join(os.path.dirname(os.path.abspath(mods)), 'dbz3_user.toml'))
            escenas_heroes = cfg.get('dbz3_sdbh_escenas') is not False
        except (OSError, ValueError):
            pass
        digest = hashlib.sha1(f'{digest}|escenas_sdbh={int(escenas_heroes)}'.encode()).hexdigest()
    marea_activa = False
    if any(n == 'heroe_propio' and c.get('marea20') for n, _, c in srcs):
        try:
            ajustes = toml_file(os.path.join(os.path.dirname(os.path.abspath(mods)), 'dbz3_user.toml'))
            marea_activa = (ajustes.get('dbz3_cac_majin_ult20') is True and
                            ajustes.get('dbz3_heroe_tecnicas_v2', True) is True and
                            ajustes.get('dbz3_modo_competitivo') is not True)
        except (OSError, ValueError):
            pass
        h = hashlib.sha1((digest + '|marea20=' + str(marea_activa)).encode())
        if marea_activa:
            for pieza in ('marea20.py', 'marea_pose.py', 'marea_plano.py'):
                with open(os.path.join(HERE, pieza), 'rb') as fuente:
                    h.update(fuente.read())
        digest = h.hexdigest()
    if any(c.get('nimba21') for _, _, c in srcs):
        h = hashlib.sha1(digest.encode())
        for pieza in ('nimba_editor21.py', 'nimba_curvas21.json'):
            try:
                with open(os.path.join(HERE, pieza), 'rb') as fuente:
                    h.update(fuente.read())
            except OSError:
                h.update(b'incompleto')
        digest = h.hexdigest()
    for clave, fuente in (("apoyo_cac26", "apoyo_cac26.py"), ("cac_genkidama26", "remate_cac26.py")):
        if any(c.get(clave) is True for _, _, c in srcs):
            digest = hashlib.sha1((digest + _file_tag(os.path.join(HERE, fuente))).encode()).hexdigest()
    postura_cac18 = False
    if any(c.get("cac18_giro_pecho") or c.get("cac18_postura") for _, _, c in srcs):
        try:
            cfg = toml_file(os.path.join(os.path.dirname(os.path.abspath(mods)), "dbz3_user.toml"))
            postura_cac18 = cfg.get("dbz3_cac18_postura") is True
        except (OSError, ValueError):
            pass
        digest = hashlib.sha1(f"{digest}|cac18v2={int(postura_cac18)}".encode()).hexdigest()
    if any("prenda" in c for _, _, c in trajes):
        try:
            xv = import_traje_xv2()
            ruta = xv.L.buscar_xv2()
            archivos = [] if not ruta else [xv.Path(ruta), *sorted(xv.Path(ruta).parent.glob("data*.cpk"))]
            sello = [(str(p), p.stat().st_size, p.stat().st_mtime_ns) for p in dict.fromkeys(archivos)]
            sello.append(hashlib.sha256(xv.Path(xv.__file__).read_bytes()).hexdigest())
        except (ImportError, OSError) as exc:
            sello = [str(exc)]
        digest = hashlib.sha1((digest + repr(sello)).encode()).hexdigest()
    # el reparto entra en el sello: si cambia un ID u orden de trajes, se vuelve a montar
    digest = hashlib.sha1((digest + json.dumps([ids, [t[0] for t in trajes]], sort_keys=True)).encode()).hexdigest()
    if os.path.isfile(os.path.join(mods, "formas_port.toml")):   # parejas/ajustes de formas_port: cambiarlas vuelve a montar
        digest = hashlib.sha1((digest + json.dumps(formas_port_toml(mods), sort_keys=True)).encode()).hexdigest()
    stamp = os.path.join(out_dir, "build.hash")
    if not a.force and os.path.isfile(stamp) and open(stamp).read().strip() == digest:
        if coherente:
            validate_roster(out_dir)
            guardar_reparto(mods, mapa, orden, capsulas_fijas(mods))
            return 0
        guardar_reparto(mods, mapa, orden)
        log("_roster al dia (%d personajes)" % len(srcs))
        return 0
    target_dir = out_dir
    txn = None
    work = work_dir("roster_")
    global _POOL
    from concurrent.futures import ThreadPoolExecutor  # noqa: PLC0415
    _POOL = ThreadPoolExecutor(max_workers=max(2, (os.cpu_count() or 4)))
    try:
        us = us_dir(us)     # aqui y no arriba: sin personajes no hace falta el juego
        asegurar_copias_pt_ja(us)
        cmn = Afs(os.path.join(us, "data_cmn.afs"), work)
        # EU/PAL no trae data_usi.afs (su ingles es data_eng, misma estructura): se parte de
        # data_eng; lo escrito en data_usi no lo lee el juego EU (inofensivo).
        usi_path = os.path.join(us, "data_usi.afs")
        usi = Afs(usi_path if os.path.isfile(usi_path) else os.path.join(us, "data_eng.afs"), work)
        txn = TreePublish(target_dir)
        out_dir = str(txn.stage)
        stamp = os.path.join(out_dir, "build.hash")
        next_fid = max(inicio_cmn, len(cmn.index))
        sel = bytearray(usi.entry(SELECT_ENTRY))
        texs = azt_textures(sel)
        icon_tex = texs[ICON_TEX]
        icon_img = azt_read(sel, icon_tex)
        icon_orig = icon_img.copy()
        icon_k = icon_tex["hd"][0] / icon_tex["logical"][0]
        icons = Packer(icon_tex, 56, 56, free_regions(icon_tex))
        name_items = []
        atlas_extra = []        # atlas de iconos cuando el nativo se llena
        ojos_strips = []        # franjas de ojos 252x60 por personaje (ojos = [@oK] en roster.toml)
        tor_icons = []          # iconos 84x84 de las celdas nuevas: tiras del Torneo (S5-I1, issue #33)
        free = ALL_IDS
        toml = ["# GENERADO por mod center hd/roster_build.py (no editar: se regenera).", ""]
        manifest = []
        parejas_toml, ajustes_fp = formas_port_toml(mods)   # [ajustes] capsulas_sin_tope (SLOTS_PJ-06)
        # La danza se escribe al final, pero su ID debe quedar libre desde el primer personaje.
        caps = Capsules(usi, cmn, capsulas_fijas(mods), sin_tope=ajustes_fp.get("capsulas_sin_tope") is True,
                        rueda=rueda, dispersas=(prilin20.ID,) if danza else ())
        own_caps, first_new = {}, caps.next_id
        voice_out = voces.VoiceWriter(us, out_dir)
        iw_voices = None
        b1_cache = {}
        langs = {k: Afs(os.path.join(us, "lang_%s.afs" % k), work) for k in ("usa", "jpn")}
        poses = []
        next_lang = max(len(x.index) for x in langs.values())
        steps = len(srcs) + 2
        ports_montados = {}     # lo montado de cada port, para formas_port de los que vienen detras
        por_clave = {c.get("origen_clave"): n for n, _, c in srcs if c.get("origen_clave")}
        parejas = dict(FORMAS_PORT_AUTO, **parejas_toml)
        for n, _, c in srcs:       # parejas conocidas con los dos ports activos (un toml puede pedir otra cosa)
            auto = parejas.get(c.get("origen_clave"))
            if auto and "formas_port" not in c and all(not k or k in por_clave for k in auto):
                c["formas_port"] = [por_clave.get(k, "") for k in auto]
            elif c.get("formas_port"):   # en personaje.toml vale la carpeta del mod o su clave ("c:gogeta ss4")
                c["formas_port"] = [por_clave.get(k, k) for k in c["formas_port"]]
            if c.get("formas_port") and ajustes_fp.get("fx_mezcla") is True:
                c["_fx_mezcla"] = True
        srcs = sorted(srcs, key=lambda s: bool(s[2].get("formas_port")))   # estable: solo mueve a los que lo usan
        # Los demas, un corte (None) y el Heroe. Con el estado guardado se entra directamente por el Heroe.
        otros_idiomas = []   # cada uno con su carpeta de trabajo: se descomprimen a la vez (poner_idioma)
        for lk in DATA_LANGS:
            if os.path.isfile(os.path.join(us, "data_%s.afs" % lk)):
                os.makedirs(os.path.join(work, lk))
                otros_idiomas.append(("data_%s.afs" % lk, Afs(os.path.join(us, "data_%s.afs" % lk), os.path.join(work, lk))))

        def sello_base(fijas):
            return sello_sin_heroe(srcs, trajes, ids, fijas, us, biblioteca and firma_biblioteca, bool(danza), rueda, inicio_cmn,
                                   escenas_heroes, postura_cac18, parejas_toml, ajustes_fp)
        heroe = [s for s in srcs if s[0] == HEROE and not s[2].get("formas_port")]
        est = None if a.force else leer_sin_heroe(sello_base(caps.fijas), target_dir)
        orden_montaje = [s for s in srcs if s not in heroe] + [None] + heroe
        if est:
            enlazar_sin_heroe(est, target_dir, out_dir)
            (next_fid, next_lang, voice_out.next, icons.slots, icon_img, name_items, atlas_extra, ojos_strips, tor_icons, toml,
             manifest, own_caps, poses, escenas_biblioteca) = est["montaje"]
            vars(caps).update(est["capsulas"])
            AVISOS[:] = est["avisos"] + AVISOS
            orden_montaje = heroe
            log("solo el Heroe: %d archivos de los demas, del montaje anterior" % len(est["archivos"]))
        for k_src, src in enumerate(orden_montaje, len(srcs) + 1 - len(orden_montaje)):
            if src is None:
                progress(k_src, steps, "trajes")
                next_fid = build_trajes(trajes, cmn, out_dir, next_fid, work, toml, manifest, ojos_strips, ids, rueda_ar=ancha)
                caps.escribir_bancos(out_dir, work, otros_idiomas)
                guardar_sin_heroe(sello_base(caps.fijas), dict(
                    montaje=(next_fid, next_lang, voice_out.next, icons.slots, icon_img, name_items, atlas_extra, ojos_strips,
                             tor_icons, toml, manifest, own_caps, poses, escenas_biblioteca),
                    capsulas={k: getattr(caps, k) for k in caps.ESTADO}, avisos=list(AVISOS)), out_dir)
                continue
            name, d, c = src
            nombre = c.get("nombre", name)
            progress(k_src, steps, nombre)
            cid = ids[name]
            if cid is None:
                continue          # sin ID o sin casilla: plan_ids ya dio el aviso
            b2_orig = None
            try:
                donor = int(c.get("donante", 21))
                # POST 12/11: tambien con moveset propio si el modelo no es un Trunks de B2 (Gotenks B2 de
                # `importar b2`, XGTX, traia moveset y se saltaba la guarda: mismo read 0x20 en sub_820FB0D0,
                # descriptor nulo del bloque asset+76). Trunks L de B2 (XTR*) con la ficha de 8 combate bien.
                if (c.get("origen_fuente") == "b2" and donor == 8 and c.get("guarda_donante_b2", True)
                        and (not c.get("moveset") or not str(c.get("origen_clave", "")).startswith("XTR"))):
                    # GUARDA (Fat/Ghost Gotenks): la ficha de combate del donante Trunks (B3) con
                    # un modelo de B2 deja nula la tabla del asset en el reset (read 0x20). La
                    # ficha de 0 (Goku) es compatible; el moveset se porta del Trunks de B2.
                    b2_orig, donor = donor, 0
                    log("   %s: guarda: donante 8 incompatible con modelo B2; ficha de 0 y moveset B2 de 8" % name)
                dn = IDS[donor]
                if not dn.get("models"):
                    raise ValueError("donante sin modelos")
            except (ValueError, TypeError, KeyError) as exc:
                log("!! %s: donante no valido (%s): omitido" % (name, exc))
                continue
            # modelos
            files = c.get("modelos", [])
            if not files:
                log("!! %s: sin modelos" % name)
                continue
            try:
                per = int(c.get("modelos_por_traje", 1))
                if not 1 <= per <= 8:
                    raise ValueError("modelos_por_traje debe ser 1..8")
                nforms, mforma, form_lines = forms_config(c, dn, per, donor, name)
            except (ValueError, TypeError, KeyError) as exc:
                log("!! %s: formas no validas (%s): omitido" % (name, exc))
                continue
            model_fids, heights, prefixes, hds = [], [], [], []
            first_hd = None
            hdbs = []
            try:              # un modelo que no se puede leer no tumba el montaje de los demas
                raws = []
                for rel in files:
                    if c.get("ficha_nativa") is not None:   # modelo del juego tal cual: solo para pintar la casilla
                        raws.append(cmn.entry(int(rel[6:])))
                        continue
                    with open(os.path.join(d, rel), "rb") as fh:
                        raws.append(fh.read())
                # Heroes con un banco por forma: el kit ya pone cada banco a la talla de su modelo (importar.py).
                if c.get("moveset") and c.get("altura", True) and not (
                        c.get("origen_fuente") == "sdbh" and len(c["moveset"]) > 1):
                    try:
                        raws = forms_height_fixed(raws, per, load_bin(os.path.join(d, c["moveset"][0]), work),
                                                  cmn, dn, name)
                    except Exception as e:  # noqa: BLE001
                        log("   %s: aviso: altura de las formas sin ajustar (%s)" % (name, e))
                try:
                    raws = pies_fixed(raws, per, c, d, cmn, dn, work, name)
                except Exception as e:  # noqa: BLE001
                    log("   %s: aviso: pies sin ajustar (%s)" % (name, e))
                for rel, raw in zip(files, raws):
                    hdbs.append(b3_ramps(to_hd(raw, work), name, c))
            except Exception as e:  # noqa: BLE001
                log("!! %s: modelo no valido (%s): personaje omitido" % (name, e))
                continue
            for hdb in hdbs:
                first_hd = first_hd or hdb
                hds.append(hdb)
                labels, height = skeleton(hdb, work)
                prefixes.append(prefix(labels))
                heights.append(height)
                if c.get("ficha_nativa") is not None:   # su entrada del juego, sin copiarla
                    model_fids.append(int(files[len(model_fids)][6:]))
                    continue
                write_entry(out_dir, "data_cmn.afs", next_fid, hdb, work)
                model_fids.append(next_fid)
                next_fid += 1
            # ayudante de la definitiva con modelo propio (Giru en la de Pan): un modelo mas al final de cada traje
            fid_ayudante = None
            if c.get("ayudante"):
                try:
                    with open(os.path.join(d, c["ayudante"]), "rb") as fh:
                        hdb = b3_ramps(to_hd(fh.read(), work), name, c)
                    write_entry(out_dir, "data_cmn.afs", next_fid, hdb, work)
                    fid_ayudante, next_fid = next_fid, next_fid + 1
                except Exception as e:  # noqa: BLE001
                    log("   %s: aviso: ayudante sin modelo (%s)" % (name, e))
            # bocas: misma estructura que el donante (trajes x bocas por traje); cada una
            # re-etiquetada con el prefijo de huesos de su forma (RCM_M_JAW -> GRD_M_JAW)
            ncos = max(1, len(files) // per)
            lpc = max(1, dn.get("lips_per_costume", 1))
            own_lips = c.get("bocas", [])
            dper = max(1, dn["models_per_costume"])
            lips_fids, lips_cache = [], {}
            if c.get("ficha_nativa") is not None:   # las bocas del juego de ese modelo
                own_lips, lips_fids = None, [c["_bocas_nativas"]] * (ncos * lpc)
            if own_lips:                # bocas propias: una por forma, repetidas por traje
                own = []
                for rel in own_lips:
                    write_entry(out_dir, "data_cmn.afs", next_fid, load_bin(os.path.join(d, rel), work), work)
                    own.append(next_fid)
                    next_fid += 1
                lips_fids = [own[min(kk, len(own) - 1)] for _ in range(ncos) for kk in range(lpc)]
            for cidx in range(0 if own_lips or lips_fids else ncos):
                for kk in range(lpc):
                    mi = cidx * per + min(kk, per - 1)
                    src = dn["lips"][kk]
                    key = (src, prefixes[mi])
                    if key not in lips_cache:
                        lips = cmn.entry(src)
                        dpfx = prefix(skeleton(cmn.entry(dn["models"][min(kk, dper - 1)]), work)[0])
                        if prefixes[mi] and dpfx and len(prefixes[mi]) == len(dpfx):
                            lips = lips.replace((dpfx + "_").encode(), (prefixes[mi] + "_").encode())
                        write_entry(out_dir, "data_cmn.afs", next_fid, lips, work)
                        lips_cache[key] = next_fid
                        next_fid += 1
                    lips_fids.append(lips_cache[key])
            heights = heights[::per]   # altura de la forma base
            # icono, rotulo y retratos (render del modelo, arte del modder o terminados)
            ui = os.path.join(d, "ui")
            tpl_fids = DB["data_cmn_portrait_by_slot"][dn["slot"] if dn["slot"] < 39 else 21]
            tpls = [cmn.entry(tpl_fids[v] & 0xFFFF) for v in (0, 1)]
            try:
                ic, pors, notes = select_images(c, ui, first_hd, portrait_size(tpls[0]), fetch=cmn.entry)
            except Exception as e:  # noqa: BLE001
                log("!! %s: %s" % (name, e))
                continue
            missing_por = [v + 1 for v in (0, 1) if pors[v] is None and not
                           os.path.isfile(os.path.join(ui, "retrato_p%d.png" % (v + 1)))]
            if missing_por:
                log("!! %s: faltan retratos terminados %s: omitido" % (name, missing_por))
                continue
            for n_ in notes:
                log("   %s: %s" % (name, n_))
            # <= 256 px: la plantilla ancha (512) no se ve en la rueda (nombres largos sin rotulo, visto 2026-10-18);
            # un nombre largo se estrecha para caber en la de 256
            # 232 de esos 256: con mas, el final («Great Saiyaman 3») se sale de la placa del nombre (27/12)
            nm = np.array(make_name(nombre, 48, 232))
            # retratos P1/P2 (plantilla: los del slot del donante)
            por = []
            for v in (0, 1):
                ready = os.path.join(ui, "retrato_p%d.png" % (v + 1))   # retrato ya hecho (512x512)
                data = (portrait_ready(tpls[v], Image.open(ready)) if pors[v] is None
                        else portrait_bin(tpls[v], pors[v]))
                write_entry(out_dir, "data_cmn.afs", next_fid, data, work)
                por.append(next_fid)
                next_fid += 1
            franja = franja_ojos(ui, name)
            # el Heroe va el ultimo y siempre tiene su sitio entre los residentes
            if rueda and len(name_items) >= RUEDA_RESIDENTES - (name != HEROE):
                imagenes = imagenes_rueda(out_dir, ic, nm, franja)
            else:
                try:
                    ix, iy = icons.take()
                    icon_tex_id = ICON_TEX
                    px, py = int(round(ix * icon_k)), int(round(iy * icon_k))
                    icon_img[py:py + ic.shape[0], px:px + ic.shape[1]] = ic
                except RuntimeError:
                    ix, iy, icon_tex_id = icono_extra(atlas_extra, ic)
                tpl = NAME_TEX_TEMPLATES[0] if nm.shape[1] <= 256 else NAME_TEX_TEMPLATES[1]
                canvas = np.zeros((64, 256 if tpl == NAME_TEX_TEMPLATES[0] else 512, 4), np.uint8)
                canvas[:nm.shape[0], :nm.shape[1]] = nm
                nw = int(np.ceil(nm.shape[1] / 1.5))
                name_slot, tor_k = len(name_items), len(tor_icons)
                name_items.append((canvas, (nw, 32), (nm.shape[1], 48), tpl))
                tor_icons.append(ic)
                tx = 56 * (tor_k % 5)
                imagenes = ["icono = %s" % toml_list([icon_tex_id, ix, iy, ix + 56, iy + 56]),
                            "rotulo = %s" % toml_list(["@%d" % name_slot, 0, 0, nw, 32]),
                            "torneo_icono = %s" % toml_list(["@s%d" % (tor_k // 5), tx, 0, tx + 56, 56]),
                            "torneo_rotulo = %s" % toml_list(["@t%d" % name_slot, 0, 0, nw, 32])]
                if franja is not None:
                    imagenes.append("ojos = [%s]" % ojos_marca(ojos_strips, franja))
            imagenes += ojos_variantes(ui, name, ojos_strips)
            # cara de la barra de vida: una por forma (render de su modelo o ui/hud*.png)
            hud_tpl = cmn.entry(dn.get("hud_face") or IDS[0]["hud_face"])
            nf = nforms      # "formas" se escribe siempre: no hace falta contar las caras del molde
            try:
                huds = hud_images(c, ui, [hds[min(len(hds) - 1, mforma[f] if f < len(mforma) else min(f, per - 1))]
                                          for f in range(nf)], fetch=cmn.entry)
                write_entry(out_dir, "data_cmn.afs", next_fid, hud_bin(hud_tpl, huds), work)
                hud_line = ["hud_cara = %d" % next_fid]
                next_fid += 1
            except Exception as e:  # noqa: BLE001
                log("   %s: sin cara de la barra de vida (%s)" % (name, e))
                hud_line = []
            # moveset / camara / tecnicas propios (si no, los del donante)
            extra = list(hud_line)
            # capsulas: propias ([[capsula]]), las del donante o las de un port de IW
            cam_fid_esc = None
            cam_rel = c.get("camara")
            import ghf_compat
            ghf = ghf_compat.conocido(name, c, hds)
            usar_escenas = escenas_heroes and (not ghf or (cam_rel and ghf_compat.escenas_completas(d)))
            # ASTRA-30: con las escenas de Heroes (cvar dbz3_sdbh_escenas) la camara con el dano de la definitiva en su SPX,
            # solo si el mod trae el juego completo (heroes.sdb, xml_camara.bin y un xml_formaN.bin por banco).
            if usar_escenas and cam_rel and all(os.path.isfile(os.path.join(d, rel)) for rel in
                    ['moveset/heroes.sdb', 'moveset/xml_camara.bin'] +
                    ['moveset/xml_forma%d.bin' % (i + 1) for i in range(len(c.get("moveset", [])))]):
                cam_rel = 'moveset/xml_camara.bin'
                log('   %s: camara con el dano de las escenas de Heroes' % name)
                # ASTRA-30 F: la capsula de definitiva propia tambien va tras la opcion.
                extra_caps = os.path.join(d, 'moveset', 'xml_capsulas.toml')
                if os.path.isfile(extra_caps):
                    base, nuevas = list(c.get('_capsulas', [])), read_caps(extra_caps)
                    if name == "TRF_v3":
                        # Conserva el ID anterior y su gemela de combate para las partidas
                        # guardadas. En la lista de serie se equipa solo la cápsula XML.
                        xml = {(a.get("reemplaza"), a.get("nombre")) for a in nuevas if a.get("tipo") == "definitiva"}
                        base = [dict(a, equipada=False)
                                if a.get("tipo") == "definitiva" and (a.get("reemplaza"), a.get("nombre")) in xml
                                else a for a in base]
                    c = dict(c, _capsulas=ghf_compat.combinar(base, nuevas) if ghf else base + nuevas)
                    log('   %s: capsulas de las escenas de Heroes (%s)' % (name, os.path.basename(extra_caps)))
                if os.path.isfile(os.path.join(d, 'moveset', 'xml_focos.bin')):
                    c = dict(c, _heroes_spx=True)
            cam = load_bin(os.path.join(d, cam_rel), work) if cam_rel else None
            banco_marea = None
            if (marea_activa and name == 'heroe_propio' and c.get('marea20') and 44 <= cid < 64
                    and os.path.basename(os.path.normpath(us)).lower() == 'us'):
                region_marea = os.path.basename(os.path.normpath(us)).lower()
                try:
                    import marea20
                    banco_marea, cam, c = marea20.compilar(name, d, c, cid, cmn, first_hd, region_marea)
                except (ValueError, KeyError, OSError, ImportError) as error:
                    log("!! %s: Nudo de Marea inactivo (%s)" % (name, error))
            if cam is not None and dn.get("cam") is not None:
                cam, npad = cam_pad_clips(cam, cmn.entry(dn["cam"]))
                if npad:
                    log("   %s: camara: %d clips del donante anadidos al final (tenia menos que el)" % (name, npad))
            n_new = len(caps.new)
            caps.nforms = nforms
            cap_lines, cam, notes = caps.character(name, cid, donor, c, cam, cmn)
            cam_cac10 = None
            if (cam is None and c.get("cac_genkidama26") is True and donor == 0
                    and name.startswith("heroe_") and (c.get("celda") is not False or name == "heroe_propio")
                    and os.path.basename(os.path.normpath(us)).lower() == "us"
                    and not any(c.get(k) for k in ("moveset", "formas_de", "formas_donante",
                                                  "equipo", "ficha_nativa", "marea20", "nimba21"))):
                try:
                    import remate_cac26
                    cam_cac10 = remate_cac26.aplicar(cmn.entry(dn["cam"]), capsulas)
                except (ValueError, KeyError, OSError, ImportError, struct.error) as error:
                    log("   %s: Genki Dama nativa conservada (%s)" % (name, error))
                else:
                    notes.append("Genki Dama CaC: el remate ganador aplica daño nativo")
            if banco_marea is not None:
                if len(caps.new) != n_new + 1:
                    raise ValueError("Nudo de Marea sin cápsula privada")
                extra.append("marea20_capsula = %d" % caps.new[n_new][0])
            own_caps[cid] = {x[0] for x in caps.new[n_new:]}
            # moveset por forma; el mismo fichero en varias formas se escribe una vez (con uno
            # solo, las demas formas usan el de la forma 1, como el SSJ de Gohan adulto)
            anm_rels = list(c.get("moveset", []))
            if usar_escenas and os.path.isfile(os.path.join(d, 'moveset', 'heroes.sdb')):
                alternos = ['moveset/xml_forma%d.bin' % (i+1) for i in range(len(anm_rels))]
                if alternos and all(os.path.isfile(os.path.join(d, rel)) for rel in alternos):
                    anm_rels = alternos
                    log('   %s: poses por pista XML de Heroes' % name)
            uniq = list(dict.fromkeys(anm_rels))
            if banco_marea is not None:
                anm_rels = uniq = ['marea20']
                anm_bins = [banco_marea]
            else:
                anm_bins = [load_bin(os.path.join(d, rel), work) for rel in uniq]
            try:
                anm_bins = anm_pies_fixed(anm_bins, c, cmn, dn, name, first_hd)
            except Exception as e:  # noqa: BLE001
                log("   %s: aviso: pies (var) sin ajustar (%s)" % (name, e))
            anm_bins = [anm_giros_dos_claves(b) for b in anm_bins]
            if c.get("origen_fuente") == "sdbh" and anm_bins:
                # El kit de Heroes deja el autor de cada clip = la casilla pedida (factor de cadera del motor 1,
                # awo_tools/altura.autor_destino). Si la casilla final es otra, solo se reetiqueta: sin esto el motor
                # aplicaria H[final]/H[pedida]. Una casilla de pagina (>= 64) corre en una casilla invitada (22-26, 31,
                # 44-63, src/ids_registry.h), todas con H 1: ahi el autor es 44 (H[64..105] no es 1, daria x1,85).
                import altura  # noqa: PLC0415
                anm_bins = [altura.autor_destino(b, cid if cid < 64 else 44)[0] for b in anm_bins]
            if caps.grafts.get(-1) and anm_bins:     # golpes de IW que estaban en 0x258/0x358
                moves = caps.grafts.pop(-1)
                anm_bins = [csk_copy_codes(b, moves) for b in anm_bins]
            try:
                # tecnicas = "donante": las del donante aunque el moveset sea de la fuente (Yamcha amarillo de IW: su
                # BSP de IW pedia efectos que no existen en la definitiva y el juego se cerraba; sus tres tecnicas son
                # las mismas que las del Yamcha del juego)
                bsp = (load_bin(os.path.join(d, c["tecnicas"]), work)
                       if c.get("tecnicas") and c["tecnicas"] != "donante" else None)
                if bsp is not None and c.get("origen_fuente") == "iw" and c.get("origen_clave") in IW_TECNICAS_DONANTE:
                    bsp = None
                    log("   %s: tecnicas del donante (con su BSP de IW la definitiva del donante cerraba el juego)" % name)
            except Exception as e:  # noqa: BLE001 (un BSP ilegible no tumba el montaje de todos)
                log("   %s: aviso: tecnicas propias ilegibles (%s): las del donante" % (name, e))
                bsp = None
            if bsp:
                bsp, n6 = bsp_bank6_fix(bsp, cmn.entry(dn["bsp"]))
                if n6:
                    log("   %s: tecnicas: %d efectos del banco 6 (que su donante no carga) con los del primer rayo"
                        % (name, n6))
                nres = bsp_resources(bsp)
                if nres > 64:      # la ranura guarda 64; el resto va a la tabla ampliada (src/tecnicas_ext.inl, 31/10)
                    log("   %s: tecnicas con %d recursos: necesita el exe de 31/10 o posterior" % (name, nres))
            if anm_bins and c.get("moveset"):
                # efectos del banco de grupo (AP7 clase 4 >= 300) que el donante no carga: puntero
                # nulo y el juego se cerraba (Final Flash de Vegeta GT pedia 352, del banco de
                # Freeza). Si el rayo esta en su BSP pasa a un codigo propio libre (< 300, se busca
                # en su BSP); si no, se quita. Los < 300 se quedan: van a su BSP.
                try:
                    loaded = set(common_fx(cmn))              # los que cargan todos (polvo, ki...)
                    for f in dn.get("anm", []):
                        if 0 <= f < len(cmn.index):           # formas que el donante no tiene en el disco
                            _, so, ss = capsulas.csk_child(cmn.entry(f))
                            loaded |= capsulas.csk_fx_values(cmn.entry(f)[so:so + ss])
                    used = set()
                    for b in anm_bins:
                        _, so, ss = capsulas.csk_child(b)
                        used |= capsulas.csk_fx_values(b[so:so + ss])
                    own_cst, own_cse = capsulas.bsp_fx_codes(bsp) if bsp else (set(), set())
                    bank = sorted(v for v in used if v >= capsulas.FX_GROUP_BANK and v not in loaded)
                    taken = used | loaded | own_cst | own_cse
                    free = (v for v in range(1, capsulas.FX_GROUP_BANK) if v not in taken)
                    remap = {v: next(free) for v in bank if v in own_cst}
                    drop = set(bank) - set(remap)
                    fixed = []
                    for b in anm_bins:
                        ck, so, ss = capsulas.csk_child(b)
                        csk = bytearray(b[so:so + ss])
                        capsulas.csk_remap_fx(csk, remap)
                        capsulas.csk_drop_fx(csk, used - drop | set(remap.values()))
                        fixed.append(capsulas.amb_rebuild(b, {ck: bytes(csk)}))
                    anm_bins = fixed
                    if remap:
                        bsp = capsulas.bsp_rename_cst(bsp, remap)
                        notes.append("rayos del banco de otro grupo pasados a su BSP: %s" % ", ".join(
                            "%d->%d" % kv for kv in sorted(remap.items())))
                    if drop:
                        notes.append("efectos que %s no carga, quitados (cerraban el juego): %s" % (
                            dn["name"], ", ".join(str(v) for v in sorted(drop))))
                except Exception as e:  # noqa: BLE001
                    notes.append("aviso: efectos sin revisar (%s)" % e)
                # moverse por el suelo: animaciones de IW/SB que suben la cadera (el port "flotaba"
                # al andar) bajan hasta el tobillo del reposo, si el donante las tiene apoyadas
                if c.get("altura", True) and first_hd:
                    try:
                        import altura  # noqa: PLC0415
                        sk = altura.skeleton(first_hd)
                        ref = (altura.skeleton(cmn.entry(dn["models"][0])), cmn.entry(dn["anm"][0]))
                        fixed, low = [], {}
                        # ports de IW: todos los codigos en que el donante pisa el suelo (Goku GT flotaba en 185 de
                        # ellos, auditoria10/A); ground_moves ya exige al donante apoyado en ese codigo
                        # I76: los codigos IW 0x280/0x282 son ataques aereos en Pan/Janemba;
                        # el codigo igual del donante en B3 no demuestra contacto con el suelo.
                        codes = (range(0x400) if c.get("origen_fuente") == "iw" and not iw_apoyo_verificado(c)
                                 else altura.GROUND_CODES)
                        for b in anm_bins:
                            b, rep = altura.ground_moves(b, sk, ref, codes=codes)
                            fixed.append(b)
                            low.update(rep)
                        anm_bins = fixed
                        if low:
                            notes.append("pies al suelo al moverse: cadera bajada en los codigos %s" % (
                                ", ".join("%d (%.2f)" % kv for kv in sorted(low.items()))))
                    except Exception as e:  # noqa: BLE001
                        notes.append("aviso: apoyo al moverse sin revisar (%s)" % e)
            if caps.hyper and anm_bins:
                try:
                    anim_from = caps.grafts.pop(-2, None)       # IW: su animacion de aura burst
                    anm_bins = [caps.graft_hyper(b, donor, cmn, anim_from, anm_bins[0]) for b in anm_bins]   # todas las formas
                    notes.append("modo hiper: animacion y efecto de Budokai 3 (los de %s)" % dn["name"])
                except Exception as e:  # noqa: BLE001
                    notes.append("aviso: sin injerto del modo hiper (%s)" % e)
            # IW: golpes con otra animacion en algunas formas (Kamehameha x10 del SSJ4 de Goku
            # GT): en el moveset de esa forma, el codigo de la entrada comun con la de su variante
            if caps.grafts and anm_bins:
                try:
                    anm_rels, uniq, anm_bins, rep = form_variants(anm_rels, uniq, anm_bins, caps.grafts)
                    notes += rep
                except Exception as e:  # noqa: BLE001
                    notes.append("aviso: variantes por forma sin injertar (%s)" % e)
            # tecnicas tras combo (P,P,P,P y E...) como las del donante: los ports no las traen
            if cam is not None and c.get("combos_tecnica", True):
                try:
                    dcam = cmn.entry(dn["cam"])
                    at, dat = capsulas.ccm_child(cam), capsulas.ccm_child(dcam)
                    ccm, rep = capsulas.add_combo_specials(cam[at[0]:at[0] + at[1]], dcam[dat[0]:dat[0] + dat[1]])
                    if rep:
                        cam = capsulas.amb_rebuild(cam, {next(k for k, e in enumerate(capsulas.amb_children(cam))
                                                              if e[0] == at[0] and e[1] == at[1]): ccm})
                        notes += rep
                except Exception as e:  # noqa: BLE001
                    notes.append("aviso: sin tecnicas tras combo (%s)" % e)
            # con formas pero sin P+K+G en su moveset (ports IW de Goku GT, Janemba...) no podria
            # transformarse: se pone la del donante, como con transformacion = "donante"
            auto_tr = (nforms > 1 and cam is not None and not capsulas.has_transform(cam)
                       and not c.get("equipo"))   # Tag Team: el relevo es SELECT, sin P+K+G
            if auto_tr:
                notes.append("%d formas sin P+K+G en su moveset: transformacion del donante" % nforms)
            if str(c.get("transformacion", "")).lower() == "donante" or auto_tr:
                try:
                    cam, anm_bins, rep = caps.graft_transform(cam, anm_bins, donor, cmn)
                    notes += ["transformacion del donante: " + r for r in rep]
                except Exception as e:  # noqa: BLE001
                    notes.append("aviso: sin transformacion del donante (%s)" % e)
            # definitiva con animaciones propias sobre la cinematica del donante (cinematica.py)
            if c.get("definitiva_animaciones") and anm_bins:
                try:
                    import cinematica  # noqa: PLC0415
                    with open(os.path.join(d, c["definitiva_animaciones"]), encoding="utf-8") as fh:
                        receta = json.load(fh)
                    done = [cinematica.aplicar(b, receta) for b in anm_bins]
                    anm_bins = [b for b, _ in done]
                    notes.append("definitiva con animaciones propias: %d codigos de la cinematica" % len(done[0][1]))
                except Exception as e:  # noqa: BLE001
                    notes.append("aviso: definitiva con las animaciones del donante (%s)" % e)
            # IW: su propio guion (#SPX) con las ordenes que B3 no tiene traducidas; guion = "donante" usa el del donante
            if (c.get("origen_fuente") == "iw" and cam is not None and anm_bins
                    and str(c.get("guion", "propio")).lower() != "donante"):
                try:
                    cam, rep = iw_guion_propio(cam, [o["id"] for o in caps.own if o["tipo"] == "definitiva"])
                    notes += rep
                except Exception as e:  # noqa: BLE001
                    notes.append("aviso: guion de IW sin traducir (%s)" % e)
            elif c.get("origen_fuente") == "iw" and cam is not None and anm_bins:
                try:
                    cam, anm_bins, rep = iw_guion_donante(cam, anm_bins, cmn.entry(dn["cam"]), cmn.entry(dn["anm"][0]))
                    notes += list(dict.fromkeys(rep))
                    if bsp:
                        cam, bsp, rep = iw_recursos_guion(cam, bsp, cmn.entry(dn["bsp"]))
                        notes += rep
                        if any("indice > 255" in r for r in rep):   # SLOTS_PJ-12b: tope del #SPX (1 byte), visible en el launcher
                            log("!! %s: el guion pide mas de 255 recursos de tecnicas (tope del juego): algunos efectos "
                                "de su definitiva no saldran" % name)
                except Exception as e:  # noqa: BLE001
                    notes.append("aviso: guion de IW sin cambiar por el del donante (%s)" % e)
            if ghf:
                try:
                    apoyo = c.get('altura', True) and c.get('pies', True) and not os.environ.get('DBZ3_SIN_PIES')
                    anm_bins, cam, nota = ghf_compat.ajustar(name, c, hds, anm_bins, cam, cid, apoyo)
                    notes.append(nota)
                except (ImportError, ValueError, IndexError, KeyError, struct.error, ArithmeticError) as exc:
                    notes.append('aviso: GHF sin calibrar (%s)' % exc)
            # El marcador ya usa hud_images sobre el modelo elegido. Conservar su prioridad
            # de foto y PNG. Sólo las posturas se añaden al banco privado de la plaza real.
            if c.get('nimba21'):
                try:
                    import nimba_editor21
                    banco_nimba = nimba_editor21.combate(sys.modules[__name__], name, c, cid, cmn,
                                                          first_hd, anm_bins, banco_marea is not None)
                except (ValueError, KeyError, OSError, ImportError, IndexError, struct.error) as error:
                    if donor == 36:
                        raise ValueError(f'{name}: montaje de Nimba con estilo 36 rechazado') from error
                    log("!! %s: postura de Nimba inactiva (%s)" % (name, error))
                else:
                    if donor == nimba_editor21.ESTILO_EXPORTADO:
                        cam_fid_esc, next_fid = donor_cam_scaled(cmn, dn, first_hd, out_dir, next_fid, work, name)
                        if cam_fid_esc is None:
                            raise ValueError(f'{name}: falta la cámara ajustada al cuerpo de Nimba')
                    anm_rels = uniq = ['nimba21']
                    anm_bins = [banco_nimba]
                    log("   %s: Nimba 21, reposo y guardia en plaza %d" % (name, cid))
            # todos (ports de IW incluidos) deben poder entrar en modo hiper y lanzar su definitiva
            try:
                fcam = cam if cam is not None else cmn.entry(dn["cam"])
                at = capsulas.ccm_child(fcam)
                for p in capsulas.hyper_check(fcam[at[0]:at[0] + at[1]], anm_bins or [cmn.entry(dn["anm"][0])]):
                    notes.append(("" if p.startswith("sin definitiva") else "aviso: ") + p)
            except Exception as e:  # noqa: BLE001
                notes.append("aviso: modo hiper sin comprobar (%s)" % e)
            for n_ in notes:
                log("   %s: %s" % (name, n_))
            anm = []
            # pose del select desde su moveset; pose_select = false la deja en la del donante
            # (el reposo de Gohan del Futuro, port de Shin Budokai, cerraba el juego en el select)
            if anm_bins and c.get("pose_select", True):
                poses.append((cid, reposo(anm_bins[0]), donor))
            fid_of, firmados = {}, {}
            for rel, ab in zip(uniq, anm_bins):
                if rel not in anm_rels:     # form_variants lo cambio por su copia injertada (SSJ4 de Goku GT)
                    continue
                # Solo la base XML. Otra forma puede ser idéntica (21G).
                # El select y los injertos de otros personajes conservan su propio banco.
                if not firmados and rel == "moveset/xml_forma1.bin":
                    ab = reposo_sdbh_us(ab, c, us)
                kf = anm_rels.index(rel)
                if c.get("origen_fuente") == "sdbh":
                    ab = caras_sdbh(ab, hds[min(len(hds) - 1, mforma[kf] if kf < len(mforma) else min(kf, per - 1))])
                firmados[rel] = apoyo_sdbh(ab, c, kf)
            if len(set(anm_rels)) == len(anm_rels) > 1:     # con dos formas en el mismo banco no hay fila propia que dar
                firmados.update(zip(anm_rels, apoyo_formas([firmados[r] for r in anm_rels], c)))
            for rel, ab in firmados.items():
                write_entry(out_dir, "data_cmn.afs", next_fid, ab, work)
                fid_of[rel] = next_fid
                next_fid += 1
            anm = [fid_of[rel] for rel in anm_rels]
            if not anm and b2_orig is not None and first_hd:
                # modelo de B2 + moveset de un donante B3: el ANM de B3 es de otro esqueleto y
                # el reset del luchador cae (read 0x20; Fat/Ghost Gotenks). Mejor el moveset de
                # B2 del donante, portado contra este modelo (la via que ya usa importar).
                try:
                    r = donor_b2_moveset(cmn, dn, raws, out_dir, next_fid, work, name, b2_orig)
                    if r:
                        afid, anm_hd, cam_hd, next_fid = r
                        anm = [afid]
                        cam = cam_hd
                        poses.append((cid, reposo(anm_hd), donor))
                except Exception as e:  # noqa: BLE001
                    log("   %s: aviso: moveset de B2 del donante sin portar (%s)" % (name, e))
            if not anm and c.get("altura", True):
                # moveset del donante: la cadera de sus animaciones esta hecha para sus piernas
                # (Guldo con las de Recoome flotaba); copia con la cadera ajustada al modelo
                try:
                    giros = cac18_giros(c.get("cac18_postura"), c.get("cac18_giro_pecho", 0)) if postura_cac18 else None
                    apoyo_general = None
                    if (c.get("apoyo_cac26") is True and len(hds) == per
                            and not (c.get("formas_de") or c.get("formas_donante"))):
                        formas_apoyo = [hds[mforma[f] if f < len(mforma) else min(f, per - 1)]
                                        for f in range(nforms)]
                        apoyo_general = c, formas_apoyo
                    anm, next_fid, first = donor_moveset_fixed(
                        cmn, dn, first_hd, out_dir, next_fid, work, name, giros, apoyo_general)
                    if first:
                        poses.append((cid, reposo(first), donor))
                    if cam is None:
                        cam_fid_esc, next_fid = donor_cam_scaled(
                            cmn, dn, first_hd, out_dir, next_fid, work, name, cam_cac10)
                        if cam_fid_esc is not None:
                            cam_cac10 = None
                except Exception as e:  # noqa: BLE001
                    log("   %s: aviso: altura del donante sin ajustar (%s)" % (name, e))
                    anm = []
            if anm:
                extra.append("anm = %s" % toml_list(anm))
            # siempre explicito: el runtime clampa con el las filas del donante que sobren
            # (sin la clave heredaba las formas del donante, aunque el port tuviera una sola)
            extra.append("formas = %d" % nforms)
            extra += form_lines
            # efectos de tecnicas propios (bsp, leido arriba) y/o color del ki (tono sobre los del donante)
            if c.get("ki_color") is not None:
                try:
                    bsp, cnt = colores.retint(bsp if bsp else cmn.entry(dn["bsp"]),
                                              colores.tono(c["ki_color"]))
                    log("   %s: color del ki %s (%d texturas, %d particulas)" % (
                        name, c["ki_color"], cnt["texturas"], cnt["particulas"]))
                except Exception as e:  # noqa: BLE001
                    log("   %s: aviso: color del ki sin cambiar (%s)" % (name, e))
            if bsp is not None:
                try:                       # efectos/texturas que el BSP pide y su banco no trae (dsPOR #57)
                    gaps, ntex, nace = bsp_efectos_gaps(bsp)
                    if gaps:
                        log("   %s: aviso: tecnicas: %d referencias sin efecto/textura (%s)"
                            % (name, len(gaps), "; ".join(gaps[:4])))
                    elif c.get("origen_fuente") == "iw":
                        log("   %s: tecnicas: %d efectos y %d texturas referidos, 0 huecos" % (name, nace, ntex))
                except Exception as e:     # noqa: BLE001
                    log("   %s: aviso: tecnicas sin auditar (%s)" % (name, e))
                write_entry(out_dir, "data_cmn.afs", next_fid, bsp, work)
                extra.append("tecnicas = %d" % next_fid)
                next_fid += 1
            # Paquete privado de escenas. Seguir la asignacion efectiva (no el id solicitado).
            extra.append('mod_rueda = ' + json.dumps(name, ensure_ascii=False))   # saga en la rejilla (src/rueda_sagas.h)
            if rueda:
                extra += ['nombre_rueda = ' + json.dumps(nombre, ensure_ascii=False),
                          'origen = ' + json.dumps(str(c.get('origen_fuente') or c.get('origen') or 'Mod'), ensure_ascii=False)]
            if banco_marea is not None:
                extra.append('escenas_heroes = "heroe_propio@marea20"')
            elif (not ghf or usar_escenas) and os.path.isfile(os.path.join(d, 'moveset', 'heroes.sdb')):
                extra.append('escenas_heroes = ' + json.dumps(name, ensure_ascii=False))
                if name in lecturas:   # en mods/ solo esta la ficha: el juego lee la escena de aqui (CarpetaEscena, src/sdbh_util.h)
                    escenas_biblioteca.append(name + '\t' + d)
            if c.get('tele_tecnica'):   # la tecnica hacia delante reaparece detras del rival (TeleTecnica, src/tagteam.cpp)
                extra.append('tele_tecnica = true')
            # aura: la de otro personaje (aura_de) y/o de otro color (aura_color)
            try:
                aura_fid = colores.aura_fid(c["aura_de"]) if c.get("aura_de") is not None else dn["aura"]
                if c.get("aura_de") is not None:
                    log("   %s: aura de %s" % (name, c["aura_de"]))
                    if str(c["aura_de"]).strip().isdigit():   # tambien sus tipos de aura por forma (roster_ext.cpp)
                        extra.append("aura_tipos = %d" % int(c["aura_de"]))
            except Exception as e:  # noqa: BLE001
                log("   %s: aviso: aura del donante (%s)" % (name, e))
                aura_fid = dn["aura"]
            # aura de cada transformacion (Kit): nombre -> forma de Goku cuya fila de tipo se copia (-1 = sin aura)
            if c.get("aura_tipos_forma"):
                idx = [AURA_TIPOS.get(str(x).strip().lower(), -2) for x in c["aura_tipos_forma"]][:8]
                if -2 in idx:
                    log("   %s: aviso: aura_tipos_forma con nombres desconocidos (validos: %s)"
                        % (name, ", ".join(AURA_TIPOS)))
                extra.append("aura_tipos_forma = %s" % toml_list([-3 if i == -2 else i for i in idx]))
            # color de cada transformacion: aura_colores_forma = ["", "#ff5030", "blanco"]; pinta el tipo que esa forma
            # tenga en aura_tipos_forma, asi que cada color distinto necesita un tipo distinto
            por_tipo = {}
            for col, tip in zip(c.get("aura_colores_forma") or [], c.get("aura_tipos_forma") or []):
                k = AURA_TIPOS.get(str(tip).strip().lower(), -2)
                if not col or k < 0:
                    if col:
                        log("   %s: aviso: el color de aura %s necesita su tipo en aura_tipos_forma" % (name, col))
                    continue
                if por_tipo.setdefault(2 + k % 16, col) != col:
                    log("   %s: aviso: dos colores para el aura %s; se queda %s" % (name, tip, por_tipo[2 + k % 16]))
            if c.get("aura_color") is not None or por_tipo:
                try:
                    aura, cnt = cmn.entry(aura_fid), {"texturas": 0, "por forma": len(por_tipo)}
                    if c.get("aura_color") is not None:
                        aura, cnt = colores.retint(aura, colores.tono(c["aura_color"]))
                    if por_tipo:
                        aura = colores.aura_por_tipo(aura, por_tipo)
                        cnt["por forma"] = len(por_tipo)
                    write_entry(out_dir, "data_cmn.afs", next_fid, aura, work)
                    extra.append("aura = %d" % next_fid)
                    next_fid += 1
                    log("   %s: color del aura %s (%d texturas, %d formas)" % (name, c.get("aura_color", "por forma"),
                                                                               cnt["texturas"], len(por_tipo)))
                    if not any(cnt.values()):
                        log("   %s: aviso: el color del aura %s no cambio nada (aura clara o gris)"
                            % (name, c["aura_color"]))
                except Exception as e:  # noqa: BLE001
                    log("   %s: aviso: color del aura sin cambiar (%s)" % (name, e))
                    if aura_fid is not None and 0 <= int(aura_fid) < 3990:
                        extra.append("aura = %d" % aura_fid)
            elif aura_fid is not None and 0 <= int(aura_fid) < 3990:
                # siempre explicito: el fid del aura queda en el roster.toml y no depende de que
                # el runtime copie la tabla por ID (frente 12: causa comun de "sin aura base").
                extra.append("aura = %d" % aura_fid)
                log("   %s: aura fid %d%s" % (name, aura_fid,
                    "" if aura_fid == dn.get("aura") else " (no la del donante)"))
            # voces de combate: las de su juego (port), las de otro personaje o las del donante
            v_lines = []
            spec = c.get("voces", "donante")
            try:
                if isinstance(spec, str) and "iw:" in spec.lower() and iw_voices is None:
                    try:
                        iw_voices = voces.IwVoices(getattr(a, "iw", None))
                    except Exception:  # noqa: BLE001  (sin Infinite World: la alternativa tras "|", si la hay)
                        if "|" not in spec:
                            raise
                v_lines, v_note = voces.resolve(spec, voice_out, iw_voices, donor=donor, base=d)
                log("   %s: %s" % (name, v_note))
            except Exception as e:  # noqa: BLE001
                log("   %s: aviso: voces del donante (%s)" % (name, e))
            if (cam is not None and c.get("origen_fuente") == "iw" and c.get("origen_clave") == "c:super baby vegeta 2"
                    and str(c.get("guion", "propio")).lower() != "donante"
                    and v_lines and isinstance(spec, str) and spec.lower().startswith("iw:")
                    and "|" not in spec and iw_voices is not None):
                try:
                    quien = spec.split(":", 1)[1].strip()
                    if iw_voices.char_id(quien) == iw_voices.char_id("VEGETA BABY"):
                        slots = iw_voices.slots(quien)
                        if len(slots) > 46 and slots[45] >= 0 and slots[46] >= 0:
                            cam = iw_baby_voz_definitiva(cam, cid)
                            log("   %s: definitiva con las voces de Baby (ID %d, ranuras 45/46)" % (name, cid))
                except (ValueError, KeyError, struct.error) as e:
                    log("   %s: aviso: voz de la definitiva sin relocalizar (%s)" % (name, e))
            if cam is None and cam_cac10 is not None:
                # Es el CAM nativo con su SPX corregido. No debe activar
                # antes las rutas reservadas a un moveset con cámara propia.
                cam = cam_cac10
            if cam is not None:
                write_entry(out_dir, "data_cmn.afs", next_fid, cam, work)
                extra.append("cam = %d" % next_fid)
                next_fid += 1
            elif cam_fid_esc is not None:      # camara del donante ya escrita por donor_cam_scaled (arreglo E3: antes se pasaba el fid como bytes)
                extra.append("cam = %d" % cam_fid_esc)
            extra += cap_lines
            if c.get("ficha_nativa") is not None:   # roster_ext: en combate, esa ficha en esa forma
                extra += ["ficha_nativa = %d" % c["ficha_nativa"], "forma_inicial = %d" % c["forma_inicial"]]
            ports_montados[name] = dict(anm=anm_bins[0] if anm_bins else None, cam=cam, bsp=bsp, own=list(caps.own),
                                        fx=c.get("fx_tabla"))
            next_fid = formas_port(name, c, ports_montados, anm, extra, out_dir, next_fid, work)
            extra += v_lines
            # gritos de los golpes: banco propio (lang_usa / lang_jpn) hecho sobre el del donante
            # "iw:JANENBA|ninguno": alternativas en orden (la primera que se pueda montar; sin ninguna, las del donante)
            gspec = c.get("gritos")
            if gspec is None:
                vs = c.get("voces", "donante")
                gspec = vs if isinstance(vs, str) and vs.lower().startswith(("iw:", "sb1:", "sb2:", "t3:")) else "donante"
            g_err = None
            for gspec in gspec.split("|"):
                try:
                    gl = gspec.strip().lower()
                    if gl not in ("donante", "", "auto"):
                        dl = dn["lang"][0]           # char372 +0x24: banco de gritos
                        built = {}
                        for lk, afs in langs.items():
                            entry = afs.entry(dl)
                            bank = gritos.amb_children(entry)[0]
                            lens = gritos.bank_lengths(entry[bank[0]:bank[0] + bank[1]])
                            if gl in ("ninguno", "ninguna", "no"):
                                sounds = [gritos.np.zeros(max(n, 1), gritos.np.int16) for n in lens]
                            elif gl.startswith("iw:"):
                                if iw_voices is None:
                                    iw_voices = voces.IwVoices(getattr(a, "iw", None))
                                sounds = gritos.assign(lens, gritos.iw_pool(iw_voices, gspec[3:].strip(), lk))
                            elif gl.startswith("b1:"):
                                # banco de Budokai 1 (55 sonidos, mismo orden que los huecos)
                                if b1_cache.get(gl) is None:
                                    # copia dentro del mod (moveset/gritos_b1.npz): asi el mod funciona
                                    # en equipos sin la ISO de Budokai 1 (paquete de personajes)
                                    saved = os.path.join(d, "moveset", "gritos_b1.npz")
                                    try:
                                        import b1port  # noqa: PLC0415
                                        b1 = b1port.B1()
                                        rec = b1.record(int(gl[3:]))
                                        bank_b1 = gritos.scei_bank(b1.entry(rec["snd"][1]), b1.entry(rec["snd"][0]))
                                        b1_cache[gl] = [gritos.resample(x, r) for x, r in bank_b1]
                                        if name not in lecturas and not os.path.exists(saved):
                                            os.makedirs(os.path.dirname(saved), exist_ok=True)
                                            gritos.np.savez_compressed(saved, *b1_cache[gl])
                                    except Exception:  # noqa: BLE001
                                        if not os.path.exists(saved):
                                            raise
                                        with gritos.np.load(saved) as z:
                                            b1_cache[gl] = [z["arr_%d" % i] for i in range(len(z.files))]
                                sounds = gritos.fit(lens, b1_cache[gl])
                            elif gl.startswith("wav:"):
                                # WAV propios del mod: por hueco (NN_nombre.wav) o por duracion
                                sounds = gritos.wav_sounds(os.path.join(d, gspec[4:].strip()), lens)
                            elif gl.startswith("sdbh:"):
                                # voces de Super Dragon Ball Heroes World Mission (su instalacion, como importar.py):
                                # no se copian al mod; sin el juego, gritos del donante
                                if b1_cache.get(gl) is None:
                                    import cri  # noqa: PLC0415
                                    import importar  # noqa: PLC0415
                                    pool = [x for _, x in cri.voces_sdbh(importar.sdbh_cpks(), gspec[5:].strip())]
                                    if not pool:
                                        raise ValueError("sin voces de Heroes para %s" % gspec)
                                    b1_cache[gl] = gritos.norm_pool(pool)
                                sounds = gritos.assign(lens, b1_cache[gl])
                            elif gl.startswith("t3:"):
                                # voces de Budokai Tenkaichi 3 (su ISO: DBZ3_T3_ISO o ps2_games), por duracion.
                                # El banco depende del idioma (japones/ingles): cache por clave + idioma
                                clave = gl + ":" + lk
                                if b1_cache.get(clave) is None:
                                    b1_cache[clave] = gritos.t3_pool(gspec[3:].strip(), lk)
                                sounds = gritos.assign(lens, b1_cache[clave])
                            elif gl.startswith(("sb1:", "sb2:")):
                                import sb_voces  # noqa: PLC0415  (Shin Budokai: tonos PPHD -> huecos)
                                sounds = sb_voces.gritos_sounds(gspec, lens, lk, entry[bank[0]:bank[0] + bank[1]])
                            else:
                                raise ValueError("gritos desconocidos: %r" % gspec)
                            built[lk] = gritos.build_lang(entry, sounds)
                        for lk, data in built.items():   # solo si todos los idiomas salieron
                            write_entry(out_dir, "lang_%s.afs" % lk, next_lang, data, work)
                        extra.append("idioma = %s" % toml_list([next_lang, dn["lang"][1]]))
                        log("   %s: gritos propios (%s, %d huecos)" % (name, gspec, len(lens)))
                        next_lang += 1
                    g_err = None
                    break
                except Exception as e:  # noqa: BLE001
                    g_err = e
            if g_err is not None:
                log("   %s: aviso: gritos del donante (%s)" % (name, g_err))
            # encuadre del select: escala segun la altura (ajuste sobre los 38 nativos)
            h = max(heights)
            scale = min(1.24, max(0.88, 1.4228 - 0.0201 * h))
            s = list(dn["select"])
            # rueda_ajuste = [talla, dy]: para una pose que llega al rotulo del nombre (Kibito)
            talla_r, dy_r = c.get("rueda_ajuste") or (1.0, 0.0)
            s[3] = s[10] = round(scale * talla_r, 3)
            if dy_r:
                s[1], s[8] = round(s[1] + dy_r, 2), round(s[8] + dy_r, 2)
            ayud = [int(x) for x in c.get("ayudantes") or []]
            ayud = [x for i, f in zip(ayud[::2], ayud[1::2]) if i >= 0 or fid_ayudante is not None
                    for x in ((i, f) if i >= 0 else (-1, per))]
            if ayud:
                extra.append("ayudantes = %s" % toml_list(ayud))
            if fid_ayudante is not None:
                model_fids = [x for t0 in range(0, len(model_fids), per) for x in model_fids[t0:t0 + per] + [fid_ayudante]]
                per += 1
            toml += (["[[personaje]]", "# %s (mod %s)" % (nombre, name), "id = %d" % cid, "donante = %d" % donor,
                     'nombre = "%s"' % "".join(ch for ch in unicodedata.normalize("NFKD", nombre) if 32 <= ord(ch) < 127 and ch != '"'),
                     "modelos = %s" % toml_list(model_fids), "bocas = %s" % toml_list(lips_fids),
                     "modelos_por_traje = %d" % per] +
                    ["capsula_fusion = %d" % o["id"] for o in caps.own if o.get("fusion")][:1] +
                    (["anfitrion = %d" % dn["slot"]] if c.get("celda") is False else   # el Heroe: sin celda en ninguna rueda
                     ["celda = true", "tras_casilla = %d" % next(sl for sl in (IDS[int(c.get("despues_de", donor))]["slot"],
                                                                               dn["slot"], 0) if sl < 38)]) + imagenes + [
                     "retrato = %s" % toml_list(por),
                     "select = %s" % toml_list([float(x) if i % 7 < 4 else int(x) for i, x in enumerate(s)])])
            if c.get("obj_cel") is True:
                toml.append("obj_cel = true")
            toml += extra + [""]
            manifest.append("%s: id %d, donante %d (%s), modelos %s, bocas %s, retratos %s, altura %.1f -> escala %.2f"
                            % (nombre, cid, donor, dn["name"], model_fids, sorted(set(lips_fids)), por, h, scale))
            log("+ " + manifest[-1])
        progress(len(srcs), steps, "casillas")
        azt_write(sel, icon_tex, icon_img)
        # plantilla que cuadre en ESTE #AZT (con data_usi es la fija; con data_eng de base, EU, otra)
        items_extra = [(a["img"], ATLAS_LOGICO, (1024, 1024), ICON_TEX) for a in atlas_extra]
        sel, name_idx = azt_append(sel, [(im, lg, hd, azt_template(sel, tp, im.shape[1], im.shape[0]))
                                         for im, lg, hd, tp in name_items + items_extra])
        toml = [indice_textura(ln, name_idx, len(name_items) if ln.startswith('icono') else 0)
                if ln.startswith(('rotulo', 'icono')) else ln for ln in toml]
        write_entry(out_dir, "data_usi.afs", SELECT_ENTRY, bytes(sel), work)
        ojos_tex = ojos_append(usi, out_dir, "data_usi.afs", ojos_strips, work)
        toml = ojos_toml(toml, ojos_tex, len(ojos_strips))
        tor_idx = tornament_append(usi, out_dir, "data_usi.afs", tor_icons, name_items, work)
        toml = ([torneo_indices(ln, tor_idx) for ln in toml] if tor_idx
                else [ln for ln in toml if not (ln.startswith("torneo_") and "[@" in ln)])
        data_langs = []
        drawn = (icon_img != icon_orig).any(-1)

        def poner_idioma(afs_lk, la):
            """El select, los ojos y el Torneo en otro idioma. -> True si queda con las casillas nuevas."""
            lk = afs_lk[5:8]
            if ojos_append(la, out_dir, "data_%s.afs" % lk, ojos_strips, work) != ojos_tex:
                log("aviso: data_%s.afs: franjas de ojos en otro indice (el juego protege la lectura)" % lk)
            s2 = bytearray(la.entry(SELECT_ENTRY))
            t2 = azt_textures(s2)
            if len(t2) != len(texs) or t2[ICON_TEX]["size"] != icon_tex["size"]:
                log("aviso: data_%s.afs: texturas del select distintas, idioma sin casillas nuevas" % lk)
                return False
            img2 = azt_read(s2, t2[ICON_TEX])
            img2[drawn] = icon_img[drawn]
            azt_write(s2, t2[ICON_TEX], img2)
            items2 = [(im, lg, hd, azt_template(s2, tp, im.shape[1], im.shape[0]))
                      for im, lg, hd, tp in name_items + items_extra]
            if any(it[3] is None for it in items2):
                log("aviso: data_%s.afs: sin plantilla para los rotulos, idioma sin casillas nuevas" % lk)
                return False
            s2, idx2 = azt_append(s2, items2)
            if idx2 != name_idx:
                log("aviso: data_%s.afs: rotulos en otras texturas, idioma sin casillas nuevas" % lk)
                return False
            write_entry(out_dir, "data_%s.afs" % lk, SELECT_ENTRY, bytes(s2), work)
            if tor_idx and tornament_append(la, out_dir, "data_%s.afs" % lk, tor_icons, name_items, work) != tor_idx:
                log("aviso: data_%s.afs: Torneo con otros indices (iconos/rotulos del cuadro del anfitrion)" % lk)
            return True
        with ThreadPoolExecutor(4) as hilos:   # cada idioma es un archivo aparte
            data_langs += [x for x, bien in zip(otros_idiomas, hilos.map(lambda x: poner_idioma(*x), otros_idiomas)) if bien]
        log("idiomas del select: usi + %s" % " ".join(n[5:8] for n, _ in data_langs))
        try:
            acm, csk, pose_codigos = select_poses(cmn, poses)
            for cid_, code_ in pose_codigos.items():      # clave pose_select en el bloque del personaje (no en sus trajes extra)
                i_ = next((i for i, l in enumerate(toml) if l == "id = %d" % cid_ and i >= 2 and toml[i - 2] == "[[personaje]]"
                           and "traje extra" not in toml[i - 1]), None)
                if i_ is not None:
                    toml.insert(i_ + 1, "pose_select = %d" % code_)
            if acm:
                write_entry(out_dir, "data_cmn.afs", SELECT_POSES[0], acm, work)
                write_entry(out_dir, "data_cmn.afs", SELECT_POSES[1], csk, work)
                log("poses del select propias: IDs %s" % [c for c, *_ in poses])
        except Exception as e:  # noqa: BLE001
            log("aviso: poses del select de los donantes (%s)" % e)
        progress(len(srcs) + 1, steps, "capsulas")
        if danza:
            futuras = ()
            if privado_ar:
                primero = max(next_fid, inicio_ar)
                futuras = (primero, primero + 1)
            prilin20.montar(danza, out_dir, caps, IDS, CAP_TEMPLATES['especial'], toml, futuras)
            manifest.append("Prilin: fusión equipable por Krilin y Piccolo")
        toml += caps.finish(out_dir, work, data_langs)
        if caps.buu_rotulos:
            toml.insert(0, "bu_rotulos = %s" % toml_list(sorted(caps.buu_rotulos)))
        flush_entries()
        if privado_ar and "[ar_trunks20]" in toml:
            next_fid = ar_remate21.montar(
                privado_ar, cmn, caps, out_dir, max(next_fid, inicio_ar),
                lambda fid, data: ar_remate21.escribir_lzx(out_dir, fid, data, work, swap_b3.base.XBCOMPRESS),
                flush_entries, swap_b3.base.lzx_libre, ancha, toml)
            manifest.append("Another Road: Burning Attack privada, sólo con armadura")
            # La ficha privada ya está sellada. Añadir la cara sin mover sus cuatro entradas.
            if next_fid < (65535 if ancha else 8192):
                try:
                    cara = cara_armadura_ar(cmn, privado_ar[0])
                except Exception as exc:
                    log("!! Another Road: se mantiene la cara nativa de Trunks (%s)" % exc)
                else:
                    ar_remate21.escribir_lzx(out_dir, next_fid, cara, work, swap_b3.base.XBCOMPRESS)
                    toml.insert(toml.index("[ar_trunks20]") + 1, "cara_ar = %d" % next_fid)
                    manifest.append("Another Road: cara de armadura por forma (data_cmn %d)" % next_fid)
                    next_fid += 1
        texto_roster = "\n".join(toml)
        open(os.path.join(out_dir, "roster.toml"), "w", encoding="utf-8").write(texto_roster)
        personajes = tomllib.loads(texto_roster).get("personaje", [])
        pendientes = [p for p in personajes if "ojos" not in p and ("nombre" in p or "traje_formas" in p)]
        with open(os.path.join(out_dir, "ojos_pendientes.tsv"), "w", encoding="utf-8", newline="") as informe:
            import csv
            filas = csv.writer(informe, delimiter="\t", lineterminator="\n")
            filas.writerow(("tipo", "id", "nombre", "mod"))
            for p in pendientes:
                traje = "traje_formas" in p
                filas.writerow(("traje" if traje else "personaje", p["id"],
                                p.get("traje_nombre" if traje else "nombre", ""), p.get("mod_rueda", "")))
        log("franjas de ojos: %d personajes o trajes sin franja base; ver ojos_pendientes.tsv" % len(pendientes))
        if escenas_biblioteca:
            open(os.path.join(out_dir, "escenas_biblioteca.txt"), "w", encoding="utf-8", newline="\n").write(
                "\n".join(escenas_biblioteca) + "\n")
        open(os.path.join(out_dir, "manifest.txt"), "w", encoding="utf-8").write(
            "Personajes nuevos (generado por roster_build.py)\n" + "\n".join(manifest) + "\n")
        open(stamp, "w").write(digest)
        if coherente:
            txn.commit(validate_roster, lambda: guardar_reparto(mods, mapa, orden, caps.fijas))
            _aviso_dlcb1("no se pudieron guardar los avisos", lambda: guardar_avisos(mods))
            # El trabajo de DLC no reescribe listas Custom guardadas por el juego.
            return 0
        txn.commit(validate_roster)
        guardar_reparto(mods, mapa, orden, caps.fijas)     # solo con el _roster publicado (si falla, nada cambia)
        guardar_avisos(mods)
        try:   # el _roster ya esta publicado: un fallo aqui es un aviso, no un montaje fallido
            clean_custom_lists(mods, first_new, own_caps)
        except Exception as exc:  # noqa: BLE001
            log("aviso: listas Custom sin revisar (%s)" % exc)
        log("_roster listo: %d personajes, data_cmn %d..%d" % (len(manifest), len(cmn.index), next_fid - 1))
        return 0
    finally:
        try:
            flush_entries()
        finally:
            if _POOL is not None:
                _POOL.shutdown(wait=True)
                _POOL = None
            if txn is not None:
                txn.finish()
            shutil.rmtree(work, ignore_errors=True)
            # ponytail: por fecha de creacion, no de uso; lo podado se rehace. Topes ~3x el plantel completo.
            for carpeta, tope in (("retratos", 1024), ("gritos", 512), ("voces16", 256), ("adx", 256)):
                _prune(carpeta, tope)


def clean_custom_lists(mods, first_new, own_caps):
    """mods/capsulas_custom.txt (listas Custom que guarda el juego): si un personaje nuevo cambio de
    capsulas (reimportado, tecnicas que ahora evolucionan...), su lista vieja apunta a IDs nuevos
    que ya son de otro o no existen -> se quita su linea (vuelve a su lista Normal), con copia."""
    path = os.path.join(mods, "capsulas_custom.txt")
    if not os.path.isfile(path):
        return []
    lines = open(path, encoding="utf-8").read().splitlines()
    keep, gone = [], []
    for ln in lines:
        head, _, rest = ln.partition(":")
        try:
            cid, ids = int(head), [int(x) for x in rest.split()]
        except ValueError:
            keep.append(ln)
            continue
        if cid in own_caps and any(first_new <= x < 0xFFFF and x not in own_caps[cid] for x in ids):
            gone.append(cid)
        else:
            keep.append(ln)
    if gone:
        # copia unica (A4/C7): dos montajes en el mismo segundo ya no se pisan la copia
        import uuid  # noqa: PLC0415
        shutil.copyfile(path, path + time.strftime(".%Y%m%d_%H%M%S.") + uuid.uuid4().hex[:8] + ".bak")
        open(path, "w", encoding="utf-8").write("\n".join(keep) + "\n")
        log("capsulas Custom de los IDs %s: sus capsulas cambiaron, vuelven a la lista Normal "
            "(copia: capsulas_custom.txt.*.bak)" % gone)
    return gone


# ---------------------------------------------------------------- nuevo
def new_char(a):
    mods = a.mods or default_mods()
    d = os.path.join(mods, a.mod)
    os.makedirs(os.path.join(d, "modelos"), exist_ok=True)
    os.makedirs(os.path.join(d, "ui"), exist_ok=True)
    rels = []
    for i, m in enumerate(a.modelo):
        rel = "modelos/traje%d%s" % (i + 1, os.path.splitext(m)[1].lower() or ".bin")
        shutil.copyfile(m, os.path.join(d, rel))
        rels.append(rel)
    if a.captura:
        im = Image.open(a.captura).convert("RGBA")
        w, h = im.size[0] // 3, im.size[1] // 2
        crop_frac(im.crop((w, 0, 2 * w, h)), 0.5, 0.47, 0.98).save(os.path.join(d, "ui", "cara.png"))
        crop_frac(im.crop((0, 0, w, h)), 0.40, 0.42, 0.84, aspect=288 / 352).save(os.path.join(d, "ui", "retrato.png"))
    extra = []
    if a.cara:              # arte propio de la cara -> icono con el fondo y aro oficiales
        Image.open(a.cara).convert("RGBA").save(os.path.join(d, "ui", "cara.png"))
        extra.append('icono_fuente = "imagen"')
    if a.icono:             # icono terminado (se usa tal cual)
        Image.open(a.icono).convert("RGBA").save(os.path.join(d, "ui", "icono.png"))
        extra.append('icono_fuente = "terminado"')
    if a.retrato:           # arte propio para los retratos (se encaja y se tine P1/P2)
        Image.open(a.retrato).convert("RGBA").save(os.path.join(d, "ui", "retrato.png"))
        extra.append('retrato_fuente = "imagen"')
    if a.retrato_p1 and a.retrato_p2:   # retratos terminados (512x512)
        for v, f in ((1, a.retrato_p1), (2, a.retrato_p2)):
            Image.open(f).convert("RGBA").save(os.path.join(d, "ui", "retrato_p%d.png" % v))
        extra.append('retrato_fuente = "terminado"')
    lines = ["[personaje]", 'nombre = "%s"' % a.nombre.replace('"', ""), "donante = %d" % a.donante,
             "modelos = [%s]" % ", ".join('"%s"' % r for r in rels)]
    if a.id is not None and a.id in ALL_IDS:
        lines.insert(2, "id = %d" % a.id)
    if a.por_traje > 1:
        lines.append("modelos_por_traje = %d" % a.por_traje)
    if a.despues_de is not None:
        lines.append("despues_de = %d" % a.despues_de)
    lines += list(dict.fromkeys(extra))
    open(os.path.join(d, "personaje.toml"), "w", encoding="utf-8").write("\n".join(lines) + "\n")
    log("mod fuente creado: %s" % d)
    try:                    # vista previa inicial (icono, rotulo y retratos)
        preview(argparse.Namespace(mods=mods, us=a.us, mod=a.mod, icono_fuente=None, retrato_fuente=None,
                                   icono_ajuste=None, retrato_ajuste=None, id=None, nombre=None,
                                   despues_de=None, guardar=False, solo=None, cara=None, icono=None,
                                   retrato=None))
    except Exception as e:  # noqa: BLE001
        log("aviso: sin vista previa (%s)" % e)
    return 0


# ---------------------------------------------------------------- capsulas (editor)
CAP_KEYS = ("nombre", "tipo", "forma", "formas", "ki", "equipada", "reemplaza", "iw", "quien", "descripcion",
            "botones", "nota")


def read_caps(path):
    return [dict(c) for c in toml_file(path).get("capsula", [])]


def write_caps(path, caps):
    """Reescribe las secciones [[capsula]] de personaje.toml (el resto se conserva; la version
    anterior queda en <mod>/respaldo/: los comentarios de esas secciones no se reescriben)."""
    text = open(path, encoding="utf-8").read()
    bk = os.path.join(os.path.dirname(path), "respaldo")
    os.makedirs(bk, exist_ok=True)
    # H8 24/10: uuid en el nombre de la copia para que dos guardados en el mismo segundo no se pisen
    import uuid  # noqa: PLC0415
    with open(os.path.join(bk, "personaje.toml.%s.%s" % (time.strftime("%Y%m%d_%H%M%S"), uuid.uuid4().hex[:8])),
              "w", encoding="utf-8") as fh:
        fh.write(text)
    lines = text.splitlines()
    out, skip = [], False
    for ln in lines:
        s = ln.strip()
        if s.startswith("["):
            skip = s == "[[capsula]]"
        if not skip:
            out.append(ln)
    while out and not out[-1].strip():
        out.pop()
    for c in caps:
        out += ["", "[[capsula]]"]
        for k in CAP_KEYS:
            v = c.get(k)
            if v is None or (k == "equipada" and v is True) or (
                    k == "forma" and c.get("tipo") != "transformacion"):
                continue
            if isinstance(v, (list, tuple)):
                out.append("%s = [%s]" % (k, ", ".join(str(int(x)) for x in v)))
            elif isinstance(v, bool):
                out.append("%s = %s" % (k, "true" if v else "false"))
            elif isinstance(v, int):
                out.append("%s = %d" % (k, v))
            else:      # cadena TOML (las descripciones llevan saltos de linea)
                out.append("%s = %s" % (k, json.dumps(str(v), ensure_ascii=False)))
    # H8 24/10: escritura a .tmp + os.replace para no dejar personaje.toml a medias si falla
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as fh:
        fh.write(chr(10).join(out) + chr(10))
    os.replace(tmp, path)


# ---------------------------------------------------------------- capsulas (importar)
# Un port trae el moveset (BCM) de su juego: sus golpes piden capsulas de ESE juego. El
# importador las lee del BCM, deduce el tipo (especial / definitiva / transformacion; en B1/B2
# tambien por el catalogo #SKA) y el nombre (lista del juego: la de Infinite World por
# personaje, la de B3 o una propia "ID: Nombre") y las escribe como [[capsula]] con
# `reemplaza` = ID original (el build cambia esos IDs del BCM por los nuevos). Las de un port
# de B3 son capsulas que ya existen: van en `capsulas_nativas` (se las queda tal cual).
RESOURCES = os.path.join(ROOT, "modding resources")
NAME_LISTS = {"iw": "Dragon Ball Z Infinite World Capsule List.xlsx", "b3": "Budokai_3_Capsules_IDs.txt",
              "b1": os.path.join(HERE, "b1_capsulas.txt")}       # nombres oficiales de B1 (va con el kit)


def b1_cap_name(cap, default="?"):
    """Nombre oficial de una capsula de Budokai 1 (b1_capsulas.txt, "ID: nombre  # notas")."""
    try:
        by_id, _ = read_name_list(NAME_LISTS["b1"])
    except OSError:
        return default
    return (by_id.get(cap) or default).replace("(?)", "").strip()
SKA_FILES = {"b1": os.path.join("Budokai 1 and Budokai 2 Capsule Data", "B1 Capsules"),
             "b2": os.path.join("Budokai 1 and Budokai 2 Capsule Data", "B2 Capsules")}
GAMES = ("auto", "iw", "b1", "b2", "b3")


def _xlsx_rows(path, sheet=1):
    """Filas (dict columna -> texto) de una hoja (1 = la 1a) de un .xlsx (sin dependencias)."""
    import html  # noqa: PLC0415
    import re  # noqa: PLC0415
    import zipfile  # noqa: PLC0415
    z = zipfile.ZipFile(path)
    strs = []
    if "xl/sharedStrings.xml" in z.namelist():
        ss = z.read("xl/sharedStrings.xml").decode("utf-8")
        strs = [html.unescape("".join(re.findall(r"<t[^>]*>([^<]*)</t>", si)))
                for si in re.findall(r"<si>(.*?)</si>", ss, re.S)]
    x = z.read("xl/worksheets/sheet%d.xml" % sheet).decode("utf-8")
    rows = []
    for r in re.findall(r"<row[^>]*>(.*?)</row>", x, re.S):
        row = {}
        for m in re.finditer(r'<c r="([A-Z]+)\d+"([^>]*?)(?:/>|>(.*?)</c>)', r, re.S):
            col, attrs, body = m.groups()
            v = None
            if body:
                mv = re.search(r"<v>(.*?)</v>", body)
                v = mv.group(1) if mv else None
                if 't="s"' in attrs and v is not None:
                    v = strs[int(v)]
                mi = re.search(r"<is>.*?<t[^>]*>(.*?)</t>", body, re.S)
                if mi:
                    v = html.unescape(mi.group(1))
            row[col] = v
        rows.append(row)
    return rows


def _clean(t):
    return "".join(ch if 32 <= ord(ch) < 127 else "'" for ch in str(t)).strip()[:40]


def b3_cap_names():
    """{id: nombre} de la lista de capsulas de B3 de "modding resources" (o {} si no esta)."""
    if not hasattr(b3_cap_names, "cache"):
        p = os.path.join(RESOURCES, NAME_LISTS["b3"])
        try:
            b3_cap_names.cache = read_name_list(p)[0] if os.path.isfile(p) else {}
        except Exception:  # noqa: BLE001
            b3_cap_names.cache = {}
    return b3_cap_names.cache


def read_name_list(path):
    """-> ({id: nombre}, {personaje: [(tipo, nombre)]}). Admite la hoja de IW (.xlsx con
    columnas ID / NAME / TYPE / USER), la lista de B3 ("0A 00: Nombre - (Red)", ID en hex
    little-endian) y listas propias: "123: Nombre", "123<tab>Nombre" o "123,Nombre"."""
    import re  # noqa: PLC0415
    by_id, by_user = {}, {}
    if path.lower().endswith(".xlsx"):
        rows = _xlsx_rows(path)
        head = {v: k for k, v in rows[0].items() if v} if rows else {}
        ci, cn, ct, cu = (head.get(k) for k in ("ID", "NAME", "TYPE", "USER"))
        for r in rows[1:]:
            try:
                i = int(str(r.get(ci)).replace(",", ""))
            except ValueError:
                continue
            nm = _clean(r.get(cn) or "")
            if not nm:
                continue
            by_id.setdefault(i, nm)
            kind = {"Super": "especial", "Ultimate": "definitiva"}.get(r.get(ct))
            user = _clean(r.get(cu) or "").lower()
            if kind and user:
                lst = by_user.setdefault(user, [])
                if (kind, nm) not in lst:
                    lst.append((kind, nm))
        return by_id, by_user
    user = ""
    for ln in open(path, encoding="utf-8", errors="replace"):
        ln = ln.strip()
        m = re.match(r"^([0-9A-Fa-f]{2}) ([0-9A-Fa-f]{2}):\s*(.+?)(?:\s+-\s+\(.*\))?$", ln)
        if m:
            i = int(m.group(2) + m.group(1), 16)
        else:
            m = re.match(r"^(\d+)\s*[:\t,;]\s*(.+)$", ln)
            if not m:
                if ln and not ln.startswith("-") and ":" not in ln:
                    user = _clean(ln).lower()
                continue
            i = int(m.group(1))
        nm = _clean(m.groups()[-1])
        by_id.setdefault(i, nm)
        if user:
            by_user.setdefault(user, []).append(("especial", nm))
    return by_id, by_user


def _norm(t):
    return re.sub(r"[^a-z0-9]", "", str(t).lower())


IW_USER_ALIAS = {"baby": "superbaby2", "babyvegeta": "superbaby2", "superbabyvegeta": "superbaby2",
                 "superbabyvegeta2": "superbaby2", "vegetababy": "superbaby2", "gokugt": "gokugt",
                 "vegetagt": "vegetagt", "super17": "super17", "superandroid17": "super17",
                 "omegashenron": "synshenron", "frieza": "frieza", "freeza": "frieza", "hercule": "hercule",
                 "mrsatan": "hercule", "tien": "tien", "tienshinhan": "tien", "pikkon": "pikkon"}


def iw_skill_names(who, skills, path=None):
    """{clave IW: nombre} de las tecnicas de un BCM de IW (capsulas.iw_skills) con la hoja de
    capsulas de IW (Skill List + Null Capsules). Los IDs de la hoja no son los del juego pero,
    por personaje y tipo, van a una distancia fija: se elige la que mas tecnicas hace coincidir
    con el primer nivel de una de la hoja (las fusiones no son definitivas del BCM)."""
    path = path or os.path.join(RESOURCES, NAME_LISTS["iw"])
    if not os.path.isfile(path):
        return {}
    rows = []
    for sh in (1, 3):
        try:
            rr = _xlsx_rows(path, sh)
        except KeyError:
            continue
        head = {}
        for r in rr[:3]:
            for k, v in r.items():
                v = str(v or "").upper()
                if v in ("ID", "TYPE", "USER") or v.startswith("NAME"):
                    head.setdefault(v.split(" ")[0], k)
            if len(head) >= 4:
                break
        for r in rr:
            try:
                i = int(str(r.get(head.get("ID"))).replace(",", ""))
            except ValueError:
                continue
            rows.append((i, _clean(r.get(head.get("NAME")) or ""), str(r.get(head.get("TYPE")) or ""),
                         _clean(r.get(head.get("USER")) or "")))
    users = {_norm(u) for _, _, _, u in rows if u}
    key = _norm(re.sub(r"\((alt colou?r pall?ete|battle damaged[^)]*|halo|default)\)", "", who, flags=re.I))
    key = IW_USER_ALIAS.get(key, key)
    if key not in users:
        cand = [u for u in users if u and (u in key or key in u)]
        key = max(cand, key=len) if cand else key
    out = {}
    for kind, tname in (("especial", "Super"), ("definitiva", "Ultimate")):
        mine = sorted((i, n) for i, n, t, u in rows if _norm(u) == key and t == tname and n
                      and not re.match(r"(fusion|potara)", n, re.I))
        first = {}
        for i, n in mine:             # primer nivel de cada tecnica (3 filas seguidas)
            if not any(n == m and 0 < i - j <= 2 for j, m in first.items()):
                first[i] = n
        sk = [x["clave"] for x in skills if x["tipo"] == kind]
        best = (0, 0)
        for k in sk:
            for i in first:
                off = k - i
                hit = sum(1 for q in sk if q - off in first)
                if hit > best[0] or (hit == best[0] and best[0] and abs(off - 511) < abs(best[1] - 511)):
                    best = (hit, off)
        if best[0]:
            for q in sk:
                if q - best[1] in first:
                    out[q] = first[q - best[1]]
    return out


def iw_skill_ids(who, path=None):
    """{nombre de la hoja IW: ID de su primer nivel} de las tecnicas (Super/Ultimate) del
    personaje. Para escribir en `iw` la clave real (Janemba: Hell Gate 364, Rakshasa's Claw
    367, Spike Hell 583) en vez del w11 del BCM, que en ports de la comunidad puede ser el ID
    de un objeto (884 Senzu Bean, 887 Super Holy Water)."""
    path = path or os.path.join(RESOURCES, NAME_LISTS["iw"])
    if not os.path.isfile(path):
        return {}
    rows = []
    for sh in (1, 3):
        try:
            rr = _xlsx_rows(path, sh)
        except KeyError:
            continue
        head = {}
        for r in rr[:3]:
            for k, v in r.items():
                v = str(v or "").upper()
                if v in ("ID", "TYPE", "USER") or v.startswith("NAME"):
                    head.setdefault(v.split(" ")[0], k)
            if len(head) >= 4:
                break
        for r in rr:
            try:
                i = int(str(r.get(head.get("ID"))).replace(",", ""))
            except ValueError:
                continue
            rows.append((i, _clean(r.get(head.get("NAME")) or ""), str(r.get(head.get("TYPE")) or ""),
                         _clean(r.get(head.get("USER")) or "")))
    users = {_norm(u) for _, _, _, u in rows if u}
    key = _norm(re.sub(r"\((alt colou?r pall?ete|battle damaged[^)]*|halo|default)\)", "", who, flags=re.I))
    key = IW_USER_ALIAS.get(key, key)
    if key not in users:
        cand = [u for u in users if u and (u in key or key in u)]
        key = max(cand, key=len) if cand else key
    out = {}
    for i, n, t, u in sorted(rows):
        if _norm(u) != key or t not in ("Super", "Ultimate") or not n:
            continue
        if re.match(r"(fusion|potara)", n, re.I):
            continue
        out.setdefault(n, i)     # el primer nivel de cada tecnica
    return out


def ska_classes(path):
    """Catalogo #SKA de B1/B2 (PS2, LE, registros de 28 B): {id: clase}."""
    b = open(path, "rb").read()
    if b[:4] != b"#SKA":
        raise ValueError("%s no es un catalogo #SKA" % path)
    n, st = struct.unpack("<II", b[0x10:0x18])
    size = 28 if (len(b) - st) // max(n, 1) < 40 else 40
    cls_at = 4 if size == 28 else 8
    return {i: b[st + size * i + cls_at] for i in range(n) if st + size * (i + 1) <= len(b)}


def bcm_capsules(ccm, iw):
    """Capsulas que piden los golpes del BCM, en orden: [(id, tipo)]. En IW el definitivo
    no lleva capsula (id 0)."""
    out = []
    for o, st in capsulas.ccm_blocks(ccm):
        c1, cap = capsulas.w(ccm, o, capsulas.COND), capsulas.w(ccm, o, 8)
        if iw:
            kind = ("definitiva" if c1 & 0x0008 and c1 & 0x8000 else
                    "especial" if c1 & 0x8000 and cap else
                    "transformacion" if c1 & 0x0004 and cap else None)
        else:
            kind = ("definitiva" if c1 & 0x0008 and cap else
                    "transformacion" if c1 & 0x0004 and cap else
                    "especial" if c1 & 0x0002 and cap else None)
        if not kind or (cap, kind) in out:
            continue
        if kind == "definitiva" and not cap and any(k == "definitiva" for _, k in out):
            continue
        out.append((cap, kind))
    return out


def import_caps(a, path, c, d):
    """capsulas --importar: [[capsula]] desde el moveset del port. Devuelve la lista nueva o
    None (y explica por que)."""
    if not c.get("camara"):
        log("!! este personaje usa el moveset del donante: ya lleva sus capsulas (no hay nada que importar)")
        return None
    work = work_dir("caps_")
    try:
        cam = load_bin(os.path.join(d, c["camara"]), work)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    at = capsulas.ccm_child(cam)
    if not at:
        log("!! %s no tiene #CCM (moveset)" % c["camara"])
        return None
    ccm = bytearray(cam[at[0]:at[0] + at[1]])
    summ = capsulas.bcm_summary(ccm)
    iw = summ["aura_iw"] and not summ["hiper"]
    game = a.importar if a.importar != "auto" else ("iw" if iw else "b3")
    refs = bcm_capsules(ccm, game == "iw")
    rank = {"especial": 0, "definitiva": 1, "transformacion": 2}
    refs.sort(key=lambda r: rank[r[1]])
    if not refs:
        log("el moveset no pide ninguna capsula")
        return []
    if game == "iw":            # cada tecnica de IW: su capsula, con su nombre, formas y ki
        skills = capsulas.iw_skills(ccm, c.get("iw_fila"))   # fusiones: mascara a formas del port
        names = iw_skill_names(c.get("nombre_iw") or c.get("nombre", ""), skills, a.lista)
        ids = iw_skill_ids(c.get("nombre_iw") or c.get("nombre", ""), a.lista)
        caps, used = [], {"especial": 0, "definitiva": 0}
        for sk in skills:
            used[sk["tipo"]] += 1
            nm = names.get(sk["clave"]) or {"especial": "Special %d", "definitiva": "Ultimate %d"}[sk["tipo"]] % used[sk["tipo"]]
            # clave real de la hoja de IW (no el w11 del BCM, que en ports de la comunidad puede
            # ser el ID de un objeto: Janemba 884 Senzu Bean / 887 Super Holy Water)
            e = {"nombre": nm, "tipo": sk["tipo"], "iw": ids.get(nm, sk["clave"])}
            if sk["formas"]:
                e["formas"] = [f + 1 for f in range(8) if sk["formas"] >> f & 1]
            if sk["ki"]:
                e["ki"] = min(7, sk["ki"])
            caps.append(e)
            log("  IW %d -> %s (%s%s%s)" % (sk["clave"], nm, sk["tipo"], ", formas %s" % e["formas"] if "formas" in e else "",
                                          ", %d variantes" % sk["variantes"] if sk["variantes"] > 1 else ""))
        return caps
    if game == "b3":
        nat = sorted({cap for cap, _ in refs if 0 < cap < capsulas.N_NATIVE})
        log("port de Budokai 3: %d capsulas del juego (se quedan tal cual): %s" % (len(nat), nat))
        set_toml_keys(path, {"capsulas_nativas": toml_list(nat)})
        return read_caps(path)
    lst = a.lista or (os.path.join(RESOURCES, NAME_LISTS[game]) if game in NAME_LISTS else None)
    by_id, by_user = {}, {}
    if lst and os.path.exists(lst):
        by_id, by_user = read_name_list(lst)
        log("nombres: %s" % os.path.basename(lst))
    elif a.lista:
        log("!! no existe la lista %s" % a.lista)
    classes = {}
    ska = a.catalogo or (os.path.join(RESOURCES, SKA_FILES[game]) if game in SKA_FILES else None)
    if ska and os.path.exists(ska):
        classes = ska_classes(ska)
    # nombres de IW por personaje (los IDs del BCM de IW no son los de la lista)
    who = _clean(c.get("nombre", "")).lower()
    per_user = {k: [n for t, n in by_user.get(who, []) if t == k] for k in ("especial", "definitiva")}
    used = {"especial": 0, "definitiva": 0, "transformacion": 0}
    caps = []
    for cap, kind in refs:
        if classes.get(cap) == 0x11:
            kind = "transformacion"
        if game == "b1" and kind == "definitiva" and 0 < cap < capsulas.N_NATIVE:
            log("  definitiva del donante (capsula %d del juego, se hereda)" % cap)
            continue                  # B1 no tiene la de B3: b1port injerta la del donante
        k = used[kind]
        used[kind] += 1
        nm = by_id.get(cap) if game != "iw" else None
        if not nm and per_user.get(kind) and k < len(per_user[kind]):
            nm = per_user[kind][k]
        if not nm:
            nm = {"especial": "Special %d", "definitiva": "Ultimate %d",
                  "transformacion": "Transformation %d"}[kind] % (k + 1)
        e = {"nombre": nm, "tipo": kind}
        if kind == "transformacion":
            e["forma"] = k + 1
        if game != "iw" and cap:
            e["reemplaza"] = cap
        caps.append(e)
        log("  %s %d -> %s (%s)" % (game.upper(), cap, nm, kind))
    return caps


# nombre de cada personaje en los rotulos de los equipos (los internos son GOKOU, KULILIN...)
TEAM_NAMES = {0: "Goku", 1: "Kid Goku", 2: "Kid Gohan", 3: "Teen Gohan", 4: "Gohan", 5: "Great Saiyaman",
              6: "Goten", 7: "Vegeta", 8: "Trunks", 9: "Kid Trunks", 10: "Krillin", 11: "Piccolo", 12: "Tien",
              13: "Yamcha", 14: "Hercule", 15: "Videl", 16: "Supreme Kai", 17: "Uub", 18: "Raditz",
              19: "Nappa", 20: "Ginyu", 21: "Recoome", 27: "Frieza", 28: "Android 16", 29: "Android 17",
              30: "Android 18", 32: "Dr. Gero", 33: "Cell", 34: "Majin Buu", 35: "Super Buu", 36: "Kid Buu",
              37: "Dabura", 38: "Cooler", 39: "Bardock", 40: "Broly", 41: "Omega Shenron", 42: "Saibaman",
              43: "Cell Jr."}


def make_team(a):
    """Tag Team: mod fuente de un equipo de 2-4 personajes de B3. Es un personaje nuevo cuyas
    formas son los miembros (forma k = el miembro k en su forma normal): su modelo, sus bocas, su
    moveset y sus golpes solo en su forma (ccm_merge_forms). SELECT = relevo (el runtime elige al
    compañero vivo y guarda la vida de cada uno; ver src/tagteam.cpp)."""
    mods = a.mods or default_mods()
    us = us_dir(a.us)
    members = [int(x) for x in a.miembros][:4]
    if len(members) < 2 or any(m not in IDS or not IDS[m].get("models") or not IDS[m].get("cam")
                               for m in members):
        raise SystemExit("ERROR: equipo de 2 a 4 personajes de B3 con modelo y moveset (IDs 0-43)")
    work = work_dir("equipo_")
    try:
        cmn = Afs(os.path.join(us, "data_cmn.afs"), work)
        anm_by_id = {m: next((x for x in IDS[m].get("anm", []) if 0 <= x < len(cmn.index)), None)
                     for m in members}
        if any(v is None for v in anm_by_id.values()):
            raise SystemExit("ERROR: equipo con miembro sin animacion valida en este AFS")
        mod = a.mod or "equipo_" + "_".join(re.sub(r"[^a-z0-9]", "", IDS[m]["name"].lower()) for m in members)
        d = os.path.join(mods, mod)
        for sub in ("modelos", "bocas", "moveset", "ui"):
            os.makedirs(os.path.join(d, sub), exist_ok=True)
        ccms, cams = [], []
        for k, m in enumerate(members):
            dm = IDS[m]
            open(os.path.join(d, "modelos", "forma%d.amb" % (k + 1)), "wb").write(cmn.entry(dm["models"][0]))
            open(os.path.join(d, "bocas", "forma%d.bin" % (k + 1)), "wb").write(cmn.entry(dm["lips"][0]))
            open(os.path.join(d, "moveset", "anm_forma%d.bin" % (k + 1)), "wb").write(
                cmn.entry(anm_by_id[m]))
            cam = cmn.entry(dm["cam"])
            at = capsulas.ccm_child(cam)
            cams.append((cam, at))
            ccms.append(cam[at[0]:at[0] + at[1]])
        cam0, at0 = cams[0]
        k0 = next(k for k, e in enumerate(capsulas.amb_children(cam0)) if e[0] == at0[0] and e[1] == at0[1])
        open(os.path.join(d, "moveset", "camara.bin"), "wb").write(
            capsulas.amb_rebuild(cam0, {k0: capsulas.ccm_merge_forms(ccms)}))
        # tecnicas de cada uno (sin sus transformaciones: en el equipo cada miembro va en su forma normal)
        tech = []
        for m in members:
            dm = IDS[m]
            tech += [x for x in dm.get("caps", []) if x not in dm.get("form_caps", []) and x not in tech]
        n = len(members)
        nombre = a.nombre or " & ".join(TEAM_NAMES.get(m, IDS[m]["name"].title()) for m in members)
        toml = ['[personaje]', 'nombre = %s' % json.dumps(nombre),
                'donante = %d' % members[0],
                'equipo = %s' % toml_list(members),
                'modelos = %s' % json.dumps(["modelos/forma%d.amb" % (k + 1) for k in range(n)]),
                'modelos_por_traje = %d' % n,
                'bocas = %s' % json.dumps(["bocas/forma%d.bin" % (k + 1) for k in range(n)]),
                'formas = %d' % n,
                'formas_de = %s' % toml_list([v for m in members for v in (m, 0)]),
                'moveset = %s' % json.dumps(["moveset/anm_forma%d.bin" % (k + 1) for k in range(n)]),
                'camara = "moveset/camara.bin"',
                'capsulas_nativas = %s' % toml_list(tech[:7]),
                'combos_tecnica = false',
                'altura = false', '']
        open(os.path.join(d, "personaje.toml"), "w", encoding="utf-8").write("\n".join(toml))
        log("equipo creado: mods/%s (%s); se monta al pulsar JUGAR o Reconstruir ahora" % (mod, nombre))
        return 0
    finally:
        shutil.rmtree(work, ignore_errors=True)


def caps_cmd(a):
    """Lista / anade / quita / cambia las capsulas propias de un personaje (personaje.toml)."""
    mods = a.mods or default_mods()
    path = os.path.join(mods, a.mod, "personaje.toml")
    caps = read_caps(path)
    changed = False
    if a.importar:
        c = toml_file(path).get("personaje", {})
        new = import_caps(a, path, c, os.path.join(mods, a.mod))
        if new is None:
            return 1
        if new != caps:
            if caps:              # copia de seguridad de las que habia (nunca se pierden)
                shutil.copy2(path, path + ".antes_de_importar")
            caps = new
            changed = True
    if a.anadir:
        name, kind = a.anadir[0][:40], a.anadir[1]
        if kind not in CAP_TEMPLATES:
            log("!! tipo desconocido: %s (especial, definitiva o transformacion)" % kind)
            return 1
        c = {"nombre": name, "tipo": kind}
        if kind == "transformacion":
            c["forma"] = int(a.anadir[2]) if len(a.anadir) > 2 else 1
        caps.append(c)
        changed = True
    if a.quitar is not None and 0 <= a.quitar < len(caps):
        caps.pop(a.quitar)
        changed = True
    if a.renombrar:
        i = int(a.renombrar[0])
        if 0 <= i < len(caps):
            caps[i]["nombre"] = a.renombrar[1][:40]
            changed = True
    if a.ki:                  # barras exigidas por una transformacion (0..7)
        i = int(a.ki[0])
        if 0 <= i < len(caps):
            caps[i]["ki"] = max(0, min(7, int(a.ki[1])))
            changed = True
    if a.subir is not None and 0 < a.subir < len(caps):
        caps[a.subir - 1], caps[a.subir] = caps[a.subir], caps[a.subir - 1]
        changed = True
    if changed:
        write_caps(path, caps)
        log("capsulas de %s: %d" % (a.mod, len(caps)))
    if a.json:
        print(json.dumps(caps, ensure_ascii=False))
    else:
        for i, c in enumerate(caps):
            log("%d. %s (%s%s)" % (i, c.get("nombre"), c.get("tipo"),
                                   " forma %s%s" % (c.get("forma", 1), ", ki %s" % c["ki"] if "ki" in c else "")
                                   if c.get("tipo") == "transformacion" else ""))
    return 0


def asegurar_rotulo_heroe(mods, us):
    """Si el Heroe esta montado (historia_heroe_35..37 + heroe_propio/ficha.txt) y falta mods/heroe_nombres, lo genera con el nombre
    de la ficha (cac/nombre_levelup.py). Sin el, la subida de nivel de DU sale con el recuadro de nombre vacio."""
    try:
        if os.path.isfile(os.path.join(mods, "heroe_nombres", "nombres.json")) or not os.path.isfile(os.path.join(mods, "historia_heroe_35", "campana.toml")):
            return
        with open(os.path.join(mods, "heroe_propio", "ficha.txt"), encoding="utf-8") as f:
            ficha = f.readline().strip()
        nombre = next((p[7:] for p in ficha.split(";") if p.startswith("nombre=")), "") or "Heroe"
        sys.path.insert(0, os.path.join(HERE, "cac"))
        try:
            import nombre_levelup  # noqa: PLC0415
        finally:
            sys.path.pop(0)
        rc = nombre_levelup.montar(mods, us, {c: nombre for c in nombre_levelup.CASILLAS})
        log("rotulo de nombre del Heroe: generado (%r, rc %s)" % (nombre, rc))
    except Exception as e:  # noqa: BLE001 (sin rotulo el juego sigue: recuadro vacio)
        log("!! rotulo de nombre del Heroe no generado: %s" % e)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    b = sub.add_parser("construir")
    b.add_argument("--mods")
    b.add_argument("--us", help="carpeta con data_cmn.afs y data_usi.afs (us/)")
    b.add_argument("--force", action="store_true")
    b.add_argument("--b1-iso", help="ISO de B1 elegida por el lanzador para los gritos")
    b.add_argument("--iw", help="carpeta de Infinite World (para sus voces); por defecto ps2_games/")
    n = sub.add_parser("nuevo")
    n.add_argument("--mods")
    n.add_argument("--us", help="carpeta con data_cmn.afs (para la vista previa)")
    n.add_argument("--mod", required=True)
    n.add_argument("--nombre", required=True)
    n.add_argument("--donante", type=int, default=21)
    n.add_argument("--id", type=int)
    n.add_argument("--modelo", action="append", required=True)
    n.add_argument("--cara", help="arte de la cara para el icono (mejor PNG con fondo transparente)")
    n.add_argument("--icono", help="icono terminado (se usa tal cual)")
    n.add_argument("--retrato", help="arte para los retratos P1/P2")
    n.add_argument("--retrato-p1", help="retrato P1 terminado (512x512)")
    n.add_argument("--retrato-p2", help="retrato P2 terminado (512x512)")
    n.add_argument("--captura", help="collage 3x2 de capturas (reserva si el modelo no se puede renderizar)")
    n.add_argument("--despues-de", type=int, help="ID tras el que aparece su casilla en la rueda")
    n.add_argument("--por-traje", type=int, default=1, help="modelos (formas) por traje, en orden traje1: forma1, forma2...")
    q = sub.add_parser("equipo", help="Tag Team: personaje nuevo con 2-4 miembros (formas) y relevo P+K+G")
    q.add_argument("--mods")
    q.add_argument("--us")
    q.add_argument("--miembros", nargs="+", required=True, help="IDs de B3 (0 Goku, 7 Vegeta...)")
    q.add_argument("--nombre")
    q.add_argument("--mod")
    e = sub.add_parser("estado", help="plazas libres / ocupadas")
    e.add_argument("--mods")
    e.add_argument("--json", action="store_true")
    v = sub.add_parser("vista", help="vista previa de icono, rotulo y retratos de un mod fuente")
    v.add_argument("--mods")
    v.add_argument("--us")
    v.add_argument("--mod", required=True)
    v.add_argument("--icono-fuente", choices=("modelo", "imagen", "terminado"))
    v.add_argument("--retrato-fuente", choices=("modelo", "imagen", "terminado"))
    v.add_argument("--imagenes", choices=("originales", "modelo"),
                   help="atajo para ports con imagenes propias (p.ej. Infinite World): conservar las "
                        "originales o generar icono y retratos desde el modelo 3D como el resto")
    v.add_argument("--icono-ajuste", help="zoom,dx,dy,giro")
    v.add_argument("--retrato-ajuste", help="zoom,dx,dy,giro")
    v.add_argument("--id", type=int, help="plaza pedida (22-26, 31 o 44-63; -1 = automatica)")
    v.add_argument("--nombre")
    v.add_argument("--despues-de", type=int, help="ID tras el que va la casilla (-1 = el donante)")
    v.add_argument("--guardar", action="store_true", help="escribe los cambios en personaje.toml")
    v.add_argument("--solo", choices=("icono", "retrato"), help="regenera solo esa imagen (mas rapido)")
    v.add_argument("--cara", help="importa arte de la cara (icono_fuente = imagen)")
    v.add_argument("--icono", help="importa un icono terminado (icono_fuente = terminado)")
    v.add_argument("--retrato", help="importa arte para los retratos (retrato_fuente = imagen)")
    k = sub.add_parser("capsulas", help="capsulas propias de un personaje: listar / anadir / quitar")
    k.add_argument("--mods")
    k.add_argument("--mod", required=True)
    k.add_argument("--anadir", nargs="+", metavar=("NOMBRE", "TIPO"),
                   help="NOMBRE TIPO [FORMA]: especial | definitiva | transformacion")
    k.add_argument("--quitar", type=int, help="indice (0 = la primera)")
    k.add_argument("--renombrar", nargs=2, metavar=("INDICE", "NOMBRE"))
    k.add_argument("--subir", type=int, help="sube una posicion la capsula INDICE (cambia su orden)")
    k.add_argument("--ki", nargs=2, metavar=("INDICE", "BARRAS"),
                   help="transformacion: barras de ki EXIGIDAS (no se gastan), 0..7")
    k.add_argument("--json", action="store_true")
    k.add_argument("--importar", nargs="?", const="auto", choices=GAMES,
                   help="crea las capsulas desde el moveset del port (juego: auto, iw, b1, b2, b3)")
    k.add_argument("--lista", help="nombres de las capsulas: .xlsx de IW, lista de B3 o 'ID: Nombre'")
    k.add_argument("--catalogo", help="catalogo #SKA del juego de origen (B1/B2: tipo de cada capsula)")
    a = ap.parse_args()
    if a.cmd == "construir" and a.b1_iso:
        import b1port  # noqa: PLC0415
        b1port.find_b1_iso = lambda: a.b1_iso
    if a.cmd == "construir":   # el rotulo de nombre del Heroe en la subida de nivel de DU tiene que estar antes de que el juego cargue sus bancos
        rc = build(a)
        asegurar_rotulo_heroe(a.mods or default_mods(), a.us or default_us())
        return rc
    try:
        return {"construir": build, "nuevo": new_char, "equipo": make_team, "estado": status, "vista": preview,
                "capsulas": caps_cmd}[a.cmd](a)
    except VistaError as e:
        raise SystemExit(str(e)) from None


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
    with cronometro("roster_build", detalle=" ".join(sys.argv[1:2])):
        rc = main()
    sys.exit(rc)
