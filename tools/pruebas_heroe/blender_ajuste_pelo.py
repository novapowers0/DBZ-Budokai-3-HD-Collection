"""Blender headless: mide intersecciones pelo/cara evaluando pequeños ajustes de altura.

Invocado por cac_pelo_sonda. Solo recibe malla temporal y devuelve medidas por stdout.
"""
import json
import sys

import bmesh
from mathutils.bvhtree import BVHTree
from mathutils import Vector


def mesh(puntos, caras):
    bm = bmesh.new()
    verts = [bm.verts.new(p) for p in puntos]
    for i, j, k in caras:
        try:
            bm.faces.new((verts[i], verts[j], verts[k]))
        except ValueError:
            continue  # los modelos nativos traen caras binarias repetidas
    bmesh.ops.remove_doubles(bm, verts=list(bm.verts), dist=1e-5)
    return bm


def main():
    with open(sys.argv[sys.argv.index('--') + 1], encoding='utf-8') as f:
        doc = json.load(f)
    if 'reparar' in doc:
        reparar(doc)
        return
    cara = mesh(*doc['cara'])
    pelo = mesh(*doc['pelo'])
    arbol = BVHTree.FromBMesh(cara)
    intersec = []
    for desplazamiento in (0, 0.06, 0.12, 0.18, 0.24, 0.30):
        if desplazamiento:
            for vert in pelo.verts:
                vert.co.y += 0.06
        tocadas = {j for _, j in arbol.overlap(BVHTree.FromBMesh(pelo))}
        intersec.append({'dy': desplazamiento, 'caras_pelo_que_tocan': len(tocadas)})
    print('CAJ_AJUSTE:' + json.dumps(dict(fronteras=sum(e.is_boundary for e in pelo.edges),
                                         aristas=len(pelo.edges), medidas=intersec)))
    cara.free()
    pelo.free()


def reparar(doc):
    cara = mesh(*doc['cara'])
    arbol = BVHTree.FromBMesh(cara)
    res, mediciones = [], []
    for g in doc['reparar']:
        bm = bmesh.new()
        capa_uv = bm.loops.layers.uv.new()
        vv = [bm.verts.new(p) for p in g['P']]
        for t in g['tris']:
            f = bm.faces.new([vv[i] for i in t])
            for l, i in zip(f.loops, t):
                l[capa_uv].uv = g['UV'][i]
        bmesh.ops.remove_doubles(bm, verts=list(bm.verts), dist=1e-5)
        antes = [len(bm.faces), sum(e.is_boundary for e in bm.edges),
                 len({j for _, j in arbol.overlap(BVHTree.FromBMesh(bm))})]
        uv_por_vert = {v: next((l[capa_uv].uv.copy() for l in v.link_loops), (0, 0)) for v in bm.verts}
        pendientes = {e for e in bm.edges if e.is_boundary}
        huecos = 0
        while pendientes:
            e = pendientes.pop()
            anillo, q = {e}, [e]
            while q:
                for v in q.pop().verts:
                    for vecino in v.link_edges:
                        if vecino in pendientes:
                            pendientes.remove(vecino)
                            anillo.add(vecino)
                            q.append(vecino)
            # Conservar la apertura de la línea del pelo; cerrar sólo microagujeros.
            if not 3 <= len(anillo) <= 7 or sum(e.calc_length() for e in anillo) > 0.9:
                continue
            for f in bmesh.ops.holes_fill(bm, edges=list(anillo), sides=7)['faces']:
                huecos += 1
                for l in f.loops:
                    l[capa_uv].uv = uv_por_vert[l.vert]
        podados = 0
        if doc.get('podar'):
            sin_revisar = set(bm.verts)
            while sin_revisar:
                v = sin_revisar.pop()
                grupo, q = {v}, [v]
                while q:
                    for e in q.pop().link_edges:
                        for u in e.verts:
                            if u in sin_revisar:
                                sin_revisar.remove(u)
                                grupo.add(u)
                                q.append(u)
                caras = {f for u in grupo for f in u.link_faces}
                if 0 < len(caras) <= 3 and len(bm.faces) - len(caras) > 8:
                    podados += len(caras)
                    bmesh.ops.delete(bm, geom=list(grupo), context='VERTS')
        centro = Vector(doc['centro'])
        movidos = 0
        for v in bm.verts:
            hit, normal, _, d = arbol.find_nearest(v.co, 0.38)
            if hit is not None and normal.dot(hit - centro) > 0 and (v.co - hit).dot(normal) < 0.035:
                v.co += normal * min(0.18, 0.035 - (v.co - hit).dot(normal))
                movidos += 1
        bmesh.ops.triangulate(bm, faces=list(bm.faces))
        bm.normal_update()
        despues = [len(bm.faces), sum(e.is_boundary for e in bm.edges),
                   len({j for _, j in arbol.overlap(BVHTree.FromBMesh(bm))})]
        ex = dict(P=[], N=[], UV=[], tris=[])
        for f in bm.faces:
            ex['tris'].append([len(ex['P']) + i for i in range(3)])
            for l in f.loops:
                ex['P'].append(tuple(l.vert.co))
                ex['N'].append(tuple(l.vert.normal))
                ex['UV'].append(tuple(l[capa_uv].uv))
        res.append(ex)
        mediciones.append(dict(antes=antes, despues=despues, caras_microhuecos=huecos,
                               caras_podadas=podados, vertices_empujados=movidos))
        bm.free()
    print('CAJ_AJUSTE:' + json.dumps(dict(grupos=res, mediciones=mediciones)))
    cara.free()


if __name__ == '__main__':
    main()
