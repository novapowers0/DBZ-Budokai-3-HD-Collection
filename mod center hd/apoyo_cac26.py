"""Ajusta el apoyo de guardias y golpes prestados midiendo la suela del CaC."""
from dataclasses import dataclass, replace
import struct

import numpy as np

import altura
import biblioteca_anim
import model_render
import sdbh_idle

SUELO = (*range(0x012), *range(0x200, 0x280))
AIRE = (*range(0x100, 0x112), *range(0x300, 0x380))
# Contacto y vuelo, en largos de pierna, según SDBH y el banco de apoyo del Taller.
TOL_SUELO = 0.06
TOL_AIRE = 0.15
MARGEN = 0.003
CARGA = (0x0F, 0x10, 0x11)
SUBIDA = (0x109, 0x10A, 0x10B, 0x10C, 0x10D)


def hijo(rb, raw, marca):
    for i, (off, size, _, _) in enumerate(rb.capsulas.amb_children(raw)):
        if size and raw[off:off + 4] == marca:
            return i, raw[off:off + size]
    raise ValueError(f'Falta {marca!r} en el banco ANM')


def acm(rb, raw):
    resultado = []
    for i, (off, size, _, _) in enumerate(rb.capsulas.amb_children(raw)):
        if size and raw[off:off + 4] == b'#ACM':
            datos = raw[off:off + size]
            nombres, clips = rb.acm_read(datos)
            resultado.append((i, datos, {rb._suffix(n) for n in nombres}, clips))
    if not resultado:
        raise ValueError('Falta el ACM en el banco ANM')
    return resultado


@dataclass(frozen=True)
class Orden:
    csk: bytes
    clip: tuple
    guarda: tuple | None
    visible: int
    talla_mundo: bool

    def pista_guarda(self):
        return self.guarda is not None and bool(self.guarda[3].get('WAIST', (None, None))[1])


def orden(rb, privado, comun_sk, bancos, comunes, k):
    sk = privado if rb.capsulas.csk_block_at(privado, k) else comun_sk
    sub = biblioteca_anim._subbloques(sk, k)
    if len(sub) != 1:
        raise ValueError('orden ausente o con variantes')
    p = sub[0]
    fila, grupo, visible, marca = struct.unpack_from('>HHi8xI', sk, p)
    guarda_id = struct.unpack_from('>I', sk, p + 32)[0]
    if grupo not in (0, 3, 4) or marca & ~4:
        raise ValueError('banco o corrección de talla ajenos al cálculo')
    grupo_base = comunes if grupo == 0 else bancos[grupo - 3]
    clip = grupo_base[3][fila]
    guarda = bancos[1][3][guarda_id] if guarda_id != 0xFFFFFFFF else None
    if guarda is not None and not guarda[3]:
        guarda = None
    fl, _, n, pistas = clip
    if fl & 0x10 or not 2 <= n <= 2048 or not pistas:
        raise ValueError('pistas de apoyo no compatibles')
    dato = Orden(sk, clip, guarda, visible if 0 < visible < n else n, bool(marca & 4))
    if not (dato.pista_guarda() or pistas.get('WAIST', (None, None))[1]):
        raise ValueError('falta traslación de WAIST')
    return dato


class Cuerpo:
    def __init__(self, raw, talla):
        self.modelo = model_render.Model(raw)
        self.pierna = float(altura.leg(altura.skeleton(raw)))
        self.talla = talla
        if not np.isfinite(self.pierna) or self.pierna <= 0 or talla is None:
            raise ValueError('cuerpo sin altura o talla verificable')
        self.raiz = self.modelo.bone('WAIST')
        if self.raiz is None:
            raise ValueError('cuerpo sin WAIST')
        self.padres = set()
        padre = self.modelo.parent[self.raiz]
        while padre >= 0:
            nombre = altura.suffix(self.modelo.labels[padre])
            if nombre in self.padres:
                raise ValueError('jerarquía de WAIST ambigua')
            self.padres.add(nombre)
            padre = self.modelo.parent[padre]

    def medir(self, orden):
        clip, guarda = orden.clip, orden.guarda
        datos = sdbh_idle.serie(clip)
        if guarda is not None:
            for pista, valores in sdbh_idle.serie(guarda).items():
                datos[pista] = valores[np.minimum(np.arange(clip[2]), len(valores) - 1)]
        autor = guarda[1] if guarda and any(guarda[3].get('WAIST', ())) else clip[1]
        factor = 1. if orden.talla_mundo else altura.factor_motor(self.talla, autor)
        if not factor:
            raise ValueError('autor fuera de la tabla de tallas')
        if any((hueso, 0) in datos for hueso in self.padres):
            raise ValueError('giro sobre WAIST, su eje Y no es constante')
        mundo = sdbh_idle.mundo(self.modelo, datos, factor)
        if not np.isfinite(mundo).all():
            raise ValueError('pose no finita')
        suelas = [sdbh_idle.suela(self.modelo, mundo, l)[:orden.visible, :, 1].min(1) for l in 'LR']
        return np.minimum(*suelas) / self.pierna, factor, mundo[:, self.raiz, (0, 2), 3]


def desplazamiento(k, actual, original, base_actual, base_original):
    """Desplaza el clip entero solo cuando la diferencia es de altura de origen."""
    aire = k in AIRE
    tolerancia = TOL_AIRE if aire else TOL_SUELO
    y = actual - base_actual
    ref = original - base_original
    error = y - ref
    delta = -float(np.median(error))
    if aire:
        minimo, maximo = -.62, .35 if k == 0x110 else .12
        entrada, salida = (.65, .65) if k in SUBIDA else (.35, .35 if k == 0x110 else .15)
    elif k in CARGA:
        minimo, maximo, entrada, salida = 0., .50, .50, .50
    elif k == 0x0E:
        minimo, maximo, entrada, salida = 0., .30, np.inf, .06
    else:
        minimo, maximo, entrada, salida = 0., .12, .25, .12

    def desviaciones(serie):
        return np.array([minimo-serie.min(), serie.min()-maximo, serie[0]-entrada, serie[-1]-salida])

    margen = desviaciones(ref).clip(min=.03)
    if np.max(np.abs(error)) <= tolerancia and (desviaciones(y) <= margen).all():
        return 0.
    if not aire:
        delta = max(delta, MARGEN - float(actual.min()))
    if (np.max(np.abs(error + delta)) > tolerancia
            or (desviaciones(y + delta) > margen).any()):
        raise ValueError('la diferencia no se corrige con traslación vertical constante')
    return delta


def ajustar_clip(clip, delta):
    fl, autor, n, pistas = clip
    giro, posicion = pistas['WAIST']
    nclaves, = struct.unpack_from('>I', posicion, 8)
    if not nclaves or len(posicion) != 12 + 16 * nclaves or not np.isfinite(delta):
        raise ValueError('traslación de WAIST no válida')
    salida = bytearray(posicion)
    for p in range(20, len(posicion), 16):
        y, = struct.unpack_from('>f', posicion, p)
        struct.pack_into('>f', salida, p, y + delta)
    return fl, autor, n, dict(pistas, WAIST=(giro, bytes(salida)))


def aplicar(rb, comun_raw, bancos, fuentes, cuerpos, referencias, tallas):
    """Calcula todos los cambios antes de emitir bytes. El primer ANM contiene el ACM privado."""
    comun_sk = hijo(rb, comun_raw, b'#CSK')[1]
    comunes = acm(rb, comun_raw)[0]
    base = acm(rb, bancos[0])
    original = acm(rb, fuentes[0])
    nuevos = [[] for _ in base]
    salidas = list(bancos)
    medidas = {}
    omitidas = {}
    for f, (raw, nativo, model, ref, talla) in enumerate(zip(bancos, fuentes, cuerpos, referencias, tallas)):
        if raw is None or nativo is None:
            continue
        propio, donante = Cuerpo(model, talla), Cuerpo(ref, talla)
        si, sk = hijo(rb, raw, b'#CSK')
        sk_ref = hijo(rb, nativo, b'#CSK')[1]
        editado = sk
        for grupo in (SUELO, AIRE):
            base_prop = 0.
            base_ref = 0.
            for k in grupo:
                if not (rb.capsulas.csk_block_at(sk, k) or rb.capsulas.csk_block_at(comun_sk, k)):
                    if k == grupo[0]:
                        break
                    continue
                try:
                    dato = orden(rb, sk, comun_sk, base, comunes, k)
                    ref_dato = orden(rb, sk_ref, comun_sk, original, comunes, k)
                    if dato.visible != ref_dato.visible:
                        raise ValueError('duración visible distinta')
                    y, factor, xz = propio.medir(dato)
                    ref_y, _, _ = donante.medir(ref_dato)
                    if k == 0:
                        base_ref = float(ref_y.min())
                    elif k == 0x100:
                        delta = -float(np.median(y - ref_y))
                        if np.max(np.abs(y - ref_y + delta)) > TOL_AIRE:
                            raise ValueError('espera aérea con otra trayectoria')
                        base_ref = float(ref_y.min())
                        base_prop = float(y.min())
                        if abs(delta) < .045:
                            continue
                    if k != 0x100:
                        delta = desplazamiento(k, y, ref_y, base_prop, base_ref)
                    if abs(delta) < .003:
                        continue
                    capa = int(dato.pista_guarda())
                    clip = dato.guarda if capa else dato.clip
                    nombres, existentes = base[capa][2:4]
                    if any(any(p) and h not in nombres for h, p in clip[3].items()):
                        raise ValueError('hueso fuera de la tabla privada')
                    corregido = ajustar_clip(clip, delta * propio.pierna / factor)
                    modificado = replace(dato, guarda=corregido) if capa else replace(dato, clip=corregido)
                    observado, _, final_xz = propio.medir(modificado)
                    if (np.max(np.abs(observado - y - delta)) > .0001
                            or not np.allclose(xz, final_xz, rtol=0., atol=1e-6)):
                        raise ValueError('traslación observada fuera de la Y esperada')
                    numero = len(existentes) + len(nuevos[capa])
                    if numero >= 0xFFFF:
                        raise ValueError('el banco privado no admite más clips')
                    siguiente = bytearray(rb.capsulas.csk_graft(editado, k, dato.csk, k))
                    p = rb.capsulas.csk_block_at(siguiente, k)
                    if capa:
                        struct.pack_into('>I', siguiente, p + 32, numero)
                    else:
                        struct.pack_into('>HH', siguiente, p, numero, 3)
                    editado = bytes(siguiente)
                    nuevos[capa].append((*corregido[:3], {h: p for h, p in corregido[3].items() if h in nombres}))
                    medidas[f, k] = (float(y.min()), float(observado.min()), delta)
                    if k == 0x100:
                        base_prop = float(observado.min())
                except (ValueError, KeyError, IndexError, struct.error) as error:
                    omitidas[f, k] = str(error)
                    if k == grupo[0]:
                        break
        if editado != sk:
            salidas[f] = rb.capsulas.amb_rebuild(raw, {si: editado})
    reemplazos = {cab[0]: rb.acm_append(cab[1], nuevos[i]) for i, cab in enumerate(base) if nuevos[i]}
    if reemplazos:
        salidas[0] = rb.capsulas.amb_rebuild(salidas[0], reemplazos)
    return salidas, medidas, omitidas
