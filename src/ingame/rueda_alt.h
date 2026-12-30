// Buzón entre el dibujo, la lectura del mando local y la tarea de selección.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>

struct ImGuiIO;
int64_t dbz3_select_now_ms();

namespace dbz3::ingame::rueda_alt {
// La rueda clásica se puede cambiar por la rejilla ahora mismo: lo dice la línea de ayuda (AyudaRueda). Solo hilo de UI.
inline bool g_ofrece_rejilla = false;
const char* EtiquetaRejilla();
bool Activa();
bool SinMarcoLateral();
bool Tick(ImGuiIO& io, bool libre);

struct Rueda {
  int64_t vista = 0;
  uint32_t objeto = 0;
  uint64_t nativos = 0;  // por ID, no por posición de la rueda
  int id = -1, plaza = -1, mandos = 0;
  bool admite_extras = false;
};

// Incluso el rival que espera tiene su propia tarea de selección.
struct Escena {
  int64_t vista = 0;
  int id[2] = {-1,-1}, traje[2] = {}, jugador[2] = {};
  std::string traje_nombre[2];   // solo los trajes de mods
  std::array<int,64> identidad{};
  bool elige[2] = {}, capsulas = false;
};

struct Orden {
  int lado = -1, id = -1, pagina = -1, mando = 0;
  uint32_t objeto = 0;
  uint16_t boton = 0;
  int64_t hasta = 0;
  bool refrescar = false;  // la misma celda puede pertenecer ahora a otro lógico
};

// Lo último que el juego dio por hecho. La UI repite su petición hasta verla aquí.
struct Hecha {
  int id = -1;
  uint16_t boton = 0;
  int64_t vista = 0;
};

// Los únicos datos publicados son valores. Ni punteros guest en la UI ni
// referencias al catálogo de la UI en el hilo del juego.
inline std::mutex buzon;
inline std::array<Rueda, 2> ruedas;
inline Escena escena;
inline Rueda rueda_editor;  // sólo en la elección de personaje de Editar habilidades
inline Orden orden;
inline Hecha hecha;
inline std::atomic<int64_t> capturar_hasta{0};
// Momento de la última lectura de la escena: lo escriben los ganchos del guest
// y lo leen tanto la rejilla como la pastilla discreta de la rueda clásica.
inline std::atomic<int64_t> presentando{0};
// Los pasos propios de cambio de traje no deben cerrar y reiniciar la rejilla.
inline std::atomic<bool> pulsando{false};
constexpr uint32_t lt = 1u << 16, rt = 1u << 17, traje_ant = 1u << 18, traje_sig = 1u << 19;
constexpr uint32_t salto_ant = 1u << 20, salto_sig = 1u << 21;  // stick derecho arriba / abajo (sagas)
constexpr uint32_t rs = 0x0080;  // clic de stick derecho (XInput) y tecla de conmutación
constexpr uint32_t cambio = rs;

inline void LimpiarPresentando() { presentando.store(0); }

// Cargar un luchador para el juego a veces más de 180 ms: no es salir de la selección. Se sale cuando el
// juego ha dibujado varios cuadros seguidos sin ella (los cuenta la cola 2D; la escena los pone a cero).
inline std::atomic<int> cuadros_sin_escena{0};
inline bool JuegoParado(int64_t escena_vista, int64_t ahora) {
  return escena_vista && ahora - escena_vista < 4000 && cuadros_sin_escena.load() < 6;
}

// --- Conmutación en caliente (lógica pura, comprobable sin ImGui ni guest) ---
struct AccionCambio {
  bool alternar = false;
  bool nuevo_valor = false;  // true = rejilla, false = rueda clásica
  bool soltar = false;       // liberar captura y UIInputBlocker
  bool limpiar = false;      // limpiar orden/presentando/estado transitorio
  bool enfocar_actual = false;
};

inline AccionCambio EvaluarCambio(bool activa, bool quiere, bool online, bool capsulas,
                                  bool pilot_ocupado, bool en_seleccion) {
  AccionCambio a;
  if (!quiere || online || capsulas || pilot_ocupado || !en_seleccion) return a;
  a.alternar = true;
  a.nuevo_valor = !activa;
  a.soltar = true;
  a.limpiar = true;
  a.enfocar_actual = !activa;
  return a;
}

enum class VistaRueda { kClasica, kRejilla, kCapsulas, kOnline };

struct Conmutacion {
  VistaRueda vista = VistaRueda::kClasica;
  bool rejilla = false;
  bool bloqueo_ui = false;
  bool orden_pendiente = false;
  bool presentando_activo = false;
  bool transitorio = false;
  void Transitar(VistaRueda v) {
    vista = v;
    if (v == VistaRueda::kRejilla) {
      rejilla = true;
      transitorio = false;
      return;
    }
    rejilla = false;
    bloqueo_ui = false;
    orden_pendiente = false;
    presentando_activo = false;
    transitorio = false;
  }
  bool PuedeAlternar(bool online, bool capsulas, bool pilot_ocupado, bool en_seleccion) const {
    if (vista == VistaRueda::kOnline || vista == VistaRueda::kCapsulas) return false;
    return !online && !capsulas && !pilot_ocupado && en_seleccion;
  }
};

// --- Geometría pura del dibujo (1920 x 1080, sin ImGui) ---
struct Punto {
  float x = 0, y = 0;
};

struct Caja {
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
};

inline float Ancho(const Caja& c) { return c.x1 - c.x0; }
inline float Alto(const Caja& c) { return c.y1 - c.y0; }
inline Caja Cuadrada(float cx, float cy, float lado) {
  const float m = lado * 0.5f;
  return {cx - m, cy - m, cx + m, cy + m};
}
inline bool Solapan(const Caja& a, const Caja& b) {
  return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1;
}
inline bool Dentro(const Caja& a, const Caja& b) {
  return a.x0 >= b.x0 && a.y0 >= b.y0 && a.x1 <= b.x1 && a.y1 <= b.y1;
}
// Encaja una imagen de ancho x alto reales dentro de una caja centrada,
// conservando su relación de aspecto (sin recortes ni deformaciones).
inline Caja EncajarEn(float cx, float cy, float ancho, float alto, float srcW, float srcH) {
  if (srcW <= 0 || srcH <= 0 || ancho <= 0 || alto <= 0) return {};
  const float k = std::min(ancho / srcW, alto / srcH);
  const float w = srcW * k, h = srcH * k;
  return {cx - w * 0.5f, cy - h * 0.5f, cx + w * 0.5f, cy + h * 0.5f};
}
struct RectUV {
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
};
// Rectángulo fuente en píxeles del lienzo base -> píxeles de la textura real
// (packs HD x2/x3: la misma zona proporcional, nunca cortada).
inline RectUV UvProporcional(const RectUV& r, float baseW, float baseH, float picW, float picH) {
  const float sx = baseW > 0 ? picW / baseW : 1.f;
  const float sy = baseH > 0 ? picH / baseH : 1.f;
  return {r.x0 * sx, r.y0 * sy, r.x1 * sx, r.y1 * sy};
}

namespace diseno {
constexpr int kColumnas = 8, kFilas = 6, kPorPagina = kColumnas * kFilas;
constexpr float kPaso = 98.f, kCentroX = 609.f, kCentroY = 285.f;
constexpr float kCasilla = 96.f, kCara = 84.f, kFoco = 96.f, kCorchetes = 96.f;
constexpr float kFilaX0 = 554.f, kFilaX1 = 1350.f, kFilaAlto = 94.f;
constexpr float kPlacaAncho = 462.f, kPlacaAlto = 104.f, kPlacaY = 122.f;
constexpr float kPlacaXIzq = 327.f, kPlacaXDer = 1593.f;
constexpr float kRotuloMaxAncho = 360.f, kRotuloMaxAlto = 72.f;
constexpr float kRanuraLado = 76.f, kRanuraPaso = 83.f, kRanuraY = 244.f;
constexpr float kAyudaY = 1042.f, kAyudaAlto = 56.f;

inline Punto Centro(int i) {
  return {kCentroX + (i % kColumnas) * kPaso, kCentroY + (i / kColumnas) * kPaso};
}
inline Caja Casilla(int i) {
  const auto p = Centro(i);
  return Cuadrada(p.x, p.y, kCasilla);
}
inline Caja Cara(int i) {
  const auto p = Centro(i);
  return Cuadrada(p.x, p.y, kCara);
}
inline Caja Foco(int i) {
  const auto p = Centro(i);
  return Cuadrada(p.x, p.y, kFoco);
}
inline Caja Corchetes(int i) {
  const auto p = Centro(i);
  return Cuadrada(p.x, p.y, kCorchetes);
}
inline Caja Fila(int fila) {
  const float y = kCentroY + fila * kPaso;
  return {kFilaX0, y - kFilaAlto * 0.5f, kFilaX1, y + kFilaAlto * 0.5f};
}
inline Caja Placa(int k) {
  const float x = k ? kPlacaXDer : kPlacaXIzq;
  return {x - kPlacaAncho * 0.5f, kPlacaY - kPlacaAlto * 0.5f,
          x + kPlacaAncho * 0.5f, kPlacaY + kPlacaAlto * 0.5f};
}
inline Caja Rotulo(int k, float w, float h) {
  w = std::min(w, kRotuloMaxAncho);
  h = std::min(h, kRotuloMaxAlto);
  const float x = k ? (1788.f - w) : 132.f;
  return {x, kPlacaY - h * 0.5f, x + w, kPlacaY + h * 0.5f};
}
inline Caja Ranura(int k, int i) {
  const float x = k ? 1778.f - i * kRanuraPaso : 142.f + i * kRanuraPaso;
  return Cuadrada(x, kRanuraY, kRanuraLado);
}
inline Caja Ayuda(bool tag) {
  const float w = tag ? 1560.f : 1600.f;
  return {960.f - w * 0.5f, kAyudaY - kAyudaAlto * 0.5f,
          960.f + w * 0.5f, kAyudaY + kAyudaAlto * 0.5f};
}
inline int NumItemsAyuda(bool tag) { return tag ? 6 : 7; }
inline Caja ItemAyuda(bool tag, int i) {
  static constexpr float kTagW[] = {160.f, 245.f, 255.f, 300.f, 160.f, 290.f};
  static constexpr float kNormW[] = {155.f, 155.f, 185.f, 255.f, 205.f, 160.f, 290.f};
  const float* anchos = tag ? kTagW : kNormW;
  const int n = NumItemsAyuda(tag);
  const float anchoTotal = [&] {
    float s = 0;
    for (int j = 0; j < n; ++j) s += anchos[j] + (j + 1 < n ? 10.f : 0.f);
    return s;
  }();
  float x = 960.f - anchoTotal * 0.5f;
  for (int j = 0; j < i; ++j) x += anchos[j] + 10.f;
  return {x, kAyudaY - 27.f, x + anchos[i], kAyudaY + 27.f};
}
inline Caja ItemAjuste(bool tag) { return ItemAyuda(tag, NumItemsAyuda(tag) - 1); }
// Proyecta una caja del lienzo 1920x1080 de la imagen 16:9 del juego a una
// ventana cualquiera (4:3, 16:9, 21:9...) con bandas de letterbox/pillarbox.
inline bool AjustarAVentana(const Caja& c, float ventanaW, float ventanaH, Caja& out) {
  if (ventanaW <= 0 || ventanaH <= 0) return false;
  constexpr float k16x9 = 16.f / 9.f;
  float gw = ventanaW, gh = ventanaW / k16x9;
  if (gh > ventanaH) {
    gh = ventanaH;
    gw = ventanaH * k16x9;
  }
  const float ox = (ventanaW - gw) * 0.5f, oy = (ventanaH - gh) * 0.5f;
  const float s = std::min(gw / 1920.f, gh / 1080.f);
  out = {ox + gw * 0.5f + (c.x0 - 960.f) * s, oy + gh * 0.5f + (c.y0 - 540.f) * s,
         ox + gw * 0.5f + (c.x1 - 960.f) * s, oy + gh * 0.5f + (c.y1 - 540.f) * s};
  return Dentro(out, Caja{0, 0, ventanaW, ventanaH});
}
}  // namespace diseno
}  // namespace dbz3::ingame::rueda_alt
