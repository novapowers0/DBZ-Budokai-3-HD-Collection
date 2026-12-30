# SPDX-License-Identifier: MIT
"""Biblioteca local de personajes. Solo se consulta si el lanzador indica un índice.

El índice pertenece a un perfil concreto. Una carpeta nueva, una baja o un cambio
de contenido requieren volver a revisarlo antes de montar el reparto.
"""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import tomllib

ENV = "DBZ3_CATALOGO_PERSONAJES"


def _comprobar(p):
    datos = p.lstat()
    if stat.S_ISLNK(datos.st_mode) or getattr(datos, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
        raise ValueError(f"La biblioteca no admite enlaces ni uniones en {p}")
    if not stat.S_ISDIR(datos.st_mode) and not stat.S_ISREG(datos.st_mode):
        raise ValueError(f"Se esperaba una carpeta o archivo local en {p}")
    return datos


def _local(valor):
    if not isinstance(valor, (str, Path)):
        raise ValueError("Se necesita una ruta local absoluta")
    p = Path(valor)
    if not p.is_absolute() or ".." in p.parts or str(p).startswith(("\\\\", "//")):
        raise ValueError(f"Ruta de biblioteca no permitida {valor}")
    for parte in (*reversed(p.parents), p):
        _comprobar(parte)
    return p


def _validar_textos(obj):
    if isinstance(obj, dict):
        for v in obj.values():
            _validar_textos(v)
    elif isinstance(obj, list):
        for v in obj:
            _validar_textos(v)
    elif isinstance(obj, str):
        ruta = obj.replace("\\", "/")
        if ruta.startswith("/") or re.match("^[a-zA-Z]:", ruta) or ".." in ruta.split("/"):
            raise ValueError(f"Referencia fuera de la carpeta de origen {obj}")


def _inspeccionar(carpeta):
    importador = carpeta / "personaje.toml"
    if not importador.is_file() or (carpeta / ".disabled").exists():
        raise ValueError(f"Falta personaje.toml o está desactivado en {carpeta}")
    huella = hashlib.sha256()
    pendientes = [carpeta]
    while pendientes:
        directorio = pendientes.pop()
        for p in sorted(directorio.iterdir()):
            st = _comprobar(p)
            if stat.S_ISDIR(st.st_mode):
                pendientes.append(p)
                continue
            with p.open("rb") as f:
                contenido = hashlib.file_digest(f, "sha256").digest()
            huella.update(p.relative_to(carpeta).as_posix().encode("utf-8") + b"\0" + contenido)
    doc = tomllib.loads(importador.read_text(encoding="utf-8-sig"))
    _validar_textos(doc)
    cfg = doc.get("personaje")
    if not isinstance(cfg, dict) or not cfg.get("nombre"):
        raise ValueError(f"Ficha sin nombre en {importador}")
    cfg["_capsulas"] = doc.get("capsula", [])
    return cfg, huella.hexdigest()


def _fuente(ruta):
    p = _local(ruta)
    if not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9_ .-]*", p.name) or p.name.lower().endswith(".disabled"):
        raise ValueError(f"Nombre de paquete no admitido {p.name}")
    return p


def indice(mods, carpetas):
    """Crea en memoria un índice revisable, sin modificar las fuentes ni el perfil."""
    return {"version": 1, "destino": str(Path(mods).absolute()),
            "fuentes": [{"ruta": str(p), "sha256": _inspeccionar(p)[1]}
                        for p in map(_fuente, carpetas)]}


def ficha(cfg, firma):
    """Identidad mínima que el juego coteja con el reparto y con el marcador .disabled."""
    claves = ("nombre", "origen_fuente", "origen_clave", "donante", "formas")
    campos = [f"{k} = {json.dumps(cfg[k], ensure_ascii=False)}" for k in claves if k in cfg]
    return ("[personaje]\n" + "\n".join(campos) +
            f'\n\n[biblioteca]\nsha256 = "{firma}"\n').encode("utf-8")


def consultar(mods, archivo):
    """Devuelve entradas de lectura y una huella para invalidar la caché del perfil."""
    base = _local(Path(mods).absolute())
    datos = _local(archivo).read_bytes()
    doc = json.loads(datos.decode("utf-8-sig"))
    if not isinstance(doc, dict) or doc.get("version") != 1 or Path(doc.get("destino", "")) != base:
        raise ValueError("La biblioteca corresponde a otro perfil o versión")
    lista = doc.get("fuentes")
    if not isinstance(lista, list) or not lista:
        raise ValueError("La biblioteca local está vacía")
    nombres = set()
    salida = []
    fuentes = []
    for entrada in lista:
        if not isinstance(entrada, dict):
            raise ValueError("Se esperaba una entrada de personaje")
        d = _fuente(entrada.get("ruta"))
        if d.is_relative_to(base) or base.is_relative_to(d) or d.name.casefold() in nombres:
            raise ValueError(f"Carpeta o identificador duplicado {d.name}")
        nombres.add(d.name.casefold())
        fuentes.append((d, entrada))
    # Todo el contenido se vuelve a leer en cada montaje: en varios hilos, casi todo es esperar al disco.
    with ThreadPoolExecutor(8) as hilos:
        vistas = list(hilos.map(_inspeccionar, [d for d, _ in fuentes]))
    for (d, entrada), (cfg, firma) in zip(fuentes, vistas):
        if firma != entrada.get("sha256"):
            raise ValueError(f"El mod {d.name} cambió desde su revisión")
        destino = base / d.name
        if destino.exists():
            _comprobar(destino)
            archivos = {p.name for p in destino.iterdir()}
            if not archivos <= {"personaje.toml", ".disabled"} or "personaje.toml" not in archivos:
                raise ValueError(f"Ya existe un paquete local llamado {d.name}")
            meta = _local(destino / "personaje.toml")
            if meta.read_bytes() != ficha(cfg, firma):
                raise ValueError(f"La ficha local de {d.name} no coincide con la biblioteca")
            if ".disabled" in archivos:
                continue
        elif any(p.name.casefold() == d.name.casefold() for p in base.iterdir()):
            raise ValueError(f"Carpeta o identificador duplicado {d.name}")
        salida.append((d.name, str(d), cfg))
    return salida, hashlib.sha256(datos).hexdigest()
