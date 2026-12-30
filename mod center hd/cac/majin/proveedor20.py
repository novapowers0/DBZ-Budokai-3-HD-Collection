# mod20v1 majin 32eac50fb892384eef20604dba1a455474f80076e413a0bb173c4ad63eff94a1 arco brasa bucle arco_roca brasa_roca bucle_roca cruce estela copa corta rombo lazo ninguno puntera viaje 0 1 2
"""Proveedor de Siro, US 34. El banco sólo contiene superficies y bloques de textura."""
import numpy as np
import hashlib,base64,gzip,json
from pathlib import Path
import model_render as mr, injertar_ropa as ir, texture_b3 as tb
HOST='1ac06bad3f3cb467ce2db94a1db1affeb18256b214075adff3e92c0951d27c61'
GRUPOS=('cabeza','pectoral','hombros','caderas','cola','botas')
OPCIONES=dict(cabeza=['arco', 'brasa', 'bucle', 'arco_roca', 'brasa_roca', 'bucle_roca'],pectoral=['cruce','estela'],hombros=['copa','corta'],
              caderas=['rombo','lazo'],cola=['ninguno'],botas=['puntera','viaje'])
NOMBRES=dict(arco='Arco Arc',brasa='Brasa Ember',bucle='Bucle Curl',cruce='Cruce Wrap',estela='Estela Wake',
             copa='Copa Cap',corta='Corta Short',rombo='Rombo Diamond',lazo='Lazo Knot',ninguno='Ninguna None',
             puntera='Puntera Toecap',viaje='Viaje Trek',**{'0':'Sereno Calm','1':'Alerta Alert','2':'Reto Dare'})
FAMILIAS={'majin':dict(anfitriones=[34],cabeza=3500,cuerpo=3540,opciones=OPCIONES,expresiones=[0,1,2])}
def sha(x):return hashlib.sha256(x).hexdigest()
def validar(r):
    if (not isinstance(r,dict) or set(r)!={'version','familia','expresion','piezas'} or
        type(r['version'])!=int or r['version']!=1 or r['familia']!='majin' or
        type(r['expresion'])!=int or r['expresion'] not in (0,1,2) or
        not isinstance(r['piezas'],dict) or set(r['piezas'])-set(GRUPOS)):
        raise ValueError('Receta de Siro inválida')
    piezas={k:r['piezas'].get(k,v[0]) for k,v in OPCIONES.items()}
    for k,v in piezas.items():
        if v not in OPCIONES[k]:raise ValueError(k)
    return dict(r,piezas=piezas)
def receta(expresion=0,**piezas):
    return validar(dict(version=1,familia='majin',expresion=expresion,piezas=piezas))
def codigo(r):
    r=validar(r)
    return ':'.join(['1','majin',*[r['piezas'][k] for k in GRUPOS],str(r['expresion'])])
PRESETS={'siro':receta(),'estela':receta(1,cabeza='brasa',pectoral='estela',hombros='corta',caderas='lazo',botas='viaje'),
         'bucle':receta(2,cabeza='bucle',hombros='corta',botas='viaje')}
def piezas(r,b):
    r=validar(r)
    ps=list(b['base'])
    for k,v in r['piezas'].items():
        if k=='cabeza':v=v.removesuffix('_roca')
        ps.extend(b['superficies'][k][v])
    ps.append(b['caras_roca' if r['piezas']['cabeza'].endswith('_roca') else 'caras'][r['expresion']])
    return sorted(ps,key=lambda g:g['host'])
def unir(ps):
    rows=[];i=0
    for g in ps:
        rows.append(np.asarray(g['tris'])+i)
        i+=len(g['P'])
    return dict(tris=np.vstack(rows),**{k:np.concatenate([g[k] for g in ps]) for k in ('P','N','bones','UV')})
def pintar(buf,b,r,colores):
    _,entries=tb.parse_azt(bytes(buf))
    keys={2:['2','alerta','reto'][r['expresion']],15:'estela' if r['piezas']['pectoral']=='estela' else '15'}
    for t in entries:
        x=t['bitmap_abs'];k=t['idx']
        z=base64.b64decode(b['atlas'][keys.get(k,str(k))],validate=True)
        if len(z)!=t['size']-128:raise ValueError('Atlas de Siro inválido')
        for q,ids in zip(colores,[(15,13),(9,),(7,),(14,)]):
            if k not in ids or not any(q):continue
            # Los dos extremos RGB565 del bloque conservan luminosidad, índices y banda.
            pal=np.frombuffer(z,'<u2').copy().reshape(-1,8)
            u=pal[:,4:6].astype(np.int32)
            v=np.stack([u>>11,(u>>5)&63,u&31],2)*[8,4,8]
            tono=np.array(q)/max(q)
            rgb=np.rint(v*.24+v.max(2,keepdims=True)*tono*.76).astype(int)
            pal[:,4:6]=(rgb[:,:,0]>>3)*2048+(rgb[:,:,1]>>2)*32+(rgb[:,:,2]>>3)
            z=pal.tobytes()
        buf[x:x+len(z)]=z
def armar(amb,r,b,colores=()):
    if sha(amb)!=HOST or b['origen']['34']!=HOST:raise ValueError('Se requiere US 34 traje 0 FID 128')
    r=validar(r)
    m=mr.Model(amb)
    ps=piezas(r,b)
    jobs=[]
    for h in sorted(set(g['host'] for g in ps)):
        grupo=[g for g in ps if g['host']==h]
        t=15 if h==16 else m.mats[m.table.draws[h]['material']]['tex']
        jobs.append(dict(host=h,prim_destino=4 if h>=19 else 5,zona=grupo[0]['name'],
            quitar=np.ones(len(m.tris),bool),rgba=np.zeros(m.tex[t].shape,np.uint8),tex_destino=t,**unir(grupo)))
    data,rep=ir.injertar_ropa_multi(amb,m,jobs)
    buf=bytearray(data)
    pintar(buf,b,r,colores)
    aux=[]
    for lab,j in m.variants().items():
        roca=lab.endswith('_FACE') and r['piezas']['cabeza'].endswith('_roca')
        grupo=[g for g in b['gestos_roca' if roca else 'variantes'] if g['var']==lab]
        aux.append(dict(awg=j,marco=m.worlds()[30 if j>=10 else 9 if j<5 else 16],
            tex=grupo[0]['tex'],ramp=3 if j>=10 else 5,**unir(grupo)))
    data,rep['variantes']=ir.injertar_variantes_mano(bytes(buf),aux)
    if rep['ventanas']['total']>3261:raise ValueError('Modelo demasiado grande')
    return data,rep
def desde_editor(amb,ficha,raiz,editor):
    if ficha.get('cuerpo')!=34 or ficha.get('traje',0)!=0 or ficha.get('modelo_eu') or ficha.get('cac100'):
        raise ValueError('Sólo US 34 base')
    raiz=Path(raiz)
    indice=(raiz/'34.txt').read_bytes()
    if ficha.get('banco20',sha(indice))!=sha(indice):raise ValueError('Índice incorrecto')
    v,h,f,d,prov=indice.splitlines()[0].decode().split()
    if (v,h,f)!=('mod20v1','34','majin') or prov!=sha(Path(__file__).read_bytes()):raise ValueError('Proveedor incorrecto')
    banco=editor.cargar(raiz,d)
    r=editor.receta(ficha['mod20'],banco)
    data,rep=armar(amb,r,banco,[editor.rgb(c) for c in ficha.get('partes',[])[:4]])
    return data,dict(modelo_b3_sha256=sha(data),mod20=r,piezas_b3={'originales':rep})
