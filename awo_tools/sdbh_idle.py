"""Reposo/guardia en pie y victoria en mods Heroes ya calibrados.

Desde la consola se exige una salida nueva. El resto de codigos conserva sus
clips, incluso si referenciaba el mismo #ACM. Trabajamos tras calibrar el autor.
"""
import argparse
from pathlib import Path
import shutil
import struct
import sys
import tomllib

import numpy as np

import altura
import comprobar_anims as control
import sdbh_model as sm
import sdbh_motion as motion

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'mod center hd'))
import model_render as render
import roster_build as rb


def unit(v):
    n = np.linalg.norm(v, axis=-1, keepdims=True)
    if np.any(n < 1e-9) or not np.isfinite(n).all():
        raise ValueError('vector degenerado')
    return v / n


def giro(q):
    return np.array([sm.qmat(x) for x in q])


def quat(r):
    return np.array([sm.mat_q(x) for x in r])


def arco(a, b):
    a, b = unit(a), unit(b)
    return giro(unit(np.column_stack((np.cross(a, b), 1 + (a*b).sum(1)))))


def serie(clip, duracion=None):
    flags, autor, nf, pistas = clip
    if not pistas or not 2 <= nf <= 4096 or flags & 16:
        raise ValueError('clip vacio, con escala o duracion no admitida')
    t = np.linspace(0, nf - 1, duracion or nf)
    datos = {}
    for nombre, par in pistas.items():
        for canal, raw in enumerate(par):
            if not raw:
                continue
            ids, v = control.claves(raw, '>', 0, canal)
            # #ACM: NLERP corto, no el SLERP del #EAN. El tipo 2 de
            # posicion mantiene la clave anterior hasta la siguiente.
            a = np.maximum(0, np.searchsorted(ids, t, side='right') - 1)
            b = np.minimum(a + 1, len(ids)-1)
            u = np.clip((t-ids[a])/np.maximum(1, ids[b]-ids[a]), 0, 1)[:, None]
            if not canal:
                q = np.array([motion._quat_from_euler(*x) for x in v * (np.pi/32768)])
                signo = np.where((q[a]*q[b]).sum(1, keepdims=True) < 0, -1., 1.)
                datos[nombre, canal] = unit((1-u)*q[a]+u*signo*q[b])
            elif struct.unpack_from('>I', raw, 4)[0] == 2:
                datos[nombre, canal] = v[a]
            else:
                datos[nombre, canal] = (1-u)*v[a]+u*v[b]
    return datos


def ciclo(v, rot):
    """Distribuir el desfase a ambos lados del corte; filtrar circularmente.
    No interpolar sobre la discontinuidad de los angulos 65535 -> 0.
    """
    a = v.copy()
    if rot:
        a[(a @ a[0]) < 0] *= -1
    n = len(a) - 1
    u = np.linspace(0, 1, n+1)[:, None]
    a -= (u*u*(3-2*u)-.5) * (a[-1]-a[0])
    a = a[:-1]
    for _ in range(3):
        a = (2*a + np.roll(a, 1, 0) + np.roll(a, -1, 0)) / 4
    a = np.vstack((a, a[0]))
    return unit(a) if rot else a


def mundo(modelo, datos, motor=1.):
    """Transformaciones por cuadro del AWG0. Los giros son absolutos locales,
    las posiciones son incrementos sobre el reposo. No simula la fisica."""
    n = len(next(iter(datos.values())))
    w = np.tile(np.array(modelo.local), (n, 1, 1, 1))
    for i, label in enumerate(modelo.labels):
        s = altura.suffix(label)
        if (s, 0) in datos:
            w[:, i, :3, :3] = giro(datos[s, 0])
        if (s, 1) in datos:
            k = [1., motor, 1.] if s == 'WAIST' else 1.
            w[:, i, :3, 3] += datos[s, 1] * k
    pendientes = set(range(len(modelo.labels)))
    while pendientes:
        libres = [i for i in pendientes if modelo.parent[i] not in pendientes]
        if not libres:
            raise ValueError('jerarquia ciclica')
        for i in libres:
            if modelo.parent[i] >= 0:
                w[:, i] = w[:, modelo.parent[i]] @ w[:, i]
            pendientes.remove(i)
    return w


def pierna(m, lado):
    ids = [m.bone(lado+s) for s in ('LEG1', 'LEG2', 'FOOT1', 'FOOT2')]
    if None in ids or [m.parent[i] for i in ids[1:]] != ids[:-1]:
        raise ValueError('cadena de pierna incompatible: '+lado)
    return ids


def suela(m, w, lado):
    # Solo vertices efectivamente dibujados y asignados a pie o puntera.
    puntos = []
    usados = np.unique(m.tris)
    for i in pierna(m, lado)[2:]:
        p = m.pos[usados[m.vbone[usados] == i]]
        if len(p):
            puntos.append(p @ w[:, i, :3, :3].transpose(0, 2, 1) + w[:, i, None, :3, 3])
    if not puntos:
        raise ValueError('sin vertices del pie '+lado)
    return np.concatenate(puntos, axis=1)


def medir(m, datos, motor=1., vuelo=False, por_cuadro=False):
    w = mundo(m, datos, motor)
    largo = altura.leg(altura.skeleton(m.data))
    info = dict(cuadros=len(w), giro=0., paso=0., cierre_pos=0., pies={})
    for (h, canal), v in datos.items():
        if canal:
            info['cierre_pos'] = max(info['cierre_pos'], float(np.linalg.norm(v[0]-v[-1])))
        else:
            d = np.abs((v * np.roll(v, 1, 0)).sum(1))
            ang = np.degrees(2*np.arccos(np.clip(d, 0, 1)))
            info['giro'] = max(info['giro'], round(float(ang[0]), 5))
            if ang[1:].max() > info['paso']:
                info.update(paso=float(ang[1:].max()), hueso=h, cuadro=int(ang[1:].argmax()+1))
    referencia = altura_vuelo(len(w)) if vuelo else np.zeros(len(w))
    for lado in 'LR':
        p = suela(m, w, lado)
        piso = p[:, :, 1].min(1) * 100/largo
        deriva = np.linalg.norm((p-p[:1])[:, :, [0, 2]], axis=2).max(1) * 100/largo
        error = np.abs(piso-referencia)
        pie = info['pies'][lado] = dict(min=float(piso.min()), max=float(piso.max()),
                                        deriva=float(deriva.max()), error=float(error.max()),
                                        peor_y=int(error.argmax()), peor_xz=int(deriva.argmax()))
        if por_cuadro:
            pie.update(y=piso.round(5).tolist(), xz=deriva.round(5).tolist())
    info['vuelo'] = vuelo
    info['respiracion'] = float(np.ptp(w[:, m.bone('WAIST'), 1, 3])*100/largo)
    return info


def altura_vuelo(n):
    """Separacion en % de pierna, misma onda para los dos apoyos."""
    return 12 - 2*np.cos(np.linspace(0, 2*np.pi, n))


def diagnostico(m, clip, yo, bucle, vuelo=False, por_cuadro=False):
    motor = altura.factor_motor(yo, clip[1])
    if motor is None:
        raise ValueError('altura de autor desconocida')
    raw = clip[3].get('WAIST', (None, None))[1]
    if not raw:
        raise ValueError('sin pista de cadera')
    ids, _ = control.claves(raw, '>', 0, 1)
    datos = serie(clip)
    r = medir(m, datos, motor, vuelo, por_cuadro)
    r.update(autor=clip[1], motor=motor, ultima_cadera=int(ids[-1]), bucle=bucle)
    avisos = []
    if motor != 1:
        avisos.append('autor sin calibrar')
    if ids[0] != 0 or (len(ids) > 1 and ids[-1] != clip[2]-1):
        avisos.append('cadera y clip con distinta duracion')
    # En los videos de TLS/G14 la elevacion aparece en la cola sin claves.
    # El valor retenido por serie() alli no demuestra contacto en el juego.
    # Una pista constante de una sola clave si cubre el clip entero.
    if len(ids) > 1 and ids[-1] < clip[2]-1:
        r['sin_cobertura_y'] = [int(ids[-1]+1), clip[2]-1]
        avisos.append('riesgo de flotacion: cadera sin claves de %d a %d' % tuple(r['sin_cobertura_y']))
    if bucle and r['respiracion'] < .3:
        avisos.append('cadera inmovil')
    if bucle and (r['giro'] > .1 or r['cierre_pos'] > .001):
        avisos.append('cierre')
    if r['paso'] > 15:
        avisos.append('giro brusco %s en %d' % (r['hueso'], r['cuadro']))
    for lado, p in r['pies'].items():
        if p['error'] > 1:
            fallo = 'levitacion' if vuelo else ('flota' if p['max'] > -p['min'] else 'hundido')
            avisos.append('%s %s en %d' % (lado, fallo, p['peor_y']))
        if p['deriva'] > 1:
            avisos.append('%s desliza en %d' % (lado, p['peor_xz']))
    r['avisos'] = avisos
    return r, datos


def plantar(m, datos):
    """Fijar cada bota con su apertura original, planta de reposo y rodilla
    en su plano de flexion. Resolver ambos alcances ANTES de mover la cintura.
    Nunca estirar la tibia ni desplazar el pie respecto a la pierna.
    """
    y = datos['WAIST', 1][:, 1]
    largo = altura.leg(altura.skeleton(m.data))
    # Oscilacion acotada; conservar la fase del donante cuando la haya.
    if np.ptp(y) < .003*largo:
        y += .009*largo*np.cos(np.linspace(0, 2*np.pi, len(y)))
    elif np.ptp(y) > .04*largo:
        y[:] = y.mean() + (y-y.mean()) * (.04*largo/np.ptp(y))
    w = mundo(m, datos)
    bind = mundo(m, {('WAIST', 1): np.zeros((1, 3))})
    objetivos, alturas = {}, []
    limite = np.inf
    for lado in 'LR':
        h, k, f, t = pierna(m, lado)
        a, b, c = (w[:, i, :3, 3] for i in (h, k, f))
        # La direccion de la puntera en el plano fija el giro horizontal.
        d = (w[:, t, :3, 3]-c).mean(0)
        r = bind[0, t, :3, 3]-bind[0, f, :3, 3]
        ang = np.arctan2(d[0], d[2]) - np.arctan2(r[0], r[2])
        rot = render.rot_y(np.degrees(ang)) @ bind[0, f, :3, :3]
        meta = np.median(c, axis=0)
        meta[1] = bind[0, f, 1, 3] - suela(m, bind, lado)[0, :, 1].min()
        objetivos[lado] = meta, rot
        alturas.append(np.mean(meta[1]-c[:, 1]))
        reach = np.linalg.norm(b-a, axis=1) + np.linalg.norm(c-b, axis=1)
        dy2 = (.998*reach)**2 - ((a-meta)[:, [0, 2]]**2).sum(1)
        if dy2.min() <= 0:
            raise ValueError('apertura excesiva para la pierna '+lado)
        limite = min(limite, np.min(meta[1]+np.sqrt(dy2)-a[:, 1]))
    y += min(np.mean(alturas), limite)
    w = mundo(m, datos)
    for lado, (meta, rot) in objetivos.items():
        h, k, f, t = pierna(m, lado)
        a, b, c = (w[:, i, :3, 3] for i in (h, k, f))
        u = unit(meta-a)
        largo1, largo2, dist = (np.linalg.norm(v, axis=1, keepdims=True) for v in (b-a, c-b, meta-a))
        proj = (largo1**2-largo2**2+dist**2)/(2*dist)
        # Vector de flexion medio: estabiliza las rodillas casi extendidas.
        eje = unit(c-a)
        polo = (b-a-((b-a)*eje).sum(1, keepdims=True)*eje).mean(0)
        if np.linalg.norm(polo) < .01*largo:
            polo = rot @ m.local[t][:3, 3]
        v = unit(polo-(u @ polo)[:, None]*u)
        if np.any(proj**2 >= largo1**2):
            raise ValueError('objetivo fuera de alcance')
        rodilla = a + proj*u + np.sqrt(largo1**2-proj**2)*v
        muslo = arco(b-a, rodilla-a) @ w[:, h, :3, :3]
        tibia = arco(c-b, meta-rodilla) @ w[:, k, :3, :3]
        for i, padre, hijo in ((h, w[:, m.parent[h], :3, :3], muslo), (k, muslo, tibia), (f, tibia, rot)):
            datos[altura.suffix(m.labels[i]), 0] = quat(padre.transpose(0, 2, 1) @ hijo)
        datos[lado+'FOOT2', 0] = np.tile(sm.mat_q(m.local[t][:3, :3]), (len(w), 1))


def pista(raw, canal, v, bucle=True):
    # Una clave por cuadro salvo curvas constantes. Sin reduccion acumulativa.
    if not canal:
        v = motion.angulos_b3(v * [-1, -1, 1, 1])  # ya en ejes HD
    if bucle:
        v[-1] = v[0]
    # Curva quieta: DOS claves (0 y ultima), como las del juego. Con una sola el
    # motor divide entre cero (posicion NaN y combate en negro; lo hallo M1).
    t = sorted({0, len(v)-1}) if np.all(v == v[0]) else range(len(v))
    fmt = '>I3f' if canal else '>4H'
    head = struct.pack('>2I', 0, 1) if canal else (raw[:8] if raw else bytes(8))
    return head + struct.pack('>I', len(t)) + b''.join(
        struct.pack(fmt, j, *v[j]) for j in t)


def leer(anm, codigo=0):
    idx = altura.code_anim(anm, codigo)
    if idx is None:
        raise ValueError('sin codigo propio %#x' % codigo)
    kids = [(anm[o:o+s], typ) for o, s, typ, _ in sm.amb_kids(anm)]
    if len(kids) < 2 or kids[0][0][:4] != b'#CSK' or kids[1][0][:4] != b'#ACM':
        raise ValueError('no es un banco HD propio')
    _, anims = rb.acm_read(kids[1][0])
    return kids, anims, idx


def victoria(datos, largo):
    """WIN no es ciclica. Conservar su gesto y su reloj, descartando el
    viaje del donante (incluido el descenso desde el cielo de Cooler).
    Tomar la base de sustentacion de la pose final y conservar una parte
    acotada del balanceo de cintura durante el gesto.
    """
    pos = datos['WAIST', 1]
    pos[:] = 0
    pos[:, 1] = largo*(1 + .009*np.cos(np.arange(len(pos))*2*np.pi/96))
    for (nombre, canal), v in datos.items():
        if canal:
            continue
        if nombre[1:] in ('LEGROT', 'LEG1', 'LEG2', 'FOOT1', 'FOOT2'):
            v[:] = v[-1]
        elif nombre == 'WAIST':
            # Atenuar de modo continuo incluso al atravesar media vuelta
            # (la voltereta de G19). q y -q dan el mismo resultado.
            v[:] = unit(v[-1]+.15*(v @ v[-1])[:, None]*v)
        # Quitar picos sin mezclar el final con el principio ni congelar
        # el ultimo gesto. Desenrollar cuaterniones antes del filtrado.
        signos = np.where((v[1:]*v[:-1]).sum(1) < 0, -1, 1).cumprod()
        v[1:] *= signos[:, None]
        for _ in range(32):
            if np.min((v[1:]*v[:-1]).sum(1)) > np.cos(np.radians(7)):
                break
            v[1:-1] = unit(v[:-2]+2*v[1:-1]+v[2:])


def preparar(clip, modelo, yo, bucle, vuelo=False):
    flags, autor, nf, pistas = clip
    if altura.factor_motor(yo, autor) != 1:
        raise ValueError('calibrar el autor antes de las poses')
    duracion = min(120, max(60, nf)) if bucle else nf
    datos = serie(clip, duracion)
    # En guardia la pieza movil descansa sobre su anclaje de modelo.
    # La pista del donante presupone otra distancia entre ambos nodos.
    for h in ('SOWD', 'SOWDCASE'):
        for canal in (0, 1):
            datos.pop((h, canal), None)
    if ('WAIST', 1) not in datos:
        raise ValueError('sin pista de cadera')
    largo = altura.leg(altura.skeleton(modelo.data))
    if bucle:
        datos = {k: ciclo(v, not k[1]) for k, v in datos.items()}
        # La traslacion suele ser del donante y las rotaciones de FTWK.
        # Evitar tanto la cola inmovil como leer mas alla del ciclo.
        y = datos['WAIST', 1][:, 1]
        y[:] = y.mean() + .01*largo*np.cos(np.linspace(0, 2*np.pi, duracion))
    else:
        victoria(datos, largo)
    plantar(modelo, datos)
    if vuelo:
        datos['WAIST', 1][:, 1] += altura_vuelo(duracion)*largo/100
    nuevo = {s: [None, None] for s in pistas}
    for (h, canal), v in datos.items():
        if h not in pistas:
            raise ValueError('sin canal para '+h)
        nuevo[h][canal] = pista(pistas[h][canal], canal, v, bucle)
    return flags, autor, duracion, nuevo


def pulir(anm, modelos, yo, codigos=(0, 0x2a0), vuelo=False, poses=None):
    kids, anims, _ = leer(anm, codigos[0])
    sk = bytearray(kids[0][0])
    n, tab = struct.unpack_from('>2I', sk, 16)
    subs = struct.unpack_from('>%dI' % n, sk, tab)
    nuevos = []
    for code in codigos:
        idx = altura.code_anim(anm, code)
        if idx is None or idx >= len(anims) or subs.count(subs[code]) != 1:
            raise ValueError('codigo ausente o compartido: %#x' % code)
        struct.pack_into('>H', sk, subs[code], len(anims)+len(nuevos))
        clip = poses[code] if poses and code in poses else anims[idx]
        nuevos.append(preparar(clip, modelos[0], yo, code == 0, vuelo and code == 0))
    acm, typ = kids[1]
    kids[0] = bytes(sk), kids[0][1]
    kids[1] = bytes(rb.acm_append(acm, nuevos)), typ
    salida = sm.amb_pack(kids)
    _, ver, _ = leer(salida, codigos[0])
    for code in codigos:
        final = ver[altura.code_anim(salida, code)]
        for m in modelos:
            res, _ = diagnostico(m, final, yo, code == 0, vuelo and code == 0)
            if res['avisos']:
                raise ValueError('revision manual %#x: %s' % (code, res))
    return salida


def ficha(d):
    f = tomllib.loads((d/'personaje.toml').read_text(encoding='utf-8-sig'))['personaje']
    if f.get('origen_fuente') != 'sdbh':
        raise ValueError('solo para fichas de Heroes')
    return f


def parejas(d, f):
    bancos = f.get('moveset', [])
    if isinstance(bancos, str):
        bancos = [bancos]
    for i, rel in enumerate(f['modelos']):
        banco = bancos[i % len(bancos)] if bancos else None
        for nombre in (rel, banco):
            if nombre and not (d/nombre).resolve().is_relative_to(d.resolve()):
                raise ValueError('ruta fuera del mod')
        yield rel, banco


def seleccion(f):
    opciones = dict(s.split('=', 1) for s in f.get('preset_opciones', '').split(';') if '=' in s)
    poses = opciones.get('poses', 'reposo,entrada,victoria').split(',')
    return [k for k, nombre in [(0, 'reposo'), (0x2a0, 'victoria')] if nombre in poses]


def completar_espera(anm, us=None):
    """El 202 de Freeza contiene las curvas y los ataques. El 199 aporta
    SOLO el codigo 0. Injertar ese bloque con sus eventos, no cambiar CSK."""
    import b3_formato
    import hdps2
    import ps2hd
    cmn = rb.Afs(str(Path(us or rb.default_us())/'data_cmn.afs'), rb.work_dir('poses_'))
    fuente = cmn.entry(rb.IDS[27]['anm'][1])
    if altura.code_anim(fuente, 0) != 4:
        raise ValueError('banco de espera 199 incompatible')
    o, n, *_ = sm.amb_kids(fuente)[0]
    kids = [(anm[p:p+s], t) for p, s, t, _ in sm.amb_kids(anm)]
    sk, tipo = kids[0]
    destino = hdps2.rev_bsk(sk)
    if b3_formato.bsk_code_list(destino)[0]:
        raise ValueError('codigo 0 ocupado')
    unido, _ = b3_formato.bsk_graft(destino, hdps2.rev_bsk(fuente[o:o+n]), [0], lambda i: i)
    kids[0] = bytes(ps2hd.conv_bsk(unido)), tipo
    return sm.amb_pack(kids)


# Planos de 120 cuadros de los CAM de los donantes revisados. No buscar
# por duracion a secas: tambien hay tecnicas y entradas de 120 cuadros.
PLANOS_WIN = {0: (34,), 2: (1,), 7: (29,), 8: (16,), 10: (7,), 11: (22,),
              12: (15,), 17: (1,), 21: (11,), 27: (13, 14), 28: (8,),
              29: (13,), 32: (11,), 38: (19, 20), 39: (14,), 40: (14,)}


def limites(m, w):
    """Caja de todo el gesto, incluidos cuernos, cola y accesorios."""
    usados = np.unique(m.tris)
    lo, hi = np.full(3, np.inf), np.full(3, -np.inf)
    for i in np.unique(m.vbone[usados]):
        p = m.pos[usados[m.vbone[usados] == i]]
        # La caja local rotada acota incluso las esquinas intermedias.
        rot = w[:, i, :3, :3]
        centro = rot @ ((p.min(0)+p.max(0))/2) + w[:, i, :3, 3]
        radio = np.abs(rot) @ (np.ptp(p, 0)/2)
        lo = np.minimum(lo, (centro-radio).min(0))
        hi = np.maximum(hi, (centro+radio).max(0))
    if not np.isfinite([lo, hi]).all() or np.any(hi <= lo):
        raise ValueError('limites de victoria no validos')
    return lo, hi


def camara_win(raw, donante):
    from studio import studio_core
    cam = studio_core.CamBin(raw)
    indices = PLANOS_WIN.get(donante, ())
    if not indices or any(i >= len(cam.clips) or cam.clips[i].frames != 120 for i in indices):
        raise ValueError('camara de victoria sin identificar: donante %d' % donante)
    return cam, indices


def margen(clip, caja):
    """Minimo margen de las ocho esquinas en las cuatro orillas (4:3)."""
    from itertools import product
    puntos = np.array(list(product(*zip(*caja))))
    peor = 0.
    for j in range(clip.frames):
        ojo = np.array(clip.at('ojo', j))
        frente = unit(np.array(clip.at('objetivo', j))-ojo)
        derecha = unit(np.cross(frente, [0., 1., 0.]))
        arriba = np.cross(derecha, frente)
        roll, = clip.at('roll', j)
        fov, = clip.at('fov', j)
        v = puntos-ojo
        alto = (v @ frente)*np.tan(fov/2)
        if alto.min() <= 0:
            return -100.
        x, y = v @ derecha, v @ arriba
        c, s = np.cos(roll), np.sin(roll)
        peor = max(peor, np.max(abs(x*c+y*s)*.75/alto), np.max(abs(y*c-x*s)/alto))
    return round(float(50*(1-peor)), 3)


def encuadrar(raw, donante, cajas):
    cam, indices = camara_win(raw, donante)
    lo = np.min([c[0] for c in cajas], axis=0)
    hi = np.max([c[1] for c in cajas], axis=0)
    foco = (lo+hi)/2
    # Compartido entre formas. Travelling suave, al final queda un 8 %
    # de margen por lado incluso en el plano mas cercano de la caja.
    dx, dy, dz = (hi-lo)/2
    fov = np.pi/4
    dist = dz + max(.75*dx, dy)/(.84*np.tan(fov/2))
    for i in indices:
        clip = cam.clips[i]
        for canal in clip.keys:
            clip.heads[canal] = (0, 1)
        fin = clip.frames-1
        clip.keys['fov'] = [[0, fov], [fin, fov]]
        clip.keys['roll'] = [[0, 0.], [fin, 0.]]
        clip.keys['objetivo'] = [[j, *foco] for j in (0, fin)]
        clip.keys['ojo'] = [[j, *foco[:2], foco[2]+dist*(1.06+.06*np.cos(np.pi*j/fin))]
                            for j in range(fin+1)]
    salida = cam.build()
    ver, _ = camara_win(salida, donante)
    if any(margen(ver.clips[i], (lo, hi)) < 7.9 for i in indices):
        raise ValueError('recorte en camara de victoria')
    return salida


def sincronizar_xml(raw, normal, codigos):
    kids, clips, _ = leer(raw, codigos[0])
    _, origen, _ = leer(normal, codigos[0])
    sk = bytearray(kids[0][0])
    n, tab = struct.unpack_from('>2I', sk, 16)
    subs = struct.unpack_from('>%dI' % n, sk, tab)
    nuevos = []
    for code in codigos:
        idx = altura.code_anim(raw, code)
        pose = origen[altura.code_anim(normal, code)]
        if idx is None or subs.count(subs[code]) != 1 or clips[idx][3].keys() != pose[3].keys():
            raise ValueError('banco XML incompatible con la pose %#x' % code)
        if clips[idx] != pose:
            struct.pack_into('>H', sk, subs[code], len(clips)+len(nuevos))
            nuevos.append(pose)
    if not nuevos:
        return raw
    kids[0] = bytes(sk), kids[0][1]
    kids[1] = bytes(rb.acm_append(kids[1][0], nuevos)), kids[1][1]
    return sm.amb_pack(kids)


def recuperar_poses(anm, f, codigos):
    """Fichas antiguas: tomar solo los gestos solicitados del CPK local.
    El banco temporal se descarta: no acumular clips ni copiar ramas de ataques.
    """
    import importar
    import sdbh_ataques as ataques
    opt = dict(s.split('=', 1) for s in f.get('preset_opciones', '').split(';') if '=' in s)
    nombres = {0: 'reposo', 0x2a0: 'victoria'}
    opt['poses'] = ','.join(nombres[c] for c in codigos)
    cpk = ataques.abrir(importar.sdbh_cpks())
    elegidas = ataques.cargar_poses(cpk, f['origen_clave'], opt)
    temporal, usados = ataques.animar(anm, None, elegidas)
    poses = {}
    for codigo in codigos:
        if not usados.get(nombres[codigo]):
            raise ValueError('sin gesto de Heroes para '+nombres[codigo])
        _, clips, idx = leer(temporal, codigo)
        poses[codigo] = clips[idx]
    return poses


def pulir_mod(carpeta, us=None, recuperar=False):
    d = Path(carpeta)
    f = ficha(d)
    codigos = seleccion(f)
    if not codigos:
        return []
    grupos = {}
    for modelo, banco in parejas(d, f):
        if banco:
            grupos.setdefault(banco, []).append(render.Model(str(d/modelo)))
    if not grupos:
        return ['Sin banco de movimientos propio']
    cambios, cajas = {}, []

    def leer_local(ruta):
        if not ruta.resolve().is_relative_to(d.resolve()):
            raise ValueError('ruta fuera del mod')
        return ruta.read_bytes()

    def con_espera(raw):
        if (0 in codigos and altura.code_anim(raw, 0) is None and
                f['origen_clave'] == 'SD3' and f['donante'] == 27):
            return completar_espera(raw, us)
        return raw

    try:
        for banco, modelos in grupos.items():
            ruta = d/banco
            raw = leer_local(ruta)
            original = con_espera(raw)
            # El 202 no tenia codigo 0 al importar; el 199 solo aporta el
            # hueco de espera, no los giros FTWK de Eis.
            recuperar_codigos = codigos if recuperar else ([0] if original is not raw else [])
            poses = recuperar_poses(original, f, recuperar_codigos) if recuperar_codigos else None
            nuevo = pulir(original, modelos, f.get('id', 44), codigos, f['origen_clave'] == 'SD4', poses)
            cambios[ruta] = nuevo
            if 0x2a0 in codigos:
                _, clips, idx = leer(nuevo, 0x2a0)
                datos = serie(clips[idx])
                cajas.extend(limites(m, mundo(m, datos)) for m in modelos)
        bancos = f['moveset'] if isinstance(f['moveset'], list) else [f['moveset']]
        for num, banco in enumerate(bancos, 1):
            xml = d/'moveset'/('xml_forma%d.bin' % num)
            if xml.is_file() and d/banco in cambios:
                cambios[xml] = sincronizar_xml(con_espera(leer_local(xml)), cambios[d/banco], codigos)
        if cajas and f.get('camara'):
            for ruta in {d/f['camara'], d/'moveset/xml_camara.bin'}:
                if ruta.is_file():
                    cambios[ruta] = encuadrar(leer_local(ruta), f['donante'], cajas)
    except ValueError as ex:
        return ['Poses sin cambio: '+str(ex)]
    for ruta, nuevo in cambios.items():
        ruta.write_bytes(nuevo)
    return ['Poses comprobadas %s: %s' % (', '.join(hex(c) for c in codigos),
                                         ', '.join(str(p.relative_to(d)) for p in cambios))]


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('mod', type=Path)
    ap.add_argument('--salida', required=True, type=Path)
    ap.add_argument('--us', type=Path, help='directorio HD con data_cmn.afs para completar la espera de Eis')
    ap.add_argument('--recuperar-poses', action='store_true',
                    help='releer los gestos de Heroes para fichas antiguas con poses del donante')
    args = ap.parse_args()
    ficha(args.mod)
    if args.salida.resolve().is_relative_to(args.mod.resolve()):
        ap.error('usa otra carpeta fuera de la fuente')
    shutil.copytree(args.mod, args.salida)
    mensajes = pulir_mod(args.salida, args.us, args.recuperar_poses)
    print(*mensajes, sep='\n')
    sys.exit(int(not all(x.startswith('Poses comprobadas') for x in mensajes)))
