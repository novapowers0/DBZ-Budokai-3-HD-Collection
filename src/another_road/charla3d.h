// SPDX-License-Identifier: MIT
#pragma once
// Quien habla en Another Road es su modelo de Budokai 3, de medio cuerpo, con la forma y el traje de la escena.
// Aquí, la interfaz y las reglas puras (mirada, gesto, encuadre). La carga y el dibujo, en charla3d.inl, que se incluye
// en pasarela_nave.cpp para usar el mismo lector, esqueleto, rampa y contorno que el resto de figuras de B3.
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include "retratos.h"

namespace dbz3::another_road::charla3d {
// Clips del .tk de «mod center hd/vista_charla_ar.py», en su orden.
enum Clip { Guardia, Entrada, Entrada2, Victoria, Dano, Tecnica, Rafaga, Reposo };

struct Gesto {
  int clip = Reposo;
  float peso = 0;       // cuánto del gesto toman torso, brazos y cabeza
  bool mantener = false;  // se queda en el último cuadro mientras dure la línea
  int boca = 0;         // juego de bocas: 0 normal, 1 tensa
};
constexpr Gesto GestoDe(std::string_view e) {
  if (e == "sonrisa") return {Victoria, .8f, false, 0};
  if (e == "enfadado") return {Entrada, .8f, false, 1};
  if (e == "grito") return {Tecnica, .8f, false, 1};
  if (e == "sorpresa") return {Dano, .35f, false, 0};
  if (e == "herido") return {Dano, .55f, true, 1};
  return {};
}

// Regla única de mirada: siempre hacia el centro. Con alguien enfrente, de perfil a medias; solo o hablando a quien no
// está en cuadro, tres cuartos. Es el rumbo de la CABEZA en radianes (0 = a cámara, + = derecha de la pantalla).
constexpr float Mirada(bool ladoDerecho, bool acompanado) {
  return (ladoDerecho ? -1.f : 1.f) * (acompanado ? .82f : .5f);
}

// Alto que ocupa de la caja un cuerpo de `alto` unidades (Goku, 19,6): Freezer algo menor y Broly la llena.
inline float Talla(float alto) { return std::clamp(std::pow(alto / 22.f, .45f), .8f, 1.f); }

static_assert(Mirada(false, true) > Mirada(false, false) && Mirada(true, true) == -Mirada(false, true));
static_assert(GestoDe("normal").peso == 0 && GestoDe("herido").mantener && GestoDe("grito").clip == Tecnica);

struct Toma {
  int plaza = 0;            // 0 izquierda, 1 derecha, 2 vencedor: cada una recuerda su figura y su gesto
  bool derecha = false;     // lado de la pantalla
  bool acompanado = false;  // hay otro enfrente
  bool cabeza = false;      // sólo cabeza y hombros
  bool esperado = false;    // ya se esperó por él: si no está, sale el retrato sin hueco
  bool saliendo = false;    // el texto está apareciendo: mueve la boca
  int linea = -1;           // cambia con cada línea: arranca el gesto
  std::string_view expresion = "normal";
  ImU32 tinte = IM_COL32_WHITE;
};
// Lo que hay en pantalla en una plaza, para las pruebas.
struct Vista {
  std::string clave, traje;
  int forma = -1, fid = -1;
  float mirada = 0;       // rumbo real de la cabeza
  bool dibujado = false;  // en este fotograma salió el modelo pedido
  bool cargando = false;
  int cuadro = -1;        // último fotograma en que se pidió
};

// Entrada de data_cmn del modelo que usa el combate para esa clave, forma y traje. -1 = no hay.
int Modelo(const std::string& clave, const retratos::Variante& v);
// Hilo de dibujo. Dibuja la figura apoyada en p1.y y con la cabeza bajo p0.y. false = no hay modelo o tarda: toca el
// retrato pequeño. El primer segundo de carga devuelve true sin dibujar, para que el retrato no parpadee.
bool Dibujar(ImDrawList* dl, const std::string& clave, const retratos::Variante& v, ImVec2 p0, ImVec2 p1, const Toma& t);
// Deja el modelo listo en memoria (`memoria`) o sólo preparado en disco. Barato: se puede llamar en cada fotograma.
// Con `memoria`, false mientras no se pueda dibujar todavía.
bool Adelantar(const std::string& clave, const retratos::Variante& v, bool memoria);
const Vista& EnPantalla(int plaza);
// Libera modelos y texturas. Al salir de Another Road o entrar en combate.
void Soltar();
}  // namespace dbz3::another_road::charla3d
