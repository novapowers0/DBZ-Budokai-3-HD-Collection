"""Presupuesto del AWG0. Bajar el detalle de las piezas lisas, nunca del cuerpo."""
from collections import defaultdict

import numpy as np


def _normales(p, t):
    a, b, c = p[t].transpose(1, 0, 2)
    n = np.cross(b - a, c - a)
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1.e-12)


def _candidatos(g):
    # Los índices de cada zona se concatenan sin soldar. Sólo contraer una
    # arista existente: dos piezas contiguas nunca comparten un candidato.
    p, t = g['P'], g['tris']
    vecinos, caras = defaultdict(set), defaultdict(list)
    for i, tri in enumerate(t.tolist()):
        for j, a in enumerate(tri):
            vecinos[a].update((tri[j-1], tri[j-2]))
            caras[a].append(i)
    edges = np.concatenate((t[:, :2], t[:, 1:], t[:, ::2]))
    edges, cuenta = np.unique(np.sort(edges, axis=1), axis=0, return_counts=True)
    borde = set(edges[cuenta == 1].ravel())
    fijos = set(edges[cuenta > 2].ravel())
    normales = _normales(p, t)
    for (a, b), n in zip(edges.tolist(), cuenta):
        if a in fijos or b in fijos or len(vecinos[a] & vecinos[b]) != n:
            continue
        if any(len(caras[k]) == 1 for k in vecinos[a] & vecinos[b]):
            continue  # la arista opuesta dejaría huérfano el tercer vértice
        if g['bones'][a] != g['bones'][b] or not np.array_equal(g['UV'][a], g['UV'][b]):
            continue
        delta = p[b] - p[a]
        # Error al llevar un extremo a los planos del otro. Conservar las
        # puntas y los cambios bruscos de normal antes que las zonas planas.
        coste = delta @ delta * (.03 + max(0., 1. - g['N'][a] @ g['N'][b]))
        for x, y in ((a, b), (b, a)):
            if x in borde and n != 1:
                continue
            error = np.max(np.abs(normales[caras[x]] @ delta))
            yield (float(coste + error**2), x, y, vecinos, caras, normales)


def _reducir(grupos, faltan):
    # Las caras restantes conservan posición, normal, UV y hueso originales.
    # Lotes de estrellas disjuntas; recalcular las vecindades tras cada lote.
    while faltan > 0:
        opciones = [(c, i, *datos) for i, g in enumerate(grupos) for c, *datos in _candidatos(g)]
        ocupados = defaultdict(set)
        cambios = defaultdict(dict)
        for _, i, x, y, vecinos, caras, normales in sorted(opciones, key=lambda a: a[:4]):
            if x in ocupados[i] or y in ocupados[i]:
                continue
            g = grupos[i]
            ix = [k for k in caras[x] if y not in g['tris'][k]]
            if not ix:
                continue
            t = g['tris'][ix]
            nuevo = np.where(t == x, y, t)
            # No invertir ni duplicar caras, ni reducir una isla a una línea.
            otras = {tuple(sorted(g['tris'][k])) for k in caras[y]}
            if any(tuple(sorted(f)) in otras for f in nuevo):
                continue
            if np.any(np.sum(_normales(g['P'], nuevo) * normales[ix], axis=1) < .35):
                continue
            cambios[i][x] = y
            ocupados[i].update({x, y} | vecinos[x] | vecinos[y])
            faltan -= 1
            if not faltan:
                break
        if not cambios:
            raise ValueError('No caben todas las piezas sin perder caras o anclajes (%d ventanas)' % faltan)
        for i, pares in cambios.items():
            g = grupos[i]
            mapa = np.arange(len(g['P']))
            mapa[list(pares)] = list(pares.values())
            t = mapa[g['tris']]
            g['tris'] = t[np.all(t != np.roll(t, 1, axis=1), axis=1)]


def ajustar_presupuesto(model, grupos, quitar, dibujos):
    """Contar exactamente las ventanas que puede reciclar injertar_ropa_multi."""
    from b3_gateway import WINDOW_BUDGET
    from injertar_ropa import _rango_draw
    total = sum(len(np.unique(g['tris'])) for g in grupos)
    exceso = model.avb.n + total - WINDOW_BUDGET
    if exceso <= 0:
        return None
    libres = set(model.tris[quitar].ravel()) - set(model.tris[~quitar].ravel())
    modificados = set(dibujos[quitar])
    for i, d in enumerate(model.table.draws):
        if i not in modificados:
            libres.difference_update(_rango_draw(model.avb, d))
    exceso -= len(libres)
    if exceso <= 0:
        return None
    _reducir(grupos, exceso)
    return dict(original=total, reducidas=exceso, libres=len(libres), tope=WINDOW_BUDGET)
