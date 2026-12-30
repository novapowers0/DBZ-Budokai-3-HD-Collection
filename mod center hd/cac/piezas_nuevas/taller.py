"""Moldes en espacio de enlace. Radios a partir de cortes de la malla, no de la estatura.

En un perfil (t, a, b, x, y), t es el avance sobre el eje, a y b son los
semiejes y x, y desplazan el centro de esa sección. Una ventana, un hueso.
"""
import math
import numpy as np
from skin_slots import SkinSlots

X, Y, Z = np.eye(3)
LADOS = (('L', 1), ('R', -1))


def unit(v):
    n = np.linalg.norm(v)
    if n < 1e-6:
        raise ValueError('eje de patronaje nulo')
    return v / n


class Maniqui:
    def __init__(self, m):
        from piezas_raza import _indices
        self.idx = _indices(m)
        self.slot = SkinSlots(m.avb).slot_of
        self.w = np.asarray(m.worlds())[:, :3, 3].astype(float)
        self.p = m.posed()[0]
        self.h = np.asarray(m.vbone)
        self.tri = np.asarray(m.tris)
        self.cabeza = self.pos('HEAD')
        self.hombro = abs(self.pos('LARM1')[0] - self.pos('RARM1')[0]) / 2
        # La distancia lateral de las orejas y la longitud de los cuernos no
        # son medidas del rostro. Tomar el saliente central de la cara.
        q = self.p - self.cabeza
        cara = q[(abs(q[:, 0]) < self.hombro*.36) & (abs(q[:, 1]) < self.hombro*.42)]
        self.r = np.clip(cara[:, 2].max(initial=0), self.hombro*.45, self.hombro*.97)

    def pos(self, nombre):
        return self.w[self.idx[nombre]]

    def hueso(self, *nombres):
        for n in nombres:
            if self.idx.get(n) in self.slot:
                return self.idx[n]
        raise ValueError('sin paleta: ' + '/'.join(nombres))

    def radio(self, origen, eje, largo, nombres, cortes=(.2, .5, .8)):
        # Intersecar aristas incluso si entre las dos costuras no hay vértices.
        mask = np.isin(self.h, [self.idx[n] for n in nombres if n in self.idx])
        t = self.tri[mask[self.tri].sum(1) >= 2]
        q = self.p - origen
        s = q @ eje
        a = t.ravel()
        b = np.roll(t, -1, 1).ravel()
        radios = []
        for u in cortes:
            ok = (s[a] <= largo*u) & (s[b] > largo*u)
            i, j = a[ok], b[ok]
            if len(i):
                pt = q[i] + (q[j]-q[i])*((largo*u-s[i])/(s[j]-s[i]))[:, None]
                radios.extend(np.linalg.norm(pt-largo*u*eje, axis=1))
        return float(np.clip(np.percentile(radios, 95) if radios else largo*.25, largo*.09, largo*.49))


class Malla:
    def __init__(self):
        self.vertices, self.tris = [], []

    def torno(self, h, origen, eje, frente, perfil, n, *, pico=0, sesgo=0, fase=0, franja=False):
        # Base ortonormal de mano derecha, también para brazo y bota derechos.
        eje = unit(eje)
        lado = unit(np.cross(eje, frente))
        frente = np.cross(lado, eje)
        filas = []
        for t, a, b, *offset in perfil:
            x, y = offset or (0, 0)
            fila = []
            for i in range(n):
                ang = math.tau*i/n + fase
                c, s = math.cos(ang), math.sin(ang)
                z = t + pico*max(0, c)**4 + sesgo*s
                fila.append(origen + eje*z + frente*(c*a+x) + lado*(s*b+y))
            filas.append(fila)
        pts = np.asarray(filas)
        # Suavizar sobre la costura, pero duplicar U para no interpolar a través del motivo.
        normales = np.cross(np.roll(pts, -1, 1)-np.roll(pts, 1, 1), np.gradient(pts, axis=0))
        inicio = len(self.vertices)
        for j in range(len(filas)):
            v = .025 + .95*j/(len(filas)-1)
            for i in range(n+1):
                uv = (i/n, v)
                if franja:
                    uv = (uv[0], .06 + .07*v)
                self.vertices.append((pts[j, i%n], unit(normales[j, i%n]), uv, h))
                if i < n and j:
                    a = inicio + (j-1)*(n+1) + i
                    b = a+n+1
                    self.tris.extend(((a, a+1, b), (a+1, b+1, b)))

    def gema(self, h, centro, radios, n=6):
        a, b, c = radios
        self.torno(h, centro, Y, Z, [(-b, c*.06, a*.06), (0, c, a), (b, c*.06, a*.06)], n, franja=True)


def cabeza(m, d, k, n):
    h, r, o = d.hueso('HEAD'), d.r, d.cabeza
    if k in ('barbijo', 'mandibula', 'visor'):
        # Mejillas, puente y mentón. La visera acaba a la altura de los ojos.
        if k == 'visor':
            f = [(.07,.53,.62), (.09,.68,.78), (.34,.65,.83), (.37,.46,.58)]
        elif k == 'barbijo':
            f = [(-.42,.28,.26), (-.34,.52,.45), (-.07,.63,.63), (.06,.55,.69), (.09,.38,.52)]
        else:
            f = [(-.46,.21,.23), (-.38,.54,.39), (-.23,.66,.54), (.06,.6,.77), (.09,.29,.68)]
        m.torno(h, o+.53*r*Z, Y, Z, np.array(f)*r, n+2, pico=(-.06 if k == 'visor' else .04)*r)
    elif k in ('auricular', 'receptor', 'junco'):
        for _, s in LADOS:
            q = d.p[d.h == h] - o
            oreja = q[(q[:, 0]*s > .4*r) & (abs(q[:, 1]) < .48*r) & (abs(q[:, 2]) < .65*r)]
            x = np.percentile(abs(oreja[:, 0]), 94) if len(oreja) else .77*r
            c = o + s*x*X + .16*r*Y + .15*r*Z
            if k == 'junco':
                c = o + s*x*.81*X + .12*r*Y + .19*r*Z
                m.torno(h, c, Y, Z, np.array([(-.54,.02,.02),(-.38,.1,.095),(-.17,.04,.04),(0,.12,.15)])*r, 6)
                m.gema(h, c, r*np.array([.15,.12,.17]))
            else:
                f = [(-.23,.21,.25),(-.07,.33,.36),(.07,.32,.34),(.13,.21,.24),(.15,.025,.02)]
                m.torno(h, c, s*X, Z, np.array(f)*r, 6 if k == 'receptor' else n)
                if k == 'receptor':
                    m.torno(h, c, Y-.52*Z, Z, np.array([(.2,.08,.05),(.48,.12,.08),(.81,.02,.02)])*r, 4)
    elif k == 'antena':
        for l, _ in LADOS:
            a, b = d.pos(l+'HAIR1'), d.pos(l+'HAIR2')
            # El casquillo abraza la antena articulada; no crea otra cadena.
            axis = unit(b-a)
            m.torno(d.hueso(l+'HAIR1'), a, axis, Y,
                    np.array([(-.13,.12,.12),(.04,.18,.18),(.18,.15,.15),(.28,.11,.11)])*r, 8)
            m.gema(d.hueso(l+'HAIR2'), b, r*np.array([.135,.145,.16]))
    elif k == 'quilla':
        # Cresta sagital con la base encastrada en la calota. No añade cuernos laterales.
        q = d.p[d.h == h] - o
        coronilla = q[(abs(q[:, 0]) < .58*r) & (abs(q[:, 2]) < r), 1].max(initial=r)
        f = [(-.77,1.08,.32,0,0),(-.13,1.2,.37,0,0),(.21,.89,.24,-.31,0),(.64,.05,.024,-.99,0)]
        m.torno(h, o+coronilla*Y, Y, Z, np.array(f)*r, 8)
    else:
        perfiles = {
            'turbante': [(.45,.66,.7),(.56,.99,.97),(.79,1.07,1.06),(1,.99,1),(1.19,1.02,1.02),(1.54,.66,.61),(1.63,.02,.02)],
            'lazo': [(.54,.77,.71),(.56,.96,.93),(.8,.96,.9),(.82,.77,.74)],
            'caracola': [(.64,.56,.47),(.76,.88,.79),(.96,.81,.82),(1,.72,.67),(1.21,.85,.77),(1.4,.51,.5)],
            'gotas': [(.57,.59,.56),(.64,.86,.78),(.88,.9,.82),(.92,.66,.6)],
        }
        perfil = np.array(perfiles[k])*r
        if k == 'turbante':
            alto = (d.p[d.h == h,1] - o[1]).max(initial=perfil[-1,0])
            perfil[-2:,0] = np.maximum(perfil[-2:,0], alto + np.array([.04,.16])*r)
        m.torno(h, o+.14*r*Z, Y, Z, perfil, n+2, sesgo=.115*r if k != 'gotas' else 0)
        if k == 'lazo':
            for s in (-1, 1):
                m.torno(h, o+r*(.66*Y-.71*Z), -Y+.34*s*X-.5*Z, Z,
                        np.array([(0,.1,.13),(.44,.07,.17),(1.02+.22*s,.039,.135)])*r, 4)
        elif k == 'gotas':
            for a in (-1.1, 0, 1.1):
                m.gema(h, o+r*(.91*Y + (.14+.78*math.cos(a))*Z + .72*math.sin(a)*X), r*np.array([.2,.28,.19]))
        else:
            m.gema(h, o+r*(.94*Y+(.98 if k == 'caracola' else 1.19)*Z), r*np.array([.21,.29,.14]), 8)


def hombros(m, d, k, n):
    r = d.hombro
    if k.startswith('cuello'):
        f, pico = {
            'cuello_pico': ([(0,.43,.49),(.08,.69,.74),(.27,.65,.62),(.36,.34,.36)], -.43),
            'cuello_manto': ([(-.23,.7,.96),(-.2,.84,1.16),(.12,.77,.88),(.26,.64,.65),(.39,.43,.42)], -.22),
            'cuello_nube': ([(-.12,.51,.56),(.02,.84,.93),(.2,.8,.82),(.24,.68,.72),(.39,.74,.78),(.46,.51,.48)], -.2),
            'cuello_alto': ([(0,.56,.61),(.09,.72,.76),(.22,.6,.56),(.49,.57,.53),(.51,.43,.38)], -.18),
            'cuello_campana': ([(-.23,.55,.74),(-.17,.9,1.05),(.03,.76,.93),(.21,.45,.48),(.26,.39,.39)], -.12),
        }[k]
        o = (d.pos('LARM1')+d.pos('RARM1'))*.5
        h = d.hueso('CHEST', 'STMC')
        perfil = np.array(f)*r
        # La punta cae hasta el esternón. La profundidad en el eje central
        # subestima el pectoral y el hombro. Para las pañoletas tomar todo el
        # semiperfil del tórax hasta la sisa y compensar la cuerda del polígono.
        if k in ('cuello_pico', 'cuello_manto'):
            q = d.p - o
            entre = (q[:,1] >= perfil[0,0]+pico*r) & (q[:,1] <= perfil[-1,0])
            q = q[entre & (abs(q[:,0]) <= r) & (abs(q[:,2]) < 1.38*r)]
            semiancho = max(perfil[1,2], r*1.14)
            profundidad = abs(q[:,2])/np.sqrt(1-(q[:,0]/semiancho)**2)
            fondo = (profundidad.max(initial=perfil[1,1])+.05*r)/math.cos(math.pi/(n+2))
            perfil[1:-1,1] = np.linspace(fondo, max(fondo*.75, perfil[-2,1]), len(perfil)-2)
            perfil[1:-1,2] = np.linspace(semiancho, max(r*.74, perfil[-2,2]), len(perfil)-2)
            # El remate inferior se pliega hacia dentro, en vez de terminar
            # cortado en diagonal por el pecho.
            perfil[0,1:] = perfil[1,1:]*.91
        m.torno(h, o, Y, Z, perfil, n+2, pico=pico*r, sesgo=.04*r)
        if k == 'cuello_campana':
            m.gema(h, o+perfil[1,1]*Z-.31*r*Y, r*np.array([.18,.24,.15]))
        return
    # Sección de la hombrera en el eje del brazo. Desplazamiento vertical por sección.
    f = {
        'manga': [(-.26,.35,.32,0),(.02,.55,.55,0),(.34,.48,.51,0),(.46,.35,.37,0)],
        'espalda_ala': [(-.38,.4,.16,.29),(-.05,.69,.26,.4),(.43,.64,.18,.46),(.88,.27,.055,.61)],
        'espalda_punta': [(-.23,.32,.34,.11),(.02,.57,.48,.24),(.36,.45,.31,.4),(.52,.034,.036,.87)],
        'espalda_hoja': [(-.29,.35,.26,.24),(.01,.65,.32,.3),(.48,.52,.21,.38),(.71,.03,.02,.42)],
        'espalda_quilla': [(-.38,.32,.28,.29),(-.01,.71,.37,.45),(.61,.53,.2,.7),(1.02,.04,.024,.91)],
        'espalda_caja': [(-.19,.31,.23,.17),(-.08,.75,.49,.21),(.31,.73,.47,.21),(.41,.36,.25,.21)],
        'espalda_disco': [(-.27,.28,.21,.25),(.04,.63,.35,.27),(.17,.61,.32,.29),(.34,.18,.12,.32)],
    }[k]
    for l, s in LADOS:
        perfil = np.array([(t,a,b,0,-s*y) for t,a,b,y in f])*r
        # Las placas son de clavícula; con ARMROT caen bajo la coraza
        # cuando el personaje baja los brazos de la postura de enlace.
        anclas = (l+'ARMROT',l+'ARM1',l+'CHN') if k == 'manga' else (l+'CHN','CHEST',l+'ARMROT')
        m.torno(d.hueso(*anclas), d.pos(l+'ARM1'), s*X, Z,
                perfil, 4 if k == 'espalda_caja' else n, fase=math.pi/4 if k == 'espalda_caja' else 0)


# (avance en longitudes de hueso, radio en radios de miembro). Los extremos
# vuelven bajo la superficie y el motivo textil da la vuelta al puño.
PERFILES = {
    'brazal_copa': [(.32,.89),(.36,1.4),(.45,1.49),(.77,1.15),(.91,1.11),(.94,.73)],
    'venda': [(.15,.87),(.21,1.12),(.55,1.19),(.94,1.03),(.97,.7)],
    'brazal_punta': [(.13,.81),(.25,1.38),(.48,1.2),(.85,1.1),(.9,.67)],
    'brazal_nucleo': [(.4,.83),(.48,1.25),(.64,1.48),(.8,1.25),(.88,.84)],
    'manga_larga': [(.07,.85),(.16,1.25),(.38,1.46),(.6,1.25),(.82,1.08),(.87,.64)],
    'brazal_flor': [(.37,.84),(.41,1.58),(.6,1.19),(.67,1.47),(.89,1.1),(.92,.67)],
    'brazal_aleta': [(.22,.74),(.29,1.33),(.84,1.14),(.91,.67)],
    'brazal_escalon': [(.36,.82),(.42,1.17),(.65,1.42),(.73,1.13),(.89,.81)],
    'globo': [(.18,.82),(.28,1.46),(.55,1.7),(.72,1.5),(.86,1.16),(.93,.8)],
    'brazal_rizo': [(.28,.84),(.39,1.3),(.58,1.14),(.71,1.41),(.83,1.41),(.92,.72)],
    'brazal_bobina': [(.21,.78),(.28,1.26),(.41,1.13),(.71,1.35),(.8,.82)],
    'brazal_cuna': [(.17,.77),(.23,1.48),(.73,1.13),(.86,.7)],
    'bota_puno': [(.45,.75),(.52,1.23),(.61,1.38),(.86,1.08),(.91,.64)],
    'bota_aleta': [(.29,.83),(.35,1.34),(.76,1.11),(.92,.96),(.95,.62)],
    'bota_hoja': [(.54,.72),(.61,1.16),(.75,1.26),(.8,1.12),(.95,.69)],
    'bota_cometa': [(.53,.71),(.61,1.36),(.77,1.43),(.91,1.02),(.94,.68)],
    'bota_resorte': [(.51,.76),(.59,1.27),(.74,1.12),(.85,1.24),(.94,.79)],
}


def miembro(m, d, k, n):
    bota = k.startswith('bota')
    for l, s in LADOS:
        inicio, fin = ('LEG2', 'FOOT1') if bota else ('ARM2', 'HANDROT')
        huesos = [l+inicio, l+fin] + ([] if bota else [l+'ZARM%d'%j for j in range(4,8)])
        o = d.pos(l+inicio)
        v = d.pos(l+fin) - o
        eje, largo = unit(v), np.linalg.norm(v)
        r = d.radio(o, eje, largo, huesos, (.79, .86, .93) if bota else (.4, .58, .77))
        punta = {'brazal_punta': -.16, 'brazal_aleta': -.14, 'brazal_cuna': -.12,
                 'bota_aleta': -.14, 'bota_cometa': -.1}.get(k, 0.)
        # La entrepierna limita el semieje transversal, no el empeine. La
        # campana del pantalón comparte LEG2 pero no es parte de la bota.
        ancho = r
        if bota:
            limite = min(abs(o[0]), abs(d.pos(l+fin)[0]))*.93
            mayor = max(a for _,a in PERFILES[k])
            ancho = min(r, limite/mayor)
            r = min(r, 1.28*ancho)
        perfil = [(t*largo, a*r, a*ancho) for t,a in PERFILES[k]]
        h = d.hueso(l+inicio, l+'ZARM6')
        m.torno(h, o, eje, Z, perfil, n, pico=punta*largo)
        if k in ('brazal_nucleo', 'bota_hoja'):
            m.gema(h, o+v*.65+r*1.27*Z, r*np.array([.4,.42,.29]))


def cintura(m, d, k, n):
    if k.startswith('cola'):
        b = sorted((nombre for nombre in d.idx if 'TAIL' in nombre and nombre[-1].isdigit()), key=lambda x:int(x[-1]))
        o = d.pos(b[-2])
        v = d.pos(b[-1])-o
        h = d.hueso(b[-2])
        r = d.radio(o, unit(v), np.linalg.norm(v), b[-2:])
        if k == 'cola_cascabel':
            f = [(.21,.67),(.29,1.25),(.48,1.35),(.56,.96),(.66,1.27),(.84,1.32),(.9,.53)]
            m.torno(h, o, v, Y, [(t*np.linalg.norm(v), a*r, a*r) for t,a in f], n)
        else:
            for s in (-1,1):
                f = [(0,.33,1.22,0,0),(1,.41,1.29,0,0),(2.6,.03,.04,0,1.47*s)]
                m.torno(h, o+.56*v, X*s, Y, np.array(f)*r, 6)
        return
    h = d.hueso('STMC', 'WAIST')
    o = d.pos('STMC')
    r = d.hombro
    q = d.p[np.isin(d.h, [d.idx['STMC'], d.idx['WAIST']])] - o
    q = q[(abs(q[:, 1]) < r*.47) & (q[:, 2] > -1.1*r)]
    a = max(.5*r, q[:,2].max(initial=0))
    b = max(.55*r, abs(q[:,0]).max(initial=0))
    perfil = [(-.22,.78),(-.19,1.09),(.15,1.1),(.19,.81)]
    if k == 'cinto_doble':
        perfil = [(-.26,.8),(-.21,1.12),(-.04,1.04),(.11,1.15),(.2,.83)]
    m.torno(h, o, Y, Z, [(t*r,f*a,f*b) for t,f in perfil], n+2,
            pico=-.13*r if k == 'cinto_luna' else 0, sesgo=.074*r if k == 'cinto_cola' else 0)
    if k == 'cinto_celdas':
        for s in (-1,1):
            m.gema(h, o+a*Z+s*b*.46*X, r*np.array([.18,.22,.13]), 4)
    elif k in ('cinto_nudo', 'cinto_cola'):
        centro = o+Z*a+X*b*.46
        m.gema(h, centro, r*np.array([.21,.17,.16]))
        for s in (-1,1):
            f = [(0,.06,.12),(.34,.08,.15),(.71+.2*s,.03,.12)]
            m.torno(h, centro, -Y+.32*s*X+.32*Z, Z, np.array(f)*r, 4)
    else:
        m.gema(h, o+1.09*a*Z-(.14*r*Y if k == 'cinto_luna' else 0), r*np.array([.31,.27,.13]), 8)


def modelar(d, patron, compacto):
    m = Malla()
    n = 6 if compacto else 10
    funcion = (cabeza, hombros, miembro, cintura)[patron.slot]
    if patron.zona == 'botas':
        funcion = miembro
    funcion(m, d, patron.corte, n)
    return m
