// Incluido una vez por cinematica.cpp. El hilo del juego publica solo datos de dibujo;
// texturas y operaciones ImGui pertenecen al hilo de la interfaz.
#include <atomic>
#include <condition_variable>
#include <deque>
#include <map>
#include <thread>
#include <future>
#include "iw_minijuegos.h"
#include "guest_region.h"
#include "net/netplay.h"
#include "sdbh.h"
#include "freecam.h"
#include "another_road/trunks20.h"
#include "launcher/update_check.h"
#include "ids_registry.h"
#include "sdbh_paquete.h"
#include "sdbh_util.h"
#include "sdbh_sdg.h"
#include "rex/ui/imgui_drawer.h"
#include "iw_sonido.h"
#include "launcher/settings.h"
#include "mods.h"
#include "sdbh_geo.inl"

REXCVAR_DEFINE_BOOL(dbz3_sdbh_escenas, true, "DBZ3/Mods",
                    "Heroes: halos por forma, efectos, sonidos y camara del mod importado");

REXCVAR_DEFINE_BOOL(dbz3_sdbh_lente, true, "DBZ3/Mods",
                    "Heroes (experimental): la definitiva se dibuja con la lente y el giro de su receta");

REXCVAR_DEFINE_BOOL(dbz3_ar_tenaza21, true, "DBZ3/Mods",
                    "Another Road: Burning Attack con armadura privada, sólo en local");

namespace dbz3::heroe { int DonantePuesto(int id); }   // heroe.cpp
namespace dbz3::sdbh {
bool PermitirRemateAR() {
  return REXCVAR_GET(dbz3_ar_tenaza21) && !REXCVAR_QUERY(bool, dbz3_modo_competitivo) &&
         !dbz3::iwmini::Activo() && dbz3::net::Session::Get().link()==dbz3::net::Link::kIdle;
}
namespace {
static bool MareaOn() {
  return REXCVAR_QUERY(bool, dbz3_cac_majin_ult20) && REXCVAR_QUERY(bool, dbz3_heroe_tecnicas_v2) &&
         !REXCVAR_QUERY(bool, dbz3_modo_competitivo) && !dbz3::g_guest_eu && !dbz3::iwmini::Activo() &&
         !dbz3::net::Session::Get().active();
}
static std::atomic_uint64_t plazas_marea{0};
static bool MareaCargada() {
  return plazas_marea.load(std::memory_order_relaxed) && MareaOn();
}
struct EscenaMod : Paquete {
  bool marea=false, tenaza=false;
  bool Leer(std::istream& archivo) {
    if (!Paquete::Leer(archivo)) return false;
    // SDB1 contiene PCM mono de 16 kHz. El mezclador recibe pares L/R:
    // sin expansion rechazaba las longitudes impares y duplicaba el tono
    // de las pares. Preparar una sola vez antes de publicar el banco.
    for (auto& onda : pcm) {
      const auto n=onda.size();
      onda.resize(2*n);
      for (size_t j=n;j>0;--j) {
        const auto muestra=onda[j-1];
        onda[2*j-2]=onda[2*j-1]=muestra;
      }
    }
    return true;
  }

  std::vector<uint8_t> focos;  // 0 actor, 1 rival, 2 pareja, 3 escena (base del atacante, sin reencuadre), 4 escena que acompaña a la base del rival
  bool seguir_pose=false;     // FOC2: los cortes 1 y 2 siguen el cuerpo animado
  bool escena=false;          // FOC4: gramática 3, con cámaras pensadas para la lente. Exige dbz3_sdbh_lente: sin ella el mod queda sin escena
  std::filesystem::path capa; // efectos 3D ya simulados (.sdg). Se leen al salir el personaje: todos a la vez serían ~1 GB
  bool accesorio=false;
  bool onda=false;           // FOC2: banda de clase 3 durante el plano de pareja
  std::string titulo;        // FOC3: rotulo, dos marcadores por forma y destino de cada emisor
  std::vector<uint8_t> manos, anclas;

  bool LeerFocos(std::istream& archivo) {
    uint32_t h[2];
    if (!archivo.read(reinterpret_cast<char*>(h),sizeof h) || (h[0]!=0x31434f46 && h[0]!=0x32434f46 && h[0]!=0x33434f46 && h[0]!=0x34434f46) ||
        !h[1] || h[1]!=planos.size()) return false;
    std::string nombre;
    std::vector<uint8_t> huesos, destinos;
    const bool completa=h[0]==0x34434f46;  // mismo formato que FOC3; el sello impide que un motor sin foco 4 la acepte
    if (h[0]==0x33434f46 || completa) {
      uint8_t c[4];
      if (!archivo.read(reinterpret_cast<char*>(c),4) || !c[0] || c[0]>80 || !c[1] || c[1]>8) return false;
      nombre.resize(c[0]);
      huesos.resize(2*c[1]);
      const size_t n=c[2]+256u*c[3];
      if (!n || n>efectos.size()) return false;
      std::vector<uint8_t> filas(n);
      if (!archivo.read(nombre.data(),nombre.size()) || !archivo.read(reinterpret_cast<char*>(huesos.data()),huesos.size()) ||
          !archivo.read(reinterpret_cast<char*>(filas.data()),n)) return false;
      for (auto ch : nombre) if (ch<32 || ch>126) return false;
      for (auto b : huesos) if (!b || b>=128) return false;
      size_t j=0;
      for (const auto& e : efectos) {
        if (e.pista!=2) { destinos.push_back(0); continue; }
        if (j>=n || filas[j]>12 || e.fin>h[1] || e.inicio>=e.fin || e.vida!=e.fin-e.inicio ||
            e.clase!=(filas[j]==8 ? 3u : filas[j]==1 || filas[j]==9 ? 2u : 1u)) return false;
        destinos.push_back(filas[j++]);
      }
      if (j!=n) return false;
    }
    std::vector<uint8_t> datos(h[1]);
    if (!archivo.read(reinterpret_cast<char*>(datos.data()),h[1]) ||
        archivo.peek()!=std::char_traits<char>::eof()) return false;
    for (uint32_t j=0;j<h[1];++j)
      if (datos[j]>(completa ? 4 : 3) || planos[j].cuadro!=j) return false;
    for (const auto& t : codigos)
      if (t.pista==2 && (t.reloj!=h[1] || t.duracion!=h[1])) return false;
    escena=completa;
    focos=std::move(datos);
    titulo=std::move(nombre);
    manos=std::move(huesos);
    anclas=std::move(destinos);
    accesorio=std::any_of(anclas.begin(),anclas.end(),[](uint8_t a){return a==10 || a==11;});
    seguir_pose=h[0]==0x32434f46;
    onda=seguir_pose && std::any_of(efectos.begin(),efectos.end(),[&](const Efecto& e) {
      return e.pista==2 && e.clase==3 && e.fin<focos.size() && e.inicio+e.vida<e.fin &&
             focos[e.inicio]==2 && focos[e.fin]==1;
    });
    return true;
  }
};
using Banco = std::shared_ptr<const EscenaMod>;
std::mutex mutex;
// Los bancos se publican juntos: al reciclar la plaza no heredar otras formas.
using Formas = std::array<Banco, 8>;
using BancoFormas = std::shared_ptr<const Formas>;
BancoFormas roster[64];
Banco bancoAR;
std::atomic_uint ladosAR{0};
bool RemateCargado() { return ladosAR.load() && PermitirRemateAR(); }
bool Contacto(const Banco& b, uint32_t codigo) {
  return !b->marea && (codigo == 0x259 || (b->tenaza && codigo == 0x359));
}
struct Punto { float x=0, y=0, alto=0; };
using Capa = std::shared_ptr<const CapaEscena>;
struct Lado {
  Banco banco;
  std::shared_future<Capa> capa;
  uint32_t forma=0, pista=~0u, cuadro=0, pulso=0, foco=0;
  float rival[3]{};   // FOC4: base del rival en el cuadro 0 de la escena
  float desvio[3]{};  // FOC4: lo que se aparta el rival dibujado de los 30 pasos que supone la receta
  float vista[5][3]{};  // ejes y base del atacante y desvío, vistos por la cámara de este cuadro
  bool con_vista=false;
  Punto punto, mano, izquierda, destino;
};
constexpr float kLente=.7853982f; // 45 grados: lente propia de la camara de pelea
struct Escena {
  Lado lado[2];
  bool camara=false, camaraAR=false;
  bool seguir_pose=false;
  bool montaje=false;
  int detalle=-1;  // FOC3: 256 para el rival, 257..383 para un hueso del actor.
  float realce=0;
  float vuelo=-1;  // FOC3 X=255: la mirada viaja de la mano al blanco.
  float talla=1;
  float ojo[3]{}, objetivo[3]{}, giro=0, fov=kLente;
};
// La interfaz puede entrar entre Cuadro y Camara. Solo presentar el
// reloj SPX una vez proyectadas las manos con la vista de ese mismo cuadro.
Escena publicada, dibujable;
bool activo=false;
thread_local bool corteSPX=false;
float lente=kLente; // la del cuadro que hay en mgr+0x60: los emisores 2D se proyectan con ella
bool LenteOn() { return REXCVAR_GET(dbz3_sdbh_lente); }
const bool trazar=std::getenv("DBZ3_SDBH_TRAZA")!=nullptr;
std::vector<iwsonido::Handle> voces[2];

float F(uint8_t* base, uint32_t a) {
  uint32_t u = REX_LOAD_U32(a);
  float f;
  std::memcpy(&f,&u,4);
  return f;
}

Punto Proyectar(uint8_t* base, uint32_t mgr, uint32_t x, bool seguir=false, int ancla=-1) {
  float centro[3];
  if (!seguir || !cinematica::CentroDefinitiva(base,x,centro,ancla))
    for (int k=0;k<3;++k) centro[k]=F(base,x+48+4*k)+(k==1 ? 9.f : 0.f);
  float p[3];
  for (uint32_t j=0;j<3;++j) {
    const uint32_t m=mgr+0x60+4*j;
    p[j]=F(base,m+48);
    for (uint32_t k=0;k<3;++k) p[j]+=F(base,m+16*k)*centro[k];
  }
  if (!(p[2]<-5 && std::abs(p[0])<1e5f && std::abs(p[1])<1e5f)) return {};
  // Unidades de alto de imagen: 1/(2 tan(lente/2)); 1,207107 a 45 grados.
  const float escala=(lente==kLente ? -1.207107f : -.5f/std::tan(lente*.5f))/p[2];
  return {p[0]*escala,-p[1]*escala,std::min(1.25f,18.f*escala)};
}

void Cortar(int lado) {
  for (auto h : voces[lado]) iwsonido::Salida().Mezcla().Parar(h);
  voces[lado].clear();
}

Capa Lista(const std::shared_future<Capa>& f) {
  return f.valid() && f.wait_for(std::chrono::seconds(0))==std::future_status::ready ? f.get() : nullptr;
}

// Mantener el eje de Heroes en la base del atacante, incluso al cortar
// al rival (cuya base normalmente mira en la direccion contraria).
bool Encuadrar(uint8_t* base, uint32_t x, uint32_t rival, uint32_t foco, Escena& escena) {
  float delta[3], frente[3];
  float actor[3], victima[3];
  const bool conActor=escena.seguir_pose && cinematica::CentroDefinitiva(base,x,actor,escena.detalle);
  float largo=0;
  const bool conRival=escena.seguir_pose && cinematica::CentroDefinitiva(base,rival,victima,-1,&largo);
  if (escena.detalle==256 && conRival) {
    escena.talla=std::clamp(largo/5.485f,.82f,1.35f);
    escena.realce*=escena.talla;
  }
  float d2=0, separacion2=0;
  for (uint32_t j=0;j<3;++j) {
    delta[j]=escena.ojo[j]-escena.objetivo[j];
    d2+=delta[j]*delta[j];
    const float alto=j==1 ? 10.f : 0.f;
    const float a=conActor ? actor[j] : F(base,x+48+4*j)+alto;
    const float b=conRival ? victima[j] : F(base,rival+48+4*j)+alto;
    if (!(std::abs(a)<1e6f && std::abs(b)<1e6f)) return false;
    separacion2+=(a-b)*(a-b);
    if (escena.montaje && foco==0) {
      // FOC3, desplazamiento vertical de la mira respecto al pecho (0 en l1).
      const float ajuste=j==1 ? std::clamp(escena.objetivo[j],-5.f,5.f) : 0.f;
      escena.objetivo[j]=a+(j==1 ? 1.7f+ajuste : 0.f);
    }
    if (foco==1) escena.objetivo[j]=b;
    if (escena.detalle>=256)
      escena.objetivo[j]=(foco==0 ? a : b)+(j==1 ? escena.realce : 0.f);
    if (foco==2) escena.objetivo[j]=((escena.seguir_pose ? a : escena.objetivo[j])+b)*.5f;
    frente[j]=(foco==1 ? a : b)-escena.objetivo[j];
  }
  if (!(d2>.01f && d2<1e7f)) return false;
  const float distancia=std::sqrt(d2)*escena.talla;
  if (escena.vuelo>=0 && conActor && conRival) {
    // Mismo plano lateral para el proyectil y su estela, con altura variable.
    const auto& l=escena.lado[x>rival ? 1:0];
    const auto& manos=l.banco->manos;
    const size_t j=2*l.forma+1<manos.size() ? 2*l.forma : 0;
    float d[3], iz[3], blanco[3];
    if (manos.size()<2 || !cinematica::CentroDefinitiva(base,x,d,256+manos[j]) ||
        !cinematica::CentroDefinitiva(base,x,iz,256+manos[j+1]) ||
        !cinematica::CentroDefinitiva(base,rival,blanco,1)) return false;
    const bool arco=std::find(l.banco->anclas.begin(),l.banco->anclas.end(),11)!=l.banco->anclas.end();
    if (!arco) for (int k=0;k<3;++k) d[k]=(d[k]+iz[k])*.5f;
    const float dx=blanco[0]-d[0], dz=blanco[2]-d[2], sep=std::hypot(dx,dz);
    if (sep>.2f && distancia>=12.f && distancia<100.f) {
      for (int k=0;k<3;++k) escena.objetivo[k]=std::lerp(d[k],blanco[k],escena.vuelo);
      escena.ojo[0]=escena.objetivo[0]-dz*distancia/sep;
      escena.ojo[1]=escena.objetivo[1];
      escena.ojo[2]=escena.objetivo[2]+dx*distancia/sep;
      escena.giro=0;
      return true;
    }
  }
  if (escena.montaje && foco==2) {
    // Vista lateral en la base real de ambos torsos. El rival queda a la derecha.
    const float h=std::hypot(frente[0],frente[2]);
    if (h>.05f) {
      delta[0]=-frente[2]/h;
      delta[1]=.12f;
      delta[2]=frente[0]/h;
      escena.giro=0;
      const float minimo=LenteOn() ? (20.f+1.3f*h+2.7f*std::abs(frente[1]))*.41421356f/std::tan(escena.fov*.5f)
                                   : 40.f+1.7f*h+2.7f*std::abs(frente[1]);
      const float radio=std::max(distancia,minimo);
      if (!(radio<3200.f)) return false;
      for (int j=0;j<3;++j) escena.ojo[j]=escena.objetivo[j]+delta[j]*(radio/std::sqrt(1.0144f));
      return true;
    }
  }
  if (escena.seguir_pose && !escena.montaje) {
    // Conservar el azimut y el zoom de Heroes. Evitar el cenital y el
    // contrapicado bajo el terreno al pasar de la sombra al rival.
    const float horizontal=std::hypot(delta[0],delta[2]);
    const float seno=std::clamp(delta[1]/distancia,.06f,.32f);
    const float plano=distancia*std::sqrt(1.f-seno*seno);
    delta[0]=horizontal>.001f ? delta[0]*plano/horizontal : plano;
    delta[1]=seno*distancia;
    delta[2]=horizontal>.001f ? delta[2]*plano/horizontal : 0.f;
  }
  float radio=std::max(distancia,escena.detalle>=256 ? 5.5f : escena.montaje ? 14.f : 40.f);
  if (foco==2) radio=std::max(radio,escena.montaje ? 22.f+.78f*std::sqrt(separacion2) : 32.f+1.35f*std::sqrt(separacion2));
  // El otro luchador puede quedar entre el objetivo y el ojo. No colocar
  // el ojo dentro de su volumen al cambiar de talla o de forma.
  float z=0, r2=0;
  for (int j=0;j<3;++j) {
    z+=frente[j]*delta[j]*escena.talla/distancia;
    r2+=frente[j]*frente[j];
  }
  const float margen=escena.montaje ? 9.f : 20.f;
  if (r2-z*z<margen*margen && std::abs(radio-z)<margen) radio=z+margen;
  if (!(radio<3200.f)) return false;
  for (int j=0;j<3;++j) escena.ojo[j]=escena.objetivo[j]+delta[j]*(radio*escena.talla/distancia);
  if (escena.montaje && LenteOn()) escena.ojo[1]=std::max(escena.ojo[1],std::min(F(base,x+52),F(base,rival+52))+1.f);
  return true;
}

void Poner(uint8_t* base, uint32_t a, float v) { uint32_t u; std::memcpy(&u,&v,4); REX_STORE_U32(a,u); }

// Giro y sitio del rival de cada lado, y escenario apagado, mientras se dibuja su definitiva. La lógica nunca los ve: se
// devuelven antes de cada paso de pelea, antes de recalcular (la pausa repite el dibujo sin lógica) y, si el combate ya no
// está, se olvidan.
Giro girado[2];
Oscuro apagado;
void Devolver(uint8_t* base, int i) {
  const uint32_t mgr=REX_LOAD_U32(dbz3::GA(0x823D6CF4));
  if (!mgr || girado[i].x!=mgr+2096+8240*uint32_t(1-i)) girado[i].x=0;
  girado[i].Devolver([&](uint32_t a) { return REX_LOAD_U32(a); },[&](uint32_t a, uint32_t v) { REX_STORE_U32(a,v); });
}

// El clip trae la altura de cadera de Goku para todos: quien tiene las piernas cortas flotaba 5-7 unidades (medido con
// Krilin, Goku niño y Pan). Lo que hay que bajarlo sale de su espinilla; tumbado casi nada y en vuelo queda fijo.
// La recta espinilla -> cadera de pie está ajustada con 111 modelos: error medio .41 (EJ/D1, pierna2.py).
float Bajada(uint8_t* base, uint32_t x) {
  const uint32_t mi=REX_LOAD_U32(x+2952), anc=REX_LOAD_U32(x+2956);
  if (mi<0x40000000u || mi>0xA0000000u-1036 || anc<0x40000000u || anc>0xA0000000u-14) return 0;
  const uint32_t tb=REX_LOAD_U32(mi+1032);
  float p[3][3];  // cintura, rodilla y tobillo, en el espacio del luchador
  for (uint32_t k=0;k<3;++k) {
    const uint32_t h=REX_LOAD_U16(anc+(k ? 4*k+4 : 0));
    if (h>255 || tb<0x40000000u || tb>0xA0000000u-64*(1+h)) return 0;
    for (uint32_t j=0;j<3;++j) p[k][j]=F(base,tb+64*h+48+4*j);
  }
  const float alto=1.851f*std::hypot(p[1][0]-p[2][0],p[1][1]-p[2][1],p[1][2]-p[2][2])+1.139f;
  if (!(alto>2.f && alto<9.2f)) return 0;
  return -(1.f-alto/10.45f)*std::clamp(p[0][1],0.f,10.45f);
}

// FOC4: el clip y la cámara suponen al rival a 30 pasos y de cara al atacante, pero en combate puede recibir la definitiva
// de lado, de espaldas o desde otro sitio, y su vuelo sale entonces hacia otra parte (medido: 60 grados). Aquí empieza el
// dibujo, con la lógica ya hecha, y DevolverGiros lo quita antes de la lógica siguiente: solo cambia lo que se ve.
void Enfrentar(uint8_t* base, uint32_t x, uint32_t rival, int i, bool avisar, Lado& lado, bool mirar=false) {
  if (dbz3::net::Session::Get().active()) {
    for (uint32_t j=0;j<3;++j) lado.desvio[j]=lado.rival[j]-F(base,x+48+4*j)-30.f*F(base,x+32+4*j);
    return;
  }
  if (avisar) {
    const float c=-(F(base,x+32)*F(base,rival+32)+F(base,x+40)*F(base,rival+40));
    const float s=F(base,x+32)*F(base,rival+40)-F(base,x+40)*F(base,rival+32);
    REXLOG_INFO("dbz3 Heroes: SPX lado {} rival desviado {:.0f} grados, se dibuja de cara",i+1,std::atan2(s,c)*57.29578f);
  }
  lado.desvio[0]=lado.desvio[2]=0;
  lado.desvio[1]=Bajada(base,rival);
  if (mirar) return;
  uint32_t puesto[12];
  for (uint32_t j=0;j<12;++j) {
    float v=F(base,x+Giro::Fila(j))*(j/3==0 || j/3==2 ? -1.f : 1.f);
    if (j>=9) v+=30.f*F(base,x+32+4*(j-9))+lado.desvio[j-9];
    std::memcpy(puesto+j,&v,4);
  }
  girado[i].Aplicar(rival,puesto,[&](uint32_t a) { return REX_LOAD_U32(a); },[&](uint32_t a, uint32_t v) { REX_STORE_U32(a,v); });
}

// Con mirar solo se calcula el plano: ni sonidos, ni registro, ni nada que toque la partida (Adelantar).
void Actualizar(uint8_t* base, uint32_t x, Escena& escena, int i, const Lado& anterior, bool mirar=false) {
  auto& lado=escena.lado[i];
  const uint32_t id=REX_LOAD_U32(x+7420), codigo=REX_LOAD_U32(x+2928)&0xfff;
  lado.forma=REX_LOAD_U32(x+2980);
  lado.pulso=anterior.pulso+1;
  if (id==8 && lado.forma<2 && (ladosAR.load() & (1u<<i)) &&
      another_road::trunks20::ActorEnDuelo(i) && PermitirRemateAR()) {
    lado.banco=bancoAR;
  } else if (id<64 && lado.forma<8) {
    // El heroe pelea con el ID de su estilo: las escenas son las del luchador que le presta los golpes.
    const int don=dbz3::heroe::DonantePuesto(int(id));
    const auto& formas=roster[don>=0 && don<64 ? don : id];
    auto b=formas ? (*formas)[lado.forma] : Banco{};
    // FOC4 y la lente van siempre juntas, también si la opción cambia a mitad de la partida.
    if (b && (b->marea ? MareaOn() : REXCVAR_GET(dbz3_sdbh_escenas)) && (!b->escena || LenteOn())) lado.banco=b;
  }
  if (lado.banco==anterior.banco) lado.capa=anterior.capa;
  else if (!mirar && lado.banco && !lado.banco->capa.empty())
    lado.capa=std::async(std::launch::async,[ruta=lado.banco->capa,n=lado.banco->focos.size()]() -> Capa {
      std::ifstream in(ruta,std::ios::binary);
      auto capa=std::make_shared<CapaEscena>();
      if (in && capa->Leer(in) && capa->tics.size()==n) return capa;
      REXLOG_WARN("dbz3 Heroes: efectos de escena incompatibles en {}",ruta.filename().string());
      return nullptr;
    }).share();
  const float frame=F(base,x+3160);
  if (lado.banco && frame>=0 && frame<65536) {
    for (const auto& t : lado.banco->codigos) {
      if (t.codigo!=codigo) continue;
      if ((lado.banco->marea || lado.banco->tenaza) && frame>=t.duracion) break;
      lado.pista=t.pista;
      lado.cuadro=std::min(t.reloj-1,uint32_t((double(t.inicio)+frame)*t.reloj/t.duracion));
      break;
    }
  }
  const bool nuevo=lado.banco!=anterior.banco || lado.pista!=anterior.pista || lado.cuadro<anterior.cuadro;
  if (!mirar && nuevo && anterior.pista==2 && !anterior.banco->focos.empty())
    REXLOG_INFO("dbz3 Heroes: fin SPX lado {} cuadro {}", i+1, anterior.cuadro);
  if (nuevo && !mirar) Cortar(i);
  if (lado.pista==~0u) return;
  if (lado.pista==2 && lado.banco->escena) {
    const uint32_t rival=i ? x-8240 : x+8240;
    for (uint32_t j=0;j<3;++j) lado.rival[j]=nuevo ? F(base,rival+48+4*j) : anterior.rival[j];
    Enfrentar(base,x,rival,i,nuevo && !mirar,lado,mirar);
    const auto capa=mirar ? nullptr : Lista(lado.capa);
    if (!mirar && nuevo && lado.capa.valid()) REXLOG_INFO("dbz3 Heroes: SPX lado {} efectos 3D {}",i+1,capa ? "listos" : "sin leer");
    if (capa && lado.cuadro<capa->tics.size() && capa->tics[lado.cuadro].oscuro && !dbz3::net::Session::Get().active()) {
      // Lo mismo que hace el modo hiper: el juego apaga el escenario y deja a los luchadores con su luz.
      const float v[3]={0,capa->tics[lado.cuadro].oscuro/255.f,1.f};  // color (negro), cuánto y fundido
      uint32_t puesto[3];
      std::memcpy(puesto,v,12);
      apagado.Aplicar(REX_LOAD_U32(dbz3::GA(0x823D6CF4)),puesto,[&](uint32_t a) { return REX_LOAD_U32(a); },
                      [&](uint32_t a, uint32_t u) { REX_STORE_U32(a,u); });
    }
  }
  for (const auto& s : lado.banco->sonidos) {
    if (mirar) break;
    if (s.pista!=lado.pista || s.inicio>lado.cuadro || (!nuevo && anterior.cuadro>=s.inicio)) continue;
    if (nuevo && lado.cuadro-s.inicio>10) continue; // relevo, salto o defensa: no disparar el historial
    if (voces[i].size()>=64 || settings::AudioMute()) continue;
    iwsonido::Opciones op;
    op.ganancia=lado.pista==2 && !lado.banco->titulo.empty() ? .38f : .55f;
    auto& salida=iwsonido::Salida();
    salida.Mezcla().Maestro(float(settings::MasterVolume()),settings::AudioMute());
    auto h=salida.Enviar(lado.banco->pcm[s.pcm],16000,std::move(op));
    if (h) voces[i].push_back(h);
    if (lado.pista==2)
      REXLOG_INFO("dbz3 Heroes: audio SPX lado {} id {} forma {} cuadro {} pcm {} aceptado {}",
                  i+1,id,lado.forma,lado.cuadro,s.pcm,bool(h));
  }
  if (lado.pista!=2 || escena.camara) return;
  // LeerFocos comprueba que la muestra N pertenece al tic N.
  const auto& tabla=lado.banco->planos;
  const bool directa=lado.cuadro<lado.banco->focos.size();
  for (size_t jPlano=directa ? lado.cuadro : 0;jPlano<tabla.size();++jPlano) {
    const auto& p=tabla[jPlano];
    if (p.cuadro!=lado.cuadro) continue;
    // Sin dbz3_sdbh_lente la vista sale siempre a 45 grados: conservar el tamano aparente mediante la distancia.
    const bool valida=p.fov>.05f && p.fov<2.8f;
    const float focal=valida && !LenteOn() ? std::tan(p.fov*.5f)/.41421356f : 1.f;
    if (valida && LenteOn()) escena.fov=p.fov;
    float d2=0;
    for (uint32_t j=0;j<3;++j) {
      float obj=F(base,x+48+4*j);
      for (uint32_t k=0;k<3;++k) obj+=10.f*p.objetivo[k]*F(base,x+16*k+4*j);
      float d=0;
      for (uint32_t k=0;k<3;++k) d+=10.f*(p.ojo[k]-p.objetivo[k])*F(base,x+16*k+4*j);
      escena.objetivo[j]=obj;
      escena.ojo[j]=obj+d*focal;
      d2+=d*d;
      if (!(std::abs(obj)<1e6f)) return;
    }
    escena.giro=p.giro;
    escena.camara=d2>1 && d2<1e7f;
    if (escena.camara && lado.cuadro<lado.banco->focos.size()) {
      lado.foco=lado.banco->focos[lado.cuadro];
      escena.montaje=!lado.banco->titulo.empty();
      // FOC3 convencional solo emplea la Y del objetivo. Para un detalle
      // se reserva X entero 256+h, Z=0, Y en decimas, sin cambiar el rayo.
      const float ancla=p.objetivo[0];
      if (escena.montaje && p.objetivo[2]==0 && std::abs(p.objetivo[1])<=.5f &&
          ((lado.foco==0 && ancla>256 && ancla<384 && ancla==std::floor(ancla)) ||
           (lado.foco==1 && ancla==256))) {
        escena.detalle=int(ancla);
        escena.realce=10.f*p.objetivo[1];
      }
      if (escena.montaje && lado.foco==2 && ancla==255 && p.objetivo[2]==0 &&
          p.objetivo[1]>=0 && p.objetivo[1]<=1) escena.vuelo=p.objetivo[1];
      escena.seguir_pose=escena.montaje || (lado.banco->seguir_pose && lado.foco!=0);
      const uint32_t rival=i ? x-8240 : x+8240;
      if (lado.foco<3) escena.camara=Encuadrar(base,x,rival,lado.foco,escena);
      else if (lado.banco->escena) {
        // Foco 4: la cámara acompaña al rival si no se dibuja justo a 30 pasos.
        if (lado.foco==4)
          for (uint32_t j=0;j<3;++j) {
            if (!(std::abs(lado.desvio[j])<1e4f)) { escena.camara=false; break; }
            escena.ojo[j]+=lado.desvio[j];
            escena.objetivo[j]+=lado.desvio[j];
          }
        escena.ojo[1]=std::max(escena.ojo[1],std::min(F(base,x+52),lado.rival[1])+1.f);
      }
      escena.camaraAR=escena.camara && lado.banco->tenaza;
      if (mirar) break;
      if (lado.banco->tenaza && (nuevo || (anterior.cuadro<218 && lado.cuadro>=218)))
        REXLOG_INFO("dbz3 AR21: SPX lado={} forma={} cuadro={} rival={:03X}",
                    i+1,lado.forma,lado.cuadro,REX_LOAD_U32(rival+2928)&0xfff);
      if (nuevo || anterior.foco!=lado.foco)
        REXLOG_INFO("dbz3 Heroes: SPX lado {} id {} codigo {:03X} rival {:03X} cuadro {}/{} foco {} camara {}",
                    i+1,id,codigo,REX_LOAD_U32(rival+2928)&0xfff,lado.cuadro,lado.banco->focos.size(),lado.foco,escena.camara);
    }
    break;
  }
}
} // namespace

namespace {

Formas LeerFormas(const std::filesystem::path& raiz, const std::string& carpeta, bool marea) {
  Formas nuevo{};
  const auto propia=raiz/std::filesystem::u8path(marea ? "heroe_propio" : carpeta);
  std::error_code ec;
  if (!std::filesystem::exists(propia/".disabled",ec) && !ec) {
    const auto dir=marea ? propia : CarpetaEscena(raiz,carpeta);
    const auto datos=dir/(marea ? "marea20" : "moveset");
    std::ifstream in(datos/"heroes.sdb",std::ios::binary);
    auto paquete=std::make_shared<EscenaMod>();
    if (in && paquete->Leer(in)) {
      paquete->marea=marea;
      std::ifstream focos(datos/"xml_focos.bin",std::ios::binary);
      if (focos && !paquete->LeerFocos(focos))
        REXLOG_WARN("dbz3 Heroes: focos incompatibles en {}",carpeta);
      const auto capa=[&](EscenaMod& p, const std::string& sufijo) {
        auto ruta=datos/("heroes"+sufijo+".sdg");
        std::error_code sin;
        if (p.escena && std::filesystem::exists(ruta,sin)) p.capa=std::move(ruta);
      };
      capa(*paquete,"");
      REXLOG_INFO("dbz3 Heroes: banco {} leído: {} efectos, {} sonidos, {} planos", carpeta,
                  paquete->efectos.size(), paquete->sonidos.size(), paquete->planos.size());
      if (marea) {
        if (!paquete->focos.empty() && paquete->titulo=="Nudo de Marea") nuevo[0]=paquete;
      } else nuevo.fill(paquete);
      // El SPX se comparte. Sólo admitir variantes con el mismo reloj y
      // las mismas entradas de escena. Las demás pistas siguen en el SDB.
      for (size_t j=1; !marea && j<paquete->manos.size()/2; ++j) {
        const auto sufijo="_forma"+std::to_string(j+1);
        std::ifstream otra(dir/"moveset"/("heroes"+sufijo+".sdb"),std::ios::binary);
        if (!otra) continue;
        std::ifstream foco(dir/"moveset"/("xml_focos"+sufijo+".bin"),std::ios::binary);
        auto forma=std::make_shared<EscenaMod>();
        const auto firmas=[](const EscenaMod& p) {
          std::vector<uint32_t> v;
          for (const auto& t : p.codigos) if (t.pista==2) {
            v.push_back(t.codigo); v.push_back(t.inicio); v.push_back(t.reloj);
          }
          return v;
        };
        if (forma->Leer(otra) && forma->LeerFocos(foco) && forma->manos==paquete->manos && forma->escena==paquete->escena &&
            firmas(*forma)==firmas(*paquete)) {
          REXLOG_INFO("dbz3 Heroes: banco {} forma {} escena {}",carpeta,j,forma->titulo);
          capa(*forma,sufijo);
          nuevo[j]=std::move(forma);
        } else {
          REXLOG_WARN("dbz3 Heroes: banco {} forma {} incompatible",carpeta,j);
          nuevo[j].reset();
        }
      }
    } else REXLOG_WARN("dbz3 Heroes: paquete ausente o incompatible en {}",carpeta);
  }
  return nuevo;
}

struct CargaBanco {
  std::filesystem::path raiz;
  std::string carpeta;
  bool marea;
  BancoFormas formas;  // bajo mutex, incluso para un paquete ausente.
};
using Carga = std::shared_ptr<CargaBanco>;
Carga vinculos[64];
std::condition_variable banco_listo;

void Publicar(uint32_t id, const Carga& carga) {
  const auto formas = carga ? carga->formas : nullptr;
  const uint64_t bit = uint64_t{1} << id;
  if (formas && carga->marea && (*formas)[0]) plazas_marea.fetch_or(bit, std::memory_order_relaxed);
  else plazas_marea.fetch_and(~bit, std::memory_order_relaxed);
  roster[id] = formas;
}

class CargaEscenas {
 public:
  Carga Pedir(const std::filesystem::path& raiz, const std::string& carpeta, bool marea, bool prioritaria) {
    std::lock_guard lock(mu_);
    const auto clave = std::make_pair(raiz, carpeta);
    if (!marea) {
      // Una versión es el montaje activo de la plantilla. Reiniciar descarta el índice de rutas anterior.
      if (const auto it = carpetas_.find(clave); it != carpetas_.end()) {
        if (prioritaria) Adelantar(it->second);
        return it->second;
      }
    }
    auto carga = std::make_shared<CargaBanco>(CargaBanco{raiz, carpeta, marea, {}});
    if (!marea) carpetas_.emplace(clave, carga);
    if (prioritaria) cola_.push_front(carga);
    else cola_.push_back(carga);
    aviso_.notify_one();
    return carga;
  }

  void Priorizar(const Carga& carga) {
    std::lock_guard lock(mu_);
    Adelantar(carga);
  }

  void Reiniciar() {
    std::lock_guard lock(mu_);
    carpetas_.clear();
    cola_.clear();
  }

 private:
  void Adelantar(const Carga& carga) {
    if (const auto it = std::find(cola_.begin(), cola_.end(), carga); it != cola_.end())
      std::rotate(cola_.begin(), it, std::next(it));
  }

  void Trabajar(std::stop_token parar) {
    while (!parar.stop_requested()) {
      Carga carga;
      {
        std::unique_lock lock(mu_);
        if (!aviso_.wait(lock, parar, [&] { return !cola_.empty(); })) return;
        carga = std::move(cola_.front());
        cola_.pop_front();
      }
      Formas formas;
      try {
        formas = LeerFormas(carga->raiz, carga->carpeta, carga->marea);
      } catch (const std::exception& e) {
        REXLOG_WARN("dbz3 Heroes: no se pudo leer el banco {}: {}", carga->carpeta, e.what());
      }
      {
        std::lock_guard lock(mutex);
        carga->formas = std::make_shared<const Formas>(std::move(formas));
        for (uint32_t id = 0; id < 64; ++id)
          if (vinculos[id] == carga) Publicar(id, carga);
      }
      banco_listo.notify_all();
    }
  }

  std::mutex mu_;
  std::condition_variable_any aviso_;
  std::deque<Carga> cola_;
  std::map<std::pair<std::filesystem::path, std::string>, Carga> carpetas_;
  std::jthread hilo_{[this](std::stop_token parar) { Trabajar(parar); }};
};

CargaEscenas& Cargador() {
  static CargaEscenas cargador;
  return cargador;
}

bool NombreBanco(const std::string& carpeta) {
  return !carpeta.empty() && carpeta != "." && carpeta != ".." && carpeta.find_first_of("/\\:") == std::string::npos;
}

} // namespace

void ReiniciarBancos() {
  {
    std::lock_guard lock(mutex);
    for (uint32_t id = 0; id < 64; ++id) {
      vinculos[id].reset();
      Publicar(id, {});
    }
  }
  banco_listo.notify_all();
  Cargador().Reiniciar();
}

void Registrar(uint32_t id, const std::string& carpeta) {
  if (id >= 64) return;
  const bool marea = carpeta == "heroe_propio@marea20";
  if (marea && id < 44) return;
  const bool cargar = marea ? MareaOn() : REXCVAR_GET(dbz3_sdbh_escenas);
  const auto& libres = dbz3::ids::kProxyCandidates;
  if (std::find(libres.begin(), libres.end(), id) == libres.end()) return;
  const auto carga = cargar && NombreBanco(carpeta) ? Cargador().Pedir(ModsRoot(), carpeta, marea, true) : Carga{};
  {
    std::lock_guard lock(mutex);
    vinculos[id] = carga;
    Publicar(id, carga);
  }
  banco_listo.notify_all();
}

static void EsperarBanco(uint32_t id) {
  if (id >= 64) return;
  std::unique_lock lock(mutex);
  const auto carga = vinculos[id];
  if (!carga || carga->formas) return;
  lock.unlock();
  Cargador().Priorizar(carga);
  lock.lock();
  banco_listo.wait(lock, [&] { return carga->formas || vinculos[id] != carga; });
}

// Este punto también cubre la revancha nativa. Los proxies ya están fijados antes de entrar.
void EsperarBancosCombate() {
  for (uint32_t id = 0; id < 64; ++id) EsperarBanco(id);
}

#include "another_road/remate21_escena.inl"

void DevolverGiros(uint8_t* base) {
  std::lock_guard lock(mutex);
  for (int i=0;i<2;++i) Devolver(base,i);
  if (apagado.x!=REX_LOAD_U32(dbz3::GA(0x823D6CF4))) apagado.x=0;
  apagado.Devolver([&](uint32_t a) { return REX_LOAD_U32(a); },[&](uint32_t a, uint32_t v) { REX_STORE_U32(a,v); });
}

bool Cuadro(uint8_t* base, bool combate) {
  DevolverGiros(base);
  // Antes del cerrojo del compositor. Retirar también el catálogo al cambiar de contexto.
  if (ladosAR.load() && !PermitirRemateAR()) dbz3::roster::CerrarRemateAR();
  const bool habilitado=REXCVAR_GET(dbz3_sdbh_escenas) || MareaCargada() || RemateCargado();
  if (!habilitado && !activo) return false;
  const uint32_t mgr=combate && habilitado ? REX_LOAD_U32(dbz3::GA(0x823D6CF4)) : 0;
  std::lock_guard lock(mutex);
  Escena nueva;
  if (geo::ruta) geo::Cuadro(base,mgr,publicada.lado[0].pulso+1);
  bool corte=false;
  for (int i=0;i<2;++i) {
    if (!mgr) { Cortar(i); continue; }
    const uint32_t x=mgr+2096+8240*uint32_t(i);
    Actualizar(base,x,nueva,i,publicada.lado[i]);
    auto& l=nueva.lado[i];
    // El golpe de la receta y el daño del SPX deben caer en el mismo tic: queda en el registro.
    static float vida[2]={-1,-1};
    if (l.banco && l.banco->escena && l.pista==2) {
      const float v=F(base,mgr+2096+8240*uint32_t(1-i)+6080);
      if (vida[i]>v) REXLOG_INFO("dbz3 Heroes: SPX lado {} dano {:.0f} en el cuadro {}/{}",i+1,vida[i]-v,l.cuadro,l.banco->focos.size());
      vida[i]=v;
    } else vida[i]=-1;
    l.punto=Proyectar(base,mgr,x,l.pista==2 && !l.banco->focos.empty());
    if (l.banco && !l.banco->focos.empty() && (l.pista==2 || Contacto(l.banco,REX_LOAD_U32(x+2928)&4095)))
      corte=true;
    // Contacto de suelo o aire. El SPX nativo resuelve defensa, daño y retorno.
    if (l.banco && !l.banco->focos.empty() && !nueva.camara && Contacto(l.banco,REX_LOAD_U32(x+2928)&4095)) {
      nueva.seguir_pose=nueva.montaje=true;
      nueva.ojo[2]=48.f;
      nueva.camara=Encuadrar(base,x,mgr+2096+8240*(1-i),2,nueva);
      nueva.camaraAR=nueva.camara && l.banco->tenaza;
    }
    if (l.banco && (l.pista==1 || l.banco->accesorio) && !l.banco->manos.empty())
      l.mano=Proyectar(base,mgr,x,true,256+l.banco->manos[0]);
    if (trazar && (l.pulso%10==0 || l.pista==2)) {
      float c[3]{};
      const bool ok=cinematica::CentroDefinitiva(base,x,c);
      REXLOG_INFO("SDBHPOSE {} {} cod {} f {} oculto {} pose {} xyz {:.2f} {:.2f} {:.2f} pantalla {:.3f} {:.3f}",
        i,l.pulso,REX_LOAD_U32(x+2928)&4095,F(base,x+3160),REX_LOAD_U8(x+3261),ok,c[0],c[1],c[2],l.punto.x,l.punto.y);
    }
  }
  // Ensayo de la defensa: pulsar guardia desde el segundo mando del laboratorio.
  // El minijuego conserva el reloj, el resultado y la bifurcacion de dano.
  static const bool pruebaDefensa=trazar && std::getenv("DBZ3_SDBH_DEFENSA") &&
      std::getenv("DBZ3_TEST_BATTLE") && std::getenv("DBZ3_COMBATE_MUNECO");
  if (pruebaDefensa) {
    const auto& l=nueva.lado[0];
    if (l.pista==2 && l.cuadro<240) {
      const auto fase=l.cuadro%48;
      if (fase==39) dbz3::combate::SetMuneco(2);
      if (fase==42) dbz3::combate::SetMuneco(1);
    } else if (publicada.lado[0].pista==2 && publicada.lado[0].cuadro<240)
      dbz3::combate::SetMuneco(-1);
  }
  corteSPX=corte;
  publicada=std::move(nueva);
  if (!publicada.camara) { dibujable=publicada; lente=kLente; }
  activo=publicada.lado[0].banco || publicada.lado[1].banco;
  return activo;
}

// La vista se dibuja desde *(mgr+0x264): ojo +0, objetivo +0x10, giro +0x30, fov +0x34 (820F4300, 82082A08).
// cine::Camara solo deja mgr+0x60/+0x190/+0x1A0, y por eso el giro de la receta no llegaba al dibujo.
void LenteDefinitiva(uint8_t* base, uint32_t mgr) {
  static uint32_t tomada=0, gestor=0;
  static uint32_t previo[2];
  // La cámara por defecto vive dentro del gestor (mgr+0x150, 820F47E0). Si el gestor ya no está, no hay nada que devolver.
  if (mgr!=gestor) { tomada=0; gestor=mgr; }
  if (!mgr) return;
  const uint32_t cam=REX_LOAD_U32(mgr+0x264);
  const bool mandar=LenteOn() && publicada.camara && (!publicada.camaraAR || RemateCargado()) &&
                    !dbz3::freecam::Activa() && cam>=0x40000000u && cam<=0xA0000000u-64;
  if (tomada && (!mandar || tomada!=cam)) {
    REX_STORE_U32(tomada+0x30,previo[0]);
    REX_STORE_U32(tomada+0x34,previo[1]);
    REXLOG_INFO("dbz3 Heroes: lente devuelta");
    tomada=0;
  }
  if (!mandar) return;
  if (!tomada) {
    tomada=cam;
    previo[0]=REX_LOAD_U32(cam+0x30);
    previo[1]=REX_LOAD_U32(cam+0x34);
    REXLOG_INFO("dbz3 Heroes: lente tomada en {:08X}, {:.3f} rad",cam,F(base,cam+0x34));
  }
  for (uint32_t j=0;j<3;++j) {
    Poner(base,cam+4*j,publicada.ojo[j]);
    Poner(base,cam+16+4*j,publicada.objetivo[j]);
  }
  // 82082908 gira la vista con -giro: con el signo de la receta el horizonte salía al revés que en cine::Camara.
  Poner(base,cam+0x30,-publicada.giro);
  Poner(base,cam+0x34,publicada.fov);
  REX_STORE_U32(cam+0x38,REX_LOAD_U32(cam+0x38)|1u);
}

// Al copiar la cámara del dibujo la pelea ya va por el tic siguiente y Cuadro aún no ha pasado: el cuerpo y las luces
// salían un tic por delante de la vista y en cada corte se veía un fotograma con el plano anterior.
void Adelantar(uint8_t* base, uint32_t mgr) {
  for (int i=0;i<2;++i) {
    const auto& antes=publicada.lado[i];
    if (!antes.banco || !antes.banco->escena) continue;
    Escena e;
    Actualizar(base,mgr+2096+8240*uint32_t(i),e,i,antes,true);
    if (!e.camara) continue;
    std::copy(e.ojo,e.ojo+3,publicada.ojo);
    std::copy(e.objetivo,e.objetivo+3,publicada.objetivo);
    publicada.giro=e.giro;
    publicada.fov=e.fov;
    publicada.camara=true;
    return;
  }
}

// 820F4300 copia la camara activa antes de construir la vista de dibujo.
// En el salto 259 -> m1 las poses pueden ir por delante de publicada.
void VistaDefinitiva(uint8_t* base, bool dibujada) {
  if (!dibujada) {
    const uint32_t m=REX_LOAD_U32(dbz3::GA(0x823D6CF4));
    std::lock_guard lock(mutex);
    if (m) Adelantar(base,m);
    LenteDefinitiva(base,m);
  }
  if (!corteSPX || (dibujada && !trazar)) return;
  const uint32_t mgr=REX_LOAD_U32(dbz3::GA(0x823D6CF4));
  if (!mgr) return;
  std::lock_guard lock(mutex);
  for (uint32_t i=0;i<2;++i) {
    const auto& l=publicada.lado[i];
    if (!l.banco || l.banco->focos.empty() || (l.banco->tenaza && !RemateCargado())) continue;
    const uint32_t x=mgr+2096+8240*i, rival=mgr+2096+8240*(1-i);
    const uint32_t cod=REX_LOAD_U32(x+2928)&4095;
    const float f=F(base,x+3160);
    if (dibujada) {
      const auto p=Proyectar(base,mgr,x,true,publicada.detalle), q=Proyectar(base,mgr,rival,true);
      REXLOG_INFO("SDBHVISTA {} {} cod {} f {} actor {:.4f} {:.4f} {:.4f} rival {:.4f} {:.4f} {:.4f}",
                  i,l.pulso,cod,f,p.x,p.y,p.alto,q.x,q.y,q.alto);
      continue;
    }
    // Resolver m1 en el banco activo. El codigo depende de la tecnica.
    if (f!=0.f || l.banco->escena || !std::any_of(l.banco->codigos.begin(),l.banco->codigos.end(),
        [cod](const auto& t){ return t.codigo==cod && t.pista==2 && t.inicio==0; })) continue;
    Escena inicio;
    inicio.montaje=inicio.seguir_pose=true;
    inicio.ojo[2]=48.f;
    if (!Encuadrar(base,x,rival,2,inicio)) continue;
    const uint32_t cam=REX_LOAD_U32(mgr+0x264);
    if (cam<0x40000000u || cam>0xA0000000u-64) continue;
    for (uint32_t j=0;j<3;++j) {
      uint32_t a,b;
      std::memcpy(&a,&inicio.ojo[j],4);
      std::memcpy(&b,&inicio.objetivo[j],4);
      REX_STORE_U32(cam+4*j,a);
      REX_STORE_U32(cam+16+4*j,b);
    }
    REX_STORE_U32(cam+0x38,REX_LOAD_U32(cam+0x38)|1u);
    break;
  }
}

void Camara(uint8_t* base) {
  if (!REXCVAR_GET(dbz3_sdbh_escenas) && !MareaCargada() && !RemateCargado()) return;
  std::lock_guard lock(mutex);
  if (!publicada.camara || (publicada.camaraAR && !RemateCargado())) return;
  const uint32_t mgr=REX_LOAD_U32(dbz3::GA(0x823D6CF4));
  if (!mgr) return;
  cine::Camara(base,publicada.ojo,publicada.objetivo,publicada.giro);
  lente=publicada.fov;
  // Los emisores usan la vista de este corte, no la que acaba de sustituir.
  for (uint32_t i=0;i<2;++i) {
    auto& l=publicada.lado[i];
    // Apuntar al rival tal como se va a dibujar, y dejar el giro como estaba.
    const bool girar=l.pista==2 && l.banco && l.banco->escena && !girado[i].x;
    if (girar) Enfrentar(base,mgr+2096+8240*i,mgr+2096+8240*(1-i),int(i),false,l);
    l.con_vista=l.pista==2 && l.capa.valid();
    for (uint32_t k=0;l.con_vista && k<5;++k)
      for (uint32_t j=0;j<3;++j) {
        l.vista[k][j]=k==3 ? F(base,mgr+0x60+48+4*j) : 0.f;
        for (uint32_t m=0;m<3;++m)
          l.vista[k][j]+=F(base,mgr+0x60+16*m+4*j)*(k<4 ? F(base,mgr+2096+8240*i+16*k+4*m) : l.desvio[m]);
      }
    l.punto=Proyectar(base,mgr,mgr+2096+8240*i,publicada.seguir_pose);
    if (l.banco && (l.pista==2 || l.banco->accesorio) && !l.banco->manos.empty()) {
      const size_t j=2*l.forma+1<l.banco->manos.size() ? 2*l.forma : 0;
      l.mano=Proyectar(base,mgr,mgr+2096+8240*i,true,256+l.banco->manos[j]);
      l.izquierda=Proyectar(base,mgr,mgr+2096+8240*i,true,256+l.banco->manos[j+1]);
      l.destino=Proyectar(base,mgr,mgr+2096+8240*(1-i),true,1);
      if (trazar && l.pista==2) {
        if (publicada.vuelo>=0 || publicada.detalle==256)
          REXLOG_INFO("SDBHZOOM {} t {:.4f} talla {:.4f}",l.cuadro,publicada.vuelo,publicada.talla);
        const auto sujeto=publicada.detalle>256 ? Proyectar(base,mgr,mgr+2096+8240*i,true,publicada.detalle) : l.punto;
        REXLOG_INFO("SDBHPLANO {} actor {:.4f} {:.4f} {:.4f} manos {:.4f} {:.4f} {:.4f} {:.4f} rival {:.4f} {:.4f} {:.4f}",
          l.cuadro,sujeto.x,sujeto.y,sujeto.alto,l.mano.x,l.mano.y,l.izquierda.x,l.izquierda.y,
          l.destino.x,l.destino.y,l.destino.alto);
      }
    } else if (l.pista==2 && l.banco && l.banco->onda) {
      l.mano=Proyectar(base,mgr,mgr+2096+8240*i,true,11);
      l.destino=Proyectar(base,mgr,mgr+2096+8240*(1-i),true,1);
    }
    if (girar) Devolver(base,int(i));
  }
  dibujable=publicada;
}

// Efectos 3D de la escena: el archivo ya trae el orden, lo que tapan los cuerpos y los triángulos partidos para la perspectiva.
// ponytail: los tintes de cada luchador (Tic::tinte) no se pintan todavía; hacen falta en las definitivas de víctima teñida.
void DibujarCapa(ImDrawList* dl, rex::ui::ImmediateDrawer* dr, const CapaEscena& capa,
                 std::vector<std::unique_ptr<rex::ui::ImmediateTexture>>& tex, size_t& siguiente,
                 const Lado& l, float fov, ImVec2 origen, ImVec2 size) {
  const auto preparar=[&](size_t k) {
    const auto& t=capa.texturas[k];
    if (!tex[k]) tex[k]=dr->CreateTexture(t.w,t.h,rex::ui::ImmediateTextureFilter::kLinear,t.repite,t.rgba.data());
    return tex[k].get();
  };
  if (siguiente<tex.size()) preparar(siguiente++);  // una por presentación, sin tirón al empezar la escena
  if (!l.con_vista || l.cuadro>=capa.tics.size()) return;
  const auto& tic=capa.tics[l.cuadro];
  const float cx=origen.x+size.x*.5f, cy=origen.y+size.y*.5f, foco=-.5f/std::tan(fov*.5f)*size.y;
  bool suma=false;
  static std::vector<uint8_t> detras;
  for (uint32_t n=tic.lote;n<tic.lote+tic.lotes;++n) {
    const auto& lote=capa.lotes[n];
    auto* t=preparar(lote.tex);
    if (!t || !lote.ni || (dl->_VtxCurrentIdx+lote.nv>=65536 && !(dl->Flags & ImDrawListFlags_AllowVtxOffset))) continue;
    if (suma!=(lote.suma!=0)) {
      suma=lote.suma!=0;
      dl->AddCallback(suma ? rex::ui::kImDrawBlendAdditive : rex::ui::kImDrawBlendAlpha,nullptr);
    }
    dl->PushTextureID(reinterpret_cast<ImTextureID>(t));
    dl->PrimReserve(int(lote.ni),int(lote.nv));
    const auto primero=dl->_VtxCurrentIdx;
    detras.assign(lote.nv,0);
    for (uint32_t j=0;j<lote.nv;++j) {
      const auto& v=capa.vertices[lote.v0+j];
      float p[3];
      for (int k=0;k<3;++k)
        p[k]=l.vista[3][k]+(v.p[0]*l.vista[0][k]+v.p[1]*l.vista[1][k]+v.p[2]*l.vista[2][k])*capa.escala+v.peso/255.f*l.vista[4][k];
      detras[j]=!(p[2]<-.5f);
      const float f=detras[j] ? 0.f : foco/p[2];
      dl->PrimWriteVtx({cx+p[0]*f,cy-p[1]*f},{v.u/1024.f,v.v/1024.f},IM_COL32(v.c[0],v.c[1],v.c[2],v.c[3]));
    }
    for (uint32_t j=0;j<lote.ni;j+=3) {
      const auto* q=&capa.indices[lote.i0+j];
      const bool fuera=detras[q[0]] || detras[q[1]] || detras[q[2]];
      for (int k=0;k<3;++k) dl->PrimWriteIdx(ImDrawIdx(primero+q[fuera ? 0 : k]));
    }
    dl->PopTextureID();
  }
  if (suma) dl->AddCallback(rex::ui::kImDrawBlendAlpha,nullptr);
  if (tic.velo[3])
    dl->AddRectFilled(origen,{origen.x+size.x,origen.y+size.y},IM_COL32(tic.velo[0],tic.velo[1],tic.velo[2],tic.velo[3]));
}

void Dibujar(ImGuiIO& io) {
  struct Cache {
    Banco banco;
    Capa capa;
    std::vector<std::unique_ptr<rex::ui::ImmediateTexture>> tex, tex3d;
    size_t siguiente=0, siguiente3d=0;
  };
  static Cache cache[2];
  const bool ar=RemateCargado();
  if (!ar)
    for (auto& c : cache) if (c.banco && c.banco->tenaza) c=Cache{};
  if (!REXCVAR_GET(dbz3_sdbh_escenas) && !MareaCargada() && !ar) return;
  Escena e;
  { std::lock_guard lock(mutex); e=dibujable; }
  if (!ar)
    for (auto& l : e.lado) if (l.banco && l.banco->tenaza) l={};
  auto* dr=launcher::PreviewDrawer();
  if (!dr) return;
  const auto g=ingame::style::GuestImage(io);
  const auto size=g.Size();
  auto* dl=ImGui::GetBackgroundDrawList();
  dl->PushClipRect(g.p0,ImVec2(g.p0.x+size.x,g.p0.y+size.y),true);
  for (int i=0;i<2;++i) {
    const auto& l=e.lado[i];
    auto& c=cache[i];
    if (l.banco!=c.banco) {
      c=Cache{};
      c.banco=l.banco;
      if (l.banco) c.tex.resize(l.banco->imagenes.size());
    }
    if (!l.banco) continue;
    const bool montaje=l.pista==2 && !l.banco->titulo.empty();
    // Una subida por presentacion durante la entrada o la guardia. Ningun
    // acceso al dibujante desde el hilo de combate y sin decodificar en SPX.
    auto preparar=[&](size_t k) {
      auto& tex=c.tex[k];
      const auto& im=l.banco->imagenes[k];
      if (!tex) tex=dr->CreateTexture(im.w,im.h,rex::ui::ImmediateTextureFilter::kLinear,false,im.rgba.data());
      if (trazar && montaje) REXLOG_INFO("SDBHCARGA cuadro {} imagen {}",l.cuadro,k);
    };
    if (!montaje && !l.banco->titulo.empty()) {
      while (c.siguiente<l.banco->efectos.size()) {
        const auto& proximo=l.banco->efectos[c.siguiente++];
        if (proximo.pista==2 && !c.tex[proximo.imagen]) {
          preparar(proximo.imagen);
          break;
        }
      }
    }
    if (!c.capa && (c.capa=Lista(l.capa))) c.tex3d.resize(c.capa->texturas.size());
    if (c.capa) DibujarCapa(dl,dr,*c.capa,c.tex3d,c.siguiente3d,l,e.fov,g.p0,size);
    if (trazar && montaje && l.banco->accesorio && l.cuadro<10) {
      // Una pausa del juego puede dejar al presentador repitiendo el contacto.
      static uint32_t anterior[2]{}, repeticiones[2]{};
      if (anterior[i]!=l.pulso) repeticiones[i]=0;
      anterior[i]=l.pulso;
      if (++repeticiones[i]==6)
        REXLOG_INFO("SDBHREPETIDO lado {} cuadro {} pulso {}",i,l.cuadro,l.pulso);
    }
    for (size_t j=0;j<l.banco->efectos.size();++j) {
      const auto& fx=l.banco->efectos[j];
      const bool halo=fx.clase==0;
      const bool accesorio=fx.pista==2 && j<l.banco->anclas.size() && l.banco->anclas[j]==10;
      // Los fotogramas de agarre extremos cubren reposo, entrada y salida.
      const auto cuadro=accesorio ? std::clamp(l.cuadro,32u,123u) : l.cuadro;
      if (halo ? (fx.pista!=3+l.forma || e.camara) :
          ((!accesorio && fx.pista!=l.pista) || cuadro<fx.inicio || cuadro>=fx.fin)) continue;
      const bool onda=fx.pista==2 && l.banco->onda;
      auto p=onda && l.mano.alto ? l.mano : l.punto;
      const auto q=(onda || montaje) && l.destino.alto ? l.destino : e.lado[1-i].punto;
      const int ancla=montaje ? l.banco->anclas[j] : 0;
      const float t=float((halo ? l.pulso : cuadro-fx.inicio)%fx.vida)/float(fx.vida);
      if ((ancla>=2 && ancla<=8) || ancla==11) {
        const auto d=l.mano.alto ? l.mano : l.punto;
        const auto iz=l.izquierda.alto ? l.izquierda : l.punto;
        auto entre=[](Punto a, Punto b, float u) -> Punto {
          return {std::lerp(a.x,b.x,u),std::lerp(a.y,b.y,u),std::lerp(a.alto,b.alto,u)};
        };
        p=ancla==2 || ancla==5 || ancla==11 ? d : ancla==3 || ancla==6 ? iz : entre(d,iz,.5f);
        if (((ancla>=5 && ancla<=7) || ancla==11) && p.alto && q.alto) {
          const float avance=fx.vida>1 ? float(l.cuadro-fx.inicio)/float(fx.vida-1) : 1.f;
          p=entre(p,q,avance);
          // Hombros opuestos en el ataque doble: no fundir las dos bolas
          // en una sola al ver las manos de perfil durante el viaje.
          if (ancla==5 || ancla==6) p.y+=(ancla==5 ? -.24f : .24f)*p.alto*4.f*avance*(1.f-avance);
        }
      }
      if (trazar && e.vuelo>=0 && (ancla==7 || ancla==11))
        REXLOG_INFO("SDBHVIAJE {} centro {:.4f} {:.4f} alto {:.4f}",cuadro,p.x,p.y,p.alto);
      if (accesorio) p=l.mano;
      if (fx.clase==2 || ancla==12) p=q;
      if (!p.alto || ((onda || montaje) && fx.clase==3 && !q.alto)) continue;
      auto& tex=c.tex[fx.imagen];
      const auto& im=l.banco->imagenes[fx.imagen];
      if (!tex) preparar(fx.imagen);
      if (!tex) continue;
      const float alto=p.alto*size.y*fx.escala;
      const float cx=g.p0.x+size.x*.5f, cy=g.p0.y+size.y*.5f;
      const float x=cx+p.x*size.y, y=cy+p.y*size.y;
      const float a=accesorio ? 1.f : montaje ? std::min(1.f,(1.f-t)*6.f) : halo ? .28f : onda && fx.clase==3 ? .95f : .19f;
      const ImU32 color=(fx.color&0xffffffu) | (uint32_t(float(fx.color>>24)*a)<<24);
      const auto id=reinterpret_cast<ImTextureID>(tex.get());
      if (ancla==12) {
        // AZT HD de rayos radiales. Mantener el claro de la textura sobre el
        // torso y llevar las puntas hasta los bordes sin ocultar al luchador.
        const float altoF=size.y*fx.escala*(.94f+.08f*t);
        const float anchoF=altoF*size.x/size.y;
        const float u=std::clamp(x,cx-size.x*.13f,cx+size.x*.13f);
        const float v=std::clamp(y,cy-size.y*.12f,cy+size.y*.12f);
        dl->AddImage(id,{u-anchoF,v-altoF},{u+anchoF,v+altoF},{0,0},{1,1},color);
        if (trazar && cuadro==fx.inicio) REXLOG_INFO("SDBHFONDO {} AZT {}",cuadro,fx.imagen);
      } else if (ancla==11) {
        // Arco del tajo. Conservar la textura del emisor de Heroes como halo,
        // sin dibujar otra espada encima del modelo.
        const float r=alto*.44f;
        const float dir=q.x>=l.mano.x ? 1.f : -1.f;
        constexpr int pasos=24;
        auto nodo=[&](int k, float u) {
          const float v=2.f*k/pasos-1.f, ancho=1.f-v*v;
          return ImVec2(x+dir*r*(ancho*(.36f+u)-.32f-.16f*v),y+r*v);
        };
        // Proyectar también el halo sobre el arco y cerrarlo en las puntas.
        for (int k=0;k<pasos;++k) {
          const float v0=float(k)/pasos, v1=float(k+1)/pasos;
          dl->AddImageQuad(id,nodo(k,-.54f),nodo(k,.40f),nodo(k+1,.40f),nodo(k+1,-.54f),
                           {0,v0},{1,v0},{1,v1},{0,v1},color);
        }
        for (int capa=0;capa<2;++capa) {
          const float w=capa ? .032f : .115f;
          for (int k=0;k<pasos;++k)
            dl->AddQuadFilled(nodo(k,-w),nodo(k,w),nodo(k+1,w),nodo(k+1,-w),
                              (color&0xff000000u) | (capa ? 0x00dfffffu : 0x00362cffu));
        }
        if (trazar)
          REXLOG_INFO("SDBHTAJO {} centro {:.4f} {:.4f} radio {:.4f}",l.cuadro,p.x,p.y,r/size.y);
      } else if (fx.clase==3 && q.alto) {
        // En las ondas DM2 la vida de la banda mide el viaje hasta el
        // impacto, no un ciclo de textura. Sostenerla hasta el corte.
        const float avance=montaje ? std::min(1.f,t*1.6f) : onda ? std::min(1.f,float(l.cuadro-fx.inicio)/float(fx.vida)) : 1.f;
        const float u=std::lerp(x,cx+q.x*size.y,avance), v=std::lerp(y,cy+q.y*size.y,avance);
        const float k=alto*.18f/std::max(1.f,std::hypot(u-x,v-y));
        const ImVec2 d((y-v)*k,(u-x)*k);
        dl->AddImageQuad(id,{x-d.x,y-d.y},{u-d.x,v-d.y},{u+d.x,v+d.y},{x+d.x,y+d.y},
                         {0,0},{1,0},{1,1},{0,1},color);
      } else if (halo) {
        // Dos bordes para no tapar el centro del modelo. El EMP original puede usar un atlas de dos celdas.
        for (int lado : {-1,1}) {
          const float borde=x+float(lado)*alto*.24f;
          const float v0=im.w==im.h*2 ? (t<.5f ? 0.f : .5f) : 0.f;
          const float v1=v0+(im.w==im.h*2 ? .5f : 1.f);
          dl->AddImage(id,{borde-alto*.23f,y-alto*(.68f+t*.17f)},{borde+alto*.23f,y+alto*.56f},
                       {lado<0?v0:v1,0},{lado<0?v1:v0,1},color);
        }
      } else {
        const float r=alto*(accesorio ? .47f : montaje ? (ancla==1 ? .24f+.43f*t : .42f+.08f*t) : .3f+t*.25f);
        const float ry=ancla==9 ? 2.f*r : r;
        dl->AddImage(id,{x-r,y-ry},{x+r,y+ry},{0,0},{1,1},color);
        if (accesorio && trazar)
          REXLOG_INFO("SDBHACCESORIO {} {} {} {:.4f} {:.4f} {:.4f} hud {}",i,l.pista,l.cuadro,
                      p.x,p.y,r/size.y,dbz3::combate::HudNativoVisible());
      }
    }
    // Las escenas con capa 3D llevan la barra nativa con el nombre: no repetirlo.
    if (montaje && l.cuadro<72 && !l.banco->accesorio && l.banco->capa.empty()) {
      const float tam=size.y*.047f, x=g.p0.x+size.x*.055f, y=g.p0.y+size.y*.76f;
      const auto* titulo=l.banco->titulo.c_str();
      const int alfa=std::min(255,24*int(72-l.cuadro));
      dl->AddText(ImGui::GetFont(),tam,{x+2,y+2},IM_COL32(0,0,0,alfa),titulo);
      dl->AddText(ImGui::GetFont(),tam,{x,y},IM_COL32(255,243,173,alfa),titulo);
    }
  }
  dl->PopClipRect();
}
} // namespace dbz3::sdbh
