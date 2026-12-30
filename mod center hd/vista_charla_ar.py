#!/usr/bin/env python3
"""vista_charla_ar.py - malla con boca (.sk) y gestos (.tk) de un luchador para los diálogos de Another Road.

Vale igual para los de Budokai 3 y para los paquetes instalados (mods/_roster): el modelo, su banco de animaciones y su boca
salen de roster_db.json o de roster.toml, y cada gesto se busca por su CÓDIGO de acción en el #CSK, no por su número de clip.
Clips del .tk, en este orden: guardia, entrada 1, entrada 2, victoria, daño, técnica, ráfaga y espera del select.
Uso: python vista_charla_ar.py --juego <carpeta> --fid 264 --salida <carpeta> [--us <carpeta us>]
     python vista_charla_ar.py --prueba            # comprobación de la elección de banco y boca
"""
import argparse
import json
import os
import struct
import sys
import tomllib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, "cac"), HERE, os.path.join(HERE, "studio"), os.path.join(HERE, "..", "awo_tools")]
import numpy as np  # noqa: E402
import altura  # noqa: E402
import studio_core as sc  # noqa: E402
import vista_b2 as vb  # noqa: E402
import vista_heroe as vh  # noqa: E402
import vista_tactics as vt  # noqa: E402
from vista_vuelo_ar import soltar_antebrazo  # noqa: E402

NADA = 0xFFFFFFFF
# (código de acción, tope de cuadros). Un gesto de hablar no necesita la escena entera.
GESTOS = ((0x000, 240), (0x280, 180), (0x281, 180), (0x2A0, 240), (0x09A, 60), (0x24A, 90), (0x259, 90))


def ficha_nativa(db, fid):
    """(id B3, forma, entrada #ANM, entrada LIPS) del modelo `fid` de Budokai 3, o None."""
    for e in db["ids"]:
        if fid not in e.get("models", []):
            continue
        i, mpc = e["models"].index(fid), max(1, e["models_per_costume"])
        lpc = max(1, e.get("lips_per_costume", 1))
        k = (i // mpc) * lpc + min(i % mpc, lpc - 1)
        orden = i % mpc
        # La forma no es el orden del modelo: dos formas pueden compartirlo (Gohan definitivo usa el 2).
        formas = [f for f, (de, m) in enumerate(e.get("form_models") or []) if de == e["id"] and m == orden] or [orden]
        anm = next((e["anm"][f] for f in formas if f < len(e["anm"]) and e["anm"][f] not in (0, NADA)), e["anm"][0])
        return e["id"], formas[0], (anm, e["anm"][0]), e["lips"][k] if k < len(e.get("lips", [])) else None
    return None


def ficha_mod(filas, fid):
    """Lo mismo para un paquete instalado."""
    for p in filas:
        if fid in p.get("modelos", []):
            mpt = max(1, p.get("modelos_por_traje", len(p["modelos"])))
            k = p["modelos"].index(fid) % mpt
            formas = [f for f, m in enumerate(p.get("modelo_forma", [])) if m == k] or [k]
            anm = p.get("anm") or []
            bocas = p.get("bocas") or []
            elegido = next((anm[f] for f in formas if f < len(anm) and anm[f] not in (0, -1, NADA)), anm[0] if anm else None)
            return p.get("donante", -1), formas[0], (elegido, anm[0] if anm else None), bocas[min(k, len(bocas) - 1)] if bocas else None
    return None


def ficha_traje(filas, db, fid):
    """Un traje añadido a uno de Budokai 3 se mueve como ese personaje; sin boca, que va por vértices de su modelo."""
    for p in filas:
        if fid in p.get("traje_formas", []):
            e = next((e for e in db["ids"] if e["id"] == p["id"] and e.get("models")), None)
            k = p["traje_formas"].index(fid)
            nat = e and ficha_nativa(db, e["models"][min(k, len(e["models"]) - 1)])
            return nat and nat[:3] + (None,)
    return None


def boca(afs, lips, m):
    """Poses del bin LIPS; el prefijo del hueso cambia en los paquetes, así que se empareja por el sufijo."""
    try:
        lp = afs.entry(lips)
        o = lp.find(b"#ACM", 0x40)
        if lp[:4] != b"#AMB" or o < 0:
            return None
        acm, sk = lp[o:], altura.skeleton(lp)
        n, tbl = struct.unpack_from(">II", acm, 0x10)
        poses = [sc.anim_locals(sk, acm, ">", c, max(0, struct.unpack_from(">I", acm, tbl + 16 * c + 8)[0] - 1)) for c in range(n)]
        etiq = [altura.suffix(x) for x in m.labels]
        out = []
        for j, (nm, *_r) in enumerate(sk):
            s = altura.suffix(nm)
            if s.startswith("M_") and s in etiq:
                i = etiq.index(s)
                # Un paquete con otra cabeza no puede usar las posiciones de su donante: sólo el giro y lo que se desplaza.
                pos = np.asarray(m.local[i], float)[:3, 3]
                ref = np.asarray(sk[j][2], float)
                dif = pos - ref
                fila = []
                for p in poses:
                    L = np.array(p[j], float)
                    L[:3, 3] += dif
                    fila.append(L)
                out.append((i, fila))
        print("vista_charla_ar: boca LIPS %s: %d poses, %d huesos" % (lips, n, len(out)))
        return out or None
    except Exception as e:  # noqa: BLE001
        print("vista_charla_ar: sin boca (%s)" % e)
        return None


def cuadros_de(acm, e, anim):
    n, tbl = struct.unpack_from(e + "II", acm, 0x10)
    if anim >= n:
        return 0
    _f, _v, nf, off = struct.unpack_from(e + "4I", acm, tbl + 16 * anim)
    return nf if off else 0


COMUN = 165   # banco de todos: de aquí sale el daño


def gestos(afs, bancos, cid):
    """Clips de `bancos` (el de la forma y el de serie): una forma puede traer sólo su #CSK y usar el #ACM de la base."""
    clips, propio = {}, None
    fuentes = []
    for banco in dict.fromkeys([*bancos, COMUN]):
        b = afs.entry(banco)
        csk, e = sc.csk_of(b)
        acm, _e = sc.anim_pool(b)
        if acm is not None and banco != COMUN and propio is None:
            propio = (banco, acm)
        fuentes.append((banco, csk, e, acm))
    for nombre, (codigo, tope) in zip(vt.CLIPS, GESTOS):
        for banco, csk, e, acm in fuentes:
            info = sc.code_info(csk, e, codigo) if csk else None
            if not info or info[1] != (0 if banco == COMUN else 3):
                continue
            de, datos = (banco, acm) if banco == COMUN else propio or (0, None)
            n = min(cuadros_de(datos, e, info[0]), tope, 1000) if datos else 0
            if n:
                clips[nombre] = dict(anim=info[0], frames=n, bucle=codigo == 0, banco=de)
                break
    banco, acm = propio or (bancos[0], None)
    e = fuentes[0][2]
    if "espera" not in clips and acm is not None and cuadros_de(acm, e, 0):   # guardia = clip 0 del banco
        clips["espera"] = dict(anim=0, frames=min(cuadros_de(acm, e, 0), 240), bucle=True, banco=banco)
    # La espera del select (#ACM 3881 / #CSK 3882) es la pose más tranquila de cada luchador.
    try:
        sel, lista = afs.entry(3881), afs.entry(3882)
        n, lst = struct.unpack_from(">2I", lista, 0x10)
        blk = struct.unpack_from(">I", lista, lst + 4 * cid)[0] if 0 <= cid < n else 0
        if blk:
            anim = struct.unpack_from(">H", lista, blk)[0]
            nf = min(cuadros_de(sel, ">", anim), 600)
            if nf:
                clips[vt.CLIPS[7]] = dict(anim=anim, frames=nf, bucle=True, banco=3881)
    except Exception as ex:  # noqa: BLE001
        print("vista_charla_ar: sin espera del select (%s)" % ex)
    return clips, banco


def prueba():
    db = json.load(open(os.path.join(HERE, "roster_db.json"), encoding="utf-8"))
    assert ficha_nativa(db, 264) == (0, 0, (292, 292), 289)
    assert ficha_nativa(db, 268)[2] == (290, 292)                # SSJ4 trae su banco
    assert ficha_nativa(db, 225)[2:] == ((234, 234), 232)
    assert ficha_nativa(db, 184)[2][0] == 201        # Freezer forma final
    assert ficha_nativa(db, 999999) is None
    fila = dict(donante=4, modelos=[10, 11, 12, 13], modelos_por_traje=2, modelo_forma=[0, 1], anm=[20, NADA], bocas=[30])
    assert ficha_mod([fila], 13) == (4, 1, (20, 20), 30) and ficha_mod([fila], 9) is None
    print("vista_charla_ar: comprobación correcta")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--juego")
    ap.add_argument("--fid", type=int)
    ap.add_argument("--us", default=None)
    ap.add_argument("--ficha", help="fusiones: ID,banco de la forma,banco de serie,LIPS, leídos de las tablas del juego")
    ap.add_argument("--salida")
    ap.add_argument("--prueba", action="store_true")
    a = ap.parse_args()
    if a.prueba:
        return prueba() or 0

    class Afs(vh.AfsRoster):
        roster_us = os.path.join(a.juego, "mods", "_roster", "us")

    afs = Afs(os.path.join(vh.rb.us_dir(a.us), "data_cmn.afs"), vh.rb.work_dir("vista_charla_"))
    db = json.load(open(os.path.join(HERE, "roster_db.json"), encoding="utf-8"))
    ficha = ficha_nativa(db, a.fid)
    if ficha is None and a.ficha:
        cid, banco, base, lips = map(int, a.ficha.split(","))
        ficha = cid, 0, (banco, base), lips if 0 < lips < NADA else None
    mod = ficha is None
    if mod:
        with open(os.path.join(a.juego, "mods", "_roster", "roster.toml"), "rb") as fh:
            filas = tomllib.load(fh).get("personaje", [])
            ficha = ficha_mod(filas, a.fid) or ficha_traje(filas, db, a.fid)
    if ficha is None or not ficha[2][0]:
        print("vista_charla_ar: el modelo %d no es de nadie" % a.fid)
        return 3
    cid, _forma, bancos, lips = ficha
    m = vh.mr.Model(afs.entry(a.fid))
    if mod:
        soltar_antebrazo(m)
    clips, banco = gestos(afs, bancos, cid)
    if "espera" not in clips:
        print("vista_charla_ar: banco %d sin guardia" % banco)
        return 4
    datos, error = vt.hornear_unidad(afs, dict(modelo=a.fid, banco=banco, clips=clips), cid)
    if error:
        print("vista_charla_ar: " + error)
        return 4
    os.makedirs(a.salida, exist_ok=True)
    vb.exportar_sk(m, os.path.join(a.salida, "sk_%d.sk" % a.fid), vb.giros_select(afs, m, cid),
                   boca(afs, lips, m) if lips else None)
    vt.escribir_tk(a.salida, a.fid, datos[0])   # el último: si existe, la pareja está completa
    print("vista_charla_ar: fid %d (B3 %s, banco %s) -> %s" % (a.fid, cid, banco, {k: v["frames"] for k, v in clips.items()}))
    return 0


if __name__ == "__main__":
    sys.exit(main())
