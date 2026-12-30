"""Finales de la ranura 0 de B3 HD. Edición local y de longitud constante.

No buscar cantidades sueltas ni modificar los golpes previos, el agarre, las
esperas, la reacción del rival o la salida. Los perfiles son comprobaciones
del programa de partida; un guion distinto requiere revisar sus ramas.
"""
import struct

import b3_formato
from b3_formato import kids
from studio.studio_core import spx_tokens


# Cápsula, código inicial, base de cámara -> remates en orden de programa.
# Signo +: rama fuerte, -: defensa. Hay finales alternativos de igual fuerza.
PERFILES = {
    (10, 0x4a0, 12): (1400, -800, 1000, 1000, -600),
    (28, 0x4a0, 0): (1200, 1200, -800, -600),
    (43, 0x480, 5): (1100, -600),
    (49, 0x4a0, 0): (1000, -550),
    (56, 0x480, 0): (900, -500),
    (62, 0x480, 0): (1000, -550),
    (65, 0x480, 0): (-600, 950),
    (95, 0x4a0, 0): (800, -550),
    (102, 0x4a0, 0): (1000, -600),
    (104, 0x4a0, 0): (900, 900, -600),
    (107, 0x490, 0): (850, -500),
    (113, 0x4a0, 0): (700, -300),
    (136, 0x4a0, 0): (1100, 1100, -600),
    (139, 0x490, 2): (900, 900, -650),
    (143, 0x4a0, 2): (1050, -650),
}


def programa(cam):
    partes = [bytes(x) for x, _ in kids(cam, '>') if x[:4] == b'#SPX']
    if len(partes) != 1 or len(partes[0]) < 36:
        raise ValueError('Se requiere un único #SPX completo')
    return partes[0]


def codigo_relativo(spx, fila, inicio):
    """Orden 2A(lado, flags, g[0x5c] + constantes). No inferir saltos.

    El lector lineal puede incluir un condicional antes de los argumentos.
    Comprobar el sufijo exacto para no confundir una carga de g[0x5c]
    usada en otra expresión con un código animable.
    """
    pos = fila[-1][0]
    j = len(fila)-2
    while j >= 0 and fila[j][1] == 'push':
        j -= 1
    if j < 2 or fila[j][1:] != ('pushv', (0x5c, 0x5c)):
        return None
    lado, flags = fila[j-2:j]
    if lado[1] != 'push' or lado[2] not in (0, 1) or flags[1] != 'push':
        return None
    codigo = inicio
    fin = fila[j][0]+3
    for off, _, k in fila[j+1:-1]:
        if off != fin or k > 255 or spx[off:off+2] != b'\x08\x10' or spx[off+3:off+12] != bytes.fromhex('0a010a001201000800'):
            return None
        codigo += k
        fin += 12
    if fin != pos:
        return None
    return dict(offset=pos, lado=lado[2], codigo=codigo, flags=flags[2])


def _finales_28(spx, base, p):
    # G10 == 28 elige entre dos asignaciones a L08 antes de cada remate.
    # Verificar ambos destinos relativos y la carga de L08 en daño(1,0,L08).
    asignar = bytes.fromhex('0a0001004b')
    si, no = p-36, p-18
    if si < base+31:
        raise ValueError('Selector de daño 28 truncado')
    a, b = (struct.unpack_from('<H', spx, pos+2)[0] for pos in (si, no))
    firma = (bytes.fromhex('085c1008101c0a010a001301005100330008000a000130') +
             struct.pack('<I', no-base) + bytes.fromhex('027200020820') +
             struct.pack('<H', a) + asignar + b'\x01\x30' + struct.pack('<I', p-9-base) +
             bytes.fromhex('0270020820') + struct.pack('<H', b) + asignar +
             bytes.fromhex('081001081000085b080130f000000002730212100c0b'))
    if spx[si-31:p+13] != firma:
        raise ValueError('Selector de daño 28 no reconocido en %#x' % p)
    return [dict(offset=si+2, original=a, flags=0), dict(offset=no+2, original=b, flags=0)]


def estudiar(spx):
    llamada = tuple(b3_formato.cine_call(spx) or ())
    if llamada not in PERFILES:
        raise ValueError('Sin perfil comprobado para esta definitiva: %s' % (llamada,))
    stmts, base = spx_tokens(spx)
    raiz = base + struct.unpack_from('<I', spx, 32)[0]
    sub = next((v for fila in stmts for p, op, v in fila if op == 'sub' and raiz <= p < raiz+32), None)
    if not sub or not base < sub < len(spx):
        raise ValueError('No se reconoce la entrada de la ranura 0')
    # La subrutina de daño común escala la cantidad y llama a la orden 4A.
    if not any(op == 'builtin' and v == 0x4a and base+0xf0 <= p < base+0x180
               for fila in stmts for p, op, v in fila):
        raise ValueError('Falta la orden 4A en la rutina de daño')
    finales, movimientos, salidas = [], [], 0
    for fila in stmts:
        p, op, v = fila[-1]
        if p < sub:
            continue
        if op == 'builtin':
            if v == 0x2a:
                orden = codigo_relativo(spx, fila, llamada[1])
                if orden is not None:
                    movimientos.append(orden)
            salidas += int(v == 0x29)
        if op != 'sub' or v != base+0xf0 or len(fila) < 4:
            continue
        lado, flags, dano = fila[-4:-1]
        if llamada[0] == 28:
            finales.extend(_finales_28(spx, base, p))
            continue
        if lado[1:] != ('push', 1) or flags[1] != 'push' or flags[2] not in (0, 16, 32, 48):
            continue
        if dano[1] != 'push' or dano[2] <= 255:
            continue
        # Validar también las instrucciones crudas. El tokenizador del Studio
        # es orientativo: no se le confían los límites de una escritura.
        firma = struct.pack('<3B3B2BH2BI', 8, 16, 1, 8, 16, flags[2], 8, 32, dano[2], 1, 48, 0xf0)
        if dano[0] != p-4 or spx[p-10:p+9] != firma + bytes((2, 0x73, 2)):
            raise ValueError('Llamada de daño no literal en %#x' % p)
        finales.append(dict(offset=p-2, original=dano[2], flags=flags[2]))
    perfil = PERFILES[llamada]
    if [x['original'] for x in finales] != list(map(abs, perfil)):
        raise ValueError('El guion difiere de la plantilla de daño: %s' % finales)
    for f, n in zip(finales, perfil):
        f['rama'] = 'gana' if n > 0 else 'defensa'
    return dict(capsula=llamada[0], inicio=llamada[1], camara=llamada[2], finales=finales,
                 movimientos=movimientos, llamadas_rival=sum(m['lado'] for m in movimientos),
                 llamadas_lanzamiento=salidas)


def ajustar(cam, gana, defensa):
    if type(gana) is not int or type(defensa) is not int or not 1 <= defensa <= gana <= 9999:
        raise ValueError('Daño: se requiere 1 <= defensa <= gana <= 9999')
    spx = programa(cam)
    info = estudiar(spx)
    pos = cam.index(spx)
    if cam.count(spx) != 1:
        raise ValueError('Localización ambigua del programa')
    nuevo = bytearray(cam)
    for f in info['finales']:
        f['nuevo'] = gana if f['rama'] == 'gana' else defensa
        struct.pack_into('<H', nuevo, pos+f['offset'], f['nuevo'])
    # Deshacer en una copia releída: comprobar cantidades y todos los demás bytes.
    copia = bytearray(programa(nuevo))
    for f in info['finales']:
        if struct.unpack_from('<H', copia, f['offset'])[0] != f['nuevo']:
            raise ValueError('El remate no se pudo releer')
        struct.pack_into('<H', copia, f['offset'], f['original'])
    if copia != spx:
        raise ValueError('Cambio fuera de los literales del remate')
    return bytes(nuevo), info
