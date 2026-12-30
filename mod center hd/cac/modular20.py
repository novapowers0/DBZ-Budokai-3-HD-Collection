"""Contrato modular v1 de vista y combate. Rutas locales fijas por anfitrión y familia."""
import colorsys
import gzip
import hashlib
import importlib.util
import json
import re
from functools import lru_cache
from pathlib import Path

GRUPOS = ('cabeza', 'pectoral', 'hombros', 'caderas', 'cola', 'botas')
REGISTRO = {
    (0, 'saiyan'): ('saiyan', '48786209194a1f84791c68f2ab730558eef646cfccbb5b63ad42c147283ad3a1'),
    (0, 'humano'): ('humano', '061b753da79ed3cd26295cea31ea7e3d81979e0f884f55cd6c687002152d15fd'),
    (11, 'namek'): ('namek', '93684b9d9d5a19e247cde8d2cc0bc1f9dac774f4096d59019b609cf089e40993'),
    (27, 'freezer'): ('', 'e92b5c1d1a7dd68ae24e58ba3f16cbe180e02f754625839fc3322c4708abc17a'),
    (29, 'androide'): ('androide', '377484718f9073496dd128ab5b34e5532baf211d1917ede5b0926f34cce46663'),
    (34, 'majin'): ('majin', '38b9e19bacb2f7248d54db94f6d8bb99340a5202d7ffb41de3eb15811eee23a9'),
    (35, 'majin'): ('nimba', 'caed46fa2b6b480d0c40dbfa33c74683e884a09f06b08e5d20d2c3ba5ec995c6'),
    (38, 'freezer'): ('', '8e09e5089ad7e6cc534b75ec453c20bd0b5b5812f87b06d96d8d241e5aa67538'),
}
CERO = (0, 0, 0)


def sha(datos):
    return hashlib.sha256(datos).hexdigest()


def normalizar(texto):
    if not isinstance(texto, str) or len(texto) > 272:
        raise ValueError('Código mod20 inválido')
    ids = texto.split(':')
    if ids[:2] == ['1', 'humano'] and len(ids) == 8 and ids[2] not in ('serena35', 'noble36'):
        # Darío v1 de cinco grupos. La cola no existe y queda fija.
        ids.insert(6, 'ninguno')
    if (len(ids) != 9 or ids[0] != '1' or
            not all(re.fullmatch(r'[a-z0-9_-]{1,32}', i) for i in ids[1:])):
        raise ValueError('Código mod20 incompleto')
    return ':'.join(ids)


def receta(texto, banco):
    _, familia, *ids, expresion = normalizar(texto).split(':')
    if familia != banco['familia']:
        raise ValueError('La familia no corresponde al banco')
    piezas = dict(zip(GRUPOS, ids, strict=True))
    for k, valor in dict(piezas, expresion=expresion).items():
        if valor not in banco['grupos'][k]:
            raise ValueError('Falta una pieza de ' + k + ' en ' + familia)
    return dict(version=1, familia=familia, piezas=piezas, expresion=int(expresion))


def rgb(hsv):
    h, s, v = hsv
    if not all(type(x) is int for x in hsv) or not (0 <= h <= 360 and -100 <= s <= 100 and -100 <= v <= 100):
        raise ValueError('Color fuera de rango')
    if not any(hsv):
        return CERO
    color = colorsys.hsv_to_rgb(h % 360 / 360, min(1., .55+s/222), .6+v/250)
    return tuple(int(x*255) for x in color)


def verificar(path, digest, que):
    try:
        datos = path.read_bytes()
    except OSError as exc:
        raise ValueError(f'Falta {que} modular o no se puede leer {path}') from exc
    if sha(datos) != digest:
        raise ValueError(f'{que.capitalize()} modular incompatible {path}')
    return datos


@lru_cache(maxsize=6)
def banco_verificado(datos):
    return json.loads(gzip.decompress(datos))


@lru_cache(maxsize=6)
def proveedor_verificado(script, fuente):
    spec = importlib.util.spec_from_file_location('mod20_' + sha(fuente), script)
    p = importlib.util.module_from_spec(spec)
    exec(compile(fuente, str(script), 'exec'), p.__dict__)
    return p


def cargar(raiz, digest):
    return banco_verificado(verificar(Path(raiz)/'piezas.gz', digest, 'banco'))


def proveedor(script, firma):
    return proveedor_verificado(script, verificar(script, firma, 'proveedor'))


def resolver(ficha, juego):
    if 'nimba21' in ficha:
        import nimba_editor21
        nimba_editor21.validar(ficha)
    j = ficha.get('cuerpo')
    codigo = normalizar(ficha.get('mod20'))
    familia = codigo.split(':')[1]
    if (type(j) is not int or (j, familia) not in REGISTRO or type(ficha.get('traje', 0)) is not int
            or ficha.get('traje', 0) != 0 or ficha.get('modelo_eu') or ficha.get('cac100')
            or any(re.fullmatch(r'forma[1-7]', k) for k in ficha)):
        raise ValueError(f'Modelo modular no disponible para cuerpo {j}, {familia}. Se requiere US, traje 0')
    sub, sello = REGISTRO[j, familia]
    estilo = None
    sello_local = sello
    if familia == 'humano':
        import rostros26
        estilo = rostros26.estilo(codigo)
        if estilo is not None:
            rostros26.validar(ficha)
            sello_local = rostros26.ESTILOS[estilo][0]
    if ficha.get('banco20', sello_local) != sello_local:
        raise ValueError(f'Falta el proveedor o cambió el catálogo de {familia} ({j}). Reabrir el editor')
    raiz = Path(juego) / 'res' / 'heroe' / 'mod20' / sub
    script = Path(__file__).resolve().parent / sub / 'proveedor20.py'
    indice = verificar(raiz/f'{j}.txt', sello, 'índice')
    version, host, raza, digest, firma = indice.splitlines()[0].decode().split()
    if (version, host, raza) != ('mod20v1', str(j), familia):
        raise ValueError('Índice modular no compatible')
    # Se vuelven a leer los tres archivos incluso cuando el proceso ya montó una receta.
    b = cargar(raiz, digest)
    if estilo is not None:
        r = dict(version=1, familia=familia, estilo=estilo,
                 piezas=dict(zip(GRUPOS, codigo.split(':')[2:-1], strict=True)), expresion=0)
    else:
        r = receta(codigo, b)
    p = proveedor(script, firma)
    forma = ficha.get('_ssj', 0)
    if type(forma) is not int or forma not in (range(4) if familia == 'saiyan' else (0,)):
        raise ValueError('Forma no suministrada por el proveedor')
    if familia == 'androide':
        p.ficha_valida(ficha)
        if (any(re.fullmatch(r'estallido[1-7]', k) for k in ficha) or
                any(ficha.get(k) for k in ('ssj', 'formas_de', 'formas_donante', 'absorciones_nativas',
                                           'transformacion', 'marea20', 'iw', 'xv2', 'origen_fuente'))):
            raise ValueError('Lince sólo admite la forma base de B3 US')
    return r, b, p, forma


def montar(amb, ficha, juego, *, edicion_nimba=None):
    import model_render as mr
    r, b, p, forma = resolver(ficha, juego)
    j = ficha['cuerpo']
    familia = r['familia']
    if edicion_nimba is not None and (j != 35 or 'nimba21' not in ficha):
        raise ValueError('Esta edición de taller solo admite a Nimba con postura de combate')
    origen = b['formas'][str(forma)] if forma else b['origen'][str(j)]
    if sha(amb) != origen:
        raise ValueError('Anfitrión o forma distintos de los validados')
    if 'estilo' in r:
        import rostros26
        datos = rostros26.montar(amb, juego, r['estilo'])
        m = mr.Model(datos)
        if not len(m.tris) or not 0 < m.avb.n <= 3261:
            raise ValueError('Estilo humano sin malla válida o por encima del presupuesto')
        return datos, {'modelo_b3_sha256': sha(datos), 'mod20': r,
                       'piezas_b3': {'originales': {'ventanas': {'total': m.avb.n}}}}
    if 'tintes25' in ficha and 'taller20' not in ficha:
        raise ValueError('Tintes del Taller 25 sin modelo firmado')
    if 'taller20' in ficha:
        import taller_puente
        taller = taller_puente.modelo(ficha, juego, ficha.get('_taller', forma))
        if taller is not None:
            data, digest = taller
            n = mr.Model(data).avb.n
            if not 0 < n <= taller_puente.VENTANAS:
                raise ValueError('Modelo del taller por encima del presupuesto')
            return data, {'modelo_b3_sha256': digest, 'mod20': r,
                          'piezas_b3': {'originales': {'ventanas': {'total': n}, 'taller20': ficha['taller20']}}}
    partes = ficha.get('partes', [])
    if len(partes) not in (0, 4, 6):
        raise ValueError('Se requieren cuatro tintes de prenda')
    colores = [rgb(c) for c in partes[:4]] if partes else [CERO]*4
    iris = rgb(ficha.get('ojos', CERO))
    pelo = rgb(ficha.get('c1', CERO))
    if familia == 'humano':
        data, report = p.armar(amb, r, colores, iris, pelo)
    elif familia == 'saiyan':
        data, report = p.armar(amb, r, forma, colores, iris, pelo)
    elif familia == 'androide':
        data, report = p.armar(amb, r, b)
    elif j == 35:
        for i, (k, vacia) in enumerate(zip(('pectoral', 'caderas', 'hombros', 'botas'),
                                           ('sin', 'corto', 'sin', 'libre'))):
            if r['piezas'][k] == vacia:
                colores[i] = CERO
        if 'nimba21' in ficha:
            import nimba_editor21
            data, report = nimba_editor21.montar(amb, ficha, r, p, iris, colores, juego,
                                                edicion=edicion_nimba)
        else:
            data, report = p.armar(amb, r, p.ojos_banco(b, r, iris), colores)
    elif familia == 'namek':
        data, report = p.montaje(mr.Model(amb), r, b)
    elif j == 34:
        data, report = p.armar(amb, r, b, colores)
    elif familia == 'freezer':
        ids = r['piezas']
        head = b['caras'][ids['cabeza']+':'+str(r['expresion'])]
        body = p.cuerpo(ids, b)
        mapas = p.pintar(ids, colores)
        data, report = p.montar(mr.Model(amb), {'mapas': mapas, 'partes': colores}, b,
                                {'cabeza': 3300, 'cuerpo': 3340}, head, body)
    else:
        raise ValueError('No existe un montaje para ' + familia)
    m = mr.Model(data)
    if report['ventanas']['total'] > 3261 or m.avb.n > 3261 or not len(m.tris):
        raise ValueError('Montaje modular sin malla válida o por encima del presupuesto')
    return data, {'modelo_b3_sha256': sha(data), 'mod20': r, 'piezas_b3': {'originales': report}}


def formas(afs, fid, ficha, juego, resumen, estilos):
    r, b, _, forma = resolver(ficha, juego)
    if forma or sha(afs.entry(fid)) != b['origen'][str(ficha['cuerpo'])]:
        raise ValueError('La lista de formas requiere el anfitrión base')
    if r['familia'] != 'saiyan':
        return []
    indices = estilos.get(int(ficha.get('donante', 0)), ())
    out = []
    formas_taller = None
    if 'tintes25' in ficha:
        import taller_puente
        formas_taller = taller_puente.manifiesto(juego, ficha['taller20'])['formas']
    for k in range(1, min(int(ficha.get('ssj', 3)), 3, len(indices)-1)+1):
        if formas_taller is not None and k not in formas_taller:
            continue
        datos, info = montar(afs.entry(b['fid'][k]), dict(ficha, _ssj=k), juego)
        out.append((datos, indices[k]))
        resumen.setdefault('montaje_formas', {})[indices[k]] = info
    if out and 1 not in indices and 'taller20' in ficha:      # hueco del Kaioken de Goku: sin modelo propio, el juego sigue con la base
        import taller_puente
        if 4 in taller_puente.manifiesto(juego, ficha['taller20'])['formas']:
            datos, info = montar(afs.entry(fid), dict(ficha, _taller=4), juego)
            out.insert(0, (datos, 1))
            resumen['montaje_formas'][1] = info
    return out
