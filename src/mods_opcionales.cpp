// dbz3 - Mods opcionales: lector comun (ver mods_opcionales.h). Solo lee ficheros del jugador (mods/ y su ISO).
#include "mods_opcionales.h"

#include "heroe_api.h"   // HER-06 v2: pistas premio
#include "launcher/i18n.h"
#include "launcher/settings.h"
#include "mods.h"
#include "net/netplay.h"
#include "pasarela.h"
#include "region.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <cmath>
#include <windows.h>
#endif
#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>

namespace dbz3::opcional {
namespace {

bool EndsWith(const std::string& s, const std::string& suf) {
  return s.size() >= suf.size() && s.compare(s.size() - suf.size(), suf.size(), suf) == 0;
}

// id logico por convencion: "opc_b2_musica_combate" -> "b2.musica_combate" (juego.resto). El toml puede
// fijarlo con [opcional] id = "..."; si no, se usa la carpeta tal cual cuando no sigue la convencion.
std::string IdDeCarpeta(const std::string& carpeta) {
  std::string s = carpeta;
  if (s.rfind("opc_", 0) == 0) s.erase(0, 4);
  const size_t guion = s.find('_');
  if (guion != std::string::npos && guion > 0) s = s.substr(0, guion) + "." + s.substr(guion + 1);
  return s;
}

double AhoraMs() {
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::mutex g_mu;
std::shared_ptr<const std::vector<Mod>> g_cache;
double g_cache_ms = -1e18;

toml::table LeerToml(const std::filesystem::path& p) {
  try {
    return toml::parse_file(rex::path_to_utf8(p));
  } catch (const std::exception& ex) {
    REXLOG_WARN("dbz3 opcional: {} no se pudo leer: {}", rex::path_to_utf8(p), ex.what());
    return {};
  }
}

std::string CarpetasManifest(const std::filesystem::path& dir, const std::string& clave) {
  std::ifstream in(dir / "manifest.txt");
  std::string line;
  while (std::getline(in, line)) {
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
    const size_t eq = line.find('=');
    if (eq == std::string::npos || line.compare(0, eq, clave) != 0 || line.size() <= eq) continue;
    std::string v = line.substr(eq + 1);
    while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.erase(v.begin());
    return v;
  }
  return {};
}

// Conserva la prioridad del primer id o nombre de carpeta coincidente.
const Mod* Encontrar(const std::vector<Mod>& lista, const std::string& id) {
  for (const Mod& m : lista) {
    if (m.id == id || m.carpeta == id) return &m;
  }
  return nullptr;
}

const Mod* Encontrar(const std::string& id, std::shared_ptr<const std::vector<Mod>>& keep) {
  keep = Listar();
  return Encontrar(*keep, id);
}

// Nodo del opcional.toml: `clave` (admite puntos) en la raiz y, si no esta, dentro de [opcional].
const toml::node* Nodo(const Mod& m, const std::string& clave) {
  auto navegar = [&](const toml::table& raiz) -> const toml::node* {
    const toml::node* n = &raiz;
    size_t p = 0;
    while (p <= clave.size()) {
      const size_t d = clave.find('.', p);
      const std::string k = clave.substr(p, d == std::string::npos ? std::string::npos : d - p);
      const toml::table* t = n ? n->as_table() : nullptr;
      if (!t) return nullptr;
      n = t->get(k);
      if (d == std::string::npos) return n;
      p = d + 1;
    }
    return nullptr;
  };
  if (const toml::node* n = navegar(m.datos)) return n;
  if (const toml::table* op = m.datos.get("opcional") ? m.datos.get("opcional")->as_table() : nullptr) return navegar(*op);
  return nullptr;
}

long long EnteroDe(const Mod* m, const std::string& clave, long long defecto) {
  const toml::node* n = m ? Nodo(*m, clave) : nullptr;
  if (const toml::value<int64_t>* v = n ? n->as_integer() : nullptr) return v->get();
  return defecto;
}

std::string TextoDe(const Mod* m, const std::string& clave, const std::string& defecto) {
  const toml::node* n = m ? Nodo(*m, clave) : nullptr;
  if (const toml::value<std::string>* v = n ? n->as_string() : nullptr) return v->get();
  return defecto;
}

std::vector<std::string> ClavesDe(const Mod* m, const std::string& tabla) {
  std::vector<std::string> out;
  const toml::node* n = m ? Nodo(*m, tabla) : nullptr;
  const toml::table* t = n ? n->as_table() : nullptr;
  if (!t) return out;
  for (auto&& [k, v] : *t) {
    (void)v;
    out.push_back(std::string(k.str()));
  }
  return out;
}

// ---- ISO9660 de solo lectura (extraer un fichero de la copia del jugador; nada se reparte) ----
constexpr uint32_t kSector = 2048;

uint32_t U32le(const std::vector<uint8_t>& b, size_t o) {
  return o + 4 <= b.size() ? uint32_t(b[o]) | uint32_t(b[o + 1]) << 8 | uint32_t(b[o + 2]) << 16 | uint32_t(b[o + 3]) << 24
                           : 0;
}
std::string Mayus(std::string s) {
  for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
  return s;
}
std::vector<uint8_t> LeerIso(std::ifstream& f, uint64_t off, uint32_t n) {
  std::vector<uint8_t> b(n);
  f.clear();
  f.seekg(std::streamoff(off));
  f.read(reinterpret_cast<char*>(b.data()), std::streamsize(n));
  b.resize(size_t(std::max<std::streamsize>(0, f.gcount())));
  return b;
}
// Baja por el arbol comparando la ruta en mayusculas; `quiero` = "USR/MOVIE_EU.SFD".
bool IsoBuscar(std::ifstream& f, uint32_t lba, uint32_t tam, const std::string& quiero, const std::string& prefijo,
               int prof, uint32_t& out_lba, uint32_t& out_tam) {
  if (prof > 8 || tam > (64u << 20)) return false;
  const std::vector<uint8_t> d = LeerIso(f, uint64_t(lba) * kSector, (tam + kSector - 1) / kSector * kSector);
  for (size_t o = 0; o + 33 <= d.size();) {
    const uint8_t len = d[o];
    if (len == 0) {   // el resto del sector va vacio
      o = (o / kSector + 1) * kSector;
      continue;
    }
    if (o + len > d.size()) break;
    const uint32_t elba = U32le(d, o + 2), etam = U32le(d, o + 10);
    const bool dir = (d[o + 25] & 2) != 0;
    std::string n(reinterpret_cast<const char*>(&d[o + 33]), std::min<size_t>(d[o + 32], d.size() - o - 33));
    o += len;
    if (n.empty() || n[0] == '\0' || n[0] == '\1') continue;
    if (const size_t s = n.find(';'); s != std::string::npos) n.resize(s);
    const std::string full = prefijo.empty() ? Mayus(n) : prefijo + "/" + Mayus(n);
    if (full == quiero) {
      if (dir) return false;
      out_lba = elba;
      out_tam = etam;
      return true;
    }
    if (dir && quiero.rfind(full + "/", 0) == 0 &&
        IsoBuscar(f, elba, etam, quiero, full, prof + 1, out_lba, out_tam))
      return true;
  }
  return false;
}
bool ExtraerDeIso(const std::filesystem::path& iso, const std::string& ruta, const std::filesystem::path& destino) {
  std::ifstream f(iso, std::ios::binary);
  if (!f) return false;
  const std::vector<uint8_t> pvd = LeerIso(f, uint64_t(16) * kSector, kSector);
  if (pvd.size() < 2048 || std::memcmp(pvd.data() + 1, "CD001", 5) != 0) return false;
  const uint32_t raiz_lba = U32le(pvd, 156 + 2), raiz_tam = U32le(pvd, 156 + 10);
  std::string quiero = Mayus(ruta);
  for (char& c : quiero)
    if (c == '\\') c = '/';
  uint32_t lba = 0, tam = 0;
  if (!IsoBuscar(f, raiz_lba, raiz_tam, quiero, "", 0, lba, tam) || !tam) return false;
  std::filesystem::path parcial = destino;
  parcial += ".parcial";   // y al final un rename: nunca queda un fichero a medias con el nombre bueno
  {
    std::ofstream out(parcial, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    for (uint64_t off = 0; off < tam;) {
      const uint32_t n = uint32_t(std::min<uint64_t>(1u << 20, tam - off));
      const std::vector<uint8_t> b = LeerIso(f, uint64_t(lba) * kSector + off, n);
      if (b.empty()) return false;
      out.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
      off += b.size();
    }
    if (!out.good()) return false;
  }
  std::error_code ec;
  std::filesystem::rename(parcial, destino, ec);
  REXLOG_INFO("dbz3 opcional: extraido {} de la ISO a {} ({} bytes)", ruta, rex::path_to_utf8(destino), tam);
  return !ec;
}

// PRUEBAS (tools/pruebas.py): DBZ3_TEST_OPCIONAL="id1,id2" los da por activos sin tocar mods/.
bool Forzado(const std::string& id) {
  const char* t = std::getenv("DBZ3_TEST_OPCIONAL");
  if (!t) return false;
  const std::string s = "," + std::string(t) + ",";
  return s.find("," + id + ",") != std::string::npos;
}

}  // namespace

std::shared_ptr<const std::vector<Mod>> Listar() {
  std::lock_guard<std::mutex> lk(g_mu);
  const double ms = AhoraMs();
  if (g_cache && ms - g_cache_ms < 2000) return g_cache;
  auto out = std::make_shared<std::vector<Mod>>();
  std::error_code ec;
  for (auto [it, iec] = std::pair{std::filesystem::directory_iterator(ModsRoot(), ec), std::error_code{}};
       !iec && it != std::filesystem::directory_iterator(); it.increment(iec)) {
    const std::string carpeta = rex::path_to_utf8(it->path().filename());
    if (carpeta.empty() || carpeta[0] == '.' || !it->is_directory(ec)) continue;
    const std::filesystem::path toml = it->path() / "opcional.toml";
    if (!std::filesystem::exists(toml, ec)) continue;   // no es un mod opcional
    Mod m;
    m.carpeta = carpeta;
    m.datos = LeerToml(toml);
    m.textos = LeerToml(it->path() / "textos.toml");
    m.activo = !EndsWith(carpeta, ".disabled") && !std::filesystem::exists(it->path() / ".disabled", ec);
    m.id = IdDeCarpeta(carpeta);
    if (const toml::table* op = m.datos.get("opcional") ? m.datos.get("opcional")->as_table() : nullptr)
      if (const toml::node* id = op->get("id"))
        if (const toml::value<std::string>* s = id->as_string()) m.id = s->get();
    out->push_back(std::move(m));
  }
  std::sort(out->begin(), out->end(), [](const Mod& a, const Mod& b) { return a.carpeta < b.carpeta; });
  g_cache = out;
  g_cache_ms = ms;
  return out;
}

void Refrescar() {
  {
    std::lock_guard<std::mutex> lk(g_mu);
    g_cache_ms = -1e18;
  }
  musica::RefrescarPistas();
}

bool Activo(const std::string& id) {
  if (Forzado(id)) return true;
  std::shared_ptr<const std::vector<Mod>> keep;
  const Mod* m = Encontrar(id, keep);
  return m && m->activo;
}

bool Desactivado(const std::string& id) {
  if (Forzado(id)) return false;
  std::shared_ptr<const std::vector<Mod>> keep;
  const Mod* m = Encontrar(id, keep);
  return m && !m->activo;
}

long long Entero(const std::string& id, const std::string& clave, long long defecto) {
  std::shared_ptr<const std::vector<Mod>> keep;
  return EnteroDe(Encontrar(id, keep), clave, defecto);
}

std::string Texto(const std::string& id, const std::string& clave, const std::string& defecto) {
  std::shared_ptr<const std::vector<Mod>> keep;
  return TextoDe(Encontrar(id, keep), clave, defecto);
}

std::vector<int> Lista(const std::string& id, const std::string& clave) {
  std::vector<int> out;
  std::shared_ptr<const std::vector<Mod>> keep;
  const Mod* m = Encontrar(id, keep);
  const toml::node* n = m ? Nodo(*m, clave) : nullptr;
  const toml::array* a = n ? n->as_array() : nullptr;
  if (!a) return out;
  for (const toml::node& e : *a)
    if (const toml::value<int64_t>* v = e.as_integer()) out.push_back(int(v->get()));
  return out;
}

std::vector<std::string> Claves(const std::string& id, const std::string& tabla) {
  std::shared_ptr<const std::vector<Mod>> keep;
  return ClavesDe(Encontrar(id, keep), tabla);
}

std::string Nombre(const Mod& m, const std::string& idioma) {
  const toml::node* n = m.textos.get("nombre_" + idioma);
  if (const toml::value<std::string>* v = n ? n->as_string() : nullptr) return v->get();
  std::string v = CarpetasManifest(ModsRoot() / m.carpeta, "name");
  return v.empty() ? m.carpeta : v;
}

std::string Descripcion(const Mod& m, const std::string& idioma) {
  const toml::node* n = m.textos.get("descripcion_" + idioma);
  if (const toml::value<std::string>* v = n ? n->as_string() : nullptr) return v->get();
  return CarpetasManifest(ModsRoot() / m.carpeta, "description");
}

std::filesystem::path ArchivoDeJuegoPs2(const std::string& juego, const std::string& ruta) {
  const std::string clave = juego == "b2" ? "budokai 2" : juego == "iw" ? "infinite world" : juego;
  const std::filesystem::path j = pasarela::BuscarJuego(clave);
  if (j.empty()) {
    REXLOG_WARN("dbz3 opcional: sin copia de {} en ps2_games (falta la ISO para {})", juego, ruta);
    return {};
  }
  std::error_code ec;
  if (std::filesystem::is_directory(j, ec)) {   // carpeta extraida: el fichero tal cual
    const std::filesystem::path p = j / std::filesystem::path(ruta);
    if (std::filesystem::is_regular_file(p, ec)) return p;
    REXLOG_WARN("dbz3 opcional: {} no esta en la carpeta {}", ruta, rex::path_to_utf8(j));
    return {};
  }
  // ISO: extraer a la cache (una vez; la ISO no se toca)
  const std::filesystem::path cache = dbz3::settings::UserDataRoot() / "cache_ps2";
  const std::filesystem::path destino = cache / std::filesystem::path(juego) / std::filesystem::path(ruta).filename();
  if (std::filesystem::is_regular_file(destino, ec)) return destino;
  std::filesystem::create_directories(cache, ec);
  if (!ExtraerDeIso(j, ruta, destino)) {
    REXLOG_WARN("dbz3 opcional: no se pudo extraer {} de {}", ruta, rex::path_to_utf8(j));
    return {};
  }
  return std::filesystem::is_regular_file(destino, ec) ? destino : std::filesystem::path();
}

}  // namespace dbz3::opcional

// ---------------------------------------------------------------------------------------------------------
// G05: selector de musica de combate (ver mods_opcionales.h). Backend sin UI: enumera pistas ADX reales de
// la copia del jugador y guarda la eleccion. La reproduccion usa pasarela::OirMusicaPs2 (misma via que el
// tablero de B2 y los menus de IW), asi que no hace falta otro decodificador.
// ---------------------------------------------------------------------------------------------------------
namespace dbz3::musica {
namespace {

uint32_t Be32(const std::vector<uint8_t>& b, size_t o) {
  return o + 4 <= b.size() ? uint32_t(b[o]) << 24 | uint32_t(b[o + 1]) << 16 | uint32_t(b[o + 2]) << 8 | b[o + 3] : 0;
}

bool CabeceraAdx(pasarela::AfsPs2& afs, int entrada, int& hz, int& canales, double& segundos) {
  if (entrada < 0) return false;
  const std::vector<uint8_t> h = afs.Entrada(size_t(entrada), 32);
  if (h.size() < 32 || h[0] != 0x80) return false;   // firma ADX (0x8000 big-endian)
  hz = int(Be32(h, 8));
  canales = h[7];
  const uint32_t muestras = Be32(h, 12);
  if (hz < 8000 || hz > 48000 || canales < 1 || canales > 2) return false;
  segundos = hz > 0 ? double(muestras) / hz : 0.0;
  return true;
}

std::filesystem::path BaseDeJuego(const std::string& juego) {
  if (juego == "b3") {   // la carpeta us/ primero: AfsPs2 busca recursivamente y se quedaba con otro adx_usa.afs (copias, respaldos)
    std::error_code ec;
    const std::filesystem::path us = dbz3::HostDataRoot() / "us";
    return std::filesystem::is_directory(us, ec) ? us : dbz3::HostDataRoot();
  }
  if (juego == "b2") return pasarela::BuscarJuego("budokai 2");
  if (juego == "iw") return pasarela::BuscarJuego("infinite world");
  if (juego == "b1") return pasarela::BuscarIsoB1();
  if (juego == "t3") return pasarela::IsoPs2(5);   // ISO de Tenkaichi 3 del jugador (solo lectura)
  return {};
}

std::string NombreFuente(const std::string& juego) {
  if (juego == "b3") return "B3 HD";
  if (juego == "b2") return "Budokai 2";
  if (juego == "iw") return "Infinite World";
  if (juego == "b1") return "Budokai 1";
  if (juego == "t3") return "Tenkaichi 3";
  if (juego == "propia") return i18n::T("Mi música", "My music");
  return juego;
}

struct CatalogoPistas {
  std::vector<Pista> todas;
  std::optional<std::vector<Pista>> filtradas;
  std::chrono::steady_clock::time_point hora;
  int32_t idioma;
  uint64_t revision;
};

std::mutex g_pistas_mu;
std::optional<CatalogoPistas> g_pistas;
std::atomic<uint64_t> g_pistas_revision{0};

// Índice y duración del ADX del jugador (medidas.txt / medidas_b3ps2.txt).
// Para identificar temas repetidos se cotejaron también inicio y fin del bucle
// y el orden de los bloques del juego. Los rips suelen incluir dos vueltas
// y un fundido. Cuando sólo consta el uso en el menú, se etiqueta por función.
// T3: orden del BGM Test, zs3_00..19_US.adx de PZS3US2, 24 kHz estéreo.
struct TituloOficial {
  const char* juego;
  int entrada;
  double segundos;
  const char* titulo;
};
constexpr TituloOficial kTitulos[] = {
    {"b1", 70, 104.45, "Move Forward Fearlessly"},
    {"b1", 71, 90.80, "The Challengers"},
    {"b1", 72, 247.58, "The Battle with All My Force"},
    {"b1", 73, 98.42, "Spark of Fighting"},
    {"b1", 74, 102.62, "A Lot of 'Qi'"},
    {"b1", 75, 95.01, "Go Beyond Your Limits ~The Limit of Ki~"},
    {"b1", 76, 108.78, "Encounter"},
    {"b1", 77, 99.99, "Warrior from a Mysterious Land"},
    {"b1", 78, 137.50, "The Man Called 'C'"},
    {"b1", 79, 96.86, "World Tournament"},
    {"b1", 80, 90.01, "BUDO ~Asian Spirit~"},
    {"b1", 81, 85.27, "World Tournament Adept Final Round"},
    {"b1", 82, 77.20, "Battle of the Best"},
    {"b1", 83, 242.46, "The Sprint Towards Victory"},
    {"b1", 113, 84.10, "Running to Victory"},
    {"b1", 1137, 133.02, "Story Prologue"},
    {"b1", 1139, 123.40, "Time of Shudders"},
    {"b1", 1140, 120.22, "Full of Tears: In the Depths of Sadness"},
    {"b1", 1141, 142.27, "Like the Warm Winds"},
    {"b1", 1142, 116.28, "Anxiety Event"},
    {"b1", 1143, 184.95, "Anguish Event"},
    {"b1", 1145, 103.95, "Glory Event"},
    {"b1", 1146, 87.46, "Story Recap"},
    {"b1", 1147, 61.70, "Goodbye, Friends"},
    {"b1", 1149, 80.76, "Countdown to the Deciding Battle!"},
    {"b1", 1150, 157.41, "Budokai's Cha-La Head-Cha-La"},
    {"b1", 1151, 49.23, "Ginyu Force"},
    {"b1", 1232, 120.83, "Farewell, Friends"},
    {"b1", 1244, 25.60, "Tournament Won"},
    {"b1", 1250, 75.94, "Character Select (Edit)"},
    {"b2", 68, 105.42, "Move Forward Fearlessly"},
    {"b2", 69, 88.60, "The Challengers"},
    {"b2", 70, 248.46, "The Battle with All My Force"},
    {"b2", 71, 94.27, "Spark of Fighting"},
    {"b2", 72, 103.45, "A Lot of 'Qi'"},
    {"b2", 73, 85.47, "Go Beyond Your Limits ~The Limit of Ki~"},
    {"b2", 74, 102.84, "Encounter"},
    {"b2", 75, 98.39, "Warrior from a Mysterious Land"},
    {"b2", 76, 138.91, "The Man Called 'C'"},
    {"b2", 77, 142.80, "Fortitude ~Indomitable Spirit~"},
    {"b2", 78, 172.98, "Big Opportunity"},
    {"b2", 79, 136.64, "Wild-Natured Spirit ~Wild Soul~"},
    {"b2", 80, 135.43, "Impulse to Victory"},
    {"b2", 81, 129.19, "Do It at All Risks"},
    {"b2", 82, 125.89, "I'm Gonna Get Over ~The Other Side of the Horizon~"},
    {"b2", 83, 97.85, "World Tournament"},
    {"b2", 84, 93.93, "BUDO ~Asian Spirit~"},
    {"b2", 85, 84.93, "World Tournament Adept Final Round"},
    {"b2", 86, 81.15, "Battle of the Best"},
    {"b2", 87, 237.13, "The Sprint Towards Victory"},
    {"b2", 263, 35.00, "Goodbye, Friends"},
    {"b2", 264, 111.64, "Story Recap"},
    {"b2", 265, 150.96, "Soul With a Capital 'S'"},
    {"b2", 266, 137.31, "Only So Much Oil in the Ground"},
    {"b2", 267, 145.80, "Muscle Tower"},
    {"b2", 268, 137.52, "Under the Gibbous Moon"},
    {"b2", 269, 166.28, "Soul Vaccination"},
    {"b2", 270, 94.61, "Vegeta's Epic Bout"},
    {"b2", 271, 127.65, "We Go Nuts! ~Restless Night~"},
    {"b2", 272, 265.94, "Full of Tears: In the Depths of Sadness"},
    {"b2", 273, 142.99, "Hand-in-Hand Fight"},
    {"b2", 274, 40.83, "Like a Hot Wind"},
    {"b2", 276, 254.32, "Go For It! (Credits)"},
    {"b2", 1133, 63.54, "Breaking Free"},
    {"b2", 1134, 72.67, "Skill Shop"},
    {"b2", 1148, 90.95, "Babidi's Spaceship"},
    {"b2", 1155, 91.51, "Expectation"},
    {"b2", 1156, 85.08, "Options"},
    {"b2", 1158, 20.11, "Main Menu"},
    {"b2", 1159, 43.51, "Expectation (Load / Save)"},
    {"b2", 1160, 101.48, "World Tournament Select Screen"},
    {"b3", 122, 105.42, "Move Forward Fearlessly"},
    {"b3", 123, 88.60, "The Challengers"},
    {"b3", 124, 247.58, "The Battle with All My Force"},
    {"b3", 125, 98.83, "Warrior from a Mysterious Land"},
    {"b3", 126, 137.50, "The Man Called 'C'"},
    {"b3", 127, 140.44, "Fortitude ~Indomitable Spirit~"},
    {"b3", 128, 136.87, "Wild-Natured Spirit ~Wild Soul~"},
    {"b3", 129, 131.52, "Impulse to Victory"},
    {"b3", 130, 136.09, "Do It at All Risks"},
    {"b3", 131, 129.24, "I'm Gonna Get Over ~The Other Side of the Horizon~"},
    {"b3", 132, 286.48, "The Greatest Tactics In the Universe ~Great Tactics~"},
    {"b3", 133, 136.75, "MISSION ~Make a New Legend~"},
    {"b3", 134, 107.23, "Archipelago"},
    {"b3", 135, 133.86, "Sky Battle for Justice"},
    {"b3", 136, 111.70, "Ultimatum ~Surrender or Perish~"},
    {"b3", 137, 111.06, "ouT oF CoNTRoL"},
    {"b3", 138, 113.33, "Night of Tempest"},
    {"b3", 139, 122.96, "Evil Power"},
    {"b3", 140, 118.04, "Powerful Man from the Darkness"},
    {"b3", 141, 142.52, "Twist of Fate"},
    {"b3", 142, 95.46, "World Tournament"},
    {"b3", 143, 87.32, "BUDO ~Asian Spirit~"},
    {"b3", 144, 77.20, "Battle of the Best"},
    {"b3", 145, 242.46, "The Sprint Towards Victory"},
    {"b3", 146, 205.62, "24-7 Crazy"},
    {"b3", 4187, 105.28, "Over the Galaxy"},
    {"b3", 4188, 161.25, "Frieza Saga"},
    {"b3", 4189, 123.51, "Embrace the Blue Sky"},
    {"b3", 4190, 116.56, "Hurricane Challenger"},
    {"b3", 4191, 116.45, "Blazing Outsiders"},
    {"b3", 4192, 98.82, "Flight in the Dark Side"},
    {"b3", 4193, 149.28, "Daybreak Battle"},
    {"b3", 4194, 117.23, "Vegeta's Sacrifice"},
    {"b3", 4195, 80.20, "Joy Event"},
    {"b3", 4196, 74.20, "Cordiality Event"},
    {"b3", 4197, 133.02, "Story Prologue"},
    {"b3", 4198, 123.40, "Time of Shudders"},
    {"b3", 4199, 120.22, "Full of Tears: In the Depths of Sadness"},
    {"b3", 4200, 142.27, "Like the Warm Winds"},
    {"b3", 4203, 116.28, "Anxiety Event"},
    {"b3", 4204, 184.81, "Anguish Event"},
    {"b3", 4206, 62.74, "Mystery Event"},
    {"b3", 4207, 105.92, "Hesitation Event"},
    {"b3", 4208, 103.95, "Glory Event"},
    {"b3", 4209, 60.25, "Mistrust Event"},
    {"b3", 4210, 79.19, "Celebration Event"},
    {"b3", 4211, 122.05, "Story Ending"},
    {"b3", 4213, 80.76, "Countdown to the Deciding Battle!"},
    {"b3", 4214, 44.69, "Merriment Event"},
    {"b3", 4215, 34.72, "Dragon Universe Menu"},
    {"b3", 4267, 188.35, "Main Menu"},
    {"b3", 4268, 24.83, "Select Game Menu"},
    {"b3", 4269, 113.88, "Dueling Character Selection"},
    {"b3", 4270, 136.65, "Can You Hear My Heartbeat?"},
    {"b3", 4271, 115.64, "Tip-Top Shape"},
    {"b3", 4272, 183.27, "12AM Shuffle Time"},
    {"b3", 4273, 115.84, "Ultra dAnce in Battlefield"},
    {"b3", 4274, 108.44, "Options / Level Up"},
    {"b3", 4275, 228.83, "The Ultimate Energy!!"},
    {"b3", 4276, 24.19, "Title Screen"},
    {"iw", 28, 247.52, "The Battle with All My Force"},
    {"iw", 29, 98.16, "Warrior from a Mysterious Land"},
    {"iw", 30, 137.23, "The Man Called 'C'"},
    {"iw", 31, 136.33, "Wild-Natured Spirit ~Wild Soul~"},
    {"iw", 32, 130.13, "Impulse to Victory"},
    {"iw", 33, 135.80, "Do It at All Risks"},
    {"iw", 34, 270.99, "The Greatest Tactics In the Universe ~Great Tactics~"},
    {"iw", 35, 136.35, "MISSION ~Make a New Legend~"},
    {"iw", 36, 106.75, "Archipelago"},
    {"iw", 37, 133.26, "Sky Battle for Justice"},
    {"iw", 38, 111.02, "Ultimatum ~Surrender or Perish~"},
    {"iw", 39, 110.48, "ouT oF CoNTRoL"},
    {"iw", 40, 112.50, "Night of Tempest"},
    {"iw", 41, 122.64, "Evil Power"},
    {"iw", 42, 117.52, "Powerful Man from the Darkness"},
    {"iw", 43, 141.70, "Twist of Fate"},
    {"iw", 49, 95.02, "World Tournament"},
    {"iw", 50, 86.76, "BUDO ~Asian Spirit~"},
    {"iw", 51, 82.77, "World Tournament Adept Final Round"},
    {"iw", 52, 76.35, "Battle of the Best"},
    {"iw", 53, 242.37, "The Sprint Towards Victory"},
    {"iw", 59, 160.86, "Frieza Saga"},
    {"iw", 60, 123.06, "Embrace the Blue Sky"},
    {"iw", 61, 148.84, "Daybreak Battle"},
    {"iw", 62, 115.70, "Vegeta's Sacrifice"},
    // Entradas de vuelo identificadas por el juego (iw_mini_vuelo y PistaMinijuegoIW).
    {"iw", 63, 105.99, "Race with Goten!"},
    {"iw", 65, 97.21, "Go to Guru's House!"},
    {"iw", 66, 94.65, "Flight Mini-Game"},
    {"iw", 72, 67.59, "Catch Mini-Game"},
    {"iw", 73, 188.35, "Main Menu"},
    {"iw", 75, 136.65, "Can You Hear My Heartbeat?"},
    {"iw", 76, 115.64, "Tip-Top Shape"},
    {"iw", 77, 108.44, "Options / Level Up"},
    {"iw", 78, 228.83, "The Ultimate Energy!!"},
    {"iw", 79, 204.15, "24-7 Crazy"},
    {"iw", 81, 24.74, "Title Screen"},
    {"t3", 64974, 134.71, "The Meteor"},
    {"t3", 64975, 127.08, "Vital Burner"},
    {"t3", 64976, 156.17, "Innocent World"},
    {"t3", 64977, 134.57, "After the Fire"},
    {"t3", 64978, 122.64, "Sweet Vibration"},
    {"t3", 64979, 140.74, "Survive"},
    {"t3", 64980, 142.20, "Heat Capacity"},
    {"t3", 64981, 125.54, "Overture"},
    {"t3", 64982, 168.61, "Shine"},
    {"t3", 64983, 131.27, "Power Scale"},
    {"t3", 64984, 138.55, "Edge of Spirit"},
    {"t3", 64985, 124.48, "Caution!"},
    {"t3", 64986, 127.56, "Menace"},
    {"t3", 64987, 134.46, "Hot Soul"},
    {"t3", 64988, 133.29, "High and Scream"},
    {"t3", 64989, 136.64, "Shootout in Meteor"},
    {"t3", 64990, 129.46, "Dynamite Battle"},
    {"t3", 64991, 124.09, "Burnin' Up"},
    {"t3", 64992, 138.51, "Wild Rush"},
    {"t3", 64993, 141.41, "Evolution"},
};

bool MenuRadio(const Pista& p) {
  return p.afs == "adx_usa.afs" && p.entrada >= 4267 && p.entrada <= 4276 && p.hz == 48000 && p.canales == 2;
}

std::string TituloDe(const std::string& juego, int entrada, double segundos) {
  for (const TituloOficial& t : kTitulos)
    if (juego == t.juego && entrada == t.entrada) {
      if (std::abs(segundos - t.segundos) < 0.5) return t.titulo;
      REXLOG_INFO("dbz3 musica: {} #{} dura {:.2f} s (el titulo es para {:.2f} s): se queda sin titulo", juego, entrada, segundos, t.segundos);
    }
  return {};
}

void AgregarJuego(std::vector<Pista>& out, std::set<std::string>& vistos, const std::string& juego,
                  const std::string& afs_nombre, double minimo_segundos, bool radio = false) {
  const std::filesystem::path base = BaseDeJuego(juego);
  if (base.empty()) return;
  // otras regiones: mismos AFS con otro sufijo (no se reparte nada; solo se lee la copia del jugador).
  std::vector<std::string> nombres{afs_nombre};
  for (const char* alt : {"ADX_EU.AFS", "ADX_JP.AFS", "adx_eur.afs", "adx_jpn.afs", "ADX_CMN.AFS", "adx_usa.afs"})
    if (afs_nombre != alt) nombres.push_back(alt);
  pasarela::AfsPs2 afs;
  std::string usado;
  for (const std::string& nombre : nombres) {
    if (afs.Abrir(base, nombre)) {
      usado = nombre;
      break;
    }
  }
  if (usado.empty()) return;
  int ordinal_b3 = 0;
  for (size_t k = 0; k < afs.Cuantas(); ++k) {
    int hz = 0, canales = 1;
    double segundos = 0.0;
    if (!CabeceraAdx(afs, int(k), hz, canales, segundos)) continue;
    if (segundos < minimo_segundos) continue;   // fuera voces y efectos cortos
    const std::string clave = juego + "|" + usado + "|" + std::to_string(k);
    if (!vistos.insert(clave).second) continue;
    Pista p;
    p.fuente = juego;
    p.afs = usado;
    p.juego = base;
    p.entrada = int(k);
    p.hz = hz;
    p.canales = canales;
    p.segundos = segundos;
    const std::string titulo = canales == 2 ? TituloDe(juego, int(k), segundos) : std::string{};
    // En B3 el banco ADX mezcla voces y efectos largos con el BGM.
    // El selector solo ofrece identificaciones verificadas por indice y duracion.
    if (!radio && juego == "b3") {
      p.ordinal_b3 = ordinal_b3++;
      if (titulo.empty()) continue;
    }
    if (radio) {
      // Solo el uso contrastado en el registro del juego (escenarios_selector.inl).
      // El resto conserva su número sin inventar un título o asignarle un combate.
      p.nombre = titulo.empty() || MenuRadio(p) ? std::string(i18n::T("Pista ", "Track ")) + std::to_string(k) +
                                      (MenuRadio(p) ? i18n::T(" · Menú", " · Menu") : "") : titulo;
      if (MenuRadio(p) && !titulo.empty()) p.nombre += " · " + titulo;
    } else {
      p.nombre = NombreFuente(juego) + " - " + (titulo.empty() ? std::string(canales == 1 ? i18n::T("Audio mono ", "Mono audio ") : i18n::T("Pista ", "Track ")) + std::to_string(k) : titulo);
    }
    out.push_back(std::move(p));
  }
}

// Fase 1: Tenkaichi 3 como fuente. Su musica son 20 ADX (zs3_00..19, estereo 24 kHz) en PZS3xx2.AFS, entradas 64974..64993
// (t3_audio.py, medido en studies 5/ENTREGAS/E2). Solo se miran esas 20 (el AFS tiene 65201 entradas). Se lee la ISO del
// jugador; no se copia ni se reparte nada.
void AgregarT3(std::vector<Pista>& out, std::set<std::string>& vistos) {
  constexpr int kPrimera = 64974, kNum = 20;
  const std::filesystem::path base = BaseDeJuego("t3");
  if (base.empty()) return;
  pasarela::AfsPs2 afs;
  std::string usado;
  for (const char* nombre : {"PZS3EU2.AFS", "PZS3US2.AFS", "PZS3JP2.AFS", "PZS3JA2.AFS"})
    if (afs.Abrir(base, nombre)) {
      usado = nombre;
      break;
    }
  if (usado.empty()) return;
  for (int n = 0; n < kNum && size_t(kPrimera + n) < afs.Cuantas(); ++n) {
    int hz = 0, canales = 1;
    double segundos = 0.0;
    if (!CabeceraAdx(afs, kPrimera + n, hz, canales, segundos)) continue;
    if (!vistos.insert("t3|" + usado + "|" + std::to_string(kPrimera + n)).second) continue;
    Pista p;
    p.fuente = "t3";
    p.afs = usado;
    p.juego = base;
    p.entrada = kPrimera + n;
    p.hz = hz;
    p.canales = canales;
    p.segundos = segundos;
    const auto titulo = hz == 24000 && canales == 2 ? TituloDe("t3", p.entrada, segundos) : std::string{};
    p.nombre = NombreFuente("t3") + " - " + (titulo.empty() ? std::string(i18n::T("Pista ", "Track ")) + std::to_string(n) : titulo);
    out.push_back(std::move(p));
  }
}

// Fase 4 del Kit: musica PROPIA del jugador. Cada carpeta mods/<x>/ con un musica.afs (la crea el asistente «Poner musica»
// del Kit: un AFS con el ADX ya convertido) aporta sus pistas a la fuente "propia". Se lee con el mismo AfsPs2 y se reproduce con
// OirMusicaPs2 que las demas: no se toca la musica nativa. La carpeta desactivada (.disabled) no cuenta. Nombre = pistas.txt
// (una linea por entrada) o el de la carpeta.
void AgregarPropias(std::vector<Pista>& out, std::set<std::string>& vistos, bool solo_kit = false) {
  std::error_code ec;
  std::vector<std::filesystem::path> dirs;
  for (auto [it, iec] = std::pair{std::filesystem::directory_iterator(ModsRoot(), ec), std::error_code{}};
       !iec && it != std::filesystem::directory_iterator(); it.increment(iec)) {
    const std::string carpeta = rex::path_to_utf8(it->path().filename());
    if (solo_kit && !carpeta.starts_with("musica_")) continue;
    if (carpeta.empty() || carpeta[0] == '.' || !it->is_directory(ec) || carpeta.ends_with(".disabled")) continue;
    if (std::filesystem::exists(it->path() / ".disabled", ec) || !std::filesystem::exists(it->path() / "musica.afs", ec)) continue;
    dirs.push_back(it->path());
  }
  std::sort(dirs.begin(), dirs.end());
  for (const std::filesystem::path& dir : dirs) {
    pasarela::AfsPs2 afs;
    if (!afs.Abrir(dir, "musica.afs")) continue;
    std::vector<std::string> nombres;
    std::ifstream in(dir / "pistas.txt");
    for (std::string ln; std::getline(in, ln);) {
      while (!ln.empty() && (ln.back() == '\r' || ln.back() == ' ')) ln.pop_back();
      if (nombres.empty() && ln.starts_with("\xEF\xBB\xBF")) ln.erase(0, 3);
      ln.erase(0, ln.find_first_not_of(" \t"));
      nombres.push_back(ln);
    }
    const std::string carpeta = rex::path_to_utf8(dir.filename());
    for (size_t k = 0; k < afs.Cuantas(); ++k) {
      int hz = 0, canales = 1;
      double segundos = 0.0;
      if (!CabeceraAdx(afs, int(k), hz, canales, segundos) || segundos < 1.0) continue;
      if (!vistos.insert("propia|" + carpeta + "|" + std::to_string(k)).second) continue;
      Pista p;
      p.fuente = "propia";
      p.afs = "musica.afs";
      p.juego = dir;
      p.entrada = int(k);
      p.hz = hz;
      p.canales = canales;
      p.segundos = segundos;
      p.nombre = k < nombres.size() && !nombres[k].empty() ? nombres[k] :
          carpeta + (afs.Cuantas() > 1 ? " #" + std::to_string(k) : "");
      out.push_back(std::move(p));
    }
  }
}

std::string ModoName(Modo modo) {
  switch (modo) {
    case Modo::kFija: return "fija";
    case Modo::kAleatoria: return "aleatoria";
    default: return "original";
  }
}

Modo ParseModo(const std::string& text) {
  if (text == "fija" || text == "fixed") return Modo::kFija;
  if (text == "aleatoria" || text == "random") return Modo::kAleatoria;
  return Modo::kOriginal;
}

std::string Seguro(const std::string& s) {
  std::string out;
  for (char c : s) {
    if (std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-') out += c;
    if (out.size() >= 64) break;
  }
  return out.empty() ? "global" : out;
}

std::string Escapa(const std::string& s) {
  std::string out;
  for (char c : s) {
    if (c == '"' || c == '\\') out += '\\';
    out += c;
  }
  return out;
}

void LeerArchivo(const std::filesystem::path& path, Opcion& o) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(path, ec)) return;
  try {
    const toml::table t = toml::parse_file(rex::path_to_utf8(path));
    if (const auto v = t["modo"].value<std::string>()) o.modo = ParseModo(*v);
    if (const auto v = t["fuente"].value<std::string>()) o.fuente = *v;
    if (const auto v = t["entrada"].value<int64_t>()) o.entrada = int(*v);
    if (const auto v = t["partida"].value<std::string>()) o.partida = *v;
    o.carpeta = t["carpeta"].value_or(std::string{});
  } catch (const std::exception& ex) {
    REXLOG_WARN("dbz3 musica: {} no se pudo leer: {}", rex::path_to_utf8(path), ex.what());
  }
}

bool EscribirArchivo(const std::filesystem::path& path, const Opcion& o) {
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  auto tmp = path;
  tmp += ".tmp";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << "# dbz3: musica de combate elegida por el jugador (G05)\n";
    out << "modo = \"" << ModoName(o.modo) << "\"\n";
    out << "fuente = \"" << Escapa(o.fuente) << "\"\n";
    if (!o.carpeta.empty()) out << "carpeta = \"" << Escapa(o.carpeta) << "\"\n";
    out << "entrada = " << o.entrada << "\n";
    out << "partida = \"" << Escapa(o.partida) << "\"\n";
    if (!out.good()) return false;
  }
  std::filesystem::rename(tmp, path, ec);
  if (ec) {
    REXLOG_WARN("dbz3 musica: no se pudo publicar {} ({})", rex::path_to_utf8(path), ec.message());
    return false;
  }
  return true;
}

}  // namespace

std::vector<Pista> PistasRadio() {
  std::vector<Pista> out;
  std::set<std::string> vistos;
  AgregarJuego(out, vistos, "b3", "adx_usa.afs", 20.0, true);
  // Primero las melodías identificadas y las del menú; luego las demás, en su orden AFS.
  std::stable_sort(out.begin(), out.end(), [](const Pista& a, const Pista& b) {
    const auto orden = [](const Pista& p) {
      // Conservar los dos accesos históricos de Radio aunque haya más títulos.
      if (p.entrada == 132 || p.entrada == 146)
        for (const auto& t : kTitulos)
          if (p.fuente == t.juego && p.entrada == t.entrada && std::abs(p.segundos - t.segundos) < 0.5) return 0;
      if (MenuRadio(p)) return 1;
      return 2;
    };
    return orden(a) < orden(b);
  });
  AgregarPropias(out, vistos, true);
  return out;
}

namespace {

std::vector<Pista> LeerCatalogoPistas() {
  std::vector<Pista> out;
  std::set<std::string> vistos;
  AgregarJuego(out, vistos, "b3", "adx_usa.afs", 20.0);
  REXLOG_INFO("dbz3 musica: selector B3 con {} temas identificados", out.size());
  AgregarJuego(out, vistos, "b2", "ADX_US.AFS", 20.0);
  AgregarJuego(out, vistos, "iw", "ADX_CMN.AFS", 20.0);
  AgregarJuego(out, vistos, "b1", "ADX_JP.AFS", 20.0);
  AgregarT3(out, vistos);
  AgregarPropias(out, vistos);
  // Mods opcionales: [pistas] nombre = entrada, con [opcional] juego/afs (o el prefijo del id: b2.xxx).
  const auto mods = opcional::Listar();
  for (const opcional::Mod& m : *mods) {
    if (!m.activo) continue;
    // Mantiene la prioridad de los IDs duplicados y usa la misma lectura de TOML en todo el recorrido.
    const auto* datos = opcional::Encontrar(*mods, m.id);
    const std::vector<std::string> claves = opcional::ClavesDe(datos, "pistas");
    if (claves.empty()) continue;
    std::string juego = opcional::TextoDe(datos, "juego", "");
    if (juego.empty()) juego = m.id.substr(0, std::min<size_t>(2, m.id.size()));
    const std::string afs_nombre = opcional::TextoDe(datos, "afs", juego == "b2" ? "ADX_US.AFS"
                                                                 : juego == "iw" ? "ADX_CMN.AFS"
                                                                 : juego == "b1" ? "ADX_JP.AFS" : "adx_usa.afs");
    const std::filesystem::path base = BaseDeJuego(juego);
    if (base.empty()) continue;
    pasarela::AfsPs2 afs;
    if (!afs.Abrir(base, afs_nombre)) continue;
    for (const std::string& clave : claves) {
      const int entrada = int(opcional::EnteroDe(datos, "pistas." + clave, -1));
      int hz = 0, canales = 1;
      double segundos = 0.0;
      if (!CabeceraAdx(afs, entrada, hz, canales, segundos)) continue;
      const std::string id = "mod:" + m.carpeta + "|" + afs_nombre + "|" + std::to_string(entrada);
      if (!vistos.insert(id).second) continue;
      Pista p;
      p.fuente = "mod:" + m.carpeta;
      p.afs = afs_nombre;
      p.juego = base;
      p.entrada = entrada;
      p.hz = hz;
      p.canales = canales;
      p.segundos = segundos;
      p.nombre = clave + " (" + m.carpeta + ")";
      out.push_back(std::move(p));
    }
  }
  std::stable_sort(out.begin(), out.end(), [](const Pista& a, const Pista& b) {
    if (a.fuente != b.fuente) return a.fuente < b.fuente;
    return a.entrada < b.entrada;
  });
  return out;
}

// Se llama con g_pistas_mu. El testigo se registra cuando cambia la disponibilidad.
void RegistrarPistas(const std::vector<Pista>& pistas) {
  static int visto = -1;
  int hay = 0;
  size_t nb1 = 0, nb2 = 0, nb3 = 0;
  for (const Pista& p : pistas) {
    hay |= (p.fuente == "b2" && p.entrada == 272);
    nb1 += p.fuente == "b1";
    nb2 += p.fuente == "b2";
    nb3 += p.fuente == "b3";
  }
  if (hay != visto) {
    visto = hay;
    REXLOG_INFO("dbz3 musica: pistas {} (b1 {}, b2 {}, b3 {}); premio b2:272 {}", pistas.size(), nb1, nb2, nb3,
                hay ? "presente" : "ausente");
  }
}

std::vector<Pista> PistasDisponibles(bool actualizar_premios) {
  std::lock_guard<std::mutex> lock(g_pistas_mu);
  const auto revision = g_pistas_revision.load();
  const auto idioma = settings::UiLanguage();
  const bool renovar = !g_pistas || g_pistas->revision != revision || g_pistas->idioma != idioma ||
                       std::chrono::steady_clock::now() - g_pistas->hora >= std::chrono::seconds(5);
  if (renovar) {
    auto todas = LeerCatalogoPistas();
    g_pistas = CatalogoPistas{std::move(todas), std::nullopt, std::chrono::steady_clock::now(), idioma, revision};
  }
  auto& catalogo = *g_pistas;
  if (!heroe::PremiosConsumoOn() || net::Session::Get().active()) {
    if (renovar || catalogo.filtradas) RegistrarPistas(catalogo.todas);
    catalogo.filtradas.reset();
    return catalogo.todas;
  }
  if (actualizar_premios || !catalogo.filtradas) {
    auto filtradas = catalogo.todas;
    std::erase_if(filtradas, [](const Pista& p) { return !heroe::PistaPremiadaDisponible(p.fuente, p.entrada); });
    RegistrarPistas(filtradas);
    catalogo.filtradas = std::move(filtradas);
  }
  return *catalogo.filtradas;
}

}  // namespace

std::vector<Pista> Pistas() { return PistasDisponibles(false); }

std::vector<Pista> PistasParaMenu() { return PistasDisponibles(true); }

void RefrescarPistas() {
  // Una lectura en curso puede terminar; su catalogo queda invalidado para la siguiente peticion.
  ++g_pistas_revision;
}

std::filesystem::path RutaRegistro(const std::string& partida) {
  const std::filesystem::path root = dbz3::settings::UserDataRoot();
  if (partida.empty()) return root / "musica.toml";
  return root / ("musica_partida_" + Seguro(partida) + ".toml");
}

Opcion Leer(const std::string& partida) {
  Opcion o;
  LeerArchivo(RutaRegistro(), o);
  if (!partida.empty()) LeerArchivo(RutaRegistro(partida), o);
  o.partida = partida;
  return o;
}

void Guardar(const Opcion& opcion) {
  EscribirArchivo(RutaRegistro(), opcion);
  if (!opcion.partida.empty()) EscribirArchivo(RutaRegistro(opcion.partida), opcion);
}

Pista Elegir(const Opcion& opcion, uint32_t semilla) {
  if (opcion.modo == Modo::kOriginal) return {};
  std::vector<Pista> lista = Pistas();
  if (!opcion.fuente.empty())
    std::erase_if(lista, [&](const Pista& p) { return p.fuente != opcion.fuente; });
  if (lista.empty()) return {};
  if (opcion.modo == Modo::kFija) {
    for (const Pista& p : lista)
      if (p.entrada == opcion.entrada && (opcion.carpeta.empty() ||
          rex::path_to_utf8(p.juego.filename()) == opcion.carpeta)) return p;
    if (!opcion.carpeta.empty()) return {};
    return lista.front();
  }
  uint32_t x = semilla + 0x9E3779B9u;
  x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16;
  return lista[x % lista.size()];
}

bool ModoConMusicaNativa(const std::string& ambito) {
  return ambito == "b2_tablero" || ambito == "b2_menu" || ambito == "iw_mapa" || ambito == "iw_menu" ||
         ambito == "nave" || ambito == "b1_menu" || ambito == "menu";
}

void Escuchar(const Pista& pista, float volumen) {
  if (pista.juego.empty() || pista.afs.empty() || pista.entrada < 0) return;
  pasarela::OirMusicaPs2(pista.juego, pista.afs, pista.entrada, volumen);
}

void Parar() { pasarela::CallarMusicaPs2(); }

namespace {

// Valor del cvar dbz3_musica_combate: "original" | "aleatoria[:fuente]" | "fija:<fuente>:<n>" (n = posicion en la lista de esa
// fuente, ordenada por entrada: para t3 es el numero de pista 0..19).
struct Eleccion {
  Modo modo = Modo::kOriginal;
  std::string fuente;
  int ordinal = -1;
};

Eleccion ParseCvar(const std::string& v) {
  Eleccion e;
  if (v.rfind("aleatoria", 0) == 0) {
    e.modo = Modo::kAleatoria;
    if (v.size() > 10 && v[9] == ':') e.fuente = v.substr(10);
  } else if (v.rfind("fija:", 0) == 0) {
    const size_t c = v.rfind(':');
    if (c > 5 && c < v.size() - 1) {
      e.modo = Modo::kFija;
      e.fuente = v.substr(5, c - 5);
      e.ordinal = std::atoi(v.c_str() + c + 1);
    }
  }
  return e;
}

// Pista n de la fuente (posicion en la lista filtrada); vacia (entrada -1) si no existe.
Pista PistaDe(const std::string& fuente, int ordinal) {
  std::vector<Pista> lista = Pistas();
  std::erase_if(lista, [&](const Pista& p) { return p.fuente != fuente; });
  for (size_t i = 0; i < lista.size(); ++i)
    if (lista[i].Ordinal(int(i)) == ordinal) return lista[i];
  return {};
}

std::string Carpeta(const Pista& p) {
  return p.fuente == "propia" ? rex::path_to_utf8(p.juego.filename()) : std::string{};
}

Opcion DesdeCvar(const Eleccion& e) {
  Opcion o;
  o.modo = e.modo;
  o.fuente = e.fuente;
  if (e.modo == Modo::kFija) {
    const auto p = PistaDe(e.fuente, e.ordinal);
    o.entrada = p.entrada;
    o.carpeta = Carpeta(p);
  }
  return o;
}

std::string ValorFijo(const std::string& fuente, int entrada, const std::string& carpeta) {
  int ordinal = 0;
  for (const auto& p : Pistas()) {
    if (p.fuente != fuente) continue;
    if (p.entrada == entrada && (carpeta.empty() || Carpeta(p) == carpeta))
      return "fija:" + fuente + ":" + std::to_string(p.Ordinal(ordinal));
    ++ordinal;
  }
  return {};
}

// Un único escritor para F1, el selector clásico (guest) y la rejilla (UI).
void SincronizarRegistro(const std::string& seleccion = {}) {
  static std::mutex escritura;
  std::lock_guard lock(escritura);
  static bool inicio = true;
  static std::string ultimo;
  const auto valor = rex::cvar::GetFlagByName("dbz3_musica_combate");
  if (inicio && seleccion.empty()) {
    inicio = false;
    const auto o = Leer();
    // El ordinal de una carpeta del Kit puede variar al instalar otra.
    const auto e = ParseCvar(valor);
    if (valor == "original" || (e.fuente == "propia" && e.modo == Modo::kFija && !o.carpeta.empty())) {
      std::string nuevo;
      if (o.modo == Modo::kFija && !o.fuente.empty() && o.entrada >= 0)
        nuevo = ValorFijo(o.fuente, o.entrada, o.carpeta);
      else if (o.modo == Modo::kAleatoria)
        nuevo = o.fuente.empty() ? "aleatoria" : "aleatoria:" + o.fuente;
      ultimo = nuevo.empty() ? "original" : nuevo;
      if (valor != ultimo) rex::cvar::SetFlagByName("dbz3_musica_combate", ultimo);
      return;
    }
  } else if (seleccion.empty() && valor == ultimo) return;
  inicio = false;
  ultimo = seleccion.empty() ? valor : seleccion;
  if (!seleccion.empty()) {
    rex::cvar::SetFlagByName("dbz3_musica_combate", ultimo);
    dbz3::settings::SaveUserSettings();
  }
  Guardar(DesdeCvar(ParseCvar(ultimo)));
  REXLOG_INFO("dbz3 musica: eleccion guardada en musica.toml: {}", ultimo);
}

}  // namespace

void SeleccionarOriginal() { SincronizarRegistro("original"); }

bool SeleccionarAleatoria(const std::string& fuente) {
  if (!fuente.empty() && std::ranges::none_of(Pistas(), [&](const Pista& p) { return p.fuente == fuente; }))
    return false;
  SincronizarRegistro(fuente.empty() ? "aleatoria" : "aleatoria:" + fuente);
  return true;
}

bool SeleccionarPista(const Pista& pista) {
  auto valor = ValorFijo(pista.fuente, pista.entrada, Carpeta(pista));
  if (valor.empty()) return false;
  SincronizarRegistro(valor);
  return true;
}

bool SeleccionarPista(const std::string& fuente, int entrada) {
  Pista p;
  p.fuente = fuente;
  p.entrada = entrada;
  return SeleccionarPista(p);
}

Opcion OpcionActual() {
  SincronizarRegistro();
  return DesdeCvar(ParseCvar(rex::cvar::GetFlagByName("dbz3_musica_combate")));
}

int IndiceActual() {
  SincronizarRegistro();
  const auto e = ParseCvar(rex::cvar::GetFlagByName("dbz3_musica_combate"));
  if (e.modo != Modo::kFija) return -1;
  int i = 0, ordinal = 0;
  for (const auto& p : Pistas()) {
    if (p.fuente == e.fuente && p.Ordinal(ordinal++) == e.ordinal) return i;
    ++i;
  }
  return -1;
}

int DeltaTeclado() {
#if defined(_WIN32)
  static bool antes[2] = {false, false};
  const bool ahora[2] = {(GetAsyncKeyState(VK_OEM_4) & 0x8000) != 0, (GetAsyncKeyState(VK_OEM_6) & 0x8000) != 0};
  DWORD pid = 0;
  GetWindowThreadProcessId(GetForegroundWindow(), &pid);
  int d = 0;
  if (pid == GetCurrentProcessId()) {
    if (ahora[1] && !antes[1]) d = 1;
    if (ahora[0] && !antes[0]) d = -1;
  }
  antes[0] = ahora[0];
  antes[1] = ahora[1];
  return d;
#else
  return 0;
#endif
}

// SEL02: pista que representa AHORA dbz3_musica_combate (sin leer ni escribir musica.toml): la usa la vista
// previa del selector, que corre cada fotograma. Vacia (entrada -1) con "original"; con "aleatoria" da la
// primera de la fuente para que la previa sea estable hasta que L1/R1 cambie la eleccion.
Pista ElegidaAhora() {
  const Eleccion e = ParseCvar(rex::cvar::GetFlagByName("dbz3_musica_combate"));
  if (e.modo == Modo::kOriginal) return {};
  if (e.modo == Modo::kAleatoria) {
    std::vector<Pista> lista = Pistas();
    if (!e.fuente.empty()) std::erase_if(lista, [&](const Pista& p) { return p.fuente != e.fuente; });
    return lista.empty() ? Pista{} : lista.front();
  }
  return PistaDe(e.fuente, e.ordinal);
}

std::string TextoEleccion() {
  const Eleccion e = ParseCvar(rex::cvar::GetFlagByName("dbz3_musica_combate"));
  if (e.modo == Modo::kOriginal) return "Original";
  if (e.modo == Modo::kAleatoria) {
    const std::string nombre = i18n::T("Aleatoria", "Random");
    return e.fuente.empty() ? nombre : nombre + " · " + NombreFuente(e.fuente);
  }
  const Pista p = PistaDe(e.fuente, e.ordinal);
  return p.entrada < 0 ? "Original" : p.nombre;
}

void CambiarEleccion(int delta) {
  // Ciclo: Original, luego cada pista de cada fuente (Pistas() ya viene ordenada por fuente y entrada).
  const std::vector<Pista> todas = Pistas();
  if (todas.empty()) return;
  SincronizarRegistro();   // la primera vez recupera lo guardado antes de moverse
  const Eleccion e = ParseCvar(rex::cvar::GetFlagByName("dbz3_musica_combate"));
  const int n = int(todas.size()) + 1;   // 0 = Original
  int pos = 0;
  if (e.modo == Modo::kFija) {
    int ord = 0;
    for (size_t k = 0; k < todas.size(); ++k) {
      if (todas[k].fuente != e.fuente) continue;
      if (todas[k].Ordinal(ord++) == e.ordinal) pos = int(k) + 1;
    }
  }
  pos = ((pos + delta) % n + n) % n;
  std::string nuevo = "original";
  if (pos > 0) {
    const Pista& p = todas[size_t(pos - 1)];
    int ord = 0;
    for (int k = 0; k < pos - 1; ++k)
      if (todas[size_t(k)].fuente == p.fuente) ++ord;
    ord = p.Ordinal(ord);
    nuevo = "fija:" + p.fuente + ":" + std::to_string(ord);
    REXLOG_INFO("dbz3 musica: eleccion musical: {} #{} ({})", p.fuente, ord, p.nombre);
  } else {
    REXLOG_INFO("dbz3 musica: eleccion musical: original");
  }
  SincronizarRegistro(nuevo);
}

namespace {
struct AvisoOnlineEstado { int tipo = 0; std::chrono::steady_clock::time_point at{}; };
AvisoOnlineEstado g_aviso_online;   // solo hilo de la interfaz
}  // namespace

int AvisoOnline() {
  if (!g_aviso_online.tipo) return 0;
  const auto seg = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - g_aviso_online.at).count();
  if (seg >= 8 || !dbz3::net::Session::Get().active()) g_aviso_online.tipo = 0;
  return g_aviso_online.tipo;
}

void ActualizarCombate(bool en_combate) {
  static bool sonando = false;
  static uint32_t combates = 0;
  SincronizarRegistro();
  if (!en_combate) {
    if (sonando) {
      sonando = false;
      Parar();
      REXLOG_INFO("dbz3 musica: fin del combate: musica cortada");
    }
    return;
  }
  if (sonando) return;
  const Eleccion e = ParseCvar(rex::cvar::GetFlagByName("dbz3_musica_combate"));
  if (e.modo == Modo::kOriginal) return;   // "original": no se toca nada
  sonando = true;   // una sola vez por combate, haya pista o no
  auto& red = dbz3::net::Session::Get();
  const bool online = red.active();
  Pista p;
  if (e.modo == Modo::kFija) {
    p = PistaDe(e.fuente, e.ordinal);
  } else {
    Opcion o;
    o.modo = Modo::kAleatoria;
    o.fuente = e.fuente;
    // online: misma semilla en los dos PC: con las mismas pistas instaladas, la misma pista
    p = Elegir(o, online ? red.AzarCompartido(0x6D75) : ++combates * 2654435761u);
  }
  // La eleccion es de cada jugador y el protocolo no la lleva: el aviso lo dice en pantalla (hub_panel.cpp).
  if (online) g_aviso_online = {p.entrada < 0 ? 2 : 1, std::chrono::steady_clock::now()};
  if (p.entrada < 0) {
    REXLOG_INFO("dbz3 musica: combate: no hay pistas de '{}' (se queda la del juego)", e.fuente);
    return;
  }
  if (online) REXLOG_INFO("dbz3 musica: online: {} {} entrada {}: solo la oye este jugador", p.fuente, p.afs, p.entrada);
  const float vol = settings::AudioMute() ? 0.0f : float(settings::MasterVolume()) * 0.6f;
  if (e.modo == Modo::kFija)
    REXLOG_INFO("dbz3 musica: combate: {} ({} {} #{} entrada {})", p.nombre, p.fuente, p.afs, e.ordinal, p.entrada);
  else
    REXLOG_INFO("dbz3 musica: combate: {} ({} {} #{})", p.nombre, p.fuente, p.afs, p.entrada);
  Escuchar(p, vol);
}

}  // namespace dbz3::musica
