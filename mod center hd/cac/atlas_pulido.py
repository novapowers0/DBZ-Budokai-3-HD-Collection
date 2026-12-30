"""Lectura de variantes y reserva directa de materiales para el montaje CaC."""
import struct
from types import SimpleNamespace

import numpy as np


def variante(mr, modelo, k):
    """Las caras y manos comparten el AZT del cuerpo. Para una máscara sólo
    hacen falta los índices, las UV y la tabla de materiales, no sus DDS."""
    avb = mr._parse_awg(modelo.data, k)
    tabla = mr.DrawTable(avb)
    uv = np.ndarray((avb.n, 2), '>f4', modelo.data, avb.vb0+36, (44, 4)).astype(float)
    indices = avb.indices()
    caras, materiales = [], []
    for d in tabla.draws:
        inicio, n = d['B']
        mi = d['material']
        tex = tabla.materials[mi]['tex']
        if not n or (tex != 0xffffffff and tex >= len(modelo.tex)):
            continue
        if d['prim'] == 5:
            sec = indices[inicio:inicio+n+2]
            tris = (mr.strip_tri(sec, j) for j in range(len(sec)-2))
        else:
            sec = indices[inicio:inicio+n*3]
            tris = (sec[j:j+3] for j in range(0, len(sec)-2, 3))
        for tri in tris:
            if len(set(tri)) == 3 and max(tri) < avb.n:
                caras.append(tri)
                materiales.append(mi)
    return SimpleNamespace(uv=uv, tris=np.asarray(caras, int), tri_mat=materiales, mats=tabla.materials)


def _dds(datos, t):
    inicio = t['bitmap_abs'] - 128
    return datos[inicio:inicio+t['size']]


def _reservar(amb, donor, dibujo, forzada, tinte):
    """Reutilizar por contenido, no por índice. Si no hay una plantilla
    compatible, el injertador normal resuelve el recorte y la rampa."""
    import limites
    import texture_b3 as tb
    from awg_vertex_buffer import AwgVertexBuffer
    from injertar_pelo import DrawTable, _recolor_rampa
    from vista_heroe import _reserva_atlas

    origen = DrawTable(AwgVertexBuffer._parse(donor))
    destino = DrawTable(AwgVertexBuffer._parse(amb))
    mi = origen.draws[dibujo]['material']
    mat = origen.materials[mi]
    if mat['tex'] == 0xffffffff:
        return None
    tex = tb.parse_azt(amb)[1]
    azt, fuentes = tb.parse_azt(donor)
    if tinte is not None:
        if mat['shader'] == 0xffffffff or forzada is not None:
            return None
        # La rampa propia viaja con la pieza. Aplicar el mismo tinte de pelo
        # sin buscar una rampa aproximada ni tocar la textura del cuerpo.
        rampa = fuentes[mat['shader']]
        src = fuentes[mat['tex']]
        if src['size'] != 128 + src['w']*src['h']:
            return None
        donor, _ = _recolor_rampa(donor, src, rampa, donor, [rampa], tinte)
    nuevas = []

    def indice(i):
        if i == 0xffffffff:
            return i
        dds = _dds(donor, fuentes[i])
        for t in tex:
            if t['size'] != len(dds):
                continue
            local = _dds(amb, t)
            if local == dds:
                return t['idx']
        if dds[84:88] != b'DXT3' or len(dds) != 128 + fuentes[i]['w']*fuentes[i]['h']:
            return None
        nuevas.append((donor, azt, fuentes[i]))
        return len(tex)+len(nuevas)-1

    ti = indice(mat['tex'])
    ri = indice(mat['shader']) if forzada is None else int(forzada)
    if ti is None or ri is None or len(tex)+len(nuevas) > 255:
        return None
    # La cabecera de la tabla y los offsets del resto de grupos los actualiza
    # el mismo escritor que para las reservas de unidades completas.
    if nuevas:
        amb = _reserva_atlas(amb, nuevas)
    datos = bytearray(limites.encajar(amb, dbz3_modelo_sin_limites=True, materiales=[(0, ti)]))
    v = AwgVertexBuffer._parse(datos)
    nuevo = DrawTable(v)
    src = origen.mat_base + 80*mi
    dst = nuevo.mat_base + 80*destino.n_mat
    datos[dst:dst+80] = donor[src:src+80]
    struct.pack_into('>II', datos, dst+48, ti, ri)
    if ri != 0xffffffff:
        n = struct.unpack_from('>I', datos, v.awg0+24)[0]
        struct.pack_into('>I', datos, v.awg0+24, max(n, ri+1))
    return bytes(datos), destino.n_mat, sum(d['group_bone'] == 0 for d in destino.draws), ti, ri


def injertar(amb, ex, donor, dibujo, **opciones):
    import injertar_pelo as ip
    if ex.get('huesos') is not None:
        try:
            reserva = _reservar(amb, donor, dibujo, opciones.get('ramp_forzada'), opciones.get('tinte'))
        except ValueError:
            reserva = None  # AZT no ampliable: usar los huecos del atlas original
        if reserva is not None:
            base, mi, di, ti, ri = reserva
            data, r = ip.injertar_nativo(base, ex, b'', 0, material_host=mi)
            if data == base:
                return amb, r
            r['scouter'] = 'draw %d material %d (tex %d, rampa %d), DDS nativo' % (di, mi, ti, ri)
            return data, r
    return ip.injertar_nativo(amb, ex, donor, dibujo, **opciones)
