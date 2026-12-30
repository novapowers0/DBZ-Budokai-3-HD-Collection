# mod20v1 majin 6511ddbfefa62f9a27de1284fefe327d8ba240ef61612563627103ee5f680aab alba ascua loto sin brisa rayo sin oro sol noche corto nube pulso arco lunas petalo gemelas libre cima ala 0 1 2
from functools import lru_cache
import numpy as np


def matizar(a, rgb, mascara, referencia=215):
    """El cuarto canal es la fila de luz. Jamás se cambia ni se escribe en la caché del autor."""
    if not any(rgb) or not mascara.any():
        return a
    z = a.copy()
    nivel = z[mascara, :3].astype(float).max(axis=1, keepdims=True) / referencia
    z[mascara, :3] = np.clip(np.rint(nivel * np.asarray(rgb)), 0, 255).astype('uint8')
    return z


def iris_tono(rgb, original, escala):
    if not any(rgb):
        return original
    return tuple(min(255, round(x * escala)) for x in rgb) + (original[3],)
from pathlib import Path
import base64,hashlib
import numpy as np
import model_render as mr, injertar_ropa as ir, texture_b3 as tb

HOST='68478c81e07b589ccf8863ddb14ca15382e290055e387fffa4d88cd83a397ee6'
OPCIONES=dict(cabeza=['alba','ascua','loto'],pectoral=['sin','brisa','rayo'],
    hombros=['sin','oro','sol','noche'],caderas=['corto','nube','pulso'],
    cola=['arco','lunas','petalo','gemelas'],botas=['libre','cima','ala'])
GRUPOS=tuple(OPCIONES)
ETIQUETAS=dict(zip(GRUPOS,['Cara','Chaqueta','Guantes','Pantalón','Apéndices','Botas']))
FAMILIAS={'majin':dict(anfitriones=[35],cabeza=3500,cuerpo=3540,opciones=OPCIONES,expresiones=[0,1,2])}
NOMBRES=dict(alba='Alba Dawn',ascua='Ascua Ember',loto='Loto Lotus',sin='Sin None',brisa='Brisa Breeze',
    rayo='Rayo Bolt',oro='Aros Bangles',sol='Sol Sun',noche='Noche Night',corto='Corto Shorts',nube='Nube Cloud',pulso='Pulso Pulse',
    arco='Arco Arc',lunas='Lunas Moons',petalo='Bucle Loop',gemelas='Coletas Pigtails',libre='Descalza Barefoot',cima='Cima Summit',ala='Ala Wing',
    **{'0':'Calma Calm','1':'Firme Focus','2':'Sonrisa Smile'})
def sha(b):return hashlib.sha256(b).hexdigest()
def validar(r):
    if (type(r)!=dict or set(r)!={'version','familia','expresion','piezas'} or type(r['version'])!=int or
        r['version']!=1 or r['familia']!='majin' or type(r['expresion'])!=int or r['expresion'] not in (0,1,2) or
        type(r['piezas'])!=dict or set(r['piezas'])-set(GRUPOS)):raise ValueError('Receta Majin v1 inválida')
    p={k:r['piezas'].get(k,ids[0]) for k,ids in OPCIONES.items()}
    for k,j in p.items():
        if j not in OPCIONES[k]:raise ValueError('Pieza desconocida en '+k)
    return dict(r,piezas=p)
def receta(expresion=0,**piezas):
    return validar(dict(version=1,familia='majin',expresion=expresion,piezas=piezas))
def codigo(r):
    r=validar(r)
    return ':'.join(['1','majin',*(r['piezas'][k] for k in GRUPOS),str(r['expresion'])])
PRESETS=dict(base=receta(),nimba=receta(pectoral='brisa',hombros='oro',caderas='nube',botas='cima'),
    eclipse=receta(1,cabeza='ascua',cola='lunas',pectoral='rayo',hombros='noche',caderas='pulso',botas='ala'),
    flor=receta(2,cabeza='loto',cola='petalo',hombros='sol',botas='ala'),
    maximo=receta(1,pectoral='brisa',hombros='noche',caderas='nube'))
def piezas(r,b):
    r=validar(r)
    ps=list(b['base'])
    for k,v in r['piezas'].items():
        if k=='cabeza':ps.append(b['caras'][v][r['expresion']])
        else:ps.extend(b['superficies'][k][v])
    return sorted(ps,key=lambda g:g['host'])
def auxiliar(j,r,b):
    if j<9:
        return b['manos'][r['piezas']['hombros']][j-1],11,9 if j<5 else 16
    return [b['caras'][r['piezas']['cabeza']][j-6]],(5 if j==9 else 12+(j-10)//2),38
def unir(ps):
    tr=[];desp=0
    for g in ps:
        tr.append(np.asarray(g['tris'],int)+desp)
        desp+=len(g['P'])
    return dict(tris=np.vstack(tr),**{k:np.concatenate([g[k] for g in ps]) for k in ('P','N','UV','bones')})
def claves(r):
    p=r['piezas']
    q=p['cabeza']
    ids={i:str(i) for i in range(15)}
    for j,k in [(2,'pectoral'),(6,'caderas'),(8,'botas'),(10,'hombros'),(11,'hombros'),
                (4,'cabeza'),(5,'cabeza'),(12,'cabeza'),(13,'cabeza'),(14,'cabeza')]:
        ids[j]+='_'+p[k]
    ids[4]+='_'+str(r['expresion'])
    if p['cola']=='gemelas':ids[9]='9_gemelas'
    return ids
def teñir(z,rgb):
    if not any(rgb):return z
    # Los dos extremos del bloque RGB565 conservan su contraste y la máscara de luz.
    d=np.frombuffer(z,'<u2').copy().reshape(-1,8)
    u=d[:,4:6].astype(np.int32)
    a=np.stack([u>>11,(u>>5)&63,u&31],2)*[8,4,8]
    color=np.array(rgb)/max(rgb)
    b=np.clip(np.rint(a*.27+a.max(2,keepdims=True)*color*.73),0,255).astype(int)
    # Cada bloque que contiene una muestra de piel conserva sus colores originales.
    alpha=d[:,:4].copy().view(np.uint8).reshape(-1,8)
    piel=(np.isin(alpha&15,[4,5])|np.isin(alpha>>4,[4,5])).any(1)
    nuevo=(b[:,:,0]>>3)*2048+(b[:,:,1]>>2)*32+(b[:,:,2]>>3)
    d[~piel,4:6]=nuevo[~piel]
    return d.tobytes()
def reemplazos(amb,aux):
    # US35 separa palma y dedos en dos listas rígidas. Las caras usan una sola lista.
    rep=[]
    for v in aux:
        j=v['awg']
        av=ir.AwgVertexBuffer._parse(amb,awg=j)
        t=np.asarray(v['tris'],dtype='>u2')
        n=len(v['P'])
        if n<av.n or t.size<av.n_ib:raise ValueError('Tamaño auxiliar no previsto')
        av=av.grow(n,t.size)
        dt=ir.DrawTable(av)
        if len(dt.draws)!=(2 if j<=8 else 1):raise ValueError('Formato auxiliar no previsto')
        b=av.data
        inv=np.linalg.inv(v['marco'])
        d=np.zeros(n,dtype=av.window_struct().dtype)
        d['pos']=v['P']@inv[:3,:3].T+inv[:3,3]
        d['nrm']=v['N']@inv[:3,:3].T
        d['uv']=v['UV'];d['w']=1;d['marker']=0xffffffff
        b[av.vb0:av.vb0+d.nbytes]=d.tobytes()
        b[av.ib_abs:av.ib_abs+t.nbytes]=t.tobytes()
        offset=0
        for draw,count in zip(dt.draws,v['cuentas']):
            tri=t[offset:offset+count]
            assert draw['prim']==4 and len(tri)>0
            dt.set_range(draw,int(tri.min()),int(tri.max())-int(tri.min())+1,offset*3,count)
            dt.set_material(draw['material'],tex=v['tex'],ramp=3)
            offset+=count
        assert offset==len(t)
        rep.append(dict(awg=j,ventanas=n,triangulos=len(t),listas=len(dt.draws),tex=v['tex']))
        amb=bytes(b)
    return amb,rep
def armar(amb,r,b,colores=()):
    if sha(amb)!=HOST or b['origen']['35']!=HOST:raise ValueError('US 35 T0 FID 133 no coincide')
    r=validar(r)
    m=mr.Model(amb)
    ps=piezas(r,b)
    jobs=[]
    for h in sorted(set(g['host'] for g in ps)):
        grupo=[g for g in ps if g['host']==h]
        t=m.mats[m.table.draws[h]['material']]['tex']
        jobs.append(dict(host=h,zona=str(h)+' '+grupo[0]['name'],prim_destino=4 if h>=16 else 5,
            quitar=np.ones(len(m.tris),bool),rgba=np.zeros(m.tex[t].shape,np.uint8),tex_destino=t,**unir(grupo)))
    data,rep=ir.injertar_ropa_multi(amb,m,jobs)
    if rep['ventanas']['total']>3261:raise ValueError('Demasiadas ventanas')
    buf=bytearray(data)
    ks=claves(r)
    for t in tb.parse_azt(data)[1]:
        k=t['idx'];x=t['bitmap_abs']
        z=base64.b64decode(b['atlas'][ks[k]],validate=True)
        if len(z)!=t['size']-128:raise ValueError('Atlas incorrecto')
        for q,jj in zip(colores,[(2,),(6,),(10,11),(8,)]):
            if k in jj and (k!=11 or r['piezas']['hombros'] not in ('sin','oro')) and (k!=8 or r['piezas']['botas']!='libre'):
                z=teñir(z,q)
        buf[x:x+len(z)]=z
    aux=[]
    for label,j in m.variants().items():
        grupo,t,hueso=auxiliar(j,r,b)
        a=unir(grupo)
        n=len(grupo[0]['tris'])
        aux.append(dict(awg=j,marco=m.worlds()[hueso],tex=t,cuentas=[n,len(a['tris'])-n] if j<=8 else [n],**a))
    data,rep['auxiliares']=reemplazos(bytes(buf),aux)
    return data,rep
from math import pi
from functools import lru_cache

def c(t,b=6):return (*bytes.fromhex(t),b*17)
PIEL=c('f9a7b3',4);RUBOR=c('ef94a5',4);ROSA=c('db7587',4);MALVA=c('a9395b',5)
TINTA=c('301c33',12);NOCHE=c('121626',10);ORO=c('f9bd4b',8);SOL=c('ffe791',8);OCRE=c('b46a32',9)
ANIL=c('222438',6);LILA=c('353751',6);VERDE=c('82e6b6',7);MENTA=c('56bfa5',7)
LAGUNA=c('269e9e',7);BOSQUE=c('126169',6);PETROLEO=c('283d68',6);AZUL=c('405582',6)
MARFIL=c('f8f6f1',8);HUESO=c('d4d7d9',8);TABACO=c('8d9098',8);CARMIN=c('ae3859',7)
def base(w,h,col):
    v,u=(np.mgrid[:h,:w]+.5)/np.array([h,w])[:,None,None]
    return np.full((h,w,4),col,np.uint8),u,v

def rampa():
    a,u,v=base(64,64,c('000000',15))
    for j in range(15):
        color={4:(40,54,46),5:(51,45,33),6:(23,22,32),7:(39,55,49),8:(52,51,48),
               9:(44,37,35),10:(15,13,16),12:(12,11,8)}.get(j,(26,30,36))
        for lim,k in [(.94,.034),(.753,.153),(.648,.699),(.423,1.083)]:
            a[((v*16).astype(int)==j)&(u<lim),:3]=np.rint(np.array(color)*k).astype('u1')
    return a

@lru_cache(None)
def rostro(tipo,gesto,alto):
    """Planos de mejilla y líneas del párpado. El iris conserva las tres muestras editables."""
    a,u,v=base(256,alto,PIEL)
    x=abs(u-.5)
    r={'alba':0,'ascua':-1,'loto':1}[tipo]
    furia=gesto in (1,5,7)
    cerrado=gesto in (3,8)
    miel=c('77253d',12)
    luz=c('ffb7bb',4)
    tinta=c('311322',12)
    sombra=c('e17886',4)
    for i in range(3):
        q=((x-.164-.064*i)/.012)**2+((v-.198-.039*i)/.016)**2
        a[q<1.6]=luz
        a[q<1.17]=MALVA
        a[q<.61]=tinta
    # Superficie frontal despejada. El párpado superior se apoya en la arcada.
    t=(x-.033)/(.175+.004*r)
    dentro=(t>=0)&(t<1)
    arco=np.maximum(0.,1.-(2*t-1.)**2)
    if r==1:arco=np.sqrt(arco)
    e=.568-(.087-.012*r+(.037 if furia else 0))*t +(.018 if furia else 0)
    altura=1.+.22*r+(.09 if gesto in (4,6) else -.12 if furia else 0)
    arriba=e-.054*arco*altura
    abajo=e+.058*arco*altura+.009*np.minimum(1,t*3)
    ceja=.449+(.051 if furia else -.028 if gesto in (2,4,6) else 0)-(.09+(.041 if furia else 0))*t-.013*arco
    a[(t>-.04)&(t<1.05)&(abs(v-ceja)<.003+.005*arco)]=miel
    a[(t>-.013)&(t<.84)&(abs(v-ceja-.003)<.004)]=tinta
    a[(t>-.086)&(t<-.04)&(abs(v-.458+.158*t-.048*furia)<.0035)]=miel
    if cerrado:
        a[dentro&(np.abs(v-(.515-.063*t+.041*arco))<.011*arco+.006)]=tinta
    else:
        ojo=dentro&(v>arriba-.009)&(v<abajo+.004)
        a[ojo]=c('120b16',14)
        a[ojo&(v>abajo-.013)]=c('321224',14)
        q=(x-(.111+.006*r+np.sign(u-.5)*.021*(gesto==9)))/(.026+.004*r)
        w=(v-(.519+.008*r-.005*(gesto==4)))/(.040+.006*r)
        radio=q*q+w*w
        a[ojo&(radio<1.06)]=c('b45019',15)
        a[ojo&(radio<.76)]=c('ffb327',15)
        a[ojo&(radio<.702)&(w>.173)]=c('ffe981',15)
        a[ojo&((q*q*(1.50+.33*(r==-1))+w*w)<.422)]=c('341122',15)
        a[ojo&(((q+np.sign(u-.5)*.38)**2+(w+.29)**2)<.058)]=c('fffbe9',15)
        a[(t>-.024)&(t<1.117)&(v>arriba-.010-.010*t)&(v<arriba+.005*(1.12-t))]=c('210f20',14)
        a[(t>.81)&(t<1.105)&(v>e)&(v<e+.165*(1.105-t))]=c('210f20',14)
        a[dentro&(t<.89)&(abs(v-abajo-.014)<.0025*arco)]=miel
    a[(x>.17)&(x<.195)&(abs(v-.582+.82*(x-.17))<.003)]=miel
    a[(x>.191)&(x<.209)&(abs(v-.584+.93*(x-.191))<.0026)]=miel
    if tipo=='ascua':a[(t>.38)&(t<.941)&(abs(v-.661+.117*t)<.009)]=CARMIN
    if tipo=='loto':
        for k in range(2):a[((x-.136-.034*k)**2+((v-.636+.014*k)*.62)**2)<.000106]=MALVA
    # Boca y luz breve debajo del labio. Los auxiliares siguen su mitad de textura.
    ancho=[.066,.064,.089,.073,.085,.081,.072,.097,.066,.071][gesto]
    z=x/ancho
    sonrisa=[.019,-.01,.04,.027,.002,-.016,0,.002,-.01,.016][gesto]
    y=.749-sonrisa*z*z
    amp=[0,0,.034,0,.08,.026,0,.066,.015,0][gesto]
    q=np.sqrt(np.clip(1-z*z,0,1))
    a[(z<1)&(abs(v-y)<.003+.003*q+amp*q)]=tinta
    a[(z>.85)&(z<1.1)&(abs(v-y+.01*(z-.8))<.005*(1.11-z)*5)]=tinta
    if amp:
        a[(z<.925)&(v>y-(amp-.004)*q)&(v<y+amp*q)]=c('71213c',12)
        a[(z<.861)&(v<y-amp*.19)&(v>y-(amp-.006)*q)]=c('fff8e4',15)
        if gesto==5:a[(z<.85)&(v>=y)&(v<y+amp*q)]=MARFIL
        else:a[(z<.8)&(v>y+.37*amp)&(v<y+amp*q)]=c('ff7588',6)
    a[(x<.036)&(abs(v-.792-amp+.184*x)<.008-.13*x)]=sombra
    a[(x<.014)&(abs(v-.807-amp+.053*x)<.003)]=luz
    a[(x<.020)&(v>.637+1.63*x)&(v<.677-.442*x)]=sombra
    a[(x<.014)&(abs(v-.679+.59*x)<.0035)]=miel
    a[(x<.008)&(v>.625)&(v<.652)]=luz
    return a

def encode(rgba):
    h,w=rgba.shape[:2]
    q=rgba.reshape(h//4,4,w//4,4,4).transpose(0,2,1,3,4).reshape(-1,16,4)
    a=q[:,:,3]//17
    alpha=(a[:,::2]|(a[:,1::2]<<4)).astype('u1')
    rgb=q[:,:,:3].astype('i4')
    row=np.arange(len(q))
    best=np.full(len(q),np.inf);out=np.empty((len(q),8),'u1')
    def pack(v):return ((v[:,0]>>3)<<11)|((v[:,1]>>2)<<5)|(v[:,2]>>3)
    def unpack(v):
        x,y,z=v>>11,(v>>5)&63,v&31
        return np.stack([(x<<3)|(x>>2),(y<<2)|(y>>4),(z<<3)|(z>>2)],1)
    for axis in (None,[1,1,1],[1,-1,1],[-1,1,1],[1,1,-1],[2,4,1]):
        if axis is None:lo,hi=rgb.min(1),rgb.max(1)
        else:
            d=rgb@axis
            lo,hi=rgb[row,d.argmin(1)],rgb[row,d.argmax(1)]
        x,y=pack(hi),pack(lo)
        x,y=np.maximum(x,y),np.minimum(x,y)
        p,r=unpack(x),unpack(y)
        pal=np.stack([p,r,(2*p+r)//3,(p+2*r)//3],1)
        err=((rgb[:,:,None,:]-pal[:,None,:,:])**2).sum(3)
        idx=err.argmin(2);score=err.min(2).sum(1)
        mask=score<best
        best[mask]=score[mask]
        codes=(idx[:,::4]|idx[:,1::4]<<2|idx[:,2::4]<<4|idx[:,3::4]<<6)
        out[mask]=np.column_stack([x&255,x>>8,y&255,y>>8,codes])[mask].astype('u1')
    return np.hstack([alpha,out]).tobytes()

def ojos_banco(b,r,iris):
    if not any(iris):
        return b
    tipo=r['piezas']['cabeza']
    e=r['expresion']
    atlas=b['atlas'].copy()
    for k,im in [(f'4_{tipo}_{e}',rostro(tipo,e,256))]+[
        (f'{j}_{tipo}',np.vstack([rostro(tipo,t,128) for t in (a,a+1)]))
        for a,j in [(4,12),(6,13),(8,14)]]:
        if encode(im)!=base64.b64decode(atlas[k],validate=True):
            raise ValueError('El atlas de iris no corresponde al banco Nimba')
        z=im.copy()
        for color,f in [('b45019',.65),('ffb327',1.),('ffe981',1.25)]:
            v=c(color,15)
            z[np.all(im==v,axis=2)]=iris_tono(iris,v,f)
        atlas[k]=base64.b64encode(encode(z)).decode('ascii')
    return dict(b,atlas=atlas)
