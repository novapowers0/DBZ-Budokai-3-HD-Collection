// Reproductor de la escena PAL 1910 antes del titulo/VS. No usa los dos slots
// del combate: las matrices y la camara comparten el mundo de B1.
#include "ps2_modelo.h"
#include <rex/platform.h>
#include <toml++/toml.hpp>
#include <map>
#include <set>
#include <bit>
#include <stdexcept>
#include <tuple>
#if REX_PLATFORM_WIN32
#include <windows.h>
#include <mmsystem.h>
#endif

namespace dbz3::pasarela::nave {
bool LeerFigura1910(const std::filesystem::path&, ps2::Modelo&,
                    std::vector<std::vector<std::pair<float, int>>>&, std::vector<std::string>&);
}
namespace dbz3::pasarela {
std::vector<int16_t> LeerVoz1910(AfsPs2&, int, int, int);
}

namespace dbz3::pasarela::cine1910 {
inline constexpr int kAlpSalidaPal = 0xE5;
// OPUS-B1-08: en las 91 capturas PAL de PCSX2 la imagen (3D y subtitulo) sale 1 px a la derecha y 2 px mas abajo que el
// buffer de 640x448 (fila superior negra en 28/91; correlacion de los subtitulos: (1,2) en 52 de 65 cortes).
inline constexpr int kDespPal[2] = {1, 2};
#ifndef DBZ3_B1_CVARS   // arneses de tools/ (juez, materiales): sin cvars, comportamiento de serie
inline bool EscalaB1() { return std::getenv("DBZ3_B1_ESCALA") != nullptr; }
inline bool BilinealB1() { return std::getenv("DBZ3_B1_BILINEAL") != nullptr; }
inline bool VentanaVozB1() { return std::getenv("DBZ3_B1_VOZ_VENTANA") != nullptr; }
inline bool RollPalB1() { return std::getenv("DBZ3_B1_ROLL_PAL") != nullptr; }
inline bool PosReposoB1() { return std::getenv("DBZ3_B1_POS_REPOSO") != nullptr; }
inline bool CuaternionB1() { return std::getenv("DBZ3_B1_CUATERNION") != nullptr; }
inline bool PantallaPalB1() { return std::getenv("DBZ3_B1_PANTALLA_PAL") != nullptr; }
inline bool FundidoEntradaB1() { return std::getenv("DBZ3_B1_FUNDIDO_ENTRADA") != nullptr; }
inline bool CamaraPalB1() { return std::getenv("DBZ3_B1_CAMARA_PAL") != nullptr; }
inline bool HilosPalB1() { return std::getenv("DBZ3_B1_HILOS_PAL") != nullptr; }
inline bool RetardoPalB1() { return std::getenv("DBZ3_B1_RETARDO_PAL") != nullptr; }
inline bool CapasB1() { return std::getenv("DBZ3_B1_CAPAS") != nullptr; }
inline bool NodosB1() { return std::getenv("DBZ3_B1_NODOS") != nullptr; }
inline bool EjeCeroB1() { return std::getenv("DBZ3_B1_EJE_CERO") != nullptr; }
inline bool Ct32B1() { return std::getenv("DBZ3_B1_CT32") != nullptr; }
inline bool NieblaBgrB1() { return std::getenv("DBZ3_B1_NIEBLA_BGR") != nullptr; }
inline bool NieblaGsB1() { return std::getenv("DBZ3_B1_NIEBLA_GS") != nullptr; }
inline bool RelojEeB1() { return std::getenv("DBZ3_B1_RELOJ_EE") != nullptr; }
inline bool SombraPalB1() { return std::getenv("DBZ3_B1_SOMBRA_PAL") != nullptr; }
inline bool TicsSpxB1() { return std::getenv("DBZ3_B1_TICS_SPX") != nullptr; }
#endif
namespace {
#include "escena_b1_tics_1985.inl"
#include "escena_b1_reloj_ee.inl"
constexpr double kHz = 24000, kRate = 60;
using Bytes = std::vector<uint8_t>;
void Exigir(bool ok, const char* campo) {
  if (!ok) throw std::runtime_error(campo);
}
Bytes Leer(const std::filesystem::path& dir, const std::string& nombre, size_t tope = 32 << 20) {
  Exigir(!nombre.empty() && nombre.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_.") == std::string::npos &&
             nombre != "." && nombre != "..", "nombre de recurso");
  std::ifstream f(dir / nombre, std::ios::binary | std::ios::ate);
  const auto n = f.tellg();
  Exigir(n > 0 && uint64_t(n) <= tope, "archivo ausente o demasiado grande");
  Bytes out(static_cast<size_t>(n));
  f.seekg(0);
  Exigir(bool(f.read(reinterpret_cast<char*>(out.data()), n)), "lectura incompleta");
  return out;
}
uint32_t U32(const uint8_t* p) {
  return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
// Misma seleccion PAL que las laminas del capitulo; se toma del ajuste del jugador.
const char* BancoPal(int idioma) {
  switch (idioma) {
    case 3: return "DATA_GE.AFS";
    case 4: return "DATA_FR.AFS";
    case 5: return "DATA_SP.AFS";
    case 6: return "DATA_IT.AFS";
    default: return "DATA_EN.AFS";
  }
}
uint32_t U32(const Bytes& b, size_t p) {
  Exigir(p <= b.size() && b.size()-p >= 4,"puntero de recurso PAL");
  return U32(b.data()+p);
}
int16_t S16(const Bytes& b, size_t p) {
  Exigir(p <= b.size() && b.size()-p >= 2,"clave AMP truncada");
  return std::bit_cast<int16_t>(uint16_t(unsigned(b[p]) | unsigned(b[p+1])<<8));
}
int I(const toml::table& t, const char* k, int lo, int hi) {
  const auto v = t[k].value_exact<int64_t>();
  Exigir(v && *v >= lo && *v <= hi, k);
  return int(*v);
}
double D(const toml::table& t, const char* k, double lo, double hi) {
  const auto v = t[k].value<double>();
  Exigir(v && *v >= lo && *v <= hi, k);
  return *v;
}
const toml::array& Lista(const toml::table& t, const char* k, size_t max, size_t min = 1) {
  const auto* a = t[k].as_array();
  Exigir(a && a->size() >= min && a->size() <= max, k);
  return *a;
}
const toml::table& Tabla(const toml::node& n) {
  auto* t = n.as_table();
  Exigir(t != nullptr, "se esperaba una tabla");
  return *t;
}
template<size_t N>
void Pista(const toml::table& t, const char* k, int cuadros, std::vector<std::array<float,N>>& dst) {
  for (const auto& node : Lista(t, k, size_t(cuadros))) {
    const auto* a = node.as_array();
    Exigir(a && a->size() == N, k);
    std::array<float,N> p{};
    for (size_t i = 0; i < N; ++i) {
      const auto v = (*a)[i].value<double>();
      Exigir(v && std::isfinite(*v) && std::abs(*v) <= 1e6, k);
      p[i] = float(*v);
    }
    Exigir(p[0] >= 0 && p[0] < cuadros && (dst.empty() || p[0] > dst.back()[0]), k);
    dst.push_back(p);
  }
}
template<size_t N>
std::array<float,N-1> Muestra(const std::vector<std::array<float,N>>& p, float f) {
  auto it = std::upper_bound(p.begin(), p.end(), f, [](float v, const auto& k) { return v < k[0]; });
  const auto& a = it == p.begin() ? *it : *std::prev(it);
  const auto& b = it == p.end() ? a : *it;
  std::array<float,N-1> out{};
  const float u = b[0] > a[0] ? std::clamp((f-a[0])/(b[0]-a[0]), 0.f, 1.f) : 0.f;
  for (size_t i = 1; i < N; ++i) out[i-1] = a[i] + (b[i]-a[i])*u;
  return out;
}

using Punto = std::array<float,3>;
Punto Cruz(Punto a, Punto b) {
  return {a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]};
}
float Dot(Punto a, Punto b) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }
bool Unit(Punto& p) {
  const float l = std::sqrt(Dot(p,p));
  if (!(l > 1e-6f)) return false;
  for (float& x : p) x /= l;
  return true;
}
// Pistas de AMC/AML: n en +8, claves (u32 cuadro, floats) desde +12.
template<size_t N>
std::vector<std::array<float,N>> Claves(const Bytes& b, size_t off, int cuadros) {
  Exigir(off!=0,"pista PAL ausente");
  const size_t n=U32(b,off+8);
  Exigir(n>0 && n<=size_t(cuadros),"numero de claves PAL");
  std::vector<std::array<float,N>> out;
  for (size_t i=0;i<n;++i) {
    const size_t p=off+12+4*N*i;
    std::array<float,N> key{};
    const auto f=U32(b,p);
    Exigir(f<uint32_t(cuadros) && (out.empty() || float(f)>out.back()[0]),"cuadro de pista PAL");
    key[0]=float(f);
    for (size_t j=1;j<N;++j) {
      key[j]=std::bit_cast<float>(U32(b,p+4*j));
      Exigir(std::isfinite(key[j]) && std::abs(key[j])<=1e6f,"clave de pista PAL");
    }
    out.push_back(key);
  }
  return out;
}
struct LuzClip { int cuadros=0; std::vector<std::array<float,4>> dir,rgb; };
std::vector<LuzClip> LeerLuz(const Bytes& aml) {
  Exigir(U32(aml,0)==0x4c4d4123 && U32(aml,16)>=1 && U32(aml,16)<=64,"#AML");
  const size_t tabla=U32(aml,20);
  std::vector<LuzClip> out(U32(aml,16));
  for (size_t c=0;c<out.size();++c) {
    const size_t fila=tabla+16*c, pistas=U32(aml,fila+12);
    const uint32_t nf=U32(aml,fila+8);
    if (U32(aml,fila)!=10 || nf!=2) { out[c].cuadros=0; continue; }  // otros tipos de luz: no usados por el reproductor
    auto& l=out[c]; l.cuadros=int(nf);
    l.dir=Claves<4>(aml,U32(aml,pistas),l.cuadros);
    l.rgb=Claves<4>(aml,U32(aml,pistas+4),l.cuadros);
  }
  return out;
}

#include "escena_b1_raster.inl"

struct Toma { double t; cinematica::Paso paso; int clip = 0; };
ps2::Camara Camara(const Toma& toma, double u, ImVec2 centro, ImVec2 mitad) {
  const auto& p = toma.paso;
  const float f = float(std::clamp(u-toma.t, 0., double(p.cuadros-1)));
  const auto o = Muestra(p.cam_ojo,f), b = Muestra(p.cam_obj,f);
  Punto z{o[0]-b[0],o[1]-b[1],o[2]-b[2]};
  ps2::Camara cam;
  if (!Unit(z)) return cam;
  auto x = Cruz({0,1,0},z);
  if (!Unit(x)) return cam;
  auto y = Cruz(z,x);
  if (!p.cam_roll.empty()) {
    // FUN_00137450 -> FUN_00149d70(-roll) trabaja en los ejes GS (Y abajo, Z delante).
    // En estos ejes de camara (Y arriba, Z atras) corresponde girar con +roll.
    const float giro = Muestra(p.cam_roll,f)[0];
    const float r = RollPalB1() ? giro : -giro, c = std::cos(r), s = std::sin(r);
    for (int i=0;i<3;++i) { const float v=x[i]; x[i]=c*v+s*y[i]; y[i]=c*y[i]-s*v; }
  }
  const Punto axes[] = {x,y,z};
  for (int i=0;i<3;++i) {
    for (int j=0;j<3;++j) cam.m[4*j+i] = axes[i][j];
    cam.m[12+i] = -Dot(axes[i],o);
  }
  cam.m[15]=1;
  cam.c=centro; cam.h=mitad;
  cam.fov=std::clamp(Muestra(p.cam_fov,f)[0],0.08726646f,3.054326f);
  // FUN_001373d0(480): focal GS 240/tan(fov/2). 0x335e50: escalas 1 y 16/15,
  // la vertical se divide entre dos en FUN_0013d5d0. FUN_00144bf0 situa
  // los sprites con y * (9.142858/16): 448 unidades de UI son 256 del GS.
  cam.foco_x=mitad.x*(240.f/320.f);
  cam.foco_y=mitad.y; // 128 GS * (448/256) = 224
  cam.corte_cercano=raster::Cerca;
  cam.ok=true;
  return cam;
}

struct Clip {
  int cuadros = 0;
  std::vector<ps2::M34> hd;
  ps2::Anim ps;
};
struct MallaActor {
  bool hd = false, cielo = false;
  ps2::Modelo m;
  std::vector<std::string> huesos_ps2;
  int cabeza=-1, cara=-1;
  std::vector<std::pair<size_t,ps2::M34>> pelo;
  std::array<int,6> faldon{-1,-1,-1,-1,-1,-1};
  std::vector<std::vector<std::pair<float,int>>> rampa;
  // 0x38 (b1.c FUN_001576d0): variantes de un nodo (FACE/LHAND/RHAND...): el #AMG k lleva `Lnn_NODO`; el valor del selector
  // (nn, hex) dibuja ese #AMG en lugar de las partes L00 del hueso base. Sus triangulos van al final de esq->crudo.
  struct Nodo { std::string nombre; int hueso; bool simple=false; };   // simple: nodo sin variantes Lnn (escenarios: GROUND, SKY...)
  struct Var { int nodo, id; size_t a, b; };
  std::vector<Nodo> nodos;
  std::vector<Var> var;
  size_t base_n=0;
};
bool SinRefJuez() { const char* v=std::getenv("DBZ3_B1_JUEZ_SIN_0X38"); return v && *v && *v!='0'; }   // el juez compara con un Blender sin 0x38 ni sombras
bool ParseL(const std::string& s, int& id, std::string& nodo) {   // "..._L12_FACE" -> 0x12, "FACE"
  auto hex=[](char c) { return c>='0'&&c<='9' ? c-'0' : c>='A'&&c<='F' ? c-'A'+10 : -1; };
  for (size_t i=0;i+5<=s.size();++i)
    if (s[i]=='_'&&s[i+1]=='L'&&s[i+4]=='_'&&hex(s[i+2])>=0&&hex(s[i+3])>=0) {
      id=hex(s[i+2])*16+hex(s[i+3]); nodo=s.substr(i+5); return !nodo.empty();
    }
  return false;
}
void CargarVariantes(const Bytes& amo, MallaActor& d) {
  auto& sk=*d.m.esq;
  d.base_n=sk.crudo.tris.size();
  if (amo.size()<0x40 || SinRefJuez()) return;   // el juez compara con un Blender que no aplica 0x38
  for (size_t b=0;b<d.huesos_ps2.size();++b) {
    int id; std::string n;
    if (ParseL(d.huesos_ps2[b],id,n) && id==0) d.nodos.push_back({n,int(b)});
  }
  if (NodosB1()) for (size_t b=0;b<d.huesos_ps2.size();++b) {   // OPUS-B1-08: el resto de huesos, por su ultimo tramo (FUN_0014c460)
    const auto& h=d.huesos_ps2[b];
    const auto p=h.rfind('_');
    const std::string n=p==std::string::npos ? h : h.substr(p+1);
    if (!n.empty() && std::none_of(d.nodos.begin(),d.nodos.end(),[&](const auto& x){return x.nombre==n;}))
      d.nodos.push_back({n,int(b),true});
  }
  if (d.nodos.empty()) return;
  std::vector<ps2::M34> w(sk.padre.size());
  for (size_t b=0;b<w.size();++b) w[b]=sk.padre[b]<0 ? sk.local[b] : w[size_t(sk.padre[b])]*sk.local[b];
  const uint32_t namg=U32(amo.data()+24), amgs=U32(amo.data()+28);
  const size_t fin=std::min<size_t>(U32(amo.data()+36),amo.size());
  auto at=[&](uint32_t k)->size_t { return k<namg && amgs+4*size_t(k)+4<=amo.size() ? size_t(U32(amo.data()+amgs+4*size_t(k))) : fin; };
  for (uint32_t k=1;k<namg && k<64;++k) {
    const size_t e=k+1<namg ? at(k+1) : fin;
    if (e<32 || e>amo.size() || at(k)+64>e) continue;
    const auto* s=reinterpret_cast<const char*>(amo.data()+e-32);
    int id; std::string n;
    const std::string cola(s,std::find(s,s+32,' '));
    if (!ParseL(cola,id,n)) {
      // OPUS-B1-08: #AMG k sin Lnn = modelo completo alternativo (1925 BBIWA, 1933 EF_DASH: 2 #AMG con los mismos huesos). El
      // selector 0x38 de un nodo con valor k dibuja las partes de ese hueso del #AMG k (FUN_0014e9d0: lista de #AMG por valor).
      if (!NodosB1() || U32(amo.data()+at(k)+0x10)!=uint32_t(d.huesos_ps2.size())) continue;
      ps2::Malla alt;
      if (!ps2::LeerAmo(amo,int(k),alt,nullptr,true,false,0,true)) continue;
      for (size_t nd=0;nd<d.nodos.size();++nd) {
        if (!d.nodos[nd].simple) continue;
        const size_t a0=sk.crudo.tris.size();
        for (const auto& tr:alt.tris) if (tr.hueso[0]==d.nodos[nd].hueso) sk.crudo.tris.push_back(tr);
        if (sk.crudo.tris.size()>a0) d.var.push_back({int(nd),int(k),a0,sk.crudo.tris.size()});
      }
      continue;
    }
    const auto it=std::find_if(d.nodos.begin(),d.nodos.end(),[&](const auto& x){return x.nombre==n;});
    if (it==d.nodos.end()) continue;
    ps2::Malla alt;
    if (!ps2::LeerAmo(amo,int(k),alt,nullptr,true,false,0,true)) continue;
    const auto& wb=w[size_t(it->hueso)];
    const size_t a=sk.crudo.tris.size();
    for (auto tr:alt.tris) {
      for (int j=0;j<3;++j) { tr.p[j]=wb.por(tr.p[j]); tr.n[j]=wb.gira(tr.n[j]); tr.hueso[j]=uint8_t(it->hueso); }
      tr.b1_centro=wb.por(tr.b1_centro);
      sk.crudo.tris.push_back(tr);
    }
    d.var.push_back({int(it-d.nodos.begin()),id,a,sk.crudo.tris.size()});
  }
}
// Quita de la malla posada las partes L00 de los nodos con variante elegida y las variantes no elegidas.
void FiltrarVariantes(const MallaActor& m, const std::map<std::string,int>& sel, const ps2::Malla& in, ps2::Malla& out) {
  std::vector<int> v(m.nodos.size(),0);
  std::vector<bool> con(m.nodos.size(),false);
  for (size_t n=0;n<v.size();++n) if (const auto it=sel.find(m.nodos[n].nombre); it!=sel.end()) v[n]=it->second;
  for (const auto& x:m.var) if (x.id==v[size_t(x.nodo)]) con[size_t(x.nodo)]=true;
  out.tris.clear();
  size_t vi=0;
  for (size_t i=0;i<in.tris.size();++i) {
    const auto& tr=in.tris[i];
    if (i<m.base_n) {
      bool oculto=false;
      // FUN_0014e9d0: valor < 0 o sin #AMG para ese valor -> el nodo no emite malla (1925c8: GROUND = 1, suelo oculto)
      for (size_t n=0;n<v.size();++n) if ((con[n] || (m.nodos[n].simple && v[n]!=0)) && tr.hueso[0]==m.nodos[n].hueso) oculto=true;
      if (!oculto) out.tris.push_back(tr);
      continue;
    }
    while (vi<m.var.size() && m.var[vi].b<=i) ++vi;
    if (vi<m.var.size() && i>=m.var[vi].a && m.var[vi].id==v[size_t(m.var[vi].nodo)]) out.tris.push_back(tr);
  }
}
std::vector<std::string> Nombres(const Bytes& b, size_t n, size_t o) {
  Exigir(n > 0 && n <= 255 && o <= b.size() && n*32 <= b.size()-o,"nombres AMO/AMM");
  std::vector<std::string> out;
  for (size_t i=0;i<n;++i) {
    const auto* s = reinterpret_cast<const char*>(b.data()+o+i*32);
    out.emplace_back(s,std::find(s,s+32,'\0'));
  }
  return out;
}
ps2::Anim LeerClipPS(const Bytes& amm, int id, const std::vector<std::string>& huesos) {
  Exigir(amm.size() >= 32 && !std::memcmp(amm.data(),"#AMM",4),"cabecera AMM");
  const auto nombres=Nombres(amm,U32(amm.data()+24),U32(amm.data()+28));
  auto origen=ps2::LeerAnim(amm,id,nombres.size());
  Exigir(bool(origen),"clip AMM no legible");
  ps2::Anim salida;
  salida.cuadros=origen.cuadros;
  salida.ang.resize(huesos.size()); salida.pos.resize(huesos.size());
  // B1-11 (OPUS-B1R 4/12): tercera pista del #AMM (bandera 0x10) = escala por hueso. Las placas PEFT de 1910 la llevan
  // (PEFT0011_73 hasta x22, PEFT0003 x27: fondo radial de la toma 0, polvo del aterrizaje); sin ella quedan placas pequenas
  // flotando en el cielo. PCSX2 (fabrica/B1R): llenan la pantalla. Detras de dbz3_historia_b1_escala (OFF).
  salida.escala=EscalaB1() && !origen.esc.empty();
  salida.cuaternion=CuaternionB1();
  if (salida.escala) salida.esc.resize(huesos.size());
  for (size_t i=0;i<huesos.size();++i) {
    const auto it=std::find(nombres.begin(),nombres.end(),huesos[i]);
    if (it == nombres.end()) continue;  // sin pareja probada: reposo
    const size_t j=it-nombres.begin();
    salida.ang[i]=origen.ang[j]; salida.pos[i]=origen.pos[j];
    if (salida.escala && j<origen.esc.size()) salida.esc[i]=origen.esc[j];
  }
  return salida;
}
// FUN_00150cc0 casa nombres de nodos de AMO y AMP. FUN_00150dc0
// aplica la ultima clave s16/s16; -1 no emite malla (FUN_0014e9d0).
struct Partes {
  int cuadros=0;
  std::vector<std::vector<std::pair<int,int>>> nodo;
};
Partes LeerPartes(const Bytes& amp, int clip, int cuadros, const std::vector<std::string>& huesos) {
  Exigir(U32(amp,0)==0x504d4123 && clip>=0 && uint32_t(clip)<U32(amp,16),"banco #AMP");
  const size_t fila=size_t(U32(amp,20))+16*size_t(clip), pistas=U32(amp,fila+12), n=U32(amp,24);
  Exigir(U32(amp,fila)==1 && U32(amp,fila+8)==uint32_t(cuadros),"clip #AMP");
  const auto nombres=Nombres(amp,n,U32(amp,28));
  Partes out{cuadros,{}};
  out.nodo.resize(huesos.size());
  size_t leidas=0;
  for (size_t b=0;b<huesos.size();++b) {
    if (huesos[b].empty()) continue;
    const auto it=std::find(nombres.begin(),nombres.end(),huesos[b]);
    if (it==nombres.end()) continue;
    const size_t p=U32(amp,pistas+4*size_t(it-nombres.begin()));
    if (!p) continue;
    const size_t nc=U32(amp,p+8);
    Exigir(nc>0 && nc<=size_t(cuadros),"claves #AMP");
    auto& dest=out.nodo[b];
    for (size_t k=0;k<nc;++k) {
      const int f=S16(amp,p+12+4*k), v=S16(amp,p+14+4*k);
      Exigir(f>=0 && f<cuadros && (dest.empty() || f>dest.back().first) && v>=-1,"selector #AMP");
      dest.emplace_back(f,v);
    }
    ++leidas;
  }
  (void)leidas;  // sin nodos vinculados: todas las partes quedan visibles
  return out;
}
bool ParteVisible(const Partes& p, size_t hueso, float f) {
  const auto& k=p.nodo[hueso];
  if (k.empty()) return true;
  const auto it=std::upper_bound(k.begin(),k.end(),f,[](float v,const auto& a){return v<a.first;});
  return (it==k.begin() ? *it : *std::prev(it)).second>=0;
}
void FiltrarPartes(const Partes& p, float f, const ps2::Malla& m, ps2::Malla& out) {
  std::array<bool,256> visible{};
  for (size_t b=0;b<p.nodo.size();++b) visible[b]=ParteVisible(p,b,f);
  out.tris.clear();
  for (const auto& tr:m.tris) if (visible[tr.hueso[0]]) out.tris.push_back(tr);
}

// HMS3 solo conserva un hueso por vertice. El pelo HD de Raditz comparte
// triangulos entre HEAD y HAIRn: al perder los pesos aparecen estiramientos.
// Conservar su forma HD de reposo en el espacio de la cabeza (solo slot 10).
void PrepararPelo(MallaActor& m, const std::vector<std::string>& nombres) {
  const auto& sk=*m.m.esq;
  const auto it=std::find(nombres.begin(),nombres.end(),"HEAD");
  Exigir(it!=nombres.end() && nombres.size()==sk.padre.size(),"esqueleto Raditz HMS3");
  m.cabeza=int(it-nombres.begin());
  const auto cara=std::find(nombres.begin(),nombres.end(),"L00_FACE");
  if (cara!=nombres.end()) m.cara=int(cara-nombres.begin());
  std::vector<ps2::M34> w(nombres.size());
  for (size_t b=0;b<w.size();++b) {
    const int p=sk.padre[b]; w[b]=p<0 ? sk.local[b] : w[p]*sk.local[b];
  }
  const auto inv=w[m.cabeza].Inversa();
  for (size_t b=0;b<w.size();++b) if (nombres[b].starts_with("HAIR")) {
    int p=sk.padre[b];
    while (p>=0 && p!=m.cabeza) p=sk.padre[p];
    Exigir(p==m.cabeza,"hueso de pelo fuera de HEAD");
    m.pelo.push_back({b,inv*w[b]});
  }
  Exigir(!m.pelo.empty(),"pelo Raditz HMS3 ausente");
  auto idx=[&](std::string_view s) {
    const auto i=std::find(nombres.begin(),nombres.end(),s);
    return i!=nombres.end() ? int(i-nombres.begin()) : -1;
  };
  m.faldon={idx("WAIST"),idx("FWPAT"),idx("LWPAT1"),idx("RWPAT1"),idx("LLEG2"),idx("RLEG2")};
  for (auto& tr:m.m.malla.tris) {
    for (int j=0;j<3;++j) {
      const size_t b=tr.hueso[j];
      if (tr.tex==3 && nombres[b]=="LARMROT" && sk.padre[b]>=0) {
        const auto& l=sk.local[b];
        tr.p[j]=l.por(tr.p[j]); tr.n[j]=l.gira(tr.n[j]);
        tr.hueso[j]=uint8_t(sk.padre[b]);
      } else if (nombres[b].starts_with("HAIR")) {
        const auto rel=inv*w[b];
        tr.p[j]=rel.por(tr.p[j]); tr.n[j]=rel.gira(tr.n[j]);
        tr.hueso[j]=uint8_t(m.cabeza);
      }
    }
  }
}
void FijarPelo(const MallaActor& m,std::vector<ps2::M34>& mundo) {
  for (const auto& [b,local]:m.pelo) mundo[b]=mundo[m.cabeza]*local;
  if (m.faldon[0]<0 || m.faldon[4]<0 || m.faldon[5]<0) return;
  const auto& sk=*m.m.esq;
  const auto inv_w=mundo[m.faldon[0]].Inversa();
  const auto lk=(inv_w*mundo[m.faldon[4]]).por({}), rk=(inv_w*mundo[m.faldon[5]]).por({});
  const float wy=mundo[m.faldon[0]].m[7];
  const float ldy=wy-mundo[m.faldon[4]].m[7], rdy=wy-mundo[m.faldon[5]].m[7];
  auto poner=[&](int b,float reach,float dy) {
    if (b<0) return;
    const float a=std::clamp(std::atan2(dy,std::max(.5f,reach))-.2f,.15f,1.13f);
    const float c=std::cos(a), s=std::sin(a);
    const ps2::M34 rx{{1,0,0,0, 0,c,-s,0, 0,s,c,.75f}};
    const int p=sk.padre[b];
    mundo[b]=(p>=0 ? mundo[p] : ps2::M34{})*(sk.local[b]*rx);
  };
  poner(m.faldon[1],std::max(lk.z,rk.z),rk.z>lk.z ? rdy : ldy);
  poner(m.faldon[2],lk.x,ldy);
  poner(m.faldon[3],-rk.x,rdy);
}

struct Actor {
  std::shared_ptr<MallaActor> modelo;
  const Clip* clip = nullptr;
  double inicio = 0;
  bool dibujo = false, dibujo_b = false;
  const Partes* partes = nullptr;
  double inicio_partes = 0;
  std::map<std::string,int> sel;   // 0x38: valor de cada nodo
  float sombra_r=0; bool sombra_on=false;   // 0x3c/0x3e: disco de sombra (radio del objeto procedural, encendido)
  float sombra_y=0, sombra_alfa=.5f;
  int vueltas = 1;   // 1: una vez; >1 o -1 (infinitas): el clip se repite
  int hilo_dib = -1;  // hilo SPX que lo dibuja (orden de dibujo frente a las capas de color)
  float Cuadro(double u) const {
    if (!clip) return 0.f;
    const double n=clip->cuadros, x=std::max(0.,u-inicio);
    if (vueltas==1) return float(std::min(x,n-1));
    if (vueltas>1 && x>=n*vueltas) return float(n-1);
    return float(std::fmod(x,n));
  }
};
enum Tipo { Dibujo, DibujoB, Anim, Liberar, SubImagen, SubVisible, SubPos, Voz, Corte,
            Luz, Ambiente, Niebla, NieblaRGB, NieblaDensidad, NieblaDistancia, AnimPartes, Velo, FundidoVelo, CambioModelo, SelectorNodo, SombraObj, SombraDib, DesplUV,
            CapaColor, CapaVisible, CapaFundido, SombraAlfa };
struct Evento { double t; Tipo tipo; int slot = 0, v = 0; const Clip* clip = nullptr; ImVec2 xy{}; Punto rgb{}; const Partes* partes = nullptr; std::shared_ptr<MallaActor> modelo; std::string nodo; int hilo = -1; };

struct Player {
#ifdef DBZ3_B1_CVARS
  PerfilB1 perfil;
#define B1_MEDIR(fase) perfil.Paso(PerfilB1::fase)
#else
#define B1_MEDIR(fase) ((void)0)
#endif
  std::vector<Toma> tomas;
  std::array<Actor,32> actores;
  int escena = 1910;
  const char* tic_cursor=std::getenv("DBZ3_TEST_CINE_B1_TICS");
  int ultimo_tic_prueba=-1;
  std::map<std::pair<int,int>,std::shared_ptr<MallaActor>> versiones;   // modelo+textura de cada ranura segun el momento (carga_modelo/carga_textura)
  std::map<std::tuple<int,int,int>, Clip> clips;
  std::vector<Evento> eventos;
  std::vector<int16_t> pcm;
  std::array<std::vector<LuzClip>,2> luces;
  std::array<int,2> luz_actual{-1,-1};
  std::array<double,2> inicio_luz{};
  std::map<std::tuple<int,int,int>,Partes> partes;
  ps2::Escena::Entorno entorno;
  ps2::Malla filtrada, variantes;
  size_t idx = 0, toma = 0;
  bool subtitular = false;
  // 0xa1 (FUN_0015d8c0 -> FUN_0013d230): velo RGBA a pantalla completa, UN cuadro; el guion lo reenvia cada cuadro (1,2 u).
  // 0xa5 (FUN_0015d910/0015d980): velo que se apaga en n cuadros con alfa (k/(k+1))^3, k = n-1..0.
  Punto velo_rgb{}, fundido_rgb{};
  float velo_a = 0;
  double velo_desde = 0, velo_hasta = -1, fundido_t = -1;
  int fundido_n = 0;
  // OPUS-B1-08: fundido_entrada (SPX 0xd7 -> FUN_001ea810: capa negra 1 con FUN_001530a0; cada cuadro FUN_001eab10 le
  // resta delta, encima de todo, subtitulos incluidos). En 1993c0 (u 72) el subtitulo sale a 135/227 = 0,6 = 0,01 x 60.
  double entrada_t = -1; float entrada_delta = 0;
  // OPUS-B1-08: la imagen PAL va un tic por detras del estado del EE (la pantalla muestra el buffer del cuadro anterior):
  // en los 91 estados PCSX2 casar el estado en t - 1,2 sube el juez de 69/10/12 a 76/9/6 con el resto de ajustes.
  double Visto(double u) const { return RetardoPalB1() ? std::max(0., u-1.2) : u; }
  float NegroEntrada(double u) const {
    if (!FundidoEntradaB1() || entrada_t < 0 || !(entrada_delta > 0)) return 0.f;
    return std::clamp(1.f - entrada_delta*float(std::floor((u-entrada_t)/1.2+1e-6)), 0.f, 1.f);
  }
  // OPUS-B1-08: sprites >= 1 del guion = capas de color a pantalla completa (640x448 en 0,0 en las 38 escenas): fundidos a negro
  // o destellos blancos entre tomas. 0x47 (FUN_00158950 -> FUN_00158a30): en cada tic, empezando en el del evento, el color se
  // acerca 1/R de lo que le falta y R -= 1,2 (R = cuadros). Van sobre el 3D y bajo el subtitulo (1910c3: subtitulo a 227).
  // El hilo que la enciende la pinta con su gancho (0x40 pone FUN_00157d90 en el hilo): los hilos se pintan en orden, asi que
  // una capa de un hilo anterior a todos los actores dibujados queda de fondo (1954: blanco opaco del hilo 7 bajo el 3D).
  struct Capa { bool visible=false; std::array<float,4> c{}, c0{}, meta{}; double t0=-1; float r0=0; int hilo=-1; };
  std::array<Capa,8> capas{};
  static std::array<float,4> ColorCapa(const Capa& k, double u) {
    if (k.t0<0 || u<k.t0) return k.t0<0 ? k.c : k.c0;
    auto c=k.c0; float r=k.r0;
    for (int i=0, n=int(std::floor((u-k.t0)/1.2+1e-6)); i<=n && r>0.f; ++i, r-=1.2f) {
      const float f=std::min(1.f,1.f/r);
      for (int j=0;j<4;++j) c[j]=c[j]*(1-f)+k.meta[j]*f;
    }
    return c;
  }
  double desp_t = -1; float desp_du = 0, desp_dv = 0; int desp_n = 0;   // desplazamiento_uv (b1.c FUN_0015ee80/FUN_0015ef10)
  // 1b2ff0 ejecuta el gancho +0x3c antes de la continuacion de cada tarea.
  // En 1985c32 conviven cuatro cursores distintos (RAM +0x70/+0x74).
  bool reloj_ee=false;
  std::map<int,const Evento*> cursores_uv;
  int subtitulo = -1;
  ImVec2 pos_sub{};
  double fin = 0, salida = 0, fade = 0;
  raster::Superficie dibujo;
  ps2::Tex cuadro_3d;
  Imagen cuadro_cpu;
  double ultimo_cuadro=-1;
  // TRG1-F2-PANO: ancho pedido del buffer 3D (640 = PAL; el juego lo sube segun la ventana, ver Pintar). Solo se ensancha el
  // campo horizontal (mismo foco por pixel = misma FOV vertical); un corte con huecos de escenario en los bordes vuelve a 640 + pilares.
  int ancho=640, ancho_visto=640;
  std::vector<uint8_t> tomas_pilar;   // por toma: 1 = vuelve a 640 con pilares (se registra una vez)
  std::vector<Imagen> subs;
  std::vector<ps2::Tex> subs_tex;
  ps2::Malla posa;
  std::vector<ps2::M34> mundo;
  std::chrono::steady_clock::time_point t0{};
  double reloj = 0;
  bool preparado = false;
#if REX_PLATFORM_WIN32
  HWAVEOUT dispositivo = nullptr;
  WAVEHDR cab{};
  bool en_pausa = false;
#endif

  ~Player() {
#if REX_PLATFORM_WIN32
    if (dispositivo) {
      waveOutReset(dispositivo);
      if (cab.dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(dispositivo,&cab,sizeof(cab));
      waveOutClose(dispositivo);
    }
#endif
  }

  bool Preparar(float volumen) {
    subs_tex.reserve(subs.size());
    for (const auto& im:subs) {
      auto tx=ps2::Crear(im,false);
      if (!tx) return false;
      subs_tex.push_back(std::move(tx));
    }
    subs.clear();
    cuadro_cpu.w=raster::W; cuadro_cpu.h=raster::H;
#if REX_PLATFORM_WIN32
    WAVEFORMATEX fmt{};
    fmt.wFormatTag=WAVE_FORMAT_PCM; fmt.nChannels=1; fmt.wBitsPerSample=16;
    fmt.nSamplesPerSec=DWORD(kHz); fmt.nBlockAlign=2; fmt.nAvgBytesPerSec=2*DWORD(kHz);
    for (auto& s : pcm) s = int16_t(std::clamp(float(s)*volumen, -32768.f, 32767.f));
    if (waveOutOpen(&dispositivo,WAVE_MAPPER,&fmt,0,0,CALLBACK_NULL) == MMSYSERR_NOERROR) {
      cab.lpData=reinterpret_cast<LPSTR>(pcm.data()); cab.dwBufferLength=DWORD(pcm.size()*2);
      if (waveOutPrepareHeader(dispositivo,&cab,sizeof(cab)) != MMSYSERR_NOERROR ||
          waveOutWrite(dispositivo,&cab,sizeof(cab)) != MMSYSERR_NOERROR) return false;
    } else { dispositivo=nullptr; return false; }
#else
    (void)volumen;
    return false;
#endif
    t0=std::chrono::steady_clock::now();
    return preparado=true;
  }

  void Pausa(bool si) {
#if REX_PLATFORM_WIN32
    if (dispositivo && si != en_pausa) {
      if (si) waveOutPause(dispositivo);
      else { waveOutRestart(dispositivo); t0=std::chrono::steady_clock::now(); }
      en_pausa = si;
    }
#else
    (void)si;
#endif
  }

  double Reloj() {
#if REX_PLATFORM_WIN32
    // Falla abierto si un driver deja de avanzar sin devolver WHDR_DONE.
    if (!en_pausa && std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count() > salida/kRate+5)
      return salida;
    MMTIME pos{}; pos.wType=TIME_SAMPLES;
    if (cab.dwFlags & WHDR_DONE) return salida;
    if (waveOutGetPosition(dispositivo,&pos,sizeof(pos)) != MMSYSERR_NOERROR) return salida;
    if (pos.wType == TIME_SAMPLES)
      reloj = std::max(reloj,double(pos.u.sample)*kRate/kHz);
    else if (pos.wType == TIME_BYTES)
      reloj = std::max(reloj,double(pos.u.cb)*kRate/(kHz*2));
    else if (pos.wType == TIME_MS)
      reloj = std::max(reloj,double(pos.u.ms)*kRate/1000.);
    else return salida;  // dispositivo perdido: continuar al titulo
#endif
    return reloj;
  }

  void Avanzar(double u) {
    if (idx==0) capas={};
    while (idx < eventos.size() && eventos[idx].t <= std::min(u,fin)) {
      const auto& e = eventos[idx++];
      auto& a = actores[e.slot];
      switch (e.tipo) {
        case Dibujo: a.dibujo = e.v != 0; if (e.v) a.hilo_dib = e.hilo; break;
        case DibujoB: a.dibujo_b = e.v != 0; break;
        case Anim: a.clip = e.clip; a.inicio = e.t - e.xy.x; a.vueltas = e.v; break;
        case Liberar: a.dibujo = a.dibujo_b = false; a.clip = nullptr; a.partes = nullptr; break;
        case SubImagen: subtitulo = e.v; break;
        case SubVisible: subtitular = e.v != 0; break;
        case SubPos: pos_sub = e.xy; if (PantallaPalB1()) { pos_sub.x+=kDespPal[0]; pos_sub.y+=kDespPal[1]; } break;
        case Voz:
          REXLOG_INFO("dbz3 B1 1910: voz {} cuadro {:.2f} reloj {:.2f} termina {:.2f}",e.v,e.t,u,e.rgb[0]);
          break;
        case Corte:
          toma=size_t(e.v);
          REXLOG_INFO("dbz3 B1 1910: camara {} cuadro {:.2f} reloj {:.2f}",e.v,e.t,u);
          break;
        case Luz: luz_actual[e.slot]=e.v; inicio_luz[e.slot]=e.t; break;
        case Ambiente: entorno.ambiente=e.rgb; break;
        case Niebla: entorno.niebla=e.v!=0; break;
        // OPUS-B1-08B: b1.c FUN_00159ef0 (builtin 113) empaqueta FOGCOL = p[0]<<16 | p[1]<<8 | p[2]: el GS lee FCR = p[2], FCB = p[0]
        // (volcado GS de 1929c8: FOGCOL 130,68,51 con rgb 0.2,0.27,0.51). Sin el cambio la niebla salia azul en vez de ocre/malva.
        case NieblaRGB: entorno.color=NieblaBgrB1()?decltype(e.rgb){e.rgb[2],e.rgb[1],e.rgb[0]}:e.rgb; break;
        case NieblaDensidad: entorno.densidad={e.xy.x,e.xy.y}; break;
        case NieblaDistancia: entorno.distancia={e.xy.x,e.xy.y}; break;
        case AnimPartes: a.partes=e.partes; a.inicio_partes=e.t; break;
        case CambioModelo: a.modelo=e.modelo; a.clip=nullptr; a.partes=nullptr; break;
        case SelectorNodo: a.sel[e.nodo]=e.v; break;
        case SombraObj: a.sombra_r=e.xy.x; a.sombra_y=e.xy.y; a.sombra_alfa=.5f; break;
        case SombraAlfa: a.sombra_alfa=e.xy.x; break;
        case SombraDib: a.sombra_on=e.v!=0; break;
        case Velo: velo_rgb=e.rgb; velo_a=e.xy.x; velo_desde=e.t; velo_hasta=e.t+1.2; break;
        case DesplUV:
          desp_t=e.t; desp_du=e.xy.x; desp_dv=e.xy.y; desp_n=e.v;
          if (reloj_ee && e.hilo>=0) cursores_uv[e.hilo]=&e;
          break;
        case FundidoVelo: fundido_t=e.t; fundido_n=e.v; fundido_rgb=e.rgb; break;
        case CapaVisible: capas[size_t(e.slot)].visible=e.v!=0; capas[size_t(e.slot)].hilo=e.hilo; break;
        case CapaColor: { auto& k=capas[size_t(e.slot)]; k.c={e.rgb[0],e.rgb[1],e.rgb[2],e.xy.x}; k.t0=-1; break; }
        case CapaFundido: {
          auto& k=capas[size_t(e.slot)];
          k.c0=k.c=ColorCapa(k,e.t-1.2); k.meta={e.rgb[0],e.rgb[1],e.rgb[2],e.xy.x}; k.t0=e.t; k.r0=float(e.v);
          break;
        }
      }
    }
    for (size_t i=0;i<luces.size();++i) if (luz_actual[i]>=0) {
      const auto& l=luces[i][luz_actual[i]];
      const float f=float(std::clamp(u-inicio_luz[i],0.,double(l.cuadros-1)));
      entorno.dir[i]=Muestra(l.dir,f);
      entorno.luz[i]=Muestra(l.rgb,f);
    }
  }

  void PosarHD(const Actor& a,double u) {
    const auto& m=*a.modelo;
    const float f=a.Cuadro(u);
    const auto& sk = *m.m.esq;
    const auto* local = a.clip ? a.clip->hd.data()+size_t(f)*sk.padre.size() : sk.local.data();
    mundo.resize(sk.padre.size());
    for (size_t b=0;b<mundo.size();++b) {
      const int p = sk.padre[b];
      mundo[b] = p >= 0 ? mundo[p]*local[b] : local[b];
    }
    FijarPelo(m,mundo);
    posa = m.m.malla;
    const bool caida_pelo = m.cabeza >= 0 && m.faldon[0] >= 0;
    const ps2::V3 piv_l{0.f,-.7f,-.7f};
    const ps2::V3 piv_w = caida_pelo ? mundo[m.cabeza].por(piv_l) : ps2::V3{};
    for (auto& tr : posa.tris) for (int j=0;j<3;++j) {
      const auto& w = mundo[tr.hueso[j]];
      if (caida_pelo && tr.tex == 5 && tr.hueso[j] == m.cabeza && tr.p[j].y < piv_l.y) {
        const ps2::V3 d{tr.p[j].x-piv_l.x, tr.p[j].y-piv_l.y, tr.p[j].z-piv_l.z};
        const auto vh = w.gira(d);
        const float lift = std::max(0.f, vh.y - d.y*.88f);
        const float k = std::clamp(-d.y*.09f, 0.f, .75f);
        ps2::V3 v{vh.x, vh.y - lift*k, vh.z};
        const float l2 = d.x*d.x+d.y*d.y+d.z*d.z, lv2 = v.x*v.x+v.y*v.y+v.z*v.z;
        if (lv2 > 1e-6f) { const float s = std::sqrt(l2/lv2); v.x*=s; v.y*=s; v.z*=s; }
        tr.p[j] = {piv_w.x+v.x, piv_w.y+v.y, piv_w.z+v.z};
        tr.n[j] = w.gira(tr.n[j]);
      } else {
        tr.p[j] = w.por(tr.p[j]); tr.n[j] = w.gira(tr.n[j]);
      }
    }
  }

  void Velar(const Punto& c,float a) {
    if (!(a>0.f)) return;
    a=std::min(a,1.f);
    if (dibujo.rapido) {
      // Solo hay 256 entradas por canal. Mantener el mismo lround, incluso en los destellos.
      uint32_t tabla[3][256];
      for (int ch=0;ch<3;++ch) for (int d=0;d<256;++d)
        tabla[ch][d]=uint32_t(std::clamp(std::lround(c[ch]*255.f*a+float(d)*(1.f-a)),0l,255l))<<(8*ch);
      for (auto& px:dibujo.rgba)
        px=(px&0xff000000u)|tabla[0][px&255]|tabla[1][px>>8&255]|tabla[2][px>>16&255];
      return;
    }
    for (auto& px:dibujo.rgba) {
      uint32_t o=px&0xff000000u;
      for (int ch=0;ch<3;++ch) {
        const float d=float(px>>(8*ch)&255);
        o|=uint32_t(std::clamp(std::lround(c[ch]*255.f*a+d*(1.f-a)),0l,255l))<<(8*ch);
      }
      px=o;
    }
  }
  void AplicarVelos(double u) {
    if (u>=velo_desde && u<velo_hasta) Velar(velo_rgb,velo_a);
    if (fundido_n>0 && u>=fundido_t) {
      const int k=fundido_n-1-int(std::floor((u-fundido_t)/1.2));
      if (k>=0) { const float q=float(k)/float(k+1); Velar(fundido_rgb,q*q*q); }
    }
  }

  // 0x3c/0x3d/0x3e (b1.c FUN_00156e40 + FUN_00140690): volumen de estencil en forma de cono (radio R en el hueso WAIST,
  // punta 100 por debajo) que oscurece lo que cae dentro; medido en PCSX2 (28/11): disco translucido en el suelo bajo el
  // actor, de ~0,5 x R de radio, sin oscurecer el cuerpo, fondo x0,70. ponytail: centro = media xz de la malla, suelo = su y minima.
  struct SombraPos { float cx, cz, y, r, altura=0; int ad=0; };
  template<class V> void AnotarSombra(const Actor& a,const ps2::Malla& m,V& out) {
    const char* on=std::getenv("DBZ3_B1_SOMBRA");   // APAGADA salvo DBZ3_B1_SOMBRA=1: la derivacion del codigo aun no explica la captura (TRASPASO B1TR-7, B1R)
    if (!(on && *on=='1') || !(a.sombra_r>0.f) || m.tris.empty() || SinRefJuez()) return;
    double sx=0,sz=0; size_t n=0; float y=1e9f;
    for (const auto& tr:m.tris) for (int j=0;j<3;++j) { sx+=tr.p[j].x; sz+=tr.p[j].z; ++n; y=std::min(y,tr.p[j].y); }
    out.push_back({float(sx/n),float(sz/n),y,a.sombra_r*.5f});
  }
  template<class V> void PintarSombras(const ps2::Camara& c,const V& sombras) {
    const float fy=c.Foco(), fx=fy*c.foco_x/c.foco_y;
    size_t con_z=0, oscuros=0;   // OPUS-B1R: diagnostico B1-09 (una linea por toma)
    for (int py=0;py<raster::H;++py) for (int px=0;px<dibujo.W;++px) {
      const size_t off=size_t(py)*dibujo.W+px;
      const float inv=dibujo.profundidad[off];
      if (!(inv>0.f)) continue;
      ++con_z;
      const float d=1.f/inv;
      const float v[3]={(px+.5f-dibujo.W*.5f)*d/fx-c.m[12],(raster::H*.5f-py-.5f)*d/fy-c.m[13],-d-c.m[14]};
      const float x=c.m[0]*v[0]+c.m[1]*v[1]+c.m[2]*v[2], y=c.m[4]*v[0]+c.m[5]*v[1]+c.m[6]*v[2], z=c.m[8]*v[0]+c.m[9]*v[1]+c.m[10]*v[2];
      for (const auto& s:sombras) {
        uint32_t o=dibujo.rgba[off]&0xff000000u;
        if (s.altura<0) {
          // 140690 forma 1: radio R en el anclaje, cero en la punta. 156e40
          // deja Ad=int(opacidad*128); 140c00 mezcla negro con ALPHA=0x11.
          const float h=(y-s.y)/s.altura;
          if (dibujo.cubierto[off]!=1 || h<0 || h>1) continue;
          const float dx=x-s.cx,dz=z-s.cz,r=s.r*(1-h);
          if (dx*dx+dz*dz>r*r) continue;
          for (int ch=0;ch<3;++ch) o|=(((dibujo.rgba[off]>>(8*ch)&255)*s.ad)>>7)<<(8*ch);
        } else {
          if (y>s.y+.4f || std::hypot(x-s.cx,z-s.cz)>s.r) continue;
          for (int ch=0;ch<3;++ch) o|=uint32_t(float(dibujo.rgba[off]>>(8*ch)&255)*.70f+.5f)<<(8*ch);
        }
        dibujo.rgba[off]=o;
        ++oscuros;
        break;
      }
    }
    if (toma!=sombra_log_toma) {
      sombra_log_toma=toma;
      REXLOG_INFO("dbz3 B1 {}: sombra toma {} discos {} (r {:.2f} y {:.2f}) px con z {} oscurecidos {}",escena,toma,sombras.size(),
                  sombras[0].r,sombras[0].y,con_z,oscuros);
    }
  }
  int sombra_log_toma=-1;

  bool Render3D(double u) {
    auto cam=Camara(tomas[toma],u,{320,224},{320,224});
    if (u<tomas.front().t || !cam.ok) return false;
    // Keep the authored #AMC eye/target/roll. A tighter B1 lens can cut the
    // larger HD face; derive the minimum wider lens from the posed face.
    if (escena==1910 && (toma==8 || toma==11) && actores[10].dibujo && actores[10].modelo && actores[10].modelo->hd) {
      const auto& a=actores[10];
      PosarHD(a,u);
      float tangente=std::tan(cam.fov*.5f);
      for (const auto& tr:posa.tris) {
        if (tr.tex==5) continue; // hair material, not the face
        for (int i=0;i<3;++i) if (tr.hueso[i]==a.modelo->cabeza || tr.hueso[i]==a.modelo->cara) {
          const auto& p=tr.p[i];
          const float d=raster::Prof(cam,p);
          if (d<=raster::Cerca) continue;
          const float y=cam.m[1]*p.x+cam.m[5]*p.y+cam.m[9]*p.z+cam.m[13];
          tangente=std::max(tangente,std::abs(y)/d);
        }
      }
      cam.fov=std::min(3.054326f,2.f*std::atan(tangente));
    }
      const bool pano=ancho>raster::W && !(size_t(toma)<tomas_pilar.size() && tomas_pilar[size_t(toma)]);
      dibujo.Empezar(pano?ancho:raster::W);
      dibujo.desp_u=dibujo.desp_v=0.f;
      dibujo.bilineal=BilinealB1();
      if (!reloj_ee && desp_t>=0 && desp_n>0 && !SinRefJuez()) {
        const int n=std::min(desp_n,int(std::floor((u-desp_t)/1.2))+1);
        auto fr=[](float x){ return x-std::floor(x); };
        dibujo.desp_u=fr(n*desp_du); dibujo.desp_v=fr(n*desp_dv);
      }
      auto e = entorno;
      std::vector<SombraPos> sombras;
      for (size_t slot=0;slot<actores.size();++slot) {
        const auto& a=actores[slot];
        if ((!a.dibujo && !a.dibujo_b) || !a.modelo) continue;
        if (reloj_ee && !SinRefJuez()) {
          dibujo.desp_u=dibujo.desp_v=0.f;
          // El gancho ya avanza una vez al instalarse (15ee80). Solo
          // los hilos anteriores al dibujo han actualizado las UV del tic.
          auto it=cursores_uv.upper_bound(a.hilo_dib);
          while (it!=cursores_uv.begin()) {
            const auto& cursor=*(--it)->second;
            const int paso=int(std::floor((u-cursor.t)/1.2+1e-6))+1;
            if (paso<1 || paso>cursor.v) continue;
            const float du=paso*cursor.xy.x, dv=paso*cursor.xy.y;
            dibujo.desp_u=du-std::floor(du); dibujo.desp_v=dv-std::floor(dv);
            break;
          }
        }
        static const std::string ocultar=[]{ const char* v=std::getenv("DBZ3_B1_OCULTAR"); return v?","+std::string(v)+",":std::string(); }();   // diagnostico: ranuras sin dibujar ("15,16")
        if (!ocultar.empty() && ocultar.find(","+std::to_string(slot)+",")!=std::string::npos) continue;
        e.fondo=a.modelo->cielo || (escena==1910 && slot==4);  // SKY00; no dejar que el promedio de sus triangulos tape los actores
        e.sin_luz=e.fondo;
        const auto& m = *a.modelo;
        const float f = a.Cuadro(std::min(u,fin));
        if (m.hd) {
          PosarHD(a,u);
          dibujo.Poner(cam,posa,m.m.tex,e,true);
          if (a.sombra_on) AnotarSombra(a,posa,sombras);
        } else {
          const auto& sk = *m.m.esq;
          // 156e40 -> 149e80 usa la traslacion +0x50 del hueso indicado
          // por modelo+0x40c. En 1910/10 el indice es 1 en los tres estados PAL.
          const bool emisor=escena==1910 && slot==10 && SombraPalB1() && a.sombra_on &&
                            a.sombra_r>0 && a.sombra_y<0 && a.clip && sk.padre.size()>1;
          if (emisor) {
            const auto locales=ps2::Locales(sk,a.clip->ps,f/60.f);
            ps2::PosarMatrices(sk,locales,a.clip->ps.relativa,posa);
            const auto ancla=locales[1].por({});
            sombras.push_back({ancla.x,ancla.z,ancla.y,a.sombra_r,a.sombra_y,int(a.sombra_alfa*128)});
          } else if (a.clip) ps2::Posar(sk,a.clip->ps,f/60.f,posa);
          const ps2::Malla* malla=a.clip ? &posa : &sk.crudo;
          if (!m.var.empty() || (!a.sel.empty() && !m.nodos.empty())) { FiltrarVariantes(m,a.sel,*malla,variantes); malla=&variantes; }
          if (static const bool diag=std::getenv("DBZ3_B1_DIAG_LARGOS")!=nullptr; diag) {   // diagnostico B1R: triangulo con una arista enorme (linea negra)
            static std::set<std::pair<size_t,int>> vistos;
            auto largo=[](const ps2::Malla::Tri& tr) { float l=0;
              for (int j=0;j<3;++j) { const auto& p=tr.p[j]; const auto& q=tr.p[(j+1)%3]; l=std::max(l,std::hypot(p.x-q.x,p.y-q.y,p.z-q.z)); }
              return l; };
            std::vector<float> ls; for (const auto& tr:malla->tris) ls.push_back(largo(tr));
            std::nth_element(ls.begin(),ls.begin()+ls.size()/2,ls.end());
            const float tope=ls.empty()?1e9f:30.f*ls[ls.size()/2];
            for (size_t ti=0;ti<malla->tris.size();++ti) {
              const auto& tr=malla->tris[ti];
              const float l=largo(tr);
              if (l>tope && vistos.insert({slot,tr.parte}).second)
                REXLOG_INFO("dbz3 B1 {}: arista {:.0f} ranura {} parte {} tex {} vtype {:08x} huesos {}/{}/{} ({} {} {})",escena,l,slot,tr.parte,tr.tex,tr.b1_flags,
                            tr.hueso[0],tr.hueso[1],tr.hueso[2],m.huesos_ps2.size()>tr.hueso[0]?m.huesos_ps2[tr.hueso[0]]:"?",
                            m.huesos_ps2.size()>tr.hueso[1]?m.huesos_ps2[tr.hueso[1]]:"?",m.huesos_ps2.size()>tr.hueso[2]?m.huesos_ps2[tr.hueso[2]]:"?");
            }
          }
          if (static const bool diag=std::getenv("DBZ3_B1_DIAG_ACTORES")!=nullptr; diag) {   // diagnostico B1-08: centro de cada ranura en ejes de camara
            double sx=0,sy=0,sz=0; size_t n=0;
            for (const auto& tr:malla->tris) for (int j=0;j<3;++j) { const auto& q=tr.p[j];
              sx+=cam.m[0]*q.x+cam.m[4]*q.y+cam.m[8]*q.z+cam.m[12]; sy+=cam.m[1]*q.x+cam.m[5]*q.y+cam.m[9]*q.z+cam.m[13]; sz+=raster::Prof(cam,q); ++n; }
            std::fprintf(stderr,"DIAG %d u %.1f ranura %zu tris %zu clip %d f %.1f centro %.1f %.1f %.1f|",escena,u,slot,malla->tris.size(),
                         a.clip?a.clip->cuadros:-1,f,n?sx/n:0.,n?sy/n:0.,n?sz/n:0.); std::fputc(10,stderr);
          }
          if (a.sombra_on && !emisor) AnotarSombra(a,*malla,sombras);
          if (a.partes) {
            const float reloj_partes=float(std::clamp(u-a.inicio_partes,0.,double(a.partes->cuadros-1)));
            FiltrarPartes(*a.partes,reloj_partes,*malla,filtrada);
            dibujo.Poner(cam,filtrada,m.m.tex,e,false,emisor);
          } else dibujo.Poner(cam,*malla,m.m.tex,e,false,emisor);
        }
      }
    if (CapasB1()) {   // capas de fondo: color sobre el negro inicial antes del 3D
      int primero=1<<30;
      for (const auto& a:actores) if ((a.dibujo||a.dibujo_b) && a.modelo && a.hilo_dib>=0) primero=std::min(primero,a.hilo_dib);
      for (size_t i=capas.size();i-->1;) if (capas[i].visible && capas[i].hilo>=0 && capas[i].hilo<primero) {
        const auto c=ColorCapa(capas[i],u);
        if (c[3]>0.f) Velar({c[0],c[1],c[2]},c[3]);
      }
    }
    B1_MEDIR(Geometria);
    dibujo.Pintar(entorno);
    B1_MEDIR(Raster);
    if (pano && !dibujo.orden.empty()) {   // huecos en las bandas laterales = el original nunca dibujo ahi (el escenario no llega)
      const int lado=(dibujo.W-raster::W)/2;
      size_t huecos=0;
      if (dibujo.rapido) {
        for (int y=0;y<raster::H;++y) {
          const auto* fila=dibujo.cubierto.data()+size_t(y)*dibujo.W;
          huecos+=std::count(fila,fila+lado,0)+std::count(fila+dibujo.W-lado,fila+dibujo.W,0);
        }
      } else {
        for (int y=0;y<raster::H;++y) for (int x=0;x<dibujo.W;++x)
          if ((x<lado || x>=dibujo.W-lado) && !dibujo.cubierto[size_t(y)*dibujo.W+x]) ++huecos;
      }
      if (huecos*200>size_t(2*lado)*raster::H) {   // > 0,5 % de las bandas
        if (tomas_pilar.size()<tomas.size()) tomas_pilar.resize(tomas.size(),0);
        tomas_pilar[size_t(toma)]=1;
        REXLOG_INFO("dbz3 B1 {}: toma {} con huecos en los bordes panoramicos ({} px): pilares en esa toma",escena,toma,huecos);
        B1_MEDIR(Bandas);
        return Render3D(u);
      }
    }
    B1_MEDIR(Bandas);
    if (!sombras.empty()) PintarSombras(cam,sombras);
    B1_MEDIR(Sombras);
    AplicarVelos(u);
    if (CapasB1()) {
     int primero=1<<30;
     for (const auto& a:actores) if ((a.dibujo||a.dibujo_b) && a.modelo && a.hilo_dib>=0) primero=std::min(primero,a.hilo_dib);
     for (size_t i=capas.size();i-->1;) if (capas[i].visible && !(capas[i].hilo>=0 && capas[i].hilo<primero)) {
      const auto c=ColorCapa(capas[i],u);
      if (c[3]>0.f) Velar({c[0],c[1],c[2]},c[3]);
     }
    }
    if (PantallaPalB1()) {   // OPUS-B1-08: posicion de la imagen en la salida PAL (ver kDespPal)
      const int dx=kDespPal[0], dy=kDespPal[1];
      if (dibujo.rapido) {
        // dy=2: origen y destino en filas disjuntas. Avanzar de abajo arriba.
        static_assert(kDespPal[1]>0);
        for (int y=raster::H-1;y>=dy;--y) {
          auto* dst=dibujo.rgba.data()+size_t(y)*dibujo.W;
          std::memcpy(dst+dx,dst-dy*dibujo.W,size_t(dibujo.W-dx)*sizeof(*dst));
          std::fill_n(dst,dx,IM_COL32_BLACK);
        }
        std::fill_n(dibujo.rgba.begin(),dy*dibujo.W,IM_COL32_BLACK);
      } else for (int y=raster::H-1;y>=0;--y) for (int x=dibujo.W-1;x>=0;--x) {
        const int sx=x-dx, sy=y-dy;
        dibujo.rgba[size_t(y)*dibujo.W+x]=sx>=0 && sy>=0 ? dibujo.rgba[size_t(sy)*dibujo.W+sx] : IM_COL32_BLACK;
      }
    }
    B1_MEDIR(Velos);
    return true;
  }

  void Pintar(ImDrawList* fg, double u, ImVec2 pantalla) {
    Avanzar(u);
    B1_MEDIR(Guion);
    fg->AddRectFilled({},pantalla,IM_COL32_BLACK);
    const double f=std::floor(std::min(u,fin));
    if (ancho!=ancho_visto) { ancho_visto=ancho; ultimo_cuadro=-1; }   // la ventana cambio de forma: se redibuja
    if (f!=ultimo_cuadro && Render3D(std::min(u,fin))) {
      cuadro_cpu.w=dibujo.W; cuadro_cpu.h=raster::H;
      cuadro_cpu.rgba.resize(size_t(dibujo.W)*raster::H*4);
      std::memcpy(cuadro_cpu.rgba.data(),dibujo.rgba.data(),cuadro_cpu.rgba.size());
      B1_MEDIR(Copia);
      if (auto tx=ps2::Crear(cuadro_cpu,false)) {
        cuadro_3d=std::move(tx);
        ultimo_cuadro=f;
      }
      B1_MEDIR(Textura);
#undef B1_MEDIR
    }
    // la imagen se escala por la altura (o el ancho si la ventana es mas estrecha); el 2D va aparte y no depende de esto
    const float s=std::min(pantalla.x/float(cuadro_cpu.w),pantalla.y/448.f);
    const ImVec2 c(pantalla.x*.5f,pantalla.y*.5f), h(float(cuadro_cpu.w)*.5f*s,224*s);
    if (cuadro_3d) fg->AddImage(cuadro_3d.id(),{c.x-h.x,c.y-h.y},{c.x+h.x,c.y+h.y});
  }
};
}  // namespace

std::vector<Imagen> CargarSubtitulos(const std::filesystem::path& iso,int idioma,int amb=1909,int hijo=58,int n=8) {
  for (const char* banco:{BancoPal(idioma),BancoPal(1)}) {
    AfsPs2 afs;
    if (!afs.Abrir(iso,banco)) continue;
    const auto amt=HijoAmb(afs.Entrada(amb),hijo);
    if (CuantasAmt(amt)<n) continue;
    std::vector<Imagen> imgs;
    for(int i=0;i<n;++i) imgs.push_back(TexturaAmt(amt,i));
    if (std::all_of(imgs.begin(),imgs.end(),[](const Imagen& im){return bool(im);})) return imgs;
  }
  return {};
}

std::shared_ptr<Player> Cargar(const std::filesystem::path& dir, const std::filesystem::path& iso,int idioma,const char* nombre_toml="escena_1910.toml") {
#if !REX_PLATFORM_WIN32
  (void)dir; (void)iso; (void)idioma;
  return {};
#else
  try {
    const auto datos = Leer(dir,nombre_toml,8 << 20);
    const auto doc = toml::parse(std::string_view(reinterpret_cast<const char*>(datos.data()),datos.size()));
    I(doc,"schema",1,1);
    const int spx=I(doc,"spx",1900,2000), ambn=I(doc,"amb",1900,2000);
    const int amc_amb=int(doc["amc_amb"].value_or(ambn)), amc_hijo=int(doc["amc_hijo"].value_or(55)), sub_amb=int(doc["sub_amb"].value_or(ambn)), sub_hijo=int(doc["sub_hijo"].value_or(58)), sub_n=int(doc["sub_count"].value_or(8));
    std::array<int,2> luz_hijo{56,57}, luz_amb{ambn,ambn};
    if (const auto* lh=doc["luz_hijos"].as_array(); lh && lh->size()==2) for (int i=0;i<2;++i) luz_hijo[i]=int((*lh)[i].value_or(0));
    if (const auto* la=doc["luz_amb"].as_array(); la && la->size()==2) for (int i=0;i<2;++i) luz_amb[i]=int((*la)[i].value_or(ambn));
    I(doc,"units_per_second",60,60);
    const auto size = doc["iso_size"].value_exact<int64_t>();
    Exigir(size && *size > 0 && uint64_t(*size) == std::filesystem::file_size(iso), "copia PAL diferente de la cache");
    auto p = std::make_shared<Player>();
    p->escena=spx;
    p->subs=CargarSubtitulos(iso,idioma,sub_amb,sub_hijo,sub_n);
    Exigir(int(p->subs.size())==sub_n,"subtitulos PAL");
    p->fin = D(doc,"duration_units",1,30000);
    AfsPs2 banco;
    Exigir(banco.Abrir(iso,"DATA_EN.AFS"),"banco de recursos AMB");
    const auto amb=banco.Entrada(ambn);
    const auto amc=HijoAmb(amc_amb==ambn ? amb : banco.Entrada(amc_amb),amc_hijo);
    Exigir(U32(amc,0)==0x434d4123 && U32(amc,16)>=1,"#AMC");
    p->luces[0]=LeerLuz(HijoAmb(luz_amb[0]==ambn ? amb : banco.Entrada(luz_amb[0]),luz_hijo[0]));
    p->luces[1]=LeerLuz(HijoAmb(luz_amb[1]==ambn ? amb : banco.Entrada(luz_amb[1]),luz_hijo[1]));
    // OPUS-B1-08: inicio PAL de cada camara. FUN_00159480 acaba el clip cuando su reloj (+1,2 por tic) pasa de cuadros-1 y el
    // hilo sigue en ese tic: dos camaras seguidas en un hilo sin espera (0x125) estan a 1,2 x (floor((cuadros-1)/1,2)+1),
    // no al plazo de la receta (a veces 1,2 mas). Tras una espera el plazo absoluto vuelve a mandar. Contrastado con el
    // reloj de la camara guardado en los 91 estados PCSX2 (86/87 cortes al tic; fabrica/B1R/INFORME_B1_08_OPUS.md).
    std::vector<double> t_ev;     // tiempo de cada [[eventos]] (receta o reloj PAL de su hilo)
    std::vector<double> t_cam_pal;
    {
      struct E { double t; int hilo; std::string tipo; int largo, vueltas, canal, unidades, pc; };
      std::vector<E> es;
      for (const auto& n : Lista(doc,"eventos",100000)) {
        const auto& t=Tabla(n);
        es.push_back({D(t,"t",0,1e6),int(t["hilo"].value_or(-1)),t["tipo"].value_or(std::string()),int(t["largo"].value_or(0)),
                      int(t["vueltas"].value_or(1)),int(t["canal"].value_or(0)),int(t["unidades"].value_or(-1)),
                      int(t["pc_siguiente"].value_or(-1))});
      }
      t_ev.resize(es.size());
      for (size_t i=0;i<es.size();++i) t_ev[i]=es[i].t;
      // Clips que bloquean su hilo hasta acabar (reloj +1,2 por tic > cuadros-1): camaras (FUN_00159480), luces (FUN_001597b0)
      // y animaciones (FUN_00157330, FUN_001579a0). Lo siguiente del hilo va en ese tic; la receta lo puso al plazo (a veces 1,2 mas).
      auto bloquea=[&](const E& e) {
        if (e.largo<=0 || e.vueltas!=1) return false;
        if (e.tipo=="camara") return CamaraPalB1() || HilosPalB1();
        return HilosPalB1() && (e.tipo=="luz" || e.tipo=="animacion" || e.tipo=="animacion_amp");
      };
      std::map<int,std::vector<size_t>> hilos_ev;
      for (size_t i=0;i<es.size();++i) if (es[i].hilo>=0) hilos_ev[es[i].hilo].push_back(i);
      const bool usar_ee=RelojEeB1() && HilosPalB1();
      p->reloj_ee=usar_ee;
      const RelojSpx reloj_spx(usar_ee ? p->fin : 0.);
      int planificados=0;
      for (auto& [h,idx] : hilos_ev) {
        if (usar_ee && reloj_spx.Planificar(spx,h,es,idx,bloquea,t_ev)) { ++planificados; continue; }
        double desp=0;
        for (size_t k=0;k<idx.size();++k) {
          const auto& e=es[idx[k]];
          if (e.tipo=="voz" || e.tipo=="preparar_stream" || e.tipo=="parar_stream") { desp=0; continue; }   // la voz va por muestras (ADX)
          t_ev[idx[k]]=e.t+desp;
          if (e.tipo=="espera") { desp=0; continue; }
          if (!bloquea(e) || k+1>=idx.size()) continue;
          const auto& sig=es[idx[k+1]];
          const double r=1.2*(std::floor((e.largo-1)/1.2+1e-9)+1), dt=sig.t-e.t;
          if (std::abs(dt-r)<.01 || std::abs(dt-r-1.2)<.01) desp=t_ev[idx[k]]+r-sig.t;
        }
      }
      if (usar_ee) REXLOG_INFO("dbz3 B1 {}: reloj EE {}/{} hilos visuales/total",spx,planificados,hilos_ev.size());
      if (spx==1985 && TicsSpxB1() && !usar_ee) {
        // Aplicar la tabla toda o ninguna; una receta anterior puede carecer de PC SPX.
        std::vector<std::pair<size_t,double>> tics;
        for (const auto& k : kTicsSpx1985) {
          const auto it=std::find_if(es.begin(),es.end(),[&](const E& e) {
            return e.hilo==k.hilo && e.pc==k.pc && std::abs(e.t-k.receta*6./5.)<.01;
          });
          if (it==es.end()) break;
          tics.emplace_back(size_t(it-es.begin()),k.pal*6./5.);
        }
        if (tics.size()==std::size(kTicsSpx1985)) {
          for (const auto& [i,t] : tics) t_ev[i]=t;
        } else REXLOG_WARN("dbz3 B1 {}: la receta no coincide con los tics SPX",spx);
      }
      for (size_t i=0;i<es.size();++i) if (es[i].tipo=="camara" && es[i].canal==0) t_cam_pal.push_back(t_ev[i]);
    }
    for (const auto& n : Lista(doc,"camaras",64,1)) {
      const auto& t = Tabla(n);
      const int clip=I(t,"clip",0,int(U32(amc,16))-1);
      Toma s{D(t,"t",0,p->fin),{}};
      if (p->tomas.size()<t_cam_pal.size()) s.t=std::clamp(t_cam_pal[p->tomas.size()],0.,p->fin);   // = receta si no hay cvar
      s.clip=clip;
      Exigir(p->tomas.empty() || s.t > p->tomas.back().t,"orden de camaras");
      auto& paso = s.paso;
      paso.estilo_b1 = true;
      paso.cuadros = I(t,"frames",1,100000);
      const size_t fila=size_t(U32(amc,20))+16*clip;
      Exigir(U32(amc,fila)&0x10,"FOV #AMC");
      Exigir(U32(amc,fila+8)==uint32_t(paso.cuadros),"duracion #AMC");
      const size_t pistas=U32(amc,fila+12);
      paso.cam_ojo = Claves<4>(amc,U32(amc,pistas),paso.cuadros);
      paso.cam_obj = Claves<4>(amc,U32(amc,pistas+4),paso.cuadros);
      paso.cam_roll = Claves<2>(amc,U32(amc,pistas+8),paso.cuadros);
      paso.cam_fov = Claves<2>(amc,U32(amc,pistas+12),paso.cuadros);
      for (int f=0;f<paso.cuadros;++f) Exigir(Camara(s,s.t+f,{}, {320,224}).ok,"camara degenerada");
      p->tomas.push_back(std::move(s));
    }

    // Las 8 ranuras de personaje HD apuntan a 6 mallas compartidas. Las otras
    // llevan la geometria original (Roshi, escenario y atrezo).
    std::map<int,std::shared_ptr<MallaActor>> modelos_hd;
    for (const auto& n : Lista(doc,"actores",600,1)) {
      const auto& t = Tabla(n);
      const int slot = I(t,"slot",0,31);
      auto& a = p->actores[slot];
      const bool versionado = bool(t["ver"]);
      std::shared_ptr<MallaActor>& dest = versionado ? p->versiones[{slot,I(t,"ver",0,10000)}] : a.modelo;
      Exigir(!dest,"ranura duplicada");
      if (t["hd_bin"]) {
        const int bin = I(t,"hd_bin",1,100000);
        const auto nombre = "sk_"+std::to_string(bin)+".sk";
        Exigir(t["hd_skin"].value_or(std::string()) == nombre,"modelo HD incorrecto");
        auto& m = modelos_hd[bin];
        if (!m) {
          m = std::make_shared<MallaActor>(); m->hd = true;
          std::vector<std::string> nombres;
          Exigir(nave::LeerFigura1910(dir/nombre,m->m,m->rampa,nombres),"HMS3 no legible");
          if (bin==360) {
            PrepararPelo(*m,nombres);   // GEM2: quitado el prestamo de la textura de pelo de Goku (264): Raditz queda gris, el original es negro
          }
        }
        dest = m;
      } else {
        dest = std::make_shared<MallaActor>();
        const auto amo = Leer(dir,t["model"].value_or(std::string()));
        const Bytes amt = t["texture"] ? Leer(dir,t["texture"].value_or(std::string())) : Bytes{};
        auto& m = dest->m;
        ps2::amt_ct32_b1=Ct32B1();   // OPUS-B1-08B
        m=ps2::CargarSuelto(amo,amt,true,true,false,false,true);
        Exigir(m.esq && m.malla && m.esq->crudo && m.esq->padre.size() == m.esq->inv_mundo.size(),"AMO/AMT no legible");
        // Sin textura en el guion: solo se dibuja si ninguna parte la pide (b1.c FUN_00145c60: vtype&0x20 = TME, &4 = UV).
        // Con TME=0 el GS pinta color de vertice x material (WHITEBACK, velos negros PEFT3103 de 1974, nucleos PEFT*_CORE).
        if (amt.empty() && std::any_of(m.esq->crudo.tris.begin(),m.esq->crudo.tris.end(),[](const auto& tr){ return (tr.b1_flags&0x24)!=0; })) {
          dest.reset();
          continue;
        }
        for (size_t b=0;b<m.esq->padre.size();++b)
          Exigir(m.esq->padre[b] >= -1 && m.esq->padre[b] < int(b),"jerarquia AMO");
        dest->huesos_ps2=Nombres(amo,m.esq->padre.size(),U32(amo.data()+36));
        CargarVariantes(amo,*dest);
        dest->cielo=dest->huesos_ps2[0].rfind("SKY",0)==0;
        m.esq->centro = {};  // mantener el origen del guion, no recentrar como los modelos de combate
        // OPUS-B1R: vertices con lista de peso 0 (pelo de Goku -> XGOK_M_DTEETH:0) siguen al padre del hueso de la lista,
        // como los bigotes de Shenron de B2 (mismo motor); antes caian al origen y pintaban una linea negra hasta el.
        m.esq->peso0_al_padre = m.esq->peso0_b1 = true;
        m.esq->eje_cero_b1 = EjeCeroB1();   // OPUS-B1-08B
      }
    }

    std::array<std::shared_ptr<MallaActor>,32> actual;   // modelo vigente de cada ranura mientras se leen los eventos
    for (size_t i=0;i<actual.size();++i) actual[i]=p->actores[i].modelo;
    if (doc["retarget"].is_array()) for (const auto& n : *doc["retarget"].as_array()) {
      const auto& t = Tabla(n);
      const int a = I(t,"actor",0,31), b = I(t,"bank",0,255), c = I(t,"source_clip",0,255);
      I(t,"hd_bin",1,100000);
      Exigir(bool(p->actores[a].modelo),"retarget sin actor");
      const int nf = I(t,"frames",1,100000), nb = I(t,"bones",1,256);
      Exigir(size_t(nb) == p->actores[a].modelo->m.esq->padre.size(),"esqueleto/clip HD");
      auto bytes = Leer(dir,t["matrices"].value_or(std::string()));
      Exigir(bytes.size() == 12+size_t(nf)*nb*48 && !std::memcmp(bytes.data(),"B1M1",4) &&
             U32(bytes.data()+4) == uint32_t(nf) && U32(bytes.data()+8) == uint32_t(nb),"cabecera B1M1");
      auto [it, nuevo] = p->clips.try_emplace({a,b,c});
      Exigir(nuevo,"clip HD duplicado");
      auto& clip = it->second;
      clip.cuadros=nf; clip.hd.resize(size_t(nf)*nb);
      size_t off = 12;
      for (auto& m : clip.hd) for (float& v : m.m) {
        const uint32_t bits=U32(bytes.data()+off); off+=4;
        std::memcpy(&v,&bits,4);
        Exigir(std::isfinite(v),"matriz HD no finita");
      }
    }

    std::map<std::pair<int,int>,std::string> bancos, bancos_amp;
    for (const auto& n : Lista(doc,"clips",2000)) {
      const auto& t = Tabla(n);
      const auto formato=t["kind"].value_or(std::string());
      if (formato != "amm" && formato != "amp") continue;
      (formato=="amm" ? bancos : bancos_amp).emplace(std::make_pair(I(t,"actor",0,31),I(t,"bank",0,255)),t["file"].value_or(std::string()));
    }
    int lineas=0, fin_eventos=0, cortes=0;
    std::vector<Evento> voces;
    struct HiloSpx { double fin=0; int actor=-1, actor_b=-1, capa=-1; bool dib=false, dib_b=false, sub=false; };
    std::map<int,HiloSpx> hilos;
    auto rgb=[](const toml::table& t) {
      Punto out{};
      const auto& a=Lista(t,"rgb",3,3);
      for (int i=0;i<3;++i) {
        const auto v=a[i].value<double>();
        Exigir(v && *v>=0. && *v<=1.,"color SPX"); out[i]=float(*v);
      }
      return out;
    };
    size_t i_ev=0;
    for (const auto& n : Lista(doc,"eventos",100000)) {
      const auto& t = Tabla(n);
      const auto tipo = t["tipo"].value_or(std::string());
      Evento ev{std::clamp(t_ev[i_ev++],0.,p->fin),Dibujo};
      ev.hilo=int(t["hilo"].value_or(-1));
      D(t,"t",0,p->fin);
      auto& h = hilos[int(t["hilo"].value_or(-1))];
      h.fin = std::max(h.fin, ev.t);
      if (tipo == "espera") h.fin = std::max(h.fin, ev.t + double(t["unidades"].value_or(0.0)));
      else if (tipo == "texto_fundido") h.fin = std::max(h.fin, ev.t + double(t["cuadros"].value_or(0.0)));
      if (tipo == "actor_dibujo" || tipo == "actor_dibujo_b" || tipo == "liberar_actor" || tipo == "animacion" || tipo == "animacion_segmento") {
        ev.slot=I(t,"actor",0,31);
        if (!actual[ev.slot]) continue;  // actor sin recurso en este guion: nada que dibujar
        if (tipo == "liberar_actor") ev.tipo=Liberar;
        else if (tipo == "animacion" || tipo == "animacion_segmento") {
          const bool seg=tipo == "animacion_segmento";   // 0x39: cuadros desde..hasta de un clip, a velocidad normal
          ev.tipo=Anim;
          const int b=I(t,"banco",0,255), c=I(t,"clip",0,255), nf=seg ? 1 : I(t,"largo",1,100000);
          ev.v=seg ? 1 : I(t,"vueltas",-1,100000);
          if (seg) ev.xy.x=float(D(t,"desde",0,100000));
          const auto k=std::make_tuple(ev.slot,b,c);
          auto it=p->clips.find(k);
          if (it == p->clips.end() && !actual[ev.slot]->hd) {
            Clip clip;
            const auto d=Leer(dir,bancos.at({ev.slot,b}));
            clip.ps=LeerClipPS(d,c,actual[ev.slot]->huesos_ps2);
            // OPUS-B1-08: la pista de posicion del #AMM se suma a la del reposo del AMO. Los escenarios la traen a 0 en todos
            // los huesos (1919: PBSANB00_GAKE1 en 763,33,80; nubes a 335-442 de altura); sustituyendo caian al origen y
            // tapaban a los actores (1919c7/c8: acantilado delante de Nappa). Medido contra PCSX2 PAL (fabrica/B1R/B1_08).
            if (PosReposoB1()) {
              const auto& loc=actual[ev.slot]->m.esq->local;
              for (size_t i=0;i<clip.ps.pos.size() && i<loc.size();++i)
                for (auto& k:clip.ps.pos[i]) { k[1]+=loc[i].m[3]; k[2]+=loc[i].m[7]; k[3]+=loc[i].m[11]; }
            }
            clip.cuadros=clip.ps.cuadros;
            it=p->clips.emplace(k,std::move(clip)).first;
          }
          Exigir(it != p->clips.end() && (seg || it->second.cuadros == nf),"duracion de clip");
          ev.clip=&it->second;
        } else {
          ev.tipo=tipo == "actor_dibujo" ? Dibujo : DibujoB;
          ev.v=I(t,"activo",0,9)!=0;
        }
      } else if ((tipo == "texto_color" || tipo == "texto_visible" || tipo == "texto_fundido") && I(t,"sprite",0,1000) != 0) {
        ev.slot=I(t,"sprite",1,7);
        if (tipo == "texto_visible") { ev.tipo=CapaVisible; ev.v=I(t,"activo",0,9)!=0; }
        else {
          const auto* a=t["rgba"].as_array();
          Exigir(a && a->size()==4,"rgba de capa");
          for (int k=0;k<3;++k) ev.rgb[size_t(k)]=float((*a)[size_t(k)].value_or(0.));
          ev.xy.x=float((*a)[3].value_or(0.));
          if (tipo == "texto_color") ev.tipo=CapaColor;
          else { ev.tipo=CapaFundido; ev.v=I(t,"cuadros",1,100000); }
        }
      } else if (tipo == "texto_imagen" || tipo == "texto_visible" || tipo == "texto_posicion") {
        if (I(t,"sprite",0,1000) != 0) continue;
        if (tipo == "texto_imagen") {
          ev.tipo=SubImagen; ev.v=I(t,"imagen",0,sub_n-1); ++lineas;
        } else if (tipo == "texto_visible") {
          ev.tipo=SubVisible; ev.v=I(t,"activo",0,9)!=0;
        } else {
          ev.tipo=SubPos; ev.xy={float(D(t,"x",0,640)),float(D(t,"y",0,448))};
        }
      } else if (tipo == "camara") {
        if (I(t,"canal",0,9)!=0) continue;   // camaras secundarias (canal 1-2): solo la 0 es la vista principal
        ev.tipo=Corte; ev.v=cortes;
        Exigir(cortes<int(p->tomas.size()) && p->tomas[cortes].t==ev.t &&
               p->tomas[cortes].paso.cuadros==I(t,"largo",1,100000) && I(t,"clip",0,255)==p->tomas[cortes].clip,"corte SPX/#AMC");
        ++cortes;
      } else if (tipo == "voz") {
        ev.tipo=Voz; ev.v=I(t,"adx_jp",0,5000); ev.slot=I(t,"canal",0,9);
        ev.rgb[0]=float(D(t,"segundos",0,30));
        voces.push_back(ev);
        continue; // insertar usando el indice de muestra real, una vez leido el ADX
      } else if (tipo == "luz") {
        if (I(t,"canal",0,9)>1) continue;
        ev.tipo=Luz; ev.slot=I(t,"canal",0,1); ev.v=I(t,"clip",0,63);
        if (ev.v>=int(p->luces[ev.slot].size()) || p->luces[ev.slot][ev.v].cuadros==0) continue;
      } else if (tipo == "color_global" || tipo == "niebla_color") {
        ev.tipo=tipo == "color_global" ? Ambiente : NieblaRGB; ev.rgb=rgb(t);
      } else if (tipo == "niebla") {
        ev.tipo=Niebla; ev.v=I(t,"activa",0,1);
      } else if (tipo == "niebla_distancia") {
        ev.tipo=NieblaDistancia; ev.xy={float(D(t,"cerca",-1e6,1e9)),float(D(t,"lejos",-1e6,1e9))};
        if (!(ev.xy.x<ev.xy.y)) continue;   // distancias sin sentido: se ignoran
      } else if (tipo == "niebla_densidad") {
        ev.tipo=NieblaDensidad; ev.xy={float(D(t,"a",0,255)),float(D(t,"b",0,255))};
      } else if (tipo == "animacion_amp") {
        ev.tipo=AnimPartes; ev.slot=I(t,"actor",0,31);
        const int b=I(t,"banco",0,255), c=I(t,"clip",0,255), nf=I(t,"largo",1,100000);
        if (!actual[ev.slot] || actual[ev.slot]->hd) continue;
        auto [it,nuevo]=p->partes.try_emplace({ev.slot,b,c});
        if (nuevo) it->second=LeerPartes(Leer(dir,bancos_amp.at({ev.slot,b})),c,nf,actual[ev.slot]->huesos_ps2);
        ev.partes=&it->second;
      } else if (tipo == "modelo_actor") {
        ev.slot=I(t,"actor",0,31);
        const auto it=p->versiones.find({ev.slot,I(t,"ver",0,10000)});
        if (it==p->versiones.end()) continue;   // version sin recurso legible: la ranura queda sin dibujo
        ev.tipo=CambioModelo; ev.modelo=it->second; actual[ev.slot]=it->second;
      } else if (tipo=="actor_opacidad" && spx==1910 && SombraPalB1() && t["actor"].value_or(-1)==10) {
        ev.tipo=SombraAlfa; ev.slot=10; ev.xy.x=float(D(t,"valor",0,1));
      } else if (tipo == "objeto_procedural" || tipo == "actor_dibujo_c") {
        if (!t["actor"]) continue;
        ev.slot=I(t,"actor",0,31);
        if (tipo == "objeto_procedural") {
          const auto* pa=t["parametros"].as_array();
          if (I(t,"forma",0,100)!=1 || !pa || pa->empty()) continue;   // solo el cono (forma 1)
          ev.tipo=SombraObj; ev.xy={float((*pa)[0].value_or(0.)),0.f};
          if (pa->size()>1) ev.xy.y=float((*pa)[1].value_or(0.));
        } else { ev.tipo=SombraDib; ev.v=I(t,"activo",0,9)!=0; }
      } else if (tipo == "selector_nodo") {
        ev.tipo=SelectorNodo; ev.slot=I(t,"actor",0,31); ev.v=I(t,"valor",-1000000,1000000); ev.nodo=t["nodo"].value_or(std::string());
        if (ev.nodo.empty()) continue;
      } else if (tipo == "velo_rgba") {
        const auto* a=t["rgba"].as_array();
        Exigir(a && a->size()==4,"velo rgba");
        ev.tipo=Velo; ev.rgb={float((*a)[0].value_or(0.)),float((*a)[1].value_or(0.)),float((*a)[2].value_or(0.))};
        ev.xy={float((*a)[3].value_or(0.)),0.f};
      } else if (tipo == "desplazamiento_uv") {
        ev.tipo=DesplUV; ev.xy={float(D(t,"du",-100,100)),float(D(t,"dv",-100,100))}; ev.v=I(t,"cuadros",0,100000);
      } else if (tipo == "fundido_velo") {
        ev.tipo=FundidoVelo; ev.v=I(t,"cuadros_pal",1,1000); ev.rgb=rgb(t);
      } else if (tipo == "fundido_entrada") {
        if (int(t["selector"].value_or(0))!=0) { p->entrada_t=ev.t; p->entrada_delta=float(t["delta_f32"].value_or(0.0)); }
        continue;
      } else if (tipo == "fin_escena") {
        Exigir(std::abs(ev.t-p->fin) < 0.01,"fin de escena");
        p->fade=I(t,"fundido",1,120); ++fin_eventos;
        continue;
      } else continue;
      if (ev.tipo == Anim || ev.tipo == AnimPartes) {
        const int v = int(t["vueltas"].value_or(1));
        const int l = int(t["largo"].value_or(0));
        h.fin = v < 0 ? p->fin : std::max(h.fin, ev.t + double(l) * v);
        if (tipo == "animacion_segmento") h.fin = std::max(h.fin, ev.t + D(t,"hasta",0,100000) + 1 - (D(t,"desde",0,100000) - 1.2));   // 0x39 espera lo que dura el tramo
      } else if (ev.tipo == Dibujo) { h.actor = ev.slot; h.dib = ev.v != 0 && I(t,"activo",0,9) != 2; }   // activo 2 (1960, escenario): no se apaga con el hilo
      else if (ev.tipo == DibujoB) { h.actor_b = ev.slot; h.dib_b = ev.v != 0; }
      else if (ev.tipo == Liberar) { h.dib = h.dib_b = false; }
      else if (ev.tipo == SubVisible) { h.sub = ev.v != 0; }
      else if (ev.tipo == CapaVisible) { h.capa = ev.v ? ev.slot : -1; }
      p->eventos.push_back(ev);
    }
    for (auto& [id, h] : hilos) {
      if (id < 0) continue;
      for (const auto& s : p->tomas) if (std::abs(h.fin - s.t) <= 1.0) h.fin = s.t;
      if (h.fin >= p->fin) continue;
      if (h.dib && h.actor >= 0) p->eventos.push_back({h.fin, Dibujo, h.actor, 0});
      if (h.dib_b && h.actor_b >= 0) p->eventos.push_back({h.fin, DibujoB, h.actor_b, 0});
      if (h.sub) p->eventos.push_back({h.fin, SubVisible, 0, 0});
      if (h.capa > 0) { Evento e{h.fin, CapaVisible, h.capa, 0}; e.hilo = id; p->eventos.push_back(e); }   // el gancho muere con el hilo
    }
    // Contadores derivados de los datos (antes fijos a 1910: 8 lineas, 14 cortes, 40 clips, 3 partes, 7 voces).
    Exigir(fin_eventos==1 && cortes==int(p->tomas.size()) &&
           cortes>0,"inventario incompleto");

    // Una sola pista mono: las pausas son muestras cero, no temporizadores.
    // La voz final continua durante el fundido. El dispositivo da el reloj
    // de TODAS las pistas, incluido el primer plano, aun con FPS irregulares.
    AfsPs2 afs;
    Exigir(afs.Abrir(iso,"ADX_JP.AFS"),"banco ADX_JP.AFS");
    size_t ultimo=0, nvoz=0;
    // B1-10 (OPUS-B1R 4/12): ventana de cada voz en el original. Un stream ADX se corta cuando el guion SPX vuelve a usar su
    // canal (0x8a preparar_stream, 0x84 voz, parar_stream; canal -1 = todos) y, al acabar la escena, cuando termina el
    // fundido de la transicion (limpieza_transicion -> parar_stream_todos; 101 cuadros PAL = 121,2 u, como TR1). Antes se
    // mezclaba la voz entera: 6/403 se solapaban con la siguiente y 2/403 seguian tras el fundido. dbz3_historia_b1_voz_ventana (OFF).
    std::vector<std::pair<double,int>> cortes_voz;   // (t, canal)
    if (VentanaVozB1())
      for (const auto& n : Lista(doc,"eventos",100000)) {
        const auto& t=Tabla(n);
        const std::string tipo=t["tipo"].value_or(std::string());
        if (tipo=="voz" || tipo=="preparar_stream" || tipo=="parar_stream")
          cortes_voz.emplace_back(D(t,"t",0,1e6),int(t["canal"].value_or(int64_t(-1))));
      }
    for (const auto& n : Lista(doc,"voces",voces.size(),voces.size())) {
      const auto& t=Tabla(n);
      const int entrada=I(t,"entry",0,5000); I(t,"sample_rate",int(kHz),int(kHz));
      const int count=I(t,"samples",1,int(kHz*30));
      const auto start=size_t(std::llround(D(t,"t",0,p->fin)*kHz/kRate));
      Exigir(std::abs(D(t,"seconds",0,30)*kHz-count) <= kHz/kRate,"reloj ADX");
      auto ev=voces.at(nvoz++);
      Exigir(ev.v==entrada && ev.slot==I(t,"channel",1,2) &&
             std::abs(ev.t-double(start)*kRate/kHz)<=0.5*kRate/kHz+1e-6 &&
             std::abs(ev.rgb[0]*kHz-count)<=kHz/kRate,"voz SPX/ADX");
      ev.t=double(start)*kRate/kHz;
      ev.rgb[0]=float(double(start+count)*kRate/kHz);
      p->eventos.push_back(ev);
      auto samples=LeerVoz1910(afs,entrada,int(kHz),count);
      Exigir(samples.size() == size_t(count),"muestras ADX no coinciden");
      if (VentanaVozB1()) {
        double limite=p->fin+101*1.2;
        const double tv=double(start)*kRate/kHz;
        for (const auto& [tc,cc] : cortes_voz)
          if (tc>tv+1e-6 && (cc==ev.slot || cc==-1)) { limite=std::min(limite,tc); break; }
        const size_t tope=size_t(std::max(0.0,std::floor((limite-tv)*kHz/kRate)));
        if (tope<samples.size()) {
          REXLOG_INFO("dbz3 B1 {}: voz {} cortada en {:.1f} (ventana SPX), {} de {} muestras",spx,entrada,limite,tope,samples.size());
          samples.resize(tope);
        }
      }
      // Las voces de los dos canales pueden solaparse en otras escenas: se mezclan (suma saturada) en una pista.
      if (p->pcm.size()<start+samples.size()) p->pcm.resize(start+samples.size());
      for (size_t k=0;k<samples.size();++k)
        p->pcm[start+k]=int16_t(std::clamp(int(p->pcm[start+k])+int(samples[k]),-32768,32767));
      ultimo=std::max(ultimo,start+samples.size());
    }
    p->pcm.resize(std::max(ultimo,size_t(std::ceil((p->fin+p->fade)*kHz/kRate))));
    p->salida=double(p->pcm.size())*kRate/kHz;
    std::stable_sort(p->eventos.begin(),p->eventos.end(),[](const auto& a,const auto& b){return a.t<b.t;});
    return p;
  } catch (const std::exception& e) {
    REXLOG_WARN("dbz3 historia B1: cache 1910 rechazada: {}",e.what());
    return {};
  }
#endif
}

inline void ExpandirTituloCap1Es(Imagen& im76, const Imagen& im78) {
  if (im76.w != 640 || im76.h != 448 || im78.w != 640 || im78.h != 448) return;
  constexpr int kY0 = 190, kY1 = 250, kH = kY1 - kY0, kW = 640;
  const auto orig76 = im76.rgba;
  std::vector<uint8_t> bg(kH * kW * 3), bad0(kH * kW, 0), bad(kH * kW, 0);
  for (int y = 0; y < kH; ++y) for (int x = 0; x < kW; ++x) {
    const size_t o = (size_t(kY0 + y) * kW + x) * 4, b = (size_t(y) * kW + x) * 3;
    const uint8_t* p = im78.rgba[o + 1] < orig76[o + 1] ? &im78.rgba[o] : &orig76[o];
    bg[b] = p[0]; bg[b + 1] = p[1]; bg[b + 2] = p[2];
    if (int(p[0]) - int(p[1]) < 44 || p[1] > 122) bad0[y * kW + x] = 1;
  }
  for (int y = 0; y < kH; ++y) for (int x = 0; x < kW; ++x) {
    for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
      const int ny = std::clamp(y + dy, 0, kH - 1), nx = std::clamp(x + dx, 0, kW - 1);
      if (bad0[ny * kW + nx]) bad[y * kW + x] = 1;
    }
  }
  std::vector<float> bg_v(bg.begin(), bg.end()), bg_h(bg.begin(), bg.end());
  for (int x = 0; x < kW; ++x) {
    for (int y = 0; y < kH; ++y) if (bad[y * kW + x]) {
      int y0 = y - 1, y1 = y + 1;
      while (y0 >= 0 && bad[y0 * kW + x]) --y0;
      while (y1 < kH && bad[y1 * kW + x]) ++y1;
      if (y0 < 0 && y1 >= kH) continue;
      if (y0 < 0) y0 = y1; else if (y1 >= kH) y1 = y0;
      const float t = y1 == y0 ? 0.f : float(y - y0) / float(y1 - y0);
      for (int c = 0; c < 3; ++c)
        bg_v[(y * kW + x) * 3 + c] = std::lerp(float(bg[(y0 * kW + x) * 3 + c]), float(bg[(y1 * kW + x) * 3 + c]), t);
    }
  }
  for (int y = 0; y < kH; ++y) {
    for (int x = 0; x < kW; ++x) if (bad[y * kW + x]) {
      int x0 = x - 1, x1 = x + 1;
      while (x0 >= 0 && bad[y * kW + x0]) --x0;
      while (x1 < kW && bad[y * kW + x1]) ++x1;
      if (x0 < 0 && x1 >= kW) continue;
      if (x0 < 0) x0 = x1; else if (x1 >= kW) x1 = x0;
      const float t = x1 == x0 ? 0.f : float(x - x0) / float(x1 - x0);
      for (int c = 0; c < 3; ++c)
        bg_h[(y * kW + x) * 3 + c] = std::lerp(float(bg[(y * kW + x0) * 3 + c]), float(bg[(y * kW + x1) * 3 + c]), t);
    }
  }
  for (int y = 0; y < kH; ++y) for (int x = 0; x < kW; ++x) {
    const size_t o = (size_t(kY0 + y) * kW + x) * 4, b = (size_t(y) * kW + x) * 3;
    for (int c = 0; c < 3; ++c) {
      bg[b + c] = uint8_t(std::clamp(int(std::lround(.5f * (bg_v[b + c] + bg_h[b + c]))), 0, 255));
      im76.rgba[o + c] = bg[b + c];
    }
  }
  auto pegar = [&](const std::vector<uint8_t>& src, int sx0, int sx1, int dx0) {
    const int w = sx1 - sx0 + 1;
    for (int y = 0; y < kH; ++y) for (int i = 0; i < w; ++i) {
      const size_t so = (size_t(kY0 + y) * kW + sx0 + i) * 4, sb = (size_t(y) * kW + sx0 + i) * 3;
      const size_t doff = (size_t(kY0 + y) * kW + dx0 + i) * 4, db = (size_t(y) * kW + dx0 + i) * 3;
      const float ag = (float(src[so + 1]) - float(bg[sb + 1])) / std::max(238.f - float(bg[sb + 1]), 1.f);
      const float ab = (float(src[so + 2]) - float(bg[sb + 2])) / std::max(238.f - float(bg[sb + 2]), 1.f);
      float a = std::clamp(.5f * (ag + ab), 0.f, 1.f);
      if (a < .08f) continue;
      for (int c = 0; c < 3; ++c)
        im76.rgba[doff + c] = uint8_t(std::clamp(int(std::lround(float(bg[db + c]) * (1.f - a) + 238.f * a)), 0, 255));
    }
  };
  pegar(orig76, 70, 334, 17);
  pegar(im78.rgba, 142, 316, 17 + 265 + 14);
  pegar(orig76, 436, 574, 17 + 265 + 14 + 175 + 14);
}

inline void ExpandirContentsCap1Es(Imagen& im) {
  if (im.w != 272 || im.h != 224) return;
  const auto orig = im.rgba;
  constexpr int kW = 272, kStripW = 275, kDstW = 270;
  std::vector<uint8_t> strip(32 * kStripW * 4, 0);
  auto copiar = [&](int sy0, int sx0, int sx1, int dx0) {
    const int w = sx1 - sx0 + 1;
    for (int y = 0; y < 32; ++y)
      std::memcpy(&strip[(y * kStripW + dx0) * 4], &orig[((sy0 + y) * kW + sx0) * 4], size_t(w) * 4);
    return dx0 + w;
  };
  int x = copiar(0, 3, 17, 0);
  x = copiar(0, 21, 127, x) + 3;
  x = copiar(64, 20, 99, x) + 3;
  x = copiar(0, 172, 223, x);
  copiar(0, 226, 240, x);
  for (int y = 0; y < 32; ++y) {
    std::memset(&im.rgba[y * kW * 4], 0, size_t(kW) * 4);
    for (int dx = 0; dx < kDstW; ++dx) {
      const int sx = (dx * kStripW) / kDstW;
      std::memcpy(&im.rgba[(y * kW + 1 + dx) * 4], &strip[(y * kStripW + sx) * 4], 4);
    }
  }
}
}  // namespace dbz3::pasarela::cine1910
