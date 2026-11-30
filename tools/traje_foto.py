"""Convierte una ficha visual en una receta local y hojas de revisión (sin enviar la foto)."""
import argparse
import copy
import hashlib
import json
import math
import os
import re
import shutil
import subprocess
import sys
import textwrap
import tomllib
from pathlib import Path

import trajes_taller as taller

FABRICA = Path(r"E:\DBZ3HD_trabajo\fabrica\TRAJES_ALT")
TMP = Path(r"D:\tmp\gemFOTO")
B3 = taller.MC / "cac" / "piezas_b3_base.json"
TABLAS = {"capa", "forma", "colores", "prenda"}
CAMPOS = TABLAS | {"pintura_modelos", "prendas_modelos", "tono"}
ZONAS = {"torso", "pantalon", "botas", "mangas", "guantes"}
MAX_VUELTAS = 4


def leer(p):
    return json.loads(p.read_text(encoding="utf-8-sig"))


def guardar(p, dato):
    p.write_text(json.dumps(dato, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def catalogo(ruta):
    if ruta is None:
        informe = FABRICA / "INFORME_solXV2.md"
        if informe.is_file():
            m = re.search(r"^CATALOGO LISTO:\s*(.+?\.json)\b", informe.read_text(encoding="utf-8-sig"), re.M)
            if m:
                ruta = informe.parent / m[1].strip(' `"')
    return ruta.resolve() if ruta and ruta.is_file() else None


def valor(v):
    if isinstance(v, str):
        return json.dumps(v, ensure_ascii=False).replace("\x7f", r"\u007f")
    if type(v) is bool:
        return str(v).lower()
    if type(v) is int or (type(v) is float and math.isfinite(v)):
        return repr(v)
    if isinstance(v, list):
        return "[" + ", ".join(map(valor, v)) + "]"
    if isinstance(v, dict):
        return "{ " + ", ".join(f"{valor(k)} = {valor(x)}" for k, x in v.items()) + " }"
    raise ValueError(f"valor no admitido en traje.toml: {v!r}")


def receta_texto(c):
    comentario = "Solo uso local con XV2. No empaquetar ni compartir." if c.get("prenda") else "Receta: el arte se monta desde el juego propio."
    lineas = ["# " + comentario, "[traje]"]
    lineas += [f"{k} = {valor(v)}" for k, v in c.items() if k not in TABLAS]
    for k in sorted(TABLAS):
        for tabla in c.get(k, []):
            lineas += ["", f"[[traje.{k}]]", *(f"{valor(n)} = {valor(v)}" for n, v in tabla.items())]
    texto = "\n".join(lineas) + "\n"
    esperado = {k: v for k, v in c.items() if k not in TABLAS or v}
    if tomllib.loads(texto) != {"traje": esperado}:
        raise ValueError("la receta no conserva sus valores al leerla")
    return texto


def modelos(cid, traje, fid, sustituir):
    import roster_build as rb

    if cid not in rb.IDS:
        raise ValueError(f"personaje B3 desconocido: {cid}")
    row = rb.IDS[cid]
    propios = row.get("models", [])
    paso = int(row.get("models_per_costume") or 1)
    if type(traje) is not int or not 0 <= traje < len(propios) // paso:
        raise ValueError(f"traje nativo inexistente para {cid}: {traje}")
    formas = row.get("form_models") or [[cid, 0]]
    fids = []
    for donante, forma in formas:
        dr = rb.IDS.get(donante) or rb.DB.get("form_ids", {}).get(str(donante), {})
        n = int(dr.get("models_per_costume") or 1)
        indice = min(forma, n - 1)
        opciones = dr.get("models", [])[indice::n]
        if not opciones:
            raise ValueError(f"sin modelo nativo para la forma {len(fids)} de {cid}")
        fids.append(opciones[min(traje, len(opciones) - 1)])
    if fid is not None and fid != fids[0]:
        raise ValueError(f"la pieza B3 seleccionada es de juego:{fid}, pero la base da juego:{fids[0]}")
    for k, v in sustituir.items():
        if not k.isdecimal() or int(k) >= len(fids) or type(v) is not int or v not in propios:
            raise ValueError(f"sustitución de modelo nativo inválida: {k}={v}")
        fids[int(k)] = v
    if any(not 0 <= f < 0xffffffff for f in fids):
        raise ValueError("este personaje no tiene un modelo B3 nativo utilizable")
    return [f"juego:{f}" for f in fids], [i for i, (d, _) in enumerate(formas) if d == cid]


def cambios(c, nuevo):
    if not isinstance(nuevo, dict) or nuevo.keys() - (CAMPOS | {"editar", "anexar"}):
        raise ValueError(f"solo se pueden editar {', '.join(sorted(CAMPOS))}")
    c = {**c, **{k: v for k, v in nuevo.items() if k in CAMPOS}}
    for k, filas in nuevo.get("editar", {}).items():
        if k not in TABLAS or not isinstance(filas, dict):
            raise ValueError("editar necesita una tabla y sus filas por índice")
        base = c.get(k, [])[:]
        for i, campos in filas.items():
            if not i.isdecimal() or int(i) >= len(base) or not isinstance(campos, dict):
                raise ValueError(f"fila inexistente: {k}[{i}]")
            base[int(i)] = {**base[int(i)], **campos}
        c[k] = base
    for k, filas in nuevo.get("anexar", {}).items():
        if k not in TABLAS or not isinstance(filas, list):
            raise ValueError("anexar necesita las nuevas filas de una tabla")
        c[k] = c.get(k, []) + filas
    return c


def verificar(c, cat, indice):
    n = len(c["modelos"])
    if type(indice) is not int or not 0 <= indice < n:
        raise ValueError("forma.indice no corresponde a una forma del personaje")
    for campo in TABLAS:
        if not isinstance(c.get(campo, []), list) or any(not isinstance(t, dict) for t in c.get(campo, [])):
            raise ValueError(f"{campo} debe ser una lista de tablas")
    for k in ("pintura_modelos", "prendas_modelos"):
        a = c.get(k, list(range(n)))
        if not isinstance(a, list) or any(type(i) is not int or not 0 <= i < n for i in a) or len(set(a)) != len(a):
            raise ValueError(f"{k} contiene índices no válidos")
    if c.get("prenda"):
        if not cat:
            raise ValueError("falta el catálogo local XV2; usa --catalogo o una ficha B3")
        filas = {x["xv2"]: x for x in leer(cat)}
        for p in c["prenda"]:
            fila = filas.get(p.get("xv2"), {})
            miniatura = fila.get("miniatura")
            if not miniatura or not (cat.parent / miniatura).is_file():
                raise ValueError(f"sin miniatura local en el catálogo para {p.get('xv2')}")


def ficha_receta(f, info, override, solo_b3):
    if f.get("version") != 1 or type(f.get("personaje")) is not int:
        raise ValueError("la ficha requiere version=1 y personaje (ID de B3)")
    cid = f["personaje"] if override is None else override
    nombre = f.get("nombre")
    if not isinstance(nombre, str) or not nombre.strip() or any(ord(s) < 32 for s in nombre):
        raise ValueError("nombre de traje vacío o no válido")
    indice = f["forma"]["indice"]
    if not isinstance(f["forma"]["nombre"], str) or not f["prendas"]:
        raise ValueError("indica la forma observada y al menos una prenda")
    b3 = leer(B3)
    capas = []
    for p in f["prendas"]:
        if not p["tipo"] or not p["forma"] or not isinstance(p["colores"], dict) or not isinstance(p.get("logos", []), list):
            raise ValueError("cada prenda requiere tipo, forma, colores y una lista de logos")
        for zona, color in p["colores"].items():
            if not re.fullmatch(r"#[0-9a-fA-F]{6}", color):
                raise ValueError(f"{zona}: usa un color #RRGGBB")
            if zona in ZONAS and p.get("aplicar", True):
                capas.append({"zona": zona, "color": [int(color[i:i + 2], 16) for i in (1, 3, 5)]})

    if cid != f["personaje"]:
        # Un ajuste ajeno puede pintar la cara o mover huesos: solo rehacer colores por zonas.
        print("Cambio de personaje: se descartan selección, retoques y juicios del donante.", file=sys.stderr)
        plan, indice = {}, 0
    else:
        plan = f.get("b3", f.get("seleccion", {})) if solo_b3 else f.get("seleccion", {})
    pieza = plan.get("pieza_b3")
    if pieza and not any(x["fid"] == pieza["fid"] for x in b3.get(pieza["zona"], [])):
        raise ValueError(f"pieza B3 no inventariada: {pieza}")
    lista, propias = modelos(cid, plan.get("traje_nativo", 0), pieza["fid"] if pieza else None, plan.get("modelos_alternos", {}))
    c = {"personaje": cid, "nombre": nombre, "modelos": lista, "pintura_modelos": propias, "capa": capas}
    if "receta_base" in plan:
        ruta = info.parent / plan["receta_base"]
        with ruta.open("rb") as fh:
            base = tomllib.load(fh)["traje"]
        if base["personaje"] != cid or base["modelos"] != lista:
            raise ValueError(f"{ruta}: personaje o formas distintos de la selección")
        c = {"personaje": cid, "nombre": nombre, "modelos": lista,
             **{k: v for k, v in base.items() if k in CAMPOS}}
    c = cambios(c, plan.get("ajustes", {}))
    if solo_b3 and c.get("prenda"):
        raise ValueError("--solo-b3 no permite prendas XV2")
    return c, indice, plan


def hoja(foto, vista, destino, c, indice, cambios_visuales):
    from PIL import Image, ImageDraw, ImageFont, ImageOps

    with Image.open(vista) as im:
        n = im.height
        tiles = [im.crop((i, 0, i + n, n)) for i in range(0, im.width, n)]
    with Image.open(foto) as im:
        ref = ImageOps.contain(ImageOps.exif_transpose(im).convert("RGBA"), (650, n), Image.Resampling.LANCZOS)
    cab, pie, filas = 34, 50, math.ceil(len(c["modelos"]) / 4)
    ancho = max(ref.width + 3 * n, n * min(4, len(c["modelos"])))
    out = Image.new("RGB", (ancho, 42 + cab + n + filas * (cab + n) + pie), "#e8edf2")
    d = ImageDraw.Draw(out)
    try:
        font = ImageFont.truetype("arial.ttf", size=18)
    except OSError:
        font = ImageFont.load_default(size=17)
    d.text((14, 10), c["nombre"] + "  |  comparación local", fill="#162d43", font=font)
    out.paste(ref, (0, 42 + cab + (n - ref.height) // 2), ref)
    d.text((10, 45), "Referencia", fill="#162d43", font=font)
    for j, etiqueta in enumerate(("Frente", "Perfil", "Espalda")):
        x = ref.width + j * n
        out.paste(tiles[j], (x, 42 + cab))
        d.text((x + 10, 45), f"{etiqueta} · forma {indice}", fill="#162d43", font=font)
    orden = [indice] + [i for i in range(len(c["modelos"])) if i != indice]
    for j, i in enumerate(orden):
        x, y = j % 4 * n, 42 + (1 + j // 4) * (cab + n)
        out.paste(tiles[0 if j == 0 else j + 2], (x, y + cab))
        d.text((x + 10, y + 7), f"Forma {i} · {c['modelos'][i]} · {cambios_visuales[i]}", fill="#162d43", font=font)
    d.text((14, out.height - 32), "Vista del taller; la postura y la luz no son las del combate.", fill="#162d43", font=font)
    out.save(destino)


def vision(ruta, payload, env):
    r = subprocess.run([sys.executable, "-B", str(ruta.resolve())], input=json.dumps(payload),
                       stdout=subprocess.PIPE, encoding="utf-8", env=env, check=True, timeout=300)
    return json.loads(r.stdout)


def ejecutar(a):
    img = a.imagen.resolve(strict=True)
    digest = hashlib.sha256(img.read_bytes()).hexdigest()
    info = a.analisis or img.with_suffix(img.suffix + ".json")
    if not a.analisis and not info.is_file():
        ficha = FABRICA / "foto" / "fichas" / (img.stem + ".json")
        if ficha.is_file() and leer(ficha).get("sha256", "").lower() == digest:
            info = ficha
    cat = None if a.solo_b3 else catalogo(a.catalogo)
    tmp = Path(os.environ.get("DBZ3_TMP") or TMP).resolve()
    tmp.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, DBZ3_TMP=str(tmp), TMP=str(tmp), TEMP=str(tmp), PYTHONIOENCODING="utf-8", PYTHONDONTWRITEBYTECODE="1")
    contexto = {"imagen": str(img), "sha256": digest, "catalogo_xv2": str(cat) if cat else None,
                "catalogo_b3": str(B3), "personaje": a.personaje, "solo_b3": a.solo_b3}
    if info.is_file():
        f = leer(info)
    elif a.vision and not a.analisis:
        f = vision(a.vision, {"operacion": "analizar", **contexto}, env)
    else:
        raise ValueError(f"falta la ficha visual {info}; usa --analisis FICHA.json (ver docs/02_mods/TRAJE_FOTO.md)")
    if f.get("sha256", digest).lower() != digest:
        raise ValueError("la ficha pertenece a otra imagen (SHA-256 distinto)")

    c, indice, plan = ficha_receta(f, info, a.personaje, a.solo_b3)
    verificar(c, cat, indice)
    if a.revisiones:
        revisiones = leer(a.revisiones)
    else:
        revisiones = [] if a.vision else plan.get("revisiones", [])
    if not isinstance(revisiones, list) or len(revisiones) > MAX_VUELTAS:
        raise ValueError("revisiones debe ser una lista de hasta cuatro juicios")
    mod_id = "foto_" + (re.sub(r"[^a-z0-9_-]+", "_", img.stem.lower()).strip("_-")[:40] or "traje") + "_" + digest[:8]
    salida = (a.salida or FABRICA / "foto" / img.stem).resolve()
    if salida.is_relative_to(taller.R):
        raise ValueError("la salida incluye imágenes locales: elige una carpeta fuera del proyecto")
    if not a.salida:
        original = salida
        for i in range(2, 1000):
            if not salida.exists():
                break
            salida = original.with_name(f"{original.name}_{i}")
    salida.mkdir(parents=True)
    guardar(salida / "analisis.json", {**f, "sha256": digest})

    for i in range(1, MAX_VUELTAS + 1):
        d = salida / f"vuelta_{i}"
        d.mkdir()
        texto = receta_texto(c)
        (d / "traje.toml").write_text(texto, encoding="utf-8")
        vista = d / "vista.png"
        comparacion = d / "comparacion.png"
        cmd = [sys.executable, "-B", str(taller.R / "tools" / "trajes_taller.py"), "--juego", str(a.juego),
               "vista", str(d), "--salida", str(vista), "--todas", "--forma", str(indice)]
        if "perfil" in plan:
            cmd += ["--perfil", plan["perfil"]]
        subprocess.run(cmd, env=env, check=True)
        estados = []
        for k in range(len(c["modelos"])):
            if c.get("prenda") and k in c.get("prendas_modelos", range(len(c["modelos"]))):
                estados.append("XV2 local")
            elif (c.get("capa") or c.get("forma")) and k in c.get("pintura_modelos", range(len(c["modelos"]))) \
                    or any(x.get("modelo", k) == k for x in c.get("colores", [])) or "tono" in c:
                estados.append("retocado")
            else:
                estados.append("de serie")
        hoja(img, vista, comparacion, c, indice, estados)
        if i <= len(revisiones):
            rev = copy.deepcopy(revisiones[i - 1])
            rev["origen"] = "revisión visual guardada"
        elif a.vision:
            rev = vision(a.vision, {"operacion": "revisar", **contexto, "vuelta": i,
                                    "comparacion": str(comparacion.resolve()), "analisis": f, "traje": c}, env)
            rev["origen"] = "adaptador visual"
        else:
            rev = {"veredicto": "sin revisar", "detalle": "Falta revisar la hoja con visión."}
        if (rev["veredicto"] not in {"se parece", "no se parece", "sin revisar"}
                or not isinstance(rev.get("detalle"), str) or not rev["detalle"].strip()):
            raise ValueError("revisión: proporciona veredicto válido y detalle visual")
        correccion = rev.get("correccion")
        guardar(d / "revision.json", rev)
        if not correccion or i == MAX_VUELTAS:
            break
        nuevo = cambios(c, correccion)
        verificar(nuevo, cat, indice)
        if nuevo == c:
            break
        c = nuevo

    final = salida / ("solo_local_xv2" if c.get("prenda") else "mods") / mod_id
    final.mkdir(parents=True)
    shutil.copyfile(d / "traje.toml", final / "traje.toml")
    shutil.copyfile(comparacion, salida / "comparacion.png")
    shutil.copyfile(d / "revision.json", salida / "revision.json")
    print(f"MOD: {final.resolve()}\nHOJA LOCAL: {(salida / 'comparacion.png').resolve()}")
    print(f"{rev['veredicto']}: {rev['detalle']}")


def main():
    p = argparse.ArgumentParser(description=__doc__, epilog=textwrap.dedent("""\
        Sin ficha visual no se adivina el traje. Consulta docs/02_mods/TRAJE_FOTO.md.
        Las fotos y hojas de comparación se guardan fuera de la carpeta instalable."""))
    p.add_argument("imagen", type=Path)
    p.add_argument("--personaje", type=int)
    p.add_argument("--analisis", type=Path, help="ficha visual JSON v1 (si se omite, busca junto a la foto)")
    p.add_argument("--catalogo", type=Path, help="catálogo XV2 local con miniaturas")
    p.add_argument("--solo-b3", action="store_true", help="usa la selección alternativa B3 si existe")
    p.add_argument("--revisiones", type=Path, help="juicios y correcciones visuales JSON, en orden")
    p.add_argument("--vision", type=Path, help="adaptador Python local opcional: lee y devuelve JSON por stdin/stdout")
    p.add_argument("--salida", type=Path, help="carpeta nueva para la receta y evidencia local")
    p.add_argument("--juego", type=Path, default=Path(taller.JUEGO))
    a = p.parse_args()
    try:
        ejecutar(a)
    except (OSError, ValueError, TypeError, KeyError, AttributeError, subprocess.SubprocessError) as exc:
        p.exit(1, f"traje_foto: {exc}\n")


if __name__ == "__main__":
    main()
