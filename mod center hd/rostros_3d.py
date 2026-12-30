"""Cámara del icono de la rejilla, siempre a partir de la malla del personaje."""
from math import isfinite
from pathlib import Path
import tomllib

CAMPOS = ('zoom', 'dx', 'dy', 'yaw', 'pitch', 'roll')
BASE = (1., 0., 0., 3., 8., 0.)
LIMITES = ((.2, 3.), (-1., 1.), (-1., 1.), (-180., 180.), (-45., 45.), (-45., 45.))
LUZ = (-.49, .62, .65)


def camara(valores):
    """Normaliza seis controles y, opcionalmente, dos esquinas de una caja 3D."""
    if isinstance(valores, str):
        valores = valores.split(',')
    if not isinstance(valores, (list, tuple)) or len(valores) not in (6, 9, 12, 15):
        raise ValueError('La cámara necesita seis controles y admite una caja 3D y un vector de luz opcionales.')
    if any(isinstance(v, bool) for v in valores):
        raise ValueError('La cámara contiene un valor que no es numérico.')
    try:
        numeros = tuple(float(v) for v in valores)
    except (ValueError, TypeError) as exc:
        raise ValueError('La cámara contiene un valor que no es numérico.') from exc
    if not all(isfinite(v) for v in numeros):
        raise ValueError('Todos los ajustes de cámara deben ser números finitos.')
    for campo, valor, (minimo, maximo) in zip(CAMPOS, numeros, LIMITES):
        if not minimo <= valor <= maximo:
            raise ValueError(f'{campo} admite valores entre {minimo:g} y {maximo:g}.')
    if len(numeros) in (12, 15) and any(a > b for a, b in zip(numeros[6:9], numeros[9:12])):
        raise ValueError('Las coordenadas de la caja 3D están invertidas.')
    if len(numeros) in (9, 15):
        luz = numeros[-3:]
        if not any(luz) or not all(-1 <= v <= 1 for v in luz):
            raise ValueError('La luz necesita una dirección válida entre -1 y 1.')
    return numeros


def perfil(nombre):
    ruta = Path(__file__).with_name('rostros_3d_perfiles.toml')
    if not ruta.is_file():
        return None
    datos = tomllib.loads(ruta.read_text(encoding='utf-8')).get(nombre)
    if datos is None:
        return None
    valores = [datos.get(k, base) for k, base in zip(CAMPOS, BASE)]
    if 'box' in datos:
        valores.extend(v for punto in datos['box'] for v in punto)
    if 'light' in datos:
        valores.extend(datos['light'])
    return camara(valores)


def _escala(mr, lo, hi):
    alto = max(hi[1] - lo[1], 1e-6)
    ancho = hi[0] - lo[0]
    if ancho < 1.5 * alto:
        alto = max(alto, .92 * ancho)
    escala = mr.ICON_SCALE_K * alto ** mr.ICON_SCALE_E
    minimo, maximo = (f * 2 * mr.ICON_R / alto for f in mr.ICON_SKULL_RANGE)
    return min(max(escala, minimo), maximo)


def renderizar(geometria, valores):
    """Desplaza la cámara de make_icon sin tocar la malla ni los píxeles finales."""
    import numpy as np
    import model_render as mr

    numeros = camara(valores)
    if not geometria or geometria[:4] != b'#AMB':
        raise ValueError('El personaje necesita un modelo HD válido para generar su icono 3D.')
    modelo = mr.Model(geometria)
    # Pan GT, solo para las dos geometrías verificadas (fuente y montada).
    # Las nueve caras del puente nasal usan el material de piel.
    import hashlib
    if hashlib.sha256(geometria).hexdigest() in {
        'bba91d06242f43cd3c3207f12d05a9c4f7b675fbcd73dc5827ebc561c812a34c',
        'd2ae7bbc87486ed716130ad545bf7a60f7c255ba5403f8942d9b3badb2f9a3d3',
    }:
        ojos = np.flatnonzero(modelo.tri_mat == 13)
        if len(ojos) != 31 or modelo.mats[13]['tex'] != 7 or modelo.mats[4]['tex'] != 7:
            raise ValueError('Distribución de materiales inesperada en Pan GT.')
        modelo.tri_mat[ojos[[0,5,6,7,8,24,27,28,29]]] = 4

    if not len(modelo.tris):
        raise ValueError('El modelo no contiene triángulos para generar su icono.')
    pose = modelo.mouth_closed()
    ajuste = dict(zip(CAMPOS, numeros))
    if len(numeros) in (12, 15):
        lo, hi, _ = mr.head_info(modelo, pose, core=True)
        cara_lo, cara_hi = np.asarray(numeros[6:12]).reshape(2, 3)
        escala = _escala(mr, cara_lo, cara_hi) * ajuste['zoom']
        ajuste['zoom'] = escala / _escala(mr, lo, hi)
        delta = (lo + hi - cara_lo - cara_hi) / 2
        delta[1] = lo[1] - cara_lo[1]
        vista = mr.rot_z(ajuste['roll']) @ mr.rot_x(ajuste['pitch']) @ mr.rot_y(ajuste['yaw'])
        delta = vista @ delta * escala / mr.ICON_PX
        ajuste['dx'] += delta[0]
        ajuste['dy'] -= delta[1]
    luz = numeros[-3:] if len(numeros) in (9, 15) else LUZ
    return mr.make_icon(modelo, pose=pose, light=luz, **ajuste)
