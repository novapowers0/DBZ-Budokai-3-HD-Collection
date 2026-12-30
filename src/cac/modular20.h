// Receta v1. La posición de cada grupo es estable, el orden del catálogo no lo es.
#pragma once
#include "cac.h"
#include "../launcher/i18n.h"
#include <algorithm>
#include <array>
#include <fstream>
#include <filesystem>
#include <sstream>
#include <system_error>
#include <string_view>

namespace dbz3::cac::mod20 {
enum Grupo { Cabeza, Pectoral, Hombros, Caderas, Cola, Botas, Expresion, Total, Modelo, Rostro };
inline constexpr const char* claves[] = {"cabeza", "pectoral", "hombros", "caderas", "cola", "botas", "expresion"};
inline constexpr const char* etiquetas[][2] = {
    {"Cabeza", "Head"}, {"Pectoral", "Chest"}, {"Hombros", "Shoulders"},    {"Caderas", "Hips"},
    {"Cola", "Tail"},   {"Botas", "Boots"},    {"Expresión", "Expression"}, {"", ""},
    {"Plantilla", "Template"}, {"Cara", "Face"}};
// La receta v1 conserva siete grupos. El catálogo enumera las parejas válidas
// de peinado y rostro. La variante sin sufijo conserva el aspecto anterior.
inline constexpr std::string_view kRoca = "_roca";
inline std::string Peinado(std::string_view id) {
  if (id.ends_with(kRoca)) id.remove_suffix(kRoca.size());
  return std::string(id);
}
inline const char* NombreCara(bool roca, bool ingles) {
  return roca ? (ingles ? "Stone" : "Roca") : (ingles ? "Classic" : "Clásica");
}
struct EstiloHumano {
  const char* nombre;
  std::string_view receta, archivo, sello;
};
inline constexpr std::array<EstiloHumano, 2> kEstilosHumanos{{
    {"Serena", "1:humano:serena35:ninguno:ninguno:ninguno:ninguno:ninguno:0", "serena35.gz",
     "da64e1f28b233fa83efd0d15e84b080b2b9f9fe0fa693d5eb15595830a820be3"},
    {"Noble", "1:humano:noble36:ninguno:ninguno:ninguno:ninguno:ninguno:0", "noble36.gz",
     "bd1e8915b403a8a1c0d3d88f7cdcad3339daf276a82bc7cd2befc9dcdb7f3ae5"},
}};
inline const EstiloHumano* BuscaEstiloHumano(std::string_view receta) {
  for (const auto& estilo : kEstilosHumanos)
    if (estilo.receta == receta) return &estilo;
  return nullptr;
}

using Seleccion = std::array<std::string, Total>;
struct Opcion {
  std::string id, es, en;
};
struct Catalogo {
  int menu = -1;
  std::string familia, sello, coral;
  std::array<std::vector<Opcion>, Total> grupos;
  std::array<bool, kEstilosHumanos.size()> estilos_humanos{};
  bool Disponible(const EstiloHumano& estilo) const {
    for (size_t i = 0; i < kEstilosHumanos.size(); ++i)
      if (kEstilosHumanos[i].receta == estilo.receta) return estilos_humanos[i];
    return false;
  }
  explicit operator bool() const { return !familia.empty(); }
  bool Nuevo() const { return menu == 10 || menu == 0 || menu == 35; }
  bool Tintes() const { return Nuevo() || familia == "freezer" || familia == "majin"; }
  bool Tinte(const std::string& r, int fila) const {
    Seleccion s;
    if (fila < 1 || fila > 4 || !Tintes() || BuscaEstiloHumano(r) || !Leer(r, s)) return false;
    constexpr int zona[] = {Pectoral, Caderas, Hombros, Botas};
    if (menu == 10 || menu == 35) return s[zona[fila - 1]] != grupos[zona[fila - 1]].front().id;
    if (menu == 0) {
      if (fila == 1) return s[Pectoral] == "marfil" || s[Hombros] == "brazales" || s[Botas] == "jade";
      if (fila == 3 || fila == 4) return s[Caderas] != "boxer";
    }
    return true;
  }
  bool ColorRostro(const std::string& r, int fila) const {
    Seleccion s;
    if (!Nuevo() || BuscaEstiloHumano(r) || !Leer(r, s)) return false;
    return fila == 4 || (fila == 1 && menu != 35 && Peinado(s[Cabeza]) != "ninguno");
  }
  const char* Etiqueta(int grupo, bool ingles) const {
    if (grupo == Cabeza) {
      if (menu == 11) return ingles ? "Antennae" : "Antenas";
      if (menu == 34) return ingles ? "Tendril" : "Apéndice";
      if (menu == 27 || menu == 38) return ingles ? "Headpiece" : "Tocado";
      if (menu == 29) return ingles ? "Hair" : "Peinado";
    }
    if (grupo == Rostro || grupo == Modelo || grupo == Expresion) return etiquetas[grupo][ingles];
    if (menu == 11) {
      if (grupo == Pectoral) return ingles ? "Top" : "Torso";
      if (grupo == Hombros) return ingles ? "Collar" : "Cuello";
      if (grupo == Caderas) return ingles ? "Belt" : "Cinturón";
    }
    if (menu == 34) {
      if (grupo == Pectoral) return ingles ? "Top" : "Torso";
      if (grupo == Caderas) return ingles ? "Sash" : "Fajín";
    }
    if (menu == 29) {
      if (grupo == Pectoral) return ingles ? "Top" : "Torso";
      if (grupo == Hombros) return ingles ? "Hands" : "Manos";
      if (grupo == Caderas) return ingles ? "Legs" : "Piernas";
      if (grupo == Botas) return ingles ? "Footwear" : "Calzado";
    }
    if (!Nuevo()) return etiquetas[grupo][ingles];
    static constexpr const char* comun[][2] = {
        {"Peinado", "Hair"}, {"Torso", "Top"}, {"Guantes", "Gloves"},
        {"Pantalón", "Trousers"}, {"Cola", "Tail"}, {"Botas", "Boots"}};
    if (menu == 35) {
      if (grupo == Cabeza) return ingles ? "Face and eyes" : "Cara y ojos";
      if (grupo == Cola) return ingles ? "Tendrils" : "Apéndices";
      if (grupo == Pectoral) return ingles ? "Jacket" : "Chaqueta";
    }
    if (menu == 0 && grupo == Pectoral) return ingles ? "Armour" : "Armadura";
    return comun[grupo][ingles];
  }
  const char* Nombre(const std::string& r, bool ingles) const {
    if (menu == 10)
      if (const auto* estilo = BuscaEstiloHumano(r)) return estilo->nombre;
    if (menu == 29) return "Lince";
    if (Nuevo()) {
      if (r == Codigo(Base())) return ingles ? "Sports base" : "Base deportiva";
      if (r == coral) return menu == 10 ? "Darío · Marea" : menu == 35 ? "Nimba" : "Alisio · Marfil";
      return menu == 10 ? "Darío" : menu == 35 ? "Nimba HD" : "Alisio";
    }
    if (r == Codigo(Base())) {
      if (familia == "namek") return "Sural";
      if (familia == "majin") return "Siro";
      return ingles ? "Pearl" : "Nácar";
    }
    if (r == coral && familia == "majin") return "Estela";
    if (r == coral && familia == "freezer") return "Coral";
    return "Modular HD";
  }
  const char* Plantilla(const std::string& r, bool ingles) const {
    if (!BuscaEstiloHumano(r) && r != coral && r != Codigo(Base())) return ingles ? "Custom" : "Personalizado";
    return Nombre(r, ingles);
  }
  Seleccion Base() const {
    Seleccion s;
    for (int i = 0; i < Total; ++i)
      if (!grupos[i].empty()) s[i] = grupos[i].front().id;
    return s;
  }
  const Opcion* Buscar(int grupo, std::string_view id) const {
    if (grupo < 0 || grupo >= Total) return nullptr;
    for (const auto& o : grupos[grupo])
      if (o.id == id) return &o;
    return nullptr;
  }
  std::string Codigo(const Seleccion& s) const {
    std::string r = "1:" + familia;
    for (const auto& id : s) r += ":" + id;
    return r;
  }
  bool Leer(const std::string& r, Seleccion& s) const {
    if (!*this || r.size() > 272) return false;
    std::istringstream in(r);
    std::string v, f;
    if (!std::getline(in, v, ':') || v != "1" || !std::getline(in, f, ':') || f != familia) return false;
    const bool estilo = menu == 10 && BuscaEstiloHumano(r);
    Seleccion tmp;
    for (int i = 0; i < Total; ++i)
      if (!std::getline(in, tmp[i], ':') || (!estilo && !Buscar(i, tmp[i]))) return false;
    if (Codigo(tmp) != r) return false;
    s = std::move(tmp);
    return true;
  }
  bool HayOpciones(const std::string& r, int grupo) const {
    Seleccion actual;
    if (BuscaEstiloHumano(r) || !Leer(r, actual)) return false;
    if (grupo == Rostro) {
      const auto pelo = Peinado(actual[Cabeza]);
      return Buscar(Cabeza, pelo) && Buscar(Cabeza, pelo + std::string(kRoca));
    }
    if (grupo == Cabeza) {
      for (const auto& o : grupos[Cabeza])
        if (o.id != actual[Cabeza] && o.id.ends_with(kRoca) == actual[Cabeza].ends_with(kRoca)) return true;
      return false;
    }
    return grupo >= 0 && grupo < Total && grupos[grupo].size() > 1;
  }
  bool Admite(const std::string& r) const {
    if (const auto* estilo = BuscaEstiloHumano(r)) return menu == 10 && Disponible(*estilo);
    Seleccion s;
    return Leer(r, s);
  }
};
inline bool Id(std::string_view s) {
  return !s.empty() && s.size() <= 32 && s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == s.npos;
}
// En el menú se conserva Humano y su primera plaza (10). El proveedor usa 0, FID 264.
// La ficha de montaje sólo viaja con el anfitrión real. El clásico 10 no cambia.
inline int Anfitrion(int menu) { return menu == 10 ? 0 : menu; }
inline int CuerpoEditor(int host, std::string_view receta) {
  return host == 0 && receta.starts_with("1:humano:") ? 10 : host;
}
inline std::string Normalizar(std::string r) {
  if (r.starts_with("1:humano:") && !r.starts_with("1:humano:serena35:") && !r.starts_with("1:humano:noble36:") &&
      std::count(r.begin(), r.end(), ':') == 7) {
    const auto botas = r.rfind(':', r.rfind(':') - 1);
    r.insert(botas, ":ninguno");
  }
  return r;
}
inline bool Formato(const std::string& r) {
  if (r.size() > 272 || !r.starts_with("1:") || r.back() == ':') return false;
  std::istringstream in(r);
  int n = 0;
  for (std::string campo; std::getline(in, campo, ':'); ++n)
    if (!Id(campo)) return false;
  return n == 2 + Total;
}
// Modelo terminado del Taller CaC (cac_taller20). El vínculo guarda la receta con la que se fabricó: al cambiar una
// pieza o un tinte modular queda en reposo y vuelve al deshacer. tintes25 no usa los canales modulares.
inline bool ClaveTaller(std::string_view s) {
  return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == s.npos;
}
inline bool VinculoTaller(const std::string& v) {
  return v.size() > 65 && v[64] == ':' && ClaveTaller(std::string_view(v).substr(0, 64)) && Formato(v.substr(65));
}
inline std::string_view Taller(const Heroe& h) {
  auto neutro = [](const Hsv& c) { return !c.h && !c.s && !c.v; };
  if (h.mod20.empty() || !h.cac100.empty() || !VinculoTaller(h.taller20) || h.taller20.substr(65) != Normalizar(h.mod20) ||
      !std::all_of(h.parte, h.parte + 4, neutro) || !neutro(h.ojos_c) || !neutro(h.pelo_c1)) return {};
  return std::string_view(h.taller20).substr(0, 64);
}
// Claves de manifiestos aprobados, independientes del nombre de archivo visible.
// Una variante puede destacarse sin sustituir el original al crear una plaza.
struct PortadaTaller {
  std::string_view clave, nombre;
  bool inicial;
};
inline constexpr PortadaTaller kPortadasTaller[] = {
    {"4df3ee1ee0bd54a440f52cd6303c5c5639704a39c7e89b8ed177969f80d93f17", "Darío HD", true},
    {"78750f66ae9c78188641a1bafa7ebe3a42a66961bfdb92b90bee91533f460a33", "Serena HD", false},
    {"2b65c5f569f89b8da42de52c53a306db14fe6061bf13de8d507d7a9c9bc5ad79", "Noble HD", false},
    {"6398e1d1434bf923a786dd81e544772f8c98681de532c7ecdc6cff942c0fbcab", "Alisio HD", true},
    {"7e64b4ca58308c1d99139c8c8b98e8aa6227c835452c9ed74806884c32c74a96", "Lince HD", true},
    {"2d1bf9d5aecfb4ac06000f6aa31eed2fb90466179a0208b001264fd65b2cf9cd", "Sural HD", true},
    {"02ab2ce3cee222c49f63678c8508d408b356772cc88fab58b8573f51849e969c", "Nimba HD", true},
    {"9f2a9bcb1778d68dd61ba97e6a0447f5743ffe75cb0c422a6bcfb6ce2e9e33de", "Siro HD", true},
    {"e7f9914cd428bf3717825ec7c304783a5b192475eaef59ec8d6845ea87f3204b", "Nácar HD", true},
    {"9656cc5267a1d3063aeb47ecf97ac296e40c2dc210d10644ba76a413d5b33318", "Nácar HD", true},
    {"064795ec2e4bbc3ddd61d706385b2a7d45e8065d657037d39d44767ea0628549", "Androide v2", false},
    {"9f736937b90e13e401dd1f0a2c60e2a0ef9cb4ad272eddc4184d378d90eb0e4e", "Serena v2", false},
    {"d32c57b2983becd78c3fbb0a1c93551f584c33a6216e7dcea6fdb58d48222efd", "Saiyan v2", false},
    {"e630f0b8a6d4e47d5ed0316d554a2eaa58ab358576294492969dcb904f4cd577", "Nimba v2", false},
};
inline const PortadaTaller* Portada(std::string_view clave) {
  for (const auto& p : kPortadasTaller)
    if (p.clave == clave) return &p;
  return nullptr;
}
struct ModeloTaller {
  std::string clave, receta, nombre;
};
// Manifiestos íntegros de `dir` para ese cuerpo. El AMB lo verifica el montador antes de usarlo.
template <class Hash>
std::vector<ModeloTaller> LeerTalleres(const std::filesystem::path& dir, int cuerpo, const Catalogo& c, Hash hash) {
  std::vector<ModeloTaller> v;
  std::error_code ec;
  for (std::filesystem::directory_iterator it(dir, ec), fin; !ec && it != fin && v.size() < 256; it.increment(ec)) {
    const auto& p = it->path();
    const auto nombre = p.stem().u8string();
    ModeloTaller t{std::string(nombre.begin(), nombre.end()), {}, {}};
    if (p.extension() != ".txt" || !ClaveTaller(t.clave) || hash(p) != t.clave) continue;
    std::ifstream in(p);
    std::string version, familia;
    int host = -1;
    if (!(in >> version >> host >> familia >> t.receta >> t.nombre) || version != "taller20v1" ||
        CuerpoEditor(host, t.receta) != cuerpo || BuscaEstiloHumano(t.receta) || !c.Admite(t.receta) ||
        t.nombre.size() > 96) continue;
    std::replace(t.nombre.begin(), t.nombre.end(), '_', ' ');
    v.push_back(std::move(t));
  }
  std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.nombre < b.nombre; });
  return v;
}
// El banco y el proveedor se verifican una vez al cargar. El montaje vuelve a
// cotejar el banco y la huella del AMB de origen antes de aceptar la vista.
inline std::string Familia(int cuerpo) {
  switch (cuerpo) {
    case 0: return "saiyan";
    case 10: return "humano";
    case 11: return "namek";
    case 29: return "androide";
    case 35:
    case 34: return "majin";
    case 27:
    case 38: return "freezer";
    default: return {};
  }
}
// La entrega verificada fija tanto las divisiones de los grupos como la pareja banco/proveedor.
inline std::string_view Indice(int cuerpo) {
  switch (cuerpo) {
    case 0: return "48786209194a1f84791c68f2ab730558eef646cfccbb5b63ad42c147283ad3a1";
    case 10: return "061b753da79ed3cd26295cea31ea7e3d81979e0f884f55cd6c687002152d15fd";
    case 35: return "caed46fa2b6b480d0c40dbfa33c74683e884a09f06b08e5d20d2c3ba5ec995c6";
    case 11: return "93684b9d9d5a19e247cde8d2cc0bc1f9dac774f4096d59019b609cf089e40993";
    case 27: return "e92b5c1d1a7dd68ae24e58ba3f16cbe180e02f754625839fc3322c4708abc17a";
    case 29: return "377484718f9073496dd128ab5b34e5532baf211d1917ede5b0926f34cce46663";
    case 34: return "38b9e19bacb2f7248d54db94f6d8bb99340a5202d7ffb41de3eb15811eee23a9";
    case 38: return "8e09e5089ad7e6cc534b75ec453c20bd0b5b5812f87b06d96d8d241e5aa67538";
    default: return {};
  }
}
template <class Hash>
Catalogo CargarDesde(const std::filesystem::path& dir, const std::filesystem::path& script, int cuerpo, Hash hash) {
  if (Familia(cuerpo).empty()) return {};
  const auto indice = dir / (std::to_string(Anfitrion(cuerpo)) + ".txt");
  std::ifstream in(indice);
  std::string version, banco, proveedor;
  Catalogo c;
  c.menu = cuerpo;
  int host = -1;
  if (!(in >> version >> host >> c.familia >> banco >> proveedor) || version != "mod20v1" || host != Anfitrion(cuerpo) ||
      c.familia != Familia(cuerpo) || banco.size() != 64 || proveedor.size() != 64 ||
      hash(dir / "piezas.gz") != banco || hash(script) != proveedor)
    return {};
  c.sello = hash(indice);
  if (c.sello != Indice(cuerpo)) return {};
  for (int i = 0; i < Total; ++i) {
    std::string k;
    int n = 0;
    if (!(in >> k >> n) || k != claves[i] || n < 1 || n > 64) return {};
    for (int j = 0; j < n; ++j) {
      Opcion o;
      if (!(in >> o.id >> o.es >> o.en) || !Id(o.id) || c.Buscar(i, o.id) || o.es.size() > 48 || o.en.size() > 48)
        return {};
      std::replace(o.es.begin(), o.es.end(), '_', ' ');
      std::replace(o.en.begin(), o.en.end(), '_', ' ');
      c.grupos[i].push_back(std::move(o));
    }
  }
  // Un índice editado a mano no puede anunciar IDs sin geometría en el banco.
  std::ifstream codigo(script);
  std::string firma, contrato = "# mod20v1 " + c.familia + " " + banco;
  for (const auto& grupo : c.grupos)
    for (const auto& o : grupo) contrato += " " + o.id;
  if (!std::getline(codigo, firma) || firma != contrato) return {};
  if (!(in >> c.coral) || !c.Admite(c.coral)) return {};
  std::string sobra;
  if (in >> sobra) return {};
  return c;
}
inline std::string Carpeta(int cuerpo) {
  const auto familia = Familia(cuerpo);
  return cuerpo == 35 ? "nimba" : familia == "freezer" ? "" : familia;
}
template <class Hash>
Catalogo Cargar(const std::filesystem::path& juego, int cuerpo, Hash hash) {
  const auto familia = Familia(cuerpo);
  if (familia.empty()) return {};
  // Mantener la distribución original de frío. Las otras familias no comparten archivos.
  const std::string sub = Carpeta(cuerpo);
  const auto dir = juego / "res" / "heroe" / "mod20" / sub;
  auto c = CargarDesde(dir, juego / "mod center hd" / "cac" / sub / "proveedor20.py", cuerpo, hash);
  if (c && cuerpo == 10) {
    for (size_t i = 0; i < kEstilosHumanos.size(); ++i) {
      const auto& estilo = kEstilosHumanos[i];
      const auto archivo = dir / estilo.archivo;
      std::error_code ec;
      const auto tam = std::filesystem::file_size(archivo, ec);
      c.estilos_humanos[i] = !ec && tam <= 512 * 1024 && hash(archivo) == estilo.sello;
    }
  }
  return c;
}
// Mantener un error explícito en la clave local para que no reaparezca una malla clásica.
inline bool CombinacionEstiloHumano(const Heroe& h) {
  const auto neutro = [](const Hsv& c) { return !c.h && !c.s && !c.v; };
  return h.taller20.empty() && h.cac100.empty() && std::all_of(h.parte, h.parte + 4, neutro) &&
         neutro(h.ojos_c) && neutro(h.pelo_c1);
}
inline std::string Parametros(const Catalogo& c, const Heroe& h, bool local) {
  if (h.mod20.empty()) return {};
  const std::string r = Normalizar(h.mod20);
  if (!Formato(r)) return ";mod20=invalida";
  std::string s = ";mod20=" + r;
  if (local) {
    const auto* estilo = BuscaEstiloHumano(r);
    s += ";banco20=";
    s += h.cac100.empty() && c.Admite(r) && (!estilo || CombinacionEstiloHumano(h)) ? (estilo ? estilo->sello : std::string_view(c.sello)) : "ausente";
  }
  return s;
}
const Catalogo& Para(int cuerpo, int traje);
std::vector<ModeloTaller> Talleres(int cuerpo, int traje);
bool Vigente(int cuerpo, int traje, const Heroe& h);
bool Previsto(int cuerpo, int traje);
bool Habilitado();
bool RegionUS();
inline const char* AvisoRegion() {
  return dbz3::i18n::T("El creador por piezas solo funciona con la versión US.", "Building with parts only works with the US version.");
}
inline int Fila(const Catalogo& c, const Heroe& h, bool rostro, int f, int ultima) {
  if (h.mod20.empty()) return c && !rostro && f == ultima && h.cac100.empty() ? Modelo : -1;
  if (rostro) {
    if (!c.Admite(h.mod20)) return f == 0 ? Modelo : -1;
    // En Nimba la cara ya se guarda en cabeza y el apéndice en cola.
    if (f == 2) return c.menu == 35 ? Cola : Rostro;
    return f == 0 ? Cabeza : f == 3 ? Expresion : -1;
  }
  constexpr int orden[] = {Pectoral, Hombros, Caderas, Cabeza, Cola, Botas};
  return f == 5 ? Modelo : f >= 6 && f <= 11 ? orden[f - 6] : -1;
}
template <class Agregar>
void Opciones(const Catalogo& c, const Heroe& h, int grupo, bool ingles, Agregar agregar) {
  Seleccion actual;
  if (grupo == Modelo) {
    auto x = h;
    x.mod20.clear();
    agregar(ingles ? "Classic" : "Clásico", x);
    if (!c || !h.cac100.empty()) return;
    if (!h.mod20.empty() && !c.Leer(h.mod20, actual)) return;
    if (h.mod20.empty() || BuscaEstiloHumano(h.mod20)) actual = c.Base();
    x.mod20 = c.Codigo(actual);
    const auto base = c.Codigo(c.Base());
    agregar(c.Plantilla(x.mod20, ingles), x);
    if (x.mod20 != base) {
      auto original = x;
      original.mod20 = base;
      agregar(c.Nombre(base, ingles), original);
    }
    if (!c.coral.empty() && c.coral != base && c.coral != x.mod20) {
      x.mod20 = c.coral;
      agregar(c.Nombre(x.mod20, ingles), x);
    }
    if (c.menu == 10) {
      std::fill_n(x.parte, 4, Hsv{});
      x.ojos_c = x.pelo_c1 = {};
      for (const auto& estilo : kEstilosHumanos) {
        if (!c.Disponible(estilo)) continue;
        x.mod20 = estilo.receta;
        x.taller20.clear();
        x.tintes25.clear();
        agregar(estilo.nombre, x);
      }
    }
    return;
  }
  if (BuscaEstiloHumano(h.mod20) || !c.Leer(h.mod20, actual)) return;
  const bool roca = actual[Cabeza].ends_with(kRoca);
  if (grupo == Rostro) {
    const auto pelo = Peinado(actual[Cabeza]);
    for (bool variante : {false, true}) {
      auto id = variante ? pelo + std::string(kRoca) : pelo;
      if (!c.Buscar(Cabeza, id)) continue;
      auto x = h;
      actual[Cabeza] = id;
      x.mod20 = c.Codigo(actual);
      agregar(NombreCara(variante, ingles), x);
    }
    return;
  }
  if (grupo < 0 || grupo >= Total) return;
  for (const auto& o : c.grupos[grupo]) {
    if (grupo == Cabeza && o.id.ends_with(kRoca) != roca) continue;
    auto x = h;
    actual[grupo] = o.id;
    x.mod20 = c.Codigo(actual);
    agregar(ingles ? o.en : o.es, x);
  }
}

// Opciones del vestuario del modelo propio. Se recalculan al cambiar una pieza, nunca al pintar cada fila.
// Cada opción contiene la receta completa. Al cambiar de peinado se conserva la variante de rostro.
struct VestuarioModelo {
  struct Lista {
    std::string es, en;
    std::vector<Opcion> piezas;
    int actual = 0;
    bool tinte = false, iris = false;
  };
  Lista cabeza, rostro, expresion, cola;
  const Lista& GrupoDe(int grupo) const {
    if (grupo == Cabeza) return cabeza;
    if (grupo == Rostro) return rostro;
    return grupo == Cola ? cola : expresion;
  }
  bool Preparar(const Catalogo& c, const Heroe& h) {
    *this = {};
    if (!h.cac100.empty() || !c.Admite(h.mod20)) return false;
    // Un modelo terminado conserva su propia cabeza y colores. No deshacer su vínculo al vestirlo.
    if (BuscaEstiloHumano(h.mod20) || !Taller(h).empty()) return true;
    auto lista = [&](int grupo, Lista& out, bool tinte) {
      if (!tinte && !c.HayOpciones(h.mod20, grupo)) return;
      out.es = c.Etiqueta(grupo, false);
      out.en = c.Etiqueta(grupo, true);
      out.tinte = tinte;
      Opciones(c, h, grupo, false, [&](const std::string& texto, const Heroe& opcion) {
        if (opcion.mod20 == h.mod20) out.actual = int(out.piezas.size());
        out.piezas.push_back({opcion.mod20, texto, texto});
      });
      size_t i = 0;
      Opciones(c, h, grupo, true, [&](const std::string& texto, const Heroe& opcion) {
        if (i < out.piezas.size() && out.piezas[i].id == opcion.mod20) out.piezas[i].en = texto;
        ++i;
      });
    };
    // En el cuerpo 35 la cabeza contiene la cara completa, sin un selector de rostro adicional.
    lista(Cabeza, cabeza, c.ColorRostro(h.mod20, c.menu == 35 ? 4 : 1));
    cabeza.iris = c.menu == 35;
    if (c.menu != 35) lista(Rostro, rostro, c.ColorRostro(h.mod20, 4));
    rostro.iris = true;
    lista(Expresion, expresion, false);
    lista(Cola, cola, false);
    return true;
  }
};
}  // namespace dbz3::cac::mod20
