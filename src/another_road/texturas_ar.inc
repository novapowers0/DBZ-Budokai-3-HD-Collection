// SPDX-License-Identifier: MIT
// Implementación privada de retratos.cpp. Se ejecuta en el hilo de ImGui.
#include <rex/cvar.h>
#include "../launcher/update_check.h"

// UI nativa (extraída del juego instalado por herramienta\extraer_ui_nativo.py, R4).
// OFF por defecto: con el cvar apagado se dibuja exactamente el atlas generado actual.
REXCVAR_DEFINE_BOOL(dbz3_ar_ui_nativa, false, "DBZ3/AnotherRoad",
                    "Dibujar Another Road con la UI nativa de B3 HD (caché ar_ui_nativo)");

namespace dbz3::another_road {
namespace {
using Drawer = rex::ui::ImmediateDrawer;
using Texture = rex::ui::ImmediateTexture;
using ImagenCPU = ingame::native_ui::Image;
constexpr const char* nombres[] = {
#define AR_SPRITE(k) #k,
#include "sprites_ar.inc"
#undef AR_SPRITE
};
static_assert(std::size(nombres) == size_t(Sprite::Total));
struct RegionAtlas {
  std::string archivo;
  int x = 0, y = 0, w = 0, h = 0;
  ImVec2 uv0{}, uv1{};
  bool lista = false;
};
struct Recurso {
  std::unique_ptr<Texture> textura;
  double reintentar = 0;
  int ultimoUso = -1;
};
struct Sesion {
  Drawer* drawer = nullptr;
  ImGuiContext* contexto = nullptr;
  void* renderer = nullptr;
  const char* backend = nullptr;
  ImFontAtlas* fuentes = nullptr;
  ImTextureID atlas_fuentes{};
  int frame = -1;
  unsigned generacion = 0;
  std::map<std::string, Recurso> cache;
  bool ruta_portatil_leida = false;
  std::filesystem::path portatil;
  std::array<RegionAtlas, std::size(nombres)> sprites{};
  bool leido = false, nativo = false, espera_fuentes = false;
  double reintentar = 0;
};
Sesion sesion;

// True si el cvar pide UI nativa y la caché existe (si no, se sigue con el respaldo).
bool uiNativaActiva() {
  if (!rex::cvar::Query<bool>("dbz3_ar_ui_nativa")) return false;
  std::error_code ec;
  return std::filesystem::exists(settings::UserDataRoot() / "ar_ui_nativo" / "atlas_ar_nativo.toml", ec);
}
bool valida(ImTextureID id) {
  return id && id != ImTextureID_Invalid && id != ~ImTextureID{};
}

void sincronizar(Drawer* drawer) {
  auto* ctx = ImGui::GetCurrentContext();
  if (!ctx) drawer = nullptr;
  const auto* io = ctx ? &ImGui::GetIO() : nullptr;
  auto* fuentes = io ? io->Fonts : nullptr;
  const ImTextureID id = fuentes ? fuentes->TexRef.GetTexID() : ImTextureID_Invalid;
  // Un atlas de fuentes ya publicado que vuelve a ID inválido señala la
  // ventana entre destrucción y recreación, incluso si se reutiliza el drawer.
  const bool espera =
      ctx && sesion.contexto == ctx && !valida(id) && (valida(sesion.atlas_fuentes) || sesion.espera_fuentes);
  if (espera) drawer = nullptr;
  int frame = ctx ? ImGui::GetFrameCount() : -1;
  void* renderer = io ? io->BackendRendererUserData : nullptr;
  const char* backend = io ? io->BackendRendererName : nullptr;
  if (sesion.drawer != drawer || sesion.contexto != ctx || sesion.renderer != renderer || sesion.backend != backend ||
      sesion.fuentes != fuentes || sesion.atlas_fuentes != id || frame < sesion.frame) {
    auto gen = sesion.generacion + 1;
    sesion = {};
    sesion.generacion = gen;
    sesion.drawer = drawer;
    sesion.renderer = renderer;
    sesion.backend = backend;
    sesion.contexto = ctx;
    sesion.fuentes = fuentes;
    sesion.atlas_fuentes = id;
  }
  sesion.espera_fuentes = espera;
  // Los retratos y fondos locales alcanzan 16 MiB por imagen. Se conservan
  // las texturas usadas en pantalla y en el diálogo inmediatamente anterior.
  if (frame > 0 && frame != sesion.frame && frame % 60 == 0) {
    std::erase_if(sesion.cache, [frame](const auto& par) {
      return par.first.starts_with("psp/") && par.second.ultimoUso < frame - 180;
    });
  }
  sesion.frame = frame;
}

void leerAtlas() {
  const bool nativo = uiNativaActiva();
  if ((sesion.leido && sesion.nativo == nativo) || ImGui::GetTime() < sesion.reintentar) return;
  sesion.reintentar = ImGui::GetTime() + 3;
  sesion.nativo = nativo;
  try {
    const auto ruta = nativo ? settings::UserDataRoot() / "ar_ui_nativo" / "atlas_ar_nativo.toml"
                             : b3::RutaRecursos() / "ui" / "atlas_ar.toml";
    std::ifstream in(ruta, std::ios::binary);
    if (!in) return;
    auto tabla = toml::parse(in);
    auto sprites = tabla["sprite"];
    if (!sprites.is_table()) return;
    for (size_t i = 0; i < std::size(nombres); ++i) {
      auto nodo = sprites[nombres[i]];
      auto f = nodo["file"].value<std::string>();
      if (!f || f->empty() || f->size() > 160) continue;
      // Únicamente nombres PNG relativos a ui/. No admitir rutas del sistema ni '..'.
      std::replace(f->begin(), f->end(), '\\', '/');
      for (auto prefix : {"res/another_road/ui/", "ui/"})
        if (f->starts_with(prefix)) f->erase(0, std::strlen(prefix));
      if (!f->empty() && f->find('.') == std::string::npos) *f += ".png";
      if (f->empty() || f->front() == '/' || f->find("..") != std::string::npos || f->find(':') != std::string::npos ||
          f->find('\0') != std::string::npos || !f->ends_with(".png"))
        continue;
      auto campo = [&](const char* k) {
        const auto n = nodo[k].value<int64_t>().value_or(-1);
        return n >= 0 && n <= 16384 ? int(n) : -1;
      };
      int x = campo("x"), y = campo("y"), w = campo("w"), h = campo("h");
      if (x >= 0 && y >= 0 && w > 0 && h > 0) sesion.sprites[i] = {f->substr(0, f->size() - 4), x, y, w, h};
    }
    sesion.leido = true;
  } catch (const std::exception&) {
    // Un atlas a medio escribir no deja referencias a tablas de toml++.
  }
}

template <class Leer>
Texture* recurso(const std::string& nombre, Leer leer) {
  if (!sesion.drawer) return nullptr;
  auto& r = sesion.cache[nombre];
  r.ultimoUso = sesion.frame;
  if (r.textura && (!r.textura->width || !r.textura->height)) {
    r.textura.reset();
    r.reintentar = 0;
  }
  if (!r.textura && ImGui::GetTime() >= r.reintentar) {
    // Un busto candidato que falta no aparece en plena partida: no abrirlo cada poco en el hilo del dibujo.
    r.reintentar = ImGui::GetTime() + (nombre.starts_with("psp/") || nombre.starts_with("bustos/") ? 30 : 2);
    try {
      ImagenCPU im = leer();
      if (im.w <= 0 || im.h <= 0 || im.w > 16384 || im.h > 16384 || im.rgba.size() != size_t(im.w) * im.h * 4)
        return nullptr;
      r.textura =
          sesion.drawer->CreateTexture(im.w, im.h, rex::ui::ImmediateTextureFilter::kLinear, false, im.rgba.data());
      if (!r.textura || r.textura->width != unsigned(im.w) || r.textura->height != unsigned(im.h)) {
        r.textura.reset();
        r.reintentar = ImGui::GetTime() + .25;
      }
    } catch (const std::exception&) {
      return nullptr;
    }
  }
  return r.textura.get();
}
// Enlace privado y opcional. Se admiten únicamente los PNG identificados en
// pack_sb2.h, dentro de una carpeta local ULES00789. No se escanea el disco.
const std::filesystem::path& portatil() {
  if (!sesion.ruta_portatil_leida) {
    sesion.ruta_portatil_leida = true;
    std::ifstream in(b3::RutaRecursos() / "texturas_locales.ruta", std::ios::binary);
    char destino[1024]{};
    if (in.getline(destino, sizeof destino)) {
      std::string texto(destino);
      if (!texto.empty() && texto.back() == '\r') texto.pop_back();
      if (texto.size() > 3 && texto[1] == ':' && texto.find(':', 2) == std::string::npos &&
          texto.find("..") == std::string::npos) {
        try {
          std::filesystem::path p = std::filesystem::u8path(texto);
          if (p.is_absolute() && p.filename() == "ULES00789") sesion.portatil = p;
        } catch (const std::filesystem::filesystem_error&) {
          // Una ruta inválida no impide abrir la copia sin el pack.
        }
      }
    }
  }
  return sesion.portatil;
}
Texture* png(const std::string& nombre) {
  return recurso(nombre, [&] {
    ImagenCPU im;
    // Orden de búsqueda: caché nativa de R4 (cvar ON), caché local ui/nativo (R6) y el respaldo de siempre (ui/).
    std::vector<std::filesystem::path> rutas;
    // Los bustos propios tienen identidad y orientación por archivo. Las cachés
    // nativas antiguas pueden contener otro dibujo bajo el mismo nombre.
    if (nombre.starts_with("psp/")) {
      if (!retratos::FichaLocal(nombre) || portatil().empty()) return im;
      rutas.push_back(portatil() / (nombre.substr(4) + ".png"));
    } else {
      if (!nombre.starts_with("bustos/")) {
        if (uiNativaActiva()) rutas.push_back(settings::UserDataRoot() / "ar_ui_nativo" / (nombre + ".png"));
        rutas.push_back(b3::RutaRecursos() / "ui" / "nativo" / (nombre + ".png"));
      }
      rutas.push_back(b3::RutaRecursos() / "ui" / (nombre + ".png"));
    }
    std::ifstream in;
    for (const auto& ruta : rutas) {
      in.open(ruta, std::ios::binary | std::ios::ate);
      if (in) break;
      in.clear();
    }
    if (!in || in.tellg() < 24 || in.tellg() > 64 * 1024 * 1024) return im;
    std::vector<uint8_t> bytes(static_cast<size_t>(in.tellg()));
    if (!in.seekg(0).read(reinterpret_cast<char*>(bytes.data()), bytes.size())) return im;
    // Un PNG con el mismo tamaño puede pertenecer a otro traje o a otro
    // personaje. Verificar los bytes que se van a decodificar al cargar en caché.
    const auto* ficha = retratos::FichaLocal(nombre);
    if (ficha && ficha->marco.forma >= 0 &&
        launcher::Sha256Hex(bytes.data(), bytes.size()) != ficha->huella) return im;
    if (nombre == retratos::kLaminaSB2 && launcher::Sha256Hex(bytes.data(), bytes.size()) !=
        "30e6bb71768bd43024c8a2ee50e380f8132cb1572e6f2d1988ff7496b230f549") return im;
    auto dim = [&](int p) {
      return (unsigned(bytes[p]) << 24) | (bytes[p + 1] << 16) | (bytes[p + 2] << 8) | bytes[p + 3];
    };
    if (std::memcmp(bytes.data(), "\x89PNG\r\n\x1a\n", 8) || dim(16) > 16384 || dim(20) > 16384 ||
        uint64_t(dim(16)) * dim(20) > 64 * 1024 * 1024)
      return im;
    im.rgba = rex::ui::DecodeImageRGBA(bytes.data(), bytes.size(), im.w, im.h);
    return im;
  });
}
bool ajustar(ImDrawList* dl, ImTextureID id, float w, float h, ImVec2 p0, ImVec2 p1, bool cubrir, ImU32 tint,
             bool espejo = false, ImVec2 uv1 = {1, 1}) {
  float ancho = p1.x - p0.x, alto = p1.y - p0.y;
  if (!dl || !valida(id) || w <= 0 || h <= 0 || ancho <= 0 || alto <= 0) return false;
  float k = cubrir ? std::max(ancho / w, alto / h) : std::min(ancho / w, alto / h);
  ImVec2 a{p0.x + (ancho - k * w) / 2, p0.y + (alto - k * h) / 2};
  if (cubrir) dl->PushClipRect(p0, p1, true);
  dl->AddImage(id, a, {a.x + w * k, a.y + h * k}, {espejo ? uv1.x : 0, 0}, {espejo ? 0 : uv1.x, uv1.y}, tint);
  if (cubrir) dl->PopClipRect();
  return true;
}
}  // namespace

void IniciarFotogramaAR() {
  sincronizar(launcher::PreviewDrawer());
}
bool GraficosDisponiblesAR() {
  return sesion.drawer != nullptr;
}
unsigned GeneracionAR() {
  return sesion.generacion;
}
ImTextureID TexturaAR(const std::string& nombre) {
  return reinterpret_cast<ImTextureID>(png(nombre));
}
ImTextureID TexturaGeneradaAR(const std::string& nombre, int w, int h,
                              const std::function<std::vector<uint8_t>()>& crear) {
  return reinterpret_cast<ImTextureID>(recurso(nombre, [&] {
    ImagenCPU im;
    im.w = w;
    im.h = h;
    im.rgba = crear();
    return im;
  }));
}

bool DrawAtlasSprite(ImDrawList* dl, Sprite clave, ImVec2 p0, ImVec2 p1, ImU32 tint) {
  if (!dl || !sesion.drawer || size_t(clave) >= sesion.sprites.size() || p1.x <= p0.x || p1.y <= p0.y) return false;
  leerAtlas();
  auto& r = sesion.sprites[size_t(clave)];
  if (r.archivo.empty()) return false;
  auto* tex = png(r.archivo);
  if (!tex) return false;
  if (!r.lista) {
    const float w = float(tex->width), h = float(tex->height);
    if (r.x + r.w > w || r.y + r.h > h) return false;
    r.uv0 = {r.x / w, r.y / h};
    r.uv1 = {(r.x + r.w) / w, (r.y + r.h) / h};
    r.lista = true;
  }
  // Las bandas de relleno, marcos y tuberías son extensibles. Los emblemas,
  // textos ilustrados y figuras conservan la proporción del recorte fuente.
  const bool cubrir = clave == Sprite::ending_alt_dusk || clave == Sprite::flight_speedlines;
  const bool ajustarArte = cubrir || (clave >= Sprite::stage_lbl_start && clave <= Sprite::stage_lbl_end) ||
                           (clave >= Sprite::rank_orb_z && clave <= Sprite::rank_orb_d) ||
                           (clave >= Sprite::card_sil_0 && clave <= Sprite::card_val_u9) ||
                           (clave >= Sprite::city_earth_tower && clave <= Sprite::city_namek_ruin) ||
                           (clave >= Sprite::banner_mission && clave <= Sprite::rank_3d_d) ||
                           clave == Sprite::battle_label || clave == Sprite::badge_sos ||
                           clave == Sprite::ending_thank_you;
  if (ajustarArte) {
    float x = (p1.x - p0.x) / r.w, y = (p1.y - p0.y) / r.h;
    float k = cubrir ? std::max(x, y) : std::min(x, y);
    if (cubrir) dl->PushClipRect(p0, p1, true);
    p0.x += (p1.x - p0.x - k * r.w) * .5f;
    p0.y += (p1.y - p0.y - k * r.h) * .5f;
    p1 = {p0.x + k * r.w, p0.y + k * r.h};
  }
  dl->AddImage(reinterpret_cast<ImTextureID>(tex), p0, p1, r.uv0, r.uv1, tint);
  if (cubrir) dl->PopClipRect();
  return true;
}
bool DibujarImagenAR(ImDrawList* dl, const std::string& nombre, ImVec2 p0, ImVec2 p1, bool cubrir, ImU32 tint) {
  auto* tex = png(nombre);
  if (const auto* local = retratos::FichaLocal(nombre); local && local->marco.forma == -3) {
    // El paisaje opaco ocupa 1920 por 1088 dentro de una textura cuadrada.
    if (!tex || tex->width != local->ancho || tex->height != local->alto) return false;
    const auto& m = local->marco;
    return ajustar(dl, reinterpret_cast<ImTextureID>(tex), float(m.Ancho()), float(m.Alto()),
                   p0, p1, cubrir, tint, false,
                   {(m.finX - .5f) / tex->width, (m.finY - .5f) / tex->height});
  }
  return tex &&
         ajustar(dl, reinterpret_cast<ImTextureID>(tex), float(tex->width), float(tex->height), p0, p1, cubrir, tint);
}
bool NueveCortesAR(ImDrawList* dl, const std::string& nombre, ImVec2 p0, ImVec2 p1, float margen) {
  auto* tex = png(nombre);
  if (!dl || !tex || p1.x <= p0.x || p1.y <= p0.y) return false;
  const float m = std::min({margen, (p1.x - p0.x) * .5f, (p1.y - p0.y) * .5f});
  float x[] = {p0.x, p0.x + m, p1.x - m, p1.x}, y[] = {p0.y, p0.y + m, p1.y - m, p1.y};
  const float borde = std::min(tex->width, tex->height) * .22f;
  float u[] = {0, borde / tex->width, 1 - borde / tex->width, 1},
        v[] = {0, borde / tex->height, 1 - borde / tex->height, 1};
  for (int j = 0; j < 3; j++)
    for (int i = 0; i < 3; i++)
      dl->AddImage(reinterpret_cast<ImTextureID>(tex), {x[i], y[j]}, {x[i + 1], y[j + 1]}, {u[i], v[j]},
                   {u[i + 1], v[j + 1]});
  return true;
}
bool ProbarRecuperacionAR() {
  if (!TexturaAR("suelo_0")) return false;
  sincronizar(nullptr);
  if (TexturaAR("suelo_0")) return false;
  IniciarFotogramaAR();
  return TexturaAR("suelo_0") && TexturaAR("corte_0") && TexturaAR("fondo_0");
}
}  // namespace dbz3::another_road
