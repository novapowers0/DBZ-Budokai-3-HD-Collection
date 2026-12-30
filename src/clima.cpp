// dbz3 - CLIMA (ficha 10): hora y tiempo del escenario durante el combate. US y EU (src/eu_map.h).
// Apagado por defecto: opcion dbz3_clima, regla de reto (Activar) o DBZ3_CLIMA=1 / =rapido en pruebas. Fuera en
// online (solo se veria en un PC). Reparto: aqui el reloj, el tiempo y la niebla; el cielo (atardecer, estrellas, luna,
// nubes, rayos) lo pinta rexgpu-xenos con lo que se le manda en cada fotograma (dbz3_night.hlsl); la lluvia y la nieve,
// escenarios.cpp (TickClimaNativo).
//
// Mapa del juego (US, medido 2026-10-15):
//   Oscurecimiento del escenario del propio juego, el de la entrada en modo hiper (cielo y escenario oscuros, los
//   luchadores no): mgr+35180 = cuanto (el juego llega a 0,75 y vuelve a 0) y mgr+35184 = su fundido 0..1,
//   mgr = *0x823D6CF4. Medido con volcados de memoria antes/durante/despues del modo hiper (rival quieto).
//   Niebla: G = 0x823A3D80 (G+0 registro, G+0x20 #ZDD cargado, G+64 variante, G+76 banderas, 0x20 = niebla);
//   registro (0x82323760 + i*92) +0x1C + variante*32: [0] luz (0x82322B30, 80 B), [1] niebla (0x823232A0, 20 B:
//   color, 2 floats, inicio, fin). sub_820C2058 (cada fotograma de escenario, por puntero) borra la pantalla y
//   pone la niebla: sub_82085650 (activa), sub_82085670 (color 0x82389424), sub_82085688 (inicio, fin).
//   La niebla no llega al cielo (solo al fondo lejano); el color de los materiales (#AWO +0x20) no se usa al dibujar
//   el escenario (probado: sin efecto).

#include "clima.h"

#include "cine.h"
#include "escenarios.h"
#include "gigantes.h"
#include "iw_minijuegos.h"
#include "cinematica.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "generated/dbz3_init.h"
#include "eu_map.h"
#include "net/netplay.h"

#ifdef _WIN32
#include <windows.h>
#undef min
#undef max
#endif

REXCVAR_DEFINE_BOOL(dbz3_clima, false, "DBZ3/Mods",
                    "Clima vivo: el cielo del escenario se oscurece poco a poco durante el combate");

REXCVAR_DEFINE_INT32(dbz3_clima_tiempo, 0, "DBZ3/Mods",
                     "Clima vivo, tiempo: 0 despejado, 1 lluvia, 2 nieve, 3 niebla, 4 tormenta, 5 al azar segun el escenario");
REXCVAR_DEFINE_INT32(dbz3_clima_hora, 0, "DBZ3/Mods",
                     "Clima vivo, hora: 0 del dia a la noche, 1 atardecer, 2 noche, 3 ciclo continuo, 4 siempre de dia");
REXCVAR_DEFINE_INT32(dbz3_clima_duracion, 60, "DBZ3/Mods",
                     "Clima vivo: segundos que tarda en hacerse de noche (un tercio de dia y el resto de cambio)")
    .range(20, 600);

namespace dbz3::clima {
namespace {

constexpr dbz3::GA kRecs = 0x82323760;
constexpr dbz3::GA kFogOn = 0x8238941C, kFogColor = 0x82389424;
// Oscuridad final (el modo hiper llega a 0,75). Apaga cielo Y suelo a la vez: el usuario (12/11) quiere el suelo casi
// igual y el cambio en el cielo, asi que se queda en un toque leve.
constexpr float kOscuro = 0.15f;

using Reloj = std::chrono::steady_clock;
bool g_regla = false;                      // regla de reto (Activar)
// Solo el hilo del juego. El pedido de AR vale para una sola carga de escenario.
bool g_noche_ar_pedida = false, g_noche_ar = false;
uint32_t g_estado_noche_ar = 0;
uint32_t g_frames = 0;                      // fotogramas de pelea (estado 4) en este escenario: cine y gigantes
double g_t = 0;                             // segundos de pelea de verdad (no dependen de los FPS): la hora
int g_azar = -1;                            // tiempo que ha tocado con «al azar» (-1: sin echar)
std::atomic<int> g_cae{0};                  // Precipitacion()
std::atomic<int64_t> g_visto_ms{0};         // ultimo fotograma de escenario con clima
bool g_puesta_niebla = false;   // la ultima niebla activa es nuestra
bool g_planeta = false;   // hay planeta visto desde el espacio (final de la Genki Dama) en este fotograma
float g_puesto_osc = 0, g_puesto_fund = 0;  // lo ultimo escrito en mgr+35180/35184 (para poder bajarlo)
float g_astro = 0;                          // azimut de la luna y del sol: delante de la camara al empezar

// Cielo de cada escenario nativo: hasta donde llega la hora (0 nunca: interiores, otros mundos y Namek, que tiene tres
// soles; 1 solo atardecer: el Torneo de Celula se juega de dia; 2 hasta la noche) y el sorteo de «al azar».
struct Sitio {
  uint8_t hora;
  bool interior;
  int8_t azar[4];
};
constexpr Sitio kSitios[17] = {
    {2, false, {0, 0, 1, 3}},   // 0 BUDO
    {0, true, {0, 0, 0, 0}},    // 1 MIND & TIME
    {2, false, {0, 0, 1, 4}},   // 2 ISLAND
    {2, false, {0, 1, 3, 4}},   // 3 TOWN
    {2, false, {0, 2, 3, 1}},   // 4 ROCK
    {2, false, {0, 0, 1, 4}},   // 5 PLANE
    {2, false, {0, 1, 2, 3}},   // 6 GOKU
    {0, false, {0, 0, 1, 4}},   // 7 NAMEC
    {1, false, {0, 0, 0, 3}},   // 8 CELL
    {0, false, {0, 0, 0, 0}},   // 9 KAIOU
    {0, true, {0, 0, 0, 0}},    // 10 BUU BODY
    {2, false, {0, 1, 4, 3}},   // 11 ISLAND B
    {2, false, {0, 1, 3, 4}},   // 12 TOWN B
    {2, false, {0, 0, 1, 4}},   // 13 EARTH
    {0, false, {0, 1, 4, 3}},   // 14 NAMEC B
    {0, false, {0, 0, 0, 0}},   // 15 KAIOU B
    {0, true, {0, 0, 0, 0}},    // 16 R&R BASE
};
Sitio SitioDe(uint8_t* base) {
  const uint32_t r = REX_LOAD_U32(dbz3::GA(0x823A3D80));
  if (!dbz3::escenarios::AltaActiva()) return r < 17 ? kSitios[r] : Sitio{0, true, {0, 0, 0, 0}};
  // las altas van sobre el registro 16 con su nombre
  const std::string n = reinterpret_cast<const char*>(base + kRecs + r * 92);
  auto es = [&n](const char* t) { return n.find(t) != std::string::npos; };
  if (es("BASE RED")) return {0, true, {0, 0, 0, 0}};
  if (es("NAMEK")) return kSitios[7];
  if (es("RING DE CELL") || es("PARAMO")) return kSitios[8];
  if (es("NEVADA") || es("TEMPLO")) return {2, false, {0, 0, 2, 2}};
  return {2, false, {0, 0, 1, 4}};
}

struct Rgb { float r, g, b; };
Rgb Mezcla(const Rgb& a, const Rgb& b, float k) { return {a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k}; }
float Liso(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

// Cuanto hay de atardecer y de noche a los `t` segundos. Dia un tercio de `dur`, cambio el resto; en ciclo, noche otro
// tercio y vuelta por el amanecer.
void Hora(double t, float dur, int modo, float& tarde, float& noche) {
  float k = 0;
  if (modo == 1) { tarde = 1, noche = 0; return; }
  if (modo == 2) { tarde = 1, noche = 1; return; }
  if (modo != 4) {
    const float quieto = dur / 3.0f, cambio = dur - quieto;
    if (modo == 3) {
      const float f = float(std::fmod(t, 2.0 * dur));
      k = f < dur ? (f - quieto) / cambio : 1.0f - (f - dur - quieto) / cambio;
    } else {
      k = (float(t) - quieto) / cambio;
    }
    k = std::clamp(k, 0.0f, 1.0f);
  }
  tarde = Liso(k / 0.45f), noche = Liso((k - 0.35f) / 0.65f);
}

// Relampago: 0..1, cada 4-9 s, con dos destellos y caida suave. Es brillo del cielo, no un fogonazo de pantalla.
struct Rayo { double sig = 3, ini = -10; float azimut = 0, forma = 0; };
Rayo g_rayo;
uint32_t g_sem = 0x2545F491u;
float Rnd() { g_sem ^= g_sem << 13; g_sem ^= g_sem >> 17; g_sem ^= g_sem << 5; return float(g_sem & 0xFFFFFF) / 16777216.0f; }
float Relampago(double t, float delante) {
  Rayo& r = g_rayo;
  if (t >= r.sig) r = {t + 4.0 + 5.0 * Rnd(), t, delante + (Rnd() - 0.5f) * 1.2f, Rnd() * 100.0f};
  const float d = float(t - r.ini);
  return d < 0 || d > 2 ? 0.0f : std::min(1.0f, std::exp(-d * 7.0f) + (d > 0.16f ? 0.7f * std::exp(-(d - 0.16f) * 6.0f) : 0.0f));
}

// El cielo que pinta rexgpu-xenos (dbz3_night.hlsl, mismas 32 constantes y mismo orden).
struct Cielo {
  uint32_t tam[2] = {};
  float fuerza = 0, cerca = 700, lejos = 2600, estrellas = 0, luna = 0, tiempo = 0;
  Rgb alto{}; float tan_fov = 0.41f;
  Rgb bajo{}; float nubes = 0;
  float der[3] = {}; float rayo = 0;
  float arr[3] = {}; float sol = 0;
  float fte[3] = {}; float rayo_az = 0;
  float astro[3] = {}; float forma = 0;
};
static_assert(sizeof(Cielo) == 32 * 4);
void Mandar(const Cielo& c) {
#ifdef _WIN32
  using Fn = void (*)(const float*, uint32_t);
  static const Fn fn = [] {
    HMODULE m = GetModuleHandleW(L"rexgpu-xenos.dll");
    return m ? reinterpret_cast<Fn>(GetProcAddress(m, "dbz3_clima_cielo")) : nullptr;
  }();
  if (fn) fn(reinterpret_cast<const float*>(&c), 32);
#endif
}

float F(uint8_t* base, uint32_t a) {
  uint32_t u = REX_LOAD_U32(a);
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}
void PonF(uint8_t* base, uint32_t a, float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  REX_STORE_U32(a, u);
}

bool Pruebas() {
  static const bool on = std::getenv("DBZ3_CLIMA") != nullptr;
  return on;
}

// SONDA (DBZ3_SONDA_CLIMA=1): niebla y luz de cada registro (variante 0 y 1), para elegir el clima por escenario.
void Sonda(uint8_t* base) {
  for (uint32_t r = 0; r < 17; ++r) {
    std::string t;
    for (uint32_t v = 0; v < 2; ++v) {
      const uint32_t grp = kRecs + r * 92 + 0x1C + v * 32, ni = REX_LOAD_U32(grp + 4);
      const uint32_t n = dbz3::GA(0x823232A0) + (ni < 64 ? ni : 0) * 20;
      char b[160];
      std::snprintf(b, sizeof(b), " | v%u luz %u niebla %u: %08X %.0f..%.0f", v, REX_LOAD_U32(grp), ni, REX_LOAD_U32(n),
                    F(base, n + 12), F(base, n + 16));
      t += b;
    }
    REXLOG_INFO("dbz3 sonda clima: registro {:2} '{}'{}", r, reinterpret_cast<const char*>(base + kRecs + r * 92), t);
  }
}

}  // namespace

bool Activo() {
  return (g_regla || Pruebas() || REXCVAR_GET(dbz3_clima)) &&
         !dbz3::net::Session::Get().active();
}
void Activar(bool on) { g_regla = on; }

void PrepararNocheAR(bool activa) {
  g_noche_ar_pedida = activa;
  g_noche_ar = false;
  g_estado_noche_ar = 0;
}
int Precipitacion() {
  // fuera del escenario (menus, otra pantalla) el gancho deja de correr: no llueve
  const int64_t ahora = std::chrono::duration_cast<std::chrono::milliseconds>(Reloj::now().time_since_epoch()).count();
  return ahora - g_visto_ms.load() < 250 ? g_cae.load() : 0;
}

void EscenarioPedido(bool misma_pelea) {
  dbz3::cine::NuevoCombate();
  g_frames = 0;
  if (misma_pelea) return;
  g_noche_ar = std::exchange(g_noche_ar_pedida, false);
  g_estado_noche_ar = 0;
  g_t = 0;
  g_azar = -1;
  g_rayo = {};
  g_sem ^= uint32_t(Reloj::now().time_since_epoch().count()) | 1u;
  if (!g_sem) g_sem = 1;
}

}  // namespace dbz3::clima

// El planeta desde el espacio: sub_820BFA20 lo crea y sub_820BEAD0 (solo suya) lo dibuja en cada fotograma mientras vive.
DBZ3_HOOK_EU(sub_820BFA20) { orig(ctx, base); dbz3::clima::g_planeta = true; }
DBZ3_HOOK(sub_820BEAD0, dbz3eu_sub_820BEAB0) { orig(ctx, base); dbz3::clima::g_planeta = true; }

// Fotograma del escenario (borrado + niebla): aqui empieza el dibujo, con la logica del fotograma ya hecha.
DBZ3_HOOK_EU(sub_820C2058) {
  // el registro anfitrion de las altas trae apagado el bit de niebla (G+76 & 0x20)
  const uint32_t banderas = dbz3::GA(0x823A3D80) + 76, antes = REX_LOAD_U32(banderas);
  const bool niebla = dbz3::escenarios::NieblaPropia();
  if (niebla) REX_STORE_U32(banderas, antes | 0x20);
  orig(ctx, base);
  if (niebla) REX_STORE_U32(banderas, antes);
  using namespace dbz3::clima;
  const uint32_t mgr = REX_LOAD_U32(dbz3::GA(0x823D6CF4));
  const uint32_t st = mgr ? REX_LOAD_U32(mgr + 35128) : 0;
  if (st == 4) ++g_frames;
  dbz3::cine::Fotograma(base, st, st == 4 ? g_frames : 0);
  dbz3::gigantes::Fotograma(base, st == 4 ? g_frames : 0);
  dbz3::iwmini::Fotograma(base, st);   // minijuegos de IW (frente P4): modo libre con camara detras
  dbz3::cinematica::Fotograma(base, st);   // escenas 3D (frente R3)
  dbz3::escenarios::AplicarCamaraEscena(base);   // ZB: camara de la escena del cambio de zona de B2
  static Reloj::time_point antes_t = Reloj::now();
  const Reloj::time_point ahora_t = Reloj::now();
  const float dt = std::min(0.25f, std::chrono::duration<float>(ahora_t - antes_t).count());
  antes_t = ahora_t;
  // el juego sube y baja esos dos valores en el modo hiper: el mayor de los dos, y si lo ultimo es nuestro se puede bajar
  auto oscurecer = [&](uint32_t donde, float& puesto, float v) {
    const float hay = F(base, donde);
    if (hay < v || (puesto > 0 && hay == puesto)) PonF(base, donde, v), puesto = v;
    else puesto = 0;
  };
  const bool pelea = st == 3 || st == 4 || st == 5 || st == 8;   // presentacion, pelea y final del asalto
  if (!mgr) return;
  // Un reinicio en la misma escena puede volver a la presentacion sin recargar el escenario.
  if (g_noche_ar && g_estado_noche_ar >= 4 && st > 0 && st < 4)
    g_noche_ar = false;
  const bool noche_ar = g_noche_ar && st >= 3 && st <= 8 && REX_LOAD_U8(dbz3::GA(0x824BA110)) == 25 &&
                        !dbz3::net::Session::Get().active();
  // La escena ha quitado el escenario (G+76 bit 0) o ensena el planeta desde el espacio: ni cielo, ni niebla, ni lluvia
  const bool sin_escenario = std::exchange(g_planeta, false) || (antes & 1) == 0;
  if (sin_escenario || (!noche_ar && (!Activo() || !pelea))) {
    if (sin_escenario) Mandar({});   // el plugin guarda el ultimo cielo 250 ms
    if (g_puesta_niebla && !(antes & 0x20)) {   // sin niebla propia el juego no la apaga
      PPCContext c = ctx;
      c.r3.u64 = 0;
      DBZ3_CALL_EU(sub_82085650)(c, base);
    }
    g_puesta_niebla = false;
    g_cae = 0;
    if (g_puesto_osc > 0) oscurecer(mgr + 35180, g_puesto_osc, 0);
    if (g_puesto_fund > 0) oscurecer(mgr + 35184, g_puesto_fund, 0);
    return;
  }
  static const bool sonda = std::getenv("DBZ3_SONDA_CLIMA") != nullptr;
  if (sonda && g_frames == 1) {
    static bool hecha = false;
    if (!hecha) Sonda(base);
    hecha = true;
  }
  // pruebas: DBZ3_CLIMA=rapido (noche en 11 s), DBZ3_CLIMA_TIEMPO y DBZ3_CLIMA_HORA
  static const bool rapido = [] { const char* e = std::getenv("DBZ3_CLIMA"); return e && std::strcmp(e, "rapido") == 0; }();
  static const int p_tiempo = [] { const char* e = std::getenv("DBZ3_CLIMA_TIEMPO"); return e ? std::atoi(e) : -1; }();
  static const int p_hora = [] { const char* e = std::getenv("DBZ3_CLIMA_HORA"); return e ? std::atoi(e) : -1; }();

  // camara (vista en mgr+0x60, por filas del mundo: derecha, arriba y atras)
  float ejes[3][3];
  for (uint32_t e = 0; e < 3; ++e)
    for (uint32_t i = 0; i < 3; ++i) ejes[e][i] = F(base, mgr + 0x60 + 4 * (e + 4 * i));
  const float delante = std::atan2(-ejes[2][2], -ejes[2][0]);
  if (st == 4 && g_t == 0) g_astro = delante + 0.22f;
  if (st == 4) g_t += dt;
  static double siempre = 0;   // nubes, parpadeo y rayos: tambien en la presentacion
  siempre += dt;

  const Sitio sitio = SitioDe(base);
  int tiempo = p_tiempo >= 0 ? p_tiempo : REXCVAR_GET(dbz3_clima_tiempo);
  if (tiempo == 5) {
    if (g_azar < 0) g_azar = sitio.azar[int(Rnd() * 4) & 3];
    tiempo = g_azar;
  }
  if (g_regla && !noche_ar && p_tiempo < 0) tiempo = 4;   // la regla del reto se anuncia como «Tormenta»
  if (sitio.interior || tiempo < 0 || tiempo > 4) tiempo = 0;
  g_cae = tiempo == 3 ? 0 : tiempo;
  g_visto_ms = std::chrono::duration_cast<std::chrono::milliseconds>(ahora_t.time_since_epoch()).count();

  int hora = p_hora >= 0 ? p_hora : REXCVAR_GET(dbz3_clima_hora);
  if (g_regla && hora == 4) hora = 0;   // el reto pide que oscurezca
  if (noche_ar) hora = 2;
  float tarde = 0, noche = 0;
  if (!sitio.interior && (sitio.hora || noche_ar)) {
    Hora(g_t, rapido ? 11.0f : float(REXCVAR_GET(dbz3_clima_duracion)), hora, tarde, noche);
    if (sitio.hora == 1 && !noche_ar) noche = 0;
  }
  if (noche_ar && st != g_estado_noche_ar) {
    g_estado_noche_ar = st;
    if (sonda) REXLOG_INFO("dbz3 sonda clima: AR estado {}, noche {:.2f}", st, noche);
  }
  constexpr float kNublado[5] = {0, 0.80f, 0.72f, 0.78f, 0.95f};
  const float nublado = kNublado[tiempo];

  // el cielo por capas: atardecer, noche y, encima, las nubes (grises de dia, casi negras de noche)
  Cielo cielo;
  float a = 0;
  Rgb alto{}, bajo{};
  auto capa = [&](float k, const Rgb& ar, const Rgb& ab) {   // «encima», con el color ya multiplicado
    alto = Mezcla(alto, ar, k), bajo = Mezcla(bajo, ab, k), a += (1.0f - a) * k;
  };
  capa(0.85f * tarde * (1.0f - noche), {0.27f, 0.22f, 0.46f}, {0.93f, 0.52f, 0.27f});
  capa(0.95f * noche, {0.018f, 0.030f, 0.105f}, {0.085f, 0.125f, 0.285f});
  const bool tormenta = tiempo == 4;
  const Rgb gris_a = tormenta ? Rgb{0.20f, 0.22f, 0.28f} : Rgb{0.40f, 0.44f, 0.51f};
  const Rgb gris_b = tormenta ? Rgb{0.40f, 0.43f, 0.49f} : Rgb{0.63f, 0.67f, 0.72f};
  Rgb nube_a = Mezcla(gris_a, {0.24f, 0.18f, 0.24f}, 0.55f * tarde), nube_b = Mezcla(gris_b, {0.62f, 0.42f, 0.36f}, 0.55f * tarde);
  nube_a = Mezcla(nube_a, {0.035f, 0.042f, 0.075f}, noche), nube_b = Mezcla(nube_b, {0.095f, 0.115f, 0.175f}, noche);
  capa(nublado, nube_a, nube_b);
  if (a > 0) {
    cielo.fuerza = a;
    cielo.alto = {alto.r / a, alto.g / a, alto.b / a};
    cielo.bajo = {bajo.r / a, bajo.g / a, bajo.b / a};
    const float claro = 1.0f - std::min(1.0f, nublado * 1.25f);   // con nubes no se ven ni estrellas ni luna ni sol
    cielo.estrellas = Liso((noche - 0.45f) / 0.55f) * claro;
    cielo.luna = Liso((noche - 0.30f) / 0.60f) * claro;
    cielo.sol = tarde * (1.0f - noche) * claro;
    cielo.nubes = tiempo ? (tiempo == 3 ? 0.35f : 1.0f) : 0.45f * tarde * (1.0f - noche);
    cielo.tiempo = float(std::fmod(siempre, 3600.0));
    if (tormenta) cielo.rayo = Relampago(siempre, delante) * 0.9f, cielo.rayo_az = g_rayo.azimut, cielo.forma = g_rayo.forma;
    const float fov = F(base, mgr + 0x1C4);
    if (fov > 0.1f && fov < 3.0f) cielo.tan_fov = std::tan(fov * 0.5f);
    for (int i = 0; i < 3; ++i) cielo.der[i] = ejes[0][i], cielo.arr[i] = ejes[1][i], cielo.fte[i] = -ejes[2][i];
    constexpr float kAltura = 0.20f;   // radianes sobre el horizonte: por debajo de las barras de vida
    cielo.astro[0] = std::cos(kAltura) * std::cos(g_astro), cielo.astro[1] = std::sin(kAltura), cielo.astro[2] = std::cos(kAltura) * std::sin(g_astro);
    if (sonda && REX_LOAD_U32(mgr + 0x1DC) != 0 && g_frames % 5 == 0) REXLOG_INFO("dbz3 sonda clima: escena de caida");
    Mandar(cielo);
  }

  // el oscurecimiento del propio juego: apenas un toque, tambien en el suelo
  const float osc = std::max(kOscuro * (0.25f * tarde + 0.75f * noche), tormenta ? 0.09f : 0.05f * nublado);
  oscurecer(mgr + 35180, g_puesto_osc, osc);
  oscurecer(mgr + 35184, g_puesto_fund, osc > 0 ? 1.0f : 0.0f);
  if (a <= 0) {
    if (sonda && g_frames % 120 == 0) REXLOG_INFO("dbz3 sonda clima: {:.0f} s: tiempo {}, tarde {:.2f}, noche {:.2f}, de dia", g_t, tiempo, tarde, noche);
    return;
  }

  // niebla del juego (recien puesta): el color del horizonte, y solo un poco mas cerca. El color va 0x00BBGGRR (el lector,
  // sub_82085670, saca R del byte bajo). Los luchadores estan a menos de 300 y no se deben tenir; en los escenarios sin
  // niebla propia hay que darle un principio lejano: con 0..300 el suelo se volvia un muro oscuro.
  const uint32_t col = REX_LOAD_U32(kFogColor);
  float ini = F(base, dbz3::GA(0x823106B4)), fin = F(base, dbz3::GA(0x823106B8));
  const bool propia = REX_LOAD_U32(kFogOn) != 0 && fin > ini + 1.0f;
  const float fuerte = std::clamp(std::max(0.55f * tarde, nublado), 0.0f, 1.0f);
  const float ini0 = ini, fin0 = fin;
  if (!propia) ini = 700, fin = 12000;
  const bool cerrada = tiempo == 3;
  const float obj_ini = cerrada ? 330.0f : 600.0f, obj_fin = cerrada ? 1500.0f : 4200.0f;
  if (ini > obj_ini) ini += (obj_ini - ini) * fuerte;
  if (fin > obj_fin) fin += (obj_fin - fin) * fuerte;
  fin = std::max(fin, ini + 300.0f);
  const float tinte = propia ? a : 1.0f;
  const float hor[3] = {cielo.bajo.r * 255, cielo.bajo.g * 255, cielo.bajo.b * 255};
  uint32_t nuevo = col & 0xFF000000u;
  for (int i = 0; i < 3; ++i) {
    float v = float((col >> (8 * i)) & 0xFF);
    v += (hor[i] - v) * tinte;
    nuevo |= uint32_t(std::clamp(v, 0.0f, 255.0f) + 0.5f) << (8 * i);
  }
  PPCContext c = ctx;
  c.r3.u64 = 1;
  DBZ3_CALL_EU(sub_82085650)(c, base);
  c = ctx;
  c.r3.u64 = nuevo;
  DBZ3_CALL_EU(sub_82085670)(c, base);
  c = ctx;
  c.f1.f64 = ini;
  c.f2.f64 = fin;
  DBZ3_CALL_EU(sub_82085688)(c, base);
  g_puesta_niebla = true;
  if (sonda && g_frames % 120 == 0)
    REXLOG_INFO("dbz3 sonda clima: {:.0f} s: tiempo {}, tarde {:.2f}, noche {:.2f}, oscuro {:.2f}, cielo {:.2f}, niebla {:08X} -> "
                "{:08X}, {:.0f}..{:.0f} -> {:.0f}..{:.0f}", g_t, tiempo, tarde, noche, osc, a, col, nuevo, ini0, fin0, ini, fin);
}
