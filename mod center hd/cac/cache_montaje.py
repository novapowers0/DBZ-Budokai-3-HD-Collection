"""CAC-13. Caché local acotada para B3. No deserializa objetos Python."""
from functools import lru_cache
from hashlib import sha256
import json
import os
from pathlib import Path
import struct
import sys
import tempfile

from importlib.util import find_spec

MAX = 64 << 20
BASE = Path(__file__).resolve().parent
# Ajustes que solo cambian el COSTE del cálculo de paleta/escritura NPZ, no los
# bytes producidos: no deben invalidar la caché al apagar "montaje rápido" (H-08).
_ENV_RENDIMIENTO = frozenset(('DBZ3_CAC_TEXCOL_RAPIDO', 'DBZ3_CAC_TEXCOL_NPZ_BUFFER',
                              'DBZ3_CAC_SCIPY_PRECARGA'))


@lru_cache(maxsize=256)
def _huella(ruta, tamano, fecha_ns, inodo):
    return sha256(ruta.read_bytes()).digest()


def identidad(afs, ficha, salida=".", juego=None):
    if (ficha.get('_modelo_b3') != 1 or ficha.get('cac100') or ficha.get('pintura17') or
            ficha.get('xv2') or ficha.get('pelo_r17') or ficha.get('_piezas_nuevas') or
            ficha.get('pelo') or ficha.get('ropa') or ficha.get('logo')):
        return None  # Las fuentes externas tienen su propia validación.
    h = sha256(b'B3-HMV1-CAC13/6')
    af = Path(afs.path).resolve()
    h.update(str(af).encode())
    h.update(str(Path(juego or salida).resolve()).encode())
    h.update(repr((sys.version_info[:3], afs.seguro)).encode())
    # La opción de paleta y otros ajustes del usuario no alteran el AMB.
    # afs.seguro ya recoge el modo de validación.
    raiz = Path(juego or salida)
    import tomllib
    try:
        with (raiz / 'dbz3_user.toml').open('rb') as config:
            xv2 = bool(tomllib.load(config).get('dbz3_cac_xv2', False))
    except (OSError, ValueError):
        xv2 = False
    h.update(bytes([xv2]))
    roster = raiz / 'mods/_roster/roster.toml'
    if roster.is_file():
        h.update(sha256(roster.read_bytes()).digest())
    numpy = find_spec('numpy')
    if not numpy or not numpy.origin:
        return None
    h.update(Path(numpy.origin).with_name('version.py').read_bytes())
    archivos = [*BASE.glob('*.py'), *BASE.glob('*.json'), *BASE.glob('*.toml'),
                BASE.parent/'roster_build.py', BASE.parent/'texture_b3.py', BASE.parent/'model_render.py', BASE.parent/'swap_b3.py',
                BASE.parents[1]/'tools/cac3/vista100.py', BASE.parent/'studio/studio_core.py',
                BASE.parent/'tactics_manifest.toml', BASE.parents[1]/'src/cac/ajuste_ropa_b3.py']
    for nombre in ('injertar_ropa', 'injertar_pelo', 'altura',
                   'awg_vertex_buffer', 'skin_slots', 'b3_gateway'):
        archivos.append(BASE.parents[1]/'awo_tools'/(nombre+'.py'))
    for ruta in sorted(archivos):
        if ruta.is_file():
            st = ruta.stat()
            h.update(ruta.name.encode())
            h.update(_huella(ruta, st.st_size, st.st_mtime_ns, st.st_ino))
    for k in sorted(os.environ):
        if k.startswith(('DBZ3_CAC_', 'DBZ3_TEST_CAC', 'DBZ3_MODELO_', 'DBZ3_RECOLOR_', 'DBZ3_XENO2_', 'REX_DBZ3_CAC_')) and k not in _ENV_RENDIMIENTO:
            h.update(repr((k, os.environ[k])).encode())
    return h.hexdigest()


def clave(*args):
    return sha256(json.dumps(args, ensure_ascii=False, sort_keys=True, separators=(',', ':')).encode()).digest()


def _codificar(obj, datos):
    import numpy as np
    if isinstance(obj, np.generic):
        return obj.item()
    if isinstance(obj, (bytes, bytearray, np.ndarray)):
        pos = len(datos)
        if isinstance(obj, np.ndarray):
            if obj.dtype.kind not in 'biuf':
                raise ValueError('Tipo de matriz no compatible')
            datos.extend(obj.tobytes())
            return {'@a': [pos, len(datos), obj.dtype.str, obj.shape]}
        datos.extend(obj)
        return {'@b': [pos, len(datos)]}
    if isinstance(obj, dict):
        return {'@d': [[_codificar(k, datos), _codificar(v, datos)] for k, v in obj.items()]}
    if isinstance(obj, (tuple, set)):
        return {'@t' if isinstance(obj, tuple) else '@s': [_codificar(x, datos) for x in obj]}
    if isinstance(obj, list):
        return [_codificar(x, datos) for x in obj]
    return obj


def _decodificar(obj, datos):
    if isinstance(obj, list):
        return [_decodificar(x, datos) for x in obj]
    if not isinstance(obj, dict):
        return obj
    (tipo, val), = obj.items()
    if tipo == '@d':
        return {_decodificar(k, datos): _decodificar(v, datos) for k, v in val}
    if tipo in ('@s', '@t'):
        return (set if tipo == '@s' else tuple)(_decodificar(x, datos) for x in val)
    a, b = val[:2]
    if not 0 <= a <= b <= len(datos):
        raise ValueError('Referencia fuera del bloque')
    if tipo == '@b':
        return bytes(datos[a:b])
    if tipo != '@a' or val[2] not in ('|b1','|u1','|i1','<i2','<u2','<i4','<u4','<i8','<u8','<f4','<f8'):
        raise ValueError('Matriz no válida')
    import numpy as np
    return np.frombuffer(datos[a:b], val[2]).reshape(val[3]).copy()


class Entrada:
    def __init__(self, afs, grupo, llave):
        self.afs = afs
        self.llave = llave
        if grupo == 'vista':
            # Se conserva la carpeta plana: montaje.py/arneses buscan vista/*.c13.
            self.ruta = afs.carpeta_cache / grupo / ('%03d.c13' % (llave[0] % 64))
        else:
            # Sin cubos de 64/128: un subdirectorio por byte y nombre con la clave
            # completa (las piezas de una ficha ya no se pisan entre sí, H-12).
            hx = llave.hex()
            self.ruta = afs.carpeta_cache / grupo / hx[:2] / (hx + '.c13')

    def leer(self):
        try:
            with self.ruta.open('rb') as inp:
                if inp.read(32) != self.llave:
                    return None
                firma = inp.read(32)
                datos = inp.read(min(MAX + 1, os.fstat(inp.fileno()).st_size))
            digest = sha256(self.llave)
            digest.update(datos)
            if len(datos) > MAX or digest.digest() != firma:
                return None
            n, = struct.unpack_from('<I', datos)
            if not 0 < n <= min(len(datos)-4, 4 << 20):
                return None
            fuentes, esquema = json.loads(datos[4:4+n])
            for i, sello in fuentes:
                if sha256(self.afs.raw(i)).hexdigest() != sello:
                    return None
            item = _decodificar(esquema, memoryview(datos)[4+n:])
            try:
                os.utime(self.ruta, None)
            except OSError:
                pass
            return item
        except (OSError, ValueError, TypeError, IndexError, KeyError, OverflowError, RecursionError, struct.error):
            return None

    def guardar(self, obj, fuentes=None):
        try:
            datos = bytearray()
            esquema = _codificar(obj, datos)
            cab = json.dumps([fuentes or [], esquema], allow_nan=False, separators=(',', ':')).encode()
            if len(cab) > 4 << 20 or len(datos)+len(cab)+4 > MAX:
                return
            bloque = struct.pack('<I', len(cab)) + cab + datos
            self.ruta.parent.mkdir(parents=True, exist_ok=True)
            with tempfile.TemporaryDirectory(dir=self.ruta.parent) as temp:
                tmp = Path(temp)/'datos'
                tmp.write_bytes(self.llave + sha256(self.llave + bloque).digest() + bloque)
                tmp.replace(self.ruta)
        except (OSError, TypeError, ValueError, OverflowError):
            pass  # Sin espacio o sin permisos, el resultado original sigue disponible.


def preparar(afs, ficha, salida, juego=None):
    afs.carpeta_cache = Path(salida)/'cache'/'montaje'
    afs.fuentes_cache = {}
    try:
        afs.revision_cache = identidad(afs, ficha, salida, juego)
    except OSError:
        afs.revision_cache = None


def etapa(afs, grupo, *claves):
    """El AFS y sus dependencias pertenecen siempre a la petición actual."""
    rev = getattr(afs, 'revision_cache', None)
    if rev:
        return Entrada(afs, grupo, clave(rev, grupo, *claves))
    return None


def podar(afs, limite=480 << 20):
    """Sólo entradas C13 regenerables del montaje, por último uso."""
    if not getattr(afs, 'revision_cache', None):
        return
    try:
        archivos = []
        for grupo in ('vista', 'pieza', 'catalogo', 'pre_color', 'pre_vista'):
            base = afs.carpeta_cache / grupo
            for p in base.glob('???.c13' if grupo == 'vista' else '*/*.c13'):
                if not (p.stem.isdigit() if grupo == 'vista' else
                        len(p.stem) == 64 and p.parent.name == p.stem[:2] and
                        all(c in '0123456789abcdef' for c in p.stem)):
                    continue
                st = p.stat()
                archivos.append((st.st_mtime_ns, p, st.st_size))
        total = sum(n for _, _, n in archivos)
        for _, p, n in sorted(archivos):
            if total <= limite:
                break
            p.unlink()
            total -= n
    except OSError:
        pass


def pieza(v, actual, fid, zona, afs, color, host, zonas, dibujos, prendas, ficha):
    revision = getattr(afs, 'revision_cache', None)
    if revision:
        # El tinte por prenda depende de texcol, incluso si el HSV de la parte es cero.
        llave = clave(revision, sha256(actual).hexdigest(), sha256(afs.raw(fid)).hexdigest(),
                      fid, zona, color, list(zonas), ficha.get('cuerpo'), ficha.get('traje'),
                      ficha.get('razas_b3'), ficha.get('_ssj'), bool(prendas), ficha.get('texcol'),
                      ficha.get('partes'), ficha.get('dbz3_cac100_pulido'), ficha.get('dbz3_modelo_sin_limites'))
        cache = Entrada(afs, 'pieza', llave)
        item = cache.leer()
        if item is not None:
            print('CAC-13: pieza reutilizada', fid, zona)
            return item
    item = v._injertar_pieza_b3(actual, fid, zona, afs, color, host, zonas, dibujos, preparar=True, prendas=prendas)
    if revision:
        cache.guardar(item)
    return item


def archivos(dst):
    p = Path(dst)
    return [p, p.with_suffix('.json'), p.with_suffix('.png'), p.with_suffix('.texcol'), Path(dst+'.postura')]


def vista(afs, ficha, fid, args):
    revision = getattr(afs, 'revision_cache', None)
    if not revision:
        return None
    return Entrada(afs, 'vista', clave(revision, ficha, fid, args.forma_vista, args.vista_cac2))


def restaurar(cache, dst):
    datos = cache.leer()
    if (not isinstance(datos, list) or len(datos) != 5 or
            not all(isinstance(x, bytes) for x in datos[:2]) or
            not all(x is None or isinstance(x, bytes) for x in datos[2:]) or   # sin PNG: las del Vestuario
            not datos[0].startswith(b'HMV1') or not datos[1] or datos[2] == b''):
        return False
    for p, bloque in zip(archivos(dst), datos):
        if bloque is not None:
            p.write_bytes(bloque)
    return True


def conservar(cache, dst):
    try:
        datos = [p.read_bytes() if p.is_file() else None for p in archivos(dst)]
        cache.guardar(datos, sorted(cache.afs.fuentes_cache.items()))
        podar(cache.afs)
    except OSError:
        pass


class FuentesNativas:
    """Lector mínimo del AFS sin descompresión. Las entradas de mods van por la ruta completa."""
    def __init__(self, path, seguro, swap):
        self.path = path
        self.seguro = seguro
        self.indice = swap.read_afs_index(str(path))

    def raw(self, n):
        if not 0 <= n < len(self.indice):
            raise IndexError(n)
        pos, size = self.indice[n]
        if not 0 < size <= MAX:
            raise ValueError('Tamaño AFS fuera del límite')
        with self.path.open('rb') as f:
            f.seek(pos)
            return f.read(size)


def temprana(v, argv):
    """Sólo para peticiones de vista nativa. Todo fallo vuelve al montaje normal."""
    import time
    from types import SimpleNamespace
    t0 = time.time()
    try:
        # No aceptar prefijos, acciones combinadas, duplicados ni parámetros de exportación.
        opciones = {}
        it = iter(argv)
        for k in it:
            if k in opciones:
                return False
            if k in ('--vista-cac2','--paleta-rapida'):
                opciones[k] = True
            elif k in ('--clave','--us','--salida','--juego','--ficha-archivo','--forma-vista','--progreso'):
                opciones[k] = next(it)
                if opciones[k].startswith('-'):
                    return False
            else:
                return False
        clave = opciones['--clave']
        salida = opciones['--salida']
        if not v.re.fullmatch(r'[A-Za-z0-9_-]+', clave) or not (Path(salida)/'cache/montaje/vista').is_dir():
            return False
        f = v.leer_ficha(v.ficha_de_archivo(opciones['--ficha-archivo']))
        if 'mod20' in f:
            return False  # validar proveedor y banco aunque haya una vista en disco
        fid = v.KFID[f['cuerpo']][f['traje']]
        if f['traje'] < 0:
            return False
        import recetas
        import swap_b3
        af = (Path(opciones['--us'])/'data_cmn.afs').resolve()
        if not af.is_file() or swap_b3.cmn_problem(str(af)):
            return False
        afs = FuentesNativas(af, recetas.robusto(opciones['--juego']), swap_b3)
        preparar(afs, f, salida, opciones['--juego'])
        args = SimpleNamespace(forma_vista=int(opciones['--forma-vista']) if '--forma-vista' in opciones else None,
                               vista_cac2=bool(opciones.get('--vista-cac2')), salida=salida)
        cache = vista(afs,f,fid,args)
        if not cache or not cache.ruta.is_file():
            return False
        v.PROGRESO = opciones.get('--progreso')
        with tempfile.TemporaryDirectory(prefix='.cac-vista-',dir=salida) as lote:
            nombre = clave+'.malla'
            return v._recuperar_vista(cache,os.path.join(lote,nombre),os.path.join(salida,nombre),t0,salida)
    except (OSError, ValueError, TypeError, IndexError, KeyError, StopIteration, ImportError, struct.error):
        return False
