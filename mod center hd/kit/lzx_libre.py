#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""lzx_libre.py - descompresor LZX/XMem libre para los bins del B3 HD, sin XDK.

El runtime del juego ya descomprime estos bins con libmspack (LGPL-2.1,
rexglue-sdk-0.10/thirdparty/libmspack). Esto es lo mismo para Python:
  - lzx_libre.dll (o .so) = libmspack lzxd + un mspack_system en memoria
  - este modulo          = lee el contenedor XMem (0x0FF512EE) y llama a la DLL por ctypes

Formato del contenedor (medido en us/data_cmn.afs, 3603 entradas LZX):
  +0x00  0x0FF512EE (BE)          magia
  +0x04  0x01030000 (BE)          version/plataforma
  +0x10  u32 BE                  ventana LZX (131072 = 2^17 en TODAS las del juego)
  +0x14  u32 BE                  tamano de trozo del compresor (524288 en el juego)
  +0x18  u64 BE                  tamano SIN comprimir total
  +0x24  u32 BE                  bytes de flujo comprimido (= tamano - 0x30)
  +0x28  u32 BE                  bytes de salida por bloque (2 MB con /N:2048; =total si 1 bloque)
  +0x30  bloques: u32 BE longitud + tramas:
           trama: u16 BE longitud comprimida
                  o 0xFF + u16 BE salida + u16 BE comprimida (ultima trama parcial)
                  + los bytes comprimidos

Escritura SIN XDK: empaquetar() deja el bin crudo (#AMB) rellenado con ceros. El
cargador del juego solo descomprime si ve la cabecera LZX; si no, copia tal cual
(src/transformaciones.cpp:405-407). El guest reserva ceil(size/0x1000)*0x1000.

Uso:
  python lzx_libre.py info <entrada>
  python lzx_libre.py descomprimir <entrada> <salida>
  python lzx_libre.py empaquetar <bin> <salida> [--slot N]
"""
import ctypes
import os
import struct
import sys

VERSION = '0.1'          # subirla si cambia el formato que se escribe (claves de cache del roster)
MAGIC = b'\x0f\xf5\x12\xee'
TOPE = 512 << 20          # tope de seguridad de salida (el runtime usa 64 MiB en UI)


def be16(b, o=0):
    return (b[o] << 8) | b[o + 1]


def be32(b, o=0):
    return struct.unpack_from('>I', b, o)[0]


def be64(b, o=0):
    return struct.unpack_from('>Q', b, o)[0]


def es_lzx(b):
    return len(b) >= 4 and b[:4] == MAGIC


def cabecera(b):
    """Campos del contenedor, o None si no es XMem."""
    if len(b) < 0x34 or not es_lzx(b):
        return None
    return {
        'magia': '0x%08X' % be32(b, 0),
        'version': '0x%08X' % be32(b, 4),
        'ventana': be32(b, 0x10),
        'trozo_compresor': be32(b, 0x14),
        'total': be64(b, 0x18),
        'flujo_comprimido': be32(b, 0x24),
        'salida_por_bloque': be32(b, 0x28),
        'tramas_bytes': be32(b, 0x2C),
    }


def tramas(b, desde, fin):
    """Concatena las tramas LZX de [desde, fin): es lo que come lzxd (sin cabeceras)."""
    out = bytearray()
    q = desde
    while q + 2 <= fin:
        if b[q] == 0xFF:
            if q + 5 > fin:
                break
            c = be16(b, q + 3)
            q += 5
        else:
            c = be16(b, q)
            q += 2
        if not c or q + c > fin:
            break
        out += b[q:q + c]
        q += c
    return bytes(out)


def bloques(b):
    """[(inicio, fin, salida)] por bloque del contenedor (cada uno es un LZX aparte)."""
    part = be32(b, 0x28)
    total = be64(b, 0x18)
    res = []
    hecho = 0
    p = 0x30
    while p + 4 <= len(b):
        largo = be32(b, p)
        if not largo:
            break
        n = min(part, total - hecho) if part else 0
        res.append((p + 4, p + 4 + largo, n))
        hecho += n
        p += 4 + largo
    return res


_dll = None


def _candidatos():
    here = os.path.dirname(os.path.abspath(__file__))
    hd = os.path.dirname(here)                      # mod center hd/
    raiz = os.path.dirname(hd)
    nombres = ('lzx_libre.so', 'lzx_libre.dll') if sys.platform.startswith('linux') else ('lzx_libre.dll', 'lzx_libre.so')
    dirs = [os.environ.get('DBZ3_LZX_LIBRE_DIR', ''), os.path.join(hd, 'tools'), here, os.path.join(raiz, 'tools'), raiz]
    for d in dirs:
        for n in nombres:
            if d and os.path.isfile(os.path.join(d, n)):
                yield os.path.join(d, n)


def disponible():
    """True si la DLL libre carga (sin XDK). No lanza."""
    try:
        _cargar_dll()
        return True
    except (OSError, RuntimeError):
        return False


def _cargar_dll():
    global _dll
    if _dll is not None:
        return _dll
    if os.environ.get('DBZ3_LZX_LIBRE') and os.path.isfile(os.environ['DBZ3_LZX_LIBRE']):
        candidatos = [os.environ['DBZ3_LZX_LIBRE']]
    else:
        candidatos = list(_candidatos())
    for p in candidatos:
        lib = ctypes.CDLL(p)
        fn = lib.dbz3_lzx_decompress
        fn.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_void_p, ctypes.c_size_t,
                       ctypes.c_uint32, ctypes.c_void_p, ctypes.c_size_t]
        fn.restype = ctypes.c_int
        _dll = fn
        return _dll
    raise RuntimeError('falta lzx_libre.dll/.so (compilala con lzxd.c del SDK: ver PLAN_REEMPLAZO_XDK_LZX)')


def _lzxd(stream, salida, ventana):
    fn = _cargar_dll()
    dst = (ctypes.c_char * len(salida)).from_buffer(salida)
    return fn(stream, len(stream), ctypes.addressof(dst), len(salida), ventana, None, 0)


def descomprimir(b):
    """XMem/LZX -> bytes planos. Si no lleva la magia LZX, devuelve los mismos bytes."""
    if not es_lzx(b):
        return bytes(b)
    h = cabecera(b)
    if h is None:
        raise ValueError('cabecera LZX corta')
    total, ventana = h['total'], h['ventana']
    if not total or total > TOPE:
        raise ValueError('tamano sin comprimir fuera de rango: %d' % total)
    out = bytearray(total)
    hecho = 0
    por_bloque = True
    lista = bloques(b)
    if not lista:
        raise ValueError('sin bloques')
    for inicio, fin, n in lista:
        if not n or hecho + n > total:
            por_bloque = False
            break
        stream = tramas(b, inicio, fin)
        rc = _lzxd(stream, memoryview(out)[hecho:hecho + n], ventana)
        if rc != 0:
            por_bloque = False
            break
        hecho += n
    if por_bloque and hecho == total:
        return bytes(out)
    # Compatibilidad con flujos continuos (una sola ventana LZX para todo).
    entero = b''.join(tramas(b, i, f) for i, f, _ in lista)
    out = bytearray(total)
    if _lzxd(entero, out, ventana) != 0:
        raise ValueError('LZX: no se pudo descomprimir')
    return bytes(out)


# ---------------------------------------------------------------- empaquetar sin XDK
def to_read_de_slot(slot):
    return (slot + 0xFFF) & ~0xFFF


def empaquetar(datos, slot=None):
    """#AMB sin comprimir como override (sin XDK). El cargador del juego solo descomprime
    si ve la cabecera LZX; si no, copia tal cual (src/transformaciones.cpp:407).
    Relleno al to_read que el guest ya aloca (o al propio bin redondeado si es mayor:
    el mid-insert virtual del runtime autoriza entradas mayores)."""
    datos = bytes(datos)
    if es_lzx(datos):
        return datos                     # ya viene comprimido: no se toca
    objetivo = to_read_de_slot(slot) if slot else 0
    objetivo = max(objetivo, to_read_de_slot(len(datos)))
    return datos + b'\x00' * (objetivo - len(datos))


def leer_afs(path, idx):
    """Entrada idx de un AFS (tabla en offset 8, little-endian) - solo lectura."""
    with open(path, 'rb') as f:
        head = f.read(8)
        if head[:3] != b'AFS':
            raise ValueError('no es un AFS: %r' % head[:4])
        n = struct.unpack('<I', head[4:8])[0]
        if idx >= n:
            raise IndexError('entrada %d de %d' % (idx, n))
        f.seek(8 + 8 * idx)
        off, size = struct.unpack('<II', f.read(8))
        f.seek(off)
        return f.read(size)


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    cmd = argv[1]
    if cmd == 'info':
        b = open(argv[2], 'rb').read()
        h = cabecera(b)
        print(h if h else 'no es un contenedor XMem/LZX')
        return 0 if h else 1
    if cmd == 'descomprimir':
        b = open(argv[2], 'rb').read()
        out = descomprimir(b)
        open(argv[3], 'wb').write(out)
        print('OK %d -> %d bytes' % (len(b), len(out)))
        return 0
    if cmd == 'empaquetar':
        datos = open(argv[2], 'rb').read()
        slot = int(argv[argv.index('--slot') + 1]) if '--slot' in argv else None
        out = empaquetar(datos, slot)
        open(argv[3], 'wb').write(out)
        print('OK %d -> %d bytes (sin comprimir)' % (len(datos), len(out)))
        return 0
    print('comando desconocido: %s' % cmd)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv))
