#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

struct ImGuiIO;

namespace dbz3::radio {
// Se llama desde el panel del HUB antes de dibujar el menú. True si lo cubre Radio.
bool Dibujar(ImGuiIO& io);

// --- Salida de audio de la Radio: política pura (sin winmm ni SDL) ---
// Se prueba con dobles: un dispositivo abierto por pista; los cambios de volumen se aplican en
// caliente sin reabrir; el silencio (mute, sin foco, tapada) no cierra el dispositivo; un fallo o
// una pérdida del dispositivo lo cierran limpiamente y se reintenta con espera creciente, de modo
// que nunca quedan asas abiertas ni se queda muda tras recuperarse.
enum class EstadoSalida : std::uint8_t { kCerrada, kAbierta, kError };

// Contrato mínimo del backend de audio (winmm en radio.inl; doble en las pruebas):
//   bool Abrir(int pista, float volumen);  // abre el dispositivo y arranca/reanuda la pista
//   void Volumen(float volumen);           // volumen 0..1 en caliente, sin reabrir
//   void Cerrar();                         // para y cierra (idempotente, sin dejar asas)
//   bool Vivo() const;                     // false si el dispositivo falló desde fuera
template <class Dispositivo>
class SalidaRadio {
 public:
  static constexpr std::uint32_t kEsperaInicialMs = 500;
  static constexpr std::uint32_t kEsperaMaxMs = 8000;

  explicit SalidaRadio(Dispositivo& dispositivo) : d_(dispositivo) {}
  ~SalidaRadio() { Cerrar(); }
  SalidaRadio(const SalidaRadio&) = delete;
  SalidaRadio& operator=(const SalidaRadio&) = delete;

  static float SaneVolumen(float v) {
    return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f;
  }

  // Pista -1 = nada. Devuelve true si cambió el estado del dispositivo.
  bool Actualizar(int pista, float volumen, std::uint32_t ahora_ms) {
    const float vol = SaneVolumen(volumen);
    bool cambio = false;
    if (estado_ == EstadoSalida::kAbierta && !d_.Vivo()) {
      // El dispositivo se perdió (desconectado, error de escritura...): se cierra aquí y se
      // reintenta más tarde; nunca se deja el asa colgada ni se sigue marcando como abierta.
      d_.Cerrar();
      ++cierres_;
      estado_ = EstadoSalida::kError;
      ++fallos_;
      espera_ms_ = kEsperaInicialMs;
      reintento_ms_ = ahora_ms + espera_ms_;
      cambio = true;
    }
    if (pista < 0) {
      if (estado_ == EstadoSalida::kAbierta) {
        d_.Cerrar();
        ++cierres_;
        cambio = true;
      }
      estado_ = EstadoSalida::kCerrada;
      pista_ = -1;
      volumen_ = 0.0f;
      return cambio;
    }
    if (pista != pista_) {
      if (estado_ == EstadoSalida::kAbierta) {
        d_.Cerrar();
        ++cierres_;
      }
      pista_ = pista;
      volumen_ = vol;
      if (d_.Abrir(pista_, volumen_)) {
        estado_ = EstadoSalida::kAbierta;
        ++aperturas_;
        espera_ms_ = kEsperaInicialMs;
        reintento_ms_ = 0;
      } else {
        estado_ = EstadoSalida::kError;
        ++fallos_;
        espera_ms_ = kEsperaInicialMs;
        reintento_ms_ = ahora_ms + espera_ms_;
      }
      return true;
    }
    if (estado_ == EstadoSalida::kAbierta) {
      if (vol != volumen_) {
        d_.Volumen(vol);
        volumen_ = vol;
        cambio = true;
      }
      return cambio;
    }
    if (estado_ == EstadoSalida::kError) {
      if (ahora_ms < reintento_ms_) return cambio;
      if (d_.Abrir(pista_, vol)) {
        estado_ = EstadoSalida::kAbierta;
        ++aperturas_;
        volumen_ = vol;
        espera_ms_ = kEsperaInicialMs;
        reintento_ms_ = 0;
        cambio = true;
      } else {
        ++fallos_;
        espera_ms_ = std::min(espera_ms_ * 2, kEsperaMaxMs);
        reintento_ms_ = ahora_ms + espera_ms_;
      }
      return cambio;
    }
    // kCerrada con una pista válida: abrir.
    if (d_.Abrir(pista_, vol)) {
      estado_ = EstadoSalida::kAbierta;
      ++aperturas_;
      volumen_ = vol;
      espera_ms_ = kEsperaInicialMs;
      reintento_ms_ = 0;
      cambio = true;
    } else {
      estado_ = EstadoSalida::kError;
      ++fallos_;
      espera_ms_ = kEsperaInicialMs;
      reintento_ms_ = ahora_ms + espera_ms_;
    }
    return cambio;
  }

  void Cerrar() {
    if (estado_ == EstadoSalida::kAbierta) ++cierres_;
    d_.Cerrar();   // idempotente: tambien suelta un hilo terminado en estado de error
    estado_ = EstadoSalida::kCerrada;
    pista_ = -1;
    volumen_ = 0.0f;
    reintento_ms_ = 0;
    espera_ms_ = kEsperaInicialMs;
  }

  EstadoSalida Estado() const { return estado_; }
  int Pista() const { return pista_; }
  float Volumen() const { return volumen_; }
  int Aperturas() const { return aperturas_; }
  int Cierres() const { return cierres_; }
  int Fallos() const { return fallos_; }
  bool Abierto() const { return estado_ == EstadoSalida::kAbierta; }
  std::uint32_t ReintentoMs() const { return reintento_ms_; }

 private:
  Dispositivo& d_;
  EstadoSalida estado_ = EstadoSalida::kCerrada;
  int pista_ = -1;
  float volumen_ = 0.0f;
  std::uint32_t reintento_ms_ = 0, espera_ms_ = kEsperaInicialMs;
  int aperturas_ = 0, cierres_ = 0, fallos_ = 0;
};
}  // namespace dbz3::radio
