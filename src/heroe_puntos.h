// dbz3 - Modo Heroe: puntos de interes del mapa de Dragon Universe (dbz3_heroe_puntos). Datos compartidos.
//  - campaigns.cpp (heroe_puntos.inl): lee res/heroe/puntos.toml, pone y quita las marcas nativas, lanza los combates.
//  - heroe.cpp (heroe_puntos_premio.inl): progreso y premios en la ficha.  - rpg.cpp: monedero y escritura en disco.
//  - modos.cpp (heroe_puntos_dibujo.inl): la placa.
#pragma once
#include <array>
#include <string>
#include <vector>

namespace dbz3::heroe::puntos {
constexpr int kMax = 400;
enum Tipo { kRival, kMaestro, kCarrera, kPersecucion, kBusqueda, kDefensa, kTienda, kJefe, kRecuerdo };
constexpr const char* kTipos[] = {"rival", "maestro", "carrera", "persecucion", "busqueda", "defensa", "tienda", "jefe", "recuerdo"};
constexpr const char* kIdiomas[] = {"es", "en", "fr", "de", "it", "pt", "ja"};
using Textos = std::array<std::string, 7>;
using Pos = std::array<float, 3>;
struct Premio {
  int zenie = 0, ph = 0, exp = 0, maestro = -1, entreno = 0;   // maestro: 0-5, como en sagas.toml
  std::string desbloqueo;
  bool Vacio() const { return !zenie && !ph && !exp && !entreno && desbloqueo.empty(); }
};
struct Combate {
  int rival = -1, forma = 0, traje = 0, escenario = 0, nivel = 1, exp = 0, condicion = 0, tiempo = 0, nivel_heroe = 0;
  bool movido = false;
  Pos pos{};
  int objetivo = -1, valor = 0;   // retos::Tipo
  Premio premio;
};
struct Oferta { std::string desbloqueo; int ph = 0, precio = 0; };
struct Punto {
  int n = 0, tipo = 0, planeta = 0, nivel = 0, zona = 0, segundos = 60, icono = 0;
  std::string id;
  std::vector<int> tramos;
  std::vector<std::string> tras;
  Pos pos{};
  std::vector<Pos> ruta;
  Premio premio;
  std::vector<Oferta> venta;
  std::vector<Combate> combates;
  Textos nombre, texto;
  int Pasos() const { return tipo == kTienda ? int(venta.size()) : combates.empty() ? 1 : int(combates.size()); }
};
// Estado de cada punto: 0 sin descubrir, 1 descubierto, 1 + k = k pasos hechos (tope 15).
struct Vista {
  std::array<unsigned char, kMax + 1> estado{};
  int nivel = 1;
  long long zenie = 0;
};
// Lo que se ve en pantalla. Lo escribe el mapa cada cuadro; sin escribir 250 ms no se dibuja nada.
// Coordenadas del mapa general en lienzo de 1600 x 900. Sin punteros del invitado.
inline constexpr int kSenalHistoria = 10;
struct SenalMapa {
  int tipo;
  float x, y;
  bool zona;
};
struct MapaVuelo {
  int idioma = 0;
  bool abierto = false;
  bool historia_nativa = false;
  std::vector<SenalMapa> puntos;
  std::vector<std::array<float, 2>> nativos;  // posición reservada del jugador y los objetivos
};
struct Placa {
  MapaVuelo mapa;
  long long ms = -100000, aviso_hasta = 0;
  std::string titulo, texto, x, y, premio, cuenta, reloj, aviso;
  int cara = -1;
  float barra = -1;
  std::vector<std::pair<std::string, float>> cerca;   // nombre y rumbo de los puntos descubiertos mas proximos (dos como mucho)
  std::string luchar;   // historia: rival de la marca que lanzaria A ahora mismo ("" = ninguna a mano)
  std::string historia; float historia_giro = 0;   // rival de la marca de historia mas cercana y su rumbo
  float giro = 100;   // hacia donde queda la marca del reto, en radianes (+ = izquierda; 100 = sin flecha)
  bool solo_aviso = false;   // What-If comparte la placa de texto, pero no la guia de controles del Heroe.
};
Vista Ver();   // heroe_puntos_premio.inl, con el cerrojo de rpg.cpp
void Cobrar(int n, int estado, const Premio& p, int rival, int forma);
}  // namespace dbz3::heroe::puntos
