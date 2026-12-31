// SPDX-License-Identifier: MIT
#include "guardado.h"

#include <toml++/toml.hpp>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <utility>

#include "../heroe_coleccion_io.h"

namespace dbz3::another_road {
namespace {
void Validar(bool valido, const std::string& msg) {
  if (!valido) throw std::runtime_error(msg);
}

int Entero(const toml::table& t, const char* clave, int min, int max) {
  auto v = t[clave].value<int>();
  Validar(t[clave].is_integer() && v && *v >= min && *v <= max, std::string("Valor inválido: ") + clave);
  return *v;
}

const toml::array& Lista(const toml::table& t, const char* clave) {
  auto* a = t[clave].as_array();
  Validar(a != nullptr, std::string("Falta lista: ") + clave);
  return *a;
}

template <size_t N>
void Cadenas(const toml::table& t, const char* clave, std::array<std::string, N>& dest) {
  const auto& a = Lista(t, clave);
  Validar(a.size() == N, std::string("Tamaño incorrecto: ") + clave);
  for (size_t i = 0; i < N; ++i) {
    Validar(a[i].is_string(), "Se esperaba una cadena");
    dest[i] = *a[i].value<std::string>();
  }
}

std::filesystem::path Copia(std::filesystem::path ruta) { return ruta += ".bak"; }

// Quita de en medio un archivo ilegible sin borrarlo ni pisar otro apartado antes.
void Apartar(const std::filesystem::path& ruta) {
  std::error_code ec;
  if (!std::filesystem::exists(ruta, ec)) return;
  auto roto = ruta;
  roto += ".roto";
  if (std::filesystem::exists(roto, ec))
    roto += "-" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
  std::filesystem::rename(ruta, roto, ec);
}

// Lo descartado deja de estar en el próximo guardado y .bak solo dura uno: copia aparte del original.
// La fecha del archivo da el nombre, así abrir sin guardar no acumula copias.
void ConservarOriginal(const std::filesystem::path& ruta) {
  std::error_code ec;
  auto aparte = ruta;
  const auto fecha = std::filesystem::last_write_time(ruta, ec);
  aparte += ".original-" + std::to_string(static_cast<long long>(fecha.time_since_epoch().count()));
  if (!ec) std::filesystem::copy_file(ruta, aparte, std::filesystem::copy_options::skip_existing, ec);
}

bool LeerCampana(const std::filesystem::path& ruta, const CatalogoAR& cat, CampanaAR* out, std::string* err) {
  std::ifstream f(ruta, std::ios::binary);
  if (!f) {
    if (err) *err = "No se puede abrir la partida";
    return false;
  }
  std::ostringstream s;
  s << f.rdbuf();
  if (f.bad() || s.fail()) {
    if (err) *err = "No se pudo leer la partida";
    return false;
  }
  return DeserializarCampana(s.str(), cat, out, err);
}
}  // namespace

std::string SerializarCampana(const CampanaAR& c) {
  toml::table raiz{{"version", 1},
                   {"dificultad", int(c.Dificultad())},
                   {"zenies", c.Zenies()},
                   {"capitulo_max", c.CapituloMax()}};
  // Extensión aditiva de v1. El lector anterior ignora las dos claves.
  toml::array coleccion;
  for (int i = 0; i < kIndicesColeccion; ++i) coleccion.push_back(c.Coleccion(i));
  raiz.insert("coleccion", std::move(coleccion));
  raiz.insert("niveles_tienda", int64_t(c.NivelesTienda()));
  // Formato 2 (16/12): City DF por mision. "version" sigue en 1 para que un exe anterior
  // cargue la partida (ignora las claves nuevas); "formato" lleva la version real.
  raiz.insert("formato", kFormatoGuardado);
  toml::array df;
  for (const auto& [mision, pct] : c.DefensaCiudad()) df.push_back(toml::table{{"mision", mision}, {"pct", pct}});
  raiz.insert("defensa_ciudad", std::move(df));
  // Claves opcionales: sin ellas la partida anterior carga igual.
  if (c.SemillaCartas()) raiz.insert("semilla_cartas", int64_t(c.SemillaCartas()));
  if (!c.OfertaCarta().empty()) {
    toml::array oferta;
    for (const auto& id : c.OfertaCarta()) oferta.push_back(id);
    raiz.insert("oferta_carta", std::move(oferta));
  }
  toml::array eq, tableros, nodos;
  for (const auto& clave : c.Equipo()) eq.push_back(clave);
  raiz.insert("equipo", std::move(eq));
  // Preferencias opcionales por luchador. Sin ellas se conserva el inicio anterior.
  toml::table ordenes;
  for (const auto& [clave, orden] : c.OrdenesIniciales()) ordenes.insert(clave, int(orden));
  if (!ordenes.empty()) raiz.insert("ordenes_iniciales", std::move(ordenes));
  toml::table formas;
  for (const auto& [clave, tablero] : c.Tableros())
    if (int f = c.FormaElegida(clave); f >= 0) formas.insert(clave, f);
  if (!formas.empty()) raiz.insert("formas_elegidas", std::move(formas));
  toml::table inv;
  for (const auto& [id, n] : c.Inventario()) inv.insert(id, n);
  raiz.insert("inventario", std::move(inv));
  for (const auto& [clave, t] : c.Tableros()) {
    toml::array slots;
    for (const auto& id : t.casillas) slots.push_back(id);
    tableros.push_back(
        toml::table{{"clave", clave}, {"abiertas", int(t.ranuras_abiertas)}, {"casillas", std::move(slots)}});
  }
  raiz.insert("tableros", std::move(tableros));
  for (const auto& [id, n] : c.EstadosNodos())
    nodos.push_back(toml::table{
        {"id", id}, {"disponible", n.disponible}, {"superado", n.superado}, {"rango", int(n.mejor_rango)}});
  raiz.insert("nodos", std::move(nodos));
  std::ostringstream s;
  s << raiz << '\n';
  return s.str();
}

bool DeserializarCampana(const std::string& texto, const CatalogoAR& cat, CampanaAR* out, std::string* err) {
  if (err) err->clear();
  std::string fuera;  // lo que ya no está en el catálogo se descarta sin perder el resto
  auto falta = [&](bool existe, const std::string& id) {
    if (!existe) fuera += (fuera.empty() ? "Descartado: " : ", ") + id;
    return !existe;
  };
  try {
    Validar(out != nullptr, "Destino nulo");
    const auto t = toml::parse(texto);
    Entero(t, "version", 1, 1);
    CampanaAR nueva;
    nueva.SetDificultad(static_cast<DificultadAR>(Entero(t, "dificultad", 0, 3)));
    nueva.SetCapituloMax(Entero(t, "capitulo_max", 1, 7));
    nueva.SetZenies(Entero(t, "zenies", 0, std::numeric_limits<int>::max()));
    std::array<std::string, 3> eq;
    Cadenas(t, "equipo", eq);
    Validar(eq[0].empty() || cat.BuscarPersonaje(eq[0]), "Falta el personaje del jugador: " + eq[0]);
    for (auto& p : eq)
      if (falta(p.empty() || cat.BuscarPersonaje(p), p)) p.clear();
    nueva.SetEquipo(eq);
    if (t.contains("ordenes_iniciales")) {
      const auto* ordenes = t["ordenes_iniciales"].as_table();
      Validar(ordenes != nullptr, "Se esperaba una tabla de órdenes");
      for (const auto& [k, v] : *ordenes) {
        const std::string clave(k.str());
        if (falta(cat.BuscarPersonaje(clave), clave)) continue;
        const auto n = v.value<int>();
        Validar(v.is_integer() && n && *n >= 0 && *n < kOrdenesCampo,
                "Orden inicial inválida para " + clave);
        nueva.SetOrdenInicial(clave, OrdenCampo(*n));
      }
    }
    if (const auto* formas = t["formas_elegidas"].as_table()) {
      for (const auto& p : cat.personajes) {
        const auto f = (*formas)[p.clave].value<int>();
        if (f && *f >= 0 && *f < 8) nueva.SetFormaElegida(p.clave, *f);
      }
    }
    std::map<std::string, int> inv, usadas;
    Validar(t["inventario"].is_table(), "Falta inventario");
    for (const auto& [k, v] : *t["inventario"].as_table()) {
      std::string id(k.str());
      if (falta(cat.BuscarCarta(id), id)) continue;
      auto n = v.value<int>();
      Validar(v.is_integer() && n && *n >= 0 && *n <= 30,
              "Inventario inválido: " + id);
      inv.emplace(id, *n);
    }
    nueva.SetInventario(inv);  // v1 sin colección: estado 2 para todas las copias existentes
    if (t.contains("coleccion")) {
      const auto& a = Lista(t, "coleccion");
      Validar(a.size() == kIndicesColeccion, "Tamaño de colección inválido");
      for (int i = 0; i < kIndicesColeccion; ++i) {
        auto valor = a[i].value<int>();
        Validar(a[i].is_integer() && valor && *valor >= 0 && *valor <= 3, "Estado de colección inválido");
        nueva.SetColeccion(i, *valor);
      }
    }
    if (t.contains("niveles_tienda")) {
      auto mascara = t["niveles_tienda"].value<uint32_t>();
      Validar(t["niveles_tienda"].is_integer() && mascara.has_value(), "Máscara de tienda inválida");
      nueva.SetNivelesTienda(*mascara);
    }
    std::map<std::string, TableroPersonaje> tableros;
    for (const auto& v : Lista(t, "tableros")) {
      Validar(v.is_table(), "Se esperaba un tablero");
      auto clave = (*v.as_table())["clave"].value_or(std::string{});
      if (falta(cat.BuscarPersonaje(clave), clave)) continue;
      Validar(!tableros.contains(clave), "Tablero repetido: " + clave);
      auto& tb = tableros[clave];
      tb.ranuras_abiertas = static_cast<uint16_t>(Entero(*v.as_table(), "abiertas", 0, 511));
      Cadenas(*v.as_table(), "casillas", tb.casillas);
      for (int i = 0; i < 9; ++i) {
        auto& id = tb.casillas[i];
        if (falta(id.empty() || cat.BuscarCarta(id), id)) id.clear();
        if (!id.empty())
          Validar((tb.ranuras_abiertas & (1 << i)) && ++usadas[id] <= nueva.CopiasTotales(id),
                  "Carta sin copia o en ranura cerrada: " + id);
      }
    }
    nueva.SetTableros(tableros);
    std::map<int, EstadoNodo> estados;
    for (const auto& v : Lista(t, "nodos")) {
      Validar(v.is_table(), "Se esperaba un nodo");
      const auto& fila = *v.as_table();
      Validar(fila["disponible"].is_boolean() && fila["superado"].is_boolean(), "Nodo inválido");
      int id = Entero(*v.as_table(), "id", 100, 799);
      auto* c = cat.BuscarCapitulo(id / 100);
      if (falta(c && std::any_of(c->nodos.begin(), c->nodos.end(), [&](const auto& n) { return n.id == id % 100; }),
                "nodo " + std::to_string(id)))
        continue;
      Validar(!estados.contains(id), "Nodo repetido");
      auto& n = estados[id];
      n.disponible = fila["disponible"].value_or(false);
      n.superado = fila["superado"].value_or(false);
      n.mejor_rango = static_cast<RangoAR>(Entero(*v.as_table(), "rango", 0, 6));
      Validar(!n.superado || n.disponible, "Nodo superado pero bloqueado");
    }
    Validar(!estados.empty() || Lista(t, "nodos").empty(), "Falta el tablero de la campaña");
    nueva.SetEstadosNodos(estados);
    // Migracion: formato 1 (sin clave) no tiene City DF y arranca vacio.
    const int formato = t.contains("formato") ? Entero(t, "formato", 1, kFormatoGuardado) : 1;
    if (formato >= 2 && t.contains("defensa_ciudad")) {
      std::map<int, int> df;
      for (const auto& v : Lista(t, "defensa_ciudad")) {
        Validar(v.is_table(), "Se esperaba City DF");
        const int mision = Entero(*v.as_table(), "mision", 0, 999);
        Validar(!df.contains(mision), "City DF repetido");
        df[mision] = Entero(*v.as_table(), "pct", 0, 100);
      }
      nueva.SetDefensaCiudad(df);
    }
    if (t.contains("semilla_cartas")) {
      const auto s = t["semilla_cartas"].value_exact<int64_t>();
      Validar(s && *s >= 0, "Semilla de cartas inválida");
      nueva.SetSemillaCartas(uint64_t(*s));
    }
    if (t.contains("oferta_carta")) {
      std::vector<std::string> oferta;
      for (const auto& v : Lista(t, "oferta_carta")) {
        const auto id = v.value_exact<std::string>();
        Validar(id && oferta.size() < 9, "Oferta de carta inválida");
        if (falta(cat.BuscarCarta(*id), *id)) continue;
        oferta.push_back(*id);
      }
      nueva.SetOfertaCarta(std::move(oferta));
    }
    *out = std::move(nueva);
    if (err) *err = std::move(fuera);
    return true;
  } catch (const std::exception& e) {
    if (err) *err = e.what();
    return false;
  }
}

bool GuardarCampanaArchivo(const CampanaAR& c, const std::filesystem::path& ruta, std::string* err) {
  if (err) err->clear();
  auto tmp = ruta;
  tmp += ".tmp-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
  try {
    if (ruta.has_parent_path()) std::filesystem::create_directories(ruta.parent_path());
    const auto texto = SerializarCampana(c);
    std::ofstream f(tmp, std::ios::binary);
    Validar(f.good(), "No se puede crear el guardado temporal");
    f << texto;
    f.close();
    Validar(f.good(), "Escritura incompleta");
    std::error_code ec;
    Validar(dbz3::heroe::col_io::FlushArchivo(tmp, ec), "No se pudo volcar a disco: " + ec.message());
    // La anterior queda como copia. Si se va la luz entre los dos pasos, Cargar usa esa copia.
    if (std::filesystem::exists(ruta, ec)) std::filesystem::rename(ruta, Copia(ruta));
    if (!dbz3::heroe::col_io::ReemplazarAtomico(tmp, ruta, ec)) {
      const auto motivo = ec.message();
      if (!std::filesystem::exists(ruta, ec)) std::filesystem::rename(Copia(ruta), ruta, ec);
      Validar(false, "No se pudo publicar el guardado: " + motivo);
    }
    return true;
  } catch (const std::exception& e) {
    std::error_code ec;
    std::filesystem::remove(tmp, ec);
    if (err) *err = e.what();
    return false;
  }
}

bool CargarCampanaArchivo(const std::filesystem::path& ruta, const CatalogoAR& cat, CampanaAR* out,
                          std::string* err) {
  std::string motivo, motivo_copia;
  if (LeerCampana(ruta, cat, out, &motivo)) {
    if (!motivo.empty()) ConservarOriginal(ruta);
    if (err) *err = std::move(motivo);
    return true;
  }
  const bool copia = LeerCampana(Copia(ruta), cat, out, &motivo_copia);
  if (copia && !motivo_copia.empty()) ConservarOriginal(Copia(ruta));
  // Fuera el dañado: si no, el próximo guardado lo pasaría a .bak y pisaría la copia buena.
  Apartar(ruta);
  if (!copia) Apartar(Copia(ruta));
  if (err) *err = motivo + (copia ? " (recuperada la copia .bak) " : " (copia .bak: ") + motivo_copia + (copia ? "" : ")");
  return copia;
}
}  // namespace dbz3::another_road
