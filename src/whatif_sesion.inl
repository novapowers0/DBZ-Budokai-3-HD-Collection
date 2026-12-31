// Sesion What-If (whatif.h): incluido en campaigns.cpp, junto al guardado de las historias de mod. Hilo del juego.
#include "v1_marcas.h"
#include "rueda_catalogo.h"
namespace dbz3::roster { int BindForStory(int logical, const std::vector<int>& conservar); }
REXCVAR_DECLARE(bool, dbz3_du_auto_equip);
REXCVAR_DECLARE(bool, dbz3_du_extra_notices);
namespace dbz3::whatif {
using namespace dbz3::campaigns;
bool PersonajeWhatIfDisponible(int id, const std::vector<dbz3::ModInfo>& mods);
// IdPorClave puede encontrar primero la plaza temporal si el mod ya esta cargado.
static int ClaveEstable(const std::string& clave) {
  const int id = dbz3::roster::IdPorClave(clave);
  return id >= 0 && id < 64 ? dbz3::roster::OnlineWireId(id) : id;
}
namespace {
bool PersonajeGuionDisponible(int id, const std::vector<dbz3::ModInfo>& mods) {
  if (PersonajeWhatIfDisponible(id, mods)) return true;
  // Los personajes ocultos de Guion no tienen ficha en la rueda.
  const auto& extras = dbz3::roster::WheelExtras();
  return dbz3::roster::IsLogicalRosterId(id) &&
         std::none_of(extras.begin(), extras.end(), [id](const auto& e) { return e.id == id; });
}

bool PaqueteDesactivado(const std::string& paquete, const std::vector<dbz3::ModInfo>& mods) {
  return std::any_of(mods.begin(), mods.end(), [&](const auto& mod) {
    return mod.name == paquete && !mod.enabled;
  });
}

// Lo que las historias de mod dejan leido al abrir el juego. En sesion se aparta entero y se lee solo el mod elegido.
auto Tablas() {
  return std::tie(g_codes, g_story_codes, g_story_mods, g_wheel_ids, g_virtual_slots, g_slot_fighter, g_slot_intro, g_start_form,
                  g_rival_suit, g_companero, g_companero2, g_traje_companero, g_traje_companero2, g_map_model, g_map_suit, g_map_anim, g_word_owner, g_retrato_busqueda,
                  g_saga_codes, g_extra_slots);
}
template <class... T> std::tuple<T...> Valores(const std::tuple<T&...>& t) { return std::tuple<T...>(t); }
using Copia = decltype(Valores(Tablas()));
std::optional<Copia> g_aparte;

// Partida: 0x824BA110 (los primeros 128 bytes son el estado de la pantalla y del jugador activo) y la DU en curso.
constexpr uint32_t kIni = 128, kFin = 0x2C0D0, kViva = 0x2B720, kDisco = 0xDC5D;
struct Foto { std::vector<uint8_t> partida, viva; };
Foto g_foto;
std::vector<uint8_t> g_disco;   // ultima imagen que el juego cargo o guardo fuera de What-If
Foto Tomar(uint8_t* base) {
  const uint8_t *p = base + dbz3::GA(0x824BA110), *v = base + dbz3::GA(0x8247A9B0);
  return {{p + kIni, p + kFin}, {v, v + kViva}};
}
void Poner(uint8_t* base, const Foto& f) {
  std::memcpy(base + dbz3::GA(0x824BA110) + kIni, f.partida.data(), f.partida.size());
  std::memcpy(base + dbz3::GA(0x8247A9B0), f.viva.data(), f.viva.size());
}

std::atomic<bool> g_activa{false};
Historia g_h;
std::vector<int> g_combates;      // combates principales de cada saga
std::atomic<int> g_jugador{-1};   // ID de quien la protagoniza
std::unordered_map<uint32_t, Combate> g_pide;   // palabra del combate -> lo que pide
std::vector<int> g_jugadores;   // ID con el que se juega cada combate ([whatif] jugadores); -1 = quien la protagoniza
std::map<int, int> g_trajes;      // ID -> traje de premio que ya se lleva puesto en la historia (se llena antes de activarla)
int g_planeta = 0;                // mapa en el que empieza (0 Tierra, 1 Namek)
bool g_por_guardar = false;
std::atomic<bool> g_vista{false};   // tambien la mira el panel

struct Avance { int hechos = 0; bool completada = false; };
std::filesystem::path Ruta(const char* n) { return dbz3::settings::UserDataRoot() / n; }
std::map<std::string, Avance> LeerAvance() {
  std::map<std::string, Avance> m;
  std::ifstream in(Ruta("whatif_progreso.txt"));
  Avance a;
  for (std::string mod; in >> mod >> a.hechos >> a.completada;) m[mod] = a;
  return m;
}
// «mod:max» = lo mas lejos que se llego: empezar de nuevo no vuelve a cerrar un premio. Fila aparte, con las mismas tres
// columnas, para que una version anterior del juego siga leyendo el archivo.
void EscribirAvance(const std::string& mod, Avance a) {
  auto m = LeerAvance();
  const int max = std::max({m[mod].hechos, m[mod + ":max"].hechos, a.hechos});
  m[mod] = a, m[mod + ":max"].hechos = max;
  const auto ruta = Ruta("whatif_progreso.txt"), tmp = Ruta("whatif_progreso.txt.tmp");
  std::error_code ec;
  std::filesystem::create_directories(ruta.parent_path(), ec);
  std::ofstream out(tmp, std::ios::trunc);
  for (const auto& [k, v] : m) out << k << ' ' << v.hechos << ' ' << v.completada << '\n';
  out.close();
  if (out) std::filesystem::rename(tmp, ruta, ec);
  if (!out || ec) REXLOG_WARN("dbz3 whatif: el progreso de '{}' no se pudo guardar", mod);
}
// Bloque de DU de cada historia a medias (mismo formato que historias_extra.bin). bloque nulo = se quita.
void EscribirBloque(uint32_t casilla, const std::string& mod, const char* bloque) {
  namespace hx = dbz3::historias;
  const auto ruta = Ruta("whatif.bin"), tmp = Ruta("whatif.bin.tmp");
  std::error_code ec;
  int version = 0;
  bool completo = false;
  auto datos = hx::Leer(ruta, &version, &completo);
  if (!completo && std::filesystem::exists(ruta, ec))   // danado: se aparta, no se pisa
    std::filesystem::rename(ruta, Ruta("whatif.bin.danado"), ec);
  ec.clear();
  if (bloque) datos[{casilla, mod}].assign(bloque, bloque + kDuBlock);
  else datos.erase({casilla, mod});
  std::filesystem::create_directories(ruta.parent_path(), ec);
  const bool ok = hx::Escribir(tmp, datos, 2);
  if (ok) std::filesystem::rename(tmp, ruta, ec);
  if (!ok || ec) REXLOG_WARN("dbz3 whatif: la historia a medias de '{}' no se pudo guardar", mod);
}
// Capsulas ([whatif] capsulas y premios, ya comprobadas al montar). `du` = la partida o la DU en curso: misma estructura.
constexpr uint32_t kCapsulas = 128 + 4592, kInventario = 0x2AF19;
using Equipo = std::array<uint16_t, 7>;
std::vector<int> g_inicio, g_premios;   // lo que trae y lo que da cada combate principal (0 = nada)
std::map<uint32_t, int> g_puntos;       // [[punto]] del mapa: su escena -> capsula que da (0 = charla)
bool g_punto = false;                   // la escena abierta es uno de ellos
std::set<int> g_halladas;               // las de los puntos ya vistos: el inventario no va en el bloque de la casilla
Equipo g_guardado{};                    // el equipo de la ultima vez que se escribio la historia
int g_aviso = -1;                       // 1 puesta, 0 guardada; sale al volver a volar
long long g_aviso_hasta = 0;
uint32_t DuPartida() { return dbz3::GA(0x824BA110) + 208u; }
uint32_t DuViva() { return dbz3::GA(0x8247A9B0); }
Equipo LeerEquipo(uint8_t* base, uint32_t du) {
  Equipo e;
  for (uint32_t i = 0; i < 7; ++i) e[i] = REX_LOAD_U16(du + kCapsulas + kDuBlock * g_h.casilla + 2 * i);
  return e;
}
void PonerEquipo(uint8_t* base, uint32_t du, const std::vector<int>& v) {
  for (uint32_t i = 0; i < 7; ++i) REX_STORE_U16(du + kCapsulas + kDuBlock * g_h.casilla + 2 * i, i < v.size() ? uint16_t(v[i]) : 0xFFFF);
}
std::vector<int> Puestas(const Equipo& e) {
  std::vector<int> v;
  for (const uint16_t c : e) if (c && c != 0xFFFF) v.push_back(c);
  return v;
}
// Las reglas de la pantalla de tecnicas (sub_821B8470): 7 casillas, requisitos ya puestos y una sola de cada familia.
bool Cabe(uint8_t* base, const std::vector<int>& puestas, int cap) {
  const uint32_t cab = REX_LOAD_U32(dbz3::GA(0x82375608)), regs = REX_LOAD_U32(dbz3::GA(0x8237560C));
  if (!cab || !regs || cap <= 0 || uint32_t(cap) >= REX_LOAD_U32(cab + 16)) return false;
  const uint32_t r = regs + 40u * uint32_t(cap);
  int suma = REX_LOAD_U8(r + 8) & 7;
  if (!suma || !(REX_LOAD_U8(r + 11) & 0x40)) return false;
  const uint8_t familia = REX_LOAD_U8(r + 9);
  for (const int c : puestas) {
    suma += REX_LOAD_U8(regs + 40u * uint32_t(c) + 8) & 7;
    if (c == cap || (familia && familia == REX_LOAD_U8(regs + 40u * uint32_t(c) + 9))) return false;
  }
  for (const uint32_t o : {16u, 18u})
    if (const int req = REX_LOAD_U16(r + o); req && std::find(puestas.begin(), puestas.end(), req) == puestas.end()) return false;
  return suma <= 7;
}
// En el inventario, lo de la historia hasta aqui y lo que lleve puesto: sin eso la pantalla de tecnicas no lo muestra.
void Inventario(uint8_t* base, uint32_t du) {
  auto v = Puestas(LeerEquipo(base, du));
  v.insert(v.end(), g_inicio.begin(), g_inicio.end());
  v.insert(v.end(), g_premios.begin(), g_premios.begin() + std::min<size_t>(size_t(std::max(0, g_h.hechos)), g_premios.size()));
  v.insert(v.end(), g_halladas.begin(), g_halladas.end());
  for (const int c : v)
    if (c > 0 && c < 2048 && !REX_LOAD_U8(du + kInventario + uint32_t(c))) REX_STORE_U8(du + kInventario + uint32_t(c), 1);
}
// whatif_puntos.txt: "mod capsula" por linea. Se escribe al verla: si el juego se cierra antes de guardar el mapa, la marca
// vuelve a estar y la capsula se queda igual, sin repetirse.
std::set<int> LeerHalladas(const std::string& mod) {
  std::set<int> s;
  std::ifstream in(Ruta("whatif_puntos.txt"));
  int c = 0;
  for (std::string m; in >> m >> c;) if (m == mod) s.insert(c);
  return s;
}
void EscribirHalladas(const std::string& mod, const std::set<int>& suyas) {
  const auto ruta = Ruta("whatif_puntos.txt"), tmp = Ruta("whatif_puntos.txt.tmp");
  std::error_code ec;
  std::filesystem::create_directories(ruta.parent_path(), ec);
  std::ifstream in(ruta);
  std::ofstream out(tmp, std::ios::trunc);
  int c = 0;
  for (std::string m; in >> m >> c;) if (m != mod) out << m << ' ' << c << '\n';
  for (const int x : suyas) out << mod << ' ' << x << '\n';
  in.close(), out.close();
  if (out) std::filesystem::rename(tmp, ruta, ec);
  if (!out || ec) REXLOG_WARN("dbz3 whatif: las capsulas halladas de '{}' no se pudieron guardar", mod);
}
// Una capsula nueva se pone sola si cabe con lo que lleva y sin quitar sitio a las de `despues`; si no, queda en el inventario.
void DarCapsula(uint8_t* base, int cap, const std::vector<int>& despues) {
  auto lleva = Puestas(LeerEquipo(base, DuViva()));
  const bool ya = std::find(lleva.begin(), lleva.end(), cap) != lleva.end();
  // El premio se anota en g_halladas o g_h.hechos y GuardarHistoria lo lleva al inventario.
  // El interruptor solo controla la escritura en el equipo, nunca la entrega.
  const bool automatico = REXCVAR_GET(dbz3_du_auto_equip);
  bool puesta = ya || (automatico && Cabe(base, lleva, cap));
  if (puesta && !ya) {
    lleva.push_back(cap);
    auto luego = lleva;
    for (const int c : despues) {
      if (c <= 0 || std::find(luego.begin(), luego.end(), c) != luego.end()) continue;
      if (Cabe(base, luego, c)) luego.push_back(c);
      else puesta = false;
    }
    if (puesta) PonerEquipo(base, DuViva(), lleva);
  }
  g_aviso = REXCVAR_GET(dbz3_du_extra_notices) ? int(puesta) : -1;
  g_aviso_hasta = 0;
  REXLOG_INFO("dbz3 whatif: capsula {} ganada: {}", cap,
              puesta ? "puesta" : automatico ? "no cabe, queda en el inventario" : "guardada en el inventario");
}
std::string Texto(const toml::table& t, const std::string& k) { return t[k].value_or(std::string()); }
}  // namespace

bool Activa() { return g_activa.load(std::memory_order_relaxed); }
bool RecuerdoDeBardock() {
  // La saga inicial usa 5400 + casilla. campaigns.cpp ya quita el bit de reintento.
  return Activa() && g_h.mod == "whatif_bardock" &&
         dbz3::campaigns::g_last_battle.load() == ((5400u + g_h.casilla) << 16);
}
// Con quien se juega el combate que toca (el siguiente a los ya ganados: vale en el combate, en el mapa y al continuar).
int Turno() { return size_t(g_h.hechos) < g_jugadores.size() ? g_jugadores[size_t(g_h.hechos)] : -1; }
int Luchador(uint32_t casilla) {
  if (!Activa() || casilla != g_h.casilla) return -1;
  const int j = Turno();
  return j >= 0 ? j : g_h.luchador;
}

// Las historias vienen como texto (mod center hd/campanas/whatif_*.toml): el arte del juego que usan se saca de la copia de
// cada uno al montarlas. Mod montado = su campana.toml es mas nuevo que el texto.
std::atomic<int> g_preparando{0};   // 0 sin cambios, 1 en marcha, 2 volver a abrir, 3 fallo
int EstadoMontaje() { return g_preparando.load(); }
std::map<std::string, std::filesystem::path> Fuentes() {
  std::map<std::string, std::filesystem::path> out;
  std::error_code ec;
  for (const auto& e : std::filesystem::directory_iterator(dbz3::ModsRoot().parent_path() / "mod center hd" / "campanas", ec)) {
    const std::string n = e.path().filename().string();
    if (n.rfind("whatif_", 0) == 0 && n.size() > 5 && n.find('.') == n.size() - 5 && n.ends_with(".toml")) out[n.substr(0, n.size() - 5)] = e.path();
  }
  return out;
}
std::string FirmaBustos(const std::filesystem::path& ruta) {
  std::ifstream f(ruta, std::ios::binary);
  std::string firma(64, '\0');
  if (!f.read(firma.data(), 64) || f.peek() != std::char_traits<char>::eof() ||
      firma.find_first_not_of("0123456789abcdef") != std::string::npos) return {};
  return firma;
}

bool SinMontar(const std::string& mod, const std::filesystem::path& fuente) {
  std::error_code a, b;
  const auto hecho = std::filesystem::last_write_time(dbz3::ModsRoot() / mod / "campana.toml", a);
  if (a || hecho < std::filesystem::last_write_time(fuente, b)) return true;
  if (!std::filesystem::is_regular_file(dbz3::ModsRoot() / mod / ".textos_formas_v1", b)) return true;
  const auto paquete = dbz3::ModsRoot() / "bustos_whatif";
  const auto firma = std::filesystem::exists(paquete / ".disabled", b) ? std::string() :
      FirmaBustos(paquete / "firmas" / (mod + ".sha256"));
  return firma != FirmaBustos(dbz3::ModsRoot() / mod / ".bustos_whatif");
}
bool HayHistoriasPendientes() {
  const auto fuentes = Fuentes();
  return std::any_of(fuentes.begin(), fuentes.end(), [](const auto& x) { return SinMontar(x.first, x.second); });
}
void Preparar() {
  // «Jugar sin mods» usa una raíz vacía, también en las partidas en línea.
  // Montar las campañas aquí duplicaría los datos en mods_vanilla.
  if (!dbz3::HeroeRegionHabilitada() || dbz3::VanillaSession()) return;
  if (!HayHistoriasPendientes()) return;
  g_preparando = 1;
  std::thread([] {
    const auto raiz = dbz3::HostDataRoot();
    const auto us = raiz / dbz3::settings::ResolveRegion(raiz);
    std::error_code ec;
    std::filesystem::create_directories(Ruta("whatif.log").parent_path(), ec);
    const bool ok = dbz3::heroe_ui::CorrerPython(dbz3::ModsRoot().parent_path() / "mod center hd" / "campana.py",
        L"--us \"" + us.wstring() + L"\" --mods \"" + dbz3::ModsRoot().wstring() + L"\" whatifs", Ruta("whatif.log"), HayHistoriasPendientes);
    g_preparando = ok ? 2 : 3;
    if (ok) REXLOG_INFO("dbz3 whatif: historias preparadas; se juegan al reiniciar");
    else REXLOG_WARN("dbz3 whatif: alguna historia no se pudo preparar (detalle en {})", Ruta("whatif.log").string());
  }).detach();
}

std::vector<Historia> Historias(uint8_t* base) {
  if (dbz3::VanillaSession()) return {};
  v1::Marca marca("whatif Historias");
  std::vector<Historia> out;
  std::vector<std::tuple<std::string, std::filesystem::path, int>> lista;   // mod, de donde se lee, espera
  auto fuentes = Fuentes();
  const auto avance = LeerAvance();
  const auto bloques = dbz3::historias::Leer(Ruta("whatif.bin"));
  const auto mods = dbz3::ListMods(false);
  for (const auto& mod : mods) {
    const auto fuente = fuentes.extract(mod.name);
    if (!mod.enabled) continue;
    if (!fuente.empty() && SinMontar(mod.name, fuente.mapped())) lista.emplace_back(mod.name, fuente.mapped(), std::max(1, g_preparando.load()));
    else lista.emplace_back(mod.name, dbz3::ModsRoot() / mod.name / "campana.toml", RehechaEnMarcha(mod.name) ? 2 : 0);
  }
  for (const auto& [mod, ruta] : fuentes) lista.emplace_back(mod, ruta, std::max(1, g_preparando.load()));
  for (const auto& [mod, ruta, espera] : lista) {
    std::ifstream f(ruta);
    std::string cab;
    if (!f || (!espera && (!std::getline(f, cab) || cab.rfind("[whatif]", 0) != 0))) continue;
    f.clear(), f.seekg(0);
    try {
      const toml::table todo = toml::parse(f);
      if (!todo["whatif"].is_table()) continue;
      const toml::table& t = *todo["whatif"].as_table();
      Historia h;
      h.mod = mod, h.espera = espera, h.escena = Texto(t, "escena");
      h.casilla = uint32_t(t["casilla"].value_or(-1));
      h.orden = t["orden"].value_or(0), h.dificultad = std::clamp(t["dificultad"].value_or(1), 1, 5);
      if (!espera && h.casilla >= 38) { REXLOG_WARN("dbz3 whatif: '{}': casilla fuera de la rueda", mod); continue; }
      // un personaje es un numero (del juego) o el nombre de roster.toml de uno anadido
      const auto id_de = [](const toml::node& n) {
        if (const auto v = n.value<int>(); v && !n.is_string()) return *v;
        return ClaveEstable(n.value_or(std::string()));   // sin plaza todavia: Empezar se la pide
      };
      const auto nombre_de = [](const toml::table& r) {
        std::map<std::string, std::string> m;
        for (const auto& [k, v] : r)
          if (const std::string c(k.str()); c.rfind("nombre_", 0) == 0) m[c.substr(7)] = v.value_or(std::string());
        if (m.empty()) m["es"] = r["nombre"].value_or(Texto(r, "personaje"));
        return m;
      };
      const auto falta = [&](const std::string& paquete, std::map<std::string, std::string> nombre) {
        std::error_code ec;
        const auto en = dbz3::ModsRoot() / std::filesystem::u8path(paquete);
        const bool esta = std::filesystem::is_directory(en, ec), fuera = std::filesystem::is_directory(std::filesystem::path(en) += ".disabled", ec);
        h.faltan.push_back({paquete, std::move(nombre), (esta && std::filesystem::exists(en / ".disabled", ec)) || (!esta && fuera) ? 1 : esta ? 2 : 0});
      };
      const std::string quien = t["jugador"].value_or(std::string());
      if (const auto* a = t["personajes"].as_array())
        for (const auto& n : *a)
          if (const int id = id_de(n); id >= 0 && id < 44) h.casillas.push_back(WheelSlot(base, id));
      if (const auto* a = t["requiere"].as_array())
        for (const auto& n : *a)
          if (const auto* r = n.as_table()) {
            const auto marcar = [&](std::string paquete) {
              if (paquete.empty() || paquete.find_first_of("/\\:") != std::string::npos ||
                  paquete == "." || paquete == "..") paquete = "_";
              falta(paquete, nombre_de(*r));
            };
            const std::string paquete = Texto(*r, "paquete");
            if (const auto* personaje = r->get("personaje")) {
              const std::string clave = Texto(*r, "personaje"), id = paquete.empty() ? clave : paquete;
              if (!clave.empty() && clave == quien) h.nombre = nombre_de(*r);
              if (PaqueteDesactivado(id, mods) || !PersonajeGuionDisponible(id_de(*personaje), mods)) marcar(id);
            } else if (r->get("traje")) {
              if (dbz3::roster::TrajePremio(uint32_t((*r)["traje"].value_or(-1)), mod) < 0) marcar(paquete);
            } else if (!paquete.empty()) {
              std::error_code ec;
              if (!std::filesystem::is_directory(dbz3::ModsRoot() / std::filesystem::u8path(paquete), ec) ||
                  PaqueteDesactivado(paquete, mods)) marcar(paquete);
            }
          }
      if (const auto* j = t.get("jugador"))
        if (const int id = id_de(*j); j->is_string() || id < 0 || id >= 44) {   // de un mod, este puesto o no: va en su catalogo, no en el de un nativo
          h.protagonista = quien.empty() ? "#" + std::to_string(id) : quien;
          h.casillas.clear();
          if (h.nombre.empty()) h.nombre["es"] = h.protagonista;
          if (!PaqueteDesactivado(quien, mods) && PersonajeGuionDisponible(id, mods)) h.luchador = id;
          else if (h.faltan.empty()) falta(quien, h.nombre);
        }
      if (const auto* a = t["combates"].as_array())
        for (const auto& n : *a) h.total += n.value_or(0);
      for (const auto& [k, v] : t) {
        const std::string clave(k.str()), idioma = clave.substr(clave.rfind('_') + 1), texto = v.value_or(std::string());
        if (clave.rfind("titulo_", 0) == 0) h.titulo[idioma] = texto;
        else if (clave.rfind("subtitulo_", 0) == 0) h.subtitulo[idioma] = texto;
        else if (clave.rfind("descripcion_", 0) == 0) h.descripcion[idioma] = texto;
        else if (clave.rfind("recompensa_", 0) == 0) h.recompensa[idioma] = texto;
      }
      if (const auto it = avance.find(mod); it != avance.end())
        h.hechos = std::min(it->second.hechos, h.total), h.completada = it->second.completada;
      h.a_medias = bloques.count({h.casilla, h.mod}) != 0;
      out.push_back(std::move(h));
    } catch (const toml::parse_error&) {
      REXLOG_WARN("dbz3 whatif: '{}' omitida: campana.toml ilegible", mod);
    }
  }
  std::stable_sort(out.begin(), out.end(), [](const Historia& a, const Historia& b) { return a.orden < b.orden; });
  return out;
}

// 100 + N = el traje que esta historia da tras el combate N («premio:N» al montar): su numero depende del orden de
// instalacion. Sin ese traje, -1: el que lleve.
int TrajeSuyo(int n, const std::string& mod) {
  return n > 100 ? dbz3::roster::TrajePremio(uint32_t(g_jugador.load()), mod + ":" + std::to_string(n - 100)) : n;
}

bool EmpezarConEleccion(uint8_t* base, const Historia& h, bool nueva, int& elegido) {
  if (Activa() || h.espera || !h.faltan.empty()) return false;
  v1::Marca marca(v1::Marcas() ? "whatif Empezar " + h.mod : std::string());
  if (h.casilla >= 38) return false;
  const auto mods = dbz3::ListMods(false);
  if (std::none_of(mods.begin(), mods.end(), [&](const auto& mod) { return mod.enabled && mod.name == h.mod; })) return false;
  std::vector<int> reservados;
  const auto resolver = [&](int id) -> int {
    if (!PersonajeGuionDisponible(id, mods)) return -1;
    if (id < 64) return id;
    const int guest = dbz3::roster::BindForStory(id, reservados);
    if (guest < 0 || guest >= 64 || dbz3::roster::ActiveGuestForLogical(id) != guest ||
        dbz3::roster::OnlineWireId(guest) != id) return -1;
    if (std::find(reservados.begin(), reservados.end(), id) == reservados.end()) reservados.push_back(id);
    return guest;
  };
  if (elegido >= 0 && !PersonajeWhatIfDisponible(elegido, mods)) elegido = -1;
  int luchador = -1;
  bool libre = false;
  std::call_once(g_once, Load);
  std::vector<int> combates, inicio, premios, jugadores;
  bool falta = false, traje_puesto = false;
  std::unordered_map<uint32_t, Combate> pide;
  std::map<uint32_t, int> puntos;
  try {
    std::ifstream f(dbz3::ModsRoot() / h.mod / "campana.toml");
    const toml::table t = toml::parse(f);
    const auto id_estable = [](const toml::node& n) {
      return n.is_integer() ? n.value_or(-1) : ClaveEstable(n.value_or(std::string()));
    };
    // El catalogo puede llevar abierto desde antes de que cambiasen los mods.
    if (const auto* a = t["whatif"]["requiere"].as_array())
      for (const auto& n : *a) if (const auto* r = n.as_table()) {
        if (const auto* personaje = r->get("personaje")) {
          const auto paquete = (*r)["paquete"].value_or(personaje->value_or(std::string()));
          if (PaqueteDesactivado(paquete, mods) || !PersonajeGuionDisponible(id_estable(*personaje), mods)) return false;
        }
        if (const auto* traje = r->get("traje"); traje &&
            dbz3::roster::TrajePremio(uint32_t(traje->value_or(-1)), h.mod) < 0) return false;
      }
    luchador = resolver(elegido);
    if (elegido >= 0 && luchador < 0) elegido = -1;
    libre = elegido >= 0;
    if (!libre) {
      luchador = resolver(h.luchador);
      if (h.luchador >= 0 && luchador < 0) return false;
    }
    g_planeta = t["whatif"]["planeta"].value_or(0);
    const auto id_de = [&](const toml::node& n) { return resolver(id_estable(n)); };
    const auto* protagonista = t["whatif"]["jugador"].node();
    if (protagonista && !libre && PaqueteDesactivado(protagonista->value_or(std::string()), mods)) return false;
    const int jugador = luchador >= 0 ? luchador : protagonista ? id_de(*protagonista) : -1;
    if (protagonista && jugador < 0) return false;
    g_jugador = jugador;
    traje_puesto = !libre && t["whatif"]["traje_puesto"].value_or(false);
    if (const auto* a = t["whatif"]["combates"].as_array())
      for (const auto& n : *a) combates.push_back(n.value_or(0));
    for (auto [clave, v] : {std::pair{"capsulas", &inicio}, std::pair{"premios", &premios}})
      if (const auto* a = t["whatif"][clave].as_array())
        for (const auto& n : *a) v->push_back(n.value_or(0));
    if (const auto* a = t["whatif"]["jugadores"].as_array(); !libre && a)
      for (const auto& n : *a) {
        const bool guion = n.is_integer() && n.value_or(0) == -1;
        const int id = guion ? -1 : id_de(n);
        if (!guion && id < 0) return false;
        jugadores.push_back(id);
      }
    const auto cada = [&](const char* seccion, auto poner) {
      const auto* filas = t[seccion].as_table();
      if (!filas) return;
      for (const auto& [k, v] : *filas)
        if (uint32_t w; ExtraKey(k.str(), w)) poner(pide[w], v);
    };
    cada("traje_jugador", [&](Combate& c, const toml::node& v) { c.traje = libre ? 0 : TrajeSuyo(v.value_or(-1), h.mod); });
    cada("forma_tope", [libre](Combate& c, const toml::node& v) { c.tope = libre ? -1 : v.value_or(-1); });
    cada("rival_mod", [&](Combate& c, const toml::node& v) { falta |= (c.rival = id_de(v)) < 0; });
    cada("rival2", [&](Combate& c, const toml::node& v) { falta |= (c.rival2 = id_de(v)) < 0; });   // sin ella, uno contra uno
    cada("traje_rival2", [](Combate& c, const toml::node& v) { c.traje2 = v.value_or(0); });
    cada("tag_team", [](Combate& c, const toml::node& v) { c.tag = v.value_or(false); });
    if (const auto* a = t["whatif"]["puntos"].as_array())
      for (const auto& n : *a)
        if (const auto* p = n.as_array(); p && p->size() == 2) puntos[uint32_t((*p)[0].value_or(0))] = (*p)[1].value_or(0);
  } catch (const toml::parse_error&) { return false; }
  if (falta) { REXLOG_WARN("dbz3 whatif: '{}': un rival no tiene plaza en el elenco", h.mod); return false; }
  const auto bloques = dbz3::historias::Leer(Ruta("whatif.bin"));
  const auto it = bloques.find({h.casilla, h.mod});
  if (!nueva && it == bloques.end()) nueva = true;

  g_foto = Tomar(base);
  g_aparte.emplace(Valores(Tablas()));
  Tablas() = Copia{};
  LeerMods(&h.mod);
  g_trajes.clear();
  g_jugadores = std::move(jugadores);
  if (libre) {
    g_trajes[luchador] = 0;
    g_start_form.clear();
    g_map_suit.clear();
  }
  if (traje_puesto) {   // el de quien la protagoniza y el de quien juegue algun capitulo
    std::vector<int> quienes{g_jugador.load()};
    quienes.insert(quienes.end(), g_jugadores.begin(), g_jugadores.end());
    for (const int id : quienes)
      if (const int t = id >= 0 ? dbz3::roster::TrajePremio(uint32_t(id), h.mod) : -1; t >= 0) g_trajes[id] = t;
  }
  for (auto& [w, traje] : g_map_suit) traje = TrajeSuyo(traje, h.mod);
  g_h = h, g_h.luchador = luchador, g_combates = std::move(combates), g_por_guardar = false, g_vista = false;
  g_du_sesion = -1, g_last_battle = 0xFFFFFFFFu;
  // el juego vuelca la partida sobre la DU en curso al confirmar la rueda (sub_821C2388): se prepara alli
  const uint32_t du = dbz3::GA(0x824BA110) + 208u, empezadas = du + 0x20000u + 44768u;
  const uint64_t bit = 1ull << h.casilla;
  if (!nueva) std::memcpy(base + du + 128 + kDuBlock * h.casilla, it->second.data(), kDuBlock);
  REX_STORE_U64(empezadas, nueva ? REX_LOAD_U64(empezadas) & ~bit : REX_LOAD_U64(empezadas) | bit);
  if (nueva && h.hechos) EscribirAvance(h.mod, {0, h.completada}), g_h.hechos = 0;
  g_pide = std::move(pide), g_inicio = std::move(inicio), g_premios = std::move(premios), g_puntos = std::move(puntos), g_punto = false, g_aviso = -1, g_aviso_hasta = 0;
  g_halladas = nueva ? std::set<int>{} : LeerHalladas(h.mod);
  if (nueva && !LeerHalladas(h.mod).empty()) EscribirHalladas(h.mod, {});
  if (nueva && !g_inicio.empty()) PonerEquipo(base, du, g_inicio);
  Inventario(base, du);
  g_guardado = LeerEquipo(base, du);
  g_activa = true;
  REXLOG_INFO("dbz3 whatif: empieza '{}' (casilla {}, {}, {} de {} combates)", h.mod, h.casilla, nueva ? "nueva" : "continuar", g_h.hechos, h.total);
  return true;
}

bool Empezar(uint8_t* base, const Historia& h, bool nueva) {
  int elegido = -1;
  return EmpezarConEleccion(base, h, nueva, elegido);
}

void Terminar(uint8_t* base) {
  if (!g_activa.exchange(false)) return;
  Poner(base, g_foto);
  g_foto = {};
  Tablas() = std::move(*g_aparte);
  g_aparte.reset();
  g_last_battle = 0xFFFFFFFFu;
  REXLOG_INFO("dbz3 whatif: acaba la sesion de '{}': partida de Universo Dragon restaurada", g_h.mod);
}

int TrajeDe(int id) {
  if (!Activa()) return -1;
  const auto it = g_trajes.find(id);
  return it == g_trajes.end() ? -1 : it->second;
}
int Traje() {
  if (!Activa()) return -1;
  const int j = Turno();
  return TrajeDe(j >= 0 ? j : g_jugador.load());
}
bool Ganada(const std::string& clave) {
  auto m = LeerAvance();
  const auto corte = clave.rfind(':');
  const std::string mod = clave.substr(0, corte);
  const int pide = corte == std::string::npos ? 0 : std::atoi(clave.c_str() + corte + 1);
  return m[mod].completada || (pide > 0 && std::max(m[mod].hechos, m[mod + ":max"].hechos) >= pide);
}
static Combate Pedido(uint32_t w) {
  const auto it = Activa() ? g_pide.find(w) : g_pide.end();
  return it == g_pide.end() ? Combate{} : it->second;
}
bool SinCompanero(uint32_t w) { return REXCVAR_GET(dbz3_historia_companero) < 2 && Pedido(w).tag; }
Combate EnCombate() {
  Combate c = Pedido(g_last_battle.load());
  if (REXCVAR_GET(dbz3_historia_companero) < 2) c.rival2 = -1;
  return c;
}
int Planeta() { return Activa() ? g_planeta : -1; }

bool EnPunto() { return Activa() && g_punto; }

void Escena(uint8_t* base, uint32_t w) {
  if (!Activa()) return;
  g_vista = true;
  const uint32_t code = w >> 16, entry = w & 0x7FFF;
  if (code == 1) {   // el final
    g_por_guardar = false;
    EscribirAvance(g_h.mod, {g_h.total, true});
    EscribirBloque(g_h.casilla, g_h.mod, nullptr);
    if (!g_halladas.empty()) EscribirHalladas(g_h.mod, {});
    REXLOG_INFO("dbz3 whatif: '{}' completada", g_h.mod);
    return;
  }
  g_punto = g_puntos.count(w & ~0x8000u) != 0;
  if (const auto p = g_puntos.find(w & ~0x8000u); p != g_puntos.end()) {
    g_por_guardar = true;   // su marca ya no esta: se guarda al volver a volar
    REXLOG_INFO("dbz3 whatif: punto {}.{} visto{}", code, entry, p->second ? "" : " (charla)");
    if (p->second && g_halladas.insert(p->second).second) {
      EscribirHalladas(g_h.mod, g_halladas);
      DarCapsula(base, p->second, {g_premios.begin() + std::min<size_t>(size_t(std::max(0, g_h.hechos)), g_premios.size()), g_premios.end()});
    }
    return;
  }
  if (code < 5400 || code >= 5800 || code % 100 != g_h.casilla || !(entry & 1)) return;   // victoria = entrada impar
  const size_t saga = (code - 5400) / 100;
  const int k = int(entry / 2);
  if (saga >= g_combates.size()) return;
  g_por_guardar = true;                          // tambien los opcionales se conservan
  if (k >= g_combates[saga]) return;             // opcional: no cuenta
  const int van = std::accumulate(g_combates.begin(), g_combates.begin() + saga, 0) + k + 1;
  if (van > g_h.hechos && size_t(van) <= g_premios.size() && g_premios[size_t(van) - 1] > 0) {   // lo ganado se pone solo si cabe
    DarCapsula(base, g_premios[size_t(van) - 1], {});
  }
  g_h.hechos = std::max(g_h.hechos, van);
  REXLOG_INFO("dbz3 whatif: '{}': {} de {} combates", g_h.mod, g_h.hechos, g_h.total);
}

static void GuardarHistoria(uint8_t* base) {
  const Equipo e = LeerEquipo(base, DuViva());
  if (e != g_guardado) REXLOG_INFO("dbz3 whatif: capsulas puestas: {} {} {} {} {} {} {}", int16_t(e[0]), int16_t(e[1]), int16_t(e[2]), int16_t(e[3]),
                                   int16_t(e[4]), int16_t(e[5]), int16_t(e[6]));
  g_guardado = e;
  Inventario(base, DuViva());
  EscribirBloque(g_h.casilla, g_h.mod, reinterpret_cast<const char*>(base + DuViva() + 128 + kDuBlock * g_h.casilla));
  EscribirAvance(g_h.mod, {g_h.hechos, g_h.completada});
}

void Mapa(uint8_t* base, bool libre) {
  if (!Activa()) return;
  g_vista = true;
  if (!libre) return;
  if (g_aviso >= 0 && !g_aviso_hasta) g_aviso_hasta = AhoraMs() + 6000;
  if (std::exchange(g_por_guardar, false) || LeerEquipo(base, DuViva()) != g_guardado) GuardarHistoria(base);   // tras cada combate, o si cambia de tecnicas
}

std::string Aviso() {
  if (!Activa() || g_aviso < 0 || !g_aviso_hasta) return {};
  if (REXCVAR_GET(dbz3_du_extra_notices) && AhoraMs() < g_aviso_hasta) return TextoCapsula(g_aviso == 1);
  g_aviso = -1, g_aviso_hasta = 0;
  return {};
}

void Obligadas(uint8_t* base, uint32_t ficha) {
  if (!Activa()) return;
  std::vector<int> v;
  for (uint32_t i = 0; i < std::min<uint32_t>(REX_LOAD_U32(ficha + 40), 7); ++i) v.push_back(int(REX_LOAD_U32(ficha + 44 + 4 * i)));
  const size_t suyas = v.size();
  const int j = Turno();
  const bool sustituto = j >= 0 && j != g_jugador.load();
  auto lleva = sustituto ? decltype(Puestas(LeerEquipo(base, DuViva()))){} : Puestas(LeerEquipo(base, DuViva()));
  // lo ultimo que se puso va primero; se repite porque una puede pedir otra que entra despues
  for (size_t antes = 0; antes != v.size();) {
    antes = v.size();
    for (auto it = lleva.rbegin(); it != lleva.rend(); ++it) if (Cabe(base, v, *it)) v.push_back(*it);
  }
  REX_STORE_U32(ficha + 32, sustituto ? std::max(TrajeDe(j), 0) : REX_LOAD_U8(DuViva() + 128 + kDuBlock * g_h.casilla + 4579));   // su traje
  REX_STORE_U32(ficha + 40, uint32_t(v.size()));
  for (uint32_t i = 0; i < 7; ++i) REX_STORE_U32(ficha + 44 + 4 * i, i < v.size() ? uint32_t(v[i]) : 0xFFFFFFFFu);
  std::string s;
  for (const int c : v) s += ' ' + std::to_string(c);
  REXLOG_INFO("dbz3 whatif: combate con {} capsulas obligadas:{}", suyas, s);
}

// true = la sesion ya ha pasado por la historia (la rueda o el titulo de despues son la vuelta)
bool Vista() { return Activa() && g_vista; }

// Guardado del juego en sesion: escribe la misma imagen que ya habia; la historia va en su archivo.
bool Guardar(PPCContext& ctx, uint8_t* base, Dbz3GuestFn orig) {
  if (!Activa()) return false;
  if (LeerEquipo(base, DuViva()) != g_guardado) GuardarHistoria(base);   // cambia de tecnicas y guarda sin volver a volar
  const uint32_t bufer = ctx.r3.u32;
  if (!bufer) return false;
  if (g_disco.size() == kDisco) {
    std::memcpy(base + bufer, g_disco.data(), kDisco);
  } else {   // nunca se cargo ni guardo: el juego escribe la partida de antes
    const Foto ahora = Tomar(base);
    Poner(base, g_foto);
    orig(ctx, base);
    Poner(base, ahora);
  }
  REXLOG_INFO("dbz3 whatif: el juego guarda: la partida de Universo Dragon queda como estaba");
  return true;
}
void Recordar(uint8_t* base, uint32_t bufer) {
  if (!Activa() && bufer) g_disco.assign(base + bufer, base + bufer + kDisco);
}
}  // namespace dbz3::whatif
