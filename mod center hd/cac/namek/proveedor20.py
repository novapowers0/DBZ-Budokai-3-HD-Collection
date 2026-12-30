# mod20v1 namek e88d61d23ef851f97c10c3525dfe5283e15abecceec129147014e97b5a448150 arco junco lira arco_roca junco_roca lira_roca cruce aurora gola bruma libres pliegue nudo ninguno cortas viaje 0 1 2
"""Adaptador local para la selección mod20 de Sural. Solo US 11, traje 0."""
from pathlib import Path
import gzip,hashlib,json
import numpy as np
import model_render as mr, injertar_ropa as ir
from b3_gateway import DrawTable
from awg_vertex_buffer import AwgVertexBuffer
def sha(data):return hashlib.sha256(data).hexdigest()
def cargar(raiz,ficha):
    if ficha.get('cuerpo')!=11 or ficha.get('traje',0)!=0 or ficha.get('modelo_eu') or ficha.get('cac100'):
        raise ValueError('Se necesita el traje base US 11')
    ix=(raiz/'11.txt').read_bytes()
    if ficha.get('banco20',sha(ix))!=sha(ix):raise ValueError('Índice distinto al de la vista')
    v,h,f,b,p=ix.splitlines()[0].decode().split()
    raw=(raiz/'piezas.gz').read_bytes()
    if (v,h,f)!=('mod20v1','11','namek') or sha(raw)!=b or sha(Path(__file__).read_bytes())!=p:
        raise ValueError('Banco o proveedor no compatible')
    return json.loads(gzip.decompress(raw))
def seleccion(s,b):
    campos=s.split(':')
    if len(campos)!=9 or campos[:2]!=['1','namek']:raise ValueError('Receta inválida')
    ids=dict(zip(b['grupos'],campos[2:]))
    if any(v not in b['grupos'][k] for k,v in ids.items()):raise ValueError('Opción desconocida')
    return dict(version=1,familia='namek',expresion=int(ids.pop('expresion')),piezas=ids)
def arrays(z):return {k:np.asarray(v) for k,v in z.items()}

def _biceps(brazo):
    # Solo el lado derecho de la pieza 2. Dieciocho aros de 14 puntos
    # y un duplicado UV. Mantener el hombro, la muñeca y el brazo opuesto.
    p=brazo['P']
    if p.shape!=(544,3):
        raise ValueError('Perfil del brazo no reconocido')
    interior=.64-.36*np.sin(np.linspace(-np.pi,np.pi,15)-.5)
    fuerza=np.array([.06,.43,1.,1.,.60,.18])[:,None]*interior
    p[45:135,1:]+=fuerza.reshape(-1,1)*np.array([.45,-.216])
    # Normales de la zona y sus dos aros vecinos, con continuidad en la costura.
    t=brazo['tris']
    t=t[t.max(1)<272]
    a,b,c=p[t].transpose(1,0,2)
    caras=np.cross(b-a,c-a)
    normales=np.zeros((272,3))
    for col in t.T:
        np.add.at(normales,col,caras/np.linalg.norm(caras,axis=1,keepdims=True))
    zona=normales[30:150].reshape(8,15,3)
    zona[:,0]+=zona[:,-1]
    zona[:,-1]=zona[:,0]
    v=normales[30:150]
    brazo['N'][30:150]=v/np.linalg.norm(v,axis=1,keepdims=True)

def componer(r,b):
    claves=dict(r['piezas'],expresion=str(r['expresion']))
    def buscar(k):
        spec=b['componentes'][k]
        x=':'.join(claves[g] for g in spec['grupos'])
        return b['datos'][spec['tabla'][x]]
    piezas={int(k):arrays(buscar('p'+k)) for k in b['orden']}
    _biceps(piezas[2])
    return piezas,{int(k):np.asarray(buscar('t'+k),dtype=np.uint8) for k in b['texturas']}
def variantes(m,b):
    for aux in b['auxiliares']:
        yield dict(awg=aux['awg'],tex=aux['tex'],ramp=2,marco=m.worlds()[aux['hueso']],**arrays(aux['malla']))
def montar(amb,ficha,juego):
    b=cargar(Path(juego)/'res/heroe/mod20',ficha)
    if sha(amb)!=b['origen']['11']:raise ValueError('AMB ajeno al anfitrión')
    r=seleccion(ficha['mod20'],b)
    data,report=montaje(mr.Model(amb),r,b)
    if report['ventanas']['total']>3261 or not len(mr.Model(data).tris):raise ValueError('Malla no válida')
    return data,{'modelo_b3_sha256':sha(data),'mod20':r,'piezas_b3':{'originales':report}}
T={1: 7, 2: 11, 4: 12, 5: 13, 7: 7, 8: 7, 13: 7, 11: 0}
def montaje(m,r,b):
    parts,maps=componer(r,b)
    jobs=[]
    for i,p in parts.items():
        jobs.append(dict(host=i,quitar=np.full(len(m.tris),not jobs,bool),zona=str(i),**p,prim_destino=m.table.draws[i]['prim'],rgba=maps[T[i]],tex_destino=T[i],rampa=2))
    data,report=ir.injertar_ropa_multi(bytes(m.data),m,jobs)
    a=AwgVertexBuffer._parse(data);dt=DrawTable(a)
    vb=np.frombuffer(a.data,dtype=a.window_struct().dtype,offset=a.vb0,count=a.n)
    vb['w'][:]=np.concatenate([j['W'] for j in jobs])
    for j in jobs:dt.set_material(dt.draws[j['host']]['material'],tex=j['tex_destino'],ramp=2,flags=(437,10685))
    ir._escribir_textura(a.data,2,maps[2])
    data,info=ir.injertar_variantes_mano(bytes(a.data),list(variantes(m,b)))
    report.update(info)
    return data,report
