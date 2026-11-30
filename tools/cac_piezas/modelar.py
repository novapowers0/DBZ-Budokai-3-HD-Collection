"""CACPIEZAS: modelado PROPIO de piezas de raza en Blender (headless). Coordenadas del bind B3: X izquierda del
personaje, Y arriba, Z delante. El cuerpo de referencia (tools/cac_piezas/ref.py) solo sirve de molde local
(shrinkwrap y medidas); no se exporta nada suyo.

  blender -b --factory-startup --python-exit-code 1 -P tools/cac_piezas/modelar.py -- [--ref D:/tmp/cacpiezas/ref]
          [--salida D:/tmp/cacpiezas/bruto] [--solo clave,clave]

Salida por pieza: bruto/<clave>.json {P, tris, region por cara, hueso por vertice ("" = el de la superficie nativa
mas cercana, lo pone construir.py)}."""
import json
import math
import sys
from pathlib import Path

import bmesh
import numpy as np
import bpy
from mathutils import Matrix, Vector

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []


def arg(nombre, defecto):
    return ARGS[ARGS.index(nombre) + 1] if nombre in ARGS else defecto


REF = Path(arg("--ref", "D:/tmp/cacpiezas/ref"))
SALIDA = Path(arg("--salida", "D:/tmp/cacpiezas/bruto"))
SOLO = set(arg("--solo", "").split(",")) - {""}
REGIONES = ("piel", "tela", "clara", "faja", "placa", "gema", "oscuro", "hueso", "capa")


# ---------------------------------------------------------------- utilidades
def limpiar():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    for m in list(bpy.data.meshes):
        bpy.data.meshes.remove(m)


_REFS = {}


def ref(fid):
    """Cuerpo de referencia como objeto (sin cambio de ejes) + sus huesos."""
    if fid in _REFS:
        return _REFS[fid]
    V, F = [], []
    for ln in open(REF / f"ref_{fid}.obj"):
        if ln.startswith("v "):
            V.append(tuple(map(float, ln.split()[1:4])))
        elif ln.startswith("f "):
            F.append(tuple(int(t.split("/")[0]) - 1 for t in ln.split()[1:4]))
    me = bpy.data.meshes.new(f"ref{fid}")
    me.from_pydata(V, [], F)
    ob = bpy.data.objects.new(f"ref{fid}", me)
    bpy.context.collection.objects.link(ob)
    ob.hide_render = True
    js = json.loads((REF / f"ref_{fid}.json").read_text())
    huesos = {n: Vector(js["mundo"][i][k][3] for k in range(3)) for i, n in enumerate(js["huesos"])}
    _REFS[fid] = (ob, huesos, V, js)
    return _REFS[fid]


def seccion(fid, eje, valor, ancho, huesos=None, extra=None):
    """Centro y semiejes de los vertices de la referencia en una loncha (eje 0/1/2 = valor +- ancho)."""
    _, _, V, js = ref(fid)
    sel = [v for v, b in zip(V, js["vbone"]) if abs(v[eje] - valor) < ancho
           and (huesos is None or js["huesos"][b] in huesos) and (extra is None or extra(v))]
    if not sel:
        if ancho > 3:
            raise ValueError("loncha vacia")
        return seccion(fid, eje, valor, ancho * 2, huesos, extra)
    lo = [min(v[k] for v in sel) for k in range(3)]
    hi = [max(v[k] for v in sel) for k in range(3)]
    return Vector(((lo[k] + hi[k]) / 2 for k in range(3))), Vector(((hi[k] - lo[k]) / 2 for k in range(3)))


class Pieza:
    """Malla en construccion: caras con region; hueso explicito por vertice opcional."""

    def __init__(self):
        self.V, self.F, self.R, self.H = [], [], [], []

    def v(self, p, hueso=""):
        self.V.append(tuple(p))
        self.H.append(hueso)
        return len(self.V) - 1

    def f(self, idx, region):
        self.F.append(tuple(idx))
        self.R.append(region)

    def objeto(self, region, hueso=""):
        """Anade un objeto Blender (tras modificadores) entero en una region."""
        pass

    def anadir_obj(self, ob, region, hueso=""):
        dg = bpy.context.evaluated_depsgraph_get()
        ev = ob.evaluated_get(dg)
        me = ev.to_mesh()
        bm = bmesh.new()
        bm.from_mesh(me)
        bmesh.ops.triangulate(bm, faces=bm.faces[:])
        mw = ob.matrix_world
        base = len(self.V)
        regs = [s.material.name if s.material else region for s in ob.material_slots]
        for vert in bm.verts:
            self.v(mw @ vert.co, hueso if isinstance(hueso, str) else hueso(mw @ vert.co))
        for face in bm.faces:
            r = regs[face.material_index] if regs and face.material_index < len(regs) else region
            self.f([base + vv.index for vv in face.verts], r if r in REGIONES else region)
        bm.free()
        ev.to_mesh_clear()
        bpy.data.objects.remove(ob, do_unlink=True)

    def guardar(self, clave, meta):
        SALIDA.mkdir(parents=True, exist_ok=True)
        tris, reg = [], []
        for f, r in zip(self.F, self.R):
            for k in range(1, len(f) - 1):
                tris.append((f[0], f[k], f[k + 1]))
                reg.append(r)
        (SALIDA / f"{clave}.json").write_text(json.dumps(dict(
            meta, clave=clave, P=[[round(c, 4) for c in p] for p in self.V], tris=tris, region_cara=reg,
            hueso=self.H)), encoding="utf-8")
        print("pieza", clave, len(self.V), "v", len(tris), "t")


def tubo(pz, puntos, radios, region, hueso="", lados=8, tapa=True):
    """Tubo por una polilinea con radio por punto (antenas, cuernos, puas). Extremo final cerrado en punta si r=0."""
    anillos = []
    for i, p in enumerate(puntos):
        p = Vector(p)
        t = (Vector(puntos[min(i + 1, len(puntos) - 1)]) - Vector(puntos[max(i - 1, 0)])).normalized()
        a = t.cross(Vector((0, 0, 1)) if abs(t.z) < .9 else Vector((1, 0, 0))).normalized()
        b = t.cross(a)
        h = hueso[i] if isinstance(hueso, (list, tuple)) else hueso
        if radios[i] <= 1e-4:
            anillos.append([pz.v(p, h)])
            continue
        anillos.append([pz.v(p + (a * math.cos(2 * math.pi * k / lados) + b * math.sin(2 * math.pi * k / lados))
                             * radios[i], h) for k in range(lados)])
    for A, B in zip(anillos, anillos[1:]):
        if len(B) == 1:
            for k in range(lados):
                pz.f((A[k], A[(k + 1) % lados], B[0]), region)
        elif len(A) == 1:
            for k in range(lados):
                pz.f((A[0], B[(k + 1) % lados], B[k]), region)
        else:
            for k in range(lados):
                pz.f((A[k], A[(k + 1) % lados], B[(k + 1) % lados], B[k]), region)
    if tapa and len(anillos[0]) > 1:
        c = pz.v(Vector(puntos[0]) - (Vector(puntos[1]) - Vector(puntos[0])).normalized() * radios[0] * .3,
                 hueso[0] if isinstance(hueso, (list, tuple)) else hueso)
        for k in range(lados):
            pz.f((anillos[0][(k + 1) % lados], anillos[0][k], c), region)
    if len(anillos[-1]) > 1:
        c = pz.v(Vector(puntos[-1]), hueso[-1] if isinstance(hueso, (list, tuple)) else hueso)
        for k in range(lados):
            pz.f((anillos[-1][k], anillos[-1][(k + 1) % lados], c), region)


def bezier(ctrl, n):
    out = []
    for i in range(n):
        t = i / (n - 1)
        pts = [Vector(c) for c in ctrl]
        while len(pts) > 1:
            pts = [a.lerp(b, t) for a, b in zip(pts, pts[1:])]
        out.append(tuple(pts[0]))
    return out


def anillo(pz, centro, rx, rz, grosor, region, hueso="", seg=16, lados=6, inclina=0.0, eje="y", alto=None):
    """Toro eliptico (bandas, bufanda, cinturon). inclina: grados sobre X (delante abajo +)."""
    centro = Vector(centro)
    rot = Matrix.Rotation(math.radians(inclina), 3, "X")
    alto = alto if alto is not None else grosor
    anillos = []
    for i in range(seg):
        u = 2 * math.pi * i / seg
        if eje == "y":
            c = Vector((rx * math.sin(u), 0, rz * math.cos(u)))
            out = Vector((math.sin(u) / max(rx, 1e-6), 0, math.cos(u) / max(rz, 1e-6))).normalized()
            up = Vector((0, 1, 0))
        else:   # eje x (brazos)
            c = Vector((0, rx * math.sin(u), rz * math.cos(u)))
            out = Vector((0, math.sin(u), math.cos(u))).normalized()
            up = Vector((1, 0, 0))
        fila = []
        for k in range(lados):
            w = 2 * math.pi * k / lados
            p = c + out * grosor * math.cos(w) + up * alto * math.sin(w)
            fila.append(pz.v(centro + rot @ p, hueso))
        anillos.append(fila)
    for i in range(seg):
        A, B = anillos[i], anillos[(i + 1) % seg]
        for k in range(lados):
            pz.f((A[k], B[k], B[(k + 1) % lados], A[(k + 1) % lados]), region)


def casquete(fid, centro, radio, recorte, region_mat, holgura, grosor, seg=14, anillos=8, escala=(1, 1, 1), molde=True):
    """Esfera recortada (recorte(v) -> True = se queda) ajustada al cuerpo con shrinkwrap y grosor."""
    body, *_ = ref(fid)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=seg, ring_count=anillos, radius=radio, location=centro)
    ob = bpy.context.active_object
    ob.scale = escala
    bpy.ops.object.transform_apply(scale=True)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    fuera = [v for v in bm.verts if not recorte(ob.matrix_world @ v.co)]
    bmesh.ops.delete(bm, geom=fuera, context="VERTS")
    bm.to_mesh(ob.data)
    bm.free()
    if molde:
        sw = ob.modifiers.new("sw", "SHRINKWRAP")
        sw.target, sw.wrap_method, sw.offset = body, "NEAREST_SURFACEPOINT", holgura
        sw.wrap_mode = "OUTSIDE_SURFACE"
        sm = ob.modifiers.new("sm", "SMOOTH")
        sm.factor, sm.iterations = .5, 2
    if grosor > 0:
        so = ob.modifiers.new("so", "SOLIDIFY")
        so.thickness, so.offset = grosor, 1
        so.use_rim = True
    mat = bpy.data.materials.get(region_mat) or bpy.data.materials.new(region_mat)
    ob.data.materials.append(mat)
    return ob


def cono(pz, base, punta, radio, region, hueso="", lados=6):
    tubo(pz, [base, punta], [radio, 0], region, hueso, lados)


# ---------------------------------------------------------------- piezas Namek (referencia 350)
def nm_antenas(clave, nombre, nombre_en, indice, forma):
    pz = Pieza()
    for s in (1, -1):
        raiz = Vector((s * .5, 8.72, 1.2))
        if forma == "largas":     # largas y finas hacia atras, punta algo caida (anciano)
            ctrl = [raiz, raiz + Vector((s * .1, 1.5, .2)), raiz + Vector((s * .55, 2.9, -1.0)),
                    raiz + Vector((s * .9, 2.7, -2.3))]
            r = lambda t: .2 * (1 - t) + .07 * t + .07 * math.exp(-((t - 1) / .06) ** 2)  # noqa: E731
            n = 12
        elif forma == "rizadas":  # suben y rematan en un rizo hacia delante
            ctrl = [raiz, raiz + Vector((s * .2, 1.7, -.2)), raiz + Vector((s * .6, 2.6, .6)),
                    raiz + Vector((s * .75, 2.0, 1.3)), raiz + Vector((s * .6, 1.5, .8))]
            r = lambda t: .19 * (1 - t) + .06 * t  # noqa: E731
            n = 14
        else:                     # cortas y gruesas, abiertas (guerrero)
            ctrl = [raiz, raiz + Vector((s * .35, .9, -.05)), raiz + Vector((s * .95, 1.45, -.35))]
            r = lambda t: .27 * (1 - t) + .1 * t + .05 * math.exp(-((t - 1) / .08) ** 2)  # noqa: E731
            n = 9
        pts = bezier(ctrl, n)
        tubo(pz, pts, [r(i / (n - 1)) for i in range(n)], "piel", "HEAD", lados=7)
    pz.guardar(clave, dict(raza="namek", zona="cabeza", indice=indice, nombre_es=nombre, nombre_en=nombre_en,
                           ref_fid=350, ancla="HEAD", quita=dict(huesos=["LHAIR", "RHAIR", "TA"])))


def nm_turbante():
    pz = Pieza()
    corte = lambda p: p.y > 8.15 + (p.z + 1.2) * .4 / 2.9  # noqa: E731  (plano: frente mas alto que la nuca)
    cap = casquete(350, (0, 9.0, .3), 1.0, corte, "clara", 0, .0, seg=16, anillos=10, escala=(1.42, 1.12, 1.55),
                   molde=False)
    pz.anadir_obj(cap, "clara", "HEAD")
    inc = -math.degrees(math.atan(.4 / 2.9))
    for k, (dy, g, rr) in enumerate(((0, .2, 1.0), (.3, .17, .985))):
        anillo(pz, (0, 8.37 + dy, .3), 1.42 * rr, 1.55 * rr, g, "clara", "HEAD", seg=16, lados=4, inclina=inc,
               alto=.2)
    # joya/nudo en la frente y pliegue que sube por delante
    joya = casquete(350, (0, 8.85, 1.95), .3, lambda p: True, "faja", 0, 0, seg=8, anillos=5,
                    escala=(1, 1.15, .6), molde=False)
    pz.anadir_obj(joya, "faja", "HEAD")
    tubo(pz, bezier([(0, 9.1, 1.8), (0, 9.6, 1.55), (0, 10.0, .9)], 5), [.22, .3, .34, .3, .0], "clara", "HEAD",
         lados=6, tapa=True)
    pz.guardar("nm_turbante", dict(raza="namek", zona="tocado", indice=1, nombre_es="Turbante de viaje",
                                   nombre_en="Travel turban", ref_fid=350, ancla="HEAD",
                                   quita=dict(huesos=["LHAIR", "RHAIR", "TA"])))


def nm_capucha():
    pz = Pieza()
    ob = casquete(350, (0, 8.1, -.15), 2.45,
                  lambda p: (p.z < 1.05 + .55 * (p.y - 8.3)) and p.y > 6.1, "clara", .2, .11,
                  seg=18, anillos=12, escala=(1.0, 1.25, 1.0))
    pz.anadir_obj(ob, "clara", lambda p: "HEAD" if p.y > 7.2 else "CHEST")
    # ribete del borde de la cara
    pts = bezier([(1.55, 6.9, .9), (1.55, 9.2, 1.2), (0, 10.6, 1.5), (-1.55, 9.2, 1.2), (-1.55, 6.9, .9)], 13)
    tubo(pz, pts, [.11] * len(pts), "faja", "HEAD", lados=5, tapa=False)
    pz.guardar("nm_capucha", dict(raza="namek", zona="tocado", indice=2, nombre_es="Capucha de peregrino",
                                  nombre_en="Pilgrim hood", ref_fid=350, ancla="HEAD",
                                  quita=dict(huesos=["LHAIR", "RHAIR", "TA"])))


def nm_bufanda():
    pz = Pieza()
    c, r = seccion(350, 1, 6.75, .2, {"CHEST", "LCHN", "RCHN", "HEAD"})
    for k, (dy, inc) in enumerate(((0, 14), (.36, 6))):
        anillo(pz, (0, 6.5 + dy, c.z + .05), r.x * .62 + .42, r.z + .32, .3, "clara", "CHEST", seg=18, lados=6,
               inclina=inc, alto=.26)
    # dos colas por la espalda, anchas y planas, ligeramente abiertas
    for s, largo in ((1, 2.8), (-1, 2.2)):
        pts = bezier([(s * .45, 6.7, -1.55), (s * .7, 5.6, -2.0), (s * .95, 6.7 - largo, -2.1)], 6)
        izq, der = [], []
        for i, p in enumerate(pts):
            w = .5 - .1 * i / 5
            izq.append(pz.v((p[0] - w, p[1], p[2]), "CHEST"))
            der.append(pz.v((p[0] + w, p[1], p[2]), "CHEST"))
        izq2 = [pz.v((pz.V[i][0], pz.V[i][1], pz.V[i][2] + .14), "CHEST") for i in izq]
        der2 = [pz.v((pz.V[i][0], pz.V[i][1], pz.V[i][2] + .14), "CHEST") for i in der]
        for i in range(len(pts) - 1):
            pz.f((izq[i], der[i], der[i + 1], izq[i + 1]), "clara")
            pz.f((izq2[i + 1], der2[i + 1], der2[i], izq2[i]), "clara")
            pz.f((izq[i + 1], izq2[i + 1], izq2[i], izq[i]), "clara")
            pz.f((der[i], der2[i], der2[i + 1], der[i + 1]), "clara")
        pz.f((izq[-1], der[-1], der2[-1], izq2[-1]), "clara")
    pz.guardar("nm_bufanda", dict(raza="namek", zona="cuello", indice=1, nombre_es="Bufanda larga",
                                  nombre_en="Long scarf", ref_fid=350, ancla="CHEST",
                                  respaldo={}, quita=dict()))


def nm_hombreras():
    pz = Pieza()
    for s, lado in ((1, "L"), (-1, "R")):
        # dos laminas solapadas (estilo DBO): cupula exterior y faldon inferior
        for k, (cy, ry, keep) in enumerate(((6.45, 1.0, 5.95), (5.85, .85, 5.35))):
            ob = casquete(350, (s * 2.55, cy, 0), 1.0, lambda p, s=s, keep=keep: s * p.x > 1.95 and p.y > keep,
                          "placa", 0, .12, seg=14, anillos=8, escala=(1.05 + .1 * k, ry, 1.4 + .05 * k), molde=False)
            pz.anadir_obj(ob, "placa", lado + "ARMROT")
        tubo(pz, bezier([(s * 2.05, 7.35, 1.2), (s * 3.25, 7.2, 0), (s * 2.05, 7.35, -1.2)], 7), [.12] * 7,
             "faja", lado + "ARMROT", lados=4, tapa=True)
    # cuello alto con ribete (yugo)
    c, r = seccion(350, 1, 6.75, .2, {"CHEST", "LCHN", "RCHN"})
    anillo(pz, (0, 6.75, c.z + .1), r.x * .62 + .6, r.z + .5, .14, "placa", "CHEST", seg=16, lados=4, inclina=12,
           alto=.45)
    pz.guardar("nm_hombreras", dict(raza="namek", zona="torso", indice=1, nombre_es="Hombreras de guardia",
                                    nombre_en="Guard pauldrons", ref_fid=350, ancla="CHEST",
                                    quita=dict(huesos=["LSPAT", "RSPAT", "MANT"])))


def nm_vendas():
    pz = Pieza()
    for s in (1, -1):
        pts, rad = [], []
        n = 30
        for i in range(n):
            t = i / (n - 1)
            x = 4.25 + 2.45 * t
            c, r = seccion(350, 0, s * x, .45, extra=lambda v: 4.3 < v[1] < 6.8)
            u = 2 * math.pi * 3.2 * t
            pts.append((s * x, c.y + (r.y + .08) * math.sin(u), c.z + (r.z + .08) * math.cos(u)))
            rad.append(.15)
        tubo(pz, pts, rad, "clara", "", lados=4)
        c, r = seccion(350, 0, s * 4.2, .45, extra=lambda v: 4.3 < v[1] < 6.8)
        anillo(pz, (s * 4.15, c.y, c.z), r.y + .2, r.z + .2, .12, "faja", "", seg=10, lados=4, eje="x", alto=.13)
    pz.guardar("nm_vendas", dict(raza="namek", zona="brazos", indice=1, nombre_es="Vendas de antebrazo",
                                 nombre_en="Forearm wraps", ref_fid=350, ancla="CHEST", quita=dict()))


def nm_fajin():
    pz = Pieza()
    c, r = seccion(350, 1, 2.5, .25, {"STMC", "WAIST"})
    anillo(pz, (0, 2.45, c.z), r.x + .28, r.z + .3, .26, "faja", "STMC", seg=18, lados=6, alto=.42)
    # nudo y dos caidas a la izquierda del personaje
    anillo(pz, (1.15, 2.4, 1.45), .32, .16, .14, "faja", "STMC", seg=8, lados=5, inclina=-70)
    for dx, largo in ((.95, 2.6), (1.45, 2.1)):
        pts = bezier([(dx, 2.2, 1.55), (dx + .15, 1.2, 1.55), (dx + .25, 2.2 - largo, 1.35)], 5)
        tubo(pz, pts, [.3, .3, .28, .26, .24], "faja", ["STMC", "WAIST", "WAIST", "WAIST", "WAIST"], lados=5)
    pz.guardar("nm_fajin", dict(raza="namek", zona="cintura", indice=1, nombre_es="Fajín anudado",
                                nombre_en="Knotted sash", ref_fid=350, ancla="STMC", quita=dict()))


# ---------------------------------------------------------------- piezas raza de Freezer (referencia 184)
def fr_cresta():
    pz = Pieza()
    # aleta central desde la frente hasta la nuca, ancha abajo y fina arriba (corte tipo Cooler)
    pts = bezier([(0, 7.45, 1.45), (0, 9.1, 1.3), (0, 9.75, -.6), (0, 8.4, -2.1)], 11)
    for i, p in enumerate(pts):
        pass
    alto = [.15, .35, .55, .7, .8, .85, .85, .75, .6, .4, .15]
    izq, der = [], []
    for i, p in enumerate(pts):
        t = Vector(pts[min(i + 1, 10)]) - Vector(pts[max(i - 1, 0)])
        n = Vector((0, -t.z, t.y)).normalized()
        base = Vector(p) - n * .45
        izq.append([pz.v(base + Vector((.45, 0, 0)), "HEAD"), pz.v(Vector(p) + n * alto[i] + Vector((.05, 0, 0)), "HEAD")])
        der.append([pz.v(base - Vector((.45, 0, 0)), "HEAD"), pz.v(Vector(p) + n * alto[i] - Vector((.05, 0, 0)), "HEAD")])
    for i in range(10):
        a, b, c, d = izq[i], izq[i + 1], der[i], der[i + 1]
        pz.f((a[0], b[0], b[1], a[1]), "placa")
        pz.f((d[0], c[0], c[1], d[1]), "placa")
        pz.f((a[1], b[1], d[1], c[1]), "placa")
    pz.f((izq[0][0], izq[0][1], der[0][1], der[0][0]), "placa")
    pz.f((der[-1][0], der[-1][1], izq[-1][1], izq[-1][0]), "placa")
    # placas laterales sobre las sienes
    for s in (1, -1):
        ob = casquete(184, (s * 1.0, 7.7, -.1), 1.3, lambda p, s=s: s * p.x > .75 and 7.0 < p.y < 8.6 and p.z < 1.0,
                      "placa", .14, 0, seg=8, anillos=5)
        pz.anadir_obj(ob, "placa", "HEAD")
    pz.guardar("fr_cresta", dict(raza="freezer", zona="cresta", indice=1, nombre_es="Cresta de emperador",
                                 nombre_en="Emperor crest", ref_fid=184, ancla="HEAD",
                                 quita=dict(volumenes=[dict(hueso="HEAD", centro=[s * 2.7, 2.0, -.2],
                                                            radio=[1.7, 1.7, 1.5]) for s in (1, -1)])))


def fr_corona():
    pz = Pieza()
    for k in range(7):
        a = math.radians(-90 + k * 30)   # de oreja a oreja por detras
        x, z = 1.15 * math.cos(a), -1.0 * math.cos(math.radians(k * 30)) * 0 + 1.0 * math.sin(a)
        base = Vector((1.2 * math.sin(math.radians(k * 30 - 90)) * -1, 8.1, -1.05 * math.cos(math.radians(k * 30 - 90)) * -1))
        base = Vector((1.25 * math.cos(math.radians(180 - k * 30)), 8.0 + .25 * math.sin(math.radians(k * 30)),
                       -1.1 * math.sin(math.radians(k * 30))))
        out = Vector((base.x, 0, base.z)).normalized()
        largo = 1.1 + .5 * math.sin(math.radians(k * 30))
        punta = base + out * largo * .7 + Vector((0, largo, 0)) - Vector((0, 0, .3))
        tubo(pz, bezier([base, base + Vector((0, .45, 0)) + out * .15, punta], 5), [.34, .27, .17, .08, 0],
             "placa", "HEAD", lados=6)
    pz.guardar("fr_corona", dict(raza="freezer", zona="cresta", indice=2, nombre_es="Corona de púas",
                                 nombre_en="Spiked crown", ref_fid=184, ancla="HEAD",
                                 quita=dict(volumenes=[dict(hueso="HEAD", centro=[s * 2.7, 2.0, -.2],
                                                            radio=[1.7, 1.7, 1.5]) for s in (1, -1)])))


def fr_cuernos():
    pz = Pieza()
    for s in (1, -1):
        pts = bezier([(s * 1.05, 7.75, -.05), (s * 2.3, 7.95, -.25), (s * 2.95, 8.9, -.35), (s * 2.75, 10.25, -.6)], 10)
        tubo(pz, pts, [.48, .45, .41, .36, .3, .24, .18, .12, .06, 0], "hueso", "HEAD", lados=8)
    pz.guardar("fr_cuernos", dict(raza="freezer", zona="cuernos", indice=1, nombre_es="Cuernos de primera forma",
                                  nombre_en="First-form horns", ref_fid=184, ancla="HEAD",
                                  quita=dict(volumenes=[dict(hueso="HEAD", centro=[s * 2.7, 2.0, -.2],
                                                             radio=[1.7, 1.7, 1.5]) for s in (1, -1)])))


def fr_peto():
    pz = Pieza()
    ob = casquete(184, (0, 4.3, .3), 1.9, lambda p: p.z > .25 and 3.1 < p.y < 5.25 and abs(p.x) < 1.5, "placa",
                  .16, 0, seg=10, anillos=6, escala=(1, 1.1, 1))
    pz.anadir_obj(ob, "placa", "CHEST")
    ob = casquete(184, (0, 4.3, -.3), 1.9, lambda p: p.z < -.25 and 3.4 < p.y < 5.25 and abs(p.x) < 1.45, "placa",
                  .16, 0, seg=10, anillos=6, escala=(1, 1.1, 1))
    pz.anadir_obj(ob, "placa", "CHEST")
    c, r = seccion(184, 1, 4.3, .5, extra=lambda v: v[2] > 0 and abs(v[0]) < 1.0)
    ob = casquete(184, (0, 4.45, c.z + r.z + .15), .42, lambda p: p.z > c.z + r.z - .05, "gema", .26, 0, seg=8,
                  anillos=4, escala=(1, .8, .6))
    pz.anadir_obj(ob, "gema", "CHEST")
    for s, lado in ((1, "L"), (-1, "R")):
        ob = casquete(184, (s * 1.95, 5.05, 0), 1.0, lambda p, s=s: s * p.x > 1.35 and p.y > 4.75, "placa", .18,
                      0, seg=8, anillos=5, escala=(1.15, .9, 1.0))
        pz.anadir_obj(ob, "placa", lado + "ARMROT")
        ob = casquete(184, (s * 2.25, 5.45, 0), .32, lambda p, s=s: p.y > 5.35, "gema", .34, 0, seg=6,
                      anillos=4, escala=(1, .7, 1))
        pz.anadir_obj(ob, "gema", lado + "ARMROT")
    pz.guardar("fr_peto", dict(raza="freezer", zona="pecho", indice=1, nombre_es="Peto con gemas",
                               nombre_en="Gem breastplate", ref_fid=184, ancla="CHEST", quita=dict()))


def fr_puas_hombro():
    pz = Pieza()
    for s, lado in ((1, "L"), (-1, "R")):
        for k, (dz, alt, abre) in enumerate(((-.45, 1.5, .45), (.0, 1.9, .3), (.45, 1.4, .45))):
            base = Vector((s * 2.0, 5.4, dz))
            punta = base + Vector((s * abre, alt, dz * .8))
            tubo(pz, bezier([base, base + Vector((s * .1, alt * .5, 0)), punta], 4), [.3, .2, .1, 0], "placa",
                 lado + "ARMROT", lados=6)
        base = Vector((s * 3.55, 4.95, -.2))
        tubo(pz, bezier([base, base + Vector((s * .3, .3, -.35)), base + Vector((s * .35, .55, -1.2))], 4),
             [.22, .16, .08, 0], "placa", lado + "ARM2", lados=6)
    pz.guardar("fr_puas_hombro", dict(raza="freezer", zona="hombros", indice=1, nombre_es="Púas de hombro",
                                      nombre_en="Shoulder spikes", ref_fid=184, ancla="CHEST", quita=dict()))


def fr_brazales():
    pz = Pieza()
    for s, lado in ((1, "L"), (-1, "R")):
        c, r = seccion(184, 0, s * 4.6, .3, extra=lambda v: 3.8 < v[1] < 5.2)
        ob = casquete(184, (s * 4.7, c.y, c.z), 1.0, lambda p, s=s: 4.0 < s * p.x < 5.6, "placa", .14, 0,
                      seg=8, anillos=6, escala=(1.4, .75, .75))
        pz.anadir_obj(ob, "placa", lado + "ARM2")
        ob = casquete(184, (s * 4.8, c.y + r.y + .05, c.z), .26, lambda p: True, "gema", .2, 0, seg=6, anillos=4,
                      escala=(1.3, .6, 1))
        pz.anadir_obj(ob, "gema", lado + "ARM2")
    pz.guardar("fr_brazales", dict(raza="freezer", zona="brazos", indice=1, nombre_es="Brazales con gema",
                                   nombre_en="Gem bracers", ref_fid=184, ancla="CHEST", quita=dict()))


def fr_cola():
    pz = Pieza()
    _, _, V, js = ref(184)
    for k, z in enumerate((-3.2, -5.4, -7.9, -10.0, -12.3, -14.5)):
        c, r = seccion(184, 2, z, .35, extra=lambda v: v[1] > -0.5)
        base = Vector((0, c.y + r.y * .6, z))
        alt = .95 - .1 * k
        tubo(pz, bezier([base, base + Vector((0, alt * .6, -.15)), base + Vector((0, alt, -.75))], 4),
             [.32 - .03 * k, .22, .1, 0], "placa", "", lados=6)
    c, r = seccion(184, 2, -17.6, .5, extra=lambda v: v[1] > -0.5)
    tip = Vector((0, c.y, -17.9))
    tubo(pz, bezier([tip + Vector((0, 0, .6)), tip + Vector((0, .25, -.6)), tip + Vector((0, .1, -1.5))], 5),
         [.5, .45, .3, .15, 0], "placa", "", lados=6)
    pz.guardar("fr_cola", dict(raza="freezer", zona="cola", indice=1, nombre_es="Cola con púas",
                               nombre_en="Spiked tail", ref_fid=184, ancla="T_TAIL2", quita=dict()))


# ---------------------------------------------------------------- piezas Majin (refs 128 Buu gordo, 133 Super Buu)
# Cada pieza se modela dos veces con la misma zona/indice: _g (cuerpo 34) y _d (cuerpos 35 y 36, delgados).
# Alturas de los draws nativos (cinturon, pantalon, pie): ver INFORME CACPIEZAS, seccion Majin.
MJ = {128: dict(suf="g", cuerpos=[34], cint=3.55, pant_top=3.5, pant_bajo=-3.0, pie=-5.9, cana=-3.3),
      133: dict(suf="d", cuerpos=[35, 36], cint=3.1, pant_top=3.3, pant_bajo=-7.3, pie=-9.32, cana=-6.6)}


def ref_sin(fid, fuera=("HAIR",)):
    """Molde sin los grupos de hueso `fuera` (la antena de Buu no debe deformar gorros ni mascaras)."""
    nombre = "refsin%d" % fid
    if nombre in bpy.data.objects:
        return bpy.data.objects[nombre]
    V, F, g = [], [], ""
    for ln in open(REF / f"ref_{fid}.obj"):
        if ln.startswith("v "):
            V.append(tuple(map(float, ln.split()[1:4])))
        elif ln.startswith("g "):
            g = ln.split()[1]
        elif ln.startswith("f ") and not g.startswith(fuera):
            F.append(tuple(int(t.split("/")[0]) - 1 for t in ln.split()[1:4]))
    me = bpy.data.meshes.new(nombre)
    me.from_pydata(V, [], F)
    ob = bpy.data.objects.new(nombre, me)
    bpy.context.collection.objects.link(ob)
    ob.hide_render = True
    return ob


def caja(fid, prefijos):
    _, _, V, js = ref(fid)
    sel = [v for v, b in zip(V, js["vbone"]) if js["huesos"][b].startswith(prefijos)]
    lo = Vector([min(v[k] for v in sel) for k in range(3)])
    hi = Vector([max(v[k] for v in sel) for k in range(3)])
    return (lo + hi) / 2, (hi - lo) / 2


def cabeza(fid):
    """Centro y semiejes del craneo: del menton (M_JAW) a lo alto de la cabeza."""
    c, r = caja(fid, ("HEAD", "L00_FACE", "M_"))
    jaw = caja(fid, ("M_JAW",))
    bajo = jaw[0].y - jaw[1].y
    alto = c.y + r.y
    return Vector((0, (bajo + alto) / 2, c.z)), Vector((r.x, (alto - bajo) / 2, r.z))


def molde(ob, target, holgura, suave=2):
    sw = ob.modifiers.new("sw", "SHRINKWRAP")
    sw.target, sw.wrap_method, sw.offset = target, "NEAREST_SURFACEPOINT", holgura
    sw.wrap_mode = "OUTSIDE_SURFACE"
    sm = ob.modifiers.new("sm", "SMOOTH")
    sm.factor, sm.iterations = .5, suave


def material(ob, region):
    ob.data.materials.append(bpy.data.materials.get(region) or bpy.data.materials.new(region))


def esfera(centro, radio, escala, region, seg=10, anillos=6):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=seg, ring_count=anillos, radius=radio, location=centro)
    ob = bpy.context.active_object
    ob.scale = escala
    bpy.ops.object.transform_apply(scale=True)
    material(ob, region)
    return ob


def recortada(centro, escala, queda, seg=16, anillos=10):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=seg, ring_count=anillos, radius=1, location=centro)
    ob = bpy.context.active_object
    ob.scale = escala
    bpy.ops.object.transform_apply(scale=True)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not queda(v.co)], context="VERTS")
    bm.to_mesh(ob.data)
    bm.free()
    return ob


def ajustada(ob, fid, holgura, grosor, region, suave=2):
    molde(ob, ref_sin(fid), holgura, suave)
    so = ob.modifiers.new("so", "SOLIDIFY")
    so.thickness, so.offset, so.use_rim = grosor, 1, True
    material(ob, region)
    return ob


def gorro(fid, hc, hr, delante, detras, holgura, region, grosor=.1, seg=12, anillos=8):
    """Casquete ajustado al craneo por encima de una linea frente(delante)->nuca(detras), en fracciones de hr.y."""
    corte = lambda p: p.y > hc.y + hr.y * (detras + (delante - detras) * (p.z - hc.z + hr.z) / (2 * hr.z))  # noqa: E731
    ob = ajustada(recortada(hc, hr * 1.25, corte, seg, anillos), fid, holgura, grosor, region)
    inc = -math.degrees(math.atan(hr.y * (delante - detras) / (2 * hr.z)))
    return ob, hc.y + hr.y * (delante + detras) / 2, inc


def lathe(pz, anillos, region, hueso="", lados=12):
    """Anillos [(y, cx, cz, ax, az)] unidos en un tubo vertical abierto (bombacho)."""
    filas = []
    for y, cx, cz, ax, az in anillos:
        filas.append([pz.v((cx + ax * math.sin(2 * math.pi * k / lados), y, cz + az * math.cos(2 * math.pi * k / lados)),
                           hueso) for k in range(lados)])
    for A, B in zip(filas, filas[1:]):
        for k in range(lados):
            pz.f((A[k], B[k], B[(k + 1) % lados], A[(k + 1) % lados]), region)
    return filas


def meta_mj(fid, clave, zona, indice, es, en, ancla, quita=None):
    m = MJ[fid]
    return clave + "_" + m["suf"], dict(raza="majin", zona=zona, indice=indice, nombre_es=es, nombre_en=en,
                                        ref_fid=fid, ancla=ancla, cuerpos=m["cuerpos"], quita=quita or {})


def tira_plana(pz, pts, ancho, grueso, region, hueso=""):
    """Cinta plana (caidas de bufanda/fajin) por una polilinea, ancho en X."""
    izq, der = [], []
    for i, p in enumerate(pts):
        w = ancho * (1 - .15 * i / max(len(pts) - 1, 1))
        izq.append(pz.v((p[0] - w, p[1], p[2]), hueso))
        der.append(pz.v((p[0] + w, p[1], p[2]), hueso))
    izq2 = [pz.v((pz.V[i][0], pz.V[i][1], pz.V[i][2] + grueso), hueso) for i in izq]
    der2 = [pz.v((pz.V[i][0], pz.V[i][1], pz.V[i][2] + grueso), hueso) for i in der]
    for i in range(len(pts) - 1):
        pz.f((izq[i + 1], der[i + 1], der[i], izq[i]), region)
        pz.f((izq2[i], der2[i], der2[i + 1], izq2[i + 1]), region)
        pz.f((izq[i], izq2[i], izq2[i + 1], izq[i + 1]), region)
        pz.f((der[i + 1], der2[i + 1], der2[i], der[i]), region)
    pz.f((izq2[-1], der2[-1], der[-1], izq[-1]), region)


def mj_bufon(fid):
    pz = Pieza()
    hc, hr = cabeza(fid)
    ob, ybrim, inc = gorro(fid, hc, hr, .45, -.05, .12, "capa")   # ala por encima de los ojos
    pz.anadir_obj(ob, "capa", "HEAD")
    cb, rb = seccion(fid, 1, ybrim, .15, {"HEAD", "L00_FACE"})   # el ala abraza la cabeza a su altura
    anillo(pz, (0, ybrim, cb.z), rb.x + .18, rb.z + .18, .14, "placa", "HEAD", seg=14, lados=3, inclina=inc, alto=.16)
    top = hc.y + hr.y * 1.0
    for s, reg in ((1, "capa"), (-1, "clara")):   # dos colas grandes y bicolores (arlequin) con cascabel
        ctrl = [(s * hr.x * .3, top - hr.y * .1, hc.z), (s * hr.x * .9, top + hr.y * 1.1, hc.z - hr.z * .1),
                (s * hr.x * 2.4, top + hr.y * .7, hc.z - hr.z * .15), (s * hr.x * 2.2, hc.y - hr.y * .05, hc.z)]
        pts = bezier(ctrl, 8)
        tubo(pz, pts, [hr.x * (.6 - .5 * i / 7) for i in range(8)], reg, "HEAD", lados=6)
        pz.anadir_obj(esfera(pts[-1], hr.x * .3, (1, 1, 1), "placa", 6, 4), "placa", "HEAD")
    clave, meta = meta_mj(fid, "mj_bufon", "cabeza", 1, "Gorro de bufón", "Jester hat", "HEAD", dict(huesos=["HAIR"]))
    pz.guardar(clave, meta)


def mj_coleta(fid):
    """Pelo MAF: la antena se peina en una coleta gruesa con lazo que barre hacia atras y remata en rizo, y flequillo."""
    pz = Pieza()
    hc, hr = cabeza(fid)
    raiz = Vector((0, hc.y + hr.y * .85, hc.z - hr.z * .3))
    nuca = seccion(fid, 1, hc.y - hr.y * .9, .25)
    zfin = nuca[0].z - nuca[1].z - .45
    ctrl = [raiz, raiz + Vector((0, hr.y * .7, -hr.z * .3)), Vector((0, hc.y + hr.y * 1.45, hc.z - hr.z * 2.1)),
            Vector((0, hc.y - hr.y * .1, zfin - hr.z * .9)), Vector((0, hc.y - hr.y * 1.5, zfin - hr.z * .2)),
            Vector((0, hc.y - hr.y * 1.2, zfin + hr.z * .15))]
    n = 16
    pts = bezier(ctrl, n)
    rad = [hr.x * (.4 + .42 * math.sin(math.pi * min(i / (n - 1) * 1.3, 1)) * (1 - i / (n - 1)) ** .8) for i in range(n)]
    rad[-1] = 0
    tubo(pz, pts, rad, "piel", ["HEAD" if p[1] > hc.y - hr.y * .7 else "" for p in pts], lados=8)
    anillo(pz, pts[2], rad[2] + .1, rad[2] + .1, .11, "placa", "HEAD", seg=10, lados=4, alto=.18, inclina=-45)
    for s, k in ((1, 1.0), (-1, .8)):   # flequillo ladeado
        tubo(pz, bezier([(s * hr.x * .2, hc.y + hr.y * .98, hc.z + hr.z * .05),
                         (s * hr.x * .65, hc.y + hr.y * 1.0, hc.z + hr.z * .8),
                         (s * hr.x * .95, hc.y + hr.y * .35 * k, hc.z + hr.z * 1.05)], 6),
             [hr.x * .3, hr.x * .28, hr.x * .22, hr.x * .15, hr.x * .08, 0], "piel", "HEAD", lados=6)
    clave, meta = meta_mj(fid, "mj_coleta", "cabeza", 2, "Coleta majin", "Majin ponytail", "HEAD", dict(huesos=["HAIR"]))
    pz.guardar(clave, meta)


def mj_chef(fid):
    pz = Pieza()
    hc, hr = cabeza(fid)
    ob, _, _ = gorro(fid, hc, hr, .3, .05, .12, "clara", grosor=.12)
    pz.anadir_obj(ob, "clara", "HEAD")
    y0 = hc.y + hr.y * .55
    lathe(pz, [(y0, 0, hc.z - hr.z * .05, hr.x * 1.05, hr.z * 1.05),
               (y0 + hr.y * .9, 0, hc.z - hr.z * .05, hr.x * 1.12, hr.z * 1.12)], "clara", "HEAD", lados=12)
    for dx, dz in ((0, 0), (hr.x * .55, -hr.z * .1), (-hr.x * .55, -hr.z * .1)):   # copa abullonada
        pz.anadir_obj(esfera((dx, y0 + hr.y * 1.25, hc.z + dz), 1, (hr.x * .95, hr.y * .6, hr.z * 1.1), "clara", 9, 5),
                      "clara", "HEAD")
    clave, meta = meta_mj(fid, "mj_chef", "cabeza", 3, "Gorro de cocinero", "Chef hat", "HEAD", dict(huesos=["HAIR"]))
    pz.guardar(clave, meta)


def mj_mascara(fid):
    """Media mascara (frente y ojos; la boca queda libre para que hable sin atravesarla)."""
    pz = Pieza()
    hc, hr = cabeza(fid)
    fc, fr = caja(fid, ("L00_FACE",))
    ojo_y = fc.y - fr.y * .1
    lo, hi = ojo_y - hr.y * .32, ojo_y + hr.y * .5
    ob = recortada(hc, hr * 1.2, lambda p: p.z > hc.z + hr.z * .1 and lo < p.y < hi + abs(p.x) * .35, 18, 12)
    pz.anadir_obj(ajustada(ob, fid, .14, .09, "placa"), "placa", "HEAD")
    zf = fc.z + fr.z + .3
    for s in (1, -1):   # ojos rasgados en negro, por delante de la mascara
        pz.anadir_obj(esfera((s * fr.x * .42, ojo_y, zf - abs(fr.x * .42) * .25), 1, (fr.x * .26, hr.y * .09, .08),
                             "faja", 10, 5), "faja", "HEAD")
    tubo(pz, bezier([(0, ojo_y + hr.y * .2, zf), (0, hi + hr.y * .15, zf - .1), (0, hi + hr.y * .3, zf - hr.z * .4)], 5),
         [hr.x * .12, hr.x * .14, hr.x * .12, hr.x * .08, 0], "placa", "HEAD", lados=6)
    clave, meta = meta_mj(fid, "mj_mascara", "cara", 1, "Máscara de función", "Showtime mask", "HEAD")
    pz.guardar(clave, meta)


def aleta(pz, base, tang, punta, ancho, grueso, region, hueso=""):
    """Pico plano (cuello de bufon): triangulo con grosor."""
    base, tang, punta = Vector(base), Vector(tang).normalized(), Vector(punta)
    n = tang.cross(punta - base).normalized() * grueso
    a, b = base + tang * ancho, base - tang * ancho
    arr = [pz.v(a + n, hueso), pz.v(b + n, hueso), pz.v(punta + n * .5, hueso)]
    aba = [pz.v(a - n, hueso), pz.v(b - n, hueso), pz.v(punta - n * .5, hueso)]
    pz.f(arr, region)
    pz.f(aba[::-1], region)
    for i in range(3):
        j = (i + 1) % 3
        pz.f((arr[i], aba[i], aba[j], arr[j]), region)


def contorno(fid, y, lim, u, mas):
    """Punto del contorno del cuerpo a la altura y en la direccion u (0 = delante, pi/2 = izquierda), separado `mas`."""
    c, r = seccion(fid, 1, y, .25, extra=lambda v: abs(v[0]) < lim)
    return Vector((c.x + (r.x + mas) * math.sin(u), y, c.z + (r.z + mas) * math.cos(u)))


def mj_cuello(fid):
    """Cuello de bufon: aro dorado y 8 picos alternos que caen sobre pecho, hombros y espalda, con cascabel."""
    pz = Pieza()
    hs = ref(fid)[1]
    sx = hs["LARMROT"].x
    yb = hs["NECK"].y - .2
    c, r = seccion(fid, 1, yb, .2, extra=lambda v: abs(v[0]) < sx)
    rx, rz = r.x * .9 + .4, r.z + .4
    anillo(pz, (0, yb, c.z), rx, rz, .22, "placa", "CHEST", seg=16, lados=4, alto=.25)
    caida = 2.1 if fid == 128 else 1.8
    k_n = 8
    for k in range(k_n):
        u = 2 * math.pi * (k + .5) / k_n
        d = Vector((math.sin(u), 0, math.cos(u)))
        base = Vector((rx * d.x, yb, c.z + rz * d.z))
        largo = caida * (1 + .25 * (k % 2))
        punta = contorno(fid, yb - largo, sx * 1.2, u, .5)
        if (punta - base).length < largo * .8:   # que salga hacia fuera aunque el pecho sea recto
            punta = punta + d * (largo * .8 - (punta - base).length)
        aleta(pz, base, Vector((d.z, 0, -d.x)), punta, rx * math.pi / k_n * 1.15, .09, "capa" if k % 2 else "placa", "CHEST")
        pz.anadir_obj(esfera(punta + d * .12, .24, (1, 1, 1), "placa", 6, 4), "placa", "CHEST")
    clave, meta = meta_mj(fid, "mj_cuello", "cuello", 1, "Cuello de bufón", "Jester collar", "CHEST")
    pz.guardar(clave, meta)


def mj_bufanda(fid):
    """Bufanda gruesa de dos vueltas: una caida por delante y una cola larga que vuela por la espalda."""
    pz = Pieza()
    hs = ref(fid)[1]
    yb = hs["NECK"].y - .1
    c, r = seccion(fid, 1, yb, .2, extra=lambda v: abs(v[0]) < hs["LARMROT"].x * .8)
    for dy, inc, k in ((-.2, 12, 1.0), (.32, 4, .93)):
        anillo(pz, (0, yb + dy, c.z), (r.x * .75 + .45) * k, (r.z + .45) * k, .42, "capa", "", seg=14, lados=5,
               inclina=inc, alto=.32)
    zf = c.z + r.z + .55
    tira_plana(pz, bezier([(.8, yb - .25, zf), (1.0, yb - 1.3, zf + .2), (1.15, yb - 2.8, zf + .05)], 6), .42, .13,
               "capa", "CHEST")
    zb = c.z - r.z - .75
    tira_plana(pz, bezier([(-.6, yb - .1, zb), (-1.1, yb - 1.2, zb - .9), (-1.7, yb - 2.6, zb - 1.6)], 7), .45, .13,
               "capa", "CHEST")
    clave, meta = meta_mj(fid, "mj_bufanda", "cuello", 2, "Bufanda de viaje", "Travel scarf", "CHEST")
    pz.guardar(clave, meta)


FORRO = "--forro" in ARGS   # forro negro por dentro: su tinta asoma por la capa en el render toon (28/11)


def mj_capa(fid):
    """Capa que cae de los hombros y se abre hacia abajo (doble cara, ribete dorado y broches). Rigida por tramos:
    pecho arriba, cintura abajo (B3 no tiene huesos de tela en estos cuerpos)."""
    pz = Pieza()
    m = MJ[fid]
    hs = ref(fid)[1]
    sx, yn = hs["LARMROT"].x, hs["NECK"].y
    ytop = yn - .25
    ybot = m["cint"] - (.2 if fid == 128 else 3.2)   # Buu gordo: hasta el cinturon (debajo choca con su pantalon globo)
    vuelo = .9 if fid == 128 else 1.4
    ancho = 0 if fid == 128 else .15
    filas, cols = 9, 13
    exterior, interior = [], []
    secs = []
    for i in range(filas):
        # solo el torso: con los brazos dentro la capa salia el doble de ancha y asomaba de lado como una plancha
        c, r = seccion(fid, 1, ytop + (ybot - ytop) * i / (filas - 1), .25,
                       {"CHEST", "LCHN", "RCHN", "STMC", "WAIST", "NECK", "LARMROT", "RARMROT"})
        secs.append([c.x, c.z, r.x, r.z])
    secs = np.array(secs)
    for _ in range(3):
        secs[1:-1] = (secs[:-2] + secs[1:-1] + secs[2:]) / 3
    for i in range(1, filas):   # la capa no se cierra hacia el cuerpo al caer
        if i / (filas - 1) > .3:
            secs[i, 2:] = np.maximum(secs[i, 2:], secs[i - 1, 2:])
    for i in range(filas):
        t = i / (filas - 1)
        y = ytop + (ybot - ytop) * t
        # 29/11: sin WAIST. Con la falda atada a la cadera y el resto al pecho, en los golpes inclinados la capa se
        # partia y asomaba por detras; atada al tronco (pecho/abdomen) se inclina con el cuerpo.
        hueso = "CHEST" if y > (yn + m["cint"]) / 2 else "STMC"
        abre = (.1 if fid == 128 else .5) * (1 - t)   # arriba envuelve los hombros (en Buu gordo taparia los brazos)
        fe, fi = [], []
        for j in range(cols):
            u = math.pi / 2 - abre + (math.pi + 2 * abre) * j / (cols - 1)
            v = (j / (cols - 1)) * 2 - 1
            pliegue = (.12 + .45 * t) * math.cos(v * math.pi * 3.5) * (1 - abs(v) ** 4)   # tablas de la tela
            mas = (1.15 if fid == 128 else .45) + vuelo * t ** 1.4 + pliegue   # Buu gordo: el chaleco asomaba
            cx, cz, rx, rz = secs[i]
            yy = y - (.25 * t * (1 + math.cos(v * math.pi * 3.5)) if i == filas - 1 else 0)   # bajo ondulado
            p = Vector(((cx + (rx + mas) * math.sin(u)) * (1 + ancho * t), yy, cz + (rz + mas) * math.cos(u)))
            fe.append(pz.v(p, hueso))
            q = Vector(((cx + (rx + mas - .15) * math.sin(u)) * (1 + ancho * t), y, cz + (rz + mas - .15) * math.cos(u)))
            fi.append(pz.v(q, hueso))   # forro negro, un poco por dentro y con las caras al reves
        exterior.append(fe)
        interior.append(fi)
    for i in range(filas - 1):
        for j in range(cols - 1):
            pz.f((exterior[i][j], exterior[i + 1][j], exterior[i + 1][j + 1], exterior[i][j + 1]), "capa")
            if FORRO:
                pz.f((interior[i][j + 1], interior[i + 1][j + 1], interior[i + 1][j], interior[i][j]), "faja")
    tubo(pz, [pz.V[k] for k in exterior[-1]], [.13] * cols, "placa", "STMC", lados=4)
    for s in (1, -1):   # broches en el arranque, sobre la clavicula
        p = contorno(fid, ytop - .3, sx * 1.15, s * math.pi * .32, .4)
        pz.anadir_obj(esfera(p, .32, (1, 1, .55), "placa", 10, 6), "placa", "CHEST")
    clave, meta = meta_mj(fid, "mj_capa", "espalda", 1, "Capa de feria", "Fairground cape", "CHEST")
    pz.guardar(clave, meta)


def mj_fajin(fid):
    pz = Pieza()
    y = MJ[fid]["cint"] + (.45 if fid == 128 else .2)   # sobre el cinturon nativo (mas abajo lo tapa el pantalon)
    c, r = seccion(fid, 1, y, .3)
    h = "STMC" if fid == 128 else "WAIST"   # rigido con el cinturon nativo (el automatico mezclaba piernas)
    banda = recortada((0, y, c.z), (r.x * 1.6, 2.2, r.z * 1.6), lambda p: abs(p.y - y) < .45, 18, 14)
    pz.anadir_obj(ajustada(banda, fid, .18, .14, "capa", suave=3), "capa", h)
    zf = c.z + r.z + .3
    pz.anadir_obj(esfera((0, y, zf), 1, (.75, .62, .25), "placa", 10, 6), "placa", h)
    for dx, largo in ((-.9, 1.9), (-1.3, 1.5)):   # caidas a la derecha del personaje
        pts = bezier([(dx, y - .2, zf - .25), (dx - .15, y - .9, zf - .15), (dx - .25, y - largo, zf - .3)], 5)
        tubo(pz, pts, [.28, .28, .26, .24, .2], "capa", h, lados=5)
    clave, meta = meta_mj(fid, "mj_fajin", "cintura", 1, "Fajín con hebilla", "Buckled sash", "STMC")
    pz.guardar(clave, meta)


def mj_bombacho(fid):
    """Bombacho por pierna (MAM): globo de la cadera al tobillo con punos y cintura; la pernera nativa queda dentro."""
    pz = Pieza()
    m = MJ[fid]
    gordo = fid == 128
    n = 8
    for s in (1, -1):
        anillos = []
        for i in range(n):
            t = i / (n - 1)
            y = m["pant_top"] + (m["pant_bajo"] - m["pant_top"]) * t
            c, r = seccion(fid, 1, y, .3, extra=lambda v, s=s: s * v[0] > 0.05 and abs(v[0]) < 6.5)
            hincha = (.25 if gordo else .95) * math.sin(math.pi * min(t / .8, 1)) ** .7 * (t < .93)
            extra = .3 if i == n - 1 else .5 + hincha   # holgura >= .5: la tinta del pantalon nativo no asoma
            fuera = abs(c.x) + r.x + extra          # borde exterior; el interior se queda en su lado (x >= .2):
            dentro = max(abs(c.x) - r.x - .45, .2)   # cada globo en su lado: dos que se cruzan dibujan la tinta del otro
            anillos.append([y, s * (fuera + dentro) / 2, c.z + hincha * .1, (fuera - dentro) / 2,
                            r.z + extra * (1 if gordo else 1.5)])
        for _ in range(4):   # sin dientes: la loncha de la barriga/ingle salta de un anillo a otro
            for k in (1, 2, 3, 4):
                v = [a[k] for a in anillos]
                for i in range(1, n - 1):
                    anillos[i][k] = (max(v[i], (v[i - 1] + v[i] + v[i + 1]) / 3) if gordo else (v[i - 1] + v[i] + v[i + 1]) / 3)                         if k > 2 else (v[i - 1] + v[i] + v[i + 1]) / 3
        lado = "L" if s > 0 else "R"
        hs = ref(fid)[1]
        rodilla = hs[lado + "LEG2"].y
        muslo = lado + ("LEGROT" if gordo else "LEG1")
        huesos = ["WAIST" if a[0] > hs[lado + "LEG1"].y + .3 else muslo if a[0] > rodilla - .3 else lado + "LEG2"
                  for a in anillos]
        filas = lathe(pz, anillos, "tela", "", lados=12)
        for fila, h in zip(filas, huesos):   # un hueso por anillo: el globo se dobla por la rodilla, sin trozos sueltos
            for k in fila:
                pz.H[k] = h
        yb, cx, cz, ax, az = anillos[-1]
        anillo(pz, (cx, yb + .1, cz), ax + .05, az + .05, .13, "placa", lado + "LEG2", seg=10, lados=3, alto=.22)
    c, r = seccion(fid, 1, m["pant_top"], .25)
    anillo(pz, (0, m["pant_top"] - .05, c.z), r.x + .45, r.z + .45, .2, "faja", "WAIST", seg=16, lados=3, alto=.3)
    clave, meta = meta_mj(fid, "mj_bombacho", "piernas", 1, "Bombacho majin", "Majin baggy pants", "LLEG2")
    pz.guardar(clave, meta)


def mj_botas(fid):
    """Botas de bufon: cana hasta media pierna, vuelta dorada y punta enroscada con cascabel."""
    pz = Pieza()
    m = MJ[fid]
    for s, lado in ((1, "L"), (-1, "R")):
        fc, fr = caja(fid, (lado + "FOOT",))
        alto = m["cana"] - m["pie"]
        ob = recortada((fc.x, m["pie"] + alto * .5, fc.z), (fr.x * 1.6, alto * .9, fr.z * 1.6),
                       lambda p: m["pie"] + .12 < p.y < m["cana"], 9, 6)
        tobillo = ref(fid)[1][lado + "FOOT1"].y + .3
        pz.anadir_obj(ajustada(ob, fid, .12, .08, "faja"), "faja",
                      lambda p, lado=lado, tobillo=tobillo: lado + ("FOOT1" if p.y < tobillo else "LEG2"))
        c, r = seccion(fid, 1, m["cana"] - .2, .25, extra=lambda v, s=s: s * v[0] > 0.05)
        anillo(pz, (c.x, m["cana"] - .15, c.z), r.x + .3, r.z + .3, .16, "placa", lado + "LEG2", seg=10, lados=3, alto=.25)
        punta = Vector((fc.x, m["pie"] + .25, fc.z + fr.z + .1))
        pts = bezier([punta - Vector((0, 0, .35)), punta + Vector((0, .15, .6)), punta + Vector((0, 1.0, .9)),
                      punta + Vector((0, 1.05, .35))], 6)
        tubo(pz, pts, [fr.x * (.55 - .5 * i / 5) for i in range(6)], "faja", lado + "FOOT2", lados=5)
        pz.anadir_obj(esfera(pts[-1], .2, (1, 1, 1), "placa", 6, 4), "placa", lado + "FOOT2")
    clave, meta = meta_mj(fid, "mj_botas", "pies", 1, "Botas de bufón", "Jester boots", "LFOOT1")
    pz.guardar(clave, meta)


MAJIN = (mj_bufon, mj_coleta, mj_chef, mj_mascara, mj_cuello, mj_bufanda, mj_capa, mj_fajin, mj_bombacho, mj_botas)


PIEZAS = {
    "nm_antenas_largas": lambda: nm_antenas("nm_antenas_largas", "Antenas largas", "Long antennae", 1, "largas"),
    "nm_antenas_rizadas": lambda: nm_antenas("nm_antenas_rizadas", "Antenas rizadas", "Curled antennae", 2, "rizadas"),
    "nm_antenas_cortas": lambda: nm_antenas("nm_antenas_cortas", "Antenas de guerrero", "Warrior antennae", 3, "cortas"),
    "nm_turbante": nm_turbante, "nm_capucha": nm_capucha, "nm_bufanda": nm_bufanda,
    "nm_hombreras": nm_hombreras, "nm_vendas": nm_vendas, "nm_fajin": nm_fajin,
    "fr_cresta": fr_cresta, "fr_corona": fr_corona, "fr_cuernos": fr_cuernos, "fr_peto": fr_peto,
    "fr_puas_hombro": fr_puas_hombro, "fr_brazales": fr_brazales, "fr_cola": fr_cola,
}
for _fn in MAJIN:
    for _fid in MJ:
        if _fn.__name__ == "mj_capa" and _fid == 128:   # Buu gordo ya lleva su capa en combate (va aparte del #AMB): no apilar
            continue
        PIEZAS["%s_%s" % (_fn.__name__, MJ[_fid]["suf"])] = (lambda fn=_fn, fid=_fid: fn(fid))

if __name__ == "__main__":
    limpiar()
    for k, fn in PIEZAS.items():
        if SOLO and k not in SOLO:
            continue
        fn()
