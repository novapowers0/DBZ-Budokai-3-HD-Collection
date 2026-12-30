"""Lectura acotada de modelos y bancos. No renderiza ni cambia archivos."""
from __future__ import annotations

import hashlib
import math
import struct
from dataclasses import dataclass

from kit import lzx_libre


@dataclass(frozen=True)
class Banco:
    resumen: str
    etiquetas: tuple = ()
    huella: str = ""
    aviso: str = ""


def _exigir(condicion, mensaje="tabla incompleta o fuera del archivo"):
    if not condicion:
        raise ValueError(mensaje)


def _nombres(b, inicio, n):
    _exigir(n <= 4096 and inicio + 32 * n <= len(b))
    return tuple(bytes(b[p:p+32]).partition(b"\0")[0].decode("latin1")
                 for p in range(inicio, inicio + 32 * n, 32))


def _modelo(awo, huella):
    # AWG 0 del cuerpo, igual que AwgVertexBuffer y Model._locals.
    n, tabla = struct.unpack_from(">2I", awo, 24)
    _exigir(n and tabla + n * 4 <= len(awo))
    inicio, = struct.unpack_from(">I", awo, tabla)
    g = awo[inicio:]
    _exigir(g[:4] == b"#AWG", "falta el cuerpo #AWG")
    cantidad, ejes = struct.unpack_from(">2I", g, 16)
    _exigir(cantidad and ejes + cantidad * 80 <= len(g), "tabla de huesos vacía o cortada")
    nombres = _nombres(g, 64, cantidad)
    for i, nombre in enumerate(nombres):
        p = ejes + i * 80
        valores = struct.unpack_from(">7f", g, p)
        _exigir(all(map(math.isfinite, valores)), f"hueso {i} con giro o posición no finitos")
        padre, = struct.unpack_from(">I", g, p + 64)
        _exigir(not padre or (ejes <= padre < p and (padre - ejes) % 80 == 0),
                f"padre inválido o posterior en el hueso {i} ({nombre})")
    aviso = "" if all(nombres) and len(set(nombres)) == cantidad else "Revisa las etiquetas vacías o repetidas."
    return Banco(f"{cantidad} huesos", nombres, huella, aviso)


def _clips(b, orden, camara, huella):
    if camara and len(b) < 32:
        return Banco("0 planos", huella=huella, aviso="Cámara sin planos. Comprueba en Studio si es intencional.")
    n, tabla, nb, nombres = struct.unpack_from(orden + "4I", b, 16)
    _exigir(n <= 65536 and tabla + 16 * n <= len(b))
    etiquetas = () if camara else _nombres(b, nombres, nb)
    vistos = {}
    for i in range(n):
        flags, _, _, p = struct.unpack_from(orden + "4I", b, tabla + 16 * i)
        if not p:
            continue
        longitud = 16 if camara else 4 * nb * (3 if flags & 16 else 2)
        _exigir(p + longitud <= len(b), f"pistas fuera del banco en la fila {i}")
        if not camara and p in vistos:
            raise ValueError(f"los clips {vistos[p]} y {i} comparten la tabla de pistas. "
                             "Vuelve a exportar con una tabla independiente por clip")
        vistos[p] = i
    tipo = "planos" if camara else "clips"
    return Banco(f"{n} {tipo}", etiquetas, huella, "" if n else "Banco vacío. Revisa la exportación.")


def inspeccionar(ruta, tipo):
    """Solo el primer ACM corresponde al actor. Los demás pueden ser de la víctima."""
    limite = 32 * 1024 * 1024
    if ruta.stat().st_size > limite:
        return Banco("sin medir", aviso="Supera 32 MiB. Revísalo por separado.")
    with ruta.open("rb") as f:
        datos = f.read(limite + 1)
    if lzx_libre.es_lzx(datos):
        cab = lzx_libre.cabecera(datos)
        _exigir(cab and 0 < cab["total"] <= limite, "cabecera LZX inválida o mayor de 32 MiB")
        if not lzx_libre.disponible():
            return Banco("LZX", aviso="Falta el lector LZX del Kit. Interior sin comprobar.")
        datos = lzx_libre.descomprimir(datos)
    b = memoryview(datos)
    _exigir(len(b) >= 32 and b[:4] == b"#AMB", "se esperaba un archivo #AMB o LZX")
    orden = {b"\x00\x00\x00\x02": ">", b"\x03\x00\x00\x00": "<"}.get(datos[12:16])
    _exigir(orden, "versión #AMB desconocida")
    n, tabla = struct.unpack_from(orden + "2I", b, 16)
    _exigir(0 < n <= 4096 and tabla >= 32 and tabla + 16 * n <= len(b))
    hijos = {}
    fin = tabla + 16 * n
    for i in range(n):
        p, tam = struct.unpack_from(orden + "2I", b, tabla + 16 * i)
        if tam:
            _exigir(p + tam <= len(b), f"entrada {i} cortada")
            hijos.setdefault(datos[p:p+4], b[p:p+tam])
            fin = max(fin, p + tam)
    # El montaje puede rellenar con ceros hasta el límite del bloque.
    huella = hashlib.sha256(b[:fin]).hexdigest()
    if tipo == "modelos":
        if orden == "<":
            return Banco("PS2", huella=huella, aviso="Huesos sin medir hasta la conversión a HD.")
        _exigir(b"#AWO" in hijos, "falta el modelo #AWO")
        return _modelo(hijos[b"#AWO"], huella)
    camara = tipo == "camara"
    firmas = (b"#ACC", b"#AMC") if camara else (b"#ACM", b"#AMM")
    for firma, hijo in hijos.items():
        if firma in firmas:
            return _clips(hijo, orden, camara, huella)
    if not camara and (b"#CSK" in hijos or b"#BSK" in hijos):
        return Banco("solo golpes", huella=huella, aviso="Sin clips propios. Comprueba si comparte los de la base.")
    raise ValueError("falta la cámara #ACC/#AMC" if camara else "falta el banco de animaciones #ACM/#AMM")
