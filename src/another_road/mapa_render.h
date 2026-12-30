// SPDX-License-Identifier: MIT
#pragma once
#include "mapa_vista.h"
namespace dbz3::another_road::render {
struct InteraccionMapa {
  bool orden_elegida = false;
  OrdenAliadoVista orden = OrdenAliadoVista::Atacar;
};
struct EstadoCampo {
  bool oscuro = false, ocaso = false, mapa_pausa = false;
  int cursor = 0;
  float paneo = 0, flash = 0, semilla = 0;
  float choque = -1;  // segundos desde el contacto. -1 = no hay choque
  int rival = -1;     // su plaza en MapaVista::unidades
};
ImTextureID CaraHud(const std::string& clave, int forma);
// Sólo previsualización, sin modificar la cámara ni el combate del juego.
void PrecargarFigura(int id, int forma);  // la lee en segundo plano para FiguraMenu
bool FiguraMenu(ImDrawList* dl, ImVec2 p0, ImVec2 p1, int id, int forma, float edad, bool portada);
// Verdadero solo cuando se han dibujado triángulos del piloto con el banco de vuelo.
bool DibujarMapaTactico(const ImGuiIO& io, ImDrawList* dl, const MapaVista& vista, float tiempo_s,
                        const EstadoCampo& estado = {});
}  // namespace dbz3::another_road::render
