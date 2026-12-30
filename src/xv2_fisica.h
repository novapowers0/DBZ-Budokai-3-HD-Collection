// XV5: controlador visual propio para cadenas SCD; no afecta golpes ni logica.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace dbz3::xv2 {
struct V {
  float x = 0, y = 0, z = 0;
  V operator+(V b) const { return {x+b.x, y+b.y, z+b.z}; }
  V operator-(V b) const { return {x-b.x, y-b.y, z-b.z}; }
  V operator*(float k) const { return {x*k, y*k, z*k}; }
};
inline float Dot(V a, V b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline V Cross(V a, V b) { return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x}; }
inline float Length(V a) { return std::sqrt(Dot(a,a)); }
inline V Unit(V a) { const float l=Length(a); return l>1e-7f ? a*(1/l) : V{0,1,0}; }
inline bool Finite(V a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }
struct M {
  float v[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
  V Dir(V p) const { return {p.x*v[0]+p.y*v[4]+p.z*v[8],p.x*v[1]+p.y*v[5]+p.z*v[9],p.x*v[2]+p.y*v[6]+p.z*v[10]}; }
  V Point(V p) const { return Dir(p)+V{v[12],v[13],v[14]}; }
  V InvDir(V p) const { return {p.x*v[0]+p.y*v[1]+p.z*v[2],p.x*v[4]+p.y*v[5]+p.z*v[6],p.x*v[8]+p.y*v[9]+p.z*v[10]}; }
};
struct Node {
  uint32_t bone=0;
  int parent=-1;
  bool pinned=true;
  V bind, target, p, previous;
  float radius=.045f;
};
struct Sphere { V center; float radius=0; };
// CAPAS26: prenda suelta (bloque TELA detras del XV5S). Cada punto de la malla es un nodo; los lados de la malla
// guardan su largo y la prenda cae por su peso, se retrasa al moverse y choca con cuerpo, brazos, piernas y suelo.
struct Link { uint32_t a=0, b=0; float rest=0; bool bend=false; };
struct Limb { uint32_t bone_a=0, bone_b=0; float ra=0, rb=0; V a, b; };
struct Cloth {
  float gravity=60, drag=.05f, shape=6, bend=.25f, cap=1.6f, carry=2.5f, floor=.08f;
  int passes=8;
  std::vector<float> reach;      // camino por la tela hasta el punto cosido
  std::vector<Link> links;
  std::vector<Limb> limbs;
  std::vector<uint8_t> room;     // nodo x miembro: parte del radio que ya respeta en reposo
  struct Frame { uint32_t a=0, b=0; V t[3], p[3]; bool ok=false, cord=false; };
  std::vector<V> mean;
  std::vector<Frame> frames;     // giro de la tela en cada nodo, para luz y contorno
};
struct Controller {
  std::vector<Node> nodes;
  Cloth cloth;
  V anchor;
  bool initialized=false;
  uint64_t steps=0, contacts=0;
  float max_offset=0;
  void Reset() {
    for (auto& n:nodes) n.p=n.previous=n.target;
    initialized=true;
  }
  // Empuja un punto fuera de un miembro. `room` evita despegar lo que en reposo ya toca el cuerpo.
  static bool Out(V& p,const Limb& l,float room,float scale) {
    if (room<=0) return false;
    const V ab=l.b-l.a; const float q=Dot(ab,ab);
    const float t=q>1e-9f ? std::clamp(Dot(p-l.a,ab)/q,0.f,1.f) : 0;
    const V c=l.a+ab*t, d=p-c;
    const float r=(l.ra+(l.rb-l.ra)*t)*room*scale, n2=Dot(d,d);
    if (n2>=r*r) return false;
    const float n=std::sqrt(n2);
    if (n<1e-6f) return false;
    p=c+d*(r/n); return true;
  }
  static bool Axes(V a,V b,V* e) {
    const V n=Cross(a,b); const float l=Length(n);
    if (l<1e-5f || !std::isfinite(l)) return false;
    e[0]=Unit(a); e[2]=n*(1/l); e[1]=Cross(e[2],e[0]); return true;
  }
  // La normal gira con la tela: si se queda como en reposo, el contorno negro sale por la cara equivocada.
  void Frames() {
    if (cloth.frames.empty()) {
      cloth.frames.resize(nodes.size());
      std::vector<std::vector<uint32_t>> near(nodes.size());
      for (const auto& l:cloth.links) if (!l.bend) { near[l.a].push_back(l.b); near[l.b].push_back(l.a); }
      for (size_t i=0;i<nodes.size();++i) {
        float best=0, thin=0;
        for (uint32_t a:near[i]) for (uint32_t b:near[i]) if (a<b) {
          const V x=nodes[a].target-nodes[i].target, y=nodes[b].target-nodes[i].target;
          const float q=Length(Cross(x,y));
          if (q>best) { best=q; cloth.frames[i].a=a; cloth.frames[i].b=b; }
          thin=std::max(thin,q/std::max(1e-9f,Length(x)*Length(y)));
        }
        if (thin>=.45f || near[i].empty()) continue;
        // Trenza o cordon: no hay cara, solo direccion entre los dos puntos mas separados.
        auto& f=cloth.frames[i]; f.cord=true; f.a=uint32_t(i); f.b=near[i][0];
        float far=Length(nodes[f.b].target-nodes[i].target);
        for (uint32_t a:near[i]) for (uint32_t b:near[i]) {
          const float q=Length(nodes[a].target-nodes[b].target);
          if (q>far) { far=q; f.a=a; f.b=b; }
        }
      }
    }
    for (size_t i=0;i<nodes.size();++i) {
      auto& f=cloth.frames[i]; const auto &q=nodes[i], &a=nodes[f.a], &b=nodes[f.b];
      if (f.cord) {  // giro minimo que lleva la direccion de reposo a la actual
        const V from=Unit(b.target-a.target), to=Unit(b.p-a.p), k=Cross(from,to);
        const float c=Dot(from,to); f.ok=Finite(from) && Finite(to) && c>-.98f;
        if (!f.ok) continue;
        f.t[0]={1,0,0}; f.t[1]={0,1,0}; f.t[2]={0,0,1};
        for (int j=0;j<3;++j) { const V v=Cross(k,f.t[j]); f.p[j]=f.t[j]+v+Cross(k,v)*(1/(1+c)); }
        continue;
      }
      f.ok=f.a!=f.b && Axes(a.target-q.target,b.target-q.target,f.t) && Axes(a.p-q.p,b.p-q.p,f.p);
    }
    // Un solo par de lados tiembla de un punto a otro y la luz sale a manchas: cada giro se promedia con sus vecinos.
    static constexpr V axis[3]={{1,0,0},{0,1,0},{0,0,1}};
    for (int pass=0;pass<1;++pass) {
      cloth.mean.assign(nodes.size()*3,V{});
      const auto add=[&](size_t to,uint32_t from) {
        if (cloth.frames[from].ok) for (int j=0;j<3;++j) cloth.mean[to*3+j]=cloth.mean[to*3+j]+Turn(from,axis[j]);
      };
      for (uint32_t i=0;i<nodes.size();++i) if (!cloth.frames[i].cord) add(i,i);
      for (const auto& l:cloth.links) if (!l.bend) { add(l.a,l.b); add(l.b,l.a); }
      for (size_t i=0;i<nodes.size();++i) {
        auto& f=cloth.frames[i]; V e[3];
        if (f.cord || !Axes(cloth.mean[i*3],cloth.mean[i*3+1],e)) continue;
        for (int j=0;j<3;++j) { f.t[j]=axis[j]; f.p[j]=e[j]; }
        f.ok=true;
      }
    }
  }
  V Turn(uint32_t i,V n) const {
    const auto& f=cloth.frames[i];
    return f.ok ? f.p[0]*Dot(n,f.t[0])+f.p[1]*Dot(n,f.t[1])+f.p[2]*Dot(n,f.t[2]) : n;
  }
  void StepCloth(float scale,bool has_floor,float floor_y) {
    const size_t n=nodes.size(), nl=cloth.limbs.size();
    V now; size_t pins=0;
    for (const auto& q:nodes) if (q.pinned) { now=now+q.target; ++pins; }
    if (!pins) return;
    now=now*(1.f/float(pins));
    const V move=now-anchor;
    const float dist=Length(move);
    bool reset=!initialized || dist>40;
    for (const auto& q:nodes) reset|=!Finite(q.target) || (q.pinned && Length(q.target-q.p-move)>4*scale);
    anchor=now;
    if (reset) { for (auto& q:nodes) q.p=q.previous=q.target; initialized=true; }
    // Una carrera o un salto de camara no estira la tela: lo que pase de `carry` por cuadro la lleva entera.
    const float keep=cloth.carry*scale;
    const V carry=!reset && dist>keep ? move*(1-keep/dist) : V{};
    constexpr float dt2=1.f/3600.f;
    for (auto& q:nodes) {
      if (q.pinned) { q.p=q.previous=q.target; continue; }
      q.p=q.p+carry; q.previous=q.previous+carry;
      const V v=(q.p-q.previous)*(1-cloth.drag);
      q.previous=q.p;
      q.p=q.p+v+((q.target-q.p)*cloth.shape+V{0,-cloth.gravity*scale,0})*dt2;
    }
    const auto floor=[&](Node& q) {
      if (has_floor) q.p.y=std::max(q.p.y,std::min(floor_y+cloth.floor*scale,q.target.y));
    };
    for (int pass=0;pass<cloth.passes;++pass) {
      for (const auto& l:cloth.links) {
        auto &a=nodes[l.a], &b=nodes[l.b];
        const float wa=a.pinned?0.f:1.f, wb=b.pinned?0.f:1.f, w=wa+wb;
        if (w==0) continue;
        const V d=b.p-a.p; const float len=Length(d), rest=l.rest*scale;
        if (len<1e-6f || (l.bend && len>=rest)) continue;
        const V c=d*((len-rest)/(len*w)*(l.bend?cloth.bend:1.f));
        a.p=a.p+c*wa; b.p=b.p-c*wb;
      }
      for (size_t i=0;i<n;++i) {
        auto& q=nodes[i];
        if (q.pinned) continue;
        const V off=q.p-q.target; const float cap=cloth.cap*cloth.reach[i]*scale, o=Length(off);
        if (o>cap) q.p=q.target+off*(cap/o);
        for (size_t k=0;k<nl;++k) contacts+=Out(q.p,cloth.limbs[k],cloth.room[i*nl+k]/255.f,scale);
        floor(q);
      }
      // La rodilla no debe colarse por el centro de un lado largo.
      if (pass+3<cloth.passes) continue;
      for (const auto& l:cloth.links) {
        auto &a=nodes[l.a], &b=nodes[l.b];
        if (l.bend || (a.pinned && b.pinned)) continue;
        for (size_t k=0;k<nl;++k) {
          const V m=(a.p+b.p)*.5f; V o=m;
          if (!Out(o,cloth.limbs[k],std::min(cloth.room[l.a*nl+k],cloth.room[l.b*nl+k])/255.f,scale)) continue;
          const V c=o-m;
          if (!a.pinned) a.p=a.p+c;
          if (!b.pinned) b.p=b.p+c;
        }
      }
    }
    for (auto& q:nodes) {
      if (!Finite(q.p)) q.p=q.previous=q.target;
      // Un choque no debe salir disparado como un muelle.
      const V v=q.p-q.previous; const float s=Length(v), top=cloth.carry*1.5f*scale;
      if (s>top) q.previous=q.p-v*(top/s);
      max_offset=std::max(max_offset,Length(q.p-q.target));
    }
    ++steps;
  }
  // Un paso por cuadro del guest, no por pase de sombra ni reloj del host.
  void Step(const std::vector<Sphere>& body) {
    if (nodes.empty()) return;
    bool reset=!initialized;
    for (const auto& n:nodes) reset |= !Finite(n.target) || Length(n.target-n.p)>40;
    if (reset) Reset();
    constexpr float dt=1.0f/60.0f;
    for (auto& n:nodes) {
      if (n.pinned) { n.p=n.previous=n.target; continue; }
      const V velocity=(n.p-n.previous)*.88f;
      n.previous=n.p;
      n.p=n.p+velocity+((n.target-n.p)*100+V{0,-10,0})*(dt*dt);
    }
    for (int pass=0;pass<6;++pass) {
      for (auto& n:nodes) {
        if (n.pinned) continue;
        if (n.parent>=0 && size_t(n.parent)<nodes.size()) {
          const auto& p=nodes[size_t(n.parent)];
          const float rest=Length(n.target-p.target);
          n.p=p.p+Unit(n.p-p.p)*rest;
        }
        // Limite de resorte: impide saltos al teletransportarse/cambiar de pose.
        const V offset=n.p-n.target;
        const float cap=std::max(.12f,n.parent>=0 ? Length(n.target-nodes[size_t(n.parent)].target)*.65f : .2f);
        if (Length(offset)>cap) n.p=n.target+Unit(offset)*cap;
        for (const auto& s:body) {
          const float r=s.radius+n.radius;
          // El bind ya puede tocar el cuerpo: no se expulsa una costura cosida
          // hacia una superficie distinta de la original.
          const float allowed=std::min(r,Length(n.target-s.center));
          const V d=n.p-s.center;
          if (Length(d)+1e-5f<allowed) { n.p=s.center+Unit(d)*allowed; ++contacts; }
        }
        if (!Finite(n.p)) n.p=n.previous=n.target;
      }
    }
    for (const auto& n:nodes) max_offset=std::max(max_offset,Length(n.p-n.target));
    ++steps;
  }
};
// Implementacion y gancho de cuadro en xv2_fisica_runtime.inl (hooks.cpp).
void BeforeDraw(uint8_t* base, uint32_t model);
}  // namespace dbz3::xv2
