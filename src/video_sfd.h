// dbz3 - Reproductor de videos SFD de CRI Sofdec (frente R7, 2026-10-16): las escenas de la historia de Infinite World
// (USR/FD01A..FD20.SFD + ENDING.SFD de la copia del jugador, leidas en marcha; nunca se reparten).
//
// SFD = MPEG-1 PS: video MPEG-2 512x448 (stream 0xE0; FFmpeg 4.4 del SDK, objetivo propio de src/video_sfd.cmake),
// audio ADX mono 48 kHz en dos streams (0xC0 "_jp.sfa", 0xC1 "_us.sfa": los nombres van en la cabecera Sofdec del
// stream 0xBF) y nada mas. Suena el idioma de voces del juego (ingles o japones) por winmm (waveOut, aparte de la mezcla del juego) con el volumen y el
// silencio del juego; el video va al reloj del audio. Se dibuja a pantalla completa por encima de todo (ImGui, fondo
// negro, 4:3 del video) y A o START lo saltan.
#pragma once
#include <filesystem>
#include <vector>

#include "pasarela.h"   // pasarela::Imagen

namespace dbz3::video {

// Subtitulos: los tiempos van DENTRO del SFD (bloque CRITAG "USRINFS TYPE=SUBTITLE" de los paquetes 0xBF del
// principio: por canal CHDAT/CHNO, TUNIT=30 y TIMEDAT {INTIME, DURTIME, CONTENT = indice de la imagen}; lo lee el
// propio IW con Movie_DrawFrameAndSubtitle, EU 0x338C10). USA usa canal 1; EU 2=inglés, 3=francés, 4=alemán,
// 5=italiano, 6=español. En EU FD08A fuerza canal 2 y mantiene las imágenes del idioma elegido.
// Empieza a reproducir (corta el que hubiera). Devuelve false si el archivo no existe. Hilo cualquiera.
bool Reproducir(const std::filesystem::path& ruta, std::vector<pasarela::Imagen> subtitulos = {}, int canal_subtitulos = 2);
// true desde Reproducir hasta que acaba o se salta. Mientras, el juego lee un mando neutro y su sonido calla
// (audio_gain 0); las pantallas ImGui propias (GetStateForUI) no deben leer el mando y, al acabar, esperar a que se
// suelte la A que lo salto.
bool Activo();
void Saltar();
// EU 0x18B138 s_E1122604_mwPlyPause_handle_is_in: pausa real del reproductor Sofdec (congela imagen, audio y
// subtitulos; el reloj del video deja de avanzar y waveOut queda en pausa). Idempotente: devuelve true si cambio.
bool Pausar(bool pausar);
bool Pausado();

// Videos de IW por indice (el de las tablas de escenas del ELF, EscenaIW::video: 0 FD01A, 1 FD01B, 2..7 FD02..FD07,
// 8 FD08A, 9 FD08B, 10..21 FD09..FD20) o kFinalIW = ENDING.SFD (creditos del final: sin subtitulos, musica estereo
// SBGMF_02, 4 min 51 s). ReproducirIW busca el SFD en una copia extraida; la campaña resuelve su propia ruta.
constexpr int kFinalIW = 22;
bool ReproducirIW(int video);
// Carga banco y canal juntos (entrada 77 + video) desde la misma fuente IW que la campaña, carpeta o ISO.
bool ReproducirEscenaIW(int video, const std::filesystem::path& ruta, const std::filesystem::path& fuente_iw);

}  // namespace dbz3::video
