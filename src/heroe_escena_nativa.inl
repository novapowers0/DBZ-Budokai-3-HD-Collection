// Escenas 3D de la narración del Héroe dibujadas por el juego: escenario y hasta cuatro «Character», como en un combate.
// Se incluye en campaigns.cpp tras heroe_vuelo_nativo.inl y usa sus Pedir/ConMatriz/Leido. Todo corre en el hilo del juego.
// Qué escena toca lo publica heroe_escena3d (hilo de dibujo); el estado se devuelve con NativaEstado.
// ponytail: sólo consola US (casi todas las funciones del escenario no tienen aún pareja EU); en EU sigue el dibujante propio.
REX_EXTERN(sub_82133B88); REX_EXTERN(sub_82133D00); REX_EXTERN(sub_82134120); REX_EXTERN(sub_82134188);
REX_EXTERN(sub_82083968); REX_EXTERN(sub_82083D08); REX_EXTERN(sub_82089C10); REX_EXTERN(sub_820800A8);
REX_EXTERN(sub_8208D2C8); REX_EXTERN(sub_8208CE58); REX_EXTERN(sub_820B0EE8); REX_EXTERN(sub_8208DE08); REX_EXTERN(sub_8208C5B0);
REX_EXTERN(sub_820B0C50); REX_EXTERN(sub_820B0CF8); REX_EXTERN(sub_82156E88);
REX_EXTERN(sub_82084DA8); REX_EXTERN(sub_82086D18); REX_EXTERN(sub_82087500); REX_EXTERN(sub_82087928);
REX_EXTERN(sub_820854B0); REX_EXTERN(sub_82085FC8); REX_EXTERN(sub_82085B38); REX_EXTERN(sub_820860E8);
REX_EXTERN(sub_82085650); REX_EXTERN(sub_82085670); REX_EXTERN(sub_820856B8); REX_EXTERN(sub_82085688);
REX_EXTERN(sub_8208A230); REX_EXTERN(sub_8208A0D0); REX_EXTERN(sub_8208A2C0);
REX_EXTERN(__imp__sub_820C26E0); REX_EXTERN(sub_820C3230); REX_EXTERN(sub_820BD3A0); REX_EXTERN(sub_820CCD78);
REX_EXTERN(sub_820C13A8); REX_EXTERN(sub_820BD108); REX_EXTERN(sub_820BD080); REX_EXTERN(sub_820BD190);
REX_EXTERN(sub_820BD220); REX_EXTERN(sub_820BD028); REX_EXTERN(sub_820BDEE0); REX_EXTERN(sub_820C3048);
REX_EXTERN(sub_82139660); REX_EXTERN(sub_821397F8); REX_EXTERN(sub_82139848); REX_EXTERN(sub_82139BD8);   // luz y contorno de cada luchador
REX_EXTERN(sub_820C1D60); REX_EXTERN(sub_82139770); REX_EXTERN(sub_82139088); REX_EXTERN(sub_82138FF0);   // su sombra en el suelo
REX_EXTERN(sub_82139578); REX_EXTERN(sub_82085538); REX_EXTERN(__imp__sub_820A5500); REX_EXTERN(sub_8226CF30); REX_EXTERN(sub_8226D368); REX_EXTERN(sub_820854C0); REX_EXTERN(sub_8208D380);
REX_EXTERN(sub_82089F58); REX_EXTERN(sub_82136F90); REX_EXTERN(sub_820B10C8); REX_EXTERN(sub_82136FD0);   // boca: elegir pose, mezclarla y copiarla al cuerpo

namespace dbz3::roster { int IndiceTrunksAR(); bool ActivarTrunksAR(int traje); void RestaurarTrunksAR(); }   // roster_ext.cpp
namespace dbz3::vuelo_du::nativo::escena {
namespace {
namespace H3 = dbz3::heroe_escena3d;
constexpr uint32_t kG = 0x823A3D80, kTabla = 0x82323760;   // escenario cargado; ficha de cada escenario (92 bytes)
struct Suela { uint32_t hueso; float p[3]; };   // punto de la planta, en el espacio de su hueso
// Conversación: además de la pose quieta, los gestos del banco propio y los del común, y lo que mide su cuerpo en esa pose.
struct Charla {
  uint32_t nodo[2] = {}, banco[2] = {}, acm[2] = {}, csk[2] = {}, clip = 0, cintura = 255, canal = 0;   // canal: donde se calcula el gesto antes de mezclarlo
  int quieta = 0, linea = -1, codigo = -1;
  bool medida = false;
  float cuadros = 0, peso = 0, base = 0, ojos = 0, rumbo = 0, cara[3] = {}, centro[2] = {}, giro = 0, hacia = 0, sitio[3] = {};
  long long gesto = 0, antes = 0;
};
struct Actor { uint32_t ch = 0, nodo = 0, banco = 0, modelo = 0, acm = 0, amb = 0; float dura = 0, sube = 0, anda[2] = {}, paso[2] = {}, cara[2] = {}, pies[2] = {}; int medido = -1; uint32_t cabeza = 255; std::vector<Suela> suela; Charla c; };   // paso: lo que avanza su clip en una vuelta; anda: lo que se le quita ahora; cara y pies: dónde están al empezar el clip
std::shared_ptr<const H3::NatEscena> g_esc;
std::vector<Actor> g_act;
enum { kVacia, kLee, kLista, kFallo } g_fase = kVacia;
bool g_suelo_pedido = false, g_suelo = false;
int g_indice = -1, g_esperas = 0;
long long g_desde = 0, g_visto = 0, g_primera = 0, g_pedida = 0;
int g_hecha = 0;   // la última escena soltada
std::atomic<bool> g_fija{false};   // ha salido la imagen de siempre: se queda hasta el final, sin cambiar de dibujo a media frase
// Al cargar una textura el juego crea también sus versiones reducidas, pero al pintar pide siempre la grande («sin mipmaps»). De
// lejos, las venas de Ginyu o las costuras de Recoome (1 o 2 puntos de la textura) caen entre píxeles y salen a trozos.
// Mientras se pintan las figuras de la escena se usan las reducidas; el combate y los menús no cambian.
bool g_reducidas = false;
uint32_t g_palabras = 0, g_tocadas = 0;   // dónde guarda el juego el filtro de cada textura y cuáles se han cambiado
uint32_t g_efectos[5] = {};   // los cinco efectos de pantalla que había puestos (los del mapa): el escenario pone los suyos y al irse vacía los cinco
uint32_t Efectos(uint8_t* base) { return REX_LOAD_U32(0x82386260u) + 156; }
// Figura de un menú (creador del Héroe): la pide el dibujo de la interfaz en cada fotograma y se pinta detrás de ella.
using Bin = std::shared_ptr<const std::vector<uint8_t>>;   // #AMB de combate ya montado con sus piezas y colores
struct Menu { std::shared_ptr<const H3::NatEscena> e; Bin amb; float dx = 0, dy = 0; bool cabeza = false; };
std::mutex g_menu_mu;
Menu g_menu;   // con g_menu_mu
std::atomic<long long> g_menu_pedida{-100000}, g_menu_pintada{-100000}, g_menu_vivo{-100000};
std::atomic<int> g_menu_version{0};   // la última pintada
Bin g_amb, g_amb_malo;   // el que lleva puesto la figura; el que no se pudo cargar
float g_corre[2] = {};   // centro de la figura respecto al de la imagen, de -1 a 1
struct Relevo { Actor a; Bin amb; int banco = 0, vieja = 0; long long desde = 0; } g_rel;   // el modelo nuevo, y luego el viejo hasta que la GPU lo suelte
uint32_t g_clave = 0;
bool g_cabeza = false;   // primer plano de un menú: la figura gira sobre su cabeza; si no, sobre sus pies
int g_banco = 0;   // archivo de clips puesto
int g_cuadros = 0;   // pintados con esta escena: su ritmo va al registro al soltarla

void PonReal(uint8_t* base, uint32_t dir, float v) { uint32_t b; std::memcpy(&b, &v, 4); REX_STORE_U32(dir, b); }

void SoltarActor(PPCContext& ctx, uint8_t* base, Actor& a) {
  if (a.ch) nativo::Pedir(ctx, base, sub_82133D00, a.ch);
  if (a.nodo) nativo::Pedir(ctx, base, sub_82083D08, a.nodo);
  if (a.banco) nativo::Pedir(ctx, base, sub_82089C10, a.banco);
  if (a.amb) nativo::Pedir(ctx, base, sub_82089C10, a.amb);
  for (const uint32_t n : a.c.nodo) if (n) nativo::Pedir(ctx, base, sub_82083D08, n);
  for (const uint32_t b : a.c.banco) if (b) nativo::Pedir(ctx, base, sub_82089C10, b);
  if (a.c.canal) nativo::Pedir(ctx, base, sub_82089C10, a.c.canal);
  a = {};
}
void SoltarTodo(PPCContext& ctx, uint8_t* base) {
  if (g_fase == kVacia) return;
  g_fija = false;
  for (auto& a : g_act) SoltarActor(ctx, base, a);
  SoltarActor(ctx, base, g_rel.a);
  g_rel = {}, g_amb = {}, g_clave = 0, g_corre[0] = g_corre[1] = 0;
  if (g_suelo) {
    nativo::Pedir(ctx, base, sub_820BD028, 0);
    nativo::Pedir(ctx, base, sub_820BDEE0, 0);
    nativo::Pedir(ctx, base, sub_820C3048, 0);
    for (uint32_t i = 0; i < 5; ++i) REX_STORE_U32(Efectos(base) + 4 * i, g_efectos[i]);
  } else if (g_suelo_pedido && REX_LOAD_U32(kG + 20)) {
    nativo::Pedir(ctx, base, sub_82083D08, REX_LOAD_U32(kG + 20));
    REX_STORE_U32(kG + 20, 0);
    REX_STORE_U32(kG + 24, 0);
  }
  g_hecha = g_esc->version;
  g_act.clear(), g_esc.reset(), g_fase = kVacia, g_suelo = g_suelo_pedido = false;
  REXLOG_INFO("dbz3 escena nativa: soltada, {} MB en uso; {} cuadros a {:.1f} por segundo, {} ms sin pintarse", REX_LOAD_U32(0x8238A6F8u) >> 20, g_cuadros,
              1000.0 * (g_cuadros - 1) / std::max(1LL, g_visto - g_primera), MsNarr() - g_visto);
  g_cuadros = 0;
}
void Fallo(PPCContext& ctx, uint8_t* base, const char* motivo) {
  REXLOG_WARN("dbz3 escena nativa: {} no se puede: {}; sigue el dibujante propio", g_esc->clave, motivo);
  H3::NativaEstado(g_esc->version, -1);
  const auto e = g_esc;
  SoltarTodo(ctx, base);
  g_esc = e, g_fase = kFallo, g_desde = std::max(MsNarr(), g_pedida + 2500);   // hasta que pinte el propio, en negro; si a los 2,5 s de pedirla no ha podido, la imagen de siempre
}

// Pose del menú de selección (archivo 3881) de cada luchador del juego, la más tranquila que tiene; -1: no sale en él. Lista: archivo 3882.
constexpr int8_t kQuieta[44] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 5, 14, 15, 16, 17, 18, 19, 5, 21, -1, -1, -1, -1, -1, 22, 23, 24, 25, -1, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37};
// Pide el modelo y sus clips; el motivo, si no puede. Con `amb` el cuerpo no se lee del disco: es el que trae la interfaz.
const char* CargarActor(PPCContext& ctx, uint8_t* base, Actor& a, const H3::NatFig& f, uint32_t clave, const Bin& amb) {
  const uint32_t id = f.heroe ? nativo::Pedir(ctx, base, sub_82156E88, REX_LOAD_U8(0x824A58A0u)) : uint32_t(dbz3::roster::IsLogicalRosterId(f.id) ? dbz3::roster::BindLogicalForLaunch(f.id, f.charla.si && &f != &g_esc->fig[0] ? g_esc->fig[0].id : -1) : f.id);   // los de mod piden plaza, como en un combate
  if (int32_t(id) < 0) return "sin plaza para el personaje de mod";
  const bool privado = id == 8 && f.traje > 2 && f.traje == dbz3::roster::IndiceTrunksAR() && dbz3::roster::ActivarTrunksAR(f.traje);   // el Trunks de Another Road sólo está en la tabla mientras se pide
  const uint32_t traje = privado || uint32_t(f.traje) < REX_LOAD_U8(0x8234ABB8u + id * 96 + 4) ? uint32_t(f.traje) : 0;   // fuera de su lista el juego leería basura
  // De la forma salen también la rampa de luz (sub_821399C0) y la tela; una sin modelo en la tabla se queda en la base.
  const uint32_t forma = uint32_t(f.forma) < 8 && REX_LOAD_U8(0x8234ABB8u + id * 96 + 8 * uint32_t(f.forma) + 18) != 0xFF ? uint32_t(f.forma) : 0;
  a.ch = nativo::Pedir(ctx, base, sub_82133B88, id, forma, traje, clave, 1);
  if (privado) dbz3::roster::RestaurarTrunksAR();
  if (!a.ch || !REX_LOAD_U32(a.ch)) return "sin modelo";
  if (amb) {   // lo que hace sub_821349F0 con lo leído, sobre una copia propia
    const uint32_t m = REX_LOAD_U32(a.ch), nodo = REX_LOAD_U32(m + 108);
    if (nodo) nativo::Pedir(ctx, base, sub_82083D08, nodo, 0);
    if (REX_LOAD_U32(a.ch + 32) == REX_LOAD_U32(m + 112)) REX_STORE_U32(a.ch + 32, 0);
    REX_STORE_U32(m + 108, 0), REX_STORE_U32(m + 112, 0);
    a.amb = nativo::Pedir(ctx, base, sub_82089F58, uint32_t(amb->size()), 1, uint32_t(ctx.r1.u32), 0);   // r5 = nombre del bloque (copia 15 letras): vale cualquier memoria leíble
    if (!a.amb) return "sin memoria para el modelo";
    std::memcpy(base + a.amb, amb->data(), amb->size());
    nativo::Pedir(ctx, base, sub_820800A8, a.amb);
    for (const uint32_t i : {0u, 1u}) {
      const uint32_t parte = nativo::Pedir(ctx, base, sub_820B0CF8, a.amb, i);
      if (!parte) return "modelo incompleto";
      nativo::Pedir(ctx, base, sub_820800A8, parte);
      REX_STORE_U32(m + (i ? 92 : 104), parte);
    }
  }
  // El banco propio, el de la base: los de cada forma sólo traen los clips que cambian, sin la guardia.
  const auto leer = [&](uint32_t& nodo, uint32_t archivo) { nodo = nativo::Pedir(ctx, base, sub_82083968, archivo, 0, 0); if (nodo == 0xFFFFFFFFu) nodo = 0; return nodo != 0; };
  uint32_t banco = f.banco < 0 ? REX_LOAD_U32(0x82329CF0u + (f.banco < -1 ? uint32_t(-2 - f.banco) : id) * 372) : uint32_t(f.banco);
  if (f.retrato) a.c.quieta = f.anim;  // el banco neutro no necesita los canales de gesto
  else if (f.charla.si) {
    banco = REX_LOAD_U32(0x82329CF0u + id * 372);
    if (!leer(a.c.nodo[0], banco) || !leer(a.c.nodo[1], 165)) return "cola de lecturas llena";
    const int de = id < 44 ? int(id) : dbz3::roster::DonorOf(id), quieta = de >= 0 && de < 44 ? kQuieta[de] : -1;   // los de mod, la del luchador en que se basan
    banco = quieta < 0 ? 165 : 3881, a.c.quieta = std::max(quieta, 0);
  }
  if (!leer(a.nodo, banco)) return "cola de lecturas llena";
  return nullptr;
}
bool ActorLeido(uint8_t* base, const Actor& a) {
  for (const uint32_t n : a.c.nodo) if (n && !nativo::Leido(base, n)) return false;
  return nativo::Leido(base, a.nodo) && nativo::PersonajeLeido(base, a.ch);
}

void Cargar(PPCContext& ctx, uint8_t* base) {
  const uint32_t uso = REX_LOAD_U32(0x8238A6F8u), monton = REX_LOAD_U32(0x8238A700u), libres = monton > uso ? monton - uso : 0;
  const int nodos = int(REX_LOAD_U32(0x823863B0u) - REX_LOAD_U32(0x823863BCu));
  const int manejadores = int(REX_LOAD_U32(0x823863C8u) - REX_LOAD_U32(0x823863D4u));
  const uint32_t n = uint32_t(g_esc->fig.size()), lecturas = REX_LOAD_U32(0x8238A4C0u);
  REXLOG_INFO("dbz3 escena nativa: {}: {} figuras, {} MB libres de {}, {} nodos, {} manejadores, {} lecturas, escenario puesto {:08X}",
              g_esc->clave, n, libres >> 20, monton >> 20, nodos, manejadores, lecturas, REX_LOAD_U32(kG + 28));
  g_fase = kLee, g_esperas = 0, g_pedida = MsNarr();
  static constexpr uint32_t kClaves[] = {5, 4, 2, 1};   // clave del cuerpo y capa de luz: 0 y 3 son del avatar
  if (!n || n > std::size(kClaves)) return Fallo(ctx, base, "número de figuras");
  if (libres < (12u << 20) * (n + 1) || nodos < int(16 * n) || manejadores < int(16 * n) || lecturas + 4 * n >= 32) return Fallo(ctx, base, "recursos justos");
  // Escenario: ficha cuyo archivo es el de la escena. Sólo si no hay otro puesto.
  if (g_esc->escenario) {
    g_indice = g_esc->escenario < 0 ? -1 - g_esc->escenario : -1;
    for (int i = 0; i < 64 && g_indice < 0; ++i)
      if (REX_LOAD_U32(kTabla + 92 * uint32_t(i) + 16) == uint32_t(g_esc->escenario)) g_indice = i;
    if (g_indice < 0 || REX_LOAD_U32(kG + 28) || REX_LOAD_U32(kG + 20)) return Fallo(ctx, base, "sin escenario");
    const uint64_t r1 = ctx.r1.u64;
    ctx.r1.u64 = (ctx.r1.u32 - 512u) & ~15u;
    const uint32_t obj = ctx.r1.u32 + 112;
    REX_STORE_U16(obj + 340, uint16_t(g_indice));
    nativo::Pedir(ctx, base, __imp__sub_820C26E0, obj);
    ctx.r1.u64 = r1;
    g_suelo_pedido = true;
    if (REX_LOAD_U32(kG + 20) == 0xFFFFFFFFu) { REX_STORE_U32(kG + 20, 0); return Fallo(ctx, base, "cola de lecturas llena"); }
  }
  g_act.resize(n);
  g_clave = kClaves[0];
  for (uint32_t i = 0; i < n; ++i)
    if (const char* motivo = CargarActor(ctx, base, g_act[i], g_esc->fig[i], kClaves[i], i ? Bin{} : g_amb)) return Fallo(ctx, base, motivo);
}

// Tres puntos por pie (talón, dedos y punta) a la altura de la planta, sacados de la postura de fábrica del modelo.
void Suelas(uint8_t* base, Actor& a) {
  a.suela.clear(), a.cabeza = 255;
  const uint32_t awg = REX_LOAD_U32(a.modelo + 4), n = std::min<uint32_t>(REX_LOAD_U32(awg + 0x10), 255);
  uint32_t ejes = REX_LOAD_U32(awg + 0x14);
  if (ejes < awg) ejes += awg;
  std::vector<Matriz> w(n);
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t e = ejes + 80 * i;
    float q[4], t[3];
    for (uint32_t k = 0; k < 4; ++k) q[k] = nativo::Real(base, e + 4 * k);
    for (uint32_t k = 0; k < 3; ++k) t[k] = nativo::Real(base, e + 16 + 4 * k);
    const float x = q[0], y = q[1], z = q[2], v = q[3];
    const Matriz l{1 - 2 * (y * y + z * z), 2 * (x * y + z * v), 2 * (x * z - y * v), 0, 2 * (x * y - z * v), 1 - 2 * (x * x + z * z), 2 * (y * z + x * v), 0,
                   2 * (x * z + y * v), 2 * (y * z - x * v), 1 - 2 * (x * x + y * y), 0, t[0], t[1], t[2], 1};
    uint32_t padre = REX_LOAD_U32(e + 0x40);
    if (padre && padre < awg) padre += awg;
    const uint32_t j = padre ? (padre - ejes) / 80 : n;
    if (j >= i) { w[i] = l; continue; }
    for (int f = 0; f < 4; ++f)
      for (int c = 0; c < 4; ++c) w[i][4 * f + c] = l[4 * f] * w[j][c] + l[4 * f + 1] * w[j][4 + c] + l[4 * f + 2] * w[j][8 + c] + l[4 * f + 3] * w[j][12 + c];
  }
  uint32_t talon[2] = {n, n}, punta[2] = {n, n};
  for (uint32_t i = 0; i < n; ++i) {
    const std::string_view s(reinterpret_cast<const char*>(base + awg + 0x40 + 32 * i), strnlen(reinterpret_cast<const char*>(base + awg + 0x40 + 32 * i), 32));
    if (s.ends_with("_HEAD")) a.cabeza = i, a.c.cara[0] = w[i][2], a.c.cara[1] = w[i][6], a.c.cara[2] = w[i][10];   // hacia dónde mira, en su propio espacio
    if (s.ends_with("_WAIST")) a.c.cintura = i;
    if (s.ends_with("_RFOOT1")) talon[0] = i;
    if (s.ends_with("_LFOOT1")) talon[1] = i;
    if (s.ends_with("_RFOOT2")) punta[0] = i;
    if (s.ends_with("_LFOOT2")) punta[1] = i;
  }
  for (int l = 0; l < 2; ++l) {
    if (talon[l] >= n || punta[l] >= n) continue;
    const float planta = w[punta[l]][13] - .04f;
    for (const uint32_t h : {talon[l], punta[l]}) {
      const auto& m = w[h];
      const float d = planta - m[13];   // sólo baja: su sitio en el hueso es d por la fila Y de cada eje
      a.suela.push_back({h, {d * m[1], d * m[5], d * m[9]}});
      if (h == punta[l]) a.suela.push_back({h, {d * m[1] + m[2], d * m[5] + m[6], d * m[9] + m[10]}});   // y la punta, una unidad por delante
    }
  }
}

// Los clips de un banco ya leído. #AMB de un luchador: son el archivo 1; en el común, el 165, el 0. `csk`: su lista de acciones, si se pide.
uint32_t Clips(PPCContext& ctx, uint8_t* base, uint32_t banco, uint32_t* csk = nullptr) {
  uint32_t acm = banco;
  if (REX_LOAD_U32(banco) == 0x23414D42u) {
    nativo::Pedir(ctx, base, sub_820B0C50, banco);
    acm = 0;
    for (uint32_t i = 0; i < std::min(REX_LOAD_U32(banco + 0x10), 8u); ++i) {
      const uint32_t p = nativo::Pedir(ctx, base, sub_820B0CF8, banco, i), que = p ? REX_LOAD_U32(p) : 0;
      if (que == 0x2341434Du && !acm) acm = p;
      if (que == 0x2343534Bu && csk && !*csk) *csk = p;
    }
  }
  if (!acm || REX_LOAD_U32(acm) != 0x2341434Du) return 0;
  nativo::Pedir(ctx, base, sub_820800A8, acm);
  return acm;
}
// El bloque de una lectura terminada pasa a ser nuestro.
uint32_t Quedarse(PPCContext& ctx, uint8_t* base, uint32_t& nodo) {
  const uint32_t b = REX_LOAD_U32(nodo + 212);
  REX_STORE_U32(nodo + 212, 0);
  nativo::Pedir(ctx, base, sub_82083D08, nodo);
  nodo = 0;
  return b;
}
// Piezas de utilería que el combate oculta al crear al luchador (sub_820F9F90, generated/dbz3_recomp.13.cpp:7025-7107):
// en Mr. Satán (id 14, modelos 377/378) escribe -1 en *(estados + 8 * (hueso + 1)) para STN_CAMERA (trípode) y XSTN_GAME (consola).
// *(a.modelo + 0) es la tabla de estados de nodo (n en +4, u32 por hueso en +8*(i+1)) y *(a.modelo + 4) el esqueleto (n en +16, nombres 32 B en +28).
// El jetpack blanco (XSTN_BUST1/2) NO se oculta aquí: sub_820F9F90 lo deja visible (0), como en combate y vuelo de B3 HD.
void OcultarUtileria(uint8_t* base, const Actor& a) {
  const uint32_t estados = REX_LOAD_U32(a.modelo + 0), esq = REX_LOAD_U32(a.modelo + 4);
  if (!estados || !esq) return;
  const uint32_t ne = REX_LOAD_U32(estados + 4), n = REX_LOAD_U32(esq + 16), nombres = REX_LOAD_U32(esq + 28);
  if (!nombres || n == 0 || n > 256 || ne < n) return;
  for (uint32_t i = 0; i < n; ++i) {
    const char* p = reinterpret_cast<const char*>(base + nombres + 32u * i);
    const std::string_view s(p, strnlen(p, 32));
    if (s == "STN_CAMERA" || s == "XSTN_GAME") REX_STORE_U32(estados + 8u * (i + 1u), 0xFFFFFFFFu);
  }
}
bool MontarActor(PPCContext& ctx, uint8_t* base, Actor& a, int anim) {
  a.banco = Quedarse(ctx, base, a.nodo);
  if (!a.banco || !(a.acm = Clips(ctx, base, a.banco))) return false;
  nativo::Pedir(ctx, base, sub_82134120, a.ch);
  a.modelo = REX_LOAD_U32(REX_LOAD_U32(a.ch) + 0x4C);
  const uint32_t clips = REX_LOAD_U32(a.acm + 0x10), tabla = REX_LOAD_U32(a.acm + 0x14);
  if (!a.modelo || !tabla || uint32_t(anim) >= clips) return false;
  nativo::Pedir(ctx, base, sub_8208D2C8, a.modelo, 0, a.acm);
  for (uint32_t i = 0; i < 2; ++i)
    if (a.c.nodo[i] && (a.c.banco[i] = Quedarse(ctx, base, a.c.nodo[i])) && (a.c.acm[i] = Clips(ctx, base, a.c.banco[i], &a.c.csk[i])))
      nativo::Pedir(ctx, base, sub_8208D2C8, a.modelo, i + 1, a.c.acm[i]);
  // Un luchador se crea sin segundo canal de animación (+1100): sin él, el juego escribe en la dirección 0 al poner el gesto.
  if (a.c.banco[0] || a.c.banco[1]) {
    const uint32_t bytes = 64 * REX_LOAD_U32(a.modelo + 1048);
    if (!REX_LOAD_U32(a.modelo + 1100) && (a.c.canal = nativo::Pedir(ctx, base, sub_82089F58, bytes, 1, uint32_t(ctx.r1.u32), 0))) {
      std::memset(base + a.c.canal, 0, bytes);
      REX_STORE_U32(a.modelo + 1100, a.c.canal);
      nativo::Pedir(ctx, base, sub_8208CE58, a.modelo, a.modelo + 1084);
    }
    if (!REX_LOAD_U32(a.modelo + 1100)) a.c.acm[0] = a.c.acm[1] = 0;   // sin memoria: habla sin gesto
  }
  a.dura = float(int32_t(REX_LOAD_U32(tabla + 16 * uint32_t(anim) + 8)));
  OcultarUtileria(base, a);
  Suelas(base, a);
  return a.dura > 0;
}

void Montar(PPCContext& ctx, uint8_t* base) {
  bool todo = !g_suelo_pedido || nativo::Leido(base, REX_LOAD_U32(kG + 20));
  for (const auto& a : g_act)
    todo = todo && ActorLeido(base, a);
  if (!todo) {
    if (++g_esperas, MsNarr() - g_pedida > 9000) {
      std::string que = g_suelo_pedido && !nativo::Leido(base, REX_LOAD_U32(kG + 20)) ? " escenario" : "";
      for (size_t i = 0; i < g_act.size(); ++i)
        for (const auto& [n, x] : {std::pair{"clips", g_act[i].nodo}, {"cuerpo", REX_LOAD_U32(g_act[i].ch + 32)}, {"modelo", REX_LOAD_U32(REX_LOAD_U32(g_act[i].ch) + 0x6C)}})
          if (!nativo::Leido(base, x)) que += fmt::format(" {}:{}({:08X} estado {})", i, n, x, REX_LOAD_U16(x + 4));
      Fallo(ctx, base, ("la carga no termina:" + que + fmt::format(", {} cuadros, {} lecturas", g_esperas, REX_LOAD_U32(0x8238A4C0u))).c_str());
    }
    return;
  }
  for (size_t i = 0; i < g_act.size(); ++i)
    if (!MontarActor(ctx, base, g_act[i], g_esc->fig[i].charla.si ? g_act[i].c.quieta : g_esc->fig[i].anim)) return Fallo(ctx, base, "sin animaciones");
  if (g_esc->fig[0].retrato && g_act[0].cabeza == 255) return Fallo(ctx, base, "sin cabeza para el retrato");
  if (g_suelo_pedido) {   // lo que hace la tarea de carga del combate, sin apuntar tareas
    for (uint32_t i = 0; i < 5; ++i) g_efectos[i] = REX_LOAD_U32(Efectos(base) + 4 * i), REX_STORE_U32(Efectos(base) + 4 * i, 0);
    nativo::Pedir(ctx, base, sub_820C3230, 0);
    nativo::Pedir(ctx, base, sub_820BD3A0, 0);
    REX_STORE_U32(kG + 72, 1);
    REX_STORE_U32(kG + 64, REX_LOAD_U32(kTabla + 92 * uint32_t(g_indice) + 24));
    REX_STORE_U32(kG + 76, REX_LOAD_U32(kG + 76) | 43);
    nativo::Pedir(ctx, base, sub_820CCD78, 0);
    REX_STORE_U32(kG + 76, REX_LOAD_U32(kG + 76) | 64);
    nativo::Pedir(ctx, base, sub_820C13A8, 0);
    g_suelo = true;
  }
  g_fase = kLista, g_desde = MsNarr();
  H3::NativaEstado(g_esc->version, 1);
  REXLOG_INFO("dbz3 escena nativa: {} lista a los {} cuadros, {} MB en uso", g_esc->clave, g_esperas, REX_LOAD_U32(0x8238A6F8u) >> 20);
}

H3::NatPlano g_plano;   // el encuadre de este cuadro
// Cada página de texto, el siguiente; con más páginas que encuadres se queda el último. Devuelve los segundos que lleva.
float ElegirPlano(float t) {
  static int version = -1, cual = 0;
  static float desde = 0;
  static const bool prueba = std::getenv("DBZ3_TEST_ESCENA3D") != nullptr;   // sin texto: 4 s cada uno
  const auto& e = *g_esc;
  if (e.planos.empty()) {
    for (int i = 0; i < 2; ++i) g_plano.ojo[i] = e.ojo[i], g_plano.mira[i] = e.mira[i];
    g_plano.fov = e.fov, g_plano.habla = -1;
    return t;
  }
  const int n = int(e.planos.size()), k = prueba ? int(t / 4) % n : std::clamp(campaigns::NarracionPagina() - e.pagina - 1, 0, n - 1);
  if (std::exchange(version, e.version) != e.version) cual = k, desde = 0;
  else if (std::exchange(cual, k) != k) {
    desde = t;
    REXLOG_INFO("dbz3 escena nativa: {} encuadre {} de {}", e.clave, k + 1, n);
  }
  g_plano = e.planos[size_t(k)];
  return t - desde;
}

// Vista y fov de la escena; la proyección parte de la de serie del juego y se ajusta hasta que el alto es el pedido.
void Camara(PPCContext& ctx, uint8_t* base, uint32_t p, uint32_t vista, uint32_t ojo, float t) {
  const auto& e = g_plano;
  const float s = .5f - .5f * std::cos(3.14159265f * t / g_esc->dura);
  float o[3], f[3];
  for (int i = 0; i < 3; ++i) o[i] = e.ojo[0][i] + (e.ojo[1][i] - e.ojo[0][i]) * s, f[i] = e.mira[0][i] + (e.mira[1][i] - e.mira[0][i]) * s - o[i];
  const float l = std::max(1e-3f, std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]));
  for (float& x : f) x /= l;
  const float h = std::max(1e-3f, std::hypot(f[0], f[2]));
  const float r[3] = {-f[2] / h, 0, f[0] / h}, u[3] = {r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]};
  const auto por = [&](const float* a) { return a[0] * o[0] + a[1] * o[1] + a[2] * o[2]; };
  const float m[16] = {r[0], u[0], -f[0], 0, r[1], u[1], -f[1], 0, r[2], u[2], -f[2], 0, -por(r), -por(u), por(f), 1};
  for (uint32_t i = 0; i < 16; ++i) PonReal(base, vista + 4 * i, m[i]);
  for (uint32_t i = 0; i < 3; ++i) PonReal(base, ojo + 4 * i, o[i]);
  nativo::Pedir(ctx, base, sub_82084DA8, p);
  const float quiere = 1 / std::tan(e.fov * 3.14159265f / 360);
  PonReal(base, p + 60, nativo::Real(base, p + 4) * quiere);
  nativo::Pedir(ctx, base, sub_82086D18, p);
  if (const float da = nativo::Real(base, p + 52); da > 0 && std::abs(da - quiere) > .001f * quiere) {
    PonReal(base, p + 60, nativo::Real(base, p + 60) * quiere / da);
    nativo::Pedir(ctx, base, sub_82086D18, p);
  }
  if (g_esc->clave == "AR_portada") {
    // Componer desde el lado libre del lienzo del juego, fuera de los subtítulos del HUB.
    // El desplazamiento del frustum conserva la perspectiva y el giro de la figura.
    const float w = float(REX_LOAD_U32(0x8238A644u)), h = float(REX_LOAD_U32(0x8238A648u));
    const float x = nativo::Real(base, p + 16), y = nativo::Real(base, p + 20);
    const float k = nativo::Real(base, 0x820007CCu) * nativo::Real(base, 0x8238A65Cu);
    const float z = nativo::Real(base, p + 60);
    if (w > 0 && h > 0 && k != 0 && x != 0 && y != 0) {
      PonReal(base, p + 24, nativo::Real(base, p + 24) - .21f * w * w / (x * k));
      PonReal(base, p + 28, nativo::Real(base, p + 28) - .051f * h / y);
      nativo::Pedir(ctx, base, sub_82086D18, p, 0, 0, 0, 0, z * x / nativo::Real(base, p + 48), z * y / nativo::Real(base, p + 52));
    }
  } else if (g_corre[0] != 0 || g_corre[1] != 0) {
    // Fuera del centro sin girar la figura: el centro de la imagen (+24, +28) corre lo que mide media imagen (cuentas de sub_82086D18). El
    // campo de visión va dado para que no lo ensanche él solo.
    const float ancho = float(int32_t(REX_LOAD_U32(0x8238A644u))), alto = float(int32_t(REX_LOAD_U32(0x8238A648u)));
    const float px = nativo::Real(base, p + 16), py = nativo::Real(base, p + 20), k = nativo::Real(base, 0x820007CCu) / ancho * nativo::Real(base, 0x8238A65Cu);
    const float z = nativo::Real(base, p + 60), vx = z / nativo::Real(base, p + 48) * px, vy = z / nativo::Real(base, p + 52) * py;
    PonReal(base, p + 24, nativo::Real(base, p + 24) - g_corre[0] * .5f * ancho / px / k);
    PonReal(base, p + 28, nativo::Real(base, p + 28) - g_corre[1] * .5f * alto / py);
    nativo::Pedir(ctx, base, sub_82086D18, p, 0, 0, 0, 0, vx, vy);
  }
  nativo::Pedir(ctx, base, sub_82087500, vista);
}

Matriz Donde(const H3::NatFig& f, const Actor& a) {
  if (f.retrato) {
    // El reposo del creador inclina la cara hacia abajo. Incorporar sólo el busto,
    // girando alrededor de la cabeza para conservar su anclaje en la ficha.
    const auto& q = a.c;
    const float c = std::cos(q.giro), s = std::sin(q.giro), u = std::cos(.29f), v = std::sin(.29f);
    const float z = q.centro[1] * c - q.centro[0] * s;
    return {c, -s*v, -s*u, 0, 0, u, -v, 0, s, c*v, c*u, 0,
            q.sitio[0], q.sitio[1] + (1-u)*q.ojos - v*z, q.sitio[2] + (1-u)*z + v*q.ojos, 1};
  }
  if (f.charla.si) return {std::cos(a.c.giro), 0, -std::sin(a.c.giro), 0, 0, 1, 0, 0, std::sin(a.c.giro), 0, std::cos(a.c.giro), 0, a.c.sitio[0], a.c.sitio[1], a.c.sitio[2], 1};
  const float c = std::cos(f.giro) * f.esc, s = std::sin(f.giro) * f.esc;
  return {c, 0, -s, 0, 0, f.esc, 0, 0, s, 0, c, 0, f.pos[0] + a.anda[0] * c + a.anda[1] * s, f.pos[1] + a.sube, f.pos[2] - a.anda[0] * s + a.anda[1] * c, 1};
}
// La boca, como en combate (sub_820F97C8 + sub_82136FD0): las poses son las de labios del propio personaje (Character +4).
void Boca(PPCContext& ctx, uint8_t* base, const H3::NatFig& f, const Actor& a, float t) {
  static int pagina = -1;
  static float desde = 0;   // cada página de texto vuelve a empezar la frase
  if (const int n = campaigns::NarracionPagina(); std::exchange(pagina, n) != n || t < desde) desde = t < 1 ? 0 : t;
  const uint32_t labios = REX_LOAD_U32(a.ch + 4);
  if (!labios || !REX_LOAD_U32(labios + 152)) return;   // sin labios (o sin leer): la boca del clip
  const float th = t - desde;
  const bool calla = g_plano.habla >= 0 && &f != &g_esc->fig[0] + g_plano.habla;
  const uint32_t pose = !calla && th > f.habla[0] && th < f.habla[1] ? (uint32_t(t * 11.f) * 2654435761u >> 27) % 6 : 0;
  nativo::Pedir(ctx, base, sub_82136F90, labios, 0, pose);
  nativo::Pedir(ctx, base, sub_820B10C8, labios + 32, 0, 0, 0, 0, 0.6);
  nativo::Pedir(ctx, base, sub_82136FD0, labios, REX_LOAD_U32(a.ch), 0);
}
#include "another_road/portada_pose.inl"
// El clip de una acción de combate: el del banco propio o, si la acción es de todos, el del común.
void Gesto(uint8_t* base, Charla& c, int codigo, int tope) {
  c.clip = 0;
  for (uint32_t i = 0; i < 2 && !c.clip; ++i) {
    const uint32_t csk = c.csk[i], acm = c.acm[i];
    if (!csk || !acm || uint32_t(codigo) >= REX_LOAD_U32(csk + 0x10)) continue;
    const uint32_t p = REX_LOAD_U32(csk + REX_LOAD_U32(csk + 0x14) + 4 * uint32_t(codigo));
    if (!p || REX_LOAD_U16(csk + p + 2) != (i ? 0 : 3)) continue;
    const uint32_t anim = REX_LOAD_U16(csk + p);
    if (anim >= REX_LOAD_U32(acm + 0x10)) continue;
    c.cuadros = std::min(float(int32_t(REX_LOAD_U32(REX_LOAD_U32(acm + 0x14) + 16 * anim + 8))), float(tope));
    if (c.cuadros > 0) c.clip = (i + 2) << 16 | anim;
  }
  REXLOG_INFO("dbz3 escena nativa: gesto {:03X}, clip {:X}", codigo, c.clip);
}
// De pie y tranquilo, con el gesto de la frase encima. La cabeza queda siempre donde la pide la pantalla: es el cuerpo el que se coloca.
void PosarCharla(PPCContext& ctx, uint8_t* base, const H3::NatFig& f, Actor& a, float t) {
  auto& c = a.c;
  const auto& q = f.charla;
  if (a.cabeza == 255) return;
  const long long ahora = MsNarr();
  const float dt = std::clamp(float(ahora - std::exchange(c.antes, ahora)) / 1000, 0.f, .1f);
  const auto suave = [](float x) { x = std::clamp(x, 0.f, 1.f); return x * x * (3 - 2 * x); };
  const auto vuelta = [](float x) { return std::remainder(x, 6.2831853f); };
  const auto hueso = [&](uint32_t h, uint32_t k) { return nativo::Real(base, REX_LOAD_U32(a.modelo + 1032) + 64 * h + 4 * k); };
  const auto rumbo = [&] {
    const auto eje = [&](uint32_t k) { return c.cara[0] * hueso(a.cabeza, k) + c.cara[1] * hueso(a.cabeza, 4 + k) + c.cara[2] * hueso(a.cabeza, 8 + k); };
    return std::atan2(eje(0), eje(2));
  };
  const auto pose = [&](float cuadro, float peso, float gesto) {
    nativo::Pedir(ctx, base, sub_820B0EE8, a.modelo, 0, 0x10000u | uint32_t(c.quieta));
    PonReal(base, a.modelo + 0x424, cuadro);
    if (peso > 0) {
      nativo::Pedir(ctx, base, sub_820B0EE8, a.modelo, 1, c.clip);
      PonReal(base, a.modelo + 0x444, gesto);
    }
    nativo::Pedir(ctx, base, sub_8208DE08, a.modelo);
    nativo::Pedir(ctx, base, sub_8208C5B0, a.modelo, 0, 0, 0, 0, double(peso), 1.0);
  };
  const auto huesos = [&](const Matriz& m) { nativo::ConMatriz(ctx, base, m, [&] { nativo::Pedir(ctx, base, sub_8208D380, a.modelo); }); };
  const Matriz origen{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  const bool nueva = !std::exchange(c.medida, true);
  if (nueva) {
    float x = 0, z = 0;
    for (int i = 0; i < 4; ++i) {
      pose(a.dura * float(i) / 4, 0, 0), huesos(origen);
      const float r = rumbo();
      c.ojos += hueso(a.cabeza, 13) / 4, c.base += c.cintura < 255 ? hueso(c.cintura, 13) / 4 : 0, x += std::sin(r), z += std::cos(r);
    }
    c.rumbo = std::atan2(x, z);
    if (c.base <= 0 || c.base >= c.ojos) c.base = c.ojos * .62f;
  }
  if (std::exchange(c.linea, q.linea) != q.linea && q.linea >= 0 && q.gesto >= 0) Gesto(base, c, c.codigo = q.gesto, q.tope), c.gesto = ahora;
  const float tg = float(ahora - c.gesto) / 1000;
  const bool vivo = q.linea >= 0 && q.gesto >= 0 && c.clip && c.codigo == q.gesto && (q.mantener || tg < std::max(.55f, c.cuadros / 60));
  c.peso += std::clamp((vivo ? q.peso : 0.f) - c.peso, -dt / .28f, dt / .2f);
  pose(std::fmod((t + .9f * float(&f - g_esc->fig.data())) * 60, a.dura), c.clip ? suave(c.peso) : 0, std::min(tg * 60, c.cuadros - 1));
  if (const uint32_t labios = REX_LOAD_U32(a.ch + 4); labios && REX_LOAD_U32(labios + 152)) {
    nativo::Pedir(ctx, base, sub_82136F90, labios, q.tensa ? 1 : 0, q.habla ? (uint32_t(t * 11.f) * 2654435761u >> 27) % 6 : 0);
    nativo::Pedir(ctx, base, sub_820B10C8, labios + 32, 0, 0, 0, 0, 0.6);
    nativo::Pedir(ctx, base, sub_82136FD0, labios, REX_LOAD_U32(a.ch), 0);
  }
  huesos(origen);
  // Cámara fija y lisa: de su caja en la imagen sale la distancia, y de ella el sitio. Los de los lados se ven en ángulo: se descuenta al girarlos.
  const auto& p = g_plano;
  const float hacia = std::atan2(p.ojo[0][0] - p.mira[0][0], p.ojo[0][2] - p.mira[0][2]), tan = std::tan(p.fov * 3.14159265f / 360);
  constexpr float kCoronilla = 1.72f;   // de la cintura a la coronilla, respecto a la altura del hueso de la cabeza
  const float talla = std::clamp(std::pow(c.ojos * 1.27f / 22, .45f), .8f, 1.f), k = std::max(1e-3f, q.alto * talla / ((c.ojos - c.base) * kCoronilla));
  const float lejos = 1 / (tan * k), lado = q.x * tan * lejos, alto = (q.pie + k * (c.ojos - c.base)) * tan * lejos;
  const float giro = hacia - std::atan(q.x * tan) + vuelta(q.mirada - c.rumbo) + std::clamp(vuelta(c.rumbo - rumbo()), -1.2f, 1.2f);
  const float cab[2] = {hueso(a.cabeza, 12), hueso(a.cabeza, 14)}, sigue = nueva ? 1 : 1 - std::exp(-dt * 7);
  c.giro += vuelta(hacia - std::exchange(c.hacia, hacia));   // en un corte de cámara, el giro va con ella
  c.giro += vuelta(giro - c.giro) * sigue;
  for (int i = 0; i < 2; ++i) c.centro[i] += (cab[i] - c.centro[i]) * sigue;
  const float co = std::cos(c.giro), se = std::sin(c.giro), hx = std::sin(hacia), hz = std::cos(hacia);
  c.sitio[0] = p.ojo[0][0] - hx * lejos + hz * lado - (c.centro[0] * co + c.centro[1] * se);
  c.sitio[1] = p.ojo[0][1] + alto - c.ojos + (c.cintura < 255 ? c.base - hueso(c.cintura, 13) : 0);   // un gesto agachado no hunde la figura en su cuadro
  c.sitio[2] = p.ojo[0][2] - hz * lejos - hx * lado - (c.centro[1] * co - c.centro[0] * se);
  huesos(Donde(f, a));
}
void Posar(PPCContext& ctx, uint8_t* base, const H3::NatFig& f, Actor& a, float t) {
  if (f.charla.si) return PosarCharla(ctx, base, f, a, t);
  float q = std::fmod(t * 60, a.dura);
  if (!f.sigue) {
    const float hasta = std::min(f.hasta, a.dura - 1), desde = std::min(f.desde, hasta), entra = (hasta - desde) / 60;
    q = t < entra ? desde + t * 60 : std::max(0.f, hasta - f.vaiven * (.5f - .5f * std::cos((t - entra) * 1.9f)));
  }
  const auto pose = [&](float cuadro) {
    nativo::Pedir(ctx, base, sub_820B0EE8, a.modelo, 0, 0x10000u | uint32_t(f.anim));
    PonReal(base, a.modelo + 0x424, cuadro);
    nativo::Pedir(ctx, base, sub_8208DE08, a.modelo);
    nativo::Pedir(ctx, base, sub_8208C5B0, a.modelo, 0, 0, 0, 0, 0.0, 1.0);
  };
  if (g_esc->version < 0 && !a.suela.empty()) {   // en un menú la figura anda en el sitio: se le quita lo que avanza el clip
    if (std::exchange(a.medido, f.anim) != f.anim)
      for (int i = 0; i < 2; ++i) {
        pose(i ? a.dura - 1 : 0);
        nativo::ConMatriz(ctx, base, Matriz{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, [&] { nativo::Pedir(ctx, base, sub_8208D380, a.modelo); });
        for (uint32_t e = 0; e < 2; ++e) {
          float m = 0;
          for (const auto& p : a.suela) m += nativo::Real(base, REX_LOAD_U32(a.modelo + 1032) + 64 * p.hueso + 48 + 8 * e) / float(a.suela.size());
          a.paso[e] = i ? m - a.paso[e] : m;
          if (!i) a.pies[e] = m, a.cara[e] = a.cabeza < 255 ? nativo::Real(base, REX_LOAD_U32(a.modelo + 1032) + 64 * a.cabeza + 48 + 8 * e) : 0;
        }
      }
    for (int e = 0; e < 2; ++e) a.anda[e] = -a.paso[e] * q / a.dura - (g_cabeza ? a.cara[e] : a.pies[e]);
  }
  pose(q);
  if (g_esc->clave != "AR_portada") Boca(ctx, base, f, a, t);
  const auto huesos = [&] { nativo::ConMatriz(ctx, base, Donde(f, a), [&] { nativo::Pedir(ctx, base, sub_8208D380, a.modelo); }); };
  a.sube = 0, huesos();
  if (g_esc->clave == "AR_portada") { PosePortada(base, a, t); return; }
  if (a.suela.empty()) return;
  // La altura de la cadera viene del clip: con otro cuerpo, o en un golpe, la planta queda bajo el suelo. El pie más bajo, siempre en él.
  float y = 1e9f;
  for (const auto& p : a.suela) {
    const uint32_t m = REX_LOAD_U32(a.modelo + 1032) + 64 * p.hueso;
    y = std::min(y, nativo::Real(base, m + 4) * p.p[0] + nativo::Real(base, m + 20) * p.p[1] + nativo::Real(base, m + 36) * p.p[2] + nativo::Real(base, m + 52));
  }
  if (std::abs(y - f.pos[1]) < 8 * f.esc) a.sube = f.pos[1] - y, huesos();
}
// Sombra proyectada en el suelo (sub_82101520), con el esqueleto ya puesto en el mundo.
void Sombra(PPCContext& ctx, uint8_t* base, const H3::NatFig& f, const Actor& a) {
  uint32_t s = 0;   // al crearla copia la matriz activa: ahí va el sitio de la figura
  nativo::ConMatriz(ctx, base, Donde(f, a), [&] { s = nativo::Pedir(ctx, base, sub_82138FF0, REX_LOAD_U32(a.ch)); });
  if (s) nativo::Pedir(ctx, base, sub_82139578, s, 0x820C1AD0u);
}
// Lo que el combate deja puesto antes de pintar a cada uno (sub_82109D90): fila de la rampa, contorno y su grosor por distancia.
void DibujarActor(PPCContext& ctx, uint8_t* base, const H3::NatFig& f, const Actor& a, uint32_t ojo) {
  const uint32_t pos = ojo + 16, gris = ojo + 32;
  for (uint32_t i = 0; i < 3; ++i) PonReal(base, pos + 4 * i, (f.charla.si ? a.c.sitio[i] : f.pos[i]) + (i == 1 ? 10 * f.esc + a.sube : 0));
  for (uint32_t i = 0; i < 4; ++i) PonReal(base, gris + 4 * i, i < 3 ? .2f : 1.f);
  nativo::Pedir(ctx, base, sub_82139660, 0, 0, 0, 0, 0, 1.0);
  nativo::Pedir(ctx, base, sub_821397F8, 0, 0, 0, 0, 0, 0.01);
  nativo::Pedir(ctx, base, sub_82139848, gris);
  REX_STORE_U32(0x8234D3F0u, 0), REX_STORE_U32(0x8234D3F4u, 66);
  const PPCContext antes = ctx;
  ctx.r3.u64 = pos, ctx.r4.u64 = ojo, ctx.f1.f64 = g_plano.fov * 3.14159265 / 180;
  sub_82139BD8(ctx, base);
  const float k = float(ctx.f1.f64);
  ctx = antes;
  PonReal(base, 0x82375760u, k);
  nativo::ConMatriz(ctx, base, Donde(f, a), [&] { nativo::Pedir(ctx, base, sub_82134188, a.ch, 1); });
  if (g_esc->clave == "AR_portada") RestaurarPortada(base, a);
}

void Dibujar(PPCContext& ctx, uint8_t* base) {
  const float t = float(std::max(0LL, MsNarr() - g_desde)) / 1000;
  const uint64_t r1 = ctx.r1.u64;
  ctx.r1.u64 = (ctx.r1.u32 - 640u) & ~15u;
  const uint32_t p = ctx.r1.u32 + 112, vista = p + 96, antes_p = vista + 64, antes_v = antes_p + 96, cero = antes_v + 64, ojo = cero + 16;
  for (uint32_t i = 0; i < 24; ++i) REX_STORE_U32(antes_p + 4 * i, REX_LOAD_U32(0x82389470u + 4 * i));
  for (uint32_t i = 0; i < 16; ++i) REX_STORE_U32(antes_v + 4 * i, REX_LOAD_U32(0x82386720u + 4 * i));
  for (uint32_t i = 0; i < 4; ++i) REX_STORE_U32(cero + 4 * i, i == 3 ? 0x3F800000u : 0);   // negro opaco
  // Estado de dibujo compartido que tocan luchadores y sombras: se deja como estaba.
  static constexpr uint32_t kSuyo[] = {0x8234D3B0, 0x8234D3D0, 0x8234D3D4, 0x8234D3D8, 0x8234D3DC, 0x8234D3F0, 0x8234D3F4, 0x8234D400, 0x8234D404,
                                       0x8234D408, 0x8234D40C, 0x823EE41C, 0x823EE420, 0x823EE428, 0x823EE430, 0x82375760, 0x823893F0, 0x8238A4D0,
                                       0x8238CE10, 0x8238CE14, 0x8238CE18,   // el banco de texturas activo
                                       0x823106B0};   // marcas de dibujo
  uint32_t suyo[std::size(kSuyo)];
  for (size_t i = 0; i < std::size(kSuyo); ++i) suyo[i] = REX_LOAD_U32(kSuyo[i]);
  // La narración pinta sin comparar profundidad: aquí hace falta (mayor o igual, como el combate).
  const uint32_t prueba_z = nativo::Pedir(ctx, base, sub_82085538, 0, 0x0005040Au);
  // Y apaga dos marcas que el combate lleva puestas: sin ellas la sombra sale como un rectángulo y las texturas no se repiten.
  nativo::Pedir(ctx, base, sub_820854C0, 0, 0x20000800u);
  // Desplazamiento y escala del 2D (marco 4:3): también mueven los borrados. Con ellos la franja izquierda guarda la marca de sombra del
  // cuadro anterior (y allí la sombra se corta) y la textura de sombra se borra a medias.
  const uint32_t marco = REX_LOAD_U32(0x82386260u) + 304;
  uint32_t suyo2d[4];
  for (uint32_t i = 0; i < 4; ++i) suyo2d[i] = REX_LOAD_U32(marco + 4 * i), REX_STORE_U32(marco + 4 * i, i < 2 ? 0 : 0x3F800000u);
  Camara(ctx, base, p, vista, ojo, ElegirPlano(t));
  const bool suelo = g_suelo;
  // Los escenarios con sol miran el combate ([0x823D6CF4]) y aquí no lo hay: +612 = {ojo, mira} para el destello y +35180 = oscuridad.
  // Mientras se pinta el suelo se les presta uno a cero con la cámara de la escena.
  static const uint32_t prestado = dbz3::roster::GuestAlloc(36864);
  const uint32_t combate = REX_LOAD_U32(0x823D6CF4u), sol = prestado + 35200;
  if (prestado) {
    std::memset(base + prestado, 0, 36864);
    for (uint32_t i = 0; i < 3; ++i) PonReal(base, sol + 4 * i, nativo::Real(base, ojo + 4 * i)), PonReal(base, sol + 16 + 4 * i, nativo::Real(base, ojo + 4 * i) - nativo::Real(base, vista + 8 + 16 * i));
    REX_STORE_U32(prestado + 612, sol);
  }
  const auto del_suelo = [&](auto* f) {
    if (!combate) REX_STORE_U32(0x823D6CF4u, prestado);
    nativo::Pedir(ctx, base, f, 0);
    REX_STORE_U32(0x823D6CF4u, combate);
  };
  if (suelo) del_suelo(sub_820BD108);
  nativo::Pedir(ctx, base, sub_82087928, 0, 0);
  if (g_esc->clave == "AR_portada") PonReal(base, cero + 4, 1.f);
  if (suelo || g_esc->clave == "AR_portada") {
    nativo::Pedir(ctx, base, sub_820854B0, 0, 1);
    nativo::Pedir(ctx, base, sub_82085FC8, 258, cero, 0xFFFFFFFFu);
    nativo::Pedir(ctx, base, sub_82085B38, 0);
  }
  nativo::Pedir(ctx, base, sub_820854B0, 0, 0);
  const bool niebla = suelo && (REX_LOAD_U32(kG + 76) & 0x20);
  if (niebla) {
    const uint32_t ficha = 0x823232A0u + 20 * REX_LOAD_U32(kTabla + 92 * uint32_t(g_indice) + 32 + 32 * REX_LOAD_U32(kG + 64));
    nativo::Pedir(ctx, base, sub_82085650, 1);
    nativo::Pedir(ctx, base, sub_82085670, REX_LOAD_U32(ficha));
    nativo::Pedir(ctx, base, sub_820856B8, 0, 0, 0, 0, 0, nativo::Real(base, ficha + 4), nativo::Real(base, ficha + 8));
    nativo::Pedir(ctx, base, sub_82085688, 0, 0, 0, 0, 0, nativo::Real(base, ficha + 12), nativo::Real(base, ficha + 16));
  }
  nativo::Pedir(ctx, base, sub_8208A230, 0);
  nativo::Pedir(ctx, base, sub_8208A0D0, 0);
  // En la Sala, tanto el fondo (820BD080) como las sombras (820C1AD0)
  // llaman a 820C6528, que necesita la misma cámara en combate+612.
  const bool sala = suelo && g_esc->escenario == 58 && !combate;
  if (sala) REX_STORE_U32(0x823D6CF4u, prestado);
  if (suelo && (!sala || prestado)) nativo::Pedir(ctx, base, sub_820BD080, 0);
  for (size_t i = 0; i < g_act.size(); ++i) Posar(ctx, base, g_esc->fig[i], g_act[i], t);
  if (suelo && (!sala || prestado)) {
    nativo::Pedir(ctx, base, sub_82139770, nativo::Pedir(ctx, base, sub_820C1D60, 0));
    nativo::Pedir(ctx, base, sub_82139088, p, vista);
    for (size_t i = 0; i < g_act.size(); ++i) if (!g_esc->fig[i].charla.si) Sombra(ctx, base, g_esc->fig[i], g_act[i]);
    nativo::Pedir(ctx, base, sub_820860E8, 0);
  }
  if (sala) REX_STORE_U32(0x823D6CF4u, combate);
  nativo::Pedir(ctx, base, sub_820854B0, 0, 0);   // que las figuras dejen su profundidad
  REX_STORE_U32(0x823893F0u, 0), REX_STORE_U32(0x8238A4D0u, 0);
  g_reducidas = true;
  for (size_t i = 0; i < g_act.size(); ++i) DibujarActor(ctx, base, g_esc->fig[i], g_act[i], ojo);
  // Como el combate (sub_820C21D8): vaciar la lista, quitar la niebla y entonces lo transparente del escenario.
  nativo::Pedir(ctx, base, sub_820860E8, 0);   // aquí se pintan de verdad
  g_reducidas = false;
  for (uint32_t w = g_palabras; g_tocadas; g_tocadas >>= 1, w += 24)   // y el filtro, como estaba: «sin reducidas»
    if ((g_tocadas & 1) && ((REX_LOAD_U32(w) >> 23) & 3) == 1) REX_STORE_U32(w, REX_LOAD_U32(w) ^ (3u << 23));
  if (niebla) nativo::Pedir(ctx, base, sub_82085650, 0);
  if (suelo) del_suelo(sub_820BD190), del_suelo(sub_820BD220);
  nativo::Pedir(ctx, base, sub_8208A2C0, 1);
  nativo::Pedir(ctx, base, sub_820860E8, 0);
  nativo::Pedir(ctx, base, sub_82086D18, antes_p);
  nativo::Pedir(ctx, base, sub_82087500, antes_v);
  for (uint32_t i = 0; i < 4; ++i) REX_STORE_U32(marco + 4 * i, suyo2d[i]);
  for (size_t i = 0; i < std::size(kSuyo); ++i) REX_STORE_U32(kSuyo[i], suyo[i]);
  nativo::Pedir(ctx, base, sub_82085538, 0, prueba_z);
  ctx.r1.u64 = r1;
}
}  // namespace

long long g_pintada = -100000;
// El fondo del menú (sol, nube, rótulo, panel) se pinta después que la narración y no compara bien con la profundidad de la
// escena: combate.cpp se lo salta mientras ella esté puesta; la flecha de seguir (z 500) no.
float Entrada();
bool Fija() { return g_fija; }
// Mientras la escena no haya entrado tampoco sale la flecha, y pedida ya la escena, el fondo no asoma antes de la primera imagen.
bool Tapa(float z) {
  if (MsNarr() - g_menu_pintada < 100) return true;   // la interfaz ocupa toda la pantalla: del menú del juego no asoma nada
  if (MsNarr() - g_pintada < 100) return z > 1500 || Entrada() < 1;
  if (z <= 1500 || g_fase != kVacia || !REXCVAR_GET(dbz3_heroe_fondos_historia)) return false;
  const auto e = H3::Nativa();
  return e && e->version != g_hecha;
}

std::atomic<long long> g_leyendo{-1000};   // sólo la de la narración: la del menú se lee con el menú a la vista
// Con la imagen de la narración recién pintada. Cierto si hay que taparla: con la escena ya pintada o, si aún no la hay, en negro.
bool Pintar(PPCContext& ctx, uint8_t* base) {
  if (dbz3::g_guest_eu) return false;
  const auto e = H3::Nativa();
  if (g_esc && (!e || g_esc->version != e->version)) SoltarTodo(ctx, base);
  if (!e) return false;
  if (g_esc && g_esc->version < 0) SoltarTodo(ctx, base);
  g_visto = MsNarr();
  if (!g_esc) g_esc = e, Cargar(ctx, base);
  if (g_fase == kLee) Montar(ctx, base);
  if (g_fase == kFallo) {
    if (!g_fija && H3::Propia()) g_desde = std::min(g_desde, MsNarr());
    else if (MsNarr() >= g_desde) g_fija = true;
    if (g_fija && Entrada() >= 1) return false;
  }
  g_pintada = MsNarr();
  g_leyendo = g_fase == kLee ? g_pintada : -1000;
  if (g_fase != kLista) return true;
  Dibujar(ctx, base);
  if (!g_cuadros++) {
    g_primera = g_pintada;
    for (const auto& a : g_act) REXLOG_INFO("dbz3 escena nativa: figura {}: {} puntos de apoyo, sube {:.2f}", &a - g_act.data(), a.suela.size(), a.sube);
  }
  return true;
}
bool Lista() { return g_fase == kLista; }
// La escena se está leyendo y la pantalla, en negro (campaigns.cpp, WhatIfCargando).
bool Leyendo() { return MsNarr() - g_leyendo < 100; }
// Lo que ha entrado ya, de 0 a 1: la escena, su cuadro y su texto van juntos. Sin escena del juego en marcha, 1.
float Entrada() {
  if (MsNarr() - g_visto > 250 || g_fase == kVacia) return 1;
  return g_fase == kLee ? 0.f : std::clamp(float(MsNarr() - g_desde) / 450, 0.f, 1.f);
}
// Al montar el mapa o un combate, o con la narración ya cerrada: la GPU va como mucho un par de cuadros por detrás.
void Soltar(PPCContext& ctx, uint8_t* base) { g_menu_vivo = -100000; SoltarTodo(ctx, base); }
constexpr long long kMenuEspera = 1500;   // el menú se para a leer un modelo nuevo: la figura no se suelta por eso
void AlDia(PPCContext& ctx, uint8_t* base) { if (g_fase != kVacia && MsNarr() - g_visto > (g_esc && g_esc->version < 0 ? kMenuEspera : 400)) SoltarTodo(ctx, base); }

void PedirMenu(std::shared_ptr<const H3::NatEscena> e, Bin amb, float dx, float dy, bool cabeza) {
  if (e && e->fig.empty()) e = nullptr;
  std::lock_guard<std::mutex> lk(g_menu_mu);
  g_menu = {std::move(e), std::move(amb), dx, dy, cabeza}, g_menu_pedida = MsNarr();
}
bool MenuVivo() { return !dbz3::g_guest_eu && MsNarr() - g_menu_vivo < kMenuEspera; }   // el menú principal está corriendo y puede pintar; leer un modelo lo para más de medio segundo
bool MenuListo() { return MsNarr() - g_menu_pintada < 150 && MsNarr() - g_menu_pedida < 150; }
bool CharlaLista(int version) { return MenuListo() && g_menu_version == version; }   // la conversación pedida, y no la anterior

// Pieza o color nuevos: el modelo nuevo se carga aparte y la figura de antes sigue a la vista hasta que esté montado.
void Relevar(PPCContext& ctx, uint8_t* base, const Menu& m) {
  auto& r = g_rel;
  const auto& f = m.e->fig[0];
  if (r.vieja) { if (!--r.vieja) SoltarActor(ctx, base, r.a), r = {}; return; }
  if (!r.a.ch) {
    if ((m.amb == g_amb && f.banco == g_banco) || m.amb == g_amb_malo) return;
    r.amb = m.amb, r.banco = f.banco, r.desde = MsNarr();
    if (const char* motivo = CargarActor(ctx, base, r.a, f, g_clave == 5 ? 4 : 5, m.amb)) {
      REXLOG_WARN("dbz3 escena nativa: menú: la figura nueva no se puede cargar: {}", motivo);
      SoltarActor(ctx, base, r.a), r = {}, g_amb_malo = m.amb;
    }
    return;
  }
  if (!ActorLeido(base, r.a)) return;
  if (!MontarActor(ctx, base, r.a, 0)) {
    REXLOG_WARN("dbz3 escena nativa: menú: la figura nueva no se puede montar");
    g_amb_malo = r.amb, SoltarActor(ctx, base, r.a), r = {};
    return;
  }
  std::swap(g_act[0], r.a);
  g_amb = std::move(r.amb), g_banco = r.banco, g_clave = g_clave == 5 ? 4 : 5, r.vieja = 4;
  REXLOG_INFO("dbz3 escena nativa: menú: figura cambiada en {} ms, {} MB en uso", MsNarr() - r.desde, REX_LOAD_U32(0x8238A6F8u) >> 20);
}
// El menú principal está esperando: ahí se puede montar una figura.
void MenuEspera() { if (!dbz3::g_guest_eu) g_menu_vivo = MsNarr(); }
// Al final de cada cuadro (hilo del juego), con el 2D del menú ya pintado y antes de la interfaz. Cierto si la imagen es la suya.
bool PintarMenu(PPCContext& ctx, uint8_t* base) {
  Menu m;
  {
    std::lock_guard<std::mutex> lk(g_menu_mu);
    if (MsNarr() - g_menu_pedida > kMenuEspera || !MenuVivo()) g_menu = {};
    else if (MsNarr() - g_menu_pedida > 400) return false;
    m = g_menu;
  }
  if (m.e && g_esc && g_esc->version < 0 && (g_esc->escenario != m.e->escenario || ((g_esc->fig[0].charla.si || m.e->fig[0].charla.si) && g_esc->version != m.e->version))) SoltarTodo(ctx, base);   // otra pantalla, otro escenario; otra conversación, otros luchadores
  const bool mia = g_esc && g_esc->version < 0 && g_esc->clave != "AR_portada";   // la portada de Another Road la pide y la suelta portada_motor.inl
  if (!m.e) { if (mia) SoltarTodo(ctx, base); g_amb_malo = {}; return false; }
  if ((g_esc && !mia) || H3::Nativa()) return false;
  g_visto = MsNarr();
  if (mia && g_fase == kFallo && m.amb != g_amb_malo) g_esc.reset(), g_fase = kVacia;
  if (!g_esc) {
    g_esc = m.e, g_amb = m.amb, g_banco = m.e->fig[0].banco;
    const Bin pedido = g_amb;
    Cargar(ctx, base);
    if (g_fase == kFallo) g_amb_malo = pedido;
    return false;
  }
  if (g_fase == kLee) {
    const Bin pedido = g_amb;
    Montar(ctx, base);
    if (g_fase == kFallo) g_amb_malo = pedido;
  }
  if (g_fase != kLista) return false;
  Relevar(ctx, base, m);
  auto& a = g_act[0];
  static int clip = -1;
  if (m.e->fig[0].charla.si) g_esc = m.e;
  else if (const auto& f = m.e->fig[0]; f.banco == g_banco) {   // cámara y pose, las de ahora mismo; el modelo puede estar aún en camino
    if (std::exchange(clip, f.anim) != f.anim) g_desde = MsNarr();
    const uint32_t clips = REX_LOAD_U32(a.acm + 0x10), tabla = REX_LOAD_U32(a.acm + 0x14);
    if (uint32_t(f.anim) < clips) a.dura = std::max(1.f, float(int32_t(REX_LOAD_U32(tabla + 16 * uint32_t(f.anim) + 8)))), g_esc = m.e;
  }
  g_corre[0] = m.dx, g_corre[1] = m.dy, g_cabeza = m.cabeza;
  Dibujar(ctx, base);
  if (!g_cuadros++) g_primera = MsNarr();
  g_menu_version = g_esc->version, g_menu_pintada = MsNarr();
  return true;
}
void Olvidar() { g_rel = {}, g_amb = {}, g_clave = 0; g_fija = false, g_act.clear(), g_esc.reset(), g_fase = kVacia, g_suelo = g_suelo_pedido = false; }
}  // namespace dbz3::vuelo_du::nativo::escena

// Filtro de textura (dispositivo, hueco, ampliar, reducir): en la palabra 3 de la textura deja el filtro entre tamaños en 2, «solo
// la grande»; 1 es mezclar las reducidas.
REX_HOOK_RAW(sub_820A5500) {
  const uint32_t todas = REX_LOAD_U32(ctx.r3.u32 + 8) + 1164, hueco = ctx.r4.u32 & 0xFF, palabra = todas + 24 * hueco;   // antes de llamar: los registros no se conservan
  __imp__sub_820A5500(ctx, base);
  if (!dbz3::vuelo_du::nativo::escena::g_reducidas) return;
  dbz3::vuelo_du::nativo::escena::g_palabras = todas, dbz3::vuelo_du::nativo::escena::g_tocadas |= hueco < 32 ? 1u << hueco : 0;
  REX_STORE_U32(palabra, (REX_LOAD_U32(palabra) & ~(3u << 23)) | (1u << 23));
}

// Reducidas de las DXT3: D3DX multiplica el color por el alfa, que aquí es máscara de tinte y no transparencia; la piel y los guantes
// saldrían negros. Descomprimir y comprimir van sin ese paso, siempre: el Héroe trae su textura ya creada del mapa. Por aquí no pasa
// la textura grande, y sin g_reducidas el juego sólo usa ésa.
REX_HOOK_RAW(sub_8226DB90) { sub_8226CF30(ctx, base); }
REX_HOOK_RAW(sub_8226DC50) { sub_8226D368(ctx, base); }
