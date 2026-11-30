"""Primeros planos CaC y control estructural del recorte de la cabeza."""
import argparse
from collections import Counter
from copy import copy
from hashlib import sha256
import json
from pathlib import Path
import tempfile

import numpy as np
from PIL import Image, ImageDraw

from cac_inventario_pelo import ROOT, vh


APROBADOS = (307, 266, 267, 268, 383, 417, 419, 445, 75)
PRIORIDAD = (236, 237, 226, 227, 229, 299, 301, 298, 391, 394, 218, 80, 411, 446)
REPARADOS = (298, 411)
ANGULOS = (0, 90, 180, 45)


def fotos(m, n, centro=None, escala=None):
    pose = vh.pose_de(m)
    p, _ = m.posed(pose)
    if centro is None:
        cara = np.array([any('FACE' in m.labels[b] or '_M_' in m.labels[b] for b in m.vbone[t])
                         for t in m.tris])
        if not cara.any():
            cara = (np.asarray(vh.zonas_triangulos(m)) == 'cara') & ~vh._pelo_recortable(m)
        p = p[np.unique(m.tris[cara])]
        centro = (p.min(0) + p.max(0)) / 2
        centro[1] += 0.32 * np.ptp(p[:, 1])
        escala = n * 0.61 / np.ptp(p[:, 1])
    r = vh.mr
    return [r.render(m, (n, n), r.rot_y(a), centro, escala, pose=pose, outline=1, ss=2)
            for a in ANGULOS], centro, escala


def diagnostico(out, fids, etiqueta):
    from injertar_pelo import triangulos_por_draw

    n = 176
    resultado = {}
    with tempfile.TemporaryDirectory(prefix='cac_cabeza_') as tmp:
        afs = vh.rb.Afs(str(ROOT / 'us/data_cmn.afs'), tmp)
        filas = []
        for fid in fids:
            for host in (264, 268) if len(fids) <= 2 else (264,):
                base = bytes(afs.entry(host))
                ficha = dict(cuerpo=0, traje=0, capa1=f'{fid}:pelo')
                if host == 268:
                    ficha.update(_ssj=3, _ssj_nativa=True, _ssj3_nativa=True)
                m = vh.mr.Model(base)
                color, _ = vh.combate_bin_base(base, ficha, afs=afs)
                mc = vh.mr.Model(color)
                t = triangulos_por_draw(mc)
                zonas = vh.zonas_triangulos(mc)
                ht = vh._tris_propios_por_parte(mc, {'pelo'})['pelo']
                puros = Counter((t[i][0], zonas[i], vh._clave_tri(mc, i), int(mc.tri_mat[i])) for i in np.flatnonzero(ht))
                solo, _ = vh._recortar_base_capas(color, mc, {'pelo': ht}, {'pelo'}, t)
                data, info = vh.combate_bin(base, ficha, afs=afs)
                render = vh.mr.Model(data)
                _, centro, escala = fotos(m, n)
                for name, mod in [('original anfitrión', m), ('sólo rostro', mc),
                                  ('sólo recorte', vh.mr.Model(solo)), ('injerto completo', render),
                                  ('donante original', vh.mr.Model(afs.entry(fid)))]:
                    encuadre = () if name == 'donante original' else (centro, escala)
                    im, _, _ = fotos(mod, n, *encuadre)
                    filas.append((f'{fid} / {host} · {name}', im))
                resultado[f'{fid}/{host}'] = dict(montaje=info, recorte={'/'.join(map(str, k)): v for k,v in puros.items()},
                                                  texturas_rostro=[i for i, (a,b) in enumerate(zip(m.tex, mc.tex)) if not np.array_equal(a,b)])
    lamina(out / f'cabeza_{etiqueta}.png', filas, n)
    (out / f'cabeza_{etiqueta}.json').write_text(json.dumps(resultado, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')


def verificar_injerto(base, montado):
    """Los draws de cejas/expresión y sus texels deben sobrevivir al injerto."""
    from injertar_pelo import _huella_uv, triangulos_por_draw
    from awg_vertex_buffer import be32

    n_awg = be32(base, 0x58)
    comprobados, cambiados = set(), set()
    for k in range(n_awg):
        a, b = vh.mr.Model(base, awg=k), vh.mr.Model(montado, awg=k)
        assert len(b.mats) >= len(a.mats) and all(
            x['tex'] == y['tex'] and x['shader'] == y['shader']
            for x, y in zip(a.mats, b.mats)), f'AWG {k}: cambio de material base'
        if k:
            assert np.array_equal(a.tris, b.tris), f'AWG {k}: cambio en la geometría auxiliar'
        else:
            ocultar = vh._pelo_recortable(a)
            ta = triangulos_por_draw(a)
            tb = triangulos_por_draw(b)
            llave = lambda m, di: (m.table.draws[di]['group_bone'], m.table.draws[di]['k'])
            dict_nuevo = Counter((llave(b, di), tri) for di, tri in tb)
            assert not (Counter((llave(a, di), tri) for (di, tri), qu in zip(ta, ocultar, strict=True) if not qu) - dict_nuevo), 'se perdió geometría ajena al pelo'
        for sh in {m['shader'] for m in a.mats if m['shader'] < len(a.tex)}:
            assert np.array_equal(a.tex[sh], b.tex[sh]), f'AWG {k}: se escribió en la rampa {sh}'
        for tex in range(len(a.tex)):
            cambio = np.any(a.tex[tex] != b.tex[tex], axis=-1)
            if cambio.any():
                cambiados.add(tex)
                ids = np.isin(a.tri_mat, [j for j, m in enumerate(a.mats) if m['tex'] == tex])
                if not ids.any():
                    continue
                h, w = cambio.shape
                assert not (_huella_uv(a.uv[a.tris[ids]], w, h) & cambio).any(), f'AWG {k}: se escribió en un texel usado ({tex})'
                comprobados.add(int(tex))
    return dict(awg=n_awg, atlas_modificados=sorted(cambiados), atlas_compartidos_protegidos=sorted(comprobados))


def comparativa(out, fids, nombre):
    n = 180
    filas, registro = [], {}
    with tempfile.TemporaryDirectory(prefix='cac_cabeza_') as tmp:
        afs = vh.rb.Afs(str(ROOT / 'us/data_cmn.afs'), tmp)
        base = bytes(afs.entry(264))
        for fid in fids:
            f = dict(cuerpo=0, traje=0, capa1=f'{fid}:pelo')
            original = vh.mr.Model(afs.entry(fid))
            vistas, _, _ = fotos(original, n)
            filas.append((f'{fid}  ·  Personaje original en su forma nativa', vistas))
            datos, r = vh.combate_bin(base, f, afs=afs)
            capas = [v for v in r.get('capas', []) if isinstance(v, dict) and v.get('parte') == 'pelo']
            try:
                assert len(capas) == 1 and capas[0]['accesorio'] == fid, r
                assert capas[0]['ventanas'] <= 3261, r
                piel, _ = vh.combate_bin_base(base, f, afs=afs)
                registro[str(fid)] = dict(montaje=r, control=verificar_injerto(piel, datos))
            except AssertionError as exc:
                registro[str(fid)] = dict(montaje=r, incidencia=str(exc))
            injerto, _, _ = fotos(vh.mr.Model(datos), n)
            filas.append((f'{fid}  ·  CaC sobre Goku, traje 1' + (' — SIN VALIDAR' if 'incidencia' in registro[str(fid)] else ''), injerto))
            print(fid, registro[str(fid)], flush=True)
    lamina(out / f'cabeza_{nombre}.png', filas, n)
    (out / f'cabeza_{nombre}.json').write_text(json.dumps(registro, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')


def despiece(out, fids):
    from injertar_pelo import triangulos_por_draw

    with tempfile.TemporaryDirectory(prefix='cac_despiece_') as tmp:
        afs = vh.rb.Afs(str(ROOT / 'us/data_cmn.afs'), tmp)
        for fid in fids:
            m = vh.mr.Model(afs.entry(fid))
            n = 160
            completa, ctr, esc = fotos(m, n)
            zonas = np.asarray(vh.zonas_triangulos(m))
            d = np.array([di for di, _t in triangulos_por_draw(m)])
            filas = [(f'{fid}: nativo completo', completa)]
            for di in np.unique(d[np.isin(zonas, ['cara', 'pelo'])]):
                sub = copy(m)
                inc = d == di
                sub.tris, sub.tri_mat = m.tris[inc], m.tri_mat[inc]
                imgs, _, _ = fotos(sub, n, ctr, esc)
                filas.append((f'Draw {di} · {len(sub.tris)} triángulos · mat {sub.tri_mat[0]}', imgs))
            lamina(out / f'despiece_{fid}.png', filas, n)


def lamina(dest, filas, n):
    im = Image.new('RGB', (4 * n, len(filas) * (n+18) + 20), (48, 69, 94))
    lapiz = ImageDraw.Draw(im)
    for k, titulo in enumerate(('Frente', 'Perfil', 'Nuca', 'Tres cuartos')):
        lapiz.text((k * n + 6, 3), titulo, fill='white')
    for j, (label, vistas) in enumerate(filas):
        y = 20 + j * (n+18)
        lapiz.text((6, y+1), label, fill=(255, 230, 156))
        for i, vista in enumerate(vistas):
            tex = Image.fromarray(vista)
            im.paste(tex, (i*n, y+18), tex)
    im.save(dest)


def entrega(out):
    """Una lámina: cuatro comparativas auxiliares y hasta dos tomas reales por FID."""
    renders = {}
    for nombre, ids in (('comparativa', APROBADOS), ('comparativa_prioridad', PRIORIDAD),
                        ('comparativa_reparados', REPARADOS), ('comparativa_ajuste', (446,))):
        doc = out / f'cabeza_{nombre}.json'
        if not doc.exists():
            continue
        assert tuple(map(int, json.loads(doc.read_text(encoding='utf-8')))) == ids, doc
        with Image.open(out / f'cabeza_{nombre}.png') as src:
            n = src.width // 4
            for k, fid in enumerate(ids):
                y = 20 + 2*k*(n+18)
                renders[fid] = src.crop((0, y, 4*n, y+2*(n+18))).convert('RGB')
    juegos = {}
    for rev in ('cabeza', 'cabeza_reencuadre', 'cabeza_prioridad', 'cabeza_despiece', 'cabeza_ajuste'):
        p = out / f'juego_{rev}.json'
        if not p.exists():
            continue
        for fid, obs in json.loads(p.read_text(encoding='utf-8')).items():
            if fid not in juegos or obs.get('tecnica') == 'PASS':
                juegos[fid] = obs
    ids = tuple(dict.fromkeys([*APROBADOS, *(fid for fid in PRIORIDAD if str(fid) in juegos)]))
    ancho, alto_fila = 4*n + 32, 2*(n+18) + 240
    im = Image.new('RGB', (ancho, 62 + len(ids)*alto_fila), (29, 42, 57))
    d = ImageDraw.Draw(im)
    d.text((16, 8), 'CaC · revisión de cabeza y pelo nativo', fill='white', font_size=23)
    d.text((16, 37), 'Frente · perfil · nuca · tres cuartos   |   Original arriba / injerto abajo', fill=(175, 207, 232), font_size=13)
    for k, fid in enumerate(ids):
        y = 62 + k*alto_fila
        im.paste(renders[fid], (16, y))
        obs = juegos.get(str(fid), {})
        yy = y+2*(n+18)
        d.text((16, yy+4), 'Capturas rb_a a 0,5×: creador / forma 4  ·  ' + obs.get('tecnica', 'Sin resultado'), fill=(252, 214, 157))
        for i, (cl, nombre) in enumerate((('creador', 'frente'), ('combate', 'i1572_ultima'))):
            if cl not in obs.get('sha256_png', {}):
                continue
            p = Path(obs[cl]) / f'{nombre}.png'
            assert sha256(p.read_bytes()).hexdigest() == obs['sha256_png'][cl], p
            with Image.open(p) as src:
                tile = src.convert('RGB')
            tile.thumbnail((2*n-4, 202), Image.Resampling.LANCZOS)
            im.paste(tile, (16 + i*2*n + (2*n-tile.width)//2, yy+25))
    tmp = out / 'LAMINA_PASADA2.nueva.png'
    im.save(tmp)
    tmp.replace(out / 'LAMINA_PASADA2.png')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('out', type=Path)
    p.add_argument('etiqueta')
    p.add_argument('fids', type=int, nargs='*')
    a = p.parse_args()
    if a.etiqueta in ('comparativa', 'comparativa_prioridad', 'comparativa_reparados', 'comparativa_ajuste'):
        comparativa(a.out, a.fids or APROBADOS, a.etiqueta)
    elif a.etiqueta == 'entrega':
        entrega(a.out)
    elif a.etiqueta == 'despiece':
        despiece(a.out, a.fids)
    else:
        diagnostico(a.out, a.fids or APROBADOS, a.etiqueta)
