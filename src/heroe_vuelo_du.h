#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace dbz3::vuelo_du {
constexpr float tau = 6.28318530718f;
struct Muestra {
  int slot = -1, id = -1, planeta = -1, modo = -1, anim = -1;
  uint32_t tarea = 0, avatar = 0;
  float x = 0, y = 0, z = 0, rumbo = 0, fx = 0, fy = 0;
  std::array<float, 16> vista{};  // +352, relativa al avatar, antes de su media vuelta
};
struct Figura {
  Muestra piloto;
  float lateral = 0, altura = 0, retraso = 0, giro = 0;
  int clip = 0, previo = -1;
  float tiempo = 0, anterior = 0, mezcla = 1;
};

// Coordenadas de pantalla en unidades de media ventana. La matriz del mapa
// gira con la cámara. Desplazar en X del mundo ocultaba al compañero al girar
// y al acercarse a una parada. Conservamos una calle libre junto al piloto.
inline bool PosicionEnVuelo(const Figura& f, std::array<float, 3>& posicion) {
  const auto& m = f.piloto;
  const auto& v = m.vista;
  const float d0 = -(v[14] + 9 * v[6]);
  if (!(d0 > 1 && m.fx > 0 && m.fy > 0)) return false;
  const float ox = (v[12] + 9 * v[4]) * m.fx / d0;
  const float oy = (v[13] + 9 * v[5]) * m.fy / d0;
  // Mantener manos y pies dentro del marco sin escalar la malla.
  const float d = std::max({d0 + .5f * f.retraso, 25.f * m.fy, 27.f * m.fx});
  const float kx = m.fx / d, ky = m.fy / d;
  const float margen = .97f - 11 * kx;
  const float separacion = 9.5f * (kx + m.fx / d0);
  if (!(margen > ox + separacion)) return false;
  const float x = std::clamp(ox + f.lateral * kx, ox + separacion, margen);
  // El nombre de la zona se escribe sobre el mapa en la esquina superior
  // derecha. Dejar libre el quinto superior para el rótulo y su remate.
  const float y = std::clamp(oy + f.altura * ky, 12 * ky - .97f, .60f - 12 * ky);
  // Deshacer la vista rígida para situar en 3D el centro del torso.
  for (int i = 0; i < 3; ++i) {
    posicion[i] = v[4*i] * (x / kx - v[12]) + v[4*i+1] * (y / ky - v[13]) -
                  v[4*i+2] * (d + v[14]);
    if (!std::isfinite(posicion[i])) return false;
  }
  posicion[1] -= 9;
  return true;
}

inline bool Valida(const Muestra& m) {
  if (m.id < 0 || m.id >= 44 || m.slot < 0 || !m.avatar || !m.tarea ||
      !(m.fx > .1f && m.fx < 12 && m.fy > .1f && m.fy < 12) ||
      !(std::abs(m.x) < 1e5f && std::abs(m.y) < 1e5f && std::abs(m.z) < 1e5f &&
        std::abs(m.rumbo) <= tau)) return false;
  const auto& v = m.vista;
  for (float a : v) if (!std::isfinite(a)) return false;
  for (int i : {0, 4, 8}) {
    if (std::abs(v[i+3]) > .001f) return false;
    for (int j = 0; j <= i; j += 4) {
      const float dot = v[i]*v[j] + v[i+1]*v[j+1] + v[i+2]*v[j+2];
      if (!(std::abs(dot - (i == j ? 1.f : 0.f)) < .01f)) return false;
    }
  }
  return std::abs(v[15]-1) < .001f && v[14] < -20 && v[14] > -2000 &&
         std::abs(v[12]*m.fx) < -.8f*v[14] && std::abs(v[13]*m.fy) < -v[14];
}

inline bool Corte(const Muestra& a, const Muestra& b) {
  if (a.slot != b.slot || a.id != b.id || a.tarea != b.tarea || a.avatar != b.avatar ||
      a.planeta != b.planeta || a.modo != b.modo || std::abs(a.fx-b.fx) > .04f ||
      std::abs(a.fy-b.fy) > .04f || std::abs(std::remainder(a.rumbo-b.rumbo,tau)) > .85f) return true;
  for (int i = 0; i < 15; ++i)
    if (std::abs(a.vista[i]-b.vista[i]) > (i < 12 ? .4f : 12.f)) return true;
  return false;
}

// Seguimiento relativo. Nunca escribe el estado del piloto. El retardo de
// velocidad se limita para no cruzar el eje central ni acercarse al visor.
class Seguimiento {
  Figura f{};
  float fase = 0, velocidad = 0, deriva = 0;
 public:
  void Salir() { *this = {}; }
  const Figura& Ver() const { return f; }
  bool Paso(const Muestra& m, float dt) {
    if (!Valida(m) || !std::isfinite(dt) || dt < 0) { Salir(); return false; }
    const auto& p = f.piloto;
    const float dx = std::remainder(m.x-p.x,16000.f), dz = std::remainder(m.z-p.z,16000.f);
    const float distancia = std::hypot(dx, m.y-p.y, dz);
    const bool nuevo = p.id < 0 || dt > .125f || Corte(p,m) || distancia > 28.f + 1500.f*dt;
    if (nuevo) { Salir(); dt = 0; }
    else if (!dt) return true;
    const float ang = nuevo ? 0.f : std::remainder(m.rumbo-p.rumbo,tau);
    const float k = -std::expm1(-dt/.115f);
    const float v = dt ? std::clamp(distancia/(dt*540.f),0.f,1.f) : 0.f;
    velocidad += k*(v-velocidad);
    deriva += k*((dt ? std::clamp(ang/dt,-2.f,2.f) : 0.f)-deriva);
    fase = std::fmod(fase+dt, 4.f);
    f.piloto = m;
    // Unidades del modelo B3 (altura nominal 19,6). Desfase vertical discreto en reposo.
    f.lateral = 28.f + 2.4f*deriva;
    f.retraso = 4.f + 9.f*velocidad;
    f.altura = -1.6f + .72f*(1.f-velocidad)*std::sin(fase*tau*.5f);
    f.giro = tau*.5f - .16f*deriva;
    // #ACM nativo en +192. El banco AR sólo conserva 0..4 y 12.
    int clip = m.anim == 12 ? 5 : m.anim >= 0 && m.anim <= 4 ? m.anim :
               (velocidad > .08f ? 2 : 0);
    if (nuevo) f.clip = clip;
    if (clip != f.clip) {
      f.previo = f.clip; f.anterior = f.tiempo;
      f.tiempo = 0; f.clip = clip;
    }
    f.tiempo += dt; f.anterior += dt;
    const float u = std::min(f.tiempo/.14f,1.f);
    f.mezcla = f.previo < 0 ? 1.f : u*u*(3.f-2.f*u);
    if (f.mezcla >= 1.f) f.previo = -1;
    return true;
  }
};

// --- Compañero nativo -------------------------------------------------------
// Segunda figura dibujada por el propio juego (heroe_vuelo_nativo.inl). Aquí sólo hay cuentas:
// colocación, giro, clip y presencia. Vectores fila, como el juego (p * matriz).
using Matriz = std::array<float, 16>;
struct Avatar {
  Matriz vista{};    // kMap+352: avatar -> cámara, sin media vuelta ni alabeo
  Matriz mundo{};    // kMap+416: mundo -> cámara, calculada en el mismo cuadro
  Matriz actual{};   // la del momento de dibujarlo (media vuelta, alabeo, salto y entrada en marca)
  float alabeo = 0, velocidad = 0, fx = 0;   // radianes; 0..1; 1/tangente horizontal
  int clip = 0;
  float tiempo = 0, duracion = 0;            // los del modelo del avatar en este cuadro
};

inline bool Rigida(const Matriz& m) {
  for (float a : m) if (!std::isfinite(a) || std::abs(a) > 1e6f) return false;
  for (int i : {0, 4, 8})
    for (int j = 0; j <= i; j += 4)
      if (std::abs(m[i]*m[j] + m[i+1]*m[j+1] + m[i+2]*m[j+2] - (i == j ? 1.f : 0.f)) > .02f) return false;
  return true;
}
inline float Fila(const Matriz& a, int i, const Matriz& b, int j) {
  return a[4*i]*b[4*j] + a[4*i+1]*b[4*j+1] + a[4*i+2]*b[4*j+2];
}
// Las dos matrices comparten cámara: su cociente es el giro del avatar en el mundo.
inline float RumboDe(const Avatar& a) { return std::atan2(-Fila(a.vista,0,a.mundo,2), Fila(a.vista,0,a.mundo,0)); }

class Escolta {
 public:
  static constexpr int kGiroU = 13;
  // Los demás (arranque, frenada, salto, entrada, vuelta en U) acaban y esperan al siguiente.
  static bool Repite(int c) { return c == 0 || c == 2 || c == 4 || (c >= 8 && c <= 10) || c == 12; }

  // l: 1 = a la derecha del piloto; -1 = a su izquierda (segundo compañero).
  void Entrar(bool en_sitio, float l = 1) { *this = {}; presencia = en_sitio ? 1.f : 0.f; lado = l; }
  void Quedarse(bool si) { quedarse = si; }
  bool Fuera() const { return presencia <= 0.f; }
  int Clip() const { return clip; }
  float Tiempo() const { return tiempo; }
  // Proporción de mezcla de sub_8208C5B0 en este cuadro (la cuenta de sub_821C2AE0).
  float Mezcla() const { return mezcla; }

  // cuadros: reloj del juego (1 = 1/60 s). duracion: la de cada clip del compañero; 0 = no lo tiene.
  bool Paso(const Avatar& a, float cuadros, const std::array<float,16>& duracion) {
    if (!Rigida(a.vista) || !Rigida(a.mundo) || !Rigida(a.actual)) return false;
    if (!(cuadros >= 0)) cuadros = 0;
    cuadros = std::min(cuadros, 15.f);
    const float s = cuadros/60.f;
    auto k = [&](float t) { return nuevo ? 1.f : -std::expm1(-s/t); };

    // El juego gira al avatar media vuelta de golpe al acabar el clip 13, que ya la llevaba dibujada.
    // Con el mismo clip y la misma fase, el compañero hace lo mismo. Cualquier otro salto se gira poco a poco.
    const float rumbo = RumboDe(a), d = nuevo ? 0.f : std::remainder(rumbo-previo,tau);
    const bool media = clip_avatar == kGiroU && a.clip != kGiroU && clip == kGiroU && std::abs(d) > 2.4f;
    if (!media) desvio = std::remainder(desvio-d,tau);
    desvio -= std::clamp(desvio*k(.16f),-9*s,9*s);
    previo = rumbo;
    deriva += k(.2f)*((s > 0 && !media ? std::clamp(d/s,-1.2f,1.2f) : 0.f)-deriva);
    alabeo += k(.14f)*(a.alabeo-alabeo);
    velocidad += k(.25f)*(std::clamp(a.velocidad,0.f,1.f)-velocidad);
    fase = std::fmod(fase+s,3.f);

    presencia = std::clamp(presencia+(quedarse ? s/1.2f : -s/.9f),0.f,1.f);
    const float fuera = 1-presencia*presencia*(3-2*presencia);
    // Arriba del mundo, visto por la cámara; derecha y atrás, horizontales. La figura queda a la derecha
    // del piloto aunque la cámara orbite, sin pasar por delante de él.
    const float ux = a.vista[4], uy = a.vista[5], uz = a.vista[6];
    float hx = uz*ux, hy = uz*uy, hz = uz*uz-1;   // (0,0,-1) sin su parte vertical
    const float h = std::max(std::sqrt(hx*hx+hy*hy+hz*hz),.05f);
    hx /= h; hy /= h; hz /= h;
    const float rx = hy*uz-hz*uy, ry = hz*ux-hx*uz, rz = hx*uy-hy*ux;
    const float fondo = -a.actual[14];
    const float atras = 1+2*velocidad;
    // Sitio entre el piloto y el borde del marco: calle libre a un lado y brazos dentro, en 4:3 y en panorámico.
    const float ancho = (a.fx > .1f ? 1/a.fx : .73f)*std::max(fondo-atras,20.f)-lado*a.actual[12];
    sitio += k(.25f)*(ancho-sitio);
    const float x = lado*(std::clamp(std::clamp(sitio-13,15.f,22.f)-lado*1.5f*deriva,15.f,std::max(sitio-9,15.f))+36*fuera);
    const float y = 1.5f+lado*.7f*(1-velocidad)*std::sin(fase*tau/3)+7*fuera;   // cada lado sube cuando el otro baja
    const float z = atras+(std::max(fondo,0.f)+8)*fuera;   // fuera del todo = detrás de la cámara

    // En el salto entre mapas el juego añade su propio giro: se toma de la matriz con que dibuja.
    const bool salto = Fila(a.actual,2,a.vista,2) > -.99999f;
    Matriz g = salto ? a.actual : a.vista;
    if (salto) for (int i : {0,1,2,8,9,10}) g[i] = -g[i];
    const float c = std::cos(desvio+tau/2), n = std::sin(desvio+tau/2);
    const float ca = std::cos(alabeo), na = std::sin(alabeo);
    for (int i = 0; i < 3; ++i) {
      const float f0 = c*g[i]-n*g[8+i], f1 = g[4+i], f2 = n*g[i]+c*g[8+i];
      m[i] = ca*f0+na*f1; m[4+i] = -na*f0+ca*f1; m[8+i] = f2;
      m[4*i+3] = 0;
    }
    m[12] = a.actual[12]+rx*x+ux*y-hx*z;
    m[13] = a.actual[13]+ry*x+uy*y-hy*z;
    m[14] = a.actual[14]+rz*x+uz*y-hz*z;
    m[15] = 1;

    Animar(a,cuadros,duracion,media);
    clip_avatar = a.clip;
    nuevo = false;
    return Rigida(m);
  }
  const Matriz& Donde() const { return m; }

 private:
  void Animar(const Avatar& a, float cuadros, const std::array<float,16>& duracion, bool media) {
    auto tiene = [&](int c) { return c >= 0 && c < 16 && duracion[size_t(c)] > 0; };
    const int quiere = tiene(a.clip) ? a.clip : 0;
    espera = quiere == clip ? 0 : espera+cuadros;
    // Reacciona 5 cuadros después que el piloto; la vuelta en U va a la vez.
    if (nuevo || (quiere != clip && (media || quiere == kGiroU || espera >= 5))) {
      clip = quiere; tiempo = 0; espera = 0;
      resto = nuevo || media ? 0.f : 12.f;
    } else {
      tiempo += cuadros;
    }
    const float largo = tiene(clip) ? duracion[size_t(clip)] : 1.f;
    if (clip == kGiroU && a.clip == kGiroU && a.duracion > 1)
      tiempo = std::clamp(a.tiempo/a.duracion,0.f,1.f)*largo;
    if (tiempo >= largo) tiempo = Repite(clip) ? std::fmod(tiempo,largo) : std::max(largo-1,0.f);
    if (cuadros <= 0) mezcla = resto > 0 ? 0.f : 1.f;
    else if (resto > cuadros) { mezcla = cuadros/resto; resto -= cuadros; }
    else { mezcla = 1; resto = 0; }
  }
  Matriz m{};
  float presencia = 0, previo = 0, desvio = 0, deriva = 0, alabeo = 0, velocidad = 0, fase = 0, sitio = 0;
  float tiempo = 0, espera = 0, resto = 0, mezcla = 1, lado = 1;
  int clip = 0, clip_avatar = 0;
  bool nuevo = true, quedarse = true;
};

bool Leer(Figura& f);
void Cortar();
} // namespace dbz3::vuelo_du

struct ImGuiIO;
namespace dbz3::pasarela::nave {
void PintarViajeroDu(const ImGuiIO& io, const dbz3::vuelo_du::Figura& f);
}
