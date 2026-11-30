"""Sondas y láminas I1572, desde el AFS local. No instala mods."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import tempfile

import cac_juez as juez
import model_render as mr
import numpy as np
from PIL import Image, ImageDraw, ImageFont
import razas_b3 as rb
import vista_heroe as vh


def atlas(afs, fids, out):
    for fid in fids:
        m = mr.Model(afs.entry(fid))
        print(fid, 'AWG', m.nb if hasattr(m, 'nb') else len(m.labels), 'ventanas', m.avb.n,
              'variantes', Counter(k.split('_')[-1] for k in m.variants()))
        print('  ', [(d['label'], d['material']) for d in m.table.draws])
        print('  ', [(i, a['tex'], a['shader'], a['env']) for i, a in enumerate(m.mats)])
        if out:
            sheet = Image.new('RGB', (6 * 130, ((len(m.tex) + 5) // 6) * 145), '#434958')
            draw = ImageDraw.Draw(sheet)
            for k, tex in enumerate(m.tex):
                if tex is None:
                    continue
                im = Image.fromarray((tex[..., :3] * 255 + .5).astype('uint8')).resize((128, 128), Image.Resampling.NEAREST)
                x, y = k % 6 * 130, k // 6 * 145
                draw.text((x, y), str(k), fill='white')
                sheet.paste(im, (x, y + 15))
            sheet.save(out / ('atlas_%d.png' % fid))


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--salida', type=Path, required=True)
    ap.add_argument('--atlas', nargs='+', type=int)
    ap.add_argument('--laminas', action='store_true')
    args = ap.parse_args()
    with tempfile.TemporaryDirectory() as cache:
        afs = vh.rb.Afs(str(juez.RAIZ / 'us/data_cmn.afs'), cache)
        if args.atlas:
            atlas(afs, args.atlas, args.salida)
        if args.laminas:
            laminas(afs, args.salida)


NAMEK = [[89, -3, 12], [18, -25, 57], [43, -9, 44], [213, 6, 26]]
CIAN = [[209, 18, -20], [220, -95, 69], [189, 45, 48], [214, 9, 21]]
NEGRO = [[230, -70, -94], [225, -74, -53], [278, 18, 24], [0, 0, 0]]
ROJO = [[0, 0, 0], [223, -110, 70], [355, 28, 48], [26, 10, 36]]


def comparar(afs, cid, traje, colores, nombre, nivel=0):
    fids = vh._modelos_traje(cid, traje)
    fid = fids[nivel]
    f = dict(cuerpo=cid, traje=traje, donante=cid, partes=colores)
    ref = afs.entry(fid)
    if nivel:
        r = {}
        lista = vh.formas_ssj(afs, fids[0], f, None, r)
        datos = lista[nivel-1][0]
    else:
        datos, _ = vh.combate_bin(ref, f, afs=afs)
    a, b = mr.Model(ref), mr.Model(datos)
    azt = ref.find(b'#AZT')
    assert ref[:azt] == datos[:azt] and len(ref) == len(datos)
    assert len(a.tex) == len(b.tex) and a.avb.n <= 3261
    assert all(np.array_equal(i[..., 3], j[..., 3]) for i, j in zip(a.tex, b.tex) if i is not None)
    assert all(np.array_equal(a.tex[i], b.tex[i]) for i in {m['shader'] for m in a.mats} if i < len(a.tex))
    if not colores:
        assert ref == datos
    vistas, ctr, esc = juez._vistas(a, 150)
    color, _, _ = juez._vistas(b, 150, ctr, esc) if colores else (vistas, ctr, esc)
    iou = []
    for x, y in zip(vistas, color):
        am, bm = x[..., 3] > 0, y[..., 3] > 0
        iou.append(float((am & bm).sum() / (am | bm).sum()))
    assert min(iou) >= .97
    tints = [i for i, (x, y) in enumerate(zip(a.tex, b.tex)) if not np.array_equal(x, y)]
    if colores:
        assert tints, (nombre, fid)
    return color, dict(nombre=nombre, cuerpo=cid, traje=traje, fid=fid, forma=nivel,
                       iou=iou, ventanas=a.avb.n, texturas_color=tints,
                       sha256=hashlib.sha256(datos).hexdigest(), base_intacta=not colores)


def laminas(afs, out):
    casos = {
        'namek': [
            (11, 0, [], 'Gi y fajín'), (11, 1, [], 'Bufanda y pantalón ancho'),
            (11, 2, [], 'Turbante y capa larga'), (11, 3, [], 'Daimao'),
            (11, 0, NAMEK, 'Gi · musgo y azul'), (11, 2, NAMEK, 'Capa · ocre y azul'),
        ],
        'freezer': [
            (27, 0, [], 'Freezer I · original'), (27, 0, ROJO, 'Blanco / rojo'),
            (27, 0, NEGRO, 'Negro / púrpura'), (27, 0, CIAN, 'Azul / cian'),
            *[(27, 0, CIAN, f'Cadena Freezer · {n}', n) for n in range(1, 6)],
            (38, 0, [], 'Cooler · original'), (38, 0, CIAN, 'Cooler final · cian', 1),
            (38, 0, [], 'Metal Cooler', 2),
        ],
        'majin': [(c, t, [], f'{n} · traje {t+1}') for c, n in ((34, 'Majin Buu'), (35, 'Super Buu'), (36, 'Kid Buu')) for t in range(2)],
    }
    informe = []
    font = ImageFont.load_default(size=14)
    for raza, recetas in casos.items():
        hoja = Image.new('RGB', (624, 32 + 176 * len(recetas)), '#242b38')
        draw = ImageDraw.Draw(hoja)
        for i, s in enumerate(('Frente', '¾', 'Perfil', 'Espalda')):
            draw.text((i * 152 + 20, 8), s, fill='#d5e6ff', font=font)
        for k, receta in enumerate(recetas):
            color, resumen = comparar(afs, *receta)
            informe.append(resumen)
            y = k * 176 + 32
            draw.text((8, y), f"{resumen['nombre']}  ·  FID {resumen['fid']}  ·  silueta {min(resumen['iou']):.3f}",
                      fill='#f3d17a', font=font)
            for i, a in enumerate(color):
                im = Image.fromarray(a)
                hoja.paste(im, (i * 152 + 8, y + 20), im)
            print(raza, resumen['fid'], resumen['nombre'], resumen['texturas_color'], flush=True)
        hoja.save(out / f'contacto_{raza}.png')
    # Las tres regiones deben tener efecto, dejar la malla intacta y conservar
    # DDS distintos entre los tres tintes en el modelo con los tres materiales.
    f = dict(cuerpo=27, traje=0)
    raw = afs.entry(181)
    tonos = {}
    for zona in ('piel', 'placas', 'gemas'):
        data, r = rb.aplicar(raw, dict(f, colores_regiones={zona: [18, 144, 200]}), afs=afs)
        tonos[zona] = r['texturas_color']
        assert tonos[zona] and data != raw
    assert set(tonos['gemas']).isdisjoint(tonos['piel'] + tonos['placas'])
    sin_capas, _ = vh.combate_bin(raw, f, afs=afs)
    importada, _ = vh.combate_bin(raw, dict(f, capa1='264:0', capa2='420:2', b3_accesorios=427), afs=afs)
    assert raw == sin_capas == importada
    for c, traje in ((11, 2), (27, 0), (38, 0), (35, 0)):
        fid = vh._modelos_traje(c, traje)[0]
        r = {}
        formas = vh.formas_ssj(afs, fid, dict(cuerpo=c, traje=traje, donante=c), None, r)
        for n, (binario, ind) in enumerate(formas, 1):
            d = r[f'raza_b3_forma{n}']
            assert n == ind and binario == afs.entry(d['fid'])
        informe.append(dict(cuerpo=c, traje=traje, cadena=[fid] + [d['fid'] for d in r.values()], capsulas=vh.rb.IDS[c]['form_caps']))
    (out / 'juez_razas.json').write_text(json.dumps(dict(filas=informe, regiones_181=tonos), ensure_ascii=False, indent=2), encoding='utf-8')


if __name__ == '__main__':
    main()
