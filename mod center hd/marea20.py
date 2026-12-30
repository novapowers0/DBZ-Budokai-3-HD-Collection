"""Adaptador del CaC US. Componer en memoria al asignar la plaza real del avatar.
No hay una ranura fija de cápsula, una sustitución de 133 ni un AFS de salida.
"""
from pathlib import Path
import struct
import hashlib
import sys
import numpy as np
import capsulas as ca
import roster_build as rb
import model_render as mr
import altura
import definitiva_motor as vm
import sdbh_model as sm
from marea_pose import ABRE, CIERRA, GOLPE, NOMBRE, RELOJ, SALIDA, clips, medidas

P=struct.pack
U=struct.unpack_from
PROVISIONAL=ca.UNUSED_CAP
ACTOR, RECEPTOR=0x4fe,0x4ff
FUERTE, LEVE=1420,460
CARTA=dict(nombre=NOMBRE,tipo='definitiva',ki=5,equipada=True,formas=[1],reemplaza=PROVISIONAL)

def comprobar_ficha(f,mod,host_us):
    if (mod!='heroe_propio' or not host_us or f.get('cuerpo')!=35 or
        f.get('marea20')!=1 or f.get('modelo_eu') or f.get('cac100') or
        f.get('traje',0) not in (0,1) or f.get('iw') or f.get('origen_fuente')=='iw' or
        f.get('marea_don')!=f.get('donante') or type(f.get('donante')) is not int or
        not 0<=f['donante']<44 or not rb.IDS.get(f['donante'],{}).get('cam') or
        not rb.IDS[f['donante']]['anm'][0]):
        raise ValueError('Nudo de Marea requiere una ficha CaC Majin 35 de B3 US y un estilo B3 montable')
    if f.get('mod20') and not (str(f['mod20']).startswith('1:majin:') and f.get('traje',0)==0):
        raise ValueError('Módulo ajeno al cuerpo Majin 35')

def huella(b):
    return hashlib.sha256(b).hexdigest()

def preparar(mod,datos,f,host_us,escribir):
    """Desde vista_heroe, después de resolver el modelo. El sello de la ficha va al final."""
    mod=Path(mod)
    comprobar_ficha(f,mod.name,host_us)
    from marea_plano import paquete
    m=mr.Model(datos)
    if not m.labels[0].startswith('XBUM_'):
        raise ValueError('La malla no declara el esqueleto 35')
    sdb,foc=paquete(m)
    carpeta=mod/'marea20'
    carpeta.mkdir(exist_ok=True)
    for nombre,b in [('heroes.sdb',sdb),('xml_focos.bin',foc)]:
        destino=carpeta/nombre
        if not destino.exists() or destino.read_bytes()!=b:
            escribir(str(destino),b)
    return ('marea20 = "'+huella(sdb+foc)+'"\n'+'combos_tecnica = false\n')

def partes(amb):
    return [(amb[o:o+n],t) for o,n,t,_ in sm.amb_kids(amb)]

def mando(cam,sk):
    """P+K+G+E en hiper. Se conserva el resto del árbol, también el acceso a hiper."""
    hijos=partes(cam)
    i=next(i for i,(b,_) in enumerate(hijos) if b[:4]==b'#CCM')
    ccm,tipo=hijos[i]
    starts,nodes=ca.ccm_parse(ccm)
    valor=lambda k,j:ca.w(nodes[k][0],0,j)
    if any(valor(k,8)==PROVISIONAL for k in nodes):
        raise ValueError('El comodín de cápsula ya se usa')
    usados={valor(k,j) for k in nodes for j in (12,13,14,15)}
    libres=[c for c in range(0x2df,0x2cf,-1)
            if not any(x in usados or ca.csk_block_at(sk,x) for x in (c,c+256))]
    if not libres or any(ca.csk_block_at(sk,x) for x in (ACTOR,RECEPTOR)):
        raise ValueError('No quedan códigos privados')
    suelo=libres[0]
    aire=suelo+0x100
    # Eliminar sólo órdenes raíz de definitiva del banco privado de forma base.
    # No conservar la condición especial 0x100 de absorción ni las filas por forma.
    viejas=[k for k in starts if valor(k,5)&8 and valor(k,6)&0x8000]
    idx=starts.index(viejas[0]) if viejas else len(starts)
    starts=[k for k in starts if k not in viejas]
    orden=[0,15,0,0,0,0x000a,0x8001,0,PROVISIONAL,0,0,0,suelo,aire,aire,0]
    # Parámetros de orden B3 (sin enlace de hijos, sin referencia a forma).
    cola=[0,0x1380,0x400,0x100,0,38,0x6400,0x100,0,0,51,0x100,0x6464,0,0,0]
    nodes[-1]=[bytearray(P('>32H',*(orden+cola))),[]]
    starts.insert(idx,-1)
    final=ca.ccm_build(ccm,starts,nodes)
    if ca.bcm_summary(final)['definitivos']!=[PROVISIONAL]:
        raise ValueError('Orden de definitiva ambigua')
    hijos[i]=(final,tipo)
    return sm.amb_pack(hijos),suelo

def programa(cam):
    # ABI del motor. El daño inicial es cero. El árbitro G40 escoge UN remate.
    info=dict(reloj=RELOJ,ranura=dict(reemplaza=PROVISIONAL),montaje=dict(impacto=GOLPE),
              finales=[dict(rama='gana',original=FUERTE),dict(rama='defensa',original=LEVE)])
    pistas=[[dict(codigo=c,desde=0,cuadros=RELOJ)] for c in (ACTOR,RECEPTOR)]
    return vm._programa(cam,info,pistas)

def acciones(sk,primera,suelo,brazo):
    """Bloques nuevos completos. No tomar el movimiento ni sus eventos de otro ataque."""
    out=bytearray(sk)
    n,tab=U('>II',sk,16)
    tabla=bytearray(sk[tab:tab+4*n])+bytes(4*max(0,RECEPTOR+1-n))
    def agregar(b):
        out.extend(bytes(-len(out)%16))
        pos=len(out)
        out.extend(b)
        return pos
    # Las ocho situaciones son independientes. En guardia, reacción tipo 4 sin SPX.
    hr=b''.join(P('>HHHHff',0,200,4 if i==5 else 3,6 if i==5 else 0,0,0) for i in range(8))
    reaccion=ca.csk_hr_add(out,hr)
    radio=int(np.clip(round(7.5*brazo),33,49))
    ap1=P('>HHIHHBbbb',ABRE,1,reaccion,0x30,10,radio,0,0,0)
    ap1+=P('>HHIHHBbbb',CIERRA,0,0xffffffff,0,10,0,0,0,0)
    # Habilitar el seguimiento sólo al preparar el paso. La colisión no persigue al rival.
    ap3=P('>HBBfII',0,0,2,.28,0,0)+P('>HBBfII',14,1,2,0.,0,0)
    for code,idx in ((suelo,0),(suelo+256,0),(ACTOR,1),(RECEPTOR,2)):
        if ca.csk_block_at(sk,code):
            raise ValueError('Acción ocupada')
        aps=[(1,ap1),(3,ap3)] if idx==0 else []
        # Un bloque de escena no tiene contactos secundarios ni punteros a efectos ajenos.
        secciones=b''.join(P('>HHI',k,len(b)//16,agregar(b)) for k,b in aps)
        p=agregar(secciones) if aps else 0
        meta=P('>HH5I3i3I',primera+idx,3,0,0,0,0,0,-1,-1,-1,0,len(aps),p)
        struct.pack_into('>I',tabla,4*code,agregar(meta+bytes([255])*48))
    pt=agregar(tabla)
    struct.pack_into('>II',out,16,len(tabla)//4,pt)
    return bytes(out)

def ensamblar(anm,cam,m,autor,curvas=None):
    if not (44<=autor<64 and m.labels[0].startswith('XBUM_')):
        raise ValueError('Requiere plaza propia de CaC y esqueleto 35')
    hijos=partes(anm)
    (sk,k),(acm,a)=hijos[:2]
    if sk[:4]!=b'#CSK' or acm[:4]!=b'#ACM':
        raise ValueError('Banco de movimientos inesperado')
    cam,suelo=mando(cam,sk)
    cam=programa(cam)
    n=U('>I',acm,16)[0]
    nuevas=clips(m,autor) if curvas is None else curvas
    if [(c[1],c[2]) for c in nuevas]!=[(autor,SALIDA),(autor,RELOJ),(autor,RELOJ)]:
        raise ValueError('El reloj o la plaza no coinciden')
    hijos[0]=acciones(sk,n,suelo,medidas(m)[1]),k
    hijos[1]=rb.acm_append(acm,nuevas),a
    return sm.amb_pack(hijos),cam,suelo

def compilar(nombre,d,c,cid,cmn,modelo,reg):
    """Llamada exclusiva de roster_build antes de Capsules.character."""
    if (nombre!='heroe_propio' or Path(d).name!=nombre or reg!='us' or not 44<=cid<64
        or c.get('formas')!=1 or c.get('celda') is not False
        or c.get('id')!=63 or c.get('origen_fuente') or c.get('absorciones_nativas')
        or c.get('moveset') or c.get('camara') or c.get('_capsulas') or c.get('ficha_nativa') is not None
        or c.get('formas_de') or c.get('formas_donante') or c.get('tecnicas') or c.get('equipo')):
        raise ValueError('Se rechazó un montaje de Marea fuera de CaC')
    carpeta=Path(d)
    f=dict(x.split('=',1) for x in (carpeta/'ficha.txt').read_text('utf8').strip().split(';') if '=' in x)
    for key in ('cuerpo','traje','marea20','marea_don','modelo_eu','iw'):
        if key in f:
            f[key]=int(f[key])
    f['donante']=c['donante']
    comprobar_ficha(f,nombre,True)
    ruta=carpeta/'marea20'
    sdb,foc=[(ruta/k).read_bytes() for k in ('heroes.sdb','xml_focos.bin')]
    if huella(sdb+foc)!=c['marea20']:
        raise ValueError('Faltan datos de la escena o cambió el sello')
    dn=rb.IDS[f['donante']]
    anm=cmn.entry(dn['anm'][0])
    cam=cmn.entry(dn['cam'])
    # Conservar la compensación de cadera y cámara del editor para las demás acciones.
    s,dy=altura.correccion(altura.skeleton(modelo),altura.skeleton(cmn.entry(dn['models'][0])),altura.any_tracks(anm))
    if abs(s-1.)>=.03 or abs(dy)>=.15:
        from studio import studio_core as sc
        anm=altura.scale_hips(anm,s,dy)
        cc=sc.CamBin(cam)
        for clip in cc.clips:
            for t in sc.VEC:
                for key in clip.keys.get(t,[]):
                    if len(key)>=4:
                        key[1:4]=key[1]*s,key[2]*s+dy,key[3]*s
        cam=cc.build()
    anm,cam,_=ensamblar(anm,cam,mr.Model(modelo),cid)
    config=dict(c,_heroes_spx=True,_capsulas=[CARTA.copy()],camara='marea20',combos_tecnica=False)
    return anm,cam,config
