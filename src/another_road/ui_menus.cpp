// SPDX-License-Identifier: MIT
#include "estilo_b3.h"
#include "../ps2_modelo.h"
#include "portada_valle.inl"
#include "cartas_ui.h"
#include "ui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string_view>
#include <rex/logging.h>
#include <rex/cvar.h>

#include "../escenarios.h"
#include "../heroe_escena3d.h"
#include "../heroe_tandas.h"
#include "../launcher/ui_kit.h"
#include "../launcher/settings.h"
#include "../ingame/game_style.h"
#include "../ingame/hub_panel.h"
#include "entrada.h"
#include "guardado.h"
#include "puente_b3.h"
#include "retratos.h"
#include "charla3d.h"
#include "fondo_dialogo.h"
#include "chrome_afs.h"
#include "mapa_render.h"
#include "sonido_mapa.h"
#include "trunks20.h"
#include "vuelo_b3.h"

REXCVAR_DECLARE(bool, dbz3_window_focused);
REXCVAR_DEFINE_BOOL(dbz3_ar_cartas_detalle, true, "DBZ3/Mods",
                    "Another Road: inventario y premios efectivos de cartas (ON por defecto, paridad SB2).");
REXCVAR_DEFINE_BOOL(dbz3_ar_estacion_sur, true, "DBZ3/Mods",
                    "Another Road: fondo panorámico de Estación Sur en las dos escenas del primer interludio.");
REXCVAR_DEFINE_BOOL(dbz3_ar_plantilla_equipo, true, "DBZ3/Mods",
                    "Another Road: limitar la edición de equipo a las plazas y personajes de la misión.");

namespace dbz3::vuelo_du::nativo::escena {   // heroe_escena_nativa.inl
void PedirMenu(std::shared_ptr<const heroe_escena3d::NatEscena> e, std::shared_ptr<const std::vector<uint8_t>> amb, float dx, float dy, bool cabeza);
bool MenuVivo();
bool CharlaLista(int version);
}
REXCVAR_DEFINE_BOOL(dbz3_ar_charla_motor, true, "DBZ3/Mods", "Another Road: whoever speaks is drawn by the game engine, as in battle");

namespace dbz3::ingame::style {
Imagen ImagenFondo(const ImGuiIO&);
std::vector<std::pair<const char*, const char*>> OrdenBotones(const std::vector<std::pair<const char*, const char*>>&);

// Sobrecarga privada de AR. Se mide el texto final para que no salten palabras
// ni cambien el cuerpo y el centro del diálogo mientras aparecen los caracteres.
static void Speech(ImDrawList* dl, ImVec2 p0, ImVec2 p1, float s, const std::string& texto, float pico,
                   size_t visibles, float cuerpo = 40.f) {
  auto* font = launcher::ui::GetFonts().speech;
  if (!font) font = ImGui::GetFont();
  float size = cuerpo * s;
  // Reserva simétrica para que el botón de avance no tape la última línea.
  const float ancho = p1.x - p0.x - 208 * s;
  auto medir = [&] { return font->CalcTextSizeA(size, 1e6f, ancho, texto.c_str()); };
  auto dim = medir();
  // El borde inferior es fijo. Solo crece hacia arriba si lo exige la traducción.
  p0.y = std::min(p0.y, p1.y - std::min(336.f * s, dim.y + 36 * s));
  Speech(dl, p0, p1, s, "", pico);
  while (dim.y > p1.y - p0.y - 36 * s && size > 18 * s) {
    size *= .94f;
    dim = medir();
  }
  ImVec2 pos{(p0.x + p1.x - dim.x) * .5f, (p0.y + p1.y - dim.y) * .5f};
  const char* inicio = texto.data();
  const char* fin = inicio + texto.size();
  const char* corte = inicio + std::min(visibles, texto.size());
  dl->PushClipRect(p0, p1, true);
  while (inicio < corte) {
    const char* hasta = font->CalcWordWrapPosition(size, inicio, fin, ancho);
    hasta = std::find(inicio, hasta, '\n');
    const float linea = font->CalcTextSizeA(size, 1e6f, 0.f, inicio, hasta).x;
    pos.x = (p0.x + p1.x - linea) * .5f;
    dl->AddText(font, size, pos, IM_COL32(19, 34, 55, 255), inicio, std::min(hasta, corte));
    pos.y += size;
    while (hasta < fin && (*hasta == ' ' || *hasta == '\t')) ++hasta;
    if (hasta < fin && *hasta == '\n') ++hasta;
    if (hasta <= inicio) break;
    inicio = hasta;
  }
  dl->PopClipRect();
}
}

namespace dbz3::another_road {
// Sin id, comprobar si la rueda ofrece al menos un cambio efectivo.
bool OpcionRuedaAR(const Interfaz& u, int id, std::array<std::string, 3>* resultado) {
  const auto* m = u.mision_equipo;
  const bool post = m && u.PostJuego();
  if (u.tablero || u.fila >= u.Plazas() || (m && !PuedeCambiar(*m, u.miembro))) return false;
  bool actual = false;
  for (const auto& p : u.cat.personajes) {
    const auto& clave = p.clave;
    if ((id < 0 && clave == u.Clave()) || !b3::TieneFichaB3(clave) || (m && !Elegible(*m, clave, post))) continue;
    std::array<std::string, 3> eq;
    if (!ProponerEquipo(u.partida, m, post, u.miembro, clave, eq)) continue;
    const auto f = b3::ResolverLuchador(clave.c_str(), 0);
    if (!f.Disponible() || (id >= 0 && (f.es_mod ? f.proveedor : f.id_b3) != id)) continue;
    if (resultado) *resultado = eq;
    // Los dos Trunks comparten casilla: volver a elegirla pasa del uno al otro.
    if (clave != u.Clave()) return true;
    actual = true;
  }
  if (actual && resultado) *resultado = u.partida.Equipo();
  return actual;
}

int OtraFormaAR(const Interfaz& u) {
  const auto* m = u.mision_equipo;
  if (!m || u.tablero || u.fila >= u.Plazas() || !PuedeCambiar(*m, u.miembro)) return -1;
  const int actual = u.FormaEquipo();
  if (actual < 0) return -1;
  for (int paso = 1; paso < 8; ++paso) {
    const int f = (actual + paso) % 8;
    if (FormaPermitida(u.cat, u.partida, *m, u.miembro, u.Clave(), f) == f &&
        b3::ResolverLuchador(u.Clave().c_str(), f).Disponible()) return f;
  }
  return -1;
}

namespace eb = estilo_b3;
namespace dlg = dialogo;
namespace cu = cartas_ui;
namespace {
namespace st = ingame::style;
using P = Pantalla;
using S = Sprite;
using std::string;
using std::to_string;

int Ciclo(int i, int n) {
  return n ? (i + n) % n : 0;
}

int IdiomaCartas() { return settings::UiLanguage(); }

cu::Estado EstadoCarta(const Interfaz& u, const DefCarta& carta) {
  return cu::EstadoVenta(carta.precio_tienda, u.partida.EnTienda(carta), u.partida.Stock(carta), u.partida.Zenies());
}

bool EsCartaNueva(const Interfaz& u, const DefCarta& carta) {
  return u.compra_nueva == carta.id || (u.carta_nueva && u.carta_elegida == carta.id) ||
      std::find(u.nuevas_cartas.begin(), u.nuevas_cartas.end(), carta.id) != u.nuevas_cartas.end();
}

void CambiarPestanaCartas(Interfaz& u, int pestana) {
  if (u.pestana == pestana) return;
  u.pestana = pestana;
  u.fila = 0;
  u.compra_nueva.clear();
  u.RegistrarAlbum();
}

void CambiarFiltroCartas(Interfaz& u, int filtro) {
  if (u.filtro_tienda == filtro) return;
  const auto anterior = u.Album();
  const auto* elegida = anterior[std::clamp(u.fila, 0, int(anterior.size()) - 1)];
  u.filtro_tienda = filtro;
  b3::SonidoMenu(2);
  const auto nueva = u.Album();
  const auto pos = std::find(nueva.begin(), nueva.end(), elegida);
  u.fila = pos == nueva.end() ? 0 : int(pos - nueva.begin());
}

int MoverNodo(const DefCapitulo& c, int actual, int dx, int dy) {
  const auto& origen = c.nodos[actual];
  float mejor = 1e9f;
  int elegido = actual;
  for (int i = 0; i < int(c.nodos.size()); ++i) {
    const auto& n = c.nodos[i];
    int x = n.columna - origen.columna, y = n.fila - origen.fila;
    int avance = x * dx + y * dy;
    if (avance <= 0) continue;
    float coste = float(avance + 2 * std::abs(y * dx - x * dy));
    if (coste < mejor) mejor = coste, elegido = i;
  }
  return elegido;
}

// «Capítulo 1: Título» -> «Título», para las listas que ya ponen el número.
string SinNumero(const string& s) {
  const auto p = s.find(": ");
  return p == string::npos ? s : s.substr(p + 2);
}
string Nombre(const Interfaz& u, const string& clave) {
  auto* p = u.cat.BuscarPersonaje(clave);
  return p ? u.L(p->nombre_es, p->nombre_en) : clave;
}
}  // namespace

void Interfaz::Iniciar(bool prueba) {
  smoke = prueba;
  es = string(hub::Tr({"es", "en"})) == "es";
  archivo = b3::RutaGuardado();
  if (smoke) archivo.replace_filename("another_road_smoke.toml");
  string err;
  if (!CargarCatalogo(b3::RutaRecursos(), &cat, &err)) {
    REXLOG_ERROR("dbz3 another_road: catálogo no disponible {}", err);
    return Fallar(L("Faltan datos de Another Road o están dañados. Revisa res/another_road. B para volver.",
                    "Another Road data is missing or damaged. Check res/another_road. Press B to return."));
  }
  b3::LeerProveedores();
  if (!cat.BuscarCapitulo(1) || cat.BuscarCapitulo(1)->nodos.empty())
    return Fallar(L("Falta el capítulo inicial", "Missing first chapter"));
  std::error_code ec;
  const char* extra = prueba && CartasDetalle() ? std::getenv("DBZ3_TEST_AR_EXTRA") : nullptr;
  const bool cargar = extra && std::string_view(extra) == "persistencia";
  if (cargar && !std::filesystem::exists(archivo, ec)) return Fallar("smoke: falta partida de prueba");
  auto copia = archivo;
  copia += ".bak";
  bool avisar = false;
  if ((!prueba || cargar) && (std::filesystem::exists(archivo, ec) || std::filesystem::exists(copia, ec))) {
    guardado = CargarCampanaArchivo(archivo, cat, &partida, &err);
    if (guardado && CartasDetalle()) RegistrarPartida("cargada");
    if (guardado)
      REXLOG_INFO("dbz3 another_road: partida cargada defensa_ciudad={}", partida.DefensaCiudad().size());
    if (!guardado && std::filesystem::exists(archivo, ec))  // no se pudo ni apartar: no arriesgar el archivo
      return Fallar(L("No se puede leer la partida. Cierra el juego y vuelve a probar. B para volver.",
                      "The save can't be read. Close the game and try again. Press B to return."));
    if (!err.empty()) REXLOG_WARN("dbz3 another_road: partida con daños cargada={} {}", guardado, err);
    avisar = !err.empty();
  }
  Ir(P::Titulo);
  if (avisar) {
    Avisar(guardado ? L("Partida incompleta: se ha recuperado lo posible", "Incomplete save: recovered what was possible")
                    : L("No se pudo cargar la partida: guardada aparte (.roto)", "Save couldn't be loaded: kept aside (.roto)"));
    aviso_s = 8.f;
  }
}

void Interfaz::AbrirEquipo(bool informe) {
  desde_informe = informe;
  desde_pausa = false;
  mision_equipo = REXCVAR_GET(dbz3_ar_plantilla_equipo) ? Mision() : nullptr;
  // El prólogo solo conduce a una misión. Si hay bifurcación, aún no hay misión elegida.
  if (!mision_equipo && !informe && REXCVAR_GET(dbz3_ar_plantilla_equipo) && Nodo().siguientes.size() == 1) {
    for (const auto& n : cat.BuscarCapitulo(cap)->nodos)
      if (n.id == Nodo().siguientes.front() && n.mision_id > 0) mision_equipo = cat.BuscarMision(n.mision_id);
  }
  if (mision_equipo) {
    auto eq = ResolverEquipo(cat, partida, *mision_equipo, partida.Equipo());
    if (eq != partida.Equipo()) cambios = true;
    partida.SetEquipo(eq);
    REXLOG_INFO("dbz3 another_road: equipo_plantilla mision={} plazas={} piloto={}", mision_equipo->id, Plazas(), eq[0]);
  }
  tablero = false;
  miembro = 0;
  slot = 4;
  Ir(P::Equipo);
}

void Interfaz::Ir(P p, int seleccion) {
  if (p == P::Fases && !partida.OfertaCarta().empty()) {
    // Se cerró el juego en plena elección: las mismas cartas esperan aquí.
    oferta_suelta = true;
    p = P::ElegirCarta;
  }
  elegida_en = salida_carta = -1.f;
  pantalla = p;
  comparacion = {};
  linea_completa = false;
  salida_dialogo = -1.f;
  accion = Accion::Ninguna;
  fila = seleccion;
  paso_sonado = 0;
  edad = 0;
  foto = false;
  if (c38.Rapida() && p == P::Dialogo) {
    c38.busto = false;
    c38.paso.linea.clear();
    c38.paso.contada.clear();
  }
  acumulador = 0;
  pendientes = 0;
  if (p != P::Dialogo) escena_montada = nullptr;
  else if (escena != escena_montada) escena_montada = escena, montaje = 0;
}

namespace motor = dbz3::vuelo_du::nativo::escena;
// La conversación, pintada por el motor del juego detrás de la interfaz. Con el mapa de vuelo debajo no puede: ahí sigue charla3d.
struct CharlaMotor {
  int version = 0;     // la de esta escena; 0: no la pinta el motor
  float velo = 1;      // lo que queda del fondo dibujado
  bool Lista() const { return version && motor::CharlaLista(version); }
};
CharlaMotor g_charla;

bool CharlaEnMotor() { return g_charla.Lista(); }
// Lo que no pinta el motor queda en el registro, una vez por escena.
void CharlaReserva(const string& escena, const char* motivo) {
  static string ultima;
  if (std::exchange(ultima, escena + motivo) != escena + motivo) REXLOG_WARN("dbz3 another_road: charla {} con el dibujante propio: {}", escena, motivo);
}

// El luchador que habla: identidad, traje y forma con que lo pide un combate.
bool FiguraMotor(heroe_escena3d::NatFig& f, const string& clave, const retratos::Variante& v) {
  f.charla.si = true, f.traje = f.forma = 0;
  if (clave == "bab") return (f.id = b3::ProveedorDialogo(clave)) >= 0;
  const auto r = b3::ResolverLuchador(clave.c_str(), std::max(v.forma, 0));
  f.id = r.es_mod ? r.proveedor : r.id_b3, f.forma = std::max(r.forma, 0);
  if (r.es_mod) return f.id >= 0;
  if (clave == "trf") f.traje = r.traje;   // armadura y pelo corto si está su traje
  else if (v.traje == "armadura") f.traje = trunks20::Traje();
  else if (v.traje.size() > 1 && v.traje[0] == 't') f.traje = std::atoi(v.traje.c_str() + 1);
  return f.id >= 0;
}

// Sin nadie a medio preparar: el diálogo no se abre hasta tener en memoria a todos los que salen. Pasado el tope, sale el retrato.
bool Interfaz::Montando(float dt) {
  if (pantalla != P::Dialogo || montaje < 0 || !escena) return false;
  if (REXCVAR_GET(dbz3_ar_charla_motor) && motor::MenuVivo() && (g_charla.version || !montaje) && montaje < 2.5f) {   // el motor tarda menos de un segundo; si no puede, el dibujante de siempre
    montaje += dt;
    if (g_charla.Lista()) montaje = -1;
    else if (montaje >= 2.5f) CharlaReserva(escena->id, "el motor no la tuvo a tiempo");
    return montaje >= 0;
  }
  bool lista = true;
  const auto pedir = [&](const auto& e) {
    for (const auto& l : e.lineas)
      if (dlg::Visible(l.hablante)) lista &= charla3d::Adelantar(l.hablante, retratos::ParaDialogo(*this, l.hablante), true);
  };
  pedir(*escena);
  if (interludio && escena->id == Nodo().dialogo_fin)
    if (const auto* previa = cat.BuscarDialogo(Nodo().dialogo_inicio)) pedir(*previa);
  montaje += dt;
  if (lista || g_charla.Lista() || montaje > 8.f) montaje = -1;
  return montaje >= 0;
}

void Interfaz::Avisar(string texto, int suena) {
  b3::SonidoMenu(suena);
  aviso = std::move(texto);
  aviso_s = 2.5f;
}

void Interfaz::Fallar(string texto) {
  aviso = std::move(texto);
  REXLOG_ERROR("dbz3 another_road: error {}", aviso);
  b3::SonidoMenu(5);
  Ir(P::Error);
}

bool Interfaz::Guardar() {
  string err;
  guardado_ok = GuardarCampanaArchivo(partida, archivo, &err);
  if (guardado_ok) {
    guardado = true;
    cambios = false;
    if (CartasDetalle()) RegistrarPartida("guardada");
    b3::MostrarGuardando();
  } else {
    REXLOG_ERROR("dbz3 another_road: error guardando {}", err);
    Avisar(L("No se pudo guardar", "Save failed"));
  }
  return guardado_ok;
}

void Interfaz::ElegirCapitulo(int numero) {
  const auto* c = cat.BuscarCapitulo(numero);
  if (!c || c->nodos.empty() || numero > partida.CapituloMax()) return;
  cap = numero;
  nodo = 0;
  for (int i = 0; i < int(c->nodos.size()); ++i) {
    int id = c->nodos[i].id;
    if (!partida.NodoDisponible(cap, id)) continue;
    nodo = i;
    if (!partida.NodoSuperado(cap, id)) break;
  }
}

void Interfaz::Dialogo(const string& id, P despues) {
  destino = despues;
  escena = id.empty() ? nullptr : cat.BuscarDialogo(id);
  if (escena && !escena->lineas.empty()) {
    // El catálogo actual sólo tiene voces de personaje. El texto introductorio
    // de cada capítulo es su descripción localizada, anterior al primer turno.
    bool inicio = Nodo().id == 0 && id == Nodo().dialogo_inicio && despues != P::Duelo;
    Ir(inicio ? P::Narracion : P::Dialogo);
  } else
    FinDialogo();
}

void Interfaz::FinDialogo() {
  if (escena == &escena_cierre) {
    escena_cierre.lineas.clear();
    escena = nullptr;
    return TrasDuelo();
  }
  if (interludio && escena && escena->id == Nodo().dialogo_inicio && !Nodo().dialogo_fin.empty() &&
      Nodo().dialogo_fin != escena->id)
    return Dialogo(Nodo().dialogo_fin, P::Fases);
  const bool reglas = escena == &escena_reglas;
  escena = nullptr;
  if (reglas) return Ir(P::Mapa);
  if (interludio) {
    interludio = false;
    const int capitulos = partida.CapituloMax();
    partida.RegistrarInterludioVisto(cat, cap, Nodo().id);
    cambios = true;
    Guardar();
    if (Nodo().es_final && !cat.BuscarCapitulo(cap + 1)) {
      REXLOG_INFO("dbz3 another_road: final capítulo {} nodo {}", cap, Nodo().id);
      return Ir(P::Creditos);
    }
    ElegirCapitulo(partida.CapituloMax() > cap && Nodo().es_final ? cap + 1 : cap);
    if (partida.CapituloMax() > capitulos) {
      Avisar(string(L("¡Nuevo capítulo disponible!  Capítulo ", "New chapter available!  Chapter ")) + to_string(partida.CapituloMax()), 3);
      aviso_s = 4.f;
      REXLOG_INFO("dbz3 another_road: capitulo nuevo {}", partida.CapituloMax());
    }
  } else if (destino == P::Fases) {
    // Solo ahora se puede cambiar de nodo. El epílogo aún usa el paisaje de la misión.
    ElegirCapitulo(cap);
  }
  if (destino == P::Mapa) return IniciarMapa();
  if (destino == P::Duelo) return Chocar();
  Ir(destino);
}

void Interfaz::RegistrarPartida(const char* accion) const {
  REXLOG_INFO("dbz3 another_road: partida {} zenies={} cartas={} tableros={} nodos={}", accion, partida.Zenies(),
              partida.Inventario().size(), partida.Tableros().size(), partida.EstadosNodos().size());
}

void Interfaz::RegistrarAlbum() const {
  if (!CartasDetalle()) return;
  int copias = 0;
  for (const auto& par : partida.Inventario()) copias += par.second;
  REXLOG_INFO("dbz3 another_road: cartas abiertas pestana={} total={} copias={}", pestana, Album().size(), copias);
  if (pestana == 3) {
    int enVenta = 0;
    for (const auto& c : cat.cartas) enVenta += partida.Stock(c) > 0;
    REXLOG_INFO("dbz3 another_road: tienda surtido cap={} cartas={} bloqueadas={}", partida.CapituloMax(),
                enVenta, cat.cartas.size() - enVenta);
  }
}

bool Interfaz::CartasDetalle() const {
  return REXCVAR_GET(dbz3_ar_cartas_detalle);
}

const std::vector<std::string>& Interfaz::PremiosCartas() const {
  return CartasDetalle() ? cartas_recibidas : sim.Resumen().cartas_ganadas;
}

std::vector<const DefCarta*> Interfaz::Album() const {
  std::vector<const DefCarta*> v;
  if (pestana != 3) v.push_back(nullptr);
  for (const auto& c : cat.cartas) {
    const bool visible = pestana == 3 ? cu::Incluida(filtro_tienda, partida.EnTienda(c), partida.CopiasTotales(c.id))
                                      : int(c.categoria) == pestana;
    if (visible) v.push_back(&c);
  }
  v.push_back(nullptr);  // la última fila de cada pestaña abre una ranura
  return v;
}

const string& Interfaz::TextoActual() const {
  if (pantalla == P::Narracion) {
    const auto& c = *cat.BuscarCapitulo(cap);
    return L(c.desc_es, c.desc_en);
  }
  const auto& l = escena->lineas[fila];
  return L(l.texto_es, l.texto_en);
}

size_t Interfaz::BytesVisibles() const {
  const auto& texto = TextoActual();
  if (linea_completa) return texto.size();
  if (pantalla == P::Narracion) return dlg::Prefijo(texto, edad, {}, true);
  return dlg::Prefijo(texto, edad, escena->lineas[fila].expresion, fila == 0);
}

void Interfaz::Confirmar(Accion tipo, int ranura, const DefCarta* carta) {
  if (tipo == Accion::Abrir && ranura < 0) return Avisar(cu::Tr(IdiomaCartas(), cu::TodasAbiertas));
  const int precio = carta ? carta->precio_tienda : tipo == Accion::Abrir ? kPrecioRanura : 0;
  if (precio > partida.Zenies()) {
    if (CartasDetalle()) {
      if (carta) {
        REXLOG_INFO("dbz3 another_road: tienda sin saldo id={} precio={} zenies={}", carta->id, precio, partida.Zenies());
      } else {
        REXLOG_INFO("dbz3 another_road: ranura sin saldo personaje={} slot={} coste={} zenies={}", Clave(), ranura,
                    precio, partida.Zenies());
      }
    }
    return Avisar(cu::Tr(IdiomaCartas(), cu::SinSaldo));
  }
  aceptar = false;
  accion = tipo;
  compra_pendiente = carta;
  ranura_pendiente = ranura;
  aviso_s = 0;
}

void Interfaz::ResolverConfirmacion(const Mando& m) {
  if ((accion == Accion::Comprar || accion == Accion::Abrir) && m.Horizontal())
    aceptar = m.Horizontal() < 0;
  else if (m.Horizontal() || m.Vertical())
    aceptar = !aceptar;
  if (!(m.pulso & (A | B))) return;
  auto tipo = accion;
  accion = Accion::Ninguna;
  if (!aceptar || (m.pulso & B)) return;
  if (tipo == Accion::Comprar) {
    const auto& c = *compra_pendiente;
    const bool nueva = partida.Coleccion(c.indice) < 2 && !partida.CopiasTotales(c.id);
    if (!partida.ComprarCarta(cat, c.id)) return Avisar(cu::Tr(IdiomaCartas(), cu::CompraFallida));
    compra_nueva = nueva ? c.id : "";
    if (CartasDetalle())
      REXLOG_INFO("dbz3 another_road: tienda compra id={} precio={} zenies={} copias={}", c.id,
                  c.precio_tienda, partida.Zenies(), partida.CopiasTotales(c.id));
  } else if (tipo == Accion::Abrir) {
    if (!partida.DesbloquearRanura(Clave(), ranura_pendiente))
      return Avisar(cu::Tr(IdiomaCartas(), cu::RanuraFallida));
    if (CartasDetalle())
      REXLOG_INFO("dbz3 another_road: ranura desbloqueada personaje={} slot={} coste={} zenies={}",
                  Clave(), ranura_pendiente, kPrecioRanura, partida.Zenies());
    Avisar(string(cu::Tr(IdiomaCartas(), cu::RanuraAbierta)) + "  " + to_string(ranura_pendiente + 1), 3);
  } else if (tipo == Accion::Vaciar) {
    for (int i = 0; i < 9; ++i) partida.QuitarCarta(Clave(), i);
  } else if (tipo == Accion::Reiniciar) {
    return IniciarMapa();
  } else if (tipo == Accion::Salir) {
    return Ir(P::Fases);
  } else if (tipo == Accion::Senzu) {
    pendientes |= X;
    return;
  }
  cambios = true;
}

// Tiempos del resultado de SB2, en segundos: marco, RANGO, filas, letra, +Zenie, contador y espera.
namespace res {
constexpr float kMarco = .17f, kFilas = .75f, kLetra = 1.26f, kZenie = 1.93f, kCuenta = 2.26f, kFin = 2.76f, kSalida = .17f;
// Como SB2 (0889A1E0), marco, filas, letra, cuenta y total suenan distinto. En negativo, efectos de combate de B3.
constexpr std::pair<float, int> kSonidos[] = {{.17f, -sonido::Acometida}, {.75f, 2}, {.92f, 2}, {1.09f, 2},
                                              {1.46f, -sonido::Impacto}, {2.26f, 2},
                                              {2.34f, 2}, {2.43f, 2}, {2.51f, 2}, {2.6f, 2},  {2.68f, 2}, {2.76f, 3}};
}  // namespace res

void Interfaz::ProcesarMenu(const Mando& m) {
  unsigned b = m.pulso;
  // La salida también avanza en fotogramas sin pulsaciones. START conserva el salto inmediato.
  if (pantalla == P::Dialogo && salida_dialogo >= 0 && !(b & Start)) {
    if (edad - salida_dialogo >= (c38.Rapida() ? .06f : dlg::kSalida)) FinDialogo();
    return;
  }
  if (pantalla == P::BalanceDuelo || (pantalla == P::Resultado && sim.Resumen().victoria)) {
    if (salida_carta >= 0) {
      if (edad - salida_carta < (c38.Rapida() ? .06f : res::kSalida)) return;
      return pantalla == P::BalanceDuelo ? TrasDuelo() : TrasResultado();
    }
    int suena = 0;
    for (; paso_sonado < int(std::size(res::kSonidos)) && edad >= res::kSonidos[paso_sonado].first; ++paso_sonado)
      suena = res::kSonidos[paso_sonado].second;
    if (suena < 0) sonido::Tocar(sonido::Efecto(-suena), .5f);
    else if (suena) b3::SonidoMenu(suena);
    if (b & (A | B | Start)) {
      if (edad < res::kFin)
        edad = res::kFin;  // como SB2, el primer botón adelanta y el segundo sale
      else {
        salida_carta = edad;
        b3::SonidoMenu(3);
      }
    }
    return;
  }
  if (pantalla == P::Recompensa) {
    const int n = int(PremiosCartas().size());
    for (; paso_sonado < n && edad >= .3f * (paso_sonado + 1); ++paso_sonado) b3::SonidoMenu(3);
    if (b & (A | B | Start)) {
      if (paso_sonado < n)
        edad = .3f * n;
      else {
        b3::SonidoMenu(3);
        TrasResultado();
      }
    }
    return;
  }
  if (pantalla == P::ElegirCarta) {
    if (salida_carta >= 0) {
      if (edad - salida_carta < (c38.Rapida() ? .10f : .5f)) return;
      return oferta_suelta ? Ir(P::Fases) : TrasDuelo();
    }
    if (elegida_en >= 0) {
      if (!paso_sonado && edad - elegida_en >= .6f) b3::SonidoMenu(3), paso_sonado = 1;  // la carta queda a la vista
      if (edad - elegida_en >= (c38.Rapida() ? .20f : .75f) && (b & (A | B | Start))) salida_carta = edad;
      return;
    }
    // SB2: nueve huecos en zigzag; el cursor pasa también por los vacíos. Sin tiempo límite ni salida.
    const int paso = m.Vertical() + 2 * m.Horizontal();
    if (paso) {
      fila = Ciclo(fila + paso, 9);
      b3::SonidoMenu(2);
    }
    if ((b & A) && edad >= (c38.Rapida() ? .12f : .3f) && fila < int(partida.OfertaCarta().size())) {
      b3::SonidoMenu(3);
      TomarCarta();
    }
    return;
  }
  if (pantalla == P::Carga) {
    if (edad >= (c38.Rapida() ? .18f : .52f)) PedirDuelo();
    return;
  }
  if (pantalla == P::Duelo && choque) {
    if (b & (B | Start)) {
      choque = false;
      return Ir(P::Pausa);
    }
    if (edad < (c38.Rapida() ? .18f : kChoqueS)) return;
    choque = false;
    return Ir(P::Carga);
  }
  if (pantalla == P::InicioCampo || pantalla == P::FinCampo) {
    const bool inicio = pantalla == P::InicioCampo;
    if (inicio) {
      // Si sigue cargando, terminar el barrido antes de ceder el mando. El límite
      // y la omisión manual evitan dejar al jugador esperando si falta el modelo.
      const float salida = IntroS() + (piloto_animado ? 4.f : 5.f);
      if (edad >= salida || ((b & A) && (edad >= IntroS() + 1.f ||
                                         (c38.Rapida() && piloto_animado && edad >= .20f)))) {
        // SB2 explica las reglas sobre el mapa al empezar la primera misión.
        if (Nodo().mision_id != 1 || partida.NodoSuperado(cap, Nodo().id) || c38.activo) return Ir(P::Mapa);
        const auto* p = cat.BuscarPersonaje("trf");
        const auto es_ = p ? p->nombre_es : "Trunks", en_ = p ? p->nombre_en : "Trunks";
        escena_reglas = {};
        escena_reglas.id = "reglas";
        escena_reglas.lineas.push_back({"trf", es_, en_, "Si caen todas las ciudades, se acabó. ¡No me alejaré demasiado!",
                                        "If every city falls, it's over. I can't stray too far!", "enfadado"});
        escena_reglas.lineas.push_back({"trf", es_, en_, "Junto a una ciudad sin rivales, ella y yo nos recuperamos. Si toco a un rival, ¡a luchar!",
                                        "Near a city with no foes around, we both recover. If I touch a foe, we fight!", "normal"});
        escena = &escena_reglas;
        destino = P::Duelo;  // conserva el mapa detrás
        Ir(P::Dialogo);
      }
    } else if (edad >= 2.f || (b & Start) || (edad > (c38.Rapida() ? .17f : .4f) && (b & A))) Ir(P::Resultado);
    return;
  }
  if (!b || (pantalla == P::Fases && guardar_s > 0)) return;
  int dx = m.Horizontal(), dy = m.Vertical();
  if (b & (B | A | Izquierda | Derecha | Arriba | Abajo | LB | RB)) b3::SonidoMenu(b & B ? 5 : b & A ? 3 : 2);
  if (accion != Accion::Ninguna) return ResolverConfirmacion(m);
  switch (pantalla) {
    case P::Titulo:
      if (b & B) return Cerrar();
      fila = Ciclo(fila + dy, 4);
      if (!(b & A)) break;
      if (!fila) {
        // SB2 no tiene pantalla de dificultad (New Story -> Capitulos) y la puntuacion usa n=1
        // (ACTA_14 decision 1). Con la regla SB2 se salta; sin detalle sigue la pantalla propia.
        if (!CartasDetalle()) return Ir(P::Dificultad, 1);
        dificultad = int(DificultadAR::Normal);
        if (guardado) return Ir(P::Confirmar, 1);
        Ir(P::Confirmar, 0);
        return ProcesarMenu(Mando{.pulso = A});  // confirmar directo: partida nueva
      }
      if (fila == 3) return Ir(P::Extras);
      if (!guardado) return Avisar(L("Sin partida guardada", "No save data"));
      if (fila == 2) return Ir(P::Reinicio);
      ElegirCapitulo(partida.CapituloMax());
      return Ir(P::Capitulos, cap - 1);
    case P::Dificultad:
      if (b & B) return Ir(P::Titulo);
      fila = Ciclo(fila + (dy ? dy : dx), 4);
      if (!(b & A)) break;
      dificultad = fila;
      if (guardado) return Ir(P::Confirmar, 1);
      fila = 0;
      [[fallthrough]];
    case P::Confirmar:
      if (b & B) return CartasDetalle() ? Ir(P::Titulo) : Ir(P::Dificultad, dificultad);
      if (pantalla == P::Confirmar && (dx || dy)) fila ^= 1;
      if (!(b & A)) break;
      if (fila) return Ir(P::Titulo);
      partida.IniciarNueva(cat, DificultadAR(dificultad));
      {
        const auto* tb0 = partida.TableroDe(partida.Equipo()[0]);
        const auto* tbg = partida.TableroDe("gok");
        REXLOG_INFO("dbz3 another_road: tableros iniciales {}={} gok={} zenies={}", partida.Equipo()[0],
                    tb0 ? int(tb0->ranuras_abiertas) : -1, tbg ? int(tbg->ranuras_abiertas) : -1, partida.Zenies());
      }
      if (smoke) SemillaPrueba();  // solo prueba; sin detalle tambien siembra el saldo (C-5)
      cambios = true;
      ElegirCapitulo(1);
      nuevas_cartas.clear();
      return Ir(P::Capitulos);
    case P::Reinicio:
      if (b & B) return Ir(P::Titulo, 2);
      fila = Ciclo(fila + dy, 4);
      if (b & A) {
        if (fila == 3) return Ir(P::Titulo, 2);
        partida.ReiniciarPersonaje(cat, partida.Equipo()[fila]);
        cambios = true;
        if (Guardar()) Ir(P::Titulo, 2);
      }
      break;
    case P::Extras:
      if (b & (A | B)) return Ir(P::Titulo, 3);
      break;
    case P::Capitulos:
      fila = Ciclo(fila + (dy ? dy : dx), int(cat.capitulos.size()));
      if (b & B) {
        if (!cambios || Guardar()) Ir(P::Titulo, 1);
      } else if (b & A) {
        if (fila + 1 > partida.CapituloMax()) return Avisar(L("Capítulo bloqueado", "Chapter locked"));
        ElegirCapitulo(fila + 1);
        Ir(P::Fases);
      }
      break;
    case P::Fases: {
      if (b & B) {
        Ir(P::Capitulos, cap - 1);
        return;
      }
      if (b & X) {
        b3::SonidoMenu(Guardar() ? 3 : 5);
        guardar_s = 1.1f;
        return;
      }
      if (b & Y) return AbrirEquipo(false);
      if (b & (LB | RB)) return ElegirCapitulo(cap + (b & RB ? 1 : -1));
      if (dx || dy) nodo = MoverNodo(*cat.BuscarCapitulo(cap), nodo, dx, dy);
      if (!(b & A)) return;
      const auto& n = Nodo();
      if (!partida.NodoDisponible(cap, n.id)) return Avisar(L("Fase bloqueada", "Stage locked"));
      if (Mision()) {
        escenario = -1;
        return Ir(P::Informe);
      }
      if (n.interludio_id < 0) return Avisar(L("Fase sin datos", "Missing stage data"));
      interludio = true;
      return Dialogo(n.dialogo_inicio.empty() ? n.dialogo_fin : n.dialogo_inicio, P::Fases);
    }
    case P::Equipo: {
      if (!comparacion.clave.empty() && mision_equipo) {
        const auto& mision = *mision_equipo;
        if (b & (B | Back)) {
          comparacion = {};
        } else if (b & A) {
          if (!b3::ResolverLuchador(comparacion.clave.c_str(), comparacion.forma).Disponible())
            return Avisar(L("Falta el personaje o la forma local", "Local fighter or form missing"));
          if (!comparacion.Aplicar(cat, partida, mision, miembro))
            return Avisar(L("Selección no disponible", "Selection unavailable"));
          cambios = true;
          comparacion = {};
        } else if (b & X) {
          const int f = comparacion.SiguienteForma(cat, partida, mision, miembro);
          if (f >= 0 && b3::ResolverLuchador(comparacion.clave.c_str(), f).Disponible()) comparacion.forma = f;
          else if (f >= 0) Avisar(L("Falta esa forma local", "Local form missing"));
        } else if (miembro > 0 && (b & (LB | RB))) {
          comparacion.orden = OrdenCampo(Ciclo(int(comparacion.orden) + (b & RB ? 1 : -1), kOrdenesCampo));
        } else if (dx && PuedeCambiar(mision, miembro)) {
          const auto& lista = cat.personajes;
          auto it = std::find_if(lista.begin(), lista.end(), [&](const auto& p) { return p.clave == comparacion.clave; });
          const int pos = int(it - lista.begin()), n = int(lista.size());
          for (int i = 1; i < n; ++i) {
            const auto& id = lista[Ciclo(pos + dx * i, n)].clave;
            if (id != Clave() && (!b3::TieneFichaB3(id) ||
                (b3::RequiereProveedor(id) && !b3::ResolverLuchador(id.c_str(), 0).es_mod))) continue;
            if (comparacion.Abrir(cat, partida, mision, miembro, id)) break;
          }
        }
        return;
      }
      if (!tablero && fila < Plazas() && mision_equipo && (b & Back)) {
        if (!comparacion.Abrir(cat, partida, *mision_equipo, miembro, Clave()))
          Avisar(L("Ficha no disponible", "Profile unavailable"));
        return;
      }
      if (b & B) {
        if (desde_pausa) {
          desde_pausa = tablero = false;
          return Ir(P::Pausa, 1);
        }
        if (tablero)
          tablero = false;
        else
          Ir(desde_informe ? P::Informe : P::Fases);
        return;
      }
      if (Plazas() > 1 && (b & (LB | RB))) {
        miembro = Ciclo(miembro + (b & RB ? 1 : -1), Plazas());
        fila = miembro;
        return;
      }
      if (!tablero) {
        if (b & X) {
          if (const int f = OtraFormaAR(*this); f >= 0) {
            partida.SetFormaElegida(Clave(), f);
            cambios = true;
          }
          return;
        }
        if (b & Y) {
          if (OpcionRuedaAR(*this, -1, nullptr)) Ir(P::RuedaB3);
          return;
        }
        fila = Ciclo(fila + dy, Plazas() + 1);
        if (fila < Plazas()) miembro = fila;
        if ((b & A) && fila == Plazas()) return Ir(desde_informe ? P::ConfirmarCampo : P::Fases);
        if (fila < Plazas() && ((b & A) || dx > 0)) tablero = true;
        return;
      }
      slot = Ciclo(slot / 3 + dy, 3) * 3 + Ciclo(slot % 3 + dx, 3);
      auto* t = partida.TableroDe(Clave());
      if (!t) return;
      if (b & Y) {
        int n = partida.Recomendar(cat, Clave());
        if (n) cambios = true;
        return Avisar(n ? string(L("Cartas colocadas ", "Cards placed ")) + to_string(n)
                        : L("Sin mejoras libres", "No spare upgrades"), n ? 3 : 5);
      }
      if ((b & Back) && std::any_of(t->casillas.begin(), t->casillas.end(), [](const auto& c) { return !c.empty(); }))
        return Confirmar(Accion::Vaciar);
      if (!(t->ranuras_abiertas & (1 << slot))) {
        if (b & (A | X)) return Confirmar(Accion::Abrir, slot);
      } else if (b & X) {
        if (!t->casillas[slot].empty()) {
          partida.QuitarCarta(Clave(), slot);
          cambios = true;
        }
      } else if (b & A) {
        pestana = 0;
        filtro_tienda = cu::Surtido;
        compra_nueva.clear();
        RegistrarAlbum();
        return Ir(P::Cartas);
      }
      break;
    }
    case P::Cartas: {
      if (b & B) return Ir(P::Equipo, miembro);
      if (b & (LB | RB)) return CambiarPestanaCartas(*this, Ciclo(pestana + (b & RB ? 1 : -1), 4));
      if (pestana == 3 && (b & Y)) return CambiarFiltroCartas(*this, Ciclo(filtro_tienda + 1, cu::kFiltros));
      const auto lista = Album();
      fila = std::clamp(fila, 0, int(lista.size()) - 1);
      fila = Ciclo(fila + dy, int(lista.size()));
      if (dx) fila = std::clamp(fila + 9 * dx, 0, int(lista.size()) - 1);
      const auto* c = lista[fila];
      if (fila == int(lista.size()) - 1 && (b & (A | X)))
        return Confirmar(Accion::Abrir, partida.PrimeraCerrada(Clave()));
      if (c && ((b & X) || (pestana == 3 && (b & A)))) {
        if (!partida.Stock(*c)) {
          REXLOG_INFO("dbz3 another_road: tienda sin stock id={} copias={}", c->id, partida.CopiasTotales(c->id));
          return Avisar(cu::Tr(IdiomaCartas(), cu::EstadoTexto(EstadoCarta(*this, *c))));
        }
        return Confirmar(Accion::Comprar, -1, c);
      }
      if (!(b & A)) return;
      if (!c) {
        const auto* t = partida.TableroDe(Clave());
        if (CartasDetalle() && t && !t->casillas[slot].empty())
          REXLOG_INFO("dbz3 another_road: carta quitada id={} slot={} personaje={}", t->casillas[slot], slot, Clave());
        partida.QuitarCarta(Clave(), slot);
      } else if (!partida.EquiparCarta(cat, Clave(), slot, c->id)) {
        if (CartasDetalle()) REXLOG_INFO("dbz3 another_road: carta sin copias id={}", c->id);
        return Avisar(cu::Tr(IdiomaCartas(), cu::SinLibres));
      } else if (CartasDetalle()) {
        REXLOG_INFO("dbz3 another_road: carta equipada id={} slot={} personaje={} disponibles={}", c->id, slot,
                    Clave(), partida.CopiasDisponibles(c->id));
      }
      cambios = true;
      return Ir(P::Equipo, miembro);
    }
    case P::Informe:
      if (b & RB) {
        campo_abierto = false;
        return Ir(P::CampoB3);
      }
      if (b & X) {
        capsulas_custom = !capsulas_custom;
        return;
      }
      if (b & Y) {
        if (!b3::EditarCapsulas()) return Avisar(L("Editor no disponible", "Editor unavailable"));
        editor_visible = false;
        editor_estable = 0;
        return Ir(P::EditorB3);
      }
      if (b & B) return Ir(P::Fases);
      if (b & LB) return AbrirEquipo(true);
      if (b & A) return Ir(P::ConfirmarCampo);
      break;
    case P::ConfirmarCampo:
      if (dx || dy) fila ^= 1;
      if ((b & B) || ((b & A) && fila)) return Ir(P::Informe);
      if (b & A) return Dialogo(Nodo().dialogo_inicio, P::Mapa);
      break;
    case P::Narracion:
    case P::Dialogo:
      if (b & Start) {
        if (escena != &escena_cierre && escena != &escena_reglas) escena = nullptr;
        FinDialogo();
      } else if (b & A) {
        if (BytesVisibles() < TextoActual().size()) linea_completa = true;
        else if (pantalla == P::Narracion) Ir(P::Dialogo);
        else if (fila + 1 == int(escena->lineas.size())) salida_dialogo = edad;
        else Ir(P::Dialogo, fila + 1);
      }
      break;
    case P::Duelo:
      if (b & (A | Start)) return Ir(P::Carga);
      if (b & B) return Ir(P::Pausa);
      break;
    case P::Pausa:
      if (dx || (b & (LB | RB)))
        cursor_ciudad = Ciclo(cursor_ciudad + (dx ? dx : b & RB ? 1 : -1), int(Mision()->ciudades.size()));
      fila = Ciclo(fila + dy, 3);
      if (b & X) return Confirmar(Accion::Reiniciar);
      if (b & (Start | B)) return Ir(sim.SolicitudActual().pendiente ? P::Duelo : P::Mapa);
      if (b & A) {
        if (fila == 1) {
          // Las cartas nuevas cuentan desde el siguiente duelo.
          const auto& eq = partida.Equipo();
          const auto it = std::find(eq.begin(), eq.end(), sim.ClavePiloto());
          miembro = it == eq.end() ? 0 : int(it - eq.begin());
          slot = 0;
          desde_pausa = tablero = true;
          return Ir(P::Equipo, miembro);
        }
        if (fila) return Confirmar(Accion::Salir);
        return Ir(sim.SolicitudActual().pendiente ? P::Duelo : P::Mapa);
      }
      break;
    case P::Resultado:  // derrota
      if (b & X) return IniciarMapa();
      if (b & (A | B)) return Ir(P::Fases);
      break;
    case P::Creditos:
      if (b & (A | B | Start)) {
        if (cambios && !Guardar()) return;
        ElegirCapitulo(cap);
        Ir(P::Fases);
      }
      break;
    case P::Error:
      if (b & (A | B)) Cerrar();
      break;
    default:
      break;
  }
}

namespace {
constexpr float tau = 6.2831853f;
constexpr ImU32 C(unsigned rgb, int a = 255) {
  return IM_COL32(rgb >> 16, (rgb >> 8) & 255, rgb & 255, a);
}
constexpr auto oro = C(0xffcb45), luz = C(0x9dffff), tinta = C(0x061631), blanco = C(0xfffcf4);
struct ZonaCartas;
struct Lienzo {
  ImDrawList* d;
  st::Area a;
  float t;
  Interfaz& u;
  eb::UI estilo() const { return {d, a.p0, a.s}; }
  bool fondo(const string& nombre) const {
    auto im = st::ImagenFondo(ImGui::GetIO());
    return DibujarImagenAR(d, nombre, im.p0, im.p1, true);
  }
  void carta(const DefCarta& c, float x, float y) const;
  void motivoCarta(const DefCarta& c, float x, float y, float radio) const;
  bool encimaCartas(ZonaCartas z) const;
  void panelCartas(ZonaCartas z, ImU32 color) const;
  void botonCartas(ZonaCartas z, const string& texto, bool sel, bool apagado = false) const;
  void parrafoCarta(float x, float y, float w, float h, const string& s) const;
  void confirmarCompra() const;
  void ratonCartas(const ImGuiIO& io) const;
  ImVec2 p(float x, float y) const { return a.At(x, y); }
  void caja(float x, float y, float w, float h, ImU32 c, float r = 0) const {
    d->AddRectFilled(p(x, y), p(x + w, y + h), c, r * a.s);
  }
  void borde(float x, float y, float w, float h, ImU32 c, float r = 0, float k = 2) const {
    d->AddRect(p(x, y), p(x + w, y + h), c, r * a.s, 0, k * a.s);
  }
  void raya(float x, float y, float ex, float ey, ImU32 c, float k = 2) const {
    d->AddLine(p(x, y), p(ex, ey), c, k * a.s);
  }
  void punto(float x, float y, float r, ImU32 c) const { d->AddCircleFilled(p(x, y), r * a.s, c); }
  void txt(float x, float y, float ancho, float alto, const string& s, bool sel = false, bool off = false) const {
    st::MenuTextB3(d, p(x, y), alto * a.s, s.c_str(), sel, off, ancho * a.s);
  }
  void marco(float x, float y, float w, float h, float k = 1) const {
    st::Frame(d, p(x, y), p(x + w, y + h), a.s * k);
  }
  void fila(float x, float y, float w, float h, const string& texto, bool sel, bool off = false) const {
    if (sel) st::Highlight(d, p(x, y), p(x + w, y + h), t);
    st::MenuText(d, p(x + w / 2, y + h / 2), h * .67f * a.s, texto.c_str(), sel, off, (w - 22) * a.s);
  }
  // Misma reserva que Sides (64 * 1,33). El ancho extra se reparte sin deformar cartas.
  static float anchoEditor(const ImGuiIO& io) {
    return st::ImagenFondo(io).Size().x - (st::Borders() ? 172.f * st::GameArea(io).s : 0.f);
  }
  float margenEditor() const {
    return std::clamp(anchoEditor(ImGui::GetIO()) / (2 * a.s) - 800.f, -80.f, 220.f);
  }
  void ayuda(const std::vector<std::pair<const char*, const char*>>& sueltas) const {
    const auto teclas = st::OrdenBotones(sueltas);
    const bool editor = u.pantalla == P::Equipo || u.pantalla == P::Cartas;
    const float ancho = editor ? 1600.f + 2 * margenEditor()
                               : std::min(1420.f, st::GuestImage(ImGui::GetIO()).Size().x / a.s - 150);
    auto pie = estilo();
    // Si la anchura limita la escala, anclar los mandos al borde inferior del fondo.
    if (editor) pie.origen.y = st::ImagenFondo(ImGui::GetIO()).p1.y - 900 * a.s;
    // Un solo tamaño para toda la barra; el hueco sobrante se reparte entre las acciones.
    pie.ayuda(ancho, teclas.empty() ? 0 : 1, [&](int, float x, float y, float paso, float diam, float cuerpo) {
      y += (pie.origen.y - a.p0.y) / a.s;
      diam = 46.f;
      const auto anchoBoton = [&](const char* b, float h) { return st::Glyph(nullptr, b, {}, h * a.s) / a.s; };
      const auto anchoRotulo = [&](const char* r, float h) { return h / st::MenuTextFitSize(h * a.s, r, 1.f); };
      float total = 0;
      int acciones = 0;
      for (const auto& [b, r] : teclas) {
        total += anchoBoton(b, diam) + 5;
        // LB/RB forman una única acción: el primero llega sin rótulo.
        if (*r) total += 7 + anchoRotulo(r, cuerpo) + 24, ++acciones;
      }
      const float k = std::min(1.f, paso / total), h = diam * k;
      cuerpo *= k;
      const float hueco = (paso - total * k) / std::max(1, acciones) + 24 * k;
      float pos = x + hueco / 2;
      for (const auto& [b, r] : teclas) {
        const float w = anchoBoton(b, h), alto = (std::min)(h, w * .76f);
        if (std::string_view(b) != "START" || st::IconosMando() == "playstation" ||   // la pieza es la de Xbox
            !chrome::Dibujar(d, chrome::Pieza::Inicio, p(pos, y - alto / 2), p(pos + w, y + alto / 2)))
          st::Glyph(d, b, p(pos, y), h * a.s);
        pos += w + 5 * k;
        if (!*r) continue;
        const float letras = anchoRotulo(r, cuerpo);
        txt(pos + 7 * k + letras / 2, y, letras + 1, cuerpo, r, true);
        pos += 7 * k + letras + hueco;
      }
    });
  }
  void confirmar(const string& pregunta, bool si, const string& detalle = {}) const {
    velo();
    marco(219, 274, 762, 323);
    if (u.pantalla == P::Equipo || u.pantalla == P::Cartas)
      dosLineas(600, detalle.empty() ? 362 : 332, 675, 38, pregunta, true);
    else
      txt(600, detalle.empty() ? 362 : 338, 677, 43, pregunta, true);
    if (!detalle.empty()) txt(600, 399, 676, 32, detalle);
    fila(262, 439, 305, 80, u.L("Sí", "Yes"), si);
    fila(633, 439, 305, 80, "No", !si);
  }
  void velo() const {
    const auto im = st::ImagenFondo(ImGui::GetIO());
    d->AddRectFilled(im.p0, im.p1, C(0x001024, 115));
  }
  void cinta(const string& s) const {
    caja(-120, 33, 644, 95, tinta, 48);
    borde(-120, 33, 644, 95, oro, 48, 5);
    caja(-120, 42, 634, 76, C(0x1686bc), 38);
    caja(-120, 45, 629, 34, C(0x72f5ff, 155), 17);
    borde(-120, 42, 634, 76, luz, 38, 3);
    for (int i = 0; i < 3; i++) raya(55 + i * 13, 91, 69 + i * 13, 68, luz, 6);
    txt(287, 80, 370, 54, s);
  }
  bool sprite(Sprite clave, float x, float y, float w, float h, ImU32 tint = IM_COL32_WHITE) const {
    return DrawAtlasSprite(d, clave, p(x, y), p(x + w, y + h), tint);
  }
  bool imagen(const string& clave, float x, float y, float w, float h) const {
    return DibujarImagenAR(d, clave, p(x, y), p(x + w, y + h));
  }
  bool figura(const string& clave, ImVec2 p0, ImVec2 p1, bool portada = false, int forma = 0) const {
    // Para proveedores externos usar sólo su retrato o sus iniciales.
    if (forma < 0 || b3::RequiereProveedor(clave) || !b3::TieneFichaB3(clave)) return false;
    const auto f = b3::ResolverLuchador(clave.c_str(), forma);
    if (forma > 0 && f.forma == 0) return false;
    heroe::tandas::Preparar(d);  // 16 bits: sin VtxOffset la figura B3 no se dibuja y quedaba siempre el busto 2D
    return render::FiguraMenu(d, p0, p1, f.vuelo, f.forma, u.edad, portada);
  }
  bool busto(const string& clave, const retratos::Variante& v, float x, float y, float alto,
             bool derecha, bool franja = true) const {
    // Franja de color tras cada luchador, como la del resultado de SB2. Su lado exterior es el borde del dibujo.
    const float ext = x + (derecha ? 1 : -1) * alto * .511f, in = 2 * x - ext, base = std::min(y + alto, 526.f);
    auto tira = [&](float y0, float y1, ImU32 c) {
      const ImU32 fin = c & ~IM_COL32_A_MASK, i = derecha ? fin : c, f = derecha ? c : fin;
      d->AddRectFilledMultiColor(p(std::min(ext, in), y0), p(std::max(ext, in), y1), i, f, f, i);
    };
    if (franja) {  // en el titulo va la figura sola
    tira(y, base, derecha ? C(0xb9c3d2, 190) : C(0x2f9be6, 200));
    tira(y, y + 3, C(0xffffff, 210));
    tira(base - 3, base, C(0xffffff, 210));
    }
    charla3d::Toma t;
    t.plaza = t.derecha = derecha;
    t.acompanado = true;
    return charla3d::Dibujar(d, clave, v, p(x - alto * .511f, y), p(x + alto * .511f, y + alto), t);
  }
  void cara(const string& clave, const retratos::Variante& v, float x, float y, float r) const {
    auto f = retratos::Cara(clave.c_str(), v);
    if (f) {
      float k = r / std::max(f.w, f.h);
      d->AddImage(f.tex, p(x - f.w * k, y - f.h * k), p(x + f.w * k, y + f.h * k), f.uv0, f.uv1);
    } else {
      punto(x, y, r, f.color);
      txt(x, y, r * 1.6f, r, f.iniciales);
    }
  }
  void dorso(float x, float y, float w, float h, bool vacio, bool sel) const;
  void bola(float x, float y, float r, int n) const {
    punto(x, y, r + 3, C(0xffd871, 120));
    punto(x, y, r, C(0xcf4810));
    punto(x, y - r * .09f, r * .9f, C(0xf78119));
    punto(x - r * .13f, y - r * .22f, r * .69f, C(0xffb83c));
    for (int i = 0; i < n; i++) {
      float v = tau * i / n - 1.57f;
      float cx = x + (n == 1 ? 0 : .45f * r * std::cos(v)), cy = y + (n == 1 ? 0 : .45f * r * std::sin(v));
      for (int j = 0; j < 5; j++) {
        float a0 = tau * j / 5 - 1.57f;
        auto q = [&](float f, float k) { return p(cx + k * r * std::cos(f), cy + k * r * std::sin(f)); };
        d->AddTriangleFilled(q(a0, .22f), q(a0 + 2.51f, .14f), q(a0 - 2.51f, .14f), C(0xbc2510));
      }
    }
    punto(x + r * .42f, y - r * .57f, r * .17f, C(0xfffce5, 210));
    punto(x - r * .43f, y + r * .5f, r * .12f, C(0xffef79, 178));
  }

  // Bandas de la esfera en proyección ortográfica. La longitud gira bajo las
  // nubes.
  void tierra(float x, float y, float r) const {
    for (int i = 6; i > 0; --i) punto(x, y, r * (1 + .026f * i), C(0x40bfff, 24));
    punto(x, y, r, C(0x8be4ff));
    const int n = r > 100 ? 42 : 11;
    for (int j = -n; j < n; j++) {
      float v = (j + .5f) / n, l = std::sqrt(1 - v * v);
      float z = std::asin(v), alto = r / n;
      for (int i = -n; i < n; i++) {
        float h = (i + .5f) / n, lon = std::asin(h) + t * .022f;
        float suelo = std::sin(lon * 4 + z * 2) + std::cos(z * 6 - lon * 2) + .55f * std::sin(12 * lon + 9 * z) +
                      .25f * std::cos(24 * z - 19 * lon);
        float nube = std::cos(17 * z + 3 * std::sin(3 * lon)) + .6f * std::sin(21 * lon + z * 33) +
                     .45f * std::cos(lon * 36 - z * 51);
        ImU32 c = suelo > .33f ? (suelo > 1 ? C(0x788e68) : C(0x57b8a8)) : C(0x2261ac);
        if (nube > 1.0f || std::abs(v) > .88f) c = C(0xe4f6fb);
        float x0 = x + r * l * i / n, y0 = y + r * j / n;
        float shade = .70f * std::clamp(.24f + h * .52f + v * .49f, 0.f, 1.f);
        auto canal = [&](int bit, int base) { return int(((c >> bit) & 255) * (1 - shade) + base * shade); };
        caja(x0, y0, r * l / n + .5f, alto + .5f,
             IM_COL32(canal(IM_COL32_R_SHIFT, 0), canal(IM_COL32_G_SHIFT, 17), canal(IM_COL32_B_SHIFT, 57), 255));
      }
    }
    d->AddCircle(p(x, y), r * a.s, C(0xbdeeff), 0, a.s * std::max(2.f, r * .016f));
  }
  void espacio() const {
    const int cap = u.pantalla == P::Capitulos ? u.fila + 1 : u.cap;
    if (cap != 4 && u.pantalla == P::Fases && fondo("ar_orbita_sur")) return;
    if (fondo(cap == 4 ? "orbita_namek" : "orbita_tierra") || fondo("orbita")) return;
    for (int i = 0; i < 360; i++) {
      float x = float((i * 743) % 1663) - 230, y = float((i * i * 23 + i * 61) % 899);
      punto(x, y, i % 23 ? 1.1f : 2.7f, C(0xa0e3ff, 100 + i % 155));
    }
    for (int i = 0; i < 4; i++) {
      float r = 330 + 112 * i;
      d->AddCircle(p(130, 318), r * a.s, C(0x63c3eb, 54), 96, 2 * a.s);
      punto(130 + r * std::cos(.4f * i), 318 + r * std::sin(.4f * i), 6, luz);
    }
    tierra(1110, 574, 363);
  }
  void titulo() const;
  void capitulos() const;
  // Remate sesgado común a la ruta, la plantilla y el álbum.
  void bandaAR(float x, float y, float w, float h, ImU32 color, float sesgo = 20) const {
    d->AddQuadFilled(p(x + sesgo, y), p(x + w, y), p(x + w - sesgo, y + h), p(x, y + h), color);
  }
  void rotulo(float x, float y, float w, const string& titulo, int estrellas) const {
    bandaAR(x + 4, y + 8, w, 91, C(0x001928, 195), 42);
    bandaAR(x, y, w, 91, C(0x013a46), 42);
    bandaAR(x + 5, y + 4, w - 10, 78, C(0x159d93), 36);
    bandaAR(x + 10, y + 5, w - 21, 33, C(0xb7ffe5, 65), 15);
    for (int i = 0; i < 3; ++i)
      bandaAR(x + w - 90 + i * 19, y + 5, 46, 76, C(0xdbfff4, 115), 35);
    raya(x + 4, y + 86, x + w - 41, y + 86, oro, 5);
    punto(x + 61, y + 43, 42, tinta);
    bola(x + 61, y + 43, 36, estrellas);
    txt(x + w * .5f + 9, y + 41, w - 224, 59, titulo);
  }
  void candado(float x, float y, float r, bool abrir = false) const {
    const auto metal = abrir ? oro : C(0xc8e2df);
    punto(x, y, r, C(0x031628, 236));
    d->AddCircle(p(x, y), r * a.s, abrir ? oro : C(0x70a297), 32, r * .055f * a.s);
    d->AddCircle(p(x, y - .25f*r), .32f*r*a.s, metal, 20, .14f*r*a.s);
    caja(x - .53f*r, y - .12f*r, 1.06f*r, .72f*r, metal, r * .1f);
    punto(x, y + .14f*r, r * .12f, tinta);
    raya(x, y + .15f*r, x, y + .41f*r, tinta, .11f*r);
  }
  // Medir con la fuente real. Dividir sólo en espacios, sin cortar bytes UTF-8.
  void dosLineas(float x, float y, float w, float h, const string& s, bool sel = false) const {
    auto cabe = [&](const string& linea) {
      return st::MenuTextFitSize(h * a.s, linea.c_str(), w * a.s) / a.s;
    };
    float mejor = cabe(s);
    size_t corte = string::npos;
    if (mejor < h * .97f) {
      for (size_t i = 1; i + 1 < s.size(); ++i) {
        if (s[i] != ' ') continue;
        const float k = std::min(cabe(s.substr(0, i)), cabe(s.substr(i + 1)));
        if (k > mejor) {
          mejor = k;
          corte = i;
          if (mejor >= h) break;
        }
      }
    }
    if (corte == string::npos) return txt(x, y, w, h, s, sel);
    txt(x, y - .54f * mejor, w, mejor, s.substr(0, corte), sel);
    txt(x, y + .54f * mejor, w, mejor, s.substr(corte + 1), sel);
  }
  void nombreAjustado(float x, float y, float w, float h, float doble, const string& nombre, bool sel = false) const {
    if (st::MenuTextFitSize(h * a.s, nombre.c_str(), w * a.s) < doble * a.s)
      dosLineas(x, y, w, doble, nombre, sel);
    else
      txt(x, y, w, h, nombre, sel);
  }
  void fases() const;
  void estadisticas(float x, float y, float w, const DefCarta* previa) const;
  bool charlaMotor(heroe_escena3d::NatEscena& e, string (&voces)[2], const EscenaDialogo* anterior) const;
  void dialogo() const;
  void elegirCarta() const;
  void transicion() const;
  void tactica() const;
  void equipo() const;
  void cartas() const;
  void resultado() const;
  void premios() const;
  void derrota() const;
  // Letrero grande con contorno, en la fuente del rótulo del juego.
  void letrero(float x, float y, float w, float h, const string& s, ImU32 color, ImU32 contorno) const {
    ImFont* f = dbz3::launcher::ui::GetFonts().banner;
    if (!f) f = ImGui::GetFont();
    const float base = h * a.s, ancho = f->CalcTextSizeA(base, FLT_MAX, 0, s.c_str()).x;
    const float cuerpo = base * std::min(1.f, w * a.s / std::max(1.f, ancho));
    const ImVec2 m = f->CalcTextSizeA(cuerpo, FLT_MAX, 0, s.c_str()), c = p(x, y);
    const ImVec2 o{c.x - m.x / 2, c.y - m.y / 2};
    const float r = cuerpo * .065f;
    for (int i = 0; i < 16; ++i)
      d->AddText(f, cuerpo, {o.x + r * std::cos(tau * i / 16), o.y + r * std::sin(tau * i / 16)}, contorno, s.c_str());
    d->AddText(f, cuerpo, o, color, s.c_str());
  }
};

void Lienzo::titulo() const {
  if (!fondo("title_bg") && !fondo("horizonte_0")) {
    for (int i = 0; i < 13; i++) {
      float x = std::fmod(i * 193.f + t * 5, 1700.f) - 250, y = 121 + (i * 79) % 285;
      for (int j = 0; j < 6; j++) punto(x + 28 * j, y + 12 * std::sin(j * 3.8f), 20 + 7 * (j % 3), C(0xf1fbff, 180));
    }
    caja(-260, 493, 1720, 500, C(0x5ca54e));
    for (int i = 0; i < 17; i++) {
      float x = -320 + i * 107, y = 380 + (i * 53) % 105;
      d->AddTriangleFilled(p(x - 140, 570), p(x, y), p(x + 165, 570), C(0x548c71));
      d->AddTriangleFilled(p(x - 140, 570), p(x, y), p(x - 24, 550), C(0x95c77c));
    }
    for (int j = 0; j < 6; j++) {
      raya(-220, 560 + j * 82, 1370, 500 + j * 74, C(0x9da88e), 12);
      for (int i = 0; i < 18; i++) {
        float x = -230 + i * 93 + j * 22, y = 558 + 71 * j - i * 3, h = 16 + (j * 59 + i * 37) % 53;
        caja(x, y - h, 42, h, C(0xd9e6d5));
        caja(x + 29, y - h, 13, h, C(0x829ca4));
        for (float k = 9; k < h; k += 9) raya(x + 2, y - k, x + 28, y - k, C(0x4488a5), 4);
        if (i % 3 == 0) punto(x + 20, y - h, 19, C(0xe6edf2));
      }
    }
    for (int i = 0; i < 5; i++)
      for (int j = 0; j < 5; j++) {
        float r = 128 - 14 * j;
        d->AddEllipseFilled(p(220 + 205 * i, 621 + 64 * (i % 3)), ImVec2(r * a.s, r * .39f * a.s),
                            C(0x897262 - j * 0x121210));
      }
  }
  if (!imagen("title_logo", 113, 36, 811, 348)) estilo().estela(516, 207, 376, 89, t);
  txt(518, 175, 415, 44, u.L("Universo Dragón", "Dragon Universe"), true);
  txt(518, 245, 473, 74, "Another Road", true);
  const auto portada = retratos::ParaAR("trf", 0);
  const float limite = 600 + anchoEditor(ImGui::GetIO()) / (2 * a.s);
  const float alto = std::min(612.f, (limite - 761) / 1.022f);
  u.figura_lista = figura("trf", p(767, 142), p(1200, 826), true) ||
                   busto("trf", portada, std::min(1010.f, limite - alto * .511f), 817 - alto, alto, true, false);
  caja(332, 440, 534, 349, C(0x062447, 165), 12);
  st::Frame(d, p(324, 432), p(874, 797), a.s, false);
  const char* opciones[] = {u.L("Nueva historia", "New Story"), u.L("Continuar", "Continue"),
                            u.L("Reiniciar personaje", "Reset Character"), u.L("Extras", "Bonus")};
  for (int i = 0; i < 4; ++i)
    fila(345, 455 + 80 * i, 508, 79, opciones[i], u.pantalla == P::Titulo && i == u.fila,
         !u.guardado && (i == 1 || i == 2));
  if (u.pantalla != P::Titulo) {
    fondo("menu_tech_bg");
    velo();
    marco(278, 260, 644, 423);
    if (u.pantalla == P::Extras) {
      txt(600, 323, 550, 48, u.L("Extras", "Bonus"), true);
      txt(600, 411, 545, 38, to_string(int(u.partida.PorcentajeCompletado(u.cat))) + " %");
      int z = 0;
      for (auto& [id, n] : u.partida.EstadosNodos())
        if (n.mejor_rango == RangoAR::Z) ++z;
      txt(600, 486, 540, 36, u.L("Rangos Z  ", "Z ranks  ") + to_string(z));
      txt(600, 561, 540, 36,
          u.L("Cartas  ", "Cards  ") + to_string(u.partida.Inventario().size()) + " / " +
              to_string(u.cat.cartas.size()));
    } else if (u.pantalla == P::Confirmar) {
      txt(600, 366, 535, 38, u.L("¿Reemplazar tu partida?", "Replace your save?"));
      for (int i = 0; i < 2; ++i) fila(310, 445 + i * 78, 580, 72, i ? "No" : u.L("Sí", "Yes"), i == u.fila);
    } else {
      const bool reset = u.pantalla == P::Reinicio;
      if (reset) estilo().icono(eb::Sello::Error, 270, 480, 21);
      txt(600, 319, 535, 40, reset ? u.L("Restablecer tablero", "Reset board") : u.L("Dificultad", "Difficulty"), true);
      const char* dif[] = {u.L("Fácil", "Easy"), "Normal", u.L("Difícil", "Hard"), "Z"};
      for (int i = 0; i < 4; i++)
        fila(310, 367 + i * 71, 580, 70,
             reset ? (i == 3 ? u.L("Cancelar", "Cancel") : Nombre(u, u.partida.Equipo()[i])) : string(dif[i]),
             u.fila == i);
    }
  }
  ayuda({{"B", u.pantalla == P::Titulo ? "HUB" : u.L("Atrás", "Back")}, {"A", u.L("Seleccionar", "Select")}});
}

void Lienzo::capitulos() const {
  espacio();
  cinta(u.L("Capítulos", "Chapters"));
  int suma = 0;
  const auto& defensa = u.partida.DefensaCiudad();
  for (auto [id, pct] : defensa) suma += pct;
  const string df = defensa.empty() ? "—" : to_string(suma / int(defensa.size())) + "%";
  txt(849, 65, 544, 35,
      string(u.L("Completado  ", "Complete  ")) + to_string(int(u.partida.PorcentajeCompletado(u.cat))) + "%", true);
  txt(849, 108, 544, 28, string(u.L("Defensa urbana  ", "City DF  ")) + df);
  for (auto& c : u.cat.capitulos) {
    float y = 158 + 92.f * (c.capitulo - 1);
    bool sel = u.fila == c.capitulo - 1, lock = c.capitulo > u.partida.CapituloMax();
    float x = sel ? 102.f : 72.f;
    if (!sprite(lock ? S::chapter_ribbon_lock : sel ? S::chapter_ribbon_sel : S::chapter_ribbon_open, x, y, 1024, 82)) {
      caja(x, y, 1024, 82, sel ? C(0x086493, 235) : C(0x062346, 206), 16);
      borde(x, y, 1024, 82, sel ? oro : luz, 16);
    }
    if (sel) estilo().destello(x + 12, y + 41, 18, t);
    int hechos = 0;
    for (auto& n : c.nodos) hechos += u.partida.NodoSuperado(c.capitulo, n.id);
    txt(x + 71, y + 41, 76, 41, to_string(c.capitulo), sel, lock);
    txt(x + 487, y + 41, 691, 36, SinNumero(u.L(c.nombre_es, c.nombre_en)), sel, lock);
    txt(x + 920, y + 41, 134, 30, lock ? "—" : to_string(hechos * 100 / int(c.nodos.size())) + "%", sel, lock);
  }
  ayuda({{"B", u.L("Volver", "Back")}, {"A", u.L("Seleccionar", "Select")}});
}

void Lienzo::fases() const {
  espacio();
  const auto& c = *u.cat.BuscarCapitulo(u.cap);
  // Los nombres del catálogo ya incluyen número de capítulo.
  const float ancho = std::min(1610.f, anchoEditor(ImGui::GetIO()) / a.s - 76.f);
  const float izq = 600 - ancho * .5f;
  rotulo(izq, 32, 638, u.L("Selección de fase", "Stage Select"), u.cap);
  bandaAR(izq + 40, 130, std::min(850.f, ancho - 80), 64, C(0x031a35, 223), 30);
  txt(izq + 40 + std::min(850.f, ancho - 80) / 2, 161, std::min(850.f, ancho - 80) - 74, 38,
      u.L(c.nombre_es, c.nombre_en), true);
  int x0 = 999, x1 = -999, y0 = 999, y1 = -999;
  for (const auto& n : c.nodos) {
    x0 = std::min(n.columna, x0);
    x1 = std::max(n.columna, x1);
    y0 = std::min(n.fila, y0);
    y1 = std::max(n.fila, y1);
  }
  bool intro = c.nodos.front().mision_id <= 0;
  int cols = x1 - x0 + (intro ? 1 : 2);
  // Ventana desplazable de hasta seis columnas. El capítulo 5 tiene doce.
  const int visibles = std::min(cols, 6);
  const int columna = u.Nodo().columna - x0 + (intro ? 0 : 1);
  const int primera = std::clamp(columna - visibles / 2, 0, cols - visibles);
  const float sx = std::min(256.f, (ancho - 64) / visibles), sy = 438.f / (1 + y1 - y0);
  const float w = std::min({200.f, sx - 42, (sy - 24) * 1.53846f}), h = w * .65f;
  const float ventana = visibles * sx;
  const float inicio = 600 - ventana * .5f - primera * sx;
  auto x = [&](const auto& n) { return inicio + sx * (n.columna - x0 + (intro ? .5f : 1.5f)); };
  auto y = [&](const auto& n) { return 232 + sy * (n.fila - y0 + .5f); };
  for (int lado : {-1, 1}) {
    if (lado < 0 ? primera == 0 : primera + visibles == cols) continue;
    const float cx = 600 + lado * (ventana / 2 + 13);
    d->AddTriangleFilled(p(cx + lado * 14, 451), p(cx - lado * 9, 426), p(cx - lado * 9, 476), oro);
  }
  d->PushClipRect(p(600 - ventana * .5f, 215), p(600 + ventana * .5f, 675), true);
  auto tubo = [&](float x0, float y0, float x1, float y1, bool on, bool rama) {
    if (x1 < x0) {
      std::swap(x0, x1);
      std::swap(y0, y1);
    }
    const float mid = (x0 + x1) / 2;
    constexpr float r = 11;
    auto tramo = [&](float x, float y, float ex, float ey) {
      bool hor = ey == y;
      if (hor && x == ex) return;
      if (!sprite(hor ? (on ? S::pipe_h_on : S::pipe_h_off) : (on ? S::pipe_v_on : S::pipe_v_off),
                  std::min(x, ex) - (hor ? 0 : r), std::min(y, ey) - (hor ? r : 0), hor ? std::abs(ex - x) : 2 * r,
                  hor ? 2 * r : std::abs(ey - y)))
        estilo().tubo(x, y, ex, ey, rama);
    };
    if (y0 == y1 || x0 == x1)
      tramo(x0, y0, x1, y1);
    else {
      bool baja = y1 > y0;
      float dy = baja ? r : -r;
      tramo(x0, y0, mid - r, y0);
      tramo(mid, y0 + dy, mid, y1 - dy);
      tramo(mid + r, y1, x1, y1);
      auto codo = [&](float cy, S s) {
        if (!sprite(s, mid - r, cy - r, 2 * r, 2 * r)) punto(mid, cy, r, on ? oro : luz);
      };
      codo(y0, baja ? (on ? S::pipe_sw_on : S::pipe_sw_off) : (on ? S::pipe_nw_on : S::pipe_nw_off));
      codo(y1, baja ? (on ? S::pipe_ne_on : S::pipe_ne_off) : (on ? S::pipe_se_on : S::pipe_se_off));
    }
    if (x1 > x0) {
      sprite(rama ? (on ? S::pipe_t_on : S::pipe_t_off) : (on ? S::pipe_cap_on : S::pipe_cap_off), x0 + w / 2 - r,
             y0 - r, 2 * r, 2 * r);
      if (on && u.edad < 1) estilo().destello(x0 + (x1 - x0) * u.edad, u.edad < .5f ? y0 : y1, 10, t);
    }
  };
  auto placaInicio = [&](float cx, float cy) {
    if (!sprite(S::stage_node_available, cx - w / 2, cy - h / 2, w, h))
      borde(cx - w / 2, cy - h / 2, w, h, oro, 7, 4);
    bandaAR(cx - .45f*w, cy - .24f*h, .90f*w, .48f*h, tinta);
    txt(cx, cy, w * .72f, h * .34f, u.L("Inicio", "Start"), true);
  };
  for (auto& n : c.nodos) {
    for (bool rama : {false, true})
      for (int id : rama ? n.siguientes_cond : n.siguientes) {
        auto it = std::find_if(c.nodos.begin(), c.nodos.end(), [&](auto& q) { return q.id == id; });
        if (it != c.nodos.end())
          tubo(x(n), y(n), x(*it), y(*it), u.partida.NodoSuperado(u.cap, n.id) && u.partida.NodoDisponible(u.cap, id),
               rama);
      }
  }
  if (!intro) {
    const auto& n = c.nodos.front();
    tubo(inicio + sx / 2, y(n), x(n), y(n), true, false);
    placaInicio(inicio + sx / 2, y(n));
  }
  // Quienes hablan en el capítulo se preparan en disco mientras se elige misión.
  if (static const void* visto = nullptr; visto != &c) {
    visto = &c;
    for (const auto& n : c.nodos) {
      if (const auto* m = u.cat.BuscarMision(n.mision_id))
        for (const auto& e : m->enemigos) charla3d::Adelantar(e.clave, retratos::ParaAR(e.clave, e.forma), false);
      for (const auto& id : {n.dialogo_inicio, n.dialogo_fin})
        if (const auto* e = u.cat.BuscarDialogo(id))
          for (const auto& l : e->lineas)
            if (dlg::Visible(l.hablante)) charla3d::Adelantar(l.hablante, retratos::ParaAR(l.hablante, 0), false);
    }
  }
  for (const auto& n : c.nodos) {
    bool sel = &n == &u.Nodo(), libre = u.partida.NodoDisponible(u.cap, n.id);
    float cx = x(n), cy = y(n), iz = cx - w / 2, top = cy - h / 2;
    if (std::abs(cx - 600) > ventana * .5f) continue;
    const bool hecha = u.partida.NodoSuperado(u.cap, n.id);
    const auto filo = sel ? oro : !libre ? C(0x698797) : hecha ? C(0x73ed93) : luz;
    caja(iz + 3, top + 5, w, h, C(0x030916, 195), 8);
    caja(iz, top, w, h, tinta, 7);
    const auto fondoNodo = n.es_jefe ? C(0xa02628) : hecha ? C(0x137b68) : C(0x155f8b);
    d->AddRectFilledMultiColor(p(iz + 3, top + 3), p(iz + w - 3, top + h - 3),
                               fondoNodo, tinta, fondoNodo, tinta);
    if (sel) {
      borde(iz - 6, top - 6, w + 12, h + 12, C(0xff9f14, int(197 + 55 * std::sin(t * 5))), 10, 6);
      estilo().destello(iz, top, 17, t);
    }
    if (auto* m = u.cat.BuscarMision(n.mision_id)) {
      auto it =
          std::find_if(m->enemigos.begin(), m->enemigos.end(), [&](auto& e) { return e.clave == m->objetivo_clave; });
      if (it == m->enemigos.end())
        it = std::find_if(m->enemigos.begin(), m->enemigos.end(), [](auto& e) { return e.principal; });
      if (it == m->enemigos.end()) it = m->enemigos.begin();
      if (it != m->enemigos.end()) {
        punto(cx, cy, h * .49f, C(0x8cfbff, 113));
        const auto v = retratos::ParaAR(it->clave, it->forma);
        const auto p0 = p(iz + 4, top + 4), p1 = p(iz + w - 4, top + h - 4);
        if (!(sel && figura(it->clave, p0, p1, false, it->forma)))
          cara(it->clave, v, cx, cy, .42f * h);
      }
      const float placa = n.es_jefe ? .79f : .52f;
      bandaAR(iz + 3, top + h * .64f, w * placa, h * .33f, n.es_jefe ? C(0xae2010) : tinta, 13);
      txt(iz + 3 + w * placa * .5f, top + h * .80f, w * placa - 17, h * .27f,
          (n.es_jefe ? string(u.L("Jefe ", "Boss ")) : string{}) + to_string(n.mision_id), true);
    } else {
      const bool siguiente = n.es_final && u.cat.BuscarCapitulo(u.cap + 1) && n.siguientes_cond.empty() && n.fila == 2;
      const string nombre = siguiente ? u.L("Siguiente", "Next") : n.es_final ? u.L("Final", "Finale")
                            : n.id == 0 ? u.L("Inicio", "Start") : u.L(n.titulo_es, n.titulo_en);
      bola(cx, top + h * .29f, h * .18f, u.cap);
      dosLineas(cx, top + h * .69f, sx - 14, std::max(h * .235f, 23.f), nombre, true);
    }
    if (!libre) {
      caja(iz, top, w, h, C(0x061025, 127), 6);
      candado(iz + h * .18f, top + h * .17f, h * .19f);
    }
    borde(iz, top, w, h, filo, 6, sel ? 5 : 3);
    auto r = u.partida.MejorRango(u.cap, n.id);
    constexpr S orbes[] = {S::rank_orb_d, S::rank_orb_c, S::rank_orb_b, S::rank_orb_a, S::rank_orb_s, S::rank_orb_z};
    if (r != RangoAR::Ninguno && sprite(orbes[int(r) - 1], iz + w - .43f * h, top, .44f * h, .44f * h)) continue;
    if (r != RangoAR::Ninguno) {
      punto(iz + w * .86f, top + h * .23f, h * .22f, oro);
      punto(iz + w * .86f, top + h * .23f, h * .18f, C(0xb13013));
      txt(iz + w * .86f, top + h * .23f, w * .24f, h * .31f, RangoTexto(r), true);
    }
  }
  d->PopClipRect();
  const auto& n = u.Nodo();
  const auto* m = u.Mision();
  const bool libre = u.partida.NodoDisponible(u.cap, n.id);
  const float info = std::min(1230.f, ancho);
  const float xPanel = 600 - info / 2;
  bandaAR(xPanel, 680, info, 128, C(0x02132c, 239), 52);
  bandaAR(xPanel + 39, 681, info - 43, 49, C(0x126881), 20);
  raya(xPanel + 40, 731, xPanel + info - 20, 731, oro, 3);
  txt(600, 705, info - 150, 39, u.L(n.titulo_es, n.titulo_en), true);
  if (!libre) candado(xPanel + 69, 766, 25);
  dosLineas(600, 767, info - 206, 31, !libre ? u.L("Fase bloqueada", "Stage locked")
                                     : m ? u.L(m->objetivo_es, m->objetivo_en) : u.L(c.desc_es, c.desc_en));
  ayuda({{"LB", ""},
         {"RB", u.L("Capítulo", "Chapter")},
         {"Y", u.L("Equipo", "Team Edit")},
         {"X", u.L("Guardar", "Save")},
         {"B", u.L("Volver", "Back")},
         {"A", libre ? u.L("Iniciar", "Start") : u.L("Bloqueada", "Locked")}});
}

void Lienzo::tactica() const {
  const auto& m = *u.mision_equipo;
  const auto& propuesta = u.comparacion;
  const bool aliado = u.miembro > 0;
  const bool elegir = OpcionRuedaAR(u, -1, nullptr);
  const char* rasgos[] = {"", u.L("Protege aliados", "Protects allies"), u.L("Defiende ciudades", "Defends cities"),
                          u.L("Busca al más cercano", "Chases nearest foe"), u.L("Busca al más débil", "Chases weakest foe"),
                          u.L("Actúa libremente", "Acts freely")};
  const char* ordenes[kOrdenesCampo] = {u.L("Atacar", "Attack"), u.L("Defender ciudad", "Defend city"),
                                       u.L("Patrullar", "Patrol"), u.L("Curarse", "Heal"), u.L("Seguir", "Follow")};
  const float ancho = 746 + margenEditor();
  caja(600 - ancho, 30, ancho * 2, 80, C(0x062b26, 227), 12);
  txt(600, 70, 990, 50, aliado ? string(u.L("Táctica de aliado ", "Ally tactics ")) + to_string(u.miembro)
                               : u.L("Comparar pilotos", "Compare pilots"), true);
  auto panel = [&](float x, const string& id, int f, OrdenCampo orden, bool candidato) {
    const auto ficha = FichaDe(u.cat, id, f);
    const float cx = x + ancho / 2, centro = x + ancho * .70f;
    const auto acento = candidato ? oro : luz;
    caja(x + 9, 132, ancho - 18, 626, C(0x051b2b, 231), 15);
    borde(x + 9, 132, ancho - 18, 626, acento, 15, 3);
    caja(x + 21, 145, ancho - 42, 63, candidato ? C(0x126340) : C(0x0d4047), 8);
    txt(cx, 175, ancho - 76, 35, candidato ? u.L("Propuesta", "Candidate") : u.L("Actual", "Current"), candidato);
    const float foto = x + ancho * .22f;
    const float alto = std::min(260.f, ancho * .35f);
    const auto v = retratos::ParaAR(id, f);
    if (!busto(id, v, foto, 229, alto, candidato)) cara(id, v, foto, 229 + alto / 2, alto * .46f);
    nombreAjustado(centro, 262, ancho * .52f, 43, 32, Nombre(u, id), true);
    txt(centro, 320, ancho * .48f, 31, f == 0 ? "Base" : string(u.L("Forma ", "Form ")) + to_string(f));
    for (int i = 0; i < 2; ++i) {
      const float y = 390.f + i * 58;
      txt(centro - 45, y, ancho * .32f, 34, i ? u.L("Velocidad", "Speed") : u.L("Fuerza", "Strength"));
      txt(centro + ancho * .19f, y, 67, 48, ficha.grados.empty() ? "-" : string(1, ficha.grados[i]), true);
    }
    raya(x + 35, 508, x + ancho - 35, 508, acento, 2);
    txt(cx, 538, ancho - 66, 29, u.L("Perfil de referencia", "Reference traits"));
    const bool dos = ficha.segundo != Rasgo::Ninguno;
    txt(cx, dos ? 574 : 587, ancho - 64, 32,
        ficha.primero == Rasgo::Ninguno ? u.L("Sin datos", "Unknown") : rasgos[int(ficha.primero)], true);
    if (dos) txt(cx, 609, ancho - 64, 32, rasgos[int(ficha.segundo)], true);
    caja(x + 24, 630, ancho - 48, 108, C(0x174634), 9);
    txt(cx, 657, ancho - 76, 27, aliado ? u.L("Orden inicial", "Starting order") : u.L("Control", "Control"));
    txt(cx, 704, ancho - 80, 38, aliado ? ordenes[int(orden)] : u.L("Jugador", "Player"), true);
  };
  panel(600 - ancho, u.Clave(), u.FormaEquipo(), u.partida.OrdenInicial(u.Clave()), false);
  panel(600, propuesta.clave, propuesta.forma, propuesta.orden, true);
  const auto& eq = u.partida.Equipo();
  auto otro = std::find(eq.begin(), eq.begin() + u.Plazas(), propuesta.clave);
  const bool intercambio = otro != eq.begin() + u.Plazas() && propuesta.clave != u.Clave();
  string pista = elegir ? u.L("Izquierda / derecha para comparar", "Left / right to compare") : u.L("Plaza fija", "Fixed slot");
  if (intercambio) pista += string(u.L("   /   Intercambio con ", "   /   Swap with ")) + Nombre(u, propuesta.clave);
  txt(600, 792, ancho * 2 - 60, 33, pista, true);
  std::vector<std::pair<const char*, const char*>> teclas{{"B", u.L("Cancelar", "Cancel")}};
  if (aliado) {
    teclas.emplace_back("LB", "");
    teclas.emplace_back("RB", u.L("Orden", "Order"));
  }
  if (propuesta.SiguienteForma(u.cat, u.partida, m, u.miembro) >= 0) teclas.emplace_back("X", u.L("Forma", "Form"));
  teclas.emplace_back("A", u.L("Aplicar", "Apply"));
  ayuda(teclas);
}

void Lienzo::equipo() const {
  if (u.pantalla == P::Cartas) return cartas();
  if (!fondo("ar_equipo_verde")) {
    const auto im = st::ImagenFondo(ImGui::GetIO());
    d->AddRectFilledMultiColor(im.p0, im.p1, C(0x62cb74), C(0x145a30), C(0x63ac62), C(0xceffcc));
  }
  if (!u.comparacion.clave.empty() && u.mision_equipo) return tactica();
  const int forma = u.FormaEquipo();
  const int plazas = u.Plazas();
  const int siguiente = OtraFormaAR(u);
  const float extra = margenEditor();
  const float izq = -178 - extra, fin = 740 + extra;
  rotulo(izq, 25, fin - izq - 254, u.tablero ? u.L("Personalizar", "Customize") : u.L("Editar equipo", "Team Edit"), 1);
  bandaAR(fin - 262, 43, 265, 58, C(0x062b32, 235), 26);
  txt(fin - 129, 71, 209, 34, to_string(u.partida.Zenies()) + " Z", true);
  const string hp = u.L("Salud   ", "HP   ") + to_string(u.partida.HpMaxPersonaje(u.cat, u.Clave(), forma));
  string estado;
  if (u.mision_equipo && forma >= 0) {
    estado = forma == 0 ? "Base" : string(u.L("Forma ", "Form ")) + to_string(forma);
    if (!u.tablero && u.fila < plazas && siguiente < 0) estado += u.L(" (fija)", " (locked)");
  }
  // La rejilla no salta al abrir el tablero. Cambia la información a su izquierda.
  if (!u.tablero) {
    constexpr float der = 340;
    const float centro = (izq + der) * .5f;
    const float alto = std::clamp((der - izq) * 1.04f, 482.f, 595.f);
    // Arco de luz tras la silueta. No agrandar el busto hasta cortar los ojos en ultrapanorámico.
    d->PushClipRect(p(izq, 121), p(der, 552), true);
    for (int i = 0; i < 3; ++i) {
      const float r = alto * (.49f - .042f * i);
      punto(centro, 417, r, C(0xa6ffac, 28));
      d->AddCircle(p(centro, 417), r * a.s, C(0xe4ffbe, 93), 64, a.s * 3);
    }
    d->PopClipRect();
    d->PushClipRect(p(izq - 18, 123), p(der + 12, 585), true);
    const auto v = retratos::ParaAR(u.Clave(), forma);
    if (!busto(u.Clave(), v, centro, 127, std::min({alto, 425.f, der - izq}), false) &&
        !figura(u.Clave(), p(izq, 88), p(der, 765), false, forma))
      cara(u.Clave(), v, centro, 344, 197);
    d->PopClipRect();
    for (int i = 0; i <= plazas; ++i) {
      const float y = 552 + 64 * i;
      const bool sel = u.fila == i;
      bandaAR(izq + 3, y + 4, der - izq, 55, C(0x031426, 175), 26);
      bandaAR(izq, y, der - izq, 55, sel ? C(0x0096b8) : C(0x052a36, 228), 26);
      raya(izq + 26, y, der, y, sel ? blanco : C(0x76dac4), 3);
      if (sel) {
        raya(izq, y + 55, der - 26, y + 55, oro, 4);
        d->AddTriangleFilled(p(izq + 29, y + 11), p(izq + 49, y + 27), p(izq + 29, y + 43), oro);
      }
      if (i == plazas) {
        txt(centro, y + 27, 280, 34, "OK", sel);
      } else {
        nombreAjustado(centro - 46, y + 27, der - izq - 214, 36, 23, Nombre(u, u.partida.Equipo()[i]), sel);
        bandaAR(der - 141, y + 7, 115, 41, C(0x021626, 218), 15);
        txt(der - 84, y + 27, 86, 24, u.capsulas_custom ? u.L("Propio", "Custom") : u.L("Base", "Default"));
      }
    }
    const float cx = (350 + fin) * .5f;
    caja(350, 169, fin - 350, 488, C(0x021a18, 230), 6);
    borde(350, 169, fin - 350, 488, C(0x94dfab), 6, 3);
    bandaAR(368, 140, fin - 386, 58, C(0x106559));
    raya(368, 198, fin - 38, 198, oro, 3);
    txt(cx, 168, fin - 428, 35, u.L("ESTADO", "STATUS"));
    estadisticas(361, 227, fin - 372, nullptr);
    bandaAR(350, 670, fin - 350, 61, tinta, 23);
    txt(cx, 700, fin - 423, 37, hp, true);
    if (!estado.empty()) txt(cx, 767, fin - 399, 32, estado);
  } else {
    estadisticas(izq, 165, fin - izq, nullptr);
    caja(izq, 681, fin - izq, 125, C(0x031b29, 240), 5);
    bandaAR(izq + 5, 689, fin - izq - 10, 52, C(0x106559));
    const float w = fin - izq;
    nombreAjustado(izq + .24f * w, 773, .44f * w, 32, 23, Nombre(u, u.Clave()), true);
    if (!estado.empty()) txt(izq + .55f*w, 772, .16f*w, 27, estado);
    txt(izq + .82f*w, 772, .31f*w, 32, hp);
  }
  const auto* tb = u.partida.TableroDe(u.Clave());
  std::vector<std::pair<const char*, const char*>> teclas{{"B", u.L("Volver", "Back")}};
  if (plazas > 1) {
    teclas.emplace_back("LB", "");
    teclas.emplace_back("RB", u.L("Plaza", "Slot"));
  }
  if (!tb) return ayuda(teclas);
  auto x = [extra](int i) { return 846.f + extra + 200 * (i % 3); };
  auto y = [](int i) { return 139.f + 267 * (i / 3); };
  constexpr auto verde = C(0x82ff98);
  const DefCarta* defs[9]{};
  for (int i = 0; i < 9; i++) {
    defs[i] = u.cat.BuscarCarta(tb->casillas[i]);
    for (int j : {i + 1, i + 3}) {
      if (j >= 9 || (j == i + 1 && j % 3 == 0)) continue;
      raya(x(i), y(i), x(j), y(j), C(0x05342d, 192), 13);
      raya(x(i), y(i), x(j), y(j), C(0xacffcd, 142), 4);
    }
  }
  for (int i = 0; i < 9; i++) {
    float cx = x(i), cy = y(i);
    bool libre = tb->ranuras_abiertas & (1 << i);
    auto* c = defs[i];
    const bool llave = !libre && u.partida.Zenies() >= kPrecioRanura;
    const bool seleccionado = u.tablero && u.slot == i;
    auto celda = *this;
    const float zoom = seleccionado ? 1.1f : 1.f;
    celda.a.p0 = p(cx - 72 * zoom, cy - 110 * zoom);
    celda.a.s *= zoom;
    celda.caja(4, 6, 144, 220, C(0x021520, 149), 9);
    if (c) {
      celda.carta(*c, 0, 0);
    } else {
      const auto canto = libre ? verde : llave ? oro : C(0x7ca598);
      celda.caja(0, 0, 144, 220, libre ? C(0x08643d, 240) : C(0x0c3431, 237), 9);
      celda.borde(0, 0, 144, 220, canto, 9, 3);
      celda.borde(7, 7, 130, 206, C(0xbaffa9, 88), 5, 2);
      for (int k = 0; k < 3; ++k) {
        celda.bandaAR(15 + k * 17, 15, 21, 21, C(0xcbffdc, 80), 10);
        celda.bandaAR(74 + k * 17, 184, 21, 21, C(0xcbffdc, 80), 10);
      }
      if (libre) {
        celda.punto(72, 110, 39, C(0x042925, 174));
        celda.raya(50, 110, 94, 110, verde, 7);
        celda.raya(72, 88, 72, 132, verde, 7);
      } else {
        celda.candado(72, llave ? 94 : 110, 39, llave);
        if (llave) celda.txt(72, 155, 114, 25, to_string(kPrecioRanura) + " Z", true);
      }
    }
    if (seleccionado) {
      celda.borde(-6, -6, 156, 232, C(0xffbe24, int(212 + 40 * std::sin(t * 5))), 9, 6);
      for (int lado : {-1, 1}) {
        const float bx = 72 + lado * 78.f;
        celda.raya(bx, 13, bx, 39, blanco, 5);
        celda.raya(bx, 181, bx, 207, blanco, 5);
      }
    }
  }
  constexpr int dc[] = {0, 1, 1, 1, 0, -1, -1, -1}, df[] = {-1, -1, 0, 1, 1, 1, 0, -1};
  for (int i = 0; i < 9; i++)
    if (defs[i])
      for (int k = 0; k < 8; k++) {
        if (!(defs[i]->dirs_mask & (1 << k))) continue;
        int col = i % 3 + dc[k], f = i / 3 + df[k];
        if (col < 0 || col > 2 || f < 0 || f > 2) continue;
        int j = 3 * f + col;
        float cx = (x(i) + x(j)) / 2, cy = (y(i) + y(j)) / 2;
        if (defs[i]->categoria == CategoriaCarta::Atributo || !defs[j] || !defs[i]->puntos ||
            defs[j]->categoria == CategoriaCarta::RefuerzoOrtogonal) continue;
        // Sólo los segmentos del hueco, sin cruzar la imagen de las cartas.
        // El cursor crece también hacia el enlace. Centrarlo en el hueco restante.
        const int foco = !u.tablero ? 0 : u.slot == i ? 1 : u.slot == j ? -1 : 0;
        cx += dc[k] * foco * 9.5f;
        cy += df[k] * foco * 11.5f;
        const float radio = foco && !dc[k] ? 11.f : 17.f;
        const float h = radio - 3.f;
        raya(cx - dc[k] * h, cy - df[k] * h, cx + dc[k] * h, cy + df[k] * h, luz, 7);
        constexpr S links[] = {S::link_n, S::link_ne, S::link_e, S::link_se,
                               S::link_s, S::link_sw, S::link_w, S::link_nw};
        if (sprite(links[k], cx - radio, cy - radio, 2 * radio, 2 * radio)) continue;
        float vx = dc[k] * radio * .5f, vy = df[k] * radio * .5f;
        punto(cx, cy, radio, oro);
        punto(cx, cy, radio - 3, C(0xf12014));
        d->AddTriangleFilled(p(cx + vx, cy + vy), p(cx - vx - vy, cy - vy + vx), p(cx - vx + vy, cy - vy - vx), blanco);
      }
  if (u.tablero) {
    const auto* actual = defs[u.slot];
    const bool cerrada = !(tb->ranuras_abiertas & (1 << u.slot));
    const bool falta = cerrada && u.partida.Zenies() < kPrecioRanura;
    const string detalle = cerrada ? string(u.L("Abrir por ", "Unlock for ")) + to_string(kPrecioRanura) + " Z"
                            : actual ? u.L(actual->nombre_es, actual->nombre_en) : u.L("Ranura libre", "Empty slot");
    const float w = fin - izq;
    txt(izq + .28f*w, 714, .48f*w, 32, detalle, !falta);
    raya(izq + .54f*w, 697, izq + .54f*w, 733, luz);
    const string pista = falta ? string(u.L("Faltan ", "Need ")) + to_string(kPrecioRanura - u.partida.Zenies()) + " Z"
        : cerrada ? u.L("Disponible", "Available") : u.L("Solo suman enlaces activos", "Only lit links count");
    txt(izq + .76f*w, 714, .39f*w, 26, pista, falta);
    if (actual && !cerrada) teclas.emplace_back("X", u.L("Quitar", "Remove"));
    teclas.emplace_back("Y", u.L("Recomendar", "Auto-fill"));
    if (std::any_of(tb->casillas.begin(), tb->casillas.end(), [](const auto& c) { return !c.empty(); }))
      teclas.emplace_back("BACK", u.L("Quitar todo", "Clear all"));
    teclas.emplace_back("A", cerrada ? u.L("Abrir", "Unlock") : u.L("Cartas", "Cards"));
  } else if (u.fila == plazas) {
    teclas.emplace_back("A", u.L("Confirmar", "Confirm"));
  } else {
    if (u.mision_equipo) teclas.emplace_back("BACK", u.L("Táctica", "Tactics"));
    if (siguiente >= 0) teclas.emplace_back("X", u.L("Forma", "Form"));
    if (OpcionRuedaAR(u, -1, nullptr)) teclas.emplace_back("Y", u.L("Elegir", "Select"));
    teclas.emplace_back("A", u.L("Personalizar", "Customize"));
  }
  ayuda(teclas);
}

void Lienzo::estadisticas(float x, float y, float w, const DefCarta* previa) const {
  constexpr const char* labels[] = {"Health",       "Ki",      "Defense", "Rush",    "Smash",
                                    "Energy Blast", "Chasing", "Special", "Ultimate"};
  constexpr const char* es[] = {"Salud",     "Ki",          "Defensa",  "Cadena",    "Impacto",
                                "Proyectil", "Persecución", "Especial", "Definitiva"};
  auto base = u.partida.StatsPersonaje(u.cat, u.Clave()), vista = base;
  if (u.pantalla == P::Cartas && (previa || (u.fila == 0 && u.pestana != 3))) {
    // Previsualizar con las dos pasadas de la campaña, sin consumir copias ni Zenies.
    auto tmp = u.partida;
    tmp.QuitarCarta(u.Clave(), u.slot);
    if (previa) {
      tmp.AgregarCarta(previa->id);
      tmp.EquiparCarta(u.cat, u.Clave(), u.slot, previa->id);
    }
    vista = tmp.StatsPersonaje(u.cat, u.Clave());
  }
  const bool ficha = u.pantalla == P::Cartas;
  for (int i = 0; i < 9; ++i) {
    const bool tablero = u.pantalla == P::Equipo && u.tablero;
    const float cy = y + (tablero ? 60 : ficha ? 34 : 48) * i;
    if (tablero) {
      d->AddQuadFilled(p(x, cy - 26), p(x + w, cy - 26), p(x + w - 24, cy + 26), p(x, cy + 26),
                       C(0x041d37, 220));
      raya(x, cy + 26, x + w - 24, cy + 26, C(0x61efff, 160));
    } else if (ficha) {
      bandaAR(x, cy - 15, w, 30, i % 2 == 0 ? C(0x1a4652) : C(0x0e3344), 13);
      raya(x + 3, cy + 14, x + w - 15, cy + 14, C(0x7cbb9d, 126));
    } else if (i % 2 == 0) {
      caja(x, cy - 20, w, 42, C(0xc1ffbd, 24));
    }
    if (u.pantalla == P::Equipo && !tablero) {

      estilo().icono(eb::Sello(i), x + 23, cy, 15);
      txt(x + 48 + (w * .75f - 48) * .5f, cy, w * .75f - 48, 32, u.L(es[i], labels[i]));
      txt(x + w * .87f, cy, w * .21f, 33, to_string(base[i]), base[i] > 0);
      continue;
    }
    estilo().icono(eb::Sello(i), x + 18, cy, 14);
    const float etiqueta = tablero ? 218.f : 167.f;
    const auto* rotulo = ficha ? cu::Tr(IdiomaCartas(), static_cast<cu::Rotulo>(i)) : u.L(es[i], labels[i]);
    txt(x + 36 + etiqueta * .5f, cy, etiqueta, tablero ? 32 : ficha ? 22 : 28, rotulo);
    const float a0 = x + etiqueta + 51, ancho = x + w - a0 - (tablero ? 120 : 118);
    if (!sprite(S::stat_track, a0, cy - 8, ancho, 16)) caja(a0, cy - 7, ancho, 14, tinta, 6);
    float k = ancho / std::max({99, base[i], vista[i]});
    float v1 = k * std::min(base[i], vista[i]), v2 = k * std::max(base[i], vista[i]);
    if (v1 > 0 && !sprite(S::stat_fill_curr, a0, cy - 7, v1, 14)) caja(a0, cy - 6, v1, 12, luz);
    const int delta = vista[i] - base[i];
    if (delta && !sprite(delta > 0 ? S::stat_fill_gain : S::stat_fill_loss, a0 + v1, cy - 7, v2 - v1, 14))
      caja(a0 + v1, cy - 6, v2 - v1, 12, delta > 0 ? C(0x82ff98) : C(0xff5655));
    float pip = a0 + k * vista[i];
    if (!chrome::Dibujar(d, chrome::Pieza::Esfera, p(pip - 9, cy - 9), p(pip + 9, cy + 9)) &&
        !sprite(S::stat_pip_dball, pip - 9, cy - 9, 18, 18)) punto(pip, cy, 6, oro);
    string valor = to_string(vista[i]);
    if (delta) valor += (delta > 0 ? " (+" : " (") + to_string(delta) + ")";
    txt(x + w - (tablero ? 64 : 53), cy, tablero ? 74 : 102, tablero ? 32 : 28, valor, delta != 0);
  }
}

#include "cartas_menu.inl"

void Lienzo::resultado() const {
  const auto& r = u.sim.Resumen();
  const bool directo = u.sim.EsDueloDirecto(), premio = u.pantalla == P::Recompensa;
  const bool duelo = u.pantalla == P::BalanceDuelo || (directo && r.victoria && !premio);
  if (duelo || directo) {
    // El duelo se cierra en su escenario, no sobre el mapa.
    const auto& m = *u.Mision();
    if (!fondo(!m.cielo_oscuro ? "horizonte_" + to_string(std::clamp(int(m.bioma), 0, 6))
               : m.bioma >= 4  ? "horizonte_namek_oscuro"
               : u.cap >= 6    ? "horizonte_tierra_ocaso"
                               : "horizonte_tierra_oscuro"))
      st::Backdrop(d, a, "fondo_duelo");
  }
  if (premio) return premios();
  if (!duelo && !r.victoria) return derrota();

  // Se dibuja en las medidas de la referencia (1920x1080) y se encoge si la imagen es más estrecha.
  const float ancho = st::GuestImage(ImGui::GetIO()).Size().x - (st::Borders() ? 134 * a.s : 0.f);
  const float sale = u.salida_carta < 0 ? 0.f : (u.edad - u.salida_carta) / res::kSalida;
  const float abre = std::clamp(std::min(u.edad / res::kMarco, 1 - sale), 0.f, 1.f);
  Lienzo g = *this;
  g.a.s = std::min(a.s * 900 / 1080, ancho / 1850);
  const ImVec2 c = a.At(600, 450);
  g.a.p0 = {c.x - 960 * g.a.s, c.y - 540 * g.a.s};

  // Quien gana posa detrás del marco.
  if (duelo && u.saldo_duelo) {
    const bool yo = u.saldo_duelo > 0;
    const string& k = yo ? u.jugador_duelo : u.rival_duelo;
    // Sin figura de vuelo, el modelo de conversación apoyado en el marco.
    if (!figura(k, g.p(460, 185), g.p(1520, 1695), true, u.forma_gana) &&
        (b3::RequiereProveedor(k) || !b3::TieneFichaB3(k))) {
      charla3d::Toma t;
      t.plaza = 2;
      t.derecha = true;
      t.linea = 0;
      t.expresion = "sonrisa";
      charla3d::Dibujar(d, k, yo ? u.vista_jugador : u.vista_rival, g.p(1000, 290), g.p(1850, 1034), t);
    }
  }

  {
    const float w = 1812 * abre, h = 1020 * abre, x = 961 - w / 2, y = 540 - h / 2;
    g.caja(x, y, w, h, C(0x081e30, duelo ? 160 : 224), 24 * abre);
    st::Frame(d, g.p(x, y), g.p(x + w, y + h), g.a.s, false);
  }
  if (abre < 1) return;
  const float e = u.edad;

  // Círculos tenues, el rayo central y las dos bandas.
  d->PushClipRect(g.p(72, 47), g.p(1850, 1033), true);
  for (auto [x, y, rr, k] : {std::array{230.f, 480.f, 160.f, 4.f}, {215.f, 940.f, 590.f, 8.f}, {215.f, 940.f, 510.f, 4.f},
                             {830.f, 795.f, 222.f, 4.f}})
    d->AddCircle(g.p(x, y), rr * g.a.s, C(0xfff2b0, 34), 0, k * g.a.s);
  g.punto(830, 795, 188, C(0xfff2b0, 24));
  d->PopClipRect();
  const bool gana = !duelo || u.saldo_duelo >= 0, pierde = duelo && u.saldo_duelo > 0;
  // Una mitad: franja y su nombre, con el corte inclinado del centro.
  auto mitad = [&](bool der, bool color) {
    const float ext = der ? 1848.f : 72.f, d0 = der ? 1068.f : 892.f, d1 = der ? 992.f : 872.f, d2 = der ? 1046.f : 922.f,
                d3 = der ? 1006.f : 852.f;
    auto tira = [&](float y0, float y1, float x0, float x1, ImU32 fuera, ImU32 dentro) {
      // Dos trozos: recto con degradado y el pico del corte.
      const float recto = der ? std::max(x0, x1) : std::min(x0, x1);
      d->AddRectFilledMultiColor(g.p(std::min(ext, recto), y0), g.p(std::max(ext, recto), y1), der ? dentro : fuera,
                                 der ? fuera : dentro, der ? fuera : dentro, der ? dentro : fuera);
      d->AddTriangleFilled(g.p(recto, y0), g.p(recto, y1), g.p(x0 == recto ? x1 : x0, x0 == recto ? y1 : y0), dentro);
    };
    auto en = [&](float y) {  // x del corte a esa altura
      return y < 256 ? std::lerp(d0, d1, (y - 160) / 96) : std::lerp(d2, d3, (y - 256) / 104);
    };
    const ImU32 claro = color ? C(0xe6faff) : C(0xe9edf2);
    tira(160, 256, en(160), en(255.9f), color ? C(0x4bdcff) : C(0x8d8d8d), claro);
    tira(256, 288, en(256), en(288), color ? C(0x4bdcff) : C(0x8d8d8d), claro);
    const float lim = der ? 1075.f : 850.f;
    for (float y : {160.f, 274.f})
      d->AddRectFilledMultiColor(g.p(std::min(ext, lim), y), g.p(std::max(ext, lim), y + 14),
                                 der ? claro : color ? C(0x0590e0) : C(0x565656), der ? color ? C(0x0590e0) : C(0x565656) : claro,
                                 der ? color ? C(0x0590e0) : C(0x565656) : claro, der ? claro : color ? C(0x0590e0) : C(0x565656));
    const ImU32 papel = C(0xfffbe6);
    auto nombre = [&](float y0, float y1, ImU32 vivo) {
      const float m = der ? 1400.f : 530.f;
      const float x = der ? std::max(en(y0), en(y1)) : std::min(en(y0), en(y1));
      d->AddRectFilledMultiColor(g.p(std::min(ext, m), y0), g.p(std::max(ext, m), y1), der ? vivo : papel, der ? papel : vivo,
                                 der ? papel : vivo, der ? vivo : papel);
      d->AddRectFilledMultiColor(g.p(std::min(m, x), y0), g.p(std::max(m, x), y1), der ? papel : vivo, der ? vivo : papel,
                                 der ? vivo : papel, der ? papel : vivo);
      const float otro = der ? std::min(en(y0), en(y1)) : std::max(en(y0), en(y1));
      d->AddTriangleFilled(g.p(x, y0), g.p(x, y1), g.p(otro, en(y0) == otro ? y0 : y1), papel);
    };
    nombre(288, 324, color ? C(0xff6200) : C(0xb9bab2));
    nombre(324, 360, color ? C(0xffe000) : C(0xe4e5da));
  };
  mitad(false, gana);
  mitad(true, !pierde);
  if (duelo) {
    auto retrato = [&](const string& k, const retratos::Variante& v, bool der, bool vivo) {
      const float x = der ? 1660 : 270;
      d->PushClipRect(g.p(x - 188, 162), g.p(x + 188, 288), true);
      charla3d::Toma t;
      t.plaza = t.derecha = der;
      t.acompanado = t.cabeza = true;
      t.tinte = vivo ? IM_COL32_WHITE : C(0x8b8e94);
      if (!charla3d::Dibujar(d, k, v, g.p(x - 190, 166), g.p(x + 190, 288), t))
        g.cara(k, v, x, 224, 62);
      d->PopClipRect();
      g.txt(der ? 1460 : 470, 324, der ? 640 : 560, 50, Nombre(u, k));
    };
    retrato(u.jugador_duelo, u.vista_jugador, false, gana);
    retrato(u.rival_duelo, u.vista_rival, true, !pierde);
    if (u.saldo_duelo) {  // corona sobre la banda de quien gana
      const float x = gana ? 80 : 1722, y = 290;
      const ImVec2 q[] = {{0, 16}, {30, 40}, {60, 0}, {90, 40}, {120, 16}, {104, 74}, {16, 74}};
      auto v = [&](int i) { return g.p(x + q[i].x, y + q[i].y); };
      for (auto [i, j, k] : {std::array{0, 1, 6}, {1, 2, 3}, {3, 4, 5}, {1, 3, 5}, {1, 5, 6}})
        d->AddTriangleFilled(v(i), v(j), v(k), C(0xf7d67c));
      for (int i = 0; i < 7; ++i) d->AddLine(v(i), v((i + 1) % 7), C(0x6b3c12), 4 * g.a.s);
      g.caja(x + 18, y + 60, 84, 9, C(0xb77a2c));
    }
  }
  g.letrero(960, 110, 420, 96, u.L("RESULTADO", "RESULT"), C(0xffff00), C(0xf0380a));

  // RANGO entra por la izquierda y la letra cae al terminar las filas.
  const float entra = std::clamp((e - res::kMarco) / .4f, 0.f, 1.f);
  if (entra > 0) g.letrero(250 - 500 * (1 - entra) * (1 - entra), 455, 330, 112, u.L("RANGO", "RANK"), C(0xff7a10), C(0xf4f0e6));
  constexpr S letras[] = {S::rank_3d_d, S::rank_3d_c, S::rank_3d_b, S::rank_3d_a, S::rank_3d_s, S::rank_3d_z};
  const auto rango = duelo ? r.rango_duelo : r.rango;
  if (e >= res::kLetra) {
    const float cae = std::clamp((e - res::kLetra) / .2f, 0.f, 1.f), k = 175 * (2.6f - 1.6f * cae);
    if (cae >= 1 && e < res::kLetra + .55f) {
      const float f = (e - res::kLetra - .2f) / .35f;
      g.punto(425, 750, 200 + 120 * f, C(0xffffff, int(120 * (1 - f))));
    }
    if (rango == RangoAR::Ninguno || !g.sprite(letras[int(rango) - 1], 425 - k, 750 - k, 2 * k, 2 * k, C(0xffffff, int(255 * cae))))
      g.txt(425, 750, 330, 200, rango == RangoAR::Ninguno ? "–" : RangoTexto(rango), true);
  }

  // Filas: rótulo a la izquierda, solo las estrellas ganadas a la derecha y doble línea naranja.
  auto linea = [&](float y, const char* s, const string& cifra = {}) {
    const float alto = st::MenuTextFitSize(62 * g.a.s, s, 420 * g.a.s) / g.a.s;
    const float w = alto / st::MenuTextFitSize(alto * g.a.s, s, 1.f);
    g.borde(853, y + 23, 974, 13, C(0xff6a00), 0, 4);
    g.txt(858 + w / 2, y, w + 1, alto, s);
    if (cifra.empty()) return;
    const float wc = 66 / st::MenuTextFitSize(66 * g.a.s, cifra.c_str(), 1.f);
    g.txt(1804 - wc / 2, y - 2, wc + 1, 66, cifra);
  };
  int n = 0;
  auto estrellas = [&](float y, const char* s, int total) {
    const float ini = res::kFilas + .17f * n++;
    if (e < ini) return;
    linea(y, s);
    for (int i = 0; i < total; ++i) {
      const float k = std::clamp((e - ini - .02f * i) / .08f, 0.f, 1.f), m = 37 * (1.6f - .6f * k);
      if (k > 0) g.sprite(S::star_gold, 1776 - 80 * i - m, y - 9 - m, 2 * m, 2 * m);
    }
  };
  if (duelo) {
    estrellas(414, u.L("Tiempo", "Time"), r.estrellas_tiempo);
    estrellas(502, u.L("Técnica", "Tech"), r.estrellas_tercero);
    estrellas(590, u.L("Salud", "Health"), r.estrellas_salud);
  } else {
    estrellas(502, u.L("Misión", "Mission"), r.estrellas_mision);
    estrellas(590, u.L("Protección", "Protection"), r.estrellas_proteccion);
  }
  // El premio se vacía en el total, que ya está guardado.
  const int pago = duelo ? r.premio_base : r.premio_campo;
  // Al acabar la misión el saldo ya incluye lo que se enseña después.
  const int despues = u.partida.Zenies() - (!r.terminada ? 0 : duelo ? r.premio_zeni : r.premio_retos);
  const int pasado = int(pago * std::clamp((e - res::kCuenta) / (res::kFin - res::kCuenta), 0.f, 1.f));
  if (e >= res::kZenie) linea(855, "+Zenie", "+" + to_string(pago - pasado));
  linea(943, "Total", to_string(despues - pago + pasado));
  if (e >= res::kFin) ayuda({{"A", u.L("Continuar", "Continue")}});
}

// Premios de los retos: las cartas salen una a una.
void Lienzo::premios() const {
  const auto& r = u.sim.Resumen();
  const auto& recibidas = u.PremiosCartas();
  const auto b = estilo();
  velo();
  cinta(cu::Tr(IdiomaCartas(), cu::Premios));
  caja(24, 166, 1152, 618, C(0x0a1048, 170), 34);
  borde(24, 166, 1152, 618, C(0xff6a00), 34, 7);
  borde(35, 177, 1130, 596, C(0xff6a00), 26, 3);
  txt(600, 222, 1050, 43, u.L(u.Nodo().titulo_es, u.Nodo().titulo_en), true);
  const int n = int(recibidas.size());
  if (r.premio_retos)
    txt(600, n ? 290 : 430, 850, n ? 44 : 70, string(u.L("Reto cumplido  +", "Challenge cleared  +")) + to_string(r.premio_retos) + " Z", true);
  const float paso = std::min(300.f, 1040.f / std::max(1, n));
  for (int i = 0; i < n; ++i) {
    const float sale = u.edad - .3f * (i + 1), x = 600 + paso * (i + .5f - n * .5f);
    if (sale < 0) break;
    const auto* c = u.cat.BuscarCarta(recibidas[i]);
    if (!c) continue;
    const float k = std::clamp(sale / .18f, 0.f, 1.f), m = 141 * (2 - k);
    sprite(S::reward_burst_bg, x - m, 471 - m, 2 * m, 2 * m, C(0xffffff, int(255 * k)));
    carta(*c, x - 72, 361 - 40 * (1 - k));
    if (std::find(u.nuevas_cartas.begin(), u.nuevas_cartas.end(), c->id) != u.nuevas_cartas.end() &&
        std::find(recibidas.begin(), recibidas.begin() + i, c->id) == recibidas.begin() + i) {
      sprite(S::reward_new_badge, x + 15, 339, 121, 55);
      txt(x + 75, 366, 107, 28, cu::Tr(IdiomaCartas(), cu::Nuevo), true);
    }
    dosLineas(x, 612, paso - 12, 31, cu::NombreCarta(IdiomaCartas(), *c), true);
  }
  // Las fases se anuncian por su título, no por su número.
  string fases;
  for (int id : u.nuevos)
    if (const auto* cap = u.cat.BuscarCapitulo(id / 100))
      for (const auto& nodo : cap->nodos)
        if (nodo.id == id % 100) fases += (fases.empty() ? "" : "  ·  ") + u.L(nodo.titulo_es, nodo.titulo_en);
  float y = n ? 670 : r.premio_retos ? 550 : 400;
  const float alto = n ? 42 : 58;
  auto novedad = [&](const char* que, const string& nombres) {
    if (nombres.empty()) return;
    caja(110, y - alto / 2, 980, alto, C(0x064c7a), 20);
    borde(110, y - alto / 2, 980, alto, oro, 20, 2);
    b.icono(eb::Sello::Abierto, 146, y, alto * .37f);
    txt(615, y, 880, alto * .58f, que + nombres);
    y += alto + (n ? 5 : 16);
  };
  novedad(u.L("Personaje nuevo:  ", "New fighter:  "), u.nuevos_luchadores);
  novedad(u.L("Nueva transformación:  ", "New transformation:  "), u.nuevas_formas);
  novedad(u.L("Fase nueva:  ", "New stage:  "), fases);
  if (!u.guardado_ok) {
    b.icono(eb::Sello::Error, 347, 748, 18);
    txt(620, 748, 470, 28, u.L("No se pudo guardar", "Save failed"));
  }
  ayuda({{"A", u.L("Continuar", "Continue")}});
}

void Lienzo::derrota() const {
  const auto& r = u.sim.Resumen();
  const string clave = u.sim.ClavePiloto().empty() ? u.Mision()->aliados.front().clave : u.sim.ClavePiloto();
  const auto im = st::ImagenFondo(ImGui::GetIO());
  d->AddRectFilled(im.p0, im.p1, C(0x120208, int(150 * std::clamp(u.edad / .4f, 0.f, 1.f))));
  letrero(600, 150, 760, 104, u.L("DERROTA", "DEFEAT"), C(0xd9dde6), C(0x7c1010));
  const float k = std::clamp((u.edad - .2f) / .3f, 0.f, 1.f);
  if (k <= 0) return;
  caja(180, 262, 840, 382, C(0x0a1048, 170), 34);
  borde(180, 262, 840, 382, C(0x9a3a2a), 34, 7);
  charla3d::Toma t;
  t.linea = 0;
  t.expresion = "herido";
  t.tinte = C(int(0xa7 * k) << 16 | int(0xab * k) << 8 | int(0xb8 * k));
  if (!charla3d::Dibujar(d, clave, u.vista_jugador, p(210, 292), p(560, 641), t)) cara(clave, u.vista_jugador, 385, 450, 110);
  const char* motivo = r.motivo_fin == "ciudades_destruidas" ? u.L("Todas las ciudades han caído", "Every city has fallen")
                       : r.motivo_fin == "buu"  ? u.L("Buu ha reunido la energía que necesitaba", "Buu gathered the energy it needed")
                       : r.motivo_fin == "bajas" ? u.L("No queda nadie en pie", "No one is left standing")
                       : r.motivo_fin == "tiempo" ? u.L("Se acabó el tiempo", "Time ran out")
                                                 : u.L("Misión abandonada", "Mission abandoned");
  txt(780, 330, 420, 40, u.L(u.Nodo().titulo_es, u.Nodo().titulo_en), true);
  dosLineas(780, 420, 420, 38, motivo, false);
  txt(780, 540, 420, 30, string(u.L("Zenie conservado  ", "Zenie kept  ")) + to_string(u.partida.Zenies()));
  ayuda({{"X", u.L("Reintentar", "Retry")}, {"A", u.L("Volver al selector", "Return to Stage Select")}});
}

void Lienzo::elegirCarta() const {
  const int idioma = IdiomaCartas();
  const auto tr = [&](cu::Rotulo texto) { return cu::Tr(idioma, texto); };
  fondo("menu_tech_bg");
  cinta(tr(cu::EligeCarta));
  const float tras = u.elegida_en < 0 ? -1.f : u.edad - u.elegida_en;
  const int n = tras < 0 ? int(u.partida.OfertaCarta().size()) : u.cartas_mesa;
  constexpr float mx = 34, my = 160;
  // Mesa: dos filas en zigzag. Los dorsos se cierran en cuanto se elige.
  caja(mx - 18, my - 8, 742, 458, C(0x041734, 190), 14);
  estilo().marco(mx - 18, my - 8, 742, 458);
  auto hueco = [&](int i, bool sel) {
    const float cierre = tras < 0 || i >= n ? 1.f : std::clamp(1 - tras / .25f, 0.f, 1.f);
    const auto z = PlanoCartas::mesa(i, sel, cierre);
    if (z.w > 24) dorso(z.x, z.y, z.w, z.h, i >= n, sel && tras < 0);
  };
  for (int i = 0; i < 9; ++i)
    if (i != u.fila) hueco(i, false);
  hueco(u.fila, true);
  // Panel de la carta descubierta.
  caja(784, 152, 392, 638, C(0x041734, 215), 14);
  estilo().marco(784, 152, 392, 638);
  const auto* c = tras < 0 ? nullptr : u.cat.BuscarCarta(u.carta_elegida);
  if (!c) {
    const bool vacio = u.fila >= n;
    dorso(860, 240, 240, 366, vacio, false);
    txt(980, 676, 340, 38, vacio ? tr(cu::Vacia) : string(tr(cu::Carta)) + "  " + to_string(u.fila + 1) + " / " + to_string(n), !vacio);
    txt(980, 730, 340, 29, vacio ? tr(cu::OtraCarta) : tr(cu::BocaAbajo));
  }
  caja(16, 632, 742, 158, C(0x041734, 215), 14);
  estilo().marco(16, 632, 742, 158);
  if (c && tras > .25f) {
    const float giro = std::clamp((tras - .25f) / .5f, 0.f, 1.f), ancho = std::sin(giro * tau / 4);
    sprite(S::reward_burst_bg, 980 - 190 * giro, 440 - 190 * giro, 380 * giro, 380 * giro);
    if (ancho < .97f) {
      dorso(980 - 144 * (1 - ancho), 220, 288 * (1 - ancho), 440, false, false);
    } else {
      Lienzo g = *this;  // la carta tiene tamaño fijo: se amplía el área
      g.a.p0 = p(836, 220);
      g.a.s = a.s * 2;
      g.carta(*c, 0, 0);
    }
    if (giro >= 1) {
      if (u.carta_nueva && sprite(S::reward_new_badge, 1012, 178, 152, 69))
        txt(1088, 212, 134, 34, tr(cu::Nuevo), true);
      nombreAjustado(980, 711, 340, 36, 24, cu::NombreCarta(idioma, *c), true);
      const string poseidas = string(tr(cu::Posees)) + "  " + to_string(u.partida.CopiasTotales(c->id)) + " / 30";
      txt(980, 755, 340, 25, poseidas);
      parrafoCarta(45, 654, 681, 82, cu::DescCarta(idioma, *c));
      if (u.carta_llena) txt(387, 754, 690, 27, tr(cu::LimiteCopias), true);
    }
  } else if (!c) {
    txt(387, 687, 690, 36, tr(cu::RivalCartas), true);
    txt(387, 741, 690, 31, tr(cu::EligeUna));
  }
  if (!c) ayuda({{"PAD", tr(cu::Seleccionar)}, {"A", tr(cu::Confirmar)}});
  else if (tras >= .75f) ayuda({{"A", tr(cu::Continuar)}});
  if (u.salida_carta >= 0) {
    const auto im = st::ImagenFondo(ImGui::GetIO());
    d->AddRectFilled(im.p0, im.p1, C(0x000000, int(255 * std::clamp((u.edad - u.salida_carta) / .45f, 0.f, 1.f))));
  }
}

// Alto y distancia de la cámara, rumbo, corte y vaivén (grados), campo, y cuánto crecen quien habla y quien escucha.
const std::array<float, 8>& TomaCharla() {
  static const auto t = [] {
    std::array<float, 8> k{14, 60, 0, 18, 2, 22, 1.08f, .94f};
    if (const char* e = std::getenv("DBZ3_TEST_AR_TOMA")) for (float& x : k) { char* f; x = std::strtof(e, &f); if (f == e || !*f) break; e = f + 1; }
    return k;
  }();
  return t;
}
// Los dos de la escena, cada uno en su lado y con los dos en memoria desde el principio; quien aún no ha salido espera fuera de cuadro.
bool Lienzo::charlaMotor(heroe_escena3d::NatEscena& e, string (&voces)[2], const EscenaDialogo* anterior) const {
  const auto no = [&](const char* motivo) { return CharlaReserva(u.escena->id, motivo), false; };
  if (!REXCVAR_GET(dbz3_ar_charla_motor)) return false;
  if (!motor::MenuVivo()) return no("motor sin menú vivo");
  const auto& lineas = u.escena->lineas;
  for (int i = 0; i < int(lineas.size()); ++i) {
    const auto& quien = lineas[i].hablante;
    if (!dlg::Visible(quien) || quien == voces[0] || quien == voces[1]) continue;
    const bool lado = u.escena == &u.escena_cierre ? quien == u.rival_duelo : dlg::Encuadre(*u.escena, i, anterior).derecha;
    if (!voces[lado].empty()) return no("tres voces");
    voces[lado] = quien;
  }
  if (voces[0].empty()) std::swap(voces[0], voces[1]);
  if (voces[0].empty()) return false;   // solo narrador
  const auto* m = u.Mision();
  const std::string_view lugar = dlg::Escenario(m ? std::string_view(m->escenario_b3) : std::string_view{}, false, u.escena->id, u.cap).lugar;
  const int escenario = b3::ResolverEscenario(lugar == "aldea" ? "namek" : lugar == "meseta" ? "canon" : string(lugar).c_str());
  if (escenario < 0) return no("sin escenario");
  e.escenario = -1 - escenario, e.clave = "charla " + u.escena->id;
  // Plano y contraplano: cada vez que cambia quien habla, la cámara corta al otro lado del mismo escenario y se acerca a quien habla.
  const auto& k = TomaCharla();
  const bool derecha = u.fila >= 0 && u.fila < int(lineas.size()) && dlg::Visible(lineas[u.fila].hablante) && lineas[u.fila].hablante == voces[1];
  const float a = (k[2] + (derecha ? -k[3] : k[3]) + k[4] * float(std::sin(ImGui::GetTime() * .25))) * .0174533f;
  const float ojo[3] = {k[1] * std::sin(a), k[0], k[1] * std::cos(a)};
  for (int i = 0; i < 2; ++i) e.ojo[i] = {ojo[0], ojo[1], ojo[2]}, e.mira[i] = {0, k[0], 0};
  e.fov = k[5];
  uint32_t h = uint32_t(escenario);
  for (const auto& v : voces) {
    if (v.empty()) continue;
    auto& f = e.fig.emplace_back();
    if (!FiguraMotor(f, v, retratos::ParaDialogo(u, v))) return no("sin modelo");
    f.charla.x = 9, f.charla.alto = 1, f.charla.mirada = .5f;
    for (const int n : {f.id, f.traje, f.forma}) h = (h ^ uint32_t(n)) * 16777619u;
  }
  e.version = g_charla.version = -2 - int(h & 0xffffff);
  return true;
}

void Lienzo::dialogo() const {
  const auto& lineas = u.escena->lineas;
  const auto& l = lineas[u.fila];
  const bool campo = u.destino == P::Duelo && !u.sim.EsDueloDirecto();
  const auto& capitulo = *u.cat.BuscarCapitulo(u.cap);
  const bool prologo = u.pantalla == P::Narracion;
  const auto& texto = u.TextoActual();
  const size_t visibles = u.BytesVisibles();
  const bool narrador = prologo || (l.hablante == "nar" && !campo);
  const auto marcoVisible = st::ImagenFondo(ImGui::GetIO());
  const float margenLateral = st::Borders() ? 86.f * st::GameArea(ImGui::GetIO()).s : 0.f;
  const float mitad = std::min(1031.f, ((marcoVisible.p1.x - marcoVisible.p0.x) * .5f - margenLateral) / a.s - 36.f);
  const float separacion = mitad * .57f;
  const auto* anterior = u.interludio && u.escena->id == u.Nodo().dialogo_fin
                             ? u.cat.BuscarDialogo(u.Nodo().dialogo_inicio) : nullptr;
  auto pedida = std::make_shared<heroe_escena3d::NatEscena>();
  string voces[2];   // quién ocupa cada lado
  const bool conMotor = !prologo && !campo && charlaMotor(*pedida, voces, anterior);
  if (!conMotor) g_charla = {};
  const bool pinta = g_charla.Lista();
  g_charla.velo = pinta ? std::max(0.f, g_charla.velo - ImGui::GetIO().DeltaTime / .25f) : 1.f;
  if (narrador) {
    if (conMotor) motor::PedirMenu(pedida, nullptr, 0, 0, false);
    if (!fondo("narration_clouds_bg")) espacio();
    if (!NueveCortesAR(d, "narration_parchment_9slice", p(37, 167), p(1163, 702), 59 * a.s)) marco(37, 167, 1126, 535);
    txt(600, 251, 941, 43,
        prologo ? u.L(capitulo.nombre_es, capitulo.nombre_en) : u.L(u.Nodo().titulo_es, u.Nodo().titulo_en), true);
    // Ajuste multilínea sobre el pergamino, sin una segunda caja de diálogo.
    auto* f = ImGui::GetFont();
    float fs = 40 * a.s;
    auto dim = f->CalcTextSizeA(fs, 1e6f, 931 * a.s, texto.c_str());
    while (dim.y > 298 * a.s && fs > 14 * a.s) {
      fs *= .93f;
      dim = f->CalcTextSizeA(fs, 1e6f, 931 * a.s, texto.c_str());
    }
    auto pos = p(600 - dim.x / (2 * a.s), 446 - dim.y / (2 * a.s));
    d->AddText(f, fs, {pos.x + 2 * a.s, pos.y + 2 * a.s}, tinta, texto.c_str(), texto.data() + visibles, 931 * a.s);
    d->AddText(f, fs, pos, blanco, texto.c_str(), texto.data() + visibles, 931 * a.s);
  } else {
    const auto* m = u.Mision();
    if (!campo) {
      const auto& id = u.escena->id;
      const bool noche = m && m->cielo_oscuro;
      const auto bg = dlg::Escenario(m ? std::string_view(m->escenario_b3) : std::string_view{}, noche, id, u.cap);
      const bool estacion = REXCVAR_GET(dbz3_ar_estacion_sur) &&
          (id == "cap1_int0_a" || id == "cap1_int0_b");
      // Conservar el contraste de los personajes, del texto y de los controles.
      const ImU32 luzFondo = noche ? IM_COL32(105, 121, 177, 255) : IM_COL32_WHITE;
      const auto* local = retratos::PaisajeLocal(bg.lugar);
      const auto dibujar = [&](const string& nombre, ImU32 tinte) {
        return DibujarImagenAR(d, nombre, marcoVisible.p0, marcoVisible.p1, true, (tinte & 0xffffff) | ImU32(255 * g_charla.velo) << 24);
      };
      const bool hayEstacion = estacion && dibujar("dlg_estacion_sur", IM_COL32_WHITE);
      const bool hayLocal = !hayEstacion && local && dibujar(local->nombre, luzFondo);
      if (u.smoke) u.paisaje_probado = hayLocal;
      if (!hayEstacion && !hayLocal && !(bg.panorama && dibujar(bg.panorama, luzFondo)) &&
          !dibujar("dlg_bg_" + to_string(bg.alternativo), bg.alternativo == 6 ? IM_COL32_WHITE : luzFondo) && !pinta)
        st::Backdrop(d, a, "fondo_duelo");
      if (noche && pinta) d->AddRectFilled(marcoVisible.p0, marcoVisible.p1, C(0x0a1040, int(48 * (1 - g_charla.velo))));
    }
    if (conMotor && u.montaje >= 0) motor::PedirMenu(pedida, nullptr, 0, 0, false);
    if (u.montaje >= 0) return;
    auto plano = dlg::Encuadre(*u.escena, u.fila, anterior);
    if (u.escena == &u.escena_cierre) {
      // Cada uno conserva su lado del duelo. Quien responde no aparece hasta que habla.
      plano.derecha = l.hablante == u.rival_duelo;
      if (!u.fila) plano.escucha = nullptr;
    }
    const bool derecha = plano.derecha;
    const bool relevo = u.fila > 0 && plano.escucha && lineas[u.fila - 1].hablante == plano.escucha->hablante;
    auto personaje = [&](const string& clave, bool lado, bool activo) {
      if (!dlg::Visible(clave)) return;
      const auto pose = dlg::Colocar(u.edad, u.salida_dialogo, u.fila == 0, activo, relevo);
      const auto v = retratos::ParaDialogo(u, clave);
      const float alto = std::min(578.f, mitad * .92f);
      const float distancia = separacion + pose.margen;
      const float cx = 600 + (lado ? distancia : -distancia);
      const float pie = 651 + pose.descenso;
      if (const size_t i = voces[0] == clave ? 0 : 1; conMotor && i < pedida->fig.size()) {
        // La misma caja que usa el otro dibujante, en medias alturas de la imagen.
        const float hy = (marcoVisible.p1.y - marcoVisible.p0.y) * .5f;
        const auto g = charla3d::GestoDe(activo ? std::string_view(l.expresion) : plano.gesto);
        static constexpr int kAccion[][2] = {{0x000, 240}, {0x280, 180}, {0x281, 180}, {0x2A0, 240}, {0x09A, 60}, {0x24A, 90}, {0x259, 90}, {-1, 0}};   // las de charla3d::Clip
        auto& q = pedida->fig[i].charla;
        q.habla = activo && visibles < texto.size(), q.tensa = g.boca == 1, q.mantener = g.mantener;
        q.linea = activo ? u.fila : -1, q.peso = g.peso, q.gesto = g.peso > 0 ? kAccion[g.clip][0] : -1, q.tope = kAccion[g.clip][1];
        q.mirada = charla3d::Mirada(lado, plano.escucha != nullptr) * .75f;   // 12 grados más a cámara que el otro dibujante
        q.x = (p(cx, 0).x - (marcoVisible.p0.x + marcoVisible.p1.x) * .5f) / hy;
        q.pie = ((marcoVisible.p0.y + marcoVisible.p1.y) * .5f - p(0, pie).y) / hy, q.alto = alto * a.s / hy * TomaCharla()[activo ? 6 : 7];
        if (pinta) { if (activo) u.c38.busto = true; return; }
      }
      charla3d::Toma t;
      t.plaza = t.derecha = lado;
      t.esperado = true;
      t.acompanado = plano.escucha != nullptr;
      t.saliendo = activo && visibles < texto.size();
      t.linea = activo ? u.fila : -1;
      t.expresion = activo ? std::string_view(l.expresion) : plano.gesto;
      t.tinte = IM_COL32(pose.luz, pose.luz, pose.luz, 255);
      // La figura acaba bajo el borde del cuadro: ni capas ni brazos asoman por sus lados.
      d->PushClipRect(marcoVisible.p0, {marcoVisible.p1.x, std::min(marcoVisible.p1.y, p(0, 622).y)}, true);
      const bool modelo = charla3d::Dibujar(d, clave, v, p(cx - alto * .511f, pie - alto), p(cx + alto * .511f, pie), t);
      d->PopClipRect();
      if (modelo) {
        if (activo) u.c38.busto = charla3d::EnPantalla(lado).dibujado;
        return;
      }
      // Sin modelo: su cara del marcador y su nombre, en pequeño. Las láminas antiguas ya no se usan.
      const auto& voz = activo ? l : *plano.escucha;
      const auto& nombre = u.L(voz.nombre_es, voz.nombre_en);
      const float signo = lado ? -1.f : 1.f;
      const float ancho = std::min(385.f, mitad * .81f);
      const float x = 600 - signo * mitad * .57f;
      const float y = 486 + pose.descenso * .25f;
      const float icono = x - signo * (ancho * .5f - 43);
      const ImU32 acento = activo ? oro : luz;
      caja(x - ancho * .5f, y - 34, ancho, 68, C(0x07192f, 238), 7);
      borde(x - ancho * .5f, y - 34, ancho, 68, acento, 7, 3);
      const bool hayCara = bool(retratos::Cara(clave.c_str(), v));   // sin cara, solo el nombre: nada de iniciales
      if (hayCara) {
        punto(icono, y, 55, tinta);
        punto(icono, y, 51, acento);
        punto(icono, y, 47, C(0x154669));
        cara(clave, v, icono, y, 39);
      }
      txt(hayCara ? x + signo * 48 : x, y, ancho - (hayCara ? 124 : 40), 37, nombre.empty() ? Nombre(u, clave) : nombre, activo);
    };
    if (plano.escucha) personaje(plano.escucha->hablante, !derecha, false);
    personaje(l.hablante, derecha, true);
    if (conMotor) motor::PedirMenu(pedida, nullptr, 0, 0, false);
    // El resto de la escena se va cargando mientras se lee.
    if (!pinta) for (const auto& otra : lineas)
      if (dlg::Visible(otra.hablante)) charla3d::Adelantar(otra.hablante, retratos::ParaDialogo(u, otra.hablante), true);
    // El motor pinta el cuerpo entero: bajo el cuadro, los pies se pierden en sombra.
    if (pinta) d->AddRectFilledMultiColor({marcoVisible.p0.x, p(0, 640).y}, marcoVisible.p1, C(0x07192f, 0), C(0x07192f, 0), C(0x07192f, 255), C(0x07192f, 255));
    st::Speech(d, p(600 - mitad, 608), p(600 + mitad, 883), a.s, texto,
               dlg::Visible(l.hablante) ? (derecha ? .785f : .215f) : -1.f, visibles, 62.f);
  }
  if (!narrador) {
    if (visibles == texto.size() && u.salida_dialogo < 0) {
      // alineado por la derecha dentro del bocadillo: una tecla ancha («Espacio») ya no se sale
      const float alto = (st::JuegoIconos() == "keyboard" ? 46.f : 66.f) * a.s;
      st::Glyph(d, "A", {p(600 + mitad - 26, 0).x - st::Glyph(nullptr, "A", {}, alto), p(0, 838).y}, alto);
    }
    return;
  }
  if (visibles == texto.size()) imagen("next_arrow_green", 1097 + 6 * std::sin(t * 5), 622, 49, 32);
  ayuda({{"A", visibles < texto.size() ? u.L("Completar", "Reveal") : u.L("Avanzar", "Next")}, {"START", u.L("Saltar", "Skip")}});
}

void Lienzo::transicion() const {
  auto banner = [&](S clave, const char* texto) {
    if (!sprite(clave, 111, 331, 978, 179)) estilo().estela(600, 425, 390, 69, t);
    txt(600, 416, 744, 67, texto, true);
  };
  if (u.pantalla == P::InicioCampo) {
    if (u.edad < u.IntroS()) return;
    if (u.edad < u.IntroS() + 1) return banner(S::banner_mission, u.L("Misión", "Mission"));
    if (!NueveCortesAR(d, "field_notice_box_9slice", p(122, 306), p(1078, 585), 52 * a.s)) marco(122, 306, 956, 279);
    txt(600, 365, 769, 40, u.L("Objetivo de la misión", "Mission objective"), true);
    const auto& m = *u.Mision();
    txt(600, 472, 856, 35, u.L(m.objetivo_es, m.objetivo_en));
  } else if (u.pantalla == P::Carga) {
    fondo("menu_tech_bg");
    if (!sprite(S::loading_emblem, 501, 305, 198, 198)) estilo().icono(eb::Sello::Carga, 600, 404, 76, t);
    sprite(S::loading_ticker, -41, 707, 1282, 57);
    txt(600, 735, 855, 39, u.L("Cargando…", "Loading…"));
    if (u.cadena > 0) {
      sprite(S::badge_chain, 43, 82, 211, 65);
      txt(148, 114, 180, 34, u.L("Racha", "Streak"), true);
      txt(298, 114, 80, 40, to_string(u.cadena + 1), true);
    }
    if (u.edad < .13f) caja(-500, 0, 2200, 900, C(0xffffff, int(255 * (1 - u.edad / .13f))));
  } else {
    auto& r = u.sim.Resumen();
    if (u.sim.EsDueloDirecto()) espacio();
    if (u.edad < .91f) {
      if (r.motivo_fin == "tiempo") return banner(S::banner_time_up, u.L("Fin del tiempo", "Time is up"));
      if (!r.victoria) return banner(S::banner_cond_failed, u.L("Objetivo fallido", "Objective missed"));
      if (!u.sim.EsDueloDirecto()) return banner(S::banner_mission_complete, u.L("Objetivo cumplido", "Objective met"));
    }
    if (!r.victoria)
      banner(S::banner_mission_failed, u.L("Misión fallida", "Mission failed"));
    else if (u.sim.EsDueloDirecto())
      banner(S::banner_stage_clear, u.L("Duelo ganado", "Duel won"));
    else
      banner(S::banner_field_clear, u.L("Zona asegurada", "Area secured"));
  }
}

}  // namespace

void Interfaz::DibujarMenu(const ImGuiIO& io, ImDrawList* dl) {
  auto a = st::GameArea(io);
  const auto im = st::ImagenFondo(io);
  if (a.s <= 0) return;
  if (pantalla == P::Titulo && portada::Pintar(*this, io, dl)) return;
  dl->PushClipRect(im.p0, im.p1, true);
  if ((!SobreMapa() || sim.EsDueloDirecto()) && !(pantalla == P::Dialogo && g_charla.Lista())) {
    bool cielo = pantalla == P::Titulo || pantalla == P::Reinicio || pantalla == P::Extras ||
                 pantalla == P::Confirmar || pantalla == P::Dificultad;
    bool tecnico = pantalla == P::Equipo || pantalla == P::Cartas;
    auto top = cielo ? C(0x0067c7) : tecnico ? C(0x092e59) : C(0x040718);
    auto bot = cielo ? C(0xdfedfa) : tecnico ? C(0x187d97) : C(0x143965);
    dl->AddRectFilledMultiColor(im.p0, im.p1, top, top, bot, bot);
  }
  // Con stretch a 4:3 las dos tiras ocupan parte del rectángulo de juego.
  if (st::Borders() && a.p0.x - im.p0.x < 75 * a.s) {
    a.p0 = a.At(72, 54);
    a.s *= .88f;
  }
  if (pantalla == P::Equipo || pantalla == P::Cartas) {
    // En 4:3 restar hasta 80 unidades a cada lateral antes de reducir la letra.
    const float escala = std::min(a.s, Lienzo::anchoEditor(io) / 1440.f);
    a.p0 = a.At(600 * (1 - escala / a.s), 450 * (1 - escala / a.s));
    a.s = escala;
  }
  Lienzo g{dl, a, float(ImGui::GetTime()), *this};
  if (REXCVAR_GET(dbz3_window_focused) && (pantalla == P::Cartas || pantalla == P::ElegirCarta ||
                                            (pantalla == P::Equipo && accion == Accion::Abrir)))
    g.ratonCartas(io);
  switch (pantalla) {
    case P::Titulo:
    case P::Dificultad:
    case P::Reinicio:
    case P::Confirmar:
    case P::Extras:
      g.titulo();
      break;
    case P::Capitulos:
      g.capitulos();
      break;
    case P::Fases:
      g.fases();
      break;
    case P::Equipo:
    case P::Cartas:
      g.equipo();
      break;
    case P::BalanceDuelo:
    case P::Resultado:
    case P::Recompensa:
      g.resultado();
      break;
    case P::ConfirmarCampo:
    case P::Informe: {
      if (!g.fondo("menu_tech_bg")) g.espacio();
      g.cinta(L("Misión", "Mission"));
      auto& m = *Mision();
      g.marco(98, 174, 1004, 618);
      g.txt(600, 243, 898, 49, L(m.titulo_es, m.titulo_en), true);
      bool mapa = g.imagen(m.bioma >= 4 ? "worldmap_namek" : "worldmap_earth", 138, 287, 323, 242);
      if (mapa) {
        // Anclas visuales de los biomas terrestres según el encuadre de geo() de generar_b3hd.py.
        // Capital del Oeste, llanura, barranco e islas. Namek conserva sus coordenadas.
        static constexpr float tierra[4][2] = {{710,463},{765,591},{910,530},{1536,808}};
        float x = 215 + (m.bioma % 4) * 58.f, y = 359 + (m.bioma % 3) * 47.f;
        if (m.bioma >= 0 && m.bioma < 4) {
          x = 138 + 323 * (tierra[m.bioma][0] - 185) / 1550.f;
          y = 287 + 242 * (tierra[m.bioma][1] - 12) / 1162.f;
        }
        g.punto(x, y, 16 + 4 * std::sin(g.t * 5), oro);
        g.punto(x, y, 9, C(0xd91e21));
      }
      st::Speech(dl, g.p(mapa ? 475 : 145, 287), g.p(1055, 531), a.s * (mapa ? .76f : 1.f),
                 L(m.resumen_es, m.resumen_en).c_str(), -1);
      if (edad < 1.f) g.estilo().destello(141, 572, 19, edad);
      g.txt(600, 572, 900, 33, L(m.objetivo_es, m.objetivo_en), true);
      int i = 0;
      for (auto& reto : m.retos) {
        if (i == 4) break;
        g.txt(600, 625 + i++ * 37, 896, 26, L(reto.desc_es, reto.desc_en));
      }
      if (escenario >= 0 && aviso_s <= 0) g.txt(600, 773, 880, 24, escenarios::Nombre(escenario), true);
      g.ayuda({{"B", L("Volver", "Back")},
               {"LB", L("Equipo", "Team Edit")},
               {"RB", L("Escenario y música", "Stage and music")},
               {"Y", L("Editar cápsulas", "Edit Skills")},
               {"X", capsulas_custom ? "Custom" : "Normal"},
               {"A", L("Iniciar misión", "Start mission")}});
      if (pantalla == P::ConfirmarCampo)
        g.confirmar(m.duelo_directo ? L("¿Iniciar duelo?", "Begin duel?") : L("¿Iniciar misión?", "Begin mission?"), !fila);
      break;
    }
    case P::Narracion:
    case P::Dialogo:
      g.dialogo();
      break;
    case P::ElegirCarta:
      g.elegirCarta();
      break;
    case P::InicioCampo:
    case P::FinCampo:
    case P::Carga:
      g.transicion();
      break;
    case P::Duelo: {
      if (choque) break;  // la onda se dibuja sobre el mapa
      const auto s = sim.SolicitudActual();
      if (sim.EsDueloDirecto()) {
        auto& m = *Mision();
        const char* noche = m.bioma >= 4 ? "horizonte_namek_oscuro"
                            : cap >= 6   ? "horizonte_tierra_ocaso"
                                         : "horizonte_tierra_oscuro";
        if (!m.cielo_oscuro || !g.fondo(noche)) st::Backdrop(dl, a, "fondo_duelo");
      }
      const auto r = retratos::ParaAR(s.rival_clave, s.forma_r);
      const auto j = retratos::ParaAR(s.jugador_clave, s.forma_j);
      if (!g.busto(s.rival_clave, r, 927, 126, 453, true)) g.cara(s.rival_clave, r, 948, 345, 145);
      if (!g.busto(s.jugador_clave, j, 273, 126, 453, false)) g.cara(s.jugador_clave, j, 252, 345, 145);
      g.estilo().estela(600, 343, 159, 44, g.t);
      if (!retratos::Versus(dl, g.p(482, 235), g.p(718, 449))) st::TitleText(dl, a, 600, 343, 172, "VS", 1.3f);
      g.caja(42, 526, 1116, 61, C(0x061631, 204), 23);
      g.txt(252, 556, 394, 37, Nombre(*this, s.jugador_clave), true);
      g.txt(948, 556, 394, 37, Nombre(*this, s.rival_clave));
      st::Speech(dl, g.p(122, 627), g.p(1078, 777), a.s,
                 sim.EsDueloDirecto()
                     ? L("¡Vamos allá!", "Let's go!")
                     : L("¡Yo me encargo! Proteged las ciudades.", "Leave this to me! Protect the cities."),
                 .18f);
      g.ayuda({{"A", L("Combatir", "Fight")}, {"START", L("Saltar", "Skip")}});
      break;
    }
    case P::Pausa: {
      const float x = sim.EsDueloDirecto() ? 600 : 1000;
      if (sim.EsDueloDirecto()) g.espacio();
      g.marco(x - 184, 232, 368, 329);  // entre la leyenda y la ficha de la ciudad
      g.txt(x, 289, 309, 44, L("Pausa", "Pause"), true);
      const char* acciones[] = {L("Reanudar", "Resume"), L("Cartas", "Cards"), L("Salir", "Exit")};
      for (int i = 0; i < 3; i++) g.fila(x - 160, 326 + i * 73, 320, 69, acciones[i], fila == i);
      g.ayuda({{"LB", ""}, {"RB", L("Ciudad", "City")}, {"X", L("Reiniciar", "Restart")}, {"B", L("Volver", "Back")}, {"A", L("Seleccionar", "Select")}});
      break;
    }
    case P::Creditos: {
      const bool alternativo = Nodo().fila != 2;
      if (alternativo) {
        if (!DrawAtlasSprite(dl, S::ending_alt_dusk, im.p0, im.p1) && !g.fondo("horizonte_tierra_ocaso")) g.espacio();
      } else if (!g.fondo("credits_clouds_bg"))
        g.espacio();
      constexpr S bolas[] = {S::credits_dball_1, S::credits_dball_2, S::credits_dball_3, S::credits_dball_4,
                             S::credits_dball_5, S::credits_dball_6, S::credits_dball_7};
      for (int i = 0; i < 7; i++) {
        float ang = tau * i / 7 + edad * .43f;
        float x = 600 + 545 * std::cos(ang), y = 407 + 310 * std::sin(ang), r = 54 + 19 * std::sin(ang);
        if (!g.sprite(bolas[i], x - r, y - r, 2 * r, 2 * r)) g.bola(x, y, r, i + 1);
      }
      g.caja(214, 221, 772, 361, C(0x061831, 165), 46);
      st::TitleText(dl, a, 600, 291, 695, "ANOTHER ROAD", 1.21f);
      int misiones = 0;
      for (const auto& c : cat.capitulos)
        for (const auto& n : c.nodos)
          if (n.mision_id > 0 && partida.NodoSuperado(c.capitulo, n.id)) ++misiones;
      g.txt(600, 374, 822, 38,
            L("Misiones superadas  ", "Missions cleared  ") + to_string(misiones) + " / " +
                to_string(cat.misiones.size()),
            true);
      dl->PushClipRect(g.p(239, 419), g.p(961, 553), true);
      for (int i = 0; i < 7; i++) {
        const auto& c = cat.capitulos[i];
        float y = 552 + 65 * i - std::min(edad, 11.f) * 57;
        if (y > 398 && y < 579) g.txt(600, y, 684, 29, to_string(i + 1) + "  ·  " + SinNumero(L(c.nombre_es, c.nombre_en)));
      }
      dl->PopClipRect();
      if (edad > 9.7f) g.txt(600, 496, 706, 32, L("2026  ·  Equipo de Another Road  ·  MIT",
                                                        "2026  ·  Another Road contributors  ·  MIT"));
      if (edad > 1.3f) {
        g.sprite(alternativo ? S::banner_bad_end : S::ending_thank_you, 201, 593, 798, 159);
        g.txt(600, 672, 668, 47, alternativo ? L("Futuro incierto", "Uncertain future")
                                           : L("¡Gracias por jugar!", "Thanks for playing!"), true);
      }
      g.ayuda({{"A", L("Volver al selector", "Return to Stage Select")}});
      break;
    }
    case P::Error:
      g.cinta("Another Road");
      g.estilo().icono(eb::Sello::Error, 137, 301, 23);
      st::Speech(dl, g.p(174, 254), g.p(1086, 644), a.s, aviso.c_str(), -1);
      g.ayuda({{"B", "HUB"}});
      break;
    default:
      break;
  }
  if (guardar_s > 0 && pantalla == P::Fases) {
    g.velo();
    g.marco(240, 328, 720, 230);
    g.estilo().icono(guardar_s > .68f ? eb::Sello::Carga
                     : guardado_ok    ? eb::Sello::Guardar
                                      : eb::Sello::Error,
                     347, 441, 41, g.t);
    g.txt(652, 441, 477, 37, guardado_ok ? L("Partida guardada", "Game saved") : L("Error al guardar", "Save failed"),
          true);
  }
  if (!SobreMapa() && pantalla != P::Dialogo && pantalla != P::Narracion) g.estilo().barrido(edad / .18f, 1200, 820);
  if (accion != Accion::Ninguna) {
    if (accion == Accion::Vaciar) {
      g.confirmar(L("¿Quitar todas las cartas?", "Remove all cards?"), aceptar, Nombre(*this, Clave()));
    } else if (accion == Accion::Reiniciar || accion == Accion::Salir) {
      g.confirmar(accion == Accion::Salir ? L("¿Volver a la selección de fase?", "Return to Stage Select?")
                                          : L("¿Reiniciar la misión?", "Restart the mission?"),
                  aceptar, L("Se pierde el avance de la misión", "Mission progress will be lost"));
    } else if (accion == Accion::Senzu) {
      const int i = sim.AliadoParaSenzu();
      g.confirmar(L("¿Dar una semilla senzu?", "Give a Senzu Bean?"), aceptar, i < 0 ? "" : sim.NombreUnidad(i, es));
    } else {
      g.confirmarCompra();
    }
  } else if (aviso_s > 0 && pantalla != P::Error && pantalla != P::Dialogo) {
    const float y = pantalla == P::Cartas ? 813.f : 770.f;
    if (pantalla == P::Cartas) {
      g.panelCartas({176, y - 22, 848, 44}, C(0x263e48));
      g.txt(600, y, 802, 28, aviso, true);
    } else {
      g.estilo().banda(154, y, 892, eb::Sello::Nueva, g.t);
      g.txt(620, y, 752, 32, aviso, true);
    }
  }
  st::Sides(dl, st::GameArea(io));
  dl->PopClipRect();
}

}  // namespace dbz3::another_road
