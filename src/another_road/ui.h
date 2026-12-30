// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "dialogo_ar.h"
#include "retratos.h"
#include "sim.h"
#include "tactica.h"
#include "../launcher/i18n.h"

namespace dbz3::another_road {

enum Boton : unsigned {
  Arriba = 1,
  Abajo = 2,
  Izquierda = 4,
  Derecha = 8,
  Start = 16,
  Back = 32,
  LB = 256,
  RB = 512,
  A = 4096,
  B = 8192,
  X = 16384,
  Y = 32768,
  LT = 65536,
  RT = 131072,
  Hud = 262144
};

struct Mando {
  unsigned pulso = 0;
  float x = 0, z = 0, giro = 0;
  bool dash = false;
  int Horizontal() const { return int(bool(pulso & Derecha)) - int(bool(pulso & Izquierda)); }
  int Vertical() const { return int(bool(pulso & Abajo)) - int(bool(pulso & Arriba)); }
};

enum class Pantalla {
  Titulo,
  Dificultad,
  Confirmar,
  Reinicio,
  Extras,
  Capitulos,
  Fases,
  Equipo,
  Cartas,
  Informe,
  Narracion,
  Dialogo,
  ConfirmarCampo,
  InicioCampo,
  FinCampo,
  Carga,
  Mapa,
  Pausa,
  Duelo,
  EsperandoResultadoCombate,
  BalanceDuelo,
  ElegirCarta,
  Resultado,
  Recompensa,
  Creditos,
  EditorB3,
  RuedaB3,
  CampoB3,
  Error
};

namespace b3 { struct ResultadoCombate; }

// Certificación consecutiva de las 38 misiones (DBZ3_TEST_ANOTHER_ROAD=campana38).
// Sin esa variable, activo queda en false y ningún camino cambia.
struct Paso38 {
  int cap = 0, nodo = -1, pase = 0, nativos = 0, sinteticos = 0, intentos = 0;
  int lineas = 0, bustos = 0, zenies = 0;
  bool foto_refuerzo = false;
  bool equipo_visto = false, lanzado = false, vuelo_ok = false, resultado = false;
  float espera_vuelo = 0;
  std::string linea, contada, equipo, vuelo, premio, sin_busto;
};
struct Campana38 {
  bool activo = false, iniciado = false, busto = false, capturas = false, fin = false;
  bool rapida = false;
  bool Rapida() const { return activo && rapida && !capturas; }
  int desde = 1, hasta = 38, max_nativos = 999, jugadas = 0;
  int recorrido = 0;  // capturas de pausa, cartas y semilla
  std::string finales = "AB";
  Paso38 paso;
  std::set<std::pair<int, int>> hechos;  // misión, pase
};

// Sólo lo modifica el hilo de dibujo. Catálogo y campaña permanecen en la misma
// dirección desde Iniciar hasta que la simulación deja de usar sus referencias.
struct Interfaz {
  CatalogoAR cat;
  CampanaAR partida;
  SimMapa sim;
  ComparacionAR comparacion;
  std::filesystem::path archivo;
  Pantalla pantalla = Pantalla::Titulo, destino = Pantalla::Fases;
  int fila = 0, cap = 1, nodo = 0, miembro = 0, slot = 4, dificultad = 1;
  bool es = true, guardado = false, tablero = false, cambios = false;
  bool interludio = false, guardado_ok = false, figura_lista = false;
  const EscenaDialogo* escena = nullptr;
  std::string aviso;
  float aviso_s = 0, edad = 0;
  float salida_dialogo = -1.f;
  double acumulador = 0;
  unsigned pendientes = 0;
  bool rueda = false;
  // Contacto en el mapa: P::Duelo muestra la onda y pasa solo al combate. En los reintentos, al
  // volver de la pausa y en los duelos directos queda la pantalla VS, que espera un botón.
  bool choque = false, choque_sonado = false;
  bool dash_oido = false;
  std::string aviso_oido;
  size_t batallas_oidas = 0;
  int foco_rival_oido = -2, foco_aliado_oido = -2;
  float ciudades_oidas = -1;
  double golpe_oido = 0;
  int orden = 0, aliado = -1;
  std::vector<int> nuevos;
  std::string nuevas_formas, nuevos_luchadores;  // nombres que anuncia la pantalla de premios
  EscenaDialogo escena_reglas;                   // explicación sobre el mapa en la primera misión
  int escenario = -1;
  bool campo_abierto = false, campo_probado = false;
  bool editor_visible = false, capsulas_custom = false;
  int editor_estable = 0, pestana = 0, cursor_ciudad = 0, cadena = 0;
  int filtro_tienda = 0;
  bool desde_informe = false, desde_pausa = false;
  float guardar_s = 0, recoger_s = 0, semilla_s = 0;
  std::vector<std::string> nuevas_cartas;
  std::vector<std::string> cartas_recibidas;
  bool CartasDetalle() const;
  void RegistrarAlbum() const;
  void RegistrarPartida(const char* accion) const;
  void SemillaPrueba();
  int paso_cartas = 0;
  bool retos_prueba = false;
  std::string jugador_duelo, rival_duelo;
  retratos::Variante vista_jugador, vista_rival;
  int saldo_duelo = 0, forma_gana = 0;
  int paso_sonado = 0;  // sonidos ya dados en el resultado o en los premios
  void TrasResultado();
  // Cierre de un duelo del mapa: elegir carta y, después, unas palabras de los dos.
  EscenaDialogo escena_cierre;
  std::string carta_elegida;
  float elegida_en = -1.f, salida_carta = -1.f;  // salida_carta: cierre de la elección y del resultado
  int plaza_oferta = -1, cartas_mesa = 0;
  bool oferta_suelta = false;  // quedó pendiente al cerrar el juego; vuelve a Fases
  bool carta_nueva = false, carta_llena = false;
  void ResolverDuelo(const b3::ResultadoCombate& r);
  void PrepararCierre(const SolicitudDuelo& s, bool victoria);
  void TrasDuelo();
  void TomarCarta();
  const std::vector<std::string>& PremiosCartas() const;
  std::string compra_nueva;
  enum class Accion { Ninguna, Comprar, Abrir, Vaciar, Reiniciar, Salir, Senzu };
  Accion accion = Accion::Ninguna;
  bool aceptar = false, linea_completa = false;
  int ranura_pendiente = -1;
  const DefCarta* compra_pendiente = nullptr;
  void Confirmar(Accion tipo, int ranura = -1, const DefCarta* carta = nullptr);
  void ResolverConfirmacion(const Mando& mando);
  const std::string& TextoActual() const;
  size_t BytesVisibles() const;
  std::vector<const DefCarta*> Album() const;
  bool SobreMapa() const {
    return pantalla == Pantalla::Mapa || pantalla == Pantalla::Pausa || pantalla == Pantalla::Duelo || pantalla == Pantalla::InicioCampo ||
           pantalla == Pantalla::FinCampo || pantalla == Pantalla::Resultado ||
           pantalla == Pantalla::Recompensa || (pantalla == Pantalla::Dialogo && destino == Pantalla::Duelo);
  }
  float inicio_x = 0, inicio_z = 0;
  bool smoke = false, foto = false, equipo_probado = false, mapa_probado = false;
  bool radar_probado = false, recarga_probada = false, duelo_probado = false;
  bool editor_probado = false;
  int vuelo_prueba = -1, vuelo_pendiente = 0;
  float espera_piloto = 0;
  bool piloto_animado = false;
  float refuerzo_s = 0;  // tiempo real mirando a los refuerzos
  bool paisaje_probado = false;
  const void* escena_montada = nullptr;
  float montaje = -1;  // >= 0: segundos esperando a que lleguen los modelos de la escena
  bool Montando(float dt);
  bool rueda_probada = false, creditos_probados = false, plantilla_probada = false, editor_foto_y = false, editor_foto_informe = false;
  int paso_bot = 0;
  float espera_bot = 0;
  std::array<int, 9> stats_antes{};
  std::array<std::array<int, 9>, 3> stats_equipo{};  // tienda: la carta puede acabar en cualquiera de los 3 miembros

  const char* L(const char* esp, const char* eng) const { return esp ? dbz3::i18n::T(esp, eng) : eng; }
  const std::string& L(const std::string& esp, const std::string& eng) const { return es && !esp.empty() ? esp : eng; }
  const DefNodoCapitulo& Nodo() const { return cat.BuscarCapitulo(cap)->nodos[nodo]; }
  const DefMision* Mision() const { return cat.BuscarMision(Nodo().mision_id); }
  const DefMision* mision_equipo = nullptr;
  int Plazas() const {
    return mision_equipo ? CupoEquipo(*mision_equipo) : 3;
  }
  int FormaEquipo() const {
    return mision_equipo ? FormaPermitida(cat, partida, *mision_equipo, miembro, Clave(), partida.FormaElegida(Clave())) : 0;
  }
  void AbrirEquipo(bool informe);
  // Duracion del barrido de camara del arranque de campo: `intro_ticks` de la mision (60/s), entre 2 y 5 s.
  float IntroS() const { return Mision() ? std::clamp(Mision()->intro_ticks / 60.f, 2.f, 5.f) : 2.f; }
  bool PostJuego() const { return partida.PostJuego(cat); }
  const std::string& Clave() const { return partida.Equipo()[miembro]; }

  void Iniciar(bool prueba);
  void Ir(Pantalla p, int seleccion = 0);
  void Avisar(std::string texto, int suena = 5);
  void Fallar(std::string texto);
  bool Guardar();
  void ElegirCapitulo(int numero);
  void Dialogo(const std::string& id, Pantalla despues);
  void FinDialogo();
  void Chocar();
  void SonarMapa() const;
  void ProcesarMenu(const Mando& m);
  void DibujarMenu(const ImGuiIO& io, ImDrawList* dl);
  void IniciarMapa();
  void ActualizarMapa(const Mando& m, float dt, bool foco);
  void DibujarMapa(const ImGuiIO& io, ImDrawList* dl);
  void PedirDuelo();
  bool RecibirDuelo();
  void FinalizarMision();
  Mando Piloto(float dt);
  Campana38 c38;
  Mando PilotoCampana(float dt);
  bool SiguienteCampana();
  void CerrarPasoCampana();
  bool VueloCampana(float dt);
  EntradaMapa EntradaCampana();
  bool DueloSinteticoCampana();
};

}  // namespace dbz3::another_road
