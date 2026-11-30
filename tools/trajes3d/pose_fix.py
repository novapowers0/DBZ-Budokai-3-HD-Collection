# Prepara el dibujo para animar: mismo personaje y estilo, brazos separados del cuerpo (pose A) y,
# si se pide, sin accesorios sueltos (mochila, bastón...), que se modelan aparte con física propia.
# Usa FLUX.2 klein 4B (Apache-2.0) en el ComfyUI local, modo edición (4 pasos).
# Uso: python pose_fix.py <entrada.png> <salida.png> [--strip "backpack,cane"] [--seed n]
#      python pose_fix.py <entrada.png> <salida.png> --extract "backpack"   (solo el accesorio, para modelarlo)
import argparse, glob, json, os, shutil, time, urllib.request
from PIL import Image

URL = "http://127.0.0.1:8188"
HERE = os.path.dirname(os.path.abspath(__file__))
BASE = os.environ.get("TRAJES3D", "D:/tmp/trajes3d")  # entradas y salidas de ComfyUI, nunca en Borrowed Days

APOSE = ("Redraw exactly the same character with the same face, hair, outfit, colors and art style. "
         "Change the pose: the character lifts both arms out to the sides, held straight and diagonal halfway between "
         "hanging down and horizontal (like an airplane gliding), palms facing down, far from the body, legs slightly apart, "
         "front view. Plain pure white background, full body, centered, no shadow, no text.")
EXTRACT = ("Show only the {item} from this character, alone, as a single isolated object, front view, same art style "
           "and colors, centered on a plain pure white background, no person, no text.")


def graph(img_name, prompt, prefix, seed, steps=4, pose_ref=None):
    g = {}
    def n(i, cls, **inp):
        g[str(i)] = {"class_type": cls, "inputs": inp}
    L = lambda i, s=0: [str(i), s]
    n(1, "UNETLoader", unet_name="flux-2-klein-4b-fp8.safetensors", weight_dtype="default")
    n(2, "CLIPLoader", clip_name="qwen_3_4b_fp8_mixed.safetensors", type="flux2", device="default")
    n(3, "VAELoader", vae_name="flux2-vae.safetensors")
    n(4, "LoadImage", image=img_name)
    n(5, "ImageScaleToTotalPixels", image=L(4), upscale_method="lanczos", megapixels=1.0, resolution_steps=16)
    n(6, "GetImageSize", image=L(5))
    n(7, "VAEEncode", pixels=L(5), vae=L(3))
    n(8, "CLIPTextEncode", clip=L(2), text=prompt)
    n(9, "CLIPTextEncode", clip=L(2), text="")
    n(10, "ReferenceLatent", conditioning=L(8), latent=L(7))
    n(11, "ReferenceLatent", conditioning=L(9), latent=L(7))
    if pose_ref:
        # segunda referencia: solo la postura (brazos separados) de un maniquí
        n(20, "LoadImage", image=pose_ref)
        n(21, "ImageScaleToTotalPixels", image=L(20), upscale_method="lanczos", megapixels=0.5, resolution_steps=16)
        n(22, "VAEEncode", pixels=L(21), vae=L(3))
        n(23, "ReferenceLatent", conditioning=L(10), latent=L(22))
        n(24, "ReferenceLatent", conditioning=L(11), latent=L(22))
    n(12, "CFGGuider", model=L(1), positive=L(10), negative=L(11), cfg=1.0)
    n(13, "KSamplerSelect", sampler_name="euler")
    n(14, "Flux2Scheduler", steps=steps, width=L(6, 0), height=L(6, 1))
    n(15, "EmptyFlux2LatentImage", width=L(6, 0), height=L(6, 1), batch_size=1)
    n(16, "RandomNoise", noise_seed=seed)
    n(17, "SamplerCustomAdvanced", noise=L(16), guider=L(12), sampler=L(13), sigmas=L(14), latent_image=L(15))
    n(18, "VAEDecode", samples=L(17, 0), vae=L(3))
    n(19, "SaveImage", images=L(18), filename_prefix="edit/" + prefix)
    if pose_ref:
        g["12"]["inputs"].update(positive=L(23), negative=L(24))
    return g


def _white(src, dst):
    # fondo blanco (los recortes con transparencia o fondo negro confunden a la edición)
    im = Image.open(src)
    if im.mode in ("RGBA", "LA", "P"):
        im = im.convert("RGBA")
        bg = Image.new("RGBA", im.size, (255, 255, 255, 255))
        bg.alpha_composite(im)
        im = bg
    im = im.convert("RGB")
    # lienzo ancho: sitio para los brazos abiertos (si no, la edición los corta en el borde)
    w, h = im.size
    W = max(w, int(h * 1.0))
    if W > w:
        c = Image.new("RGB", (W, h), (255, 255, 255)); c.paste(im, ((W - w) // 2, 0)); im = c
    im.save(dst)


POSE_PROMPT = ("Redraw the character from image 1 (same face, hair, outfit, colors and art style) in exactly the "
               "body pose of image 2: arms straight and spread diagonally away from the torso with a wide gap, "
               "hands open and empty, legs slightly apart, front view. Use image 2 only for the pose. ")


LEGS = (" Both legs apart, the feet about shoulder-width apart, with a clear gap of background between the legs"
        " all the way down to the feet.")


def run(src, dst, strip="", extract="", seed=11, pose_ref=None, legs=False, prompt=None):
    name = "edit_" + os.path.splitext(os.path.basename(dst))[0]
    tmp = os.path.join(BASE, "input", name + "_in.png")
    _white(src, tmp)
    if prompt:
        pass   # orden libre (trajes: rehacer la prenda sobre la maqueta)
    elif extract:
        prompt = EXTRACT.format(item=extract)
    else:
        prompt = (POSE_PROMPT + APOSE.split(". ", 1)[1]) if pose_ref else APOSE
        if legs:
            prompt += LEGS
        if strip:
            items = " and ".join(s.strip() for s in strip.split(",") if s.strip())
            prompt += f" Remove the {items} completely: the character does not wear or hold it; show the clothes and body behind it."
    body = json.dumps({"prompt": graph(os.path.basename(tmp), prompt, name, seed, pose_ref=pose_ref)}).encode()
    pid = json.loads(urllib.request.urlopen(urllib.request.Request(URL + "/prompt", body, {"Content-Type": "application/json"})).read())["prompt_id"]
    while True:
        time.sleep(1.0)
        h = json.loads(urllib.request.urlopen(f"{URL}/history/{pid}").read())
        if pid in h:
            st = h[pid]["status"]
            if st.get("status_str") == "error":
                raise SystemExit("ERROR " + json.dumps(st.get("messages"))[:1500])
            break
    f = sorted(glob.glob(os.path.join(BASE, "out", "edit", name + "_*.png")), key=os.path.getmtime)[-1]
    shutil.copy(f, dst)
    print("POSEFIX", dst)
    return dst


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("src"); ap.add_argument("dst")
    ap.add_argument("--strip", default=""); ap.add_argument("--extract", default="")
    ap.add_argument("--seed", type=int, default=11)
    ap.add_argument("--prompt", default=None, help="orden de edicion libre")
    ap.add_argument("--pose-ref", default=None, help="imagen en input/ con la postura deseada")
    o = ap.parse_args()
    run(o.src, o.dst, o.strip, o.extract, o.seed, o.pose_ref, prompt=o.prompt)
