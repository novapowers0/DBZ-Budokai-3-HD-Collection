"""Ficha rápida de un personaje. Lee la fuente y, si existe, su montaje en _roster."""
from __future__ import annotations

import argparse
import json
import re
import struct
import sys
import tomllib
from dataclasses import asdict, dataclass, field
from pathlib import Path

if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from kit.bancos_personaje import Banco, inspeccionar
from kit.choques import activos
from kit.encuadre_heroes import encuadre_corregido


@dataclass
class Informe:
    nombre: str
    datos: list[str] = field(default_factory=list)
    formas: list[tuple] = field(default_factory=list)
    errores: list[str] = field(default_factory=list)
    avisos: list[str] = field(default_factory=list)
    ajuste_camara: bool = False

    def resumen(self):
        errores = "1 error" if len(self.errores) == 1 else f"{len(self.errores)} errores"
        avisos = "1 aviso" if len(self.avisos) == 1 else f"{len(self.avisos)} avisos"
        return f"{errores} · {avisos}"

    def texto(self):
        lineas = [self.nombre, self.resumen()]
        lineas.extend("ERROR · " + x for x in self.errores)
        lineas.extend("AVISO · " + x for x in self.avisos)
        lineas.extend(" · ".join(map(str, fila)) for fila in self.formas)
        return "\n".join(lineas + self.datos)


def _leer(ruta):
    return tomllib.loads(ruta.read_text(encoding="utf-8-sig"))


def _activo(ruta):
    return (ruta.is_dir() and not ruta.name.startswith(".") and not ruta.name.endswith(".disabled")
            and not (ruta / ".disabled").exists())


def _lista(d, k):
    v = d.get(k, [])
    if not isinstance(v, list):
        raise ValueError(f"{k} debe ser una lista entre corchetes")
    return v


def _numero(v, minimo, maximo):
    return type(v) is int and minimo <= v <= maximo


def _formas(p, r):
    per = p.get("modelos_por_traje", 1)
    if not _numero(per, 1, 8):
        raise ValueError("modelos_por_traje debe estar entre 1 y 8")
    modelos = _lista(p, "modelos")
    if not modelos or len(modelos) % per:
        r.errores.append(f"Hay {len(modelos)} modelos para trajes de {per}. Completa cada traje en orden.")
    donante = p.get("donante", 21)
    db = json.loads(Path(__file__).resolve().parents[1].joinpath("roster_db.json").read_text(encoding="utf-8"))
    ids = {x["id"]: x for x in db["ids"] if x.get("models")}
    if type(donante) is not int or donante not in ids:
        raise ValueError("elige un donante con modelos en el catálogo del Kit")
    dn = ids[donante]
    limite = 8 if p.get("absorciones_nativas") and donante == 35 and per == 8 else dn.get("forms") or 1
    reparto = _lista(p, "modelo_forma")
    de, fd = _lista(p, "formas_de"), _lista(p, "formas_donante")
    if de:
        if len(de) % 2 or len(de) > 16 or any(type(x) is not int or x < 0 for x in de):
            raise ValueError("formas_de requiere hasta 8 parejas de ID y forma")
        n = len(de) // 2
        reparto = list(range(n))
    elif fd:
        n = len(fd)
        if any(not _numero(i, 0, len(dn.get("form_caps") or [0]) - 1) for i in fd):
            r.errores.append(f"formas_donante incluye una forma inexistente del donante {donante}. Cuenta desde 0.")
    else:
        n = p.get("formas", 1 if per == 1 and len(reparto) < 2 else limite)
        if _numero(n, 1, 8) and n > limite:
            r.avisos.append(f"Pides {n} formas y el donante {donante} permite {limite}. Ajusta formas o el donante.")
            n = limite
    if not _numero(n, 1, 8):
        raise ValueError("se admiten de 1 a 8 formas, incluida la base")
    if len(reparto) > n:
        r.avisos.append(f"Sobran valores en modelo_forma. El montaje usa los primeros {n}.")
    if any(not _numero(v, 0, per-1) for v in reparto):
        raise ValueError(f"modelo_forma solo admite índices de 0 a {per-1} dentro del traje")
    if not reparto and per == n:
        reparto = list(range(n))
    base = dn.get("form_models") or []
    indices = [reparto[i] if i < len(reparto) else min(base[i][1], per-1) if i < len(base) else None
               for i in range(n)]
    formas = "1 forma" if n == 1 else f"{n} formas"
    por_traje = "1 modelo" if per == 1 else f"{per} modelos"
    r.datos.append(f"Fuente · donante {donante} · {formas} · {por_traje} por traje")
    return indices


def _nativa(p):
    # El montador completa los modelos de estas fichas sin archivos del mod.
    opciones = {64: (6, (3, 4, 5)), 68: (0, (3,)), 72: (0, (2, 3)), 76: (16, (2,))}
    cid = p["ficha_nativa"]
    if type(cid) is not int or cid not in opciones:
        raise ValueError("ficha_nativa debe ser 64, 68, 72 o 76")
    donante, formas = opciones[cid]
    if p.get("forma_inicial", formas[0]) not in formas:
        raise ValueError(f"elige una forma_inicial de {formas} para la ficha {cid}")
    p.setdefault("nombre", f"Ficha {cid}")
    p.setdefault("donante", donante)
    p.update(modelos=["del juego"], formas=1, modelos_por_traje=1)


def _archivo(carpeta, rel, r):
    if not isinstance(rel, str) or not rel or Path(rel).anchor or ".." in Path(rel).parts:
        r.errores.append(f"Ruta incorrecta {rel!r}. Usa un archivo dentro del mod.")
        return None
    ruta = carpeta / rel
    try:
        if not ruta.resolve().is_relative_to(carpeta.resolve()):
            raise ValueError("el enlace sale del mod")
        if not ruta.is_file() or not ruta.stat().st_size:
            raise ValueError("falta o está vacío")
        return ruta
    except (OSError, ValueError, RuntimeError) as exc:
        r.errores.append(f"{rel} · {exc}. Repón el archivo o corrige la ruta.")
        return None


def _arte(carpeta, p, r):
    ui = carpeta / "ui"
    terminados = (ui / "icono.png").exists() or (ui / "retrato_p1.png").exists()
    for tipo, arte, ficheros in (("icono", "cara.png", ["icono.png"]),
                                  ("retrato", "retrato.png", ["retrato_p1.png", "retrato_p2.png"])):
        modo = p.get(tipo + "_fuente")
        if modo not in ("modelo", "imagen", "terminado"):
            modo = "modelo"
            if terminados:
                if (ui / ficheros[0]).exists():
                    modo = "terminado"
                elif (ui / arte).exists():
                    modo = "imagen"
        r.datos.append(f"{tipo.capitalize()} · {modo}")
        if modo == "imagen":
            ficheros = [arte if (ui / arte).exists() else "cara.png"]
        if modo == "modelo":
            continue
        for nombre in ficheros:
            ruta = _archivo(carpeta, "ui/" + nombre, r)
            if ruta:
                with ruta.open("rb") as f:
                    cab = f.read(24)
                if len(cab) < 24 or not cab.startswith(b"\x89PNG\r\n\x1a\n") or cab[12:16] != b"IHDR":
                    r.errores.append(f"ui/{nombre} · exporta de nuevo como PNG.")
                    continue
                ancho, alto = struct.unpack_from(">2I", cab, 16)
                r.datos.append(f"ui/{nombre} · {ancho} × {alto}")
                if nombre == "icono.png" and (max(ancho, alto) > 512 or ruta.stat().st_size > 4194304):
                    r.avisos.append("Reduce ui/icono.png a 512 × 512 como máximo y hasta 4 MiB para la rueda.")
                if nombre.startswith("retrato_p") and (ancho, alto) != (512, 512):
                    r.avisos.append(f"Prepara ui/{nombre} a 512 × 512 para el retrato terminado.")


def _banco(ruta, tipo, r, etiqueta):
    try:
        b = inspeccionar(ruta, tipo)
    except (ValueError, struct.error, IndexError, OSError, RuntimeError) as exc:
        causa = "tabla incompleta" if isinstance(exc, (struct.error, IndexError)) else str(exc)
        r.errores.append(f"{etiqueta} · {causa}. Revisa la exportación de {tipo}.")
        return Banco("ilegible")
    r.datos.append(f"{etiqueta} · {b.resumen} · {b.huella[:12]}")
    if b.aviso:
        r.avisos.append(f"{etiqueta} · {b.aviso}")
    return b


def _fuente(carpeta, p, r):
    bancos = {}
    for tipo in ("modelos", "moveset", "camara", "bocas", "tecnicas", "definitiva_animaciones"):
        rutas = _lista(p, tipo) if tipo in ("modelos", "moveset", "bocas") else ([p[tipo]] if tipo in p else [])
        for i, rel in enumerate(rutas):
            if tipo == "modelos" and "ficha_nativa" in p:
                bancos[tipo, i] = Banco(str(rel))
                continue
            ruta = _archivo(carpeta, rel, r)
            if ruta and tipo in ("modelos", "moveset", "camara"):
                bancos[tipo, i] = _banco(ruta, tipo, r, rel)
    if not p.get("camara"):
        r.datos.append("Cámara · heredada del donante")
    _arte(carpeta, p, r)
    return bancos


def _escenas(carpeta, p, r):
    d = carpeta / "moveset"
    if not (d / "heroes.sdb").exists() and not (d / "xml_camara.bin").exists():
        return
    ghf = p.get("origen_clave") == "GHF" or p.get("voces") == p.get("gritos") == "sb2:GHF"
    piezas = ["heroes.sdb", "xml_camara.bin"]
    for i in range(1, len(p.get("moveset", [])) + 1):
        piezas.append(f"xml_forma{i}.bin")
        if ghf:
            suf = "" if i == 1 else f"_forma{i}"
            piezas.extend([f"heroes{suf}.sdb", f"xml_focos{suf}.bin"])
    if ghf:
        piezas.append("xml_capsulas.toml")
    faltan = [f for f in dict.fromkeys(piezas) if not (d / f).is_file() or not (d / f).stat().st_size]
    if faltan:
        r.avisos.append("Escena alternativa incompleta. Revisa en moveset/ " + ", ".join(faltan)
                        + ". Comprueba juntos los bancos y la cámara antes de usar las escenas.")
        return
    corregido = encuadre_corregido(carpeta)
    if corregido is False:
        r.ajuste_camara = True
        r.avisos.append("La cámara corta las manos entre los cuadros 455 y 539 de la definitiva. "
                        "Puedes guardar una copia con el encuadre probado en combate.")
    elif corregido:
        r.datos.append("La cámara de la definitiva ya tiene el encuadre probado en combate.")


def _montaje(mods, nombre, r):
    destino = mods / "_roster"
    ruta = destino / "roster.toml"
    if not ruta.is_file():
        r.avisos.append("Sin _roster/roster.toml. Solo se puede revisar la fuente.")
        return None
    if not _activo(destino):
        r.avisos.append("_roster está desactivado. Los datos del montaje son solo una referencia.")
    texto = ruta.read_text(encoding="utf-8-sig")
    filas = _lista(tomllib.loads(texto), "personaje")
    # El montador escribe el nombre de carpeta en un comentario de cada tabla.
    bloques = re.split(r"(?m)^[ \t]*\[\[personaje\]\][ \t]*\r?$", texto)[1:]
    if len(bloques) != len(filas):
        raise ValueError("no se pudo asociar cada ficha del montaje a su carpeta")
    candidatos = [fila for fila, bloque in zip(filas, bloques)
                  if "traje_formas" not in fila and
                  re.match(r"\s*# [^\n]* \(mod " + re.escape(nombre) + r"\)[ \t]*\r?\n", bloque)]
    if len(candidatos) != 1:
        r.avisos.append(f"Hay {len(candidatos)} fichas de «{nombre}» en _roster. Comprueba carpeta y montaje. "
                        "No se identifica por el nombre visible ni por la plaza solicitada.")
        return None
    fila = candidatos[0]
    cid = fila.get("id")
    if not _numero(cid, 0, 2147483647):
        raise ValueError("ID montado incorrecto")
    formas = "1 forma" if fila.get("formas") == 1 else f"{fila.get('formas', '?')} formas"
    r.datos.append(f"Montaje · ID {cid} · {formas} · "
                   f"escenas {fila.get('escenas_heroes', 'sin marca de Heroes')}")
    if cid >= 10000:
        r.datos.append("ID lógico de página. La plaza física se asigna al cambiar de página.")
    ids = mods / "roster_ids.toml"
    if ids.is_file():
        mapa = _leer(ids).get("ids")
        if isinstance(mapa, dict) and nombre in mapa and mapa[nombre] != cid:
            r.avisos.append(f"ID reservado {mapa[nombre]} y montado {cid}. Verifica que usas la misma copia de mods.")
    return fila


def _entradas(mods, fila, fuentes, origen_mod, r):
    config = mods.parent / "dbz3_user.toml"
    amplia = config.is_file() and _leer(config).get("dbz3_rueda_sin_topes") is True
    r.datos.append("Rueda · " + ("ampliada" if amplia else "normal (0–8191, valor por defecto si falta el ajuste)"))
    tipos = {"modelos": "modelos", "anm": "moveset", "cam": "camara"}
    carpeta = mods / "_roster" / "us" / "data_cmn.afs"
    anteriores = []
    if _activo(mods / "_roster"):
        for nombre in activos(mods):
            if nombre == "_roster":
                break
            otra = mods / nombre / "us" / "data_cmn.afs"
            if otra.is_dir():
                anteriores.append((nombre, otra))
    vistos = {}
    if ("camara", 0) in fuentes and fila.get("cam") in (None, -1, 0xFFFFFFFF):
        r.avisos.append("La fuente declara cámara propia y el montaje no. Comprueba qué versión se montó.")
    if ("moveset", 0) in fuentes and not fila.get("anm"):
        r.avisos.append("Faltan los bancos de animación propios en el montaje. Comprueba la versión.")
    for k in ("modelos", "bocas", "retrato", "anm", "hud_cara", "traje_formas", "cam", "tecnicas"):
        valores = fila.get(k, [])
        if not isinstance(valores, list):
            valores = [valores]
        if k == "modelos" and not valores:
            r.errores.append("El montaje no tiene modelos. Revisa la fuente y reconstruye en una copia.")
        for i, valor in enumerate(valores):
            if type(valor) is not int:
                r.errores.append(f"{k}[{i}] · se esperaba un FID numérico. Revisa roster.toml.")
                continue
            if valor in (-1, 0xFFFFFFFF):
                r.datos.append(f"{k}[{i}] · sin recurso")
                continue
            fid = valor & 0xFFFF if k == "retrato" else valor
            etiqueta = f"{k}[{i}] · FID {fid}"
            if not _numero(valor, 0, 0xFFFFFFFF) or fid > 65535:
                r.errores.append(f"{etiqueta} fuera de rango. Revisa la asignación del paquete.")
                continue
            if fid >= 8192 and not amplia and k != "tecnicas":
                r.avisos.append(f"{etiqueta} · pasa de 8191. Desde la 1.5.8 el juego amplía la rueda solo; las "
                                "versiones anteriores necesitan dbz3_rueda_sin_topes en dbz3_user.toml.")
            ruta = carpeta / str(fid) / "geom.bin"
            primero = next((nombre for nombre, otra in anteriores if (otra / str(fid) / "geom.bin").is_file()), None)
            if primero:
                r.avisos.append(f"{etiqueta} · el paquete activo «{primero}» tiene prioridad sobre _roster. "
                                "Revisa el choque en una copia antes de probar.")
            if not ruta.is_file():
                if fid < 3990:
                    r.datos.append(f"{etiqueta} · posible recurso del juego, sin comprobar")
                else:
                    r.errores.append(f"{etiqueta} · falta {fid}/geom.bin. Comprueba que _roster se copió entero.")
                continue
            if not ruta.stat().st_size:
                r.errores.append(f"{etiqueta} · geom.bin vacío. Recupera el paquete completo.")
                continue
            if k not in tipos:
                r.datos.append(etiqueta)
                continue
            tipo = tipos[k]
            if (tipo, fid) not in vistos:
                vistos[tipo, fid] = _banco(ruta, tipo, r, etiqueta)
            else:
                r.datos.append(etiqueta + " · compartido")
            b = vistos[tipo, fid]
            origen = fuentes.get((tipo, i))
            if origen and origen.huella and b.huella:
                if origen.huella == b.huella:
                    r.datos.append(etiqueta + " · coincide con la fuente")
                    continue
                if k in ("anm", "cam"):
                    xml = "xml_camara.bin" if k == "cam" else f"xml_forma{i+1}.bin"
                    alternativa = origen_mod / "moveset" / xml
                    if alternativa.is_file() and alternativa.resolve().is_relative_to(origen_mod.resolve()):
                        try:
                            if inspeccionar(alternativa, tipo).huella == b.huella:
                                r.datos.append(f"{etiqueta} · coincide con la alternativa {xml}")
                                continue
                        except (OSError, ValueError, RuntimeError, IndexError, struct.error):
                            r.avisos.append(f"No se pudo comparar la alternativa {xml}. Revisa la exportación.")
                r.avisos.append(f"{etiqueta} difiere de la fuente estándar. Comprueba versión, ajustes del "
                                "montaje y bancos alternativos. La conversión puede cambiar los datos.")


def _vista(p, indices, fuentes, r):
    modelos, anim = p.get("modelos", []), p.get("moveset", [])
    if len(anim) not in (0, 1, len(indices)):
        r.avisos.append("Revisa moveset. Usa un banco compartido o uno por forma, en el mismo orden.")
    for i, mi in enumerate(indices):
        ai = 0 if len(anim) == 1 else i
        modelo = fuentes.get(("modelos", mi), Banco("sin medir"))
        movimiento = fuentes.get(("moveset", ai), Banco("heredado" if not anim else "sin medir"))
        rel = modelos[mi] if mi is not None and mi < len(modelos) else "sin asignar"
        r.formas.append((i, str(rel), modelo.resumen, str(anim[ai]) if ai < len(anim) else "—", movimiento.resumen))
        if modelo.etiquetas and movimiento.etiquetas:
            faltan = sorted(set(modelo.etiquetas) - set(movimiento.etiquetas))
            if faltan:
                r.avisos.append(f"Forma {i} · {len(faltan)} etiquetas del modelo ausentes en el banco del actor "
                                f"({', '.join(faltan[:3])}). Revisa nombres y prefijos antes de cambiar huesos.")


def revisar(carpeta, mods=None):
    carpeta = Path(carpeta).absolute()
    mods = Path(mods).absolute() if mods else carpeta.parent
    nombre = carpeta.name.removesuffix(".disabled")
    r = Informe(nombre)
    fase = "personaje.toml"
    try:
        p = _leer(carpeta / fase).get("personaje")
        if not isinstance(p, dict):
            raise ValueError("falta la sección [personaje]")
        if "ficha_nativa" in p:
            _nativa(p)
        if not isinstance(p.get("nombre"), str) or not p["nombre"].strip():
            r.errores.append('Añade nombre = "..." en [personaje].')
        r.nombre = f"{p.get('nombre', '?')} · {nombre}"
        r.datos.append(f"Fuente · {carpeta} · ID solicitado {p.get('id', 'automático')}")
        if carpeta.parent.resolve() != mods.resolve():
            r.datos.append(f"Fuente externa · comparación con {mods}")
        if not _activo(carpeta):
            r.avisos.append("Fuente desactivada. No entrará al reconstruir. El montaje puede conservar otra versión.")
        try:
            indices = _formas(p, r)
        except ValueError as exc:
            r.errores.append(f"Revisa las formas · {exc}.")
            indices = []
        fuentes = _fuente(carpeta, p, r)
        _vista(p, indices, fuentes, r)
        _escenas(carpeta, p, r)
        fase = "montaje"
        fila = _montaje(mods, nombre, r)
        if fila is not None:
            if (indices and fila.get("formas") != len(indices)) or (
                    "ficha_nativa" not in p and len(_lista(fila, "modelos")) != len(p.get("modelos", []))):
                r.avisos.append("Las formas o los modelos del montaje difieren. Comprueba qué copia reconstruiste.")
            if not _numero(fila.get("formas"), 1, 8):
                r.errores.append("El montaje debe declarar de 1 a 8 formas. Comprueba roster.toml.")
            reparto = _lista(fila, "modelo_forma")
            per = fila.get("modelos_por_traje", 1)
            if not _numero(per, 1, 8) or any(not _numero(i, 0, per-1) for i in reparto):
                r.errores.append("El montaje apunta a un modelo fuera del traje. Revisa modelo_forma y reconstruye.")
            elif any(a is not None and a != b for a, b in zip(indices, reparto)):
                r.avisos.append(f"Reparto de modelos distinto. Fuente {indices}, montaje {reparto}. "
                                "Comprueba el orden de las formas.")
            _entradas(mods, fila, fuentes, carpeta, r)
    except (OSError, ValueError, RecursionError) as exc:
        r.errores.append(f"Revisa {fase} · {exc}.")
    return r


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("carpeta", type=Path)
    parser.add_argument("--mods", type=Path, help="Carpeta que contiene _roster")
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args()
    informe = revisar(args.carpeta, args.mods)
    print(json.dumps(asdict(informe), ensure_ascii=False, indent=2) if args.json else informe.texto())
    return int(bool(informe.errores))


if __name__ == "__main__":
    sys.exit(main())
