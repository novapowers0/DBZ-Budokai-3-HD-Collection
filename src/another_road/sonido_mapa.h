// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <string>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "../region.h"
#include "../launcher/settings.h"
#include "../pasarela.h"
#include "../xma_propio.h"

// Sonido del mapa con el audio de la copia del jugador, leído al ejecutar: pistas de
// adx_usa.afs y el banco de combate (entrada 3983 de data_cmn.afs).
namespace dbz3::another_road::sonido {
// Número dentro del banco. Los de 100 en adelante son del banco de menús (entrada 2195): la mezcla del juego calla en el mapa.
enum Efecto : int { Choque = 1, Impacto = 2, Aviso = 5, Curacion = 15, Acometida = 19, Explosion = 23, Foco = 102, Recogida = 103 };
inline int Banco(int e) { return e < 100 ? 3983 : 2195; }

inline bool Silencio() {
  static const bool s = std::getenv("DBZ3_TEST_AR_SIN_SONIDO") || std::getenv("DBZ3_TEST_TACTICS_SIN_SONIDO");
  return s;
}
inline std::filesystem::path Region() { return dbz3::HostDataRoot() / (settings::Region() == "eu" ? "eu" : "us"); }

inline void Preparar() {
  if (Silencio()) return;
  for (int e : {Choque, Impacto, Aviso, Curacion, Acometida, Explosion, Foco, Recogida})
    xma::Precargar(Region() / "data_cmn.afs", Banco(e), e % 100);
}
inline void Tocar(Efecto e, float volumen) {
  REXLOG_INFO("dbz3 another_road: sonido mapa efecto={}", int(e));
  if (Silencio() || settings::AudioMute()) return;
  xma::Oir(Region() / "data_cmn.afs", Banco(e), e % 100, float(settings::MasterVolume()) * volumen);
}

// Se llama en cada fotograma. bioma < 0 = sin música. `callar` baja la mezcla del juego, donde sigue
// sonando el menú principal (igual que el tablero de B2 y la nave): lo nuestro sale por otra vía.
inline void Musica(int bioma, bool callar) {
  static int sonando = -1;
  static bool callado = false;
  if (callar != callado) {
    callado = callar;
    if (!Silencio())
      rex::cvar::SetFlagByName("audio_gain",
                               std::to_string(callar ? 0. : std::clamp(settings::MasterVolume(), 0., 1.)));
  }
  constexpr int pistas[] = {126, 130, 128, 127, 133, 135, 127};  // orden de BiomaMapa
  const int quiero = bioma < 0 ? -1 : pistas[std::min<size_t>(size_t(bioma), std::size(pistas) - 1)];
  if (quiero == sonando) return;
  if (sonando >= 0 && !Silencio()) pasarela::CallarMusicaPs2();
  sonando = quiero;
  REXLOG_INFO("dbz3 another_road: musica mapa pista={}", quiero);
  if (quiero < 0 || Silencio()) return;
  std::error_code ec;
  const auto region = Region();
  pasarela::OirMusicaPs2(std::filesystem::is_regular_file(region / "adx_usa.afs", ec) ? region : HostDataRoot(),
                         "adx_usa.afs", quiero, settings::AudioMute() ? 0.f : float(settings::MasterVolume()) * .6f);
}
}  // namespace dbz3::another_road::sonido
