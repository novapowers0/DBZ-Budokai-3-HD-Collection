#pragma once

// Tiempos de pared de la interfaz, no del swap del invitado. Solo a peticion
// expresa: DBZ3_B1_PERFIL=1 y dbz3_perf_logging. Un objeto por reproductor.
#include <array>
#include <chrono>
#include <cstdlib>

namespace dbz3::pasarela::cine1910 {
struct PerfilB1 {
  using Reloj = std::chrono::steady_clock;
  using Instante = Reloj::time_point;
  enum Fase { Audio, Guion, Geometria, Raster, Bandas, Sombras, Velos, Copia, Textura, Total };
  std::array<double, Total> ms{};
  Instante inicio{}, anterior{}, marca{};
  double intervalo = 0;
  bool activo = false;

  static double Ms(Instante a, Instante b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
  }
  static bool Habilitado() {
#ifdef DBZ3_B1_CVARS
    const char* v = std::getenv("DBZ3_B1_PERFIL");
    return v && *v == '1' && REXCVAR_QUERY(bool, dbz3_perf_logging);
#else
    return false;
#endif
  }
  void Empezar() {
    if (!activo) return;
    ms.fill(0);
    marca = Reloj::now();
    if (anterior == Instante{}) inicio = marca;
    else intervalo = Ms(anterior, marca);
    anterior = marca;
  }
  void Paso(Fase fase) {
    if (!activo) return;
    const auto t = Reloj::now();
    ms[fase] += Ms(marca, t);  // acumula tambien el segundo dibujo si el panoramico deja huecos
    marca = t;
  }
  void Registrar(int spx, int toma, double u, int ancho, size_t tris, bool rapido) const {
#ifdef DBZ3_B1_CVARS
    if (activo) REXLOG_INFO("B1frame {} {} {:.3f} {} {} {} {:.4f} {:.4f} {:.4f} {:.4f} {:.4f} {:.4f} {:.4f} {:.4f} {:.4f} {:.4f}",
        spx, toma, u, ancho, tris, int(rapido), intervalo, ms[Audio], ms[Guion], ms[Geometria],
        ms[Raster], ms[Bandas], ms[Sombras], ms[Velos], ms[Copia], ms[Textura]);
#endif
  }
  void Fin(int spx, double u, double salida) const {
#ifdef DBZ3_B1_CVARS
    if (activo) REXLOG_INFO("B1fin {} real_ms={:.3f} salida_ms={:.3f} reloj_ms={:.3f}",
                            spx, Ms(inicio, anterior), salida * 1000 / 60, u * 1000 / 60);
#endif
  }
};
} // namespace dbz3::pasarela::cine1910
