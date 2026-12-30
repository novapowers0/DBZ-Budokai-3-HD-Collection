// dbz3 - Modo Heroe: cinco retos por maestro (dbz3_heroe_retos). Solo la logica, sin motor ni textos (heroe_retos.inl):
// que se mide en un combate, que pide cada reto y cuando se cobra. Prueba: prueba_retos.cpp del encargo 11B.
#pragma once
#include <algorithm>
#include <array>

namespace dbz3::heroe::retos {
constexpr int kMaestros = 6, kPorMaestro = 5, kTotal = kMaestros * kPorMaestro;

enum class Tipo {
  kVictorias,     // ganar con el maestro
  kVida,          // ganar con `valor` % de vida o mas
  kTiempo,        // ganar en `valor` segundos de pelea o menos
  kCombo,         // un combo de `valor` golpes o mas
  kTecnicas,      // `valor` tecnicas de ki en un combate
  kSinTecnicas,   // ganar sin tecnicas de ki
  kContras,       // `valor` contraataques con teletransporte
  kAgarres,       // `valor` agarres
  kRemontada,     // ganar tras bajar a `valor` % de vida o menos
};
struct Reto {
  Tipo tipo;
  int valor, veces;            // la condicion se cumple en `veces` combates ganados
  int ph, zenie;               // premio
  const char *cosa, *color;    // o "aura" / "ki" de un color propio del maestro
};
// Mismo orden que kEstilos: Goku, Vegeta, Piccolo, Krilin, Freezer, Cell. Todo al alcance de cualquier raza: nada pide
// transformarse, un choque de rayos ni una definitiva concreta.
// ponytail: numeros puestos sin jugar; la linea de log "reto medido" de cada combate da los datos para afinarlos aqui.
constexpr Reto kRetos[kMaestros][kPorMaestro] = {
    {{Tipo::kVictorias, 0, 5, 1, 0, "", ""}, {Tipo::kTecnicas, 2, 2, 0, 1000, "", ""}, {Tipo::kCombo, 8, 1, 0, 1500, "", ""},
     {Tipo::kTiempo, 60, 2, 2, 0, "", ""}, {Tipo::kRemontada, 30, 1, 0, 0, "aura", "#E83028"}},
    {{Tipo::kVictorias, 0, 5, 1, 0, "", ""}, {Tipo::kTiempo, 50, 2, 0, 1000, "", ""}, {Tipo::kCombo, 10, 1, 0, 1500, "", ""},
     {Tipo::kVida, 60, 3, 2, 0, "", ""}, {Tipo::kTecnicas, 3, 2, 0, 0, "aura", "#3060F0"}},
    {{Tipo::kVictorias, 0, 5, 1, 0, "", ""}, {Tipo::kContras, 1, 2, 0, 1000, "", ""}, {Tipo::kVida, 50, 3, 0, 1500, "", ""},
     {Tipo::kAgarres, 1, 2, 2, 0, "", ""}, {Tipo::kSinTecnicas, 0, 2, 0, 0, "ki", "#30B840"}},
    {{Tipo::kVictorias, 0, 5, 1, 0, "", ""}, {Tipo::kRemontada, 40, 1, 0, 1000, "", ""}, {Tipo::kTecnicas, 2, 3, 0, 1500, "", ""},
     {Tipo::kContras, 2, 1, 2, 0, "", ""}, {Tipo::kVida, 40, 5, 0, 0, "ki", "#F08020"}},
    {{Tipo::kVictorias, 0, 5, 1, 0, "", ""}, {Tipo::kAgarres, 2, 1, 0, 1000, "", ""}, {Tipo::kSinTecnicas, 0, 1, 0, 1500, "", ""},
     {Tipo::kCombo, 12, 1, 2, 0, "", ""}, {Tipo::kVida, 80, 2, 0, 0, "aura", "#A028C8"}},
    {{Tipo::kVictorias, 0, 5, 1, 0, "", ""}, {Tipo::kTecnicas, 4, 1, 0, 1000, "", ""}, {Tipo::kContras, 3, 1, 0, 1500, "", ""},
     {Tipo::kTiempo, 40, 1, 2, 0, "", ""}, {Tipo::kCombo, 15, 1, 0, 0, "ki", "#98E030"}},
};

// Lo visto del jugador en un combate.
struct Medida {
  int cuadros = 0, combo = 0, tecnicas = 0, contras = 0, agarres = 0;
  float vida_min = 100, vida_fin = 100;   // %
};
struct Cuadro {   // un cuadro de pelea (memoria del luchador del lado 0; `codigo_rival`, del 1)
  int id = 0, accion = 0, codigo = 0, codigo_rival = 0, combo = 0;
  float vida = 0, vida_max = 0, ki = 0;
};
class Medidor {
 public:
  void Paso(unsigned combate, const Cuadro& c) {
    if (combate != combate_) *this = {}, combate_ = combate;
    if (tomada_) return;
    const bool mismo = m_.cuadros && c.id == previo_.id;   // al entrar un relevo, su vida y su ki no son un gasto
    ++m_.cuadros;
    m_.combo = std::max(m_.combo, c.combo);
    if (c.vida_max > 0) {
      m_.vida_fin = std::clamp(100 * c.vida / c.vida_max, 0.0f, 100.0f);
      m_.vida_min = std::min(m_.vida_min, m_.vida_fin);
    }
    if (mismo) {
      m_.contras += c.accion == 39 && previo_.accion != 39;
      m_.tecnicas += c.accion != 39 && previo_.ki - c.ki >= 900;   // de golpe, como pasarela.cpp; el teletransporte tambien gasta
      m_.agarres += Agarra(c) && !Agarra(previo_);
    }
    previo_ = c;
  }
  // La medida del combate que se acaba de ganar vale UNA vez: un segundo aviso del mismo combate no vuelve a contar.
  Medida Tomar() {
    const Medida m = tomada_ ? Medida{} : m_;
    tomada_ = true;
    return m;
  }

 private:
  // agarre comun 0x480..0x48F: la victima lleva el codigo siguiente al del que agarra (pasarela.cpp, medido 2026-10-17)
  static bool Agarra(const Cuadro& c) {
    return c.codigo >= 0x480 && c.codigo < 0x490 && !(c.codigo_rival >= 0x480 && c.codigo_rival < c.codigo);
  }
  unsigned combate_ = 0;
  bool tomada_ = false;
  Medida m_;
  Cuadro previo_;
};

// `m`: un combate GANADO con el maestro del reto.
inline bool Cumple(const Reto& r, const Medida& m) {
  if (m.cuadros <= 0) return false;
  switch (r.tipo) {
    case Tipo::kVictorias: return true;
    case Tipo::kVida: return m.vida_fin >= float(r.valor);
    case Tipo::kTiempo: return m.cuadros <= r.valor * 60;
    case Tipo::kCombo: return m.combo >= r.valor;
    case Tipo::kTecnicas: return m.tecnicas >= r.valor;
    case Tipo::kSinTecnicas: return m.tecnicas == 0;
    case Tipo::kContras: return m.contras >= r.valor;
    case Tipo::kAgarres: return m.agarres >= r.valor;
    case Tipo::kRemontada: return m.vida_min <= float(r.valor);
  }
  return false;
}
// Suma el combate al progreso `n` y dice si con el se cobra: solo al llegar a `veces`, y ahi se queda.
inline bool Avanzar(const Reto& r, const Medida& m, int& n) {
  if (n >= r.veces || !Cumple(r, m)) return false;
  return ++n >= r.veces;
}
// Progreso guardado (cac.toml `retos`); [0] < 0 = ficha anterior a los retos. Las victorias con cada maestro salen de su %
// de entrenamiento (`por_combate` % cada una), sin llegar nunca a completar el reto: cargar una ficha no da premios.
inline void Preparar(std::array<int, kTotal>& v, const std::array<int, kMaestros>& entreno, int por_combate) {
  const bool vieja = v[0] < 0;
  for (int i = 0; i < kTotal; ++i) {
    const Reto& r = kRetos[i / kPorMaestro][i % kPorMaestro];
    if (vieja) v[i] = r.tipo == Tipo::kVictorias ? std::min(entreno[i / kPorMaestro] / por_combate, r.veces - 1) : 0;
    v[i] = std::clamp(v[i], 0, r.veces);
  }
}
}  // namespace dbz3::heroe::retos
