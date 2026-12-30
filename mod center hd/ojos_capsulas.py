"""Genera franjas para el panel Ability con el arte local del mod."""
import argparse
import csv
import hashlib
import math
from pathlib import Path
import re
import tomllib
import warnings

from PIL import Image, ImageChops, ImageDraw, ImageFilter

LOGICO = (168, 40)
HD = (252, 60)
# Fracción mediana del ancho de franja que ocupan los ojos en la muestra nativa.
OCUPACION_OCULAR = 0.39
BORDE_OJO_HD = 37
BORDE_VISOR_HD = 46
# El sprite cubre 252 × 60. El arte nativo deja 5 px de margen arriba y 4 abajo.
VENTANA = [(0, 5), (247, 5), (220, 55), (0, 55)]
MASCARA = Image.new('L', HD)
ImageDraw.Draw(MASCARA).polygon(VENTANA, fill=255)


def limitar(imagen):
    imagen.putalpha(ImageChops.multiply(imagen.getchannel('A'), MASCARA))
    if not imagen.getchannel('A').getbbox():
        raise ValueError('el marco no contiene dibujo visible')
    return imagen


def abrir(path):
    with Image.open(path) as image:
        if image.format != 'PNG' or max(image.size) > 4096:
            raise ValueError(f'{path}: se esperaba un PNG de hasta 4096 px por lado')
        return image.convert('RGBA')


def recortar(busto, centro, ancho, giro=0, *, borde_inferior=None, visor=False, limpieza=(),
             fila_borde=None, cejas=(), referencia='busto'):
    """El borde inferior es la distancia al eje ocular, perpendicular a este, en px del busto."""
    cx, cy = centro
    if not (all(math.isfinite(v) for v in (cx, cy, ancho, giro))
            and 0 <= cx < busto.width and 0 <= cy < busto.height
            and 0 < ancho <= 2 * busto.width and -90 <= giro <= 90):
        raise ValueError('centro, ancho o giro fuera de rango')
    # Giro positivo si el eje de los ojos desciende hacia la derecha.
    a = math.radians(giro)
    escala = ancho / HD[0]
    u, v = escala * math.cos(a), escala * math.sin(a)
    # Reserva piel bajo el blanco. Un visor alto deja algo menos para conservar su montura.
    destino = fila_borde if fila_borde is not None else (BORDE_VISOR_HD if visor else BORDE_OJO_HD)
    if not math.isfinite(destino):
        raise ValueError('fila de destino no válida')
    borde = 0.042 * ancho if borde_inferior is None else borde_inferior
    if not math.isfinite(borde) or not 0 <= borde <= ancho / 3:
        raise ValueError('borde inferior fuera de rango')
    mx, my = HD[0] / 2, destino - borde / escala

    def en_franja(x, y):
        return (mx + (u * (x - cx) + v * (y - cy)) / escala**2,
                my + (-v * (x - cx) + u * (y - cy)) / escala**2)

    if not VENTANA[0][1] < round(destino) < VENTANA[2][1]:
        warnings.warn(f'{referencia}: el borde inferior del ojo o del visor toca o sale del corte', stacklevel=2)
    for x, y in cejas:
        if not (0 <= x < busto.width and 0 <= y < busto.height):
            raise ValueError('punto de ceja fuera del busto')
        px, py = map(round, en_franja(x, y))
        if not (0 <= px < HD[0] and 2 <= py < HD[1] and MASCARA.getpixel((px, py - 2))
                and MASCARA.getpixel((px, py))):
            warnings.warn(f'{referencia}: una ceja toca el corte o queda a menos de dos filas del borde', stacklevel=2)
            break

    imagen = busto.transform(HD, Image.Transform.AFFINE,
                            (u, -v, cx - u * mx + v * my, v, u, cy - v * mx - u * my),
                            Image.Resampling.BICUBIC)
    if limpieza:
        mascara = Image.new('L', HD)
        dibujo = ImageDraw.Draw(mascara)
        for poligono in limpieza:
            if len(poligono) < 3 or any(not (0 <= x < busto.width and 0 <= y < busto.height)
                                      for x, y in poligono):
                raise ValueError('máscara de limpieza fuera del busto')
            puntos = [en_franja(x, y) for x, y in poligono]
            dibujo.polygon(puntos, fill=255)
        # Quita motas solo dentro de la máscara y conserva la silueta y su alfa.
        alpha = imagen.getchannel('A')
        filtrada = imagen.convert('RGB').filter(ImageFilter.MedianFilter(5)).convert('RGBA')
        imagen.paste(filtrada, mask=mascara)
        imagen.putalpha(alpha)
    return limitar(imagen)


def preparar(ui):
    ui = Path(ui)
    listo = ui / 'ojos.png'
    if listo.is_file():
        imagen = abrir(listo)
        if imagen.size != HD or not imagen.getchannel('A').getbbox():
            raise ValueError(f'{listo}: se esperaba una franja visible de {HD[0]} × {HD[1]} px')
        return limitar(imagen)
    marco = ui / 'ojos.toml'
    if not marco.is_file():
        return None
    with marco.open('rb') as stream:
        return recortar(abrir(ui / 'busto.png'), referencia=marco, **tomllib.load(stream))


def variantes(ui, trajes=True):
    ui = Path(ui)
    if not ui.is_dir():
        return
    for ruta in sorted(ui.iterdir()):
        if not ruta.is_dir():
            continue
        if match := re.fullmatch(r'forma([1-7])', ruta.name):
            yield 0, int(match[1]), ruta
        if trajes and (match := re.fullmatch(r'traje([1-9][0-9]?)', ruta.name)):
            yield int(match[1]), 0, ruta
            for forma in sorted(ruta.iterdir()):
                if forma.is_dir() and (f := re.fullmatch(r'forma([1-7])', forma.name)):
                    yield int(match[1]), int(f[1]), forma


def componer(piezas):
    """Capas del busto, ya tintadas por zona, de atrás hacia delante."""
    if not piezas:
        raise ValueError('faltan capas para el busto')
    base = abrir(piezas[0])
    for pieza in piezas[1:]:
        capa = abrir(pieza)
        if capa.size != base.size:
            raise ValueError(f'{pieza}: las capas deben compartir lienzo')
        base.alpha_composite(capa)
    return base


def lamina(franjas, destino, guias=False):
    columnas = min(3, len(franjas))
    px, py = HD[0] + 8, HD[1] + 24
    hoja = Image.new('RGB', (px * columnas, py * math.ceil(len(franjas) / columnas)), '#211938')
    mascara = Image.new('L', HD)
    poligono = VENTANA
    ImageDraw.Draw(mascara).polygon(poligono, fill=255)
    dibujo = ImageDraw.Draw(hoja)
    for i, (nombre, franja) in enumerate(franjas):
        x, y = (i % columnas) * px + 4, (i // columnas) * py + 4
        panel = Image.new('RGBA', HD, '#ca7629')
        if franja is not None:
            panel.alpha_composite(franja)
        hoja.paste(panel, (x, y), mascara)
        if guias:
            for fila, color in ((BORDE_OJO_HD, '#79e9ef'), (BORDE_VISOR_HD, '#f3bd75')):
                for col in range(0, 224, 8):
                    dibujo.line((x + col, y + fila, x + col + 2, y + fila), fill=color)
        dibujo.text((x, y + HD[1] + 2), nombre, fill='white')
    hoja.save(destino, lossless=True)


def lote(dataset, origen, medidas=None):
    if dataset.suffix.lower() == '.tsv':
        with dataset.open(encoding='utf-8-sig', newline='') as stream:
            for fila in csv.DictReader(stream, delimiter='\t'):
                rel = Path(fila['archivo'])
                busto = origen / rel
                if hashlib.sha256(busto.read_bytes()).hexdigest() != fila['sha256']:
                    raise ValueError(f'{busto}: cambió desde que se midió el marco')
                nombre = '-'.join((rel.parts[0], rel.stem))
                marco = dict(medidas[rel.as_posix()]) if medidas is not None else {}
                ancho_ocular = marco.pop('ancho_ocular_hd', HD[0] * OCUPACION_OCULAR)
                if not 0 < ancho_ocular <= HD[0]:
                    raise ValueError(f'{rel}: ancho ocular HD fuera de rango')
                yield nombre, recortar(abrir(busto), (float(fila['cx']), float(fila['cy'])),
                                       float(fila['ancho']) * HD[0] / ancho_ocular, float(fila['giro']),
                                       visor=fila['referencia'].startswith('visor'), referencia=rel, **marco)
        return
    with dataset.open('rb') as stream:
        entradas = tomllib.load(stream).get('franja', [])
    for fila in entradas:
        busto = abrir(origen / fila['busto']) if 'busto' in fila else componer([origen / p for p in fila['piezas']])
        marco = {k: v for k, v in fila.items() if k not in ('nombre', 'busto', 'piezas')}
        yield fila['nombre'], recortar(busto, referencia=fila['nombre'], **marco)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('lote', type=Path, help='TOML con [[franja]] o TSV de marcos medidos')
    parser.add_argument('salida', type=Path, help='carpeta nueva')
    parser.add_argument('--origen', type=Path, help='base de las rutas a los bustos')
    parser.add_argument('--medidas', type=Path, help='TOML con [marcos] para completar un TSV')
    args = parser.parse_args()
    medidas = None
    if args.medidas:
        if args.lote.suffix.lower() != '.tsv':
            parser.error('--medidas requiere un lote TSV')
        with args.medidas.open('rb') as stream:
            medidas = tomllib.load(stream)['marcos']
    franjas = list(lote(args.lote, args.origen or args.lote.resolve().parent, medidas))
    nombres = [n for n, _ in franjas]
    if not nombres or len(set(nombres)) != len(nombres) or any(
            not re.fullmatch(r'[a-z0-9][a-z0-9_-]*', n) for n in nombres):
        parser.error('se esperan nombres de salida válidos, únicos y al menos uno')
    args.salida.mkdir(parents=True, exist_ok=False)
    for nombre, franja in franjas:
        ui = args.salida / nombre / 'ui'
        ui.mkdir(parents=True)
        franja.save(ui / 'ojos.png')
    lamina(franjas + [('sin busto · fondo neutro', None)], args.salida / 'control.webp')


if __name__ == '__main__':
    main()
