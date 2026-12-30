// Dragon Universe: seleccion efimera del combate personal, nunca de la rueda.
#pragma once
#include "form_selection.h"

namespace dbz3::tag::du {
// Unicamente sub_82156CE8 (US) / sub_82156CA8 (EU). La ultima escena por si sola
// no identifica el origen de una seleccion de Duelo, practica o demostracion.
inline bool Entrada(uint32_t sel, uint32_t lr, bool eu) {
  return sel == 0x82439F90u && lr == (eu ? 0x82156D30u : 0x82156D70u);
}

using Caps = std::array<uint16_t, 8>;
struct Plan {
  bool personal = false;  // tambien en solitario: no heredar miembros de VS
  int heroe = -1, rival = -1, aliado = -1, aliado2 = -1;   // el segundo, solo si hay primero
  int traje = 0;
  std::array<int, 2> trajes{};   // los de los aliados (0 el normal)
  std::array<Caps, 3> caps{};

  bool ParValido(int candidato) const {
    return personal && heroe >= 0 && heroe < 64 && rival >= 0 && rival < forms::kIds &&
           candidato >= 0 && candidato < forms::kIds && candidato != rival && candidato != heroe && heroe != rival;
  }
  // Se apunta en el primer sitio libre: false = no cabe o repite.
  int TrajeDe(int k) const { return k == 0 ? traje : k <= 2 ? trajes[size_t(k - 1)] : 0; }
  bool Anadir(int id, const Caps& suyas, int su_traje = 0) {
    if (!ParValido(id) || id == aliado || aliado2 >= 0) return false;
    caps[aliado < 0 ? 1 : 2] = suyas;
    trajes[aliado < 0 ? 0 : 1] = su_traje;
    (aliado < 0 ? aliado : aliado2) = id;
    return true;
  }
  // `actual` puede ser un companero: al repetir un combate perdido sigue en pantalla el ultimo que peleo.
  bool Iniciar(int lado, int actual, int contrario, bool local) const {
    return lado == 0 && local && ParValido(aliado) && contrario == rival &&
           (actual == heroe || actual == aliado || (aliado2 >= 0 && actual == aliado2));
  }
};

inline bool CapsValidas(const Caps& caps, uint32_t limite) {
  if (!limite || limite > 65535 || caps[0] > 7) return false;
  for (int i = 1; i <= caps[0]; ++i) if (caps[i] >= limite) return false;
  return true;
}

// Conservar las cápsulas nativas de la escena, su orden y los huecos sin usar.
// Se añaden las de la ficha una vez, sin desplazar requisitos de la historia.
inline Caps ConEquipo(Caps caps, const std::array<int, 4>& equipo, uint32_t limite) {
  if (!CapsValidas(caps, limite)) return caps;
  for (int cap : equipo) {
    if (caps[0] == 7) break;
    if (cap <= 0 || uint32_t(cap) >= limite) continue;
    const auto fin = caps.begin() + 1 + caps[0];
    if (std::find(caps.begin() + 1, fin, cap) == fin)
      caps[++caps[0]] = uint16_t(cap);
  }
  return caps;
}

inline bool Compatible(const forms::Snapshot& ficha) {
  // Las formas 6 y 7 comparten sus dos huecos con los modelos del relevo.
  return ficha.count <= 6 && forms::Availability(ficha, 0) == forms::Reason::kOk;
}

// Publicar una vez por seleccion, incluso vacia. El estado vive bajo el candado de combate.
void Preparar(const Plan& plan);
}  // namespace dbz3::tag::du
