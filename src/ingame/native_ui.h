// dbz3 - Piezas del propio juego para las pantallas propias (marco, bocadillo, botones, fondos,
// anfitriones de los menus y caras del marcador). Se sacan de los AFS del jugador al arrancar, en
// memoria: ninguna imagen del juego va en la version publicada. Las usa style::Img.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace dbz3::ingame::native_ui {

struct Image {
  int w = 0, h = 0;
  std::vector<uint8_t> rgba;
};

// Una vez, con la ruta del juego ya resuelta: hilo propio que lee y decodifica las piezas.
void Prefetch();
bool Ready();
// Pieza `name` ("marco", "caras/11"...): la mueve a `out` (cada una se pide una vez).
bool Take(const std::string& name, Image& out);
// Atlas completo, sin recortar: las UV las produce el motor ACE original.
bool CombatAtlas(int entrada);
// Nivel base de un DDS seleccionado por su consumidor, sin publicarlo en la cache de imagenes.
bool DecodificarDds(std::span<const uint8_t> dds, Image& out);
// Cada DDS de una entrada ya descomprimida, con la huella de su nivel base (el nombre que lleva en un pack).
void RecorrerDds(std::span<const uint8_t> banco, const std::function<void(uint64_t, std::span<const uint8_t>)>& visita);
// Cuadrado de 120x120 con los ojos en el centro, de una hoja de caras de 256x128 (dibujo util 192x120, ojos en (96,60)).
// Para los retratos redondos: el centro de la textura entera (128) deja la cara a la izquierda. Pieza caras_cab/<id>.
Image Cabeza(const Image& hoja);
// Entrada `n` de un AFS del juego, ya descomprimida (LZX de XMemCompress); vacia si falla. Cualquier hilo.
std::vector<uint8_t> LeerEntrada(const std::filesystem::path& afs, int n);
// Banco local crudo o LZX. El límite se aplica antes y después de expandir.
std::vector<uint8_t> LeerBancoMod(const std::filesystem::path& archivo, size_t limite);
// Banco suelto del montador de personajes. El límite se aplica al archivo y al banco expandido.
std::vector<uint8_t> LeerBancoHud(const std::filesystem::path& archivo, size_t limite);

}  // namespace dbz3::ingame::native_ui
