// Vestuario: catálogo vivo y conjuntos guardados. El formato está en vestuario.h.
#include "vestuario.h"

#include <chrono>
#include <mutex>
#include <thread>
#include <optional>
#include <sstream>

#ifndef DBZ3_VESTUARIO_TEST
#include <rex/cvar.h>
#include "../mods.h"
#include "../launcher/settings.h"
REXCVAR_DEFINE_BOOL(dbz3_vestuario, true, "DBZ3", "Crear luchador: vestuario por zonas");
#endif

namespace dbz3::vestuario {
namespace {
#ifdef DBZ3_VESTUARIO_TEST
std::filesystem::path RutaCatalogo() { return "vestuario_cat.toml"; }
std::filesystem::path RutaPropios() { return "vestuario_user.toml"; }
bool Encendido() { return true; }
#else
std::filesystem::path RutaCatalogo() { return dbz3::ModsRoot().parent_path() / "res" / "heroe" / "vestuario.toml"; }
std::filesystem::path RutaPropios() { return dbz3::settings::UserDataRoot() / "vestuario.toml"; }
bool Encendido() { return REXCVAR_GET(dbz3_vestuario); }
#endif

const Catalogo& Cat() {
  static const Catalogo c = CargarCatalogo(RutaCatalogo());
  return c;
}
std::mutex g_mutex;
namespace fs = std::filesystem;
using Lista = std::vector<Conjunto>;
std::optional<Lista> g_propios;

// Un archivo ausente es distinto de uno que no se pudo leer. Este último
// nunca se debe usar para reemplazar un respaldo bueno con una lista vacía.
enum class Estado { Ausente, Valido, Danado };
Estado LeerPropios(const fs::path& f, Lista& v) {
  std::error_code e;
  if (!fs::exists(f, e)) return e ? Estado::Danado : Estado::Ausente;
  std::ifstream in(f, std::ios::binary);
  if (!in) return Estado::Danado;
  try {
    auto doc = toml::parse(in);
    if (in.bad()) return Estado::Danado;
    const auto* a = doc["conjunto"].as_array();
    if (!a && !doc.empty()) return Estado::Danado;
    auto candidatos = LeerConjuntos(doc, true);
    if (a && candidatos.size() != a->size()) return Estado::Danado;
    v = std::move(candidatos);
    return Estado::Valido;
  } catch (const toml::parse_error&) {
    return Estado::Danado;
  }
}
Lista& Propios() {  // con g_mutex tomado
  if (!g_propios) {
    auto f = RutaPropios();
    Lista v;
    if (LeerPropios(f, v) != Estado::Valido) LeerPropios(f += ".bak", v);
    g_propios = std::move(v);
  }
  return *g_propios;
}
bool Iguales(const Lista& a, const Lista& b) {
  return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const Conjunto& x, const Conjunto& y) {
    return x.nombre[0] == y.nombre[0] && x.vestuario == y.vestuario;
  });
}
std::string Cita(const std::string& s) {
  std::ostringstream o;
  o << toml::value<std::string>(s);
  return o.str();
}
bool Relevar(const fs::path& temporal, const fs::path& destino) {
  std::error_code e;
  for (int i = 0; i < 10; ++i) {
    fs::rename(temporal, destino, e);
    if (!e) return true;
    if (e != std::errc::permission_denied) break;
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
  }
  return false;
}
bool Volcar(const Lista& v) {
  const auto f = RutaPropios();
  std::error_code e;
  if (f.has_parent_path()) fs::create_directories(f.parent_path(), e);
  if (e) return false;
  auto bak = f;
  bak += ".bak";
  Lista anteriores;
  const auto estado = LeerPropios(f, anteriores);
  if (estado != Estado::Valido) {
    auto reserva = LeerPropios(bak, anteriores);
    if (reserva == Estado::Danado || (estado == Estado::Danado && reserva != Estado::Valido)) return false;
  }
  // Otra sesión pudo guardar o borrar conjuntos desde la apertura del menú.
  if (!Iguales(anteriores, Propios())) return false;

  const auto sufijo = ".tmp." + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
  auto tmp = f;
  tmp += sufijo;
  {
    std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
    if (v.empty()) o << "conjunto = []\n";
    for (const auto& c : v) o << "[[conjunto]]\nnombre = " << Cita(c.nombre[0]) << "\nvestuario = " << Cita(c.vestuario) << "\n\n";
    o.close();
    if (!o) return false;
  }
  Lista leidos;
  if (LeerPropios(tmp, leidos) != Estado::Valido || !Iguales(v, leidos)) return false;
  if (estado == Estado::Valido) {
    auto copia = bak;
    copia += sufijo;
    if (!fs::copy_file(f, copia, fs::copy_options::none, e) ||
        LeerPropios(copia, leidos) != Estado::Valido || !Iguales(anteriores, leidos) ||
        !Relevar(copia, bak)) return false;
  } else if (estado == Estado::Danado) {
    // Conserva tanto el documento dañado como la copia de la que se han leído los conjuntos.
    auto roto = f;
    roto += ".roto" + sufijo;
    if (!fs::copy_file(f, roto, fs::copy_options::none, e)) return false;
  }
  return Relevar(tmp, f);
}
}  // namespace

bool Activo() { return Encendido() && !Cat().piezas.empty(); }

bool Disponible(int cuerpo) {
  if (!Encendido()) return false;
  const auto& piezas = Cat().piezas;
  return std::any_of(piezas.begin(), piezas.end(), [cuerpo](const Pieza& p) { return p.Vale(cuerpo); });
}
int Revision() { return Cat().revision; }
std::vector<const Pieza*> Piezas(Zona z, int cuerpo) {
  std::vector<const Pieza*> r;
  for (const auto& p : Cat().piezas)
    if (p.zona == z && p.Vale(cuerpo)) r.push_back(&p);
  return r;
}
const Pieza* Puesta(const std::string& v, Zona z) {
  const std::string id = Leer(v)[z].id;
  for (const auto& p : Cat().piezas)
    if (p.zona == z && p.id == id) return &p;
  return nullptr;
}
void Poner(std::string& v, Zona z, const std::string& id) {
  auto p = Leer(v);
  if (p[z].id != id) p[z] = Puesto{IdValido(id) ? id : std::string(), {}};
  v = Escribir(p);
}
cac::Hsv Color(const std::string& v, Zona z, int canal, int forma) {
  const auto p = Leer(v);
  for (int f : {forma, 0})
    if (auto it = p[z].color.find(f); it != p[z].color.end() && canal >= 0 && size_t(canal) < it->second.size())
      return it->second[canal];
  return {};
}
void PonerColor(std::string& v, Zona z, int canal, int forma, cac::Hsv c) {
  auto p = Leer(v);
  if (p[z].id.empty() || canal < 0 || canal >= kMaxCanales || forma < 0 || forma > kMaxForma) return;
  if (!p[z].color.count(forma)) p[z].color[forma] = p[z].color[0];  // empieza en lo que se veía
  auto& l = p[z].color[forma];
  if (l.size() <= size_t(canal)) l.resize(canal + 1);
  l[canal] = c;
  v = Limpio(Escribir(p));
}
std::vector<Conjunto> Conjuntos(int cuerpo) {
  std::vector<Conjunto> r;
  for (const auto& c : Cat().conjuntos)
    if (std::find(c.cuerpos.begin(), c.cuerpos.end(), cuerpo) != c.cuerpos.end()) r.push_back(c);
  std::lock_guard l(g_mutex);
  for (const auto& c : Propios()) r.push_back(c);
  return r;
}
bool GuardarConjunto(const std::string& nombre, const std::string& v) {
  Conjunto c;
  if (nombre.empty() || nombre.size() > 48) return false;
  for (auto& n : c.nombre) n = nombre;
  c.vestuario = Limpio(v);
  c.propio = true;
  if (c.vestuario.empty()) return false;
  std::lock_guard l(g_mutex);
  auto n = Propios();
  auto it = std::find_if(n.begin(), n.end(), [&](const Conjunto& x) { return x.nombre[0] == c.nombre[0]; });
  if (it != n.end() || n.size() >= kMaxConjuntos) return false;
  n.push_back(c);
  if (!Volcar(n)) return false;
  g_propios = std::move(n);
  return true;
}
bool RenombrarConjunto(int i, const std::string& nombre) {
  if (nombre.empty() || nombre.size() > 48) return false;
  std::lock_guard l(g_mutex);
  auto n = Propios();
  if (i < 0 || size_t(i) >= n.size()) return false;
  if (n[i].nombre[0] == nombre) return true;
  if (std::any_of(n.begin(), n.end(), [&](const Conjunto& x) { return x.nombre[0] == nombre; })) return false;
  for (auto& s : n[i].nombre) s = nombre;
  if (!Volcar(n)) return false;
  g_propios = std::move(n);
  return true;
}
bool BorrarConjunto(int i) {
  std::lock_guard l(g_mutex);
  auto n = Propios();
  if (i < 0 || size_t(i) >= n.size()) return false;
  n.erase(n.begin() + i);
  if (!Volcar(n)) return false;
  g_propios = std::move(n);
  return true;
}
}  // namespace dbz3::vestuario
