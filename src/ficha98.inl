// Incluido desde campaigns.cpp. El hilo guest es el unico escritor.
#include "ficha98.h"
#include "ficha98_store.h"
#include "cac/cac.h"
#include <imgui.h>
#include <fmt/format.h>
#include <rex/system/kernel_state.h>
#include <rex/ui/imgui_dialog.h>
#include "launcher/launcher_state.h"
#include "launcher/ui_kit.h"
#include "ingame/game_style.h"
#include <cmath>
#include <cfloat>

namespace dbz3 { bool GameDimmed(); bool OverlayOpen(); }
namespace dbz3::ficha98 {
namespace {
constexpr uint32_t arena = 0x82456490u;  // 0x82456480 + 16 en US y EU
Partida partida{};
fs::path carpeta;
fs::path Perfil() {
  const auto* perfil=REX_KERNEL_STATE()->user_profile();
  if (!perfil) return {};
  // Viaja con la carpeta de la partida. El archivo data.bin no se modifica.
  return settings::UserDataRoot()/fmt::format("{:016X}",perfil->xuid())/"4E4D0856"/"00000001"/"DBZ3";
}
Tabla filas;
bool bloqueada=false, pendiente=false;
Personaje pelea, jugadorArena, panel;
int casPelea=-1, casArena=-1, casPanel=-1;
bool peleaWi=false;
std::mutex rotuloMu;
std::string rotulo;
void Ocultar() {
  std::lock_guard lock(rotuloMu);
  rotulo.clear();
}
void Limpiar() {
  filas.clear();
  partida={};
  carpeta.clear();
  bloqueada=pendiente=false;
  pelea=jugadorArena=panel={};
  casPelea=casArena=casPanel=-1;
  Ocultar();
}
Partida Marca(const uint8_t* src) {
  Partida p{};
  std::memcpy(p.data(),src,p.size());
  return p;
}
void Cargar(const Partida& p) {
  Limpiar();
  partida=p;
  carpeta=Perfil();
  if (!Identificada(p) || carpeta.empty()) {
    REXLOG_WARN("dbz3 fichas Z: sin partida identificada, solo memoria");
    return;
  }
  auto archivo=ArchivoDe(carpeta,p);
  const auto estado=archivo.Abrir(filas);
  bloqueada=estado==Estado::Danado;
  pendiente=estado==Estado::Recuperado;
  if (bloqueada) REXLOG_WARN("dbz3 fichas Z: ambos archivos ilegibles, se conservan {}",archivo.ruta.string());
  if (pendiente) REXLOG_WARN("dbz3 fichas Z: recuperada copia anterior {}",archivo.ruta.string());
  REXLOG_INFO("dbz3 fichas Z: cargadas {} filas, partida {}",filas.size(),Hex(p));
}
void Escribir() {
  if (!pendiente || bloqueada || !Identificada(partida) || carpeta.empty() || carpeta!=Perfil()) return;
  // No crear un contenedor nativo por delante de XamContentCreate.
  std::error_code ec;
  if (!fs::is_regular_file(carpeta/"data.bin",ec) || ec) return;
  const auto archivo=ArchivoDe(carpeta,partida);
  if (archivo.Guardar(filas)) {
    pendiente=false;
    REXLOG_INFO("dbz3 fichas Z: guardadas {} filas, partida {}",filas.size(),Hex(partida));
  }
  else REXLOG_WARN("dbz3 fichas Z: fallo al guardar {}, pendiente de reintento",archivo.ruta.string());
}
Fila Datos(const Personaje& q) {
  auto it=filas.find(q.clave);
  return it==filas.end()?Fila{}:it->second;
}
void Confirmar(const Personaje& q, const Fila& r) {
  if (!q) return;
  if (bloqueada || !Valida(r)) {
    REXLOG_WARN("dbz3 fichas Z: no se puede actualizar {}. Comprobar archivo y limites",q.clave);
    return;
  }
  if (r!=Datos(q)) {
    filas[q.clave]=r;
    pendiente=true;
    REXLOG_INFO("dbz3 fichas Z: {} nivel {} puntos {}/{}/{}/{}/{}/{}/{} exp {}",q.clave,
        int(r[0]),int(r[1]),int(r[2]),int(r[3]),int(r[4]),int(r[5]),int(r[6]),int(r[7]),
        (uint32_t(r[8])<<24)|(uint32_t(r[9])<<16)|(uint32_t(r[10])<<8)|r[11]);
  }
  Escribir();
}
Personaje Identidad(int id) {
  if (id<0 || id>=64) return {};
  if (id==heroe::IdHeroeCargado()) {
    if (id!=heroe::IdPropio()) return {};
    const int n=cac::SlotActivo();
    if (n>=0 && n<cac::NumSlots()) {
      const auto& h=cac::Slot(n);
      if (!h.id.empty()) return {"cac/"+h.id,heroe::NombreMostrado(),id};
    }
    return {};
  }
  return DelRoster(id);
}
Personaje Actual(int slot) {
  if (slot<0 || slot>=38) return {};
  if (whatif::Activa()) return Identidad(whatif::Luchador(slot));
  auto it=campaigns::g_slot_fighter.find(slot);
  if (it==campaigns::g_slot_fighter.end()) {
    // Solo si ese ID tiene entrada de personaje en roster.toml.
    if (campaigns::g_extra_slots.count(slot))
      return Identidad(slot+(slot<22?0:slot<26?5:6));
    return {};
  }
  return Identidad(it->second==63 ? heroe::IdPropio() : int(it->second));
}
int Casilla(uint8_t* base) { return REX_LOAD_U8(dbz3::GA(0x824A58A0)); }
uint8_t* Bloque(uint8_t* base,int slot) { return base+dbz3::GA(0x8247A9B0)+128+4624*slot; }
Personaje Historia(int slot) {
  return casPelea==slot && peleaWi==whatif::Activa() ? pelea : Actual(slot);
}
void Olvidar() { casPelea=-1; pelea={}; }
// El prestamo solo abarca una llamada. No se toca la copia destinada a la partida,
// ni las capsulas, el guion, las marcas o el traje. Admite llamadas anidadas.
struct LecturaDU {
  uint8_t* ptr=nullptr;
  Fila anterior{};
  explicit LecturaDU(uint8_t* base,bool combate=false) {
    const int slot=Casilla(base);
    if (slot>=38) return;
    if (combate) {
      casPelea=slot;
      peleaWi=whatif::Activa();
      pelea=Actual(slot);
    }
    const auto q=Historia(slot);
    if (!q) return;
    ptr=Bloque(base,slot);
    anterior=LeerDU(ptr);
    PonerDU(ptr,Datos(q));
  }
  ~LecturaDU() { if (ptr) PonerDU(ptr,anterior); }
};
class Nombre final : public rex::ui::ImGuiDialog {
 public:
  explicit Nombre(rex::ui::ImGuiDrawer* d) : ImGuiDialog(d) {}
 protected:
  void OnDraw(ImGuiIO& io) override {
    std::string texto;
    { std::lock_guard lock(rotuloMu); texto=rotulo; }
    if (texto.empty() || dbz3::GameDimmed() || dbz3::OverlayOpen()) return;
    namespace S=dbz3::ingame::style;
    auto a=S::GameArea(io);
    auto* dl=ImGui::GetForegroundDrawList();
    auto* font=launcher::ui::GetFonts().menu;
    if (!font) font=ImGui::GetFont();
    const float tam=S::MenuTextFitSize(63*a.s,texto.c_str(),660*a.s);
    const auto ext=font->CalcTextSizeA(tam,FLT_MAX,0,texto.c_str());
    const auto der=a.At(1125,60);
    const ImVec2 pos(der.x-ext.x,der.y-ext.y*.5f);
    for (int j=0;j<2;++j) for (int i=0;i<16;++i) {
      float r=(j?4.5f:6.5f)*a.s, ang=i*.39269908f;
      dl->AddText(font,tam,{pos.x+r*std::cos(ang),pos.y+r*std::sin(ang)},
          j?IM_COL32(0,5,12,255):IM_COL32(220,229,248,255),texto.c_str());
    }
    dl->AddText(font,tam,pos,IM_COL32(30,148,207,255),texto.c_str());
  }
};
bool Rotulo(uint8_t* base,uint32_t bank,int id) {
  if (!bank || !panel || panel.nombre.empty() || id!=27+casPanel) return false;
  const auto n=REX_LOAD_U32(bank+16);
  if (n!=65 && n!=68) return false;
  static bool pedido=false;
  if (!std::exchange(pedido,true)) launcher::DeferUi([] {
    auto* rt=rex::Runtime::instance();
    if (rt && rt->imgui_drawer()) new Nombre(rt->imgui_drawer());
  });
  std::lock_guard lock(rotuloMu);
  rotulo=panel.nombre;
  return true;
}
} // namespace

void Panel(uint8_t* base,uint32_t ficha) {
  Ocultar();
  panel={};
  casPanel=-1;
  if (!ficha) return;
  const int modo=REX_LOAD_U8(dbz3::GA(0x824BA110)+1);
  const int slot=base[ficha+1];
  if (slot>=38 || net::Session::Get().active()) return;
  if (modo==1 && slot==Casilla(base)) panel=Historia(slot);
  if (modo==6 && slot==casArena) panel=jugadorArena;
  if (!panel) return;
  casPanel=slot;
  // El reparto opera directamente con los doce bytes del registro temporal.
  std::memcpy(base+ficha+4,Datos(panel).data(),12);
  REXLOG_INFO("dbz3 fichas Z: panel {} modo {} casilla {} nombre {}",panel.clave,modo,slot,panel.nombre);
}
bool Seleccion(uint8_t* base,uint32_t datos,uint32_t slot,int guest,uint8_t* original) {
  if ((datos!=arena && datos!=arena+4448) || slot>=38 || REX_LOAD_U8(dbz3::GA(0x824BA110)+1)!=6) return false;
  auto q=Identidad(guest);
  if (!q) return false;
  auto* p=base+datos+600+12*slot;
  std::memcpy(original,p,12);
  std::memcpy(p,Datos(q).data(),12);
  return true;
}
void Cursor(uint8_t* base,uint32_t datos,int guest) {
  if ((datos!=arena && datos!=arena+4448) || REX_LOAD_U8(dbz3::GA(0x824BA110)+1)!=6) return;
  if (auto q=Identidad(guest)) std::memcpy(base+datos+4420,Datos(q).data(),12);
}
// Tras PickedCellFor y los relevos del guion ya se conoce el ID real de cada lado.
// Las dos tablas son las de 82179608 y 8215B760, en las mismas direcciones en US/EU.
void Combate(uint8_t* base,uint32_t sel,bool historia) {
  const bool dragon=sel==uint32_t(dbz3::GA(0x8245EFC0)) && REX_LOAD_U8(dbz3::GA(0x824BA110)+1)==6;
  if (!sel || (!historia && !dragon)) return;
  for (uint32_t k=0;k<2;++k) {
    const uint32_t rec=sel+16+80*k;
    auto q=Identidad(REX_LOAD_U16(rec+16));
    if (k==0 && dragon) {
      casArena=int(base[arena+4416]);
      jugadorArena=q;
      if (q) std::memcpy(base+arena+4420,Datos(q).data(),12);
    }
    if (k==0 && historia && q) {
      casPelea=Casilla(base);
      peleaWi=whatif::Activa();
      pelea=q;
    }
    if (!q) continue;
    const auto r=Datos(q);
    // En historia el guion fija al enemigo y las condiciones especiales de vida.
    // 8215B760 ya ha aplicado las seis columnas de DU al jugador. La CPU usa
    // el septimo atributo de Arena. Un enemigo sin progreso conserva su guion.
    if (historia && k==1 && !filas.count(q.clave)) continue;
    if (dragon || k==1) {
      auto valor=[&](uint32_t j) {
        return REX_LOAD_U16(0x823725B0u+44*j+2*uint32_t(r[1+j]));
      };
      const uint32_t hp=3000+uint32_t(valor(0));
      REX_STORE_U32(rec+36,hp);
      REX_STORE_U32(rec+40,hp);
      REX_STORE_U16(rec+68,valor(2));
      REX_STORE_U16(rec+70,valor(3));
      REX_STORE_U16(rec+72,valor(4));
      REX_STORE_U16(rec+74,valor(1));
      REX_STORE_U16(rec+76,valor(5));
      REX_STORE_U16(rec+28,valor(6));
    }
    REXLOG_INFO("dbz3 fichas Z: combate {} lado {} {} nivel {} vida {} ataque {} cpu {}",
        dragon?"Arena":"DU",k,q.clave,int(r[0]),REX_LOAD_U32(rec+36),REX_LOAD_U16(rec+68),REX_LOAD_U16(rec+28));
  }
}
} // namespace dbz3::ficha98
