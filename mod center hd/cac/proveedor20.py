# mod20v1 freezer bb5bb9d224463ef1288272bc6a1fe037defd7ac86a046f00ecba72879b79140e cuernos corona lisa cuernos_roca corona_roca lisa_roca kryos blizz kryos_roca blizz_roca nacar quilla ninguno aletas boveda ninguno placas hoz ninguno aguja remo ninguno garras grebas veloces 0 1 2
"""Atlas y rampas propios del piloto. El alfa DXT3 selecciona bandas de luz."""
import numpy as np
from PIL import Image
CHARTS={'aleta':(64,224,64,32),'flanco':(64,192,64,32),'tronco':(0,0,128,144),
        'brazo':(128,0,128,128),'pierna':(128,128,128,128),'cola':(0,144,128,48)}
DEST={'tronco':(0,0,256,256),'brazo':(0,0,256,256),'pierna':(0,0,256,256),
      'aleta':(0,104,128,120),'flanco':(128,104,128,120),'cola':(0,0,256,104)}
def atlas(ficha,placas=True):
    tiles={k:np.zeros((256,256,4),np.uint8) for k in ['tronco','brazo','pierna','detalle']}
    lienzo=tiles['detalle']
    pal=[(228,184,229,0),(57,213,218,34),(241,139,121,68),(76,80,127,85),
         (231,243,243,102),(22,18,44,255),(121,94,172,136),(210,112,72,170)]
    for i,c in enumerate(ficha.get('partes',[])[:4]):
        if any(c):pal[i]=(*c[:3],pal[i][-1])
    for i,c in enumerate(pal):
        x,y=16*(i%4),224+16*(i//4)
        lienzo[y:y+16,x:x+16]=c
    # Detalles a cuatro muestras por eje para resistir la cuantización DXT3.
    for nombre,(x,y,w,h) in DEST.items():
        v,u=np.mgrid[:4*h,:4*w]
        u=((u+.5)/4-2)/(w-4);v=((v+.5)/4-2)/(h-4)
        if nombre=="cola":u,v=v,u
        if nombre=="tronco":u=.5+.5*u
        A=np.zeros((*u.shape,4),float)
        def paint(mask,r,lum=0):
            c=pal[r] if isinstance(r,int) else r
            A[mask]=c
            A[mask,:3]+=lum if np.isscalar(lum) else lum[mask,None]
        def borde(d,r,lim=.012,grosor=.035):
            paint(d<grosor+lim,5);paint(d<grosor,4)
            paint(d<lim,5);paint(d<0,r)
        def joya(X,Y):
            d=X**2+Y**2
            paint(d<1.34,5);paint(d<1.25,4,9)
            paint(d<1.13,5);paint(d<1,1,-83)
            paint((X+.15)**2+(Y+.1)**2<.72,1,-57)
            paint((X+.21)**2+(Y+.07)**2<.57,1,-16)
            paint((X-.09)**2+(Y-.19)**2<.51,1,-45)
            paint((X+.28)**2+(Y+.25)**2<.34,1,17)
            paint((d<.985)&(d>.795)&(Y>.11)&(X>.03),1,42)
            paint(((X+.42)/.19)**2+((Y+.42)/.26)**2<1,(208,255,255,255))
        def costilla(t,mask):
            k=t%1
            paint((k<.089)&mask,(63,32,53,255));paint((k>.945)&mask,2,23)
        a=np.abs(u-.5)*2
        if nombre=='tronco':
            # v sube desde la pelvis. El eje medio se conserva a ambos lados.
            paint(u==u,6,-29)
            paint((a>.24)&(a<.45),6,-7)
            paint((a>.51)&(a<.82),6,-16)
            abdomen=(.185-.085*((v-.32)/.19)**2)
            borde(a-abdomen,7,.009,.038)
            costilla(12*v-.41*a,(a<abdomen)&(v<.48))
            y0=.599-.028*np.sin(10*a)+.098*(a/.50)**4
            y1=.813+.027*(a/.45)**2
            pect=np.maximum.reduce([y0-v,v-y1,.009-a,a-.485])
            borde(pect,6,.005,.024)
            # Del esternón a las axilas. Las franjas siguen el arco de
            # la placa y nacen en punta para que se lean de tres cuartos.
            ala=(a-.22)/.22
            labio=v-y0
            bajo=(pect<-.018)&(labio<.094+.042*ala**2)
            paint(bajo,6,-44)
            paint(bajo&(labio<.048+.036*ala**2),6,-61)
            abanico=v-y0-.102+.08*ala
            paint((pect<-.022)&(ala>.33)&(abanico>0)&(abanico<.012+.02*ala),6,-42)
            paint((pect<-.022)&(ala>.54)&(abanico>0)&(abanico<.009),6,-96)
            paint((pect<-.015)&(labio<.022),6,-73)
            surco=.038+.21*(v-.724)**2
            paint((pect<-.012)&(a<surco),6,-38)
            luz=v-.749-.026*np.cos(11*a)
            paint((pect<-.023)&(luz>-.011),6,17)
            paint((pect<-.021)&(luz>.016),6,41)
            paint((pect<-.022)&(luz>.019)&(a>.115)&(a<.216),6,64)
            # Dos omóplatos de nácar y surco dorsal. El espejo UV sitúa
            # la columna en a=1. La cintura y el cuello quedan fuera.
            placa=(a>.527)&(v>.345)&(v<.813)
            ala=1-a
            yb=.491+.234*np.abs(ala-.084)/.39
            d=np.maximum.reduce([yb-v,v-.784-.018*np.cos(9*ala),.025+.082*np.maximum(v-.6,0)*5-ala,ala-.419])
            paint(placa&(d<.022),5)
            paint(placa&(d<.015),4,-26)
            paint(placa&(d<.002),3,-28)
            paint(placa&(d<-.007),6,-45)
            paint(placa&(d<-.017)&(v>yb+.041),6,-13)
            paint(placa&(d<-.033)&(v>yb+.079),6,4)
            canto=v-.711+.056*np.sin(10*ala)
            paint(placa&(d<-.023)&(canto>.014),6,24)
            paint(placa&(d<-.022)&(canto>.038),6,41)
            junta=ala+.42*(v-.46)
            paint(placa&(junta<.072)&(v<.50),3,-8)
            paint(placa&(ala<.014)&(v>.503)&(v<.801),3,-18)
            # Costillas bajas de la coraza, bajo la curva dorsal.
            f=v+.24*ala-.062*np.cos(5*ala)
            lateral=placa&(v<yb-.024)&(ala>.08)&(ala<.467)
            paint(lateral&(f>.414)&(f<.47),6,-46)
            paint(lateral&(f>.47)&(f<.495),6,9)
            paint((v>.847)&(a<.53),2)
            paint((v>.824)&(v<.847)&(a<.54),4)
            paint((np.abs(v-.845)<.004)&(a<.54),5)
            paint((v>.811)&(a>.49),2)
            costilla(26*v-.65*np.sin(7*a),v>.859)
            paint((v>.85)&(np.abs(v-.867-.67*a)<.008),5)
            d=v-.464+.112*a+.018*np.cos(11*a)
            paint(np.abs(d)<.027,5);paint(np.abs(d)<.018,4)
            X=(u-.5)/.061;Y=(.529-v)/.12
            paint((X**2+Y**2)<1,3)
            d=v-.197+.032*np.cos(8*a)
            paint(d<0,3,-14);paint(np.abs(d)<.033,5);paint(np.abs(d)<.022,4)
        elif nombre in ('brazo','pierna'):
            br=nombre=='brazo'
            # Deltoides y cuádriceps. El frente queda en u=.5 y la cara
            # exterior en .75. La costura de atrás une u=0 con u=1.
            paint(u==u,2,-14)
            vuelta=np.cos(2*pi*u)
            frente=1+vuelta
            tend=(.146 if br else .194)+.046*vuelta
            limite=(.47 if br else .48)-.07*frente
            centro=.51+(.054 if br else .035)*np.sin(8*v)
            d=np.abs(u-centro)
            masa=d+(.176 if br else .126)*((v-.258)/.23)**2
            paint((masa<.264)&(v<limite),2,3)
            paint((masa<.178)&(v<limite-.036),2,16)
            # Destello en punta y sombra inferior del deltoides o del vasto externo.
            arco=v-.239-.405*(u-.488)**2
            paint((d<.113)&(arco<.077-.65*d)&(arco>-.145+.84*d),2,37)
            haz=(d+.71*np.abs(arco-.041))-.184
            paint((haz>0)&(haz<.051)&(v>.188)&(v<limite),2,-51)
            paint((haz>0)&(haz<.012)&(v>.229)&(v<limite-.022),2,-109)
            paint((a>.63)&(v<.39),2,-24)
            paint((a>.80-.15*v)&(v>.21)&(v<.39),2,-43)
            # Dos haces convergen cerca de la articulación.
            pliegue=u-(.648+.019*np.cos(17*v)-.072*(v/.44)**3)
            largo=(v>.159)&(v<.412)
            paint((pliegue>0)&(pliegue<.057)&largo,2,-33)
            paint((np.abs(pliegue)<.005)&(v>.234)&(v<.385),2,-111)
            interior=u-.384-.056*((v-.20)/.22)**2
            paint((interior<0)&(interior>-.057)&(v>.265)&(v<.455),2,-44)
            paint((np.abs(interior)<.004)&(v>.302)&(v<.414),2,-111)
            paint((v<tend)&(a<.58),2,-30)
            paint((v<tend-.018)&(a<.53),2,9)
            paint((v<tend-.034)&(a<.31),2,28)
            # Segmentos curvos. Dos anchos distintos, sin estrías
            # longitudinales que corten cada anillo.
            ritmo=v*(9.6 if br else 10.1)+(.36-.2*v)*vuelta+.091*np.sin(21*v)
            fase=ritmo-np.floor(ritmo)
            paint((fase<.141)&(v<.558),2,-77)
            paint((fase<.071)&(v<.558),2,-130)
            paint((fase>.891)&(v<.536)&(a<.52),2,33)
            codo=v-limite
            paint((codo>-.014)&(codo<.026)&(a<.41),2,-42)
            paint((np.abs(codo)<.006)&(a<.27),2,-117)
            paint((codo>.026)&(codo<.044)&(a<.17),2,24)
            # Brazal y espinillera marfil. Bisel oscuro bajo el labio.
            b=v-(.591-.079*np.exp(-a*a*19)+.016*np.cos(12*a))
            paint(b>-.012,5);paint(b>0,4)
            paint((b>.033)&(b<.044),3)
            canto=(.28 if br else .31)+.052*np.cos(13*v)
            paint((b>.044)&(a>canto),4,-26)
            paint((b>.044)&(a>canto+.16),4,-46)
            paint((b>.044)&(a>.86),4,-66)
            paint((b>.044)&(b<.073),4,-34)
            paint((b>.009)&(b<.022),4,11)
            # Cerco del protector y reflejo del bisel.
            arista=v+.21*a
            paint((b>.109)&(a>.29)&(arista>.88)&(arista<.901),4,-38)
            paint((b>.079)&(a>.54)&(arista>.98)&(arista<.997),3,-6)
            paint((v>.903)&(v<.94),4,-54)
            paint((v>.907)&(v<.92),4,7)
            paint((v>.939)&(v<.957),3);paint(v>.963,4,8)
            X=(u-(.635 if br else .5))/(.097 if br else .090)
            Y=(v-(.753 if br else .688))/(.164 if br else .092)
            if not br:
                d=a-.176+.067*(v-.72)
                paint((v>.675)&(d<.016),5)
                paint((v>.675)&(d<0),7)
                costilla(17*v+.21*a,(v>.675)&(d<0))
            joya(X,Y)
        elif nombre=='cola':
            paint(u==u,0);paint(a<.453,3)
            paint(a<.422,6,-47);paint((a<.368)&(a>.265),6,-20)
            paint((a>.479)&(a<.71),0,17)
            k=(v*17+.20*np.cos(u*6.283))%1
            paint((k<.129)&(a>.453),(82,41,97,51))
            paint((k<.106)&(a<=.453),5)
            paint(v>.944,3)
        else:
            paint(u==u,7)
            if nombre=='aleta':
                # La cara superior es la mitad positiva del seno.
                paint(u<.5,3,-11)
                paint((v*8%1<.136)&(u>.5),5)
                paint((u>.65)&(u<.784)&(v*8%1>.136),7,30)
                d=np.minimum.reduce([np.abs(u-.5),np.abs(u-1),np.abs(u)])
            else:
                d=np.minimum.reduce([np.abs(u-.5),np.abs(u-1),np.abs(u)])
                paint(u<.5,3)
                paint((v*6%1<.14)&(u>.5),5)
            paint(d<.071,5);paint(d<.047,4)
            if nombre=='aleta':
                paint(v<.226-.105*np.sin(6.283*u),5)
                paint(v<.196-.106*np.sin(6.283*u),4)
            paint(v>.905,4)
        if not placas and nombre in ('tronco','brazo','pierna'):
            paint(u==u,0)
            if nombre=='tronco':
                paint(v<.194-.035*np.cos(8*a),3)
                paint((v>.18)&(v<.20),5)
                paint((np.abs(v-y0)<.006)&(a<.45),3)
                paint((a<.009)&(v>.58)&(v<.828),3)
                for k in (.305,.402,.505):
                    paint((np.abs(v-k-.012*np.cos(17*a))<.004)&(a<.16),3)
                paint((a>.74)&(a<.79)&(v>.27)&(v<.78),0,-26)
            else:
                paint((a>.25+.06*np.cos(14*v))&(a<.41),0,-29)
                paint((np.abs(a-.18-.037*np.cos(15*v))<.006)&(v>.23)&(v<.427),3)
                paint((np.abs(v-.504+.038*np.cos(12*a))<.004)&(a<.28),3)
        tile=A.reshape(h,4,w,4,4).mean((1,3))
        tiles.get(nombre,lienzo)[y:y+h,x:x+w]=np.clip(tile,0,255)
    y,x=np.mgrid[:128,:128]
    X=(x+.5-64)/55;Y=(y+.5-64)/55
    m=X**2/(1-.18*Y)**2+Y**2
    gem=np.zeros((128,128,4),np.uint8)
    gem[:]=pal[5]
    gem[m<1.12]=pal[3];gem[m<.953]=pal[4];gem[m<.735]=pal[5];gem[m<.652]=(16,107,129,34)
    gem[(X+.07)**2+(Y+.042)**2<.44]=(25,166,181,34)
    gem[(X+.168)**2+(Y+.064)**2<.27]=(63,217,224,34)
    gem[((X+.30)/.115)**2+((Y+.234)/.192)**2<1]=(194,255,255,255)
    gem[((X-.375)/.065)**2+((Y-.334)/.113)**2<1]=(166,252,255,255)
    if not placas:lienzo[224:240,48:64]=pal[0]
    if placas:tiles['gema']=gem
    return tiles

def rampa():
    img=np.zeros((64,64,4),np.uint8);img[:,:,3]=255
    for i,c in enumerate([(83,74,47),(79,69,55),(36,94,83),(36,94,83),
                          (84,82,60),(50,53,64),(91,75,68),(83,71,55),
                          (75,70,69),(75,70,69),(91,67,48)]):
        for x in range(64):
            f=1 if x<23 else .59 if x<35 else .26 if x<44 else 0
            img[i*4:i*4+4,x,:3]=np.rint(np.array(c)*f)
    return img




def _normales(p,t):
    a,b,c=p[t].transpose(1,0,2)
    caras=np.cross(b-a,c-a)
    normales=np.zeros_like(p)
    for col in t.T:
        np.add.at(normales,col,caras/np.linalg.norm(caras,axis=1,keepdims=True))
    return normales/np.linalg.norm(normales,axis=1,keepdims=True)

def _hombros(mesh,model,P,N,B):
    # El segundo aro asomaba como una punta sobre el pectoral al alzar el brazo.
    # Misma anatomía con cualquier prenda, antes de separar las costuras UV.
    pesos=np.ones(len(P))
    for lado in 'LR':
        inicio,n=mesh['zonas'][lado+'brazo']
        ids,t=np.unique(mesh['tris'][inicio:inicio+n],return_inverse=True)
        if (n,len(ids))!=(384,194):
            raise ValueError('Perfil del brazo no reconocido')
        s=ids[12:24]
        P[s,0]*=.92
        P[s,1]=.88*P[s,1]+.12*P[s,1].mean()
        P[s,2]*=.65
        # Matar la esquina anterior del deltoides al bajar el brazo.
        # La mitad posterior, que encaja con la aleta, queda intacta.
        radio=(P[ids[33],1]-P[ids[27],1])*.5
        borde=ids[32:34]
        P[borde,0]-=np.sign(P[borde,0])*radio*np.array([.0833,.098])
        P[borde,1]-=radio*np.array([.05134,.0604])
        N[ids[:48]]=_normales(P[ids],t.reshape(-1,3))[:48]
        if not mesh.get('aletas'):
            continue
        inicio,n=mesh['zonas'][lado+'aleta']
        ids,t=np.unique(mesh['tris'][inicio:inicio+n],return_inverse=True)
        if (n,len(ids))!=(96,50):
            raise ValueError('Perfil de aleta no reconocido')
        t=t.reshape(-1,3)
        brazo=model.bone(lado+'ARMROT')
        eje=model.worlds()[brazo][:3,3]
        radio=abs(eje[0])
        p=P[ids]
        # El primer aro queda en el peto. La clavícula y la altura del hombro
        # difieren entre los dos esqueletos US. Perfilar los cinco aros libres
        # por separado, conservando el contorno, las costuras y las UV de autor.
        if model.labels[brazo].startswith('FRZ_'):  # 27
            raiz,ancho=1.15,[.45,.60,.74,.74,.74]
            fondo=[.16,.58,.81,.8042,.80]
            altura=[-.10,.20,.2495,.2245,.1205]
            mezcla=[.26,.36,.60,.65,.65]
        else:                                      # 38
            raiz,ancho=1.196,[.6808,.74,.74,.74,.74]
            fondo=[.23,.58,.75,.7442,.74]
            altura=[-.27,.175,.275,.30,.286]
            mezcla=[.15,.42,.54,.60,.63]
        v=p[8:48].reshape(5,8,3)
        v[:,:,0]*=np.array([raiz,1.01,.9616,.9344,.92])[:,None]
        v[:,:,2]*=np.array(ancho)[:,None]
        v[:,:,2]-=radio*np.array(fondo)[:,None]
        y=v[:,:,1]
        y-=y.min(1,keepdims=True)
        y*=np.array([.92,.77,.77,.78,.79])[:,None]
        y[0]=y[0].mean()+.69*(y[0]-y[0].mean())
        y+=eje[1]+radio*np.array(altura)[:,None]
        p[49]=v[-1].mean(0)
        P[ids]=p
        # La clavícula sigue al pecho. Evitar ARMROT también en el extremo
        # para que la vista rígida del editor no arrastre la aleta al bajar el brazo.
        B[ids[8:48]]=B[ids[49]]=model.bone(lado+'CHN')
        pesos[ids[8:48]]=np.repeat(mezcla,8)
        pesos[ids[49]]=mezcla[-1]
        N[ids]=_normales(p,t)
    return pesos if mesh.get('aletas') else None

def _cola_aguja(mesh,model,P,N,B):
    # La cola Aguja tiene 18 aros de 10 puntos y dos tapas. La cintura
    # y los primeros aros conservan su posición de referencia.
    inicio,n=mesh['zonas']['cola']
    ids,t=np.unique(mesh['tris'][inicio:inicio+n],return_inverse=True)
    if (n,len(ids))!=(360,182):
        raise ValueError('Perfil de cola Aguja no reconocido')
    p=P[ids]
    aros=p[:180].reshape(18,10,3)
    centros=aros.mean(1)
    corto=model.labels[model.bone('T_TAIL5')].startswith('FRZ_')
    if corto:  # 27
        giro,elevacion,ini,fin=15.,5.,2,8
        # Unir la tapa al primer hueso de la cola. La cintura sigue
        # siendo su padre y conserva la mayor parte del peso.
        B[ids[:10]]=B[ids[180]]=model.bone('T_TAIL1')
    else:      # 38
        giro,elevacion,ini,fin=10.7,17.3,3,10
    # Curvar el eje progresivamente y llevar las secciones con él.
    # Cada segmento conserva su longitud durante el giro.
    giro,elevacion=np.deg2rad([giro,elevacion])
    def orientar(f):
        u,v=giro*f,elevacion*f
        c,s,d,r=np.cos(u),np.sin(u),np.cos(v),np.sin(v)
        return np.array([[c,s*r,s*d],[0.,d,-r],[-s,c*r,c*d]])
    f=np.clip((np.arange(18)-ini)/(fin-ini),0.,1.)
    f=f*f*(3-2*f)
    giros=np.array([orientar(x) for x in f])
    medios=np.array([orientar(x) for x in .5*(f[1:]+f[:-1])])
    pasos=(medios@np.diff(centros,axis=0)[:,:,None])[:,:,0]
    destino=np.vstack((centros[0],centros[0]+np.cumsum(pasos,axis=0)))
    local=(aros-centros[:,None])@giros.transpose(0,2,1)
    aros[ini+1:]=(local+destino[:,None])[ini+1:]
    if not corto:
        # En 38, recoger la profundidad del tramo móvil y cambiar de
        # articulación donde cruza el eje. Reduce los pliegues en vista rígida.
        delta=aros[2,:,2].mean()-aros[3:,:,2].mean(1,keepdims=True)
        aros[3:,:,2]+=.0325*np.maximum(delta,0.)
        B[ids[90:110]]=model.bone('T_TAIL3')
        B[ids[120:140]]=model.bone('T_TAIL4')
    p[-1]=aros[-1].mean(0)
    P[ids]=p
    N[ids[ini*10:180]]=_normales(p,t.reshape(-1,3))[ini*10:180]
    N[ids[-1]]=giros[-1]@N[ids[-1]]

def desplegar(mesh,model):
    import partes_nativas as pn
    P,N,B=pn.retarget(mesh,model)
    if mesh.get('aguja'):
        _cola_aguja(mesh,model,P,N,B)
    mezcla=_hombros(mesh,model,P,N,B) if 'Lbrazo' in mesh['zonas'] else None
    result={}
    for zona,(start,count) in mesh['zonas'].items():
        chart=zona[1:] if zona[0] in 'LR' else zona
        mat=chart if chart in ('tronco','brazo','pierna','gema') else 'detalle'
        mapping,ids,uv,tris=result.setdefault(mat,({},[],[],[]))
        for i in range(start,start+count):
            dst=[]
            for v,(u,w) in zip(mesh['tris'][i],mesh['uv_hd'][i]):
                if chart in CHARTS:
                    x,y,dx,dy=CHARTS[chart];u=(u-x-2)/(dx-4);w=(w-y-2)/(dy-4)
                    x,y,dx,dy=DEST[chart]
                    if chart=='tronco':u=abs(u-.5)*2
                    if chart=='cola':u,w=w,u
                    u=x+2+(dx-4)*u;w=y+2+(dy-4)*w
                if chart=='gema':
                    u,w=128+110*(u-94)/29,128+110*(w-240)/13
                key=(v,round(u,5),round(w,5))
                if key not in mapping:
                    mapping[key]=len(ids);ids.append(v);uv.append((u/256,w/256))
                dst.append(mapping[key])
            tris.append(dst)
    piezas={k:dict(P=P[ids],N=N[ids],bones=B[ids],UV=np.array(uv),tris=np.array(tris))
            for k,(_,ids,uv,tris) in result.items()}
    if mezcla is not None:
        piezas['detalle']['peso_aletas']=mezcla[result['detalle'][1]]
    return piezas

def cara(mesh,model,ficha):
    import partes_nativas as pn
    if 'rgba256_z' in mesh:
        import base64,zlib
        p,n,b=pn.retarget(mesh,model)
        rgba=np.frombuffer(zlib.decompress(base64.b64decode(mesh['rgba256_z'],validate=True)),np.uint8).reshape(256,256,4)
        return dict(P=p,N=n,bones=b,UV=np.asarray(mesh['UV']),tris=np.asarray(mesh['tris'])),rgba
    f=pn._atlas(mesh,model,ficha)
    rgba=np.repeat(np.repeat(f.pop('rgba'),4,axis=0),4,axis=1)
    return f,rgba

def pesos(avb,model,jobs):
    # injertar_ropa_multi reutiliza en orden los índices libres y luego amplía.
    # Ambos contenedores del piloto utilizan cada ventana de origen.
    assert len(np.unique(model.tris))==model.avb.n
    vb=np.frombuffer(avb.data,dtype=avb.window_struct().dtype,offset=avb.vb0,count=avb.n)
    import partes_nativas as pn
    W=np.asarray(model.worlds())
    offset=0
    for job in jobs:
        if 'peso_aletas' in job:
            vb['w'][offset:offset+len(job['P'])]=job['peso_aletas']
        for i,(p,b) in enumerate(zip(job['P'],job['bones'])):
            label=pn._suffix(model.labels[b])
            if not (label.startswith('T_TAIL') or label.endswith(('ARM2','LEG2'))):continue
            parent=model.parent[b]
            delta=W[b,:3,3]-W[parent,:3,3]
            t=(p-W[b,:3,3])@delta/(delta@delta)
            width=.98 if label.startswith('T_TAIL') else .35
            weight=float(np.clip(.50+t/width,.06,1))
            vb['w'][i+offset]=weight
        offset+=len(job['P'])
    return int(np.count_nonzero(vb['w'][:offset]<1))

def montar(model,ficha,juego,sel,head,body):
    import partes_nativas as pn, injertar_ropa as ir
    from awg_vertex_buffer import AwgVertexBuffer
    from b3_gateway import DrawTable
    import texture_b3 as tb
    maps=ficha['mapas']
    pieces=desplegar(body,model)
    pieces['cara'],maps['cara']=cara(head,model,ficha)
    _,texs=tb.parse_azt(model.data)
    def slots(size):
        return [t['idx'] for t in texs if t['w']==t['h']==size and t['size']-128==size*size]
    full=[name for name in maps if name!='gema']
    if len(slots(256))<len(full) or not slots(64) or ('gema' in maps and not slots(128)):
        raise ValueError('Faltan texturas DXT3 para las superficies del piloto')
    tex=dict(zip(full,slots(256)))
    if 'gema' in maps:tex['gema']=slots(128)[0]
    ramp=slots(64)[0];draws=model.table.draws
    jobs=[];variants=[];hands={}
    def job(name,i,mesh,key):
        jobs.append(dict(host=i,quitar=np.full(len(model.tris),not jobs,bool),zona=name,**mesh,
                         prim_destino=draws[i]['prim'],rgba=maps[key],tex_destino=tex[key],rampa=ramp))
    for side in 'LR':
        bone=pn._resolve(side+'HAND',model.labels)
        draw=next(i for i,d in enumerate(draws) if d['prim']==4 and d['group_bone']==bone)
        for k in (0,1):
            hands[side,k]=desplegar(juego['manos'][side+str(k)],model)['detalle']
        job('mano_'+side,draw,hands[side,0],'detalle')
        for name,awg in model.variants().items():
            if name.endswith('_'+side+'HAND'):
                k=int('_L01_' in name)
                variants.append(dict(awg=awg,tex=tex['detalle'],ramp=ramp,marco=model.worlds()[bone],**hands[side,k]))
    for key,piece in pieces.items():
        used={draws[j['host']]['material'] for j in jobs}
        host=max((i for i,d in enumerate(draws) if d['prim']==5 and d['material'] not in used
                  and not model.mats[d['material']]['env'] and not model.mats[d['material']]['blend']),
                 key=lambda i:draws[i]['B'][1])
        job(key,host,piece,key)
    data,report=ir.injertar_ropa_multi(bytes(model.data),model,jobs)
    avb=AwgVertexBuffer._parse(data)
    dt=DrawTable(avb)
    for j in jobs:
        mat=draws[j['host']]['material'];flags=dt.materials[mat]['flags']
        dt.set_material(mat,tex=j['tex_destino'],ramp=ramp,flags=(flags[0]&~0x40,flags[1]))
    report['mezclas']=pesos(avb,model,jobs)
    ir._escribir_textura(avb.data,ramp,rampa())
    data,hreport=ir.injertar_variantes_mano(bytes(avb.data),variants)
    removed=[]
    for awg in range(1,model.avb.n_awg):
        if awg in {v['awg'] for v in variants}:continue
        aux=AwgVertexBuffer._parse(data,awg=awg);dt=DrawTable(aux)
        for d in dt.draws:dt.set_range(d,d['A'][0],d['A'][1],d['B'][0],0)
        data=bytes(aux.data);removed.append(awg)
    report.update(original=True,raza='freezer',ids=dict(cabeza=sel['cabeza'],cuerpo=sel['cuerpo']),
                  rampa_propia=ramp,atlas=tex,manos=hreport,auxiliares_sin_arte_nativo=removed)
    return data,report

from math import pi

def seleccionar_cuerpo(p, banco):
    ref,alt=(banco['base'],banco['alternativas'])
    # Orden del piloto, incluso cuando cambia el número de superficies de una pieza.
    for z in ref['zonas']:
        nombre=z.lstrip('LR')
        lado=z[0]
        if nombre.startswith('garra') or nombre=='pie':
            if p['botas']=='garras':
                yield ref,z
            elif nombre=='pie':
                yield alt[p['botas']],z
                yield alt[p['botas']],lado+'cania'
            continue
        grupo={'gema':'pectoral','cuello':'pectoral','flanco':'caderas','aleta':'hombros','cola':'cola'}.get(nombre)
        if not grupo or p[grupo]==banco['grupos'][grupo][0]:
            yield ref,z
        elif p[grupo]!='ninguno' and nombre!='cuello':
            yield alt['placas'],z

def cuerpo(p, banco):
    ref,_=(banco['base'],banco['alternativas'])
    campos=('P','N','bindings','bones')
    d=dict(ref,zonas={},seams={},**{k:[] for k in (*campos,'tris','regions','uv_hd')})
    d['aletas']=p['hombros']=='aletas'
    d['aguja']=p['cola']=='aguja'
    for src,z in seleccionar_cuerpo(p,banco):
        start,n=src['zonas'][z]
        ids=slice(start,start+n)
        t=np.asarray(src['tris'][ids])
        vv,ix=np.unique(t,return_inverse=True)
        off=len(d['P'])
        d['zonas'][z]=[len(d['tris']),n]
        d['tris'].extend((off+ix.reshape(-1,3)).tolist())
        for k in campos:
            d[k].extend(src[k][i] for i in vv)
        for k in ('regions','uv_hd'):
            d[k].extend(src[k][ids])
        if src is ref:
            inv={int(v):off+i for i,v in enumerate(vv)}
            for nombre,borde in ref['seams'].items():
                if borde[0] in inv:
                    d['seams'][nombre]=[inv[v] for v in borde]
    return d

def pintar(p, partes):
    def mapas(placas):
        return atlas({'partes':partes},placas)
    a=mapas(True).copy()
    d=a['detalle']
    tinta=(21,23,49,255)
    claro=(229,246,247,102)
    jade=(23,174,181,34)
    if p['pectoral']=='ninguno':
        a.pop('gema')
        a['tronco']=mapas(False)['tronco']
    if p['pectoral']=='quilla':
        y,x=np.mgrid[:128,:128]
        u,v=abs((x-64)/54),(64-y)/54
        g=np.full((128,128,4),tinta,np.uint8)
        g[:]=claro
        g[v<-.76+u*1.36]=tinta
        g[v<-.86+u*1.36]=(64,68,103,85)
        g[v<-.95+u*1.36]=jade
        g[v>.085+.45*u]=tinta
        g[v>.16+.45*u]=(33,58,87,85)
        g[v>.34+.45*u]=jade
        f=u*2.35+abs(v+.076)*1.3
        g[f<.89]=tinta
        g[f<.78]=(14,94,121,34)
        g[f<.57]=jade
        g[(f<.47)&(x<65)]=(97,235,227,34)
        g[((x-58)/3)**2+((y-59)/6)**2<1]=(224,255,255,255)
        a['gema']=g
    for z,k,op in [('aleta','hombros','boveda'),('flanco','caderas','hoz')]:
        if p[k]!=op:
            continue
        x,y,w,h=DEST[z]
        v,u=np.mgrid[:h,:w]
        u=(u-2)/(w-4)
        v=(v-2)/(h-4)
        tile=d[y:y+h,x:x+w]
        tile[:]=claro
        tile[u<.5]=(56,63,103,85)
        dist=v-.50+.23*np.cos(2*pi*u)
        tile[abs(dist)<.185]=tinta
        tile[abs(dist)<.151]=jade
        tile[(abs(dist)<.117)&(u>.55)]=(88,226,223,34)
        tile[v>.824]=tinta
        tile[v>.862]=(211,134,75,170)
        tile[v>.962]=claro
    if p['botas']!='garras':
        v,u=np.mgrid[:32,:192]
        tile=d[224:,64:]
        tile[:]=claro if p['botas']=='grebas' else (60,66,103,85)
        tile[v>=25]=tinta
        tile[v>=28]=(56,54,78,85)
        band=u-2*v
        tile[(band>33)&(band<53)]=tinta
        tile[(band>36)&(band<50)]=jade
        tile[(u>97)&(v<25)]=(211,134,75,170) if p['botas']=='grebas' else claro
        tile[u>=128]=(45,46,74,85)
        tile[(u>141)&(u<150)]=claro
        tile[(u>151)&(u<158)]=(211,134,75,170)
        tile[(u>158)&(u<171)]=jade
        tile[(u>172)&(u<179)]=claro
    if p['cola']=='remo':
        v,u=np.mgrid[:104,:256]
        tile=d[:104,:]
        tile[u>165]=tinta
        tile[u>173]=jade
        tile[(u>182)&(abs(v-52)<.24*(u-179))]=claro
        tile[u>241]=tinta
    return a
