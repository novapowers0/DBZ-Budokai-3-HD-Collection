"""CAC100 v1. Un solo camino de receta a #AMB, para HMV y para combate."""
from functools import lru_cache
from hashlib import sha256
import json
from pathlib import Path
import struct
from time import perf_counter

import numpy as np
import limites
import roster_build as rb
from awg_vertex_buffer import AwgVertexBuffer, set32 as put, be32 as u
from b3_gateway import DRAW, MAT, DrawTable, WINDOW_BUDGET
from cac100_geometria import Modelo, exigir, revisar

RANURAS = set('pelo cabeza orejas torso brazos manos piernas pies cola accesorio_cabeza '
              'accesorio_cuerpo capa aura rasgos'.split())
OPCIONALES = set('orejas cola accesorio_cabeza accesorio_cuerpo capa aura rasgos'.split())
ZONAS = set('piel pelo ojos prenda1 prenda2 prenda3 accesorio'.split())
SSJ = ('ssj', 'ssj2', 'ssj3')
# Índices de la cápsula, no del AMB. Las apariencias iguales pueden compartir FID.
INDICES = {0:'kaioken ssj ssj2 ssj3 ssj4', 2:'potencial', 3:'ssj ssj2', 4:'ssj ssj2 mistico',
           6:'ssj',7:'ssj ssj2 ssj4',8:'ssj super_trunks',9:'ssj',10:'potencial',11:'nail kami',
           14:'potencia',27:'segunda tercera final pleno meca',33:'segunda perfecto super_perfecto',
           35:'piccolo gotenks gohan',37:'poder',38:'final metal',40:'legendario'}


def indice(cuerpo,traje,nombre,fid,opciones):
    claves = INDICES.get(cuerpo,'').split()
    i = claves.index(nombre)+1 if nombre in claves else opciones.get('indice')
    exigir(type(i) is int and 1 <= i <= len(claves) and i == opciones.get('indice',i),
           f'{nombre}: sin índice de transformación en el cuerpo {cuerpo}')
    exigir(nombre == claves[i-1] or claves[i-1] not in SSJ, 'falta identificar la forma SSJ')
    cid, modelo = rb.IDS[cuerpo]['form_models'][i]
    fila = rb.IDS.get(cid) or rb.DB['form_ids'][str(cid)]
    n = fila.get('models_per_costume',1)
    fids = fila['models']
    elegido = fids[min(traje,len(fids)//n-1)*n+modelo]
    exigir(fid == elegido and not (cuerpo == 0 and traje == 3), f'{nombre}: FID ajeno a la forma')
    return i


def leer(path):
    def unicas(items):
        obj = dict(items)
        exigir(len(obj) == len(items), 'clave duplicada en JSON')
        return obj
    doc = json.loads(Path(path).read_text('utf-8-sig'), object_pairs_hook=unicas)
    exigir(isinstance(doc, dict) and type(doc.get('version')) is int and doc['version'] == 1,
           'se necesita CAC100 v1')
    return doc


def natural(n):
    exigir(type(n) is int and n >= 0, f'índice inválido: {n!r}')
    return n


def indices(ids, tope):
    exigir(isinstance(ids, list) and all(natural(i) < tope for i in ids)
           and len(ids) == len(set(ids)), 'índices repetidos o fuera de rango')
    return ids


def formas(rec):
    exigir(rec.get('version') == 1 and isinstance(rec['id'], str) and rec['id'], 'receta sin id o versión')
    exigir(type(rec['raza']) in (int, str), 'raza desconocida')
    cuerpo, traje = natural(rec['cuerpo']), natural(rec['traje'])
    extras = rec.get('formas', {})
    exigir(isinstance(extras, dict) and 'base' not in extras and len(extras) < 8, 'formas inválidas')
    roster = rb.IDS.get(cuerpo, {})
    n = roster.get('models_per_costume') or 1
    fids = roster.get('models', [])[traje*n:(traje+1)*n]
    exigir(fids and fids[0] == natural(rec['fid']), 'FID ajeno al cuerpo/traje base')
    for nombre, obj in [('base',rec), *extras.items()]:
        fid = natural(obj['fid'])
        if nombre != 'base':
            indice(cuerpo,traje,nombre,fid,obj)
        piezas = obj.get('piezas', rec['piezas'])
        exigir(isinstance(piezas, list), 'lista de piezas inválida')
        yield nombre, fid, piezas


def plan(rec, nombre, fid, piezas, catalogo):
    ocupadas, retirados, ids, usados = set(), set(), set(), set()
    for ref in piezas:
        p = catalogo[ref] if isinstance(ref,str) else ref
        clave, r = p['id'], p['ranura']
        exigir(isinstance(clave,str) and clave and clave not in ids, 'id repetido o vacío')
        ids.add(clave)
        slots = set(p['sustituye'])
        exigir(isinstance(p['sustituye'],list) and r in slots and len(slots) == len(p['sustituye'])
               and (slots <= RANURAS or slots == {'modelo'}), f'{clave}: ranura inválida')
        if r == 'modelo':
            exigir(not p.get('draws'), 'modelo completo con corte parcial')
            slots = RANURAS
        else:
            origen = p['fid'] if p['fuente']=='b3' else p['archivo']
            draws = {(p['fuente'],origen,i) for i in p['draws']}
            exigir(not usados & draws, f'{clave}: mismo dibujo en dos ranuras')
            usados.update(draws)
        exigir(not slots & ocupadas, f'{clave}: piezas superpuestas {sorted(slots & ocupadas)}')
        ocupadas.update(slots)
        permitidas = p.get('formas', ['base'])
        exigir(isinstance(permitidas,list) and nombre in permitidas, f'{clave}: falta variante {nombre}')
        if nombre in SSJ and slots & {'pelo','cabeza'}:
            rasgos = p.get('rasgos', {})
            exigir(('pelo' not in slots or rasgos.get('pelo') == 'dorado') and
                   ('cabeza' not in slots or (rasgos.get('ojos') == 'azules' and
                    (nombre != 'ssj3' or rasgos.get('cejas') is False))), f'{clave}: rasgos SSJ')
        exigir(rec['raza'] in p.get('razas',[rec['raza']]), f'{clave}: raza incompatible')
        destinos = [d for d in p['destinos'] if natural(d['fid']) == fid and
                    all(d.get(k, rec[k]) == rec[k] for k in ('cuerpo','traje')) and
                    rec['raza'] in d.get('razas', [rec['raza']])]
        exigir(len(destinos) == 1, f'{clave}: destino {fid} ambiguo o incompatible')
        fuera = destinos[0].get('retirar', [])
        exigir(r == 'modelo' or fuera or slots <= OPCIONALES, f'{clave}: no retira la base')
        exigir(not retirados.intersection(fuera), f'{clave}: dibujo retirado dos veces')
        retirados.update(fuera)
        yield p, fuera


def compatible(src, dst, ejes):
    # El orden de los ejes puede cambiar entre trajes. Conservar rama y bind.
    pendientes = set(ejes)
    mapa = {-1:-1}
    while pendientes:
        i = pendientes.pop()
        if i in mapa:
            continue
        label = src.labels[i]
        if i < len(dst.labels) and dst.labels[i] == label:
            j = i
        else:
            exigir(dst.labels.count(label) == 1, f'eje ausente o ambiguo {label}')
            j = dst.labels.index(label)
        exigir(np.allclose(src.world[i], dst.world[j], atol=1e-5, rtol=0), f'reposo incompatible {label}')
        mapa[i] = j
        pendientes.add(src.padre[i])
    exigir(all(mapa[src.padre[i]] == dst.padre[j] for i,j in mapa.items() if i>=0), 'ramas incompatibles')
    return mapa


def combinar(base, piezas, ampliar):
    """Una expansión en bloque. Las ventanas originales se copian sin variar ni un peso."""
    texturas = {base.textura(i):i for i in range(base.nt)}
    plantillas = {dds[:128]:i for dds,i in texturas.items()}
    nuevas, mats = [], []
    def material(m, n):
        off = m.t.mat_base+MAT*n
        reg = bytearray(m.amb[off:off+MAT])
        for campo in (48,52):
            tex = u(reg,campo)
            if tex == 0xffffffff:
                continue
            dds = m.textura(tex)
            if dds not in texturas:
                exigir(dds[:128] in plantillas, 'sin plantilla DDS compatible; aportar modelo entero')
                texturas[dds] = base.nt+len(nuevas)
                nuevas.append((plantillas[dds[:128]], dds))
            put(reg, campo, texturas[dds])
        if reg not in mats:
            mats.append(reg)
        return base.t.n_mat+mats.index(reg)

    vb, ib, draws = bytearray(), bytearray(), bytearray()
    retirados, cambios = set(), []
    raiz = [d for d in base.t.draws if d['group_bone'] == 0]
    exigir(raiz, 'sin grupo raíz')
    for p, fuera, m in piezas:
        ids = indices(p['draws'], len(m.t.draws))
        exigir(ids and all(i in m.tris and len(m.tris[i]) for i in ids), 'unidad vacía')
        indices(fuera, len(base.t.draws))
        exigir(all(i in base.tris for i in fuera), 'retirada de dibujo vacío')
        if m is base and set(ids) == set(fuera):
            continue
        exigir(all(i < len(raiz) for i in fuera), 'cambio de banco facial/manual requiere modelo')
        retirados.update(fuera)
        primero = len(raiz)+len(draws)//DRAW
        for i in ids:
            d = m.t.draws[i]
            exigir(d['group_bone'] == 0, 'dibujo fuera del grupo raíz; aportar modelo entero')
            a, n = d['A']
            b, count = d['B']
            start = base.v.n + len(vb)//44
            exigir(start+n <= (65535 if ampliar else WINDOW_BUDGET), 'tope de ventanas del modelo')
            seq = m.ib[b:b+(count+2 if d['prim'] == 5 else 3*count)]
            mapa = compatible(m,base,np.unique(m.ejes[seq]))
            bloque = bytearray(m.amb[m.v.vb0+44*a:m.v.vb0+44*(a+n)])
            for idx in np.unique(seq).tolist():
                if m.slot[idx]:
                    eje = mapa[m.pal[m.slot[idx]]]
                    exigir(eje in base.pal, 'eje sin entrada en TABLE')
                    bloque[(idx-a)*44+19] = base.pal.index(eje)
            reg = bytearray(m.amb[d['abs']:d['abs']+DRAW])
            struct.pack_into('>H', reg,36,material(m,d['material']))
            struct.pack_into('>4I',reg,56,start,n,base.v.n_ib+len(ib)//2,count)
            draws.extend(reg)
            vb.extend(bloque)
            ib.extend((seq.astype(int)-a+start).astype('>u2').tobytes())
        cambios.append((p['id'], list(range(primero,primero+len(ids))), fuera))
    if not cambios:
        return base, []
    # La misma ruta de ASTRA-12 crece AZT sólo si se necesita; sin reempaquetar DDS.
    exigir(not nuevas or ampliar, 'añadir DDS requiere dbz3_modelo_sin_limites')
    amb = limites.encajar(base.amb, texturas=nuevas, dbz3_modelo_sin_limites=ampliar)
    v = AwgVertexBuffer._parse(amb)
    t = DrawTable(v)
    for i in retirados:
        t.set_range(t.draws[i], 0,0,0,0)
    r = t.draws[0]['abs']
    tabla = v.data[r:r+len(raiz)*DRAW]+draws
    put(tabla, 0, len(tabla)//DRAW)
    materiales = v.data[t.mat_base:t.mat_base+t.n_mat*MAT]+b''.join(mats)
    exigir(t.n_mat+len(mats) <= 65536, 'sobran materiales')
    out = v.grow(v.n+len(vb)//44, v.n_ib+len(ib)//2, pre=len(tabla)+len(materiales))
    data,g = out.data,out.awg0
    arm = g+u(data,g+u(data,g+20)+52)
    put(data,arm+4,v.vb0-g)
    put(data,g+32,v.vb0+len(tabla)-g)
    put(data,g+36,t.n_mat+len(mats))
    data[v.vb0:out.vb0] = tabla+materiales
    data[out.vb0+44*v.n:out.ib_abs] = vb
    inicio = out.ib_abs+v.n_ib*2
    data[inicio:inicio+len(ib)] = ib
    final = Modelo(bytes(data))
    exigir(final.pal == base.pal and retirados.isdisjoint(final.tris), 'no se efectuó la sustitución')
    return final, cambios


class Motor:
    fuentes = None

    def __init__(self, afs, local=None, catalogo=(), *, sin_limites=False):
        self.nativo = lru_cache(maxsize=12)(lambda fid: Modelo(afs.entry(fid)))
        self.local = Path(local).resolve() if local else None
        self.ampliar = sin_limites is True
        self.catalogo = {p['id']:p for p in catalogo}
        self.importado = lru_cache(maxsize=8)(lambda contenido: Modelo(contenido))
        exigir(len(self.catalogo) == len(catalogo), 'id duplicado en catálogo')

    def fuente(self,p):
        if p['fuente'] == 'b3':
            m = self.nativo(natural(p['fid']))
        else:
            exigir(p['fuente'] in ('sdbh','bt3') and self.local, 'falta fuente o directorio --local')
            rel = Path(p['archivo'])
            path = (self.local/rel).resolve()
            exigir(not rel.anchor and '..' not in rel.parts and path.is_relative_to(self.local), 'ruta no local')
            exigir(path.stat().st_size <= 64 << 20, 'AMB excesivo')
            m = self.importado(path.read_bytes())
        if 'sha256' in p:
            exigir(sha256(m.amb).hexdigest() == p['sha256'], 'ha cambiado el AMB de origen')
        for zona, tex in p.get('zonas', {}).items():
            exigir(zona in ZONAS, f'zona inválida: {zona}')
            indices(tex, m.nt)
        return m

    @staticmethod
    def comprobar_modelo(base, modelo):
        exigir(len(modelo.labels) >= len(base.labels), 'faltan ejes del anfitrión')
        mapa = compatible(modelo,base,range(len(base.labels)))
        exigir(all(i==j for i,j in mapa.items()), 'modelo completo sin remapear')

    def montar(self, rec, variante):
        t0 = perf_counter()
        nombre, fid, refs = variante
        seleccion = list(plan(rec,nombre,fid,refs,self.catalogo))
        base = self.nativo(fid)
        origen = (rec if nombre == 'base' else rec['formas'][nombre]).get('origen_base',rec.get('origen_base'))
        anfitrion = base
        if origen is not None:
            # El cambio de base no concede permisos de mezcla. La unidad necesita
            # tanto el destino autorizado en plan() como su propio cuerpo importado.
            [(modelo,_)] = plan(rec,nombre,fid,[origen],self.catalogo)
            exigir(modelo['ranura']=='modelo' and modelo['fuente'] in ('sdbh','bt3') and modelo.get('sha256'),
                   'origen_base requiere un modelo local con huella')
            base = self.fuente(modelo)
            self.comprobar_modelo(anfitrion,base)
            for p,fuera in seleccion:
                exigir(p['ranura']!='modelo' and p['fuente']==modelo['fuente'] and p.get('sha256') and
                       p.get('requiere_base')==modelo['id'] and p.get('draws_modelo',p['draws'])==fuera,
                       'unidad ajena al cuerpo importado')
        else:
            exigir(not any('requiere_base' in p for p,_ in seleccion), 'falta el cuerpo importado de la unidad')
        piezas = [(p,q,self.fuente(p)) for p,q in seleccion]
        evidencia = {}
        if piezas and piezas[0][0]['ranura'] == 'modelo':
            p,_,final = piezas[0]
            self.comprobar_modelo(base,final)
            cambios = [(p['id'], list(final.tris), list(base.tris))]
            if p['fuente'] != 'b3' and self.fuentes is not None and nombre == 'base':
                # Sustitución íntegra: el esqueleto sigue siendo el del anfitrión,
                # pero el patrón de costuras es el de la prenda original entrante.
                # Nunca tomar el archivo de la propia receta como patrón.
                referencia, prueba = self.fuentes.reconstruir(rec, p, base, final)
                exigir(not any(prueba[k] for k in ('huecos','superpuestas','cortes')),
                       'la conversión ha introducido defectos')
                evidencia['fuente_verificada'] = prueba
                if referencia is not None:
                    evidencia['contra_b3'] = revisar(base,final,cambios)
                    base = referencia
                    cambios = [(p['id'],list(final.tris),list(base.tris))]
                else:
                    # Sesion ya comprobó el sello regional, el AMB completo y el anfitrión.
                    exigir(prueba.get('geometria_sha256') == sha256(final.amb).hexdigest(),
                           'revalidar el modelo importado')
                    base = final
        else:
            final,cambios = combinar(base,piezas,self.ampliar)
        exigir(self.ampliar or final.v.n <= WINDOW_BUDGET, 'requiere dbz3_modelo_sin_limites')
        t1 = perf_counter()
        geo = revisar(base,final,cambios)
        if origen is not None:
            # Además del encaje con la base, mantener íntegro el veto del banco B3.
            contra_b3 = revisar(anfitrion,final,[(modelo['id'],list(final.tris),list(anfitrion.tris))])
            for k in ('huecos','superpuestas','cortes'):
                geo[k] = max(geo[k],contra_b3[k])
            geo['origen_base'] = modelo['id']
        ok = not any(geo[k] for k in ('huecos','superpuestas','cortes'))
        return final.amb, dict(forma=nombre, fid=fid, piezas=[p['id'] for p,_ in seleccion],
                               sha256=sha256(final.amb).hexdigest(), ventanas=final.v.n,
                               montaje_ms=round((t1-t0)*1000,2), total_ms=round((perf_counter()-t0)*1000,2),
                               ok=ok, **geo, **evidencia)
