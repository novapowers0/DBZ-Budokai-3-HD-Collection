"""Acabado de los ports de Heroes. Solo se leen los recursos locales del Kit."""
import io
import re
import struct
from types import SimpleNamespace

import numpy as np


def croma(rgb, factor):
    """Reducir la distancia al gris de igual luma; vale en unidades o en bytes."""
    y = np.sum(rgb * np.array([.2126, .7152, .0722], np.float32), axis=-1, keepdims=True)
    return y + factor * (rgb - y)


def asentar_faldon(src, rig):
    """Compensar la pérdida de la cadena trasera del abrigo al pasar a BRL.

    En la guardia plantada el extremo rígido entra 0,545 unidades en el suelo.
    Abrir 9 grados en el pivote de Heroes deja 0,129 de margen. Conservar la
    costura de la cintura y aplicar el mismo giro a las dos caras y sus normales.
    """
    if src['name'].lower() != 'bcbjkb01':
        return
    raiz = 'xBJK_BskirtC'
    cadena = [raiz+s for s in ('', '1', '2', '3')]
    cintura = rig.bmap_name.get('waist')
    if not cintura or any(rig.bmap_name.get(h) != cintura for h in cadena):
        return
    esk = src['esk']
    pivote = esk.world[esk.index[raiz]][:3, 3]
    tramo = pivote[1] - esk.world[esk.index[cadena[2]]][1, 3]
    if tramo <= 0:
        return
    for partes in src['parts'].values():
        for pieza in partes:
            indices = [i for i, nombre in enumerate(pieza.bone_names) if nombre in cadena]
            if not indices:
                continue
            peso = (pieza.weights * np.isin(pieza.bones, indices)).sum(axis=1)
            v = np.flatnonzero((peso > 0) & (pieza.pos[:, 1] < pivote[1]))
            t = np.minimum(1., (pivote[1]-pieza.pos[v, 1])/tramo)
            ang = np.radians(9.) * t*t*(3-2*t) * peso[v]
            c, s = np.cos(ang), np.sin(ang)
            for datos, centro in ((pieza.pos, pivote[1:]), (pieza.nrm, np.zeros(2))):
                y, z = (datos[v, 1:]-centro).T
                datos[v, 1:] = np.column_stack((c*y-s*z, s*y+c*z)) + centro


def aura_reposo(ficha):
    """Ajuste opcional para fichas nuevas sin efectos elegidos por el autor.

    Hay dos selectores independientes: clase de char96 y fila de efectos.
    No basta con pasar la fila a 'normal' si la clase sigue en 4. Aislar el
    velo solo en las formas de donante observadas, sin tocar el banco de FX.
    """
    # La fila se anula para toda la forma (comprobar tambien la carga en juego).
    if (ficha.get('origen_fuente', 'sdbh') != 'sdbh' or ficha.get('formas_de')
            or any(k.startswith('aura_') for k in ficha)):
        return {}
    formas = ficha.get('formas_donante') or range(ficha.get('formas', 1))
    # Perfiles HD observados: 40 hereda clase 4, 11 cambia de fila al
    # transformar y 28 hereda la fila de la plaza aunque su banco sea 0.
    velo = {40: (0, 1), 28: (0,), 11: (1,)}.get(ficha.get('donante'), ())
    tipos = ['ninguna' if i in velo else 'base' for i in formas]
    if 'ninguna' not in tipos:
        return {}
    ajustes = {'aura_tipos_forma': tipos}
    if ficha['donante'] == 40 and all(t == 'ninguna' for t in tipos):
        ajustes['aura_formas'] = [0]*len(tipos)
    return ajustes


def separar_guardia(base, gigante):
    """Bancos HD ya pulidos de GJR 00/01. Devuelve dos AMB, sin escribir.

    Una forma puede leer su CSK pero resolver el grupo 3 en el ACM base.
    Reservar el mismo indice nuevo en ambos ACM y apuntar SOLO el reposo
    gigante a el. No reasignar tecnicas ni retocar las pistas de poses.
    """
    import sdbh_idle as idle
    import sdbh_model as sm
    import roster_build as rb

    datos = [idle.leer(b) for b in (base, gigante)]
    (_, clips, i), (_, otros, j) = datos
    if i != j:
        if j < len(clips) and clips[j] == otros[j]:
            return base, gigante
        raise ValueError('Guardias con indices distintos y sin copia comun')
    clip = otros[j]
    n = len(clips)
    if (n != len(otros) or n >= 0xffff or clip[0] & 0x10 or not clip[3]
            or not clip[3].get('WAIST') or not clip[3]['WAIST'][1]):
        raise ValueError('Bancos incompatibles para separar la guardia')
    salida = []
    for forma, (kids, previos, _) in enumerate(datos):
        if forma:
            csk, tipo = kids[0]
            total, tabla = struct.unpack_from('>2I', csk, 16)
            offsets = struct.unpack_from('>%dI' % total, csk, tabla)
            p = offsets[0]
            if not p or offsets.count(p) != 1 or struct.unpack_from('>HH', csk, p) != (j, 3):
                raise ValueError('Entrada CSK de guardia compartida o incompatible')
            kids[0] = (csk[:p] + struct.pack('>H', n) + csk[p+2:], tipo)
        acm, tipo = kids[1]
        kids[1] = (rb.acm_append(acm, [clip]), tipo)
        nuevo = sm.amb_pack(kids)
        _, leidos, indice = idle.leer(nuevo)
        if indice != (n if forma else i) or leidos != previos + [clip]:
            raise ValueError('No se conserva el banco de guardia')
        salida.append(nuevo)
    return tuple(salida)


def _giro_bota(idle, raw, q, bucle):
    pista = idle.pista(raw, 0, q, bucle)
    if struct.unpack_from('>I', pista, 8)[0] == 1:
        pista = (pista[:8] + struct.pack('>I', 2) + pista[12:20]
                 + struct.pack('>H', len(q)-1) + pista[14:20])
    return pista


def _aplanar_apoyo(idle, modelo, mundo, nuevo, largo):
    """Corregir el apoyo de puntillas de una entrada terrestre. La altura
    del tobillo sobre el otro decide cuanto giro conservar en el pie libre.
    El giro minimo del empeine evita invertirlo al proyectar la puntera.
    """
    base = idle.mundo(modelo, {('WAIST', 1): np.zeros((1, 3))})[0]
    alturas = []
    for lado in 'LR':
        pie = modelo.bone(lado+'FOOT1')
        alturas.append(mundo[:, pie, 1, 3] - base[pie, 1, 3])
    for lado, y in zip('LR', alturas):
        _, tibia, pie, punta = idle.pierna(modelo, lado)
        libre = np.clip((y - np.minimum(*alturas)) / (.20*largo), 0, 1)
        libre = (libre**2 * (3 - 2*libre))[:, None]
        r = mundo[:, pie, :3, :3]
        arriba = r @ base[pie, 1, :3]
        plano = idle.arco(arriba, np.broadcast_to([0., 1., 0.], arriba.shape)) @ r
        for nombre, padre, hijo, objetivo in (
                (lado+'FOOT1', tibia, pie, plano),
                (lado+'FOOT2', pie, punta, r @ modelo.local[punta][:3, :3])):
            inversa = mundo[:, padre, :3, :3].transpose(0, 2, 1)
            q = idle.quat(inversa @ objetivo)
            original = idle.quat(inversa @ mundo[:, hijo, :3, :3])
            original[(q*original).sum(1) < 0] *= -1
            giro = idle.unit((1-libre)*q + libre*original)
            nuevo[nombre][0] = _giro_bota(idle, nuevo[nombre][0], giro, False)


def calibrar_botas(modelo, clip, codigo, yo, *, aplanar=False, vuelo=False):
    """Poses de pie de Heroes ya calibradas. Devuelve un clip HD sin escribir.

    Aplicar a entradas terrestres o tras plantar la guardia. vuelo=True es
    solo para la guardia de vuelo bajo ya regulada por idle.altura_vuelo.
    """
    import sdbh_idle as idle
    import altura

    flags, autor, nf, pistas = clip
    if vuelo and codigo != 0:
        raise ValueError('El vuelo bajo solo corresponde a la guardia')
    if codigo not in (0, 0x280, 0x281, 0x2a0) or altura.factor_motor(yo, autor) != 1:
        raise ValueError('Se requiere una pose de pie con autor calibrado')
    datos = idle.serie(clip)
    if ('WAIST', 1) not in datos:
        raise ValueError('Falta la posicion de cadera')
    mundo = idle.mundo(modelo, datos)
    largo = altura.leg(altura.skeleton(modelo.data))
    nuevo = {h: list(par) for h, par in pistas.items()}
    if codigo in (0x280, 0x281):
        # Los giros de Heroes y la traslacion del donante pueden incluso
        # tener relojes distintos. Mantener el paso (pie libre) y el viaje
        # horizontal; medir la suela de apoyo en cada cuadro del clip final.
        y = np.minimum.reduce([idle.suela(modelo, mundo, l)[:, :, 1].min(1) for l in 'LR'])
        ids, _ = idle.control.claves(pistas['WAIST'][1], '>', 0, 1)
        if aplanar:
            _aplanar_apoyo(idle, modelo, mundo, nuevo, largo)
            plano = idle.mundo(modelo, idle.serie((flags, autor, nf, nuevo)))
            y = np.minimum.reduce([idle.suela(modelo, plano, l)[:, :, 1].min(1) for l in 'LR'])
        elif np.max(np.abs(y)) <= .01*largo and ids[-1] == nf-1:
            return clip
        pos = datos['WAIST', 1].copy()
        pos[:, 1] -= y
        nuevo['WAIST'][1] = idle.pista(None, 1, pos, False)
    else:
        # La direccion FOOT1->FOOT2 incluye la caida vertical del empeine.
        # Proyectarla en XZ antes de enderezar el pie puede invertirlo. En
        # su lugar buscar la rotacion plana mas cercana a la tibia en todo
        # el clip: maximizar la traza de Ry(angulo).T @ tibia respecto al bind.
        bind = idle.mundo(modelo, {('WAIST', 1): np.zeros((1, 3))})[0]
        for lado in 'LR':
            _, tibia, pie, _ = idle.pierna(modelo, lado)
            r = mundo[:, tibia, :3, :3]
            base = bind[pie, :3, :3]
            media = r.mean(0) @ bind[tibia, :3, :3].T
            s, c = media[0, 2]-media[2, 0], media[0, 0]+media[2, 2]
            if np.hypot(s, c) < 1e-6:
                raise ValueError('Tibia sin orientacion horizontal estable')
            meta = idle.render.rot_y(np.degrees(np.arctan2(s, c))) @ base
            actual = mundo[:, pie, :3, :3]
            if np.trace(meta.T @ actual.mean(0)) >= 1 + 2*np.cos(np.radians(15)):
                continue
            nombre = lado+'FOOT1'
            q = idle.quat(r.transpose(0, 2, 1) @ meta)
            nuevo[nombre][0] = _giro_bota(idle, pistas[nombre][0], q, codigo == 0)
        # Una clave sola deja sin tramo a la rama del pie en combate.
        for h in giros_sin_tramo((flags, autor, nf, nuevo)):
            raw = nuevo[h][0]
            nuevo[h][0] = raw[:8] + struct.pack('>I', 2) + bytes(2) + raw[14:20] + struct.pack('>H', nf-1) + raw[14:20]

    final = flags, autor, nf, nuevo
    w = idle.mundo(modelo, idle.serie(final))
    suelas = np.array([idle.suela(modelo, w, l)[:, :, 1].min(1) for l in 'LR'])
    error = suelas.min(0) if codigo in (0x280, 0x281) else suelas
    if vuelo:
        # Conservar la cadera y exigir la onda prevista en AMBAS suelas.
        error = suelas - idle.altura_vuelo(nf) * (largo / 100.)
    if not np.isfinite(error).all() or np.max(np.abs(error)) > .01*largo:
        raise ValueError('Revisar el contacto de la pose %#x' % codigo)
    return final


def reflejo_corporal(body):
    """Indice del mapa compartido por la mayoria del cuerpo, si lo hay.
    No contar las repeticiones de cara/manos ni convertir una visera en piel.
    """
    total, cuenta = 0, {}
    for s in body:
        total += len(s.tris)
        if len(s.texdefs) >= 3 and not s.name.upper().endswith('_ALPHA'):
            i = s.texdefs[2]
            cuenta[i] = cuenta.get(i, 0) + len(s.tris)
    return next((i for i, n in cuenta.items() if 2*n > total), None)


def _turquesa(r, g, b):
    return (g >= b) & (b > 2*r) & (g-b < .25*g)


def _piel_turquesa(src):
    # Exigir relleno coincidente de cara y mano. Un traje azul o un
    # reflejo de entorno no identifican el color de la piel.
    cara, mano = set(), set()
    for nombre, partes in src['parts'].items():
        if nombre in ('L_hand', 'R_hand'):
            tonos = mano
        elif 'L00' in nombre and nombre.endswith('_face'):
            tonos = cara
        else:
            continue
        for s in partes:
            if len(s.texdefs) == 2:
                tono = tono_base(src['emb'][s.texdefs[0]][1], s.uv, s.tris)
                if _turquesa(*tono):
                    tonos.add(tono)
    return bool(cara & mano)


def ajustar_bases(src):
    """Calibraciones medidas en combate. Hacerlas antes de calcular la resta
    y despues de crear las manos, para compartir color de piel y sombreado.
    Solo afectan a los atlas de los modelos ensayados, no al donante HD.
    """
    piel = _piel_turquesa(src)
    if not piel and src['name'].lower() != 'bcg19b00':
        return
    bases = {s.texdefs[0] for piezas in src['parts'].values() for s in piezas if s.texdefs}
    for i, (label, img, _) in enumerate(src['emb']):
        if i not in bases and not label.startswith('mano HD '):
            continue
        rgb = img[..., :3].astype(np.float32)
        r, g, b = rgb.transpose(2, 0, 1)
        if piel:
            # Piel turquesa (tambien los bordes de tinta), no la chaqueta azul.
            mask = _turquesa(r, g, b)
            # S en luz: 0.29-0.33 en los recortes de piel HD. Con .54 el
            # turquesa daba 0.51 despues de la cuantizacion RGB565.
            factor = .30
        else:
            # Pantalon, chaleco y gorro de A19. Conservar blanco, rojo y negro.
            mask = (r > g) & (g > .5*r) & (g-b > .25*r)
            factor = .76
        if mask.any():
            out = img.copy()
            out[mask, :3] = np.rint(croma(rgb[mask], factor))
            # Invalidar el atajo DXT1: de lo contrario se copiaria la base antigua.
            src['emb'][i] = (label, out, b'')


def tono_base(img, uv, tris):
    """Color del relleno, sin mezclar otras piezas del mismo atlas ni tinta.

    El percentil por canal descarta la tinta fina. Redondear a pasos de 8
    permite compartir la rampa entre expresiones y poses casi identicas.
    """
    if not len(tris):
        return (255, 255, 255)
    h, w = img.shape[:2]
    u, v = np.floor(uv[tris].mean(1) * (w, h)).astype(int).T
    color = np.percentile(img[v % h, u % w, :3], 65, axis=0)
    return tuple(np.minimum(np.rint(color / 8) * 8, 255).astype(int).tolist())


def rampa_neutra(tpl, reserva):
    """La mas frecuente del cuerpo puede ser piel, o una rampa de metal.
    Buscar la curva de tela de 3 tonos en la propia plantilla HD."""
    from PIL import Image
    candidatas = []
    for i in {struct.unpack_from('>I', m, 0x34)[0] for m in tpl.materials}:
        if i >= len(tpl.textures) or not tpl.textures[i]:
            continue
        w, h, _, raw = tpl.textures[i]
        if (w, h) != (64, 64):
            continue
        row = np.asarray(Image.open(io.BytesIO(raw)).convert('RGB'), float)[0]
        # Perfil B3 de referencia: Goku/Vegeta, sombra, medio y luz.
        error = abs(row[[8, 32, 54]] - np.array([[90], [49], [0]])).mean()
        candidatas.append((error, i))
    return min(candidatas)[1] if candidatas else reserva


def es_dorado(rampa):
    """Pelo Super Saiyan u oro: su media sombra sigue amarilla, la de la piel vira a marron o rosa.
    Medido en los 883 modelos de Heroes: ninguna piel cumple las dos condiciones."""
    r, g, b = rampa[20:32].mean(0)
    return bool(g > .75*r and b < .35*r)


def es_rosa(luz):
    """Piel rosa (Buu, Tapion), no humana. En las 841 fuentes de Heroes las pieles rosas dan <= .26 y las humanas >= .56."""
    r, g, b = luz
    return bool(g-b < .4*(r-g))


def perfil_hd(src, nat):
    """Transferir escalones (no el color de piel del donante) en el espacio del PS.

    Un blanco de Heroes significa que el color lo pone la rampa. En cambio
    una base con color ya lleva su tinte: restarle 230 mata incluso los tonos
    medios si el juego muestrea la primera fila. Limitar tambien esa fila.
    """
    original = src[0, :, :3].astype(float) / 255
    row = nat[0, :, :3].astype(float) / 255
    # Las rampas casi negras con reflejo en el extremo derecho son especiales
    # (pelo negro, metal). Conservar su negro, no aclarar todo el pelo.
    if original[32].max() < .08 or np.ptp(original, axis=0).max() < .05:
        return original
    # Del nativo interesa solo el factor de luz, relativo al tramo iluminado.
    light = 1 - row.mean(1)
    factor = light / max(light.max(), 1.e-6)
    if np.ptp(factor) < .05:
        return original
    # Color cromatico de la luz y sombra del EMD; mantener el contraste de
    # canales (p.ej. piel calida) sin volver a multiplicar la luminancia.
    # Los ultimos texeles son destello, no el tono del material iluminado.
    lit = original[50:55].mean(0)
    nativo = 1 - row[-1]
    if (lit[0] > lit[1] > lit[2] and nativo[0] > nativo[1] > nativo[2]
            and abs(nativo-lit).max() < .15 and nativo[0] > .8
            and not es_dorado(original) and es_rosa(lit) == es_rosa(nativo)):
        # Piel equivalente: usar incluso los tres canales de la curva HD.
        return 1 - row
    if np.ptp(lit) < .05:
        # En las telas neutras no volver a restar el gris del tramo de luz.
        lit = original[-4:].mean(0)
    shade = original[20:32].mean(0)
    tint = shade - lit * (shade.mean() / max(lit.mean(), .01))
    mix = (1 - factor) / np.ptp(factor)
    return np.clip(factor[:, None]*lit + mix[:, None]*tint, .35*lit, 1)


def paleta_reflejo(img):
    """Muestras RGB del mapa corporal, ordenadas por luz, sin mezclar canales."""
    rgb = img[..., :3].reshape(-1, 3).astype(float)
    y = rgb @ [.2126, .7152, .0722]
    # En el reflejo de Eis el azul queda en sombra, el verde en los medios
    # y el cian claro ocupa mas de un tercio del mapa.
    indices = np.rint((len(y)-1)*np.array([.1, .5, .8])).astype(int)
    muestras = rgb[np.argsort(y, kind='stable')[indices]]
    return tuple(tuple(map(int, c)) for c in muestras)


def tres_tonos(paleta, nat):
    """Tres RGB de Heroes en bytes: matiz por zona y salto absoluto de luz HD."""
    rgb = np.asarray(paleta, float) / 255.
    y = rgb @ [.2126, .7152, .0722]
    resta = nat[0, [8, 32, 54], :3].mean(axis=1) / 255.
    perdida = np.clip(resta - resta[-1], 0., .55*y[-1])
    niveles = rgb * ((y[-1] - perdida) / np.maximum(y, 1.e-6))[:, None]
    # El destello aclara la luz pero no debe volver gris todo el relleno.
    # Comparar el croma de ambos a igual luminancia. Dejar parte del
    # brillo del mapa: igualarlos por completo sobresaturaba la luz de Eis.
    croma_medio, croma_luz = np.ptp(rgb[1:], axis=1) / np.maximum(y[1:], 1.e-6)
    if 0 < croma_luz < croma_medio:
        niveles[2] = croma(niveles[2], .5*(1. + croma_medio / croma_luz))
    # En estos cuerpos casi monocromos, con el primer corte en 16 solo
    # ~1% de la superficie llega a sombra. Ajustar en bloques BC2 completos.
    return np.repeat(niveles.clip(0., 1.), (28, 20, 16), axis=0)


def reducir(img, w, h):
    """Promediar luz lineal, no bytes sRGB. Alfa es un indice, se recalcula."""
    from PIL import Image
    out = np.empty((h, w, 4), np.uint8)
    x = img[..., :3].astype(np.float32)/255
    x = np.where(x <= .04045, x/12.92, ((x+.055)/1.055)**2.4)
    for k in range(3):
        plane = Image.fromarray(x[..., k]).resize((w, h), Image.Resampling.BOX)
        v = np.asarray(plane)
        srgb = np.where(v <= .0031308, v*12.92, 1.055*v**(1/2.4)-.055)
        out[..., k] = np.rint(srgb*255)
    out[..., 3] = Image.fromarray(img[..., 3]).resize((w, h), Image.Resampling.BOX)
    return out


def selector(model, side):
    """Lector independiente de listas #AWO: indice de selector -> numero Lxx."""
    b = model.bone('L00_'+side+'HAND')
    if b is None:
        return []
    data = model.data
    def word(o):
        return struct.unpack_from('>I', data, 64+o)[0]
    base = word(word(0x14) + 32*b + 4)
    numbers = {0: 0}
    for label, k in model.variants().items():
        m = re.search(r'_L(\d\d)_'+side+'HAND$', label)
        if m:
            numbers[k] = int(m[1])
    return [numbers.get(word(base+16*i), -1) for i in range(word(0x20))]


def validar_pesos(src, side):
    """Comprobar el origen antes de descartar las influencias de dedos en HD."""
    huesos = set()
    error = 0.
    for s in src['parts'].get(side+'_hand', []):
        w = s.weights
        usados = np.unique(s.bones[w > 0])
        error = max(error, float(abs(w.sum(1)-1).max()))
        if (not np.isfinite(w).all() or w.min() < -.001 or error > .002 or
                np.any(usados < 0) or np.any(usados >= len(s.bone_names))):
            raise ValueError('Pesos de mano invalidos: '+side)
        huesos.update(s.bone_names[i] for i in usados)
    if huesos.difference(src['esk'].index):
        raise ValueError('Hueso de mano ausente: '+side)
    return dict(influencias=len(huesos), error_peso=error)


def _escala_esqueleto(rig):
    """Escala global de la esk de Heroes frente a la plantilla HD (1.0 si coinciden).

    La esk puede venir exportada en otra unidad (CLX mide ~10x la plantilla); la
    proporcion de la mano solo es comparable tras dividir por esta escala.
    """
    tpl = rig.tpl
    a, b = tpl.bone('HEAD'), tpl.bone('WAIST')
    if a is None or b is None:
        return 1.0
    Wt = tpl.world()
    ds = float(np.linalg.norm(rig.W[a][:3, 3] - rig.W[b][:3, 3]))
    dt = float(np.linalg.norm(Wt[a][:3, 3] - Wt[b][:3, 3]))
    return ds / dt if dt > 1e-9 else 1.0


def manos_hd(src, rig, template):
    """Una mano completa por variante, en el marco local de su muneca.

    Escala uniforme comun a TODAS las posturas, medida con la mano plana L02.
    Conservar la tinta y las UV de la pieza de serie. El tono se convierte
    por ganancia de canales, sin retocar la textura ni generar trazos.
    """
    import model_render as mr
    hd = mr.Model(str(template))
    hands, tablas, info, atlas = {}, {}, {}, {}
    for side in 'LR':
        ss = src['parts'].get(side+'_hand')
        if not ss:
            continue
        stats = info[side] = validar_pesos(src, side)
        bone = hd.bone('L00_'+side+'HAND')
        numeros = selector(hd, side)
        if not {0, 1, 2}.issubset(numeros) or -1 in numeros:
            return None, {}, info
        tablas[bone] = numeros
        main = max(ss, key=lambda s: len(s.tris))
        if len(main.texdefs) < 2:
            return None, {}, info
        base = src['emb'][main.texdefs[0]][1]
        target = np.percentile(mr._sample(base, *main.uv[main.tris].mean(1).T)[:, :3], 75, axis=0)
        # Todos los draws de la mano; los accesorios grandes aparte (p.ej.
        # TRX L22) pertenecen al nodo movil de Heroes, nunca se duplican.
        mano = (hd.vbone[hd.tris] == bone).all(1)
        indices = np.bincount(hd.tri_mat[mano])
        principal = hd.mats[indices.argmax()]['tex']
        if principal >= len(hd.tex):
            return None, {}, info
        tri = hd.tris[mano & (hd.tri_mat == indices.argmax())]
        tex = hd.tex[principal]
        ref = np.percentile(mr._sample(tex, *hd.uv[tri].mean(1).T)[:, :3], 75, axis=0)
        key = (principal, main.texdefs[0])
        if key not in atlas:
            rgb = tex.copy()
            rgb[..., :3] *= target / np.maximum(ref, .01)
            rgb[..., 3] = 0
            atlas[key] = len(src['emb'])
            src['emb'].append(('mano HD %d' % principal, np.clip(np.rint(rgb), 0, 255).astype('uint8'), b''))
        all_poses = hands[side] = {}
        for num in sorted(set(numeros)):
            label = hd.labels[bone].replace('L00_', 'L%02d_' % num, 1)
            m = mr.Model(hd.data, awg=hd.variants()[label]) if num else hd
            keep = np.ones(len(m.tris), bool) if num else mano
            parts = all_poses[num] = []
            for mi in np.unique(m.tri_mat[keep]):
                mat = m.mats[mi]
                tt = m.tris[keep & (m.tri_mat == mi)]
                ids, remap = np.unique(tt.ravel(), return_inverse=True)
                p = m.pos[ids]
                q = SimpleNamespace(name='HD_'+label, pos=p, uv=m.uv[ids], nrm=m.nrm[ids],
                                    tris=remap.reshape(-1, 3), texdefs=[atlas[key], *main.texdefs[1:]])
                if mat['tex'] != principal:
                    if np.ptp(p, axis=0).max() > 2*np.ptp(hd.pos[tri.ravel()], axis=0).max():
                        continue
                    q.tpl_tex, q.tpl_ramp = mat['tex'], mat['shader']
                parts.append(q)
            if not parts:
                return None, {}, info
        W = rig.W[bone]
        local = (np.concatenate([s.pos for s in ss])-W[:3, 3]) @ W[:3, :3]
        flat = np.concatenate([s.pos for s in all_poses[2]])
        # La abertura del puno no debe cambiar la union con la manga.
        scale = np.ptp(local[:, 0]) / max(np.ptp(flat[:, 0]), 1.e-6)
        # El limite compara la PROPORCION mano/esqueleto: la esk de Heroes puede
        # traer otra escala global (CLX ~10x) y las unidades no son comparables.
        k = _escala_esqueleto(rig)
        if not .25 < scale / k < 4:
            raise ValueError('Talla de mano HD incompatible: '+side)
        for parts in all_poses.values():
            for s in parts:
                s.pos = scale*s.pos @ W[:3, :3].T + W[:3, 3]
                s.nrm = s.nrm @ W[:3, :3].T
        stats.update(plantilla=hd.labels[bone], escala=float(scale), escala_relativa=float(scale/k),
                     variantes=sorted(all_poses))
    return hands, tablas, info


def mano(m, side, num=0):
    """Pieza aislada segun la tabla del fichero, incluido el caso L01 -> L00."""
    from copy import copy
    import model_render as mr
    table = selector(m, side)
    b = m.bone('L00_'+side+'HAND')
    if b is None or len(table) <= num or table[num] < 0:
        raise ValueError('Selector de mano invalido: '+side)
    if table[num]:
        lab = m.labels[b].replace('L00_', 'L%02d_' % table[num], 1)
        q = mr.Model(m.data, awg=m.variants()[lab])
    else:
        q = copy(m)
        keep = (q.vbone[q.tris] == b).all(1)
        q.tris, q.tri_mat = q.tris[keep], q.tri_mat[keep]
    if not len(q.tris):
        raise ValueError('Mano vacia: '+side)
    q.posed = lambda pose=None: (q.pos, q.nrm)
    return q


def manos_medir(m):
    out = {}
    for side in 'LR':
        table = selector(m, side)
        r = out[side] = dict(lista=table, variantes=len(set(table)))
        for num in (0, 1, 2):
            q = mano(m, side, num)
            a, b, c = q.pos[q.tris].transpose(1, 0, 2)
            area = np.cross(b-a, c-a)
            normal = q.nrm[q.tris].mean(1)
            n = np.linalg.norm(area, axis=1)
            inv = (area*normal).sum(1) < 0
            xyz = q.pos[np.unique(q.tris)]
            # La palma mira hacia -Y en T. Medir tambien la longitud de las
            # normales: con cero el producto escalar no detectaria una inversion.
            normals = q.nrm[np.unique(q.tris)]
            r[str(num)] = dict(talla=np.ptp(xyz, axis=0).tolist(), triangulos=len(a),
                               sin_normal=float((np.linalg.norm(normals, axis=1) < .8).mean()),
                               opuestas=float(n[inv].sum()/max(n.sum(), 1.e-9)))
        r['cierre'] = 1 - r['1']['talla'][0] / max(r['2']['talla'][0], 1.e-9)
    return out


def _costuras(m, pos, norm):
    """Costuras UV geometricas y numero con salto de normal, excluyendo pliegues."""
    groups = {}
    for i in np.unique(m.tris):
        if np.linalg.norm(norm[i]) > .8:
            groups.setdefault(tuple(np.round(pos[i], 3)), []).append(i)
    count = saltos = 0
    for ids in groups.values():
        if len(ids) > 1 and np.ptp(m.uv[ids], axis=0).max() > .001:
            count += 1
            dot = (norm[ids] @ norm[ids].T).min()
            saltos += int(np.cos(np.pi/6) <= dot < np.cos(np.pi/36))
    return dict(uv=count, saltos_5_30=saltos)


def _texturas(m):
    import sdbh_model as sm
    off, size = next((o, n) for o, n, *_ in sm.amb_kids(m.data) if m.data[o:o+4] == b'#AZT')
    entries = sm._azt_entries(m.data[off:off+size])
    return [dict(id=i, ancho=w, alto=h, niveles=max(1, struct.unpack_from('<I', raw, 28)[0]))
            for i in sorted({mat['tex'] for mat in m.mats if mat['tex'] < len(entries)})
            for w, h, _, raw in [entries[i]]]


def _saturacion(rgb):
    return float((np.ptp(rgb, axis=1)/np.maximum(rgb.max(1), 1.e-6)).mean())


def giros_sin_tramo(clip):
    """El visor prolonga una clave; en combate se pierde la rama animada.
    No confundir un giro de una clave con una pista ausente (pose de bind).
    """
    _, _, nf, pistas = clip
    if nf < 2 or not pistas:
        return []
    return sorted(h for h, (rot, _) in pistas.items()
                  if rot and struct.unpack_from('>I', rot, 8)[0] < 2)


def _ancho_tinta(frame, cov):
    """Ancho observado en cortes horizontales y verticales, en pixeles.

    Medir el trazo conectado a la silueta desde fuera, no el radio que
    ordenamos al visor. Excluir perfiles sin relleno visible (pelo negro).
    """
    oscuro = (frame[..., 3] >= 128) & (frame[..., :3].max(2) <= 32)
    medidas = []
    for mask, tinta in ((cov, oscuro), (cov.T, oscuro.T)):
        for sentido in (1, -1):
            m, t = mask[:, ::sentido], tinta[:, ::sentido]
            y, x = np.where(m[:, 1:] & ~m[:, :-1])
            offsets = np.arange(-3, 10)
            idx = (x[:, None] + 1 + offsets).clip(0, t.shape[1]-1)
            sample = t[y[:, None], idx]
            antes = np.cumprod(sample[:, 2::-1], 1).sum(1)
            dentro = np.cumprod(sample[:, 3:], 1).sum(1)
            valido = (dentro < 10) & m[y, (x + 1 + dentro).clip(max=m.shape[1]-1)]
            medidas.extend((antes + dentro)[valido])
    if not medidas:
        raise ValueError('Sin contorno medible')
    return float(np.median(medidas))


def medir(m):
    """AWG0: muestreo en centroides, mas silueta y brillo en pantalla normalizada.
    Indicadores de gamma y de grupos de pelo/pestanas, no etiquetas del EMD.
    """
    import model_render as mr
    p, norm = m.posed()
    tri = m.tris
    xyz = p[tri]
    a, b, c = xyz.transpose(1, 0, 2)
    area = np.linalg.norm(np.cross(b-a, c-a), axis=1)
    base = np.zeros((len(a), 4))
    uv = m.uv[tri].mean(1)
    dens = np.zeros(len(a))
    lit = np.zeros(len(a), bool)
    steps, edge, cuts = [], [], []
    for mi in np.unique(m.tri_mat):
        mat = m.mats[mi]
        mask = m.tri_mat == mi
        if mat['tex'] >= len(m.tex):
            continue
        img = m.tex[mat['tex']]
        base[mask] = mr._sample(img, *uv[mask].T)
        t = m.uv[tri[mask]] * img.shape[1::-1]
        ab, ac = t[:, 1]-t[:, 0], t[:, 2]-t[:, 0]
        dens[mask] = abs(ab[:, 0]*ac[:, 1]-ab[:, 1]*ac[:, 0]) / np.maximum(area[mask], 1.e-8)
        if mat['shader'] >= len(m.tex) or mat['env']:
            continue
        lit[mask] = True
        ramp = m.tex[mat['shader']]
        bands = np.rint(base[mask, 3]*15).astype(int)
        for band, count in zip(*np.unique(bands, return_counts=True)):
            if band >= 15:
                continue
            row = ramp[0, :, :3]*255   # el juego solo lee la fila 0
            dif = abs(np.diff(row, axis=0)).max(1)
            if dif.sum() < 12:
                continue
            steps.extend([1+int((dif >= 5).sum())]*count)
            edge.extend([dif.max()/dif.sum()]*count)
            cuts.extend([int(dif.argmax()+1)]*count)
    if not steps or not lit.any():
        raise ValueError('Sin rampa de luz medible')
    rgb = base[:, :3]
    w = np.full(len(a), 1/3)
    test = np.zeros_like(p)
    test[:, 2] = 1
    def shade(z):
        return mr._shade(m, tri, m.tri_mat, np.arange(len(a)), w, w, test, [np.sqrt(1-z*z), 0, z])
    dark, bright = shade(-.75), shade(.75)
    # Potencia equivalente en los medios: log(luz) ~ gamma * log(base).
    # Incluye el tinte de la rampa. Un DDS BC2 no declara gamma del monitor.
    mid = lit[:, None] & (rgb > .15) & (rgb < .85) & (bright > .01)
    gamma = float(np.median(np.log(bright[mid])/np.log(rgb[mid]))) if mid.any() else None
    cara = np.array(['FACE' in label for label in m.labels])[m.vbone[tri]].all(1)
    cabello = np.array(['HAIR' in label or label.endswith('_HEAD') for label in m.labels])[m.vbone[tri]].all(1)
    piel = cara & lit
    zona = 'cara'
    if not piel.any():  # Dragones: matcap, no hay piel difusa en el rostro.
        piel = cara
        zona = 'cara incl. reflejo'
    def color(x):
        return np.rint(np.median(x[piel], axis=0)*255).astype(int).tolist() if piel.any() else None
    def alfa(sel):
        return np.bincount(np.rint(base[sel, 3]*15).astype(int), minlength=16).tolist()
    normales = norm[tri]
    facet = (np.ptp(normales, axis=1).max(1) < .001)
    values = dict(escalones=float(np.median(steps)), corte=float(np.median(cuts)), dureza=float(np.median(edge)),
                  saturacion=_saturacion(rgb[lit]), saturacion_luz=_saturacion(bright[lit]), gamma_medios=gamma,
                  piel_luz=color(bright), piel_sombra=color(dark), zona_piel=zona, facetas=float(facet[lit].mean()),
                  negro_sombra=float((dark[lit].max(1) < .05).mean()), costuras=_costuras(m, p, norm),
                  texturas=_texturas(m), texeles_ud=float(np.sqrt(np.median(dens[lit]))),
                  alfa=dict(cara=alfa(cara), tinta_cara=alfa(cara & (rgb.max(1)<.25)),
                            cabeza_pelo=alfa(cabello), sin_luz=alfa(~lit)), manos=manos_medir(m))
    # Primera pasada de model_render: silueta y saltos de z antes del antialias.
    view = mr.rot_y(-15)
    p, n = m.posed(m.arms_down())
    p, n = p @ view.T, n @ view.T
    pts = p[np.unique(tri)]
    p -= (pts.min(0)+pts.max(0))/2
    size = 768
    k = .94*size / np.ptp(pts, axis=0)[:2].max()
    op = np.array([not x['blend'] for x in m.mats])[m.tri_mat]
    # El bit de mezcla, la proyeccion por normal y el alfa que anula la
    # rampa son tres cosas diferentes. No contar las cejas B4 como piel.
    env = np.array([x['env'] for x in m.mats])[m.tri_mat]
    values.update(mezcla_pct=float(100*(~op).mean()), reflejo_pct=float(100*env.mean()),
                  difuso_sin_sombra_pct=float(100*(base[lit, 3] > .95).mean()))
    z, t, u, v = mr._raster(tri[op], p[:, 0]*k+size/2, size/2-p[:, 1]*k, p[:, 2], size, size)
    cov = t >= 0
    ids = np.flatnonzero(op)[t[cov]]
    weights = np.stack((u[cov], v[cov], 1-u[cov]-v[cov]), axis=1)
    nn = (n[tri[ids]]*weights[..., None]).sum(1)
    length = np.linalg.norm(nn, axis=1)
    grazing = np.where(length > .01, 1-abs(nn[:, 2])/np.maximum(length, .01), 0.)
    rim = .5*grazing**2 + (grazing**6 >= .5)
    col = mr._shade(m, tri, m.tri_mat, ids, u[cov], v[cov], n, [-.45, .55, .7])
    values.update(rim_unidad=float(rim.mean()), brillo=float(col.mean()*255),
                  saturacion_visible=_saturacion(col),  # incluye reflejos y ropa multicolor
                  altas_luces=float((col.min(1) > .95).mean()))
    zz = np.where(cov, z, -1.e9)
    contour = np.zeros_like(cov)
    for y, x in ((0, 1), (0, -1), (1, 0), (-1, 0)):
        contour |= cov & (zz-mr._shift(zz, y, x, np.inf) > .02*np.ptp(p[:, 2]))
    line = mr._dilate(contour, 1)
    # Medir solo el borde exterior. La dilatacion de todas las discontinuidades
    # interiores cuenta varias veces las intersecciones y sesga la anchura.
    exterior = mr._dilate(cov, 1) & ~cov
    values.update(tinta_pct=float(100*line.sum()/cov.sum()),
                  alfa_borde=alfa(np.isin(np.arange(len(tri)), ids[contour[cov]])))
    # Tinta interior: valles estrechos entre dos zonas de color (excluye
    # silueta y campos negros). Misma escala y distancia en los tres renders.
    y = np.zeros_like(z)
    y[cov] = col @ [.2126, .7152, .0722]
    inner = cov & ~line
    ink = np.zeros_like(cov)
    for dy, dx in ((0, 5), (5, 0)):
        hi = np.minimum(mr._shift(y, dy, dx, 0), mr._shift(y, -dy, -dx, 0))
        ink |= (y < hi*.52) & (hi-y > .13)
    values['tinta_interior_pct'] = float(100*(ink & inner).sum()/max(1, inner.sum()))
    # Leer RGB y anchura efectiva en la imagen de diagnostico a 768 px.
    center = (pts.min(0)+pts.max(0))/2 @ view
    frame = mr.render(m, (size, size), view, center, k, pose=m.arms_down(), outline=2, ss=1)
    values['contorno_px'] = _ancho_tinta(frame, cov)
    values['contorno_rgb'] = np.median(frame[exterior, :3], axis=0).astype(int).tolist()
    return values


def avisos(actual, ref):
    mal = []
    if (abs(actual['escalones']-ref['escalones']) > 2 or
            actual['dureza'] < ref['dureza']*.55):
        mal.append('rampa')
    # Los dos extremos del trazo se redondean al pixel. El error combinado
    # puede ser un pixel incluso con identico radio en dos siluetas distintas.
    if (abs(actual['contorno_px']-ref['contorno_px']) > 1 or
            max(abs(a-b) for a, b in zip(actual['contorno_rgb'], ref['contorno_rgb'])) > 12):
        mal.append('contorno')
    if abs(actual['saturacion_luz']-ref['saturacion_luz']) > .3:
        mal.append('saturacion')
    # Admitir una lente pequeña y el blanco del ojo. F5 es para detalles,
    # no para sustituir el difuso completo por una imagen de entorno.
    for clave, limite, aviso in [('mezcla_pct', 5, 'mezcla en el cuerpo'),
                                  ('reflejo_pct', 50, 'reflejo corporal'),
                                  ('difuso_sin_sombra_pct', 5, 'alfa sin sombra')]:
        if actual[clave] > max(limite, ref[clave]+2):
            mal.append(aviso)
    for side in 'LR':
        a, b = actual['manos'][side], ref['manos'][side]
        if (a['lista'][:len(b['lista'])] != b['lista'] or abs(a['cierre']-b['cierre']) > .08 or
                any(a[k]['opuestas'] > b[k]['opuestas']+.02 or
                    a[k]['sin_normal'] > b[k]['sin_normal']+.02 for k in ('0', '1', '2'))):
            mal.append('mano '+side)
    return mal
