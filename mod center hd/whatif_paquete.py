#!/usr/bin/env python3
"""Paquete de una historia What-If: el mismo formato para el Kit de Modding y para el lanzador.

  whatif_NOMBRE.zip
    whatif_NOMBRE.toml                  la historia (campanas/plantilla_whatif.toml)
    whatif_NOMBRE.escenas3d.toml        sus escenas 3D
    whatif_NOMBRE/portada.png           opcional: la imagen que se ve antes de instalar
    whatif_NOMBRE/*.png                 opcional: dibujos propios ([bustos], paginas)

Solo textos y dibujos propios: el arte del juego se saca de la copia de cada uno al montar (campana.py).

  python whatif_paquete.py [--mods M] [--us U] [--salida R.toml] ver PAQUETE.zip
                                                                instalar PAQUETE.zip
                                                                quitar whatif_NOMBRE
                                                                lista
                                                                nueva whatif_NOMBRE
                                                                comprobar whatif_NOMBRE | PAQUETE.zip
                                                                exportar whatif_NOMBRE [salida.zip]
Con --salida el resultado va en TOML (lo lee el lanzador)."""

import argparse
import glob
import hashlib
import json
import os
import re
import shutil
import stat
import subprocess
import sys
import time
import tomllib
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
CAMPANAS = os.path.join(HERE, "campanas")
NOMBRE = re.compile(r"whatif_[a-z0-9_]{1,40}")
ARCHIVO = re.compile(r"[A-Za-z0-9_\-]{1,60}\.(png|txt|md)", re.I)
REFERENCIA = re.compile(r"\.(png|jpe?g|bmp|gif|webp|tga|dds|ttf|otf|ttc|bin|toml|json|wav|ogg|mp3)$", re.I)
MAX_ZIP, MAX_ARCHIVO, MAX_TOTAL, MAX_ENTRADAS, MAX_TOML, MAX_LADO = 40 << 20, 8 << 20, 60 << 20, 200, 1 << 20, 4096


class Fallo(Exception):
    """codigo: no_es_paquete, danado, ruta, tipo, tamano, historia, de_serie, choque, montaje, sin_juego, no_instalada."""

    def __init__(self, codigo, detalle=""):
        super().__init__("%s: %s" % (codigo, detalle))
        self.codigo, self.detalle = codigo, detalle


def sello():
    return time.strftime("%Y%m%d_%H%M%S") + "_%03d" % (time.time_ns() // 1_000_000 % 1000)


# ------------------------------------------------------------------ leer y validar
def revisar_toml(texto, donde):
    try:
        cfg = tomllib.loads(texto)
    except (tomllib.TOMLDecodeError, RecursionError) as e:
        raise Fallo("historia", "%s: %s" % (donde, e))
    return cfg


def referencias(nodo, clave=""):
    """Todas las cadenas de la historia que nombran un archivo."""
    if isinstance(nodo, dict):
        for k, v in nodo.items():
            yield from referencias(v, k)
    elif isinstance(nodo, list):
        for v in nodo:
            yield from referencias(v, clave)
    elif isinstance(nodo, str) and (clave in ("archivo", "png") or REFERENCIA.search(nodo.strip())):
        yield clave, nodo


def ruta_segura(r):
    r = r.replace("\\", "/")
    return bool(r) and not r.startswith("/") and ":" not in r and ".." not in r.split("/")


def revisar_png(datos, nombre):
    if len(datos) < 24 or datos[:8] != b"\x89PNG\r\n\x1a\n" or datos[12:16] != b"IHDR":
        raise Fallo("tipo", "%s no es un PNG" % nombre)
    ancho, alto = int.from_bytes(datos[16:20], "big"), int.from_bytes(datos[20:24], "big")
    if not 0 < ancho <= MAX_LADO or not 0 < alto <= MAX_LADO:
        raise Fallo("tamano", "%s: %dx%d" % (nombre, ancho, alto))


def abrir(paquete):
    """{ruta dentro del paquete: bytes}, ya validado. No escribe nada."""
    try:
        if os.path.getsize(paquete) > MAX_ZIP:
            raise Fallo("tamano", "%d MB" % (os.path.getsize(paquete) >> 20))
        with zipfile.ZipFile(paquete) as z:
            infos = [i for i in z.infolist() if not i.is_dir()]
            historias = [i.filename for i in infos if re.fullmatch(r"(?:[^/\\]+/)?whatif_[^/\\]*\.toml", i.filename)
                         and not i.filename.endswith(".escenas3d.toml")]
            if len(historias) != 1:
                raise Fallo("no_es_paquete")
            if len(infos) > MAX_ENTRADAS or sum(i.file_size for i in infos) > MAX_TOTAL:
                raise Fallo("tamano", "%d archivos" % len(infos))
            envoltorio = historias[0][:historias[0].rfind("/") + 1]   # «Enviar a > carpeta comprimida» envuelve
            nombre = historias[0][len(envoltorio):-5]
            if not NOMBRE.fullmatch(nombre):
                raise Fallo("historia", "nombre %r: usa whatif_ y letras minusculas, numeros o _" % nombre)
            archivos = {}
            for i in infos:
                r = i.filename
                if not ruta_segura(r) or "\\" in r:
                    raise Fallo("ruta", r)
                if stat.S_ISLNK(i.external_attr >> 16) or i.flag_bits & 1:
                    raise Fallo("tipo", "%s (enlace o con contrasena)" % r)
                if not r.startswith(envoltorio):
                    raise Fallo("ruta", r)
                r = r[len(envoltorio):]
                partes = r.split("/")
                valido = (r in (nombre + ".toml", nombre + ".escenas3d.toml")
                          or len(partes) == 2 and partes[0] == nombre and ARCHIVO.fullmatch(partes[1])
                          or len(partes) == 1 and r.lower() in ("leeme.txt", "readme.md", "readme.txt", "leeme.md"))
                if not valido:
                    raise Fallo("tipo", r)
                if i.file_size > (MAX_TOML if r.endswith(".toml") else MAX_ARCHIVO):
                    raise Fallo("tamano", r)
                with z.open(i) as f:
                    archivos[r] = f.read(i.file_size + 1)
                if len(archivos[r]) != i.file_size:
                    raise Fallo("danado", r)
    except Fallo:
        raise
    except (OSError, zipfile.BadZipFile, ValueError, EOFError, NotImplementedError, RuntimeError, OverflowError) as e:
        raise Fallo("danado", str(e))
    except Exception as e:   # zlib.error y demas: el paquete es ajeno
        raise Fallo("danado", type(e).__name__)
    return nombre, archivos, revisar(nombre, archivos)


def revisar(nombre, archivos):
    escenas = nombre + ".escenas3d.toml"
    if escenas not in archivos:
        raise Fallo("historia", "falta %s" % escenas)
    for r, datos in archivos.items():
        if r.lower().endswith(".png"):
            revisar_png(datos, r)
    textos = {}
    for r in (nombre + ".toml", escenas):
        try:
            textos[r] = revisar_toml(archivos[r].decode("utf-8-sig"), r)
        except UnicodeDecodeError:
            raise Fallo("historia", "%s: no es UTF-8" % r)
        for _k, ref in referencias(textos[r]):
            if not ruta_segura(ref):
                raise Fallo("ruta", ref)
    cfg = textos[nombre + ".toml"]
    w, info = cfg.get("whatif"), cfg.get("campana")
    if not isinstance(w, dict) or not isinstance(info, dict):
        raise Fallo("historia", "faltan [campana] o [whatif]")
    if info.get("mod") != nombre:
        raise Fallo("historia", "[campana] mod tiene que ser %r" % nombre)
    if not isinstance(cfg.get("capitulo"), list) or not cfg["capitulo"]:
        raise Fallo("historia", "no tiene ningun [[capitulo]]")
    return cfg


# ------------------------------------------------------------------ que necesita
def personajes_instalados(mods):
    """Nombres (en minusculas) de los personajes que anaden los mods activos (roster.toml)."""
    out = set()

    def recorre(n):
        if isinstance(n, dict):
            if isinstance(n.get("nombre"), str):
                out.add(n["nombre"].casefold())
            for v in n.values():
                recorre(v)
        elif isinstance(n, list):
            for v in n:
                recorre(v)

    for d in activos(mods):
        try:
            with open(os.path.join(mods, d, "roster.toml"), "rb") as f:
                recorre(tomllib.load(f))
        except (OSError, ValueError):
            pass
    return out


def activos(mods):
    if not os.path.isdir(mods):
        return []
    return [d for d in os.listdir(mods) if not d.startswith(".") and not d.endswith(".disabled")
            and os.path.isdir(os.path.join(mods, d)) and not os.path.exists(os.path.join(mods, d, ".disabled"))]


def faltan(cfg, mods):
    """[(nombre que se ensena, clave)] de lo que pide la historia y no esta."""
    w, hay, out = cfg.get("whatif", {}), personajes_instalados(mods), []
    pide = []
    for r in w.get("requiere", []) if isinstance(w.get("requiere"), list) else []:
        if isinstance(r, dict) and isinstance(r.get("personaje"), str):
            pide.append((str(r.get("nombre") or r["personaje"]), r["personaje"]))
    if isinstance(w.get("jugador"), str):
        pide.append((w["jugador"], w["jugador"]))
    for visible, clave in pide:
        if clave.casefold() not in hay and visible not in out:
            out.append(visible)
    return out


# ------------------------------------------------------------------ rutas de lo instalado
def marca(nombre):
    return os.path.join(CAMPANAS, nombre + ".paquete.json")   # solo las instaladas: las del juego no la tienen


def trozos(mods, nombre):
    """Todo lo que es de una historia instalada."""
    r = [os.path.join(CAMPANAS, nombre + s) for s in (".toml", ".escenas3d.toml", ".paquete.json", "")]
    return [p for p in r + [os.path.join(mods, nombre), os.path.join(mods, nombre + ".disabled")] if os.path.exists(p)]


def respaldo(mods, nombre):
    return os.path.join(os.path.dirname(os.path.abspath(mods)), "mods_respaldo", "%s_%s" % (nombre, sello()))


def apartar(rutas, destino):
    """Mueve a `destino` (nada se borra). Si algo falla, devuelve lo movido y lo dice."""
    movidos = []
    try:
        for p in rutas:
            sub = "campanas" if os.path.dirname(p) == CAMPANAS else "mods"
            d = os.path.join(destino, sub, os.path.basename(p))
            os.makedirs(os.path.dirname(d), exist_ok=True)
            os.rename(p, d)
            movidos.append((d, p))
    except OSError as e:
        devolver(movidos)
        raise Fallo("montaje", "no se pudo mover %s (cierra el juego y el Kit): %s" % (p, e.strerror or e))
    return movidos


def devolver(movidos):
    for d, p in reversed(movidos):
        os.rename(d, p)


# ------------------------------------------------------------------ choques
def entradas(mod_dir):
    """{(region, afs, entrada): carpeta} de lo que un mod pone dentro de los .afs."""
    out = {}
    for region in ("us", "eu"):
        for a in glob.glob(os.path.join(glob.escape(mod_dir), region, "*.afs")):
            if os.path.isdir(a):
                for e in os.listdir(a):
                    if os.path.isdir(os.path.join(a, e)):
                        out[(region, os.path.basename(a).lower(), e)] = os.path.join(a, e)
    return out


def huella(carpeta):
    h = hashlib.sha1()
    for dp, ds, fs in os.walk(carpeta):
        ds.sort()
        for f in sorted(fs):
            h.update(f.lower().encode())
            with open(os.path.join(dp, f), "rb") as x:
                h.update(x.read())
    return h.digest()


def choques(mods, nombre):
    """[otro mod] que toca una entrada de `nombre` con otros datos (dos asi cierran el juego)."""
    mias = entradas(os.path.join(mods, nombre))
    mal = set()
    for d in activos(mods):
        if d == nombre:
            continue
        suyas = entradas(os.path.join(mods, d))
        if any(huella(mias[k]) != huella(suyas[k]) for k in mias.keys() & suyas.keys()):
            mal.add(d)
    return sorted(mal)


# ------------------------------------------------------------------ ordenes
def ficha(nombre, cfg, mods):
    w = cfg["whatif"]
    texto = lambda c: {k[len(c) + 1:]: str(v) for k, v in w.items() if k.startswith(c + "_") and isinstance(v, str)}
    jugador = w.get("jugador", (w.get("personajes") or [None])[0])
    return {"nombre": nombre, "autor": str(cfg["campana"].get("autor", "")), "titulo": texto("titulo"),
            "subtitulo": texto("subtitulo"), "descripcion": texto("descripcion"),
            "jugador": jugador if isinstance(jugador, str) else "",
            "jugador_id": jugador if isinstance(jugador, int) else -1,
            "combates": sum(1 for c in cfg["capitulo"] if isinstance(c, dict) and "rival" in c),
            "falta": faltan(cfg, mods), "instalada": os.path.isfile(marca(nombre)),
            "de_serie": os.path.isfile(os.path.join(CAMPANAS, nombre + ".toml")) and not os.path.isfile(marca(nombre))}


def miniatura(png, destino):
    """La portada como la pinta el lanzador: ancho, alto (u32) y pixeles RGBA. "" si no se puede."""
    try:
        import io  # noqa: PLC0415

        from PIL import Image  # noqa: PLC0415
        im = Image.open(io.BytesIO(png)).convert("RGBA")
        im.thumbnail((540, 300))
    except (ImportError, OSError, ValueError, SyntaxError, Image.DecompressionBombError):
        return ""   # sin imagen se instala igual
    with open(destino, "wb") as f:
        f.write(im.width.to_bytes(4, "little") + im.height.to_bytes(4, "little") + im.tobytes())
    return destino


def ver(a):
    nombre, archivos, cfg = abrir(a.que)
    r = ficha(nombre, cfg, a.mods)
    r["portada"] = ""
    img = archivos.get(nombre + "/portada.png")
    if img and a.salida:
        r["portada"] = miniatura(img, os.path.splitext(os.path.abspath(a.salida))[0] + ".rgba")
    if r["de_serie"]:
        raise Fallo("de_serie", nombre)
    return r


def montar(a, nombre):
    """campana.py montar. El ultimo ERROR es lo que se ensena."""
    orden = [sys.executable, "-X", "utf8", os.path.join(HERE, "campana.py"), "--mods", a.mods, "--bustos-nativos"]
    if a.us:
        orden += ["--us", a.us]
    p = subprocess.run(orden + ["montar", os.path.join(CAMPANAS, nombre + ".toml")], capture_output=True, cwd=HERE,
                       creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    log = (p.stdout + p.stderr).decode("utf-8", "replace")
    print(log)
    if p.returncode:
        mal = [x for x in log.splitlines() if "ERROR" in x] or log.strip().splitlines()[-3:]
        raise Fallo("montaje", "\n".join(mal[-4:]))


def instalar(a):
    nombre, archivos, cfg = abrir(a.que)
    if os.path.isfile(os.path.join(CAMPANAS, nombre + ".toml")) and not os.path.isfile(marca(nombre)):
        raise Fallo("de_serie", nombre)
    if a.us and not os.path.isfile(os.path.join(a.us, "data_cmn.afs")):
        raise Fallo("sin_juego", a.us)
    os.makedirs(a.mods, exist_ok=True)
    temporal = os.path.join(a.mods, ".install_" + sello())   # oculta: ListMods no la ve
    for r, datos in archivos.items():
        d = os.path.join(temporal, *r.split("/"))
        os.makedirs(os.path.dirname(d), exist_ok=True)
        with open(d, "wb") as f:
            f.write(datos)

    copia = respaldo(a.mods, nombre)
    antes = apartar(trozos(a.mods, nombre), copia)   # actualizar: la version anterior espera aparte
    mod = os.path.join(a.mods, nombre)
    try:
        os.makedirs(mod)
        with open(os.path.join(mod, ".disabled"), "w") as f:   # apagada hasta comprobarla
            f.write("disabled\n")
        for n in (nombre + ".toml", nombre + ".escenas3d.toml", nombre):
            o = os.path.join(temporal, n)
            if os.path.exists(o):
                os.rename(o, os.path.join(CAMPANAS, n))
        with open(marca(nombre), "w", encoding="utf-8") as f:
            json.dump({"instalada": sello(), "origen": os.path.basename(a.que)}, f)
        montar(a, nombre)
        if not os.path.isfile(os.path.join(mod, "campana.toml")):
            raise Fallo("montaje", "el montaje no dejo la historia en %s" % mod)
        mal = choques(a.mods, nombre)
        if mal:
            raise Fallo("choque", ", ".join(mal))
        os.remove(os.path.join(mod, ".disabled"))
    except BaseException:
        apartar(trozos(a.mods, nombre), os.path.join(copia, "intento"))   # todo como estaba
        devolver(antes)
        raise
    finally:
        shutil.rmtree(temporal, ignore_errors=True)   # solo lo que acaba de extraer esta orden
    return ficha(nombre, cfg, a.mods)


def quitar(a):
    if not NOMBRE.fullmatch(a.que) or not os.path.isfile(marca(a.que)):
        raise Fallo("no_instalada", a.que)
    destino = respaldo(a.mods, a.que)
    apartar(trozos(a.mods, a.que), destino)
    return {"nombre": a.que, "respaldo": destino}


def lista(a):
    out = []
    for f in sorted(glob.glob(os.path.join(glob.escape(CAMPANAS), "whatif_*.toml"))):
        nombre = os.path.basename(f)[:-5]
        if "." in nombre:
            continue
        try:
            with open(f, "rb") as x:
                cfg = tomllib.load(x)
            r = ficha(nombre, cfg, a.mods)
        except (OSError, ValueError, KeyError, TypeError):
            continue
        r["activa"] = not (os.path.exists(os.path.join(a.mods, nombre, ".disabled"))
                           or os.path.isdir(os.path.join(a.mods, nombre + ".disabled")))
        r["montada"] = os.path.isfile(os.path.join(a.mods, nombre, "campana.toml"))
        img = os.path.join(CAMPANAS, nombre, "portada.png")
        r["portada"] = img if os.path.isfile(img) else ""
        out.append(r)
    return {"historia": out}


def nueva(a):
    if not NOMBRE.fullmatch(a.que):
        raise Fallo("historia", "usa whatif_ y letras minusculas, numeros o _")
    toml = os.path.join(CAMPANAS, a.que + ".toml")
    if os.path.exists(toml):
        raise Fallo("historia", "ya existe %s" % toml)
    for sufijo in (".toml", ".escenas3d.toml"):
        with open(os.path.join(CAMPANAS, "plantilla_whatif" + sufijo), encoding="utf-8") as f:
            texto = f.read().replace("whatif_mi_historia", a.que)
        with open(os.path.join(CAMPANAS, a.que + sufijo), "w", encoding="utf-8", newline="") as f:
            f.write(texto)
    os.makedirs(os.path.join(CAMPANAS, a.que), exist_ok=True)   # dibujos propios y portada.png
    return {"nombre": a.que, "toml": toml}


def empaquetar(nombre, destino):
    """De campanas/ al zip: los dibujos que use la historia pasan a la carpeta NOMBRE/ del paquete."""
    archivos, usados = {}, {}
    for n in (nombre + ".toml", nombre + ".escenas3d.toml"):
        try:
            with open(os.path.join(CAMPANAS, n), encoding="utf-8-sig") as f:
                texto = f.read()
        except OSError:
            raise Fallo("historia", "falta %s" % n)
        for _k, ref in referencias(revisar_toml(texto, n)):
            origen = os.path.join(CAMPANAS, ref)
            if not os.path.isfile(origen):   # fuente de Windows, o algo que comprobar dira
                continue
            if not ruta_segura(ref):
                raise Fallo("ruta", ref)
            dentro = "%s/%s" % (nombre, os.path.basename(ref))
            if usados.setdefault(dentro, os.path.normcase(os.path.abspath(origen))) != os.path.normcase(os.path.abspath(origen)):
                raise Fallo("historia", "dos dibujos se llaman %s" % os.path.basename(ref))
            for comilla in ('"', "'"):
                texto = texto.replace(comilla + ref + comilla, comilla + dentro + comilla)
        archivos[n] = texto.encode("utf-8")
    portada = os.path.join(CAMPANAS, nombre, "portada.png")
    if os.path.isfile(portada):
        usados.setdefault(nombre + "/portada.png", portada)
    for dentro, origen in usados.items():
        with open(origen, "rb") as f:
            archivos[dentro] = f.read()
    tmp = destino + ".tmp"
    os.makedirs(os.path.dirname(os.path.abspath(destino)), exist_ok=True)
    with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED) as z:
        for n, datos in archivos.items():
            z.writestr(n, datos)
    try:
        abrir(tmp)   # sale tal como lo aceptara quien lo instale
    except Fallo:
        os.remove(tmp)
        raise
    os.replace(tmp, destino)
    return destino


def exportar(a):
    if not NOMBRE.fullmatch(a.que):
        raise Fallo("historia", "usa whatif_ y letras minusculas, numeros o _")
    destino = a.destino or os.path.join(os.path.dirname(os.path.abspath(a.mods)), "mods_compartidos", a.que + ".zip")
    return {"nombre": a.que, "zip": empaquetar(a.que, destino)}


def comprobar(a):
    if a.que.lower().endswith(".zip"):
        nombre, _archivos, cfg = abrir(a.que)
        return ficha(nombre, cfg, a.mods)
    nombre = a.que
    if not NOMBRE.fullmatch(nombre):
        raise Fallo("historia", "usa whatif_ y letras minusculas, numeros o _")
    orden = [sys.executable, "-X", "utf8", os.path.join(HERE, "campana.py"), "--mods", a.mods] + (["--us", a.us] if a.us else [])
    p = subprocess.run(orden + ["comprobar", os.path.join(CAMPANAS, nombre + ".toml")], cwd=HERE, capture_output=True)
    log = (p.stdout + p.stderr).decode("utf-8", "replace")
    print(log)
    if p.returncode:
        raise Fallo("montaje", "\n".join(([x for x in log.splitlines() if "ERROR" in x] or log.splitlines())[-6:]))
    return {"nombre": nombre, "bien": True}


# ------------------------------------------------------------------ salida
def a_toml(d):
    """TOML minimo (cadenas, numeros, bool, listas, tablas de textos y [[tablas]]): lo lee el lanzador."""
    def v(x):
        if isinstance(x, bool):
            return "true" if x else "false"
        if isinstance(x, int):
            return str(x)
        if isinstance(x, str):
            return json.dumps(x, ensure_ascii=False).replace("\x7f", "\\u007f")
        if isinstance(x, list):
            return "[" + ", ".join(v(i) for i in x) + "]"
        return "{ " + ", ".join("%s = %s" % (json.dumps(k), v(i)) for k, i in x.items()) + " }"

    tablas = {k: x for k, x in d.items() if isinstance(x, list) and x and all(isinstance(i, dict) for i in x)}
    out = ["%s = %s" % (k, v(x)) for k, x in d.items() if k not in tablas]
    for k, filas in tablas.items():
        for fila in filas:
            out += ["", "[[%s]]" % k] + ["%s = %s" % (c, v(x)) for c, x in fila.items()]
    return "\n".join(out) + "\n"


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--mods", default=os.path.join(os.path.dirname(HERE), "mods"))
    p.add_argument("--us", help="carpeta us/ del juego")
    p.add_argument("--salida", help="resultado en TOML")
    p.add_argument("orden", choices=("ver", "instalar", "quitar", "lista", "nueva", "comprobar", "exportar"))
    p.add_argument("que", nargs="?", default="")
    p.add_argument("destino", nargs="?")
    a = p.parse_args(argv)
    # campana.py corre desde su carpeta: una ruta relativa acabaria montando en otro sitio
    a.mods = os.path.abspath(a.mods)
    a.us = os.path.abspath(a.us) if a.us else a.us
    try:
        r, codigo = {"ok": True, **globals()[a.orden](a)}, 0
    except Fallo as e:
        r, codigo = {"ok": False, "codigo": e.codigo, "detalle": e.detalle}, 2 if e.codigo == "no_es_paquete" else 1
    except OSError as e:
        r, codigo = {"ok": False, "codigo": "montaje", "detalle": str(e)}, 1
    texto = a_toml(r)
    if a.salida:
        os.makedirs(os.path.dirname(os.path.abspath(a.salida)), exist_ok=True)
        with open(a.salida, "w", encoding="utf-8") as f:
            f.write(texto)
    else:
        print(texto)
    return codigo


if __name__ == "__main__":
    sys.exit(main())
