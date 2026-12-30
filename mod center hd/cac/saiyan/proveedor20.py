# mod20v1 saiyan cc19a18a5a2fef9cdd908b7b6c42c034561ce452f9db4941dccf962c0b1abd9d alisio cierzo alisio_roca cierzo_roca ninguno marfil ninguno brazales boxer petroleo ninguno castana ninguno jade 0 1 2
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

import hashlib, json
from types import SimpleNamespace
import model_render as mr, texture_b3 as tb, injertar_ropa as ir
from awg_vertex_buffer import AwgVertexBuffer
from b3_gateway import DrawTable

def sha(datos):
    return hashlib.sha256(datos).hexdigest()

def clave(r):
    return sha(json.dumps(r,sort_keys=True,separators=(',',':'),ensure_ascii=False).encode())

def codigo(r):
    return ':'.join(['1','saiyan',*(r['piezas'][g] for g in ORDEN),str(r['expresion'])])
ORDEN=('cabeza', 'pectoral', 'hombros', 'caderas', 'cola', 'botas')
FID=(264, 266, 267, 268)
ORIGEN={264: '38b9c4a8214955b4bff9ee2168e09d042818b3241246e7fc58ac4d26dd13240e', 266: '09b64b1158e806aedb5d00cf6b70363f492942a279f2ba184b261d4b47823528', 267: '816fe25032d1e84aaf2e3a251d4c248496995e062d78efb87139f8a73dd47a56', 268: '8ca9018468d7e72db283559814f01f147a7fdfd098571aab6f7413f28b9b501d'}
from math import sin,cos,pi

def unit(v):
    return v/np.maximum(np.linalg.norm(v,axis=-1,keepdims=True),1.e-12)

def marco(x,y,w,h):
    return lambda u,v:(x+u*w,y+v*h)

class Malla:
    def __init__(self,mapa):
        self.mapa=mapa
        self.P=[];self.T=[];self.U=[];self.B=[];self.W=[]
        self.uniones=[];self.zonas={};self.anclas={}
    def zona(self,name):
        if name in self.zonas:raise KeyError(name)
        self.zonas[name]=[len(self.P),len(self.T)]
    def punto(self,p,uv,b):
        if isinstance(b,str):b=(b,1.)
        self.P.append(p);self.U.append(uv);self.B.append(b[0]);self.W.append(b[1])
        return len(self.P)-1
    def piel(self,rows,uv,huesos,vs=None,tapas=(True,True),anclas=None):
        """Anillos sin repetición. Se abre la costura UV al construir las ventanas."""
        n=len(rows[0]); inds=[]
        if vs is None:vs=np.linspace(0,1,len(rows))
        if isinstance(huesos,str):huesos=[huesos]*len(rows)
        rows=np.array(rows,dtype=float)
        if not (len(rows)==len(vs)==len(huesos) and len(rows)>=2):raise ValueError('Perfil incompleto')
        for k,r in enumerate(rows):
            fila=[]
            for j in range(n+1):
                u=uv(j/n,vs[k])
                b=huesos[k] if not callable(huesos[k]) else huesos[k](j%n)
                fila.append(self.punto(r[j%n],u,b))
            self.uniones.append((fila[0],fila[-1]))
            inds.append(fila)
        normal=np.cross(rows[0,1]-rows[0,0],rows[1,0]-rows[0,0])
        inv=normal@(rows[0,0]-rows[0].mean(0))<0
        def tri(a,b,c):
            self.T.append((a,c,b) if inv else (a,b,c))
        for a,b in zip(inds,inds[1:]):
            for j in range(n):
                tri(a[j],a[j+1],b[j]);tri(b[j],a[j+1],b[j+1])
        for k,d in ((0,-1),(-1,1)):
            if not tapas[k]:continue
            u,v=uv(.5,vs[k])
            h=huesos[k]
            ix=self.punto(rows[k].mean(0),(u,v+2*d),h if not callable(h) else h(0))
            for j in range(n):
                if k==0:tri(ix,inds[k][j+1],inds[k][j])
                else:tri(ix,inds[k][j],inds[k][j+1])
        for key,k in (anclas or {}).items():self.anclas[key]=inds[k][:-1]
        return inds
    def tubo(self,p,rad,hueso,uv,n=7,eje=(0.,0.,1.),vs=None,tapas=(True,True),aspecto=1.):
        """Transporte paralelo para que la costura no salte al cambiar de dirección."""
        p=np.asarray(p,float)
        tang=unit(np.gradient(p,axis=0))
        rings=[];a=np.array(eje,float)
        for i,(c,t,r) in enumerate(zip(p,tang,rad)):
            if abs(a@t)>.98:a=np.eye(3)[np.argmin(abs(t))]
            a=unit(a-(a@t)*t);b=np.cross(t,a)
            rings.append([c+r*(cos(th)*a+sin(th)*b*aspecto) for th in ang(n)])
        return self.piel(rings,uv,hueso,vs,tapas)
    def cerrar(self):
        P=np.asarray(self.P,float);T=np.asarray(self.T,int);U=np.array(self.U,float)/256
        if not (np.isfinite(P).all() and U.min()>0 and U.max()<1):
            raise ValueError((self.mapa,U.min(),U.max()))
        a,b,c=P[T].transpose(1,0,2); norm=np.cross(b-a,c-a)
        if (np.linalg.norm(norm,axis=1)<1e-8).any():raise ValueError('Triángulo geométrico nulo en '+self.mapa)
        N=np.zeros_like(P)
        for j in range(3):np.add.at(N,T[:,j],unit(norm))
        for i,j in self.uniones:N[i]=N[j]=N[i]+N[j]
        N=unit(N)
        if np.linalg.norm(N,axis=1).min()<.99:raise ValueError('Normal vacía')
        return dict(P=P,N=N,UV=U,tris=T,bones=self.B,pesos=np.array(self.W),
                    zonas=self.zonas,anclas=self.anclas,mapa=self.mapa)

def ang(n):
    return [2*pi*(j/n-.5) for j in range(n)]

def anillo(y,x,z,n=16,cx=0,cz=0,ex=1,fn=None):
    def power(v):return np.sign(v)*abs(v)**ex
    ring=[]
    for a in ang(n):
        X,Y,Z=x*power(sin(a)),y,z*power(cos(a))
        if fn:X,Y,Z=fn(X,Y,Z,a)
        ring.append((X+cx,Y,Z+cz))
    return np.array(ring)
def curva(ctrl,num):
    a,b,c,d=np.asarray(ctrl,float)
    return np.array([a*(1-t)**3+3*b*t*(1-t)**2+3*c*t*t*(1-t)+d*t**3 for t in np.linspace(0,1,num)])

def vertical(m,n,perfil,uv,hueso,tapas=(True,True),ex=1):
    return m.piel([anillo(y,x,z,n,cx,cz,ex) for y,x,z,cx,cz in perfil],uv,hueso,tapas=tapas)
CORTE=[
 ('cima',(-.41,6.83,.148),(-.58,7.833,.20),(.298,8.807,-.986),(1.148,8.975,-1.556),.492),
 ('ala',(-.118,7.04,.156),(.216,8.125,.023),(1.356,8.641,-.866),(2.399,7.961,-1.475),.604),
 ('brisa',(.293,6.899,.022),(.886,7.667,.021),(2.061,7.699,-.856),(2.517,6.57,-1.742),.561),
 ('sien',(.402,6.589,-.106),(1.108,7.098,-.326),(1.626,6.786,-1.216),(1.926,6.074,-1.798),.42),
 ('contrapunta',(-.421,6.712,.136),(-1.003,7.13,-.081),(-1.018,8.124,-.732),(-.672,8.669,-1.21),.405),
 ('remolino',(-.613,6.592,.146),(-1.176,7.116,.201),(-1.205,7.517,-.604),(-1.28,7.996,-1.006),.314),
 ('nuca',(.03,6.211,-.544),(.08,6.551,-1.23),(-.115,7.047,-1.776),(-.036,7.49,-2.131),.453),
 ('cresta',(-.27,6.902,-.479),(-.105,7.475,-1.396),(.13,8.166,-1.711),(.491,8.733,-2.059),.484),
 ('fleco_izq',(.097,6.871,.929),(-.451,7.761,1.191),(-1.046,7.232,1.349),(-.578,6.166,1.176),.293),
 ('fleco_der',(-.039,6.876,.902),(.174,7.744,1.206),(1.217,7.482,1.385),(.356,6.098,1.179),.303),
 ('raya',(-.027,6.814,.592),(-.094,7.588,1.013),(.341,8.097,.61),(.852,8.104,.04),.34),
 ('temporal',(-.64,6.462,.197),(-1.084,6.911,.417),(-1.302,6.851,.322),(-1.588,6.768,-.253),.276)]
for s,side in [(-1,'d'),(1,'i')]:
    CORTE.extend([
        ('occipital_'+side,(s*.266,6.076,-.50),(s*.668,6.062,-1.087),(s*.937,6.213,-1.471),(s*1.038,6.561,-1.793),.351),
        ('coronilla_'+side,(s*.432,6.576,-.396),(s*.95,6.923,-.999),(s*1.236,7.163,-1.552),(s*1.419,7.596,-2.083),.353)])

# Cierzo. Tres quillas hacia la izquierda y una raya baja a la derecha.
# Los controles nacen dentro del casquete común y se peinan en cada forma.
CIERZO=[
 ('cima',(.23,6.99,.23),(.25,7.99,.47),(-.57,8.29,.17),(-1.28,8.31,-.34),.456),
 ('ala',(-.34,6.77,.16),(-.86,7.70,.47),(-1.72,7.59,.48),(-2.436,7.30,-.126),.504),
 ('brisa',(-.56,6.49,-.13),(-1.349,7.24,-.11),(-1.902,6.97,-.43),(-2.345,6.43,-1.138),.468),
 ('sien',(-.54,6.33,-.286),(-1.126,6.64,-.677),(-1.548,6.19,-1.296),(-1.816,5.75,-1.742),.381),
 ('contrapunta',(.363,6.796,.112),(1.003,7.105,.195),(1.379,7.398,-.50),(1.183,7.76,-1.37),.455),
 ('remolino',(.449,6.45,.107),(1.085,6.71,.19),(1.381,6.95,-.47),(1.586,6.727,-1.14),.348),
 ('nuca',(.01,6.25,-.641),(.271,6.54,-1.231),(.362,6.22,-1.797),(.246,5.759,-2.16),.401),
 ('cresta',(-.21,6.909,-.348),(-.48,7.514,-1.27),(-1.127,7.84,-1.625),(-1.588,7.991,-2.091),.461),
 ('fleco_izq',(.401,6.941,.58),(.046,7.559,1.219),(-.879,7.174,1.251),(-1.284,6.041,.787),.328),
 ('fleco_der',(.353,6.817,.584),(.736,7.22,1.046),(1.027,6.748,.926),(.819,5.97,.816),.216),
 ('raya',(.463,6.772,.558),(.224,7.646,.872),(-.574,7.889,.892),(-1.649,7.835,.396),.391),
 ('temporal',(-.493,6.691,.498),(-1.088,7.004,.698),(-1.426,6.895,.554),(-1.836,6.423,.109),.318)]
for s,side in [(-1,'d'),(1,'i')]:
    CIERZO.extend([
        ('occipital_'+side,(s*.374,6.052,-.467),(s*.672,6.33,-1.12),(s*1.024,6.012,-1.421),(s*1.245,5.607,-1.586),.367),
        ('coronilla_'+side,(s*.468,6.636,-.364),(s*.97,7.178,-.91),(s*1.296,7.217,-1.497),(s*1.663,7.483,-1.864),.42)])

@lru_cache(None)
def alisio(forma,cierzo=False):
    m=Malla('cabello');m.zona('nacimiento')
    rings=[]
    for rx,rz,y,q in [(.845,.883,5.862,1.),(.972,1.05,6.035,.891),
                      (1.014,1.094,6.467,.62),(.953,1.013,6.992,.216),(.56,.706,7.48,0)]:
        row=[]
        for t in ang(16):
            z=cos(t);fr=max(0,z)
            h=y+q*(1.022*fr**.74-.143*fr**18-.392*max(0,-z)+.019*sin(5*t))
            zz=rz-(.212*z*z if q==1 and z<0 else 0)
            row.append((rx*np.sign(sin(t))*abs(sin(t))**.81,h,zz*np.sign(z)*abs(z)**.822-.051+.171*fr))
        rings.append(row)
    m.piel(rings,marco(5,6,246,52),'HEAD')
    for s,side in ((1,'i'),(-1,'d')):
        m.zona('patilla_'+side)
        m.tubo([(s*.81,6.555,.455),(s*.892,6.24,.553),(s*.816,5.808,.626)],
               [.182,.138,.016],'HEAD',marco(24,7,85,47),5)
    for k,(nombre,*ctrl,radio) in enumerate(CIERZO if cierzo else CORTE):
        m.zona(nombre)
        ctrl=np.array(ctrl,float)
        fleco=nombre.startswith('fleco')
        if forma:
            for j in (1,2,3):
                t=j/3
                if cierzo and fleco:
                    ctrl[j,1]+=t*t*(.493+.26*forma)
                    ctrl[j,0]*=1+.088*t
                    ctrl[j,2]-=.15*t
                elif cierzo and forma==3 and ('occipital' in nombre or 'coronilla' in nombre or nombre in ('nuca','sien','remolino')):
                    ctrl[j,1]-=t*t*(3.74 if 'coronilla' in nombre else 3.24)
                    ctrl[j,2]-=t*(1.46 if 'coronilla' in nombre else 1.72)
                    ctrl[j,0]*=1+.243*t
                elif cierzo:
                    ctrl[j,1]+=t*(.918+.293*forma+.24*(k%3))
                    ctrl[j,0]*=1-(.142 if forma==2 else .098)*t
                    ctrl[j,2]-=.24*t
                elif fleco:
                    ctrl[j,0]*=1.18
                    ctrl[j,1]+=t*(.218+.085*forma)
                elif forma==3 and ('occipital' in nombre or 'coronilla' in nombre or nombre in ('nuca','sien')):
                    ctrl[j,1]-=t*t*(3.03 if 'coronilla' in nombre else 3.75)
                    ctrl[j,2]-=t*(1.409 if 'coronilla' in nombre else 1.858)
                    ctrl[j,0]*=1+.286*t
                else:
                    ctrl[j,1]+=(.746+.19*forma+.141*(k%3))*t
                    ctrl[j,0]*=1-.111*t
                    ctrl[j,2]+=.219*t
        # Las secciones centrales son quillas anchas, afiladas en los costados.
        if fleco:perfil=[.674,.925,1.04,.872,.629,.341,.014]
        elif k in (0,1,2,4):perfil=[.731,1.166,.831,.387,.019]
        else:perfil=[.668,1.123,.673,.021]
        ancho=radio*(.899 if forma==2 and k not in (8,9) else 1.)
        camino=curva(ctrl,len(perfil))
        m.tubo(camino,np.array(perfil)*ancho,'HEAD',marco(6,68,244,181),
               6 if len(perfil)>=5 else 5,eje=(0.,0.,1.) if k<6 or k==10 else ((0.,0.,1.) if fleco else (0.,1.,0.)),
               aspecto=.789 if fleco else .914)
    return m.cerrar()
ANCLA=anillo(4.79,.663,.64,16,cz=-.046,ex=.96)
def uvcara(u,v):
    a=2*pi*(u-.5)
    x=128+93*sin(a) if abs(a)<=pi/2 else 128+np.sign(a)*(93+31*(abs(a)*2/pi-1))
    # Se reserva el ángulo inferior izquierdo del mapa para el pabellón.
    if v>=153 and x<98:x=80+(x-4)*18/94
    return x,v

@lru_cache(None)
def rostro(e,roca=False):
    # v de la textura, altura, radios, centro, punta de la nariz, ángulo de mandíbula.
    abrir=[0,.014,.134][e]
    perfil=[
        (24,7.22,.675,.72,-.06,0,0),
        (50,6.94,.873,.945,-.05,0,0),(59,6.55,.944,1.106,-.009,0,0),
        (80,6.284,.965,1.139,.008,.024,0),(96,6.101,.954,1.102,.031,.023,0),
        (117,5.831,.924,1.084,.062,.074,0),(145,5.535,.796,1.034,.112,.227,.008),
        (153,5.439,.746,.975,.166,.043,.027),
        (165,5.404,.718,.912,.248,.043,.039),(177,5.34,.691,.871,.282,0,.065),
        (185,5.265-.44*abrir,.647,.799,.287,0,.095),
        (196,5.185-abrir,.591,.746,.344,0,.132),
        (208,5.095-abrir,.494,.651,.416,0,.164),
        (224,4.981-abrir,.308,.512,.524,0,.205),
        (234,4.932-abrir,.189,.389,.591,0,.232)]
    if roca:
        perfil[3:]=[
            (80,6.284,.978,1.153,.014,.037,0),(96,6.101,.936,1.087,.041,.018,0),
            (117,5.831,.934,1.073,.078,.073,0),(145,5.535,.839,1.018,.142,.237,.01),
            (153,5.441,.796,.955,.206,.047,.03),
            (165,5.395,.762,.919,.265,.041,.041),(177,5.321,.722,.894,.283,.003,.069),
            (185,5.249-.44*abrir,.688,.813,.298,0,.101),
            (196,5.165-abrir,.622,.733,.37,0,.136),
            (208,5.056-abrir,.545,.648,.445,0,.177),
            (224,4.963-abrir,.381,.553,.529,0,.209),
            (234,4.903-abrir,.237,.412,.616,0,.244)]
    # El maxilar se estrecha bajo la boca. La barbilla retrocede hacia el cuello.
    contorno=(1.207,1.231,1.192,1.127,1.117,1.128,1.118,.938) if roca else (1.182,1.217,1.169,1.106,1.096,1.105,1.095,.914)
    rows=[]
    for i,(v,y,rx,rz,z,punta,bis) in enumerate(perfil):
        def cara(x,h,w,a):
            frente=max(0,cos(a))
            nariz=punta*max(0,1-abs(a)/.295)
            nuca=max(0,-cos(a))
            Y=h+bis*(.521*(1-frente)**2.16+nuca*1.553)
            Z=w+nariz+.066*frente**2*(1-frente**9)
            if i>=7:
                Z+=frente**6*(contorno[i-7]-z-(1-frente)*(2.84 if i in (8,9) else 1.65 if i==7 else 1.22)-Z)
            if i>=5:
                Y+=(1-frente)**2*(.026,.075,.105,.105,.103,.108,.122,.125,.129,.114)[i-5]
                Z+=nuca**2*(.019,.078,.073,.052,.04,.027,.02,.012,.005,0)[i-5]
            # Quijada recta, mentón proyectado y canto breve bajo la barbilla.
            if i>=10:
                Y+=(.007,.014,.014,.015,.042)[i-10]*frente**.76
                Y+=(.013,.026,.041,.046,.039)[i-10]*(1-frente)**1.4
                Z-=(.0,.008,.023,.039,.061)[i-10]*(1-frente**6)
            return x*(1-.056*nuca if i>=6 else 1),Y,Z
        rows.append(anillo(y,rx,rz,20,cz=z,ex=.911,fn=cara))
    f=Malla('rostro');f.zona('cejas_ojos_pomulos')
    f.piel(rows[:8],uvcara,'FACE',[r[0] for r in perfil[:8]],(True,False),{'cara':-1})
    h=Malla('rostro');h.zona('mandibula')
    h.piel(rows[7:],uvcara,['HEAD','HEAD','HEAD',('M_JAW',.33),('M_JAW',.89),'M_JAW','M_JAW','M_JAW'],
           [r[0] for r in perfil[7:]],(False,True),{'cara':0})
    for s,side in [(1,'L'),(-1,'R')]:
        h.zona('oreja_'+side)
        # El borde del pabellón se inclina hacia atrás. La concha ocupa una carta propia.
        r=[]
        for x,z,k in [(.776,.014,.79),(.955,.055,1),(1.019,.081,.946),(1.003,.104,.641),(.995,.111,.332)]:
            r.append([(s*(x+.161*k*cos(t)+.093*k*sin(t)),5.958+.357*k*sin(t),z-.239*k*cos(t)-.05*k*sin(t)) for t in ang(8)])
        base=len(h.P)
        h.piel(r,marco(7,239,66,13),'HEAD',tapas=(True,True))
        for ring,radio in enumerate((.69,1.,.823,.614,.277)):
            for idx,a in enumerate(ang(8)+[ang(8)[0]]):
                h.U[base+ring*9+idx]=(41-34*radio*cos(a),204-44*radio*sin(a))
        h.U[-2]=(41,202);h.U[-1]=(41,204)
    # Las dos mitades comparten exactamente la normal y el centro de giro de la cara.
    top,bot=f.cerrar(),h.cerrar()
    # Un solo corte de luz continuo, independiente de la triangulación de la nariz.
    for i,caida in enumerate([0.,0.,.125,.066,.015,-.054,-.118,-.148,-.196,-.252,-.346,-.487,-.71,-1.,-1.57]):
        if i<2:continue
        pieza=top if i<=7 else bot
        off=(i if i<=7 else i-7)*21
        for j in range(5,16):
            a=ang(20)[j]
            pieza['N'][off+j]=unit((sin(a),caida,cos(a)))
            if i==7:bot['N'][j]=pieza['N'][off+j]
    u,v=top['anclas']['cara'],bot['anclas']['cara']
    a=np.array(u+[u[0]+20]);b=np.array(v+[v[0]+20])
    nn=top['N'][a]+bot['N'][b];nn/=np.linalg.norm(nn,axis=1)[:,None]
    top['N'][a]=bot['N'][b]=nn
    return top,bot

# Cuatro puntos de control por mechón y sección máxima. Son perfiles propios.

def pelo(corte,forma):
    corte=corte.removesuffix('_roca')
    if corte not in ('alisio','cierzo'):
        raise ValueError('Corte no publicado')
    return alisio(forma,corte=='cierzo')
cabeza=SimpleNamespace(rostro=rostro,pelo=pelo)
@lru_cache(None)
def tronco(peto):
    m=Malla('tronco');arm=peto=='marfil'
    m.zona('cuello')
    m.piel([anillo(5.769,.595,.595,cz=-.133),anillo(5.27,.618,.592,cz=-.074),ANCLA],
           marco(78,5,101,32),[('HEAD',.80),('HEAD',.36),'NECK'],tapas=(True,False),anclas={'cuello_alto':-1})
    m.zona('coraza' if arm else 'torax')
    rows=[ANCLA];vs=[0]
    # v,y, radio lateral, profundidad, desplazamiento anterior
    for v,y,rx,rz,z in [
        (.091,4.622,1.298,.966,-.053),(.17,4.397,1.951,1.155,-.054),
        (.265,3.988,2.132,1.237,.003),(.357,3.492,2.123,1.335,.053),
        (.439,3.10,1.863,1.264,.025),(.493,2.919,1.778,1.157,-.025),
        (.576,2.481,1.6,1.127,-.043),(.667,2.029,1.43,1.079,-.036),
        (.793,1.39,1.329,1.008,.005),(.899,.859,1.268,.963,.027),
        (.982,.481,1.247,.927,.022),(1,.236,1.231,.89,0)]:
        def figura(x,h,w,a):
            f=max(0,cos(a));lat=abs(sin(a))
            if .26<=v<.5:
                w+=f**2*(.079-.13*f**21) if not arm else f*.063
                h+=.118*(f**17+lat**6)*(1 if v>.35 else .33)
            if not arm:
                if v>=.49:
                    w+=.071*f**5-.072*f**39
                    w-=.048*max(0,-cos(a))**4
                if .245<v<.45:w+=.031*f**2
                if .49<v<.8:x*=1.028
            if v<.26:h-=.119*f**6
            if arm and v>.46:h-=.087*f**10
            if arm:
                if .16<=v<.49:x*=.962
                if .12<v<.28:h+=.079
                if .43<v<.69:w+=.084*f**6
                if .52<v<.79:x+=x*.042
            return x,h,w
        extra=.093 if arm else 0
        rows.append(anillo(y,rx+extra,rz+extra,cz=z,ex=.897,fn=figura));vs.append(v)
    bs=['NECK',('NECK',.33),'CHEST','CHEST','CHEST','CHEST',('CHEST',.93),('CHEST',.63),
        ('CHEST',.221),('STMC',.82),('STMC',.37),'WAIST','WAIST']
    if arm:
        rows,vs,bs=rows[:-1],vs[:-1],bs[:-1]
    m.piel(rows,lambda u,v:(5+246*abs(2*u-1),44+204*v),bs,vs,(False,True),{'cuello_bajo':0})
    if arm:
        m.zona('cuello_marfil')
        rr=[]
        for r,y in [(.795,4.48),(.82,4.941),(.735,4.931)]:
            rr.append(anillo(y,r,r*.973,n=12,cz=-.069,fn=lambda x,h,z,a:(x,h-.163*max(0,cos(a))**2,z)))
        m.piel(rr,marco(7,6,64,28),('CHEST'),tapas=(False,False))
        for s in (-1,1):
            m.zona('sisa_'+str(s))
            # Cinta de tela que perfila el hueco, con el canto levantado en medio.
            borde=[]
            # El canto cubre el deltoides incluso cuando el brazo baja a reposo.
            seccion=[(1.479,2.941,0.786),
                     (1.756,3.564,1.102),
                     (1.766,4.201,1.034),
                     (1.724,4.624,0.582),
                     (1.724,4.623,-0.566),
                     (1.766,4.19,-1.036),
                     (1.756,3.622,-1.116),
                     (1.498,2.972,-0.768)]
            for k,(x,y,z) in enumerate(seccion):
                fila=[]
                for j,q in enumerate([-.17,0,.113]):
                    h=.06 if j==1 else (-.064 if j==0 else -.015)
                    y0=y+(.018+.4*h-(.112 if j==0 else .04 if j==2 else 0) if k in (3,4) else 0.)
                    fila.append(m.punto((s*(x+q),y0,z+np.sign(z)*h*.762),
                                        (7+34*k,222+14*j),'CHEST'))
                if borde:
                    a=borde[-1];b=fila
                    for j in range(2):
                        for t in ((a[j],a[j+1],b[j]),(b[j],a[j+1],b[j+1])):
                            m.T.append(t if s==1 else t[::-1])
                borde.append(fila)
            m.zona('broche_'+str(s))
            # Su base penetra el peto y la cresta recorta el contorno.
            m.tubo([(s*.889,4.101,.895),(s*.92,4.174,1.219),(s*.937,4.219,1.31)],
                   [.229,.201,.026],'CHEST',marco(186,6,59,28),4,eje=(0.,1.,0.))
    r=m.cerrar()
    a,b=[r['anclas'][k] for k in ('cuello_alto','cuello_bajo')]
    for i,j in zip(a+[a[0]+16],b+[b[0]+16]):
        normal=r['N'][i]+r['N'][j]
        r['N'][i]=r['N'][j]=normal/np.linalg.norm(normal)
    return r

@lru_cache(None)
def brazos(guante):
    m=Malla('brazo')
    for s,side in [(1,'L'),(-1,'R')]:
        m.zona('brazo_'+side)
        # Eje en T. En el anillo frontal de UV se mira hacia +Z.
        perfil=[(1.305,.635,.606,.042,.00),(1.836,.882,.872,.121,.061),(2.109,1.016,.944,.167,.129),
                (2.281,1.037,.951,.109,.167),
                (2.515,.969,.919,.077,.212),(2.879,.769,.792,.016,.264),
                (3.222,.724,.789,.001,.338),(3.651,.691,.712,-.052,.418),
                (4.032,.561,.598,-.072,.502),(4.30,.491,.517,-.008,.559),
                (4.623,.587,.551,-.043,.611),(4.905,.636,.656,-.042,.662)]
        if guante=='brazales':
            perfil.pop()
            perfil+=[(4.767,.589,.601,-.02,.667),(4.813,.663,.704,-.025,.685),(5.014,.684,.728,-.027,.736),
                      (5.101,.587,.62,-.026,.762),(6.16,.429,.452,.004,.899),
                      (6.292,.486,.498,.008,.921),(6.544,.481,.473,.002,.964),(6.72,.376,.363,.0,1.)]
        else:
            perfil+=[(5.185,.634,.62,-.065,.736),(5.764,.452,.486,-.057,.835),
                      (6.258,.34,.373,.002,.928),(6.71,.313,.349,0,1.)]
        rings=[];vs=[];bs=[]
        for x,ry,rz,off,v in perfil:
            row=[]
            for a in ang(10):
                deltoides=max(0.,1-abs(x-2.633)/.873)
                flexor=max(0.,1-abs(x-3.416)/.763)
                supinador=max(0.,1-abs(x-4.933)/.846)
                y=off+ry*sin(a)
                z=rz*cos(a)
                dx=.038*cos(a)+deltoides*(.076*sin(a)-.062*cos(a))
                y-=.162*flexor*max(0.,cos(a))**2
                dx-=.069*deltoides*max(0.,cos(a))**2
                y+=.029*deltoides*sin(a)**3
                z+=.084*flexor+.037*deltoides
                z-=.075*supinador*sin(a)
                if x>4.50 and x<6.45:dx-=.066*sin(a)
                row.append((s*(x+dx),3.933+y,z-.003))
            rings.append(row)
            vs.append(v)
            if x<2.66:bs.append((side+'ARMROT',float(np.clip((x-1.355)/1.16,.106,1))))
            elif x<3.96:bs.append(side+'ARM1')
            else:bs.append((side+'ARM2',float(np.clip(.49+(x-4.3)/.895,.065,1))))
        m.piel(rings,marco(5,6,246,243),bs,vs,anclas={'muneca_'+side:-1})
    return m.cerrar()

@lru_cache(None)
def mano(side,guante,gesto):
    m=Malla('detalle')
    b='L00_'+side+'HAND';s=1 if side=='L' else -1
    def a(x,y,z):
        angulo=.713*min(1,max(0,(x+.125)/.559)) if gesto=='abierta' else .082
        return s*(6.655+x),3.933+y*cos(angulo)-z*sin(angulo),z*cos(angulo)+y*sin(angulo)-.003
    m.zona('palma_'+side)
    rings=[]
    for x,ry,rz,y in [(-.183,.257,.293,0),(.07,.338,.37,.0),(.491,.349,.494,-.024),(.829,.278,.476,-.048)]:
        rings.append([a(x,y+ry*sin(t),rz*cos(t)) for t in ang(8)])
    m.piel(rings,marco(5,6,118,63),b)
    for k,z in enumerate([.373,.125,-.121,-.339]):
        m.zona('dedo_%d_'%k+side)
        largo=[.923,1.006,.913,.749][k]
        r=[.14,.136,.128,.116][k]
        if gesto=='puno' or (gesto=='indice' and k>0):
            p=[a(.713,-.048,z),a(1.051-.046*k,-.079,z),a(1.098-.047*k,-.388,z),a(.821-.038*k,-.617,z),a(.507,-.456,z)]
            rad=[r*1.03,r*1.07,r*.992,r*.918,r*.671]
        else:
            spread=1.186 if gesto=='abierta' else 1.15
            p=[a(.723,-.049,z),a(.82+largo*.338,-.113,z*1.12),
               a(.82+largo*.671,-.267-.031*k,z*spread*.947),a(.82+largo*(.912-.023*k),-.432-.044*k,z*spread)]
            rad=[r*1.028,r*1.014,r*.865,r*.596]
        m.tubo(p,rad,b,marco(132,6,115,63),5,eje=(0,0,1))
    m.zona('pulgar_'+side)
    if gesto=='puno':p=[a(.21,-.121,.24),a(.335,-.39,.453),a(.647,-.549,.41),a(.822,-.581,.178)]
    else:p=[a(.161,-.091,.232),a(.349,-.263,.536),a(.566,-.389,.694),a(.821,-.482,.763)]
    m.tubo(p,[.216,.193,.161,.118],b,marco(132,6,115,63),6,eje=(0,1,0))
    return m.cerrar()

@lru_cache(None)
def piernas(pantalon,botas):
    m=Malla('pierna');largo=pantalon=='petroleo';calzado=botas=='jade'
    m.zona('cintura' if largo else 'goma')
    r=[]
    for y,x,z in [(.927,1.361,1.11),(.728,1.43,1.147),(.07,1.563,1.172),(-.715,1.66,1.193),
                  (-1.293,1.579,1.01),(-1.986 if largo else -1.69,.759,.651)]:
        r.append(anillo(y,x,z,16,ex=.923,fn=lambda x,h,z,a:(x,h+(sin(a)**4*.37 if h<-.9 else 0),z)))
    m.piel(r,marco(5,6,246,49),[('STMC',.287),('STMC',.166),'WAIST','WAIST','WAIST','WAIST'])
    for s,side in [(1,'L'),(-1,'R')]:
        m.zona(('bombacho_' if largo else 'boxer_')+side)
        if largo:
            perfil=[(.054,.715,.925,.786,0),(-.813,.97,1.184,.896,.086),
                    (-1.82,1.124,1.202,1.021,.197),(-3.356,1.146,1.177,1.061,.331),(-4.086,1.106,1.093,1.07,.428),
                    (-4.685,1.174,1.166,1.112,.499),(-5.189,1.108,1.065,1.118,.558),
                    (-5.566,1.247,1.217,1.109,.627),(-5.96,1.117,1.129,1.134,.704),
                    (-6.471,1.289,1.218,1.109,.765),(-7.098,1.076,1.032,1.041,.823),(-7.344,.668,.72,1.,.839)]
        else:
            perfil=[(-.041,.714,.914,.777,0),(-.89,.898,1.185,.843,.089),(-1.729,.875,1.073,.92,.19),
                    (-2.663,.836,.959,.994,.273),(-2.852,.812,.899,.996,.295),(-2.89,.756,.826,1.,.317),
                    (-3.54,.718,.743,1.003,.381),(-4.272,.529,.576,1.,.466),(-4.754,.514,.568,1.,.514),
                    (-5.239,.568,.598,1.,.567),(-5.982,.721,.785,1.069,.642),(-6.625,.707,.762,1.071,.711),
                    (-7.319,.562,.615,1.043,.819)]
        if calzado:
            perfil+=[(-7.635,.479,.525,1.,.871)]
        else:
            if largo:perfil.extend([(-7.508,.509,.537,1.,.879)])
            perfil.extend([(-8.238,.389,.476,1.,.922),(-8.918,.341,.375,1.,.964),(-9.453,.368,.393,1.,1.)])
        rings=[];vs=[];bs=[]
        for y,rx,rz,x,v in perfil:
            def pliegue(X,Y,Z,a):
                f=.028*cos(5*a+7*v)+.018*sin(3*a+10*v) if largo and .14<v<.81 else 0
                caida=.291*abs(sin(a))-.141*cos(a+.23)+.093*sin(3*a+5*v) if largo and .33<v<.82 else 0
                return X*(1+f),Y+caida,Z*(1+f)
            ring=anillo(y,rx,rz,12,x,-.132 if y<-5.2 else .057,ex=.93,fn=pliegue)
            ring[:,0]*=s
            rings.append(ring);vs.append(v)
            if y>-.94:bs.append((side+'LEGROT',.306 if y>-.45 else .817))
            elif y>-3.6:bs.append(side+'LEG1')
            else:bs.append((side+'LEG2',float(np.clip(.50-(y+4.75)/1.78,.086,1))))
        m.piel(rings,marco(5,64,246,185),bs,vs,anclas={'tobillo_'+side:-1})
    return m.cerrar()

@lru_cache(None)
def pies(botas):
    m=Malla('detalle');calzado=botas=='jade'
    for s,side in [(1,'L'),(-1,'R')]:
        m.zona(('bota_' if calzado else 'pie_')+side)
        if calzado:
            perfil=[(-7.264,.809,.848,-.091,.0),(-7.408,.812,.874,-.083,.062),(-7.587,.762,.794,-.083,.136),
                    (-7.665,.699,.711,-.078,.17),(-8.829,.614,.652,-.04,.52),(-9.107,.632,.679,.051,.591),
                    (-9.316,.594,.714,.106,.651),(-9.563,.596,.863,.26,.697),
                    (-9.751,.612,1.14,.567,.758),(-9.917,.69,1.415,.741,.812),
                    (-10.19,.695,1.506,.76,.884),(-10.229,.71,1.524,.757,.921),(-10.447,.714,1.535,.754,1.)]
        else:
            perfil=[(-9.041,.277,.317,0,.52),(-9.335,.413,.48,.015,.593),(-9.711,.457,.766,.195,.69),
                    (-10.015,.509,.937,.377,.77),(-10.23,.587,1.057,.469,.87),(-10.444,.575,1.068,.474,.985)]
        rings=[];vs=[];bs=[]
        for y,rx,rz,z,v in perfil:
            ring=anillo(y,rx,rz,10,cx=1,cz=z,ex=.784 if y<-9.61 else .945)
            ring[:,0]*=s
            rings.append(ring);vs.append(v)
            if y>-8.9:bs.append(side+'LEG2')
            elif y>-9.77:bs.append((side+'FOOT1',float(np.clip(.5-(y+9.308)/.842,.099,1))))
            else:
                bs.append(lambda j,side=side: (side+'FOOT2',.74) if 4<=j<=6 else side+'FOOT1')
        m.piel(rings,marco(5,77,246,95),bs,vs)
        if not calzado:
            for k,(x,z,r) in enumerate([(-.401,2.119,.165),(-.132,2.044,.125),(.096,1.988,.113),(.299,1.877,.098),(.473,1.792,.091)]):
                m.zona('dedo_pie_%d_'%k+side)
                m.tubo([(s*(1+x*.931),-10.277,1.388),(s*(1+x),-10.309,z)],
                       [r*1.058,r*.824],(side+'FOOT2'),marco(135,9,108,52),4,eje=(0,1,0))
    return m.cerrar()

@lru_cache(None)
def adornos(pantalon,cola):
    m=Malla('detalle')
    if pantalon=='petroleo':
        m.zona('fajin')
        rr=[]
        for y,x,z in [(1.383,1.497,1.231),(1.311,1.497,1.232),(1.014,1.51,1.224),(.739,1.553,1.243),(.653,1.54,1.238)]:
            rr.append(anillo(y,x,z,14,ex=.949,fn=lambda x,h,w,a:(x,h+.018*x,w)))
        m.piel(rr,marco(6,182,142,31),[('STMC',.403),('STMC',.327),('STMC',.146),'WAIST','WAIST'])
        m.zona('lazo')
        m.tubo([(1.099,1.012,.789),(1.146,1.023,1.032),(1.212,1.016,1.132)],[.289,.358,.225],
               'WAIST',marco(6,182,142,31),6,eje=(1,0,0))
        for k in (0,1):
            m.zona('cinta_'+str(k))
            m.tubo([(1.176,.954,1.087),(1.183+.252*k,.19,1.192),(1.183+.443*k,-.831,1.373-.159*k),
                    (1.172+.851*k,-2.467+.796*k,1.409-.468*k)],
                   [.181,.244,.301,.349],['WAIST',('LLEGROT',.186),('LLEGROT',.78),'LLEG1'],
                   marco(156,182,94,31),4,eje=(1,0,0),aspecto=.29)
    if cola=='castana':
        m.zona('cola')
        p=np.vstack([curva([(0,.321,-.952),(.612,.279,-2.417),(1.179,-2.906,-3.951),(2.615,-3.458,-4.154)],8),
                     curva([(2.615,-3.458,-4.154),(3.91,-3.922,-4.368),(4.877,-3.413,-4.913),(5.338,-3.116,-5.172)],7)[1:]])
        m.tubo(p,[.274,.307,.297,.289,.277,.273,.269,.271,.283,.306,.351,.398,.371,.167],
               'WAIST',marco(6,221,244,28),7,eje=(0,0,1))
    return m.cerrar() if m.P else None
cuerpo=SimpleNamespace(tronco=tronco,brazos=brazos,mano=mano,piernas=piernas,pies=pies,adornos=adornos)
from PIL import Image,ImageDraw

def tono(rgb,i):
    if isinstance(rgb,str):rgb=bytes.fromhex(rgb)
    return (*rgb,i*17)
def luz(c,d):
    return (*[max(0,min(i+d,255)) for i in c[:3]],c[3])
TINTA=tono('211422',15);MARRON=tono('6b3027',15);BLANCO=tono('fff9ec',15)
PIEL=tono('e6bd8b',1);JADE=tono('368984',3);TELA=tono('204956',5);SANGRE=tono('c6463b',6)
MARFIL=tono('f0eee3',2);ACERO=tono('3d3544',4);NOCHE=tono('292639',5)
PELO=tono('221f28',4);ORO=tono('ffb627',7)
SOMBRA=tono('c69061',1);BRILLO=tono('f5d8aa',1)
LINEA=tono('562e2a',15)
class Lienzo:
    def __init__(self,color):
        self.img=Image.new('RGBA',(768,768),color);self.d=ImageDraw.Draw(self.img)
    def pol(self,c,*pts):
        self.d.polygon([(round(x*3),round(y*3)) for x,y in pts],c)
    def rect(self,c,x,y,w,h):
        self.d.rectangle((round(3*x),round(3*y),round(3*(x+w)),round(3*(y+h))),c)
    def trazo(self,c,w,*pts):
        self.d.line([(round(3*x),round(3*y)) for x,y in pts],c,round(3*w),joint='curve')
    def oval(self,c,x,y,w,h):
        self.d.ellipse(tuple(round(t*3) for t in (x-w,y-h,x+w,y+h)),c)
    def espejo(self,c,*pts):
        for s in (-1,1):self.pol(c,*[(128+x*s,y) for x,y in pts])
    def fin(self):
        # El remuestreo de los cuatro canales es independiente.
        return np.rint(np.asarray(self.img).reshape(256,3,256,3,4).mean(axis=(1,3))).astype('uint8')

def pabellon(l,u,v,sx,sy,alisio=False):
    # Carta exclusiva de la oreja. La apertura mira hacia la sien.
    tinta=(68,31,16,255)
    medio=(124,68,35,221)
    sombra=(199,140,90,221) if alisio else (214,155,105,221)
    piel=(231,190,140,221) if alisio else (239,202,153,221)
    def p(c,*ps):
        l.d.polygon([(round((u+sx*(x*.00805-.075))*3),round((v+sy*(y*.00944+.048))*3)) for x,y in ps],fill=c)
    p(sombra,(-64,16),(-59,-32),(-19,-77),(18,-61),(49,-33),(56,-12),(31,-21),(-5,-15),(19,2),(54,8),(33,29),(11,34),(28,57),(-6,62),(-35,36))
    p(medio,(-62,0),(-58,-36),(-20,-79),(26,-53),(56,-24),(11,-49),(-17,-70),(-46,-39))
    p(tinta,(-61,9),(-57,-35),(-13,-80),(19,-60),(59,-29),(58,-14),(35,-32),(-13,-72),(-49,-31))
    p(piel,(-22,-47),(15,-42),(54,-18),(32,-20),(5,-25),(-17,-15))
    p(medio,(-36,8),(-14,-16),(14,-19),(52,-8),(31,-13),(-8,-11))
    p(tinta,(47,-16),(20,-23),(-3,-20),(-20,-8),(-25,7),(-8,-13),(17,-17))
    p(tinta,(57,8),(15,0),(-4,-7),(12,6),(49,13),(19,22),(-4,21),(11,25),(34,22))
    p(medio,(-16,17),(-28,29),(-24,50),(-8,53),(10,46),(-16,42),(-21,32))
    p(tinta,(43,14),(6,27),(-12,39),(-9,49),(26,57),(21,68),(17,60),(-14,53),(-18,37),(-4,26))
    p(piel,(33,34),(55,18),(67,16),(46,58),(29,64),(34,53),(5,45))

# Trazos en el plano frontal. Los puntos de cada faceta se proyectan a su propia franja UV.
def parpados(l,xu,yv,iris,roca,tension,cierre,forma=0,alisio=False):
    tinta=(13,8,7,255);carbon=(8,7,10,255);ocre=(88,44,21,221)
    piel=(231,190,140,221) if alisio else (239,202,153,221)
    pliegue=(179,117,67,221);claro=(255,253,248,255)
    iris0=(139,77,32,255) if roca else ((49,22,18,255) if alisio else (32,103,103,255))
    if forma:tono_iris=(16,162,134,255)
    else:tono_iris=iris_tono(iris,iris0,.95)
    color=(255,238,137,255) if forma else (40,22,18,255) if roca else (3,3,4,255)
    q=2.1*tension
    for s in (-1,1):
        def p(c,*ps):
            l.d.polygon([(round((128+s*xu(x))*3),round(yv(y)*3)) for x,y in ps],fill=c)
        def oval(c,x,y,w,h):
            u,v=128+s*xu(x),yv(y)
            wx=xu(x+w)-xu(x)
            hh=(yv(y+h)-yv(y-h))*.5
            l.d.ellipse(tuple(round(z*3) for z in (u-wx,v-hh,u+wx,v+hh)),c)
        alto=29 if alisio else 31
        # Dos cortes. El segundo tiene la ceja quebrada y un párpado más bajo.
        xi=14 if roca else 16
        yi=(61 if roca else 59)+q
        xe=69 if roca else 68
        ye=(alto+5 if roca else alto)+q*.32
        inferior=(68 if roca else 71)-q*.68
        pup=(26 if alisio else 31)+(2 if roca else 0)
        if cierre:
            p(tinta,(12,65),(32,60),(56,55-q),(71,49-q),(59,58),(43,61),(19,67))
            p(ocre,(23,60),(37,55),(55,53),(41,56))
        else:
            p(tinta,(xi-3,yi),(xe,ye),(xe-6,inferior+1),(37,inferior-.2),(xi-1,inferior+.7))
            p(claro,(xi-1,yi+1),(xe-1.7,ye+2),(xe-7,inferior-1.15),(37,inferior-1.9),(xi+.2,inferior-1.25))
            cy=yi-3.1 if roca else yi-3.7
            rw=(6.54 if alisio else 7.05)-tension*.68
            rh=(7.43 if roca else 7.92)-tension
            oval(carbon,pup,cy,rw,rh)
            if forma or any(iris):
                oval(tono_iris,pup,cy,rw-1.35,rh-1.4)
                if not forma:oval(carbon,pup,cy-1.3,4.35,rh-2.25)
            p(piel,(xi-1,yi),(xe,ye),(xe,11),(xi,23))
        p(pliegue,(4,61+q),(8,46),(12,57+q),(11,65+q),(8,64+q))
        if roca:
            arcos=[(4,55+q),(9,56+q),(34,40),(54,26),(66,22),(74,34),(62,35),(46,45),(25,57+q),(11,65+q),(5,65+q)]
            centro=[(6,59+q),(10,60+q),(35,42),(54,28),(65,24),(71,32),(60,33),(29,52+q),(10,63+q),(6,63+q)]
        else:
            arcos=[(4,53+q),(9,56+q),(36,35),(55,23),(66,19),(74,32),(62,34),(41,44),(12,64+q),(6,64+q)]
            centro=[(7,58+q),(10,59+q),(36,37),(56,25),(65,21),(71,30),(60,32),(38,45),(12,61+q),(7,62+q)]
        # Las tres formas de este CaC conservan la ceja rubia de la ficha de diseño.
        p(carbon if forma else tinta,*arcos)
        p(color,*centro)
        if not forma:
            y=23 if roca else 19
            for n in (0,3.6):
                p(color,(67+n,y),(69+n,y),(78+n,y+13),(76+n,y+13))
        if not cierre:
            p(carbon,(xi-4,yi-1),(xe+1,ye-1),(xe,ye+1.5),(xi,yi+2),(xi-2,yi+5))
        # Trazo interior de ceño y par de incisiones, finas y desiguales.
        p(ocre,(1,55+q),(2.5,59+q),(2.4,65+q),(1,65+q))
        p(ocre,(4,52+q),(6,61+q),(4,64+q))
        p(ocre,(13,80.8-q),(24,75.2-q),(42,74.9-q),(54,76.4-q),(34,76.4-q),(25,77.2-q))
        p(ocre,(18,84.5-q),(30,79.3-q),(46,78.4-q),(57,80.8-q),(37,80.2-q),(30,81.1-q))
        p((122,73,41,221),(28,86.5-q),(40,82.5-q),(53,83.8-q),(41,84.1-q))
        if tension or roca:
            p(ocre,(6,48+q),(13,39+q),(24,31),(15,39+q))
        if alisio:
            if roca:
                p((34,128,121,221),(40,84),(64,79),(52,84),(56,86),(38,91),(46,86))
            else:
                p((255,211,79,221),(40,84),(66,79),(62,83),(41,89))
        elif s==1:
            if roca:
                p((139,63,38,221),(46,82),(61,75),(51,85),(56,84),(48,90),(50,85))
            else:
                p((162,64,43,221),(45,86),(61,77),(56,83))
                p((162,64,43,221),(51,89),(66,80),(63,85))
    # Puente fino y plano corto de la nariz.
    def nariz(c,*ps):
        l.d.polygon([(round((128+xu(x))*3),round(yv(y)*3)) for x,y in ps],fill=c)
    nariz((166,106,65,221),(-10,97),(9.5,97),(0,104))
    nariz((181,126,77,221),(1,88),(2,95),(4,97),(1,96))
    nariz(ocre,(-10,97),(-6,97),(0,104),(-6,101))
    nariz(ocre,(8,97),(10,97),(0,104),(6,98))

@lru_cache(None)
def cara(e,forma,ojos='normal',iris=(0,0,0),roca=False):
    l=Lienzo((*PIEL[:3],221));p=l.pol
    def uv(y):return np.interp(y,[0,26.6,44.9,71.9,101.5,111.],[59,80,96,117,145,153])
    parpados(l,lambda x:.93*x,uv,iris,roca,(1 if e==1 or ojos=='dano' else -1 if e==2 else 0),ojos!='normal',forma,True)
    lin=(42,20,11,221);cafe=(145,86,52,221)
    pabellon(l,41,204,34,44,True)
    tinta=(36,14,9,255);blanco=(255,254,241,255)
    if e==0:
        if roca:
            p(tinta,(104,175),(115,170),(142,170),(152,175),(143,173),(115,173))
        else:
            p(tinta,(105,176),(110,169),(145,169),(150,176),(144,172),(111,172))
        p(cafe,(116,185),(134,181),(139,184),(131,184))
        p(lin,(118,189),(134,184),(137,186),(129,188))
    elif e==1:
        p(tinta,(104,175),(111,165),(145,165),(152,174),(143,180),(113,180))
        p(blanco,(108,174),(113,167),(143,167),(149,173),(142,178),(114,178))
        p(cafe,(119,189),(130,186),(139,187),(131,188))
    else:
        p(tinta,(100,171),(110,158),(145,158),(155,170),(148,196),(141,203),(116,203),(107,197))
        p((123,20,37,255),(104,172),(151,170),(144,194),(111,194))
        p((230,111,98,255),(110,193),(122,184),(135,184),(145,193))
        p(blanco,(104,169),(112,161),(144,161),(151,169),(145,172),(109,172))
        p(blanco,(111,195),(145,195),(141,200),(116,200))
    return l.fin()

@lru_cache(None)
def pelo(forma):
    # Bandas lisas, con cambio de color y dirección de reflejo al transformarse.
    c=tono('070707',4) if not forma else tono('fff7b2',9)
    d=tono('030303',4) if not forma else tono('edc15b',9)
    br=tono('4a4749',4) if not forma else tono('fffbc8',9)
    l=Lienzo(c)
    for x in range(-9,260,44):
        l.pol(d,(x,2),(x+19,2),(x+30,52),(x+23,32),(x+18,61))
    l.pol(d,(0,65),(32,64),(17,165),(34,256),(0,256))
    l.pol(d,(176,64),(256,64),(256,256),(209,256),(226,168))
    if forma:
        l.pol(br,(74,66),(155,71),(173,251),(141,185),(150,209))
        l.pol(c,(175,102),(194,144),(229,235),(196,192))
        l.pol(d,(12,67),(37,68),(66,216),(44,151))
    else:
        l.pol(br,(57,80),(134,130),(98,118),(136,198),(74,125))
    return l.fin()
@lru_cache(None)
def piernas(largo,t,j,sash):
    l=Lienzo(PIEL)
    if not largo:
        l.rect(NOCHE,0,0,256,122);l.rect(tono('14151f',5),0,0,256,13)
        l.pol(TINTA,(129,16),(131,36),(149,42),(127,47),(101,34),(126,42))
        l.pol(TINTA,(58,71),(129,94),(110,95),(78,91),(96,121),(55,104))
        for x in (65,190):l.rect(j,x-6,12,11,45)
        for x in (182,195):l.rect(j,x,58,7,60)
        l.rect(TINTA,0,112,256,9);l.rect(j,0,114,256,5)
        l.pol(luz(NOCHE,9),(119,19),(170,19),(156,42),(131,39))
        l.pol(luz(NOCHE,7),(99,64),(159,64),(142,109),(122,101))
        l.trazo(TINTA,1.9,(130,14),(129,33),(121,45))
        l.pol(SOMBRA,(0,122),(27,122),(17,146),(48,166),(24,196),(8,183),(0,166))
        l.pol(SOMBRA,(80,121),(107,124),(116,146),(96,152),(99,181),(84,164))
        l.pol(SOMBRA,(183,121),(147,139),(134,156),(161,142),(179,145))
        l.pol(BRILLO,(116,127),(139,127),(128,141))
        l.pol(MARRON,(121,149),(109,155),(110,164),(129,167),(113,161))
        l.pol(BRILLO,(114,157),(125,152),(141,152),(132,157))
        l.pol(SOMBRA,(97,167),(123,174),(138,166),(123,196),(136,232),(110,198))
        l.pol(BRILLO,(142,180),(154,172),(141,216),(139,196))
        l.pol(MARRON,(179,183),(161,208),(161,202))
        l.pol(SOMBRA,(203,163),(233,144),(226,168),(231,185),(202,214))
        l.pol(SOMBRA,(46,161),(76,190),(52,199),(29,184))
    return l.fin()

@lru_cache(None)
def detalle(guante,bota,co,j,sash):
    c=co if guante else PIEL
    l=Lienzo(c)
    # Sombra de contacto en la palma y un solo quiebre en cada falange.
    tinta=ACERO if guante else LINEA
    sombra=luz(c,-33) if guante else SOMBRA
    l.pol(sombra,(5,6),(26,16),(40,47),(20,38),(11,58))
    l.pol(sombra,(59,58),(72,45),(97,46),(83,49))
    l.trazo(tinta,1.25,(19,26),(35,38),(42,51))
    l.trazo(tinta,1.3,(42,41),(53,36),(64,37))
    l.trazo(tinta,1.15,(85,46),(92,44),(101,47))
    l.pol(sombra,(134,5),(151,21),(159,42),(143,66),(130,69))
    l.trazo(tinta,1.25,(142,23),(155,25),(168,23))
    l.trazo(tinta,1.5,(174,37),(188,38),(201,36))
    l.trazo(tinta,1.5,(207,26),(223,25),(233,21))
    l.trazo(tinta,1.2,(202,48),(221,46),(226,48))
    if not guante:
        l.pol(BRILLO,(171,53),(193,52),(194,62),(176,65))
        l.trazo(LINEA,1.25,(172,60),(173,54),(189,53),(194,56))
    if not bota:
        l.rect(PIEL,0,73,256,106);l.rect(SOMBRA,0,160,256,17)
        l.pol(SOMBRA,(88,126),(94,132),(84,139),(110,152),(89,148))
        l.pol(BRILLO,(121,145),(135,142),(147,153))
    return l.fin()

@lru_cache(None)
def rampa():
    a=np.zeros((64,64,4),np.uint8);a[:,:,3]=255
    for i,osc in enumerate([(55,50,45),(55,46,40),(58,57,55),(20,63,59),(21,18,24),
                            (16,26,29),(78,41,26),(52,92,19),(52,36,29)]):
        for x in range(64):
            f=1 if x<23 else .74 if x<34 else .38 if x<43 else 0
            a[4*i:4*i+4,x,:3]=np.rint(np.array(osc)*f)
    # El dorado tiene su propia banda. La sombra conserva el amarillo.
    a[36:44,:34,:3]=(11,47,81)
    for fila in (1,13,14):
        a[4*fila:4*fila+4,:,:3]=0
        corte=38 if fila>=13 else 31
        a[4*fila:4*fila+4,:corte,:3]=(34,48,42)
    return a

def carta_auxiliar(mapa):
    # Son cuatro canales de datos. El cuarto es el índice de luz y nunca premultiplica al RGB.
    c=mapa.reshape(128,2,128,2,4).astype(np.float32)
    rgb=c[:,:,:,:,:3].mean((1,3))
    selector=np.median(c[:,:,:,:,3],axis=(1,3))
    return np.dstack((np.rint(rgb),17*np.rint(selector/17))).astype(np.uint8)

def atlas(p,e,f,colores,iris,pelo_rgb):
    co,j,t,s=[tono(colores[i],c[3]//17) if i<len(colores) and any(colores[i]) else c
              for i,c in enumerate((MARFIL,JADE,TELA,SANGRE))]
    g=p['hombros']=='brazales'
    roca=p['cabeza'].endswith('_roca')
    cabello=pelo(f)
    if not f:
        cabello=matizar(cabello,pelo_rgb,cabello[:,:,3]==68,15)
    return dict(rostro=cara(e,f,iris=iris,roca=roca),cabello=cabello,tronco=coraza(co,j) if p['pectoral']=='marfil' else anatomia(),
                brazo=brazo_b3(g,co,j),pierna=pantalon(t) if p['caderas']=='petroleo' else deportivo(j),
                detalle=accesorios(g,p['botas']=='jade',co,j,s),
                cierre=carta_auxiliar(cara(e,f,'cierre',roca=roca)),dano=carta_auxiliar(cara(e,f,'dano',roca=roca)),luz=rampa())
def arco(a,b,c,d):
    return [tuple(x) for x in curva((a,b,c,d),22)]

def pincel(l,c,a,b,d,e,grosor):
    p=curva([a,b,d,e],21)
    n=np.gradient(p,axis=0)
    n=np.column_stack((-n[:,1],n[:,0]))/np.maximum(np.linalg.norm(n,axis=1)[:,None],1.e-5)
    n*=(grosor*.55*np.sin(np.linspace(.05,3.10,21))**.61)[:,None]
    l.pol(c,*list(p+n),*list((p-n)[::-1]))

@lru_cache(None)
def coraza(c,j):
    l=Lienzo(c)
    d=luz(c,-33);s=luz(c,-65);hi=luz(c,13);neg=tono('292530',15)
    l.rect(PIEL,72,0,110,40)
    l.pol(SOMBRA,(77,0),(131,23),(145,0),(177,6),(176,35),(80,35))
    l.rect(c,0,0,72,40)
    l.rect(d,0,9,72,9);l.rect(s,0,28,72,8)
    l.trazo(neg,1.8,(1,19),(70,19))
    l.rect(j,0,32,72,7)
    l.rect(tono('dc701e',6),184,0,72,39)
    l.pol(tono('ffbc50',7),(186,2),(220,2),(219,35))
    l.pol(tono('a13a15',6),(222,0),(246,28),(222,37))
    l.rect(c,0,40,256,216)
    l.pol(d,(75,41),(161,41),(156,89),(177,137),(141,170),(146,208),(83,210),(74,175),(84,144))
    l.pol(s,(85,94),(111,86),(154,130),(153,180),(131,202),(91,180),(61,159),(74,145))
    l.pol(hi,(8,71),(49,58),(29,77))
    l.pol(neg,(0,53),(78,45),(63,53),(34,58),(0,55))
    l.pol(d,(0,55),(45,54),(63,52),(52,56),(0,60))
    l.pol(d,(4,61),(7,75),(46,53),(6,68))
    # Ribete verde de borde oscuro y broches independientes.
    l.pol(neg,(0,97),(76,74),(90,76),(90,95),(0,119))
    l.pol(j,(0,99),(78,76),(90,78),(90,91),(0,116))
    l.pol(luz(j,-18),(0,113),(80,88),(87,91),(0,116))
    l.pol(luz(j,21),(0,99),(75,78),(39,88))
    l.pol(neg,(256,72),(175,58),(161,65),(175,92),(256,106))
    l.pol(j,(256,74),(175,60),(163,66),(176,90),(256,104))
    l.pol(luz(j,-20),(256,100),(176,86),(176,90),(256,104))
    # Plano pectoral y pastillas centrales en trapecio.
    l.pol(d,(0,133),(17,131),(48,123),(71,115),(94,113),(84,139),(39,159),(0,158))
    l.pol(hi,(3,122),(43,113),(26,122),(13,124))
    l.pol(neg,(0,136),(24,136),(58,128),(89,121),(84,128),(58,141),(35,147),(0,151))
    l.pol(s,(0,142),(38,141),(77,129),(68,140),(34,149),(0,158))
    l.pol(c,(27,146),(50,141),(90,125),(80,148),(58,158))
    l.pol(neg,(35,146),(81,159),(94,167),(80,165),(39,150))
    l.pol(c,(43,152),(62,160),(67,167),(76,187),(65,205),(42,211),(26,183))
    l.pol(d,(44,163),(54,169),(59,190),(41,205),(57,199))
    l.pol(neg,(0,136),(28,136),(47,150),(30,174),(0,174))
    l.pol(s,(0,138),(28,138),(44,150),(28,172),(0,172))
    l.pol(c,(0,139),(27,139),(43,150),(27,169),(0,169))
    l.pol(hi,(0,142),(18,141),(23,144),(0,145))
    l.pol(neg,(0,173),(31,173),(23,203),(0,204))
    l.pol(d,(0,176),(29,176),(22,201),(0,202))
    l.pol(c,(0,176),(27,176),(19,198),(0,198))
    # Espalda sin copia de la placa delantera.
    l.pol(c,(256,110),(201,104),(154,90),(168,143),(194,173),(195,207),(256,231))
    l.pol(d,(255,160),(236,166),(195,155),(169,143),(192,176),(213,185),(253,188))
    l.pol(c,(256,149),(198,141),(179,141),(210,164),(246,169),(256,169))
    l.pol(s,(245,195),(202,181),(191,180),(217,196),(248,201))
    pincel(l,s,(190,144),(207,158),(224,155),(239,156),4.6)
    pincel(l,s,(253,203),(230,197),(215,196),(188,181),2.1)
    l.rect(s,0,207,256,49)
    for x in [80,174]:
        l.pol(neg,(x-8,43),(x+8,43),(x+14,122),(x+13,138),(x-3,105))
        l.pol(c,(x-5,43),(x+6,43),(x+10,118),(x,103))
        l.pol(hi,(x-4,44),(x-2,44),(x+2,104))
    # Banda de la sisa. Ocupa la carta en desuso del faldón inferior.
    l.rect(neg,1,216,254,40);l.rect(c,1,225,254,22);l.rect(hi,1,232,254,8)
    return l.fin()

@lru_cache(None)
def pantalon(t):
    l=Lienzo(t);d=luz(t,-17);s=luz(t,-28);cl=luz(t,12);n=tono('0c1924',5)
    # Pinzas convergentes que arrancan bajo la faja. Parte delantera y trasera.
    for cx in (0,128,256):
        for k in (-1,1):
            l.pol(d,(cx,13),(cx+7*k,14),(cx+2*k,37),(cx+17*k,51),(cx,49))
            l.pol(n,(cx+8*k,10),(cx+12*k,10),(cx+7*k,22),(cx+7*k,16))
            l.pol(n,(cx+20*k,9),(cx+25*k,9),(cx+16*k,25))
            l.pol(s,(cx,43),(cx+19*k,38),(cx+7*k,43),(cx+22*k,49),(cx,49))
        l.trazo(n,1.2,(cx,10),(cx,44))
    l.rect(t,0,52,256,204)
    l.pol(d,(65,63),(92,95),(124,123),(87,102),(59,107))
    l.pol(d,(55,80),(36,106),(15,112),(40,89))
    l.pol(n,(57,78),(105,104),(88,101),(78,93))
    l.pol(n,(64,79),(88,87),(100,87),(82,89))
    l.pol(s,(63,64),(66,105),(39,136),(55,121))
    l.pol(s,(63,95),(97,121),(120,125),(86,120))
    l.pol(luz(t,6),(123,71),(150,66),(176,115),(148,132),(113,115))
    pincel(l,n,(59,82),(76,87),(89,110),(113,126),2.92)
    pincel(l,s,(102,116),(94,107),(81,99),(72,96),3.41)
    l.pol(s,(75,80),(88,89),(124,100),(94,96))
    l.pol(n,(82,88),(116,99),(97,95))
    l.pol(d,(202,72),(224,131),(202,124),(192,101))
    for k in (0,128,256):
        # Caída en U. El quiebro varía entre cara anterior y hueco poplíteo.
        for j,(y,h,ancho) in enumerate([(128,23,48),(151,18,51),(168,17,57),(181,23,51)]):
            if k!=128:y-=12
            if k!=128 and j==1:continue
            x=k+[-4,12,4,-9][j]
            a=(x-ancho,y+(-1 if k!=128 else [4,-5,2,11][j]));b=(x-7,y+h+9)
            c=(x+22,y+h-4);e=(x+ancho,y+[-6,6,-6,-2][j])
            line=arco(a,b,c,e)
            l.pol(d,*line,(x+34,y+h-2),(x+7,y+h+8),(x-26,y+h-1))
            l.pol(s,*line,(x+31,y+h-7),(x-7,y+h+4),(x-29,y+h-5))
            pincel(l,n,a,b,c,e,1.7 if j!=2 else 2.45)
            pincel(l,cl,(x-33,y+7),(x-9,y+h+1),(x+16,y+h-3),(x+37,y+1),2.7)
            if j%2:l.pol(n,(x+ancho-6,y+1),(x+ancho+11,y-7),(x+ancho-14,y+11))
    for x in range(-10,257,32):
        l.pol(s,(x,218),(x+6,196),(x-1,213),(x-14,206))
    l.rect(n,0,218,256,5);l.rect(PIEL,0,223,256,33)
    return l.fin()

@lru_cache(None)
def accesorios(g,b,c,j,rojo):
    a=detalle(g,b,c,j,rojo).copy()
    l=Lienzo(c);d=luz(c,-36);s=luz(c,-72);n=tono('302832',15)
    if g:
        l.pol(ACERO,(69,0),(120,0),(113,58),(92,65),(70,54))
        l.pol(j,(72,0),(117,0),(110,55),(93,61),(73,52))
        l.pol(luz(j,32),(74,11),(82,48),(78,51))
    if b:
        l.rect(c,0,72,256,106)
        l.rect(s,0,73,256,5);l.rect(n,0,87,256,2)
        l.rect(d,0,90,256,5)
        l.espejo(d,(46,90),(97,90),(92,142),(56,163),(63,137))
        l.espejo(luz(c,12),(30,99),(44,96),(18,132))
        l.pol(s,(128,87),(127,126),(131,135),(132,89))
        l.pol(d,(9,121),(65,129),(125,137),(192,123),(218,116),(208,128),(134,143),(58,135))
        pincel(l,ACERO,(48,127),(92,128),(132,148),(201,123),1.6)
        pincel(l,s,(73,132),(114,139),(117,142),(158,139),2.6)
        l.espejo(n,(0,140),(21,142),(39,151),(48,166),(0,171))
        l.espejo(j,(0,142),(20,144),(37,152),(46,166),(0,169))
        l.pol(luz(j,32),(107,154),(128,146),(116,151))
        l.rect(n,0,165,256,14);l.rect(ACERO,0,169,256,5)
    l.rect(rojo,0,178,256,39)
    for i in [180,191,201,211]:
        pincel(l,luz(rojo,-48),(-11,i+3),(21,i-10),(81,i+9),(153,i-5),3.7)
        pincel(l,luz(rojo,27),(29,i+3),(70,i+4),(108,i+3),(152,i-3),1.7)
    l.pol(luz(rojo,-44),(28,199),(138,183),(112,191))
    l.pol(luz(rojo,-61),(148,178),(186,178),(180,202),(164,214),(151,214))
    l.pol(luz(rojo,-56),(224,180),(239,186),(251,213),(236,209))
    l.pol(luz(rojo,27),(206,182),(213,214),(205,202))
    # Pequeñas muescas de color sobre el recorrido de la cola.
    base=tono('794632',8)
    l.rect(base,0,217,256,39)
    for k in range(6):
        y=220+5*k
        for x in range(-12,270,24):
            x=x+(k%2)*13
            l.pol(tono('4a2822',8),(x,y-1),(x+8,y+5),(x+8,y+1),(x+19,y+6),(x+13,y+1),(x+10,y+3))
            l.pol(tono('a36841',8),(x+12,y),(x+21,y+5),(x+15,y+2))
    for k in range(13):
        y=220+k*2
        for x in range(-9,253,41):
            x=x+(k*131+3*x)%29
            l.pol(tono('492925',8),(x,y-1),(x+8,y),(x+2,y),(x+6,y+2))
            l.pol(tono('986040',8),(x+18,y),(x+34,y-1),(x+24,y+1))
    v=l.fin()
    if g:a[:71,67:124]=v[:71,67:124]
    if b:a[73:179]=v[73:179]
    a[179:]=v[179:]
    return a


def suave(a,luces):
    y,x=np.mgrid[:256,:256]
    delta=np.zeros_like(x,float)
    for cx,cy,w,h,l in luces:
        delta+=l*np.exp(-((x-cx)/w)**2-((y-cy)/h)**2)
    a[:,:,:3]=np.clip(a[:,:,:3].astype(float)+delta[:,:,None],0,255).astype('uint8')
    return a

@lru_cache(None)
def brazo_b3(g,c,j):
    l=Lienzo(PIEL)
    d=luz(PIEL,-24);s=luz(PIEL,-43);h=luz(PIEL,14)
    # Cúpula del deltoides y franja estrecha de inserción, sin anillos de color completos.
    l.pol(d,(3,6),(71,9),(83,32),(118,54),(145,56),(160,44),(165,27),(185,49),(158,63),(124,73),(84,91),(7,75))
    l.pol(s,*arco((66,63),(99,48),(124,64),(159,51)),(167,57),(123,66),(94,70))
    pincel(l,LINEA,(83,68),(117,52),(145,66),(174,52),2.65)
    pincel(l,LINEA,(172,61),(181,51),(167,30),(154,17),2.25)
    pincel(l,h,(95,51),(112,20),(146,15),(156,38),4)
    l.pol(PIEL,*arco((88,93),(104,49),(137,69),(171,56)),(169,107),(118,128),(97,105))
    l.pol(d,(78,78),(105,73),(95,92),(107,113),(133,135),(158,127),(142,141),(108,138),(88,120))
    l.pol(s,(91,82),(95,108),(119,133),(135,139),(110,134),(88,108))
    l.pol(d,(161,49),(169,90),(151,127),(161,122),(177,94),(182,61))
    pincel(l,LINEA,(114,61),(81,77),(95,115),(122,134),2.63)
    pincel(l,LINEA,(110,129),(138,149),(152,135),(169,114),2.4)
    pincel(l,LINEA,(155,113),(168,89),(148,68),(162,56),2.74)
    pincel(l,h,(135,78),(150,84),(132,106),(131,119),3.7)
    pincel(l,LINEA,(88,72),(101,62),(111,57),(139,61),2.14)
    pincel(l,s,(152,56),(168,50),(170,45),(163,37),2.24)
    pincel(l,h,(126,83),(106,89),(109,112),(121,122),2.63)
    l.pol(d,(12,44),(39,50),(70,66),(45,69),(21,66),(8,73))
    l.pol(SOMBRA,(27,67),(63,64),(53,111),(47,94),(38,89))
    l.pol(d,(189,40),(232,61),(259,62),(259,74),(236,67),(208,75))
    pincel(l,LINEA,(201,37),(206,63),(239,56),(257,71),2.4)
    pincel(l,LINEA,(10,69),(24,63),(40,53),(51,31),2.4)
    l.pol(d,(186,105),(211,122),(247,135),(240,143),(208,131))
    pincel(l,LINEA,(182,73),(196,129),(215,110),(236,136),2.1)
    pincel(l,LINEA,(8,80),(26,119),(33,134),(64,121),2.1)
    # El cubital se estrecha al llegar al carpo.
    l.pol(d,(5,145),(45,157),(60,179),(79,180),(97,147),(96,183),(138,240),(103,213),(54,204),(14,157))
    l.pol(d,(132,143),(150,128),(166,136),(183,155),(158,142),(159,168))
    l.pol(SOMBRA,(121,134),(138,137),(155,130),(141,142),(163,158))
    l.pol(d,(175,162),(203,141),(225,138),(205,153),(179,195),(146,224))
    pincel(l,LINEA,(97,136),(118,151),(137,140),(155,167),2.7)
    pincel(l,LINEA,(94,144),(69,177),(90,177),(100,199),2.2)
    pincel(l,LINEA,(31,152),(62,162),(56,209),(88,224),1.9)
    pincel(l,LINEA,(208,135),(184,138),(186,170),(174,184),2.2)
    pincel(l,h,(128,151),(139,167),(116,183),(120,194),4)
    if g:
        l.rect(ACERO,0,168,256,88);l.rect(c,0,173,256,75)
        l.rect(luz(c,-33),0,183,256,3);l.rect(ACERO,0,186,256,3)
        l.espejo(luz(c,-25),(53,190),(95,190),(102,223),(71,230),(35,223))
        l.espejo(ACERO,(9,193),(42,198),(36,231),(0,234),(-8,231),(-8,193))
        l.espejo(j,(0,196),(39,200),(32,229),(0,232))
        l.espejo(luz(j,-18),(0,196),(39,200),(32,204),(0,199))
        l.rect(ACERO,0,229,256,3);l.rect(c,0,232,256,15)
        l.rect(luz(c,-34),0,237,256,3);l.rect(ACERO,0,246,256,10)
        l.espejo(luz(c,-32),(119,188),(128,189),(128,230),(125,230))
    return l.fin()

@lru_cache(None)
def anatomia():
    l=Lienzo(PIEL)
    d=luz(PIEL,-24);s=luz(PIEL,-44);hi=luz(PIEL,16)
    l.rect(d,0,0,256,39)
    l.pol(PIEL,(93,0),(117,13),(130,26),(154,6),(167,41),(94,41))
    l.pol(d,(128,35),(136,17),(147,5),(132,36))
    l.trazo(LINEA,1.45,(134,37),(141,21),(149,11))
    l.pol(d,(4,79),(19,49),(24,43),(16,76),(53,73),(70,79),(43,81),(13,82))
    l.pol(s,(4,87),(20,57),(11,80),(20,76))
    l.pol(LINEA,(5,85),(17,63),(11,81),(6,87))
    l.pol(LINEA,(5,84),(17,80),(34,80),(74,77),(41,82),(17,82),(5,87))
    l.pol(d,(4,90),(7,82),(60,81),(78,78),(48,85),(18,84))
    l.pol(hi,(14,87),(58,83),(60,86),(46,87),(37,90))
    # Plano pectoral, pliegue axilar y volumen del oblicuo.
    l.pol(d,(67,73),(88,88),(94,108),(82,144),(67,167),(71,203),(45,213),(31,192),(50,158),(38,130),(63,105))
    l.pol(s,(76,89),(89,132),(67,167),(56,185),(57,149),(66,119))
    l.pol(d,*arco((5,120),(23,126),(55,131),(73,101)),(73,132),(38,147),(2,138))
    l.pol(s,*arco((4,125),(23,131),(55,135),(75,106)),(66,128),(41,136),(4,131))
    pincel(l,LINEA,(4,126),(27,137),(60,134),(77,109),2.75)
    pincel(l,LINEA,(3,125),(6,118),(6,104),(3,96),1.4)
    pincel(l,LINEA,(71,73),(65,82),(76,100),(77,106),1.75)
    for q in (0,1,2):
        y=137+21*q
        w=34-3*q
        l.pol(d,(4,y+2),(16,y),(w,y+1),(w+5,y+9),(w-3,y+21),(6,y+20))
        l.pol(PIEL,(6,y+7),(16,y+2),(w-5,y+2),(w,y+8),(w-6,y+17),(12,y+18),(6,y+16))
        pincel(l,hi,(5,y+7),(13,y+1),(23,y+1),(w,y+5),2.7)
        pincel(l,MARRON,(4,y+17),(13,y+21),(w-2,y+22),(w+3,y+6),1.8)
        l.pol(d,(w+8,y+7),(w+25,y-3),(w+22,y+4),(w+8,y+12))
        l.pol(LINEA,(w+8,y+8),(w+20,y+2),(w+26,y-3),(w+19,y+5))
    l.pol(MARRON,(4,198),(10,194),(7,201))
    pincel(l,LINEA,(5,216),(28,207),(41,201),(49,187),2.4)
    l.pol(d,(10,213),(30,204),(58,186),(41,207),(34,211))
    # Escápulas y línea dorsal. El mapa es simétrico respecto a la columna.
    l.pol(d,(154,96),(183,149),(216,170),(248,190),(230,185),(188,172),(183,204),(157,196))
    l.pol(s,(157,76),(161,122),(183,158),(194,146),(168,131))
    l.pol(d,(245,88),(229,79),(213,75),(183,80),(206,71),(229,66))
    l.pol(d,(177,107),(204,126),(226,129),(243,122),(217,140),(193,134))
    l.pol(d,(253,86),(251,100),(250,120),(247,156),(252,177))
    pincel(l,MARRON,(176,111),(183,117),(203,140),(239,127),2)
    pincel(l,LINEA,(236,74),(227,70),(214,72),(192,77),1.8)
    pincel(l,MARRON,(252,86),(250,131),(253,159),(252,179),1.7)
    pincel(l,MARRON,(185,142),(210,153),(219,174),(241,174),2.1)
    return suave(l.fin(),[(31,100,35,23,15),(25,131,38,11,-14),(13,148,24,17,5),
                  (26,199,30,22,-7),(94,143,21,68,-12),(212,98,23,20,13),(231,159,20,32,8)])


@lru_cache(None)
def deportivo(j):
    a=piernas(False,TELA,j,SANGRE).copy()
    l=Lienzo(PIEL);d=luz(PIEL,-27);s=luz(PIEL,-41)
    # El gemelo es más alto por el exterior. Se estrecha antes del Aquiles.
    for k in (0,256):
        for side in (-1,1):
            def marca(c,*p):
                l.pol(c,*[(k+side*x,y) for x,y in p])
            marca(d,(0,131),(26,137),(19,149),(11,151),(15,167),(24,184),(32,187),(18,197),
                  (9,218),(12,243),(2,232),(0,195),(4,160))
            marca(s,(0,161),(11,157),(17,165),(8,164))
            marca(PIEL,(3,172),(10,169),(21,179),(15,191),(4,198))
            marca(MARRON,(19,177),(25,184),(19,194),(21,184))
            marca(MARRON,(3,199),(14,193),(5,201))
    pincel(l,LINEA,(37,138),(54,156),(29,168),(41,176),1.9)
    pincel(l,MARRON,(212,123),(183,138),(198,154),(187,164),2.1)
    l.pol(d,(157,165),(186,168),(177,194),(153,212),(168,188))
    l.pol(s,(93,125),(114,141),(106,156),(98,162),(111,185),(94,170))
    l.pol(d,(83,174),(93,196),(119,212),(111,230),(109,209))
    pincel(l,MARRON,(96,138),(116,143),(101,153),(111,166),1.8)
    l.pol(d,(128,150),(136,151),(131,156),(126,156))
    a[122:]=np.where((np.asarray(l.fin()[122:])!=PIEL).any(2)[:,:,None],l.fin()[122:],a[122:])
    return suave(a,[(131,136,35,10,9),(135,188,23,29,9),(84,144,36,16,-11),
                    (9,179,21,24,7),(219,174,27,14,9),(119,215,19,25,6)])
def unir(piezas):
    a=0;b=0;z={};anclas={};tri=[];bones=[]
    piezas=[m for m in piezas if m is not None]
    for m in piezas:
        tri.append(m['tris']+a);bones+=m['bones']
        z.update({k:[i+a,j+b] for k,(i,j) in m['zonas'].items()})
        anclas.update({k:[i+a for i in v] for k,v in m['anclas'].items()})
        a+=len(m['P']);b+=len(m['tris'])
    if len(set(m['mapa'] for m in piezas))!=1:raise ValueError('Mapas distintos')
    return dict(mapa=piezas[0]['mapa'],zonas=z,anclas=anclas,bones=bones,tris=np.concatenate(tri),
                **{k:np.concatenate([m[k] for m in piezas]) for k in ('P','N','UV','pesos')})

def modulos(r,f):
    p=r['piezas'];g=p['hombros'];b=p['botas'];v=p['caderas']
    cara,maxilar=cabeza.rostro(r['expresion'],p['cabeza'].endswith('_roca'))
    return dict(rostro=cara,manoL=cuerpo.mano('L',g,'abierta'),manoR=cuerpo.mano('R',g,'abierta'),
                mandibula=maxilar,cabello=cabeza.pelo(p['cabeza'],f),tronco=cuerpo.tronco(p['pectoral']),
                brazo=cuerpo.brazos(g),pierna=cuerpo.piernas(v,b),
                detalle=unir([cuerpo.pies(b),cuerpo.adornos(v,p['cola'])]))

def variante(n,r,f):
    if n.endswith('HAND'):
        lado=n.split('_')[-1][0]
        gesto='puno' if '_L01_' in n else 'indice' if '_L02_' in n else 'abierta'
        return cuerpo.mano(lado,r['piezas']['hombros'],gesto),'detalle',gesto
    if n.endswith('FACE'):
        k='cierre' if '_L01_' in n else 'dano' if any(s in n for s in ('_L04_','_L05_')) else 'rostro'
        return cabeza.rostro(r['expresion'],r['piezas']['cabeza'].endswith('_roca'))[0],k,k
    raise ValueError('Auxiliar no previsto '+n)

def hueso(model,t):
    b=next(i for i,s in enumerate(model.labels) if s.endswith('_FACE')) if t=='FACE' else model.bone(t)
    if b is None:raise ValueError(t)
    return b

def slots(model):
    texs=tb.parse_azt(model.data)[1]
    def libres(tam):
        return [t['idx'] for t in texs if t['w']==t['h']==tam and t['size']==128+tam*tam]
    m=dict(zip(('rostro','cabello','tronco','brazo','pierna','detalle'),libres(256),strict=False))
    m.update(zip(('cierre','dano'),libres(128)));m['luz']=libres(64)[0]
    if len(m)!=9:raise ValueError('Recursos DXT3 insuficientes')
    return m

def listas(data,model,r,f,ix):
    """Sustituye todas las listas rígidas, incluso las caras de dos materiales."""
    out=[];world=model.worlds()
    for nombre,k in sorted(model.variants().items(),key=lambda x:x[1]):
        mesh,mat,gesto=variante(nombre,r,f)
        aw=AwgVertexBuffer._parse(data,awg=k)
        dt=DrawTable(aw)
        if not dt.draws or any(d['prim']!=4 for d in dt.draws):raise ValueError('Formato auxiliar')
        nv=len(mesh['P']);nt=len(mesh['tris'])
        if nv>aw.n or nt*3>aw.n_ib:
            aw=aw.grow(max(aw.n,nv),max(aw.n_ib,nt*3))
            dt=DrawTable(aw)
        inv=np.linalg.inv(world[hueso(model,mesh['bones'][0])])
        v=np.frombuffer(aw.data,dtype=aw.window_struct().dtype,offset=aw.vb0,count=nv)
        v['pos']=mesh['P']@inv[:3,:3].T+inv[:3,3]
        v['nrm']=mesh['N']@inv[:3,:3].T;v['uv']=mesh['UV']
        v['w']=1;v['bone']=0
        v['marker']=int.from_bytes(AwgVertexBuffer.pack_window(dict(pos=(0,0,0),w=1,bone=0,nrm=(0,0,1),uv=(0,0)))[32:36],'big')
        ib=np.frombuffer(aw.data,dtype='>u2',offset=aw.ib_abs,count=nt*3)
        ib[:]=mesh['tris'].ravel()
        for i,d in enumerate(dt.draws):
            dt.set_range(d,0,nv,0,nt if i==0 else 0)
            dt.set_material(d['material'],tex=ix[mat],ramp=ix['luz'],flags=(437,10685))
        data=bytes(aw.data)
        out.append(dict(awg=k,nombre=nombre,gesto=gesto,vertices=nv,triangulos=nt,textura=ix[mat]))
    if len(out)!=model.avb.n_awg-1:raise ValueError('Quedan auxiliares sin sustituir')
    return data,out
def armar(amb,r,f,colores,iris,pelo_rgb):
    model=mr.Model(amb)
    mods=modulos(r,f)
    maps=atlas(r['piezas'],r['expresion'],f,colores,iris,pelo_rgb)
    ix=slots(model)
    draws=model.table.draws;used=set();jobs=[];indices={};anclas={};base=0
    for name,q in mods.items():
        if name in ('rostro','manoL','manoR'):
            host=next(i for i,d in enumerate(draws) if d['prim']==4 and d['group_bone']==hueso(model,q['bones'][0]))
        else:
            host=max((i for i,d in enumerate(draws) if d['prim']==5 and d['material'] not in used
                      and model.mats[d['material']]['flags']==(437,10685)),key=lambda i:draws[i]['B'][1])
        used.add(draws[host]['material'])
        tex=q['mapa']
        indice={b:hueso(model,b) for b in set(q['bones'])}
        jobs.append(dict(host=host,zona=name,quitar=np.full(len(model.tris),not jobs,bool),
                         prim_destino=draws[host]['prim'],rgba=maps[tex],tex_destino=ix[tex],rampa=ix['luz'],
                         bones=np.array([indice[t] for t in q['bones']]),**{k:q[k] for k in ('P','N','UV','tris')}))
        indices[name]=[base,len(q['P'])]
        for k,v in q['anclas'].items():anclas[name+'.'+k]=[base+x for x in v]
        base+=len(q['P'])
    if base>3261:raise ValueError('Ventanas '+str(base))
    data,report=ir.injertar_ropa_multi(bytes(model.data),model,jobs,presupuesto=3261)
    av=AwgVertexBuffer._parse(data)
    dt=DrawTable(av)
    for job in jobs:
        mi=draws[job['host']]['material']
        dt.set_material(mi,tex=job['tex_destino'],ramp=ix['luz'],flags=(437,10685))
    pesos=np.concatenate([q['pesos'] for q in mods.values()])
    np.frombuffer(av.data,dtype=av.window_struct().dtype,offset=av.vb0,count=base)['w']=pesos
    for k in ('luz','cierre','dano'):ir._escribir_textura(av.data,ix[k],maps[k])
    data,aux=listas(bytes(av.data),model,r,f,ix)
    report.update(anfitrion=0,fid=FID[f],forma=f,origen=ORIGEN[FID[f]],atlas=ix,indices=indices,auxiliares=aux,
                  mezcla=int((pesos<1).sum()),anclas=anclas,triangulos=sum(len(q['tris']) for q in mods.values()),
                  id=clave(r),mod20=codigo(r),receta=r,ids=dict(cabeza=3200,cuerpo=3240),amb=sha(data))
    return data,report
