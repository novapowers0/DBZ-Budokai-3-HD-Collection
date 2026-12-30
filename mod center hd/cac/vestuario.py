"""Vestuario del creador: cambia ZONAS ENTERAS del cuerpo por prendas PROPIAS del proyecto.

Zona = torso (cuello a cintura, con brazos hasta la muñeca), piernas, manos, pies y extras. La prenda va al cuerpo canónico y de ahí al
cuerpo que la viste, con sus pesos, sus normales, su tinta y su lámina: sustituye a lo que había, nada se pega encima de nada.
Cada fuente (vestuario/<nombre>.npz, la escribe empaqueta26.py) lleva malla, dibujo y rampas propios; el esqueleto y el contenedor salen
del juego del usuario al vestir. Ninguna prenda se recorta de un modelo oficial.
"""
import re
import struct
import sys
import tomllib
from collections import OrderedDict
from copy import deepcopy
from functools import lru_cache
from hashlib import sha256
from pathlib import Path

import numpy as np

import model_render as mr
import injertar_ropa as ir
import limites
import sdbh_orden_huesos as ho
from limites.esqueleto import Hoja
from awg_vertex_buffer import AwgVertexBuffer
from b3_gateway import DRAW, MAT, DrawTable, be32, clamp_awg_textures, replace_azt, set32, stripify
from skin_slots import SkinSlots

TOPE, NADA = 3261, 0xFFFFFFFF
PESO = 2097152      # bytes que admite el juego por modelo
ZONAS = ('torso', 'piernas', 'manos', 'pies', 'cabeza', 'extras')
CANON = 264


def sufijo(l): return l.lstrip('X').split('_', 1)[-1]


# ------------------------------------------------------------------ cuerpo canónico <-> cualquier cuerpo
SUELO, X_BR = -10.45, (1.9, 4.3, 6.65)
GROSOR = dict(pie=-9.9, pantorrilla=-7., rodilla=-4.75, muslo=-2.2, cadera=.1, cintura=1.6, pecho=3., hombros=4.1, cuello=5.)


def suave(x): x = np.clip(x, 0, 1); return x*x*(3-2*x)


class Cuerpo:
    """Modelo abierto con el doble peso del juego y las medidas que hacen falta para vestirlo."""

    def __init__(s, raw):
        s.cola = False; s.propio = ''; s.raw = bytes(raw); m = s.m = mr.Model(s.raw); s.B = np.array(m.worlds()); s.I = np.linalg.inv(s.B); s.suf = [sufijo(l) for l in m.labels]
        w = np.ones(len(m.vbone)); w0 = np.clip(m.avb.window_struct()['w'], 0, 1); w[:len(w0)] = w0; s.padre = np.array(m.parent); w[s.padre[m.vbone] < 0] = 1; s.W = w
        s.P, s.N = s.posar(); td = ir.triangulos_por_draw(m); s.DR = np.array([d for d, _ in td]); s.T = np.array([t for _, t in td], int); s.t = m.table
        s.ih = {n: i for i, n in reversed(list(enumerate(s.suf)))}; s.suelo = float(s.P[np.unique(s.T), 1].min())
        cab = [False]*len(s.suf); c = s.ih['NECK']
        for i, p in enumerate(m.parent): cab[i] = i == c or (p >= 0 and p != i and cab[p])
        s.cab = np.array(cab); s._tono = {}; s._medidas(); s.piel = s._piel()

    def posar(s, W=None):
        m = s.m; W = s.B if W is None else np.array(W); D = W@s.I; b = m.vbone; w = s.W[:, None, None] if hasattr(s, 'W') else 1.
        M = (D[b]*w+D[np.maximum(s.padre[b], 0)]*(1-w))@s.B[b]; N = np.einsum('nij,nj->ni', M[:, :3, :3], m.nrm)
        return np.einsum('nij,nj->ni', M[:, :3, :3], m.pos)+M[:, :3, 3], N/np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)

    def h(s, n): return s.B[s.ih[n]][:3, 3]

    def _medidas(s):
        h = s.h; k = (h('NECK')[1]-h('LLEGROT')[1])/5.16; O = ('LFOOT1', 'LLEG2', 'LLEGROT', 'STMC', 'CHEST', 'LARMROT', 'NECK', 'HEAD')
        s.ky = ([SUELO, -9.31, -4.75, -.48, 1.11, 2.38, 3.93, 4.68, 5.44], [s.suelo, *(h(n)[1] for n in O)]); s.kz = [h(n)[2] for n in ('LFOOT1', *O)]
        kl = (h('LLEGROT')[1]-s.suelo)/9.97; kh = h('LARMROT')[0]/1.9; s.ka = (h('LHANDROT')[0]-h('LARMROT')[0])/4.75; s.kc = k
        b = dict(pie=kl, pantorrilla=kl, rodilla=kl, muslo=(kl+k)/2, cadera=k, cintura=k, pecho=(k+kh)/2, hombros=kh, cuello=k); s.gy = np.array(sorted((GROSOR[z], b[z]) for z in GROSOR)); s.br = [h(n) for n in ('LARMROT', 'LARM2', 'LHANDROT')]; s.hx = h('LLEGROT')[0]

    def ajuste(s, P):
        """Reposo canónico -> reposo de este cuerpo, continuo por tramos."""
        P = np.asarray(P, float); x, y, z = P.T; X = abs(x); g = np.interp(y, *s.gy.T); c = suave((y-4.85)/.6); g = g*(1-c)+s.kc*c
        Y = np.where(y > 5.44, s.ky[1][-1]+(y-5.44)*s.kc, np.interp(y, *s.ky)); Z = z*g+np.interp(y, s.ky[0], s.kz); t = suave((-.1-y)/1.5)
        xt = X*g*(1-t)+np.where(X < 1, X*s.hx, s.hx+(X-1)*g)*t; L = s.br; hb = [q[0] for q in L]
        xb = np.where(X < 1.9, hb[0]-(1.9-X)*s.ka, np.where(X > 6.65, hb[2]+(X-6.65)*s.ka, np.interp(X, X_BR, hb))); yb = np.interp(X, X_BR, [q[1] for q in L])+(y-3.93)*s.ka; zb = np.interp(X, X_BR, [q[2] for q in L])+z*s.ka
        t = suave((X-1.35)/.75)*(y > 2.2)*(y < 6); return np.stack([np.sign(x)*(xt*(1-t)+xb*t), Y*(1-t)+yb*t, Z*(1-t)+zb*t], 1)

    def canonico(s, P):
        """La inversa de `ajuste`, por Newton vértice a vértice."""
        q = np.array(P, float); e = .01; U = np.eye(3)*e
        for _ in range(60):
            r = s.ajuste(q)-P; malos = np.abs(r).max(1) > 1e-4
            if not malos.any(): break
            p = q[malos]; J = np.stack([(s.ajuste(p+u)-s.ajuste(p-u))/(2*e) for u in U], 2)+1e-3*np.eye(3); q[malos] = p-.7*np.clip(np.linalg.solve(J, r[malos][..., None])[..., 0], -.6, .6)
        return q

    # -------------------------------------------------------------- piel y zonas
    def mat(s, d): return s.t.materials[s.t.draws[d]['material']]

    def tono(s, d):
        """Color plano dominante de un dibujo (mediana de los texeles que usa), 0..255."""
        if d not in s._tono: x = s.m.tex[s.mat(d)['tex']]; h, w = x.shape[:2]; u = s.m.uv[s.T[s.DR == d]].mean(1) % 1 if (s.DR == d).any() else np.zeros((1, 2)); s._tono[d] = np.median(x[(u[:, 1]*h).astype(int) % h, (u[:, 0]*w).astype(int) % w, :3], 0)*255
        return s._tono[d]

    def _piel(s):
        """(rampa, color) de la piel: la de la cara. Los nameks y demonios llevan el color en la lámina; los demás, en la rampa."""
        L = [d for d in np.unique(s.DR) if s.suf[s.t.draws[d]['group_bone']].endswith('FACE') and s.mat(d)['shader'] != NADA]
        q = np.array([x in ('NECK', 'HEAD') or 'FACE' in x for x in s.suf])[s.m.vbone[s.T]].all(1); d = max(L or np.unique(s.DR[q]), key=lambda x: ((s.DR == x) & q).sum()); return s.mat(d)['shader'], s.tono(d)

    def es_piel(s, d, m=45): return s.mat(d)['shader'] == s.piel[0] and s.mat(d)['tex'] != NADA and np.abs(s.tono(d)-s.piel[1]).max() < m

    def zonas(s):
        """Zona de cada triángulo. La piel se parte por hueso; una prenda va entera a la zona que ocupa, salvo el mono de una pieza."""
        if hasattr(s, 'Z'): return s.Z
        b = s.m.vbone; V = np.full(len(s.suf), 'torso', object)
        for i, n in enumerate(s.suf):
            if s.cab[i]: V[i] = 'cabeza'
            elif 'HAND' in n or 'FING' in n: V[i] = 'manos'
            elif 'FOOT' in n or 'TOE' in n: V[i] = 'pies'
            elif 'LEG' in n: V[i] = 'piernas'
        v = V[b]; T = s.T; tz = v[T]; Z = np.array([max(('cabeza', 'manos', 'pies', 'piernas', 'torso'), key=lambda z: ((r == z).sum(), z != 'torso')) for r in tz], object); s.q = q = s.canonico(s.P); Z[(tz == 'cabeza').any(1)] = 'cabeza'
        _, w = np.unique(np.round(s.P, 3), axis=0, return_inverse=True); w = w.reshape(-1); C = componentes(s.DR, w[T]); alto = q[:, 1]; X = np.abs(q[:, 0])
        for c in range(C.max()+1):
            k = C == c; d = s.DR[k][0]; z = Z[k]; n = len(z); f = {x: (z == x).sum()/n for x in ('torso', 'piernas', 'manos', 'pies', 'cabeza')}; vs = np.unique(T[k])
            if s.es_piel(d): continue
            if f['pies'] and alto[vs].max() < -2: z = 'pies'
            elif f['manos'] and X[vs].min() > 4.: z = 'manos'
            elif min(f['torso'], f['piernas']) > .25 and alto[vs].min() < -4: continue
            else: z = max(f, key=f.get)
            if z == 'piernas' and n < 60 and alto[vs].max() > 1.: z = 'torso'      # cabos de una faja: siguen al muslo, pero son de la faja
            if z == 'torso' and alto[vs].max() < 1.: z = 'piernas'      # bragueta y faldones cortos: van con el pantalón
            if z == 'cabeza' and alto[vs].max() < 5.45 and alto[vs].min() < 4.5: z = 'torso'      # solapas y bufandas que cuelgan del cuello
            if z == 'cabeza' and 5.45 <= alto[vs].max() < 5.9 and alto[vs].min() < 4.2 and s.mat(d)['shader'] != s.piel[0]: z = 'torso'      # camiseta que tapa el cuello: es ropa, no cabeza
            if z == 'cabeza' and 5.45 <= alto[vs].max() < 5.6 and alto[vs].min() < 4.5: z = np.where(X[T[k]].max(1) > 1.12, 'torso', 'cabeza')      # placas de Cooler: el cuello se queda
            elif z == 'torso' and X[vs].min() > 4.7 and n > 24: z = 'manos'      # muñequeras y puños de guante: con las manos
            Z[k] = z
        s.Z = Z; return Z


def componentes(D, T):
    """Pieza suelta a la que pertenece cada triángulo (mismo dibujo y vértices compartidos), numeradas por orden."""
    v = np.unique(T*(int(D.max())+1)+D[:, None], return_inverse=True)[1].reshape(-1, 3); m = np.arange(v.max()+1)
    while True:      # cada vértice toma la etiqueta más baja de sus vecinos hasta que nada cambia
        t = m[v].min(1); n = m.copy(); np.minimum.at(n, v.ravel(), np.repeat(t, 3)); n = n[n]
        if (n == m).all(): return np.unique(t, return_inverse=True)[1]
        m = n


# ------------------------------------------------------------------ láminas: se copia el DXT3 nativo y, para teñir, solo los dos colores de cada bloque
def _rgb(c): return np.stack([(c >> 11 & 31)*255/31, (c >> 5 & 63)*255/63, (c & 31)*255/31], -1)


def _565(a): q = (np.clip(a, 0, 255)*[31, 63, 31]/255+.5).astype(np.uint16); return q[..., 0] << 11 | q[..., 1] << 5 | q[..., 2]


def tenir(blob, f):
    """Aplica f(rgb 0..255) a los colores extremos de cada bloque: la tinta y los pliegues quedan como los dibujó el juego."""
    b = np.frombuffer(blob, np.uint8, offset=128).reshape(-1, 16).copy(); c = b[:, 8:12].copy().view('<u2').astype(np.int32); b[:, 8:12] = _565(f(_rgb(c))).astype('<u2').view(np.uint8).reshape(-1, 4); return blob[:128]+b.tobytes()


def hsv_a_rgb(h, s, v):
    i = (np.array([5, 3, 1])+h/60) % 6; return 255*v*(1-s*np.clip(np.minimum(i, 4-i), 0, 1))


def rgb_a_hsv(c):
    r, g, b = c = np.asarray(c, float)/255; v = c.max(); d = v-c.min()
    return (0. if d < 1e-6 else ((g-b)/d % 6 if v == r else (b-r)/d+2 if v == g else (r-g)/d+4)*60), (d/v if v else 0.), v


def girar(c, q):
    """Color de fábrica + (h, s, v) de la ficha: h gira, s y v suman. Sobre blanco, subir s da color."""
    h, s, v = rgb_a_hsv(c); return hsv_a_rgb((h+q[0]) % 360, np.clip(s+q[1]/100, 0, 1), np.clip(v+q[2]/100, 0, 1))


def recolor(pal):
    """pal = [(color de fábrica, color nuevo)]: cada texel conserva su nivel (tinta, mancha o plano) dentro de la familia que más se le parece."""
    S = np.array([p[0] for p in pal], float); D = np.array([p[1] for p in pal], float)
    def f(a):
        k = (a@S.T)/np.maximum((S*S).sum(1), 1); e = np.linalg.norm(a[..., None, :]-k[..., None]*S, axis=-1); i = e.argmin(-1); q = np.take_along_axis(k, i[..., None], -1); r = a-q*S[i]; m = np.array([np.allclose(x, y) for x, y in zip(S, D)])[i]
        return np.where(m[..., None], a, q*D[i]+r*.3)
    return f


# ------------------------------------------------------------------ corte y costura del cuello
def contorno(q, abajo, n=12):
    """Altura a la que una prenda cierra alrededor de cada pierna (o cintura): el peor de los `n` sectores."""
    c = q.mean(0); a = np.arctan2(q[:, 0]-c[0], q[:, 2]-c[2]); k = ((a+np.pi)/(2*np.pi)*n).astype(int) % n; y = [q[k == i, 1] for i in range(n) if (k == i).any()]
    return max(v.min() for v in y) if abajo else min(v.max() for v in y)


def cortar(V, T, c, arriba, y=None):
    """Corta los triángulos por el plano y canónico = c y se queda con un lado. V: dict de atributos por vértice (q = canónico). `y`: alturas sobre el corte, si no son las de q."""
    y = V['q'][:, 1]-c if y is None else y; y = y if arriba else -y; d = y >= 0; k = d[T].sum(1); out = [T[k == 3]]; nuevos = {}; ext = []; n = len(y)
    def medio(a, b):
        r = (min(a, b), max(a, b))
        if r not in nuevos: nuevos[r] = n+len(ext); ext.append((a, b, y[a]/(y[a]-y[b])))
        return nuevos[r]
    L = []
    for t in T[(k == 1) | (k == 2)]:
        i = int(np.argmax(d[t]) if d[t].sum() == 1 else np.argmin(d[t])); a, b, e = (int(x) for x in np.roll(t, -i)); p, q = medio(a, b), medio(a, e)
        L += [(a, p, q)] if d[a] else [(p, b, e), (p, e, q)]
    if not L: return V, out[0], np.zeros(0, int)
    a, b, t = (np.array(x) for x in zip(*ext)); r = t[:, None]; W = {}
    for z, x in V.items(): W[z] = np.concatenate([x, np.where(t < .5, x[a], x[b]) if x.ndim == 1 else x[a]*(1-r)+x[b]*r])
    return W, np.r_[out[0], np.array(L)], np.arange(n, n+len(ext))


CUELLO = 4.95      # media altura del cuello canónico: ahí todos los luchadores tienen un tubo limpio
ARO = 4.72      # altura del aro de unión de rostro26


def coser(V, borde, meta, resto=(), alto=.9):
    """Lleva el borde del escote al contorno del cuello de quien lo viste y reparte el cambio hacia abajo. `resto`: la demás piel del escote (Trunks trae cuello y pecho en dos piezas), que se mueve con él."""
    if not len(borde) or len(meta) < 3: return
    c = meta.mean(0); g = lambda p: np.arctan2(p[:, 0]-c[0], p[:, 2]-c[2]); o = np.argsort(g(meta)); M = meta[o]; a = g(M); a = np.r_[a[-1]-2*np.pi, a, a[0]+2*np.pi]; M = np.r_[M[-1:], M, M[:1]]
    en = lambda p: np.stack([np.interp(g(p), a, M[:, i]) for i in range(3)], 1); B = V['P'][borde]; D = en(B)-B; ab = g(B); o = np.argsort(ab); x = np.r_[ab[o][-1]-2*np.pi, ab[o], ab[o][0]+2*np.pi]; D = np.r_[D[o][-1:], D[o], D[o][:1]]
    for v in (V, *resto): k = suave(1-(CUELLO-v['q'][:, 1])/alto)*(1 if v is V else suave((1.9-np.abs(v['q'][:, 0]))/.5)); v['P'] = v['P']+k[:, None]*np.stack([np.interp(g(v['P']), x, D[:, i]) for i in range(3)], 1)


def igualar(x, meta):
    """Pone en el borde del escote los mismos puntos que tiene el cuello del anfitrión. Sin ellos, el escote pasa recto por donde el cuello hace pico (barbilla de Vegeta) y se abre una rendija."""
    V, T, borde = x['V'], x['T'], x['borde']
    if len(borde) < 2 or len(meta) < 3: return
    c = meta.mean(0); g = lambda p: np.arctan2(p[:, 0]-c[0], p[:, 2]-c[2]); A = np.unique(np.round(g(meta), 4)); P = V['P']; G = g(P); en = np.zeros(len(P), bool); en[borde] = True; ext, nuevos, fuera = [], [], np.zeros(len(T), bool); n = len(P)
    for i in np.nonzero(en[T].sum(1) == 2)[0]:
        a, b, e = (int(v) for v in np.roll(T[i], -int(np.argmin(en[T[i]]))-1)); d = (G[b]-G[a]+np.pi) % (2*np.pi)-np.pi
        if abs(d) < .01 or abs(d) > 2.5: continue
        f = ((A-G[a]+np.pi) % (2*np.pi)-np.pi)/d; f = np.sort(f[(f > .03) & (f < .97)])
        if not len(f): continue
        r = G[a]+f*d; ux, uz = np.cos(r), -np.sin(r); da, db = ((P[v, 0]-c[0])*ux+(P[v, 2]-c[2])*uz for v in (a, b)); k = da/(da-db); v = [a, *range(n+len(ext), n+len(ext)+len(k)), b]; ext += [(a, b, z) for z in k]; fuera[i] = True; nuevos += [(v[j], v[j+1], e) for j in range(len(v)-1)]
    if not ext: return
    a, b, t = (np.array(z) for z in zip(*ext)); r = t[:, None]
    for z, y in V.items(): V[z] = np.concatenate([y, np.where(t < .5, y[a], y[b]) if y.ndim == 1 else y[a]*(1-r)+y[b]*r])
    x['T'] = np.r_[T[~fuera], np.array(nuevos)]; x['borde'] = np.r_[borde, np.arange(n, n+len(ext))]


def soldar(aros):
    """Los dos bordes del cuello se mueven como uno: mismo hueso y mismo peso en todo el aro. Si no, al girar la cabeza se abre una rendija."""
    B, W = (np.concatenate([V[z][b] for V, b in aros]) for z in 'BW')
    if not len(B): return
    n = np.bincount(B).argmax(); w = float(np.median(W[B == n]))
    for V, b in aros: V['B'][b] = n; V['W'][b] = w


GIROS = [(g, i) for g in (0, 25, 45, 60, 75) for i in (-8, 12)]


def _giros(h):
    """Piel de la cara y las orejas con la cabeza vuelta hacia un lado, por delante de los hombros: (puntos, eje). El otro lado sale por simetría."""
    k = (h.zonas() == 'cabeza') & np.isin(h.DR, [d for d in np.unique(h.DR) if h.es_piel(d, 60)]) & (np.array(h.suf)[h.m.vbone[h.T]] != 'NECK').all(1); t = h.P[h.T[k]]; o = h.h('HEAD'); L = []
    p = np.unique(np.concatenate([t.reshape(-1, 3), t.mean(1), (t+np.roll(t, 1, 1)).reshape(-1, 3)/2]).round(3), axis=0)-o; p = np.concatenate([p, p*[-1, 1, 1]])
    for g, i in GIROS:
        a, b = np.radians(g), np.radians(i); X = np.array([[1, 0, 0], [0, np.cos(b), -np.sin(b)], [0, np.sin(b), np.cos(b)]]); Y = np.array([[np.cos(a), 0, np.sin(a)], [0, 1, 0], [-np.sin(a), 0, np.cos(a)]]); L.append(p@(Y@X).T+o)
    return np.concatenate(L), o


def _despejar(h, L, tope=.62, hueco=.05):
    """Cuello alto o solapa que la mandíbula atraviesa al volver la cabeza: se abre lo justo, igual a los dos lados. Con la cabeza de su dueño no hace nada."""
    L = [x for x in L if not x['piel'] and 'propia' not in x and len(x['T'])]
    if not L or all(x['c'].raw == h.raw for x in L): return
    n = np.cumsum([0]+[len(x['V']['P']) for x in L]); P = np.concatenate([x['V']['P'] for x in L]); y = np.concatenate([x['V']['q'][:, 1] for x in L]); T = np.concatenate([x['T']+a for x, a in zip(L, n)]); T = T[(y[T].max(1) > 4.4) & (np.abs(P[T][:, :, 0]).min(1) < 2.6*h.kc)]
    if not len(T): return
    c, o = _giros(h); c = c[(c[:, 1] < P[T][:, :, 1].max()) & (c[:, 0] > -.2)]
    if not len(c): return
    _, w = np.unique(np.round(np.abs(P[:, :1]), 3)*[1, 0, 0]+np.round(P, 3)*[0, 1, 1], axis=0, return_inverse=True); w = w.reshape(-1); D = np.zeros(w.max()+1); e = np.c_[P[:, 0], P[:, 2]-o[2]]; e /= np.maximum(np.hypot(*e.T), 1e-6)[:, None]; pesa = suave((y-4.05)/.55)
    r = np.hypot(c[:, 0], c[:, 2]-o[2]); g = np.floor(np.c_[c[:, 1]/h.kc/.07, np.degrees(np.arctan2(c[:, 0], c[:, 2]-o[2]))/5]); i = np.argsort(-r); c = c[i[np.unique(g[i], axis=0, return_index=True)[1]]]      # solo el perfil de fuera
    a = np.c_[np.zeros(len(c)), c[:, 1], np.full(len(c), o[2])]; d = c-a; R = np.hypot(d[:, 0], d[:, 2]); ds = np.r_[T, T[:, [1, 2, 0]]]
    for _ in range(10):
        Q = P.copy(); Q[:, [0, 2]] += e*(D[w]*pesa)[:, None]; t = Q[T]; e1, e2 = t[:, 1]-t[:, 0], t[:, 2]-t[:, 0]; q = np.cross(d[:, None], e2[None]); de = (q*e1).sum(-1); de = np.where(np.abs(de) < 1e-9, 1e-9, de)
        s = a[:, None]-t[None, :, 0]; u = (s*q).sum(-1)/de; f = np.cross(s, e1[None]); v = (f*d[:, None]).sum(-1)/de; k = (f*e2).sum(-1)/de; x = np.where((u >= 0) & (v >= 0) & (u+v <= 1) & (k > 0) & (k < 1+hueco*h.kc/np.maximum(R, 1e-6)[:, None]), (1-k)*R[:, None]+hueco*h.kc, 0); x[x > 1.1*tope*h.kc] = 0; m = x.max(0)
        if m.max() < 1e-3: break
        E = np.zeros(len(D)); np.maximum.at(E, w[T].ravel(), np.repeat(m, 3)); D = np.minimum(D+.7*E, tope*h.kc)
    for _ in range(2):      # sin escalones: cada punto acompaña a sus vecinos
        S = np.zeros(len(D)); N = np.zeros(len(D)); np.add.at(S, w[ds[:, 0]], D[w[ds[:, 1]]]); np.add.at(N, w[ds[:, 0]], 1); D = np.maximum(D, .8*S/np.maximum(N, 1))
    P[:, [0, 2]] += e*(D[w]*pesa)[:, None]
    for x, i, j in zip(L, n, n[1:]): x['V']['P'] = P[i:j]
    return D.max()/h.kc


def alturas(c, Y):
    """Altura de cada vértice sobre el corte del cuello: plano a la altura Y y, por delante, en cuesta entre la garganta y la barbilla, que baja más que medio cuello y es cara."""
    return c.q[:, 1]-np.clip(5.07-1.38*(c.q[:, 2]-.5), 4.78, Y)


def _anillo(c, Y):
    """(centro z, ángulos, radios) del cuello de `c` a la altura Y, en canónico."""
    t = np.c_[c.q[:, 0], alturas(c, Y)+Y, c.q[:, 2]][c.T[base_cuello(c)]]; a, b = t.reshape(-1, 3), np.roll(t, -1, 1).reshape(-1, 3); m = (a[:, 1] < Y) != (b[:, 1] < Y); a, b = a[m], b[m]; q = a+(b-a)*((Y-a[:, 1])/(b[:, 1]-a[:, 1]))[:, None]; z = (q[:, 2].min()+q[:, 2].max())/2
    g = np.arctan2(q[:, 0], q[:, 2]-z); o = np.argsort(g); g, r = g[o], np.hypot(q[:, 0], q[:, 2]-z)[o]; return z, np.r_[g[-1]-2*np.pi, g, g[0]+2*np.pi], np.r_[r[-1], r, r[0]]


def _afinar(h, V, anillo, f, quietos):
    """Un cuello más ancho que el escote (Piccolo, Buu) entra en él: se estrecha en el corte y recupera su ancho al subir."""
    z, g, r = anillo; q = V['q']; v = q[:, [0, 2]]-[0, z]; R = np.hypot(*v.T); e = np.minimum(1, 1.04*np.interp(np.arctan2(*v.T), g, r)/np.maximum(R, 1e-6)); k = suave(1-f/.55)*suave((e-.55)/.15); k[[tuple(p) in quietos for p in np.round(V['P'], 3)]] = 0
    m = (k > 0) & (e < 1); q[m[:, None] & [True, False, True]] = ([0, z]+v*(1+(e-1)*k)[:, None])[m].ravel(); V['P'][m] = h.ajuste(q[m])


# ------------------------------------------------------------------ prenda
def base_cuello(c):
    """Triángulos de piel del cuello y el escote (los que hay que partir por el cuello) de un cuerpo."""
    piel = np.isin(c.DR, [d for d in np.unique(c.DR) if c.t.draws[d]['prim'] == 5 and c.es_piel(d)]); y = c.q[c.T][:, :, 1]; X = np.abs(c.q[c.T][:, :, 0]).max(1); return piel & (X < 1.9) & (y.max(1) < 5.75) & (y.min(1) > 2.) & np.isin(c.Z, ('cabeza', 'torso'))


def aro_propio(q):
    """Los 10 puntos del aro de cuello común a las cabezas y la ropa propias (y = ARO); None si no lo tiene."""
    q = np.unique(np.round(q[np.abs(q[:, 1]-ARO) < .01], 2)+0., axis=0); return q if len(q) == 10 else None


def tubo(c, k, Y=CUELLO):
    """True si la piel cruza la altura de corte alrededor de todo el cuello."""
    if not k.any(): return False
    t = np.c_[c.q[:, 0], alturas(c, Y)+Y, c.q[:, 2]][c.T[k]]; a, b = t.reshape(-1, 3), np.roll(t, -1, 1).reshape(-1, 3); m = (a[:, 1] < Y) != (b[:, 1] < Y); a, b = a[m], b[m]
    if len(a) < 12: return False
    q = a+(b-a)*((Y-a[:, 1])/(b[:, 1]-a[:, 1]))[:, None]; q = q[np.abs(q[:, 0]) < 1.6]; g = np.sort(np.arctan2(q[:, 0], q[:, 2]-(q[:, 2].min()+q[:, 2].max())/2)); return q[:, 2].min() < -.2 and np.diff(np.r_[g, g[0]+2*np.pi]).max() < 1.1


def partes(c, zona, dibujos=None, quita=None, suma=None):
    """Mallas canónicas de una zona del dueño, una por material: [dict(V, T, d, piel, borde)]."""
    Z = c.zonas(); k = Z == zona; piel = {int(d) for d in np.unique(c.DR) if c.es_piel(d)}; cu = np.zeros(len(k), bool)
    if dibujos is not None: k &= np.isin(c.DR, dibujos) | (zona == 'torso') & np.isin(c.DR, list(piel))
    if quita is not None: k &= ~quita
    if suma is not None: k |= suma
    if zona == 'torso':
        cu = base_cuello(c)
        if tubo(c, cu): k &= ~cu
        else: cu[:] = False
    L = []
    for d in sorted({int(x) for x in np.unique(c.DR[k | cu])}):
        T = c.T[(k | cu) & (c.DR == d)]; us, t = np.unique(T, return_inverse=True); t = t.reshape(-1, 3); q = c.q[us]; V = dict(q=q, P=q.copy(), N=c.N[us], U=c.m.uv[us].astype(float), B=c.m.vbone[us].astype(int), W=c.W[us]); borde = np.zeros(0, int)
        if (cu & (c.DR == d)).any():
            m = cu[(k | cu) & (c.DR == d)]; V, a, borde = cortar(V, t[m], CUELLO, False, alturas(c, CUELLO)[us]); t = np.r_[t[~m], a]
        if len(t): L.append(dict(V=V, T=t, d=d, piel=d in piel, borde=borde))
    return L


def brazos(c):
    """Triángulos del brazo desnudo."""
    k = (c.zonas() == 'torso') & np.isin(c.DR, [d for d in np.unique(c.DR) if c.es_piel(d) and np.abs(c.q[c.T[c.DR == d]][:, :, 0]).max() > 4]); q = c.q[c.T]; return k & (np.abs(q[:, :, 0]).min(1) > 1.85) & (q[:, :, 1].min(1) > 2.2)


def bandas(c):
    """Muñequeras y puños de guante de la malla del cuerpo."""
    return (c.zonas() == 'manos') & np.isin(c.DR, [d for d in np.unique(c.DR) if c.t.draws[d]['prim'] == 5 and not c.es_piel(d)])


def reparto_brazos(h, c):
    """(triángulos del dueño que no vienen, los que vienen de más, propios que se quedan, propias bandas que sobran). Quien se viste conserva sus brazos si la prenda los deja al aire."""
    X = lambda m, k: np.abs(m.q[np.unique(m.T[k]), 0]); no = lambda m: np.zeros(len(m.T), bool); bd, bh = brazos(c), brazos(h); tela = (c.Z == 'torso') & ~bd & (c.q[c.T][:, :, 1].min(1) > 2.2); manga = X(c, tela).max() if tela.any() else 0.
    if not bd.any() or manga > 5.: return no(c), no(c), no(h), bandas(h), manga      # manga larga: tapa muñequeras y puños
    fin = X(c, bd).max(); lleno = lambda m, k: k.any() and all(((np.abs(m.q[m.T[k]][:, :, 0]).min(1) <= x) & (np.abs(m.q[m.T[k]][:, :, 0]).max(1) >= x)).any() for x in np.arange(manga, min(fin, 5.9)-.2, .2))
    suelto = not np.isin(np.unique(c.T[bd]), np.unique(c.T[~bd])).any()
    if suelto and lleno(h, bh) and X(h, bh).min() < manga-.1 and X(h, bh).max() > min(fin, 5.9)-.15: return bd, no(c), bh, no(h), manga
    return no(c), no(c) if bandas(h).any() or fin > 6.3 else bandas(c), no(h), no(h), manga


def brazo(c):
    """Radio del antebrazo desnudo en medidas canónicas; None si lleva manga."""
    if not hasattr(c, '_brazo'):
        k = (c.zonas() == 'torso') & np.isin(c.DR, [d for d in np.unique(c.DR) if c.es_piel(d)]); q = c.q[np.unique(c.T[k])]; q = q[(np.abs(q[:, 0]) > 5.1) & (np.abs(q[:, 0]) < 6.2) & (q[:, 1] > 2.2)]
        c._brazo = float(np.linalg.norm(q[:, 1:]-q[:, 1:].mean(0), axis=1).mean()) if len(q) > 8 else None
    return c._brazo


def al_cuerpo(h, c, L):
    """Lleva las partes canónicas de `c` al cuerpo `h`: posición, normales y huesos con su peso. El brazo toma el grosor de quien se viste."""
    g = np.clip((brazo(h) or .54)/(brazo(c) or .54), .75, 1.08)
    def A(q): X = np.abs(q[:, 0]); f = 1+(g-1)*suave((X-2.2)/1.2)*(q[:, 1] > 2.2); return h.ajuste(np.stack([q[:, 0], 3.93+(q[:, 1]-3.93)*f, q[:, 2]*f], 1))
    for p in L:
        V = p['V']; e = .02; N = V['N']; V['P'] = A(V['q']); J = np.stack([(A(V['q']+e*u)-A(V['q']-e*u))/(2*e) for u in np.eye(3)], 2); I = np.linalg.inv(J+1e-6*np.eye(3)); n = np.einsum('nji,nj->ni', I, N); V['N'] = n/np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        B, W = V['B'].copy(), V['W'].copy()
        for b in np.unique(B):
            a, propio = b, True
            while c.suf[a] not in h.ih: a, propio = c.padre[a], False
            k = V['B'] == b; B[k] = h.ih[c.suf[a]]
            if c.suf[a] == 'LARM2' and 'LZARM4' in h.ih: B[k] = h.ih['LZARM4']      # el antebrazo que se estira de Piccolo
            if not propio or h.padre[h.ih[c.suf[a]]] < 0: W[k] = 1.
        V['B'], V['W'] = B, W
    return L


def _holgar(h, L, T, hueco=.12):
    """Muñequera o venda sobre un antebrazo más grueso: cada punto se separa lo justo para que la piel de debajo no lo muerda. En la postura de reposo del cuerpo `h`."""
    u = np.array([(i, j, 5-i-j) for i in range(6) for j in range(6-i)])/5; S = np.einsum('kv,tvc->tkc', u, h.P[T]).reshape(-1, 3); m = h.kc
    for x in L:
        P = x['V']['P']
        for lado in (1, -1):
            k = np.flatnonzero(P[:, 0]*lado > 0)
            if not len(k): continue
            X = P[k, 0]; s = S[(S[:, 0] > X.min()-.3*m) & (S[:, 0] < X.max()+.3*m) & (np.abs(S[:, 1]-P[k, 1].mean()) < 1.5*m)]; D = np.abs(s[None, :, 0]-X[:, None]) < .15*m; ok = D.any(1)
            C = np.stack([[(s[d, i].min()+s[d, i].max())/2 if d.any() else 0 for i in (1, 2)] for d in D]); v = P[k, 1:]-C; r = np.maximum(np.hypot(*v.T), 1e-6); e = v/r[:, None]
            d = s[None, :, 1:]-C[:, None]; R = np.hypot(d[..., 0], d[..., 1]); de = (d*e[:, None]).sum(-1); n = np.where(D & (de > .85*R), R, 0).max(1)+hueco*m; f = ok & (n > r)
            P[k[f], 1:] = (C+e*np.minimum(n, r+.4*m)[:, None])[f]


# ------------------------------------------------------------------ montaje
def laminas(raw):
    """[(descriptor de 48 B, DDS)] del modelo."""
    a = raw.find(b'#AZT'); n, i = struct.unpack_from('>II', raw, a+0x10); L = []
    for k in range(n):
        d = a+be32(raw, a+i+4*k); o, t = struct.unpack_from('>II', raw, d+0x14); L.append((bytes(raw[d:d+48]), bytes(raw[a+o:a+o+t])))
    return L


def _poner_laminas(raw, L):
    """Bloque #AZT nuevo con la misma disposición que los nativos y su número en todas las mallas (cuerpo, manos y caras)."""
    a = raw.find(b'#AZT'); n = len(L); ini = 0x20+4*n; dato = (ini+48*n+127) & ~127; D = bytearray(); X = bytearray()
    for k, (d, b) in enumerate(L):
        h, w = struct.unpack_from('<II', b, 12); d = bytearray(d); struct.pack_into('>I', d, 0, k); struct.pack_into('>HHHHHHII', d, 8, w, h, w.bit_length()-1, h.bit_length()-1, w, h, dato+len(X), len(b)); D += d; X += b
    z = bytearray(raw[a:a+0x20]); struct.pack_into('>II', z, 0x10, n, 0x20); z += struct.pack('>%dI' % n, *(ini+48*k for k in range(n)))+D; z += bytes(dato-len(z)); r = replace_azt(bytearray(raw), bytes(z+X)); clamp_awg_textures(r, n); return bytes(r)


def _emitir(h, queda, nuevos, mats):
    """Rehace la malla del cuerpo: los dibujos propios intactos se copian byte a byte y los `nuevos` = [(grupo, prim, material, V, T)] se añaden."""
    av, t = h.m.avb, h.t; w0 = np.array(av.window_struct()); ib = av.indices(); ss = SkinSlots(av); VB = []; IB = []; D = {}; total = 0; pos = {}
    def ventanas(a):
        nonlocal total
        out = []
        for x in a:
            k = x.tobytes()
            if k not in pos: pos[k] = total; total += 1; VB.append(k)
            out.append(pos[k])
        return out
    def dibujo(g, prim, mi, seq, molde):
        D.setdefault(g, []).append((mi, prim, len(IB), len(seq)-2 if prim == 5 else len(seq)//3, min(seq), max(seq)+1-min(seq), molde)); IB.extend(seq)
    for i, d in enumerate(t.draws):
        k = h.DR == i; s, c = d['B']; molde = bytes(av.data[d['abs']:d['abs']+0x60])
        if not c or (k.any() and not queda[k].any()): continue
        if queda[k].all(): seq = ib[s:s+c+2] if d['prim'] == 5 else ib[s:s+3*c]
        else: T = [tuple(int(v) for v in x) for x in h.T[k & queda]]; seq = stripify(T) if d['prim'] == 5 else [v for x in T for v in x]
        u = sorted(set(seq)); r = dict(zip(u, ventanas(w0[u]))); dibujo(d['group_bone'], d['prim'], d['material'], [r[v] for v in seq], molde)
    piel = next(d for d in t.draws if d['prim'] == 5); mp = bytes(av.data[piel['abs']:piel['abs']+0x60])
    for g, prim, mi, V, T in nuevos:
        if not len(T): continue      # el corte del cuello se la ha llevado entera
        us, k = np.unique(T, return_inverse=True); k = k.reshape(-1, 3); B, W, P, N = V['B'][us].copy(), V['W'][us].copy(), V['P'][us], V['N'][us]; a = np.zeros(len(us), w0.dtype)
        if prim == 5:
            for b in np.unique(B):
                q = B == b; e = ss.effective_bone(int(b))
                if e != b or not ss.skins(int(h.padre[b])): p = q & (W < .5); B[q] = e; B[p] = ss.effective_bone(int(h.padre[b])); W[q] = 1.
            a['bone'] = [ss.slot_of[int(b)] for b in B]; a['w'] = W
        else: B[:] = g; a['w'] = 1.
        a['pos'] = np.einsum('nij,nj->ni', h.I[B][:, :3, :3], P)+h.I[B][:, :3, 3]; a['nrm'] = np.einsum('nij,nj->ni', h.I[B][:, :3, :3], N); a['uv'] = V['U'][us]; a['marker'] = NADA
        v = ventanas(a); TT = [tuple(v[j] for j in x) for x in k]; TT = [x for x in TT if len(set(x)) == 3]
        m2 = mp if g == piel['group_bone'] else next(x[6] for x in D.get(g, [])) if g in D else next(bytes(av.data[d['abs']:d['abs']+0x60]) for d in t.draws if d['group_bone'] == g)
        dibujo(g, prim, mi, stripify(TT) if prim == 5 else [j for x in TT for j in x], m2)
    if total > TOPE: raise ValueError(f'demasiado detalle: {total} vértices de {TOPE}')
    nd = sum(map(len, D.values())); pre = (len(mats)*MAT+nd*DRAW+15) & ~15; o = av.grow(max(av.n, total), max(av.n_ib, len(IB)), pre=pre); b, a = o.data, o.awg0; c = av.vb0
    set32(b, a+0x20, c-a); set32(b, a+0x24, len(mats)); b[c:c+MAT*len(mats)] = b''.join(mats); c += MAT*len(mats); ejes = a+be32(b, a+0x14)
    for g in {d['group_bone'] for d in t.draws}:
        L = D.get(g, []); set32(b, a+be32(b, ejes+g*80+0x34)+4, c-a if L else 0)
        for k, (mi, prim, ini, n, va, vn, molde) in enumerate(L):
            b[c:c+DRAW] = molde; set32(b, c, len(L) if not k else 0); set32(b, c+0x24, mi << 16); set32(b, c+0x30, prim)
            for j, x in enumerate((va, vn, ini, n)): set32(b, c+0x38+4*j, x)
            c += DRAW
    VB += [VB[0]]*(o.n-total); b[o.vb0:o.vb0+44*o.n] = b''.join(VB); struct.pack_into('>%dH' % o.n_ib, b, o.ib_abs, *IB, *[0xFFFF]*(o.n_ib-len(IB))); return bytes(b), total, nd


def partir(x, y):
    """Añade vértices donde la pieza cruza la altura `y`, sin cambiar su forma."""
    a, b = cortar(x['V'], x['T'], y, True), cortar(x['V'], x['T'], y, False); n = len(a[0]['q']); x['V'] = {k: np.concatenate([a[0][k], b[0][k]]) for k in a[0]}; x['T'] = np.r_[a[1], b[1]+n]


def alargar(L, d):
    """Baja `d` el bajo del pantalón (en canónico): solo de la rodilla abajo y sin tocar la rodilla."""
    for p in L:
        q = p['V']['q']; q[:, 1] -= d*suave((-4.75-q[:, 1])/2.4)


def propias(h, k):
    """Los triángulos `k` de quien se viste, como partes con sus mismos vértices."""
    L = []
    for d in np.unique(h.DR[k]):
        us, t = np.unique(h.T[k & (h.DR == d)], return_inverse=True); L.append(dict(V=dict(q=h.q[us].copy(), P=h.P[us].copy(), N=h.N[us], U=h.m.uv[us].astype(float), B=h.m.vbone[us].astype(int), W=h.W[us]), T=t.reshape(-1, 3), d=int(d), piel=h.es_piel(d), borde=np.zeros(0, int), c=h, propia=True, us=us))
    return L


COLA = tuple(f'LOBI{i}' for i in range(1, 5)); PUNTAS = np.array([[.9, y, 1.5] for y in (1.2, .4, -.4, -1.2)])


def con_cola(raw):
    """raw + la cadena de huesos del cabo de una faja, caída a su izquierda. La mueve la física del juego (cola_cinturon en el elenco)."""
    h = Cuerpo(raw); n = len(h.suf); L = [x for x in COLA if x not in h.ih]; fam = h.m.labels[h.ih['CHEST']][:-len('CHEST')]; b = bytearray(raw)
    if L: b = bytearray(limites.encajar(h.raw, dbz3_modelo_sin_limites=True, padre=n-1, hojas=[Hoja(fam+x, (0, 0, 0)) for x in L]))
    m = ho.leer(b); ax, g0, a, bn = m['axes'], m['g0'], m['a'], m['bones']; nom = h.suf+L; hijo, herm, pad = map(list, ho.arbol_awg(b, m)); A = h.ajuste(PUNTAS); G = np.eye(4); G[:3, :3] = [[1, 0, 0], [0, 0, -1], [0, 1, 0]]; ant = h.B[h.ih['STMC']]
    if L:      # nacen colgados del último hueso (siempre se puede): el primero pasa a STMC y cada uno al anterior
        hijo[n-1] = None; herm[n:] = [None]*len(L)
        for i, x in enumerate(L, n):
            p = pad[i] = nom.index('STMC' if x == COLA[0] else COLA[COLA.index(x)-1]); k = hijo[p]
            if k is None: hijo[p] = i
            else:
                while herm[k] is not None: k = herm[k]
                herm[k] = i
    for x, p in zip(COLA, A):
        i = nom.index(x); G[:3, 3] = p; pa = nom[pad[i]]; M = np.linalg.inv(ant if pa in COLA+('STMC',) else h.B[h.ih[pa]])@G; ant = G.copy(); q = _cuaternion(M[:3, :3]); struct.pack_into('>7f', b, ax+80*i, *q, *M[:3, 3])
    if not L: return bytes(b)
    for i in range(len(nom)):
        for j, z in enumerate((hijo[i], herm[i], pad[i])): struct.pack_into('>I', b, ax+80*i+0x38+4*j, 0 if z is None else ax-g0+80*z); struct.pack_into('>I', b, a+bn+32*i+8+4*j, 0 if z is None else bn+32*z)
    P = [be32(b, ax+80*i+0x34) for i in range(len(nom))]; R = [bytes(b[g0+q:g0+q+20]) for q in P]
    if max(P)+20-min(P) >= 20*len(P)+16: raise ValueError('huesos de la faja')
    for i, x in enumerate(R): struct.pack_into('>I', b, ax+80*i+0x34, min(P)+20*i); b[g0+min(P)+20*i:g0+min(P)+20*i+20] = x
    return ho.en_orden(bytes(b))


def acostar(raw):
    """El cabo ya montado se guarda en reposo hacia delante, como las colas del gi de Goku (270): la cadena del juego mide desde ahí
    sus topes (el primer tramo solo baja 40 grados) y así libra el muslo adelantado. Los vértices van con su hueso."""
    h = Cuerpo(raw); i = h.ih[COLA[0]]; b = bytearray(h.raw); struct.pack_into('>4f', b, ho.leer(b)['axes']+80*i, *_cuaternion(h.B[h.padre[i]][:3, :3].T)); return bytes(b)


def con_cinturon(ficha, afs):
    """¿El torso elegido lleva el cabo suelto de una faja?"""
    return bool(ficha and ficha.get('vest') and afs is not None and any(p['zona'] == 'torso' and p['cuerpo'].cola for p in prendas(ficha, afs)))


def _cuaternion(R):
    K = np.array([[R[0, 0]-R[1, 1]-R[2, 2], 0, 0, 0], [R[0, 1]+R[1, 0], R[1, 1]-R[0, 0]-R[2, 2], 0, 0], [R[0, 2]+R[2, 0], R[1, 2]+R[2, 1], R[2, 2]-R[0, 0]-R[1, 1], 0], [R[2, 1]-R[1, 2], R[0, 2]-R[2, 0], R[1, 0]-R[0, 1], np.trace(R)]])/3
    w, V = np.linalg.eigh(K); return V[:, w.argmax()]


def aplicar(raw, prendas, canon=None):
    """prendas = [dict(cuerpo=Cuerpo dueño, zona, dibujos=None|[..], pal=None|[(rgb fábrica, rgb nuevo)])] -> (AMB vestido, medidas). ValueError si no cabe.
    `canon` = otra prenda propia: de ella sale el trozo de cuello que les falta a los cuerpos que nacen con bufanda o cuello alto."""
    prendas = list(prendas)
    if any(p['zona'] == 'torso' and p['cuerpo'].cola for p in prendas): raw = con_cola(raw)
    h = Cuerpo(raw); Z = h.zonas(); m, t = h.m, h.t; tapa = {p['zona'] for p in prendas}; R = {}
    fijo = np.zeros(len(h.T), bool); sobra = fijo.copy(); manga = 0.
    def trae(p):
        nonlocal fijo, sobra, manga
        c = p['cuerpo']; quita = suma = None
        if p['zona'] == 'torso': quita, suma, fijo, sobra, manga = reparto_brazos(h, c)
        R[p['zona']] = [{**x, 'c': c, 'pal': p.get('pal')} for x in partes(c, p['zona'], p.get('dibujos'), quita, suma)]
    def puntos(z): return np.concatenate([x['V']['q'] for x in R[z]]) if R.get(z) else h.q[np.unique(h.T[Z == z])]
    def calzado():      # sin la piel del tobillo: el pantalón baja hasta el zapato; con el pie descalzo, hasta el pie
        if R.get('pies'): v = [x['V']['q'][np.unique(x['T'])] for x in R['pies'] if not x['piel']]
        else: k = (Z == 'pies') & ~np.isin(h.DR, [d for d in np.unique(h.DR) if h.es_piel(d, 60)]); v = [h.q[np.unique(h.T[k])]] if k.any() else []
        return np.concatenate(v) if v else puntos('pies')
    for p in prendas: trae(p)
    # cintura: un cuerpo cuyo pantalón no llega a la prenda (camisa larga, abrigo) toma también el pantalón de esa prenda
    if 'torso' in tapa and 'piernas' not in tapa:
        a, b = puntos('torso'), puntos('piernas'); a = a[(a[:, 1] < 3) & (np.abs(a[:, 0]) < 1.9)]
        if len(a) and (not len(b) or contorno(a, True)-contorno(b, False) > .25): trae(dict(next(p for p in prendas if p['zona'] == 'torso'), zona='piernas', dibujos=None)); tapa.add('piernas')
    # pantalón y botas de una sola pieza (namek): se cambian juntos, o se quedaría sin pies
    if not (Z == 'pies').any():
        for z, y in ('piernas', 'pies'), ('pies', 'piernas'):
            if z in tapa and y not in tapa: trae(dict(next(p for p in prendas if p['zona'] in (z, 'torso')), zona=y, dibujos=None, pal=None)); tapa.add(y)
    # tobillo: el bajo del pantalón siempre entra en la bota
    de = [x[0]['c'].propio if x else '' for x in (R.get('piernas'), R.get('pies'))]
    if tapa & {'piernas', 'pies'} and not (de[0] and de[0] == de[1]):      # del mismo conjunto propio: ya encajan de fábrica
        a, b = puntos('piernas'), calzado(); f = []; mete = []; frunce = []
        for lado in (1, -1):
            x, y = a[(a[:, 0]*lado > 0) & (a[:, 1] < -4.9)], b[b[:, 0]*lado > 0]
            if not len(x) or not len(y): continue
            x = x[x[:, 1] < x[:, 1].min()+.4]; y = y[y[:, 1] > y[:, 1].max()-.4]; ra, rb = (np.hypot(*(v[:, [0, 2]]-v[:, [0, 2]].mean(0)).T).mean() for v in (x, y)); f.append(np.median(x[:, 1])-np.percentile(y[:, 1], 20))
            if rb > .85*ra: mete.append((lado, np.percentile(y[:, 1], 90), y.mean(0), rb))
            if f[-1] > .6: frunce.append((lado, np.percentile(y[:, 1], 90), y.mean(0), rb))
        if f and (max(f) > .05 or mete):
            if 'piernas' not in tapa: R['piernas'] = propias(h, Z == 'piernas'); tapa.add('piernas')
            if max(f) > .05: alargar(R['piernas'], max(f)+.15)
            if mete:      # el pantalón se parte a la altura de la caña: así el cruce cae justo en su borde y no asoman picos
                for x in R['piernas']: partir(x, max(m[1] for m in mete)); x['V'], x['T'], _ = cortar(x['V'], x['T'], min(m[1] for m in mete)-.2, True)
            for x in R['piernas']:      # caña más ancha que el pantalón: el bajo va por dentro
                su = np.array([{'L': 1, 'R': -1}.get(n[0], 0)*('LEG' in n or 'FOOT' in n) for n in x['c'].suf])[x['V']['B']]; de = np.where(su != 0, su, np.sign(x['V']['q'][:, 0]))      # cada pernera por su hueso: en los pantalones anchos una cruza al lado de la otra
                for lado, y, c, r in frunce:      # zapato bajo: el pantalón largo se recoge en el tobillo, como el de Piccolo; suelto queda acampanado
                    q = x['V']['q']; k = de == lado; v = q[:, [0, 2]]-c[[0, 2]]; R_ = np.maximum(np.hypot(*v.T), 1e-6); e = 1+(np.minimum(1, 1.1*r/R_)-1)*suave(1-(q[:, 1]-y-.05)/1.2); q[np.ix_(k, [0, 2])] = (c[[0, 2]]+v*e[:, None])[k]
                for lado, y, c, r in mete:
                    q = x['V']['q']; k = (de == lado) & (q[:, 1] < y+.02); v = q[k][:, [0, 2]]-c[[0, 2]]; e = np.minimum(1, .6*r/np.maximum(np.hypot(*v.T), 1e-6)); q[np.ix_(k, [0, 2])] = c[[0, 2]]+v*e[:, None]
            for x in R['piernas']:
                if 'propia' in x: x['V']['P'] = h.ajuste(x['V']['q'])
    if 'piernas' in tapa and 'pies' not in tapa:      # piel propia del tobillo por encima del zapato: siempre tapada, y si no asoma por la tela
        y = calzado(); y = np.percentile(y[y[:, 1] > y[:, 1].max()-.4][:, 1], 90); k = (Z == 'pies') & np.isin(h.DR, [d for d in np.unique(h.DR) if h.es_piel(d, 60)]) & (h.q[h.T][:, :, 1].max(1) > y+.02); sobra = sobra | k; fijo = fijo & ~k
    fuera = (np.isin(Z, list(tapa)) | sobra) & ~np.isin(h.DR, [i for i, d in enumerate(t.draws) if 'HAND' in h.suf[d['group_bone']]]); L = [x for z in R for x in R[z]]
    if 'manos' in tapa:      # muñequera de tela sobre una mano de piel entera (Majin): la nueva ocupa su sitio
        g = lambda d: h.suf[t.draws[d]['group_bone']]; D = [int(d) for d in np.unique(h.DR) if 'HAND' in g(d)]; mano = {g(d) for d in D if h.es_piel(d)}
        fuera |= np.isin(h.DR, [d for d in D if not h.es_piel(d) and g(d) in mano])
    ct = R['torso'][0]['c'] if R.get('torso') else None; mio = bool(ct and ct.propio); ponte = 9.
    if mio and fijo.any() and R.get('manos') and R['manos'][0]['c'] is ct and aro_propio(h.q[np.unique(h.T[base_cuello(h)])]) is not None: ponte = np.abs(ct.q[ct.T[brazos(ct)]][:, :, 0]).max()-.02      # cuerpo propio con el conjunto entero: bajo la muñequera no hace falta brazo
    for x in propias(h, fijo):      # el brazo propio entra en la manga: lo que queda debajo se quita o se estrecha para que no asome
        q = x['V']['q']; X = np.abs(q[:, 0]); x['T'] = x['T'][(X[x['T']].max(1) > manga-(.5 if mio else .7)) & (X[x['T']].min(1) < ponte)]; e = 1-.3*suave((manga+.15-X)/.45); q[:, 1] = 3.93+(q[:, 1]-3.93)*e; q[:, 2] *= e; k = e < 1; x['V']['P'][k] = h.ajuste(q[k]); L.append(x)
    if 'piernas' in tapa and 'torso' not in tapa and R['piernas'] and 'propia' not in R['piernas'][0]:      # sin la faja encima, el talle del pantalón se ciñe a quien lo lleva
        a = puntos('piernas'); y = a[:, 1].max(); a = a[a[:, 1] > y-.4]; b = h.q[np.unique(h.T[np.isin(Z, ('torso', 'cabeza'))])]; b = b[(b[:, 1] > y-.5) & (b[:, 1] < y+.3) & (np.abs(b[:, 0]) < 2.4)]
        if len(b):
            ca, cb = [(v[:, 2].min()+v[:, 2].max())/2 for v in (a, b)]; f = [float(np.clip((np.abs(v[:, i]-o).max()+.1)/np.abs(w[:, i]-u).max(), .6, 1)) for i, v, o, w, u in ((0, b, 0, a, 0), (2, b, cb, a, ca))]
            for x in R['piernas']: q = x['V']['q']; e = suave((q[:, 1]-y+1.7)/1.5); q[:, 0] *= 1+(f[0]-1)*e; q[:, 2] = q[:, 2]+((q[:, 2]-ca)*(f[1]-1)+(cb-ca))*e
    for x in L:
        if 'propia' not in x: al_cuerpo(h, x['c'], [x])
    if 'manos' in tapa: _holgar(h, [x for x in R['manos'] if not x['piel']], h.T[(~fuera | fijo) & (Z != 'cabeza')])
    # cinturón de antes que queda por dentro del pantalón nuevo: se va entero, o asomaría la hebilla
    if 'piernas' in tapa and 'torso' not in tapa and R['piernas'] and 'propia' not in R['piernas'][0]:
        a = puntos('piernas'); a = a[a[:, 1] > a[:, 1].max()-.9]; y = a[:, 1].max(); k = (Z == 'torso') & (h.q[h.T][:, :, 1].max(1) < y-.05) & (np.abs(h.q[h.T][:, :, 0]).max(1) < 2.4)
        if k.any():
            b = h.q[np.unique(h.T[k])]; b = b[b[:, 1] > y-.9]
            if len(b) and np.median(np.hypot(b[:, 0], b[:, 2]-a[:, 2].mean())) < np.median(np.hypot(a[:, 0], a[:, 2]-a[:, 2].mean())): fuera |= k
    # cuello: si la prenda trae escote, la piel propia se corta donde el cuello ya es un tubo cerrado y se cosen los dos bordes
    if 'torso' in tapa:
        cu = base_cuello(h); escote = any(len(x['borde']) for x in L); CO = (4.95, 5.05, 5.15, 5.25, 5.35); ok = [tubo(h, cu, y) for y in CO]; alto = next((y for i, y in enumerate(CO) if all(ok[i:])), None) or next((y for i, y in enumerate(CO[:-1]) if ok[i] and ok[i+1]), None); X = h.q[h.T]; nuca = cu & (X[:, :, 2].mean(1) < -.1) & (X[:, :, 1].min(1) < 5.05) & (X[:, :, 1].max(1) > 5.05); bajo = not alto and tubo(h, cu, 4.75) and nuca.any(); alto = 4.75 if bajo else alto; meta, aros = [], []      # bajo: cuello corto con la barbilla a la altura del corte (Majin 35); si la nuca no sube, el cuello lo tapaba su traje (Namek) y se pone el canónico
        pl = [x for x in L if x['piel'] and x['c'].propio and x['c'] is R['torso'][0]['c']] if R.get('torso') else []; yo, el = (aro_propio(q) for q in (h.q[np.unique(h.T[cu])], np.concatenate([x['V']['q'][np.unique(x['T'])] for x in pl] or [np.zeros((0, 3))])))
        if yo is not None and el is not None and np.abs(yo-el).max() < .011:      # mismo aro de cuello (cabezas propias): cada parte llega hasta él, sin cortar ni coser
            fuera |= cu & (X[:, :, 1].max(1) < ARO+.02); j = np.unique(h.T[cu]); j = j[np.abs(h.q[j, 1]-ARO) < .01]
            for x in pl:
                V = x['V']; q = V['q']; x['T'] = x['T'][(q[x['T']][:, :, 1].max(1) < ARO+.02) | (np.abs(q[x['T']][:, :, 0]).max(1) > 1.9)]; x['borde'] = x['borde'][:0]; b = np.unique(x['T']); b = b[np.abs(q[b, 1]-ARO) < .01]
                if len(b): n = j[np.linalg.norm(h.q[j][None]-q[b][:, None], axis=2).argmin(1)]; V['P'][b], V['N'][b] = h.P[n], h.N[n]
            L = [x for x in L if len(x['T'])]
        elif escote and (alto or canon):
            fuera |= cu; resto = [x['V'] for x in L if x['piel'] and not len(x['borde']) and 'propia' not in x]
            anillo = _anillo(canon, CUELLO) if canon and alto and not bajo else None; quietos = {tuple(p) for p in np.round(h.P[np.unique(h.T[~cu & ~fuera])], 3)} if alto else ()
            for x in propias(h, cu):
                if anillo is not None: _afinar(h, x['V'], anillo, alturas(h, alto)[x['us']], quietos)
                x['V'], x['T'], b = cortar(x['V'], x['T'], alto or CUELLO, True, alturas(h, alto or CUELLO)[x['us']])
                x['T'] = x['T'][np.abs(x['V']['q'][x['T']][:, :, 0]).min(1) < 1.]      # placas de los hombros de Cooler: no son cuello
                b = np.asarray(b, int); b = b[np.isin(b, x['T'])]; (meta.append(x['V']['P'][b]), aros.append((x['V'], b))) if alto and len(b) else None      # solo el borde de lo que queda
                if len(x['T']): L.append(x)
            if not alto:
                b = X[(Z == 'cabeza') & ~cu & (X[:, :, 2].max(1) < -.05) & (np.abs(X[:, :, 0]).max(1) < 1.6)]; sube = np.clip(b[:, :, 1].min()-5.1, .3, .6) if len(b) else .3      # hasta tapar el hueco bajo el cráneo
                for d in np.unique(canon.DR[base_cuello(canon)]):
                    x = propias(canon, base_cuello(canon) & (canon.DR == d))[0]; x['V'], x['T'], b = cortar(x['V'], x['T'], CUELLO, True, alturas(canon, CUELLO)[x['us']]); del x['propia']; x['pal'] = None; q = x['V']['q']; q[:, [0, 2]] *= .97; a = suave((q[:, 1]-5.12)/.08)*(q[:, 2] < .2); q[:, 1] += sube*a; q[:, [0, 2]] *= (1-.1*a)[:, None]      # la nuca sube por dentro del cráneo
                    al_cuerpo(h, canon, [x]); meta.append(x['V']['P'][b]); aros.append((x['V'], b)); L.append(x)
            for x in L:
                if len(x['borde']): M = np.concatenate(meta); igualar(x, M); coser(x['V'], x['borde'], M, resto); resto = (); aros.append((x['V'], x['borde']))
            soldar(aros)
        else: fuera |= cu & (h.q[h.T][:, :, 1].max(1) < 4.3)
    if 'torso' in tapa: _despejar(h, L)
    # materiales: los nativos del dueño de la prenda; la piel, con el material de quien se viste
    av = m.avb; mats = [bytes(av.data[t.mat_base+k*MAT:][:MAT]) for k in range(len(t.materials))]; LA = laminas(raw); mia = next(int(d) for d in np.unique(h.DR) if h.es_piel(d)); ya, suyas = {}, {}
    def lamina(x):
        if x not in LA: LA.append(x)
        return LA.index(x)
    nuevos = []; cuerpo = next(d['group_bone'] for d in t.draws if d['prim'] == 5)
    for x in L:
        c = x['c']; mi = c.t.draws[x['d']]['material']
        if 'propia' not in x:
            k = id(c), mi, x['piel'], id(x['pal'])
            if k not in ya:
                S = suyas.setdefault(id(c), laminas(c.raw)); q = c.mat(x['d']); de, pag = S[q['tex']]; r = q['shader']
                if x['piel']:
                    r = h.piel[0]; a, b = np.maximum(c.piel[1], 1), h.piel[1]; mt = bytearray(mats[t.draws[mia]['material']])
                    if np.abs(a-b).max() > 12: pag = tenir(pag, lambda z, r=b/a: z*r)
                else:
                    mt = bytearray(c.m.avb.data[c.t.mat_base+mi*MAT:][:MAT]); r = r if r == NADA else lamina(S[r])
                    if x['pal']: pag = tenir(pag, recolor(x['pal']))
                struct.pack_into('>II', mt, 0x30, lamina((de, pag)), r); mats.append(bytes(mt)); ya[k] = len(mats)-1
            mi = ya[k]
        nuevos.append((cuerpo, 5, mi, x['V'], x['T']))
    r, nv, nd = _emitir(h, ~fuera, nuevos, mats)
    # las láminas que ya nadie mira quedan en 8x8
    usa = set(); u = AwgVertexBuffer._parse(r)
    for v in range(u.n_awg): x = DrawTable(AwgVertexBuffer._parse(r, awg=v)); usa |= {x.materials[d['material']][k] for d in x.draws for k in ('tex', 'shader')}
    for i, (d, b) in enumerate(LA):
        if i not in usa: c = bytearray(b[:128]); struct.pack_into('<III', c, 12, 8, 8, 64); LA[i] = d, bytes(c)+bytes(64)
    r = _poner_laminas(r, LA)
    if COLA[0] in h.ih and any(p['zona'] == 'torso' and p['cuerpo'].cola for p in prendas): r = acostar(r)
    if len(r) > PESO: raise ValueError(f'demasiado peso: {len(r)} bytes de {PESO}')
    return r, dict(triangulos=int((~fuera).sum()+sum(len(x['T']) for x in L)), ventanas=nv, dibujos=nd, materiales=len(mats), laminas=len(LA), bytes=len(r))


# ------------------------------------------------------------------ enganche con la ficha del creador
PIDE = re.compile(r'(torso|piernas|manos|pies|cabeza|extras):([a-z0-9_]{1,32})(?::([0-9,/*~\-]+))?')
B3 = dict(torso='b3_torso', piernas='b3_piernas', manos='b3_guantes', pies='b3_botas', extras='b3_accesorios')


def leer(t):
    """Texto de la ficha -> {zona: (id, {forma: [(h, s, v), ...]})}. Lo mal escrito se queda en Base."""
    R = {}
    for x in str(t or '').split('+'):
        m = PIDE.fullmatch(x)
        if not m: continue
        F = {}
        try:
            for f in filter(None, (m[3] or '').split('~')):
                n, _, c = f.rpartition('*'); F[int(n or 0)] = [tuple(int(v) for v in q.split(',')) for q in c.split('/')]
            if any(len(q) != 3 for c in F.values() for q in c): continue
        except ValueError: continue
        R[m[1]] = m[2], F
    return R


@lru_cache(1)
def recetas():
    """{(id, zona): receta}. Interno: la pantalla solo lee res/heroe/vestuario.toml."""
    with open(Path(__file__).with_name('vestuario_recetas.toml'), 'rb') as f: return {(r['id'], r['zona']): r for r in tomllib.load(f).get('receta', [])}


_abiertos = OrderedDict()


def propia(raw, nombre):
    """Cuerpo con la ropa propia `nombre`, montada sobre el esqueleto `raw` (264) del juego del usuario."""
    with np.load(Path(__file__).with_name('vestuario')/f'{nombre}.npz') as z: cola = COLA[0] in z['huesos']
    if cola: raw = con_cola(raw)
    h = Cuerpo(raw); S = laminas(raw); mt = bytes(h.m.avb.data[h.t.mat_base+MAT*next(h.t.draws[int(d)]['material'] for d in np.unique(h.DR) if h.es_piel(d)):][:MAT])
    with np.load(Path(__file__).with_name('vestuario')/f'{nombre}.npz') as z:
        V = dict(P=z['P'].astype(float), N=z['N'].astype(float), U=z['U'].astype(float), W=z['W'].astype(float), B=np.array([h.ih[n] for n in z['huesos']])[z['B']]); mats = []
        for t, r in z['mats']: m = bytearray(mt); struct.pack_into('>II', m, 0x30, int(t), int(r)); mats.append(bytes(m))
        g = next(d['group_bone'] for d in h.t.draws if d['prim'] == 5); L = [(S[1 if r else 4][0], z[f'I_{i}'].tobytes()) for i, r in enumerate(z['rampa'])]
        r, _, _ = _emitir(h, np.zeros(len(h.T), bool), [(g, 5, k, V, z['T'][z['D'] == k]) for k in range(len(mats))], mats)
    c = Cuerpo(_poner_laminas(r, L)); c.cola = cola; c.propio = nombre; return c


def abierto(afs, nombre):
    """Las prendas ya medidas se quedan en memoria: es casi todo el tiempo de vestir."""
    k = str(getattr(afs, 'path', '')), nombre; c = _abiertos.pop(k, None)
    if c is None: c = propia(afs.entry(CANON), nombre); c.zonas()
    _abiertos[k] = c
    while len(_abiertos) > 16: _abiertos.popitem(last=False)
    return c


def prendas(ficha, afs, forma=0):
    L = []
    if int(ficha.get('cuerpo', 0)) >= 100: return L
    for z, (i, F) in leer(ficha.get('vest')).items():
        r = recetas().get((i, z))
        if not r or int(ficha.get('cuerpo', 0)) not in r['cuerpos']: continue
        q = F.get(forma, F.get(0, [])); C = [tuple(int(c[k:k+2], 16) for k in (1, 3, 5)) for c in r['rgb']]
        L.append(dict(cuerpo=abierto(afs, r['fuente']), zona=z, dibujos=r.get('dibujos'), pal=[(c, tuple(girar(c, h))) for c, h in zip(C, q+[(0, 0, 0)]*len(C))] if any(any(h) for h in q) else None))
    return L


LIBRES = {'humano': 'ninguno', 'saiyan': 'ninguno', 'namek': 'libres', 'androide': 'libres'}      # manos sin guantes de cada base propia


def _sin(vh, ficha, zonas):
    """La misma ficha sin la ropa de antes en las zonas vestidas: una prenda sustituye, nunca se suma."""
    f = {k: v for k, v in ficha.items() if k != 'vest' and k not in [B3.get(z) for z in zonas]}
    if 'torso' in zonas:
        f.pop('ropa', None); f.pop('orig3', None)
    m = str(f.get('mod20', '')).split(':')
    if 'manos' in zonas and 'taller20' not in f and len(m) == 9 and (m[1] in LIBRES or f.get('cuerpo') == 35): m[4] = LIBRES.get(m[1], 'sin'); f['mod20'] = ':'.join(m)
    for n in range(1, 5):
        z = {'torso': 'torso', 'accesorios': 'extras'}.get(vh._zona_de_capa(str(f.get('capa%d' % n, '')).split(':')[-1]))
        if z in zonas: f.pop('capa%d' % n); f.pop('capa%d_quitar' % n, None)
    return f


def _vestir(data, r, P, afs):
    try: data, r['vestuario'] = aplicar(data, P, P[0]['cuerpo'])
    except ValueError as e: r['vestuario'] = {'error': str(e)}      # no cabe o no encaja: se queda la Base y el dato guardado no se toca
    return data


_bases = OrderedDict()


def _base(vh, amb, ficha, juego, afs, mapa):
    """El cuerpo sin vestir no cambia al probar prendas o colores: se monta una vez."""
    k = sha256(amb).digest(), repr(sorted(ficha.items())), str(juego), str(getattr(afs, 'path', '')); b = _bases.pop(k, None)
    if b is None: m = {}; b = vh.combate_bin(amb, ficha, juego, afs, mapa_vista=m) + (m,)
    _bases[k] = b
    while len(_bases) > 4: _bases.popitem(last=False)
    if mapa is not None: mapa.update(deepcopy(b[2]))
    return b[0], deepcopy(b[1])


def en_ficha(vh, amb, ficha, juego, afs, mapa=None):
    import rostros26
    estilo = rostros26.estilo(ficha.get('mod20'))
    P = prendas(ficha, afs)
    limpia = _sin(vh, ficha, [p['zona'] for p in P])
    if estilo is not None:
        # El montador coteja las piezas cada vez, también si se probó ya esta prenda.
        data, r = vh.combate_bin(amb, limpia, juego, afs, mapa_vista=mapa)
    else:
        data, r = _base(vh, amb, limpia, juego, afs, mapa)
    if P:
        if estilo is not None:
            data, r['vestuario'] = aplicar(data, P, P[0]['cuerpo'])
        else:
            data = _vestir(data, r, P, afs)
        if mapa: mapa.clear()      # los dibujos ya no son los del montaje anterior
        if 'modelo_b3_sha256' in r:
            r['modelo_b3_sha256'] = sha256(data).hexdigest()
    return data, r


def formas(vh, afs, fid, ficha, juego, r):
    zonas = [p['zona'] for p in prendas(ficha, afs)]
    limpia = _sin(vh, ficha, zonas)
    modelos = vh.formas_ssj(afs, fid, limpia, juego, r)
    if not zonas or not modelos:
        return modelos
    # El estilo 0 habilita el Kaioken antes del primer SSJ. Si no tiene malla específica
    # comparte cuerpo con la base, pero el jugador puede asignarle una paleta distinta.
    # Se conserva cualquier modelo ya preparado por el Taller.
    if (str(ficha.get('mod20', '')).startswith('1:saiyan:') and int(ficha.get('donante', 0)) == 0
            and modelos[0][1] == 2 and not any(i == 1 for _, i in modelos)):
        base, detalle = _base(vh, afs.entry(fid), limpia, juego, afs, None)
        modelos = [(base, 1), *modelos]
        r.setdefault('montaje_formas', {})[1] = detalle
    salida = []
    for data, forma in modelos:
        detalle = r.setdefault('montaje_formas', {}).setdefault(forma, {})
        data = _vestir(data, detalle, prendas(ficha, afs, forma), afs)
        if 'modelo_b3_sha256' in detalle:
            detalle['modelo_b3_sha256'] = sha256(data).hexdigest()
        salida.append((data, forma))
    return salida
