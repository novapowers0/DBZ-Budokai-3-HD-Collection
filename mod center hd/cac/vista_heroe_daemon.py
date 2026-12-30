# SPDX-License-Identifier: MIT
"""Servidor local de vistas. Una línea JSON de entrada y una respuesta por petición."""
import contextlib
import json
import os
from pathlib import Path
import signal
import sys
import tempfile
import threading
import time
import traceback


def vigilar_padre(pid):
    # El lanzador py.exe puede seguir vivo cuando se cierre el proceso del juego.
    if os.name == 'nt':
        import ctypes
        from ctypes import wintypes
        kernel = ctypes.WinDLL('kernel32', use_last_error=True)
        kernel.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
        kernel.OpenProcess.restype = wintypes.HANDLE
        kernel.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
        kernel.CloseHandle.argtypes = [wintypes.HANDLE]
        padre = kernel.OpenProcess(0x00100000, False, pid)  # SYNCHRONIZE
        if not padre:
            os._exit(0)
        kernel.WaitForSingleObject(padre, 0xffffffff)
        kernel.CloseHandle(padre)
    else:
        while os.getppid() == pid:
            time.sleep(1)
    os._exit(0)  # También si el hilo principal está esperando stdin.


def ejecutar(vista, cache, args):
    # Las acciones que modifican el juego o redirigen descriptores de proceso
    # (exportar, combate, etc.) se reservan al subproceso tradicional.
    if not isinstance(args, list) or not all(isinstance(s, str) for s in args):
        raise ValueError('args no válido')
    opciones = {}
    it = iter(args)
    for k in it:
        if k in opciones:
            raise ValueError('Opción duplicada')
        if k in ('--vista-cac2', '--paleta-rapida', '--retrato-cac2', '--catalogo-cac2', '--miniatura'):
            opciones[k] = True
        elif k in ('--us', '--juego', '--salida', '--clave', '--progreso', '--ficha-archivo',
                   '--forma-vista', '--ficha'):
            opciones[k] = next(it)
            if isinstance(opciones[k], str) and opciones[k].startswith('-'):
                raise ValueError('Falta el valor')
        else:
            raise ValueError('Acción no admitida en el servidor de vistas')
    if not ('--ficha' in opciones or '--ficha-archivo' in opciones):
        raise ValueError('Falta la ficha')
    if not vista.re.fullmatch(r'[A-Za-z0-9_-]+', opciones['--clave']):
        raise ValueError('Clave no válida')
    if '--miniatura' in opciones and any(k in opciones for k in ('--catalogo-cac2', '--retrato-cac2', '--forma-vista')):
        raise ValueError('La miniatura de la galería necesita la ficha base')
    salida = Path(opciones['--salida'])
    salida.mkdir(parents=True, exist_ok=True)
    progreso = Path(opciones.get('--progreso', opciones['--clave']))
    registro = salida / (progreso.stem + '.log')
    entorno = {k: os.environ.get(k) for k in ('DBZ3_CAC_TEXCOL_RAPIDO', 'DBZ3_CAC_TEXCOL_NPZ_BUFFER')}
    anterior = tempfile.tempdir
    try:
        # Descartar estado de petición, incluidas las formas de mods y la región.
        vista.KFID.clear()
        vista.KFID.update((cid, list(fids)) for cid, fids in vista._KFID_NATIVO.items())
        vista.EXTRA_FORMAS.clear()
        vista._ROSTER_US[0] = vista.PROGRESO = vista._B3_CATALOGO = None
        vista.CACHE_HIT = False
        vista._ZONAS_MEMO.clear()
        with registro.open('w', encoding='utf8') as log, contextlib.redirect_stdout(log), contextlib.redirect_stderr(log):
            try:
                if '--miniatura' not in opciones and '--ficha-archivo' in opciones and cache.temprana(vista, args):
                    return True
                with tempfile.TemporaryDirectory(prefix='.cac-trabajo-', dir=salida.resolve()) as tmp:
                    tempfile.tempdir = tmp
                    return vista.main(args) == 0
            except Exception:
                traceback.print_exc()
                return False
    finally:
        tempfile.tempdir = anterior
        for k, valor in entorno.items():
            if valor is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = valor


def main():
    if len(sys.argv) > 1:
        threading.Thread(target=vigilar_padre, args=(int(sys.argv[1]),), daemon=True).start()
    for nombre in ('SIGTERM', 'SIGINT', 'SIGBREAK'):
        if hasattr(signal, nombre):
            signal.signal(getattr(signal, nombre), lambda *_: sys.exit(0))
    canal, sys.stdout = sys.stdout, sys.stderr
    inicio = time.perf_counter()
    # La caché LZX del constructor también persiste con el servidor.
    os.environ.setdefault('DBZ3_ROSTER_MEM_MB', '160')
    import numpy
    import vista_heroe as vista
    import awg_vertex_buffer
    import unidades_b3
    import cache_montaje
    # Nunca firmar datos con una revisión de código distinta de la cargada.
    fuentes = [Path(m.__file__) for m in (vista, cache_montaje, awg_vertex_buffer, unidades_b3,
                                           vista.mr, vista.rb, vista.recetas)]
    def revision():
        return [(p.stat().st_mtime_ns, p.stat().st_size) for p in fuentes]
    cargada = revision()
    print('imports_ms=%d pid=%d' % (round((time.perf_counter() - inicio)*1000), os.getpid()), flush=True)
    try:
        for linea in sys.stdin.buffer:
            if revision() != cargada:
                return
            t = time.perf_counter()
            ident, ok = None, False
            try:
                obj = json.loads(linea)
                if type(obj['id']) is not int:
                    raise ValueError('id no válido')
                ident = obj['id']
                ok = obj['args'] == [] or ejecutar(vista, cache_montaje, obj['args'])
            except (Exception, SystemExit) as exc:
                if isinstance(exc, SystemExit) and exc.code == 0:
                    return
                traceback.print_exc()
            resp = dict(id=ident, estado='ok' if ok else 'error', ms=round((time.perf_counter() - t)*1000))
            print(json.dumps(resp, separators=(',', ':')), file=canal, flush=True)
    except (BrokenPipeError, OSError):
        return


if __name__ == '__main__':
    main()
