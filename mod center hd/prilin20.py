"""Monta la técnica opcional de Prilin dentro del mismo catálogo que el resto de mods."""
import hashlib
from pathlib import Path
import tomllib

import capsulas

MOD = 'prilin20'
ID = 934
ARCHIVOS = {
    5102: ('modelo.bin', '03a6aaa49dc155c2ff8c5d7d2a4c68492dfdd7b847daf69337f3ba0eecb76540'),
    5103: ('krilin.bin', 'd05063ea91e64db809df25eb11bde58669f6e5c614314fd5b19738d9bac2b110'),
    5104: ('piccolo.bin', 'dc1446c385d2276c482008ab187d45d04e387d901876da9e443d256d8c825047'),
}


def exigir(ok, motivo):
    if not ok:
        raise ValueError(f'Prilin: {motivo}. Desactiva el paquete o revisa sus archivos.')


def preparar(mods, desactivado):
    carpeta = Path(mods) / MOD
    manifiesto = carpeta / 'prilin.toml'
    if not manifiesto.is_file() or desactivado(mods, MOD):
        return None
    exigir(tomllib.loads(manifiesto.read_text('utf-8-sig')) == {'version': 1}, 'ficha incompatible')
    contenido = {}
    for fid, (nombre, sha) in ARCHIVOS.items():
        fichero = carpeta / nombre
        exigir(fichero.is_file() and fichero.stat().st_size <= 2 * 1024**2, 'falta ' + nombre)
        contenido[fid] = fichero.read_bytes()
        exigir(hashlib.sha256(contenido[fid]).hexdigest() == sha, 'edición distinta de ' + nombre)
    reservadas = set()
    for otro in Path(mods).iterdir():
        if otro.name == '_roster' or not otro.is_dir() or desactivado(mods, otro.name):
            continue
        reservadas.update(ocupadas(otro))
    return contenido, reservadas


def ocupadas(carpeta):
    # Las entradas de escenario de B2 e IW y sus miniaturas están por debajo de
    # 5200. Pueden generarse después de que se monte el catálogo en el primer inicio.
    for region in ('us', 'eu'):
        afs = Path(carpeta) / region / 'data_cmn.afs'
        if afs.is_dir():
            for archivo in afs.iterdir():
                n = archivo.name
                if n.isascii() and n.isdecimal() and 5200 <= int(n) <= 8191:
                    yield int(n)


def reservar(usadas):
    for base in range(5200, 8190):
        if not any(n in usadas for n in range(base, base+3)):
            return base
    exigir(False, 'no hay tres entradas consecutivas disponibles')


def huella(anterior, reservadas):
    # Se han comprobado las tres huellas de esta versión antes de consultar la caché.
    clave = anterior + str(sorted(reservadas))
    return hashlib.sha256(clave.encode('ascii') + Path(__file__).read_bytes()).hexdigest()


def montar(danza, salida, caps, ids, plantilla, lineas, futuras=()):
    """Antes de finish, para conservar los nombres de las demás cápsulas en todos los idiomas."""
    catalogo = tomllib.loads('\n'.join(lineas))
    exigir(all(p.get('id') != 68 for p in catalogo.get('personaje', [])), 'plaza temporal 68 ocupada')
    exigir(ID not in caps.usadas and ID not in caps.fijas.values() and ID not in capsulas.UNIFICADAS
           and caps.next_id <= ID < caps.limite, 'cápsula 934 ya reservada')
    registro = bytearray(capsulas.make_record(caps.recs[plantilla], [10, 11]))
    registro[8], registro[14], registro[15] = 0x17, 255, 30
    exigir(registro.hex() == '0000000000000c00170000ffff09ff1e000000000100000000000000000000000000000000000000',
           'el registro no coincide con la versión US')
    datos, reservadas = danza
    base = reservar(reservadas.union(ocupadas(salida), futuras))
    destinos = {n: Path(salida) / 'us' / 'data_cmn.afs' / str(base+i) for i, n in enumerate(ARCHIVOS)}
    for n, d in destinos.items():
        exigir(not d.exists(), f'entrada {n} del catálogo ocupada')
    rotulo = capsulas.render_name('Fusion <Prilin>')
    caps.dispersas.add(ID)
    caps._names[ID] = rotulo
    for actor in (10, 11):
        caps._owner_banks.setdefault(ids[actor]['bank'], {})[ID] = rotulo
    for n, d in destinos.items():
        d.mkdir(parents=True)
        with (d / 'geom.bin').open('xb') as f:
            f.write(datos[n])
    # Es un registro disperso. No crea los centenares de entradas vacías hasta 934.
    lineas.extend(['[[capsula]]', f'id = {ID}', f'registro = "{registro.hex()}"',
                   'prilin20 = true', f'prilin_base = {base}', ''])
