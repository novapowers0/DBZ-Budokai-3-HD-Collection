"""Banco privado de combate de Heroes. No escribe en el juego ni en los CPK.

Partir de la ficha ya calibrada y de su #CCM. Los codigos comunes se injertan
solo en el CSK de ese luchador. AP, HR, limites y posiciones siguen en tiempo HD.
No generar ni sincronizar aqui los bancos opcionales de cinematica.
"""
from pathlib import Path
import struct
import sys

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'mod center hd'))
import b3_formato
import capsulas as ca
import hdps2
import ps2hd
import roster_build as rb
import cinematica
import colores
import sdbh_idle as idle
import sdbh_model as sm
import sdbh_motion as motion


CMN = 'character/motion/cmn/CMN_PLUS.emb'
# Movimientos elegidos tras comparar las tres poses de cada codigo de 165
# y las series del banco comun. No se asignan las recuperaciones en pareja,
# los rebotes contra pared ni las acrobacias para las que no hay pareja EAN.
COMUN = {
    2: 202,
    3: 1, 4: 2, 5: 1, 6: 2, 7: 3, 8: 4, 9: 5, 10: 5, 11: 11, 12: 6, 13: 6, 14: 12,
    0x12: 3, 0x13: 4, 0x14: 3, 0x15: 4, 0x18: 202,
    0x22: 185, 0x23: 184, 0x24: 187, 0x27: 184, 0x2a: 186, 0x2d: 185,
    0x30: 180, 0x31: 181, 0x32: 159, 0x33: 182, 0x34: 183, 0x35: 165,
    0x40: 184, 0x41: 185, 0x42: 203, 0x43: 181, 0x44: 183, 0x45: 185, 0x46: 182,
    0x5f: 206, 0x7c: 154, 0x80: 150, 0x8a: 151,
    0x103: 67, 0x104: 68, 0x105: 71, 0x106: 0, 0x107: 70, 0x109: 67,
    0x122: 194, 0x123: 194, 0x124: 195, 0x12a: 195, 0x145: 194,
}
# Las reacciones B3 estan en dos grupos (frente/dorso y costados). El #ACM
# invierte los dos costados respecto a la tabla de codigos de #CSK.
for _i, _src in enumerate((156, 162, 174, 168)):
    for _j in range(6):
        COMUN[0x47 + _i*6 + _j] = _src + _j
for _i, _src in enumerate((165, 159, 177)):
    for _j in range(3):
        COMUN[0x60 + _i*3 + _j] = _src + _j
for _i in range(12):
    COMUN[0x70 + _i] = 203 if _i % 6 < 3 else 204
COMUN.update({k + 0x100: v for k, v in list(COMUN.items()) if k < 0x80 and k + 0x100 not in COMUN})
BUCLES = {2, 3, 4, 0xa, 0xd, 0x12, 0x13, 0x18, 0x24, 0x2a, 0x102, 0x106, 0x10a, 0x10d,
          0x112, 0x113, 0x118, 0x124, 0x12a}


def global_hd(us):
    cmn = rb.Afs(str(Path(us)/'data_cmn.afs'), rb.work_dir('sdbh_cmn_'))
    partes = list(b3_formato.kids(cmn.entry(165), '>'))
    sk, = [x for x, _ in partes if x.startswith(b'#CSK')]
    acm = next(x for x, _ in partes if x.startswith(b'#ACM'))
    anims = rb.acm_read(acm)[1]
    if len(anims) != 359:
        raise ValueError('Banco de movimientos comunes HD no reconocido')
    return hdps2.rev_bsk(sk), anims


def ordenes(cam):
    inicio, n = ca.ccm_child(cam)
    cc = cam[inicio:inicio+n]
    out = {}
    for off, _ in ca.ccm_blocks(cc):
        w = struct.unpack_from('>16H', cc, off)
        # Los movimientos de hiper, transformacion y definitiva no son combos.
        if w[1] not in (1, 2, 3, 5, 6, 8) or w[5] & 12 or w[8] not in (0, 65535):
            continue
        for k in w[12:]:
            if 0x200 <= k < 0x380:
                out[k] = w[1]
    return out


def lineas(bsk, k, tipo):
    # Como b3_formato.bsk_aps, pero copia solo las del tipo pedido: hay codigos con tablas enormes de otros tipos (156 de 246 s de una fabrica).
    _, n, o = struct.unpack_from('<3I', bsk, b3_formato.bsk_code_list(bsk)[k] + 0x24)
    r = []
    for i in range(n):
        t, nl, d = struct.unpack_from('<HHI', bsk, o + 8 * i)
        if t == tipo:
            r += [bytes(bsk[d + 16 * j:d + 16 * j + 16]) for j in range(nl)]
    return r


def reloj_ki(bsk, k, especial):
    eventos = [struct.unpack_from('<H2xII', l) for l in lineas(bsk, k, 7)]
    if especial:
        # AP7/4: el codigo del proyectil, no el del destello previo o su fin.
        tiros = [f for f, t, v in eventos if t == 4 and v in especial['cst']]
    else:
        tiros = [f for f, t, v in eventos if t == 0 and v in (0, 1)]
    return tiros


REPOSO = {}    # {clip: {hueso: giro}} para huesos principales sin giro propio en el clip


def muestrear(clip, nombres, tiempos):
    """Cuaterniones locales de Heroes sobre los ejes HD, antes de cuantizar."""
    rot = {}
    for bone in clip.bones:
        s = sm.sdbh_suffix(bone.name)
        if s not in nombres or cinematica.helper(s):
            continue
        ct = next((ct for ct in bone.ctrls if ct.canal == 1), None)
        if ct is not None:
            rot[s] = motion.muestras(ct, tiempos, True) * [-1, -1, 1, 1]
    for s, v in REPOSO.get(clip.name, {}).items():    # hueso principal sin giro propio: se queda en el reposo de su esqueleto
        rot.setdefault(s, np.tile(v, (len(tiempos), 1)) * [-1, -1, 1, 1])
    if not {'WAIST', 'CHEST', 'HEAD', 'RARM1', 'LARM1', 'RLEG1', 'LLEG1'} <= rot.keys():
        raise ValueError('Pose incompleta en ' + clip.name)
    return rot


def mezclar(a, b, peso):
    u = np.asarray(peso)[:, None]
    u = u*u*(3-2*u)
    signo = np.where((a*b).sum(1, keepdims=True) < 0, -1., 1.)
    return idle.unit(a*(1-u) + b*signo*u)


def pista(q, raw):
    # Dos claves tambien en los giros fijos: una sola pierde la pieza en HD.
    v = motion.angulos_b3(q * [-1, -1, 1, 1])
    ids = (0, len(v)-1) if np.all(v == v[0]) else range(len(v))
    return (raw[:8] if raw else bytes(8)) + struct.pack('>I', len(ids)) + b''.join(
        struct.pack('>4H', j, *v[j]) for j in ids)


def impactos(bsk, k):
    # Varias cajas del mismo contacto no son varios gestos. Mantener todos los
    # registros de juego, agrupar solo para buscar la pose que ha de llegar.
    out = []
    for l in lineas(bsk, k, 1):
        f, hr = struct.unpack_from('<H2xH', l)
        if hr == 65535 or not l[3]:
            continue
        if not out or f - out[-1][0] >= 6:
            out.append((f, l[10]))
    return out


def golpes(bsk, k, boton):
    contactos = impactos(bsk, k)
    # Puntos de extension maxima medidos por FK respecto de la cintura. El salto
    # de la sobat doble 123 ya contiene dos patadas; no repetir la preparacion.
    if [h for _, h in contactos] == [5, 4]:
        return [(123, [(f, x) for (f, _), x in zip(contactos, (15, 40))])]
    gestos = []
    for j, (f, h) in enumerate(contactos):
        if h == 4:
            idx, pico = 126, 18
        elif h == 5 or (boton == 2 and h not in (8, 9, 14, 15)):
            idx, pico = ((121, 16), (120, 16), (119, 20), (122, 20))[(k+j) % 4]
        elif h in (8, 14):
            idx, pico = (112, 9) if f < 14 else (125, 19)
        elif h in (9, 15):
            idx, pico = ((114, 10), (115, 12), (116, 13), (118, 12))[(k+j) % 4]
        elif h == 18:
            idx, pico = 113, 11
        else:
            idx, pico = 128, 19
        gestos.append((idx, [(f, pico)]))
    return gestos


def secuencia(partes, n, nombres):
    """Retimar cada tramo por separado. Los extremos de la mezcla de dos
    gestos consecutivos caen fuera de los cuadros de contacto."""
    t = np.arange(n)
    prev, rot, informe = None, {}, []
    for clip, anclas in partes:
        puntos = [(0, 0), *anclas, (n-1, clip.frames-1)]
        # Algunos enlaces arrancan ya en contacto. El golpe del cuadro
        # cero (o final) sustituye ese extremo, no se retrasa un cuadro.
        if anclas and anclas[0][0] == 0:
            puntos.pop(0)
        if anclas and anclas[-1][0] == n-1:
            puntos.pop()
        if any(b <= a or d < c for (a, c), (b, d) in zip(puntos, puntos[1:])):
            raise ValueError(f'Reloj inválido {clip.name} {puntos}')
        if prev is not None:
            puntos[0] = (prev, 0)
        x, y = zip(*puntos)
        q = muestrear(clip, nombres, np.interp(t, x, y))
        if prev is None:
            rot = q
        else:
            # Al alternar patadas, las dos preparaciones pueden pasar por
            # hemisferios opuestos. Interpolar dos poses moviles ahi daba un
            # salto de casi 160 grados. Enlazar la retirada del primer golpe
            # con el armado del segundo por un solo arco corto, con ambas
            # poses de contacto fijas y un cuadro de margen a cada lado.
            f = anclas[0][0]
            a, b = prev+1, f-1
            for s in rot.keys() & q.keys():
                left, right = rot[s], q[s]
                left[a:b] = mezclar(np.tile(left[a],(b-a,1)),right[b],np.arange(b-a)/(b-a))
                left[b:] = right[b:]
        informe.append(dict(clip=clip.name, muestras=clip.frames, hd_ean=puntos))
        if anclas:
            prev = anclas[-1][0]
    return rot, informe


def suavizar(q, fijos):
    # Solo en cambios bruscos al comprimir gestos; no mover el cuadro AP.
    umbral = np.cos(np.radians(55/2))
    for _ in range(12):
        pasos = abs((q[1:]*q[:-1]).sum(1)) < umbral
        if not pasos.any():
            break
        idx = np.flatnonzero(pasos[:-1] | pasos[1:])+1
        idx = idx[~np.isin(idx, fijos)]
        a = q[idx-1]; b = q[idx+1]; mid = q[idx]
        a *= np.where((a*mid).sum(1,keepdims=True) < 0, -1, 1)
        b *= np.where((b*mid).sum(1,keepdims=True) < 0, -1, 1)
        q[idx] = idle.unit(a + 2*mid + b)
    return q


def animacion(base, partes, espera, loop, volver):
    flags, autor, n, bones = base
    rot, informe = secuencia(partes, n, bones)
    fijos = [f for _, anclas in partes for f, _ in anclas]
    nuevo = dict(bones)
    for s, q in rot.items():
        if loop:
            q = idle.ciclo(q, True)
        elif volver and (s, 0) in espera:
            # Desarmar hacia la propia espera, no hacia la del donante. Respetar
            # el primer y el ultimo contacto incluso si la recuperacion es corta.
            ini, fin = fijos[0], fijos[-1]
            if ini > 1 and fin < n-2:
                t = np.arange(n)
                u = np.maximum(1-t/min(4, ini), 1-(n-1-t)/min(10, n-1-fin))
                q = mezclar(q, espera[s, 0][0], np.clip(u, 0, 1))
        nuevo[s] = [pista(suavizar(q, fijos), bones[s][0]), bones[s][1]]
    return (flags & ~16, autor, n, nuevo), informe


def codigos_entrada(cam, capsula):
    inicio, n = ca.ccm_child(cam)
    cc = cam[inicio:inicio+n]
    return sorted({k for off, _ in ca.ccm_blocks(cc) if ca.w(cc, off, 8) == capsula
                   for k in struct.unpack_from('>4H', cc, off+24) if k not in (0, 65535)})


def restaurar_ordenes(anm, original, codigos, forma):
    """Retirar el waza normal del importador. Reenlazar a los clips que ya
    están calibrados en la copia, sin trasladar el autor ni la altura del disco.
    La entrada/victoria ordinaria tiene dos variantes *por forma* en US
    (821178B0, 8211C3B8). No son las variantes de rival específico.
    """
    partes = list(b3_formato.kids(anm, '>'))
    sk = bytearray(hdps2.rev_bsk(partes[0][0]))
    hd = hdps2.rev_bsk(b3_formato.kids(original, '>')[0][0])
    t, th = map(b3_formato.bsk_code_list, (sk, hd))
    for k in codigos:
        if not t[k] or not th[k] or b3_formato.bsk_aps(sk, k) != b3_formato.bsk_aps(hd, k):
            raise ValueError(f'La orden {k:03X} no coincide con la original')
        sk[t[k]:t[k]+4] = hd[th[k]:th[k]+4]
    variantes = {}
    for origen in (0x280, 0x2a0):
        for variante in (0, 1):
            k = origen + 2*forma + variante
            ref = origen + variante if origen == 0x280 and t[origen+variante] else origen
            if not t[k] or not t[ref]:
                continue
            sk[t[k]:t[k]+4] = sk[t[ref]:t[ref]+4]
            variantes[f'{k:03X}'] = struct.unpack_from('<HH', sk, t[k])
    partes[0] = (bytes(ps2hd.conv_bsk(sk)), partes[0][1])
    return b3_formato.amb_hd(partes), variantes


def plan_confirmado(cam, sk, forma):
    # US 82103B10 / 82103C48 / 82103E08. El bit de aire añade 256,
    # no convierte un paso hacia delante en un ascenso (antiguo 103 -> 67).
    plan = {2: (202, 'defensa'), 3: (1, 'paso'), 4: (2, 'paso')}
    # US 821068D8 / 82106A78: 64 o 112 + subíndice de reacción en +6142.
    # Conservar la dirección y el derribo HD; solo gestos frontales cortos.
    for i in range(6):
        plan[0x47+i] = (156+i, 'reaccion')
        plan[0x70+i] = (203 if i < 3 else 204, 'bloqueo')
    plan.update({k+256:v for k,v in list(plan.items())})
    plan[0x2c0+forma] = (34, 'derrota')  # 8211C3B8, rama perdedor
    # 82108A88: primera pareja del nodo #CCM, o +100h si w13 es cero.
    o, n = ca.ccm_child(cam)
    cc = cam[o:o+n]
    tabla = b3_formato.bsk_code_list(sk)
    for a, _ in ca.ccm_blocks(cc):
        w = struct.unpack_from('>16H', cc, a)
        if w[1] not in (1, 2, 8) or w[5] & 12 or w[8] not in (0, 65535):
            continue
        for k in (w[12], w[13] or w[12]+256):
            if not (0x200 <= k < 0x380 and tabla[k]):
                continue
            if w[1] == 8:
                if len(reloj_ki(sk,k,None)) == 1 and not lineas(sk,k,1):
                    plan[k] = (None, 'ki')
            else:
                hits = impactos(sk,k)
                if len(hits) == 1 and hits[0][1] in ((8,9,14,15) if w[1] == 1 else (4,5)):
                    plan[k] = (None, 'combo')
    return plan


def gesto_controlado(base, partes, grupo, sk, k):
    """Mantener los apoyos y las ventanas físicas del esqueleto nativo.
    En las cajas activas conservar incluso la orientación de brazos y manos.
    """
    flags, autor, n, bones = base
    datos = idle.serie(base)
    rot, informe = secuencia(partes, n, bones)
    t = np.arange(n)
    loop = grupo in ('paso','defensa')
    peso = np.ones(n) if loop else np.minimum(1, np.minimum(t,n-1-t)/5)
    if grupo == 'combo':
        for l in lineas(sk, k, 1):
            f = struct.unpack_from('<H',l)[0]
            peso = np.minimum(peso, np.maximum(0, abs(t-f)-3)/5)
    elif grupo == 'ki':
        # Alinear la boca del disparo con la salida común de HD.
        peso = np.minimum(peso, np.maximum(0, abs(t-reloj_ki(sk,k,None)[0])-1)/5)
    nuevo = dict(bones)
    # Los pasos y los gestos de dolor no mueven cadera, muslos ni pies.
    for s, q in rot.items():
        if (s,0) not in datos or not (s in ('STMC','CHEST','HEAD','NECK') or
                s.startswith(('RARM','LARM','RCHN','LCHN','RHAND','LHAND'))):
            continue
        if loop:
            q = idle.ciclo(q, True)
        else:
            # Limitar la desviación respecto al giro del nativo para evitar
            # invertir un hombro al pasar por el hemisferio opuesto.
            ref = datos[s,0]
            ang = 2*np.arccos(np.clip(abs((q*ref).sum(1)),0,1))
            u = np.minimum(peso, np.radians(42)/np.maximum(ang,1e-6))
            q = mezclar(ref,q,u)
        fijos = np.flatnonzero(peso == 0)
        q = suavizar(q, fijos)
        if np.any(abs((q[1:]*q[:-1]).sum(1)) < np.cos(np.radians(30))):
            continue  # conservar este canal si ya hay un salto en las anclas
        nuevo[s] = [pista(q,bones[s][0]),bones[s][1]]
    return (flags,autor,n,nuevo), informe


def convertir(raw, cam, globales, cm, propios, especiales, *, prudente=True, forma_confirmada=None):
    bloques, ac, guardia = idle.leer(raw)
    espera = idle.serie(ac[guardia])
    bsk = hdps2.rev_bsk(bloques[0][0])
    global_sk, global_ac = globales
    tabla, tabla_g = map(b3_formato.bsk_code_list, (bsk, global_sk))
    cmds = ordenes(cam)
    plan = plan_confirmado(cam, bsk, forma_confirmada) if forma_confirmada is not None else None
    injertos = [k for k in sorted(COMUN) if k < len(tabla) and not tabla[k] and tabla_g[k]
                and struct.unpack_from('<H', global_sk, tabla_g[k]+2)[0] == 0]
    # Una dirección en CSK no prueba la acción que la selecciona. Dejar
    # intacta la búsqueda en el banco común salvo en el ensayo histórico.
    if plan is not None:
        injertos = [k for k in plan if not tabla[k] and tabla_g[k]
                    and struct.unpack_from('<H', global_sk, tabla_g[k]+2)[0] == 0]
    unido, nhr = ((bsk, 0) if prudente and plan is None or not injertos else
                  b3_formato.bsk_graft(bsk, global_sk, injertos, lambda i: i))
    if nhr:
        raise ValueError('Injerto comun con impactos propios inesperados')
    sk = bytearray(unido)
    tabla = b3_formato.bsk_code_list(sk)
    nuevos, informe, cache = [], {}, {}
    pedidos = set(COMUN) | cmds.keys() | especiales.keys()
    # La receta original de SD4 solo pidió victoria. El banco pulido añadió
    # FTWK, pero dejó los dos arranques del donante en 280 y 281.
    entrada = next((p for p in propios if p.name == 'SD4_OPN_BOSS_ACT'), None)
    if entrada is not None:
        pedidos.update((0x280, 0x281))
    pedidos.update(k for k in range(0x2a0, 0x3d8) if k % 256 in range(0xc0, 0xd8) and k < len(tabla) and tabla[k])
    pedidos.update(k for k in (0xea, *range(0xf4, 0x100)) if tabla[k])
    if prudente:
        pedidos = set(especiales)
        pedidos.update(k for k,v in cmds.items() if v == 8 and tabla[k]
                       and len(reloj_ki(sk,k,None)) == 1 and not lineas(sk,k,1))
    if plan is not None:
        pedidos = set(plan) | set(especiales)
    for k in sorted(pedidos):
        sub = tabla[k]
        if not sub:
            if k in cmds or k in especiales or k in injertos:
                raise ValueError(f'No existe el estado {k:03X}')
            continue
        idx, pool, limite = struct.unpack_from('<HHI', unido, sub)
        if pool not in (0, 3):
            raise ValueError(f'Banco inesperado {k:03X}: {pool}')
        base = (ac if pool == 3 else global_ac)[idx]
        if pool == 0:
            # Conservar el reloj y desplazamiento HD; solo transportar los canales
            # que conoce la tabla de nombres de este luchador.
            base = (*base[:3], {s: base[3].get(s, [None, None]) for s in ac[guardia][3]})
        n = base[2]
        if k in especiales:
            spec, clip, marcas = especiales[k]
            tiros = reloj_ki(sk, k, spec)
            if len(tiros) != 1:
                raise ValueError(f'{k:03X}: salidas AP7 {tiros}')
            partes = [(clip, [(round(x*tiros[0]), y) for x, y in marcas])]
            grupo = 'especial'
        elif plan is not None and plan[k][0] is not None:
            src, grupo = plan[k]
            partes = [(cm[src], [])]
        elif k in (0x280, 0x281) and entrada is not None:
            partes, grupo = [(entrada, [])], 'entrada'
        elif k in COMUN:
            partes = [(cm[COMUN[k]], [])]
            low = k % 256
            grupo = ('defensa' if low in (2, 0x18) or 0x70 <= low < 0x7c
                     else 'paso' if low < 0x18 else 'reaccion')
        elif k % 256 in range(0xc0, 0xd8) and k >= 0x200:
            h = k % 256
            if h >= 0xd0:
                saludo = next((p for p in propios if 'APPEAL' in p.name and p.frames > 2), None)
                if saludo is None:
                    raise ValueError('Falta el saludo propio de Heroes')
                partes, grupo = [(saludo, [])], 'saludo'
            else:
                partes, grupo = [(cm[184 if h < 0xc8 else 35], [])], 'derrota'
        elif cmds.get(k) == 5:
            # La comprobacion del agarre y la pareja SPX son indivisibles.
            # CMN_COMBO_A/D es un intercambio de golpes; no sirve de proyeccion.
            continue
        elif cmds.get(k) == 8:
            tiros = reloj_ki(sk, k, None)
            eventos = [struct.unpack_from('<H2xII', l) for l in lineas(sk,k,7)]
            if not tiros and eventos[:2] == [(11,1,10),(26,3,27)]:
                # Preparación de la ráfaga (248/348 de Cooler). La salida
                # pertenece a la orden siguiente; aquí no crear un proyectil.
                partes, grupo = [(cm[140], [(11,12),(26,36)])], 'carga'
            elif len(tiros) != 1:
                raise ValueError(f'Rafaga {k:03X} sin salida unica: {tiros}')
            else:
                f = tiros[0]
                idx_ki, pico = (140, 60) if f >= 14 else (142, 7)
                partes, grupo = [(cm[idx_ki], [(f, pico)])], 'ki'
        else:
            gestos = golpes(sk, k, cmds.get(k))
            if not gestos:
                raise ValueError(f'No hay contacto en {k:03X}')
            partes, grupo = [(cm[i], anclas) for i, anclas in gestos], 'combo'
        loop = grupo in ('paso','defensa') if plan is not None else k in BUCLES
        key = (idx, pool, loop, tuple((clip.name, tuple(m)) for clip, m in partes))
        if plan is not None and grupo == 'combo':
            key += (tuple(bytes(l) for l in lineas(sk,k,1)),)
        if key not in cache:
            if plan is not None and grupo != 'especial':
                clip, tramos = gesto_controlado(base, partes, grupo, sk, k)
            else:
                clip, tramos = animacion(base, partes, espera, loop, grupo in ('combo','ki','especial'))
            cache[key] = (len(ac)+len(nuevos), tramos)
            nuevos.append(clip)
        numero, tramos = cache[key]
        if any(r['indice'] != numero and tabla[int(c, 16)] == sub for c,r in informe.items()):
            raise ValueError(f'Dos poses para un mismo estado {k:03X}')
        struct.pack_into('<HH', sk, sub, numero, 3)
        informe[f'{k:03X}'] = dict(grupo=grupo, indice=numero, antes=[pool,idx], cuadros=n,
                                   limite=limite, bucle=loop, tramos=tramos)
    bloques[0] = (bytes(ps2hd.conv_bsk(sk)), bloques[0][1])
    bloques[1] = (bytes(rb.acm_append(bloques[1][0], nuevos)), bloques[1][1])
    final = b3_formato.amb_hd(bloques)
    validar(raw, final, informe, globales)
    return final, informe


def validar(raw, final, informe, globales):
    """Releer la salida. Tambien verificar codigos NO solicitados y todo HR."""
    sk_g, ac_g = globales
    bloques, ac, _ = idle.leer(raw)
    nuevos, clips, _ = idle.leer(final)
    sk0, sk = [hdps2.rev_bsk(x[0][0]) for x in (bloques, nuevos)]
    if clips[:len(ac)] != ac or bloques[2:] != nuevos[2:]:
        raise ValueError('Se ha alterado un clip anterior o una capa HD')
    t0, tab, tg = map(b3_formato.bsk_code_list, (sk0, sk, sk_g))
    if sk0[b3_formato.bsk_head(sk0)[3]:] != sk[b3_formato.bsk_head(sk)[3]:]:
        raise ValueError('Diferencia en reacciones HR')
    for k, a in enumerate(tab):
        r = informe.get(f'{k:03X}')
        src, old = (sk_g, tg[k]) if r and not t0[k] else (sk0, t0[k])
        if bool(a) != bool(old) or (a and (src[old+4:old+40] != sk[a+4:a+40] or
                                          b3_formato.bsk_aps(sk,k) != b3_formato.bsk_aps(src,k))):
            raise ValueError(f'{k:03X}: cambios de eventos')
        if not r:
            if a and sk[a:a+4] != src[old:old+4]:
                raise ValueError(f'{k:03X}: cambio fuera del plan')
            continue
        if struct.unpack_from('<HH', sk, a) != (r['indice'], 3):
            raise ValueError(f'{k:03X}: enlace')
        cl = clips[r['indice']]
        pool, i = r['antes']
        base = (ac if pool else ac_g)[i]
        if cl[1:3] != base[1:3] or any(v[1] != base[3].get(s,[None,None])[1] for s,v in cl[3].items()):
            raise ValueError(f'{k:03X}: reloj, autor o desplazamiento')
        for s, (g, _) in cl[3].items():
            if g and struct.unpack_from('>I', g, 8)[0] < 2:
                raise ValueError(f'{k:03X}/{s}: giro sin tramo')


def arte_especial(cpk, spec):
    """Lee el atlas y los emisores del EFF emparejado con el gesto seleccionado."""
    from sdbh_escena import emisores, leer_emb
    origen = spec['origen'].removesuffix('_CHARA.emb') + '_EFF.emb'
    datos = cpk.get(origen)
    from xeno_binary import Reader  # noqa: PLC0415 (paquete de conversion)
    r = Reader(datos, origen)
    recursos = {}
    for i, (name, _) in enumerate(leer_emb(datos)):
        a = r.u32(24)+8*i
        recursos[name] = r.span(a + r.u32(a), r.u32(a+4))
    pic, = [name for name in recursos if name.upper().endswith('_PIC.EMB')]
    fotos = leer_emb(recursos[pic])
    efectos = {name[:-4].rsplit('_', 1)[-1]: list(emisores(data))
               for name, data in recursos.items() if name.lower().endswith('.emp')}
    return [im for _, im in fotos], efectos


def arte_kill_driver(cpk, spec):
    fotos, efectos = arte_especial(cpk, spec)
    for k, ids in [('CAG', {1, 3, 8}), ('HIT', {2, 5})]:
        if not ids <= {e['textura'] for e in efectos[k]}:
            raise ValueError('Version de EMP desconocida: ' + k)
    return fotos, efectos


def kill_driver(bsp, cpk, spec):
    """Trasladar los dibujos de CAG/HIT a copias de los emisores compatibles.
    No se escribe sobre los ACE o las imagenes que comparte el resto del BSP.
    Solo admite la distribucion del especial 137. No usar para la definitiva.
    """
    if (spec['id'], spec['capsula'], spec['cst'], spec['cse']) != ('KILL_D', 137, [0], [4]):
        raise ValueError('Se requiere Kill Driver sobre el especial 137')
    import colorsys
    fotos, emp = arte_kill_driver(cpk, spec)
    color, = [e['rgba'] for e in emp['CAG'] if e['nodo'] == 'Flash_Spgya0']
    hue = round(colorsys.rgb_to_hsv(*color[:3])[0]*360)
    rutas = {31: 8, 32: 1, 47: 3, 48: 8, 51: 5, 52: 2}
    return efecto_especial(bsp, spec, fotos, emp, hue, rutas, tintar=(1, 2, 8), tiras=(1,), tls=True)


def efecto_especial(bsp, spec, fotos, emp, hue, rutas, *, tintar=(), tiras=(), tls=False, disperso=False):
    """Adaptar celdas PIC al atlas HD. Solo se editan nodos de copias privadas.

    Las rutas son de índice AZT antiguo a índice PIC observado en el EMP.
    Se conservan las UV, los tiempos y la física del especial de combate.
    """
    from PIL import Image
    if not rutas or not set(rutas.values()) <= {e['textura'] for ls in emp.values() for e in ls}:
        raise ValueError('El EMP no usa los dibujos previstos')
    top = list(b3_formato.kids(bsp, '>'))
    counts = [len(b3_formato.kids(top[i][0], '>')) for i in (0, 1)]
    # Adaptar primero las rampas y aislar las referencias de esta tecnica.
    propio, _ = colores.retint_tecnica(bsp, hue, spec['cst'], spec['cse'])
    nuevos = list(b3_formato.kids(propio, '>'))
    amb = [list(b3_formato.kids(nuevos[i][0], '>')) for i in (0, 1)]
    bancos = [*amb, nuevos]
    _, a, i = max((len(b3_formato.azt_entries(x)), a, i) for a, bank in enumerate(bancos)
                  for i, (x, _) in enumerate(bank) if x[:4] == b'#AZT')
    z, tipo = bancos[a][i]
    orig = (list(b3_formato.kids(top[a][0], '>')) if a != 2 else top)[i][0]
    offsets = b3_formato.azt_entries(orig)
    items = []
    for old, h in rutas.items():
        img = Image.fromarray(fotos[h]).convert('RGBA')
        if disperso:
            items.append((np.array(img), 0, img.size))
            continue
        alto, ancho = b3_formato.azt_image(orig, old).shape[:2]
        if h in tiras:
            # H1 contiene cuatro rayos en horizontal. Reordenarlos para la UV
            # del destello HD de cuatro celdas, sin partir rayos por la mitad.
            w, l = img.width//4, img.height
            mosaico = Image.new('RGBA', (2*w, 2*l))
            for j in range(4):
                mosaico.paste(img.crop((j*w, 0, (j+1)*w, l)), ((j%2)*w, (j//2)*l))
            img = mosaico
        img = np.array(img.resize((ancho, alto), Image.Resampling.LANCZOS))
        if h in tintar:
            img = b3_formato.hue_image(img, hue)
        items.append((img, old, struct.unpack_from('>HH', orig, offsets[old]+16)))
    z, dest = b3_formato.azt_append(z, items)
    if disperso:
        # En A16 los indices externos empiezan en 31. Ampliar la tabla los
        # capturaria para otros ataques. Usar solo celdas vacias sin lectores.
        reservados = set()
        for bank in amb:
            for ace, _ in bank:
                if ace[:4] != b'#ACE':
                    continue
                for off in colores._ace_nodes(ace):
                    if struct.unpack_from('>H', ace, off+4)[0] == 2:
                        for pos in (off+0xa4, off+0xc4):
                            if pos+4 <= len(ace):
                                reservados.add(struct.unpack_from('>I', ace, pos)[0])
        tab = amb[0][0][0]
        n, inicio = struct.unpack_from('>II', tab, 8)
        for p in range(inicio, inicio+240*n, 240):
            reservados.update(struct.unpack_from('>HH',tab,p+0x48))
        libres = [j for j,off in enumerate(offsets) if not off and j not in reservados]
        if len(libres) < len(dest) or dest[0] != len(offsets):
            raise ValueError(f'No hay celdas privadas suficientes: {libres}, altas {dest}')
        idx = struct.unpack_from('>I', z, 20)[0]
        z = bytearray(z)
        for j,off in zip(libres, b3_formato.azt_entries(z)[len(offsets):]):
            struct.pack_into('>I', z, off, j)
            struct.pack_into('>I', z, idx+4*j, off)
        struct.pack_into('>I', z, 16, len(offsets))
        z, dest = bytes(z), libres[:len(dest)]
    bancos[a][i] = (z, tipo)
    cambio = dict(zip(rutas, dest))
    # retint_tecnica puede haber asignado indices intermedios a las laminas
    # saturadas. Leer el indice ANTERIOR de cada nodo por el enlace del registro.
    usados = set()
    registro = []
    for a, size, campo, links in ((0, 240, 18, (0x34, 0x5c, 0x68, 0x78, 0xb4)), (1, 208, 106, (0x5c,))):
        antiguo = list(b3_formato.kids(top[a][0], '>'))
        x = antiguo[0][0]
        y = amb[a][0][0]
        n, base = struct.unpack_from('>II', x, 8)
        for p in range(base, base+size*n, size):
            if struct.unpack_from('>H',x,p+campo)[0] not in spec['cst' if a == 0 else 'cse']:
                continue
            for lk in links:
                if lk == 0x68 and struct.unpack_from('>H',x,p+16)[0] != 1:
                    continue
                src, before = struct.unpack_from('>HH', x, p+lk)
                after = struct.unpack_from('>H', y, p+lk+2)[0]
                bank = a if src == 2 else 1
                if src not in (1,2) or after < counts[bank] or (bank, after) in usados:
                    continue
                usados.add((bank,after))
                old = b3_formato.kids(top[bank][0], '>')[before][0]
                data, kind = amb[bank][after]
                data = bytearray(data)
                for off in colores._ace_nodes(old):
                    if struct.unpack_from('>H', old, off+4)[0] != 2:
                        continue
                    for campo_tex in (0xa0, 0xc0):
                        if off+campo_tex+8 > len(old):
                            continue
                        cnt, t = struct.unpack_from('>II', old, off+campo_tex)
                        # El ACE de humo de TLS conserva el indice con cnt=0;
                        # respetar su doble direccionamiento probado en TLS02.
                        if cnt not in ((1,) if campo_tex == 0xa0 and not tls else (0, 1)):
                            continue
                        if t not in cambio:
                            if not tls and campo_tex == 0xa0 and t < 0x10000:
                                break
                            continue
                        pos = off+campo_tex+4
                        struct.pack_into('>I', data, pos, cambio[t])
                        registro.append(dict(banco=bank, ace=after, pos=pos, hd=t, ean_pic=rutas[t], nuevo=cambio[t]))
                        break
                amb[bank][after] = (bytes(data),kind)
    if set(cambio) != {r['hd'] for r in registro}:
        raise ValueError(f'No se han enlazado todos los dibujos: {registro}')
    if tls:
        _carga_tls(amb, top, counts, registro)
    for a in (0,1):
        nuevos[a] = (b3_formato.amb_hd(amb[a]), nuevos[a][1])
    final = b3_formato.amb_hd(nuevos)
    tablas = list(b3_formato.kids(final, '>'))
    tablas = [list(b3_formato.kids(tablas[a][0], '>')) for a in (0,1)] + [tablas]
    for a in (0,1):
        original = b3_formato.kids(top[a][0], '>')
        if any(tablas[a][j] != original[j] for j in range(1,counts[a])
               if not (tls and (a,j) == (1,2)) and original[j][0][:4] != b'#AZT'):
            raise ValueError('Emisor anterior cambiado')
    if rb.bsp_efectos_gaps(final)[0] != rb.bsp_efectos_gaps(bsp)[0]:
        raise ValueError('La conversion altera enlaces de otras tecnicas: '+str(set(rb.bsp_efectos_gaps(final)[0])-set(rb.bsp_efectos_gaps(bsp)[0])))
    for r in registro:
        data = tablas[r['banco']][r['ace']][0]
        if struct.unpack_from('>I', data, r['pos'])[0] != r['nuevo']:
            raise ValueError('Fallo al releer el enlace de efecto')
    return final, dict(tono=hue, nodos=registro, emisores=emp)


def _carga_tls(amb, top, counts, registro):
    # El #CSE del donante apunta al 7 fuera del #AMB local. Ampliar ese
    # banco ocultaria la falta y asignaria el aro tambien al efecto 0x82.
    # Reutilizar *solo en esta copia* el 2 que pertenece en exclusiva al 4.
    cse, kind = amb[1][0]
    n, off = struct.unpack_from('>II', cse, 8)
    entradas = [(struct.unpack_from('>H', cse, p+0x6a)[0],p) for p in range(off,off+208*n,208)
                if struct.unpack_from('>HH', cse,p+0x5c) in ((2,2),(2,7))]
    if counts[1] != 7 or len(amb[1]) != 8 or sorted(k for k,_ in entradas) != [4,130]:
        raise ValueError('Distribucion de carga desconocida')
    cse = bytearray(cse)
    struct.pack_into('>H', cse, dict(entradas)[4]+0x5e, 2)
    if bytes(cse) != b3_formato.kids(top[1][0], '>')[0][0]:
        raise ValueError('Registro de carga compartido')
    amb[1][0] = (bytes(cse), kind)
    amb[1][2] = amb[1].pop()
    for r in registro:
        if r['banco'] == 1:
            r['ace'] = 2


def adaptar_emision(bsp, spec):
    """A14: recorrido medio. SD4: dos focos simultáneos para una sola salida."""
    doble = spec['id'] == 'BST_SHOT'
    if not doble and spec['id'] != 'GG_ATM_BLOW':
        return bsp
    top = list(b3_formato.kids(bsp,'>'))
    a = int(doble)
    amb = list(b3_formato.kids(top[a][0],'>'))
    tabla, tipo = amb[0]
    n, inicio = struct.unpack_from('>II',tabla,8)
    paso, campo = (208,106) if doble else (240,18)
    pts = range(inicio,inicio+paso*n,paso)
    p, = [p for p in pts if struct.unpack_from('>H',tabla,p+campo)[0] == (4 if doble else 0)]
    b = bytearray(tabla)
    if doble:
        if struct.unpack_from('>H',tabla,p+0x82)[0] != 23:
            raise ValueError('Foco de carga SD4 distinto')
        # El par 14/15 ya se utiliza en los registros de dos manos de CLD.
        # Duplicar el CSE, nunca la orden, el proyectil ni el daño.
        struct.pack_into('>H', b, p+0x82, 14)
        b[p+paso:p+paso] = tabla[p:p+paso]
        struct.pack_into('>H', b, p+paso+0x82, 15)
        struct.pack_into('>I', b, 8, n+1)
    else:
        if struct.unpack_from('>ff',tabla,p+0x24) != (50.,5.):
            raise ValueError('Reloj del proyectil G14 distinto')
        struct.pack_into('>f',b,p+0x24,16.)
    amb[0] = (bytes(b),tipo)
    top[a] = (b3_formato.amb_hd(amb),top[a][1])
    salida = b3_formato.amb_hd(top)
    if rb.bsp_efectos_gaps(salida)[0] != rb.bsp_efectos_gaps(bsp)[0]:
        raise ValueError('Enlaces dañados al adaptar emisión')
    return salida


def efecto_oficial(cmn, donante, spec, tono):
    """Partir siempre del BSP del disco; solo color en los emisores privados."""
    banco = rb.IDS[donante]['bsp']
    original = cmn.entry(banco)
    if spec['id'] == 'GG_ATM_BLOW':
        # Los índices externos del 16 no admiten anexar el atlas ni clonar
        # ACE. Los cuatro emisores son exclusivos en esta versión del banco.
        top = list(b3_formato.kids(original,'>'))
        for a, ids in enumerate(({3},{2,3,4})):
            amb = list(b3_formato.kids(top[a][0],'>'))
            tab = amb[0][0]
            n, inicio = struct.unpack_from('>II',tab,8)
            for p in range(inicio,inicio+n*(240,208)[a],(240,208)[a]):
                codigo = struct.unpack_from('>H', tab, p+(18,106)[a])[0]
                for off in ((52,92,104,120,180) if not a else (92,)):
                    origen, idx = struct.unpack_from('>HH',tab,p+off)
                    if origen in (1,2) and idx in ({3},{2,3,4})[a if origen==2 else 1]:
                        if codigo not in (spec['cst'],spec['cse'])[a]:
                            raise ValueError('Emisor HD compartido')
            for idx in ids:
                datos,tipo = amb[idx]
                b = bytearray(datos)
                colores.ame_retint(b,0,len(b),tono)
                amb[idx] = (bytes(b),tipo)
            top[a] = (b3_formato.amb_hd(amb),top[a][1])
        final = b3_formato.amb_hd(top)
    else:
        final,_ = colores.retint_tecnica(original,tono,spec['cst'],spec['cse'])
    if rb.bsp_efectos_gaps(original)[0] != rb.bsp_efectos_gaps(final)[0]:
        raise ValueError('El color introduce enlaces nuevos sin recurso')
    return final, dict(donante=donante,banco=banco,tono=tono,nodos=[],fuente='B3 HD')


def comparar_nativo(cmn, donante, anm, rep, corregir=False, *, globales=None, extras=()):
    """Comparar el reloj, las ventanas y la trayectoria horizontal contra el AFS."""
    banco = rb.IDS[donante]['anm'][0]
    def leer(b):
        partes = b3_formato.kids(b,'>')
        sk = hdps2.rev_bsk(partes[0][0])
        return sk,b3_formato.bsk_code_list(sk),rb.acm_read(partes[1][0])[1]
    s,t,ac = leer(cmn.entry(banco))
    if globales is not None:
        sg, ag = globales
        tg = b3_formato.bsk_code_list(sg)
    nuevo,tab,clips = leer(anm)
    medidas, altas, cache = {}, [], {}
    corregido = bytearray(nuevo)
    for codigo in sorted({int(k,16) for k in rep} | {0x257,0x357} | set(ordenes(cmn.entry(rb.IDS[donante]['cam']))) | set(extras)):
        src, off = s, t[codigo]
        if not off and globales is not None:
            src, off = sg, tg[codigo]
        if not off or not tab[codigo]:
            raise ValueError(f'Falta la orden {codigo:03X}')
        i,p = struct.unpack_from('<HH',src,off); j,q = struct.unpack_from('<HH',nuevo,tab[codigo])
        if q != 3 or (p != 3 and not (globales is not None and p == 0)):
            if (i,p) != (j,q): raise ValueError('Cambio de banco común')
            continue
        a,b = (ac if p else ag)[i],clips[j]
        if a[2] != b[2] or lineas(src,codigo,1)!=lineas(nuevo,codigo,1):
            if not (donante==38 and f'{codigo:03X}' in rep and rep[f'{codigo:03X}']['grupo']=='especial'):
                raise ValueError(f'Distinto reloj/contacto {codigo:03X}')
        def raiz(clip):
            r=idle.serie(clip).get(('WAIST',1))
            return np.zeros((clip[2],2)) if r is None else r[:,[0,2]]-r[0,[0,2]]
        delta=float(np.max(abs(raiz(a)-raiz(b))))
        if corregir and delta>1e-5:
            if (i,j) not in cache:
                # Restaurar solo la trayectoria horizontal. Conservar Y y el
                # origen calibrado; nunca tocar el clip compartido de partida.
                pista_hd=idle.serie(a).get(('WAIST',1))
                pista_mod=idle.serie(b).get(('WAIST',1))
                if pista_hd is None or pista_mod is None:
                    raise ValueError(f'Falta la raíz {codigo:03X}: {list(a[3])[:6]} {list(b[3])[:6]}')
                pista_mod[:,[0,2]]=pista_mod[0,[0,2]]+raiz(a)
                huesos=dict(b[3]);g,raw=huesos['WAIST']
                huesos['WAIST']=[g,idle.pista(raw,1,pista_mod,bucle=False)]
                cache[i,j]=len(clips)+len(altas)
                altas.append((*b[:3],huesos))
            struct.pack_into('<H',corregido,tab[codigo],cache[i,j])
            if f'{codigo:03X}' in rep:
                rep[f'{codigo:03X}']['indice']=cache[i,j]
        medidas[f'{codigo:03X}']=dict(clip_hd=i,clip_mod=j,cuadros=b[2],delta_xz=delta)
    if corregir:
        if altas:
            bloques=list(b3_formato.kids(anm,'>'))
            bloques[0]=(bytes(ps2hd.conv_bsk(corregido)),bloques[0][1])
            bloques[1]=(bytes(rb.acm_append(bloques[1][0],altas)),bloques[1][1])
            anm=b3_formato.amb_hd(bloques)
        salida=comparar_nativo(cmn,donante,anm,rep,globales=globales,extras=extras)
        salida['antes']=medidas
        if any(m['delta_xz']>1e-4 for m in salida['acciones'].values()):
            raise ValueError('Desvío de raíz después de corregir')
        return anm,salida
    return dict(banco=banco,donante=donante,acciones=medidas)


def contacto_cold(anm, spec):
    """Dirty Slash: sustituir la salida de largo alcance por un contacto AP1.

    Se conservan la orden, los efectos de preparación y los sonidos. Tomar
    una respuesta de choque del propio banco HD, sin llamadas a escena.
    """
    bloques, _, _ = idle.leer(anm)
    sk = hdps2.rev_bsk(bloques[0][0])
    tabla = b3_formato.bsk_code_list(sk)
    subs = b3_formato.bsk_blocks(sk)
    _, _, nhr, hr = b3_formato.bsk_head(sk)
    if spec['id'] != 'D_SLASH' or spec['capsula'] != 134 or spec['dano'] != 380:
        raise ValueError('Falta la receta de Cold')
    # Buscar una reacción normal con despido y bloqueo, ya presente en los combos.
    patron = None
    for k in range(0x200,0x248):
        if not tabla[k]:
            continue
        for l in lineas(sk,k,1):
            i = struct.unpack_from('<H',l,4)[0]
            if not l[3] or i >= nhr:
                continue
            filas = sk[hr+128*i:hr+128*(i+1)]
            tipos = struct.unpack_from('<H',filas,4)[0], struct.unpack_from('<H',filas,84)[0]
            if tipos[0] in (1,2) and tipos[1] == 4 and all(struct.unpack_from('<H',filas,j+4)[0] in (0,1,2,4) for j in range(0,128,16)):
                patron = bytearray(filas)
                break
        if patron is not None:
            break
    if patron is None:
        raise ValueError('No hay reacción de contacto válida')
    for j in range(0,128,16):
        if struct.unpack_from('<H',patron,j+4)[0] != 4:
            struct.pack_into('<H',patron,j,spec['dano'])
    abrir, cerrar = [bytearray(l) for l in lineas(sk,0x203,1)]
    if abrir[10] != 9 or not abrir[3] or cerrar[3]:
        raise ValueError('Plantilla de contacto no válida')
    struct.pack_into('<H',abrir,0,52)
    struct.pack_into('<H',abrir,4,nhr)
    abrir[12] = 50
    struct.pack_into('<H',cerrar,0,56)
    items = {}
    for k in spec['codigos']:
        if len(subs[tabla[k]]) != 1 or reloj_ki(sk,k,spec) != [52] or lineas(sk,k,1):
            raise ValueError(f'Contacto no previsto en {k:03X}')
        aps = b3_formato.bsk_aps(sk,k)
        nuevas = [(1,[bytes(abrir),bytes(cerrar)])]
        for tipo,ls in aps:
            if tipo == 7:
                ls = [l for l in ls if struct.unpack_from('<H2xII',l) != (52,4,0)]
            nuevas.append((tipo,ls))
        items[k] = (None,sorted(nuevas,key=lambda p:p[0]))
    res = b3_formato.bsk_put(sk,items,[patron])
    bloques[0] = (bytes(ps2hd.conv_bsk(res)),bloques[0][1])
    out = b3_formato.amb_hd(bloques)
    fin = hdps2.rev_bsk(b3_formato.kids(out,'>')[0][0])
    _, _, total, pos = b3_formato.bsk_head(fin)
    if total != nhr+1 or fin[pos:pos+128*total] != sk[hr:hr+nhr*128]+patron:
        raise ValueError('Reacciones de contacto alteradas')
    for k,a in enumerate(tabla):
        if not a:
            continue
        esperado = items[k][1] if k in items else b3_formato.bsk_aps(sk,k)
        if b3_formato.bsk_aps(fin,k) != esperado:
            raise ValueError(f'Diferencia de AP tras el contacto: {k:03X}')
    return out
