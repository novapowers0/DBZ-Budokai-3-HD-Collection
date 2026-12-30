"""Arma en la mano, dedos y cara de Heroes -> variantes Lnn de Budokai 3.

B3 no mueve dedos: cambia la mano o la cara enteras con ordenes AP de tipo 6
    >HBBIII  cuadro, orden, 2, parte (0 mano izq., 1 mano der., 2 cara), numero Lnn, 0
y guarda el objeto de la mano como variante 22 (el baston de Goku nino es GKS_L22_RHAND).

Uso:  convert():  arma.poner(src)                          justo tras load_source/drop_broken
      escena():   arma.ordenes(...) -> arma.injertar(...)  tras motor.injertar
"""
import re
import struct
from copy import copy

import numpy as np

ARMA = 22                                       # y 23.. para los demas agarres
TOPE = 30                                       # el banco de serie llega a 33 ordenes por accion
MINIMO = 6                                      # tics: menos que esto se ve como un parpadeo
EJES = np.array([-1, -1, 1, 1.])                # cuaternion de Heroes -> ejes de B3
# Giro (grados, ejes de B3) y desplazamiento (u) del arma sobre su reposo, por codigo de Heroes.
AGARRES = {"GS3": [((0, 0, 0), (0, 0, 0)), ((0, -35, 0), (0, 0, .3))]}
DEDOS = "Index", "Middle", "Ring", "Pinky"
# Flexion media (falange 1, falange 2) de cada variante, de sdbh_model.HAND_POSES.
POSTURAS = {0: (15, 21), 1: (90, 100), 2: (0, 0), 4: (38, 54)}


def codigo(src):
    return src["name"][2:5].upper()


def poner(src, agarres=None):
    """xNNN_00_weapon -> rigidvar_22_<mano>: la pieza ya viene en espacio de cuerpo, en el puño de la pose de reposo."""
    from scipy.spatial.transform import Rotation  # noqa: PLC0415
    esk, partes = src["esk"], src["parts"]
    hechas = []
    def mano(hueso):
        j = esk.index.get(hueso, -1)
        while j >= 0:
            if esk.names[j].lower() in ("rhand", "lhand"):
                return esk.names[j][0].upper()
            j = esk.parent[j]

    for key in [k for k in partes if re.search(r"(^|_)\d\d_weapon$", k)]:
        por = {}                                # hueso del arma -> submallas; Salsa lleva dos espadas en una malla
        for s in partes[key]:
            de = [n if n.lower().startswith("weapon") else None for n in s.bone_names]
            manda = s.bones[np.arange(len(s.pos)), s.weights.argmax(1)][s.tris[:, 0]]
            for h in {de[i] for i in np.unique(manda)}:
                q = copy(s)
                q.tris = s.tris[[de[i] == h for i in manda]]
                por.setdefault(h, []).append(q)
        lados = {h: mano(h) for h in por}
        if not all(lados.values()):
            if not any(lados.values()):         # cañon del antebrazo (Tao cyborg): parte del cuerpo, siempre a la vista
                partes[re.sub(r"\d\d_weapon$", "gun", key)] = partes.pop(key)
            continue
        for hueso, subs in por.items():
            lado, W = lados[hueso], esk.world[esk.index[hueso]]
            for i, (giro, mover) in enumerate(agarres or AGARRES.get(codigo(src), [((0, 0, 0), (0, 0, 0))])):
                G = np.eye(4)
                G[:3, :3], G[:3, 3] = Rotation.from_euler("xyz", giro, degrees=True).as_matrix(), mover
                G = W @ G @ np.linalg.inv(W)
                nuevas = []
                for s in subs:
                    s = copy(s)
                    s.pos, s.nrm = s.pos @ G[:3, :3].T + G[:3, 3], s.nrm @ G[:3, :3].T
                    s.mano = 1                  # el puño que la empuña (convert usaba la mano abierta)
                    nuevas.append(s)
                partes.setdefault("rigidvar_%d_%s" % (ARMA + i, lado), []).extend(nuevas)
            hechas.append((key, lado))
        del partes[key]
    return hechas


# ------------------------------------------------------------------ que mano y que cara, tic a tic
def _giro(clip, hueso, f, muestras):
    from scipy.spatial.transform import Rotation  # noqa: PLC0415
    ct = next((c for b in clip.bones if b.name.lower() == hueso.lower() for c in b.ctrls if c.canal == 1), None)
    return None if ct is None else Rotation.from_quat(muestras(ct, f, True) * EJES)


def dedos(clip, f, muestras, hay=(0, 1, 2, 4)):
    """{'L': variante por tic, 'R': ...}. El reposo de los dedos es la identidad en todos los modelos: el giro Z es la flexion.
    Falta la mano que el clip no anima (los clips gard no traen dedos)."""
    nums = [n for n in POSTURAS if n in hay]
    ref = np.array([POSTURAS[n] for n in nums], float)
    r = {}
    for lado in "LR":
        q = [[_giro(clip, lado + d + j, f, muestras) for j in "12"] for d in DEDOS]
        if any(x is None for par in q for x in par):
            continue
        v = np.array([[x.as_rotvec(degrees=True)[:, 2] for x in par] for par in q]).mean(0).T     # (tics, 2)
        r[lado] = np.array(nums)[np.abs(v[:, None] - ref).sum(2).argmin(1)]
    return r


def agarre(clip, f, muestras, cod, reposo=None):
    """Variante del arma por tic: el agarre mas cercano al giro de weapon_00."""
    from scipy.spatial.transform import Rotation  # noqa: PLC0415
    ag = AGARRES.get(cod, [((0, 0, 0), (0, 0, 0))])
    q = _giro(clip, "weapon_00", f, muestras) if len(ag) > 1 else None
    if q is None:
        return np.full(len(f), ARMA)
    if reposo is not None:
        q = reposo.inv() * q
    d = [(Rotation.from_euler("xyz", g, degrees=True).inv() * q).magnitude() for g, _ in ag]
    return ARMA + np.argmin(d, 0)


def tramos(v, minimo=MINIMO):
    """Serie por tic (-1 = sin dato, sigue lo anterior) -> [(tic, numero)] sin tramos mas cortos que `minimo`."""
    v = np.asarray(v)
    r = []
    a = 0
    for t in range(1, len(v) + 1):
        if t < len(v) and v[t] == v[a]:
            continue
        if v[a] >= 0 and (t - a >= minimo or not r) and (not r or r[-1][1] != v[a]):
            r.append((a, int(v[a])))
        a = t
    return r


def ordenes(series, limite=TOPE):
    """series: {parte 0|1|2: numero por tic de la accion}. -> lineas (cuadro, parte, numero), desde el cuadro 0 como los bancos de serie
    (al acabar la accion el juego devuelve las manos solo)."""
    minimo = MINIMO
    while True:                                 # si no caben, se pide mas permanencia, no se corta la cola
        r = sorted((t, k, n) for k, v in series.items() for t, n in tramos(v, minimo))
        if len(r) <= limite:
            return r
        minimo += 2


def caras(ev, n, lados={"Atk": 0, "Def": 1}):
    """LodInfo (lector sdbh_guion: [(e, xml)]) -> ({lado: cara por tic}, {lado: arma a la vista por tic}).
    Heroes usa los mismos numeros de cara que B3."""
    cara, arma = {}, {}
    for e, p in sorted((x for x in ev if x[1].tag == "LodInfo"), key=lambda x: x[0]["desde"]):
        k, a = lados[e["linea"][:3]], e["desde"]
        pieza, valor = (p.findtext(".//" + h).strip().lower() for h in ("Group", "Pattern"))
        if pieza == "face":
            cara.setdefault(k, np.zeros(n, int))[a:] = int(valor) if valor.isdigit() else 0
        elif pieza in ("weapon", "hmodel"):     # al irse la empuñadura de la espalda, la espada esta en la mano
            arma.setdefault(k, np.zeros(n, bool))[a:] = valor == ("on" if pieza == "weapon" else "off")
        else:
            raise ValueError("Pieza de LodInfo sin leer: %s=%s" % (pieza, valor))
    return cara, arma


# ------------------------------------------------------------------ banco
def injertar(sk, cod, lineas):
    """Pone la tabla de tipo 6 en la accion `cod` de un #CSK (motor.injertar solo deja la de tipo 7)."""
    import capsulas as ca  # noqa: PLC0415 (mod center hd: solo hace falta para las escenas)
    if not lineas:
        return bytes(sk)
    sk = bytearray(sk)
    p = ca.csk_block_at(sk, cod)
    if not p:
        raise ValueError("Falta la accion %#x" % cod)
    n, o = struct.unpack_from(">II", sk, p + 0x28)
    filas = [struct.unpack_from(">HHI", sk, o + 8 * i) for i in range(n)]
    if any(t == 6 for t, _, _ in filas):
        raise ValueError("La accion %#x ya tiene manos" % cod)
    sk.extend(bytes(-len(sk) % 16))
    orden = {x: i for i, x in enumerate(sorted(lineas, key=lambda x: (x[1], x[0])))}
    filas = sorted(filas + [(6, len(lineas), len(sk))])
    for t, parte, num in sorted(lineas):
        sk.extend(struct.pack(">HBBIII", t, orden[t, parte, num], 2, parte, num, 0))
    struct.pack_into(">II", sk, p + 0x28, len(filas), len(sk))
    for x in filas:
        sk.extend(struct.pack(">HHI", *x))
    sk.extend(bytes(-len(sk) % 16))
    return bytes(sk)


def previstas(codes, r):
    """Ordenes de manos, arma y cara de la escena entera, por luchador (codes: atacante, rival).
    r["manos"] = [{"L": serie, "R": serie}] * 2 y r["caras"] = {lado: serie} o lista; -1 = sin dato. Sin series, nada.
    Todo modelo nativo trae las manos 1, 2, 4 y 5 y las caras 4, 5, 6, 9 y 18, y el motor pasa por alto la que falte
    (los bancos de serie piden variantes que su propio modelo no tiene), asi que vale contra cualquier rival."""
    manos, cara = r.get("manos") or ({}, {}), r.get("caras") or {}
    cara = cara if isinstance(cara, dict) else dict(enumerate(cara))
    return [ordenes({i: v for i, v in enumerate((manos[k].get("L"), manos[k].get("R"), cara.get(k)))
                     if v is not None and (np.asarray(v) >= 0).any()}) for k in range(len(codes))]


def escena(sk, codes, r):
    for cod, lineas in zip(codes, previstas(codes, r)):
        sk = injertar(sk, cod, lineas)
    return bytes(sk)


def leer(sk, cod):
    import capsulas as ca  # noqa: PLC0415 (mod center hd: solo hace falta para las escenas)
    return [struct.unpack_from(">HBBIII", sk, o)[::3] + struct.unpack_from(">HBBIII", sk, o)[4:5]
            for t, o in ca.csk_ap_lines(sk, cod) if t == 6]


if __name__ == "__main__":
    assert tramos([0] * 10 + [1] * 3 + [0] * 10 + [2] * 6) == [(0, 0), (23, 2)]
    assert tramos([-1] * 4 + [1] * 8 + [-1] * 4 + [1] * 9) == [(4, 1)]
    v = np.arange(400) // 6 % 2
    assert len(ordenes({0: v, 1: v, 2: v})) <= TOPE
    print("sdbh_arma: OK")
