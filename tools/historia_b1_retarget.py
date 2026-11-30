"""TRG3: tabla generica de retarget B1 -> B3 HD (esqueleto, reposo) para los personajes de las 38 escenas.
Lee TR2/mapa_actores.toml (activos y candidatos HD), mapea huesos por nombre con tr2.bonemap y mide, en reposo,
la distancia por hueso (HD escalado a la altura B1 y alineado en WAIST) / altura B1.
Sin juego ni emulador. Uso:  python -I -B tools/historia_b1_retarget.py [--salida DIR]
Salida: retarget_tabla.json/.csv (mejor candidato por activo). Nada de esto activa sustituciones HD."""
import argparse, csv, json, math, sys, tomllib
from collections import Counter
from pathlib import Path
from functools import lru_cache

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools')]
import historia_b1_tr2 as t2
from historia_b1_escenas import Afs, Iso, children
rt = t2.rt
SPECIAL = ('HAIR', 'PAT', 'OBI', 'SKIRT', 'MANT', 'TAIL', 'WEAR', 'SKAUTA', 'SCOUT', 'SOWD', 'SWORD')
TR2 = Path('E:/DBZ3HD_trabajo/fabrica/TR2/mapa_actores.toml')
OUT = Path('E:/DBZ3HD_trabajo/fabrica/TRG3')


def es_especial(n):
    return any(x in n.upper() for x in SPECIAL)


def cubierto(dst, mp):
    """Huesos HD sin pareja B1: 'sigue' si un ancestro esta mapeado (pelo, falda, PAT: heredan el giro del padre), 'huerfano' si no."""
    sigue, huerfano = [], []
    for j in range(len(dst)):
        if j in mp:
            continue
        a = dst[j][-1]
        while a >= 0 and a not in mp:
            a = dst[a][-1]
        (sigue if a >= 0 else huerfano).append(dst[j][0])
    return sigue, huerfano


def rest(sk):
    w = rt.mundo(sk, rt.locales(sk, {}, 0, False))
    return [p[1] for p in w]


def ajuste(src, dst, mapping):
    """Distancia de reposo por hueso mapeado: HD escalado por alturas y alineado en WAIST. Devuelve (max, media, peor)."""
    s, d = rest(src), rest(dst)
    # altura sobre los huesos MAPEADOS (un rig parcial de B1 -medio cuerpo, solo cabeza- no debe escalar el HD completo a su tamano)
    ys = [s[i][1] for i in mapping.values()]; yd = [d[j][1] for j in mapping]
    hs, hd = max(ys) - min(ys), max(yd) - min(yd)
    if hs <= 0 or hd <= 0:
        return None
    k = hs / hd
    w = next((j for j in mapping if t2.suffix(dst[j][0]) == 'WAIST'), next(iter(mapping)))
    off = [s[mapping[w]][i] - k * d[w][i] for i in range(3)]
    errs, esp, bones = [], [], []
    for j, i in mapping.items():
        e = math.dist(s[i], [k * d[j][c] + off[c] for c in range(3)]) / hs
        (esp if es_especial(dst[j][0]) else errs).append((e, dst[j][0]))
        bones.append(dict(hd=dst[j][0], b1=src[i][0], rest_dist=round(e, 4), special=es_especial(dst[j][0])))
    errs.sort(reverse=True); esp.sort(reverse=True)
    errs = errs or [(0., '-')]
    return errs[0][0], sum(e for e, _ in errs) / len(errs), errs[0][1], k, (esp[0][0] if esp else 0.), bones


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--salida', type=Path, default=OUT)
    ap.add_argument('--iso', type=Path, default=ROOT / 'ps2_games/DragonBall Z - Budokai (Europe) (En,Fr,De,Es,It).iso')
    ap.add_argument('--hd-afs', type=Path, default=ROOT / 'eu/data_cmn.afs')
    a = ap.parse_args()
    t2.OUT = a.salida  # lecturas_hd en TRG3, no en TR2
    (a.salida / 'lecturas_hd').mkdir(parents=True, exist_ok=True)
    doc = tomllib.loads(TR2.read_text(encoding='utf-8'))
    iso = Iso(a.iso); afs = Afs(iso, 'DATA_EN.AFS')
    read = lru_cache(12)(afs.read)

    def asset(ref):
        data = read(ref[0])
        if len(ref) == 1:
            return data
        h = children(data)[ref[1]]
        return data[h['off']:h['off'] + h['tam']]

    hd_read = t2.hd_reader(a.hd_afs)
    chars = [r for r in doc['assets'] if r['root'].startswith('X') and r['root'].endswith('_BODY')]
    rows = []
    for r in chars:
        src = rt.esqueleto(asset(r['source_model']))
        best = None; todos = []
        for c in r['hd_candidates']:
            try:
                dst, _ = hd_read(c)
                mp, why = t2.bonemap(src, dst)
                fit = ajuste(src, dst, mp) if mp else None
            except Exception as ex:  # candidato no es un esqueleto legible
                continue
            if fit is None:
                continue
            sigue, huerf = cubierto(dst, mp)
            nuc = [n for n, *_ in dst if not es_especial(n)]
            nuc_map = sum(1 for j in mp if not es_especial(dst[j][0]))
            b1_nuc = [i for i, (n, *_) in enumerate(src) if not es_especial(n)]
            b1_cub = sum(1 for i in b1_nuc if i in set(mp.values())) / max(len(b1_nuc), 1)
            cabeza_sola = not any(t2.suffix(n) == 'WAIST' for n, *_ in src)
            row = dict(asset=r['id'], root=r['root'], hd_entry=c, b1_bones=len(src), hd_bones=len(dst), mapped=len(mp),
                       frac_hd=len(mp) / len(dst), frac_nucleo=nuc_map / max(len(nuc), 1), b1_cubierto=b1_cub, cabeza_sola=cabeza_sola, max_rest=fit[0], mean_rest=fit[1],
                       worst_bone=fit[2], scale=fit[3], max_rest_especiales=fit[4], hd_sigue_padre=';'.join(sigue),
                       hd_huerfanos=';'.join(huerf), huesos=fit[5])
            todos.append(dict(hd_entry=c, max_rest=round(row['max_rest'], 4), frac_nucleo=round(row['frac_nucleo'], 3), huerfanos=len(huerf)))
            key = (len(huerf), -max(row['frac_nucleo'], row['b1_cubierto']), row['max_rest'])
            if best is None or key < best[0]:
                best = (key, row)
        if best:
            best[1]['candidatos'] = todos
        rows.append(best[1] if best else dict(asset=r['id'], root=r['root'], hd_entry=None))
    a.salida.mkdir(exist_ok=True)
    (a.salida / 'mapas').mkdir(exist_ok=True)
    for x in rows:  # formato `retarget.py --mapa`: huesos DESTINO(HD)->ORIGEN(B1), raiz, escala HD/B1
        if x.get('hd_entry') is None:
            continue
        waist = next((b['hd'] for b in x['huesos'] if t2.suffix(b['hd']) == 'WAIST'), None)
        mp = dict(_nota=f"{x['asset']} {x['root']} -> HD {x['hd_entry']}; generado por historia_b1_retarget.py (reposo max {x['max_rest']:.3f})",
                  huesos={b['hd']: b['b1'] for b in x['huesos']}, raiz=waist, escala=round(1 / x['scale'], 5))
        (a.salida / 'mapas' / (x['asset'].replace(':', '_').replace('/', '-') + '.json')).write_text(json.dumps(mp, indent=1), encoding='utf-8')
    (a.salida / 'retarget_tabla.json').write_text(json.dumps(rows, indent=1), encoding='utf-8')
    cols = ['asset', 'root', 'hd_entry', 'b1_bones', 'hd_bones', 'mapped', 'frac_hd', 'frac_nucleo', 'b1_cubierto', 'cabeza_sola', 'max_rest', 'mean_rest', 'worst_bone', 'scale', 'max_rest_especiales', 'hd_sigue_padre', 'hd_huerfanos']
    with (a.salida / 'retarget_tabla.csv').open('w', newline='', encoding='utf-8') as f:
        w = csv.DictWriter(f, cols, extrasaction='ignore'); w.writeheader(); w.writerows(rows)
    ok = [x for x in rows if x.get('hd_entry') is not None]
    comp = [x for x in ok if not x['cabeza_sola'] and max(x['frac_nucleo'], x['b1_cubierto']) >= 0.9 and not x['hd_huerfanos'] and x['max_rest'] < 0.10]
    viejo = [x for x in ok if x['frac_hd'] >= 0.9 and x['max_rest'] < 0.10]
    print(f'cabeza sola (sin WAIST, fuera de recuento): {sum(1 for x in ok if x["cabeza_sola"])}')
    print(f'personajes B1: {len(rows)}; con candidato HD medido: {len(ok)}; completos nuevo criterio (nucleo>=90%, sin huerfanos, reposo nucleo <10%): {len(comp)}; criterio viejo (todos los huesos >=90%): {len(viejo)}')
    print('NO completos:', [(x['root'], x['hd_entry'], round(x['max_rest'], 3), x['hd_huerfanos'][:30]) for x in ok if x not in comp][:40])
    print('raices sin candidato:', sorted({x['root'] for x in rows if x.get('hd_entry') is None}))
    return 0


if __name__ == '__main__':
    sys.exit(main())
