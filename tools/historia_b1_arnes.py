"""TRG2 (relevo Sonnet): ejecuta el reproductor C++ REAL (src/escena_b1_1910.inl) sobre la cache de una escena B1 generada
por tools/historia_b1_gen.py y la puntua contra el Blender original con el juez TRG5. Sin juego.
Uso: python -B tools/historia_b1_arnes.py --escena 1952 [--cache DIR_con_escena_NNNN] [--salida DIR]
Salida: <salida>/escena_NNNN_arnes.json y PNG por corte. Reutiliza tools/historia_b1_juez.py (arnes y metricas)."""
import argparse
import json
from pathlib import Path
import sys
import tomllib

import numpy as np
from scipy import ndimage
from PIL import Image

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import historia_b1_juez as J

TRG5 = Path('E:/DBZ3HD_trabajo/fabrica/TRG5')
ISO = Path('E:/DBZ3HD_trabajo/transformaciones/apartado_de_D/transformaciones_c/ps2_games/DragonBall Z - Budokai (Europe) (En,Fr,De,Es,It).iso')


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--escena', type=int, required=True)
    ap.add_argument('--cache', type=Path)
    ap.add_argument('--salida', type=Path)
    ap.add_argument('--iso', type=Path, default=ISO)
    ap.add_argument('--sin-masc-mezcla', action='store_true', help='no aplica el mezclado aditivo a la referencia')
    a = ap.parse_args()
    n = a.escena
    import os
    os.environ.setdefault('DBZ3_B1_JUEZ_SIN_0X38', '1')   # la referencia Blender no aplica 0x38: se compara con la cara/mano base
    cache = a.cache or Path(f'E:/DBZ3HD_trabajo/fabrica/TRG2/cache/escena_{n}')
    out = a.salida or Path(f'E:/DBZ3HD_trabajo/fabrica/TRG2/arnes/escena_{n}')
    plan = json.loads((TRG5 / 'escenas' / f'escena_{n}' / 'plan.json').read_text(encoding='utf-8'))
    J.ejecutar_arnes_1910_hd(J.ROOT / 'src', cache, a.iso, plan, out, spx=n)
    # B1MAT-2: el Blender no mezcla como el GS (ALPHA_1, b1.c FUN_00145c60) ni deja las partes sin luz (vtype&8==0) sin sombrear. Segunda pasada sin las partes aditivas:
    # donde difiere de la completa, la referencia recibe el mismo mezclado (se toma de la pasada completa) y el juez mide el resto.
    base = out / '_sin_mezcla'
    if not a.sin_masc_mezcla:
        os.environ['DBZ3_B1_JUEZ_SIN_MEZCLA'] = '1'
        try:
            J.ejecutar_arnes_1910_hd(J.ROOT / 'src', cache, a.iso, plan, base, spx=n)
        finally:
            del os.environ['DBZ3_B1_JUEZ_SIN_MEZCLA']
    doc = tomllib.loads((cache / f'escena_{n}.toml').read_text(encoding='utf-8'))
    velos = [e for e in doc['eventos'] if e['tipo'] == 'velo_rgba']
    rows = []
    for c in plan['cortes']:
        ref = np.array(Image.open(TRG5 / 'escenas' / f'escena_{n}' / 'blender' / c['png']).convert('RGB'))
        # El Blender de referencia no dibuja el velo 0xa1 (b1.c FUN_0015d8c0 -> FUN_0013d230, un cuadro): se le aplica el mismo
        # velo activo en ese instante (ultimo evento con t <= t_u < t+1,2) para que el juez mida el resto, no el efecto esperado.
        act = [e for e in velos if e['t'] <= c['t_u'] < e['t'] + 1.2]
        velo = None
        if act:
            e = act[-1]; al = e['rgba'][3]
            ref = np.clip(np.rint(np.array(e['rgba'][:3]) * 255 * al + ref.astype(float) * (1 - al)), 0, 255).astype(np.uint8)
            velo = e['rgba']
        # fundido_velo (b1.c builtin 165): el Blender no lo dibuja; el reproductor (AplicarVelos) usa el ultimo evento con t <= t_u
        fv = [e for e in doc['eventos'] if e['tipo'] == 'fundido_velo' and e['t'] <= c['t_u']]
        if fv:
            k = fv[-1]['cuadros_pal'] - 1 - int((c['t_u'] - fv[-1]['t']) // 1.2)
            if k >= 0:
                al = (k / (k + 1)) ** 3
                ref = np.clip(np.rint(np.array(fv[-1]['rgb']) * 255 * al + ref.astype(float) * (1 - al)), 0, 255).astype(np.uint8)
        cand = np.array(Image.open(out / 'puerto_1910_hd' / c['png']).convert('RGB'))
        adit = 0.0; ref_m = None
        if not a.sin_masc_mezcla:
            cb = np.array(Image.open(base / 'puerto_1910_hd' / c['png']).convert('RGB'))
            m = np.abs(cand.astype(int) - cb.astype(int)).max(axis=2) > 8
            if m.any():
                m = ndimage.binary_dilation(m, iterations=3)
                ref_m = ref.copy(); ref_m[m] = cand[m]; adit = round(float(m.mean()) * 100, 2)
        ev0 = J.evaluar_corte(ref, cand)   # sin enmascarar
        if adit:
            ref = ref_m
        ev = J.evaluar_corte(ref, cand)
        rows.append(dict(corte=c['corte'], t_u=c['t_u'], velo_esperado=velo, mezcla_pct=adit, veredicto_sin_masc=ev0['veredicto'], score_sin_masc=ev0['score'], **{k: ev[k] for k in ev if not hasattr(ev[k], 'shape')}))
    (out / f'escena_{n}_arnes.json').write_text(json.dumps(rows, indent=1, default=str), encoding='utf-8')
    for r in rows:
        print(n, r)


if __name__ == '__main__':
    main()
