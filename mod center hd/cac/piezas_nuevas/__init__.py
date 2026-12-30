"""Armario experimental del creador: un dibujo y una textura independiente por patrón."""
from .catalogo import POR_ID, TEX, seleccion


def separar(ficha):
    # No entregar números de patrón a CAC-11, tampoco si la opción está
    # apagada, se ha cambiado de cuerpo o se ha importado una zona inválida.
    claves = ['orig%d' % i for i in range(1, 5) if int(ficha.get('orig%d' % i, -1)) in POR_ID]
    if not claves:
        return ficha, []
    piezas = seleccion(ficha)
    limpia = ficha.copy()
    for k in claves:
        limpia.pop(k)
    return limpia, piezas


def tintes(v, ficha):
    if ficha.get('_piezas_nuevas') == 1:
        return {k: pal for k, pal in v.texcol_de(ficha).items() if TEX <= k < TEX+4}
    return {}


def con_piezas(v, raw, ficha, juego, afs, mapa):
    limpia, piezas = separar(ficha)
    if limpia is ficha:
        return None
    # Resolver pelo y capas con el montador existente ANTES de añadir telas.
    # El dibujo nuevo nunca pasa por recorte de pelo ni tinte de rasgos.
    base, r = v.combate_bin(raw, limpia, juego, afs, mapa_vista=mapa)
    if piezas:
        base, r['nuevas'] = montar(v, base, piezas, tintes(v, ficha))
    return base, r


def con_formas(v, afs, fid, ficha, juego, resumen):
    limpia, piezas = separar(ficha)
    if limpia is ficha:
        return None
    formas = v.formas_ssj(afs, fid, limpia, juego, resumen)
    if not piezas:
        return formas
    cuerpo = int(ficha['cuerpo'])
    # No vestir naves, invitados de definitivas ni participantes de Absorción.
    fin = {27: 5, 38: 2, 35: 4}.get(cuerpo, v.rb.IDS[cuerpo]['forms'])
    colores = tintes(v, ficha)
    out = []
    for data, i in formas:
        if i < fin:
            data, montaje = montar(v, data, piezas, colores)
            resumen.setdefault('montaje_formas', {}).setdefault(i, {})['nuevas'] = montaje
        out.append((data, i))
    return out


def paleta(p):
    rgb = lambda s: tuple(bytes.fromhex(s))
    base, ribete = rgb(p.color), rgb(p.ribete)
    return (base, tuple(int(x*.72) for x in base), ribete, (253, 245, 220),
            (46, 35, 56), tuple(int(x*.64) for x in ribete))


def filas(piezas, w, h):
    return ['%d %d %d %s %s' % (TEX+p.slot, w, h, p.corte,
            ';'.join('%d,%d,%d' % c for c in paleta(p))) for p in piezas]


def estampar(v, p, w, h, colores):
    import numpy as np
    y,x = np.mgrid[:h,:w]
    u, t = (x+.5)/w, (y+.5)/h
    etiqueta = np.zeros((h,w), np.uint8)
    d = abs(t-.5)
    if p.acabado == 'pliegue':
        surco = (3*t + .42*np.sin(4*np.pi*u) + u) % 1
        etiqueta[surco < .21] = 1
        etiqueta[surco < .042] = 4
    elif p.acabado == 'cruce':
        cinta = np.minimum((4*u+t*2)%1, (4*u-t*2)%1)
        etiqueta[cinta < .18] = 1
        etiqueta[cinta < .048] = 5
    elif p.acabado == 'esmalte':
        arco = np.hypot((u*4+.5)%1-.5, 1.65*(t-.5))
        etiqueta[arco < .414] = 4
        etiqueta[arco < .37] = 5
        etiqueta[arco < .319] = 2
        etiqueta[(arco < .25) & (t > .57)] = 3
    elif p.acabado == 'lamina':
        union = (t*4+.28*abs(np.cos(4*np.pi*u)))%1
        etiqueta[union < .24] = 1
        etiqueta[union < .064] = 4
    elif p.acabado == 'rejilla':
        etiqueta[d < .205] = 1
        etiqueta[(d < .16) & (abs((u*16+.5)%1-.5) < .285)] = 4
        etiqueta[(d < .093) & (abs((u*16+.5)%1-.5) < .165)] = 2
    else:
        etiqueta[d < .145] = 4
        etiqueta[d < .105] = 2
        etiqueta[d < .064] = 5
    etiqueta[d > .306] = 4
    etiqueta[d > .331] = 5
    etiqueta[d > .373] = 2
    etiqueta[(d > .435) & (d < .455)] = 3
    etiqueta[d > .47] = 4
    # Alfa cero = la rampa del material interviene en la luz de la tela.
    rgba = np.zeros((h, w, 4), dtype=np.float32)
    rgba[:,:,:3] = np.asarray(paleta(p))[etiqueta] / 255.
    pedidos = {i: c for i, c in colores.items() if c != v.CERO}
    if 0 in pedidos:
        pedidos.setdefault(1, pedidos[0])
    for i, c in pedidos.items():
        tono, sat, valor = v.objetivo(c)
        if i == 1 and 1 not in colores:
            valor *= .72
        import colorsys
        rgba[etiqueta == i, :3] = colorsys.hsv_to_rgb(tono/360., sat, valor)
    return np.rint(np.clip(rgba, 0, 1)*255).astype(np.uint8)


def montar(v, raw, piezas, tinte):
    if not piezas:
        return raw, {}
    import texture_b3 as tb
    import numpy as np
    from limites import encajar, Pieza
    from b3_gateway import DrawTable, WINDOW_BUDGET
    from .taller import Maniqui, modelar
    m = v.mr.Model(raw)
    d = Maniqui(m)
    table = DrawTable(m.avb)
    _, atlas = tb.parse_azt(raw)
    # Conservar sólo las constantes de un material opaco toon del cuerpo.
    # La cabecera DDS se exige idéntica por formato, no se toma su imagen.
    candidatos = []
    for i, mat in enumerate(m.mats[:table.n_mat]):
        t = mat['tex']
        if mat['blend'] or mat['env'] or mat['shader'] >= len(m.tex) or t >= len(atlas):
            continue
        h, w = m.tex[t].shape[:2]
        if min(h,w) >= 64 and m.tex[t][:,:,3].mean() < .25:
            candidatos.append((abs(h-128)+abs(w-128), -int(np.count_nonzero(m.tri_mat == i)), i, t, w, h))
    if not candidatos:
        raise ValueError('no hay plantilla con rampa y DDS de tela')
    _, _, mat, t, w, h = min(candidatos)
    fin = atlas[t]['bitmap_abs']
    libres = WINDOW_BUDGET - m.avb.n
    for compacto in (False, True):
        dibujos = [modelar(d, p, compacto) for p in piezas]
        ventanas = sum(len(x.vertices) for x in dibujos)
        if ventanas <= libres:
            break
    else:
        raise ValueError('faltan %d ventanas para el conjunto' % (ventanas-libres))
    material, texturas, lotes, datos = [], [], [], []
    for i, (p, x) in enumerate(zip(piezas, dibujos)):
        rgba = estampar(v, p, w, h, tinte.get(TEX+p.slot, {}))
        texturas.append((t, raw[fin-128:fin] + tb.encode_dxt3(rgba)))
        material.append((mat, len(atlas)+i))
        lotes.append(Pieza(table.n_mat+i, x.vertices, x.tris))
        datos.append(dict(id=p.id, zona=p.zona, nombre=p.nombre, tris=len(x.tris), ventanas=len(x.vertices),
                          textura=len(atlas)+i, tam=[w,h], rampa=int(m.mats[mat]['shader']),
                          ejes=sorted(set(m.labels[hueso] for *_,hueso in x.vertices))))
    # El escritor de Astra-12 es el que conserva íntegros VB, IB y DDS.
    # Su permiso de escritura es local a la llamada. No se habilita el
    # roster sin límites ni se añaden huesos ni se rebasa WINDOW_BUDGET.
    nuevo = encajar(raw, lotes, materiales=material, texturas=texturas, dbz3_modelo_sin_limites=True)
    from awg_vertex_buffer import AwgVertexBuffer
    if AwgVertexBuffer._parse(nuevo).n != m.avb.n+ventanas:
        raise ValueError('el presupuesto difiere tras serializar')
    return nuevo, dict(piezas=datos, paleta=filas(piezas, w, h), compacto=compacto)
