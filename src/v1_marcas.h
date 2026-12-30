#pragma once
// CIERRE50-V1: marcas de tiempo de carga. Apagadas por defecto; se encienden con DBZ3_TEST_MARCAS_V1=1.
#include <chrono>
#include <cstdlib>
#include <string>
#include <utility>
#include <rex/logging.h>

namespace dbz3::v1 {
inline bool Marcas() {
  static const bool on = std::getenv("DBZ3_TEST_MARCAS_V1") != nullptr;
  return on;
}
inline double Ms() {
  using Reloj = std::chrono::steady_clock;
  static const Reloj::time_point t0 = Reloj::now();
  return std::chrono::duration<double, std::milli>(Reloj::now() - t0).count();
}
class Marca {
 public:
  explicit Marca(const char* que) : on_(Marcas()), t0_(Ms()), que_(on_ ? que : "") {}
  explicit Marca(std::string que) : on_(Marcas()), t0_(Ms()), que_(on_ ? std::move(que) : std::string()) {}
  ~Marca() {
    if (on_) REXLOG_INFO("dbz3 v1marca: {} {:.1f} ms", que_, Ms() - t0_);
  }
  Marca(const Marca&) = delete;
  Marca& operator=(const Marca&) = delete;
 private:
  bool on_;
  double t0_;
  std::string que_;
};
}  // namespace dbz3::v1
