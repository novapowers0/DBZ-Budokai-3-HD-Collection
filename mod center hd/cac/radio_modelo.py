"""Malla original low-poly de Radio, rígida al HEAD del AWO nativo del jugador."""
import argparse
import math
from pathlib import Path
import struct
import tempfile
import tomllib

import vista_heroe as vista
import numpy as np

PALETA = ((23, 35, 54), (57, 78, 101), (219, 217, 193), (247, 126, 54), (24, 28, 38))


def auriculares():
    puntos, normales, materiales = [], [], []

    def tri(a, b, c, mat, fuera):
        p = np.array([a, b, c], dtype=float)
        n = np.cross(p[1] - p[0], p[2] - p[0])
        if n @ fuera < 0:
            p[[1, 2]] = p[[2, 1]]
            n *= -1
        puntos.extend(p)
        normales.extend([n / np.linalg.norm(n)] * 3)
        materiales.append(mat)

    def unir(a, b, mat, eje):
        for i in range(len(a)):
            j = (i + 1) % len(a)
            fuera = (a[i] + a[j] + b[i] + b[j]) * .25 - eje
            tri(a[i], a[j], b[j], mat, fuera)
            tri(a[i], b[j], b[i], mat, fuera)

    # Dos cápsulas: almohadilla, bisel, casquillo y disco embutido. Una pequeña
    # pastilla naranja en el disco es el único acento de color.
    for lado in (-1, 1):
        def copa(x, r):
            return np.array([(lado*x, .052 + .031*r*math.cos(t), .008 + .029*r*math.sin(t))
                             for t in (math.tau*i/10 for i in range(10))])
        perfil = [(.039, .75), (.048, 1), (.061, 1), (.071, .76), (.074, .62), (.075, .49)]
        a = copa(*perfil[0])
        for (x, r), mat in zip(perfil[1:], (4, 4, 2, 1, 0)):
            b = copa(x, r)
            unir(a, b, mat, np.array([lado*.056, .052, .008]))
            a = b
        for x, ring, mat, s in ((.039, copa(*perfil[0]), 4, -lado), (.075, a, 1, lado)):
            for i in range(len(ring)):
                tri((lado*x, .052, .008), ring[i], ring[(i+1) % len(ring)], mat, (s, 0, 0))
        x, y, z = lado*.0754, .052, .008
        a,b,c,d = ((x,y-.003,z-.011),(x,y+.003,z-.011),(x,y+.003,z+.011),(x,y-.003,z+.011))
        tri(a,b,c,3,(lado,0,0)); tri(a,c,d,3,(lado,0,0))

    # Banda occipital: sección achaflanada, curva hacia la nuca y deja libre la cresta.
    a = prev = None
    for i in range(15):
        t = math.pi*i/14
        R = np.array((math.cos(t), 0, -math.sin(t)))
        centro = np.array((.060*R[0], .053 + .016*math.sin(t), -.002 + .122*R[2]))
        b = np.array([centro + R*x + (0,y,0) for x,y in
                      ((.004,.008),(-.003,.008),(-.006,.004),(-.006,-.006),
                       (-.003,-.009),(.004,-.009),(.006,-.006),(.006,.004))])
        if a is not None:
            unir(a, b, 0, (centro+prev)*.5)
        a, prev = b, centro
    return np.asarray(puntos), np.asarray(normales), np.asarray(materiales)


def equipar(modelo, pose, ajuste):
    cabeza = modelo.bone('HEAD')
    if cabeza is None:
        raise ValueError('Radio: este modelo no tiene hueso HEAD')
    base, _ = modelo.posed(pose)
    alto = np.ptp(base[np.unique(modelo.tris), 1])
    P, N, M = auriculares()
    rx, ry, rz = ajuste['rotacion']
    R = vista.mr.rot_z(rz) @ vista.mr.rot_y(ry) @ vista.mr.rot_x(rx)
    P = (P @ R.T * ajuste['escala'] + ajuste['offset']) * alto
    w = modelo.worlds(pose)[cabeza][:3, :3]
    # El TOML usa los axes visibles X/Y/Z; se llevan al marco local del hueso.
    inv = np.linalg.inv(w)
    i, j, k = len(modelo.pos), len(modelo.mats), len(modelo.tex)
    candidatos = [m for m in modelo.mats if not (m['env'] or m['blend']) and m['shader'] < k and m['tex'] < k]
    rampa = candidatos[0]['shader'] if candidatos else 0xFFFFFFFF
    for color in PALETA:
        base = np.array((*[x/255 for x in color], 0.0), np.float32)
        modelo.tex.append(np.tile(base, (4, 4, 1)))
        modelo.mats.append(dict(tex=k, shader=rampa, env=False, blend=False, diffuse=base[:3], ramp_mode='producto'))
        k += 1
    modelo.pos = np.concatenate((modelo.pos, P @ inv.T))
    modelo.nrm = np.concatenate((modelo.nrm, N @ R.T @ inv.T))
    modelo.uv = np.concatenate((modelo.uv, np.full((len(P), 2), .5)))
    modelo.vbone = np.concatenate((modelo.vbone, np.full(len(P), cabeza, dtype=int)))
    modelo.tris = np.concatenate((modelo.tris, np.arange(i, i + len(P)).reshape(-1, 3)))
    modelo.tri_mat = np.concatenate((modelo.tri_mat, M + j))
    return cabeza, len(M)


def unidad(v):
    return v / max(np.linalg.norm(v), 1e-10)


def girar_entre(a, b):
    a, b = unidad(a), unidad(b)
    v, c = np.cross(a, b), np.clip(a @ b, -1, 1)
    if c < -0.99999:
        eje = unidad(np.cross(a, np.eye(3)[np.argmin(np.abs(a))]))
        return 2 * np.outer(eje, eje) - np.eye(3)
    x, y, z = v
    k = np.array(((0, -z, y), (z, 0, -x), (-y, x, 0)))
    return np.eye(3) + k + (k @ k) / (1 + c)


def cuaternion(r):
    # Elegir el componente mayor evita dividir por casi cero en giros de 180°.
    x, y, z = np.diag(r)
    q = np.array(((1+x-y-z, r[0,1]+r[1,0], r[0,2]+r[2,0], r[2,1]-r[1,2]),
                  (r[1,0]+r[0,1], 1+y-z-x, r[1,2]+r[2,1], r[0,2]-r[2,0]),
                  (r[2,0]+r[0,2], r[2,1]+r[1,2], 1+z-x-y, r[1,0]-r[0,1]),
                  (r[2,1]-r[1,2], r[0,2]-r[2,0], r[1,0]-r[0,1], 1+x+y+z)))
    return unidad(q[np.argmax(np.diag(q))])


# Pierna de apoyo, separación de tobillos / hombros, inclinación base y recorrido
# del asentimiento (cuello + cabeza), y diferencia de profundidad de los pies.
PERFILES = {0: (-1, .79, 3., 14., .12), 7: (1, .71, 1., 10., .09), 4: (-1, .75, 5., 12., .20)}
# L01 cierra los ojos con la boca neutra (L18 también los cierra, pero es un gesto de dolor).
CARAS = {0: 'XGOK_L01_S00_FACE', 7: 'XVGT_L01_S00_FACE', 4: 'XGHL_L01_S00_FACE'}
# Escucha A / Reposo / Escucha B / Reposo B. Los de música tienen cuatro pulsos.
CUADROS = 96


class Coreografia:
    def __init__(self, m, pose, ajuste, n_cascos):
        self.m = m
        self.cid = ajuste['id']
        self.bind = np.array(m.worlds(pose))
        self.lado = 'R'
        self.apoyo, apertura, self.cabeza, self.asentir, paso = PERFILES.get(self.cid, PERFILES[0])
        self.b = {s: m.bone(s) for s in ('WAIST', 'STMC', 'CHEST', 'NECK', 'HEAD', 'RCHN', 'LCHN')}
        self.brazos = {s: tuple(m.bone(s+x) for x in ('ARM1', 'ARM2', 'HANDROT')) for s in 'LR'}
        self.piernas = {s: tuple(m.bone(s+x) for x in ('LEG1', 'LEG2', 'FOOT1')) for s in 'LR'}
        # Desde el esqueleto neutro, sin el giro, la zancada ni las flexiones de victoria.
        self.base = np.array(m.local)
        for i, giro in m.mouth_closed().items():
            self.giro(self.base, i, giro)
        w = self.mundos(self.base)
        p0 = self.b['WAIST']
        self.centro = w[p0, :3, 3].copy() if p0 is not None else np.zeros(3)
        l, r = (self.brazos[s][0] for s in 'LR')
        self.hombros = np.linalg.norm(w[l, :3, 3] - w[r, :3, 3]) if None not in (l, r) else 3.6
        self.pies = {}
        for s, sign in (('L', 1), ('R', -1)):
            if None in self.piernas[s]:
                continue
            pie = w[self.piernas[s][-1]].copy()
            pie[0, 3] = self.centro[0] + sign*.5*apertura*self.hombros
            pie[2, 3] = self.centro[2] + sign*self.apoyo*paso*.5*self.hombros
            # El pie libre apunta un poco hacia fuera; ambas suelas quedan horizontales.
            pie[:3, :3] = vista.mr.rot_y(sign*(4 if sign == self.apoyo else 13)) @ pie[:3, :3]
            self.pies[s] = pie
        self.caras = ()
        self.lazos = {}
        for s in 'LR':
            a, b = m.bone(s+'OBI1'), m.bone(s+'OBI2')
            if None not in (a, b):
                self.lazos[s] = a, b
        # La copa real ya incluye el ajuste TOML. Medimos su cara exterior en el marco
        # del retrato y guardamos ese punto en las coordenadas del hueso HEAD.
        h = self.b['HEAD']
        pos = m.pos[-3*n_cascos:] @ self.bind[h, :3, :3].T
        xsign = 1 if self.lado == 'L' else -1
        cara = pos[(pos[:, 0]*xsign) >= (pos[:, 0]*xsign).max() - .05]
        self.copa = cara.mean(0) @ self.bind[h, :3, :3]
        self.exterior = np.array((xsign, 0., 0.)) @ self.bind[h, :3, :3]
        self.arriba = np.array((0., 1., 0.)) @ self.bind[h, :3, :3]
        self.frente = np.array((0., 0., 1.)) @ self.bind[h, :3, :3]
        self.manos = {}
        for s, (_, _, muneca) in self.brazos.items():
            if muneca is None:
                continue
            todos = np.isin(m.vbone, list(m.descendants(muneca)))
            if todos.any():
                b = m.vbone[todos]
                p = np.einsum('vij,vj->vi', self.bind[b, :3, :3], m.pos[todos]) + self.bind[b, :3, 3]
                mano = (p - self.bind[muneca, :3, 3]) @ self.bind[muneca, :3, :3]
                dedos = unidad(mano.mean(0))
                plano = np.linalg.svd(mano-mano.mean(0), full_matrices=False)[2][-1]
                plano = unidad(plano - dedos*(plano @ dedos))
                if (self.bind[muneca, :3, :3] @ plano)[2] < 0:
                    plano *= -1
                self.manos[s] = mano, np.column_stack((plano, dedos, np.cross(plano, dedos)))
        usados = np.unique(m.tris)
        bp = m.vbone[usados]
        pos_base = np.einsum('vij,vj->vi', w[bp, :3, :3], m.pos[usados]) + w[bp, :3, 3]
        self.suelo = pos_base[:, 1].min()

    def mundos(self, local):
        w = local.copy()
        for i, p in enumerate(self.m.parent):
            if 0 <= p < i:
                w[i] = w[p] @ local[i]
        return w

    def giro(self, loc, b, delta):
        if b is None:
            return
        w = self.mundos(loc)
        p = self.m.parent[b]
        r = w[p, :3, :3] if 0 <= p < b else np.eye(3)
        loc[b, :3, :3] = r.T @ delta @ w[b, :3, :3]

    def orientar(self, loc, b, r):
        p = self.m.parent[b]
        w = self.mundos(loc)
        loc[b, :3, :3] = w[p, :3, :3].T @ r if 0 <= p < b else r

    def alcance(self, loc, cadena, punto, guia, final=None):
        if None in cadena:
            return
        a, b, c = cadena
        w = self.mundos(loc)
        A, B, C = w[list(cadena), :3, 3]
        l, m = np.linalg.norm(B-A), np.linalg.norm(C-B)
        if min(l, m) < 1e-5:
            return
        eje = unidad(punto-A)
        d = np.clip(np.linalg.norm(punto-A), abs(l-m)+.01, l+m-.01)
        medio = (l*l-m*m+d*d)/(2*d)
        normal = unidad(guia - eje * (guia @ eje))
        if np.linalg.norm(normal) < .1:
            normal = unidad(np.cross(eje, np.eye(3)[np.argmin(np.abs(eje))]))
        destino = A + eje*medio + normal*math.sqrt(max(0, l*l-medio*medio))
        self.orientar(loc, a, girar_entre(B-A, destino-A) @ w[a, :3, :3])
        w = self.mundos(loc)
        B, C = w[[b, c], :3, 3]
        self.orientar(loc, b, girar_entre(C-B, A + eje*d - B) @ w[b, :3, :3])
        if final is not None:
            self.orientar(loc, c, final)

    def cuadro(self, tipo, u):
        # La quinta curva no se selecciona: abre codo y muñeca en el paso de seguridad.
        paso_copa = tipo == 4
        paso_cruce = tipo == 5
        if paso_copa:
            tipo = 2
        if paso_cruce:
            tipo = 1
        m, b = self.m, self.b
        rz, rx, ry = vista.mr.rot_z, vista.mr.rot_x, vista.mr.rot_y
        a = math.tau*u
        aire = math.sin(a)
        peso = math.cos(a)
        pulso = .5 + .5*math.cos(4*a)  # máximo de inclinación en cada tiempo
        escucha = tipo in (0, 2)
        loc = self.base.copy()
        w = self.mundos(loc)
        apoyo = self.apoyo if tipo != 3 else -self.apoyo
        # La pelvis descansa sobre el apoyo y oscila sin arrastrar los tobillos.
        # La rodilla libre cede más y torso/pelvis contrarrotan (contrapposto).
        if b['WAIST'] is not None:
            i = b['WAIST']
            p = m.parent[i]
            dx = self.hombros*(.22*apoyo + (.085 if escucha else .14)*peso)
            dy = self.hombros*(-.052 + .006*aire - (.004*pulso if escucha else 0))
            dz = self.hombros*(.04 if tipo != 3 else .01)
            orientacion = w[p, :3, :3].T if 0 <= p < i else np.eye(3)
            loc[i, :3, 3] += orientacion @ (dx, dy, dz)
            self.giro(loc, i, rz(4.0*apoyo - 2.4*peso) @ ry(2.6*apoyo + 2.1*aire))
        for s, pie in self.pies.items():
            self.alcance(loc, self.piernas[s], pie[:3, 3], np.array((.10 if s == 'L' else -.10, 0., 1.)),
                         pie[:3, :3])
        self.giro(loc, b['STMC'], rz(-5.4*apoyo + 2.9*peso) @ ry(-2.2*aire))
        self.giro(loc, b['CHEST'], rx((1.1 if escucha else 2.9)*aire) @ rz(3.5*peso))
        nod = self.asentir * (1 if tipo == 0 else .63)
        self.giro(loc, b['NECK'], rx(1. + (.31*nod*(pulso-.25) if escucha else 1.3*aire)))
        self.giro(loc, b['HEAD'], ry((4.8 if escucha else 7.)*peso + (6*apoyo if tipo == 3 else 0)) @
                  rz(4.0*aire - 3.2*apoyo - (4 if tipo == 2 else 0)) @
                  rx(self.cabeza + (.69*nod*(pulso-.25) if escucha else 2.8*aire)))
        # Los extremos libres del cinturón descansan hacia abajo, no estirados de lado.
        for s, (a, fin) in self.lazos.items():
            w = self.mundos(loc)
            inicio = w[a, :3, 3]
            self.giro(loc, a, girar_entre(w[fin, :3, 3] - inicio,
                                         (.30 + .10*peso, -1., -.30 + .1*aire + .13*(s == 'L'))))
        for s, sign in (('L', 1), ('R', -1)):
            self.giro(loc, b[s+'CHN'], rz(sign*(-4.5 + 1.35*aire + (5 if s == self.lado and tipo == 2 else 0))))
            w = self.mundos(loc)
            hombro, codo, mano = self.brazos[s]
            if None in (hombro, codo, mano):
                continue
            A, B, C = w[[hombro, codo, mano], :3, 3]
            largo = np.linalg.norm(B-A) + np.linalg.norm(C-B)
            # Preparar giro de hombro desde la T; evita el giro longitudinal arbitrario del codo.
            self.giro(loc, hombro, rz(-sign*84))
            punto = A + largo*np.array((sign*(.115 + .022*peso), -.958 + .013*aire,
                                       -.008 + .029*aire + (.045 if self.cid == 4 else 0)))
            guia = np.array((sign*.55, -.07, -.83))
            final = None
            if tipo == 1 and self.cid == 7 and s in self.manos:
                # Cruzar por delante del pecho en dos capas. Los anclajes siguen al torso.
                pecho = w[b['CHEST']]
                r = pecho[:3, :3]
                # La mano izquierda se recoge arriba; la derecha pasa más baja y por fuera.
                x, y, z = (-.10, .54, .79) if s == 'L' else (0., -.08, .92)
                punto = pecho[:3, 3] + r @ (self.hombros*np.array((x, y, z)))
                guia = r @ np.array((.19, -.46, 1.) if s == 'L' else (-.43, -.88, 1.))
                dedos = unidad(np.array((-1., -.29, -.50) if s == 'L' else (1., -.02, -.78)))
                normal = np.array((0., .05 if s == 'L' else .22, 1.))
                palma = unidad(normal - dedos*(normal @ dedos))
                final = r @ np.column_stack((palma, dedos, np.cross(palma, dedos))) @ self.manos[s][1].T
                if paso_cruce:
                    punto = A + r @ np.array((.55, -1.05, 2.85) if s == 'L' else (-1.0, -2.4, 2.95))
                    guia = r @ np.array((sign, -1., .42))
            if tipo == 3 and s != self.lado:  # descanso libre: una mano apoyada en la cadera
                punto = A + largo*np.array((sign*.045, -.72, .20 + .025*aire))
                guia = np.array((sign, -.26, -.28))
            if tipo == 2 and s != self.lado:
                punto[2] += largo*(.026 + .031*pulso)  # la otra mano marca el pulso junto al muslo
            if tipo == 2 and s == self.lado and s in self.manos:
                head = w[b['HEAD']]
                copa = head[:3, :3] @ self.copa + head[:3, 3]
                fuera, arriba, frente = (head[:3, :3] @ v for v in (self.exterior, self.arriba, self.frente))
                # La palma queda tangente a la cara de la copa, no perpendicular como en un saludo.
                codo_bajo = self.cid in (0, 4) and not paso_copa
                alto = unidad(arriba + (-.48 if codo_bajo else .22)*frente)
                puntos, marco = self.manos[s]
                final = np.column_stack((fuera, alto, np.cross(fuera, alto))) @ marco.T
                q = puntos @ final.T
                dist = q @ fuera
                interior = q[dist < dist.min() + .10].mean(0)
                if codo_bajo:
                    # Apoyo con la parte alta de la mano: la muñeca queda debajo y algo por delante.
                    interior = q[(q @ alto) >= np.quantile(q @ alto, .94)].mean(0)
                punto = copa - interior + fuera*(.07 + interior @ fuera - dist.min()) + frente*(.11 + .035*aire)
                if paso_copa:
                    punto += 1.15*fuera - .35*arriba
                guia = np.array((sign, -.58, .38))
                if codo_bajo:
                    guia = np.array((sign*(.52 if self.cid == 4 else .44), -1., .03))
            self.alcance(loc, self.brazos[s], punto, guia, final)
        return loc

    def bloque(self, huesos, off):
        n = len(self.base)
        if not 1 <= n <= 255 or np.any(huesos >= n) or np.any(huesos < 0):
            raise ValueError('Radio: mapa de huesos inválido')
        # RAD3: jerarquía, malla→hueso, claves locales y límites de las dos placas de cara.
        # RAD4 añade un paso intermedio no seleccionable para abrir los brazos de Vegeta.
        # El visor mezcla los giros ANTES de encadenarlos: el brazo no encoge en un fundido.
        cambio = np.eye(4)
        cambio[:3, 3] = off
        origen = np.eye(4)
        origen[:3, 3] = (-self.centro[0], -self.suelo, -self.centro[2])
        padres = np.array([p+1 if 0 <= p < i else 0 for i, p in enumerate(self.m.parent)], '<u4')
        con_cruce = self.cid == 7
        claves = np.empty((6 if con_cruce else 5, CUADROS, n, 7), '<f4')
        usados = np.unique(self.m.tris)
        bv, pv = self.m.vbone[usados], self.m.pos[usados]
        alto = 0.
        for c in range(len(claves)):
            for f in range(CUADROS):
                local = self.cuadro(c, f/CUADROS)
                local[padres == 0] = origen @ local[padres == 0]
                if c != 5:
                    mundo = self.mundos(local)[bv]
                    alto = max(alto, (np.einsum('vi,vi->v', mundo[:, 1, :3], pv) + mundo[:, 1, 3]).max())
                for i, mat in enumerate(local):
                    claves[c, f, i, :4] = cuaternion(mat[:3, :3])
                    claves[c, f, i, 4:] = mat[:3, 3]
        inversas = (np.linalg.inv(self.bind) @ cambio)[:, :3].astype('<f4')
        if not np.isfinite(claves).all() or not np.isfinite(inversas).all():
            raise ValueError('Radio: claves no finitas')
        hv = np.asarray(huesos, np.uint8).tobytes()
        bloque = ((b'RAD4' if con_cruce else b'RAD3')
                  + struct.pack('<5I', n, len(hv), CUADROS, *(self.caras or (0, 0))) + hv + bytes(-len(hv) % 4)
                  + padres.tobytes() + inversas.tobytes() + claves.tobytes())
        # La altura HMV de la pose estática no cubre la coronilla durante el balanceo.
        return bloque, 1.04*alto


def datos(nativo, ajuste):
    cid, traje = ajuste['id'], ajuste['traje']
    if type(cid) is not int or type(traje) is not int or cid not in vista.rb.IDS or cid not in range(44):
        raise ValueError('Radio: ID nativo inválido')
    fila = vista.rb.IDS[cid]
    if not 0 <= traje < fila['costumes']:
        raise ValueError('Radio: traje nativo inválido')
    fid = fila['models'][traje * fila['models_per_costume']]
    m = vista.mr.Model(nativo.entry(fid))
    p = vista.pose_de(m)
    h, n = equipar(m, p, ajuste)
    coreo = Coreografia(m, p, ajuste, n)
    # Mismo esqueleto y cuerpo para ambos gestos. Solo se intercambia la placa facial
    # nativa, sin duplicar la malla ni cargar texturas durante el bucle.
    etiqueta = CARAS.get(cid)
    variantes = m.variants()
    cara = m.bone('L00_S00_FACE')
    if etiqueta in variantes and cara is not None:
        base = (m.vbone[m.tris] == cara).all(axis=1)
        if base.any():
            total = len(base)
            variante = vista.mr.Model(m.data, awg=variantes[etiqueta])
            m.skull = np.pad(m.skull, (0, len(m.pos) - len(m.skull)))
            if len(variante.tris) and m.attach(variante, cara, local=True):
                orden = np.concatenate((np.flatnonzero(~base), np.flatnonzero(base), np.arange(total, len(m.tris))))
                m.tris, m.tri_mat = m.tris[orden], m.tri_mat[orden]
                coreo.caras = int((~base).sum()), total
    print(f'Radio: id={cid} traje={traje} fid={fid} HEAD={h} auriculares={n} cara={etiqueta if coreo.caras else "base"}',
          flush=True)
    return m, p, coreo


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--juego', required=True)
    ap.add_argument('--us', required=True)
    ap.add_argument('--config', required=True, type=Path)
    ap.add_argument('--plaza', required=True, type=int, choices=range(3))
    ap.add_argument('--destino', required=True, type=Path)
    a = ap.parse_args()
    ajuste = tomllib.loads(a.config.read_text(encoding='utf-8'))['personaje'][a.plaza]
    for k, tope in (('offset', .3), ('rotacion', 360)):
        v = ajuste[k]
        if len(v) != 3 or not all(type(x) in (float, int) and abs(x) <= tope for x in v):
            ap.error(f'{k}: Radio necesita tres valores dentro del rango ±{tope}')
    if not .25 <= ajuste['escala'] <= 2.5:
        ap.error('escala: Radio admite valores de 0,25 a 2,5')
    # rb.Afs usa nombres de trabajo fijos; una carpeta privada evita cruces con otros visores.
    with tempfile.TemporaryDirectory(prefix='radio_', dir=a.destino.parent) as work:
        afs = vista.abrir_afs(a.us, work)
        model, pose, anim = datos(afs, ajuste)
        vista.exportar_malla(model, pose, str(a.destino), animador=anim.bloque)


if __name__ == '__main__':
    main()
