"""Remate de la Genki Dama de base en el CAM privado del CaC US."""
from hashlib import sha256
import struct

HUELLA_CAM = '0f10c0ba42e89166afecd212bdc0a36ecd0f018ccb377cc592c94383f078c3df'
# Dos destinos de ATTACK WIN en la ranura de la cápsula 10.
# Ambos esperan antes de llegar al efecto y antes de decidir si destruir el escenario.
ESPERAS_GANADOR = {0x3F59: bytes.fromhex('08209001'), 0x4695: bytes.fromhex('0820D200')}
ABI_ESPERA = bytes.fromhex('085e7c085b08')
ABI_DANO = bytes.fromhex('085b04081064085c14')
# Mismo remate 1P de 1.000, flags 0x10, que la variante ganadora 0x6471
# del mismo CAM. La introducción, la defensa y el cobro siguen siendo nativos.
REMATE = bytes.fromhex('0810010810100820e803')
SUFIJO = bytes.fromhex('02730212100c0b')
LLAMAR_ESPERA = bytes.fromhex('0130000000000273021210040b')


def aplicar(cam, capsulas):
    if sha256(cam).hexdigest() != HUELLA_CAM:
        raise ValueError('CAM de Genki Dama US distinto del verificado')
    bloques = [(i, o, n) for i, (o, n, _, _) in enumerate(capsulas.amb_children(cam))
               if n and cam[o:o + 4] == b'#SPX']
    if len(bloques) != 1:
        raise ValueError('Se requiere un único SPX')
    indice, offset, tam = bloques[0]
    spx = bytearray(cam[offset:offset + tam])
    base, = struct.unpack_from('<I', spx, 20)
    entrada, = struct.unpack_from('<I', spx, 32)
    if (entrada != 0x37E8 or spx[base:base + len(ABI_ESPERA)] != ABI_ESPERA
            or spx[base + 0xF0:base + 0xF0 + len(ABI_DANO)] != ABI_DANO
            or spx[base + 0x6467:base + 0x6471] != REMATE):
        raise ValueError('ABI de la definitiva de base desconocida')

    destino = len(spx) - base
    for p, literal in ESPERAS_GANADOR.items():
        inicio = base + p - len(literal)
        if spx[inicio:base + p + len(LLAMAR_ESPERA)] != literal + LLAMAR_ESPERA:
            raise ValueError(f'Espera ganadora ausente en {p:#x}')
        struct.pack_into('<I', spx, base + p + 2, destino)

    # Reenvía la duración que recibió la espera. Al volver se aplica el
    # impacto mediante el SPX nativo, después retoma la escena original.
    spx += (b'\x08\x5b\x04' + LLAMAR_ESPERA + REMATE
            + struct.pack('<BBI', 1, 0x30, 0xF0) + SUFIJO + b'\x76')
    return capsulas.amb_rebuild(cam, {indice: bytes(spx)})
