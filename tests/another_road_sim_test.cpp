// SPDX-License-Identifier: MIT
#include "another_road/guardado.h"
#include "another_road/sim.h"
#include "another_road/tactica.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <stdexcept>

#include <toml++/toml.hpp>
#include <string>

namespace {
using namespace dbz3::another_road;

void Comprobar(bool ok, const std::string& msg) {
  if (!ok) throw std::runtime_error(msg);
}

#define PRUEBA(expr) Comprobar(bool(expr), std::string("Línea ") + std::to_string(__LINE__) + ": " #expr)

render::MapaVista Vista(const SimMapa& sim) {
  render::MapaVista v;
  sim.ExportarVista(true, 0, 0, &v);
  return v;
}

void Roundtrip(const CatalogoAR& cat, const CampanaAR& c) {
  CampanaAR copia;
  std::string error;
  auto texto = SerializarCampana(c);
  if (!DeserializarCampana(texto, cat, &copia, &error)) throw std::runtime_error(error);
  PRUEBA(SerializarCampana(copia) == texto);
  PRUEBA(!DeserializarCampana("version = 1", cat, &copia, &error));
  PRUEBA(!error.empty() && SerializarCampana(copia) == texto);
  PRUEBA(!DeserializarCampana("invalido = [", cat, &copia, &error));
}

void ProbarReservas(CatalogoAR cat, const CampanaAR& c) {
  int activadas = 0;
  for (auto& m : cat.misiones) {
    if (m.oleadas.empty()) continue;
    // Aislar el grafo de altas. Evitar que el objetivo o el reloj cierren el mapa antes del último lote.
    m.objetivo_clave = "todos";
    m.medidor_buu = -1;
    m.tiempo_s = 0;
    m.ciudades.clear();
    m.bolas.clear();
    m.plazas_equipo = 1;
    int iniciales = int(std::count_if(m.enemigos.begin(), m.enemigos.end(),
                                      [](const auto& e) { return e.grupo == "inicial"; }));
    SimMapa s;
    PRUEBA(s.Iniciar(cat, c, m.id, {}, 52));
    for (int i = 0; i < 108000 && !s.Terminada(); ++i) {
      auto d = s.SolicitudActual();
      if (d.pendiente)
        s.AplicarResultadoDuelo(true, false, false, d.hp_j, 0);
      else
        s.Paso(s.SugerirEntradaBot());
    }
    int reservas = s.Resumen().enemigos_derrotados - iniciales;
    Comprobar(s.Resumen().victoria && reservas == int(m.oleadas.size()),
              "Reservas sin activar en misión " + std::to_string(m.id));
    activadas += reservas;
  }
  PRUEBA(activadas == 88);
}

void ProbarSeleccion(const CatalogoAR& cat) {
  int fichas = 0;
  for (const auto& p : cat.personajes)
    for (const auto& f : p.formas) {
      auto ficha = FichaDe(cat, p.clave, f.forma);
      if (!f.con_hp_base) {
        PRUEBA(ficha.grados.empty());
        continue;
      }
      ++fichas;
      PRUEBA(ficha.grados.size() == 2 && ficha.grados.find_first_not_of("CBASZ") == std::string_view::npos);
      PRUEBA(ficha.primero != Rasgo::Ninguno);
    }
  PRUEBA(fichas == 54);
  PRUEBA(FichaDe(cat, "trf", 0).grados == "AB" && FichaDe(cat, "trf", 1).grados == "AA");
  PRUEBA(FichaDe(cat, "trf", 0).segundo == Rasgo::ProtegerCiudades);
  PRUEBA(FichaDe(cat, "ghm", 0).grados == "BB" && FichaDe(cat, "ghm", 0).primero == Rasgo::ProtegerAliados);
  PRUEBA(FichaDe(cat, "gok", 3).grados == "AA" && FichaDe(cat, "gok", 3).primero == Rasgo::Cercano);
  PRUEBA(FichaDe(cat, "gtx", 2).grados == "SS" && FichaDe(cat, "gtx", 2).segundo == Rasgo::ProtegerAliados);
  PRUEBA(FichaDe(cat, "gok", 5).grados == "ZZ" && FichaDe(cat, "kll", 0).grados == "CB");
  PRUEBA(FichaDe(cat, "vgt", 0).segundo == Rasgo::Ninguno && FichaDe(cat, "18g", 0).primero == Rasgo::Libre);
  PRUEBA(FichaDe(cat, "xxx", 0).grados.empty() && FichaDe(cat, "gok", -1).grados.empty());
  CampanaAR c;
  c.IniciarNueva(cat);
  c.SetEquipo({"trf", "gok", "ghm"});
  auto anterior = SerializarCampana(c);
  PRUEBA(anterior.find("ordenes_iniciales") == std::string::npos);
  const auto& m = *cat.BuscarMision(7);
  ComparacionAR v;
  PRUEBA(!v.Abrir(cat, c, *cat.BuscarMision(1), 1, "gok"));
  PRUEBA(!v.Abrir(cat, c, *cat.BuscarMision(9), 0, "trf"));
  PRUEBA(!v.Abrir(cat, c, m, 1, "brl"));
  PRUEBA(v.Abrir(cat, c, m, 1, "ghm"));
  v.orden = OrdenCampo::DefenderCiudad;
  PRUEBA(v.SiguienteForma(cat, c, m, 1) == -1);
  v.forma = 3;
  PRUEBA(!v.Aplicar(cat, c, m, 1) && SerializarCampana(c) == anterior);
  v.forma = 0;
  PRUEBA(v.Aplicar(cat, c, m, 1));
  PRUEBA(c.Equipo()[1] == "ghm" && c.Equipo()[2] == "gok");
  PRUEBA(c.FormaElegida("ghm") == -1 && c.OrdenInicial("gok") == OrdenCampo::Atacar);
  PRUEBA(v.Abrir(cat, c, m, 0, "trf"));
  v.orden = OrdenCampo::Seguir;
  PRUEBA(v.Aplicar(cat, c, m, 0) && c.OrdenInicial("trf") == OrdenCampo::Atacar);
  c.SetOrdenInicial("gok", OrdenCampo::Seguir);
  c.RegistrarDefensaCiudad(7, 86);
  Roundtrip(cat, c);
  std::string error;
  CampanaAR leida;
  auto texto = SerializarCampana(c);
  PRUEBA(DeserializarCampana(texto, cat, &leida, &error));
  PRUEBA(leida.DefensaCiudad().at(7) == 86 && leida.OrdenInicial("ghm") == OrdenCampo::DefenderCiudad);
  for (const auto* dato : {"ordenes_iniciales = { gok = 5 }", "ordenes_iniciales = { gok = -1 }",
                            "ordenes_iniciales = { gok = true }", "ordenes_iniciales = 3"}) {
    PRUEBA(!DeserializarCampana(std::string(dato) + "\n" + anterior, cat, &leida, &error));
    PRUEBA(error.starts_with("Orden inicial") || error.starts_with("Se esperaba una tabla"));
    PRUEBA(SerializarCampana(leida) == texto);
  }
  PRUEBA(DeserializarCampana(anterior, cat, &leida, &error) && leida.OrdenesIniciales().empty());
  PRUEBA(DeserializarCampana(texto, cat, &leida, &error));
  SimMapa s;
  const auto& eq = leida.Equipo();
  PRUEBA(s.Iniciar(cat, leida, 7, {eq.begin(), eq.end()}, 503));
  const auto u = Vista(s).unidades;
  PRUEBA(u[1].clave == "ghm" && u[1].orden == OrdenCampo::DefenderCiudad && u[2].orden == OrdenCampo::Seguir);
  PRUEBA(s.Iniciar(cat, leida, 7, {}, 503) && Vista(s).unidades[1].orden == OrdenCampo::Atacar);
  auto m1 = *cat.BuscarMision(1);
  leida.RegistrarInterludioVisto(cat, 1, 0);
  PRUEBA(leida.NodoDisponible(m1.capitulo, m1.rama));
  leida.RegistrarResultadoMision(cat, m1.capitulo, m1.rama, RangoAR::A, 0, {}, {});
  PRUEBA(v.Abrir(cat, leida, m, 0, "trf"));
  v.forma = v.SiguienteForma(cat, leida, m, 0);
  PRUEBA(v.forma == 1 && v.Aplicar(cat, leida, m, 0));
  Roundtrip(cat, leida);
  PRUEBA(s.Iniciar(cat, leida, 7, {eq.begin(), eq.end()}, 503) && s.FormaPiloto() == 1);
  leida.IniciarNueva(cat);
  PRUEBA(leida.OrdenesIniciales().empty());
  std::cout << "Táctica: 54 formas, intercambio, bloqueos, orden por clave y guardado correctos\n";
}

void Reales(const std::filesystem::path& dir) {
  CatalogoAR cat;
  std::string error;
  if (!CargarCatalogo(dir, &cat, &error)) throw std::runtime_error(error);
  PRUEBA(cat.capitulos.size() == 7 && cat.misiones.size() == 38 && cat.biomas.size() == 7);
  PRUEBA(cat.personajes.size() == 24 && cat.perfiles_ia.size() == 84 && cat.cartas.size() == 110);
  ProbarSeleccion(cat);
  int nodos = 0, oleadas = 0, directos = 0, ganadas = 0;
  CampanaAR c;
  c.IniciarNueva(cat);
  for (const auto& cap : cat.capitulos) nodos += int(cap.nodos.size());
  PRUEBA(nodos == 59);
  CampanaAR progreso = c;
  int finales = 0, ramas = 0, jugadas = 0;
  for (const auto& cap : cat.capitulos) {
    // Repetir el recorrido permite que una arista apunte hacia un ID menor.
    for (size_t vuelta = 0; vuelta < cap.nodos.size(); ++vuelta) {
      for (const auto& n : cap.nodos) {
        if (!progreso.NodoDisponible(cap.capitulo, n.id) || progreso.NodoSuperado(cap.capitulo, n.id))
          continue;
        if (const char* salida = std::getenv("DBZ3_AR_MUESTRAS")) {
          if (n.mision_id == 18 || (cap.capitulo == 7 && n.es_final)) {
            const auto ruta = std::filesystem::path(salida) / (n.mision_id == 18 ? "m18.toml" : finales == 0 ? "final.toml" : "final2.toml");
            Comprobar(GuardarCampanaArchivo(progreso, ruta, &error), "Guardado " + ruta.string() + error);
          }
        }
        if (n.interludio_id >= 0) {
          progreso.RegistrarInterludioVisto(cat, cap.capitulo, n.id);
          if (cap.capitulo == 7 && n.es_final) ++finales;
        } else {
          const auto& m = *cat.BuscarMision(n.mision_id);
          ++jugadas;
          // Primera vuelta normal. Repetir solo las misiones con salida
          // condicional, usando entradas y resultados de duelo, sin abrir nodos a mano.
          for (int intento = 0; intento <= int(!m.ramas_cond.empty()); ++intento) {
            SimMapa sim;
            const auto& eq = progreso.Equipo();
            // La salida alternativa depende del azar: basta con que el robot la abra en alguna de 20 partidas.
            for (int vez = 0;; ++vez) {
            const uint64_t semilla = 0x41520000ULL + m.id + 100 * vez;
            PRUEBA(sim.Iniciar(cat, progreso, m.id, {eq.begin(), eq.end()}, semilla));
            if (m.id == 11 || m.id == 12) {
              // El doble enemigo y el aliado usan la misma clave con formas distintas.
              PRUEBA(sim.ClavePiloto() == "trf");
              PRUEBA(sim.FormaDeUnidad("trf") == -2);
              PRUEBA(sim.FormaDeUnidad("trf", true) == sim.FormaPiloto());
              PRUEBA(sim.FormaDeUnidad("dbr", true) == -1);
            }
            if (m.duelo_directo) {
              PRUEBA(sim.SolicitudActual().jugador_clave == m.aliados.front().clave);
              PRUEBA(sim.SolicitudActual().rival_clave == m.enemigos.front().clave);
            }
            // M05 y M38 permiten dano urbano. M15 defiende las aldeas y
            // empata con tres bolas. M16 caza rivales en lugar de buscar la ultima bola.
            int espera = 0;
            if (intento) {
              if (m.id == 5) espera = 1500;
              if (m.id == 38) espera = 3600;  // plantilla fija (SB2): los aliados defienden mas, hay que dejar caer los pueblos mas tiempo
              if (m.id == 1 || m.id == 6 || m.id == 14) espera = m.tiempo_s * 60 + 600;
            }
            for (int t = 0; t < 108000 && !sim.Terminada(); ++t) {
              const auto d = sim.SolicitudActual();
              const bool agrupar = intento && m.id == 15;
              const bool esperar = t < espera || (agrupar && t >= 60);
              // Un empate despide al rival. M1 y M6 pelean y solo empatan con su objetivo. M14 gana hasta dos bolas y M15 hasta tres.
              const bool pelear = m.id == 1 || m.id == 6 || m.id == 15;
              const bool empatar = esperar && (m.id == 15   ? sim.Resumen().bolas_aliadas >= 3
                                               : pelear     ? d.rival_clave == m.objetivo_clave
                                               : m.id == 14 ? sim.Resumen().bolas_aliadas >= 2
                                                            : true);
              if (d.pendiente) {
                sim.AplicarResultadoDuelo(!empatar, empatar, false, d.hp_j, empatar ? d.hp_r : 0);
              } else {
                auto in = esperar && !pelear ? EntradaMapa{} : sim.SugerirEntradaBot(!agrupar && !(intento && m.id == 16));
                if (agrupar) {
                  in.aplicar_orden = t % 120 == 0;
                  in.orden = render::OrdenAliadoVista::DefenderCiudad;
                }
                sim.Paso(in);
              }
            }
            const auto& abiertos = sim.Resumen().nodos_rama_abiertos;
            const bool abre = std::all_of(m.ramas_cond.begin(), m.ramas_cond.end(), [&](const auto& rama) {
              return std::find(abiertos.begin(), abiertos.end(), rama.nodo_destino) != abiertos.end();
            });
            if (intento) std::cout << "M" << m.id << " partida " << vez << " abre=" << abre << " victoria=" << sim.Resumen().victoria << "\n";
            if (!intento || vez == 19 || (abre && sim.Resumen().victoria)) break;
            }
            const auto& r = sim.Resumen();
            Comprobar(r.victoria, "Sin victoria M" + std::to_string(m.id));
            progreso.RegistrarResultadoMision(cat, cap.capitulo, n.id, r.rango, r.premio_zeni,
                                              r.cartas_ganadas, r.nodos_rama_abiertos);
            for (const auto& rama : m.ramas_cond) {
              const auto& destinos = r.nodos_rama_abiertos;
              const bool abierta = std::find(destinos.begin(), destinos.end(), rama.nodo_destino) != destinos.end();
              Comprobar(abierta == bool(intento), "Condicion incorrecta M" + std::to_string(m.id) + " intento=" + std::to_string(intento) + " fin=" + r.motivo_fin + " t=" + std::to_string(r.tiempo_s) + " c=" + std::to_string(r.ciudad_pct[0]) + "," + std::to_string(r.ciudad_pct[1]) + "," + std::to_string(r.ciudad_pct[2]) + "," + std::to_string(r.ciudad_pct[3]) + " hp=" + std::to_string(r.hp_restante_pct));
              if (abierta) {
                PRUEBA(progreso.NodoDisponible(cap.capitulo, rama.nodo_destino));
                ++ramas;
                std::cout << "M" << m.id << " " << rama.tipo << " -> " << rama.nodo_destino << '\n';
              }
            }
          }
        }
      }
    }
    for (const auto& n : cap.nodos)
      Comprobar(progreso.NodoSuperado(cap.capitulo, n.id),
                "Nodo inaccesible " + std::to_string(cap.capitulo) + "/" + std::to_string(n.id));
  }
  PRUEBA(progreso.CapituloMax() == 7 && progreso.PorcentajeCompletado(cat) == 100);
  PRUEBA(finales == 2 && jugadas == 38 && ramas == 7);
  std::cout << "7 capitulos, 59 nodos, 7 condiciones, 2 finales, 100%\n";
  Roundtrip(cat, progreso);
  for (const auto& carta : cat.cartas) c.AgregarCarta(carta.id, 2);
  PRUEBA(c.EquiparCarta(cat, "trf", 4, "C000"));
  Roundtrip(cat, c);
  for (const auto& m : cat.misiones) {
    oleadas += int(m.oleadas.size());
    directos += m.duelo_directo;
    SimMapa a, b;
    for (auto* s : {&a, &b}) {
      Comprobar(s->Iniciar(cat, c, m.id, {}, 20261214), "Inicio misión " + std::to_string(m.id));
      PRUEBA(s->EsDueloDirecto() == m.duelo_directo);
      PRUEBA(s->SolicitudActual().pendiente == m.duelo_directo);
    }
    for (int i = 0; i < 108000 && !a.Terminada(); ++i) {
      if (i % 120 == 0) PRUEBA(a.Huella() == b.Huella());
      for (auto* s : {&a, &b}) {
        auto solicitud = s->SolicitudActual();
        if (solicitud.pendiente) {
          PRUEBA(solicitud.hp_j > 0 && solicitud.hp_r > 0);
          s->AplicarResultadoDuelo(true, false, false, solicitud.hp_j, 0);
        } else
          s->Paso(s->SugerirEntradaBot());
      }
    }
    Comprobar(a.Terminada(), "Misión bloqueada " + std::to_string(m.id) + " enemigos " +
                                 std::to_string(Vista(a).enemigos_vivos) + " bolas " +
                                 std::to_string(Vista(a).bolas_recogidas));
    PRUEBA(!a.SolicitudActual().pendiente && a.Huella() == b.Huella());
    const auto& r = a.Resumen();
    PRUEBA(r.ticks == a.Ticks() && !r.motivo_fin.empty());
    if (r.victoria) {
      ++ganadas;
      PRUEBA(r.rango >= RangoAR::D && r.rango <= RangoAR::Z);
      if (m.objetivo_clave == "todos") PRUEBA(Vista(a).enemigos_vivos == 0);
      if (m.objetivo_clave.starts_with("bolas"))
        PRUEBA(r.bolas_aliadas >= m.objetivo_clave.back() - '0' || !r.nodos_rama_abiertos.empty());
      if (m.duelo_directo) PRUEBA(r.enemigos_derrotados == 1 && r.ticks < 300);
    } else
      std::cout << "Derrota " << m.id << " (" << r.motivo_fin << ")\n";
  }
  PRUEBA(oleadas == 88 && directos == 14);
  PRUEBA(ganadas == 38);
  ProbarReservas(cat, c);
  std::cout << "38/38 cierres deterministas, " << ganadas << " victorias, " << oleadas
            << " reservas verificadas\n";
}

CatalogoAR Micro() {
  CatalogoAR cat;
  auto& b = cat.biomas.emplace_back();
  b.min_x = -4000;
  b.max_x = 4000;
  b.min_z = -2000;
  b.max_z = 2000;
  auto& perfil = cat.perfiles_ia.emplace_back();
  perfil.peso_caza = 0;
  perfil.peso_ciudad = 100;
  for (auto clave : {"trf", "gok", "vgt", "dbr"}) {
    auto& p = cat.personajes.emplace_back();
    p.clave = p.nombre_es = p.nombre_en = clave;
    if (std::string(clave) == "trf") p.id = 3;  // mascara inicial SB2 0x007C: ranuras 3,4,6 abiertas; 0 y 1 con candado
    p.formas.emplace_back();
  }
  auto carta = [&](const char* id, int categoria, int puntos, uint8_t dirs) {
    auto& c = cat.cartas.emplace_back();
    c.id = id;
    c.nivel = 1;
    c.categoria = static_cast<CategoriaCarta>(categoria);
    c.puntos = puntos;
    c.dirs_mask = dirs;
  };
  carta("C000", 0, 5, 0);
  carta("C072", 1, 3, kDirE | kDirS);
  carta("C092", 2, 4, kDirNE);
  carta("C008", 0, 15, 0);
  for (int cap : {1, 2}) {
    auto& c = cat.capitulos.emplace_back();
    c.capitulo = cap;
    for (int i = 0; i < 4; ++i) {
      auto& n = c.nodos.emplace_back();
      n.id = i;
      if (i == 1) {
        n.mision_id = 1;
        n.siguientes_cond = {3};
      } else
        n.interludio_id = i;
      if (i < 2)
        n.siguientes = {i + 1};
      else
        n.es_final = true;
    }
  }
  auto& m = cat.misiones.emplace_back();
  m.objetivo_clave = "todos";
  auto& a = m.aliados.emplace_back();
  a.clave = "trf";
  a.grupo = "aliado";
  auto& e = m.enemigos.emplace_back();
  e.plaza = 3;
  e.clave = "dbr";
  e.grupo = "inicial";
  e.x = -900;
  e.z = -900;
  return cat;
}

void ProbarCampana() {
  auto cat = Micro();
  std::string fallo;
  PRUEBA(!CargarCatalogo("res/another_road/__inexistente__", &cat, &fallo));
  PRUEBA(fallo.find("campana.toml") != std::string::npos && cat.BuscarMision(1));
  CampanaAR c;
  c.IniciarNueva(cat, DificultadAR::Dificil);
  PRUEBA(c.NodoDisponible(1, 0) && !c.NodoDisponible(1, 1));
  c.RegistrarInterludioVisto(cat, 1, 0);
  PRUEBA(c.NodoDisponible(1, 1) && c.NodoSuperado(1, 0));
  c.RegistrarResultadoMision(cat, 1, 1, RangoAR::Z, 1000, {"C072", "C092"}, {});
  PRUEBA(c.NodoDisponible(1, 2) && !c.NodoDisponible(1, 3));
  c.RegistrarResultadoMision(cat, 1, 1, RangoAR::B, 0, {}, {3});
  PRUEBA(c.MejorRango(1, 1) == RangoAR::Z && c.NodoDisponible(1, 3));
  c.RegistrarInterludioVisto(cat, 1, 3);
  PRUEBA(c.CapituloMax() == 2 && c.NodoDisponible(2, 0) && c.PorcentajeCompletado(cat) == 37.5f);
  PRUEBA(c.ComprarCarta(cat, "C000") && c.Zenies() == 900);
  PRUEBA(!c.EquiparCarta(cat, "trf", 0, "C000"));
  PRUEBA(c.EquiparCarta(cat, "trf", 4, "C000"));
  PRUEBA(!c.EquiparCarta(cat, "gok", 4, "C000"));
  PRUEBA(c.EquiparCarta(cat, "trf", 3, "C072"));
  PRUEBA(c.EquiparCarta(cat, "trf", 6, "C092"));
  auto s = c.StatsPersonaje(cat, "trf");
  PRUEBA(s[0] == 12 && s[8] == 7);
  PRUEBA(c.HpMaxPersonaje(cat, "trf", 0) == 3040);
  PRUEBA(c.BonosDeCombate(cat, "trf", 0).dano_recibido_pct == 110);
  PRUEBA(!c.DesbloquearRanura("trf", 1) && c.Zenies() == 900);
  c.AddZenies(4500);
  PRUEBA(kPrecioRanura == 5000);
  PRUEBA(!c.DesbloquearRanura("trf", 1, -1) && c.DesbloquearRanura("trf", 1));
  PRUEBA(c.Zenies() == 400 && !c.DesbloquearRanura("trf", 1, 0));
  c.AgregarCarta("C008", 50);
  PRUEBA(!c.ComprarCarta(cat, "C008") && c.CopiasTotales("C008") == 30);
  for (int i = 0; i < 9; ++i) {
    c.DesbloquearRanura("gok", i, 0);
    PRUEBA(c.EquiparCarta(cat, "gok", i, "C008"));
  }
  PRUEBA(c.StatsPersonaje(cat, "gok")[0] == 99 && c.CopiasDisponibles("C008") == 21);
  cat.personajes[1].formas[0].hp_base = 4000;
  PRUEBA(c.HpMaxPersonaje(cat, "gok", 0) == 7000);
  Roundtrip(cat, c);
  {
    // Formato 2: City DF persiste; una partida de formato 1 (sin claves nuevas) carga con DF vacio.
    auto df = c;
    df.RegistrarDefensaCiudad(1, 80);
    df.RegistrarDefensaCiudad(1, 60);  // se conserva el mejor
    df.RegistrarDefensaCiudad(6, 100);
    Roundtrip(cat, df);
    auto texto = SerializarCampana(df);
    CampanaAR leida;
    PRUEBA(DeserializarCampana(texto, cat, &leida, &fallo) && leida.DefensaCiudad().size() == 2 &&
           leida.DefensaCiudad().at(1) == 80 && leida.DefensaCiudad().at(6) == 100);
    auto tabla = toml::parse(texto);
    tabla.erase("formato");
    tabla.erase("defensa_ciudad");
    std::ostringstream v1;
    v1 << tabla << '\n';
    PRUEBA(DeserializarCampana(v1.str(), cat, &leida, &fallo) && leida.DefensaCiudad().empty() &&
           leida.Zenies() == df.Zenies() && leida.EstadosNodos().size() == df.EstadosNodos().size());
    auto futuro = toml::parse(texto);
    futuro.insert_or_assign("formato", 3);
    std::ostringstream f3;
    f3 << futuro << '\n';
    PRUEBA(!DeserializarCampana(f3.str(), cat, &leida, &fallo));
  }
  auto antiguo = SerializarCampana(c);
  antiguo.replace(antiguo.find("zenies = 400"), 12, "zenies = 2147483647");
  CampanaAR limitada;
  PRUEBA(DeserializarCampana(antiguo, cat, &limitada, &fallo));
  PRUEBA(limitada.Zenies() == 999999999);
  limitada.AddZenies(2147483647);
  PRUEBA(limitada.Zenies() == 999999999);
  limitada.AddZenies(-2147483647);
  PRUEBA(limitada.Zenies() == 0);
  auto mala = c;
  mala.SetInventario({});
  std::string err;
  PRUEBA(!DeserializarCampana(SerializarCampana(mala), cat, &mala, &err));
  c.QuitarCarta("trf", 4);
  PRUEBA(c.CopiasDisponibles("C000") == 1);
  c.ReiniciarPersonaje(cat, "gok");
  PRUEBA(c.CopiasDisponibles("C008") == 30);
}

SimMapa Inicio(const CatalogoAR& cat) {
  CampanaAR c;
  c.IniciarNueva(cat);
  SimMapa s;
  PRUEBA(s.Iniciar(cat, c, 1, {}, 123));
  return s;
}

void Pasos(SimMapa& s, int n, const EntradaMapa& in = {}) {
  for (int i = 0; i < n; ++i) s.Paso(in);
}

void ProbarVuelo() {
  auto cat = Micro();
  auto s = Inicio(cat);
  auto otro = s;
  EntradaMapa in;
  in.dir_z = -1;
  in.dash = true;
  s.Paso(in);
  PRUEBA(Vista(s).jugador_y == -4.5f && Vista(s).jugador_x == 0 && s.Huella() != otro.Huella());
  Pasos(s, 299, in);
  PRUEBA(s.KiActual() == 0 && s.BloqueoKi() == 3000);
  otro = s;
  Pasos(s, 119, in);
  PRUEBA(s.KiActual() == 2975 && !Vista(s).unidades.front().volando_rapido);
  s.Paso(in);
  PRUEBA(s.BloqueoKi() == 0 && s.KiActual() == 3000);
  Pasos(otro, 85);
  PRUEBA(otro.BloqueoKi() == 25);
  otro.Paso({});
  PRUEBA(otro.KiActual() == 3000 && otro.BloqueoKi() == 0);
  Pasos(s, 200, in);
  PRUEBA(Vista(s).jugador_y == -956);
  in.radar = in.cambiar_camara = in.alternar_hud_completo = true;
  in.girar_yaw = 1;
  s.Paso(in);
  auto v = Vista(s);
  PRUEBA(v.cam_yaw > 0 && v.cam_modo == 1 && s.RadarRecienPulsado() && !v.mostrar_hud_completo);
}

void ProbarCiudades() {
  auto cat = Micro();
  auto& m = cat.misiones.front();
  auto& c = m.ciudades.emplace_back();
  c.hp = 250;
  c.hp_max = 1000;
  c.nombre_es = "Ciudad";
  c.x = 125;
  auto s = Inicio(cat);
  Pasos(s, 24);
  PRUEBA(Vista(s).ciudades[0].hp == 250);
  s.Paso({});
  PRUEBA(Vista(s).ciudades[0].hp == 290 && Vista(s).alerta_ciudad == false);
  PRUEBA(Vista(s).aviso_comlink.find("peligro") != std::string::npos);
  Pasos(s, 25);
  PRUEBA(Vista(s).ciudades[0].hp == 330 && Vista(s).aviso_comlink.find("recuperada") != std::string::npos);
  c.x = -800;
  c.z = -900;
  c.hp = 500;
  m.enemigos[0].hp = 1000;
  s = Inicio(cat);
  Pasos(s, 25);
  PRUEBA(Vista(s).unidades[1].hp == 1027 && Vista(s).ciudades[0].hp == 500);
  {
    // SB2: golpe de 10*p en la marca 15 (40 pasos) o ráfaga de seis de 10*(p/5) (150 pasos).
    auto otra = cat;
    otra.misiones.front().enemigos[0].potencia_ciudad = 7;
    otra.misiones.front().ciudades[0].hp = otra.misiones.front().ciudades[0].hp_max = 100000;
    auto sim = Inicio(otra);
    int golpes = 0, menores = 0;
    float antes = 100000;
    for (int i = 0; i < 6000; ++i) {
      sim.Paso({});
      const float hp = Vista(sim).ciudades[0].hp, dano = antes - hp;
      PRUEBA(dano == 0 || dano == 70 || dano == 10);
      golpes += dano == 70;
      menores += dano == 10;
      antes = hp;
    }
    PRUEBA(golpes > 20 && menores > 60 && menores % 6 == 0);
  }
  c.hp = 40;
  s = Inicio(cat);
  Pasos(s, 1500);
  PRUEBA(s.Terminada() && !s.Resumen().victoria && s.Resumen().motivo_fin == "ciudades_destruidas");
  PRUEBA(Vista(s).aviso_comlink.find("caído") != std::string::npos);
  c.x = 100;
  c.z = 0;
  c.hp = 500;
  m.enemigos[0].x = 0;
  m.enemigos[0].z = 0;
  s = Inicio(cat);
  s.Paso({});
  PRUEBA(s.SolicitudActual().pendiente);
  s.AplicarResultadoDuelo(false, true, false, 1000, 1000);
  Pasos(s, 24);
  PRUEBA(Vista(s).ciudades[0].hp == 500 && Vista(s).unidades[0].hp == 1000);

  // La cura se ve en cada unidad: con la ciudad llena, con la salud llena, y también en los rivales.
  c.hp = c.hp_max;
  m.enemigos[0].x = m.enemigos[0].z = -900;
  s = Inicio(cat);
  Pasos(s, 24);
  PRUEBA(!Vista(s).unidades[0].curando);
  s.Paso({});
  PRUEBA(Vista(s).unidades[0].curando && !Vista(s).ciudades[0].curando);
  c.x = -900;
  c.z = -900;
  s = Inicio(cat);
  Pasos(s, 25);
  PRUEBA(!Vista(s).unidades[0].curando && Vista(s).unidades[1].curando);
  // La alarma salta con un rival dentro, y calla si también hay un aliado.
  PRUEBA(Vista(s).alerta_ciudad);
  m.aliados[0].x = m.aliados[0].z = -900;
  m.enemigos[0].x = -820;
  c.radio = 100;
  s = Inicio(cat);
  Pasos(s, 25);
  PRUEBA(!Vista(s).alerta_ciudad);
}

void ProbarDueloYOleadas() {
  auto cat = Micro();
  auto& m = cat.misiones.front();
  m.aliados[0].reservas = 1;
  auto& e = m.enemigos[0];
  e.x = 10;
  e.z = 0;
  e.reservas = 1;
  m.modo_fld = 1;
  m.bolas = {{1, 0}, {2, -1, 0, 150}, {3, -1, 0, 151}};
  auto s = Inicio(cat);
  s.Paso({});
  PRUEBA(s.SolicitudActual().pendiente && Vista(s).bolas_recogidas == 2);
  auto h = s.Huella();
  s.Paso({});
  PRUEBA(s.Huella() == h);
  const float antes_x = Vista(s).unidades[0].x;
  s.AplicarResultadoDuelo(false, false, false, 0, 1500);
  PRUEBA(s.SenzuAliados() == 0 && Vista(s).unidades[0].hp == 1250 && Vista(s).bolas_recogidas == 0);
  // Quien cae con semilla sale despedido sin mando, lejos del vencedor, y no combate hasta recuperarse.
  EntradaMapa hacia_rival;
  hacia_rival.dir_x = 1;
  Pasos(s, 10, hacia_rival);
  const float salida = antes_x - Vista(s).unidades[0].x;
  Pasos(s, 100, hacia_rival);
  const float casi = Vista(s).unidades[0].x;
  Pasos(s, 10, hacia_rival);
  // Sale rápido y frena.
  PRUEBA(salida > 5 * (casi - Vista(s).unidades[0].x) && Vista(s).unidades[0].despido < 0);
  PRUEBA(Vista(s).unidades[0].x < antes_x - 20 && !s.SolicitudActual().pendiente);
  auto acercar = [&] {
    for (int i = 0; i < 6000 && !s.SolicitudActual().pendiente; ++i) s.Paso(s.SugerirEntradaBot(false));
    PRUEBA(s.SolicitudActual().pendiente);
  };
  acercar();
  s.AplicarResultadoDuelo(true, false, false, 1234, 0);
  PRUEBA(s.SenzuEnemigos() == 0 && Vista(s).unidades[1].hp == 1500 && Vista(s).bolas_recogidas == 2);
  acercar();
  s.AplicarResultadoDuelo(false, false, false, 0, 1200);
  PRUEBA(s.Terminada() && s.Resumen().motivo_fin == "bajas");
  m.duelo_directo = true;
  s = Inicio(cat);
  PRUEBA(s.SolicitudActual().pendiente);
  s.AplicarResultadoDuelo(false, false, true, 0, 0);
  PRUEBA(s.Terminada() && !s.Resumen().victoria);
  m.duelo_directo = false;
  m.bolas.clear();
  e.reservas = 0;
  for (int i = 20; i < 23; ++i) {
    auto u = m.enemigos.front();
    u.plaza = i;
    u.grupo = "reserva";
    m.enemigos.push_back(u);
    m.oleadas.push_back({i, i == 20 ? "derrota_plaza" : "sin_enemigos", i == 20 ? 3 : -1});
  }
  s = Inicio(cat);
  int visitas = 0;
  PRUEBA(s.Refuerzo() < 0);
  for (int n : {1, 1, 2, 1}) {
    PRUEBA(!s.Terminada() && Vista(s).enemigos_vivos == n);
    // La cámara visita al recién llegado 90 ticks con el reloj parado.
    if (s.Refuerzo() >= 0) {
      const auto reloj = s.Ticks();
      const int plaza = Vista(s).refuerzo;
      PRUEBA(plaza >= 20);
      Pasos(s, 89, hacia_rival);
      PRUEBA(s.Ticks() == reloj && Vista(s).refuerzo == plaza);
      s.Paso({});
      PRUEBA(Vista(s).refuerzo != plaza);
      ++visitas;
    }
    for (int i = 0; i < 400 && !s.SolicitudActual().pendiente; ++i) s.Paso({});
    PRUEBA(s.SolicitudActual().pendiente);
    s.AplicarResultadoDuelo(true, false, false, 2500, 0);
  }
  PRUEBA(visitas == 2);  // dos tandas: la segunda trae dos rivales
  PRUEBA(s.Terminada() && s.Resumen().victoria && s.Resumen().enemigos_derrotados == 4);
  // Cuatro duelos sin combo, pero selector 0 (n=1). No se multiplica el premio por cuatro.
  PRUEBA(s.Resumen().puntos == 14 && s.Resumen().premio_base == 490);
  // El pago del duelo no vuelve a entrar en el de misión, y perder no paga.
  PRUEBA(s.Resumen().premio_zeni == s.Resumen().premio_campo + s.Resumen().premio_retos);
  s = Inicio(cat);
  Pasos(s, 61);
  s.AplicarResultadoDuelo(false, false, false, 0, 100);
  PRUEBA(s.Resumen().premio_base == 0 && s.Resumen().rango_duelo == RangoAR::Ninguno);
}

// Corte de luz a mitad de guardado: se recupera la partida anterior y no se pierde ningún archivo.
void ProbarGuardadoRoto() {
  namespace fs = std::filesystem;
  const auto cat = Micro();
  const auto dir = fs::temp_directory_path() / "dbz3_ar_guardado";
  fs::remove_all(dir);
  const auto ruta = dir / "ar.toml", bak = dir / "ar.toml.bak", roto = dir / "ar.toml.roto";
  CampanaAR c, leida;
  c.IniciarNueva(cat);
  std::string err;
  auto guardar = [&](int zenies) {
    c.SetZenies(zenies);
    PRUEBA(GuardarCampanaArchivo(c, ruta, &err));
  };
  auto cargar = [&](int zenies, bool aviso) {
    return CargarCampanaArchivo(ruta, cat, &leida, &err) && leida.Zenies() == zenies && err.empty() != aviso;
  };
  guardar(100);
  PRUEBA(!fs::exists(bak));
  guardar(200);
  PRUEBA(cargar(200, false) && fs::exists(bak));
  fs::resize_file(ruta, fs::file_size(ruta) / 2);
  PRUEBA(cargar(100, true) && fs::exists(roto) && fs::exists(bak));
  PRUEBA(cargar(100, true));  // solo queda la copia
  guardar(300);
  fs::resize_file(ruta, 0);
  PRUEBA(cargar(100, true));  // guardar tras el rescate no pisó la copia buena
  guardar(400);
  fs::resize_file(ruta, 10);
  fs::resize_file(bak, 10);
  PRUEBA(!CargarCampanaArchivo(ruta, cat, &leida, &err) && !fs::exists(ruta) && !fs::exists(bak));
  guardar(500);
  PRUEBA(cargar(500, false));
  PRUEBA(std::distance(fs::directory_iterator(dir), {}) == 5);  // la partida y los cuatro dañados, sin .tmp
  // Un personaje que ya no existe: se aparta, el resto carga y el original sobrevive a los guardados.
  auto contar = [&](const std::string& en) {
    return std::count_if(fs::directory_iterator(dir), {}, [&](const auto& f) {
      return f.path().filename().string().find(en) != std::string::npos;
    });
  };
  const auto bueno = c.Equipo();
  c.SetEquipo({bueno[0], "inventado", ""});
  guardar(600);
  PRUEBA(cargar(600, true) && cargar(600, true) && leida.Equipo()[0] == bueno[0] && leida.Equipo()[1].empty());
  PRUEBA(err.find("inventado") != std::string::npos && contar(".original-") == 1);
  c = leida;
  guardar(700);
  guardar(800);
  PRUEBA(cargar(800, false) && contar(".original-") == 1);
  // Sin el personaje del jugador no se carga, pero el archivo se conserva.
  c.SetEquipo({"inventado", "", ""});
  guardar(900);
  fs::remove(bak);
  const auto rotos = contar(".roto");
  PRUEBA(!CargarCampanaArchivo(ruta, cat, &leida, &err) && err.find("inventado") != std::string::npos);
  PRUEBA(!fs::exists(ruta) && contar(".roto") == rotos + 1);
  fs::remove_all(dir);
}

void ProbarCartasDuelo() {
  auto cat = Micro();
  auto& e = cat.misiones.front().enemigos[0];
  e.x = 10;
  e.z = 0;
  e.reservas = 1;
  e.cartas_premio = {1, 1, 1};
  CampanaAR c;
  c.IniciarNueva(cat, DificultadAR::Normal);
  c.SetSemillaCartas(77);
  auto iniciar = [&](SimMapa& s) { PRUEBA(s.Iniciar(cat, c, 1, {}, 1)); };
  SimMapa s, otra;
  iniciar(s);
  iniciar(otra);
  // Repetir la misión sin elegir ofrece las mismas cartas en el mismo orden.
  PRUEBA(s.Premios(3).size() == 3 && s.Premios(3) == otra.Premios(3) && s.Premios(0).empty());
  const auto oferta = s.Premios(3);
  c.SetOfertaCarta(oferta);
  // Cierre en plena elección: la oferta vuelve intacta y se cobra una sola vez.
  CampanaAR leida;
  std::string err;
  PRUEBA(DeserializarCampana(SerializarCampana(c), cat, &leida, &err) && leida.OfertaCarta() == oferta &&
         leida.SemillaCartas() == 77);
  const int copias = leida.CopiasTotales(oferta[1]);
  PRUEBA(!leida.ElegirOferta(3) && leida.ElegirOferta(1) && !leida.ElegirOferta(1));
  PRUEBA(leida.CopiasTotales(oferta[1]) == copias + 1 && leida.SemillaCartas() != 77);
  PRUEBA(DeserializarCampana(SerializarCampana(leida), cat, &c, &err) && c.OfertaCarta().empty() &&
         c.CopiasTotales(oferta[1]) == copias + 1);
  s.QuitarPremio(3, oferta[1]);
  PRUEBA(s.Premios(3).size() == 2);
  c.AgregarCarta(oferta[0], 30);
  c.SetOfertaCarta(oferta);
  PRUEBA(c.ElegirOferta(0) && c.CopiasTotales(oferta[0]) == 30);
  c.SetOfertaCarta({"NOEXISTE"});
  // Una carta que ya no existe se descarta con aviso; la partida sigue cargando.
  PRUEBA(DeserializarCampana(SerializarCampana(c), cat, &leida, &err) && leida.OfertaCarta().empty() &&
         err.find("NOEXISTE") != std::string::npos && leida.Zenies() == c.Zenies());
  cat.misiones.front().duelo_directo = true;
  c.SetOfertaCarta({});
  iniciar(s);
  PRUEBA(s.Premios(3).empty());
}

void ProbarAliados() {
  auto cat = Micro();
  auto& m = cat.misiones.front();
  m.plazas_equipo = 2;
  m.aliados[0].reservas = 2;
  auto a = m.aliados.front();
  a.plaza = 1;
  a.clave = "gok";
  a.x = 10;
  a.reservas = 4;
  m.aliados.push_back(a);
  auto s = Inicio(cat);
  EntradaMapa in;
  in.transferir_senzu = true;
  PRUEBA(s.AliadoParaSenzu() == 1);
  s.Paso(in);
  PRUEBA(s.AliadoParaSenzu() < 0);
  s.Paso(in);
  PRUEBA(Vista(s).unidades[0].reservas == 1 && Vista(s).unidades[1].reservas == 5);
  in = {};
  in.cambiar_foco_aliado = true;
  {
    // SB2 (por defecto): LT solo mueve el foco al aliado; el piloto no cambia.
    auto foco = s;
    const auto antes = foco.ClavePiloto();
    foco.Paso(in);
    PRUEBA(foco.ClavePiloto() == antes && Vista(foco).foco_aliado_idx == 1 && Vista(foco).unidades[1].bando == 1);
  }
  in.lt_pilota = true;  // variante propia: LT pasa el control
  s.Paso(in);
  PRUEBA(s.ClavePiloto() == "gok" && Vista(s).unidades[1].bando == 0);
  m.aliados[1].x = 200;
  m.aliados[1].reservas = 1;
  m.ciudades.emplace_back().x = 500;
  {
    auto prueba = cat;
    prueba.misiones.front().id = 70;  // misión propia sin máscara
    CampanaAR c;
    c.IniciarNueva(prueba);
    for (int i = 0; i < kOrdenesCampo; ++i) {
      c.SetOrdenInicial("gok", OrdenCampo(i));
      Roundtrip(prueba, c);
      SimMapa campo;
      PRUEBA(campo.Iniciar(prueba, c, 70, {"trf", "gok"}, 123));
      campo.Paso({});
      auto v = Vista(campo).unidades[1];
      PRUEBA(v.orden == OrdenCampo(i) && v.tiene_objetivo);
      PRUEBA(v.objetivo_x == (i == 0 ? -900 : i == 4 ? 0 : 500));
      EntradaMapa manual;
      manual.aplicar_orden = true;
      manual.orden = OrdenCampo::Atacar;
      campo.Paso(manual);
      PRUEBA(Vista(campo).unidades[1].orden == OrdenCampo::Atacar);
      PRUEBA(c.OrdenInicial("gok") == OrdenCampo(i));
    }
  }
  for (int i = 0; i < 5; ++i) {
    auto orden = static_cast<render::OrdenAliadoVista>(i);
    s = Inicio(cat);
    in = {};
    in.aplicar_orden = true;
    in.orden = orden;
    s.Paso(in);
    auto u = Vista(s).unidades[1];
    PRUEBA(u.orden == orden && u.tiene_objetivo);
    PRUEBA(u.objetivo_x == (i == 0 ? -900 : i == 4 ? 0 : 500));
  }
  m.ciudades.clear();
  auto& e = m.enemigos.front();
  e.x = 200;
  e.z = 0;
  e.ataque_auto = 1800;
  e.defensa_auto = 1000;
  s = Inicio(cat);
  in.aplicar_orden = true;
  Pasos(s, 59, in);
  PRUEBA(Vista(s).batallas_curso.size() == 1 && Vista(s).unidades[1].hp == 2500);
  s.Paso({});
  PRUEBA(Vista(s).unidades[2].hp == 2990);
  if (Vista(s).unidades[1].reservas == 1) {
    PRUEBA(Vista(s).batallas_curso[0].sos && Vista(s).unidades[1].pidiendo_sos);
    Pasos(s, 60);
  }
  PRUEBA(Vista(s).unidades[1].reservas == 0 && Vista(s).unidades[1].hp == 1250);
  PRUEBA(s.EscenaDeCierre());  // quien cae con semilla sale despedido también en el combate automático
  in = {};
  in.aplicar_orden = true;
  in.orden = OrdenCampo::Atacar;  // hasta ahora el aliado seguía al jugador
  for (int i = 0; i < 20000 && !s.Resumen().bajas_aliadas; ++i) {
    if (const auto d = s.SolicitudActual(); d.pendiente) s.AplicarResultadoDuelo(false, true, false, d.hp_j, d.hp_r);
    s.Paso(in);
  }
  PRUEBA(s.Resumen().bajas_aliadas == 1 && Vista(s).batallas_curso.empty());
}

void ProbarCierre() {
  auto cat = Micro();
  auto& m = cat.misiones.front();
  PRUEBA(m.medidor_buu == -1 && m.nivel_batalla == 0);
  m.medidor_buu = 1;
  auto s = Inicio(cat);
  Pasos(s, 60);
  PRUEBA(!s.Resumen().victoria && s.Resumen().motivo_fin == "buu");
  m.medidor_buu = -1;
  m.tiempo_s = 1;
  m.modo_fld = 1;
  m.objetivo_clave = "bolas3";
  m.bolas = {{1, 0}, {2, -1, 75, 0}, {3, -1, 76, 0}};
  auto& c = m.ciudades.emplace_back();
  c.plaza = 4;
  c.x = 700;
  c.hp = 299;
  c.hp_max = 1000;
  m.ramas_cond = {{"tiempo_ge", 1, -1, 3},
                  {"ciudad_pct_le", 29, 4, 4},
                  {"bolas_aliadas_le", 2, -1, 5},
                  {"ciudad_pct_le", 30, -1, 4}};
  auto& reto = m.retos.emplace_back();
  reto.clase = "carta";
  reto.parametro = 29;
  reto.carta_id = "C000";
  s = Inicio(cat);
  Pasos(s, 60);
  const auto& r = s.Resumen();
  PRUEBA(r.terminada && r.victoria && r.motivo_fin == "tiempo" && r.bolas_aliadas == 2);
  PRUEBA(r.nodos_rama_abiertos == std::vector<int>({3, 4, 5}));
  PRUEBA(r.cartas_ganadas == std::vector<std::string>{"C000"});
  m.bolas.back().x = 75;
  c.hp = 1000;
  s = Inicio(cat);
  s.Paso({});
  PRUEBA(s.Resumen().victoria && s.Resumen().motivo_fin == "objetivo" && s.Resumen().bolas_aliadas == 3);
  // Sin duelos no hay premio de duelo: solo el de campo.
  PRUEBA(s.Resumen().premio_base == 0 && s.Resumen().premio_zeni == s.Resumen().premio_campo + s.Resumen().premio_retos);
  constexpr int puntos[] = {14, 6, 4, 2, 2};
  constexpr int premio[] = {490, 300, 300, 160, 200};
  for (int nivel = 0; nivel < 5; ++nivel) {
    ResumenMision resultado;
    Puntuar(resultado, {7, 7, 0}, nivel + 1);
    PRUEBA(resultado.estrellas_tiempo == 7 / (nivel + 1) && resultado.estrellas_tercero == 0 &&
           resultado.estrellas_salud == 7 / (nivel + 1));
    PRUEBA(resultado.puntos == puntos[nivel] && resultado.premio_base == premio[nivel]);
  }
  ResumenMision pleno;
  Puntuar(pleno, {7, 7, 7}, 1);
  PRUEBA(pleno.rango_duelo == RangoAR::Z && pleno.premio_base == 1000 && pleno.premio_zeni == 0);
  // El fotograma de referencia: 7+6+6 estrellas pagan 855.
  Puntuar(pleno, {7, 6, 6}, 1);
  PRUEBA(pleno.puntos == 19 && pleno.premio_base == 855);
  // Premio de campo: 100 por estrella, 1500 con las catorce, nada sin ninguna.
  ResumenMision campo;
  campo.ciudades_totales = 3;
  campo.ciudad_pct = {100, 100, 100};
  campo.retos_cumplidos = 2;
  PuntuarCampo(campo, 2);
  PRUEBA(campo.rango == RangoAR::Z && campo.premio_campo == 1500);
  campo.ciudad_pct = {100, 0, 0};
  campo.retos_cumplidos = 1;
  PuntuarCampo(campo, 2);
  PRUEBA(campo.estrellas_mision == 4 && campo.estrellas_proteccion == 3 && campo.premio_campo == 700);
  campo.ciudad_pct = {0, 0, 0};
  campo.retos_cumplidos = 0;
  PuntuarCampo(campo, 2);
  PRUEBA(campo.rango == RangoAR::D && campo.premio_campo == 0);
}
}  // namespace

int main(int argc, char** argv) {
  try {
    std::filesystem::path dir = argc > 1 ? argv[1] : "res/another_road";
    if (std::filesystem::exists(dir / "misiones.toml"))
      Reales(dir);
    else
      std::cout << "Sin misiones.toml, solo catálogo sintético\n";
    ProbarCampana();
    ProbarVuelo();
    ProbarCiudades();
    ProbarDueloYOleadas();
    ProbarCartasDuelo();
    ProbarGuardadoRoto();
    ProbarAliados();
    ProbarCierre();
    std::cout << "Pruebas sintéticas correctas\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "ERROR: " << e.what() << '\n';
    return 1;
  }
}
