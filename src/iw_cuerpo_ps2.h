// Cuerpos de los minijuegos dibujados en Escena. El actor del guest aporta
// el estado y las colisiones. Los datos se leen de las copias del jugador.
// Las rutas que ya dibujan al luchador nativo usan anim_iw.cpp directamente.
#pragma once

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include <rex/logging.h>

#include "anim_iw.h"
#include "ingame/native_ui.h"
#include "pasarela.h"
#include "ps2_modelo.h"

namespace dbz3::iwcuerpo {
namespace rt = anim::retarget;

// ID del ELF, primer #AMO (paso 2: el #AMT va detras), primer #AWO
// (paso 1), variantes consecutivas. 0 reserva el camino PS2.
// No deducir IDs por indice del menu ni usar un personaje parecido.
struct Familia { uint16_t id, amo, fid, cantidad; };
inline constexpr Familia kFamilias[] = {
    {0,373,264,24}, {44,341,0,9}, {2,328,246,3}, {3,311,235,6}, {4,289,225,6},
    {6,500,298,4}, {7,701,416,10}, {7,723,426,4}, {54,685,0,6}, {8,644,390,6},
    {9,633,383,4}, {10,548,327,3}, {11,573,350,3}, {12,664,400,2}, {13,756,445,3},
    {14,621,377,2}, {15,671,410,2}, {55,482,0,4}, {56,566,0,2}, {27,228,181,12},
    {28,74,70,2}, {29,81,75,2}, {30,88,80,3}, {33,184,146,6}, {34,160,128,2},
    {39,122,99,2}, {64,511,305,6}, {74,745,438,4}, {68,277,217,1}, {70,279,218,1},
    {68,281,219,1}, {70,283,220,1}
};
struct ModeloIW { int id=-1, amo=-1, fid=0; };
inline ModeloIW ModeloDe(size_t amo) {
  for (const auto& f:kFamilias) {
    if (amo<f.amo || (amo-f.amo)%2 || (amo-f.amo)/2>=f.cantidad) continue;
    return {f.id,int(amo),f.fid ? f.fid+int((amo-f.amo)/2) : 0};
  }
  return {};
}
inline ModeloIW ModeloPersonaje(int id, int variante=0) {
  if (variante<0) return {};
  for (const auto& f:kFamilias) if (f.id==id) {
    if (variante<f.cantidad) return ModeloDe(f.amo+2*variante);
    variante-=f.cantidad;
  }
  return {};
}
inline constexpr float kAroCabeza=4.189f;
inline ps2::V3 Normal(ps2::V3 a,ps2::V3 respaldo={0,1,0}) {
  const float d=std::sqrt(a.x*a.x+a.y*a.y+a.z*a.z);
  return std::isfinite(d) && d>1.e-6f ? ps2::V3{a.x/d,a.y/d,a.z/d} : respaldo;
}
inline void Normales(ps2::Malla& m) {
  for (auto& t:m.tris) {
    auto delta=[](ps2::V3 a,ps2::V3 b) { return ps2::V3{a.x-b.x,a.y-b.y,a.z-b.z}; };
    const auto a=delta(t.p[1],t.p[0]),b=delta(t.p[2],t.p[0]);
    const auto n=Normal({a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x});
    for (auto& v:t.n) v=Normal(v,n);
  }
}

// AWG0 contiene el cuerpo completo con la variante de cara/manos L00.
// Solo para los actores que el modulo dibuja en Escena. Los luchadores
// visibles del guest siguen usando directamente el renderizador de B3.
namespace hd {
struct Lector {
  rt::Bytes b;
  uint32_t U(size_t p) const { return std::byteswap(rt::U32(b,p)); }
  float F(size_t p) const { return std::bit_cast<float>(U(p)); }
  bool Cabe(size_t p,size_t n) const { return rt::Cabe(b,p,n); }
  Lector Hijo(size_t i) const {
    const size_t p=U(20)+16*i, o=U(p), n=U(p+4);
    if (i>=U(16) || !Cabe(p,16) || !Cabe(o,n)) return {};
    return {b.subspan(o,n)};
  }
};
inline ps2::M34 Matriz(rt::Q q, ps2::V3 pos) {
  const auto [w,x,y,z]=rt::Unidad(q);
  return {{float(1-2*(y*y+z*z)),float(2*(x*y-w*z)),float(2*(x*z+w*y)),pos.x,
           float(2*(x*y+w*z)),float(1-2*(x*x+z*z)),float(2*(y*z-w*x)),pos.y,
           float(2*(x*z-w*y)),float(2*(y*z+w*x)),float(1-2*(x*x+y*y)),pos.z}};
}
inline bool Leer(rt::Bytes bin, ps2::Modelo& salida, std::vector<std::string>& nombres) {
  if (!rt::Marca(bin,"#AMB")) return false;
  const Lector a=Lector{bin}.Hijo(0), z=Lector{bin}.Hijo(1);
  if (!rt::Marca(a.b,"#AWO") || !rt::Marca(z.b,"#AZT") || !a.U(24) || !a.Cabe(a.U(28),4)) return false;
  const size_t ab=a.U(a.U(28)), nb=a.U(16), nom=a.U(36), nt=z.U(16), tabla=z.U(20);
  if (!nb || nb>128 || !a.Cabe(nom,32*nb) || !a.Cabe(ab,64) || !nt || nt>256 || !z.Cabe(tabla,4*nt)) return false;
  const Lector g{a.b.subspan(ab)};
  if (!rt::Marca(g.b,"#AWG") || g.U(16)!=nb) return false;
  const size_t ejes=g.U(20), mat=g.U(32), nm=g.U(36), vb=g.U(44), ib=g.U(48), ni=g.U(52),
               pal=g.U(56), np=g.U(60);
  if (!g.Cabe(ejes,80*nb) || !nm || nm>512 || !g.Cabe(mat,80*nm) ||
      !vb || vb%44 || ib<vb || !g.Cabe(ib,ni) || !np || np>256 || !g.Cabe(pal,4*np)) return false;
  ps2::Modelo modelo;
  modelo.esq=std::make_shared<ps2::Esqueleto>();
  auto& esq=*modelo.esq;
  std::vector<ps2::M34> mundo;
  std::vector<std::string> ns;
  for (size_t j=0;j<nb;++j) {
    const auto nombre=rt::Nombre(a.b,nom+32*j);
    if (nombre.empty()) return false;
    ns.emplace_back(nombre);
    const size_t p=ejes+80*j, padre=g.U(p+64);
    if (padre && (padre<ejes || (padre-ejes)%80 || padre>=p)) return false;
    const int pa=padre ? int((padre-ejes)/80) : -1;
    const rt::Q q{g.F(p+12),g.F(p),g.F(p+4),g.F(p+8)};
    if (!(rt::Dot(q,q)>.99 && rt::Dot(q,q)<1.01)) return false;
    for (size_t c=16;c<28;c+=4) if (!(std::abs(g.F(p+c))<10000)) return false;
    const auto local=Matriz(q,{g.F(p+16),g.F(p+20),g.F(p+24)});
    esq.padre.push_back(pa);
    esq.local.push_back(local);
    mundo.push_back(pa<0 ? local : mundo[size_t(pa)]*local);
    esq.inv_mundo.push_back(mundo.back().Inversa());
  }
  if (rt::Indice(ns,"WAIST")<0 || rt::Indice(ns,"HEAD")<0) return false;
  size_t pixeles=0;
  for (size_t j=0;j<nt;++j) {
    const size_t p=z.U(tabla+4*j), d=z.U(p+20), tam=z.U(p+24);
    if (!z.Cabe(p,28) || tam<128 || !z.Cabe(d,tam)) return false;
    const size_t alto=rt::U32(z.b,d+12), ancho=rt::U32(z.b,d+16);
    if (!alto || !ancho || alto>4096 || ancho>4096 || (pixeles+=alto*ancho)>16777216) return false;
    ingame::native_ui::Image im;
    if (!ingame::native_ui::DecodificarDds(z.b.subspan(d,tam),im)) return false;
    modelo.tex.push_back({im.w,im.h,std::move(im.rgba)});
  }
  // Lista (4) o tira (5). Los indices B cuentan primitivas. El byte bajo
  // de bone elige un SLOT de la paleta, nunca el indice de esqueleto.
  for (size_t j=0;j<nb;++j) {
    const size_t brazo=g.U(ejes+80*j+52);
    if (!brazo) continue;
    if (!g.Cabe(brazo,8)) return false;
    const size_t grupo=g.U(brazo+4);
    if (!grupo) continue;
    const size_t n=g.U(grupo);
    if (!g.Cabe(grupo,4) || n>512 || !g.Cabe(grupo,96*n)) return false;
    for (size_t k=0;k<n;++k) {
      const size_t d=grupo+96*k, material=g.U(d+36)>>16, prim=g.U(d+48), s=g.U(d+64), cuenta=g.U(d+68);
      if (!cuenta) continue;
      if (material>=nm || (prim!=4 && prim!=5) || s+(prim==5 ? cuenta+2 : cuenta*3)>ni/2 ||
          esq.crudo.tris.size()+cuenta>150000) return false;
      const size_t mt=mat+80*material;
      const uint32_t tex=g.U(mt+48);
      if (tex!=0xffffffff && tex>=nt) return false;
      auto canal=[&](size_t o) { const float x=g.F(mt+o); return std::isfinite(x) ? int(std::clamp(x,0.f,1.f)*255+.5f) : 255; };
      const ImU32 color=IM_COL32(canal(0),canal(4),canal(8),255);
      for (size_t t=0;t<cuenta;++t) {
        const size_t inicio=ib+2*(s+(prim==5 ? t : t*3));
        size_t ix[3]{};
        for (size_t c=0;c<3;++c) ix[c]=size_t(g.b[inicio+2*c])*256+g.b[inicio+2*c+1];
        if (ix[0]==ix[1] || ix[1]==ix[2] || ix[2]==ix[0]) continue;
        if (prim==5 && (t&1)) std::swap(ix[0],ix[1]);
        ps2::Malla::Tri tr{};
        tr.tex=tex==0xffffffff ? -1 : int(tex);
        tr.trans=(g.U(mt+56)&0x80000000u)!=0;
        tr.con_color=color!=IM_COL32_WHITE;
        for (size_t c=0;c<3;++c) {
          if (ix[c]>=vb/44) return false;
          const size_t p=ib-vb+44*ix[c], slot=g.U(p+16)&255;
          const size_t h=slot && slot<np ? g.U(pal+4*slot) : (prim==5 ? 0 : j);
          if (h>=nb) return false;
          for (size_t off:{0u,4u,8u,20u,24u,28u,36u,40u})
            if (!(std::abs(g.F(p+off))<10000)) return false;
          tr.hueso[c]=uint8_t(h);
          tr.p[c]=mundo[h].por({g.F(p),g.F(p+4),g.F(p+8)});
          tr.n[c]=mundo[h].gira({g.F(p+20),g.F(p+24),g.F(p+28)});
          tr.uv[c]={g.F(p+36),g.F(p+40)};
          tr.col[c]=color;
        }
        esq.crudo.tris.push_back(tr);
      }
    }
  }
  if (!esq.crudo) return false;
  Normales(esq.crudo);
  modelo.malla=esq.crudo;
  nombres=std::move(ns);
  salida=std::move(modelo);
  return true;
}
}  // namespace hd

// Mismo directorio que el lector de imagenes del juego. En caso de fallo
// no se abre la otra region.
std::vector<uint8_t> LeerModeloB3HD(int fid);

struct Cuerpo {
  ps2::Modelo m, pose;
  std::vector<ps2::Tex> tx;
  struct Fuente { std::vector<uint8_t> bsk, propio; bool ok = false; uint32_t banco=0; };
  std::vector<Fuente> fuentes;
  std::vector<uint8_t> global;   // 204/0: almacen global
  std::vector<std::string> nombres;
  std::map<uint32_t, ps2::Anim> anims;
  uint32_t ultimo = 0xFFFFFFFF;
  bool sin_raiz = false;   // actores del guion de vuelo: la cadera sin su pista (da la vuelta al mundo); los coloca el consumidor
  explicit operator bool() const { return m.esq && m.malla; }
  // `amo` y amo + 1 (#AMT) del DATA_CMN; `banco`: el #AMB con #BSK en el hijo 0 y su #AMM en el hijo 1.
  // Las fuentes se conservan por identidad. Dos BSK pueden usar el mismo
  // numero y apuntar a clips y almacenes completamente diferentes.
  uint32_t banco_actor=0;
  int fid_hd=0;
  float altura_reposo=0;
  std::map<uint64_t,ps2::Anim> por_banco;
  bool Cargar(pasarela::AfsPs2& cmn, size_t amo, size_t banco) {
    const bool externa=sin_raiz;
    *this=Cuerpo{};
    sin_raiz=externa;
    const auto raw=cmn.Entrada(amo);
    const size_t n=rt::U32(raw,16), o=rt::U32(raw,36);
    if (!rt::Marca(raw,"#AMO") || !n || n>128 || !rt::Cabe(raw,o,n*32)) return false;
    std::vector<std::string> iw;
    for (size_t j=0;j<n;++j) {
      const auto nombre=rt::Nombre(raw,o+32*j);
      if (nombre.empty()) return false;
      iw.emplace_back(nombre);
    }
    const auto modelo=ModeloDe(amo);
    if (anim::ModelosB3HD() && modelo.fid && banco!=912) {
      if (hd::Leer(LeerModeloB3HD(modelo.fid),m,nombres) && nombres==iw) fid_hd=modelo.fid;
      else REXLOG_WARN("dbz3 iwcuerpo: modelo HD {} ausente o incompatible con AMO {}, se conserva IW",modelo.fid,amo);
    }
    if (!fid_hd) {
      // CargarSuelto aplica TCC RGB solo a texturas sin alfa en el AMT.
      // No borrar mascaras de pelo, ojos ni transparencias de accesorios.
      m=ps2::CargarSuelto(raw,cmn.Entrada(amo+1),true,true,true,true);
      if (!m.esq || !m.malla || m.esq->padre.size()!=n) { m={}; return false; }
      nombres=std::move(iw);
      Normales(m.esq->crudo);
    }
    m.esq->centro={};
    for (const auto& t:m.esq->crudo.tris) for (auto v:t.p)
      altura_reposo=std::max(altura_reposo,-v.y);
    banco_actor=uint32_t(banco);
    auto leer=[&](size_t id) {
      if (std::any_of(fuentes.begin(),fuentes.end(),[&](const Fuente& f){return f.banco==id;})) return;
      const auto e=cmn.Entrada(id);
      const bool comun=id==204 || id==915;
      Fuente f;
      f.banco=uint32_t(id);
      f.bsk=pasarela::HijoAmb(e,comun ? 3 : 0);
      if (id==204) global=pasarela::HijoAmb(e,0);
      else f.propio=pasarela::HijoAmb(e,id==915 ? 0 : 1);
      f.ok=rt::Marca(f.bsk,"#BSK") && rt::Marca(id==204 ? global : f.propio,"#AMM");
      if (f.ok) fuentes.push_back(std::move(f));
    };
    leer(banco);
    if (banco!=912) {
      if (modelo.id==33) leer(914);
      for (size_t id:{915u,204u,922u,925u}) leer(id);
    }
    if (fuentes.empty()) { m={}; return false; }
    REXLOG_INFO("dbz3 iwcuerpo: AMO {}, FID HD {}, banco {}, {} huesos",amo,fid_hd,banco_actor,nombres.size());
    return true;
  }
  void CrearTexturas() { tx = ps2::Texturas(m); }
  bool LeerAnimacion(uint32_t codigo,uint32_t banco,ps2::Anim& an) const {
    if (!m.esq || nombres.size()!=m.esq->padre.size()) return false;
    for (const auto& fu:fuentes) {
      if (!fu.ok || (banco && banco!=fu.banco)) continue;
      if (!banco && fu.banco!=banco_actor && fu.banco!=204 && fu.banco!=915) continue;
      const auto& comun=fu.banco==915 ? fu.propio : global;
      rt::Clip clip;
      if (!rt::Resolver(fu.bsk,codigo,comun,fu.propio,clip)) continue;
      std::vector<std::string> origen;
      for (size_t j=0;j<clip.huesos;++j) origen.emplace_back(rt::Nombre(clip.amm,clip.nombres+j*32));
      auto todo=ps2::LeerAnim(clip.almacen==3 ? fu.propio : comun,clip.indice,clip.huesos);
      if (!todo || todo.ang.size()!=clip.huesos || todo.pos.size()!=clip.huesos) continue;
      an.cuadros=todo.cuadros;
      an.ang.resize(nombres.size());
      an.pos.resize(nombres.size());
      an.cuaternion=true;
      if (!todo.esc.empty()) { an.esc.resize(nombres.size()); an.escala=true; }
      const bool ciclo=rt::Ciclo(fu.banco,codigo);
      bool hay=false;
      for (size_t i=0;i<nombres.size();++i) {
        const int h=rt::Indice(origen,nombres[i]);
        if (h<0) continue;  // accesorio exclusivo del traje: mantener su eje de reposo
        an.ang[i]=std::move(todo.ang[h]);
        rt::Suavizar(an.ang[i],ciclo);
        if (size_t(h)<todo.esc.size()) an.esc[i]=std::move(todo.esc[h]);
        const auto& eje=m.esq->local[i].m;
        const bool cadera=rt::Hueso(nombres[i])=="WAIST";
        if (sin_raiz && cadera) {
          // El guion ya traslada al actor. Mantener la distancia de la
          // pelvis al suelo del propio traje, sin sumar la pista de mundo.
          an.pos[i]={{0,eje[3],eje[7]+altura_reposo,eje[11]}};
        } else {
          an.pos[i]=std::move(todo.pos[h]);
          // Locales sustituye la traslacion. IW la suma al eje de reposo
          // (1384F0): una clave (0,0,0) no anula la longitud del femur.
          auto& ks=an.pos[i];
          for (auto& p:ks) for (size_t c=0;c<3;++c) p[c+1]+=eje[3+4*c];
          if (cadera && ciclo && ks.size()>1 && ks.back()[0]>ks.front()[0]) {
            const auto ini=ks.front(),fin=ks.back();
            for (auto& p:ks) {
              const float u=(p[0]-ini[0])/(fin[0]-ini[0]);
              for (size_t c=1;c<4;++c) p[c]-=u*(fin[c]-ini[c]);
            }
          }
        }
        hay=hay || !an.ang[i].empty() || !an.pos[i].empty();
      }
      if (hay) return true;
      an={};
    }
    return false;
  }
  const ps2::Anim* Anim(uint32_t codigo) {
    if (sin_raiz) return AnimDeBanco(0,codigo);
    auto [it,nueva]=anims.try_emplace(codigo);
    if (nueva) LeerAnimacion(codigo,0,it->second);
    return it->second ? &it->second : nullptr;
  }
  const ps2::Anim* AnimDeBanco(uint32_t banco,uint32_t codigo) {
    const uint64_t llave=(uint64_t(sin_raiz)<<63)|(uint64_t(banco)<<32)|codigo;
    auto [it,nueva]=por_banco.try_emplace(llave);
    if (nueva) LeerAnimacion(codigo,banco,it->second);
    return it->second ? &it->second : nullptr;
  }
  // Espacio local del actor. La posicion del escenario, incluida la cota
  // de su colision, se suma una unica vez en Poner. No corregir saltos,
  // cine, pared, vuelos, ni la raiz que el guion ya ha consumido.
  ps2::V3 aro{};
  float correccion_suelo=0;
  bool Posar(const ps2::Anim& a, float cuadro, bool suelo) {
    if (!m.esq || !a || !std::isfinite(cuadro) || nombres.size()>128) return false;
    const auto& esq=*m.esq;
    auto locales=ps2::Locales(esq,a,std::clamp(cuadro,0.f,float(a.cuadros-1))/60.f);
    ps2::PosarMatrices(esq,locales,a.relativa,pose.malla);
    if (!pose.malla || locales.size()!=nombres.size()) return false;
    correccion_suelo=0;
    if (suelo && !sin_raiz) {
      // La altura depende de la suela de este traje, no de la talla de Goku.
      std::array<bool,256> pie{};
      for (size_t j=0;j<nombres.size();++j) {
        const auto h=rt::Hueso(nombres[j]);
        pie[j]=h.starts_with("LFOOT") || h.starts_with("RFOOT");
      }
      for (const auto& t:pose.malla.tris) for (int j=0;j<3;++j) if (pie[t.hueso[j]])
        correccion_suelo=std::max(correccion_suelo,-t.p[j].y);
      if (correccion_suelo>0) for (auto& t:pose.malla.tris)
        for (auto& p:t.p) p.y+=correccion_suelo;
    }
    const int cabeza=rt::Indice(nombres,"HEAD");
    if (cabeza>=0) {
      auto matriz=locales[cabeza];
      for (int h=cabeza;esq.padre[h]>=0;) {
        if (esq.padre[h]>=h) return false;
        h=esq.padre[h];
        matriz=locales[h]*matriz;
      }
      aro={matriz.m[3],matriz.m[7]+kAroCabeza+correccion_suelo,matriz.m[11]};
    }
    return true;
  }
  // Hilo de la interfaz: la pose del cuerpo A del luchador x, en su sitio. Sin esa animacion en el banco, la ultima pose.
  void Poner(ps2::Escena& e, const ps2::Camara& cam, uint8_t* base, uint32_t x, const ps2::Escena::Toon& toon, const ps2::V3* fija = nullptr) {
    anim::EstadoCuerpo st{};
    if (!*this || !anim::LeerEstadoCuerpo(base, x, 0, st) || !st.hay) return;
    if (!std::isfinite(st.cuadro)) return;
    const auto origen=anim::OrigenCodigoIW(st.codigo&0xFFF,banco_actor);
    if (const ps2::Anim* a=AnimDeBanco(origen.banco,origen.codigo)) {
      const bool suelo=(origen.banco==915 || origen.banco==914) &&
          (origen.codigo<=0x0B || (origen.codigo>=0x15 && origen.codigo<=0x1B) ||
           origen.codigo==0x1F || origen.codigo==0x23);
      if (!Posar(*a,st.cuadro,suelo)) return;
      ultimo=origen.codigo;
    }
    if (!pose.malla) return;
    auto f = [&](uint32_t o) { const uint8_t* b = base + x + o; const uint32_t u = uint32_t(b[0]) << 24 | uint32_t(b[1]) << 16 | uint32_t(b[2]) << 8 | b[3]; float v; std::memcpy(&v, &u, 4); return v; };
    const float giro = std::atan2(f(32), f(40));
    if (static int n = 0; std::getenv("DBZ3_IW_EVENTOS_LOG") && ++n % 120 == 1) {
      ps2::V3 c0{};
      const auto& t0 = pose.malla.tris[0];
      c0 = t0.p[0];
      ImVec2 o; float k = 0;
      const bool vis = cam.P(ps2::V3{f(48), f(52) + 5, f(56)}, o, k);
      REXLOG_INFO("dbz3 iwcuerpo: pos ({:.1f},{:.1f},{:.1f}) tri0 ({:.1f},{:.1f},{:.1f}) tris {} tex {} cam ok {} vis {} px ({:.0f},{:.0f}) k {:.1f}", f(48), f(52), f(56), c0.x, c0.y, c0.z, pose.malla.tris.size(), tx.size(), cam.ok, vis, o.x, o.y, k);
    }
    e.Tapable(false);
    e.Poner(cam, pose.malla, tx, fija ? *fija : ps2::V3{f(64), f(68), f(72)}, giro, 1.0f, toon);
    e.Tapable(true);
  }
};

// Los dos actores de un minijuego: oculta los de B3 y pinta los de IW. Los modelos y bancos salen de PINE (TABLA_REVISION_USUARIO.md).
struct Pareja {
  Cuerpo c[2];
  ps2::Escena escena;
  bool tex = false;
  explicit operator bool() const { return bool(c[0]) || bool(c[1]); }
  // Hilo de la interfaz, con el combate en marcha. x0/x1: los dos luchadores.
  void Pintar(ImGuiIO& io, uint8_t* base, uint32_t x0, uint32_t x1) {
    if (!*this) return;
    if (!tex) { tex = true; for (auto& k : c) if (k) k.CrearTexturas(); }
    ps2::Camara cam = ps2::CamaraCombate(base, io.DisplaySize);
    if (!cam.ok) return;
    static ps2::Escena::Toon toon;
    toon.borde = 0.12f;
    toon.borde_tex = true;
    escena.Empezar();
    if (c[0]) c[0].Poner(escena, cam, base, x0, toon);
    if (c[1]) c[1].Poner(escena, cam, base, x1, toon);
    escena.Pintar(ImGui::GetBackgroundDrawList());
  }
};
}  // namespace dbz3::iwcuerpo
