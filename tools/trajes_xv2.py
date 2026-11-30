"""Catálogo local y montaje de recetas de prendas XV2 en B3 HD."""
import argparse
import json
import re
import sys
from pathlib import Path

R = Path(__file__).resolve().parents[1]
MC = R / "mod center hd"
sys.path[:0] = [str(MC), str(MC / "xv2"), str(MC / "cac"), str(R / "awo_tools")]
import traje_xv2 as xv

SALIDA = r"E:\DBZ3HD_trabajo\fabrica\TRAJES_ALT\xv2_catalogo"


def fuera_del_proyecto(path):
    p = Path(path).resolve()
    if p.is_relative_to(R):
        raise ValueError("los renders y otros resultados con arte deben quedar fuera del proyecto")
    return p


def _abrir_renderer():
    global _fuente_renderer
    _fuente_renderer = xv.Fuente().__enter__()


def _render_trabajo(t):
    clave, archivo, tam = t
    try:
        xv.miniatura(_fuente_renderer, clave, tam).save(archivo, quality=88)
    except (ValueError, OSError, IndexError, KeyError, OverflowError) as exc:
        return str(exc)
    return None


def catalogo(a):
    destino = fuera_del_proyecto(a.salida)
    destino.mkdir(parents=True, exist_ok=True)
    thumbs = destino / "miniaturas"
    thumbs.mkdir(exist_ok=True)
    patron = re.compile(a.filtro, re.I)
    filas, trabajos, indices = [], [], []
    with xv.Fuente() as f:
        for fila in xv.catalogo(f, a.idioma):
            k = fila["xv2"]
            if a.raza and fila["raza"] not in a.raza or a.tipo and fila["tipo"] not in a.tipo:
                continue
            if not patron.search(f'{k} {fila["nombre"]}'):
                continue
            im = thumbs / (k + ".jpg")
            fila["miniatura"] = None
            if not a.solo_indice and im.is_file() and not a.rehacer:
                fila["miniatura"] = im.relative_to(destino).as_posix()
            elif not a.solo_indice:
                trabajos.append((k, im, a.tam))
                indices.append(len(filas))
            filas.append(fila)
    if trabajos:
        from concurrent.futures import ProcessPoolExecutor
        with ProcessPoolExecutor(max_workers=a.trabajadores, initializer=_abrir_renderer) as pool:
            for n, (i, t, error) in enumerate(zip(indices, trabajos, pool.map(_render_trabajo, trabajos, chunksize=4)), 1):
                if error is None:
                    filas[i]["miniatura"] = t[1].relative_to(destino).as_posix()
                else:
                    filas[i]["aviso"] = error
                if n % 250 == 0:
                    print(f"{n}/{len(trabajos)} miniaturas pendientes procesadas", flush=True)
    nombre = "catalogo.json" if not (a.raza or a.tipo or a.filtro) else "seleccion.json"
    with (destino / nombre).open("w", encoding="utf-8") as out:
        json.dump(filas, out, ensure_ascii=False, indent=2)
    print(f"{destino / nombre}: {len(filas)} prendas, {sum(bool(x['miniatura']) for x in filas)} miniaturas", flush=True)


def montar(a):
    import trajes_taller as taller
    a.juego = str(Path(r"D:\DBZ3HD") / a.copia) if a.copia else a.juego
    if a.copia:
        taller.cmd_instalar(a)
    else:
        a.salida = str(fuera_del_proyecto(a.salida))
        taller.cmd_vista(a)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("catalogo", help="prendas de la instalación local, índice y vistas frente/espalda")
    s.add_argument("--salida", default=SALIDA)
    s.add_argument("--idioma", choices=("es", "en"), default="es")
    s.add_argument("--raza", action="append")
    s.add_argument("--tipo", choices=xv.TIPOS, action="append")
    s.add_argument("--filtro", default="", help="expresión sobre ID y nombre")
    s.add_argument("--tam", type=int, choices=range(64, 257), metavar="64..256", default=112)
    s.add_argument("--solo-indice", action="store_true")
    s.add_argument("--rehacer", action="store_true")
    s.add_argument("--trabajadores", type=int, choices=range(1, 13), metavar="1..12", default=4)
    s = sub.add_parser("montar", help="montar y renderizar localmente o instalar en una copia de prueba")
    s.add_argument("carpeta")
    s.add_argument("--juego")
    s.add_argument("--forma", type=int, help="índice de forma para la vista principal")
    s.add_argument("--todas", action="store_true", help="incluye las formas que repiten modelo")
    s.add_argument("--perfil", choices=("derecho", "izquierdo"), default="derecho")
    op = s.add_mutually_exclusive_group(required=True)
    op.add_argument("--salida", help="vista PNG local fuera del proyecto")
    op.add_argument("--copia", choices=("smoke_b", "smoke_c"))
    a = p.parse_args()
    try:
        globals()[a.cmd](a)
    except (OSError, ValueError, re.error) as exc:
        p.exit(1, f"XV2: {exc}\n")


if __name__ == "__main__":
    main()
