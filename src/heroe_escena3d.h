// SPDX-License-Identifier: MIT
// Escenas 3D de la narración del Modo Héroe: decorado y personajes del propio juego en vez de una imagen.
// Datos: mod center hd/campanas/escenas3d.toml. Qué escena toca: mods/historia_heroe_*/escenas3d.txt (campana.py).
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "ps2_modelo.h"

namespace dbz3::heroe_escena3d {
// Retrato en el hueco existente. En un combate de fondo (Tactics), usar la escena local.
// false durante la carga o sin el modelo exacto: la pantalla conserva su dibujo habitual.
bool RetratoB3(ImDrawList* dl, ImVec2 a, ImVec2 b, int id, int forma, int fid, bool circular, bool en_combate);
// En el campo sólo cambia la luz. Comparte la escena, cámara y orden de profundidad con las demás figuras.
bool FiguraCampo(ps2::Escena* esc, const ps2::Camara& cam, int id, int forma, ps2::V3 suelo, float alto, float giro,
                 int clip, float t, int fid, float dura = 0, float ciclo = -1, int previo = -1, float t_prev = 0, float mezcla = 0);
struct Heroe {
  const ps2::Malla* malla = nullptr;
  const std::vector<ps2::Tex>* tx = nullptr;
  const std::vector<std::vector<std::pair<float, int>>>* rampa = nullptr;
  float alto = 0;
};
void Pedir(uint32_t contenedor, uint32_t entrada);  // el juego abre una escena de la historia (hilo del juego)
void Cuadro(ImDrawList* dl);                        // cada fotograma; nulo: no hay narración a la vista
void Adelantar();                                   // menús del Héroe: va preparando en disco lo de todas las escenas
// Escena quieta en un recuadro (catálogo What-If). false: aún carga o no hay. Hilo de dibujo.
bool Miniatura(ImDrawList* dl, const std::string& clave, ImVec2 p0, ImVec2 p1);
void CargarMiniatura(const std::string& clave);     // adelanta la carga, sin dibujar
void SoltarMiniaturas();                            // al cerrar el catálogo
// Escena para el motor del juego (heroe_escena_nativa.inl): la publica el hilo de dibujo y la lee el del juego.
// Quien habla en una conversación, de medio cuerpo: la pantalla dice dónde cae en la imagen y el motor lo pone ahí.
struct NatCharla {
  bool si = false, habla = false, tensa = false, mantener = false;   // tensa: su otro juego de bocas; mantener: el gesto se queda en el último cuadro
  int linea = -1, gesto = -1, tope = 0;    // al cambiar la línea arranca el gesto: acción de combate y cuadros como mucho
  float peso = 0, mirada = 0;              // cuánto del gesto; rumbo de la cabeza (0 a cámara, + a la derecha)
  float x = 0, pie = 0, alto = 0;          // su caja: centro, borde de abajo (cintura) y alto, en medias alturas de imagen desde el centro
};
struct NatFig {
  bool heroe = false;
  int id = 0, traje = 0, forma = 0, banco = 165, anim = 0;  // 165: clips comunes; el 0 es el reposo
  std::array<float, 3> pos{};
  float giro = 0, esc = 1, desde = 0, hasta = 0, vaiven = 6;
  bool sigue = true;
  std::array<float, 2> habla{};  // segundos en que mueve la boca
  NatCharla charla{};
  bool retrato = false;  // sólo en una ficha: sin gesto, reposo del creador
};
// Un encuadre: la escena cambia de uno a otro, a corte, con cada página de texto. `habla`: qué figura mueve la boca (-1: las suyas).
struct NatPlano {
  std::array<float, 3> ojo[2]{}, mira[2]{};
  float fov = 36;
  int habla = -1;
};
struct NatEscena {
  int version = 0, escenario = 0;   // escenario: su archivo; en negativo, -1 - su número de la lista
  std::string clave;
  std::array<float, 3> ojo[2]{}, mira[2]{};
  float fov = 36, dura = 14;
  std::vector<NatFig> fig;
  std::vector<NatPlano> planos;  // vacío: el de arriba, toda la escena
  int pagina = 0;                // páginas de texto que ya habían salido al pedirla
};
std::shared_ptr<const NatEscena> Nativa();
float Visible();                             // para el rótulo y el pie: 0 en negro … 1 escena ya entrada
bool Propia();                               // el dibujante propio ya la está pintando
void NativaEstado(int version, int estado);  // 0 en camino, 1 en pantalla, -1 no puede: vuelve el dibujante propio
const char* Titulo();                               // rótulo de la escena si se está dibujando; si no, nulo
}  // namespace dbz3::heroe_escena3d
namespace dbz3::heroe { float EscalaTalla(); }  // heroe.cpp
namespace dbz3::heroe_ui {
bool FiguraHeroe(int clip, double t, heroe_escena3d::Heroe& out);  // el guerrero del jugador, posado (heroe_ui.cpp)
}
namespace dbz3::campaigns {
bool NarracionAncha();
bool NarracionConCuadro();
float NarracionBrillo();
int NarracionPagina();  // sube con cada página de texto que sale
}
namespace dbz3::vuelo_du::nativo::escena { float Entrada(); bool Fija(); }  // lo mismo, del motor del juego (heroe_escena_nativa.inl)
