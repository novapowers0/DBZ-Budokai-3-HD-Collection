# Fotos del personaje tal como está (texturas por pieza, sin luz, Nearest) desde varios ángulos, cámara ortográfica
# alrededor del eje vertical; fondo blanco. Para repintarlas (view_paint.py) y volver a proyectarlas (retex --views).
# blender -b -P views_render.py -- modelo.glb carpeta_salida size yaw1,yaw2,...
# Deja <carpeta>/r_<yaw>.png y params.json (centro y lado del encuadre en coordenadas glTF).
import bpy, sys, math, mathutils, os, json
argv = sys.argv[sys.argv.index("--") + 1:]
src, out, S = argv[0], argv[1], int(argv[2])
yaws = [int(a) for a in argv[3].split(",")]
os.makedirs(out, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
for o in list(bpy.context.scene.objects):        # forma de hueso que crea el importador
    if o.type == "MESH" and o.name.startswith("Icosphere"):
        bpy.data.objects.remove(o)
objs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
mn = mathutils.Vector((1e9,) * 3); mx = -mn
dg = bpy.context.evaluated_depsgraph_get()
for o in objs:                       # vértices reales (la caja del objeto incluye restos del esqueleto)
    oe = o.evaluated_get(dg); me = oe.to_mesh()
    for v in me.vertices:
        w = oe.matrix_world @ v.co
        mn = mathutils.Vector(map(min, mn, w)); mx = mathutils.Vector(map(max, mx, w))
    oe.to_mesh_clear()
sc = bpy.context.scene
sc.render.engine = "BLENDER_EEVEE" if "BLENDER_EEVEE" in [e.identifier for e in bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items] else "BLENDER_EEVEE_NEXT"
sc.view_settings.view_transform = "Standard"
sc.render.film_transparent = False
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True
w.node_tree.nodes["Background"].inputs[0].default_value = (1, 1, 1, 1)
base = os.path.splitext(src)[0]
for m in bpy.data.materials:
    m.use_nodes = True
    nt = m.node_tree
    tex = next((n for n in nt.nodes if n.type == "TEX_IMAGE"), None)
    pn = base + "_" + m.name.split(".")[0] + ".png"
    if os.path.exists(pn):
        tex = tex or nt.nodes.new("ShaderNodeTexImage"); tex.image = bpy.data.images.load(pn)
    outn = next((n for n in nt.nodes if n.type == "OUTPUT_MATERIAL"), None)
    if tex and outn:
        tex.interpolation = "Closest"
        em = nt.nodes.new("ShaderNodeEmission")
        nt.links.new(tex.outputs["Color"], em.inputs[0]); nt.links.new(em.outputs[0], outn.inputs[0])
sc.render.resolution_x = sc.render.resolution_y = S
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(cam); sc.camera = cam
cam.data.type = "ORTHO"
span = max(mx.x - mn.x, mx.y - mn.y, mx.z - mn.z) * 1.04
cx, cy, cz = (mn.x + mx.x) / 2, (mn.y + mx.y) / 2, (mn.z + mx.z) / 2
if len(argv) > 4 and argv[4] == "head":          # cabeza y hombros: lo de arriba (cuarto superior de la altura)
    Hh = mx.z - mn.z
    fr = float(argv[5]) if len(argv) > 5 else 0.30       # niños de cabeza grande: más encuadre
    span = fr * Hh; cz = mx.z - (fr / 2 - 0.01) * Hh
    hv = []
    for o in objs:
        oe = o.evaluated_get(dg); me = oe.to_mesh()
        hv += [(oe.matrix_world @ v.co) for v in me.vertices if (oe.matrix_world @ v.co).z > mx.z - 0.2 * Hh]
        oe.to_mesh_clear()
    cx = sum(p.x for p in hv) / len(hv); cy = sum(p.y for p in hv) / len(hv)
elev = 35 if (len(argv) > 4 and argv[4] == "top") else 0     # fotos desde arriba (hombros, cabeza)
cam.data.ortho_scale = span
for a in yaws:
    r = math.radians(a); d = 10; e = math.radians(elev)
    cam.location = mathutils.Vector((cx + math.sin(r) * math.cos(e) * d, cy - math.cos(r) * math.cos(e) * d, cz + math.sin(e) * d))
    cam.rotation_euler = (math.radians(90) - e, 0, r)
    sc.render.filepath = os.path.join(out, f"r_{a:03d}.png")
    bpy.ops.render.render(write_still=True)
# Blender (x, y, z) = glTF (x, -z, y)
json.dump({"center": [cx, cz, -cy], "span": span, "size": S, "yaws": yaws, "elev": elev}, open(os.path.join(out, "params.json"), "w"))
print("VIEWS_DONE", len(yaws))
