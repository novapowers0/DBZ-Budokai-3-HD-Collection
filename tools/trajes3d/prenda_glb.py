# Prenda generada (GLB de TRELLIS) -> npz para injertarla en B3 HD.
# blender -b -P prenda_glb.py -- entrada.glb salida.npz tris_total
# 1) cada cara del GLB se clasifica por el color de su textura y su altura: camisa (rosa/blanco), pantalon (bajo el
#    faldon), fuera (piel de brazos y cuello, zapatos: se quedan los del personaje); las rayas de tinta toman la clase de
#    sus vecinas.
# 2) la figura entera se rehace por voxeles (una pieza cerrada y limpia: la malla de TRELLIS no es manifold y la reduccion
#    directa la destroza) y se reduce; cada cara nueva hereda clase y color de la cara original mas cercana.
# Salida (coordenadas glTF: Y arriba, +Z delante): P, F, clase (0 camisa, 1 pantalon), rgb por cara.
import bpy, bmesh, sys, colorsys
import numpy as np
from mathutils.kdtree import KDTree

a = sys.argv[sys.argv.index("--") + 1:]
src, dst, n_tot = a[0], a[1], int(a[2])
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
obs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
for o in bpy.context.scene.objects:
    o.select_set(o in obs)
bpy.context.view_layer.objects.active = obs[0]
if len(obs) > 1:
    bpy.ops.object.join()
ob = bpy.context.view_layer.objects.active
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
me = ob.data
img = next(n.image for m in me.materials for n in m.node_tree.nodes if n.type == "TEX_IMAGE")
W, H = img.size
px = np.empty(W * H * 4, np.float32); img.pixels.foreach_get(px); px = px.reshape(H, W, 4)


def suavizar(bm, clase, dudosa, vueltas=6):
    """cada cara toma la clase mayoritaria de sus vecinas (si es dudosa, siempre; si no, con 2/3 de acuerdo)."""
    bm.faces.ensure_lookup_table()
    vec = [[g.index for e in f.edges for g in e.link_faces if g is not f] for f in bm.faces]
    for _ in range(vueltas):
        nueva = clase.copy()
        for i, nb in enumerate(vec):
            if nb:
                cnt = np.bincount(clase[nb] + 1, minlength=3)
                k = int(cnt.argmax())
                if dudosa[i] or cnt[k] >= 0.67 * len(nb):
                    nueva[i] = k - 1
        clase = nueva
    return clase


def etiquetar(bm, rgb):
    """clase por cara segun su color y su altura."""
    C = np.array([f.calc_center_median()[:] for f in bm.faces])
    X, cz = C[:, 0], C[:, 2]
    suelo, alto = cz.min(), np.ptp(cz)
    hsv = np.array([colorsys.rgb_to_hsv(*c) for c in rgb])
    h, s, v = hsv[:, 0] * 360, hsv[:, 1], hsv[:, 2]
    cam = (((h > 270) | (h < 8)) & (s > 0.12)) | ((s < 0.18) & (v > 0.55))
    centro = np.abs(X) < 0.12 * alto
    fr = np.linspace(suelo, suelo + alto, 60)   # bajo del faldon: franja mas baja del centro con mayoria de camisa
    cs = suavizar(bm, np.where(cam, 0, -1), v < 0.35)   # color de camisa sin motas
    bajo = np.percentile(cz[(cs == 0) & centro], 3)
    # el faldon corta recto (como en las referencias): por encima, camisa (rosa/blanco y el amarillo del pantalon que asoma);
    # por debajo, pantalon hasta los zapatos. La piel (brazos, cuello) queda fuera por color.
    amarillo = (h > 30) & (h < 65) & (s > 0.45)
    cam = (cz >= bajo) & (cam | amarillo)
    pan = (cz < bajo) & (cz > suelo + 0.07 * alto)
    clase = np.full(len(rgb), -1); clase[cam] = 0; clase[pan] = 1
    clase = suavizar(bm, clase, v < 0.35)
    print("PRENDA clases: camisa %d pantalon %d fuera %d (bajo %.3f)" % ((clase == 0).sum(), (clase == 1).sum(), (clase < 0).sum(), bajo))
    return clase


bm = bmesh.new(); bm.from_mesh(me)
bmesh.ops.triangulate(bm, faces=bm.faces[:])
bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=2e-3)   # el GLB viene partido por las costuras de UV
uvl = bm.loops.layers.uv.active
rgb0 = np.array([px[int(uv[1] % 1 * (H - 1)), int(uv[0] % 1 * (W - 1)), :3]
                 for uv in (np.mean([l[uvl].uv for l in f.loops], axis=0) for f in bm.faces)])
C0 = np.array([f.calc_center_median()[:] for f in bm.faces])
alto = np.ptp(C0[:, 2])
bm.free()
kd = KDTree(len(C0))
for i, c in enumerate(C0):
    kd.insert(c, i)
kd.balance()

# rehecho por voxeles y reduccion de la figura entera (piel y zapatos incluidos: se quitan despues)
sd = ob.modifiers.new("gr", "SOLIDIFY"); sd.thickness = alto / 120; sd.offset = 0   # la malla de TRELLIS es una lamina: sin grosor los voxeles no ven volumen
bpy.ops.object.modifier_apply(modifier="gr")
md = ob.modifiers.new("vox", "REMESH"); md.mode = "VOXEL"; md.voxel_size = alto / 260
bpy.ops.object.modifier_apply(modifier="vox")
# la lamina con grosor da DOS paredes (fuera y dentro, hueca): la de dentro mira hacia el cuerpo y en el juego asoma como
# motas negras de contorno. Se queda solo la pieza mas grande (la pared de fuera).
_bm = bmesh.new(); _bm.from_mesh(ob.data); _bm.verts.ensure_lookup_table()
_vis, _comp = set(), []
for _v in _bm.verts:
    if _v.index in _vis:
        continue
    _pila, _c = [_v], []
    _vis.add(_v.index)
    while _pila:
        _w = _pila.pop(); _c.append(_w.index)
        for _e in _w.link_edges:
            _o = _e.other_vert(_w)
            if _o.index not in _vis:
                _vis.add(_o.index); _pila.append(_o)
    _comp.append(_c)
_co = np.array([v.co[:] for v in _bm.verts])
_vol = [np.prod(np.ptp(_co[c], axis=0) + 1e-6) for c in _comp]
_fuera = set(i for k, c in enumerate(_comp) if k != int(np.argmax(_vol)) for i in c)
bmesh.ops.delete(_bm, geom=[v for v in _bm.verts if v.index in _fuera], context="VERTS")
bmesh.ops.recalc_face_normals(_bm, faces=_bm.faces[:])
_bm.to_mesh(ob.data); _bm.free()
print("PRENDA piezas tras voxeles %d: queda la de fuera" % len(_comp))
sm = ob.modifiers.new("lisa", "SMOOTH"); sm.factor = 0.9; sm.iterations = int(__import__("os").environ.get("PRENDA_LISA", "12"))   # fuera las arrugas de TRELLIS: en el juego cada
bpy.ops.object.modifier_apply(modifier="lisa")                                # pliegue pinta una mota de contorno
n0 = len(ob.data.polygons)
meta = int(n_tot * 1.9)   # la piel de los brazos, el cuello y los zapatos se van luego
for _ in range(6):
    n = len(ob.data.polygons)
    if n <= meta * 1.05:
        break
    md = ob.modifiers.new("dec", "DECIMATE"); md.ratio = meta / n; md.use_collapse_triangulate = True
    bpy.ops.object.modifier_apply(modifier="dec")
print("PRENDA voxeles %d caras -> %d" % (n0, len(ob.data.polygons)))

bm = bmesh.new(); bm.from_mesh(ob.data)
bmesh.ops.triangulate(bm, faces=bm.faces[:])
bm.faces.ensure_lookup_table()
idx = [kd.find(f.calc_center_median())[1] for f in bm.faces]
rgb = rgb0[idx]
import os
if os.environ.get("PRENDA_DEBUG"):
    bm.verts.index_update()
    np.savez(dst + ".dbg.npz", P=np.array([v.co[:] for v in bm.verts]) @ np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]]),
             F=np.array([[v.index for v in f.verts] for f in bm.faces]), rgb=rgb, clase=np.zeros(len(rgb), int))
clase = etiquetar(bm, rgb)   # la clase se decide sobre la malla nueva (la vieja tiene capas internas que la confunden)
# trocitos sueltos de una clase (islas de pocas caras conectadas por la misma clase) pasan a la clase vecina o fuera
bm.faces.ensure_lookup_table()
visto, chicas = set(), []
for f in bm.faces:
    if f.index in visto or clase[f.index] < 0:
        continue
    pila, isla = [f], []
    visto.add(f.index)
    while pila:
        g = pila.pop(); isla.append(g.index)
        for e in g.edges:
            for h in e.link_faces:
                if h.index not in visto and clase[h.index] == clase[f.index]:
                    visto.add(h.index); pila.append(h)
    if len(isla) < 25:
        chicas += isla
clase[chicas] = -1
bmesh.ops.delete(bm, geom=[f for f, c in zip(bm.faces, clase) if c < 0], context="FACES")
keep = clase >= 0
clase, rgb = clase[keep], rgb[keep]
bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
bm.verts.ensure_lookup_table(); bm.verts.index_update(); bm.faces.index_update()
P = np.array([v.co[:] for v in bm.verts])
F = np.array([[v.index for v in f.verts] for f in bm.faces])
bm.free()
P = np.c_[P[:, 0], P[:, 2], -P[:, 1]]          # Blender -> glTF (Y arriba, +Z delante)
np.savez(dst, P=P, F=F, clase=clase, rgb=rgb)
print("PRENDA_OK %s: %d vertices, camisa %d tris, pantalon %d tris, caras sueltas quitadas %d" % (
    dst, len(P), (clase == 0).sum(), (clase == 1).sum(), len(chicas)))
