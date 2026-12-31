// dbz3 - Ver game_style.h. Medidas tomadas de capturas del menu de Duelo a 1600x900 (area 4:3
// de 1200x900 desde x=200): marco 320..885 x 150..580, filas cada 82 px, bocadillo abajo.
#include "game_style.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string_view>
#include <thread>
#include <unordered_set>
#include <mutex>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <rex/hash.h>
#include <rex/logging.h>
#include <rex/cvar.h>
#include <rex/ui/image_decode.h>
#include <rex/ui/immediate_drawer.h>
#include <rex/ui/overlay/quick_menu.h>
#include <imgui_internal.h>   // FindWindowByName: el menu F1

#include "../launcher/i18n.h"
#include "../launcher/launcher_state.h"
#include "../launcher/settings.h"   // S1-F06: AspectMode (GuestImage)

namespace dbz3::i18n {
void PonerTeclas(const char* (*f)(const char*));   // i18n.cpp
}
#include "../launcher/ui_kit.h"
#include "../mods.h"
#include "../region.h"
#include "../roster_ext.h"
#include "hud_forma.h"
#include "iconos_mando.h"
#ifndef _WIN32
#include "iconos_sdl.h"
#endif
#include "iconos_texturas_tabla.h"
#include "native_ui.h"
#include <rex/input/input_system.h>
#include <rex/runtime.h>
#ifdef _WIN32
#include <Xinput.h>   // despues de rex/input: sus macros XINPUT_* chocan con los enum del SDK
#endif

REXCVAR_DECLARE(bool, dbz3_ui_side_borders);   // launcher/settings.cpp; lectura directa en cada fondo pintado

// C4/PLT02 (#35): "ultraancho" para las pantallas propias (Duelo/HUB/TAG TEAM).
// El juego dibuja 16:9 (1280x720); en 21:9/32:9 el presentador deja bandas a los
// lados. Con `dbz3_ui_ultraancho`, los fondos y las tiras de esas pantallas usan
// TODO el ancho de la ventana; la imagen 3D y el HUD siguen en su 16:9, que es lo
// que dibuja el guest. Apagado por defecto.
REXCVAR_DEFINE_BOOL(dbz3_ui_ultraancho, false, "DBZ3/Video",
                    "Own screens fill the extra width on 21:9/32:9 (off = keep 16:9)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// POST/SDK-01-borde: sin "Bordes dorados", el SDK oculta las tiras de los menus del juego (textura "borde" de
// data_usi y la greca). Con esto los menus del juego las conservan como en el original; nuestras pantallas
// siguen llenando la ventana. Lo lee rexgpu-xenos (dbz3_texture_pack.cpp) una vez al arrancar; con una rexgpu sin
// ese parche no hace nada. Encendido de serie (12/11, probado 16:9, 4:3 y con el pack HD).
REXCVAR_DEFINE_BOOL(dbz3_ui_borde_nativo, true, "DBZ3/Video",
                    "Keep the game's own menu side strip when golden borders are off (needs restart)");

namespace dbz3::ingame::style {
namespace {

ImFont* MenuFont() {
  const auto& f = dbz3::launcher::ui::GetFonts();
  return f.menu ? f.menu : ImGui::GetFont();
}

// Nueve trozos: las esquinas (m px de la textura) no se deforman; k = px de pantalla por px de textura.
// top_mid (x0, x1 px de la textura, opcional): tramo del borde de arriba que se estira en vez del entero.
void NineSlice(ImDrawList* dl, const Pic& p, ImVec4 src, float m, ImVec2 q0, ImVec2 q1, float k,
               ImU32 tint = IM_COL32_WHITE, ImVec2 top_mid = ImVec2(0, 0)) {
  const float xs[4] = {q0.x, q0.x + m * k, q1.x - m * k, q1.x}, ys[4] = {q0.y, q0.y + m * k, q1.y - m * k, q1.y};
  const float us[4] = {src.x / p.w, (src.x + m) / p.w, (src.z - m) / p.w, src.z / p.w};
  const float vs[4] = {src.y / p.h, (src.y + m) / p.h, (src.w - m) / p.h, src.w / p.h};
  for (int j = 0; j < 3; ++j)
    for (int i = 0; i < 3; ++i) {
      const bool clean = j == 0 && i == 1 && top_mid.y > top_mid.x;
      dl->AddImage(p.tex, ImVec2(xs[i], ys[j]), ImVec2(xs[i + 1], ys[j + 1]),
                   ImVec2(clean ? top_mid.x / p.w : us[i], vs[j]), ImVec2(clean ? top_mid.y / p.w : us[i + 1], vs[j + 1]),
                   tint);
    }
}

// Botones escritos dentro de una frase ("A: aplicar", "Pulsa B..."): con mando se ve su icono, como en las barras.
struct IconoTexto { size_t pos; std::string boton; };
std::string ConIconos(ImFont* font, const char* s, std::vector<IconoTexto>& iconos);
void PintarIconos(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const std::string& t, size_t ini, size_t fin,
                  const std::vector<IconoTexto>& iconos);

// Texto con perfil y relleno en dos tonos (arriba/abajo), como las letras del juego.
void OutlinedText(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const char* text, ImU32 top,
                  ImU32 bottom, ImU32 outline, float thick) {
  const ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0, text);
  const int steps = 12;
  for (int i = 0; i < steps; ++i) {
    const float a = 6.2831853f * float(i) / steps;
    dl->AddText(font, size, ImVec2(pos.x + std::cos(a) * thick, pos.y + std::sin(a) * thick), outline, text);
  }
  const float mid = pos.y + ts.y * 0.52f;
  dl->PushClipRect(ImVec2(pos.x - 4, pos.y - 4), ImVec2(pos.x + ts.x + 4, mid), true);
  dl->AddText(font, size, pos, top, text);
  dl->PopClipRect();
  dl->PushClipRect(ImVec2(pos.x - 4, mid), ImVec2(pos.x + ts.x + 4, pos.y + ts.y + 4), true);
  dl->AddText(font, size, pos, bottom, text);
  dl->PopClipRect();
}

}  // namespace

Imagen GuestImage(const ImGuiIO& io) {
  const float W = io.DisplaySize.x, H = io.DisplaySize.y;
  Imagen g{ImVec2(0, 0), ImVec2(W, H)};
  if (W <= 0 || H <= 0) return g;
  static int cuadro = -1;   // se lee una vez por cuadro (se puede cambiar en el menu F1)
  static bool estirar = false;
  if (cuadro != ImGui::GetFrameCount()) {
    cuadro = ImGui::GetFrameCount();
    estirar = dbz3::settings::AspectMode() == "stretch";
  }
  if (estirar) return g;
  // S5-I1 (issue #29): con la resolucion baja (480p) el juego dibuja 640x480 (4:3), no 16:9
  static const bool baja = dbz3::settings::LowResEnabled();
  const float an = baja ? 4.0f : 16.0f, al = baja ? 3.0f : 9.0f;
  if (W * al > H * an) {   // mas ancha que la imagen: bandas a los lados
    const float w = H * an / al;
    g.p0.x = (W - w) * 0.5f;
    g.p1.x = g.p0.x + w;
  } else {                      // mas alta: bandas arriba y abajo
    const float h = W * al / an;
    g.p0.y = (H - h) * 0.5f;
    g.p1.y = g.p0.y + h;
  }
  return g;
}

bool UltraAncho() { return REXCVAR_GET(dbz3_ui_ultraancho); }

// Rectangulo que ocupan los fondos y las tiras laterales. Igual que la imagen del
// juego salvo en 21:9/32:9 con el ajuste encendido, que llega a los bordes.
Imagen ImagenFondo(const ImGuiIO& io) {
  Imagen g = GuestImage(io);
  if (!UltraAncho()) return g;
  const ImVec2 ds = io.DisplaySize;
  if (ds.x > ds.y * 16.0f / 9.0f + 0.5f) {
    g.p0.x = 0;
    g.p1.x = ds.x;
  }
  return g;
}

Area GameArea(const ImGuiIO& io) {
  // S1-F06: el area 4:3 de los menus del juego es el centro de su imagen 16:9 (3/4 del ancho, todo el alto)
  Area a;
  const Imagen g = GuestImage(io);
  const ImVec2 sz = g.Size();
  float h = sz.y, w = h * 4.0f / 3.0f;
  if (w > sz.x) {   // solo con "stretch" en una ventana mas alta que 4:3: que quepa a lo ancho
    w = sz.x;
    h = w * 0.75f;
  }
  a.p0 = ImVec2(g.p0.x + (sz.x - w) * 0.5f, g.p0.y + (sz.y - h) * 0.5f);
  a.p1 = ImVec2(a.p0.x + w, a.p0.y + h);
  a.s = h / 900.0f;
  return a;
}

namespace {
struct HojaCaras {
  std::array<std::unique_ptr<rex::ui::ImmediateTexture>, 8> formas;
  std::unique_ptr<rex::ui::ImmediateTexture> cabeza;   // 120x120 centrada en los ojos (caras_cab, caras_rec)
};
Pic DeTex(const std::unique_ptr<rex::ui::ImmediateTexture>& t, float w, float h) {
  return t ? Pic{reinterpret_cast<ImTextureID>(t.get()), w, h} : Pic{};
}
const HojaCaras* LeerHoja(int fid) {
  static std::map<int, HojaCaras> cache;
  auto* drawer = dbz3::launcher::PreviewDrawer();
  if (fid <= 0 || !drawer) return nullptr;
  auto [it, nueva] = cache.try_emplace(fid);
  if (!nueva) return &it->second;
  // el montador guarda las entradas comunes en us para las dos regiones
  auto bytes = native_ui::LeerBancoHud(dbz3::ModsRoot() / "_roster/us/data_cmn.afs" / std::to_string(fid) / "geom.bin", 4u << 20);
  if (bytes.empty()) {
    bytes = native_ui::LeerEntrada(dbz3::HostDataRoot() / (dbz3::settings::Region() == "eu" ? "eu" : "us") / "data_cmn.afs", fid);
    bytes.erase(bytes.begin(), std::search(bytes.begin(), bytes.end(), "#AZT", "#AZT" + 4));
  }
  int n = 0;
  for (int f = 0; f < 8; ++f) {
    const auto dds = native_ui::FormaHud(bytes, f);
    native_ui::Image im;
    if (dds.empty() || !native_ui::DecodificarDds(dds, im) || im.w != 256 || im.h != 128) continue;
    auto sube = [&](const native_ui::Image& i) {
      return drawer->CreateTexture(uint32_t(i.w), uint32_t(i.h), rex::ui::ImmediateTextureFilter::kLinear, false, i.rgba.data());
    };
    it->second.formas[size_t(f)] = sube(im);
    if (!n++) it->second.cabeza = sube(native_ui::Cabeza(im));
  }
  if (!n) REXLOG_WARN("dbz3 estilo: hoja de caras {} ilegible: sin cara", fid);
  return &it->second;
}
// caras/<id>[/f<n>], caras_rec/<id> y caras_cab/<id> de un personaje anadido (ID logico o plaza: la plaza cambia de dueno, asi que
// se resuelve cada vez y no se guarda por nombre)
Pic CaraAnadido(const char* name) {
  if (std::strncmp(name, "caras", 5)) return {};
  int id = -1, forma = 0;
  const bool entera = std::sscanf(name, "caras/%d/f%d", &id, &forma) >= 1;
  if (!entera && std::sscanf(name, "caras_rec/%d", &id) != 1 && std::sscanf(name, "caras_cab/%d", &id) != 1) return {};
  const int fid = dbz3::roster::HudFace(id);
  if (fid <= 0) return {};
  if (entera) return CaraHoja(fid, forma);
  const HojaCaras* h = LeerHoja(fid);
  return h ? DeTex(h->cabeza, 120, 120) : Pic{};
}
}  // namespace

Pic CaraHoja(int fid, int forma) {
  const HojaCaras* h = LeerHoja(fid);
  if (!h) return {};
  if (forma > 0 && forma < 8 && h->formas[size_t(forma)]) return DeTex(h->formas[size_t(forma)], 256, 128);
  for (const auto& t : h->formas)   // las hojas de fusion empiezan en la 2 o la 3
    if (t) return DeTex(t, 256, 128);
  return {};
}

void DibujarCara(ImDrawList* dl, ImTextureID cara, ImVec2 a, ImVec2 b, bool espejo, ImU32 tinte) {
  if (!cara || b.y <= a.y) return;
  constexpr float kAlto = 84, kY = 8, kOjos = 96;   // de la coronilla a la barbilla; ojos centrados
  const float medio = kAlto * (b.x - a.x) / (b.y - a.y) * 0.5f;
  float u0 = (kOjos - medio) / 256, u1 = (kOjos + medio) / 256;
  if (espejo) std::swap(u0, u1);
  dl->AddImage(cara, a, b, ImVec2(u0, kY / 128), ImVec2(u1, (kY + kAlto) / 128), tinte);
}

// Imágenes de serie antiguas, tal como estaban en las dos ediciones (el ZIP publico recomprimia los PNG).
// No se borra nada al actualizar. Un pack o cualquier imagen distinta conserva la prioridad.
static bool ImagenAnterior(const std::vector<uint8_t>& datos) {
  switch (XXH3_64bits(datos.data(), datos.size())) {
    case 0xe40076775bfda343ull: case 0x0661c88991d97871ull:  // HUB
    case 0x7f3ce5ab6ee48472ull: case 0x0686e4d8e9ec0904ull:  // diario
    case 0xd5091dc314c32edcull: case 0xc2a51e5105e6f61cull:  // Kami
    case 0x2811ec01ac58a577ull: case 0xc710450aba41e562ull:  // online
    case 0xc7cd8484e6da1e8bull:  // hub/ranking_cabecera
    case 0x6e213073dc88bba6ull:  // hub/ranking_cabecera
    case 0x49fa303feb753b34ull:  // hub/ranking_avatares
    case 0x2757296b92efbb17ull:  // tac_casilla
    case 0x669e0eb2f24ae9abull:  // tac_casilla
    case 0x7dcb91a187065a91ull:  // tac_zenis
    case 0xb2e410a8bcd416e1ull:  // tac_zenis
    case 0x587da6612444eea4ull:  // modo_tactics
    case 0x2d89cea38c6b5061ull:  // modo_tactics
    case 0x752abf8f7c758756ull:  // tac_carta_v2_1
    case 0x45c7426d3bdb023bull:  // tac_carta_v2_1
    case 0xe50d5935f4462e9eull:  // tac_carta_v2_2
    case 0x9eed21da0f167a8aull:  // tac_carta_v2_2
    case 0xe0a51ef9e614c61bull:  // tac_carta_v2_3
    case 0xe04ceab0ff67bd36ull:  // tac_carta_v2_3
    case 0xc0a289a361f9f826ull:  // tac_carta_v2_4
    case 0xba56d80d9d06cfe7ull:  // tac_carta_v2_4
    case 0x8b94a781cbc71e22ull:  // hub/rango_01
    case 0xf988f8af02631bc2ull:  // hub/rango_01_vacia
    case 0x38d32ddd170fdee3ull:  // hub/rango_02
    case 0x5a1f80442b141e92ull:  // hub/rango_02_vacia
    case 0xcbc03f6f2682d4b6ull:  // hub/rango_03
    case 0xf86a022ce9d1be64ull:  // hub/rango_03_vacia
    case 0xc6d2e55c8b7d8a6bull:  // hub/rango_04
    case 0xc1f86ff494bcd131ull:  // hub/rango_04_vacia
    case 0xd9eae886e8946a68ull:  // hub/rango_05
    case 0xde88ccf716c6dd6bull:  // hub/rango_05_vacia
    case 0xe87ffa764d37b722ull:  // hub/rango_06
    case 0x59e31b6f60c25359ull:  // hub/rango_06_vacia
    case 0xc120f82173f29a0cull:  // hub/rango_07
    case 0xc947049b4f98983cull:  // hub/rango_07_vacia
    case 0x699c73deac06cf4dull:  // hub/rango_08
    case 0xb03d9d685cde8cb9ull:  // hub/rango_08_vacia
    case 0x25048b8068a0b43bull:  // hub/rango_09
    case 0x6ed4422ca1d7fc28ull:  // hub/rango_09
    case 0xc6157307b5304242ull:  // hub/rango_09_vacia
    case 0x42d7d0feecf38d8dull:  // hub/rango_09_vacia
    case 0xa83f80e2d18c52e3ull:  // hub/rango_10
    case 0x1baf562abd0725afull:  // hub/rango_10
    case 0x179fa726fcfe411eull:  // hub/rango_10_vacia
    case 0xb4852f2e10bac590ull:  // hub/rango_11
    case 0x00912f3a3a103776ull:  // hub/rango_11
    case 0x017ff75c989278ffull:  // hub/rango_11_vacia
      return true;
    default: return false;
  }
}

// Las pantallas dibujan estas piezas a partir de la interfaz del jugador.
// Las imágenes personalizadas siguen siendo opcionales y tienen prioridad.
static bool PiezaOpcional(const std::string& ruta) {
  return ruta.starts_with("hub/rango_") || ruta == "hub/ranking_cabecera.png" || ruta == "hub/ranking_avatares.png" ||
         ruta.starts_with("tac_carta_v2_") || ruta == "tac_casilla.png" || ruta == "tac_zenis.png" || ruta == "modo_tactics.png";
}

Pic Img(const char* name) {
  if (const Pic p = CaraAnadido(name)) return p;
  struct Entry {
    std::unique_ptr<rex::ui::ImmediateTexture> tex;
    Pic pic;
    bool pendiente_nativa = false;
    double reintentar = 0;
  };
  static std::map<std::string, Entry> cache;
  auto* drawer = dbz3::launcher::PreviewDrawer();
  if (!drawer) return {};
  auto [it, fresh] = cache.try_emplace(name);
  auto& entry = it->second;
  if (!fresh && (!entry.pendiente_nativa ||
                 (!native_ui::Ready() && ImGui::GetTime() < entry.reintentar)))
    return entry.pic;
  entry.pendiente_nativa = false;
  auto esperar_ui_nativa = [&] {
    // Conserva la prioridad de las fuentes y reintenta al terminar el AFS.
    // Mientras tanto permite detectar un PNG que llegue a disco sin sondearlo cada cuadro.
    entry.pendiente_nativa = true;
    entry.reintentar = ImGui::GetTime() + 0.25;
    return Pic{};
  };
  auto upload = [&](const uint8_t* px, int w, int h) {
    it->second.tex = drawer->CreateTexture(uint32_t(w), uint32_t(h), rex::ui::ImmediateTextureFilter::kLinear, false, px);
    if (it->second.tex) it->second.pic = {reinterpret_cast<ImTextureID>(it->second.tex.get()), float(w), float(h)};
  };
  const std::filesystem::path root = dbz3::ModsRoot();
  const std::string_view clave(name);
  const bool retrato_survivors = clave.starts_with("survivors/retratos/");
  // Los PNG existentes conservan la ruta convencional retratos/<id>.png.
  const std::string file = std::string(retrato_survivors ? clave.substr(sizeof("survivors/") - 1) : clave) + ".png";
  std::vector<std::filesystem::path> cands;
  std::error_code ec;
  // RND1: solo los mods activos con ui_ingame, mirados una vez cada 2 s. Recorrer 154 mods por imagen costaba 3,9 ms.
  static std::vector<std::filesystem::path> con_arte;
  static double mirado = -10;
  if (const double t = ImGui::GetTime(); t < mirado || t - mirado > 2) {
    con_arte.clear();
    for (const auto& e : std::filesystem::directory_iterator(root, ec)) {
      const std::string n = e.path().filename().string();
      const bool off = n.size() > 9 && n.compare(n.size() - 9, 9, ".disabled") == 0;
      if (e.is_directory(ec) && !off && std::filesystem::is_directory(e.path() / "ui_ingame", ec) &&
          !std::filesystem::exists(e.path() / ".disabled", ec))
        con_arte.push_back(e.path() / "ui_ingame");
    }
    std::sort(con_arte.begin(), con_arte.end());   // como los mods de AFS: gana el primero por nombre
    mirado = t;
  }
  for (const auto& d : con_arte) cands.push_back(d / file);
  const bool fondo_hub = file.starts_with("hub/fondo");
  const bool opcional = PiezaOpcional(file);
  auto cargar_png = [&](const std::filesystem::path& f, bool instalado) {
    std::ifstream in(f, std::ios::binary);
    if (!in) return false;
    const std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (data.empty() || (instalado && (fondo_hub || opcional) && ImagenAnterior(data))) return false;
    int w = 0, h = 0;
    const auto px = rex::ui::DecodeImageRGBA(data.data(), data.size(), w, h);
    if (px.empty()) return false;
    upload(px.data(), w, h);
    return bool(it->second.pic);
  };
  auto probar_png = [&](const std::filesystem::path& f, bool instalado) {
    if (cargar_png(f, instalado)) return true;
    if (retrato_survivors) {
      std::error_code error;
      if (std::filesystem::exists(f, error) || error)
        REXLOG_WARN("dbz3 survivors: no se pudo cargar el retrato '{}'", f.string());
    }
    return false;
  };
  // Primero los mods activos. Si una pieza está dañada, se prueba la siguiente o la del juego.
  for (const auto& f : cands)
    if (probar_png(f, false)) return it->second.pic;
  auto del_juego = [&]() {
    native_ui::Image img;
    if (native_ui::Take(name, img)) {
      upload(img.rgba.data(), img.w, img.h);
      if (fondo_hub && it->second.pic) REXLOG_INFO("dbz3 estilo: fondo nativo {} {}x{}", name, img.w, img.h);
    }
    return bool(it->second.pic);
  };
  // Las piezas nativas se prefieren al pack instalado, salvo las fotos del HUB. Un fallo
  // mientras se está leyendo el AFS no debe quedarse en la caché toda la partida.
  if (!file.starts_with("hub/") && !opcional) {
    if (!retrato_survivors && !native_ui::Ready()) return esperar_ui_nativa();
    if (del_juego()) return it->second.pic;
  }
  const auto local = root.parent_path() / "ingame_ui";
  for (const auto& f : {local / file, local / (file + ".png")}) {
    cands.push_back(f);
    if (probar_png(f, true)) return it->second.pic;
  }
  if (opcional || retrato_survivors) return {};
  if (fondo_hub && file != "hub/fondo_menu.png" && file != "hub/fondo_tagteam.png") {
    if (!native_ui::Ready()) return esperar_ui_nativa();
    if (del_juego()) return it->second.pic;
  }
  // El pack puede omitir los fondos de menú y Tag Team, los logos y los ocho vuelos.
  // Si existe un candidato ilegible o no se pudo consultar, conservar el aviso.
  if (!it->second.pic && (file == "hub/fondo_menu.png" || file == "hub/fondo_tagteam.png" ||
      file == "hub/logo.png" || file == "hub/logo_512.png" ||
      (file.size() == sizeof("hub/vuelo_1.png") - 1 && file.compare(0, 10, "hub/vuelo_") == 0 &&
       file[10] >= '1' && file[10] <= '8' && file.compare(11, 4, ".png") == 0))) {
    const bool present = std::any_of(cands.begin(), cands.end(), [](const auto& path) {
      std::error_code error;
      return std::filesystem::exists(path, error) || bool(error);
    });
    if (!present) return {};
  }
  if (!it->second.pic) REXLOG_WARN("dbz3 estilo: imagen de interfaz '{}' no encontrada o ilegible: se usa otra o un panel simple", name);
  return it->second.pic;
}

void DrawPic(ImDrawList* dl, const Pic& p, ImVec2 p0, ImVec2 p1, ImVec4 src, ImU32 tint, bool mirror) {
  if (!p) return;
  if (src.z <= 0) src = ImVec4(0, 0, p.w, p.h);
  ImVec2 uv0(src.x / p.w, src.y / p.h), uv1(src.z / p.w, src.w / p.h);
  if (mirror) std::swap(uv0.x, uv1.x);
  dl->AddImage(p.tex, p0, p1, uv0, uv1, tint);
}

bool PlacaCerrada(ImDrawList* dl, ImVec2 p0, ImVec2 p1, ImU32 tint) {
  const Pic pl = Img("edit_placa");
  if (!pl) return false;
  // extremo a su proporcion (62 px de alto en la pieza), centro estirado y el mismo extremo en espejo
  const float e = std::min((p1.y - p0.y) * 40.0f / 62.0f, (p1.x - p0.x) * 0.5f);
  DrawPic(dl, pl, p0, ImVec2(p0.x + e, p1.y), ImVec4(20, 2, 60, 64), tint);
  DrawPic(dl, pl, ImVec2(p0.x + e, p0.y), ImVec2(p1.x - e, p1.y), ImVec4(60, 2, 340, 64), tint);
  DrawPic(dl, pl, ImVec2(p1.x - e, p0.y), p1, ImVec4(20, 2, 60, 64), tint, true);
  return true;
}

void Frame(ImDrawList* dl, ImVec2 p0, ImVec2 p1, float s, bool interior) {
  const ImU32 gold = IM_COL32(232, 140, 32, 255), dark = IM_COL32(110, 50, 10, 255);
  if (!interior) {
  } else if (const Pic pn = Img("panel")) {   // el interior de las listas del juego (data_usi 2033)
    DrawPic(dl, pn, p0, p1, ImVec4(4, 7, 309, 350), IM_COL32(255, 255, 255, 215));
  } else {
    dl->AddRectFilledMultiColor(p0, p1, IM_COL32(70, 82, 130, 200), IM_COL32(70, 82, 130, 200),
                                IM_COL32(45, 52, 95, 215), IM_COL32(45, 52, 95, 215));
  }
  // marco del juego (data_usi 2033): la linea va 14 px dentro del recorte 8,5-402,447
  if (const Pic m = Img("marco")) {
    const float k = 1.2f * s, in = 14 * k;
    NineSlice(dl, m, ImVec4(8, 5, 402, 447), 46, ImVec2(p0.x - in, p0.y - in), ImVec2(p1.x + in, p1.y + in), k);
    return;
  }
  const float t = 7.0f * s, g = 10.0f * s;
  dl->AddRect(ImVec2(p0.x - g, p0.y - g), ImVec2(p1.x + g, p1.y + g), dark, 6.0f * s, 0, t + 3 * s);
  dl->AddRect(ImVec2(p0.x - g, p0.y - g), ImVec2(p1.x + g, p1.y + g), gold, 6.0f * s, 0, t);
  // remates de las esquinas (cuadrados con borde, como el marco del juego)
  const float k = 22.0f * s;
  for (const ImVec2 c : {ImVec2(p0.x - g, p0.y - g), ImVec2(p1.x + g, p0.y - g), ImVec2(p0.x - g, p1.y + g),
                         ImVec2(p1.x + g, p1.y + g)}) {
    dl->AddRectFilled(ImVec2(c.x - k * 0.5f, c.y - k * 0.5f), ImVec2(c.x + k * 0.5f, c.y + k * 0.5f), gold, 3 * s);
    dl->AddRect(ImVec2(c.x - k * 0.5f, c.y - k * 0.5f), ImVec2(c.x + k * 0.5f, c.y + k * 0.5f), dark, 3 * s, 0, 2.5f * s);
  }
  // barras de arriba y abajo (el juego pone una pieza mas corta encima y debajo del marco)
  const float bw = (p1.x - p0.x) * 0.55f, cx = (p0.x + p1.x) * 0.5f;
  for (const float y : {p0.y - g - 9 * s, p1.y + g + 9 * s}) {
    dl->AddRectFilled(ImVec2(cx - bw * 0.5f, y - 5 * s), ImVec2(cx + bw * 0.5f, y + 5 * s), gold, 3 * s);
    dl->AddRect(ImVec2(cx - bw * 0.5f, y - 5 * s), ImVec2(cx + bw * 0.5f, y + 5 * s), dark, 3 * s, 0, 2 * s);
  }
}

void Highlight(ImDrawList* dl, ImVec2 p0, ImVec2 p1, float t) {
  // el agua azul del juego (data_usi 2033, 512x128) bajo el texto elegido, moviendose despacio:
  // una ventana del ancho de la franja que va y viene por la textura
  if (const Pic w = Img("agua")) {
    const float aspect = (p1.x - p0.x) / std::max(1.0f, p1.y - p0.y);
    const float vh = std::min(1.0f, 0.7f * 4.0f / std::max(1.0f, aspect));   // alto usado de la textura
    const float span = aspect * vh * 0.25f;                                   // ancho usado (0..1)
    const float u = (std::sin(t * 0.35f) * 0.5f + 0.5f) * std::max(0.0f, 1.0f - span);
    const float v = (std::sin(t * 0.23f) * 0.5f + 0.5f) * (1.0f - vh);
    dl->AddImage(w.tex, p0, p1, ImVec2(u, v), ImVec2(u + span, v + vh), IM_COL32(255, 255, 255, 240));
    dl->AddRect(p0, p1, IM_COL32(165, 244, 230, 170), 0, 0, 2.0f);   // filo turquesa (franja 2033)
    return;
  }
  dl->AddRectFilledMultiColor(p0, p1, IM_COL32(70, 110, 200, 235), IM_COL32(110, 150, 230, 235),
                              IM_COL32(60, 95, 185, 235), IM_COL32(40, 70, 160, 235));
  // ondas claras que se mueven, como el agua de la franja del juego
  const float h = p1.y - p0.y;
  for (int i = 0; i < 6; ++i) {
    const float x = p0.x + std::fmod(t * 60.0f + i * 97.0f, std::max(1.0f, p1.x - p0.x));
    dl->AddLine(ImVec2(x, p0.y + h * 0.25f), ImVec2(x + h * 0.6f, p0.y + h * 0.45f), IM_COL32(200, 230, 255, 70), 3.0f);
  }
}

// Texto de todas las pantallas propias. El turquesa con aro claro no se leia sobre el panel azul: blanco, y amarillo lo elegido.
void MenuText(ImDrawList* dl, ImVec2 center, float size, const char* text, bool selected, bool disabled, float max_w) {
  MenuTextB3(dl, center, size, text, selected, disabled, max_w);
}

float MenuTextFitSize(float size, const char* text, float max_w) {
  const ImVec2 ts = MenuFont()->CalcTextSizeA(size, FLT_MAX, 0, text);
  return max_w > 0 && ts.x > max_w ? size * max_w / ts.x : size;
}

void MenuTextB3(ImDrawList* dl, ImVec2 center, float size, const char* text, bool selected, bool disabled, float max_w) {
  ImFont* font = MenuFont();
  std::vector<IconoTexto> iconos;
  const std::string frase = ConIconos(font, text, iconos);
  text = frase.c_str();
  ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0, text);
  if (max_w > 0 && ts.x > max_w) {
    size *= max_w / ts.x;
    ts = font->CalcTextSizeA(size, FLT_MAX, 0, text);
  }
  const ImVec2 pos(center.x - ts.x * 0.5f, center.y - ts.y * 0.5f);
  const ImU32 top = disabled ? IM_COL32(170, 176, 188, 255) : selected ? IM_COL32(255, 232, 64, 255) : IM_COL32(255, 255, 255, 255);
  const ImU32 bottom = disabled ? IM_COL32(140, 146, 160, 255) : selected ? IM_COL32(255, 200, 24, 255) : IM_COL32(255, 255, 255, 255);
  OutlinedText(dl, font, size, pos, text, top, bottom, IM_COL32(17, 12, 8, 255), size * 0.075f);
  PintarIconos(dl, font, size, pos, frase, 0, frase.size(), iconos);
}

void BannerBeta(ImDrawList* dl, const Area& a, const char* text, const char* title, float escala, float beta_dy) {
  Banner(dl, a, text, title, escala);
  if (const Pic b = Img("beta")) {
    const float h = 30 * a.s, w = b.w * h / b.h;
    const ImVec2 p0 = a.At(470, 112 + beta_dy);
    DrawPic(dl, b, p0, ImVec2(p0.x + w, p0.y + h));
  }
}

void Banner(ImDrawList* dl, const Area& a, const char* text, const char* title, float escala) {
  // medido en el Duelo (1600x900): pergamino (data_usi 2033, recorte 4,2-452,132) a 1.35 desde
  // 12,20 del area y el titulo de unos 93 px de alto desde 44,34
  const Pic tp = title ? Img(title) : Pic{};
  if (const Pic sc = Img("pergamino")) {
    const float k = 1.35f * a.s;
    DrawPic(dl, sc, a.At(12, 20), ImVec2(a.At(12, 20).x + 448 * k, a.At(12, 20).y + 130 * k), ImVec4(4, 2, 452, 132));
  } else {
    const ImVec2 p0 = a.At(20, 10);
    const float s = a.s, w = 560 * s, h = 110 * s;
    const ImVec2 q(p0.x + 40 * s, p0.y + 20 * s), r(q.x + w, q.y + h * 0.78f);
    dl->AddQuadFilled(q, ImVec2(r.x, q.y + 18 * s), ImVec2(r.x - 20 * s, r.y + 18 * s), ImVec2(q.x, r.y),
                      IM_COL32(235, 240, 245, 255));
    dl->AddRectFilled(ImVec2(p0.x + 18 * s, p0.y), ImVec2(p0.x + 58 * s, p0.y + h + 20 * s), IM_COL32(40, 130, 60, 255), 12 * s);
  }
  if (tp) {
    const float th = 100 * a.s, tw = tp.w * th / tp.h;   // nuestros titulos llevan perfil y sombra: 160 px = 93 del juego
    DrawPic(dl, tp, a.At(40, 30), ImVec2(a.At(40, 30).x + tw, a.At(40, 30).y + th));
    return;
  }
  const auto& fonts = dbz3::launcher::ui::GetFonts();
  ImFont* font = fonts.banner ? fonts.banner : ImGui::GetFont();
  // un titulo largo ("Supervivencia con tienda") se encoge para no salirse del pergamino (texto de x 60 a 450)
  float size = 72 * a.s * escala;
  const float w = font->CalcTextSizeA(size, FLT_MAX, 0, text).x, room = 390 * a.s;
  if (w > room) size *= room / w;
  const ImVec2 at = a.At(60, 45);
  OutlinedText(dl, font, size, ImVec2(at.x, at.y + (72 * a.s - size) * 0.45f), text, IM_COL32(255, 215, 60, 255),
               IM_COL32(245, 120, 20, 255), IM_COL32(90, 35, 10, 255), size * 0.06f);
}

void TitleText(ImDrawList* dl, const Area& a, float cx, float cy, float ancho, const char* text, float escala) {
  const auto& fonts = dbz3::launcher::ui::GetFonts();
  ImFont* font = fonts.banner ? fonts.banner : ImGui::GetFont();
  float size = 72 * a.s * escala;
  const float w = font->CalcTextSizeA(size, FLT_MAX, 0, text).x, room = ancho * a.s * escala;
  if (w > room) size *= room / w;
  const ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0, text), c = a.At(cx, cy);
  OutlinedText(dl, font, size, ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), text, IM_COL32(255, 215, 60, 255),
               IM_COL32(245, 120, 20, 255), IM_COL32(90, 35, 10, 255), size * 0.06f);
}

void Speech(ImDrawList* dl, ImVec2 p0, ImVec2 p1, float s, const char* text, float tail_x) {
  const auto& fonts = dbz3::launcher::ui::GetFonts();
  ImFont* font = fonts.speech ? fonts.speech : ImGui::GetFont();
  if (const Pic b = Img("bocadillo")) {
    // bocadillo del juego (data_usi 2055): cuerpo 5,32-585,196 en nueve trozos y el pico (340..450
    // x 4..42, centro en x 395) encima, en su sitio o reflejado si sale hacia la izquierda
    // (el borde de arriba se estira desde 60..330: en 340..450 la textura lleva el hueco donde se pega el pico)
    const float k = 1.1f * s;
    NineSlice(dl, b, ImVec4(5, 32, 585, 196), 30, p0, p1, k, IM_COL32_WHITE, ImVec2(60, 330));
    if (tail_x >= 0) {
      const bool left = tail_x < 0.5f;
      const float cx = p0.x + (p1.x - p0.x) * tail_x, x0 = left ? cx - (450 - 395) * k : cx - (395 - 340) * k;
      DrawPic(dl, b, ImVec2(x0, p0.y - 28 * k), ImVec2(x0 + 110 * k, p0.y + 10 * k), ImVec4(340, 4, 450, 42),
              IM_COL32_WHITE, left);
    }
  } else {
    if (tail_x >= 0) {
      const float cx = p0.x + (p1.x - p0.x) * tail_x, dir = tail_x < 0.5f ? -1.0f : 1.0f;
      dl->AddTriangleFilled(ImVec2(cx - 30 * s, p0.y + 2), ImVec2(cx + 30 * s, p0.y + 2),
                            ImVec2(cx + dir * 50 * s, p0.y - 40 * s), IM_COL32(248, 246, 236, 235));
    }
    dl->AddRectFilled(p0, p1, IM_COL32(248, 246, 236, 235), 26 * s);
    dl->AddRect(p0, p1, IM_COL32(80, 130, 110, 255), 26 * s, 0, 3 * s);
  }
  std::vector<IconoTexto> iconos;
  const std::string frase = ConIconos(font, text, iconos);
  text = frase.c_str();
  float size = 40.0f * s;
  const float wrap = (p1.x - p0.x) - 70 * s;   // como el Duelo
  ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, wrap, text);
  // texto largo (codigo de sala + red + mods): letra mas pequena hasta que quepa en el bocadillo
  for (const float room = (p1.y - p0.y) - 24 * s; ts.y > room && size > 18.0f * s;) {
    size *= 0.92f;
    ts = font->CalcTextSizeA(size, FLT_MAX, wrap, text);
  }
  // si aun no cabe (aleman, frances, codigos largos), se recorta dentro del bocadillo y no se sale
  dl->PushClipRect(p0, p1, true);
  ImVec2 pos(p0.x + ((p1.x - p0.x) - ts.x) * 0.5f, p0.y + ((p1.y - p0.y) - ts.y) * 0.5f);
  dl->AddText(font, size, pos, IM_COL32(25, 25, 25, 255), text, nullptr, wrap);
  // los iconos, linea a linea: mismos cortes que AddText
  for (size_t i = 0; !iconos.empty() && i < frase.size(); pos.y += size) {
    size_t fin = size_t(font->CalcWordWrapPosition(size, text + i, text + frase.size(), wrap) - text);
    fin = std::min(std::max(fin, i + 1), std::max(i, frase.find('\n', i)));
    PintarIconos(dl, font, size, pos, frase, i, fin, iconos);
    for (i = fin; i < frase.size() && frase[i] == ' ';) ++i;
    if (i < frase.size() && frase[i] == '\n') ++i;
  }
  dl->PopClipRect();
}

namespace mode {
void Stripe(ImDrawList* dl, const Area& a, float x0, float y0, float x1, float y1, float t) {
  Highlight(dl, a.At(x0 + kLine, y0), a.At(x1 - kLine, y1), t);
}
void Bubble(ImDrawList* dl, const Area& a, const char* text) {
  // a la derecha del anfitrion (no le tapa el cuerpo), con el pico hacia el
  Speech(dl, a.At(400, 652), a.At(kX1, 838), a.s, text, 0.14f);   // (0.14: el pico no sale del borde)
}
void Help(ImDrawList* dl, const Area& a, const std::vector<std::pair<const char*, const char*>>& items) {
  HelpLine(dl, a.At(600, 872), 38 * a.s, items);
}
}  // namespace mode

bool Borders() { return REXCVAR_GET(dbz3_ui_side_borders); }

void Backdrop(ImDrawList* dl, const Area& a, const char* image) {
  // fondos del juego: dibujo 4:3 en la esquina de una textura de 1024 (900x672 o 912x684); los nuestros, 16:9
  // enteros. Sin bordes (o con un fondo ancho) llenan toda la ventana, recortando lo que sobra.
  {   // franjas fuera de la imagen 16:9 (ventana 4:3 / 16:10): en negro, que no asome el menu nativo de debajo
    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    const Imagen g0 = GuestImage(ImGui::GetIO());
    const ImU32 neg = IM_COL32(0, 0, 0, 255);
    if (g0.p0.y > 0.5f) {
      dl->AddRectFilled(ImVec2(0, 0), ImVec2(ds.x, g0.p0.y), neg);
      dl->AddRectFilled(ImVec2(0, g0.p1.y), ds, neg);
    }
    if (g0.p0.x > 0.5f) {
      dl->AddRectFilled(ImVec2(0, 0), ImVec2(g0.p0.x, ds.y), neg);
      dl->AddRectFilled(ImVec2(g0.p1.x, 0), ds, neg);
    }
  }
  if (const Pic p = image ? Img(image) : Pic{}) {
    const bool wide = p.w > p.h * 1.5f;
    const float w = wide ? p.w : p.w == p.h ? 900.0f : p.w, h = wide ? p.h : w * 0.75f;
    if (!wide && Borders()) {
      DrawPic(dl, p, a.p0, a.p1, ImVec4(0, 0, w, h));
      return;
    }
    // S1-F06: a toda la imagen del juego (en 4:3 / 16:10 no tapa sus bandas negras).
    // PLT02: con `dbz3_ui_ultraancho`, en 21:9/32:9 llega a los bordes de la ventana.
    const Imagen g = ImagenFondo(ImGui::GetIO());
    const ImVec2 d = g.Size();
    const float k = std::max(d.x / w, d.y / h), x0 = g.p0.x + (d.x - w * k) * 0.5f, y0 = g.p0.y + (d.y - h * k) * 0.5f;
    dl->PushClipRect(g.p0, g.p1, true);
    DrawPic(dl, p, ImVec2(x0, y0), ImVec2(x0 + w * k, y0 + h * k), ImVec4(0, 0, w, h));
    dl->PopClipRect();
    return;
  }
  dl->AddRectFilledMultiColor(a.p0, a.p1, IM_COL32(250, 170, 70, 255), IM_COL32(250, 170, 70, 255),
                              IM_COL32(120, 160, 230, 255), IM_COL32(120, 160, 230, 255));
  // rayas diagonales suaves de relleno (sustituto del dibujo de fondo)
  for (float x = a.p0.x - (a.p1.y - a.p0.y); x < a.p1.x; x += 60 * a.s) {
    dl->AddLine(ImVec2(x, a.p1.y), ImVec2(x + (a.p1.y - a.p0.y), a.p0.y), IM_COL32(255, 255, 255, 22), 18 * a.s);
  }
}

void Host(ImDrawList* dl, const Area& a, const char* image, float x, float y, bool mirror) {
  const Pic p = Img(image);
  if (!p) return;
  const float k = 1.33f * a.s;   // como los Kaio del Duelo
  // con bordes se corta en el area 4:3 (las tiras lo tapan); sin ellos, en la ventana
  if (Borders()) dl->PushClipRect(a.p0, a.p1, true);
  else {   // S1-F06: en la imagen del juego
    const Imagen g = GuestImage(ImGui::GetIO());
    dl->PushClipRect(g.p0, g.p1, true);
  }
  DrawPic(dl, p, a.At(x, y), ImVec2(a.At(x, y).x + p.w * k, a.At(x, y).y + p.h * k), ImVec4(0, 0, 0, 0),
          IM_COL32_WHITE, mirror);
  dl->PopClipRect();
}

void Sides(ImDrawList* dl, const Area& a) {
  // data_usi 2033, 128x1024: tira opaca en x 14..63 y su sombra a la izquierda; es la de la derecha
  // y la izquierda va reflejada (la sombra cae siempre hacia dentro), a 1.33 como en el Duelo. Solo con la
  // opcion "Bordes dorados" (F1). PLT02: en 21:9 con `dbz3_ui_ultraancho` van a los bordes de la ventana.
  const Pic p = Borders() ? Img("borde") : Pic{};
  if (!p) return;
  const Imagen g = ImagenFondo(ImGui::GetIO());
  const float k = 1.33f * a.s, w = 64 * k, h = std::min(p.h * k, g.p1.y - g.p0.y);
  const ImVec4 src(0, 0, 64, h / k);
  DrawPic(dl, p, ImVec2(g.p1.x - w, g.p0.y), ImVec2(g.p1.x, g.p0.y + h), src);
  DrawPic(dl, p, g.p0, ImVec2(g.p0.x + w, g.p0.y + h), src, IM_COL32_WHITE, true);
}

static std::string Tecla(const std::string& b);

// "A: copiar", "(X: cambiar)", "Pulsa START"... -> la tecla asignada. Solo donde se ve que es un boton: detras de
// punto, coma, parentesis o al principio y seguido de ":", "para", "to"...; o detras de "Pulsa", "Press"...
// "Tipo A: confiado" no se toca. Llama a f(donde, boton) con cada uno.
// f(donde, nombre de Xbox, bytes que ocupa en el texto).
static bool g_nombres_ps = false;   // los textos traen ×, ○, L1...: hay que reconocerlos tambien
template <class F>
static void CadaBoton(std::string_view v, F f) {
  const auto letra = [&](size_t i) {
    return i < v.size() && (std::isalnum(static_cast<unsigned char>(v[i])) || static_cast<unsigned char>(v[i]) >= 0x80);
  };
  using Boton = std::pair<std::string_view, size_t>;
  const auto boton = [&](size_t i) -> Boton {
    if (i >= v.size()) return {};
    if (std::strchr("ABLRSXY", v[i]))
      for (std::string_view b : {"SELECT", "START", "BACK", "LB", "RB", "LT", "RT", "LS", "RS", "A", "B", "X", "Y"})
        if (v.compare(i, b.size(), b) == 0 && !letra(i + b.size())) return {b, b.size()};
    if (g_nombres_ps) {
      const Boton ps = dbz3::iconos::DeNombrePS(v.substr(i));
      if (ps.second && !letra(i + ps.second)) return ps;
    }
    return {};
  };
  for (size_t i = 0; i < v.size(); ++i) {
    if ((i && std::isalnum(static_cast<unsigned char>(v[i - 1]))) || !boton(i).second) continue;
    const char nombre = boton(i).first[0];
    size_t fin = i + boton(i).second;
    while (fin < v.size() && v[fin] == '/' && boton(fin + 1).second) fin += 1 + boton(fin + 1).second;
    const std::string_view antes = v.substr(0, i), despues = v.substr(fin);
    bool es = antes.ends_with("+ ") || antes.ends_with("＋");   // "Arriba + B"
    for (const char* p : {"Pulsa ", "pulsa ", "Press ", "press ", "sur ", "Drücke ", "drücke ", "Premi ", "premi ",
                          "cancelar con ", "plantilla con ", "botón ", "button ", "bouton ", "tasto "})
      es |= antes.ends_with(p);
    es |= antes.ends_with("(") && despues.starts_with(")");   // "Aplicar (A)"
    // El selector de torre compone el contador después de traducir los dos botones.
    if (v.substr(i, fin - i) == "LB/RB" && (antes.empty() || antes.ends_with("\n")))
      es |= despues.empty() || despues.starts_with(" (");
    bool inicio = antes.empty();
    for (const char* p : {". ", ", ", "(", "· ", "\n", "  ", " o ", " or ", "; ", ": "}) inicio |= antes.ends_with(p);
    for (const char* p : {":", " :", " para ", " to ", " button", "-Taste", " pour ", " zum "})
      es |= inicio && despues.starts_with(p);
    // "A confirma. B cancela.": con verbo y sin dos puntos. "A" e "Y" también son palabras: "A" solo ante estos
    // verbos; "Y", nunca.
    if (inicio && nombre != 'Y' && nombre != 'A' && despues.size() > 1 && despues[0] == ' ')
      es |= despues[1] >= 'a' && despues[1] <= 'z';
    if (inicio && nombre == 'A')
      for (const char* p : {" confirm", " conferma", " bestätig", " cambia", " change", " deja ", " leaves ", " quita ", " removes ", " elige", " choose",
                            " pone ", " applies ", " reintenta", " retries"})
        es |= despues.starts_with(p);
    if (es)
      for (size_t j = i; j < fin;) {
        const Boton b = boton(j);
        f(j, b.first, b.second);
        j += b.second + 1;
      }
    i = fin - 1;
  }
}

// punteros estables: quien llama se queda el char*
static const char* Fijo(std::string texto) {
  static std::mutex m;
  static std::unordered_set<std::string> hechas;
  const std::lock_guard lock(m);
  return hechas.insert(std::move(texto)).first->c_str();
}

static const char* ConTeclas(const char* s) {
  const std::string_view v(s);
  std::string out;
  size_t copiado = 0;
  CadaBoton(v, [&](size_t j, std::string_view b, size_t len) {
    const std::string t = Tecla(b == "SELECT" ? "BACK" : std::string(b));
    if (t.empty()) return;
    out.append(v.substr(copiado, j - copiado));
    out += t;
    copiado = j + len;
  });
  if (!copiado) return s;
  out.append(v.substr(copiado));
  return Fijo(std::move(out));
}

static const char* ConXbox(const char* s) {
  if (!std::strstr(s, "SELECT")) return s;
  std::string out = s;
  return dbz3::iconos::SelectEsBack(out) ? Fijo(std::move(out)) : s;
}

// Con mando de PlayStation: "Pulsa A" -> "Pulsa ×", "LB/RB" -> "L1/R1". Las letras sueltas solo donde se ve que
// son un boton (CadaBoton); LB, RB, LT, RT y LS son boton esten donde esten.
static const char* ConOtroMando(const char* s, std::string_view (*nombre)(std::string_view), const char* combo) {
  const std::string_view v(s);
  std::string out;
  size_t copiado = 0;
  CadaBoton(v, [&](size_t j, std::string_view b, size_t len) {
    const std::string_view ps = nombre(b);
    if (ps.empty() || v.substr(j, len) == ps) return;
    out.append(v.substr(copiado, j - copiado));
    out += ps;
    copiado = j + len;
  });
  out.append(v.substr(copiado));
  bool cambiado = copiado != 0;
  if (const size_t p = out.find("Back + Start"); p != std::string::npos) out.replace(p, 12, combo), cambiado = true;
  const auto palabra = [&](size_t i) { return i < out.size() && std::isalnum(static_cast<unsigned char>(out[i])); };
  for (size_t i = 0; i + 1 < out.size(); ++i) {
    if ((i && palabra(i - 1)) || palabra(i + 2)) continue;
    for (std::string_view x : {"LB", "RB", "LT", "RT", "LS"})
      if (out.compare(i, 2, x) == 0 && !nombre(x).empty()) {
        out.replace(i, 2, nombre(x));
        cambiado = true;
        break;
      }
  }
  return cambiado ? Fijo(std::move(out)) : s;
}

static const char* ConPS(const char* s) { return ConOtroMando(s, dbz3::iconos::NombrePS, "SELECT + START"); }
// Nintendo: la letra que ese mando pone en la misma posicion (GlyphOtroMando dibuja las mismas).
static const char* ConNintendo(const char* s) { return ConOtroMando(s, dbz3::iconos::NombreNintendo, "Minus + Plus"); }

// botones del mando apretados en este cuadro, en bits de XInput (LT = 0x10000, RT = 0x20000)
static unsigned g_apretados = 0;

#ifdef _WIN32
// Mandos de Sony y Nintendo enchufados: XInput no los ve, se preguntan a Windows por su fabricante.
static dbz3::iconos::Mandos OtrosMandos() {
  dbz3::iconos::Mandos m;
  // Prueba sin mando fisico (solo tools/pruebas.py): DBZ3_TEST_PADS="sony", "nintendo,xinput"...
  static const char* prueba = std::getenv("DBZ3_TEST_PADS");
  if (prueba) {
    // "@ruta": la lista se relee del fichero cada vez (enchufar y desenchufar en las pruebas)
    char texto[64] = {};
    if (prueba[0] == '@') {
      if (std::FILE* f = std::fopen(prueba + 1, "rb")) {
        std::fread(texto, 1, sizeof(texto) - 1, f);
        std::fclose(f);
      }
    }
    const char* lista = prueba[0] == '@' ? texto : prueba;
    m.sony = std::strstr(lista, "sony");
    m.nintendo = std::strstr(lista, "nintendo");
    m.xinput = std::strstr(lista, "xinput");
    return m;
  }
  UINT n = 0;
  if (GetRawInputDeviceList(nullptr, &n, sizeof(RAWINPUTDEVICELIST)) != 0 || !n) return m;
  std::vector<RAWINPUTDEVICELIST> lista(n);
  n = GetRawInputDeviceList(lista.data(), &n, sizeof(RAWINPUTDEVICELIST));
  if (n == UINT(-1)) return m;
  for (UINT i = 0; i < n; ++i) {
    if (lista[i].dwType != RIM_TYPEHID) continue;
    RID_DEVICE_INFO d{};
    d.cbSize = sizeof(d);
    UINT tam = sizeof(d);
    if (GetRawInputDeviceInfoW(lista[i].hDevice, RIDI_DEVICEINFO, &d, &tam) == UINT(-1)) continue;
    if (d.hid.usUsagePage != 1 || (d.hid.usUsage != 4 && d.hid.usUsage != 5)) continue;   // mando o joystick
    if (d.hid.dwVendorId == 0x054C) m.sony = true;
    if (d.hid.dwVendorId == 0x057E) m.nintendo = true;
  }
  return m;
}
#endif

// Lo que el juego recibe de los mandos que no son XInput (backend SDL). Consultarlo puede bombear eventos de SDL:
// se hace entre pintados y se usa en el cuadro siguiente.
#ifdef _WIN32
static std::atomic<bool> g_otro_tocado{false};
#else
static std::atomic<dbz3::iconos::LecturaSDL> g_lectura_sdl{};
#endif
static std::atomic<unsigned> g_otro_botones{0};
static void LeerOtroMando() {
  static std::atomic<bool> leyendo{false};
  if (leyendo.exchange(true)) return;
  dbz3::launcher::DeferUi([] {
    auto* rt = rex::Runtime::instance();
    auto* in = rt ? static_cast<rex::input::InputSystem*>(rt->input_system()) : nullptr;
    rex::input::X_INPUT_STATE st{};
    unsigned b = 0;
    [[maybe_unused]] bool toca = false;
    if (in && in->GetStateForUI(0, &st) == 0) {
      const auto& g = st.gamepad;
      b = uint16_t(g.buttons) | (g.left_trigger > 30 ? 0x10000u : 0u) | (g.right_trigger > 30 ? 0x20000u : 0u);
      toca = b || std::abs(int(int16_t(g.thumb_lx))) > 12000 || std::abs(int(int16_t(g.thumb_ly))) > 12000;
    }
    g_otro_botones = b;
#ifdef _WIN32
    g_otro_tocado = toca;
#else
    static dbz3::iconos::LectorSDL lector;
    g_lectura_sdl.store(lector.Leer(SDL_GetTicks()));
#endif
    leyendo = false;
  });
}

// La unica deteccion: que mando hay en la mano y si se esta usando el teclado. Una vez por cuadro.
// ponytail: solo se mira mientras se dibuja algo; lo pulsado con la pantalla cerrada no cuenta.
static std::string g_real = "xbox";   // mando reconocido
static std::string g_mando = "xbox";  // lo que toca dibujar para un mando (ajuste aplicado, sin teclado)
static void SincronizarTexturas(const std::string& mando);
static const std::string& Iconos() {
  static std::string set = "xbox";
  static bool teclado = false;
  static int cuadro = -1;
  const int ahora = ImGui::GetFrameCount();
  if (ahora == cuadro) return set;
  cuadro = ahora;
  bool tecla = false;
  g_apretados = 0;
  for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_GamepadStart; ++k)   // sin F1..F24: atajos, no juegan
    if (!(k >= ImGuiKey_F1 && k <= ImGuiKey_F24)) tecla |= ImGui::IsKeyDown(ImGuiKey(k));
#ifdef _WIN32
  static dbz3::iconos::Mandos hay;
  bool toca_xinput = false;
  static ULONGLONG mirar = 0;
  static DWORD plazas = 0;
  static const auto estado = []() -> decltype(&XInputGetState) {
    for (auto nombre : {L"xinput1_4.dll", L"xinput9_1_0.dll"})
      if (HMODULE m = LoadLibraryExW(nombre, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32))
        if (auto p = GetProcAddress(m, "XInputGetState")) return reinterpret_cast<decltype(&XInputGetState)>(p);
    return nullptr;
  }();
  const bool revisar = GetTickCount64() >= mirar;   // preguntar por plazas vacias cuesta: una vez por segundo
  if (revisar) {
    mirar = GetTickCount64() + 1000;
    hay = OtrosMandos();
  }
  for (DWORD u = 0; estado && u < 4; ++u) {
    if (!revisar && !(plazas & (1u << u))) continue;
    XINPUT_STATE st{};
    if (estado(u, &st) != ERROR_SUCCESS) {
      plazas &= ~(1u << u);
      continue;
    }
    plazas |= 1u << u;
    const auto& g = st.Gamepad;
    const unsigned b = g.wButtons | (g.bLeftTrigger > 30 ? 0x10000u : 0u) | (g.bRightTrigger > 30 ? 0x20000u : 0u);
    g_apretados |= b;
    toca_xinput |= b || std::abs(int(g.sThumbLX)) > 12000 || std::abs(int(g.sThumbLY)) > 12000;
  }
#endif
  LeerOtroMando();
#ifdef _WIN32
  static const bool simulado = std::getenv("DBZ3_TEST_PADS");   // pruebas: las teclas del guion no tapan el mando simulado
  if (simulado) tecla = false;
  dbz3::iconos::Mandos todos = hay;
  todos.xinput |= plazas != 0;
  // lo de SDL incluye al teclado emulado y al propio XInput: solo cuenta si no es ninguno de los dos
  const bool toca_otro = !tecla && !toca_xinput && g_otro_tocado.load() && (todos.sony || todos.nintendo);
  if (toca_otro) g_apretados |= g_otro_botones.load();
  g_real = dbz3::iconos::Reconocer(g_real, todos, toca_xinput, toca_otro);
  const bool mando = toca_xinput || toca_otro;
  const bool hay_mando = todos.xinput || todos.sony || todos.nintendo;
  if (mando) teclado = false;
  else if (settings::MnkMode() && (tecla || !hay_mando)) teclado = true;
  else if (!settings::MnkMode()) teclado = false;
#else
  const auto lectura = g_lectura_sdl.load();
  g_real = lectura.Nombre();
  teclado = lectura.Teclado(teclado, settings::MnkMode(), tecla);
  if (lectura.tocado && !tecla) g_apretados |= g_otro_botones.load();
#endif
  const std::string elegido = dbz3::settings::InputGlyphs();
  set = dbz3::iconos::Resolver(elegido, teclado, g_real);
  g_mando = dbz3::iconos::Resolver(elegido, false, g_real);
  if (g_mando == "keyboard") g_mando = g_real;
  g_nombres_ps = set == "playstation";
  SincronizarTexturas(g_mando);
  dbz3::i18n::PonerTeclas(set == "keyboard" ? &ConTeclas : g_nombres_ps ? &ConPS : set == "xbox" ? &ConXbox
                                                      : set == "switch" ? &ConNintendo : nullptr);
  return set;
}

const std::string& JuegoIconos() { return Iconos(); }
const std::string& IconosMando() {
  Iconos();
  return g_mando;
}

#include "iconos_texturas.inl"

// Tecla asignada a un boton del mando (la de la pestana Controles); vacio si no tiene.
static std::string Tecla(const std::string& b) {
  static const std::pair<const char*, const char*> kCvar[] = {
      {"A", "a"}, {"B", "b"}, {"X", "x"}, {"Y", "y"}, {"LB", "left_shoulder"}, {"RB", "right_shoulder"},
      {"LT", "left_trigger"}, {"RT", "right_trigger"}, {"BACK", "back"}, {"START", "start"}, {"PAD", "dpad_up"},
      {"RS", "rstick_up"}, {"R3", "rstick_press"}, {"LS", "lstick_press"}};
  std::string v;
  for (const auto& [boton, cvar] : kCvar)
    if (b == boton) v = settings::Keybind(cvar);
  if (v.empty()) return v;
  if (v == "Shift+Up") return i18n::T("Shift+Flechas", "Shift+Arrows");   // la cruceta de serie
  if (v == "Up") return i18n::T("Flechas", "Arrows");                     // la palanca derecha
  for (const char* con_nombre : {"Space", "Backspace", "Tab"})   // "Semicolon,Space": la que se entiende
    if (v.find(con_nombre) != std::string::npos) v = con_nombre;
  v = v.substr(0, v.find(','));
  if (v == "Space") return i18n::T("Espacio", "Space");
  if (v == "Backspace") return i18n::T("Retroceso", "Bksp");
  if (v == "Return") return "Enter";
  if (v == "Semicolon") return ";";
  if (v == "Quote") return "'";
  return v;
}

// Cambia cada boton por un hueco de su ancho (y se come los dos puntos: "[A] aplicar"). Con teclado la frase ya trae
// el nombre de la tecla (ConTeclas) y se queda igual.
namespace {
std::string ConIconos(ImFont* font, const char* s, std::vector<IconoTexto>& iconos) {
  const std::string_view v(s);
  std::string out;
  size_t copiado = 0;
  const char* esp = font->IsGlyphInFont(0xA0) ? "\xC2\xA0" : " ";   // el duro no se parte al final de la linea
  const float ancho = font->CalcTextSizeA(100, FLT_MAX, 0, esp).x;
  if (ancho <= 0) return s;
  CadaBoton(v, [&](size_t j, std::string_view b, size_t len) {
    if (Iconos() == "keyboard") return;
    out.append(v.substr(copiado, j - copiado));
    iconos.push_back({out.size(), b == "SELECT" ? "BACK" : std::string(b)});
    for (int n = int(std::ceil(Glyph(nullptr, iconos.back().boton.c_str(), ImVec2(), 100) / ancho)); n > 0; --n) out += esp;
    iconos.push_back({out.size(), {}});   // donde acaba el hueco
    copiado = j + len;
    for (std::string_view p : {" :", ":"})
      if (v.substr(copiado).starts_with(p)) copiado += p.size();
  });
  out.append(v.substr(copiado));
  return out;
}

void PintarIconos(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const std::string& t, size_t ini, size_t fin,
                  const std::vector<IconoTexto>& iconos) {
  const auto x = [&](size_t i) { return i <= ini ? 0.0f : font->CalcTextSizeA(size, FLT_MAX, 0, t.c_str() + ini, t.c_str() + i).x; };
  for (size_t k = 0; k + 1 < iconos.size(); k += 2) {
    if (iconos[k].pos < ini || iconos[k].pos >= fin) continue;
    const char* b = iconos[k].boton.c_str();
    const float w = Glyph(nullptr, b, ImVec2(), size);
    Glyph(dl, b, ImVec2(pos.x + (x(iconos[k].pos) + x(iconos[k + 1].pos) - w) * 0.5f, pos.y + size * 0.5f), size);
  }
}
}  // namespace

// El boton de una ayuda se hunde mientras se aprieta (su tecla o el del mando).
static bool Apretado(const char* button) {
  static const std::pair<const char*, unsigned> kBits[] = {{"A", 0x1000u}, {"B", 0x2000u}, {"X", 0x4000u},
      {"Y", 0x8000u}, {"LB", 0x100u}, {"RB", 0x200u}, {"START", 0x10u}, {"BACK", 0x20u}, {"LT", 0x10000u},
      {"RT", 0x20000u}};
  const std::string& set = Iconos();
  if (set != "keyboard") {
    for (const auto& [b, bit] : kBits)
      if (std::strcmp(b, button) == 0) return (g_apretados & bit) != 0;
    return false;
  }
  std::string t = Tecla(button);
  if (t == i18n::T("Espacio", "Space")) t = "Space";
  if (t == i18n::T("Retroceso", "Bksp")) t = "Backspace";
  if (t == ";") t = "Semicolon";
  if (t.empty()) return false;
  for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_GamepadStart; ++k)
    if (t == ImGui::GetKeyName(ImGuiKey(k))) return ImGui::IsKeyDown(ImGuiKey(k));
  return false;
}

// Iconos de otro mando (ajuste "Tipo de mando" del launcher): dibujados por nosotros, sin arte de terceros.
// Se elige por POSICION fisica del boton: A de Xbox = B de Nintendo.
// Devuelve el ancho, o <0 si el boton no tiene version propia (se usa el de Xbox).
static float GlyphOtroMando(ImDrawList* dl, const std::string& set, const char* button, ImVec2 pos, float h) {
  const std::string b = button;
  ImFont* font = MenuFont();
  const ImU32 oscuro = IM_COL32(30, 30, 36, 255), blanco = IM_COL32(245, 245, 245, 255);
  const float r = h * 0.45f;
  if (set == "keyboard") {   // una tecla: placa oscura con canto claro
    const std::string t = Tecla(b);
    if (t.empty()) return -1.0f;
    const float fs = h * (t.size() > 3 ? 0.42f : 0.55f);
    const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0, t.c_str());
    const float w = std::max(h * 0.9f, ts.x + h * 0.4f);
    if (dl) {
      const ImVec2 p0(pos.x, pos.y - h * 0.44f), p1(pos.x + w, pos.y + h * 0.44f);
      // chapa azul de los paneles de B3 con canto dorado (antes placa gris de PC)
      dl->AddRectFilled(ImVec2(p0.x + 1, p0.y + 2), ImVec2(p1.x + 1, p1.y + 2), IM_COL32(10, 8, 6, 160), h * 0.16f);
      dl->AddRectFilled(p0, p1, IM_COL32(20, 75, 100, 255), h * 0.16f);
      dl->AddRectFilled(ImVec2(p0.x + h * 0.08f, p0.y + h * 0.06f), ImVec2(p1.x - h * 0.08f, p0.y + h * 0.36f), IM_COL32(41, 124, 160, 255), h * 0.1f);
      dl->AddRect(p0, p1, IM_COL32(235, 195, 111, 255), h * 0.16f, 0, std::max(1.2f, h * 0.055f));
      dl->AddText(font, fs, ImVec2(pos.x + (w - ts.x) * 0.5f, pos.y - ts.y * 0.5f), blanco, t.c_str());
    }
    return w;
  }
  // cara: A B X Y -> posicion; Nintendo = letra cambiada de sitio
  if (b == "A" || b == "B" || b == "X" || b == "Y") {
    if (!dl) return 2 * r;
    const ImVec2 c(pos.x + r, pos.y);
    dl->AddCircleFilled(c, r, oscuro, 24);
    const char* letra = b == "A" ? "B" : b == "B" ? "A" : b == "X" ? "Y" : "X";
    const float fs = h * 0.6f;
    const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0, letra);
    dl->AddText(font, fs, ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), blanco, letra);
    return 2 * r;
  }
  const char* txt = nullptr;
  if (b == "LB") txt = "L";
  else if (b == "RB") txt = "R";
  else if (b == "LT") txt = "ZL";
  else if (b == "RT") txt = "ZR";
  else if (b == "BACK") txt = "-";
  else if (b == "START") txt = "+";
  if (!txt) return -1.0f;
  const float fs = h * (std::strlen(txt) > 3 ? 0.36f : 0.5f);
  const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0, txt);
  const float w = std::max(h * 1.1f, ts.x + h * 0.5f);
  if (dl) {
    dl->AddRectFilled(ImVec2(pos.x, pos.y - h * 0.38f), ImVec2(pos.x + w, pos.y + h * 0.38f), oscuro, h * 0.2f);
    dl->AddText(font, fs, ImVec2(pos.x + (w - ts.x) * 0.5f, pos.y - ts.y * 0.5f), blanco, txt);
  }
  return w;
}

// Icono de PlayStation (dibujo propio de iconos_mando.h) como textura. Devuelve el ancho, o <0 si no lo hay.
// ponytail: una textura por boton y alto en pixeles; no se vacia (salen pocas, al cambiar de tamano la ventana).
static float GlyphPS(ImDrawList* dl, const char* button, ImVec2 pos, float h) {
  const float alto = h * 0.8f;   // como las caras del juego dentro de su recorte
  const float ancho = alto * dbz3::iconos::Proporcion(button);
  struct Icono { dbz3::iconos::Lienzo dibujo; std::unique_ptr<rex::ui::ImmediateTexture> tex; };
  static std::map<std::pair<std::string, int>, Icono> hechos;
  const int px = std::clamp(int(alto + 0.5f), 12, 192);
  auto [it, nuevo] = hechos.try_emplace({button, px});
  Icono& i = it->second;
  if (nuevo) i.dibujo = dbz3::iconos::DibujarPS(button, int(px * dbz3::iconos::Proporcion(button) + 0.5f), px);
  if (i.dibujo.rgba.empty()) return -1.0f;
  if (!dl) return ancho;
  if (auto* drawer = dbz3::launcher::PreviewDrawer(); drawer && !i.tex)
    i.tex = drawer->CreateTexture(uint32_t(i.dibujo.w), uint32_t(i.dibujo.h), rex::ui::ImmediateTextureFilter::kLinear, false,
                                  i.dibujo.rgba.data());
  if (i.tex)
    dl->AddImage(reinterpret_cast<ImTextureID>(i.tex.get()), ImVec2(pos.x, pos.y - alto * 0.5f),
                 ImVec2(pos.x + ancho, pos.y + alto * 0.5f));
  return ancho;
}

float Glyph(ImDrawList* dl, const char* button, ImVec2 pos, float h) {
  if (const char* plus = std::strchr(button, '+')) {   // "BACK+LB": los dos con un + entre medias
    const std::string first(button, plus);
    float w = Glyph(dl, first.c_str(), pos, h);
    ImFont* font = MenuFont();
    const ImVec2 ps = font->CalcTextSizeA(h * 0.6f, FLT_MAX, 0, "+");
    if (dl) {
      OutlinedText(dl, font, h * 0.6f, ImVec2(pos.x + w + 2, pos.y - ps.y * 0.5f), "+", IM_COL32(255, 255, 255, 255),
                   IM_COL32(220, 220, 220, 255), IM_COL32(0, 0, 0, 255), 1.5f);
    }
    w += ps.x + 4;
    return w + Glyph(dl, plus + 1, ImVec2(pos.x + w, pos.y), h);
  }
  if (const std::string& set = Iconos(); set != "xbox") {
    const float w = set == "playstation" ? GlyphPS(dl, button, pos, h) : GlyphOtroMando(dl, set, button, pos, h);
    if (w >= 0) return w;
  }
  // botones del juego: tira LB LT RB RT Y B A X (data_usi 2062), BACK (2033) y START (2062)
  struct G {
    const char* name;
    const char* pic;
    ImVec4 src;
  };
  static const G kGlyphs[] = {
      {"LB", "botones", ImVec4(4, 2, 56, 46)},     {"LT", "botones", ImVec4(74, 2, 108, 46)},
      {"RB", "botones", ImVec4(126, 2, 178, 46)},  {"RT", "botones", ImVec4(194, 2, 233, 46)},
      {"Y", "botones", ImVec4(249, 2, 284, 46)},   {"B", "botones", ImVec4(297, 2, 332, 46)},
      {"A", "botones", ImVec4(346, 2, 381, 46)},   {"X", "botones", ImVec4(393, 2, 428, 46)},
      {"BACK", "boton_back", ImVec4(76, 1, 127, 46)}, {"START", "boton_start", ImVec4(10, 4, 47, 32)}};
  for (const G& g : kGlyphs) {
    if (std::strcmp(g.name, button) != 0) continue;
    if (const Pic p = Img(g.pic)) {
      const float w = (g.src.z - g.src.x) * h / (g.src.w - g.src.y);
      if (dl) DrawPic(dl, p, ImVec2(pos.x, pos.y - h * 0.5f), ImVec2(pos.x + w, pos.y + h * 0.5f), g.src);
      return w;
    }
  }
  if (std::strcmp(button, "PAD") == 0) {   // cruceta (los juegos no traen su pieza): cruz oscura en un circulo claro
    const float r = h * 0.42f;
    if (dl) {
      const ImVec2 c(pos.x + r, pos.y);
      const ImU32 cruz = IM_COL32(65, 65, 70, 255);
      dl->AddCircleFilled(c, r, IM_COL32(235, 235, 235, 255), 24);
      dl->AddRectFilled(ImVec2(c.x - r * 0.26f, c.y - r * 0.78f), ImVec2(c.x + r * 0.26f, c.y + r * 0.78f), cruz);
      dl->AddRectFilled(ImVec2(c.x - r * 0.78f, c.y - r * 0.26f), ImVec2(c.x + r * 0.78f, c.y + r * 0.26f), cruz);
    }
    return 2 * r;
  }
  // sin la pieza: circulo con el nombre
  ImFont* font = MenuFont();
  const float fs = h * (std::strlen(button) > 2 ? 0.35f : 0.55f);
  const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0, button);
  const float w = std::max(h, ts.x + h * 0.4f);
  if (!dl) return w;
  dl->AddRectFilled(ImVec2(pos.x, pos.y - h * 0.45f), ImVec2(pos.x + w, pos.y + h * 0.45f), IM_COL32(40, 110, 230, 255),
                    h * 0.45f);
  dl->AddText(font, fs, ImVec2(pos.x + (w - ts.x) * 0.5f, pos.y - ts.y * 0.5f), IM_COL32(255, 255, 255, 255), button);
  return w;
}

// El menu F1 lo dibuja el motor con letras de Xbox: se tapan, ya dibujadas, con las del mando que toca.
// ponytail: se reconocen por color y medida (quick_menu.cpp del SDK); si cambian alli, F1 vuelve a salir en Xbox.
void TaparBotonesF1() {
  const std::string& set = IconosMando();
  if (set == "xbox" || !rex::ui::QuickMenuDialog::IsOpen()) return;
  const ImGuiWindow* w = ImGui::FindWindowByName("##rex_quick_menu");
  if (!w || !w->WasActive) return;
  const auto trozos = [&](ImU32 color) {   // tiradas seguidas de vertices de ese color (opacas)
    std::vector<ImRect> v;
    ImRect r;
    unsigned alfa = 0;
    bool dentro = false;
    const auto cierra = [&] {
      if (dentro && alfa >= 200) v.push_back(r);
      dentro = false;
      alfa = 0;
    };
    for (const ImDrawVert& x : w->DrawList->VtxBuffer) {
      if ((x.col & ~IM_COL32_A_MASK) != (color & ~IM_COL32_A_MASK)) { cierra(); continue; }
      if (!dentro) r = ImRect(x.pos, x.pos), dentro = true;
      else r.Add(x.pos);
      alfa = std::max(alfa, unsigned((x.col & IM_COL32_A_MASK) >> IM_COL32_A_SHIFT));
    }
    cierra();
    return v;
  };
  const bool ps = set == "playstation";
  ImDrawList* dl = ImGui::GetForegroundDrawList();
  const auto pinta = [&](const char* b, const ImRect& r, float h) {
    const auto icono = [&](ImDrawList* d, float x) {
      return ps ? GlyphPS(d, b, ImVec2(x, r.GetCenter().y), h) : GlyphOtroMando(d, set, b, ImVec2(x, r.GetCenter().y), h);
    };
    icono(dl, r.GetCenter().x - icono(nullptr, 0.0f) * 0.5f);
  };
  float u = 0.0f;   // escala del menu: el circulo A mide 32
  static const std::pair<const char*, ImU32> kCaras[] = {
      {"A", IM_COL32(22, 150, 62, 255)}, {"B", IM_COL32(206, 44, 44, 255)}, {"Y", IM_COL32(222, 168, 18, 255)}};
  for (const auto& [b, color] : kCaras) {
    const std::vector<ImRect> v = trozos(color);
    if (v.empty()) continue;
    const ImRect& r = v.back();   // el pie se dibuja lo ultimo
    const float d = r.GetWidth();
    if (std::fabs(d - r.GetHeight()) > 2.0f) continue;
    if (b[0] == 'A') u = (d - 1.0f) / 32.0f;
    dl->AddCircleFilled(r.GetCenter(), d * 0.5f, IM_COL32(30, 30, 36, 255), 32);
    pinta(b, r, d / (ps ? 0.8f : 0.9f));
  }
  if (u <= 0.0f) return;
  int k = 0;   // fichas LB, RB (arriba) y LB, RB (pie), en ese orden
  for (const ImRect& r : trozos(IM_COL32(44, 49, 61, 255))) {
    if (std::fabs(r.GetHeight() - 1.0f - 30.0f * u) > 2.0f * u) continue;   // las de valores miden 34
    dl->AddRectFilled(ImVec2(r.Min.x + 2.0f, r.Min.y + 2.0f), ImVec2(r.Max.x - 2.0f, r.Max.y - 2.0f),
                      IM_COL32(44, 49, 61, 255), 6.0f * u);
    pinta(k++ % 2 ? "RB" : "LB", r, r.GetHeight() * 0.9f / (ps ? 0.8f : 0.76f));
  }
}

// Mismo orden en todas las pantallas: A, cruceta, X, Y, hombros, gatillos, SELECT, START y B al final. Un boton sin
// texto va pegado al siguiente ("LB RB Pestana") y se mueve con el.
std::vector<std::pair<const char*, const char*>> OrdenBotones(const std::vector<std::pair<const char*, const char*>>& items0) {
  const auto puesto = [](const char* b) {
    int i = 0;
    for (const char* o : {"A", "PAD", "X", "Y", "LB", "RB", "LT", "RT", "BACK", "START"}) {
      if (std::strcmp(b, o) == 0) return i;
      ++i;
    }
    return std::strcmp(b, "B") == 0 ? 99 : i;
  };
  using Item = std::pair<const char*, const char*>;
  std::vector<std::vector<Item>> grupos;
  bool abierto = false;
  for (const Item& it : items0) {
    if (!abierto) grupos.emplace_back();
    grupos.back().push_back(it);
    abierto = !*it.second;
  }
  std::stable_sort(grupos.begin(), grupos.end(),
                   [&](const auto& x, const auto& y) { return puesto(x.back().first) < puesto(y.back().first); });
  std::vector<Item> items;
  for (const auto& g : grupos) items.insert(items.end(), g.begin(), g.end());
  return items;
}

void HelpLine(ImDrawList* dl, ImVec2 center, float h, const std::vector<std::pair<const char*, const char*>>& items0) {
  // como "BACK : Help" del juego: boton y texto amarillo con perfil oscuro
  const auto items = OrdenBotones(items0);
  ImFont* font = MenuFont();
  float fs = 0, gap = 0, total = 0;
  const auto medir = [&] {
    fs = h * 0.62f, gap = h * 0.8f, total = 0;
    for (const auto& [b, t] : items)
      total += Glyph(nullptr, b, ImVec2(), h) + (*t ? h * 0.2f + font->CalcTextSizeA(fs, FLT_MAX, 0, t).x + gap : h * 0.15f);
  };
  medir();
  // en idiomas largos o a 4:3 la linea no puede salirse de la pantalla: se encoge entera
  // (solo el ancho, no la posicion: la marquesina del mapa de Another Road repite esta linea fuera de la pantalla)
  const float cabe = ImGui::GetIO().DisplaySize.x - h;
  if (total - gap > cabe && cabe > 0) {
    h *= cabe / (total - gap);
    medir();
  }
  float x = center.x - (total - gap) * 0.5f;
  for (const auto& [b, t] : items) {
    const float w = Glyph(nullptr, b, ImVec2(), h), k = Apretado(b) ? 0.82f : 1.0f;
    Glyph(dl, b, ImVec2(x + w * (1 - k) * 0.5f, center.y), h * k);
    x += w;
    if (!*t) {   // boton sin texto: el siguiente va pegado ("LB RB Pestaña")
      x += h * 0.15f;
      continue;
    }
    x += h * 0.2f;
    const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0, t);
    OutlinedText(dl, font, fs, ImVec2(x, center.y - ts.y * 0.5f), t, IM_COL32(255, 232, 64, 255),
                 IM_COL32(255, 200, 24, 255), IM_COL32(17, 12, 8, 255), fs * 0.09f);
    x += ts.x + gap;
  }
}

void Arrows(ImDrawList* dl, ImVec2 p0, ImVec2 p1, float h, float t) {
  const float bob = std::sin(t * 6.0f) * h * 0.08f, cy = (p0.y + p1.y) * 0.5f, w = h * 32.0f / 34.0f;
  if (const Pic p = Img("flechas")) {   // data_usi 2062: izquierda 5,8-37,42 y derecha 54,8-86,42
    DrawPic(dl, p, ImVec2(p0.x - w - bob, cy - h * 0.5f), ImVec2(p0.x - bob, cy + h * 0.5f), ImVec4(5, 8, 37, 42));
    DrawPic(dl, p, ImVec2(p1.x + bob, cy - h * 0.5f), ImVec2(p1.x + w + bob, cy + h * 0.5f), ImVec4(54, 8, 86, 42));
    return;
  }
  const ImU32 c = IM_COL32(90, 200, 255, 255);
  dl->AddTriangleFilled(ImVec2(p0.x - bob, cy - h * 0.4f), ImVec2(p0.x - bob, cy + h * 0.4f), ImVec2(p0.x - w - bob, cy), c);
  dl->AddTriangleFilled(ImVec2(p1.x + bob, cy - h * 0.4f), ImVec2(p1.x + w + bob, cy), ImVec2(p1.x + bob, cy + h * 0.4f), c);
}



void PartnerCard(ImDrawList* dl, ImVec2 p0, float s, bool mirror, const char* name, ImTextureID face_tex, float hp,
                 bool down, const char* button, bool switching, float t) {
  // medidas a 900 px de alto: ficha 270x40 inclinada como las barras del juego, cara 64x40
  const float w = 270 * s, h = 40 * s, sk = 14 * s, face = 64 * s;
  auto X = [&](float dx) { return mirror ? p0.x - dx : p0.x + dx; };
  const ImVec2 quad[4] = {ImVec2(X(0), p0.y), ImVec2(X(w), p0.y), ImVec2(X(w - sk), p0.y + h),
                          ImVec2(X(-sk), p0.y + h)};
  const float flash = switching ? 0.5f + 0.5f * std::sin(t * 18.0f) : 0.0f;
  dl->AddConvexPolyFilled(quad, 4, down ? IM_COL32(45, 45, 55, 220) : IM_COL32(18, 40, 120, 225));
  ImFont* font = MenuFont();
  // cara: la del marcador del juego (gris si cayo); sin textura, la inicial
  const ImVec2 f0(std::min(X(0), X(face)), p0.y + 1 * s), f1(std::max(X(0), X(face)), p0.y + h - 1 * s);
  if (face_tex) {
    DibujarCara(dl, face_tex, f0, f1, mirror, down ? IM_COL32(110, 110, 120, 255) : IM_COL32_WHITE);
  } else {
    const ImVec2 c((f0.x + f1.x) * 0.5f, (f0.y + f1.y) * 0.5f);
    dl->AddCircleFilled(c, h * 0.45f, down ? IM_COL32(80, 80, 90, 255) : IM_COL32(245, 140, 30, 255), 24);
    const char initial[2] = {name && *name ? name[0] : '?', 0};
    const float fs = 30 * s;
    const ImVec2 is = font->CalcTextSizeA(fs, FLT_MAX, 0, initial);
    OutlinedText(dl, font, fs, ImVec2(c.x - is.x * 0.5f, c.y - is.y * 0.5f), initial, IM_COL32(255, 255, 255, 255),
                 IM_COL32(255, 220, 140, 255), IM_COL32(60, 25, 0, 255), 1.5f * s);
  }
  dl->AddPolyline(quad, 4, switching ? IM_COL32(255, 230, 90, int(140 + 115 * flash))
                                    : IM_COL32(150, 200, 255, 230), ImDrawFlags_Closed, 2.0f * s);
  // nombre
  float ns = 19 * s;
  ImVec2 nsz = font->CalcTextSizeA(ns, FLT_MAX, 0, name);
  const float nroom = w - face - 16 * s;   // ancho libre de la ficha tras la cara
  if (nsz.x > nroom) {
    ns *= nroom / nsz.x;
    nsz = font->CalcTextSizeA(ns, FLT_MAX, 0, name);
  }
  const float nx = mirror ? X(face + 8 * s) - nsz.x : X(face + 8 * s);
  OutlinedText(dl, font, ns, ImVec2(nx, p0.y + 2 * s), name, IM_COL32(255, 255, 255, 255),
               IM_COL32(200, 225, 255, 255), IM_COL32(5, 15, 50, 255), 1.3f * s);
  // barra de vida
  const float bx0 = face + 6 * s, bx1 = w - sk - 8 * s, by0 = p0.y + h - 15 * s, by1 = p0.y + h - 6 * s;
  const ImVec2 t0(std::min(X(bx0), X(bx1)), by0), t1(std::max(X(bx0), X(bx1)), by1);
  dl->AddRectFilled(t0, t1, IM_COL32(10, 15, 30, 255));
  if (down) {
    const char* ko = "KO";
    const ImVec2 ks = font->CalcTextSizeA(16 * s, FLT_MAX, 0, ko);
    OutlinedText(dl, font, 16 * s, ImVec2((t0.x + t1.x - ks.x) * 0.5f, by0 - 5 * s), ko, IM_COL32(255, 90, 70, 255),
                 IM_COL32(200, 30, 20, 255), IM_COL32(0, 0, 0, 255), 1.2f * s);
  } else {
    const float len = (bx1 - bx0) * std::clamp(hp, 0.0f, 1.0f);
    const ImVec2 f0 = mirror ? ImVec2(t1.x - len, by0) : t0, f1 = mirror ? t1 : ImVec2(t0.x + len, by1);
    const ImU32 col = hp > 0.5f ? IM_COL32(70, 230, 60, 255) : hp > 0.25f ? IM_COL32(240, 210, 40, 255)
                                                                         : IM_COL32(240, 70, 40, 255);
    dl->AddRectFilledMultiColor(f0, f1, col, col, IM_COL32(20, 110, 20, 255), IM_COL32(20, 110, 20, 255));
  }
  dl->AddRect(t0, t1, IM_COL32(180, 210, 255, 200), 0, 0, 1.0f * s);
  if (button && !down) {   // el boton que lo hace entrar, con el dibujo del mando del juego
    const float gh = 34 * s, gw = Glyph(nullptr, button, ImVec2(), gh);
    Glyph(dl, button, ImVec2(mirror ? X(w + 4 * s) - gw : X(w + 4 * s), p0.y + h * 0.5f), gh);   // a la derecha de la ficha
  }
}

namespace {
// `columna`: las casillas bajan desde p0 en vez de ir en fila
void Tira(ImDrawList* dl, ImVec2 p0, float s, bool mirror, bool columna, int slots, const std::vector<std::string>& names,
          const std::vector<ImTextureID>& faces, bool active, bool done, float t) {
  const float w = 84 * s, h = 84 * s, gap = 8 * s, tab = 22 * s;
  ImFont* font = MenuFont();
  const ImU32 base_top = mirror ? IM_COL32(200, 40, 60, 235) : IM_COL32(30, 90, 210, 235);
  const ImU32 base_bot = mirror ? IM_COL32(110, 10, 30, 235) : IM_COL32(10, 40, 120, 235);
  const float pulse = active ? 0.5f + 0.5f * std::sin(t * 5.0f) : 0.0f;
  for (int i = 0; i < slots; ++i) {
    const int en_fila = columna ? 0 : i;
    const float x = mirror ? p0.x - (en_fila + 1) * w - en_fila * gap : p0.x + en_fila * (w + gap);
    const float y = p0.y + (columna ? i * (tab + h + gap) : 0.0f);
    const ImVec2 b0(x, y + tab), b1(x + w, y + tab + h);
    // pestana con el numero (como la de Tenkaichi 3)
    const ImVec2 t0(x + w * 0.25f, y), t1(x + w * 0.75f, y + tab + 2 * s);
    dl->AddRectFilled(t0, t1, IM_COL32(150, 170, 190, 255), 5 * s, ImDrawFlags_RoundCornersTop);
    char num[4];
    std::snprintf(num, sizeof(num), "%d", i + 1);
    const ImVec2 ns = font->CalcTextSizeA(20 * s, FLT_MAX, 0, num);
    OutlinedText(dl, font, 20 * s, ImVec2((t0.x + t1.x - ns.x) * 0.5f, t0.y + 1 * s), num, IM_COL32(40, 50, 90, 255),
                 IM_COL32(20, 30, 60, 255), IM_COL32(230, 240, 255, 255), 1.2f * s);
    const bool filled = i < int(names.size());
    const bool next = active && i == int(names.size());
    dl->AddRectFilledMultiColor(b0, b1, base_top, base_top, base_bot, base_bot);
    const ImTextureID tex = i < int(faces.size()) ? faces[size_t(i)] : ImTextureID{};
    if (filled && tex) {
      const ImVec2 i0(b0.x + 2 * s, b0.y + 2 * s), i1(b1.x - 2 * s, b1.y - 20 * s);
      DibujarCara(dl, tex, i0, i1, mirror);
    }
    if (filled) {
      const char initial[2] = {names[size_t(i)].empty() ? '?' : names[size_t(i)][0], 0};
      const ImVec2 c((b0.x + b1.x) * 0.5f, b0.y + h * 0.42f);
      if (!tex) {
        dl->AddCircleFilled(c, h * 0.3f, IM_COL32(245, 140, 30, 255), 28);
        dl->AddCircle(c, h * 0.3f, IM_COL32(255, 235, 170, 255), 28, 2 * s);
        const ImVec2 is = font->CalcTextSizeA(34 * s, FLT_MAX, 0, initial);
        OutlinedText(dl, font, 34 * s, ImVec2(c.x - is.x * 0.5f, c.y - is.y * 0.5f), initial,
                     IM_COL32(255, 255, 255, 255), IM_COL32(255, 220, 140, 255), IM_COL32(60, 25, 0, 255), 1.5f * s);
      }
      std::string nm = names[size_t(i)];
      float fs = 15 * s;   // el nombre largo se encoge; solo si ni asi cabe se corta (por letras enteras, UTF-8)
      if (const float ancho = font->CalcTextSizeA(fs, FLT_MAX, 0, nm.c_str()).x; ancho > w - 6 * s)
        fs = std::max(10 * s, fs * (w - 6 * s) / ancho);
      while (nm.size() > 3 && font->CalcTextSizeA(fs, FLT_MAX, 0, nm.c_str()).x > w - 5 * s) {
        while (nm.size() > 1 && (uint8_t(nm.back()) & 0xC0) == 0x80) nm.pop_back();
        nm.pop_back();
        while (!nm.empty() && (nm.back() == ' ' || nm.back() == '(')) nm.pop_back();
      }
      const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0, nm.c_str());
      OutlinedText(dl, font, fs, ImVec2((b0.x + b1.x - ts.x) * 0.5f, b1.y - ts.y - 3 * s), nm.c_str(),
                   IM_COL32(255, 255, 255, 255), IM_COL32(200, 225, 255, 255), IM_COL32(5, 15, 50, 255), 1.1f * s);
    }
    const ImU32 border = next ? IM_COL32(255, 230, 90, int(150 + 105 * pulse)) : IM_COL32(170, 190, 215, 255);
    dl->AddRect(b0, b1, border, 4 * s, 0, (next ? 4.0f : 2.5f) * s);
  }
  if (done) {   // placa de equipo listo (la "END" de Tenkaichi 3)
    const float total = columna ? w : slots * w + (slots - 1) * gap;
    const float alto = columna ? slots * (tab + h) + (slots - 1) * gap : tab + h;
    const ImVec2 e0(mirror ? p0.x - total : p0.x, p0.y + alto + 8 * s);
    const ImVec2 e1(e0.x + total, e0.y + 34 * s);
    dl->AddRectFilledMultiColor(e0, e1, IM_COL32(255, 235, 90, 240), IM_COL32(255, 235, 90, 240),
                                IM_COL32(220, 160, 20, 240), IM_COL32(220, 160, 20, 240));
    dl->AddRect(e0, e1, IM_COL32(255, 255, 230, 255), 17 * s, 0, 2 * s);
    const char* txt = "OK";
    const ImVec2 ts = font->CalcTextSizeA(26 * s, FLT_MAX, 0, txt);
    OutlinedText(dl, font, 26 * s, ImVec2((e0.x + e1.x - ts.x) * 0.5f, e0.y + 3 * s), txt, IM_COL32(255, 120, 20, 255),
                 IM_COL32(200, 60, 10, 255), IM_COL32(60, 20, 0, 255), 1.5f * s);
  }
}
}  // namespace

void TeamStrip(ImDrawList* dl, ImVec2 p0, float s, bool mirror, int slots, const std::vector<std::string>& names,
               const std::vector<ImTextureID>& faces, bool active, bool done, float t) {
  Tira(dl, p0, s, mirror, false, slots, names, faces, active, done, t);
}
void TeamColumn(ImDrawList* dl, ImVec2 p0, float s, bool mirror, int slots, const std::vector<std::string>& names,
                const std::vector<ImTextureID>& faces, bool active, bool done, float t) {
  Tira(dl, p0, s, mirror, true, slots, names, faces, active, done, t);
}

}  // namespace dbz3::ingame::style
