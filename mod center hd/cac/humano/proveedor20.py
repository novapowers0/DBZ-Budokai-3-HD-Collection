# mod20v1 humano 9096616d9330d61ea1ebedbaea9fec97f2b854480476fe34298fec7ab3665bfb ninguno oleaje ascua brisa ninguno_roca oleaje_roca ascua_roca brisa_roca ninguno cruzado veloz ninguno marfil combate vendas ninguno pliegues corto ninguno ninguno altas bajas 0 1 2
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

OPCIONES = {'pelo': ['ninguno', 'oleaje', 'ascua', 'brisa'], 'torso': ['ninguno', 'cruzado', 'veloz'], 'guantes': ['ninguno', 'marfil', 'combate', 'vendas'], 'pantalon': ['ninguno', 'pliegues', 'corto'], 'botas': ['ninguno', 'altas', 'bajas']}
def codigo(r):
    return ''.join(str(v.index(r['piezas'][k])) for k, v in OPCIONES.items())
from math import sin,cos,pi,sqrt
from functools import lru_cache
import numpy as np
TAU=2*pi
def unit(v):
    a=np.asarray(v,float)
    return a/np.maximum(np.linalg.norm(a,axis=-1,keepdims=True),1e-10)
def ang(j,n):
    return TAU*((j%n)/n-.5)
def seno(t):
    return np.sign(t)*abs(t)**.81
def reco(npuntos,func):
    return [func(ang(j,npuntos)) for j in range(npuntos)]
def unir(*partes):
    partes=[p for p in partes if p is not None]
    out={k:np.concatenate([p[k] for p in partes]) for k in ('P','N','UV','b','w','zona')}
    off=0;t=[]
    for p in partes:
        t.append(p['tris']+off)
        off+=len(p['P'])
    out['tris']=np.vstack(t)
    return out
def corte(p,sel):
    ts=p['tris'][sel]
    ids,remap=np.unique(ts,return_inverse=True)
    return dict({k:p[k][ids] for k in p if k!='tris'},tris=remap.reshape(-1,3))
def manto(nombre,rows,pesos,rect=(3,3,253,253),v=None,tapas=(False,False),u=None,uv2=None):
    """Secciones transversales con duplicación de UV y normales soldadas en la costura."""
    r=np.asarray(rows,float)
    h,n=r.shape[:2]
    x,y,X,Y=rect
    u=np.array(u if u is not None else np.linspace(x,X,n+1))
    v=np.array(v if v is not None else np.linspace(y,Y,h))
    if isinstance(pesos,str):pesos=[pesos]*h
    bones,ws=[],[]
    for b in pesos:
        label,w=(b,1.) if isinstance(b,str) else b
        bones.extend([label]*(n+1));ws.extend([w]*(n+1))
    P=np.concatenate([r,r[:,:1]],1).reshape(-1,3).tolist()
    uv=np.stack(np.meshgrid(u,v),axis=-1).reshape(-1,2).tolist() if uv2 is None else uv2
    t=[]
    for i in range(h-1):
        for j in range(n):
            a=i*(n+1)+j;c=a+n+1
            t.extend([(a,c,a+1),(a+1,c,c+1)])
    pts=np.array(P);a,b,c=pts[t].transpose(1,0,2)
    d=np.cross(b-a,c-a)
    axis=(r.mean(1)[:-1]+r.mean(1)[1:])*.5
    flip=np.sum(d*((a+b+c)/3-np.repeat(axis,2*n,axis=0)))<0
    for i,yes in enumerate(tapas):
        if not yes:continue
        row=(h-1)*i;off=row*(n+1);center=len(P)
        P.append(r[row].mean(0));bones.append(bones[off]);ws.append(ws[off])
        uv.append([(x+X)/2,v[row]+(1-2*i)*min(abs(v[-1]-v[0])*.06,3)])
        for j in range(n):
            t.append((off+j,off+j+1,center) if i==0 else (off+j+1,off+j,center))
    P=np.array(P);t=np.array(t)
    if flip:t=t[:,[0,2,1]]
    a,b,c=P[t].transpose(1,0,2)
    normals=unit(np.cross(b-a,c-a))
    N=np.zeros_like(P)
    for k in range(3):np.add.at(N,t[:,k],normals)
    for i in range(h):
        j=i*(n+1)
        N[j]=N[j+n]=N[j]+N[j+n]
    return dict(P=P,N=unit(N),tris=t,b=np.asarray(bones),w=np.asarray(ws),UV=np.array(uv)/256,zona=np.full(len(P),nombre))
def trazo(nombre,eje,radios,bones,n,rect,guia=(0,0,1),tapas=(True,True)):
    """Volumen curvado con la misma orientación de la sección en todo el recorrido."""
    eje=np.asarray(eje,float);rows=[]
    for i,(p,rad) in enumerate(zip(eje,radios)):
        dr=unit(eje[min(i+1,len(eje)-1)]-eje[max(0,i-1)])
        a=unit(np.cross(guia,dr));b=np.cross(dr,a)
        if i and np.dot(a,antes)<0:a=-a;b=-b
        antes=a
        x,y=rad if isinstance(rad,tuple) else (rad,rad)
        rows.append(reco(n,lambda t:p+x*a*sin(t)+y*b*cos(t)))
    return manto(nombre,rows,bones,rect,tapas=tapas)

def cuello(t):
    return [.693*sin(t),4.925+.08*(1-cos(t)),.634*cos(t)-.037]
def anclar(p,f,n,normal):
    for j in range(n+1):
        p['N'][f+j]=normal(ang(j,n))
    return p
def normal_cuello(t):return unit([sin(t),.056,cos(t)])
def ecuador(t):
    return [1.32*sin(t),.409+.045*cos(t),.917*cos(t)-.041]
def norm_cinto(t):return unit([sin(t),.018,cos(t)*1.44])
@lru_cache(None)
def torso(k):
    # Escápulas, fosa supraesternal, caja torácica, serrato, oblicuos y cintura.
    tabla=[(4.713,.708,.723,0,'NECK',10),(4.59,1.14,.91,.005,('NECK',.28),24),
      (4.39,1.71,1.06,0,'CHEST',40),(4.12,1.949,1.188,.02,'CHEST',54),
      (3.756,2.025,1.251,.022,'CHEST',73),(3.36,1.963,1.284,.036,'CHEST',94),
      (3.098,1.862,1.218,.023,'CHEST',108),(2.925,1.748,1.097,.013,'CHEST',119),
      (2.675,1.674,1.047,.005,('CHEST',.94),135),(2.363,1.582,1.017,-.011,('CHEST',.49),150),
      (2.102,1.487,.943,-.023,('CHEST',.18),163),(1.786,1.371,.947,-.039,'STMC',178),
      (1.486,1.324,.901,-.035,('STMC',.90),193),(1.201,1.28,.92,-.032,('STMC',.6),211),
      (.88,1.247,.887,-.028,('STMC',.22),225),(.624,1.281,.897,-.021,'WAIST',241)]
    rows=[reco(16,cuello)];bones=['NECK'];vs=[3]
    for i,(y,x,z,o,b,v) in enumerate(tabla):
        def seccion(t):
            c=cos(t);s=sin(t);f=max(c,0);d=max(-c,0)
            pec=max(0,1-abs(y-3.54)/.74)
            ab=max(0,1-abs(y-1.969)/1.21)
            extra=(.115 if k==1 else .029 if k==2 else 0)*min(1,i*.48)
            pliegue=extra*(1.014*sin(5*t+y*5) if i in (8,11,14) else .23*cos(4*t))
            X=(x+extra+pliegue)*s*(1+.08*c*c)
            Z=(z+extra)*c+o+pec*f*f*(.251-.253*f**30)+ab*f**5*(.067-.071*f**28)
            Z-=d**2*(.107-.12*d**30)*max(0,1-abs(y-3.37)/1.57)
            Y=y+.211*s*s*max(0,1-abs(y-4.39)/.69)+(.076*f**25+.116*s*s)*pec
            if k==1:
                # La abertura del brazo y el bajo salen del tronco, sin una esfera sobre el hombro.
                X+=.258*s**5*max(0,1-abs(y-4.14)/.65)
                Y+=.117*s*s*max(0,1-abs(y-4.31)/.36)
                if i in (10,12,14):Y+=.087*sin(t*3+y*3)
            return [X,Y,Z+f*f*max(pliegue,0)]
        rows.append(reco(16,seccion));bones.append(b);vs.append(v)
    rows.append(reco(16,ecuador));bones.append('WAIST');vs.append(253)
    m=manto(['torax','cruzado','veloz'][k],rows,bones,v=vs)
    anclar(m,0,16,normal_cuello);anclar(m,len(m['P'])-17,16,norm_cinto)
    return m

def pulso(s,t):
    return [s*6.655,3.933+.353*sin(t),-.003+.408*cos(t)]
def norm_pulso(s,t):return unit([s*.018,sin(t),.89*cos(t)])
@lru_cache(None)
def brazo(s,k):
    side='L' if s>0 else 'R'
    rot,a,b,mu=[side+x for x in ('ARMROT','ARM1','ARM2','HANDROT')]
    tabla=[(1.232,.52,.744,.075,(rot,.04),3),(1.616,.839,.91,.062,(rot,.3),17),
           (1.957,.923,.928,.017,(rot,.62),34),(2.32,.901,.89,.059,(rot,.91),49),
           (2.656,.777,.771,.045,(a,.81),68),(2.933,.72,.735,-.006,a,79),
           (3.287,.764,.811,-.019,a,96),(3.564,.72,.739,-.073,a,108),
           (3.908,.591,.615,-.046,(b,.08),123),(4.181,.548,.526,-.025,(b,.34),136),
           (4.373,.551,.503,-.035,(b,.62),145),(4.592,.592,.571,.008,(b,.89),156),
           (4.969,.663,.648,.007,b,169),(5.273,.608,.634,.032,b,184),
           (5.607,.516,.552,.018,b,199),(5.938,.421,.456,.018,b,216),
           (6.242,.366,.417,0,b,230),(6.462,.345,.406,.002,(mu,.28),243)]
    if k==3:
        # Vendas de Ren. El borde en relieve nace antes del estrechamiento del antebrazo.
        tabla=tabla[:13]+[(5.145,.639,.654,.015,b,173),(5.187,.70,.711,.015,b,178),
          (5.459,.622,.657,.024,b,194),(5.815,.528,.566,.013,b,213),
          (6.082,.436,.492,.008,b,228),(6.34,.395,.456,.002,('L00_'+side+'HAND',.39),239)]
    elif k:
        tabla=tabla[:15]+[(5.82,.474,.488,.018,b,207),(5.85,.56,.58,.018,b,211),
          (5.928,.57,.586,.018,b,215),(6.36,.493,.528,.01,b,235),(6.54,.486,.513,0,(mu,.59),240),
          (6.55,.411,.435,0,(mu,.72),245)]
    rows=[];bones=[];vs=[]
    for i,(x,ry,rz,o,label,v) in enumerate(tabla):
        if v in (108,215,240):continue
        def sec(t):
            a=sin(t);f=cos(t)
            bulk=max(0,1-abs(3.21-x)/.89);shoulder=max(0,1-abs(2.26-x)/.72)
            h=max(0,1-abs(5.01-x)/.92)
            if k==3 and v>=173:
                # Queda una sola superficie bajo cada vuelta. No se superpone a la piel.
                x0=x+(.019*a-.024*f if v<=178 else .039*sin(t+.074*v) if v<239 else .011*a)
                return [s*x0,3.933+o+ry*seno(a)+.148*h*a*f-.065*h,-.003+rz*f+.053*h*a]
            return [s*(x+.285*shoulder*f+.192*shoulder*a-.102*bulk*f),3.933+o+ry*seno(a)+(.148*h+.071*bulk)*a*f-.065*h,
                -.003+rz*f+.143*bulk*max(f,0)**3-.06*max(0,1-abs(x-4.29)/.48)*max(-f,0)**3+.053*h*a]
        rows.append(reco(10,sec));bones.append(label);vs.append(v)
    # El borde final gira con la mano rígida. El anillo anterior sigue a HANDROT.
    rows.append(reco(10,lambda t:pulso(s,t)));bones.append('L00_'+side+'HAND');vs.append(253)
    p=manto(side+'brazo',rows,bones,v=vs,tapas=(True,False))
    return anclar(p,len(p['P'])-12,10,lambda t:norm_pulso(s,t))


def cadena(t,k):
    return [(1.674+.068*k)*sin(t),-1.11-.365*abs(cos(t))**3,(1.026+.054*k)*cos(t)-.071]
@lru_cache(None)
def cadera(k):
    rows=[reco(16,ecuador)]
    for y,x,z in [(.292,1.39,.963),(-.23,1.457,1.0),(-.53,1.55,1.027),(-.845,1.61,1.042)]:
        rows.append(reco(16,lambda t:[(x-k*y*.059)*sin(t),y+.042*cos(t),z*cos(t)-.05]))
    rows.append(reco(16,lambda t:cadena(t,k)))
    p=manto('cintura',rows,'WAIST',v=[3,7,23,33,45,57])
    return anclar(p,0,16,norm_cinto)
def union_pierna(j,s,k):
    if j in [2,3,4]:return [0,-1.881+.116*abs(j-3),(.53+.019*k)*(j-3)-.071]
    return cadena(s*((j-5)%12)*pi/8,k)
def tobillo(s,t,h):
    if h==1:return [s*(1.063+.695*sin(t)),-7.389+.051*cos(t),.733*cos(t)-.182]
    if h==2:return [s*(1.048+.427*sin(t)),-8.559,.502*cos(t)-.139]
    return [s*(1.046+.379*sin(t)),-9.202,.469*cos(t)-.035]
@lru_cache(None)
def pierna(s,k,h):
    side='L' if s>0 else 'R'
    a,b=side+'LEG1',side+'LEG2'
    tabla=[(-1.949,.935,.966,.048,.946,a,74),(-2.218,.954,1.021,.067,.974,a,83),
      (-2.47,.949,.994,.081,1.005,a,96),(-2.867,.923,.951,.105,1.062,a,108),
      (-3.384,.847,.855,.135,1.11,a,122),(-3.886,.711,.746,.104,1.108,a,134),
      (-4.221,.637,.646,.085,1.061,(b,.07),143),(-4.561,.599,.647,.095,1.035,(b,.32),153),
      (-4.81,.59,.63,.064,1.032,(b,.58),159),(-5.051,.577,.577,-.006,1.035,(b,.82),165),
      (-5.458,.632,.664,-.139,1.107,b,175),(-5.945,.717,.79,-.172,1.136,b,188),
      (-6.431,.742,.822,-.223,1.135,b,199),(-6.803,.707,.778,-.207,1.089,b,208)]
    if not k:
        tabla=tabla[:2]+[(-2.35,.965,1.019,.063,.982,a,88),(-2.393,.922,.962,.064,.985,a,91)]+tabla[2:]
    if k==1:
        tabla=[(-1.994,1.009,1.088,.02,1.04,a,74),(-2.386,1.068,1.12,.071,1.08,a,92),
          (-3.05,1.113,1.159,.062,1.114,a,112),(-3.891,1.152,1.121,.086,1.159,a,131),
          (-4.321,1.136,1.073,.091,1.153,(b,.12),142),(-4.689,1.101,1.103,.098,1.112,(b,.45),151),
          (-4.901,1.135,1.107,.127,1.147,(b,.59),155),(-5.196,1.184,1.176,.062,1.182,(b,.86),169),
          (-5.594,1.133,1.061,.057,1.14,b,179),(-5.844,1.249,1.209,.033,1.231,b,185),
          (-6.138,1.173,1.095,.015,1.179,b,195),(-6.32,1.201,1.172,-.056,1.196,b,201),
          (-6.63,1.128,1.096,-.088,1.122,b,207),(-6.86,.821,.865,-.12,1.081,b,211)]
    if k==2:
        tabla=[(-1.952,1.01,1.154,.035,1.047,a,74),(-2.49,1.106,1.162,.059,1.106,a,88),
               (-2.938,1.178,1.189,.071,1.191,a,104),(-3.039,1.187,1.183,.071,1.197,a,109),
               (-3.06,.922,.918,.093,1.076,a,111)]+tabla[4:]
    if h!=1:tabla.extend([(-6.99,.695,.733,-.182,1.063,b,214),(-7.486,.558,.622,-.214,1.09,b,224),(-8.049,.463,.534,-.196,1.066,b,233)])
    if h==0:tabla.extend([(-8.559,.427,.502,-.139,1.048,b,239),(-8.913,.36,.451,-.084,1.027,b,246)])
    rows=[[union_pierna(j,s,k) for j in range(12)]];bones=['WAIST'];vs=[63]
    for i,(y,x,z,o,c,label,v) in enumerate(tabla):
        if v==233 or (v==246 and h==0):continue
        def sec(t):
            pl=k==1 and v<210
            r=.035*sin(5*t+y*1.6)+.031*sin(3*t+y*3) if pl else 0
            hem=max(0,min(1,(v-67)/24)) if v<112 and (k==0 or k==2) else 0
            tx,fc=sin(t),cos(t)
            q=max(0,1-abs(y+4.78)/.575) if k!=1 else 0
            caida=max(0,min(1,(v-132)/38))*max(0,min(1,(211-v)/14))
            arruga=(.292*(tx*tx-.482)-.078*tx+.024*sin(t*3+y)) if pl else 0
            return [s*max(.016,c+(x+r)*tx),y-.218*hem*tx+.102*hem*fc+arruga*caida+.062*q*tx-(.388*max(0,(v-165)/46) if h==1 and k==1 else 0),
                   o+(z+r)*fc+.113*q*max(0,fc)**4+.055*tx*fc]
        rows.append(reco(12,sec));bones.append(label);vs.append(v)
    rows.append(reco(12,lambda t:tobillo(s,t,h)));vs.append([253,214,239][h]);bones.append(b)
    p=manto(side+'muslo',rows,bones,v=vs)
    return anclar(p,len(p['P'])-13,12,lambda t:unit([s*sin(t),-.14,cos(t)]))

@lru_cache(None)
def pie(s,h):
    side='L' if s>0 else 'R'
    leg,f,tip=side+'LEG2',side+'FOOT1',side+'FOOT2'
    rows=[reco(12,lambda t:tobillo(s,t,h))];bones=[leg];vs=[3 if h==1 else 45 if h==2 else 81]
    if h==1:
        tabla=[(-7.488,.722,.766,-.168,leg,8),(-7.614,.661,.684,-.169,leg,16),
              (-7.66,.56,.63,-.192,leg,20),(-8.172,.486,.579,-.144,leg,40),
              (-8.753,.492,.539,-.091,(f,.07),58),(-8.986,.583,.626,-.041,(f,.22),68),
              (-9.163,.483,.563,-.011,(f,.35),78)]
    elif h==2:
        tabla=[(-8.592,.569,.647,-.128,leg,49),(-8.697,.58,.683,-.104,leg,56),
               (-8.783,.51,.629,-.086,(f,.12),60),(-9.091,.52,.591,-.064,(f,.32),74)]
    else:tabla=[]
    if h:
        tabla.extend([(-9.376,.539,.634,.019,(f,.56),86),(-9.614,.61,.794,.126,(f,.85),93),
                (-9.832,.637,1.231,.529,f,103),(-9.905,.679,1.39,.682,f,110),
                (-10.138,.696,1.434,.709,f,118),(-10.237,.721,1.456,.71,f,122),
                (-10.418,.726,1.46,.717,f,134),(-10.451,.68,1.411,.717,f,138)])
    else:
        tabla.extend([(-9.44,.444,.552,-.038,(f,.67),87),(-9.69,.485,.72,.079,(f,.93),94),
               (-9.98,.544,.983,.351,f,102),(-10.172,.61,1.163,.506,f,113),
               (-10.365,.638,1.184,.523,f,125),(-10.441,.603,1.095,.512,f,134)])
    for i,(y,x,z,o,b,v) in enumerate(tabla):
        def sec(t):
            a,c=sin(t),cos(t)
            if y<-9.85:a,c=seno(a),seno(c)
            if h and y<-9.8:a*=1-max(c,0)**3*.258
            return [s*(1.04+x*a*(1+.082*c)+.077*max(c,0)),y+(.046*max(c,0) if y< -10.38 else .12*max(c,0)**2-.032 if h and -10.2<y<-9.8 else 0),o+c*z]
        rows.append(reco(12,sec));vs.append(v);bones.append(b)
    p=manto(side+'pie',rows,bones,(3,3,253,139),v=vs,tapas=(False,True))
    anclar(p,0,12,lambda t:unit([s*sin(t),-.14,cos(t)]))
    if h:
        # El empeine desciende hacia la punta. El pu?o de la ca?a se ajusta al gemelo.
        return p
    dedos=[]
    for i,(xx,r,fin) in enumerate([(-.382,.175,2.046),(-.085,.134,2.034),(.166,.123,1.96),(.393,.108,1.864),(.58,.095,1.736)]):
        x=s*(1.064+xx)
        dedos.append(trazo(side+'dedo_pie'+str(i),[(x,-10.249,1.13),(x,-10.258,fin-.172),(x,-10.307,fin)],
                   [r*.92,r,r*.79],[(tip,.08),(tip,.5),tip],5,(7,144,74,179),guia=(0,1,0)))
    return unir(p,*dedos)

@lru_cache(None)
def cintas():
    # Fajín ceñido a la cintura. El nudo y las dos puntas no sustituyen el pantalón.
    a=manto('fajin',[reco(16,lambda t:[r*sin(t),y+.066*sin(t*2+1),z*cos(t)-.04]) for y,r,z in
              [(.838,1.276,.956),(.789,1.489,1.129),(.584,1.526,1.168),(.393,1.478,1.087),(.158,1.492,1.091),(.021,1.491,1.065),(-.005,1.373,.947)]],
              'WAIST',(4,186,252,221))
    n=trazo('nudo',[(.953,.654,.973),(1.037,.42,1.026),(1.123,.186,.916)],[.181,.312,.202],'WAIST',7,(112,225,199,251))
    lazos=[]
    for i in range(2):
        lazos.append(trazo('lazo'+str(i),[(1.085,.344,1.019),(1.032+.21*i,.033,1.129),(.977+.421*i,-.53,1.142),
          (.864+.644*i,-1.69+.367*i,1.269-.174*i)],[(.115,.063),(.19,.084),(.245,.072),(.297,.059)],
          ['WAIST','WAIST',('LLEGROT',.31),('LLEGROT',.73)],6,(6,225,99,252)))
    return unir(a,n,*lazos)


@lru_cache(None)
def rostro(e,roca=False):
    # La abertura frontal se vuelve a cerrar con el grupo móvil de ojos.
    # El contorno de la boca comparte el giro parcial de la mandíbula.
    # Radios frontales, contorno de sien, labio y mentón. La punta cae bajo el ojo.
    tabla=[(7.481,.169,.193,-.094,3),(7.397,.481,.526,-.088,12),
      (7.146,.773,.845,-.076,37),(6.818,.923,1.008,-.064,68),
      (6.55,.944,1.109,-.008,92),(6.286,.958,1.148,.007,121),
      (6.073,.953,1.128,.021,136),(5.817,.925,1.1,.045,151),
      (5.531,.792,1.058,.096,166),(5.436,.741,1.013,.145,182),
      (5.384,.717,.955,.212,195),(5.32,.687,.879,.264,202),
      (5.233,.643,.791,.341,214),(5.096,.51,.657,.424,232),
      (4.997,.321,.553,.519,245),(4.931,.199,.394,.578,251)]
    if roca:
        tabla[4:]=[
          (6.55,.951,1.126,-.016,92),(6.286,.966,1.177,.001,121),
          (6.073,.941,1.097,.037,136),(5.817,.938,1.086,.072,151),
          (5.531,.828,1.043,.125,166),(5.436,.786,1.01,.161,182),
          (5.372,.752,.964,.224,195),(5.308,.713,.91,.263,202),
          (5.188,.673,.818,.332,214),(5.067,.573,.711,.429,232),
          (4.973,.396,.585,.546,245),(4.904,.242,.431,.584,251)]
    # Contorno sagital del labio y la barbilla. El pómulo retrocede hacia cada comisura.
    perfil=(1.189,1.201,1.161,1.105,1.074,1.041,.902) if roca else (1.164,1.185,1.14,1.086,1.05,1.016,.874)
    rows=[];bones=[];vs=[]
    for i,(y,x,z,o,v) in enumerate(tabla):
        def sec(t):
            f=max(0,cos(t));d=max(0,-cos(t))
            nariz=[0,0,0,0,.0,.021,.02,.065,.201,.039,.051,.003,-.017,-.022,-.031,0][i]
            Z=o+z*cos(t)+.112*f*f*(1-f**12)+nariz*f**134*(1.025 if roca else .94)
            # El perfil lateral sube hacia el trago, con un canto corto bajo la barbilla.
            sy=np.clip((5.68-y)/.74,0,1)
            Y=y+(.097*(1-f)**2.35+d*.549)*sy
            if i>=9:
                Z+=f**6*(perfil[i-9]-(1-f)*(2.84 if i in (10,11) else 1.71 if i==9 else 1.24)-Z)
            # La nuca entra en el cuello antes de que arranque el canto de la mandíbula.
            if i>=7:
                Z+=d**2*(.014,.099,.156,.141,.095,.07,.043,.018,0)[i-7]
                Y+=(1-f)**2*(.024,.055,.083,.086,.084,.093,.091,.087,.072)[i-7]
            # El mentón corto forma un plano casi horizontal hasta el cuello.
            if i>=12:
                Y+=(.005,.014,.028,.056)[i-12]*f**.47
                Z-=(.003,.011,.04,.063)[i-12]*(1-f**6)
            if i>=11:
                Y-=(.122 if e==2 else .013 if e==1 else 0)*f*f*min(1,(i-10)*.51)
                if e==2:Z-=.037*f*f*min(1,(i-10)*.42)
            return [x*sin(t)*(1+.087*f*f),Y,Z]
        rows.append(reco(20,sec))
        vs.append(v)
        bones.append('HEAD' if i<9 else ('M_JAW',[.04,.09,.43,.84,.96,1,1][i-9]))
    cr=manto('craneo',rows,bones,v=vs,tapas=(True,True),
             u=[3,8,13,18,23,29,37,48,70,98,128,158,186,208,219,227,233,238,243,248,253])
    # Normales de dibujo para una sombra continua de sien a mentón.
    for i,caida in enumerate([0.,0.,0.,0.,.11,.055,.018,-.054,-.128,-.143,-.196,-.261,-.412,-.621,-.93,-1.56]):
        if i<4:continue
        for j in range(5,16):
            a=ang(j,20)
            cr['N'][21*i+j]=unit((sin(a),caida,cos(a)))
    # La textura de mirada tiene tres franjas. La zona de perfil conserva la piel continua.
    mask=np.zeros(len(cr['tris']),bool)
    for i in range(4,9):mask[i*40+14:i*40+26]=True
    ojo=corte(cr,mask);resto=corte(cr,~mask)
    ojo['b']=np.full(len(ojo['P']),'L00_S00_FACE');ojo['w'][:]=1.
    ojo['zona']=np.full(len(ojo['P']),'mirada')
    ojo['UV'][:,0]=np.interp(ojo['UV'][:,0]*256,[48,70,98,128,158,186,208],[6,42,83,128,173,214,250])/256
    ojo['UV'][:,1]=np.interp(ojo['UV'][:,1]*256,[92,121,136,151,166,182],[5,18,32,49,71,77])/256
    # Los dos bordes compartidos siguen HEAD. Evita huecos con M_JAW.
    ids=resto['w']==.04;resto['w'][ids]=1.;resto['b'][ids]='HEAD'
    orejas=[]
    for s in (1,-1):
        filas=[]
        for i,(x,ry,rz) in enumerate([(.764,.257,.185),(.946,.361,.233),(1.024,.34,.228),(1.004,.228,.151)]):
            filas.append(reco(7,lambda t:[s*(x+.091*sin(t)-.173*cos(t)+.017*max(0,-sin(t))),5.933+ry*sin(t),.022+rz*cos(t)-.046*sin(t)]))
        oreja=manto('oreja',filas,'HEAD',(4,171,31,246),tapas=(False,True))
        for ring,r in enumerate([1.,.92,.814,.54]):
            for j in range(8):
                t=ang(j,7)
                oreja['UV'][ring*8+j]=np.asarray([128+42*r*cos(t),137-39*r*sin(t)])/256
        oreja['UV'][-1]=np.asarray([128,137])/256
        orejas.append(oreja)
    neck=manto('nuca',[reco(16,lambda t:[.62*sin(t),5.768-.056*cos(t),.608*cos(t)-.052]),
          reco(16,lambda t:[.659*sin(t),5.357-.073*cos(t),.611*cos(t)-.065]),reco(16,cuello)],
          ['HEAD',('HEAD',.5),'NECK'],(4,76,30,139))
    anclar(neck,34,16,normal_cuello)
    return unir(resto,neck,*orejas),ojo

def mirada(ojo,e,gesto=0):
    m=dict(ojo,UV=ojo['UV'].copy())
    # Mira al frente, tensa, o parpadea. El gesto no altera el selector de boca.
    banda={1:1,4:2,5:1,6:2,9:1,18:0,42:2}.get(gesto,[0,1,1][e])
    m['UV'][:,1]+=banda*84/256
    return m

@lru_cache(None)
def pelo(k):
    if k==0:return
    q=k==2
    filas=[]
    for i,(r,y,z) in enumerate([(.25,7.684, .37),(.843,7.442,.911),(1.026,7.105,1.094),(1.062,6.661,1.135),(1.037 if k==1 else .992,6.335 if k==1 else 6.43,1.205 if k==1 else 1.133)]):
        def sec(t):
            f=cos(t);m=max(0,f)
            return [r*sin(t)-(.11 if i<=1 else 0),y+(.34*f-.346*max(0,-f)-.16*abs(sin(t))+.021*cos(5*t) if i==4 else .246*f if i==3 else 0),
                z*f-.071-(.099 if i<2 else 0)]
        filas.append(reco(12,sec))
    casco=manto('raiz',filas,'HEAD',(5,174,248,248),tapas=(True,False))
    if k==3:
        # Brisa. Tupé partido al lado, dos mechones cortos sobre la sien
        # y un remate en la nuca. La raíz y el material siguen al cráneo.
        puntas=[
        ((-.57,6.85,.54),(-.49,7.44,.84),(.19,7.81,.69),(.94,7.89,.38),.354),
        ((-.39,7.09,.19),(-.07,7.67,.27),(.51,7.83,-.06),(1.32,7.60,-.28),.38),
        ((.01,6.96,.79),(.62,7.52,.88),(1.04,7.42,.51),(1.29,6.89,.22),.316),
        ((.34,6.77,.57),(.89,7.03,.69),(1.16,6.87,.44),(1.33,6.52,-.08),.239),
        ((-.53,6.75,.53),(-.85,7.21,.47),(-1.11,7.22,.19),(-1.36,6.96,-.27),.246),
        ((-.57,6.64,.29),(-.97,6.87,.16),(-1.09,6.73,-.28),(-1.18,6.46,-.65),.221),
        ((-.25,6.83,.78),(-.09,7.22,1.08),(.396,6.984,1.16),(.513,6.258,1.21),.242),
        ((-.32,6.87,-.47),(-.08,7.56,-.72),(.53,7.44,-1.03),(.88,7.02,-1.41),.361),
        ((.07,6.32,-.69),(.34,6.67,-1.06),(.56,6.35,-1.25),(.42,5.87,-1.28),.282)]
    elif not q:
        puntas=[
        ((.61,7.018,.397),(.221,7.738,.286),(-.49,7.847,-.049),(-1.072,8.274,-.591),.41),
        ((.227,7.147,.712),(-.392,7.664,.672),(-1.046,7.531,.321),(-1.751,7.967,.005),.394),
        ((.102,7.084,.815),(-.576,7.225,1.009),(-1.244,6.885,.725),(-2.073,7.391,.505),.343),
        ((-.347,6.866,.71),(-.961,6.814,.922),(-1.49,6.474,.631),(-1.714,6.111,.47),.302),
        ((-.469,6.736,.576),(-1.057,6.454,.606),(-1.35,6.088,.351),(-1.218,5.448,.404),.251),
        ((.846,6.728,-.14),(.878,7.286,-.26),(.549,7.716,-.594),(.181,8.186,-.827),.312),
        ((.284,7.248,.802),(.146,7.11,1.109),(-.117,6.766,1.247),(-.163,6.114,1.321),.277),
        ((.469,6.693,-.306),(.029,7.29,-.94),(-.661,7.246,-1.319),(-1.347,7.245,-1.637),.448),
        ((-.026,6.428,-.49),(-.344,6.641,-1.12),(-.887,6.381,-1.344),(-1.372,5.865,-1.45),.336)]
    else:
        puntas=[]
        for j in range(5):
            x=(j-2)*.37
            puntas.append(((x,6.91-.17*abs(x),.71-.31*x*x),(x-.109,7.467-.32*x*x,.629-.288*x*x),
                     (x-.297,7.783-.452*x*x,-.331),(x-.376,7.908-.615*x*x,-1.142),.258+.054*(j%2)))
        for s in (-1,1):
            puntas.extend([((s*.727,6.556,.361),(s*.961,7.019,.051),(s*1.03,7.041,-.701),(s*.94,7.198,-1.56),.236),
                           ((s*.601,6.312,-.026),(s*.938,6.517,-.514),(s*.874,6.452,-1.099),(s*.67,6.327,-1.479),.232)])
    mechones=[]
    for i,(a,b,c,d,r) in enumerate(puntas):
        guia=(1,0,0) if q or i==7 or (k==3 and i==8) else (0,0,1)
        mechones.append(trazo('mechon'+str(i),[a,b,c,d],[(.66*r,.9*r),(r,1.24*r),(.62*r,.776*r),(.018,.021)],'HEAD',
                          5,(4+(i%3)*84,5,81+(i%3)*84,162),guia=guia,tapas=(False,True)))
    out=unir(casco,*mechones)
    if k==1:
        p=out['P']
        p[:,1]+=np.maximum(0,p[:,1]-6.48)*.128
        p[:,0]=p[:,0]*1.029+.116*np.maximum(0,p[:,1]-6.87)
        out['N']=unit(out['N']@np.array([[.971,-.103,0],[0,.887,0],[0,0,1.]]))
    return out


@lru_cache(None)
def mano(s,k,g):
    lado='L' if s>0 else 'R'
    bone='L00_'+lado+'HAND'
    # El dorso mira hacia fuera al bajar el brazo. Los cuatro dedos cierran hacia la palma.
    escala=1.043 if k==3 else 1.043+.045*k
    filas=[reco(10,lambda t:pulso(s,t))]
    for x,ry,rz,o in [(6.811,.382,.471,-.018),(7.13,.418,.543,-.019),(7.419,.387,.556,.0),(7.581,.324,.509,.012)]:
        cerrar={0:.84,1:1,11:.45,4:.17}.get(g,0)
        palma_extra=.25*cerrar*max(0,(x-7.2)/.39)
        if k==3 and x<7.5:ry+=.018;rz+=.023
        filas.append(reco(10,lambda t:[s*(x+.088*cos(t)+palma_extra),3.925+ry*escala*seno(sin(t))+o,rz*escala*seno(cos(t))]))
    palma=manto(lado+'palma',filas,bone,(4,4,252,117),tapas=(False,True))
    anclar(palma,0,10,lambda t:norm_pulso(s,t))
    dedos=[]
    fuerza={0:(.88,.9,.93,.94),1:(1,1,1,1),2:(.06,.08,.09,.13),4:(.29,.34,.47,.54),
       5:(.02,.92,.97,.99),10:(.12,.1,.92,.96),11:(.59,.66,.68,.78),38:(.0,.03,.046,.054),20:(.12,.92,.92,.03)}[g]
    for i,(l,z) in enumerate([(1.015,.412),(1.063,.132),(.972,-.139),(.762,-.382)]):
        f=fuerza[i]
        spread=z*(.511 if g in (2,4,11) else .107)
        r=(.174 if i<2 else .166 if i==2 else .153)*escala
        relajada=np.array([[7.32,4.03],[7.649,4.104],[7.48+l*.54,4.082],[7.41+l*.92,4.027],[7.44+l,4.002]])
        cerrada=np.array([[7.355,4.038],[7.745,4.13],[7.936,3.971],[7.846,3.538],[7.413,3.755]])
        curva=[(x+z*.099,y,z*escala+spread*step*.25) for step,(x,y) in enumerate(relajada*(1-f)+cerrada*f)]
        if f<.6:
            # La segunda falange no se acorta a cero entre la mano abierta y el agarre.
            curva=curva[:2]
            for j,(longitud,grado) in enumerate(((.319,53),(.263,106),(.185,157))):
                x,y,t=curva[-1];angulo=grado*pi/180*f
                curva.append((x+l*longitud*cos(angulo),y-l*longitud*sin(angulo),t+spread*.25))
        curva=[(s*x,y,t) for x,y,t in curva]
        dedos.append(trazo(lado+'dedo'+str(i),curva,[r*.995,r*1.06,r*.983,r*.87,r*.616],bone,5,(6,127,116,249),tapas=(False,True)))
    f=sum(fuerza)*.25
    pulgar=[(6.955,3.795,.299),(7.188,3.661,.56*escala),(7.515,3.544-.086*f,.739-.197*f),
            (7.731-.099*f,3.507-.168*f,.807-.778*f)]
    dedos.append(trazo(lado+'pulgar',[(s*x,y,z) for x,y,z in pulgar],[.251,.24,.207,.142],bone,5,(136,127,249,249),guia=(0,.63,1),tapas=(False,True)))
    return unir(palma,*dedos)
def digitos(r):
    return [int(i) for i in codigo(r)]
def piezas(r):
    pk,tk,gk,lk,bk=digitos(r);e=r['expresion']
    skull,ojo=rostro(e,r.get('roca',False))
    a={'torso':torso(tk),'brazo':unir(brazo(1,gk),brazo(-1,gk)),
       'pierna':unir(cadera(lk),pierna(1,lk,bk),pierna(-1,lk,bk)),
       'pie':unir(pie(1,bk),pie(-1,bk),cintas() if tk==1 else None,solapas() if tk==1 else None,bordes() if tk==1 else None),'cara':skull,
       'ojos':mirada(ojo,e),'izq':mano(1,gk,0),'der':mano(-1,gk,0)}
    if pk:a['pelo']=pelo(pk)
    return a


LAPEL_V=[3,10,24,40,54,73,94,108,119,135,150,163,178,193,211,225,241]
LAPEL_U=[41,40,33,27,25,22,15,10,5,0,-6,-11,-17,-22,-28,-32,-34]
@lru_cache(None)
def solapas():
    # Cada lado sigue las mismas secciones y pesos que el escote. El cruce superior toma altura.
    a=torso(1)
    def cinta(s):
        P=[];N=[];uv=[];b=[];w=[];tris=[]
        for i,x in enumerate(LAPEL_U[:10 if s<0 else 17]):
            y=LAPEL_V[i]
            for u in (-1,1):
                q=(128+s*x+u*(6.16 if i<3 else 5.28)-3)*16/250
                j=int(q);f=q-j
                l=17*i+j
                z=a['P'][l]*(1-f)+a['P'][l+1]*f
                n=unit(a['N'][l]*(1-f)+a['N'][l+1]*f)
                # El canto anterior conserva distancia a la piel al curvar sobre la clavícula.
                h=(.076 if s==1 else .058) if i<4 else (.098 if s==1 else .052)
                P.append(z+n*(h+(.073 if 4<=i<=7 else .036 if 10<=i<=13 else 0))
                         +[0,0,(.022,.052,.086,.084,.053,.019)[i] if i<6 else 0])
                N.append(n);b.append(a['b'][l]);w.append(a['w'][l])
                uv.append([(116+u*24)/256,(147+y*.12)/256])
            if i:
                j=2*i;tris.extend([[j-2,j,j-1],[j-1,j,j+1]])
        return dict(P=np.array(P),N=np.array(N),UV=np.array(uv),b=np.array(b),w=np.array(w),
                    zona=np.full(len(P),'solapa'),tris=np.asarray(tris))
    return unir(cinta(-1),cinta(1))


@lru_cache(None)
def bordes():
    # Ribete del chaleco. En el acromion manda la clavícula, la axila sigue al pecho.
    def lado(s):
        # Rodea el deltoides al bajar el brazo. El canto sigue el giro de la clavícula.
        borde=[(1.46,2.973,0.912,0.194),
               (1.529,3.645,1.14,0.361),
               (1.527,4.212,1.082,0.515),
               (1.427,4.87,0.748,0.639),
               (1.282,4.929,0.114,0.7),
               (1.423,4.861,-0.76,0.644),
               (1.411,4.206,-1.086,0.599),
               (1.498,3.595,-1.103,0.344),
               (1.439,2.983,-0.873,0.169)]
        P=[];N=[];UV=[];b=[];w=[];f=[]
        for i,(x,y,z,ancho) in enumerate(borde):
            for j,u in enumerate([0,.531,1]):
                a=pi*(i-4)/6.7
                n=unit([s*.245,cos(a),-sin(a)])
                hundir=(.175 if i==4 else .144 if i in (3,5) else .0)*(1-u)**2
                p=np.array([s*(x+ancho*u),y-.124*u-hundir,z])
                P.append(p+n*[-.079,.014,.026][j])
                N.append(n);b.append('CHEST' if j==0 else ('LCHN' if s>0 else 'RCHN'))
                # La parte baja permanece ceñida al costado cuando sube el brazo.
                giro=(.18,.43,.72,.857,.857)[min(i,8-i)]
                w.append((1,.607*giro,giro)[j])
                UV.append([(159+u*90)/256,(146+i*3.79)/256])
                if i and j:
                    v=3*i+j
                    f.extend([[v-4,v-3,v-1],[v-1,v-3,v]])
        f=np.array(f)
        if s<0:f=f[:,[0,2,1]]
        return dict(P=np.array(P),N=np.array(N),UV=np.array(UV),b=np.array(b),w=np.array(w),tris=f,zona=np.full(len(P),'sisa'))
    return unir(lado(1),lado(-1))
from PIL import Image,ImageDraw
from functools import lru_cache
import colorsys
# La última cifra es la banda de sombra. No se usa mezcla transparente en la malla.
def tono(rgb,b=0):return (*bytes.fromhex(rgb),b*16)
S=tono('efca99');L=tono('ffdfb5');D=tono('d6a271');U=tono('b7784a');M=tono('623528',1)
I=tono('211826',15);K=tono('121421',15);BL=tono('fef3da',15)
T=tono('1b8384',2);TD=tono('115059',3);TL=tono('278d8c',2)
R=tono('c33532',4);RD=tono('731f29',4);RL=tono('ed5841',4)
WHT=tono('fff0cd',5);WD=tono('c7b59a',5);W2=tono('9b8c7f',5)
B=tono('343b62',6);BD=tono('20223f',6);BH=tono('47517a',6)
A=tono('ee7128',7);AD=tono('9c3d20',7);AH=tono('ff9b40',7)
G=tono('ffb639',8);GD=tono('b66426',8)
N=tono('24243a',9);ND=tono('141628',9);NL=tono('414056',9)
class Lienzo:
    def __init__(self,color):
        self.img=Image.new('RGBA',(768,768),color);self.d=ImageDraw.Draw(self.img)
    def poly(self,c,*ps,ref=False):
        for s in ((1,-1) if ref else (1,)):
            self.d.polygon([(round((128+s*(x-128))*3),round(y*3)) for x,y in ps],fill=c)
    def line(self,c,w,*ps,ref=False):
        for s in ((1,-1) if ref else (1,)):
            self.d.line([(round((128+s*(x-128))*3),round(y*3)) for x,y in ps],fill=c,width=round(3*w),joint='curve')
    def oval(self,c,x,y,w,h,ref=False):
        for s in ((1,-1) if ref else (1,)):
            p=128+s*(x-128)
            self.d.ellipse([(round((p-w)*3),round((y-h)*3)),(round((p+w)*3),round((y+h)*3))],fill=c)
    def faja(self,y,Y,c):self.d.rectangle((0,3*y,767,3*Y),fill=c)
    def fin(self):
        # Muestrear color y banda por separado para no premultiplicar el selector de luz.
        a=np.array(self.img).reshape((256,3,256,3,4))
        out=np.rint(a.mean((1,3))).astype('uint8');out[:,:,3]=a[:,1,:,1,3]
        return out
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
    color=(251,206,64,255) if forma else (40,22,18,255) if roca else (3,3,4,255)
    q=2.1*tension
    for s in (-1,1):
        def p(c,*ps):
            l.d.polygon([(round((128+s*xu(x))*3),round(yv(y)*3)) for x,y in ps],fill=c)
        def oval(c,x,y,w,h):
            u,v=128+s*xu(x),yv(y)
            wx=xu(x+w)-xu(x)
            hh=(yv(y+h)-yv(y-h))*.5
            l.d.ellipse(tuple(round(z*3) for z in (u-wx,v-hh,u+wx,v+hh)),c)
        alto=32 if alisio else 31
        # Dos cortes. El segundo tiene la ceja quebrada y un párpado más bajo.
        xi=14 if roca else 16
        yi=(61 if roca else 59)+q
        xe=69 if roca else 68
        ye=(alto+5 if roca else alto)+q*.32
        inferior=(69 if roca else 72)-q*.68
        pup=(27 if alisio else 31)+(2 if roca else 0)
        if cierre:
            p(tinta,(12,65),(32,60),(56,55-q),(71,49-q),(59,58),(43,61),(19,67))
            p(ocre,(23,60),(37,55),(55,53),(41,56))
        else:
            p(tinta,(xi-3,yi),(xe,ye),(xe-6,inferior+1),(37,inferior-.2),(xi-1,inferior+.7))
            p(claro,(xi-1,yi+1),(xe-1.7,ye+2),(xe-7,inferior-1.15),(37,inferior-1.9),(xi+.2,inferior-1.25))
            cy=yi-3.1 if roca else yi-3.7
            rw=(6.96 if alisio else 7.05)-tension*.68
            rh=(7.43 if roca else 7.92)-tension
            oval(carbon,pup,cy,rw,rh)
            if forma or any(iris):
                oval(tono_iris,pup,cy,rw-1.35,rh-1.4)
                if not forma:oval(carbon,pup,cy-1.3,4.35,rh-2.25)
            p(piel,(xi-1,yi),(xe,ye),(xe,11),(xi,23))
        p(pliegue,(4,61+q),(8,46),(12,57+q),(11,65+q),(8,64+q))
        if roca:
            arcos=[(4,55+q),(9,56+q),(34,40),(54,28),(66,24),(74,37),(62,38),(46,45),(25,57+q),(11,65+q),(5,65+q)]
            centro=[(6,59+q),(10,60+q),(35,42),(54,30),(65,26),(71,35),(60,36),(29,52+q),(10,63+q),(6,63+q)]
        else:
            arcos=[(4,53+q),(9,56+q),(36,35),(55,23),(66,19),(74,32),(62,34),(41,44),(12,64+q),(6,64+q)]
            centro=[(7,58+q),(10,59+q),(36,37),(56,25),(65,21),(71,30),(60,32),(38,45),(12,61+q),(7,62+q)]
        if forma!=3:
            p(tinta,*arcos)
            p(color,*centro)
            if not forma:
                y=23 if roca else 19
                for n in (0,3.6):
                    p(color,(67+n,y),(69+n,y),(78+n,y+13),(76+n,y+13))
        else:
            p(ocre,(6,40+q),(10,56+q),(29,43),(72,24),(36,43),(11,60+q),(8,58+q))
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
def ojos(iris,roca=False):
    a=Lienzo((*S[:3],221))
    for k in range(3):
        def uv(y):return 84*k+np.interp(y,[0,26.4,47.7,73.3,101.9,111.4],[5,18,32,49,71,77])
        parpados(a,lambda x:1.393*x,uv,iris,roca,int(k>0),k==2)
    return a.fin()

@lru_cache(None)
def cara(e,roca=False):
    piel=(*S[:3],221);trazo=(52,23,11,221);cafe=(157,97,51,221)
    t=Lienzo(piel);p=t.poly
    pabellon(t,128,137,42,39)
    # Pliegue corto bajo el lóbulo. Las dos sienes conservan la misma UV.
    for lado in (-1,1):
        p((98,49,26,255),*[(128+lado*(x-128),y) for x,y in (
          (226.7,180),(227.7,199),(227.2,213),(220.4,226.6),(205.4,239.2),(183,246.1),(205,237.7),(219,225),(225.9,212.4),(226.2,200))])
    p((*D[:3],221),(0,77),(29,85),(29,93),(18,87),(0,89))
    tinta=(41,17,9,255);blanco=(255,253,237,255)
    if e==0:
        if roca:
            p(tinta,(104,201),(112,197),(139,197),(152,201),(146,200),(111,200))
        else:
            p(tinta,(106,202),(111,197),(142,197),(149,196),(146,199.5),(113,199.5))
        p(cafe,(117,209),(132,206),(138,208),(127,209))
        p(trazo,(119,213),(131,209),(136,211))
    elif e==1:
        p(tinta,(105,201),(112,194),(140,195),(151,191),(146,201),(136,204),(114,204))
        p(blanco,(108,200),(113,196),(140,197),(148,194),(144,200),(136,202),(115,202))
        p(cafe,(119,211),(134,209),(139,211),(126,211))
    else:
        p(tinta,(105,199),(112,190),(143,190),(151,199),(144,220),(136,223),(116,222))
        p((128,27,42,255),(109,202),(147,201),(141,217),(116,217))
        p((240,111,113,255),(115,216),(125,209),(134,209),(142,215))
        p(blanco,(109,199),(114,192),(142,192),(147,198),(141,201),(115,201))
        p(blanco,(115,217),(141,217),(138,220),(119,220))
    return t.fin()
def craneo(t):
    t.faja(0,30,S)
    t.poly(D,(153,0),(160,0),(143,26),(140,30),(144,19),ref=True)
    t.poly(U,(156,0),(150,12),(151,7),ref=True)
    t.poly(S,(111,22),(146,22),(141,40),(114,40))
    # Los triángulos del escote comparten diagonal. Los dos tendones la cruzan a alturas distintas.
    t.poly(M,(98.7,3),(110.3,10),(119.4,17.7),(120.6,24),(123.9,28.2),(126.1,40),(128,47),
             (128,45),(126.8,40),(124.6,27.7),(121.5,24),(120.2,17),(112.4,10),(100.7,3))
    t.poly(M,(157.3,3),(145.7,10),(143.6,11.4),(135.4,24),(132.2,35.8),(130,40),(128,47),
             (128,45),(129.1,40),(130.7,37.1),(134.5,24),(143.6,10),(155.3,3))
    t.poly(M,(127.7,44),(128,47),(128.3,44))
@lru_cache(None)
def pecho(k):
    t=Lienzo([S,T,R][k]);p=t.poly;l=t.line
    if not k:
        # Relieve en sombra bajo cada pectoral, clavícula y arco costal.
        p(D,(228,32),(202,62),(185,90),(187,113),(173,169),(171,243),(207,247),(221,161),ref=True)
        p(U,(188,61),(178,98),(164,112),(137,110),(128,101),(128,111),(146,121),(167,124),(184,104),(198,98),ref=True)
        p(D,(128,102),(134,109),(158,109),(172,101),(182,84),(177,101),(165,113),(144,114),(135,110),ref=True)
        p(M,(128,102),(135,109),(159,112),(174,102),(166,111),(144,114),(136,113),ref=True)
        p(L,(134,69),(148,52),(163,55),(172,63),(157,58),(144,61),ref=True)
        p(U,(127,52),(138,48),(170,46),(178,39),(166,50),(137,53),(128,61),ref=True)
        p(D,(174,39),(160,66),(162,57),(147,49),ref=True)
        p(M,(127,64),(129,79),(128,104))
        p(U,(127,117),(162,107),(155,128),(144,123),(130,131),ref=True)
        p(D,(158,116),(151,137),(159,129),(168,125),(176,106),ref=True)
        for y in (126,159,192):
            p(D,(129,y+5),(138,y-2),(150,y),(153,y+10),(150,y+24),(142,y+29),(131,y+27),(128,y+32),
              (146,y+32),(157,y+21),(158,y),(151,y-5),(136,y-5),(128,y+1),ref=True)
            p(U,(128,y+21),(133,y+27),(145,y+28),(153,y+22),(146,y+31),(133,y+31),(128,y+35),ref=True)
            p(L,(135,y+6),(139,y+2),(148,y+4),(152,y+11),(146,y+7),ref=True)
        for y in (118,136,155):
            p(U,(153,y+9),(164,y+5),(177,y-8),(172,y+5),(162,y+12),ref=True)
        p(D,(170,155),(155,187),(157,228),(169,242),(161,213),(162,190),(174,170),ref=True)
        p(U,(125,228),(128,223),(132,227),(127,230))
        p(U,(4,62),(12,71),(15,115),(43,151),(61,120),(52,159),(25,177),(8,143),ref=True)
        p(L,(15,70),(33,56),(59,59),(38,62),(13,83),ref=True)
        l(M,1.5,(3,72),(8,122),(5,183),(3,225),ref=True)
        p(D,(14,196),(54,167),(68,203),(43,180),(10,235),ref=True)
        # Separaci?n de masas con l?nea fina, sin cuadricular el abdomen.
        l(M,1.28,(127,73),(128,102),(115,110),(103,109),(89,100),ref=True)
        l(M,1.19,(95,61),(92,74),(88,89))
        l(M,1.19,(161,61),(164,74),(168,89))
        l(U,1.1,(128,140),(128,181),(128,207))
        for y in (126,159,192):
            l(U,1.2,(150,y+4),(151,y+19),(144,y+27),(132,y+27),ref=True)
        l(M,1.1,(163,138),(160,158),(155,185),(160,213),ref=True)
        craneo(t)
    elif k==1:
        p(TD,(190,46),(177,94),(151,132),(156,136),(179,122),(167,149),(152,173),(176,166),(195,201),(199,136),ref=True)
        p(TD,(81,173),(129,145),(157,127),(142,144),(156,154),(175,145),(119,189),(110,182),(84,211))
        p(TL,(137,170),(164,156),(150,171),(181,185),(153,177))
        p(TD,(77,195),(127,220),(175,201),(165,217),(149,223),(183,234),(180,256),(54,256))
        p(TD,(7,92),(43,61),(53,76),(22,119),(12,128),(41,117),(6,157),ref=True)
        p(TD,(0,172),(54,137),(42,169),(64,177),(28,181),(59,202),(53,247),(0,222),ref=True)
        p(TL,(0,60),(39,45),(15,62),(2,89),ref=True)
        p(S,*[(128-x,y) for x,y in zip(LAPEL_U[:10],LAPEL_V)],*[(128+x,y) for x,y in reversed(list(zip(LAPEL_U[:10],LAPEL_V)))])
        p(D,(106,68),(113,84),(124,95),(128,92),(128,108),(118,104),ref=True)
        l(M,1.17,(98,44),(114,43),(124,46),(128,50),(132,46),(142,43),(158,44))
        l(M,1.23,(128,65),(128,96))
        p(U,(119,61),(125,62),(128,66),(131,62),(137,61),(129,67),(127,67))
        l(M,1.86,(115,95),(120,97),(128,94),(136,97),(141,95))
        craneo(t)
        # La solapa es una cinta de malla, no una diagonal pintada y comprimida.
        p(T,(0,0),(73,0),(89,25),(94,41),(67,52),(0,46),ref=True)
        l(WHT,9,(0,6),(55,7),(76,5),ref=True)
        l(TD,5,(179,51),(171,79),(178,115),ref=True)
        p(TD,(96,101),(118,129),(125,132),(113,136))
        p(TD,(101,235),(89,240),(118,170),(128,156))
        p(TD,(154,142),(166,124),(155,148),(128,165))
        p(TD,(87,40),(84,61),(92,86),(87,82),(83,56),ref=True)
        p(K,(86,166),(93,187),(84,179))
    else:
        p(N,(153,249),(151,162),(165,119),(171,53),(207,49),(219,132),(213,245),ref=True)
        p(ND,(172,126),(185,111),(176,146),(187,169),(161,184),ref=True)
        p(RD,(91,189),(149,144),(144,158),(159,157),(125,187))
        p(RD,(101,229),(153,204),(170,226),(124,216))
        p(S,(81,0),(175,0),(150,39),(128,56),(106,39))
        craneo(t)
        l(K,9,(73,7),(100,38),(128,57),(156,38),(183,7))
        l(N,7,(73,7),(100,38),(128,57),(156,38),(183,7))
        l(RD,19,(170,71),(128,112),(86,71))
        l(G,12,(170,69),(128,108),(86,69))
        l(N,8,(185,40),(173,64),(172,120),ref=True)
        p(RD,(4,84),(54,109),(12,127),(37,114),(1,109),ref=True)
        l(G,7,(3,72),(44,56),ref=True);t.faja(233,256,N)
    return t.fin()


def _vendas(palma=False):
    """Vueltas del lino y pliegues cruzados. La trama cierra en la costura interior."""
    lino=tono('e8e8d9',5);luz=tono('fffbee',5);pliegue=tono('bcc3c5',5)
    gris=tono('898e9c',5);borde=tono('43424c',15)
    t=Lienzo(lino)
    origen,paso=(4,248) if palma else (3,250)
    def y(x,nivel,amplitud,fase):
        a=TAU*(x-origen)/paso
        return nivel+amplitud*(sin(a+fase)+.19*sin(2*a-fase))
    def curva(nivel,amp,fase):
        return [(x,y(x,nivel,amp,fase)) for x in range(-4,262,3)]
    def tira(c,puntos,w):
        t.poly(c,*puntos,*[(x,v+w*(.32+.68*sin(i*pi/(len(puntos)-1)))) for i,(x,v) in reversed(list(enumerate(puntos)))])
    if palma:
        inicio=0
        filas=[(16,13.,-.23),(40,-16.,.13),(62,8.,-.37),(81,11.,.32)]
    else:
        inicio=176
        filas=[(178,0,0),(190,6.,-.23),(204,8.6,.02),(218,-9.,.03),(231,-8.,.14),(244,-5.,.04)]
    t.poly(pliegue,(0,inicio),(43,inicio),(36,inicio+25),(51,inicio+32),(38,inicio+65),(55,256),(0,256))
    t.poly(pliegue,(205,inicio),(256,inicio),(256,256),(196,256),(222,inicio+50),(207,inicio+32),(221,inicio+19))
    for j,fila in enumerate(filas):
        ps=curva(*fila)
        # Una vuelta solapa a la anterior. Los dos perfiles coinciden al cerrar.
        if j in (2,4):t.poly(lino,*ps,*[(x,v+6) for x,v in ps[::-1]])
        tira(pliegue,ps,4.4 if palma else 3.1)
        tira(gris,ps[4:38] if j%2 else ps[49:-2],3.7)
        t.line(borde,1.67 if palma else 1.26,*ps)
        luz0=ps[28:59] if j%2 else ps[22:51]
        tira(luz,[(x,v-.9)for x,v in luz0],-2.8)
        # Tramos cortos de trama desiguales, evitando el aspecto de un guante rígido.
        i=19+(j*17)%47
        tira(gris,[(x,v+4.4)for x,v in ps[i:i+10]],1.48)
    if not palma:
        t.faja(174,177,borde)
        t.faja(178,180,luz)
        t.line(gris,1.4,(2,180),(33,180),(64,181))
        base=brazos(0).copy()
        base[174:]=t.fin()[174:]
        return base
    # El dorso acompaña la palma. El pulgar se envuelve por separado y los dedos quedan libres.
    fin=curva(81,11.,.32)
    t.poly(S,*fin,(264,259),(-5,259))
    t.line(borde,2.65,*fin)
    tira(D,[(x,v+1.) for x,v in fin],7.)
    t.poly(pliegue,(116,23),(157,39),(177,70),(157,63),(150,47))
    t.line(gris,1.9,(125,29),(154,41),(165,54))
    t.poly(lino,(130,124),(255,124),(255,166),(216,159),(173,169),(130,166))
    t.poly(pliegue,(130,124),(160,124),(157,137),(166,149),(152,167),(130,166))
    t.line(borde,2.4,(130,166),(173,169),(216,159),(255,166))
    t.line(gris,2.9,(130,139),(181,147),(223,141),(255,139))
    t.line(luz,2.8,(172,143),(205,140),(218,137))
    t.line(borde,1.9,(130,137),(181,145),(223,139),(255,137))
    base=manos(0).copy()
    # Muestrear la banda de luz sin mezclar piel ni tinta con los texeles de tela.
    piel=base[:,:,3]
    borde=(piel>=32)&(piel<160)
    piel[borde]=np.where(piel[borde]<86,16,240)
    canales=t.fin().reshape(128,2,256,4)
    tela=canales.mean(1).astype('uint8')
    tela[:,:,3]=canales[:,0,:,3]
    base[:52]=tela[:52]
    base[62:85,65:]=tela[62:85,65:]
    return base

@lru_cache(None)
def brazos(k):
    if k==3:return _vendas()
    t=Lienzo(S);p=t.poly
    p(D,(46,0),(129,21),(91,29),(99,64),(84,145),(32,118),(0,124),(0,0))
    p(U,(70,17),(103,26),(84,32),(77,76),(52,68))
    p(D,(217,39),(190,60),(187,31),(162,60),(129,61),(107,48),(86,64),(139,69),(163,81),(168,70))
    p(U,(85,45),(97,53),(135,66),(165,59),(147,68),(121,67),(96,58))
    p(L,(111,41),(130,19),(165,21),(137,25))
    p(D,(177,65),(162,83),(161,100),(146,116),(122,124),(99,117),(94,83),(82,134),(114,143),(149,128),(169,116))
    p(U,(99,112),(117,124),(137,122),(156,113),(138,128),(113,134))
    p(L,(105,106),(117,76),(136,69),(119,89))
    p(U,(222,60),(203,94),(213,125),(242,132),(248,141),(204,133),(192,98))
    p(D,(0,87),(20,123),(29,98),(33,141),(21,146),(40,153),(12,158),(0,146))
    p(D,(61,140),(102,149),(127,142),(114,154),(109,192),(135,201),(107,205),(92,181),(81,214),(83,242),(60,221))
    p(U,(142,142),(168,125),(162,142),(139,163))
    p(D,(196,158),(184,188),(166,210),(149,226),(147,215),(133,228),(142,206),(164,190))
    p(L,(126,191),(139,161),(153,156),(143,179))
    p(U,(31,166),(57,195),(60,234),(47,211))
    # L?nea de inserci?n del deltoides, tabique del b?ceps y tend?n del antebrazo.
    t.line(M,1.35,(98,43),(111,57),(129,62),(147,60),(164,55))
    t.line(M,1.55,(92,84),(96,111),(111,128),(136,130),(151,121))
    p(U,(116,130),(126,143),(126,133),(135,128))
    p(M,(148,91),(158,114),(155,126),(162,114))
    t.line(M,1.56,(170,140),(158,154),(152,170))
    p(U,(96,147),(109,168),(124,206),(111,183))
    p(M,(227,70),(216,92),(218,106))
    t.line(M,1.55,(224,129),(197,137),(180,135))
    if k:
        t.faja(208,255,K);t.faja(212,242,WHT if k==1 else R)
        p(WD if k==1 else RD,(0,211),(97,211),(74,220),(132,223),(110,243),(0,243))
        t.faja(237,241,T if k==1 else N)
        if k==1:
            t.line(WD,1.6,(78,216),(139,221),(246,218))
            t.line(WD,1.8,(71,231),(157,228),(232,230))
        if k==2:t.faja(213,215,G)
    return t.fin()
@lru_cache(None)
def manos(k):
    if k==3:return _vendas(True)
    t=Lienzo([S,WHT,R][k]);p=t.poly
    sombra=[D,WD,RD][k];media=[U,W2,RD][k];luz=[L,BL,RL][k]
    linea=(97,51,26,255) if not k else K
    if k:
        t.faja(0,20,T if k==1 else N)
        t.line(TD if k==1 else K,4,(3,19),(252,19))
        p(sombra,(138,28),(168,43),(220,30),(171,53))
    # Palma, hueco en la base del pulgar y tendones del dorso.
    p(sombra,(18,43),(58,67),(74,100),(58,86),(28,89),(46,76))
    t.line(linea,1.9,(24,55),(55,68),(70,91))
    t.line(media,2.4,(111,101),(134,78),(162,74))
    t.line(linea,1.7,(163,101),(171,75),(181,67))
    t.line(media,2,(197,96),(207,77),(216,77))
    for j in (0,129):
        p(sombra,(j+6,127),(j+26,127),(j+32,176),(j+19,217),(j+23,247),(j+4,252))
        if k==1:
            t.line(K,9,(j,180),(j+128,180));t.line(T,5,(j,180),(j+128,180))
            p(S,(j,185),(j+128,185),(j+128,256),(j,256))
        piel=K if k==2 else (97,51,26,255)
        t.line(linea,2.4,(j+16,158),(j+33,164),(j+42,162))
        t.line(piel,2.3,(j+29,207),(j+48,203),(j+67,205))
        t.line(piel,2.3,(j+78,193),(j+98,189),(j+106,183))
        if k!=2:
            p(L,(j+47,217),(j+69,216),(j+72,236),(j+49,238))
            t.line(U,1.8,(j+46,236),(j+48,219),(j+64,217),(j+70,220))
    return t.fin().reshape(128,2,256,4).mean(1).astype('uint8')
@lru_cache(None)
def piernas(k,h):
    t=Lienzo(S);p=t.poly;l=t.line
    # Los bordes de la abertura y los pliegues siguen el cambio de material de la malla.
    p(D,(7,73),(66,73),(60,109),(89,132),(119,147),(116,160),(66,140),(8,183),(0,157))
    p(U,(85,128),(118,145),(137,151),(155,140),(144,153),(116,157))
    p(L,(108,102),(123,97),(133,125),(110,116))
    p(D,(175,103),(175,124),(166,135),(158,158),(170,145),(191,141),(204,125))
    p(D,(101,153),(144,161),(170,148),(153,173),(114,164),(100,168),(71,203),(45,234),(31,177),(59,152))
    p(M,(92,104),(109,132),(126,146),(118,145))
    p(M,(161,119),(155,145),(144,153),(156,146))
    l(U,1.7,(93,163),(107,185),(107,210),(99,219))
    p(U,(118,157),(124,162),(146,165),(158,162),(148,169),(121,164))
    p(U,(188,144),(214,155),(224,187),(198,168))
    p(D,(185,178),(170,204),(157,212),(141,235),(144,211),(159,202))
    p(L,(118,174),(133,185),(115,215))
    p(D,(0,182),(8,160),(35,186),(23,206),(18,228),(29,255),(0,255))
    p(U,(25,165),(54,189),(47,200),(42,181))
    fin=[89,212,110][k]
    t.faja(0,fin,B if k!=2 else N)
    t.faja(0,21,TD if k==0 else (BD if k==1 else ND))
    if not k:
        t.faja(5,17,T);t.faja(19,22,I)
        l(TL,2,(63,7),(194,7))
        p(BD,(77,24),(86,27),(87,56),(72,58),ref=True)
        p(BD,(106,49),(128,54),(150,49),(138,58),(118,58));p(BD,(0,60),(61,59),(88,89),(50,75),(16,89),(0,88))
        t.faja(86,89,I)
    elif k==1:
        t.faja(3,19,A);t.faja(9,12,AD)
        p(BD,(80,20),(121,57),(104,47),(115,61),(67,50),ref=True)
        for ps in [[(3,61),(78,59),(139,115),(69,93),(94,128),(31,104),(69,153),(0,130)],
                   [(110,64),(161,64),(130,120),(178,72),(151,127),(152,147),(120,136),(94,100),(122,113)],
                   [(216,62),(182,121),(164,132),(214,122),(248,77),(238,121),(255,127),(255,63)],
                   [(0,126),(116,157),(52,153),(104,182),(61,170),(86,194),(41,211),(0,211)],
                   [(190,136),(238,148),(199,162),(116,182),(169,163),(134,170)],
                   [(255,163),(201,179),(216,183),(171,207),(159,193),(137,209),(114,185),(63,210),(255,212)]]:p(BD,*ps)
        p(BH,(86,92),(96,69),(111,86),(96,79))
        p(BH,(129,151),(187,143),(169,151),(148,153),(117,165))
        p(K,(70,204),(111,212),(154,199),(181,212),(50,212))
        # Pliegues radiales desde el cintur?n, la entrepierna, la corva y la ca?a.
        t.faja(21,58,B)
        for x,dx in [(99,-11),(108,-4),(119,5),(132,6),(146,12),(158,21),(32,12),(212,1)]:
            p(BD,(x-3,21),(x+dx,58),(x+2,21))
            l(K,1.45,(x,24),(x+dx*.61,44))
        t.faja(60,141,B)
        p(BD,(0,60),(97,60),(75,81),(64,121),(45,144),(0,153))
        p(BD,(157,61),(201,61),(177,94),(184,68))
        p(BD,(117,61),(128,61),(135,85))
        p(K,(92,63),(81,102),(89,81))
        p(BD,(171,111),(183,138),(196,142),(176,150))
        p(BD,(67,137),(97,145),(79,147))
        l(K,1.84,(183,117),(186,137),(197,144))
        l(K,2.1,(88,155),(124,167),(168,148))
        l(K,2.5,(82,177),(112,196),(136,209),(180,181))
        p(K,(168,206),(199,186),(193,196),(175,205))
        # Ca?da de tela desde la entrepierna. El pa?o se recoge sobre el empeine.
        t.faja(21,211,B)
        l(BD,1.8,(128,22),(128,58))
        p(BD,(126,22),(125,51),(116,57),(128,52),(138,58),(130,48),(130,22))
        p(K,(128,33),(127,56),(114,58),(126,54))
        p(BD,(42,61),(107,61),(151,96),(86,70),(143,107),(93,83),(108,116),(63,136),(13,152))
        p(K,(58,62),(101,65),(134,86),(106,69))
        p(BD,(0,60),(38,63),(68,106),(72,131),(0,143))
        p(BD,(188,69),(176,106),(193,143),(218,144),(201,110))
        p(BD,(0,129),(40,141),(93,137),(119,123),(94,143),(51,153),(14,149))
        p(BD,(202,121),(176,144),(180,135))
        for y,dy,w in [(132,31,64),(155,32,63),(177,26,54)]:
            xmid=126-(y-144)*.14
            borde=[(xmid+w*x,y+dy*(1-abs(x)**1.92)-x*(9 if y==132 else 5 if y==155 else 2)) for x in np.linspace(-1,1,18)]
            p(BD,*borde,*[(x,v+(14 if y<155 else 10)*(1-abs((x-xmid)/w))) for x,v in reversed(borde)])
            l(K,1.32,*[(x,v+2) for x,v in borde[4:-2]])
            if y>140:l(BH,1,*[(x,v-3) for x,v in borde[5:-4]])
            l(BD,6,*[(x-128,v+2) for x,v in borde[8:]])
            l(BD,6,*[(x+128,v+2) for x,v in borde[:10]])
        p(K,(169,200),(187,180),(179,195),(150,211))
        p(BD,(67,198),(128,210),(175,203),(185,212),(57,212))
        t.faja(210,217,K) if h==1 else t.faja(210,212,K)
    else:
        p(ND,(91,26),(128,58),(150,41),(137,57),(83,58),ref=True)
        p(ND,(0,62),(90,64),(130,91),(111,84),(117,102),(73,78),(84,100),(0,104))
        p(NL,(113,65),(125,73),(147,94),(133,88))
        l(G,12,(191,20),(190,57));l(G,13,(190,60),(190,87),(169,104))
        l(G,9,(0,102),(166,102),(190,82),(217,102),(256,102))
        t.faja(108,110,K)
    return t.fin()
@lru_cache(None)
def pies(h):
    t=Lienzo([S,WHT,N][h]);p=t.poly;l=t.line
    if h:
        x=T if h==1 else G;cl=WD if h==1 else NL;d=TD if h==1 else ND
        t.faja(0,16 if h==1 else 54,x)
        t.faja(16 if h==1 else 54,20 if h==1 else 60,d)
        p(cl,(71,21 if h==1 else 60),(88,58),(110,75),(85,70),(101,86),(71,99),(44,114),(21,100),(41,85),(63,64),ref=True)
        l(K,15,(128,14 if h==1 else 62),(128,115));l(x,10,(128,14 if h==1 else 62),(128,115))
        if h==2:
            l(ND,46,(128,44),(128,109))
            for y in range(58,103,10):
                l(NL,5,(102,y),(154,y+4));l(NL,4,(106,y+4),(151,y))
        else:
            p(TD,(83,116),(97,107),(108,105),(128,105),(128,121),(81,121),ref=True)
            p(T,(87,116),(101,107),(128,107),(128,120),(87,120),ref=True)
        t.faja(118,121,K);t.faja(122,131,WD if h==1 else d);t.faja(124,126,WD if h==1 else x);t.faja(132,142,K)
    else:
        p(D,(0,71),(39,81),(71,103),(110,112),(168,113),(150,130),(0,135))
        p(U,(52,94),(103,108),(85,110))
        p(L,(131,103),(152,92),(161,107))
        t.faja(141,185,S);p(D,(0,156),(22,160),(63,168),(71,182),(0,182))
        p(L,(27,152),(53,152),(57,168),(37,171))
    p(K,(86,142),(145,142),(145,181),(86,181))
    p(WD,(95,142),(138,142),(138,181),(95,181))
    p(WHT,(99,142),(138,142),(138,181),(99,181))
    for x,X,col in [(154,253,T),(159,184,T),(226,242,TD),(243,252,K)]:
        p(col,(x,141),(X,141),(X,180),(x,180))
    t.faja(184,255,A)
    l(AD,2,(0,190),(110,192),(190,187),(256,190))
    p(AD,(0,187),(55,187),(93,192),(136,189),(95,196),(166,205),(81,201),(0,206))
    p(AD,(99,217),(172,200),(211,193),(181,206),(236,216),(195,210),(165,220))
    l(AH,2,(56,214),(116,209),(146,204));l(AD,3,(0,219),(255,219))
    p(AD,(0,223),(27,224),(68,254),(0,254))
    p(AD,(112,225),(179,232),(141,236),(166,255),(106,255))
    return t.fin()
@lru_cache(None)
def cabello(k):
    if k==1:
        base,dark,high=tono('12182a',10),tono('070911',11),tono('2a364b',10)
    elif k==3:
        base,dark,high=tono('5b2b18',10),tono('29130f',11),tono('a75a29',10)
    else:
        base,dark,high=tono('732131',12),tono('310f20',12),tono('ba4443',12)
    t=Lienzo(base)
    # Un brillo lateral se estrecha sobre la punta de cada mechón.
    for i,x in enumerate((0,84,168)):
        t.poly(dark,(x,0),(x+31,0),(x+25,41),(x+37,87),(x+38,164),(x,164))
        t.poly(dark,(x+86,0),(x+70,0),(x+79,66),(x+62,164),(x+86,164))
        if k==1:
            if i==2:t.poly(high,(x+40,28),(x+54,54),(x+48,50),(x+43,99),(x+40,60))
        elif i!=1:t.poly(high,(x+36,23),(x+54,56),(x+46,49),(x+49,118),(x+39,68))
    t.faja(166,255,dark)
    for x in range(0,265,54):t.poly(base,(x,166),(x+53,166),(x+42,205),(x+49,249))
    return t.fin()
@lru_cache(None)
def rampa():
    a=np.full((64,64,4),255,'uint8')
    for i,c in enumerate([(69,57,38),(45,28,21),(16,63,58),(7,32,28),(73,29,25),(80,81,76),
                           (21,24,41),(91,53,18),(88,61,24),(17,18,24),(19,23,37),(6,9,15),(60,20,19),
                           (22,20,18),(11,11,11),(0,0,0)]):
        for x in range(64):
            a[i*4:i*4+4,x,:3]=np.rint(np.array(c)*(1 if x<23 else .72 if x<35 else .28 if x<43 else 0))
    # Una sola sombra cálida en piel y en la carta facial.
    for fila in (0,13,14):
        a[4*fila:4*fila+4,:,:3]=0
        corte=38 if fila>=13 else 31
        a[4*fila:4*fila+4,:corte,:3]=(35,51,43)
    return a
def mapas(r,iris):
    pk,tk,gk,lk,bk=digitos(r)
    return dict(torso=pecho(tk),brazo=brazos(gk),pierna=piernas(lk,bk),pie=pies(bk),
                cara=cara(r['expresion'],r.get('roca',False)),ojos=ojos(iris,r.get('roca',False)),pelo=cabello(pk),mano=manos(gk),rampa=rampa())
import model_render as mr, texture_b3 as tb, injertar_ropa as ir
from awg_vertex_buffer import AwgVertexBuffer,be32,set32
from b3_gateway import DrawTable,WINDOW_BUDGET
from skin_slots import SkinSlots
import struct
ORIGEN='38b9c4a8214955b4bff9ee2168e09d042818b3241246e7fc58ac4d26dd13240e'
TEX=dict(torso=7,brazo=9,pierna=14,pie=15,cara=17,ojos=4,pelo=18,mano=13,rampa=1)
DRAWS=dict(torso=1,brazo=3,pierna=5,pie=6,cara=9,ojos=17,pelo=10,izq=18,der=13)
def material(k):
    return 'mano' if k in ('izq','der') else k

def plantilla(raw):
    m=mr.Model(raw)
    assert m.avb.n==len(np.unique(m.tris))
    # Cuatro entradas nuevas al final. No cambia el índice de los huesos existentes.
    v=m.avb.grow(m.avb.n,m.avb.n_ib+8)
    tab=SkinSlots(v).table
    extra=[m.bone(s+'HANDROT') for s in 'LR']+[m.bone('L00_'+s+'HAND') for s in 'LR']
    p=v.awg0+be32(v.data,v.awg0+0x38)+len(tab)*4
    assert v.data[p:p+16]==bytes(16) and all(j not in tab for j in extra)
    struct.pack_into('>4I',v.data,p,*extra)
    set32(v.data,v.awg0+0x3c,len(tab)+4)
    assert SkinSlots(v).table==tab+extra
    return mr.Model(bytes(v.data))
def indices(p,m):
    lookup={n:m.bone(str(n)) for n in np.unique(p['b'])}
    if any(v is None for v in lookup.values()):raise ValueError(lookup)
    return np.array([lookup[x] for x in p['b']])
def geo(p,m):
    return dict(P=p['P'],N=p['N'],UV=p['UV'],tris=p['tris'],bones=indices(p,m))
def variante(r,lab):
    gesto=int(lab.split('_')[1][1:])
    if lab.endswith('FACE'):return mirada(rostro(r['expresion'],r.get('roca',False))[1],r['expresion'],gesto),'ojos'
    if lab.endswith('HAND'):return mano(1 if lab.endswith('LHAND') else -1,digitos(r)[2],gesto),'mano'
    raise ValueError(lab)
def acondicionar(data,activos,proteger):
    # Se construye el nuevo contenedor en memoria con relleno neutro en zonas sin uso.
    b=bytearray(data)
    for t in tb.parse_azt(data)[1]:
        if t['idx'] not in activos:
            p=t['bitmap_abs'];n=t['size']-128
            b[p:p+n]=bytes(n)
    v=AwgVertexBuffer._parse(b)
    for i in range(v.n_awg):
        v=AwgVertexBuffer._parse(b,awg=i)
        d=DrawTable(v)
        ii=np.frombuffer(b,dtype='>u2',offset=v.ib_abs,count=v.n_ib)
        en_uso=np.zeros(v.n_ib,bool)
        for q in d.draws:
            start,n=q['B']
            if n:en_uso[start:start+(n*3 if q['prim']==4 else n+2)]=True
        ii[~en_uso]=0
        a=np.frombuffer(b,dtype=v.window_struct().dtype,offset=v.vb0,count=v.n)
        used=np.zeros(len(a),bool);used[ii[en_uso]]=True
        a[~used]=np.zeros(1,dtype=a.dtype)
        # Rejilla binaria fina, sin tocar las matrices ni los pesos.
        for key,paso in [('nrm',2048),('uv',8192)]:
            a[key][:]=np.rint(a[key]*paso)/paso
        # Los bordes de uni?n conservan la precisi?n nativa. Se redondean los interiores.
        libre=used.copy()
        libre[proteger[i]]=False
        a['pos'][libre]=np.rint(a['pos'][libre]*16384)/16384
    return bytes(b)

def armar(amb,seleccion,colores,iris,pelo_rgb):
    anfitrion=0
    if type(anfitrion)!=int or anfitrion!=0:raise ValueError('Anfitrión fuera del catálogo')

    p=seleccion['piezas']
    if p['cola']!='ninguno':
        raise ValueError('Darío no tiene cola')
    r=dict(seleccion,roca=p['cabeza'].endswith('_roca'),
           piezas=dict(pelo=p['cabeza'].removesuffix('_roca'),torso=p['pectoral'],guantes=p['hombros'],
                       pantalon=p['caderas'],botas=p['botas']))
    m=plantilla(amb)
    a=piezas(r)
    maps=mapas(r,iris)
    for k,color in zip(('torso','pierna','mano','pie'),colores):
        grupo={'torso':'pectoral','pierna':'caderas','mano':'hombros','pie':'botas'}[k]
        if p[grupo]=='ninguno':
            continue
        for tex in (('brazo','mano') if k=='mano' else (k,)):
            img=maps[tex]
            # Filas 0 y 1 son dermis, 15 es tinta. El pelo tiene su atlas propio.
            mask=(img[:,:,3]>=32)&(img[:,:,3]<160)
            if tex=='pie':
                # El atlas 15 comparte botas, solapas y fajín. El pie termina en la fila 139.
                mask[140:]=False
            maps[tex]=matizar(img,color,mask)
    if p['pectoral']=='cruzado':
        img=maps['pie']
        borde=np.zeros(img.shape[:2],dtype=bool)
        borde[144:180,152:]=np.isin(img[144:180,152:,3],(32,48))
        maps['pie']=matizar(img,colores[0],borde)
    if 'pelo' in a:
        img=maps['pelo']
        maps['pelo']=matizar(img,pelo_rgb,img[:,:,3]!=240,{1:57,2:136,3:115}[digitos(r)[0]])

    jobs=[];weights=[]
    for k,p in a.items():
        i=DRAWS[k];mat=material(k)
        jobs.append(dict(host=i,zona=k,quitar=np.full(len(m.tris),not jobs,bool),
            prim_destino=m.table.draws[i]['prim'],rgba=maps[mat],tex_destino=TEX[mat],rampa=TEX['rampa'],**geo(p,m)))
        weights.extend(p['w'])
    data,rep=ir.injertar_ropa_multi(m.data,m,jobs)
    avb=AwgVertexBuffer._parse(data)
    if avb.n>WINDOW_BUDGET:raise ValueError('Más de 3261 ventanas')
    dt=DrawTable(avb)
    for j in jobs:
        idx=dt.draws[j['host']]['material'];flags=dt.materials[idx]['flags']
        dt.set_material(idx,tex=j['tex_destino'],ramp=TEX['rampa'],flags=(flags[0]&~0x80000040,flags[1]))
    vb=np.frombuffer(avb.data,dtype=avb.window_struct().dtype,offset=avb.vb0,count=avb.n)
    vb['w'][:len(weights)]=weights
    ir._escribir_textura(avb.data,TEX['rampa'],maps['rampa'])
    # Todas las variantes rígidas, incluidas las siete miradas auxiliares.
    aux=[]
    pt=np.concatenate([m['P'] for m in a.values()])
    _,rev,cnt=np.unique(np.round(pt,7),axis=0,return_inverse=True,return_counts=True)
    proteger={0:np.flatnonzero(cnt[rev.ravel()]>1)}
    for lab,idx in m.variants().items():
        p,key=variante(r,lab);g=geo(p,m)
        proteger[idx]=np.arange(11 if key=='mano' else len(g['P']))
        aux.append(dict(awg=idx,marco=m.worlds()[g['bones'][0]],tex=TEX[key],ramp=TEX['rampa'],**g))
    data,rr=ir.injertar_variantes_mano(bytes(avb.data),aux)
    rep.update(atlas={k:TEX[k] for k in {material(z) for z in a}|{'rampa'}},
        auxiliares=rr,mezclas=int(np.count_nonzero(np.array(weights)<1)),paleta=SkinSlots(avb).table)
    return acondicionar(data,set(rep['atlas'].values()),proteger),rep
