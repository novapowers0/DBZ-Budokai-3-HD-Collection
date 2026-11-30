"""TRG1-F2-PANO: render offline panoramico (sin juego) de cortes de una escena B1 con el reproductor C++ real.
Uso: python -B tools/historia_b1_pano.py --escena 1910 [--ancho 796] [--salida DIR]
Ancho = 448 x aspecto: 16:9 -> 796, 21:9 -> 1046. Un corte que sale con 640 de ancho cayo a pilares (huecos en los bordes).
El juez sigue midiendo a 4:3 (no usa DBZ3_B1_PANO_ANCHO)."""
import argparse, json, os, sys
from pathlib import Path
from PIL import Image
sys.path.insert(0, str(Path(__file__).resolve().parent))
import historia_b1_juez as J
TRG5 = Path('E:/DBZ3HD_trabajo/fabrica/TRG5')
ISO = Path('E:/DBZ3HD_trabajo/transformaciones/apartado_de_D/transformaciones_c/ps2_games/DragonBall Z - Budokai (Europe) (En,Fr,De,Es,It).iso')
ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--escena', type=int, required=True)
ap.add_argument('--ancho', type=int, default=796)
ap.add_argument('--salida', type=Path)
a = ap.parse_args()
os.environ['DBZ3_B1_JUEZ_SIN_0X38'] = '1'
os.environ['DBZ3_B1_PANO_ANCHO'] = str(a.ancho)
out = a.salida or Path(f'E:/DBZ3HD_trabajo/fabrica/TRG1/pano/escena_{a.escena}_{a.ancho}')
plan = json.loads((TRG5 / 'escenas' / f'escena_{a.escena}' / 'plan.json').read_text(encoding='utf-8'))
out.mkdir(parents=True, exist_ok=True)
J.ejecutar_arnes_1910_hd(J.ROOT / 'src', Path(f'E:/DBZ3HD_trabajo/fabrica/TRG2/cache_38/escena_{a.escena}'), ISO, plan, out, spx=a.escena)
anchos = {}
for p in sorted((out / 'puerto_1910_hd').glob('*.png')):
    anchos[p.name] = Image.open(p).width
n_pilar = sum(1 for w in anchos.values() if w == 640)
print(f'escena {a.escena}: {len(anchos)} cortes, ancho pedido {a.ancho}; {n_pilar} caen a 640 (pilares): '
      + ', '.join(k for k, w in anchos.items() if w == 640))
