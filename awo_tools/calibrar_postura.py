#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Calibrar la altura de la guardia (ciclo de reposo completo) de un personaje HD contra una referencia.

El problema: un port cuya pista de reposo viene de otro esqueleto queda agachado (pelvis baja, rodillas
dobladas, espalda mas recta) aunque el modelo mida lo mismo. Subir solo la raiz le separaria las botas del
suelo. Aqui se copian a la misma fase los giros de piernas, columna, cuello, cabeza y claviculas de la
referencia (Goku HD si no se indica otra), se compensan las claviculas en los brazos para conservar SU
guardia, se apoya cada bota en Y >= 0, se cuantiza a Euler u16 y el residuo vertical va a WAIST.y (float32).
El clip nuevo se anade al #ACM y solo el codigo de reposo apunta a el: ningun otro codigo cambia.

    python awo_tools/calibrar_postura.py medir   <modelo.bin> <anm.bin> [--id N]
    python awo_tools/calibrar_postura.py aplicar <modelo.bin> <anm.bin> [...] --salida <carpeta> [--id N]
    python awo_tools/calibrar_postura.py --selftest

Referencia: entradas 264 (modelo) y 292 (anm) de us/data_cmn.afs de TU juego, o --ref-modelo/--ref-anm.
Solo bins HD descomprimidos. Si la desviacion de HEAD no pasa de --umbral (1.5 %) y los pies apoyan, no se
toca nada (por eso repetirlo da los mismos bytes). No es para personajes de otra complexion (Krillin, Cell
gigante...): si no puede quedar dentro de la tolerancia, falla sin escribir.
"""
import argparse
import os
from pathlib import Path
import struct
import sys

import numpy as np

import altura
import sdbh_idle as idle
import sdbh_model as sm

REF_MODELO, REF_ANM, REF_ID = 264, 292, 0       # Goku HD (US)
LADOS = 'LR'
PIERNAS = [s + b for s in LADOS for b in ('LEGROT', 'LEG1', 'LEG2', 'FOOT1', 'FOOT2')]
TRONCO = ['WAIST', 'STMC', 'CHEST', 'NECK', 'HEAD']
HOMBROS = ['LCHN', 'RCHN']
CADERA = ('WAIST', 1)
MARGEN = .0001          # la suela queda este poco por encima de Y = 0
APOYO = .005            # mas alto que esto, el pie flota (unidades HD)


def exigir(cond, mensaje):
    if not cond:
        raise ValueError(mensaje)


def referencia(us=None, modelo=None, anm=None):
    """(bytes del modelo, bytes del anm) de la referencia; sin rutas, Goku HD del data_cmn.afs del jugador."""
    if modelo and anm:
        return Path(modelo).read_bytes(), Path(anm).read_bytes()
    exigir(not (modelo or anm), '--ref-modelo y --ref-anm van juntos')
    rb = idle.rb
    cmn = rb.Afs(str(Path(us or rb.default_us()) / 'data_cmn.afs'), rb.work_dir('postura_'))
    return cmn.entry(REF_MODELO), cmn.entry(REF_ANM)


def _suelas(m, w):
    """Y minima de cada bota: la menor entre piel rigida y, si el lector da pesos, mezcla con el padre."""
    y = [idle.suela(m, w, l)[:, :, 1].min(1) for l in LADOS]
    peso = getattr(m, 'peso', None)
    if peso is None:
        return np.array(y)
    usados = np.unique(m.tris)
    for k, lado in enumerate(LADOS):
        for i in idle.pierna(m, lado)[2:]:
            ids = usados[m.vbone[usados] == i]
            if not len(ids) or m.parent[i] < 0:
                continue
            p = np.column_stack((m.pos[ids], np.ones(len(ids))))
            hijo = p @ w[:, i, :3, :].transpose(0, 2, 1)
            padre = p @ np.array(m.local[i]).T @ w[:, m.parent[i], :3, :].transpose(0, 2, 1)
            mezcla = padre + (hijo - padre) * peso[ids, None]
            y[k] = np.minimum(y[k], mezcla[:, :, 1].min(1))
    return np.array(y)


def cargar_modelo(data):
    m = idle.render.Model(bytes(data))
    w = np.array([v['w'] for v in m.avb.vertices()], float)
    m.peso = w
    return m


def _angulo(a, b):
    a, b = idle.unit(a), idle.unit(b)
    return np.degrees(np.arccos(np.clip((a * b).sum(-1), -1, 1)))


def medir(m, serie, motor=1.):
    """Cotas por cuadro del ciclo: alturas de HEAD/WAIST, flexion de rodillas, inclinacion dorsal y suelas."""
    w = idle.mundo(m, serie, motor)

    def p(nombre):
        i = m.bone(nombre)
        exigir(i is not None, 'el esqueleto no tiene %s' % nombre)
        return w[:, i, :3, 3]
    r = {'HEAD': p('HEAD')[:, 1], 'WAIST': p('WAIST')[:, 1],
         'espalda': _angulo(p('NECK') - p('WAIST'), np.array([0., 1., 0.]))}
    for lado, y in zip(LADOS, _suelas(m, w)):
        r['suela_' + lado] = y
        r['rodilla_' + lado] = _angulo(p(lado + 'LEG2') - p(lado + 'LEG1'), p(lado + 'FOOT1') - p(lado + 'LEG2'))
    return r, w


def resumen(r, ref=None):
    s = '  '.join('%s %.3f' % (k, r[k].mean()) for k in
                  ('HEAD', 'WAIST', 'rodilla_L', 'rodilla_R', 'espalda'))
    s += '  suela min %.4f' % min(r['suela_L'].min(), r['suela_R'].min())
    if ref is not None:
        s += '  |HEAD| desviacion max %.3f %%' % (np.abs(r['HEAD'] / ref['HEAD'] - 1).max() * 100)
    return s


def calibrado(r, ref, umbral):
    return (np.abs(r['HEAD'] / ref['HEAD'] - 1).max() <= umbral / 100
            and min(r['suela_L'].min(), r['suela_R'].min()) >= -MARGEN
            and max(r['suela_L'].max(), r['suela_R'].max()) < APOYO)


def _ajustar_apoyo(m, serie, motor):
    """Abduccion minima de cada cadera para que las dos botas lleguen al suelo sin cambiar flexion ni pie."""
    w = idle.mundo(m, serie, motor)
    y = _suelas(m, w)
    for i, lado in enumerate(LADOS):
        j, pie = m.bone(lado + 'LEGROT'), m.bone(lado + 'FOOT1')
        exigir(j is not None and pie is not None, 'el esqueleto no tiene LEGROT/FOOT1 en ' + lado)
        a = w[:, pie, :3, 3] - w[:, j, :3, 3]
        radio = np.linalg.norm(a, axis=1)
        dy = -y[i]
        exigir(np.abs(dy).max() < .1 * altura.leg(altura.skeleton(m.data)),
               'las botas quedan demasiado desiguales para corregirlo con la cadera')
        beta = np.arcsin(np.clip(a[:, 1] / radio, -1, 1)) - np.arcsin(np.clip((a[:, 1] + dy) / radio, -1, 1))
        eje = np.column_stack((a[:, 2], np.zeros(len(w)), -a[:, 0]))
        eje[np.linalg.norm(eje, axis=1) < 1e-6] = (0, 0, 1)    # pierna a plomo: cualquier eje horizontal sirve
        eje = idle.unit(eje)
        giro = idle.giro(np.column_stack((eje * np.sin(beta[:, None] / 2), np.cos(beta / 2))))
        padre = w[:, m.parent[j], :3, :3]
        serie[lado + 'LEGROT', 0] = idle.quat(padre.transpose(0, 2, 1) @ giro @ w[:, j, :3, :3])
        tibia = giro @ w[:, m.parent[pie], :3, :3]
        serie[lado + 'FOOT1', 0] = idle.quat(tibia.transpose(0, 2, 1) @ w[:, pie, :3, :3])


def transplantar(m, mref, original, origen):
    """serie del personaje con piernas/tronco de la referencia a igual fase y SUS brazos compensados."""
    serie = dict(original)
    for h in TRONCO + PIERNAS + HOMBROS:
        if (h, 0) in origen and (h, 0) in original:
            serie[h, 0] = origen[h, 0].copy()
        else:
            exigir(h in HOMBROS or h.endswith('FOOT2'), 'falta el giro %s en el reposo o en la referencia' % h)
    for lado in LADOS:
        clav, brazo = (lado + 'CHN', 0), (lado + 'ARMROT', 0)
        if clav in original and brazo in original and not np.allclose(serie[clav], original[clav]):
            rel = idle.giro(original[clav]) @ idle.giro(original[brazo])
            serie[brazo] = idle.quat(idle.giro(serie[clav]).transpose(0, 2, 1) @ rel)
    exigir(CADERA in origen, 'la referencia no tiene pista de cadera')
    serie[CADERA] = origen[CADERA].copy()
    serie[CADERA][:, 1] += mref.local[mref.bone('WAIST')][1][3] - m.local[m.bone('WAIST')][1][3]
    return serie


def saltos(serie, w):
    """(mayor giro local, mayor giro global) entre cuadros, en grados."""
    local = max((np.degrees(2 * np.arccos(np.clip(np.abs((v[1:] * v[:-1]).sum(1)), 0, 1))).max()
                 for (_, canal), v in serie.items() if not canal and len(v) > 1), default=0.)
    rot = w[:, :, :3, :3]
    cos = ((rot[1:] * rot[:-1]).sum((2, 3)) - 1) / 2
    return local, (np.degrees(np.arccos(np.clip(cos, -1, 1))).max() if len(cos) else 0.)


def calibrar(anm, modelo, ref_modelo, ref_anm, yo=None, umbral=1.5, codigo=0):
    """-> (anm nuevo, informe). Si ya esta calibrado devuelve los mismos bytes. ValueError si no puede."""
    exigir(0 < umbral <= 20, 'umbral fuera de rango (0, 20]')
    m, mref = cargar_modelo(modelo), cargar_modelo(ref_modelo)
    kids, anims, idx = idle.leer(anm, codigo)
    flags, autor, nf, pistas = clip = anims[idx]
    _, ref_anims, ref_idx = idle.leer(ref_anm, 0)
    ref_clip = ref_anims[ref_idx]
    motor = altura.factor_motor(yo, autor) if yo is not None else 1.
    exigir(motor, 'ID o autor fuera de la tabla de cadera del motor')
    motor_ref = altura.factor_motor(REF_ID, ref_clip[1]) or 1.
    original, origen = idle.serie(clip), idle.serie(ref_clip, nf)
    ref, _ = medir(mref, origen, motor_ref)
    antes, _ = medir(m, original, motor)
    info = dict(clip=idx, cuadros=nf, antes=antes, referencia=ref, despues=antes, cambiado=False)
    if calibrado(antes, ref, umbral):
        return anm, info

    serie = transplantar(m, mref, original, origen)
    _ajustar_apoyo(m, serie, motor)
    giros = [(h, 0) for h in TRONCO + PIERNAS + HOMBROS + ['LARMROT', 'RARMROT'] if (h, 0) in serie]

    def escribir(datos, claves):
        nuevo = {s: list(par) for s, par in pistas.items()}
        for h, canal in claves:
            exigir(h in nuevo and nuevo[h][canal], 'sin pista propia para %s' % h)
            v = datos[h, canal].copy()
            nuevo[h][canal] = idle.pista(nuevo[h][canal], canal, v)
        return nuevo

    # Releer la cuantizacion u16 antes de resolver el apoyo final en float32.
    leido = idle.serie((flags, autor, nf, escribir(serie, giros)))
    leido[CADERA] = serie[CADERA]
    piso = _suelas(m, idle.mundo(m, leido, motor)).min(0)
    serie[CADERA] = serie[CADERA].copy()
    serie[CADERA][:, 1] = serie[CADERA][:, 1] + (MARGEN - piso) / motor
    nuevo = escribir(serie, giros + [CADERA])

    # Clip nuevo al final del #ACM; solo la entrada de este codigo cambia. El clip viejo sigue para los demas.
    sk = bytearray(kids[0][0])
    n, tab = struct.unpack_from('>2I', sk, 16)
    subs = struct.unpack_from('>%dI' % n, sk, tab)
    exigir(subs.count(subs[codigo]) == 1, 'el codigo %#x comparte su entrada #CSK con otros: no se toca' % codigo)
    struct.pack_into('>H', sk, subs[codigo], len(anims))
    acm, tipo = kids[1]
    kids[0] = bytes(sk), kids[0][1]
    kids[1] = bytes(idle.rb.acm_append(acm, [(flags, autor, nf, nuevo)])), tipo
    salida = sm.amb_pack(kids)

    _, ver, i = idle.leer(salida, codigo)
    final = idle.serie(ver[i])
    despues, w = medir(m, final, motor)
    for (h, canal), v in final.items():
        exigir(np.isfinite(v).all(), 'pista no finita en ' + h)
        if canal == 0 and (h, canal) in giros:
            exigir(abs(np.dot(v[0], v[-1])) > 1 - 1e-9, 'el ciclo no cierra en ' + h)
    local, glob = saltos(final, w)
    antes_local, antes_glob = saltos(original, idle.mundo(m, original, motor))
    exigir(local < max(120, antes_local + 1e-6) and glob < max(120, antes_glob + 1e-6), 'salto de giro >= 120 grados')
    error = np.abs(despues['HEAD'] / ref['HEAD'] - 1).max() * 100
    exigir(error <= umbral, 'HEAD queda a %.2f %% de la referencia (tolerancia %.2f): otra complexion' % (error, umbral))
    exigir(min(despues['suela_L'].min(), despues['suela_R'].min()) >= -MARGEN, 'las botas atraviesan el suelo')
    exigir(max(despues['suela_L'].max(), despues['suela_R'].max()) < APOYO, 'un pie queda sin apoyo')
    info.update(despues=despues, cambiado=True, salto_local=local, salto_global=glob)
    return salida, info


def informar(nombre, info, log=print):
    log('%s: clip %d, %d cuadros' % (nombre, info['clip'], info['cuadros']))
    log('  referencia  ' + resumen(info['referencia']))
    log('  antes       ' + resumen(info['antes'], info['referencia']))
    log('  ' + ('despues     ' + resumen(info['despues'], info['referencia']) if info['cambiado']
                else 'ya esta dentro de la tolerancia: sin cambios'))


def calibrar_mod(carpeta, us=None, umbral=1.5, yo=None, log=print):
    """Para importar.py: calibra el reposo de cada banco (moveset y xml_forma) de un mod ya creado, con el
    modelo de su forma. Lo que no puede calibrarse queda como estaba, con un aviso. -> bancos cambiados."""
    import tomllib  # noqa: PLC0415
    carpeta = Path(carpeta)
    ficha = tomllib.loads((carpeta / 'personaje.toml').read_text(encoding='utf-8-sig'))['personaje']
    yo = ficha.get('id', 44) if yo is None else yo      # sin casilla fija: 44 (H 1), como importar.py
    bancos = ficha.get('moveset') or []
    bancos = [bancos] if isinstance(bancos, str) else list(bancos)
    modelos = ficha.get('modelos') or []
    if not bancos or not modelos:
        log('altura en guardia: sin banco propio, nada que calibrar')
        return 0
    mapa = ficha.get('modelo_forma') or list(range(len(modelos)))
    pares = {}
    for i, rel in enumerate(bancos):
        k = mapa[i] if i < len(mapa) and 0 <= mapa[i] < len(modelos) else 0
        pares.setdefault(rel, modelos[k])
        xml = 'moveset/xml_forma%d.bin' % (i + 1)
        if (carpeta / xml).is_file():
            pares.setdefault(xml, modelos[k])
    ref = referencia(us)
    cambiados = 0
    for rel, modelo in pares.items():
        ruta = (carpeta / rel).resolve()
        exigir(ruta.is_relative_to(carpeta.resolve()), 'ruta fuera del mod: ' + rel)
        try:
            nuevo, info = calibrar(ruta.read_bytes(), (carpeta / modelo).read_bytes(), *ref, yo=yo, umbral=umbral)
        except (ValueError, KeyError, IndexError, struct.error, OSError) as ex:
            log('aviso: altura en guardia de %s sin calibrar (%s)' % (rel, ex))
            continue
        informar(rel, info, log)
        if info['cambiado']:
            ruta.write_bytes(nuevo)
            cambiados += 1
    return cambiados


# ---------------------------------------------------------------- autoprueba sin archivos de juego
def _sintetico():
    """Humanoide de cajas y un #AMB (#CSK + #ACM) inventado: el mismo que la referencia pero agachado."""
    huesos = [('WAIST', -1, (0, 0, 0)), ('STMC', 0, (0, 1, 0)), ('CHEST', 1, (0, 1, 0)), ('NECK', 2, (0, 1, 0)),
              ('HEAD', 3, (0, 1, 0))]
    for lado, x in (('L', 1), ('R', -1)):
        base = len(huesos)
        huesos += [(lado + 'CHN', 2, (x * .5, .5, 0)), (lado + 'ARMROT', base, (x * .5, 0, 0)),
                   (lado + 'LEGROT', 0, (x * .6, 0, 0)), (lado + 'LEG1', base + 2, (0, 0, 0)),
                   (lado + 'LEG2', base + 3, (0, -3, 0)), (lado + 'FOOT1', base + 4, (0, -3, 0)),
                   (lado + 'FOOT2', base + 5, (0, -.5, .5))]

    class Falso:
        labels = ['XXX_' + h for h, _, _ in huesos]
        parent = [p for _, p, _ in huesos]
        data = None
        peso = None

        def __init__(self):
            self.local = [sm.trs(p, (0, 0, 0, 1)) for _, _, p in huesos]
            pos, vbone, tris = [], [], []
            for i, (h, _, _) in enumerate(huesos):
                if 'FOOT' in h:
                    n = len(pos)
                    pos += [(-.3, -.2, -.3), (.3, -.2, -.3), (0, -.2, .3)]
                    vbone += [i] * 3
                    tris.append((n, n + 1, n + 2))
            self.pos, self.vbone, self.tris = np.array(pos, float), np.array(vbone), np.array(tris)

        def bone(self, nombre):
            return next((i for i, label in enumerate(self.labels) if label.endswith('_' + nombre)), None)
    skel = [('XXX_' + h, (0, 0, 0, 1), p, par) for h, par, p in huesos]
    nombres = [h for h, _, _ in huesos]

    def banco(rodilla, cadera_y, nf=30):
        pistas = {}
        for h in nombres:
            ang = rodilla if h.endswith('LEG2') else -rodilla if h.endswith('LEG1') else 0
            if h.endswith('LEG1'):
                ang = -rodilla // 2
            if h.endswith('FOOT1'):
                ang = -rodilla // 2
            pistas[h] = [struct.pack('>4I', 0, 0, 2, 0)[:8] + struct.pack('>I', 2)
                         + b''.join(struct.pack('>4H', t, ang % 65536, 0, 0) for t in (0, nf - 1)), None]
        pistas['WAIST'][1] = struct.pack('>3I', 0, 1, 2) + b''.join(
            struct.pack('>I3f', t, 0, cadera_y, 0) for t in (0, nf - 1))
        acm = bytearray(b'#ACM' + bytes(12) + struct.pack('>4I', 0, 32, len(nombres), 32) + b''.join(
            n.encode().ljust(32, b'\0') for n in nombres))
        acm = idle.rb.acm_append(bytes(acm), [(0, 0, nf, pistas), (0, 0, nf, pistas)])
        # codigo 0 -> clip 0; codigos 1 y 2 -> clip 0 tambien (comparten clip, no entrada)
        csk = b'#CSK' + bytes(12) + struct.pack('>2I3I', 3, 24, 36, 84, 132) + b''.join(
            struct.pack('>2H', clip, 3) + bytes(44) for clip in (0, 0, 1))     # entradas de 48 B como las reales
        return sm.amb_pack([(csk, 0), (acm, 0)])
    return Falso, skel, banco


def selftest():
    Falso, skel, banco = _sintetico()
    global cargar_modelo
    guardado = cargar_modelo, altura.skeleton
    cargar_modelo = lambda data: Falso()                        # noqa: E731
    altura.skeleton = lambda data: skel
    try:
        # pies a 6.7 bajo la cintura; bota de 0.2
        ref = banco(2000, 6.6)
        suela = -medir(Falso(), idle.serie(idle.leer(ref, 0)[1][idle.leer(ref, 0)[2]]), 1.)[0]['suela_L'][0]
        ref = banco(2000, 6.6 + suela + MARGEN)
        bajo = banco(9000, 5.0)
        nuevo, info = calibrar(bajo, b'', b'', ref, yo=0)
        assert info['cambiado'] and nuevo != bajo
        assert np.abs(info['despues']['HEAD'] / info['referencia']['HEAD'] - 1).max() < .015
        assert info['despues']['suela_L'].min() >= -MARGEN and info['despues']['suela_R'].max() < APOYO
        # los otros codigos conservan su clip
        for cod in (1, 2):
            assert altura.code_anim(nuevo, cod) == altura.code_anim(bajo, cod)
        assert altura.code_anim(nuevo, 0) == 2
        # idempotente
        assert calibrar(nuevo, b'', b'', ref, yo=0)[0] == nuevo
        # ya calibrado: ni un byte
        assert calibrar(ref, b'', b'', ref, yo=0)[0] == ref
        for mal in (dict(umbral=0), dict(umbral=50), dict(yo=999)):
            try:
                calibrar(bajo, b'', b'', ref, **dict(dict(yo=0), **mal))
                raise AssertionError('debia fallar: %s' % mal)
            except ValueError:
                pass
        try:
            calibrar(b'#AMB' + bytes(60), b'', b'', ref, yo=0)
            raise AssertionError('banco vacio aceptado')
        except (ValueError, IndexError, struct.error):
            pass
    finally:
        cargar_modelo, altura.skeleton = guardado
    print('SELFTEST calibrar_postura OK')
    return 0


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    if argv == ['--selftest']:
        return selftest()
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('accion', choices=('medir', 'aplicar'))
    ap.add_argument('modelo', type=Path)
    ap.add_argument('bancos', type=Path, nargs='+', help='anm/xml HD (#AMB) con reposo propio')
    ap.add_argument('--id', type=int, help='ID del personaje (cadera H del motor); sin el, factor 1')
    ap.add_argument('--us', help='carpeta us del juego (referencia Goku HD)')
    ap.add_argument('--ref-modelo', type=Path)
    ap.add_argument('--ref-anm', type=Path)
    ap.add_argument('--umbral', type=float, default=1.5, help='desviacion maxima de HEAD en %% (1.5)')
    ap.add_argument('--salida', type=Path, help='carpeta nueva para las copias (aplicar)')
    a = ap.parse_args(argv)
    try:
        if a.accion == 'aplicar':
            exigir(a.salida, 'aplicar exige --salida')
            for f in a.bancos:
                exigir((a.salida / f.name).resolve() != f.resolve(), 'la salida no puede pisar el original')
            exigir(len({f.name for f in a.bancos}) == len(a.bancos), 'dos bancos con el mismo nombre')
        ref = referencia(a.us, a.ref_modelo, a.ref_anm)
        modelo = a.modelo.read_bytes()
        for f in a.bancos:
            datos = f.read_bytes()
            nuevo, info = calibrar(datos, modelo, *ref, yo=a.id, umbral=a.umbral)
            informar(f.name, info)
            if a.accion == 'aplicar':
                a.salida.mkdir(parents=True, exist_ok=True)
                (a.salida / f.name).write_bytes(nuevo)
    except (ValueError, OSError, KeyError, IndexError, struct.error) as ex:
        print('ERROR: %s' % ex, file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
