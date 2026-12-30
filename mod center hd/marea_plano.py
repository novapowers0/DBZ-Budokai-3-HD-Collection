"""Dirección y sonido propios. SDB1 + FOC3 a 60 Hz para el lector de combate."""
import struct
import numpy as np
from marea_pose import RELOJ, SUELTA, GOLPE, NOMBRE, medidas

# Fin exclusivo, foco, azimut inicial/final, elevación, radio inicial/final, roll.
# El eje de los planos de dos se resuelve en Encuadrar con la separación real.
TOMAS=[
    (38, 2,-90,-90,8,4.0,3.8,0),
    (112,0,-53,-20,7,3.3,2.4,-3),
    (145,1,-127,-140,4,2.5,2.15,0),
    (204,0,-12,-36,3,2.65,3.4,4),
    (235,2,-90,-90,8,4.1,3.7,0),
    (260,0,-50,-67,6,2.35,2.05,-5),
    (312,2,-90,-90,0,8.15,8.55,0),  # Aros en vuelo, ambos cuerpos en plano.
    (370,1,-120,-106,5,2.2,3.45,3),
    (432,2,-90,-90,8,13.2,13.5,0)]  # Dejar la cara a la derecha del contador.
def camara(m):
    l,b,h=medidas(m)
    escala=float(np.clip(max(h/22.,(l+2*b)/20),.67,1.9))
    cam=np.zeros((RELOJ,9))
    cam[:,0]=np.arange(RELOJ)
    f=np.zeros(RELOJ,dtype='u1')
    start=0
    for fin,quien,y0,y1,pitch,r0,r1,roll in TOMAS:
        u=np.linspace(0,1,fin-start)
        v=u*u*(3-2*u)
        yaw=np.deg2rad(y0+(y1-y0)*v)
        j=np.arange(start,fin)-GOLPE
        retro=(j>=0)*np.exp(-np.maximum(j,0)/9)*np.sin(j*.83)
        el=np.deg2rad(pitch+1.6*retro)
        dist=(r0+(r1-r0)*v)*(escala if quien!=1 else 1.)
        s=cam[start:fin]
        # Anclar el plano simple al pecho. No se requiere rostro ni mandíbula.
        if quien==0:
            s[:,4]=256+m.bone('CHEST')
            s[:,5]=min(.38,.115*escala)
        elif quien==1:
            s[:,4]=256
        elif start==SUELTA:
            # Encuadrar sigue las manos por debajo de 100 unidades del juego.
            dist=np.minimum(dist,9.5)
            s[:,4]=255
            s[:,5]=u
        s[:,1:4]=s[:,4:7]+dist[:,None]*np.column_stack((np.sin(yaw)*np.cos(el),np.sin(el),np.cos(yaw)*np.cos(el)))
        s[:,7]=np.deg2rad(roll*(1-v)+2*retro)
        s[:,8]=np.pi/4
        f[start:fin]=quien
        start=fin
    return cam,f

def atlas():
    # Un huso trenzado de dos bucles, una roseta hueca y líneas de presión.
    y,x=np.mgrid[-1:1:192j,-1:1:192j]
    d=np.hypot(x,y)
    ang=np.arctan2(y,x)
    def pintura(a):
        col=np.full((192,192,4),255,dtype='u1')
        col[:,:,3]=np.clip(a*255,0,255).astype('u1')
        return col
    def trazo(r,k):
        return np.exp(-((d-r)/k)**2)
    a=.52+.19*np.sin(2*ang+.4)
    b=.50-.21*np.sin(2*ang+.4)
    nudo=trazo(a,.053)+.85*trazo(b,.023)+.36*trazo(a,.17)+.52*np.exp(-(d/.27)**2)
    corona=.5*trazo(.56,.13)+trazo(.59,.032)+trazo(.37+.17*np.cos(5*ang),.033)
    lineas=np.maximum(0,np.cos(15*ang+.8*np.sin(7*ang)))**18 * trazo(.57,.21)+.52*trazo(.43,.11)
    return list(map(pintura,[nudo,corona,lineas]))

# Marcadores de FOC3. 2/3 muñecas, 4 centro, 5/6 arcos, 7 convergencia, 1 rival.
FX=[
 (2,47,249,0,'61fae2ef',.31),(3,81,251,0,'ffbc69fa',.33),
 (2,102,165,1,'fff8c6b0',.46),(3,130,188,1,'affcfff2',.43),
 (4,197,261,1,'fcf5c9cf',.56),(4,224,266,0,'8bffeded',.46),
 (5,SUELTA,GOLPE+1,0,'5dffedff',.48),(6,SUELTA,GOLPE+1,0,'ffc363ff',.46),
 (7,SUELTA,GOLPE+1,1,'fffed784',.66),
 (1,GOLPE,GOLPE+35,2,'ffedc9ff',1.80),(1,GOLPE,GOLPE+62,1,'68eed5ff',1.53),
 (1,GOLPE+8,GOLPE+46,0,'ffe3b4e9',.96)]

def sonido():
    # Síntesis aditiva mono, sin muestras de voz ni sonidos externos.
    sr=16000
    pista=np.zeros(RELOJ*sr//60)
    rng=np.random.default_rng(3502)
    for tic,sec,ini,fin,vol,ruido in [
        (2,.24,137,69,.45,.12),(46,1.22,220,440,.17,.01),(79,1.17,330,660,.14,.012),
        (120,1.9,220,294,.094,.01),(150,1.55,330,392,.087,.01),(195,1.1,110,554,.18,.03),
        (217,.7,247,880,.077,.014),(255,.69,480,88,.31,.14),(259,.94,623,109,.17,.115),
        (GOLPE,.93,168,34,.74,.28),(GOLPE+4,1.51,440,440,.15,.035),
        (GOLPE+14,1.38,659,659,.095,.01),(GOLPE+23,1.25,988,988,.055,.005)]:
        off=round(tic*sr/60)
        t=np.arange(min(round(sec*sr),len(pista)-off))/sr
        env=np.minimum(1,t/.015)*np.exp(-3.8*t/sec)*np.minimum(1,(sec-t)/.03)
        fase=2*np.pi*(ini*t+(fin-ini)*t*t/(2*sec))
        aire=np.convolve(rng.normal(size=len(t)),np.ones(7)/7,'same')
        pista[off:off+len(t)]+=env*(vol*(np.sin(fase)+.21*np.sin(fase*2.002))+ruido*aire)
    return np.rint(28500*np.tanh(pista)).astype('<i2')

def paquete(m):
    from marea20 import ACTOR
    cam,f=camara(m)
    der,izq=(m.bone(h+'HANDROT') for h in 'RL')
    pcm=sonido()
    p=struct.pack
    imgs=atlas()
    b=p('<4s6I',b'SDB1',len(imgs),1,1,len(FX),1,RELOJ)
    b+=b''.join(p('<II',i.shape[1],i.shape[0])+i.tobytes() for i in imgs)
    b+=p('<I',len(pcm))+pcm.tobytes()+p('<5I',ACTOR,2,0,RELOJ,RELOJ)
    for mark,a,z,i,color,k in FX:
        b+=p('<7If',2,a,z,2 if mark==1 else 1,i,int.from_bytes(bytes.fromhex(color),'little'),z-a,k)
    b+=p('<3I',2,0,0)+b''.join(p('<I8f',int(x[0]),*x[1:]) for x in cam)
    titulo=NOMBRE.encode('ascii')
    foc=p('<4sIBBH',b'FOC3',RELOJ,len(titulo),1,len(FX))+titulo+bytes([der,izq])
    return b,foc+bytes(e[0] for e in FX)+f.tobytes()
