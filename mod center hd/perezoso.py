"""Carga diferida de numpy y PIL (S2-01/S2-02): JUGAR no los necesita si todo esta al dia.

Importar este modulo antes que nadie. numpy, PIL.Image, PIL.ImageDraw y PIL.ImageFont se leen de disco la primera vez
que se usa algo suyo. Si falta el paquete, falla el import de siempre."""
import importlib.util
import sys

_NOMBRES = ("numpy", "PIL.Image", "PIL.ImageDraw", "PIL.ImageFont")
_Lazy = importlib.util._LazyModule


class _Diferido(_Lazy):
    """LazyModule, pero sin cargar por mirar __spec__: eso lo hace el propio «import numpy» si ya esta en sys.modules."""

    def __getattribute__(self, attr):
        if attr == "__spec__":
            return object.__getattribute__(self, attr)
        if object.__getattribute__(self, "__class__") is _Diferido:
            object.__setattr__(self, "__class__", _Lazy)
        return getattr(self, attr)


def _diferir(nombre):
    if nombre in sys.modules:
        return
    spec = importlib.util.find_spec(nombre)
    if spec is None or spec.loader is None:
        return
    spec.loader = importlib.util.LazyLoader(spec.loader)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[nombre] = mod
    spec.loader.exec_module(mod)
    object.__setattr__(mod, "__class__", _Diferido)
    padre, _, hijo = nombre.rpartition(".")
    if padre:
        setattr(sys.modules[padre], hijo, mod)


def pendientes():
    return [n for n in _NOMBRES if isinstance(sys.modules.get(n), _Lazy)]


for _n in _NOMBRES:
    try:
        _diferir(_n)
    except ImportError:
        pass

if __name__ == "__main__":
    import numpy as np
    from PIL import Image, ImageDraw
    assert pendientes() == list(_NOMBRES), pendientes()
    Image.MAX_IMAGE_PIXELS = 7
    im = Image.new("RGB", (4, 4))
    ImageDraw.Draw(im).point((1, 1), (255, 0, 0))
    assert np.asarray(im).sum() == 255 and np.linalg.norm([3, 4]) == 5
    assert sys.modules["PIL.Image"].MAX_IMAGE_PIXELS == 7 and "numpy" not in pendientes()
    print("OK")
