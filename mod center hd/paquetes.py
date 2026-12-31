#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""paquetes.py - instala, quita y comprime los paquetes que se bajan aparte (personajes SDBH y Another Road).

Un paquete es un .tar.xz con una sola carpeta <id>/ dentro. El catalogo (paquetes.toml) trae su tamano y su SHA-256.
Los crea tools/novas_mods.py paquetes; los baja el launcher (src/launcher/paquetes.inl), que llama a este guion.

  paquetes.py instalar  --juego DIR --catalogo paquetes.toml --id ID --archivo ID.tar.xz
  paquetes.py unico     --juego DIR --archivo todo.zip [--id ID ...]     (paquete unico bajado a mano)
  paquetes.py quitar    --juego DIR --id ID [--id ID ...]
  paquetes.py compactar --juego DIR                                      (mods/_roster, tras montar la plantilla)
  paquetes.py prueba

«conversion» (conversores de otros juegos) se guarda en res/conversion y de ahi se copia a su sitio (repartir).
Nunca escribe fuera de mods/ (o de res/ para another_road) ni borra nada que el jugador haya cambiado: eso va a
mods_respaldo/. Lo instalado queda con la compresion transparente de Windows (LZX): ocupa la mitad y se lee igual.
"""
import argparse
import ctypes
from contextlib import ExitStack
import hashlib
import json
import os
import re
import shutil
import sys
import tarfile
import tempfile
import time
import tomllib
import zipfile
from concurrent.futures import ThreadPoolExecutor

ESTADO = "paquetes_instalados.json"                 # en mods/: {id: {sha256, huella}}
ID_OK = re.compile(r"[A-Za-z0-9][A-Za-z0-9_-]{0,63}")
RESERVADOS = re.compile(r"(?i)(con|prn|aux|nul|com\d|lpt\d)(\..*)?")
SHA256_OK = re.compile(r"[0-9a-f]{64}")
MARGEN = 256 << 20                                   # espacio que se deja libre siempre


class Error(Exception):
    """Fallo con codigo para que el launcher lo diga en el idioma del jugador (@error codigo detalle)."""


def raiz_de(juego, pid):
    return os.path.join(juego, "res" if pid in ("another_road", "conversion") else "mods")


def sha256(ruta):
    h = hashlib.sha256()
    with open(ruta, "rb") as f:
        for b in iter(lambda: f.read(4 << 20), b""):
            h.update(b)
    return h.hexdigest()


def sin_enlace(ruta):
    if os.path.islink(ruta) or getattr(os.path, "isjunction", lambda _: False)(ruta):
        raise Error("enlace", ruta)


def archivos(carpeta):
    def fallo(exc):
        raise exc

    for d, ds, fs in os.walk(carpeta, onerror=fallo):
        for x in ds + fs:
            sin_enlace(os.path.join(d, x))
        for f in fs:
            yield os.path.join(d, f)


def huella(carpeta, contenido=False):
    """La firma antigua de tamaños y fechas no detecta ediciones que conserven ambos."""
    r = []
    for p in archivos(carpeta):
        rel = os.path.relpath(p, carpeta).replace("\\", "/")
        if rel != ".disabled":
            s = os.stat(p)
            r.append(rel + "|" + sha256(p) if contenido else "%s|%d|%d" % (rel, s.st_size, int(s.st_mtime)))
    return hashlib.sha256("\n".join(sorted(r)).encode()).hexdigest()


def leer_estado(juego):
    p = os.path.join(juego, "mods", ESTADO)
    sin_enlace(os.path.dirname(p))
    sin_enlace(p)
    try:
        with open(p, encoding="utf-8") as f:
            estado = json.load(f)
        if not isinstance(estado, dict) or any(
                not ID_OK.fullmatch(k) or not isinstance(v, dict) or
                not all(isinstance(v.get(c), str) and SHA256_OK.fullmatch(v[c]) for c in ("sha256", "huella"))
                for k, v in estado.items()):
            raise ValueError(ESTADO)
        return estado
    except FileNotFoundError:
        return {}
    except (OSError, ValueError) as e:
        raise Error("estado", ESTADO) from e


def guardar_estado(juego, e):
    p = os.path.join(juego, "mods", ESTADO)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    fd, tmp = tempfile.mkstemp(dir=os.path.dirname(p), prefix=ESTADO + ".")
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            json.dump(e, f, indent=0, sort_keys=True)
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp, p)
    except BaseException:
        os.unlink(tmp)
        raise


def leer_catalogo(datos):
    cat, vistos = {}, set()
    for p in tomllib.loads(datos).get("paquete", []):
        if not isinstance(p, dict):
            raise Error("catalogo", "paquete")
        pid = p.get("id")
        if (not isinstance(pid, str) or not ID_OK.fullmatch(pid) or RESERVADOS.fullmatch(pid)
                or pid.casefold() in vistos or not isinstance(p.get("sha256"), str)
                or not SHA256_OK.fullmatch(p["sha256"])
                or not all(type(p.get(k)) is int and p[k] > 0 for k in ("size", "instalado", "archivos"))):
            raise Error("catalogo", pid)
        vistos.add(pid.casefold())
        cat[pid] = p
    if not cat:
        raise Error("catalogo", "paquete")
    return cat


# ---- compresion transparente de Windows (la de `compact /exe:lzx`, sin abrir un proceso por archivo) ----
def comprimir(rutas, hilos=8):
    """Comprime en su sitio, sin cambiar contenido ni fecha. Lo que no se deje (otro disco, ya comprimido) se queda igual."""
    if os.name != "nt":
        return
    from ctypes import wintypes as w
    k = ctypes.WinDLL("kernel32")
    k.CreateFileW.restype = w.HANDLE
    k.CreateFileW.argtypes = [w.LPCWSTR, w.DWORD, w.DWORD, w.LPVOID, w.DWORD, w.DWORD, w.HANDLE]
    k.DeviceIoControl.argtypes = [w.HANDLE, w.DWORD, w.LPVOID, w.DWORD, w.LPVOID, w.DWORD, w.LPVOID, w.LPVOID]
    k.CloseHandle.argtypes = [w.HANDLE]
    malo = ctypes.c_void_p(-1).value

    def uno(p):
        h = k.CreateFileW("\\\\?\\" + os.path.abspath(p), 0x80000000, 1 | 4, None, 3, 0, None)
        if h in (None, malo):
            return
        n = w.DWORD()
        ya = (w.DWORD * 8)()
        if not k.DeviceIoControl(h, 0x90310, None, 0, ya, 32, ctypes.byref(n), None):   # FSCTL_GET_EXTERNAL_BACKING
            pide = (w.DWORD * 5)(1, 2, 1, 1, 0)      # WOF v1, proveedor FILE, v1, LZX
            k.DeviceIoControl(h, 0x9030C, pide, 20, None, 0, ctypes.byref(n), None)     # FSCTL_SET_EXTERNAL_BACKING
        k.CloseHandle(h)

    with ThreadPoolExecutor(hilos) as ex:
        list(ex.map(uno, (p for p in rutas if os.path.getsize(p) > 4096)))


# ---- instalar y quitar ----
def ruta_segura(nombre, pid):
    """Trozos de la ruta de un miembro del paquete, o Error si pudiera acabar fuera de <pid>/."""
    trozos = nombre.split("/")
    if trozos[0] != pid or "\\" in nombre or ":" in nombre or any(
            t in ("", ".", "..") or t[-1] in ". " or RESERVADOS.fullmatch(t) or min(t) < " " for t in trozos):
        raise Error("ruta", nombre)
    return trozos


def renombrar(a, b):
    for i in range(20):                              # el antivirus o el indexador pueden tenerlo un momento
        try:
            return os.rename(a, b)
        except PermissionError:
            if i == 19:
                raise Error("ocupado", os.path.basename(a))
            time.sleep(0.25)


def rutas_paquete(juego, pid):
    """No elegir por el usuario si mantiene dos variantes de la misma instalación."""
    if not ID_OK.fullmatch(pid) or RESERVADOS.fullmatch(pid):
        raise Error("ruta", pid)
    base = raiz_de(juego, pid)
    sin_enlace(base)
    sin_enlace(os.path.join(juego, "mods_respaldo"))
    activo = os.path.join(base, pid)
    viejo = os.path.join(base, ".anterior_" + pid)
    nuevo = os.path.join(base, ".install_" + pid)
    for ruta in (activo, activo + ".disabled", viejo, viejo + ".disabled", nuevo):
        sin_enlace(ruta)
        if os.path.lexists(ruta) and not os.path.isdir(ruta):
            raise Error("ocupado", ruta)
    for ruta in (activo, viejo):
        if os.path.isdir(ruta) and os.path.isdir(ruta + ".disabled"):
            raise Error("duplicado", pid)
    return activo, viejo, nuevo


def recuperar(juego, pid):
    """Un corte entre dos cambios de nombre debe respetar también el estado desactivado."""
    activo, viejo, nuevo = rutas_paquete(juego, pid)
    sufijo = ".disabled" if os.path.isdir(viejo + ".disabled") else ""
    if os.path.isdir(viejo + sufijo):
        if any(os.path.isdir(activo + s) for s in ("", ".disabled")):
            apartar(juego, viejo + sufijo, pid)
        else:
            renombrar(viejo + sufijo, activo + sufijo)
    if os.path.isdir(nuevo):
        shutil.rmtree(nuevo)                         # solo restos de una extracción incompleta


def apartar(juego, ruta, nombre):
    d = os.path.join(juego, "mods_respaldo")
    os.makedirs(d, exist_ok=True)
    dest = os.path.join(d, "%s_%s" % (nombre, time.strftime("%Y%m%d_%H%M%S")))
    n = 1
    while os.path.exists(dest + ("_%d" % n if n > 1 else "")):
        n += 1
    renombrar(ruta, dest + ("_%d" % n if n > 1 else ""))


def retirar(juego, ruta, pid, estado, entrada):
    """Solo borrar la carpeta apartada si todos sus bytes están verificados."""
    sin_enlace(ruta)
    anterior = estado.get(pid, {})
    firma = anterior.get("contenido")
    if not firma and entrada and entrada["sha256"] == anterior.get("sha256"):
        firma = entrada["contenido"]                 # reinstalación de un paquete antiguo idéntico
    if firma and anterior.get("huella") == huella(ruta) and firma == huella(ruta, contenido=True):
        shutil.rmtree(ruta)
    else:
        apartar(juego, ruta, pid)


def quitar_vacias(raiz):
    """Tras una reversión, nunca retirar un archivo que no se pudo devolver."""
    for carpeta, _, _ in os.walk(raiz, topdown=False):
        try:
            os.rmdir(carpeta)
        except OSError:
            pass


def proyecciones(juego, origen):
    """Solo estas tres carpetas del juego reciben copias de res/conversion."""
    for p in archivos(origen):
        rel = os.path.relpath(p, origen)
        if rel == ".disabled":
            continue
        partes = rel.split(os.sep)
        if partes[0] not in ("awo_tools", "mod center hd", "mods_nativos") or len(partes) < 2:
            raise Error("ruta", rel)
        d = juego
        for nombre in partes:
            d = os.path.join(d, nombre)
            sin_enlace(d)
        yield p, rel, d


def recoger(juego, origen, deshacer):
    """Hasta guardar el estado, una retirada de los conversores se puede deshacer."""
    luego = None
    for p, rel, d in proyecciones(juego, origen):
        # La plantilla de «Desbloquear todo» pertenece también al juego base.
        if rel.replace("\\", "/").casefold() in ("mods_nativos/partida_100/data.bin",
                                                "mods_nativos/partida_100/dbz3.header"):
            continue
        if os.path.isfile(d) and os.path.getsize(d) == os.path.getsize(p) and sha256(d) == sha256(p):
            if luego is None:
                luego = tempfile.mkdtemp(prefix=".retiro_conversion_", dir=os.path.dirname(origen))
                deshacer.callback(quitar_vacias, luego)
            guardado = os.path.join(luego, rel)
            os.makedirs(os.path.dirname(guardado), exist_ok=True)
            renombrar(d, guardado)
            deshacer.callback(renombrar, guardado, d)
    return luego


def repartir(juego, origen, deshacer):
    """Las ediciones del jugador van a un respaldo distinto en cada operación."""
    resp = None
    for p, rel, d in proyecciones(juego, origen):
        if os.path.isfile(d):
            if sha256(d) == sha256(p):
                continue
            if resp is None:
                raiz = os.path.join(juego, "mods_respaldo")
                os.makedirs(raiz, exist_ok=True)
                resp = tempfile.mkdtemp(prefix=time.strftime("conversion_%Y%m%d_%H%M%S_"), dir=raiz)
                deshacer.callback(quitar_vacias, resp)
            guardado = os.path.join(resp, rel)
            os.makedirs(os.path.dirname(guardado), exist_ok=True)
            renombrar(d, guardado)
            deshacer.callback(renombrar, guardado, d)
        os.makedirs(os.path.dirname(d), exist_ok=True)
        with open(p, "rb") as src, open(d, "xb") as dst:
            deshacer.callback(os.remove, d)
            shutil.copyfileobj(src, dst, 1 << 20)
        shutil.copystat(p, d)


def publicar(juego, pid, estado, entrada=None):
    """La carpeta anterior sigue recuperable mientras quede alguna escritura pendiente."""
    activo, viejo, nuevo = rutas_paquete(juego, pid)
    sufijo = ".disabled" if os.path.isdir(activo + ".disabled") else ""
    antes, viejo = activo + sufijo, viejo + sufijo
    existe = os.path.isdir(antes)
    luego = None
    cambios = estado.copy()
    with ExitStack() as deshacer:
        if existe:
            if entrada and (sufijo or os.path.exists(os.path.join(antes, ".disabled"))):
                open(os.path.join(nuevo, ".disabled"), "a").close()
            renombrar(antes, viejo)
            deshacer.callback(renombrar, viejo, antes)
            if pid == "conversion":
                luego = recoger(juego, viejo, deshacer)
        if entrada:
            renombrar(nuevo, activo)
            deshacer.callback(renombrar, activo, nuevo)
            if pid == "conversion":
                repartir(juego, activo, deshacer)
            cambios[pid] = entrada
        else:
            cambios.pop(pid, None)
        guardar_estado(juego, cambios)
        deshacer.pop_all()
    if luego:
        shutil.rmtree(luego)
    if existe:
        retirar(juego, viejo, pid, estado, entrada)


def instalar(juego, p, archivo):
    pid = p["id"]
    base = raiz_de(juego, pid)
    rutas_paquete(juego, pid)
    estado = leer_estado(juego)
    os.makedirs(base, exist_ok=True)
    if os.path.getsize(archivo) != p["size"] or sha256(archivo) != p["sha256"]:
        raise Error("danado", pid)
    if shutil.disk_usage(base).free < p["instalado"] + MARGEN:
        raise Error("espacio", str((p["instalado"] + MARGEN) >> 20))
    recuperar(juego, pid)
    nuevo = os.path.join(base, ".install_" + pid)
    os.mkdir(nuevo)
    puestos, total = [], 0
    try:
        with tarfile.open(archivo, "r|xz") as t:
            for m in t:
                trozos = ruta_segura(m.name, pid)
                if not m.isreg() or len(trozos) < 2:  # ni enlaces, ni dispositivos, ni carpetas sueltas
                    raise Error("ruta", m.name)
                total += m.size
                if total > p["instalado"]:
                    raise Error("danado", pid)
                dest = os.path.join(nuevo, *trozos[1:])
                os.makedirs(os.path.dirname(dest), exist_ok=True)
                with open(dest, "xb") as f:
                    shutil.copyfileobj(t.extractfile(m), f, 1 << 20)
                os.utime(dest, (m.mtime, m.mtime))
                puestos.append(dest)
        if total != p["instalado"] or len(puestos) != p["archivos"]:
            raise Error("danado", pid)
        comprimir(puestos)
        publicar(juego, pid, estado, {"sha256": p["sha256"], "huella": huella(nuevo),
                                      "contenido": huella(nuevo, contenido=True)})
    except BaseException:
        if os.path.isdir(nuevo):
            shutil.rmtree(nuevo, ignore_errors=True)
        raise


def unico(juego, ruta_zip, ids):
    with zipfile.ZipFile(ruta_zip) as z:
        cat = leer_catalogo(z.read("paquetes.toml").decode("utf-8"))
        ids = ids or list(cat)
        tmp = os.path.join(juego, "novas_tmp")
        sin_enlace(tmp)
        os.makedirs(tmp, exist_ok=True)
        for i, pid in enumerate(ids):
            print("@progreso %d/%d %s" % (i, len(ids), cat[pid]["nombre"]), flush=True)
            fd, f = tempfile.mkstemp(prefix=pid + ".", suffix=".unico", dir=tmp)
            try:
                with os.fdopen(fd, "wb") as b, z.open(pid + ".tar.xz") as a:
                    shutil.copyfileobj(a, b, 1 << 20)
                instalar(juego, cat[pid], f)
            finally:
                if os.path.exists(f):
                    os.remove(f)
            print("@instalado", pid, flush=True)
        print("@progreso %d/%d" % (len(ids), len(ids)), flush=True)


def quitar(juego, ids):
    for pid in ids:
        estado = leer_estado(juego)
        recuperar(juego, pid)
        publicar(juego, pid, estado)
        print("@quitado", pid, flush=True)


def compactar(juego):
    """_roster se monta en el equipo del jugador: se comprime despues, en segundo plano y sin estorbar."""
    r = os.path.join(juego, "mods", "_roster")
    if os.name == "nt":
        k = ctypes.WinDLL("kernel32")
        k.GetCurrentProcess.restype = ctypes.c_void_p
        k.SetPriorityClass.argtypes = [ctypes.c_void_p, ctypes.c_uint32]
        k.SetPriorityClass(k.GetCurrentProcess(), 0x40)      # IDLE_PRIORITY_CLASS
    marca = os.path.join(juego, "mods", "_roster_comprimido.txt")
    try:
        sello = sha256(os.path.join(r, "build.hash"))
    except OSError:
        return
    if os.path.isfile(marca) and open(marca).read() == sello:
        return
    comprimir(list(archivos(r)), hilos=2)
    with open(marca, "w") as f:
        f.write(sello)


# ---- crear (lo usa tools/novas_mods.py) ----
def crear(carpeta, pid, salida):
    """.tar.xz solido y repetible. Junto a cada archivo van los que se le parecen: es lo que mas comprime."""
    import lzma
    lista = []
    for p in archivos(carpeta):
        rel = os.path.relpath(p, carpeta).replace("\\", "/")
        n = re.search(r"forma(\d+)", rel)
        lista.append(((os.path.splitext(rel)[1].lower(), int(n[1]) if n else 0, rel), p, rel))
    lista.sort()
    filtros = [{"id": lzma.FILTER_LZMA2, "preset": 6, "dict_size": 64 << 20, "lc": 0, "lp": 2, "pb": 2}]
    total = 0
    with lzma.open(salida + ".tmp", "wb", filters=filtros) as x, \
            tarfile.open(fileobj=x, mode="w|", format=tarfile.GNU_FORMAT, encoding="utf-8") as t:
        for _k, p, rel in lista:
            s = os.stat(p)
            i = tarfile.TarInfo(pid + "/" + rel)
            i.size, i.mtime = s.st_size, int(s.st_mtime)
            with open(p, "rb") as f:
                t.addfile(i, f)
            total += s.st_size
    os.replace(salida + ".tmp", salida)
    return {"size": os.path.getsize(salida), "sha256": sha256(salida), "instalado": total, "archivos": len(lista)}


def prueba():
    import io
    import tempfile
    with tempfile.TemporaryDirectory() as d:
        o, j = os.path.join(d, "o", "ab"), os.path.join(d, "j")
        os.makedirs(os.path.join(o, "sub"))
        os.makedirs(os.path.join(j, "mods"))
        for n, b in (("personaje.toml", b"id=1"), ("sub/anm_forma2.bin", b"abcd" * 50000)):
            open(os.path.join(o, n), "wb").write(b)
        f = os.path.join(d, "ab.tar.xz")
        p = {"id": "ab", "nombre": "AB", **crear(o, "ab", f)}
        destino, resp = os.path.join(j, "mods", "ab"), os.path.join(j, "mods_respaldo")

        def leido():
            return {os.path.relpath(x, destino).replace("\\", "/"): open(x, "rb").read() for x in archivos(destino)}

        def falla(codigo, fn, *a):
            try:
                fn(*a)
            except Error as e:
                assert e.args[0] == codigo, e.args
            else:
                raise AssertionError("no fallo: " + codigo)
            assert not os.path.exists(os.path.join(j, "mods", ".install_ab"))

        instalar(j, p, f)
        bueno = leido()
        assert bueno == {"personaje.toml": b"id=1", "sub/anm_forma2.bin": b"abcd" * 50000}
        instalar(j, p, f)                            # encima de lo suyo sin tocar: ni copia ni duda
        assert leido() == bueno and not os.path.exists(resp)
        open(os.path.join(destino, "mio.txt"), "w").write("x")
        open(os.path.join(destino, ".disabled"), "w").close()
        instalar(j, p, f)                            # con algo del jugador: se guarda y sigue apagado
        assert len(os.listdir(resp)) == 1 and os.path.exists(os.path.join(destino, ".disabled"))
        roto = bytearray(open(f, "rb").read())
        roto[len(roto) // 2] ^= 1
        g = os.path.join(d, "roto")
        open(g, "wb").write(roto)
        falla("danado", instalar, j, p, g)
        open(g, "wb").write(roto[:100])
        falla("danado", instalar, j, p, g)
        falla("espacio", instalar, j, {**p, "instalado": 1 << 60}, f)
        quitar(j, ["ab"])
        assert not os.path.exists(destino) and len(os.listdir(resp)) == 1 and leer_estado(j) == {}
        # «conversion»: cada archivo a su sitio; al quitarlo, lo cambiado por el jugador se queda
        o2 = os.path.join(d, "o", "conversion")
        for n in ("awo_tools/b1port.py", "mod center hd/xv2/a.py"):
            os.makedirs(os.path.dirname(os.path.join(o2, n)), exist_ok=True)
            open(os.path.join(o2, n), "wb").write(n.encode())
        g = os.path.join(d, "conversion.tar.xz")
        q = {"id": "conversion", "nombre": "C", **crear(o2, "conversion", g)}
        os.makedirs(os.path.join(j, "awo_tools"))
        uno, dos = os.path.join(j, "awo_tools", "b1port.py"), os.path.join(j, "mod center hd", "xv2", "a.py")
        open(uno, "wb").write(b"viejo")
        for _ in range(2):
            instalar(j, q, g)
            assert open(uno, "rb").read() == b"awo_tools/b1port.py" and os.path.isfile(dos)
        assert sum(x.startswith("conversion_") for x in os.listdir(resp)) == 1
        open(dos, "wb").write(b"mio")
        quitar(j, ["conversion"])
        assert not os.path.exists(uno) and open(dos, "rb").read() == b"mio" and not os.path.exists(os.path.join(j, "res", "conversion"))
        g = os.path.join(d, "roto")
        # paquetes con mala idea y la huella buena: nada sale de mods/ab
        for nombre, tipo in (("ab/../../fuera", tarfile.REGTYPE), ("/ab/x", tarfile.REGTYPE), ("C:/x", tarfile.REGTYPE),
                             ("ab/a:b", tarfile.REGTYPE), ("ab\\..\\x", tarfile.REGTYPE), ("cd/x", tarfile.REGTYPE),
                             ("ab/NUL.txt", tarfile.REGTYPE), ("ab/x.", tarfile.REGTYPE), ("ab/l", tarfile.SYMTYPE),
                             ("ab/l", tarfile.LNKTYPE), ("ab", tarfile.REGTYPE)):
            with tarfile.open(g, "w:xz") as t:
                i = tarfile.TarInfo(nombre)
                i.type, i.linkname, i.size = tipo, "../../fuera", 1 if tipo == tarfile.REGTYPE else 0
                t.addfile(i, io.BytesIO(b"x"))
            falla("ruta", instalar, j, {**p, "size": os.path.getsize(g), "sha256": sha256(g)}, g)
        assert not os.path.exists(os.path.join(j, "fuera")) and not os.path.exists(destino)
        # corte entre los dos cambios de nombre: vuelve lo anterior
        os.makedirs(os.path.join(j, "mods", ".anterior_ab"))
        recuperar(j, "ab")
        assert os.path.isdir(destino)
        z = os.path.join(d, "todo.zip")
        with zipfile.ZipFile(z, "w") as a:
            a.write(f, "ab.tar.xz")
            a.writestr("paquetes.toml", "[[paquete]]\n" + "".join("%s = %s\n" % (k, json.dumps(v)) for k, v in p.items()))
        unico(j, z, [])
        assert leido() == bueno
    print("paquetes OK")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("orden", choices=("instalar", "unico", "quitar", "compactar", "prueba"))
    ap.add_argument("--juego")
    ap.add_argument("--catalogo")
    ap.add_argument("--archivo")
    ap.add_argument("--id", action="append", default=[])
    a = ap.parse_args()
    try:
        if any(not ID_OK.fullmatch(i) for i in a.id):
            raise Error("ruta", "id")
        if a.orden == "prueba":
            prueba()
        elif a.orden == "instalar":
            with open(a.catalogo, encoding="utf-8") as f:
                instalar(a.juego, leer_catalogo(f.read())[a.id[0]], a.archivo)
        elif a.orden == "unico":
            unico(a.juego, a.archivo, a.id)
        elif a.orden == "quitar":
            quitar(a.juego, a.id)
        else:
            compactar(a.juego)
    except Error as e:
        print("@error", *e.args, flush=True)
        return 3
    except OSError as e:
        print("@error", "espacio" if e.errno == 28 else "disco", e, flush=True)
        return 3
    except (tarfile.TarError, zipfile.BadZipFile, EOFError, KeyError, ValueError) as e:
        print("@error danado", type(e).__name__, e, flush=True)
        return 3
    return 0


if __name__ == "__main__":
    sys.exit(main())
