"""Nimba. Dos posturas originales y dos perfiles del mismo catálogo modular US."""
import base64
import hashlib
import json
import math
from pathlib import Path
import struct

PIEZAS = 'fc4b244cd01da771a8a7750ef6ab70b28c82809c00472fc9fcc1e7fd488aff0c'
CURVAS = '9dc9b224f356d3e25c40b3d3593963fb24b082da137a4fdbee1712cbcfc19fc6'
US140 = '3353b0904fd5560045e03f87c33a662b2446ccdad1e5e99bd79f74befbbd6fc5'
CORR21 = '6194e0e8e8e85e61e798f907d1b980f9fc26f32e37dd9374f8485975fceddfb3'
ESTILO_EXPORTADO = 36
US143 = '608dbd593dcfc4ccce6067d0e197b09aca46707e640a94c01b0ed8de4347236d'
US145 = 'e192d7383060aa3a203a73368a6786dafa4bfeccc7a199b36c980376ce9e4d9d'
U = struct.unpack_from


def sha(b):
    return hashlib.sha256(b).hexdigest()


def capsulas_exportadas(equipadas):
    # El estilo 36 ofrece dos especiales y una definitiva que transcurre en forma base.
    equivalentes = {123: 128, 124: 127, 125: 126, 126: 126, 127: 127, 128: 128}
    return list(dict.fromkeys([equivalentes[x] for x in equipadas if x in equivalentes] + [127, 128]))


def validar(f, afs=None):
    if (type(f.get('nimba21')) is not int or f['nimba21'] not in (1, 2) or
            f.get('cuerpo') != 35 or f.get('traje', 0) != 0 or
            not str(f.get('mod20', '')).startswith('1:majin:') or
            any(f.get(k, 35) != 35 for k in ('donante', 'modelo_donante', 'postura18_estilo')) or
            any(f.get(k) for k in ('modelo_eu', 'cac100', 'iw', 'postura18', 'giro_pecho', '_ssj')) or
            (afs is not None and Path(afs.path).parent.name.lower() != 'us')):
        raise ValueError('Nimba 21 requiere Majin modular US 35, traje 0 y estilo 35 sin giros manuales')


def enlace(amb, ir, pulir):
    # La pose de enlace se ajusta antes de pasar cada pieza al espacio del hueso.
    av = ir.AwgVertexBuffer._parse(amb)
    base = av.awg0 + ir.be32(av.data, av.awg0 + 0x14)
    out = bytearray(amb)
    for i, delta in ((2, .41), (3, .34), (4, .36), (11, .36)):
        off = base + 80*i + 20
        if pulir and i in (2, 3):
            delta += .22
        struct.pack_into('>f', out, off, U('>f', amb, off)[0] - delta)
    t = math.radians(16) / 2
    struct.pack_into('>4f', out, base + 80*19, math.sin(t), 0., 0., math.cos(t))
    return bytes(out)


def pulida(g):
    """Perfil 2. Cada superficie se transforma en una copia, también las expresiones."""
    import numpy as np
    pos = np.array(g['P'], dtype=float)
    n = np.array(g['N'], dtype=float)
    x, y, z = pos.T
    # Dos tramos de columna más cortos. La cintura, las piernas y los pies se conservan.
    dy = np.interp(y, [.12, 2.6441, 4.5928], [0., .22, .44])
    n[:, 1] /= 1 - np.select([(y > .12) & (y < 2.6441), (y >= 2.6441) & (y < 4.5928)],
                             [.22 / 2.5241, .22 / 1.9487], 0.)
    if g['name'].startswith('Mechón '):
        # Ocho secciones y un vértice de cierre. Despejar la sien sin mover el nacimiento.
        if len(y) != 57:
            raise ValueError('Mechón incompatible')
        j = np.minimum(np.arange(57) // 7, 7)
        lado = np.sign(x)
        x += lado * np.array([0., .02, .07, .16, .22, .31, .45, .60])[j]
        z -= np.array([0., .00, .07, .23, .42, .56, .74, .94])[j]
        y += np.array([0., .00, .03, .06, .09, .16, .29, .49])[j]
        # Normales de la nueva curva. Compartir la normal en ambos bordes de la costura UV.
        tri = np.asarray(g['tris'])
        a, b, c = pos[tri].transpose(1, 0, 2)
        caras = np.cross(b - a, c - a)
        caras[(caras * n[tri].mean(1)).sum(1) < 0] *= -1
        normales = np.zeros_like(n)
        for col in tri.T:
            np.add.at(normales, col, caras)
        for i in range(0, 56, 7):
            normales[i] = normales[i+6] = normales[i] + normales[i+6]
        ok = np.linalg.norm(normales, axis=1) > 1e-8
        n[ok] = normales[ok]
    elif g['host'] == 23:
        x *= 1.07
        n[:, 0] /= 1.07
        z *= 1.06
        n[:, 2] /= 1.06
    elif g['host'] in (17, 19):
        # El borde de la muñeca permanece unido. Reducir el alcance visual de los dedos.
        u = np.clip((abs(x) - 8.04) / .55, 0., 1.)
        s = 1 - .13*u
        x[:] = np.sign(x) * (8.04 + (abs(x) - 8.04)*s)
        y[:] = 7.205 + (y - 7.205)*s
        z *= s
    y -= dy
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1.e-10)
    return dict(g, P=pos, N=n)


def montar(amb, f, r, p, iris, colores, juego, *, edicion=None):
    """Usar los mismos identificadores, tintes, listas de manos y gestos del editor."""
    import modular20
    import numpy as np
    import model_render as mr
    import injertar_ropa as ir
    import texture_b3 as tb
    validar(f)
    ruta = Path(juego) / 'res/heroe/mod20/nimba/combate21.gz'
    b = modular20.banco_verificado(modular20.verificar(ruta, PIEZAS, 'banco de combate Nimba'))
    # El taller puede extender el banco en memoria. Nunca se toma código de una ficha o un mod.
    if edicion is not None:
        b = edicion(p, b, PIEZAS, r, iris)
    if sha(amb) != p.HOST or b['origen']['35'] != p.HOST or modular20.receta(f['mod20'], b) != r:
        raise ValueError('El anfitrión o las piezas no corresponden a Nimba')
    if edicion is None:
        b = p.ojos_banco(b, r, iris)
    pulir = f['nimba21'] == 2
    amb = enlace(amb, ir, pulir)
    m = mr.Model(amb)

    def unir(grupo):
        return p.unir([pulida(g) for g in grupo] if pulir else grupo)

    piezas = p.piezas(r, b)
    jobs = []
    for h in sorted({g['host'] for g in piezas}):
        grupo = [g for g in piezas if g['host'] == h]
        t = m.mats[m.table.draws[h]['material']]['tex']
        jobs.append(dict(host=h, zona=str(h)+' '+grupo[0]['name'], prim_destino=4 if h >= 16 else 5,
                         quitar=np.ones(len(m.tris), bool), rgba=np.zeros(m.tex[t].shape, np.uint8),
                         tex_destino=t, **unir(grupo)))
    data, rep = ir.injertar_ropa_multi(amb, m, jobs)
    buf = bytearray(data)
    claves = p.claves(r)
    for t in tb.parse_azt(data)[1]:
        k, x = t['idx'], t['bitmap_abs']
        z = base64.b64decode(b['atlas'][claves[k]], validate=True)
        if len(z) != t['size'] - 128:
            raise ValueError('Atlas de Nimba incompatible')
        for q, tex in zip(colores, ((2,), (6,), (10, 11), (8,))):
            if k in tex and (k != 11 or r['piezas']['hombros'] not in ('sin', 'oro')) and (
                    k != 8 or r['piezas']['botas'] != 'libre'):
                z = p.teñir(z, q)
        buf[x:x+len(z)] = z
    aux = []
    worlds = m.worlds()
    for j in m.variants().values():
        grupo, t, hueso = p.auxiliar(j, r, b)
        a = unir(grupo)
        n = len(grupo[0]['tris'])
        aux.append(dict(awg=j, marco=worlds[hueso], tex=t,
                        cuentas=[n, len(a['tris'])-n] if j <= 8 else [n], **a))
    data, rep['auxiliares'] = p.reemplazos(bytes(buf), aux)
    return data, rep


def datos_curvas():
    # El parche de Windows puede convertir los saltos de línea del JSON.
    # Comprobar la misma representación en el empaquetado y en el juego.
    raw = Path(__file__).with_name('nimba_curvas21.json').read_bytes().replace(b'\r\n', b'\n')
    if sha(raw) != CURVAS:
        raise ValueError('Curvas de Nimba sin validar')
    return raw


def curvas(estilo=35):
    raw = datos_curvas()
    clips = []
    for campos in json.loads(raw):
        pistas = {}
        for suf, par in campos.items():
            giro, pos = [base64.b64decode(v, validate=True) if v else None for v in par]
            # CORR21 conserva el tipo 0 en rotación y 1 en traslación. Las pistas
            # constantes también tienen dos claves, en 0 y 59, para el interpolador.
            if giro:
                giro = giro[:4] + bytes(4) + giro[8:]
            pistas[suf] = [giro, pos]
        # La pose está medida en la malla de Nimba. H[estilo]/H[estilo] conserva su altura.
        clips.append((9, estilo, 60, pistas))
    return clips


def banco(anm, acm_append, marea=False, ajuste_exportado=None):
    """Extender únicamente el banco privado. La cámara y el resto de acciones quedan intactos."""
    import sdbh_model as sm
    alternativo = ajuste_exportado is not None
    if alternativo:
        import altura
        if marea or sha(anm) != US145:
            raise ValueError('Se requiere US 145 sin modificar')
        anm = altura.scale_hips(anm, *ajuste_exportado)
    hijos = [(bytes(anm[o:o+s]), t) for o, s, t, _ in sm.amb_kids(anm)]
    sk, acm = hijos[0][0], hijos[1][0]
    n = U('>I', acm, 16)[0]
    if marea:
        if (n != 105 or sha(sk[32:0x8a08]) != '4f0ad6a5139536aa9c9aefe02fc642ccfe9674e99fd9b46859e4dd17deec53fb'
                or any(U('>HH', sk, U('>I', sk, U('>I', sk, 20)[0] + 4*c)[0]) != (i, 3)
                       for c, i in ((0x4fe, 103), (0x4ff, 104)))):
            raise ValueError('Marea no conserva el banco de Nimba')
    elif n != (119 if alternativo else 102) or (not alternativo and sha(anm) != US140):
        raise ValueError('Se requiere US 140 sin modificar')
    out = bytearray(sk)
    offsets = (0x1e1c, 0x1e4c) if alternativo else (0x1ab8, 0x1ae8)
    for i, codigo in enumerate((0, 2)):
        bloque = U('>I', sk, U('>I', sk, 20)[0] + 4*codigo)[0]
        if bloque != offsets[i] or U('>HH', sk, bloque) != (i, 3):
            raise ValueError('Acción de Nimba ya sustituida')
        struct.pack_into('>H', out, bloque, n+i)
        cantidad, tabla = U('>2I', sk, bloque+40)
        aps = {ap: (k, ptr) for ap, k, ptr in (U('>HHI', sk, tabla+8*j) for j in range(cantidad))}
        esperados = ({5}, {4, 5, 6})[i] if alternativo else {0, 5, 6}
        if set(aps) != esperados or cantidad != len(esperados) or any(
                k != (1 if ap == 4 else 2) for ap, (k, _) in aps.items()):
            raise ValueError('Acciones incompatibles con reposo y guardia')
        if 0 in aps:
            out[aps[0][1]+3] = 0  # sin corrección automática de mirada en estos dos estados
        if 6 in aps:
            for mano in (0, 1):
                out[aps[6][1]+16*mano+11] = 0  # palma propia L00
    hijos[0] = bytes(out), hijos[0][1]
    hijos[1] = acm_append(acm, curvas(ESTILO_EXPORTADO if alternativo else 35)), hijos[1][1]
    resultado = sm.amb_pack(hijos)
    if len(resultado) > 2097152 or (not marea and not alternativo and sha(resultado) != CORR21):
        raise ValueError('Banco de Nimba distinto del comprobado o demasiado grande')
    return resultado


def preparar(f, datos, informe, fid, ssj, afs):
    validar(f, afs)
    if (fid != 133 or ssj or f.get('donante') != 35 or not f.get('nombre') or
            informe.get('modelo_b3_sha256') != sha(datos) or
            informe.get('mod20', {}).get('familia') != 'majin'):
        raise ValueError('Nimba sin su montaje modular de combate')
    return 'nimba21 = %d\nnimba21_modelo = "%s"\n' % (f['nimba21'], sha(datos))


def combate(rb, nombre, c, cid, cmn, modelo, bancos, con_marea):
    estilo = c.get('donante')
    alternativo = estilo == ESTILO_EXPORTADO
    # La rueda presta una plaza nativa a los IDs lógicos. El banco nuevo usa el
    # estilo del donante en las curvas y no lleva el ID lógico en sus datos.
    plaza_valida = cid in rb.ALL_IDS or (alternativo and rb.LOGICO_BASE <= cid <= 0x7fffffff)
    if (not nombre.startswith('heroe_') or not plaza_valida or
            type(c.get('nimba21')) is not int or c['nimba21'] not in (1, 2) or
            Path(cmn.path).parent.name.lower() != 'us' or estilo not in (35, ESTILO_EXPORTADO) or
            c.get('fisica') != 35 or c.get('formas') != 1 or len(c.get('modelos', ())) != 1 or
            c.get('nimba21_modelo') != sha(modelo) or len(bancos) != int(con_marea) or
            (c.get('camara') and not con_marea) or
            any(c.get(k) for k in ('moveset', 'origen_fuente', 'formas_de', 'formas_donante', 'equipo',
                                   'absorciones_nativas', 'cac18_postura', 'cac18_giro_pecho'))):
        raise ValueError('Montaje ajeno a la ficha modular de Nimba')
    if alternativo:
        import altura
        if (con_marea or c.get('celda') is False or c.get('ayudantes') or c.get('_capsulas')
                or c.get('ficha_nativa') is not None or c.get('tecnicas') or c.get('marea20')
                or c.get('capsulas_nativas') != capsulas_exportadas(c.get('capsulas_nativas', ()))
                or sha(cmn.entry(143)) != US143):
            raise ValueError('El estilo 36 requiere una exportación con su cámara y sus cápsulas de base')
        base = cmn.entry(145)
        propio, donante = altura.skeleton(modelo), altura.skeleton(cmn.entry(141))

        def jerarquia(huesos):
            return {altura.suffix(n): altura.suffix(huesos[p][0]) if p >= 0 else None
                    for n, _, _, p in huesos}

        if (propio[0][0] != 'XBUM_BODY' or not jerarquia(donante).items() <= jerarquia(propio).items()):
            raise ValueError('Los huesos de combate del estilo 36 no encajan en el modelo de Nimba')
        ajuste = altura.correccion(propio, donante, altura.any_tracks(base))
        return banco(base, rb.acm_append, ajuste_exportado=ajuste)
    return banco(bancos[0] if con_marea else cmn.entry(140), rb.acm_append, con_marea)
