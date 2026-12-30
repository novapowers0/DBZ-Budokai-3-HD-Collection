// Dragon Survivors, rework 1.5.8. Dos usos:
//   survivors_rework_test hash TOML            -> una linea por luchador x mapa con el Hash (interruptor apagado). -DREF lo compila contra el codigo de RAIZ
//   survivors_rework_test juega V3 REWORK [n] [mapa] [luchador] [dificultad] [semilla] -> partidas enteras con bot, 0 si todas terminan
#include <atomic>
#include <cstdint>
#include <memory>
#include <charconv>
#include <cstring>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#include "src/survivors/juego.h"
using namespace dbz3::survivors;

struct Bot {
  uint64_t s;
  uint32_t Azar() { s = s * 6364136223846793005ULL + 1442695040888963407ULL; return uint32_t(s >> 33); }
  Entrada Mira(const Juego& j) {
    const float px = j.jugador.x, py = j.jugador.y;
    float fx = 0, fy = 0;
    auto huye = [&](float x, float y, float r2, float k) {
      const float vx = px - x, vy = py - y, d2 = vx * vx + vy * vy + 1e-3f;
      if (d2 < r2) fx += k * vx / d2, fy += k * vy / d2;
    };
    for (int i = 0; i < j.NumEnemigos(); ++i) { const VistaEnemigo e = j.Enemigo(i); huye(e.x, e.y, 25, 1); }
    if (j.jefe.estado != EstadoJefe::Ausente && j.jefe.estado != EstadoJefe::Muerto) huye(j.jefe.x, j.jefe.y, 100, 4);
    for (int k = 0; k < j.nEfectos; ++k)
      if (const Efecto2D& e = j.efectos[k]; e.hostil) {
        if (e.forma == Forma::Bola) huye(e.x, e.y, 9, 1);
        else if (e.forma == Forma::AvisoRayo || e.forma == Forma::Sombra) huye(e.x, e.y, (e.radio + 1) * (e.radio + 1), 3);
      }
    int g = -1;
    float m = 225;
    for (int k = 0; k < j.nGemas; ++k) {
      const float d2 = (j.gx[k] - px) * (j.gx[k] - px) + (j.gy[k] - py) * (j.gy[k] - py);
      if (d2 < m) m = d2, g = k;
    }
    if (g >= 0) { const float d = std::sqrt(m) + 1e-3f; fx += 0.35f * (j.gx[g] - px) / d, fy += 0.35f * (j.gy[g] - py) / d; }
    Entrada e{fx, fy};
#ifndef REF
    e = j.BotRework(e);
#endif
    return e;
  }
};

template <class F> void Hilos(size_t n, F&& f) {
  std::atomic<size_t> sig{0};
  std::vector<std::thread> th;
  for (unsigned h = 0; h < std::clamp(std::thread::hardware_concurrency() / 2, 1u, 6u); ++h)
    th.emplace_back([&] { for (size_t i; (i = sig++) < n;) f(i); });
  for (auto& t : th) t.join();
}

int Hashes(const Datos& d) {
  const size_t np = d.personajes.size(), ne = d.escenarios.size();
  if (!np || !ne) return 2;
  std::vector<uint64_t> h(np * ne * 2);
  std::atomic<bool> invalida{false};
  Hilos(h.size(), [&](size_t i) {
    auto j = std::make_unique<Juego>();
    Config c;
    c.escenario = int(i / 2 % ne), c.dificultad = int(i % 3);
    if (i & 1) c.meta_v2 = c.jugo = c.formas = c.ia = c.jefes_v2 = true;
    if (!j->Iniciar(d, int(i / 2 / ne), 77 + i, 300, c)) { invalida = true; return; }
    Bot b{i + 1};
    int pasos = 0;
    while (j->estado == Estado::Jugando || j->estado == Estado::Eligiendo) {
      if (++pasos > 60000) { invalida = true; return; }
      if (j->estado == Estado::Eligiendo) {
        if (j->nOpciones <= 0) { invalida = true; return; }
        j->Elegir(int(b.Azar() % uint32_t(j->nOpciones)));
      } else {
        j->Paso(b.Mira(*j));
      }
    }
    h[i] = j->Hash() ^ (uint64_t(j->derrotados) << 40);
  });
  if (invalida) {
    std::fputs("No se pudo completar una partida de referencia\n", stderr);
    return 1;
  }
  for (size_t i = 0; i < h.size(); ++i) std::printf("%zu %016llx\n", i, (unsigned long long)h[i]);
  return 0;
}

#ifndef REF
struct Fin { bool gana = false, sano = true; float min = 0, vida = 0; int nivel = 0, bajas = 0, esferas = 0, mal = 0, firmas = 0, esq = 0, justos = 0, jefes = 0, pactos = 0, reglas = 0; bool deseo = false; int b20 = 0, b60 = 0, b120 = 0; double f1 = 0; double fdano = 0, dano = 0, tj[2] = {}; };
Fin Juega(const Datos& d, int pj, int esc, uint64_t semilla, int dif) {
  auto j = std::make_unique<Juego>();
  Config c;
  c.escenario = esc, c.dificultad = dif, c.meta_v2 = c.rework = true;
  Fin f;
  if (!j->Iniciar(d, pj, semilla, 0, c)) return f.sano = false, f;
  Bot b{semilla * 7 + 1};
  int p = 0;
  for (; p < 120000 && (j->estado == Estado::Jugando || j->estado == Estado::Eligiendo); ++p) {
    if (j->estado == Estado::Eligiendo) {
      if (j->nOpciones <= 0) { f.sano = false; break; }
      j->Elegir(int(b.Azar() % uint32_t(j->nOpciones)));
    }
    else j->Paso(b.Mira(*j));
    if (j->estado == Estado::Jugando && j->jefe.estado != EstadoJefe::Ausente && j->jefe.estado != EstadoJefe::Muerto) f.tj[j->rw.jefe_n > 0] += 1.0 / 60;
    const double t = j->Minuto() * 60;
    if (t <= 20) f.b20 = j->derrotados;
    if (t <= 60) f.b60 = j->derrotados;
    if (t <= 120) f.b120 = j->derrotados;
    if (!j->rw.firmas) f.f1 = t;
    for (int e = 0; e < j->nEventos; ++e) f.reglas += j->eventos[e].tipo == TipoEvento::ReglaMapa;
    if (!std::isfinite(j->jugador.x + j->jugador.y + j->jugador.vida) || j->nEfectos > kMaxEfectos || j->NumEnemigos() > Sim::kMax) { f.sano = false; break; }
  }
  if (p >= 120000) f.sano = false;   // no acaba nunca
  f.gana = j->estado == Estado::Victoria, f.min = j->Minuto(), f.vida = j->jugador.vida, f.nivel = j->jugador.nivel, f.bajas = j->derrotados;
  f.esferas = j->rw.esferas, f.mal = j->rw.objetivos_mal, f.firmas = j->rw.firmas, f.esq = j->rw.esquives, f.justos = j->rw.justos;
  f.jefes = j->rw.jefe_n + f.gana, f.pactos = j->rw.firmados, f.deseo = j->rw.deseo >= 0, f.fdano = j->rw.firma_dano;
  for (double x : j->dano_tecnica) f.dano += x;
  return f;
}
#endif

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  Datos d;
  std::string err;
  if (!CargarDatos(argv[2], &d, &err)) return std::printf("no carga: %s\n", err.c_str()), 1;
  if (!std::strcmp(argv[1], "hash")) return Hashes(d);
#ifndef REF
  if (argc < 4 || !CargarRework(argv[3], &d, &err)) return std::printf("rework no carga: %s\n", err.c_str()), 1;
  if (!err.empty()) std::printf("avisos: %s\n", err.c_str());
  if (std::strcmp(argv[1], "juega") != 0 || argc > 9) return 2;
  auto numero = [](const char* v, auto& x) {
    const auto fin = v + std::strlen(v);
    const auto r = std::from_chars(v, fin, x);
    return r.ec == std::errc{} && r.ptr == fin;
  };
  int n = 8, dif = 0;
  if ((argc > 4 && (!numero(argv[4], n) || n <= 0)) ||
      (argc > 7 && (!numero(argv[7], dif) || dif < 0 || dif >= kDificultades))) {
    std::fputs("Partidas o dificultad no válidas\n", stderr);
    return 2;
  }
  const std::string mapa = argc > 5 ? argv[5] : "", luch = argc > 6 ? argv[6] : "";
  uint64_t s0 = 500;
  if (argc > 8 && (!numero(argv[8], s0) || s0 > UINT64_MAX - uint64_t(n - 1))) {
    std::fputs("Semilla inicial no válida\n", stderr);
    return 2;
  }
  struct Celda { int p, e; };
  std::vector<Celda> cs;
  for (size_t e = 0; e < d.escenarios.size(); ++e) for (size_t p = 0; p < d.personajes.size(); ++p)
    if ((mapa.empty() || mapa == "*" || d.escenarios[e].id == mapa) && (luch.empty() || luch == "*" || d.personajes[p].id == luch)) cs.push_back({int(p), int(e)});
  if (cs.empty()) {
    std::fputs("No hay ningún mapa y luchador que coincidan\n", stderr);
    return 2;
  }
  if (size_t(n) > 1000000 / cs.size()) {
    std::fputs("Más de un millón de partidas en una tanda. Divide la muestra.\n", stderr);
    return 2;
  }
  std::printf("Simulaciones: %zu combinaciones, %d por combinación, dificultad %d, semilla %llu\n",
              cs.size(), n, dif, static_cast<unsigned long long>(s0));
  std::vector<Fin> r(cs.size() * size_t(n));
  Hilos(r.size(), [&](size_t i) { r[i] = Juega(d, cs[i / size_t(n)].p, cs[i / size_t(n)].e, s0 + i % size_t(n), dif); });
  int malas = 0;
  std::printf("%-10s %-10s %5s %5s %5s %6s %7s %4s %6s %6s %5s %6s %5s %6s | %5s %5s %5s %5s\n", "mapa", "luchador", "gana%", "min", "nivel", "bajas", "esferas", "mal", "firmas", "esquiv", "justo", "firma%", "jefes", "deseo%", "B20", "B60", "B120", "F1_s"); // al final de cada fila: segundos que aguanta cada jefe (el final, solo en victorias)
  for (size_t c = 0; c < cs.size(); ++c) {
    Fin s;
    double g = 0, q = 0, mn = 0;
    for (int k = 0; k < n; ++k) {
      const Fin& f = r[c * size_t(n) + size_t(k)];
      malas += !f.sano, g += f.gana, q += f.deseo, mn += f.min;
      s.nivel += f.nivel, s.bajas += f.bajas, s.esferas += f.esferas, s.mal += f.mal, s.firmas += f.firmas, s.esq += f.esq, s.justos += f.justos, s.jefes += f.jefes, s.b20 += f.b20, s.b60 += f.b60, s.b120 += f.b120, s.f1 += f.f1, s.fdano += f.fdano, s.dano += f.dano, s.tj[0] += f.tj[0], s.tj[1] += f.gana ? f.tj[1] : 0;
    }
    const double N = n;
    std::printf("%-10s %-10s %5.0f %5.1f %5.1f %6.0f %7.1f %4.1f %6.1f %6.0f %5.0f %6.0f %5.1f %6.0f | %5.1f %5.0f %5.0f %5.0f | jefes %4.0f s %4.0f s\n", d.escenarios[size_t(cs[c].e)].id.c_str(), d.personajes[size_t(cs[c].p)].id.c_str(), 100 * g / N,
                mn / N, s.nivel / N, s.bajas / N, s.esferas / N, s.mal / N, s.firmas / N, s.esq / N, s.justos / N, 100 * s.fdano / std::max(1.0, s.fdano + s.dano), s.jefes / N, 100 * q / N, s.b20 / N, s.b60 / N, s.b120 / N, s.f1 / N, s.tj[0] / N, s.tj[1] / std::max(1.0, g));
  }
  std::printf("partidas rotas: %d\n", malas);
  return malas != 0;
#endif
}
