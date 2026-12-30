// SPDX-License-Identifier: MIT
#pragma once
#include "orden_campo.h"
#include "retratos.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace dbz3::another_road::render {

enum class BiomaMapa : int {
  LlanuraTierra = 0,
  MetropoliOeste = 1,
  CanonRocoso = 2,
  Archipielago = 3,
  NamekVerde = 4,
  OtroMundoNubes = 5,
  MundoKaio = 6
};

using OrdenAliadoVista = OrdenCampo;

struct CiudadVista {
  int id = 0;
  std::string nombre;
  float x = 0, y = 0;
  float hp = 100, hp_max = 100;
  int hp_pct = 100;
  bool bajo_ataque = false, destruida = false, curando = false;
};

// Rival despedido: arranca al doble de la velocidad media y frena hasta pararse.
inline constexpr int kDespidoTicks = 120;
inline float AvanceDespido(float ticks) {  // parte del recorrido ya hecha, 0..1
  const float r = 1 - ticks / kDespidoTicks;
  return ticks <= 0 ? 0 : ticks >= kDespidoTicks ? 1 : 1 - r * r;
}
inline float AltoDespido(float ticks) {  // sube en arco y vuelve a su altura de vuelo
  return 100 * std::sin(3.14159265f * AvanceDespido(ticks));
}

struct UnidadVista {
  int id = 0;
  std::string clave, nombre;
  int bando = 0;  // 0 jugador activo, 1 aliado, 2 enemigo, 3 jefe
  float x = 0, y = 0, vx = 0, vy = 0;
  float objetivo_x = 0, objetivo_y = 0;
  bool tiene_objetivo = false;
  float hp = 100, hp_max = 100, ki = 100, ki_max = 100;
  int reservas = 0;
  float bloqueo_ki = 0.0f;
  OrdenAliadoVista orden = OrdenAliadoVista::Atacar;
  bool volando_rapido = false, en_combate = false, pidiendo_sos = false, oculta_radar = false;
  bool curando = false;  // recupera salud en una ciudad
  retratos::Retrato retrato;
  uint32_t color_acento = 0;
  std::string iniciales;
  int forma_ar = -1;
  int b3_id = -1, b3_forma = 0;  // luchador B3 nativo para dibujar su modelo en el mapa (-1 = solo marcador)
  int despido = -1;                    // ticks desde que sale volando tras perder con semilla (-1 = no)
  float despido_x = 0, despido_y = 0;  // recorrido completo del despido
};

struct BolaVista {
  int estrellas = 1;
  float x = 0, y = 0;
  bool descubierta = false, recogida = false;
};

struct BatallaMapaVista {
  std::string aliado_clave, aliado_nombre;
  std::string enemigo_clave, enemigo_nombre;
  ImTextureID retrato_aliado{};
  ImTextureID retrato_enemigo{};
  float balance = 0.5f;  // 0 = ventaja enemiga, 1 = ventaja aliada
  float hp_aliado_pct = 1.0f;
  float hp_enemigo_pct = 1.0f;
  bool sos = false;
  int forma_aliado = 0, forma_enemigo = 0;
};

enum class TipoFxVista : int {
  Impacto = 0,
  Rayo = 1,
  Cura = 2,
  Radar = 3,
  Alerta = 4,
  Refuerzo = 5,
  Recogida = 6
};

struct EventoFxVista {
  TipoFxVista tipo = TipoFxVista::Impacto;
  float x = 0, y = 0;
  float t = 0;  // Progreso 0..1
};

struct MapaVista {
  bool espanol = true;
  BiomaMapa bioma = BiomaMapa::LlanuraTierra;
  int mapa_fisico = -1;  // el radar sigue las coordenadas del mapa, no el decorado
  float ancho = 2000.0f, alto = 2000.0f;
  float cam_x = 0, cam_y = 0, zoom = 1.0f;
  float cam_yaw = 0.0f, cam_pitch = 0.34f;
  int cam_modo = 0;
  float jugador_x = 0.0f, jugador_y = 0.0f;
  float jugador_giro = 0.0f, jugador_inclinacion = 0.0f;
  float tiempo_clip = 0;
  int clip_anterior = -1;
  float tiempo_anterior = 0;
  int jugador_b3_id = 0, jugador_b3_forma = 0, jugador_b3_clip = 0;

  int refuerzo = -1;  // plaza del recién llegado que enseña la cámara
  float refuerzo_s = 0;

  float reloj_anim = 0.0f;
  float tiempo_restante = 0, tiempo_max = 1.0f;
  float medidor_buu = -1.0f;  // Negativo si no aplica
  float medidor_buu_max = 100.0f;
  float radar_pulso = 0.0f;  // Positivo mientras haya onda
  int ciudades_vivas = 0, ciudades_totales = 0, enemigos_vivos = 0;
  int bolas_recogidas = 0, bolas_totales = 0;

  int senzu_aliados = 0, senzu_enemigos = 0;
  std::string clave_lider_aliado, clave_lider_enemigo;
  int forma_lider_aliado = 0, forma_lider_enemigo = 0;
  ImTextureID retrato_lider_aliado{};
  ImTextureID retrato_lider_enemigo{};

  bool pausa = false;
  bool alerta_ciudad = false;
  bool mostrar_hud_enemigos = true;
  bool mostrar_hud_completo = true;
  bool mostrar_ayuda = true;  // cinta de mandos; no durante un dialogo
  int foco_enemigo_idx = -1;
  int foco_aliado_idx = -1;  // aliado seguido con LT (SB2: foco sin cambiar el control)

  std::string titulo_mision, objetivo_texto, aviso_comlink, aviso_hablante;
  retratos::Retrato aviso_retrato;
  bool orden_rueda_abierta = false;
  int orden_sel = 0, aliado_objetivo_sel = -1;
  std::vector<CiudadVista> ciudades;
  std::vector<UnidadVista> unidades;
  std::vector<BolaVista> bolas;
  std::vector<BatallaMapaVista> batallas_curso;
  std::vector<EventoFxVista> fx;
};

}  // namespace dbz3::another_road::render
