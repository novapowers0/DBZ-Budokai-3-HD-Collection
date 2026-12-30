"""Unir bordes muy próximos tras un recorte B3, sin mezclar UV ni crear huesos."""
import numpy as np


def unir(puntos, caras, huesos, etiquetas, *, correa=False):
    """Acoplar los extremos separados por la proyección en la prenda.

    Se desplazan juntas las copias UV. Nunca soldar al hueso equivocado,
    invertir una cara ni anclar un colgante articulado al torso.
    """
    t = np.asarray(caras, int)
    if not len(t):
        return 0
    huesos = np.asarray(huesos)
    etiquetas = np.asarray(etiquetas)
    n = 0
    for _ in range(8):
        _, mapa = np.unique(puntos.round(4), axis=0, return_inverse=True)
        mapa = mapa.ravel()
        padre = list(range(len(t)))

        def raiz(i):
            while padre[i] != i:
                padre[i] = padre[padre[i]]
                i = padre[i]
            return i

        enlaces = {}
        for i, ids in enumerate(mapa[t].tolist()):
            a,b,c = sorted(ids)
            for e in ((a,b),(a,c),(b,c)):
                if e[0] != e[1]:
                    padre[raiz(i)] = raiz(enlaces.setdefault(e, i))
        g = np.array([raiz(i) for i in range(len(t))])
        tam = np.bincount(g, minlength=len(t))
        bordes = np.stack((t, np.roll(t, 1, axis=1)), axis=2).reshape(-1, 2)
        grupos = np.repeat(g, 3)
        normales = np.cross(puntos[t[:,1]]-puntos[t[:,0]], puntos[t[:,2]]-puntos[t[:,0]])
        hecho = False
        for grupo in np.flatnonzero((tam > 0) & (tam <= 14)):
            ids = np.unique(t[g == grupo])
            anclas = set(etiquetas[huesos[ids]])
            if correa:
                if not all(x.endswith('CHEST') for x in anclas):
                    continue
                holgura = .16
            elif any(x.endswith('NECK') for x in anclas):
                holgura = .04
            elif len(anclas) == 1 and next(iter(anclas)).endswith('HEAD'):
                holgura = .19 if tam[grupo] == 1 else .095
            else:
                continue
            a = bordes[grupos == grupo]
            b = bordes[(grupos != grupo) & (tam[grupos] >= tam[grupo])]
            b = np.concatenate((b, b[:,::-1]))
            opciones = []
            for x,y in a:
                pares = b[(huesos[b] == huesos[[x,y]]).all(1)]
                if not len(pares):
                    continue
                dist = np.linalg.norm(puntos[pares] - puntos[[x,y]], axis=2).max(1)
                for k in np.flatnonzero(dist <= holgura):
                    opciones.append((dist[k], x, y, *pares[k]))
            for _, x, y, v, w in sorted(opciones):
                if mapa[x] == mapa[y] or mapa[v] == mapa[w]:
                    continue
                q = puntos.copy()
                for origen, destino in ((x,v),(y,w)):
                    q[(mapa == mapa[origen]) & (huesos == huesos[origen])] = puntos[destino]
                cambio = np.any(puntos != q, axis=1)[t].any(1)
                if not cambio.any():
                    continue
                i,j,k = t[cambio].T
                nuevas = np.cross(q[j]-q[i], q[k]-q[i])
                viejas = normales[cambio]
                if np.any((nuevas*viejas).sum(1) < .35*(viejas**2).sum(1)):
                    continue
                puntos[:] = q
                n += 1
                hecho = True
                break
            if hecho:
                break
        if not hecho:
            break
    return n


def rematar(amb):
    """Reproyectar sólo las posiciones soldadas al marco local de cada hueso."""
    from cac100_geometria import Modelo
    model = Modelo(amb)
    puntos = model.xyz.copy()
    if not unir(puntos, np.concatenate(list(model.tris.values())), model.ejes, model.labels):
        return amb
    salida = bytearray(amb)
    xyz = np.frombuffer(salida, '>f4', 11*model.v.n, model.v.vb0).reshape(-1, 11)
    cambios = np.flatnonzero((puntos != model.xyz).any(1))
    for b in np.unique(model.ejes[cambios]):
        ids = cambios[model.ejes[cambios] == b]
        matriz = np.linalg.inv(model.world[b])
        xyz[ids,:3] = puntos[ids] @ matriz[:3,:3].T + matriz[:3,3]
    return bytes(salida)


def recortar_restos(modelo, corte, articulacion):
    """Una cara que perdió todas sus vecinas al cortar pelo o escote
    queda colgando del viejo traje. Conservar las piezas aisladas de origen.
    """
    _, mapa = np.unique(modelo.posed()[0].round(4), axis=0, return_inverse=True)
    t = mapa.reshape(-1)[modelo.tris]
    lados = np.sort(np.stack((t,np.roll(t,1,1)),axis=2),axis=2)
    _, aristas = np.unique(lados.reshape(-1,2),axis=0,return_inverse=True)
    aristas = aristas.reshape(-1,3)
    quitadas = np.isin(aristas, aristas[corte]).any(1)
    usos = np.bincount(aristas[~corte].ravel(),minlength=int(aristas.max())+1)
    sueltas = ~corte & quitadas & (usos[aristas] == 1).all(1)
    for i in np.flatnonzero(sueltas):
        if any(modelo.labels[b].endswith(articulacion) for b in modelo.vbone[modelo.tris[i]]):
            corte[i] = True
    return corte


def heredar_tela(host, donor, usados, posiciones, destino, indices, clave):
    """Fallback para telas sin la cadena secundaria del donante.
    La anilla superior conserva su ancla y el extremo sigue al hueso próximo.
    AWG sólo almacena una entrada de TABLE por vértice.
    """
    from skin_slots import SkinSlots
    tabla = SkinSlots(host.avb).slot_of
    grupos = {}
    for i, hueso in enumerate(donor.vbone[usados]):
        nombre = clave(donor.labels[hueso])
        if nombre in indices or not any(k in nombre for k in ('SCARF','WPAT','WCLOTH')):
            continue
        grupos.setdefault(nombre, []).append(i)
    for nombre, ids in grupos.items():
        p = posiciones[ids]
        bufanda = 'SCARF' in nombre
        eje = -p[:,2] if bufanda else -p[:,1]
        largo = np.ptp(eje)
        if largo < .35:
            continue
        # En las costuras de UV se decide por posición de reposo, sin azar.
        for i, extremo in zip(ids, (eje-eje.min())/largo):
            if extremo < .6:
                continue
            x = posiciones[i,0]
            lado = 'L' if x > 0 else 'R'
            if bufanda:
                vecino = indices.get(lado+'CHN' if abs(x) > .5 else 'CHEST')
            else:
                vecino = indices.get(lado+'LEG1' if abs(x) > .6 else 'WAIST')
            if vecino in tabla:
                destino[i] = vecino
