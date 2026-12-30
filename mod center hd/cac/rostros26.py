"""Mallas y pintura propias de Serena 35 y Noble 36 sobre el anfitrión humano US."""
import gzip
import io
import struct
from functools import lru_cache
from hashlib import sha256
from pathlib import Path


ANFITRION = '38b9c4a8214955b4bff9ee2168e09d042818b3241246e7fc58ac4d26dd13240e'
MAGIA = b'R26\x01'
MAX_PAQUETE = 512 * 1024
MAX_MODELO = 2_097_152
ESTILOS = {
    'serena35': ('da64e1f28b233fa83efd0d15e84b080b2b9f9fe0fa693d5eb15595830a820be3', '9b51e05c7c721c4a0acb27f453a621179d00c8176de5bd028916671f5204e57e'),
    'noble36': ('bd1e8915b403a8a1c0d3d88f7cdcad3339daf276a82bc7cd2befc9dcdb7f3ae5', 'ca431a52b423f8723cb9e2cd8349291ce6c5e504c441a00e6f50223bea52cd72'),
}
BASE = 'ninguno:ninguno:ninguno:ninguno:ninguno:0'
NEUTRO = (0, 0, 0)


def estilo(codigo):
    if not isinstance(codigo, str):
        return None
    ids = codigo.split(':')
    if ids[:2] == ['1', 'humano'] and len(ids) == 9 and ids[2] in ESTILOS:
        if ':'.join(ids[3:]) != BASE:
            raise ValueError('Este estilo humano requiere su pareja de cara y pelo y su propio cuerpo')
        return ids[2]
    return None


def validar(ficha):
    campos = ('taller20', 'cac100', 'nimba21', 'xv2', 'iw', 'marea20', 'origen_fuente')
    if (ficha.get('cuerpo') != 0 or ficha.get('traje', 0) != 0 or ficha.get('modelo_eu')
            or any(k in ficha for k in campos)
            or any(ficha.get(k) for k in ('_ssj', '_taller', 'forma', 'ssj', 'formas_de',
                                          'formas_donante', 'absorciones_nativas', 'transformacion'))
            or any(k.startswith('estallido') or k.startswith('forma') and k[5:].isdigit() for k in ficha)):
        raise ValueError('Estilo humano propio incompatible con este cuerpo, región o forma')
    partes = ficha.get('partes', ())
    colores = (*partes, ficha.get('ojos', NEUTRO), ficha.get('c1', NEUTRO))
    if len(partes) not in (0, 4) or any(tuple(c) != NEUTRO for c in colores):
        raise ValueError('El estilo trae sus colores. Usa los tintes por zona de Vestuario')


def paquete(juego, nombre):
    ruta = Path(juego) / 'res' / 'heroe' / 'mod20' / 'humano' / (nombre + '.gz')
    try:
        with ruta.open('rb') as f:
            paquete = f.read(MAX_PAQUETE + 1)
    except OSError as exc:
        raise ValueError('Faltan las piezas del estilo humano ' + nombre) from exc
    if len(paquete) > MAX_PAQUETE or sha256(paquete).hexdigest() != ESTILOS[nombre][0]:
        raise ValueError('Las piezas del estilo humano han cambiado: ' + nombre)
    return paquete


def reconstruir(amb, datos):
    """Carga solo ventanas, índices, ajustes de dibujo y píxeles DXT3."""
    from awg_vertex_buffer import AwgVertexBuffer, WINDOW
    from b3_gateway import DrawTable, set32
    from texture_upscale_b3 import DDS_HEADER, parse_azt_full, patch_descriptor, validate_amb

    lector = io.BytesIO(datos)

    def leer(n):
        b = lector.read(n)
        if len(b) != n:
            raise ValueError('Piezas del estilo truncadas')
        return b

    def campos(fmt):
        return struct.unpack('>' + fmt, leer(struct.calcsize('>' + fmt)))

    if leer(len(MAGIA)) != MAGIA:
        raise ValueError('Formato de estilo humano desconocido')
    awg = AwgVertexBuffer._parse(amb)
    for i in range(awg.n_awg):
        a = AwgVertexBuffer._parse(amb, awg=i)
        n, ni, nd, nm = campos('4H')
        if not a.n <= n <= 3261 or not a.n_ib <= ni <= 32768:
            raise ValueError('Ventanas o índices fuera del presupuesto')
        if (n, ni) != (a.n, a.n_ib):
            a = a.grow(n, ni)
        if a.n_ib != ni:
            raise ValueError('Índices del estilo desalineados')
        tabla = DrawTable(a)
        if nd > len(tabla.draws) or nm > tabla.n_mat:
            raise ValueError('Tabla de estilo demasiado grande')
        a.data[a.vb0:a.ib_abs] = leer(n * WINDOW)
        a.data[a.ib_abs:a.ib_abs + 2 * ni] = leer(2 * ni)
        for _ in range(nd):
            fila, inicio, cuenta, primero, cantidad = campos('H4I')
            tabla.set_range(tabla.draws[fila], inicio, cuenta, primero, cantidad)
        for _ in range(nm):
            fila, tex, rampa, f1, f2 = campos('H4I')
            if fila >= tabla.n_mat:
                raise ValueError('Material del estilo fuera de la tabla')
            tabla.set_material(fila, tex=tex, ramp=rampa, flags=(f1, f2))
        amb = bytes(a.data)

    info = parse_azt_full(amb)
    azt = info['azt']
    inicio = info['azt_abs']
    bloque = validate_amb(amb, inicio, len(azt))
    nuevo = bytearray(azt[:info['first_data']])
    for t in info['texs']:
        w, h = campos('2H')
        if not (8 <= w <= 512 and 8 <= h <= 512):
            raise ValueError('Lámina del estilo fuera del presupuesto')
        cab = bytearray(azt[t['data_off']:t['data_off'] + DDS_HEADER])
        struct.pack_into('<III', cab, 12, h, w, w * h)
        d = t['desc_off']
        nuevo[d:d + 48] = patch_descriptor(azt[d:d + 48], w, h, len(nuevo))
        nuevo.extend(cab)
        nuevo.extend(leer(w * h))
    if lector.read(1):
        raise ValueError('Datos sobrantes en las piezas del estilo')
    resultado = bytearray(amb[:inicio])
    set32(resultado, bloque['entry_off'] + 4, len(nuevo))
    resultado.extend(nuevo)
    return bytes(resultado)


@lru_cache(maxsize=2)
def _montaje(amb, paquete, huella):
    with gzip.GzipFile(fileobj=io.BytesIO(paquete)) as f:
        datos = f.read(MAX_MODELO + 1)
    if len(datos) > MAX_MODELO:
        raise ValueError('Piezas del estilo por encima del presupuesto')
    resultado = reconstruir(amb, datos)
    if len(resultado) > MAX_MODELO or sha256(resultado).hexdigest() != huella:
        raise ValueError('El estilo humano montado no coincide con el original del taller')
    return resultado


def montar(amb, juego, nombre):
    if sha256(amb).hexdigest() != ANFITRION:
        raise ValueError('El estilo humano requiere el anfitrión 264 validado de B3 US')
    return _montaje(amb, paquete(juego, nombre), ESTILOS[nombre][1])
