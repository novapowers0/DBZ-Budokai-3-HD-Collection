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
import hashlib
import json
import os
import re
import shutil
import sys
import tarfile
import time
import tomllib
import zipfile
from concurrent.futures import ThreadPoolExecutor

ESTADO = "paquetes_instalados.json"                 # en mods/: {id: {sha256, huella}}
ID_OK = re.compile(r"[A-Za-z0-9][A-Za-z0-9_-]{0,63}")
RESERVADOS = re.compile(r"(?i)(con|prn|aux|nul|com\d|lpt\d)(\..*)?")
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


def archivos(carpeta):
    for d, ds, fs in os.walk(carpeta):
        for x in ds:
            if os.path.isjunction(os.path.join(d, x)) or os.path.islink(os.path.join(d, x)):
                raise Error("enlace", os.path.join(d, x))
        for f in fs:
            yield os.path.join(d, f)


def huella(carpeta):
    """Resumen de nombres, tamanos y fechas: dice si el jugador ha tocado algo desde que se instalo."""
    r = []
    for p in archivos(carpeta):
        rel = os.path.relpath(p, carpeta).replace("\\", "/")
        if rel != ".disabled":
            s = os.stat(p)
            r.append("%s|%d|%d" % (rel, s.st_size, int(s.st_mtime)))
    return hashlib.sha256("\n".join(sorted(r)).encode()).hexdigest()


def leer_estado(juego):
    try:
        with open(os.path.join(juego, "mods", ESTADO), encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}


def guardar_estado(juego, e):
    p = os.path.join(juego, "mods", ESTADO)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p + ".tmp", "w", encoding="utf-8") as f:
        json.dump(e, f, indent=0, sort_keys=True)
    os.replace(p + ".tmp", p)


def leer_catalogo(datos):
    cat = {}
    for p in tomllib.loads(datos).get("paquete", []):
        if not ID_OK.fullmatch(p["id"]) or len(p["sha256"]) != 64:
            raise Error("catalogo", p["id"])
        cat[p["id"]] = p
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


def recuperar(juego, pid):
    """Un corte de luz entre los dos cambios de nombre: la version anterior vuelve a su sitio."""
    base = raiz_de(juego, pid)
    viejo, nuevo = os.path.join(base, ".anterior_" + pid), os.path.join(base, ".install_" + pid)
    if os.path.isdir(viejo):
        if any(os.path.isdir(os.path.join(base, pid + s)) for s in ("", ".disabled")):
            apartar(juego, viejo, pid)
        else:
            renombrar(viejo, os.path.join(base, pid))
    if os.path.isdir(nuevo) and not os.path.isjunction(nuevo):
        shutil.rmtree(nuevo)                         # solo restos de una instalacion cortada: se vuelve a sacar


def apartar(juego, ruta, nombre):
    d = os.path.join(juego, "mods_respaldo")
    os.makedirs(d, exist_ok=True)
    dest = os.path.join(d, "%s_%s" % (nombre, time.strftime("%Y%m%d_%H%M%S")))
    n = 1
    while os.path.exists(dest + ("_%d" % n if n > 1 else "")):
        n += 1
    renombrar(ruta, dest + ("_%d" % n if n > 1 else ""))


def retirar(juego, ruta, pid, estado):
    """Lo que salio de un paquete y sigue igual se puede volver a bajar: se borra. Lo cambiado se guarda."""
    if os.path.isjunction(ruta) or os.path.islink(ruta):
        raise Error("enlace", ruta)
    if estado.get(pid, {}).get("huella") == huella(ruta):
        fuera = ruta if os.path.basename(ruta).startswith(".") else os.path.join(os.path.dirname(ruta), ".install_" + pid)
        if fuera != ruta:
            renombrar(ruta, fuera)                   # si algo lo tiene abierto falla aqui, entero
        shutil.rmtree(fuera)
    else:
        apartar(juego, ruta, pid)


def recoger(juego):
    """Retira de awo_tools/, mod center hd/ y mods_nativos/ las copias de res/conversion que sigan iguales."""
    base = os.path.join(juego, "res", "conversion")
    for p in archivos(base) if os.path.isdir(base) else ():
        rel = os.path.relpath(p, base)
        # La plantilla de «Desbloquear todo» pertenece también al juego base.
        # Quitar o actualizar conversión no debe retirar sus dos archivos.
        if rel.replace("\\", "/").casefold() in ("mods_nativos/partida_100/data.bin",
                                                "mods_nativos/partida_100/dbz3.header"):
            continue
        d = os.path.join(juego, rel)
        if os.path.isfile(d) and os.path.getsize(d) == os.path.getsize(p) and sha256(d) == sha256(p):
            os.remove(d)


def repartir(juego):
    """Copia res/conversion a su sitio. Lo distinto que hubiera (otra version, cambios del jugador) va a mods_respaldo/."""
    base = os.path.join(juego, "res", "conversion")
    resp = os.path.join(juego, "mods_respaldo", "conversion_" + time.strftime("%Y%m%d_%H%M%S"))
    for p in archivos(base):
        rel = os.path.relpath(p, base)
        if rel == ".disabled":
            continue
        if rel.replace("\\", "/").split("/")[0] not in ("awo_tools", "mod center hd", "mods_nativos"):
            raise Error("ruta", rel)
        d = os.path.join(juego, rel)
        if os.path.isfile(d):
            if sha256(d) == sha256(p):
                continue
            os.makedirs(os.path.dirname(os.path.join(resp, rel)), exist_ok=True)
            renombrar(d, os.path.join(resp, rel))
        os.makedirs(os.path.dirname(d), exist_ok=True)
        shutil.copy2(p, d)


def instalar(juego, p, archivo):
    pid = p["id"]
    base = raiz_de(juego, pid)
    os.makedirs(base, exist_ok=True)
    recuperar(juego, pid)
    if os.path.getsize(archivo) != p["size"] or sha256(archivo) != p["sha256"]:
        raise Error("danado", pid)
    if shutil.disk_usage(base).free < p["instalado"] + MARGEN:
        raise Error("espacio", str((p["instalado"] + MARGEN) >> 20))
    nuevo = os.path.join(base, ".install_" + pid)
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
        estado = leer_estado(juego)
        nueva = huella(nuevo)
        antes = [os.path.join(base, pid + s) for s in ("", ".disabled") if os.path.isdir(os.path.join(base, pid + s))]
        apagado = any(a.endswith(".disabled") or os.path.exists(os.path.join(a, ".disabled")) for a in antes)
        viejo = os.path.join(base, ".anterior_" + pid)
        if pid == "conversion":
            recoger(juego)
        if antes:
            if os.path.isjunction(antes[0]) or os.path.islink(antes[0]):
                raise Error("enlace", antes[0])
            renombrar(antes[0], viejo)
        try:
            if apagado:
                open(os.path.join(nuevo, ".disabled"), "w").close()
            renombrar(nuevo, os.path.join(base, pid))
        except BaseException:
            if antes:
                renombrar(viejo, antes[0])
            raise
        if antes:
            retirar(juego, viejo, pid, estado)
        if pid == "conversion":
            repartir(juego)
        estado[pid] = {"sha256": p["sha256"], "huella": nueva}
        guardar_estado(juego, estado)
    except BaseException:
        if os.path.isdir(nuevo):
            shutil.rmtree(nuevo, ignore_errors=True)
        raise


def unico(juego, ruta_zip, ids):
    with zipfile.ZipFile(ruta_zip) as z:
        cat = leer_catalogo(z.read("paquetes.toml").decode("utf-8"))
        ids = ids or list(cat)
        tmp = os.path.join(juego, "novas_tmp")
        os.makedirs(tmp, exist_ok=True)
        for i, pid in enumerate(ids):
            print("@progreso %d/%d %s" % (i, len(ids), cat[pid]["nombre"]), flush=True)
            f = os.path.join(tmp, pid + ".unico")
            try:
                with z.open(pid + ".tar.xz") as a, open(f, "wb") as b:
                    shutil.copyfileobj(a, b, 1 << 20)
                instalar(juego, cat[pid], f)
            finally:
                if os.path.exists(f):
                    os.remove(f)
            print("@instalado", pid, flush=True)
        print("@progreso %d/%d" % (len(ids), len(ids)), flush=True)


def quitar(juego, ids):
    for pid in ids:
        base = raiz_de(juego, pid)
        recuperar(juego, pid)
        estado = leer_estado(juego)
        if pid == "conversion":
            recoger(juego)
        for s in ("", ".disabled"):
            if os.path.isdir(os.path.join(base, pid + s)):
                retirar(juego, os.path.join(base, pid + s), pid, estado)
        estado.pop(pid, None)
        guardar_estado(juego, estado)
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
