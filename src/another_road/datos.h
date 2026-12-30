// SPDX-License-Identifier: MIT
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace dbz3::another_road {

enum class CategoriaCarta : int {
  Atributo = 0,
  RefuerzoOrtogonal = 1,
  RefuerzoDiagonal = 2,
};

enum class AtributoAR : int {
  Salud = 0,
  Energia = 1,
  Defensa = 2,
  Cadena = 3,
  Impacto = 4,
  Proyectil = 5,
  Persecucion = 6,
  Especial = 7,
  Definitiva = 8,
  kTotal = 9,
};

enum DirBit : uint8_t {
  kDirN = 1 << 0,
  kDirNE = 1 << 1,
  kDirE = 1 << 2,
  kDirSE = 1 << 3,
  kDirS = 1 << 4,
  kDirSW = 1 << 5,
  kDirW = 1 << 6,
  kDirNW = 1 << 7,
};

struct DefCarta {
  std::string id;  // C000..C109
  int indice = 0;
  std::string nombre_es, nombre_en;
  std::string desc_es, desc_en;
  CategoriaCarta categoria = CategoriaCarta::Atributo;
  int atributo = 0;  // 0..8 si Atributo; o referencia para diagonal
  int puntos = 1;
  int coste_codificado = 1;
  int precio_tienda = 100;
  int slots = 1;
  int nivel = 0;
  uint8_t dirs_mask = 0;  // bits de DirBit
  int hp_antes_tope = 0;
  int ataque_especial_pct = 0;
  int puntos_vecinos = 0;
};

struct DefForma {
  int forma = 0;
  bool con_hp_base = true;
  float vuelo = 3.0f;
  float dash = 9.0f;
  int recarga_vuelo = 25;
  int recarga_reposo = 35;
  int hp_base = 2500;
  int ataque_auto = 90;
  int defensa_auto = 20;
};

struct DefPersonaje {
  int id = 0;
  std::string clave;
  std::string nombre_es, nombre_en;
  int ia_defecto = 0;
  std::vector<DefForma> formas;
};

struct DefPerfilIA {
  int id = 0;
  int peso_ciudad = 40;
  int peso_caza = 40;
  int peso_cura = 20;
  int umbral_retirada_pct = 20;
  bool prioriza_ciudad = true;
  bool busca_bolas = false;
};

struct DefBioma {
  int id = 0;  // 0..6
  std::string region;  // "Tierra" o "Namek"
  std::string nombre_es, nombre_en;
  std::string escenario_b3;
  float min_x = -3000.0f, min_z = -3000.0f, max_x = 3000.0f, max_z = 3000.0f;
};

struct DefCiudad {
  int plaza = 0;
  int id_ciudad = 0;
  std::string nombre_es, nombre_en;
  float x = 0.0f, z = 0.0f;  // [-1000, 1000]
  float altura = 45.0f;
  float hp = 1500.0f, hp_max = 1500.0f;
  float param_fld = 100.0f;
  float radio = 500.0f;
};

struct DefUnidadMision {
  int plaza = 0;
  std::string clave;
  int forma = 0;
  std::string grupo;  // "aliado", "inicial", "reserva"
  bool principal = false;
  bool participa_duelo_inicial = false;
  int reservas = 0;
  float hp = 3000.0f, hp_max = 3000.0f;
  int ataque_auto = 100, defensa_auto = 30;
  int potencia_ciudad = 4;
  int ia = 0;
  int parametro_duelo = 0;
  int nivel_carta_aleatoria = -1;  // Ficha opcional AR. -1 conserva el equipo de la misión.
  std::vector<int> cartas_premio;  // Niveles de las cartas que ofrece al caer ante el jugador (hasta 9).
  float x = 0.0f, z = 0.0f;
};

struct DefOleada {
  int plaza = 20;
  std::string disparador;  // "sin_enemigos" o "derrota_plaza"
  int plaza_disparadora = -1;
};

struct DefBolaMision {
  int estrella = 1;
  int portador_plaza = -1;  // -1 = libre en el mapa
  float x = 0.0f, z = 0.0f;
};

struct DefRamaCond {
  std::string tipo;  // "tiempo_ge", "ciudad_pct_le", "bolas_aliadas_le"
  int valor = 0;     // umbral (ej. 60, 29, 2)
  int param = -1;    // plaza ciudad (-1 si cualquiera)
  int nodo_destino = -1;
  int interludio_destino = -1;
};

struct DefReto {
  int reto = 1;
  std::string clase;  // "carta" o "moneda"
  int tiempo_s = 0;
  int parametro = 0;
  int cantidad = 0;
  std::string carta_id;
  std::string desc_es, desc_en;
  std::string objetivo;
};

struct DefMision {
  int id = 1;  // 1..38
  int capitulo = 1;
  int rama = 1;
  int bioma = 0;
  std::string escenario_b3;
  bool cielo_oscuro = false;
  int modo_fld = 0;
  bool duelo_directo = false;
  int plazas_equipo = 1;
  int tiempo_s = 0;  // 0 = sin limite temporal de victoria
  bool reloj_pierde = false;  // SB2 (M4, M19, M38): con el reloj a cero la mision falla
  int nivel_batalla = 0;  // Selector de puntuación 0..4, n = selector + 1 (SB2 0x0891A904).
  int medidor_buu = -1;  // Regla propia provisional, sin fórmula confirmada en SB2. -1 = desactivado.
  int intro_ticks = 180;

  std::string titulo_es, titulo_en;
  std::string resumen_es, resumen_en;
  std::string objetivo_clave;  // "dbr", "todos", "bolas3", "bolas5", "bolas7", "duelo", etc.
  std::string objetivo_es, objetivo_en;

  int siguiente_nodo_normal = -1;
  int interludio_fin = -1;

  std::vector<DefCiudad> ciudades;
  std::vector<DefUnidadMision> aliados;
  std::vector<DefUnidadMision> enemigos;
  std::vector<DefOleada> oleadas;
  std::vector<DefBolaMision> bolas;
  std::vector<DefRamaCond> ramas_cond;
  std::vector<DefReto> retos;
};

struct DefNodoCapitulo {
  int id = 0;  // indice local dentro del capitulo (0..N-1)
  int columna = 0, fila = 0;
  int banderas = 0;
  int mision_id = -1;     // >0 si mision
  int interludio_id = -1; // >=0 si interludio
  std::string titulo_es, titulo_en;
  std::string dialogo_inicio;
  std::string dialogo_fin;
  std::vector<int> siguientes;
  std::vector<int> siguientes_cond;
  bool es_jefe = false;
  bool es_final = false;
};

struct DefCapitulo {
  int capitulo = 1;  // 1..7
  std::string nombre_es, nombre_en;
  std::string desc_es, desc_en;
  int bioma_tema = 0;
  std::vector<DefNodoCapitulo> nodos;
};

struct LineaDialogo {
  std::string hablante;  // clave canonica o "nar"
  std::string nombre_es, nombre_en;
  std::string texto_es, texto_en;
  std::string expresion;
};

struct EscenaDialogo {
  std::string id;  // ej. "cap1_intro", "m01_pre", "m01_post", "int_01"
  std::vector<LineaDialogo> lineas;
  std::string voz_aliada;  // Identidad del equipo cuando también hay un doble enemigo.
};

struct CatalogoAR {
  std::vector<DefCarta> cartas;
  std::vector<DefPersonaje> personajes;
  std::vector<DefPerfilIA> perfiles_ia;
  std::vector<DefBioma> biomas;
  std::vector<DefMision> misiones;
  std::vector<DefCapitulo> capitulos;
  std::vector<EscenaDialogo> dialogos;

  const DefPersonaje* BuscarPersonaje(const std::string& clave) const;
  const DefCarta* BuscarCarta(const std::string& id) const;
  const DefPerfilIA* BuscarPerfilIA(int id) const;
  const DefBioma* BuscarBioma(int id) const;
  const DefMision* BuscarMision(int id) const;
  const DefCapitulo* BuscarCapitulo(int cap) const;
  const EscenaDialogo* BuscarDialogo(const std::string& id) const;
};

// Carga campana.toml, misiones.toml, cartas.toml, personajes.toml y dialogos_es/en.toml desde `dir`.
bool CargarCatalogo(const std::filesystem::path& dir, CatalogoAR* out, std::string* err);

}  // namespace dbz3::another_road
