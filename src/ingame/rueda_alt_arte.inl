// Hilo de lectura bajo demanda. Sólo el dibujante crea o suelta texturas.
#include "native_ui.h"
#include "../region.h"
#include "../launcher/settings.h"
#include <condition_variable>
#include <deque>
#include <optional>
#include <set>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include "rueda_alt_atlas.inl"

namespace dbz3::ingame::rueda_alt {
namespace {
// Texturas con varios recortes o UVs en píxeles sobre el lienzo medido en el
// AFS (US/EU coinciden en 2029/0, 2027/15,16,25 y 2027/3..10; los rótulos
// localizados de 2027/26..64 se miden por su propio pic.w/pic.h).
bool EsSubAtlasNativo(int entrada, int n) {
  if (entrada == 2027) return (n >= 3 && n <= 10) || n == 15 || n == 16 || n == 25;
  if (entrada == 2029) return n == 0 || n == 13 || n == 14;
  return false;
}
// Lienzo base HD medido en data_usi.afs / data_eng.afs (auditar_dds.py).
bool TamanoBaseNativa(int entrada, int n, float& w, float& h) {
  if (entrada == 2027) {
    if (n >= 3 && n <= 10) { w = 512; h = 128; return true; }
    if (n == 15) { w = 128; h = 512; return true; }
    if (n == 16) { w = 128; h = 64; return true; }
    if (n == 25) { w = 512; h = 64; return true; }
  } else if (entrada == 2029) {
    if (n == 0) { w = 128; h = 64; return true; }
    if (n == 13 || n == 14) { w = 512; h = 128; return true; }
  }
  return false;
}
class Retratos {
  static constexpr int kClaveRotulo = 1000000;
  static constexpr std::pair<std::string_view, const char*> kIdiomas[] = {{"es","spn"},{"fr","fra"},{"de","ger"},{"it","ita"}};
  struct Trabajo { int key; std::string mod; Icono icono; };
  AtlasRueda atlas;
  struct Textura {
    std::unique_ptr<rex::ui::ImmediateTexture> tex;
    style::Pic pic;
    int usada = 0;
  };
  std::unordered_map<int, Textura> cache;
  std::mutex mu;
  std::condition_variable cv;
  bool parar = false;
  std::deque<Trabajo> pedidos;
  std::unordered_set<int> esperando;
  std::deque<std::pair<int, native_ui::Image>> hechas;
  std::filesystem::path afs, mods;
  std::filesystem::path archivo_fav = settings::UserDataRoot() / "rueda_alt_favoritos.txt";
  std::optional<std::set<int>> cargados, guardar;
  std::thread lector;

  // 2027: tiras 03..10, paréntesis 13/14 y fondo de cursor 22/23.
  // Índice: ordinal de DDS dentro del banco original, nunca del mod ampliado.
  struct Banco { std::vector<uint8_t> datos; std::vector<size_t> dds; };
  std::unordered_map<int,Banco> bancos;
  native_ui::Image Pieza(int clave) {
    const int idioma = clave/kClaveRotulo;   // 0 = inglés, el del propio `afs`
    clave %= kClaveRotulo;
    const int entrada = clave < 100 ? 2027 : clave/100, n = clave%100;
    auto [it,nuevo] = bancos.try_emplace(entrada+idioma*kClaveRotulo);
    auto& [banco,dds] = it->second;
    if (nuevo) {
      if (idioma) banco = native_ui::LeerEntrada(afs.parent_path()/(std::string("data_")+kIdiomas[idioma-1].second+".afs"),entrada);
      if (banco.empty()) banco = native_ui::LeerEntrada(afs,entrada);
      for (size_t i = 0; i + 128 <= banco.size(); ++i)
        if (banco[i] == 'D' && !std::memcmp(banco.data() + i, "DDS |", 5)) dds.push_back(i);
    }
    native_ui::Image im;
    if (size_t(n) < dds.size()) native_ui::DecodificarDds(std::span<const uint8_t>(banco).subspan(dds[n]), im);
    if (EsSubAtlasNativo(entrada, n)) return im;  // UVs proporcionales al lienzo completo
    Recortar(im);
    return im;
  }
  static void Recortar(native_ui::Image& im) {
    int l=im.w, t=im.h, r=0, b=0;
    if (im.rgba.empty()) return;
    for (int y=0;y<im.h;++y) for (int x=0;x<im.w;++x) if (im.rgba[4*(y*im.w+x)+3]>8) {
      l=std::min(l,x); r=std::max(r,x+1); t=std::min(t,y); b=std::max(b,y+1);
    }
    if (l>=r || t>=b) { im={}; return; }
    for (int y=t;y<b;++y) std::memmove(im.rgba.data()+4*(y-t)*(r-l),im.rgba.data()+4*(y*im.w+l),4*(r-l));
    im.w=r-l; im.h=b-t; im.rgba.resize(im.w*im.h*4);
  }
  native_ui::Image Mod(const std::string& carpeta, const Icono& icono) {
    if (carpeta.empty() || carpeta == "." || carpeta == ".." || carpeta.find_first_of("/\\:") != std::string::npos) return {};
    const std::u8string u8(reinterpret_cast<const char8_t*>(carpeta.data()),
                           reinterpret_cast<const char8_t*>(carpeta.data() + carpeta.size()));
    const auto dir = mods / std::filesystem::path(u8) / "ui";
    for (auto nombre : {"_vista/icono.png", "icono.png", "_vista/hud.png"}) {
      std::ifstream f(dir / nombre, std::ios::binary | std::ios::ate);
      if (!f) continue;
      const auto bytes = std::streamoff(f.tellg());
      if (bytes < 24 || bytes > 4 * 1024 * 1024) continue;
      std::vector<uint8_t> png(static_cast<size_t>(bytes));
      if (!f.seekg(0).read(reinterpret_cast<char*>(png.data()), bytes) ||
          std::memcmp(png.data(), "\x89PNG\r\n\x1a\n", 8)) continue;
      auto dim = [&](int p) { return png[p] == 0 && png[p+1] == 0 && (png[p+2]*256 + png[p+3]) <= 512; };
      if (!dim(16) || !dim(20)) continue;
      native_ui::Image im;
      im.rgba = rex::ui::DecodeImageRGBA(png.data(), png.size(), im.w, im.h);
      if (!im.rgba.empty()) return im;
    }
    return atlas.Recorte(mods, icono);
  }
  void Leer() {
    {
      std::set<int> ids;
      std::ifstream in(archivo_fav);
      for (int id; in >> id;) if (id >= 0) ids.insert(id);
      std::lock_guard lock(mu);
      cargados.emplace(std::move(ids));
    }
    for (;;) {
      Trabajo t;
      {
        std::unique_lock lock(mu);
        cv.wait(lock, [&]{ return parar || guardar || (!pedidos.empty() && hechas.size() < 24); });
        if (guardar) {
          auto ids = std::move(*guardar);
          guardar.reset();
          lock.unlock();
          auto tmp = archivo_fav;
          tmp += ".tmp";
          std::ofstream out(tmp);
          for (int id : ids) out << id << '\n';
          out.close();
          std::error_code ec;
          if (out) std::filesystem::rename(tmp, archivo_fav, ec);
          if (!out || ec) REXLOG_WARN("rueda_alt: favoritos sólo en memoria");
          continue;
        }
        if (parar) return;
        t = std::move(pedidos.front()); pedidos.pop_front();
      }
      native_ui::Image im;
      try {
        if (t.key < 0) im=Pieza(-t.key);
        else if (t.key >= kClaveRotulo) { im=atlas.Recorte(mods,t.icono,true); Recortar(im); }
        else { im=Mod(t.mod,t.icono); Recortar(im); }
      }
      catch (const std::exception&) { im = {}; }
      std::lock_guard lock(mu);
      hechas.emplace_back(t.key, std::move(im));
    }
  }
 public:
  static constexpr size_t kCache = 640;   // cara y rótulo de cada añadido
  Retratos() : mods(ModsRoot()) {
    const auto root = HostDataRoot();
    afs = settings::Region() == "eu" ? root / "eu" / "data_eng.afs" : root / "us" / "data_usi.afs";
    lector = std::thread([this]{ Leer(); });
  }
  ~Retratos() {
    { std::lock_guard lock(mu); parar = true; }
    cv.notify_one();
    lector.join();
  }
  bool Favoritos(std::set<int>& ids) {
    std::lock_guard lock(mu);
    if (!cargados) return false;
    ids = std::move(*cargados);
    cargados.reset();
    return true;
  }
  void Guardar(const std::set<int>& ids) {
    { std::lock_guard lock(mu); guardar = ids; }
    cv.notify_one();
  }
  void Subir() {
    auto* drawer = launcher::PreviewDrawer();
    if (!drawer) return;
    const int frame = ImGui::GetFrameCount();
    // Por tiempo y no por número: una página entera entra en pocos cuadros sin tirón.
    const auto fin = std::chrono::steady_clock::now() + std::chrono::microseconds(2000);
    while (std::chrono::steady_clock::now() < fin) {
      std::pair<int, native_ui::Image> item;
      {
        std::lock_guard lock(mu);
        if (hechas.empty()) break;
        item = std::move(hechas.front()); hechas.pop_front();
        esperando.erase(item.first);
      }
      cv.notify_one();
      auto& im = item.second;
      auto& slot = cache[item.first];
      slot.usada = frame;
      if (!im.rgba.empty()) {
        slot.tex = drawer->CreateTexture(uint32_t(im.w), uint32_t(im.h), rex::ui::ImmediateTextureFilter::kLinear,
                                         false, im.rgba.data());
        if (slot.tex) slot.pic = {reinterpret_cast<ImTextureID>(slot.tex.get()), float(im.w), float(im.h)};
      }
    }
    // Todo el elenco cabe caliente (84x84 cada cara); no soltar recursos del cuadro en curso.
    while (cache.size() > kCache) {
      auto vieja = cache.end();
      for (auto i = cache.begin(); i != cache.end(); ++i)
        if (i->first >= 0 && i->second.usada + 4 < frame &&
            (vieja == cache.end() || i->second.usada < vieja->second.usada)) vieja = i;
      if (vieja == cache.end()) break;
      cache.erase(vieja);
    }
  }
  style::Pic Pedir(int key, const std::string& mod = {}, const Icono& icono = {}) {
    if (auto it = cache.find(key); it != cache.end()) {
      it->second.usada = ImGui::GetFrameCount();
      return it->second.pic;
    }
    std::lock_guard lock(mu);
    if (esperando.insert(key).second) {
      if (pedidos.size() >= 96) { esperando.erase(pedidos.front().key); pedidos.pop_front(); }
      pedidos.push_back({key, mod, icono});
      cv.notify_one();
    }
    return {};
  }
  // Rótulos de nombre de la rueda: el nativo en el idioma del juego y el que roster_build.py hizo para cada añadido.
  int ClaveNativo(int n) const {
    const std::string_view idioma = i18n::LangCode();
    for (size_t i = 0; i < std::size(kIdiomas); ++i) if (idioma == kIdiomas[i].first) return -(n + int(i+1)*kClaveRotulo);
    return -n;
  }
  static int ClaveRotulo(int id) { return id + kClaveRotulo; }
  bool Tiene(int key) const { return cache.count(key) != 0; }
  bool Ocioso() { std::lock_guard lock(mu); return esperando.empty(); }
  // Tiras de caras, cursores, títulos, placas y texturas de agua que pide la rejilla nada más abrirse.
  void Calentar() {
    static bool hecho = false;
    if (std::exchange(hecho, true)) { CalentarExtras(); return; }
    for (int n : {3,4,5,6,7,8,9,10,13,14,15,16,17,18,22,23,24,25}) Pedir(-n);
    for (int n : {0,9,10,13,14}) Parte(2029, n);
    for (int n : {4,5,6,9}) Parte(2057, n);
    style::Img("bola_estrella");
  }
  // Después, las caras y los rótulos de los añadidos: hoja a hoja (el atlas sólo guarda una descomprimida) y en tandas
  // cortas, para no pasar del tope de `pedidos` ni ponerse por delante de lo que pida la pantalla.
  // La lista queda fija en ApplyAtLaunch, antes de crearse el panel.
  void CalentarExtras() {
    static std::vector<Trabajo> orden;
    static size_t puestos = 0;
    static std::chrono::steady_clock::time_point inicio;
    const auto& extras = roster::WheelExtras();
    if (extras.empty() || (puestos && puestos > orden.size()) || !Ocioso()) return;
    if (orden.empty()) {
      inicio = std::chrono::steady_clock::now();
      for (const auto& m : extras) {
        Trabajo t{m.id, m.mod.empty() ? "_roster" : m.mod, {}};
        std::copy_n(m.cell.icon, 5, t.icono.begin());
        orden.push_back(t);
        t.key = ClaveRotulo(m.id);
        std::copy_n(m.cell.name, 5, t.icono.begin());
        orden.push_back(std::move(t));
      }
      std::stable_sort(orden.begin(), orden.end(), [](const auto& a, const auto& b) {
        return std::pair(a.key >= kClaveRotulo, a.icono[0]) < std::pair(b.key >= kClaveRotulo, b.icono[0]);
      });
    }
    if (puestos == orden.size()) {
      ++puestos;
      REXLOG_INFO("rueda_alt: {} caras y rótulos de añadidos listos en {} ms", orden.size(),
                  std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - inicio).count());
      return;
    }
    for (int k = 0; k < 16 && puestos < orden.size(); ++k, ++puestos)
      Pedir(orden[puestos].key, orden[puestos].mod, orden[puestos].icono);
  }
  style::Pic Parte(int entrada, int n) { return Pedir(entrada==2027 ? -n : -100*entrada-n); }
};
}  // namespace
}  // namespace dbz3::ingame::rueda_alt
