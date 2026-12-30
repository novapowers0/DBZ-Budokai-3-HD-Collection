"""Control local de fuentes de personaje B3, sin montar ni iniciar el juego.

python -B awo_tools/comprobar_anims.py carpeta_del_mod [otra ...] --json informe.json
Admite la carpeta mods completa. 1 = error de estructura, 2 = avisos con
--estricto. Un salto puede ser un corte deliberado: revisar el cuadro indicado.
Fallos repetidos que avisa solo (mods HD): pies_flotando, pies_hundidos y tobillo_girado en las poses de
pie; indice_compartido (una definitiva de varias tallas que se cortaria). --autoprueba comprueba estos dos.
"""
import argparse
from collections import Counter, defaultdict
import json
import math
from pathlib import Path
import struct
import sys
import tomllib

import numpy as np
import altura

# Entrada (lados 1 y 2) y victoria: poses de pie; tambien se mide su apoyo (las de Heroes llegan con otra postura).
POSES_DE_PIE = (0x280, 0x281, 0x2A0)


def validar_esqueleto(skel):
    for i, (name, q, p, padre) in enumerate(skel):
        if not all(map(math.isfinite, (*q, *p))) or abs(math.hypot(*q)-1) > .02:
            raise ValueError(f'{name}: eje no finito o cuaternion de reposo no unitario')
        vistos = {i}
        while padre != -1:
            if not 0 <= padre < len(skel) or padre in vistos:
                raise ValueError(f'{name}: padre {padre} fuera de rango o ciclo')
            vistos.add(padre)
            padre = skel[padre][3]
    if not skel:
        raise ValueError('esqueleto vacio')


def hijos(b):
    if b[:4] != b'#AMB':
        raise ValueError('falta #AMB descomprimido')
    e, tabla = altura.amb_kids(b)
    if not tabla or any(o+s > len(b) for o, s, *_ in tabla):
        raise ValueError('tabla de hijos fuera del contenedor')
    return e, [b[o:o+s] for o, s, *_ in tabla]


def claves(b, e, off, canal):
    n, = struct.unpack_from(e+'I', b, off+8)
    dt = np.dtype([('t', e+('u4' if canal else 'u2')), ('v', e+('f4' if canal else 'u2'), 3)])
    if not n or off+12+n*dt.itemsize > len(b):
        raise ValueError('pista vacia o truncada en %#x' % off)
    a = np.frombuffer(b, dt, n, off+12)
    t, v = a['t'].astype(int), a['v'].astype(float)
    if not np.isfinite(v).all() or np.any(t[1:] < t[:-1]):
        raise ValueError('pista no finita o desordenada en %#x' % off)
    return t, v


def interpolar(par, nf, giro):
    t, v = par
    if giro:
        v = np.unwrap(v, axis=0, period=65536)
    return np.column_stack([np.interp(np.arange(nf), t, col) for col in v.T])


def saltos(v):
    """Angulo fisico entre orientaciones: +/-180 de Euler no es un salto."""
    x, y, z = (v.T * (math.pi/65536))
    a, b, c = np.sin([x, y, z])
    d, f, g = np.cos([x, y, z])
    q = np.array([a*f*g-d*b*c, d*b*g+a*f*c, d*f*c-a*b*g, d*f*g+a*b*c])
    return np.degrees(2*np.arccos(np.minimum(1, abs((q[:, 1:]*q[:, :-1]).sum(0)))))


def banco(anm, skel, base=None, secuencia=(), yo=None):
    e, ks = hijos(anm)
    sk = ks[0]
    if len(ks) == 1 and base is not None:
        e0, reserva = hijos(base)
        if e0 != e:
            raise ValueError('banco heredado de otro formato')
        ks += reserva[1:]
    if sk[:4] not in (b'#CSK', b'#BSK') or len(ks) < 2 or ks[1][:4] not in (b'#ACM', b'#AMM'):
        raise ValueError('sin tabla de codigos o banco propio')
    acm = ks[1]
    n, tabla, nb, nt = struct.unpack_from(e+'4I', acm, 16)
    if not nb or nt+32*nb > len(acm) or tabla+16*n > len(acm):
        raise ValueError('tabla de huesos o de clips fuera de rango')
    nombres = [acm[o:o+32].split(b'\0')[0].decode('latin1') for o in range(nt, nt+32*nb, 32)]
    modelo = {nm for nm, *_ in skel}
    sufijos = {altura.suffix(nm) for nm in modelo}
    # El AMM puede tener alias de otras formas. Preferir la etiqueta exacta del modelo.
    orden = sorted(range(nb), key=lambda i: nombres[i] not in modelo)
    usos = defaultdict(list)
    nc, tab = struct.unpack_from(e+'2I', sk, 16)
    for k in range(nc):
        o, = struct.unpack_from(e+'I', sk, tab+4*k)
        if o:
            a, pool = struct.unpack_from(e+'HH', sk, o)
            if pool == 3:
                if a >= n:
                    raise ValueError(f'codigo {k:#x}: clip {a} fuera de rango ({n})')
                usos[a].append(k)
    avisos, extremos, minimos = [], {}, {}
    largo = altura.leg(skel)
    if not largo or largo <= 0:
        raise ValueError('sin pierna de referencia')
    total, suelo = 0, 0
    for i, cod in usos.items():
        flags, autor, nf, off = struct.unpack_from(e+'4I', acm, tabla+16*i)
        motor = altura.factor_motor(yo, autor) if yo is not None else 1.0
        if not off or not 1 <= nf <= 65536:
            raise ValueError(f'clip {i} vacio o duracion invalida: {nf}')
        total += nf
        def aviso(tipo, hueso, cuadro, valor):
            avisos.append(dict(tipo=tipo, clip=i, codigos=cod, hueso=hueso,
                               cuadro=int(cuadro), valor=round(float(valor), 4)))
        if motor != 1:
            # NATIVO 3.1: el juego multiplica la Y de la cadera por H[yo]/H[autor]; None = ID fuera de la tabla
            aviso('altura_autor', 'WAIST', 0, motor if motor is not None else -1)
        apoyo = any(c in (0, *altura.GROUND_CODES, *POSES_DE_PIE) for c in cod)
        pistas = {}
        per = 3 if flags & 16 else 2
        for j in orden:
            s = altura.suffix(nombres[j])
            ptr = struct.unpack_from(e+str(per)+'I', acm, off+4*per*j)
            for canal, p in enumerate(ptr):
                if not p:
                    continue
                t, v = claves(acm, e, p, canal)
                if s not in sufijos or canal in pistas.get(s, {}):
                    continue
                if canal == 2:
                    if v.min() <= 0 or v.max() > 4:
                        aviso('escala', s, t[np.argmax(abs(v-1))//3], v.flat[np.argmax(abs(v-1))])
                    continue
                # Saltos de un cuadro, incluso tras cruzar una vuelta completa.
                if len(t) > 1:
                    delta = np.diff(v, axis=0)
                    if not canal:
                        delta = (delta+32768)%65536-32768
                    umbral = .8*largo if canal else 16384
                    if np.any(np.linalg.norm(delta, axis=1) > umbral*np.maximum(1, np.diff(t))):
                        serie = interpolar((t, v), nf, not canal)
                        d = np.linalg.norm(np.diff(serie, axis=0), axis=1)/largo if canal else saltos(serie)
                        if len(d) and d.max() > (.8 if canal else 115):
                            aviso('salto_pos' if canal else 'salto_giro', s, d.argmax()+1, d.max())
                if canal and s.endswith(('ARM1','ARM2','LEG1','LEG2','HAND','FOOT1','HEAD')):
                    r = np.linalg.norm(v, axis=1)/largo
                    if r.max() > .5:
                        aviso('extension_imposible', s, t[r.argmax()], r.max())
                pistas.setdefault(s, {})[canal] = (t, v)
        if apoyo:
            # Cinematica directa cuadro a cuadro. Sin IK, sin tratar vuelos como pasos.
            series = {s: {k: interpolar(p, nf, not k).tolist() for k, p in tr.items()}
                      for s, tr in pistas.items()}
            bajos, minimo = [], None
            for f in range(nf):
                pose = altura.pose(skel, {s: tuple(tr[k][f] if k in tr else None for k in (0, 1))
                                           for s, tr in series.items()}, motor=motor or 1.0)
                pies = [(pose[s][1], s) for s in ('RFOOT1','LFOOT1','RFOOT2','LFOOT2') if s in pose]
                y, pie = min(pies, default=(None, None))   # sin huesos de pie no hay suelo que medir
                if y is not None:
                    minimo = y if minimo is None else min(minimo, y)
                if y is not None and y < -.06*largo:
                    bajos.append((y, pie, f))
                if 'HEAD' in pose and 'WAIST' in pose and pose['HEAD'][1] < pose['WAIST'][1]-.1*largo:
                    aviso('pose_invertida', 'HEAD', f, pose['HEAD'][1])
                    break
            suelo += len(bajos)
            if minimo is not None:
                minimos[i] = round(minimo, 4)
            if bajos:
                y, pie, f = min(bajos)
                aviso('suelo', pie, f, y)
        extremos[i] = {s: tr[0][1][[0, -1]] for s, tr in pistas.items() if 0 in tr}
    for anterior, actual in zip(secuencia, secuencia[1:]):
        a, b = anterior['indice'], actual['indice']
        if a not in extremos or b not in extremos or actual['codigo'] not in usos[b]:
            raise ValueError('secuencia y CSK no coinciden')
        for s in sorted(extremos[a].keys() & extremos[b].keys()):
            ang = saltos(np.array([extremos[a][s][-1], extremos[b][s][0]]))[0]
            if ang > 115:
                avisos.append(dict(tipo='transicion', clip=b, anterior=a, hueso=s, cuadro=0, valor=round(float(ang), 3)))
    return dict(clips=len(usos), cuadros=total, cuadros_bajo_suelo=suelo, avisos=avisos,
                minimos={i: (m, usos[i]) for i, m in minimos.items()},
                sin_pareja=sorted({altura.suffix(nm) for nm in nombres}-sufijos))


def asentar(anm, skel, informe, codigos=(0, *POSES_DE_PIE)):
    """Poses de pie convertidas (Heroes): la cadera se sube o se baja lo justo para que el pie mas bajo del clip
    toque el suelo (y = 0, como el reposo nativo). Sin el tope del 18 %: la postura de Heroes es otra, no un error de
    escala. Solo pistas de cadera exclusivas del clip. -> (bytes, {clip: dy})."""
    # Cada banco ya va a la talla de su forma (importar.py) y el montaje no las vuelve a subir en Heroes.
    tol = .02 * altura.leg(skel)
    candidatos = {i: -m for i, (m, cods) in informe.get('minimos', {}).items()
                  if cods and set(cods) <= set(codigos) and abs(m) > tol}
    return ajustar_apoyos(anm, skel, informe, candidatos)


def ajustar_apoyos(anm, skel, informe, candidatos=None):
    """Elevar solo curvas exclusivas de apoyo. Ni vuelos ni desplazamientos
    mayores al 18% de pierna: en esos casos revisar la escala de origen.
    Devuelve bytes nuevos, nunca modifica la fuente. Funciona en LE y BE."""
    e, ks = hijos(anm)
    if len(ks) < 2:
        return anm, {}
    if candidatos is None:
        candidatos = {a['clip']: -a['valor'] for a in informe['avisos'] if a['tipo'] == 'suelo'
                      and set(a['codigos']) <= {0, *altura.GROUND_CODES} and -a['valor'] <= .18*altura.leg(skel)}
    if not candidatos:
        return anm, {}
    acm = ks[1]
    n, t, nb, nt = struct.unpack_from(e+'4I', acm, 16)
    cintura = {j for j in range(nb) if altura.suffix(acm[nt+32*j:nt+32*j+32].split(b'\0')[0].decode('latin1')) == 'WAIST'}
    usuarios, posiciones = defaultdict(set), defaultdict(set)
    for i in range(n):
        flags, _, _, off = struct.unpack_from(e+'4I', acm, t+16*i)
        if not off:
            continue
        per = 3 if flags & 16 else 2
        for j, p in enumerate(struct.unpack_from(e+str(nb*per)+'I', acm, off)):
            if p:
                es_cadera = j%per == 1 and j//per in cintura
                usuarios[p].add(i if es_cadera else -1)
                if es_cadera:
                    posiciones[i].add(p)
    out = bytearray(anm)
    inicio = altura.amb_kids(anm)[1][1][0]
    hechos = {}
    for i, dy in candidatos.items():
        if not posiciones[i] or any(usuarios[p] != {i} for p in posiciones[i]):
            continue
        for p in posiciones[i]:
            tiempos, v = claves(acm, e, p, 1)
            for f, y in enumerate(v[:, 1]):
                struct.pack_into(e+'f', out, inicio+p+20+16*f, y+dy)
        hechos[i] = dy
    return bytes(out), hechos


def apoyo_pies(ruta_modelo, anm, yo):
    """Fallos repetidos de los ports: pies flotando o hundidos y tobillo girado en las poses de pie.
    Mide la suela dibujada (modelo HD) y el angulo tibia-pie frente al reposo. Orientativo: revisar la pose."""
    try:
        import sdbh_idle as idle  # tarde: sdbh_idle importa este modulo
        m = idle.render.Model(str(ruta_modelo))
        largo = altura.leg(altura.skeleton(m.data))
        reposo = idle.mundo(m, {('WAIST', 1): np.zeros((1, 3))})[0]
    except Exception:  # noqa: BLE001  modelo que el lector no entiende: aviso opcional, nunca corta un import
        return []
    avisos = []
    for cod in (0, *POSES_DE_PIE):
        try:
            _, anims, i = idle.leer(anm, cod)
            clip = anims[i]
            motor = altura.factor_motor(yo, clip[1]) if yo is not None else None
            w = idle.mundo(m, idle.serie(clip), motor or 1.0)
            y = np.minimum(*(idle.suela(m, w, l)[:, :, 1].min(1) for l in 'LR')) / largo
        except (ValueError, IndexError, KeyError):
            continue  # sin ese codigo, clip con escala o modelo sin huesos de pie: nada que medir
        def aviso(tipo, hueso, cuadro, valor):
            avisos.append(dict(tipo=tipo, clip=i, codigos=[cod], hueso=hueso, cuadro=int(cuadro),
                               valor=round(float(valor), 4)))
        # Las entradas pueden saltar o volar; solo importa como acaban.
        f = len(y)-1 if cod in (0x280, 0x281) else int(y.argmin())
        if y[f] > .03:
            aviso('pies_flotando', 'FOOT', f, y[f])
        elif y[f] < -.06:
            aviso('pies_hundidos', 'FOOT', f, y[f])
        for lado in 'LR':
            _, tibia, pie, _ = idle.pierna(m, lado)
            base = reposo[tibia, :3, :3].T @ reposo[pie, :3, :3]
            rel = w[:, tibia, :3, :3].transpose(0, 2, 1) @ w[:, pie, :3, :3]
            traza = np.einsum('nij,ij->n', rel, base)
            giro = np.degrees(np.arccos(np.clip((traza-1)/2, -1, 1)))
            if giro.max() > 75:
                aviso('tobillo_girado', lado+'FOOT1', giro.argmax(), giro.max())
    return avisos


def descriptores_compartidos(b):
    """Dos filas del #ACM con la misma tabla de pistas (mismo puntero) se reubican dos veces al cargar el banco:
    el puntero de pista queda basura (~2x la base) y el muestreador (sub_8208D518) cae con 0xC0000005 en el primer
    cuadro del clip (GHF forma 1, golpe 25A, 15/12). Devuelve [(fila_repetida, fila_original), ...]."""
    e, ks = hijos(b)
    n, t = struct.unpack_from(e+'2I', ks[1], 16)
    vistos, dup = {}, []
    for i in range(n):
        p = struct.unpack_from(e+'4I', ks[1], t+16*i)[3]
        if p:
            if p in vistos:
                dup.append((i, vistos[p]))
            vistos.setdefault(p, i)
    return dup


def indices_escena(bancos):
    """Definitiva de varias tallas: el juego puede leer el indice de una forma en el #ACM de la primera.
    Si ahi ese indice es otro clip (otra duracion), la escena se corta (Garlic grande, a los 73 cuadros).
    bancos = bytes de moveset/xml_forma1..N.bin. Codigos de escena: 0x480..0x4ff."""
    def duraciones(b):
        e, ks = hijos(b)
        if len(ks) < 2:     # banco solo con #CSK (formas nativas del donante en transformacion_nativa): sin tabla propia
            return None
        n, t = struct.unpack_from(e+'2I', ks[1], 16)
        return [struct.unpack_from(e+'4I', ks[1], t+16*i)[2] for i in range(n)]
    principal, avisos = duraciones(bancos[0]), []
    if principal is None:
        return avisos
    for forma, b in enumerate(bancos[1:], 1):
        propias = duraciones(b)
        if propias is None:
            continue
        for cod in range(0x480, 0x500):
            i = altura.code_anim(b, cod)
            if i is None or i == altura.code_anim(bancos[0], cod) or i >= len(propias):
                continue
            if i >= len(principal) or principal[i] != propias[i]:
                avisos.append(dict(tipo='indice_compartido', clip=i, codigos=[cod], hueso='', forma=forma, cuadro=0,
                                   valor=principal[i] if i < len(principal) else -1))
    return avisos


def personaje(d):
    from hashlib import sha256
    config = tomllib.loads((d/'personaje.toml').read_text(encoding='utf-8-sig'))['personaje']
    modelos = config['modelos']
    if not config.get('moveset'):
        # Estas fichas no contienen el banco del donante. No simularlo.
        for modelo in modelos:
            validar_esqueleto(altura.skeleton((d/modelo).read_bytes()))
        return []
    bancos = config['moveset']
    if isinstance(bancos, str):
        bancos = [bancos]
    por_traje = config.get('modelos_por_traje', len(modelos))
    if not 0 < por_traje <= len(modelos) or len(modelos)%por_traje:
        raise ValueError('reparto de modelos por traje invalido')
    mapa = config.get('modelo_forma', list(range(por_traje)))
    base = (d/bancos[0]).read_bytes()
    resultados, cache = [], {}
    for xml, fichero, campo in ((False,'heroes','animaciones'), (True,'escenas','actor_xml')):
        info = d/f'moveset/{fichero}.json'
        meta = json.loads(info.read_bytes()) if info.exists() else {}
        if xml and campo not in meta:
            continue
        secuencia = meta.get(campo, {}).get('definitiva', [])
        for i, rel in enumerate(bancos):
            ruta = f'moveset/xml_forma{i+1}.bin' if xml else rel
            datos = (d/ruta).read_bytes()
            forma = mapa[i] if i < len(mapa) else 0
            if not 0 <= forma < por_traje:
                raise ValueError(f'forma {forma} fuera de rango')
            for model in modelos[forma::por_traje]:
                m = (d/model).read_bytes()
                skel = altura.skeleton(m)
                validar_esqueleto(skel)
                if not altura._is_ps2(m) and m[:4] == b'#AMB':
                    from awg_vertex_buffer import AwgVertexBuffer, be32
                    obj = AwgVertexBuffer._parse(m)
                    off = obj.awg0 + be32(obj.data, obj.awg0+56)
                    count = be32(obj.data, obj.awg0+60)
                    if off+4*count > len(obj.data):
                        raise ValueError(f'{model}: paleta truncada')
                    for j in range(count):
                        bone = be32(obj.data, off+4*j)
                        if bone != 0xffffffff and bone >= len(skel):
                            raise ValueError(f'{model}: paleta {j} -> hueso {bone} fuera de rango')
                key = (sha256(datos).digest(), tuple(skel))
                if key not in cache:
                    cache[key] = banco(datos, skel, base, secuencia, config.get('id'))
                # roster_build.forms_height_fixed sube al montar el modelo de una forma con la pierna un 10 % distinta
                # de la forma 1 del traje: este control no lo simula, asi que no se asienta sobre esas formas.
                primero = altura.skeleton((d/modelos[(modelos.index(model)//por_traje)*por_traje]).read_bytes())
                rel_pierna = altura.leg(skel)/altura.leg(primero) if altura.leg(primero) else 1.0
                fila = dict(modelo=model, banco=ruta, pierna_rel=round(rel_pierna, 3), **cache[key])
                if not xml and m[:4] == b'#AMB' and not altura._is_ps2(m):
                    fila['avisos'] = fila['avisos'] + apoyo_pies(d/model, datos, config.get('id'))
                resultados.append(fila)
    if not resultados:
        raise ValueError('sin parejas de modelo y banco')
    escenas = [d/f'moveset/xml_forma{i+1}.bin' for i in range(len(bancos))]
    if len(escenas) > 1 and all(f.is_file() for f in escenas):
        resultados[0]['avisos'] = resultados[0]['avisos'] + indices_escena([f.read_bytes() for f in escenas])
    return resultados


def autoprueba():
    """Sin archivos de juego: el detector de indices compartidos con bancos minimos inventados."""
    def amb(*kids):
        cab = b'#AMB' + struct.pack('>7I', 32, 0, 0, len(kids), 32, 0, 0)
        o, tabla, cuerpo = 32+16*len(kids), b'', b''
        for k in kids:
            tabla += struct.pack('>4I', o, len(k), 0, 0)
            o, cuerpo = o+len(k), cuerpo+k
        return cab+tabla+cuerpo

    def banco_minimo(codigos, frames):
        nc = max(codigos)+1
        tab, datos = [0]*nc, b''
        for c, i in codigos.items():
            tab[c] = 24+4*nc+len(datos)
            datos += struct.pack('>2H', i, 3)
        csk = b'#CSK' + bytes(12) + struct.pack('>2I', nc, 24) + struct.pack(f'>{nc}I', *tab) + datos
        acm = b'#ACM' + bytes(12) + struct.pack('>4I', len(frames), 32, 0, 0) + b''.join(
            struct.pack('>4I', 0, 0, n, 0) for n in frames)
        return amb(csk, acm)
    uno = banco_minimo({0x483: 1}, [10, 500])
    bien = banco_minimo({0x483: 2}, [10, 500, 500])
    assert indices_escena([uno, uno]) == []
    assert [a['valor'] for a in indices_escena([uno, bien])] == [-1]
    assert indices_escena([banco_minimo({0x483: 1}, [10, 500, 500]), bien]) == []
    print('AUTOPRUEBA comprobar_anims OK')
    return 0


def main():
    if sys.argv[1:] == ['--autoprueba']:
        return autoprueba()
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('rutas', nargs='+', type=Path)
    ap.add_argument('--json', type=Path)
    ap.add_argument('--estricto', action='store_true')
    args = ap.parse_args()
    informe, fallos, sospechas = {}, 0, 0
    for ruta in args.rutas:
        dirs = [ruta] if (ruta/'personaje.toml').exists() else [p.parent for p in ruta.glob('*/personaje.toml')]
        if not dirs:
            ap.error('sin personaje.toml en ' + str(ruta))
        for d in dirs:
            try:
                filas = personaje(d)
                if not filas:
                    print(d.name, 'solo esqueleto; sin banco propio')
                    informe[str(d)] = {'pendiente': 'banco del donante'}
                    continue
                resumen = Counter(a['tipo'] for fila in filas for a in fila['avisos'])
                sospechas += sum(resumen.values())
                print(d.name, len(filas), 'parejas', sum(f['clips'] for f in filas), 'clips', dict(resumen))
                informe[str(d)] = filas
            except (ValueError, KeyError, OSError, IndexError, struct.error, TypeError) as exc:
                print(d.name, 'ERROR', exc)
                informe[str(d)] = {'error': str(exc)}
                fallos += 1
    if args.json:
        args.json.write_text(json.dumps(informe, indent=1, allow_nan=False), encoding='utf-8')
    return 1 if fallos else (2 if sospechas and args.estricto else 0)


if __name__ == '__main__':
    raise SystemExit(main())
