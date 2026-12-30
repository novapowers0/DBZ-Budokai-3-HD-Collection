# mod20v1 androide 24facd1ba1f70825e034c7b07487978b50243d52b031760f862866f79817c024 lince norte lince_roca norte_roca abrigo camiseta mitones libres pliegues corto ninguno altas calcetines 0 1 2
"""Lince. Proveedor sin acceso al disco. Recibe el contenedor y el banco de mod20 validados."""
import base64, hashlib
import numpy as np
import model_render as mr, texture_b3 as tb, injertar_ropa as ir
from awg_vertex_buffer import AwgVertexBuffer
from b3_gateway import DrawTable, WINDOW_BUDGET

HOST='a7bddcef2cc028623f342d9628c8a4c1a1df80ebf6b9e836990a26d6a34fc56b'
GRUPOS=('cabeza','pectoral','hombros','caderas','cola','botas')
OPCIONES=dict(cabeza=['lince', 'norte', 'lince_roca', 'norte_roca'],pectoral=['abrigo','camiseta'],hombros=['mitones','libres'],
              caderas=['pliegues','corto'],cola=['ninguno'],botas=['altas','calcetines'])
FAMILIAS={'androide':dict(anfitriones=[29],opciones=OPCIONES,expresiones=[0,1,2])}
def validar(r):
    if (type(r)!=dict or set(r)!={'version','familia','expresion','piezas'} or
        type(r['version'])!=int or r['version']!=1 or r['familia']!='androide' or
        type(r['expresion'])!=int or r['expresion'] not in (0,1,2) or
        type(r['piezas'])!=dict or set(r['piezas'])!=set(GRUPOS)):
        raise ValueError('Se requiere una receta androide v1 completa, en forma base')
    for k in GRUPOS:
        if r['piezas'][k] not in OPCIONES[k]:raise ValueError('Pieza ajena a Lince en '+k)
    return r
def receta(e=0,**sel):
    return validar(dict(version=1,familia='androide',expresion=e,piezas={**{k:v[0] for k,v in OPCIONES.items()},**sel}))
def codigo(r):
    validar(r)
    return ':'.join(['1','androide',*[r['piezas'][k] for k in GRUPOS],str(r['expresion'])])
def ficha_valida(f):
    if (type(f.get('cuerpo'))!=int or f['cuerpo']!=29 or f.get('traje',0)!=0 or
        f.get('modelo_eu') or f.get('cac100') or f.get('forma',0) or
        any(f.get(nombre+str(j)) for nombre in ('forma','estallido') for j in range(1,8)) or
        f.get('transformaciones') or f.get('formas') or f.get('raza',5)!=5 or
        any('f_and_' in str(f.get(k,'')) for k in ('desbloqueos','habilidades','evolucion','transformacion','mod20'))):
        raise ValueError('Lince requiere US, cuerpo 29, raza 5, traje 0 y ninguna forma')
def cabeza(r,b):
    # La cara, el peinado y el gesto se combinan sin escribir en el banco común.
    e=str(r['expresion'])
    id=r['piezas']['cabeza']
    base=b['bloques']['cabeza'+e]
    rostro=b['rostros_roca'][e] if id.endswith('_roca') else base[:3]
    pelo=b['norte'] if id.removesuffix('_roca')=='norte' else base[9:]
    return rostro+base[3:9]+pelo
def seleccion(r,b):
    e=str(validar(r)['expresion']);p=r['piezas']
    a,g,l,z=[str(int(p[k]==OPCIONES[k][0])) for k in ['pectoral','hombros','caderas','botas']]
    bloques=['tronco'+a,'mitones'+g,'pierna'+l+z,'pie'+z]
    ps=sorted(cabeza(r,b)+[s for k in bloques for s in b['bloques'][k]],key=lambda s:s['host'])
    tex={k:v for k,v in b['atlas'].items() if ':' not in k}
    for k,i in [('rostro',e),('mano',g),('pantalon',l),('bota',l+z)]:
        tex[k]=b['atlas'][k+':'+i]
    tex={k:v for k,v in tex.items() if k=='rampa' or any(p['tex']==k for p in ps)}
    return ps,tex
def reunir(ps):
    t=[];i=0
    for p in ps:
        t.append(np.asarray(p['tris'],int)+i);i+=len(p['P'])
    return dict(tris=np.vstack(t),**{k:np.concatenate([p[k] for p in ps]) for k in ('P','N','UV','bones','w')})
def auxiliar(label,r,b):
    if label.endswith('FACE'):return [cabeza(r,b)[0]]
    return b['manos'][label]
def completar(buf,tex,b):
    # Reescritura completa de todo bitmap, índice o vértice, incluso reservas invisibles.
    mapas={b['mapa'][k]:base64.b64decode(v,validate=True) for k,v in tex.items()}
    for t in tb.parse_azt(bytes(buf))[1]:
        a=t['bitmap_abs'];n=t['size']-128
        data=mapas.get(t['idx'],bytes(n))
        if len(data)!=n:raise ValueError('Longitud DXT3')
        buf[a:a+n]=data
    for i in range(AwgVertexBuffer._parse(buf).n_awg):
        v=AwgVertexBuffer._parse(buf,awg=i)
        ib=np.frombuffer(buf,dtype='>u2',offset=v.ib_abs,count=v.n_ib)
        keep=np.zeros(v.n_ib,bool)
        for q in DrawTable(v).draws:
            k,n=q['B']
            if n:keep[k:k+(3*n if q['prim']==4 else n+2)]=True
        ib[~keep]=0
        used=np.zeros(v.n,bool);used[ib[keep]]=True
        vb=np.frombuffer(buf,dtype=v.window_struct().dtype,offset=v.vb0,count=v.n)
        vb[~used]=np.zeros(1,dtype=vb.dtype)
        for name,precision in [('nrm',64),('uv',1024),('pos',1024)]:
            vb[name][:]=np.rint(vb[name]*precision)/precision
    return bytes(buf)
def armar(amb,r,b,colores=()):
    if hashlib.sha256(amb).hexdigest()!=HOST or b['origen']!={'29':HOST} or b['familia']!='androide':
        raise ValueError('Anfitrión distinto del validado')
    m=mr.Model(amb)
    ps,tex=seleccion(r,b)
    jobs=[];ws=[];ramp=b['mapa']['rampa']
    for h in sorted({p['host'] for p in ps}):
        g=[p for p in ps if p['host']==h]
        t=b['mapa'][g[0]['tex']]
        a=reunir(g);ws.extend(a.pop('w'))
        jobs.append(dict(host=h,zona=str(h)+'_'+g[0]['tex'],quitar=np.full(len(m.tris),not jobs,bool),
            rgba=np.zeros(m.tex[t].shape,np.uint8),prim_destino=m.table.draws[h]['prim'],
            rampa=ramp,tex_destino=t,**a))
    data,rep=ir.injertar_ropa_multi(amb,m,jobs)
    v=AwgVertexBuffer._parse(data)
    if v.n>WINDOW_BUDGET:raise ValueError('Tope de ventanas')
    arr=np.frombuffer(v.data,dtype=v.window_struct().dtype,count=v.n,offset=v.vb0)
    arr['w'][:len(ws)]=ws
    aux=[]
    for lab,j in m.variants().items():
        g=auxiliar(lab,r,b);d=reunir(g)
        aux.append(dict(awg=j,marco=m.worlds()[int(d['bones'][0])],tex=b['mapa'][g[0]['tex']],ramp=ramp,**d))
    data,rep['auxiliares']=ir.injertar_variantes_mano(bytes(v.data),aux)
    rep.update(linea='androide_humanoide',formas=[],tintes=False,mezclas=int(np.sum(np.array(ws)<1)))
    return completar(bytearray(data),tex,b),rep
