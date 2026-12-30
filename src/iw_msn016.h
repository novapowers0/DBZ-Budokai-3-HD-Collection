#pragma once

// MSN016: tareas de la ronda, sin memoria invitada. Un paso = un campo de la fuente.
#include <array>
#include <cmath>
#include <cstdint>

#include "iw_azar.h"

namespace dbz3::iwdisparo::msn016 {

struct Marca {
  int tipo = 0;
  float x = 0, z = 0, paso = 0, dura = 0;
};

// EU 31D8F0 y 127CA0. El tiempo ya lleva el delta al salir del generador.
inline void Generar(std::array<Marca, 5>& ruta, uint32_t& semilla, float dt) {
  iwazar::Contexto azar;
  azar.Cambiar(semilla);
  for (auto& m : ruta) {
    m.tipo = int(azar.Memory(32) % 10);
    m.x = float(azar.Memory(32) % 230) - 140.0f;
    m.z = float(azar.Memory(32) % 270) - 90.0f;
    m.paso = float(azar.Memory(32) & 127) / 16.0f;
    m.dura = (float(azar.Memory(32) & 127) + 32.0f) * dt;
  }
  semilla = azar.Estado();
}

// EU 31D4E0: compara la marca y el destino movil *antes* del switch. La
// caducidad y la distancia pueden avanzar el indice dos veces en un campo.
constexpr int Avances(float vida, float marca, float destino, float radio) {
  return int(vida < 0) + int(marca < radio && destino != radio);
}
static_assert(Avances(-1, 29, 31, 30) == 2 && Avances(0, 29, 30, 30) == 0);

inline bool Perseguir(std::array<Marca, 5>& ruta, int& i, float& x, float& z, float& rumbo,
                      float& wx, float& wz, float dt) {
  if (i < 0 || !std::isfinite(dt) || dt < 0) return true;
  if (dt == 0) return i >= int(ruta.size());
  const float paso = dt * 3.0f, radio = paso * 10.0f;
  while (i < int(ruta.size())) {
    auto& m = ruta[i];
    const float dm = std::hypot(m.x - x, m.z - z);
    const float dw = std::hypot(wx - x, wz - z);
    if (dw < radio && dm > radio) wx = m.x, wz = m.z;
    const int saltos = Avances(m.dura, dm, dw, radio);
    if (saltos) {
      i += saltos;
      continue;
    }
    if (!m.tipo) return true;
    // EU 1424E0 normaliza y multiplica; no trunca al llegar al destino.
    if (m.tipo == 1 || m.tipo == 9) wx = m.x, wz = m.z;
    else {
      const float dx = m.x - wx, dz = m.z - wz, l = std::hypot(dx, dz);
      if (l > 0) wx += dx * m.paso / l, wz += dz * m.paso / l;
    }
    const float dx = wx - x, dz = wz - z, l = std::hypot(dx, dz);
    if (l > 0) {
      x += dx * paso / l;
      z += dz * paso / l;
      rumbo = std::atan2(wx - x, wz - z);
    }
    m.dura -= dt;
    return false;
  }
  return true;
}

// EU 309AE0: el analogico elige direccion, no velocidad. Rechaza por
// componente y prueba la cruceta de izquierda a derecha y de arriba abajo.
inline void Mover(float& x, float& z, uint16_t pad, int sx, int sy) {
  if (std::abs(sx) > 32 || std::abs(sy) > 32) {
    const float ang = std::atan2(float(sy), float(sx));
    const float nx = x + 1.5f * std::cos(ang), nz = z + 1.5f * std::sin(ang);
    if (nx >= -111 && nx <= 74) x = nx;
    if (nz >= 60 && nz <= 280) z = nz;
  } else {
    if ((pad & 0x80) && x - 1.5f >= -111) x -= 1.5f;
    if ((pad & 0x20) && x + 1.5f <= 74) x += 1.5f;
    if ((pad & 0x10) && z - 1.5f >= 60) z -= 1.5f;
    if ((pad & 0x40) && z + 1.5f <= 280) z += 1.5f;
  }
}

// EU 30A800/2EF990: dos temporizadores independientes; el disparo no se
// ejecuta al expirar el primero, sino en la siguiente llamada a Fire.
enum class Efecto { ninguno, preparar, lanzar, volver };
struct Fuego {
  int fase = 0;
  float espera = 0;
  constexpr Efecto Paso(float dt) {
    if (!(dt > 0) || !std::isfinite(dt)) return Efecto::ninguno;
    switch (fase) {
      case 0: fase = 1; espera = 32; return Efecto::preparar;
      case 1: if ((espera -= dt) < 0) fase = 2; break;
      case 2: fase = 3; espera = 32; return Efecto::lanzar;
      case 3: if ((espera -= dt) < 0) { fase = 0; return Efecto::volver; } break;
    }
    return Efecto::ninguno;
  }
};
constexpr bool Ciclo(float dt, int impacto, int vuelta) {
  Fuego f;
  for (int i = 1; i <= vuelta; ++i) {
    const auto esperado = i == 1 ? Efecto::preparar : i == impacto ? Efecto::lanzar :
                          i == vuelta ? Efecto::volver : Efecto::ninguno;
    if (f.Paso(dt) != esperado) return false;
  }
  return f.fase == 0;
}
static_assert(Ciclo(1, 35, 68) && Ciclo(1.2f, 29, 56));

// EU 309DF0 (MgShoot_UpdateHudWarnings): las barras se muestrean antes
// de Charge/Fire y del desplazamiento de Cell, incluso en LowEnergyWait.
struct Avisos {
  float energia = 1, altura = 0, tiempo = 0;
  bool baja = false, peligro = false, repetido = false;
  bool Paso(float e, float h, float dt) {
    energia = e;
    altura = h;
    peligro = h >= 0.5f;
    if (!baja) {
      if (double(e) <= 0.2) baja = true, repetido = false, tiempo = 0;
      return false;
    }
    if (double(e) > 0.2) { baja = false; return false; }
    const bool pitido = tiempo >= (repetido ? 90 : 50);
    if (pitido) tiempo = 0, repetido = true;
    tiempo += dt;
    return pitido;
  }
};

}  // namespace dbz3::iwdisparo::msn016
