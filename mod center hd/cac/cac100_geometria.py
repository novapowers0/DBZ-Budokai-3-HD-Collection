"""Validación CAC100 sobre el AMB efectivo. No necesita render, SciPy ni Blender."""
from collections import Counter
from functools import cached_property
import struct

import numpy as np
from awg_vertex_buffer import AwgVertexBuffer, be32 as u
from b3_gateway import DrawTable, MAT, DRAW
from limites import comprobar


def exigir(cond, mensaje):
    if not cond:
        raise ValueError(mensaje)


class Modelo:
    """La unidad de compatibilidad es el modelo, no sólo el nombre de la raza."""
    def __init__(self, amb):
        exigir(amb[:4] == b'#AMB' and len(amb) <= 64 << 20, 'AMB ausente o excesivo')
        self.amb = bytes(amb)
        v = self.v = AwgVertexBuffer._parse(self.amb)
        pal = self.pal = comprobar(v)
        self.z = z = u(amb, 48)
        self.nt = u(amb, z+16)
        exigir(0 < self.nt <= 256, 'AZT fuera de rango')
        exigir(0 < v.n <= 65535 and 0 < v.bone_count() <= 128, 'ventanas o huesos fuera de rango')
        exigir(0 < u(amb, v.awg0+36) <= 65536, 'número de materiales inválido')
        self.t = t = DrawTable(v)
        exigir(t.mat_base + MAT*t.n_mat <= v.vb0, 'tabla de materiales truncada')
        self.labels = t.labels
        world, self.padre = v.bind_worlds()
        self.world = np.asarray(world, dtype=float)
        exigir(np.isfinite(self.world).all(), 'matriz de reposo no finita')
        self.ib = np.frombuffer(amb, '>u2', v.n_ib, v.ib_abs)
        a = np.frombuffer(amb, '>f4', 11*v.n, v.vb0).reshape(-1, 11)
        self.slot = (a.view('>u4')[:, 4] & 255).astype(int)
        self.pos = a[:, :3].astype(float)
        self.tris = {}
        self.ejes = np.full(v.n, -1, dtype=int)
        for i, d in enumerate(t.draws):
            if not d['B'][1]:
                continue
            start, n = d['A']
            b, count = d['B']
            piel = d['prim'] == 5
            fin = b + (count+2 if piel else 3*count)
            exigir(d['prim'] in (4, 5) and d['abs']+DRAW <= v.vb0, f'dibujo {i} inválido')
            exigir(n and start+n <= v.n and fin*2 <= u(amb, v.awg0+52), f'rango VB/IB {i}')
            seq = self.ib[b:fin]
            exigir(seq.min() >= start and seq.max() < start+n, f'índice fuera del dibujo {i}')
            exigir(d['material'] < t.n_mat, f'material fuera de rango {i}')
            mat = t.materials[d['material']]
            exigir(all(mat[k] == 0xffffffff or mat[k] < self.nt for k in ('tex','shader')),
                   f'textura o rampa fuera de rango {i}')
            ids = np.unique(seq)
            exigir(np.isfinite(a[ids][:, [0,1,2,3,5,6,7,9,10]]).all(), f'vértice no finito {i}')
            if piel:
                slots = self.slot[ids]
                exigir(slots.min() > 0 and slots.max() < len(pal), f'hueso fuera de TABLE {i}')
                self.ejes[ids] = np.asarray(pal, dtype=np.int64)[slots]
                tr = np.lib.stride_tricks.sliding_window_view(seq, 3).copy()
                tr[1::2, :2] = tr[1::2, 1::-1]
            else:
                # Como model_render: una lista de BODY también puede usar TABLE (pelo).
                slots = self.slot[ids]
                exigir(slots.max() < len(pal), f'hueso fuera de TABLE en lista {i}')
                self.ejes[ids] = np.where(slots, np.asarray(pal,dtype=np.int64)[slots], d['group_bone'])
                tr = seq.reshape(-1, 3)
            self.tris[i] = tr[(tr[:,0] != tr[:,1]) & (tr[:,0] != tr[:,2]) & (tr[:,1] != tr[:,2])]
        exigir(any(len(x) for x in self.tris.values()), 'modelo sin triángulos')

    def textura(self, i):
        exigir(0 <= i < self.nt, 'índice de textura fuera del AZT')
        z, b = self.z, self.amb
        reg = z+u(b, z+u(b, z+20)+4*i)
        w, h, rel = struct.unpack_from('>HHI', b, reg+16)
        d = z+rel
        exigir(w and h and d+128+w*h <= z+u(b, 52) and b[d:d+4] == b'DDS ', 'DDS truncado')
        return b[d:d+128+w*h]

    @cached_property
    def xyz(self):
        m = self.world[self.ejes]
        return np.einsum('ijk,ik->ij', m[:, :3, :3], self.pos) + m[:, :3, 3]

    def caras(self, indices):
        valores = [self.tris[i] for i in indices if i in self.tris]
        return self.xyz[np.concatenate(valores)] if valores else np.empty((0,3,3))


def claves(t):
    # Soldadura sólo para la comparación. UV y normales de la costura no se tocan.
    return [tuple(sorted(map(tuple, tri))) for tri in np.rint(t*100000).astype(np.int64).tolist()]


def bordes(faces):
    pares = Counter(e for a,b,c in faces if a != b and b != c for e in ((a,b),(a,c),(b,c)))
    return {e for e,n in pares.items() if n == 1}


def _dot(a, b):
    return np.einsum('ij,ij->i', a,b)


def _atraviesa(a, b):
    # Segmento abierto frente al interior de un triángulo (Möller-Trumbore).
    # No contar el mero contacto en una costura ni un borde de dos caras adyacentes.
    e, f = b[:,1]-b[:,0], b[:,2]-b[:,0]
    hit = np.zeros(len(a), dtype=bool)
    for k in range(3):
        r = a[:,k]-b[:,0]
        d = a[:,(k+1)%3]-a[:,k]
        h, q = np.cross(d,f), np.cross(r,e)
        det = _dot(e,h)
        ok = np.abs(det) > 1e-12
        inv = np.divide(1., det, out=np.zeros_like(det), where=ok)
        x,y,t = _dot(r,h)*inv, _dot(d,q)*inv, _dot(f,q)*inv
        hit |= ok & (x > 1e-5) & (y > 1e-5) & (x+y < 1-1e-5) & (t > 1e-5) & (t < 1-1e-5)
    return hit


def cortes(a, b):
    """Pares geométricos, no nº agregado: otro cruce no compensa uno eliminado."""
    if not len(a) or not len(b):
        return set()
    if len(a) > len(b):
        a,b = b,a
    lo, hi = b.min(1), b.max(1)
    out = set()
    # Recorrer las cajas por bloques; nunca crear una matriz de N x M triángulos.
    for base in range(0, len(a), 64):
        block = a[base:base+64]
        l,h = block.min(1),block.max(1)
        test = (l[:,None,1] <= hi[:,1]) & (h[:,None,1] >= lo[:,1])
        i,j = np.nonzero(test)
        ok = ((l[i] <= hi[j]) & (h[i] >= lo[j])).all(1)
        i,j = i[ok],j[ok]
        for p in range(0,len(i),8192):
            x,y = block[i[p:p+8192]], b[j[p:p+8192]]
            hit = _atraviesa(x,y) | _atraviesa(y,x)
            out.update(tuple(sorted(pair)) for pair in zip(claves(x[hit]),claves(y[hit])))
    return out


def revisar(base, final, unidades):
    """Compara AWG0 con su nativo. unidades = [(id, dibujos nuevos, retirados)]."""
    original = claves(base.caras(base.tris))
    antes = bordes(original)
    if final is base or final.amb == base.amb:
        return dict(bordes_nativos=len(antes), huecos=0, superpuestas=0, cortes=0)
    nuevas = claves(final.caras(final.tris))
    despues = bordes(nuevas)
    repetidas = lambda caras: Counter({k:n-1 for k,n in Counter(caras).items() if n>1})
    dobles = repetidas(nuevas)-repetidas(original)
    cruces = set()
    for _, indices, quitar in unidades:
        if set(indices) == final.tris.keys():
            # Un AMB completo también tiene posibles choques ENTRE sus dibujos.
            # Las superficies propias de B3 en los mismos puntos se descuentan.
            def internos(m):
                pares = set()
                resto = set(m.tris)
                for i in m.tris:
                    resto.remove(i)
                    pares.update(cortes(m.caras([i]),m.caras(resto)))
                return pares
            cruces.update(internos(final)-internos(base))
            continue
        chocan = cortes(final.caras(indices), final.caras(final.tris.keys()-set(indices)))
        if chocan:
            chocan -= cortes(base.caras(quitar), base.caras(base.tris.keys()-set(quitar)))
            cruces.update(chocan)
    return dict(bordes_nativos=len(antes), huecos=len(despues-antes),
                superpuestas=sum(dobles.values()), cortes=len(cruces))
