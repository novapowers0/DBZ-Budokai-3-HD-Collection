// SPDX-License-Identifier: MIT
#include "ui.h"
#include "trunks20.h"
#include "vuelo_b3.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <random>
#include <rex/logging.h>
#include <rex/cvar.h>

#include "mapa_render.h"
#include "puente_b3.h"
#include "retratos.h"
#include "sonido_mapa.h"
#include "frases_cierre.h"

REXCVAR_DEFINE_BOOL(dbz3_ar_lt_pilota, false, "DBZ3/Mods",
                    "Another Road: LT pasa el control al aliado (variante propia). OFF = SB2: LT solo cambia el foco.");

namespace dbz3::pasarela::nave {
float AltoVueloAR(int, int);
}

namespace dbz3::another_road {
namespace {
using P = Pantalla;
constexpr double kDt = 1.0 / 60.0;
constexpr int kMaxPasos = 4;
constexpr int kPasosCampana = 40;  // solo certificación campana38
constexpr unsigned kAcciones = X | Y | LT | RT | RB | Back | Hud;

render::MapaVista Vista(const Interfaz& u) {
  const auto f = b3::ResolverLuchador(u.sim.ClavePiloto().c_str(), u.sim.FormaPiloto());
  render::MapaVista v;
  u.sim.ExportarVista(u.es, f.vuelo, f.forma, &v);
  // Los ID de mapa físico describen límites y posiciones, no el decorado.
  // Los tres mapas 4..6 pertenecen a Namek. La región de combate decide
  // Otro Mundo y Kaioshin, que también usan coordenadas terrestres.
  if (const auto* m = u.cat.BuscarMision(u.sim.MisionId())) {
    using B = render::BiomaMapa;
    if (m->escenario_b3 == "kaiosama") v.bioma = B::MundoKaio;
    else if (m->escenario_b3 == "otromundo") v.bioma = B::OtroMundoNubes;
    else if (m->bioma >= 4) v.bioma = B::NamekVerde;
    else if (m->escenario_b3 == "ciudad") v.bioma = B::MetropoliOeste;
    else if (m->escenario_b3 == "llanura") v.bioma = B::LlanuraTierra;
  }
  return v;
}

int SiguienteAliado(const render::MapaVista& v, int anterior) {
  bool siguiente = anterior < 0;
  for (const auto& a : v.unidades) {
    if (a.bando != 1 || a.hp <= 0) continue;
    if (siguiente) return a.id;
    if (a.id == anterior) siguiente = true;
  }
  return -1;  // todos
}
}  // namespace

void Interfaz::IniciarMapa() {
  const int id = Nodo().mision_id;
  const auto& eq = partida.Equipo();
  std::vector<std::string> equipo(eq.begin(), eq.end());
  if (smoke && id == 1 && std::getenv("DBZ3_TEST_AR_GOKU")) equipo = {"gok"};
  // Prueba del enlace AR -> roster -> combate. Sólo altera la misión en memoria del piloto.
  if (smoke && id == 1) {
    if (const char* pareja = std::getenv("DBZ3_TEST_AR_PAREJA")) {
      const std::string claves(pareja);
      const auto coma = claves.find(',');
      if (coma == std::string::npos || !cat.BuscarPersonaje(claves.substr(0, coma)) ||
          !cat.BuscarPersonaje(claves.substr(coma + 1)))
        return Fallar("smoke: pareja desconocida");
      for (auto& m : cat.misiones) {
        if (m.id != id || m.aliados.empty() || m.enemigos.empty()) continue;
        m.duelo_directo = true;
        m.aliados.front().clave = claves.substr(0, coma);
        m.enemigos.front().clave = claves.substr(coma + 1);
        m.aliados.front().forma = m.enemigos.front().forma = 0;
        // Sólo la pareja sintética de M1. No modifica la plantilla ni la partida.
        if (const char* ssj = std::getenv("DBZ3_TEST_AR_TRF_SSJ"); ssj && std::string_view(ssj) == "1") {
          if (m.aliados.front().clave == "trf") m.aliados.front().forma = 1;
          if (m.enemigos.front().clave == "trf") m.enemigos.front().forma = 1;
        }
        // Sólo el piloto de la pareja sintética. El proveedor valida después
        // que exista la forma solicitada y el duelo registra la forma real.
        if (const char* forma = std::getenv("DBZ3_TEST_AR_GHF_FORMA")) {
          auto& a = m.aliados.front();
          auto& b = m.enemigos.front();
          if (forma[0] < '0' || forma[0] > '3' || forma[1] ||
              (a.clave == "ghf") == (b.clave == "ghf"))
            return Fallar("smoke: pareja o forma GHF incorrecta");
          (a.clave == "ghf" ? a : b).forma = forma[0] - '0';
        }
        equipo.clear();
      }
    }
  }
  // Variante solo en memoria. Paso() resuelve contactos, ataque y recogida.
  if (smoke && id == 1 && std::getenv("DBZ3_TEST_AR_VUELO")) {
    for (auto& m : cat.misiones) {
      if (m.id != id || m.aliados.size() < 3 || m.ciudades.size() < 2 || m.enemigos.empty()) continue;
      m.plazas_equipo = 3;
      equipo.clear();
      m.modo_fld = 1;
      m.bolas = {{4, -1, m.aliados[0].x, m.aliados[0].z}};
      m.aliados[1].x = m.enemigos[0].x = m.ciudades[1].x;
      m.aliados[1].z = m.enemigos[0].z = m.ciudades[1].z;
      auto atacante = m.enemigos[0];
      atacante.plaza = 4;
      atacante.clave = "cel";
      atacante.principal = false;
      atacante.x = m.ciudades[0].x;
      atacante.z = m.ciudades[0].z;
      m.enemigos.push_back(atacante);
      if (std::getenv("DBZ3_TEST_AR_DOBLE")) {
        m.aliados[2].x = atacante.x;
        m.aliados[2].z = atacante.z;
      }
    }
  }
  // Misma plantilla efectiva que SimMapa, sin exigir reservas de duelos directos.
  if (const auto* m = cat.BuscarMision(id)) {
    auto solicitado = partida.Equipo();
    std::copy_n(equipo.begin(), std::min(equipo.size(), solicitado.size()), solicitado.begin());
    const auto plantilla = ResolverEquipo(cat, partida, *m, solicitado);
    auto falta = [&](const std::string& clave, int forma) {
      if (b3::ResolverLuchador(clave.c_str(), forma).Disponible()) return false;
      const auto* p = cat.BuscarPersonaje(clave);
      const auto nombre = p ? L(p->nombre_es, p->nombre_en) : clave;
      Ir(P::Informe);
      Avisar(std::string(L("Falta ", "Missing ")) + nombre +
             (forma > 0 ? L(" · forma ", " · form ") + std::to_string(forma) : "") +
             L(" · Revisa los mods", " · Check mods"));
      // Dejar el aviso en pantalla al comprobar una pareja. El piloto solía pulsar A
      // de nuevo antes de la captura y dejaba el diálogo siguiente en blanco.
      if (smoke && std::getenv("DBZ3_TEST_AR_PAREJA")) espera_bot = aviso_s = 12.f;
      REXLOG_WARN("dbz3 another_road: M{} sin proveedor {} forma {}", id, clave, forma);
      return true;
    };
    int n = 0;
    for (const auto& a : m->aliados) {
      const bool editar = !equipo.empty() && a.plaza >= 0 && a.plaza < CupoEquipo(*m);
      const auto& clave = editar ? plantilla[a.plaza] : a.clave;
      const int forma = editar ? FormaPermitida(cat, partida, *m, a.plaza, clave, partida.FormaElegida(clave)) : a.forma;
      if (falta(clave, forma)) return;
      if (++n >= CupoEquipo(*m)) break;
    }
    for (const auto& e : m->enemigos) {
      if (falta(e.clave, e.forma)) return;
      if (m->duelo_directo) break;
    }
  }
  if (!partida.SemillaCartas()) {
    // Una sola vez por campaña. Fija en las pruebas para poder repetirlas.
    std::random_device azar;
    partida.SetSemillaCartas(smoke || c38.activo ? 0x4152ULL : (uint64_t(azar()) << 32) | azar() | 1);
  }
  if (!sim.Iniciar(cat, partida, id, equipo, 0x41520000ULL + id))
    return Fallar(L("No se pudo iniciar la misión", "Mission failed to load"));
  if (const auto* m = cat.BuscarMision(id)) {
    std::string fija;
    for (const auto& a : m->aliados) fija += (fija.empty() ? "" : ",") + a.clave + ":" + std::to_string(a.forma);
    REXLOG_INFO("dbz3 another_road: plantilla mision={} fijos={} plazas={} equipo_editado={}", id, fija,
                m->plazas_equipo, equipo.empty() ? std::string("-") : equipo[0]);
  }
  sim.RetosDePrueba(smoke && CartasDetalle() && retos_prueba);
  piloto_animado = false;
  if (!sim.EsDueloDirecto() && GraficosDisponiblesAR()) {
    auto f = b3::ResolverLuchador(sim.ClavePiloto().c_str(), sim.FormaPiloto());
    if (f.vuelo >= 0) {
      pasarela::nave::AltoVueloAR(f.vuelo, f.forma);
      if (trunks20::Figura(f.vuelo, f.forma) == trunks20::kFigura)
        pasarela::nave::AltoVueloAR(8, 1 - f.forma);
    }
  }
  if (smoke) {
    auto vista = Vista(*this);
    inicio_x = vista.jugador_x;
    inicio_z = vista.jugador_y;
  }
  rueda = false;
  cursor_ciudad = cadena = 0;
  recoger_s = semilla_s = 0;
  choque = dash_oido = false;
  aviso_oido.clear();
  batallas_oidas = 0;
  foco_rival_oido = foco_aliado_oido = -2;
  ciudades_oidas = -1;
  sonido::Preparar();
  aliado = -1;
  orden = 0;
  Ir(P::InicioCampo);
  if (sim.EsDueloDirecto() || sim.SolicitudActual().pendiente) {
    if (!sim.SolicitudActual().pendiente) return Fallar(L("Falta el duelo inicial", "No opening duel"));
    Ir(P::Duelo);
  }
  if (trunks20::Traje() < 3) {
    Avisar(L("Falta la armadura de Trunks. Se usará el traje de serie.",
             "Trunks' armor is missing. Using the standard outfit."));
    aviso_s = 5.f;
    REXLOG_WARN("dbz3 AR: ar_trunks20 ausente o incompleto. Traje de serie en M{}", id);
  }
}

void Interfaz::Chocar() {
  choque = true;
  choque_sonado = false;
  const auto s = sim.SolicitudActual();
  REXLOG_INFO("dbz3 another_road: choque en el mapa {} vs {}", s.jugador_clave, s.rival_clave);
  Ir(P::Duelo);
}

// La música acompaña al vuelo y calla al chocar. La mezcla del menú sólo vuelve al salir del mapa.
void Interfaz::SonarMapa() const {
  const bool directo = sim.EsDueloDirecto();
  const bool vuelo = !directo && (pantalla == P::Mapa || pantalla == P::InicioCampo ||
                                  (pantalla == P::Dialogo && destino == P::Duelo));
  const auto* m = vuelo ? cat.BuscarMision(sim.MisionId()) : nullptr;
  sonido::Musica(m ? std::max(0, m->bioma) : -1,
                 vuelo || (!directo && (pantalla == P::Carga || (pantalla == P::Duelo && choque))));
}

void Interfaz::PedirDuelo() {
  auto s = sim.SolicitudActual();
  if (!s.pendiente) return Ir(P::Mapa);
  auto bonus = partida.BonosDeCombate(cat, s.jugador_clave, s.forma_j);
  b3::PedidoCombate p;
  p.jugador_clave = s.jugador_clave.c_str();
  p.rival_clave = s.rival_clave.c_str();
  p.forma_j = s.forma_j;
  p.forma_r = s.forma_r;
  p.hp_j = s.hp_j;
  p.hp_max_j = s.hp_max_j;
  p.hp_r = s.hp_r;
  p.hp_max_r = s.hp_max_r;
  p.escenario = s.escenario_b3.c_str();
  p.registro = escenario;
  p.tiempo_s = s.tiempo_s;
  p.jugador = bonus;
  p.rival = s.rival;
  p.semilla = s.semilla;
  p.resolver_dano = CartasDetalle();
  p.capsulas_custom = capsulas_custom;
  p.cielo_oscuro = s.cielo_oscuro;
  if (!b3::LanzarCombate(p)) {
    Ir(P::Duelo);
    return Avisar(L("Combate no disponible. A para reintentar", "Battle unavailable. Press A to retry"));
  }
  if (c38.activo) {
    ++c38.paso.nativos;
    c38.paso.intentos = 0;
  }
  vista_jugador = retratos::ParaAR(s.jugador_clave, s.forma_j);
  vista_rival = retratos::ParaAR(s.rival_clave, s.forma_r);
  REXLOG_INFO("dbz3 another_road: duelo nativo {} vs {} hp {} / {}", s.jugador_clave, s.rival_clave, s.hp_j, s.hp_r);
  if (CartasDetalle()) {
    const int base = CampanaAR{}.HpMaxPersonaje(cat, s.jugador_clave, s.forma_j);
    REXLOG_INFO("dbz3 another_road: bonos combate hp={} hp_carta={} ordinarios={}/{}/{} especial={} defensa={} pruebas={}/{}",
                s.hp_max_j, s.hp_max_j - base, bonus.ordinarios[0], bonus.ordinarios[1], bonus.ordinarios[2],
                bonus.especial, bonus.defensa, bonus.prueba_especial, bonus.prueba_extra);
  }
  Ir(P::EsperandoResultadoCombate);
}

bool Interfaz::RecibirDuelo() {
  b3::ResultadoCombate r;
  if (!b3::TomarResultado(&r)) return false;
  if (r.sin_plaza) {
    Ir(P::Duelo);
    Avisar(L("Sin plazas libres. A reintenta · B pausa", "No free slots. A retry · B pause"));
    return true;  // sin derrota ni consumo de semillas
  }
  ResolverDuelo(r);
  return true;
}

void Interfaz::ResolverDuelo(const b3::ResultadoCombate& r) {
  const auto s = sim.SolicitudActual();
  cadena = r.victoria ? cadena + 1 : 0;
  escena_cierre.lineas.clear();
  jugador_duelo = s.jugador_clave;
  rival_duelo = s.rival_clave;
  vista_jugador = retratos::ParaAR(s.jugador_clave, s.forma_j);
  vista_rival = retratos::ParaAR(s.rival_clave, s.forma_r);
  // SB2: solo al ganar y mientras a ese rival le queden cartas. El duelo directo no las da.
  const bool oferta = r.victoria && !r.empate && !r.abandono && !sim.Premios(s.plaza_rival).empty();
  if (oferta) {
    plaza_oferta = s.plaza_rival;
    partida.SetOfertaCarta(sim.Premios(s.plaza_rival));
    cambios = true;
  }
  const int semillas = sim.SenzuAliados(), rivales = sim.SenzuEnemigos();
  sim.AplicarResultadoDuelo(r.victoria, r.empate, r.abandono, r.hp_jugador, r.hp_rival, r.estadisticas);
  const int pago = r.victoria && !r.empate && !r.abandono ? sim.Resumen().premio_base : 0;
  if (pago) {
    partida.AddZenies(pago);  // SB2 paga cada duelo; el final de misión solo añade lo suyo
    cambios = true;
    REXLOG_INFO("dbz3 another_road: pago duelo={} rango={} zenies={}", pago, RangoTexto(sim.Resumen().rango_duelo),
                partida.Zenies());
  }
  REXLOG_INFO("dbz3 another_road: resultado aplicado {} victoria={} hp={} rival={} motivo={}", s.rival_clave,
              r.victoria, r.hp_jugador, r.hp_rival, r.razon);
  if (oferta || rivales)
    REXLOG_INFO("dbz3 another_road: cierre rival={} plaza={} senzu_rivales={}->{} cartas={}", s.rival_clave,
                s.plaza_rival, rivales, sim.SenzuEnemigos(), oferta ? partida.OfertaCarta().size() : 0);
  if (semillas > sim.SenzuAliados() || rivales > sim.SenzuEnemigos()) semilla_s = .8f;
  if (smoke && r.victoria) duelo_probado = true;
  if (!r.abandono && !r.empate && !sim.EsDueloDirecto()) PrepararCierre(s, r.victoria);
  // La oferta queda en disco antes de verse: al acabar la misión, en el mismo guardado que su premio.
  if (sim.Terminada())
    FinalizarMision();
  else if (oferta || pago)
    Guardar();
  if (r.abandono) {
    if (!sim.Terminada()) Ir(P::Mapa);
    return;
  }
  saldo_duelo = r.empate ? 0 : r.victoria ? 1 : -1;
  forma_gana = r.victoria ? s.forma_j : s.forma_r;
  // Si la derrota acaba la misión, su pantalla propia ya lo cuenta.
  if (!CartasDetalle() || (sim.Terminada() && !sim.Resumen().victoria)) return TrasDuelo();
  Ir(P::BalanceDuelo);
}

// Orden de SB2: carta, unas palabras en el mapa y vuelta al vuelo (o al final de la misión).
void Interfaz::TrasDuelo() {
  oferta_suelta = false;
  if (!partida.OfertaCarta().empty()) return Ir(P::ElegirCarta);
  if (!escena_cierre.lineas.empty()) {
    escena = &escena_cierre;
    destino = P::Duelo;  // conserva el mapa detrás
    return Ir(P::Dialogo);
  }
  // El duelo directo ya ha enseñado su resultado: no se repite.
  if (CartasDetalle() && sim.Terminada() && sim.EsDueloDirecto() && sim.Resumen().victoria) return TrasResultado();
  Ir(sim.Terminada() ? P::FinCampo : P::Mapa);
}

void Interfaz::TrasResultado() {
  const auto& r = sim.Resumen();
  if (!r.victoria) return Ir(P::Fases);
  if (pantalla != P::Recompensa && (r.premio_retos || !PremiosCartas().empty() || !nuevos.empty() ||
                                    !nuevas_formas.empty() || !nuevos_luchadores.empty()))
    return Ir(P::Recompensa);
  Dialogo(Nodo().dialogo_fin, P::Fases);
}

// Primero habla quien cae y responde quien gana. Si el combate decide la misión, solo quien gana.
void Interfaz::PrepararCierre(const SolicitudDuelo& s, bool victoria) {
  const int plaza = victoria ? s.plaza_rival : s.plaza_jugador;
  const auto vista = Vista(*this);
  const bool sigue = std::any_of(vista.unidades.begin(), vista.unidades.end(),
                                 [&](const auto& u) { return u.id == plaza; });
  auto decir = [&](const std::string& clave, const char* es_, const char* en_, const char* gesto) {
    const auto* p = cat.BuscarPersonaje(clave);
    escena_cierre.lineas.push_back({clave, p ? p->nombre_es : clave, p ? p->nombre_en : clave, es_, en_, gesto});
  };
  const auto& cae = victoria ? s.rival_clave : s.jugador_clave;
  const auto& gana = victoria ? s.jugador_clave : s.rival_clave;
  const auto &fc = FrasesCierreDe(cae), &fg = FrasesCierreDe(gana);
  escena_cierre.id = "cierre" + std::to_string(sim.Ticks());
  const bool doble = cae == gana;  // contra su doble solo habla uno: los bustos se eligen por nombre
  if (doble || !sim.Terminada())
    decir(cae, sigue ? fc.senzu_es : fc.caido_es, sigue ? fc.senzu_en : fc.caido_en, "herido");
  if (!doble) decir(gana, fg.gana_es, fg.gana_en, "sonrisa");
}

void Interfaz::TomarCarta() {
  const auto& oferta = partida.OfertaCarta();
  if (elegida_en >= 0 || fila < 0 || fila >= int(oferta.size())) return;
  carta_elegida = oferta[fila];
  cartas_mesa = int(oferta.size());
  const auto* c = cat.BuscarCarta(carta_elegida);
  const int copias = partida.CopiasTotales(carta_elegida);
  carta_nueva = c && !copias && partida.Coleccion(c->indice) < 2;
  carta_llena = copias >= 30;
  partida.ElegirOferta(fila);
  if (!oferta_suelta) sim.QuitarPremio(plaza_oferta, carta_elegida);
  cambios = true;
  Guardar();  // un solo guardado: carta dentro y oferta fuera
  elegida_en = edad;
  foto = false;
  REXLOG_INFO("dbz3 another_road: carta elegida {} hueco={} de={} copias={} nueva={} llena={} suelta={}", carta_elegida,
              fila + 1, cartas_mesa, partida.CopiasTotales(carta_elegida), int(carta_nueva), int(carta_llena),
              int(oferta_suelta));
}

void Interfaz::FinalizarMision() {
  const auto& r = sim.Resumen();
  nuevos.clear();
  nuevas_formas.clear();
  nuevos_luchadores.clear();
  nuevas_cartas.clear();
  cartas_recibidas.clear();
  if (r.victoria) {
    std::map<std::string, int> copias;
    if (CartasDetalle())
      for (const auto& k : r.cartas_ganadas) copias[k] = partida.CopiasTotales(k);
    for (const auto& k : r.cartas_ganadas)
      if (auto* c = cat.BuscarCarta(k); c && partida.Coleccion(c->indice) < 2 && !partida.CopiasTotales(k))
        nuevas_cartas.push_back(k);
    if (r.ciudades_totales) {
      int total = 0;
      for (const auto& c : Vista(*this).ciudades) total += c.hp_pct;
      partida.RegistrarDefensaCiudad(Nodo().mision_id, total / r.ciudades_totales);
      REXLOG_INFO("dbz3 another_road: defensa_ciudad mision={} pct={} guardadas={}", Nodo().mision_id,
                  total / r.ciudades_totales, partida.DefensaCiudad().size());
    }
    const auto antes = partida.EstadosNodos();
    std::map<std::string, int> formas;
    for (const auto& p : cat.personajes) formas[p.clave] = FormaDesbloqueada(cat, partida, p.clave);
    partida.RegistrarResultadoMision(cat, cap, Nodo().id, r.rango, r.premio_zeni, r.cartas_ganadas,
                                     r.nodos_rama_abiertos);
    // Contabilizar solo las altas reales, incluso si se repite el mismo premio.
    for (const auto& k : r.cartas_ganadas) {
      auto it = copias.find(k);
      if (it != copias.end() && it->second < partida.CopiasTotales(k)) {
        cartas_recibidas.push_back(k);
        ++it->second;
      }
    }
    for (const auto& [clave, n] : partida.EstadosNodos()) {
      auto it = antes.find(clave);
      if (n.disponible && (it == antes.end() || !it->second.disponible)) nuevos.push_back(clave);
    }
    for (const auto& p : cat.personajes) {
      const int f = FormaDesbloqueada(cat, partida, p.clave);
      if (f <= formas[p.clave]) continue;
      auto& lista = formas[p.clave] < 0 ? nuevos_luchadores : nuevas_formas;
      lista += (lista.empty() ? "" : "  ·  ") + L(p.nombre_es, p.nombre_en);
      REXLOG_INFO("dbz3 another_road: desbloqueo {} forma {} -> {}", p.clave, formas[p.clave], f);
    }
    cambios = true;
  }
  Guardar();
  if (CartasDetalle()) {
    REXLOG_INFO("dbz3 another_road: mision fin cap={} mision={} victoria={} motivo={} ramas={}", cap,
                sim.MisionId(), r.victoria, r.motivo_fin, r.nodos_rama_abiertos.size());
    REXLOG_INFO("dbz3 another_road: recompensa puntos={} rango={} tiempo={} tercero={} salud={} combo={} retos={} mision={} proteccion={} premio={} zenies={} cartas={}",
                r.puntos, RangoTexto(r.rango), r.estrellas_tiempo, r.estrellas_tercero, r.estrellas_salud, r.combo_max, r.retos_cumplidos,
                r.estrellas_mision, r.estrellas_proteccion, r.premio_zeni, partida.Zenies(), cartas_recibidas.size());
    for (const auto& k : cartas_recibidas) {
      const auto* c = cat.BuscarCarta(k);
      const bool nueva = std::find(nuevas_cartas.begin(), nuevas_cartas.end(), k) != nuevas_cartas.end();
      if (c) REXLOG_INFO("dbz3 another_road: recompensa carta={} nivel={} bono={} nuevas={}", k, c->nivel,
                         c->puntos, int(nueva));
    }
  }
  Ir(P::FinCampo);
}

// Certificación campana38: no avanzar la simulación hasta ver al piloto volando (o 10 s).
bool Interfaz::VueloCampana(float dt) {
  auto& p = c38.paso;
  if (p.vuelo_ok) return true;
  if (!piloto_animado && (p.espera_vuelo += dt) < 10.f) return false;
  p.vuelo_ok = true;
  const auto* m = cat.BuscarMision(sim.MisionId());
  p.vuelo = std::string(piloto_animado ? "animado" : "SIN_ANIMAR") + ":bioma=" + std::to_string(m ? m->bioma : -1) +
            ":render=" + std::to_string(int(Vista(*this).bioma)) + ":piloto=" + sim.ClavePiloto() + "/" +
            std::to_string(sim.FormaPiloto());
  REXLOG_INFO("dbz3 another_road: c38 vuelo mision={} {}", sim.MisionId(), p.vuelo);
  if (!c38.capturas) return true;
  REXLOG_INFO("dbz3 another_road: c38 captura vuelo_m{}_p{}", sim.MisionId(), p.pase);
  espera_bot = 12.f;
  return false;
}

void Interfaz::ActualizarMapa(const Mando& m, float dt, bool foco) {
  // Mantener el instante pedido también mientras llegan malla y animación.
  // De otro modo en M35 se inicia un duelo antes de pintar el primer vuelo.
  if (smoke && (espera_bot > 0 || vuelo_pendiente)) return;
  if (!foco || (m.pulso & Start)) {
    rueda = false;
    return Ir(P::Pausa);
  }
  if (sim.Terminada()) return FinalizarMision();
  if (sim.SolicitudActual().pendiente) return Ir(P::Duelo);
  if (c38.activo && accion == Accion::Senzu) {  // el piloto contesta «Sí» tras la captura
    aceptar = true;
    return ResolverConfirmacion(Mando{.pulso = A});
  }
  if (c38.activo && !VueloCampana(dt)) return;
  if (accion != Accion::Ninguna) {
    if (m.Horizontal() || m.Vertical() || (m.pulso & (A | B))) b3::SonidoMenu(m.pulso & B ? 5 : m.pulso & A ? 3 : 2);
    return ResolverConfirmacion(m);
  }
  const bool fotos = c38.activo && c38.capturas;
  if (fotos && !c38.recorrido) {
    c38.recorrido = 1;
    return Ir(P::Pausa);
  }
  if (fotos && c38.recorrido == 5 && sim.AliadoParaSenzu() >= 0) {
    c38.recorrido = 6;
    REXLOG_INFO("dbz3 another_road: c38 captura senzu");
    espera_bot = 12.f;
    return Confirmar(Accion::Senzu);
  }
  // El modelo del recién llegado puede tardar: no gastar su escena mientras carga.
  refuerzo_s = sim.Refuerzo() < 0 ? 0 : refuerzo_s + dt;
  if (refuerzo_s > 0 && !piloto_animado && refuerzo_s < 1.5f) return;
  if (fotos && !c38.paso.foto_refuerzo && refuerzo_s > .7f) {
    c38.paso.foto_refuerzo = true;
    REXLOG_INFO("dbz3 another_road: c38 captura refuerzo_m{}", sim.MisionId());
    espera_bot = 12.f;
    return;
  }
  if (rueda) {
    int delta = m.Horizontal() ? m.Horizontal() : m.Vertical();
    orden = (orden + delta + 5) % 5;
    if (m.pulso & LT) aliado = SiguienteAliado(Vista(*this), aliado);
    if (m.pulso & B)
      rueda = false;
    else if (m.pulso & (LB | A)) {
      pendientes |= LB;
      rueda = false;
    }
  } else if (m.pulso & LB) {
    rueda = true;
    aliado = SiguienteAliado(Vista(*this), -1);
  } else {
    pendientes |= m.pulso & kAcciones;
    if ((m.pulso & X) && !smoke) {  // SB2 pregunta antes de dar la semilla
      pendientes &= ~X;
      if (sim.AliadoParaSenzu() >= 0) return Confirmar(Accion::Senzu);
    }
  }

  // No perder flancos a 120/144 Hz ni repetirlos al recuperar varios ticks.
  acumulador = std::min(acumulador + std::max(0.f, dt), kMaxPasos * kDt);
  if (c38.activo && !(c38.capturas && sim.EscenaDeCierre())) acumulador = kPasosCampana * kDt;
  while (acumulador >= kDt) {
    acumulador -= kDt;
    EntradaMapa in;
    if (!rueda) {
      in.dir_x = m.x;
      in.dir_z = m.z;
      in.girar_yaw = -m.giro;  // el eje de avance de la cámara es -Z
      in.dash = m.dash;
    }
    in.radar = pendientes & Y;
    in.transferir_senzu = pendientes & X;
    in.cambiar_foco_aliado = pendientes & LT;
    in.lt_pilota = REXCVAR_GET(dbz3_ar_lt_pilota);
    const bool senzu_real = in.transferir_senzu;
    const bool lt_real = in.cambiar_foco_aliado;  // la prueba smoke conserva el LT del jugador (el resto lo lleva el bot)
    in.cambiar_foco_enemigo = pendientes & RT;
    in.cambiar_camara = pendientes & RB;
    in.alternar_hud_enemigos = pendientes & Back;
    in.alternar_hud_completo = pendientes & Hud;
    in.aplicar_orden = pendientes & LB;
    in.aliado_orden = aliado;
    in.orden = render::OrdenAliadoVista(orden);
    pendientes = 0;
    if (smoke) {
      auto tick = sim.Ticks();
      if (tick < 120) {
        // Arco corto lejos del jefe antes de la intercepción.
        in.dir_x = tick < 60 ? .6f : -.6f;
        in.dir_z = -.8f;
        in.dash = true;
        in.radar = tick == 87;
      } else {
        in = sim.SugerirEntradaBot();
        static const char* vuelo = std::getenv("DBZ3_TEST_AR_VUELO");
        if (vuelo && *vuelo == '2' && !c38.activo) {
          // Lámina: un tramo de cada estado, y luego el bot frena al acercarse para ver al rival de cerca.
          static constexpr struct { uint32_t fin; const char* nombre; float x, z; bool dash; } kTramos[] = {
              {210, "crucero", 0, -.8f, false}, {300, "acometida", 0, -.8f, true}, {360, "giro", 1, -.8f, false},
              {420, "crucero2", 0, -.8f, false}, {480, "frenado", 0, 0, false}};
          const char* estado = nullptr;
          for (const auto& t : kTramos)
            if (tick < t.fin) {
              in = {};
              in.dir_x = t.x, in.dir_z = t.z, in.dash = t.dash;
              estado = t.nombre;
              break;
            }
          if (!estado) {
            const auto v = Vista(*this);
            float cerca = 1e9f;
            for (const auto& u : v.unidades)
              if (u.bando >= 2 && u.hp > 0) cerca = std::min(cerca, std::hypot(u.x - v.jugador_x, u.y - v.jugador_y));
            estado = cerca < 160 ? "cerca" : "busca";
            if (cerca < 160) in.dash = false;
          }
          static std::string ultimo;
          if (ultimo != estado) {
            ultimo = estado;
            REXLOG_INFO("dbz3 another_road: lamina estado={} tick={}", ultimo, tick);
          }
        }
      }
      if (c38.activo) in = EntradaCampana();
      in.transferir_senzu |= senzu_real;
      in.cambiar_foco_aliado = lt_real;
      in.lt_pilota = REXCVAR_GET(dbz3_ar_lt_pilota);
    }
    const int bolas = sim.Resumen().bolas_aliadas;
    sim.Paso(in);
    if (smoke && lt_real) {
      const auto v = Vista(*this);
      const bool ok = v.foco_aliado_idx >= 0 && size_t(v.foco_aliado_idx) < v.unidades.size();
      REXLOG_INFO("dbz3 another_road: LT modo={} piloto={} foco_aliado={}", in.lt_pilota ? "pilota" : "foco", sim.ClavePiloto(),
                  ok ? v.unidades[v.foco_aliado_idx].clave : std::string("-"));
    }
    if (sim.Resumen().bolas_aliadas > bolas) {
      recoger_s = .7f;
      sonido::Tocar(sonido::Recogida, .8f);
    }
    if (in.transferir_senzu) {
      auto vista = Vista(*this);
      if (std::any_of(vista.fx.begin(), vista.fx.end(),
                      [](auto& f) { return f.tipo == render::TipoFxVista::Cura && f.t == 0; }))
        semilla_s = .7f;
    }
    if (smoke && in.radar && sim.RadarRecienPulsado()) radar_probado = true;
    if (sim.Terminada()) return FinalizarMision();
    if (sim.SolicitudActual().pendiente) {
      if (c38.activo && DueloSinteticoCampana()) {
        if (pantalla != P::Mapa) return;  // carta o cierre: el duelo ya paso por ResolverDuelo
        if (sim.Terminada()) return FinalizarMision();
        continue;
      }
      rueda = false;
      const auto id = sim.SolicitudActual().rival_clave;
      if (smoke) REXLOG_INFO("dbz3 another_road: contacto mapa propio mision={} rival={}", Nodo().mision_id, id);
      std::string escena_id = "duelo_" + id;
      if (cat.BuscarDialogo(escena_id)) return Dialogo(escena_id, P::Duelo);
      return Chocar();
    }
  }
}

void Interfaz::DibujarMapa(const ImGuiIO& io, ImDrawList* dl) {
  auto v = Vista(*this);
  const auto* m = cat.BuscarMision(sim.MisionId());
  if (v.jugador_b3_id >= 0 && GraficosDisponiblesAR() && (pantalla == P::InicioCampo || !piloto_animado)) {
    // El banco de vuelo y la malla se leen por separado. Dar prioridad al piloto en el barrido.
    pasarela::nave::AltoVueloAR(v.jugador_b3_id, v.jugador_b3_forma);
  }
  // Retrato y luchador por clave y forma (el traje sale de ellas). Medio segundo basta para no repetir la
  // búsqueda en cada cuadro y queda lejos de los 180 cuadros tras los que se retira un retrato sin uso.
  struct Resuelto { retratos::Retrato retrato; b3::ResolucionLuchador luchador; double hasta = 0; int cuadro = 0; };
  static std::map<std::pair<std::string, int>, Resuelto> resueltos;
  static unsigned generacion = 0;
  if (generacion != GeneracionAR()) resueltos.clear(), generacion = GeneracionAR();
  for (auto& a : v.unidades) {
    auto& guardado = resueltos[{a.clave, a.forma_ar}];
    const double ahora = ImGui::GetTime();
    if (ahora >= guardado.hasta || ImGui::GetFrameCount() - guardado.cuadro > 120)
      guardado = {retratos::Cara(a.clave.c_str(), retratos::ParaAR(a.clave, a.forma_ar)),
                  b3::ResolverLuchador(a.clave.c_str(), a.forma_ar), ahora + .5, ImGui::GetFrameCount()};
    const auto& f = guardado.retrato;
    a.retrato = f;
    if (f.iniciales) a.iniciales = f.iniciales;
    if (!a.color_acento) a.color_acento = f.color;
    if (!a.bando || a.hp <= 0 || !b3::TieneFichaB3(a.clave)) continue;
    const auto& r = guardado.luchador;
    if (TieneBancoVuelo(r.vuelo)) {
      a.b3_id = r.vuelo;
      a.b3_forma = r.forma;
    }
  }
  if (pantalla == P::Mapa && v.refuerzo >= 0) {
    // La cámara va con el recién llegado: ocupa el sitio del piloto, de cara, y el marcador se retira.
    for (auto& a : v.unidades) {
      if (a.id != v.refuerzo) {
        if (!a.bando) a.bando = 1;
        continue;
      }
      a.bando = 0;
      v.cam_x = v.jugador_x = a.x;
      v.cam_y = v.jugador_y = a.y;
      v.jugador_b3_id = a.b3_id;
      v.jugador_b3_forma = a.b3_forma;
      v.jugador_b3_clip = 0;
      v.clip_anterior = -1;
      v.tiempo_clip = v.refuerzo_s;
      v.jugador_giro = v.cam_yaw - .35f;
      v.jugador_inclinacion = 0;
    }
    v.mostrar_hud_completo = v.mostrar_ayuda = false;
    v.aviso_comlink.clear();  // el aviso y su sonido, al volver
  }
  if (!v.aviso_hablante.empty() && v.aviso_hablante != "nar") {
    // Dos unidades con la misma clave y distinta forma dan -2: vale la cara base, nunca un hueco.
    const int forma = std::max(0, sim.FormaDeUnidad(v.aviso_hablante));
    v.aviso_retrato = retratos::Cara(v.aviso_hablante.c_str(), retratos::ParaAR(v.aviso_hablante, forma));
  }
  // El rótulo enseña el nombre, no la clave de los datos. Los avisos de ciudad no los dice nadie.
  if (const auto* p = cat.BuscarPersonaje(v.aviso_hablante)) v.aviso_hablante = L(p->nombre_es, p->nombre_en);
  else if (v.aviso_hablante == "nar") v.aviso_hablante = "Radar";
  v.orden_rueda_abierta = rueda;
  v.orden_sel = orden;
  if (rueda) v.aliado_objetivo_sel = aliado;
  v.pausa = pantalla == P::Pausa || pantalla == P::Resultado || pantalla == P::Recompensa;
  if (pantalla != P::Mapa) {
    v.mostrar_ayuda = false;
    if (pantalla != P::Dialogo || escena != &escena_cierre)  // SB2 no esconde el marcador al cerrar
      v.mostrar_hud_completo = false;
    v.aviso_comlink.clear();
  }
  float paneo = 0;
  if (pantalla == P::InicioCampo && edad < IntroS()) {
    float k = 1 - edad / IntroS();
    paneo = k * k * (3 - 2 * k);
    if (!v.ciudades.empty()) {
      auto& c = v.ciudades.front();
      v.cam_x += (c.x - v.cam_x) * paneo;
      v.cam_y += (c.y - v.cam_y) * paneo;
    }
    v.cam_yaw += 1.3f * paneo;
    // Abrir el plano sobre el poblado y recuperar el encuadre del piloto al salir.
    v.zoom = std::lerp(v.zoom, .85f, paneo);
  }
  // Al alejar la cámara, compensar la menor focal para que el horizonte
  // siga en el tercio superior. Sólo cambia la vista, nunca el rumbo de SimMapa.
  v.cam_pitch += .04f * std::clamp((1.f - v.zoom) / .15f, 0.f, 1.f);
  // Las muestras de vuelo cambian el mapa sin cambiar el nodo del selector.
  render::EstadoCampo estado;
  estado.oscuro = m && m->cielo_oscuro;
  estado.ocaso = m && m->capitulo >= 6;
  estado.mapa_pausa = pantalla == P::Pausa;
  estado.cursor = cursor_ciudad;
  estado.paneo = paneo;
  estado.flash = recoger_s;
  estado.semilla = semilla_s;
  if (pantalla == P::Duelo && choque) {
    estado.choque = edad;
    const auto rival = sim.SolicitudActual().rival_clave;
    for (size_t i = 0; i < v.unidades.size(); ++i)
      if (v.unidades[i].bando >= 2 && v.unidades[i].clave == rival) estado.rival = int(i);
    // Un poco antes del pico: abrir la salida de audio tarda unas centésimas.
    if (!choque_sonado && edad >= kChoquePico - .05f) {
      choque_sonado = true;
      sonido::Tocar(sonido::Choque, .9f);
    }
  }
  if (pantalla == P::Mapa) {
    const bool dash = std::any_of(v.unidades.begin(), v.unidades.end(),
                                  [](const auto& u) { return !u.bando && u.volando_rapido; });
    if (dash && !dash_oido) sonido::Tocar(sonido::Acometida, .6f);
    dash_oido = dash;
    if (!v.aviso_comlink.empty() && v.aviso_comlink != aviso_oido) sonido::Tocar(sonido::Aviso, .5f);
    aviso_oido = v.aviso_comlink;
    // SB2 también suena al empezar y acabar un combate entre aliados, al cambiar de foco y al herir una ciudad.
    if (v.batallas_curso.size() != batallas_oidas)
      sonido::Tocar(v.batallas_curso.size() > batallas_oidas ? sonido::Impacto : sonido::Choque, .35f);
    batallas_oidas = v.batallas_curso.size();
    if ((foco_rival_oido != -2 && v.foco_enemigo_idx >= 0 && v.foco_enemigo_idx != foco_rival_oido) ||
        (foco_aliado_oido != -2 && v.foco_aliado_idx >= 0 && v.foco_aliado_idx != foco_aliado_oido))
      sonido::Tocar(sonido::Foco, .8f);
    foco_rival_oido = v.foco_enemigo_idx;
    foco_aliado_oido = v.foco_aliado_idx;
    float salud = 0;
    for (const auto& c : v.ciudades) salud += c.hp;
    if (salud < ciudades_oidas && ImGui::GetTime() - golpe_oido > .5) {  // una ráfaga son seis golpes muy seguidos
      golpe_oido = ImGui::GetTime();
      sonido::Tocar(sonido::Explosion, .3f);
    }
    ciudades_oidas = salud;
    // El banco no trae este sonido en bucle: se repite al apagarse mientras el piloto se cura.
    static double cura_oida = -9;
    const bool cura = std::any_of(v.unidades.begin(), v.unidades.end(), [](const auto& u) { return !u.bando && u.curando; });
    if (!cura) cura_oida = -9;
    else if (ImGui::GetTime() - cura_oida > 1.9) {
      cura_oida = ImGui::GetTime();
      sonido::Tocar(sonido::Curacion, .35f);
      static int foto = 0;  // la segunda pulsación: el efecto ya está a la vista
      if (c38.activo && c38.capturas && ++foto == 2) {
        REXLOG_INFO("dbz3 another_road: c38 captura curacion");
        espera_bot = 12.f;
      }
    }
  }
  piloto_animado = render::DibujarMapaTactico(io, dl, v, float(ImGui::GetTime()), estado);
}

}  // namespace dbz3::another_road
