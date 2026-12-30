// Incluido una sola vez por hooks.cpp. XV5S esta fuera de los nombres del AWG;
// un modelo nativo o un conversor sin SCD no tiene el marcador y sale sin estado.
#include "xv2_fisica.h"
#include "eu_map.h"
#include <rex/logging.h>
#include <array>
#include <bit>
#include <chrono>
#include <cstring>
#include <unordered_map>

namespace dbz3::xv2 {
namespace {
thread_local uint64_t frame=0;
bool Ptr(uint32_t p) { return p>=0x10000000u && p<0xA0000000u && !(p&3); }
uint32_t Address(uint32_t owner,uint32_t p) { return p && p<0x1000000u ? owner+p : p; }
float F(uint8_t* base,uint32_t p) { return std::bit_cast<float>(REX_LOAD_U32(p)); }
M Matrix(uint8_t* base,uint32_t p) {
  M m;
  for (int i=0;i<16;++i) m.v[i]=F(base,p+4*uint32_t(i));
  return m;
}
struct Vertex {
  uint32_t index=0, bone=0;
  std::array<uint32_t,4> node{};
  std::array<float,4> weight{};
  V bind, normal;
};
struct Instance {
  bool cola=false, ready=false;
  V bend[10];
  float relief=0;
  uint32_t palms[2]{};
  V side[3];  // orientacion de la costura en el cuadro anterior
  uint32_t awg=0, marker=0, vb=0, count=0, out=0;
  uint64_t last=~uint64_t{0};
  Controller physics;
  std::vector<Vertex> vertices;
  std::vector<M> bones;
  std::vector<Sphere> body;
  double max_us=0;
};
thread_local std::unordered_map<uint32_t,Instance> instances;
// Bloque TELA (CAPAS26): lo senala la ultima palabra de la cabecera XV5S; sin el, la cadena corta de siempre.
bool LoadCloth(uint8_t* base,uint32_t p,uint32_t nb,Controller& s) {
  const uint32_t nn=uint32_t(s.nodes.size()), nl=REX_LOAD_U32(p+8), nk=REX_LOAD_U32(p+12);
  if (REX_LOAD_U32(p)!=0x54454C41u || REX_LOAD_U32(p+4)!=1 || !nl || nl>4096 || nk>32) return false;
  auto& c=s.cloth;
  float* f[]={&c.gravity,&c.drag,&c.shape,&c.bend,&c.cap,&c.carry,&c.floor};
  for (uint32_t i=0;i<7;++i) { *f[i]=F(base,p+16+i*4); if (!std::isfinite(*f[i]) || *f[i]<0) return false; }
  c.cap=std::min(c.cap,1.f);
  c.passes=int(std::min<uint32_t>(REX_LOAD_U32(p+44),16));
  p+=48;
  c.reach.resize(nn); for (auto& x:c.reach) { x=F(base,p); p+=4; if (!std::isfinite(x)) return false; }
  c.links.resize(nl);
  for (auto& l:c.links) {
    const uint32_t ab=REX_LOAD_U32(p); const float d=F(base,p+4); p+=8;
    l={ab>>16,ab&0xFFFFu,std::abs(d),d<0};
    if (l.a>=nn || l.b>=nn || !std::isfinite(d)) return false;
  }
  c.limbs.resize(nk);
  for (auto& l:c.limbs) {
    l.bone_a=REX_LOAD_U32(p); l.bone_b=REX_LOAD_U32(p+4); l.ra=F(base,p+8); l.rb=F(base,p+12); p+=16;
    if (l.bone_a>=nb || l.bone_b>=nb || !std::isfinite(l.ra) || !std::isfinite(l.rb)) return false;
  }
  c.room.resize(size_t(nn)*nk);
  for (size_t i=0;i<c.room.size();++i) c.room[i]=uint8_t(REX_LOAD_U32(p+uint32_t(i&~size_t{3}))>>(24-8*(i&3)));
  return true;
}
bool Load(uint8_t* base,uint32_t g,uint32_t meta,uint32_t nb,Instance& s) {
  const uint32_t nn=REX_LOAD_U32(meta+8), nv=REX_LOAD_U32(meta+12), bytes=REX_LOAD_U32(meta+16);
  const uint32_t count=REX_LOAD_U32(meta+20);
  const uint32_t vb=Address(g,REX_LOAD_U32(g+0x30))-REX_LOAD_U32(g+0x2C);
  if (REX_LOAD_U32(meta+4)!=1 || !nn || nn>256 || !nv || nv>65535 ||
      bytes!=32+nn*32+nv*40 || REX_LOAD_U32(meta+24)!=nb ||
      !Ptr(vb) || count>65535 || count*44!=REX_LOAD_U32(g+0x2C)) return false;
  s={}; s.awg=g; s.marker=meta; s.vb=vb; s.count=count;
  s.cola=REX_LOAD_U32(meta+32+12)==0x434F4C41u;  // COLA en la palabra reservada del primer nodo
  s.bones.resize(nb); s.body.reserve(4); s.physics.nodes.resize(nn);
  for (uint32_t i=0;i<nn;++i) {
    const uint32_t p=meta+32+i*32;
    auto& n=s.physics.nodes[i];
    n.bone=REX_LOAD_U32(p); n.parent=int(REX_LOAD_U32(p+4))-1;
    n.pinned=REX_LOAD_U32(p+8)!=0;
    n.bind={F(base,p+16),F(base,p+20),F(base,p+24)}; n.radius=F(base,p+28);
    if (n.bone>=nb || n.parent>=int(i) || n.parent < -1 || !Finite(n.bind) ||
        !std::isfinite(n.radius) || n.radius<0 || n.radius>2) return false;
  }
  s.vertices.resize(nv);
  for (uint32_t i=0;i<nv;++i) {
    const uint32_t p=meta+32+nn*32+i*40;
    auto& v=s.vertices[i]; v.index=REX_LOAD_U32(p); v.bone=REX_LOAD_U32(p+4);
    if (v.index>=count || v.bone>=nb) return false;
    float sum=0;
    for (uint32_t j=0;j<4;++j) {
      v.node[j]=REX_LOAD_U32(p+8+j*4); v.weight[j]=F(base,p+24+j*4); sum+=v.weight[j];
      if (v.node[j]>nn || !std::isfinite(v.weight[j]) || v.weight[j]<0 || v.weight[j]>1) return false;
    }
    if (std::abs(sum-1)>1e-3f) return false;
    const uint32_t a=vb+v.index*44;
    v.bind={F(base,a),F(base,a+4),F(base,a+8)};
    v.normal={F(base,a+20),F(base,a+24),F(base,a+28)};
    if (!Finite(v.bind) || !Finite(v.normal)) return false;
  }
  const uint32_t ext=REX_LOAD_U32(meta+28);
  if (ext && (ext<bytes || ext>0x100000u || (ext&3) || !LoadCloth(base,meta+ext,nb,s.physics))) s.physics.cloth={};
  REXLOG_INFO("dbz3 xv2 fisica: SCD activada nodos={} vertices={} modelo_awg={:08X} region={} tela={}",nn,nv,g,g_guest_eu?"eu":"us",s.physics.cloth.links.size());
  return true;
}
// Lo que se dibuja no es siempre el AWG: al cargar, sub_82081418 copia los vertices a un bufer grafico cuyo objeto queda
// en g+40. obj+28 = envoltorio, +4 = D3DVertexBuffer, +24 = direccion|tipo. Se relee en cada cuadro; 0 = no hay copia.
uint32_t GpuVertices(uint8_t* base,uint32_t g,uint32_t bytes) {
  const uint32_t obj=REX_LOAD_U32(g+40);
  if (!Ptr(obj) || REX_LOAD_U32(obj+4)!=bytes || REX_LOAD_U32(obj+8)!=44) return 0;
  const uint32_t box=REX_LOAD_U32(obj+28);
  if (!Ptr(box)) return 0;
  const uint32_t d3d=REX_LOAD_U32(box+4);
  if (!Ptr(d3d) || (REX_LOAD_U32(d3d)&15)!=1) return 0;
  const uint32_t a=REX_LOAD_U32(d3d+24)&~3u;
  return a>=0x10000000u && a<0xFFF00000u ? a : 0;
}
}  // namespace

void BeforeDraw(uint8_t* base,uint32_t model) {
  if (!Ptr(model)) return;
  const uint32_t g=REX_LOAD_U32(model+4);
  if (!Ptr(g) || (REX_LOAD_U32(g)!=0x23415747u && REX_LOAD_U32(g)!=0x21415747u)) return;  // #AWG / !AWG tras relocacion
  const uint32_t nb=REX_LOAD_U32(g+16), names=Address(g,REX_LOAD_U32(g+28));
  if (!nb || nb>256 || !Ptr(names)) return;
  const uint32_t meta=names+nb*32;
  if (REX_LOAD_U32(meta)!=0x58563553u) { instances.erase(model); return; } // XV5S
  const uint32_t table=REX_LOAD_U32(model+1032);
  if (!Ptr(table)) return;
  if (!instances.count(model)) {
    if (instances.size()>=16) instances.clear();
    Instance s;
    if (!Load(base,g,meta,nb,s)) return;
    if (s.cola) for (uint32_t i=0;i<nb;++i) {
      char name[33]{};
      std::memcpy(name,base+names+i*32,32);
      if (std::strstr(name,"_LHAND")) s.palms[0]=i;
      if (std::strstr(name,"_RHAND")) s.palms[1]=i;
    }
    instances.emplace(model,std::move(s));
  }
  auto& s=instances.at(model);
  if (s.awg!=g || s.marker!=meta) { instances.erase(model); return; }
  if (s.last==frame) return;
  s.last=frame;
  const auto start=std::chrono::steady_clock::now();
  // B3: matrices por filas, traslacion en 48/52/56. Se pasa a mundo con
  // el luchador propietario para que correr/volar tambien produzca inercia.
  M world;
  bool owner=false;
  constexpr GA cfg=0x823D6CF4;
  const uint32_t manager=REX_LOAD_U32(cfg);
  if (Ptr(manager)) {
    for (uint32_t side=0;side<2;++side) {
      const uint32_t x=manager+2096+side*8240;
      if (REX_LOAD_U32(x+2952)==model || REX_LOAD_U32(x+4616)==model) {
        world=Matrix(base,x);
        std::swap(world.v[1],world.v[4]); std::swap(world.v[2],world.v[8]); std::swap(world.v[6],world.v[9]);
        owner=true;
        break;
      }
    }
  }
  for (uint32_t i=0;i<nb;++i) s.bones[i]=Matrix(base,table+i*64);
  for (auto& n:s.physics.nodes) n.target=world.Point(s.bones[n.bone].Point(n.bind));
  const bool cloth=!s.physics.cloth.links.empty();
  const bool tip=cloth && s.cola && s.physics.nodes.size()==13;
  V raw[10];
  const float scale=Length(world.Dir({1,0,0}));
  if (cloth) {
    for (auto& l:s.physics.cloth.limbs) {
      l.a=world.Point(s.bones[l.bone_a].Point({})); l.b=world.Point(s.bones[l.bone_b].Point({}));
    }
    // Como `carry`, pero al girar: lo que la costura gire de mas en un cuadro se lleva la tela entera, sin enrollarla.
    for (const auto& n:s.physics.nodes) if (n.pinned) {
      V now[3], axis; float c=-.5f;
      for (int j=0;j<3;++j) {
        now[j]=Unit(world.Dir(s.bones[n.bone].Dir({float(j==0),float(j==1),float(j==2)})));
        axis=axis+Cross(s.side[j],now[j])*.5f; c+=Dot(s.side[j],now[j])*.5f;
      }
      const float angle=std::acos(std::clamp(c,-1.f,1.f)), extra=angle-.1f;
      if (Length(s.side[0])>.5f && extra>0) {
        const V k=Length(axis)>.05f ? Unit(axis) : V{0,1,0};
        const float co=std::cos(extra), si=std::sin(extra);
        const auto spin=[&](V p) { const V d=p-s.physics.anchor; return s.physics.anchor+d*co+Cross(k,d)*si+k*(Dot(k,d)*(1-co)); };
        for (auto& q:s.physics.nodes) { q.p=spin(q.p); q.previous=spin(q.previous); }
      }
      for (int j=0;j<3;++j) s.side[j]=now[j];
      break;
    }
    // Impulso muscular en los ejes de la cintura. El mismo cordón resuelve inercia, giros y choques.
    if (s.cola) {
      const auto& waist=s.bones[s.physics.nodes.front().bone];
      const float t=float(s.physics.steps%360)/60.f;
      for (auto& n:s.physics.nodes) if (!n.pinned) {
        const float u=std::clamp(Length(n.bind-s.physics.nodes.front().bind)/6.f,0.f,1.f);
        const float a=3.14159265f*t-1.6f*u;
        n.previous=n.previous-world.Dir(waist.Dir(V{.009f*std::sin(a),.017f*std::cos(a),.018f*std::sin(a)}))*(u*u);
      }
    }
    s.physics.StepCloth(scale,owner,world.v[13]);
    // La inercia puede plegar dos tramos vecinos en sentidos opuestos. Medir
    // el giro en el plano normal a cada tramo, siguiendo el marco de la cintura.
    // El dibujo se filtra sin devolver energía al cordón ni mover la costura.
    if (tip) {
      auto& nodes=s.physics.nodes;
      V turn[10], edge[10];
      V root=Unit(nodes[2].p-nodes[1].p);
      V lateral=Unit(Cross(root,s.side[0]));
      auto advance=[](V t,V d,V v) {
        return Unit(v-(t+d)*(Dot(v,d)/std::max(.00001f,1.f+Dot(t,d))));
      };
      V t=root, v=lateral;
      bool changed=false;
      for (int i=0;i<10;++i) {
        raw[i]=nodes[i+3].p;
        edge[i]=raw[i]-nodes[i+2].p;
        const V d=Unit(edge[i]);
        const float angle=std::acos(std::clamp(Dot(t,d),-1.f,1.f));
        const V axis={Dot(d,v),Dot(d,Cross(t,v)),0};
        turn[i]=Unit(axis)*std::min(angle,.54f);
        changed|=angle>.54f;
        v=advance(t,d,v); t=d;
      }
      // Proyectar los giros vecinos hacia su media. Limitar también la variación
      // temporal con un único factor para conservar el reparto espacial.
      for (int pass=0;pass<6;++pass) for (int i=1;i<10;++i) {
        const V diff=turn[i]-turn[i-1];
        const float r=Length(diff);
        const float u=Length(turn[i-1]), v=Length(turn[i]);
        const bool opposed=std::min(u,v)>.32f && Dot(turn[i-1],turn[i])<-.5f*u*v;
        if (r<=.465f || (!opposed && std::max(u,v)<.50f)) continue;
        const V half=diff*(.5f*(1.f-.465f/r));
        turn[i-1]=turn[i-1]+half; turn[i]=turn[i]-half;
        changed=true;
      }
      float speed=.18f;
      if (s.ready) for (int i=0;i<10;++i)
        speed=std::max(speed,Length(turn[i]-s.bend[i]));
      changed|=speed>.18f;
      t=root; v=lateral;
      for (int i=0;i<10;++i) {
        auto& b=s.bend[i];
        b=speed>.18f ? b+(turn[i]-b)*(.18f/speed) : turn[i];
        if (!changed) continue;
        const float a=Length(b);
        const V d=Unit(t*std::cos(a)+(v*b.x+Cross(t,v)*b.y)*(a>.00001f ? std::sin(a)/a : 1.f));
        nodes[i+3].p=nodes[i+2].p+d*Length(edge[i]);
        v=advance(t,d,v); t=d;
      }
      // El filtrado angular puede volver a meter el cordon en el pantalon
      // despues de StepCloth. Comprobar la curva que se va a dibujar, con
      // el ancho del anillo y la holgura de la tela sobre muslos y espinillas.
      // La salida de la cola sigue el fondo del pantalon en cada talla.
      const float width=std::clamp(std::abs(nodes.front().bind.z),.9f,1.1f);
      const auto touches=[&]() {
        const auto hits=[&](V a,V b,float ra,float rb) {
          const V axis=b-a;
          const float inv=1.f/std::max(1e-8f,Dot(axis,axis));
          const auto inside=[&](V p,float radius) {
            const float t=std::clamp(Dot(p-a,axis)*inv,0.f,1.f);
            const float r=(ra+t*(rb-ra)+radius)*scale;
            const V d=p-a-axis*t;
            return Dot(d,d)<r*r;
          };
          for (int i=3;i<13;++i) {
            const V p=nodes[i].p;
            if (inside(p,nodes[i].radius) || inside((p+nodes[i-1].p)*.5f,nodes[i].radius)) return true;
          }
          return false;
        };
        const auto& legs=s.physics.cloth.limbs;
        for (const auto& limb:legs) {
          const bool shin=std::none_of(legs.begin(),legs.end(),[&](const Limb& other) {
            return other.bone_a==limb.bone_b;
          });
          if (!shin) {
            if (hits(limb.a,limb.b,1.64f*width,1.64f*width)) return true;
            continue;
          }
          // El volumen del pantalon se ensancha bajo la rodilla antes
          // de estrecharse en la bota. El pie gira con su propio hueso.
          const V calf=limb.a+(limb.b-limb.a)*.30f;
          const V toe=limb.b+world.Dir(s.bones[limb.bone_b].Dir({1.8f,.9f,0}));
          if (hits(limb.a,limb.b,1.7f*width,limb.rb+.71f) ||
              hits(calf,limb.b,2.f*width,1.35f) || hits(limb.b,toe,1.1f,.75f)) return true;
        }
        // Al apoyar las manos en una caida, los dedos pueden alcanzar la punta.
        for (const auto i:s.palms) if (i) {
          const auto& hand=s.bones[i];
          if (hits(world.Point(hand.Point({})),world.Point(hand.Point({1.55f,0,0})),.66f,.55f)) return true;
        }
        return false;
      };
      if (touches() || s.relief>0) {
        // Desviar hacia el lado de salida, a lo largo de la cintura. Se
        // conserva la longitud de cada tramo y la raiz queda fija.
        const V out=Unit(s.side[0]*std::copysign(1.5f,nodes[2].bind.x)-s.side[1]*.5f-s.side[2]);
        const V guide=Unit(V{Dot(out,lateral),Dot(out,Cross(root,lateral)),0})*
                      std::acos(std::clamp(Dot(root,out),-1.f,1.f));
        const auto arc=[&](float mix) {
          V d=root, u=lateral;
          for (int i=0;i<10;++i) {
            const V b=s.bend[i]*(1.f-mix)+guide*(mix*(i<3 ? 1.f/3.f : 0.f));
            const float a=Length(b);
            const V next=Unit(d*std::cos(a)+(u*b.x+Cross(d,u)*b.y)*(a>.00001f ? std::sin(a)/a : 1.f));
            nodes[i+3].p=nodes[i+2].p+next*Length(edge[i]);
            u=advance(d,next,u); d=next;
          }
        };
        // Soltar gradualmente al cesar el contacto, sin realimentar StepCloth.
        float low=std::max(0.f,s.relief-.065f), high=1.f;
        if (low>0) arc(low);
        if (touches()) {
          for (int k=0;k<8;++k) {
            const float mid=(low+high)*.5f;
            arc(mid);
            if (touches()) low=mid; else high=mid;
          }
          arc(high); low=high;
        }
        s.relief=low;
      }
      s.ready=true;
    }
    s.physics.Frames();
    // Un giro en seco la deja del reves y enrollada, con el contorno negro a la vista: lo vuelto regresa a su sitio.
    bool back=false;
    for (size_t i=0;i<s.physics.nodes.size();++i) {
      auto& n=s.physics.nodes[i]; const auto& f=s.physics.cloth.frames[i];
      if (n.pinned || !f.ok || f.cord || Dot(f.p[2],f.t[2])>-.1f) continue;
      const V pull=(n.target-n.p)*.2f; n.p=n.p+pull; n.previous=n.previous+pull; back=true;
    }
    if (back) s.physics.Frames();
  }
  s.body.clear();
  // Esferas del cuerpo a partir de huesos reales, no coordenadas de pantalla.
  // Se escogen por sufijo para que no se asuma el orden de Goku en Vegeta/Piccolo.
  for (uint32_t i=0;i<nb && !cloth;++i) {
    const char* label=reinterpret_cast<const char*>(base+names+i*32);
    char name[33]{}; std::memcpy(name,label,32);
    if (std::strstr(name,"_HEAD") || std::strstr(name,"_CHEST") || std::strstr(name,"_WAIST")) {
      const float r=std::strstr(name,"_HEAD") ? .75f : 1.2f;
      s.body.push_back({world.Point(s.bones[i].Point({})),r});
    }
  }
  if (!cloth) s.physics.Step(s.body);
  const uint32_t out=GpuVertices(base,g,s.count*44);
  if (out!=s.out) {
    s.out=out;
    REXLOG_INFO("dbz3 xv2 fisica: modelo_awg={:08X} bufer={:08X} original={:08X}",g,out,s.vb);
  }
  for (const auto& v:s.vertices) {
    V delta, rest;
    float held=0;
    for (size_t k=0;k<4;++k) if (v.node[k]) {
      const auto& n=s.physics.nodes[v.node[k]-1];
      delta=delta+(n.p-n.target)*v.weight[k];
      rest=rest+n.target*v.weight[k]; held+=v.weight[k];
    }
    if (cloth && v.node[0]) {  // lo que sobresale de la tela (forro, grosor) gira con ella; si no, asoma por el otro lado
      const V off=world.Point(s.bones[v.bone].Point(v.bind))*held-rest;
      const V turned=s.physics.Turn(v.node[0]-1,off);
      if (Finite(turned)) delta=delta+turned-off;
    }
    if (cloth && scale>1e-4f) delta=delta*(1/(scale*scale));
    const V p=v.bind+s.bones[v.bone].InvDir(world.InvDir(delta));
    if (!Finite(p)) continue;
    const auto store=[&](uint32_t at,V x) {  // en el AWG y, si existe, en la copia que se dibuja
      for (const uint32_t vb:{s.vb,out}) if (vb) {
        const uint32_t a=vb+v.index*44+at;
        REX_STORE_U32(a,std::bit_cast<uint32_t>(x.x));
        REX_STORE_U32(a+4,std::bit_cast<uint32_t>(x.y));
        REX_STORE_U32(a+8,std::bit_cast<uint32_t>(x.z));
      }
    };
    store(0,p);
    if (!cloth || !v.node[0]) continue;
    const auto& bone=s.bones[v.bone];
    const V n=Unit(bone.InvDir(world.InvDir(s.physics.Turn(v.node[0]-1,world.Dir(bone.Dir(v.normal))))))*Length(v.normal);
    if (Finite(n)) store(20,n);
  }
  if (tip) for (int i=0;i<10;++i) s.physics.nodes[i+3].p=raw[i];
  const double us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
  s.max_us=std::max(s.max_us,us);
  if (s.physics.steps==120 || s.physics.steps%600==0)
    REXLOG_INFO("dbz3 xv2 fisica: cuadros={} contactos={} desplazamiento_max={:.5f} coste_max_us={:.1f}",
                s.physics.steps,s.physics.contacts,s.physics.max_offset,s.max_us);
}
}  // namespace dbz3::xv2

DBZ3_HOOK_EU(sub_82088F70) {
  ++dbz3::xv2::frame;
  orig(ctx,base);
}

// Paso de animacion: conserva el modelo en r3 (generated.27 / EU.17).
// Se usan las matrices de la ultima pose completa; el motor compone la nueva
// despues. El render estatico 0x8208F3A0 usa otro tipo de instancia.
DBZ3_HOOK(sub_8208DE08, dbz3eu_sub_8208DDD0) {
  const uint32_t model=ctx.r3.u32;
  orig(ctx,base);
  dbz3::xv2::BeforeDraw(base,model);
}
