"""Nudo de Marea. Curvas de autor en ejes AWG0 (+Y vertical, +Z frente).
La cinemática inversa de las piernas usa las longitudes del avatar montado.
No se lee ningún clip de animación para generar las tres pistas.
"""
from __future__ import annotations
import numpy as np
from scipy.interpolate import PchipInterpolator
from scipy.spatial.transform import Rotation
import sdbh_idle as idle
import sdbh_combate as banco
from calibrar_postura import _suelas

SALIDA, ABRE, CIERRA = 64, 21, 30
RELOJ, SUELTA, GOLPE = 432, 260, 312
NOMBRE = 'Nudo de Marea'
# Cada brazo: avance horizontal, elevación del húmero, azimut y elevación
# del antebrazo y giro de la muñeca. Grados respecto de la T de cada lado.
BAJO = (25, -51, 91, 26, 18)
ALTO = (51, -29, 98, 53, -8)
FIRME = (68, -34, 111, 58, 12)
IZQ = (82, -20, 97, -14, 26)
ABIERTO = (7, 11, 34, 28, -46)
ARCO = (35, 38, 84, 57, -43)
CINTA = (51, -44, 133, 16, -25)
REPLIEGUE = (-19, -20, 42, -55, 24)
# t, giro, inclinación, caída lateral, flexión, altura libre, avance,
# brazo derecho, brazo izquierdo. La altura y el avance se miden en piernas.
def clave(t, giro, incl, lado, flex, alto, z, der, izq):
    return [t, giro, incl, lado, flex, alto, z, *der, *izq]

GUARDIA = (16, 6, 1, .10, 0, 0, FIRME, ALTO)
TOQUE = (-27, 16, 5, .15, .09, 0, REPLIEGUE, IZQ)
INICIO = [
    clave(0, *GUARDIA),
    clave(9, 28, 17, -8, .27, 0, -.07, (33,-39,99,10,26), CINTA),
    clave(14, 11, 20, -4, .21, .03, .45, BAJO, (51,-12,128,26,10)),
    clave(22, -27, 16, 5, .15, .09, 2.68, REPLIEGUE, IZQ),
    clave(29, -25, 13, 6, .13, .06, 3.38, REPLIEGUE, IZQ),
    clave(37, -17, 15, 3, .24, 0, 3.46, BAJO, (68,-16,112,21,5)),
    clave(48, 9, 8, -2, .14, 0, 3.46, FIRME, BAJO),
    clave(SALIDA-1, *GUARDIA[:5], 3.46, *GUARDIA[6:])]
ACTOR = [
    clave(0, *TOQUE),
    clave(23, -18, 8, 3, .22, 0, -.30, BAJO, (72,-12,109,25,20)),
    clave(52, 22, 3, -9, .13, 0, -.62, CINTA, (22,2,65,56,-31)),
    clave(82, 31, -8, -11, .07, .19, -.74, (28,24,76,45,-36), (11,-28,63,-7,-43)),
    clave(113, 12, -6, -2, .09, .47, -.79, ARCO, (29,-42,96,6,-36)),
    clave(145, -19, 3, 10, .13, .54, -.80, (19,10,70,-12,-15), ARCO),
    clave(178, -10, -5, 8, .11, .49, -.77, ABIERTO, ABIERTO),
    clave(206, 13, 9, -5, .20, .32, -.74, (53,-26,129,30,-5), (46,4,125,17,26)),
    clave(234, 28, 14, -10, .29, 0, -.64, (13,-41,109,10,34), (72,-17,130,36,-29)),
    clave(250, 12, 14, -4, .24, 0, -.57, (34,-17,102,45,17), (56,-12,117,6,3)),
    clave(SUELTA, -12, 11, 3, .11, .09, -.12, (69,10,110,9,38), (66,-14,103,1,-17)),
    clave(278, -18, 12, 7, .14, .06, -.06, (59,21,99,12,23), (65,-25,92,3,-34)),
    clave(300, -6, 9, 1, .18, 0, -.08, (33,14,100,36,13), (39,-27,101,12,11)),
    clave(GOLPE, 17, 18, -5, .22, 0, -.03, (64,-5,121,-13,36), (54,-15,119,24,-33)),
    clave(332, 22, 18, -6, .25, 0, -.03, (65,-10,115,-20,22), (54,-15,119,24,-27)),
    clave(363, 9, 5, 2, .12, 0, -.11, (2,-31,30,-12,0), (12,-29,36,-2,-2)),
    clave(399, -6, -2, 0, .06, 0, -.06, BAJO, (43,-39,92,9,-3)),
    clave(RELOJ-1,*GUARDIA)]
RIVAL = [
    clave(0, *GUARDIA),
    clave(18, -15, -18, 9, .25, .17, -.48, REPLIEGUE, BAJO),
    clave(50, -9, 5, 4, .24, 0, -.84, BAJO, FIRME),
    clave(107, 12, 0, -4, .11, 0, -.92, ALTO, BAJO),
    clave(170, 20, 5, -2, .16, 0, -.91, ALTO, FIRME),
    clave(224, 7, 9, 3, .21, 0, -.93, FIRME, ALTO),
    clave(270, -9, 14, 5, .22, 0, -.96, (70,-7,123,53,28), (57,-15,124,53,-5)),
    clave(GOLPE-1, -6, 19, 7, .26, 0, -.97, (62,-4,120,59,25), (63,-18,122,52,15)),
    clave(324, -23, -24, 11, .15, .35, -1.32, REPLIEGUE, (8,-8,30,-36,-13)),
    clave(349, -24, -18, 13, .13, .59, -1.89, (14,-12,49,-18,12), REPLIEGUE),
    clave(378, 6, 16, -7, .32, 0, -2.13, BAJO, CINTA),
    clave(412, 12, 9, 0, .16, 0, -2.16, BAJO, ALTO),
    clave(RELOJ-1,*GUARDIA[:5], -2.16, *GUARDIA[6:])]

def rot(eje, deg):
    return Rotation.from_euler(eje, np.asarray(deg).reshape(-1,1), degrees=True).as_matrix()

def unidad(v):
    return v / np.maximum(1e-8, np.linalg.norm(v, axis=-1, keepdims=True))

def arco(a,b):
    # Giro mínimo que lleva el segmento a su dirección, sin retorcer la manga.
    return idle.arco(unidad(a),unidad(b))

def mv(a,v):
    return np.einsum('tij,tj->ti',a,np.broadcast_to(v,(len(a),3)))

def medidas(m):
    w=np.array(m.worlds())
    def hueso(s):
        j=m.bone(s)
        if j is None or not 0 < j < 128:
            raise ValueError('Falta el pivote '+s)
        return w[j,:3,3]
    pierna=np.mean([np.linalg.norm(hueso(l+'LEGROT')-hueso(l+'FOOT1')) for l in 'RL'])
    brazo=np.mean([np.linalg.norm(hueso(l+'ARMROT')-hueso(l+'HANDROT')) for l in 'RL'])
    usado=m.posed()[0][np.unique(m.tris)]
    alto=np.ptp(usado[:,1])
    if not (.01 < pierna < 80 and .01 < brazo < 80 and 1 < alto < 180):
        raise ValueError('Proporciones no finitas o fuera del espacio de combate')
    return float(pierna),float(brazo),float(alto)

def crear(m,filas,autor):
    L,_,_=medidas(m)
    n=filas[-1][0]+1
    t=np.arange(n)
    v=np.array(filas,dtype=float)
    a=PchipInterpolator(v[:,0],v[:,1:])(t)
    giro,incl,lado,flex,aire,z=a[:,:6].T
    # El dummy recibe sólo rotaciones de la cadena común. Ningún gesto facial.
    w=np.array(m.worlds())
    ids={h.split('_',1)[-1]:i for i,h in enumerate(m.labels)}
    x=lambda d:rot('x',d)
    y=lambda d:rot('y',d)
    r=lambda d:rot('z',d)
    delta={}
    pista={}
    def poner(nombre,d):
        j=ids[nombre]
        par=m.parent[j]
        heredado=delta.get(par,np.eye(3))
        base=w[par,:3,:3]
        q=(heredado@base).swapaxes(-2,-1)@d@w[j,:3,:3]
        pista[nombre,0]=Rotation.from_matrix(q).as_quat()
        delta[j]=d
    def heredar(nom):
        j=ids[nom]
        delta[j]=delta[m.parent[j]]
    poner('WAIST', y(.35*giro)@x(.14*incl)@r(.20*lado))
    poner('STMC', y(.68*giro)@x(.55*incl)@r(.55*lado))
    poner('CHEST', y(giro)@x(incl)@r(lado))
    poner('NECK', y(.16*giro)@x(.28*incl-3)@r(.3*lado))
    # Altura de la cadera y anclaje de las botas. Los tobillos no se
    # arrastran al cambiar la flexión. El salto y la traslación son aparte.
    desplazamiento=np.column_stack((L*.06*np.sin(np.deg2rad(giro*2)), -L*flex, np.zeros(n)))
    for l,s,k in [('R',-1,6),('L',1,11)]:
        heredar(l+'CHN')
        avance,ele,az,elev,mun=a[:,k:k+5].T
        u=y(-s*avance)@r(s*ele)
        ref=np.array([float(s),0.,0.])
        ant=y(-s*az)@r(s*elev)
        g=arco(mv(u,ref),mv(ant,ref))@u
        poner(l+'ARMROT',u)
        heredar(l+'ARM1')
        poner(l+'ARM2',g)
        poner(l+'HANDROT',g@x(s*mun))
        hip,knee,ankle=[w[ids[l+nom],:3,3] for nom in ('LEGROT','LEG2','FOOT1')]
        A=np.linalg.norm(knee-hip)
        B=np.linalg.norm(ankle-knee)
        origen=mv(delta[ids['WAIST']],hip)+desplazamiento
        meta=ankle+np.array([s*.133*L,0,s*.188*L])
        d=meta-origen
        D=np.clip(np.linalg.norm(d,axis=1),abs(A-B)+1e-4,A+B-1e-4)
        eje=unidad(d)
        frente=np.array([s*.32,0,1.])
        pole=unidad(frente-(eje@frente)[:,None]*eje)
        along=(D**2+A**2-B**2)/(2*D)
        muslo=eje*along[:,None]+pole*np.sqrt(np.maximum(0,A*A-along**2))[:,None]
        tibia=eje*D[:,None]-muslo
        giro_pie=y(s*13-3*aire)
        femur=arco(np.broadcast_to(knee-hip,muslo.shape),muslo)
        poner(l+'LEGROT',femur)
        heredar(l+'LEG1')
        poner(l+'LEG2',arco(np.broadcast_to(ankle-knee,tibia.shape),tibia))
        poner(l+'FOOT1',giro_pie)
    # Cuantizar antes de asentar las suelas, igual que hace el lector HD.
    huesos={nom:[banco.pista(q,None),None] for (nom,ch),q in pista.items() if not ch}
    clip=(9,autor,n,huesos)
    pos=desplazamiento.copy()
    pos[:,2]+=L*z
    datos=idle.serie(clip)
    datos['WAIST',1]=pos
    suelas=_suelas(m,idle.mundo(m,datos))
    pos[:,1]+=.008-np.min(suelas,axis=0)+aire*L
    huesos['WAIST'][1]=idle.pista(None,1,pos,bucle=False)
    return clip

def clips(m,autor):
    return [crear(m,p,autor) for p in (INICIO,ACTOR,RIVAL)]
