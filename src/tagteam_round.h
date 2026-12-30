// Fase 3 aislada: politica host, sin direcciones guest ni reloj de pared.
#pragma once
#include "form_selection.h"
#include <cstdint>
#include <set>
#include <cmath>

namespace dbz3::tag::round {
struct PositionCache {
  std::array<float, 3> value{};
  bool valid = false;
  bool Remember(const std::array<float, 3>& position) {
    for (float v : position) if (!std::isfinite(v)) return false;
    value = position; valid = true; return true;
  }
};
inline bool ValidTeam(const std::vector<int>& ids) {
  if (ids.size() < 2 || ids.size() > 5) return false;
  std::set<int> unique;
  for (int id : ids) if (id < 0 || id >= forms::kIds || !unique.insert(id).second) return false;
  return true;
}
inline int OwnRequest(bool visited, int saved, int selected) { return visited ? saved : selected; }
// El juego suelta los huecos de forma sin usar al empezar y al acabar cada escena de golpe (sub_820FBB38 y
// sub_820FBCF8, por sub_82109380), tambien el del que entra. Con un solo reintento, la segunda suelta dejaba el
// relevo 10 s esperando un modelo que nadie habia pedido y luego lo cancelaba (medido 2026-12-21).
constexpr int kMaxPeticiones = 7;   // la primera y seis reintentos: tres escenas seguidas
inline bool PedirOtraVez(int reintentos, bool ring_out, bool ronda) {
  return !reintentos || (reintentos + 1 < kMaxPeticiones && !ring_out && !ronda);
}
inline bool ScratchFree(uint32_t current, bool slot6, bool slot7) {
  return current < 6 && !slot6 && !slot7;
}
inline bool CommitReady(bool local, bool online, bool peer0, bool peer1, bool free,
                        bool quiet, bool effects_quiet) {
  return local && (!online || (peer0 && peer1)) && free && quiet && effects_quiet;
}
enum class RestoreStep { kWait, kIssue, kConfirmed, kStale, kBlocked };
struct RestoreObservation {
  uint32_t generation = 0;
  int id = -1, current = 0, next = 0;
  bool legal = false, model_ready = false, context_ready = false;
  bool free = false, landed = false, fighting = false, quiet = false;
};
struct RestoreTicket {
  uint32_t generation = 0, began = 0;
  int id = -1, target = 0;
  bool issued = false, blocked = false;
  void Begin(uint32_t gen, int member, int form, uint32_t now) {
    *this = {}; generation = gen; id = member; target = form; began = now;
  }
  RestoreStep Poll(const RestoreObservation& o, uint32_t now) {
    if (!target) return RestoreStep::kWait;
    if (o.generation != generation || o.id != id) return RestoreStep::kStale;
    if (blocked) return RestoreStep::kBlocked;
    if (!o.legal) { blocked = true; return RestoreStep::kBlocked; }
    if (o.current == target && o.next == target && o.quiet) { target = 0; return RestoreStep::kConfirmed; }
    // Un timeout no autoriza liberar modelos ni forzar otra accion.
    if (now - began > 600) { blocked = true; return RestoreStep::kBlocked; }
    if (!issued && o.current == 0 && o.next == 0 && o.model_ready && o.context_ready &&
        o.free && o.landed && o.fighting && o.quiet) {
      issued = true; return RestoreStep::kIssue;
    }
    return RestoreStep::kWait;
  }
};

// --- TAG05 (cooperativo con dos mandos): asignacion de mando pura, sin guest ---
// Mando (0 = mando 1, 1 = mando 2) que lleva al miembro `member` del lado 0 en cooperativo.
// Con dos miembros cada mando lleva el suyo; con mas se alternan para que el mando 1 no se quede
// sin luchador en cuanto el mando 2 usa un relevo.
inline int CoopPad(int member) { return member < 0 ? 0 : (member & 1); }
// Lado al que van las pulsaciones del mando `user`: en cooperativo los dos mandos llevan el
// equipo del lado 0; en el resto, cada mando su lado. -1 si el mando no es 0/1.
inline int LadoDelMando(int user, bool coop) {
  if (user < 0 || user > 1) return -1;
  return coop && user == 1 ? 0 : user;
}
// Hueco de mando (X+5028) que debe leer el luchador activo.
inline int MandoDelActivo(bool coop, int activo) { return coop ? CoopPad(activo) : 0; }
// Miembro que entra: siguiente vivo (o el que va despues de ese si `second`).
template <class Caido>
inline int PickMember(int activo, int n, Caido caido, bool second = false) {
  if (n <= 0) return -1;
  if (activo < 0 || activo >= n) activo = 0;
  int found = 0;
  for (int s = 1; s < n; ++s) {
    const int k = (activo + s) % n;
    if (caido(k)) continue;
    if (!second || found++ == 1) return k;
  }
  return -1;
}
inline int VivosOtros(int activo, int n, const bool* caido) {
  int v = 0;
  for (int k = 0; k < n; ++k) v += k != activo && !caido[k];
  return v;
}

// --- #33 (ring out con companero vivo -> relevo, sin perder al luchador) ---
// Misma regla que RingOutToSwap: `convertir` = cuenta como KO y pide relevo; `repetido` = ya se
// conto y se sigue bloqueando el estado 5 del juego; los dos false = ring out normal.
struct PasoRingOut {
  bool convertir = false, repetido = false;
};
inline PasoRingOut EvaluarRingOut(bool giveup, bool activo_caido, int vivos_otros, uint32_t ahora,
                                  uint32_t& desde, uint32_t& ultimo, uint32_t tope = 600) {
  PasoRingOut r;
  if (giveup) return r;
  if (ahora - ultimo > 2) desde = ahora;
  ultimo = ahora;
  if (ahora - desde > tope) return r;
  if (!activo_caido && vivos_otros <= 0) return r;
  r.repetido = activo_caido;
  r.convertir = !activo_caido;
  return r;
}
inline bool PosicionValida(const float* p) {
  return p && std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]);
}
// Punto de reaparicion dentro del ring: a 60 del centro (0,0), del lado contrario al rival, a su
// altura; entradas no finitas o rival en el centro se sanean para no teletransportar a NaN.
inline bool PlanRingOutPos(float rival_x, float rival_y, float rival_z, float propia_y, float* salida) {
  if (!salida) return false;
  if (!std::isfinite(rival_x)) rival_x = 0.0f;
  if (!std::isfinite(rival_z)) rival_z = 0.0f;
  if (!std::isfinite(rival_y)) rival_y = std::isfinite(propia_y) ? propia_y : 0.0f;
  float dx = -rival_x, dz = -rival_z;
  const float len = std::sqrt(dx * dx + dz * dz);
  if (!(len >= 1.0f)) { dx = 1.0f; dz = 0.0f; } else { dx /= len; dz /= len; }
  salida[0] = dx * 60.0f;
  salida[1] = rival_y;
  salida[2] = dz * 60.0f;
  return PosicionValida(salida);
}
// X+3261 (cuerpo A oculto) tras un relevo: solo el parpadeo del teletransporte lo mantiene oculto;
// en KO, ring out o salida normal se fuerza visible aunque el juego lo hubiera ocultado.
inline bool CuerpoOcultoTrasRelevo(bool parpadeo_teleport) { return parpadeo_teleport; }
} // namespace dbz3::tag::round
