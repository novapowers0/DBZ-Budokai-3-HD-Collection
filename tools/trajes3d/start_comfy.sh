#!/bin/sh
# Arranca ComfyUI local (solo accesible desde este PC) y espera a que responda.
# Usa como mucho 5 GB de la gráfica (12 GB): reserva 7 para otros proyectos (p. ej. Budokai 3 HD); COMFY_RESERVE=n lo cambia.
cd "/d/Proyectos IA/Borrowed Days/PSX_Pipeline/ComfyUI_windows_portable" || exit 1
if curl -s -m 2 http://127.0.0.1:8188/system_stats >/dev/null; then echo READY; exit 0; fi
nohup ./python_embeded/python.exe -s ComfyUI/main.py --listen 127.0.0.1 --port 8188 --disable-auto-launch --reserve-vram ${COMFY_RESERVE:-7} \
  --extra-model-paths-config "D:/Proyectos IA/Borrowed Days/PSX_Pipeline/models_extra/extra_model_paths.yaml" \
  --output-directory "D:/tmp/trajes3d/out" \
  --input-directory "D:/tmp/trajes3d/input" > /d/tmp/trajes3d/comfy.log 2>&1 &
for i in $(seq 1 150); do
  if curl -s -m 2 http://127.0.0.1:8188/system_stats >/dev/null; then echo READY; exit 0; fi
  sleep 2
done
echo FAIL; tail -20 /d/tmp/trajes3d/comfy.log; exit 1
