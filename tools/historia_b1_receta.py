"""TRG1-ABRIR12: recetas de la cache de escenas B1 (sin datos del juego) para rehacerla en el equipo del jugador.

Cada escena = escena_NNNN.toml (linea de tiempo traducida: solo metadatos) + escena_NNNN.receta: por fichero binario de
la cache, de donde sale en DATA_EN.AFS de la ISO PAL del jugador: `nombre entrada hijo bytes fnv1a64` (hijo -1 = la
entrada entera; si no, el hijo del #AMB como HijoAmb de src/pasarela_b1.cpp). El juego (src/historia_b1_cache.inl)
lee la receta, saca los bytes de la ISO, comprueba tamano + huella y escribe la cache.
Uso: python -B tools/historia_b1_receta.py [--caches E:/.../TRG2/cache_38] [--iso ISO] [--salida "mod center hd/historia_b1"]
Sin --salida solo comprueba que todas las escenas tienen receta completa."""
import argparse
from functools import lru_cache
from pathlib import Path
import shutil
import sys
import tomllib

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT / 'mod center hd')]
from historia_b1_escenas import Afs, Iso, children  # noqa: E402

ISO = Path('E:/DBZ3HD_trabajo/transformaciones/apartado_de_D/transformaciones_c/ps2_games/DragonBall Z - Budokai (Europe) (En,Fr,De,Es,It).iso')


def fnv1a64(b):
    h = 0xcbf29ce484222325
    for x in b:
        h = ((h ^ x) * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    return h


def receta(cache, en):
    n = int(cache.name.split('_')[1])
    doc = tomllib.loads((cache / f'escena_{n}.toml').read_text(encoding='utf-8'))
    cand = {}   # (tam, primeros 64 B) -> [(entrada, hijo)]
    def poner(e, h, b):
        cand.setdefault((len(b), b[:64]), []).append((e, h, b))
    for e in sorted({*doc['paquetes'], doc['amc_amb'], *doc['luz_amb'], doc['sub_amb']}):
        amb = en(e)
        for h in children(amb):
            poner(e, h['hijo'], amb[h['off']:h['off'] + h['tam']])
    for ev in doc['eventos']:
        if ev['tipo'] in ('carga_modelo', 'carga_textura') and ev.get('entrada') is not None:
            poner(ev['entrada'], -1, en(ev['entrada']))
    filas = []
    for f in sorted(cache.iterdir()):
        if f.suffix == '.toml':
            continue
        b = f.read_bytes()
        hit = next(((e, h) for e, h, x in cand.get((len(b), b[:64]), []) if x == b), None)
        if hit is None:
            raise ValueError(f'{cache.name}/{f.name}: sin origen en DATA_EN.AFS')
        filas.append(f'{f.name} {hit[0]} {hit[1]} {len(b)} {fnv1a64(b):016x}')
    return n, filas


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--caches', type=Path, default=Path('E:/DBZ3HD_trabajo/fabrica/TRG2/cache_38'))
    ap.add_argument('--iso', type=Path, default=ISO)
    ap.add_argument('--salida', type=Path)
    a = ap.parse_args()
    afs = Afs(Iso(a.iso), 'DATA_EN.AFS')
    en = lru_cache(maxsize=48)(afs.read)
    if a.salida:
        a.salida.mkdir(parents=True, exist_ok=True)
    total = 0
    for cache in sorted(a.caches.glob('escena_*')):
        n, filas = receta(cache, en)
        total += len(filas)
        if a.salida:
            shutil.copyfile(cache / f'escena_{n}.toml', a.salida / f'escena_{n}.toml')
            (a.salida / f'escena_{n}.receta').write_text(
                f'# receta B1 escena {n}: fichero entrada hijo bytes fnv1a64 (DATA_EN.AFS de la ISO PAL; hijo -1 = entrada)\n'
                + '\n'.join(filas) + '\n', encoding='utf-8')
        print(n, len(filas), 'ficheros')
    print('total', total)


if __name__ == '__main__':
    main()
