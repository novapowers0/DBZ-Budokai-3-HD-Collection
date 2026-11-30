# Hoja rapida de una prenda en npz (P, F, rgb por cara; coordenadas glTF) desde 4 lados, con aristas visibles.
# blender -b -P vista_npz.py -- prenda.npz salida.png
import bpy, sys, math
import numpy as np

a = sys.argv[sys.argv.index("--") + 1:]
d = np.load(a[0])
P, F, rgb = d["P"], d["F"], d["rgb"]
bpy.ops.wm.read_factory_settings(use_empty=True)
me = bpy.data.meshes.new("p")
me.from_pydata([(x, -z, y) for x, y, z in P], [], F.tolist())   # glTF -> Blender
at = me.color_attributes.new("c", "FLOAT_COLOR", "CORNER")
rgbl = np.repeat(rgb, 3, axis=0)
at.data.foreach_set("color", np.c_[rgbl, np.ones(len(rgbl))].astype(np.float32).ravel())
ob = bpy.data.objects.new("p", me); bpy.context.scene.collection.objects.link(ob)
mat = bpy.data.materials.new("m"); mat.use_nodes = True; nt = mat.node_tree
ca = nt.nodes.new("ShaderNodeAttribute"); ca.attribute_name = "c"
nt.links.new(ca.outputs["Color"], nt.nodes["Principled BSDF"].inputs["Base Color"])
me.materials.append(mat)
wf = ob.modifiers.new("w", "WIREFRAME"); wf.thickness = 0.002; wf.use_replace = False; wf.material_offset = 1
mk = bpy.data.materials.new("k"); mk.diffuse_color = (0, 0, 0, 1); me.materials.append(mk)
sc = bpy.context.scene
sc.render.engine = "BLENDER_WORKBENCH"
sc.display.shading.color_type = "VERTEX"; me.color_attributes.active_color = me.color_attributes["c"]; sc.display.shading.light = "STUDIO"
sc.render.resolution_x, sc.render.resolution_y = 1600, 520
w = bpy.data.worlds.new("w"); sc.world = w; w.color = (1, 1, 1)
sc.display.shading.background_type = "WORLD" if hasattr(sc.display.shading, "background_type") else None
lo, hi = P.min(0), P.max(0)
c = (lo + hi) / 2
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(cam); sc.camera = cam
cam.data.type = "ORTHO"; cam.data.ortho_scale = (hi - lo).max() * 1.05 * 1600 / 520 / 4
import os
tiles = []
for yaw in (0, 45, 90, 180):
    r = math.radians(yaw)
    cam.location = (c[0] + math.sin(r) * 10, -c[2] - math.cos(r) * 10, c[1])
    cam.rotation_euler = (math.radians(90), 0, r)
    sc.render.resolution_x, sc.render.resolution_y = 400, 520
    cam.data.ortho_scale = max(hi[1] - lo[1], hi[0] - lo[0]) * 1.05
    f = a[1] + ".%d.png" % yaw
    sc.render.filepath = f; bpy.ops.render.render(write_still=True)
    tiles.append(f)
print("VISTA_OK", " ".join(tiles))
