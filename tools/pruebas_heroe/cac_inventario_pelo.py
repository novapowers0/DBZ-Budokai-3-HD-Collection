"""Censo de candidatos CaC: cruza el roster y el catálogo con los modelos del AFS.

No exporta arte. Una selección automática es una pista, no aprobación visual.
"""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import struct
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / 'mod center hd' / 'cac'), str(ROOT / 'mod center hd'), str(ROOT / 'awo_tools')]
import numpy as np
import vista_heroe as vh
from injertar_pelo import triangulos_por_draw


def modelos_amb(data):
    """Abre los hijos AWO/AZT declarados, sin buscar firmas dentro de texturas."""
    if data[:4] != b'#AMB':
        raise ValueError('no es un contenedor AMB')
    n, tabla = struct.unpack_from('>II', data, 0x10)
    if tabla < 0x20 or tabla + n * 16 > len(data):
        raise ValueError('tabla AMB fuera de rango')
    hijos = defaultdict(list)
    for i in range(n):
        off, size = struct.unpack_from('>II', data, tabla + i * 16)
        if off >= tabla + n * 16 and size >= 4 and off + size <= len(data):
            hijos[data[off:off + 4]].append((off, data[off:off + size]))
    for off, awo in hijos[b'#AWO']:
        if off == 0x40 and len(hijos[b'#AZT']) == 1:
            yield data, hijos[b'#AZT'][0][0]
            continue
        awg = struct.unpack_from('>I', awo, struct.unpack_from('>I', awo, 0x1c)[0])[0]
        if awo[awg:awg + 4] != b'#AWG':
            raise ValueError('referencia de AWG inválida')
        ntex, = struct.unpack_from('>I', awo, awg + 0x18)
        atlas = [(o, a) for o, a in hijos[b'#AZT'] if struct.unpack_from('>I', a, 0x10)[0] == ntex]
        if not atlas:
            raise ValueError(f'AWO {off:#x} sin atlas hermano de {ntex} texturas')
        for o, azt in atlas:
            donde = (64 + len(awo) + 15) & ~15
            cab = struct.pack('>4s15I', b'#AMB', 32, 0, 2, 2, 32, 64, 0,
                              64, len(awo), 1, 0, donde, len(azt), 2, 0)
            yield cab + awo + bytes(donde - 64 - len(awo)) + azt, o


def inspeccionar(data, fid):
    alternativas = []
    for modelo, o in modelos_amb(data):
        m = vh.mr.Model(modelo)
        td = triangulos_por_draw(m)
        if len(td) != len(m.tris):
            raise ValueError('mapa de draws no coincide con triángulos')
        P, _ = m.posed()
        z = np.asarray(vh.zonas_ficha(m, m.posed(vh.pose_de(m))[0], pelo_color=True))
        i = np.flatnonzero(z == 'pelo')
        j = vh._seleccion_pelo_b3(m, fid, vh._zonas_pieza_b3(m))
        por_draw = Counter(td[k][0] for k in i)
        tot = Counter(d for d, _ in td)
        obs = dict(atlas_offset=o, ventanas=len(m.pos), triangulos_awg0=len(td), triangulos=len(i),
                   triangulos_capa=len(j), compartidos=len(np.intersect1d(i, j)),
                   draws=[dict(draw=d, label=m.table.draws[d]['label'], pelo=n, total=tot[d])
                          for d, n in sorted(por_draw.items())],
                   huesos=sorted({m.labels[m.vbone[v]] for v in m.tris[i].flatten()}))
        if len(i):
            head = m.bone('HEAD')
            puntos = P[m.tris[i]]
            if head is not None:
                inv = np.linalg.inv(m.worlds()[head]); puntos = puntos @ inv[:3, :3].T + inv[:3, 3]
            tris = sorted(tuple(sorted(tuple(v) for v in t)) for t in np.round(puntos, 4))
            obs['firma_geometria'] = hashlib.sha256(repr(tris).encode()).hexdigest()
        alternativas.append(obs)
    if not alternativas:
        raise ValueError('AMB sin hijo AWO directo')
    a = alternativas[0]
    if len(alternativas) == 1:
        return a
    comunes = {k: val for k, val in a.items() if all(b.get(k) == val for b in alternativas[1:])}
    return dict(comunes, alternativas_atlas=alternativas)


def inventario(us, salida, corpus=None):
    fichas = defaultdict(list)
    for cid, dato in vh.rb.IDS.items():
        per = int(dato.get('models_per_costume') or 1)
        for idx, fid in enumerate(dato['models']):
            fichas[fid].append(dict(cuerpo=cid, nombre=dato['name'], traje=idx // per, modelo=idx % per))
    nombres = {}
    for ln in (ROOT / 'mod center hd/catalog_b3.cat').read_text(encoding='utf-8-sig').splitlines():
        if ln and not ln.startswith('#'):
            fid, nombre, label, variante, jugable = ln.split('|')
            nombres[int(fid)] = dict(nombre=nombre, label=label, variante=variante, jugable=jugable == '1')
    extras = {} if corpus is None else {r['idx']: r for r in json.loads(corpus.read_text(encoding='utf-8'))
                                        if r['cluster'] == 'model'}

    filas = []
    with tempfile.TemporaryDirectory(prefix='cac_pelo_') as tmp:
        afs = vh.rb.Afs(str(us / 'data_cmn.afs'), tmp)
        with open(afs.path, 'rb') as af:
            sha = hashlib.file_digest(af, 'sha256').hexdigest()
        for fid in sorted(nombres.keys() | fichas.keys() | extras.keys()):
            fila = dict(fid=fid, **nombres.get(fid, {}), roster=fichas[fid])
            if fid in extras:
                fila['corpus'] = {k: extras[fid][k] for k in ('n_awg', 'label', 'magics')}
            filas.append(fila)
            if fid == 0xFFFFFFFF:
                fila['error'] = '0xffffffff: referencia nula en tabla del roster, no es un FID real'
                continue
            if fid in extras and not (fichas[fid] or fid in nombres):
                obs = extras[fid]
                if '#AZT' not in obs['magics']:
                    fila['tipo'] = 'AWO sin atlas propio y sin referencia de personaje'
                    continue
                lab = obs.get('label') or ''
                if not any(k in lab for k in ('BODY', 'HEAD', 'HAIR', 'HEAIR')):
                    fila['tipo'] = 'sin referencia de personaje; objeto/efecto según etiqueta de raíz'
                    continue
            try:
                data = afs.entry(fid)
                fila.update(sha256=hashlib.sha256(data).hexdigest(), **inspeccionar(data, fid))
            except Exception as exc:
                fila['error'] = f'{type(exc).__name__}: {exc}'
    salida.write_text(json.dumps(dict(afs=afs.path, sha256=sha, entradas=len(afs.index), modelos=filas),
                                 ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(f'{len(filas)} FID, {sum(x.get("triangulos", 0) > 0 for x in filas)} candidatos, '
          f'{sum("error" in x for x in filas)} errores')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--us', type=Path, default=ROOT / 'us')
    p.add_argument('--salida', type=Path, required=True)
    p.add_argument('--corpus', type=Path, help='corpus_data_cmn.json obtenido con awo_tools/corpus_scan.py')
    a = p.parse_args()
    inventario(a.us, a.salida, a.corpus)
