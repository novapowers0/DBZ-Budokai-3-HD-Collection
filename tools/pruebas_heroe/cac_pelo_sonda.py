"""Banco de injertos de pelo sobre Goku; genera evidencia local, nunca modelos distribuibles."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

from cac_inventario_pelo import ROOT, vh
import cac_juez
from PIL import Image, ImageDraw


def ajuste(blender, host, fid, afs, tmp):
    _, grupos = vh._grupos_accesorio(host, fid, afs, parte='pelo')
    puntos, tris = [], []
    for g in grupos:
        ex = g['ex']
        tris.extend([[len(puntos) + int(i) for i in t] for t in ex['tris']])
        puntos.extend(ex['P'].tolist())
    pos, _ = host.posed()
    zona = vh.zonas_triangulos(host)
    cara = [host.tris[i].tolist() for i, z in enumerate(zona) if z == 'cara']
    malla = Path(tmp) / 'blender_malla_temporal.json'
    malla.write_text(json.dumps(dict(cara=(pos.tolist(), cara), pelo=(puntos, tris))), encoding='utf-8')
    r = subprocess.run([blender, '-b', '-t', '1', '--factory-startup', '--python-exit-code', '1',
                        '--python', str(Path(__file__).with_name('blender_ajuste_pelo.py')), '--', str(malla)],
                       capture_output=True, text=True, errors='replace', check=True, timeout=55)
    return json.loads(next(l.removeprefix('CAJ_AJUSTE:') for l in r.stdout.splitlines() if l.startswith('CAJ_AJUSTE:')))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('salida', type=Path)
    p.add_argument('fids', type=int, nargs='*')
    p.add_argument('--blender', help='blender.exe local para medir el encaje, en modo headless')
    a = p.parse_args()
    rows = json.loads((a.salida / 'inventario.json').read_text(encoding='utf-8'))['modelos']
    elegidos = a.fids or [r['fid'] for r in rows if r.get('triangulos_capa', 0)]
    resultados = {}
    with tempfile.TemporaryDirectory(prefix='cac_pelo_test_') as tmp:
        afs = vh.rb.Afs(str(ROOT / 'us/data_cmn.afs'), tmp)
        base = afs.entry(264)
        m = vh.mr.Model(base)
        _, ctr, esc = cac_juez._vistas(m, 150)
        ctr[1] += 37 / esc
        for fid in elegidos:
            try:
                f = {'cuerpo': 0, 'traje': 0, 'capa1': f'{fid}:pelo'}
                data, info = vh.injertar_capas_b3(base, vh.capas_de(f), afs, f)
                resultados[fid] = info
                if a.blender and data != base:
                    info.append({'blender': ajuste(a.blender, m, fid, afs, tmp)})
                if data != base and a.fids:
                    imgs, _, _ = cac_juez._vistas(vh.mr.Model(data), 150, ctr, esc * 2.05)
                    im = Image.new('RGB', (600, 168), (90, 110, 140))
                    for n, img in enumerate(imgs):
                        fg = Image.fromarray(img)
                        im.paste(fg, (n*150, 18), fg)
                    ImageDraw.Draw(im).text((4, 1), f'FID {fid} / Goku 264 / render auxiliar del bin, no captura', fill='white')
                    im.save(a.salida / f'aux_{fid}.png')
            except Exception as exc:
                resultados[fid] = [f'{type(exc).__name__}: {exc}']
            print(fid, resultados[fid], flush=True)
    archivo = 'sonda_todos.json' if not a.fids else 'sonda_' + '_'.join(map(str, a.fids)) + '.json'
    (a.salida / archivo).write_text(json.dumps(resultados, indent=2) + '\n', encoding='utf-8')


if __name__ == '__main__':
    main()
