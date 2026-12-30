"""Enlace opcional de la pista conjunta con la VM de combate B3 HD.

La colisión HR 3/0 sigue decidiendo si se entra. Sólo se redirige el índice
0 del SPX de xml_camara. El resto del código puede tener referencias cruzadas:
no mover, recortar ni sobrescribir las subrutinas del banco de partida.
"""
import struct

import numpy as np

import b3_formato as b3
import capsulas as ca
import definitiva_spx as spx
import roster_build as rb
import sdbh_idle as idle


def _literal(v):
    if isinstance(v, float):
        return struct.pack('<BBf', 9, 0x30, v)
    if v < 128:
        return bytes((8, 0x10, v))
    return struct.pack('<BBH', 8, 0x20, v) if v < 32768 else struct.pack('<BBI', 8, 0x30, v)


def _llamada(op, *args, sub=False):
    # Los argumentos de las nativas se leen desde el tope, en orden inverso.
    destino = (struct.pack('<BBI', 1, 0x30, op) if sub else
               struct.pack('<BBH', 1, 0x20, op) if op >= 128 else bytes((1, 16, op)))
    return (b''.join(_literal(a) for a in args) + destino +
            bytes((2, 0x73 if sub else 0x80, 2, 0x12, 16, len(args)*4, 11)))


def _programa(cam, info, tiempos):
    s = bytearray(spx.programa(cam))
    base, slots = struct.unpack_from('<II', s, 20)
    # ABI común: esperar, ajustar el daño, abrir una definitiva y lucha de botones.
    if (not slots or 32+4*slots > base or s[base:base+6] != bytes.fromhex('085e7c085b08') or
            s[base+0x1a3:base+0x1ad] != bytes.fromhex('1310040b085b100a0001') or
            s[base+0x5bc:base+0x5c5] != bytes.fromhex('085b0c0a0001005c2c')):
        raise ValueError('SPX: prólogo o reloj no compatible')
    reloj = info['reloj']
    if not 120 <= reloj <= 10000:
        raise ValueError('Duración no compatible con la lucha de botones')
    cap = info['ranura']['reemplaza']
    # La reasignación de cápsulas busca dos push u16, incluso para IDs pequeños.
    entrada = len(s)
    struct.pack_into('<I', s, 32, entrada-base)
    s += struct.pack('<BBHBBH', 8, 32, cap, 8, 32, tiempos[0][0]['codigo']) + _literal(0)
    s += struct.pack('<BBI', 1, 48, 0x1a3) + bytes.fromhex('02730212100c0b')
    # El reloj local E7c pertenece al hilo que llama a la espera. Ambos lados
    # comparten ese hilo; no crear los hilos de voz, fondos o cámara del donante.
    eventos = [(f['desde'], lado, f['codigo']) for lado, filas in enumerate(tiempos) for f in filas]
    impacto = info.get('montaje', info.get('onda', {})).get('impacto', reloj)
    if not 120 <= impacto <= reloj:
        raise ValueError('Impacto fuera de la ventana de defensa')
    s += _llamada(0x5bc, 5, 0, min(240, impacto-75), 42, sub=True)
    # g[40] == 1: remate fuerte; si no, defensa. Una única llamada de daño.
    def remate(rama):
        f = next(f for f in info['finales'] if f['rama'] == rama)
        return _llamada(0xf0, 1, 32, f.get('nuevo', f['original']), sub=True)
    fuerte, debil = remate('gana'), remate('defensa')
    # El daño sigue al contacto incluso si aún quedan cambios de pose.
    eventos.append((impacto, 2, None))
    ahora = 0
    for t, lado, codigo in sorted(eventos):
        if t > ahora:
            s += _llamada(0, t-ahora, sub=True)
            ahora = t
        if codigo is not None:
            s += _llamada(0x2a, lado, lado << 31, codigo)
            continue
        s += bytes.fromhex('085c400810010a010a001301005100330008000a00')
        defensa = len(s)-base + 10 + len(fuerte) + 9
        s += struct.pack('<BBI4B', 1, 48, defensa, 2, 0x72, 0, 2) + fuerte
        s += struct.pack('<BBI3B', 1, 48, defensa+len(debil), 2, 0x70, 2) + debil
    if ahora < reloj:
        s += _llamada(0, reloj-ahora, sub=True)
    s += _llamada(0x24, 0) + _llamada(0x23, 0) + _llamada(0x29, 1, 0, 150)
    for lado in (0, 1):
        s += _llamada(0x41, lado, 0, 1., 0.)
    s += bytes((0x97, 0x76))
    s += bytes(-len(s) % 4)
    info['motor'] = dict(entrada=entrada, reloj=reloj, pistas=tiempos, impacto=impacto)
    partes = [(bytes(s) if x[:4] == b'#SPX' else x, tipo) for x, tipo in b3.kids(cam, '>')]
    nuevo = b3.amb_hd(partes)
    if spx.programa(nuevo) != s:
        raise ValueError('SPX: cambió el programa al empaquetar')
    return nuevo


def _tramos(filas, reloj, mapa=None):
    total = sum(f['cuadros'] for f in filas)
    inicio = 0
    salida = []
    for f in filas:
        u = (f['desde']+f['cuadros'])/total
        fin = round(float(np.interp(u*mapa[0][-1], *mapa))) if mapa else round(u*reloj)
        if not 2 <= fin-inicio <= 4096 or not 0x480 <= f['codigo'] < 0x500:
            raise ValueError('Código o intervalo de escena fuera de rango')
        salida.append(dict(codigo=f['codigo'], desde=inicio, cuadros=fin-inicio))
        inicio = fin
    if inicio != reloj:
        raise ValueError('Pista de escena incompleta')
    return salida


def _reloj(clip, duracion, muestras=None):
    # Interpolar las curvas ya convertidas, incluida la posición. En HD una
    # constante de una sola clave puede dejar sin matriz al hueso siguiente.
    flags, autor, _, pistas = clip
    nuevas = {nombre: [None, None] for nombre in pistas}
    for (nombre, canal), v in idle.serie(clip, duracion if muestras is None else None).items():
        if muestras is not None:
            a, b = np.floor(muestras).astype(int), np.ceil(muestras).astype(int)
            x, y = v[a], v[b]
            if not canal:
                y = y*np.where((x*y).sum(1, keepdims=True)<0, -1., 1.)
            v = x + (muestras-a)[:, None]*(y-x)
            if not canal:
                v = idle.unit(v)
        if not np.isfinite(v).all():
            raise ValueError('Clave no finita en '+nombre)
        raw = idle.pista(pistas[nombre][canal], canal, v, bucle=False)
        if struct.unpack_from('>I', raw, 8)[0] == 1:
            tam = 4 if canal else 2
            raw = (raw[:8] + struct.pack('>I', 2) + raw[12:] +
                   (duracion-1).to_bytes(tam, 'big') + raw[12+tam:])
        nuevas[nombre][canal] = raw
    return flags, autor, duracion, nuevas


# AP1 HD: HR u32 en +4, ancla u16 en +10, radio u8 en +12, xyz s8 en
# +13..15. En los bancos H se escribió 65 en +11 (ancla inválida).
# Clave, cuadro y ancla originales; Z del centro de ataque en el punto
# de extensión, medido en las tallas pequeñas con su desplazamiento AP1.
_PASO = {'TLS': (32, 5, 19.1), 'UBL': (30, 9, 23.2), 'GJR': (28, 7, 11.3)}


def _arranque(sk, ptr, codigo, ajuste):
    if codigo >= len(ptr) or not ptr[codigo] or ptr.count(ptr[codigo]) != 1:
        raise ValueError('Arranque inexistente o compartido: %#x' % codigo)
    n, tab = struct.unpack_from('>II', sk, ptr[codigo]+40)
    nh, hr = struct.unpack_from('>II', sk, 24)
    contacto = None
    for j in range(n):
        tipo, num, p = struct.unpack_from('>HHI', sk, tab+8*j)
        if tipo != 1:
            continue
        for pos in range(p, p+16*num, 16):
            t, _, indice, _, ancla = struct.unpack_from('>HHIHH', sk, pos)
            if indice >= nh or struct.unpack_from('>HH', sk, hr+128*indice+4) != (3, 0):
                continue
            if ajuste and t == ajuste[0] and ancla == 65:
                ancla = ajuste[1]
                struct.pack_into('>H', sk, pos+10, ancla)
            if ancla >= 31:
                raise ValueError('Ancla de contacto inválida en %#x: %d' % (codigo, ancla))
            if contacto is None:
                contacto = t, ancla
    if contacto is None:
        raise ValueError('No hay contacto HR 3/0 en %#x' % codigo)
    return contacto


def _paso(clip, ajuste):
    # Compensar el avance reducido al retallar la cadera. Desplazar el
    # cuerpo, no el volumen de colisión: el pie/puño aún tiene que tocar.
    # Conservar el desplazamiento al fallar, como en la recuperación nativa.
    t, _, alcance = ajuste
    flags, autor, nf, pistas = clip
    pos = idle.serie(clip).get(('WAIST', 1))
    if pos is None or t+2 >= nf or not np.isfinite(pos).all():
        raise ValueError('Arranque sin trayectoria de cadera válida')
    # No sumar el paso dos veces al reconstruir sobre un xml_forma ya ajustado.
    if pos[t+2, 2]-pos[0, 2] >= 20:
        return clip
    u = np.clip((np.arange(nf)-(t-12))/14, 0., 1.)
    pos[:, 2] += (30.-alcance) * u*u*(3.-2.*u)
    giro, raw = pistas['WAIST']
    return flags, autor, nf, dict(pistas, WAIST=(giro, idle.pista(raw, 1, pos, bucle=False)))


def _banco(datos, banco, tiempos, arranques, ajuste, mapa=None):
    partes, ci, ai, sk, ptr, acm, clips = banco(datos)
    nuevos = []
    # En personajes con un único ACM activo, el CSK de otra forma también
    # indexa el grupo 3 principal. Reservar la pareja antes del paso opcional.
    for filas in tiempos:
        for f in filas:
            c = f['codigo']
            if c >= len(ptr) or not ptr[c] or ptr.count(ptr[c]) != 1:
                raise ValueError('Código de escena compartido o ausente')
            p = ptr[c]
            idx, grupo = struct.unpack_from('>HH', sk, p)
            if grupo != 3 or idx >= len(clips):
                raise ValueError('Código de escena sin clip privado')
            struct.pack_into('>H', sk, p, len(clips)+len(nuevos))
            muestras = None
            if mapa:
                t = np.interp(f['desde']+np.arange(f['cuadros']+1), mapa[1], mapa[0])
                muestras = np.clip((t[:-1]-t[0]) * clips[idx][2]/(t[-1]-t[0]), 0, clips[idx][2]-1)
            nuevos.append(_reloj(clips[idx], f['cuadros'], muestras))
            # Sin sucesor ni eventos AP del donante: las esperas, los cambios
            # de código y el audio proceden exclusivamente de la pista conjunta.
            struct.pack_into('>III', sk, p+36, 0, 0, 0)
    pasos = {}
    for c in sorted(arranques):
        contacto = _arranque(sk, ptr, c, ajuste)
        if not ajuste or contacto != ajuste[:2]:
            continue
        idx, grupo = struct.unpack_from('>HH', sk, ptr[c])
        if grupo != 3 or idx >= len(clips):
            raise ValueError('Arranque sin clip privado')
        if idx not in pasos:
            paso = _paso(clips[idx], ajuste)
            if paso is clips[idx]:
                continue
            pasos[idx] = len(clips)+len(nuevos)
            nuevos.append(paso)
        struct.pack_into('>H', sk, ptr[c], pasos[idx])
    partes[ci] = (bytes(sk), partes[ci][1])
    partes[ai] = (bytes(rb.acm_append(acm, nuevos)), partes[ai][1])
    return b3.amb_hd(partes)


def _focos(info):
    if 'montaje' in info:
        import definitiva_montaje
        return definitiva_montaje.focos(info)
    # DM2 da destinos explícitos. Para XML y focos de efecto sin asociación
    # seguir el tramo de reacción final. 2 encuadra a la pareja en un plano general.
    reloj = info['reloj']
    ultimo = info['victima'][-1]['desde']
    focos = bytearray(reloj)
    for t, destino, *_ in info.get('focos', []):
        if not 0 <= t < reloj:
            raise ValueError('Foco fuera del reloj')
        lado = 1 if destino.startswith('防') else 2 if destino == 'escena' else 0
        focos[t:] = bytes([lado])*(reloj-t)
    if not any(x == 1 for x in focos):
        focos[ultimo:] = bytes([1])*(reloj-ultimo)
    # En estos DM2 la posición de combate no sigue la reacción del rival.
    # FOC2 usa las anclas de la pose para la pareja y el corte al rival.
    if 'onda' in info:
        onda = info['onda']
        focos[onda['desde']:onda['hasta']] = bytes([2])*(onda['hasta']-onda['desde'])
    version = b'FOC2' if info['clave'] in ('CLD', 'GJR') or 'onda' in info else b'FOC1'
    info['motor']['encuadre'] = version.decode('ascii')
    info['motor']['foco_rival'] = focos.find(1)
    return version + struct.pack('<I', reloj) + focos


def enlazar(binarios, info, res, banco):
    cam = binarios['xml_camara.bin']
    o, n = ca.ccm_child(cam)
    cc = cam[o:o+n]
    arranques = {ca.w(cc, p, j) for p, raiz in ca.ccm_blocks(cc)
                 if raiz and ca.w(cc, p, 5) & 8 and ca.w(cc, p, 8) == info['ranura']['reemplaza']
                 for j in (12, 13, 14)} - {0, 65535}
    if not arranques:
        raise ValueError('Falta el arranque en el árbol de la definitiva')
    reloj = info['reloj']
    tiempos = None
    mapa = info.get('montaje', {}).get('mapa')
    base_acm = None
    for i, filas in enumerate(info['formas']):
        par = [_tramos(f, reloj, mapa) for f in (filas, info['reacciones'][i]['filas'])]
        codigos = [f['codigo'] for pista in par for f in pista]
        if (tiempos and tiempos != par) or len(codigos) != len(set(codigos)):
            raise ValueError('Reloj incompatible entre formas o códigos repetidos')
        tiempos = par
        ruta = f'xml_forma{i+1}.bin'
        if info['clave'] == 'GJR':
            n = len(banco(binarios[ruta])[-1])
            if base_acm is not None and n != base_acm:
                raise ValueError('Garlic necesita el mismo índice de escena en el banco principal y el gigante')
            base_acm = n
        ajuste = _PASO.get(info['clave']) if i == 0 else None
        binarios[ruta] = _banco(binarios[ruta], banco, tiempos, arranques, ajuste, mapa)
    binarios['xml_camara.bin'] = _programa(cam, info, tiempos)
    binarios['xml_focos.bin'] = _focos(info)
    # Las superficies de ruido y distorsión necesitan el material de Heroes.
    # Como sprites RGBA dejan rectángulos sobre la cara y el cielo (FIN_HOPE).
    # Comprobar el contorno, no el centro luminoso. No alterar otros usos del atlas.
    opacas = set()
    for i, w, h, pix in res.texturas.values():
        alfa = np.frombuffer(pix, np.uint8).reshape(h, w, 4)[:, :, 3]
        if np.mean(np.concatenate((alfa[0], alfa[-1], alfa[:, 0], alfa[:, -1]))) > 160:
            opacas.add(i)
    descartadas = sorted({e[4] for e in res.efectos if e[0] == 2 and e[4] in opacas})
    if descartadas:
        if mapa:
            raise ValueError('El montaje usa una textura opaca: '+str(descartadas))
        res.efectos = [e for e in res.efectos if e[0] != 2 or e[4] not in opacas]
        if not any(e[0] == 2 for e in res.efectos):
            raise ValueError('La escena solo contiene superficies de borde opaco')
        info['avisos'].append('Texturas no aptas para sprites (borde opaco): '+str(descartadas))
        info['efectos'] = sum(e[0] == 2 for e in res.efectos)
    if 'onda' in info and not any(e[0]==2 and e[3]==3 for e in res.efectos):
        raise ValueError('No queda una textura de onda visible')
    res.codigos = [(f['codigo'], 2, f['desde'], reloj, reloj) for f in tiempos[0]] + [
        t for t in res.codigos if t[1] != 2]
