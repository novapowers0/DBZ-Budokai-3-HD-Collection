#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>
#include <memory>
#include <mutex>
#include <vector>

struct ImGuiIO;
namespace dbz3::musica { struct Pista; }

namespace dbz3::ingame::escenario_alt {
bool Activa();
bool SinMarcoLateral();
bool Tick(ImGuiIO& io, bool libre);

inline int64_t Ahora() {
  using namespace std::chrono;
  return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

// El guest publica una lista inmutable por sesión. La UI nunca guarda direcciones PPC.
struct Registro {
  int id, variante;
};
struct Foto {
  uint64_t sesion = 0;
  int registro = -1;
  uint16_t botones = 0;
  std::shared_ptr<const std::vector<Registro>> lista;
  uint64_t revision = 0;
};
enum class Guardar { Nada, Original, Aleatoria, Fija };
struct Orden {
  int registro = -1;
  uint16_t confirmar = 0;
  bool azar = false, cambiar_audio = false;
  std::shared_ptr<const musica::Pista> previa;
  Guardar guardar = Guardar::Nada;
  std::string fuente;
  std::shared_ptr<const musica::Pista> fija;
};

// Toda la navegación y la confirmación ocurren en el mismo fotograma del juego.
// La interfaz sólo recibe una línea de texto. No guarda punteros a memoria del juego.
struct Franja {
  std::string titulo, origen, filtro;
  int posicion = 0, total = 0, repetidas = 0;
  uint32_t entrada_bloqueada = 0;
  bool bloqueada = false, sin_miniatura = false, varios = false;
};
inline std::mutex buzon;
inline Franja franja;
inline std::atomic<int64_t> visto{0};
inline std::atomic<int> salto{0};
bool Solicitada();

inline const char* Texto(int idioma, const char* es, const char* en, const char* ja, const char* de,
                         const char* fr, const char* it, const char* pt) {
  switch (idioma) {
    case 2: return ja;
    case 3: return de;
    case 4: return fr;
    case 5: return es;
    case 6: return it;
    case 9: return pt;
    default: return en;
  }
}
}  // namespace dbz3::ingame::escenario_alt
