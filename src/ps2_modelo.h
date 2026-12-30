// dbz3 - Modelos 3D de PS2 (IW, B1, B2: #AMO + #AMG + #AMT, animaciones #AMM) leidos en marcha de la copia del
// jugador y pintados encima del combate con ImGui, con la camara del combate y tapados por los luchadores (frente P4,
// 2026-10-16; lo usan iw_minijuegos.cpp y los frentes R2/R11).
//
// Uso (hilo propio para cargar; hilo de la interfaz para pintar):
//   pasarela::AfsPs2 cmn; cmn.Abrir(pasarela::BuscarIW(), "DATA_CMN.AFS");
//   ps2::Modelo m = ps2::CargarDeAfs(cmn, 118, 119, /*animable=*/true);        // #AMO suelto + su #AMT
//   ps2::Modelo o = ps2::CargarModelo(cmn.Entrada(887), 1, 0, 0);              // hijos de un #AMB (+ #AMM de giro)
//   m.anim = ps2::LeerAnim(pasarela::HijoAmb(cmn.Entrada(912), 1), 12, m.esq->padre.size());
//   // cada cuadro, en ImGui:
//   std::vector<ps2::Tex> tx = ps2::Texturas(m);                               // una vez (sube las texturas)
//   ps2::Camara cam = ps2::CamaraCombate(base, io.DisplaySize);
//   ps2::Malla pose; ps2::Posar(*m.esq, m.anim, t_segundos, pose);            // si se anima
//   escena.Empezar();
//   escena.Poner(cam, pose, tx, {x, y, z}, giro_radianes, 1.0f);
//   escena.Tapar(cam, base, mgr + 2096);                                        // luchador 1 (y + 8240 el 2)
//   escena.Pintar(ImGui::GetBackgroundDrawList());
#pragma once

#include <imgui.h>
#include <rex/ui/immediate_drawer.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "pasarela.h"

namespace dbz3::ps2 {

struct V3 {
  float x = 0, y = 0, z = 0;
};

// ---- #AMO de PS2 (el mismo lector que awo_tools/amo2awo.py PS2AMO/PS2AMG) ----
// Cabecera: +0x10 huesos, +0x14 tabla de huesos (32 B; +0x10 = entrada del padre), +0x18 n.o de #AMG (variantes:
// oro/plata/bronce...), +0x1C tabla de #AMG. Por #AMG: +0x10 huesos, +0x14 ejes (80 B por hueso: cuaternion xyzw,
// traslacion, escala; +0x34 = su registro: grupo de partes o lista de pesos). Parte: +0 vtype, +8 textura, +0x90
// tamano (0x6000xxxx x 16), desde +0xA0 bloques VIF (+0xC vif, +0x10 1 = tira / 0 = triangulos, +0x14 vertices) de
// xyz [normal] [color] [uv].
struct Malla {
  struct Tri {
    V3 p[3];
    ImVec2 uv[3];
    int tex = 0;
    uint32_t b1_flags = 0;   // AMO PAL: material_b1 o gs_b2_bolas (datos del rasterizador CPU)
    uint64_t b1_alpha = 0x44;
    uint32_t b1_clamp = 0;   // CLAMP_1 de la parte: WMS bits 0-1, WMT bits 2-3 (0/3 repetir, 1/2 sujetar)
    bool gs_b2_rampa = false;  // CMN 327/0: segundo pase PAL tex1/CLAMP_2=1 o 5/ALPHA_2=0x44
    V3 b1_centro;
    float b1_radio = 0;
    int parte = 0;            // EU 0x306C30 Stage_SetUvAnim: parte del #AMO para asociar su canal #MTA
    bool trans = false;      // vtype con el bit alto (barrera del aro, sombra): translucida
    uint32_t gs_alpha = 0;   // G1572: registro ALPHA_1 de la parte (#AMO +0x60; 0x48 = aditivo Cs*As+Cd)
    bool suma = false;       // G1572: pintar con mezcla aditiva (lo decide quien usa la malla a partir de gs_alpha)
    float mat_a = 1.0f;      // G1572: alfa del material de la parte (#AMO +0x3C, RGBA en float desde +0x30)
    ImU32 gs_b2_color = IM_COL32_WHITE;  // constante RGBA del pase Bolas EU1397C0 (si no hay RGBA por vertice)
    uint8_t hueso[3] = {};   // hueso de cada vertice (para animar; ver Esqueleto)
    // color de cada vertice (vtype & 2: RGBA en floats 0..1 tras la normal), solo si se pidio en LeerAmo (frente R2: la
    // escena del deseo de B2 lo usa para el cielo oscuro y las nubes translucidas); si no, el de siempre
    bool con_color = false;
    ImU32 col[3] = {IM_COL32_WHITE, IM_COL32_WHITE, IM_COL32_WHITE};
    V3 n[3];   // normal de cada vertice (vtype & 1; la del modelo en mundo, unitaria), para el toon de Escena::Poner
  };
  std::vector<Tri> tris;
  explicit operator bool() const { return !tris.empty(); }
};
struct M34 {
  float m[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};   // filas: R*S | t
  V3 por(const V3& p) const {
    return {m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3], m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7],
            m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11]};
  }
  V3 gira(const V3& v) const {   // solo el giro (normales)
    return {m[0] * v.x + m[1] * v.y + m[2] * v.z, m[4] * v.x + m[5] * v.y + m[6] * v.z, m[8] * v.x + m[9] * v.y + m[10] * v.z};
  }
  M34 operator*(const M34& o) const {
    M34 r;
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 4; ++j)
        r.m[i * 4 + j] = m[i * 4] * o.m[j] + m[i * 4 + 1] * o.m[4 + j] + m[i * 4 + 2] * o.m[8 + j] + (j == 3 ? m[i * 4 + 3] : 0);
    return r;
  }
  M34 Inversa() const {   // afin general (con escala); en rigidas da R^T | -R^T t
    const float a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
    const float A = e * i - f * h, B = f * g - d * i, C = d * h - e * g;
    float det = a * A + b * B + c * C;
    if (std::abs(det) < 1e-12f) det = det < 0 ? -1e-12f : 1e-12f;
    const float id = 1.0f / det;
    M34 r;
    r.m[0] = A * id; r.m[1] = (c * h - b * i) * id; r.m[2] = (b * f - c * e) * id;
    r.m[4] = B * id; r.m[5] = (a * i - c * g) * id; r.m[6] = (c * d - a * f) * id;
    r.m[8] = C * id; r.m[9] = (b * g - a * h) * id; r.m[10] = (a * e - b * d) * id;
    for (int k = 0; k < 3; ++k) r.m[k * 4 + 3] = -(r.m[k * 4] * m[3] + r.m[k * 4 + 1] * m[7] + r.m[k * 4 + 2] * m[11]);
    return r;
  }
};
// Huesos del #AMO (para animar): padre, eje local en reposo y la inversa del de mundo; `crudo` = la malla en mundo antes
// de Centrar. Los vertices de las piezas van rigidos a su hueso; los del cuerpo (hueso 0), con sus pesos reales.
struct Esqueleto {
  struct Peso {
    uint8_t hueso;
    float w;
    V3 local;    // posicion en el espacio del hueso
    V3 normal;   // y su normal (bytes 16..27 de la entrada de 32 B)
  };
  std::vector<int> padre;
  std::vector<uint32_t> banderas;           // G1572: eje +0x30 del hueso (0x4000/0x8000 = cartel en Y hacia la camara, FUN_00140e60)
  std::vector<M34> local, inv_mundo;
  Malla crudo;
  V3 centro;                                // lo que quito Centrar en x/z
  bool peso0_al_padre = false;              // lista de peso 0: el vertice sigue al padre del hueso de la lista (bigotes de Shenron), no al hueso de la parte
  bool peso0_b1 = false;                    // B1 historia (OPUS-B1R): peso0_al_padre tambien sin `relativa` (pelo de Goku a la mandibula, no al origen)
  std::vector<std::vector<Peso>> pesos;     // listas de pesos (una por vertice pesado)
  std::vector<int32_t> pesos_de;            // por vertice de triangulo (t * 3 + c): su lista, o -1 (rigido)
  // OPUS-B1-08B: huesos con escala de reposo 0 (efectos PEFT de B1, p. ej. PEFT08_UHA de 1943): el mundo de reposo es singular
  // y `crudo` (mundo x local) queda en un punto. Se guardan los 3 vertices locales y el centro de la parte (solo esas piezas);
  // PosarMatrices los usa con `eje_cero_b1` (lo pone el reproductor de B1 con su cvar): VU1 transforma local x eje animado.
  std::vector<std::array<V3, 4>> rigido_local;   // por triangulo (ceros si su hueso no es singular)
  std::vector<uint8_t> singular;                 // por hueso
  bool eje_cero_b1 = false;
};
// Animacion de un #AMM de PS2: por hueso, claves angulares (cuadro, x, y, z en 1/65536 de vuelta; R = Rz Ry Rx) y
// posicionales (cuadro, xyz). Sin pista: el eje de reposo.
struct Anim {
  int cuadros = 0;
  std::vector<std::vector<std::array<uint16_t, 4>>> ang;
  std::vector<std::vector<std::array<float, 4>>> pos;
  // B2 (frente R2): las claves van sobre el eje de reposo (posicion = la de reposo + la clave; giro = el de reposo por el
  // de la clave). En IW (false, lo de siempre) sustituyen al de reposo. Shenron de B2 (CMN 328/3) trae posiciones 0:
  // sustituyendo, toda la cadena caia en el origen y el cuerpo quedaba en columna.
  bool relativa = false;
  // Medido en PCSX2 (23/10, instancia gp-0x7028, bancos CMN 931): B2 aplica los giros de las pistas ABSOLUTOS (el hueso sin pista
  // conserva el reposo) y la posicion de la pista sustituye; `absoluta` con `relativa` = piel de B2 pero claves absolutas.
  bool absoluta = false;
  // H1572 #22: tercera pista del #AMM (bandera 0x10: giro, posicion, ESCALA; claves cuadro + xyz). LeerAnim siempre la lee;
  // Locales solo la aplica con `escala` (de momento solo las Bolas de Shenron, CMN 328/9: brillos x4..x6).
  std::vector<std::vector<std::array<float, 4>>> esc;
  bool escala = false;
  // OPUS-B1-08: B1 interpola el giro entre claves como cuaternion normalizado (b1.c FUN_0014cf30 -> FUN_00151a30, con
  // cambio de signo si el producto es negativo), no por componentes de Euler. Solo lo pone el reproductor de escenas de B1.
  bool cuaternion = false;
  explicit operator bool() const { return cuadros > 0 && !ang.empty(); }
};
using AnimIW = Anim;
// Giro del #AMM que va con un objeto (887/2 el aro, 887/6 la moneda): una pista de claves (valor, cuadro), valor en
// 1/65536 de vuelta, en bucle de `cuadros` a 60 por segundo; cada vuelta del bucle avanza `vuelta`.
struct Giro {
  std::vector<std::pair<int, float>> claves;   // (cuadro, angulo en radianes)
  int cuadros = 0;
  float vuelta = 0;
  float En(float t) const {
    if (cuadros <= 0 || claves.size() < 2) return 0;
    const float f = t * 60.0f, bucles = std::floor(f / float(cuadros)), c = f - bucles * float(cuadros);
    size_t i = 1;
    while (i < claves.size() && float(claves[i].first) < c) ++i;
    const auto& a = claves[i - 1];
    const auto b = i < claves.size() ? claves[i] : std::make_pair(cuadros, vuelta);
    const float u = b.first > a.first ? (c - float(a.first)) / float(b.first - a.first) : 0.0f;
    return bucles * vuelta + a.second + (b.second - a.second) * u;
  }
};
struct Modelo {
  Malla malla;                      // centrada: x/z en el centro, y minima = 0 (se pone en el suelo de su punto)
  std::vector<pasarela::Imagen> tex;   // #AMT que va con el #AMO
  Giro giro;
  std::shared_ptr<Esqueleto> esq;   // solo los cargados como animables
  Anim anim;
};

// ---- Carga (cualquier hilo) ----
Giro LeerGiro(const std::vector<uint8_t>& amm);
// material (F1, Goku del mapa de IW, DATA_CMN 1093/2): con colores, las partes con textura y sin color de vertice se
// tinen con su color de material (+0x30); sus texturas son blancas con detalles (como modula el GS de PS2).
// piel_rampas: mascara de los indices de rampa (u32(parte+0x0C)) de las partes de piel (RampasPiel); por defecto la 3
// (Goku del mapa de IW)
bool LeerAmo(const std::vector<uint8_t>& amo, int variante, Malla& out, Esqueleto* esq = nullptr, bool colores = false,
             bool material = false, uint32_t piel_rampas = 1u << 3, bool material_b1 = false, bool gs_b2_bolas = false);
// Rampas de piel de un #AMT de IW: las texturas rampa (bandera 0x80000000) azuladas (media B - R >= 40); auditoria10/E
uint32_t RampasPiel(const std::vector<uint8_t>& amt);
// Animacion `anim` de un #AMM de PS2 para un esqueleto de `huesos` huesos (mismo orden).
Anim LeerAnim(const std::vector<uint8_t>& amm, uint32_t anim, size_t huesos);
// Malla de `esq` en el segundo `t` (bucle a 60 cuadros por segundo) de `an`, con el centro x/z de Centrar.
void Posar(const Esqueleto& esq, const Anim& an, float t, Malla& out);
std::vector<M34> Locales(const Esqueleto& esq, const Anim& an, float t);   // los ejes locales que usa Posar
// LIVE de IW ya evaluado: no volver a interpolar Euler ni envolver el reloj.
void PosarMatrices(const Esqueleto& esq, const std::vector<M34>& locales, bool relativa, Malla& out);
void Centrar(Malla& m);
// #AMO y #AMT sueltos (entradas propias de un AFS); animable: con esqueleto y pesos para Posar.
// colores (frente R2, B2): color por vertice (vtype & 2) y, en las partes sin textura, el color de material (+0x30).
// opaca_sin_alfa: true (por defecto) = comportamiento historico: con `colores`, fuerza el alfa de las texturas sin la
// bandera 0x80000000 a 255. La escena de Shenron de B2 lo pone en false: sus texturas de efecto llevan el alfa real (el
// agujero de las Bolas deja ver las estrellas rojas de dentro). F7, 10/11.
// OPUS-B1-08B: CargarSuelto con material_b1 tambien lee texturas PSMCT32 del #AMT (lo pone el reproductor de B1 con su cvar).
inline bool amt_ct32_b1 = false;
Modelo CargarSuelto(const std::vector<uint8_t>& amo, const std::vector<uint8_t>& amt, bool animable = false,
                    bool colores = false, bool material = false, bool opaca_sin_alfa = true, bool material_b1 = false,
                    bool gs_b2_bolas = false);
Modelo CargarDeAfs(pasarela::AfsPs2& afs, size_t amo, size_t amt, bool animable = false);
// Hijos `amo` y `amt` de un #AMB (y el #AMM de giro en amo + 1).
Modelo CargarModelo(const std::vector<uint8_t>& amb, uint32_t amo, uint32_t amt, int variante);

// ---- Pintado (hilo de la interfaz) ----
// Camara del combate: vista mgr+0x60 (p * M, filas d, u, -f; delante z < 0) y fov vertical mgr+0x1C4.
struct Camara {
  float m[16] = {};
  float fov = 0.785f;
  ImVec2 c, h;   // centro y media pantalla (px)
  bool ok = false;
  float periodo_x = 0, periodo_z = 0;   // IW296370: imagen mas proxima a la camara (cero en otros modos)
  float foco_x = 0, foco_y = 0;  // unidades de pantalla antes de dividir por tan (B1)
  float corte_cercano = 1.f;
  float Foco() const { return (foco_y>0 ? foco_y : h.y) / std::tan(fov * 0.5f); }   // px por unidad a distancia 1 (se calcula una vez por modelo: tan es caro)
  bool P(const V3& p, ImVec2& o, float& k) const { return P(p, o, k, Foco()); }
  bool P(const V3& punto, ImVec2& o, float& k, float f) const {   // f = Foco()
    V3 p=punto;
    if(periodo_x>0) {
      const float ojo=-(m[12]*m[0]+m[13]*m[1]+m[14]*m[2]);
      p.x-=std::floor((p.x-ojo+periodo_x*.5f)/periodo_x)*periodo_x;
    }
    if(periodo_z>0) {
      const float ojo=-(m[12]*m[8]+m[13]*m[9]+m[14]*m[10]);
      p.z-=std::floor((p.z-ojo+periodo_z*.5f)/periodo_z)*periodo_z;
    }
    const float xv = m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12];
    const float yv = m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13];
    const float zv = m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14];
    if (!(zv <= -corte_cercano) || !std::isfinite(xv) || !std::isfinite(yv) || !std::isfinite(zv)) return false;   // y NaN fuera
    k = f / -zv;   // px por unidad a esa distancia
    o = ImVec2(c.x + xv * k * (foco_x>0 ? foco_x/foco_y : 1.f), c.y - yv * k);
    return true;
  }
  // Profundidad del juego (frente R15): planos cerca/lejos de la camara del combate (mgr+0x20 = 1, mgr+0x24 = 65535,
  // volcado) y proyeccion D3D normal, 0 cerca y 1 lejos (prueba LESS): z = lejos / (lejos - cerca) * (1 - cerca / d).
  // Medido con la sonda DBZ3_ZBUF_DEBUG contra las esferas de Goku (d 25-31: z de la escena 0.964-0.968, d ~ 1 / (1 - z))
  // y el cielo (0.9997). za = 0 (otra camara): -1, sin prueba de profundidad.
  float za = 0, zb = 0;   // cerca, lejos
  float Prof(float k) const { return Prof(k, Foco()); }   // k de P()
  float Prof(float k, float f) const {   // f = Foco()
    if (za <= 0) return -1.0f;
    const float d = f / k;   // distancia en vista
    return std::clamp(zb / (zb - za) * (1.0f - za / d), 0.0f, 1.0f);
  }
};
Camara CamaraCombate(uint8_t* base, ImVec2 pantalla);
struct Tex {
  std::unique_ptr<rex::ui::ImmediateTexture> t;
  float w = 0, h = 0;
  bool prof = false;   // R15: de las que se prueban contra el z-buffer del juego (solo para Escena)
  ImTextureID id() const { return reinterpret_cast<ImTextureID>(t.get()); }
  explicit operator bool() const { return t != nullptr; }
};
// `repetir` = direccionamiento del sampler en los bordes (true, REPEAT; false, CLAMP). Los modelos 3D con UV fuera de
// [0,1] (Shenron) necesitan REPEAT; las capas 2D traducidas del tablero de B2, CLAMP (ver iw_trad_bucle.cpp).
Tex Crear(const pasarela::Imagen& im, bool prof = false, bool repetir = true);
// Texturas de un modelo para Escena: con el z-buffer del juego si el SDK lo permite (R15, D3D12). Solo se pintan con
// Escena::Pintar (sus vertices van empaquetados); para dibujos 2D, Crear.
std::vector<Tex> Texturas(const Modelo& m);
// R15: 0 = sin z-buffer en la interfaz (Vulkan o SDK viejo), 1 = se puede, 2 = el ultimo cuadro se probo contra el.
int EstadoProfundidad();
// UV de un vertice de textura Crear(im, true): u = las dos mitades (u, v) y v = la profundidad z (Camara::Prof).
ImVec2 Empaquetar(ImVec2 uv, float z);
// Sombreado del combate HD para una vista previa (creador): luz en el espacio de la vista y fuerza del brillo HD de
// borde (c39.x del PS 5F27AACEB38B1088). Mientras este puesto, todo Poner con toon usa esa luz y suma el brillo.
struct LuzCombate {
  V3 luz;
  float brillo;
  bool por_pixel = false;
};
void PonerLuzCombate(const LuzCombate* l);   // nullptr = el sombreado de siempre

// Triangulos de un cuadro: se ponen todos los modelos, se tapa con los luchadores y se pintan de lejos a cerca.
class Escena {
 public:
  void Empezar() { Empezar(false); }
  void Empezar(bool rampa_sin_cruce) {
    tris_.clear(), pintados_ = ocultos_ = 0, tandas_ = 0, tapable_ = true;
    rampa_sin_cruce_ = rampa_sin_cruce;
  }
  size_t Cuantos() const { return tris_.size(); }   // triangulos puestos en este cuadro
  // Sólo lectura hasta Empezar o la siguiente inserción en la escena.
  const auto& TriangulosProyectados() const { return tris_; }
  // DS179: recuento del ultimo Pintar (para saber si una figura que deberia verse se ha tirado).
  size_t Pintados() const { return pintados_; }        // llegan a la lista de dibujo
  size_t Ocultos() const { return ocultos_; }          // tapados por una esfera del luchador (Tapar)
  size_t Descartados() const { return 0; }             // ya no se tira nada: pasados 65535 vertices, el cuadro va en tandas
  size_t Vertices() const { return vertices_; }       // vertices del ultimo Pintar (los de la lista dada + los puestos)
  int Tandas() const { return tandas_; }               // listas de dibujo (ventanas de ImGui) del ultimo Pintar; 1 = cabe en la dada
  // malla en `pos`, girada `giro` (radianes) en vertical y escalada `esc`
  void Poner(const Camara& cam, const Malla& malla, const std::vector<Tex>& tx, const V3& pos, float giro, float esc);
  // Lo mismo con toon (opcional, por modelo): 3 tonos por vertice con la luz de la camara (la de B3 en vista,
  // (-0.45, 0.55, 0.70)) y un borde negro de `borde` unidades de modelo (caras de detras empujadas por la normal, como
  // hacen B3 e IW). Necesita las normales de la malla (vtype & 1). Para IW y para las figuras de B2 (frente R2).
  struct Toon {
    float borde = 0.12f;
    float tonos[3] = {1.0f, 0.78f, 0.58f};   // luz, media, sombra
    float cortes[2] = {0.25f, -0.25f};       // n.l por encima de cortes[0]: luz; de cortes[1]: media; si no, sombra
    // 25/10 (usuario: "las figuras de B3 salen con el sombreado y los bordes de B2"): la rampa toon REAL de B3 por textura:
    // tramos de luz (l = 0,5 + 0,5 n.l, como model_render._shade) de menor a mayor, cada uno con su textura ya cocida
    // (base - rampa[banda][columna del tramo]). Si la textura del triangulo trae mas de un tramo, el triangulo se corta
    // por las lineas de cambio (borde duro, como el shader de B3) y cada trozo va con la suya, sin los 3 tonos grises
    const std::vector<std::vector<std::pair<float, int>>>* rampa = nullptr;
    // Dragon Tactics: varias figuras en una Escena. El orden de pintor se hace por figura (por la distancia media de la pieza) y, dentro
    // de ella, por triangulo: sin esto los triangulos de figuras en la misma fila se intercalan y cada cambio de textura abre una orden
    // de dibujo (Pintar de 12 figuras: 16 ms). Mantiene el orden interior de la pieza (k' = kc + (k - kc) * 1e-3).
    bool agrupar = false;
    // POST3/SHENRON-HD: no poner los triangulos que caen enteros fuera de la pantalla (camara pegada a un modelo grande:
    // sin esto el Shenron HD pasaba de 65535 vertices, iba en tandas y las tapaba el fondo de la lista de primer plano)
    bool recortar = false;
    // POST3/SHENRON-HD: modelo de muchos triangulos pequenos (12056): el tramo de la rampa se elige por triangulo (luz media)
    // en vez de cortarlo (x2,3 triangulos) y el borde va con la textura del triangulo tenida de negro (3 vertices, no los 6 de
    // AddTriangleFilled con antialiasing). Con las dos cosas cabe siempre en una lista (medido: 96497 -> < 56000 vertices)
    bool ligero = false;
    // XV2RAZAS 13/11: el borde lleva la textura de su triangulo aunque no sea modo ligero (negro por color de vertice: se ve igual).
    // Sin textura cada borde gasta 6 vertices (relleno suavizado de ImGui) en vez de 3 y la vista del heroe no cabia en 65535.
    bool borde_tex = false;
    // XV2RAZAS 13/11: las caras de espaldas a la camara van en un solo trozo (sin cortar la rampa): se ven poco (huecos de la ropa).
    // Ahorra ~1/3 de los vertices: la vista del heroe XV2 cabe con la rampa cortada (sombreado limpio) y contorno.
    bool sin_traseras = false;
  };
  void Poner(const Camara& cam, const Malla& malla, const std::vector<Tex>& tx, const V3& pos, float giro, float esc,
             const Toon& toon);
  // Oclusion por el luchador X: sus 22 esferas de cuerpo (centros X+1616 + 16 i, radios [[X+2996] + 24 + 4 i]); un
  // triangulo mas lejos que una esfera y con su centro dentro de ella no se pinta. Se mantiene con el
  // z-buffer del juego (R15: escenario y luchadores tapan pixel a pixel) como respaldo, por orden del coordinador.
  struct Entorno {
    std::array<float,3> ambiente{1.f,1.f,1.f}, color{};
    std::array<std::array<float,3>,2> dir{}, luz{};
    std::array<float,2> densidad{}, distancia{0.f,1.f};
    bool niebla=false, fondo=false, sin_luz=false;
  };
  void PonerCine(const Camara&, const Malla&, const std::vector<Tex>&, const Toon*, const Entorno&);
  void Tapar(const Camara& cam, uint8_t* base, uint32_t x);
  // DS179: lo que se ponga a continuacion NO lo tapa el luchador de `Tapar`. Es para lo que forma parte del propio
  // luchador y no debe borrarse nunca: la aureola de IW (4,19 sobre el centro de la cabeza, y la esfera de la cabeza
  // inflada un 30 % llega a 4,16 -> se quedaba justo en el borde y desaparecia). Se vuelve a poner en true al acabar.
  void Tapable(bool si) { tapable_ = si; }
  void Pintar(ImDrawList* dl);
  // Opciones de rendimiento por llamada; los otros modos conservan el camino de serie.
  void Pintar(ImDrawList* dl, bool radix_un_barrido, bool reservar_tramos);

 private:
  void PonerT(const Camara& cam, const Malla& malla, const std::vector<Tex>& tx, const V3& pos, float giro, float esc,
              const Toon* toon, const Entorno* entorno = nullptr);
  struct Tri {
    ImVec2 p[3], uv[3];
    V3 w;   // DS179: centro en MUNDO (para la prueba de tapado en 3D, no solo en pantalla)
    ImTextureID tex{};
    ImU32 col = IM_COL32_WHITE;
    bool vcol = false;   // con color por vertice (Malla::Tri::con_color)
    bool suma = false;   // G1572: mezcla aditiva (Malla::Tri::suma)
    ImU32 cols[3] = {};
    float k = 0;   // px por unidad: mas pequeno = mas lejos
    bool prof = false;   // R15: con prueba de profundidad (vertices empaquetados, textura de Tex::prof)
    bool tapable = true; // DS179: si lo puede tapar el luchador (Tapar)
    ImU32 fog[3] = {};
    float z[3] = {-1, -1, -1};   // R15: profundidad del juego de cada vertice (Camara::Prof)
  };
  struct Tapa {
    ImVec2 c;
    float r = 0, k = 0;
    V3 c3;        // DS179: centro de la esfera en MUNDO
    float r3 = 0; // ... y su radio (sin el 1,3 que se usa solo para el circulo en pantalla)
  };
  std::vector<Tri> tris_;
  Malla recortada_;   // espacio temporal de PonerCine, sin referencias al modelo
  std::vector<uint32_t> claves_, claves_aux_, orden_aux_;
  std::vector<uint32_t> orden_;   // indices de tris_ de lejos a cerca (orden de pintor), reusado cada cuadro
  std::vector<Tapa> tapas_;
  size_t pintados_ = 0, ocultos_ = 0;
  size_t vertices_ = 0;
  int tandas_ = 0;
  bool tapable_ = true;
  bool rampa_sin_cruce_ = false;
};

}  // namespace dbz3::ps2
