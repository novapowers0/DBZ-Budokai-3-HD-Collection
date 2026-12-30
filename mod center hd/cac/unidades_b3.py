"""Propiedad de las piezas B3. Se calcula del AMB local antes de recolorear o soldar.

Las claves virtuales de CAC-17 son semánticas (no son índices de AZT). Entrada 0:
prenda completa; 1..5: bandas de valor del original. Los cuatro mandos históricos
son los valores por defecto de exterior, pantalón, guantes y botas.
"""
from collections import defaultdict
from copy import copy
import hashlib
import cache_montaje
import struct

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

import cac17_materiales as bc2
from injertar_pelo import triangulos_por_draw


# CAC/1412: catálogo de donantes y análisis de prendas reutilizables entre
# montajes del mismo proceso (daemon) y entre procesos (caché .c13 por firma).
_CAT_MEM = {}
_UNIDADES_MEM = {}


def _unidades(v, m, solo_uv=False):
    # No conservar el modelo: las variantes y el tinte pueden cambiarlo
    # después. Sólo se comparten análisis de una misma geometría y textura.
    h = hashlib.sha256(m.data)
    for arr in (m.tris, m.tri_mat, m.vbone, m.uv):
        h.update(np.ascontiguousarray(arr))
    key = (h.digest(), m.avb.awg0, solo_uv)
    if key in _UNIDADES_MEM:
        u = copy(_UNIDADES_MEM[key])
        u.modelo = m
        return u
    u = Unidades(v, m)
    u.solo_uv = solo_uv
    if len(_UNIDADES_MEM) >= 12:
        _UNIDADES_MEM.pop(next(iter(_UNIDADES_MEM)))
    _UNIDADES_MEM[key] = copy(u)
    _UNIDADES_MEM[key].modelo = None
    return u


def _preparar_analisis(v, m, solo_uv):
    """(filas de lista(), prendas presentes por zona de sustitucion)."""
    u = _unidades(v, m, solo_uv)
    prendas_por_zona = {}
    sust = u.sustituye
    for zs in np.unique(sust):
        mask = sust == zs
        if not mask.any():
            continue
        prendas_por_zona[str(zs)] = [PRENDAS[int(z)] for z in np.unique(u.zona[mask]) if z >= 0]
    rows = list(lista(v, m, u))
    return rows, prendas_por_zona


def _visibles_de_zonas(prendas_por_zona, zonas):
    out = []
    for p in PRENDAS:
        if any(p in prendas_por_zona.get(str(z), ()) for z in zonas):
            out.append(p)
    return out


PRENDAS = ('Exterior', 'Pantalon', 'Guantes', 'Botas', 'Interior', 'Faja',
           'Munequeras', 'Chaqueta', 'Accesorios')
CLAVE = 16000
PROTEGIDO = -1

# Los dos trajes de 16 no llevan HAIR y su cresta no es negra. Videl usa
# WIG u OBJ1 fuera de BODY. Verificar los dibujos, no extender por tono.
CRESTA = ((2, 'X16G_BODY', 282),)
PELOS = {70: CRESTA, 71: CRESTA, 410: ((16, 'XVDL_WIG', 289), (17, 'XVDL_WIG', 33))}


def seleccion(v, modelo, fid, zonas):
    if fid not in PELOS:
        return v._seleccion_pelo_b3(modelo, fid, zonas)
    td = np.array([d for d, _ in triangulos_por_draw(modelo)])
    for i, etiqueta, n in PELOS[fid]:
        if (len(td) != len(modelo.tris) or i >= len(modelo.table.draws)
                or modelo.table.draws[i]['label'] != etiqueta or np.count_nonzero(td == i) != n):
            raise ValueError(f'pelo {fid}: no coincide el dibujo {i}')
    return np.flatnonzero(np.isin(td, [i for i, _, _ in PELOS[fid]]))


def corte(v, modelo):
    # En el anfitrión pueden haberse añadido dibujos al final de BODY. Usar
    # la etiqueta del grupo, nunca el ordinal global del accesorio desplazado.
    mascara = v._pelo_recortable(modelo)
    if modelo.labels[0] == 'XVDL_BODY':
        grupos = np.asarray([modelo.table.draws[d]['label'] for d, _ in triangulos_por_draw(modelo)])
        coletas = np.asarray(['HAIR' in l for l in modelo.labels])[modelo.vbone[modelo.tris]].all(axis=1)
        mascara |= np.isin(grupos, ['XVDL_WIG', 'OBJ1']) | coletas
    elif modelo.labels[0] == 'X16G_BODY':
        d = modelo.table.draws[2]
        if d['B'][1]:
            mascara[seleccion(v, modelo, 70, None)] = True
    return mascara


def activa(f):
    return bool(f and f.get('_piezas_b3') == 1)


def reposo_coletas(m, p, n, mundos):
    """411: sin simulación secundaria en HEAD, resolver el reposo por gravedad.

    La pose de enlace y el clip de espera dejan HAIR2 hacia la cara. La goma
    y ambas secciones giran como una sola pieza alrededor de HAIR1. La misma
    rotación se aplica a las normales; no se cambia la longitud de la cadena.
    """
    p, n = p.copy(), n.copy()
    for lado in ('L', 'R'):
        raiz, extremo = (m.labels.index('XVDL_' + lado + 'HAIR' + j) for j in ('1', '2'))
        if m.parent[extremo] != raiz or m.parent[raiz] != m.bone('HEAD'):
            raise ValueError('411: jerarquía de coleta desconocida')
        pivote = mundos[raiz, :3, 3]
        eje = mundos[extremo, :3, 3] - pivote
        if not np.linalg.norm(eje) > 0:
            raise ValueError('411: cadena de longitud nula')
        eje = eje / np.linalg.norm(eje)
        abajo = np.array([0., -1., 0.])
        coseno = eje @ abajo
        if coseno < -0.999999:
            raise ValueError('411: reposo ambiguo')
        x, y, z = np.cross(eje, abajo)
        k = np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]])
        rot = np.eye(3) + k + k @ k / (1 + coseno)
        sel = np.isin(m.vbone, [raiz, extremo])
        p[sel] = (p[sel] - pivote) @ rot.T + pivote
        n[sel] = n[sel] @ rot.T
    return p, n


def entre_formas(f):
    # Las bandas y los índices de atlas no son portables entre formas.
    claves = {str(CLAVE + i) for i in range(len(PRENDAS))}
    return '|'.join(s for s in f.get('texcol', '').split('|')
                    if s.partition(',')[0] in claves and s.partition(',')[2].startswith('0,')) if activa(f) else ''


def colores(v, f):
    t = v.texcol_de(f)
    out = {}
    for i, nombre in enumerate(PRENDAS):
        pal = dict(t.get(CLAVE + i, {}))
        if i < min(4, len(f.get('partes', ()))):
            pal.setdefault(0, tuple(f['partes'][i]))
        pal = {k: c for k, c in pal.items() if tuple(c) != v.CERO}
        if pal:
            out[nombre] = pal
    return out


def _prenda(familia, huesos, n, z):
    """Reglas por topología, independientes del orden de materiales en cada forma."""
    if 'SCARF' in huesos:  # 76: pañuelo, con una costura anclada a la cabeza
        return 'Accesorios'
    if ('HAIR' in huesos or 'HEAD' in huesos or 'FACE' in huesos or 'M_' in huesos
            or 'WIG' in huesos or (familia == 'XVDL_BODY' and 'OBJ1' in huesos)):
        return None
    if 'FOOT' in huesos:
        return 'Botas' if z in ('piernas', 'botas') else None
    if 'LEG' in huesos:
        return 'Pantalon' if z in ('torso', 'piernas') else None
    if 'HAND' in huesos:
        return 'Guantes'
    if 'OBI' in huesos or 'WCLOTH' in huesos or huesos == 'STMC':
        return 'Faja'
    if familia == 'XGOK_BODY':
        if n == 124 and 'CHEST' in huesos and 'ARMROT' in huesos:
            return 'Interior'
        if n == 108 and 'ARM2' in huesos and 'STMC' in huesos:
            return 'Munequeras' if z == 'guantes' else 'Faja'
    if familia == 'XTRX_BODY' and ('COLLAR' in huesos or 'ARM' in huesos and n != 284):
        return 'Chaqueta'
    if 'ARM2' in huesos and 'ARM1' not in huesos and 'CHEST' not in huesos:
        return 'Munequeras'
    if z == 'accesorios' or 'TAIL' in huesos:
        return 'Accesorios'
    return {'torso': 'Exterior', 'piernas': 'Pantalon', 'guantes': 'Guantes', 'botas': 'Botas'}.get(z)


class Unidades:
    """Una tabla por donante. La zona de sustitución no es la de tinte."""
    def __init__(self, v, m):
        self.modelo = m
        self.solo_uv = False
        self.sustituye = np.asarray(v._zonas_pieza_b3(m))
        self.draw = np.array([d for d, _ in triangulos_por_draw(m)], int)
        if len(self.draw) != len(m.tris):
            raise ValueError('mapa AWG incompleto')
        self.zona = np.full(len(m.tris), PROTEGIDO, np.int16)
        self.texturas = bc2.dxt3(bytes(m.data))
        self.piel = v._piel_rampa(m)
        sufijos = [v._clave_hueso_b3(l) for l in m.labels]
        for d in np.unique(self.draw):
            idx = np.flatnonzero(self.draw == d)
            mat = m.mats[m.tri_mat[idx[0]]]
            if mat['shader'] == self.piel or mat['tex'] not in self.texturas:
                continue
            bones = m.vbone[m.tris[idx]]
            huesos = ' '.join(sorted({sufijos[b] for b in bones.flat}))
            for i, bb in zip(idx, bones):
                # La promoción por textura del injertador no separa faja y puños.
                z = self.sustituye[i]
                grupo = huesos
                if 'ARM' in huesos and ('LEG' in huesos or 'FOOT' in huesos):
                    # 400: un mismo dibujo lleva muñequeras y zapatos; 146/149:
                    # el material atraviesa torso, brazos, piernas y pies.
                    grupo = ' '.join(sufijos[b] for b in bb)
                elif 'ARM2' in huesos and 'STMC' in huesos:
                    z = 'guantes' if any('ARM2' in sufijos[b] for b in bb) else 'torso'
                p = _prenda(m.labels[0], grupo, len(idx), z)
                if p:
                    self.zona[i] = PRENDAS.index(p)
        self._mask = {}
        self._cortes = {}

    def ficha(self, indices):
        m = self.modelo
        mats = sorted(set(map(int, m.tri_mat[indices])))
        return dict(tris=len(indices), ventanas=len(np.unique(m.tris[indices])),
                    dibujos=sorted(set(map(int, self.draw[indices]))),
                    materiales=[(k, int(m.mats[k]['tex']), int(m.mats[k]['shader'])) for k in mats],
                    huesos=[m.labels[k] for k in np.unique(m.vbone[m.tris[indices]])],
                    prendas=[PRENDAS[z] for z in np.unique(self.zona[indices]) if z >= 0])

    def cortes(self, v, z):
        """Una escala por prenda, aunque cruce varios atlas. Igual en el editor y al hornear."""
        if z not in self._cortes:
            rgb = []
            for ti, bloques in self.mascaras(v, [PRENDAS[z]]).items():
                sel = (bloques == z).repeat(4, 0).repeat(4, 1)
                if sel.any():
                    rgb.append(bc2.leer(self.modelo.data, self.texturas[ti])[sel, :3])
            if not rgb:
                return None
            muestras = np.vstack(rgb)
            cortes = np.quantile(muestras.max(axis=-1), [.2, .4, .6, .8])
            self._cortes[z] = cortes, muestras
        return self._cortes[z]

    def mascaras(self, v, pedidos):
        """Un solo dueño por bloque RGB BC2. Ni último polígono gana ni wrap en los bordes."""
        m = self.modelo
        ids = {int(m.mats[mi]['tex']) for mi, z in zip(m.tri_mat, self.zona)
               if z >= 0 and PRENDAS[z] in pedidos}
        faltan = ids - self._mask.keys()
        if faltan:
            grupos = defaultdict(lambda: defaultdict(list))

            def agregar(modelo, alt=None):
                for i, mi in enumerate(modelo.tri_mat):
                    mat = modelo.mats[mi]
                    ti = mat['tex']
                    if ti not in faltan:
                        continue
                    z = self.zona[i] if alt is None else PROTEGIDO
                    if alt and alt.endswith(('_LHAND', '_RHAND')) and mat['shader'] != self.piel:
                        z = PRENDAS.index('Guantes')
                    grupos[ti][z].append(modelo.uv[modelo.tris[i]])

            agregar(m)
            for nombre, awg in m.variants().items():
                if nombre.endswith(('_FACE', '_LHAND', '_RHAND')):
                    if self.solo_uv:
                        from atlas_pulido import variante
                        agregar(variante(v.mr, m, awg), nombre)
                    else:
                        agregar(v.mr.Model(m.data, awg=awg), nombre)
            for ti, grupos_t in grupos.items():
                t = self.texturas[ti]
                h, w = t['h'], t['w']
                libre = -2
                bloques = np.full((h // 4, w // 4), libre, np.int16)
                for z, tris in grupos_t.items():
                    cobertura = Image.new('L', (w, h))
                    dibujo = ImageDraw.Draw(cobertura)
                    for uv in np.asarray(tris) * (w, h):
                        dibujo.polygon(uv.ravel().tolist(), fill=1)
                    # Incluir la huella bilineal antes de reducir a bloques.
                    mask = np.asarray(cobertura.filter(ImageFilter.MaxFilter(3)))
                    usados = mask.reshape(h // 4, 4, w // 4, 4).any(axis=(1, 3))
                    bloques[usados] = np.where(bloques[usados] == libre, z, PROTEGIDO)
                self._mask[ti] = bloques
        return {k: self._mask[k] for k in sorted(ids)}


def _bandas(rgb, cortes):
    return np.searchsorted(cortes, rgb.max(axis=-1), side='right') + 1


def donante(v, m, f):
    data, cambios = pintar(v, m, f)
    return v.mr.Model(data) if cambios else m


def _filas(v, afs, fid, base, solo_uv, conteo):
    # El sello se registra incluso en un acierto de memoria: la siguiente
    # vista debe invalidarse si cambia sólo este donante (incluido un mod).
    rev = getattr(afs, 'revision_cache', None)
    cache = item = None
    if rev:
        if base is None:
            afs.raw(fid)
            sello = afs.fuentes_cache[int(fid)]
        else:
            sello = hashlib.sha256(base.data).hexdigest()
        cache = cache_montaje.etapa(afs, 'catalogo', fid, sello, solo_uv)
        if cache.llave in _CAT_MEM:
            conteo['memoria'] += 1
            return _CAT_MEM[cache.llave]
        item = cache.leer()
        if item is not None:
            conteo['disco'] += 1
    if item is None:
        if base is None:
            conteo['modelos'] += 1
            base = v.mr.Model(afs.entry(fid))
        item = _preparar_analisis(v, base, solo_uv)
        if cache:
            cache.guardar(item)
    if cache:
        if len(_CAT_MEM) >= 96:
            _CAT_MEM.pop(next(iter(_CAT_MEM)))
        _CAT_MEM[cache.llave] = item
    return item


def catalogo(v, m, f, afs):
    solo_uv = f.get('dbz3_cac100_pulido') == 1
    conteo = defaultdict(int)
    base, _ = _filas(v, afs, None, m, solo_uv, conteo)
    filas = {s.split()[3]: s for s in base}
    fuentes = defaultdict(set)
    for z in (*v.B3_ZONAS, 'accesorios'):
        fid = int(f.get('b3_' + z, -1))
        if 0 <= fid < 3000:
            fuentes[fid].add(z)
    for fid, parte, _ in v.capas_de(f):
        if parte != 'pelo':
            fuentes[fid].add(v._zona_de_capa(parte))
    for fid, zonas in fuentes.items():
        try:
            rows, prendas = _filas(v, afs, fid, None, solo_uv, conteo)
            visibles = _visibles_de_zonas(prendas, zonas)
            for s in rows:
                if s.split()[3] in visibles:
                    filas[s.split()[3]] = s
        except (ValueError, KeyError, OSError, IndexError):
            continue  # una pieza rechazada no debe invalidar el catálogo del cuerpo
    print('CAC-13: catalogo prendas disco=%d memoria=%d modelos=%d' % (
        conteo["disco"], conteo["memoria"], conteo["modelos"]))
    return [filas[n] for n in PRENDAS if n in filas]


def lista(v, m, u=None):
    """Filas virtuales de Textura/Entrada. Se conservan también las texturas físicas."""
    u = u or _unidades(v, m, False)
    u.mascaras(v, PRENDAS)
    for z, nombre in enumerate(PRENDAS):
        escala = u.cortes(v, z)
        if escala is None:
            continue
        cortes, rgb = escala
        bandas = _bandas(rgb, cortes)
        paleta = []
        for i in range(6):
            muestra = rgb[bandas == i]
            c = np.median(muestra if len(muestra) else rgb, axis=0)
            paleta.append('%d,%d,%d' % tuple(np.rint(c).astype(int)))
        yield '%d 6 1 %s %s' % (CLAVE + z, nombre, ';'.join(paleta))


def pintar(v, m, f, u=None):
    pedidos = colores(v, f)
    if not pedidos:
        return bytes(m.data), {}
    if u is None:
        u = _unidades(v, m, f.get('dbz3_cac100_pulido') == 1)
    else:
        u.solo_uv = f.get('dbz3_cac100_pulido') == 1
    data = bytearray(m.data)
    cuenta = defaultdict(int)
    for ti, bloques in u.mascaras(v, pedidos).items():
        t = u.texturas[ti]
        a = t['bitmap_abs']
        fin = a + t['w'] * t['h']
        img = bc2.leer(data, t)
        out = img.copy()
        for nombre, paleta in pedidos.items():
            mask = bloques == PRENDAS.index(nombre)
            if not mask.any():
                continue
            sel = mask.repeat(4, 0).repeat(4, 1)
            base = img[sel].astype(np.float32) / 255
            nuevo = base.copy()
            if 0 in paleta:
                nuevo = v.tenir(base, paleta[0])
            if paleta.keys() - {0}:
                cortes, _ = u.cortes(v, PRENDAS.index(nombre))
                bandas = _bandas(img[sel, :3], cortes)
                for k, hsv in paleta.items():
                    sub = bandas == k
                    if k and sub.any():
                        nuevo[sub] = v.tenir(base[sub], hsv)
            out[sel, :3] = np.rint(nuevo[:, :3] * 255).astype(np.uint8)
            cuenta[nombre] += int(mask.sum())
        data[a:fin] = bc2.reempacar(data[a:fin], img, out)
    return bytes(data), dict(cuenta)


def mandos(m, idx, num, limite):
    """Mantener los primeros ids CAC-16. Asociar el exceso a la isla más cercana
    en reposo, primero por vértice coincidente y después por centro. Nunca
    recalcular tras ocultar: cambiarían los mandos de los demás mechones.
    """
    if not len(num) or num.max() < limite:
        return num
    p = m.posed()[0]
    islas = [p[np.unique(m.tris[idx[num == i]])] for i in range(int(num.max()) + 1)]
    centros = np.array([a.mean(axis=0) for a in islas])
    original = np.vstack(islas[:limite])
    dueños = np.repeat(np.arange(limite), [len(a) for a in islas[:limite]])
    ids = np.arange(len(islas))
    for i in range(limite, len(ids)):
        dist = ((islas[i][:, None] - original) ** 2).sum(axis=2).min(axis=0)
        candidatos = np.unique(dueños[dist == dist.min()])
        ids[i] = candidatos[np.argmin(((centros[candidatos] - centros[i]) ** 2).sum(axis=1))]
    return ids[num]


def liberar_pelo(v, data, base, recorte, limite):
    """Retirar sólo el prefijo del VB que ocupaba el pelo ya sustituido.

    En 264 son tres dibujos completos seguidos. Sus bytes quedan como relleno
    anterior al VB; ni las ventanas vivas, ni el IB, ni la paleta se desplazan.
    El índice global y los rangos de cada dibujo se rebajan en la misma cantidad.
    No se puede reciclar un dibujo parcial (p. ej. cejas en la cara).
    """
    from awg_vertex_buffer import WINDOW

    m = v.mr.Model(data)
    a = m.avb
    huecos = {(base.table.draws[i]['group_bone'], base.table.draws[i]['k'])
              for i in recorte.get('ocultos_bajo_capas', ())}
    dibujos = sorted(m.table.draws, key=lambda d: d['A'][0])
    inicio = 0
    for d in dibujos:
        if d['B'][1] or (d['group_bone'], d['k']) not in huecos or d['A'][0] != inicio:
            break
        inicio += d['A'][1]
    quitar = inicio - inicio % 4  # conservar alineación a 16 bytes
    if not quitar or not 0 < a.n - quitar <= limite:
        raise ValueError(f'pelo y cráneo: {a.n} ventanas, {quitar} reutilizables, tope {limite}')
    b = bytearray(data)
    vb, longitud = struct.unpack_from('>2I', b, a.awg0 + 0x28)
    if a.awg0 + vb != a.vb0 or longitud != a.n * WINDOW or a.vb0 + longitud != a.ib_abs:
        raise ValueError('disposición de ventanas no reconocida')
    struct.pack_into('>2I', b, a.awg0 + 0x28, vb + quitar * WINDOW, longitud - quitar * WINDOW)
    ib = np.frombuffer(b, dtype='>u2', count=a.n_ib, offset=a.ib_abs)
    for d in dibujos:
        x, n = d['A']
        s, c = d['B']
        if c:
            if d['prim'] not in (4, 5):
                raise ValueError('primitiva desconocida')
            largo = c + 2 if d['prim'] == 5 else c * 3
            usados = ib[s:s + largo]
            if x < quitar or len(usados) != largo or usados.min() < quitar or usados.max() >= a.n:
                raise ValueError('ventanas de pelo compartidas con otro dibujo')
        ini = max(0, x - quitar)
        struct.pack_into('>2I', b, d['abs'] + 0x38, ini, max(0, x + n - quitar) - ini)
    # Los rangos pueden solaparse. Traducir el IB una sola vez, respetar el relleno.
    validos = ib < a.n
    ib[validos] = np.maximum(ib[validos], quitar) - quitar
    data = bytes(b)
    final = v.mr.Model(data)
    if (final.avb.n != a.n - quitar or not np.array_equal(final.tris + quitar, m.tris)
            or not np.array_equal(final.tri_mat, m.tri_mat)
            or not np.array_equal(final.vbone, m.vbone[quitar:])):
        raise ValueError('la reserva altera el dibujo o los huesos')
    return data, quitar
