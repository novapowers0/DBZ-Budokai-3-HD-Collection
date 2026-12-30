r"""Pruebas del juego en copias aisladas (D:\DBZ3HD\<copia>). Tu partida real no se toca.

Comandos (desde la carpeta del proyecto):
  python tools\pruebas.py prep du_test
  python tools\pruebas.py instantanea guardar du_test NOMBRE
  python tools\pruebas.py instantanea cargar du_test NOMBRE
  python tools\pruebas.py correr du_test menu
  python tools\pruebas.py correr du_test du_freezer_nuevo --par up=2 --par iter=20
  python tools\pruebas.py correr tag_test tag_swap --env DBZ3_TAG_SLOW=2
  python tools\pruebas.py correr du_test mi_prueba.toml --instantanea NOMBRE
  python tools\pruebas.py paralelo menu@du_test tag_swap@tag_test   (hasta 3 a la vez)
  python tools\pruebas.py paralelo "docs\14_frentes\escenarios_pruebas\final" --max 3   (carpeta de .toml, 3 ventanas)
  python tools\pruebas.py todo                      (bateria rapida en smoke_a/b/c, tabla PASS/FAIL)
  python tools\pruebas.py todo --solo menu,batalla --max 2
  python tools\pruebas.py biblioteca                (crea las instantaneas base y perfil_nuevo)

UNA SOLA PRUEBA (lo normal mientras trabajas; sin repetir lo que ya paso):
  python tools\pruebas.py correr COPIA ESCENARIO [--instantanea freezer_cap2]   (= "--una"; la cache salta si nada cambio)
  python tools\pruebas.py todo --solo batalla        (un escenario de la bateria en su copia smoke_*)
  Pon DBZ3_AGENTE=tu_id antes de lanzar: `python tools\pruebas.py gasto` cuenta las partidas de hoy por agente.
  Sin plaza libre espera durmiendo y dice por quien espera. `todo` (sin --forzar) reutiliza PASS de la cache; con --forzar
  mide todo de verdad (obligatorio una vez antes de entregar). Rapido por defecto: turbo en las familias validadas (FAMILIAS_RAPIDAS).
Escenarios: menu, batalla, campana, du_freezer_nuevo, du_continuar, tag_swap, o un .toml con:
  descripcion = "..."
  # obsoleto = "motivo"  (se conserva como referencia, el arnes no lo ejecuta)
  env = ["DBZ3_TAG_SLOW=3"]
  pasos = ["tecla Space 4000", "esperar_pantalla 5,7 30", "captura rueda", 'log "texto" 20']
DBZ3_TEST_CFG: "cvar=valor;cvar2=valor2" (--env o el env de un .toml) se escribe en el dbz3_user.toml de la copia
  ANTES de lanzar el juego (asi el ajuste llega de verdad) y se quita al acabar; la copia queda limpia.
Pasos: tecla TECLA [ms] (TECLA:400 = mantener 400 ms) | esperar ms | esperar_pantalla N[,M] [seg]
       captura NOMBRE | dump | write | log "regex" [seg]
Nunca borra: lo que reemplaza se mueve a D:\DBZ3HD\_instantaneas\_respaldo\.
Nunca cierra juegos ajenos: si una copia tiene un juego abierto, se para y avisa.
"""
import argparse
import ast
import inspect
import textwrap
import ctypes
import ctypes.wintypes as wt
import glob
import hashlib
import json
import math
import os
import queue
import re
import shlex
import shutil
import struct
import subprocess
import sys
import time
import threading
import tomllib
import zlib
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from datetime import datetime
from pathlib import Path

try:
    from PIL import Image
except ImportError:  # sin Pillow la captura se guarda como .bmp
    Image = None

R = Path(__file__).resolve().parent.parent          # carpeta del proyecto
BASE = Path(r"D:\DBZ3HD")                           # donde viven las copias
INST = BASE / "_instantaneas"
RESPALDO = INST / "_respaldo"
PRUEBAS = BASE / "_pruebas"                         # capturas y resultados de cada prueba
EXE = Path(os.environ.get("DBZ3_PRUEBAS_EXE") or R / "out" / "build" / "win-amd64-dual" / "dbz3.exe")
DLLS = R / "rexglue-sdk-0.10" / "out" / "win-amd64-baseline"
# VEL-08/VEL-02: compilar.py deja una copia estable del ultimo exe bueno; las pruebas la leen sin esperar a que otro compile
EXE_DUAL = R / "out" / "build" / "win-amd64-dual" / "dbz3.exe"
EXE_ULTIMO = Path(os.environ.get("DBZ3_EXE_ULTIMO", r"D:\Caches\dbz3_pruebas\exe_ultimo")) / "dbz3.exe"
EXES_CONGELADOS = Path(r"D:\Caches\dbz3_pruebas\exe_congelado")   # 20/11: E: es USB lento


def _estable():
    """True si las pruebas usan un exe que ninguna compilacion puede estar escribiendo (congelado, o copia 'ultimo')."""
    return EXE != EXE_DUAL or EXE_ULTIMO.is_file()
GBASE = 0x200000000
PANTALLA = GBASE + 0x824BA110                       # byte con el id de pantalla (4 titulo, 5 menu, 7 rueda...)
PANTALLA_EU = GBASE + 0x824BA100                    # I03: el dual-region desplaza el byte 0x10 en el xex EU
ESTRUCTAS = (0x8247A8E0, 0x824BA110)                # bloques de DU (antes en du_mem.py)
BLOQUE, RANURA = 4624, 22
PLAZAS = R / "studies 5" / "ENTREGAS" / "_juego"      # X0h: plaza1..TOPE_JUEGOS (mkdir atomico) = dbz3.exe a la vez
PLAZAS_HUERFANAS = Path(r"D:\_PARA_BORRAR_CLAUDE")
TOPE_JUEGOS = 3   # H5 24/10 (790 juegos en un dia): plaza1-2 con ventana, plaza3 oculta; con _compilando baja a 1
VENTANAS = 2
sys.path.insert(0, str(Path(__file__).resolve().parent))
import cola_pruebas as COLA                          # INFRA-21: cola unica con prioridad; DBZ3_PRUEBAS_COLA=0 la apaga
import pruebas_aislamiento as AISL                    # R16: transaccion del estado mutable, tambien en fallo/cache
PRIO = COLA.prio_de(None)                            # main() la fija por subcomando (todo=bateria, correr=suelta...)
if COLA.ACTIVA:
    TOPE_JUEGOS = VENTANAS = COLA.TOPE
try:   # excepcion de un dia (usuario 30/10): _juego_tope.txt = "TOPE VENTANAS" (p. ej. "10 8"); se aparta al acabar
    TOPE_JUEGOS, VENTANAS = (int(x) for x in (PLAZAS.parent / "_juego_tope.txt").read_text().split()[:2])
except (OSError, ValueError):
    pass
# INFRA-02: UN solo tope. Hilos de paralelo/todo = plazas (3 juegos como maximo, con o sin ventana); mas hilos solo hacian cola.
MAX_PARALELO = MAX_PARALELO_N1 = TOPE_JUEGOS
LANZANDO = BASE / "_lanzando"                       # candado entre procesos: contar juegos + lanzar es atomico
ERRORES = (r"access violation|UNHANDLED EXCEPTION|physical write fault"   # main.cpp:976, xmemory.cpp:547/628
           r"|std::terminate called")                                        # main.cpp (set_terminate)
PAPELERA = Path(r"D:\_PARA_BORRAR_CLAUDE") / "pruebas_respaldos"   # respaldos automaticos viejos (no se borran)
MAX_RESPALDOS = 5                                   # por copia: los 5 mas recientes se quedan en _respaldo
VERBOS = {"tecla", "esperar", "esperar_pantalla", "esperar_pelea", "captura", "dump", "write", "log", "b2_f4",
          "repetir", "hasta_log", "hasta_pantalla", "fin", "colocar", "clip", "posiciones", "fijar", "ventana", "instantanea"}   # RESTO-04: bucles, colocar, clip
BLOQUES_DSL = {"repetir", "hasta_log", "hasta_pantalla"}                    # abren un bloque que cierra "fin"

# Ajustes de la copia de prueba (sobrescriben dbz3_user.toml; el resto se conserva)
OVERRIDES = {
    "dbz3_skip_launcher": "true", "audio_mute": "true", "dbz3_mute": "true",
    "mnk_background_input": "true", "mnk_mode": "true", "dbz3_dim_unfocused": "false",
    "dbz3_update_check": "false", "fullscreen": "false", "dbz3_fullscreen_mode": '"windowed"',
    "dbz3_resolution_scale": "1", "dbz3_tag_team_enabled": "true",
    "dbz3_videos_hd": "false",                      # videos_hd lo enciende solo su escenario
    "dbz3_gpu_backend": '"d3d12"',                  # 1/11: videos_hd gpu=vulkan lo dejo en la copia y la captura interna (solo D3D12) fallaba en las demas pruebas
    "dbz3_texture_packs_on": "false",             # el pack HD no se prueba aqui y alarga la carga
    "dbz3_region": '"us"',                          # 30/10: una prueba EU dejaba la copia en EU y las siguientes fallaban (0/5); quien quiera EU lo pide
}

K32 = ctypes.WinDLL("kernel32", use_last_error=True)
K32.OpenProcess.argtypes = [wt.DWORD, wt.BOOL, wt.DWORD]
K32.OpenProcess.restype = ctypes.c_void_p
K32.WaitForSingleObject.argtypes = [ctypes.c_void_p, wt.DWORD]
K32.WaitForSingleObject.restype = wt.DWORD
K32.CloseHandle.argtypes = [ctypes.c_void_p]
K32.GetProcessTimes.argtypes = [ctypes.c_void_p, ctypes.POINTER(wt.FILETIME), ctypes.POINTER(wt.FILETIME),
                                ctypes.POINTER(wt.FILETIME), ctypes.POINTER(wt.FILETIME)]
K32.QueryFullProcessImageNameW.argtypes = [ctypes.c_void_p, wt.DWORD, wt.LPWSTR, ctypes.POINTER(wt.DWORD)]
K32.QueryFullProcessImageNameW.restype = wt.BOOL


U32 = ctypes.WinDLL("user32", use_last_error=True)
_ENUM = ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)


def _ocultar_ventanas(proc):
    """X0g: oculta (SW_HIDE) las ventanas del juego mientras viva; el juego sigue pintando (sin Present, sin audio)."""
    def cb(h, _):
        pid = wt.DWORD()
        U32.GetWindowThreadProcessId(h, ctypes.byref(pid))
        if pid.value == proc.pid and U32.IsWindowVisible(h):
            U32.ShowWindow(h, 0)
        return True
    fn = _ENUM(cb)
    while proc.poll() is None:
        U32.EnumWindows(fn, 0)
        time.sleep(0.5)


class _RECT(ctypes.Structure):
    _fields_ = [("left", wt.LONG), ("top", wt.LONG), ("right", wt.LONG), ("bottom", wt.LONG)]


# DS164: entrada REAL (WM_KEYDOWN / mouse_event) para la camara libre. Las teclas inyectadas por
# dbz3_input.req llegan al mando emulado, pero no a ImGui (la camara libre lee WASD/QE/raton por ImGui):
# para probar el camino del jugador hay que mandar eventos de ventana de verdad.
U32.GetClientRect.argtypes = [wt.HWND, ctypes.POINTER(_RECT)]
U32.GetClientRect.restype = wt.BOOL
U32.ClientToScreen.argtypes = [wt.HWND, ctypes.POINTER(wt.POINT)]
U32.ClientToScreen.restype = wt.BOOL
U32.SetForegroundWindow.argtypes = [wt.HWND]
U32.SetForegroundWindow.restype = wt.BOOL
U32.SetCursorPos.argtypes = [ctypes.c_int, ctypes.c_int]
U32.SetCursorPos.restype = wt.BOOL
U32.mouse_event.argtypes = [ctypes.c_uint, ctypes.c_uint, ctypes.c_uint, ctypes.c_uint, ctypes.c_size_t]
U32.mouse_event.restype = None
U32.PostMessageW.argtypes = [wt.HWND, wt.UINT, wt.WPARAM, wt.LPARAM]
U32.PostMessageW.restype = wt.BOOL

_VK = {"Return": 0x0D, "Space": 0x20, "Escape": 0x1B, "Tab": 0x09, "Backspace": 0x08,
       "Up": 0x26, "Down": 0x28, "Left": 0x25, "Right": 0x27, "PageUp": 0x21, "PageDown": 0x22,
       "A": 0x41, "B": 0x42, "C": 0x43, "D": 0x44, "E": 0x45, "F": 0x46, "Q": 0x51, "R": 0x52,
       "S": 0x53, "W": 0x57, "Z": 0x5A, "F1": 0x70, "F4": 0x73}


def _hwnd_juego(pid):
    """Ventana grande y visible del proceso (la del juego), o 0."""
    hits = []

    def cb(h, _):
        p = wt.DWORD()
        U32.GetWindowThreadProcessId(h, ctypes.byref(p))
        if p.value == pid and U32.IsWindowVisible(h):
            r = _RECT()
            U32.GetClientRect(h, ctypes.byref(r))
            if r.right - r.left > 320 and r.bottom - r.top > 240:
                hits.append(((r.right - r.left) * (r.bottom - r.top), h))
        return True

    fn = _ENUM(cb)
    U32.EnumWindows(fn, 0)
    return max(hits)[1] if hits else 0


class _MONINFO(ctypes.Structure):
    _fields_ = [("cbSize", wt.DWORD), ("rcMonitor", _RECT), ("rcWork", _RECT), ("dwFlags", wt.DWORD)]


def _pantalla_secundaria():
    """Zona de trabajo (left, top, right, bottom) del primer monitor que NO es el principal, o None."""
    zonas = []
    fn_t = ctypes.WINFUNCTYPE(wt.BOOL, wt.HMONITOR, wt.HDC, ctypes.POINTER(_RECT), wt.LPARAM)

    def cb(hm, _hdc, _r, _l):
        mi = _MONINFO()
        mi.cbSize = ctypes.sizeof(_MONINFO)
        if U32.GetMonitorInfoW(hm, ctypes.byref(mi)) and not (mi.dwFlags & 1):   # 1 = MONITORINFOF_PRIMARY
            r = mi.rcWork
            zonas.append((r.left, r.top, r.right, r.bottom))
        return True
    U32.EnumDisplayMonitors(None, None, fn_t(cb), 0)
    return zonas[0] if zonas else None


def _a_pantalla_secundaria(proc, n=0):
    """27/10 (peticion del usuario): las ventanas de prueba van a la pantalla secundaria (la de la izquierda), sin
    robar el foco, para no molestar en la que trabaja. n escalona varias ventanas. Sin segunda pantalla no hace nada."""
    zona = _pantalla_secundaria()
    if not zona:
        return
    t = time.time()
    while proc.poll() is None and time.time() - t < 90:
        h = _hwnd_juego(proc.pid)
        if h:
            U32.SetWindowPos(h, None, zona[0] + 40 * n, zona[1] + 30 * n, 0, 0, 0x0001 | 0x0004 | 0x0010)  # NOSIZE|NOZORDER|NOACTIVATE
            return
        time.sleep(0.5)


class Fallo(Exception):
    pass


def ts():
    return datetime.now().strftime("%Y%m%d-%H%M%S")


def _hash_archivo(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1024 * 1024), b""):
            h.update(b)
    return h.hexdigest()


def _lento():
    """INFRA-11: DBZ3_PRUEBAS_PREPARAR_LENTO=1 rehace todo en cada partida (sin huellas en disco ni sellos)."""
    return os.environ.get("DBZ3_PRUEBAS_PREPARAR_LENTO") == "1"


def _memo_disco(clave, firma, calcular):
    """INFRA-11: resultado de calcular() guardado entre procesos en _pruebas/_cache/_huellas.json, valido mientras
    la firma (tamanos y fechas de los archivos de entrada) no cambie. Ante cualquier duda se recalcula."""
    if _lento():
        return calcular()
    ruta = PRUEBAS / "_cache" / "_huellas.json"
    try:
        memo = json.loads(ruta.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        memo = {}
    if isinstance(memo.get(clave), list) and memo[clave][0] == firma:
        return memo[clave][1]
    valor = calcular()
    memo[clave] = [firma, valor]
    try:
        ruta.parent.mkdir(parents=True, exist_ok=True)
        tmp = ruta.with_name(f"{ruta.name}.{os.getpid()}.{threading.get_ident()}.tmp")
        tmp.write_text(json.dumps(memo, sort_keys=True), encoding="utf-8")
        os.replace(tmp, ruta)                       # dos procesos a la vez: gana uno; el otro solo recalcula otra vez
    except OSError:
        pass
    return valor


def _firma_stat(*rutas, todo=False):
    """INFRA-11: (ruta, tamano, fecha) de cada archivo de las carpetas/archivos dados, sin leer contenido.
    todo=False salta __pycache__ (Python lo reescribe al importar; no cambia lo que hacen los scripts)."""
    filas = []

    def carpeta(d):          # scandir: en Windows tamano y fecha vienen del listado, sin un stat por archivo
        try:
            entradas = sorted(os.scandir(d), key=lambda e: e.name)
        except OSError:
            filas.append(f"{d}|ilegible")
            return
        for e in entradas:
            if e.is_dir() and not e.is_symlink():   # como rglob: entra en uniones, no en enlaces simbolicos
                if todo or e.name != "__pycache__":
                    carpeta(e.path)
            elif e.is_file():
                st = e.stat()
                filas.append(f"{e.path}|{st.st_size}|{st.st_mtime_ns}")
    for r in map(str, rutas):
        if os.path.isdir(r):
            carpeta(r)
        elif os.path.isfile(r):
            st = os.stat(r)
            filas.append(f"{r}|{st.st_size}|{st.st_mtime_ns}")
        else:
            filas.append(f"{r}|no")
    return hashlib.sha256("\n".join(filas).encode("utf-8", "surrogateescape")).hexdigest()


def _hash_archivo_memo(path):
    st = Path(path).stat()
    return _memo_disco("archivo:" + str(Path(path).resolve()), f"{st.st_size}|{st.st_mtime_ns}", lambda: _hash_archivo(path))


_ARBOLES_HASH = {}


def _huella_arbol(path):
    """INFRA-11: la huella de abajo se guarda entre partidas (cada partida es un proceso nuevo) mientras ningun archivo
    del arbol cambie de nombre, tamano o fecha (la misma condicion que ya usaba la memoria de una tanda)."""
    root = Path(path)
    if _lento() or not root.is_dir():
        return _huella_arbol_calculo(path)
    return _memo_disco("arbol:" + str(root.resolve()), _firma_stat(root, todo=True), lambda: _huella_arbol_calculo(path))


def _huella_arbol_calculo(path):
    """Hash del contenido completo; memoizado por mtimes para no releer mods entre escenarios de una misma tanda."""
    root = Path(path)
    if not root.is_dir():
        return "sin-carpeta"
    archivos = []
    firma = []
    for f in sorted(p for p in root.rglob("*") if p.is_file()):
        st = f.stat()
        rel = f.relative_to(root).as_posix()
        archivos.append((f, rel))
        firma.append((rel, st.st_size, st.st_mtime_ns))
    memo = (str(root.resolve()), tuple(firma))
    if memo in _ARBOLES_HASH:
        return _ARBOLES_HASH[memo]
    h = hashlib.sha256()
    for f, rel in archivos:
        h.update(rel.encode("utf-8", "surrogateescape") + b"\0")
        h.update(bytes.fromhex(_hash_archivo(f)))
    result = h.hexdigest()
    _ARBOLES_HASH[memo] = result
    return result


def _huella_arnes(escenario):
    """INFRA-11/R16: memo mientras no cambien el ejecutor ni su aislamiento."""
    ruta = Path(__file__).resolve()
    st = ruta.stat()
    aux = Path(AISL.__file__).stat()
    return _memo_disco(f"arnes:{ruta}:{escenario}", f"{st.st_size}|{st.st_mtime_ns}|{aux.st_size}|{aux.st_mtime_ns}",
                        lambda: _huella_arnes_calculo(escenario))


def _huella_arnes_calculo(escenario):
    """testopt: hash del arnes sin los escenarios ajenos. Si otro agente anade o cambia OTRO escenario de este fichero, la
    cache de este sigue valida; cambia con el codigo comun (Juego, ayudantes) y con el escenario usado y lo que llama."""
    import ast
    ruta = Path(__file__).resolve()
    if Path(escenario).suffix.lower() == ".toml" or str(escenario) == "escena":    # .toml / escena: salto generico -> fichero entero
        return hashlib.sha256((_hash_archivo(ruta) + _hash_archivo(Path(AISL.__file__))).encode()).hexdigest()
    try:
        tree = ast.parse(ruta.read_text(encoding="utf-8"))
    except (OSError, SyntaxError):
        return hashlib.sha256((_hash_archivo(ruta) + _hash_archivo(Path(AISL.__file__))).encode()).hexdigest()

    def es_esc(n):
        return isinstance(n, ast.FunctionDef) and [a.arg for a in n.args.args] == ["j", "par"]

    def tgt(n):   # clave si n es ESCENARIOS["x"] = ... ; "*" si es ESCENARIOS = {...}
        t = n.targets[0] if isinstance(n, ast.Assign) and len(n.targets) == 1 else None
        if isinstance(t, ast.Subscript) and isinstance(t.value, ast.Name) and t.value.id == "ESCENARIOS":
            return t.slice.value if isinstance(t.slice, ast.Constant) else "?"
        return "*" if isinstance(t, ast.Name) and t.id == "ESCENARIOS" else None

    nombres = {n.name: n for n in tree.body if es_esc(n)}
    comunes, entrada = [], []
    for n in tree.body:
        k = tgt(n)
        if k == "*" and isinstance(n.value, ast.Dict):
            entrada += [(kk, vv) for kk, vv in zip(n.value.keys, n.value.values)
                        if isinstance(kk, ast.Constant) and kk.value == str(escenario)]
        elif k is not None:
            if k == str(escenario):
                entrada.append((None, n.value))
        elif not es_esc(n):
            comunes.append(n)
    vistos, pend = set(), [v for _, v in entrada] + comunes
    while pend:
        for x in ast.walk(pend.pop()):
            if isinstance(x, ast.Name) and x.id in nombres and x.id not in vistos:
                vistos.add(x.id)
                pend.append(nombres[x.id])
    h = hashlib.sha256(bytes.fromhex(_hash_archivo(Path(AISL.__file__))))
    for n in comunes + [nombres[v] for v in sorted(vistos)] + [v for _, v in entrada]:
        h.update(ast.dump(n).encode())
    return h.hexdigest()


def _cache_key(dest, escenario, par, env, instantanea):
    """Clave por binarios reales, escenario/configuración, instantánea y estado de mods."""
    archivos = [Path(dest) / "dbz3.exe"]
    archivos += [Path(dest) / n for n in ("rexruntime.dll", "rexgpu-xenos.dll", "amd_fidelityfx_dx12.dll")]
    binarios = {p.name: _hash_archivo_memo(p) for p in archivos if p.is_file()}
    ruta = Path(escenario)
    escenario_hash = _hash_archivo(ruta) if ruta.is_file() else "integrado:" + str(escenario)
    snap = INST / instantanea / "user_data" if instantanea else Path(dest) / "user_data"
    datos = {
        "binarios": binarios,
        "arnes_sha256": _huella_arnes(escenario),
        "escenario": str(escenario),
        "escenario_sha256": escenario_hash,
        "parametros": par or {},
        "entorno": dict(sorted(env.items())),
        "test_cfg": env.get("DBZ3_TEST_CFG", os.environ.get("DBZ3_TEST_CFG", "")),
        "instantanea": instantanea or "estado-copia",
        "user_data": _huella_arbol(snap),
        # VEL r23: mods/ (cientos de MB) por nombre, tamano y fecha; leer su contenido costaba 18-262 s cuando cambiaba
        "mods": hashlib.sha256(_firma_stat(Path(dest) / "mods", todo=True).encode("utf-8", "replace")).hexdigest(),
        "ajustes": _hash_archivo(Path(dest) / "dbz3_user.toml") if (Path(dest) / "dbz3_user.toml").is_file() else "sin-ajustes",
        "otros_guardados": {n: _huella_arbol(Path(dest) / n) for n in sorted(AISL.CARPETAS - {"mods", "user_data"})},
    }
    return hashlib.sha256(json.dumps(datos, ensure_ascii=False, sort_keys=True, separators=(",", ":")).encode("utf-8")).hexdigest()


def _archivo_cache(clave):
    return PRUEBAS / "_cache" / (clave + ".json")


def _leer_cache(clave):
    p = _archivo_cache(clave)
    try:
        d = json.loads(p.read_text(encoding="utf-8"))
        run = Path(d["run"])
        pngs = [p for p in run.glob("*.png") if p.name != "zz_sin_captura.png"]
        if (d.get("ok") is True and (run / "dbz3.log").is_file() and (run / "escenario.toml").is_file()
                and pngs):
            return d
    except (OSError, ValueError, KeyError, TypeError):
        pass
    return None


def _guardar_cache(clave, resultado, turbo_solicitado, turbo_real):
    if not resultado.get("ok"):
        return
    p = _archivo_cache(clave)
    p.parent.mkdir(parents=True, exist_ok=True)
    d = {"ok": True, "hash": clave, "run": str(resultado["run"]), "dur": resultado.get("dur", 0),
         "menu": resultado.get("menu"), "t_escena": resultado.get("t_escena"), "t_fin": resultado.get("t_fin"),
         "turbo_solicitado": turbo_solicitado, "turbo_real": turbo_real, "guardado": datetime.now().isoformat()}
    tmp = p.with_name(p.name + f".{os.getpid()}.{threading.get_ident()}.tmp")
    tmp.write_text(json.dumps(d, ensure_ascii=False, sort_keys=True, indent=2) + "\n", encoding="utf-8")
    os.replace(tmp, p)


def _escenario_toml(run, escenario, desc, par, env, instantanea):
    src = Path(escenario)
    run = Path(run)
    run.mkdir(parents=True, exist_ok=True)
    dst = run / "escenario.toml"
    if src.is_file():
        shutil.copy2(src, dst)
        (Path(run) / "ejecucion.json").write_text(json.dumps(
            {"descripcion": desc, "parametros": par or {}, "entorno": env, "instantanea": instantanea},
            ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    else:
        # Es un TOML de auditoría (la familia integrada no tiene pasos DSL serializables).
        lineas = ["# Registro reproducible de la prueba integrada", f"escenario = {json.dumps(str(escenario), ensure_ascii=False)}",
                  f"descripcion = {json.dumps(str(desc), ensure_ascii=False)}",
                  f"parametros_json = {json.dumps(json.dumps(par or {}, ensure_ascii=False, sort_keys=True), ensure_ascii=False)}",
                  f"entorno_json = {json.dumps(json.dumps(env, ensure_ascii=False, sort_keys=True), ensure_ascii=False)}",
                  f"instantanea = {json.dumps(instantanea or '', ensure_ascii=False)}"]
        dst.write_text("\n".join(lineas) + "\n", encoding="utf-8")
    return dst


def _png_chunk(tipo, data):
    return struct.pack(">I", len(data)) + tipo + data + struct.pack(">I", zlib.crc32(tipo + data) & 0xFFFFFFFF)


def _png_sin_captura(path, motivo):
    """PNG de aviso claro cuando el proceso ya murió antes de permitir una captura real."""
    path = Path(path)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + _png_chunk(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 2, 0, 0, 0)) +
                     _png_chunk(b"tEXt", b"Description\0SIN CAPTURA: " + motivo.encode("utf-8", "replace")) +
                     _png_chunk(b"IDAT", zlib.compress(b"\0\x50\x50\x50")) + _png_chunk(b"IEND", b""))
    path.with_suffix(".txt").write_text("No se pudo capturar una pantalla del juego. Motivo: " + motivo + "\n", encoding="utf-8")


def _hay_png_real(run):
    return any(p.suffix.lower() == ".png" and p.name != "zz_sin_captura.png" for p in Path(run).glob("*.png"))


def _evidencia_png(j, exito, motivo):
    if _hay_png_real(j.run):
        return True
    if j.vivo():
        try:
            j.captura("zz_final" if exito else "zz_fallo")
        except Exception:
            pass
    if _hay_png_real(j.run):
        return True
    _png_sin_captura(j.run / "zz_sin_captura.png", motivo or "no hubo respuesta del juego")
    return False


def _kv(x):
    k, sep, v = x.partition("=")
    if not sep:
        raise SystemExit(f"se esperaba CLAVE=VALOR, recibido: {x}")
    return k.strip(), v


# La arena de memoria del juego no siempre cae en la misma direccion (log: "Guest memory arena mapped: virtual base
# 0x...", antes siempre 0x200000000 = GBASE). DESPL = base real - GBASE; lo fija Juego.base_real() al arrancar.
DESPL = 0


def leer(h, addr, n):
    if not h:
        return None
    buf = ctypes.create_string_buffer(n)
    got = ctypes.c_size_t()
    if not K32.ReadProcessMemory(ctypes.c_void_p(h), ctypes.c_void_p(addr + DESPL), buf, n, ctypes.byref(got)):
        return None
    return buf.raw[:got.value]


def cerrar_pid(pid, espera=10):
    """Cierre amable (como CloseMainWindow); si no sale en 'espera' s, se mata."""
    subprocess.run(["taskkill", "/PID", str(pid)], capture_output=True, creationflags=subprocess.CREATE_NO_WINDOW)
    h = K32.OpenProcess(0x00100000, False, pid)     # SYNCHRONIZE
    if not h:
        return
    try:
        if K32.WaitForSingleObject(ctypes.c_void_p(h), int(espera * 1000)) == 0x102:   # WAIT_TIMEOUT
            subprocess.run(["taskkill", "/PID", str(pid), "/F"], capture_output=True, creationflags=subprocess.CREATE_NO_WINDOW)
            K32.WaitForSingleObject(ctypes.c_void_p(h), 5000)
    finally:
        K32.CloseHandle(ctypes.c_void_p(h))


def pids_de_copia(dest):
    """Solo los dbz3.exe que corren desde esa copia (nunca los de otra copia)."""
    ps = ("Get-CimInstance Win32_Process -Filter \"Name='dbz3.exe'\" | "
          "ForEach-Object { '{0}|{1}' -f $_.ProcessId, $_.ExecutablePath }")
    # errors="replace" obligatorio: con -X utf8 (modo del tablero) la salida del hijo se decodifica como UTF-8 y
    # cualquier acento de una consola en espanol mataba el hilo lector -> stdout None.
    out = subprocess.run(["powershell", "-NoProfile", "-Command", ps], capture_output=True, creationflags=subprocess.CREATE_NO_WINDOW, text=True,
                         errors="replace").stdout or ""
    pref = str(dest).rstrip("\\").lower() + "\\"
    pids = []
    for linea in out.splitlines():
        pid, sep, ruta = linea.partition("|")
        if sep and ruta.strip().lower().startswith(pref):
            pids.append(int(pid))
    return pids


def _vivo(pid, marca_tiempo=None):
    h = K32.OpenProcess(0x1000 | 0x0400, False, pid)            # QUERY_LIMITED_INFORMATION | QUERY_INFORMATION
    if not h:
        return False
    try:
        code = wt.DWORD()
        if not K32.GetExitCodeProcess(h, ctypes.byref(code)) or code.value != 259:
            return False
        nombre = ctypes.create_unicode_buffer(32768)
        largo = wt.DWORD(len(nombre))
        if not K32.QueryFullProcessImageNameW(h, 0, nombre, ctypes.byref(largo)):
            return False
        if Path(nombre.value).stem.lower() not in ("python", "pythonw"):
            return False  # PID reciclado por otro proceso (p. ej. SearchFilterHost) != dueño de la reserva
        if marca_tiempo:
            m = re.search(r"\d{8}-\d{6}", marca_tiempo)
            if m:
                creada = wt.FILETIME()
                salida, kernel, user = wt.FILETIME(), wt.FILETIME(), wt.FILETIME()
                if K32.GetProcessTimes(h, ctypes.byref(creada), ctypes.byref(salida), ctypes.byref(kernel), ctypes.byref(user)):
                    ft = (creada.dwHighDateTime << 32) | creada.dwLowDateTime
                    inicio = ft / 10_000_000 - 11_644_473_600
                    if inicio > datetime.strptime(m.group(), "%Y%m%d-%H%M%S").timestamp() + 2:
                        return False  # el proceso Python apareció después de la plaza: el PID ya fue reutilizado
        return True
    finally:
        K32.CloseHandle(h)


@contextmanager
def copia_en_uso(dest):
    """Una prueba por copia a la vez, de principio a fin. comprobar_libre mira antes de la cola: dos agentes con la
    misma copia esperaban turno y abrian los dos (teclas y ficheros pisados, tag_swap en FAIL, 2026-10-15)."""
    lock, t0 = BASE / f"_en_uso_{dest.name}", time.time()
    aviso = 0.0
    while True:
        try:
            lock.mkdir()
            try:
                (lock / "pid").write_text(f"{os.getpid()} {ts()}")
            except FileNotFoundError:                   # INFRA-21: otro lo aparto en ese instante: otra vuelta
                continue
            break
        except FileExistsError:
            try:
                owner = (lock / "pid").read_text(encoding="utf-8").split()
                pid = int(owner[0])
                marca = owner[1] if len(owner) > 1 else ""
            except (OSError, ValueError, IndexError):   # INFRA-21: pid aun vacio (el otro acaba de hacer mkdir)
                pid = 0
                marca = ""
            try:
                viejo = not _vivo(pid, marca) if pid else time.time() - lock.stat().st_mtime > 60
            except OSError:                             # INFRA-21: el dueno lo solto entre medias: reintentar ya
                continue
            if viejo:                                           # de una prueba que murio: se aparta, no se borra
                try:
                    RESPALDO.mkdir(parents=True, exist_ok=True)
                    lock.rename(RESPALDO / f"_en_uso_viejo_{dest.name}_{ts()}_{os.getpid()}")
                except OSError:
                    pass
                continue
            if time.time() - t0 > 3600:
                raise SystemExit(f"una hora esperando la copia {dest.name} (la usa el proceso {pid})")
            if time.time() - aviso > 30:
                aviso = time.time()
                print(f"  esperando la copia {dest.name}: la usa el proceso {pid} ({marca}); {time.time() - t0:.0f} s", flush=True)
            time.sleep(5)
    try:
        yield
    finally:
        try:   # INFRA-21: si otro lo aparto por viejo, no tapar el resultado de la prueba con WinError 2
            (lock / "pid").unlink(missing_ok=True)
            lock.rmdir()
        except OSError:
            pass


def comprobar_libre(dest):
    """No cierra juegos ajenos: si la copia esta en uso (otra prueba o agente), se para y avisa."""
    pids = pids_de_copia(dest)
    if pids:
        raise SystemExit(f"la copia {dest.name} tiene un juego abierto (pid {pids}). No lo cierro: "
                         "espera a que termine o cierralo tu, y repite.")


def mover(src, dst):
    """Lo reemplazado no se borra: se mueve a _respaldo."""
    RESPALDO.mkdir(parents=True, exist_ok=True)
    shutil.move(str(src), str(dst))
    print(f"  movido a respaldo: {dst}", flush=True)


_TL = threading.local()


def _previo(clave, seg):
    """VEL-02: apunta los segundos de un tramo previo al juego (preparar, huella, cola, compilacion...) de la prueba en curso."""
    d = getattr(_TL, "prev", None)
    if d is None:
        d = _TL.prev = {}
    d[clave] = round(d.get(clave, 0) + seg, 2)


def _guardar_previo(run):
    """VEL-02: previo.json en la carpeta de la prueba + una linea en pantalla."""
    d = getattr(_TL, "prev", None) or {}
    try:
        (Path(run) / "previo.json").write_text(json.dumps(d, indent=1) + chr(10), encoding="utf-8")
        print("   previo (s): " + ", ".join(f"{k.replace('_s', '')}={v}" for k, v in d.items()), flush=True)
    except OSError:
        pass
   # X1: (ancho, alto) de la ventana de la partida (--par ventana=2560x1080), por hilo: dos corridas en paralelo no se pisan


def dormir(s):
    """X0h: espera en RELOJ DE JUEGO. Con turbo xN el guest corre N veces mas rapido: las esperas de los escenarios
    (animaciones, fundidos, menus) se dividen por la velocidad real medida del juego de ESTE hilo (fps del log / 60,
    tope N). Sin juego o a x1 es time.sleep normal. Esperas medidas con time.time() siguen en time.sleep."""
    j = getattr(_TL, "j", None)
    k = j.factor() if j is not None else 1.0
    time.sleep(max(min(s, 0.05), s / k))                 # INFRA-02: k < 1 (PC cargado) alarga la espera



def _ventana():
    return getattr(_TL, "v", None)


def _claves_test(ruta):
    """Claves del dbz3_user.toml que puso DBZ3_TEST_CFG en la corrida anterior (sello junto al toml)."""
    try:
        return [l.strip() for l in (ruta.parent / "dbz3_user.test_keys").read_text(encoding="utf-8").splitlines()
                if l.strip()]
    except OSError:
        return []


def escribir_toml(ruta, cfg=None):
    """Escribe el dbz3_user.toml de la copia y mete el DBZ3_TEST_CFG (y DBZ3_TEST_CFG_<copia>) como cvars.
    dsB3: cfg explicito = el de la corrida (--env DBZ3_TEST_CFG=... y el 'env' de un .toml), para que el ajuste
    llegue al juego y no solo a la consola; None = DBZ3_TEST_CFG del entorno. Las claves que puso una prueba
    anterior y ya no se piden se quitan: al acabar (cfg="") la copia queda limpia."""
    ruta = Path(ruta)
    cfg = os.environ.get("DBZ3_TEST_CFG", "") if cfg is None else cfg
    de_test = dict(_kv(x) for x in (cfg + ";" + os.environ.get("DBZ3_TEST_CFG_" + ruta.parent.name, "")).split(";") if x)
    ov = dict(OVERRIDES, dbz3_game_dir=f"'{R}'")
    ov.update(de_test)          # X1: p. ej. "dbz3_relight=2;present_effect=\"fsr3\""
    if _ventana():
        ov.update(window_width=str(_ventana()[0]), window_height=str(_ventana()[1]))
    previas = set(_claves_test(ruta)) - set(de_test) - set(OVERRIDES)
    lineas = ruta.read_text(encoding="utf-8", errors="surrogateescape").splitlines() if ruta.exists() else []
    out, vistos = [], set()
    for l in lineas:
        m = re.match(r"\s*([A-Za-z0-9_\-]+)\s*=", l)
        if m and m.group(1) in ("window_width", "window_height") and not _ventana():
            continue                      # el tamano forzado vale solo para esa corrida (X1)
        if m and m.group(1) in previas:
            continue                      # cvar de un DBZ3_TEST_CFG anterior que esta corrida ya no pide
        if m and m.group(1) in ov:
            out.append(f"{m.group(1)} = {ov[m.group(1)]}")
            vistos.add(m.group(1))
        else:
            out.append(l)
    out += [f"{k} = {v}" for k, v in ov.items() if k not in vistos]
    ruta.write_text("\n".join(out) + "\n", encoding="utf-8", errors="surrogateescape")
    sello = ruta.parent / "dbz3_user.test_keys"
    if de_test:
        sello.write_text("\n".join(sorted(de_test)) + "\n", encoding="utf-8")
    else:
        try:
            sello.unlink()
        except OSError:
            pass


def _copiar_recurso(src, dst):
    """No reescribir recursos identicos que otra vista puede tener abiertos en Windows."""
    src, dst = Path(src), Path(dst)
    if dst.is_file() and src.stat().st_size == dst.stat().st_size:
        if src.stat().st_mtime_ns == dst.stat().st_mtime_ns:   # VEL-03: copy2 conserva la fecha; igual tamano y fecha = sin cambios
            return str(dst)
        if _hash_archivo(src) == _hash_archivo(dst):
            return str(dst)
    return shutil.copy2(src, dst)


def preparar(dest, desde=None, exe=EXE, cfg=None, campos=True, roster=True):
    """Crea o refresca la copia: exe y DLL canonicas nuevas, toml de pruebas, controles limpios."""
    fin = time.monotonic() + 600   # SPRINT 12/11: mientras se compila el exe no existe o esta a medias; se espera en vez de fallar
    t_w = time.monotonic()
    if exe == EXE_DUAL and EXE_ULTIMO.is_file():
        exe = EXE_ULTIMO       # VEL-08: nunca el dual (puede estar linkandose); el ultimo exe bueno es estable
    if exe != EXE_DUAL:
        fin = 0                # exe congelado o elegido a mano: no lo toca ninguna compilacion
    while (PLAZAS.with_name("_compilando").exists() or not exe.exists()) and time.monotonic() < fin:
        time.sleep(2)
    _previo("espera_compilando_s", time.monotonic() - t_w)   # VEL-02
    if not exe.exists():
        raise SystemExit(f"no existe el exe {exe}: compila primero")
    comprobar_libre(dest)
    if not (dest / "dbz3.exe").exists():
        src = Path(desde) if desde else BASE / "du_test"
        if not src.exists():
            raise SystemExit(f"no existe la copia origen {src}")
        print(f"  copiando {src} -> {dest} (sin logs ni shader_cache)", flush=True)
        # /R:1 /W:1: si el origen tiene un juego abierto, robocopy reintentaba un archivo bloqueado 1 millon de
        # veces cada 30 s (visto 2026-10-15: smoke_b, smoke_c y hub_test colgados copiando de du_test)
        r = subprocess.run(["robocopy", str(src), str(dest), "/E", "/XJ", "/R:1", "/W:1", "/XD", str(src / "logs"),
                            str(src / "shader_cache"), "/NDL", "/NJH", "/NJS", "/NP"],
                           capture_output=True, text=True, errors="replace")
        if r.returncode >= 8:
            fallidos = [l.strip() for l in (r.stdout or "").splitlines() if "ERROR" in l][:5]
            print(f"  aviso: robocopy codigo {r.returncode}, archivos en uso sin copiar (el exe, las DLL y el toml "
                  f"se ponen igual): {fallidos}", flush=True)
    (dest / "logs").mkdir(exist_ok=True)
    shutil.copytree(R / "res" / "heroe", dest / "res" / "heroe", dirs_exist_ok=True,
                    copy_function=_copiar_recurso)   # conservar recursos identicos abiertos por otra vista
    # INFRA-11: scripts del juego, campos_iw y roster_build (~2 s) se saltan si nada de lo que leen ni lo que dejaron en la
    # copia cambio desde la ultima preparacion buena (sello fuera de la copia, en _pruebas/_cache)
    sello = PRUEBAS / "_cache" / f"_prep_{dest.name}_{hashlib.sha1(str(dest.resolve()).lower().encode()).hexdigest()[:8]}.txt"

    def firma_prep():
        return _firma_stat(sys.executable, R / "tools" / "make_modpacks.py", R / "mod center hd",
                           R / "awo_tools", R / "us", _PS2["DBZ3_PS2_GAMES"], dest / "mods", dest / "mod center hd",
                           dest / "awo_tools") + repr([(k, os.environ.get(k)) for k in (
                            "DBZ3_LANG", "DBZ3_PS2_GAMES", "DBZ3_NIEBLA_FLOATS", "X1ESC_SIN_ESCENA", "DBZ3_SIN_PIES", "DBZ3_TMP")]) + repr((campos, roster))
    try:
        al_dia = not _lento() and sello.read_text(encoding="utf-8") == firma_prep()
    except OSError:
        al_dia = False
    prep_ok = True
    if al_dia:
        print("  scripts del juego, escenarios convertidos y roster: sin cambios desde la ultima preparacion", flush=True)
    if (dest / "mod center hd").is_dir():   # 8/11: textos pt/ja del Heroe (sin el json el montaje usa ingles) y los scripts que lo leen
        for n in ("heroe_plantillas_pt_ja.json", "heroe_sagas_a_du.py", "campana.py", "roster_build.py"):
            shutil.copy2(R / "mod center hd" / n, dest / "mod center hd" / n)
    _copiar_recurso(exe, dest / "dbz3.exe")              # VEL-03: solo si cambio
    for n in ("rexruntime.dll", "rexgpu-xenos.dll"):
        _copiar_recurso(DLLS / n, dest / n)
    for n in ("dbz3_input.req", "dbz3_shot.req", "dbz3_shot.bmp", "dbz3_cam.req"):   # senales de control viejas
        (dest / n).unlink(missing_ok=True)
    escribir_toml(dest / "dbz3_user.toml", cfg)
    # 25/10: los scripts que el juego lanza (figuras de B3 en el tablero/nave de B2, Modo Heroe, cartas de tecnicas),
    # como en el zip del juego (make_modpacks.copiar_scripts_juego); sin ellos las copias caian a los modelos de B2
    try:
        sys.path.insert(0, str(R / "tools"))
        import make_modpacks  # noqa: PLC0415
        if not al_dia:
            print(f"  scripts del juego: {make_modpacks.copiar_scripts_juego(str(dest))}", flush=True)
    except Exception as e:   # noqa: BLE001 (la copia sigue sirviendo para lo demas)
        prep_ok = False
        print(f"  aviso: scripts del juego sin copiar: {e}", flush=True)
    shutil.copytree(R / "res" / "ingame_ui", dest / "ingame_ui", dirs_exist_ok=True,
                    copy_function=_copiar_recurso)
    if (R / "res" / "datos").is_dir():                     # X0d: datos medidos (res\datos\*.toml) que lee el juego
        shutil.copytree(R / "res" / "datos", dest / "res" / "datos", dirs_exist_ok=True,
                        copy_function=_copiar_recurso)
    for sub in ("mejoras", "survivors"):                  # Dragon Budokai Survivors / Rogue: arte propio (survivors/recursos.cpp lo busca en <exe>\res)
        if (R / "res" / sub).is_dir():
            shutil.copytree(R / "res" / sub, dest / "res" / sub, dirs_exist_ok=True,
                            copy_function=_copiar_recurso)
    # 25/10: JUGAR tambien crea los escenarios convertidos (campos de IW, B1/B2); sin ellos los minijuegos de IW y los
    # combates de B2 caian al escenario de B3 y las pruebas no veian lo que ve el jugador. Solo crea los que falten.
    # Las pruebas OBJ de selección/campo B3 nativo no usan conversiones de PS2.
    # Opt-in por escenario; el resto de pruebas conserva la preparación completa.
    if not campos:
        print("  escenarios convertidos: omitidos por DBZ3_TEST_PREPARAR_CAMPOS=0 (prueba nativa B3)", flush=True)
    if campos and not al_dia and (dest / "mods").is_dir() and (R / "us" / "data_cmn.afs").exists():
        r = subprocess.run([sys.executable, str(R / "mod center hd" / "campos_iw.py"), "auto", "--mods", str(dest / "mods"),
                            "--us", str(R / "us"), "--ps2", _PS2["DBZ3_PS2_GAMES"]],
                           capture_output=True, text=True, errors="replace")
        prep_ok = prep_ok and r.returncode == 0
        print(f"  escenarios convertidos: {sum('creado' in l for l in r.stdout.splitlines())} nuevos" if r.returncode == 0
              else f"  aviso: campos_iw auto codigo {r.returncode}: {(r.stderr or r.stdout)[-300:]}", flush=True)
    # R9 (2026-10-16): las copias no pasan por JUGAR del launcher, que monta el roster; con uno viejo (modos_test del
    # 14/10, sin cam_pad_clips) Pan colgaba el juego. Igual que el launcher; no hace nada si el roster esta al dia.
    if roster and not al_dia and (dest / "mods").is_dir():
        r = subprocess.run([sys.executable, str(R / "mod center hd" / "roster_build.py"), "construir", "--mods",
                            str(dest / "mods")], capture_output=True, text=True, errors="replace")
        prep_ok = prep_ok and r.returncode == 0
        ult = (r.stdout.strip().splitlines() or [""])[-1]
        print(f"  roster: {ult}" if r.returncode == 0 else
              f"  aviso: roster_build codigo {r.returncode}, se queda el roster anterior: {(r.stderr or r.stdout)[-300:]}",
              flush=True)
    elif not roster:
        print("  roster inicial: omitido por DBZ3_TEST_PREPARAR_ROSTER=0", flush=True)
    if prep_ok and not _lento():
        try:
            sello.parent.mkdir(parents=True, exist_ok=True)
            sello.write_text(firma_prep(), encoding="utf-8")
        except OSError:
            pass


def podar_respaldos(copia):
    """Respaldos automaticos de una copia (_auto y _antes_de_cargar_*): se quedan los MAX_RESPALDOS mas recientes;
    los demas se mueven (nunca se borran) a D:\\_PARA_BORRAR_CLAUDE\\pruebas_respaldos."""
    if not RESPALDO.exists():
        return
    suyos = sorted(d for d in RESPALDO.iterdir() if d.is_dir() and re.fullmatch(
        r"\d{8}-\d{6}_" + re.escape(copia) + r"_(auto|antes_de_cargar_.+)", d.name))
    for d in suyos[:-MAX_RESPALDOS]:
        try:
            PAPELERA.mkdir(parents=True, exist_ok=True)
            shutil.move(str(d), str(PAPELERA / d.name))
        except OSError:
            pass                                    # otro agente lo esta usando o ya lo movio


def respaldar(dest):
    """Copia (no mueve) los datos de partida antes de correr: por si un escenario guarda encima."""
    ud = dest / "user_data"
    if ud.exists():
        shutil.copytree(ud, RESPALDO / f"{ts()}_{dest.name}_auto")
    podar_respaldos(dest.name)


def guardar_instantanea(copia, nombre):
    ud = BASE / copia / "user_data"
    if not ud.exists():
        raise SystemExit(f"no hay datos de partida en {ud}")
    comprobar_libre(BASE / copia)
    dst = INST / nombre / "user_data"
    if dst.exists():
        mover(dst, RESPALDO / f"{ts()}_instantanea_previa_{nombre}")
    shutil.copytree(ud, dst)
    print(f"instantanea '{nombre}' guardada desde {copia}", flush=True)


def cargar_instantanea(copia, nombre):
    src = INST / nombre / "user_data"
    if not src.exists():
        raise SystemExit(f"no existe la instantanea '{nombre}' ({src})")
    comprobar_libre(BASE / copia)
    ud = BASE / copia / "user_data"
    if ud.exists():
        mover(ud, RESPALDO / f"{ts()}_{copia}_antes_de_cargar_{nombre}")
    shutil.copytree(src, ud)
    podar_respaldos(copia)
    print(f"instantanea '{nombre}' cargada en {copia}", flush=True)


def _quien_ocupa():
    """testopt: resumen de quien tiene cada plaza de juego (quien.txt)."""
    out = []
    for d in sorted(PLAZAS.glob("plaza*")):
        try:
            q = (d / "quien.txt").read_text(encoding="utf-8", errors="replace")
            m = (time.time() - d.stat().st_mtime) / 60       # INFRA-21: desde cuando y si es larga pasada de 15 min
            larga = " LARGA" + (f" >{COLA.LARGA_MIN} min" if m > COLA.LARGA_MIN else "") if "prio=2" in q else ""
            out.append(f"{d.name}={q.split(' pid ')[0].replace('pruebas.py ', '')} ({m:.0f} min{larga})")
        except OSError:
            pass
    return "; ".join(out) or "(nadie; lanzando)"


def _largas_ocupadas():
    n = 0
    for d in PLAZAS.glob("plaza*"):
        try:
            n += "prio=2" in (d / "quien.txt").read_text(encoding="utf-8", errors="replace")
        except OSError:
            pass
    return n


def estado_cola():
    """INFRA-21: `pruebas.py cola`: quien ocupa cada plaza (pid, copia, escenario, desde) y quien espera, en orden."""
    for d in sorted(PLAZAS.glob("plaza*")):
        _recuperar_plaza_huerfana(d)                       # plazas de procesos muertos: se apartan (no se borran)
    print(f"cola {'ACTIVA' if COLA.ACTIVA else 'APAGADA (DBZ3_PRUEBAS_COLA=0)'}: tope {TOPE_JUEGOS} juegos, "
          f"{VENTANAS} con ventana; largas como mucho {COLA.LARGAS} plazas", flush=True)
    print("ocupan: " + _quien_ocupa(), flush=True)
    vivos = COLA.esperando() if COLA.COLA.is_dir() else []
    for i, b in enumerate(vivos, 1):
        try:
            desc = b.read_text(encoding="utf-8", errors="replace").strip()
            m = (time.time() - int(b.name.split("_")[1]) / 1e9) / 60
        except (OSError, ValueError, IndexError):
            continue
        print(f"  espera {i}: [{COLA.NOMBRE_PRIO.get(COLA.prio(b), '?')}] {desc} ({m:.0f} min)", flush=True)
    if not vivos:
        print("  nadie espera", flush=True)


def _contar_partida(nombre, copia):
    """testopt: una linea por partida en PRUEBAS/_partidas/AAAAMMDD.log (agente = DBZ3_AGENTE o 'anon'); `pruebas.py gasto` la resume."""
    try:
        d = PRUEBAS / "_partidas"
        d.mkdir(parents=True, exist_ok=True)
        with open(d / (datetime.now().strftime("%Y%m%d") + ".log"), "a", encoding="utf-8") as f:
            print(f"{datetime.now():%H:%M:%S}|{os.environ.get('DBZ3_AGENTE') or 'anon'}|{copia}|{nombre}", file=f)
    except OSError:
        pass


def gasto(dia=None):
    """testopt: partidas por agente de un dia (por defecto hoy)."""
    f = PRUEBAS / "_partidas" / ((dia or datetime.now().strftime("%Y%m%d")) + ".log")
    n = {}
    for l in (f.read_text(encoding="utf-8").splitlines() if f.is_file() else []):
        a = l.split("|")
        if len(a) >= 2:
            n[a[1]] = n.get(a[1], 0) + 1
    print(f"partidas {f.stem}: total {sum(n.values())}; " + ", ".join(f"{k}={v}" for k, v in sorted(n.items(), key=lambda x: -x[1])), flush=True)


def _procesos_juego():
    """PM tope 22/11: dbz3.exe + pcsx2 vivos AHORA, los lance quien los lance (cola, a mano u otro agente)."""
    try:
        import psutil
        return sum(1 for p in psutil.process_iter(["name"]) if (p.info["name"] or "").lower() == "dbz3.exe"
                   or (p.info["name"] or "").lower().startswith("pcsx2"))
    except Exception:
        return 0


TOPE_PROCESOS = int(os.environ.get("DBZ3_PRUEBAS_TOPE_PROCESOS") or 3)   # entre todos los frentes (dbz3.exe + PCSX2)

class Juego:
    """Un juego lanzado en una copia: lectura de pantalla, teclas, capturas, log."""

    def __init__(self, copia, nombre):
        self.dest = BASE / copia
        self.nombre = nombre
        self.run = PRUEBAS / f"{ts()}_{nombre.replace('/', '_')}"
        self.run.mkdir(parents=True, exist_ok=True)
        self.proc = None
        self.h = None
        self.t0 = time.time()
        self.vistas = set()
        self.traza = []
        self.t_cupo = 0.0
        self.logs_antes = None                          # logs de la copia antes de lanzar (texto_log)

    def factor(self):
        """X0h: velocidad real del guest respecto a 60 fps (turbo pedido, tope), leida del ultimo 'perf fps=' del log (cache 2 s)."""
        k = getattr(self, "turbo", 1)
        if k <= 1 and os.environ.get("DBZ3_PRUEBAS_DORMIR_FIJO") == "1":
            return 1.0          # INFRA-22: antes, a x1 nunca se miraban los fps (dormir no se alargaba con el PC cargado)
        if time.time() - getattr(self, "_f_t", 0) < 2.0:
            return self._f_v
        v = float(k)
        try:
            fs = [f for f, x in self._logs().items() if self.logs_antes is not None and self.logs_antes.get(f) != x]
            if fs:
                f = max(fs, key=lambda q: os.stat(q).st_mtime_ns)
                with open(f, "rb") as fh:
                    fh.seek(0, 2)
                    fh.seek(max(0, fh.tell() - 65536))
                    m = re.findall(r"perf fps=([0-9.]+)", fh.read().decode("utf-8", "replace"))
                if m:
                    v = min(float(k), max(0.5, float(m[-1]) / 60.0))   # INFRA-02: <1 = PC cargado (dormir alarga, tope x2)
        except (OSError, ValueError):
            pass
        self._f_t, self._f_v = time.time(), v
        return v

    def info(self, msg):
        print(f"  [{time.time() - self.t0:6.1f} s] {self.nombre}: {msg}", flush=True)

    def lanzar(self, env_extra):
        # como mucho 3 juegos abiertos a la vez en el PC (varios agentes probando): espera su turno.
        # El candado LANZANDO hace atomico "contar + lanzar" entre agentes (antes dos podian ver 2 y abrir 4).
        env = {k: v for k, v in os.environ.items() if not k.startswith("DBZ3_")}
        env.update(SDL_WINDOW_ACTIVATE_WHEN_SHOWN="0", SDL_WINDOW_ACTIVATE_WHEN_RAISED="0", DBZ3_NO_DIALOGS="1")
        # testopt 31/10: con RTSS/Afterburner abiertos SDL_InitSubSystem(GAMEPAD) bloquea 40 s el arranque (UI incluida).
        # Las pruebas usan el mando virtual (dbz3_input.req), no SDL: se apagan sus backends de mando solo en el hijo de prueba.
        # DBZ3_PRUEBAS_SDL=1 los deja como en el juego normal.
        if os.environ.get("DBZ3_PRUEBAS_SDL") != "1":
            env.update(SDL_JOYSTICK_WGI="0", SDL_JOYSTICK_RAWINPUT="0", SDL_JOYSTICK_HIDAPI="0",
                       SDL_JOYSTICK_DIRECTINPUT="0", SDL_XINPUT_ENABLED="0")
        # R18b dsARRANQUE (causa del "no llego al menu principal en 120 s"): RTSS/Afterburner engancha el device
        # D3D12, la cola y la swap chain y, a veces, el arranque del host se queda 50-397 s sin gastar CPU ANTES
        # del hilo invitado (registro POST3/ARRANQUE del 12/11; 41 de 2.036 arranques = 2 %; lo mismo con 0 que
        # con 3 juegos a la vez). RTSS trae un mecanismo oficial para que un proceso se excluya: la variable de
        # entorno RTSSHooksCompatibility=0 (leida con GetEnvironmentVariableA en RTSSHooks64.dll; desactiva los
        # hooks, comprobado en su desensamblado). Se pone SOLO al hijo de prueba, como el apagado de SDL de arriba;
        # el juego entregado y el perfil de RTSS del usuario no cambian. DBZ3_PRUEBAS_RTSS=1 lo deja como antes.
        if os.environ.get("DBZ3_PRUEBAS_RTSS") != "1":
            env["RTSSHooksCompatibility"] = "0"
        env.update(env_extra)
        self.captura_ventana = env.get("DBZ3_TEST_CAPTURA_VENTANA") == "1"
        # medicion de FPS sin otros juegos del arnes. VEL-03: solo vale en guiones de FPS (nombre con "fps"); en el resto se ignora
        # El operador puede pedir turno exclusivo para toda una bateria, sin modificar sus guiones.
        self.exclusiva = (os.environ.get("DBZ3_PRUEBAS_EXCLUSIVA") == "1"
                          or (env.get("DBZ3_TEST_EXCLUSIVA") == "1" and "fps" in self.nombre.lower()))
        t_espera = time.time()
        try:
            self.turbo = max(1, min(16, int(env.get("DBZ3_TEST_TURBO", "1"))))   # X0h: para dormir() en reloj de juego
        except ValueError:
            self.turbo = 1
        _TL.j = self
        self._exigir_perfil()
        self.arranque_corto = (env.get("DBZ3_TEST_ARRANQUE_CORTO") == "1"
                              and env.get("DBZ3_NO_DIALOGS") == "1"
                              and not getattr(self, "sin_perfil_ok", False))
        if not self.arranque_corto:
            env.pop("DBZ3_TEST_ARRANQUE_CORTO", None)
        # La cvar, a diferencia de DBZ3_TEST_TURBO, se puede restaurar en caliente.
        self.turbo_desde_proceso = (self.arranque_corto and "DBZ3_TEST_TURBO" not in env
                                   and os.environ.get("DBZ3_PRUEBAS_ARRANQUE_LENTO") != "1")
        if self.turbo_desde_proceso:
            try:
                turbo_boot = int(os.environ.get("DBZ3_PRUEBAS_ARRANQUE_TURBO", "16"))
            except ValueError:
                turbo_boot = 16
            env["REX_DBZ3_VBLANK_TURBO"] = str(max(1, min(16, turbo_boot)))
        while True:
            if time.time() - t_espera > 3600:
                COLA.soltar(getattr(self, "_boleto", None))
                self._boleto = None
                raise Fallo(f"60 min esperando una plaza de juego ({TOPE_JUEGOS} dbz3.exe como maximo); ocupan: {_quien_ocupa()}")
            try:
                LANZANDO.mkdir()
            except FileExistsError:
                try:
                    if time.time() - LANZANDO.stat().st_mtime > 60:  # candado de un lanzador que murio
                        RESPALDO.mkdir(parents=True, exist_ok=True)
                        LANZANDO.rename(RESPALDO / f"_lanzando_viejo_{ts()}_{os.getpid()}")
                except OSError:                                       # otro agente lo movio o lo solto
                    pass
                time.sleep(1)
                continue
            try:
                # tasklist en Windows en espanol imprime "INFORMACION: no hay tareas..." cuando no hay juego:
                # sin errors="replace" el hilo lector moria con -X utf8 y esto contaba sobre None (tablero del frente 12).
                # tope = las plazas (X0h): sin doble contabilidad con tasklist
                if self._tomar_plaza(env.get('DBZ3_TEST_OCULTO') == '1'):
                    self.logs_antes = self._logs()      # el log de esta partida sera uno nuevo o uno que cambie
                    self.t0 = time.time()
                    # sin heredar la consola: si no, la llamada tarda hasta que el juego suelta esa salida
                    self._t_proceso = time.monotonic()
                    try:
                        self.proc = subprocess.Popen([str(self.dest / "dbz3.exe"), f"--game_directory={getattr(self, 'game_root', R)}",
                                                      *getattr(self, 'args_extra', [])],
                                                     cwd=str(self.dest), env=env, stdin=subprocess.DEVNULL,
                                                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                    except OSError:
                        self._soltar_plaza()
                        raise
                    break
            finally:
                LANZANDO.rmdir()                                      # candado propio (carpeta vacia)
            if time.time() - getattr(self, "_aviso_cola", 0) > 30:   # testopt: dice por quien espera (sin gastar CPU: duerme)
                self._aviso_cola = time.time()
                self.info(f"en cola {time.time() - t_espera:.0f} s: plazas ocupadas por {_quien_ocupa()}")
            time.sleep(5)
        _contar_partida(self.nombre, self.dest.name)
        self.t_cupo = self.t0 - t_espera
        if env.get("DBZ3_TEST_OCULTO") == "1":
            threading.Thread(target=_ocultar_ventanas, args=(self.proc,), daemon=True).start()
        else:
            threading.Thread(target=_a_pantalla_secundaria, args=(self.proc, len(list(PLAZAS.glob("plaza*"))) - 1),
                             daemon=True).start()
        self.h = K32.OpenProcess(0x0410, False, self.proc.pid)     # QUERY_INFORMATION | VM_READ
        if not self.h:
            raise Fallo("no pude leer la memoria del juego")
        self.base_real()

    def _exigir_perfil(self):
        """VEL-04: sin perfil (user_data/dbz3/B13EBABEBABEBABE) el titulo ofrece New/Load y la prueba se pierde 45-120 s.
        Si existe la instantanea perfil_nuevo se siembra (sin borrar nada); si no, falla al momento y dice como arreglarlo."""
        if getattr(self, "sin_perfil_ok", False):
            return
        ud = self.dest / "user_data" / "dbz3"
        if (ud / "B13EBABEBABEBABE").is_dir():
            return
        for nom in ("perfil_nuevo", "freezer_cap2"):          # freezer_cap2 = el perfil estandar de todas las copias del banco
            snap = INST / nom / "user_data" / "dbz3" / "B13EBABEBABEBABE"
            if snap.is_dir():
                shutil.copytree(snap, ud / "B13EBABEBABEBABE", dirs_exist_ok=True)
                print(f"  perfil sembrado desde la instantanea {nom} en {self.dest.name}", flush=True)
                return
        raise Fallo(f"la copia {self.dest.name} no tiene perfil ({ud / 'B13EBABEBABEBABE'}) y no hay instantanea "
                    f"perfil_nuevo ni freezer_cap2 para sembrarlo: `python tools/pruebas.py instantanea cargar {self.dest.name} NOMBRE`")

    def _tomar_plaza(self, oculto=False):
        if not _estable() and PLAZAS.with_name('_compilando').exists() and len(list(PLAZAS.glob('plaza*'))) >= TOPE_JUEGOS - 2:
            return False
        if _procesos_juego() >= TOPE_PROCESOS:   # tope real de procesos, tambien los lanzados fuera de la cola
            return False
        """X0h: primera _juego/plaza1..4 (studies 5/ENTREGAS) libre (mkdir atomico) con quien.txt; se quita al cerrar."""
        try:
            PLAZAS.mkdir(parents=True, exist_ok=True)
        except FileExistsError:
            # Otra corrida creó _juego entre exists() y mkdir(): no es un fallo de la prueba.
            if not PLAZAS.is_dir():
                return False
        if COLA.ACTIVA:   # INFRA-21: solo coge plaza quien va delante en la cola (prioridad, luego llegada)
            b = getattr(self, "_boleto", None)
            if b is None:
                b = self._boleto = COLA.boleto(PRIO, f"{self.nombre} copia {self.dest.name} pid {os.getpid()} {ts()}")
            else:
                COLA.refrescar(b)
            for d in PLAZAS.glob("plaza*"):
                _recuperar_plaza_huerfana(d)
            libres = (TOPE_JUEGOS if oculto else VENTANAS) - len(list(PLAZAS.glob("plaza*")))
            if not COLA.turno(b, COLA.esperando(), libres, _largas_ocupadas()):
                return False
        if getattr(self, "exclusiva", False):
            for d in PLAZAS.glob("plaza*"):
                _recuperar_plaza_huerfana(d)
            if any(PLAZAS.glob("plaza*")):
                return False  # esperar a que acaben; nunca cerrar partidas ajenas
        for i in (range(TOPE_JUEGOS, 0, -1) if oculto else range(1, VENTANAS + 1)):   # INFRA-02: oculto = cualquier plaza
            d = PLAZAS / f"plaza{i}"
            try:
                d.mkdir()
            except FileExistsError:
                _recuperar_plaza_huerfana(d)
                try:
                    d.mkdir()
                except FileExistsError:
                    continue
            sello = f"{os.getpid()}:{time.time_ns()}:{threading.get_ident()}"
            try:
                # 'x' evita pisar el quien.txt de otra reserva si el directorio se recicla en esta carrera.
                with (d / "quien.txt").open("x", encoding="utf-8") as f:
                    f.write(f"pruebas.py {self.nombre} copia {self.dest.name} pid {os.getpid()} {ts()} token={sello} prio={PRIO}\n")
            except FileExistsError:
                continue
            self.plaza = d
            self.plaza_token = sello
            self.plazas_extra = []
            if getattr(self, "exclusiva", False):
                try:
                    # Bajo LANZANDO: reservar el resto con el MISMO PID/token.
                    # Tambien lo respetan los arneses ya abiertos antes de esta opcion.
                    for j in range(1, TOPE_JUEGOS + 1):
                        extra = PLAZAS / f"plaza{j}"
                        if extra == d:
                            continue
                        extra.mkdir()
                        (extra / "quien.txt").write_text(
                            f"pruebas.py reserva exclusiva {self.nombre} pid {os.getpid()} {ts()} token={sello} prio={PRIO}\n",
                            encoding="utf-8")
                        self.plazas_extra.append((extra, sello))
                except OSError:
                    self._soltar_plaza()
                    raise
            COLA.soltar(getattr(self, "_boleto", None))   # INFRA-21: sale de la cola; la siguiente partida vuelve a entrar
            self._boleto = None
            return True
        return False

    def _soltar_plaza(self):
        reservas = [(getattr(self, "plaza", None), getattr(self, "plaza_token", ""))]
        reservas += getattr(self, "plazas_extra", [])
        self.plaza = None
        self.plaza_token = ""
        self.plazas_extra = []
        for d, token in reservas:
            if not d:
                continue
            # Una reserva vieja nunca debe borrar la carpeta de quien ya reutilizó el mismo plazaN.
            try:
                quien = (d / "quien.txt").read_text(encoding="utf-8", errors="replace")
            except OSError:
                quien = ""
            if token and f"token={token}" in quien:
                path = d / "quien.txt"
                for _ in range(50):  # Windows puede mantener el lector del otro proceso abierto unos ms
                    try:
                        path.unlink(missing_ok=True)
                        break
                    except PermissionError:
                        time.sleep(0.01)
                else:
                    continue  # se conserva el lock; el siguiente intento lo reevalúa por PID/token
            else:
                continue
            try:
                d.rmdir()
            except (OSError, FileExistsError):
                pass

    def base_real(self, seg=20):
        """Fija DESPL con la base de la arena que dice el log de esta partida (espera hasta seg)."""
        global DESPL
        fin = time.time() + seg
        while time.time() < fin:
            m = re.search(r"Guest memory arena mapped: virtual base 0x([0-9A-Fa-f]+)", self.texto_log())
            if m:
                DESPL = int(m.group(1), 16) - GBASE
                if DESPL:
                    self.info(f"arena de memoria en 0x{int(m.group(1), 16):X} (no en 0x{GBASE:X}): ajustado")
                return
            time.sleep(0.2)
        DESPL = 0

    def vivo(self):
        return self.proc is not None and self.proc.poll() is None

    def cerrar(self):
        if getattr(self, "_clips", None):
            self.clips_fin()                            # RESTO-04: los clips acaban con el juego aun abierto
        if self.proc and self.proc.poll() is None:
            # copia desechable: 2 s de cortesia y fuera (el cierre amable tardaba >10 s tras
            # "Window close requested"); el juego guarda al pedirlo, no al salir
            cerrar_pid(self.proc.pid, 2)
            try:        # tras /F a veces tarda >5 s en desaparecer; la siguiente prueba en la copia lo veia vivo
                self.proc.wait(30)
            except subprocess.TimeoutExpired:
                self.info("el juego sigue vivo 30 s despues de cerrarlo")
        if self.h:
            K32.CloseHandle(ctypes.c_void_p(self.h))
            self.h = None
        if not self.vivo():
            self._soltar_plaza()

    def pantalla(self):
        eu = getattr(self, "pantalla_eu", None)
        if eu is None:
            eu = (os.environ.get("DBZ3_TEST_PANTALLA_EU") == "1" or
                  self.dest.name in os.environ.get("DBZ3_TEST_EU_COPIAS", "").split(","))
        addr = PANTALLA_EU if eu else PANTALLA
        b = leer(self.h, addr, 1)
        sc = b[0] if b else None
        if sc is not None:
            self.vistas.add(sc)
        if not self.traza or self.traza[-1][1] != sc:     # cambios de pantalla con su segundo (pantallas.txt)
            self.traza.append((round(time.time() - self.t0, 1), sc))
        return sc

    def tecla(self, k, espera=600, solo_si=None):
        if not self.vivo():
            raise Fallo("el juego se cerro")
        if k == "F5":     # X0d: la tecla virtual no llega al bind de SDL; en pruebas el juego mira este fichero
            (self.dest / "dbz3_datos.req").write_text("1", encoding="ascii")
            dormir(espera / 1000)
            return
        if k == "F9":     # Sin HUD: igual que F5, el juego (solo en pruebas) mira este fichero
            (self.dest / "dbz3_sinhud.req").write_text("1", encoding="ascii")
            dormir(espera / 1000)
            return
        req = self.dest / "dbz3_input.req"
        # RESTO-04 (B2-P02): no pisar nunca una tecla que el juego aun no ha leido. El juego lee y borra el fichero
        # (mnk_input_driver PumpInjectedKeys) solo cuando acaba de sostener la anterior; con el juego cargado tarda
        # segundos (medido 6,9 s). Antes se esperaban 2,5 s y luego se pisaba: tecla perdida = "cuelgue" falso.
        # Ahora se espera a que la consuma; tope amplio (30 s + lo que se sostenga la anterior) y aviso en el registro.
        previa, sostener = getattr(self, "_tecla_previa", None), getattr(self, "_tecla_sostener", 0.15)
        t_ini = time.time()
        tope = 30 + sostener
        while req.exists():                             # esperar a que el juego consuma la anterior
            if not self.vivo():
                raise Fallo("el juego se cerro")
            if time.time() - t_ini > tope:
                self.info(f"AVISO tecla: el juego no leyo '{previa}' en {tope:.0f} s; se pisa con '{k}' (tecla perdida)")
                break
            time.sleep(0.05)
        else:
            tardo = time.time() - t_ini
            if tardo > 2.5:
                self.info(f"tecla: el juego tardo {tardo:.1f} s en leer '{previa}' (antes se habria pisado con '{k}')")
        if solo_si is not None and not solo_si():
            return
        m = re.search(r" (\d+)\s*$", k)
        self._tecla_previa, self._tecla_sostener = k, (int(m.group(1)) if m else 150) / 1000
        tmp = self.dest / "dbz3_input.req.tmp"
        tmp.write_text(k + "\n", encoding="ascii")
        for intento in range(20):   # Windows: acceso denegado si el juego esta quitando la tecla anterior en ese momento
            try:
                os.replace(tmp, req)
                break
            except PermissionError:
                if intento == 19:
                    raise
                time.sleep(0.05)
        self.traza.append((round(time.time() - self.t0, 1), f"tecla {k}"))
        dormir(espera / 1000)

    def clip(self, nombre, seg, fps=30):
        """RESTO-04: video de la ventana del juego (ffmpeg gfxcapture: sale aunque otra ventana la tape) en
        <carpeta de la prueba>/<nombre>.mp4 durante seg segundos, SIN bloquear la prueba. Nunca se mata a ffmpeg a
        medias (el mp4 quedaria sin indice): cerrar() espera a que acabe y, si el juego se va antes, le manda "q"."""
        exe = shutil.which("ffmpeg")
        if not exe:
            self.info("clip: no hay ffmpeg en el PATH; sin video")
            return
        h = _hwnd_juego(self.proc.pid) if self.proc else 0
        if not h:
            self.info("clip: el juego no tiene ventana visible (prueba oculta/turbo); sin video")
            return
        ruta = self.run / f"{nombre}.mp4"
        fuente = (f"gfxcapture=hwnd={int(h)}:capture_cursor=0:max_framerate={fps},hwdownload,format=bgra,"
                  "crop=trunc(iw/2)*2:trunc(ih/2)*2")
        p = subprocess.Popen([exe, "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i", fuente, "-t", str(seg),
                              "-c:v", "h264_nvenc", "-cq", "23", "-pix_fmt", "yuv420p", str(ruta)],
                             stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
                             creationflags=subprocess.CREATE_NO_WINDOW)
        if not hasattr(self, "_clips"):
            self._clips = []
        self._clips.append((p, ruta, float(seg), time.time()))
        self.traza.append((round(time.time() - self.t0, 1), f"clip {nombre} {seg} s"))
        self.info(f"clip: grabando {ruta.name} ({seg} s)")

    def clips_fin(self):
        """Espera a que acaben los clips (con el juego aun abierto) y apunta su duracion real."""
        for p, ruta, seg, t0 in getattr(self, "_clips", []):
            try:
                p.wait(max(1.0, seg - (time.time() - t0)) + 20)
            except subprocess.TimeoutExpired:
                try:
                    p.stdin.write(b"q")
                    p.stdin.flush()
                except OSError:
                    pass
                p.wait()
            err = (p.stderr.read() or b"").decode("utf-8", "replace").strip()
            dur = 0.0
            if ruta.is_file():
                r = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", str(ruta)],
                                   capture_output=True, text=True, creationflags=subprocess.CREATE_NO_WINDOW)
                try:
                    dur = float(r.stdout.strip())
                except ValueError:
                    pass
            self.info(f"clip: {ruta.name} {dur:.1f} s (pedidos {seg:g})" + (f"; ffmpeg: {err[:160]}" if err else ""))
        self._clips = []

    def ventana(self):
        h = _hwnd_juego(self.proc.pid) if self.proc else 0
        if not h:
            raise Fallo("no encuentro la ventana del juego para la entrada real")
        return h

    def enfocar(self):
        h = self.ventana()
        U32.SetForegroundWindow(h)
        time.sleep(0.25)
        return h

    def tecla_real(self, k, hold_ms=180):
        """Tecla de VERDAD (WM_KEYDOWN/UP): llega a SDL e ImGui, no solo al mando emulado."""
        h = self.enfocar()
        vk = _VK.get(k)
        if not vk:
            raise Fallo(f"tecla_real: tecla no soportada '{k}'")
        U32.PostMessageW(h, 0x0100, vk, 1)   # WM_KEYDOWN
        time.sleep(max(0.02, hold_ms / 1000))
        U32.PostMessageW(h, 0x0101, vk, 1)   # WM_KEYUP
        self.traza.append((round(time.time() - self.t0, 1), f"tecla real {k}"))
        time.sleep(0.15)

    def raton_derecho(self, dx=90, dy=0, hold_ms=350, pasos=6):
        """Boton derecho mantenido con movimiento real del cursor (mirar de la camara libre por ImGui)."""
        h = self.enfocar()
        r = _RECT()
        U32.GetClientRect(h, ctypes.byref(r))
        p = wt.POINT((r.left + r.right) // 2, (r.top + r.bottom) // 2)
        U32.ClientToScreen(h, ctypes.byref(p))
        U32.SetCursorPos(p.x, p.y)
        time.sleep(0.2)
        U32.mouse_event(0x0008, 0, 0, 0, 0)   # RIGHTDOWN
        for i in range(max(1, pasos)):
            U32.mouse_event(0x0001, dx // max(1, pasos), dy // max(1, pasos), 0, 0)   # MOVE relativo
            time.sleep(max(0.02, hold_ms / 1000 / max(1, pasos)))
        U32.mouse_event(0x0010, 0, 0, 0, 0)   # RIGHTUP
        time.sleep(0.2)
        self.traza.append((round(time.time() - self.t0, 1), "raton derecho"))

    def captura_estable(self, nombre, intentos=6, eps=2.0, min_lum=0.0):
        """X1: captura y repite hasta que dos seguidas casi no cambian (fin de un fundido o de una transicion)."""
        from PIL import ImageChops, ImageStat
        ant, out = None, None
        for i in range(intentos):
            out = self.captura(f"{nombre}_t{i}")
            im = Image.open(out).convert("L").resize((160, 90))
            if ant is not None and ImageStat.Stat(im).mean[0] >= min_lum and sum(ImageStat.Stat(ImageChops.difference(ant, im)).mean) < eps:
                break
            ant = im
            dormir(0.7)
        final = self.run / f"{nombre}.png"
        shutil.copyfile(out, final)
        return final

    def captura(self, nombre):
        if getattr(self, "captura_ventana", False):
            out = self.run / f"{nombre}.png"
            p = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
                                str(R / "tools" / "grab_window.ps1"), "-TargetPid", str(self.proc.pid),
                                "-Out", str(out)], capture_output=True, text=True, errors="replace", timeout=25)
            if p.returncode or not out.is_file():
                raise Fallo("captura de la ventana propia: " + (p.stderr or p.stdout)[-500:])
            return out
        bmp = self.dest / "dbz3_shot.bmp"
        bmp.unlink(missing_ok=True)
        req = self.dest / "dbz3_shot.req"
        req.write_text("1", encoding="ascii")
        # INFRA-22: el juego mira la peticion cada 30 fotogramas y con el PC cargado se para 5-9 s (tag_swap 11/11,
        # max_frame_ms 8816): 6 s fijos daban 'sin respuesta'. Ahora 6 s escalados por los fps reales y, mientras el
        # juego siga vivo, hasta DBZ3_PRUEBAS_CAPTURA_SEG (30 s) en total.
        t0 = time.time()
        fin = t0 + 6 / min(1.0, self.factor())
        tope = t0 + float(os.environ.get("DBZ3_PRUEBAS_CAPTURA_SEG", "30"))
        while time.time() < fin or (time.time() < tope and self.vivo()):
            if bmp.exists() and bmp.stat().st_size > 0:
                tam = bmp.stat().st_size
                time.sleep(0.15)                          # que el juego termine de escribirlo
                if bmp.exists() and bmp.stat().st_size == tam:
                    break
            time.sleep(0.05)
        else:
            raise Fallo(f"captura '{nombre}' sin respuesta del juego en {time.time() - t0:.0f} s"
                        f"{'' if self.vivo() else ' (el juego se cerro)'}")
        if time.time() - t0 > 6:
            self.info(f"captura '{nombre}': el juego tardo {time.time() - t0:.1f} s (PC cargado?)")
        out = self.run / f"{nombre}.png"
        if Image:
            with Image.open(bmp) as im:
                im.save(out)
        else:
            out = out.with_suffix(".bmp")
            shutil.copy(bmp, out)
        bmp.unlink(missing_ok=True)
        return out

    def captura_fallo(self):
        """Foto de como quedo la pantalla al fallar (si el juego sigue vivo); nunca tapa el fallo original."""
        try:
            if self.vivo():
                self.info(f"captura del fallo: {self.captura('zz_fallo')}")
        except Exception:
            pass

    def esperar_cambio(self, previa, seg=6):
        fin = time.time() + seg
        while time.time() < fin:
            sc = self.pantalla()
            if sc is not None and sc != previa:
                return sc
            time.sleep(0.5)
        return self.pantalla()

    def esperar_pantalla(self, ids, seg=60):
        fin = time.time() + seg
        while True:
            sc = self.pantalla()
            if sc in ids:
                return sc
            if not self.vivo():
                raise Fallo("el juego se cerro")
            if time.time() > fin:
                raise Fallo(f"no llego a la pantalla {sorted(ids)} en {seg} s (estaba en {sc})")
            time.sleep(0.25)

    def tecla_hasta(self, k, ids, intentos=4, seg=4):
        """Pulsa k hasta que la pantalla sea una de ids (la primera pulsacion a veces se pierde)."""
        for _ in range(intentos):
            if self.pantalla() in ids:
                return
            self.tecla(k, 0)
            try:
                self.esperar_pantalla(ids, seg)
                return
            except Fallo:
                if not self.vivo():
                    raise
        raise Fallo(f"'{k}' x{intentos} no llevo a la pantalla {sorted(ids)} (estaba en {self.pantalla()})")

    def tecla_hasta_log(self, k, regex, intentos=4, seg=4):
        """Pulsa k hasta que el log contenga regex (menus que no cambian el byte de pantalla)."""
        for _ in range(intentos):
            self.tecla(k, 0)
            fin = time.time() + seg
            while time.time() < fin:
                if re.search(regex, self.texto_log()):
                    return
                time.sleep(0.25)
        raise Fallo(f"'{k}' x{intentos} y el log sigue sin '{regex}'")

    def invitado_arrancado(self):
        """True cuando el SDK ya lanzo el hilo invitado (o el guest pinta su primera pantalla).

        R18 dsARRANQUE_PRUEBAS: antes de 'OnPreLaunchModule - about to launch guest thread' el SDK crea el
        device D3D12, la ventana y la swap chain. Con RTSS/Afterburner dentro del proceso esa fase se para
        90-220 s sin gastar CPU (medido en R18_dsARRANQUE_PRUEBAS.md y en el registro POST3/ARRANQUE del 12/11).
        El byte de pantalla no lo escribe nadie hasta que corre el invitado: sirve de respaldo (pero la arena ya
        mapeada da 0 sin que el invitado haya pintado nada, asi que 0/Nones no cuentan como arranque)."""
        if getattr(self, "_invitado", False):
            return True
        if re.search(r"about to launch guest thread|guest thread created and resumed|phase 'OnPreLaunchModule'",
                     self.texto_log()):
            self._invitado = True
            return True
        if self.pantalla() not in (None, 0):
            self._invitado = True
            return True
        return False

    def arrancar(self, seg=120, rapido=True, titulo=("Return", "Space"), practica_fusion=False):
        """Espera el menu principal (pantalla 5) sondeando; en el titulo (4, el video de apertura ya va en ella)
        pulsa las teclas de 'titulo' por turnos cada 1,5 s (antes Space cada 6 s: el menu llegaba ~7 s tarde).
        Perfil sin partida: el titulo ofrece New Game / Load Game (cursor en Load): titulo=("Return","W","Space").

        R18 dsARRANQUE_PRUEBAS: `seg` cuenta desde que arranca el INVITADO, no desde el proceso. El arranque
        del host (device D3D12, ventana, swap chain) tiene su propio tope (DBZ3_PRUEBAS_ARRANQUE_HOST) y
        mientras dura NO se pulsa nada: antes las teclas se encolaban en esa espera y entraban luego en Duelo.

        R18b: el tope del host sube de 300 a 600 s. En los logs de la noche del 15/11 el arranque del host se
        paro 50-397 s (41 de 2.036 arranques, 2 %) y SIEMPRE el invitado llego al menu en 10-12 s despues
        (205112: host 219 s -> menu 9,7 s mas tarde). Los parones no dependen de cuantos juegos haya (5 lentos
        con 0 otros juegos): son esperas del SDK/driver/RTSS antes del invitado, no lentitud del juego."""
        tope_host = float(os.environ.get("DBZ3_PRUEBAS_ARRANQUE_HOST", "600"))
        aviso = 0.0
        while not self.invitado_arrancado():
            if not self.vivo():
                raise Fallo("el juego se cerro al arrancar")
            t = time.time() - self.t0
            if t > tope_host:
                raise Fallo(f"arranque del host bloqueado: el invitado no arranco en {tope_host:.0f} s "
                            f"(sin pulsar teclas; revisar RTSS/Afterburner y la carga de la GPU)")
            if t - aviso > 30:
                aviso = t
                self.info(f"arranque del host {t:.0f} s: aun creando device/ventana (sin pulsar teclas)")
            time.sleep(0.25)
        self.t_host = time.time() - self.t0
        fin = time.time() + seg
        n = 0
        # INFRA-01: guest en turbo solo hasta el menu (cvar dbz3_vblank_turbo por "set" en dbz3_input.req; si el
        # entorno trae DBZ3_TEST_TURBO, manda el entorno y esto no cambia nada). Al llegar al menu vuelve a 1.
        # Medido 11/11: menu a x1 en 15,2 s, a x3-x4 en 10,1-10,6 s. DBZ3_PRUEBAS_ARRANQUE_LENTO=1 = como antes.
        # R18: el "set" se manda ya con el invitado en marcha (antes quedaba encolado durante el arranque del host).
        corto = getattr(self, "arranque_corto", False) and rapido
        turbo_previo = getattr(self, "turbo_desde_proceso", False)
        turbo_arr = turbo_previo or (not corto and getattr(self, "turbo", 1) <= 1
                                    and os.environ.get("DBZ3_PRUEBAS_ARRANQUE_LENTO") != "1")
        if turbo_arr and not turbo_previo:
            self.tecla(f"set dbz3_vblank_turbo={os.environ.get('DBZ3_PRUEBAS_ARRANQUE_TURBO', '16')}", 0)
        sin_pantalla = None   # 18/10: titulo visible con pantalla None (zz_fallo.png) y nadie pulsaba START
        en_titulo = None      # R22: 45 s seguidos en el titulo = copia sin perfil/partida (pulsaba Cargar sin fin)
        tope_titulo = float(os.environ.get("DBZ3_PRUEBAS_TOPE_TITULO", "45"))
        while True:
            sc = self.pantalla()
            if sc == 4:
                en_titulo = en_titulo or time.time()
                if time.time() - en_titulo > tope_titulo:
                    raise Fallo(f"atascado en el titulo (pantalla 4) {tope_titulo:.0f} s: la copia no tiene perfil o "
                                f"partida guardada (revisar sus guardados antes de repetir)")
            else:
                en_titulo = None
            if sc is None:
                sin_pantalla = sin_pantalla or time.time()
                if time.time() - sin_pantalla > 15 and self.vivo():   # vivo y sin pantalla: se trata como el titulo
                    self.tecla(titulo[n % len(titulo)], 0)
                    n += 1
                    dormir(1.5)
            else:
                sin_pantalla = None
            # 29/11 CACPIEZAS: el hub tambien puede lanzar el combate de prueba (DBZ3_TEST_BATTLE) sin pasar por el menu
            if sc == 5 or (sc == 25 and (practica_fusion and "laboratorio: practica id " in self.texto_log()
                                         or "dbz3 hub: combate nativo: id " in self.texto_log())):
                t = time.time() - self.t0
                if hasattr(self, "_t_proceso"):
                    self.t_menu_monotono = time.monotonic() - self._t_proceso
                if turbo_arr:                               # INFRA-01: el escenario empieza a x1, como siempre
                    self.tecla("set dbz3_vblank_turbo=1", 0)
                    tope = time.time() + 5
                    req = self.dest / "dbz3_input.req"
                    while req.exists() and time.time() < tope:
                        time.sleep(0.05)
                    if turbo_previo and (req.exists() or not self.vivo()):
                        raise Fallo("arranque corto: no se confirmo la retirada del turbo")
                return t
            if not self.vivo():
                raise Fallo("el juego se cerro al arrancar")
            if time.time() > fin:
                raise Fallo(f"no llego al menu principal en {seg} s (pantalla {sc})")
            if sc in (None, 0):                             # cargando
                time.sleep(0.25)
                continue
            if sc == 2 and corto:                          # logos: intentar el salto nativo, sin forzar la escena
                req = self.dest / "dbz3_input.req"
                if not req.exists():
                    self.tecla("Return", 0, solo_si=lambda: self.pantalla() == 2)
                self.esperar_cambio(sc, 0.5)
                continue
            if sc == 4 and rapido:
                self.tecla(titulo[n % len(titulo)], 0)
                n += 1
                # ePRU 5/11: pulsa cada 0,5 s (antes 1,5 s: el titulo acepta START en cuanto termina de cargar y se
                # perdian hasta 1,5 s). DBZ3_PRUEBAS_TITULO_LENTO=1 vuelve a los 1,5 s.
                self.esperar_cambio(sc, 1.5 if os.environ.get("DBZ3_PRUEBAS_TITULO_LENTO") == "1" else 0.5)
                continue
            self.tecla("Space" if sc == 4 else "Return", 0)
            self.esperar_cambio(sc, 6)

    def _logs(self):
        out = {}
        for f in glob.glob(str(self.dest / "logs" / "dbz3_*.log")):
            try:
                st = os.stat(f)
                out[f] = (st.st_size, st.st_mtime_ns)
            except OSError:
                pass
        return out

    def texto_log(self):
        """Log de ESTA partida: uno que no existia al lanzar o que ha cambiado desde entonces. Antes se filtraba
        por fecha (t0 - 5 s) y dos pruebas seguidas en la misma copia podian leer el log de la anterior."""
        ahora = self._logs()
        if self.logs_antes is None:                     # sin lanzar: nada de esta partida
            return ""
        fs = [f for f, v in ahora.items() if self.logs_antes.get(f) != v]
        if not fs:
            return ""
        try:
            return Path(max(fs, key=lambda f: ahora[f][1])).read_text(encoding="utf-8", errors="replace")
        except (OSError, MemoryError):   # PM-18: un MemoryError puntual (PC sin RAM) mataba una serie de 1 h
            return ""

    def texto_log_iw_serie(self):
        """Lee las marcas de una sola partida, del rotado mas antiguo al activo."""
        if self.logs_antes is None:
            return ""
        ahora = self._logs()
        cambios = {f: v for f, v in ahora.items() if self.logs_antes.get(f) != v}
        activos = [f for f in cambios if re.fullmatch(r"dbz3_\d+\.log", Path(f).name)]
        if not activos:
            return ""
        activo = max(activos, key=lambda f: cambios[f][1])
        familia = re.compile(re.escape(activo[:-4]) + r"\.(\d+)\.log$")
        rotados = sorted(((int(m[1]), f) for f in cambios if (m := familia.fullmatch(f))), reverse=True)
        marcas = []
        try:
            for f in [f for _, f in rotados] + [activo]:
                with Path(f).open(encoding="utf-8", errors="replace") as log:
                    marcas.extend(l for l in log if l.endswith("\n") and "iwmini: prueba: " in l)
        except (OSError, MemoryError):
            return ""
        despues = self._logs()
        # El activo puede crecer; si rota durante la lectura, repetir en el siguiente sondeo.
        if (despues.get(activo, (0, 0))[0] < ahora[activo][0]
                or any(ahora.get(f) != despues.get(f) for f in ahora.keys() | despues.keys() if familia.fullmatch(f))):
            return ""
        return "".join(marcas)

    def log(self, regex, seg=20):
        fin = time.time() + seg
        while not re.search(regex, self.texto_log()):
            if time.time() > fin:
                raise Fallo(f"el log no contiene '{regex}' tras {seg} s")
            time.sleep(0.5)
        self.info(f"log ok: {regex}")

    def bloque(self, cmd):
        """dump: guarda el bloque de DU de la casilla 22 en la carpeta de la prueba; write: lo restaura."""
        f = self.run / "bloque22.bin"
        h = K32.OpenProcess(0x0438, False, self.proc.pid)   # QUERY | VM_READ | VM_WRITE | VM_OPERATION
        if not h:
            raise Fallo("no pude abrir la memoria del juego para dump/write")
        try:
            addr = GBASE + ESTRUCTAS[0] + 336 + BLOQUE * RANURA
            if cmd == "dump":
                b = leer(h, addr, BLOQUE)
                if not b or len(b) < BLOQUE:
                    raise Fallo("dump sin respuesta del juego")
                f.write_bytes(b)
                self.info(f"dump {len(b)} bytes -> {f.name}")
            else:
                data = f.read_bytes()
                for s in ESTRUCTAS:
                    n = ctypes.c_size_t()
                    dir_s = GBASE + DESPL + s + 336 + BLOQUE * RANURA
                    if not K32.WriteProcessMemory(ctypes.c_void_p(h), ctypes.c_void_p(dir_s), data, len(data),
                                                  ctypes.byref(n)):
                        raise Fallo(f"write en {hex(s)} fallo")
                self.info("write en las dos estructuras")
        finally:
            K32.CloseHandle(ctypes.c_void_p(h))


# ---------- escenarios integrados (orden y tiempos tomados de du_full.ps1 y tt_iso.ps1) ----------

def _menu(j, par):
    j.captura("menu_principal")


def _heroe_historia(j, par):
    # 8/11: la historia del Heroe en DU (DBZ3_TEST_DU_HEROE=36 la abre a los 3 s del menu): capturas de las escenas con texto,
    # para ver el idioma (--par idioma=2 ja, idioma=4 fr; ui=9 pt). Escala 0,5 las hace el comparador, aqui salen enteras.
    dormir(float(par.get("espera", 14)))
    for i in range(int(par.get("n", 2))):
        j.captura("historia_%d" % i)
        j.tecla("Space", 2500)
        dormir(float(par.get("paso", 8)))


def _ir_a_rueda(j):
    for _ in range(12):
        sc = j.pantalla()
        if sc == 7:
            return
        if sc == 5:
            j.tecla("Space", 4000)
        elif sc == 6:
            j.tecla("Return", 3000)
            if j.pantalla() == 6:
                j.tecla("Space", 7000)
        else:
            j.tecla("Return", 3000)
    raise Fallo(f"no llegue a la rueda de personajes (pantalla {j.pantalla()})")


def _du_freezer_nuevo(j, par):
    _ir_a_rueda(j)
    for _ in range(int(par.get("up", 2))):              # desde Goku: Broly, Freezer (tecla=D: hacia el otro lado)
        j.tecla(str(par.get("tecla", "W")), 2500)
    j.captura("00_rueda")
    # Al acabar la historia el juego pregunta si guarda ("Save data already exists... overwrite?", cursor en No):
    # se guarda (Si) en la copia de prueba y su perfil se restaura al final como estaba.
    perfil = j.dest / "user_data" / "dbz3" / "B13EBABEBABEBABE"
    copia = j.run / "perfil_antes"
    if perfil.is_dir():
        shutil.copytree(perfil, copia)
    try:
        _du_freezer_bucle(j, par)
    finally:
        if copia.is_dir():
            shutil.move(str(perfil), str(j.run / "perfil_despues"))   # lo guardado por la prueba, aparte (no se borra)
            shutil.copytree(copia, perfil)


def _du_freezer_bucle(j, par):
    ultimo = None
    guardado = 0
    for i in range(1, int(par.get("iter", 40)) + 1):
        sc = j.pantalla()
        if "escena 1 entrada 39" in j.texto_log() and sc not in (8, 9, 10):   # tras el final: pregunta de guardar
            if not guardado:                            # antes salen los creditos (pantalla 12, ~231 s, como la pregunta)
                j.captura(f"{i:03d}_creditos")
                dormir(int(par.get("creditos_s", 250)))
            j.tecla("Shift+Up", 400)                    # cruceta arriba: Yes
            j.tecla("Space", 3000)
            guardado += 1
            if i % 3 == 0:
                j.captura(f"{i:03d}_guardar")
            if guardado >= 6:                           # pregunta(s) contestadas y aviso cerrado
                j.info(f"final y guardado en el paso {i} (pantalla {sc})")
                break
            continue
        if sc == 10:                                    # subir de nivel: repartir puntos (fila a fila: una llena no los admite)
            # 28/11: con puntos que sobran, Space abre "You still have remaining Z Points!" y el siguiente Space lo cierra;
            # si el aviso quedaba abierto al empezar, las filas se pulsaban debajo del aviso y el bucle no salia nunca
            # (Cell Jr.: Health y Ki llenos, 3 sin repartir). En las repeticiones impares un Space previo cierra el aviso:
            # en <=3 vueltas las filas se recorren con el aviso cerrado. Cada fila recibe lo que admita (D x6).
            nivel_rep = getattr(j, "_nivel_rep", 0)
            j._nivel_rep = nivel_rep + 1
            if nivel_rep % 2 == 1:
                j.tecla("Space", 1500)
            for _ in range(7):
                for _ in range(6):
                    j.tecla("D", 250)
                j.tecla("Shift+Down", 300)              # fila siguiente: la cruceta (S, la palanca, no la mueve)
            j.tecla("Space", 1500)                      # "Is this okay?" (el cursor en Yes) o el aviso de puntos
            j.tecla("Space", 2500)
        else:
            j._nivel_rep = 0
            j.tecla("Space", int(par.get("paso_ms", 5000)))
        if i % int(par.get("cap_cada", 3)) == 0:
            j.captura(f"{i:03d}")
        if sc != ultimo:
            j.info(f"paso {i}: pantalla {sc}")
            ultimo = sc
    if not ({8, 9} & j.vistas):
        raise Fallo("nunca entro en escenas (8) ni en combate (9)")
    for l in [l for l in j.texto_log().splitlines() if "dbz3 campanas" in l][-3:]:
        j.info(re.sub(r"^(\[[^\]]*\] ){3}", "", l)[:170])


# DS163: poses de la camara libre de prueba, en la escala del mundo (la camara del combate esta a ~50 u del objetivo:
# ojo 0 13 50 -> objetivo 0 13 0). x,y,z = desplazamiento respecto al ojo del juego; yaw,pitch = giro en grados
# respecto a su orientacion; fov = vertical en grados (45 es el del juego). Las tres miran a los luchadores desde
# lados distintos (izquierda, derecha y desde arriba) para que las capturas no se confundan con la camara del juego.
FREECAM_POSES = "-28,5,-18,-41,-13,55;30,1,-16,41,-8,50;0,42,-30,0,-68,60"


def _freecam_env(p):
    """Variables del escenario freecam: combate normal, IW (vuelo/minijuego) o B2; y modo teclas o poses."""
    teclas = str(p.get("teclas", "0")) == "1"
    modo = str(p.get("modo", "")).lower()
    env = {"DBZ3_FREECAM_LOG": "2", "DBZ3_PS2_GAMES": rf"D:\DBZ3HD\ps2_games"}
    if modo == "iw":
        env["DBZ3_TEST_IWMINI"] = str(p.get("clave", "0x7D6")) + ",auto"
    elif modo == "iwmini":
        env["DBZ3_TEST_IWMINI"] = str(p.get("clave", "0x7D0")) + ",auto"
    elif modo == "b2":
        env["DBZ3_TEST_MISIONES"] = "1,reset"          # tablero B2 a mano (fight largo, sin RINGOUT)
    else:
        env["DBZ3_TEST_BATTLE"] = str(p.get("ids", "0,7,2"))
    if not teclas:
        env["DBZ3_TEST_FREECAM"] = FREECAM_POSES
    else:
        # Tutoriales OFF: "Ver tutoriales" es accion y se oculta, asi MODOS tiene 6 filas fijas hasta Camara libre
        # (y no sale el tutorial de los modos nuevos encima de la escena).
        env["REX_DBZ3_TUTORIALES"] = "false"
    return env


def _f1_abrir(j):
    """Abre el F1 con el mando (Back+Start = Tab+Return); las teclas van por dbz3_input.req (llegan al pad)."""
    j.tecla("Tab+Return", 900)
    dormir(0.6)


def _f1_modos_freecam(j, teclas_extra=(), encender=True):
    """F1 > MODOS > Camara libre (+ opciones). Navega con el mando emulado: RB x4 = MODOS, abajo xN = fila."""
    _f1_abrir(j)
    for _ in range(4):
        j.tecla("3", 450)                              # RB: IMAGEN -> ... -> MODOS
    for _ in range(5):
        j.tecla("Shift+Down", 300)                     # HUB/Tag/Online/Transformacion/Mostrar tutoriales
    if encender:
        j.tecla("Space", 700)                          # A: enciende "Camara libre"
        j.log(r"Settings menu: dbz3_freecam = true", 10)
        j.log(r"camara libre: activa", 15)
    for nombre, filas in teclas_extra:
        for _ in range(filas):
            j.tecla("Shift+Down", 300)
        j.tecla("Space", 700)
        j.log(rf"Settings menu: {nombre} = true", 10)
    j.tecla("Backspace", 700)                          # B: cierra el F1


def _freecam_mem(j):
    """(mgr, reloj de pelea) leidos de la memoria del guest (big-endian, como el resto de pruebas.py)."""
    b = leer(j.h, GBASE + 0x823D6CF4, 4)
    mgr = int.from_bytes(b, "big") if b and len(b) == 4 else 0
    if not mgr:
        return 0, None
    c = leer(j.h, GBASE + mgr + 35144, 4)
    return mgr, (struct.unpack(">f", c)[0] if c and len(c) == 4 else None)


def _freecam_ojo(j, desde=0):
    """Ultimo ojo escrito por la camara libre en el log (lineas 'escrito ojo (x y z)')."""
    o = None
    for l in j.texto_log()[desde:].splitlines():
        m = re.search(r"freecam\[4300pre\].*escrito ojo \(([-\d.]+) ([-\d.]+) ([-\d.]+)\)", l)
        if m:
            o = tuple(float(x) for x in m.groups())
    return o


def _freecam(j, par):
    # DS164: escenario de la camara libre.
    #  - sin --par teclas=1: DBZ3_TEST_FREECAM enciende la camara sola y dbz3_freecam.req elige 3 poses (DS162/3).
    #  - --par teclas=1: la enciende el F1 con teclas (mando emulado), mueve con teclado/raton REALES, prueba
    #    Pausar/Ocultar HUD y la apaga con R. Nada de variables de prueba para encenderla.
    #  - --par modo=iw|iwmini|b2: la escena es el vuelo/minijuego de IW o el combate del tablero de B2.
    teclas = str(par.get("teclas", "0")) == "1"
    modo = str(par.get("modo", "")).lower()
    if modo == "b2":
        _b2_ataque_manual(j, par)                      # tablero a mano hasta "tablero b2: combate:"
        dormir(2)
    elif modo in ("iw", "iwmini"):
        j.log(r"iwmini: prueba: empieza", 120)
        if modo == "iw":
            j.log(r"terminado; empieza el vuelo", 120)
        else:
            j.log(r"iwmini: salida puesta", 120)
        dormir(1.5)
    else:
        j.log(r"hub: combate nativo", 30)
        j.log(r"tag: empieza un combate", 40)

    if teclas:
        _f1_modos_freecam(j)
        j.captura("freecam_antes")
        ojo0 = _freecam_ojo(j, 0)
        # Movimiento con teclas REALES (W, A, Q) y raton derecho mantenido: el camino del jugador.
        for k in ("W", "A", "Q"):
            j.tecla_real(k, 450)
        j.raton_derecho(120, 0, 400)
        dormir(0.8)
        j.captura("freecam_despues")
        ojo1 = _freecam_ojo(j, 0)
        if ojo0 and ojo1 and ojo0 == ojo1:
            raise Fallo("la camara libre no se movio con W/A/Q/raton (ojo igual en el log)")
        # Pausa real + HUD oculto desde el F1 (dos filas nuevas bajo "Camara libre").
        _f1_modos_freecam(j, [("dbz3_freecam_pausa", 1), ("dbz3_freecam_hud", 1)], encender=False)
        j.log(r"combate: marcador oculto", 10)
        j.log(r"camara libre: juego en pausa", 10)
        j.captura("freecam_pausa_hud")
        _, reloj0 = _freecam_mem(j)
        dormir(1.5)
        _, reloj1 = _freecam_mem(j)
        if reloj0 is not None and reloj1 is not None and reloj0 != reloj1:
            raise Fallo(f"la pausa no congela el reloj ({reloj0} -> {reloj1})")
        # R de verdad: vuelve la camara del juego y se suelta la pausa.
        j.tecla_real("R", 120)
        j.log(r"camara libre: apagada", 15)
        j.log(r"camara libre: juego reanudado", 15)
        dormir(0.8)
        j.captura("freecam_vuelta")
        return
    j.log(r"camara libre: activa", 30)
    for i in range(3):
        (j.dest / "dbz3_freecam.req").write_text(str(i), encoding="ascii")
        j.log(rf"camara libre: prueba pose {i + 1}", 20)
        dormir(0.6)
        j.captura(f"freecam_0{i + 1}")


def _batalla(j, par):
    # DBZ3_TEST_BATTLE (src/hub.cpp): 3 s despues del menu principal lanza el combate; RINGOUT lo acaba a los 5 s
    j.log(r"hub: combate nativo", 30)
    j.log(r"tag: empieza un combate", 40)
    if "tag: combate acabado" in j.texto_log():
        # El arranque puede observar el menu solo tras el combate automatico.
        # Exigir la evidencia del estado 4 y no etiquetar el menu como foto de combate.
        j.log(r"tag: prueba: estado del combate 4", 1)
        j.info("combate ya terminado durante el arranque; sin captura de pelea")
    elif par.get("espera"):
        dormir(float(par["espera"]))
        j.captura("01_combate")
    else:   # 1/11: por estado, no por tiempo: la intro dejaba solo el escenario; la pelea (estado 4) dura 5 s hasta el RINGOUT
        _esperar_pelea(j, 90)
        dormir(1.0)
        j.captura("01_combate")
    j.log(r"tag: combate acabado", 40)
    # estados del combate (tagteam.cpp, con RINGOUT): 5 acabado, 6 pose del ganador, 7 menu final (Battle
    # Again? / Reselect Characters / Return to Main Menu, cursor en el primero; medido 2026-10-15). A
    # ciegas, una A antes de tiempo elegia la revancha con el PC cargado.
    j.log(r"tag: prueba: estado del combate 7", 40)
    # ronda 3: en los combates del HUB el menu final ya no sale (modos.cpp, sub_820FF750): sale solo al menu
    j.log(r"sin menu final", 20)
    j.log(r"hub: fin del combate nativo", 30)
    j.esperar_pantalla([5], 40)                         # vuelta al menu principal
    j.captura("02_vuelta_menu")


def _tactics_sonda(j, par):
    # dsTAC: combate nativo 1P vs COM (sin RINGOUT) con la sonda de combate encendida: el CSV de la copia
    # (logs/combate_sonda.csv) trae accion y codigo por cuadro de los dos luchadores. El COM ataca al jugador quieto,
    # asi que salen el golpe recibido (accion 20), la caida (25) y la victoria del ganador.
    j.log(r"hub: combate nativo", 90)
    _esperar_pelea(j, 120)
    j.info("pelea: sonda encendida")
    dormir(2.0)
    try:   # dsTAC: volcado de la tabla de animaciones del luchador (X+704, tres ranuras: n en +0x10, tabla en +0x14)
        b = leer(j.h, GBASE + 0x823D6CF4, 4)
        mgr = int.from_bytes(b, "big") if b and len(b) == 4 else 0
        out = ["mgr %08X" % mgr]
        for k in range(2):
            x = mgr + 2096 + 8240 * k
            b = leer(j.h, GBASE + x + 2320, 12)   # animador = X+0x650; ranuras de animacion = animador+0x2C0 = X+0x910
            ptrs = [int.from_bytes(b[i:i + 4], "big") for i in (0, 4, 8)] if b and len(b) == 12 else []
            out.append("lado %d X=%08X ranuras %s" % (k + 1, x, [hex(p) for p in ptrs]))
            for s, p in enumerate(ptrs):
                if not p:
                    continue
                hb = leer(j.h, GBASE + p + 0x10, 8)
                if not hb or len(hb) < 8:
                    continue
                n = int.from_bytes(hb[0:4], "big")
                tbl = int.from_bytes(hb[4:8], "big")
                out.append("  ranura %d n=%d tabla=%08X" % (s, n, tbl))
                for code in (0x24, 0x25, 0x2A, 0x2B, 0x2D, 0x48, 0x49, 0x54, 0x8A, 0x8D, 0x90, 0x9A, 0xA0, 0x2A0):
                    if code >= n:
                        continue
                    e = leer(j.h, GBASE + tbl + 4 * code, 4)
                    if not e or len(e) < 4:
                        continue
                    ep = int.from_bytes(e, "big")
                    if not ep:
                        continue
                    v = leer(j.h, GBASE + ep, 4)
                    if not v or len(v) < 4:
                        continue
                    bank = int.from_bytes(v[0:2], "big")
                    anim = int.from_bytes(v[2:4], "big")
                    out.append("    code %#04x -> entrada %08X banco %d anim %d" % (code, ep, bank, anim + 1))
        os.makedirs(r"E:/DBZ3HD_trabajo/tmp/dsTAC", exist_ok=True)
        open(r"E:/DBZ3HD_trabajo/tmp/dsTAC/tabla_anim.txt", "w", encoding="utf-8").write("\n".join(out))
        j.info("tabla de animaciones volcada")
    except Exception as ex:  # noqa: BLE001
        j.info("volcado de la tabla: %s" % ex)
    dormir(float(par.get("seg", "90")))
    j.captura("sonda_fin")


def _batalla_cara(j, par):
    # 1/11: como _heroe_pieza pero en un combate nativo (DBZ3_TEST_BATTLE): fotos seguidas mientras la sonda de cara esta enganchada
    j.log(r"hub: combate nativo", 30)
    j.log(r"dbz3 cinematica: sonda de cara", 40)
    for k in range(int(par.get("cara_fotos", "6"))):
        j.captura(f"h_cara_frente_{k:02d}")
        dormir(0.15)


def _heroe_creador(j, par):
    # 1/11: la fila Scouter del creador existe y tiene efecto (ficha.scouter + vista previa)
    # R15: entrada propia del Heroe; no depende de las filas opcionales del HUB.
    j.log(r"modos: prueba: Modo Heroe", 60)
    j.log(r"Create abierto", 30)
    dormir(1.0)
    j.captura("a_creador")
    if par.get("acc"):   # CAC-07a: --par acc=N: fila Accesorio (la 10.a de Create en B3), N pasos a la derecha
        for _ in range(9):
            j.tecla("S", 350)
        for _ in range(int(par["acc"])):
            j.tecla("D", 400)
        dormir(float(par.get("vista", "25")))            # la vista previa de la ficha se rehace con el accesorio
        j.captura("b_accesorio")
        for k in range(3):                               # RT: otras vistas (derecha, espalda, izquierda)
            j.tecla("E", 150)
            dormir(1.5)
            j.captura("b_accesorio_vista%d" % (k + 1))
        if par.get("confirmar") == "1":
            j.tecla("3", 1500)
            j.captura("d_confirmado")
            dormir(float(par.get("montaje", "60")))
        return
    if par.get("quitar"):   # CAC-07: --par traje=N --par quitar=PARTE: fila "Quitar pieza" (la 10.a de Create en B3)
        for _ in range(int(par.get("traje", "0"))):
            j.tecla("D", 400)
        dormir(float(par.get("vista", "8")))             # malla del traje nuevo
        for _ in range(int(par.get("filas", "9"))):
            j.tecla("S", 350)
        for _ in range(int(par["quitar"])):
            j.tecla("D", 250)
        dormir(0.3)
        j.captura("b_parte_parpadea_1")
        dormir(0.4)
        j.captura("b_parte_parpadea_2")
        j.tecla("Space", 600)
        j.tecla("W", 600)                                # fuera de la fila: sin parpadeo
        dormir(1.0)
        j.captura("c_parte_quitada")
        j.log(r"Create: tira %s oculta" % par["quitar"], 10)
        if par.get("confirmar") == "1":   # R1 (tecla 3) = Confirmar: guarda cac.toml y monta mods/heroe_propio (--combate)
            j.tecla("3", 1500)
            j.captura("d_confirmado")
            dormir(float(par.get("montaje", "60")))
        return
    if par.get("propias"):   # CACPIEZAS 29/11: --par propias=PASOS,PASOS,... filas de piezas de raza tras el conjunto nativo
        # (--env DBZ3_TEST_HEROE_RAZA=R --env DBZ3_TEST_HEROE_CUERPO=C --env DBZ3_TEST_CFG=dbz3_cac_piezas_raza=true)
        for _ in range(int(par.get("filas", "2"))):     # 0 traje, 1 conjunto nativo; la 2 es la primera pieza propia
            j.tecla("S", 350)
        for k, pasos in enumerate(par["propias"].split(",")):
            if k:
                j.tecla("S", 350)
            for _ in range(int(pasos)):
                j.tecla("D", 400)
            if int(pasos):
                j.log(r"pieza propia ", 20)
            dormir(float(par.get("vista", "12")))         # la vista previa se rehace con la pieza
            j.captura("p%d_fila%d" % (k + 1, k + 1))
        dormir(float(par.get("final", "45")))           # las vistas previas (10-20 s cada una) llegan en cola
        j.captura("r_final_frente")
        for k in range(int(par.get("vistas", "2"))):     # RT: derecha, espalda
            j.tecla("E", 150)
            dormir(1.5)
            j.captura("q_vista%d" % (k + 1))
        if not j.vivo():
            raise Fallo("el juego se cerro en el creador")
        return
    for _ in range(int(par.get("filas", "10"))):
        j.tecla("S", 350)
    j.captura("b_fila_scouter")
    j.tecla("D", 600)
    dormir(float(par.get("vista", "6")))                 # la vista previa se rehace
    j.captura("c_scouter_on")
    for k in range(int(par.get("vistas", "0"))):        # XV2RAZAS: RT (teclado E) = vista siguiente: derecha, espalda, izquierda
        j.tecla("E", 150)
        dormir(1.5)
        j.captura("d_vista%d" % (k + 1))


def _heroe_exportar(j, par):
    # 1.5.6: creador del Heroe > fila de botones (W da la vuelta) > Exportar (4.o boton) > A: mods/heroe_<nombre> + exportar.json.
    dormir(2.5)
    j.tecla("W", 1200)
    j.tecla("Space", 3500)                              # HUB
    for _ in range(5):
        j.tecla("S", 450)
    j.tecla("Space", 2500)                              # selector de retos
    for _ in range(3):
        j.tecla("S", 700)
    j.tecla("Space", 2500)                              # DBZ3_TEST_HEROE_ABRIR=2: entra directo en el creador
    j.tecla("W", 600)                                   # de la primera fila a la de botones
    for _ in range(4):
        j.tecla("D", 400)
    j.captura("a_boton_exportar")                       # el aviso legal en la linea de ayuda
    j.tecla("Space", 600)
    dormir(1.0)
    j.captura("b_exportando")
    j.log(r"exportar como personaje: ok \(mod heroe_", float(par.get("seg", "240")))
    dormir(1.0)
    j.captura("c_exportado")


def _tienda(j, par):
    # HUB > Supervivencia > "Supervivencia con tienda": el primer combate se gana por ring out (DBZ3_TEST_RINGOUT) y
    # entre combates sale la tienda con las piezas de la Skill Shop del juego (botellas, caja de Zenie).
    dormir(2.5)
    j.tecla("W", 1200)
    j.tecla("Space", 3500)                              # HUB
    for _ in range(4):                                  # tagteam .. supervivencia
        j.tecla("S", 450)
    j.tecla("Space", 2500)                              # selector de retos
    j.tecla("S", 700)                                   # Supervivencia con tienda
    j.captura("a_selector")
    j.tecla("Space", 3500)
    if "partida reanudada entre combates" not in j.texto_log():   # sin partida a medias: se gana el primero
        j.tecla_hasta_log("Space", r"hub: combate nativo", 4, 4)
        j.log(r"rival fuera del ring", 90)
        j.log(r"hub: fin del combate nativo", 40)
        dormir(5)
    j.captura("b_tienda")
    j.tecla("Space", 1500)                              # compra la cura (o avisa de que no se puede)
    j.captura("c_tienda_compra")


def _hub_lab(j, par):
    # HUB con el fondo propio y sin tiras doradas; Laboratorio (entrada 7) con su fondo y el selector de luchador y
    # rival (izquierda/derecha en las filas 0 y 1). B vuelve al HUB.
    dormir(2.5)
    j.tecla("W", 1200)                                  # fila HUB (la ultima del menu principal)
    j.tecla("Space", 3500)                              # pantalla HUB (cursor en Tag Team)
    j.captura("a_hub")
    for _ in range(7):                                  # tagteam .. laboratorio
        j.tecla("S", 450)
    j.captura("b_hub_lab")
    j.tecla("Space", 2500)
    j.captura("c_lab")
    j.tecla("D", 700)                                   # luchador siguiente
    j.tecla("D", 700)
    j.captura("d_lab_luchador")
    j.tecla("S", 500)
    j.tecla("D", 700)                                   # rival siguiente
    j.captura("e_lab_rival")
    j.tecla("Backspace", 2000)
    j.captura("f_vuelta_hub")


def _tactics_sin_b2(p):
    # sinb2=1: sin ninguna ISO de PS2 en la configuracion (Dragon Tactics solo usa datos de B3 HD)
    # DBZ3_TEST_TACTICS_PRUEBA: la partida se guarda en hub_tactics_prueba.toml (nunca en la del jugador) y no ofrece "Continuar"
    # idioma=N (H8): idioma del juego para la prueba (5 espanol, 4 frances...; REX_DBZ3_LANGUAGE)
    return dict({"DBZ3_TEST_TACTICS_PRUEBA": "1", "DBZ3_TEST_TACTICS_ABRIR": "1"}, **({"DBZ3_PS2_GAMES": r"E:\DBZ3HD_trabajo\tmp\sin_isos"} if p.get("sinb2") == "1" else {}),
                **({"REX_DBZ3_LANGUAGE": p["idioma"]} if p.get("idioma") else {}), **({"REX_DBZ3_UI_LANGUAGE": p["ui"]} if p.get("ui") else {}))


def _tactics_reducir(j, nombre):
    # captura a escala 0,5 (la de las pruebas de Dragon Tactics)
    png = j.captura(nombre)
    if Image and png.suffix == ".png":
        with Image.open(png) as im:
            im.resize((im.width // 2, im.height // 2)).save(png)


def _tactics_abrir(j):
    # R12: evento privado del proceso; no depende de filas, paginas ni modos activos.
    abrir = K32.OpenEventW
    abrir.argtypes = [wt.DWORD, wt.BOOL, wt.LPCWSTR]
    abrir.restype = wt.HANDLE
    senal = K32.SetEvent
    senal.argtypes = [wt.HANDLE]
    senal.restype = wt.BOOL
    antes = len(re.findall(r"tactics: arena abierta", j.texto_log()))
    h = abrir(0x0002, False, "Local\\DBZ3_TACTICS_ABRIR_%d" % j.proc.pid)
    if not h:
        raise Fallo("falta el canal de apertura Tactics (exe R12 y DBZ3_TEST_TACTICS_ABRIR=1)")
    try:
        if not senal(h):
            raise Fallo("no se pudo solicitar la apertura directa de Tactics")
    finally:
        K32.CloseHandle(h)
    j.log(r"(?:tactics: arena abierta[\s\S]*?){%d}" % (antes + 1), seg=60)


def _tactics_entrada(j, par):
    # Dragon Tactics T6: abre y cierra la arena n veces seguidas desde el menu principal (DBZ3_TEST_TACTICS_ENTRADA, hilo de
    # prueba de tactics/entrada.cpp) con una captura a escala 0,5 de la primera arena; ningun ciclo puede quedarse sin llegar a ella.
    n = int(par.get("n", "20"))
    dormir(3)
    j.log(r"tactics: precarga de [0-9]+ figuras", seg=300)
    j.log(r"tactics: tablero sobre el escenario", seg=120)   # el combate de fondo (Torneo) tarda en cargar
    dormir(1.5)
    _tactics_reducir(j, "a_arena")
    j.log(r"tactics prueba: %d ciclos hechos" % n, seg=60 * n)
    if re.search(r"SIN LLEGAR A LA ARENA|tactics: No se pudo|tardando demasiado", j.texto_log()):
        raise Fallo("algun ciclo no llego a la arena")
    if len(re.findall(r"tactics: arena cerrada", j.texto_log())) != n:
        raise Fallo("las aperturas y los cierres no coinciden")


def _tactics_hoja_tam(j, par):
    # subTAC: hoja de tamanos con todos los luchadores del catalogo (DBZ3_TEST_TACTICS_HOJA=1 proporcion real, 2 = criterio anterior)
    modo = par.get("modo", "1")
    j.log(r"tactics hoja: lista", seg=900)
    dormir(1.0)
    png = j.captura("hoja_%s" % modo)
    os.makedirs(r"E:/DBZ3HD_trabajo/tmp/subTAC", exist_ok=True)
    shutil.copyfile(png, r"E:/DBZ3HD_trabajo/tmp/subTAC/hoja_modo%s.png" % modo)


def _survivors_prueba(j, par):
    # Dragon Budokai Survivors (prueba tecnica, src/survivors/prueba.cpp): DBZ3_TEST_SURVIVORS=auto recorre N = 100, 300, 600, 1000, 2000 (10 s cada uno).
    # Una captura (a escala 0,5) a mitad de los tramos N=300 y N=1000; carga de GPU 3D del proceso por tramo (contador de Windows, "n/d" si
    # falla); al ver "survivors prueba: fin" deja las lineas de medida + GPU en E:/DBZ3HD_trabajo/tmp/survivors/medidas.txt con las capturas.
    dest = Path(r"E:/DBZ3HD_trabajo/tmp/survivors")
    dest.mkdir(parents=True, exist_ok=True)
    estado = {"N": None, "fin": False}
    gpu = {}
    contador = r"\GPU Engine(pid_%d_*engtype_3D)\Utilization Percentage" % j.proc.pid

    def muestrear():
        while not estado["fin"] and j.vivo():
            n = estado["N"]
            try:
                r = subprocess.run(["powershell", "-NoProfile", "-Command",
                                    "((Get-Counter '%s' -ErrorAction Stop).CounterSamples | Measure-Object CookedValue -Sum).Sum" % contador],
                                   capture_output=True, text=True, timeout=20)
                v = float(r.stdout.strip().replace(",", "."))
                if n is not None and n == estado["N"]:
                    gpu.setdefault(n, []).append(v)
            except Exception:
                pass
            time.sleep(1.0)

    threading.Thread(target=muestrear, daemon=True).start()
    j.log(r"survivors prueba: tramo N=", seg=900)            # la primera vez genera el modelo y los clips de B3 (minutos)
    pendientes = {"300", "1000"}
    tope = time.time() + 240
    while True:
        t = j.texto_log()
        tramos = re.findall(r"survivors prueba: tramo N=(\d+)", t)
        if tramos:
            estado["N"] = tramos[-1]
        if "survivors prueba: fin" in t:
            break
        if not j.vivo():
            raise Fallo("el juego se cerro antes de 'survivors prueba: fin'")
        if time.time() > tope:
            raise Fallo("sin 'survivors prueba: fin' en 240 s")
        if estado["N"] in pendientes:
            pendientes.discard(estado["N"])
            dormir(5.0)
            png = j.captura("survivors_N%s" % estado["N"])
            out = dest / ("survivors_N%s.png" % estado["N"])
            if Image and png.suffix == ".png":
                with Image.open(png) as im:
                    im.resize((im.width // 2, im.height // 2)).save(out)
            else:
                shutil.copyfile(png, out.with_suffix(png.suffix))
        time.sleep(0.5)
    estado["fin"] = True
    lineas = re.findall(r"^.*dbz3 survivors (?:prueba|horno):.*$", t, re.M)
    with open(dest / "medidas.txt", "w", encoding="utf-8") as f:
        f.write("# %s  %s\n" % (ts(), j.nombre))
        f.write("\n".join(l.rstrip() for l in lineas) + "\n")
        for n in ("100", "300", "600", "1000", "2000"):
            v = gpu.get(n, [])
            f.write("gpu N=%s 3d_pct=%s muestras=%d\n" % (n, "%.1f" % (sum(v) / len(v)) if v else "n/d", len(v)))
    j.info("survivors: medidas en %s" % (dest / "medidas.txt"))


_SURVIVORS_MVP = Path(r"E:/DBZ3HD_trabajo/tmp/survivors_mvp")


def _survivors_foto(j, nombre):
    # captura reducida a 0,5 en E:/DBZ3HD_trabajo/tmp/survivors_mvp
    _SURVIVORS_MVP.mkdir(parents=True, exist_ok=True)
    png = j.captura("survivors_" + nombre)
    out = _SURVIVORS_MVP / ("%s.png" % nombre)
    if Image and png.suffix == ".png":
        with Image.open(png) as im:
            im.resize((im.width // 2, im.height // 2)).save(out)
    else:
        shutil.copyfile(png, out.with_suffix(png.suffix))


def _survivors_registro(j, nombre):
    _SURVIVORS_MVP.mkdir(parents=True, exist_ok=True)
    lineas = re.findall(r"^.*dbz3 survivors:.*$", j.texto_log(), re.M)
    with open(_SURVIVORS_MVP / nombre, "w", encoding="utf-8") as f:
        f.write("# %s  %s\n" % (ts(), j.nombre))
        f.write("\n".join(l.rstrip() for l in lineas) + "\n")


def _survivors_partida(j, par):
    # Dragon Budokai Survivors MVP (src/survivors/modo.cpp) con DBZ3_TEST_SURVIVORS_AUTO=1: se abre solo al llegar al menu, elige PERSONAJE y juega
    # con piloto (DURA comprime la partida) hasta los resultados. Capturas 0,5: eleccion, una subida de nivel, mitad, jefe y resultados.
    # PASS = "fin resultado=" en el registro.
    dura = float(par.get("dura", "120"))
    j.log(r"survivors: eleccion de personaje", seg=900)      # la primera vez genera los modelos y los clips de B3 (minutos)
    dormir(0.8)
    _survivors_foto(j, "1_eleccion")
    if not par.get("escenario"):                            # tanda 4: el mapa de escenarios (el piloto elige la llanura a los 2 s)
        j.log(r"survivors: mapa", seg=30)
        dormir(1.2)
        _survivors_foto(j, "1b_mapa")
    j.log(r"survivors: partida empezada personaje=", seg=60)
    t0 = time.time()
    hecho = set()
    tope = t0 + dura * 4 + 180
    while True:
        t = j.texto_log()
        if "survivors: fin resultado=" in t:
            break
        if not j.vivo():
            raise Fallo("el juego se cerro antes de 'fin resultado='")
        if time.time() > tope:
            raise Fallo("sin 'survivors: fin resultado=' en %.0f s" % (tope - t0))
        if "nivel" not in hecho and re.search(r"survivors: nivel \d+ opciones=", t):
            hecho.add("nivel")
            dormir(0.6)                                     # entra la animacion de las tarjetas (el piloto espera 1,5 s en las primeras)
            _survivors_foto(j, "2_subida_nivel")
        elif "mitad" not in hecho and time.time() - t0 >= dura * 0.5:
            hecho.add("mitad")
            _survivors_foto(j, "3_mitad")
        elif "jefe" not in hecho and "survivors: jefe aparece" in t:
            hecho.add("jefe")
            dormir(2.5)
            _survivors_foto(j, "4_jefe")
        elif "tecnica" not in hecho and "survivors: anim jugador clip=3" in t:   # pose de tecnica de B3 con su efecto del juego
            hecho.add("tecnica")
            dormir(0.15)
            _survivors_foto(j, "6_tecnica")
        elif "especial" not in hecho and re.search(r"survivors: recogido (?!gema)\w+", t):   # tanda 3: objeto especial (capsula, iman, bomba, reloj, zeni, cofre)
            hecho.add("especial")
            dormir(0.2)
            _survivors_foto(j, "7_recogido_" + re.search(r"survivors: recogido (?!gema)(\w+)", t).group(1))
        time.sleep(0.3)
    try:                                                    # el final: se ve la derrota/victoria del jugador y despues los resultados
        j.log(r"survivors: pantalla de resultados", seg=10)
    except Fallo:
        pass                                                # exe anterior a la animacion del final
    dormir(1.5)
    _survivors_foto(j, "5_resultados")
    _survivors_registro(j, "registro_partida.txt")
    j.info("survivors: %s" % re.search(r"survivors: fin resultado=.*$", j.texto_log(), re.M).group(0))
    t = j.texto_log()
    for patron, que in ((r"survivors: fx nativo=", "efectos del juego (fx nativo=)"), (r"survivors: caido tipo=", "enemigos cayendo (caido)"),
                        (r"survivors: escenario=\w+ dificultad=\d", "escenario y dificultad (escenario=)"),
                        (r"survivors: anim jugador clip=3", "pose de tecnica (anim jugador clip=3)")):
        if not re.search(patron, t):
            raise Fallo("sin %s en el registro" % que)
    j.info("survivors: fx nativos: %s" % ", ".join(sorted(set(re.findall(r"survivors: fx nativo=(\w+)", t)))))
    j.info("survivors: %s" % (re.findall(r"survivors: estado .*fx_ms=.*$", t, re.M) or ["sin linea de estado con fx_ms"])[-1])


def _survivors_mando(j, par):
    # Dragon Budokai Survivors MVP SIN piloto (DBZ3_TEST_SURVIVORS_MANDO=1: se abre solo al llegar al menu): elige personaje con el mando emulado
    # (D = derecha, Space = A) y mantiene D 3 s. PASS si la x del jugador ("jugador x=... y=...", cada segundo) avanza y alguna tecnica hace dano.
    j.log(r"survivors: eleccion de personaje", seg=900)
    dormir(1.0)

    def pulsar(k, cod):   # como _tactics_pulsar: el juego anota cada boton nuevo ("survivors: pad XXXX"); se repite si se pierde
        patron = r"survivors: pad %04x" % cod
        for intento in range(6):
            antes = len(re.findall(patron, j.texto_log()))
            j.tecla(k + " %d" % (350 + 150 * intento), 700 + 150 * intento)
            dormir(0.15)
            if len(re.findall(patron, j.texto_log())) > antes:
                return
        raise Fallo("la pulsacion %s no llego al juego tras 6 intentos" % k)

    pulsar("D", 0x0008)
    pulsar("Space", 0x1000)
    j.log(r"survivors: mapa", seg=10)                      # tanda 4: tras el luchador, el mapa (la llanura ya elegida)
    pulsar("Space", 0x1000)
    # El motor rellena personaje={} y después escribe semilla=; exigir el ID exacto.
    j.log(r"survivors: partida empezada personaje=(?:vegeta) semilla=", seg=20)
    dormir(2.0)
    xs = lambda: [float(x) for x in re.findall(r"survivors: jugador x=(-?[\d.]+) y=", j.texto_log())]
    antes = xs()
    j.tecla("D 3000", 4000)
    dormir(1.5)
    despues = xs()
    if not antes or len(despues) <= len(antes):
        raise Fallo("sin lineas 'jugador x=' nuevas")
    dx = max(despues[len(antes):]) - antes[-1]
    j.info("survivors: el jugador avanzo %.2f en x con D 3 s" % dx)
    if dx < 3.0:
        raise Fallo("el jugador no se movio a la derecha (dx=%.2f)" % dx)
    for _ in range(40):   # el dano tarda lo que tardan los enemigos en llegar
        if re.search(r"survivors: jugador x=\S+ y=\S+ derrotados=\d+ dano=[1-9]", j.texto_log()):
            break
        dormir(1.0)
    else:
        raise Fallo("ninguna tecnica hizo dano en 40 s")
    _survivors_foto(j, "mando")
    _survivors_registro(j, "registro_mando.txt")


def _survivors_zoom(j, par):
    # Zoom de Dragon Budokai Survivors (usuario 11/11): con piloto, captura a 1,5 (de serie), a 1,0 (Av Pag) y a 2,2 (Re Pag, 4 fotos seguidas
    # para cazar una pose de tecnica y enemigos cayendo). PASS si el registro dice zoom=1.0x y zoom=2.x.
    j.log(r"survivors: partida empezada personaje=", seg=900)
    dormir(float(par.get("espera", "25")))
    _survivors_foto(j, "zoom_15")
    # flechas = palanca derecha del mando emulado (dbz3_keybind_rstick_*); Re Pag / Av Pag inyectadas no llegan a ImGui (medido 11/11)
    j.tecla("Down 1500", 2200)
    _survivors_foto(j, "zoom_10")
    j.tecla("Up 3000", 3600)
    for i in range(int(par.get("fotos", "4"))):   # --par fotos=N (12/11: lamina de efectos)
        _survivors_foto(j, "zoom_22_%d" % i)
        dormir(float(par.get("paso", "0.5")))
    _survivors_registro(j, "registro_zoom.txt")
    t = j.texto_log()
    if not re.search(r"survivors: zoom=1\.[01]", t) or not re.search(r"survivors: zoom=2\.", t):
        raise Fallo("el zoom no llego a 1,0 y a 2,x con Av Pag / Re Pag (mira registro_zoom.txt)")


def _survivors_contar_hasta(j, k, patron, intentos=5, seg=3.0, espera=600):
    # pulsa k (mando emulado) hasta que `patron` salga en el registro UNA vez mas que antes (no vale la de una pulsacion anterior)
    for _ in range(intentos):
        antes = len(re.findall(patron, j.texto_log()))
        j.tecla(k, espera)
        fin = time.time() + seg
        while time.time() < fin:
            if len(re.findall(patron, j.texto_log())) > antes:
                return
            time.sleep(0.2)
    raise Fallo("'%s' x%d y el registro sigue sin una '%s' nueva" % (k, intentos, patron))


def _survivors_hub(j, par):
    # Dragon Budokai Survivors por el HUB (ajuste dbz3_survivors encendido en el toml de la copia): fila HUB > pantalla HUB > fila "Dragon Budokai Survivors"
    # (la ultima: --par abajo=N filas desde la primera si no lo es) > elegir luchador > 5 s > Start (pausa, captura) > Start (continuar) >
    # Start > abajo > A ("Salir al HUB") > el HUB vuelve a dibujarse. PASS si el registro tiene cada paso y "HUB dibujado de nuevo".
    # --par teclado=1: ademas, zoom con Re Pag / Av Pag REALES (WM_KEYDOWN; roba el foco un momento): "zoom por teclado" en el registro.
    dormir(2.5)
    j.tecla("W", 1200)                                  # fila HUB (la ultima del menu principal)
    j.tecla("Space", 3500)                              # pantalla HUB (cursor en la primera)
    for _ in range(int(par.get("abajo", "0"))):
        j.tecla("S", 450)
    if par.get("abajo", "0") == "0":
        j.tecla("W", 600)                               # de la primera pasa a la ultima (Survivors se registra la ultima)
    _survivors_foto(j, "hub_1_fila")
    j.tecla("Space", 1500)
    try:
        j.log(r"survivors: abierto", seg=15)
    except Fallo:
        modo = re.findall(r"dbz3 hub: modo (\w+)", j.texto_log())
        raise Fallo("la fila elegida no era Dragon Budokai Survivors (modo %s): prueba --par abajo=N" % (modo[-1] if modo else "ninguno"))
    j.log(r"survivors: (?:cargado|eleccion de personaje)", seg=900)  # la primera vez genera los modelos (minutos)
    dormir(1.0)
    # V2 sin piloto abre la portada, no la eleccion. A confirma "Jugar"; en el menu clasico ya estamos en la eleccion.
    if not re.search(r"survivors: eleccion de personaje", j.texto_log()):
        _survivors_foto(j, "hub_1_portada")
        _survivors_contar_hasta(j, "Space", r"survivors: eleccion de personaje")
    _survivors_contar_hasta(j, "Space", r"survivors: partida empezada personaje=")
    dormir(5.0)
    _survivors_contar_hasta(j, "Return", r"survivors: pausa t=")       # Start
    dormir(0.5)
    _survivors_foto(j, "hub_2_pausa")
    _survivors_contar_hasta(j, "Return", r"survivors: continuar t=")   # Start en la pausa: sigue
    dormir(1.0)
    if par.get("teclado") == "1":
        j.tecla_real("PageUp", 900)
        j.tecla_real("PageDown", 500)
        dormir(0.5)
        if not re.search(r"survivors: zoom por teclado", j.texto_log()):
            raise Fallo("Re Pag / Av Pag reales no movieron el zoom (sin 'zoom por teclado')")
    for intento in range(3):                            # pausa > abajo > A; si el abajo se pierde, A es "Continuar": otra vez
        _survivors_contar_hasta(j, "Return", r"survivors: pausa t=")
        dormir(0.4)
        j.tecla("S", 500)
        antes = len(re.findall(r"survivors: continuar t=", j.texto_log()))
        j.tecla("Space", 800)
        fin = time.time() + 4
        while time.time() < fin and "survivors: salir al hub" not in j.texto_log():
            time.sleep(0.2)
        if "survivors: salir al hub" in j.texto_log():
            break
        if len(re.findall(r"survivors: continuar t=", j.texto_log())) <= antes:
            raise Fallo("ni 'salir al hub' ni 'continuar' tras A en la pausa")
    else:
        raise Fallo("no se llego a 'Salir al HUB' en 3 intentos")
    j.log(r"survivors: cerrado \(vuelve al HUB\)", seg=70)   # con el sonido de combate, espera a que acabe el combate de fondo
    j.log(r"survivors: HUB dibujado de nuevo", seg=20)
    dormir(1.0)
    _survivors_foto(j, "hub_3_vuelta")
    _survivors_registro(j, "registro_hub.txt")


def _survivors_derrota(j, par):
    # Dragon Budokai Survivors sin piloto y SIN moverse (MANDO=1, DURA comprime: de serie 60 s): A en cada subida de nivel, hasta "fin resultado=derrota";
    # capturas de la pose de derrota y de los resultados; A ("otra partida") y PASS si sale otra "partida empezada".
    dura = float(par.get("dura", "240"))
    j.log(r"survivors: eleccion de personaje", seg=900)
    dormir(1.0)
    _survivors_contar_hasta(j, "Space", r"survivors: partida empezada personaje=")
    t0, ult = time.time(), 0.0
    while True:
        t = j.texto_log()
        if "survivors: fin resultado=" in t:
            break
        if not j.vivo():
            raise Fallo("el juego se cerro antes de 'fin resultado='")
        if time.time() - t0 > dura * 4 + 180:
            raise Fallo("sin 'survivors: fin resultado=' en %.0f s" % (time.time() - t0))
        lineas = re.findall(r"^.*dbz3 survivors:.*$", t, re.M)
        # en la eleccion de mejora la partida espera a A: hay un "opciones=" mas reciente que el ultimo "pad 1000" (con MANDO=1 el registro
        # "jugador x=" cada segundo entierra esas lineas: no se mira solo la ultima)
        i_op = max([i for i, l in enumerate(lineas) if "opciones=" in l], default=-1)
        i_pad = max([i for i, l in enumerate(lineas) if "pad 1000" in l], default=-1)
        atascado = i_op > i_pad
        if atascado and time.time() - ult > 1.5:
            ult = time.time()
            dormir(0.4)
            j.tecla("Space", 300)
        time.sleep(0.3)
    m = re.search(r"survivors: fin resultado=(\w+)", j.texto_log())
    if m.group(1) != "derrota":
        raise Fallo("acabo en %s, no en derrota (prueba con menos --par dura)" % m.group(1))
    dormir(0.6)                                         # la derrota del luchador dura 1,9 s antes de los resultados
    _survivors_foto(j, "derrota_1_pose")
    j.log(r"survivors: pantalla de resultados", seg=15)
    dormir(1.0)
    _survivors_foto(j, "derrota_2_resultados")
    _survivors_contar_hasta(j, "Space", r"survivors: partida empezada personaje=")
    j.info("survivors: %s; otra partida empezada" % re.search(r"survivors: fin resultado=.*$", j.texto_log(), re.M).group(0))
    _survivors_registro(j, "registro_derrota.txt")


def _survivors_tienda_env(p):
    # entorno de survivors_tienda: sin piloto, zeni de prueba y un archivo de progreso de PRUEBA nuevo (se borra el anterior aqui, antes de
    # lanzar el juego); ESCENARIO salta el mapa
    ruta = _SURVIVORS_MVP / "progreso_tienda_prueba.toml"
    _SURVIVORS_MVP.mkdir(parents=True, exist_ok=True)
    for f in (ruta, Path(str(ruta) + ".bak"), Path(str(ruta) + ".tmp")):
        if f.exists():
            f.unlink()
    return {"DBZ3_TEST_SURVIVORS_MANDO": "1", "DBZ3_TEST_SURVIVORS_ZENI": p.get("zeni", "2000"), "DBZ3_TEST_SURVIVORS_GUARDADO": str(ruta),
            "DBZ3_TEST_SURVIVORS_ESCENARIO": p.get("escenario", "llanura"), "DBZ3_TEST_SURVIVORS_DURA": p.get("dura", "120"),
            "DBZ3_TEST_SURVIVORS_SEMILLA": p.get("semilla", "2024"), "DBZ3_TEST_SURVIVORS_SIN_SONIDO": "1"}


def _survivors_tienda(j, par):
    # Dragon Budokai Survivors, tienda de zeni (tanda 4) con el mando emulado: Y (tecla P) abre la tienda, A compra la primera mejora (vida),
    # derecha + A la segunda (velocidad), captura, Y vuelve, A empieza la partida (ESCENARIO salta el mapa). PASS si el registro tiene las
    # dos compras, la partida las aplica ("mejoras permanentes vida=1 velocidad=1", vida_max sube) y el archivo de prueba las guarda.
    j.log(r"survivors: eleccion de personaje", seg=900)
    dormir(1.0)

    def pulsar(k, cod):   # como en survivors_mando: el juego anota cada boton nuevo ("survivors: pad XXXX"); se repite si se pierde
        patron = r"survivors: pad %04x" % cod
        for intento in range(6):
            antes = len(re.findall(patron, j.texto_log()))
            j.tecla(k + " %d" % (350 + 150 * intento), 700 + 150 * intento)
            dormir(0.15)
            if len(re.findall(patron, j.texto_log())) > antes:
                return
        raise Fallo("la pulsacion %s no llego al juego tras 6 intentos" % k)

    pulsar("P", 0x8000)                                     # Y: tienda
    j.log(r"survivors: tienda abierta zeni=", seg=10)
    dormir(0.8)
    pulsar("Space", 0x1000)                                 # A: comprar la primera (vida)
    j.log(r"survivors: tienda compra \w+ nivel=1 zeni=", seg=10)
    pulsar("D", 0x0008)
    pulsar("Space", 0x1000)                                 # A: comprar la segunda
    dormir(0.6)
    compras = re.findall(r"survivors: tienda compra (\w+) nivel=(\d) zeni=(\d+)", j.texto_log())
    if len(compras) < 2:
        raise Fallo("no hay dos compras en el registro (%s)" % compras)
    _survivors_foto(j, "tienda")
    pulsar("P", 0x8000)                                     # Y: volver a la eleccion
    j.log(r"survivors: eleccion de personaje", seg=10)
    pulsar("Space", 0x1000)                                 # A: empezar (ESCENARIO salta el mapa)
    j.log(r"survivors: partida empezada personaje=", seg=20)
    dormir(3.0)
    _survivors_foto(j, "tienda_partida")
    t = j.texto_log()
    m = re.search(r"survivors: mejoras permanentes (.*?) vida_max=(\d+)", t)
    if not m:
        raise Fallo("sin la linea 'mejoras permanentes' al empezar")
    for ident, nivel, _ in compras[:2]:
        if "%s=%s" % (ident, nivel) not in m.group(1):
            raise Fallo("la mejora %s=%s no se aplica en la partida (%s)" % (ident, nivel, m.group(0)))
    ruta = _SURVIVORS_MVP / "progreso_tienda_prueba.toml"
    texto = ruta.read_text(encoding="utf-8") if ruta.exists() else ""
    if not re.search(r"mejoras = \[1, 1", texto):
        raise Fallo("el archivo de prueba %s no guarda las compras: %r" % (ruta, texto[:200]))
    j.info("survivors: compras %s; %s; escenario %s" % (compras[:2], m.group(0), re.search(r"survivors: escenario=\S+ dificultad=\d", t).group(0)))
    _survivors_registro(j, "registro_tienda.txt")


def _tactics_hub(j, par):
    # R12: apertura directa de la arena > B vuelve al HUB. No acredita el orden de filas.
    _tactics_abrir(j)
    j.log(r"tactics: arena abierta", seg=45)   # H10: si los toques del HUB se pierden con carga, se cae al Duelo: falla rapido en vez de esperar 300 s
    if par.get("fondo"):
        _tactics_reducir(j, "a2_carga")                 # subTAC: pantalla de carga con el fondo propio (fondo_duelo), que nadie habia visto
    j.log(r"tactics: precarga de [0-9]+ figuras|No se pudo preparar", seg=300)
    if re.search(r"No se pudo preparar", j.texto_log()):
        _tactics_reducir(j, "b_error")
        raise Fallo("la precarga dio error (b_error.png)")
    j.log(r"tactics: tablero sobre el escenario", seg=120)
    dormir(float(par.get("espera", "1")))               # espera=6: el cuadro 120 saca las metricas al log
    _tactics_reducir(j, "b_arena")
    j.tecla("Backspace", 600)                           # la primera B pide confirmar; la segunda (en 3 s) sale
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=10)
    _tactics_reducir(j, "c_vuelta_hub")


def _tactics_sonido_env(p):
    env = dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_LADO="6", DBZ3_TEST_TACTICS_VEL=p.get("vel", "1"))
    if p.get("foco") == "1":
        env["DBZ3_TEST_CFG"] = env.get("DBZ3_TEST_CFG", "") + ";dbz3_tactics_medir_regimen=true"
    else:
        env["DBZ3_TEST_TACTICS_SIN_FOCO"] = "1"
    for par, key in (("sin", "DBZ3_TEST_TACTICS_SIN_SONIDO"), ("bancos", "DBZ3_TEST_BANCOS"), ("distintos", "DBZ3_TEST_TACTICS_DISTINTOS")):
        if p.get(par) == "1":
            env[key] = "1"
    return env


def _tactics_sonido(j, par):
    # Dragon Tactics H5: una ronda 6v6 (12 unidades) a la velocidad `vel` (1, 2 o 4) con los sonidos del juego (o sin ellos con --par sin=1) y
    # el ritmo del dibujo medido en el propio juego: FPS medio, peor cuadro y cuadros de mas de 25 ms; los sonidos que pasaron por la mezcla.
    if par.get("foco") == "1":
        j.enfocar()
    _tactics_entrar_demo(j)
    j.log(r"tactics: ritmo del combate: (\d+) cuadros", seg=240)
    if par.get("foco") == "1":
        j.log(r"tactics: regimen: calentamiento 2 s", seg=10)
    log = j.texto_log()
    if par.get("foco") == "1":
        regimen = re.findall(r"tactics: regimen: calentamiento 2 s, foco perdido (\d+) cuadros[^\n]*", log)
        if not regimen:
            raise Fallo("falta medicion en regimen (exe sin TACTICS-10)")
        muestras = re.findall(r"tactics: regimen:[^\n]*muestras (\d+)", log)
        if not muestras or any(int(n) == 0 for n in muestras):
            raise Fallo("medicion invalida: no hay muestras tras el calentamiento")
        if any(int(n) for n in regimen):
            raise Fallo("medicion invalida: se perdio el foco durante el combate")
        j.info(re.findall(r"tactics: regimen:[^\n]*", log)[-1])
    ritmo = re.findall(r"tactics: ritmo del combate: (\d+) cuadros, (\d+) FPS de media, peor cuadro ([\d.]+) ms, (\d+) cuadros de mas de 25 ms \((\d+) unidades\)", log)[-1]
    son = re.findall(r"tactics: sonidos: golpes (\d+) \(descartados (\d+)\), tecnicas (\d+) \((\d+)\), KO (\d+) \((\d+)\), como mucho (\d+) voces", log)[-1]
    if ritmo[4] != "12":
        raise Fallo("esperaba 12 unidades y salieron %s" % ritmo[4])
    if par.get("sin") != "1" and int(son[0]) + int(son[2]) + int(son[4]) == 0:
        raise Fallo("no sono ningun efecto: %s" % (son,))
    if par.get("sin") != "1":   # voces por unidad: al menos 3 unidades distintas con ids distintos (tactics_units.toml, voz)
        voces = re.findall(r"tactics: voz: (\w+) banco (\d+) id (\d+)", log)
        quien = {v[0] for v in voces}
        ids = {(v[1], v[2]) for v in voces}
        if len(quien) < 3 or len(ids) < 3:
            raise Fallo("voces por unidad: %d unidades y %d ids distintos (esperaba >= 3)" % (len(quien), len(ids)))
        # H7: cada personaje suena por SU banco de gritos (lang), no por el de Goku: >= 3 bancos distintos y al menos 3 cargados en ranuras libres
        bancos = {v[1] for v in voces}
        listas = set(re.findall(r"combate: voz: personaje (\d+) lista en la ranura (\d+)", log))
        if len(bancos) < 3:
            raise Fallo("voces por personaje: solo %d bancos distintos %s (esperaba >= 3)" % (len(bancos), sorted(bancos)))
        if len(listas) < 3:
            raise Fallo("voces por personaje: solo %d bancos propios cargados (esperaba >= 3)" % len(listas))
        if par.get("distintos") == "1":   # H8: 12 personajes distintos en la ronda; Goku y Vegeta suenan por las ranuras 3/4, los demas por ranuras libres
            dist = {a for a, _ in listas}
            j.info("H8 voces: 12 personajes en la ronda, %d con ranura propia cargada (%s) + 2 de fondo" % (len(dist), sorted(listas, key=lambda x: int(x[1]))))
            if len(dist) < 10:
                raise Fallo("H8: solo %d personajes con ranura propia (esperaba 10 + los 2 de fondo)" % len(dist))
        j.info("voces: %d gritos de %d unidades, %d (banco,id) distintos, bancos %s, %d cargados en ranuras libres; ej. %s" % (
            len(voces), len(quien), len(ids), sorted(bancos), len(listas), ", ".join("%s->%s/%s" % v for v in voces[:4])))
    j.info("%s x%s: %s cuadros, %s FPS de media, peor cuadro %s ms, %s de mas de 25 ms | sonaron golpes %s (descartados %s), tecnicas %s (%s), KO %s (%s), max %s voces" %
           ("sin sonido" if par.get("sin") == "1" else "con sonido", par.get("vel", "1"), *ritmo[:4], *son))
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=15)
    if par.get("despues"):   # H7: seguir unos segundos tras el cierre para ver en el log (bancos=1) que las ranuras de voz quedan sueltas
        dormir(float(par["despues"]))


def _tactics_entrar_demo(j):
    # HUB > Dragon Tactics con una ronda de demostracion (DBZ3_TEST_TACTICS_LADO): sin preparacion ni tutorial
    _tactics_abrir(j)
    j.log(r"tactics: arena abierta", seg=45)   # H10: si los toques del HUB se pierden con carga, se cae al Duelo: falla rapido en vez de esperar 300 s
    j.log(r"tactics: precarga de [0-9]+ figuras|No se pudo preparar", seg=300)
    if re.search(r"No se pudo preparar", j.texto_log()):
        raise Fallo("la precarga dio error")
    j.log(r"tactics: tablero sobre el escenario", seg=120)


def _tactics_ronda(j, par):
    # Dragon Tactics T11: una ronda 3 contra 3 a x1 y la misma (misma semilla) a x4 desde el HUB; resultado y huella del log =
    # los del test de simulacion (tactics_sim_test, "3v3:" con la semilla 2024). Capturas 0,5 a mitad del combate y del letrero.
    _tactics_abrir(j)
    j.log(r"tactics: arena abierta", seg=45)   # H10: si los toques del HUB se pierden con carga, se cae al Duelo: falla rapido en vez de esperar 300 s
    j.log(r"tactics: precarga de [0-9]+ figuras|No se pudo preparar", seg=300)
    if re.search(r"No se pudo preparar", j.texto_log()):
        raise Fallo("la precarga dio error")
    j.log(r"tactics: ronda 3v3 semilla 2024 a x1", seg=120)
    dormir(7)
    _tactics_reducir(j, "a_mitad_combate")
    fin = r"tactics: ronda 3v3 semilla 2024 fin: ganador (-?\d+) en (\d+) ticks, (\d+) eventos, huella ([0-9a-f]{8}) \(velocidad x(\d)\)"
    j.log(fin, seg=120)
    dormir(0.5)
    _tactics_reducir(j, "b_letrero_final")
    j.log(fin + r"[\s\S]*" + fin, seg=120)           # la repeticion a x4
    rondas = re.findall(fin, j.texto_log())
    if len(rondas) < 2 or rondas[0][4] != "1" or rondas[1][4] != "4":
        raise Fallo("no hay una ronda a x1 y otra a x4: %s" % rondas)
    if rondas[0][:4] != rondas[1][:4]:
        raise Fallo("x1 y x4 no dan la misma ronda: %s" % rondas)
    exe = R / "out" / "build" / "win-amd64-dual" / "tactics_sim_test.exe"
    out = subprocess.run([str(exe), "mod center hd", "E:/DBZ3HD_trabajo/tmp"], cwd=str(R), capture_output=True, text=True, errors="replace").stdout
    m = re.search(r"3v3: ganador (-?\d+) en (\d+) ticks \([\d.]+ s\), (\d+) eventos, huella ([0-9a-f]{8})", out)
    if not m or m.groups() != rondas[0][:4]:
        raise Fallo("el log %s no coincide con el test de simulacion %s" % (rondas[0][:4], m.groups() if m else None))
    j.info("ronda 3v3 semilla 2024: ganador %s, %s ticks, %s eventos, huella %s (x1 = x4 = test)" % rondas[0][:4])
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=10)


def _tactics_hoja(j, par):
    # Dragon Tactics H13: ronda 6v6 de demostracion con las unidades de --par ids=a,b,... (12) y el ki lleno al empezar: fotos seguidas (0,5)
    # de sus tecnicas. --par fotos=N pausa=S espera=S
    _tactics_abrir(j)
    j.log(r"tactics: arena abierta", seg=45)
    j.log(r"tactics: precarga de [0-9]+ figuras|No se pudo preparar", seg=300)
    if re.search(r"No se pudo preparar", j.texto_log()):
        raise Fallo("la precarga dio error")
    j.log(r"tactics: ronda 6v6 semilla [0-9]+ a x1", seg=120)
    dormir(float(par.get("espera", "1.5")))
    for i in range(int(par.get("fotos", "12"))):
        _tactics_reducir(j, "t%02d" % (i + 1))
        dormir(float(par.get("pausa", "0.35")))
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=10)


def _tactics_efectos(j, par):
    # Dragon Tactics H11: fotos seguidas del combate de la ronda 1 (a escala 0,5, ~0,6 s entre una y otra) para ver los destellos al golpe
    # (ya no parpadea la figura) y las tecnicas con las texturas de efectos del juego. Piloto automatico: una ronda.
    _tactics_abrir(j)
    j.log(r"tactics: arena abierta", seg=45)
    j.log(r"tactics: precarga de [0-9]+ figuras|No se pudo preparar", seg=300)
    if re.search(r"No se pudo preparar", j.texto_log()):
        raise Fallo("la precarga dio error")
    j.log(r"tactics: preparacion ronda 1:", seg=120)
    j.log(r"tactics: combate ronda 1:", seg=90)
    dormir(float(par.get("espera", "1.0")))
    for i in range(int(par.get("fotos", "14"))):
        _tactics_reducir(j, "f%02d" % (i + 1))
        dormir(float(par.get("pausa", "0.4")))
    j.log(r"tactics: partida ronda 1 fin", seg=240)


def _tactics_partida(j, par):
    # Dragon Tactics H3: partida contra el bot desde el HUB; el piloto automatico (DBZ3_TEST_TACTICS_AUTO=n, el mismo que juega el bot)
    # compra y coloca y juega n rondas seguidas. Capturas a escala 0,5 de la preparacion (con las compras hechas) y del combate; el log
    # debe traer n preparaciones y n resultados de ronda, iguales a una simulacion independiente con los mismos ajustes.
    n = int(par.get("n", "3"))
    _tactics_abrir(j)
    j.log(r"tactics: arena abierta", seg=45)   # H10: si los toques del HUB se pierden con carga, se cae al Duelo: falla rapido en vez de esperar 300 s
    j.log(r"tactics: precarga de [0-9]+ figuras|No se pudo preparar", seg=300)
    if re.search(r"No se pudo preparar", j.texto_log()):
        raise Fallo("la precarga dio error")
    j.log(r"tactics: preparacion ronda 1:", seg=120)
    j.log(r"tactics: tablero sobre el escenario", seg=120)
    dormir(1.5)
    _tactics_reducir(j, "a_preparacion_r1")             # tienda llena, banquillo vacio
    dormir(2.5)
    _tactics_reducir(j, "a2_compras_r1")                # tras las compras del piloto
    j.log(r"tactics: combate ronda 1:", seg=60)
    dormir(8)
    _tactics_reducir(j, "b_combate_r1")
    fin = r"tactics: partida ronda (\d+) fin: ganador (-?\d+) en (\d+) ticks, (\d+) eventos, huella ([0-9a-f]{8}) \(velocidad x1\), vida (\d+) / (\d+), dano (\d+) / (\d+)"
    for r in range(1, n + 1):
        j.log(fin.replace(r"(\d+) fin", "%d fin" % r), seg=240)
        if r == 1:
            dormir(0.5)
            _tactics_reducir(j, "c_letrero_r1")
        if r < n:
            j.log(r"tactics: preparacion ronda %d:" % (r + 1), seg=60)
            if r == 1:
                dormir(2)
                _tactics_reducir(j, "d_preparacion_r2")
    log = j.texto_log()
    rondas = re.findall(fin, log)
    if len(rondas) < n:
        raise Fallo("faltan resultados de ronda: %d de %d" % (len(rondas), n))
    for ron in rondas:
        if int(ron[5]) > 100 or int(ron[6]) > 100:
            raise Fallo("la vida de un entrenador sube de 100: %s" % (ron,))
    if len(re.findall(r"tactics: combate ronda", log)) < n:
        raise Fallo("faltan combates en el log")
    # R12: partida independiente sin render ni reloj, con los ajustes efectivos.
    # El banco antiguo imprime solo sus tres rondas con todas las mejoras apagadas.
    esperadas = re.findall(r"tactics referencia: ronda (\d+): ganador (-?\d+) huella ([0-9a-f]{8}) vida (\d+) / (\d+)", log)
    for ron, e in zip(rondas[:n], esperadas):
        if (ron[0], ron[1], ron[4], ron[5], ron[6]) != e:
            raise Fallo("la ronda %s del juego %s no coincide con la simulacion de referencia %s" % (ron[0], ron, e))
    if len(esperadas) < n:
        raise Fallo("la simulacion de referencia no dio %d rondas (DBZ3_TEST_TACTICS_REFERENCIA=N)" % n)
    j.info("%d rondas: %s" % (n, "; ".join("r%s ganador %s huella %s vida %s/%s" % (r[0], r[1], r[4], r[5], r[6]) for r in rondas[:n])))
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=10)
    if par.get("despues"):   # H7: ver en el log (DBZ3_TEST_BANCOS=1) que tras la partida no queda ninguna ranura de voz
        dormir(float(par["despues"]))


def _tactics_espiar(j, par):
    # Dragon Tactics H10: el raton sobre un jugador de la lista enseña su tablero (caras y estrellas); captura 0,5. Solo el cursor, ningun clic.
    _tactics_entrar(j)
    m = re.findall(r"tactics: zonas (\d+)x(\d+):", j.texto_log())[-1]
    W, H = int(m[0]), int(m[1])
    h = j.enfocar()
    rc = _RECT()
    U32.GetClientRect(h, ctypes.byref(rc))
    sx, sy = (rc.right - rc.left) / W, (rc.bottom - rc.top) / H
    for fila in (int(par.get("fila", "2")),):
        p = wt.POINT(int(1468 * sx), int((170 + 44 * fila + 20) * sy))
        U32.ClientToScreen(h, ctypes.byref(p))
        U32.SetCursorPos(p.x, p.y)
        dormir(0.3)
        U32.mouse_event(0x0001, 1, 1, 0, 0)   # un empujon de 1 px: asi llega un evento de movimiento a la ventana
        dormir(0.6)
        _tactics_reducir(j, "a_espiar_fila%d" % fila)
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=15)


def _tactics_menu(j, par):
    # Dragon Tactics H10: menu propio del modo (DBZ3_TEST_TACTICS_MENU=1): sin partida guardada ofrece Jugar / Como se juega / Opciones / Volver;
    # no entra solo a la partida. Abre Opciones, cambia el reloj con la derecha, vuelve con B y entra con Jugar. Capturas 0,5 del menu y de las opciones.
    ud = j.dest / "user_data" / "dbz3"
    ud.mkdir(parents=True, exist_ok=True)
    for f in list(ud.glob("hub_tactics_prueba.toml*")) + list(ud.glob("hub_tactics_opciones_prueba.toml*")):
        shutil.move(str(f), str(j.dest / ("_antes_" + f.name)))
    _tactics_abrir(j)
    j.log(r"tactics: arena abierta", seg=45)   # H10: si los toques del HUB se pierden con carga, se cae al Duelo: falla rapido en vez de esperar 300 s
    j.log(r"tactics: precarga de [0-9]+ figuras|No se pudo preparar", seg=300)
    j.log(r"tactics: menu de inicio: sin partida guardada", seg=120)
    j.log(r"tactics: tablero sobre el escenario", seg=180)
    dormir(4.0)
    if re.search(r"tactics: partida nueva", j.texto_log()):
        raise Fallo("entro directo a la partida: tenia que mostrar el menu")
    _tactics_reducir(j, "a_menu")
    try:   # TACTICS-V05: las opciones que cambia la prueba (reloj; antes, por una B perdida, tambien la dificultad) nunca se quedan en la copia
        _tactics_pulsar(j, "S")
        _tactics_pulsar(j, "S")                 # Jugar, Como se juega, Opciones
        _tactics_pulsar(j, "Space")
        j.log(r"tactics: menu: opciones", seg=20)
        dormir(0.5)
        _tactics_pulsar(j, "D")                 # reloj: apagado -> 30 s
        j.log(r"tactics: opcion 0 -> reloj 30 s", seg=20)
        _tactics_reducir(j, "b_opciones")
        _tactics_pulsar(j, "Backspace")         # B: vuelve al menu principal (no sale); por _tactics_pulsar: una B perdida dejaba la prueba en Opciones
        dormir(0.8)
        if re.search(r"tactics: arena cerrada", j.texto_log()):
            raise Fallo("B en Opciones cerro el modo")
        _tactics_pulsar(j, "W")
        _tactics_pulsar(j, "W")                 # Jugar
        _tactics_pulsar(j, "Space")
        j.log(r"tactics: partida nueva", seg=30)
        j.log(r"tactics: preparacion ronda 1:", seg=60)
        dormir(1.5)
        _tactics_reducir(j, "c_partida_con_reloj")
    finally:
        for f in ud.glob("hub_tactics_opciones_prueba.toml*"):
            shutil.move(str(f), str(j.dest / ("_antes_" + f.name)))   # las opciones de la prueba no se quedan en la copia
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=15)


def _tactics_reloj(j, par):
    # Dragon Tactics H10: reloj de preparacion (DBZ3_TEST_TACTICS_RELOJ=N segundos): con el tiempo a 0 empieza el combate solo.
    _tactics_entrar(j)
    dormir(2.0)
    _tactics_reducir(j, "a_cuenta_atras")
    j.log(r"tactics: se acabo el tiempo de preparacion", seg=40)
    j.log(r"tactics: combate ronda 1:", seg=20)
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=15)


def _tactics_sinergia(j, par):
    # Dragon Tactics H10: ficha de sinergia con el mando (cruceta a la izquierda del tablero) y con el raton; capturas 0,5.
    _tactics_entrar(j)
    for k in ("W", "W", "A", "A"):          # tienda > banquillo > tablero (casilla de la izquierda) > panel de sinergias
        _tactics_pulsar(j, k)
    dormir(0.5)
    _tactics_reducir(j, "a_ficha_mando")
    _tactics_pulsar(j, "S")
    dormir(0.5)
    _tactics_reducir(j, "b_ficha_mando_fila2")
    m = re.findall(r"tactics: zonas (\d+)x(\d+):", j.texto_log())[-1]
    W, H = int(m[0]), int(m[1])
    h = j.enfocar()
    rc = _RECT()
    U32.GetClientRect(h, ctypes.byref(rc))
    sx, sy = (rc.right - rc.left) / W, (rc.bottom - rc.top) / H
    p = wt.POINT(int(300 * sx), int(600 * sy))
    U32.ClientToScreen(h, ctypes.byref(p))
    U32.SetCursorPos(p.x, p.y)
    dormir(0.3)
    U32.mouse_event(0x0001, 1, 1, 0, 0)
    dormir(0.5)
    _tactics_reducir(j, "c_sin_ficha_al_salir_el_raton")   # el raton fuera de las filas: la ficha se cierra
    p = wt.POINT(int(132 * sx), int(215 * sy))
    U32.ClientToScreen(h, ctypes.byref(p))
    U32.SetCursorPos(p.x, p.y)
    dormir(0.3)
    U32.mouse_event(0x0001, 1, 1, 0, 0)
    dormir(0.6)
    _tactics_reducir(j, "d_ficha_raton")
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=15)


def _tactics_neutral(j, par):
    # Dragon Tactics H10: rondas neutrales (3, 9, 15...): el humano pasivo y los bots juegan 3 rondas; en la 3 el rival es el equipo neutral.
    _tactics_entrar(j)
    j.log(r"tactics: preparacion ronda 3:", seg=240)
    dormir(1.5)
    _tactics_reducir(j, "a_preparacion_neutral_r3")
    j.log(r"tactics: partida ronda 3 fin", seg=120)
    dormir(0.5)
    _tactics_reducir(j, "b_resultado_neutral_r3")
    log = j.texto_log()
    m = re.search(r"tactics: preparacion ronda 3: .* rival copia de 8 ", log)
    if not m:
        raise Fallo("la ronda 3 no es neutral (rival 8)")
    if re.search(r"tactics: preparacion ronda 2: .* rival copia de 8 ", log):
        raise Fallo("la ronda 2 no debia ser neutral")
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=15)


def _tactics_aviso(j, par):
    # Dragon Tactics H10: una partida guardada de formato viejo (--par idioma=2 ja, ui=pt portugues) no se carga: sale partida nueva y el aviso
    # en pantalla (captura 0,5 en los 9 s que dura). El fichero viejo queda como .bak, nunca se borra.
    ud = j.dest / "user_data" / "dbz3"
    ud.mkdir(parents=True, exist_ok=True)
    for f in ud.glob("hub_tactics_prueba.toml*"):
        shutil.move(str(f), str(j.dest / ("_antes_" + f.name)))
    (ud / "hub_tactics_prueba.toml").write_text(chr(10).join(["version = 1", "semilla = 5", "ronda = 3", "jugadores = 8", "vivos = 8", "vida = 100", "huella = 1", "estado = [8, 16, 3, -1]", ""]), encoding="utf-8")
    _tactics_abrir(j)
    j.log(r"tactics: arena abierta", seg=45)   # H10: si los toques del HUB se pierden con carga, se cae al Duelo: falla rapido en vez de esperar 300 s
    j.log(r"tactics: precarga de [0-9]+ figuras|No se pudo preparar", seg=300)
    j.log(r"tactics: la partida guardada no se puede usar", seg=120)
    j.log(r"tactics: partida guardada vieja apartada en .*hub_tactics_prueba\.toml\.vieja\.bak", seg=10)   # TACTICS-01: se aparta, no se borra
    if not (ud / "hub_tactics_prueba.toml.vieja.bak").is_file() or (ud / "hub_tactics_prueba.toml").is_file():
        raise Fallo("la partida vieja no quedo apartada en hub_tactics_prueba.toml.vieja.bak")
    j.log(r"tactics: tablero sobre el escenario", seg=120)
    dormir(1.5)
    _tactics_reducir(j, "a_menu_con_aviso")      # el menu muestra el aviso; no entra solo
    _tactics_pulsar(j, "Space")                  # Jugar
    j.log(r"tactics: partida nueva", seg=30)
    dormir(2.0)
    _tactics_reducir(j, "a_aviso_partida_vieja")
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=10)


def _tactics_bloqueo(j, par):
    # Dragon Tactics H10: RB (tecla 3 del mando emulado) bloquea la tienda al empezar la preparacion 1; el piloto compra, y la ronda 2 trae la
    # MISMA tienda (el humano no compra: DBZ3_TEST_TACTICS_PASIVO). La cuenta de oro de racha la cubre tactics_partida_test.
    _tactics_abrir(j)
    j.log(r"tactics: arena abierta", seg=45)   # H10: si los toques del HUB se pierden con carga, se cae al Duelo: falla rapido en vez de esperar 300 s
    j.log(r"tactics: precarga de [0-9]+ figuras|No se pudo preparar", seg=300)
    j.log(r"tactics: preparacion ronda 1:", seg=120)
    j.log(r"tactics: tablero sobre el escenario", seg=120)
    for intento in range(3):
        j.tecla("3 350", 700)
        dormir(0.2)
        if re.search(r"tactics: accion bloquear 0 0 -> ok", j.texto_log()):
            break
    else:
        raise Fallo("RB no llego al juego (accion bloquear)")
    _tactics_reducir(j, "a_bloqueada_r1")
    j.log(r"tactics: preparacion ronda 2:", seg=240)
    log = j.texto_log()
    t = [re.search(r"tactics: preparacion ronda %d:.*tienda (-?\d+) (-?\d+) (-?\d+) (-?\d+) (-?\d+)" % r, log) for r in (1, 2)]
    if not all(t):
        raise Fallo("el log no trae la tienda de las rondas 1 y 2")
    a, b = [[int(x) for x in m.groups()] for m in t]
    if a != b or any(x < 0 for x in a):   # el humano no compra (PASIVO): la tienda bloqueada tiene que ser identica
        raise Fallo("la tienda bloqueada cambio: ronda 1 %s, ronda 2 %s" % (a, b))
    j.info("tienda r1 %s -> r2 %s (bloqueada)" % (a, b))
    dormir(1.0)
    _tactics_reducir(j, "b_bloqueada_r2")
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=10)


def _tactics_entrar(j, menu=False):
    # Apertura directa y espera a la preparacion 1 con la arena a la vista.
    _tactics_abrir(j)
    j.log(r"tactics: arena abierta", seg=45)   # H10: si los toques del HUB se pierden con carga, se cae al Duelo: falla rapido en vez de esperar 300 s
    j.log(r"tactics: precarga de [0-9]+ figuras|No se pudo preparar", seg=300)
    if re.search(r"No se pudo preparar", j.texto_log()):
        raise Fallo("la precarga dio error")
    if menu:   # H10: con DBZ3_TEST_TACTICS_MENU el modo abre su menu: Jugar (primera fila sin partida guardada)
        j.log(r"tactics: menu de inicio", seg=120)
        j.log(r"tactics: tablero sobre el escenario", seg=180)
        dormir(1.0)
        _tactics_pulsar(j, "Space")
    j.log(r"tactics: preparacion ronda 1:", seg=120)
    j.log(r"tactics: tablero sobre el escenario", seg=120)
    j.log(r"tactics: zonas \d+x\d+:", seg=30)
    dormir(1.0)


def _tactics_vecino(z, i, dx, dy):
    # Navegar() de src/tactics/entrada.cpp: zonas T tablero (3 filas x 6), B banquillo (8), S tienda (5), X botones (5),
    # C capsulas (rejilla de 3 columnas con n tipos; el indice n es el boton de comprar)
    lim = lambda v, n: max(0, min(v, n - 1))
    if z == "C":
        n = _tactics_ncaps()
        if i >= n:
            return ("C", n - 1) if dy < 0 else ("B", 0) if dx > 0 else ("C", i)
        if dx:
            return ("B", 0) if dx > 0 and (i % 3 == 2 or i == n - 1) else ("C", lim(i + dx, n))
        return ("C", i + 3 if i + 3 < n else n) if dy > 0 else ("C", max(0, i - 3)) if dy < 0 else ("C", i)
    if z == "T":
        r, c = i // 6, lim(i % 6 + dx, 6)
        return ("B", c) if dy > 0 and r == 2 else ("T", lim(r + dy, 3) * 6 + c)
    if z == "B":
        if dx < 0 and dy == 0 and i == 0:
            return ("C", 3)
        return ("T", 12 + lim(i, 6)) if dy < 0 else ("S", lim(i * 5 // 8, 5)) if dy > 0 else ("B", lim(i + dx, 8))
    if z == "S":
        return ("B", lim(i * 8 // 5, 8)) if dy < 0 else ("X", lim(i, 5)) if dy > 0 else ("S", lim(i + dx, 5))
    return ("S", lim(i, 5)) if dy < 0 else ("X", lim(i + dx, 5))


def _tactics_ncaps():
    with open(R / "mod center hd" / "tactics_capsulas.toml", "rb") as fh:
        return len(tomllib.load(fh)["capsula"])


_TACTICS_PAD = {"W": 0x0001, "S": 0x0002, "A": 0x0004, "D": 0x0008, "Space": 0x1000, "L": 0x4000, "P": 0x8000, "Backspace": 0x2000,
                "I": 0x0400, "Return": 0x0010}   # arriba, abajo, izq, der, A, X, Y, B, LT (tecla I), Start (Intro): TACTICS-V05, con la interfaz v2 LT vende y Start espia


def _tactics_v2(j):
    # TACTICS-V05: la copia corre con dbz3_tactics_visual_v2 encendido (DBZ3_TEST_CFG): mandos de la maqueta (LT vende, Start espia)
    try:
        return bool(re.search(r"^\s*dbz3_tactics_visual_v2\s*=\s*true", (j.dest / "dbz3_user.toml").read_text(encoding="utf-8", errors="replace"), re.M))
    except OSError:
        return False


def _tactics_pulsar(j, k):
    # Pulsacion larga (350 ms) por el mando emulado; el juego anota cada boton nuevo que lee ("tactics: pad XXXX"). Si la inyeccion de teclas
    # (fichero dbz3_input.req) pierde una pulsacion (medido: ~1 de cada 6), se repite hasta 4 veces; asi se sabe que el boton si llego.
    patron = r"tactics: pad %04x " % _TACTICS_PAD[k]
    for intento in range(6):   # H10: bajo carga (varios juegos a la vez) los cuadros tardan y una pulsacion de 350 ms se cuela entre dos: se alarga cada intento
        antes = len(re.findall(patron, j.texto_log()))
        j.tecla(k + " %d" % (350 + 150 * intento), 700 + 150 * intento)
        dormir(0.15)
        if len(re.findall(patron, j.texto_log())) > antes:
            return
        j.info("pulsacion %s perdida por la inyeccion de teclas: se repite" % k)
    raise Fallo("la pulsacion %s no llego al juego tras 6 intentos" % k)


def _tactics_teclas(origen, destino):
    # camino mas corto del cursor (cruceta/palanca: W S A D) de una zona a otra; lista de teclas
    tecla = {(0, -1): "W", (0, 1): "S", (-1, 0): "A", (1, 0): "D"}
    prev, cola = {origen: None}, [origen]
    for cur in cola:
        if cur == destino:
            break
        for (dx, dy), k in tecla.items():
            nxt = _tactics_vecino(cur[0], cur[1], dx, dy)
            if nxt not in prev:
                prev[nxt] = (cur, k)
                cola.append(nxt)
    if destino not in prev:
        raise Fallo("el cursor no llega a %s desde %s" % (destino, origen))
    ruta, cur = [], destino
    while prev[cur]:
        cur, k = prev[cur]
        ruta.append(k)
    return ruta[::-1]


def _tactics_plan(j, n_acciones_extra=None):
    # tienda de la preparacion 1 (del log) y coste de cada unidad (del toml): compras posibles con 8 de oro, en orden de carta
    m = re.search(r"tactics: preparacion ronda 1:.*tienda (-?\d+) (-?\d+) (-?\d+) (-?\d+) (-?\d+)", j.texto_log())
    if not m:
        raise Fallo("el log no trae la tienda de la ronda 1")
    with open(R / "mod center hd" / "tactics_economia.toml", "rb") as fh:
        costes = [u["coste"] for u in tomllib.load(fh)["unidad"]]
    tienda, oro, compras = [int(x) for x in m.groups()], 8, []
    for c, u in enumerate(tienda):
        if u >= 0 and costes[u] <= oro:
            compras.append(c)
            oro -= costes[u]
    if len(compras) < 2:
        raise Fallo("la tienda de la semilla 2024 no deja comprar dos cartas: %s" % tienda)
    return tienda, compras


def _tactics_acciones(j):
    return re.findall(r"tactics: accion (\w+) (-?\d+) (-?\d+) -> ([\w ]+) \(oro (\d+), tablero (\d+)\)", j.texto_log()) + \
        [("listo", "0", "0", "ok", "0", "0")] * len(re.findall(r"tactics: accion listo", j.texto_log()))


def _tactics_ronda_humana(j, par, raton):
    # Una ronda entera jugada SOLO con el mando (cruceta/palanca + A/X) o SOLO con el raton, sin piloto automatico: comprar, colocar,
    # vender y ¡Listo!. Despues comprueba en el log que cada accion llego a la partida y que el combate se jugo.
    _tactics_entrar(j)
    tienda, compras = _tactics_plan(j)
    pos = ("S", 0)
    zonas = {}
    if raton:
        m = re.findall(r"tactics: zonas (\d+)x(\d+):([^\n]*)", j.texto_log())[-1]
        W, H = int(m[0]), int(m[1])
        for t in m[2].split():
            k, xy = t.split("=")
            zonas[(k[0], int(k[1:]))] = tuple(int(v) for v in xy.split(","))
        h = j.enfocar()
        rc = _RECT()
        U32.GetClientRect(h, ctypes.byref(rc))
        sx, sy = (rc.right - rc.left) / W, (rc.bottom - rc.top) / H

    def ir(destino):
        nonlocal pos
        if raton:
            x, y = zonas[destino]
            p = wt.POINT(int(x * sx), int(y * sy))
            U32.ClientToScreen(h, ctypes.byref(p))
            U32.SetCursorPos(p.x, p.y)
            dormir(0.25)
        else:
            for k in _tactics_teclas(pos, destino):
                _tactics_pulsar(j, k)
        pos = destino

    def aceptar():
        if raton:
            U32.mouse_event(0x0002, 0, 0, 0, 0)
            time.sleep(0.08)
            U32.mouse_event(0x0004, 0, 0, 0, 0)
            dormir(0.5)
        else:
            _tactics_pulsar(j, "Space")

    def vender():
        if raton:
            U32.mouse_event(0x0008, 0, 0, 0, 0)
            time.sleep(0.08)
            U32.mouse_event(0x0010, 0, 0, 0, 0)
            dormir(0.5)
        else:
            _tactics_pulsar(j, "I" if _tactics_v2(j) else "L")       # X del mando (keybind_x); con la interfaz v2, LT (tecla I)

    nombre = "raton" if raton else "mando"
    if not raton:                   # H10: RB (tecla 3) bloquea y desbloquea la tienda; las dos pulsaciones tienen que llegar a la partida
        for _ in range(2):
            antes = len(re.findall(r"tactics: accion bloquear", j.texto_log()))
            for intento in range(4):
                j.tecla("3 350", 700)
                dormir(0.2)
                if len(re.findall(r"tactics: accion bloquear", j.texto_log())) > antes:
                    break
            else:
                raise Fallo("RB no llego al juego (accion bloquear)")
    if not raton:                   # H10: Y enseña el tablero de un jugador de la lista (log "espiando"); una vuelta entera la apaga
        espia = "Return" if _tactics_v2(j) else "P"   # TACTICS-V05: con la interfaz v2 espia Start (Intro); Y sube de nivel
        _tactics_pulsar(j, espia)
        dormir(0.4)
        if not re.search(r"tactics: espiando al jugador", j.texto_log()):
            raise Fallo("%s no enseno el tablero de un jugador (log espiando)" % ("Start" if espia == "Return" else "Y"))
        for _ in range(8):
            _tactics_pulsar(j, espia)
    for c in compras:               # comprar: cada carta posible, por orden
        ir(("S", c))
        for intento in range(3):    # el primer clic tras enfocar la ventana puede quedarse en activarla: se repite hasta que llega
            antes = len(re.findall(r"tactics: accion comprar", j.texto_log()))
            aceptar()
            dormir(0.9)   # H10: bajo carga el cuadro que procesa el clic tarda: con 0,2 s se tomaba por perdido y se repetia (doble compra)
            if len(re.findall(r"tactics: accion comprar", j.texto_log())) > antes:
                break
            j.info("clic en la carta %d perdido: se repite" % c)
    colocar = min(3, len(compras))  # nivel 1: tres unidades en el tablero
    for s in range(colocar):        # banquillo -> tablero (A coge, A suelta)
        ir(("B", s))
        aceptar()
        ir(("T", 12 + s))
        aceptar()
    _tactics_reducir(j, "a_%s_colocado" % nombre)
    if len(compras) > colocar:      # vender una que se quedo en el banquillo
        ir(("B", colocar))
    else:                           # o la tercera del tablero
        ir(("T", 12 + colocar - 1))
    vender()
    ir(("X", 2))
    _tactics_reducir(j, "b_%s_antes_de_listo" % nombre)
    aceptar()                       # ¡LISTO!
    j.log(r"tactics: combate ronda 1:", seg=30)
    dormir(6)
    _tactics_reducir(j, "c_%s_combate" % nombre)
    fin = r"tactics: partida ronda 1 fin: ganador (-?\d+) en (\d+) ticks, (\d+) eventos, huella ([0-9a-f]{8})"
    j.log(fin, seg=240)
    acc = _tactics_acciones(j)
    cuenta = lambda n: sum(1 for a in acc if a[0] == n and a[3] == "ok")
    esperado_mover = colocar
    if cuenta("comprar") != len(compras) or cuenta("mover") != esperado_mover or cuenta("vender") != 1 or cuenta("listo") != 1:
        raise Fallo("%s: acciones que llegaron a la partida %s; esperaba %d compras, %d movimientos, 1 venta y ¡Listo!" %
                    (nombre, [(a[0], a[1], a[2], a[3]) for a in acc], len(compras), esperado_mover))
    j.info("%s: %d compras, %d colocaciones, 1 venta y ¡Listo! llegaron a la partida (tienda %s, cartas compradas %s)" % (nombre, len(compras), colocar, tienda, compras))
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=15)


def _tactics_zonas(j):
    # centro en pixeles de cada zona clicable, del log ("tactics: zonas WxH: T0=x,y ...") y escala de la ventana real
    m = re.findall(r"tactics: zonas (\d+)x(\d+):([^\n]*)", j.texto_log())[-1]
    W, H = int(m[0]), int(m[1])
    zonas = {}
    for t in m[2].split():
        k, xy = t.split("=")
        zonas[(k[0], int(k[1:]))] = tuple(int(v) for v in xy.split(","))
    h = j.enfocar()
    rc = _RECT()
    U32.GetClientRect(h, ctypes.byref(rc))
    return zonas, h, (rc.right - rc.left) / W, (rc.bottom - rc.top) / H


def _tactics_clic(j, zona, boton=0):
    zonas, h, sx, sy = _tactics_zonas(j)
    x, y = zonas[zona]
    p = wt.POINT(int(x * sx), int(y * sy))
    U32.ClientToScreen(h, ctypes.byref(p))
    U32.SetCursorPos(p.x, p.y)
    dormir(0.3)
    if boton == 0:
        U32.mouse_event(0x0002, 0, 0, 0, 0)
        time.sleep(0.08)
        U32.mouse_event(0x0004, 0, 0, 0, 0)
    dormir(0.5)


def _tactics_formas(j, par):
    # Dragon Tactics H9: las estrellas son transformaciones nativas. La partida pone una unidad de 1 estrella en el tablero (variable de
    # prueba DBZ3_TEST_TACTICS_ESTRELLAS=N, solo la pone esta prueba), captura "antes", espera a que este lista la forma de N estrellas, la
    # sube y captura "despues" (escala 0,5). Se comprueba por log el fid de la forma que carga el juego contra `formas` de tactics_units.toml.
    est = int(par.get("est", "4"))
    uni = par.get("unidad", "goku")
    with open(R / "mod center hd" / "tactics_units.toml", "rb") as fh:
        formas = next(u for u in tomllib.load(fh)["unidad"] if u["id"] == uni)["formas"]
    fid1, fid_n = formas[0], formas[min(est, len(formas)) - 1]
    _tactics_entrar(j)
    j.log(r"tactics: prueba estrellas: %s 1 estrella" % uni, seg=30)
    j.log(r"tactics: forma: %s estrella 1 dibuja B3 \d+ forma \d+ fid %d" % (uni, fid1), seg=60)
    dormir(1.5)
    _tactics_reducir(j, "a_antes_1_estrella")
    j.log(r"tactics: prueba estrellas: %s %d estrellas, forma B3 \d+ fid %d \(estado 2\)" % (uni, est, fid_n), seg=300)
    _tactics_reducir(j, "b0_destello_%d_estrellas" % est)   # 30/10: el destello dura 1 s; captura nada mas subir de estrella
    j.log(r"tactics: forma: %s estrella %d dibuja B3 \d+ forma \d+ fid %d" % (uni, est, fid_n), seg=60)
    dormir(1.0)
    _tactics_reducir(j, "b_despues_%d_estrellas" % est)
    log = j.texto_log()
    if re.search(r"forma: %s estrella %d dibuja .*la de la estrella anterior" % (uni, est), log):
        raise Fallo("la figura de %d estrellas cayo a la de la estrella anterior" % est)
    if not re.search(r"clips de B3 fid %d cargados" % fid_n, log):
        raise Fallo("no se cargaron los clips del fid %d (forma de %d estrellas)" % (fid_n, est))
    j.info("%s: 1 estrella fid %d -> %d estrellas fid %d (log y capturas antes/despues)" % (uni, fid1, est, fid_n))
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=15)


def _tactics_capsulas(j, par):
    # Dragon Tactics H5: capsulas jugando solo con el mando. Compra una capsula (boton del panel), una carta barata, coge la capsula del
    # inventario y la suelta sobre la unidad del banquillo; el log tiene que traer las tres acciones aceptadas y la ficha muestra la capsula.
    _tactics_entrar(j)
    tienda, _ = _tactics_plan(j)
    with open(R / "mod center hd" / "tactics_economia.toml", "rb") as fh:
        costes = [u["coste"] for u in tomllib.load(fh)["unidad"]]
    baratas = [c for c, u in enumerate(tienda) if u >= 0 and costes[u] <= 3]
    if not baratas:
        raise Fallo("la tienda de la semilla no ofrece ninguna carta de coste 3 o menos: %s" % tienda)
    n = _tactics_ncaps()
    pos = ("S", 0)

    def ir(destino):
        nonlocal pos
        for k in _tactics_teclas(pos, destino):
            _tactics_pulsar(j, k)
        pos = destino
    ir(("C", n))
    _tactics_pulsar(j, "Space")                     # comprar capsula
    j.log(r"tactics: capsula en el inventario: (\d+)", seg=20)
    tipo = int(re.findall(r"tactics: capsula en el inventario: (\d+)", j.texto_log())[-1])
    ir(("C", tipo))
    dormir(0.5)
    _tactics_reducir(j, "a_capsula_en_el_panel")    # la descripcion de la capsula bajo el cursor
    ir(("S", baratas[0]))
    _tactics_pulsar(j, "Space")                     # comprar la carta
    ir(("C", tipo))
    _tactics_pulsar(j, "Space")                     # coger la capsula
    ir(("B", 0))
    _tactics_pulsar(j, "Space")                     # soltarla sobre la unidad
    dormir(0.8)
    _tactics_reducir(j, "b_capsula_equipada")       # ficha de la unidad con su capsula
    acc = [(a[0], a[3]) for a in _tactics_acciones(j)]
    if ("capsula", "ok") not in acc or ("equipar", "ok") not in acc or ("comprar", "ok") not in acc:
        raise Fallo("acciones que llegaron a la partida: %s" % acc)
    j.info("capsula tipo %d comprada, carta %d comprada y capsula equipada (acciones %s)" % (tipo, baratas[0], acc))
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=15)


def _tactics_tutorial(j, par):
    # Dragon Tactics H5: el tutorial sale al empezar (DBZ3_TEST_TACTICS_TUTORIAL=1), pasa por sus 4 pantallas con A, se cierra, y se vuelve a ver con
    # el boton Tutorial del raton. Capturas a escala 0,5 de cada pantalla (idioma del juego).
    _tactics_abrir(j)
    j.log(r"tactics: arena abierta", seg=45)   # H10: si los toques del HUB se pierden con carga, se cae al Duelo: falla rapido en vez de esperar 300 s
    j.log(r"tactics: precarga de [0-9]+ figuras|No se pudo preparar", seg=300)
    j.log(r"tactics: tutorial abierto", seg=120)
    j.log(r"tactics: tablero sobre el escenario", seg=120)
    j.log(r"tactics: zonas \d+x\d+:", seg=30)
    dormir(4.0)   # TACTICS-V05: con 1 s la pagina 1 salia aun con la camara de presentacion (sin el tablero)
    for pag in range(1, 5):
        _tactics_reducir(j, "a_tutorial_%d" % pag)
        _tactics_pulsar(j, "Space")
    j.log(r"tactics: tutorial cerrado", seg=10)
    dormir(0.5)
    for intento in range(3):                        # el primer clic tras enfocar la ventana puede quedarse en activarla
        _tactics_clic(j, ("A", 0))
        dormir(0.4)
        if re.search(r"tactics: tutorial abierto \(a peticion\)", j.texto_log()):
            break
        j.info("clic en el boton Tutorial perdido: se repite")
    j.log(r"tactics: tutorial abierto \(a peticion\)", seg=10)
    dormir(0.5)
    _tactics_reducir(j, "b_tutorial_reabierto")
    j.tecla("Backspace", 800)                       # B salta el tutorial (no sale al HUB)
    if len(re.findall(r"tactics: tutorial cerrado", j.texto_log())) != 2:
        raise Fallo("B no cerro el tutorial reabierto")
    if re.search(r"tactics: saliendo", j.texto_log()):
        raise Fallo("B con el tutorial abierto salio al HUB")
    j.info("tutorial: 4 pantallas, cerrado con A y reabierto con el boton")
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=15)


def _tactics_formatos(j, par):
    # Dragon Tactics H5: la interfaz sin estirar en 16:9, 4:3 y 21:9: se cambia el tamano de la ventana del juego y se captura cada uno (0,5).
    _tactics_entrar(j)
    h = j.enfocar()
    rw, rc = _RECT(), _RECT()
    U32.GetWindowRect(h, ctypes.byref(rw))
    U32.GetClientRect(h, ctypes.byref(rc))
    borde_x, borde_y = (rw.right - rw.left) - rc.right, (rw.bottom - rw.top) - rc.bottom
    for nombre, w, hh in (("a_16x9", 1280, 720), ("b_4x3", 1024, 768), ("c_21x9", 1280, 544), ("d_16x9", 1280, 720)):
        U32.SetWindowPos(h, None, rw.left, rw.top, w + borde_x, hh + borde_y, 0x0004 | 0x0010)   # NOZORDER|NOACTIVATE
        dormir(2.0)
        r2 = _RECT()
        U32.GetClientRect(h, ctypes.byref(r2))
        j.info("%s: area cliente %dx%d" % (nombre, r2.right, r2.bottom))
        _tactics_reducir(j, nombre)
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=15)


def _tactics_ui14(j, par):
    # Dragon Tactics H14: fotos de la tienda con las cartas nuevas (borde verde, numero de sinergia, aro) en 16:9, 4:3 y 21:9, y el letrero de derrota.
    # El humano no compra: el reloj (DBZ3_TEST_TACTICS_RELOJ) arranca el combate; con pocas unidades pierde. --par puesto=ids (DBZ3_TEST_TACTICS_PUESTO).
    _tactics_entrar(j)
    h = j.enfocar()
    rw, rc = _RECT(), _RECT()
    U32.GetWindowRect(h, ctypes.byref(rw))
    U32.GetClientRect(h, ctypes.byref(rc))
    borde_x, borde_y = (rw.right - rw.left) - rc.right, (rw.bottom - rw.top) - rc.bottom
    j.info("tienda: %s" % re.findall(r"tactics: preparacion ronda 1:.*tienda ([-0-9 ]+)", j.texto_log())[-1:])
    zonas, hw, sx, sy = _tactics_zonas(j)
    def ir(z):
        x, y = zonas[z]
        pt = wt.POINT(int(x * sx), int(y * sy))
        U32.ClientToScreen(hw, ctypes.byref(pt))
        U32.SetCursorPos(pt.x, pt.y)
    def arrastrar(z0, z1, captura=None):   # H14: pulsa en z0, arrastra a z1 por pasos, captura (opcional) y suelta
        j.enfocar()
        ir(z0)
        dormir(0.6)
        U32.mouse_event(0x0001, 1, 1, 0, 0)   # un pequeno movimiento real: ImGui toma la posicion antes de la pulsacion
        dormir(0.3)
        U32.mouse_event(0x0002, 0, 0, 0, 0)
        x0, y0 = zonas[z0]
        x1, y1 = zonas[z1]
        for k in range(1, 11):
            pt = wt.POINT(int((x0 + (x1 - x0) * k / 10) * sx), int((y0 + (y1 - y0) * k / 10) * sy))
            U32.ClientToScreen(hw, ctypes.byref(pt))
            U32.SetCursorPos(pt.x, pt.y)
            U32.mouse_event(0x0001, 1, 1, 0, 0)   # el juego solo ve el movimiento con un evento real, no con SetCursorPos solo
            dormir(0.12)
        dormir(0.4)
        if captura:
            _tactics_reducir(j, captura)
        U32.mouse_event(0x0004, 0, 0, 0, 0)
        dormir(0.6)
    tab = sorted(k[1] for k in zonas if k[0] == "T")
    j.info("zonas tablero %s" % tab[:4])
    # arrastrar: la pulsacion mantenida no llega al juego desde el piloto (probado 4 veces); el arrastre queda desactivado (kArrastrar)
    ir(("T", 2)); dormir(0.3); U32.mouse_event(0x0001, 1, 1, 0, 0); dormir(0.2); U32.mouse_event(0x0002, 0, 0, 0, 0); time.sleep(0.08); U32.mouse_event(0x0004, 0, 0, 0, 0); dormir(0.5)   # coger con clic
    ir(("T", 10)); dormir(0.3); U32.mouse_event(0x0001, 1, 1, 0, 0); dormir(0.5)
    _tactics_reducir(j, "i_previa_sinergias")
    ir(("T", 2)); dormir(0.3); U32.mouse_event(0x0001, 1, 1, 0, 0); dormir(0.2); U32.mouse_event(0x0002, 0, 0, 0, 0); time.sleep(0.08); U32.mouse_event(0x0004, 0, 0, 0, 0); dormir(0.5)   # soltar en el mismo sitio
    for nombre, w, hh in (("a_16x9", 1280, 720), ("b_4x3", 1024, 768), ("c_21x9", 1280, 544), ("d_16x9", 1280, 720)):
        U32.SetWindowPos(h, None, rw.left, rw.top, w + borde_x, hh + borde_y, 0x0004 | 0x0010)
        dormir(1.5)
        if nombre == "a_16x9":   # tienda a tamano completo, recortada (el resto va a 0,5)
            png = j.captura("a0_tienda_completa")
            if Image:
                with Image.open(png) as im:
                    im.crop((int(im.width * 0.18), int(im.height * 0.86), int(im.width * 0.80), im.height)).save(png)
        _tactics_reducir(j, nombre)
    j.log(r"tactics: combate ronda 1:", seg=120)
    for k in range(3):   # Yamcha (puesto=...yamcha) esperando en combate: tomas separadas
        dormir(2.0)
        _tactics_reducir(j, "m_combate_%d" % k)
    j.log(r"tactics: partida ronda 1 fin", seg=120)
    dormir(1.0)
    _tactics_reducir(j, "e_letrero_derrota")
    dormir(2.0)
    _tactics_reducir(j, "f_por_que")
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=15)


def _tactics_arrastre(j, par):
    # Dragon Tactics (subTAC 1/11): compra dos cartas, coge una del banquillo con clic y mira la vista previa de sinergias sobre una casilla del
    # tablero; despues arrastra con el boton mantenido (banquillo -> tablero, tablero -> tienda = vender). Se comprueba por log (raton izq ABAJO/ARRIBA, previa, accion).
    _tactics_entrar(j)
    zonas, hw, sx, sy = _tactics_zonas(j)
    def ir(z):
        x, y = zonas[z]
        pt = wt.POINT(int(x * sx), int(y * sy))
        U32.ClientToScreen(hw, ctypes.byref(pt))
        U32.SetCursorPos(pt.x, pt.y)
        U32.mouse_event(0x0001, 1, 1, 0, 0)
    def arrastrar(z0, z1):
        j.enfocar()
        ir(z0); dormir(0.5)
        U32.mouse_event(0x0002, 0, 0, 0, 0)
        dormir(0.3)
        x0, y0 = zonas[z0]
        x1, y1 = zonas[z1]
        for k in range(1, 11):
            pt = wt.POINT(int((x0 + (x1 - x0) * k / 10) * sx), int((y0 + (y1 - y0) * k / 10) * sy))
            U32.ClientToScreen(hw, ctypes.byref(pt))
            U32.SetCursorPos(pt.x, pt.y)
            U32.mouse_event(0x0001, 1, 1, 0, 0)
            dormir(0.1)
        dormir(0.4)
        _tactics_reducir(j, "arr_en_vuelo_%s_%s" % (z0[0] + str(z0[1]), z1[0] + str(z1[1])))
        U32.mouse_event(0x0004, 0, 0, 0, 0)
        dormir(0.6)
    _tactics_clic(j, ("S", 0))
    _tactics_clic(j, ("S", 1))
    _tactics_clic(j, ("B", 0))                      # coger
    ir(("T", 7)); dormir(0.8)
    _tactics_reducir(j, "previa_banco_a_tablero")
    ir(("B", 0)); dormir(0.3)
    _tactics_clic(j, ("B", 0))                      # soltar (deseleccionar)
    arrastrar(("B", 0), ("T", 8))                   # banquillo -> tablero
    arrastrar(("B", 1), ("T", 9))
    arrastrar(("T", 8), ("S", 2))                   # tablero -> tienda: vende
    log = j.texto_log()
    j.info("ABAJO %d ARRIBA %d previas %s acciones %s" % (log.count("raton izq ABAJO"), log.count("raton izq ARRIBA"),
           re.findall(r"tactics: previa \[([^\]]*)\]", log)[-4:], re.findall(r"tactics: accion (\w+ -?\d+ -?\d+) -> (\w+)", log)[-6:]))
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=15)


def _tactics_cfg_dump():
    os.environ["DBZ3_TEST_CFG"] = 'dbz3_audio_dump="E:/DBZ3HD_trabajo/tmp/subTactics/compra_dump.f32"'
    return {}


def _tactics_compra(j, par):
    # Dragon Tactics subTAC 2: el sonido de compra SUENA de verdad. El volcado dbz3_audio_dump (mezcla del SDK antes del mute) lleva ruido de fondo
    # (el combate oculto), asi que el juego (solo con DBZ3_TEST_TACTICS_SE_REPITE) repite el efecto cada 0,5 s entre los segundos 6 y 12 de la
    # preparacion. Se mide el RMS del volcado en ventanas de 5 s durante los 20 s desde que entra el escenario: max/min.
    # --par se=banco,id (por defecto 0,3 = aceptar del menu); control=1: sin sonido propio (cociente ~1).
    import numpy as np
    dump = Path("E:/DBZ3HD_trabajo/tmp/subTactics/compra_dump.f32")
    _tactics_entrar(j)
    m = dump.stat().st_size // 8
    dormir(21)
    d = np.fromfile(dump, dtype="f4").reshape(-1, 2)
    def rms(a, b):
        x = d[m + int(a * 48000): m + int(b * 48000)]
        return float(np.sqrt((x ** 2).mean())) if len(x) else 0.0
    ven = [rms(t, t + 5) for t in np.arange(0, 16, 2.5)]   # el efecto empieza hacia el segundo 9 y sigue: la ventana mas alta frente a la mas baja de 5 s
    q = max(ven) / max(1e-6, min(ven))
    j.info("audio volcado (%s): RMS en ventanas de 5 s %s; cociente max/min %.2f" % (par.get("se", "0,3"), " ".join("%.4f" % x for x in ven), q))
    if par.get("control") != "1" and q < 1.35:
        raise Fallo("el efecto no destaca del ruido de fondo: %.2f (esperaba >= 1.35; sin efecto ~1.1)" % q)
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=15)


def _tactics_espera(j, par):
    # Dragon Tactics H14: hoja de espera: las unidades de DBZ3_TEST_TACTICS_PUESTO (--par puesto=ids, hasta 18) de pie en la preparacion; 3 tomas
    # separadas, recortadas al tablero a tamano completo, para ver que ninguna espera en pose de ataque, caida o inclinada.
    _tactics_entrar(j)
    dormir(float(par.get("espera", "4")))
    for k in range(3):
        png = j.captura("espera_%d" % k)
        if Image:
            with Image.open(png) as im:
                im.crop((int(im.width * 0.12), int(im.height * 0.08), int(im.width * 0.88), int(im.height * 0.66))).save(png)
        dormir(1.2)
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=15)


def _tactics_mando(j, par):
    _tactics_ronda_humana(j, par, False)


def _tactics_raton(j, par):
    _tactics_ronda_humana(j, par, True)


def _tactics_clasificacion(j, par):
    # El humano no hace nada (DBZ3_TEST_TACTICS_PASIVO): cae pronto, el torneo sigue solo y sale la clasificacion final de los 8 entrenadores.
    _tactics_entrar(j)
    _tactics_reducir(j, "a_preparacion_8_jugadores")
    j.log(r"tactics: partida ronda 1 fin", seg=120)
    _tactics_reducir(j, "a2_resultado_ronda_1")
    j.log(r"tactics: partida acabada en la ronda (\d+): campeon (\d+), tu puesto (\d+) de 8", seg=600)
    dormir(1.5)
    _tactics_reducir(j, "b_clasificacion_final")
    m = re.search(r"partida acabada en la ronda (\d+): campeon (\d+), tu puesto (\d+) de 8", j.texto_log())
    j.info("torneo acabado en la ronda %s, campeon %s, tu puesto %s de 8" % m.groups())
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=15)


def _tactics_variedad(j, par):
    # TACTICS-05: variedad (ajuste dbz3_tactics_variedad encendido SOLO en esta prueba, con DBZ3_TEST_CFG): la partida nueva sale "con variedad"
    # y el torneo entero se juega con las sinergias del bloque [variedad] de tactics_economia.toml hasta la clasificacion final.
    _tactics_clasificacion(j, par)
    if not re.search(r"tactics: partida nueva, semilla 2024[^\n]*\(con variedad\)", j.texto_log()):
        raise Fallo("la partida no empezo con la variedad (DBZ3_TEST_CFG dbz3_tactics_variedad=true)")


def _tactics_historial(j, par):
    # TACTICS-08: historial por rival (ajuste dbz3_tactics_historial encendido SOLO en esta prueba, con DBZ3_TEST_CFG): el mismo recorrido que
    # tactics_guardado (la continuada tiene la misma huella, que ya incluye el historial) y el fichero guardado lleva "historial = 1".
    _tactics_guardado(j, par)
    g = j.dest / "user_data" / "dbz3" / "hub_tactics_prueba.toml"
    if "historial = 1" not in g.read_text(encoding="utf-8", errors="replace"):
        raise Fallo("la partida guardada no lleva 'historial = 1' (DBZ3_TEST_CFG dbz3_tactics_historial=true)")
    j.info("sinergias activas en el registro: %d lineas" % len(re.findall(r"tactics: sinergia activa ronda \d+: equipo", j.texto_log())))


def _tactics_guardado(j, par):
    # Guardar y continuar en el juego: se juega una ronda a medias (compras y colocacion), se pulsa ¡Listo! (guarda antes del combate), se sale
    # al HUB, se vuelve a entrar y el menu ofrece Continuar: la partida continuada tiene que ser la misma (huella) que la guardada.
    ud = j.dest / "user_data" / "dbz3"
    for f in ud.glob("hub_tactics_prueba.toml*"):
        shutil.move(str(f), str(j.dest / ("_antes_" + f.name)))      # sin partida guardada de otras pruebas
    _tactics_entrar(j, menu=True)
    tienda, compras = _tactics_plan(j)
    pos = ("S", 0)
    for c in compras:
        for k in _tactics_teclas(pos, ("S", c)):
            _tactics_pulsar(j, k)
        pos = ("S", c)
        _tactics_pulsar(j, "Space")
    for k in _tactics_teclas(pos, ("B", 0)):
        _tactics_pulsar(j, k)
    _tactics_pulsar(j, "Space")
    for k in _tactics_teclas(("B", 0), ("T", 12)):
        _tactics_pulsar(j, k)
    _tactics_pulsar(j, "Space")
    for k in _tactics_teclas(("T", 12), ("X", 2)):
        _tactics_pulsar(j, k)
    _tactics_pulsar(j, "Space")
    j.log(r"tactics: combate ronda 1:", seg=30)
    guardadas = re.findall(r"tactics: partida guardada \(ronda 1, huella ([0-9a-f]{16})\)", j.texto_log())
    if len(guardadas) != 2 or guardadas[0] == guardadas[1]:
        raise Fallo("esperaba dos guardados distintos en la ronda 1 (al empezar y antes del combate): %s" % guardadas)
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2500)       # sale al HUB en pleno combate
    j.log(r"tactics: arena cerrada", seg=30)
    dormir(3)
    _tactics_abrir(j)                # vuelve a entrar sin depender del cursor del HUB
    j.log(r"tactics: menu de inicio: hay una partida guardada", seg=300)
    for _ in range(120):   # el menu solo lee el mando con la escena a la vista: segunda vez que sale "tablero sobre el escenario"
        if len(re.findall(r"tactics: tablero sobre el escenario", j.texto_log())) >= 2:
            break
        dormir(1.0)
    dormir(1.5)
    _tactics_reducir(j, "a_menu_continuar")
    j.tecla("Space", 1500)           # Continuar
    j.log(r"tactics: partida continuada \(ronda 1, huella ([0-9a-f]{16})\)", seg=60)
    cont = re.findall(r"tactics: partida continuada \(ronda 1, huella ([0-9a-f]{16})\)", j.texto_log())[-1]
    if cont != guardadas[1]:
        raise Fallo("la partida continuada (%s) no es la guardada antes del combate (%s)" % (cont, guardadas[1]))
    j.log(r"tactics: tablero sobre el escenario", seg=120)
    dormir(1.5)
    _tactics_reducir(j, "b_continuada")
    j.info("guardado antes del combate %s = continuado %s" % (guardadas[1], cont))
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=15)


def _tactics_carrusel(j, par):
    # TACTICS-03: carrusel (R12: encendido de serie). El piloto juega n rondas (5); en la
    # ronda n+1 (6) sale el carrusel y le toca al humano (con CARRUSEL_MANO el piloto no elige). Se guarda al entrar en el carrusel; se sale al
    # HUB, se vuelve y Continuar: misma huella y otra vez en el carrusel; se elige con la cruceta y A y empieza la preparacion de esa ronda.
    n = int(par.get("n", "5"))
    ud = j.dest / "user_data" / "dbz3"
    ud.mkdir(parents=True, exist_ok=True)
    for f in ud.glob("hub_tactics_prueba.toml*"):
        shutil.move(str(f), str(j.dest / ("_antes_" + f.name)))      # sin partida guardada de otras pruebas
    _tactics_entrar(j, menu=True)
    if not re.search(r"tactics: partida nueva, semilla 2024 \(con carrusel\)", j.texto_log()):
        raise Fallo("la partida no empezo con el carrusel (DBZ3_TEST_CFG dbz3_tactics_carrusel=true)")
    j.log(r"tactics: carrusel ronda %d: .*te toca: si" % (n + 1), seg=120 * n)
    guardadas = re.findall(r"tactics: partida guardada \(ronda %d, huella ([0-9a-f]{16})\)" % (n + 1), j.texto_log())
    if not guardadas:
        raise Fallo("no se guardo la partida al entrar en el carrusel")
    dormir(2.0)
    _tactics_reducir(j, "a_carrusel")
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2500)       # sale al HUB en pleno carrusel
    j.log(r"tactics: arena cerrada", seg=30)
    dormir(3)
    _tactics_abrir(j)                # vuelve a entrar sin depender del cursor del HUB
    j.log(r"tactics: menu de inicio: hay una partida guardada \(ronda %d" % (n + 1), seg=300)
    for _ in range(120):   # el menu solo lee el mando con la escena a la vista: segunda vez que sale "tablero sobre el escenario"
        if len(re.findall(r"tactics: tablero sobre el escenario", j.texto_log())) >= 2:
            break
        dormir(1.0)
    dormir(1.5)
    j.tecla("Space", 1500)           # Continuar
    j.log(r"tactics: partida continuada \(ronda %d, huella ([0-9a-f]{16})\)" % (n + 1), seg=60)
    cont = re.findall(r"tactics: partida continuada \(ronda %d, huella ([0-9a-f]{16})\)" % (n + 1), j.texto_log())[-1]
    if cont != guardadas[-1]:
        raise Fallo("la partida continuada (%s) no es la guardada en el carrusel (%s)" % (cont, guardadas[-1]))
    for _ in range(60):
        if len(re.findall(r"tactics: carrusel ronda %d:" % (n + 1), j.texto_log())) >= 2:
            break
        dormir(1.0)
    else:
        raise Fallo("tras Continuar no volvio al carrusel")
    # TACTICS-V05: la escena ya esta a la vista (2.o "tablero sobre el escenario", antes de Continuar); esperar un 3.o que nunca sale
    # gastaba los 20 s del reloj del carrusel y elegia el reloj, no el mando (FAIL 12/11 00:36)
    dormir(1.5)
    _tactics_pulsar(j, "D")          # cruceta a la derecha: el siguiente objeto
    _tactics_pulsar(j, "Space")      # A: lo coge
    j.log(r"tactics: accion carrusel \d+ \(mando\) -> ok", seg=20)
    dormir(0.8)
    _tactics_reducir(j, "b_reparto")
    j.log(r"tactics: preparacion ronda %d:" % (n + 1), seg=20)
    acc = re.findall(r"tactics: accion carrusel (\d+) \(mando\) -> ok \(([a-z0-9]+);", j.texto_log())[-1]
    j.info("carrusel ronda %d: guardado %s = continuado %s; elegido el objeto %s (%s)" % (n + 1, guardadas[-1], cont, acc[0], acc[1]))
    j.tecla("Backspace", 600)
    j.tecla("Backspace", 2000)
    j.log(r"tactics: arena cerrada", seg=15)


def _hub_filas(j, par):
    # HUB pagina 2: la fila Pasarela con el avance de las campanas (bocadillo) y la fila nueva Mision 100, que se abre.
    dormir(2.5)
    j.tecla("W", 1200)                                  # fila HUB (la ultima del menu principal)
    j.tecla("Space", 3500)                              # pantalla HUB (cursor en Tag Team)
    for _ in range(8):                                  # tagteam .. pasarela (pagina 2; escenarios y minijuegos no salen)
        j.tecla("S", 450)
    j.captura("a_pasarela")
    for _ in range(2):                                  # .. satan .. mision 100
        j.tecla("S", 450)
    j.captura("b_mision100")
    j.tecla("Space", 2500)
    j.captura("c_paginas")
    j.tecla("Backspace", 2000)
    j.captura("d_vuelta_hub")


def _arte_menus(j, par):
    # Arte del autor (pack Dragon HUB): selector del Kumite (fondo del torneo, Trunks) y Pasarela (Gohan del Futuro).
    dormir(2.5)
    j.tecla("W", 1200)
    j.tecla("Space", 3500)                              # HUB (cursor en Tag Team)
    for _ in range(5):                                  # tagteam .. kumite
        j.tecla("S", 450)
    j.tecla("Space", 2500)
    j.captura("a_kumite")
    j.tecla("Backspace", 2500)
    for _ in range(3):                                  # kumite .. pasarela
        j.tecla("S", 450)
    j.captura("b_fila_pasarela")
    j.tecla("Space", 3000)
    j.captura("c_pasarela")
    j.tecla("Backspace", 2000)


def _heroe_crear(j, par):
    # frente G (ronda 3): HUB > Kumite > Modo Heroe > pantalla de creacion (raza, cuerpo, apariencia, maestro) >
    # Empezar: Humano (Krilin) con traje 2 y maestro Krilin (sus tecnicas) -> mision 1 contra los Saibaman.
    dormir(2.5)
    j.tecla("W", 1200)
    j.tecla("Space", 3500)                              # HUB
    for _ in range(5):                                  # tagteam .. kumite
        j.tecla("S", 450)
    j.tecla("Space", 2500)                              # selector de retos
    for _ in range(3):                                  # kumite .. modo heroe
        j.tecla("S", 700)
    j.captura("a_selector_heroe")
    j.tecla("Space", 2500)                              # pantalla de creacion
    j.captura("b_crear")
    j.tecla("D", 700)                                   # raza: Humano
    j.captura("c_raza_humano")
    j.tecla("S", 500)
    j.tecla("S", 500)
    j.tecla("D", 700)                                   # apariencia: traje 2
    j.tecla("S", 500)
    for _ in range(3):                                  # maestro: Goku, Vegeta, Piccolo, Krilin
        j.tecla("D", 600)
    j.captura("d_maestro_krilin")
    j.tecla("S", 500)
    j.captura("e_empezar")
    j.tecla_hasta_log("Space", r"hub: combate nativo", 4, 4)
    j.log(r"capsulas del jugador", 40)
    dormir(6)
    j.captura("f_mision1")
    dormir(5)
    j.captura("g_mision1_pelea")
    for l in [l for l in j.texto_log().splitlines() if "dbz3 rpg" in l or "capsulas" in l or "reglas" in l][-6:]:
        j.info(re.sub(r"^(\[[^\]]*\] ){3}", "", l)[:170])


def _r5_heroe(j, par):
    # frente R5 (ronda 4): Modo Heroe con un cuerpo y el moveset (estilo) de otro luchador. La receta se escribe
    # antes en user_data/dbz3/rpg.toml (raza/cuerpo/estilo); aqui: HUB > Kumite > Modo Heroe > creacion > Empezar.
    # --par estilo=N: pulsaciones a la derecha en la fila Estilo (por defecto 0, la del rpg.toml).
    dormir(2.5)
    j.tecla("W", 1200)
    j.tecla("Space", 3500)                              # HUB
    for _ in range(5):                                  # tagteam .. kumite
        j.tecla("S", 450)
    j.tecla("Space", 2500)                              # selector de retos
    for _ in range(3):                                  # kumite .. modo heroe
        j.tecla("S", 700)
    j.captura("a_selector_heroe")
    j.tecla("Space", 2500)                              # pantalla de creacion
    for _ in range(3):
        j.tecla("S", 500)
    for _ in range(int(par.get("estilo", "0"))):
        j.tecla("D", 600)
    j.captura("b_estilo")
    j.tecla("S", 500)
    j.captura("c_empezar")
    j.tecla_hasta_log("Space", r"hub: combate nativo", 4, 4)
    j.log(r"dbz3 heroe: estilo", 40)
    dormir(float(par.get("espera", "16")))         # pasa la presentacion del escenario
    for k in range(int(par.get("rafaga", "0"))):        # --par rafaga=N: N capturas cada 2 s (intros, READY)
        j.captura(f"r{k:02d}")
        dormir(2)
    j.captura("d_pelea_1")
    dormir(5)
    j.captura("e_pelea_2")
    j.tecla("J", 300)                                   # un golpe (moveset del estilo)
    dormir(1)
    j.captura("f_pelea_3")
    if par.get("ringout") == "1":                       # gana por salida del ring: pantalla entre combates y sale
        j.log(r"combate 1 ganado", 60)
        dormir(6)
        j.captura("g_entre")
        if par.get("completa") == "1":                  # los 3 combates: fin de saga, nivel y saga siguiente
            for k in (2, 3):
                j.tecla_hasta_log("Space", rf"combate {k}: pedido", 3, 4)
                dormir(20)
                j.captura(f"h_pelea_{k}")
                if k == 2:
                    j.log(r"combate 2 ganado", 60)
                    dormir(6)
            j.log(r"fin de saga", 60)
            dormir(4)
            j.captura("i_fin")
        else:
            j.tecla("Backspace", 3000)                  # B: guardar y salir (el estilo vuelve a su modelo)
            j.log(r"vuelve a su modelo", 20)
            j.captura("h_fin")
    for l in [l for l in j.texto_log().splitlines() if "dbz3 rpg" in l or "dbz3 heroe" in l][-8:]:
        j.info(re.sub(r"^(\[[^\]]*\] ){3}", "", l)[:170])


# DS130: piezas de ropa del Modo Heroe (pelos 0-10 y guantes/mangas 70..447) vistas EN JUEGO, en movimiento.
# La pieza se escribe en la ficha activa de cac.toml (lo que lee src/heroe.cpp) y el modelo de combate se monta
# antes de lanzar con vista_heroe.py --combate + roster_build (lo mismo que hace JUGAR), para que el heroe propio
# ya salga con la pieza en ESTA sesion. Nunca se toca out/build/win-amd64-release/user_data.
# todas las piezas de la zona "guantes" del catalogo B3 (antes una lista fija de 11)
PIEZAS_GUANTES = tuple(x["fid"] for x in json.load(open(R / "mod center hd" / "cac" / "piezas_b3_base.json",
                                                       encoding="utf-8"))["guantes"])


def _heroe_pieza_valores(par):
    pelo = int(par["pelo"]) if par.get("pelo") not in (None, "") else -1
    guante = int(par["guante"]) if par.get("guante") not in (None, "") else -1
    if pelo < 0 and guante < 0 and par.get("scouter") != "1" and par.get("traje") in (None, ""):
        raise SystemExit("heroe_pieza: usa --par pelo=N (0-10) y/o --par guante=N (%s)" %
                         ", ".join(str(x) for x in PIEZAS_GUANTES))
    if pelo >= 0 and not 0 <= pelo <= 10:
        raise SystemExit("heroe_pieza: pelo va de 0 a 10 (0 = el del cuerpo)")
    if guante >= 0 and guante not in PIEZAS_GUANTES:
        raise SystemExit("heroe_pieza: guante debe ser uno de %s" % ", ".join(str(x) for x in PIEZAS_GUANTES))
    return (pelo if pelo >= 0 else 0, guante)


def _heroe_pieza_env(p):
    """DS154: enciende la camara de prueba si hay que ver la cabeza (cara) o los brazos (guante y brazo!=0). Con
    brazos la duracion es larga y la apaga el propio escenario con dbz3_cam.req=off; sin brazos, 4 s (DS141)."""
    con_brazos = p.get("guante") not in (None, "") and p.get("brazo", "1") != "0"
    env = {"DBZ3_CAC_B3_TEST_TODOS": "1", "DBZ3_CAC_XV2": "0"}
    if p.get("cara", "1") == "0" and not con_brazos:
        return env
    env.update({"DBZ3_TEST_CARA": "0",
                "DBZ3_TEST_CARA_DIST": p.get("cara_dist", "4.5"),
                "DBZ3_TEST_CARA_LADO": p.get("cara_lado", "0"),
                "DBZ3_TEST_CARA_ESPERA": p.get("cara_espera", "60"),
                "DBZ3_TEST_CARA_HUESO": p.get("cara_hueso", "cabeza"),
                "DBZ3_TEST_CARA_DIST_BRAZO": p.get("brazo_dist_codo", "7"),
                "DBZ3_TEST_CARA_LADO_BRAZO": p.get("brazo_lado", "2"),
                # DS155: con brazos, el combate se queda quieto (mandos sin pulsaciones + reloj parado) y el
                # heroe en reposo mientras se toman las fotos. Solo en la prueba.
                # POST3/HEROE-07: --par quieto_cara=1 deja tambien quieto el combate para el primer plano de la cabeza
                # (rastreador: con el heroe recibiendo golpes la camara no llegaba a verlo de cerca)
                "DBZ3_TEST_CARA_QUIETO": "1" if (con_brazos and p.get("quieto", "1") != "0") or p.get("quieto_cara") == "1" else "0",
                "DBZ3_TEST_CARA_DURACION": p.get("cara_duracion", "20000" if con_brazos else "4000")})
    return env


def _heroe_pieza_receta(dest, pelo, guante, scouter=0, traje=0, cuerpo=0):
    """Escribe user_data/dbz3/cac.toml de la COPIA de pruebas con la pieza pedida. Devuelve el texto --ficha que
    entiende vista_heroe.py. Cuerpo Goku/traje 0: es el unico caso en el que _aplicar_piezas_b3 acepta donantes."""
    ud = Path(dest) / "user_data" / "dbz3"
    ud.mkdir(parents=True, exist_ok=True)
    cac = ud / "cac.toml"
    if cac.is_file():
        shutil.copy2(cac, ud / f"cac.toml.ds130-{ts()}.bak")
    cac.write_text(
        "version = 2\n"
        "schema = \"dbz3-cac/2\"\n"
        "activo = 0\n\n"
        "[[heroe]]\n"
        "id = \"h130001\"\n"
        "esferas = 0\n"
        "deseos = 0\n"
        "desbloqueos = []\n"
        "nombre = \"Heroe\"\n"
        "inventario = []\n"
        "equipo = [0, 0, 0, 0]\n"
        "raza = 0\n"
        f"cuerpo = {cuerpo}\n"
        f"traje = {traje}\n"
        "cara = 0\n"
        f"pelo = {pelo}\n"
        "ropa = 0\n"
        "color = 0\n"
        "voz = 0\n"
        "aura = 0\n"
        "aura_col = \"\"\n"
        "ki_col = \"\"\n"
        "estilo = 0\n"
        "moveset = -1\n"
        "tecnicas = [0, 0, 0, 0]\n"
        "xp = 1\n"
        "nivel = 1\n"
        "logo = 0\n"
        f"scouter = {scouter}\n"
        "partes = [[0, 0, 0], [0, 0, 0], [0, 0, 0], [0, 0, 0], [0, 0, 0], [0, 0, 0]]\n"
        "xv2 = [0, 0, 0, 0, 0, 0, 0]\n"
        f"b3_piezas = [-1, -1, {guante}, -1]\n"
        "pelo_color1 = [0, 0, 0]\n"
        "pelo_color2 = [0, 0, 0]\n"
        "ojos_color = [0, 0, 0]\n"
        "piel_color = [0, 0, 0]\n"
        "progreso = 2\n"
        "saga = 0\n"
        "ph = 1\n"
        "ph_vida = 0\n"
        "ph_dano = 0\n"
        "maestros = 0\n"
        "entreno = [0, 0, 0, 0, 0, 0]\n",
        encoding="utf-8", newline="\n")
    s = (f"cuerpo={cuerpo};traje={traje};partes=0,0,0|0,0,0|0,0,0|0,0,0"
         f";pelo={pelo};c1=0,0,0;c2=0,0,0;logo=0;scouter={scouter}")
    if guante >= 0:
        s += f";b3_guantes={guante}"
    return s + ";nombre=Heroe"


def _apagar_xv2(dest):
    """La inyeccion B3 solo se aplica al cuerpo nativo: piezas XV2 apagadas en la copia de pruebas."""
    p = Path(dest) / "dbz3_user.toml"
    try:
        lineas = p.read_text(encoding="utf-8", errors="surrogateescape").splitlines()
    except OSError:
        return
    if not any(l.strip().startswith("dbz3_cac_xv2") for l in lineas):
        lineas.append("dbz3_cac_xv2 = false")
    else:
        lineas = [("dbz3_cac_xv2 = false" if l.strip().startswith("dbz3_cac_xv2") else l) for l in lineas]
    p.write_text("\n".join(lineas) + "\n", encoding="utf-8", errors="surrogateescape")


def _quitar_partida_heroe(ruta):
    """Borra (con copia .bak) la partida a medias del Modo Heroe para que 'Empezar' cree una sesion limpia."""
    p = Path(ruta)
    if not p.is_file():
        return
    shutil.copy2(p, p.with_name(f"rpg.toml.ds130-{ts()}.bak"))
    lineas = p.read_text(encoding="utf-8", errors="surrogateescape").splitlines()
    salida, i = [], 0
    while i < len(lineas):
        if lineas[i].strip() == "[[partida]]":
            k = i + 1
            while k < len(lineas) and not lineas[k].lstrip().startswith("[["):
                k += 1
            bloque = lineas[i:k]
            if any(re.match(r"\s*modo\s*=\s*5\b", l) for l in bloque):
                i = k
                continue
            salida.extend(bloque)
            i = k
            continue
        salida.append(lineas[i])
        i += 1
    p.write_text("\n".join(salida) + "\n", encoding="utf-8", errors="surrogateescape")


def _heroe_pieza_prep(j, par, env):
    """Antes de lanzar: escribe la ficha con la pieza y monta mods/heroe_propio + _roster (como JUGAR)."""
    pelo, guante = _heroe_pieza_valores(par)
    dest = j.dest
    scouter, traje = int(par.get("scouter", "0") or 0), int(par.get("traje", "0") or 0)   # 1/11: scouter nativo / traje 3 = el 281 con scouter
    cuerpo = int(par.get("cuerpo", "0") or 0)   # 1/11: otro cuerpo (7 = Vegeta)
    args = _heroe_pieza_receta(dest, pelo, guante, scouter, traje, cuerpo)
    _apagar_xv2(dest)
    _quitar_partida_heroe(dest / "user_data" / "dbz3" / "rpg.toml")
    entorno = dict(os.environ, DBZ3_CAC_XV2="0", DBZ3_CAC_B3_TEST_TODOS="1")
    # Los scripts de la COPIA (como los lanza el juego en JUGAR/PedirCombate): asi lo generado (campanas, mods)
    # cae en la copia de pruebas y no en el proyecto.
    script = dest / "mod center hd" / "cac" / "vista_heroe.py"
    if not script.is_file():
        script = R / "mod center hd" / "cac" / "vista_heroe.py"
    cmd = [sys.executable, "-X", "utf8", str(script), "--juego", str(dest),
           "--ficha", args + ";donante=0", "--combate", "1"]
    r = subprocess.run(cmd, cwd=str(dest), env=entorno, capture_output=True, text=True, errors="replace", timeout=900)
    salida = (r.stdout or "") + (r.stderr or "")
    ml = dest / "ingame_ui" / "heroe_vista" / "montaje.log"   # 1/11: --combate manda todo a este fichero, no a stdout
    if ml.is_file():
        salida += ml.read_text(encoding="utf-8", errors="replace")
    (j.run / "prep_vista_heroe.log").write_text(salida, encoding="utf-8", errors="replace")
    if r.returncode != 0:
        raise Fallo(f"vista_heroe.py --combate fallo ({r.returncode}): {salida[-400:]}")
    if "combate de la ficha 1" not in salida:
        raise Fallo(f"vista_heroe.py no monto la ficha 1: {salida[-400:]}")
    if pelo > 0 and "'pelo': '" in salida and ("'pelo': 'FALLO" in salida or "'pelo': 'injerto nativo FALLO" in salida):
        raise Fallo("el pelo no se pudo injertar en el modelo de combate")
    if scouter and "'scouter': 'draw" not in salida:
        raise Fallo("el scouter no llego al modelo de combate: " + salida[-300:])
    if guante >= 0:
        if "'piezas_b3'" not in salida:
            raise Fallo("la pieza de guantes no llego al modelo de combate (sin 'piezas_b3')")
        if re.search(r"'guantes': '(Base|FALLO)", salida):
            raise Fallo("la pieza de guantes no se pudo injertar (Base/FALLO)")
    if par.get("modelo", "").startswith("ssj"):   # 1/11 prueba: la forma SSJ montada pasa a ser el modelo base (se ve sin transformarse)
        md = dest / "mods" / "heroe_propio" / "modelos"
        shutil.copy2(md / (par["modelo"] + ".bin"), md / "base.bin")
    dis = dest / "mods" / "heroe_propio" / ".disabled"   # que el roster de la copia lo lea
    if dis.is_file():
        shutil.move(str(dis), str(j.run / "heroe_propio.disabled.bak"))
    rb_script = dest / "mod center hd" / "roster_build.py"
    if not rb_script.is_file():
        rb_script = R / "mod center hd" / "roster_build.py"
    rb = [sys.executable, str(rb_script), "construir", "--mods", str(dest / "mods")]
    r2 = subprocess.run(rb, cwd=str(dest), env=entorno, capture_output=True, text=True, errors="replace", timeout=900)
    (j.run / "prep_roster.log").write_text((r2.stdout or "") + (r2.stderr or ""), encoding="utf-8", errors="replace")
    if r2.returncode != 0:
        raise Fallo(f"roster_build.py fallo ({r2.returncode}): {(r2.stderr or r2.stdout)[-400:]}")
    ft = dest / "mods" / "heroe_propio" / "ficha.txt"
    if not ft.is_file():
        raise Fallo("no se monto mods/heroe_propio/ficha.txt")
    txt = ft.read_text(encoding="utf-8", errors="replace")
    if f"pelo={pelo}" not in txt:
        raise Fallo(f"la ficha montada no lleva pelo={pelo}: {txt[:160]}")
    if guante >= 0 and f"b3_guantes={guante}" not in txt:
        raise Fallo(f"la ficha montada no lleva b3_guantes={guante}: {txt[:160]}")
    j.info(f"pieza preparada: pelo={pelo} guante={guante} (heroe_propio + _roster)")


def _esperar_brazos_quietos(j, par):
    """DS155: espera a que la sonda confirme que el combate esta quieto y el heroe en reposo. No falla si no llega:
    las fotos se toman igual (el log de la sonda dira si engancho)."""
    if par.get("quieto", "1") == "0":
        return
    seg = max(0.0, float(par.get("brazo_quieto", "2.5")))
    fin = time.time() + seg
    while time.time() < fin and "sonda de brazo: quieto" not in j.texto_log():
        time.sleep(0.1)
    if "sonda de brazo: quieto" in j.texto_log():
        j.info("brazos: combate quieto y heroe en reposo (confirmado por la sonda)")
    else:
        j.info("brazos: aviso: la sonda no confirmo la pose de reposo; se toman las fotos igual")


def _fotos_brazos(j, par):
    """DS154/DS155: 4 planos de cada brazo (codo y mano, de frente y de espalda) para aprobar guantes/mangas.
    La camara de prueba (src/cinematica.cpp) cambia con dbz3_cam.req sin relanzar el juego:
    "<hueso> <vista> <dist> <lado>" (o "off" para volver a la camara del juego). DS155: antes de la primera foto se
    espera a que el combate quede quieto (mandos sin pulsaciones) y el heroe en reposo; el encuadre nuevo abarca del
    hombro a la mano entera y mira el brazo de lado (antes el ojo caia casi a lo largo del antebrazo). DS160: el ojo
    va siempre del lado de FUERA del brazo (el opuesto al torso) y las 4 fotos (codo/mano, de frente y de espalda)
    se toman de ese mismo lado; los valores por defecto son los del encuadre aprobado (lado 2, codo 7, mano 6)."""
    req = j.dest / "dbz3_cam.req"
    lado = par.get("brazo_lado", "2")           # DS160: los valores del encuadre aprobado (7 / 6 / 2)
    d_codo = par.get("brazo_dist_codo", "7")
    d_mano = par.get("brazo_dist_mano", "6")
    espera = float(par.get("brazo_espera", "0.2"))   # la sonda relee el req cada 6 cuadros (~0,05 s)
    vistas = (("codo", "frente", d_codo), ("codo", "espalda", d_codo),
              ("mano", "frente", d_mano), ("mano", "espalda", d_mano))
    primera = True
    for etiqueta in ("der", "izq"):
        for k, (hueso, vista, dist) in enumerate(vistas):
            tmp = req.with_name(req.name + ".tmp")       # os.replace: la sonda nunca lee el fichero a medias
            tmp.write_text(f"{hueso}_{etiqueta} {vista} {dist} {lado}\n", encoding="ascii")
            os.replace(tmp, req)
            if primera:                                  # DS155: que el combate se pare antes de la primera foto
                primera = False
                _esperar_brazos_quietos(j, par)
            dormir(espera)
            j.captura(f"h_brazo_{etiqueta}_{k:02d}")
            dormir(0.05)
    tmp = req.with_name(req.name + ".tmp")
    tmp.write_text("off\n", encoding="ascii")            # devuelve la camara al juego (andar/golpear)
    os.replace(tmp, req)
    dormir(0.4)
    lineas = [l for l in j.texto_log().splitlines() if "sonda de brazo" in l]
    if not lineas:
        raise Fallo("la camara de brazo no engancho (no hay 'sonda de brazo' en el log)")
    for l in lineas[-8:]:
        j.info(re.sub(r"^(\[[^\]]*\] ){3}", "", l)[:170])


def _heroe_pieza(j, par):
    # DS130: Modo Heroe con la ficha de la pieza pedida. Mismo camino que _r5_heroe hasta el combate; despues:
    # presentacion (primeros planos), primer plano de frente de la cabeza al empezar la pelea (DS141, camara
    # DBZ3_TEST_CARA), de pie, andando (D mantenido), golpeando (J) y rafaga dbz3_shot.req. Con --par guante=N
    # (DS154) ademas 4 primeros planos de cada brazo (codo y mano, de frente y de espalda) para la pieza.
    pelo, guante = _heroe_pieza_valores(par)
    dormir(2.5)
    j.tecla("W", 1200)
    j.tecla("Space", 3500)                              # HUB
    for _ in range(5):                                  # tagteam .. kumite
        j.tecla("S", 450)
    j.tecla("Space", 2500)                              # selector de retos
    for _ in range(3):                                  # kumite .. modo heroe
        j.tecla("S", 700)
    j.captura("a_selector_heroe")
    j.tecla("Space", 2500)                              # pantalla del heroe / creacion
    j.captura("b_heroe")                                # vista previa de la ficha (primer plano)
    for _ in range(3):
        j.tecla("S", 500)
    for _ in range(int(par.get("estilo", "0"))):
        j.tecla("D", 600)
    j.captura("b_estilo")
    j.tecla("S", 500)
    j.captura("c_empezar")
    j.tecla_hasta_log("Space", r"hub: combate nativo", 6, 8)
    j.log(r"dbz3 rpg: heroe: estilo", 40)
    for k in range(int(par.get("intro", "6"))):          # camara de presentacion: primeros planos
        j.captura(f"c_intro_{k:02d}")
        dormir(1.0)
    dormir(float(par.get("espera", "16")))              # pasa la presentacion
    j.captura("d_de_pie")
    # DS141: primer plano de FRENTE de la cabeza AL EMPEZAR la pelea (de pie, sin golpes: en el primer plano a los 8 s
    # el heroe ya esta siendo derribado y la camara sigue la cabeza hasta el suelo). La camara de prueba DBZ3_TEST_CARA
    # (src/cinematica.cpp) mira la cabeza real del luchador 1 (punto de golpe, calculado por el juego del esqueleto) a
    # `cara_dist` de frente (`cara_lado`), y se apaga sola a los `cara_duracion` cuadros para no tapar las tomas de
    # cuerpo. Con --par cara=0 el escenario queda exactamente como antes.
    if par.get("cara", "1") != "0":
        j.log(r"dbz3 cinematica: sonda de cara", 20)   # la sonda avisa en el log cuando engancha la cabeza
        for k in range(int(par.get("cara_fotos", "4"))):
            j.captura(f"h_cara_frente_{k:02d}")
            dormir(0.15)
    # DS154: con la pieza de guantes puesta, 4 primeros planos de cada brazo nada mas empezar (de pie, antes de los
    # golpes): codo de frente/espalda y mano de frente/espalda. La sonda cambia de articulacion con dbz3_cam.req y
    # "off" devuelve la camara del juego para e_andando/f_golpe/g_combate.
    con_brazos = guante >= 0 and par.get("brazo", "1") != "0"
    if con_brazos:
        if par.get("cara", "1") == "0":
            j.log(r"dbz3 cinematica: sonda de", 20)    # la sonda ya esta enganchada (el escenario la enciende)
        _fotos_brazos(j, par)
    if par.get("cara", "1") != "0" and not con_brazos:
        dormir(4.0)                                     # que se apague la sonda (4 s) antes de andar/golpear
    elif con_brazos:
        dormir(0.4)
    req = j.dest / "dbz3_input.req"
    while req.exists():                                 # que el juego consuma la tecla anterior
        time.sleep(0.05)
    req.write_text("D 3000\n", encoding="ascii")        # andando (mantener)
    dormir(0.8)
    j.captura("e_andando")
    dormir(2.1)
    for k in (1, 2):                                    # golpeando
        while req.exists():
            time.sleep(0.05)
        req.write_text("J 700\n", encoding="ascii")
        dormir(0.12)
        j.captura(f"f_golpe_{k}")
        dormir(0.8)
    j.captura("g_combate")
    antes = set(j.dest.glob("dbz3_shot_*.bmp"))
    (j.dest / "dbz3_shot.req").write_text("24 4", encoding="ascii")   # rafaga de fotos
    dormir(0.2)
    while req.exists():
        time.sleep(0.05)
    req.write_text("J 900\n", encoding="ascii")
    dormir(4.0)
    nuevos = sorted(set(j.dest.glob("dbz3_shot_*.bmp")) - antes)
    for p in nuevos:
        try:
            if Image:
                with Image.open(p) as im:
                    im.save(j.run / (p.stem + ".png"))
            else:
                shutil.copy2(p, j.run / p.name)
        except Exception as e:                          # noqa: BLE001 (una foto mala no tira la prueba)
            j.info(f"rafaga: {p.name} no se pudo copiar: {e}")
    if nuevos:
        j.info(f"rafaga: {len(nuevos)} fotos en {j.run}")
    log = j.texto_log()
    patron = rf"dbz3 heroe: ficha \d+ apariencia: pelo {pelo}, b3_guantes {guante}"
    if not re.search(patron, log):
        raise Fallo(f"el log no confirma la pieza cargada (pelo {pelo}, b3_guantes {guante})")
    ft = j.dest / "mods" / "heroe_propio" / "ficha.txt"
    txt = ft.read_text(encoding="utf-8", errors="replace") if ft.is_file() else ""
    if f"pelo={pelo}" not in txt or (guante >= 0 and f"b3_guantes={guante}" not in txt):
        raise Fallo(f"la ficha de combate no coincide con la pieza pedida: {txt[:160]}")
    for l in [l for l in log.splitlines() if "dbz3 heroe: ficha" in l or "b3_guantes" in l][-6:]:
        j.info(re.sub(r"^(\[[^\]]*\] ){3}", "", l)[:170])


def _du_continuar(j, par):
    # verificado 2026-10-15: DU (titulo, pantalla 6) -> Return -> menu (New Story) -> S = Continue -> rueda (7)
    # -> W x up (1 = Freezer desde Goku) -> Space -> mapa/escenas (8)
    j.tecla_hasta("Space", [6], 5, 4)                   # menu principal -> DU (la primera a veces no entra)
    dormir(3)                                       # "Pulsa START" no responde nada mas aparecer
    j.tecla("Return", 3000)                             # "Press START" -> menu de DU
    j.tecla("S", 1500)                                  # Continue
    j.tecla("Space", 3000)
    j.esperar_pantalla([7], int(par.get("seg", 40)))
    # la rueda aun gira al aparecer: la W se perdia. INFRA-22: 2,5 s fijos fallaban con el PC cargado (11/11, 27-32 fps):
    # ahora se espera a que la imagen deje de cambiar (dos fotos seguidas iguales) y despues un margen corto.
    dormir(1.0)
    if Image:
        j.captura_estable("00_rueda_quieta", intentos=10)
        dormir(0.5)
    else:
        dormir(1.5)
    for _ in range(int(par.get("up", 1))):
        j.tecla("W", 2000)
    j.captura("00_rueda")
    j.tecla_hasta("Space", [8, 9], intentos=4, seg=max(10, int(par.get("seg", 40)) // 2))  # mapa, o combate directo (freezer_cap2 hoy: escena 5522); X0h: repite Space si se pierde
    j.captura("01_continuar")
    j.log(r"historias de mods recuperadas", 5)          # la casilla de mods vuelve de historias_extra.bin
    j.log(r"personaje del mapa al crear \(casilla 22", 40)
    for i in range(1, int(par.get("iter", 10)) + 1):
        j.tecla("Space", int(par.get("paso_ms", 3000)))
        if i % int(par.get("cada", 3)) == 0:
            j.captura(f"{i:03d}")
        if par.get("hasta_combate") and "tag: combate acabado" in j.texto_log():
            j.info(f"combate de la campana acabado en el paso {i}")
            return
    if par.get("hasta_combate"):
        raise Fallo("la campana no llego a acabar un combate")


def _capsulas_custom(j, abiertos, seg=25):
    """Menu de capsulas del jugador 1 (Tag Team): lleva el cursor a Custom (opcion 1) mirando el log y elige.
    A ciegas (S + Space) fallaba con 3 juegos abiertos: el menu se abria en otra opcion y el Space abria la
    bandeja de Edit Skills (2026-10-15)."""
    ya = j.texto_log().count("menu de capsulas del jugador 1: elegido")
    fin = time.time() + seg
    while j.texto_log().count("menu de capsulas del jugador 1 abierto") < abiertos:   # el de este miembro
        if time.time() > fin:
            raise Fallo("no se abrio el menu de capsulas del jugador 1")
        dormir(0.25)
    dormir(1.0)                                     # su primera "opcion N" llega justo despues
    while time.time() < fin:
        t = j.texto_log()
        if t.count("menu de capsulas del jugador 1: elegido") > ya:
            return
        ops = re.findall(r"menu de capsulas del jugador 1: opcion (\d)", t)
        cur = int(ops[-1]) if ops else 1
        n_ops = len(ops)
        j.tecla("W" if cur > 1 else "S" if cur < 1 else "Space", 0)
        # X0h: esperar a que el juego conteste (nueva 'opcion N' o 'elegido') en vez de un tiempo fijo: con turbo el tiempo
        # fijo mandaba la tecla siguiente antes de que el menu (de pared) hubiera movido el cursor
        fin_k = time.time() + 3
        while time.time() < fin_k:
            tt = j.texto_log()
            if tt.count("menu de capsulas del jugador 1: elegido") > ya or len(re.findall(
                    r"menu de capsulas del jugador 1: opcion (\d)", tt)) > n_ops:
                break
            time.sleep(0.05)
    raise Fallo("el menu de capsulas del jugador 1 no llego a elegir Custom")


def _esperar_pelea(j, seg=60):
    """Espera el estado 4 del combate (pelea: mgr = *0x823D6CF4, estado mgr+35128; misma direccion en US y EU).
    Con 3 juegos abiertos la presentacion tarda mas y 8 s fijos dejaban el SELECT en ella (tag_swap en FAIL)."""
    fin = time.time() + seg
    while time.time() < fin:
        b = leer(j.h, GBASE + 0x823D6CF4, 4)
        mgr = int.from_bytes(b, "big") if b and len(b) == 4 else 0
        e = leer(j.h, GBASE + mgr + 35128, 4) if mgr else None
        if e and len(e) == 4 and int.from_bytes(e, "big") == 4:
            return
        dormir(0.25)
    raise Fallo("el combate no llego a la pelea (estado 4)")


def _tag_swap(j, par):
    swap = par.get("swap", "1") == "1"
    j.tecla("L", 3000)
    j.captura("02_tagteam")
    j.tecla("Space", 12000)
    j.captura("03_rueda")
    j.tecla("Space", 4000)
    j.captura("04_capsulas")
    _capsulas_custom(j, 1)
    j.captura("05_m1")
    j.tecla("S", 2000)
    j.tecla("Space", 4000)
    _capsulas_custom(j, 2)
    j.captura("06_m2")
    for _ in range(int(par.get("rival_skip", 0))):
        j.tecla("S", 1500)
    j.tecla("S", 2000)
    j.tecla("Space", 4000)
    j.tecla("Space", 6000)
    j.captura("07_r1")
    j.tecla("S", 2000)
    j.tecla("Space", 4000)
    j.tecla("Space", 6000)
    j.captura("08_r2")
    for _ in range(5):
        j.tecla("Space", 3000)
    j.log("tag: empieza un combate", 40)                # antes: 12 s fijos y luego el log
    _esperar_pelea(j)                                   # el SELECT durante la presentacion no releva
    dormir(1)
    j.captura("09_combate")
    if float(par.get("clip", 0)) > 0:                   # RESTO-04: --par clip=8: video del relevo (x1, con ventana)
        j.clip("12_relevo", float(par["clip"]))
        dormir(1)
    if swap:
        j.tecla_hasta_log("Z", r"relevo .* -> ")        # relevo pedido con SELECT, repetido si no llega
    else:
        for _ in range(60):                             # golpear hasta el KO del rival
            j.tecla("D 400", 100)
            for _ in range(3):
                j.tecla("L", 150)
            if re.search(r"tag: KO de|relevo .* -> ", j.texto_log()):
                break
    j.log(r"tag: KO de|relevo .* -> ", 15)
    for i in range(int(par.get("rafaga", 12)) + 1):
        j.captura(f"10_{i:02d}")
        dormir(0.12)
    dormir(3)
    j.captura("11_despues")


def _a_duelo(j):
    """Menu principal (cursor en Dragon Universe) -> Duelo (pantalla 14). La primera tecla nada mas llegar al menu
    se pierde (medido 2026-10-15: la S se perdio y el Space de despues entro en Dragon Universe)."""
    dormir(2.5)
    j.tecla("S", 1200)
    j.tecla("Space", 0)
    j.esperar_pantalla([14, 6], 8)
    if j.pantalla() != 14:
        raise Fallo(f"la S no movio el cursor del menu principal: entro en la pantalla {j.pantalla()}")
    dormir(1.5)


_SOLO_UNO_ONLINE = threading.Lock()


def _online_crear(j, par):
    # Bug 2026-10-15: tras elegir un equipo en el Tag Team de 1P, CREAR PARTIDA fallaba hasta reiniciar
    # ("F4: Tag Team necesita prueba..."). DBZ3_NET_TEAM hace de ese equipo; DBZ3_NET_LOCAL: sin UPnP ni STUN
    # (la prueba cierra el juego a la fuerza y no debe dejar puertos abiertos en el router).
    with _SOLO_UNO_ONLINE:                              # X1: dos copias creando sala a la vez chocan en el puerto 7777
        _a_duelo(j)
        for _ in range(4):                              # 1P VS COM ... COM VS COM -> fila ONLINE
            j.tecla("S", 700)
        j.captura_estable("01_fila_online")
        j.tecla("Space", 1500)                          # abre la pantalla ONLINE
        j.captura_estable("02_online")
        j.tecla("Space", 2000)                          # CREAR PARTIDA (primera fila)
        j.log(r"dbz3 online: (partida creada|no se pudo crear)", 10)
        j.captura_estable("03_crear")
    texto = j.texto_log()
    if "no se pudo crear" in texto:
        raise Fallo("CREAR PARTIDA fallo: " + re.findall(r"no se pudo crear la partida: (.*)", texto)[-1][:120])
    if par.get("equipo", "1") == "1" and "no viaja al online" not in texto:
        raise Fallo("el equipo de prueba (DBZ3_NET_TEAM) no llego a Host()")


def _rafaga(j, prefijo, seg):
    """Capturas seguidas durante seg (el nombre lleva los ms desde el principio de la rafaga)."""
    t0 = time.time()
    while time.time() - t0 < seg:
        j.captura(f"{prefijo}_{int((time.time() - t0) * 1000):05d}")


def _duelo_fundido(j, par):
    # Fallo visto por el frente HUB (2026-10-15): el recuadro ONLINE del Duelo salia sobre el negro del fundido al
    # entrar y al salir. Rafagas de capturas: entrada desde el menu principal, salida con Y (P) y con B
    # (Backspace) desde la fila ONLINE elegida.
    dormir(2.5)                                     # la primera tecla en el menu principal se pierde
    j.tecla("S", 1200)
    j.tecla("Space", 0)
    j.esperar_pantalla([14], 8)
    _rafaga(j, "a_entrada", float(par.get("seg", 3.5)))
    dormir(1)
    j.tecla("P", 0)                                     # Y: atras
    _rafaga(j, "b_salida_y", 2.5)
    j.esperar_pantalla([5], 10)
    dormir(2.5)
    j.tecla("Space", 0)                                 # el menu principal recuerda la fila del Duelo
    j.esperar_pantalla([14], 8)
    dormir(3.5)
    for _ in range(4):                                  # 1P VS COM ... COM VS COM -> fila ONLINE
        j.tecla("S", 700)
    j.captura("c_fila_online")
    j.tecla("Backspace", 1500)                          # B desde la fila ONLINE: solo la suelta (el Duelo sigue)
    j.captura("d_fila_suelta")                          # la fila ONLINE sigue a la vista
    j.tecla("P", 0)                                     # Y: fuera del Duelo
    _rafaga(j, "e_salida_y", 2.5)
    j.esperar_pantalla([5], 10)


def _hub_online_fundido(j, par):
    # HUB > Online: el Duelo llega en negro y la pantalla ONLINE se abria encima del negro; ahora espera a que el
    # Duelo se vea y entra fundida. Luego B (cierra la pantalla) e Y (sale del Duelo) con rafagas.
    dormir(2.5)
    j.tecla("W", 1200)                                  # desde la fila 0, arriba = fila HUB (la ultima)
    j.tecla("Space", 3500)                              # pantalla HUB (cursor en Tag Team)
    j.captura("a_hub")
    j.tecla("S", 1200)                                  # Online
    j.tecla("Space", 0)
    j.esperar_pantalla([14], 10)
    _rafaga(j, "b_llegada", float(par.get("seg", 4.5)))
    j.log(r"se abre la pantalla ONLINE", 5)
    dormir(1)
    j.tecla("Backspace", 1500)                          # cierra la pantalla ONLINE
    j.captura("c_duelo")
    j.tecla("P", 0)                                     # Y: fuera del Duelo
    _rafaga(j, "d_salida", 2.5)


def _historia_y_duelo(j, par):
    # Bug 2026-10-15: la forma inicial y el traje del rival de un combate de historia de mod ([forma_jugador],
    # [traje_rival]) se quedaban para el siguiente combate fuera de Dragon Universe. Salir de DU a mano no es
    # practicable (la historia de Freezer encadena combates), asi que DBZ3_TEST_STORY_WORD hace como si se volviera
    # de DU tras el combate 5522.6 (Freezer forma 3 contra Vegeta con traje 3) al llegar al menu principal, y
    # DBZ3_TEST_BATTLE lanza alli un combate normal (Goku contra Vegeta). Con --par antes=1 (DBZ3_TEST_KEEP_STORY) se
    # ve el fallo de antes. Que los combates normales no tocan esa palabra lo dicen los logs: 0 "se lanza la escena".
    j.log(r"hub: combate nativo", 30)
    j.log(r"tag: empieza un combate", 40)
    dormir(2)
    j.captura("01_combate_duelo")
    texto = j.texto_log()
    despues = texto[texto.rfind("hub: combate nativo"):]
    heredado = re.findall(r"tu personaje empieza en la forma \d+|el rival lleva el traje \d+", despues)
    if par.get("antes") == "1":
        j.info(f"comportamiento de antes: {heredado or 'nada heredado'}")
        if not heredado:
            raise Fallo("con DBZ3_TEST_KEEP_STORY el combate deberia heredar la forma/traje (la prueba no reproduce)")
    elif heredado:
        raise Fallo(f"el combate normal hereda del combate de historia: {heredado}")
    elif "se olvida el ultimo combate de historia" not in texto:
        raise Fallo("el menu principal no olvido el combate de historia")


def _cam_seq(j):
    # CM 24/10: misma secuencia que tools/pruebas_cam/combate_camara.toml (sin la espera larga) para medir la camara
    # en combates que salen de los modos (tablero, IW, Satan). Despues: tools/pruebas_cam/detector.py <run>.
    dormir(1.5)
    for k, e in (("Space", 800), ("Return", 800), ("Space", 700)):
        j.tecla(k, e)
    j.captura("c03")
    dormir(5)
    j.captura("c08")
    dormir(7)
    j.captura("c15")
    j.tecla("D:1500", 1600)
    j.tecla("Space+L", 300)
    j.captura("g1")
    j.tecla("Space+L", 300)
    dormir(0.7)
    j.captura("g2")
    j.tecla("D:1500", 1600)
    j.tecla("Space+L", 300)
    dormir(0.5)
    j.captura("g3")
    dormir(1.5)
    j.captura("g4")
    j.tecla("A:1200", 1300)
    j.tecla("D:2500", 2600)
    j.tecla("Space+L", 300)
    dormir(0.8)
    j.captura("g5")
    dormir(2)
    j.captura("g6")


def _satan(j, par):
    # Leyenda de Mr. Satan (src/pasarela.cpp, DBZ3_TEST_PASARELA=auto,seg=8): empieza sola desde el menu principal y
    # avanza cada 8 s; RINGOUT gana cada combate a los 5 s. desde=N empieza en el paso N (25 = Cell, el ultimo ->
    # final). Orden de B1 (F6): titulo, dificultad, prologo, Yamcha sin tarjeta, resultado con la cuenta, tablero de
    # 11 caras y la escena 3D del retador. El registro llega con unos segundos de retraso.
    d = int(par.get("desde", "0"))
    j.log(r"pasarela: prueba: disponible true; empieza", 90)
    j.log(rf"pasarela: paso {d + 1}/\d+", 20)
    dormir(3)
    j.captura("a_entrada")
    if d == 0:
        j.log(r"pasarela: titulo: START", 30)
        dormir(3)
        j.captura("a2_dificultad")
        j.log(r"pasarela: prologo 2/7", 40)
        dormir(1)
        j.captura("b_prologo")
    else:
        j.log(r"hub: combate nativo", 40)
        j.log(r"pasarela: final de la leyenda", 90)
        dormir(2)
        j.captura("e_final_cuenta")
        dormir(6)
        j.captura("f_final_total")
        return
    j.log(r"hub: combate nativo", 60)
    if par.get("cam") == "1":
        j.log(r"pasarela: paso \d+ estado del combate 4", 90)   # tras la cinematica de entrada: pelea de verdad
        return _cam_seq(j)
    if par.get("golpes") == "1":                    # P3: Mr. Satan pega (puntos HIT/COMBO de B1 y su aviso)
        j.log(r"pasarela: paso \d+ estado del combate 4", 60)
        j.tecla("Right 700", 100)
        for k in ["L", "L", "L", "P", "L", "L", "P", "L"]:
            j.tecla(k, 220)
        j.captura("c_puntos")
    if par.get("cell") == "1":                      # s9b: escena de los Juegos de Cell (7 pasos) antes del combate 1
        for k in range(1, 8):
            j.log(rf"cinematica: paso {k}/", 90 if k == 1 else 40)
            dormir(1.6)
            j.captura(f"c_cell{k}")
    dormir(4)
    j.captura("c_combate")
    j.log(r"\): resultado", 150)
    dormir(1)
    j.captura("d_resultado")
    j.log(r"pasarela: paso 3/\d+ \(charla", 40)
    dormir(3)
    j.captura("e_tablero")
    j.log(r"cinematica: paso 1/", 60)                # la escena del retador va tras su tablero (RINGOUT la corta)
    dormir(1.5)
    j.captura("f_escena")


def _r3_cine(j, par):
    # frente R3/F6 (src/cinematica.cpp): escena 3D del retador tras su tablero. desde=2 = tablero de Ten Shin Han (1.a
    # charla con texto y voces) y su escena; desde=1 = Yamcha: sin escena (B1 no tiene charla para el 1.o). Sin
    # RINGOUT para que la escena se vea entera. prologo=1: el "Mr. Satan's Style".
    d = int(par.get("desde", "2"))
    j.log(r"pasarela: prueba: disponible true; empieza", 90)
    if par.get("prologo") == "1":
        for k in range(4):
            j.log(rf"pasarela: prologo {k + 1}/", 40)
            dormir(2)
            j.captura(f"p{k + 1}_prologo")
        return
    if d == 1:
        j.log(r"hub: combate nativo", 60)
        j.log(r"pasarela: paso \d+ estado del combate 4", 60)
        dormir(6)
        j.captura("a_yamcha_sin_escena")
        return
    if d == 2:
        j.log(r"pasarela: paso 3/\d+ \(charla", 40)
        dormir(3)
        j.captura("b_tablero")
    j.log(r"hub: combate nativo", 60)
    if par.get("ki") == "1":                        # sonda de la carga de ki: 11 combinaciones de 2,5 s
        for k in range(1, 12):
            j.log(rf"cinematica: paso {k}/", 120 if k == 1 else 30)
            dormir(1.8)
            j.captura(f"k{k:02d}")
        return
    if par.get("ringout") == "1":                   # victoria nativa tras la escena cortada (sonda de codigos)
        j.log(r"cinematica: (terminada|cortada)", 120)
        for i in range(4):
            dormir(2)
            j.captura(f"v{i}_victoria")
        return
    espera = {1: 1.5, 2: 3.0, 3: 1.5, 4: 1.5}
    for k in range(1, 5):
        j.log(rf"cinematica: paso {k}/", 60)
        dormir(espera[k])
        j.captura(f"c{k}_paso")
    j.log(r"cinematica: terminada", 30)
    dormir(3)
    j.captura("d_pelea")


def _r3_golpes(j, par):
    # frente R3: combo del jugador (Fin::combo_max, para R1) y codigo de la carga de ki (sonda DBZ3_CINE_TRAZA): Leyenda
    # de Mr. Satan contra Yamcha sin escena, el rival es el muneco quieto; Y+B (P+Backspace) mantenido y luego un combo
    j.log(r"pasarela: prueba: disponible true; empieza", 90)
    j.log(r"pasarela: paso \d+ estado del combate 4", 120)
    dormir(1)
    j.tecla("P+Backspace 2500", 300)
    j.captura("a_ki")
    dormir(1)
    j.tecla("Right 700", 100)
    for k in ["L", "L", "L", "P", "L", "L", "P", "L"]:
        j.tecla(k, 220)
    j.captura("b_combo")
    j.log(r"combo mayor del jugador [1-9]", 20)


def _fusion_yamhan(j, par):
    # frente B (src/fusion.cpp): combate normal Yamcha contra Vegeta (DBZ3_TEST_BATTLE); DBZ3_TEST_FUSION=3 hace que
    # el lado 1 se fusione a los 3 s de pelea con la carga del relevo: Yamcha pasa a Yamhan sin cerrarse
    j.log(r"tag: empieza un combate", 60)
    _esperar_pelea(j)
    j.captura("01_yamcha")
    if par.get("gesto") == "1":                     # P+K+G de verdad (X+A+B) mantenido 1,5 s, sin DBZ3_TEST_FUSION
        # P+K+G en el teclado = P+L+Space (Y+X+A, botones D000 en el combate; sonda DBZ3_FUSION_SONDA). X+A+B
        # (L+Space+Backspace, E000) y Y+X+B (B000) no lo son. Se mantiene 2 s y al soltar sale la fusion
        for _ in range(3):                          # (la pulsacion del arnes a veces no llega entera)
            dormir(1)
            j.tecla("P+L+Space 2000", 800)
            if re.search(r"fusion: lado 1 mantiene", j.texto_log()):
                break
        j.log(r"fusion: lado 1 mantiene P\+K\+G", 10)
    j.log(r"fusion: lado 1: id 13 -> Yamhan", 30)
    j.log(r"tag: luchador .* en combate: id \d+", 30)
    for i in range(6):
        j.captura(f"02_{i:02d}")
        dormir(0.3)
    dormir(4)
    j.captura("03_yamhan")
    j.log(r"tag: pose de entrada|fusion", 5)


def _bordes(j, par):
    # frente C (SDK, dbz3_texture_pack.cpp): con "Bordes dorados" apagado la tira "borde" de los menus del juego se
    # sube transparente. --par bordes=true|false (REX_DBZ3_UI_SIDE_BORDERS). Menu principal y Duelo.
    dormir(3)
    j.captura("a_menu_principal")
    _a_duelo(j)
    j.captura("b_duelo")
    if par.get("bordes", "false") == "false":
        j.log(r"pack 'bordes dorados apagados' (reemplaza|subido)", 10)


def _tablero(j, par):
    # frente P2 (ronda 3): Pasarela > Dragon World de B2 (DBZ3_TEST_MISIONES=1,reset lo abre desde el menu principal
    # en la fase 1). Todo de la ISO de B2: mapa cenital 346 en perspectiva, fichas 342, iconos 398, #YDW 387.
    # Preparacion (fase y companero) -> Space empieza -> W elige la casilla de arriba (2) -> Space mueve a Goku ->
    # Backspace (B, el circulo de B2) pasa con el companero -> S elige la casilla 3 (Saibaman) -> Space = contacto "!!" -> tarjeta -> Space = combate.
    j.log(r"tablero b2: fase 1 leida", 90)
    dormir(3)
    j.captura("a_preparacion")
    j.tecla("Space", 2500)
    # R7: la intro del Mundo Dragon (DATA_<idioma> 155) tapa el tablero: B la salta; luego los guiones del turno 1
    # (sus ventanas se cierran solas a los 3 s) tienen que acabar antes de poder mover
    j.log(r"tablero b2: escena T155", 15)
    dormir(1.8)   # la intro (pantalla 5 de B2) solo se salta con START a partir del cuadro 100 (FUN_002a5330)
    j.tecla("Return", 1500)
    j.captura("a1_llegada")   # R7: efectos del banco 343 (capsulas de Raditz y Nappa)
    j.log(r"tablero b2: escena M207", 30)
    dormir(1.5)
    j.captura("a1b_charla")   # cabezas de B2 (CMN 1196)
    # orden 4 del guion 301: ventana de mensaje (0 y 78) que espera a A antes de la orden 69. El test antiguo
    # no la cerraba y se quedaba 60 s esperando la eleccion (fallo de tiempo, no del juego).
    j.tecla_hasta_log("Space", r"tablero b2: script 301: eleccion de 1 aliado", intentos=10, seg=4)
    # orden 69 del guion 301: eleccion de 1 aliado (2 en las fases IV, V y IX); Space elige el primero
    dormir(1)
    j.captura("a2_aliado")
    # desde el 22/10 hay "Is this okay?" (FUN_002A1640) tras marcar, con "No" resaltado: Space marca, W pasa a Si, Space confirma
    j.tecla_hasta_log("Space", r"tablero b2: aliado marcado", intentos=4, seg=3)
    dormir(1.0)                                    # T2 11/11: con dbz3_b2_fx_nativo el dialogo no lee mandos 26 cuadros
    j.tecla("W", 400)
    j.tecla_hasta_log("Space", r"tablero b2: aliado elegido", intentos=2, seg=3)
    j.log(r"tablero b2: guiones terminados", 60)
    dormir(1)
    j.captura("b_tablero")
    # pasarela_b2.cpp (~4860-4935): al empezar Goku ya va seleccionado (g_sel); W en ese paso cambia la ficha al companero,
    # por eso ya no se pulsa. Space (A) entra en "elegir casilla" (destino = primera vecina); otro Space (A) mueve.
    j.captura("c_destino")
    j.tecla("Space", 1500)
    j.tecla_hasta_log("Space", r"tablero b2: turno 1: .* a la casilla", intentos=3, seg=4)
    j.captura("d_movimiento")
    # F4: triangulo (P = Y) abre el menu del original (Salir / Reiniciar) y su Si/No; P vuelve atras dos veces
    j.tecla("P", 900)
    j.log(r"tablero b2: menu abierto", 10)
    j.captura("d2_menu")
    j.tecla("Space", 900)
    j.captura("d3_si_no")
    j.tecla("P", 600)
    j.tecla("P", 900)
    # R7: los Saibaman de la fase I salen ahora de sus guiones (ya no hay uno fijo en la casilla 3); Raditz (movimiento
    # 5 = sigue a la pieza 1, Goku) viene hacia Goku: se pasa turno (B) hasta el contacto. A cierra antes las ventanas
    # de mensaje del guion (ordenes 4/6): con una abierta, B no pasa turno y el test se quedaba sin contacto.
    # Dos B seguidas: la primera cancela el destino (si lo hay) y la segunda pasa turno. Space (A) solo cuando el log
    # tiene el contacto: su ventana de texto no la cierra B. Space suelto entre B y B creaba un ciclo destino/cancelar
    # que nunca pasaba turno (pasarela_b2.cpp ~4938). 40 vueltas: el turno rival tarda varios segundos.
    for _ in range(40):
        j.tecla("Backspace", 2500)
        j.tecla("Backspace", 2500)
        txt = j.texto_log()
        if re.search(r"tablero b2: combate:", txt):
            break
        if re.search(r"tablero b2: contacto ", txt):
            j.tecla("Space", 800)
    j.log(r"tablero b2: combate:", 20)
    j.captura("e_contacto")
    dormir(2)
    j.captura("f_tarjeta")
    j.tecla("Space", 1000)
    j.log(r"misiones: tablero combate", 20)
    if par.get("cam") == "1":
        return _cam_seq(j)
    dormir(24)
    j.captura("g_combate")


def _r2_nave(j, par):
    # X0h: flujo actual de la nave (A2nave, fines_nave.py): 1P/2P -> torre de plantas -> rueda 1P -> menu -> rueda COM ->
    # burbuja -> tarjeta -> combate (acotado por DBZ3_TEST_NAVE_TIEMPO, 6 s) -> resultado. --par prueba=0..3 = planta I..IV.
    # El flujo antiguo (lista de pruebas + S S) ya no existe: por eso fallaba hasta a x1.
    # DS131: se pulsa siguiendo las pantallas del log y sus esperas reales (DS127, 0x263A80 = 60 cuadros de rueda,
    # 0x2629B0 = 31 de 1P/2P, burbuja 45, salida de la lista 21). Antes iba a ciegas con 1500/600 ms y un Space se
    # perdia al entrar en la rueda (necesita 1 s); el guion acababa un pantalla antes y la tarjeta VS ("A ¡A luchar!")
    # se quedaba esperando su A. El ultimo Space de ahora es el de la tarjeta, como en el original.
    j.log(r"nave: entrar", 90)
    dormir(3.5)
    j.captura("a_nave")
    j.log(r"nave: pantalla modo", 20)
    dormir(0.8)                                 # 0x265310: sin mandos hasta 31 cuadros
    j.tecla("Space", 900)                       # 1P/2P -> torre
    j.log(r"nave: pantalla planta", 20)
    dormir(1.1)                                 # 0x264D00: la lista no lee mandos hasta 61 cuadros (la entrada)
    for _ in range(3):
        j.tecla("W", 300)
    for _ in range(int(par.get("prueba", "2"))):
        j.tecla("S", 300)
    dormir(0.3)
    j.tecla("Space", 400)                       # -> rueda 1P (salida de la lista: 21 cuadros)
    j.log(r"nave: pantalla rueda 1P", 20)
    dormir(1.1)                                 # 0x263A80: la rueda no acepta hasta 60 cuadros
    j.tecla("Space", 400)                       # -> menu
    j.log(r"nave: pantalla menu", 20)
    dormir(0.4)
    j.tecla("Space", 400)                       # -> rueda COM
    j.log(r"nave: pantalla rueda COM", 20)
    dormir(1.1)                                 # 60 cuadros de la rueda del COM
    j.tecla("Space", 400)                       # -> burbuja
    j.log(r"nave: pantalla burbuja", 20)
    dormir(0.9)                                 # la burbuja acepta desde 45 cuadros
    j.captura("b_burbuja")
    j.tecla("Space", 800)                       # elige el escenario -> tarjeta VS
    j.log(r"nave: prueba \d+:", 20)            # 31/10: sin tarjeta VS (como el original): el escenario lanza el combate
    if par.get("golpes"):                       # B2_FASE2: planta I, KO del rival a Cuadrado (original: 40 pulsaciones)
        j.log(r"nave paso 1 estado del combate 4", 60)
        for _ in range(int(par["golpes"])):
            j.tecla("L", 250)
            if "el rival se levanta" in j.texto_log():
                break
    if os.environ.get("DBZ3_PRE_FOTOS"):        # preocupa: HUD del combate para compararlo con el original
        dormir(22)
        j.captura("e_combate")
        dormir(4)
        j.captura("f_combate")
    j.log(r"nave: fin:", 240)
    # fin con 'gana el lado 0' = ganador -1: se acabo el tiempo (6 s) sin que nadie perdiera vida o salio por la pausa; el
    # juego vuelve a la torre SIN pantalla de resultado (Resultado() en pasarela_nave.cpp). Es una salida valida, no un fallo.
    if par.get("prueba", "2") == "0":
        # planta I = supervivencia: ganar encadena el rival siguiente ("pantalla otra"), no hay resultado hasta perder
        j.log(r"nave: (pantalla otra|resultado de la prueba)", 30)
    elif "nave: fin: gana el lado 0," not in j.texto_log():
        j.log(r"nave: resultado de la prueba", 30)
    else:
        j.log(r"nave: pantalla planta", 30)
        j.info("combate sin ganador (tiempo): vuelve a la torre sin resultado")
    dormir(2)
    j.captura("d_resultado")


def _luna13_b2_vineta(j, par):
    # Luna 13: reproduce la navegación manual de _tablero en la fase pedida (IV o IX).
    fase = int(par.get("fase", "4"))
    if fase not in (4, 9):
        raise Fallo("luna13_b2_vineta solo admite fase=4 o fase=9")
    j.log(r"tablero b2: fase %d leida" % fase, 90)
    j.captura("a_presentacion")
    # Igual que _tablero: avanzar las ventanas del guion hasta la selección de aliados.
    j.tecla_hasta_log("Space", r"tablero b2: script 301: eleccion de 2 aliado", intentos=30, seg=4)
    dormir(0.5)
    j.captura("b_aliados")
    # R18 dsB2_VINETA: con el tablero del ELF compartido las teclas manuales de 150 ms se pierden
    # entre cuadros del interprete; el piloto de aliados (DBZ3_TEST_B2_ALIADOS) elige y confirma.
    original = "b2trad:" in j.texto_log()
    if original:
        j.log(r"tablero b2: aliado marcado: .* quedan 1", 60)
        j.log(r"tablero b2: aliado marcado: .* quedan 0", 60)
        j.log(r"tablero b2: aliado elegido", 60)
    else:
        j.tecla_hasta_log("Space", r"tablero b2: aliado marcado: .* quedan 1", intentos=4, seg=3)
        j.tecla("S", 450)                          # segunda ficha, siguiendo el control de _tablero
        j.tecla_hasta_log("Space", r"tablero b2: aliado marcado: .* quedan 0", intentos=4, seg=3)
        dormir(1.0)                                # T2 11/11: con dbz3_b2_fx_nativo "Is this okay?" no lee mandos 26 cuadros
        j.tecla("W", 400)                          # el original deja Sí arriba en la confirmación
        j.tecla_hasta_log("Space", r"tablero b2: aliado elegido", intentos=3, seg=4)
    j.log(r"tablero b2: guiones terminados", 90)
    dormir(0.8)
    j.captura("c_tablero")
    if fase == 9:
        # Reproduce las teclas y tiempos de tools/dorados/b2_fase9.json tras elegir aliados:
        # primer A -> mapa (p1); segundo A -> ventana cómica P (p2); tercero A -> Battle! (p3).
        for nombre, espera in (("p1", 4.0), ("p2", 9.0), ("p3", 9.0)):
            j.tecla("Space", 0)
            dormir(espera)
            j.captura(nombre)
            if nombre == "p2":                         # captura medida: Goku vs. Saibaman en el panel cómico
                j.captura("vineta_fase_ix")
                return
    # Mismo patrón de _tablero: A elige destino; repetir pulsaciones cortas de A hasta registrar el contacto P.
    j.tecla("Space", 1500)
    j.tecla_hasta_log("Space", r"tablero b2: escena P\d+", intentos=12, seg=4)
    dormir(0.5)
    j.captura("vineta_fase_%s" % ("iv" if fase == 4 else "ix"))


def _luna13_nave_rueda(j, par):
    # Luna 13: el mismo recorrido que _r2_nave, detenido en la rueda 1P para capturar a Goku.
    j.log(r"nave: entrar", 90)
    dormir(3.5)
    j.captura("a_nave")
    j.tecla("Space", 900)                       # 1P/2P -> torre
    for _ in range(3):
        j.tecla("W", 300)
    for _ in range(int(par.get("prueba", "2"))):
        j.tecla("S", 300)
    j.log(r"nave: pantalla planta", 20)
    j.tecla("Space", 1500)                      # -> rueda 1P
    # Muestreo fino para fijar el instante de captura respecto al ciclo de animación de Goku.
    limite = time.time() + 30
    while not re.search(r"nave: pantalla rueda 1P", j.texto_log()):
        if time.time() >= limite:
            raise Fallo("no llegó a la rueda de selección 1P")
        time.sleep(0.02)
    j.info("log ok: nave: pantalla rueda 1P")
    dormir(1.5)
    j.captura("rueda_goku")


def _r2_fase1(j, par):
    # frente R2 (ronda 4): la fase I del Dragon World entera en automatico (DBZ3_TEST_MISIONES=1,auto,reset: Goku va
    # al rival mas cercano; DBZ3_TEST_RINGOUT gana cada combate a los 5 s). Presentacion del script 301, combates,
    # sucesos de contacto (T4/T5) y "Fase completada".
    j.log(r"tablero b2: script 301: mensaje", 120)
    dormir(1)
    j.captura("a_presentacion")
    j.log(r"misiones: tablero combate", 120)
    dormir(20)
    j.captura("b_combate")
    j.log(r"tablero b2: .*fase 1 completada", 1500)
    dormir(0.4)   # el automatico pasa de pantalla a los 1,4 s
    j.captura("c_fase_completada")
    j.log(r"tablero b2: fase 2 leida", 30)
    dormir(1.5)
    j.captura("d_fase2_presentacion")


def _prep_saibaman(j, par, env):
    # dsSAIBAMAN (R20): deja en la copia las cuatro fuentes de traje del Saibaman (recolor del nativo) y
    # monta el roster, igual que hace JUGAR: los modelos salen de los datos del juego, no del repositorio.
    # La copia puede quedarse sin partida (otra prueba la restaura vacia): sin save, el juego se queda en el
    # video de apertura. Se siembra una partida de otra copia del banco si falta (la transaccion la devuelve).
    ud = j.dest / "user_data" / "dbz3"
    if not (ud / "B13EBABEBABEBABE").is_dir():
        for otra in ("smoke_b", "smoke_c", "du_test"):
            save = BASE / otra / "user_data" / "dbz3" / "B13EBABEBABEBABE"
            if save.is_dir():
                shutil.copytree(save, ud / "B13EBABEBABEBABE", dirs_exist_ok=True)
                print(f"  partida sembrada desde {save}", flush=True)
                break
    mods = j.dest / "mods"
    mods.mkdir(parents=True, exist_ok=True)
    origen = R / "mod center hd" / "campanas" / "trajes_saibaman"
    if not origen.is_dir():
        raise Fallo("faltan las recetas de traje del Saibaman (%s)" % origen)
    for nombre in ("saibaman_rojo", "saibaman_azul", "saibaman_morado", "saibaman_dorado"):
        shutil.copytree(origen / nombre, mods / nombre, dirs_exist_ok=True)
    us = j.dest / "us"
    if not (us / "data_cmn.afs").is_file():
        us = R / "us"
    r = subprocess.run([sys.executable, str(R / "mod center hd" / "roster_build.py"), "construir",
                        "--mods", str(mods), "--us", str(us), "--force"],
                       capture_output=True, text=True, errors="replace")
    if r.returncode != 0:
        raise Fallo("roster_build con los trajes del Saibaman: codigo %d: %s"
                    % (r.returncode, (r.stderr or r.stdout)[-500:]))
    print("  trajes del Saibaman montados: " + (r.stdout.strip().splitlines() or [""])[-1], flush=True)


def _b2_reg(j, par):
    # Regresion del tablero de B2 en una sola corrida: fase y desenlace por --par (los mismos cinco
    # desenlaces de la matriz de PRUEBAS_TOTALES). No usa --forzar: si el juego no escribe sus
    # lineas, el escenario falla y se anota, no se da por bueno.
    fase = int(par.get("fase", "1"))
    kind = par.get("desenlace", "base")
    aliados = 2 if fase in (4, 5, 9) else 1
    j.log(r"tablero b2: fase %d leida" % fase, 240)
    dormir(2.0)
    j.tecla("Space", 2500)   # preparacion -> tablero
    if fase == 1:   # la intro T155 solo se salta con START (como en el escenario del Saibaman)
        dormir(4.0)
        j.tecla("Return", 1500)
    j.tecla_hasta_log("Space", r"tablero b2: script [0-9]+: eleccion de %d aliado" % aliados,
                      intentos=40, seg=4)
    if aliados == 1:
        j.tecla_hasta_log("Space", r"tablero b2: aliado marcado: .* quedan 0", intentos=4, seg=3)
    else:
        j.tecla_hasta_log("Space", r"tablero b2: aliado marcado: .* quedan 1", intentos=4, seg=3)
        j.tecla("S", 450)
        j.tecla_hasta_log("Space", r"tablero b2: aliado marcado: .* quedan 0", intentos=4, seg=3)
    j.tecla("W", 400)
    j.tecla_hasta_log("Space", r"tablero b2: aliado elegido", intentos=4, seg=3)
    j.log(r"tablero b2: guiones terminados", 90)
    j.captura("01_tablero")
    vueltas = 22 if kind == "defensiva" else (16 if kind == "derrota" else 14)
    for _ in range(vueltas):
        j.tecla("Backspace", 2600)
        j.tecla("Backspace", 2600)
    j.log(r"tablero b2: (combate: |contacto )", 120)
    j.log(r"resultado del suceso [0-9]+: codigo [0-9]+", 480)
    j.captura("03_resultado")
    j.log(r"tablero b2: script [0-9]+: orden (41|42), fase [0-9]+ (completada|perdida)", 240)
    j.captura("04_cierre")


def _b2_saibaman(j, par):
    # dsSAIBAMAN (R20): combate del tablero de B2 contra el Saibaman del modo de sprites pedido (por
    # defecto 1: la variante de color de la fase I). El gancho DBZ3_TEST_B2_SAIBAMAN usa el mismo
    # Contacto que un choque; la captura tiene que enseñar el recolor en la pelea.
    want = str(par.get("modo", "1"))
    j.log(r"tablero b2: fase 1 leida", 120)
    dormir(2)
    j.tecla("Space", 2500)                       # preparacion -> tablero
    j.log(r"tablero b2: escena T155", 20)
    dormir(1.8)                                  # la intro solo se salta con START desde el cuadro 100
    j.tecla("Return", 1500)
    j.tecla_hasta_log("Space", r"tablero b2: script 301: eleccion de 1 aliado", intentos=12, seg=4)
    j.tecla_hasta_log("Space", r"tablero b2: aliado marcado", intentos=4, seg=3)
    dormir(1.0)
    j.tecla("W", 400)
    j.tecla_hasta_log("Space", r"tablero b2: aliado elegido", intentos=4, seg=3)
    j.log(r"tablero b2: guiones terminados", 60)
    j.log(r"tablero b2: prueba: contacto con el Saibaman modo %s\b" % want, 60)
    j.captura("a_contacto")
    j.tecla_hasta_log("Space", r"tablero b2: combate:", intentos=15, seg=3)
    j.log(r"misiones: tablero combate", 60)
    j.log(r"traje del jugador .* del rival", 90)
    dormir(12)
    j.captura("b_saibaman_color")
    dormir(6)
    j.captura("c_saibaman_color")
    dormir(6)
    j.captura("d_saibaman_color")
    dormir(6)
    j.captura("e_saibaman_color")


def _b2_hoja(j, par):
    # hoja del roster del tablero de B2 (31/10): DBZ3_TEST_B2_HOJA=N pinta un id cada 2 s y lo anuncia en el log
    n = int(par.get("n", "41"))
    for i in range(n):
        j.log(r"dbz3 hoja: id %d\b" % i, 90 if i == 0 else 15)
        dormir(0.8)
        j.captura("fig_%02d" % i)


def _r2_deseo(j, par):
    # frente R2 (ronda 4): los deseos de Shenron (DBZ3_TEST_B2_DESEO=1 abre su pantalla al entrar al tablero) y el
    # "Portal de la nave de Babidi", que abre la Nave en la Pasarela.
    j.log(r"tablero b2: fase 1 leida", 90)
    dormir(3)
    j.captura("a_te_concedere")
    j.tecla("Space", 1000)
    j.captura("b_lista")
    j.tecla("S", 800)
    j.captura("c_otro_deseo")
    j.tecla("W", 800)
    j.tecla("Space", 1200)
    j.log(r"deseo: portal de la nave de Babidi", 10)
    j.captura("d_aceptable")
    j.tecla("Space", 1200)
    j.captura("e_debo_irme")
    j.tecla("Space", 2500)
    j.captura("f_fase_1")


def _r2_shen_foto(j, par):
    # DBZ3_TEST_SHEN_T="s1,s2,..." congela la escena de Shenron en esos segundos; Espacio pasa al siguiente (hoja lado a lado)
    j.log(r"tablero b2: fase 1 leida", 90)
    dormir(3)
    for i in range(len(par.get("t", "").split(",")) if par.get("t") else 1):
        j.captura("t%02d" % i)
        j.tecla("Space", 1000)


def _r2_fases(j, par):
    # frente R2 (ronda 4): las fases del Dragon World seguidas en automatico desde la fase `desde` (1 = la II) hasta la
    # IX: la ficha va a la Bola de la fase y luego al rival mas cercano; DBZ3_TEST_RINGOUT gana los combates.
    desde = int(par.get("desde", "1"))
    hasta = int(par.get("hasta", "9"))   # --par hasta=N: para tras la fase N (una fase por prueba)
    for n in range(desde + 1, hasta + 1):
        # nB2 tarde: la fase IX con el fix supera 1200 s; 1500 como r2_fase9_final.
        j.log(r"tablero b2: .*fase %d completada" % n, 1500)
        dormir(0.4)
        j.captura("fase_%d_completada" % n)


def _b2_fase5_derrota(j, par):
    # B4 (DS146 §5, DS125 §3.3): fase V perdida a proposito. El guion 306 de la fase trae la orden 43 (derrota) al
    # final; DBZ3_TEST_B2_EVENTO=306 lo arranca al cargar la fase (pasarela_b2.cpp:1306). A en el GAME OVER (404 #0,
    # pasarela_b2.cpp:7151) reintenta la fase (pasarela_b2.cpp:7182).
    j.log(r"tablero b2: fase 5 leida", 90)
    dormir(2)
    j.captura("a_fase5")
    # nB2: la fase V abre la preparacion (tarjeta "Stage 5") y el guion 301 pide
    # elegir 2 aliados y cerrar sus ventanas; sin eso el 306 forzado no corre.
    j.tecla("Space", 2500)
    j.tecla_hasta_log("Space", r"eleccion de 2 aliado", intentos=12, seg=4)
    j.tecla_hasta_log("Space", r"aliado marcado: .* quedan 1", intentos=4, seg=3)
    j.tecla("S", 450)
    j.tecla_hasta_log("Space", r"aliado marcado: .* quedan 0", intentos=4, seg=3)
    j.tecla("W", 400)
    j.tecla_hasta_log("Space", r"aliado elegido", intentos=3, seg=4)
    for _ in range(40):
        if re.search(r"script \d+: orden 43, fase 5 perdida", j.texto_log()):
            break
        j.tecla("Space", 350)
        dormir(0.8)
    j.log(r"tablero b2: script 306: orden 43, fase 5 perdida", 60)   # pasarela_b2.cpp:1930
    dormir(0.5)
    j.captura("b_game_over")
    j.tecla("Space", 1500)
    j.log(r"tablero b2: reintento de la fase 5 \(A en GAME OVER\)", 30)   # pasarela_b2.cpp:7182
    j.log(r"tablero b2: fase 5 empieza", 30)                              # pasarela_b2.cpp:1319
    dormir(1)
    j.captura("c_reintento")


def _b2_fase9_final(j, par):
    # B7 (DS146 §5, DS125 §3.5): final de la fase IX. Ganada la fase, el guion 303 pide la orden 42
    # (pasarela_b2.cpp:1938); A en la pantalla de fase completada abre Shenron si estan las 7 Bolas
    # (pasarela_b2.cpp:7169-7173) o borra la partida del Mundo Dragon y vuelve a la fase I si falta alguna
    # (pasarela_b2.cpp:7176-7178). --par bolas=1 fuerza las 7 con DBZ3_TEST_B2_BOLAS (pasarela_b2.cpp:1284).
    con_bolas = par.get("bolas", "0") == "1"
    j.log(r"tablero b2: fase 9 leida", 90)
    j.log(r"tablero b2: script \d+: orden 42, fase 9 completada", 1500)  # nB2: la fase IX (3230 ordenes, ~3x la I) no cabe en 900 s; el combate final arranca a ~900
    dormir(0.4)
    j.captura("a_fase9_completada")
    j.tecla("Space", 1500)
    if con_bolas:
        j.log(r"tablero b2: Shenron: \d+ deseos", 30)          # pasarela_b2.cpp:7173
        dormir(1)
        j.captura("b_shenron")
    else:
        j.log(r"tablero b2: fase 1 leida", 90)                 # pasarela_b2.cpp:995 (partida borrada)
        dormir(1)
        j.captura("b_partida_borrada")
        if re.search(r"tablero b2: Shenron: \d+ deseos", j.texto_log()):
            raise Fallo("sin las 7 Bolas salio la pantalla de Shenron")


def _b2_ataque_manual(j, par):
    # B8 (DS146 §5): juego normal, SIN DBZ3_TEST_RINGOUT. Fase I a mano: Goku (casilla 3) ataca a la pieza rival que
    # el guion de la fase pone en la casilla 8 (c22; el #YDW 387 la trae en la 8 y el guion la confirma con "aparece
    # Saibaman en la casilla 8"). A abre el cursor de destino, A elige la 8 (el #YDW 387 da vec [2,8,0,4] con la 2
    # como primer destino) y A mueve: Mover llama a Contacto y sale el "!!" (pasarela_b2.cpp:1410, 2589-2600).
    j.log(r"tablero b2: fase 1 leida", 90)
    dormir(3)
    j.captura("a_preparacion")
    j.tecla("Space", 2500)
    j.log(r"tablero b2: escena T155", 15)
    dormir(1.8)   # la intro (pantalla 5 de B2) solo se salta con START a partir del cuadro 100 (FUN_002a5330)
    j.tecla("Return", 1500)
    j.captura("a1_llegada")
    j.log(r"tablero b2: escena M207", 30)
    dormir(1.5)
    j.captura("a1b_charla")
    j.tecla_hasta_log("Space", r"tablero b2: script 301: eleccion de 1 aliado", intentos=10, seg=4)
    dormir(1)
    j.captura("a2_aliado")
    j.tecla_hasta_log("Space", r"tablero b2: aliado marcado", intentos=4, seg=3)
    dormir(1.0)                                    # T2 11/11: con dbz3_b2_fx_nativo el dialogo no lee mandos 26 cuadros
    j.tecla("W", 400)
    j.tecla_hasta_log("Space", r"tablero b2: aliado elegido", intentos=2, seg=3)
    j.log(r"tablero b2: guiones terminados", 60)
    dormir(1)
    j.captura("b_tablero")
    j.tecla("Space", 1200)          # A: abre el cursor de destino (g_dest = primera vecina libre, la 2)
    j.tecla("A", 500)               # izquierda: con la 2 delante, elige la rival de la 8 (la mas lejana en ese eje)
    j.captura("c_destino_rival")
    corte = len(j.texto_log())
    j.tecla("Space", 1200)          # A: mover a la 8 = ataque manual con A sobre la pieza rival
    # Con un rival en la casilla de destino, Mover no registra "turno ... a la casilla": va directo al
    # contacto (pasarela_b2.cpp:2559-2600), que es lo que se comprueba aqui.
    _log_nuevo(j, r"tablero b2: contacto Goku y |tablero b2: Goku ataca al ocupante de la casilla", corte, 25)  # "!!"
    j.captura("d_contacto")
    dormir(2)
    j.captura("f_tarjeta")
    # DS159: el contacto abre primero la charla del #SPX (la captura f_tarjeta la ensena: "X : Next"); un Space la cierra
    # y otro, tras la entrada de la tarjeta "Battle!", la acepta. El combate empieza con la linea de pasarela_b2.cpp
    # (estado 2 de la tarjeta): "tablero b2: combate: A (id N) contra B (id M), turno ..., condicion ...".
    corte = len(j.texto_log())
    j.tecla("Space", 1200)          # cierra la charla del contacto
    dormir(2.0)                     # entrada de la tarjeta "Battle!" (~80 cuadros)
    j.tecla("Space", 1200)          # tarjeta "Battle!" -> combate (sin DBZ3_TEST_RINGOUT)
    _log_nuevo(j, r"tablero b2: combate: ", corte, 60)
    dormir(1)
    j.captura("g_combate")


def _iw_misiones(j, par):
    # frente F (ronda 3): Pasarela > Misiones del Dragon de IW (DBZ3_TEST_MISIONES=4 abre el modo desde el menu
    # principal). La lista sale de la tabla del ELF de la ISO de IW (registro "IW mision N"); ficha de la mision 1
    # (Training No.1), su combate, y con --par desde=2 la ficha "no disponibles" de los entrenamientos 2-10.
    j.log(r"misiones: iw(?: \(\d+ pasos\)|: mapa de Dragon Mission)", 90)   # con el mapa de IW (P1), el mapa
    dormir(3)
    j.captura("a_ficha")
    if par.get("desde", "0") != "0":
        return
    j.tecla("Space", 2500)
    j.captura("b_tarjeta_combate")
    j.tecla("Space", 1500)
    j.log(r"misiones: iw combate", 40)
    if par.get("cam") == "1":
        return _cam_seq(j)
    dormir(12)
    j.captura("c_combate")


def _iw_mapa(j, par):
    # frente P1 (ronda 3): Pasarela > Misiones del Dragon de IW con el mapa del mundo de IW (graficos leidos de la copia
    # del jugador). desde=N = superadas hasta la N (por defecto 10: el cursor en la 11, Goku contra Raditz).
    # Mapa, ficha (MISSION START), combate (DBZ3_TEST_RINGOUT lo gana), resultado, mapa despues y cursor movido.
    j.log(r"misiones: iw: mapa de Dragon Mission", 90)
    dormir(4)
    j.captura("a_mapa")
    j.tecla("Space", 2500)
    j.captura("b_ficha")
    j.tecla("Space", 1500)
    j.log(r"misiones: iw combate", 40)
    dormir(16)
    j.captura("c_combate")
    j.log(r"misiones: iw: mision \d+ superada", 90)
    dormir(5)
    j.captura("d_resultado")
    j.tecla("Space", 2500)
    if re.search(r"misiones: iw: escena de la historia despues", j.texto_log()):   # R1: escena (FD02 tras la 11)
        dormir(2)
        j.captura("d2_escena_despues")
        # el video original (R7) se salta con A; la escena de respaldo, con B
        j.tecla("Space" if re.search(r"video de la historia 2 \(\S+\): reproduciendo", j.texto_log()) else "Backspace", 2500)
    j.captura("e_mapa_despues")
    j.tecla("D", 1500)
    j.captura("f_cursor")
    j.tecla("Backspace", 2000)
    j.captura("g_menu")


def _log_nuevo(j, regex, corte, seg):
    """Espera `regex` en el log escrito DESPUES de la posicion `corte` (evita casar una linea de antes)."""
    fin = time.time() + seg
    while time.time() < fin:
        if re.search(regex, j.texto_log()[corte:]):
            j.info(f"log ok (nuevo): {regex}")
            return
        time.sleep(0.5)
    raise Fallo(f"el log no contiene '{regex}' tras {seg} s desde la marca")


def _iw_cadena_combate(j):
    # Rama de combate de iw_cadena (--par ruta=... hasta una mision): ficha -> MISSION START -> combate -> resultado ->
    # escena de la historia si la hay -> mapa. DBZ3_TEST_RINGOUT (env del escenario) gana el combate.
    j.captura("c_ficha_combate")
    j.tecla("Space", 1800)                           # MISSION START (src/pasarela_iw.cpp, ficha)
    j.log(r"misiones: iw combate", 60)               # src/pasarela_misiones.cpp:1711 (kClaves "iw")
    j.captura("d_combate")
    j.log(r"misiones: iw: mision \d+ superada", 240)  # src/pasarela_misiones.cpp:1492
    dormir(5)
    j.captura("e_resultado")
    corte = len(j.texto_log())
    j.tecla("Space", 2500)
    if re.search(r"misiones: iw: escena de la historia despues", j.texto_log()):
        dormir(2)
        j.captura("f_escena_despues")
        j.tecla("Space" if re.search(r"video de la historia 2 \(\S+\): reproduciendo", j.texto_log()) else "Backspace", 2500)
    _log_nuevo(j, r"iw mapa: vuelta de combate: ScreenTransition_PushCommands", corte, 90)
    j.captura("g_vuelta_mapa")


def _iw_cadena(j, par):
    # Recorre el mapa real de IW como jugador: mapa -> casilla -> minijuego o combate -> resultado -> mapa.
    # Casilla por defecto: el minijuego 0x7D0 (Raditz) de la saga 0. Segun el #DMD 1093 (src/pasarela_iw.cpp:1155-1165)
    # la mision 11 (cursor con desde=10) esta en (890,610) y 0x7D0 en (920,700), asi que una S la elige
    # (Story_PickObjectAtCursor, src/pasarela_iw.cpp:2863-2884). Otras rutas desde la mision 11: 0x7D1 (1035,134) SDD,
    # 0x7D2 (815,98) WW, 0x7D3 (1090,108) SDDW, 0x7D4 (692,457) WA; --par ruta=... las sustituye (vacio = no moverse).
    j.log(r"misiones: iw: mapa de Dragon Mission", 90)
    dormir(4)
    j.captura("a_mapa")
    for tecla in par.get("ruta", "S").split(","):
        if tecla.strip():
            j.tecla(tecla.strip(), int(par.get("ms", "500")))   # ms: con el mapa de IW original la palanca anda mientras se pulsa
    j.captura("b_casilla")
    # La casilla puede ser minijuego (tipo 0) o mision (ficha y combate): ramas distintas.
    j.tecla_hasta_log("Space", r"misiones: iw: ficha de la mision|iw seleccion: ficha minijuego|misiones: iw: minijuego 0x|dbz3 iwmini: casilla 0x", 30, 1)
    if re.search(r"misiones: iw: ficha de la mision", j.texto_log()):
        return _iw_cadena_combate(j)
    if re.search(r"iw seleccion: ficha minijuego", j.texto_log()):
        # La ficha original del mini empieza en DIFFICULTY; MISSION START es
        # la tercera fila. No confundir su selección de personaje con un combate.
        j.captura("b2_ficha_minijuego")
        j.tecla("S", 300)
        j.tecla("S", 300)
        j.tecla("Space", 1800)
    # La escena previa solo existe en algunas casillas; si aparece, capturarla y esperar fin.
    if re.search(r"misiones: iw: minijuego .* video previo", j.texto_log()):
        j.captura("c_video_previo")
        corte_video = len(j.texto_log())
        j.log(r"misiones: iw: video de la historia .*: (?:reproduciendo|sin video, subtitulos sobre el mapa)", 60)
        if re.search(r"video de la historia .*: reproduciendo", j.texto_log()[corte_video:]):
            dormir(2.2)         # el FD01A dura ~3,3 s: fotograma real del video, no el fundido de la carga
            j.captura("d_video_fin")
        j.tecla("Space", 1000)  # START/A salta el video y avanza la escena previa.
        j.log(r"misiones: iw: video previo .* acabado: empieza el minijuego", 180)
        if not re.search(r"video de la historia .*: reproduciendo", j.texto_log()[corte_video:]):
            j.captura("d_video_fin")
    j.log(r"iwmini: salida puesta", 90)
    j.captura("e_minijuego_inicio")
    corte = len(j.texto_log())   # antes del final: sin piloto la vuelta al mapa sale en el mismo cuadro que el resultado
    # DS159: 0x7D0 (MSNMW) es un combate: sin piloto automatico acaba con "modulo 0x...: resultado listo" y no con
    # "META/TIEMPO" (esa linea solo la escriben los modulos de carrera/vuelo). Vale cualquiera de las dos.
    j.log(r"iwmini: (?:META|TIEMPO): tiempo|iwmini: modulo 0x[0-9A-Fa-f]+: resultado listo", 300)
    j.captura("f_minijuego_fin")
    j.log(r"iwmini: modulo 0x[0-9A-Fa-f]+: resultado listo", 45)
    j.captura("g_resultado")
    j.tecla("Space", 2500)
    _log_nuevo(j, r"iw mapa: vuelta de combate: ScreenTransition_PushCommands", corte, 90)
    j.captura("h_vuelta_mapa")


def _r1_historia(j, par):
    # frente R1 (ronda 4): escenas de la historia de IW. Con el reproductor de R7 (video_sfd.h): antes de la mision 11
    # el video FD01B con sus subtitulos, despues FD02 (A los salta); sin video, las escenas de respaldo (modelos de B3
    # en el combate / subtitulos sobre el mapa). desde=10: mision 11 (Goku contra Raditz).
    j.log(r"misiones: iw: mapa de Dragon Mission", 90)
    dormir(4)
    j.captura("a_mapa")
    j.tecla("Space", 2500)
    j.captura("b_ficha")
    j.tecla("Space", 1500)
    j.log(r"misiones: iw: escena de la historia antes", 20)
    if re.search(r"video de la historia \d+ \(\S+\): reproduciendo", j.texto_log()):
        dormir(6)
        j.captura("c_video_antes")
        j.tecla("Space", 1500)                       # A: salta el video
        j.log(r"misiones: iw combate", 40)
        j.captura("d_tras_video")
    else:
        j.log(r"misiones: iw combate", 40)
        j.log(r"cinematica: paso 2/", 90)   # (DBZ3_TEST_RINGOUT acaba el combate a los 5 s de pelea: corta la escena)
        dormir(0.8)
        j.captura("c_escena_antes")
        dormir(1.6)
        j.captura("d_escena_antes2")
    j.log(r"misiones: iw: mision \d+ superada", 120)
    dormir(5)
    j.captura("e_resultado")
    j.tecla("Space", 2500)
    j.log(r"misiones: iw: escena de la historia despues", 20)
    dormir(5)
    j.captura("f_escena_despues")
    j.tecla("Space", 1500)
    j.captura("g_escena_despues2")
    if not re.search(r"video de la historia 2 \(\S+\): reproduciendo", j.texto_log()):
        j.tecla("Backspace", 2000)                   # respaldo: B salta los subtitulos
    j.captura("h_mapa")
    j.tecla("Backspace", 2000)
    j.captura("i_menu")


def _r7_video(j, par):
    # frente R7 (ronda 4): reproductor de videos SFD de IW (src/video_sfd.cpp, DBZ3_TEST_VIDEO=<video>,<espera s>).
    # FD01B: 22 s, subtitulos del CRITAG del SFD (canal 2) con las imagenes de DATA_USA 78: 5,9-8,3 s, 8,3-10,1 s...
    # saltar=1: A (Space) a los 9 s y se comprueba que se cierra. Empieza al escribir dbz3_video.req (ya en el menu).
    dormir(3)
    j.captura("0_menu")
    if par.get("voces") in ("jp", "en"):   # Configuracion > Idioma voces (fila 6) > japones/ingles, y vuelta al menu
        for _ in range(5):
            j.tecla("S", 600)
        j.tecla("Space", 5000)
        for _ in range(5):
            j.tecla("S", 700)
        j.captura("0_fila_idioma")
        j.tecla("Space", 2000)
        j.captura("0_idioma_voces")
        j.tecla(par.get("flecha", "A" if par["voces"] == "jp" else "D"), 800)   # Voz: < Ingles / Japones >
        j.captura("0_idioma_elegido")
        j.tecla("Space", 2500)
        j.captura("0_idioma_hecho")
        j.tecla("Backspace", 2000)
        j.tecla("Backspace", 3000)
        j.captura("0_vuelta_menu")
    (j.dest / "dbz3_video.req").write_text("1", encoding="ascii")
    j.log(r"video: reproducir .*" + par.get("video", "FD01B"), 20)
    j.log(r"lineas de subtitulo en el CRITAG", 20)
    j.log(r"voces japonesas" if par.get("jp") == "1" or par.get("voces") == "jp"
          else r"voces inglesas: opcion del juego 1", 5)
    t0 = time.time()
    for nombre, seg in (("a_inicio", 2.5), ("b_linea1", 7.0), ("c_linea2", 9.2)):
        time.sleep(max(0.0, t0 + seg - time.time()))
        j.captura(nombre)
    j.log(r"video: mando y sonido del juego parados \(audio_gain 0", 5)
    if par.get("saltar") == "1":
        j.tecla("Space", 1500)
        j.log(r"video: .* saltado", 10)
        j.log(r"video: mando y sonido del juego devueltos", 5)
        dormir(2.5)
        j.captura("d_saltado")
        # la A que salta no debe llegar al menu nativo (antes entraba en Universo Dragon: estado 5)
        tras = j.texto_log().split("saltado", 1)[-1]
        if re.search(r"hub: menu principal estado 5", tras):
            raise Fallo("la A que salta el video llego al menu del juego")
        j.info("la A que salta no llego al menu")
        return
    time.sleep(max(0.0, t0 + 13.0 - time.time()))
    j.captura("d_linea4")
    j.log(r"video: .* leido: ", 40)
    j.log(r"video: .* acabado", 40)
    j.log(r"video: subir textura", 10)
    j.log(r"video: mando y sonido del juego devueltos", 5)
    dormir(1.5)
    j.captura("e_despues")


def _r1_road(j, par):
    # frente R1 (ronda 4): Fighter's Road de IW. Y (P) en el mapa de Dragon Mission -> eleccion del luchador
    # (D = derecha) -> A: mapa del Road (#DMD 1092) -> ficha -> combate (DBZ3_TEST_RINGOUT) -> resultado -> Y: vuelta.
    j.log(r"misiones: iw: mapa de Dragon Mission", 90)
    dormir(4)
    j.tecla("P", 2500)
    j.log(r"Fighter's Road: eleccion del luchador", 10)
    j.captura("a_eleccion")
    j.tecla("D", 1500)
    j.captura("b_eleccion2")
    j.tecla("Space", 2500)
    j.log(r"Fighter's Road con el id", 10)
    dormir(2)
    j.captura("c_mapa_road")
    j.tecla("Space", 2500)
    j.captura("d_ficha")
    j.tecla("Space", 1500)
    j.log(r"misiones: iw combate", 40)
    dormir(16)
    j.captura("e_combate")
    j.log(r"misiones: iw: mision \d+ superada", 120)
    dormir(5)
    j.captura("f_resultado")
    j.tecla("Space", 2500)
    j.captura("g_mapa_despues")
    j.tecla("P", 2000)
    j.captura("h_dragon_mission")


def _r1_traza(j, par):
    # frente R1 (ronda 4): SONDA de los entrenamientos de IW (DBZ3_R1_TRAZA): mision 2 (Training No.2: guardia, esquiva,
    # teletransporte) con el registro de la accion (X+3244) y la animacion (X+2928) de los dos luchadores ("iw traza").
    # Guardia mantenida (Space = G), toques de guardia, guardia + direcciones; el COM ataca.
    j.log(r"misiones: iw: mapa de Dragon Mission", 90)
    dormir(4)
    j.tecla("Space", 2500)
    j.captura("a_ficha")
    j.tecla("Space", 1500)
    j.log(r"misiones: iw combate", 40)
    j.log(r"iw paso 1 estado del combate 4", 90)
    dormir(1)
    j.captura("b_pelea")
    j.tecla("Space 4000", 4500)
    for _ in range(8):
        j.tecla("Space", 400)
    for k in ("D", "A", "W", "S"):
        j.tecla("Space+" + k + " 300", 600)
    j.tecla("Space 3000", 3500)
    j.captura("c_guardia")
    dormir(3)
    j.log(r"iw traza: estado 4", 5)


def _r1_entreno9(j, par):
    # frente R1 (ronda 4): Training No.9 de IW (transformarse con 2 barras de ki o mas y ganar). Goku contra Piccolo:
    # nada mas empezar la pelea, P+K+G (P+L+Space) = transformarse (Kaioken); DBZ3_TEST_RINGOUT gana a los 5 s.
    j.log(r"misiones: iw: mapa de Dragon Mission", 90)
    dormir(4)
    j.tecla("Space", 2500)
    j.captura("a_ficha")
    j.tecla("Space", 1500)
    j.log(r"misiones: iw combate", 40)
    j.log(r"iw paso 1 estado del combate 4", 90)
    j.tecla("P+L+Space 200", 900)
    j.captura("b_transformado")
    j.log(r"iw: entrenamiento: transformado", 10)
    j.log(r"misiones: iw: mision \d+ superada", 60)
    dormir(5)
    j.captura("c_resultado")


def _r1_road_rueda(j, par):
    # frente R1 (ronda 4): Fighter's Road con la rueda del select del juego. Y (P) en el mapa de Dragon Mission -> el
    # piloto lleva a Duelo > 1P VS COM -> A (Space) confirma el personaje del cursor -> el piloto vuelve -> mapa del Road.
    j.log(r"misiones: iw: mapa de Dragon Mission", 90)
    dormir(4)
    j.tecla("P", 1500)
    j.log(r"Fighter's Road: rueda del juego abierta", 30)
    dormir(2)
    j.captura("a_rueda")
    j.tecla("D", 1200)
    j.captura("b_rueda_cursor")
    j.tecla("Space", 1500)
    j.log(r"Fighter's Road con el id \d+ \(rueda del juego", 40)
    dormir(3)
    j.captura("c_mapa_road")
    j.tecla("Space", 2500)
    j.captura("d_ficha")


def _r1_traza2(j, par):
    # frente R1 (ronda 4): SONDA 2 de los entrenamientos (DBZ3_R1_TRAZA): mision 12 (Raditz, COM en Normal, ataca) y
    # guardia + direccion a rafagas cortas mientras pega, para que salgan la esquiva y el teletransporte en el registro.
    j.log(r"misiones: iw: mapa de Dragon Mission", 90)
    dormir(4)
    j.tecla("Space", 2500)
    j.tecla("Space", 1500)
    j.log(r"misiones: iw combate", 40)
    j.log(r"iw paso 1 estado del combate 4", 90)
    for i in range(70):
        j.tecla("Space+" + "DAWS"[i % 4] + " 60", 140)
        if i % 10 == 0:
            j.tecla("Space 400", 450)
    j.captura("a_fin")
    j.log(r"iw traza: estado 4", 5)


def _r1_entreno2(j, par):
    # frente R1 (ronda 4): Training No.2 de IW (guardia, esquiva y teletransporte x5). Guardia mantenida, toques de G y
    # G + izquierda/derecha a rafagas mientras el COM ataca; se comprueba que cuenta (registro "entrenamiento 2").
    j.log(r"misiones: iw: mapa de Dragon Mission", 90)
    dormir(4)
    j.tecla("Space", 2500)
    j.captura("a_ficha")
    j.tecla("Space", 1500)
    j.log(r"misiones: iw combate", 40)
    j.log(r"iw paso 1 estado del combate 4", 90)
    j.tecla("Space 3000", 3500)
    for i in range(60):
        j.tecla(("Space+" + "DA"[i % 2] + " 60") if i % 3 else "Space 60", 160)
    j.captura("b_pelea")
    j.log(r"iw: entrenamiento 2: guardia [1-9]", 5)


def _iw_disparo(j, par):
    """Familia de disparo de IW (src/iw_mini_disparo.cpp): 0x7D3, 0x7D7, 0x7D8 y 0x7DE.

    No tienen aros: el escenario generico esperaba "iwmini: aro N cogido" y fallaba siempre. Aqui se
    esperan los logs propios del modulo (DS126): "iwdisparo: juego 0x.... empieza" al acabar la
    entrada y "iwdisparo: fin:" al cerrar (Acabar). Se captura el principio, a mitad de partida y el
    final. auto=1 (de serie) deja al piloto automatico apuntando y disparando; auto=0 solo toca teclas.
    """
    clave = par.get("clave", "0x7D8")
    auto = par.get("auto", "1") == "1"
    try:                                       # el log imprime la clave en mayusculas (0x{:X})
        clave_hex = "0x%X" % int(str(clave), 0)
    except ValueError:
        clave_hex = str(clave)
    # El 0x7D7 reproduce su entrada de 520 cuadros (950); el 9 la de 440 (1000): margen de sobra.
    j.log(rf"iwdisparo: juego {re.escape(clave_hex)} empieza", 120)
    dormir(0.5)
    j.captura("a_juego")
    if auto:
        dormir(7)                              # a mitad del minijuego, con el piloto disparando
        j.captura("b_mitad")
        j.log(r"iwdisparo: (fin:|Piccolo derribado|TIEMPO|7 aciertos|FALLO|fin del 15)", 220)
        dormir(1.2)                            # deja pasar el cierre/fundido
        j.captura("c_fin")
        dormir(2.5)
        j.captura("d_resultado")
    else:
        for i, k in enumerate(("W 800", "D 800", "Space 300", "Quote 300")):
            j.tecla(k, 450)
            dormir(0.4)
            j.captura(f"b_juego{i + 1}")
        j.log(r"iwdisparo: (fin:|Piccolo derribado|TIEMPO|7 aciertos|FALLO|fin del 15)", 220)
        dormir(1.2)
        j.captura("c_fin")


def _prep_iw_minijuego(j, par, env):
    # dia1O: --par region=eu juega con el xex EU de una copia fija EU (eu_test2, s5_i1_eu), como _prep_save100.
    if par.get("region") != "eu":
        return
    if hashlib.md5((j.dest / "default.xex").read_bytes()).hexdigest().upper() != "C37EB979B762DA0AB5B8C9BA8037CE4E":
        raise Fallo("region=eu necesita una copia fija EU (default.xex EU): eu_test2 o s5_i1_eu")
    j.game_root = j.dest
    os.environ["DBZ3_TEST_PANTALLA_EU"] = "1"
    os.environ["DBZ3_TEST_CFG"] = (os.environ.get("DBZ3_TEST_CFG", "") +
                                   ';dbz3_region="eu";dbz3_game_dir="%s"' % j.dest.as_posix())
    escribir_toml(j.dest / "dbz3_user.toml")


# Protocolo de la sonda DBZ3_TEST_IWMINI (iw_minijuegos.cpp, g_test).
_IW_CLAVES = tuple(range(0x7D0, 0x7E2))
_IW_RONDA = re.compile(r"iwmini: prueba: serie (\d+)/(\d+) clave (0x[0-9A-Fa-f]+)\s*$")
_IW_INICIO = re.compile(r"iwmini: prueba: (empieza|no empieza)\s*$")
_IW_RESULTADO = re.compile(r"iwmini: prueba: resultado superado (true|false|0|1) tiempo (-?\d+) cs puntos (-?\d+) rango (-?\d+) cogidos (-?\d+)\s*$")


def _claves_serie(par):
    txt = par.get("claves", ":".join(hex(x) for x in _IW_CLAVES))
    try:
        claves = [int(x, 0) for x in txt.split(":")]
    except (ValueError, AttributeError):
        raise Fallo("iw_serie: claves debe ser una lista como 0x7D0:0x7D1") from None
    if len(claves) != len(set(claves)) or any(c not in _IW_CLAVES for c in claves):
        raise Fallo("iw_serie: claves repetidas o fuera de 0x7D0..0x7E1")
    return claves


def _ajustes_iw_serie(par):
    region = str(par.get("region", "us")).lower()
    region = "us" if region == "usa" else region
    if region not in ("eu", "us"):
        raise Fallo("iw_serie: region debe ser eu o us (usa)")
    try:
        seg = float(par.get("seg", 930))  # g_test espera hasta 18000 x 50 ms por resultado
    except (ValueError, TypeError):
        seg = 0
    if not math.isfinite(seg) or seg <= 0:
        raise Fallo("iw_serie: seg debe ser un numero positivo y finito")
    return region, _claves_serie(par), seg


def _env_iw_serie(par):
    _, claves, _ = _ajustes_iw_serie(par)
    # PM-18: reducir el volumen de la traza QTE durante la serie.
    return {"DBZ3_TEST_IWMINI": f"{claves[0]:#x},auto,serie=" + ":".join(map(hex, claves)),
            "DBZ3_TEST_IW_SIN_TRAZA_CUADRO": "1",
            "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}


def _prep_iw_serie(j, par, env):
    region, _, _ = _ajustes_iw_serie(par)
    if env.get("DBZ3_TEST_IWMINI") != _env_iw_serie(par)["DBZ3_TEST_IWMINI"]:
        raise Fallo("iw_serie: no sobreescribas DBZ3_TEST_IWMINI; usa --par claves=...")
    raiz = j.dest if region == "eu" else R
    esperado = {"eu": "C37EB979B762DA0AB5B8C9BA8037CE4E", "us": "A53E324B5D2A65EBCBF648E4F85A7271"}[region]
    xex = raiz / "default.xex"
    if not xex.is_file() or hashlib.md5(xex.read_bytes()).hexdigest().upper() != esperado:
        raise Fallo(f"iw_serie: default.xex {region.upper()} incorrecto en {raiz} (EU: usa una copia fija EU)")
    reservado = {"dbz3_region", "dbz3_game_dir", "dbz3_iso_path"}
    cfg_copia = os.environ.get("DBZ3_TEST_CFG_" + j.dest.name, "")
    if any(_kv(x)[0] in reservado for x in cfg_copia.split(";") if x):
        raise Fallo("iw_serie: quita region, game_dir e iso_path de DBZ3_TEST_CFG_<copia>")
    j.game_root = raiz
    j.args_extra = ["--log_max_file_size_mb=100"]   # maximo del SDK; la serie tambien lee rotados
    j.pantalla_eu = region == "eu"   # por instancia: no contaminar la siguiente corrida USA
    cfg = (env.get("DBZ3_TEST_CFG", "") + f';dbz3_region="{region}";dbz3_iso_path="";'
           f'dbz3_game_dir={json.dumps(raiz.as_posix(), ensure_ascii=False)}')
    escribir_toml(j.dest / "dbz3_user.toml", cfg)


def _resultados_iw_serie(texto, claves):
    """Asocia resultados a cabeceras exactas y conserva los huecos, nunca los desplaza."""
    filas = [dict(clave=f"0x{c:X}", estado="no iniciada") for c in claves]
    ronda = -1
    ultimo = None
    for linea in texto[:texto.rfind("\n") + 1].splitlines():  # omitir una escritura a medias
        if "iwmini: prueba: " not in linea:
            continue
        marca = _IW_RONDA.search(linea)
        if marca:
            n, total, c = int(marca[1]), int(marca[2]), int(marca[3], 16)
            if total != len(claves) or n != ronda + 2 or n > total or c != claves[n - 1]:
                return filas, ronda, f"cabecera inesperada: {marca[0]}"
            ronda = n - 1
            ultimo = filas[ronda]
            ultimo["estado"] = "sin confirmacion de inicio"
        elif inicio := _IW_INICIO.search(linea):
            if ultimo is None or ultimo["estado"] != "sin confirmacion de inicio":
                return filas, ronda, "inicio sin cabecera o repetido"
            ultimo["estado"] = "sin resultado" if inicio[1] == "empieza" else "no empieza"
        elif resultado := _IW_RESULTADO.search(linea):
            if ultimo is None or ultimo["estado"] != "sin resultado":
                if ultimo is not None:
                    ultimo["estado"] = "resultado sin inicio valido o repetido"
                return filas, ronda, "resultado sin inicio valido o repetido"
            ultimo.update(estado="superado" if resultado[1] in ("true", "1") else "no superado",
                          tiempo_cs=int(resultado[2]), puntos=int(resultado[3]),
                          rango=int(resultado[4]), cogidos=int(resultado[5]))
    return filas, ronda, None


def _iw_serie(j, par):
    region, claves, seg = _ajustes_iw_serie(par)
    # Entre rondas: espera de menu (hasta 10 s), liberacion (hasta 60 s), pausa 12 s.
    fin = time.monotonic() + 90
    progreso = None
    corte = None
    while True:
        texto = j.texto_log_iw_serie()
        if texto or progreso is None:
            filas, ronda, error = _resultados_iw_serie(texto, claves)
        estado = filas[ronda]["estado"] if ronda >= 0 else "no iniciada"
        if error or (ronda == len(claves) - 1 and estado in ("superado", "no superado", "no empieza")):
            break
        ahora = time.monotonic()
        if (ronda, estado) != progreso:
            if ronda >= 0:
                fin = ahora + (90 if estado in ("superado", "no superado") else seg + (90 if estado == "no empieza" else 0))
            progreso = ronda, estado
        if not j.vivo():
            corte = "el juego se cerro"
            break
        if ahora >= fin:
            corte = "plazo agotado sin avanzar la serie"
            break
        time.sleep(0.5)
    for fila in filas:
        fila["veredicto"] = "PASS" if fila["estado"] == "superado" else "FAIL"
        j.info(f"iw_serie {region.upper()} {fila['clave']}: {fila['veredicto']} ({fila['estado']})")
    (j.run / "iw_serie.json").write_text(json.dumps({"region": region, "veredictos": filas,
                                                     "error": error, "corte": corte}, indent=2) + "\n", encoding="utf-8")
    ok = sum(f["veredicto"] == "PASS" for f in filas)
    j.info(f"iw_serie {region.upper()}: {ok}/{len(claves)} superados")
    if error or corte or ok != len(claves):
        raise Fallo(f"iw_serie {region.upper()}: {ok}/{len(claves)} superados; {error or corte or 'ver iw_serie.json'}")


def _iw_minijuego(j, par):
    # Familia de disparo (0x7D3/0x7D7/0x7D8/0x7DE): sus propios logs y capturas.
    if str(par.get("clave", "")).lower() in ("0x7d3", "0x7d7", "0x7d8", "0x7de"):
        _iw_disparo(j, par)
        return
    # frente P4 (ronda 3): minijuego del mapa de IW (src/iw_minijuegos.cpp, DBZ3_TEST_IWMINI=<clave>[,auto]) lanzado
    # desde el menu principal en modo libre (un luchador, camara detras, aros/monedas de IW y TIME). auto=1 (de serie):
    # el jugador salta solo de aro en aro hasta la meta. auto=0: se mueve con la palanca (W/A/S/D) y se ve la marcha.
    j.log(r"iwmini: prueba: empieza", 90)
    j.log(r"iwmini: salida puesta", 60)
    dormir(2)
    j.captura("a_salida")
    if par.get("radar") == "1":                       # SOL1: radar solo mientras se mantiene triangulo (P/Y)
        j.log(r"iwmini: entrada acabada", 60)
        dormir(3)
        j.captura("b_radar_suelto")
        j.tecla("P 3000", 1500)
        j.captura("c_radar_pulsado")
        dormir(2)
        j.captura("d_radar_suelto")
        return
    if par.get("npc") == "1":                         # Bubbles (0x7D1) o Piccolo (0x7DD): se mueven solos
        if par.get("clave") == "0x7D1":               # Bubbles sale delante (con --env DBZ3_IWMINI_NPC_QUIETO=1
            j.tecla("W 900", 950)                     # no huye): acercarse y verle correr en el sitio
            j.tecla("D 250", 300)                     # un paso al lado: que Goku no lo tape
            j.captura("b_bubbles1")
            dormir(0.25)
            j.captura("b_bubbles2")
        j.captura("b_npc")
        if par.get("auto", "1") == "1":
            j.log(r"iwmini: (Bubbles atrapado|Piccolo te alcanza|META|TIEMPO)", 120)
            dormir(1)
            j.captura("c_fin")
            # SOL1: comprobar tambien la salida del minijuego (antes PASS cortaba durante CLEAR).
            j.log(r"iwmini: prueba: resultado", 60)
            dormir(3)
            j.captura("e_menu")
            if par.get("completa") == "1":
                dormir(8)
                j.captura("f_resultado_completo")
        else:
            j.tecla("W 3000", 3500)
            j.captura("c_npc")
            j.tecla("Right 1300", 1500)               # la cruceta (flecha): en el minijuego anda, no lanza tecnicas
            j.captura("d_mirar")
            if par.get("clave") == "0x7DD":           # Piccolo acaba alcanzando al jugador quieto (PS2: ~42 s)
                j.log(r"iwmini: Piccolo te alcanza", 150)   # fase 1 (7/11): original 9/9 en 5-49 s; espejo hasta 73 s
                j.captura("e_fin")
        return
    if par.get("cutin") == "1":                       # 31/10 avisos de progreso (DBZ3_TEST_CUTIN=B: reloj a 60,5 s, ultimo minuto)
        j.log(r"iwmini: aviso [A-E] del indice", 90)
        dormir(0.5)
        j.captura("b_aviso_entra")
        dormir(1.2)
        j.captura("c_aviso_completo")
        return
    if par.get("quieto") == "1":                      # para sondas: el jugador quieto 22 s
        dormir(11)
        j.captura("b_quieto1")
        dormir(11)
        j.captura("b_quieto2")
        return
    if par.get("salto") == "1":                       # cruz (A del mando = Semicolon): salto de IW, 24 fotos
        if not any((j.dest / "mods").glob("Campo IW *")):   # el salto solo corre sobre el suelo de un campo de IW (d->campo)
            raise Fallo("el salto necesita un mod 'Campo IW <n>' en la carpeta mods de la copia: sin el no hay 'codigo 829'")
        j.log(r"entrada acabada: mando al jugador", 30)
        dormir(2.5)                               # el cartel del objetivo (140 cuadros) para el mando
        (j.dest / "dbz3_shot.req").write_text("24 3", encoding="ascii")
        dormir(0.6)
        j.tecla("Semicolon", 200)
        dormir(2.5)
        j.log(r"codigo 829", 5)
        return
    if par.get("scatto") == "1":                      # circulo (B del mando = Quote): scatto de IW hasta agotarse
        for i in range(4):                            # 47 de energia cada uno: el 3.o agota y el 4.o no sale
            if i == 0 and par.get("rafaga"):          # 24 fotos (1 de cada 2 cuadros) del arranque: el polvo
                j.log(r"entrada acabada: mando al jugador", 30)
                dormir(2.5)                       # el cartel del objetivo
                (j.dest / "dbz3_shot.req").write_text("72 1", encoding="ascii")
                dormir(0.45)
            j.tecla("Quote", 600)
            j.captura(f"b_scatto{i + 1}")
            dormir(1.4)
        j.log(r"iwmini: scatto: sin energia", 5)
        j.captura("c_agotado")
        return
    if par.get("meta") == "1":                        # la meta (nave de Raditz, modelo de IW) abierta desde el principio
        j.tecla("W 4000", 4500)
        j.captura("b_nave")
        j.tecla("W 3000", 3500)
        j.captura("c_nave_cerca")
        return
    if par.get("lejos") == "1":                       # hasta donde se puede correr en el escenario de B3
        j.tecla("W 14000", 14500)
        j.captura("b_lejos")
        return
    if par.get("auto", "1") != "1":
        j.log(r"iwmini: entrada acabada", 60)          # antes de la intro el mando no mueve al jugador
        dormir(0.5)
        j.tecla("W 3000", 1500)   # W = palanca (las flechas son la cruceta)
        j.captura("b_corriendo")                       # con la palanca aun pulsada: la pose de correr
        dormir(2)
        j.captura("b_adelante")
        j.tecla("D 1500", 2000)
        j.captura("c_derecha")
        if par.get("rafaga"):   # 24 fotos (1 de cada 6 cuadros) corriendo, en dbz3_shot_NNN.bmp
            (j.dest / "dbz3_shot.req").write_text("24 6", encoding="ascii")
            dormir(0.6)
        j.tecla("W 2500", 3000)
        j.captura("d_adelante2")
        j.log(r"iwmini: jugador", 10)
        return
    # los aros (y marcas del Radar) que da el #ITM en esa dificultad: "curso (dificultad d): A n B .. C .. D m"
    m = re.search(r"iwmini: curso \(dificultad \d+\): A (\d+) B \d+ C \d+ D (\d+)", j.texto_log())
    # SOL1: D solo cuenta como aro en el Radar (grupo 3). En Namek son 16 recargas (grupo 4),
    # no aros: esperar A+D provocaba FAIL aun cuando la partida ya habia llegado a META.
    n = (int(m.group(2)) if str(par.get("clave", "")).lower() == "0x7df" else int(m.group(1))) if m else 8
    j.log(rf"iwmini: aro {min(3, n)} cogido", 40)
    dormir(0.3)
    j.captura("b_aros")
    j.log(rf"iwmini: aro {n} cogido", 40)
    dormir(0.3)
    j.captura("c_aros")
    j.log(r"iwmini: (META|TIEMPO):", 60)
    if par.get("rafaga"):   # --par rafaga=1: 24 fotos (1 de cada 10 cuadros) desde la meta, en dbz3_shot_NNN.bmp
        (j.dest / "dbz3_shot.req").write_text("24 10", encoding="ascii")
        dormir(4.5)
    dormir(1)
    j.captura("d_meta")
    j.log(r"iwmini: final de IW", 30)   # con --env DBZ3_IWMINI_FINAL=1: la animacion final (pantalla azul R16)
    dormir(1.5)
    j.captura("d_final")
    j.log(r"iwmini: prueba: resultado", 60)
    dormir(3)
    j.captura("e_menu")

    if par.get("completa") == "1":                      # SOL1: no comparar el inicio del conteo con una tabla ya terminada
        dormir(8)
        j.captura("f_resultado_completo")


def _r6_ranking(j, par):
    # frente R6 (ronda 4): HUB > Ranking (entrada 6): pagina del perfil y la siguiente (RB), y el Kumite (entrada 5)
    # con su selector de retos. Solo mira: no empieza nada.
    dormir(2.5)
    j.tecla("W", 1200)
    j.tecla("Space", 3500)                              # HUB (cursor en Tag Team)
    for _ in range(6):                                  # tagteam .. ranking
        j.tecla("S", 450)
    j.tecla("Space", 2500)
    j.captura("a_ranking")
    j.tecla("D", 1200)                                  # derecha (= RB): pagina siguiente
    j.captura("b_ranking_2")
    j.tecla("Backspace", 2500)
    j.tecla("W", 450)                                   # ranking -> kumite
    j.tecla("Space", 2500)
    j.captura("c_kumite")
    j.tecla("Backspace", 2000)


def _r6_torre(j, par):
    # frente R6 (ronda 4): HUB > Torre > primer reto: combate (marcador del piso bajo el reloj del juego), ring out
    # (DBZ3_TEST_RINGOUT) y la pantalla entre combates del HUB. No pulsa nada despues: el reto queda a medias.
    dormir(2.5)
    j.tecla("W", 1200)
    j.tecla("Space", 3500)                              # HUB
    for _ in range(3):                                  # tagteam .. torre
        j.tecla("S", 450)
    j.tecla("Space", 2500)                              # selector de retos (Torre arriba)
    j.captura("a_selector_torre")
    j.tecla_hasta_log("Space", r"hub: combate nativo", 4, 4)
    dormir(14)
    j.captura("b_combate")
    j.log(r"rival fuera del ring", 90)
    j.log(r"hub: fin del combate nativo", 40)
    dormir(5)
    j.captura("c_entre")


def _m100(j, par):
    # Mision 100 (rpg.cpp): DBZ3_TEST_MODO empieza la mision n con el luchador id; ring out (DBZ3_TEST_RINGOUT), su
    # pantalla final con el rango y, con A, vuelta a sus paginas.
    j.log(r"prueba: mision 100 n \d+ con id \d+: empieza", 120)
    j.log(r"hub: combate nativo", 60)
    dormir(14)
    j.captura("a_combate")
    j.log(r"rpg: fin de", 150)
    dormir(4)
    j.captura("b_fin")
    j.tecla("Space", 2500)
    j.captura("c_paginas")
    j.tecla("D", 800)                                   # otro luchador
    j.tecla("S", 800)
    j.captura("d_paginas2")


def _r6_hud(j, par):
    # frente R6 (ronda 4): HUD de los modos en combate contra varios rivales (Modo Heroe, Saibaman 2/2: el contador
    # nativo de rivales a la derecha del reloj) y la pantalla entre combates de rpg.cpp. Mismo camino que r5_heroe.
    dormir(2.5)
    j.tecla("W", 1200)
    j.tecla("Space", 3500)                              # HUB
    for _ in range(5):                                  # tagteam .. kumite
        j.tecla("S", 450)
    j.tecla("Space", 2500)                              # selector de retos
    for _ in range(3):                                  # kumite .. modo heroe
        j.tecla("S", 700)
    j.tecla("Space", 2500)                              # pantalla de creacion
    for _ in range(4):                                  # .. Empezar
        j.tecla("S", 500)
    j.tecla_hasta_log("Space", r"hub: combate nativo", 4, 4)
    dormir(7)
    j.captura("a0_presentacion")                        # sin HUD del juego: tampoco el del modo
    dormir(13)                                      # pasa la presentacion: HUD del juego a la vista
    j.captura("a_hud")
    dormir(3)
    j.captura("b_hud")
    j.log(r"combate \d ganado|rpg: fin de", 60)        # (una partida a medias sigue por el 2 o el 3: fin)
    dormir(6)
    j.captura("c_entre")
    if par.get("estilo") == "1":                      # RB (tecla 3): otro estilo para el combate siguiente y A
        j.tecla("3", 1500)
        j.log(r"heroe: estilo \d+ para el combate", 10)
        j.captura("d_estilo")
        j.tecla_hasta_log("Space", r"hub: combate nativo", 4, 6)
        dormir(20)
        j.captura("e_combate2")
        j.log(r"heroe: estilo \d+ \(", 30)


def _torneo(j, par):
    # DS193 (issue #55): Torneo Mundial NATIVO, nivel Novato, de principio a fin. Entra desde el menu principal,
    # elige el personaje que trae la rueda, gana los tres combates con DBZ3_TEST_RINGOUT (tagteam.cpp: aviso
    # mgr+35569 a los 5 s de pelea; sub_820FD678 lo cobra como motivo 4 en cualquier modo) y comprueba que el juego
    # VUELVE AL MENU PRINCIPAL (pantalla 5) sin cerrarse. Es el caso del reporte: "tras ganar el torneo novato el
    # juego se congela y deja de contar FPS".
    # No se pulsa a ciegas dentro del combate: se avanza con Space y se esperan las marcas del log:
    #   "VS del torneo" (roster_ext, pantalla VS), "tag: prueba: rival fuera del ring" y "tag: combate acabado".
    dormir(3)
    j.tecla("S", 1200)
    j.tecla("S", 1200)                                  # menu principal: Torneo (2 filas)
    j.tecla("Space", 3500)                              # menu del Torneo (nivel y participantes)
    j.captura("a_torneo")
    j.tecla("Space", 3000)                              # Novato (primera opcion; el cursor arranca ahi)
    j.captura("b_nivel")
    # Rueda de personajes y VS: se avanza hasta que el log diga que la pantalla VS del Torneo ya se dibujo.
    fin = time.time() + 90
    while time.time() < fin and j.vivo() and not re.search(r"VS del torneo", j.texto_log()):
        j.tecla("Space", 2200)
    if not re.search(r"VS del torneo", j.texto_log()):
        raise Fallo("no se llego a la pantalla VS del Torneo (pantalla %s)" % j.pantalla())
    j.captura("c_vs")
    # Combates: Space adelanta VS/resultados; el ring out de la prueba cierra cada pelea a los 5 s.
    combates = 0
    fin = time.time() + 300
    while time.time() < fin and j.vivo() and combates < 3:
        j.tecla("Space", 1500)
        n = len(re.findall(r"tag: combate acabado", j.texto_log()))
        if n > combates:
            combates = n
            j.info("combate %d acabado (pantalla %s)" % (combates, j.pantalla()))
            dormir(3)
            j.captura("d_combate%d" % combates)
        dormir(0.5)
    if not j.vivo():
        raise Fallo("el juego se cerro en el Torneo (combates acabados: %d)" % combates)
    if combates < 3:
        raise Fallo("el Torneo no llego a los 3 combates ganados (acabados: %d; pantalla %s)" % (combates, j.pantalla()))
    # Lo que reporta el issue: tras el ultimo combate tiene que volver al menu principal, no quedarse clavado.
    # A partir de aqui NO se pulsa a ciegas: cada Space va seguido de una espera; si la pantalla ya es la 5 se para
    # (una tecla al entrar en el menu podia abrir otra fila y dar el test por fallido sin motivo).
    for _ in range(15):
        try:
            j.esperar_pantalla([5], 6)
            break
        except Fallo:
            if not j.vivo():
                raise
            j.tecla("Space", 1500)
            dormir(1)
    else:
        raise Fallo("no volvio al menu principal tras ganar el Torneo (pantalla %s)" % j.pantalla())
    j.captura("e_menu")
    j.info("vuelta al menu principal tras ganar el Torneo (3 combates)")


def _r6_pantallas(j, par):
    # frente R6 (ronda 4): pantallas de los modos que no salen en las otras pruebas. que=entre|derrota|fin: modos.cpp
    # las pinta en el menu principal con un reto de ejemplo (DBZ3_TEST_R6_PANTALLA, sin tocar nada); que=sim|torneo:
    # HUB > Supervivencia/Kumite > Simulacion/Torneo de 4 (su primera pantalla); que=abyss: HUB > Torre > Abyss, gana
    # el primer piso (ring out) y captura las cartas.
    que = par.get("que", "entre")
    dormir(3)
    if que in ("entre", "derrota", "fin"):
        j.captura(f"a_{que}")
        return
    entrada = {"sim": 4, "torneo": 5, "abyss": 3}[que]
    j.tecla("W", 1200)
    j.tecla("Space", 3500)                              # HUB
    for _ in range(entrada):
        j.tecla("S", 450)
    j.tecla("Space", 2500)                              # selector de retos
    j.tecla("S", 600)
    j.tecla("S", 600)                                   # tercera fila: Simulacion / Torneo de 4 / Abyss
    j.captura("a_selector")
    j.tecla("Space", 3000)
    j.captura(f"b_{que}")
    if que == "abyss":
        j.tecla_hasta_log("Space", r"hub: combate nativo", 4, 4)
        j.log(r"rival fuera del ring", 90)
        j.log(r"hub: fin del combate nativo", 40)
        dormir(6)
        j.captura("c_cartas")


def _r8_limite(j, par):
    # frente R8: hasta donde llega un luchador en un escenario. Combate del HUB (--par escenario=5 Llanuras, 17 = alta);
    # el jugador 1 anda con la palanca (--par tecla=Left) mientras se leen las posiciones de los dos (X+64/+68/+72,
    # X = mgr+2096+8240*lado) y el aviso de fuera del ring (mgr+35569, lo escribe sub_8211F650). Escribe limite.txt.
    # --par clave=0x7D2: en el modo libre del minijuego de IW (P4; su campo si esta instalado), tecla W por defecto.
    import struct as _st
    j.log(r"iwmini: salida puesta" if par.get("clave") else r"tag: empieza un combate", 90)
    dormir(1)

    def f(a):
        b = leer(j.h, GBASE + a, 4)
        return _st.unpack(">f", b)[0] if b and len(b) == 4 else float("nan")
    lineas, maxr, aviso = [], [0.0, 0.0], None
    tecla, seg = par.get("tecla", "W" if par.get("clave") else "Left"), float(par.get("seg", "20"))
    fin = time.time() + seg
    siguiente = 0.0
    while time.time() < fin and j.vivo():
        if time.time() >= siguiente:                  # mantener la palanca (tramos de 3 s)
            j.tecla(f"{tecla} 3000", 0)
            siguiente = time.time() + 2.9
        b = leer(j.h, GBASE + 0x823D6CF4, 4)
        mgr = _st.unpack(">I", b)[0] if b else 0
        if not mgr:
            dormir(0.05)
            continue
        if not lineas:                                # camara: ojo +0x190, objetivo +0x1A0, fov +0x1C4 y vecinos
            lineas.append("camara mgr+0x180..0x1E0: " + " ".join("%.2f" % f(mgr + o) for o in range(0x180, 0x1E0, 4)))
            nb = leer(j.h, GBASE + 0x8238941C, 12) or bytes(12)   # niebla puesta (clima.cpp): activa, ?, color
            lineas.append("niebla: activa %08X color %08X, %.0f..%.0f" % (
                _st.unpack_from(">I", nb, 0)[0], _st.unpack_from(">I", nb, 8)[0], f(0x823106B4), f(0x823106B8)))
        pos = [tuple(f(mgr + 2096 + 8240 * l + o) for o in (64, 68, 72)) for l in (0, 1)]
        flag = (leer(j.h, GBASE + mgr + 35569, 1) or b"\x00")[0]
        for l in (0, 1):
            maxr[l] = max(maxr[l], (pos[l][0] ** 2 + pos[l][2] ** 2) ** 0.5)
        lineas.append("%.2f %s flag=%d" % (time.time() - j.t0, " ".join("(%.1f,%.1f,%.1f)" % p for p in pos), flag))
        if flag and aviso is None:
            aviso = lineas[-1]
            j.captura("b_fuera")
        dormir(0.05)
    j.captura("a_lejos")
    res = "radio maximo: jugador %.1f, rival %.1f; aviso de fuera del ring: %s" % (maxr[0], maxr[1], aviso)
    (j.run / "limite.txt").write_text("\n".join([res] + lineas), encoding="utf-8")
    j.info(res)


def _r14_botones(j, par):
    # frente R14: minijuego de botones de IW (src/iw_mini_botones.cpp: 0x7D4 Gohan/Piccolo, 0x7DB Camara del Tiempo,
    # 0x7DC gravedad). auto=1 (de serie): pulsa solo el boton correcto de cada icono al llegar al objetivo.
    j.log(r"iwmini: prueba: empieza", 90)
    j.log(r"r14: en juego", 90)
    j.captura("a_ready")
    if par.get("teclas") == "1":                      # sonda: cada boton del mando (teclado de pruebas) por turno
        for k in ("L", "P", "Semicolon", "Quote", "1", "3", "Q", "E", "W", "D", "S", "A", "Shift+Up", "Shift+Right"):
            j.tecla(k + " 150", 500)
        return
    dormir(4)
    j.captura("b_iconos")
    dormir(6)
    j.captura("c_iconos")
    j.log(r"r14: fin: ", int(par.get("seg", "240")))   # 0x7DA (10 rondas) tarda ~4 min: --par seg=420
    dormir(1.5)
    j.captura("d_fin")
    # El final traducido puede tardar mas de 30 s tras el ultimo icono.
    # resultado=true/false exige el desenlace, no solo que exista uno.
    esperado = par.get("resultado", "")
    if esperado not in ("", "true", "false"):
        raise ValueError("resultado debe ser true o false")
    sufijo = " " + esperado if esperado else ""
    traducido = "la ronda es la del original arrancado desde el ELF" in j.texto_log()
    if traducido:
        # La tabla original necesita confirmacion para entregar el resultado.
        j.tecla_hasta_log("Space 1500", r"iwmini: modulo .*resultado listo", intentos=120, seg=2)
    j.log(r"r14: resultado .* superado" + sufijo, 120)
    j.log(r"iwmini: prueba: resultado superado" + sufijo, 120)
    if traducido:
        j.esperar_pantalla([5], 30)
    j.captura("e_resultado")


def _r12_vuelo(j, par):
    # frente R12: minijuegos de vuelo de IW (src/iw_mini_vuelo.cpp: 0x7D6 Vegeta, 0x7E0 carrera con Goten). auto=1 (de
    # serie): piloto que gira hacia el punto de control mas cercano (y luego la meta) con R1 si el medidor lo permite.
    j.log(r"iwmini: prueba: empieza", 90)
    j.log(r"terminado; empieza el vuelo", 90)
    dormir(1.5)
    j.captura("a_salida")
    if par.get("auto", "1") != "1":                   # a mano: palanca arriba y a la derecha (W / D)
        j.tecla("W 4000", 4200)
        j.captura("b_adelante")
        j.tecla("D 1200", 1400)
        j.captura("c_derecha")
        j.tecla("W 3000", 3200)
        j.captura("d_adelante2")
        for k in ("L", "P", "Semicolon", "Quote"):     # botones de golpe: el luchador de B3 no debe atacar
            j.tecla(k + " 150", 300)
        j.captura("e_botones")
        j.log(r"r12: \(", 10)
        return
    dormir(5)
    j.captura("b_vuelo")
    j.log(r"r12: punto de control", 60)
    dormir(0.3)
    j.captura("c_control")
    j.log(r"r12: fin \(", 240)
    dormir(1.0)
    j.captura("d_fin")
    j.log(r"r12: resultado ", 60)
    j.log(r"iwmini: prueba: resultado superado", 30)


ESCENARIOS = {
    "_r12_vuelo": ("R12: minijuego de vuelo de IW (--par clave=0x7D6 Vegeta | 0x7E0 Goten; auto=0 sin piloto; "
                   "dificultad=N 0..5)",
                   lambda p: {"DBZ3_TEST_IWMINI": p.get("clave", "0x7D6") + (",auto" if p.get("auto", "1") == "1"
                                                                               else ""),
                              # DS173: el vuelo toma la dificultad de iwmini::Empezar(clave,-1), que lee g_dificultad
                              # (src/iw_minijuegos.cpp:4052, bloque g_test); sin esta variable usa el defecto 2.
                              "DBZ3_TEST_IWMINI_DIFICULTAD": p.get("dificultad", ""),
                              "DBZ3_PS2_GAMES": (r"E:/DBZ3HD_trabajo/_bancos_archivados/ps2_eu_iw_20261021"
                                                 if p.get("ps2") == "eu" else r"D:\DBZ3HD\ps2_games")}, _r12_vuelo,
                   _prep_iw_minijuego),   # 7/11: --par region=eu (xex EU), como _r14_botones e iw_minijuego
    "_r14_botones": ("R14: minijuego de botones de IW (--par clave=0x7DC; auto=0 sin piloto)",
                     lambda p: {"DBZ3_TEST_IWMINI": p.get("clave", "0x7DC") + (",auto" if p.get("auto", "1") == "1"
                                                                                 else "") +
                                                    (",fallos" if p.get("fallos") == "1" else ""),
                                "DBZ3_TEST_QTE_LOG": "1",
                                **({"DBZ3_IW_QTE_PAL": "1"} if p.get("pal") == "1" else {}),
                                # eIW4: --par ps2=eu usa el banco EU (los NB013/NB006 de la tabla EU)
                                "DBZ3_PS2_GAMES": (r"E:/DBZ3HD_trabajo/_bancos_archivados/ps2_eu_iw_20261021"
                                                   if p.get("ps2") == "eu" else r"D:\DBZ3HD\ps2_games")}, _r14_botones,
                     _prep_iw_minijuego),   # dia1O: --par region=eu (xex EU), como iw_minijuego
    "r8_limite": ("R8: radio hasta el que llega un luchador y fuera del ring (--par escenario=5, tecla=Left, seg=20)",
                  lambda p: ({"DBZ3_TEST_IWMINI": p["clave"], "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"} if p.get("clave")
                             else {"DBZ3_TEST_BATTLE": "0,7," + p.get("escenario", "5")}), _r8_limite),
    "r6_pantallas": ("Pantallas de los modos (que=entre|derrota|fin|sim|torneo|abyss) para revisar a ojo",
                     lambda p: dict({"DBZ3_TEST_RINGOUT": "1"},
                                    **({"DBZ3_TEST_R6_PANTALLA": p.get("que", "entre")}
                                       if p.get("que", "entre") in ("entre", "derrota", "fin") else {})),
                     _r6_pantallas),
    "torneo": ("DS193 (issue #55): Torneo Mundial NATIVO nivel Novato: entra, gana los 3 combates "
               "(DBZ3_TEST_RINGOUT) y espera la vuelta al menu principal (pantalla 5)",
               lambda p: {"DBZ3_TEST_RINGOUT": "1"}, _torneo),
    "tactics_entrada": ("Dragon Tactics T6: abre y cierra la arena n veces (--par n=20) con una captura 0,5",
                        lambda p: dict({"DBZ3_TEST_TACTICS_ENTRADA": p.get("n", "20")}, **_tactics_sin_b2(p)), _tactics_entrada),
    "tactics_hub": ("Dragon Tactics T6: HUB > Dragon Tactics (BETA) > arena > B vuelve al HUB (--par abajo=N filas)",
                    lambda p: dict(_tactics_sin_b2(p), **({"DBZ3_TEST_TACTICS_CLIP": p["clip"]} if p.get("clip") else {}), **({"DBZ3_TEST_TACTICS_LADO": p["lado"]} if p.get("lado") else {})), _tactics_hub),
    "tactics_espiar": ("Dragon Tactics H10: el cursor sobre un jugador de la lista enseña su tablero (--par fila=N; captura 0,5)",
                       lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_SIN_FOCO="1"), _tactics_espiar),
    "tactics_menu": ("Dragon Tactics H10: menu propio del modo: no entra solo a la partida; Opciones (reloj) y Jugar con el mando (capturas 0,5)",
                     lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_MENU="1", DBZ3_TEST_TACTICS_SIN_FOCO="1"), _tactics_menu),
    "tactics_reloj": ("Dragon Tactics H10: reloj de preparacion de 10 s: empieza el combate solo (captura 0,5 de la cuenta atras)",
                      lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_RELOJ=p.get("s", "10"), DBZ3_TEST_TACTICS_SIN_FOCO="1"), _tactics_reloj),
    "tactics_sinergia": ("Dragon Tactics H10: ficha de sinergia con el mando y con el raton (capturas 0,5)",
                         lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_PUESTO="goku,vegeta,krilin,piccolo", DBZ3_TEST_TACTICS_SIN_FOCO="1"), _tactics_sinergia),
    "tactics_neutral": ("Dragon Tactics H10: ronda neutral (la 3): el rival es el equipo neutral y nadie pierde vida (capturas 0,5)",
                        lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_AUTO="3", DBZ3_TEST_TACTICS_SIN_FOCO="1"), _tactics_neutral),
    "tactics_aviso": ("Dragon Tactics H10: partida guardada vieja -> partida nueva con aviso en pantalla (--par idioma=2 / ui=pt: japones, portugues; captura 0,5)",
                      lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_MENU="1", DBZ3_TEST_TACTICS_SIN_FOCO="1"), _tactics_aviso),
    "tactics_bloqueo": ("Dragon Tactics H10: RB bloquea la tienda; la ronda 2 trae la misma tienda (capturas 0,5)",
                        lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_AUTO="2", DBZ3_TEST_TACTICS_PASIVO="1", DBZ3_TEST_TACTICS_SIN_FOCO="1"), _tactics_bloqueo),
    "tactics_efectos": ("Dragon Tactics H11: fotos seguidas del combate (destello al golpe y tecnicas con efectos del juego, --par fotos=N)",
                        lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_AUTO="1", DBZ3_TEST_TACTICS_SIN_FOCO="1"), _tactics_efectos),
    "tactics_tecnicas": ("Dragon Tactics H12: serie de fotos de rayos y ondas (unidades de prueba --par puesto=vegeta,a16 fotos=N pausa=S espera=S)",
                         lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_AUTO="1", DBZ3_TEST_TACTICS_SIN_FOCO="1", DBZ3_TEST_TACTICS_PUESTO=p.get("puesto", "vegeta,tenshinhan,a16")), _tactics_efectos),
    "tactics_partida": ("Dragon Tactics H3: partida contra el bot, 3 rondas con compras y colocacion automaticas (--par n=N)",
                        lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_AUTO=p.get("n", "3"), DBZ3_TEST_TACTICS_REFERENCIA=p.get("n", "3"), DBZ3_TEST_TACTICS_SIN_FOCO="1"), _tactics_partida),
    "tactics_mando": ("Dragon Tactics H4: una ronda jugada solo con el mando (cruceta/palanca, A, X): comprar, colocar, vender y ¡Listo!, sin piloto automatico",
                      lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_SIN_FOCO="1"), _tactics_mando),
    "tactics_hoja_tam": ("subTAC: hoja de tamanos de todos los luchadores (--par modo=1 real | 2 anterior)",
                     lambda p: {"DBZ3_TEST_TACTICS_FIGURAS": "1", "DBZ3_TEST_TACTICS_HOJA": p.get("modo", "1")}, _tactics_hoja_tam),
    "survivors_prueba": ("Dragon Budokai Survivors: prueba tecnica (horda de impostores + Goku 3D, N=100..2000 en auto); medidas, GPU y 2 capturas en E:/DBZ3HD_trabajo/tmp/survivors (--par fig3d=K: K Saibaman en 3D para comparar)",
                         lambda p: dict({"DBZ3_TEST_SURVIVORS": "auto"}, **({"DBZ3_TEST_SURVIVORS_3D": p["fig3d"]} if p.get("fig3d") else {})), _survivors_prueba),
    "survivors_partida": ("Dragon Budokai Survivors MVP: partida con piloto hasta los resultados (--par dura=S personaje=0-2 semilla=N); capturas 0,5 y registro en E:/DBZ3HD_trabajo/tmp/survivors_mvp",
                          lambda p: {"DBZ3_TEST_SURVIVORS_AUTO": "1", "DBZ3_TEST_SURVIVORS_DURA": p.get("dura", "120"),
                                     # tanda 4: --par escenario=llanura|desierto|ruinas|glaciar (salta el mapa) y dificultad=0|1
                                     **({"DBZ3_TEST_SURVIVORS_ESCENARIO": p["escenario"]} if p.get("escenario") else {}),
                                     **({"DBZ3_TEST_SURVIVORS_DIFICULTAD": p["dificultad"]} if p.get("dificultad") else {}),
                                     "DBZ3_TEST_SURVIVORS_PERSONAJE": p.get("personaje", "0"), "DBZ3_TEST_SURVIVORS_SEMILLA": p.get("semilla", "2024")}, _survivors_partida),
    "survivors_mando": ("Dragon Budokai Survivors MVP sin piloto: elegir con el mando y mover al jugador 3 s a la derecha (la x avanza y hay dano de tecnicas)",
                        lambda p: {"DBZ3_TEST_SURVIVORS_MANDO": "1", "DBZ3_TEST_SURVIVORS_SEMILLA": p.get("semilla", "2024")}, _survivors_mando),
    "survivors_zoom": ("Dragon Budokai Survivors: zoom con Re Pag / Av Pag en una partida con piloto; capturas a 1,5, 1,0 y 2,2 en E:/DBZ3HD_trabajo/tmp/survivors_mvp",
                       lambda p: {"DBZ3_TEST_SURVIVORS_AUTO": "1", "DBZ3_TEST_SURVIVORS_DURA": p.get("dura", "120"), "DBZ3_TEST_SURVIVORS_SEMILLA": p.get("semilla", "2024")}, _survivors_zoom),
    "survivors_hub": ("Dragon Budokai Survivors por el HUB (ajuste dbz3_survivors): fila > luchador > 5 s > pausa (captura) > continuar > pausa > Salir al HUB; PASS si el HUB vuelve (--par abajo=N, teclado=1, sonido=1)",
                      lambda p: dict({"DBZ3_TEST_CFG": "dbz3_survivors=true" + (";dbz3_survivors_sonido_combate=true" if p.get("sonido") == "1" else ""),
                                      "DBZ3_TEST_SURVIVORS_SEMILLA": p.get("semilla", "2024")},
                                     **({} if p.get("sonido") == "1" else {"DBZ3_TEST_SURVIVORS_SIN_SONIDO": "1"})), _survivors_hub),
    "survivors_derrota": ("Dragon Budokai Survivors sin piloto y quieto (--par dura=60): derrota, capturas de la pose y de los resultados, A = otra partida",
                          lambda p: {"DBZ3_TEST_SURVIVORS_MANDO": "1", "DBZ3_TEST_SURVIVORS_DURA": p.get("dura", "240"), "DBZ3_TEST_SURVIVORS_SEMILLA": p.get("semilla", "2024")},
                          _survivors_derrota),
    "survivors_tienda": ("Dragon Budokai Survivors tanda 4: tienda con el mando (Y abre, compra vida y velocidad, captura) y partida que las aplica; progreso de PRUEBA en E:/DBZ3HD_trabajo/tmp/survivors_mvp (--par zeni=N escenario=llanura)",
                         _survivors_tienda_env, _survivors_tienda),
    "tactics_formas": ("Dragon Tactics H9: una unidad de 1 estrella pasa a N (--par est=4 unidad=goku): cambia el modelo a su transformacion nativa; capturas antes/despues 0,5",
                       lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_SIN_FOCO="1", DBZ3_TEST_TACTICS_ESTRELLAS=p.get("est", "4"),
                                      DBZ3_TEST_TACTICS_ESTRELLAS_UNIDAD=p.get("unidad", "goku")), _tactics_formas),
    "tactics_capsulas": ("Dragon Tactics H5: comprar una capsula, una carta, coger la capsula y equiparla solo con el mando",
                         lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_SIN_FOCO="1"), _tactics_capsulas),
    "tactics_tutorial": ("Dragon Tactics H5: tutorial de 4 pantallas al empezar, cierre con A y reapertura con el boton Tutorial (capturas 0,5)",
                         lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_TUTORIAL="1", DBZ3_TEST_TACTICS_SIN_FOCO="1"), _tactics_tutorial),
    "tactics_ui14": ("Dragon Tactics H14: fotos de la tienda (sinergias, sube de estrellas) en 16:9/4:3/21:9 y letrero de derrota (--par puesto=ids)",
                     lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_RELOJ="45", DBZ3_TEST_TACTICS_PUESTO=p.get("puesto", "trunkskid,trunkskid,yamcha"), DBZ3_TEST_TACTICS_SIN_FOCO="1"), _tactics_ui14),
    "tactics_arrastre": ("Dragon Tactics subTAC: vista previa de sinergias y arrastre con el boton mantenido (banquillo -> tablero, tablero -> tienda)",
                         lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_SIN_FOCO="1"), _tactics_arrastre),
    "tactics_compra": ("Dragon Tactics subTAC: el sonido de compra/venta suena (pico del volcado de audio tras comprar frente al reposo; --par control=1 con sonido apagado)",
                       lambda p: dict(_tactics_sin_b2(p), **_tactics_cfg_dump(), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_SIN_FOCO="1", **({"DBZ3_TEST_TACTICS_SIN_SONIDO": "1"} if p.get("control") == "1" else {}), DBZ3_TEST_TACTICS_SE_REPITE=p.get("se", "0,3")), _tactics_compra),
    "tactics_espera": ("Dragon Tactics H14: hoja de espera de hasta 18 unidades de pie en la preparacion (--par puesto=ids)",
                       lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_PUESTO=p.get("puesto", "goku"), DBZ3_TEST_TACTICS_SIN_FOCO="1"), _tactics_espera),
    "tactics_formatos": ("Dragon Tactics H5: la interfaz en 16:9, 4:3 y 21:9 sin estirar (ventana redimensionada, capturas 0,5)",
                         lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_SIN_FOCO="1"), _tactics_formatos),
    "tactics_sonido": ("Dragon Tactics H5: ronda 6v6 (12 unidades) con sonidos del juego a x1/x2/x4 (--par vel=N sin=1): ritmo del dibujo y sonidos mezclados",
                       _tactics_sonido_env, _tactics_sonido),
    "tactics_hoja": ("Dragon Tactics H13: ronda 6v6 con las unidades de --par ids=... (12) y el ki lleno: fotos de sus tecnicas (capturas 0,5)",
                         lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA=p.get("semilla", "2024"), DBZ3_TEST_TACTICS_LADO="6", DBZ3_TEST_TACTICS_VEL="1", DBZ3_TEST_TACTICS_SIN_FOCO="1",
                                        DBZ3_TEST_TACTICS_SIN_SONIDO="1", DBZ3_TEST_TACTICS_KI="1", DBZ3_TEST_TACTICS_DISTINTOS=p.get("ids", "1")), _tactics_hoja),
    "tactics_raton": ("Dragon Tactics H4: una ronda jugada solo con el raton real (clic izquierdo y derecho): comprar, colocar, vender y ¡Listo!",
                      lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_SIN_FOCO="1"), _tactics_raton),
    "tactics_clasificacion": ("Dragon Tactics H4: el humano pasivo cae, el torneo sigue solo y sale la clasificacion final (capturas 0,5)",
                              lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_AUTO="99", DBZ3_TEST_TACTICS_PASIVO="1", DBZ3_TEST_TACTICS_SIN_FOCO="1"), _tactics_clasificacion),
    "tactics_guardado": ("Dragon Tactics H4: guardar antes del combate, salir al HUB, volver a entrar y Continuar: misma partida (huella)",
                         lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_MENU="1", DBZ3_TEST_TACTICS_SIN_FOCO="1"), _tactics_guardado),
    "tactics_carrusel": ("TACTICS-03: carrusel (ajuste encendido solo aqui): el piloto juega n rondas (5), en la siguiente guarda en el carrusel, sale, Continuar (misma huella) y elige con el mando",
                         lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_MENU="1", DBZ3_TEST_TACTICS_AUTO=p.get("n", "5"),
                                        DBZ3_TEST_TACTICS_CARRUSEL_MANO="1", DBZ3_TEST_TACTICS_SIN_FOCO="1", DBZ3_TEST_CFG="dbz3_tactics_carrusel=true"), _tactics_carrusel),
    "tactics_variedad": ("TACTICS-05: variedad (ajuste encendido solo aqui): partida nueva con variedad, el humano pasivo cae y el torneo acaba con su clasificacion",
                         lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_AUTO="99", DBZ3_TEST_TACTICS_PASIVO="1", DBZ3_TEST_TACTICS_SIN_FOCO="1",
                                        DBZ3_TEST_CFG="dbz3_tactics_variedad=true"), _tactics_variedad),
    "tactics_historial": ("TACTICS-08: historial por rival (ajuste encendido solo aqui): guardar antes del combate, salir, Continuar (misma huella) y fichero con historial",
                          lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_MENU="1", DBZ3_TEST_TACTICS_SIN_FOCO="1",
                                         DBZ3_TEST_CFG="dbz3_tactics_historial=true"), _tactics_historial),
    "tactics_ronda": ("Dragon Tactics T11: ronda 3v3 a x1 y a x4 con la misma huella que el test de simulacion",
                      lambda p: dict(_tactics_sin_b2(p), DBZ3_TEST_TACTICS_SEMILLA="2024", DBZ3_TEST_TACTICS_VEL="1,4", DBZ3_TEST_TACTICS_SIN_FOCO="1"), _tactics_ronda),
    "hub_filas": ("HUB pagina 2: fila Pasarela (avance de las campanas) y fila Mision 100 abierta desde el HUB",
                  lambda p: {}, _hub_filas),
    "arte_menus": ("Arte del autor: selector del Kumite y menu de la Pasarela", lambda p: {}, _arte_menus),
    "m100": ("Mision 100 (rpg.cpp): mision n con el luchador id (--par n=5 id=0), ring out, rango y sus paginas",
             lambda p: {"DBZ3_TEST_MODO": "mision100,%s,%s" % (p.get("id", "0"), p.get("n", "1")),
                        "DBZ3_TEST_RINGOUT": "1"}, _m100),
    "r6_hud": ("HUD de los modos con el contador nativo de rivales (Modo Heroe vs Saibaman) y entre combates",
               lambda p: {"DBZ3_TEST_RINGOUT": "1"}, _r6_hud),
    "r6_torre": ("HUB > Torre: combate con el marcador del HUB y pantalla entre combates (ring out)",
                 lambda p: {"DBZ3_TEST_RINGOUT": "1"}, _r6_torre),
    "r6_ranking": ("HUB > Ranking (perfil y pagina 2) y selector del Kumite (solo mirar)", lambda p: {}, _r6_ranking),
    "iw_serie": ("VEL-07: minijuegos de IW en un solo arranque (--par region=eu|us; claves y seg opcionales)",
                 _env_iw_serie, _iw_serie, _prep_iw_serie),
    "iw_minijuego": ("Minijuego del mapa de IW (--par clave=0x7D0: Raditz; auto=0 sin piloto automatico)",
                     lambda p: {"DBZ3_TEST_IWMINI": p.get("clave", "0x7D0") + (",auto" if p.get("auto", "1") == "1"
                                                                                 else "") +
                                                     (",meta" if p.get("meta") == "1" else ""),
                                "DBZ3_TEST_IWMINI_DIFICULTAD": p.get("dificultad", ""), "DBZ3_TEST_CUTIN": "B" if p.get("cutin") == "1" else "",
                                "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _iw_minijuego, _prep_iw_minijuego),
    "iw_mapa": ("Pasarela > Misiones del Dragon de IW con el mapa de IW: mapa, ficha, combate, resultado (desde=N)",
                 lambda p: {"DBZ3_TEST_MISIONES": f"4,reset,desde={p.get('desde', '10')}", "DBZ3_TEST_RINGOUT": "1",
                            "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _iw_mapa),
    "iw_cadena": ("IW como jugador: mapa, casilla (por defecto el minijuego 0x7D0; --par ruta=S,D,... para otra), "
                  "video previo opcional, minijuego o combate, resultado y vuelta al mapa",
                  lambda p: {"DBZ3_TEST_MISIONES": f"4,reset,desde={p.get('desde', '10')}",
                             "DBZ3_TEST_RINGOUT": "1", "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _iw_cadena),
    "r1_historia": ("Pasarela > IW: escenas de la historia antes (motor de B3) y despues (mapa) de la mision 11",
                    lambda p: {"DBZ3_TEST_MISIONES": f"4,reset,desde={p.get('desde', '10')}", "DBZ3_TEST_RINGOUT": "1",
                               "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _r1_historia),
    "r1_road": ("Pasarela > IW: Fighter's Road (Y en el mapa): luchador, mapa del #DMD 1092, combate y resultado",
                lambda p: {"DBZ3_TEST_MISIONES": "4,reset,desde=10", "DBZ3_TEST_RINGOUT": "1",
                           "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _r1_road),
    "r1_traza": ("Pasarela > IW: sonda de los entrenamientos (mision 2, accion y animacion de los luchadores al registro)",
                 lambda p: {"DBZ3_TEST_MISIONES": "4,reset,desde=1", "DBZ3_R1_TRAZA": "1",
                            "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _r1_traza),
    "r1_entreno9": ("Pasarela > IW: Training No.9 (transformarse y ganar): Kaioken y K.O. por ring out",
                    lambda p: {"DBZ3_TEST_MISIONES": "4,reset,desde=8", "DBZ3_TEST_RINGOUT": "1",
                               "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _r1_entreno9),
    "r1_road_rueda": ("Pasarela > IW: Fighter's Road con la rueda del select del juego (piloto del Tag Team)",
                      lambda p: {"DBZ3_TEST_MISIONES": "4,reset,desde=10",
                                 "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _r1_road_rueda),
    "r1_traza2": ("Pasarela > IW: sonda 2 (mision 12, guardia+direccion a rafagas: esquiva y teletransporte)",
                  lambda p: {"DBZ3_TEST_MISIONES": "4,reset,desde=11", "DBZ3_R1_TRAZA": "1",
                             "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _r1_traza2),
    "r1_entreno2": ("Pasarela > IW: Training No.2 (guardia, esquiva y teletransporte): el recuento en el registro",
                    lambda p: {"DBZ3_TEST_MISIONES": "4,reset,desde=1", "DBZ3_R1_TRAZA": "1",
                               "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _r1_entreno2),
    "iw_misiones": ("Pasarela > Misiones del Dragon de IW (tabla del ELF): ficha de la mision 1 y su combate "
                    "(--par desde=2: ficha de no disponibles)",
                    lambda p: {"DBZ3_TEST_MISIONES": f"4,reset,desde={p.get('desde', '0')}",
                               "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _iw_misiones),
    "r2_nave": ("Pasarela > Nave de Babidi de B2 (ISO del jugador): menu de pruebas, prueba III, combate, Kili "
                "(--par prueba=0..3: las cuatro pruebas con su duracion real)",
                lambda p: dict({"DBZ3_TEST_MISIONES": "5,reset", "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games",
                                "DBZ3_TEST_NAVE_TIEMPO": p.get("tiempo", "60" if p.get("golpes") else "6"),
                                "DBZ3_TEST_NAVE_TODO": "1"},
                               **({"DBZ3_TEST_NAVE_PRUEBA": p["prueba"]} if "prueba" in p else {})), _r2_nave),
    "r2_fase1": ("Pasarela > Dragon World de B2: la fase I entera en automatico (presentacion, combates, sucesos, fin)",
                 lambda p: {"DBZ3_TEST_MISIONES": "1,auto,reset", "DBZ3_TEST_RINGOUT": "1",
                            "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _r2_fase1),
    "b2_saibaman": ("Dragon World de B2: combate contra el Saibaman del modo de sprites pedido (--par modo=1 = la "
                    "variante de color de la fase I); monta antes el recolor del nativo desde los datos del juego",
                    lambda p: {"DBZ3_TEST_MISIONES": "1,reset", "DBZ3_TEST_B2_SAIBAMAN": p.get("modo", "1"),
                               "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _b2_saibaman, _prep_saibaman),
    "b2_hoja": ("Tablero de B2: una captura por figura del roster (pasarela_b2.cpp DBZ3_TEST_B2_HOJA)",
                lambda p: {"DBZ3_TEST_MISIONES": "1,reset", "DBZ3_TEST_B2_TARJETA": "0", "DBZ3_TEST_B2_HOJA": p.get("n", "41"),
                           "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _b2_hoja),
    "b2_reg": ("Regresion B2 por fase y desenlace: --par fase=1..9 desenlace=base|victoria|derrota|defensiva|bolas",
               lambda p: {
                   "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games",
                   "DBZ3_TEST_MISIONES": "1,auto,reset,desde=%d" % (int(p.get("fase", "1")) - 1),
                   "DBZ3_TEST_RINGOUT": "2" if p.get("desenlace") == "derrota" else "1",
                   **({"DBZ3_TEST_B2_BOLAS": "127"} if p.get("desenlace") == "bolas" else {}),
               }, _b2_reg),
    "r2_deseo": ("Pasarela > Dragon World de B2: deseos de Shenron y el portal de la Nave de Babidi",
                 lambda p: {"DBZ3_TEST_MISIONES": "1,reset", "DBZ3_TEST_B2_DESEO": "1",
                            "DBZ3_TEST_SHEN_ANIM": p.get("anim", "2"),
                            "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _r2_deseo),
    "r2_shen_foto": ("Shenron: fotos fijas en los segundos de --par t=a,b,c",
                    lambda p: {"DBZ3_TEST_MISIONES": "1,reset", "DBZ3_TEST_B2_DESEO": "2", "DBZ3_TEST_SHEN_T": p.get("t", "30"),
                               "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _r2_shen_foto),
    "r2_fases": ("Pasarela > Dragon World de B2: fases seguidas en automatico hasta la IX (--par desde=1 = la II)",
                 lambda p: {"DBZ3_TEST_MISIONES": "1,auto,reset,desde=%s" % p.get("desde", "1"),
                            "DBZ3_TEST_RINGOUT": "1", "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _r2_fases),
    "tablero": ("Pasarela > Dragon World de B2 (ISO del jugador): preparacion, tablero, movimiento, contacto, combate",
                lambda p: {"DBZ3_TEST_MISIONES": "1,reset", "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games",
                           "DBZ3_TEST_B2_CONDICION": p.get("condicion", "0")}, _tablero),
    "r2_fase5_derrota": ("B4: fase V perdida a proposito con la orden 43 del guion 306 (GAME OVER 404 #0) y reintento "
                         "con A en el GAME OVER",
                         lambda p: {"DBZ3_TEST_MISIONES": "1,reset,desde=4", "DBZ3_TEST_B2_EVENTO": "306",
                                    "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _b2_fase5_derrota),
    "r2_fase9_final": ("B7: final de la fase IX (--par bolas=1 con las 7 Bolas: Shenron; sin el, se borra la partida y "
                       "vuelve la fase I)",
                       lambda p: dict({"DBZ3_TEST_MISIONES": "1,auto,reset,desde=8", "DBZ3_TEST_RINGOUT": "1",
                                       "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"},
                                      **({"DBZ3_TEST_B2_BOLAS": "127"} if p.get("bolas", "0") == "1" else {})),
                       _b2_fase9_final),
    "tablero_ataque": ("B8: juego normal (sin DBZ3_TEST_RINGOUT); en la fase I, ataque manual con A a la pieza rival de "
                       "la casilla 8, \"!!\" y combate",
                       lambda p: {"DBZ3_TEST_MISIONES": "1,reset", "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"},
                       _b2_ataque_manual),
    "bordes": ("menu principal y Duelo con las tiras doradas nativas ocultas o visibles (--par bordes=true)",
               lambda p: {"REX_DBZ3_UI_SIDE_BORDERS": p.get("bordes", "false")}, _bordes),
    "satan": ("HUB > Leyenda de Mr. Satan: titulo, dificultad, prologo, combate ganado, resultado, tablero, escena "
              "(desde=25: final)",
              lambda p: {"DBZ3_TEST_PASARELA": f"auto,seg=8,desde={p.get('desde', '0')}",
                         **({} if p.get("cam") == "1" else {"DBZ3_TEST_RINGOUT": "1"}),
                         **({"DBZ3_SIN_CINE": "1"} if p.get("golpes") == "1" else {}),
                         "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _satan),
    "_r3_cine": ("Leyenda de Mr. Satan: tablero y escena 3D del retador (desde=2 Ten Shin Han; 1 Yamcha sin escena; "
                 "prologo=1)",
                 lambda p: {"DBZ3_TEST_PASARELA": f"auto,seg=8,desde={p.get('desde', '2')}"
                            + (",prologo" if p.get("prologo") == "1" else ""),
                            "DBZ3_CINE_TRAZA": "1", **({"DBZ3_TEST_RINGOUT": "1"} if p.get("ringout") == "1" else {}),
                            **({"DBZ3_CINE_KI": "1"} if p.get("ki") == "1" else {}),
                            "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _r3_cine),
    "_r7_video": ("Video SFD de IW a pantalla completa con audio y subtitulos (--par video=FD01B|ENDING, saltar=1, "
                  "jp=1 voces japonesas)",
                  lambda p: {"DBZ3_TEST_VIDEO": p.get("video", "FD01B") + (",jp" if p.get("jp") == "1" else ""),
                             "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _r7_video),
    "_r3_golpes": ("Leyenda de Mr. Satan: combo del jugador (combo_max) y carga de ki (sonda), sin escena",
                   lambda p: {"DBZ3_TEST_PASARELA": "auto,seg=8,desde=1", "DBZ3_SIN_CINE": "1", "DBZ3_CINE_TRAZA": "1",
                              "DBZ3_COMBATE_MUNECO": "quieto", "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _r3_golpes),
    "menu": ("llegar al menu principal y captura", lambda p: {}, _menu),
    "du_freezer_nuevo": ("DU > nueva historia > rueda > Freezer > bucle de combate",
                         lambda p: {}, _du_freezer_nuevo),
    "du_continuar": ("DU > Continuar (Freezer: instantanea freezer_cap2 por defecto)", lambda p: {}, _du_continuar),
    "batalla": ("combate nativo desde el menu (DBZ3_TEST_BATTLE) y vuelta al menu",
                lambda p: {"DBZ3_TEST_BATTLE": p.get("ids", "0,7,2"), "DBZ3_TEST_RINGOUT": "1"}, _batalla),
    "tactics_sonda": ("dsTAC: combate nativo 1P vs COM sin ring out con la sonda de combate (DBZ3_COMBATE_SONDA): "
                      "vuelca accion/codigo/cuadro de animacion por cuadro para sacar los clips de golpe, KO y victoria",
                      lambda p: {"DBZ3_TEST_BATTLE": p.get("ids", "0,7,2"), "DBZ3_COMBATE_SONDA": "1",
                                 "DBZ3_TEST_OCULTO": "1", "DBZ3_TEST_TURBO": "1"}, _tactics_sonda),
    "batalla_cara": ("combate nativo con la camara de prueba pegada a la cabeza del luchador 1 (--par ids=18,0 --par cara_lado=-7 cara_dist=4 cara_fotos=6): primeros planos de un accesorio nativo (scouter de Raditz) en la misma luz que el del heroe",
                      lambda p: dict(_heroe_pieza_env(dict(p, guante="")), DBZ3_TEST_BATTLE=p.get("ids", "18,0")), _batalla_cara),
    "heroe_creador": ("Modo Heroe: abre el creador (DBZ3_TEST_HEROE_ABRIR=2), baja a la fila Scouter (--par filas=10) y la pone ON: fotos de la lista y de la vista previa",
                       lambda p: {"DBZ3_TEST_HEROE_ABRIR": "2", "DBZ3_TEST_MODO": "heroe,0"}, _heroe_creador),
    "heroe_exportar": ("1.5.6: creador del Heroe > boton Exportar > A: exporta el heroe como mod aparte (comprueba exportar.json en el log y mods/heroe_*)",
                       lambda p: {"DBZ3_TEST_HEROE_ABRIR": "2", "DBZ3_CAC_XV2": "0"}, _heroe_exportar),
    "freecam": ("camara libre: 3 poses por variable, o el camino REAL con --par teclas=1 (F1 con teclas + WASD/QE/"
                "raton reales, Pausar/Ocultar HUD, R); --par modo=iw|iwmini|b2 la prueba en IW o B2",
                _freecam_env, _freecam),
    # con perfil_nuevo la rueda es otra (W x2 caia en Bardock y se quedaba en la pantalla de capsulas):
    # se reutiliza el camino verificado de du_continuar y se avanza hasta acabar el siguiente combate
    "campana": ("DU > Continuar > Freezer > hasta acabar el siguiente combate (ring out a los 5 s)",
                lambda p: {"DBZ3_TEST_RINGOUT": "1"},
                lambda j, p: _du_continuar(j, dict({"hasta_combate": "1", "iter": "40"}, **p))),
    "online_crear": ("Duelo > ONLINE > CREAR PARTIDA con un equipo de Tag Team elegido antes",
                     lambda p: {"DBZ3_NET_LOCAL": "1", **({"DBZ3_NET_TEAM": "0,11"} if p.get("equipo", "1") == "1" else {})},
                     _online_crear),
    "historia_y_duelo": ("combate normal tras volver de un combate de historia de mod: sin su forma ni su traje",
                         lambda p: {"DBZ3_TEST_STORY_WORD": p.get("palabra", "0x15920006"),
                                    "DBZ3_TEST_BATTLE": p.get("ids", "0,7,2"), "DBZ3_TEST_RINGOUT": "1",
                                    **({"DBZ3_TEST_KEEP_STORY": "1"} if p.get("antes") == "1" else {})},
                         _historia_y_duelo),
    "duelo_fundido": ("entrar y salir del Duelo con rafagas de capturas (recuadro ONLINE y fundido del juego)",
                      lambda p: {}, _duelo_fundido),
    "hub_online_fundido": ("HUB > Online: llegada al Duelo y pantalla ONLINE con rafagas de capturas",
                           lambda p: {}, _hub_online_fundido),
    "tienda": ("HUB > Supervivencia con tienda: gana el primer combate y captura la tienda (piezas de la Skill Shop)",
               lambda p: {"DBZ3_TEST_RINGOUT": "1"}, _tienda),
    "hub_lab": ("HUB (fondo propio, sin tiras) > Laboratorio: fondo y selector de luchador y rival",
                lambda p: {}, _hub_lab),
    "heroe": ("HUB > Kumite > Modo Heroe: crear (Humano, Krilin, traje 2, maestro Krilin) y empezar la mision",
              lambda p: dict({"DBZ3_TEST_RINGOUT": "1"}, **({"REX_DBZ3_LANGUAGE": p["idioma"]} if p.get("idioma") else {}),
                             **({"REX_DBZ3_UI_LANGUAGE": p["ui"]} if p.get("ui") else {})), _heroe_crear),
    "r5_heroe": ("Modo Heroe (R5): cuerpo del rpg.toml con el moveset de otro luchador (estilo) en combate",
                 lambda p: {"DBZ3_TEST_RINGOUT": "1"} if p.get("ringout") == "1" else {}, _r5_heroe),
    "heroe_pieza": ("DS130/DS133/DS154/DS155: Modo Heroe en combate con UNA pieza puesta (--par pelo=N 0-10 y/o guante=N: %s); "
                    "presentacion, de pie, andando, golpeando, PRIMER PLANO DE FRENTE de la cabeza "
                    "(h_cara_frente_* al empezar la pelea, camara DBZ3_TEST_CARA; --par cara=0 lo quita); con guante=N "
                    "ademas 4 planos de cada brazo DEL HOMBRO A LA MANO (h_brazo_der_*/h_brazo_izq_*: codo y mano, de "
                    "frente y de espalda), con el combate QUIETO y el heroe en reposo (--par quieto=0 lo quita) y "
                    "rafaga dbz3_shot.req"
                    % ", ".join(str(x) for x in PIEZAS_GUANTES),
                    _heroe_pieza_env,
                    _heroe_pieza, _heroe_pieza_prep),
    "fusion_yamhan": ("combate normal Yamcha vs Vegeta: a los 3 s se fusiona en Yamhan (src/fusion.cpp)",
                      lambda p: dict({"DBZ3_TEST_BATTLE": p.get("ids", "13,7,2")},
                                     **({} if p.get("gesto") == "1" else {"DBZ3_TEST_FUSION": p.get("seg", "3")})),
                      _fusion_yamhan),
    "tag_swap": ("Tag Team 1P vs COM, relevo con SELECT",
                 lambda p: dict({"DBZ3_TAG_SLOW": "3"},
                                **({} if p.get("swap", "1") == "1" else {"DBZ3_TEST_KO": "1"})),
                 _tag_swap),
}


# Luna 13: escenario dedicado, registrado una vez definido ESCENARIOS.
ESCENARIOS["heroe_historia"] = ("8/11: historia del Heroe en DU con texto en el idioma elegido (--par idioma=N ui=9 espera= n=)",
                                lambda p: dict({"DBZ3_TEST_DU_HEROE": "36"}, **({"REX_DBZ3_LANGUAGE": p["idioma"]} if p.get("idioma") else {}),
                                               **({"REX_DBZ3_UI_LANGUAGE": p["ui"]} if p.get("ui") else {})), _heroe_historia)
ESCENARIOS["luna13_nave_rueda"] = (
    "Luna 13: nave de Babidi, navegación de _r2_nave hasta la rueda 1P",
    lambda p: dict(_PS2, DBZ3_TEST_MISIONES="5,reset", DBZ3_TEST_NAVE_TIEMPO="6",
                   DBZ3_TEST_NAVE_TODO="1"), _luna13_nave_rueda)
ESCENARIOS["luna13_b2_vineta"] = (
    "Luna 13: viñeta P del tablero B2, navegación manual como _tablero",
    lambda p: dict(_PS2, DBZ3_TEST_MISIONES=f"1,reset,desde={int(p.get('fase', '4')) - 1}",
                   DBZ3_TEST_B2_ORDENES="1", DBZ3_TEST_RINGOUT="1", DBZ3_TEST_B2_ALIADOS="1"),
    _luna13_b2_vineta)


# ---------- X0e: saltar a una escena (DBZ3_TEST_ESCENA) ----------
# Sintaxis: <juego>:<escena>[:<parametro>] ; varias separadas por "|" (cada una en su partida).
#   b2:fase3        tablero de B2, fase III (auto)     b2:nave[:prueba2]   Nave de Babidi      b2:tablero  b2:deseo
#   iw:mini:0x7D9   minijuego de IW por clave          iw:mision:5         Misiones del Dragon desde la 5
#   satan:ronda2    Leyenda de Mr. Satan desde el paso 2                   video:FD01B         video SFD de IW
#   batalla:0,7,2   combate nativo con esos ids        menu                menu principal (control)
# Cada salto da el env de los ganchos DBZ3_TEST_* que ya existen y el log que prueba haber llegado. `:evento<N>`
# (b2) se acepta pero el juego aun no tiene gancho para saltar a un evento de guion: [H], se avisa y se ignora.
_PS2 = {"DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}


def _salto_b2(r, extra):
    m = re.fullmatch(r"fase(\d+)", r[0]) if r else None
    if m:
        n = int(m.group(1))
        if not 1 <= n <= 9:
            raise SystemExit(f"b2:fase{n}: la fase va de 1 a 9")
        pre = "1,auto,reset" + (f",desde={n - 1}" if n > 1 else "")
        return dict(_PS2, DBZ3_TEST_MISIONES=pre, DBZ3_TEST_RINGOUT="1"), rf"tablero b2: fase {n} leida"
    if r and r[0] == "nave":
        env = dict(_PS2, DBZ3_TEST_MISIONES="5,reset")
        for x in extra:
            m = re.fullmatch(r"prueba(\d)", x)
            if m:
                env["DBZ3_TEST_NAVE_PRUEBA"] = m.group(1)
        return env, r"nave: entrar"
    if r and r[0] == "tablero":
        return dict(_PS2, DBZ3_TEST_MISIONES="1,reset"), r"tablero b2: fase 1 leida"
    if r and r[0] == "deseo":
        return dict(_PS2, DBZ3_TEST_MISIONES="1,reset", DBZ3_TEST_B2_DESEO="1", DBZ3_TEST_SHEN_ANIM="2"), r"tablero b2: fase 1 leida"
    raise SystemExit(f"b2:{':'.join(r)}: usa fase<1-9>, nave[:prueba<0-3>], tablero o deseo")


def resolver_escena(spec):
    """'b2:fase3:evento12' -> (env, regex de llegada, aviso). SystemExit si no se entiende (antes de tocar el juego)."""
    partes = [p.strip() for p in spec.split(":") if p.strip()]
    if not partes:
        raise SystemExit("escena vacia")
    juego, resto = partes[0].lower(), partes[1:]
    aviso = ""
    extra = [x for x in resto if re.fullmatch(r"evento\d+", x)]
    resto = [x for x in resto if x not in extra]
    if juego == "b2":
        env, rx = _salto_b2(resto, [])
        env["DBZ3_TEST_B2_ORDENES"] = "1"             # el port escribe cada orden ejecutada (comparar_modo.py b2)
        if extra:                                     # evento<N> = guion N de la fase, ademas del suyo (gancho de pasarela_b2.cpp)
            env["DBZ3_TEST_B2_EVENTO"] = extra[0][6:]
        for x in resto:                               # parametros sueltos (prueba2) para nave
            m = re.fullmatch(r"prueba(\d)", x)
            if m:
                env["DBZ3_TEST_NAVE_PRUEBA"] = m.group(1)
        return env, rx, aviso
    if juego == "iw" and resto[:1] == ["mini"] and len(resto) == 2:
        if not re.fullmatch(r"0x[0-9A-Fa-f]+", resto[1]):
            raise SystemExit(f"iw:mini:<clave>: la clave es hexadecimal (0x7D9), recibido {resto[1]}")
        clave = int(resto[1], 16)
        if clave in (0x7D4, 0x7D5, 0x7DA, 0x7DB, 0x7DC):
            llegada = r"r14: en juego"
        elif clave in (0x7D6, 0x7E0):
            llegada = r"terminado; empieza el vuelo"
        else:
            llegada = r"iwmini: salida puesta"
        return dict(_PS2, DBZ3_TEST_IWMINI=resto[1] + ",auto"), llegada, aviso
    if juego == "iw" and resto[:1] == ["mision"] and len(resto) == 2 and resto[1].isdigit():
        return (dict(_PS2, DBZ3_TEST_MISIONES=f"4,reset,desde={resto[1]}", DBZ3_TEST_RINGOUT="1"),
                r"misiones: iw(?: \(\d+ pasos\)|: mapa de Dragon Mission)", aviso)
    if juego == "satan":
        m = re.fullmatch(r"ronda(\d+)", resto[0]) if resto else None
        if not m:
            raise SystemExit("satan:ronda<N> (N=0 es el titulo)")
        n = int(m.group(1))
        return (dict(_PS2, DBZ3_TEST_PASARELA=f"auto,seg={os.environ.get('DBZ3_SEG_PRUEBA', '8')},desde={n}", DBZ3_TEST_RINGOUT="1"),
                rf"pasarela: paso {n + 1}/\d+", aviso)
    if juego == "video" and len(resto) == 1:
        return dict(_PS2, DBZ3_TEST_VIDEO=resto[0]), r"video|sfd", aviso
    if juego == "batalla":
        ids = resto[0] if resto else "0,7,2"
        return {"DBZ3_TEST_BATTLE": ids, "DBZ3_TEST_RINGOUT": "1"}, r"hub: combate nativo|battle", aviso
    if juego == "menu":
        return {}, "", aviso
    if juego == "du" and resto == ["mapa"]:
        return {}, "", "du:mapa: usa el escenario du_mapa (--instantanea freezer_cap2)"
    if juego == "heroe" and resto == ["tecnicas"]:
        return {"DBZ3_TEST_HEROE_TEC": "1", "DBZ3_TEST_RINGOUT": "1"}, "", "heroe:tecnicas: usa el escenario heroe_tecnicas"
    raise SystemExit(f"escena desconocida '{spec}': b2:fase<N>|b2:nave|b2:tablero|b2:deseo, iw:mini:<clave>, "
                     f"iw:mision:<N>, satan:ronda<N>, video:<id>, batalla:<ids>, menu")


# X0g: fin de cada escena (el log que dice "acabo") y firma (lineas del log que deben salir IGUALES a x1, x2 y x4).
FIN_ESCENA = {"b2:fase": r"tablero b2: guiones terminados",
              "iw:mini": r"iwmini: (META|TIEMPO|Bubbles atrapado|Piccolo te alcanza)",
              "batalla": r"hub: fin del combate nativo",
              "satan": r"pasarela: paso \d+/\d+ \(charla",
              "b2:nave": r"nave: (fin|resultado)|hub: fin del combate nativo",
              "b2:tablero": r"tablero b2: guiones terminados"}
FIRMA_ESCENA = {"b2:fase": r"tablero b2: (escena|script \d+|orden ejecutada|guiones terminados|fase)",
                "iw:mini": r"iwmini: (curso|salida puesta|entrada acabada|aro \d+ cogido|bebida|META|TIEMPO|final de IW)",   # sin las lineas "jugador (...)": son muestras por reloj
                "batalla": r"dbz3 (hub: combate nativo|tag: combate acabado|hub: fin del combate nativo)",
                "b2:nave": r"nave: (pantalla|eleccion|menu|prueba \d+:|voz de Babidi|musica)|hub: (combate nativo|fin del combate)",
                "b2:tablero": r"tablero b2: (escena|script \d+|orden ejecutada|guiones terminados|fase)",
                "satan": r"pasarela: (paso \d+/\d+|prologo|titulo)|hub: (combate nativo|fin del combate)"}


def _clave_escena(spec):
    s = spec.lower().split("|")[0]
    for k in sorted(FIN_ESCENA, key=len, reverse=True):
        if s.startswith(k):
            return k
    return None


def _fin_escena(spec):
    """Fin propio de los minijuegos de IW: R14 (botones) y R12 (vuelo) acaban con sus propias lineas; el marcador
    generico de iw:mini solo vale para los campos (MSNMW). Asi `correr ... --par fin=1` puede esperarlos."""
    if spec.startswith("iw:mini:"):
        try:
            clave = int(spec.split(":")[2], 16)
        except (ValueError, IndexError):
            return FIN_ESCENA.get("iw:mini")
        if clave in (0x7D4, 0x7D5, 0x7DA, 0x7DB, 0x7DC):
            return r"r14: (resultado|fin: )"
        if clave in (0x7D6, 0x7E0):
            return r"r12: (resultado|fin \()"
    k = _clave_escena(spec)
    return FIN_ESCENA.get(k) if k else None


def _escena_env(p):
    spec = p.get("escena") or os.environ.get("DBZ3_TEST_ESCENA", "")
    env = resolver_escena(spec.split("|")[0])[0] if spec else {}
    if p.get("manual") == "1" and "DBZ3_TEST_MISIONES" in env:   # B2_FASE2: sin piloto, las teclas del original mandan
        env["DBZ3_TEST_MISIONES"] = env["DBZ3_TEST_MISIONES"].replace(",auto", "")
    if _b2_replay_eventos(spec.split("|")[0], p):
        env.pop("DBZ3_TEST_RINGOUT", None)   # las teclas deciden el combate, no una victoria de prueba
    return env


def _b2_replay_eventos(spec, par):
    return spec in ("b2:fase4", "b2:fase9") and "start" in par.get("teclas", "").lower().split()


def _repetir_teclas(j, tokens, parar=None):
    for k, v in tokens:
        if parar and parar():
            break
        if k == "esperar":
            if parar:
                fin = time.monotonic() + v
                while time.monotonic() < fin and not parar():
                    time.sleep(min(0.2, max(0.0, fin - time.monotonic())))
            else:
                dormir(v)
        elif k == "captura":
            j.captura(v)
        elif parar:
            j.tecla(k, 150, solo_si=lambda: not parar())
        else:
            j.tecla(k, 150)


def _b2_esperar_vuelta(j, desde, turno=None):
    listo = "dbz3 tablero b2: prueba: mandos del tablero listos"
    if turno is not None:
        listo += f" (turno {turno})"
    premio = "dbz3 tablero b2: prueba: premio visible"
    cerrado = "dbz3 tablero b2: orden 8/70: ventana cerrada"
    fin = time.monotonic() + 60
    while time.monotonic() < fin and j.vivo():
        vuelta = j.texto_log()[desde:]
        if listo in vuelta:
            return
        if premio in vuelta and cerrado not in vuelta:
            j.tecla("Space", 150, solo_si=lambda: cerrado not in j.texto_log()[desde:])
            time.sleep(0.9)
        else:
            time.sleep(0.25)
    raise Fallo(f"no volvió el tablero con mandos en el turno {turno}")


def _b2_recorrido_juez(j, fase):
    """Recorre las ramas de la toma PAL con mandos; ninguna orden se inyecta."""
    def turno_siguiente(teclas, turno):
        desde = len(j.texto_log())
        for tecla in teclas:
            j.tecla(tecla, 350)
        _b2_esperar_vuelta(j, desde, turno)

    # Tras el combate queda Gohan seguido de Goten. Circulo consume su acción
    # sin mover la ficha. En IX no se vuelve a atacar al Saibaman.
    turno_siguiente(["Backspace"] * 2, 2)
    if fase == "fase9":
        for turno in (3, 4):
            turno_siguiente(["Backspace"] * 3, turno)
        return

    # IV: Goten de 2 a 1 (Gohan); después Gohan de 1 a 4, y Goku
    # de 5 a 4 en el turno 3. Esperar a que termine cada movimiento.
    desde = len(j.texto_log())
    for tecla in ("W", "Space", "Space"):
        j.tecla(tecla, 350)
    j.log(r"tablero b2: turno 2: Goten a la casilla 1\b", 12)
    _b2_esperar_vuelta(j, desde, 2)
    turno_siguiente(["Backspace", "Space", "Space"], 3)
    desde = len(j.texto_log())
    j.tecla("Space", 350)
    j.tecla("Space", 350)
    j.log(r"tablero b2: turno 3: Goku a la casilla 4\b", 12)
    _b2_esperar_vuelta(j, desde, 3)


def _teclas_b2_por_eventos(j, tokens, fase=None):
    """IV/IX: START salta la entrada en PS2; en PC se espera al combate nativo.
    La última cruz del combo pertenece al combate. La cola del tablero se conserva.
    """
    inicios = [i for i, (k, _) in enumerate(tokens) if k == "Return"]
    golpes = [i for i, (k, _) in enumerate(tokens) if k in ("L", "P", "Backspace")]
    if (len(inicios) != 1 or not golpes or golpes[0] <= inicios[0] or
            tokens[golpes[-1] + 1:golpes[-1] + 2] != [("Space", 0)]):
        raise Fallo("guion por eventos: falta START o el combo de combate")
    inicio, ultimo = inicios[0], golpes[-1] + 2
    lanzado = "dbz3 hub: combate nativo"
    acabado = r"dbz3 misiones: tablero paso \d+ estado del combate [5-8] "
    regreso = r"dbz3 hub: fin del combate nativo[^\n]*\n"
    _repetir_teclas(j, tokens[:inicio], lambda: lanzado in j.texto_log())
    j.log(r"dbz3 misiones: tablero paso \d+ estado del combate [4-8] ", 100)
    if fase:
        # El juez ya fija el resultado del combate HD por env. Las reglas B2
        # eligen por sí mismas los guiones T5 y los disparadores posteriores.
        j.log(regreso, 120)
        desde = re.search(regreso, j.texto_log()).end()
        _b2_esperar_vuelta(j, desde, 1)
        _b2_recorrido_juez(j, fase)
        return
    _repetir_teclas(j, tokens[golpes[0]:ultimo], lambda: bool(re.search(acabado, j.texto_log())))
    j.log(regreso, 120)
    j.info("guion por eventos: combate terminado; se descarta solo el resto del combo")
    desde = list(re.finditer(regreso, j.texto_log()))[-1].end()
    # El replay libre no impone qué turno tiene el tablero al regresar.
    _b2_esperar_vuelta(j, desde)
    j.info("guion por eventos: tablero de vuelta; se reproduce la cola grabada")
    _repetir_teclas(j, tokens[ultimo:])


def _escena(j, par):
    spec = (par.get("escena") or os.environ.get("DBZ3_TEST_ESCENA", "")).split("|")[0]
    _, rx, aviso = resolver_escena(spec)
    if aviso:
        j.info(aviso)
    if spec in ("du:mapa", "heroe:tecnicas"):                # escenas que necesitan pasos de menu
        return {"du:mapa": _du_mapa, "heroe:tecnicas": _heroe_tecnicas}[spec](j, par)
    t_log = time.time()
    if rx:
        j.log(rx, float(par.get("espera", "60")))
    # tiempo desde el lanzamiento hasta que el log prueba que la escena esta puesta (lo que pide X0e: < 30 s)
    j.t_escena = time.time() - j.t0
    j.info(f"escena '{spec}' puesta a los {j.t_escena:.1f} s del lanzamiento")
    if par.get("fin") == "1":                         # X0g: dejarla correr hasta su final (prueba de igualdad)
        rx_fin = _fin_escena(spec)
        if not rx_fin:
            raise Fallo(f"'{spec}' no tiene fin definido (FIN_ESCENA)")
        j.log(rx_fin, float(par.get("espera_fin", "240")))
        j.t_fin_escena = time.time() - j.t0
        dormir(0.5)
        return
    if par.get("teclas"):                             # X0: el MISMO guion de teclas que el original (comparar_modo.py)
        import comparar_modo as CM
        if spec.startswith("b2:"):                    # lleva el tablero al estado del savestate 3 del original: pieza por elegir
            j.tecla("Space", 2500)
            # 7/11 (P3): la fase 2 empieza sin intro (M210): solo se salta la intro si sale la T155.
            # B2_FASE2: las fases 3-9 sin piloto no registran escena: pueden llegar directas a la lista de aliados
            # (el cartel "Stage N / objetivo" de esas fases espera una pulsacion que el Space de arriba da demasiado pronto)
            rx_ini = r"tablero b2: (escena (T155|M2\d\d)|script \d+: eleccion de)"
            if par.get("manual") == "1":
                # R21 dsB2_C: las fases VI/VII llevan 2-3 mensajes M antes de la lista de aliados (30 s no llegan).
                # El bucle sale en cuanto aparece la linea, asi que el tope solo evita cortar una intro larga.
                j.tecla_hasta_log("Space", rx_ini, intentos=45, seg=3)
            else:
                j.log(rx_ini, 30)
            if re.search(r"tablero b2: escena T155", j.texto_log()):
                dormir(1.8)   # la intro (pantalla 5 de B2) solo se salta con START a partir del cuadro 100 (FUN_002a5330)
                j.tecla("Return", 1500)
                j.log(r"tablero b2: escena M207", 30)
            dormir(1.5)
            if par.get("manual") == "1":
                # R21 dsB2_C: la VI/VII tardan mas de 40 s en pasar sus mensajes M; el bucle sale al ver la linea.
                j.tecla_hasta_log("Space", r"tablero b2: script \d+: eleccion de \d+ aliado", intentos=45, seg=4)
            else:
                j.tecla_hasta_log("Space", r"tablero b2: script \d+: eleccion de \d+ aliado", intentos=10, seg=4)
            if par.get("manual") == "1":              # B2_FASE2: se para en la lista de aliados (= savestate del original)
                dormir(1.0)
            else:
                j.tecla_hasta_log("Space", r"tablero b2: aliado elegido", intentos=4, seg=3)
                j.log(r"tablero b2: guiones terminados", 60)
        t_teclas = time.time()
        tokens = [(k, f"{spec.split(':')[-1]}_{v}" if k == "captura" else v)
                  for k, v in CM.traducir_teclas(par["teclas"])]
        if _b2_replay_eventos(spec, par):
            fase_juez = spec.split(":")[-1] if par.get("b2_juez") == "1" else None
            _teclas_b2_por_eventos(j, tokens, fase_juez)
        else:
            _repetir_teclas(j, tokens)
        j.info(f"guion de teclas repetido en {time.time() - t_teclas:.1f} s")
        time.sleep(max(0.0, float(par.get("quieto", "1.5")) - (time.time() - t_teclas)))
    else:
        dormir(float(par.get("quieto", "1.5")))
    if par.get("min_lum"):                            # X1: escenas que salen de un fundido a negro (Satan)
        j.captura_estable("escena", intentos=14, min_lum=float(par["min_lum"]))
    else:
        j.captura("escena")


ESCENARIOS["escena"] = ("X0e: salta a una escena (--par escena=b2:fase3|iw:mini:0x7D9|satan:ronda2|batalla:0,7,2|menu)",
                        _escena_env, _escena)


def escenas(spec, copias, env_extra=()):
    """Una partida por escena (las de 'a|b|c'), repartidas entre las copias; tabla con el tiempo de salto."""
    lista = [s for s in spec.split("|") if s.strip()]
    for s in lista:
        resolver_escena(s)                            # valida todas antes de lanzar nada
    libres = queue.Queue()
    n1 = _es_n1(env_extra)
    for c in copias[:max(1, min(len(copias), MAX_PARALELO_N1 if n1 else MAX_PARALELO))]:
        libres.put(c)

    def una(s):
        c = libres.get()
        try:
            r = correr(c, "escena", env_extra, None, {"escena": s})
            r["escena"] = s
            return r
        except (Exception, SystemExit) as e:
            return {"ok": False, "nombre": f"{c}/escena", "dur": 0.0, "msg": str(e), "run": None, "escena": s}
        finally:
            libres.put(c)

    with ThreadPoolExecutor(libres.qsize()) as ex:
        res = list(ex.map(una, lista))
    print("\n== SALTO A ESCENA ==", flush=True)
    for r in res:
        print(f"{'PASS' if r['ok'] else 'FAIL'}  {r['escena']:<24} salto {r.get('t_escena') or 0:5.1f} s  "
              f"{r['msg'][:90]}", flush=True)
    return all(r["ok"] for r in res)


# ---------- X0g: igualdad del turbo y FPS por numero de instancias (todo en N1: oculto, sin audio, x1) ----------
_PREFIJO = re.compile(r"\[[^\]]*\] \[[^\]]*\] \[[^\]]*\] \[t\d+\] (.*)")


def _lineas_log(run):
    txt = (Path(run) / "dbz3.log").read_text(encoding="utf-8", errors="replace")
    for l in txt.splitlines():
        m = _PREFIJO.match(l)
        yield (m.group(1) if m else l), l


def firma(run, escena):
    """Lineas del log de la escena que deben ser iguales a cualquier turbo (FIRMA_ESCENA), sin hora ni hilo."""
    k = _clave_escena(escena)
    rx = re.compile(FIRMA_ESCENA[k])
    return [s for s, _ in _lineas_log(run) if rx.search(s)]


def _hora(linea):
    m = re.match(r"\[(\d{4}-\d\d-\d\d) (\d\d):(\d\d):(\d\d\.\d+)\]", linea)
    return int(m.group(2)) * 3600 + int(m.group(3)) * 60 + float(m.group(4)) if m else None


def fps_combate(run, ini=r"hub: combate nativo", fin=r"hub: fin del combate nativo"):
    """(FPS medianos del hilo de GPU dentro del combate, segundos de pared del combate, n de medidas)."""
    t_ini = t_fin = None
    medidas = []
    for s, l in _lineas_log(run):
        h = _hora(l)
        if h is None:
            continue
        if t_ini is None and re.search(ini, s):
            t_ini = h
        elif t_ini is not None and t_fin is None and re.search(fin, s):
            t_fin = h
        m = re.search(r"\[gpu\].*perf fps=([\d.]+)", l)
        if m and t_ini is not None and t_fin is None:
            medidas.append(float(m.group(1)))
    if t_ini is None or t_fin is None:
        return None, None, 0
    medidas.sort()
    return (medidas[len(medidas) // 2] if medidas else None), t_fin - t_ini, len(medidas)


def _lote(escenas, copias, env, par_extra=None):
    """Una partida por (escena, copia), todas a la vez; devuelve los resultados en el mismo orden."""
    def una(a):
        esc, cop = a
        try:
            return correr(cop, "escena", env, None, dict({"escena": esc}, **(par_extra or {})))
        except (Exception, SystemExit) as e:
            return {"ok": False, "nombre": f"{cop}/escena", "msg": str(e), "run": None, "dur": 0.0}
    with ThreadPoolExecutor(len(copias)) as ex:
        return list(ex.map(una, list(zip(escenas, copias))))


_NUM = re.compile(r"-?\d+(?:\.\d+)?")
TOL_TIEMPO = 1.5          # s: los cronometros del juego usan tambien reloj de pared; el resto de la linea debe ser identico


def comparar_firmas(a, b, tol=TOL_TIEMPO):
    """('igual' | 'tolerancia' | 'distinto', max diferencia numerica, primeras diferencias). Misma estructura de lineas;
    'tolerancia' = solo cambian numeros y ninguno mas de tol (cronometros)."""
    if len(a) != len(b):
        return "distinto", None, [f"{len(a)} lineas frente a {len(b)}"]
    estado, mx, difs = "igual", 0.0, []
    for x, y in zip(a, b):
        if x == y:
            continue
        if _NUM.sub("#", x) != _NUM.sub("#", y):
            return "distinto", None, [f"{x[:90]}  <>  {y[:90]}"]
        # solo los numeros con decimales son cronometros; un entero distinto (lado 1 / lado 2) es una diferencia real
        d = max((abs(float(p) - float(q)) if ('.' in p or '.' in q) else (0.0 if p == q else 1e9))
                for p, q in zip(_NUM.findall(x), _NUM.findall(y)))
        mx = max(mx, d)
        difs.append(f"{x[:90]}  <>  {y[:90]}")
        estado = "tolerancia" if d <= tol and estado != "distinto" else "distinto"
        if estado == "distinto":
            return "distinto", mx, difs[:3]
    return estado, mx, difs[:3]


def igualdad(escenas, turbos, copias):
    """Mismas escenas hasta su fin a x1, x2, x4...: la firma del log tiene que salir identica."""
    ref, out = {}, []
    for T in turbos:
        env = ["DBZ3_TEST_OCULTO=1", f"DBZ3_TEST_TURBO={T}"]
        res = _lote(escenas, copias[:len(escenas)], env, {"fin": "1"})
        for esc, r in zip(escenas, res):
            if not r["ok"] or not r.get("run"):
                out.append((T, esc, "FALLO", r["msg"][:100], None))
                continue
            sig = firma(r["run"], esc)
            if T == turbos[0]:
                ref[esc] = sig
            est, mx, difs = comparar_firmas(sig, ref[esc])
            seg = (r["t_fin"] - r["t_escena"]) if r.get("t_fin") and r.get("t_escena") else None
            out.append((T, esc, {"igual": "IGUAL", "tolerancia": "TOLERANCIA", "distinto": "DISTINTO"}[est],
                        f"{len(sig)} lineas" + (f", max dif {mx:.2f}" if mx else "") + (f" | {difs[0]}" if difs else ""),
                        seg))
    print("\n== IGUALDAD DEL TURBO ==", flush=True)
    for T, esc, v, d, seg in out:
        print(f"x{T:<2} {esc:<20} {v:<9} escena->fin {seg if seg is None else round(seg, 1)} s  {d}", flush=True)
    (PRUEBAS / f"{ts()}_igualdad.txt").write_text("\n".join(f"x{T} {e} {v} {s} {d}" for T, e, v, d, s in out), encoding="utf-8")
    return all(v in ("IGUAL", "TOLERANCIA") for _, _, v, _, _ in out)


SIG_GENERICA = r"dbz3 (heroe|tag|hub|nave|tablero b2|pasarela|rpg|campaigns?): (?!prueba: estado del combate)"   # el estado final depende de cuando se cierra


def _estructura(x):
    """Solo la estructura del suceso: sin direcciones del guest (8 hex), ni decimales (posiciones, tiempos), ni ticks."""
    x = re.sub(r"\(\d+ ticks de carga\)", "(N ticks)", x)
    x = re.sub(r"\b[0-9A-F]{8}\b", "HEX", x)
    return re.sub(r"-?\d+\.\d+", "F", x)


def igualdad_esc(items, turbos, copias, firma_rx=SIG_GENERICA, estructura=False, hasta=None, sin=None):
    """X0h: igualdad del turbo para escenarios por nombre o .toml ('esc[@instantanea]'): PASS en todos los turbos y la
    misma firma de log (lineas de firma_rx, sin hora). Para las familias que no son una 'escena' (Heroe, Tag Team...)."""
    rx = re.compile(firma_rx)
    ref, out = {}, []
    for T in turbos:
        env = ["DBZ3_TEST_OCULTO=1", f"DBZ3_TEST_TURBO={T}"]

        def una(a):
            it, cop = a
            esc, _, inst = it.partition("@")
            try:
                return correr(cop, esc, env, inst or None, {})
            except (Exception, SystemExit) as e:
                return {"ok": False, "nombre": f"{cop}/{esc}", "msg": str(e), "run": None, "dur": 0.0}
        with ThreadPoolExecutor(len(items)) as ex:
            res = list(ex.map(una, list(zip(items, copias[:len(items)]))))
        for it, r in zip(items, res):
            if not r["ok"] or not r.get("run"):
                out.append((T, it, "FALLO", r["msg"][:100], r.get("dur")))
                continue
            sig = [_estructura(x) if estructura else re.sub(r"\b\d+ ms\b", "N ms", re.sub(r"\(\d+ ticks de carga\)", "(N ticks de carga)", x)) for x, _ in _lineas_log(r["run"]) if rx.search(x)]   # la carga del modelo es de pared
            if sin:      # lineas que dependen de cuantas teclas hicieron falta (p. ej. 'opcion N' del menu)
                sig = [x for x in sig if not re.search(sin, x)]
            if hasta:    # solo hasta el primer suceso que marca el final de lo determinista (el resto depende de la IA del COM)
                for k, x in enumerate(sig):
                    if re.search(hasta, x):
                        sig = sig[:k + 1]
                        break
            ref.setdefault(it, sig)    # la primera corrida que acaba bien es la referencia
            est, mx, difs = comparar_firmas(sig, ref[it])
            out.append((T, it, {"igual": "IGUAL", "tolerancia": "TOLERANCIA", "distinto": "DISTINTO"}[est],
                        f"{len(sig)} lineas" + (f", max dif {mx:.2f}" if mx else "") + (f" | {difs[0]}" if difs else ""),
                        r.get("dur")))
    print("\n== IGUALDAD DEL TURBO (escenarios) ==", flush=True)
    for T, it, v, d, dur in out:
        print(f"x{T:<2} {it:<28} {v:<9} dur {dur if dur is None else round(dur, 1)} s  {d}", flush=True)
    (PRUEBAS / f"{ts()}_igualdad_esc.txt").write_text("\n".join(f"x{T} {e} {v} {s} {d}" for T, e, v, d, s in out), encoding="utf-8")
    return all(v in ("IGUAL", "TOLERANCIA") for _, _, v, _, _ in out)


def _vigila_ram():
    """Hilo que cada 2 s anota el pico de memoria privada de cada dbz3.exe y la RAM libre minima (PM-04)."""
    import psutil
    d = {"juego": 0, "libre": 1 << 30, "parar": False}
    def f():
        while not d["parar"]:
            for p in psutil.process_iter(["name"]):
                if (p.info["name"] or "").lower() == "dbz3.exe":
                    try:
                        d["juego"] = max(d["juego"], psutil.Process(p.pid).memory_full_info().uss >> 20)
                    except Exception:
                        pass
            d["libre"] = min(d["libre"], psutil.virtual_memory().available >> 20)
            time.sleep(2)
    threading.Thread(target=f, daemon=True).start()
    return d


def medir_fps(ns, turbo, escena, copias, escala=1):
    """FPS del hilo de GPU en combate con n juegos a la vez (todos oculto, sin audio, x1)."""
    # 26/11: sin dbz3_perf_logging el juego no escribe "perf fps=" y el resultado salia 0.0
    os.environ["DBZ3_TEST_CFG"] = f"dbz3_perf_logging=true;dbz3_resolution_scale={escala}"
    filas = []
    for n in ns:
        env = ["DBZ3_TEST_OCULTO=1", f"DBZ3_TEST_TURBO={turbo}"]
        pico = _vigila_ram()   # PM-04: RAM por juego (pico de memoria privada de cada dbz3.exe) y minimo libre
        res = _lote([escena] * n, copias[:n], env, {"fin": "1"})
        pico["parar"] = True
        print(f"  RAM n={n}: pico por juego {pico['juego']} MB, minimo libre del sistema {pico['libre']} MB", flush=True)
        v = [fps_combate(r["run"]) for r in res if r.get("run")]
        fps = [x[0] for x in v if x[0]]
        seg = [x[1] for x in v if x[1]]
        filas.append((n, sum(r["ok"] for r in res), fps, seg))
        print(f"  n={n} turbo=x{turbo}: ok {filas[-1][1]}/{n}  fps por juego {fps}  combate {[round(s, 1) for s in seg]} s",
              flush=True)
    print("\n== FPS POR INSTANCIAS (turbo x%d, %s) ==" % (turbo, escena), flush=True)
    for n, ok, fps, seg in filas:
        print(f"{n} juegos: ok {ok}/{n}  FPS medio {sum(fps) / len(fps) if fps else 0:6.1f}  minimo {min(fps) if fps else 0:6.1f}  "
              f"total {sum(fps):6.1f}  combate {sum(seg) / len(seg) if seg else 0:5.1f} s", flush=True)
    return filas


AJUSTES = {   # X1: variantes para medir el coste de una opcion marcada beta/experimental (misma escena, mismo PC)
    "base": 'dbz3_perf_logging=true;dbz3_relight=0;dbz3_present_effect="fsr"',
    "relight1": 'dbz3_perf_logging=true;dbz3_relight=1;dbz3_present_effect="fsr"',
    "relight2": 'dbz3_perf_logging=true;dbz3_relight=2;dbz3_present_effect="fsr"',
    "fsr3": 'dbz3_perf_logging=true;dbz3_relight=0;dbz3_present_effect="fsr3"',
}


def medir_ajustes(nombres, copia="x1_hub", instantanea="freezer_cap2", escena="batalla"):
    """FPS / p1 / p99 del hilo de GPU en el combate de `escena` con cada ajuste de AJUSTES (uno tras otro: 1 juego)."""
    out = {}
    for n in nombres:
        os.environ["DBZ3_TEST_CFG"] = AJUSTES[n]
        try:
            r = correr(copia, escena, (), instantanea, {})
        finally:
            os.environ.pop("DBZ3_TEST_CFG", None)
        fps, p1, p99 = [], [], []
        t_ini = t_fin = None
        for sl, l in _lineas_log(r["run"]):
            h = _hora(l)
            if h is None:
                continue
            if t_ini is None and re.search(r"hub: combate nativo", sl):
                t_ini = h
            elif t_ini is not None and t_fin is None and re.search(r"hub: fin del combate nativo", sl):
                t_fin = h
            m = re.search(r"\[gpu\].*perf fps=([\d.]+) p1=([\d.]+) p99_ms=([\d.]+)", l)
            if m and t_ini is not None and t_fin is None:
                fps.append(float(m[1])); p1.append(float(m[2])); p99.append(float(m[3]))
        med = lambda v: sorted(v)[len(v) // 2] if v else None
        out[n] = dict(ok=r["ok"], n=len(fps), fps=med(fps), p1=med(p1), p99_ms=med(p99), min_fps=min(fps) if fps else None)
        print(f"AJUSTE {n}: {out[n]}", flush=True)
    os.environ["DBZ3_TEST_CFG"] = AJUSTES["base"]    # no dejar el ultimo ajuste (p. ej. fsr3) puesto en la copia
    try:
        escribir_toml(BASE / copia / "dbz3_user.toml")
    finally:
        os.environ.pop("DBZ3_TEST_CFG", None)
    return out


def _datos_recarga(j, par):
    # X0d: el juego lee res\datos\*.toml y los recarga al cambiar (en pruebas) o con F5. Escribe un fichero de prueba en
    # la copia con fov=0.5, lo cambia a 0.9 y a 1.3 sin reiniciar y mide cuanto tarda el juego en verlo (log).
    f = j.dest / "res" / "datos" / "prueba_datos.toml"
    f.parent.mkdir(parents=True, exist_ok=True)
    out = {}
    for valor in ("0.5", "0.9", "1.3"):
        t0 = time.time()
        f.write_text(f"[camara]\nfov = {valor}\n", encoding="utf-8")
        j.log(rf"datos: prueba: prueba_datos camara\.fov = {re.escape(valor)}\b", 15)
        out[valor] = time.time() - t0
        j.info(f"fov={valor} visto en el juego tras {out[valor]:.2f} s sin reiniciar")
    if par.get("f5") == "1":                              # tecla F5 (bind de SDL del juego): informativo, no falla
        j.tecla("F5", 300)
        try:
            j.log(r"datos: F5: \d+ ficheros recargados", 3)
            j.info("F5 de pruebas (dbz3_datos.req) recibido por el juego")
        except Fallo:
            j.info("F5: la tecla virtual de pruebas NO llega al bind de SDL [H]: probar F5 a mano en una ventana normal")
    (j.run / "datos_recarga.txt").write_text("".join(f"fov {k}: {v:.2f} s\n" for k, v in out.items()), encoding="utf-8")


ESCENARIOS["datos_recarga"] = ("X0d: un cambio en res\\datos llega al juego en marcha sin recompilar (--par f5=1 prueba tambien F5)",
                               lambda p: {"DBZ3_TEST_DATOS": "prueba_datos:camara.fov"}, _datos_recarga)


def _forma_ltrt(j, par):
    # X1: selector de forma inicial LT/RT (E = RT en el teclado del juego). En la rueda, "D+E" mueve el cursor (el
    # selector solo actua con la rueda en uso, <250 ms) y pulsa RT: debe salir el rotulo "Forma inicial" en el
    # lado izquierdo. Medida: el recuadro del rotulo cambia mucho mas que entre dos capturas sin tocar nada.
    _ir_a_rueda(j)
    dormir(2)
    a1 = j.captura("a1_sin_tocar")
    a2 = j.captura("a2_sin_tocar")
    pasos = int(par.get("rt", "1"))
    ok = []
    for i in range(pasos):
        j.tecla("A+E" if i % 2 == 0 else "D+E", 120)
        ok.append(j.captura(f"b{i + 1}_rt"))
    j.info(f"capturas: {[Path(x).name for x in [a1, a2] + ok]}")
    ref = _recuadro(a1, ZONA_FORMA)
    ruido = _dif(ref, _recuadro(a2, ZONA_FORMA))
    difs = [_dif(ref, _recuadro(x, ZONA_FORMA)) for x in ok]
    j.info(f"diferencia del recuadro: ruido {ruido:.2f}, tras RT {[round(d, 2) for d in difs]}")
    if not any(d > max(3 * ruido, 4.0) for d in difs):
        raise Fallo(f"el rotulo de forma inicial no aparece tras RT (ruido {ruido:.2f}, medidas {difs})")


# Fraccion del lienzo 1280x720: el chip de forma ("Normal - Ki x" / "Forma N - ..."). DS142 lo movio de la
# banda bajo la franja del nombre (0.16,0.305)-(0.36,0.345) a la banda azul sobre la lista de estadisticas,
# a la derecha del aro (x 492..1110 u, y 113..164 u del area 4:3 -> ~554..1050 x 90..133 px a 720p).
ZONA_FORMA = (0.42, 0.12, 0.83, 0.19)


def _recuadro(png, z):
    im = Image.open(png).convert("L")
    w, h = im.size
    return im.crop((int(z[0] * w), int(z[1] * h), int(z[2] * w), int(z[3] * h)))


def _dif(a, b):
    from PIL import ImageChops
    return sum(ImageChops.difference(a, b).getdata()) / (a.size[0] * a.size[1])


ESCENARIOS["forma_ltrt"] = ("X1: LT/RT en la rueda muestra el rotulo de forma inicial (--instantanea freezer_cap2)",
                            lambda p: {}, _forma_ltrt)


def _musica_combate(j, par):
    # X1: con dbz3_musica_combate = aleatoria[:fuente] el combate arranca una pista de la copia del jugador y al acabar
    # la corta (log "dbz3 musica"). Sin audio real (la prueba va silenciada): se mide el log, no el sonido.
    _batalla(j, par)
    t = j.texto_log()
    m = re.search(r"dbz3 musica: combate: (.+)", t)
    fija = re.fullmatch(r"fija:(\w+):(\d+)", par.get("valor", ""))
    if m and fija and not (f"({fija[1]} " in m[1] and f"#{fija[2]} " in m[1]):
        raise Fallo(f"la pista no es la fija pedida {par['valor']}: {m[1][:100]}")
    if not m:
        raise Fallo("el combate no arranco ninguna pista de musica (log 'dbz3 musica: combate:')")
    if "no hay pistas" in m[1]:
        raise Fallo(f"sin pistas para la fuente pedida: {m[1]}")
    j.info(f"pista elegida: {m[1][:100]}")
    # DBZ3_AUDIO_VERIFICA (pasarela_b1.cpp): decodifica la pista elegida y apunta su RMS por segundo (winmm no entra en el volcado)
    j.log(r"VERIFICA musica .*RMS por segundo", 20)
    v = re.findall(r"VERIFICA musica (\S+) (\d+): ([\d.]+) s a (\d+) Hz, RMS por segundo:([ \d]*)", j.texto_log())
    if not v:
        raise Fallo("la pista elegida no se pudo decodificar (VERIFICA sin datos)")
    rms = [int(x) for x in v[-1][4].split()]
    j.info(f"audio verificado: {v[-1][0]} #{v[-1][1]}, {v[-1][2]} s a {v[-1][3]} Hz, RMS/s {rms}")
    if not rms or max(rms) < 200:
        raise Fallo(f"la pista elegida suena casi en silencio (RMS {rms})")
    j.log(r"dbz3 musica: fin del combate: musica cortada", 5)


def _cfg_musica(p):
    # par: fuente=b3|b2|iw|b1|t3 (aleatoria:<fuente>) o valor=<cvar completo>, p. ej. valor=fija:t3:5 (Fase 2)
    valor = p.get("valor") or f'aleatoria:{p.get("fuente", "b3")}'
    os.environ["DBZ3_TEST_CFG"] = f'dbz3_musica_combate="{valor}"'
    return {"DBZ3_TEST_BATTLE": "0,7,2", "DBZ3_TEST_RINGOUT": "1", "DBZ3_PS2_GAMES": _juegos_musica(valor), "DBZ3_AUDIO_VERIFICA": "1"}


def _juegos_musica(valor):
    """T3 no vive en ps2_games: un .ruta propio (E:/DBZ3HD_trabajo/tmp/musica/ps2) apunta a la ISO del jugador (solo lectura)."""
    if "t3" not in valor:
        return str(BASE / "ps2_games")
    d = Path("E:/DBZ3HD_trabajo/tmp/musica/ps2")
    d.mkdir(parents=True, exist_ok=True)
    iso = os.environ.get("DBZ3_T3_ISO", "E:/DBZ3HD_trabajo/t3/t3.iso")
    (d / "Dragon Ball Z Budokai Tenkaichi 3.ruta").write_text(iso, encoding="utf-8")
    for f in (BASE / "ps2_games").iterdir():            # el resto de fuentes, como siempre
        if f.is_dir() or f.suffix.lower() == ".iso":
            link = d / f.name
            if not link.exists():
                try:
                    os.symlink(f, link, target_is_directory=f.is_dir())
                except OSError:
                    pass
    return str(d)


def _prep_musica(j, par, env):
    # Fase 4 del Kit: con valor=fija:propia:N la copia recibe una cancion propia (tono de 40 s) creada por kit/musica.py
    if "propia" not in par.get("valor", ""):
        return
    import math, struct, wave  # noqa: E401
    sys.path.insert(0, str(R / "mod center hd"))
    from kit import musica
    tmp = Path("E:/DBZ3HD_trabajo/tmp/kit4"); tmp.mkdir(parents=True, exist_ok=True)
    wav = tmp / "tono.wav"
    with wave.open(str(wav), "wb") as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(44100)
        w.writeframes(b"".join(struct.pack("<hh", v, v) for v in (int(9000 * math.sin(i * 0.06)) for i in range(44100 * 40))))
    d = j.dest / "mods" / "musica_prueba"
    if d.exists():
        shutil.rmtree(d)
    print("kit/musica:", musica.crear(str(d), str(wav), "Tono de prueba"), flush=True)


def _cfg_musica_persistencia(p):
    # Fase 4: sin cvar. La eleccion sale de musica.toml de la copia (la dejo la prueba musica_fija con valor=fija:t3:5).
    os.environ["DBZ3_TEST_CFG"] = 'dbz3_musica_combate="original"'     # ademas deja el cvar de la copia como estaba
    return {"DBZ3_TEST_BATTLE": "0,7,2", "DBZ3_TEST_RINGOUT": "1", "DBZ3_PS2_GAMES": _juegos_musica("t3"), "DBZ3_AUDIO_VERIFICA": "1"}


def _musica_persistencia(j, par):
    j.log(r"dbz3 musica: eleccion recuperada de musica.toml: fija:t3:5", 120)
    _musica_combate(j, {"valor": "fija:t3:5"})


ESCENARIOS["musica_combate"] = ("X1: musica de combate elegida (--par fuente=b3|b2|iw|b1|t3 o valor=fija:t3:5): suena en el combate y se corta al acabar",
                                _cfg_musica, _musica_combate, _prep_musica)
ESCENARIOS["musica_persistencia"] = ("Fase 4: sin cvar, la eleccion fija:t3:5 se recupera de musica.toml (tras musica_combate valor=fija:t3:5)",
                                     _cfg_musica_persistencia, _musica_persistencia)


def _selector_musica(j, par):
    # 30/10 verif.: Duelo -> selector de escenarios (secuencia de docs/14_frentes/escenarios_pruebas/selector_combate.toml)
    # y la tira "MUSICA <eleccion>" bajo el: captura inicial, R1 (tecla 3) x n, L1 (tecla 1) x 1 y comprobacion del log.
    ejecutar_dsl(j, ["esperar 2500", "tecla S 1200", "tecla Space 3000", "tecla Space 3000"] + ["tecla Space 4000"] * 4 + ["esperar 2500"])
    j.captura("a_selector")
    for i in range(int(par.get("r1", "2"))):
        j.tecla("3", 900)
        j.captura(f"b_r1_{i + 1}")
    j.tecla("1", 900)
    j.captura("c_l1")
    t = j.texto_log()
    ev = re.findall(r"dbz3 musica: eleccion guardada en musica.toml: (\S+)", t)
    j.info(f"elecciones guardadas: {ev}")
    if len(ev) < int(par.get("r1", "2")) + 1:
        raise Fallo(f"L1/R1 no cambian la eleccion (log: {ev})")


ESCENARIOS["selector_musica"] = ("30/10: selector de escenarios del Duelo: tira MUSICA y L1/R1 (teclas 1/3) cambian la eleccion (--par r1=2); capturas 0,5",
                                 lambda p: {"DBZ3_PS2_GAMES": _juegos_musica("t3")}, _selector_musica)


def _cfg_selector_paginas(p):
    # peticion b: la musica parte de B3 #11 (entrada 131); R1 lleva a la entrada 132, que tiene titulo oficial.
    # Repetidos visibles: la copia necesita mas de 11 escenarios nuevos para que el carrusel se desplace.
    os.environ["DBZ3_TEST_CFG"] = 'dbz3_musica_combate="fija:b3:11";dbz3_escenarios_repetidos=true'
    return {"DBZ3_SONDA_ESCENARIO": "1", "DBZ3_TEST_RINGOUT": "1"}


def _selector_desplazamiento(j, par):
    # 8/11 peticiones a+b: con >11 escenarios nuevos el carrusel nativo se desplaza sin fin. R1 (tecla 3) cambia la musica
    # y debe dar el titulo real; a la izquierda desde el Torneo, tras el "?", llega el ULTIMO escenario nuevo (registro
    # 17 + n - 1), que sin desplazamiento no estaria en la rueda; se elige y se lucha en el.
    ejecutar_dsl(j, ["esperar 2500", "tecla S 1200", "tecla Space 3000", "tecla Space 3000"] + ["tecla Space 4000"] * 4 + ["esperar 2500"])
    j.captura("a_selector")
    j.log(r"dbz3 escenarios: selector continuo: \d+ escenarios", 10)
    n_altas = int(re.findall(r"selector con \d+ casillas nuevas, (\d+) escenarios nuevos", j.texto_log())[-1])
    j.tecla("3", 900)   # R1: musica
    mus = re.findall(r"dbz3 musica: eleccion musical: (.*)", j.texto_log())
    if not mus or "Greatest Tactics" not in mus[-1]:
        raise Fallo(f"R1 desde B3 #11 deberia dar el titulo real de la entrada 132: {mus[-1:] }")
    j.info("musica: " + mus[-1])
    meta = 17 + n_altas - 1
    for _ in range(8):
        cs = re.findall(r"dbz3 escenarios: sel casilla (\d+) \(registro (-?\d+)\)", j.texto_log())
        if cs and int(cs[-1][1]) == meta:
            break
        j.tecla("A", 1500)
    cs = re.findall(r"dbz3 escenarios: sel casilla (\d+) \(registro (-?\d+)\)", j.texto_log())
    j.info(f"recorrido: {cs[-6:]}")
    if not cs or int(cs[-1][1]) != meta:
        raise Fallo(f"no aparecio el escenario {meta} al desplazar: {cs[-4:]}")
    j.captura("b_desplazado")
    j.tecla("Space", 3000)
    j.log(rf"dbz3 escenarios: alta {meta} '.*' \(mod .*\) en el registro", 60)
    time.sleep(15)
    j.captura("c_combate")


ESCENARIOS["selector_desplazamiento"] = ("8/11: selector de escenarios con desplazamiento continuo: R1 musica con titulo real, "
                                         "a la izquierda aparece el ultimo escenario nuevo y se lucha en el",
                                         _cfg_selector_paginas, _selector_desplazamiento)


def _memoria_privada(j):
    import subprocess as _sp
    r = _sp.run(["powershell", "-NoProfile", "-Command", f"(Get-Process -Id {j.proc.pid}).PrivateMemorySize64"],
                capture_output=True, text=True)
    return int(r.stdout.strip() or 0)


def _selector_entradas(j, par):
    # SLOTS_ESC-03: entra y sale del selector de escenarios N veces (--par veces=20). Mide la reserva de lecturas del juego
    # (linea "lecturas del juego al entrar al selector") y la memoria privada del proceso: debe quedar igual (+-1 %) tras N
    # entradas y no debe salir ningun "-1" (pedidas < escenarios solo si la reserva iba justa; las demas llegan despues).
    # RESTO-04: con el roster grande (121) una A de la rueda se perdia y se quedaba en los ajustes del COM: se pulsa A
    # hasta que el log diga que entro al selector (se mira antes de cada A; nunca pulsa de mas)
    ejecutar_dsl(j, ["esperar 2500", "tecla S 1200", "tecla Space 3000", "tecla Space 3000",
                     "hasta_log 'lecturas del juego al entrar al selector' 120", "tecla Space 4000", "fin", "esperar 2500"])
    patron = r"lecturas del juego al entrar al selector: (\d+) usadas de (\d+); pido (\d+) de (\d+) #AZT \((\d+) usadas"
    j.log(patron, 20)
    mem = [_memoria_privada(j)]
    listo = r"escenarios: selector continuo"
    for _ in range(int(par.get("veces", "20"))):
        n = len(re.findall(patron, j.texto_log()))
        # RESTO-04: el B nada mas entrar (selector aun montandose) se perdia y las A elegian escenario (combate):
        # se espera a que el selector este montado ("selector continuo" de esta entrada) antes del B
        fin = time.time() + 20
        while len(re.findall(listo, j.texto_log())) < n and time.time() < fin:
            time.sleep(0.25)
        dormir(1.5)
        sel = j.pantalla()
        atras = par.get("atras", "P")   # RESTO-04: Y (P) vuelve a la rueda; B (Backspace) llevaba a la pantalla 15 y al combate
        j.tecla(atras, 1200)
        if len(mem) == 1:
            j.captura("b_tras_atras")
        dormir(1.3)
        if j.pantalla() == 15:
            raise Fallo(f"'{atras}' en el selector de escenarios empieza el combate (pantalla {sel} -> 15), no vuelve atras")
        for _ in range(6):
            j.tecla("Space", 3000)
            if len(re.findall(patron, j.texto_log())) > n:
                break
        else:
            raise Fallo("no se volvio a entrar al selector")
        time.sleep(2)
        mem.append(_memoria_privada(j))
    ls = re.findall(patron, j.texto_log())
    j.info(f"reserva (usadas,tope,pedidas,escenarios,despues): primera {ls[0]} ultima {ls[-1]}")
    j.info(f"memoria privada MB: primera {mem[1] / 2**20:.1f} ultima {mem[-1] / 2**20:.1f} (entradas {len(mem) - 1})")
    j.captura("a_selector_final")
    # SLOTS_ESC-03b: las primeras entradas calientan la cache de texturas del port; se compara la 10.a con la ultima
    ref = mem[min(10, len(mem) - 1)]
    j.info(f"memoria privada MB: entrada {min(10, len(mem) - 1)} {ref / 2**20:.1f} ultima {mem[-1] / 2**20:.1f}")
    if ref and abs(mem[-1] - ref) > 0.01 * ref:
        raise Fallo(f"la memoria cambia mas de 1 % entre la entrada {min(10, len(mem) - 1)} y la {len(mem) - 1}: "
                    f"{ref} -> {mem[-1]}")


ESCENARIOS["selector_entradas"] = ("SLOTS_ESC-03: 20 entradas al selector de escenarios: reserva de lecturas del juego y "
                                   "memoria iguales (+-1 %) (--par veces=20; --env DBZ3_TEST_CFG=dbz3_escenarios_238=true para 238)",
                                   _cfg_selector_paginas, _selector_entradas)


def _cfg_musica_oir(p):
    # 30/10: que la musica SE OIGA de verdad. El volcado dbz3_audio_dump no recoge la salida winmm de la musica PS2, asi que se mide el
    # pico de la sesion de audio de Windows del proceso (tools/medidor_audio.ps1). SDK silenciado con audio_mute (solo suena la musica PS2: dbz3_mute es el de ella) y volumen
    # bajo; valor=original es el control (sin musica de combate: pico ~0). tarjeta=1: instala antes la tarjeta «Musica de Tenkaichi 3» de
    # Nova's Mods en la copia (t3_audio.py mod --activar, como el launcher) y la aparta al acabar.
    valor = p.get("valor", "fija:t3:5")
    os.environ["DBZ3_TEST_CFG"] = ('audio_mute=true;dbz3_mute=false;dbz3_mute_unfocused=true;dbz3_master_volume=0.1;dbz3_audio_dump="E:/DBZ3HD_trabajo/tmp/verif/oir_dump.f32";'
                                   f'dbz3_musica_combate="{valor}"')
    return {"DBZ3_TEST_BATTLE": "0,7,2", "DBZ3_TEST_RINGOUT": "1", "DBZ3_PS2_GAMES": _juegos_musica(valor)}


def _prep_musica_oir(j, par, env):
    if par.get("tarjeta") != "1":
        return
    iso = os.environ.get("DBZ3_T3_ISO", "E:/DBZ3HD_trabajo/t3/t3.iso")
    mods = j.dest / "mods"
    r = subprocess.run([sys.executable, str(R / "mod center hd" / "t3_audio.py"), "mod", "--iso", iso, "--mods", str(mods), "--activar",
                        "--forzar", "--afs", str(R / "us" / "adx_usa.afs")], capture_output=True, text=True, errors="replace")
    print("tarjeta T3:", (r.stdout or r.stderr).strip().splitlines()[-1:] , flush=True)
    if not (mods / "t3_musica").is_dir():
        raise Fallo("no se pudo instalar la tarjeta de musica de T3: " + (r.stdout + r.stderr)[-300:])


def _musica_oir(j, par):
    med = subprocess.Popen(["powershell", "-NoProfile", "-File", str(R / "tools" / "medidor_audio.ps1"), "-ProcId", str(j.proc.pid),
                            "-Seconds", "150", "-Out", str(j.dest / "medidor_audio.txt")])
    try:
        _batalla(j, par)
        t = j.texto_log()
        m = re.search(r"dbz3 musica: combate: (.+)", t)
        j.info("pista: " + (m[1][:100] if m else "ninguna"))
        dormir(1)
    finally:
        med.wait(timeout=170)
        mods = j.dest / "mods"
        if par.get("tarjeta") == "1" and (mods / "t3_musica").is_dir():
            dst = Path(r"D:\_PARA_BORRAR_CLAUDE\verif") / ("t3_musica_" + datetime.now().strftime("%H%M%S"))
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.move(str(mods / "t3_musica"), str(dst))
    v = [float(x.split()[1]) for x in (j.dest / "medidor_audio.txt").read_text().splitlines() if len(x.split()) == 2]
    pico = max(v) if v else 0.0
    sonando = sum(1 for x in v if x > 0.001) * 0.25
    j.info(f"audio real (sesion de Windows del juego): pico {pico:.4f}, {sonando:.1f} s con sonido, {len(v)} muestras")
    if par.get("valor") == "original":
        if pico > 0.001:
            raise Fallo(f"el control (musica original = sin musica de combate) suena (pico {pico:.4f}): el medidor no distingue")
        return
    if not m:
        raise Fallo("el combate no arranco ninguna pista de musica")
    if pico < 0.005 or sonando < 2:
        raise Fallo(f"la musica no se oye (pico {pico:.4f}, {sonando:.1f} s con sonido)")


def _cfg_videos_hd(p):
    # Videos HD (src/video_hd.inl). video=opening|ending, hd=1|0, saltar=1 (A a los 8 s), e1=1 (fuerza Ending01), eu=1 (region EU)
    eu = p.get("eu") == "1"
    os.environ["DBZ3_TEST_CFG"] = ('audio_mute=false;dbz3_mute=false;dbz3_mute_unfocused=false;dbz3_master_volume=' + p.get("vol", "0.05") + ';'
                                   f'dbz3_videos_hd={"true" if p.get("hd", "1") == "1" else "false"}'
                                   + (';dbz3_region="eu"' if eu else "")
                                   + (f';dbz3_gpu_backend="{p["gpu"]}"' if p.get("gpu") else ""))   # 1/11 Linux: gpu=vulkan reproduce el camino de Linux en Windows
    if eu:
        os.environ["DBZ3_TEST_PANTALLA_EU"] = "1"
    env = {"DBZ3_TEST_VIDEOHD_LOG": "1"} if p.get("sonda") == "1" else {}
    if p.get("video", "opening") == "ending":
        env["DBZ3_TEST_CREDITOS"] = "1"
    if p.get("e1") == "1":
        env["DBZ3_TEST_VIDEOHD_E1"] = "1"
    if p.get("sw") == "1":
        env["DBZ3_TEST_VIDEOHD_SW"] = "1"
    return env


def _prep_videos_hd(j, par, env):
    # enlaces (no copias) a los ficheros finales, como quedan tras la descarga del launcher
    if par.get("video", "opening") != "ending":
        par["sin_arranque"] = "1"
    dst = j.dest / "videos_hd"
    dst.mkdir(exist_ok=True)
    for f in Path(par.get("dir", r"D:\DBZ3HD\_archivo\videos_hd")).glob("*.mp4"):
        if (dst / f.name).exists():
            (dst / f.name).unlink()   # solo es un enlace
        os.link(f, dst / f.name)


def _videos_hd(j, par):
    med = subprocess.Popen(["powershell", "-NoProfile", "-File", str(R / "tools" / "medidor_audio.ps1"), "-ProcId", str(j.proc.pid),
                            "-Seconds", str(par.get("seg_medidor", "290")), "-Out", str(j.dest / "medidor_audio.txt")])
    ending = par.get("video", "opening") == "ending"
    j.log(r"dbz3: video abierto: .*(?i:ending0)" if ending else r"dbz3: video abierto: .*(?i:opening)", 60 if ending else 120)
    t = time.time()
    hd = par.get("hd", "1") == "1"
    if hd and not par.get("falta") and not ending:
        j.log(r"dbz3 videos HD: \w+: texturas", 2)
    dormir(float(par.get("captura_en", "6")))
    j.captura("video_" + par.get("video", "opening"))
    if par.get("f1") == "1":                          # menu F1 abierto 5 s: el video sigue su reloj
        j.tecla("F1", 5000)
        j.captura("con_f1")
        j.tecla("F1", 1500)
        j.captura("sin_f1")
    if par.get("saltar") == "1":
        dormir(2)
        if not ending:
            j.tecla("Return", 1500)
            j.tecla("Space", 500)
    if ending:
        # Creditos: 231 s sin salto nativo (saltar=1 lo comprueba). Al acabar: "Save progress?". corto=1: basta el principio.
        fin = t + (float(par["corto"]) if par.get("corto") else 240)
        while time.time() < fin:
            if par.get("saltar") == "1":
                j.tecla("Return", 1500)
            else:
                time.sleep(2)
        if not par.get("corto"):
            dormir(10)
            j.captura("tras_video")
            j.tecla("S", 800)                         # No; la vuelta a la 6 solo existe viniendo de una historia
            j.tecla("Space", 8000)
    else:
        if par.get("saltar") != "1":
            dormir(max(0, 100 - (time.time() - t)))   # el opening dura 94 s (pantalla 2); despues, el titulo
        j.esperar_pantalla([4, 5], 15)
        j.arrancar(60)
    j.info(f"vuelve al menu a los {time.time() - t:.0f} s")
    dormir(2)
    j.captura("vuelta")
    try:
        med.terminate()
    except OSError:
        pass
    v = [float(x.split()[1]) for x in (j.dest / "medidor_audio.txt").read_text().splitlines() if len(x.split()) == 2] if (j.dest / "medidor_audio.txt").exists() else []
    j.info(f"audio real (sesion de Windows): pico {max(v) if v else 0:.4f}, {sum(1 for x in v if x > 0.001) * 0.25:.1f} s con sonido, {len(v)} muestras")
    for l in j.texto_log().splitlines():
        if "videos HD" in l:
            j.info(l[l.find("videos HD"):][:230])


def _cfg_videos_descarga(p):
    os.environ["DBZ3_TEST_CFG"] = ('dbz3_skip_launcher=false' if p.get("real") else   # real=1: lista de GitHub (compfin 31/10)
                                   f'dbz3_skip_launcher=false;dbz3_videos_hd_url="http://127.0.0.1:{p.get("puerto", "8765")}/videos_hd.toml"')
    return {"DBZ3_TEST_TAB": "5", "DBZ3_TEST_VIDEOSHD": "1"}


def _prep_videos_descarga(j, par, env):
    par["sin_arranque"] = "1"
    d = j.dest / "videos_hd"
    if d.exists():
        dst = Path(r"D:\_PARA_BORRAR_CLAUDE\videohd")
        dst.mkdir(parents=True, exist_ok=True)
        shutil.move(str(d), str(dst / ("videos_hd_" + datetime.now().strftime("%H%M%S"))))
    if par.get("trozo"):   # descarga a medias de antes: tiene que seguir por ahi
        d.mkdir()
        with open(Path(par["fuente"]) / "opening.mp4", "rb") as f, open(d / "opening.mp4.parte", "wb") as o:
            o.write(f.read(int(par["trozo"])))


def _videos_descarga(j, par):
    # La tarjeta contra tools/videos_hd.py servidor: descarga (con corte si el servidor corta), huella, captura, desinstalar.
    j.log(r"dbz3 videos HD: instalar -> ", int(par.get("seg", "600")))
    m = re.findall(r"dbz3 videos HD: instalar -> (.*)", j.texto_log())
    j.info("resultado: " + m[-1])
    dormir(1)
    j.captura("tarjeta_instalado")
    for f in (j.dest / "videos_hd").iterdir():
        j.info(f"{f.name}: {f.stat().st_size} B")
    if m[-1].strip() == "ok":
        (j.dest / "dbz3_videos_hd.req").write_text("1", encoding="ascii")
        j.log(r"dbz3 videos HD: apartados a mods_respaldo \(ok\)", 20)
        dormir(1)
        j.captura("tarjeta_desinstalado")


def _cfg_nova_tarjeta(p):
    os.environ["DBZ3_TEST_CFG"] = "dbz3_skip_launcher=false"
    e = {"DBZ3_TEST_TAB": "5"}
    if p.get("receta"):
        e["DBZ3_TEST_RECETA"] = p["receta"]
    if p.get("isos"):
        e["DBZ3_PS2_GAMES"] = p["isos"]
    return e


def _prep_nova_tarjeta(j, par, env):
    par["sin_arranque"] = "1"


def _nova_tarjeta(j, par):
    # La tarjeta "Con tu copia" de Nova's Mods: filas, ISO que falta (--par isos=carpeta vacia) y "Crear" (--par receta=id).
    j.log(r"dbz3 recetas: nova_cellin", 90)
    dormir(1)
    j.captura("tarjeta")
    for l in sorted(set(x[x.find("dbz3 recetas"):] for x in j.texto_log().splitlines() if "dbz3 recetas" in x)):
        j.info(l[:160])
    if par.get("receta"):
        j.log(r"dbz3 recetas: fin -> ", int(par.get("seg", "400")))
        dormir(1)
        j.captura("tarjeta_creado")
        j.info([x[x.find("fin ->"):] for x in j.texto_log().splitlines() if "dbz3 recetas: fin" in x][-1][:200])


def _cfg_save100(p):
    os.environ["DBZ3_TEST_CFG"] = 'dbz3_skip_launcher=false;dbz3_first_steps_seen=true;dbz3_language=1;dbz3_news_seen="1.5.6";dbz3_region="%s"' % p.get("region", "us")
    if p.get("retomar") == "1":
        os.environ["DBZ3_TEST_CFG"] = os.environ["DBZ3_TEST_CFG"].replace("dbz3_skip_launcher=false", "dbz3_skip_launcher=true")
    if p.get("region") == "eu":
        os.environ["DBZ3_TEST_PANTALLA_EU"] = "1"
    else:
        os.environ.pop("DBZ3_TEST_PANTALLA_EU", None)
    return {"DBZ3_TEST_SAVE100_UI": "1"}


def _save100_hashes(root):
    return {str(f.relative_to(root)): hashlib.sha256(f.read_bytes()).hexdigest()
            for f in root.rglob("*") if f.is_file() and "cache" not in f.relative_to(root).parts}


def _prep_save100(j, p, env):
    p["sin_arranque"] = "1"
    pending = j.dest / "dbz3_save100_input.req"
    if pending.exists():
        shutil.move(str(pending), str(j.run / "input_pendiente_anterior.req"))
    if p.get("region") == "eu":
        # El arnes general fija --game_directory a la raiz US. Para EU hay que
        # cargar tambien su XEX, no solo remapear los AFS mediante dbz3_region.
        xex = j.dest / "default.xex"
        if hashlib.md5(xex.read_bytes()).hexdigest().upper() != "C37EB979B762DA0AB5B8C9BA8037CE4E":
            raise Fallo("la copia fija EU no contiene el ejecutable EU esperado")
        j.game_root = j.dest
        os.environ["DBZ3_TEST_CFG"] += ';dbz3_game_dir="%s"' % j.dest.as_posix()
        escribir_toml(j.dest / "dbz3_user.toml")
    if p.get("retomar") == "1":
        return  # continuar la partida ya desbloqueada, sin repetir las operaciones aprobadas
    cargar_instantanea(j.dest.name, "freezer_cap2" if p.get("estado") == "avanzada" else "perfil_nuevo")
    root = j.dest / "user_data" / "dbz3"
    # La vacia es ausencia real, no una partida nueva ya guardada.
    if p.get("estado") != "avanzada":
        for profile in root.iterdir():
            if re.fullmatch(r"[0-9A-Fa-f]{16}", profile.name):
                shutil.move(str(profile), str(j.run / ("perfil_antes_" + profile.name)))
    else:
        fixture = INST / "s8A_h1_fichas" / "user_data" / "dbz3"
        for name in ("cac.toml", "hub_heroe.toml", "rpg.toml", "hub_modos.toml", "combates.csv"):
            shutil.copy2(fixture / name, root / name)
    j.save100_before = _save100_hashes(root)
    shutil.copytree(R / "out" / "build" / "win-amd64-release" / "mods_nativos" / "partida_100",
                    j.dest / "mods_nativos" / "partida_100", dirs_exist_ok=True)
    shutil.copy2(R / "res" / "ingame_ui" / "i18n_modos.toml", j.dest / "ingame_ui" / "i18n_modos.toml")


def _save100_click(j, name):
    rx = r"save_100 widget " + name + r" at (\d+),(\d+)"
    j.log(rx, 20)
    x, y = map(int, re.findall(rx, j.texto_log())[-1])
    # Input de raton por la cola real de ImGui, sin cursor global ni conversion DPI.
    # No invoca aplicar/restaurar: exige pulsar cada boton y su confirmacion.
    request = j.dest / "dbz3_save100_input.req"
    if request.exists():
        raise Fallo("la interfaz no consumio el clic anterior")
    request.write_text(f"{x} {y}", encoding="ascii")
    time.sleep(0.5)


def _save100(j, p):
    root = j.dest / "user_data" / "dbz3"
    if p.get("retomar") == "1":
        j.arrancar(120)
        if p.get("solo_seguridad") == "1":
            return _save100_guard(j, p)
        return _save100_en_juego(j, p)
    j.log(r"dbz3: launcher shown", 90)
    time.sleep(2)
    # La salida visual es parte de la prueba; todas las capturas a media escala.
    j.tecla_real("Escape")  # descarta Novedades/Primeros pasos si la version cambio
    _tactics_reducir(j, "launcher_boton")
    _save100_click(j, "open")
    time.sleep(0.5)
    _tactics_reducir(j, "confirmacion")
    # Cancelar no puede escribir nada.
    _save100_click(j, "close")
    now = _save100_hashes(root)
    for path, digest in j.save100_before.items():
        if now.get(path) != digest:
            raise Fallo("cancelar modifico " + path)
    _save100_click(j, "open")
    _save100_click(j, "apply")
    j.log(r"save_100 applied:", 20)
    backups = sorted((root / "respaldos_partida").glob("v2_*"))
    backup = backups[-1]
    before = j.save100_before
    native = lambda s: bool(re.fullmatch(r"[0-9a-fA-F]{16}/4E4D0856/(00000001/DBZ3/data.bin|Headers/00000001/DBZ3.header)", s.replace("\\", "/")))
    changed = _save100_hashes(root)
    for path, digest in before.items():
        if not native(path) and changed.get(path) != digest:
            raise Fallo("desbloqueo modifico progreso propio: " + path)
        if native(path) and hashlib.sha256((backup / path).read_bytes()).hexdigest() != digest:
            raise Fallo("respaldo distinto del original: " + path)
    _tactics_reducir(j, "desbloqueado")
    # Restaurar tiene otra confirmacion y devuelve byte a byte el estado previo,
    # incluso la ausencia de partida. Se conserva tambien la partida sustituida.
    _save100_click(j, "restore")
    _save100_click(j, "confirm_restore")
    j.log(r"save_100 restored:", 20)
    restored = _save100_hashes(root)
    originals = {s: h for s, h in before.items() if native(s)}
    actual = {s: h for s, h in restored.items() if native(s)}
    if originals != actual:
        raise Fallo("restauracion no devuelve los archivos nativos originales")
    for path, digest in before.items():
        if restored.get(path) != digest:
            raise Fallo("restauracion modifico " + path)
    _save100_click(j, "apply")
    if len(list((root / "respaldos_partida").glob("v2_*/applied"))) != 2:
        raise Fallo("segundo desbloqueo sin respaldo independiente")
    _save100_click(j, "close")
    _save100_click(j, "play")
    j.log(r"launcher Play pressed, starting game", 20)
    j.arrancar(120)
    _save100_en_juego(j, p)


def _save100_en_juego(j, p):
    root = j.dest / "user_data" / "dbz3"
    # Comprobacion del menu nativo (no parche de desbloqueo en memoria): Dragon Arena.
    base = PANTALLA_EU if p.get("region") == "eu" else PANTALLA
    arena = leer(j.h, base + DESPL + 169, 1)
    j.info("Dragon Arena (partida cargada): " + arena.hex())
    if arena != b"\x01":
        raise Fallo("Dragon Arena no esta disponible tras cargar la partida")
    _a_duelo(j)
    j.tecla("Space", 8000)  # el selector del Duelo conserva pantalla 14; el 7 es DU
    avail = leer(j.h, GBASE + DESPL + 0x8245F150, 39)
    (j.run / "disponibilidad.json").write_text(json.dumps({"region": p.get("region", "us"), "estado": p.get("estado", "vacia"), "arena": arena.hex(), "personajes": list(avail)}), encoding="utf-8")
    j.info("disponibilidad nativa en la rueda: " + avail.hex())
    # Tabla de disponibilidad nativa: 38 personajes y la casilla aleatoria final.
    # Cada byte es el numero de trajes habilitados, no un identificador de personaje.
    if len(avail) != 39 or any(n == 0 for n in avail[:38]):
        raise Fallo("hay personajes nativos bloqueados en la rueda: " + avail.hex())
    _tactics_reducir(j, "rueda_desbloqueada")
    if p.get("seguridad") == "1":
        _save100_guard(j, p)
    j.info("PASS: cancelar, desbloquear, respaldo, restaurar, ausencia/progreso y contenido nativo")


def _save100_guard(j, p):
    # Juego REAL abierto y otro launcher de la MISMA instalacion/partida.
    # Solo se cierra el proceso secundario que crea esta prueba.
    child = Juego(j.dest.name, j.nombre + "_bloqueo")
    child.game_root = getattr(j, "game_root", R)
    previous_logs = set(j._logs())
    child.texto_log = lambda: "\n".join(Path(f).read_text(encoding="utf-8", errors="replace")
                                        for f in child._logs() if f not in previous_logs)
    cfg = os.environ.get("DBZ3_TEST_CFG", "")
    try:
        os.environ["DBZ3_TEST_CFG"] = cfg.replace("dbz3_skip_launcher=true", "dbz3_skip_launcher=false")
        escribir_toml(j.dest / "dbz3_user.toml")
    finally:
        os.environ["DBZ3_TEST_CFG"] = cfg
    try:
        child.lanzar({"DBZ3_TEST_SAVE100_UI": "1"})  # respeta la cola y ocupa su propia plaza
        child.log(r"launcher shown", 90)
        time.sleep(2)
        _save100_click(child, "open")
        root = j.dest / "user_data" / "dbz3"
        disk_before = _save100_hashes(root)
        _save100_click(child, "apply")
        child.log(r"save_100 blocked:", 20)
        _save100_click(child, "restore")
        _save100_click(child, "confirm_restore")
        if child.texto_log().count("save_100 blocked:") != 2:
            raise Fallo("aplicar/restaurar no se han rechazado ambos con juego abierto")
        if _save100_hashes(root) != disk_before:
            raise Fallo("otra instancia con juego abierto modifico la partida")
        j.info("PASS: aplicar y restaurar rechazados con el juego abierto; hashes identicos")
    finally:
        (j.run / "bloqueo_instancia.log").write_text(child.texto_log(), encoding="utf-8")
        child.cerrar()
        _TL.j = j


ESCENARIOS["save100"] = ("solUNLOCK: launcher real, partida vacia/avanzada US/EU, respaldo y restauracion; seguridad=1 prueba juego abierto", _cfg_save100, _save100, _prep_save100)


def _cfg_save100_coleccion(p):
    p["sin_arranque"] = "1"
    p["region"] = "us"
    p.pop("retomar", None)
    return _cfg_save100(p)


def _save100_coleccion(j, p):
    from cac_heroe.save100_coleccion import verificar

    root = j.dest / "user_data" / "dbz3"
    col = root / "coleccion.toml"
    bak = root / "coleccion.toml.bak"
    for f in (col, bak, root / "coleccion.toml.bak.tmp", root / "respaldos_partida",
              j.dest / "dbz3_save100_input.req"):
        if f.exists():
            shutil.move(str(f), str(j.run / ("apartado_" + f.name)))
    fixture = (b'# fixture AP_NHER3\r\ntodo = false\r\n'
               b'vistos = [\r\n    "r_h25", # comentario\r\n    "id\\\"con\\\\barra",\r\n]\r\n'
               b'conseguidos = [\r\n    "r_t0_death_beam",\r\n]\r\nfinales = ["torneo"]\r\n'
               b'[extra]\r\nversion = 3\r\nactivo = false\r\n')
    original = j.run / "coleccion_antes.toml"
    original.write_bytes(fixture)
    col.write_bytes(fixture)
    personal = {s: h for s, h in _save100_hashes(root).items()
                if Path(s).parts[0] in ("cac.toml", "hub_heroe.toml", "rpg.toml", "hub_modos.toml", "heroe")}

    j.log(r"dbz3: launcher shown", 90)
    time.sleep(2)
    j.tecla_real("Escape")
    _save100_click(j, "open")

    def aplicar(aviso):
        inicio = len(j.texto_log())
        _save100_click(j, "apply")
        limite = time.monotonic() + 20
        while time.monotonic() < limite:
            nuevo = j.texto_log()[inicio:]
            if "save_100 applied:" in nuevo:
                if ("save_100: coleccion.toml no se pudo actualizar" in nuevo) != aviso:
                    raise Fallo("aviso de Coleccion inesperado o ausente")
                return
            time.sleep(0.1)
        raise Fallo("el lanzador no confirmó Desbloquear todo")

    aplicar(aviso=False)
    shutil.copy2(col, j.run / "coleccion_despues.toml")
    shutil.copy2(bak, j.run / "coleccion.toml.bak")
    verificar(original, col, bak)
    _tactics_reducir(j, "coleccion_desbloqueada")

    roto = b'vistos = ["sin cerrar\n'
    col.write_bytes(roto)
    aplicar(aviso=True)
    if col.read_bytes() != roto or bak.read_bytes() != fixture:
        raise Fallo("se alteró la Colección ilegible o su respaldo anterior")
    (j.run / "coleccion_corrupta.toml").write_bytes(col.read_bytes())

    col.write_bytes(fixture)
    (root / "coleccion.toml.bak.tmp").mkdir()
    aplicar(aviso=True)
    if col.read_bytes() != fixture or bak.read_bytes() != fixture:
        raise Fallo("se alteró la Colección al bloquear la escritura del respaldo")
    (j.run / "coleccion_bloqueada.toml").write_bytes(col.read_bytes())
    final = {s: h for s, h in _save100_hashes(root).items() if s in personal}
    if final != personal:
        raise Fallo("Save100 modificó progreso propio")
    j.info("PASS: TOML multilinea y .bak; TOML invalido y escritura bloqueada conservados; fichas intactas")


ESCENARIOS["save100_coleccion"] = ("AP_NHER3: preservar la Colección del Héroe al desbloquear todo (solo lanzador US)",
                                  _cfg_save100_coleccion, _save100_coleccion)

from pruebas_save100_fallos import registrar as _registrar_save100_fallos
_registrar_save100_fallos(globals())


def _cfg_launcher_novedades(p):
    os.environ["DBZ3_TEST_CFG"] = "dbz3_skip_launcher=false"
    return {"DBZ3_TEST_NEWS": "1"}


def _launcher_novedades(j, par):
    # 1/11: el launcher con la ventana de Novedades abierta sola (version en la cabecera y texto que cabe), y sin ella.
    j.log(r"dbz3: launcher shown", 120)
    dormir(3)
    j.captura("novedades")
    j.tecla_real("Escape")
    dormir(1)
    j.captura("launcher")


def _cfg_launcher_xv2(p):
    missing = p.get("missing") == "1"
    manual = p.get("manual_missing") == "1"
    cfg = ('dbz3_skip_launcher=false;dbz3_first_steps_seen=true;dbz3_news_seen="1.5.6.2";'
           'dbz3_cac_xv2=false;dbz3_xv2_dir=%s;dbz3_language=%s;dbz3_ui_language=%s' % (
               json.dumps("D:/XV2_carpeta_que_no_existe_R17" if manual else ""),
               "1" if p.get("lang") == "9" else p.get("lang", "5"),
               '"pt"' if p.get("lang") == "9" else '""'))
    return {"DBZ3_TEST_CFG": cfg, "DBZ3_TEST_TAB": "9", "DBZ3_TEST_XV2_UI": "1",
            "DBZ3_XENO2_CPK": "D:/XV2_no_existe_R17/cpk/data.cpk" if missing else ""}


def _prep_launcher_xv2(j, p, env):
    p["sin_arranque"] = "1"
    # Solo el bloque nuevo: todas sus claves deben tener IT/DE/FR/PT/JA propios.
    from test_i18n import args as i18n_args
    cpp = (R / "src/launcher/i18n.cpp").read_text(encoding="utf-8-sig")
    table = cpp.split("kXv2[] = {", 1)[1].split("\n};", 1)[0]
    rows = [i18n_args(table, m.end() - 1, 6) for m in re.finditer(r'\{\s*"', table)]
    if len(rows) != 21 or not all(row and all(row) for row in rows):
        raise Fallo("faltan traducciones en la seccion XV2")
    keys = {row[0] for row in rows}
    ui = (R / "src/launcher/launcher_state.cpp").read_text(encoding="utf-8-sig").split("void LauncherDialog::DrawXv2()", 1)[1].split("void LauncherDialog::DrawNewCharactersTab()", 1)[0]
    for match in re.finditer(r"i18n::T\(", ui):
        pair = i18n_args(ui, match.end(), 2)
        if pair and pair[0] not in keys:
            raise Fallo("texto XV2 sin traduccion: " + pair[0])
    j.info("PASS XV2 idiomas: 21 textos completos ES/EN/IT/DE/FR/PT/JA")
    req = j.dest / "dbz3_xv2_ui.req"
    if req.exists():
        shutil.move(str(req), str(j.run / "peticion_anterior.req"))


def _launcher_xv2(j, p):
    missing = p.get("missing") == "1" or p.get("manual_missing") == "1"
    j.log(r"dbz3 xv2 UI: found=" + ("false" if missing else "true") + r" enabled=false", 120)

    def shot(name):
        src = j.captura(name)
        with Image.open(src) as im:
            im.resize((im.width // 2, im.height // 2), Image.Resampling.LANCZOS).save(j.run / (name + "_05.png"))

    def action(text):
        marker = "dbz3 xv2 UI: action " + text
        before = j.texto_log().count(marker)
        (j.dest / "dbz3_xv2_ui.req").write_text(text + "\n", encoding="utf-8")
        until = time.monotonic() + 25
        while j.texto_log().count(marker) <= before:
            if time.monotonic() >= until or not j.vivo():
                raise Fallo("XV2 no respondio a " + text)
            time.sleep(0.1)
        j.info("accion confirmada: " + text)

    dormir(1)
    shot("xv2_estado")
    if missing:
        action("on")
        if "found=false enabled=true" in j.texto_log():
            raise Fallo("XV2 se activo sin instalacion")
        action("prepare")
        if "prepare started" in j.texto_log():
            raise Fallo("la preparacion se inicio sin XV2")
        action("refresh")
        shot("xv2_ausente_bloqueado")
        j.info("PASS XV2 ausente: activacion y preparacion bloqueadas, sin caer en otra instalacion")
        return
    found = re.findall(r"dbz3 xv2 UI: found=true enabled=false cpk=(.*?) version=(.*)", j.texto_log())
    if not found or not Path(found[-1][0]).is_file():
        raise Fallo("el detector no entrego un CPK real")
    cpk = Path(found[-1][0])
    source_before = (cpk.stat().st_size, cpk.stat().st_mtime_ns)
    action("folder=D:/XV2_carpeta_que_no_existe_R17")
    shot("xv2_carpeta_rechazada")
    root = cpk.parent.parent if cpk.parent.name.lower() == "cpk" else cpk.parent
    action("folder=" + root.as_posix())
    saved = tomllib.loads((j.dest / "dbz3_user.toml").read_text(encoding="utf-8"))
    if saved.get("dbz3_xv2_dir") != root.as_posix():
        raise Fallo("la carpeta elegida no se ha guardado")
    action("refresh")
    action("auto")
    if p.get("prepare", "1") == "1":
        action("prepare")
        shot("xv2_progreso")
        j.log(r"dbz3 xv2 UI: prepare ok", 180)
        catalog = j.dest / "res" / "datos" / "xv2_cac.toml"
        data = tomllib.loads(catalog.read_text(encoding="utf-8"))
        if not all(data.get("raza", {}).get(r, {}).get("parte") for r in ("HUM", "HUF", "NMC", "FRI", "MAM", "MAF")):
            raise Fallo("catalogo XV2 incompleto")
        shot("xv2_preparado")
    action("on")
    j.log(r"dbz3 xv2 UI: found=true enabled=true", 15)
    shot("xv2_activado")
    action("off")
    config = tomllib.loads((j.dest / "dbz3_user.toml").read_text(encoding="utf-8"))
    if config.get("dbz3_cac_xv2", False):
        raise Fallo("el interruptor XV2 no se guardo apagado")
    if source_before != (cpk.stat().st_size, cpk.stat().st_mtime_ns):
        raise Fallo("se ha modificado el CPK de XV2")
    if p.get("bad_cpk") == "1":
        broken = j.run / "XV2 prueba dañada" / "cpk"
        broken.mkdir(parents=True)
        (broken / "data.cpk").write_bytes(b"CPK no valido para probar el error del lector\n")
        action("folder=" + broken.parent.as_posix())
        action("prepare")
        j.log(r"dbz3 xv2 UI: prepare failed", 90)
        shot("xv2_error_lector")
        action("auto")
        j.info("PASS XV2 error de lectura: aviso al jugador, interfaz responde y recupera autodeteccion")
    j.info("PASS XV2 presente: CPK real, selector y carpeta guardada, ON/OFF guardado y fuente intacta" +
           (", preparacion y seis razas" if p.get("prepare", "1") == "1" else ""))


ESCENARIOS["launcher_xv2"] = ("R17: XV2 en launcher, preparacion y ON/OFF (--par missing=1|manual_missing=1 lang=1..6|9)",
                              _cfg_launcher_xv2, _launcher_xv2, _prep_launcher_xv2)


ESCENARIOS["nova_tarjeta"] = ("31/10: tarjeta de recetas de Nova's Mods (--par isos=carpeta receta=id)", _cfg_nova_tarjeta, _nova_tarjeta, _prep_nova_tarjeta)
ESCENARIOS["launcher_novedades"] = ("1/11: launcher con la ventana de Novedades y sin ella (capturas)", _cfg_launcher_novedades, _launcher_novedades, _prep_nova_tarjeta)
ESCENARIOS["videos_hd_descarga"] = ("31/10: tarjeta de videos HD contra un servidor local (tools/videos_hd.py servidor; --par trozo=N fuente=carpeta)",
                                    _cfg_videos_descarga, _videos_descarga, _prep_videos_descarga)
ESCENARIOS["videos_hd"] = ("31/10: opening y creditos con los videos HD (--par video=opening|ending hd=1|0 saltar=1 e1=1 eu=1 dir=carpeta)",
                           _cfg_videos_hd, _videos_hd, _prep_videos_hd)
ESCENARIOS["musica_oir"] = ("30/10: la musica de combate SE OYE: pico real de audio de Windows del juego (--par valor=fija:t3:5|original tarjeta=1)",
                            _cfg_musica_oir, _musica_oir, _prep_musica_oir)


def _menu_rapido(j, par):
    # X1: abre los ajustes rapidos con el mando (Back + Start = Tab + Return del teclado virtual) y captura la seccion
    # SONIDO Y MANDO (LB/RB cambian de seccion: Q / E no, son los gatillos; se avanza con la tecla `seccion`).
    dormir(2)
    j.tecla("Tab+Return", 400)
    dormir(1)
    j.captura("a_menu_rapido")
    for i in range(int(par.get("secciones", "3"))):
        j.tecla(par.get("seccion", "3"), 600)
    dormir(1)
    j.captura("b_seccion")


ESCENARIOS["menu_rapido"] = ("X1: abre el menu rapido (Back+Start) y captura (--par secciones=N seccion=<tecla LB/RB>)",
                             lambda p: {"DBZ3_PS2_GAMES": str(BASE / "ps2_games")}, _menu_rapido)


def _heroe_a_creacion(j):
    dormir(2.5)
    j.tecla("W", 1200)
    j.tecla("Space", 3500)                              # HUB
    for _ in range(5):                                  # tagteam .. kumite
        j.tecla("S", 450)
    j.tecla("Space", 2500)                              # selector de retos
    for _ in range(3):                                  # kumite .. modo heroe
        j.tecla("S", 700)
    j.tecla("Space", 2500)                              # pantalla de creacion


def _heroe_tecnicas(j, par):
    # C2 / Luna 13: desde Apariencia, RB abre la pestana Combate y abajo selecciona Moveset (fila 4).
    # DBZ3_TEST_HEROE_TEC=1 abre la pestaña Tecnicas al entrar a Movesets. Equipar 2 cartas y volver.
    _heroe_a_creacion(j)
    j.captura("a_creacion")
    j.tecla("3", 600)                                   # RB: Apariencia -> Combate
    j.tecla("S", 600)                                   # Combat: Estilo -> Moveset
    j.tecla_hasta_log("Space", r"heroe: pantalla de movesets abierta", 3, 5)
    # Las cartas se cachean en la copia; una segunda pasada puede encontrar listo.txt ya creado
    # y no volver a escribir el mensaje de log. Esperar el artefacto o la generación de esta sesión.
    cartas_listo = j.dest / "ingame_ui" / "heroe_tecnicas" / "listo.txt"
    fin_cartas = time.time() + 30
    while not cartas_listo.is_file() and not re.search(r"heroe: vista previa cartas generada", j.texto_log()):
        if time.time() >= fin_cartas:
            raise Fallo("la generación de las cartas de técnicas no terminó")
        time.sleep(0.1)
    dormir(0.5)
    j.captura("b_tecnicas")


def _heroe_moveset(j, par):
    # DS144: Heroe > Combate > Estilo (A) -> pestana Estilo > A: elige uno de los estilos desbloqueados.
    # Con DBZ3_TEST_HEROE_TODO=1 hay varios; la prueba navega al siguiente y comprueba el log de la eleccion
    # (rpg.cpp Guardar lo escribe en la ficha al confirmar).
    _heroe_a_creacion(j)
    j.captura("a_creacion")
    j.tecla("3", 600)                                   # RB: Apariencia -> Combate (cursor en Estilo)
    j.tecla_hasta_log("Space", r"heroe: pantalla de movesets abierta", 3, 5)   # A en Estilo abre la lista
    j.captura("b_estilos")
    j.tecla("D", 600)                                   # siguiente estilo (con DBZ3_TEST_HEROE_TODO hay varios)
    j.tecla("Space", 800)                               # A: elige el estilo resaltado
    j.log(r"heroe: estilo \d+ \(.+\) elegido en la lista", 20)
    j.captura("c_estilo_elegido")


def _du_mapa(j, par):
    # C2: Dragon Universe hasta el mapa (pantalla 8) y captura. Con --instantanea freezer_cap2 (el SMOKE la usa).
    _du_continuar(j, dict(par, iter="0"))
    dormir(1.5)
    j.captura("mapa")


ESCENARIOS["heroe_tecnicas"] = ("C2: Heroe > Movesets > Tecnicas: equipa 2 cartas y el combate las usa",
                                lambda p: {"DBZ3_TEST_HEROE_TEC": "1", "DBZ3_TEST_RINGOUT": "1"}, _heroe_tecnicas)
ESCENARIOS["heroe_moveset"] = ("DS144: Heroe > Moveset > pestana Estilo: lista los estilos y elige uno para el combate siguiente",
                               lambda p: {"DBZ3_TEST_HEROE_TODO": "1"}, _heroe_moveset)
ESCENARIOS["du_mapa"] = ("C2: DU > Continuar hasta el mapa (pantalla 8) y captura (--instantanea freezer_cap2)",
                         lambda p: {}, _du_mapa)


def _dsl_bloques(pasos, nombre="escenario"):
    """RESTO-04: arbol de pasos. 'repetir N', 'hasta_log REGEX SEG [VECES]' y 'hasta_pantalla N[,M] SEG' abren un
    bloque que cierra 'fin'. Devuelve [(verbo, args, hijos|None)] y valida verbos, numeros y fin sobrantes/faltantes."""
    raiz, pila = [], []
    for n_paso, p in enumerate(pasos, 1):
        try:
            v, *a = shlex.split(p)
        except ValueError as e:
            raise SystemExit(f"paso mal escrito en {nombre}: {p!r} ({e})")
        if v not in VERBOS:
            raise SystemExit(f"paso desconocido en {nombre}: {p!r}")
        destino = pila[-1][2] if pila else raiz
        if v == "fin":
            if not pila:   # INFRA-22: mensaje claro (antes solo "'fin' sin bloque abierto")
                raise SystemExit(f"sobra un 'fin' en {nombre} (paso {n_paso}): cada 'fin' cierra un "
                                 f"repetir/hasta_log/hasta_pantalla abierto antes y aqui no queda ninguno")
            pila.pop()
            continue
        try:
            if v == "repetir":
                int(a[0])
            elif v == "captura" and len(a) != 1 and (len(a) != 2 or a[1] != "0.5"):
                raise ValueError("captura NOMBRE [0.5]")
            elif v == "esperar" and not a[0].isdigit():   # INFRA-22: 'esperar 0.3' daba "invalid literal for int()"
                raise ValueError(f"'esperar' va en MILISEGUNDOS enteros (esperar 300 = 0,3 s), no '{a[0]}'")
            elif v == "hasta_log":
                re.compile(a[0]); float(a[1]); int(a[2]) if len(a) > 2 else 1
            elif v == "hasta_pantalla":
                [int(x) for x in a[0].split(",")]; float(a[1])
            elif v == "colocar":
                [float(x) for x in a[0].split(",") + a[1].split(",")]
                if len(a[0].split(",")) != 3 or len(a[1].split(",")) != 3:
                    raise ValueError("hacen falta x,y,z de los dos luchadores")
            elif v == "clip":
                float(a[1])
            elif v == "fijar":
                if len([float(x) for x in a[0].split(",")]) != 3 or len(a) < 2:
                    raise ValueError("fijar x,y,z TECLAS[:ms] [espera]")
        except (IndexError, ValueError, re.error) as e:
            raise SystemExit(f"argumentos mal en {nombre}: {p!r} ({e or 'faltan'})")
        nodo = (v, a, [] if v in BLOQUES_DSL else None)
        destino.append(nodo)
        if v in BLOQUES_DSL:
            pila.append(nodo)
    if pila:
        raise SystemExit(f"falta 'fin' para '{pila[-1][0]} {' '.join(pila[-1][1])}' en {nombre}")
    return raiz


def _dsl_condicion(j, v, a):
    if v == "hasta_log":
        return len(re.findall(a[0], j.texto_log())) >= (int(a[2]) if len(a) > 2 else 1)
    return j.pantalla() in [int(x) for x in a[0].split(",")]


def _colocar(j, a):
    """RESTO-04: pone a los dos luchadores en x,y,z (mgr = *0x823D6CF4, actor X = mgr+2096+8240*lado: +48 y +64 la
    posicion, +6052 el giro 0..65535; como tools/solb2x_lanzamiento.py) mirandose. Solo en pelea."""
    pos = [tuple(float(x) for x in s.split(",")) for s in a[:2]]
    b = leer(j.h, GBASE + 0x823D6CF4, 4)
    mgr = int.from_bytes(b, "big") if b and len(b) == 4 else 0
    if not mgr:
        raise Fallo("colocar: no hay combate (mgr 0); pon antes 'esperar_pelea'")
    h = K32.OpenProcess(0x0438, False, j.proc.pid)       # QUERY | VM_READ | VM_WRITE | VM_OPERATION
    if not h:
        raise Fallo("no pude abrir la memoria del juego para colocar")
    try:
        for i, p in enumerate(pos):
            x = mgr + 2096 + 8240 * i
            dx, dz = pos[1 - i][0] - p[0], pos[1 - i][2] - p[2]
            for off, dato in ((48, struct.pack(">3f", *p)), (64, struct.pack(">3f", *p)),
                              (6052, struct.pack(">I", int(math.atan2(dx, dz) * 65536 / (2 * math.pi)) & 65535))):
                n = ctypes.c_size_t()
                if not K32.WriteProcessMemory(ctypes.c_void_p(h), ctypes.c_void_p(GBASE + DESPL + x + off), dato,
                                              len(dato), ctypes.byref(n)) or n.value != len(dato):
                    raise Fallo(f"colocar: no pude escribir el luchador {i + 1}")
    finally:
        K32.CloseHandle(ctypes.c_void_p(h))
    dormir(0.3)
    leidas = [struct.unpack(">3f", leer(j.h, GBASE + mgr + 2096 + 8240 * i + 64, 12) or bytes(12)) for i in (0, 1)]
    j.info("colocar: " + " ".join("(%.1f,%.1f,%.1f)" % q for q in leidas))


def _fijar(j, a):
    """POST2 (B2 Nieve giro): 'fijar x,y,z TECLAS[:ms] [espera]' pulsa TECLAS como 'tecla' y, mientras duran, reescribe
    cada 50 ms la posicion (+48 y +64) del atacante (lado 1) en x,y,z; el giro no se toca (es lo que se mide)."""
    import threading
    pos = struct.pack(">3f", *(float(x) for x in a[0].split(",")))
    b = leer(j.h, GBASE + 0x823D6CF4, 4)
    mgr = int.from_bytes(b, "big") if b and len(b) == 4 else 0
    if not mgr:
        raise Fallo("fijar: no hay combate (mgr 0); pon antes 'esperar_pelea'")
    h = K32.OpenProcess(0x0438, False, j.proc.pid)
    if not h:
        raise Fallo("no pude abrir la memoria del juego para fijar")
    parar, veces = threading.Event(), [0]

    def bucle():
        while not parar.is_set():
            for off in (48, 64):
                n = ctypes.c_size_t()
                K32.WriteProcessMemory(ctypes.c_void_p(h), ctypes.c_void_p(GBASE + DESPL + mgr + 2096 + off), pos, 12, ctypes.byref(n))
            veces[0] += 1
            parar.wait(0.05)
    hilo = threading.Thread(target=bucle, daemon=True)
    hilo.start()
    try:
        j.tecla(a[1].replace(":", " "), 0)
        t0 = time.time()   # el juego coge la tecla cuando suelta la anterior: desde ahi dura lo que se sostiene
        while (j.dest / "dbz3_input.req").exists() and time.time() - t0 < 30:
            time.sleep(0.02)
        m = re.search(r":(\d+)$", a[1])
        dormir((int(m.group(1)) if m else 150) / 1000)
    finally:
        parar.set()
        hilo.join(1)
        K32.CloseHandle(ctypes.c_void_p(h))
    j.info(f"fijar: atacante fijo en {a[0]} ({veces[0]} escrituras)")
    if len(a) > 2:
        dormir(int(a[2]) / 1000)


def _posiciones(j, ms):
    """ESC-JUGABLES 12/11: muestrea la posicion (+64) de los dos luchadores cada 100 ms durante `ms` y deja en el
    registro el radio maximo (xz), la y minima/maxima y la ultima posicion; para medir bordes y caidas sin capturas."""
    fin, r, ys, ult = time.time() + ms / 1000, [0.0, 0.0], [], [None, None]
    while time.time() < fin:
        b = leer(j.h, GBASE + 0x823D6CF4, 4)
        mgr = int.from_bytes(b, "big") if b and len(b) == 4 else 0
        for i in (0, 1):
            q = leer(j.h, GBASE + mgr + 2096 + 8240 * i + 64, 12) if mgr else None
            if q and len(q) == 12:
                x, y, z = struct.unpack(">3f", q)
                r[i] = max(r[i], math.hypot(x, z)); ys.append(y); ult[i] = (x, y, z)
        dormir(0.1)
    j.info("posiciones: rmax %.1f %.1f ymin %.1f ymax %.1f ultima %s" % (r[0], r[1], min(ys or [0]), max(ys or [0]),
           " ".join("(%.1f,%.1f,%.1f)" % u if u else "-" for u in ult)))


def ejecutar_dsl(j, pasos):
    _dsl_ejecutar(j, pasos if pasos and isinstance(pasos[0], tuple) else _dsl_bloques(pasos))


def _dsl_ejecutar(j, nodos):
    for v, a, hijos in nodos:
        if v == "repetir":
            for _ in range(int(a[0])):
                _dsl_ejecutar(j, hijos)
            continue
        if v in ("hasta_log", "hasta_pantalla"):
            # repite el bloque hasta que se cumpla; se mira antes de CADA paso del bloque (no pulsa de mas)
            fin = time.time() + float(a[1])
            vueltas = 0
            while not _dsl_condicion(j, v, a):
                for h in hijos:
                    if _dsl_condicion(j, v, a):
                        break
                    if time.time() > fin:
                        raise Fallo(f"{v} {a[0]!r}: no se cumplio en {a[1]} s ({vueltas} vueltas; pantalla {j.pantalla()})")
                    if not j.vivo():
                        raise Fallo("el juego se cerro")
                    _dsl_ejecutar(j, [h])
                vueltas += 1
                if not hijos:
                    if time.time() > fin:
                        raise Fallo(f"{v} {a[0]!r}: no se cumplio en {a[1]} s (pantalla {j.pantalla()})")
                    dormir(0.25)
            j.info(f"{v} ok: {a[0]} ({vueltas} vueltas)")
            continue
        if v == "colocar":
            _colocar(j, a)
        elif v == "posiciones":
            _posiciones(j, int(a[0]) if a else 1000)
        elif v == "fijar":
            _fijar(j, a)
        elif v == "clip":
            j.clip(a[0], float(a[1]))
        elif v == "ventana":                          # POST2/ULTRA: "ventana 1920x1080" cambia el area cliente en marcha
            w, hh = (int(x) for x in a[0].lower().split("x"))
            h = j.enfocar()
            rw, rc = _RECT(), _RECT()
            U32.GetWindowRect(h, ctypes.byref(rw))
            U32.GetClientRect(h, ctypes.byref(rc))
            bx, by = (rw.right - rw.left) - rc.right, (rw.bottom - rw.top) - rc.bottom
            U32.SetWindowPos(h, None, rw.left, rw.top, w + bx, hh + by, 0x0004 | 0x0010)   # NOZORDER|NOACTIVATE
            dormir(1.5)
            j.info(f"ventana {w}x{hh}")
        elif v == "tecla":
            j.tecla(a[0].replace(":", " "), int(a[1]) if len(a) > 1 else 600)
        elif v == "esperar":
            dormir(int(a[0]) / 1000)
        elif v == "esperar_pantalla":
            j.esperar_pantalla([int(x) for x in a[0].split(",")], int(a[1]) if len(a) > 1 else 60)
        elif v == "esperar_pelea":
            _esperar_pelea(j, int(a[0]) if a else 60)
        elif v == "captura":
            if len(a) == 1:
                j.captura(a[0])
            else:
                if Image is None:
                    raise Fallo("captura 0.5 requiere Pillow")
                out = j.captura(a[0])
                with Image.open(out) as im:
                    reducida = im.resize(tuple(max(1, n // 2) for n in im.size), Image.Resampling.LANCZOS)
                reducida.save(out)
        elif v == "instantanea":   # R23: copia la partida de AHORA (user_data) a _instantaneas/NOMBRE para reanudar con --instantanea
            dst = INST / a[0] / "user_data"
            if dst.exists():
                mover(dst, RESPALDO / f"{ts()}_instantanea_previa_{a[0]}")
            shutil.copytree(j.dest / "user_data", dst, ignore=shutil.ignore_patterns("cache"))   # la cache de shaders esta abierta
            j.info(f"instantanea {a[0]} guardada")
        elif v in ("dump", "write"):
            j.bloque(v)
        elif v == "log":
            j.log(a[0], int(a[1]) if len(a) > 1 else 20)
        elif v == "b2_f4":
            import sys
            from b2_f4_final import ejecutar
            ejecutar(sys.modules[__name__], j, int(a[0]))


def _leer_guion(ruta):
    """INFRA-22: lee un .toml de escenario. Acepta BOM (Bloc de notas / PowerShell 5.1 lo ponen) y da un error claro."""
    try:
        return tomllib.loads(Path(ruta).read_text(encoding="utf-8-sig"))   # utf-8-sig = utf-8 sin el BOM inicial
    except UnicodeDecodeError as e:
        raise SystemExit(f"{Path(ruta).name}: no esta en UTF-8 ({e.reason}, byte {e.start}); guardalo como UTF-8")
    except tomllib.TOMLDecodeError as e:
        raise SystemExit(f"{Path(ruta).name}: toml mal escrito: {e}")


def _motivo_obsoleto(d, nombre):
    if "obsoleto" not in d:
        return None
    motivo = d["obsoleto"]
    if not isinstance(motivo, str) or not motivo.strip() or len(motivo.splitlines()) != 1:
        raise SystemExit(f"{nombre}: 'obsoleto' requiere un motivo de una linea")
    return motivo.strip()


# INFRA-22: un .toml corre a turbo por defecto SOLO si no mide imagen, cuadros, memoria ni tiempos. Ante la duda, x1.
_MIDE_VERBOS = {"captura", "clip", "dump", "write", "colocar", "fijar", "b2_f4"}
_MIDE_RX = re.compile(r"SHOT|RAFAGA|FOTO|CAPTUR|CLIP|GRAB|FPS|PERF|TIEMPO|CRONO|MEM|CUADRO|FRAME|SELECTOR_ENTRADAS"
                      r"|B2_FOTOS|AUDIO|RB_|ONLINE", re.I)
TURBO_GUION = 2   # x2: margen frente a x4 (a x4 la rueda del select pierde teclas; X0h). DBZ3_PRUEBAS_TURBO_GUION=N


def _turbo_guion(d):
    """Turbo para un guion ya leido: (factor, motivo). factor 1 = x1. `turbo = false|N` en el guion manda."""
    t = d.get("turbo")
    if t is False or t == 0 or t == 1:
        return 1, "turbo = false en el guion"
    if isinstance(t, int) and not isinstance(t, bool) and t > 1:
        return min(t, 8), f"turbo = {t} en el guion"
    pasos = [p for p in d.get("pasos", []) if isinstance(p, str)]
    usa = sorted({p.split()[0] for p in pasos if p.split()} & _MIDE_VERBOS)
    if usa:
        return 1, f"mide imagen/memoria ({', '.join(usa)})"
    texto = " ".join(map(str, d.get("env", []))) + " " + str(d.get("escena", "")) + " " + str(d.get("descripcion", ""))
    m = _MIDE_RX.search(texto)
    if m:
        return 1, f"mide algo de imagen/tiempo/memoria ('{m.group(0)}' en env/escena/descripcion)"
    if d.get("escena"):
        return 1, "lleva 'escena' (ante la duda, x1)"
    try:
        n = int(os.environ.get("DBZ3_PRUEBAS_TURBO_GUION", TURBO_GUION))
    except ValueError:
        n = TURBO_GUION
    return (max(1, min(n, 8)), "solo registro/pantallas") if n > 1 else (1, "DBZ3_PRUEBAS_TURBO_GUION<=1")


def _parametros_iw_serie(d, par):
    extras = set(d) - {"escenario", "descripcion", "claves", "region", "seg"}
    if extras:
        raise Fallo(f"iw_serie: campos TOML no admitidos: {', '.join(sorted(extras))}")
    p = {k: d[k] for k in ("region", "claves", "seg") if k in d}
    p.update(par)
    _ajustes_iw_serie(p)
    return p


def _es_iw_serie(esc):
    if esc == "iw_serie":
        return True
    if str(esc).lower().endswith(".toml") and Path(esc).is_file():
        try:
            return _leer_guion(esc).get("escenario") == "iw_serie"
        except (OSError, SystemExit):
            pass  # el cargador normal conserva el diagnostico de guion invalido
    return False


def cargar_escenario(esc, par):
    """Devuelve (descripcion, funcion, env). Valida antes de tocar el juego."""
    if esc.lower().endswith(".toml"):
        ruta = Path(esc)
        if not ruta.exists():
            raise SystemExit(f"no existe el escenario {ruta}")
        d = _leer_guion(ruta)
        if motivo := _motivo_obsoleto(d, ruta.name):
            raise SystemExit(f"{ruta.name}: guion obsoleto: {motivo}")
        if d.get("escenario") == "iw_serie":
            p = _parametros_iw_serie(d, par)
            return (d.get("descripcion", ruta.name), lambda j, _: _iw_serie(j, p), _env_iw_serie(p),
                    lambda j, _, env: _prep_iw_serie(j, p, env))
        if d.get("escenario") == "fusion_ki":
            p = dict(d["caso"])
            _caso_fusion_ki(p)
            return d.get("descripcion", ruta.name), lambda j, _: _fusion_ki(j, p), dict(_kv(x) for x in d["env"]), None
        if d.get("escenario") in ESCENARIOS and "caso" in d:   # KIT2: .toml que lanza un escenario registrado con sus --par
            p = {**dict(d["caso"]), **par}
            desc, fn, env, prep = cargar_escenario(d["escenario"], p)
            env = {**env, **dict(_kv(x) for x in d.get("env", []))}   # el .toml puede anadir env (p. ej. DBZ3_TEST_FORMAS_FORCE)
            return desc, (lambda j, _: fn(j, p)), env, ((lambda j, _, e: prep(j, p, e)) if prep else None)
        pasos = d.get("pasos", [])
        if not pasos:
            raise SystemExit(f"{ruta.name} no tiene 'pasos'")
        if "turbo" in d and not isinstance(d["turbo"], (bool, int)):
            raise SystemExit(f"{ruta.name}: 'turbo' debe ser true/false o un numero (p. ej. turbo = false)")
        pasos = _dsl_bloques(pasos, ruta.name)          # valida verbos y bloques antes de tocar el juego
        env = dict(_kv(x) for x in d.get("env", []))
        escena = d.get("escena")
        if escena:
            env.update(resolver_escena(escena)[0])
        ejecutar = (lambda j, _p: ejecutar_dsl(j, pasos))
        if escena:
            def ejecutar_con_escena(j, _p):
                _escena(j, {"escena": escena})
                ejecutar_dsl(j, pasos)
            ejecutar = ejecutar_con_escena
        # 21/11: region = "eu" en el toml arranca el xex EU de la copia fija EU (eu_test2, s5_i1_eu), como _prep_save100
        prep = None
        if d.get("region") == "eu":
            def prep(j, _par, _env):
                if hashlib.md5((j.dest / "default.xex").read_bytes()).hexdigest().upper() != "C37EB979B762DA0AB5B8C9BA8037CE4E":
                    raise Fallo('region = "eu" necesita una copia fija EU (default.xex EU): eu_test2 o s5_i1_eu')
                j.game_root = j.dest
                os.environ["DBZ3_TEST_PANTALLA_EU"] = "1"   # el arnes lee la pantalla en las direcciones EU
                os.environ["DBZ3_TEST_CFG"] = os.environ.get("DBZ3_TEST_CFG", "") + ';dbz3_region="eu";dbz3_game_dir="%s"' % j.dest.as_posix()   # la copia necesita us/ y eu/ (enlaces a la raiz)
                escribir_toml(j.dest / "dbz3_user.toml")
        return d.get("descripcion", ruta.name), ejecutar, env, prep
    if esc == "cac_guardado":
        import pruebas_cac_guardado
        return pruebas_cac_guardado.escenario(sys.modules[__name__], par)
    if esc == "cac_vista_rafaga":
        import pruebas_cac_vista
        return pruebas_cac_vista.escenario(sys.modules[__name__], par)
    if esc not in ESCENARIOS:
        raise SystemExit(f"escenario desconocido '{esc}'. Opciones: {', '.join(ESCENARIOS)} o un .toml")
    item = ESCENARIOS[esc]
    desc, env_fn, fn = item[:3]
    if esc == "heroe_pieza":
        _heroe_pieza_valores(par)                        # valida antes de tocar la copia
    return desc, fn, env_fn(par), (item[3] if len(item) > 3 else None)


# T1B mejora 4: cada fallo se clasifica. herramienta = fallo del banco de pruebas (copia ocupada, sin plaza, ventana
# perdida, PC cargado): se repite UNA vez sola. medida = la prueba pide algo que ese escenario no tiene o no puede medir
# (7DF espera aros y el Radar no tiene). juego = lo demas (el juego murio, el log no trae lo esperado).
_RE_HERRAMIENTA = re.compile(
    r"copia .*(ocupada|tiene un juego abierto)|una hora esperando|plaza de juego|no existe (el exe|la copia)|no pude (leer|abrir) la memoria"
    r"|no encuentro la ventana|sin respuesta del juego|PermissionError|WinError|PINE|PCSX2|grabaci.n del original|HERRAMIENTA:"
    r"|no llego al menu principal en|arranque del host bloqueado", re.I)   # INFRA-02/R18: arranque lento (PC cargado, RTSS)
_RE_AROS = re.compile(r"aro \d+ cogido", re.I)


def clase_fallo(msg, escenario="", par=None):
    """'herramienta' | 'medida' | 'juego' para el texto de un fallo. Un PASS no se clasifica."""
    msg, par = str(msg or ""), par or {}
    if _RE_AROS.search(msg) and str(par.get("clave", "")).lower() == "0x7df":
        return "medida"                      # el Radar (0x7DF) no tiene aros: la espera generica no vale
    if re.search(r"giro NO comparable|dorado corto|no prueba nada", msg):
        return "medida"
    if re.search(r"access violation|murio", msg):
        return "juego"                       # un cuelgue real del juego nunca se reintenta como si fuera la herramienta
    return "herramienta" if _RE_HERRAMIENTA.search(msg) else "juego"


def veredicto(r, imprimir=True):
    """VEL-09: veredicto corto (<= 15 lineas) de una prueba: PASS/FAIL, la expectativa que fallo, <= 5 lineas del registro y las
    capturas. Se guarda en veredicto.txt de la carpeta de la prueba y se imprime al final."""
    run = Path(r["run"]) if r.get("run") else None
    lin = [f"VEREDICTO {'PASS' if r['ok'] else 'FAIL'} {r['nombre']}  {r.get('dur', 0):.0f} s"
           + (f"  [{r['clase']}]" if r.get("clase") else "")]
    if not r["ok"]:
        lin.append("fallo: " + str(r["msg"]).replace(chr(10), " ")[:300])
    elif r.get("msg"):
        lin.append("nota: " + str(r["msg"])[:200])
    if run and run.is_dir():
        try:
            log = (run / "dbz3.log").read_text(encoding="utf-8", errors="replace").splitlines()
        except OSError:
            log = []
        util = [x for x in log if "perf fps=" not in x and "audio pico=" not in x and x.strip()]
        for x in util[-5:]:
            lin.append("  | " + x[:160])
        shots = sorted(x.name for x in run.glob("*.png"))
        if shots:
            lin.append(f"capturas ({len(shots)}): " + ", ".join(shots[:4]) + (" ..." if len(shots) > 4 else "") + f"  en {run}")
        else:
            lin.append(f"carpeta: {run}")
    lin = lin[:15]
    if run and run.is_dir():
        try:
            (run / "veredicto.txt").write_text(chr(10).join(lin) + chr(10), encoding="utf-8")
        except OSError:
            pass
    if imprimir:
        print(chr(10).join(lin), flush=True)
    return lin


REINTENTOS = PRUEBAS / "_reintentos.jsonl"    # INFRA-02: un renglon por reintento, para contar intermitentes


def _anotar_reintento(nombre, msg1, run1, r=None):
    try:
        with REINTENTOS.open("a", encoding="utf-8") as f:
            f.write(json.dumps({"fecha": datetime.now().isoformat(timespec="seconds"), "nombre": nombre,
                                "fallo1": str(msg1)[:300], "run1": str(run1 or ""), "ok2": bool(r and r["ok"]),
                                "run2": str((r or {}).get("run") or "")}, ensure_ascii=False) + "\n")
    except OSError:
        pass


def _guion_preparar(copia, escenario):
    """MODOS-08: un guion .toml puede traer `apartar = ["user_data/dbz3/rpg.toml*", ...]` (rutas de la copia, con
    comodines) y `poner = ["docs/.../reto.toml -> user_data/dbz3/modos/torre.toml"]` (archivo del proyecto -> copia).
    Antes de abrir el juego aparta (mueve, no borra) esas rutas a <copia>/_apartado/<fecha>/antes y pone los archivos;
    _guion_restaurar deja la copia como estaba. Asi el guion empieza siempre sin partidas a medias y se puede repetir."""
    if not str(escenario).lower().endswith(".toml"):
        return None
    d = _leer_guion(escenario)
    poner = [(R / o.strip(), d_.strip()) for o, _, d_ in (str(x).partition("->") for x in d.get("poner", []))]
    rutas = [str(x) for x in d.get("apartar", [])] + [dest for _, dest in poner]
    if not rutas:
        return None
    for src, dest in poner:
        if not dest or not src.is_file():
            raise SystemExit(f"{Path(escenario).name}: poner: no existe {src} (formato: 'origen -> destino')")
    raiz = BASE / copia
    tmp = raiz / "_apartado" / datetime.now().strftime("%Y%m%d-%H%M%S")

    def mover(sub):                                    # las rutas (dentro de la copia) a tmp/<sub>, con su arbol
        hechos = []
        for rel in rutas:
            for p in sorted(raiz.glob(rel)):
                dst = tmp / sub / p.relative_to(raiz)
                dst.parent.mkdir(parents=True, exist_ok=True)
                shutil.move(str(p), str(dst))          # mismo disco: es un renombrado
                hechos.append((p, dst))
        return hechos

    antes = mover("antes")
    for src, dest in poner:
        (raiz / dest).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, raiz / dest)
    return mover, antes


def _guion_restaurar(estado):
    if not estado:
        return
    mover, antes = estado
    mover("despues")                                   # lo que dejo la prueba, guardado aparte (no se borra)
    for p, dst in antes:
        p.parent.mkdir(parents=True, exist_ok=True)
        shutil.move(str(dst), str(p))


_ESCENARIOS_FREEZER = ("du_continuar", "campana")
_INSTANTANEA_FREEZER = "freezer_cap2"


def correr(copia, escenario, env_extra=(), instantanea=None, par=None, forzar=False):
    """Una prueba; si falla por la HERRAMIENTA se repite una sola vez (resultado: clase, reintentado).
    DBZ3_PRUEBAS_REINTENTO=0 lo apaga. Cada reintento se anota en _pruebas/_reintentos.jsonl."""
    # La corrida suelta debe partir de la misma partida que todo, no del estado de la copia.
    if escenario in _ESCENARIOS_FREEZER and instantanea is None:
        instantanea = _INSTANTANEA_FREEZER
    serie = _es_iw_serie(escenario)
    forzar = forzar or serie  # VEL-07: una sola corrida nueva, sin repetir ni servir un PASS de cache
    reintentar = not serie and os.environ.get("DBZ3_PRUEBAS_REINTENTO", "1") != "0"
    previo = None                                    # (msg, run) del primer intento
    for intento in (1, 2):
        try:
            _TL.prev = {}
            t_ais = time.time()
            with copia_en_uso(BASE / copia):
                with AISL.aislar(BASE / copia, comprobar_libre) as estado:
                    _previo("aislar_s", time.time() - t_ais)
                    apartado = None
                    try:
                        t_gp = time.time()
                        apartado = _guion_preparar(copia, escenario)  # tambien dentro de la transaccion
                        _previo("guion_preparar_s", time.time() - t_gp)
                        r = _correr(copia, escenario, env_extra, instantanea, par, forzar)
                        if os.environ.get("DBZ3_PRUEBAS_GUARDAR_INST"): guardar_instantanea(copia, os.environ["DBZ3_PRUEBAS_GUARDAR_INST"])   # B2-05: la partida sigue en la prueba siguiente (--instantanea)
                    finally:
                        _guion_restaurar(apartado)
                # No publicar un PASS reutilizable hasta verificar la restauracion.
                Path(r["run"]).mkdir(parents=True, exist_ok=True)
                shutil.copy2(estado.carpeta / "restauracion.json", Path(r["run"]) / "aislamiento.json")
                pendiente_cache = r.pop("_cache_guardar", None)
                if pendiente_cache:
                    _guardar_cache(pendiente_cache[0], r, *pendiente_cache[1:])
        except (Exception, SystemExit) as e:
            if intento == 1 and reintentar and clase_fallo(e, escenario, par) == "herramienta":
                print(f"REINTENTO (1 vez, fallo de herramienta): {copia}/{Path(escenario).stem}: {e}", flush=True)
                previo = (str(e), None)
                continue
            if previo:
                _anotar_reintento(f"{copia}/{Path(escenario).stem}", *previo)
            raise
        r["clase"] = "" if r["ok"] else clase_fallo(r["msg"], escenario, par)
        r["reintentado"] = intento == 2
        if previo:
            r["run_previo"] = previo[1]
            if r["ok"]:
                r["msg"] = f"(reintento; 1er fallo: {previo[0][:80]})"
            _anotar_reintento(r["nombre"], *previo, r)
        if r["ok"] or r["clase"] != "herramienta" or intento == 2 or not reintentar:
            veredicto(r)
            return r
        previo = (r["msg"], r["run"])
        print(f"REINTENTO (1 vez, fallo de herramienta): {r['nombre']}: {r['msg'][:100]}  (evidencia: {r['run']})", flush=True)


# X0h: familias que pasaron `pruebas.py igualdad` (firma del log igual a x1): corren por defecto a turbo xN y ocultas
# (plaza 3-8). Clave = escenario, o prefijo de la escena (batalla / satan / iw). Se amplian solo con igualdad medida.
# Medido 23/10 (igualdad x1 vs xN, firma del log): batalla, satan, iw:mini, b2:fase1 y menu a x4; campana, du_continuar y
# heroe_fichas (sus 7 comprobaciones) a x3; tag_swap a x3 (igual hasta el primer relevo, `igualdad-esc --estructura
# --sin opcion --hasta "relevo 0 -> 1"`: lo posterior depende de la IA del COM y no es reproducible ni a x1). NO pasan:
# campana/du_continuar/Heroe/tag_swap a x4 (la rueda del select no acepta la tecla), r2_nave (combate con IA; sin turbo).
FAMILIAS_RAPIDAS = {"batalla": 4, "satan": 4, "iw": 4, "b2:fase": 4, "menu": 4, "campana": 3, "tag_swap": 3, "du_continuar": 3,
                    "heroe_fichas": 3}


def _rapido(escenario, par):
    if os.environ.get("DBZ3_PRUEBAS_LENTO") == "1" or par.get("ventana") or par.get("clip"):
        return {}                                     # RESTO-04: con --par clip=S, x1 y con ventana (el video se ve)
    if _es_iw_serie(escenario):
        return {}  # la serie completa no tiene una equivalencia de turbo medida
    if str(escenario).lower().endswith(".toml"):
        # INFRA-22: guion suelto -> turbo si no mide nada; ventana VISIBLE (sin OCULTO): va a la pantalla secundaria
        # sin robar el foco (_a_pantalla_secundaria, SWP_NOACTIVATE + SDL_WINDOW_ACTIVATE_WHEN_SHOWN=0)
        if os.environ.get("DBZ3_PRUEBAS_LENTO") == "1" or par.get("turbo") == "0":
            return {}
        t, motivo = _turbo_guion(_leer_guion(escenario))
        print(f"   turbo del guion: x{t} ({motivo})", flush=True)
        return {"DBZ3_TEST_TURBO": str(t)} if t > 1 else {}
    fam = Path(escenario).stem
    if fam == "escena":
        sp = (par.get("escena") or os.environ.get("DBZ3_TEST_ESCENA", "")).split("|")[0].split(":")
        fam = "b2:fase" if sp[0] == "b2" and len(sp) > 1 and sp[1].startswith("fase") else sp[0]
    t = FAMILIAS_RAPIDAS.get(fam)
    return {"DBZ3_TEST_TURBO": str(t), "DBZ3_TEST_OCULTO": "1"} if t else {}


def _correr(copia, escenario, env_extra=(), instantanea=None, par=None, forzar=False):
    par = par or {}
    nombre = f"{copia}/{Path(escenario).stem}"
    t0 = time.time()
    _TL.v = tuple(int(x) for x in par["ventana"].split("x")) if par.get("ventana") else None
    j = Juego(copia, nombre)
    desc, fn, env, prep = str(escenario), None, {}, None
    ok, msg, t_menu, t_cupo, t_cierre = True, "", None, 0.0, 0.0
    cache_key, cache, preparado, muerto = "", None, False, False
    marca_freezer = respaldo_freezer = None
    apagados = []   # --par apagar_mods=a,b: mods de la copia apagados (.disabled) solo durante esta prueba
    encendidos = []   # --par encender_mods=a,b: (marcador, respaldo) de los mods activados solo durante esta prueba
    try:
        desc, fn, env, prep = cargar_escenario(escenario, par)
        for k, v in _rapido(escenario, par).items():
            env.setdefault(k, v)
        env.update(_kv(x) for x in os.environ.get("DBZ3_PRUEBAS_ENV", "").split(";") if x)
        env.update(_kv(x) for x in env_extra)
        if par.get("sin_arranque") == "1" or par.get("titulo_rapido", "1") != "1":
            env.pop("DBZ3_TEST_ARRANQUE_CORTO", None)
        if env.get("DBZ3_TEST_ARRANQUE_CORTO") == "1" and "DBZ3_TEST_BATTLE" in env:
            # Tiempo real para que el arnes observe el menu incluso con vblank acelerado.
            env.setdefault("DBZ3_TEST_BATTLE_ESPERA", "500")
        print(f"== {nombre}: {desc}", flush=True)
        _escenario_toml(j.run, escenario, desc, par, env, instantanea)
        t_pr = time.time()
        preparar(BASE / copia, exe=Path(os.environ.get("DBZ3_PRUEBAS_EXE") or EXE),
                 cfg=env.get("DBZ3_TEST_CFG"), campos=env.get("DBZ3_TEST_PREPARAR_CAMPOS", "1") != "0",
                 roster=env.get("DBZ3_TEST_PREPARAR_ROSTER", "1") != "0")
        _previo("preparar_s", time.time() - t_pr - (getattr(_TL, "prev", {}) or {}).get("espera_compilando_s", 0))
        preparado = True
        # Esta prueba necesita el mod de la instantanea, aunque otra prueba lo haya desactivado.
        # La copia esta bloqueada y el marcador original vuelve a su sitio al terminar.
        if Path(escenario).stem in _ESCENARIOS_FREEZER and instantanea == _INSTANTANEA_FREEZER:
            mod = j.dest / "mods" / "historia_freezer"
            if not (mod / "campana.toml").is_file():
                raise Fallo(f"falta el mod historia_freezer de la instantanea {instantanea} ({mod / 'campana.toml'})")
            marca = mod / ".disabled"
            if marca.exists():
                respaldo = j.run / "historia_freezer.disabled"
                shutil.move(str(marca), str(respaldo))
                marca_freezer, respaldo_freezer = marca, respaldo
                print("   historia_freezer activada temporalmente para la prueba", flush=True)
        for m in filter(None, str(par.get("apagar_mods", "")).split(",")):
            marca = j.dest / "mods" / m.strip() / ".disabled"
            if marca.parent.is_dir() and not marca.exists():
                marca.write_text("apagado por tools/pruebas.py durante una prueba", encoding="utf-8")
                apagados.append(marca)
                print(f"   {m.strip()} desactivado temporalmente para la prueba", flush=True)
        for m in filter(None, str(par.get("encender_mods", "")).split(",")):   # y encendidos: su .disabled se aparta
            marca = j.dest / "mods" / m.strip() / ".disabled"
            if marca.exists():
                respaldo = j.run / (m.strip() + ".disabled")
                shutil.move(str(marca), str(respaldo))
                encendidos.append((marca, respaldo))
                print(f"   {m.strip()} activado temporalmente para la prueba", flush=True)
        t_hu = time.time()
        try:
            cache_key = _cache_key(BASE / copia, escenario, par, env, instantanea)
            _previo("huella_cache_s", time.time() - t_hu)
        except PermissionError as e:
            # Un archivo temporal ocupado impide validar la huella: ejecutar sin cache.
            print(f"   cache desactivada: archivo ocupado ({e})", flush=True)
        turbo_solicitado = int(env.get("DBZ3_TEST_TURBO", "1"))
        if not forzar and cache_key:
            cache = _leer_cache(cache_key)
        if cache:
            origen = Path(cache["run"])
            for p in (origen / "dbz3.log", origen / "pantallas.txt"):
                if p.is_file(): shutil.copy2(p, j.run / p.name)
            for p in origen.glob("*.png"):
                shutil.copy2(p, j.run / p.name)
            (j.run / "cache_hit.txt").write_text(f"PASS cache hash={cache_key}\n", encoding="utf-8")
            turbo_real = float(cache.get("turbo_real", 1))
            previo = (j.run / "dbz3.log").read_text(encoding="utf-8", errors="replace")
            (j.run / "dbz3.log").write_text(
                f"dbz3: prueba hash={cache_key} turbo_solicitado={turbo_solicitado} turbo_real={turbo_real:.2f} cache=PASS\n"
                + previo, encoding="utf-8")
            resultado = {"ok": True, "nombre": nombre, "dur": cache.get("dur", 0), "menu": cache.get("menu"),
                         "cierre": 0.0, "msg": "cache PASS", "run": j.run,
                         "t_escena": cache.get("t_escena"), "t_fin": cache.get("t_fin"), "cache": True}
            print(f"CACHE PASS {nombre} hash={cache_key} turbo={turbo_real:.2f}", flush=True)
            _guardar_previo(j.run)
            print(f"      log, PNG y escenario: {j.run}", flush=True)
            return resultado
        if prep:
            prep(j, par, env)                            # DS130: ficha de la pieza + modelo de combate antes de lanzar
        if instantanea:
            cargar_instantanea(copia, instantanea)
            if prep:                                     # la instantanea trae su user_data: se reaplica la pieza
                prep(j, par, env)
        else:
            respaldar(BASE / copia)
        j.lanzar(env)   # 15/11: dsARRANQUE la metio en el else y con instantanea el juego no se lanzaba (bateria 0/5)
        t_cupo = j.t_cupo
        _previo("cola_plaza_s", t_cupo)
        t_menu = 0.0 if par.get("sin_arranque") == "1" else j.arrancar(
            float(par.get("arranque", "120")), rapido=par.get("titulo_rapido", "1") == "1",
            practica_fusion=env.get("DBZ3_TEST_MODO") == "practica_fusion")
        t_host = getattr(j, "t_host", 0.0)
        j.info(f"menu principal en {t_menu:.1f} s (arranque del host {t_host:.1f} s, invitado {t_menu - t_host:.1f} s)")
        if hasattr(j, "t_menu_monotono"):
            j.info(f"VEL-05 proceso_menu_s={j.t_menu_monotono:.3f}")
        fn(j, par)
        if not j.vivo():
            raise Fallo("el juego se cerro durante la prueba")
        if not Path(escenario).stem.startswith("fusion_ki") and not any(j.run.glob("*.png")):
            try:
                j.captura("zz_final")
            except Exception as e:
                j.info(f"sin captura final automatica: {e}")
    except (Exception, SystemExit) as e:
        ok, msg = False, str(e) or type(e).__name__
        if not Path(escenario).stem.startswith("fusion_ki"):
            j.captura_fallo()
    finally:
        muerto = j.proc is not None and j.proc.poll() is not None
        t_fin = time.time()
        j.cerrar()
        restaurar_guardado = getattr(j, "restaurar_guardado", None)
        if restaurar_guardado:
            try:
                restaurar_guardado()
            except Exception as e:
                ok, msg = False, f"no se pudo restaurar el guardado aislado: {e}"
        if respaldo_freezer is not None:
            if marca_freezer.exists():
                print(f"   marcador nuevo conservado; original en {respaldo_freezer}", flush=True)
            else:
                shutil.move(str(respaldo_freezer), str(marca_freezer))
        for marca in apagados:   # el marcador lo puso esta prueba: se quita y el mod vuelve a estar como estaba
            marca.unlink(missing_ok=True)
        for marca, respaldo in encendidos:   # el mod vuelve a quedar apagado
            if not marca.exists():
                shutil.move(str(respaldo), str(marca))
        t_cierre = time.time() - t_fin
        if preparado:
            _TL.v = None
            escribir_toml(BASE / copia / "dbz3_user.toml", "")   # dsB3: la copia no se queda con el DBZ3_TEST_CFG de la prueba
    texto = j.texto_log()
    malos = [l for l in texto.splitlines() if re.search(ERRORES, l)]
    if muerto:
        rc = j.proc.returncode & 0xFFFFFFFF
        ok, msg = False, f"el juego murio (codigo 0x{rc:08X}{', access violation' if rc == 0xC0000005 else ''}). {msg}"
    if malos and ok:
        ok, msg = False, f"log con errores ({len(malos)}): {malos[0][:150]}"
    if not (j.run / "escenario.toml").is_file():
        _escenario_toml(j.run, escenario, desc, par, env, instantanea)
    turbo_solicitado = int(env.get("DBZ3_TEST_TURBO", "1")) if env else 1
    turbo_real = j.factor() if j.proc is not None else 1.0
    meta = (f"dbz3: prueba hash={cache_key or 'sin-hash'} turbo_solicitado={turbo_solicitado} "
            f"turbo_real={turbo_real:.2f} cache={'forzada' if forzar else 'MISS'}\n")
    (j.run / "dbz3.log").write_text(meta + texto, encoding="utf-8")
    (j.run / "pantallas.txt").write_text("".join(f"{t:6.1f} s  {sc}\n" for t, sc in j.traza), encoding="utf-8")
    evidencia_real = _evidencia_png(j, ok, msg)
    if not ok:
        extracto = informe_fallo(texto, malos)
        (j.run / "fallo.txt").write_text(f"{msg}\n\n{extracto}\n", encoding="utf-8")
        print("\n".join("      | " + l for l in extracto.splitlines()[-12:]), flush=True)
    dur = time.time() - t0 - t_cierre - t_cupo
    resultado = {"ok": ok, "nombre": nombre, "dur": dur, "menu": t_menu, "cierre": t_cierre, "msg": msg,
                 "run": j.run, "t_escena": getattr(j, "t_escena", None), "t_fin": getattr(j, "t_fin_escena", None),
                 "cache": False}
    if cache_key and ok and evidencia_real:
        resultado["_cache_guardar"] = (cache_key, turbo_solicitado, turbo_real)
    _guardar_previo(j.run)
    print(f"{'PASS' if ok else 'FAIL'}  {nombre}  {dur:.1f} s (menu {t_menu or 0:.1f} s, cierre {t_cierre:.1f} s"
          f"{f', cola {t_cupo:.0f} s' if t_cupo > 1 else ''})  {msg}".rstrip(), flush=True)
    print(f"      evidencia y resultados: {j.run}", flush=True)
    return resultado


def informe_fallo(texto, malos):
    """Extracto del log para el fallo: lineas de error y las ultimas 25 (sin las de rendimiento)."""
    lineas = [l for l in texto.splitlines() if "perf fps=" not in l and "audio pico=" not in l]
    partes = []
    if malos:
        partes += ["-- errores --"] + [l[:220] for l in malos[:8]]
    partes += ["-- final del log --"] + [l[:220] for l in lineas[-25:]]
    return "\n".join(partes) if texto else "(sin log del juego)"


def _es_n1(env_extra):
    """X0g: con DBZ3_TEST_OCULTO=1 (ventana oculta, sin audio, x1) caben 6 juegos a la vez; con ventana, 3."""
    return any(_kv(x) == ("DBZ3_TEST_OCULTO", "1") for x in env_extra)


_RB_GUION = ["Space", "D", "Space", "A", "S", "Space", "W", "E", "Space", "D"]   # el mismo guion en las dos copias


_RB_PARES = {}   # solo arnes online-rb; evita esperar minutos si la pareja ya documento el bloqueo


def _online_rb(j, par):
    # R: una de las dos copias de un combate online (DBZ3_NET_AUTO=host|guest, src/net/netplay_hooks.cpp RbAuto): espera
    # a que el lockstep arranque, juega el guion de teclas (el MISMO en las dos) y espera el fin del combate.
    pareja = _RB_PARES.setdefault(par.get("puerto", "25458"), {})
    pareja[par.get("rol", "host")] = j
    j.log(r"dbz3 rb: auto: empezando", int(par.get("espera", "150")))
    if os.environ.get("DBZ3_NET_RUEDA"):   # subOnline: sin RequestBattleEx, la sala empezada lleva a la rueda de personajes
        dormir(4)
        for t in ("S", "Space", "S", "Space"):   # menu principal -> Duelo -> 1P VS 2P (la rueda)
            j.tecla(t, 1800)
        for k in range(3):
            dormir(6)
            j.info("pantalla %s" % j.pantalla())
            _tactics_reducir(j, "rueda_%s_%d" % (par.get("rol", "host"), k))
        if re.search(r"combate pedido", j.texto_log()):
            raise Fallo("se pidio el combate sin pasar por la rueda")
        return
    j.log(r"dbz3 rb: auto: combate pedido \(ok\)", 30)         # sin teclas antes: sacarian al menu de su pantalla
    j.log(r"tag: empieza un combate", 60)
    if par.get("automatico") == "1":
        n = int(par.get("combates", "1"))
        limite = 90 + n * (int(par.get("tiempo", "15")) + 120)   # 60 cortaba tandas largas con el PC cargado (un combate llega a 3100 ticks)
        fin = time.monotonic() + limite
        while True:
            t = j.texto_log()
            bloqueo = re.search(r"dbz3 rb: (?:UNDO|SNAP|EFFECTS) bloqueado[^\r\n]*", t)
            if bloqueo:
                raise Fallo(bloqueo.group(0))
            if re.search(rf"combate {n} de {n} terminado", t):
                break
            for otro in list(pareja.values()):
                if otro is not j and re.search(r"dbz3 rb: (?:UNDO|SNAP|EFFECTS) bloqueado", otro.texto_log()):
                    raise Fallo("la pareja encontro instantanea bloqueada; se detiene este lado tambien")
                if otro is not j and not otro.vivo() and not re.search(rf"combate {n} de {n} terminado", otro.texto_log()):
                    raise Fallo("la pareja murio antes de terminar; se detiene este lado tambien")
            if not j.vivo() or time.monotonic() >= fin:
                raise Fallo(f"no termino combate {n} de {n} en {limite} s (vivo={j.vivo()})")
            time.sleep(0.5)
        t = j.texto_log()
        bloqueo = re.search(r"dbz3 rb: (?:UNDO|SNAP|EFFECTS) bloqueado[^\r\n]*", t)
        if bloqueo:
            raise Fallo(bloqueo.group(0))
        resumen = re.findall(r"resumen del combate (\d+): (\d+) ticks, (\d+) rollbacks .*?sumas (\d+) / malas (\d+)", t)
        if len(resumen) != n or any(int(x[4]) for x in resumen):
            raise Fallo(f"rollback: {len(resumen)}/{n} resumenes; malas {[x[4] for x in resumen]}")
        if any(int(x[1]) < 30 or int(x[3]) < 20 for x in resumen):
            raise Fallo("rollback sin suficientes ticks/sumas comparadas")
        if par.get("pure") == "1":
            pure = re.findall(r"PURE resumen combate (\d+): (\d+) pruebas, (\d+) malas", t)
            if len(pure) != n or any(int(x[1]) < 20 or int(x[2]) for x in pure):
                raise Fallo(f"pureza: {len(pure)}/{n} resumenes, pruebas/malas {[(x[1], x[2]) for x in pure]}")
        if re.search(r"ORACULO tick .*\([0-9]+ pruebas, [1-9][0-9]* malas\)", t):
            raise Fallo("el oraculo detecto estado no restaurado")
        if re.search(r"PURE tick .*\([0-9]+ pruebas, [1-9][0-9]* malas\)", t):
            raise Fallo("el replay con mandos identicos detecto estado no restaurado")
        if re.search(r"DESINCRONIA|reparacion aplicada", t):
            raise Fallo("el combate necesito reparacion de estado")
        if par.get("red") == "1" and not re.search(r"dbz3 rb: rollback en el tick", t):
            raise Fallo("la red simulada no produjo ningun rollback real; no valida la puerta")
        j.info(f"rollback: {n} combates, {sum(int(x[2]) for x in resumen)} rollbacks, 0 sumas malas")
        return
    if par.get("automatico") == "2":   # lockstep por guion del juego: sin teclas, hasta el fin del combate
        j.log(r"tag: combate acabado|hub: fin del combate nativo", int(par.get("fin", "400")))
        t = j.texto_log()
        ult = re.findall(r"auto tick (\d+): sumas comparadas (\d+) distintas (\d+) \(RNG: (\w+)", t)
        j.info(f"lockstep: sumas por tick (ultima medida): {ult[-1] if ult else 'sin medida (combate < 600 ticks)'}")
        if not ult or int(ult[-1][2]) or ult[-1][3] != "ok" or re.search(r"DESINCRONIA", t):
            raise Fallo(f"lockstep: sin medida o desincronizado: {ult[-1] if ult else None}")
        return
    fin = time.time() + float(par.get("seg", "40"))
    i = 0
    while time.time() < fin and j.vivo():
        j.tecla(_RB_GUION[i % len(_RB_GUION)], 250)
        i += 1
    j.log(r"tag: combate acabado|hub: fin del combate nativo", int(par.get("fin", "120")))
    t = j.texto_log()
    ult = re.findall(r"auto tick (\d+): sumas comparadas (\d+) distintas (\d+) \(RNG: (\w+)", t)
    j.info(f"sumas por tick (ultima medida): {ult[-1] if ult else 'sin medida (combate < 600 ticks)'}")
    acab = [l for l in t.splitlines() if "tag: combate acabado" in l]
    j.info("resultado: " + (re.sub(r"^(\[[^\]]*\] ){3}", "", acab[-1])[:140] if acab else "?"))
    if ult and (int(ult[-1][2]) or ult[-1][3] != "ok"):
        raise Fallo(f"sumas distintas {ult[-1][2]} / RNG {ult[-1][3]}")


def _env_online_rb(p):
    e = {"DBZ3_NET_AUTO": p["rol"], "DBZ3_NET_LOCAL": "1", "DBZ3_NET_SUMAS": "1", "DBZ3_NET_NOFAIL": "1"}
    if p.get("puerto"):
        e["DBZ3_NET_PORT"] = p["puerto"]
    if p.get("join_port"):
        e["DBZ3_NET_JOIN_PORT"] = p["join_port"]
    if p.get("automatico") == "1":
        e.update(DBZ3_RB_ON="1", DBZ3_RB_SCRIPT="1", DBZ3_TEST_OCULTO="0", DBZ3_TEST_TURBO="1",
                 DBZ3_RB_FIGHTS=p.get("combates", "1"), DBZ3_RB_TIME=p.get("tiempo", "15"))
    elif p.get("automatico") == "2":   # lockstep (lo que usa el juego por defecto): mandos por guion, sin rollback
        e.update(DBZ3_RB_SCRIPT="1", DBZ3_TEST_OCULTO="0", DBZ3_TEST_TURBO="1", DBZ3_RB_TIME=p.get("tiempo", "15"))
    if p.get("ringout") == "1":
        e["DBZ3_TEST_RINGOUT"] = "1"
    return e


ESCENARIOS["online_rb"] = ("R: una copia del combate online de dos copias (--par rol=host|guest seg=40); se lanza con `online-rb`",
                            _env_online_rb, _online_rb)


def _recuperar_plaza_huerfana(plaza, cuarentena=None):
    """Aparta una plaza ocupada solo si su PID registrado ya no existe."""
    plaza = Path(plaza)
    quien = plaza / "quien.txt"
    try:
        texto = quien.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return False
    m = re.search(r"\bpid\s+(\d+)\b", texto, re.I)
    marca = re.search(r"\b\d{8}-\d{6}\b", texto)
    if not m or _vivo(int(m.group(1)), marca.group() if marca else ""):
        return False
    cuarentena = Path(cuarentena) if cuarentena is not None else PLAZAS_HUERFANAS
    try:
        cuarentena.mkdir(parents=True, exist_ok=True)
        base = cuarentena / f"plazas_huerfanas_{datetime.now():%Y%m%d-%H%M%S}"
        destino = base
        n = 2
        while destino.exists():
            destino = base.with_name(f"{base.name}_{n}")
            n += 1
        shutil.move(str(plaza), str(destino))   # R6: rename falla entre volumenes (C: -> D:) y las plazas huerfanas nunca se liberaban
        return True
    except OSError:
        return False


def online_rb(copias=("rb_a", "rb_b"), seg="40", delay_ms=0, loss_every=0, instantanea="freezer_cap2", ringout="0",
              combates=1, tiempo=15, env_extra=(), puerto=25458, lockstep=False):
    """Dos juegos, guion por tick, combates completos y sumas confirmadas. --delay-ms es por sentido
    (75 = 150 ms ida/vuelta); --loss-every 50 pierde el 2 % de paquetes de mando de cada sentido."""
    if len(copias) != 2 or len(set(copias)) != 2:
        raise SystemExit("online-rb necesita dos copias distintas")
    # R2: no arrancar un lado si el otro no cabe: el primero agotaba el timeout
    # de conexion mientras su pareja seguia esperando una plaza visible.
    espera_plazas = time.monotonic()
    aviso_plazas = False
    # COMP/ONLINE (13/11): esperar sin boleto perdia siempre: cada plaza que se soltaba la cogia una prueba suelta y nunca
    # quedaban las dos libres a la vez. Ahora la pareja espera con un boleto de bateria (prioridad 0: las sueltas no pasan
    # delante) y sus dos partidas tambien van con prioridad 0; el boleto de espera se suelta en cuanto ellas tienen el suyo.
    global PRIO
    PRIO = 0
    espera = COLA.boleto(0, f"online-rb pareja {copias[0]}+{copias[1]} pid {os.getpid()} {ts()}") if COLA.ACTIVA else None
    try:
        while True:
            for plaza in (PLAZAS / "plaza1", PLAZAS / "plaza2"):
                if plaza.exists():
                    _recuperar_plaza_huerfana(plaza)
            if sum((PLAZAS / f"plaza{i}").exists() for i in range(1, VENTANAS + 1)) <= VENTANAS - 2 and not PLAZAS.with_name("_compilando").exists():
                break
            if not aviso_plazas:
                print("online-rb: esperando las dos plazas visibles para arrancar la pareja", flush=True)
                aviso_plazas = True
            if time.monotonic() - espera_plazas > 3600:
                raise SystemExit("online-rb: 60 min esperando dos plazas visibles; no se lanzo ningun juego")
            if espera:
                COLA.refrescar(espera)
            time.sleep(5)
    except BaseException:
        COLA.soltar(espera)
        raise
    if espera:
        # el boleto de espera sigue hasta que una de las dos partidas tenga plaza: la preparacion de cada copia tarda
        # segundos y en ese hueco una suelta se colaba (13/11: un lado arranco 20 s tarde y el otro corto la conexion).
        # Con una plaza ya cogida, la otra partida (prioridad 0, con boleto) va por delante de las sueltas.
        def _soltar_espera():
            fin = time.monotonic() + 180
            while time.monotonic() < fin:
                try:
                    if any("online_rb" in q.read_text(encoding="utf-8", errors="replace") for q in PLAZAS.glob("plaza*/quien.txt")):
                        break
                except OSError:
                    pass
                time.sleep(0.5)
            COLA.soltar(espera)
        threading.Thread(target=_soltar_espera, daemon=True).start()
    proxy = None
    frontal = puerto + 1 if delay_ms or loss_every else puerto
    if delay_ms or loss_every:
        sys.path.insert(0, str(R / "tools"))
        from fault_proxy import FaultProxy
        proxy = FaultProxy(frontal, puerto, delay_ms, loss_every)
        proxy.start()
    try:
        pares = list(zip(("host", "guest"), copias))
        _RB_PARES[str(puerto)] = {}
        pure = "DBZ3_RB_PURE" in dict(_kv(x) for x in env_extra) or "DBZ3_RB_PURE" in os.environ
        with ThreadPoolExecutor(2) as ex:
            fut = [ex.submit(correr, c, "online_rb", env_extra, instantanea,
                             dict(rol=rol, seg=seg, ringout=ringout, puerto=str(puerto), join_port=str(frontal),
                                   automatico="2" if lockstep else "1", combates=str(combates), tiempo=str(tiempo),
                                   pure="1" if pure else "0",
                                  red="1" if proxy else "0"), True)
                   for rol, c in pares]
            res = [f.result() for f in fut]
    finally:
        _RB_PARES.pop(str(puerto), None)
        if proxy:
            proxy.close()
            print(f"red simulada: {delay_ms * 2:g} ms ida/vuelta; mandos {proxy.inputs}, perdidos {proxy.dropped}, "
                  f"duplicados {proxy.duplicates}, reordenados {proxy.reordered}", flush=True)
    print(tabla(res), flush=True)
    return all(r["ok"] for r in res)


def _online_mm_rueda(j, par):
    rol = par.get("puerto", "7777")
    j.log(r"dbz3 online: START con equipos", 60)
    for k in range(8):
        dormir(3)
        j.info("pantalla %s" % j.pantalla())
        _tactics_reducir(j, "obs_%s_%02d" % (rol, k))


def _online_mm(j, par):
    # Matchmaking: la pantalla ONLINE se abre sola y BUSCA PARTIDA (DBZ3_TEST_MM); se espera el emparejamiento, el combate
    # lockstep y las sumas comparadas sin diferencias. par: solo=1 -> el servicio no responde / el hash no empareja (no hay pareja).
    if os.environ.get("DBZ3_NET_RUEDA"):   # ruta real: la pantalla ONLINE se abre desde el menu de Duelo
        dormir(6)
        j.tecla("S", 1500)
        j.tecla("Space", 2500)          # menu principal -> Duelo
        for _ in range(4):
            j.tecla("S", 500)           # hasta la fila ONLINE, que abre la pantalla
    dormir(8)
    j.captura("mm_buscando")
    if par.get("solo") == "1":
        j.log(r"dbz3 mm: (fallo|anunciada la sala)", 60)
        if par.get("cancel") == "1":   # B en la pantalla: la busqueda se cancela y el anuncio se retira (BYE)
            j.log(r"dbz3 mm: anunciada la sala", 60)
            j.captura("c0_buscando")
            j.tecla("Backspace", 1500)
            j.log(r"dbz3 mm: busqueda cancelada", 20)
            dormir(2)
            j.captura("c1_menu")
            j.tecla("Space", 1200)
            j.captura("c2_aviso")
            dormir(1)
            return
        dormir(3)
        j.captura("mm_resultado")
        return
    j.log(r"dbz3 mm: emparejados", 90)
    if os.environ.get("DBZ3_NET_RUEDA"):   # subOnline: ruta real (START desde la pantalla ONLINE), sin combate pedido
        return _online_mm_rueda(j, par)
    j.log(r"dbz3 mm: combate pedido \(ok\)", 120)
    k = float(os.environ.get("DBZ3_MM_ESPERA_X", "1"))   # PC lento simulado: los ticks tardan k veces mas
    j.log(r"dbz3 mm: tick \d+ sumas comparadas [1-9]", int(90 * k))
    t = j.texto_log()
    ult = re.findall(r"dbz3 mm: tick (\d+) sumas comparadas (\d+) distintas (\d+) desync (\w+)", t)
    if not ult or int(ult[-1][2]) or ult[-1][3] not in ("0", "false"):
        raise Fallo(f"desincronizacion: {ult[-1] if ult else 'sin medida'}")
    j.info(f"sumas: {ult[-1]}")
    # pelea entera (DBZ3_RB_SCRIPT = mandos por guion, DBZ3_TEST_MM_FIN): hasta el fin del combate en este lado
    j.log(r"dbz3 (?:tag: combate acabado|hub: fin del combate nativo)", int(240 * k))
    t = j.texto_log()
    ult = re.findall(r"dbz3 mm: tick (\d+) sumas comparadas (\d+) distintas (\d+) desync (\w+)", t)
    if int(ult[-1][2]) or ult[-1][3] not in ("0", "false"):
        raise Fallo(f"desincronizacion al final: {ult[-1]}")
    j.info(f"fin de combate; ultima medida {ult[-1]}")
    if par.get("equipo2"):   # segunda sala: la primera se cierra sola y se busca otra con otro equipo
        j.log(r"dbz3 mm: sala 1 terminada", 60)
        pat_fin = r"dbz3 (?:tag: combate acabado|hub: fin del combate nativo)"
        limite = time.monotonic() + 300
        while time.monotonic() < limite and not (len(re.findall(r"dbz3 mm: emparejados", j.texto_log())) >= 2 and len(re.findall(pat_fin, j.texto_log())) >= 4):
            time.sleep(1)
        t = j.texto_log()
        if len(re.findall(r"dbz3 mm: emparejados", t)) < 2 or len(re.findall(r"dbz3 hub: fin del combate nativo", t)) < 2:
            raise Fallo("la segunda sala no llego a un segundo combate acabado")
        ult = re.findall(r"dbz3 mm: tick (\d+) sumas comparadas (\d+) distintas (\d+) desync (\w+)", t)
        if int(ult[-1][2]) or ult[-1][3] not in ("0", "false"):
            raise Fallo(f"desincronizacion en la sala 2: {ult[-1]}")
        eq = re.findall(r"equipos de Tag Team \d+ y \d+ luchadores \(lado 1 (\[[^\]]*\]), lado 2 (\[[^\]]*\])\)", t)
        pl = re.findall(r"dbz3 roster: online: (id \d+ -> plaza \d+|\d+ plaza\(s\) anclada\(s\) liberada\(s\))", t)
        j.info(f"salas: equipos {eq}; plazas {pl}")
        (j.run / "salas.txt").write_text(f"{eq}\n{pl}\n", encoding="utf-8")
def _online_flujo(j, pre, reducir=True):
    # Flujo nuevo (1/11, subOnline): modo (1 contra 1 / Tag Team) -> equipo de dos -> caminos -> aviso, sala y avanzado.
    cap = (lambda n: _tactics_reducir(j, pre + n)) if reducir else (lambda n: j.captura_estable(pre + n))
    cap("_1_modo")
    j.tecla("S", 500)                 # TAG TEAM 2 CONTRA 2
    j.tecla("Space", 1200)            # abre la eleccion del equipo
    cap("_2_equipo_primero")
    j.tecla("Space", 900)             # primer luchador (Goku)
    j.tecla("D", 400)
    cap("_3_equipo_segundo")
    j.tecla("Space", 1200)            # segundo luchador (Chico Goku) -> caminos
    cap("_4_caminos")
    j.tecla("S", 400)
    j.tecla("Space", 2500)            # CREAR SALA (puerto propio de la prueba, sin UPnP)
    cap("_5_sala_espera")
    j.tecla("Backspace", 1500)        # cancelar la sala
    for _ in range(3):
        j.tecla("S", 400)             # BUSCAR PARTIDA
    j.tecla("Space", 1200)
    cap("_6_aviso")
    j.tecla("S", 500)
    j.tecla("Space", 1200)            # NO, USAR CODIGO: vuelve a los caminos
    for _ in range(4):
        j.tecla("S", 400)             # AJUSTES AVANZADOS
    j.tecla("Space", 1200)
    cap("_7_avanzado")
    j.tecla("Backspace", 1200)        # atras: elegir modo
    j.tecla("Backspace", 800)


def _online_pantalla(j, par):
    # Pantalla ONLINE nueva sin buscar (DBZ3_TEST_MM=pantalla): modo, equipo, caminos, sala, aviso de privacidad y avanzados.
    dormir(8)
    _online_flujo(j, "p", reducir=False)


ESCENARIOS["online_pantalla"] = ("Pantalla ONLINE nueva: menu, aviso, avanzados (capturas)", lambda p: {"DBZ3_TEST_MM": "pantalla", "DBZ3_NET_LOCAL": "1", "DBZ3_TEST_MM_PORT": "7791"}, _online_pantalla)


def _cfg_goku_ui(p):
    os.environ["DBZ3_TEST_CFG"] = 'dbz3_audio_dump="E:/DBZ3HD_trabajo/tmp/subComprobar/goku_dump.f32"'
    return {"DBZ3_TEST_BATTLE": p.get("ids", "50,7,2")}


def _goku_ui(j, par):
    # 1/11: Goku UI (mod cut_goku_ui, id 50) de jugador. Voces: tabla de voces del juego en memoria (puntero 0x823280B0 + 4*id,
    # huecos 0x82328298 + 4*id; lo que lee el combate; hueco = -1) y volcado de audio al pegar. Aura: P+Quote 5 s (carga de ki, como
    # combate_ports.py) y foto 0,5 a los 2,5 s.
    import numpy as np
    dump = Path("E:/DBZ3HD_trabajo/tmp/subComprobar/goku_dump.f32")
    j.log(r"tag: empieza un combate", 90)
    _esperar_pelea(j)
    ident = int(par.get("id", "50"))
    ptr = int.from_bytes(leer(j.h, GBASE + 0x823280B0 + 4 * ident, 4), "big")
    n = int.from_bytes(leer(j.h, GBASE + 0x82328298 + 4 * ident, 4), "big")
    vals = [int.from_bytes(leer(j.h, GBASE + ptr + 4 * k, 4), "big", signed=True) for k in range(min(n, 50))] if ptr else []
    j.info(f"voces del id {ident}: {n} huecos, {sum(1 for v in vals if v >= 0)} con voz, primeras {vals[:10]}")
    (j.run / "goku_voces.txt").write_text(f"id {ident}: {n} huecos, {sum(1 for v in vals if v >= 0)} con voz: {vals}", encoding="utf-8")
    dormir(1.0)
    for i in range(int(par.get("cargas", "2"))):
        m0 = dump.stat().st_size // 8 if dump.exists() else 0
        j.tecla("P+Quote 5000", 300)
        dormir(2.2)
        _tactics_reducir(j, f"ui_ki_{i + 1}")
        dormir(3.0)
        m1 = dump.stat().st_size // 8 if dump.exists() else 0
        d = np.fromfile(dump, dtype="f4").reshape(-1, 2)[m0:m1]
        j.info(f"carga {i + 1}: rms max (20 ms) {float(np.sqrt((d[: len(d) // 960 * 960].reshape(-1, 960, 2) ** 2).mean(axis=(1, 2))).max()):.3f}")
    for k in ("L", "L", "P", "P"):
        j.tecla(k, 300)
    _tactics_reducir(j, "ui_golpes")


def _prep_goku_ui(j, par, env):
    # 7/11: sin el mod en la copia el id 50 esta vacio y DBZ3_TEST_BATTLE lo fuerza -> el juego lee 0x1 y cae (no es un
    # fallo del juego: el jugador no puede elegir un id vacio). Se avisa claro en vez de dar un falso crash.
    Path("E:/DBZ3HD_trabajo/tmp/subComprobar").mkdir(parents=True, exist_ok=True)       # carpeta del volcado de audio
    if "ids" not in par and not (j.dest / "mods" / "cut_goku_ui").is_dir():
        raise Fallo(f"{j.dest.name} no tiene el mod cut_goku_ui (id 50 vacio): instalalo en la copia o usa "
                    "'escena --par escena=batalla:26,7,2 --par fin=1' para probar un personaje importado")


ESCENARIOS["goku_ui"] = ("Goku UI (cut_goku_ui, copia con el mod): voces (volcado de audio) y aura al cargar ki",
                         _cfg_goku_ui, _goku_ui, _prep_goku_ui)


def _fusion_nativa(j, par):
    # 1/11: fusion nativa de Nova (src/fusion.cpp NativaAlPreparar): quien lleva la capsula de fusion entra por la ficha 68/72 y con
    # DBZ3_TEST_ULT=1 (P+K+G+E) empieza el baile. Fotos 0,5 seguidas, otra a los 36 s (vuelta a la forma de partida).
    if not par.get("nativa"):   # nativa=1: capsula nativa del juego (sin la linea de Nova)
        j.log(r"fusion: id \d+ lleva la capsula", 60)
    j.log(r"fusion: lado 1: empieza el baile|definitiva 259", 90)
    if par.get("slot"):   # 1/11 subFusion: volcado de la ranura de tecnicas del lado 1 (544 B en 0x823D7700) justo al empezar 0x259
        dormir(0.4)
        Path(f"E:/DBZ3HD_trabajo/tmp/subFusion/slot_{par['slot']}.bin").write_bytes(leer(j.h, GBASE + 0x823D7700, 544) or b"")
    for i in range(int(par.get("fotos", "6"))):
        dormir(float(par.get("paso", "1.5")))
        _tactics_reducir(j, f"f{i + 1:02d}")
    if par.get("fotos") is None:
        dormir(30)
        _tactics_reducir(j, "f07_36s")
    if not par.get("nativa"):
        j.log(r"fusion: lado 1: ", 5)


ESCENARIOS["fusion_nativa"] = ("1/11: fusion nativa de Nova en smoke_f (--par ids=13,7,2 caps=597 | 12,.. 597 Ten | 14,.. 596 Satan+Potara)",
                               lambda p: {"DBZ3_TEST_BATTLE": p.get("ids", "13,7,2"), "DBZ3_TEST_CAPS": p.get("caps", "597"), "DBZ3_TEST_ULT": "1",
                                                **({"DBZ3_TEST_FUSION_EXITO": "1"} if p.get("exito") == "1" else {})},
                               _fusion_nativa)


_FUSIONES_KI = {
    "gotenks": (6, 64, "150,151,152", {3: .40, 4: .55, 5: .80}),
    "vegito": (0, 72, "187", {2: .45}),
    "gogeta": (0, 68, "167", {3: .60}),
}


def _caso_fusion_ki(p):
    modo, fusion = p.get("modo", "on"), p.get("fusion", "gogeta")
    if modo not in ("on", "off", "red", "fallo") or fusion not in _FUSIONES_KI or (modo == "fallo" and fusion == "vegito"):
        raise Fallo("usar modo=on|off|red|fallo y fusion=gotenks|vegito|gogeta (Potara no tiene forma fallida)")
    return modo, fusion


def _fusion_ki(j, p):
    modo, fusion = _caso_fusion_ki(p)
    jugador, ficha, caps, tasas = _FUSIONES_KI[fusion]
    objetivo = 2 if modo == "fallo" else next(iter(tasas))
    activo = "true" if modo == "on" else "false"
    preferencia = "false" if modo == "off" else "true"
    # Misma EmpezarPractica que la entrada Laboratorio del HUB, sin entradas de teclado.
    j.log(rf"laboratorio: practica id {jugador} contra el muneco id 7 \(quieto\)", 120)
    j.log(rf"hub: prueba: \d+ capsulas para el jugador 1 \({caps}\)", 25)
    efectiva = "true" if modo in ("on", "fallo") else "false"
    j.log(rf"fusion ki: ronda modo 5 efectiva {efectiva} preferencia {preferencia}", 25)
    j.log(rf"fusion ki: prueba: resolucion nativa ficha {ficha} capsula {caps.split(',')[0]} forma 0 -> {objetivo}", 45)
    j.log(rf"fusion ki: inicio nativo ficha {ficha} objetivo {objetivo} retorno 0 resultado {'fallo' if modo == 'fallo' else 'exito'}", 40)
    if modo == "fallo":
        j.log(rf"fusion ki: fallo lado 1 ficha {ficha} forma {objetivo} conserva reloj nativo", 10)
    j.log(rf"fusion ki: muestra activa {activo} ficha {ficha} forma {objetivo} ki [0-9.]+ reloj [0-9.]+", 15)
    if p.get("foto") == "1":
        _tactics_reducir(j, "fusion_ki")
    j.log(rf"fusion ki: fin ficha {ficha} forma 0 reloj (?:0\.000|-\d+\.\d+) pasos", 65)
    if p.get("foto") == "1":
        _tactics_reducir(j, "fusion_vuelta")
    texto = j.texto_log()
    muestras = re.findall(rf"fusion ki: muestra activa (\w+) ficha {ficha} forma (\d+) ki ([0-9.]+) reloj ([0-9.]+) act (\d+) pasos ([0-9.]+) hiper (\d+)", texto)
    (j.run / "fusion_ki.tsv").write_text("activo\tforma\tki\treloj\taccion\tpasos\thiper\n" +
                                         "\n".join("\t".join(m) for m in muestras) + "\n", encoding="ascii")
    if len(muestras) < 3 or any(m[0] != activo for m in muestras) or not any(int(m[1]) == objetivo for m in muestras):
        raise Fallo("muestras insuficientes o estado efectivo incorrecto")
    if modo != "on":
        reloj = [float(m[3]) for m in muestras]
        if reloj[0] != 1800 or reloj[-1] >= 100 or any(b > a for a, b in zip(reloj, reloj[1:])):
            raise Fallo("el control no siguio el reloj original hasta la desfusion")
        if "fusion ki: alta" in texto or "fusion ki: agotada" in texto:
            raise Fallo("el control entro en el camino solo ki")
        return
    agotadas = re.findall(rf"fusion ki: agotada lado 1 ficha {ficha} forma (\d+) retorno 0 ki 0\.000", texto)
    if agotadas != [str(next(reversed(tasas)))] or any(float(m[3]) != 1800 for m in muestras):
        raise Fallo("el reloj no se mantuvo en 1800 o no hubo una sola vuelta por ki cero")
    medidas = []
    for forma, tasa in tasas.items():
        tasas_reales = [60 * (float(a[2]) - float(b[2])) / (1000 * (float(b[5]) - float(a[5])))
                        for a, b in zip(muestras, muestras[1:]) if a[1] == b[1] == str(forma)
                        and max(int(a[4]), int(b[4])) <= 2 and a[6] == b[6] == "0" and float(b[5]) > float(a[5])
                        and float(b[2]) > 0]
        if not tasas_reales or not all(abs(t - tasa) < .025 for t in tasas_reales):
            raise Fallo(f"forma {forma}: se esperaba {tasa:.2f} barras/s sin Hyper; observado {tasas_reales}")
        medidas.append(f"forma {forma}: {sum(tasas_reales)/len(tasas_reales):.3f} barras/s ({len(tasas_reales)} tramos)")
    j.info("; ".join(medidas))


def _env_fusion_ki(p):
    modo, fusion = _caso_fusion_ki(p)
    jugador, _, caps, _ = _FUSIONES_KI[fusion]
    return {"DBZ3_TEST_MODO": "practica_fusion", "DBZ3_TEST_LAB_FUSION": f"{jugador},7", "DBZ3_HUB_MODE": "5", "DBZ3_TEST_CAPS": caps,
            "DBZ3_TEST_ARRANQUE_CORTO": "1", "DBZ3_TEST_PREPARAR_CAMPOS": "0",
            "DBZ3_TEST_FUSION": "2,1" if modo == "fallo" else "2", "DBZ3_TEST_FUSION_KI": "1",
            "DBZ3_TEST_CFG": f'dbz3_fusion_solo_ki={"false" if modo == "off" else "true"};dbz3_fusion_duracion="original"',
            **({"DBZ3_TEST_FUSION_KI_ONLINE": "1"} if modo == "red" else {}),
            **({"DBZ3_TEST_FUSION_KI_ASCENSO": "1"} if fusion == "gotenks" and modo == "on" else {})}


ESCENARIOS["fusion_ki"] = ("Fusion nativa en Laboratorio: reloj, ki real y vuelta (modo=on|off|red|fallo)", _env_fusion_ki, _fusion_ki)


def _editar_habilidades(j, par):
    # 1/11: Duelo > 1P VS COM > rueda (cursor en Goku) > Editar Habilidades (ruta de t_edit de Nova): bandeja de capsulas con sus nombres;
    # --par idioma=4 frances. Capturas 0,5 de cada paso (Goku lleva la capsula de fusion Potara de nova_gotan en smoke_f).
    dormir(2.5)
    if par.get("inventario", "1") == "1":   # la partida de prueba no tiene capsulas: 1 de cada ID (u8 por ID en 0x824BA110 + 0x2AFE9, como DarCapsulaB3)
        h = K32.OpenProcess(0x0438, False, j.proc.pid)
        if h:
            dato = bytes([1]) * 597
            n = ctypes.c_size_t(0)
            ok = K32.WriteProcessMemory(ctypes.c_void_p(h), ctypes.c_void_p(GBASE + 0x824BA110 + (-0x10 if os.environ.get('DBZ3_TEST_PANTALLA_EU') == '1' else 0) + 0x2AFE9 + 1), dato, len(dato), ctypes.byref(n))
            j.info(f"inventario de prueba: 597 capsulas, escrito={bool(ok)} ({n.value} bytes)")
            K32.CloseHandle(h)
    j.tecla("S", 1200)
    j.tecla("Space", 0)
    j.esperar_pantalla([14], 10)
    dormir(2.5)
    j.tecla("Space", 8000)
    j.tecla("Space", 5000)
    j.tecla("S", 2000)
    j.tecla("S", 2000)
    j.tecla("Space", 5000)
    j.tecla("Space", 4000)
    _tactics_reducir(j, "e0")
    if par.get("afs"):                      # 1/11: ficheros AFS que el juego tiene abiertos por ranura (descriptores de 380 B en *0x823863E0, ruta en +194) e idioma efectivo
        u32 = lambda a: int.from_bytes(leer(j.h, GBASE + a, 4) or b"\0\0\0\0", "big")
        tabla = u32(0x823863E0)
        j.info(f"AFS tabla={tabla:08X} cursor(25532)={u32(0x823863BC):08X}")
        for r in range(0, 8):
            ruta = (leer(j.h, GBASE + tabla + 380 * r + 194, 64) or b"").split(b"\0")[0].decode("latin1")
            j.info(f"  ranura {r}: {ruta!r}")
    if par.get("diag"):                     # 1/11 subFusion: estado del editor y registros #SKC de las capsulas nuevas
        u32 = lambda a: int.from_bytes(leer(j.h, GBASE + a, 4) or b"\0\0\0\0", "big")
        for dir_ed in (0x8247971C, 0x8247970C):
            ed = u32(dir_ed)
            j.info(f"editor {dir_ed:08X} -> {ed:08X}")
            if 0x40000000 <= ed < 0xA0000000:
                st = ed + 68
                inv = u32(st + 44)
                j.info(f"  st={st:08X} char={u32(st + 28)} pestana={u32(st + 36)} inv={inv:08X} lista n={u32(st + 188)}")
                if inv:
                    j.info("  inv[590..600]=%s" % list(leer(j.h, GBASE + inv + 590, 11) or b""))
        hdr = u32(0x82375608); recs = u32(0x8237560C)
        j.info(f"SKC hdr={hdr:08X} count={u32(hdr + 0x10)} recs={recs:08X}")
        for cid in (594, 595, 596, 597):
            j.info(f"  rec {cid}: {(leer(j.h, GBASE + recs + 40 * cid, 40) or b'').hex()}")
    for k in range(1, 41):                  # baja por la lista de Habilidades hasta el final (las capsulas nuevas, como la Fusion/Potara, van detras)
        j.tecla("S", 250)
        if k in (10, 20, 30, 40):
            _tactics_reducir(j, f"e0_s{k}")
    if par.get("diag"):
        u32 = lambda a: int.from_bytes(leer(j.h, GBASE + a, 4) or b"\0\0\0\0", "big")
        st = u32(0x8247971C) + 68
        blk = st + 76
        vis = [int.from_bytes((leer(j.h, GBASE + blk + 8 + 2 * q, 2) or b"\xff\xff"), "big") for q in range(9)]
        j.info(f"tras bajar: desplaz={u32(blk)} cursor={u32(blk + 4)} visibles={vis} total(+26)={int.from_bytes(leer(j.h, GBASE + blk + 26, 2) or b'', 'big')} total(st+102)={int.from_bytes(leer(j.h, GBASE + st + 102, 2) or b'', 'big')}")
    for i, k in enumerate(["A", "A", "A", "D", "D", "D", "D", "D", "Q", "E", "E"]):
        j.tecla(k, 1200)
        if i % 2 == 0 or i > 6:
            _tactics_reducir(j, f"e{i + 1}_{k}")


ESCENARIOS["editar_habilidades"] = ("1/11: Duelo > rueda > Editar Habilidades (bandeja de capsulas con nombres; --par idioma=4 frances)",
                                    lambda p: ({"REX_DBZ3_LANGUAGE": p["idioma"]} if p.get("idioma") else {}), _editar_habilidades)


def _afs_idioma(j, par):
    # 1/11: que fichero AFS localizado tiene el juego en la ranura 1 con el idioma pedido (--par idioma=N; --env REX_DBZ3_REGION / REX_DBZ3_GAME_DIR para la imagen EU)
    dormir(3)
    u32 = lambda a: int.from_bytes(leer(j.h, GBASE + a, 4) or bytes(4), "big")
    tabla = u32(0x823863E0)
    for r in range(0, 5):
        ruta = (leer(j.h, GBASE + tabla + 380 * r + 194, 64) or b"").split(bytes(1))[0].decode("latin1")
        j.info(f"AFS idioma={par.get('idioma', '-')} ranura {r}: {ruta!r}")
    if par.get("tabla") == "1":
        w = leer(j.h, GBASE + 0x82375600, 0x60) or bytes(0x60)
        j.info("tabla US 82375600: " + " ".join(f"{int.from_bytes(w[i:i + 4], 'big'):08X}" for i in range(0, 0x60, 4)))
    if par.get("barrido") == "1":           # localiza las cadenas de ruta y las tablas de punteros a ellas (1/11: de donde sale la ranura 1)
        heap = bytearray()
        for ini in range(0x82000000, 0x82800000, 0x100000):
            heap += leer(j.h, GBASE + ini, 0x100000) or bytes(0x100000)
        base0 = 0x82000000
        cad = {}
        for m in re.finditer(rb"/usr/data_[a-z]+\.afs", bytes(heap), re.I):
            cad[base0 + m.start()] = m.group().decode()
        j.info(f"cadenas: { {hex(k): v for k, v in cad.items()} }")
        for dir_, nom in cad.items():
            pat = dir_.to_bytes(4, "big")
            k = heap.find(pat)
            while k >= 0:
                j.info(f"  puntero a {nom} en {base0 + k:08X}")
                k = heap.find(pat, k + 1)


ESCENARIOS["afs_idioma"] = ("1/11: ranura 1 de AFS segun idioma (imagen US/EU)",
                            lambda p: ({"REX_DBZ3_LANGUAGE": p["idioma"]} if p.get("idioma") else {}), _afs_idioma)


def _goku_ui_rueda(j, par):
    # 1/11 subFusion: Goku UI (celda nueva, tras_casilla = 0: va justo detras de Goku en la rueda). Duelo > 1P VS COM > rueda con el cursor en
    # Goku; se gira con --par dir=D (n pasos, por defecto 1) hasta la celda de Goku UI. Capturas 0,5: antes y despues del giro.
    dormir(2.5)
    j.tecla("S", 1200)
    j.tecla("Space", 0)
    j.esperar_pantalla([14], 10)
    dormir(2.5)
    j.tecla("Space", 8000)       # 1P VS COM: abre la rueda de seleccion con el cursor de 1P en Goku
    _tactics_reducir(j, "w0_inicio")
    for i in range(int(par.get("pasos", "1"))):
        j.tecla(par.get("dir", "D"), 1500)
        _tactics_reducir(j, f"w{i + 1}_{par.get('dir', 'D')}")
    for i in range(int(par.get("elegir", "0"))):   # elegir=N: N confirmaciones seguidas (celda, opciones, COM, ...), captura tras cada una
        j.tecla("Space", 3500)
        _tactics_reducir(j, f"w_c{i + 1}")


ESCENARIOS["goku_ui_rueda"] = ("1/11: llegar a la celda de Goku UI en la rueda del Duelo (smoke_e; --par dir=D pasos=1 elegir=1)",
                               lambda p: {}, _goku_ui_rueda)   # la rueda de 1P ya esta activa al abrir la pantalla; con elegir=1 un Space confirma la celda

def _ver_rueda_id(j, par):
    # 1/11 verificar: mueve el cursor de 1P por la rueda (dir=S|W) hasta que el log diga "casilla nueva -> id N" (--par id=N) y captura.
    dormir(2.5)
    j.tecla("S", 1200)
    j.tecla("Space", 0)
    j.esperar_pantalla([14], 10)
    dormir(2.5)
    j.tecla("Space", 8000)
    meta = par.get("id", "23")
    d = par.get("dir", "S")
    for i in range(int(par.get("max", "16"))):
        if re.search(rf"casilla nueva -> id {meta}", j.texto_log()):
            break
        j.tecla(d, 1300)
    else:
        raise Fallo(f"el cursor no llego al id {meta}")
    dormir(1.5)
    j.captura("v_celda")
    _tactics_reducir(j, "v_celda_r")


ESCENARIOS["ver_rueda_id"] = ("1/11: cursor de 1P hasta el id N de una casilla nueva y foto (--par id=23 dir=S max=16)",
                              lambda p: {}, _ver_rueda_id)

def _ver_satan(j, par):
    # 1/11 verificar: Leyenda de Mr. Satan desde el paso N (desde=1), sin ring out; DBZ3_TEST_ULT=1 pulsa P+K+G+E (High Tension y definitiva).
    # Fotos cada 4 s durante el combate. Dificultad con --env DBZ3_TEST_PASARELA=auto,seg=8,desde=1,dificultad=N.
    j.log(r"pasarela: prueba: disponible true; empieza", 90)
    j.log(r"hub: combate nativo", 90)
    j.log(r"pasarela: paso \d+ estado del combate 4", 90)
    for i in range(int(par.get("fotos", "8"))):
        dormir(float(par.get("paso", "4")))
        j.captura(f"s{i}")


ESCENARIOS["ver_satan"] = ("1/11: Leyenda de Satan, combate con DBZ3_TEST_ULT=1 y fotos (--par fotos=8 paso=4; dificultad por --env)",
                           lambda p: {"DBZ3_TEST_PASARELA": f"auto,seg=8,desde={p.get('desde', '1')},dificultad={p.get('dif', '0')}",
                                      "DBZ3_SIN_CINE": "1", "DBZ3_COMBATE_SONDA": "1",
                                      **({} if p.get("forma") == "1" else {"DBZ3_TEST_ULT": "1"}),
                                      **({"DBZ3_TEST_FORMAS": "1", "DBZ3_TEST_PKG": "1"} if p.get("forma") == "1" else {}),
                                      "DBZ3_PS2_GAMES": r"D:\DBZ3HD\ps2_games"}, _ver_satan)


def _goku_ui_aura(j, par):
    # 1/11 subFusion: aura de Goku UI (aura = 4021, aura_color #80B3FF) al entrar en modo hiper (P+K+G+E de DBZ3_TEST_ULT: explosion de aura).
    # Fotos 0,5 cada 0,4 s desde el primer P+K+G+E.
    j.log(r"tag: empieza un combate", 90)
    _esperar_pelea(j)
    j.log(r"fusion: prueba: P\+K\+G\+E", 30)
    for i in range(int(par.get("fotos", "10"))):
        dormir(float(par.get("paso", "0.4")))
        _tactics_reducir(j, f"a{i:02d}")


ESCENARIOS["goku_ui_aura"] = ("1/11: aura de Goku UI al entrar en modo hiper (smoke_e; --par ids=50,7,2 fotos=10 paso=0.4)",
                              lambda p: {"DBZ3_TEST_BATTLE": p.get("ids", "50,7,2"), "DBZ3_TEST_ULT": "1"}, _goku_ui_aura)


# HEROE-01 (11/11): heroe EXPORTADO (mods/heroe_rueda_uno, donante Goku) con su nombre en la rueda y combate completo.
_HEROE01_MOD = "heroe_rueda_uno"
_HEROE01_FICHA = ("cuerpo=0;traje=0;partes=0,0,0|0,0,0|0,0,0|0,0,0;pelo=1;c1=0,0,0;c2=0,0,0;logo=0;scouter=0;"
                  "nombre=Rueda Uno;donante=0;capsulas=6,10")


_XV2_RAZAS = ("HUM", "HUF", "NMC", "FRI", "MAM", "MAF")


def _prep_heroe_exportado(j, par, env):
    # exporta (una vez) con vista_heroe.py --exportar, monta el roster de la copia y saca del roster generado su id y la
    # textura de su rotulo; el nombre del roster debe ser el de la receta (si no, el fallo es del generador, no del juego)
    # XV2RAZAS (13/11): --par xv2=HUM|HUF|NMC|FRI|MAM|MAF exporta un heroe de piezas XV2 de esa raza (siempre de nuevo: el
    # conversor cambia) con sus transformaciones; el exportado anterior se aparta a la carpeta de la prueba (no se borra).
    global _HEROE01_MOD
    mods = j.dest / "mods"
    ficha, extra = _HEROE01_FICHA, {}
    if par.get("propio") == "1":   # CAC-07: el heroe que dejo el creador al Confirmar (mods/heroe_propio), sin exportar otro
        cid = tomllib.loads((mods / "roster_ids.toml").read_text(encoding="utf-8"))["ids"]["heroe_propio"]
        par["_id"] = cid
        print(f"  heroe propio: id {cid}, ficha {(mods / 'heroe_propio' / 'ficha.txt').read_text(encoding='utf-8')[:160]}",
              flush=True)
        _heroe_env_combate(par, env, cid)
        return
    if par.get("xv2"):
        raza = par["xv2"].upper()
        _HEROE01_MOD = "heroe_xv2_" + raza.lower()
        ficha = ("cuerpo=%d;traje=0;partes=0,0,0|0,0,0|0,0,0|0,0,0|0,0,0|0,0,0;"
                 "xv2=bust:300,pants:300,boots:300,rist:300,cara:1,pelo:1,ojos:1;pelo=0;c1=0,0,0;c2=0,0,0;logo=0;scouter=0;"
                 "nombre=XV2 %s;donante=%d;capsulas=6,10" % (110 + _XV2_RAZAS.index(raza), raza, int(par.get("donante", "0"))))
        extra = {"DBZ3_CAC_XV2": "1"}
        if par.get("piezas_xv2"):
            ficha = ficha.replace("bust:300,pants:300,boots:300,rist:300,cara:1,pelo:1,ojos:1", par["piezas_xv2"])
        for clave in ("partes", "c1", "c2"):
            if clave in par:
                ficha = re.sub(r"(?<=;)" + clave + r"=[^;]*", lambda _m, k=clave: k + "=" + par[k], ficha)
        if "DBZ3_TEST_XV2_COLA_ANIMADA" in env:
            extra["DBZ3_XV2_COLA_ANIMADA"] = env["DBZ3_TEST_XV2_COLA_ANIMADA"]
        for viejo in mods.glob(_HEROE01_MOD + "*"):
            shutil.move(str(viejo), str(j.run / ("apartado_" + viejo.name)))
    elif par.get("cuerpo"):   # R23 CAC: --par cuerpo=ID [donante=ID] [traje=N]: heroe B3 nativo de ese cuerpo (con su estilo por defecto)
        c = int(par["cuerpo"])
        _HEROE01_MOD = "heroe_cuerpo_%d" % c
        ficha = (_HEROE01_FICHA.replace("cuerpo=0;traje=0", "cuerpo=%d;traje=%d" % (c, int(par.get("traje", "0"))))
                 .replace("donante=0", "donante=%d" % int(par.get("donante", c))).replace("Rueda Uno", "Cuerpo %d" % c)
                 .replace("pelo=1", "pelo=%d" % int(par.get("pelo", "0"))))   # pelo: peinado del creador (PELOS_NATIVOS)
        for clave in ("partes", "c1", "c2"):   # CAC-03: --par partes=h,s,v|h,s,v|... (colores de Parte 1-4 sobre el cuerpo nativo)
            if clave in par:
                ficha = re.sub(r"(?<=;)" + clave + r"=[^;]*", lambda _m, k=clave: k + "=" + par[k], ficha)
        ficha += "".join(";%s=%s" % (k, par[k]) for k in ("b3_torso", "b3_piernas", "b3_guantes", "b3_botas", "ocultar", "capa1", "capa2", "capa3", "capa4", "orig1", "orig2", "orig3", "orig4")
                         if k in par)   # CAC-05: piezas B3 de otros (aprobadas en este cuerpo_traje); CAC-07: tiras ocultas
        for viejo in mods.glob("heroe_cuerpo_*"):   # todos: cada uno es un luchador y la rueda tiene plazas contadas
            shutil.move(str(viejo), str(j.run / ("apartado_" + viejo.name)))
    if not (mods / _HEROE01_MOD).is_dir():
        salida = j.run / "vista_heroe"
        salida.mkdir(parents=True, exist_ok=True)
        r = subprocess.run([sys.executable, "-X", "utf8", str(R / "mod center hd" / "cac" / "vista_heroe.py"), "--juego", str(j.dest),
                            "--us", str(R / "us"), "--salida", str(salida), "--ficha", ficha, "--exportar", "1"],
                           capture_output=True, text=True, errors="replace", timeout=900, env=dict(os.environ, **extra))
        (j.run / "prep_exportar.log").write_text((r.stdout or "") + (r.stderr or ""), encoding="utf-8", errors="replace")
        if r.returncode != 0 or not (mods / _HEROE01_MOD).is_dir():
            raise Fallo(f"exportar el heroe fallo ({r.returncode}): {(r.stderr or r.stdout)[-300:]}")
    r = subprocess.run([sys.executable, str(R / "mod center hd" / "roster_build.py"), "construir", "--mods", str(mods)],
                       capture_output=True, text=True, errors="replace", timeout=900)
    (j.run / "prep_roster.log").write_text((r.stdout or "") + (r.stderr or ""), encoding="utf-8", errors="replace")
    if r.returncode != 0:
        raise Fallo(f"roster_build fallo: {(r.stderr or r.stdout)[-300:]}")
    cid = tomllib.loads((mods / "roster_ids.toml").read_text(encoding="utf-8"))["ids"].get(_HEROE01_MOD)
    fila = next((p for p in tomllib.loads((mods / "_roster" / "roster.toml").read_text(encoding="utf-8")).get("personaje", [])
                 if p.get("id") == cid), None)
    if cid is None or fila is None or len(fila.get("rotulo", [])) != 5:
        raise Fallo(f"{_HEROE01_MOD} sin id o sin rotulo en el roster (id {cid})")
    receta = tomllib.loads((mods / _HEROE01_MOD / "receta.toml").read_text(encoding="utf-8"))["receta"]["nombre"]
    if fila["nombre"] != receta.upper():
        raise Fallo(f"el roster nombra al exportado '{fila['nombre']}' y la receta '{receta}'")
    if "forma_final" in par and cid > 104:
        # El salto de combate del arnés usa ID guest, no el ID lógico del
        # exportado. Préstamo de una plaza libre en la copia aislada.
        archivo = mods / "_roster" / "roster.toml"
        original = archivo.read_bytes()
        ocupadas = {p["id"] for p in tomllib.loads(original.decode("utf-8")).get("personaje", [])}
        plaza = next((i for i in range(62, 43, -1) if i not in ocupadas), None)
        if plaza is None:
            raise Fallo("Sin plaza guest libre para probar el exportado")
        parche, n = re.subn(rb"(?m)^id = " + str(cid).encode() + rb"(?=\r?$)",
                            f"id = {plaza}".encode(), original)
        if n != 1:
            raise Fallo("Fila del exportado ausente o ambigua en el roster")
        cerrar = j.cerrar

        def restaurar():
            try:
                cerrar()
            finally:
                archivo.write_bytes(original)

        j.cerrar = restaurar
        archivo.write_bytes(parche)
        cid = plaza
    par["_id"], par["_rotulo"] = cid, int(fila["rotulo"][0])
    print(f"  heroe exportado: id {cid}, nombre {fila['nombre']}, rotulo tex {par['_rotulo']}", flush=True)
    if par.get("fase", "rueda") == "rueda":
        env["DBZ3_NAMES_DIAG"] = "1"   # select_ext.cpp: "APLICA casilla .. id .. rotulo .." al posarse en una casilla nueva
    else:
        _heroe_env_combate(par, env, cid)


def _heroe_env_combate(par, env, cid):
    fase = par.get("fase")
    env["DBZ3_TEST_BATTLE"] = f"{cid},7,2"
    if fase == "esp":
        env.update(DBZ3_TEST_ESP="9", DBZ3_COMBATE_SONDA="1")
    elif fase == "ult":
        env["DBZ3_TEST_ULT"] = "1"
    elif fase == "forma":
        env.update(DBZ3_TEST_FORMAS="1", DBZ3_TEST_PKG="1")
        if par.get("cada") == "1":
            env["DBZ3_TEST_FORMAS_PAUSA"] = par.get("pausa", "5000")
            env["DBZ3_TEST_FORMAS_INICIO"] = par.get("inicio", "20000")
            env["DBZ3_TEST_BATTLE_ESPERA"] = par.get("espera", "12000")   # ms: el arnes ve el menu antes del combate
        if par.get("fotos"):   # CACPIEZAS: idem con --par fotos (sin espera, un combate de 30 s acababa antes de la 1.a foto)
            env["DBZ3_TEST_BATTLE_ESPERA"] = par.get("espera", "12000")


def _heroe_exportado(j, par):
    cid, fase = par["_id"], par.get("fase", "rueda")
    if fase == "rueda":   # Duelo > 1P VS COM; el exportado va tras Goku (tras_casilla 0): el cursor gira hasta su id
        dormir(2.5)
        j.tecla("S", 1200)
        j.tecla("Space", 0)
        j.esperar_pantalla([14], 10)
        dormir(2.5)
        j.tecla("Space", 8000)
        pat = rf"names: APLICA casilla (\d+) id {cid} alias (\d+) rotulo (-?\d+) -> entrada tbl\[\d+\] (cambiada|SIN ROTULO)"
        for _ in range(int(par.get("max", "40"))):
            m = re.search(pat, j.texto_log())
            if m:
                break
            j.tecla(par.get("dir", "S"), 1300)
        else:
            raise Fallo(f"el cursor no llego al id {cid}")
        dormir(1.5)
        j.captura("r_celda")
        _tactics_reducir(j, "r_celda_r")
        if m.group(4) != "cambiada" or int(m.group(3)) != par["_rotulo"]:
            raise Fallo(f"rotulo del id {cid}: {m.group(0)} (se esperaba la textura {par['_rotulo']})")
        j.info(f"HEROE-01 rueda: id {cid} con su rotulo (textura {m.group(3)}, alias {m.group(2)})")
        return
    if fase == "forma" and "forma_final" in par:
        final = int(par["forma_final"])
        if not 0 <= final <= 7:
            raise Fallo("forma_final debe estar entre 0 y 7")
        if par.get("fotos"):   # CACPIEZAS: --par fotos=SEG: foto cada 1.5 s (el log llega tarde; cuerpos de 1 forma acaban pronto)
            fin, n = time.time() + float(par["fotos"]), 0
            while time.time() < fin:
                j.captura("p_%03d" % n)
                n += 1
                dormir(1.5)
            return
        j.log(r"tag: empieza un combate", 120)
        # TestTick registra cambios sólo en el estado de pelea real. El puntero
        # fijo de _esperar_pelea no vio ese estado en el salto desde el HUB.
        dormir(6)
        if par.get("pelo_vistas") == "1":
            # Vitrina a x1: cuatro cuartos de vuelta durante la pausa inicial.
            j.log(r"cine: vitrina empieza \(vuelta 8\.0 s", 90)
            dormir(8.0)
            t0 = time.monotonic()
            for toma in range(4):
                time.sleep(max(0.0, t0 + 2.0 * toma - time.monotonic()))
                _tactics_reducir(j, f"pelo_vista_{toma}")
        elif par.get("pelo_solo_final") != "1":
            _tactics_reducir(j, "i1572_base")
        for n in range(1, final + 1):
            j.log(rf"formas: prueba: sube a la forma {n}\b", 90)
        j.log(rf"formas: prueba: tope en la forma {final} de \d+", 90)
        if final:
            _tactics_reducir(j, "i1572_ultima")
        return
    if par.get("cada") != "1":   # R23 CAC: con fotos cada 2 s no se espera nada (el log se vuelca al cerrar)
        j.log(r"tag: empieza un combate", 90)
        _esperar_pelea(j)
    if fase == "ult":
        j.log(r"combate: 15 definitiva [0-9A-F]+ del lado 1 \(capsula 10", 90)
        dormir(4)
        j.info(f"HEROE-01 combate: definitiva del id {cid}")
        return
    if fase == "forma":   # HEROE-03: transformacion (P+K+G de prueba con el ki justo)
        if par.get("cada") == "1":   # R23 CAC: una foto por forma (DBZ3_TEST_FORMAS_PAUSA la deja quieta 5 s en cada una)
            # El log del juego se vuelca al disco al cerrar: no se puede seguir en vivo. Fotos cada 2 s (c_NNN.png); despues,
            # tools/pruebas_heroe/formas_fotos.py elige la de cada forma por la hora de "sube a la forma N" del dbz3.log.
            fin = time.time() + float(par.get("seg", "240"))
            n = 0
            while time.time() < fin:
                j.captura("c_%03d" % n)
                n += 1
                dormir(2.0)
            j.info(f"R23 CAC: {n} fotos cada 2 s")
        else:
            j.log(r"formas traza: lado 1 en la forma [1-9]", 90)
            dormir(3)
            _tactics_reducir(j, "f_forma")
        if par.get("tope") == "1":   # XV2RAZAS: tambien la ultima forma (la prueba sube con P+K+G hasta el tope)
            j.log(r"formas: prueba: tope en la forma", 120)
            dormir(1.5)
            j.captura("f_tope")
        j.info(f"HEROE-03 combate: el id {cid} se transforma")
        return
    csv = j.dest / "logs" / "combate_sonda.csv"
    fin = time.time() + float(par.get("seg", "90"))
    while time.time() < fin:   # especial = codigo 0x24A del lado 1 en la sonda
        filas = csv.read_text(encoding="utf-8", errors="replace").splitlines() if csv.is_file() else []
        if filas:
            cab = filas[0].split(",")
            col, cki = cab.index("1_codigo"), cab.index("1_ki")
            t = [f.split(",") for f in filas[1:] if len(f.split(",")) > max(col, cki)]
            n = [i for i, f in enumerate(t) if f[col] == "24A"]
            if n:   # HEROE-02: gasto de ki del especial = ki justo antes del primer 0x24A - el minimo del segundo siguiente
                ki0 = float(t[max(n[0] - 1, 0)][cki])
                gasto = ki0 - min(float(f[cki]) for f in t[n[0]:n[0] + 60])
                j.info(f"HEROE-01 combate: especial del id {cid} (0x24A en {len(n)} cuadros); HEROE-02 gasto de ki {gasto:.0f}")
                return
        dormir(2)
    raise Fallo(f"el id {cid} no lanzo la especial (sin 0x24A en la sonda)")


ESCENARIOS["heroe_exportado"] = ("HEROE-01: heroe exportado (mods/heroe_rueda_uno): --par fase=rueda (su rotulo bajo el cursor), "
                                 "fase=esp (especial 0x24A) o fase=ult (definitiva, capsula 10)",
                                  lambda p: {}, _heroe_exportado, _prep_heroe_exportado)

from cola_fri_r16 import registrar as _registrar_cola_fri
_registrar_cola_fri(globals())


# R16: recogida experimental; estas poses son relativas a la camara del juego,
# por lo que su numero no acredita un angulo anatomico ni una lamina aprobada.
_CAC_R16_RAZAS = {"namekiano": ("NMC", 11), "freezer": ("FRI", 27), "majin": ("MAM", 34)}
_CAC_R16_POSES = "0,0,0,0,0,45;-28,5,-18,-41,-13,45;0,5,-90,180,0,45;30,1,-16,41,-8,45"


def _cac_r16_prep(j, par, env):
    raza = par.get("raza", "namekiano").lower()
    if raza not in _CAC_R16_RAZAS:
        raise Fallo("raza debe ser namekiano, freezer o majin")
    xv2, rival = _CAC_R16_RAZAS[raza]
    par.update(xv2=xv2, fase="forma")
    _prep_heroe_exportado(j, par, env)
    env.update(DBZ3_TEST_BATTLE=f"{par['_id']},{rival},2",
               DBZ3_TEST_FREECAM=_CAC_R16_POSES)


def _cac_r16(j, par):
    j.log(r"tag: empieza un combate", 90)
    _esperar_pelea(j)
    j.log(r"camara libre: activa", 30)
    for i in range(4):
        (j.dest / "dbz3_freecam.req").write_text(str(i), encoding="ascii")
        j.log(rf"camara libre: prueba pose {i + 1} \(", 20)
        dormir(0.6)
        j.captura(f"cac_r16_pose_{i + 1}")
    if "prueba: tope en la forma 0 de 1" in j.texto_log():   # heroe de una sola forma: no hay transformacion que esperar
        j.info("R16: el heroe tiene 1 forma (tope 0 de 1): se omite la espera de transformacion")
    else:
        j.log(r"formas traza: lado 1 en la forma [1-9]", 90)
        j.captura("cac_r16_transformacion")
    j.info("R16: cuatro poses solicitadas y transformacion registrada; angulos y lamina pendientes de validar")


ESCENARIOS["cac_r16_experimental"] = (
    "R16: exporta XV2, combate con rival de su raza y recoge cuatro poses sin verificar angulos; --par raza=namekiano|freezer|majin",
    lambda p: {}, _cac_r16, _cac_r16_prep)


def _cac_r16_lamina_prep(j, par, env):
    if par.get("cuerpo"):   # CACPIEZAS 29/11: cuerpo B3 nativo (+ origN, piezas de raza) frente a su luchador nativo
        rival = int(par.get("rival", par["cuerpo"]))
        par.update(fase="lamina")
    else:
        raza = par.get("raza", "namekiano").lower()
        # Saiyan y humano comparten el cuerpo HUM de XV2; la lamina solo prueba aspecto.
        razas = dict(_CAC_R16_RAZAS, saiyan=("HUM", 0), humano=("HUM", 10))
        if raza not in razas:
            raise Fallo("raza debe ser saiyan, humano, namekiano, freezer o majin")
        xv2, rival = razas[raza]
        par.update(xv2=xv2, fase="lamina")  # no activa FORMAS/PKG: las fotos son de la forma base, sin ataques
    _prep_heroe_exportado(j, par, env)
    env.update(DBZ3_TEST_BATTLE=f"{par['_id']},{rival},2", DBZ3_TEST_FREECAM="0,0,0,0,0,45",
               DBZ3_TEST_FREECAM_LOG="2", DBZ3_TEST_FREECAM_HUD="1")
    if par.get("camara") == "nativa":
        env["DBZ3_TEST_FREECAM_SOLO_STRUCT"] = "1"


def _cac_r16_lamina(j, par):
    from cac_lamina_r16 import VISTAS, montar
    if Image is None:
        raise Fallo("la lamina necesita Pillow, igual que cac_lamina_r16.py")
    j.log(r"tag: empieza un combate", 90)
    _esperar_pelea(j)
    j.log(r"camara libre: activa", 30)
    j.log(r"combate: muneco en el lado 2 \(quieto\)", 10)
    dormir(1)
    _colocar(j, ["-55,0,0", "55,0,0"])
    dormir(0.6)
    mgr = int.from_bytes(leer(j.h, GBASE + 0x823D6CF4, 4), "big")
    datos, pares = [], [[] for _ in VISTAS]
    distancia, alto = float(par.get("distancia", "42")), float(par.get("alto", "10"))
    for lado, nombre in enumerate(("cac", "nativo")):
        actor = mgr + 2096 + 8240 * lado
        pie = struct.unpack(">3f", leer(j.h, GBASE + actor + 64, 12))
        giro = int.from_bytes(leer(j.h, GBASE + actor + 6052, 4), "big") & 65535
        # La guardia del modelo gira el torso 45 grados respecto a la direccion de desplazamiento.
        frente = giro * (2 * math.pi / 65536) + math.radians(float(par.get("azimut", "-45")))
        for i, vista in enumerate(VISTAS):
            # +90 = derecha anatomica (no la derecha de la pantalla). Igual distancia y altura para ambos.
            a = frente + i * math.pi / 2
            obj = (pie[0], pie[1] + alto, pie[2])
            ojo = (obj[0] + distancia * math.sin(a), obj[1], obj[2] + distancia * math.cos(a))
            ident = lado * 4 + i + 1
            pedido = "mirar %d %s 45" % (ident, " ".join(f"{v:.5f}" for v in (*ojo, *obj)))
            (j.dest / "dbz3_freecam.req").write_text(pedido, encoding="ascii")
            j.log(rf"camara libre: prueba mirar {ident} ojo", 20)
            dormir(0.5)
            foto = f"{nombre}_{vista}"
            j.captura(foto)
            pie_actual = struct.unpack(">3f", leer(j.h, GBASE + actor + 64, 12))
            if max(abs(a - b) for a, b in zip(pie_actual, pie)) > 0.02:
                raise Fallo(f"el personaje se movio durante la lamina en {foto}: {pie} -> {pie_actual}")
            with Image.open(j.run / (foto + ".png")) as im:
                minimo, maximo = im.convert("L").getextrema()
                if maximo - minimo < 24:
                    raise Fallo(f"captura vacia o negra en {foto}: luminancia {minimo}..{maximo}")
                pares[i].append(im.copy())
            matriz = struct.unpack(">16f", leer(j.h, GBASE + mgr + 0x60, 64))
            ojo_vista = [sum(ojo[k] * matriz[k * 4 + c] for k in range(3)) + matriz[12 + c]
                         for c in range(3)]
            if not all(math.isfinite(v) and abs(v) < 0.02 for v in ojo_vista):
                raise Fallo(f"la vista final no conserva el ojo pedido en {foto}: {ojo_vista}")
            datos.append(dict(personaje=nombre, vista=vista, pie=pie, giro=giro, ojo=ojo, objetivo=obj, fov=45,
                              matriz=matriz, ojo_en_vista=ojo_vista))
    if re.search(r"formas: prueba: P\+K|formas traza: lado 1 pide", j.texto_log()):
        raise Fallo("la sesion de lamina recibio una transformacion automatica")
    hoja = montar(pares, par.get("raza", "namekiano").lower())
    salida = j.run / "cac_lamina.png"
    with salida.open("xb") as f:
        hoja.save(f, format="PNG")
    (j.run / "cac_lamina_camaras.json").write_text(json.dumps(datos, indent=2), encoding="utf-8")
    j.info(f"R16: lamina automatica de 8 capturas, sin transformaciones: {salida} (angulos sujetos a revision visual)")


ESCENARIOS["cac_r16_lamina"] = (
    "R16: lamina CaC/B3 nativo, frente/derecha/espalda/izquierda; --par raza=saiyan|humano|namekiano|freezer|majin",
    lambda p: {"DBZ3_TEST_CFG": 'dbz3_combate_prueba_muneco="quieto";dbz3_cine_intro=false;dbz3_camara_sigue=false'},
    _cac_r16_lamina, _cac_r16_lamina_prep)


# HEROE-03 (11/11): importar desde el creador una receta AJENA con cuerpo de XV2 sin las piezas XV2 (aviso traducido) y
# pelear con el resultado. El boton Importar sale solo con dbz3_heroe_importar (apagado de serie): aqui se enciende en la copia.
_HEROE03_RECETA = """# HEROE-03: receta ajena con cuerpo de Xenoverse 2 (raza HUM): sin las piezas XV2 sale el heroe base de B3
version = 1
[receta]
nombre = "Receta Ajena"
donante = 0
capsulas = [6, 10]
usa_xv2 = true
ficha = "cuerpo=110;traje=0;partes=0,0,0|0,0,0|0,0,0|0,0,0|0,0,0|0,0,0;pelo=1;c1=0,0,0;c2=0,0,0;logo=0;scouter=0;nombre=Receta Ajena;donante=0;capsulas=6,10"
"""


def _prep_heroe_importar(j, par, env):
    if par.get("fase", "importar") == "importar":   # la receta, recien escrita: sale la primera de la lista
        (j.dest / "recetas_heroe").mkdir(exist_ok=True)
        (j.dest / "recetas_heroe" / "receta_ajena_hx03.toml").write_text(_HEROE03_RECETA, encoding="utf-8")
        return
    ids = tomllib.loads((j.dest / "mods" / "roster_ids.toml").read_text(encoding="utf-8"))["ids"]
    suyos = sorted((m for m in ids if re.fullmatch(r"heroe_receta_ajena(_\d+)?", m)), key=lambda m: (len(m), m))
    if not suyos or ids[suyos[-1]] is None:
        raise Fallo("no hay heroe importado (corre antes --par fase=importar)")
    par["_id"] = ids[suyos[-1]]
    print(f"  heroe importado: {suyos[-1]} id {par['_id']}", flush=True)
    _heroe_env_combate(par, env, par["_id"])


def _heroe_importar(j, par):
    if par.get("fase", "importar") != "importar":
        return _heroe_exportado(j, par)   # mismas fases de combate (esp, ult, forma)
    dormir(2.5)
    j.tecla("W", 1200)
    j.tecla("Space", 3500)                              # HUB
    for _ in range(5):
        j.tecla("S", 450)
    j.tecla("Space", 2500)                              # selector de retos
    for _ in range(3):
        j.tecla("S", 700)
    j.tecla("Space", 2500)                              # DBZ3_TEST_HEROE_ABRIR=2: entra directo en el creador
    j.tecla("W", 600)                                   # fila de botones
    for _ in range(5):                                  # 6.o boton: Importar
        j.tecla("D", 400)
    j.captura("a_boton_importar")
    j.tecla("Space", 1000)
    j.log(r"importar receta: [1-9]\d* recetas encontradas", 10)
    j.captura("b_lista")
    j.tecla("Space", 600)                               # la primera (la mas nueva): receta_ajena_hx03.toml
    j.log(r"importar receta: .*receta_ajena_hx03\.toml", 10)
    j.log(r"importar receta: ok \(mod heroe_receta_ajena(_\d+)?, id \d+\) -> .*(XV2|Xenoverse)", float(par.get("seg", "300")))
    dormir(1.0)
    j.captura("c_importado")


ESCENARIOS["heroe_importar"] = ("HEROE-03: creador > Importar una receta ajena con cuerpo XV2 y XV2 apagado (aviso traducido); "
                                "despues --par fase=esp|ult|forma pelea con el importado",
                                lambda p: ({"DBZ3_TEST_HEROE_ABRIR": "2", "DBZ3_CAC_XV2": "0",
                                            "DBZ3_TEST_CFG": "dbz3_heroe_importar=true"}
                                           if p.get("fase", "importar") == "importar" else {}),
                                _heroe_importar, _prep_heroe_importar)


def _tecnica_nombre(j, par):
    # 1/11: rotulo con el nombre de la tecnica al lanzarla (especial adelante D+Quote y atras A+Quote, como combate_ports.py); fotos 0,5 seguidas.
    # --par ids=50,7,2 idioma=4 (frances). El rotulo sale del banco #AZT del idioma elegido.
    j.log(r"tag: empieza un combate", 90)
    _esperar_pelea(j)
    dormir(2)
    for k in par.get("teclas", "D+Quote,A+Quote,Quote").split(","):
        j.tecla(k, 200)
        for i in range(3):
            dormir(0.6)
            _tactics_reducir(j, f"t_{k.replace('+', '')}_{i}")
        dormir(2.5)


ESCENARIOS["tecnica_nombre"] = ("1/11: nombre de las tecnicas al lanzarlas (--par ids=50,7,2 idioma=4 teclas=D+Quote,A+Quote)",
                                lambda p: dict({"DBZ3_TEST_BATTLE": p.get("ids", "0,7,2")}, **({"DBZ3_TEST_CAPS": p["caps"]} if p.get("caps") else {}),
                                               **({"REX_DBZ3_LANGUAGE": p["idioma"]} if p.get("idioma") else {})), _tecnica_nombre)


def _bu_absorbe(j, par):
    # 1/11: Bu absorbe (mod nova_bu_vegeta en la copia): ids 35,7: Bu (lado 1, con su capsula 123 equipada) lanza su definitiva con DBZ3_TEST_ULT, DBZ3_TEST_BU_ABS=0 fuerza
    # BU VEGETA; fotos 0,5 cada 1,5 s; el log dice absorbe / hereda N capsulas. --par idioma=4 (frances).
    j.log(r"tag: empieza un combate", 90)
    _esperar_pelea(j)
    for i in range(int(par.get("fotos", "16"))):
        dormir(1.5)
        _tactics_reducir(j, f"bu_{i:02d}")
    t = j.texto_log()
    for l in re.findall(r"dbz3 fusion: [^\r\n]*", t)[-8:]:
        j.info(l[:160])
    if not re.search(r"fusion: Bu \(lado \d\) conecta contra el id \d+: absorbe", t):
        raise Fallo("Bu no llego a absorber en la prueba")


ESCENARIOS["bu_absorbe"] = ("1/11: Super Bu absorbe a Vegeta (nova_bu_vegeta en smoke_f; --par idioma=4 frances; fotos=N)",
                            lambda p: dict({"DBZ3_TEST_BATTLE": p.get("ids", "35,7,2"), "DBZ3_TEST_ULT": "1", "DBZ3_TEST_BU_ABS": "0",
                                           "DBZ3_TEST_CAPS": p.get("caps", "123")},   # 1/11: sin la capsula 123 (definitiva de Bu) equipada la definitiva no sale (equipada false)
                                           **({"REX_DBZ3_LANGUAGE": p["idioma"]} if p.get("idioma") else {})), _bu_absorbe)


def _prep_mods_nova(nombres):
    # 1/11: instala (COPIA, no mueve) mods Nova del release en la copia de prueba y reconstruye su roster; no toca lo demas.
    def prep(j, par, env):
        dest = j.dest / "mods"
        for n in nombres:
            if not (dest / n).is_dir():
                shutil.copytree(R / "out" / "build" / "win-amd64-release" / "mods" / n, dest / n)
                print(f"  mod instalado en la copia: {n}", flush=True)
        r = subprocess.run([sys.executable, str(R / "mod center hd" / "roster_build.py"), "construir", "--mods", str(dest)],
                           capture_output=True, text=True, errors="replace", timeout=900)
        (j.run / "prep_roster.log").write_text((r.stdout or "") + (r.stderr or ""), encoding="utf-8", errors="replace")
        if r.returncode != 0:
            raise Fallo(f"roster_build fallo: {(r.stderr or r.stdout)[-300:]}")
    return prep


def _online_formatos(j, par):
    # 1/11: el panel ONLINE entero en 4:3 y 21:9 (se cambia el tamano de la ventana; menu, aviso y avanzados; capturas 0,5).
    dormir(8)
    h = j.enfocar()
    rw, rc = _RECT(), _RECT()
    U32.GetWindowRect(h, ctypes.byref(rw))
    U32.GetClientRect(h, ctypes.byref(rc))
    bx, by = (rw.right - rw.left) - rc.right, (rw.bottom - rw.top) - rc.bottom
    for nombre, w, hh in (("a169", 1280, 720), ("a43", 1024, 768), ("b219", 1280, 544)):
        U32.SetWindowPos(h, None, rw.left, rw.top, w + bx, hh + by, 0x0004 | 0x0010)
        dormir(2.0)
        r2 = _RECT()
        U32.GetClientRect(h, ctypes.byref(r2))
        j.info("%s: area cliente %dx%d" % (nombre, r2.right, r2.bottom))
        _online_flujo(j, nombre)


ESCENARIOS["online_formatos"] = ("Panel ONLINE en 4:3 y 21:9 (ventana redimensionada, capturas 0,5)", lambda p: {"DBZ3_TEST_MM": "pantalla", "DBZ3_NET_LOCAL": "1", "DBZ3_TEST_MM_PORT": "7791"}, _online_formatos)

def _sub_ui_formatos(j, par):
    # 1/11 subUI 1.5.6: select de personajes (que=sel), HUB con la fila Dragon Tactics (que=hub) o Kumite (que=kumite) en 16:9, 4:3 y 21:9 (capturas 0,5).
    que = par.get("que", "sel")
    if que == "pill":
        # estado de la pildora "Normal" sobre el titulo: pasos del select, 1P confirmado, cambio de traje (teclas 1/3 = L1/R1, W/S)
        _a_duelo(j)
        h = j.enfocar()
        rw, rc = _RECT(), _RECT()
        U32.GetWindowRect(h, ctypes.byref(rw))
        U32.GetClientRect(h, ctypes.byref(rc))
        bx, by = (rw.right - rw.left) - rc.right, (rw.bottom - rw.top) - rc.bottom
        for nombre, w, hh in (("16x9", 1280, 720), ("21x9", 1280, 544)):
            U32.SetWindowPos(h, None, rw.left, rw.top, w + bx, hh + by, 0x0004 | 0x0010)
            dormir(1.5)
            _tactics_reducir(j, "pill_" + nombre + "_0")
        for i, t in enumerate(par.get("teclas", "Space,Space,S,S,D,1,3,Backspace").split(",")):
            j.tecla(t, 1800)
            for nombre, w, hh in (("16x9", 1280, 720), ("21x9", 1280, 544)):
                U32.SetWindowPos(h, None, rw.left, rw.top, w + bx, hh + by, 0x0004 | 0x0010)
                dormir(0.8)
                _tactics_reducir(j, "pill_%s_%d_%s" % (nombre, i + 1, t))
        return
    if que == "sel":
        _a_duelo(j)
        for _ in range(int(par.get("n", "2"))):
            j.tecla("Space", 3500)
    else:
        dormir(2.5)
        j.tecla("W", 1200)
        j.tecla("Space", 3500)                          # HUB (cursor en Tag Team)
        if que == "hub":
            j.tecla("W", 600)                           # de la primera pasa a la ultima: Dragon Tactics
        else:
            for _ in range(5):
                j.tecla("S", 450)
            j.tecla("Space", 2500)                      # selector del Kumite
    h = j.enfocar()
    rw, rc = _RECT(), _RECT()
    U32.GetWindowRect(h, ctypes.byref(rw))
    U32.GetClientRect(h, ctypes.byref(rc))
    bx, by = (rw.right - rw.left) - rc.right, (rw.bottom - rw.top) - rc.bottom
    for nombre, w, hh in (("a_16x9", 1280, 720), ("b_4x3", 1024, 768), ("c_21x9", 1280, 544)):
        U32.SetWindowPos(h, None, rw.left, rw.top, w + bx, hh + by, 0x0004 | 0x0010)
        dormir(2.0)
        _tactics_reducir(j, que + "_" + nombre)


ESCENARIOS["sub_ui_formatos"] = ("1/11 subUI: select / HUB (que=hub) / Kumite (que=kumite) en 16:9, 4:3 y 21:9 (--par n=2 pulsaciones de Space en el select; capturas 0,5)", lambda p: {}, _sub_ui_formatos)



def _env_online_mm(p):
    e = {"DBZ3_TEST_MM": "1", "DBZ3_NET_LOCAL": "1", "DBZ3_NET_SUMAS": "1", "DBZ3_TEST_MM_URL": p["url"],
         "DBZ3_TEST_MM_PORT": p.get("puerto", "7777"), "DBZ3_TEST_MM_TOPIC": p.get("topic", "t1")}
    if os.environ.get("DBZ3_NET_RUEDA"):
        e["DBZ3_NET_RUEDA"] = "1"
    if p.get("reccaps"):
        e["DBZ3_TEST_REC_CAPS"] = p["reccaps"]   # 1 contra 1: simula la lista Custom de la rueda, distinta en cada copia
    if os.environ.get("DBZ3_TEST_SIN_NORMAL"):
        e["DBZ3_TEST_SIN_NORMAL"] = "1"
    if p.get("caps"):
        e["DBZ3_TEST_CAPS_ONLINE"] = p["caps"]
        e["DBZ3_RB_SELECT"] = "900"   # SELECT por guion: relevo real del anfitrion y, a media vuelta, del invitado
    if p.get("equipo1"):
        e["DBZ3_NET_TEAM"] = p["equipo1"]
        e["DBZ3_TEST_MM_TEAM2"] = p["equipo2"]
    if p.get("solo") != "1" and not os.environ.get("DBZ3_NET_RUEDA"):
        e.update(DBZ3_RB_SCRIPT="1", DBZ3_TEST_OCULTO="0", DBZ3_TEST_TURBO="1")   # pelea con guion hasta el fin
    return e


ESCENARIOS["online_mm"] = ("Matchmaking: busca partida sola (dos copias, servicio falso o real; `online-mm`)", _env_online_mm, _online_mm)


def online_mm(copias=("rb_a", "rb_b"), url=None, topic="t1", retraso=12, solo=False, caida=False, topic_b=None, cancel=False, equipos=None):
    """Dos juegos buscan partida contra un ntfy falso local (o `url`). B arranca `retraso` s despues de A (retraso 0 = carrera
    de dos que anuncian a la vez, con puertos distintos). solo: una sola copia. topic_b distinto = hash distinto (no empareja)."""
    sys.path.insert(0, str(R / "tools"))
    import ntfy_fake
    fin_espera = time.monotonic() + 3600   # como online-rb: no arrancar un lado si el otro no cabe
    while len(copias) > 1 and not (solo or caida) and time.monotonic() < fin_espera:
        for plaza in (PLAZAS / "plaza1", PLAZAS / "plaza2"):
            if plaza.exists():
                _recuperar_plaza_huerfana(plaza)
        if sum((PLAZAS / f"plaza{i}").exists() for i in range(1, VENTANAS + 1)) <= VENTANAS - 2 and not PLAZAS.with_name("_compilando").exists():
            break
        time.sleep(5)
    srv = None
    if url is None:
        srv = ntfy_fake.Servidor(0 if not caida else 0)
        url = f"http://127.0.0.1:{srv.puerto}"
        if caida:
            srv.cerrar()   # servicio caido: nadie responde en ese puerto
    try:
        def lado(c, i):
            if i and retraso:
                time.sleep(retraso)
            return correr(c, "online_mm", (), None,
                          dict(url=url, topic=(topic_b if (i and topic_b) else topic), puerto=str(7777 + i),
                               **({"equipo1": equipos[i][0], "equipo2": equipos[i][1]} if equipos else {}),
                               **({"caps": equipos[i][2]} if equipos and len(equipos[i]) > 2 else {}),
                               **({"reccaps": equipos[i][3]} if equipos and len(equipos[i]) > 3 else {}),
                               solo="1" if (solo or caida or cancel or topic_b) else "0", cancel="1" if cancel else "0"), True)
        n = 1 if (solo or caida or cancel) else 2
        with ThreadPoolExecutor(n) as ex:
            res = [f.result() for f in [ex.submit(lado, c, i) for i, c in enumerate(copias[:n])]]
        print(tabla(res), flush=True)
        if srv:
            print("mensajes del servicio:", [(m[1], m[2]) for m in srv.mensajes], flush=True)
        return all(r["ok"] for r in res)
    finally:
        if srv and not caida:
            srv.cerrar()


def paralelo(pares, env_extra=(), copias=None, maxp=MAX_PARALELO):
    # dsB3: con UNA carpeta (o un solo .toml) se corren TODOS sus escenarios .toml, de `maxp` en `maxp`, cada uno
    # en su copia (por defecto smoke_a/b/c). Los ficheros que empiezan por "_" son plantillas y se saltan. Es el uso
    # de la fase de verificacion: `pruebas.py paralelo docs/14_frentes/escenarios_pruebas/final/ --max 3`.
    if len(pares) == 1:
        carpeta = Path(pares[0])
        if not carpeta.exists():
            carpeta = R / carpeta              # lanzado desde otra carpeta: la ruta se busca tambien en el proyecto
    else:
        carpeta = None
    if len(pares) == 1 and carpeta.exists():
        lista = ([carpeta] if carpeta.is_file() else
                 sorted(p for p in carpeta.glob("*.toml") if not p.name.startswith("_")))
        if not lista:
            raise SystemExit(f"no hay escenarios .toml en {carpeta}")
        tope = max(1, min(int(maxp), MAX_PARALELO))
        copias = list(copias or COPIAS_SMOKE)[:tope]
        if len(set(copias)) < len(copias):
            raise SystemExit("cada copia solo puede usarse una vez")
        res = []
        for i in range(0, len(lista), len(copias)):      # mas escenarios que copias: lotes seguidos reusando las copias
            lote = lista[i:i + len(copias)]
            print(f"== lote {i // len(copias) + 1}: {', '.join(p.stem for p in lote)}", flush=True)
            with ThreadPoolExecutor(len(lote)) as ex:
                res += [f.result() for f in [ex.submit(correr, c, str(e), env_extra) for c, e in zip(copias, lote)]]
        print(tabla(res), flush=True)
        return all(r["ok"] for r in res)
    trabajos = []
    for p in pares:
        esc, _, cop = p.partition("@")
        if not esc or not cop:
            raise SystemExit(f"formato esc@copia, recibido: {p}")
        trabajos.append((cop, esc))
    tope = MAX_PARALELO_N1 if _es_n1(env_extra) else MAX_PARALELO
    if len(trabajos) > tope:
        raise SystemExit(f"como maximo {tope} a la vez")
    if len({c for c, _ in trabajos}) < len(trabajos):
        raise SystemExit("cada copia solo puede usarse una vez")
    with ThreadPoolExecutor(len(trabajos)) as ex:
        res = [f.result() for f in [ex.submit(correr, c, e, env_extra) for c, e in trabajos]]
    print(tabla(res), flush=True)
    return all(r["ok"] for r in res)


# Bateria rapida: (escenario, instantanea, parametros). Las largas primero: asi el total es menor.
SMOKE = [
    ("tag_swap", "freezer_cap2", {"rafaga": "4"}),
    ("campana", _INSTANTANEA_FREEZER, {}),
    ("du_continuar", _INSTANTANEA_FREEZER, {"iter": "3"}),
    ("batalla", "freezer_cap2", {}),
    ("menu", "freezer_cap2", {}),
    # PM-25: Dragon Rogue (va encendido de serie). Guiones que se aislan solos (apartar rogue.toml/rpg.toml): resultado + Kami,
    # reto diario, dificultad + ventaja de Kami, pisos altos del Abismo y la pestana del Ranking.
    ("docs/14_frentes/escenarios_pruebas/modos_rogue_resultado.toml", None, {}),
    ("docs/14_frentes/escenarios_pruebas/modos_rogue_diario.toml", None, {}),
    ("docs/14_frentes/escenarios_pruebas/modos_rogue_dificultad.toml", None, {}),
    ("docs/14_frentes/escenarios_pruebas/modos_rogue_jefe_pisos.toml", None, {}),
    ("docs/14_frentes/escenarios_pruebas/modos_rogue_ranking.toml", None, {}),
]
COPIAS_SMOKE = ["smoke_a", "smoke_b", "smoke_c"]          # la bateria "todo" sigue con 3
def _iw_rafaga(j, par):
    # eIW2 5/11: rafaga de fotos en cuadros del juego desde que empieza un minijuego de disparo (DBZ3_TEST_MANOS15_RAFAGA="N paso").
    clave = par.get("clave", "0x7DE")
    j.log(rf"iwdisparo: juego {re.escape('0x%X' % int(str(clave), 0))} empieza", 150)
    n, paso = (int(x) for x in par.get("rafaga", "5 49").split())
    dormir(n * paso / 60.0 + 4)
    for p in sorted(j.dest.glob("dbz3_shot_*.bmp")):
        try:
            with Image.open(p) as im:
                im.save(j.run / (p.stem + ".png"))
        except Exception as e:                          # noqa: BLE001
            j.info(f"rafaga: {p.name} no se pudo copiar: {e}")


ESCENARIOS["iw_rafaga"] = ("eIW2: rafaga de fotos por cuadros desde el inicio de un disparo de IW (--par clave=0x7DE rafaga='5 49')",
                           lambda p: {"DBZ3_TEST_IWMINI": p.get("clave", "0x7DE") + ",auto",
                                      "DBZ3_TEST_MANOS15_RAFAGA": p.get("rafaga", "5 49"),
                                      "DBZ3_PS2_GAMES": r"E:/DBZ3HD_trabajo/_bancos_archivados/ps2_eu_iw_20261021"}, _iw_rafaga)

def _iw_ancho(j, par):
    # eIW3 5/11: pantalla ancha de CUALQUIER minijuego de IW: espera el log de arranque de su familia (botones R14, vuelo R12,
    # disparo, resto) y hace 3 fotos (0,5 / 4 / 8 s despues). Usar con --par ventana=WxH (1024x768, 1280x720, 2560x1080).
    clave = int(str(par.get("clave", "0x7D4")), 0)
    if clave in (0x7D4, 0x7D5, 0x7DA, 0x7DB, 0x7DC):
        llegada = r"r14: en juego"
    elif clave in (0x7D6, 0x7E0):
        llegada = r"terminado; empieza el vuelo"
    elif clave in (0x7D3, 0x7D7, 0x7D8, 0x7DE):
        llegada = rf"iwdisparo: juego 0x{clave:X} empieza"
    else:
        llegada = r"iwmini: entrada acabada"
    j.log(llegada, 120)
    for nombre, t in (("a_ini", 0.5), ("b_t4", 4), ("c_t8", 4)):
        dormir(t)
        j.captura(nombre)


ESCENARIOS["iw_ancho"] = ("eIW3: foto de cualquier minijuego de IW tras su arranque (--par clave=0x7D4 --par ventana=2560x1080)",
                          lambda p: {"DBZ3_TEST_IWMINI": p.get("clave", "0x7D4") + ",auto",
                                     "DBZ3_PS2_GAMES": r"E:/DBZ3HD_trabajo/_bancos_archivados/ps2_eu_iw_20261021"}, _iw_ancho)


def _eiw5_ready(j, par):
    # eIW5: fotos seguidas desde el log "r14: en juego" (READY/intro de los minijuegos de botones) para cotejar con inicio.png del original
    j.log(r"r14: en juego", 120)
    for i in range(int(par.get("n", "8"))):
        j.captura(f"r{i}")
        dormir(float(par.get("dt", "0.6")))


ESCENARIOS["eiw5_ready"] = ("eIW5: fotos seguidas tras el arranque de un minijuego de botones (--par clave=0x7DC n=8 dt=0.6)",
                            lambda p: {"DBZ3_TEST_IWMINI": p.get("clave", "0x7DC") + (",auto" if p.get("auto", "1") == "1" else ""),
                                       "DBZ3_TEST_QTE_LOG": "1",
                                       "DBZ3_PS2_GAMES": r"E:/DBZ3HD_trabajo/_bancos_archivados/ps2_eu_iw_20261021"}, _eiw5_ready)

COPIAS_N1 = COPIAS_SMOKE + ["smoke_d", "smoke_e", "smoke_f"]  # X0g: se crean copiando smoke_a (robocopy /XJ)
if os.environ.get("DBZ3_PRUEBAS_COPIAS"):   # X0h: copias propias de una linea (6 nombres separados por comas), sin pisar smoke_*
    COPIAS_N1 = os.environ["DBZ3_PRUEBAS_COPIAS"].split(",")
    COPIAS_SMOKE = COPIAS_N1[:3]


def tabla(res, total=None):
    out = ["", "== RESUMEN ==", f"{'':4}  {'prueba':<24} {'total':>7} {'menu':>6} {'cierre':>6}  detalle"]
    for r in res:
        menu = f"{r['menu']:5.1f}s" if r.get("menu") else "     -"
        cierre = f"{r['cierre']:5.1f}s" if r.get("cierre") is not None else "     -"
        cl = {"herramienta": "herram", "medida": "medida", "juego": "juego"}.get(r.get("clase"), "")
        estado = ("PASS (reintento)" if r.get("reintentado") else "PASS") if r["ok"] else "FAIL"
        out.append(f"{estado}{'[' + cl + ']' if cl else ''}  {r['nombre']:<24} {r['dur']:6.1f}s {menu} {cierre}  "
                   f"{r['msg'][:110]}".rstrip())
        for k in ("run_previo", "run") if not r["ok"] or r.get("reintentado") else ():   # INFRA-02: donde mirar sin repetir
            if r.get(k):
                out.append(f"      {'evidencia 1er intento' if k == 'run_previo' else 'evidencia'}: {r[k]}")
    if total is not None:
        out.append(f"{sum(r['ok'] for r in res)}/{len(res)} PASS en {total:.0f} s de reloj "
                   f"(suma de pruebas {sum(r['dur'] for r in res):.0f} s)")
    return "\n".join(out)


def comprobar_n0():
    """N0: las copias de la bateria 'todo' no llevan window_* (un tamano forzado rompe las capturas)."""
    malas = [c for c in COPIAS_SMOKE if (BASE / c / "dbz3_user.toml").exists()
             and re.search(r"^\s*window_(width|height)\s*=", (BASE / c / "dbz3_user.toml").read_text(encoding="utf-8", errors="replace"), re.M)]
    if malas:
        raise SystemExit(f"N0: {malas} llevan window_width/height en dbz3_user.toml; quitalas (se limpian solas al correr cualquier escenario en esa copia)")


BATERIA_EXE = PRUEBAS / "_bateria_por_exe.json"      # T1B mejora 2: {sha12 del exe: {fecha, ok, tabla}}


def sha_exe(exe=None):
    """sha256[:12] del exe de las pruebas ('' si no existe): dos compilaciones iguales comparten resultado."""
    h = hashlib.sha256()
    try:
        with open(exe or os.environ.get("DBZ3_PRUEBAS_EXE") or EXE, "rb") as fh:
            for b in iter(lambda: fh.read(1 << 22), b""):
                h.update(b)
    except OSError:
        return ""
    return h.hexdigest()[:12]


def bateria_previa(sha, ruta=None):
    """Entrada PASS de la bateria completa para este exe, o None. Solo la pasa el coordinador, una vez por exe."""
    try:
        e = json.loads((ruta or BATERIA_EXE).read_text(encoding="utf-8")).get(sha)
    except (OSError, ValueError):
        return None
    return e if sha and e and e.get("ok") else None


def bateria_anotar(sha, ok, tabla, ruta=None, arnes=None):
    ruta = ruta or BATERIA_EXE
    try:
        d = json.loads(ruta.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        d = {}
    d[sha] = {"fecha": datetime.now().isoformat(timespec="seconds"), "ok": bool(ok), "tabla": tabla, "arnes": arnes}
    ruta.parent.mkdir(parents=True, exist_ok=True)
    ruta.write_text(json.dumps(d, indent=1), encoding="utf-8")


def congelar_exe():
    """VEL-08: copia el exe de pruebas a exe_congelado/<sha12>/dbz3.exe y fija DBZ3_PRUEBAS_EXE: la bateria entera usa
    ese exe aunque otro carril compile. Si ya hay DBZ3_PRUEBAS_EXE no se toca. Se quedan los 5 mas recientes (el resto se mueve)."""
    if os.environ.get("DBZ3_PRUEBAS_EXE"):
        return Path(os.environ["DBZ3_PRUEBAS_EXE"])
    fin = time.monotonic() + 600
    src = EXE_ULTIMO if EXE_ULTIMO.is_file() else EXE_DUAL
    while src == EXE_DUAL and (PLAZAS.with_name("_compilando").exists() or not src.exists()) and time.monotonic() < fin:
        time.sleep(2)
    if not src.exists():
        raise SystemExit(f"no existe el exe {src}: compila primero")
    s = sha_exe(src)
    dst = EXES_CONGELADOS / s / "dbz3.exe"
    if not dst.is_file() or dst.stat().st_size != src.stat().st_size:
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)
    os.environ["DBZ3_PRUEBAS_EXE"] = str(dst)
    viejos = sorted((d for d in EXES_CONGELADOS.iterdir() if d.is_dir()), key=lambda d: d.stat().st_mtime)[:-5]
    for d in viejos:
        try:
            PAPELERA.mkdir(parents=True, exist_ok=True)
            shutil.move(str(d), str(PAPELERA / ("exe_congelado_" + d.name)))
        except OSError:
            pass
    print(f"exe congelado para la bateria: {dst} ({s})", flush=True)
    return dst


def todo(solo=None, maxp=MAX_PARALELO, env_extra=(), forzar=False):
    congelar_exe()
    sha = sha_exe()
    arnes = hashlib.sha256(json.dumps({
        "escenarios": [(n, snap, p, _huella_arnes(n)) for n, snap, p in SMOKE],
        "dlls": {n: _hash_archivo_memo(DLLS / n) for n in ("rexruntime.dll", "rexgpu-xenos.dll")},
    }, sort_keys=True).encode()).hexdigest()
    if not solo and not forzar and not env_extra:     # --solo, --env y --forzar siempre miden de verdad
        previa = bateria_previa(sha)
        if previa and previa.get("arnes") == arnes:
            print(f"BATERIA YA PASADA con este exe ({sha}) el {previa['fecha']}: se reutiliza el resultado, no se repite. "
                  f"Tabla: {previa.get('tabla')} (para repetirla igualmente: --forzar)", flush=True)
            return True
    comprobar_n0()
    lista = [s for s in SMOKE if not solo or s[0] in solo]
    if not lista:
        raise SystemExit(f"nada que correr; escenarios de la bateria: {', '.join(s[0] for s in SMOKE)}")
    faltan = sorted({i for _, i, _ in lista if i and not (INST / i / "user_data").exists()})
    if faltan:
        raise SystemExit(f"faltan instantaneas {faltan}: python tools\\pruebas.py biblioteca")
    libres = queue.Queue()
    n1 = _es_n1(env_extra)
    # PM modo rafaga: con --max > 3 hacen falta mas copias que smoke_a/b/c (COPIAS_N1 = a..f)
    for c in (COPIAS_N1 if (n1 or maxp > len(COPIAS_SMOKE)) else COPIAS_SMOKE)[:max(1, min(maxp, MAX_PARALELO_N1 if n1 else MAX_PARALELO))]:
        libres.put(c)

    pool, mias, cerrojo = list(COPIAS_N1), set(), threading.Lock()

    def uno(s):
        c = libres.get()
        with cerrojo:   # testopt: la copia smoke_* que no tenga dueno (otro agente en smoke_a no frena la bateria)
            c = next((x for x in pool if x not in mias and not (BASE / f"_en_uso_{x}").exists()), c)
            mias.add(c)
        try:
            return correr(c, s[0], env_extra, s[1], dict(s[2]), forzar)
        except (Exception, SystemExit) as e:          # copia ocupada, exe sin compilar...
            return {"ok": False, "nombre": f"{c}/{s[0]}", "dur": 0.0, "msg": str(e), "run": None,
                    "clase": clase_fallo(e, s[0], dict(s[2]))}
        finally:
            mias.discard(c)
            libres.put(c)

    t0 = time.time()
    with ThreadPoolExecutor(libres.qsize()) as ex:
        res = list(ex.map(uno, lista))
    txt = tabla(res, time.time() - t0)
    print(txt, flush=True)
    PRUEBAS.mkdir(parents=True, exist_ok=True)
    (PRUEBAS / f"{ts()}_todo.txt").write_text(txt + "\n", encoding="utf-8")
    ok = all(r["ok"] for r in res)
    if not solo and not env_extra and sha:
        bateria_anotar(sha, ok, str(PRUEBAS / f"{ts()}_todo.txt"), arnes=arnes)   # ni FAIL ni otro arnes se reutilizan
    return ok


def biblioteca(copia="smoke_a", seg=120):
    """Instantaneas de partida para las pruebas: perfil_nuevo (la que crea el juego en el primer arranque).
    freezer_cap2 se hizo a mano (ver docs/14_frentes/pruebas.md); todo_desbloqueado no se puede crear aun."""
    dest = BASE / copia
    preparar(dest)
    ud = dest / "user_data"
    if ud.exists():
        mover(ud, RESPALDO / f"{ts()}_{copia}_antes_de_perfil_nuevo")
    j = Juego(copia, "biblioteca_perfil_nuevo")
    j.sin_perfil_ok = True                              # aqui el perfil se crea desde cero
    try:
        j.lanzar({})
        j.info(f"menu principal en {j.arrancar(seg, titulo=('Return', 'W', 'Space')):.1f} s (perfil nuevo)")
        j.captura("menu_perfil_nuevo")
        time.sleep(3)                                   # que termine de escribir la partida nueva
    except Exception:
        j.captura_fallo()
        raise
    finally:
        j.cerrar()
        (j.run / "pantallas.txt").write_text("".join(f"{t:6.1f} s  {sc}\n" for t, sc in j.traza), encoding="utf-8")
    if not ud.exists():
        ud.mkdir()                                      # el juego no guardo nada: perfil vacio igualmente valido
    guardar_instantanea(copia, "perfil_nuevo")
    for n in ("perfil_nuevo", "freezer_cap2", "todo_desbloqueado"):
        print(f"  {n:<18} {'OK' if (INST / n / 'user_data').exists() else 'falta'}", flush=True)


_SRC_TEXTO = []
_PH = chr(1)                                    # sustituye a {} / %d de las cadenas de formato del codigo
_TOKEN = re.compile(r"(?<![A-Za-z0-9])(true|false|0x[0-9A-Fa-f]+|[0-9]+(?:[.][0-9]+)?|[0-9A-Fa-f]*[0-9][0-9A-Fa-f]*[A-Fa-f][0-9A-Fa-f]*)(?![A-Za-z0-9])")


def _texto_fuentes(*, normalizado=True):
    """VEL-06: cachea las fuentes crudas y, para logs, las fuentes con marcadores de formato."""
    if not _SRC_TEXTO:
        trozos = []
        for raiz in (R / "src", R / "rexglue-sdk-0.10" / "src"):
            for f in raiz.rglob("*"):
                if f.suffix.lower() in (".cpp", ".h", ".inl", ".hpp", ".cc", ".c") and f.is_file():
                    try:
                        trozos.append(f.read_text(encoding="utf-8", errors="replace"))
                    except OSError:
                        pass
        crudo = chr(10).join(trozos)
        _SRC_TEXTO.append(re.sub("0x" + _PH, _PH, re.sub(r"\{[^{}" + chr(10) + r"]*\}|%[-+0-9.#]*[a-zA-Z]", _PH, crudo)))
        _SRC_TEXTO.append(crudo)
    return _SRC_TEXTO[0 if normalizado else 1]


def _literal_log(regex):
    """Trozo literal mas largo de una regex de log (sin metacaracteres)."""
    trozos = [x for x in re.split(chr(92) * 2 + r".|[\[\](){}.*+?|^$]", regex) if x]
    return max(trozos, key=len) if trozos else ""


def _esta_en_src(lit, texto):
    """True si el literal sale en el codigo; true/false/numeros/hex del literal pueden ser un {} del formato."""
    if lit in texto:
        return True
    partes = _TOKEN.split(lit)                    # [texto, token, texto, token, ...]
    pat = "".join(re.escape(x) if i % 2 == 0 else "(?:" + _PH + "|" + re.escape(x) + ")" for i, x in enumerate(partes))
    if re.search(pat, texto):
        return True
    pal = lit.rsplit(None, 1)                     # ternaria: "prefijo: {}" + "empieza"/"no empieza"
    if len(pal) == 2 and pal[0] in texto and pal[1] in texto:
        return True
    pw = lit.split()                              # una o dos palabras del literal pueden ser un {} (p. ej. "al crear")
    for i in range(len(pw)):
        for n in (1, 2):
            if i == 0 and n >= len(pw):
                continue                              # todo el literal seria un {}: no prueba nada
            pat = " ".join([re.escape(x) for x in pw[:i]] + [_PH] + [re.escape(x) for x in pw[i + n:]])
            if re.search(pat, texto):
                return True
    return False


def _preflight_logs(regexes, avisos, fuente):
    from pruebas_testigos_log import hay_testigo

    texto = _texto_fuentes()
    for rx in regexes:
        try:
            patron = re.compile(rx)
        except re.error as e:
            avisos.append(f"{fuente}: regex mala {rx!r}: {e}")
            continue
        lit = _literal_log(rx).strip()
        if len(lit) >= 6 and not hay_testigo(R, patron) and not _esta_en_src(lit, texto):
            avisos.append(f"{fuente}: el registro esperado {rx!r} no existe en src/ (falta el texto {lit!r})")


def _preflight_iw_serie(d, avisos, fuente):
    try:
        _parametros_iw_serie(d, {})
    except Fallo as e:
        avisos.append(f"{fuente}: {e}")
    _preflight_logs([_IW_RONDA.pattern, "iwmini: prueba: resultado superado"], avisos, fuente)
    return avisos


def preflight_uno(ruta, *, obsoletos=None):
    """VEL-06: lista de avisos de un guion .toml o del nombre de un escenario integrado (vacia = limpio)."""
    avisos = []
    if str(ruta).lower().endswith(".toml"):
        ruta = Path(ruta)
        try:
            crudo = ruta.read_bytes()
        except OSError as e:
            return [f"{ruta.name}: no se puede leer ({e})"]
        if crudo.startswith(b"\xef\xbb\xbf"):
            avisos.append(f"{ruta.name}: lleva BOM (el arnes lo acepta; otras herramientas de TOML no)")
        try:
            d = _leer_guion(ruta)
            motivo = _motivo_obsoleto(d, ruta.name)
        except SystemExit as e:
            return avisos + [str(e)]
        if motivo:
            if obsoletos is not None:
                obsoletos[ruta] = motivo
            return avisos
        if d.get("escenario") == "iw_serie":
            return _preflight_iw_serie(d, avisos, ruta.name)
        pasos = [x for x in d.get("pasos", []) if isinstance(x, str)]
        try:
            raiz = _dsl_bloques(pasos, ruta.name)
        except SystemExit as e:
            return avisos + [str(e)]
        regexes, esperas = [], []

        def recorre(nodos):
            for v, a, hijos in nodos:
                if v in ("log", "hasta_log") and a:
                    regexes.append(a[0])
                if v == "esperar" and a:
                    esperas.append(int(a[0]))
                if hijos:
                    recorre(hijos)
        recorre(raiz)
        _preflight_logs(regexes, avisos, ruta.name)
        for ms in esperas:
            if 0 < ms < 50:
                avisos.append(f"{ruta.name}: 'esperar {ms}' son {ms} MILISEGUNDOS (casi nada); 1000 = 1 s")
        env = [str(x) for x in d.get("env", [])]
        if any(x.startswith("DBZ3_TEST_EXCLUSIVA=1") for x in env) and "fps" not in ruta.stem.lower():
            avisos.append(f"{ruta.name}: DBZ3_TEST_EXCLUSIVA solo en guiones FPS (en el resto se ignora y confunde)")
        # La normalización de logs puede ocultar bloques C++ de una línea (p. ej. una lambda).
        texto = _texto_fuentes(normalizado=False)
        for x in env:
            k = x.split("=", 1)[0]
            if k.startswith("DBZ3_TEST_") and k not in texto and k not in Path(__file__).read_text(encoding="utf-8", errors="replace"):
                avisos.append(f"{ruta.name}: la variable {k} no existe en src/ (errata?)")
        return avisos
    nombre = str(ruta)
    if nombre == "iw_serie":
        return _preflight_iw_serie({}, avisos, nombre)
    if nombre not in ESCENARIOS:
        return [f"{nombre}: no es un escenario integrado ni un .toml"]
    try:
        fuente = inspect.getsource(ESCENARIOS[nombre][2])
    except (OSError, TypeError):
        return avisos
    rxs = []
    try:
        for n in ast.walk(ast.parse(textwrap.dedent(fuente))):
            if isinstance(n, ast.Call) and isinstance(n.func, ast.Attribute) and n.func.attr in ("log", "tecla_hasta_log"):
                k = 0 if n.func.attr == "log" else 1
                if len(n.args) > k and isinstance(n.args[k], ast.Constant) and isinstance(n.args[k].value, str):
                    rxs.append(n.args[k].value)
    except SyntaxError:
        pass
    _preflight_logs(rxs, avisos, nombre)
    return avisos


def preflight(objetivos):
    """`pruebas.py preflight <guion|carpeta|escenario>...`: avisa de TOML/BOM malos, regex, esperas y textos esperados que no
    existen en src/. Devuelve el numero de avisos (0 = limpio)."""
    lista = []
    for o in objetivos:
        pth = Path(o)
        lista += sorted(pth.glob("*.toml")) if pth.is_dir() else [o]
    n = 0
    obsoletos = {}
    for g in lista:
        av = preflight_uno(g, obsoletos=obsoletos)
        n += len(av)
        nombre = Path(g).name if str(g).lower().endswith(".toml") else g
        motivo = obsoletos.get(Path(g))
        if motivo:
            print(f"OBSOLETO {nombre}: {motivo}", flush=True)
        if av or not motivo:
            print(f"{'AVISO' if av else 'ok   '} {nombre}", flush=True)
        for a in av:
            print(f"      - {a}", flush=True)
    print(f"preflight: {len(lista)} guiones, {n} avisos ({len(obsoletos)} obsoletos)", flush=True)
    return n


def autoprueba():
    """T1B: clasificador de fallos y compuerta de la bateria por exe (sin lanzar el juego)."""
    import tempfile
    c = clase_fallo
    assert c("el log no contiene 'iwmini: aro 3 cogido' tras 40 s", "iw_minijuego", {"clave": "0x7DF"}) == "medida"
    assert c("el log no contiene 'iwmini: aro 3 cogido' tras 40 s", "iw_minijuego", {"clave": "0x7D0"}) == "juego"
    assert c("la copia smoke_a tiene un juego abierto (pid 1)") == "herramienta"
    assert c("no encuentro la ventana del juego para la entrada real") == "herramienta"
    assert c("el juego murio (codigo 0xC0000005, access violation)") == "juego"
    d = Path(tempfile.mkdtemp()) / "b.json"
    assert bateria_previa("abc", d) is None
    bateria_anotar("abc", False, "t", d)
    assert bateria_previa("abc", d) is None                     # un FAIL no se reutiliza
    bateria_anotar("abc", True, "t", d)
    assert bateria_previa("abc", d)["ok"] and bateria_previa("otro", d) is None and bateria_previa("", d) is None
    print("AUTOPRUEBA pruebas OK")
    return 0


# cac1 CAC-09: un traje extra hecho desde una receta (mods/cac_traje_<nombre>, recetas.py) pelea y se transforma
# python tools\pruebas.py correr opus2 cac_traje [--par mod=cac_traje_goku_receta --par cid=0 --par seg=200]
# Antes: python recetas.py --juego <copia> --guardar-traje "<ficha>" --nombre N  y  roster_build.py construir --mods <copia>/mods
def _cac_traje_prep(j, par, env):
    mod = par.get("mod", "cac_traje_goku_receta")
    if not (j.dest / "mods" / mod / "traje.toml").is_file():
        raise Fallo(f"falta mods/{mod}/traje.toml en la copia: guarda el traje con recetas.py --guardar-traje")
    ros = j.dest / "mods" / "_roster" / "roster.toml"
    if mod not in (ros.read_text(encoding="utf-8", errors="replace") if ros.is_file() else ""):
        raise Fallo(f"el roster de la copia no incluye {mod}: roster_build.py construir --mods <copia>/mods")
    env.update(DBZ3_TEST_BATTLE=f"{par.get('cid', '0')},7,2", DBZ3_TEST_TRAJES=f"{mod},0", DBZ3_TEST_FORMAS="1",
               DBZ3_TEST_PKG="1", DBZ3_TEST_FORMAS_PAUSA="5000", DBZ3_TEST_FORMAS_INICIO="20000",
               DBZ3_TEST_BATTLE_ESPERA="12000")
    if par.get("auto") == "1":
        env.update(DBZ3_TEST_PKG="0", DBZ3_TEST_FORMAS_AUTO="1")
    if par.get("inicio"):
        env["DBZ3_TEST_BATTLE"] += ",0,0,0,%d,0" % int(par["inicio"])
        env["DBZ3_TEST_PKG"] = "0"


def _cac_traje(j, par):
    _esperar_pelea(j, 150)
    fin = time.time() + float(par.get("seg", "200"))
    n = 0
    while time.time() < fin:   # una foto cada 2 s; formas_fotos.py elige la de cada forma por el log
        j.captura("c_%03d" % n)
        n += 1
        dormir(2.0)
    m = re.search(r"hub: prueba: trajes (\d+) y", j.texto_log())
    if not m or int(m.group(1)) < int(par.get("trajes_nativos", "5")):   # Goku tiene 5 trajes de serie; otro cid, los suyos
        raise Fallo("el traje de la receta no se resolvio como un traje extra (hub: prueba: trajes N)")
    formas = sorted(set(int(x) for x in re.findall(r"formas: prueba: sube a la forma (\d+)", j.texto_log())))
    obligatorias = {int(x) for x in par.get("formas_obligatorias", "").split(",") if x}
    if par.get("inicio") and not re.search(r"hub: combate nativo.*forma %d /" % int(par["inicio"]), j.texto_log()):
        raise Fallo("el combate no confirmó la solicitud de forma inicial")
    if obligatorias - set(formas):
        raise Fallo(f"subidas {formas}; faltan las formas requeridas {sorted(obligatorias - set(formas))}")
    if len(formas) < int(par.get("formas_min", "3")):
        raise Fallo(f"solo subio a las formas {formas}: la receta no transforma")
    j.info(f"CAC-09: traje extra {m.group(1)} en combate; formas vistas {formas}; {n} fotos")


ESCENARIOS["cac_traje"] = ("CAC-09: traje extra de una receta (mods/cac_traje_*): combate y formas; --par mod= --par cid= --par seg= [--par trajes_nativos=5 --par formas_min=3]",
                           lambda p: {}, _cac_traje, _cac_traje_prep)


# cac1 CAC-10: un heroe con 3 recetas guardadas en cac.toml v3; --par receta=0|1|2 abre el creador con esa receta aplicada
# (DBZ3_TEST_HEROE_RECETA), confirma y comprueba que el modelo de combate (mods/heroe_propio/ficha.txt) sale de ELLA.
_CAC_TRAJES_RECETAS = [("Rojo", "cuerpo=0;traje=0;partes=120,40,0|0,0,0|0,0,0|0,0,0;pelo=2;c1=0,0,0;c2=0,0,0;logo=0;scouter=0"),
                       ("Azul", "cuerpo=0;traje=0;partes=220,30,10|0,0,0|0,0,0|0,0,0;pelo=0;c1=0,0,0;c2=0,0,0;logo=0;scouter=1"),
                       ("Verde", "cuerpo=0;traje=0;partes=100,50,0|0,0,0|0,0,0|0,0,0;pelo=5;c1=0,0,0;c2=0,0,0;logo=1;scouter=0")]


def _heroe_trajes_prep(j, par, env):
    ud = Path(j.dest) / "user_data" / "dbz3"
    ud.mkdir(parents=True, exist_ok=True)
    cac = ud / "cac.toml"
    if cac.is_file():
        shutil.copy2(cac, ud / f"cac.toml.cac10-{ts()}.bak")
    q = lambda t: '"' + t + '"'
    cac.write_text(
        "version = 3\nschema = \"dbz3-cac/3\"\nactivo = 0\n\n[[heroe]]\nid = \"h100001\"\nesferas = 0\ndeseos = 0\n"
        "desbloqueos = []\nnombre = \"Heroe\"\ninventario = []\nequipo = [0, 0, 0, 0]\nraza = 0\ncuerpo = 0\ntraje = 0\n"
        "cara = 0\npelo = 0\nropa = 0\ncolor = 0\nvoz = 0\naura = 0\naura_col = \"\"\nki_col = \"\"\nestilo = 0\n"
        "moveset = -1\ntecnicas = [0, 0, 0, 0]\nxp = 1\nnivel = 1\nlogo = 0\nscouter = 0\n"
        "partes = [[0, 0, 0], [0, 0, 0], [0, 0, 0], [0, 0, 0], [0, 0, 0], [0, 0, 0]]\nxv2 = [0, 0, 0, 0, 0, 0, 0]\n"
        "b3_piezas = [-1, -1, -1, -1]\nb3_accesorio = -1\nocultar = 0\nocultar_de = -1\n"
        "capas = [[-1, 0], [-1, 0], [-1, 0], [-1, 0]]\n"
        "receta_nombres = [" + ", ".join(q(n) for n, _ in _CAC_TRAJES_RECETAS) + ", \"\"]\n"
        "receta_fichas = [" + ", ".join(q(f) for _, f in _CAC_TRAJES_RECETAS) + ", \"\"]\n"
        "forma_receta = [-1, -1, -1, -1, -1, -1, -1, -1]\nforma_estallido = [\"\", \"\", \"\", \"\", \"\", \"\", \"\", \"\"]\n"
        "pelo_color1 = [0, 0, 0]\npelo_color2 = [0, 0, 0]\nojos_color = [0, 0, 0]\npiel_color = [0, 0, 0]\n"
        "progreso = 2\nsaga = 0\nph = 1\nph_vida = 0\nph_dano = 0\nmaestros = 0\nentreno = [0, 0, 0, 0, 0, 0]\n",
        encoding="utf-8", newline="\n")
    env["DBZ3_TEST_HEROE_RECETA"] = par.get("receta", "0")
    vie = j.dest / "mods" / "heroe_propio" / "ficha.txt"
    if vie.is_file():   # la de otra prueba no vale: se aparta (no se borra)
        vie.replace(vie.with_name("ficha.txt.cac10-" + ts()))


def _heroe_trajes(j, par):
    i = int(par.get("receta", "0"))
    nombre, ficha = _CAC_TRAJES_RECETAS[i]
    j.log(r"modos: prueba: Modo Heroe", 60)
    j.log(r"Create abierto", 30)
    j.log(r"receta aplicada a la ficha 1: " + re.escape(ficha), 20)   # lo que ve el creador es EXACTAMENTE la receta
    dormir(float(par.get("vista", "8")))
    j.captura(f"a_receta_{i}_{nombre}")
    j.tecla("3", 1500)                                                # Confirmar: guarda cac.toml y monta mods/heroe_propio
    dormir(float(par.get("montaje", "90")))
    ficha_txt = j.dest / "mods" / "heroe_propio" / "ficha.txt"
    fin = time.time() + 120
    while not ficha_txt.is_file() and time.time() < fin:
        dormir(3)
    txt = ficha_txt.read_text(encoding="utf-8", errors="replace").strip() if ficha_txt.is_file() else ""
    partes = ficha.split(";")[2]                                      # partes=H,S,V|... de ESTA receta
    if partes not in txt:
        raise Fallo(f"el modelo de combate no sale de la receta {nombre}: ficha.txt = {txt[:200]!r}")
    j.info(f"CAC-10: receta {i} ({nombre}) aplicada, confirmada y montada: {partes}")


ESCENARIOS["heroe_trajes"] = ("CAC-10: heroe con 3 recetas (cac.toml v3): --par receta=0|1|2 la aplica, confirma y comprueba el modelo de combate",
                              lambda p: {"DBZ3_TEST_HEROE_ABRIR": "2", "DBZ3_TEST_MODO": "heroe,0"}, _heroe_trajes, _heroe_trajes_prep)


def main(argv=None):
    if (argv if argv is not None else sys.argv[1:])[:1] == ["--autoprueba"]:
        return autoprueba()
    p = argparse.ArgumentParser(description="Pruebas del juego en copias aisladas (ver cabecera del archivo).")
    sub = p.add_subparsers(dest="cmd", required=True)
    a = sub.add_parser("prep", help="crear o refrescar una copia")
    a.add_argument("copia")
    a.add_argument("--desde", help="copia origen si la copia no existe (por defecto du_test)")
    a.add_argument("--exe", default=str(EXE))
    a = sub.add_parser("instantanea", help="guardar o cargar los datos de partida de una copia")
    a.add_argument("accion", choices=["guardar", "cargar"])
    a.add_argument("copia")
    a.add_argument("nombre")
    a = sub.add_parser("correr", help="lanzar el juego y ejecutar un escenario")
    a.add_argument("copia")
    a.add_argument("escenario", nargs="?")
    a.add_argument("--serie", action="store_true", help="VEL-07: serie iw_serie (integrada o guion TOML)")
    a.add_argument("--env", action="append", default=[], metavar="K=V")
    a.add_argument("--par", action="append", default=[], metavar="K=V", help="parametros del escenario")
    a.add_argument("--instantanea", help="cargar esta instantanea antes de correr")
    a.add_argument("--forzar", action="store_true", help="no reutilizar resultados PASS de la cache")
    a = sub.add_parser("paralelo", help="hasta 3 pruebas a la vez, cada una en su copia (o una carpeta de .toml)")
    a.add_argument("pares", nargs="+", help="escenario@copia | carpeta de escenarios .toml")
    a.add_argument("--env", action="append", default=[], metavar="K=V")
    a.add_argument("--max", type=int, default=MAX_PARALELO, help="juegos a la vez con una carpeta (1-3)")
    a.add_argument("--copias", help="copias para la carpeta, por comas (por defecto smoke_a,smoke_b,smoke_c)")
    a = sub.add_parser("todo", help="bateria rapida (smoke) en smoke_a/b/c, tabla PASS/FAIL")
    a.add_argument("--solo", help="lista separada por comas (" + ",".join(s[0] for s in SMOKE) + ")")
    a.add_argument("--max", type=int, default=MAX_PARALELO, help="juegos a la vez (1-3, tope de plazas)")
    a.add_argument("--env", action="append", default=[], metavar="K=V")
    a.add_argument("--forzar", action="store_true", help="no reutilizar resultados PASS de la cache")
    a = sub.add_parser("escena", help="X0e: salta a una o varias escenas (a|b|c), una partida por escena")
    a.add_argument("spec", nargs="?", default=os.environ.get("DBZ3_TEST_ESCENA", ""))
    a.add_argument("--copias", default=",".join(COPIAS_N1))
    a.add_argument("--env", action="append", default=[], metavar="K=V")
    a = sub.add_parser("igualdad", help="X0g: las mismas escenas a x1/x2/x4: la firma del log debe ser identica")
    a.add_argument("--escenas", default="batalla:0,7,2|iw:mini:0x7D9|satan:ronda1")
    a.add_argument("--turbos", default="1,2,4")
    a = sub.add_parser("igualdad-esc", help="X0h: igualdad del turbo para escenarios por nombre o .toml ('esc[@instantanea]|...')")
    a.add_argument("items")
    a.add_argument("--turbos", default="1,4")
    a.add_argument("--firma", default=SIG_GENERICA)
    a.add_argument("--hasta", help="regex: la firma se corta en la primera linea que la cumpla")
    a.add_argument("--sin", help="regex: lineas que se quitan de la firma")
    a.add_argument("--estructura", action="store_true", help="compara solo la estructura (sin posiciones, direcciones ni ticks)")
    a = sub.add_parser("fps", help="X0g: FPS en combate con 1..6 juegos a la vez (ocultos, sin audio, x1)")
    a.add_argument("--n", default="1,3,4,5,6")
    a.add_argument("--turbo", type=int, default=1)
    a.add_argument("--escena", default="batalla:0,7,2")
    a.add_argument("--escala", type=int, default=1)
    a = sub.add_parser("ajustes", help="X1: coste en FPS de una opcion beta (relight1/2, fsr3) frente a base, en el combate")
    a.add_argument("nombres", nargs="*", default=list(AJUSTES))
    a.add_argument("--copia", default="x1_hub")
    a = sub.add_parser("online-mm", help="Matchmaking: dos copias buscan partida contra un servicio falso (o --url)")
    a.add_argument("--copias", default="rb_a,rb_b")
    a.add_argument("--url")
    a.add_argument("--topic", default="t1")
    a.add_argument("--topic-b")
    a.add_argument("--retraso", type=int, default=12)
    a.add_argument("--solo", action="store_true")
    a.add_argument("--caida", action="store_true")
    a.add_argument("--cancel", action="store_true")
    a.add_argument("--equipos", default="", help="dos salas seguidas: equipoA1:equipoA2,equipoB1:equipoB2 (ids de DBZ3_NET_TEAM)")
    a = sub.add_parser("online-rb", help="R: dos juegos online (host+guest), mismo guion de teclas, sumas por tick")
    a.add_argument("--copias", default="rb_a,rb_b")
    a.add_argument("--seg", default="40")
    a.add_argument("--delay-ms", type=int, default=0)
    a.add_argument("--loss-every", type=int, default=0)
    a.add_argument("--ringout", default="0")
    a.add_argument("--combates", type=int, default=1)
    a.add_argument("--tiempo", type=int, default=15)
    a.add_argument("--puerto", type=int, default=25458)
    a.add_argument("--lockstep", action="store_true", help="sin rollback: el modo por defecto del juego")
    a.add_argument("--env", action="append", default=[])
    sub.add_parser("biblioteca", help="crea las instantaneas de prueba (perfil_nuevo)")
    a = sub.add_parser("preflight", help="VEL-06: avisa de errores de un guion .toml/escenario/carpeta sin lanzar el juego")
    a.add_argument("objetivos", nargs="+")
    a = sub.add_parser("gasto", help="partidas lanzadas por agente en un dia (DBZ3_AGENTE=tu_id al lanzar)")
    a.add_argument("dia", nargs="?")
    sub.add_parser("cola", help="INFRA-21: quien ocupa cada plaza de juego y quien espera (en orden)")
    a = p.parse_args(argv)
    global PRIO
    PRIO = COLA.prio_de(a.cmd)                       # INFRA-21: todo=bateria, correr/paralelo=suelta, el resto=larga

    if a.cmd == "cola":
        estado_cola()
        return 0
    if a.cmd == "todo":
        abiertos = pids_de_copia(BASE)               # INFRA-21: solo avisa; nunca cierra juegos ajenos
        if abiertos:
            print(f"AVISO: hay dbz3.exe abiertos en copias de {BASE} (pid {abiertos}); no los cierro. Plazas: {_quien_ocupa()}",
                  flush=True)
        return 0 if todo(a.solo.split(",") if a.solo else None, a.max, a.env, a.forzar) else 1
    if a.cmd == "escena":
        if not a.spec:
            raise SystemExit("falta la escena (argumento o DBZ3_TEST_ESCENA)")
        return 0 if escenas(a.spec, a.copias.split(","), a.env) else 1
    if a.cmd == "igualdad":
        return 0 if igualdad(a.escenas.split("|"), [int(x) for x in a.turbos.split(",")], COPIAS_N1) else 1
    if a.cmd == "igualdad-esc":
        return 0 if igualdad_esc(a.items.split("|"), [int(x) for x in a.turbos.split(",")], COPIAS_N1, a.firma, a.estructura, a.hasta, a.sin) else 1
    if a.cmd == "fps":
        medir_fps([int(x) for x in a.n.split(",")], a.turbo, a.escena, COPIAS_N1, a.escala)
        return 0
    if a.cmd == "ajustes":
        return 0 if all(v["ok"] for v in medir_ajustes(a.nombres, a.copia).values()) else 1
    if a.cmd == "online-mm":
        return 0 if online_mm(a.copias.split(","), a.url, a.topic, a.retraso, a.solo, a.caida, a.topic_b, a.cancel, [x.split(":") for x in a.equipos.split(",")] if a.equipos else None) else 1
    if a.cmd == "online-rb":
        return 0 if online_rb(a.copias.split(","), a.seg, a.delay_ms, a.loss_every, ringout=a.ringout,
                              combates=a.combates, tiempo=a.tiempo, env_extra=a.env, puerto=a.puerto, lockstep=a.lockstep) else 1
    if a.cmd == "gasto":
        gasto(a.dia)
        return 0
    if a.cmd == "biblioteca":
        biblioteca()
        return 0

    if a.cmd == "prep":
        preparar(BASE / a.copia, a.desde, Path(a.exe))
        print(f"copia lista: {BASE / a.copia}", flush=True)
        return 0
    if a.cmd == "instantanea":
        (guardar_instantanea if a.accion == "guardar" else cargar_instantanea)(a.copia, a.nombre)
        return 0
    if a.cmd == "preflight":
        return 1 if preflight(a.objetivos) else 0
    if a.cmd == "correr":
        if a.serie:
            a.escenario = a.escenario or "iw_serie"
            if not _es_iw_serie(a.escenario):
                p.error("--serie requiere iw_serie o un TOML con escenario = 'iw_serie'")
        elif not a.escenario:
            p.error("correr requiere un escenario o --serie")
        par = dict(_kv(x) for x in a.par)
        if _es_iw_serie(a.escenario):
            try:
                if a.escenario == "iw_serie":
                    _ajustes_iw_serie(par)
                else:
                    _parametros_iw_serie(_leer_guion(a.escenario), par)
            except Fallo as e:
                p.error(str(e))
        r = correr(a.copia, a.escenario, a.env, a.instantanea, par, a.forzar)
        return 0 if r["ok"] else 1
    return 0 if paralelo(a.pares, a.env, a.copias.split(",") if a.copias else None, a.max) else 1


def _ecam_arranque(j, par):
    # eCAM 6/11: fotos seguidas desde que empieza un minijuego de IW (lo que se ve antes de la presentacion propia).
    j.log(r"iwmini: prueba: empieza", 90)
    for i in range(int(par.get("n", "14"))):
        j.captura(f"s{i:02d}")
        dormir(float(par.get("paso", "0.3")))


ESCENARIOS["ecam_arranque"] = ("eCAM: fotos desde el arranque de un minijuego de IW (--par clave=0x7D0 n=14 paso=0.3)",
                               lambda p: {"DBZ3_TEST_IWMINI": p.get("clave", "0x7D0") + ",auto", "DBZ3_TEST_CAM_RES": "1",
                                          "DBZ3_PS2_GAMES": r"E:/DBZ3HD_trabajo/_bancos_archivados/ps2_eu_iw_20261021"}, _ecam_arranque)


# B2-P07a / B2-FX-02 (11/11): selector de aliados quieto (DBZ3_TEST_B2_ALIADO=lista) y volcado b2-quads-v1 del cuadro
# `campo` (campos PAL de 50 Hz desde que se abre) para `comparar_modo.py b2-quads <original.json> <port.json>`.
# El original: tools/b2_quads_original.py <A2/sstates/faseN.p2s> aliados_faseN <salida> --campo N.
def _b2_aliados_quads(j, par):
    j.log(r"tablero b2: fase \d+ leida", 120)
    # B2-P07a 12/11: sin ",auto" en DBZ3_TEST_MISIONES la preparacion espera a A (Empezar); antes nunca llegaba a la lista
    j.tecla_hasta_log("Space", r"tablero b2: fase \d+ empieza", intentos=4, seg=4)
    j.log(r"B2-P07a: \d+ quads escritos", 90)
    dormir(0.5)
    j.captura("aliados")


def _b2_aliados_quads_natural(j, par):
    # B2-P07b parte 2: la eleccion llega por el guion del turno 1 (sin DBZ3_TEST_B2_ALIADO), asi pasa por DibHud como en partida
    j.log(r"tablero b2: fase \d+ leida", 120)
    j.tecla_hasta_log("Space", r"tablero b2: fase \d+ empieza", intentos=4, seg=4)
    j.tecla_hasta_log("Space", r"B2-P07a: \d+ quads escritos", intentos=15, seg=4)
    dormir(0.5)
    j.captura("aliados")


ESCENARIOS["b2_aliados_quads_natural"] = (
    "B2-P07b parte 2: quads de la eleccion de aliados por el guion (marcador incluido); --par fase campo ruta",
    lambda p: dict(_PS2, DBZ3_TEST_MISIONES=f"1,reset,desde={int(p.get('fase', '2')) - 1}",
                   DBZ3_TEST_B2_QUADS=f"{p.get('campo', '120')};{p.get('ruta', r'E:/DBZ3HD_trabajo/b2fx02/port_quads.json')}"),
    _b2_aliados_quads_natural)

def _b2_hud_quads(j, par):
    # B2-P07b parte 2: pasa la eleccion de aliados con A y espera al rombo del turno 1 en reposo (volcado DBZ3_TEST_B2_HUD)
    j.log(r"tablero b2: fase \d+ leida", 120)
    j.tecla_hasta_log("Space", r"tablero b2: fase \d+ empieza", intentos=4, seg=4)
    j.tecla_hasta_log("Space", r"B2-P07b2: hud escrito", intentos=25, seg=3)
    dormir(0.5)
    j.captura("tablero")


ESCENARIOS["b2_hud_quads"] = (
    "B2-P07b parte 2: quads del CMN 402 (rombo y cifra) con el tablero en juego, turno 1; --par fase ruta",
    lambda p: dict(_PS2, DBZ3_TEST_MISIONES=f"1,reset,desde={int(p.get('fase', '4')) - 1},auto",
                   DBZ3_TEST_B2_HUD=p.get('ruta', r'E:/DBZ3HD_trabajo/sprint/RESCATE_B2-P07b2/port_hud.json')),
    _b2_hud_quads)

ESCENARIOS["b2_aliados_quads"] = (
    "B2-P07a: quads del selector de aliados (--par fase=1..9 campo=120 ruta=...; DBZ3_TEST_CFG para dbz3_b2_fx_nativo)",
    lambda p: dict(_PS2, DBZ3_TEST_MISIONES=f"1,reset,desde={int(p.get('fase', '1')) - 1}", DBZ3_TEST_B2_ALIADO="lista",
                   DBZ3_TEST_B2_QUADS=f"{p.get('campo', '120')};{p.get('ruta', r'E:/DBZ3HD_trabajo/b2fx02/port_quads.json')}"),
    _b2_aliados_quads)


if __name__ == "__main__":
    from pruebas_parpadeo_xv2 import registrar as registrar_parpadeo_xv2
    registrar_parpadeo_xv2(globals())
    from pruebas_cuerpo_xv2 import registrar as registrar_cuerpo_xv2
    registrar_cuerpo_xv2(globals())
    from pruebas_partes_b import registrar as registrar_partes_b
    registrar_partes_b(globals())
    from pruebas_partes_originales import registrar as registrar_partes_originales
    registrar_partes_originales(globals())
    from pruebas_razas_b3 import registrar as registrar_razas_b3
    registrar_razas_b3(globals())
    from pruebas_solui import registrar as registrar_solui
    registrar_solui(globals())
    from pruebas_online_diag import registrar as registrar_online_diag
    registrar_online_diag(ESCENARIOS)
    # Dragon Budokai Survivors comercial (13/11): escenarios de P1 (survivors_jefe), P2 (menu, cofre, meta, ranking, subida, eleccion, tienda_v2) y P3 (survivors_p3_*).
    # Cada modulo se registra solo al importarse (usa este programa como `P`).
    import pruebas_survivors_p1, pruebas_survivors_p2, pruebas_survivors_p3  # noqa: F401
    sys.exit(main())
