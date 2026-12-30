"""Puente entre el comprobador y vista_heroe. Nunca admite rutas en la ficha."""
from hashlib import sha256
import json
from pathlib import Path
import re
import os
import sys
import shutil

import unidades as u
from cac100_geometria import Modelo, exigir


def sello(rec, hashes, region):
    payload = json.dumps(['v1.2',region,rec,hashes], separators=(',',':'), sort_keys=True)
    return sha256(payload.encode()).hexdigest()


def seleccion(texto):
    exigir(isinstance(texto,str) and re.fullmatch(r'(?:[a-f0-9]{2}){1,4096}',texto), 'cac100 no válido')
    valor = json.loads(bytes.fromhex(texto).decode('utf-8'))
    exigir(isinstance(valor,dict) and set(valor) <= {'id','ajustes'} and
           isinstance(valor.get('ajustes',{}),dict) and re.fullmatch(r'[A-Za-z0-9_-]{1,96}', valor['id']),
           'selección CAC100 no válida')
    return valor


def activo(f):
    return bool(f.get('cac100')) and f.get('dbz3_cac100_piezas') == 1


def ruta_vista(v, afs, carpeta, cuerpo, digest, pulido):
    exigir(isinstance(digest,str) and re.fullmatch('[a-f0-9]{64}',digest), 'huella de modelo inválida')
    if not pulido:
        return carpeta/f'v3_{cuerpo}_{digest}.malla'
    import vista100
    import altura
    centro = Path(v.HERE).parent
    h = sha256(b'HMV1-cac100-v5')
    for fichero in (__file__, v.__file__, v.mr.__file__, vista100.__file__, altura.__file__,
                    centro/'studio'/'studio_core.py', v.rb.__file__, centro/'tactics_manifest.toml'):
        h.update(sha256(Path(fichero).read_bytes()).digest())
    bancos = set(v._bancos_anims(cuerpo))
    if cuerpo == 34:
        bancos.add(v.rb.IDS[cuerpo]['anm'][0])
    for fid in sorted(bancos):
        h.update(fid.to_bytes(4,'little'))
        h.update(sha256(afs.raw(fid)).digest())
    h.update(repr((v.np.__version__, sys.version_info[:3], list(v._clips_anims(cuerpo)))).encode())
    return carpeta/f'v5_{cuerpo}_{digest}_{h.hexdigest()[:24]}.malla'


def recuperar(cache, dst=None):
    # Leer una instantánea y copiar los mismos bytes que se han comprobado. Un
    # enlace duro dejaría que el lector alterase también la copia de referencia.
    try:
        marca = cache.with_suffix('.sha256').read_text('ascii')
        malla = cache.read_bytes()
        imagen = cache.with_suffix('.png').read_bytes()
        h = sha256(malla)
        h.update(imagen)
        if h.hexdigest() != marca or not malla.startswith(b'HMV1') or b'RMP1' not in malla:
            return False
        if dst is not None:
            dst.with_suffix('.png').write_bytes(imagen)
            dst.write_bytes(malla)
        return True
    except (OSError, UnicodeError):
        return False


def guardar_vista(v, origen, cache):
    # La firma se instala al final. Dos procesos no comparten temporales.
    cache.parent.mkdir(parents=True,exist_ok=True)
    with v.tempfile.TemporaryDirectory(dir=cache.parent) as trabajo:
        tmp = Path(trabajo)/'datos.malla'
        for ext in ('.malla','.png'):
            shutil.copyfile(origen.with_suffix(ext), tmp.with_suffix(ext))
        tmp.with_suffix('.sha256').write_text(huella(tmp,tmp.with_suffix('.png')),encoding='ascii')
        for ext in ('.malla','.png','.sha256'):
            tmp.with_suffix(ext).replace(cache.with_suffix(ext))


def precocinar(v,afs,rec,amb,carpeta,r):
    """Una sola copia local por AMB, banco de poses y revisión del formato."""
    carpeta.mkdir(parents=True,exist_ok=True)
    cache = ruta_vista(v,afs,carpeta,rec['cuerpo'],r['sha256'],r.get('pulido'))
    if r['forma']=='base':
        icono(v,afs,rec['cuerpo'],amb,carpeta)
    if recuperar(cache):
        return
    m = v.mr.Model(amb)
    f = dict(cac100='precocinar',dbz3_cac100_piezas=1,dbz3_cac100_pulido=int(r.get('pulido',False)))
    with v.tempfile.TemporaryDirectory(dir=carpeta) as trabajo:
        dst = Path(trabajo)/'vista.malla'
        v.exportar_malla(m,v.pose_de(m),str(dst),afs,rec['cuerpo'],ficha=f)
        blob = dst.read_bytes()
        exigir(blob.startswith(b'HMV1') and b'RMP1' in blob, 'malla sin rampa')
        v.tira(m,192,1,pitch=0).save(dst.with_suffix('.png'))
        guardar_vista(v,dst,cache)


def icono(v,afs,cuerpo,amb,carpeta):
    # Mismo select_images de roster_build; no abrir un segundo Python ni leer dos
    # retratos que --solo icono descarta. El nombre se compone al confirmar.
    fichero = carpeta/f'icono_{cuerpo}_{sha256(amb).hexdigest()}.png'
    if not fichero.exists():
        ic,_,_ = v.rb.select_images(dict(donante=cuerpo),str(carpeta/'_sin_ui'),amb,(0,0),
                                     want=('icono',),fetch=afs.entry)
        with v.tempfile.NamedTemporaryFile(dir=carpeta,delete=False) as tmp:
            v.Image.fromarray(ic).save(tmp,format='PNG')
        os.replace(tmp.name,fichero)
    return fichero


def cara(v,afs,mod,ficha,amb,nombre,juego):
    region = Path(afs.path).parent.name.lower()
    carpeta = Path(juego)/'mods_cache'/'cac100'/region/'vistas'
    carpeta.mkdir(parents=True,exist_ok=True)
    out = Path(mod)/'ui'/'_vista'
    out.mkdir(parents=True,exist_ok=True)
    with v.Image.open(icono(v,afs,ficha['cuerpo'],amb,carpeta)) as img:
        imagenes = {'rotulo':v.rb.make_name(nombre,48,504),'icono':img.convert('RGBA')}
        for clave,imagen in imagenes.items():
            t = out/(clave+'.tmp')
            imagen.save(t,format='PNG')
            t.replace(out/(clave+'.png'))
            v.rb.write_rgba(str(t),v.np.asarray(imagen))
            t.replace(out/(clave+'.rgba'))


def huella(dst,png):
    h = sha256(dst.read_bytes())
    h.update(png.read_bytes())
    return h.hexdigest()


def indices_forma(rec, donante):
    from vista_heroe import SSJ_FORMAS
    variantes = iter(u.formas(rec))
    formas = {0:next(variantes)}
    for var in variantes:
        nombre, fid, _ = var
        if donante == rec['cuerpo']:
            i = u.indice(donante,rec['traje'],nombre,fid,rec['formas'][nombre])
        elif nombre in u.SSJ:
            niveles = SSJ_FORMAS.get(donante, ())
            k = u.SSJ.index(nombre)+1
            exigir(k < len(niveles), f'{nombre}: donante sin esa transformación')
            i = niveles[k]
        else:
            raise ValueError(f'{nombre}: el estilo {donante} no tiene la línea del cuerpo')
        exigir(i not in formas and 1 <= i <= 7, 'transformación repetida o no jugable')
        formas[i] = var
    return dict(sorted(formas.items()))


class Sesion:
    def __init__(self,juego,afs,ficha):
        self.f = ficha
        self.datos = seleccion(ficha['cac100'])
        region = Path(afs.path).parent.name.lower()
        exigir(region in ('us','eu'), 'región de AFS desconocida')
        local = Path(juego)/'mods_cache'/'cac100'/region
        self.vistas = local/'vistas'
        path = local/'recetas'/(self.datos['id']+'.json')
        rec = self.rec = u.leer(path)
        exigir(rec['id']==self.datos['id'] and rec.get('aprobada') is True, 'receta sin aprobación visual')
        exigir((rec['cuerpo'],rec['traje']) == (ficha['cuerpo'],ficha['traje']), 'la receta cambió de cuerpo o traje')
        exigir(not any(re.fullmatch(r'forma[1-7]',k) for k in ficha), 'dos recetas para la misma forma')
        marca,lista = path.with_suffix('.ok').read_text('ascii').splitlines()
        self.hashes = json.loads(lista)
        exigir(marca == ficha.get('sello100') == sello(rec,self.hashes,region), 'volver a comprobar la receta')
        cat = local/'catalogo.json'
        motor = u.Motor
        if ficha.get('dbz3_cac100_pulido') == 1:
            if 'modelo_donante' in ficha and 'donante' not in ficha:
                self.f = ficha = dict(ficha,donante=ficha['modelo_donante'])
            tools = str(Path(__file__).resolve().parents[2]/'tools'/'cac3')
            if tools not in sys.path:
                sys.path.append(tools)
            from pulido100 import Motor, CotejoLocal
            motor = Motor
        self.motor = motor(afs,local,u.leer(cat)['piezas'] if cat.exists() else (),
                             sin_limites=ficha.get('dbz3_modelo_sin_limites')==1)
        self.afs = afs
        if motor is not u.Motor and '@origen1' in self.hashes:
            self.motor.fuentes = CotejoLocal(self.hashes)
        self.formas = indices_forma(rec,ficha.get('donante',rec['cuerpo']))
        if ficha.get('dbz3_cac100_pulido') == 1:
            exigir(ficha.get('modelo_eu',int(region=='eu')) == int(region=='eu'), 'región de la ficha incorrecta')
            exigir(ficha.get('modelo_donante',ficha.get('donante')) == ficha.get('donante'), 'estilo de la ficha incorrecto')
            exigir(all(re.fullmatch('[a-f0-9]{64}',self.hashes.get(var[0],'')) for var in self.formas.values()),
                   'sello de formas incompleto')
        self.cache = {}

    def _montaje(self,var):
        # La caché nunca da permiso para mezclar: validar primero la selección y
        # la procedencia. No cachear bases externas que requieren cotejo propio.
        nombre, fid, refs = var
        if (self.f.get('dbz3_cac100_pulido') != 1 or 'origen_base' in self.rec or
                'origen_base' in self.rec.get('formas',{}).get(nombre,{})):
            return self.motor.montar(self.rec,var)
        plan = list(u.plan(self.rec,nombre,fid,refs,self.motor.catalogo))
        if any(p['ranura']=='modelo' for p,_ in plan):
            return self.motor.montar(self.rec,var)
        h = sha256(b'cac100-montaje-1')
        h.update(self.f['sello100'].encode('ascii'))
        h.update(json.dumps([nombre,plan,self.motor.ampliar],sort_keys=True).encode())
        for n in sorted({fid}|{p['fid'] for p,_ in plan if p['fuente']=='b3'}):
            h.update(sha256(self.afs.raw(n)).digest())
        leidos = set()
        for p,_ in plan:
            if p['fuente']!='b3' and p['archivo'] not in leidos:
                h.update(sha256(self.motor.fuente(p).amb).digest())
                leidos.add(p['archivo'])
        archivo = self.vistas/('amb_'+h.hexdigest()+'.bin')
        esperado = self.hashes[nombre]
        try:
            if archivo.stat().st_size > 64 << 20:
                raise OSError('caché de montaje excesiva')
            amb = archivo.read_bytes()
            if sha256(amb).hexdigest()==esperado:
                n = u.AwgVertexBuffer._parse(amb).n
                return amb,dict(forma=nombre,fid=fid,piezas=[p['id'] for p,_ in plan],ok=True,
                                ventanas=n,sha256=esperado,montaje_cache=True,montaje_ms=0,total_ms=0)
        except OSError:
            pass
        amb,r = self.motor.montar(self.rec,var)
        if r['ok'] and r['sha256']==esperado:
            import tempfile
            try:
                archivo.parent.mkdir(parents=True,exist_ok=True)
                with tempfile.NamedTemporaryFile(dir=archivo.parent,delete=False) as tmp:
                    tmp.write(amb)
                os.replace(tmp.name,archivo)
            except OSError:
                r['cache_no_escrita'] = True
        return amb,r

    def montar(self, i):
        if i not in self.cache:
            exigir(i in self.formas, f'forma {i} no definida')
            var = self.formas[i]
            amb, r = self._montaje(var)
            exigir(r['ok'] and self.hashes.get(var[0])==r['sha256'], f'forma {i}: cambió la pieza o el montaje')
            if self.datos.get('ajustes') and any(self.f.get(k)==1 for k in ('dbz3_cac100_taller','dbz3_cac100_color')):
                tools = str(Path(__file__).resolve().parents[2]/'tools'/'cac3')
                if tools not in sys.path:
                    sys.path.append(tools)
                import taller100
                amb = taller100.aplicar(amb,var[1],self.f,self.f)
                r['ventanas'] = Modelo(amb).v.n
            r.update(modelo_b3_sha256=sha256(amb).hexdigest(),tope=65535 if self.motor.ampliar else u.WINDOW_BUDGET)
            exigir(r['ventanas'] <= r['tope'], 'taller supera el presupuesto')
            self.cache[i] = amb,r
        return self.cache[i]

    def combate(self, v, juego, slot, args, afs, mod):
        datos,r = self.montar(0)
        otras = [(self.montar(i)[0],i) for i in self.formas if i]
        r['montaje_formas'] = {i:self.cache[i][1] for _,i in otras}
        return v.escribir_personaje_propio(juego,slot,dict(self.f,_formas_b3=1),args,datos,r,
                                           self.rec['fid'],otras,mod_nombre=mod,afs=afs)

    def previa(self,v,a,afs,salida):
        if (self.f.get('dbz3_cac100_pulido') and not a.retrato_cac2 and not a.catalogo_cac2
                and not v.rb.CACHE_DIR):
            from vista100 import anticipar
            var = self.formas.get(a.forma_vista or 0)
            cache = None
            if var and not self.datos.get('ajustes'):
                # Esta petición ya comprueba todos los bancos, fuentes y el
                # manifiesto. No volver a abrirlos tras el montaje sellado.
                cache = ruta_vista(v,afs,self.vistas,self.rec['cuerpo'],self.hashes[var[0]],True)
                if cache.is_file():
                    return self._previa(v,a,afs,salida,cache)
            bancos = v._bancos_anims(self.rec['cuerpo'])
            if self.rec['cuerpo'] == 34:
                bancos.append(v.rb.IDS[34]['anm'][0])
            with anticipar(afs,bancos) as lector:
                return self._previa(v,a,lector,salida,cache)
        return self._previa(v,a,afs,salida)

    def _previa(self,v,a,afs,salida,cache=None):
        # Usar el índice jugable del donante (puede haber huecos por Kaioken).
        path = Path(salida)/(a.clave or 'f_prueba')
        exigir(re.fullmatch(r'[A-Za-z0-9_-]+',a.clave or 'f_prueba'), 'clave de vista inválida')
        if a.catalogo_cac2:
            caps = dict(v.catalogo_cac2(dict(self.f,_formas_b3=1),[(None,i) for i in self.formas]))
            tabla = ''.join(f'{i} {caps[i]}\n' for i in self.formas if i in caps)
            tmp = path.with_suffix('.formas.tmp')
            tmp.write_text(tabla,encoding='ascii')
            tmp.replace(path.with_suffix('.formas'))
            return 0
        amb,r = self.montar(a.forma_vista or 0)
        if a.retrato_cac2:
            cfg = {'cac_foto_pose':self.f.get('foto_pose'), 'cac_foto_yaw':self.f.get('foto_yaw')}
            exigir(v.rb.cac_foto(cfg), 'pose de retrato inválida')
            foto = v.rb.select_images(cfg,str(path.parent/'_sin_ui'),amb,(512,512),
                                      want=('retrato',),fetch=afs.entry)[1][0]
            tmp = path.with_suffix('.png.tmp')
            v.Image.fromarray(foto).save(tmp,format='PNG')
            tmp.replace(path.with_suffix('.png'))
            return 0
        # La malla es el marcador de publicación, siempre después de sus metadatos.
        with v.tempfile.TemporaryDirectory(dir=salida,prefix='vista100_') as work:
            dst = Path(work)/(path.name+'.malla')
            pulido = self.f.get('dbz3_cac100_pulido') == 1
            if cache is None:
                cache = ruta_vista(v,afs,self.vistas,self.rec['cuerpo'],r['modelo_b3_sha256'],pulido)
            reutilizar = not any(self.f.get(k) for k in ('postura18','postura18_estilo','giro_pecho','pose_espera'))
            r['precocinada'] = reutilizar and recuperar(cache,dst)
            if not r['precocinada']:
                if self.f.get('dbz3_cac100_pulido'):
                    from PIL import DdsImagePlugin  # registrar DDS antes de Image.open
                modelo = v.mr.Model(amb)
                v.exportar_malla(modelo,v.pose_de(modelo),str(dst),afs,self.rec['cuerpo'],ficha=self.f)
                v.tira(modelo,192,1,pitch=0).save(dst.with_suffix('.png'))
                if pulido and reutilizar and b'ANI1' in dst.read_bytes():
                    try:
                        guardar_vista(v,dst,cache)
                    except OSError:
                        r['cache_no_escrita'] = True
            r.update(excedido=False,anims_cache=v.CACHE_HIT)
            dst.with_suffix('.json').write_text(json.dumps(r),encoding='utf-8')
            v._publicar_vista(str(dst),str(path.with_suffix('.malla')))
        return 0
