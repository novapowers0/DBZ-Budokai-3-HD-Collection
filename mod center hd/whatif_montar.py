"""Historias What-If ([whatif] en el .toml de campana.py): rellena lo que se repite, comprueba y escribe la cabecera del mod.

El autor pone personajes, rivales, escenario, frases y escenas; casilla, codigos, planeta, marcas del mapa, fondos y
retratos salen de aqui. Receta: campanas/WHATIF.md. Solo comprobar: campana.py comprobar historia.toml"""
import json
import math
import os
import re
import struct
import tomllib

# Salidas de las historias oficiales (medidas en data_cmn): distancia minima (x,z) desde la salida
# (op 44) a la marca del combate siguiente, por planeta (0 Tierra, 1 Namek, 2 el de Broly).
MIN_OFICIAL = {0: 424, 1: 500, 2: 3511}
# Extension (min x, max x, min z, max z) de las marcas y salidas oficiales de cada planeta.
LIMITES_MAPA = {0: (-11000, 10100, -10250, 9150), 1: (-5750, 6450, -5460, 6050), 2: (-10100, 8100, -6470, 6250)}

IDIOMAS = ("en", "es", "fr", "de", "it", "pt", "ja")
# retrato habitual de cada luchador (textura de data_cmn). 1464, 1465 y 1486 se ven rotos: no usarlos
RETRATO = {0: 1416, 1: 1432, 2: 1424, 3: 1426, 4: 1429, 5: 1431, 7: 1436, 8: 1441, 9: 1445, 10: 1446, 11: 1449, 12: 1450, 13: 1452,
           14: 1453, 15: 1454, 16: 1456, 17: 1458, 18: 1459, 19: 1460, 20: 1461, 21: 1462, 27: 1463, 28: 1467, 29: 1469, 30: 1471,
           32: 1474, 33: 1475, 34: 1478, 35: 1479, 36: 1483, 37: 1484, 38: 1485, 39: 1488, 40: 1489, 41: 1490, 42: 1491, 43: 1492, 78: 1480}
# sitios del mapa que ya usa el juego (icono, zona, x, y, z, escala), separados entre si; el ultimo, para el opcional
PLANETA = {
    0: {"fondo_dialogo": 1526, "plantilla": 717, "objetos_mapa_de": "104.0", "salida": [5604, 2100, 100],
        "marcas": [[1, 25, 3213, 48, -6083, 1500], [1, 4, 1821, 20, 2954, 1500], [1, 2, 8026, 20, -927, 1500], [1, 4, 4719, 40, -2192, 1500]],
        "opcional": [[1, 15, 1419, 39, -3392, 1000], [1, 29, -1975, 20, 293, 1500]],
        "puntos": [[29, -3293, 40, -6910, 1500], [29, -1895, 20, 8589, 1500], [29, 9419, 20, 7110, 1500], [29, -6663, 20, 9038, 1500]]},
    1: {"fondo_dialogo": 1536, "plantilla": 709, "objetos_mapa_de": "102.0", "salida": [5930, -1800, 100],
        "marcas": [[1, 2, 4918, 67, -4916, 1000], [1, 3, 6400, 40, 3800, 1000], [1, 1, -2800, 11, 2650, 1000], [1, 2, 5517, 39, -5053, 1000]],
        "opcional": [[1, 2, 2000, 45, -801, 1000], [1, 2, -4448, 45, 304, 1000]],
        "puntos": [[9, -2381, 15, -3003, 1500], [9, 3500, 15, 5400, 1500], [9, -5327, 40, 5836, 1500], [9, 1940, 45, -5219, 1500]]}}
MAX_PUNTOS, SEPARACION = 3, 1000   # [[punto]] y [[maestro_marca]] por saga; distancia entre un punto y cualquier otra marca
RENGLONES = {"dialogo": 3, "narracion": 2, "narracion_ancha": 2, "final": 3}   # los que caben en su cuadro
CARAS = ("retrato", "retrato_llegada", "retrato_mapa", "retratos", "retratos_dialogo", "retratos_victoria")
TEXTOS = ("titulo_", "subtitulo_", "descripcion_", "recompensa_")


def casilla_de(i):
    """Casilla de la rueda de un luchador del juego (sub_82156E88), o None."""
    return i if i < 22 else i - 5 if 27 <= i <= 30 else i - 6 if 32 <= i <= 43 else None


def idiomas(d):
    """Un texto sin algun idioma usa el ingles; si no lo hay, el espanol."""
    for pre in {k[:-2] for k in d if k in ("en", "es") or k.endswith(("_en", "_es"))}:
        base = d.get(pre + "en", d.get(pre + "es"))
        for i in IDIOMAS:
            d.setdefault(pre + i, base)


def preparar(cfg):
    """Rellena cfg con lo que tienen en comun todas; lo que ponga el autor manda."""
    w, caps = cfg["whatif"], cfg.get("capitulo", [])
    for d in (w, *caps, *cfg.get("maestro_marca", []), *cfg.get("punto", [])):
        idiomas(d)
    combates = [c for c in (*caps, *cfg.get("maestro_marca", [])) if "rival" in c]
    for c in combates:
        if m := re.fullmatch(r"premio:([1-9]\d?)", str(c.get("traje_jugador"))):   # el que se gana tras ese combate; el juego busca su numero
            c["traje_jugador"] = 100 + int(m[1])
        if isinstance(c["rival"], str):   # rival de un mod: la ficha del combate lleva un luchador del juego y se cambia al empezar
            if "retratos" not in c:
                raise SystemExit("rival %s es de un mod y no tiene retrato en el juego: pon `retratos`" % c["rival"])
            c["rival_mod"] = c["rival"]
            c["rival"] = next(i for i in RETRATO if i not in (w.get("jugador"), *w.get("personajes", []), c.get("companero"), c.get("companero2"), c.get("rival2")))
        if any("traje_jugador" in x for x in combates):   # en el mapa, el mismo; -1 = el elegido
            c.setdefault("traje_mapa", c.get("traje_jugador", -1))
    propios = [i for i in w.get("personajes", []) if isinstance(i, int)]
    prota = w.get("jugador", propios[0] if propios else None)
    quien = prota if isinstance(prota, int) else propios[0] if propios else None   # uno anadido se juega en la casilla de otro
    slot = casilla_de(quien) if quien is not None else None
    if slot is None:
        raise SystemExit("[whatif]: hace falta un luchador del juego en personajes o en jugador (de el sale la casilla)")
    if isinstance(prota, str) and "retrato" not in w:
        raise SystemExit("[whatif]: %s es de un mod y no tiene retrato en el juego: pon `retrato` con un dibujo de [bustos]; sin el hablaria la cara de otro" % prota)
    w["casilla"] = slot
    cfg["rueda"] = {"personajes": [quien]}
    planeta = caps[0].setdefault("planeta", 0) if caps else 0
    w["planeta"] = planeta
    cfg["historia"] = {"codigo": 5000 + slot, "casilla_compartida": True, "sin_guardar": True, "altura_mapa": 600, "fondo": 1411,
                       "intro_de": "102.0" if planeta else "100.0", "empieza_en": 100,
                       "combates": {"codigo": 5400 + slot, "contenedor": 2132, "plantilla": 709}, "dialogos": {"codigo": 5800 + slot, "contenedor": 1659},
                       "final": {"contenedor": 1728, "codigo": 1, "entrada": 39, "fondo": "heroe"},
                       "eventos_mapa": {"codigos": [2100], "retrato": w.get("retrato", RETRATO[quien])}, **cfg.get("historia", {})}
    if isinstance(prota, str) and slot == 22:   # la casilla de Freezer vuela sentada en su nave: el añadido, con el vuelo normal
        cfg["historia"].setdefault("animacion_mapa", 0)
    yo, usadas, sagas = w.get("retrato", RETRATO[quien]), 0, []
    for i, c in enumerate(caps):
        if "combate" in c or "rival" not in c:
            continue
        c["combate"] = -1
        if i == 0 or c.get("saga"):
            planeta, usadas = c.get("planeta", planeta), 0
            c["planeta"] = planeta
            sagas.append(planeta)
            c.setdefault("salida", PLANETA[planeta]["salida"])
            c.setdefault("objetos_mapa_de", PLANETA[planeta]["objetos_mapa_de"])
        comun(c, planeta, yo, PLANETA[planeta]["marcas"][usadas % 4])
        usadas += 1
    veces = {}
    for m in cfg.get("maestro_marca", []):
        p = sagas[m["saga"]] if 0 <= m.get("saga", -1) < len(sagas) else 0
        comun(m, p, yo, PLANETA[p]["opcional"][veces.get(m.get("saga"), 0) % 2])
        veces[m.get("saga")] = veces.get(m.get("saga"), 0) + 1
    veces = {}
    for d in cfg.get("punto", []):   # charla, o hallazgo si lleva `premio`; cada uno en el sitio siguiente de su planeta
        p = sagas[d["saga"]] if 0 <= d.get("saga", -1) < len(sagas) else 0
        d.setdefault("marca", [2688 if d.get("premio") else 1601, *PLANETA[p]["puntos"][veces.get(p, 0) % 4]])   # destellos / columna dorada; 64 y 65 no se ven
        veces[p] = veces.get(p, 0) + 1
        d.setdefault("fondo_dialogo", PLANETA[p]["fondo_dialogo"])
        if d.get("premio"):
            d.setdefault("retrato", yo)
    w["combates"] = []
    for i, c in enumerate(caps):
        if "combate" in c:
            if i == 0 or c.get("saga"):
                w["combates"].append(0)
            w["combates"][-1] += 1
    if any(c.get("premio") for c in caps):
        w["premios"] = [int(c.get("premio", 0)) for c in caps if "combate" in c]
    if any("jugador" in c for c in caps):   # capitulos que se juegan con otro luchador (lo lee el juego)
        w["jugadores"] = [int(c.get("jugador", -1)) for c in caps if "combate" in c]


def comun(c, planeta, yo, marca):
    c.setdefault("retratos", [RETRATO.get(c["rival"], 1416), yo])
    c.setdefault("marca", marca)
    for k in ("fondo_dialogo", "plantilla"):
        c.setdefault(k, PLANETA[planeta][k])


def bustos(cfg, carpeta, nativos=False, paquete=None):
    """[bustos] nombre = { png = "bustos/x.png", nativo = 1416 }: dibujos propios que valen, por su nombre, donde vaya un retrato.
    Deja en cfg el numero del juego si falta el dibujo y se monta con --bustos-nativos; si no, es un error."""
    w, tabla, err, faltan = cfg["whatif"], cfg.get("bustos", {}), [], {}

    def cara(donde, r):
        if not isinstance(r, str):
            return r
        b = tabla.get(r)
        if not isinstance(b, dict) or not isinstance(b.get("png"), str):
            err.append("%s: el busto %r no esta en [bustos] (nombre = { png = ..., nativo = ... })" % (donde, r))
        elif not os.path.isfile(os.path.join(carpeta, b["png"])):
            nombre = b["png"].split("/")
            if paquete and len(nombre) == 2 and nombre[0] == "bustos" and re.fullmatch(r"[a-zA-Z0-9_-]+\.png", nombre[1]):
                adicional = os.path.abspath(os.path.join(paquete, *nombre))
                if os.path.isfile(adicional):
                    b["png"] = adicional
                    return r
            if nativos and isinstance(b.get("nativo"), int):
                return b["nativo"]
            if r not in faltan:
                faltan[r] = err.append("%s: falta el dibujo del busto %s: %s" % (donde, r, b["png"]))
        return r

    partes = [("capitulo %d" % (i + 1), c) for i, c in enumerate(cfg.get("capitulo", []))]
    partes += [("opcional %d" % (i + 1), c) for i, c in enumerate(cfg.get("maestro_marca", []))]
    partes += [("punto %d" % (i + 1), c) for i, c in enumerate(cfg.get("punto", []))]
    for donde, c in [("[whatif]", w), *partes, ("mapa", cfg["historia"]["eventos_mapa"])]:
        for k in CARAS:
            if k in c:
                c[k] = [cara(donde, r) for r in c[k]] if isinstance(c[k], list) else cara(donde, c[k])
    for k in ("busto_catalogo", "busto_premio"):
        if k in w:
            r = w[k] = cara("[whatif] " + k, w[k])
            if not isinstance(r, str) and not (type(r) is int and 1416 <= r <= 1523 and r != 1522):
                err.append("[whatif] %s: se espera un nombre de [bustos] o un retrato nativo (1416-1521 o 1523)" % k)
    return err


def salida_victoria(c):
    """(x, z) de la salida tras ganar: a 500 de la marca donde se ha peleado (su z + 500), como el juego
    (p. ej. 5500.1 sale en 4918,-4416 desde la marca 5500.0 en 4918,-4916), no junto a la marca siguiente."""
    mc = c.get("marca", [1, 2, 5462, 54, -5448, 1000])
    return int(mc[2]), int(mc[4]) + 500


def validar(cfg, escenas, render, estilos):
    """Errores que en el juego serian un cuelgue, un hueco o una frase cortada."""
    w, caps, err = cfg["whatif"], cfg.get("capitulo", []), []
    mod = cfg.get("campana", {}).get("mod", "")
    if not mod.startswith("whatif_"):
        err.append("[campana] mod tiene que empezar por whatif_")
    for k in TEXTOS[:3]:
        for lang in IDIOMAS:
            if not w.get(k + lang):
                err.append("[whatif] falta %s%s" % (k, lang))
    if not 1 <= w.get("dificultad", 1) <= 5:
        err.append("[whatif] dificultad va de 1 a 5 estrellas")
    if len(caps) < 2 or "combate" in caps[-1] or any("combate" not in c for c in caps[:-1]):
        return err + ["los capitulos son combates (con rival) y el ultimo, sin rival, es el final"]
    if len(w["combates"]) > 3:
        err.append("como mucho 3 sagas (3 vuelos por el mapa)")

    # Salidas: como en las historias oficiales, dentro del mapa, sin caer encima de una marca y, tras
    # ganar, a 500 de la marca donde se ha peleado (no de la siguiente); a la siguiente, nunca a menos
    # del minimo oficial de su planeta.
    planetas, p = [], 0
    for i, c in enumerate(caps):
        if i == 0 or c.get("saga"):
            p = c.get("planeta", p)
        planetas.append(p)
    sagas = [planetas[i] for i, c in enumerate(caps[:-1]) if i == 0 or c.get("saga")]

    def dist2(a, b):
        return math.hypot(a[0] - b[0], a[1] - b[1])

    def revisa_salida(donde, pl, sal, destinos, encima):
        x, z = int(sal[0]), int(sal[1])
        lx0, lx1, lz0, lz1 = LIMITES_MAPA.get(pl, LIMITES_MAPA[0])
        if x < lx0 or x > lx1 or z < lz0 or z > lz1:
            err.append("%s: la salida (%d, %d) cae fuera del mapa del planeta %d" % (donde, x, z, pl))
        for m in encima:
            if dist2((x, z), (int(m[2]), int(m[4]))) < 1:
                err.append("%s: la salida (%d, %d) cae encima de la marca (%s, %s)" % (donde, x, z, m[2], m[4]))
        minimo = MIN_OFICIAL.get(pl, 0)
        for m in destinos:
            d = dist2((x, z), (int(m[2]), int(m[4])))
            if d < minimo:
                err.append("%s: la salida (%d, %d) queda a %.0f de la marca (%s, %s), menos que el minimo oficial del planeta %d (%d)" % (donde, x, z, d, m[2], m[4], pl, minimo))

    for i, c in enumerate(caps[:-1]):
        pl = planetas[i]
        if (i == 0 or c.get("saga")) and c.get("salida") and c.get("marca"):
            revisa_salida("capitulo %d, salida" % (i + 1), pl, c["salida"], [c["marca"]], [c["marca"]])
        nxt = caps[i + 1]
        if "combate" in nxt and not nxt.get("saga") and c.get("marca") and nxt.get("marca"):
            sal = salida_victoria(c)
            if abs(dist2(sal, (int(c["marca"][2]), int(c["marca"][4]))) - 500) > 1:
                err.append("capitulo %d: tras ganar, la salida debe quedar a 500 de la marca donde se peleo" % (i + 1))
            revisa_salida("capitulo %d, tras ganar" % (i + 1), pl, sal, [nxt["marca"]], [c["marca"], nxt["marca"]])
    for j, m in enumerate(cfg.get("maestro_marca", [])):
        sg = m.get("saga", -1)
        if not 0 <= sg < len(sagas) or not m.get("marca"):
            continue
        pl = sagas[sg]
        sal = salida_victoria(m)
        if abs(dist2(sal, (int(m["marca"][2]), int(m["marca"][4]))) - 500) > 1:
            err.append("opcional %d: tras ganar, la salida debe quedar a 500 de la marca donde se peleo" % (j + 1))
        destinos = [c["marca"] for i, c in enumerate(caps[:-1]) if c.get("marca") and planetas[i] == pl]
        revisa_salida("opcional %d, tras ganar" % (j + 1), pl, sal, destinos, [m["marca"]])

    def frases(donde, c, pre, estilo, lo, hi):
        n = len(c.get(pre + "es", []))
        if pre + "paginas" in c:   # frases del propio juego
            return
        if not lo <= n <= hi:
            err.append("%s: %s lleva de %d a %d frases, hay %d" % (donde, pre or "la narracion", lo, hi, n))
        for lang in IDIOMAS:
            t = c.get(pre + lang, [])
            if len(t) != n:
                err.append("%s: %s%s tiene %d frases y en espanol son %d" % (donde, pre, lang, len(t), n))
            for f in t:
                r = (render(f, estilo, lang).shape[0] - 6) // int(estilos[estilo]["interlineado"])
                if r > RENGLONES[estilo]:
                    err.append("%s: %s%s no cabe (%d renglones, caben %d): %s" % (donde, pre, lang, r, RENGLONES[estilo], f))

    def pelea(donde, c):
        if c.get("rival") not in RETRATO:
            err.append("%s: rival = %r no es un luchador del juego" % (donde, c.get("rival")))
        for k, tope in (("traje_jugador", 7), ("forma_tope", 5), ("traje_rival2", 7)):
            if k in c and (type(c[k]) is not int or not 0 <= c[k] <= tope) and not (k == "traje_jugador" and type(c[k]) is int and 100 < c[k] < 200):
                err.append("%s: %s va de 0 a %d" % (donde, k, tope))
        if c.get("forma_tope", 5) < c.get("forma_jugador", 0):
            err.append("%s: forma_tope es menor que forma_jugador" % donde)
        dos = c.get("rival2")
        if "traje_rival2" in c and dos is None:
            err.append("%s: traje_rival2 sin rival2" % donde)
        if dos is not None and (dos in (c.get("rival_mod", c.get("rival")), c.get("companero"), c.get("companero2")) or not isinstance(dos, str) and dos not in RETRATO):
            err.append("%s: rival2 = %r no es un luchador del juego o repite a otro del combate" % (donde, dos))
        if "tag_team" in c and type(c["tag_team"]) is not bool:
            err.append("%s: tag_team es true o false" % donde)
        pedidos = [x.get("personaje") for x in w.get("requiere", []) if isinstance(x, dict)]
        for x in (c.get("rival_mod"), dos):
            if isinstance(x, str) and x not in pedidos:
                err.append("%s: %s es de un mod: ponlo tambien en `requiere`" % (donde, x))
        if c.get("escenario") not in range(17):
            err.append("%s: escenario va de 0 a 16" % donde)
        if c.get("nivel", 0) not in range(8):
            err.append("%s: nivel va de 0 a 7" % donde)
        frases(donde, c, "dialogo_", "dialogo", 2, 2)
        frases(donde, c, "victoria_", "dialogo", 2, 2)

    def narracion(donde, c, pre, partes):
        n = len(c.get(pre + "es", []))
        for j, p in enumerate(partes):
            k, van = p.get("imagen"), p.get("paginas", 1) if j + 1 < len(partes) else n
            n -= van
            if k not in escenas or not str(k).startswith(mod):
                err.append("%s: la escena %r no esta en su archivo de escenas (y su clave empieza por %s)" % (donde, k, mod))
            if not 1 <= van <= 3:
                err.append("%s: la escena %s lleva de 1 a 3 frases y le tocan %d" % (donde, k, van))
            elif len(escenas.get(k, {}).get("planos", [])) > van:
                err.append("%s: la escena %s tiene mas encuadres que frases (%d): los de mas no se verian" % (donde, k, van))
        frases(donde, c, pre, "narracion_ancha", len(partes), 3 * len(partes))

    for i, c in enumerate(caps[:-1]):
        donde = "capitulo %d" % (i + 1)
        pelea(donde, c)
        if i and c.get("saga") and "cierre_es" in c:
            narracion("%s, cierre" % donde, c, "cierre_", c.get("cierre_imagenes") or [{"imagen": c.get("cierre_imagen")}])
        for r in c.get("retratos", []) + c.get("retratos_dialogo", []) + c.get("retratos_victoria", []):
            if r in (1464, 1465, 1486):
                err.append("%s: el retrato %d se ve roto" % (donde, r))
        if i == 0 or c.get("saga"):
            narracion(donde, c, "", c.get("imagenes") or [{"imagen": c.get("imagen_escena")}])
            frases(donde, c, "llegada_", "dialogo", 1, 1)
        if i + 2 < len(caps) and not caps[i + 1].get("saga"):
            frases(donde, c, "mapa_", "dialogo", 1, 1)
    if "cierre_es" in caps[-1]:
        narracion("epilogo", caps[-1], "cierre_", caps[-1].get("cierre_imagenes") or [{"imagen": caps[-1].get("cierre_imagen")}])
    frases("final", caps[-1], "", "final", 2, 2)
    for j, m in enumerate(cfg.get("maestro_marca", [])):
        donde = "opcional %d" % (j + 1)
        if not 0 <= m.get("saga", -1) < len(w["combates"]):
            err.append("%s: saga fuera de la historia" % donde)
        pelea(donde, m)
        frases(donde, m, "mapa_", "dialogo", 1, 1)
    for j, d in enumerate(cfg.get("punto", [])):
        donde, sg = "punto %d" % (j + 1), d.get("saga", -1)
        if not 0 <= sg < len(sagas):
            err.append("%s: saga fuera de la historia (la primera es la 0)" % donde)
            continue
        if "premio" in d and not d["premio"]:
            err.append("%s: premio = una capsula; para una charla, quita la linea" % donde)
        if d.get("premio"):
            frases(donde, d, "dialogo_", "dialogo", 1, 1)
        else:
            frases(donde, d, "dialogo_", "dialogo", 2, 2)
            if len(d.get("retratos", [])) != 2:
                err.append("%s: una charla lleva retratos = [quien habla con el jugador, el jugador]" % donde)
        for r in [*d.get("retratos", []), d.get("retrato")]:
            if r in (1464, 1465, 1486):
                err.append("%s: el retrato %d se ve roto" % (donde, r))
        if len(d["marca"]) != 6:
            err.append("%s: marca = [icono, zona, x, y, z, escala]" % donde)
            continue
        x, z = int(d["marca"][2]), int(d["marca"][4])
        lx0, lx1, lz0, lz1 = LIMITES_MAPA[sagas[sg]]
        if not (lx0 <= x <= lx1 and lz0 <= z <= lz1):
            err.append("%s: (%d, %d) cae fuera del mapa" % (donde, x, z))
        de = [sum(1 for k, c in enumerate(caps[:i + 1]) if k and c.get("saga")) for i in range(len(caps) - 1)]   # saga de cada combate
        suyos = [c for i, c in enumerate(caps[:-1]) if de[i] == sg]
        opc = [m for m in cfg.get("maestro_marca", []) if m.get("saga") == sg]
        otros = [q for i, q in enumerate(cfg["punto"]) if i != j and q.get("saga") == sg and len(q["marca"]) == 6]
        if len(opc) + len(otros) + 1 > MAX_PUNTOS:
            err.append("%s: la saga %d lleva %d puntos y combates opcionales; como mucho %d" % (donde, sg, len(opc) + len(otros) + 1, MAX_PUNTOS))
        cerca = [("la marca", (int(c["marca"][2]), int(c["marca"][4]))) for c in suyos + opc + otros if c.get("marca")]
        cerca += [("la salida", salida_victoria(c)) for c in suyos + opc] + [("la salida", c["salida"][:2]) for c in suyos if c.get("salida")]
        for que, q in cerca:
            if dist2((x, z), q) < SEPARACION:
                err.append("%s: queda a %.0f de %s (%s, %s); deja al menos %d" % (donde, dist2((x, z), q), que, *q, SEPARACION))
    if w.get("escena") not in escenas:
        err.append("[whatif] escena = %r (la miniatura) no esta en el archivo de escenas" % w.get("escena"))
    return err


def lista_capsulas(b, quien):
    """(ID, casillas, clase, requisito) de las que `quien` puede equipar en Universo Dragon."""
    i = b.find(b"#SKC")
    n, st = struct.unpack_from(">2I", b, i + 0x10)
    regs = ((c, b[i + st + 40 * c:i + st + 40 * c + 40]) for c in range(1, n))
    return [(c, r[8] & 7, r[9], struct.unpack(">H", r[16:18])[0] or struct.unpack(">H", r[18:20])[0]) for c, r in regs
            if struct.unpack(">Q", r[:8])[0] >> quien & 1 and r[8] & 7 and r[11] & 0x40]


def motor(texto, entrada):
    """Datos `nat` ([luchador, traje, forma, banco, animacion]) de cada figura sin ellos: con todos, la escena la dibuja el
    motor del juego y no el nuestro. `entrada(n)` lee data_cmn. Devuelve (texto, errores)."""
    import vista_charla_ar as vc
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "roster_db.json"), encoding="utf-8") as f:
        db = json.load(f)
    afs = type("Afs", (), {"entry": staticmethod(entrada)})
    err, sale, clave = [], [], ""
    for linea in texto.splitlines():
        if linea.startswith("["):
            clave = linea.strip("[] ")
        m = re.match(r"\s*(\{.*\}),?\s*$", linea)
        fig = tomllib.loads("f = " + m[1])["f"] if m else {}
        if fig and "nat" not in fig and "ojo0" not in fig:   # con `ojo0` es un encuadre de `planos`
            ficha = vc.ficha_nativa(db, fig.get("fid", -1))
            if not ficha:
                err.append("%s: la figura %s no es de Budokai 3; con `mod`, pon tambien el `fid` del luchador cuyos gestos usa" % (clave, fig.get("mod", fig.get("fid"))))
            else:
                cid, forma, bancos, _boca = ficha
                e = next(x for x in db["ids"] if x["id"] == cid)
                gesto = vc.gestos(afs, bancos, cid)[0].get(vc.vt.CLIPS[fig.get("clip", 0)])
                if not gesto or fig.get("clip", 0) > 6 or gesto["banco"] == vc.COMUN:
                    err.append("%s: el modelo %d no tiene el clip %d; prueba otro (0 a 3, 5 o 6)" % (clave, fig["fid"], fig.get("clip", 0)))
                else:
                    traje = e["models"].index(fig["fid"]) // max(1, e["models_per_costume"])
                    linea = linea.replace("{ ", "{ nat = [%d, %d, %d, %d, %d], " % (cid, traje, forma, gesto["banco"], gesto["anim"]), 1)
        sale.append(linea)
    texto = "\n".join(sale) + "\n"
    for clave, e in tomllib.loads(texto).items():
        figs = e.get("fig", [])
        falta = ("ninguna figura" if not figs else "mas de 4 figuras" if len(figs) > 4 else "`bolas`" if e.get("bolas") else
                 "sin `escenario`" if not e.get("escenario") else
                 "una figura sin `nat` (cada figura, en su linea)" if any(len(f.get("nat", [])) != 5 for f in figs) else "")
        if not falta and not clave.endswith("_mini"):
            planos = e.get("planos", [])
            if any(len(f.get("habla", [])) != 2 for f in figs):
                falta = "una figura sin `habla` = [desde, hasta] en segundos ([0, 0] si calla)"
            elif any("ojo0" not in p or "mira0" not in p for p in planos):
                falta = "un encuadre de `planos` sin `ojo0` o `mira0` (cada encuadre, en su linea)"
            elif any(p.get("habla", -1) not in range(-1, len(figs)) for p in planos):
                falta = "un encuadre de `planos` con `habla` de una figura que no hay (la primera es la 0)"
        if falta:
            err.append("%s: %s; asi no la puede dibujar el motor del juego" % (clave, falta))
    return texto, err


def capsulas(cfg, b):
    """Errores de `capsulas`, `premio` y `obligadas`. `b`: data_usi 4 (catalogo #SKC del juego). Mismas reglas que la pantalla
    de tecnicas (sub_821B8470): 7 casillas, requisitos ya puestos y una sola de cada familia."""
    w, caps, err = cfg["whatif"], cfg.get("capitulo", []), []
    for m in cfg.get("maestro_marca", []):
        if "premio" in m or "obligadas" in m:
            err.append("[[maestro_marca]]: premio y obligadas solo van en los [[capitulo]]")
    puntos = [d for d in cfg.get("punto", []) if d.get("premio")]
    if not (w.get("capsulas") or puntos or any(c.get("premio") or c.get("obligadas") for c in caps)):
        return err
    ajeno = not isinstance(w.get("jugador", 0), int) or not isinstance(w.get("personajes", [0])[0], int)
    if ajeno and any(c.get("obligadas") for c in caps):
        return err + ["obligadas solo va con un protagonista del juego"]
    quien, i = cfg["rueda"]["personajes"][0], b.find(b"#SKC")
    n, st = struct.unpack_from(">2I", b, i + 0x10)
    reg = lambda c: b[i + st + 40 * c:i + st + 40 * c + 40]

    def poner(donde, puestas, c, quien=quien):
        duenos = (1 << 44) - 1 if ajeno else 1 << quien   # quien juega ESE combate; un anadido solo las de todo el elenco (EnsureCapsules)
        peso = lambda x: reg(x)[8] & 7
        pide = [r for r in struct.unpack(">2H", reg(c)[16:20]) if r] if isinstance(c, int) and 0 < c < n else []
        if not isinstance(c, int) or not 0 < c < n or not peso(c) or not reg(c)[11] & 0x40:
            mal = "no existe o no se puede equipar"
        elif struct.unpack(">Q", reg(c)[:8])[0] & duenos != duenos:
            mal = "un anadido solo lleva las comunes a todos" if ajeno else "no la puede usar el luchador %d" % quien
        elif c in puestas:
            mal = "ya la lleva"
        elif [r for r in pide if r not in puestas]:
            mal = "pide llevar antes la %s" % ", ".join(str(r) for r in pide if r not in puestas)
        elif reg(c)[9] and reg(c)[9] in [reg(x)[9] for x in puestas]:
            mal = "choca con otra de su misma clase"
        elif sum(map(peso, puestas)) + peso(c) > 7:
            mal = "no cabe (ocupa %d y quedan %d de 7 casillas)" % (peso(c), 7 - sum(map(peso, puestas)))
        else:
            puestas.append(c)
            return
        err.append("%s: capsula %r: %s" % (donde, c, mal))

    lleva = []
    for c in w.get("capsulas", []):
        poner("[whatif] capsulas", lleva, c)
    saga, llevaba, halladas = 0, {}, []   # llevaba: con lo que se cuenta seguro al empezar cada saga
    for k, c in enumerate(caps):
        saga += bool(k and c.get("saga"))
        llevaba.setdefault(saga, list(lleva))
        if c.get("obligadas"):   # solas: lo que lleve quien juega se suma en la pelea si queda sitio
            solo = []
            for x in c["obligadas"]:
                poner("capitulo %d, obligadas" % (k + 1), solo, x, c.get("jugador", quien))
            if "combate" not in c:
                err.append("capitulo %d: obligadas solo van en un combate" % (k + 1))
        if c.get("premio"):
            poner("capitulo %d, premio" % (k + 1), lleva, c["premio"])
    for j, d in enumerate(puntos):   # un hallazgo va al inventario: no tiene que caber con lo demas, pero si poder llevarse
        c, donde = d["premio"], "hallazgo %d" % (j + 1)
        if c in lleva or c in halladas:
            err.append("%s: capsula %r: ya se gana en otro sitio de la historia" % (donde, c))
        elif isinstance(c, int) and 0 < c < n:
            falta = [r for r in struct.unpack(">2H", reg(c)[16:20]) if r and r not in llevaba.get(d.get("saga"), [])]
            if falta:
                err.append("%s: capsula %d: pide la %s, que aun puede no tener" % (donde, c, falta[0]))
            else:
                poner(donde, [r for r in struct.unpack(">2H", reg(c)[16:20]) if r], c)
        else:
            poner(donde, [], c)
        halladas.append(c)
    return err


def ficha_jugador(rival, quien, obligadas, forma):
    """#BPC del jugador: el del rival (mismo escenario, tiempo y condicion: el juego lee los dos) con el luchador, sus capsulas
    y la forma con la que empieza, como el 1226 (Goku contra Freezer). Vida y nivel siguen siendo los de la partida."""
    b = bytearray(rival)
    struct.pack_into(">I", b, 0x10, quien)
    for r in range(8):
        o = 0x20 + 0x98 * r
        struct.pack_into(">22I", b, o, *[0] * 7, forma, 0, 1, len(obligadas), *(list(obligadas) + [0] * 7)[:7], int(quien == 40),
                         *struct.unpack_from(">I", b, o + 4 * 19), 0, 0)
        struct.pack_into(">3i", b, o + 4 * 25, 10, 0, 0)
    return bytes(b)


def cabecera(w):
    """[whatif] del campana.toml del mod: lo lee src/whatif_sesion.inl y tiene que ser lo primero del archivo."""
    def valor(v):
        if isinstance(v, dict):
            return "{ " + ", ".join("%s = %s" % (k, valor(x)) for k, x in v.items()) + " }"
        if isinstance(v, list):
            return "[" + ", ".join(valor(x) for x in v) + "]"
        return json.dumps(v, ensure_ascii=False)
    return "[whatif]\n" + "".join("%s = %s\n" % (k, valor(v)) for k, v in w.items()) + "\n"


def prueba_puntos():
    """[[punto]]: valores por defecto y lo que `comprobar` tiene que parar."""
    import copy  # noqa: PLC0415
    base = {"whatif": {"personajes": [0], "capsulas": [1]}, "punto": [{"saga": 0, "premio": 6, "dialogo_es": ["a"]},
                                                                    {"saga": 0, "retratos": [1446, 1416], "dialogo_es": ["a", "b"]}],
            "capitulo": [{"rival": 10, "premio": 2}, {"rival": 20, "saga": True, "planeta": 1}, {}]}
    fallo = lambda c: [e for e in validar(c, {}, lambda *_: type("R", (), {"shape": (30,)}), {k: {"interlineado": 24} for k in RENGLONES}) if e.startswith("punto")]
    regs = bytearray(40 * 8)   # 1 y 2 (pide la 1), 3 (pide la 2), 6 y 7 (de otro)
    for c, pide in ((1, 0), (2, 1), (3, 2), (6, 0), (7, 0)):
        struct.pack_into(">Q4B", regs, 40 * c, 2 if c == 7 else 1, 1, 0, 0, 0x40)
        struct.pack_into(">H", regs, 40 * c + 16, pide)
    skc = b"#SKC" + bytes(12) + struct.pack(">2I", 8, 24) + bytes(regs)

    def con(cambia=lambda c: None):
        c = copy.deepcopy(base)
        cambia(c)
        preparar(c)
        return fallo(c) + capsulas(c, skc)
    c = copy.deepcopy(base)
    preparar(c)
    a, b = c["punto"]
    assert (a["marca"][0], b["marca"][0]) == (2688, 1601) and a["marca"][1:] != b["marca"][1:] and a["retrato"] == 1416 and b["dialogo_ja"] == ["a", "b"]
    assert con() == [], con()
    for cambia, aviso in ((lambda c: c["punto"][0].update(saga=2), "saga fuera"), (lambda c: c["punto"][1].pop("retratos"), "retratos ="),
                          (lambda c: c["punto"][1].update(dialogo_es=["a"]), "de 2 a 2"), (lambda c: c["punto"][0].update(premio=2), "otro sitio"),
                          (lambda c: c["punto"][0].update(premio=7), "no la puede usar"), (lambda c: c["punto"][0].update(premio=99), "no existe"),
                          (lambda c: c["punto"][0].update(premio=3), "pide la 2"), (lambda c: c["punto"][0].update(marca=[2688, 29, 3300, 48, -6000, 1000]), "queda a"),
                          (lambda c: c["punto"].extend(copy.deepcopy(base["punto"])), "como mucho 3")):
        assert any(aviso in e for e in con(cambia)), (aviso, con(cambia))
    assert con(lambda c: c["punto"][0].update(premio=3, saga=1)) == []   # en la saga 1 ya tiene la 2


def prueba():
    prueba_puntos()
    import tomllib  # noqa: PLC0415
    cfg = {"whatif": {"personajes": [40, 0], "titulo_es": 'Uno "dos" ñ', "requiere": [{"personaje": "x", "nombre": "Y"}]},
           "capitulo": [{"rival": 34, "es": ["a"]}, {"rival": 35, "saga": True, "planeta": 1}, {"rival": 36}, {}]}
    preparar(cfg)
    assert cfg["whatif"]["titulo_ja"] == cfg["whatif"]["titulo_es"] and cfg["capitulo"][0]["en"] == ["a"]
    assert cfg["historia"]["codigo"] == 5034 and cfg["whatif"]["combates"] == [1, 2]
    assert cfg["capitulo"][2]["fondo_dialogo"] == 1536 and cfg["capitulo"][1]["marca"] != cfg["capitulo"][2]["marca"]
    assert tomllib.loads(cabecera(cfg["whatif"]))["whatif"] == cfg["whatif"]
    r = {"whatif": {"personajes": [4], "jugador": 4}, "capitulo": [{"rival": "GHF", "rival2": 0, "traje_jugador": "premio:5", "retratos": [1, 2]}, {"rival": 17}, {}]}
    preparar(r)
    assert r["capitulo"][0]["rival_mod"] == "GHF" and r["capitulo"][0]["rival"] in RETRATO and r["capitulo"][0]["rival"] not in (0, 4)
    assert [c.get("traje_mapa") for c in r["capitulo"]] == [105, -1, None]
    z = {"whatif": {"personajes": [27], "jugador": "Zarbon", "retrato": "z"}, "capitulo": [{"rival": 18}]}
    f = {"whatif": {"personajes": [27], "jugador": 27}, "capitulo": [{"rival": 18}]}
    preparar(z), preparar(f)
    assert z["historia"]["animacion_mapa"] == 0 and "animacion_mapa" not in f["historia"]
    skc = bytearray(b"#SKC" + bytes(12) + struct.pack(">2I", 6, 24) + bytes(240))   # 1 y 2 de Broly (la 2 pide la 1), 3 pesa 7, 4 ajena
    for i, (dueno, peso, pide) in enumerate(((40, 1, 0), (40, 1, 1), (40, 7, 0), (0, 1, 0)), 1):
        struct.pack_into(">QBBBBIH", skc, 24 + 40 * i, 1 << dueno, peso, 0, 0, 0x40, 0, pide)
    caps = lambda ini, premio, obl: (cfg["whatif"].update(capsulas=ini), cfg["capitulo"][0].update(premio=premio, obligadas=obl), capsulas(cfg, bytes(skc)))[2]
    assert caps([1], 2, [3]) == [] and caps([1, 2], 0, []) == []
    for malo in (([2], 0, []), ([1], 3, []), ([4], 0, []), ([9], 0, []), ([1], 1, []), ([], 0, [2])):
        assert len(caps(*malo)) == 1, malo
    cfg["whatif"]["jugador"] = "GHF"
    assert len(caps([1], 0, [])) == 1 and len(caps([], 0, [1])) == 1
    struct.pack_into(">Q", skc, 24 + 40, (1 << 44) - 1)
    assert caps([], 1, []) == []
    del cfg["whatif"]["jugador"]
    assert struct.unpack_from(">8I", ficha_jugador(bytes(1248), 40, [1, 2], 1), 0x20 + 0x98 * 7 + 28) == (1, 0, 1, 2, 1, 2, 0, 0)
    cfg["bustos"] = {"si": {"png": os.path.abspath(__file__), "nativo": 1}, "no": {"png": "no/esta.png", "nativo": 1416}}
    cfg["capitulo"][0]["retratos"], cfg["whatif"]["busto_premio"] = ["si", "no"], "no"
    assert len(bustos(cfg, ".")) == 1 and bustos(cfg, ".", True) == []
    assert cfg["capitulo"][0]["retratos"] == ["si", 1416] and cfg["whatif"]["busto_premio"] == 1416
    cfg["whatif"].update(busto_catalogo=1492, busto_premio=1426)
    assert not bustos(cfg, ".") and cfg["whatif"]["busto_catalogo"] == 1492 and cfg["whatif"]["busto_premio"] == 1426
    cfg["whatif"]["busto_catalogo"] = 1523
    assert not bustos(cfg, ".")
    for malo in (True, 1426.0, -1, 1522, 1524):
        cfg["whatif"]["busto_premio"] = malo
        assert len(bustos(cfg, ".")) == 1
    cfg["whatif"]["busto_premio"] = "si"
    cfg["capitulo"][0]["retrato_mapa"] = "otro"
    assert "otro" in bustos(cfg, ".")[0]
    assert [casilla_de(i) for i in (0, 21, 27, 39, 43, 25)] == [0, 21, 22, 33, 37, None]
