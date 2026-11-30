# Imagen -> modelo 3D texturizado con TRELLIS.2 en el ComfyUI local (127.0.0.1:8188).
# Uso: python gen3d.py <imagen en input/> <prefijo salida> [seed] [caras] [textura]
# Salida: out/3d/<prefijo>_00001_.glb (malla media, se reduce a estilo PS1 después en Blender).
import json, sys, time, urllib.request, uuid, os, glob

URL = "http://127.0.0.1:8188"
REMESH = os.environ.get("REMESH", "0") == "1"
LOWRES = os.environ.get("LOWRES", "0") == "1"
HERE = os.path.dirname(os.path.abspath(__file__))
BASE = os.environ.get("TRAJES3D", "D:/tmp/trajes3d")  # entradas y salidas de ComfyUI, nunca en Borrowed Days


def graph(image, prefix, seed=42, faces=40000, tex=1024, upsample=1536):
    g = {}
    def n(i, cls, **inp):
        g[str(i)] = {"class_type": cls, "inputs": inp}
    L = lambda i, s=0: [str(i), s]
    n(1, "LoadImage", image=image)
    n(2, "LoadBackgroundRemovalModel", bg_removal_name="birefnet.safetensors")
    n(3, "RemoveBackground", bg_removal_model=L(2), image=L(1))
    n(4, "ImageCropToMask", images=L(1), masks=L(3), width=1024, height=1024, pad_factor=1.0, grow_mask=0, background="#000000")
    n(5, "CLIPVisionLoader", clip_name="dino_v3_vit_l.safetensors")
    n(6, "Trellis2Conditioning", clip_vision_model=L(5), image=L(4))
    n(7, "UNETLoader", unet_name=os.environ.get("T2MODEL", "trellis_2_int8_convrot.safetensors"), weight_dtype="default")
    n(8, "VAELoader", vae_name="trellis_2_shape_vae_bf16.safetensors")
    n(9, "VAELoader", vae_name="trellis_2_texture_vae_bf16.safetensors")
    # etapa 1: estructura
    n(10, "CFGOverride", model=L(7), cfg=1.0, start_percent=0.667, end_percent=1.0)
    n(11, "RescaleCFG", model=L(10), multiplier=0.7)
    n(12, "ModelSamplingSD3", model=L(11), shift=5.0)
    n(13, "EmptyTrellis2LatentStructure", batch_size=1)
    n(14, "KSampler", model=L(12), positive=L(6, 0), negative=L(6, 1), latent_image=L(13), seed=seed + 14, steps=12, cfg=7.5, sampler_name="euler", scheduler="normal", denoise=1.0)
    n(15, "VaeDecodeStructureTrellis2", samples=L(14), vae=L(8), resolution="32")
    # etapa 2: forma
    n(16, "CFGOverride", model=L(7), cfg=1.0, start_percent=0.769, end_percent=1.0)
    n(17, "RescaleCFG", model=L(16), multiplier=0.5)
    n(18, "Trellis2ShapeStage", positive=L(6, 0), negative=L(6, 1), voxel=L(15))
    n(19, "KSampler", model=L(17), positive=L(18, 0), negative=L(18, 1), latent_image=L(18, 2), seed=seed, steps=20, cfg=7.5, sampler_name="euler", scheduler="normal", denoise=1.0)
    if LOWRES:
        # modo ligero (estilo PS1): sin la etapa de detalle 1536; forma y textura a 512 (3-4 veces más rápido)
        n(22, "VaeDecodeShapeTrellis", samples=L(19), vae=L(8))
        n(23, "Trellis2TextureStage", positive=L(18, 0), negative=L(18, 1), shape_latent=L(19))
    else:
        n(20, "Trellis2UpsampleStage", positive=L(18, 0), negative=L(18, 1), shape_latent=L(19), vae=L(8), target_resolution=upsample)
        n(21, "KSampler", model=L(17), positive=L(20, 0), negative=L(20, 1), latent_image=L(20, 2), seed=seed, steps=12, cfg=7.5, sampler_name="euler", scheduler="simple", denoise=1.0)
        n(22, "VaeDecodeShapeTrellis", samples=L(21), vae=L(8))
        # etapa 3: textura
        n(23, "Trellis2TextureStage", positive=L(20, 0), negative=L(20, 1), shape_latent=L(21))
    n(24, "KSampler", model=L(7), positive=L(23, 0), negative=L(23, 1), latent_image=L(23, 2), seed=seed + 1, steps=12, cfg=1.0, sampler_name="euler", scheduler="normal", denoise=1.0)
    n(25, "VaeDecodeTextureTrellis", samples=L(24), vae=L(9), shape_subdivides=L(22, 1))
    # malla media + textura
    n(26, "RemeshMesh", mesh=L(22), resolution=512, **({"sign_mode": "sdf", "sign_mode.qef": True, "sign_mode.manifold": False} if os.environ.get("SIGN", "sdf") == "sdf" else {"sign_mode": "udf", "sign_mode.qef": False, "sign_mode.drop_inverted_components": os.environ.get("DROPINV", "1") == "1", "sign_mode.drop_enclosed_components": False}), band=float(os.environ.get("BAND", "1.0")), project_back=0.0, fix_poles=False, smooth_iters=0, drop_small_components=0.01, precluster_max_verts=20000000)
    n(27, "DecimateMesh", mesh=L(26) if REMESH else L(22), target_face_count=faces, placement_mode="qem", **{"placement_mode.line_quadric_weight": 0.0, "placement_mode.feature_edge_quadric_weight": 0.0, "placement_mode.feature_edge_min_dihedral_deg": 30.0, "placement_mode.clamp_v_to_edge": True})
    n(28, "MeshSmoothNormals", mesh=L(27), crease_angle=180.0)
    n(29, "UnwrapMesh", mesh=L(28), segmenter="pec", resolution=tex, padding=2, weld_distance=0.0)
    n(30, "BakeTextureFromVoxel", mesh=L(29), voxel_colors=L(25), reference_mesh=L(22), texture_size=tex)
    n(31, "ApplyTextureToMesh", mesh=L(29), base_color=L(30, 0))
    n(32, "MeshToFile3D", mesh=L(31))
    n(33, "SaveGLB", mesh=L(32), filename_prefix="3d/" + prefix)
    n(34, "SaveImage", images=L(4), filename_prefix="3d/" + prefix + "_cond")
    return g


def run(image, prefix, seed=42, faces=40000, tex=1024):
    cid = uuid.uuid4().hex
    body = json.dumps({"prompt": graph(image, prefix, seed, faces, tex), "client_id": cid}).encode()
    req = urllib.request.Request(URL + "/prompt", body, {"Content-Type": "application/json"})
    try:
        pid = json.loads(urllib.request.urlopen(req).read())["prompt_id"]
    except urllib.error.HTTPError as e:
        raise SystemExit(e.read().decode())
    t = time.time()
    while True:
        time.sleep(3)
        h = json.loads(urllib.request.urlopen(f"{URL}/history/{pid}").read())
        if pid in h:
            st = h[pid].get("status", {})
            if st.get("status_str") == "error":
                for m in st.get("messages", []):
                    if m[0] == "execution_error":
                        raise SystemExit("ERROR: " + json.dumps(m[1])[:2000])
                raise SystemExit("ERROR desconocido")
            if st.get("completed"):
                break
    files = sorted(glob.glob(os.path.join(BASE, "out", "3d", prefix + "_*.glb")), key=os.path.getmtime)
    print("OK", files[-1] if files else "?", round(time.time() - t), "s")
    return files[-1] if files else None


if __name__ == "__main__":
    a = sys.argv
    run(a[1], a[2], int(a[3]) if len(a) > 3 else 42, int(a[4]) if len(a) > 4 else 40000, int(a[5]) if len(a) > 5 else 1024)
