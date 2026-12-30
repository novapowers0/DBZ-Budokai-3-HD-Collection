#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""novas_mods.py - Nova's Mods: el repo privado de mods que descarga el launcher.

  python tools/novas_mods.py clave
      Pide la clave de solo lectura del repo (fine-grained, Contents: read) y escribe
      novas_mods.key para uso local privado. El lanzador espera el archivo junto al ejecutable.

  python tools/novas_mods.py comprobar [--repo DIR]
      Comprueba los ZIP y los identificadores de las partes del catálogo local.

  python tools/novas_mods.py publicar [--mods DIR] [--solo id ...]
      Empaqueta los mods de tools/novas_mods.toml (carpeta mods/ del juego), escribe la
      version en su manifest.txt, genera catalogo.toml (con `size` y `sha256` del zip entero;
      el launcher comprueba el sha256 tras bajar y no instala si no coincide) y lo sube al repo con git.

      Mods grandes (`release = "<tag>"` en el toml, p. ej. el pack de texturas HD de 2,9 GB):
      git no admite ficheros de mas de 100 MB, asi que el zip va FUERA del repo, partido en
      trozos de 1900 MiB (GitHub: < 2 GiB por asset) y subido como assets de esa release del
      mismo repo privado. El catalogo lleva `partes = [ids]` y el launcher los baja y une.
      `autor` y `enlaces = ["https://..."]` salen en la ficha con botones clicables.

      Mods que necesitan un exe nuevo (`exe_nuevo = true`): su zip va a mods/nuevos/ y el catalogo lo da como
      `archivo` en vez de `zip` o `partes_nuevas` en vez de `partes`. Para tener las dos
      versiones de un mod, dos entradas con el mismo id: la de antes con `congelado = true` (no se vuelve a
      empaquetar: se queda su zip publicado) y despues la nueva con `exe_nuevo = true` (el launcher nuevo se queda
      con la ultima entrada de cada id).
"""
import argparse
import getpass
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import tomllib
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REPO = "novapowers0/DBZ3HD-Novas-Mods"
LIST = os.path.join(ROOT, "tools", "novas_mods.toml")
KEY = os.path.join(ROOT, "novas_mods.key")
WORK = os.path.join(ROOT, "novas_mods_repo")
if not os.path.isdir(WORK):
    compartido = os.path.join(os.path.dirname(ROOT), "novas_mods_repo")
    if os.path.isdir(compartido):
        WORK = compartido
BIG = os.path.join(ROOT, "novas_mods_grandes")    # zips de las releases (fuera del repo git)
MODS = os.path.join(ROOT, "out", "build", "win-amd64-release", "mods")
PART = 1900 * 1024 * 1024                           # GitHub: < 2 GiB por asset de release
STORED = (".png", ".dds", ".zip", ".jpg", ".ogg")    # ya comprimidos: deflate solo gasta tiempo


def obfuscate(token):
    return "".join("%02x" % (ord(c) ^ 0x5A) for c in token)


def reveal(hexs):
    return "".join(chr(int(hexs[i:i + 2], 16) ^ 0x5A) for i in range(0, len(hexs) - 1, 2))


def cmd_clave(_a):
    # primero el portapapeles (copiada de donde sea), si no se pide a mano
    t = open(KEY).read().strip() if os.path.isfile(KEY) else ""     # pegada tal cual en el fichero
    if not t.startswith("github_pat_"):
        t = subprocess.run(["powershell", "-NoProfile", "-Command", "Get-Clipboard"], capture_output=True,
                           text=True).stdout.strip()
    if not t.startswith("github_pat_"):
        t = getpass.getpass("Clave de solo lectura del repo de mods (no se ve al escribir): ").strip()
    if not t.startswith("github_pat_"):
        sys.exit("Eso no parece una clave fine-grained (github_pat_...).")
    open(KEY, "w").write(obfuscate(t))
    print("Clave guardada en", KEY)


def manifest_with_version(path, version, name, author=None):
    lines = open(path, encoding="utf-8").read().splitlines() if os.path.isfile(path) else ["name=" + name]
    drop = ("version=", "author=") if author else ("version=",)
    lines = [ln for ln in lines if not ln.startswith(drop)] + ["version=" + version]
    if author:
        lines.append("author=" + author)       # credito tambien en la pestana Mods
    return "\n".join(lines) + "\n"


# Nombre de un volcado/reemplazo de un pack de texturas: <hash16>_<W>x<H>_<sufijo>
PACK_TEXTURE_NAME = re.compile(r"^[0-9A-Fa-f]{16}_\d+x\d+_")


def _looks_like_pack_dump(folder):
    """True si `folder` tiene DDS/PNG con nombre de textura del pack (no cualquier 'update')."""
    try:
        for _d, _ds, fs in os.walk(folder):
            for f in fs:
                if f.lower().endswith((".dds", ".png")) and \
                        PACK_TEXTURE_NAME.match(os.path.splitext(f)[0]):
                    return True
    except OSError:
        return False
    return False


def pack(src, mod_id, version, name, out_zip, author=None):
    """Zip con la carpeta <id>/ (InstallModFromZip la desenvuelve); el manifest lleva la version."""
    src_abs = os.path.normcase(os.path.abspath(src))
    # retratos que se rehacen en el equipo del jugador (campana.toml [retratos_reparar]): arte del juego, no va
    skip = set()
    try:
        import tomllib
        with open(os.path.join(src, "campana.toml"), "rb") as f:
            for e in tomllib.load(f).get("retratos_reparar", {}).get("entradas", []):
                skip.add("us/data_cmn.afs/%d/geom.bin" % int(e))
    except (OSError, ValueError):
        pass
    with zipfile.ZipFile(out_zip, "w", zipfile.ZIP_DEFLATED) as z:
        for d, ds, fs in os.walk(src):
            ds[:] = [x for x in ds if x not in ("respaldo", "_respaldo")]   # copias de trabajo del mod, no van
            if os.path.normcase(os.path.abspath(d)) == src_abs:
                # `update/` de un pack de texturas: originales que el juego vuelca para el
                # autor (RecordMissingPackTexture), NO reemplazos. Si viajaban en el zip, un
                # runtime <= 1.5.5.2 los indexaba: videos 1280x720 resubidos cada frame y
                # `device removed INVALID_CALL` con los fmt 19 a x1 (issue #50).
                ds[:] = [x for x in ds if not (x == "update" and
                                               _looks_like_pack_dump(os.path.join(d, x)))]
            for f in sorted(fs):
                if f.startswith(".modelo_hd."):   # cache de la vista previa (ui/_vista): se rehace sola
                    continue
                p = os.path.join(d, f)
                rel = os.path.relpath(p, src).replace("\\", "/")
                if rel in skip or rel == "manifest.txt" or rel == ".disabled" or f.endswith((".bak", ".log")):
                    continue
                kind = zipfile.ZIP_STORED if f.lower().endswith(STORED) else zipfile.ZIP_DEFLATED
                z.write(p, mod_id + "/" + rel, compress_type=kind)
        z.writestr(mod_id + "/manifest.txt", manifest_with_version(os.path.join(src, "manifest.txt"), version, name, author))


def sha256_file(path):
    """SHA-256 (hex) del zip entero: el launcher lo comprueba tras la descarga (campo opcional `sha256`)."""
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(8 << 20), b""):
            h.update(b)
    return h.hexdigest()


def toml_str(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def split(path, size=PART):
    """Trocea `path` en <path>.001, .002... (se unen en orden, byte a byte). Devuelve las rutas."""
    parts = []
    with open(path, "rb") as src:
        while True:
            b = src.read(min(size, 64 << 20))
            if not b:
                return parts
            name = "%s.%03d" % (path, len(parts) + 1)
            with open(name, "wb") as out:
                left = size
                while b:
                    out.write(b)
                    left -= len(b)
                    b = src.read(min(left, 64 << 20)) if left else b""
            parts.append(name)


def upload_release(tag, title, parts):
    """Sube los trozos como assets de la release `tag` del repo privado y devuelve sus ids en orden."""
    gh = ["gh", "release"]
    if subprocess.run(gh + ["view", tag, "-R", REPO], capture_output=True).returncode:
        subprocess.run(gh + ["create", tag, "-R", REPO, "--title", title, "--notes",
                             "Nova's Mods: zip partido, lo descarga y une el launcher."], check=True)

    def assets():
        result = subprocess.run(["gh", "api", "repos/%s/releases/tags/%s" % (REPO, tag)],
                                check=True, capture_output=True, text=True, encoding="utf-8")
        return {a["name"]: a for a in json.loads(result.stdout)["assets"]}

    previos = assets()
    pendientes = []
    for path in parts:
        previo = previos.get(os.path.basename(path))
        if previo is None:
            pendientes.append(path)
        elif previo.get("state") != "uploaded" or previo.get("size") != os.path.getsize(path) or (
            previo.get("digest") != "sha256:" + sha256_file(path)
        ):
            sys.exit("Ya existe un archivo distinto en %s: %s" % (tag, os.path.basename(path)))
    if pendientes:
        subprocess.run(gh + ["upload", tag, "-R", REPO] + pendientes, check=True)
    reales = assets() if pendientes else previos
    ids = []
    for p in parts:
        a = reales[os.path.basename(p)]
        if a["state"] != "uploaded" or a["size"] != os.path.getsize(p):
            sys.exit("Subida incompleta: " + p)
        ids.append(a["id"])
    return ids


def variante(mod):
    return mod["id"], bool(mod.get("exe_nuevo") or "archivo" in mod or "partes_nuevas" in mod)


def leer_mods(ruta):
    if not os.path.isfile(ruta):
        return []
    with open(ruta, "rb") as f:
        return tomllib.load(f).get("mod", [])


def texto_catalogo(mods):
    # La variante nueva va después de la antigua del mismo id.
    orden = dict.fromkeys(mid for mid, _ in mods)
    out = ["# Nova's Mods. Generado por tools/novas_mods.py.", ""]
    for mid in orden:
        for nueva in (False, True):
            if (mid, nueva) not in mods:
                continue
            out.append("[[mod]]")
            out.extend("%s = %s" % (k, json.dumps(v, ensure_ascii=False)) for k, v in mods[mid, nueva].items())
            out.append("")
    return "\n".join(out)


def comprobar_catalogo(repo):
    rows = leer_mods(os.path.join(repo, "catalogo.toml"))
    if not rows:
        sys.exit("Falta catalogo.toml o está vacío")
    variantes = set()
    completos = 0
    troceados = 0
    for m in rows:
        clave = variante(m)
        if clave in variantes:
            sys.exit("Variante repetida: %s (%s)" % clave)
        variantes.add(clave)
        huella = m.get("sha256", "")
        if len(huella) != 64 or any(c not in "0123456789abcdef" for c in huella) or m["size"] <= 0:
            sys.exit("Tamaño o SHA-256 incorrectos: " + m["id"])
        partes = m.get("partes_nuevas", m.get("partes", []))
        ruta = m.get("archivo", m.get("zip", ""))
        if partes:
            if ruta or len(set(partes)) != len(partes) or any(type(p) is not int or p <= 0 for p in partes):
                sys.exit("Partes incorrectas: " + m["id"])
            troceados += 1
        else:
            segmentos = ruta.split("/")
            if len(segmentos) not in (2, 3) or segmentos[0] != "mods" or (
                len(segmentos) == 3 and segmentos[1] != "nuevos"
            ) or not segmentos[-1].endswith(".zip") or any(c in ruta for c in "\\:#?") or ".." in segmentos:
                sys.exit("Ruta ZIP incorrecta: " + m["id"])
            f = os.path.join(repo, *segmentos)
            if not os.path.isfile(f) or os.path.getsize(f) != m["size"] or sha256_file(f) != huella:
                sys.exit("Falta el ZIP o difiere del catálogo: " + ruta)
            completos += 1
    print("%d ZIP con SHA-256 OK, %d variantes por partes (identificadores verificados)"
          % (completos, troceados))


def cmd_publicar(a):
    config = leer_mods(LIST)
    if a.solo:
        pedidos = set(a.solo)
        desconocidos = pedidos - {m["id"] for m in config}
        if desconocidos:
            sys.exit("Mods no declarados: " + ", ".join(sorted(desconocidos)))
        config = [m for m in config if m["id"] in pedidos]
    config = [m for m in config if not m.get("congelado")]
    if not os.path.isdir(os.path.join(WORK, ".git")):
        sys.exit("Falta el repositorio de mods: " + WORK)
    cat = os.path.join(WORK, "catalogo.toml")
    publicado = {variante(m): m for m in leer_mods(cat)}
    pendientes = []
    for m in config:
        mid, nueva = variante(m)
        anterior = publicado.get((mid, nueva))
        if anterior and tuple(map(int, m["version"].split("."))) <= tuple(map(int, anterior["version"].split("."))):
            continue
        src = os.path.join(a.mods, mid)
        if not os.path.isdir(src) and os.path.isdir(src + ".disabled"):
            src += ".disabled"
        if not os.path.isdir(src):
            sys.exit("No encuentro el mod %s en %s" % (mid, a.mods))
        pendientes.append((m, src))
    if not pendientes:
        print("sin cambios")
        return
    if not a.si and input("¿Publicar %d variantes en Nova's Mods? s/N " % len(pendientes)).strip().lower() != "s":
        print("cancelado")
        return

    archivos_git = ["catalogo.toml"]
    for m, src in pendientes:
        mid, nueva = variante(m)
        zrel = ("mods/nuevos/%s.zip" if nueva else "mods/%s.zip") % mid
        grande = "release" in m
        destino = os.path.join(BIG if grande else WORK, zrel)
        os.makedirs(os.path.dirname(destino), exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="nova_", dir=os.path.dirname(destino)) as temp:
            zpath = os.path.join(temp, os.path.basename(destino))
            pack(src, mid, m["version"], m["nombre_es"], zpath, m.get("autor"))
            fila = {k: m[k] for k in ("id", "version", "tipo")}
            fila.update(size=os.path.getsize(zpath), sha256=sha256_file(zpath))
            if grande:
                partes = split(zpath)
                tag = "%s-%s" % (m["release"], m["version"])
                fila["partes_nuevas" if nueva else "partes"] = upload_release(tag, m["nombre_es"], partes)
            else:
                fila["archivo" if nueva else "zip"] = zrel
                os.replace(zpath, destino)
                archivos_git.append(zrel)
            fila.update({k: v for k, v in m.items() if k in ("autor", "excluye")
                         or k.startswith(("nombre_", "descripcion_"))})
            if "enlaces" in m:
                fila["enlaces"] = [url for url in m["enlaces"] if url.startswith("https://")]
        publicado[(mid, nueva)] = fila

    texto = texto_catalogo(publicado)
    tomllib.loads(texto)
    with open(cat, "w", encoding="utf-8", newline="\n") as f:
        f.write(texto)
    git = ["git", "-C", WORK]
    subprocess.run(git + ["add", "--", *archivos_git], check=True)
    subprocess.run(git + ["commit", "-q", "--only", "-m", a.mensaje, "--", *archivos_git], check=True)
    subprocess.run(git + ["push", "-q", "origin", "HEAD"], check=True)
    print("subido a", REPO)


def prueba():
    import tempfile
    assert reveal(obfuscate("github_pat_X1")) == "github_pat_X1"
    assert "version=2" in manifest_with_version("/no/existe", "2", "A")
    assert "author=PV" in manifest_with_version("/no/existe", "2", "A", "PV")
    with tempfile.TemporaryDirectory() as d:     # trocear y unir devuelve el mismo fichero
        f = os.path.join(d, "x.zip")
        data = os.urandom(2500)
        open(f, "wb").write(data)
        assert sha256_file(f) == hashlib.sha256(data).hexdigest()
        parts = split(f, 1000)
        assert [os.path.getsize(p) for p in parts] == [1000, 1000, 500]
        assert b"".join(open(p, "rb").read() for p in parts) == data
        parts = split(f, 1250)                     # multiplo exacto: sin trozo vacio
        assert [os.path.getsize(p) for p in parts] == [1250, 1250]
    print("novas_mods OK")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("clave")
    p = sub.add_parser("publicar")
    p.add_argument("--mods", default=MODS)
    p.add_argument("--solo", nargs="+")
    p.add_argument("--mensaje", default="Actualiza Nova's Mods")
    p.add_argument("--si", action="store_true", help="publicar sin preguntar")
    p = sub.add_parser("comprobar")
    p.add_argument("--repo", default=WORK)
    sub.add_parser("prueba")
    a = ap.parse_args()
    {"clave": cmd_clave, "publicar": cmd_publicar, "comprobar": lambda a: comprobar_catalogo(a.repo), "prueba": lambda _a: prueba()}[a.cmd](a)


if __name__ == "__main__":
    main()
