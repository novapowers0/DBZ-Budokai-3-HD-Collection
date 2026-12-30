"""Extensión aditiva de un #AMB de personaje HD. Todos los offsets son BE.

No reutilizar el espacio de nombres para ejes ni el relleno del IB para TABLE.
Se inserta en cada array, conservando el índice y el orden de recorrido de los
ejes antiguos. Sólo se admiten hojas nuevas tras la última rama del árbol.
"""
import math
import struct
from bisect import bisect_right
from dataclasses import dataclass
from itertools import accumulate

from awg_vertex_buffer import AwgVertexBuffer, be32 as u, set32 as put
from skin_slots import palette_table

AWO = 0x40
# obj+8: 256 punteros de 4 B; obj+0x408: puntero de matrices. El vertice guarda el hueso en 1 byte y la entrada 0 de la
# paleta es el centinela: 255. Mas de 128 pide un juego con dbz3_modelo_grande (docs/03_formatos/MODELOS_GRANDES.md).
MAX_EJES = 255
MAX_PALETA = 256


@dataclass(frozen=True)
class Hoja:
    nombre: str
    origen: tuple  # traslación en el espacio del padre; orientación heredada


def comprobar(v):
    b, g = v.data, v.awg0
    if (b[:4] != b'#AMB' or u(b, 4) != 32 or u(b, 12) != 2 or u(b, 32) != AWO
            or b[AWO:AWO+4] != b'#AWO' or b[g:g+4] != b'#AWG'
            or AWO + u(b, 36) > u(b, 48) or u(b, 48) + u(b, 52) > len(b)
            or b[u(b, 48):u(b, 48)+4] != b'#AZT'):
        raise ValueError('se necesita #AMB de dos hijos #AWO + #AZT')
    pal = palette_table(v)
    if not pal or pal[0] != 0xffffffff:
        raise ValueError('no hay TABLE válida con centinela; no usar flags')
    if (u(b, g+44) != 44*v.n or g+u(b, g+40) != v.vb0 or
            not 0 <= 2*v.n_ib-u(b, g+52) <= 2 or v.layout() != 'ventana'):
        raise ValueError('VB/IB no canónico')
    return pal


def extender(v, padre, hojas):
    pal = comprobar(v)
    if not hojas:
        return v
    b, g, n, m = v.data, v.awg0, v.bone_count(), len(hojas)
    if n+m > MAX_EJES or len(pal)+m > MAX_PALETA:
        raise ValueError('supera 255 huesos o 256 entradas de la paleta')
    if not 0 <= padre < n:
        raise ValueError('padre fuera del esqueleto')
    nombres = [h.nombre.encode('ascii') for h in hojas]
    if (any(not 0 < len(s) < 32 or b'\0' in s for s in nombres) or
            len(set(v.bone_labels() + [h.nombre for h in hojas])) != n+m):
        raise ValueError('nombre de hueso inválido o repetido')
    if any(len(h.origen) != 3 or not all(map(math.isfinite, h.origen)) for h in hojas):
        raise ValueError('origen inválido')
    labels = b''.join(s.ljust(32, b'\0') for s in nombres)
    rec = AWO+48
    names = AWO+u(b, AWO+36)
    lineas = u(b, AWO+32)
    axes = g+u(b, g+20)
    fin = axes+80*n
    tab = g+u(b, g+56)+4*len(pal)
    end = AWO+u(b, 36)
    if not (u(b, AWO+16) == n and rec+32*n == v.awg_tbl and
            names+32*n <= g and g+64+32*n <= g+u(b, g+32) < axes and
            0 < lineas <= 256 and fin < v.vb0 < tab < end):
        raise ValueError('disposición de esqueleto no soportada')

    # La pose se consume secuencialmente (8208F658). Añadir al final del
    # último subárbol evita renumerar también manos, expresiones y animaciones.
    _, padres = v.bind_worlds()
    last = n-1
    while last != padre and 0 <= padres[last] < last:
        if padres[last] == padre:
            break
        last = padres[last]
    if last != padre and padres[last] != padre:
        raise ValueError('padre fuera de la última rama DFS; use pivotes fijos')
    link = 0 if last == padre else 4  # hijo o hermano
    if u(b, axes+80*last+56+link) or u(b, rec+32*last+8+link):
        raise ValueError('enlace DFS ocupado')

    # Un solo mapa para los tres dominios (archivo, AWO y AWG). Las zonas
    # añadidas se quedan dentro del AWO, antes del AZT. Mantener alineación.
    cortes = [v.awg_tbl, names+32*n, g+64+32*n, fin, tab, end]
    largos = [32*m, 32*m, 32*m, 80*m+((20*m+15) & ~15), 4*m]
    largos[-1] += -sum(largos) % 4096
    largos.append((16*lineas*m+4095) & ~4095)
    cambios = [0, *accumulate(largos)]

    def mov(x):
        return x+cambios[bisect_right(cortes, x)]

    out = bytearray()
    ant = 0
    for pos, tam in zip(cortes, largos):
        out.extend(b[ant:pos])
        out.extend(bytes(tam))
        ant = pos
    out.extend(b[ant:])

    def ptr(o, base):
        val = u(b, o)
        if val:
            if not base <= base+val < end:
                raise ValueError('puntero fuera del AWO')
            put(out, mov(o), mov(base+val)-mov(base))

    put(out, 36, mov(end)-AWO)
    put(out, 48, mov(u(b, 48)))
    put(out, AWO+16, n+m)
    for off in (28, 36):
        ptr(AWO+off, AWO)
    for i in range(v.n_awg):
        ptr(v.awg_tbl+4*i, AWO)
    for off in (20, 32, 40, 48, 56):
        ptr(g+off, g)
    put(out, mov(g)+16, n+m)
    put(out, mov(g)+60, len(pal)+m)
    for i in range(n):
        r, a = rec+32*i, axes+80*i
        zona = AWO+u(b, r+4)
        if not tab <= zona <= end-16*lineas:
            raise ValueError('zona de variantes no canónica')
        for off in (4, 8, 12, 16):
            ptr(r+off, AWO)
        for j in range(lineas):
            ptr(zona+16*j+8, AWO)
        for off in (52, 56, 60, 64):
            ptr(a+off, g)
        arm = g+u(b, a+52)
        if arm != g:
            if not fin <= arm <= v.vb0-20 or u(b, arm) != i or u(b, arm+8) or u(b, arm+16):
                raise ValueError('arm no canónico')
            ptr(arm+4, g)
            ptr(arm+12, g)

    for pos in (mov(cortes[1])-32*m, mov(cortes[2])-32*m):
        out[pos:pos+len(labels)] = labels
    base = mov(axes)
    put(out, rec+32*last+8+link, rec+32*n-AWO)
    put(out, base+80*last+56+link, base+80*n-mov(g))
    for k, h in enumerate(hojas):
        i = n+k
        a = base+80*i
        arm = base+80*(n+m)+20*k
        z = mov(end)-largos[-1]+16*k*lineas
        sig = k+1 < m
        struct.pack_into('>5I', out, rec+32*i, i, z-AWO, 0,
                         rec+32*(i+1)-AWO if sig else 0, rec+32*padre-AWO)
        for j in range(lineas):
            struct.pack_into('>4I', out, z+16*j, 0, i, a-AWO, 0)
        struct.pack_into('>12f5I', out, a, 0, 0, 0, 1, *h.origen, 1, 1, 1, 1, 1,
                         0x9000020c, arm-mov(g), 0, a+80-mov(g) if sig else 0,
                         base+80*padre-mov(g))
        put(out, arm, i)
        put(out, mov(tab)-largos[4]+k*4, i)
    res = AwgVertexBuffer._parse(out)
    if (comprobar(res) != pal+list(range(n, n+m)) or
            res.bind_worlds()[1] != padres+[padre]*m or
            res.bone_labels() != v.bone_labels()+[h.nombre for h in hojas]):
        raise ValueError('no se conservan esqueleto y TABLE')
    return res
