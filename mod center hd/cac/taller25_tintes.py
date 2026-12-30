"""Tintes de la biblioteca local del Taller. Solo extremos RGB de bloques DXT3."""
from hashlib import sha256
from pathlib import Path
import re
import struct

VERSION = 2

def _perfil(datos, perfil):
    digest = sha256(datos).hexdigest()
    if isinstance(perfil, str):
        elegido = PERFILES.get(digest)
        if elegido is None or elegido["nombre"] != perfil:
            raise ValueError(f"El AMB no corresponde al perfil {perfil}")
        perfil = elegido
    elif perfil is None:
        perfil = PERFILES.get(digest)
    if perfil is None or perfil.get("sha256") != digest:
        raise ValueError(f"No hay zonas verificadas para este AMB ({digest[:12]})")
    return perfil


def zonas_admitidas(datos, perfil=None):
    """Zonas auditadas del AMB base. Exige coincidencia exacta de huella."""
    return tuple(sorted(_perfil(datos, perfil)["zonas"]))



def _entrada_local(biblioteca, clave, forma):
    biblioteca = Path(biblioteca).resolve(strict=True)
    firma = re.compile(r"[a-f0-9]{64}")
    if not isinstance(clave, str) or not firma.fullmatch(clave):
        raise ValueError("Clave de taller no válida")
    if type(forma) is not int or not 0 <= forma <= 4:
        raise ValueError("Forma de taller no válida")

    def ver(sello, ext):
        p = biblioteca / f"{sello}.{ext}"
        if p.is_symlink() or p.resolve().parent != biblioteca:
            raise ValueError("La entrada del taller contiene un enlace")
        datos = p.read_bytes()
        if sha256(datos).hexdigest() != sello:
            raise ValueError("La huella de la entrada no coincide")
        return datos

    cabecera, *lineas = ver(clave, "txt").decode("utf-8").splitlines()
    if not cabecera.startswith("taller20v1 "):
        raise ValueError("Formato de manifiesto del taller incorrecto")
    formas = {}
    for linea in lineas:
        partes = linea.split()
        if len(partes) != 2 or partes[0] not in {"0","1","2","3","4"} or not firma.fullmatch(partes[1]):
            raise ValueError("Forma del manifiesto no reconocida")
        i = int(partes[0])
        if i in formas:
            raise ValueError("Forma del taller duplicada")
        formas[i] = partes[1]
    if 0 not in formas or forma not in formas:
        raise ValueError("La forma exacta no está en la biblioteca local")
    return ver(formas[forma], "amb")


def zonas_por_clave(biblioteca, clave, forma=0):
    """Controles seguros del modelo local para la forma exacta, o tupla vacía."""
    datos = _entrada_local(biblioteca, clave, forma)
    return tuple(sorted(PERFILES.get(sha256(datos).hexdigest(), {}).get("zonas", {})))


def aplicar_por_clave(biblioteca, clave, tintes, forma=0):
    """Lee la biblioteca sin escribir en ella y devuelve el resultado en memoria."""
    return aplicar(_entrada_local(biblioteca, clave, forma), tintes)


def _paginas(datos):
    if datos[:4] != b"#AMB":
        raise ValueError("Se necesita un AMB HD descomprimido")
    be = lambda x: struct.unpack_from(">I", datos, x)[0]
    cuenta = be(12)
    if not 1 <= cuenta <= 128:
        raise ValueError("Tabla AMB fuera de límites")
    hijos = [(be(k), be(k + 4)) for k in range(32, 32 + 16 * cuenta, 16)]
    azts = [(p, n) for p, n in hijos if datos[p:p + 4] == b"#AZT"]
    if len(azts) != 1:
        raise ValueError("Se requiere una sola tabla AZT")
    a, n = azts[0]
    if a + n != len(datos):
        raise ValueError("La tabla AZT no termina con el AMB")
    total, tabla = be(a + 16), a + be(a + 20)
    if not 1 <= total <= 1024 or tabla + 4 * total > len(datos):
        raise ValueError("Tabla de páginas AZT fuera de límites")
    for t in range(total):
        desc = a + be(tabla + 4*t)
        w, h = struct.unpack_from(">HH", datos, desc + 16)
        p, size = a + be(desc + 20), be(desc + 24)
        if p < tabla + total * 4 or p + size > len(datos):
            raise ValueError(f"Página {t} fuera de la tabla")
        if (w and h and not (w % 4 or h % 4) and size == 128 + w*h and
                datos[p:p+4] == b"DDS " and datos[p+84:p+88] == b"DXT3"):
            yield t, (p + 128, p + size, w, h)


def _modo(valor):
    if not isinstance(valor, dict) or set(valor) not in ({"hsv"}, {"rgb"}):
        raise ValueError("Indica {'hsv':[grados, saturación, valor]} o {'rgb':[rojo, verde, azul]}")
    f, nums = next(iter(valor.items()))
    if (not isinstance(nums, (list, tuple)) or len(nums) != 3 or
            any(type(n) not in (int, float) for n in nums)):
        raise ValueError("El tinte exige tres números")
    limites = (360, 100, 100) if f == "hsv" else (255, 255, 255)
    if any(not (-l if f == "hsv" else 0) <= n <= l for n, l in zip(nums, limites, strict=True)):
        raise ValueError("Un componente está fuera de rango")
    if f == "rgb" and any(n != int(n) for n in nums):
        raise ValueError("RGB requiere bytes enteros")
    return f, tuple(nums)


def _neutral(modo):
    f, x = modo
    return f == "hsv" and (x[0] % 360, *x[1:]) == (0, 0, 0)


def _rgb565(x):
    import numpy as np
    r, g, b = x >> 11, x >> 5 & 63, x & 31
    return np.stack(((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)), axis=-1)


def _a565(rgb):
    import numpy as np
    digits = np.rint(np.asarray(rgb).clip(0, 255) * [31/255, 63/255, 31/255]).astype(np.uint16)
    return (digits[..., 0] << 11) | (digits[..., 1] << 5) | digits[..., 2]


def _seleccion(rgb, regla):
    import numpy as np
    base = np.asarray(regla["paleta"], dtype=float)
    a = rgb.astype(float)
    anc = np.max(np.abs(a[..., None, :] - base), axis=-1).min(-1)
    # Distancia cromática y RGB. La constancia de tono deja pasar las sombras
    # pintadas que se sitúan en la misma dirección de color.
    brillo = a.max(-1)
    pureza = np.ptp(a, axis=-1) / np.maximum(brillo, 1)
    director = a / np.maximum(brillo[..., None], 1)
    normal = base / base.max(-1, keepdims=True)
    t = np.max(np.abs(director[..., None, :] - normal), axis=-1).min(-1)
    satisface = (anc <= regla.get("distancia_rgb", 30)) | (t <= regla.get("desvio_croma", .17))
    if "excluir" in regla:
        fuera = np.max(np.abs(a[..., None, :] - np.asarray(regla["excluir"])), axis=-1).min(-1)
        satisface &= fuera > regla.get("distancia_excluir", 20)
    return satisface & (brillo >= regla.get("brillo_min", 38)) & (pureza >= regla.get("saturacion_min", .18))


def _rgb_nuevo(rgb, modo, ancla):
    from colorsys import rgb_to_hsv, hsv_to_rgb
    f, nums = modo
    h, s, v = rgb_to_hsv(*(i/255 for i in rgb))
    acotar = lambda x: min(1., max(0., x))
    if f == "hsv":
        if s < .08: h = rgb_to_hsv(*(i/255 for i in ancla))[0]     # blanco o gris: su tono es ruido y al saturar daba manchas de otro color
        h, s, v = h + nums[0]/360, acotar(s + nums[1]/100), acotar(v + nums[2]/100)
    else:
        ha, sa, va = rgb_to_hsv(*(i/255 for i in ancla))
        if min(s, sa) < .08: h = ha     # casi gris: su tono es ruido y daba hilos de otro color
        hb, sb, vb = rgb_to_hsv(*(i/255 for i in nums))
        h, s, v = h + hb - ha, acotar(s + sb - sa), acotar(v*vb/max(va, .01))
    return [255*i for i in hsv_to_rgb(h % 1, s, v)]


def _bloques(payload, w, h, regla, modo):
    import numpy as np
    bloques = np.frombuffer(payload, np.uint8).reshape(-1, 16)
    extremos = np.ascontiguousarray(bloques[:, 8:12]).view("<u2")
    rgb = _rgb565(extremos)
    patron = _seleccion(rgb, regla)
    if not patron.any():
        return np.array([], dtype=int), b"", 0
    nuevos = extremos.copy()
    valores, indices = np.unique(extremos[patron], return_inverse=True)
    ajustes = [_rgb_nuevo(color, modo, regla["paleta"][0]) for color in _rgb565(valores)]
    nuevos[patron] = _a565(ajustes)[indices]
    filas = np.nonzero((nuevos != extremos).any(-1))[0]
    if not len(filas):
        return filas, b"", 0
    # Solo se toca un extremo RGB si ningún selector utilizado por un
    # téxel ajeno a la máscara depende de ese extremo.
    q = rgb[filas].astype(np.int32)
    paleta = np.stack((q[:, 0], q[:, 1], (q[:, 0]*2+q[:, 1])//3, (q[:, 0]+2*q[:, 1])//3), axis=1)
    selector = (np.ascontiguousarray(bloques[filas, 12:]).view("<u4") >> np.arange(0, 32, 2, dtype=np.uint32)) & 3
    colores = paleta[np.arange(len(filas))[:, None], selector]
    apto = _seleccion(colores, regla)
    depende = np.stack((selector != 1, selector != 0), axis=-1)
    mueve = depende & (nuevos[filas] != extremos[filas])[:, None, :]
    validos = mueve.any(axis=(1, 2)) & ~(mueve.any(-1) & ~apto).any(-1)
    if "uv" in regla:
        # Rectángulos como coordenadas [u0,v0,u1,v1] vistos en el DDS.
        x, y = filas % (w//4), filas // (w//4)
        dentro = np.zeros(len(filas), bool)
        for u0, v0, u1, v1 in regla["uv"]:
            dentro |= (x*4 >= u0*w) & ((x+1)*4 <= u1*w) & (y*4 >= v0*h) & ((y+1)*4 <= v1*h)
        validos &= dentro
    tocados = int((mueve.any(-1)[validos]).sum())
    filas = filas[validos]
    return filas, nuevos[filas].astype("<u2").tobytes(), tocados


def aplicar(datos, tintes, perfil=None):
    """Devuelve AMB e informe. Solo acepta el AMB base, identificado por SHA-256."""
    if not isinstance(datos, bytes) or not isinstance(tintes, dict):
        raise TypeError("El AMB debe ser bytes y los tintes un diccionario")
    if any(not isinstance(k, str) or not k for k in tintes):
        raise ValueError("Cada zona debe tener un nombre")
    modos = {zona: _modo(valor) for zona, valor in tintes.items()}
    activos = {zona: modo for zona, modo in modos.items() if not _neutral(modo)}
    original = sha256(datos).hexdigest()
    if not activos:
        return datos, {"original_sha256": original, "sha256": original, "zonas": {}, "neutro": True}
    p = _perfil(datos, perfil)
    zonas = p["zonas"]
    if faltan := activos.keys() - zonas.keys():
        raise ValueError(f"Zona sin perfil seguro: {', '.join(sorted(faltan))}. Disponibles: {', '.join(sorted(zonas))}")
    paginas = dict(_paginas(datos))
    resultado = bytearray(datos)
    informe, usados = {}, set()
    for zona, modo in activos.items():
        cambios = []
        for regla in zonas[zona]:
            pagina = regla["pagina"]
            if pagina in p.get("reservadas", ()):
                raise ValueError(f"{zona}: el perfil invade una página reservada")
            if pagina not in paginas:
                raise ValueError(f"La página {pagina} de {zona} no es DXT3 compatible")
            a, b, ancho, alto = paginas[pagina]
            filas, rgb, texeles = _bloques(datos[a:b], ancho, alto, regla, modo)
            for i, fila in enumerate(map(int, filas)):
                # Dos zonas vecinas pueden compartir bloque si cada una mueve su propio extremo.
                for e in (0, 2):
                    offset, nuevo = a + fila*16 + 8 + e, rgb[i*4+e:i*4+e+2]
                    if nuevo == datos[offset:offset+2]:
                        continue
                    if offset in usados:
                        raise ValueError(f"{zona}: solape con otro tinte en bloque {fila}, página {pagina}")
                    usados.add(offset)
                    resultado[offset:offset+2] = nuevo
            if len(filas):
                cambios.append({"pagina": pagina, "bloques_rgb": len(filas), "texeles_alcanzados": texeles})
        if not cambios:
            raise ValueError(f"{zona}: el ajuste no produce color compatible con los téxeles protegidos")
        informe[zona] = cambios
    final = bytes(resultado)
    return final, {"original_sha256": original, "sha256": sha256(final).hexdigest(),
                   "zonas": informe, "neutro": False, "perfil": p["nombre"]}


# Perfil firmado por el AMB original; estas zonas se verificaron en el Taller.
PERFILES = {
    '636170aea9680632ba867a82c6d626518e6924e579e2245f884fa8e47bd3bd1b': {
        "sha256": '636170aea9680632ba867a82c6d626518e6924e579e2245f884fa8e47bd3bd1b',
        "nombre": 'Dario 24',
        "zonas": {
            'torso': [
                {
                    'pagina': 17,
                    'paleta': [[24, 130, 132], [8, 93, 99], [8, 43, 44]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.14,
                },
            ],
            'pantalon': [
                {
                    'pagina': 15,
                    'paleta': [[49, 56, 99], [33, 36, 74]],
                    'distancia_rgb': 18,
                    'desvio_croma': 0.17,
                },
            ],
            'faja': [
                {
                    'pagina': 9,
                    'paleta': [[239, 109, 33], [181, 69, 16], [154, 72, 22], [41, 16, 8]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.12,
                },
            ],
            'botas': [
                {
                    'pagina': 4,
                    'paleta': [[24, 130, 132], [16, 109, 107], [16, 86, 88], [8, 43, 44]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.14,
                },
            ],
            'ojos': [
                {
                    'pagina': 5,
                    'paleta': [[41, 170, 165]],
                    'distancia_rgb': 18,
                    'desvio_croma': 0.07,
                    'saturacion_min': 0.35,
                    "uv": [
                        [0.1640625, 0.1640625, 0.1953125, 0.1796875],
                        [0.171875, 0.671875, 0.1875, 0.6875],
                        [0.171875, 0.921875, 0.1875, 0.9375],
                        [0.296875, 0.15625, 0.328125, 0.1796875],
                        [0.3046875, 0.671875, 0.3203125, 0.6875],
                        [0.3046875, 0.921875, 0.3203125, 0.9296875],
                        [0.6171875, 0.921875, 0.65625, 0.9453125],
                        [0.6640625, 0.4140625, 0.6953125, 0.4296875],
                        [0.6640625, 0.6640625, 0.6953125, 0.6796875],
                        [0.796875, 0.40625, 0.828125, 0.4296875],
                        [0.796875, 0.65625, 0.828125, 0.6796875],
                        [0.796875, 0.921875, 0.828125, 0.9453125],
                    ],
                },
            ],
            'mechas': [
                {
                    'pagina': 18,
                    'paleta': [[66, 93, 148], [16, 24, 57]],
                    'distancia_rgb': 20,
                    'desvio_croma': 0.13,
                },
            ],
        },
    },
    'c723efd70cb2c4efb9e11a7c2e3835d7e42806a65efba85f74e856772940c014': {
        "sha256": 'c723efd70cb2c4efb9e11a7c2e3835d7e42806a65efba85f74e856772940c014',
        "nombre": 'Serena 24',
        "zonas": {
            'torso': [
                {
                    'pagina': 17,
                    'paleta': [[24, 130, 132], [8, 93, 99], [8, 43, 44]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.14,
                },
            ],
            'pantalon': [
                {
                    'pagina': 15,
                    'paleta': [[49, 56, 99], [33, 36, 74]],
                    'distancia_rgb': 18,
                    'desvio_croma': 0.17,
                },
            ],
            'faja': [
                {
                    'pagina': 9,
                    'paleta': [[239, 109, 33], [181, 69, 16], [154, 72, 22], [41, 16, 8]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.12,
                },
            ],
            'botas': [
                {
                    'pagina': 4,
                    'paleta': [[24, 130, 132], [16, 109, 107], [16, 86, 88], [8, 43, 44]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.14,
                },
            ],
            'ojos': [
                {
                    'pagina': 5,
                    'paleta': [[74, 178, 123]],
                    'distancia_rgb': 18,
                    'desvio_croma': 0.07,
                    'saturacion_min': 0.35,
                    "uv": [
                        [0.15625, 0.1875, 0.1796875, 0.2109375],
                        [0.1640625, 0.6953125, 0.171875, 0.703125],
                        [0.1640625, 0.9453125, 0.171875, 0.953125],
                        [0.3203125, 0.1875, 0.34375, 0.2109375],
                        [0.3203125, 0.6875, 0.3359375, 0.6953125],
                        [0.3203125, 0.9375, 0.3359375, 0.9453125],
                        [0.6328125, 0.9453125, 0.65625, 0.9609375],
                        [0.65625, 0.4375, 0.6796875, 0.4609375],
                        [0.65625, 0.6875, 0.6796875, 0.7109375],
                        [0.8046875, 0.9375, 0.828125, 0.953125],
                        [0.8203125, 0.4375, 0.84375, 0.4609375],
                        [0.8203125, 0.6875, 0.84375, 0.7109375],
                    ],
                },
            ],
            'pelo': [
                {
                    'pagina': 18,
                    'paleta': [[255, 255, 255]],
                    'distancia_rgb': 8,
                    'desvio_croma': 0.1,
                    'saturacion_min': 0,
                    'brillo_min': 23,
                },
            ],
        },
    },
    'd61eee79c2d6c1724fe5ad9c7b769644c09886d523b31cc14348d245008fa5e5': {
        "sha256": 'd61eee79c2d6c1724fe5ad9c7b769644c09886d523b31cc14348d245008fa5e5',
        "nombre": 'Noble 24',
        "zonas": {
            'torso': [
                {
                    'pagina': 17,
                    'paleta': [[24, 130, 132], [8, 93, 99], [8, 43, 44]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.14,
                },
            ],
            'pantalon': [
                {
                    'pagina': 15,
                    'paleta': [[49, 56, 99], [33, 36, 74]],
                    'distancia_rgb': 18,
                    'desvio_croma': 0.17,
                },
            ],
            'faja': [
                {
                    'pagina': 9,
                    'paleta': [[239, 109, 33], [181, 69, 16], [154, 72, 22], [41, 16, 8]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.12,
                },
            ],
            'botas': [
                {
                    'pagina': 4,
                    'paleta': [[24, 130, 132], [16, 109, 107], [16, 86, 88], [8, 43, 44]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.14,
                },
            ],
            'ojos': [
                {
                    'pagina': 5,
                    'paleta': [[74, 134, 222]],
                    'distancia_rgb': 18,
                    'desvio_croma': 0.07,
                    'saturacion_min': 0.35,
                    "uv": [
                        [0.1640625, 0.171875, 0.1953125, 0.1953125],
                        [0.1640625, 0.6875, 0.1875, 0.6953125],
                        [0.171875, 0.9375, 0.1796875, 0.9453125],
                        [0.3046875, 0.171875, 0.328125, 0.1875],
                        [0.3125, 0.6796875, 0.328125, 0.6953125],
                        [0.3125, 0.9296875, 0.328125, 0.9453125],
                        [0.625, 0.9375, 0.6484375, 0.9609375],
                        [0.6640625, 0.421875, 0.6953125, 0.4453125],
                        [0.6640625, 0.671875, 0.6953125, 0.6953125],
                        [0.8046875, 0.421875, 0.828125, 0.4375],
                        [0.8046875, 0.671875, 0.828125, 0.6875],
                        [0.8046875, 0.9375, 0.828125, 0.953125],
                    ],
                },
            ],
        },
    },
    'c52cfd3e4288f63969556466cf35359657a2f7d125e62c6d06c0ab62a59074b1': {
        "sha256": 'c52cfd3e4288f63969556466cf35359657a2f7d125e62c6d06c0ab62a59074b1',
        "nombre": 'Serena v2',
        "zonas": {
            'torso': [
                {
                    'pagina': 17,
                    'paleta': [[24, 130, 132], [8, 93, 99], [8, 43, 44]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.14,
                },
            ],
            'pantalon': [
                {
                    'pagina': 15,
                    'paleta': [[49, 56, 99], [33, 36, 74]],
                    'distancia_rgb': 18,
                    'desvio_croma': 0.17,
                },
            ],
            'faja': [
                {
                    'pagina': 9,
                    'paleta': [[239, 109, 33], [181, 69, 16], [154, 72, 22], [41, 16, 8]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.12,
                },
            ],
            'botas': [
                {
                    'pagina': 4,
                    'paleta': [[24, 130, 132], [16, 109, 107], [16, 86, 88], [8, 43, 44]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.14,
                },
            ],
            'ojos': [
                {
                    'pagina': 5,
                    'paleta': [[74, 178, 123]],
                    'distancia_rgb': 18,
                    'desvio_croma': 0.07,
                    'saturacion_min': 0.35,
                    "uv": [
                        [0.15625, 0.1875, 0.1796875, 0.2109375],
                        [0.1640625, 0.6953125, 0.171875, 0.703125],
                        [0.1640625, 0.9453125, 0.171875, 0.953125],
                        [0.3203125, 0.1875, 0.34375, 0.2109375],
                        [0.3203125, 0.6875, 0.3359375, 0.6953125],
                        [0.3203125, 0.9375, 0.3359375, 0.9453125],
                        [0.6328125, 0.9453125, 0.65625, 0.9609375],
                        [0.65625, 0.4375, 0.6796875, 0.4609375],
                        [0.65625, 0.6875, 0.6796875, 0.7109375],
                        [0.8046875, 0.9375, 0.828125, 0.953125],
                        [0.8203125, 0.4375, 0.84375, 0.4609375],
                        [0.8203125, 0.6875, 0.84375, 0.7109375],
                    ],
                },
            ],
            'pelo': [
                {
                    'pagina': 18,
                    'paleta': [[255, 255, 255]],
                    'distancia_rgb': 8,
                    'desvio_croma': 0.1,
                    'saturacion_min': 0,
                    'brillo_min': 23,
                },
            ],
        },
    },
    '28cf6cd370e333dfd4ec7e69ce9057fd5594429033f1fecb7dcd0ab3a805dccf': {
        "sha256": '28cf6cd370e333dfd4ec7e69ce9057fd5594429033f1fecb7dcd0ab3a805dccf',
        "nombre": 'Noble recuperado',
        "zonas": {
            'torso': [
                {
                    'pagina': 17,
                    'paleta': [[24, 130, 132], [8, 93, 99], [8, 43, 44]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.14,
                },
            ],
            'pantalon': [
                {
                    'pagina': 15,
                    'paleta': [[49, 56, 99], [33, 36, 74]],
                    'distancia_rgb': 18,
                    'desvio_croma': 0.17,
                },
            ],
            'faja': [
                {
                    'pagina': 9,
                    'paleta': [[239, 109, 33], [181, 69, 16], [154, 72, 22], [41, 16, 8]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.12,
                },
            ],
            'botas': [
                {
                    'pagina': 4,
                    'paleta': [[24, 130, 132], [16, 109, 107], [16, 86, 88], [8, 43, 44]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.14,
                },
            ],
            'ojos': [
                {
                    'pagina': 5,
                    'paleta': [[74, 134, 222]],
                    'distancia_rgb': 18,
                    'desvio_croma': 0.07,
                    'saturacion_min': 0.35,
                    "uv": [
                        [0.15625, 0.1796875, 0.1796875, 0.1953125],
                        [0.1640625, 0.6796875, 0.1796875, 0.6953125],
                        [0.1640625, 0.9140625, 0.171875, 0.921875],
                        [0.1640625, 0.9296875, 0.1796875, 0.9375],
                        [0.3203125, 0.1796875, 0.34375, 0.1953125],
                        [0.3203125, 0.6796875, 0.3359375, 0.6953125],
                        [0.3203125, 0.9296875, 0.3359375, 0.9375],
                        [0.328125, 0.9140625, 0.3359375, 0.921875],
                        [0.65625, 0.9296875, 0.6796875, 0.9453125],
                        [0.671875, 0.4375, 0.6875, 0.453125],
                        [0.671875, 0.6796875, 0.6796875, 0.6875],
                        [0.6953125, 0.4375, 0.703125, 0.453125],
                        [0.8203125, 0.6796875, 0.828125, 0.6875],
                        [0.8203125, 0.9296875, 0.84375, 0.9453125],
                        [0.8359375, 0.4375, 0.8671875, 0.453125],
                    ],
                },
            ],
        },
    },
    '9ae5ce58da4a1fd10c97d724af315a812eeea7afcad87f189761196b5d942418': {
        "sha256": '9ae5ce58da4a1fd10c97d724af315a812eeea7afcad87f189761196b5d942418',
        "nombre": 'Saiyan 24',
        "zonas": {
            'pantalon': [
                {
                    'pagina': 4,
                    'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.13,
                },
            ],
            'brazales': [
                {
                    'pagina': 5,
                    'paleta': [[33, 146, 140]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.13,
                },
            ],
            'torso': [
                {
                    'pagina': 13,
                    'paleta': [[33, 146, 140]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.13,
                },
            ],
        },
    },
    '4cd64527e8772d46db8e7016307cf31e918b964711bfb937ebf0a24d6b47b7f3': {
        "sha256": '4cd64527e8772d46db8e7016307cf31e918b964711bfb937ebf0a24d6b47b7f3',
        "nombre": 'Androide 24',
        "zonas": {
            'torso': [
                {
                    'pagina': 17,
                    'paleta': [[49, 142, 156], [33, 101, 115]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.13,
                },
            ],
            'adornos': [
                {
                    'pagina': 11,
                    'paleta': [[247, 190, 74], [189, 125, 41]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.13,
                },
                {
                    'pagina': 12,
                    'paleta': [[247, 190, 74], [189, 125, 41]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.13,
                },
            ],
            'pantalon': [
                {
                    'pagina': 18,
                    'paleta': [[74, 56, 99], [107, 85, 132], [41, 32, 66]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.1,
                },
            ],
        },
    },
    'bf39b2f77084e76a7cc94f71d10ab2a5236ddfb86b99446c26dc135ddf178d6a': {
        "sha256": 'bf39b2f77084e76a7cc94f71d10ab2a5236ddfb86b99446c26dc135ddf178d6a',
        "nombre": 'Saiyan v2',
        "zonas": {
            'pantalon': [
                {
                    'pagina': 4,
                    'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.13,
                },
            ],
            'brazales': [
                {
                    'pagina': 5,
                    'paleta': [[33, 146, 140]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.13,
                },
            ],
            'torso': [
                {
                    'pagina': 13,
                    'paleta': [[33, 146, 140]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.13,
                },
            ],
        },
    },
    'd8ec3a8dd104497f1e806e0ec4e9ffe1ec2b19a39cd8167f6243d57304aa43ab': {
        "sha256": 'd8ec3a8dd104497f1e806e0ec4e9ffe1ec2b19a39cd8167f6243d57304aa43ab',
        "nombre": 'Androide v2',
        "zonas": {
            'torso': [
                {
                    'pagina': 17,
                    'paleta': [[49, 142, 156], [33, 101, 115]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.13,
                },
            ],
            'adornos': [
                {
                    'pagina': 11,
                    'paleta': [[247, 190, 74], [189, 125, 41]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.13,
                },
                {
                    'pagina': 12,
                    'paleta': [[247, 190, 74], [189, 125, 41]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.13,
                },
            ],
            'pantalon': [
                {
                    'pagina': 18,
                    'paleta': [[74, 56, 99], [107, 85, 132], [41, 32, 66]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.1,
                },
            ],
        },
    },
    'ed0d1ce78eb51d7a07ffb686bb4bed221afecdcb5bf54e6a8836286cf776646e': {
        "sha256": 'ed0d1ce78eb51d7a07ffb686bb4bed221afecdcb5bf54e6a8836286cf776646e',
        "nombre": 'Namek 24',
        "zonas": {
            'torso': [
                {
                    'pagina': 12,
                    'paleta': [[24, 134, 140], [14, 88, 98]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.13,
                },
            ],
            'pantalon': [
                {
                    'pagina': 14,
                    'paleta': [[41, 60, 115], [16, 28, 66], [66, 81, 132]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.09,
                },
            ],
            'adorno': [
                {
                    'pagina': 13,
                    'paleta': [[140, 16, 16], [214, 40, 33]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.08,
                },
            ],
        },
    },
    '2052ddd32be09f5b868ed3d88419fe839adcf2f7e49af104eac3756bdcd5ed56': {
        "sha256": '2052ddd32be09f5b868ed3d88419fe839adcf2f7e49af104eac3756bdcd5ed56',
        "nombre": 'Nácar 27',
        "zonas": {
            'casco': [
                {
                    'pagina': 7,
                    'paleta': [[24, 150, 132], [8, 81, 82], [140, 239, 206]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.13,
                },
            ],
            'armadura': [
                {
                    'pagina': 10,
                    'paleta': [[231, 170, 57]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.13,
                },
            ],
            'piel': [
                {
                    'pagina': 2,
                    'paleta': [[214, 195, 239], [173, 142, 206]],
                    'distancia_rgb': 14,
                    'desvio_croma': 0.07,
                    'saturacion_min': 0.12,
                },
                {
                    'pagina': 4,
                    'paleta': [[214, 195, 239], [173, 142, 206]],
                    'distancia_rgb': 14,
                    'desvio_croma': 0.07,
                    'saturacion_min': 0.12,
                },
                {
                    'pagina': 6,
                    'paleta': [[214, 195, 239], [173, 142, 206]],
                    'distancia_rgb': 14,
                    'desvio_croma': 0.07,
                    'saturacion_min': 0.12,
                },
                {
                    'pagina': 11,
                    'paleta': [[214, 195, 239], [173, 142, 206]],
                    'distancia_rgb': 14,
                    'desvio_croma': 0.07,
                    'saturacion_min': 0.12,
                },
            ],
        },
    },
    '219ccbe11366c5d47fe4e5ccec17c1b32a306da8d6f82a6f5a68ce28b7d6c288': {
        "sha256": '219ccbe11366c5d47fe4e5ccec17c1b32a306da8d6f82a6f5a68ce28b7d6c288',
        "nombre": 'Nácar 38',
        "zonas": {
            'casco': [
                {
                    'pagina': 16,
                    'paleta': [[57, 69, 181], [148, 170, 247], [24, 32, 107]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.13,
                },
            ],
            'armadura': [
                {
                    'pagina': 17,
                    'paleta': [[231, 170, 57]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.13,
                },
            ],
            'piel': [
                {
                    'pagina': 0,
                    'paleta': [[239, 178, 206], [222, 154, 189]],
                    'distancia_rgb': 14,
                    'desvio_croma': 0.07,
                    'saturacion_min': 0.15,
                },
                {
                    'pagina': 7,
                    'paleta': [[239, 178, 206], [222, 154, 189]],
                    'distancia_rgb': 14,
                    'desvio_croma': 0.07,
                    'saturacion_min': 0.15,
                },
                {
                    'pagina': 12,
                    'paleta': [[239, 178, 206], [222, 154, 189]],
                    'distancia_rgb': 14,
                    'desvio_croma': 0.07,
                    'saturacion_min': 0.15,
                },
                {
                    'pagina': 18,
                    'paleta': [[239, 178, 206], [222, 154, 189]],
                    'distancia_rgb': 14,
                    'desvio_croma': 0.07,
                    'saturacion_min': 0.15,
                },
            ],
        },
    },
    '52945b5b68b5e6abd8d91a600ea5385bb3b1b0ae1f36e32ce47821213d97c148': {
        "sha256": '52945b5b68b5e6abd8d91a600ea5385bb3b1b0ae1f36e32ce47821213d97c148',
        "nombre": 'Majin 24',
        "zonas": {
            'torso': [
                {
                    'pagina': 8,
                    'paleta': [[24, 134, 140], [8, 85, 99]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.13,
                },
            ],
            'pantalon': [
                {
                    'pagina': 3,
                    'paleta': [[41, 52, 107], [66, 81, 132]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.1,
                },
            ],
            'adornos': [
                {
                    'pagina': 12,
                    'paleta': [[222, 48, 49], [148, 20, 33]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.08,
                },
            ],
            'capa': [
                {
                    'pagina': 13,
                    'paleta': [[57, 77, 148], [41, 52, 115], [82, 105, 181]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.13,
                },
            ],
        },
    },
    '6dc0290dac5417c610d291b44f146551daa3e673e09fa59ca3ae2c026d67c531': {
        "sha256": '6dc0290dac5417c610d291b44f146551daa3e673e09fa59ca3ae2c026d67c531',
        "nombre": 'Nimba 24',
        "zonas": {
            'torso': [
                {
                    'pagina': 14,
                    'paleta': [[66, 113, 140], [44, 75, 93]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.09,
                },
            ],
            'panuelo': [
                {
                    'pagina': 6,
                    'paleta': [[198, 81, 181], [156, 52, 140], [115, 36, 107]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.07,
                },
            ],
            'adorno': [
                {
                    'pagina': 0,
                    'paleta': [[222, 65, 66], [165, 40, 49]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.09,
                },
            ],
            'piel': [
                {
                    'pagina': 4,
                    'paleta': [[255, 215, 239], [231, 170, 198]],
                    'distancia_rgb': 13,
                    'desvio_croma': 0.055,
                    'saturacion_min': 0.11,
                },
                {
                    'pagina': 12,
                    'paleta': [[255, 215, 239], [231, 170, 198]],
                    'distancia_rgb': 13,
                    'desvio_croma': 0.055,
                    'saturacion_min': 0.11,
                },
                {
                    'pagina': 13,
                    'paleta': [[255, 215, 239], [231, 170, 198]],
                    'distancia_rgb': 13,
                    'desvio_croma': 0.055,
                    'saturacion_min': 0.11,
                },
                {
                    'pagina': 14,
                    'paleta': [[255, 215, 239], [231, 170, 198]],
                    'distancia_rgb': 13,
                    'desvio_croma': 0.055,
                    'saturacion_min': 0.11,
                },
            ],
            'ojos': [
                {
                    'pagina': 12,
                    'paleta': [[247, 48, 41]],
                    'distancia_rgb': 16,
                    'desvio_croma': 0.06,
                    'saturacion_min': 0.6,
                    "uv": [
                        [0.1484375, 0.1640625, 0.1875, 0.203125],
                        [0.1484375, 0.6484375, 0.1875, 0.6875],
                        [0.15625, 0.90625, 0.1875, 0.9453125],
                        [0.3125, 0.1640625, 0.3515625, 0.203125],
                        [0.3125, 0.6484375, 0.3515625, 0.6875],
                        [0.3125, 0.90625, 0.34375, 0.9453125],
                        [0.6484375, 0.4140625, 0.6875, 0.453125],
                        [0.6484375, 0.6640625, 0.6875, 0.703125],
                        [0.6484375, 0.9140625, 0.6875, 0.953125],
                        [0.8125, 0.4140625, 0.8515625, 0.453125],
                        [0.8125, 0.6640625, 0.8515625, 0.703125],
                        [0.8125, 0.9140625, 0.8515625, 0.953125],
                    ],
                },
            ],
        },
    },
    'b7f79a14dded3bd14435d8ea8aba08db3ff5623f70b6c4d838408a3bc8e01b57': {
        "sha256": 'b7f79a14dded3bd14435d8ea8aba08db3ff5623f70b6c4d838408a3bc8e01b57',
        "nombre": 'Nimba v2',
        "zonas": {
            'torso': [
                {
                    'pagina': 14,
                    'paleta': [[49, 178, 181], [66, 113, 140], [44, 75, 93]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.08,
                },
            ],
            'panos': [
                {
                    'pagina': 11,
                    'paleta': [[33, 121, 115], [16, 85, 90]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.1,
                },
            ],
            'faja': [
                {
                    'pagina': 11,
                    'paleta': [[206, 69, 99]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.08,
                },
            ],
            'piel': [
                {
                    'pagina': 4,
                    'paleta': [[255, 215, 239], [231, 170, 198]],
                    'distancia_rgb': 13,
                    'desvio_croma': 0.055,
                    'saturacion_min': 0.11,
                },
                {
                    'pagina': 12,
                    'paleta': [[255, 215, 239], [231, 170, 198]],
                    'distancia_rgb': 13,
                    'desvio_croma': 0.055,
                    'saturacion_min': 0.11,
                },
                {
                    'pagina': 13,
                    'paleta': [[255, 215, 239], [231, 170, 198]],
                    'distancia_rgb': 13,
                    'desvio_croma': 0.055,
                    'saturacion_min': 0.11,
                },
                {
                    'pagina': 14,
                    'paleta': [[255, 215, 239], [231, 170, 198]],
                    'distancia_rgb': 13,
                    'desvio_croma': 0.055,
                    'saturacion_min': 0.11,
                },
            ],
            'ojos': [
                {
                    'pagina': 12,
                    'paleta': [[247, 48, 41]],
                    'distancia_rgb': 16,
                    'desvio_croma': 0.06,
                    'saturacion_min': 0.6,
                    "uv": [
                        [0.1484375, 0.1640625, 0.1875, 0.203125],
                        [0.1484375, 0.6484375, 0.1875, 0.6875],
                        [0.15625, 0.90625, 0.1875, 0.9453125],
                        [0.3125, 0.1640625, 0.3515625, 0.203125],
                        [0.3125, 0.6484375, 0.3515625, 0.6875],
                        [0.3125, 0.90625, 0.34375, 0.9453125],
                        [0.6484375, 0.4140625, 0.6875, 0.453125],
                        [0.6484375, 0.6640625, 0.6875, 0.703125],
                        [0.6484375, 0.9140625, 0.6875, 0.953125],
                        [0.8125, 0.4140625, 0.8515625, 0.453125],
                        [0.8125, 0.6640625, 0.8515625, 0.703125],
                        [0.8125, 0.9140625, 0.8515625, 0.953125],
                    ],
                },
            ],
        },
    },
    '4f8f2685bd57c91f3e8f4d3a91f6afbaaa05a87264e6895bf610731cc356e3da': {
        "sha256": '4f8f2685bd57c91f3e8f4d3a91f6afbaaa05a87264e6895bf610731cc356e3da',
        "nombre": 'Siniestro a01 forma 0',
        "reservadas": [0, 1, 2, 3, 5, 10, 13, 14, 18],
        "zonas": {
            'torso': [
                {
                    'pagina': 17,
                    'paleta': [[24, 130, 132], [8, 93, 99], [8, 43, 44]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.14,
                },
            ],
            'pantalon': [
                {
                    'pagina': 15,
                    'paleta': [[49, 56, 99], [33, 36, 74]],
                    'distancia_rgb': 18,
                    'desvio_croma': 0.17,
                },
            ],
            'faja': [
                {
                    'pagina': 9,
                    'paleta': [[239, 109, 33], [181, 69, 16], [154, 72, 22], [41, 16, 8]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.12,
                },
            ],
            'botas': [
                {
                    'pagina': 4,
                    'paleta': [[24, 130, 132], [16, 109, 107], [16, 86, 88], [8, 43, 44]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.14,
                },
            ],
        },
    },
    '7ed4c03c1ff99688349baa3c48d59df7fc331d2721a2d6657c055f0a48e4b23d': {
        "sha256": '7ed4c03c1ff99688349baa3c48d59df7fc331d2721a2d6657c055f0a48e4b23d',
        "nombre": 'Alisio a01 forma 1',
        "reservadas": [1, 3, 4, 6, 7, 12, 15, 16, 17],
        "zonas": {
            'pantalon': [
                {
                    'pagina': 0,
                    'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'brazales': [
                {
                    'pagina': 2,
                    'paleta': [[33, 146, 140], [16, 101, 99]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'torso': [
                {
                    'pagina': 14,
                    'paleta': [[33, 146, 140], [22, 97, 93]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
        },
    },
    '8f2083e1466a4548b41603554f1aa7aedd71e45fff3a8e0b7a73c2720339f8be': {
        "sha256": '8f2083e1466a4548b41603554f1aa7aedd71e45fff3a8e0b7a73c2720339f8be',
        "nombre": 'Alisio a01 forma 2',
        "reservadas": [0, 1, 6, 8, 9, 13, 16, 17, 18],
        "zonas": {
            'pantalon': [
                {
                    'pagina': 2,
                    'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'brazales': [
                {
                    'pagina': 4,
                    'paleta': [[33, 146, 140], [16, 101, 99]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'torso': [
                {
                    'pagina': 15,
                    'paleta': [[33, 146, 140], [22, 97, 93]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
        },
    },
    '51fa0a8a56798255a236d2b4e79636a26598b0cdca02171daad00927b296753e': {
        "sha256": '51fa0a8a56798255a236d2b4e79636a26598b0cdca02171daad00927b296753e',
        "nombre": 'Alisio a01 forma 3',
        "reservadas": [1, 2, 3, 4, 7, 8, 12, 14, 15],
        "zonas": {
            'pantalon': [
                {
                    'pagina': 0,
                    'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'brazales': [
                {
                    'pagina': 13,
                    'paleta': [[33, 146, 140], [16, 101, 99]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'torso': [
                {
                    'pagina': 6,
                    'paleta': [[33, 146, 140], [22, 97, 93]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
        },
    },
    '745cc773e7602c635d3235531479017fe102174b09172f5f5aa1a41bac08bdbe': {
        "sha256": '745cc773e7602c635d3235531479017fe102174b09172f5f5aa1a41bac08bdbe',
        "nombre": 'Alisio a01 forma 4',
        "reservadas": [0, 1, 2, 7, 10, 14, 15, 17, 18],
        "zonas": {
            'pantalon': [
                {
                    'pagina': 4,
                    'paleta': [[222, 255, 231], [206, 239, 214], [148, 170, 148]],
                    'distancia_rgb': 12,
                    'desvio_croma': 0.045,
                    'brillo_min': 54,
                    'saturacion_min': 0.075,
                },
            ],
        },
    },
    'b6ef39d0a81dd255b0386ce4633a03b35370f63a623241a099010566c7ad16ea': {
        "sha256": 'b6ef39d0a81dd255b0386ce4633a03b35370f63a623241a099010566c7ad16ea',
        "nombre": 'Nimba · Túnica clásica a01 forma 0',
        "reservadas": [0, 2, 4, 7, 12, 13],
        "zonas": {
            'torso': [
                {
                    'pagina': 14,
                    'paleta': [[49, 178, 181], [66, 113, 140], [44, 75, 93]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'panos': [
                {
                    'pagina': 11,
                    'paleta': [[33, 121, 115], [16, 85, 90]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'faja': [
                {
                    'pagina': 11,
                    'paleta': [[206, 69, 99]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.07,
                    'brillo_min': 54,
                },
            ],
        },
    },
    'ab1a782535304b2d764997aa81218d6482723c93005b68115b4eac7e47ac5724': {
        "sha256": 'ab1a782535304b2d764997aa81218d6482723c93005b68115b4eac7e47ac5724',
        "nombre": 'Serena · Gi ligero a01 forma 0',
        "reservadas": [0, 1, 2, 3, 5, 10, 13, 14, 18],
        "zonas": {
            'torso': [
                {
                    'pagina': 17,
                    'paleta': [[24, 130, 132], [8, 93, 99], [8, 43, 44]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.14,
                },
            ],
            'pantalon': [
                {
                    'pagina': 15,
                    'paleta': [[49, 56, 99], [33, 36, 74]],
                    'distancia_rgb': 18,
                    'desvio_croma': 0.17,
                },
            ],
            'faja': [
                {
                    'pagina': 9,
                    'paleta': [[239, 109, 33], [181, 69, 16], [154, 72, 22], [41, 16, 8]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.12,
                },
            ],
            'botas': [
                {
                    'pagina': 4,
                    'paleta': [[24, 130, 132], [16, 109, 107], [16, 86, 88], [8, 43, 44]],
                    'distancia_rgb': 25,
                    'desvio_croma': 0.14,
                },
            ],
        },
    },
    'dfd35e421c56275023eb2108b4ba28605c7b6e77a3fcce2f8cf1f964c4073faa': {
        "sha256": 'dfd35e421c56275023eb2108b4ba28605c7b6e77a3fcce2f8cf1f964c4073faa',
        "nombre": 'Arista a01 forma 0',
        "reservadas": [0, 1, 2, 7, 10, 14, 15, 17, 18],
        "zonas": {
            'pantalon': [
                {
                    'pagina': 4,
                    'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'brazales': [
                {
                    'pagina': 5,
                    'paleta': [[33, 146, 140], [16, 101, 99]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'torso': [
                {
                    'pagina': 13,
                    'paleta': [[57, 85, 99], [74, 97, 115]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
        },
    },
    '3c3a4999e244d6cb0aa6eae79c318295a795733fb510139dbdf488ca3c8abe79': {
        "sha256": '3c3a4999e244d6cb0aa6eae79c318295a795733fb510139dbdf488ca3c8abe79',
        "nombre": 'Arista a01 forma 1',
        "reservadas": [1, 3, 4, 6, 7, 12, 15, 16, 17],
        "zonas": {
            'pantalon': [
                {
                    'pagina': 0,
                    'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'brazales': [
                {
                    'pagina': 2,
                    'paleta': [[33, 146, 140], [16, 101, 99]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'torso': [
                {
                    'pagina': 14,
                    'paleta': [[57, 85, 99], [74, 97, 115]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
        },
    },
    'e244cc9db17230f2085589568e0f76c8a3b79461ea566dad0ec1cd02d9057758': {
        "sha256": 'e244cc9db17230f2085589568e0f76c8a3b79461ea566dad0ec1cd02d9057758',
        "nombre": 'Arista a01 forma 2',
        "reservadas": [0, 1, 6, 8, 9, 13, 16, 17, 18],
        "zonas": {
            'pantalon': [
                {
                    'pagina': 2,
                    'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'brazales': [
                {
                    'pagina': 4,
                    'paleta': [[33, 146, 140], [16, 101, 99]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'torso': [
                {
                    'pagina': 15,
                    'paleta': [[57, 85, 99], [74, 97, 115]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
        },
    },
    'a4e142050a840718b0d921859c4b7b16f908fa6c779635c3b6fa8e30addb329c': {
        "sha256": 'a4e142050a840718b0d921859c4b7b16f908fa6c779635c3b6fa8e30addb329c',
        "nombre": 'Arista a01 forma 3',
        "reservadas": [1, 2, 3, 4, 7, 8, 12, 14, 15],
        "zonas": {
            'pantalon': [
                {
                    'pagina': 0,
                    'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'brazales': [
                {
                    'pagina': 13,
                    'paleta': [[33, 146, 140], [16, 101, 99]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'torso': [
                {
                    'pagina': 6,
                    'paleta': [[57, 85, 99], [74, 97, 115]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
        },
    },
    '04b6192d64561bed07b85eb0960254404849444f1a1015fd1905726244a82467': {
        "sha256": '04b6192d64561bed07b85eb0960254404849444f1a1015fd1905726244a82467',
        "nombre": 'Arista a01 forma 4',
        "reservadas": [0, 1, 2, 7, 10, 14, 15, 17, 18],
        "zonas": {
            'pantalon': [
                {
                    'pagina': 4,
                    'paleta': [[222, 255, 231], [206, 239, 214], [148, 170, 148]],
                    'distancia_rgb': 12,
                    'desvio_croma': 0.045,
                    'brillo_min': 54,
                    'saturacion_min': 0.075,
                },
            ],
        },
    },
    'f804f89e756d746dc964900cedd9d7b6db32094aed367f1eb8d29cf589ca81b2': {
        "sha256": 'f804f89e756d746dc964900cedd9d7b6db32094aed367f1eb8d29cf589ca81b2',
        "nombre": 'Iria a01 forma 0',
        "reservadas": [0, 1, 2, 3, 4, 6, 10, 14, 15, 16],
        "zonas": {
            'torso': [
                {
                    'pagina': 17,
                    'paleta': [[49, 142, 156], [33, 101, 115]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'adornos': [
                {
                    'pagina': 11,
                    'paleta': [[247, 190, 74], [189, 125, 41]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
                {
                    'pagina': 12,
                    'paleta': [[247, 190, 74], [189, 125, 41]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'pantalon': [
                {
                    'pagina': 18,
                    'paleta': [[90, 56, 107], [107, 85, 132], [57, 32, 74]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
        },
    },
    '03a50a1d80f6ace2d01916d16b4bad4c5ce9e64272dd57d0bbd36f35c241e5eb': {
        "sha256": '03a50a1d80f6ace2d01916d16b4bad4c5ce9e64272dd57d0bbd36f35c241e5eb',
        "nombre": 'Ascua a01 forma 0',
        "reservadas": [0, 1, 3, 5, 6, 10, 13, 14, 18],
        "zonas": {
            'torso': [
                {
                    'pagina': 17,
                    'paleta': [[107, 85, 123], [74, 60, 90]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'faja': [
                {
                    'pagina': 9,
                    'paleta': [[189, 101, 49], [140, 69, 33]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'pantalon': [
                {
                    'pagina': 15,
                    'paleta': [[41, 52, 74], [33, 36, 57]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'botas': [
                {
                    'pagina': 4,
                    'paleta': [[24, 130, 132], [16, 109, 107]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'adorno': [
                {
                    'pagina': 2,
                    'paleta': [[107, 65, 82], [140, 97, 123]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
        },
    },
    '08f84bc42f9d6a592b4690ea08bc7465f76d14c73f07588c28d3bd35be17f1c7': {
        "sha256": '08f84bc42f9d6a592b4690ea08bc7465f76d14c73f07588c28d3bd35be17f1c7',
        "nombre": 'Vespera a01 forma 0',
        "reservadas": [0, 1, 3, 5, 6, 10, 13, 14, 18],
        "zonas": {
            'torso': [
                {
                    'pagina': 17,
                    'paleta': [[66, 121, 140], [41, 85, 99]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'faja': [
                {
                    'pagina': 9,
                    'paleta': [[173, 89, 57], [132, 56, 41]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'pantalon': [
                {
                    'pagina': 15,
                    'paleta': [[49, 65, 82], [33, 44, 57]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'botas': [
                {
                    'pagina': 4,
                    'paleta': [[24, 130, 132], [16, 109, 107]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'adorno': [
                {
                    'pagina': 2,
                    'paleta': [[82, 109, 132], [115, 142, 165]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
        },
    },
    '16a96708d7507e1df8de2f5f361148dc9adfa02eefb67c003873e786831730e1': {
        "sha256": '16a96708d7507e1df8de2f5f361148dc9adfa02eefb67c003873e786831730e1',
        "nombre": 'APEX a01 forma 0',
        "reservadas": [4, 7, 12, 17],
        "zonas": {
            'placas': [
                {
                    'pagina': 16,
                    'paleta': [[181, 73, 74]],
                    'distancia_rgb': 16,
                    'desvio_croma': 0.075,
                    'brillo_min': 54,
                },
            ],
        },
    },
    '0b365595150cedc9b7db34eed054c4b3110934541983d626e92cbc0939d1c4af': {
        "sha256": '0b365595150cedc9b7db34eed054c4b3110934541983d626e92cbc0939d1c4af',
        "nombre": 'NEXUS a01 forma 0',
        "reservadas": [0, 2, 6, 10],
        "zonas": {
            'placas': [
                {
                    'pagina': 7,
                    'paleta': [[74, 154, 132]],
                    'distancia_rgb': 16,
                    'desvio_croma': 0.075,
                    'brillo_min': 54,
                },
            ],
        },
    },
    '97859aa5836e93fdd2da195f0476b4d24c5189267891bc0c81777e8dd356e29a': {
        "sha256": '97859aa5836e93fdd2da195f0476b4d24c5189267891bc0c81777e8dd356e29a',
        "nombre": 'Nácar · Abierto a01 forma 0',
        "reservadas": [0, 2, 4, 6, 11],
        "zonas": {
            'casco': [
                {
                    'pagina': 7,
                    'paleta': [[24, 150, 132], [8, 81, 82], [140, 239, 206]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'armadura': [
                {
                    'pagina': 10,
                    'paleta': [[231, 170, 57]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
        },
    },
    '65e83ef901f320107983be818398992b7a5a58d804e9e9041a581388e650504e': {
        "sha256": '65e83ef901f320107983be818398992b7a5a58d804e9e9041a581388e650504e',
        "nombre": 'Nácar · Placa lisa a01 forma 0',
        "reservadas": [0, 4, 7, 10, 11, 12, 18],
        "zonas": {
            'casco': [
                {
                    'pagina': 16,
                    'paleta': [[82, 52, 231], [41, 24, 132], [148, 170, 247]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'armadura': [
                {
                    'pagina': 17,
                    'paleta': [[231, 170, 57]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
        },
    },
    '32bde1409582bde9d96b280b45a81fba5e7bdbd99cf773db38b73b74b184f968': {
        "sha256": '32bde1409582bde9d96b280b45a81fba5e7bdbd99cf773db38b73b74b184f968',
        "nombre": 'Nácar · Quilla a01 forma 0',
        "reservadas": [0, 4, 7, 10, 11, 12, 18],
        "zonas": {
            'casco': [
                {
                    'pagina': 16,
                    'paleta': [[57, 69, 181], [24, 32, 107], [148, 170, 247]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'armadura': [
                {
                    'pagina': 17,
                    'paleta': [[231, 170, 57]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
        },
    },
    '4c7115dfe92732976b7178b77a88162b40e12bf99b33e034121eec83027fa3f8': {
        "sha256": '4c7115dfe92732976b7178b77a88162b40e12bf99b33e034121eec83027fa3f8',
        "nombre": 'Nácar · Ranuras a01 forma 0',
        "reservadas": [0, 2, 4, 6, 11],
        "zonas": {
            'casco': [
                {
                    'pagina': 7,
                    'paleta': [[41, 117, 165], [16, 65, 107], [181, 190, 255]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'armadura': [
                {
                    'pagina': 10,
                    'paleta': [[231, 170, 57]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
        },
    },
    'e5ae4aeafc3d25f26ead69ab834c24e78b8f54cc8b5ca92390e2d0e507fae40f': {
        "sha256": 'e5ae4aeafc3d25f26ead69ab834c24e78b8f54cc8b5ca92390e2d0e507fae40f',
        "nombre": 'Sural · Gola a01 forma 0',
        "reservadas": [2, 4, 5, 6, 8, 10, 11],
        "zonas": {
            'torso': [
                {
                    'pagina': 12,
                    'paleta': [[24, 134, 140], [14, 88, 98]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'pantalon': [
                {
                    'pagina': 14,
                    'paleta': [[41, 60, 115], [16, 28, 66], [66, 81, 132]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'adorno': [
                {
                    'pagina': 13,
                    'paleta': [[140, 16, 16], [214, 40, 33]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.075,
                    'brillo_min': 54,
                },
            ],
        },
    },
    '4180c93d365cf8b4afd4b60a0bf58c24addae4096919f19dafb2dc5ba8338acb': {
        "sha256": '4180c93d365cf8b4afd4b60a0bf58c24addae4096919f19dafb2dc5ba8338acb',
        "nombre": 'Sural · Vigía a01 forma 0',
        "reservadas": [2, 4, 5, 6, 8, 10, 11],
        "zonas": {
            'torso': [
                {
                    'pagina': 12,
                    'paleta': [[33, 154, 115], [66, 97, 115]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'pantalon': [
                {
                    'pagina': 14,
                    'paleta': [[49, 73, 90], [82, 97, 107], [24, 36, 49]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.1,
                    'brillo_min': 54,
                },
            ],
            'adorno': [
                {
                    'pagina': 13,
                    'paleta': [[140, 16, 16], [214, 40, 33]],
                    'distancia_rgb': 22,
                    'desvio_croma': 0.075,
                    'brillo_min': 54,
                },
            ],
        },
    },
}


PERFILES['1ef2e72c4d890b6988cacfcf918df3faf20d31fd5a468a028a9007e75cd10245'] = {**PERFILES['0b365595150cedc9b7db34eed054c4b3110934541983d626e92cbc0939d1c4af'], "sha256": '1ef2e72c4d890b6988cacfcf918df3faf20d31fd5a468a028a9007e75cd10245', "nombre": "NEXUS v5 forma 0"}


# Prendas verificadas sobre las fichas Kaioshin de a02.
PERFILES.update({'0dfff95e03730067904a6b162c530b8dc9d94b7fd69b695fbe050d3bcf07fbee': {'sha256': '0dfff95e03730067904a6b162c530b8dc9d94b7fd69b695fbe050d3bcf07fbee',
                                                                      'nombre': 'Aster a02 forma '
                                                                                '0',
                                                                      'reservadas': [0,
                                                                                     1,
                                                                                     2,
                                                                                     3,
                                                                                     5,
                                                                                     6,
                                                                                     9,
                                                                                     10,
                                                                                     13,
                                                                                     14,
                                                                                     17,
                                                                                     18],
                                                                      'zonas': {'mangas': [{'pagina': 7,
                                                                                            'paleta': [[165,
                                                                                                        182,
                                                                                                        214]],
                                                                                            'distancia_rgb': 13,
                                                                                            'desvio_croma': 0.06,
                                                                                            'brillo_min': 52,
                                                                                            'saturacion_min': 0.1}],
                                                                                'pantalon': [{'pagina': 15,
                                                                                              'paleta': [[148,
                                                                                                          170,
                                                                                                          206],
                                                                                                         [99,
                                                                                                          117,
                                                                                                          148]],
                                                                                              'distancia_rgb': 13,
                                                                                              'desvio_croma': 0.06,
                                                                                              'brillo_min': 52,
                                                                                              'saturacion_min': 0.12}],
                                                                                'botas': [{'pagina': 4,
                                                                                           'paleta': [[189,
                                                                                                       40,
                                                                                                       66],
                                                                                                      [198,
                                                                                                       44,
                                                                                                       49],
                                                                                                      [82,
                                                                                                       16,
                                                                                                       33]],
                                                                                           'distancia_rgb': 13,
                                                                                           'desvio_croma': 0.06,
                                                                                           'brillo_min': 52,
                                                                                           'saturacion_min': 0.12}]}},
 'a452d64c33a7e9a7d70a07116ae056e983deae0194cd4513574c6850d9a45d0c': {'sha256': 'a452d64c33a7e9a7d70a07116ae056e983deae0194cd4513574c6850d9a45d0c',
                                                                      'nombre': 'Aster · Guardián '
                                                                                'a02 forma 0',
                                                                      'reservadas': [0,
                                                                                     1,
                                                                                     2,
                                                                                     3,
                                                                                     5,
                                                                                     6,
                                                                                     9,
                                                                                     10,
                                                                                     13,
                                                                                     14,
                                                                                     17,
                                                                                     18],
                                                                      'zonas': {'mangas': [{'pagina': 7,
                                                                                            'paleta': [[132,
                                                                                                        166,
                                                                                                        206]],
                                                                                            'distancia_rgb': 13,
                                                                                            'desvio_croma': 0.06,
                                                                                            'brillo_min': 52,
                                                                                            'saturacion_min': 0.1}],
                                                                                'pantalon': [{'pagina': 15,
                                                                                              'paleta': [[123,
                                                                                                          158,
                                                                                                          198],
                                                                                                         [82,
                                                                                                          109,
                                                                                                          140]],
                                                                                              'distancia_rgb': 13,
                                                                                              'desvio_croma': 0.06,
                                                                                              'brillo_min': 52,
                                                                                              'saturacion_min': 0.12}],
                                                                                'botas': [{'pagina': 4,
                                                                                           'paleta': [[206,
                                                                                                       142,
                                                                                                       82],
                                                                                                      [214,
                                                                                                       150,
                                                                                                       66],
                                                                                                      [90,
                                                                                                       65,
                                                                                                       41]],
                                                                                           'distancia_rgb': 13,
                                                                                           'desvio_croma': 0.06,
                                                                                           'brillo_min': 52,
                                                                                           'saturacion_min': 0.12}]}},
 'e7236ec5ee6d4455acc5ff39476d5484abe0e70257936ff0cc8f441123675b11': {'sha256': 'e7236ec5ee6d4455acc5ff39476d5484abe0e70257936ff0cc8f441123675b11',
                                                                      'nombre': 'Aster · Aprendiz '
                                                                                'verde a02 forma '
                                                                                '0',
                                                                      'reservadas': [0,
                                                                                     1,
                                                                                     2,
                                                                                     3,
                                                                                     5,
                                                                                     6,
                                                                                     9,
                                                                                     10,
                                                                                     13,
                                                                                     14,
                                                                                     17,
                                                                                     18],
                                                                      'zonas': {'mangas': [{'pagina': 7,
                                                                                            'paleta': [[132,
                                                                                                        174,
                                                                                                        123]],
                                                                                            'distancia_rgb': 13,
                                                                                            'desvio_croma': 0.06,
                                                                                            'brillo_min': 52,
                                                                                            'saturacion_min': 0.1}],
                                                                                'pantalon': [{'pagina': 15,
                                                                                              'paleta': [[115,
                                                                                                          162,
                                                                                                          115],
                                                                                                         [82,
                                                                                                          113,
                                                                                                          82]],
                                                                                              'distancia_rgb': 13,
                                                                                              'desvio_croma': 0.06,
                                                                                              'brillo_min': 52,
                                                                                              'saturacion_min': 0.12}],
                                                                                'botas': [{'pagina': 4,
                                                                                           'paleta': [[222,
                                                                                                       125,
                                                                                                       66],
                                                                                                      [231,
                                                                                                       134,
                                                                                                       49],
                                                                                                      [99,
                                                                                                       56,
                                                                                                       33]],
                                                                                           'distancia_rgb': 13,
                                                                                           'desvio_croma': 0.06,
                                                                                           'brillo_min': 52,
                                                                                           'saturacion_min': 0.12}]}},
 '40d778ae9be9ebc3cf5e1a6c4cb89d3833b3476011164b45683ffbd8f72a41df': {'sha256': '40d778ae9be9ebc3cf5e1a6c4cb89d3833b3476011164b45683ffbd8f72a41df',
                                                                      'nombre': 'Aster · Fusión '
                                                                                'a02 forma 0',
                                                                      'reservadas': [0,
                                                                                     1,
                                                                                     2,
                                                                                     3,
                                                                                     4,
                                                                                     5,
                                                                                     6,
                                                                                     9,
                                                                                     10,
                                                                                     13,
                                                                                     14,
                                                                                     17,
                                                                                     18],
                                                                      'zonas': {'mangas': [{'pagina': 7,
                                                                                            'paleta': [[74,
                                                                                                        69,
                                                                                                        74]],
                                                                                            'distancia_rgb': 13,
                                                                                            'desvio_croma': 0.06,
                                                                                            'brillo_min': 52,
                                                                                            'saturacion_min': 0}],
                                                                                'pantalon': [{'pagina': 15,
                                                                                              'paleta': [[66,
                                                                                                          65,
                                                                                                          74],
                                                                                                         [41,
                                                                                                          44,
                                                                                                          57]],
                                                                                              'distancia_rgb': 13,
                                                                                              'desvio_croma': 0.06,
                                                                                              'brillo_min': 52,
                                                                                              'saturacion_min': 0.045}]}},
 'df90c73614f9556a2b4f7eeccac6a0cff23b11a9fac4ffeecebcfbeb17c7bd9e': {'sha256': 'df90c73614f9556a2b4f7eeccac6a0cff23b11a9fac4ffeecebcfbeb17c7bd9e',
                                                                      'nombre': 'Aster · Supremo '
                                                                                'a02 forma 0',
                                                                      'reservadas': [0,
                                                                                     1,
                                                                                     2,
                                                                                     3,
                                                                                     4,
                                                                                     5,
                                                                                     6,
                                                                                     9,
                                                                                     10,
                                                                                     13,
                                                                                     14,
                                                                                     17,
                                                                                     18],
                                                                      'zonas': {'mangas': [{'pagina': 7,
                                                                                            'paleta': [[115,
                                                                                                        93,
                                                                                                        173]],
                                                                                            'distancia_rgb': 13,
                                                                                            'desvio_croma': 0.06,
                                                                                            'brillo_min': 52,
                                                                                            'saturacion_min': 0.1}],
                                                                                'pantalon': [{'pagina': 15,
                                                                                              'paleta': [[33,
                                                                                                          85,
                                                                                                          148],
                                                                                                         [16,
                                                                                                          60,
                                                                                                          107]],
                                                                                              'distancia_rgb': 13,
                                                                                              'desvio_croma': 0.06,
                                                                                              'brillo_min': 52,
                                                                                              'saturacion_min': 0.12}]}},
 '558ada6a3c5b82509138bc1e434d6409155b3c699b367596003abf001a07896a': {'sha256': '558ada6a3c5b82509138bc1e434d6409155b3c699b367596003abf001a07896a',
                                                                      'nombre': 'Lirien a02 forma '
                                                                                '0',
                                                                      'reservadas': [0,
                                                                                     1,
                                                                                     2,
                                                                                     3,
                                                                                     4,
                                                                                     5,
                                                                                     6,
                                                                                     9,
                                                                                     10,
                                                                                     13,
                                                                                     14,
                                                                                     17,
                                                                                     18],
                                                                      'zonas': {'mangas': [{'pagina': 7,
                                                                                            'paleta': [[115,
                                                                                                        93,
                                                                                                        173]],
                                                                                            'distancia_rgb': 13,
                                                                                            'desvio_croma': 0.06,
                                                                                            'brillo_min': 52,
                                                                                            'saturacion_min': 0.1}],
                                                                                'pantalon': [{'pagina': 15,
                                                                                              'paleta': [[33,
                                                                                                          85,
                                                                                                          148],
                                                                                                         [16,
                                                                                                          60,
                                                                                                          107]],
                                                                                              'distancia_rgb': 13,
                                                                                              'desvio_croma': 0.06,
                                                                                              'brillo_min': 52,
                                                                                              'saturacion_min': 0.12}]}},
 'a742aa1e360d6f7e3e41d965465e496d5a1abb0750a9ec70174ecacfefe67d64': {'sha256': 'a742aa1e360d6f7e3e41d965465e496d5a1abb0750a9ec70174ecacfefe67d64',
                                                                      'nombre': 'Lirien · '
                                                                                'Guardián a02 '
                                                                                'forma 0',
                                                                      'reservadas': [0,
                                                                                     1,
                                                                                     2,
                                                                                     3,
                                                                                     5,
                                                                                     6,
                                                                                     9,
                                                                                     10,
                                                                                     13,
                                                                                     14,
                                                                                     17,
                                                                                     18],
                                                                      'zonas': {'mangas': [{'pagina': 7,
                                                                                            'paleta': [[132,
                                                                                                        166,
                                                                                                        206]],
                                                                                            'distancia_rgb': 13,
                                                                                            'desvio_croma': 0.06,
                                                                                            'brillo_min': 52,
                                                                                            'saturacion_min': 0.1}],
                                                                                'pantalon': [{'pagina': 15,
                                                                                              'paleta': [[123,
                                                                                                          158,
                                                                                                          198],
                                                                                                         [82,
                                                                                                          109,
                                                                                                          140]],
                                                                                              'distancia_rgb': 13,
                                                                                              'desvio_croma': 0.06,
                                                                                              'brillo_min': 52,
                                                                                              'saturacion_min': 0.12}],
                                                                                'botas': [{'pagina': 4,
                                                                                           'paleta': [[206,
                                                                                                       142,
                                                                                                       82],
                                                                                                      [214,
                                                                                                       150,
                                                                                                       66],
                                                                                                      [90,
                                                                                                       65,
                                                                                                       41]],
                                                                                           'distancia_rgb': 13,
                                                                                           'desvio_croma': 0.06,
                                                                                           'brillo_min': 52,
                                                                                           'saturacion_min': 0.12}]}},
 '5bf03bf18db000a6ca4a31b73faa780fa41813ca616321147875a08fb4d75a0b': {'sha256': '5bf03bf18db000a6ca4a31b73faa780fa41813ca616321147875a08fb4d75a0b',
                                                                      'nombre': 'Lirien · '
                                                                                'Aprendiz a02 '
                                                                                'forma 0',
                                                                      'reservadas': [0,
                                                                                     1,
                                                                                     2,
                                                                                     3,
                                                                                     5,
                                                                                     6,
                                                                                     9,
                                                                                     10,
                                                                                     13,
                                                                                     14,
                                                                                     17,
                                                                                     18],
                                                                      'zonas': {'mangas': [{'pagina': 7,
                                                                                            'paleta': [[165,
                                                                                                        182,
                                                                                                        214]],
                                                                                            'distancia_rgb': 13,
                                                                                            'desvio_croma': 0.06,
                                                                                            'brillo_min': 52,
                                                                                            'saturacion_min': 0.1}],
                                                                                'pantalon': [{'pagina': 15,
                                                                                              'paleta': [[148,
                                                                                                          170,
                                                                                                          206],
                                                                                                         [99,
                                                                                                          117,
                                                                                                          148]],
                                                                                              'distancia_rgb': 13,
                                                                                              'desvio_croma': 0.06,
                                                                                              'brillo_min': 52,
                                                                                              'saturacion_min': 0.12}],
                                                                                'botas': [{'pagina': 4,
                                                                                           'paleta': [[189,
                                                                                                       40,
                                                                                                       66],
                                                                                                      [198,
                                                                                                       44,
                                                                                                       49],
                                                                                                      [82,
                                                                                                       16,
                                                                                                       33]],
                                                                                           'distancia_rgb': 13,
                                                                                           'desvio_croma': 0.06,
                                                                                           'brillo_min': 52,
                                                                                           'saturacion_min': 0.12}]}},
 'eb0bebdf10fa446909d0539103a5cf7690e10765e625a0f4498838925e94573a': {'sha256': 'eb0bebdf10fa446909d0539103a5cf7690e10765e625a0f4498838925e94573a',
                                                                      'nombre': 'Lirien · '
                                                                                'Aprendiz verde '
                                                                                'a02 forma 0',
                                                                      'reservadas': [0,
                                                                                     1,
                                                                                     2,
                                                                                     3,
                                                                                     5,
                                                                                     6,
                                                                                     9,
                                                                                     10,
                                                                                     13,
                                                                                     14,
                                                                                     17,
                                                                                     18],
                                                                      'zonas': {'mangas': [{'pagina': 7,
                                                                                            'paleta': [[132,
                                                                                                        174,
                                                                                                        123]],
                                                                                            'distancia_rgb': 13,
                                                                                            'desvio_croma': 0.06,
                                                                                            'brillo_min': 52,
                                                                                            'saturacion_min': 0.1}],
                                                                                'pantalon': [{'pagina': 15,
                                                                                              'paleta': [[115,
                                                                                                          162,
                                                                                                          115],
                                                                                                         [82,
                                                                                                          113,
                                                                                                          82]],
                                                                                              'distancia_rgb': 13,
                                                                                              'desvio_croma': 0.06,
                                                                                              'brillo_min': 52,
                                                                                              'saturacion_min': 0.12}],
                                                                                'botas': [{'pagina': 4,
                                                                                           'paleta': [[222,
                                                                                                       125,
                                                                                                       66],
                                                                                                      [231,
                                                                                                       134,
                                                                                                       49],
                                                                                                      [99,
                                                                                                       56,
                                                                                                       33]],
                                                                                           'distancia_rgb': 13,
                                                                                           'desvio_croma': 0.06,
                                                                                           'brillo_min': 52,
                                                                                           'saturacion_min': 0.12}]}},
 'a46e368439af42beeeeecdb199631e3f79ea03653e3d6e3fa3b91638967fd7a3': {'sha256': 'a46e368439af42beeeeecdb199631e3f79ea03653e3d6e3fa3b91638967fd7a3',
                                                                      'nombre': 'Lirien · Fusión '
                                                                                'a02 forma 0',
                                                                      'reservadas': [0,
                                                                                     1,
                                                                                     2,
                                                                                     3,
                                                                                     4,
                                                                                     5,
                                                                                     6,
                                                                                     9,
                                                                                     10,
                                                                                     13,
                                                                                     14,
                                                                                     17,
                                                                                     18],
                                                                      'zonas': {'mangas': [{'pagina': 7,
                                                                                            'paleta': [[74,
                                                                                                        69,
                                                                                                        74]],
                                                                                            'distancia_rgb': 13,
                                                                                            'desvio_croma': 0.06,
                                                                                            'brillo_min': 52,
                                                                                            'saturacion_min': 0}],
                                                                                'pantalon': [{'pagina': 15,
                                                                                              'paleta': [[66,
                                                                                                          65,
                                                                                                          74],
                                                                                                         [41,
                                                                                                          44,
                                                                                                          57]],
                                                                                              'distancia_rgb': 13,
                                                                                              'desvio_croma': 0.06,
                                                                                              'brillo_min': 52,
                                                                                              'saturacion_min': 0.045}]}}})


# Prendas verificadas sobre las fichas Kaioshin de a02.
PERFILES.update({'590a366462b5e0eff3ef6b8f80b4a9f543732c5c5b91a4e0728c5f7c19910a39': {'sha256': '590a366462b5e0eff3ef6b8f80b4a9f543732c5c5b91a4e0728c5f7c19910a39',
                                                                      'nombre': 'Aster a02 forma '
                                                                                '0',
                                                                      'reservadas': [0,
                                                                                     1,
                                                                                     2,
                                                                                     3,
                                                                                     5,
                                                                                     6,
                                                                                     9,
                                                                                     10,
                                                                                     13,
                                                                                     14,
                                                                                     17,
                                                                                     18],
                                                                      'zonas': {'mangas': [{'pagina': 7,
                                                                                            'paleta': [[165,
                                                                                                        182,
                                                                                                        214]],
                                                                                            'distancia_rgb': 13,
                                                                                            'desvio_croma': 0.06,
                                                                                            'brillo_min': 52,
                                                                                            'saturacion_min': 0.1}],
                                                                                'pantalon': [{'pagina': 15,
                                                                                              'paleta': [[148,
                                                                                                          170,
                                                                                                          206],
                                                                                                         [99,
                                                                                                          117,
                                                                                                          148]],
                                                                                              'distancia_rgb': 13,
                                                                                              'desvio_croma': 0.06,
                                                                                              'brillo_min': 52,
                                                                                              'saturacion_min': 0.12}],
                                                                                'botas': [{'pagina': 4,
                                                                                           'paleta': [[189,
                                                                                                       40,
                                                                                                       66],
                                                                                                      [198,
                                                                                                       44,
                                                                                                       49],
                                                                                                      [82,
                                                                                                       16,
                                                                                                       33]],
                                                                                           'distancia_rgb': 13,
                                                                                           'desvio_croma': 0.06,
                                                                                           'brillo_min': 52,
                                                                                           'saturacion_min': 0.12}]}},
 '8b6f6bba001e70758afc9b813f5a17a60770464f9b079e74952b45b76ccef8fd': {'sha256': '8b6f6bba001e70758afc9b813f5a17a60770464f9b079e74952b45b76ccef8fd',
                                                                      'nombre': 'Aster · Guardián '
                                                                                'a02 forma 0',
                                                                      'reservadas': [0,
                                                                                     1,
                                                                                     2,
                                                                                     3,
                                                                                     5,
                                                                                     6,
                                                                                     9,
                                                                                     10,
                                                                                     13,
                                                                                     14,
                                                                                     17,
                                                                                     18],
                                                                      'zonas': {'mangas': [{'pagina': 7,
                                                                                            'paleta': [[132,
                                                                                                        166,
                                                                                                        206]],
                                                                                            'distancia_rgb': 13,
                                                                                            'desvio_croma': 0.06,
                                                                                            'brillo_min': 52,
                                                                                            'saturacion_min': 0.1}],
                                                                                'pantalon': [{'pagina': 15,
                                                                                              'paleta': [[123,
                                                                                                          158,
                                                                                                          198],
                                                                                                         [82,
                                                                                                          109,
                                                                                                          140]],
                                                                                              'distancia_rgb': 13,
                                                                                              'desvio_croma': 0.06,
                                                                                              'brillo_min': 52,
                                                                                              'saturacion_min': 0.12}],
                                                                                'botas': [{'pagina': 4,
                                                                                           'paleta': [[206,
                                                                                                       142,
                                                                                                       82],
                                                                                                      [214,
                                                                                                       150,
                                                                                                       66],
                                                                                                      [90,
                                                                                                       65,
                                                                                                       41]],
                                                                                           'distancia_rgb': 13,
                                                                                           'desvio_croma': 0.06,
                                                                                           'brillo_min': 52,
                                                                                           'saturacion_min': 0.12}]}},
 'dc3c67a6842985aee594e5fd322a0bc4ec2c65cd860bae33c8b198ab2abc737e': {'sha256': 'dc3c67a6842985aee594e5fd322a0bc4ec2c65cd860bae33c8b198ab2abc737e',
                                                                      'nombre': 'Aster · Aprendiz '
                                                                                'verde a02 forma '
                                                                                '0',
                                                                      'reservadas': [0,
                                                                                     1,
                                                                                     2,
                                                                                     3,
                                                                                     5,
                                                                                     6,
                                                                                     9,
                                                                                     10,
                                                                                     13,
                                                                                     14,
                                                                                     17,
                                                                                     18],
                                                                      'zonas': {'mangas': [{'pagina': 7,
                                                                                            'paleta': [[132,
                                                                                                        174,
                                                                                                        123]],
                                                                                            'distancia_rgb': 13,
                                                                                            'desvio_croma': 0.06,
                                                                                            'brillo_min': 52,
                                                                                            'saturacion_min': 0.1}],
                                                                                'pantalon': [{'pagina': 15,
                                                                                              'paleta': [[115,
                                                                                                          162,
                                                                                                          115],
                                                                                                         [82,
                                                                                                          113,
                                                                                                          82]],
                                                                                              'distancia_rgb': 13,
                                                                                              'desvio_croma': 0.06,
                                                                                              'brillo_min': 52,
                                                                                              'saturacion_min': 0.12}],
                                                                                'botas': [{'pagina': 4,
                                                                                           'paleta': [[222,
                                                                                                       125,
                                                                                                       66],
                                                                                                      [231,
                                                                                                       134,
                                                                                                       49],
                                                                                                      [99,
                                                                                                       56,
                                                                                                       33]],
                                                                                           'distancia_rgb': 13,
                                                                                           'desvio_croma': 0.06,
                                                                                           'brillo_min': 52,
                                                                                           'saturacion_min': 0.12}]}},
 'a590b70f9b831672e29e809184cc1f92f0317624308a1c0e98fec26579e5ae20': {'sha256': 'a590b70f9b831672e29e809184cc1f92f0317624308a1c0e98fec26579e5ae20',
                                                                      'nombre': 'Aster · Fusión '
                                                                                'a02 forma 0',
                                                                      'reservadas': [0,
                                                                                     1,
                                                                                     2,
                                                                                     3,
                                                                                     4,
                                                                                     5,
                                                                                     6,
                                                                                     9,
                                                                                     10,
                                                                                     13,
                                                                                     14,
                                                                                     17,
                                                                                     18],
                                                                      'zonas': {'mangas': [{'pagina': 7,
                                                                                            'paleta': [[74,
                                                                                                        69,
                                                                                                        74]],
                                                                                            'distancia_rgb': 13,
                                                                                            'desvio_croma': 0.06,
                                                                                            'brillo_min': 52,
                                                                                            'saturacion_min': 0}],
                                                                                'pantalon': [{'pagina': 15,
                                                                                              'paleta': [[66,
                                                                                                          65,
                                                                                                          74],
                                                                                                         [41,
                                                                                                          44,
                                                                                                          57]],
                                                                                              'distancia_rgb': 13,
                                                                                              'desvio_croma': 0.06,
                                                                                              'brillo_min': 52,
                                                                                              'saturacion_min': 0.045}]}},
 'c71d418568a399ac0e3c995ccb5cb2add092b609bfddfab4e995ed634f46ef04': {'sha256': 'c71d418568a399ac0e3c995ccb5cb2add092b609bfddfab4e995ed634f46ef04',
                                                                      'nombre': 'Aster · Supremo '
                                                                                'a02 forma 0',
                                                                      'reservadas': [0,
                                                                                     1,
                                                                                     2,
                                                                                     3,
                                                                                     4,
                                                                                     5,
                                                                                     6,
                                                                                     9,
                                                                                     10,
                                                                                     13,
                                                                                     14,
                                                                                     17,
                                                                                     18],
                                                                      'zonas': {'mangas': [{'pagina': 7,
                                                                                            'paleta': [[115,
                                                                                                        93,
                                                                                                        173]],
                                                                                            'distancia_rgb': 13,
                                                                                            'desvio_croma': 0.06,
                                                                                            'brillo_min': 52,
                                                                                            'saturacion_min': 0.1}],
                                                                                'pantalon': [{'pagina': 15,
                                                                                              'paleta': [[33,
                                                                                                          85,
                                                                                                          148],
                                                                                                         [16,
                                                                                                          60,
                                                                                                          107]],
                                                                                              'distancia_rgb': 13,
                                                                                              'desvio_croma': 0.06,
                                                                                              'brillo_min': 52,
                                                                                              'saturacion_min': 0.12}]}},
 '6a99e1024f8efdfeb61da848987537a695fb12531b551de8e40eef612084bf78': {'sha256': '6a99e1024f8efdfeb61da848987537a695fb12531b551de8e40eef612084bf78',
                                                                      'nombre': 'Lirien a02 forma '
                                                                                '0',
                                                                      'reservadas': [0,
                                                                                     1,
                                                                                     2,
                                                                                     3,
                                                                                     4,
                                                                                     5,
                                                                                     6,
                                                                                     9,
                                                                                     10,
                                                                                     13,
                                                                                     14,
                                                                                     17,
                                                                                     18],
                                                                      'zonas': {'mangas': [{'pagina': 7,
                                                                                            'paleta': [[115,
                                                                                                        93,
                                                                                                        173]],
                                                                                            'distancia_rgb': 13,
                                                                                            'desvio_croma': 0.06,
                                                                                            'brillo_min': 52,
                                                                                            'saturacion_min': 0.1}],
                                                                                'pantalon': [{'pagina': 15,
                                                                                              'paleta': [[33,
                                                                                                          85,
                                                                                                          148],
                                                                                                         [16,
                                                                                                          60,
                                                                                                          107]],
                                                                                              'distancia_rgb': 13,
                                                                                              'desvio_croma': 0.06,
                                                                                              'brillo_min': 52,
                                                                                              'saturacion_min': 0.12}]}},
 '6c04b5aa4e2c149d8f41b06539fd6a51cfe19a466e9fa5f24ae582f067837569': {'sha256': '6c04b5aa4e2c149d8f41b06539fd6a51cfe19a466e9fa5f24ae582f067837569',
                                                                      'nombre': 'Lirien · '
                                                                                'Guardián a02 '
                                                                                'forma 0',
                                                                      'reservadas': [0,
                                                                                     1,
                                                                                     2,
                                                                                     3,
                                                                                     5,
                                                                                     6,
                                                                                     9,
                                                                                     10,
                                                                                     13,
                                                                                     14,
                                                                                     17,
                                                                                     18],
                                                                      'zonas': {'mangas': [{'pagina': 7,
                                                                                            'paleta': [[132,
                                                                                                        166,
                                                                                                        206]],
                                                                                            'distancia_rgb': 13,
                                                                                            'desvio_croma': 0.06,
                                                                                            'brillo_min': 52,
                                                                                            'saturacion_min': 0.1}],
                                                                                'pantalon': [{'pagina': 15,
                                                                                              'paleta': [[123,
                                                                                                          158,
                                                                                                          198],
                                                                                                         [82,
                                                                                                          109,
                                                                                                          140]],
                                                                                              'distancia_rgb': 13,
                                                                                              'desvio_croma': 0.06,
                                                                                              'brillo_min': 52,
                                                                                              'saturacion_min': 0.12}],
                                                                                'botas': [{'pagina': 4,
                                                                                           'paleta': [[206,
                                                                                                       142,
                                                                                                       82],
                                                                                                      [214,
                                                                                                       150,
                                                                                                       66],
                                                                                                      [90,
                                                                                                       65,
                                                                                                       41]],
                                                                                           'distancia_rgb': 13,
                                                                                           'desvio_croma': 0.06,
                                                                                           'brillo_min': 52,
                                                                                           'saturacion_min': 0.12}]}},
 'b2dbe23239e1c0784843abb2da59ed67e266ade748461d381b6a920c306c73d6': {'sha256': 'b2dbe23239e1c0784843abb2da59ed67e266ade748461d381b6a920c306c73d6',
                                                                      'nombre': 'Lirien · '
                                                                                'Aprendiz a02 '
                                                                                'forma 0',
                                                                      'reservadas': [0,
                                                                                     1,
                                                                                     2,
                                                                                     3,
                                                                                     5,
                                                                                     6,
                                                                                     9,
                                                                                     10,
                                                                                     13,
                                                                                     14,
                                                                                     17,
                                                                                     18],
                                                                      'zonas': {'mangas': [{'pagina': 7,
                                                                                            'paleta': [[165,
                                                                                                        182,
                                                                                                        214]],
                                                                                            'distancia_rgb': 13,
                                                                                            'desvio_croma': 0.06,
                                                                                            'brillo_min': 52,
                                                                                            'saturacion_min': 0.1}],
                                                                                'pantalon': [{'pagina': 15,
                                                                                              'paleta': [[148,
                                                                                                          170,
                                                                                                          206],
                                                                                                         [99,
                                                                                                          117,
                                                                                                          148]],
                                                                                              'distancia_rgb': 13,
                                                                                              'desvio_croma': 0.06,
                                                                                              'brillo_min': 52,
                                                                                              'saturacion_min': 0.12}],
                                                                                'botas': [{'pagina': 4,
                                                                                           'paleta': [[189,
                                                                                                       40,
                                                                                                       66],
                                                                                                      [198,
                                                                                                       44,
                                                                                                       49],
                                                                                                      [82,
                                                                                                       16,
                                                                                                       33]],
                                                                                           'distancia_rgb': 13,
                                                                                           'desvio_croma': 0.06,
                                                                                           'brillo_min': 52,
                                                                                           'saturacion_min': 0.12}]}},
 '767ec48fd2cc02451e905f1b7ac8838a6665cd94aebeb76e3d872413ebd069db': {'sha256': '767ec48fd2cc02451e905f1b7ac8838a6665cd94aebeb76e3d872413ebd069db',
                                                                      'nombre': 'Lirien · '
                                                                                'Aprendiz verde '
                                                                                'a02 forma 0',
                                                                      'reservadas': [0,
                                                                                     1,
                                                                                     2,
                                                                                     3,
                                                                                     5,
                                                                                     6,
                                                                                     9,
                                                                                     10,
                                                                                     13,
                                                                                     14,
                                                                                     17,
                                                                                     18],
                                                                      'zonas': {'mangas': [{'pagina': 7,
                                                                                            'paleta': [[132,
                                                                                                        174,
                                                                                                        123]],
                                                                                            'distancia_rgb': 13,
                                                                                            'desvio_croma': 0.06,
                                                                                            'brillo_min': 52,
                                                                                            'saturacion_min': 0.1}],
                                                                                'pantalon': [{'pagina': 15,
                                                                                              'paleta': [[115,
                                                                                                          162,
                                                                                                          115],
                                                                                                         [82,
                                                                                                          113,
                                                                                                          82]],
                                                                                              'distancia_rgb': 13,
                                                                                              'desvio_croma': 0.06,
                                                                                              'brillo_min': 52,
                                                                                              'saturacion_min': 0.12}],
                                                                                'botas': [{'pagina': 4,
                                                                                           'paleta': [[222,
                                                                                                       125,
                                                                                                       66],
                                                                                                      [231,
                                                                                                       134,
                                                                                                       49],
                                                                                                      [99,
                                                                                                       56,
                                                                                                       33]],
                                                                                           'distancia_rgb': 13,
                                                                                           'desvio_croma': 0.06,
                                                                                           'brillo_min': 52,
                                                                                           'saturacion_min': 0.12}]}},
 'ad15b3a449449234c38d38c908f8521a78b4e422ea9d9ddc9fd69a1f5822cd29': {'sha256': 'ad15b3a449449234c38d38c908f8521a78b4e422ea9d9ddc9fd69a1f5822cd29',
                                                                      'nombre': 'Lirien · Fusión '
                                                                                'a02 forma 0',
                                                                      'reservadas': [0,
                                                                                     1,
                                                                                     2,
                                                                                     3,
                                                                                     4,
                                                                                     5,
                                                                                     6,
                                                                                     9,
                                                                                     10,
                                                                                     13,
                                                                                     14,
                                                                                     17,
                                                                                     18],
                                                                      'zonas': {'mangas': [{'pagina': 7,
                                                                                            'paleta': [[74,
                                                                                                        69,
                                                                                                        74]],
                                                                                            'distancia_rgb': 13,
                                                                                            'desvio_croma': 0.06,
                                                                                            'brillo_min': 52,
                                                                                            'saturacion_min': 0}],
                                                                                'pantalon': [{'pagina': 15,
                                                                                              'paleta': [[66,
                                                                                                          65,
                                                                                                          74],
                                                                                                         [41,
                                                                                                          44,
                                                                                                          57]],
                                                                                              'distancia_rgb': 13,
                                                                                              'desvio_croma': 0.06,
                                                                                              'brillo_min': 52,
                                                                                              'saturacion_min': 0.045}]}}})


# Perfiles revalidados para el catálogo cerrado del 26/12 (CAC_FORMAS\tintes.py).
PERFILES.update({
 '667d1506fca9d905726a2beb107ca007f101b440fb36905e21ae913c13072a33': {'sha256': '667d1506fca9d905726a2beb107ca007f101b440fb36905e21ae913c13072a33', 'nombre': 'Serena · Anatomía 25 forma 0', 'reservadas': [], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[24, 130, 132], [16, 109, 107], [16, 86, 88], [8, 43, 44]], 'distancia_rgb': 25, 'desvio_croma': 0.14}], 'faja': [{'pagina': 9, 'paleta': [[239, 109, 33], [181, 69, 16], [154, 72, 22], [41, 16, 8]], 'distancia_rgb': 25, 'desvio_croma': 0.12}], 'pantalon': [{'pagina': 15, 'paleta': [[49, 56, 99], [33, 36, 74]], 'distancia_rgb': 18, 'desvio_croma': 0.17}]}},
 '06de76b926fa31e39335a2525f53b89e5490632804f422508faa8c40e356ad05': {'sha256': '06de76b926fa31e39335a2525f53b89e5490632804f422508faa8c40e356ad05', 'nombre': 'Iria · Anatomía 25 forma 0', 'reservadas': [0, 1, 2, 3, 4, 6, 10, 14, 15, 16], 'zonas': {'adornos': [{'pagina': 11, 'paleta': [[247, 190, 74], [189, 125, 41]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}, {'pagina': 12, 'paleta': [[247, 190, 74], [189, 125, 41]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 18, 'paleta': [[90, 56, 107], [107, 85, 132], [57, 32, 74]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 17, 'paleta': [[49, 142, 156], [33, 101, 115]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 'ab911b3e1e75cb5275d68fb4678180da91b78fdc3cb11e77e5cfd50f9d9fe606': {'sha256': 'ab911b3e1e75cb5275d68fb4678180da91b78fdc3cb11e77e5cfd50f9d9fe606', 'nombre': 'NEXUS v8 forma 0', 'reservadas': [0, 2, 6, 10], 'zonas': {'placas': [{'pagina': 7, 'paleta': [[74, 154, 132]], 'distancia_rgb': 16, 'desvio_croma': 0.075, 'brillo_min': 54}]}},
 '7cb5925268e2582ca2c44da13b6d0b31f7c1e3ff4cd99ea8e1109a6f7ac0001c': {'sha256': '7cb5925268e2582ca2c44da13b6d0b31f7c1e3ff4cd99ea8e1109a6f7ac0001c', 'nombre': 'APEX estudio 7 forma 0', 'reservadas': [4, 7, 12, 17], 'zonas': {'placas': [{'pagina': 16, 'paleta': [[181, 73, 74]], 'distancia_rgb': 16, 'desvio_croma': 0.075, 'brillo_min': 54}]}},
 'd7cb9016d4c40fbf82c4842bd3d45e7b3e424b5bae4d9808ef5816768d22e60b': {'sha256': 'd7cb9016d4c40fbf82c4842bd3d45e7b3e424b5bae4d9808ef5816768d22e60b', 'nombre': 'Arista forma 0', 'reservadas': [0, 1, 2, 7, 10, 14, 15, 17, 18], 'zonas': {'brazales': [{'pagina': 5, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 4, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 13, 'paleta': [[57, 85, 99], [74, 97, 115]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 'c49281ed26b7cdff93d186ce6e33111395aadb5eefe458dd70dd7564bcb5c12e': {'sha256': 'c49281ed26b7cdff93d186ce6e33111395aadb5eefe458dd70dd7564bcb5c12e', 'nombre': 'Arista forma 1', 'reservadas': [1, 3, 4, 6, 7, 12, 15, 16, 17], 'zonas': {'brazales': [{'pagina': 2, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 14, 'paleta': [[57, 85, 99], [74, 97, 115]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '4152355d994558f4c4d2df66ebce9cf00df4185427a174a00782d30545bd5fe6': {'sha256': '4152355d994558f4c4d2df66ebce9cf00df4185427a174a00782d30545bd5fe6', 'nombre': 'Arista forma 2', 'reservadas': [0, 1, 6, 8, 9, 13, 16, 17, 18], 'zonas': {'brazales': [{'pagina': 4, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 2, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 15, 'paleta': [[57, 85, 99], [74, 97, 115]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '3b64985e78d5bfbcf917eca56d7f9393950e5e4013c18908728c8bf6d6741bf0': {'sha256': '3b64985e78d5bfbcf917eca56d7f9393950e5e4013c18908728c8bf6d6741bf0', 'nombre': 'Arista forma 3', 'reservadas': [1, 2, 3, 4, 7, 8, 12, 14, 15], 'zonas': {'brazales': [{'pagina': 13, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 6, 'paleta': [[57, 85, 99], [74, 97, 115]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 'bce75fe16739f68e9afafe900cc0b3e9a0f87d1efc3171cca16ba0d89fa7b314': {'sha256': 'bce75fe16739f68e9afafe900cc0b3e9a0f87d1efc3171cca16ba0d89fa7b314', 'nombre': 'Arista forma 4', 'reservadas': [0, 1, 2, 7, 10, 14, 15, 17, 18], 'zonas': {'pantalon': [{'pagina': 4, 'paleta': [[222, 255, 231], [206, 239, 214], [148, 170, 148]], 'distancia_rgb': 12, 'desvio_croma': 0.045, 'brillo_min': 54, 'saturacion_min': 0.075}]}},
 '7d1c153667828d143b8bbb1f1c8bfaa5a417926f63e0ebefec3432a4bf201c7f': {'sha256': '7d1c153667828d143b8bbb1f1c8bfaa5a417926f63e0ebefec3432a4bf201c7f', 'nombre': 'Vespera · Cuerpo y mandíbula forma 0', 'reservadas': [0, 1, 3, 5, 6, 10, 13, 14, 18], 'zonas': {'adorno': [{'pagina': 2, 'paleta': [[82, 109, 132], [115, 142, 165]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'botas': [{'pagina': 4, 'paleta': [[24, 130, 132], [16, 109, 107]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'faja': [{'pagina': 9, 'paleta': [[173, 89, 57], [132, 56, 41]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 15, 'paleta': [[49, 65, 82], [33, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 17, 'paleta': [[66, 121, 140], [41, 85, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '68200d0ef6e02ebc431a287433983fdf09df74fab0a51c862b0a69b217eb8183': {'sha256': '68200d0ef6e02ebc431a287433983fdf09df74fab0a51c862b0a69b217eb8183', 'nombre': 'Vespera forma 0', 'reservadas': [0, 1, 3, 5, 6, 10, 13, 14, 18], 'zonas': {'adorno': [{'pagina': 2, 'paleta': [[82, 109, 132], [115, 142, 165]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'botas': [{'pagina': 4, 'paleta': [[24, 130, 132], [16, 109, 107]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'faja': [{'pagina': 9, 'paleta': [[173, 89, 57], [132, 56, 41]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 15, 'paleta': [[49, 65, 82], [33, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 17, 'paleta': [[66, 121, 140], [41, 85, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '758ef81f885710f35affdb3fc9a82481b7d228773d2ad47d8ff04cde953eee46': {'sha256': '758ef81f885710f35affdb3fc9a82481b7d228773d2ad47d8ff04cde953eee46', 'nombre': 'Vespera Cuello', 'reservadas': [0, 1, 3, 5, 6, 10, 13, 14, 18], 'zonas': {'torso': [{'pagina': 17, 'paleta': [[66, 121, 140], [41, 85, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'faja': [{'pagina': 9, 'paleta': [[173, 89, 57], [132, 56, 41]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 15, 'paleta': [[49, 65, 82], [33, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'botas': [{'pagina': 4, 'paleta': [[24, 130, 132], [16, 109, 107]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'adorno': [{'pagina': 2, 'paleta': [[82, 109, 132], [115, 142, 165]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '24bbf0fe8663b2a55ecfc06a6775339817e90f5f915782be5b87ddcf42e5db93': {'sha256': '24bbf0fe8663b2a55ecfc06a6775339817e90f5f915782be5b87ddcf42e5db93', 'nombre': 'Vespera · Umbral forma 0', 'reservadas': [0, 1, 3, 5, 6, 10, 13, 14, 18], 'zonas': {'torso': [{'pagina': 17, 'paleta': [[123, 60, 90], [90, 36, 66]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54, 'uv': [[0.0, 0.0, 0.203125, 0.0625], [0.0, 0.0625, 0.1875, 0.078125], [0.0, 0.078125, 0.203125, 0.109375], [0.0, 0.109375, 0.1875, 0.1875], [0.0, 0.1875, 0.171875, 0.203125], [0.0, 0.203125, 0.1875, 0.21875], [0.0, 0.21875, 0.171875, 0.25], [0.0, 0.25, 0.15625, 0.296875], [0.0, 0.296875, 0.140625, 0.3125], [0.0, 0.3125, 0.421875, 0.328125], [0.0, 0.34375, 0.015625, 0.359375], [0.0, 0.359375, 0.03125, 0.375], [0.0, 0.375, 0.0625, 0.390625], [0.0, 0.390625, 0.265625, 0.421875], [0.0, 0.421875, 0.25, 0.453125], [0.0, 0.453125, 0.359375, 0.46875], [0.0, 0.46875, 0.34375, 0.484375], [0.0, 0.484375, 0.234375, 0.5625], [0.0, 0.5625, 0.171875, 0.59375], [0.0, 0.59375, 0.1875, 0.671875], [0.0, 0.671875, 1.0, 0.6875], [0.0, 0.6875, 0.171875, 0.765625], [0.0, 0.765625, 0.15625, 0.796875], [0.0, 0.796875, 0.140625, 0.8125], [0.0, 0.8125, 1.0, 0.828125], [0.0, 0.84375, 0.046875, 0.859375], [0.0, 0.859375, 0.0625, 0.875], [0.0, 0.875, 0.09375, 0.890625], [0.0, 0.890625, 0.234375, 0.90625], [0.0, 0.90625, 0.3125, 0.921875], [0.0, 0.921875, 0.15625, 0.9375], [0.0, 0.9375, 0.171875, 0.953125], [0.0, 0.953125, 1.0, 1.0], [0.015625, 0.328125, 0.234375, 0.34375], [0.015625, 0.828125, 0.03125, 0.84375], [0.046875, 0.34375, 0.15625, 0.359375], [0.0625, 0.828125, 0.9375, 0.84375], [0.078125, 0.359375, 0.171875, 0.375], [0.078125, 0.375, 0.265625, 0.390625], [0.078125, 0.84375, 0.921875, 0.859375], [0.109375, 0.859375, 0.15625, 0.875], [0.140625, 0.875, 0.1875, 0.890625], [0.171875, 0.34375, 0.1875, 0.359375], [0.171875, 0.921875, 0.3125, 0.9375], [0.1875, 0.234375, 0.21875, 0.25], [0.1875, 0.25, 0.203125, 0.265625], [0.1875, 0.296875, 0.40625, 0.3125], [0.1875, 0.71875, 0.265625, 0.734375], [0.1875, 0.734375, 0.25, 0.75], [0.1875, 0.75, 0.265625, 0.765625], [0.1875, 0.765625, 0.21875, 0.78125], [0.1875, 0.78125, 0.203125, 0.796875], [0.1875, 0.9375, 0.421875, 0.953125], [0.203125, 0.125, 0.21875, 0.140625], [0.203125, 0.140625, 0.25, 0.171875], [0.203125, 0.171875, 0.265625, 0.1875], [0.203125, 0.1875, 0.28125, 0.203125], [0.203125, 0.203125, 0.234375, 0.234375], [0.203125, 0.265625, 0.21875, 0.28125], [0.203125, 0.28125, 0.375, 0.296875], [0.203125, 0.34375, 0.21875, 0.359375], [0.203125, 0.5625, 0.75, 0.578125], [0.203125, 0.625, 0.265625, 0.640625], [0.203125, 0.65625, 0.75, 0.671875], [0.203125, 0.6875, 0.765625, 0.71875], [0.203125, 0.796875, 0.765625, 0.8125], [0.203125, 0.859375, 0.3125, 0.875], [0.21875, 0.578125, 0.75, 0.609375], [0.21875, 0.609375, 0.34375, 0.625], [0.234375, 0.25, 0.328125, 0.265625], [0.234375, 0.265625, 0.359375, 0.28125], [0.234375, 0.359375, 0.265625, 0.375], [0.25, 0.203125, 0.296875, 0.21875], [0.25, 0.21875, 0.3125, 0.234375], [0.25, 0.234375, 0.328125, 0.25], [0.25, 0.34375, 0.46875, 0.359375], [0.25, 0.78125, 0.734375, 0.796875], [0.25, 0.875, 0.265625, 0.890625], [0.265625, 0.0, 0.734375, 0.015625], [0.265625, 0.328125, 0.46875, 0.34375], [0.265625, 0.421875, 0.390625, 0.4375], [0.265625, 0.765625, 0.71875, 0.78125], [0.28125, 0.015625, 0.734375, 0.03125], [0.28125, 0.03125, 0.75, 0.078125], [0.28125, 0.359375, 0.453125, 0.375], [0.28125, 0.375, 0.4375, 0.390625], [0.28125, 0.390625, 0.421875, 0.40625], [0.28125, 0.40625, 0.40625, 0.421875], [0.28125, 0.4375, 0.375, 0.453125], [0.28125, 0.734375, 0.71875, 0.75], [0.28125, 0.75, 0.703125, 0.765625], [0.28125, 0.890625, 0.3125, 0.90625], [0.296875, 0.078125, 0.734375, 0.109375], [0.296875, 0.640625, 0.703125, 0.65625], [0.296875, 0.71875, 0.703125, 0.734375], [0.3125, 0.109375, 0.71875, 0.125], [0.328125, 0.125, 0.71875, 0.140625], [0.328125, 0.140625, 0.703125, 0.15625], [0.328125, 0.859375, 0.796875, 0.875], [0.328125, 0.875, 0.671875, 0.890625], [0.328125, 0.90625, 0.421875, 0.9375], [0.34375, 0.15625, 0.6875, 0.171875], [0.34375, 0.625, 0.65625, 0.640625], [0.34375, 0.890625, 0.671875, 0.90625], [0.359375, 0.171875, 0.6875, 0.1875], [0.359375, 0.609375, 0.390625, 0.625], [0.375, 0.1875, 0.765625, 0.203125], [0.40625, 0.203125, 0.765625, 0.21875], [0.421875, 0.21875, 0.734375, 0.234375], [0.421875, 0.46875, 0.515625, 0.484375], [0.4375, 0.234375, 0.734375, 0.25], [0.4375, 0.4375, 0.734375, 0.46875], [0.4375, 0.609375, 0.46875, 0.625], [0.4375, 0.90625, 0.5625, 0.953125], [0.453125, 0.421875, 0.734375, 0.4375], [0.46875, 0.25, 0.75, 0.265625], [0.46875, 0.40625, 1.0, 0.421875], [0.484375, 0.265625, 0.75, 0.28125], [0.484375, 0.390625, 0.734375, 0.40625], [0.5, 0.375, 0.921875, 0.390625], [0.515625, 0.359375, 0.78125, 0.375], [0.53125, 0.28125, 0.546875, 0.296875], [0.53125, 0.34375, 0.578125, 0.359375], [0.53125, 0.609375, 0.5625, 0.625], [0.5625, 0.28125, 0.75, 0.296875], [0.5625, 0.296875, 0.6875, 0.3125], [0.5625, 0.3125, 0.65625, 0.328125], [0.578125, 0.90625, 0.671875, 0.953125], [0.609375, 0.46875, 0.625, 0.484375], [0.609375, 0.609375, 0.640625, 0.625], [0.625, 0.328125, 0.640625, 0.34375], [0.65625, 0.34375, 0.75, 0.359375], [0.65625, 0.609375, 0.75, 0.625], [0.6875, 0.328125, 0.734375, 0.34375], [0.6875, 0.890625, 0.71875, 0.90625], [0.6875, 0.90625, 1.0, 0.921875], [0.6875, 0.921875, 0.8125, 0.9375], [0.6875, 0.9375, 0.796875, 0.953125], [0.703125, 0.296875, 0.78125, 0.3125], [0.703125, 0.3125, 1.0, 0.328125], [0.703125, 0.46875, 0.71875, 0.484375], [0.71875, 0.625, 0.75, 0.640625], [0.71875, 0.71875, 0.765625, 0.734375], [0.734375, 0.734375, 0.765625, 0.765625], [0.734375, 0.875, 0.75, 0.90625], [0.75, 0.15625, 0.765625, 0.171875], [0.75, 0.171875, 1.0, 0.1875], [0.75, 0.21875, 0.765625, 0.234375], [0.75, 0.390625, 1.0, 0.40625], [0.75, 0.421875, 1.0, 0.4375], [0.75, 0.4375, 0.765625, 0.453125], [0.75, 0.765625, 0.78125, 0.78125], [0.765625, 0.328125, 0.984375, 0.34375], [0.765625, 0.5, 1.0, 0.609375], [0.765625, 0.890625, 1.0, 0.90625], [0.78125, 0.109375, 1.0, 0.171875], [0.78125, 0.1875, 1.0, 0.234375], [0.78125, 0.34375, 0.796875, 0.359375], [0.78125, 0.609375, 1.0, 0.671875], [0.78125, 0.6875, 1.0, 0.734375], [0.796875, 0.0, 1.0, 0.109375], [0.796875, 0.234375, 1.0, 0.3125], [0.796875, 0.484375, 1.0, 0.5], [0.796875, 0.734375, 1.0, 0.8125], [0.8125, 0.34375, 0.828125, 0.359375], [0.8125, 0.453125, 1.0, 0.484375], [0.8125, 0.875, 0.875, 0.890625], [0.8125, 0.9375, 1.0, 0.953125], [0.828125, 0.359375, 0.921875, 0.375], [0.828125, 0.4375, 1.0, 0.453125], [0.828125, 0.859375, 0.90625, 0.875], [0.828125, 0.921875, 1.0, 0.9375], [0.84375, 0.34375, 0.953125, 0.359375], [0.90625, 0.875, 1.0, 0.890625], [0.9375, 0.375, 1.0, 0.390625], [0.9375, 0.859375, 1.0, 0.875], [0.953125, 0.84375, 1.0, 0.859375], [0.96875, 0.359375, 1.0, 0.375], [0.96875, 0.828125, 0.984375, 0.84375], [0.984375, 0.34375, 1.0, 0.359375]]}], 'faja': [{'pagina': 9, 'paleta': [[99, 89, 115], [74, 69, 90]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54, 'uv': [[0.0, 0.0, 0.59375, 0.015625], [0.0, 0.015625, 0.625, 0.046875], [0.0, 0.046875, 0.609375, 0.0625], [0.0, 0.0625, 0.625, 0.109375], [0.0, 0.109375, 0.609375, 0.125], [0.0, 0.125, 0.625, 0.15625], [0.0, 0.15625, 0.609375, 0.171875], [0.0, 0.171875, 0.625, 0.203125], [0.0, 0.203125, 0.609375, 0.21875], [0.0, 0.21875, 0.625, 0.234375], [0.0, 0.234375, 0.59375, 0.25], [0.0, 0.25, 0.625, 0.265625], [0.0, 0.265625, 1.0, 0.28125], [0.0, 0.28125, 0.546875, 0.3125], [0.0, 0.3125, 0.171875, 0.328125], [0.0, 0.328125, 0.546875, 0.5625], [0.0, 0.5625, 0.53125, 0.578125], [0.0, 0.578125, 0.546875, 0.75], [0.0, 0.75, 0.53125, 0.765625], [0.0, 0.765625, 0.546875, 0.78125], [0.0, 0.78125, 0.234375, 0.796875], [0.0, 0.796875, 0.53125, 0.8125], [0.0, 0.8125, 1.0, 1.0], [0.1875, 0.3125, 0.546875, 0.328125], [0.25, 0.78125, 0.34375, 0.796875], [0.359375, 0.78125, 0.484375, 0.796875], [0.5, 0.78125, 0.546875, 0.796875], [0.609375, 0.0, 1.0, 0.015625]]}], 'adorno': [{'pagina': 2, 'paleta': [[90, 56, 99], [115, 81, 115]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54, 'uv': [[0.0, 0.03125, 0.53125, 0.1875], [0.0, 0.1875, 0.546875, 0.421875], [0.0, 0.453125, 1.0, 0.59375], [0.0, 0.59375, 0.984375, 0.609375], [0.0, 0.609375, 0.8125, 0.6875], [0.0, 0.6875, 0.796875, 0.71875], [0.0, 0.71875, 0.765625, 0.734375], [0.0, 0.734375, 0.5625, 0.90625], [0.0, 0.90625, 0.578125, 0.9375], [0.0, 0.9375, 0.59375, 0.953125], [0.0, 0.953125, 0.609375, 0.984375], [0.0, 0.984375, 0.625, 1.0], [0.484375, 0.421875, 0.5, 0.4375], [0.515625, 0.421875, 0.546875, 0.4375], [0.5625, 0.0, 0.625, 0.015625], [0.5625, 0.03125, 0.671875, 0.09375], [0.5625, 0.109375, 0.671875, 0.171875], [0.5625, 0.1875, 0.671875, 0.359375], [0.5625, 0.359375, 0.625, 0.390625], [0.5625, 0.390625, 0.609375, 0.40625], [0.5625, 0.40625, 0.625, 0.421875], [0.5625, 0.421875, 0.640625, 0.4375], [0.578125, 0.015625, 0.625, 0.03125], [0.578125, 0.09375, 0.671875, 0.109375], [0.578125, 0.171875, 0.671875, 0.1875], [0.578125, 0.4375, 1.0, 0.453125], [0.671875, 0.421875, 1.0, 0.4375], [0.6875, 0.0, 0.734375, 0.015625], [0.6875, 0.03125, 0.984375, 0.109375], [0.6875, 0.109375, 0.96875, 0.234375], [0.6875, 0.234375, 0.984375, 0.25], [0.6875, 0.25, 0.875, 0.265625], [0.6875, 0.265625, 0.734375, 0.28125], [0.6875, 0.28125, 0.71875, 0.296875], [0.6875, 0.296875, 0.734375, 0.3125], [0.6875, 0.34375, 1.0, 0.359375], [0.6875, 0.40625, 1.0, 0.421875], [0.703125, 0.015625, 0.734375, 0.03125], [0.703125, 0.3125, 1.0, 0.34375], [0.703125, 0.359375, 1.0, 0.40625], [0.75, 0.296875, 0.9375, 0.3125], [0.78125, 0.71875, 0.796875, 0.734375], [0.828125, 0.609375, 0.859375, 0.625], [0.875, 0.609375, 0.96875, 0.625], [0.90625, 0.25, 0.921875, 0.265625], [0.953125, 0.296875, 0.984375, 0.3125]]}], 'pantalon': [{'pagina': 15, 'paleta': [[66, 56, 74], [49, 40, 49]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54, 'uv': [[0.0, 0.0, 0.109375, 0.015625], [0.0, 0.015625, 0.03125, 0.03125], [0.0, 0.03125, 0.109375, 0.046875], [0.0, 0.046875, 0.015625, 0.078125], [0.0, 0.078125, 0.09375, 0.09375], [0.0, 0.09375, 0.234375, 0.109375], [0.0, 0.109375, 0.171875, 0.140625], [0.0, 0.140625, 0.234375, 0.171875], [0.0, 0.171875, 0.21875, 0.1875], [0.0, 0.1875, 0.71875, 0.203125], [0.0, 0.203125, 0.234375, 0.21875], [0.0, 0.21875, 0.21875, 0.234375], [0.0, 0.234375, 1.0, 0.25], [0.0, 0.25, 0.71875, 0.265625], [0.0, 0.265625, 0.21875, 0.3125], [0.0, 0.3125, 0.234375, 0.359375], [0.0, 0.359375, 0.203125, 0.375], [0.0, 0.375, 0.1875, 0.40625], [0.0, 0.40625, 0.171875, 0.453125], [0.0, 0.453125, 0.1875, 0.46875], [0.0, 0.46875, 0.21875, 0.484375], [0.0, 0.484375, 0.296875, 0.5], [0.0, 0.5, 0.328125, 0.515625], [0.0, 0.515625, 0.359375, 0.53125], [0.0, 0.53125, 0.375, 0.546875], [0.0, 0.546875, 1.0, 0.609375], [0.0, 0.609375, 0.65625, 0.625], [0.0, 0.625, 0.609375, 0.640625], [0.0, 0.640625, 0.59375, 0.65625], [0.0, 0.65625, 0.578125, 0.671875], [0.0, 0.671875, 0.625, 0.6875], [0.0, 0.6875, 0.609375, 0.71875], [0.0, 0.71875, 0.59375, 0.734375], [0.0, 0.734375, 0.578125, 0.75], [0.0, 0.75, 0.609375, 0.765625], [0.0, 0.765625, 0.578125, 0.78125], [0.0, 0.78125, 1.0, 1.0], [0.03125, 0.046875, 0.109375, 0.078125], [0.046875, 0.015625, 0.109375, 0.03125], [0.109375, 0.078125, 0.390625, 0.09375], [0.125, 0.015625, 0.171875, 0.0625], [0.125, 0.0625, 0.234375, 0.078125], [0.140625, 0.0, 0.171875, 0.015625], [0.1875, 0.0, 0.203125, 0.03125], [0.1875, 0.046875, 0.234375, 0.0625], [0.1875, 0.109375, 0.234375, 0.140625], [0.203125, 0.03125, 0.234375, 0.046875], [0.21875, 0.0, 0.28125, 0.015625], [0.21875, 0.015625, 0.234375, 0.03125], [0.21875, 0.40625, 0.265625, 0.4375], [0.234375, 0.390625, 0.25, 0.40625], [0.234375, 0.4375, 0.265625, 0.453125], [0.25, 0.046875, 0.3125, 0.0625], [0.25, 0.359375, 1.0, 0.375], [0.25, 0.453125, 0.265625, 0.46875], [0.265625, 0.015625, 0.28125, 0.03125], [0.265625, 0.03125, 0.296875, 0.046875], [0.265625, 0.0625, 0.375, 0.078125], [0.265625, 0.09375, 0.609375, 0.109375], [0.265625, 0.109375, 0.3125, 0.140625], [0.265625, 0.140625, 0.59375, 0.15625], [0.265625, 0.15625, 0.71875, 0.171875], [0.265625, 0.203125, 0.71875, 0.21875], [0.265625, 0.3125, 0.71875, 0.328125], [0.265625, 0.328125, 0.734375, 0.359375], [0.28125, 0.171875, 0.71875, 0.1875], [0.28125, 0.21875, 0.71875, 0.234375], [0.28125, 0.265625, 0.71875, 0.3125], [0.296875, 0.0, 0.3125, 0.03125], [0.296875, 0.375, 1.0, 0.390625], [0.296875, 0.453125, 1.0, 0.46875], [0.296875, 0.46875, 0.3125, 0.484375], [0.3125, 0.390625, 1.0, 0.453125], [0.328125, 0.0, 0.359375, 0.015625], [0.328125, 0.015625, 0.375, 0.0625], [0.328125, 0.109375, 0.609375, 0.125], [0.328125, 0.125, 0.59375, 0.140625], [0.328125, 0.46875, 1.0, 0.484375], [0.359375, 0.484375, 1.0, 0.5], [0.375, 0.5, 1.0, 0.515625], [0.390625, 0.0, 0.53125, 0.015625], [0.390625, 0.015625, 0.453125, 0.03125], [0.390625, 0.03125, 0.515625, 0.046875], [0.390625, 0.046875, 0.46875, 0.078125], [0.390625, 0.515625, 1.0, 0.546875], [0.40625, 0.078125, 0.5, 0.09375], [0.46875, 0.015625, 0.515625, 0.03125], [0.484375, 0.046875, 0.515625, 0.0625], [0.484375, 0.0625, 0.5, 0.078125], [0.515625, 0.078125, 0.609375, 0.09375], [0.53125, 0.046875, 0.609375, 0.078125], [0.546875, 0.0, 0.625, 0.046875], [0.59375, 0.65625, 0.625, 0.671875], [0.609375, 0.125, 0.734375, 0.140625], [0.609375, 0.140625, 0.71875, 0.15625], [0.609375, 0.734375, 0.640625, 0.75], [0.609375, 0.765625, 1.0, 0.78125], [0.625, 0.078125, 0.734375, 0.125], [0.625, 0.640625, 1.0, 0.65625], [0.625, 0.71875, 1.0, 0.734375], [0.640625, 0.0, 0.734375, 0.046875], [0.640625, 0.046875, 0.859375, 0.0625], [0.640625, 0.0625, 0.75, 0.078125], [0.640625, 0.65625, 1.0, 0.6875], [0.640625, 0.703125, 1.0, 0.71875], [0.65625, 0.6875, 1.0, 0.703125], [0.65625, 0.734375, 0.6875, 0.75], [0.671875, 0.609375, 0.6875, 0.640625], [0.671875, 0.75, 0.71875, 0.765625], [0.703125, 0.609375, 0.71875, 0.625], [0.703125, 0.625, 1.0, 0.640625], [0.703125, 0.734375, 1.0, 0.75], [0.734375, 0.171875, 0.765625, 0.234375], [0.734375, 0.25, 0.765625, 0.296875], [0.734375, 0.75, 1.0, 0.765625], [0.75, 0.609375, 1.0, 0.625], [0.765625, 0.0, 0.859375, 0.046875], [0.765625, 0.0625, 0.859375, 0.078125], [0.765625, 0.078125, 0.875, 0.125], [0.765625, 0.125, 0.890625, 0.140625], [0.765625, 0.328125, 1.0, 0.359375], [0.78125, 0.140625, 0.890625, 0.15625], [0.78125, 0.15625, 1.0, 0.234375], [0.78125, 0.25, 1.0, 0.328125], [0.875, 0.0, 0.953125, 0.046875], [0.890625, 0.046875, 0.96875, 0.078125], [0.890625, 0.078125, 0.984375, 0.09375], [0.890625, 0.09375, 1.0, 0.125], [0.90625, 0.125, 1.0, 0.15625], [0.96875, 0.0, 1.0, 0.015625], [0.984375, 0.015625, 1.0, 0.0625]]}], 'botas': [{'pagina': 4, 'paleta': [[115, 69, 99], [99, 52, 82]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54, 'uv': [[0.0, 0.0, 1.0, 0.09375], [0.171875, 0.875, 0.828125, 0.984375], [0.1875, 0.859375, 0.8125, 0.875], [0.265625, 0.84375, 0.734375, 0.859375], [0.328125, 0.828125, 0.671875, 0.84375], [0.390625, 0.8125, 0.609375, 0.828125], [0.421875, 0.796875, 0.4375, 0.8125], [0.453125, 0.515625, 0.546875, 0.78125], [0.453125, 0.78125, 0.484375, 0.796875], [0.46875, 0.09375, 0.53125, 0.5], [0.46875, 0.796875, 0.53125, 0.8125], [0.515625, 0.78125, 0.546875, 0.796875], [0.5625, 0.796875, 0.578125, 0.8125]]}]}},
 '19a22b6d1f4a07db3f847c2002fead07c8576d882f039b861334ed78d31de3fc': {'sha256': '19a22b6d1f4a07db3f847c2002fead07c8576d882f039b861334ed78d31de3fc', 'nombre': 'Serena · Gi ligero forma 0', 'reservadas': [0, 1, 2, 3, 5, 10, 13, 14, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[24, 130, 132], [16, 109, 107], [16, 86, 88], [8, 43, 44]], 'distancia_rgb': 25, 'desvio_croma': 0.14}], 'faja': [{'pagina': 9, 'paleta': [[239, 109, 33], [181, 69, 16], [154, 72, 22], [41, 16, 8]], 'distancia_rgb': 25, 'desvio_croma': 0.12}], 'pantalon': [{'pagina': 15, 'paleta': [[49, 56, 99], [33, 36, 74]], 'distancia_rgb': 18, 'desvio_croma': 0.17}], 'torso': [{'pagina': 17, 'paleta': [[24, 130, 132], [8, 93, 99], [8, 43, 44]], 'distancia_rgb': 25, 'desvio_croma': 0.14}]}},
 'f686f0c403084d2840f3f755dc2cc1216c1ff2aeac91b9f533daaf5835ff60ed': {'sha256': 'f686f0c403084d2840f3f755dc2cc1216c1ff2aeac91b9f533daaf5835ff60ed', 'nombre': 'Iria forma 0', 'reservadas': [0, 1, 2, 3, 4, 6, 10, 14, 15, 16], 'zonas': {'adornos': [{'pagina': 11, 'paleta': [[247, 190, 74], [189, 125, 41]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}, {'pagina': 12, 'paleta': [[247, 190, 74], [189, 125, 41]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 18, 'paleta': [[90, 56, 107], [107, 85, 132], [57, 32, 74]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 17, 'paleta': [[49, 142, 156], [33, 101, 115]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 'e9443759f643e1ad4759c78fd20e52325ca8ad2b3085286338c83e6c96a9f2dc': {'sha256': 'e9443759f643e1ad4759c78fd20e52325ca8ad2b3085286338c83e6c96a9f2dc', 'nombre': 'Arista forma 0', 'reservadas': [0, 1, 2, 7, 10, 14, 15, 17, 18], 'zonas': {'brazales': [{'pagina': 5, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 4, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 13, 'paleta': [[57, 85, 99], [74, 97, 115]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 'f6dca472b82b0a93135a0e30e02b5e797ff9069ee936ca74d6be00339b3b72c0': {'sha256': 'f6dca472b82b0a93135a0e30e02b5e797ff9069ee936ca74d6be00339b3b72c0', 'nombre': 'Arista forma 1', 'reservadas': [1, 3, 4, 6, 7, 12, 15, 16, 17], 'zonas': {'brazales': [{'pagina': 2, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 14, 'paleta': [[57, 85, 99], [74, 97, 115]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '4a8361bd2aac1ce5497f2a88481837cb59f586c7bbdf8eefc1196fc6341b87e0': {'sha256': '4a8361bd2aac1ce5497f2a88481837cb59f586c7bbdf8eefc1196fc6341b87e0', 'nombre': 'Arista forma 2', 'reservadas': [0, 1, 6, 8, 9, 13, 16, 17, 18], 'zonas': {'brazales': [{'pagina': 4, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 2, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 15, 'paleta': [[57, 85, 99], [74, 97, 115]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '8b5433a0df6bd2c18e7fba58a2ce988be64c30e84a12b38e72dab708440dfd53': {'sha256': '8b5433a0df6bd2c18e7fba58a2ce988be64c30e84a12b38e72dab708440dfd53', 'nombre': 'Arista forma 3', 'reservadas': [1, 2, 3, 4, 7, 8, 12, 14, 15], 'zonas': {'brazales': [{'pagina': 13, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 6, 'paleta': [[57, 85, 99], [74, 97, 115]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 'cb5b206785308c9a601cd79be0ca0c4be7bfa301e8c77a75008b6660a164fe02': {'sha256': 'cb5b206785308c9a601cd79be0ca0c4be7bfa301e8c77a75008b6660a164fe02', 'nombre': 'Arista forma 4', 'reservadas': [0, 1, 2, 7, 10, 14, 15, 17, 18], 'zonas': {'pantalon': [{'pagina': 4, 'paleta': [[222, 255, 231], [206, 239, 214], [148, 170, 148]], 'distancia_rgb': 12, 'desvio_croma': 0.045, 'brillo_min': 54, 'saturacion_min': 0.075}]}},
 'acdc46e4ad85da6b18c24811bd9cb30137ee9cafbfbf0d1f72f15892b108e7bb': {'sha256': 'acdc46e4ad85da6b18c24811bd9cb30137ee9cafbfbf0d1f72f15892b108e7bb', 'nombre': 'Alisio · Brazales forma 0', 'reservadas': [], 'zonas': {'brazales': [{'pagina': 5, 'paleta': [[33, 146, 140]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'pantalon': [{'pagina': 4, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'torso': [{'pagina': 13, 'paleta': [[33, 146, 140]], 'distancia_rgb': 25, 'desvio_croma': 0.13}]}},
 '3088baec3989a45c31c53e25ae6a2e8a2b48b074b0f17e14305227e8490383db': {'sha256': '3088baec3989a45c31c53e25ae6a2e8a2b48b074b0f17e14305227e8490383db', 'nombre': 'Alisio · Brazales forma 1', 'reservadas': [1, 3, 4, 6, 7, 12, 15, 16, 17], 'zonas': {'brazales': [{'pagina': 2, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 14, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '0b7c3985939e0efb4a33de05cf3b9c38afb07918c0690a4b3065dc1042536dea': {'sha256': '0b7c3985939e0efb4a33de05cf3b9c38afb07918c0690a4b3065dc1042536dea', 'nombre': 'Alisio · Brazales forma 2', 'reservadas': [0, 1, 6, 8, 9, 13, 16, 17, 18], 'zonas': {'brazales': [{'pagina': 4, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 2, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 15, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '036ccc1242534e47f444f86f2f903c5264591d0a23a9618b344621190fe13cab': {'sha256': '036ccc1242534e47f444f86f2f903c5264591d0a23a9618b344621190fe13cab', 'nombre': 'Alisio · Brazales forma 3', 'reservadas': [1, 2, 3, 4, 7, 8, 12, 14, 15], 'zonas': {'brazales': [{'pagina': 13, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 6, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '123563212000997179bb41e35ef25a623dbfa183846650211cc0e1713641bba3': {'sha256': '123563212000997179bb41e35ef25a623dbfa183846650211cc0e1713641bba3', 'nombre': 'Alisio · Brazales forma 4', 'reservadas': [0, 1, 2, 7, 10, 14, 15, 17, 18], 'zonas': {'pantalon': [{'pagina': 4, 'paleta': [[222, 255, 231], [206, 239, 214], [148, 170, 148]], 'distancia_rgb': 12, 'desvio_croma': 0.045, 'brillo_min': 54, 'saturacion_min': 0.075}]}},
 'afe123f24c5842d6c6ebf4fe275d723d0edac6543e24ac73f737b9e4a1fd61ac': {'sha256': 'afe123f24c5842d6c6ebf4fe275d723d0edac6543e24ac73f737b9e4a1fd61ac', 'nombre': 'Sural · Vigía forma 0', 'reservadas': [2, 4, 5, 6, 8, 10, 11], 'zonas': {'adorno': [{'pagina': 13, 'paleta': [[140, 16, 16], [214, 40, 33]], 'distancia_rgb': 22, 'desvio_croma': 0.075, 'brillo_min': 54}], 'pantalon': [{'pagina': 14, 'paleta': [[49, 73, 90], [82, 97, 107], [24, 36, 49]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 12, 'paleta': [[33, 154, 115], [66, 97, 115]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '0c94af935751503932d4000089fa2aa311afd51a8e0ac0b45635b11de761f4c7': {'sha256': '0c94af935751503932d4000089fa2aa311afd51a8e0ac0b45635b11de761f4c7', 'nombre': 'Nácar · Brazal forma 0', 'reservadas': [], 'zonas': {'armadura': [{'pagina': 10, 'paleta': [[231, 170, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'casco': [{'pagina': 7, 'paleta': [[24, 150, 132], [8, 81, 82], [140, 239, 206]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'piel': [{'pagina': 2, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 4, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 6, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 11, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}]}},
 '37a84b427fff1fdd47027c9334b827485fcea6b477c7a0d849378c29a569f01c': {'sha256': '37a84b427fff1fdd47027c9334b827485fcea6b477c7a0d849378c29a569f01c', 'nombre': 'Nácar · Corona · Brazal forma 0', 'reservadas': [], 'zonas': {'armadura': [{'pagina': 17, 'paleta': [[231, 170, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'casco': [{'pagina': 16, 'paleta': [[57, 69, 181], [148, 170, 247], [24, 32, 107]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'piel': [{'pagina': 0, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 7, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 12, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 18, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}]}},
 '83b1033e6d93b650239d5d38a9c7ed8f6a1283c8c442f3aa7e0dde18dec1da41': {'sha256': '83b1033e6d93b650239d5d38a9c7ed8f6a1283c8c442f3aa7e0dde18dec1da41', 'nombre': 'Nácar · Abierto forma 0', 'reservadas': [0, 2, 4, 6, 11], 'zonas': {'armadura': [{'pagina': 10, 'paleta': [[231, 170, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'casco': [{'pagina': 7, 'paleta': [[24, 150, 132], [8, 81, 82], [140, 239, 206]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '904a17f39fd95af1dfac4ac32e64b5e3f572cf7a20244cd9025e651bdfe9bdfb': {'sha256': '904a17f39fd95af1dfac4ac32e64b5e3f572cf7a20244cd9025e651bdfe9bdfb', 'nombre': 'Nácar · Placa lisa forma 0', 'reservadas': [0, 4, 7, 10, 11, 12, 18], 'zonas': {'armadura': [{'pagina': 17, 'paleta': [[231, 170, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'casco': [{'pagina': 16, 'paleta': [[82, 52, 231], [41, 24, 132], [148, 170, 247]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '553ab96e6d78cdeb2d397c117943c7b032585eca5d34761d577fc1a8c552d1f5': {'sha256': '553ab96e6d78cdeb2d397c117943c7b032585eca5d34761d577fc1a8c552d1f5', 'nombre': 'Nácar · Quilla forma 0', 'reservadas': [0, 4, 7, 10, 11, 12, 18], 'zonas': {'armadura': [{'pagina': 17, 'paleta': [[231, 170, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'casco': [{'pagina': 16, 'paleta': [[57, 69, 181], [24, 32, 107], [148, 170, 247]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '7f9b4936b4c137c06b4b373f65aa3f17eccb36e74065d7aa4431546c0d120e72': {'sha256': '7f9b4936b4c137c06b4b373f65aa3f17eccb36e74065d7aa4431546c0d120e72', 'nombre': 'Nácar · Ranuras forma 0', 'reservadas': [0, 2, 4, 6, 11], 'zonas': {'armadura': [{'pagina': 10, 'paleta': [[231, 170, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'casco': [{'pagina': 7, 'paleta': [[41, 117, 165], [16, 65, 107], [181, 190, 255]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '1f0550e746e6186331a0a79441602f86414aecf80e35bf2fbc3a311f6591f6e6': {'sha256': '1f0550e746e6186331a0a79441602f86414aecf80e35bf2fbc3a311f6591f6e6', 'nombre': 'Serena forma 0', 'reservadas': [], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[24, 130, 132], [16, 109, 107], [16, 86, 88], [8, 43, 44]], 'distancia_rgb': 25, 'desvio_croma': 0.14}], 'faja': [{'pagina': 9, 'paleta': [[239, 109, 33], [181, 69, 16], [154, 72, 22], [41, 16, 8]], 'distancia_rgb': 25, 'desvio_croma': 0.12}], 'pantalon': [{'pagina': 15, 'paleta': [[49, 56, 99], [33, 36, 74]], 'distancia_rgb': 18, 'desvio_croma': 0.17}], 'ojos': [{'pagina': 5, 'paleta': [[74, 178, 123]], 'distancia_rgb': 18, 'desvio_croma': 0.07, 'saturacion_min': 0.35, 'uv': [[0.15625, 0.1875, 0.1796875, 0.2109375], [0.1640625, 0.6953125, 0.171875, 0.703125], [0.1640625, 0.9453125, 0.171875, 0.953125], [0.3203125, 0.1875, 0.34375, 0.2109375], [0.3203125, 0.6875, 0.3359375, 0.6953125], [0.3203125, 0.9375, 0.3359375, 0.9453125], [0.6328125, 0.9453125, 0.65625, 0.9609375], [0.65625, 0.4375, 0.6796875, 0.4609375], [0.65625, 0.6875, 0.6796875, 0.7109375], [0.8046875, 0.9375, 0.828125, 0.953125], [0.8203125, 0.4375, 0.84375, 0.4609375], [0.8203125, 0.6875, 0.84375, 0.7109375]]}], 'pelo': [{'pagina': 18, 'paleta': [[255, 255, 255]], 'distancia_rgb': 8, 'desvio_croma': 0.1, 'saturacion_min': 0, 'brillo_min': 23}], 'torso': [{'pagina': 17, 'paleta': [[24, 130, 132], [8, 93, 99], [8, 43, 44]], 'distancia_rgb': 25, 'desvio_croma': 0.14}]}},
 'f8f6181ccab8bcaa5ec21b4259cf3569c1001d5fd30abcea97d3275e5985afca': {'sha256': 'f8f6181ccab8bcaa5ec21b4259cf3569c1001d5fd30abcea97d3275e5985afca', 'nombre': 'Sural forma 0', 'reservadas': [], 'zonas': {'adorno': [{'pagina': 13, 'paleta': [[140, 16, 16], [214, 40, 33]], 'distancia_rgb': 25, 'desvio_croma': 0.08}], 'pantalon': [{'pagina': 14, 'paleta': [[41, 60, 115], [16, 28, 66], [66, 81, 132]], 'distancia_rgb': 25, 'desvio_croma': 0.09}], 'torso': [{'pagina': 12, 'paleta': [[24, 134, 140], [14, 88, 98]], 'distancia_rgb': 25, 'desvio_croma': 0.13}]}},
 '435f823a694adce050ccee527fd121973f5b937cf66f7aeb62b944d48bcbb933': {'sha256': '435f823a694adce050ccee527fd121973f5b937cf66f7aeb62b944d48bcbb933', 'nombre': 'Alisio forma 0', 'reservadas': [], 'zonas': {'brazales': [{'pagina': 5, 'paleta': [[33, 146, 140]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'pantalon': [{'pagina': 4, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'torso': [{'pagina': 13, 'paleta': [[33, 146, 140]], 'distancia_rgb': 25, 'desvio_croma': 0.13}]}},
 '980c8f87a0d3b87d4360225e2a9be02734e623bb92e494411aec08f8da9c6f28': {'sha256': '980c8f87a0d3b87d4360225e2a9be02734e623bb92e494411aec08f8da9c6f28', 'nombre': 'Alisio forma 1', 'reservadas': [1, 3, 4, 6, 7, 12, 15, 16, 17], 'zonas': {'brazales': [{'pagina': 2, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 14, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 'ec1c4d4b2fc050ffcd9789b79b86671c50dc2eb06b528c97cbca756ba6ea7fd6': {'sha256': 'ec1c4d4b2fc050ffcd9789b79b86671c50dc2eb06b528c97cbca756ba6ea7fd6', 'nombre': 'Alisio forma 2', 'reservadas': [0, 1, 6, 8, 9, 13, 16, 17, 18], 'zonas': {'brazales': [{'pagina': 4, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 2, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 15, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '905c00caf9b5172365a8b7db20bc734e8a8effae3f180006806531709e21a8e1': {'sha256': '905c00caf9b5172365a8b7db20bc734e8a8effae3f180006806531709e21a8e1', 'nombre': 'Alisio forma 3', 'reservadas': [1, 2, 3, 4, 7, 8, 12, 14, 15], 'zonas': {'brazales': [{'pagina': 13, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 6, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 'c78bf3c396ec25cd4bbcfbc0d7b8a75a809b0e60bc2f89503d7198b69652b1af': {'sha256': 'c78bf3c396ec25cd4bbcfbc0d7b8a75a809b0e60bc2f89503d7198b69652b1af', 'nombre': 'Alisio forma 4', 'reservadas': [0, 1, 2, 7, 10, 14, 15, 17, 18], 'zonas': {'brazales': [{'paleta': [[198, 174, 198]], 'distancia_rgb': 14, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.09, 'pagina': 5}], 'torso': [{'paleta': [[198, 174, 198]], 'distancia_rgb': 14, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.09, 'pagina': 13}], 'pantalon': [{'paleta': [[255, 255, 255], [228, 225, 228]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 4, 'uv': [[0, 0, 1, 0.6875]]}]}},
 '24fc36a6f89e8f9f3cf3d38feead422b99fe9a6b1d9d64c97af9abfea70d904c': {'sha256': '24fc36a6f89e8f9f3cf3d38feead422b99fe9a6b1d9d64c97af9abfea70d904c', 'nombre': 'Lince forma 0', 'reservadas': [], 'zonas': {'adornos': [{'pagina': 11, 'paleta': [[247, 190, 74], [189, 125, 41]], 'distancia_rgb': 25, 'desvio_croma': 0.13}, {'pagina': 12, 'paleta': [[247, 190, 74], [189, 125, 41]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'torso': [{'pagina': 17, 'paleta': [[49, 142, 156], [33, 101, 115]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'botas': [{'pagina': 18, 'paleta': [[74, 56, 99], [107, 85, 132], [41, 32, 66]], 'distancia_rgb': 25, 'desvio_croma': 0.1}], 'pantalon': [{'paleta': [[255, 234, 213], [255, 230, 205], [246, 228, 205]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 18}]}},
 '12fa5121dc3b0d56954b3e5de2dcd721313decac479d747e6cfcdfcbbf553d69': {'sha256': '12fa5121dc3b0d56954b3e5de2dcd721313decac479d747e6cfcdfcbbf553d69', 'nombre': 'Nácar · Corona forma 0', 'reservadas': [], 'zonas': {'armadura': [{'pagina': 17, 'paleta': [[231, 170, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'casco': [{'pagina': 16, 'paleta': [[57, 69, 181], [148, 170, 247], [24, 32, 107]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'piel': [{'pagina': 0, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 7, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 12, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 18, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}]}},
 'b5dddf7aee7019648327f531a97a6f67a51e091af81c696677ceaf2bb0cd2358': {'sha256': 'b5dddf7aee7019648327f531a97a6f67a51e091af81c696677ceaf2bb0cd2358', 'nombre': 'Nimba forma 0', 'reservadas': [], 'zonas': {'adorno': [{'pagina': 0, 'paleta': [[222, 65, 66], [165, 40, 49]], 'distancia_rgb': 25, 'desvio_croma': 0.09}], 'ojos': [{'pagina': 12, 'paleta': [[247, 48, 41]], 'distancia_rgb': 16, 'desvio_croma': 0.06, 'saturacion_min': 0.6, 'uv': [[0.1484375, 0.1640625, 0.1875, 0.203125], [0.1484375, 0.6484375, 0.1875, 0.6875], [0.15625, 0.90625, 0.1875, 0.9453125], [0.3125, 0.1640625, 0.3515625, 0.203125], [0.3125, 0.6484375, 0.3515625, 0.6875], [0.3125, 0.90625, 0.34375, 0.9453125], [0.6484375, 0.4140625, 0.6875, 0.453125], [0.6484375, 0.6640625, 0.6875, 0.703125], [0.6484375, 0.9140625, 0.6875, 0.953125], [0.8125, 0.4140625, 0.8515625, 0.453125], [0.8125, 0.6640625, 0.8515625, 0.703125], [0.8125, 0.9140625, 0.8515625, 0.953125]]}], 'panuelo': [{'pagina': 6, 'paleta': [[198, 81, 181], [156, 52, 140], [115, 36, 107]], 'distancia_rgb': 25, 'desvio_croma': 0.07}], 'piel': [{'pagina': 4, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 12, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 13, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 14, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}], 'torso': [{'pagina': 14, 'paleta': [[66, 113, 140], [44, 75, 93]], 'distancia_rgb': 25, 'desvio_croma': 0.09}]}},
 '34c1a1e9b627f249828b883af986094ecfcfdecf538d9c21f291ffe3c2ed491f': {'sha256': '34c1a1e9b627f249828b883af986094ecfcfdecf538d9c21f291ffe3c2ed491f', 'nombre': 'Siro forma 0', 'reservadas': [], 'zonas': {'adornos': [{'pagina': 12, 'paleta': [[222, 48, 49], [148, 20, 33]], 'distancia_rgb': 25, 'desvio_croma': 0.08}], 'torso': [{'pagina': 8, 'paleta': [[24, 134, 140], [8, 85, 99], [57, 170, 173]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'botas': [{'pagina': 3, 'paleta': [[41, 52, 107], [66, 81, 132]], 'distancia_rgb': 25, 'desvio_croma': 0.1}], 'pantalon': [{'paleta': [[255, 250, 255], [246, 250, 255]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 3}]}},
 '62900614ac78bb33ae6270ded4a71297976a0fcf616a86e173d29abe077209ae': {'sha256': '62900614ac78bb33ae6270ded4a71297976a0fcf616a86e173d29abe077209ae', 'nombre': 'Nimba · Túnica clásica forma 0', 'reservadas': [0, 2, 4, 7, 12, 13], 'zonas': {'faja': [{'pagina': 11, 'paleta': [[206, 69, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.07, 'brillo_min': 54}], 'panos': [{'pagina': 11, 'paleta': [[33, 121, 115], [16, 85, 90]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 14, 'paleta': [[49, 178, 181], [66, 113, 140], [44, 75, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '6f04c5d52eb7b2f86d08ea9022cafa44d9a867415f4d74f1d555f5ead41ebb6b': {'sha256': '6f04c5d52eb7b2f86d08ea9022cafa44d9a867415f4d74f1d555f5ead41ebb6b', 'nombre': 'Arista forma 0', 'reservadas': [0, 1, 2, 7, 10, 14, 15, 17, 18], 'zonas': {'brazales': [{'pagina': 5, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 4, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'paleta': [[189, 199, 206]], 'distancia_rgb': 22, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.03, 'pagina': 13}]}},
 '205207a866b543a8d0fff549c60844d9a5f2ebf490f66fb74d92f40897579780': {'sha256': '205207a866b543a8d0fff549c60844d9a5f2ebf490f66fb74d92f40897579780', 'nombre': 'Arista forma 1', 'reservadas': [1, 3, 4, 6, 7, 12, 15, 16, 17], 'zonas': {'brazales': [{'pagina': 2, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'paleta': [[189, 199, 206]], 'distancia_rgb': 22, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.03, 'pagina': 14}]}},
 '67d5f2c9988159f8f05add2a4e2d30b146481eca53b3ff1c42d0396633d0dd32': {'sha256': '67d5f2c9988159f8f05add2a4e2d30b146481eca53b3ff1c42d0396633d0dd32', 'nombre': 'Arista forma 2', 'reservadas': [0, 1, 6, 8, 9, 13, 16, 17, 18], 'zonas': {'brazales': [{'pagina': 4, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 2, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'paleta': [[189, 199, 206]], 'distancia_rgb': 22, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.03, 'pagina': 15}]}},
 '51ad12da952b6b1c8d1189343cea1949ebb3edd154ade3ffb6ea8b4f4b38ca8f': {'sha256': '51ad12da952b6b1c8d1189343cea1949ebb3edd154ade3ffb6ea8b4f4b38ca8f', 'nombre': 'Arista forma 3', 'reservadas': [1, 2, 3, 4, 7, 8, 12, 14, 15], 'zonas': {'brazales': [{'pagina': 13, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'paleta': [[189, 199, 206]], 'distancia_rgb': 22, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.03, 'pagina': 6}]}},
 '3768dabd2f34d4ee4e6183bd6d3f12c05060b596aea68a64f512ce4098aff2f2': {'sha256': '3768dabd2f34d4ee4e6183bd6d3f12c05060b596aea68a64f512ce4098aff2f2', 'nombre': 'Arista forma 4', 'reservadas': [0, 1, 2, 7, 10, 14, 15, 17, 18], 'zonas': {'brazales': [{'paleta': [[198, 174, 198]], 'distancia_rgb': 14, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.09, 'pagina': 5}], 'torso': [{'paleta': [[222, 223, 222]], 'distancia_rgb': 22, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13}], 'pantalon': [{'paleta': [[255, 255, 255], [228, 225, 228]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 4, 'uv': [[0, 0, 1, 0.6875]]}]}},
 '6e7ebb9614b89e4dd903917a7b2c805ddb077fc226fb73bc478849cce7938b5a': {'sha256': '6e7ebb9614b89e4dd903917a7b2c805ddb077fc226fb73bc478849cce7938b5a', 'nombre': 'Iria forma 0', 'reservadas': [0, 1, 2, 3, 4, 6, 10, 14, 15, 16], 'zonas': {'adornos': [{'pagina': 11, 'paleta': [[247, 190, 74], [189, 125, 41]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}, {'pagina': 12, 'paleta': [[247, 190, 74], [189, 125, 41]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 17, 'paleta': [[49, 142, 156], [33, 101, 115]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'botas': [{'pagina': 18, 'paleta': [[90, 56, 107], [107, 85, 132], [57, 32, 74]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'paleta': [[255, 234, 213], [255, 230, 205], [246, 228, 205]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 18}]}},
 '7a0a354b7df7c3c0c0a717a6fc43c23c946f3389fd8c91a18e5a966dec94cf2d': {'sha256': '7a0a354b7df7c3c0c0a717a6fc43c23c946f3389fd8c91a18e5a966dec94cf2d', 'nombre': 'Nimba · Túnica forma 0', 'reservadas': [], 'zonas': {'faja': [{'pagina': 11, 'paleta': [[206, 69, 99]], 'distancia_rgb': 25, 'desvio_croma': 0.08}], 'ojos': [{'pagina': 12, 'paleta': [[247, 48, 41]], 'distancia_rgb': 16, 'desvio_croma': 0.06, 'saturacion_min': 0.6, 'uv': [[0.1484375, 0.1640625, 0.1875, 0.203125], [0.1484375, 0.6484375, 0.1875, 0.6875], [0.15625, 0.90625, 0.1875, 0.9453125], [0.3125, 0.1640625, 0.3515625, 0.203125], [0.3125, 0.6484375, 0.3515625, 0.6875], [0.3125, 0.90625, 0.34375, 0.9453125], [0.6484375, 0.4140625, 0.6875, 0.453125], [0.6484375, 0.6640625, 0.6875, 0.703125], [0.6484375, 0.9140625, 0.6875, 0.953125], [0.8125, 0.4140625, 0.8515625, 0.453125], [0.8125, 0.6640625, 0.8515625, 0.703125], [0.8125, 0.9140625, 0.8515625, 0.953125]]}], 'panos': [{'pagina': 11, 'paleta': [[33, 121, 115], [16, 85, 90]], 'distancia_rgb': 25, 'desvio_croma': 0.1}], 'piel': [{'pagina': 4, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 12, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 13, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 14, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}], 'torso': [{'pagina': 14, 'paleta': [[49, 178, 181], [66, 113, 140], [44, 75, 93]], 'distancia_rgb': 25, 'desvio_croma': 0.08}]}},
 '45d33c099ac00afbd26a6afacfdfcd65855797d777334ecc6e86ae035e4012e9': {'sha256': '45d33c099ac00afbd26a6afacfdfcd65855797d777334ecc6e86ae035e4012e9', 'nombre': 'Ascua forma 0', 'reservadas': [0, 1, 3, 5, 6, 10, 13, 14, 18], 'zonas': {'adorno': [{'pagina': 2, 'paleta': [[107, 65, 82], [140, 97, 123]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'botas': [{'pagina': 4, 'paleta': [[24, 130, 132], [16, 109, 107]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'faja': [{'pagina': 9, 'paleta': [[189, 101, 49], [140, 69, 33]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 15, 'paleta': [[41, 52, 74], [33, 36, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 17, 'paleta': [[107, 85, 123], [74, 60, 90]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '7978bea0af4960dd52ff1c442bdcc505a3bcf15cb1dfb8ecf15271e37be9ca61': {'sha256': '7978bea0af4960dd52ff1c442bdcc505a3bcf15cb1dfb8ecf15271e37be9ca61', 'nombre': 'Vespera forma 0', 'reservadas': [0, 1, 3, 5, 6, 10, 13, 14, 18], 'zonas': {'adorno': [{'pagina': 2, 'paleta': [[82, 109, 132], [115, 142, 165]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'botas': [{'pagina': 4, 'paleta': [[24, 130, 132], [16, 109, 107]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'faja': [{'pagina': 9, 'paleta': [[173, 89, 57], [132, 56, 41]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 15, 'paleta': [[49, 65, 82], [33, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 17, 'paleta': [[66, 121, 140], [41, 85, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '1c06c4438db432c20f1bb9b77fe1391183dcdd74fedb73f487275cd5910921e1': {'sha256': '1c06c4438db432c20f1bb9b77fe1391183dcdd74fedb73f487275cd5910921e1', 'nombre': 'APEX forma 0', 'reservadas': [4, 7, 12, 17], 'zonas': {'placas': [{'pagina': 16, 'paleta': [[181, 73, 74]], 'distancia_rgb': 16, 'desvio_croma': 0.075, 'brillo_min': 54}]}},
 '27ef9046a87088b7fcdd203b36265c54e0c881534ce2c8a3a629cbea2aa5d27c': {'sha256': '27ef9046a87088b7fcdd203b36265c54e0c881534ce2c8a3a629cbea2aa5d27c', 'nombre': 'NEXUS forma 0', 'reservadas': [0, 2, 6, 10], 'zonas': {'placas': [{'pagina': 7, 'paleta': [[74, 154, 132]], 'distancia_rgb': 16, 'desvio_croma': 0.075, 'brillo_min': 54}]}},
 '45eb59424c3caf8cd4ba2e6ab99a1514ab056453e8f6fcd5c6cbec5f54aece37': {'sha256': '45eb59424c3caf8cd4ba2e6ab99a1514ab056453e8f6fcd5c6cbec5f54aece37', 'nombre': 'Nácar · Placa lisa forma 0', 'reservadas': [0, 4, 7, 10, 11, 12, 18], 'zonas': {'armadura': [{'pagina': 17, 'paleta': [[231, 170, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'casco': [{'pagina': 16, 'paleta': [[82, 52, 231], [41, 24, 132], [148, 170, 247]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '1606fb2b5b062d5bb89e00472f53678bac2f70992ca458b079d02800cb26c0c3': {'sha256': '1606fb2b5b062d5bb89e00472f53678bac2f70992ca458b079d02800cb26c0c3', 'nombre': 'Nácar · Quilla forma 0', 'reservadas': [0, 4, 7, 10, 11, 12, 18], 'zonas': {'armadura': [{'pagina': 17, 'paleta': [[231, 170, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'casco': [{'pagina': 16, 'paleta': [[57, 69, 181], [24, 32, 107], [148, 170, 247]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 'a8200ed17aaa2df3a576c464c70eb41131b27db3adaf087d4d675ce045bbd853': {'sha256': 'a8200ed17aaa2df3a576c464c70eb41131b27db3adaf087d4d675ce045bbd853', 'nombre': 'Sural · Gola forma 0', 'reservadas': [2, 4, 5, 6, 8, 10, 11], 'zonas': {'adorno': [{'pagina': 13, 'paleta': [[140, 16, 16], [214, 40, 33]], 'distancia_rgb': 22, 'desvio_croma': 0.075, 'brillo_min': 54}], 'pantalon': [{'pagina': 14, 'paleta': [[41, 60, 115], [16, 28, 66], [66, 81, 132]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 12, 'paleta': [[24, 134, 140], [14, 88, 98]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 'f44db4d042b862cbe939db331e4ceb30599668b075484a6c11a425867aa823b7': {'sha256': 'f44db4d042b862cbe939db331e4ceb30599668b075484a6c11a425867aa823b7', 'nombre': 'Sural · Vigía forma 0', 'reservadas': [2, 4, 5, 6, 8, 10, 11], 'zonas': {'adorno': [{'pagina': 13, 'paleta': [[140, 16, 16], [214, 40, 33]], 'distancia_rgb': 22, 'desvio_croma': 0.075, 'brillo_min': 54}], 'torso': [{'pagina': 12, 'paleta': [[33, 154, 115], [66, 97, 115]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 14, 'paleta': [[49, 73, 90], [82, 97, 107], [24, 36, 49]], 'distancia_rgb': 22, 'desvio_croma': 0.1}]}},
 '7163960d45e45ab72c8c8536bae2313270aa17b2ea5de1d2ac919cdf294f8506': {'sha256': '7163960d45e45ab72c8c8536bae2313270aa17b2ea5de1d2ac919cdf294f8506', 'nombre': 'Aster forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[189, 40, 66], [198, 44, 49], [82, 16, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[165, 182, 214]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[148, 170, 206], [99, 117, 148]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}},
 '8a2ee8761804a05cdfc9d4d36906d06453d5e3df73629811651a317c667c6406': {'sha256': '8a2ee8761804a05cdfc9d4d36906d06453d5e3df73629811651a317c667c6406', 'nombre': 'Aster · Guardián forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[206, 142, 82], [214, 150, 66], [90, 65, 41]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[132, 166, 206]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[123, 158, 198], [82, 109, 140]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}},
 'd5b6cac85bde9d17a0fbe158db9b7b2d3fce04de194192a9082e199075062508': {'sha256': 'd5b6cac85bde9d17a0fbe158db9b7b2d3fce04de194192a9082e199075062508', 'nombre': 'Aster · Aprendiz verde forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[222, 125, 66], [231, 134, 49], [99, 56, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[132, 174, 123]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[115, 162, 115], [82, 113, 82]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}},
 '5c3c921fe3aedc9d0791b12164c0db11c413112fb389b275095a4f4f833b3ec5': {'sha256': '5c3c921fe3aedc9d0791b12164c0db11c413112fb389b275095a4f4f833b3ec5', 'nombre': 'Lirien · Guardián forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 14, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[206, 142, 82], [214, 150, 66], [90, 65, 41]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}},
 '6b17667f837770d618d4e71906d54ca9687c5045ef7f9cca275b6f3c5b8818e3': {'sha256': '6b17667f837770d618d4e71906d54ca9687c5045ef7f9cca275b6f3c5b8818e3', 'nombre': 'Lirien · Aprendiz forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 14, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[189, 40, 66], [198, 44, 49], [82, 16, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}},
 'f2e099c100d451848584f037182b6a89522385e94ede991b0bc8817ccdc7e105': {'sha256': 'f2e099c100d451848584f037182b6a89522385e94ede991b0bc8817ccdc7e105', 'nombre': 'Lirien · Aprendiz verde forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 14, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[222, 125, 66], [231, 134, 49], [99, 56, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}},
 '2e19ca0a3adba86ff521d6437085c925a7fa416738f12b2c262d01286ac7b59c': {'sha256': '2e19ca0a3adba86ff521d6437085c925a7fa416738f12b2c262d01286ac7b59c', 'nombre': 'Alisio · Brazales forma 0', 'reservadas': [], 'zonas': {'brazales': [{'pagina': 5, 'paleta': [[33, 146, 140]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'pantalon': [{'pagina': 4, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'torso': [{'pagina': 13, 'paleta': [[33, 146, 140]], 'distancia_rgb': 25, 'desvio_croma': 0.13}]}},
 'eaa0b150f1877e5ccb8078903b34ea6802bd0b8bd7a7712b6bee870bd68ede84': {'sha256': 'eaa0b150f1877e5ccb8078903b34ea6802bd0b8bd7a7712b6bee870bd68ede84', 'nombre': 'Alisio · Brazales forma 1', 'reservadas': [1, 3, 4, 6, 7, 12, 15, 16, 17], 'zonas': {'brazales': [{'pagina': 2, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 14, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 'abe6df721ed345de6319fbbbfed13aa397c84caf627d7d8c3b271fc5a1e7efba': {'sha256': 'abe6df721ed345de6319fbbbfed13aa397c84caf627d7d8c3b271fc5a1e7efba', 'nombre': 'Alisio · Brazales forma 2', 'reservadas': [0, 1, 6, 8, 9, 13, 16, 17, 18], 'zonas': {'brazales': [{'pagina': 4, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 2, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 15, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '3182a17721274f5f09ff7e0db7b33518ca31d9b8d70f106ec4dd7672a8bd53f1': {'sha256': '3182a17721274f5f09ff7e0db7b33518ca31d9b8d70f106ec4dd7672a8bd53f1', 'nombre': 'Alisio · Brazales forma 3', 'reservadas': [1, 2, 3, 4, 7, 8, 12, 14, 15], 'zonas': {'brazales': [{'pagina': 13, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'pagina': 6, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}]}},
 '717eb74ee31e7db70f207e243b87846424a59440af1b5697e7d5414105ac50da': {'sha256': '717eb74ee31e7db70f207e243b87846424a59440af1b5697e7d5414105ac50da', 'nombre': 'Alisio · Brazales forma 4', 'reservadas': [0, 1, 2, 7, 10, 14, 15, 17, 18], 'zonas': {'brazales': [{'paleta': [[198, 174, 198]], 'distancia_rgb': 14, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.09, 'pagina': 5}], 'torso': [{'paleta': [[198, 174, 198]], 'distancia_rgb': 14, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.09, 'pagina': 13}], 'pantalon': [{'paleta': [[255, 255, 255], [228, 225, 228]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 4, 'uv': [[0, 0, 1, 0.6875]]}]}},
 'fab016fa5f63fd33dd109596c58ff8305c4c0cca7c1eeb8ef19e5f37b1ae27d1': {'sha256': 'fab016fa5f63fd33dd109596c58ff8305c4c0cca7c1eeb8ef19e5f37b1ae27d1', 'nombre': 'Vespera · Umbral forma 0', 'reservadas': [0, 1, 3, 5, 6, 10, 13, 14, 18], 'zonas': {'adorno': [{'pagina': 2, 'paleta': [[90, 56, 99], [115, 81, 115]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54, 'uv': [[0.0, 0.03125, 0.53125, 0.1875], [0.0, 0.1875, 0.546875, 0.421875], [0.0, 0.453125, 1.0, 0.59375], [0.0, 0.59375, 0.984375, 0.609375], [0.0, 0.609375, 0.8125, 0.6875], [0.0, 0.6875, 0.796875, 0.71875], [0.0, 0.71875, 0.765625, 0.734375], [0.0, 0.734375, 0.5625, 0.90625], [0.0, 0.90625, 0.578125, 0.9375], [0.0, 0.9375, 0.59375, 0.953125], [0.0, 0.953125, 0.609375, 0.984375], [0.0, 0.984375, 0.625, 1.0], [0.484375, 0.421875, 0.5, 0.4375], [0.515625, 0.421875, 0.546875, 0.4375], [0.5625, 0.0, 0.625, 0.015625], [0.5625, 0.03125, 0.671875, 0.09375], [0.5625, 0.109375, 0.671875, 0.171875], [0.5625, 0.1875, 0.671875, 0.359375], [0.5625, 0.359375, 0.625, 0.390625], [0.5625, 0.390625, 0.609375, 0.40625], [0.5625, 0.40625, 0.625, 0.421875], [0.5625, 0.421875, 0.640625, 0.4375], [0.578125, 0.015625, 0.625, 0.03125], [0.578125, 0.09375, 0.671875, 0.109375], [0.578125, 0.171875, 0.671875, 0.1875], [0.578125, 0.4375, 1.0, 0.453125], [0.671875, 0.421875, 1.0, 0.4375], [0.6875, 0.0, 0.734375, 0.015625], [0.6875, 0.03125, 0.984375, 0.109375], [0.6875, 0.109375, 0.96875, 0.234375], [0.6875, 0.234375, 0.984375, 0.25], [0.6875, 0.25, 0.875, 0.265625], [0.6875, 0.265625, 0.734375, 0.28125], [0.6875, 0.28125, 0.71875, 0.296875], [0.6875, 0.296875, 0.734375, 0.3125], [0.6875, 0.34375, 1.0, 0.359375], [0.6875, 0.40625, 1.0, 0.421875], [0.703125, 0.015625, 0.734375, 0.03125], [0.703125, 0.3125, 1.0, 0.34375], [0.703125, 0.359375, 1.0, 0.40625], [0.75, 0.296875, 0.9375, 0.3125], [0.78125, 0.71875, 0.796875, 0.734375], [0.828125, 0.609375, 0.859375, 0.625], [0.875, 0.609375, 0.96875, 0.625], [0.90625, 0.25, 0.921875, 0.265625], [0.953125, 0.296875, 0.984375, 0.3125]]}], 'botas': [{'pagina': 4, 'paleta': [[115, 69, 99], [99, 52, 82]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54, 'uv': [[0.0, 0.0, 1.0, 0.09375], [0.171875, 0.875, 0.828125, 0.984375], [0.1875, 0.859375, 0.8125, 0.875], [0.265625, 0.84375, 0.734375, 0.859375], [0.328125, 0.828125, 0.671875, 0.84375], [0.390625, 0.8125, 0.609375, 0.828125], [0.421875, 0.796875, 0.4375, 0.8125], [0.453125, 0.515625, 0.546875, 0.78125], [0.453125, 0.78125, 0.484375, 0.796875], [0.46875, 0.09375, 0.53125, 0.5], [0.46875, 0.796875, 0.53125, 0.8125], [0.515625, 0.78125, 0.546875, 0.796875], [0.5625, 0.796875, 0.578125, 0.8125]]}], 'faja': [{'pagina': 9, 'paleta': [[99, 89, 115], [74, 69, 90]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54, 'uv': [[0.0, 0.0, 0.59375, 0.015625], [0.0, 0.015625, 0.625, 0.046875], [0.0, 0.046875, 0.609375, 0.0625], [0.0, 0.0625, 0.625, 0.109375], [0.0, 0.109375, 0.609375, 0.125], [0.0, 0.125, 0.625, 0.15625], [0.0, 0.15625, 0.609375, 0.171875], [0.0, 0.171875, 0.625, 0.203125], [0.0, 0.203125, 0.609375, 0.21875], [0.0, 0.21875, 0.625, 0.234375], [0.0, 0.234375, 0.59375, 0.25], [0.0, 0.25, 0.625, 0.265625], [0.0, 0.265625, 1.0, 0.28125], [0.0, 0.28125, 0.546875, 0.3125], [0.0, 0.3125, 0.171875, 0.328125], [0.0, 0.328125, 0.546875, 0.5625], [0.0, 0.5625, 0.53125, 0.578125], [0.0, 0.578125, 0.546875, 0.75], [0.0, 0.75, 0.53125, 0.765625], [0.0, 0.765625, 0.546875, 0.78125], [0.0, 0.78125, 0.234375, 0.796875], [0.0, 0.796875, 0.53125, 0.8125], [0.0, 0.8125, 1.0, 1.0], [0.1875, 0.3125, 0.546875, 0.328125], [0.25, 0.78125, 0.34375, 0.796875], [0.359375, 0.78125, 0.484375, 0.796875], [0.5, 0.78125, 0.546875, 0.796875], [0.609375, 0.0, 1.0, 0.015625]]}], 'pantalon': [{'pagina': 15, 'paleta': [[66, 56, 74], [49, 40, 49]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54, 'uv': [[0.0, 0.0, 0.109375, 0.015625], [0.0, 0.015625, 0.03125, 0.03125], [0.0, 0.03125, 0.109375, 0.046875], [0.0, 0.046875, 0.015625, 0.078125], [0.0, 0.078125, 0.09375, 0.09375], [0.0, 0.09375, 0.234375, 0.109375], [0.0, 0.109375, 0.171875, 0.140625], [0.0, 0.140625, 0.234375, 0.171875], [0.0, 0.171875, 0.21875, 0.1875], [0.0, 0.1875, 0.71875, 0.203125], [0.0, 0.203125, 0.234375, 0.21875], [0.0, 0.21875, 0.21875, 0.234375], [0.0, 0.234375, 1.0, 0.25], [0.0, 0.25, 0.71875, 0.265625], [0.0, 0.265625, 0.21875, 0.3125], [0.0, 0.3125, 0.234375, 0.359375], [0.0, 0.359375, 0.203125, 0.375], [0.0, 0.375, 0.1875, 0.40625], [0.0, 0.40625, 0.171875, 0.453125], [0.0, 0.453125, 0.1875, 0.46875], [0.0, 0.46875, 0.21875, 0.484375], [0.0, 0.484375, 0.296875, 0.5], [0.0, 0.5, 0.328125, 0.515625], [0.0, 0.515625, 0.359375, 0.53125], [0.0, 0.53125, 0.375, 0.546875], [0.0, 0.546875, 1.0, 0.609375], [0.0, 0.609375, 0.65625, 0.625], [0.0, 0.625, 0.609375, 0.640625], [0.0, 0.640625, 0.59375, 0.65625], [0.0, 0.65625, 0.578125, 0.671875], [0.0, 0.671875, 0.625, 0.6875], [0.0, 0.6875, 0.609375, 0.71875], [0.0, 0.71875, 0.59375, 0.734375], [0.0, 0.734375, 0.578125, 0.75], [0.0, 0.75, 0.609375, 0.765625], [0.0, 0.765625, 0.578125, 0.78125], [0.0, 0.78125, 1.0, 1.0], [0.03125, 0.046875, 0.109375, 0.078125], [0.046875, 0.015625, 0.109375, 0.03125], [0.109375, 0.078125, 0.390625, 0.09375], [0.125, 0.015625, 0.171875, 0.0625], [0.125, 0.0625, 0.234375, 0.078125], [0.140625, 0.0, 0.171875, 0.015625], [0.1875, 0.0, 0.203125, 0.03125], [0.1875, 0.046875, 0.234375, 0.0625], [0.1875, 0.109375, 0.234375, 0.140625], [0.203125, 0.03125, 0.234375, 0.046875], [0.21875, 0.0, 0.28125, 0.015625], [0.21875, 0.015625, 0.234375, 0.03125], [0.21875, 0.40625, 0.265625, 0.4375], [0.234375, 0.390625, 0.25, 0.40625], [0.234375, 0.4375, 0.265625, 0.453125], [0.25, 0.046875, 0.3125, 0.0625], [0.25, 0.359375, 1.0, 0.375], [0.25, 0.453125, 0.265625, 0.46875], [0.265625, 0.015625, 0.28125, 0.03125], [0.265625, 0.03125, 0.296875, 0.046875], [0.265625, 0.0625, 0.375, 0.078125], [0.265625, 0.09375, 0.609375, 0.109375], [0.265625, 0.109375, 0.3125, 0.140625], [0.265625, 0.140625, 0.59375, 0.15625], [0.265625, 0.15625, 0.71875, 0.171875], [0.265625, 0.203125, 0.71875, 0.21875], [0.265625, 0.3125, 0.71875, 0.328125], [0.265625, 0.328125, 0.734375, 0.359375], [0.28125, 0.171875, 0.71875, 0.1875], [0.28125, 0.21875, 0.71875, 0.234375], [0.28125, 0.265625, 0.71875, 0.3125], [0.296875, 0.0, 0.3125, 0.03125], [0.296875, 0.375, 1.0, 0.390625], [0.296875, 0.453125, 1.0, 0.46875], [0.296875, 0.46875, 0.3125, 0.484375], [0.3125, 0.390625, 1.0, 0.453125], [0.328125, 0.0, 0.359375, 0.015625], [0.328125, 0.015625, 0.375, 0.0625], [0.328125, 0.109375, 0.609375, 0.125], [0.328125, 0.125, 0.59375, 0.140625], [0.328125, 0.46875, 1.0, 0.484375], [0.359375, 0.484375, 1.0, 0.5], [0.375, 0.5, 1.0, 0.515625], [0.390625, 0.0, 0.53125, 0.015625], [0.390625, 0.015625, 0.453125, 0.03125], [0.390625, 0.03125, 0.515625, 0.046875], [0.390625, 0.046875, 0.46875, 0.078125], [0.390625, 0.515625, 1.0, 0.546875], [0.40625, 0.078125, 0.5, 0.09375], [0.46875, 0.015625, 0.515625, 0.03125], [0.484375, 0.046875, 0.515625, 0.0625], [0.484375, 0.0625, 0.5, 0.078125], [0.515625, 0.078125, 0.609375, 0.09375], [0.53125, 0.046875, 0.609375, 0.078125], [0.546875, 0.0, 0.625, 0.046875], [0.59375, 0.65625, 0.625, 0.671875], [0.609375, 0.125, 0.734375, 0.140625], [0.609375, 0.140625, 0.71875, 0.15625], [0.609375, 0.734375, 0.640625, 0.75], [0.609375, 0.765625, 1.0, 0.78125], [0.625, 0.078125, 0.734375, 0.125], [0.625, 0.640625, 1.0, 0.65625], [0.625, 0.71875, 1.0, 0.734375], [0.640625, 0.0, 0.734375, 0.046875], [0.640625, 0.046875, 0.859375, 0.0625], [0.640625, 0.0625, 0.75, 0.078125], [0.640625, 0.65625, 1.0, 0.6875], [0.640625, 0.703125, 1.0, 0.71875], [0.65625, 0.6875, 1.0, 0.703125], [0.65625, 0.734375, 0.6875, 0.75], [0.671875, 0.609375, 0.6875, 0.640625], [0.671875, 0.75, 0.71875, 0.765625], [0.703125, 0.609375, 0.71875, 0.625], [0.703125, 0.625, 1.0, 0.640625], [0.703125, 0.734375, 1.0, 0.75], [0.734375, 0.171875, 0.765625, 0.234375], [0.734375, 0.25, 0.765625, 0.296875], [0.734375, 0.75, 1.0, 0.765625], [0.75, 0.609375, 1.0, 0.625], [0.765625, 0.0, 0.859375, 0.046875], [0.765625, 0.0625, 0.859375, 0.078125], [0.765625, 0.078125, 0.875, 0.125], [0.765625, 0.125, 0.890625, 0.140625], [0.765625, 0.328125, 1.0, 0.359375], [0.78125, 0.140625, 0.890625, 0.15625], [0.78125, 0.15625, 1.0, 0.234375], [0.78125, 0.25, 1.0, 0.328125], [0.875, 0.0, 0.953125, 0.046875], [0.890625, 0.046875, 0.96875, 0.078125], [0.890625, 0.078125, 0.984375, 0.09375], [0.890625, 0.09375, 1.0, 0.125], [0.90625, 0.125, 1.0, 0.15625], [0.96875, 0.0, 1.0, 0.015625], [0.984375, 0.015625, 1.0, 0.0625]]}], 'torso': [{'pagina': 17, 'paleta': [[123, 60, 90], [90, 36, 66]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54, 'uv': [[0.0, 0.0, 0.203125, 0.0625], [0.0, 0.0625, 0.1875, 0.078125], [0.0, 0.078125, 0.203125, 0.109375], [0.0, 0.109375, 0.1875, 0.1875], [0.0, 0.1875, 0.171875, 0.203125], [0.0, 0.203125, 0.1875, 0.21875], [0.0, 0.21875, 0.171875, 0.25], [0.0, 0.25, 0.15625, 0.296875], [0.0, 0.296875, 0.140625, 0.3125], [0.0, 0.3125, 0.421875, 0.328125], [0.0, 0.34375, 0.015625, 0.359375], [0.0, 0.359375, 0.03125, 0.375], [0.0, 0.375, 0.0625, 0.390625], [0.0, 0.390625, 0.265625, 0.421875], [0.0, 0.421875, 0.25, 0.453125], [0.0, 0.453125, 0.359375, 0.46875], [0.0, 0.46875, 0.34375, 0.484375], [0.0, 0.484375, 0.234375, 0.5625], [0.0, 0.5625, 0.171875, 0.59375], [0.0, 0.59375, 0.1875, 0.671875], [0.0, 0.671875, 1.0, 0.6875], [0.0, 0.6875, 0.171875, 0.765625], [0.0, 0.765625, 0.15625, 0.796875], [0.0, 0.796875, 0.140625, 0.8125], [0.0, 0.8125, 1.0, 0.828125], [0.0, 0.84375, 0.046875, 0.859375], [0.0, 0.859375, 0.0625, 0.875], [0.0, 0.875, 0.09375, 0.890625], [0.0, 0.890625, 0.234375, 0.90625], [0.0, 0.90625, 0.3125, 0.921875], [0.0, 0.921875, 0.15625, 0.9375], [0.0, 0.9375, 0.171875, 0.953125], [0.0, 0.953125, 1.0, 1.0], [0.015625, 0.328125, 0.234375, 0.34375], [0.015625, 0.828125, 0.03125, 0.84375], [0.046875, 0.34375, 0.15625, 0.359375], [0.0625, 0.828125, 0.9375, 0.84375], [0.078125, 0.359375, 0.171875, 0.375], [0.078125, 0.375, 0.265625, 0.390625], [0.078125, 0.84375, 0.921875, 0.859375], [0.109375, 0.859375, 0.15625, 0.875], [0.140625, 0.875, 0.1875, 0.890625], [0.171875, 0.34375, 0.1875, 0.359375], [0.171875, 0.921875, 0.3125, 0.9375], [0.1875, 0.234375, 0.21875, 0.25], [0.1875, 0.25, 0.203125, 0.265625], [0.1875, 0.296875, 0.40625, 0.3125], [0.1875, 0.71875, 0.265625, 0.734375], [0.1875, 0.734375, 0.25, 0.75], [0.1875, 0.75, 0.265625, 0.765625], [0.1875, 0.765625, 0.21875, 0.78125], [0.1875, 0.78125, 0.203125, 0.796875], [0.1875, 0.9375, 0.421875, 0.953125], [0.203125, 0.125, 0.21875, 0.140625], [0.203125, 0.140625, 0.25, 0.171875], [0.203125, 0.171875, 0.265625, 0.1875], [0.203125, 0.1875, 0.28125, 0.203125], [0.203125, 0.203125, 0.234375, 0.234375], [0.203125, 0.265625, 0.21875, 0.28125], [0.203125, 0.28125, 0.375, 0.296875], [0.203125, 0.34375, 0.21875, 0.359375], [0.203125, 0.5625, 0.75, 0.578125], [0.203125, 0.625, 0.265625, 0.640625], [0.203125, 0.65625, 0.75, 0.671875], [0.203125, 0.6875, 0.765625, 0.71875], [0.203125, 0.796875, 0.765625, 0.8125], [0.203125, 0.859375, 0.3125, 0.875], [0.21875, 0.578125, 0.75, 0.609375], [0.21875, 0.609375, 0.34375, 0.625], [0.234375, 0.25, 0.328125, 0.265625], [0.234375, 0.265625, 0.359375, 0.28125], [0.234375, 0.359375, 0.265625, 0.375], [0.25, 0.203125, 0.296875, 0.21875], [0.25, 0.21875, 0.3125, 0.234375], [0.25, 0.234375, 0.328125, 0.25], [0.25, 0.34375, 0.46875, 0.359375], [0.25, 0.78125, 0.734375, 0.796875], [0.25, 0.875, 0.265625, 0.890625], [0.265625, 0.0, 0.734375, 0.015625], [0.265625, 0.328125, 0.46875, 0.34375], [0.265625, 0.421875, 0.390625, 0.4375], [0.265625, 0.765625, 0.71875, 0.78125], [0.28125, 0.015625, 0.734375, 0.03125], [0.28125, 0.03125, 0.75, 0.078125], [0.28125, 0.359375, 0.453125, 0.375], [0.28125, 0.375, 0.4375, 0.390625], [0.28125, 0.390625, 0.421875, 0.40625], [0.28125, 0.40625, 0.40625, 0.421875], [0.28125, 0.4375, 0.375, 0.453125], [0.28125, 0.734375, 0.71875, 0.75], [0.28125, 0.75, 0.703125, 0.765625], [0.28125, 0.890625, 0.3125, 0.90625], [0.296875, 0.078125, 0.734375, 0.109375], [0.296875, 0.640625, 0.703125, 0.65625], [0.296875, 0.71875, 0.703125, 0.734375], [0.3125, 0.109375, 0.71875, 0.125], [0.328125, 0.125, 0.71875, 0.140625], [0.328125, 0.140625, 0.703125, 0.15625], [0.328125, 0.859375, 0.796875, 0.875], [0.328125, 0.875, 0.671875, 0.890625], [0.328125, 0.90625, 0.421875, 0.9375], [0.34375, 0.15625, 0.6875, 0.171875], [0.34375, 0.625, 0.65625, 0.640625], [0.34375, 0.890625, 0.671875, 0.90625], [0.359375, 0.171875, 0.6875, 0.1875], [0.359375, 0.609375, 0.390625, 0.625], [0.375, 0.1875, 0.765625, 0.203125], [0.40625, 0.203125, 0.765625, 0.21875], [0.421875, 0.21875, 0.734375, 0.234375], [0.421875, 0.46875, 0.515625, 0.484375], [0.4375, 0.234375, 0.734375, 0.25], [0.4375, 0.4375, 0.734375, 0.46875], [0.4375, 0.609375, 0.46875, 0.625], [0.4375, 0.90625, 0.5625, 0.953125], [0.453125, 0.421875, 0.734375, 0.4375], [0.46875, 0.25, 0.75, 0.265625], [0.46875, 0.40625, 1.0, 0.421875], [0.484375, 0.265625, 0.75, 0.28125], [0.484375, 0.390625, 0.734375, 0.40625], [0.5, 0.375, 0.921875, 0.390625], [0.515625, 0.359375, 0.78125, 0.375], [0.53125, 0.28125, 0.546875, 0.296875], [0.53125, 0.34375, 0.578125, 0.359375], [0.53125, 0.609375, 0.5625, 0.625], [0.5625, 0.28125, 0.75, 0.296875], [0.5625, 0.296875, 0.6875, 0.3125], [0.5625, 0.3125, 0.65625, 0.328125], [0.578125, 0.90625, 0.671875, 0.953125], [0.609375, 0.46875, 0.625, 0.484375], [0.609375, 0.609375, 0.640625, 0.625], [0.625, 0.328125, 0.640625, 0.34375], [0.65625, 0.34375, 0.75, 0.359375], [0.65625, 0.609375, 0.75, 0.625], [0.6875, 0.328125, 0.734375, 0.34375], [0.6875, 0.890625, 0.71875, 0.90625], [0.6875, 0.90625, 1.0, 0.921875], [0.6875, 0.921875, 0.8125, 0.9375], [0.6875, 0.9375, 0.796875, 0.953125], [0.703125, 0.296875, 0.78125, 0.3125], [0.703125, 0.3125, 1.0, 0.328125], [0.703125, 0.46875, 0.71875, 0.484375], [0.71875, 0.625, 0.75, 0.640625], [0.71875, 0.71875, 0.765625, 0.734375], [0.734375, 0.734375, 0.765625, 0.765625], [0.734375, 0.875, 0.75, 0.90625], [0.75, 0.15625, 0.765625, 0.171875], [0.75, 0.171875, 1.0, 0.1875], [0.75, 0.21875, 0.765625, 0.234375], [0.75, 0.390625, 1.0, 0.40625], [0.75, 0.421875, 1.0, 0.4375], [0.75, 0.4375, 0.765625, 0.453125], [0.75, 0.765625, 0.78125, 0.78125], [0.765625, 0.328125, 0.984375, 0.34375], [0.765625, 0.5, 1.0, 0.609375], [0.765625, 0.890625, 1.0, 0.90625], [0.78125, 0.109375, 1.0, 0.171875], [0.78125, 0.1875, 1.0, 0.234375], [0.78125, 0.34375, 0.796875, 0.359375], [0.78125, 0.609375, 1.0, 0.671875], [0.78125, 0.6875, 1.0, 0.734375], [0.796875, 0.0, 1.0, 0.109375], [0.796875, 0.234375, 1.0, 0.3125], [0.796875, 0.484375, 1.0, 0.5], [0.796875, 0.734375, 1.0, 0.8125], [0.8125, 0.34375, 0.828125, 0.359375], [0.8125, 0.453125, 1.0, 0.484375], [0.8125, 0.875, 0.875, 0.890625], [0.8125, 0.9375, 1.0, 0.953125], [0.828125, 0.359375, 0.921875, 0.375], [0.828125, 0.4375, 1.0, 0.453125], [0.828125, 0.859375, 0.90625, 0.875], [0.828125, 0.921875, 1.0, 0.9375], [0.84375, 0.34375, 0.953125, 0.359375], [0.90625, 0.875, 1.0, 0.890625], [0.9375, 0.375, 1.0, 0.390625], [0.9375, 0.859375, 1.0, 0.875], [0.953125, 0.84375, 1.0, 0.859375], [0.96875, 0.359375, 1.0, 0.375], [0.96875, 0.828125, 0.984375, 0.84375], [0.984375, 0.34375, 1.0, 0.359375]]}]}},
 '5673df5fcc0e69ecb95ecce66ec688e8f60ed8e43e8ccc0c220fab28736ccceb': {'sha256': '5673df5fcc0e69ecb95ecce66ec688e8f60ed8e43e8ccc0c220fab28736ccceb', 'nombre': 'Nácar · Corona · Brazal forma 0', 'reservadas': [], 'zonas': {'armadura': [{'pagina': 17, 'paleta': [[231, 170, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'casco': [{'pagina': 16, 'paleta': [[57, 69, 181], [148, 170, 247], [24, 32, 107]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'piel': [{'pagina': 0, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 7, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 12, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 18, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}]}},
 '9a5e1576a3a3233b875822b38ed4e1871068e6afafa688728124ed8924b4a638': {'sha256': '9a5e1576a3a3233b875822b38ed4e1871068e6afafa688728124ed8924b4a638', 'nombre': 'APEX · Coraza forma 0', 'reservadas': [4, 7, 12, 17], 'zonas': {'placas': [{'pagina': 16, 'paleta': [[181, 73, 74]], 'distancia_rgb': 16, 'desvio_croma': 0.075, 'brillo_min': 54}]}},
 '88a67d241fb2baeee01f8795da327856cf2fb30f05406dc5967accb398cc0546': {'sha256': '88a67d241fb2baeee01f8795da327856cf2fb30f05406dc5967accb398cc0546', 'nombre': 'Lirien · Guardián forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[206, 142, 82], [214, 150, 66], [90, 65, 41]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[132, 166, 206]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[123, 158, 198], [82, 109, 140]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}},
 'ee1c6caf62e1a4f70952ec7fcb83bafaf02358e620a152b625cb3c0c58a85e6e': {'sha256': 'ee1c6caf62e1a4f70952ec7fcb83bafaf02358e620a152b625cb3c0c58a85e6e', 'nombre': 'Lirien · Aprendiz forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[189, 40, 66], [198, 44, 49], [82, 16, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[165, 182, 214]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[148, 170, 206], [99, 117, 148]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}},
 '0834b28922b518d32e76514f08f5da482a4c21dc3efb0e1ef99a9ccc21e3cf53': {'sha256': '0834b28922b518d32e76514f08f5da482a4c21dc3efb0e1ef99a9ccc21e3cf53', 'nombre': 'Lirien · Aprendiz verde forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[222, 125, 66], [231, 134, 49], [99, 56, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[132, 174, 123]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[115, 162, 115], [82, 113, 82]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}},
 'aba72b01f0c3fa860f2a73870dfd65a39ffbc79dda859a0c688b8370308f6378': {'sha256': 'aba72b01f0c3fa860f2a73870dfd65a39ffbc79dda859a0c688b8370308f6378', 'nombre': 'Aster · Fusión forma 0', 'reservadas': [], 'zonas': {'mangas': [{'pagina': 7, 'paleta': [[74, 69, 74]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0}], 'pantalon': [{'pagina': 14, 'paleta': [[66, 65, 74], [41, 44, 57]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.045}]}},
 '3b7c4d91e6a72469589591c3b7a784653fcf957a5ee97443ec11632eea359240': {'sha256': '3b7c4d91e6a72469589591c3b7a784653fcf957a5ee97443ec11632eea359240', 'nombre': 'Aster · Supremo forma 0', 'reservadas': [], 'zonas': {'mangas': [{'pagina': 7, 'paleta': [[115, 93, 173]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[33, 85, 148], [16, 60, 107]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}},
 'a733f73b7387eec71d92c47854e093ddbcdbb670d01af8913c8752ae6002d156': {'sha256': 'a733f73b7387eec71d92c47854e093ddbcdbb670d01af8913c8752ae6002d156', 'nombre': 'Lirien forma 0', 'reservadas': [], 'zonas': {'mangas': [{'pagina': 7, 'paleta': [[115, 93, 173]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[33, 85, 148], [16, 60, 107]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}},
 'c52a3713e7ee77b15c89b2a858e4de22150c6358a1f71c223129c4bc01a05eb9': {'sha256': 'c52a3713e7ee77b15c89b2a858e4de22150c6358a1f71c223129c4bc01a05eb9', 'nombre': 'Lirien · Fusión forma 0', 'reservadas': [], 'zonas': {'mangas': [{'pagina': 7, 'paleta': [[74, 69, 74]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0}], 'pantalon': [{'pagina': 14, 'paleta': [[66, 65, 74], [41, 44, 57]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.045}]}},
})


# Perfiles revalidados por material y topología.
PERFILES.update({'8545223bb6be70c5c4d2dc8dfec7d954ed0ae564ebfe310ad5111131bf32a036': {'sha256': '8545223bb6be70c5c4d2dc8dfec7d954ed0ae564ebfe310ad5111131bf32a036', 'nombre': 'Aster forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 14, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[189, 40, 66], [198, 44, 49], [82, 16, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, '968632fcd86c50916e31c7b4544148e5ed5681597e9f92ea90f49e2042c469d5': {'sha256': '968632fcd86c50916e31c7b4544148e5ed5681597e9f92ea90f49e2042c469d5', 'nombre': 'Aster · Guardián forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 14, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[206, 142, 82], [214, 150, 66], [90, 65, 41]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, 'ce99446e5acee410a7e1c3119181875a037a528196ab481c902d4e78cb92956c': {'sha256': 'ce99446e5acee410a7e1c3119181875a037a528196ab481c902d4e78cb92956c', 'nombre': 'Aster · Aprendiz verde forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 14, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[222, 125, 66], [231, 134, 49], [99, 56, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, '746a82a71b58a52ebb22d03e4bcaa4fb8893c8d43635f2bf8c74dc508251b6ec': {'sha256': '746a82a71b58a52ebb22d03e4bcaa4fb8893c8d43635f2bf8c74dc508251b6ec', 'nombre': 'Lirien · Guardián forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 14, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[206, 142, 82], [214, 150, 66], [90, 65, 41]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, '26826e7c4cf7e36d1376dc834b022219eafc1cfe7838de1016625abf473f8082': {'sha256': '26826e7c4cf7e36d1376dc834b022219eafc1cfe7838de1016625abf473f8082', 'nombre': 'Lirien · Aprendiz forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 14, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[189, 40, 66], [198, 44, 49], [82, 16, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, 'c7bc9b92e5ee6fd087b9340b2b9a76542eee26f027db776db24e2d7d6502f636': {'sha256': 'c7bc9b92e5ee6fd087b9340b2b9a76542eee26f027db776db24e2d7d6502f636', 'nombre': 'Lirien · Aprendiz verde forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 14, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[222, 125, 66], [231, 134, 49], [99, 56, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}})

# Zonas con textura nueva, auditadas por zonas_nuevas.py.
PERFILES.update({'8545223bb6be70c5c4d2dc8dfec7d954ed0ae564ebfe310ad5111131bf32a036': {'sha256': '8545223bb6be70c5c4d2dc8dfec7d954ed0ae564ebfe310ad5111131bf32a036', 'nombre': 'Aster forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[189, 40, 66], [198, 44, 49], [82, 16, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[165, 182, 214]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[148, 170, 206], [99, 117, 148]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, '968632fcd86c50916e31c7b4544148e5ed5681597e9f92ea90f49e2042c469d5': {'sha256': '968632fcd86c50916e31c7b4544148e5ed5681597e9f92ea90f49e2042c469d5', 'nombre': 'Aster · Guardián forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[206, 142, 82], [214, 150, 66], [90, 65, 41]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[132, 166, 206]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[123, 158, 198], [82, 109, 140]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, 'ce99446e5acee410a7e1c3119181875a037a528196ab481c902d4e78cb92956c': {'sha256': 'ce99446e5acee410a7e1c3119181875a037a528196ab481c902d4e78cb92956c', 'nombre': 'Aster · Aprendiz verde forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[222, 125, 66], [231, 134, 49], [99, 56, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[132, 174, 123]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[115, 162, 115], [82, 113, 82]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, 'ad602848cf6fc4f44cc1679435752e605b327dc1f9225011d1d330a7a85d3def': {'sha256': 'ad602848cf6fc4f44cc1679435752e605b327dc1f9225011d1d330a7a85d3def', 'nombre': 'Aster · Fusión forma 0', 'reservadas': [], 'zonas': {'mangas': [{'pagina': 7, 'paleta': [[74, 69, 74]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0}], 'pantalon': [{'pagina': 14, 'paleta': [[66, 65, 74], [41, 44, 57]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.045}]}}, 'e0fc751415e6451c5ef91491191b113a576cdb2dfd9e9c98c03e31bec2fec044': {'sha256': 'e0fc751415e6451c5ef91491191b113a576cdb2dfd9e9c98c03e31bec2fec044', 'nombre': 'Aster · Supremo forma 0', 'reservadas': [], 'zonas': {'mangas': [{'pagina': 7, 'paleta': [[115, 93, 173]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[33, 85, 148], [16, 60, 107]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, '3fe7a83822acaf38356ba1e7893ab1cf31a92738ea29bbfa22bf3d48772d5635': {'sha256': '3fe7a83822acaf38356ba1e7893ab1cf31a92738ea29bbfa22bf3d48772d5635', 'nombre': 'Lirien forma 0', 'reservadas': [], 'zonas': {'mangas': [{'pagina': 7, 'paleta': [[115, 93, 173]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[33, 85, 148], [16, 60, 107]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, '746a82a71b58a52ebb22d03e4bcaa4fb8893c8d43635f2bf8c74dc508251b6ec': {'sha256': '746a82a71b58a52ebb22d03e4bcaa4fb8893c8d43635f2bf8c74dc508251b6ec', 'nombre': 'Lirien · Guardián forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[206, 142, 82], [214, 150, 66], [90, 65, 41]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[132, 166, 206]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[123, 158, 198], [82, 109, 140]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, '26826e7c4cf7e36d1376dc834b022219eafc1cfe7838de1016625abf473f8082': {'sha256': '26826e7c4cf7e36d1376dc834b022219eafc1cfe7838de1016625abf473f8082', 'nombre': 'Lirien · Aprendiz forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[189, 40, 66], [198, 44, 49], [82, 16, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[165, 182, 214]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[148, 170, 206], [99, 117, 148]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, 'c7bc9b92e5ee6fd087b9340b2b9a76542eee26f027db776db24e2d7d6502f636': {'sha256': 'c7bc9b92e5ee6fd087b9340b2b9a76542eee26f027db776db24e2d7d6502f636', 'nombre': 'Lirien · Aprendiz verde forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[222, 125, 66], [231, 134, 49], [99, 56, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[132, 174, 123]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[115, 162, 115], [82, 113, 82]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, '9dad903d45e7dd855defe4466951f179889dd6ed00c20a7987308806397137e6': {'sha256': '9dad903d45e7dd855defe4466951f179889dd6ed00c20a7987308806397137e6', 'nombre': 'Lirien · Fusión forma 0', 'reservadas': [], 'zonas': {'mangas': [{'pagina': 7, 'paleta': [[74, 69, 74]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0}], 'pantalon': [{'pagina': 14, 'paleta': [[66, 65, 74], [41, 44, 57]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.045}]}}})


# Perfiles revalidados por material y topología.
PERFILES.update({'adcbdc6ae06e2200bdfc88f2c4a0dfdf5b53c1e7e1aac24c5c8adc028ae11a6f': {'sha256': 'adcbdc6ae06e2200bdfc88f2c4a0dfdf5b53c1e7e1aac24c5c8adc028ae11a6f', 'nombre': 'Nimba forma 0', 'reservadas': [], 'zonas': {'adorno': [{'pagina': 0, 'paleta': [[222, 65, 66], [165, 40, 49]], 'distancia_rgb': 25, 'desvio_croma': 0.09}], 'ojos': [{'pagina': 12, 'paleta': [[247, 48, 41]], 'distancia_rgb': 16, 'desvio_croma': 0.06, 'saturacion_min': 0.6, 'uv': [[0.1484375, 0.1640625, 0.1875, 0.203125], [0.1484375, 0.6484375, 0.1875, 0.6875], [0.15625, 0.90625, 0.1875, 0.9453125], [0.3125, 0.1640625, 0.3515625, 0.203125], [0.3125, 0.6484375, 0.3515625, 0.6875], [0.3125, 0.90625, 0.34375, 0.9453125], [0.6484375, 0.4140625, 0.6875, 0.453125], [0.6484375, 0.6640625, 0.6875, 0.703125], [0.6484375, 0.9140625, 0.6875, 0.953125], [0.8125, 0.4140625, 0.8515625, 0.453125], [0.8125, 0.6640625, 0.8515625, 0.703125], [0.8125, 0.9140625, 0.8515625, 0.953125]]}], 'panuelo': [{'pagina': 6, 'paleta': [[198, 81, 181], [156, 52, 140], [115, 36, 107]], 'distancia_rgb': 25, 'desvio_croma': 0.07}]}}})

# Zonas con textura nueva, auditadas por zonas_nuevas.py.
PERFILES.update({'adcbdc6ae06e2200bdfc88f2c4a0dfdf5b53c1e7e1aac24c5c8adc028ae11a6f': {'sha256': 'adcbdc6ae06e2200bdfc88f2c4a0dfdf5b53c1e7e1aac24c5c8adc028ae11a6f', 'nombre': 'Nimba forma 0', 'reservadas': [], 'zonas': {'adorno': [{'pagina': 0, 'paleta': [[222, 65, 66], [165, 40, 49]], 'distancia_rgb': 25, 'desvio_croma': 0.09}], 'ojos': [{'pagina': 12, 'paleta': [[247, 48, 41]], 'distancia_rgb': 16, 'desvio_croma': 0.06, 'saturacion_min': 0.6, 'uv': [[0.1484375, 0.1640625, 0.1875, 0.203125], [0.1484375, 0.6484375, 0.1875, 0.6875], [0.15625, 0.90625, 0.1875, 0.9453125], [0.3125, 0.1640625, 0.3515625, 0.203125], [0.3125, 0.6484375, 0.3515625, 0.6875], [0.3125, 0.90625, 0.34375, 0.9453125], [0.6484375, 0.4140625, 0.6875, 0.453125], [0.6484375, 0.6640625, 0.6875, 0.703125], [0.6484375, 0.9140625, 0.6875, 0.953125], [0.8125, 0.4140625, 0.8515625, 0.453125], [0.8125, 0.6640625, 0.8515625, 0.703125], [0.8125, 0.9140625, 0.8515625, 0.953125]]}], 'panuelo': [{'pagina': 6, 'paleta': [[198, 81, 181], [156, 52, 140], [115, 36, 107]], 'distancia_rgb': 25, 'desvio_croma': 0.07}], 'piel': [{'pagina': 4, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 12, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 13, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 14, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}], 'torso': [{'pagina': 14, 'paleta': [[66, 113, 140], [44, 75, 93]], 'distancia_rgb': 25, 'desvio_croma': 0.09}]}}})

# PULIDO-C: camiseta de Alisio y abdomen de Nacar.
PERFILES.update({'0c94af935751503932d4000089fa2aa311afd51a8e0ac0b45635b11de761f4c7': {'sha256': '0c94af935751503932d4000089fa2aa311afd51a8e0ac0b45635b11de761f4c7', 'nombre': 'Nácar · Brazal forma 0', 'reservadas': [], 'zonas': {'armadura': [{'pagina': 10, 'paleta': [[231, 170, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'casco': [{'pagina': 7, 'paleta': [[24, 150, 132], [8, 81, 82], [140, 239, 206]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'piel': [{'pagina': 2, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 4, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 6, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 10, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 11, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12, 'uv': [[0, 0, 1, 0.262], [0.566, 0, 1, 1], [0, 0.768, 1, 1]]}]}}, '12fa5121dc3b0d56954b3e5de2dcd721313decac479d747e6cfcdfcbbf553d69': {'sha256': '12fa5121dc3b0d56954b3e5de2dcd721313decac479d747e6cfcdfcbbf553d69', 'nombre': 'Nácar · Corona forma 0', 'reservadas': [], 'zonas': {'armadura': [{'pagina': 17, 'paleta': [[231, 170, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'casco': [{'pagina': 16, 'paleta': [[57, 69, 181], [148, 170, 247], [24, 32, 107]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'piel': [{'pagina': 0, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 7, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 12, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 17, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 18, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}]}}, '1606fb2b5b062d5bb89e00472f53678bac2f70992ca458b079d02800cb26c0c3': {'sha256': '1606fb2b5b062d5bb89e00472f53678bac2f70992ca458b079d02800cb26c0c3', 'nombre': 'Nácar · Quilla forma 0', 'reservadas': [4, 10, 11], 'zonas': {'armadura': [{'pagina': 17, 'paleta': [[231, 170, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'casco': [{'pagina': 16, 'paleta': [[57, 69, 181], [24, 32, 107], [148, 170, 247]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'piel': [{'pagina': 0, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 7, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 12, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 17, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 18, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}]}}, '2052ddd32be09f5b868ed3d88419fe839adcf2f7e49af104eac3756bdcd5ed56': {'sha256': '2052ddd32be09f5b868ed3d88419fe839adcf2f7e49af104eac3756bdcd5ed56', 'nombre': 'Nácar 27', 'zonas': {'casco': [{'pagina': 7, 'paleta': [[24, 150, 132], [8, 81, 82], [140, 239, 206]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'armadura': [{'pagina': 10, 'paleta': [[231, 170, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'piel': [{'pagina': 2, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 4, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 6, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 10, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 11, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12, 'uv': [[0, 0, 1, 0.262], [0.566, 0, 1, 1], [0, 0.768, 1, 1]]}]}, 'reservadas': []}, '2e19ca0a3adba86ff521d6437085c925a7fa416738f12b2c262d01286ac7b59c': {'sha256': '2e19ca0a3adba86ff521d6437085c925a7fa416738f12b2c262d01286ac7b59c', 'nombre': 'Alisio · Brazales forma 0', 'reservadas': [], 'zonas': {'brazales': [{'pagina': 5, 'paleta': [[33, 146, 140]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'pantalon': [{'pagina': 4, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'adornos': [{'pagina': 13, 'paleta': [[33, 146, 140]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 5, 'uv': [[0, 0, 1, 0.1641]]}]}}, '3182a17721274f5f09ff7e0db7b33518ca31d9b8d70f106ec4dd7672a8bd53f1': {'sha256': '3182a17721274f5f09ff7e0db7b33518ca31d9b8d70f106ec4dd7672a8bd53f1', 'nombre': 'Alisio · Brazales forma 3', 'reservadas': [1, 2, 3, 4, 7, 8, 12, 14, 15], 'zonas': {'brazales': [{'pagina': 13, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'adornos': [{'pagina': 6, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 6}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13, 'uv': [[0, 0, 1, 0.1641]]}]}}, '435f823a694adce050ccee527fd121973f5b937cf66f7aeb62b944d48bcbb933': {'sha256': '435f823a694adce050ccee527fd121973f5b937cf66f7aeb62b944d48bcbb933', 'nombre': 'Alisio forma 0', 'reservadas': [], 'zonas': {'brazales': [{'pagina': 5, 'paleta': [[33, 146, 140]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'pantalon': [{'pagina': 4, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'adornos': [{'pagina': 13, 'paleta': [[33, 146, 140]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 5, 'uv': [[0, 0, 1, 0.1641]]}]}}, '45eb59424c3caf8cd4ba2e6ab99a1514ab056453e8f6fcd5c6cbec5f54aece37': {'sha256': '45eb59424c3caf8cd4ba2e6ab99a1514ab056453e8f6fcd5c6cbec5f54aece37', 'nombre': 'Nácar · Placa lisa forma 0', 'reservadas': [4, 10, 11], 'zonas': {'armadura': [{'pagina': 17, 'paleta': [[231, 170, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'casco': [{'pagina': 16, 'paleta': [[82, 52, 231], [41, 24, 132], [148, 170, 247]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'piel': [{'pagina': 0, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 7, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 12, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 17, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 18, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}]}}, '5673df5fcc0e69ecb95ecce66ec688e8f60ed8e43e8ccc0c220fab28736ccceb': {'sha256': '5673df5fcc0e69ecb95ecce66ec688e8f60ed8e43e8ccc0c220fab28736ccceb', 'nombre': 'Nácar · Corona · Brazal forma 0', 'reservadas': [], 'zonas': {'armadura': [{'pagina': 17, 'paleta': [[231, 170, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'casco': [{'pagina': 16, 'paleta': [[57, 69, 181], [148, 170, 247], [24, 32, 107]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'piel': [{'pagina': 0, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 7, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 12, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 17, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 18, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}]}}, '717eb74ee31e7db70f207e243b87846424a59440af1b5697e7d5414105ac50da': {'sha256': '717eb74ee31e7db70f207e243b87846424a59440af1b5697e7d5414105ac50da', 'nombre': 'Alisio · Brazales forma 4', 'reservadas': [0, 1, 2, 7, 10, 14, 15, 17, 18], 'zonas': {'brazales': [{'paleta': [[198, 174, 198]], 'distancia_rgb': 14, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.09, 'pagina': 5}], 'pantalon': [{'paleta': [[255, 255, 255], [228, 225, 228]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 4, 'uv': [[0, 0, 1, 0.6875]]}], 'adornos': [{'paleta': [[198, 174, 198]], 'distancia_rgb': 14, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.09, 'pagina': 13}], 'torso': [{'paleta': [[255, 255, 255], [228, 225, 228]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13}, {'paleta': [[255, 255, 255], [228, 225, 228]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 5, 'uv': [[0, 0, 1, 0.1641]]}]}}, '7f9b4936b4c137c06b4b373f65aa3f17eccb36e74065d7aa4431546c0d120e72': {'sha256': '7f9b4936b4c137c06b4b373f65aa3f17eccb36e74065d7aa4431546c0d120e72', 'nombre': 'Nácar · Ranuras forma 0', 'reservadas': [0], 'zonas': {'armadura': [{'pagina': 10, 'paleta': [[231, 170, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'casco': [{'pagina': 7, 'paleta': [[41, 117, 165], [16, 65, 107], [181, 190, 255]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'piel': [{'pagina': 2, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 4, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 6, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 10, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 11, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12, 'uv': [[0, 0, 1, 0.262], [0.566, 0, 1, 1], [0, 0.768, 1, 1]]}]}}, '83b1033e6d93b650239d5d38a9c7ed8f6a1283c8c442f3aa7e0dde18dec1da41': {'sha256': '83b1033e6d93b650239d5d38a9c7ed8f6a1283c8c442f3aa7e0dde18dec1da41', 'nombre': 'Nácar · Abierto forma 0', 'reservadas': [0], 'zonas': {'armadura': [{'pagina': 10, 'paleta': [[231, 170, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'casco': [{'pagina': 7, 'paleta': [[24, 150, 132], [8, 81, 82], [140, 239, 206]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'piel': [{'pagina': 2, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 4, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 6, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 10, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 11, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12, 'uv': [[0, 0, 1, 0.262], [0.566, 0, 1, 1], [0, 0.768, 1, 1]]}]}}, '905c00caf9b5172365a8b7db20bc734e8a8effae3f180006806531709e21a8e1': {'sha256': '905c00caf9b5172365a8b7db20bc734e8a8effae3f180006806531709e21a8e1', 'nombre': 'Alisio forma 3', 'reservadas': [1, 2, 3, 4, 7, 8, 12, 14, 15], 'zonas': {'brazales': [{'pagina': 13, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'adornos': [{'pagina': 6, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 6}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13, 'uv': [[0, 0, 1, 0.1641]]}]}}, '980c8f87a0d3b87d4360225e2a9be02734e623bb92e494411aec08f8da9c6f28': {'sha256': '980c8f87a0d3b87d4360225e2a9be02734e623bb92e494411aec08f8da9c6f28', 'nombre': 'Alisio forma 1', 'reservadas': [1, 3, 4, 6, 7, 12, 15, 16, 17], 'zonas': {'brazales': [{'pagina': 2, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'adornos': [{'pagina': 14, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 14}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 2, 'uv': [[0, 0, 1, 0.1641]]}]}}, 'abe6df721ed345de6319fbbbfed13aa397c84caf627d7d8c3b271fc5a1e7efba': {'sha256': 'abe6df721ed345de6319fbbbfed13aa397c84caf627d7d8c3b271fc5a1e7efba', 'nombre': 'Alisio · Brazales forma 2', 'reservadas': [0, 1, 6, 8, 9, 13, 16, 17, 18], 'zonas': {'brazales': [{'pagina': 4, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 2, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'adornos': [{'pagina': 15, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 15}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 4, 'uv': [[0, 0, 1, 0.1641]]}]}}, 'c78bf3c396ec25cd4bbcfbc0d7b8a75a809b0e60bc2f89503d7198b69652b1af': {'sha256': 'c78bf3c396ec25cd4bbcfbc0d7b8a75a809b0e60bc2f89503d7198b69652b1af', 'nombre': 'Alisio forma 4', 'reservadas': [0, 1, 2, 7, 10, 14, 15, 17, 18], 'zonas': {'brazales': [{'paleta': [[198, 174, 198]], 'distancia_rgb': 14, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.09, 'pagina': 5}], 'pantalon': [{'paleta': [[255, 255, 255], [228, 225, 228]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 4, 'uv': [[0, 0, 1, 0.6875]]}], 'adornos': [{'paleta': [[198, 174, 198]], 'distancia_rgb': 14, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.09, 'pagina': 13}], 'torso': [{'paleta': [[255, 255, 255], [228, 225, 228]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13}, {'paleta': [[255, 255, 255], [228, 225, 228]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 5, 'uv': [[0, 0, 1, 0.1641]]}]}}, 'eaa0b150f1877e5ccb8078903b34ea6802bd0b8bd7a7712b6bee870bd68ede84': {'sha256': 'eaa0b150f1877e5ccb8078903b34ea6802bd0b8bd7a7712b6bee870bd68ede84', 'nombre': 'Alisio · Brazales forma 1', 'reservadas': [1, 3, 4, 6, 7, 12, 15, 16, 17], 'zonas': {'brazales': [{'pagina': 2, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'adornos': [{'pagina': 14, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 14}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 2, 'uv': [[0, 0, 1, 0.1641]]}]}}, 'ec1c4d4b2fc050ffcd9789b79b86671c50dc2eb06b528c97cbca756ba6ea7fd6': {'sha256': 'ec1c4d4b2fc050ffcd9789b79b86671c50dc2eb06b528c97cbca756ba6ea7fd6', 'nombre': 'Alisio forma 2', 'reservadas': [0, 1, 6, 8, 9, 13, 16, 17, 18], 'zonas': {'brazales': [{'pagina': 4, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 2, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'adornos': [{'pagina': 15, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 15}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 4, 'uv': [[0, 0, 1, 0.1641]]}]}}})

# ASTRA27. Mismas texturas, ajustes de geometría y perfiles HD.
PERFILES.update({'d260614665fc2cb685d0c2c8460f73acad7ab10a9b127a38dc47828155502840': {'sha256': 'd260614665fc2cb685d0c2c8460f73acad7ab10a9b127a38dc47828155502840', 'nombre': 'Aster forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[189, 40, 66], [198, 44, 49], [82, 16, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[165, 182, 214]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[148, 170, 206], [99, 117, 148]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, 'b69e5dc903961f812e18149bdd6cf513cf9c164d3f117db263a8ebff91161320': {'sha256': 'b69e5dc903961f812e18149bdd6cf513cf9c164d3f117db263a8ebff91161320', 'nombre': 'Aster · Guardián forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[206, 142, 82], [214, 150, 66], [90, 65, 41]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[132, 166, 206]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[123, 158, 198], [82, 109, 140]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, 'bc9eb66786a00b846a969d0022b4a3239a3bb9aca31757ba62c7324696741fb5': {'sha256': 'bc9eb66786a00b846a969d0022b4a3239a3bb9aca31757ba62c7324696741fb5', 'nombre': 'Aster · Aprendiz verde forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[222, 125, 66], [231, 134, 49], [99, 56, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[132, 174, 123]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[115, 162, 115], [82, 113, 82]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, '18a4e5372f57cfe0e4b16ab4c64c06873235d969478981154186abff822d9cee': {'sha256': '18a4e5372f57cfe0e4b16ab4c64c06873235d969478981154186abff822d9cee', 'nombre': 'Aster · Fusión forma 0', 'reservadas': [], 'zonas': {'mangas': [{'pagina': 7, 'paleta': [[74, 69, 74]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0}], 'pantalon': [{'pagina': 14, 'paleta': [[66, 65, 74], [41, 44, 57]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.045}]}}, '8652ab3c9673cbc13d295a18a9cf02293b3cf95b729cd5024e376158b8af2dcf': {'sha256': '8652ab3c9673cbc13d295a18a9cf02293b3cf95b729cd5024e376158b8af2dcf', 'nombre': 'Aster · Supremo forma 0', 'reservadas': [], 'zonas': {'mangas': [{'pagina': 7, 'paleta': [[115, 93, 173]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[33, 85, 148], [16, 60, 107]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, 'b53ed73ea6736c609bd4e42a876d2e934cb72f8964f30e4c6c5709d0f3a2ca2d': {'sha256': 'b53ed73ea6736c609bd4e42a876d2e934cb72f8964f30e4c6c5709d0f3a2ca2d', 'nombre': 'Lirien forma 0', 'reservadas': [], 'zonas': {'mangas': [{'pagina': 7, 'paleta': [[115, 93, 173]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[33, 85, 148], [16, 60, 107]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, '07b94a5d6b1e3e10626810c01f589975a9e28708160bd1a9e3804f12c546374d': {'sha256': '07b94a5d6b1e3e10626810c01f589975a9e28708160bd1a9e3804f12c546374d', 'nombre': 'Lirien · Guardián forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[206, 142, 82], [214, 150, 66], [90, 65, 41]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[132, 166, 206]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[123, 158, 198], [82, 109, 140]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, 'de975e41bd7e1d51a67dfbd1c4113d7d6467e58ca584d7ddc4e852cfa99521cd': {'sha256': 'de975e41bd7e1d51a67dfbd1c4113d7d6467e58ca584d7ddc4e852cfa99521cd', 'nombre': 'Lirien · Aprendiz forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[189, 40, 66], [198, 44, 49], [82, 16, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[165, 182, 214]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[148, 170, 206], [99, 117, 148]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, '64b86b8242019a966f302c263c637e2e6ce802f6f3e9117e0cbedf77bd9f82ee': {'sha256': '64b86b8242019a966f302c263c637e2e6ce802f6f3e9117e0cbedf77bd9f82ee', 'nombre': 'Lirien · Aprendiz verde forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[222, 125, 66], [231, 134, 49], [99, 56, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[132, 174, 123]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[115, 162, 115], [82, 113, 82]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, '6e3aba8e4ed319748154ed15b149860c074535e3255b3a97844ac062ffda8b81': {'sha256': '6e3aba8e4ed319748154ed15b149860c074535e3255b3a97844ac062ffda8b81', 'nombre': 'Lirien · Fusión forma 0', 'reservadas': [], 'zonas': {'mangas': [{'pagina': 7, 'paleta': [[74, 69, 74]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0}], 'pantalon': [{'pagina': 14, 'paleta': [[66, 65, 74], [41, 44, 57]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.045}]}}, '3c4cb78c792d6409d339a799568e86a6231299a8014e19cae1cf7206132510c0': {'sha256': '3c4cb78c792d6409d339a799568e86a6231299a8014e19cae1cf7206132510c0', 'nombre': 'Nimba forma 0', 'reservadas': [], 'zonas': {'adorno': [{'pagina': 0, 'paleta': [[222, 65, 66], [165, 40, 49]], 'distancia_rgb': 25, 'desvio_croma': 0.09}], 'ojos': [{'pagina': 12, 'paleta': [[247, 48, 41]], 'distancia_rgb': 16, 'desvio_croma': 0.06, 'saturacion_min': 0.6, 'uv': [[0.1484375, 0.1640625, 0.1875, 0.203125], [0.1484375, 0.6484375, 0.1875, 0.6875], [0.15625, 0.90625, 0.1875, 0.9453125], [0.3125, 0.1640625, 0.3515625, 0.203125], [0.3125, 0.6484375, 0.3515625, 0.6875], [0.3125, 0.90625, 0.34375, 0.9453125], [0.6484375, 0.4140625, 0.6875, 0.453125], [0.6484375, 0.6640625, 0.6875, 0.703125], [0.6484375, 0.9140625, 0.6875, 0.953125], [0.8125, 0.4140625, 0.8515625, 0.453125], [0.8125, 0.6640625, 0.8515625, 0.703125], [0.8125, 0.9140625, 0.8515625, 0.953125]]}], 'panuelo': [{'pagina': 6, 'paleta': [[198, 81, 181], [156, 52, 140], [115, 36, 107]], 'distancia_rgb': 25, 'desvio_croma': 0.07}], 'piel': [{'pagina': 4, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 12, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 13, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 14, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}], 'torso': [{'pagina': 14, 'paleta': [[66, 113, 140], [44, 75, 93]], 'distancia_rgb': 25, 'desvio_croma': 0.09}]}}, '1fe3a3fc39ef42cd849e5eee946efeb38e5175ca64608e5b65ca9ba1df159b2a': {'sha256': '1fe3a3fc39ef42cd849e5eee946efeb38e5175ca64608e5b65ca9ba1df159b2a', 'nombre': 'Nimba 24', 'zonas': {'torso': [{'pagina': 14, 'paleta': [[66, 113, 140], [44, 75, 93]], 'distancia_rgb': 25, 'desvio_croma': 0.09}], 'panuelo': [{'pagina': 6, 'paleta': [[198, 81, 181], [156, 52, 140], [115, 36, 107]], 'distancia_rgb': 25, 'desvio_croma': 0.07}], 'adorno': [{'pagina': 0, 'paleta': [[222, 65, 66], [165, 40, 49]], 'distancia_rgb': 25, 'desvio_croma': 0.09}], 'piel': [{'pagina': 4, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 12, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 13, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 14, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}], 'ojos': [{'pagina': 12, 'paleta': [[247, 48, 41]], 'distancia_rgb': 16, 'desvio_croma': 0.06, 'saturacion_min': 0.6, 'uv': [[0.1484375, 0.1640625, 0.1875, 0.203125], [0.1484375, 0.6484375, 0.1875, 0.6875], [0.15625, 0.90625, 0.1875, 0.9453125], [0.3125, 0.1640625, 0.3515625, 0.203125], [0.3125, 0.6484375, 0.3515625, 0.6875], [0.3125, 0.90625, 0.34375, 0.9453125], [0.6484375, 0.4140625, 0.6875, 0.453125], [0.6484375, 0.6640625, 0.6875, 0.703125], [0.6484375, 0.9140625, 0.6875, 0.953125], [0.8125, 0.4140625, 0.8515625, 0.453125], [0.8125, 0.6640625, 0.8515625, 0.703125], [0.8125, 0.9140625, 0.8515625, 0.953125]]}]}}, '9ae5ce58da4a1fd10c97d724af315a812eeea7afcad87f189761196b5d942418': {'sha256': '9ae5ce58da4a1fd10c97d724af315a812eeea7afcad87f189761196b5d942418', 'nombre': 'Saiyan 24', 'zonas': {'pantalon': [{'pagina': 4, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'brazales': [{'pagina': 5, 'paleta': [[33, 146, 140]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 5, 'uv': [[0, 0, 1, 0.1641]]}], 'adornos': [{'pagina': 13, 'paleta': [[33, 146, 140]], 'distancia_rgb': 25, 'desvio_croma': 0.13}]}}, '7ed4c03c1ff99688349baa3c48d59df7fc331d2721a2d6657c055f0a48e4b23d': {'sha256': '7ed4c03c1ff99688349baa3c48d59df7fc331d2721a2d6657c055f0a48e4b23d', 'nombre': 'Alisio a01 forma 1', 'reservadas': [1, 3, 4, 6, 7, 12, 15, 16, 17], 'zonas': {'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'brazales': [{'pagina': 2, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 14}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 2, 'uv': [[0, 0, 1, 0.1641]]}], 'adornos': [{'pagina': 14, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}]}}, '8f2083e1466a4548b41603554f1aa7aedd71e45fff3a8e0b7a73c2720339f8be': {'sha256': '8f2083e1466a4548b41603554f1aa7aedd71e45fff3a8e0b7a73c2720339f8be', 'nombre': 'Alisio a01 forma 2', 'reservadas': [0, 1, 6, 8, 9, 13, 16, 17, 18], 'zonas': {'pantalon': [{'pagina': 2, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'brazales': [{'pagina': 4, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 15}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 4, 'uv': [[0, 0, 1, 0.1641]]}], 'adornos': [{'pagina': 15, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}]}}, '51fa0a8a56798255a236d2b4e79636a26598b0cdca02171daad00927b296753e': {'sha256': '51fa0a8a56798255a236d2b4e79636a26598b0cdca02171daad00927b296753e', 'nombre': 'Alisio a01 forma 3', 'reservadas': [1, 2, 3, 4, 7, 8, 12, 14, 15], 'zonas': {'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'brazales': [{'pagina': 13, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 6}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13, 'uv': [[0, 0, 1, 0.1641]]}], 'adornos': [{'pagina': 6, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}]}}, '745cc773e7602c635d3235531479017fe102174b09172f5f5aa1a41bac08bdbe': {'sha256': '745cc773e7602c635d3235531479017fe102174b09172f5f5aa1a41bac08bdbe', 'nombre': 'Alisio a01 forma 4', 'reservadas': [0, 1, 2, 7, 10, 14, 15, 17, 18], 'zonas': {'pantalon': [{'pagina': 4, 'paleta': [[222, 255, 231], [206, 239, 214], [148, 170, 148]], 'distancia_rgb': 12, 'desvio_croma': 0.045, 'brillo_min': 54, 'saturacion_min': 0.075}], 'torso': [{'paleta': [[255, 255, 255], [228, 225, 228]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13}, {'paleta': [[255, 255, 255], [228, 225, 228]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 5, 'uv': [[0, 0, 1, 0.1641]]}], 'adornos': [{'paleta': [[198, 174, 198]], 'distancia_rgb': 14, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.09, 'pagina': 13}]}}, '219ccbe11366c5d47fe4e5ccec17c1b32a306da8d6f82a6f5a68ce28b7d6c288': {'sha256': '219ccbe11366c5d47fe4e5ccec17c1b32a306da8d6f82a6f5a68ce28b7d6c288', 'nombre': 'Nácar 38', 'zonas': {'casco': [{'pagina': 16, 'paleta': [[57, 69, 181], [148, 170, 247], [24, 32, 107]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'armadura': [{'pagina': 17, 'paleta': [[231, 170, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'piel': [{'pagina': 0, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 7, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 12, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 17, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 18, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}]}}, '52945b5b68b5e6abd8d91a600ea5385bb3b1b0ae1f36e32ce47821213d97c148': {'sha256': '52945b5b68b5e6abd8d91a600ea5385bb3b1b0ae1f36e32ce47821213d97c148', 'nombre': 'Majin 24', 'zonas': {'torso': [{'pagina': 8, 'paleta': [[24, 134, 140], [8, 85, 99], [57, 170, 173]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'pantalon': [{'paleta': [[255, 250, 255], [246, 250, 255]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 3}], 'adornos': [{'pagina': 12, 'paleta': [[222, 48, 49], [148, 20, 33]], 'distancia_rgb': 25, 'desvio_croma': 0.08}], 'botas': [{'pagina': 3, 'paleta': [[41, 52, 107], [66, 81, 132]], 'distancia_rgb': 25, 'desvio_croma': 0.1}]}}})

# ASTRA27. Remate tras el giro en combate.
PERFILES.update({'bc7450c850ad3018d3ea337cc17890e0f5a855df971a4d5cdbd7d13c6c7ac41c': {'sha256': 'bc7450c850ad3018d3ea337cc17890e0f5a855df971a4d5cdbd7d13c6c7ac41c', 'nombre': 'Nimba forma 0', 'reservadas': [], 'zonas': {'adorno': [{'pagina': 0, 'paleta': [[222, 65, 66], [165, 40, 49]], 'distancia_rgb': 25, 'desvio_croma': 0.09}], 'ojos': [{'pagina': 12, 'paleta': [[247, 48, 41]], 'distancia_rgb': 16, 'desvio_croma': 0.06, 'saturacion_min': 0.6, 'uv': [[0.1484375, 0.1640625, 0.1875, 0.203125], [0.1484375, 0.6484375, 0.1875, 0.6875], [0.15625, 0.90625, 0.1875, 0.9453125], [0.3125, 0.1640625, 0.3515625, 0.203125], [0.3125, 0.6484375, 0.3515625, 0.6875], [0.3125, 0.90625, 0.34375, 0.9453125], [0.6484375, 0.4140625, 0.6875, 0.453125], [0.6484375, 0.6640625, 0.6875, 0.703125], [0.6484375, 0.9140625, 0.6875, 0.953125], [0.8125, 0.4140625, 0.8515625, 0.453125], [0.8125, 0.6640625, 0.8515625, 0.703125], [0.8125, 0.9140625, 0.8515625, 0.953125]]}], 'panuelo': [{'pagina': 6, 'paleta': [[198, 81, 181], [156, 52, 140], [115, 36, 107]], 'distancia_rgb': 25, 'desvio_croma': 0.07}], 'piel': [{'pagina': 4, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 12, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 13, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 14, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}], 'torso': [{'pagina': 14, 'paleta': [[66, 113, 140], [44, 75, 93]], 'distancia_rgb': 25, 'desvio_croma': 0.09}]}}, 'd09c905378edadd0b15e2e48f2c388fa77e2a80442466750239d404825f95f9e': {'sha256': 'd09c905378edadd0b15e2e48f2c388fa77e2a80442466750239d404825f95f9e', 'nombre': 'Nimba 24', 'zonas': {'torso': [{'pagina': 14, 'paleta': [[66, 113, 140], [44, 75, 93]], 'distancia_rgb': 25, 'desvio_croma': 0.09}], 'panuelo': [{'pagina': 6, 'paleta': [[198, 81, 181], [156, 52, 140], [115, 36, 107]], 'distancia_rgb': 25, 'desvio_croma': 0.07}], 'adorno': [{'pagina': 0, 'paleta': [[222, 65, 66], [165, 40, 49]], 'distancia_rgb': 25, 'desvio_croma': 0.09}], 'piel': [{'pagina': 4, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 12, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 13, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 14, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}], 'ojos': [{'pagina': 12, 'paleta': [[247, 48, 41]], 'distancia_rgb': 16, 'desvio_croma': 0.06, 'saturacion_min': 0.6, 'uv': [[0.1484375, 0.1640625, 0.1875, 0.203125], [0.1484375, 0.6484375, 0.1875, 0.6875], [0.15625, 0.90625, 0.1875, 0.9453125], [0.3125, 0.1640625, 0.3515625, 0.203125], [0.3125, 0.6484375, 0.3515625, 0.6875], [0.3125, 0.90625, 0.34375, 0.9453125], [0.6484375, 0.4140625, 0.6875, 0.453125], [0.6484375, 0.6640625, 0.6875, 0.703125], [0.6484375, 0.9140625, 0.6875, 0.953125], [0.8125, 0.4140625, 0.8515625, 0.453125], [0.8125, 0.6640625, 0.8515625, 0.703125], [0.8125, 0.9140625, 0.8515625, 0.953125]]}]}}, 'ba7404e84b295633443113a219ef005ce190725db6e98aedad08afec51a49f7d': {'sha256': 'ba7404e84b295633443113a219ef005ce190725db6e98aedad08afec51a49f7d', 'nombre': 'Aster forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[189, 40, 66], [198, 44, 49], [82, 16, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[165, 182, 214]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[148, 170, 206], [99, 117, 148]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, '6318e71f7178cd4db46bcdd79e17bd796b172561bea3d8abbd21a34b03872048': {'sha256': '6318e71f7178cd4db46bcdd79e17bd796b172561bea3d8abbd21a34b03872048', 'nombre': 'Lirien forma 0', 'reservadas': [], 'zonas': {'mangas': [{'pagina': 7, 'paleta': [[115, 93, 173]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[33, 85, 148], [16, 60, 107]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, 'bfd5eddc0e59cf8bdb02274736cf422b5f3cfad2fd4a917ff242066cdc90788f': {'sha256': 'bfd5eddc0e59cf8bdb02274736cf422b5f3cfad2fd4a917ff242066cdc90788f', 'nombre': 'Nácar 38', 'zonas': {'casco': [{'pagina': 16, 'paleta': [[57, 69, 181], [148, 170, 247], [24, 32, 107]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'armadura': [{'pagina': 17, 'paleta': [[231, 170, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'piel': [{'pagina': 0, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 7, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 12, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 17, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 18, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}]}}})

# ASTRA27. Mallas y pesos tras patada y salto.
PERFILES.update({'48860e2a706d60750df9e9a5b7d17ba75eba29f497285488e4bfc107313c1b5b': {'sha256': '48860e2a706d60750df9e9a5b7d17ba75eba29f497285488e4bfc107313c1b5b', 'nombre': 'Aster forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[189, 40, 66], [198, 44, 49], [82, 16, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[165, 182, 214]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[148, 170, 206], [99, 117, 148]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, '456ecfc6a2a0ef7427f597ed5ad4695bd2d907066366764293369f97fd34fe4c': {'sha256': '456ecfc6a2a0ef7427f597ed5ad4695bd2d907066366764293369f97fd34fe4c', 'nombre': 'Aster · Guardián forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[206, 142, 82], [214, 150, 66], [90, 65, 41]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[132, 166, 206]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[123, 158, 198], [82, 109, 140]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, 'a030a967e5bb38084e0cb1a878a02d4f0bef77565667e2e402d06b49e99ecb34': {'sha256': 'a030a967e5bb38084e0cb1a878a02d4f0bef77565667e2e402d06b49e99ecb34', 'nombre': 'Aster · Aprendiz verde forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[222, 125, 66], [231, 134, 49], [99, 56, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[132, 174, 123]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[115, 162, 115], [82, 113, 82]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, '77071c97c239bba928f1c19a143693c630adcc50a645e1f7587ffb344b486545': {'sha256': '77071c97c239bba928f1c19a143693c630adcc50a645e1f7587ffb344b486545', 'nombre': 'Aster · Fusión forma 0', 'reservadas': [], 'zonas': {'mangas': [{'pagina': 7, 'paleta': [[74, 69, 74]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0}], 'pantalon': [{'pagina': 14, 'paleta': [[66, 65, 74], [41, 44, 57]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.045}]}}, 'd7fb14240f0ca0d23ef353931d986c8a61b3cfbcb7f25acb72e741450be9674e': {'sha256': 'd7fb14240f0ca0d23ef353931d986c8a61b3cfbcb7f25acb72e741450be9674e', 'nombre': 'Aster · Supremo forma 0', 'reservadas': [], 'zonas': {'mangas': [{'pagina': 7, 'paleta': [[115, 93, 173]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[33, 85, 148], [16, 60, 107]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, '0a9efc5c5def47e01e65614663232c57d05f31b6552f5858dd8d1fab3c66cd54': {'sha256': '0a9efc5c5def47e01e65614663232c57d05f31b6552f5858dd8d1fab3c66cd54', 'nombre': 'Lirien forma 0', 'reservadas': [], 'zonas': {'mangas': [{'pagina': 7, 'paleta': [[115, 93, 173]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[33, 85, 148], [16, 60, 107]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, '77f19e28a72fcc5e91d3fba7d2eed7064514ade5ce162c9ee03bc8c555106b1d': {'sha256': '77f19e28a72fcc5e91d3fba7d2eed7064514ade5ce162c9ee03bc8c555106b1d', 'nombre': 'Lirien · Guardián forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[206, 142, 82], [214, 150, 66], [90, 65, 41]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[132, 166, 206]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[123, 158, 198], [82, 109, 140]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, '41fe7f713a54f3d92908eb59aad29816cc9b20444438b2d1c2c02fb97fb31f16': {'sha256': '41fe7f713a54f3d92908eb59aad29816cc9b20444438b2d1c2c02fb97fb31f16', 'nombre': 'Lirien · Aprendiz forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[189, 40, 66], [198, 44, 49], [82, 16, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[165, 182, 214]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[148, 170, 206], [99, 117, 148]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, 'f3af089bcd17c6955ba37d8793c09dfe8faf29f201605769cca375744adfb084': {'sha256': 'f3af089bcd17c6955ba37d8793c09dfe8faf29f201605769cca375744adfb084', 'nombre': 'Lirien · Aprendiz verde forma 0', 'reservadas': [0, 1, 2, 3, 5, 6, 9, 10, 13, 17, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[222, 125, 66], [231, 134, 49], [99, 56, 33]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}], 'mangas': [{'pagina': 7, 'paleta': [[132, 174, 123]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.1}], 'pantalon': [{'pagina': 14, 'paleta': [[115, 162, 115], [82, 113, 82]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.12}]}}, '57b6d84c20814e94733452bb5ae69fc433aa17cfc6d2f4678d5aa9c531c4c7ad': {'sha256': '57b6d84c20814e94733452bb5ae69fc433aa17cfc6d2f4678d5aa9c531c4c7ad', 'nombre': 'Lirien · Fusión forma 0', 'reservadas': [], 'zonas': {'mangas': [{'pagina': 7, 'paleta': [[74, 69, 74]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0}], 'pantalon': [{'pagina': 14, 'paleta': [[66, 65, 74], [41, 44, 57]], 'distancia_rgb': 13, 'desvio_croma': 0.06, 'brillo_min': 52, 'saturacion_min': 0.045}]}}, 'b034c8c9c801cec842e48843565c494040c50d1705ddcf585f775d82a1dd6df5': {'sha256': 'b034c8c9c801cec842e48843565c494040c50d1705ddcf585f775d82a1dd6df5', 'nombre': 'Nácar 27', 'zonas': {'casco': [{'pagina': 7, 'paleta': [[24, 150, 132], [8, 81, 82], [140, 239, 206]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'armadura': [{'pagina': 10, 'paleta': [[231, 170, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'piel': [{'pagina': 2, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 4, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 6, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 10, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 11, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12, 'uv': [[0, 0, 1, 0.262], [0.566, 0, 1, 1], [0, 0.768, 1, 1]]}]}, 'reservadas': []}, 'decf852cea216fc85f292bdacc0910743114690ed72ff39751f4a6c70c0a488a': {'sha256': 'decf852cea216fc85f292bdacc0910743114690ed72ff39751f4a6c70c0a488a', 'nombre': 'Nácar 38', 'zonas': {'casco': [{'pagina': 16, 'paleta': [[57, 69, 181], [148, 170, 247], [24, 32, 107]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'armadura': [{'pagina': 17, 'paleta': [[231, 170, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'piel': [{'pagina': 0, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 7, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 12, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 17, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 18, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}]}}, 'fbdbf13860adcc636be0157799603efc0c9c4f20c0242d11d0789c3196a6c164': {'sha256': 'fbdbf13860adcc636be0157799603efc0c9c4f20c0242d11d0789c3196a6c164', 'nombre': 'Nácar · Corona forma 0', 'reservadas': [], 'zonas': {'armadura': [{'pagina': 17, 'paleta': [[231, 170, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'casco': [{'pagina': 16, 'paleta': [[57, 69, 181], [148, 170, 247], [24, 32, 107]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'piel': [{'pagina': 0, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 7, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 12, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 17, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 18, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}]}}, '0543d5dd14466ac1ac655ac59cbf9e0951f6e506b583cb0a8d96f72c5a7d64e2': {'sha256': '0543d5dd14466ac1ac655ac59cbf9e0951f6e506b583cb0a8d96f72c5a7d64e2', 'nombre': 'Nácar · Abierto forma 0', 'reservadas': [0], 'zonas': {'armadura': [{'pagina': 10, 'paleta': [[231, 170, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'casco': [{'pagina': 7, 'paleta': [[24, 150, 132], [8, 81, 82], [140, 239, 206]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'piel': [{'pagina': 2, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 4, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 6, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 10, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 11, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12, 'uv': [[0, 0, 1, 0.262], [0.566, 0, 1, 1], [0, 0.768, 1, 1]]}]}}, '42e88e024735f4eb0359b84e448a65848d52d717953bf93fd02ca460c73a4afe': {'sha256': '42e88e024735f4eb0359b84e448a65848d52d717953bf93fd02ca460c73a4afe', 'nombre': 'Nácar · Placa lisa forma 0', 'reservadas': [4, 10, 11], 'zonas': {'armadura': [{'pagina': 17, 'paleta': [[231, 170, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'casco': [{'pagina': 16, 'paleta': [[82, 52, 231], [41, 24, 132], [148, 170, 247]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'piel': [{'pagina': 0, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 7, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 12, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 17, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 18, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}]}}, '57bd40ee0c33da6f49753b6c4f2ccd8671a7ec35f12ef95cf8676da2b1cf8cd2': {'sha256': '57bd40ee0c33da6f49753b6c4f2ccd8671a7ec35f12ef95cf8676da2b1cf8cd2', 'nombre': 'Nácar · Quilla forma 0', 'reservadas': [4, 10, 11], 'zonas': {'armadura': [{'pagina': 17, 'paleta': [[231, 170, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'casco': [{'pagina': 16, 'paleta': [[57, 69, 181], [24, 32, 107], [148, 170, 247]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'piel': [{'pagina': 0, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 7, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 12, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 17, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 18, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}]}}, 'f8591b782d5ee289bc18b33e090653dd61380063b9b3cc43b265890ecec6fd51': {'sha256': 'f8591b782d5ee289bc18b33e090653dd61380063b9b3cc43b265890ecec6fd51', 'nombre': 'Nácar · Ranuras forma 0', 'reservadas': [0], 'zonas': {'armadura': [{'pagina': 10, 'paleta': [[231, 170, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'casco': [{'pagina': 7, 'paleta': [[41, 117, 165], [16, 65, 107], [181, 190, 255]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'piel': [{'pagina': 2, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 4, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 6, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 10, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 11, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12, 'uv': [[0, 0, 1, 0.262], [0.566, 0, 1, 1], [0, 0.768, 1, 1]]}]}}, '439993d456079f3f11d3422ec9187795656f20b53f2dbaf3aa41bcdb586df15a': {'sha256': '439993d456079f3f11d3422ec9187795656f20b53f2dbaf3aa41bcdb586df15a', 'nombre': 'Nácar · Brazal forma 0', 'reservadas': [], 'zonas': {'armadura': [{'pagina': 10, 'paleta': [[231, 170, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'casco': [{'pagina': 7, 'paleta': [[24, 150, 132], [8, 81, 82], [140, 239, 206]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'piel': [{'pagina': 2, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 4, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 6, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 10, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12}, {'pagina': 11, 'paleta': [[214, 195, 239], [173, 142, 206]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.12, 'uv': [[0, 0, 1, 0.262], [0.566, 0, 1, 1], [0, 0.768, 1, 1]]}]}}, 'dc749d35911d20f024475fecf48d79620d55dae9207e9e9cd4dd48a2f26a92c2': {'sha256': 'dc749d35911d20f024475fecf48d79620d55dae9207e9e9cd4dd48a2f26a92c2', 'nombre': 'Nácar · Corona · Brazal forma 0', 'reservadas': [], 'zonas': {'armadura': [{'pagina': 17, 'paleta': [[231, 170, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'casco': [{'pagina': 16, 'paleta': [[57, 69, 181], [148, 170, 247], [24, 32, 107]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'piel': [{'pagina': 0, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 7, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 12, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 17, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}, {'pagina': 18, 'paleta': [[239, 178, 206], [222, 154, 189]], 'distancia_rgb': 14, 'desvio_croma': 0.07, 'saturacion_min': 0.15}]}}, 'a05e82fb0d3818e4a23d2dec1f30005b124a9eb96779880b26333e8ce7259bfc': {'sha256': 'a05e82fb0d3818e4a23d2dec1f30005b124a9eb96779880b26333e8ce7259bfc', 'nombre': 'Nimba forma 0', 'reservadas': [], 'zonas': {'adorno': [{'pagina': 0, 'paleta': [[222, 65, 66], [165, 40, 49]], 'distancia_rgb': 25, 'desvio_croma': 0.09}], 'ojos': [{'pagina': 12, 'paleta': [[247, 48, 41]], 'distancia_rgb': 16, 'desvio_croma': 0.06, 'saturacion_min': 0.6, 'uv': [[0.1484375, 0.1640625, 0.1875, 0.203125], [0.1484375, 0.6484375, 0.1875, 0.6875], [0.15625, 0.90625, 0.1875, 0.9453125], [0.3125, 0.1640625, 0.3515625, 0.203125], [0.3125, 0.6484375, 0.3515625, 0.6875], [0.3125, 0.90625, 0.34375, 0.9453125], [0.6484375, 0.4140625, 0.6875, 0.453125], [0.6484375, 0.6640625, 0.6875, 0.703125], [0.6484375, 0.9140625, 0.6875, 0.953125], [0.8125, 0.4140625, 0.8515625, 0.453125], [0.8125, 0.6640625, 0.8515625, 0.703125], [0.8125, 0.9140625, 0.8515625, 0.953125]]}], 'panuelo': [{'pagina': 6, 'paleta': [[198, 81, 181], [156, 52, 140], [115, 36, 107]], 'distancia_rgb': 25, 'desvio_croma': 0.07}], 'piel': [{'pagina': 4, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 12, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 13, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 14, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}], 'torso': [{'pagina': 14, 'paleta': [[66, 113, 140], [44, 75, 93]], 'distancia_rgb': 25, 'desvio_croma': 0.09}]}}, '8b152ee9859e211c1f60332cfbd97af94b82626b40ffb35a8c82111ed8bac305': {'sha256': '8b152ee9859e211c1f60332cfbd97af94b82626b40ffb35a8c82111ed8bac305', 'nombre': 'Nimba 24', 'zonas': {'torso': [{'pagina': 14, 'paleta': [[66, 113, 140], [44, 75, 93]], 'distancia_rgb': 25, 'desvio_croma': 0.09}], 'panuelo': [{'pagina': 6, 'paleta': [[198, 81, 181], [156, 52, 140], [115, 36, 107]], 'distancia_rgb': 25, 'desvio_croma': 0.07}], 'adorno': [{'pagina': 0, 'paleta': [[222, 65, 66], [165, 40, 49]], 'distancia_rgb': 25, 'desvio_croma': 0.09}], 'piel': [{'pagina': 4, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 12, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 13, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}, {'pagina': 14, 'paleta': [[255, 215, 239], [231, 170, 198]], 'distancia_rgb': 13, 'desvio_croma': 0.055, 'saturacion_min': 0.11}], 'ojos': [{'pagina': 12, 'paleta': [[247, 48, 41]], 'distancia_rgb': 16, 'desvio_croma': 0.06, 'saturacion_min': 0.6, 'uv': [[0.1484375, 0.1640625, 0.1875, 0.203125], [0.1484375, 0.6484375, 0.1875, 0.6875], [0.15625, 0.90625, 0.1875, 0.9453125], [0.3125, 0.1640625, 0.3515625, 0.203125], [0.3125, 0.6484375, 0.3515625, 0.6875], [0.3125, 0.90625, 0.34375, 0.9453125], [0.6484375, 0.4140625, 0.6875, 0.453125], [0.6484375, 0.6640625, 0.6875, 0.703125], [0.6484375, 0.9140625, 0.6875, 0.953125], [0.8125, 0.4140625, 0.8515625, 0.453125], [0.8125, 0.6640625, 0.8515625, 0.703125], [0.8125, 0.9140625, 0.8515625, 0.953125]]}]}}})

# CACCOLOR27. Mechones largos en huesos de pelo y alas que se doblan.
PERFILES.update({'518bc20bee26dfb6b3b11e7839972d9bec0245e1fe1d45291e6151698d18b6ad': {'sha256': '518bc20bee26dfb6b3b11e7839972d9bec0245e1fe1d45291e6151698d18b6ad', 'nombre': 'Alisio forma 3', 'reservadas': [1, 2, 3, 4, 7, 8, 12, 14, 15], 'zonas': {'brazales': [{'pagina': 13, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'adornos': [{'pagina': 6, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 6}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13, 'uv': [[0, 0, 1, 0.1641]]}]}}, '0722eabdad3f3fd9d5ea2cd389727cd7867fb303d239276b0b39fc4301d7e106': {'sha256': '0722eabdad3f3fd9d5ea2cd389727cd7867fb303d239276b0b39fc4301d7e106', 'nombre': 'Alisio · Brazales forma 3', 'reservadas': [1, 2, 3, 4, 7, 8, 12, 14, 15], 'zonas': {'brazales': [{'pagina': 13, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'adornos': [{'pagina': 6, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 6}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13, 'uv': [[0, 0, 1, 0.1641]]}]}}, '8d611a0cca79ef3ba8fe1fe86637de7dfed0e5b0ed9042721ee44002991e8efa': {'sha256': '8d611a0cca79ef3ba8fe1fe86637de7dfed0e5b0ed9042721ee44002991e8efa', 'nombre': 'Alisio a01 forma 3', 'reservadas': [1, 2, 3, 4, 7, 8, 12, 14, 15], 'zonas': {'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'brazales': [{'pagina': 13, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 6}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13, 'uv': [[0, 0, 1, 0.1641]]}], 'adornos': [{'pagina': 6, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}]}}, 'f00648884b7b8b3219f0919b5c5d7d00bd8bfe949386e6360d0af94b733c4b78': {'sha256': 'f00648884b7b8b3219f0919b5c5d7d00bd8bfe949386e6360d0af94b733c4b78', 'nombre': 'Arista forma 3', 'reservadas': [1, 2, 3, 4, 7, 8, 12, 14, 15], 'zonas': {'brazales': [{'pagina': 13, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'paleta': [[189, 199, 206]], 'distancia_rgb': 22, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.03, 'pagina': 6}]}}, 'a49aec1f20ec545759042233299b02dc0caf86e366923127f601f539b1ac2333': {'sha256': 'a49aec1f20ec545759042233299b02dc0caf86e366923127f601f539b1ac2333', 'nombre': 'Serena forma 0', 'reservadas': [], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[24, 130, 132], [16, 109, 107], [16, 86, 88], [8, 43, 44]], 'distancia_rgb': 25, 'desvio_croma': 0.14}], 'faja': [{'pagina': 9, 'paleta': [[239, 109, 33], [181, 69, 16], [154, 72, 22], [41, 16, 8]], 'distancia_rgb': 25, 'desvio_croma': 0.12}], 'pantalon': [{'pagina': 15, 'paleta': [[49, 56, 99], [33, 36, 74]], 'distancia_rgb': 18, 'desvio_croma': 0.17}], 'ojos': [{'pagina': 5, 'paleta': [[74, 178, 123]], 'distancia_rgb': 18, 'desvio_croma': 0.07, 'saturacion_min': 0.35, 'uv': [[0.15625, 0.1875, 0.1796875, 0.2109375], [0.1640625, 0.6953125, 0.171875, 0.703125], [0.1640625, 0.9453125, 0.171875, 0.953125], [0.3203125, 0.1875, 0.34375, 0.2109375], [0.3203125, 0.6875, 0.3359375, 0.6953125], [0.3203125, 0.9375, 0.3359375, 0.9453125], [0.6328125, 0.9453125, 0.65625, 0.9609375], [0.65625, 0.4375, 0.6796875, 0.4609375], [0.65625, 0.6875, 0.6796875, 0.7109375], [0.8046875, 0.9375, 0.828125, 0.953125], [0.8203125, 0.4375, 0.84375, 0.4609375], [0.8203125, 0.6875, 0.84375, 0.7109375]]}], 'pelo': [{'pagina': 18, 'paleta': [[255, 255, 255]], 'distancia_rgb': 8, 'desvio_croma': 0.1, 'saturacion_min': 0, 'brillo_min': 23}], 'torso': [{'pagina': 17, 'paleta': [[24, 130, 132], [8, 93, 99], [8, 43, 44]], 'distancia_rgb': 25, 'desvio_croma': 0.14}]}}, '2cc4b00100d5b6feb9e3225f59e0586409a8fe381f66ef5a2d77c5d90240f034': {'sha256': '2cc4b00100d5b6feb9e3225f59e0586409a8fe381f66ef5a2d77c5d90240f034', 'nombre': 'Serena · Gi ligero forma 0', 'reservadas': [0, 1, 2, 3, 5, 10, 13, 14, 18], 'zonas': {'botas': [{'pagina': 4, 'paleta': [[24, 130, 132], [16, 109, 107], [16, 86, 88], [8, 43, 44]], 'distancia_rgb': 25, 'desvio_croma': 0.14}], 'faja': [{'pagina': 9, 'paleta': [[239, 109, 33], [181, 69, 16], [154, 72, 22], [41, 16, 8]], 'distancia_rgb': 25, 'desvio_croma': 0.12}], 'pantalon': [{'pagina': 15, 'paleta': [[49, 56, 99], [33, 36, 74]], 'distancia_rgb': 18, 'desvio_croma': 0.17}], 'torso': [{'pagina': 17, 'paleta': [[24, 130, 132], [8, 93, 99], [8, 43, 44]], 'distancia_rgb': 25, 'desvio_croma': 0.14}]}}, '2aae857acd8703d64894b79737dabcf9f7bcbcb93a8818b27705479324f6d7d2': {'sha256': '2aae857acd8703d64894b79737dabcf9f7bcbcb93a8818b27705479324f6d7d2', 'nombre': 'APEX forma 0', 'reservadas': [4, 7, 12, 17], 'zonas': {'placas': [{'pagina': 16, 'paleta': [[181, 73, 74]], 'distancia_rgb': 16, 'desvio_croma': 0.075, 'brillo_min': 54}]}}, '001c38c1f6524e5d0abd5c22def365ecd840e9be9c83aa0ff90a649f213d44e1': {'sha256': '001c38c1f6524e5d0abd5c22def365ecd840e9be9c83aa0ff90a649f213d44e1', 'nombre': 'APEX · Coraza forma 0', 'reservadas': [4, 7, 12, 17], 'zonas': {'placas': [{'pagina': 16, 'paleta': [[181, 73, 74]], 'distancia_rgb': 16, 'desvio_croma': 0.075, 'brillo_min': 54}]}}})

# ASTRA27. Primeros planos del Taller.
PERFILES.update({'05fbc7a406853d480e508fc7349bd1ac0e3e7c1f916d2ed4279bf2a46ae73868': {'sha256': '05fbc7a406853d480e508fc7349bd1ac0e3e7c1f916d2ed4279bf2a46ae73868', 'nombre': 'Alisio forma 0', 'reservadas': [], 'zonas': {'brazales': [{'pagina': 5, 'paleta': [[33, 146, 140]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'pantalon': [{'pagina': 4, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'adornos': [{'pagina': 13, 'paleta': [[33, 146, 140]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 5, 'uv': [[0, 0, 1, 0.1641]]}]}}, '7f734a75de8d63a5291193593b32509303b0f4e9aeb5c7bda8ea8e4d42be2bf4': {'sha256': '7f734a75de8d63a5291193593b32509303b0f4e9aeb5c7bda8ea8e4d42be2bf4', 'nombre': 'Alisio forma 1', 'reservadas': [1, 3, 4, 6, 7, 12, 15, 16, 17], 'zonas': {'brazales': [{'pagina': 2, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'adornos': [{'pagina': 14, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 14}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 2, 'uv': [[0, 0, 1, 0.1641]]}]}}, '0d894b174b281ec80d0b5745578d5f9791aadcc8a670a934855177a5f6a2dab9': {'sha256': '0d894b174b281ec80d0b5745578d5f9791aadcc8a670a934855177a5f6a2dab9', 'nombre': 'Alisio forma 2', 'reservadas': [0, 1, 6, 8, 9, 13, 16, 17, 18], 'zonas': {'brazales': [{'pagina': 4, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 2, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'adornos': [{'pagina': 15, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 15}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 4, 'uv': [[0, 0, 1, 0.1641]]}]}}, '40047d5120be40f41e57c8552df5008d56a5edf35b90412b691a87f50771b2a2': {'sha256': '40047d5120be40f41e57c8552df5008d56a5edf35b90412b691a87f50771b2a2', 'nombre': 'Alisio forma 3', 'reservadas': [1, 2, 3, 4, 7, 8, 12, 14, 15], 'zonas': {'brazales': [{'pagina': 13, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'adornos': [{'pagina': 6, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 6}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13, 'uv': [[0, 0, 1, 0.1641]]}]}}, 'd6e717d73abd3f4c0d89c4dacad5b169b4d4028bf07637a4a53644652fb4d1ad': {'sha256': 'd6e717d73abd3f4c0d89c4dacad5b169b4d4028bf07637a4a53644652fb4d1ad', 'nombre': 'Alisio forma 4', 'reservadas': [0, 1, 2, 7, 10, 14, 15, 17, 18], 'zonas': {'brazales': [{'paleta': [[198, 174, 198]], 'distancia_rgb': 14, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.09, 'pagina': 5}], 'pantalon': [{'paleta': [[255, 255, 255], [228, 225, 228]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 4, 'uv': [[0, 0, 1, 0.6875]]}], 'adornos': [{'paleta': [[198, 174, 198]], 'distancia_rgb': 14, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.09, 'pagina': 13}], 'torso': [{'paleta': [[255, 255, 255], [228, 225, 228]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13}, {'paleta': [[255, 255, 255], [228, 225, 228]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 5, 'uv': [[0, 0, 1, 0.1641]]}]}}, '5cf4b075dc4ca9ca07f639ddd95f5898a8b3ae4722a1070038b5b57697d5813d': {'sha256': '5cf4b075dc4ca9ca07f639ddd95f5898a8b3ae4722a1070038b5b57697d5813d', 'nombre': 'Alisio · Brazales forma 0', 'reservadas': [], 'zonas': {'brazales': [{'pagina': 5, 'paleta': [[33, 146, 140]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'pantalon': [{'pagina': 4, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'adornos': [{'pagina': 13, 'paleta': [[33, 146, 140]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 5, 'uv': [[0, 0, 1, 0.1641]]}]}}, 'f2dbed883e06f815dcc9fdc72fd2fdaf5ae797c1fc8c144a7f9140ec27bf420e': {'sha256': 'f2dbed883e06f815dcc9fdc72fd2fdaf5ae797c1fc8c144a7f9140ec27bf420e', 'nombre': 'Alisio · Brazales forma 1', 'reservadas': [1, 3, 4, 6, 7, 12, 15, 16, 17], 'zonas': {'brazales': [{'pagina': 2, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'adornos': [{'pagina': 14, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 14}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 2, 'uv': [[0, 0, 1, 0.1641]]}]}}, '4ab783cd98ecdf1c275b722e83fb727cff512ce5d188a35c7ec8a0423ab2ecfe': {'sha256': '4ab783cd98ecdf1c275b722e83fb727cff512ce5d188a35c7ec8a0423ab2ecfe', 'nombre': 'Alisio · Brazales forma 2', 'reservadas': [0, 1, 6, 8, 9, 13, 16, 17, 18], 'zonas': {'brazales': [{'pagina': 4, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 2, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'adornos': [{'pagina': 15, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 15}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 4, 'uv': [[0, 0, 1, 0.1641]]}]}}, '11719409d04c00d3ede0157626e336490d32523e97d12022464d19b894ac1480': {'sha256': '11719409d04c00d3ede0157626e336490d32523e97d12022464d19b894ac1480', 'nombre': 'Alisio · Brazales forma 3', 'reservadas': [1, 2, 3, 4, 7, 8, 12, 14, 15], 'zonas': {'brazales': [{'pagina': 13, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'adornos': [{'pagina': 6, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 6}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13, 'uv': [[0, 0, 1, 0.1641]]}]}}, '534cd70662f8cac6ade4690db89745d77e9cd2d487d9e64c321ecb523ac2de54': {'sha256': '534cd70662f8cac6ade4690db89745d77e9cd2d487d9e64c321ecb523ac2de54', 'nombre': 'Alisio · Brazales forma 4', 'reservadas': [0, 1, 2, 7, 10, 14, 15, 17, 18], 'zonas': {'brazales': [{'paleta': [[198, 174, 198]], 'distancia_rgb': 14, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.09, 'pagina': 5}], 'pantalon': [{'paleta': [[255, 255, 255], [228, 225, 228]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 4, 'uv': [[0, 0, 1, 0.6875]]}], 'adornos': [{'paleta': [[198, 174, 198]], 'distancia_rgb': 14, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.09, 'pagina': 13}], 'torso': [{'paleta': [[255, 255, 255], [228, 225, 228]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13}, {'paleta': [[255, 255, 255], [228, 225, 228]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 5, 'uv': [[0, 0, 1, 0.1641]]}]}}, '1800d5a2fbf99c91a2c63ee706a6869316bf6ebad3f31a58a89bd7fb1ae2d93c': {'sha256': '1800d5a2fbf99c91a2c63ee706a6869316bf6ebad3f31a58a89bd7fb1ae2d93c', 'nombre': 'Saiyan 24', 'zonas': {'pantalon': [{'pagina': 4, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'brazales': [{'pagina': 5, 'paleta': [[33, 146, 140]], 'distancia_rgb': 25, 'desvio_croma': 0.13}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 5, 'uv': [[0, 0, 1, 0.1641]]}], 'adornos': [{'pagina': 13, 'paleta': [[33, 146, 140]], 'distancia_rgb': 25, 'desvio_croma': 0.13}]}}, 'e0d33b40b759612e426ea901b4bdf5313cc4325f9662a83b6d2f68574ad42ba3': {'sha256': 'e0d33b40b759612e426ea901b4bdf5313cc4325f9662a83b6d2f68574ad42ba3', 'nombre': 'Alisio a01 forma 1', 'reservadas': [1, 3, 4, 6, 7, 12, 15, 16, 17], 'zonas': {'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'brazales': [{'pagina': 2, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 14}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 2, 'uv': [[0, 0, 1, 0.1641]]}], 'adornos': [{'pagina': 14, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}]}}, 'bbe36b40a5553b2f2f89bc5eb6973378bc2d668dba58b856943a6ff1f3242984': {'sha256': 'bbe36b40a5553b2f2f89bc5eb6973378bc2d668dba58b856943a6ff1f3242984', 'nombre': 'Alisio a01 forma 2', 'reservadas': [0, 1, 6, 8, 9, 13, 16, 17, 18], 'zonas': {'pantalon': [{'pagina': 2, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'brazales': [{'pagina': 4, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 15}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 4, 'uv': [[0, 0, 1, 0.1641]]}], 'adornos': [{'pagina': 15, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}]}}, 'ad41b9242da7afe56076d02733b8b58c9b9fc9ddfd07482f901401962748e057': {'sha256': 'ad41b9242da7afe56076d02733b8b58c9b9fc9ddfd07482f901401962748e057', 'nombre': 'Alisio a01 forma 3', 'reservadas': [1, 2, 3, 4, 7, 8, 12, 14, 15], 'zonas': {'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'brazales': [{'pagina': 13, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 6}, {'paleta': [[247, 239, 231], [239, 235, 222], [222, 219, 206]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13, 'uv': [[0, 0, 1, 0.1641]]}], 'adornos': [{'pagina': 6, 'paleta': [[33, 146, 140], [22, 97, 93]], 'distancia_rgb': 22, 'desvio_croma': 0.1}]}}, 'e5d81a0fc7510e91f8d9544ad54b514b4bd2acfda71d725a4da2c5e10d31e981': {'sha256': 'e5d81a0fc7510e91f8d9544ad54b514b4bd2acfda71d725a4da2c5e10d31e981', 'nombre': 'Alisio a01 forma 4', 'reservadas': [0, 1, 2, 7, 10, 14, 15, 17, 18], 'zonas': {'pantalon': [{'pagina': 4, 'paleta': [[222, 255, 231], [206, 239, 214], [148, 170, 148]], 'distancia_rgb': 12, 'desvio_croma': 0.045, 'brillo_min': 54, 'saturacion_min': 0.075}], 'torso': [{'paleta': [[255, 255, 255], [228, 225, 228]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13}, {'paleta': [[255, 255, 255], [228, 225, 228]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 5, 'uv': [[0, 0, 1, 0.1641]]}], 'adornos': [{'paleta': [[198, 174, 198]], 'distancia_rgb': 14, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.09, 'pagina': 13}]}}, 'd6eb9496ea01a6c4d3cca14121b55fdc68428204fd8269676741a41dc8d64da7': {'sha256': 'd6eb9496ea01a6c4d3cca14121b55fdc68428204fd8269676741a41dc8d64da7', 'nombre': 'Arista forma 0', 'reservadas': [0, 1, 2, 7, 10, 14, 15, 17, 18], 'zonas': {'brazales': [{'pagina': 5, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 4, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'paleta': [[189, 199, 206]], 'distancia_rgb': 22, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.03, 'pagina': 13}]}}, 'e7488b2e5a02b9441eadaebc1aef1034e8ab332920ec5bec48b44e329465f55e': {'sha256': 'e7488b2e5a02b9441eadaebc1aef1034e8ab332920ec5bec48b44e329465f55e', 'nombre': 'Arista forma 1', 'reservadas': [1, 3, 4, 6, 7, 12, 15, 16, 17], 'zonas': {'brazales': [{'pagina': 2, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'paleta': [[189, 199, 206]], 'distancia_rgb': 22, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.03, 'pagina': 14}]}}, '0d1eed3f7242f8e27d4341a4abb4c5870bf709146349109d391fceb1864bc30f': {'sha256': '0d1eed3f7242f8e27d4341a4abb4c5870bf709146349109d391fceb1864bc30f', 'nombre': 'Arista forma 2', 'reservadas': [0, 1, 6, 8, 9, 13, 16, 17, 18], 'zonas': {'brazales': [{'pagina': 4, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 2, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'paleta': [[189, 199, 206]], 'distancia_rgb': 22, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.03, 'pagina': 15}]}}, '43f67a1baea1e9c4c26a14ceffdac6dfe689c25f2090d49717d2d562104c66da': {'sha256': '43f67a1baea1e9c4c26a14ceffdac6dfe689c25f2090d49717d2d562104c66da', 'nombre': 'Arista forma 3', 'reservadas': [1, 2, 3, 4, 7, 8, 12, 14, 15], 'zonas': {'brazales': [{'pagina': 13, 'paleta': [[33, 146, 140], [16, 101, 99]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'pantalon': [{'pagina': 0, 'paleta': [[24, 89, 107], [16, 65, 82], [8, 44, 57]], 'distancia_rgb': 22, 'desvio_croma': 0.1, 'brillo_min': 54}], 'torso': [{'paleta': [[189, 199, 206]], 'distancia_rgb': 22, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.03, 'pagina': 6}]}}, 'ec7c19bcee1cb687dcf43bf4d8547cfdc8afea4a35cd08001d3d2075da31dd49': {'sha256': 'ec7c19bcee1cb687dcf43bf4d8547cfdc8afea4a35cd08001d3d2075da31dd49', 'nombre': 'Arista forma 4', 'reservadas': [0, 1, 2, 7, 10, 14, 15, 17, 18], 'zonas': {'brazales': [{'paleta': [[198, 174, 198]], 'distancia_rgb': 14, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0.09, 'pagina': 5}], 'torso': [{'paleta': [[222, 223, 222]], 'distancia_rgb': 22, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 13}], 'pantalon': [{'paleta': [[255, 255, 255], [228, 225, 228]], 'distancia_rgb': 18, 'desvio_croma': 0.03, 'brillo_min': 54, 'saturacion_min': 0, 'pagina': 4, 'uv': [[0, 0, 1, 0.6875]]}]}}})
