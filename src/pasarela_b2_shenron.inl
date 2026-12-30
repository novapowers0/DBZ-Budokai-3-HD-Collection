// Bloque de Shenron del Dragon World de B2 (datos y ayudas), extraido de pasarela_b2.cpp.
// Movimiento textual: mismo espacio de nombres (dbz3::pasarela::b2, anonimo), mismo orden de
// inicializacion de los globales y mismas dependencias. No cambiar el orden ni anadir logica aqui
// sin banco; la escena se dibuja en el bloque kDeseo de DibujarTablero (pasarela_b2.cpp).
std::vector<Tex> g_tdeseos, g_tshen_frases, g_tshen_marco;
int g_deseo = 0;
// Shenron en 3D: el modelo de B2 (CMN 327: #AMO hijo 0 con su #AMT hijo 1; el 328 es el sitio, las Bolas y la luz)
// pintado con el lector de modelos de PS2 de P4 (ps2_modelo.h) con una camara fija que lo encuadra entero.
ps2::Modelo g_shen_mod;
std::vector<ps2::Tex> g_shen_tx;
ps2::Tex g_shen_nubes;   // nubes del cielo de la escena del deseo (CMN 328 hijo 1, textura 0)
ps2::Modelo g_shen_sitio;   // la escena del deseo (CMN 328 hijo 0 + #AMT hijo 1), en las coordenadas de Shenron
std::vector<ps2::Tex> g_shen_sitio_tx;
ps2::Anim g_shen_sitio_anim[5];   // NB2G/F1572 #22: #AMM CMN 328 hijo 2 (5 clips: 420/360/290/240/2, hilo H5 de #SPX 329)
ps2::Modelo g_shen_bolas;   // CMN 328 hijos 7 (#AMO de 57 huesos), 8 (#AMT) y 9 (#AMM): las 7 Bolas de la aparicion
std::vector<ps2::Tex> g_shen_bolas_tx;
ps2::Amp g_shen_bolas_amp, g_shen_luz_amp;
ps2::Modelo g_shen_luz;
std::vector<ps2::Tex> g_shen_luz_tx;
// PUL-B2 (11/11), orientacion de las Bolas a camara: en B2 el unico giro hacia la camara es el de los huesos del #AMO con
// bandera +0x30 & 0xC000 (FUN_00141B70: 0x8000 = desde la posicion del hueso, 0x4000 = eje -z de la vista; solo guinada).
// Ningun hueso de 328/7 (Bolas: 0x200/202/204/8000020F/C800020F), 328/11 (luz), 328/0 ni 328/15 la lleva: el original
// NO las orienta; su giro sale de su #AMM (328/9). Por eso el port no anade ninguna orientacion.
// true: las ranuras 5/6 (Bolas y columna de luz) se dibujan con su #AMP de la ISO; ya no hay 2D de brillo inventados.
constexpr bool kShenAmpValidado = true;
// false: la ranura 6 (columna de luz, CMN 328 hijos 11-14) apagada. Medido a los 9 s (cuadro 119 de su clip): los huesos
// EF_ORA02/03/ORAORA/ORA01 miden de 536 a 9960 unidades (la camara esta a 180 del suelo) y suman alfa 1,6 aditivo: velo
// amarillo a pantalla llena; ni la textura (alfa 24-180) ni el #AMP (estado 0 = visibles de 33 a 359) lo evitan.
// F7 (10/11): se queda como valor de compatibilidad; el dibujo usa ShenLuzB2() (dbz3_b2_shenron), y la luz ya sale con
// el alfa por vertice de ps2_modelo (dbz3_ps2_alfa_vertice), que es lo que faltaba para sus bordes suaves.
constexpr bool kShenLuz = false;

// F7: ajuste unico de la mejora de Shenron (OFF de serie; la fase final lo enciende desde la configuracion de prueba).
// - Bolas: se cargan con color de material (las estrellas son discos sin textura de material (0,8, 0, 0)) y con el
//   alfa REAL de sus texturas (el agujero de la cupula deja ver el disco naranja y las estrellas), no con alfa 110 fijo.
// - Luz: la columna de los hijos 11-14 se dibuja con el #AMP y el alfa por vertice de sus 8 mallas.
REXCVAR_DEFINE_BOOL(dbz3_b2_shenron, true, "DBZ3/Mods",
                    "Shenron de B2: Bolas con estrellas y alfa real, columna de luz con bordes suaves (experimental)");
// B2-P13 (12/11): el sitio (CMN 328 hijo 0 + #AMT hijo 1, cielo nocturno con nubes) sigue en escena cuando sale Shenron,
// como en el original (grabacion shenron_b2_S02c, fotos 53-70); antes solo se pintaba con las Bolas y quedaba fondo plano.
// Encendido de serie el 12/11 (coordinador): el sombreado plano del cuerpo es igual con el ajuste apagado o encendido.
REXCVAR_DEFINE_BOOL(dbz3_b2_shenron_original, true, "DBZ3/Dev",
                    "Shenron de B2: cielo nocturno del sitio tambien con Shenron (B2-P13)");
// POST/B2-P13-HD (12/11): Shenron con el modelo de B3 HD (data_cmn 534, sk_534.sk de vista_b2.py) y la toon de B3, animado con
// las anims de B2 de la escena por el sufijo de hueso (PonerShenronB3, pasarela_nave.cpp). Apagado: se queda el de PS2.
REXCVAR_DEFINE_BOOL(dbz3_b2_shenron_hd, false, "DBZ3/Dev", "Shenron de B2 con el modelo de B3 HD (B2-P13-HD)");
REXCVAR_DEFINE_BOOL(dbz3_b2_shenron_sitio_anim, true, "DBZ3/Dev", "NB2G: animacion #AMM del cielo nocturno, nubes y suelo de Shenron (CMN 328 hijo 2)");
REXCVAR_DEFINE_BOOL(dbz3_b2_shenron_sitio_rgbaq, true, "DBZ3/Dev", "B2-24: cuantizacion RGBAQ y modulacion GS del sitio nocturno animado");
REXCVAR_DEFINE_BOOL(dbz3_b2_salida_alp, true, "DBZ3/Dev", "B2-24: brillo de salida PAL (PMODE ALP 0xE5 sobre negro, FUN_0014aea0) en Shenron y la tarjeta Battle!");
REXCVAR_DEFINE_BOOL(dbz3_b2_shenron_sitio_z24, false, "DBZ3/Dev", "B2-24: prueba Z de 24 bits para el domo y las nubes nocturnas");
REXCVAR_DEFINE_BOOL(dbz3_b2_shenron_sitio_uv4, false, "DBZ3/Dev", "B2-24: fraccion de cuatro bits del filtro GS en el cielo nocturno");
REXCVAR_DEFINE_BOOL(dbz3_b2_shenron_nubes_orden_pal, false, "DBZ3/Dev",
                    "B2-24: ordenar las nubes del sitio nocturno por profundidad PAL");
REXCVAR_DEFINE_BOOL(dbz3_b2_shenron_bolas_suma, true, "DBZ3/Dev", "#22: Bolas de Shenron con profundidad local y mezcla por parte de B2 PAL");
REXCVAR_DEFINE_BOOL(dbz3_b2_shenron_luz_alfa_pal, true, "DBZ3/Dev", "Conservar el alfa PS2 de la columna de luz de Shenron (CMN 328/12; se lee al cargar la escena)");
REXCVAR_DEFINE_BOOL(dbz3_b2_shenron_luz_mezcla_pal, true, "DBZ3/Dev", "Columna de luz de Shenron: RGB/Z y mezcla por parte de PAL (CMN 328/11-12)");
REXCVAR_DEFINE_BOOL(dbz3_b2_shenron_cuerpo_pal, true, "DBZ3/Dev", "Cuerpo de Shenron: segundo pase con la rampa original de CMN 327/1");
REXCVAR_DEFINE_BOOL(dbz3_b2_shenron_camara_pal, true, "DBZ3/Dev", "Shenron B2: muestreo PAL de la camara #AMC y recorte al encuadre 4:3 del dragon");
std::vector<uint8_t> g_shen_amo;   // #AMO de CMN 327 hijo 0 (nombres de huesos)
const ps2::Anim* g_shen_anim_uso = nullptr;   // anim e instante de este cuadro
float g_shen_t_uso = 0;
inline bool ShenBolasB2() {
  // El pintor de los triangulos sin textura con color por vertice necesita su propio ajuste (ps2_modelo.cpp); se
  // sincroniza una vez para que un solo interruptor encienda la escena entera.
  static const bool una = [] {
    if (REXCVAR_GET(dbz3_b2_shenron)) rex::cvar::SetFlagByName("dbz3_ps2_alfa_vertice", "true");
    return true;
  }();
  (void)una;
  return REXCVAR_GET(dbz3_b2_shenron);
}
inline bool ShenLuzB2() { return ShenBolasB2(); }

namespace bolas22 {
using Imagen = dbz3::pasarela::Imagen;
// Compartimos el raster de B1 (recorte, ST/Q, TEST y ALPHA). Para B2 se
// alimentan directamente los pases 1 y 2: no hay borrado de Z entre ellos.
// La niebla GS de B1 (OPUS-B1-08B, pasarela_misiones.cpp) no aplica a B2: el raster de B2 no pinta con Entorno.
inline bool NieblaGsB1() { return false; }
#include "escena_b1_raster.inl"

// CMN 328/1 y /8: FUN_00149440 (EU) emite TEX1=0x221: LCM fijo,
// K=0, MXL=0 y MMAG=LINEAR. El raster compartido muestrea un solo texel.
// Este pase B2 conserva el mismo recorte de polígonos, sin cambiar el de B1.
enum class Cuerpo { No, Base, Rampa, Luz, SitioUV4 };
// EU 001317A0, parámetros de profundidad en RAM 003B28F0/F4 (campo 21795).
// VU1 proyecta Z = A*Q+B y lo entrega entero; ST/Q conserva su propio Q.
// PRUEBA B2-22 (DBZ3_TEST_Z22_SONDA_DISCO): pixeles del disco de brillo del hueso 8 (cubiertos, rechazados por Z,
// alfa y color de fuente medios, y el pixel central antes/despues).
struct SondaDisco { bool on = false; size_t ini = ~size_t(0); int cub = 0, zrech = 0, pint = 0; double alfa = 0, src[3] = {}, ta = 0; };
inline SondaDisco g_s22;
float ZSitio(float q) {
  return std::trunc(std::clamp(1677002.5f * q - 24.5894184f, 0.f, 16777215.f));
}

struct SondaSitioPixel { int toma, x, y; };

void DibujarPAL(raster::Superficie& s, const raster::Tri& tr, int pase, Cuerpo cuerpo = Cuerpo::No,
                bool rgbaq_sitio = false, bool z24_sitio = false, const SondaSitioPixel* sonda = nullptr) {
  auto a = tr.v[0], b = tr.v[1], c = tr.v[2];
  const auto borde = [](const auto& p, const auto& q, float x, float y) {
    return (q.x - p.x) * (y - p.y) - (q.y - p.y) * (x - p.x);
  };
  const auto incluye = [](const auto& p, const auto& q) {
    return q.y < p.y || (q.y == p.y && q.x > p.x);
  };
  float area = borde(a, b, c.x, c.y);
  if (area < 0) { std::swap(b, c); area = -area; }
  if (!(area > 1e-6f)) return;
  const float inv = 1.f / area;
  const int x0 = std::max(0, int(std::floor(std::min({a.x, b.x, c.x}))));
  const int x1 = std::min(s.W, int(std::ceil(std::max({a.x, b.x, c.x}))));
  const int y0 = std::max(0, int(std::floor(std::min({a.y, b.y, c.y}))));
  const int y1 = std::min(raster::H, int(std::ceil(std::max({a.y, b.y, c.y}))));
  const bool ia = incluye(b, c), ib = incluye(c, a), ic = incluye(a, b);
  const float za = z24_sitio ? ZSitio(a.d) : 0.f, zb = z24_sitio ? ZSitio(b.d) : 0.f,
              zc = z24_sitio ? ZSitio(c.d) : 0.f;
  const float da = b.y - c.y, db = c.y - a.y, dc = a.y - b.y;
  const auto texel = [](int p, int n, uint32_t modo) {
    // Este banco solo usa REPEAT o CLAMP (validado al encolar la parte).
    return modo == 1 ? std::clamp(p, 0, n - 1) : ((p % n) + n) % n;
  };
  for (int y = y0; y < y1; ++y) {
    float ea = borde(b, c, x0 + .5f, y + .5f), eb = borde(c, a, x0 + .5f, y + .5f),
          ec = borde(a, b, x0 + .5f, y + .5f);
    for (int x = x0; x < x1; ++x, ea += da, eb += db, ec += dc) {
      if (ea < 0 || (!ia && ea == 0) || eb < 0 || (!ib && eb == 0) || ec < 0 || (!ic && ec == 0)) continue;
      const float wa = ea * inv, wb = eb * inv, wc = ec * inv;
      const float d = wa * a.d + wb * b.d + wc * c.d;
      const float z = z24_sitio ? std::trunc(za + wb * (zb - za) + wc * (zc - za)) : d;
      const size_t off = size_t(y) * s.W + x;
      if (g_s22.on) ++g_s22.cub;
      if (!(d > 0) || z < s.profundidad[off]) { if (g_s22.on) ++g_s22.zrech; continue; }
      const bool log_pixel = sonda && x == sonda->x && y == sonda->y;
      std::array<int, 4> texel_sonda{};
      // TEST_2=0x54000 (DATE=1, DATM=0). Solo sobre alfa de destino < 0x80.
      // cubierto no se usa en el raster de B2; aquí guarda el alfa GS sin
      // propagarlo a la textura de composición de la escena.
      if (cuerpo == Cuerpo::Rampa && s.cubierto[off] >= 128) continue;
      std::array<float, 4> color;
      for (int k = 0; k < 4; ++k)
        color[k] = rgbaq_sitio ? a.rgba[k] + wb * (b.rgba[k] - a.rgba[k]) + wc * (c.rgba[k] - a.rgba[k]) :
                               wa * a.rgba[k] + wb * b.rgba[k] + wc * c.rgba[k];
      if (tr.imagen && cuerpo == Cuerpo::Rampa) {
        const auto& im = *tr.imagen;
        const float u = (wa * a.u + wb * b.u + wc * c.u) / d;
        if (!std::isfinite(u)) continue;
        // TEX1=0x201 (nearest); CLAMP_2=1 o 5 coinciden con T=0.
        const int col = std::min(int(std::clamp(u, 0.f, 1.f) * im.w), im.w - 1);
        // GS 2: la rampa no comparte el tinte de GS 1. RGBAQ unidad 128;
        // recuperar As antes de ALPHA_2 (TexturaAmt expande A * 2).
        for (int k = 0; k < 3; ++k) color[k] = float(im.rgba[4 * col + k]);
        color[3] = float((im.rgba[4 * col + 3] + 1) / 2);
      } else if (tr.imagen) {
        const auto& im = *tr.imagen;
        const uint32_t ms = tr.mat.clamp & 3, mt = tr.mat.clamp >> 2 & 3;
        const auto coord = [](float uv, int n, uint32_t modo) {
          uv = modo == 1 ? std::clamp(uv, 0.f, 1.f) : uv - std::floor(uv);
          return uv * n - .5f;
        };
        const float u = coord((wa * a.u + wb * b.u + wc * c.u) / d, im.w, ms);
        const float v = coord((wa * a.v + wb * b.v + wc * c.v) / d, im.h, mt);
        if (!std::isfinite(u) || !std::isfinite(v)) continue;
        const int iu = int(std::floor(u)), iv = int(std::floor(v));
        // El filtrado GS utiliza cuatro bits de fraccion. El A/B de
        // profundidad debe ser independiente del cambio de muestreo.
        const bool fijo = cuerpo != Cuerpo::No;
        const float fu = fijo ? std::floor((u-iu)*16.f)/16.f : u-iu;
        const float fv = fijo ? std::floor((v-iv)*16.f)/16.f : v-iv;
        const int xl = texel(iu, im.w, ms), xr = texel(iu + 1, im.w, ms);
        const size_t yt = size_t(texel(iv, im.h, mt)) * im.w, yb = size_t(texel(iv + 1, im.h, mt)) * im.w;
        for (int k = 0; k < 4; ++k) {
          const auto componente = [&](size_t p) {
            const int v = im.rgba[4 * p + k];
            // CMN 328/1: el alfa máximo de las tres CLUT es 128. Deshacer
            // la expansión de TexturaAmt antes de interpolar.
            return float(rgbaq_sitio && k == 3 ? (v + 1) / 2 : v);
          };
          const float t0 = std::lerp(componente(yt + xl), componente(yt + xr), fu);
          const float t1 = std::lerp(componente(yb + xl), componente(yb + xr), fu);
          const float tex = std::lerp(t0, t1, fv);
          if (log_pixel) texel_sonda[k] = int(tex);
          if (rgbaq_sitio) {
            // VU1 v7/6 hace FTOI0 antes del raster (RGBAQ con unidad 128).
            // MODULATE del GS multiplica enteros y desplaza siete bits.
            const int escala = cuerpo == Cuerpo::Luz && k < 3 && !(tr.mat.flags & 0x20) ? 255 : 128;
            color[k] = float((int(tex) * int(std::clamp(color[k], 0.f, float(escala)))) >> 7);
          } else {
            color[k] *= tex / 255.f;
          }
        }
      }
      const int alfa = rgbaq_sitio ? int(color[3]) : int(std::clamp(color[3] * (128.f / 255.f), 0.f, 128.f) + .5f);
      if (cuerpo == Cuerpo::Base && tr.mat.prueba() && alfa < 64) continue;  // TEST_1=0x5040b (GEQUAL)
      const auto canal = [&](int k) {
        const int src = int(std::clamp(color[k], 0.f, 255.f) + .5f);
        return tr.mat.mezcla() ? raster::Mezclar(tr.mat.alpha, src, int(s.rgba[off] >> (8*k) & 255), alfa) : src;
      };
      if (g_s22.on) {
        ++g_s22.pint; g_s22.alfa += alfa;
        for (int k = 0; k < 3; ++k) g_s22.src[k] += std::clamp(color[k], 0.f, 255.f);
      }
      const auto salida = IM_COL32(canal(0), canal(1), canal(2), 255);
      if (log_pixel) {
        const uint32_t anterior = s.rgba[off];
        REXLOG_INFO("dbz3 b2 cielo pixel: toma={} XY=({},{}) pase={} tex={} RGBA_tex={}/{}/{}/{} alfa={} RGB_in={}/{}/{} RGB_out={}/{}/{}",
                    sonda->toma,x,y,pase,tr.imagen ? tr.imagen->w : 0,
                    texel_sonda[0],texel_sonda[1],texel_sonda[2],texel_sonda[3],alfa,
                    anterior&255,anterior>>8&255,anterior>>16&255,salida&255,salida>>8&255,salida>>16&255);
      }
      s.rgba[off] = salida;
      s.cubierto[off] = uint8_t(alfa);
      if (pase != 2) s.profundidad[off] = z;
    }
  }
}

// Contorno PS2 (volcado GS de F2C 21795, dibujos 30/33/36): la malla inflada por la normal, negra y sin textura, todas las caras,
// con la Z algo detras (saca tambien las lineas entre placas). Desplazamiento medido ~1,2 px (0,032 unidades con fov 0,785).
inline const ps2::Malla* g_hige = nullptr;   // poses de los dos bigotes de este cuadro
void Contorno(raster::Superficie& S, const ps2::Camara& cam, const ps2::Malla& m, const ps2::V3& pos, float fx, float fy,
              bool z24) {
  constexpr float kContorno = 0.024f, kFondo = 0.20f;
  const auto vista = [&](const ps2::V3& p, int i) {
    return cam.m[i]*p.x+cam.m[4+i]*p.y+cam.m[8+i]*p.z+cam.m[12+i];
  };
  const size_t inicio = S.tris.size();
  for (const auto& a : m.tris) {
    // Las piezas con recorte por alfa (melena) no llevan contorno: saldrian placas negras.
    if (raster::Material{a.b1_flags, a.b1_alpha, a.b1_clamp}.prueba()) continue;
    raster::Tri tr;
    tr.mat = raster::Material{0, 0x44, 5};
    for (int k = 0; k < 3; ++k) {
      const auto& n = a.n[k];
      const auto& pt = a.p[k];
      const ps2::V3 p{pt.x+pos.x,pt.y+pos.y,pt.z+pos.z};
      const ps2::V3 q{p.x+n.x*kContorno,p.y+n.y*kContorno,p.z+n.z*kContorno};
      tr.v[k] = {vista(q,0),vista(q,1),-vista(p,2)+kFondo,0,0,{0,0,0,128}};   // Z del vertice sin inflar, un poco detras
    }
    if (std::all_of(std::begin(tr.v), std::end(tr.v), [](const auto& v) {
          return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.d);
        })) S.Recortar(tr,fx,fy);
  }
  for (size_t t = inicio; t < S.tris.size(); ++t) DibujarPAL(S,S.tris[t],1,Cuerpo::No,false,z24);
  S.tris.resize(inicio);
}

bool PonerCuerpo(raster::Superficie& S, const ps2::Camara& cam, const ps2::Malla& m,
                 const std::vector<Imagen>& imgs, const ps2::V3& pos, float fx, float fy, bool z24) {
  if (!m || imgs.size() < 12 || !imgs[1] || imgs[1].w != 64 || imgs[1].h != 64) {
    static const bool dicho = [&] { REXLOG_WARN("dbz3 b2 Shenron: rampa no compatible: malla={} texturas={} rampa={}x{}", m.tris.size(), imgs.size(),
        imgs.size()>1 ? imgs[1].w : 0, imgs.size()>1 ? imgs[1].h : 0); return true; }();
    (void)dicho;
    return false;
  }
  for (const auto& t : m.tris)
    if (((t.b1_flags != 0x21b5 || !t.gs_b2_rampa) && t.b1_flags != 0x1bd && t.b1_flags != 0x11b4) ||
        t.tex < 0 || size_t(t.tex) >= imgs.size() || !imgs[size_t(t.tex)]) {
      static const bool dicho = [&] { REXLOG_WARN("dbz3 b2 Shenron: material no compatible: parte={} flags={:X} rampa={} tex={}",
          t.parte,t.b1_flags,t.gs_b2_rampa,t.tex); return true; }();
      (void)dicho;
      return false;
    }

  const auto vista = [&](const ps2::V3& p, int i) {
    return cam.m[i]*p.x+cam.m[4+i]*p.y+cam.m[8+i]*p.z+cam.m[12+i];
  };
  // #AML 328/19-20: dos focos y ambiente. Perfil de iluminación asentada
  // medido en eeMemory (21795 y 22035); pendiente reproducir la pista completa.
  const ps2::V3 l0{-0.3226309f,-0.7725706f,0.5468493f}, l1{0.735622f,0.4132876f,-0.5367063f};
  const auto dot = [](const ps2::V3& a, const ps2::V3& b) { return a.x*b.x+a.y*b.y+a.z*b.z; };
  size_t j = 0;
  int rampas = 0;
  // Base y rampa consecutivas por parte (EU1397C0), con geometría y Z comunes.
  while (j < m.tris.size()) {
    const auto& parte = m.tris[j];
    size_t fin = j+1;
    while (fin < m.tris.size() && m.tris[fin].parte == parte.parte) ++fin;
    for (const bool rampa : {false,true}) {
      if (rampa && !parte.gs_b2_rampa) break;
      const size_t inicio = S.tris.size();
      for (size_t t = j; t < fin; ++t) {
        const auto& a = m.tris[t];
        raster::Tri tr;
        tr.mat = rampa ? raster::Material{0x800,0x44,5} : raster::Material{a.b1_flags,a.b1_alpha,a.b1_clamp};
        tr.imagen = &imgs[rampa ? 1 : size_t(a.tex)];
        for (int k = 0; k < 3; ++k) {
          const auto& n = a.n[k];
          const auto& pt = a.p[k];
          const ps2::V3 p{pt.x+pos.x,pt.y+pos.y,pt.z+pos.z};
          const float d0 = dot(l0,n);
          // VU 7/0x2d: ST = (clamp((1+L0·N)*qw50.w), qw48.w).
          const ImVec2 uv = rampa ? ImVec2(std::clamp((1.f+d0)*.5f,0.f,1.f),0.f) : a.uv[k];
          auto& v = tr.v[k];
          v = {vista(p,0),vista(p,1),-vista(p,2),uv.x,uv.y,{128,128,128,128}};
          if (!rampa && (a.b1_flags & 8)) {
            const float p0 = std::max(d0,0.f), p1 = std::max(dot(l1,n),0.f);
            v.rgba = {std::trunc(std::min(.8f+.8f*p0+.5f*p1,1.f)*128.f),
                      std::trunc(std::min(.8f+.7f*p0+.5f*p1,1.f)*128.f),
                      std::trunc(std::min(.8f+.5f*p0+.8f*p1,1.f)*128.f),128.f};
          } else if (!rampa) {
            // CMN 327/0: las partes sin luz toman la constante de +30.
            for (int h = 0; h < 4; ++h)
              v.rgba[h] = float(((a.gs_b2_color >> (8*h)) & 255) * 128 / 255);
          }
        }
        if (std::all_of(std::begin(tr.v), std::end(tr.v), [](const auto& v) {
              return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.d) && std::isfinite(v.u) && std::isfinite(v.v);
            })) S.Recortar(tr,fx,fy);
      }
      const auto tipo = rampa ? Cuerpo::Rampa : Cuerpo::Base;
      for (size_t t = inicio; t < S.tris.size(); ++t) DibujarPAL(S,S.tris[t],1,tipo,true,z24);
      S.tris.resize(inicio);
      if (rampa) ++rampas;
    }
    j = fin;
  }
  // Contorno PS2: cuerpo y bigotes (se pintan luego encima, asi que solo queda visible el borde).
  Contorno(S,cam,m,pos,fx,fy,z24);
  for (int l = 0; g_hige && l < 2; ++l) Contorno(S,cam,g_hige[l],pos,fx,fy,z24);
  static const bool dicho = [rampas] { REXLOG_INFO("dbz3 b2 Shenron: cuerpo PAL, {} partes con rampa GS 2",rampas); return true; }();
  (void)dicho;
  return true;
}

bool Poner(raster::Superficie& S, const ps2::Camara& cam, const ps2::Malla& m, const std::vector<Imagen>& imgs,
           const ps2::V3& pos, const ps2::V3& quitado, float fx, float fy, bool efecto = false,
           bool sitio = false, bool rgbaq_sitio = false, bool con_bolas = false, bool orden_sitio_pal = false) {
  // Sonda B2-24: 328/0 tiene tres partes en cola y una base opaca. Aislar
  // la base sin cambiar material, orden, cámara ni el pase del cuerpo.
  const char* capas = sitio && REXCVAR_GET(dbz3_b2_shenron_sitio_anim) ?
      std::getenv("DBZ3_TEST_SHEN_SITIO_CAPAS") : nullptr;
  const bool solo_domo = capas && std::strcmp(capas, "domo") == 0;
  const auto vista = [&](const ps2::V3& p, int i) {
    return cam.m[i]*p.x+cam.m[4+i]*p.y+cam.m[8+i]*p.z+cam.m[12+i];
  };
  size_t j = 0;
  while (j < m.tris.size()) {
    const auto& parte = m.tris[j];
    const auto flags = parte.b1_flags;
    const raster::Material mat{flags, parte.b1_alpha, parte.b1_clamp};
    if (solo_domo && mat.cola()) {
      while (j < m.tris.size() && m.tris[j].parte == parte.parte) ++j;
      continue;
    }
    // PERFIL 328/0 y 328/7, TEST_1=5040A (GEQUAL sin alpha test), un pase,
    // ABE coincide con cola para todos los vtypes medidos. No extrapolar a otros AMO.
    switch (flags) {
      case 0x190: case 0x1b4: case 0x36: case 0x80000836: case 0x800009b4: case 0x800009fd: break;
      case 0x134: case 0x80000812: case 0x80000910: case 0x80000934: case 0x80400836:
        if (!efecto) return false;
        break;
      default: return false;
    }
    if (mat.alpha != 0x44 && mat.alpha != 0x48) return false;
    if ((mat.clamp & 3) > 1 || ((mat.clamp >> 2) & 3) > 1) return false;
    // PRUEBA (DBZ3_TEST_Z22_SIN="2,3"): no pintar las partes con esas texturas (aislar capas)
    const char* sin = sitio ? nullptr : std::getenv("DBZ3_TEST_Z22_SIN_EN_BOLAS");
    if (!sin) sin = std::getenv("DBZ3_TEST_Z22_SIN");
    // PRUEBA (DBZ3_TEST_Z22_SIN_HUESO=N): no pintar las partes del hueso N de las Bolas (aislar una capa)
    static const int sin_hueso = std::getenv("DBZ3_TEST_Z22_SIN_HUESO") ? std::atoi(std::getenv("DBZ3_TEST_Z22_SIN_HUESO")) : -1;
    if (!sitio && sin_hueso >= 0 && parte.hueso[0] == sin_hueso) {
      while (j < m.tris.size() && m.tris[j].parte == parte.parte) ++j;
      continue;
    }
    if (sin && parte.tex >= 0 && parte.tex <= 9 && std::strchr(sin, '0' + parte.tex)) {
      while (j < m.tris.size() && m.tris[j].parte == parte.parte) ++j;
      continue;
    }
    const Imagen* im = nullptr;
    if (flags & 4) {
      if (parte.tex < 0 || size_t(parte.tex) >= imgs.size() || !imgs[size_t(parte.tex)]) return false;
      im = &imgs[size_t(parte.tex)];
    }
    const size_t ini = S.tris.size();
    do {
      const auto& t = m.tris[j++];
      raster::Tri tr;
      tr.mat = mat;
      tr.imagen = im;
      tr.parte = parte.hueso[0] * 1000 + parte.parte % 1000;   // diagnostico (DBZ3_TEST_Z22_PIXEL): hueso*1000+parte
      bool valido = true;
      for (int k = 0; k < 3; ++k) {
        const ps2::V3 p{t.p[k].x + pos.x, t.p[k].y + pos.y, t.p[k].z + pos.z};
        auto& v = tr.v[k];
        // vtype 0x40 con normales (bit 1): UV de entorno desde la normal en vista (historia_b1_materiales.py,
        // FUN_001479a0: "las normales existen solo para UV de entorno"). La cupula 0x800009FD lo lleva: con las UV
        // guardadas toda la bola recibia el centro brillante de la textura y salia blanca.
        ImVec2 uv = t.uv[k];
        if ((flags & 0x41) == 0x41) {
          const ps2::V3& nm = t.n[k];
          const float nx = cam.m[0]*nm.x+cam.m[4]*nm.y+cam.m[8]*nm.z, ny = cam.m[1]*nm.x+cam.m[5]*nm.y+cam.m[9]*nm.z;
          uv = {0.5f + 0.5f*nx, 0.5f - 0.5f*ny};
        }
        v = {vista(p,0), vista(p,1), -vista(p,2), uv.x, uv.y, {}};
        valido &= std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.d) && std::isfinite(v.u) && std::isfinite(v.v);
        // Los materiales con RGBA por vértice de 328/0 tienen constante blanca.
        const ImU32 c = (flags & 2) ? t.col[k] : t.gs_b2_color;
        for (int h = 0; h < 4; ++h) {
          const uint32_t b = (c >> (8*h)) & 255;
          // 328/11: 0x80000812 no lleva textura. Sin TME el RGB va
          // directamente al framebuffer; con TME la unidad es 128.
          const uint32_t unidad = efecto && h < 3 && !(flags & 0x20) ? 255 : 128;
          v.rgba[h] = float(rgbaq_sitio ? (b * unidad / 255) : b);
        }
      }
      if (valido) S.Recortar(tr,fx,fy);
    } while (j < m.tris.size() && m.tris[j].parte == parte.parte);
    if (ini == S.tris.size()) continue;
    // =1: hueso 8 (brillo de una bola); =N>1: hueso N (35 = velo del suelo)
    static const int sonda22 = [] { const char* e = std::getenv("DBZ3_TEST_Z22_SONDA_DISCO"); return !e ? -1 : std::atoi(e) > 1 ? std::atoi(e) : 8; }();
    if (sonda22 >= 0 && !sitio && parte.hueso[0] == sonda22) {
      g_s22.ini = ini;
      static int n = 0;
      if (n++ % 120 == 0) {
        float lo[4] = {1e9f, 1e9f, 1e9f, 1e9f}, hi[4] = {-1e9f, -1e9f, -1e9f, -1e9f};
        for (size_t t = ini; t < S.tris.size(); ++t)
          for (const auto& v : S.tris[t].v) {
            const float q[4] = {v.x, v.y, v.u / v.d, v.v / v.d};
            for (int k = 0; k < 4; ++k) lo[k] = std::min(lo[k], q[k]), hi[k] = std::max(hi[k], q[k]);
          }
        const auto& v0 = S.tris[ini].v[0];
        REXLOG_INFO("dbz3 b2 #22 sonda brillo: flags={:08X} alpha={:X} clamp={:X} tex={} {}x{} tris={} XY=[{:.1f},{:.1f}]-[{:.1f},{:.1f}] "
                    "UV=[{:.3f},{:.3f}]-[{:.3f},{:.3f}] rgba0=({:.0f},{:.0f},{:.0f},{:.0f}) d0={:.5f} radio={:.2f}",
                    flags, uint64_t(mat.alpha), mat.clamp, parte.tex, im ? im->w : 0, im ? im->h : 0, S.tris.size() - ini,
                    lo[0], lo[1], hi[0], hi[1], lo[2], lo[3], hi[2], hi[3], v0.rgba[0], v0.rgba[1], v0.rgba[2], v0.rgba[3], v0.d,
                    parte.b1_radio);
        if (im && im->w > 0) {   // perfil radial de la textura (fila central): RGBA cada 1/8
          std::string perf;
          const int y = im->h / 2;
          for (int k = 0; k <= 8; ++k) {
            const int x = std::min(im->w - 1, k * im->w / 8);
            const uint8_t* p = &im->rgba[4 * (size_t(y) * im->w + x)];
            perf += fmt::format(" {}:({},{},{},{})", x, p[0], p[1], p[2], p[3]);
          }
          REXLOG_INFO("dbz3 b2 #22 sonda brillo textura fila {}:{}", y, perf);
        }
      }
    }
    // Centro en mundo animado, antes del recentrado x/z de Posar. El radio
    // no se multiplica por la escala del hueso: EU1394A0 lee part+0x1C.
    const auto c = parte.b1_centro;
    float z = vista({c.x + pos.x - quitado.x, c.y + pos.y, c.z + pos.z - quitado.z},2);
    // B2-22: FUN_001394A0 ordena las partes en cola por (z de la vista PAL + radio) * 1000 con la z hacia delante (vista
    // 0x37BB10: z > 0 delante) y FUN_0012F0xx las emite de mayor a menor: lejos primero. Aqui vista(.,2) es -profundidad;
    // para las Bolas se usa la profundidad (traza SOL3/opusb2t_orden_bolas.py desde el p2s 20835: hueso 35 (r 14,1), las 14
    // cupulas (r 3,02) y los 7 brillos (r 1,41), en ese orden). El sitio (ya validado) no cambia.
    // A_B2_22: con Bolas, el sitio entra en la misma lista y con la misma clave (FUN_001394A0 es una sola funcion para los dos
    // modelos). Asi las baldosas translucidas (80000836, radio 0) caen entre las cupulas y los brillos 0x48, como en la toma
    // GS PAL 20835 (velo, cupulas, baldosas, brillos); con -profundidad iban al final y tapaban el halo de los brillos.
    // B2-24: fuera de Bolas el sitio conservaba el signo histórico de HD.
    // En el GS 21795 el pase gris 120 precede al 128 (83 y 81 prims).
    // Probar la misma clave de 1394A0 solo en la cola del sitio nocturno.
    if (((!sitio || con_bolas) && REXCVAR_GET(dbz3_b2_shenron_bolas_suma)) ||
        (orden_sitio_pal && mat.cola())) z = -z;
    const float clave = std::trunc((z + parte.b1_radio)*1000.0f);
    if (!std::isfinite(clave)) return false;
    static const bool lista22 = std::getenv("DBZ3_TEST_Z22_PIXEL") != nullptr;
    if (lista22 && (con_bolas || !sitio)) {
      static int n = 0;
      if (n++ < 80)
        REXLOG_INFO("dbz3 b2 #22 parte {} parte={} hueso={} flags={:08X} alpha={:X} pase={} z={:.3f} radio={:.3f} clave={:.0f}",
                    sitio ? "SITIO" : "BOLAS", parte.parte, parte.hueso[0], flags, uint64_t(mat.alpha), mat.cola() ? 2 : 1,
                    z, parte.b1_radio, clave);
    }
    S.orden.push_back({ini, S.tris.size(), clave, mat.cola() ? 2 : 1});
  }
  return true;
}

bool Pintar(ImDrawList* dl, const ps2::Camara& cam, const ps2::Malla& sitio, const ps2::Modelo& mod_sitio,
            const ps2::V3& pos_sitio, const ps2::V3& quitado_sitio, const ps2::Malla& bolas,
            const ps2::Modelo* mod_bolas, const ps2::V3& pos_bolas, bool efecto = false,
            const ps2::Malla* cuerpo = nullptr, const std::vector<Imagen>* tex_cuerpo = nullptr) {
  auto* dr = dbz3::launcher::PreviewDrawer();
  if (!dr || !sitio || (mod_bolas && (!bolas || !mod_bolas->esq)) || !cam.ok || !(cam.h.x > 0 && cam.h.y > 0)) return false;
  static raster::Superficie S;
  S.Empezar();
  const bool rgbaq_sitio = REXCVAR_GET(dbz3_b2_shenron_sitio_anim) && REXCVAR_GET(dbz3_b2_shenron_sitio_rgbaq);
  // Conservar encuadre de Camara::P; sólo cambia dónde se resuelve color/Z.
  const float fy = cam.Foco() * (raster::H * 0.5f / cam.h.y), fx = cam.Foco() * (raster::W * 0.5f / cam.h.x) * (cam.foco_x > 0 ? cam.foco_x / cam.foco_y : 1.0f);
  // El cuerpo no reemplaza el sitio. También con la rampa activa, las
  // nubes se ordenan en su cola tras el pase opaco del dragón (1394A0).
  const bool orden_sitio_pal = rgbaq_sitio && !mod_bolas && REXCVAR_GET(dbz3_b2_shenron_nubes_orden_pal);
  if (!Poner(S, cam, sitio, mod_sitio.tex, pos_sitio, quitado_sitio, fx, fy,
             false, true, rgbaq_sitio, mod_bolas != nullptr, orden_sitio_pal)) return false;
  const size_t fin_sitio = S.tris.size();
  if ((mod_bolas && !Poner(S, cam, bolas, mod_bolas->tex, pos_bolas, mod_bolas->esq->centro, fx, fy, efecto, false, efecto)) ||
      S.tris.empty()) return false;
  if (rgbaq_sitio && fin_sitio) {
    static const bool dicho = [] { REXLOG_INFO("sol9b2: sitio RGBAQ VU1/GS"); return true; }();
    (void)dicho;
  }
  // Mantener la misma representación de Z en todos los escritores del
  // buffer, tambien al intercalar el cuerpo y su rampa entre suelo y nubes.
  const bool z24_sitio = rgbaq_sitio && !mod_bolas && fin_sitio &&
                        REXCVAR_GET(dbz3_b2_shenron_sitio_z24);
  static const bool sonda_uvz = std::getenv("DBZ3_TEST_SHEN_SITIO_UVZ") != nullptr;
  SondaSitioPixel pixel{};
  if (rgbaq_sitio && sonda_uvz) {
    static int muestras = 0;
    static float ultimo_fov = 0.f;
    if (muestras < 4 && (!muestras || std::abs(ultimo_fov - cam.fov) > .005f)) {
      ++muestras;
      ultimo_fov = cam.fov;
      // Centros de los recortes 320x240 de la lámina; comparar ST/Q y Z
      // antes de mirar RGB, sin depender de cuánto recortó cada pipeline.
      const float x = raster::W * (muestras == 1 ? 117.f : 118.f) / 320.f;
      const float y = raster::H * (muestras == 1 ? 116.f : 209.f) / 240.f;
      if (!mod_bolas) pixel = {muestras, int(x), int(y)};
      const auto borde = [](const auto& a, const auto& b, float x, float y) {
        return (b.x-a.x)*(y-a.y) - (b.y-a.y)*(x-a.x);
      };
      for (const auto& p : S.orden) {
        if (p.fin > fin_sitio) continue;
        std::array<float, 7> lo, hi;
        lo.fill(std::numeric_limits<float>::max()); hi.fill(-std::numeric_limits<float>::max());
        for (size_t t = p.primero; t < p.fin; ++t) {
          const auto& tri = S.tris[t];
          for (const auto& v : tri.v) {
            const std::array<float, 7> vals{v.x, v.y, v.d, v.u / v.d, v.v / v.d, ZSitio(v.d), v.rgba[3]};
            for (size_t k = 0; k < vals.size(); ++k) {
              lo[k] = std::min(lo[k], vals[k]);
              hi[k] = std::max(hi[k], vals[k]);
            }
          }
          const auto& [a,b,c] = tri.v;
          const float area = borde(a,b,c.x,c.y);
          if (std::abs(area) <= 1e-6f) continue;
          const float wa = borde(b,c,x,y) / area, wb = borde(c,a,x,y) / area, wc = borde(a,b,x,y) / area;
          if (wa < 0.f || wb < 0.f || wc < 0.f) continue;
          const float q = wa*a.d + wb*b.d + wc*c.d;
          REXLOG_INFO("sol10b2 sitio pixel toma={} pase={} tex={} Q={:.9f} UV={:.6f},{:.6f} Z={:.0f} RGB={:.2f},{:.2f},{:.2f}",
                      muestras, p.pase, tri.imagen ? tri.imagen->w : 0, q,
                      (wa*a.u+wb*b.u+wc*c.u)/q, (wa*a.v+wb*b.v+wc*c.v)/q, ZSitio(q),
                      wa*a.rgba[0]+wb*b.rgba[0]+wc*c.rgba[0], wa*a.rgba[1]+wb*b.rgba[1]+wc*c.rgba[1],
                      wa*a.rgba[2]+wb*b.rgba[2]+wc*c.rgba[2]);
        }
        const auto* im = S.tris[p.primero].imagen;
        REXLOG_INFO("sol10b2 sitio UVZ toma={} Z24={} pase={} tex={}x{} tris={} XY=[{:.3f},{:.3f}]/[{:.3f},{:.3f}] Q=[{:.9f},{:.9f}] U=[{:.6f},{:.6f}] V=[{:.6f},{:.6f}] Z=[{:.0f},{:.0f}] A=[{:.2f},{:.2f}] fxy=[{:.3f},{:.3f}]",
                    muestras, z24_sitio, p.pase, im ? im->w : 0, im ? im->h : 0, p.fin-p.primero,
                    lo[0], hi[0], lo[1], hi[1], lo[2], hi[2], lo[3], hi[3], lo[4], hi[4], lo[5], hi[5], lo[6], hi[6], fx, fy);
      }
    }
  }

  const auto cola = std::stable_partition(S.orden.begin(), S.orden.end(), [](const auto& p) { return p.pase == 1; });
  // EU12EC00: máximo estricto, intercambio; igual orden incluso en empates.
  for (auto i = cola; i != S.orden.end(); ++i)
    std::iter_swap(i, std::max_element(i, S.orden.end(), [](const auto& a, const auto& b) { return a.z < b.z; }));
  static int cuadro_diag=0;
  if (mod_bolas && !cuerpo && dbz3::dibdiag::Elegido("bolas-pal",cuadro_diag)) {
    dbz3::dibdiag::Inicio("bolas-pal",cuadro_diag,S.W,raster::H);
    int n=0;
    for(const auto& p:S.orden) {
      const bool es_sitio=p.primero<fin_sitio;
      const auto* im=S.tris[p.primero].imagen;
      const auto& imgs=es_sitio?mod_sitio.tex:mod_bolas->tex;
      dbz3::dibdiag::Parte(n++,S,p,es_sitio?"sitio":"bolas",es_sitio&&rgbaq_sitio?128.f:255.f,im?int(im-imgs.data()):-1);
    }
    dbz3::dibdiag::Fin(n);
  }
  // B2-22 (A_B2_22, sonda DBZ3_TEST_Z22_PIXEL): la Q HD del fondo opaco del sitio junto a las bolas es 0,00027 (z PAL ~420-460),
  // igual que la toma GS. La Z no era: el halo lo tapaban las baldosas translucidas pintadas despues de los brillos (orden).
  // PRUEBA B2-22 (DBZ3_TEST_Z22_PIXEL="x,y;x,y", raster 640x448): por cada pixel, en orden de dibujo, cada triangulo
  // que lo cubre: sitio/bolas, pase, hueso*1000+parte, flags, textura, clave, Q, Z usada y Z del buffer antes.
  static const std::vector<std::pair<int,int>> pix22 = [] {
    std::vector<std::pair<int,int>> v;
    if (const char* e = std::getenv("DBZ3_TEST_Z22_PIXEL"))
      for (const char* p = e; *p;) { int x, y, n = 0; if (std::sscanf(p, "%d,%d%n", &x, &y, &n) != 2) break; v.push_back({x, y}); p += n; if (*p == ';') ++p; }
    return v;
  }();
  static int llamadas22 = 0;
  const bool log22 = mod_bolas && !pix22.empty() && ++llamadas22 == 200;
  int paso22 = 0;
  const auto sonda_pix = [&](const raster::Parte& p) {
    if (!log22) return;
    ++paso22;
    for (const auto& [px, py] : pix22)
      for (size_t i = p.primero; i < p.fin; ++i) {
        const auto& [a, b, c] = S.tris[i].v;
        const auto borde = [](const auto& p, const auto& q, float x, float y) { return (q.x-p.x)*(y-p.y) - (q.y-p.y)*(x-p.x); };
        const float area = borde(a, b, c.x, c.y), x = px + .5f, y = py + .5f;
        if (std::abs(area) <= 1e-6f) continue;
        const float wa = borde(b, c, x, y) / area, wb = borde(c, a, x, y) / area, wc = borde(a, b, x, y) / area;
        if (wa < 0.f || wb < 0.f || wc < 0.f) continue;
        const float q = wa*a.d + wb*b.d + wc*c.d;
        const float zu = z24_sitio ? std::trunc(ZSitio(a.d) + wb*(ZSitio(b.d)-ZSitio(a.d)) + wc*(ZSitio(c.d)-ZSitio(a.d))) : q;
        const float zb = S.profundidad[size_t(py) * S.W + px];
        const auto* im = S.tris[i].imagen;
        REXLOG_INFO("dbz3 b2 #22 pixel ({},{}) paso={} {} pase={} parte={} flags={:08X} alpha={:X} tex={}x{} clave={:.0f} Q={:.7f} zPAL={:.0f} Zusada={:.7f} Zbuf={:.7f} {}",
                    px, py, paso22, i < fin_sitio ? "SITIO" : "BOLAS", p.pase, S.tris[i].parte, S.tris[i].mat.flags,
                    uint64_t(S.tris[i].mat.alpha), im ? im->w : 0, im ? im->h : 0, p.z, q, ZSitio(q), zu, zb,
                    zu < zb ? "RECHAZA" : (p.pase == 2 ? "pinta(ZMSK)" : "pinta+Z"));
        break;
      }
  };
  const bool uv4 = rgbaq_sitio && !mod_bolas && REXCVAR_GET(dbz3_b2_shenron_sitio_uv4);
  if (uv4) {
    static const bool dicho = [] { REXLOG_INFO("dbz3 b2 cielo: filtro GS UV4"); return true; }();
    (void)dicho;
  }
  const auto dibujar = [&](size_t i, int pase) {
    const bool sitio = i < fin_sitio;
    const auto tipo = sitio ? (uv4 ? Cuerpo::SitioUV4 : Cuerpo::No) : (efecto ? Cuerpo::Luz : Cuerpo::No);
    DibujarPAL(S, S.tris[i], pase, tipo,
               sitio ? rgbaq_sitio : efecto, z24_sitio, sitio && pixel.toma ? &pixel : nullptr);
  };
  for (auto it = S.orden.begin(); it != cola; ++it) {
    sonda_pix(*it);
    for (size_t i = it->primero; i < it->fin; ++i) dibujar(i,it->pase);
  }
  if (cuerpo && (!tex_cuerpo || !PonerCuerpo(S,cam,*cuerpo,*tex_cuerpo,pos_sitio,fx,fy,z24_sitio))) return false;
  for (auto it = cola; it != S.orden.end(); ++it) {
    const auto& p = *it;
    g_s22.on = mod_bolas && p.primero == g_s22.ini;
    sonda_pix(p);
    for (size_t i = p.primero; i < p.fin; ++i) dibujar(i,p.pase);  // GEQUAL; ZMSK=1 en pase 2.
    if (g_s22.on) {
      g_s22.on = false;
      static int n = 0;
      if (n++ % 120 == 0 && g_s22.pint)
        REXLOG_INFO("dbz3 b2 #22 sonda brillo pixeles: cubiertos={} rechazados_z={} pintados={} alfa_media={:.1f} fuente_media=({:.1f},{:.1f},{:.1f})",
                    g_s22.cub, g_s22.zrech, g_s22.pint, g_s22.alfa / g_s22.pint, g_s22.src[0] / g_s22.pint,
                    g_s22.src[1] / g_s22.pint, g_s22.src[2] / g_s22.pint);
      g_s22 = {};
    }
  }

  auto t = dr->CreateTexture(raster::W, raster::H, rex::ui::ImmediateTextureFilter::kLinear, false,
                             reinterpret_cast<const uint8_t*>(S.rgba.data()));
  if (!t) return false;
  static std::array<std::unique_ptr<rex::ui::ImmediateTexture>, 3> tex;
  static size_t idx = 0;
  idx = (idx + 1) % tex.size();   // rueda de video_sfd.cpp: la textura previa puede seguir en GPU
  tex[idx] = std::move(t);
  dl->AddImage(reinterpret_cast<ImTextureID>(tex[idx].get()), {cam.c.x - cam.h.x, cam.c.y - cam.h.y},
               {cam.c.x + cam.h.x, cam.c.y + cam.h.y});
  static bool dicho = false;
  static bool dicho_luz = false, dicho_sitio = false;
  if (efecto && !dicho_luz) {
    dicho_luz = true;
    REXLOG_INFO("dbz3 b2 Shenron: mezcla PAL por parte de la columna de luz");
  }
  if (!mod_bolas && !dicho_sitio) {
    dicho_sitio = true;
    REXLOG_INFO("dbz3 b2 Shenron: sitio nocturno con profundidad PAL");
  }
  if (mod_bolas && !efecto && !dicho) {
    dicho = true;
    REXLOG_INFO("dbz3 b2 #22: Z local Bolas PAL; {} opacas, {} translucidas, {} triangulos recortados",
                cola - S.orden.begin(), S.orden.end() - cola, S.tris.size());
  }
  return true;
}
}  // namespace bolas22

// Camara de la escena: #AMC del hijo 18 (5 clips: 420 Bolas, 360 subida con la luz, 290 y 240 Shenron, 2 final), que el
// #SPX 329 encadena con 0x50 (FUN_0022b070 -> FUN_0012c370) en su hilo 2: clip 0 en el cuadro 1, 1 en 421, espera 100,
// 2 en 881, 3 en 1171 y 4 en 1411. Claves {cuadro, ojo xyz} / {cuadro, objetivo xyz} / {cuadro, fov rad}, como el lector
// de pasarela.cpp (LeerCamaraCruda).
struct ClipCam {
  std::vector<std::array<float, 4>> ojo, obj;
  std::vector<std::array<float, 2>> fov, giro;   // giro: pista 2 (solo la lee la tarjeta B2-20)
  int nf = 0;
};
std::vector<ClipCam> g_shen_cam;

// EU 22B070 arranca en cero; 22AC40 suma 1,2 por campo hasta superar nf-1.
// kIni enumera desde 1, los plazos del hilo desde 0: 880/1170/1410 corresponden
// a los campos 734/975/1175. En el bucle de dos claves 1,2 > 1: vuelve a cero.
float CampoShenPal(float segundos) {
  // 811/50 multiplicado de nuevo por 50 en float queda por debajo de 811.
  const float cercano = std::round(segundos * 50.0f);
  return segundos < cercano / 50.0f ? cercano - 1.0f : cercano;
}

// Suma positiva del EE con truncamiento hacia cero. Una multiplicación por
// el número de campos adelanta el corte de 420 y cambia la fase de las UV.
float SumaShenEE(float a, float b) {
  const double v = double(a) + double(b);
  const float r = float(v);
  return double(r) > v ? std::nextafter(r, 0.f) : r;
}
float TiempoShenEE(int campos) {
  static const auto reloj = [] {
    std::array<float, 1501> t{};
    for (size_t i = 1; i < t.size(); ++i) t[i] = SumaShenEE(t[i-1], 1.2f);
    return t;
  }();
  return reloj[size_t(std::clamp(campos, 0, int(reloj.size())-1))];
}
// 226100 llama inmediatamente a 225FA0 y luego una vez por campo. RAM
// 6A0170/74: 24 sumas en 21075, 151 al terminar (21795 y 22035).
std::array<float,2> UVLuzShen(int campo) {
  static const auto uv = [] {
    std::array<std::array<float,2>,152> tabla{};
    for (size_t i = 1; i < tabla.size(); ++i) {
      for (int j = 0; j < 2; ++j) {
        float v = SumaShenEE(tabla[i-1][j], j ? .01f : .1f);
        tabla[i][j] = v >= 1.f ? v-1.f : v;
      }
    }
    return tabla;
  }();
  return uv[size_t(std::clamp(campo-350,0,151))];
}

// En el último plano el decorado cicla cada dos claves. El controlador
// resta el periodo tras cada avance (22035, +424 = 0.80000758).
float BucleSitioShenEE(int campos, int nf) {
  if (nf <= 1) return 0.f;
  float v = 0.f;
  for (int i = 0; i < std::min(campos, 1500); ++i) {
    v = SumaShenEE(v, 1.2f);
    if (v >= float(nf)) v -= float(nf);
  }
  return v;
}
float CuadroCamaraShenPal(float campo, int inicio, int nf) {
  if (nf <= 1) return 0.0f;
  const int primero = inicio == 421 ? 351 : inicio == 1 ? 1 : ((inicio - 1) * 5 + 5) / 6;
  return TiempoShenEE(std::clamp(int(campo) - primero, 0, int(float(nf - 1) / 1.2f)));
}

// Ranuras 3D del #SPX 329 (tabla 0x66CD90, 0x1100 por ranura): la ranura = el id del hijo en la cabecera del #AMB 328
// ({desplazamiento, tamano, tipo, id}): 0 sitio (hijos 0-6), 5 Bolas (7 #AMO, 8 #AMT, 9 #AMM, 10 #AMP), 6 luz (11 #AMO,
// 12 #AMT: sol, rayos, destello, estrias y la textura del haz; 13 #AMM; 14 #AMP), 7 hierba (15-17). Builtins (tabla
// 0x379640, despacho FUN_0014c740 caso 7, descompilados con DecompEn.java): 0x3A = FUN_0022cd90 y 0x33 = FUN_0022d3d0
// ponen la animacion de la ranura, 0x30 = FUN_0022e430 su actualizador, 0x36/0x37 = FUN_0022d000/0022cfb0 sus campos
// +0x10b4..0x10bc; 0xF0 = FUN_00226100 desplaza el UV de la ranura que lo pide (u +0,1 y v +0,01 por cuadro, 180 cuadros).
bool g_shen_cargado = false;
// PUL-B2 (dbz3_b2_fx_nativo): sonido de la escena. El #SPX 329 carga en el cuadro 1 el cuerpo VAG CMN 321 (0x15D), el
// indice HD CMN 322 (0x15C) y la secuencia SCEI CMN 323 (0x15B), y los pasa al IOP con 0xC6 (FUN_00227F60, banco) y 0xC5
// (FUN_002281F0 -> FUN_00147110, RPC 0x11, secuencia); ninguna otra orden del guion toca el sonido. Se sintetiza con el
// reproductor SEQ/VAG de IW (iw_midi.h, sin cambios): 4 notas tecla 60 (programas 0-3 = VAG 0-3, 22050 Hz) en los cuadros
// 4, 196, 292, 364 y 759 (480 PPQ, tempo 800000 us), 17,7 s a 48 kHz.
std::vector<int16_t> g_shen_son;
uint8_t g_shen_son_rutas = 3;
ps2::Modelo g_shen_hige[2];   // bigotes izquierdo/derecho: CMN 327 hijos 2/3 (#AMO LHIGE/RHIGE de 13 huesos, textura 0 del hijo 1)
ps2::Anim g_shen_hige_anim[2][3];   // sus animaciones: CMN 328 hijos 4 (izq.) y 5 (der.), 290/240/400 cuadros
ps2::Anim g_shen_anim[3];   // anims 0/1/2 del #AMM de CMN 328 hijo 3
int g_shen = 0;   // 0 "Te concedere un deseo", 1 la lista, 2 "Si, eso es aceptable", 3 "Ahora debo irme..."
// Deseo -> capsula de B3 (por nombre: SkillList.dson). Orden de la lista: 540 #0-5 (portal, trajes de Bulma 2-6), 539 #0-4
// (Fusion <Tiencha>, Pothala <Vegetto>(Vegeta), Pothala <Gokutan>(Goku), Pothala <Gokutan>(Mr. Satan), Pothala
// <Kibitoshin>), 538 #0-28 ("Avance" de cada personaje). Solo Pothala <Vegetto>(Vegeta) tiene equivalente: la 192
// (Potara <Vegito> de Vegeta). Sin equivalente en B3: Tiencha, Gokutan, Kibitoshin, los trajes de Bulma (no es
// luchadora en B3) y los 29 "Avance" (B3 no tiene esas capsulas).
// SHENRON §3.3: la tabla de recompensas vive en res/datos/b2_deseos_recompensa.toml (lector generico de datos.h).
// Solo el deseo 7 (Pothala <Vegeta>) -> capsula 192 esta acreditado; el resto queda a 0 (sin equivalente en B3, NO CONFIRMADO).
int DeseoB3(int k) {
  return int(dbz3::datos::Num("b2_deseos_recompensa", ("deseo.capsula_b3." + std::to_string(k)).c_str(), k == 7 ? 192 : 0));
}
// Sorteo de los deseos (FUN_0029b120, b2.c:242316-242425; relleno de las bolsas en LAB_0029b4b0, sin funcion en Ghidra).
// Tablas del ELF EU {bandera, requisitos, textura}: 0x37A560 (540: portal y trajes de Bulma, encadenados), 0x37A220 (538:
// "Avance" k = bandera 314+k, pide 461+k) y 0x37A4E0 (539). Las banderas son bytes de la partida (save+0x984+bandera); el
// port conserva tablero_b2_dw<id> de partidas anteriores. Los requisitos 461..489,
// 253 y 220 usan el inventario comun de la Nave, incluidos los personajes iniciales.
struct DeseoB2 { int bandera, req[3], nreq; };
const DeseoB2 kDeseos540[6] = {{503, {0}, 0}, {505, {503}, 1}, {506, {505}, 1}, {507, {506}, 1}, {508, {507}, 1}, {509, {508}, 1}};
const DeseoB2 kDeseos539[5] = {{237, {323, 324, 220}, 3}, {266, {318, 253}, 2}, {279, {314, 253}, 2}, {290, {326, 253}, 2},
                               {301, {328, 253}, 2}};
bool DwBandera(int f) {
  const bool requisito = (f >= 461 && f <= 489) || f == 253 || f == 220;
  if (requisito && REXCVAR_GET(dbz3_b2_requisitos_inventario)) {
    const int n = dbz3::pasarela::nave::CapsulaNueva(f) ? 0 : 1;
    REXLOG_INFO("dbz3 tablero b2: B2-P16: requisito {} desde el inventario: {} capsula(s)", f, n);
    return n > 0;
  }
  if (f == 503 && LeerProgreso("tablero_b2_nave", 0) > 0) return true;   // portal ya pedido antes de este sorteo: se conserva
  if (LeerProgreso("tablero_b2_dw" + std::to_string(f), 0) > 0) return true;
  return !requisito && !dbz3::pasarela::nave::CapsulaNueva(f);
}
int DeseoBandera(int k) { return k < 6 ? kDeseos540[k].bandera : k < 11 ? kDeseos539[k - 6].bandera : 314 + (k - 11); }
std::vector<int> g_filas;   // filas de la lista: indice de g_tdeseos (540 #0-5, 539 #0-4 en 6-10, 538 #0-28 en 11-39)
void SortearDeseos() {
  // FUN_00124ea8 (b2.c:242349): generador DISTINTO del LFSR de Bolas; no usar B2Rng.
  // La semilla original es NO CONFIRMADA; DBZ3_TEST_B2_DESEO_RNG solo fija la semilla para repetir capturas.
  static const uint64_t s0 = [] {
    if (const char* e = std::getenv("DBZ3_TEST_B2_DESEO_RNG")) return uint64_t(std::strtoull(e, nullptr, 0));
    return uint64_t(std::chrono::steady_clock::now().time_since_epoch().count());
  }();
  static uint64_t s = s0;
  auto rnd = [] { s = s * 0x5851F42D4C957F2Dull + 1; return int((s >> 32) & 0x7FFFFFFF); };   // FUN_00124ea8
  auto cumple = [](const DeseoB2& d) {
    for (int r = 0; r < d.nreq; ++r)
      if (!DwBandera(d.req[r])) return false;
    return true;
  };
  int fija = -1, cand0 = 0;
  std::vector<int> c1, ok1, c2, ok2;   // 1 = 538, 2 = 539: candidatas (sin conceder) y con requisitos
  for (int i = 0; i < 6; ++i)
    if (!DwBandera(kDeseos540[i].bandera)) {
      ++cand0;
      if (fija < 0 && cumple(kDeseos540[i])) fija = i;
    }
  for (int k = 0; k < 29; ++k)
    if (!DwBandera(314 + k)) {
      c1.push_back(11 + k);
      if (DwBandera(461 + k)) ok1.push_back(11 + k);
    }
  for (int i = 0; i < 5; ++i)
    if (!DwBandera(kDeseos539[i].bandera)) {
      c2.push_back(6 + i);
      if (cumple(kDeseos539[i])) ok2.push_back(6 + i);
    }
  g_filas.clear();
  if (cand0 > 0 && fija >= 0) g_filas.push_back(fija);
  auto sacar = [&](std::vector<int>& v) {   // pool[i] = ultimo y c-- (FUN_0029b120)
    const int i = rnd() % int(v.size());
    g_filas.push_back(v[size_t(i)]);
    v[size_t(i)] = v.back();
    v.pop_back();
  };
  if (!ok1.empty())
    for (int k = ok2.empty() && ok1.size() > 1 ? 2 : 1; k > 0; --k) sacar(ok1);
  if (!ok2.empty())
    for (int k = g_filas.size() < 3 && ok1.empty() && ok2.size() > 1 ? 2 : 1; k > 0; --k) sacar(ok2);
  if (g_filas.size() < 3 && fija < 0 && (!ok1.empty() || !ok2.empty())) {   // una mas sin quitarla de su bolsa
    const auto& v = !c1.empty() ? ok1 : ok2;
    if (!v.empty()) g_filas.push_back(v[size_t(rnd() % int(v.size()))]);
  }
  if (g_filas.empty() && (!c2.empty() || !c1.empty())) {   // ninguna cumple: se ofrece una candidata al azar
    const auto& v = c1.empty() ? c2 : c1;
    g_filas.push_back(v[size_t(rnd() % int(v.size()))]);
  }
  if (g_filas.size() > 3) g_filas.resize(3);
  std::string s2;
  for (int f : g_filas) s2 += " " + std::to_string(f);
  REXLOG_INFO("dbz3 tablero b2: Shenron: sorteo de {} deseos:{}", g_filas.size(), s2);
}
void DarCapsulaB3(int c, bool solo_si_falta) {   // inventario de capsulas de la partida (u8 por ID en 0x824BA110 + 0x2AFE9; hasta 9)
  uint8_t* base = rex::Runtime::instance() ? rex::Runtime::instance()->virtual_membase() : nullptr;
  if (!c || !base) return;
  constexpr dbz3::GA kPartida = 0x824BA110;
  const auto a = kPartida + 0x2AFE9 + c;
  const uint8_t n = REX_LOAD_U8(a);
  if (solo_si_falta && n != 0) return;
  if (n < 9) REX_STORE_U8(a, uint8_t(n + 1));
  REXLOG_INFO("dbz3 tablero b2: deseo: capsula {} de B3 ({} -> {})", c, n, std::min(9, n + 1));
}
