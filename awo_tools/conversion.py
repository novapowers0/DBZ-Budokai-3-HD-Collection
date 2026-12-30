"""Aviso claro cuando falta el paquete «conversion» (conversores de otros juegos, tools/release_conversion.txt).

Basta con importarlo: si un `import` pide uno de esos modulos y no esta, el error dice que paquete descargar.
"""
import re
import sys

FALTA = ('Falta el paquete "Herramientas y datos de conversion": descargalo en el lanzador, pestana Nova\'s Mods.\n'
         'The "Conversion tools and data" package is missing: download it in the launcher, Nova\'s Mods tab.')
MODULOS = re.compile(r"b1port|sb_(nombres|tablas|tecnicas|amm)|sbport|psp_amo|campos_iw|tactics_andar_iw|vista_tactics_iw"
                     r"|sdbh_(ataques|comprobar_modelo|escena|guion|fabrica_\w+)|definitiva_(dm2|fases|montaje|onda|pareja)"
                     r"|xeno_\w+|ropa_xeno|piezas_xv2|xv2_\w+")


class _Aviso:
    @staticmethod
    def find_spec(nombre, path=None, target=None):
        if MODULOS.fullmatch(nombre.rpartition(".")[2]):
            raise ModuleNotFoundError("%s (%s)" % (FALTA, nombre), name=nombre)


if not any(getattr(x, "__name__", "") == "_Aviso" for x in sys.meta_path):
    sys.meta_path.append(_Aviso)          # el ultimo: solo llega aqui lo que nadie ha encontrado
