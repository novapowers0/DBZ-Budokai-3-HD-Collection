// Progreso de la historia B1 (Contents) en el save de la Pasarela (user_data/dbz3/pasarela/progreso.toml).
// NUNCA toca el save nativo del juego. Logica pura, sin dependencias: la usa pasarela_misiones.cpp y la comprueba
// tools/verificar_historia_b1_progreso.py compilandola aparte (sin juego). Todo va tras dbz3_historia_b1 (OFF).
//
// Claves (enteras) en progreso.toml:
//   b1_cap<S>   capitulos ABIERTOS de la saga S (1..n); el 1 siempre. Es la clave que ya existia (no cambia).
//   b1_hecho<S> mascara de capitulos SUPERADOS de la saga S (bit = capitulo local). Nueva; sin ella = 0.
//   b1_ultimo   ultimo capitulo elegido (global 1..29; 0 = ninguno). Nueva; el Contents vuelve a ese cursor.
#pragma once
#include <algorithm>
#include <string>

namespace dbz3::pasarela::b1prog {

constexpr int kSagas = 3, kCaps = 29;
constexpr int kCapsSaga[kSagas] = {7, 10, 12}, kBase[kSagas] = {0, 7, 17};

inline std::string ClaveAbiertos(int saga) { return "b1_cap" + std::to_string(saga); }
inline std::string ClaveHechos(int saga) { return "b1_hecho" + std::to_string(saga); }
inline const char* ClaveUltimo() { return "b1_ultimo"; }

inline bool CapValido(int c) { return c >= 0 && c < kCaps; }
inline int SagaDe(int c) {
  int s = kSagas - 1;
  while (s > 0 && c < kBase[s]) --s;
  return s;
}
inline int Local(int c) { return c - kBase[SagaDe(c)]; }
// Valor guardado -> capitulos abiertos validos (un save corrupto o a mano nunca deja la saga vacia ni se pasa).
inline int Abiertos(int guardado, int saga) { return std::clamp(guardado, 1, kCapsSaga[saga]); }
// Al superar el capitulo local `li`: abre el siguiente (sin pasar de la saga) y no cierra nada ya abierto.
inline int AbiertosTras(int guardado, int saga, int li) {
  return std::min(kCapsSaga[saga], std::max(Abiertos(guardado, saga), li + 2));
}
inline int HechosTras(int guardado, int li) { return (guardado < 0 ? 0 : guardado) | (1 << li); }
inline bool Hecho(int guardado, int li) { return guardado > 0 && (guardado >> li & 1); }
// Cursor al abrir el Contents: ultimo capitulo elegido, recortado a lo abierto (0 = ninguno).
struct Cursor { int saga, fila; };
inline Cursor CursorDe(int ultimo, int abiertos_de_su_saga) {
  if (ultimo < 1 || ultimo > kCaps) return {0, 0};
  const int c = ultimo - 1, s = SagaDe(c);
  return {s, std::clamp(Local(c), 0, std::max(0, Abiertos(abiertos_de_su_saga, s) - 1))};
}

}  // namespace dbz3::pasarela::b1prog
