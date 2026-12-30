"""ASTRA-12. Importar con awo_tools en sys.path, como b3_gateway.

encajar devuelve los bytes del #AMB. Para activar un traje en el juego usar
[[traje_sin_limites]] en roster.toml y FID adicionales, nunca overrides.
"""
import math
import struct
from dataclasses import dataclass
from itertools import groupby

from awg_vertex_buffer import AwgVertexBuffer, minv_affine, mmul, qmat, be32 as u, set32 as put
from b3_gateway import DrawTable, stripify, DRAW, MAT
from skin_slots import SkinSlots
from .esqueleto import Hoja, MAX_EJES, comprobar, extender


@dataclass(frozen=True)
class Pieza:
    material: int
    vertices: list  # (posición XYZ modelo, normal XYZ modelo, UV, índice de eje)
    tris: list      # ternas de índices locales, en orden


@dataclass(frozen=True)
class PivoteFijo:
    """Hijo sin pista ni física propia. Los vértices de éste son locales.

    IDs desde el número de ejes físicos, en orden padre antes de hijo.
    No se puede plegar un hijo animado así: no habría una única matriz local.
    """
    padre: int
    origen: tuple
    xyzw: tuple = (0, 0, 0, 1)


def _plegar(primero, pivotes):
    # M(t) de la hoja de piel * L1 * ... * Lk * v. Aplicar sólo el factor
    # constante al escribir; el shader sigue aplicando M(t) en cada cuadro.
    fijos = {}
    for i, p in enumerate(pivotes, primero):
        if not isinstance(p, PivoteFijo) or not 0 <= p.padre < i:
            raise ValueError('pivote no fijo o padre inválido')
        if (len(p.xyzw) != 4 or len(p.origen) != 3 or not all(map(math.isfinite, p.origen))
                or not math.isclose(math.hypot(*p.xyzw), 1.0, rel_tol=1e-6)):
            raise ValueError('se requiere una rotación unitaria y una traslación finita')
        local = qmat(*p.xyzw, *p.origen)
        raiz = p.padre
        if raiz in fijos:
            raiz, arriba = fijos[raiz]
            local = mmul(arriba, local)
        fijos[i] = (raiz, local)
    return fijos


def _texturas(v, nuevas):
    """Cada entrada es (índice de plantilla, DDS DXT3 del mismo tamaño)."""
    b = v.data
    z = u(b, 48)
    n, ix = u(b, z+16), u(b, z+20)
    if not nuevas:
        return n
    if z+u(b, 52) != len(b) or ix != 32 or not 1 <= n <= 256 or n+len(nuevas) > 256:
        raise ValueError('AZT no canónico o más de 256 texturas en previa')
    # Desplazar juntos todos los DDS originales. No recodificarlos.
    registros = [u(b, z+ix+4*i) for i in range(n)]
    inicio = u(b, z+registros[0]+20)
    if registros != [ix+4*n+48*i for i in range(n)] or inicio < registros[-1]+48:
        raise ValueError('estructura AZT no admitida')
    nuevo_n = n+len(nuevas)
    extra = (52*len(nuevas)+4095) & ~4095
    azt = bytearray(b[z:z+ix]) + bytearray(4*nuevo_n)
    put(azt, 16, nuevo_n)
    cola = bytearray(b[z+inicio:])
    for i, (src, dds) in enumerate([(j, None) for j in range(n)] + list(nuevas)):
        if not 0 <= src < n:
            raise ValueError('plantilla DDS fuera de AZT')
        o = z+registros[src]
        reg = bytearray(b[o:o+48])
        d = u(reg, 20)
        if i >= n:
            w, h = struct.unpack_from('>2H', reg, 16)
            if (not dds or len(dds) != 128+w*h or dds[84:88] != b'DXT3' or
                    dds[:128] != b[z+d:z+d+128]):
                raise ValueError('se necesita el encabezado DDS DXT3 de la plantilla')
            put(reg, 0, i)
            d = inicio+len(cola)
            cola.extend(dds)
        put(reg, 20, d+extra)
        put(azt, ix+4*i, len(azt))
        azt.extend(reg)
    azt.extend(bytes(inicio+extra-len(azt)))
    azt.extend(cola)
    b[z:] = azt
    put(b, 52, len(azt))
    put(b, v.awg0+24, nuevo_n)
    return nuevo_n


def _lotes(piezas, v, materiales, por_dibujo, fijos):
    # Sólo se agrupan piezas contiguas. Nunca reordenar transparencias ni
    # soldar vértices distintos de una costura. Partir antes de stripify.
    ss = SkinSlots(v)
    inv = [minv_affine(w) for w in v.bind_worlds()[0]]
    for mat, grupo in groupby(piezas, key=lambda p: p.material):
        if not 0 <= mat < materiales:
            raise ValueError('material fuera de la tabla')
        vertices, tris = [], []
        for pieza in grupo:
            if not len(pieza.tris):
                raise ValueError('pieza sin caras')
            local = {}
            for tri in pieza.tris:
                if len(tri) != 3 or len(set(tri)) != 3 or min(tri) < 0 or max(tri) >= len(pieza.vertices):
                    raise ValueError('triángulo local inválido')
                if len(tris) == por_dibujo:
                    yield mat, vertices, stripify(tris)
                    local, vertices, tris = {}, [], []
                for idx in tri:
                    if idx in local:
                        continue
                    p, normal, uv, eje = pieza.vertices[idx]
                    matriz = None
                    if eje in fijos:
                        eje, matriz = fijos[eje]
                    if eje not in ss.slot_of:
                        raise ValueError(f'eje {eje} sin slot: no reasignar una animación a su ancestro')
                    if not all(map(math.isfinite, (*p, *normal, *uv))) or not math.hypot(*normal):
                        raise ValueError('atributos de vértice inválidos')
                    vert = v.window_from_model(p, normal, ss.slot_of[eje], 1, uv, matriz or inv[eje])
                    local[idx] = len(vertices)
                    vertices.append(v.pack_window(vert))
                tris.append(tuple(local[i] for i in tri))
        if tris:
            yield mat, vertices, stripify(tris)


def encajar(amb, piezas=(), *, dbz3_modelo_sin_limites=False, padre=1, hojas=(),
            materiales=(), texturas=(), por_dibujo=4096, pivotes=()):
    """Añade piel de peso 1, hojas físicas y materiales (plantilla, textura).

    Las piezas se expresan en coordenadas de modelo en reposo. OFF o sin
    petición devuelve el mismo objeto. No emite índices truncados ni escribe
    archivos. El consumidor debe pasar el bin por draw_oracle antes de usarlo.
    """
    if dbz3_modelo_sin_limites is not True:
        return amb
    piezas = list(piezas)
    if not (piezas or hojas or materiales or texturas or pivotes):
        return amb
    if not 1 <= por_dibujo <= 10000:
        raise ValueError('por_dibujo debe estar en 1..10000')
    v = extender(AwgVertexBuffer._parse(amb), padre, hojas)
    pal = comprobar(v)
    t = DrawTable(v)
    total = t.n_mat+len(materiales)
    if total > 65536:
        raise ValueError('material no representable en u16')
    nt = _texturas(v, texturas)
    mats = bytearray(v.data[t.mat_base:t.mat_base+MAT*t.n_mat])
    for plantilla, tex in materiales:
        if not (0 <= plantilla < t.n_mat and 0 <= tex < nt):
            raise ValueError('plantilla o textura fuera de rango')
        mats.extend(mats[MAT*plantilla:MAT*(plantilla+1)])
        put(mats, len(mats)-MAT+48, tex)
        put(v.data, v.awg0+24, max(tex+1, u(v.data, v.awg0+24)))

    root = [d for d in t.draws if d['group_bone'] == 0]
    skin = next((d for d in root if d['prim'] == 5), None)
    if not skin:
        raise ValueError('falta una tira de piel en la raíz')
    draws = bytearray(v.data[root[0]['abs']:root[0]['abs']+DRAW*len(root)])
    vb, ib = bytearray(), bytearray()
    fijos = _plegar(v.bone_count(), pivotes)
    for mat, verts, seq in _lotes(piezas, v, total, por_dibujo, fijos):
        a = v.n+len(vb)//44
        if a+len(verts) > 65535:
            raise ValueError('IB global u16: se reserva 0xffff; no cabe en este AWG')
        d = bytearray(v.data[skin['abs']:skin['abs']+DRAW])
        struct.pack_into('>H', d, 36, mat)
        struct.pack_into('>4I', d, 56, a, len(verts), v.n_ib+len(ib)//2, len(seq)-2)
        draws.extend(d)
        vb.extend(b''.join(verts))
        ib.extend(struct.pack(f'>{len(seq)}H', *(a+i for i in seq)))
    put(draws, 0, len(draws)//DRAW)
    if not materiales:
        mats.clear()
    out = v.grow(v.n+len(vb)//44, v.n_ib+len(ib)//2, pre=len(draws)+len(mats))
    b, g = out.data, out.awg0
    arm = g+u(b, g+u(b, g+20)+52)
    put(b, arm+4, v.vb0-g)
    if materiales:
        put(b, g+32, v.vb0+len(draws)-g)
        put(b, g+36, total)
    b[v.vb0:out.vb0] = draws+mats
    b[out.vb0+44*v.n:out.ib_abs] = vb
    i = out.ib_abs+v.n_ib*2
    b[i:i+len(ib)] = ib
    if comprobar(AwgVertexBuffer._parse(b)) != pal:
        raise ValueError('TABLE cambió durante grow')
    return bytes(b)


def pagina_capa(componentes, pagina, ocultos=()):
    """Filtra los triángulos antes de DRW1. Devuelve (índices, mandos locales).

    El autor conserva IDs globales (sin límite de 47) y aplica los descartes
    de todas las páginas tanto al bin como a la vista. 255 = visible sin mando.
    """
    if pagina < 0:
        raise ValueError('página negativa')
    ocultos = set(ocultos)
    ids, mandos = [], []
    for i, k in enumerate(componentes):
        if k not in ocultos:
            ids.append(i)
            mandos.append(k % 47 if k >= 0 and k // 47 == pagina else 255)
    return ids, mandos
