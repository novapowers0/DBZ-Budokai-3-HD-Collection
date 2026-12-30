// SPDX-License-Identifier: MIT
#include "datos.h"

#include <toml++/toml.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace dbz3::another_road {
namespace {
void Exigir(bool ok, const std::string& msg) {
  if (!ok) throw std::runtime_error(msg);
}

template <class T>
void Leer(const toml::table& t, const char* clave, T& dest) {
  const auto v = t[clave];
  auto valor = v.value<T>();
  if constexpr (std::is_integral_v<T> && !std::is_same_v<T, bool>) {
    if (!v.is_integer()) valor.reset();
  } else if constexpr (std::is_same_v<T, bool>) {
    if (!v.is_boolean()) valor.reset();
  } else if constexpr (std::is_floating_point_v<T>) {
    if (valor && !std::isfinite(*valor)) valor.reset();
  }
  if (!valor) throw std::runtime_error(std::string("Campo ausente o inválido: ") + clave);
  dest = *valor;
}

void Leer(const toml::table& t, const char* clave, std::vector<int>& ids) {
  const auto* a = t[clave].as_array();
  Exigir(a != nullptr, std::string("Falta lista ") + clave);
  for (const auto& v : *a) {
    auto id = v.value<int>();
    Exigir(v.is_integer() && id && *id >= 0, std::string("Índice inválido en ") + clave);
    ids.push_back(*id);
  }
}

void Leer(const toml::table& t, const char* clave, CategoriaCarta& tipo) {
  int valor;
  Leer(t, clave, valor);
  Exigir(valor >= 0 && valor <= 2, "Categoría de carta inválida");
  tipo = static_cast<CategoriaCarta>(valor);
}

template <class F>
void Filas(const toml::table& t, const char* clave, F fn, bool opcional = false) {
  if (opcional && !t.contains(clave)) return;
  const auto* a = t[clave].as_array();
  Exigir(a && (opcional || !a->empty()), std::string("Lista ausente o vacía: ") + clave);
  size_t i = 0;
  for (const auto& v : *a) {
    try {
      Exigir(v.is_table(), "Se esperaba una tabla");
      fn(*v.as_table());
    } catch (const std::exception& e) {
      throw std::runtime_error(std::string(clave) + "[" + std::to_string(i) + "]: " + e.what());
    }
    ++i;
  }
}

toml::table Archivo(const std::filesystem::path& ruta) {
  std::ifstream f(ruta, std::ios::binary);
  Exigir(f.good(), "No se puede abrir el archivo");
  auto t = toml::parse(f);
  int version;
  Leer(t, "version", version);
  Exigir(version == 1, "Versión incompatible");
  return t;
}

template <class T, class M>
const T* Buscar(const std::vector<T>& lista, M T::* clave, const M& valor) {
  for (const auto& item : lista)
    if (item.*clave == valor) return &item;
  return nullptr;
}

template <class T, class M>
void Unicos(const std::vector<T>& lista, M T::* clave, const std::string& campo) {
  std::set<M> vistos;
  for (const auto& v : lista) Exigir(vistos.insert(v.*clave).second, "Valor duplicado en " + campo);
}

void Posicion(float x, float z) {
  Exigir(std::abs(x) <= 1000 && std::abs(z) <= 1000, "Coordenadas fuera de rango");
}

void CargarCampana(const toml::table& raiz, CatalogoAR& cat) {
  Filas(raiz, "bioma", [&](const auto& t) {
    auto& b = cat.biomas.emplace_back();
    Leer(t, "id", b.id);
    Leer(t, "region", b.region);
    Leer(t, "nombre_es", b.nombre_es);
    Leer(t, "nombre_en", b.nombre_en);
    Leer(t, "escenario_b3", b.escenario_b3);
    Leer(t, "min_x", b.min_x);
    Leer(t, "min_z", b.min_z);
    Leer(t, "max_x", b.max_x);
    Leer(t, "max_z", b.max_z);
    Exigir(b.id >= 0 && b.id <= 6 && b.max_x - b.min_x > 176 && b.max_z - b.min_z > 176,
           "Bioma o límites incorrectos");
  });
  Filas(raiz, "capitulo", [&](const auto& t) {
    auto& c = cat.capitulos.emplace_back();
    Leer(t, "capitulo", c.capitulo);
    Leer(t, "nombre_es", c.nombre_es);
    Leer(t, "nombre_en", c.nombre_en);
    Leer(t, "desc_es", c.desc_es);
    Leer(t, "desc_en", c.desc_en);
    Leer(t, "bioma_tema", c.bioma_tema);
    Exigir(c.capitulo >= 1 && c.capitulo <= 7 && cat.BuscarBioma(c.bioma_tema), "Capítulo o bioma inválido");
    Filas(t, "nodo", [&](const auto& fila) {
      auto& n = c.nodos.emplace_back();
      Leer(fila, "id", n.id);
      Leer(fila, "columna", n.columna);
      Leer(fila, "fila", n.fila);
      Leer(fila, "banderas", n.banderas);
      Leer(fila, "mision_id", n.mision_id);
      Leer(fila, "interludio_id", n.interludio_id);
      Leer(fila, "titulo_es", n.titulo_es);
      Leer(fila, "titulo_en", n.titulo_en);
      Leer(fila, "dialogo_inicio", n.dialogo_inicio);
      Leer(fila, "dialogo_fin", n.dialogo_fin);
      Leer(fila, "siguientes", n.siguientes);
      Leer(fila, "siguientes_cond", n.siguientes_cond);
      Leer(fila, "es_jefe", n.es_jefe);
      Leer(fila, "es_final", n.es_final);
      Exigir((n.mision_id > 0) != (n.interludio_id >= 0), "Se esperaba misión o interludio");
    });
    Unicos(c.nodos, &DefNodoCapitulo::id, "nodo.id");
    for (const auto& n : c.nodos) {
      Exigir(n.id >= 0 && size_t(n.id) < c.nodos.size(), "ID de nodo fuera del capítulo");
      for (const auto* lista : {&n.siguientes, &n.siguientes_cond})
        for (int id : *lista) Exigir(size_t(id) < c.nodos.size(), "Sucesor inexistente");
    }
  });
  Unicos(cat.biomas, &DefBioma::id, "bioma.id");
  Unicos(cat.capitulos, &DefCapitulo::capitulo, "capitulo");
}

void CargarCartas(const toml::table& raiz, CatalogoAR& cat) {
  Filas(raiz, "carta", [&](const auto& t) {
    auto& c = cat.cartas.emplace_back();
    Leer(t, "id", c.id);
    Leer(t, "indice", c.indice);
    Leer(t, "nombre_es", c.nombre_es);
    Leer(t, "nombre_en", c.nombre_en);
    Leer(t, "desc_es", c.desc_es);
    Leer(t, "desc_en", c.desc_en);
    Leer(t, "categoria", c.categoria);
    Leer(t, "atributo", c.atributo);
    Leer(t, "puntos", c.puntos);
    Leer(t, "coste_codificado", c.coste_codificado);
    Leer(t, "precio_tienda", c.precio_tienda);
    Leer(t, "slots", c.slots);
    Leer(t, "nivel", c.nivel);
    Leer(t, "dirs_mask", c.dirs_mask);
    Leer(t, "hp_antes_tope", c.hp_antes_tope);
    Leer(t, "ataque_especial_pct", c.ataque_especial_pct);
    Leer(t, "puntos_vecinos", c.puntos_vecinos);
    Exigir(c.indice >= 0 && c.indice < 110 && c.id == "C" + std::to_string(1000 + c.indice).substr(1),
           "ID e índice de carta incompatibles");
    Exigir(c.atributo >= 0 && c.atributo <= (c.categoria == CategoriaCarta::Atributo ? 8 : 9) &&
               c.puntos >= 0 && c.puntos <= 15 && c.slots == 1 && c.precio_tienda >= 0,
           "Carta inválida");
  });
  Unicos(cat.cartas, &DefCarta::id, "carta.id");
}

void CargarPersonajes(const toml::table& raiz, CatalogoAR& cat) {
  Filas(raiz, "perfil_ia", [&](const auto& t) {
    auto& p = cat.perfiles_ia.emplace_back();
    Leer(t, "id", p.id);
    Leer(t, "peso_ciudad", p.peso_ciudad);
    Leer(t, "peso_caza", p.peso_caza);
    Leer(t, "peso_cura", p.peso_cura);
    Leer(t, "umbral_retirada_pct", p.umbral_retirada_pct);
    Leer(t, "prioriza_ciudad", p.prioriza_ciudad);
    Leer(t, "busca_bolas", p.busca_bolas);
    Exigir(p.id >= 0 && p.id < 84 && p.peso_ciudad >= 0 && p.peso_caza >= 0 && p.peso_cura >= 0 &&
               p.umbral_retirada_pct >= 0 && p.umbral_retirada_pct <= 100,
           "Perfil inválido");
  });
  Filas(raiz, "personaje", [&](const auto& t) {
    auto& p = cat.personajes.emplace_back();
    Leer(t, "id", p.id);
    Leer(t, "clave", p.clave);
    Leer(t, "nombre_es", p.nombre_es);
    Leer(t, "nombre_en", p.nombre_en);
    Leer(t, "ia_defecto", p.ia_defecto);
    Exigir(!p.clave.empty() && cat.BuscarPerfilIA(p.ia_defecto), "Clave o IA por defecto inválida");
    Filas(t, "forma", [&](const auto& fila) {
      auto& a = p.formas.emplace_back();
      Leer(fila, "forma", a.forma);
      Leer(fila, "con_hp_base", a.con_hp_base);
      Leer(fila, "vuelo", a.vuelo);
      Leer(fila, "dash", a.dash);
      Leer(fila, "recarga_vuelo", a.recarga_vuelo);
      Leer(fila, "recarga_reposo", a.recarga_reposo);
      Leer(fila, "hp_base", a.hp_base);
      Leer(fila, "ataque_auto", a.ataque_auto);
      Leer(fila, "defensa_auto", a.defensa_auto);
      Exigir(a.forma >= 0 && a.forma <= 5 &&
                 (!a.con_hp_base || (a.hp_base > 0 && a.vuelo > 0 && a.dash > 0 && a.recarga_vuelo > 0 &&
                                     a.recarga_reposo > 0)),
             "Forma sin parámetros de vuelo o HP");
    });
    Unicos(p.formas, &DefForma::forma, "forma");
  });
  Unicos(cat.personajes, &DefPersonaje::id, "personaje.id");
  Unicos(cat.personajes, &DefPersonaje::clave, "personaje.clave");
  Unicos(cat.perfiles_ia, &DefPerfilIA::id, "perfil_ia.id");
}

void CargarMisiones(const toml::table& raiz, CatalogoAR& cat) {
  Filas(raiz, "mision", [&](const auto& t) {
    auto& m = cat.misiones.emplace_back();
    Leer(t, "id", m.id);
    Leer(t, "capitulo", m.capitulo);
    Leer(t, "rama", m.rama);
    Leer(t, "bioma", m.bioma);
    Leer(t, "escenario_b3", m.escenario_b3);
    Leer(t, "cielo_oscuro", m.cielo_oscuro);
    Leer(t, "modo_fld", m.modo_fld);
    Leer(t, "duelo_directo", m.duelo_directo);
    Leer(t, "plazas_equipo", m.plazas_equipo);
    Leer(t, "tiempo_s", m.tiempo_s);
    if (t.contains("reloj_pierde")) Leer(t, "reloj_pierde", m.reloj_pierde);
    if (t.contains("nivel_batalla")) Leer(t, "nivel_batalla", m.nivel_batalla);
    Exigir(m.nivel_batalla >= 0 && m.nivel_batalla <= 4, "nivel_batalla fuera de 0..4");
    if (t.contains("medidor_buu")) Leer(t, "medidor_buu", m.medidor_buu);
    Leer(t, "intro_ticks", m.intro_ticks);
    Leer(t, "titulo_es", m.titulo_es);
    Leer(t, "titulo_en", m.titulo_en);
    Leer(t, "resumen_es", m.resumen_es);
    Leer(t, "resumen_en", m.resumen_en);
    Leer(t, "objetivo_clave", m.objetivo_clave);
    Leer(t, "objetivo_es", m.objetivo_es);
    Leer(t, "objetivo_en", m.objetivo_en);
    Leer(t, "siguiente_nodo_normal", m.siguiente_nodo_normal);
    Leer(t, "interludio_fin", m.interludio_fin);
    const auto* cap = cat.BuscarCapitulo(m.capitulo);
    Exigir(m.id >= 1 && m.id <= 38 && cap && cat.BuscarBioma(m.bioma) && m.plazas_equipo >= 1 &&
               m.plazas_equipo <= 3 && m.tiempo_s >= 0 && !m.objetivo_clave.empty(),
           "Cabecera de misión inválida");
    Filas(
        t, "ciudad",
        [&](const auto& fila) {
          auto& c = m.ciudades.emplace_back();
          Leer(fila, "plaza", c.plaza);
          Leer(fila, "id_ciudad", c.id_ciudad);
          Leer(fila, "nombre_es", c.nombre_es);
          Leer(fila, "nombre_en", c.nombre_en);
          Leer(fila, "x", c.x);
          Leer(fila, "z", c.z);
          Leer(fila, "altura", c.altura);
          Leer(fila, "hp", c.hp);
          Leer(fila, "hp_max", c.hp_max);
          Leer(fila, "param_fld", c.param_fld);
          Leer(fila, "radio", c.radio);
          Posicion(c.x, c.z);
          Exigir(c.plaza >= 0 && c.plaza < 5 && c.hp >= 0 && c.hp <= c.hp_max && c.hp_max > 0 && c.radio > 0,
                 "Ciudad inválida");
        },
        true);
    Unicos(m.ciudades, &DefCiudad::plaza, "ciudad.plaza");
    auto unidad = [&](const toml::table& fila, bool aliado) {
      auto& u = (aliado ? m.aliados : m.enemigos).emplace_back();
      Leer(fila, "plaza", u.plaza);
      Leer(fila, "clave", u.clave);
      Leer(fila, "forma", u.forma);
      Leer(fila, "grupo", u.grupo);
      Leer(fila, "principal", u.principal);
      Leer(fila, "participa_duelo_inicial", u.participa_duelo_inicial);
      Leer(fila, "reservas", u.reservas);
      Leer(fila, "hp", u.hp);
      Leer(fila, "hp_max", u.hp_max);
      Leer(fila, "ataque_auto", u.ataque_auto);
      Leer(fila, "defensa_auto", u.defensa_auto);
      Leer(fila, "potencia_ciudad", u.potencia_ciudad);
      Leer(fila, "ia", u.ia);
      Leer(fila, "parametro_duelo", u.parametro_duelo);
      if (fila.contains("nivel_carta_aleatoria"))
        Leer(fila, "nivel_carta_aleatoria", u.nivel_carta_aleatoria);
      if (fila.contains("cartas_premio")) {
        const auto* niveles = fila["cartas_premio"].as_array();
        Exigir(niveles && !aliado && niveles->size() <= 9, "cartas_premio inválido: " + u.clave);
        for (const auto& v : *niveles) {
          const auto nivel = v.value_exact<int64_t>();
          Exigir(nivel && *nivel >= 0 && *nivel <= 10, "cartas_premio fuera de 0..10: " + u.clave);
          u.cartas_premio.push_back(int(*nivel));
        }
      }
      Leer(fila, "x", u.x);
      Leer(fila, "z", u.z);
      Posicion(u.x, u.z);
      const auto* p = cat.BuscarPersonaje(u.clave);
      auto* forma = p ? Buscar(p->formas, &DefForma::forma, u.forma) : nullptr;
      Exigir(forma && forma->con_hp_base && cat.BuscarPerfilIA(u.ia),
             "Personaje, forma o IA desconocidos: " + u.clave);
      Exigir(u.plaza >= 0 && u.plaza <= 36 && (u.plaza < 3) == aliado &&
                 u.grupo == (aliado         ? "aliado"
                             : u.plaza < 20 ? "inicial"
                                            : "reserva"),
             "Grupo o plaza inválidos");
      // FLD005 declara 3000/2000. Se conserva la ficha y se limita al instanciar.
      Exigir(u.reservas >= 0 && u.reservas <= 5 && u.hp_max > 0 && u.hp > 0 && u.potencia_ciudad >= 0,
             "HP, potencia o reservas inválidos");
    };
    Filas(t, "aliado", [&](const auto& fila) { unidad(fila, true); });
    Filas(t, "enemigo", [&](const auto& fila) { unidad(fila, false); });
    Unicos(m.aliados, &DefUnidadMision::plaza, "aliado.plaza");
    Unicos(m.enemigos, &DefUnidadMision::plaza, "enemigo.plaza");
    Exigir((m.duelo_directo || int(m.aliados.size()) >= m.plazas_equipo) &&
               std::any_of(m.enemigos.begin(), m.enemigos.end(),
                           [](const auto& e) { return e.grupo == "inicial"; }),
           "Faltan unidades iniciales");
    Filas(
        t, "oleada",
        [&](const auto& fila) {
          auto& o = m.oleadas.emplace_back();
          Leer(fila, "plaza", o.plaza);
          Leer(fila, "disparador", o.disparador);
          Leer(fila, "plaza_disparadora", o.plaza_disparadora);
          Exigir(o.plaza >= 20 && Buscar(m.enemigos, &DefUnidadMision::plaza, o.plaza) &&
                     (o.disparador == "sin_enemigos" ||
                      (o.disparador == "derrota_plaza" &&
                       Buscar(m.enemigos, &DefUnidadMision::plaza, o.plaza_disparadora))),
                 "Disparador inválido");
        },
        true);
    Unicos(m.oleadas, &DefOleada::plaza, "oleada.plaza");
    std::set<int> alcanzables;
    for (const auto& e : m.enemigos)
      if (e.grupo == "inicial") alcanzables.insert(e.plaza);
    for (size_t vuelta = 0; vuelta < m.oleadas.size(); ++vuelta) {
      auto antes = alcanzables.size();
      for (const auto& o : m.oleadas)
        if (o.disparador == "sin_enemigos" || alcanzables.contains(o.plaza_disparadora))
          alcanzables.insert(o.plaza);
      if (antes == alcanzables.size()) break;
    }
    for (const auto& o : m.oleadas)
      Exigir(alcanzables.contains(o.plaza), "Oleada inaccesible: " + std::to_string(o.plaza));
    Filas(
        t, "bola",
        [&](const auto& fila) {
          auto& b = m.bolas.emplace_back();
          Leer(fila, "estrella", b.estrella);
          Leer(fila, "portador_plaza", b.portador_plaza);
          Leer(fila, "x", b.x);
          Leer(fila, "z", b.z);
          Posicion(b.x, b.z);
          Exigir(
              b.estrella >= 1 && b.estrella <= 7 &&
                  (b.portador_plaza == -1 || Buscar(m.aliados, &DefUnidadMision::plaza, b.portador_plaza) ||
                   (b.portador_plaza < 20 && Buscar(m.enemigos, &DefUnidadMision::plaza, b.portador_plaza))),
              "Bola o portador inválido");
        },
        true);
    Unicos(m.bolas, &DefBolaMision::estrella, "bola.estrella");
    if (m.objetivo_clave.starts_with("bolas"))
      Exigir(m.objetivo_clave == "bolas" + std::to_string(m.bolas.size()) &&
                 (m.bolas.size() == 3 || m.bolas.size() == 5 || m.bolas.size() == 7),
             "Objetivo de bolas incoherente");
    Filas(
        t, "rama_cond",
        [&](const auto& fila) {
          auto& r = m.ramas_cond.emplace_back();
          Leer(fila, "tipo", r.tipo);
          Leer(fila, "valor", r.valor);
          Leer(fila, "param", r.param);
          Leer(fila, "nodo_destino", r.nodo_destino);
          Leer(fila, "interludio_destino", r.interludio_destino);
          Exigir((r.tipo == "tiempo_ge" || r.tipo == "bolas_aliadas_le" ||
                  (r.tipo == "ciudad_pct_le" &&
                   (r.param == -1 || Buscar(m.ciudades, &DefCiudad::plaza, r.param)))) &&
                     Buscar(cap->nodos, &DefNodoCapitulo::id, r.nodo_destino),
                 "Condición o destino inválido");
        },
        true);
    Filas(
        t, "reto",
        [&](const auto& fila) {
          auto& r = m.retos.emplace_back();
          Leer(fila, "reto", r.reto);
          Leer(fila, "clase", r.clase);
          Leer(fila, "tiempo_s", r.tiempo_s);
          Leer(fila, "parametro", r.parametro);
          if (fila.contains("objetivo")) {
            Leer(fila, "objetivo", r.objetivo);
            const bool porcentaje = r.objetivo == "salud" || r.objetivo == "ciudad" || r.objetivo == "guardia";
            Exigir(r.parametro > 0 && ((porcentaje && r.parametro <= 100) || r.objetivo == "tiempo" ||
                    (r.objetivo == "vivas" && size_t(r.parametro) <= m.ciudades.size())),
                    "Objetivo de reto inválido");
          }
          Leer(fila, "cantidad", r.cantidad);
          Leer(fila, "carta_id", r.carta_id);
          Leer(fila, "desc_es", r.desc_es);
          Leer(fila, "desc_en", r.desc_en);
          Exigir(
              (r.clase == "moneda" && r.cantidad >= 0) || (r.clase == "carta" && cat.BuscarCarta(r.carta_id)),
              "Premio inválido");
        },
        true);
    Unicos(m.retos, &DefReto::reto, "reto");
  });
  Unicos(cat.misiones, &DefMision::id, "mision.id");
}

void CargarDialogos(const toml::table& raiz, CatalogoAR& cat, bool es) {
  std::set<std::string> ids;
  Filas(raiz, "escena", [&](const auto& t) {
    std::string id;
    Leer(t, "id", id);
    Exigir(!id.empty() && ids.insert(id).second, "Escena vacía o repetida: " + id);
    auto it =
        std::find_if(cat.dialogos.begin(), cat.dialogos.end(), [&](const auto& d) { return d.id == id; });
    Exigir(es || it != cat.dialogos.end(), "Escena sin español: " + id);
    auto& d = es ? cat.dialogos.emplace_back() : *it;
    d.id = id;
    std::string voz;
    if (t.contains("voz_aliada")) Leer(t, "voz_aliada", voz);
    Exigir(es || voz == d.voz_aliada, "Distinta voz aliada en " + id);
    d.voz_aliada = voz;
    size_t i = 0;
    Filas(t, "linea", [&](const auto& linea) {
      Exigir(es || i < d.lineas.size(), "Sobran líneas en " + id);
      auto& l = es ? d.lineas.emplace_back() : d.lineas[i];
      std::string hablante;
      Leer(linea, "hablante", hablante);
      Exigir(es || hablante == l.hablante, "Hablantes distintos en " + id);
      l.hablante = hablante;
      if (linea.contains("expresion") && (es || l.expresion.empty())) Leer(linea, "expresion", l.expresion);
      Leer(linea, "nombre", es ? l.nombre_es : l.nombre_en);
      Leer(linea, "texto", es ? l.texto_es : l.texto_en);
      ++i;
    });
    Exigir(i == d.lineas.size(), "Faltan líneas en " + id);
    Exigir(voz.empty() || (voz != "nar" && std::any_of(d.lineas.begin(), d.lineas.end(),
               [&](const auto& l) { return l.hablante == voz; })),
           "La voz aliada no interviene en " + id);
  });
  Exigir(ids.size() == cat.dialogos.size(), "Faltan escenas en inglés");
}
}  // namespace

const DefPersonaje* CatalogoAR::BuscarPersonaje(const std::string& v) const {
  return Buscar(personajes, &DefPersonaje::clave, v);
}
const DefCarta* CatalogoAR::BuscarCarta(const std::string& v) const {
  return Buscar(cartas, &DefCarta::id, v);
}
const DefPerfilIA* CatalogoAR::BuscarPerfilIA(int v) const {
  return Buscar(perfiles_ia, &DefPerfilIA::id, v);
}
const DefBioma* CatalogoAR::BuscarBioma(int v) const {
  return Buscar(biomas, &DefBioma::id, v);
}
const DefMision* CatalogoAR::BuscarMision(int v) const {
  return Buscar(misiones, &DefMision::id, v);
}
const DefCapitulo* CatalogoAR::BuscarCapitulo(int v) const {
  return Buscar(capitulos, &DefCapitulo::capitulo, v);
}
const EscenaDialogo* CatalogoAR::BuscarDialogo(const std::string& v) const {
  return Buscar(dialogos, &EscenaDialogo::id, v);
}

bool CargarCatalogo(const std::filesystem::path& dir, CatalogoAR* out, std::string* err) {
  if (err) err->clear();
  const char* nombre = "campana.toml";
  try {
    Exigir(out != nullptr, "Destino nulo");
    CatalogoAR cat;
    CargarCampana(Archivo(dir / nombre), cat);
    nombre = "cartas.toml";
    CargarCartas(Archivo(dir / nombre), cat);
    nombre = "personajes.toml";
    CargarPersonajes(Archivo(dir / nombre), cat);
    nombre = "misiones.toml";
    CargarMisiones(Archivo(dir / nombre), cat);
    nombre = "dialogos_es.toml";
    CargarDialogos(Archivo(dir / nombre), cat, true);
    nombre = "dialogos_en.toml";
    CargarDialogos(Archivo(dir / nombre), cat, false);
    nombre = "campana.toml";
    std::set<int> refs;
    size_t nodos = 0;
    for (const auto& cap : cat.capitulos) {
      for (const auto& n : cap.nodos) {
        ++nodos;
        if (n.mision_id > 0) {
          auto* m = cat.BuscarMision(n.mision_id);
          Exigir(m && m->capitulo == cap.capitulo && refs.insert(m->id).second,
                 "Misión inválida o duplicada: " + std::to_string(n.mision_id));
          for (const auto& rama : m->ramas_cond)
            Exigir(std::find(n.siguientes_cond.begin(), n.siguientes_cond.end(), rama.nodo_destino) !=
                       n.siguientes_cond.end(),
                   "Rama sin arista en misión " + std::to_string(m->id));
        }
        for (const auto* id : {&n.dialogo_inicio, &n.dialogo_fin})
          Exigir(id->empty() || cat.BuscarDialogo(*id), "Escena desconocida: " + *id);
      }
    }
    nombre = "catálogo";
    Exigir(
        cat.capitulos.size() == 7 && cat.biomas.size() == 7 && nodos == 59 && refs.size() == 38 &&
            cat.cartas.size() == 110 && cat.personajes.size() == 24 && cat.perfiles_ia.size() == 84,
        "Se esperaban 7 capítulos, 7 biomas, 59 nodos, 38 misiones, 110 cartas, 24 personajes y 84 perfiles");
    *out = std::move(cat);
    return true;
  } catch (const std::exception& e) {
    if (err) *err = std::string(nombre) + ": " + e.what();
    return false;
  }
}
}  // namespace dbz3::another_road
