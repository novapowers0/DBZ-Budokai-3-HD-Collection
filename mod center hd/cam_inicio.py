#!/usr/bin/env python3
# -*- coding: utf-8 -*-
r"""cam_inicio.py (Kit: escenarios_convertir.instalar lo llama al crear cada alta) - camara de presentacion (inicio del combate) para los escenarios AÑADIDOS (B1/B2/IW).

Problema: todos los altas usan los 3 clips de camara del escenario donante 44 (#ACC de su objeto 0), pensados para la
geometria del 44; en otro mapa atraviesan suelo/muros o miran donde no hay nada. Los clips duran lo que espera el guion
(#SPX del donante: 260 + 240 + 300 cuadros), asi que se conservan duraciones y claves y solo se cambian los VALORES.

Que hace: carga el bin del escenario (mods\<mod>\us\data_cmn.afs\<entrada>\geom.bin), saca un mapa de alturas de su
geometria, elige la mejor de varias trayectorias genericas (revelado -> travelling -> acercamiento al centro del
combate) puntuando altura sobre el suelo y vista despejada, y escribe `cam_inicio.bin` en la carpeta del mod.
src/escenarios.cpp lo aplica sobre el #ACC cargado SOLO con dbz3_escenarios_cam_inicio = true y solo en altas.

Uso:
  python tools\cam_inicio.py generar "<juegos>\mods\Torneo B2" [--copia otra_carpeta_mods]
  python tools\cam_inicio.py evaluar "<juegos>\mods\Torneo B2"       # metricas del donante frente a la nueva
  python tools\cam_inicio.py todos <juegos>\mods                      # todos los mods con [[escenario]]
Formato cam_inicio.bin: "CAMI", u32 n_floats, n_floats f32 LE (clip -> pista -> clave -> valores del #ACC original).
"""
import math
import re
import struct
import sys
from pathlib import Path

import numpy as np

RAIZ = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(RAIZ / "mod center hd"), str(RAIZ / "awo_tools")]
import escenarios_convertir as E  # noqa: E402

CELDA = 8.0

# Mapas (entrada de data_cmn) donde la camara propia salio mejor o igual que la del donante en pares con juez (5/12). El resto
# se queda con la del donante aunque la cvar este ON: encenderla no empeora ningun mapa. CAM_INICIO_TODAS=1 las genera todas (pruebas).
APROBADOS = {5000, 5001, 5002, 5003, 5004, 5006, 5008, 5023, 5061, 5063, 5064, 5066, 5067}   # B2: Base RR, Torneo, Templo, Namek, Llanura, Islas, Calle; B1: Paramo; IW: 897, 903, 906, 881, 883


def permitido(carpeta):
    import os  # noqa: PLC0415
    if os.environ.get("CAM_INICIO_TODAS"):
        return True
    m = re.search(r"^entrada\s*=\s*(\d+)", (Path(carpeta) / "stage.toml").read_text(encoding="utf-8"), re.M)
    return bool(m) and int(m.group(1)) in APROBADOS


def cargar_zdd(carpeta):
    toml = (Path(carpeta) / "stage.toml").read_text(encoding="utf-8")
    entrada = int(re.search(r"^entrada\s*=\s*(\d+)", toml, re.M).group(1))
    b = (Path(carpeta) / "us" / "data_cmn.afs" / str(entrada) / "geom.bin").read_bytes()
    if b[:4] == b"\x0f\xf5\x12\xee":
        b = E.lzx(b, False)
    k = E.hijos_amb(b, ">")
    return b[k[0][0]:k[0][0] + k[0][1]]


class Mapa:
    """Mapa de alturas (techo de la geometria por celda) y centro/radio jugable."""

    def __init__(self, zdd):
        self.iw = False
        try:
            ms = E._modelos_escenario(zdd)
            ms[0].posed(None)
        except Exception:  # noqa: BLE001
            ms = []
        if not ms:                       # IW: el terreno cuelga de un #AWO que el recorrido por objetos no encuentra
            ms = self._awos(zdd)
            self.iw = bool(ms)
        if not ms:
            self.n = 3000 // int(CELDA)
            self.h = np.full((self.n, self.n), -1e9)
            self.vacio = np.zeros((self.n, self.n), bool)
            self.rad, self.G, self.sin_mapa = 330.0, 0.0, True
            return
        self.sin_mapa = False
        P0, _ = ms[0].posed(None)
        rad = 330.0 if self.iw else max(np.ptp(P0[:, 0]), np.ptp(P0[:, 2])) / 2
        tri_all = []
        for m in ms:
            P, _ = m.posed(None)
            cielo = (not self.iw) and rad < 800 and np.ptp(P, axis=0).max() > 4 * rad
            if cielo:
                continue
            tri_all.append(P[np.asarray(m.tris)])          # (n,3,3)
        T = np.concatenate(tri_all)
        T = T[np.isfinite(T).all(axis=(1, 2))]
        # recorte a +-1500 del origen (B1 es una malla enorme)
        cen = T.mean(axis=1)
        T = T[(np.abs(cen[:, 0]) < 1500) & (np.abs(cen[:, 2]) < 1500)]
        self.n = 3000 // int(CELDA)
        self.h = np.full((self.n, self.n), -1e9)
        pts = np.concatenate([T, T.mean(axis=1, keepdims=True)], axis=1).reshape(-1, 3)
        self.cap = self.iw or rad >= 800
        if self.cap:                      # cielo y nubes van pegados al terreno (IW, B1): fuera todo lo alto
            pts = pts[pts[:, 1] <= 450]
        ix = np.clip(((pts[:, 0] + 1500) / CELDA).astype(int), 0, self.n - 1)
        iz = np.clip(((pts[:, 2] + 1500) / CELDA).astype(int), 0, self.n - 1)
        np.maximum.at(self.h, (ix, iz), pts[:, 1])
        # triangulos grandes (suelo): muestreo baricentrico
        ext = np.ptp(T, axis=1).max(axis=1)
        for t in T[ext > CELDA * 2][:30000]:
            if self.cap and t[:, 1].min() > 450:
                continue
            m = int(min(80, max(4, np.ptp(t, axis=0).max() / CELDA * 1.5)))
            aa, cc = np.meshgrid(np.linspace(0, 1, m), np.linspace(0, 1, m))
            ok = aa + cc <= 1
            aa, cc = aa[ok], cc[ok]
            q = t[0] * aa[:, None] + t[1] * cc[:, None] + t[2] * (1 - aa - cc)[:, None]
            if self.cap:
                q = q[q[:, 1] <= 450]
            ii = ((q[:, 0] + 1500) / CELDA).astype(int)
            jj = ((q[:, 2] + 1500) / CELDA).astype(int)
            v = (ii >= 0) & (ii < self.n) & (jj >= 0) & (jj < self.n)
            np.maximum.at(self.h, (ii[v], jj[v]), q[v, 1])
        self.vacio = self.h < -1e8
        self._piso_techo = (T, pts)
        self.rad = float(min(max(rad, 220.0), 380.0)) if rad < 800 else 330.0
        # suelo en el centro del combate: vertices del suelo (primera malla) a < 60 del origen; B1 (una sola malla): y = 0
        # suelo en el centro del combate: la superficie mas alta por debajo de y = 120 en un radio de 30 del origen
        pc = pts[(np.hypot(pts[:, 0], pts[:, 2]) < 30) & (pts[:, 1] <= 120)]
        d = np.hypot(P0[:, 0], P0[:, 2])
        self.G = float(pc[:, 1].max()) if len(pc) else float(P0[np.argmin(d), 1])
        # interior (cupula/techo sobre el centro): dos capas, piso (hasta G+110) y techo (lo mas bajo por encima)
        self.interior = bool(rad < 800 and not self.iw and self.alt(0, 0, r=1) > self.G + 150)
        self.piso = np.full((self.n, self.n), -1e9)
        self.techo = np.full((self.n, self.n), 1e9)
        if self.interior:
            ix = np.clip(((pts[:, 0] + 1500) / CELDA).astype(int), 0, self.n - 1)
            iz = np.clip(((pts[:, 2] + 1500) / CELDA).astype(int), 0, self.n - 1)
            bajo = pts[:, 1] <= self.G + 110
            np.maximum.at(self.piso, (ix[bajo], iz[bajo]), pts[bajo, 1])
            np.minimum.at(self.techo, (ix[~bajo], iz[~bajo]), pts[~bajo, 1])
        del self._piso_techo

    @staticmethod
    def _awos(zdd):
        import model_render as MR  # noqa: PLC0415
        marks = []
        for mg in (b"#AWO", b"#AZT", b"#ACM", b"#ACC", b"#ACE"):
            i = 0
            while (i := zdd.find(mg, i + 1)) > 0:
                marks.append((i, mg))
        marks.sort()
        azt = [o for o, m in marks if m == b"#AZT"]
        blk = lambda o: zdd[o:next((a for a, _ in marks if a > o), len(zdd))]  # noqa: E731
        out = []
        for o, m in marks:
            if m != b"#AWO" or not azt:
                continue
            try:
                mod = MR.Model(E.amb_hd([(blk(o), 0xFFFFFFFF), (blk(azt[0]), 0xFFFFFFFF)]))
                mod.posed(None)
                if len(mod.tris):
                    out.append(mod)
            except Exception:  # noqa: BLE001
                pass
        return out

    def punto_detalle(self):
        """Punto con mas relieve en la corona 0,5R-1,3R (lo mas alto sobre el suelo, tope G+250); sin relieve, el centro."""
        if getattr(self, "_L", None) is not None:
            return self._L
        gg = self.piso if self.interior else self.h
        mejor, L = 20.0, None
        for ang in np.radians(np.arange(0, 360, 15)):
            for f in (0.6, 0.9, 1.2):
                x, z = f * self.rad * math.sin(ang), f * self.rad * math.cos(ang)
                a = self.alt(x, z, r=2, piso=True) - self.G
                if self.alt(x, z, r=2) > -1e8 and min(a, 250.0) > mejor:
                    mejor, L = min(a, 250.0), (x, self.G + 0.5 * min(a, 250.0), z)
        self._L = L if L else (0.0, self.G + 16, 0.0)
        return self._L

    def techo_en(self, x, z):
        i, j = int((x + 1500) / CELDA), int((z + 1500) / CELDA)
        return self.techo[i, j] if 0 <= i < self.n and 0 <= j < self.n else 1e9

    def alt(self, x, z, r=0, piso=False):
        g = self.piso if (piso and self.interior) else self.h
        i, j = int((x + 1500) / CELDA), int((z + 1500) / CELDA)
        i0, i1, j0, j1 = max(0, i - r), min(self.n, i + r + 1), max(0, j - r), min(self.n, j + r + 1)
        if i0 >= i1 or j0 >= j1:
            return -1e9
        return g[i0:i1, j0:j1].max()

    def hueco(self, x, z):
        i, j = int((x + 1500) / CELDA), int((z + 1500) / CELDA)
        return not (0 <= i < self.n and 0 <= j < self.n) or self.vacio[i, j]


def evaluar(mapa, muestras):
    """muestras: lista (ojo, objetivo). Devuelve (puntuacion 0..1, detalle)."""
    malo_suelo = malo_vista = malo_vacio = 0
    for ojo, obj in muestras:
        h = mapa.alt(ojo[0], ojo[2], r=3, piso=True)
        if mapa.hueco(ojo[0], ojo[2]):
            malo_vacio += 1
        elif ojo[1] < h + 8 or (mapa.interior and ojo[1] > mapa.techo_en(ojo[0], ojo[2]) - 10):
            malo_suelo += 1
        d = np.linalg.norm(np.array(obj) - np.array(ojo))
        bloq = False
        for s in np.linspace(0.08, 0.85, 14):
            p = np.array(ojo) + (np.array(obj) - np.array(ojo)) * s
            if mapa.alt(p[0], p[2], piso=True) > p[1] + 3:
                bloq = True
                break
        malo_vista += bloq
    n = max(len(muestras), 1)
    pt = 1.0 - (malo_suelo * 1.5 + malo_vista + malo_vacio * 1.0) / n
    return pt, dict(suelo=malo_suelo / n, vista=malo_vista / n, vacio=malo_vacio / n)


def trayectoria(mapa, theta0, esc, ci, u):
    """(ojo, objetivo, fov) del clip ci (0..2) en u = 0..1."""
    R, G = mapa.rad, mapa.G
    d0 = 1.25 * R * esc
    if ci == 0:      # revelado: alto y lejos, baja girando
        th, d, h = theta0 + math.radians(40) * u, d0 * (1 - 0.1 * u), G + R * (0.26 - 0.12 * u)
        L = mapa.punto_detalle()
        obj, fov = tuple(L[i] * (1 - 0.3 * u) + (0, G + 30, 0)[i] * 0.3 * u for i in range(3)), 0.80
    elif ci == 1:    # travelling lateral a media altura
        th, d, h = theta0 + math.radians(40 + 90 * u), d0 * 0.8, G + R * (0.12 + 0.01 * u)
        lat = math.radians(40 + 90 * u + 90)
        L = mapa.punto_detalle()
        w = 0.7 * (1 - u) + 0.0
        obj, fov = tuple(L[i] * w + (0, G + 30, 0)[i] * (1 - w) for i in range(3)), 0.72
    else:            # acercamiento al centro del combate
        e = u * u * (3 - 2 * u)
        th = theta0 + math.radians(130 + 20 * u)
        d = d0 * 0.8 * (1 - e) + max(0.40 * R * esc, 110) * e
        h = G + R * (0.11 - 0.05 * e) + 6
        obj, fov = (0, G + 14 + 14 * e, 0), 0.72 + 0.06 * e
    ojo = (d * math.sin(th), h, d * math.cos(th))
    return ojo, obj, fov


def elegir(mapa, clips):
    """Mejor (theta0, esc) por puntuacion sobre muestras cada 6 cuadros de los 3 clips."""
    mejor = None
    for th in np.radians(np.arange(0, 360, 20)):
        for esc in (1.0, 0.85, 0.7, 0.55):
            muestras = []
            for ci, cl in enumerate(clips):
                for f in range(0, cl["cuadros"], 6):
                    o, t, _ = trayectoria(mapa, th, esc, ci, f / max(cl["cuadros"] - 1, 1))
                    muestras.append((o, t))
            pt, det = evaluar(mapa, muestras)
            if mejor is None or pt > mejor[0]:
                mejor = (pt, th, esc, det)
    return mejor


def generar_valores(mapa, clips, th, esc):
    out = []
    for ci, cl in enumerate(clips):
        for j, pista in enumerate(cl["pistas"]):
            for k in pista["claves"]:
                u = k[0] / max(cl["cuadros"] - 1, 1)
                o, t, fov = trayectoria(mapa, th, esc, ci, u)
                if j == 0:
                    out += list(o)
                elif j == 1:
                    out += list(t)
                elif j == 2:
                    out.append(k[1])              # el giro del donante (0 o 0,14)
                else:
                    out.append(fov)
    return out


def clips_donante():
    nat = E.hd_nativo(44)
    k = E.hijos_amb(nat, ">")
    z = nat[k[0][0]:k[0][0] + k[0][1]]
    return E._acc_be(E.camaras_hd(z)[0])


def donante_muestras(clips):
    m = []
    for cl in clips:
        e, t = cl["pistas"][0]["claves"], cl["pistas"][1]["claves"]
        for a in range(0, min(len(e), len(t)), 6):
            m.append((tuple(e[a][1:]), tuple(t[a][1:])))
    return m


def generar_en(zdd, carpeta):
    """Llamado por escenarios_convertir.instalar: escribe (o quita) cam_inicio.bin del mod. Nunca rompe la instalacion."""
    try:
        dst = Path(carpeta) / "cam_inicio.bin"
        if not permitido(carpeta):
            dst.unlink(missing_ok=True)
            return None
        clips = clips_donante()
        mapa = Mapa(zdd)
        pt, th, esc, det = elegir(mapa, clips)
        dst = Path(carpeta) / "cam_inicio.bin"
        if mapa.sin_mapa or pt < 0.7:
            dst.unlink(missing_ok=True)
            return None
        v = generar_valores(mapa, clips, th, esc)
        dst.write_bytes(b"CAMI" + struct.pack("<I", len(v)) + struct.pack("<%df" % len(v), *v))
        return pt
    except Exception as e:  # noqa: BLE001
        print("aviso: camara de inicio propia no generada (%s): se queda la del donante" % e)
        return None


def cmd(a):
    clips = clips_donante()
    if a[0] == "todos":
        for d in sorted(Path(a[1]).iterdir()):
            if (d / "stage.toml").exists() and "[[escenario]]" in (d / "stage.toml").read_text(encoding="utf-8"):
                try:
                    cmd(["generar", str(d)])
                except Exception as e:  # noqa: BLE001
                    print(d.name, "ERROR", e)
        return
    carpeta = Path(a[1])
    if a[0] == "generar" and not permitido(carpeta):
        (carpeta / "cam_inicio.bin").unlink(missing_ok=True)
        print("%-28s fuera de la lista APROBADOS: se queda la camara del donante" % carpeta.name)
        return
    mapa = Mapa(cargar_zdd(carpeta))
    pt0, det0 = evaluar(mapa, donante_muestras(clips))
    pt, th, esc, det = elegir(mapa, clips)
    print("%-28s R=%4.0f G=%5.1f  donante %.2f %s  ->  nueva %.2f %s (theta %d, esc %.2f)" % (
        carpeta.name, mapa.rad, mapa.G, pt0, {k: round(v, 2) for k, v in det0.items()}, pt,
        {k: round(v, 2) for k, v in det.items()}, math.degrees(th), esc))
    if a[0] == "generar" and mapa.sin_mapa:
        print("   -> sin mapa de alturas (modelo IW no legible aqui): no se valida, se queda la camara del donante")
        (carpeta / "cam_inicio.bin").unlink(missing_ok=True)
    elif a[0] == "generar" and pt < 0.7:
        print("   -> sin camara propia (puntuacion baja, p.ej. interior con techo): se queda la del donante")
        (carpeta / "cam_inicio.bin").unlink(missing_ok=True)
    elif a[0] == "generar":
        v = generar_valores(mapa, clips, th, esc)
        (carpeta / "cam_inicio.bin").write_bytes(b"CAMI" + struct.pack("<I", len(v)) + struct.pack("<%df" % len(v), *v))


if __name__ == "__main__":
    if len(sys.argv) < 3:
        print(__doc__)
        sys.exit(1)
    cmd(sys.argv[1:])
