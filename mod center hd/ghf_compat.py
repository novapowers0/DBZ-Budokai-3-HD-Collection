"""Ajustes numéricos de los dos montajes GHF comprobados. Sin E/S."""
import hashlib
import math
import struct

import capsulas


# Huellas de los cuatro modelos, por orden de forma. No identificar por donante.
_MODELOS = {
    'GHF': ('13422842048ded65', '2c151e06ce7b7257', 'ac5c14e9a5e0d888', '03daf85c1952d372'),
    'port_gohan_futuro': ('afe3c1cb21d60115', '61947e5ba91e03f1', 'c3b76acf8ee1b540', 'e2203bde0e1efb64'),
}
_ACM = {'GHF': {'8a54620aa316f455', '28a815b33d814f16'}, 'port_gohan_futuro': {'e9099a87a401be9d'}}
_ACC = {'GHF': '58951769c026c068', 'port_gohan_futuro': '87fbb67101702897'}


def firma(b):
    return hashlib.sha256(b).hexdigest()[:16]


def conocido(nombre, cfg, modelos):
    voces, gritos = cfg.get('voces'), cfg.get('gritos')
    voz_port = cfg.get('origen_fuente', 'sb2') == 'sb2' and voces == gritos == 'sb2:GHF'
    voz_nativa = nombre == 'GHF' and voces == gritos == 'donante'
    return (nombre in _MODELOS and cfg.get('nombre') == 'Future Gohan'
            and cfg.get('origen_clave', 'GHF') == 'GHF' and (voz_port or voz_nativa)
            and cfg.get('donante') == cfg.get('formas') == cfg.get('modelos_por_traje') == 4
            and cfg.get('modelo_forma') == [0, 1, 2, 3] and not cfg.get('formas_port')
            and tuple(map(firma, modelos)) == _MODELOS[nombre])


def escenas_completas(d):
    from pathlib import Path
    carpeta = Path(d) / 'moveset'
    nombres = ['xml_camara.bin', 'xml_capsulas.toml']
    for i in range(1, 5):
        sufijo = '' if i == 1 else '_forma%d' % i
        nombres.extend(['heroes'+sufijo+'.sdb', 'xml_focos'+sufijo+'.bin', 'xml_forma%d.bin' % i])
    try:
        return all((carpeta/n).is_file() and (carpeta/n).stat().st_size > 0 for n in nombres)
    except OSError:
        return False


def combinar(base, extras):
    # _id_fija reserva IDs distintos para ambas definiciones. Conservar su
    # orden y sus IDs. El último reemplazo gana en CCM y SPX, también en serie.
    originales = list(base)
    for extra in extras:
        if extra.get('tipo') == 'definitiva' and extra.get('reemplaza') == 28 and extra in originales:
            i = originales.index(extra)
            originales[i] = dict(originales[i], equipada=False)
    return originales + list(extras)


def hijo(b, magic):
    # ACM 1 es el actor. Los siguientes son bancos de v?ctima.
    idx = int(magic == b'#ACM')
    off, size, *_ = capsulas.amb_children(b)[idx]
    if b[off:off+4] != magic:
        raise ValueError('orden de bancos inesperado')
    if off + size > len(b):
        raise ValueError('hijo truncado')
    return off, memoryview(b)[off:off+size]


def eventos(sk, ac):
    """Solo etiquetas y relojes comprobados. AP1, HR, efectos, voz y ki intactos."""
    n, tab = struct.unpack_from('>2I', ac, 16)
    cambios = {}
    for cod in range(struct.unpack_from('>I', sk, 16)[0]):
        o = capsulas.csk_block_at(sk, cod)
        if not o:
            continue
        i, pool = struct.unpack_from('>HH', sk, o)
        if pool != 3:
            continue
        if i >= n:
            raise ValueError('índice ACM inválido')
        nf = struct.unpack_from('>I', ac, tab + 16*i + 8)[0]
        for tipo, pos in capsulas.csk_ap_lines(sk, cod):
            if tipo not in (6, 7):
                continue
            fr, _, clase, valor = struct.unpack_from('>HHII', sk, pos)
            dato = tipo, clase, valor, nf, fr
            # Los dos montajes carecen de L22_LHAND, también en Potencial.
            if (tipo, clase, valor) == (6, 0, 22):
                cambios[pos+8] = ('I', 0)
            elif cod in (0x260, 0x261, 0x360, 0x361, 0x27c, 0x27d, 0x37c, 0x37d) and dato == (6, 0, 0, 70, 80):
                cambios[pos] = ('H', nf-1)
            elif 0x2a0 <= cod <= 0x2af and dato == (7, 1, 75, 120, 128):
                cambios[pos] = ('H', nf-1)
            elif 0x2c8 <= cod <= 0x2cf and dato in ((7, 6, 64, 90, 93), (7, 6, 32, 90, 94)):
                cambios[pos] = ('H', fr-5)  # conservar orden y separación
    return cambios


def apoyo(ac, modelo, plaza, antiguo):
    # Las entradas y victorias secundarias usan los mismos índices antiguos
    # en ambos montajes. Las poses ya asentadas de release quedan intactas.
    import numpy as np
    import altura
    import sdbh_idle as idle
    import comprobar_anims as control

    m = idle.render.Model(modelo)
    control.validar_esqueleto(altura.skeleton(modelo))
    nombres, clips = idle.rb.acm_read(bytes(ac))
    if not set(m.labels).issubset(nombres):
        raise ValueError('esqueleto incompatible')
    _, tabla, nb, _ = struct.unpack_from('>4I', ac, 16)
    cambios = {}
    for i in ((4, 5, 6) if antiguo else ()) + (152, 153, 154, 155, 156):
        clip = clips[i]
        motor = altura.factor_motor(plaza if plaza < 64 else 44, clip[1])
        if not motor:
            raise ValueError('factor de altura desconocido')
        mundo = idle.mundo(m, idle.serie(clip), motor)
        y = np.minimum(*(idle.suela(m, mundo, l)[:, :, 1].min(1) for l in 'LR'))
        if not np.isfinite(y).all() or y.min() < .25 or y.max() > 1.15:
            raise ValueError('apoyo fuera de calibración')
        # Ajuste lineal a las claves existentes, sin añadir muestras ni
        # desplazar X/Z. Fijar ambos extremos para evitar saltos al salir.
        raw = clip[3]['WAIST'][1]
        ids, _ = control.claves(raw, '>', 0, 1)
        if ids[0] or ids[-1] != len(y)-1 or np.any(np.diff(ids) <= 0):
            raise ValueError('reloj de cadera inesperado')
        matriz = np.column_stack([np.interp(np.arange(len(y)), ids, e) for e in np.eye(len(ids))])
        dy = .002 - y[ids]
        resto = .002 - y - matriz[:, [0, -1]] @ dy[[0, -1]]
        dy[1:-1] = np.linalg.lstsq(matriz[:, 1:-1], resto, rcond=None)[0]
        if np.max(np.abs(y + matriz @ dy)) > .08:
            raise ValueError('apoyo residual excesivo')
        pistas = struct.unpack_from('>I', ac, tabla + 16*i + 12)[0]
        for j in range(nb):
            if nombres[j] not in ('GHL_WAIST', 'GHF_WAIST'):
                continue
            p = struct.unpack_from('>I', ac, pistas + 4*(2*j+1))[0]
            if not p or ac[p:p+len(raw)] != raw:
                raise ValueError('alias de cadera divergente')
            for k, delta in enumerate(dy):
                at = p + 20 + 16*k
                cambios[at] = ('f', struct.unpack_from('>f', ac, at)[0] + delta/motor)
    return cambios


def encuadre(acc):
    # Solo el último plano de 120 cuadros de estas dos cámaras. Conserva
    # objetivo, recorrido, roll y duración. No confundir con el plano 1.
    n, t = struct.unpack_from('>2I', acc, 16)
    _, _, nf, o = struct.unpack_from('>4I', acc, t + 25*16)
    p = struct.unpack_from('>I', acc, o+12)[0]
    if (n, nf, struct.unpack_from('>I', acc, p+8)[0]) != (26, 120, 2):
        raise ValueError('plano desconocido')
    return {p+16: ('f', math.radians(49)), p+24: ('f', math.radians(49))}


def aplicar(b, grupos):
    # Correcciones sobre el búfer del montador. Ninguna ruta de escritura.
    out = bytearray(b)
    for inicio, cambios in grupos:
        for pos, (fmt, valor) in cambios.items():
            struct.pack_into('>'+fmt, out, inicio+pos, valor)
    return bytes(out)


def ajustar(nombre, cfg, modelos, bancos, cam, plaza, pies=True):
    if not conocido(nombre, cfg, modelos) or len(bancos) != 4 or not cam:
        return bancos, cam, 'sin ajuste'
    oa, acc = hijo(cam, b'#ACC')
    pares = [hijo(b, b'#ACM') for b in bancos]
    firmas = {firma(ac) for _, ac in pares}
    if firma(acc) != _ACC[nombre] or len(firmas) != 1 or not firmas <= _ACM[nombre]:
        return bancos, cam, 'cámara o bancos sin calibrar'
    if (not any(cam[o:o+4] == b'#SPX' for o, *_ in capsulas.amb_children(cam)) or
            (firmas == {'28a815b33d814f16'}) != bool(cfg.get('_heroes_spx'))):
        return bancos, cam, 'combinación de escenas desconocida'
    corregidos = []
    for modelo, banco, (off, ac) in zip(modelos, bancos, pares):
        osk, sk = hijo(banco, b'#CSK')
        ajustes = apoyo(ac, modelo, plaza, nombre == 'port_gohan_futuro') if pies else {}
        corregidos.append(aplicar(banco, [(off, ajustes), (osk, eventos(sk, ac))]))
    return corregidos, aplicar(cam, [(oa, encuadre(acc))]), 'GHF: cuatro formas, eventos y cámara'
