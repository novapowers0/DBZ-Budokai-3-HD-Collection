"""Comprobación de los dos primeros planos medidos con la sonda de combate."""
from __future__ import annotations

import hashlib
from pathlib import Path
import struct


# Longitudes del banco y los focos, y SHA-256 de las dos versiones verificadas.
# Las coordenadas de las manos dependen del personaje. No extrapolar por nombre.
_PLANOS = {
    (213872, 1247): (
        "1f9e54c746b9af1a8dffe76669b31c01aca3af33f9de6a8738a2e9d7da566e55",
        "560f290a1ca1d2689f16eb075a6755040615dcee180fe5b36a15452a138dfbef",
        "2d1887450e0a16375b5e8edff3b14d213b01d8a9bf939689cdedc3aad0f8160c",
    ),
    (191344, 1246): (
        "bb114e5c096f1c4dccdfe3a8f0c8aa867345e45856c3b39f85e8acf48369ebe6",
        "03b7c30d2731ea3de76fc58826a9e2edcb68b16a3e0a55a304ec26c1d0ce0037",
        "e7a8cb3e70f70d7bf2c9d15758d6066fb27e710729eb4e11c02f3f6c430de2ab",
    ),
}
_PLANO = struct.Struct("<I8f")


def _banco(carpeta):
    d = Path(carpeta) / "moveset"
    banco, focos = d / "heroes.sdb", d / "xml_focos.bin"
    if not banco.is_file() or not focos.is_file():
        return None
    limites = (banco.stat().st_size, focos.stat().st_size)
    firmas = _PLANOS.get(limites)
    if not firmas:
        return None
    with focos.open("rb") as f:
        if hashlib.sha256(f.read(limites[1] + 1)).hexdigest() != firmas[1]:
            return None
    with banco.open("rb") as f:
        datos = f.read(limites[0] + 1)
    firma = hashlib.sha256(datos).hexdigest()
    if firma not in (firmas[0], firmas[2]):
        return None
    return datos, firma == firmas[2], firmas[2]


def encuadre_corregido(carpeta):
    """True si está ajustado, False si se ha reproducido el corte, None en otros bancos."""
    lectura = _banco(carpeta)
    return lectura[1] if lectura else None


def _ajustar(datos):
    n, = struct.unpack_from("<I", datos, 24)
    if n < 540 or n * _PLANO.size > len(datos):
        raise ValueError("Duración de la cámara inesperada")
    copia = bytearray(datos)
    for i in range(455, 540):
        base = len(datos) - (n - i) * _PLANO.size
        cuadro, _, y, _, _, objetivo, _, _, _ = _PLANO.unpack_from(datos, base)
        if cuadro != i:
            raise ValueError("Orden de planos inesperado")
        # Desplazar a la vez el ojo y el objetivo conserva la inclinación y la distancia.
        struct.pack_into("<f", copia, base + 8, y - objetivo + .15)
        struct.pack_into("<f", copia, base + 20, .15)
    return bytes(copia)


def guardar_copia(carpeta, salida):
    lectura = _banco(carpeta)
    if not lectura or lectura[1]:
        raise ValueError("La escena cambió o ya está ajustada. Vuelve a revisar el personaje.")
    nuevo = _ajustar(lectura[0])
    if hashlib.sha256(nuevo).hexdigest() != lectura[2]:
        raise ValueError("El ajuste no coincide con la versión probada en combate.")
    destino = Path(salida)
    if destino.suffix.lower() != ".sdb" or ":" in destino.name:
        raise ValueError("Elige un nombre de archivo con extensión .sdb.")
    with destino.open("xb") as f:
        f.write(nuevo)
