// SPDX-License-Identifier: MIT
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "campana.h"
#include "datos.h"
#include "mapa_vista.h"

namespace dbz3::another_road {

struct EntradaMapa {
  float dir_x = 0.0f, dir_z = 0.0f;  // [-1, 1] relativo a la camara
  float girar_yaw = 0.0f;            // [-1, 1] giro de camara/rumbo en 3a persona
  bool dash = false;                 // mantener para Aura Dash
  bool radar = false;                // pulso de Sentir Ki / Radar de Dragon
  bool transferir_senzu = false;     // entregar 1 Semilla Senzu al aliado cercano
  bool cambiar_foco_aliado = false;  // cambiar foco/aliado (LT)
  bool lt_pilota = false;            // LT pasa el control (propio); SB2 solo cambia el foco (ESPECIFICACION_SB2 4.3)
  bool cambiar_foco_enemigo = false; // ciclar marcador de rival (RT / O)
  bool cambiar_camara = false;       // ciclar 3 distancias de camara
  bool alternar_hud_enemigos = false;
  bool alternar_hud_completo = false;
  bool aplicar_orden = false;        // asignar orden tactica al aliado elegido
  int aliado_orden = 1;              // indice en equipo aliado o -1 = todos
  render::OrdenAliadoVista orden = render::OrdenAliadoVista::Atacar;
};

struct SolicitudDuelo {
  bool pendiente = false;
  int plaza_jugador = -1, plaza_rival = -1;
  std::string jugador_clave, rival_clave;
  int forma_j = 0, forma_r = 0;
  int hp_j = 3000, hp_max_j = 3000;
  int hp_r = 3000, hp_max_r = 3000;
  int tiempo_s = 0;
  std::string escenario_b3;
  bool cielo_oscuro = false;
  BonosCombate rival{};
  uint64_t semilla = 0;
};

struct ComponentesRango {
  int salud = 0, tiempo = 0, tercero = 0;
};

ComponentesRango Componentes(int hp, int referencia, int hp_max_rival, const EstadisticasDuelo& duelo);

struct ResumenMision {
  bool terminada = false;
  bool victoria = false;
  std::string motivo_fin;  // "objetivo", "tiempo", "ciudades_destruidas", "bajas", "buu"
  uint32_t ticks = 0;
  int tiempo_s = 0;
  int ciudades_vivas = 0, ciudades_totales = 0;
  int peor_ciudad_pct = 100;
  std::array<int, 5> ciudad_pct{100, 100, 100, 100, 100};
  int bolas_aliadas = 0;
  int enemigos_derrotados = 0;
  int bajas_aliadas = 0;
  int hp_restante_pct = 100;
  RangoAR rango = RangoAR::D;
  int estrellas_tiempo = 0, estrellas_tercero = 0, estrellas_salud = 0, retos_cumplidos = 0;
  // Último duelo: estrellas, puntos, rango y premio. SB2 paga cada duelo al cerrarlo.
  RangoAR rango_duelo = RangoAR::Ninguno;
  int puntos = 0, premio_base = 0, combo_max = 0, segundos_duelos = 0;
  // Fin de misión de mapa: estrellas de misión y de protección (0..7), 100 Z cada una.
  int estrellas_mision = 0, estrellas_proteccion = 0, premio_campo = 0, premio_retos = 0;
  int premio_zeni = 0;  // campo + retos; los duelos ya están pagados
  std::vector<std::string> cartas_ganadas;
  std::vector<int> nodos_rama_abiertos;
};

void Puntuar(ResumenMision& r, ComponentesRango duelo, int n);
void PuntuarCampo(ResumenMision& r, int retos);

class SimMapa {
 public:
  bool Iniciar(const CatalogoAR& cat, const CampanaAR& campana, int mision_id,
               const std::vector<std::string>& equipo_override, uint64_t semilla);
  void Paso(const EntradaMapa& in);
  void RetosDePrueba(bool todos) { retos_prueba_ = todos; }

  // Piloto determinista para pruebas standalone (tests/another_road_sim_test) y pruebas de humo.
  EntradaMapa SugerirEntradaBot(bool buscar_bolas = true) const;

  bool EscenaDeCierre() const;  // hay un despido, un refuerzo o un aviso en curso
  int Refuerzo() const;         // unidad recién llegada a la que mira la cámara, o -1
  int AliadoParaSenzu() const;  // a quién daría X una semilla ahora, o -1
  const std::string& NombreUnidad(int i, bool es) const { return es ? unidades_[i].nombre_es : unidades_[i].nombre_en; }
  bool EsDueloDirecto() const { return duelo_directo_; }
  SolicitudDuelo SolicitudActual() const { return solicitud_; }
  void AplicarResultadoDuelo(bool victoria, bool empate, bool abandono, int hp_j, int hp_r,
                             const EstadisticasDuelo& duelo = {});
  const DefCarta* CartaAleatoriaDeNivel(const CatalogoAR& cat, int nivel);
  // Cartas que aún guarda un rival, en el orden en que se ofrecen boca abajo.
  const std::vector<std::string>& Premios(int plaza) const;
  void QuitarPremio(int plaza, const std::string& id);

  void ExportarVista(bool espanol, int jugador_b3_id, int jugador_b3_forma, render::MapaVista* out) const;

  bool Terminada() const { return resumen_.terminada; }
  const ResumenMision& Resumen() const { return resumen_; }
  uint32_t Ticks() const { return ticks_; }
  uint64_t Huella() const;
  std::string ClavePiloto() const;
  int FormaPiloto() const;
  // Incluye las bajas y las reservas para el epílogo. -1 ausente, -2 ambiguo.
  int FormaDeUnidad(const std::string& clave, bool solo_aliados = false) const;
  int KiActual() const;
  int KiMax() const { return 3000; }
  float BloqueoKi() const;
  int SenzuAliados() const;
  int SenzuEnemigos() const;
  bool RadarRecienPulsado() const { return radar_pulso_ > 0.85f; }
  int MisionId() const { return mision_ ? mision_->id : 0; }
  int BiomaId() const { return mision_ ? mision_->bioma : 0; }

 private:
  bool retos_prueba_ = false;
  struct EstadoCiudad {
    int plaza = 0;
    int id_ciudad = 0;
    std::string nombre_es, nombre_en;
    float x = 0, z = 0, hp = 1500, hp_max = 1500, radio = 500;
    bool destruida = false, bajo_ataque = false, curando = false;
    bool aviso_bajo30 = false, aviso_cero = false;
    };
  struct ImpactoPendiente {
    int ciudad_idx = -1;
    int dano = 0;
    int ticks_restantes = 0;
  };
  struct EstadoUnidad {
    int plaza = 0;
    std::string clave;
    std::string nombre_es, nombre_en;
    int bando = 0;  // 0 piloto, 1 aliado, 2 enemigo, 3 jefe
    int forma = 0;
    bool activa = false, derrotada = false, en_retirada = false, principal = false;
    float x = 0, z = 0, vx = 0, vz = 0;
    float velocidad_base = 3.0f, velocidad_dash = 9.0f;
    int recarga_vuelo = 25, recarga_reposo = 35;
    float ki = 3000.0f, bloqueo_ki = 0.0f;
    float hp = 3000.0f, hp_max = 3000.0f;
    int ataque_auto = 100, defensa_auto = 30, potencia_ciudad = 4, reserves = 0;
    int ia_id = 0, ia_timer = 0, estado_ia = 0;
    std::array<int, 9> stats{};
    render::OrdenAliadoVista orden = render::OrdenAliadoVista::Atacar;
    int objetivo_plaza = -1, objetivo_ciudad = -1;
    float obj_x = 0, obj_z = 0;
    bool tiene_obj = false;
    bool volando_rapido = false, oculta_radar = false;
    bool curando = false;  // en una ciudad sin rivales cerca; se revisa en cada pulso de ciudades
    int combate_con_plaza = -1, espera_combate = 0;
    int despido = 0;  // ticks que le quedan volando tras caer
    float despido_x = 0, despido_z = 0;  // recorrido completo
    std::vector<std::string> premios;
    int paso_ataque_ciudad = 0;
    bool rafaga_ciudad = false;  // ataque de seis golpes pequeños en vez de uno
    uint32_t color = 0xFF88AAFFu;
  };
  struct EstadoBola {
    int estrella = 1;
    int portador_plaza = -1;
    float x = 0, z = 0;
    bool descubierta = false, recogida = false;
  };
  struct EstadoFx {
    render::TipoFxVista tipo = render::TipoFxVista::Impacto;
    float x = 0, z = 0;
    int edad = 0, duracion = 30;
  };

  const DefMision* mision_ = nullptr;
  const DefBioma* bioma_ = nullptr;
  DificultadAR dificultad_ = DificultadAR::Normal;
  bool duelo_directo_ = false;
  uint32_t ticks_ = 0;
  uint64_t rng_ = 1;
  uint32_t SiguienteRng();

  int piloto_idx_ = 0;
  int foco_aliado_idx_ = 0;
  int foco_enemigo_idx_ = -1;
  int rumbo_ = 0, desfase_camara_ = 0, alabeo_ = 0;
  int clip_vuelo_ = 0, cuadro_vuelo_ = 0;
  int clip_anterior_ = -1, cuadro_anterior_ = 0;  // sólo interpolación visual
  float velocidad_vuelo_ = 0;
  float cam_yaw_ = 0.0f, cam_pitch_ = 0.34f;
  int cam_modo_ = 0;
  float radar_pulso_ = 0.0f;
  float medidor_buu_ = -1.0f;
  bool mostrar_hud_enemigos_ = true;
  bool mostrar_hud_completo_ = true;
  std::string aviso_comlink_es_, aviso_comlink_en_, aviso_hablante_;
  int aviso_ticks_ = 0;
  bool ganador_por_bandera_ = false;
  int enemigos_derrotados_ = 0, bajas_aliadas_ = 0;
  int paso_periodico_ = 0, paso_autobatalla_ = 0;

  std::vector<EstadoCiudad> ciudades_;
  std::vector<EstadoUnidad> unidades_;
  std::vector<DefUnidadMision> reservas_oleada_;
  std::vector<bool> oleadas_disparadas_;
  std::vector<EstadoBola> bolas_;
  std::vector<ImpactoPendiente> impactos_;
  std::vector<EstadoFx> fx_;
  std::vector<int> refuerzos_;  // llegadas por enseñar; el reloj espera
  int refuerzo_t_ = 0;
  SolicitudDuelo solicitud_;
  ResumenMision resumen_;
  int cuadros_duelos_ = 0;

  float DistMundo(float x1, float z1, float x2, float z2) const;
  float EscalaX() const;
  float EscalaZ() const;
  void LimitarPosicion(float* x, float* z) const;
  void Despedir(EstadoUnidad& cae, const EstadoUnidad& gana);
  void EmitirFx(render::TipoFxVista tipo, float x, float z, int dur = 30);
  void PonerAviso(const std::string& hablante, const std::string& es, const std::string& en, int ticks = 180);
  void ActualizarCiudades();
  void ActualizarImpactos();
  void ActualizarIAUnidades(const EntradaMapa& in);
  void ActualizarAutocombates();
  void ComprobarOleadas();
  void ComprobarBolas();
  void ComprobarIntercepcionJugador();
  void ComprobarFinMision();
};

}  // namespace dbz3::another_road
