"""Puente Taller CaC -> juego. Biblioteca local de modelos ya fabricados, identificada por contenido.

cac_taller20/<clave>.txt   clave = SHA-256 del propio manifiesto
    taller20v1 <anfitrión> <familia> <receta mod20> <nombre>
    <forma> <sha256 del AMB>                                 (0 = base; 1..3 = SSJ de Alisio; 4 = su Kaioken)
cac_taller20/<sha256>.amb  modelo exacto del taller, sin regenerar

El juego no ejecuta el taller: recibe la malla terminada y rechaza cualquier byte distinto.
La biblioteca contiene arte derivado del juego: no se comparte ni viaja en recetas o códigos.

Uso: python taller_puente.py --juego <carpeta> --nombre "Alisio HD" <modelo-NNNN> [<modelo-NNNN de otra forma> ...]
"""
import argparse
import hashlib
import json
import os
import re
import sys
import tempfile
import tomllib
from pathlib import Path

CARPETA = 'cac_taller20'
SELLO = re.compile(r'[0-9a-f]{64}')
VENTANAS = 3261
NEUTRO = (0, 0, 0)


def sha(datos):
    return hashlib.sha256(datos).hexdigest()


def _verificado(ruta, digest):
    try:
        datos = ruta.read_bytes()
    except OSError as exc:
        raise ValueError(f'Falta el modelo del taller {ruta.name}. Vuelve a importarlo') from exc
    if sha(datos) != digest:
        raise ValueError(f'El modelo del taller {ruta.name} ha cambiado. Vuelve a importarlo')
    return datos


def manifiesto(juego, clave):
    if not isinstance(clave, str) or not SELLO.fullmatch(clave):
        raise ValueError('Clave de taller no válida')
    texto = _verificado(Path(juego)/CARPETA/(clave+'.txt'), clave).decode('utf-8')
    cabecera, *filas = texto.splitlines()
    version, host, familia, receta, nombre = cabecera.split(' ')
    formas = {int(k): s for k, s in (f.split(' ') for f in filas)}
    if (version != 'taller20v1' or 0 not in formas or len(formas) != len(filas) or
            not all(0 <= k <= 4 and SELLO.fullmatch(s) for k, s in formas.items())):
        raise ValueError('Manifiesto de taller no compatible')
    return dict(host=int(host), familia=familia, receta=receta, nombre=nombre.replace('_', ' '), formas=formas)


def tintes_de(texto, clave):
    """Descodifica el HSV por zona ligado al manifiesto exacto."""
    if not isinstance(texto, str) or not 1 <= len(texto) <= 512:
        raise ValueError('Tintes del Taller 25: formato no válido')
    sello, separador, ajustes = texto.partition('@')
    if not separador or not SELLO.fullmatch(sello) or sello != clave:
        raise ValueError('Los tintes del Taller 25 pertenecen a otro modelo')
    tintes = {}
    for ajuste in ajustes.split('|'):
        dato = re.fullmatch(r'([a-z][a-z0-9_]{0,23}):([0-9]{1,3}),(-?[0-9]{1,3}),(-?[0-9]{1,3})', ajuste)
        if not dato or dato[1] in tintes or len(tintes) >= 16:
            raise ValueError('Zona de tinte inválida o duplicada')
        h, s, v = map(int, dato.groups()[1:])
        if not (0 <= h <= 360 and -100 <= s <= 100 and -100 <= v <= 100):
            raise ValueError('Tinte del Taller 25 fuera de rango')
        tintes[dato[1]] = {'hsv': [h, s, v]}
    return tintes


def modelo(ficha, juego, forma=0):
    """AMB exacto para esa forma, o None si el taller no la entregó (sigue el montaje modular)."""
    d = manifiesto(juego, ficha['taller20'])
    if (d['host'], d['receta']) != (ficha.get('cuerpo'), ficha.get('mod20')):
        raise ValueError('El modelo del taller pertenece a otro cuerpo o a otras piezas')
    # Los tintes ya están pintados en el AMB. Aceptarlos aquí mostraría un color que no se aplica.
    if any(tuple(c) != NEUTRO for c in (*ficha.get('partes', ()), ficha.get('ojos', NEUTRO), ficha.get('c1', NEUTRO))):
        raise ValueError('El modelo del taller ya lleva sus colores')
    # Nimba v3 parte de la pose de enlace del perfil 2. Con otra postura se deforma.
    if d['host'] == 35 and ficha.get('nimba21') != 2:
        raise ValueError('Nimba del taller requiere el perfil de combate 2')
    tintes = tintes_de(ficha['tintes25'], ficha['taller20']) if 'tintes25' in ficha else {}
    if forma not in d['formas']:
        if tintes:
            raise ValueError('La forma no tiene un modelo del Taller 25 para aplicar estos tintes')
        return None
    s = d['formas'][forma]
    datos = _verificado(Path(juego)/CARPETA/(s+'.amb'), s)
    if tintes:
        import taller25_tintes
        zonas = taller25_tintes.zonas_admitidas(datos)
        if not tintes.keys() <= set(zonas):
            raise ValueError('Alguna zona de tinte no está verificada para esta forma')
        datos, informe = taller25_tintes.aplicar(datos, tintes)
        return datos, informe['sha256']
    return datos, s


def _compatible(datos, ref):
    """Mismo esqueleto y mismas listas de manos y gestos que el anfitrión del juego."""
    import model_render as mr
    a, b = mr.Model(ref), mr.Model(datos)
    # El juego enlaza por nombre: otro traje del mismo luchador (Piccolo 351) trae los mismos huesos en otro orden.
    huesos = lambda m: (len(m.labels), {x: m.labels[p] if p >= 0 else None for x, p in zip(m.labels, m.parent)})
    if huesos(a) != huesos(b) or a.variants() != b.variants():
        raise ValueError('El modelo no conserva el esqueleto o las listas de su anfitrión')
    if not len(b.tris) or not 0 < b.avb.n <= VENTANAS:
        raise ValueError(f'El modelo usa {b.avb.n} ventanas y el tope es {VENTANAS}')


def importar(juego, carpetas, nombre, afs):
    """Comprueba las entregas del taller, las copia y devuelve (clave, ficha). No modifica las entregas."""
    import modular20
    import vista_heroe as vh
    etiqueta = re.sub(r'\s+', '_', nombre.strip())
    if not 0 < len(etiqueta) <= 24 or not etiqueta.replace('_', '').isalnum():
        raise ValueError('El nombre admite hasta 24 letras o números')
    por_modelo = {(s or 'nacar%d' % k[0]): k for k, (s, _) in modular20.REGISTRO.items()}
    formas, identidad = {}, None
    for c in map(Path, carpetas):
        p = json.loads((c/'proyecto.json').read_text('utf-8'))
        info = json.loads((c/'informe.json').read_text('utf-8'))
        if p.get('version') != 3 or p.get('plantilla') not in por_modelo or type(p.get('forma')) is not int:
            raise ValueError(f'{c.name}: proyecto del taller no compatible')
        host, familia = por_modelo[p['plantilla']]
        este = host, familia, modular20.normalizar(p['receta'])
        k = p['forma']
        j = 0 if k == 4 and familia == 'saiyan' else k      # el Kaioken de un saiyan lleva el esqueleto de su base
        if este != (identidad or este) or k in formas:
            raise ValueError(f'{c.name}: las formas deben ser distintas y compartir plantilla y piezas')
        identidad = este
        # Mismas comprobaciones que el montaje del juego: índice, banco, proveedor, receta y forma.
        ficha = dict(cuerpo=host, traje=0, mod20=este[2], _ssj=j)
        _, b, _, _ = modular20.resolver(ficha, juego)
        ref = afs.entry(b['fid'][j] if j else vh.KFID[host][0])
        if sha(ref) != (b['formas'][str(j)] if j else b['origen'][str(host)]):
            raise ValueError(f'{c.name}: el anfitrión del juego no es el validado')
        datos = _verificado(c/'modelo.amb', info.get('amb_sha256'))
        _compatible(datos, ref)
        formas[k] = datos
    if 0 not in formas:
        raise ValueError('Falta la forma base')
    host, familia, receta = identidad
    texto = ''.join([f'taller20v1 {host} {familia} {receta} {etiqueta}\n'] +
                    [f'{k} {sha(d)}\n' for k, d in sorted(formas.items())]).encode('utf-8')
    clave = sha(texto)
    destino = Path(juego)/CARPETA
    destino.mkdir(parents=True, exist_ok=True)
    # El manifiesto va al final: el menú no puede ofrecer un modelo a medio copiar.
    for ruta, datos in [(destino/(sha(d)+'.amb'), d) for d in formas.values()] + [(destino/(clave+'.txt'), texto)]:
        if not ruta.exists() or ruta.read_bytes() != datos:
            tmp = ruta.with_suffix('.tmp')
            tmp.write_bytes(datos)
            os.replace(tmp, ruta)
    ficha = f'cuerpo={host};traje=0;mod20={receta};taller20={clave}'
    if host == 35:
        ficha += ';nimba21=2;donante=35'
    return clave, ficha


def comprobar_juego(juego):
    """El creador por piezas solo existe en la versión US: avisar aquí, no con un modelo que nunca saldría."""
    juego = Path(juego)
    if not (juego/'dbz3.exe').is_file():
        raise ValueError(f'{juego} no es la carpeta del juego: falta dbz3.exe')
    try:
        region = tomllib.loads((juego/'dbz3_user.toml').read_text('utf-8-sig')).get('dbz3_region', 'us')
    except FileNotFoundError:
        region = 'us'
    if region != 'us':
        raise ValueError('El juego está en versión EU. El creador por piezas solo funciona con la versión US: '
                         'cámbiala en el lanzador y vuelve a importar')


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--juego', help='carpeta de dbz3.exe; si falta, se pregunta')
    ap.add_argument('--us')
    ap.add_argument('--nombre', help='nombre en la galería; si falta, se pregunta')
    ap.add_argument('carpetas', nargs='+')
    a = ap.parse_args()
    a.juego = a.juego or input('Carpeta del juego (la que contiene dbz3.exe): ').strip(' "')
    a.nombre = a.nombre or input('Nombre del modelo (hasta 24 letras o números): ').strip()
    comprobar_juego(a.juego)
    import vista_heroe as vh
    with tempfile.TemporaryDirectory(prefix='taller20_') as work:
        clave, ficha = importar(a.juego, a.carpetas, a.nombre, vh.abrir_afs(a.us, work, a.juego))
    print(clave)
    print(ficha + ';nombre=' + a.nombre)
    if ficha.startswith('cuerpo=0;') and ':saiyan:' in ficha and len(manifiesto(a.juego, clave)['formas'].keys() & {1, 2, 3}) < 3:
        print('Aviso: las formas SSJ sin entrega del taller usarán el montaje modular anterior')


if __name__ == '__main__':
    try:
        main()
    except (ValueError, OSError) as e:
        sys.exit(f'No se ha importado: {e}')
