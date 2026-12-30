// SPDX-License-Identifier: MIT
#pragma once
#include <cmath>
#include <imgui.h>
#include <initializer_list>
#include "retratos.h"
#include <cstdio>

namespace dbz3::another_road::estilo_b3 {
enum class Sello {
  Salud,
  Ki,
  Defensa,
  Cadena,
  Impacto,
  Proyectil,
  Persecucion,
  Especial,
  Definitiva,
  Ortogonal,
  Diagonal,
  Nueva,
  Abierto,
  Guardar,
  Carga,
  Error,
  Victoria,
  Derrota
};
constexpr Sello Carta(int categoria, int atributo) {
  return categoria == 1                  ? Sello::Ortogonal
         : categoria == 2                ? Sello::Diagonal
         : atributo >= 0 && atributo < 9 ? Sello(atributo)
                                         : Sello::Error;
}
constexpr ImU32 color(unsigned rgb, int a = 255) {
  return IM_COL32((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, a);
}
constexpr auto tinta = color(0x070f25), oro = color(0xffcf55),
               luz = color(0xfaffed), cian = color(0x69f5ff),
               rojo = color(0xff5534);
template <class Lista = ImDrawList> struct Pincel {
  Lista *d;
  ImVec2 origen;
  float s;
  ImVec2 p(float x, float y) const {
    return {origen.x + x * s, origen.y + y * s};
  }
  void linea(float x, float y, float u, float v, float k, ImU32 c) const {
    d->AddLine(p(x, y), p(u, v), c, k * s);
  }
  void disco(float x, float y, float r, ImU32 c) const {
    d->AddCircleFilled(p(x, y), r * s, c, 32);
  }
  void punta(float x, float y, float a, float b, float u, float v,
             ImU32 c) const {
    d->AddTriangleFilled(p(x, y), p(a, b), p(u, v), c);
  }
  void icono(Sello id, float x, float y, float radio,
             float segundos = 0) const {
    Pincel b{d, p(x, y), s * radio / 20};
    auto k = int(id);
    auto ac = k == 0               ? color(0x82ff98)
              : k == 15 || k == 17 ? rojo
              : k >= 4 && k <= 8   ? oro
                                   : cian;
    b.disco(0, 1, 20, tinta);
    b.disco(0, 0, 19, ac);
    b.disco(0, 0, 17, tinta);
    auto l = [&](float a, float v, float u, float w, float g = 4) {
      b.linea(a, v, u, w, g, luz);
    };
    auto rayos = [&](int n, float r, float R, float fase) {
      for (int i = 0; i < n; i++) {
        float f = fase + 6.2831853f * i / n;
        float h = std::cos(f), v = std::sin(f);
        b.linea(r * h, r * v, R * h, R * v, 3, ac);
      }
    };
    switch (id) {
    case Sello::Salud:
      l(-11, 0, 11, 0, 7);
      l(0, -11, 0, 11, 7);
      break;
    case Sello::Ki:
      b.punta(6, -14, -10, 2, 2, 2, oro);
      b.punta(-6, 14, 10, -2, -2, -2, oro);
      break;
    case Sello::Defensa:
      b.punta(-11, -9, 11, -9, 0, 14, luz);
      b.punta(-6, -6, 6, -6, 0, 7, ac);
      break;
    case Sello::Cadena:
      for (int i : {-10, 0}) {
        l(i, -9, i + 9, 0);
        l(i + 9, 0, i, 9);
      }
      break;
    case Sello::Impacto:
      rayos(8, 6, 14, 0);
      b.disco(0, 0, 7, luz);
      break;
    case Sello::Proyectil:
      b.punta(-13, 10, 2, -9, 10, 1, oro);
      b.disco(5, -4, 7, luz);
      break;
    case Sello::Persecucion:
      b.disco(0, 0, 10, ac);
      b.disco(0, 0, 7, tinta);
      rayos(4, 4, 15, 0);
      break;
    case Sello::Especial:
      for (int i : {-7, 0, 7})
        l(i - 5, 9, i + 5, -9, 3);
      break;
    case Sello::Definitiva:
      b.punta(-12, 7, 0, -14, 12, 7, oro);
      b.punta(-12, -7, 12, -7, 0, 14, luz);
      break;
    case Sello::Ortogonal:
    case Sello::Diagonal:
      rayos(4, 0, 13, k == 9 ? 0 : .785398f);
      b.disco(0, 0, 5, luz);
      break;
    case Sello::Nueva:
      rayos(4, 0, 14, 0);
      rayos(4, 0, 9, .785398f);
      b.disco(0, 0, 6, luz);
      break;
    case Sello::Abierto:
      l(-6, 0, -6, -10);
      l(-7, -10, 6, -10);
      l(5, -10, 5, -5);
      l(-10, 5, 10, 5, 11);
      b.disco(0, 5, 3, tinta);
      break;
    case Sello::Guardar:
      l(-10, 0, 10, 0, 20);
      b.linea(-6, -6, 4, -6, 5, tinta);
      b.linea(-6, 5, 6, 5, 6, tinta);
      break;
    case Sello::Carga:
      for (int i = 0; i < 8; i++) {
        float f = i * .785398f + segundos * 5;
        b.disco(11 * std::cos(f), 11 * std::sin(f), 1 + i * .36f, ac);
      }
      break;
    case Sello::Error:
      l(0, -11, 0, 3, 5);
      b.disco(0, 9, 3, luz);
      break;
    case Sello::Victoria:
      l(-11, -1, -3, 8);
      l(-4, 8, 11, -9);
      break;
    case Sello::Derrota:
      l(-9, -9, 9, 9);
      l(-9, 9, 9, -9);
      break;
    }
  }
  // La insignia representa nivel 0..12, sin inferir rareza.
  void nivel(float x, float y, int n) const {
    for (int i = 0; i < 12; i++) {
      float a = x + i * 7;
      biselPunto(a, y, i < n ? oro : tinta);
    }
  }
  void biselPunto(float x, float y, ImU32 c) const {
    linea(x, y + 3, x + 2, y - 3, 4, c);
  }
  void tubo(float x, float y, float u, float v, bool activo) const {
    linea(x, y, u, v, 13, tinta);
    linea(x, y, u, v, 8, activo ? color(0xef8625) : color(0x197eae));
    linea(x, y, u, v, 3, activo ? color(0xffef92) : cian);
  }
  void destello(float x, float y, float r, float t) const {
    float h = r * (.7f + .3f * std::sin(t * 5));
    for (int i : {-1, 1}) {
      punta(x - 2, y, x + 2, y, x, y + i * h, luz);
      punta(x, y - 2, x, y + 2, x + i * h * .68f, y, oro);
    }
  }
  void banda(float x, float y, float ancho, Sello id, float t) const {
    for (int i = 0; i < 4; i++) {
      float h = 33 - i * 2;
      linea(x - h, y + h, x + h, y - h, 3, tinta);
      auto c = i == 0   ? tinta
               : i == 1 ? oro
               : i == 2 ? color(0x287a98)
                        : color(0x0e1d40);
      d->AddQuadFilled(p(x - h, y + h), p(x + h, y - h),
                       p(x + ancho + h, y - h), p(x + ancho - h, y + h), c);
    }
    icono(id, x + 41, y, 24, t);
    destello(x + ancho + 22, y - 29, 16, t);
  }
  void estela(float x, float y, float w, float h, float t) const {
    for (int i = 0; i < 72; i++) {
      auto q = [&](int j) {
        float a = j * .08726646f;
        return p(x + w * std::cos(a),
                 y + h * std::sin(a) - w * .19f * std::cos(a));
      };
      d->AddLine(q(i), q(i + 1), color(0x36baff, 120), s * 6);
      d->AddLine(q(i), q(i + 1), color(0xdeffff, 212), s * 1.6f);
    }
    destello(x + w * std::cos(t), y + h * std::sin(t) - w * .19f * std::cos(t),
             20, t);
  }
  void barrido(float avance, float ancho, float alto) const {
    if (avance <= 0 || avance >= 1)
      return;
    float x = (ancho + alto * .5f + 160) * avance - 80;
    for (int i = 0; i < 8; i++, x -= 10)
      linea(x, 0, x - alto * .5f, alto, 12, color(0x9fefff, 152 - 19 * i));
  }
};
enum class Rareza { Bronce, Plata, Oro };
struct UI : Pincel<> {
  UI(ImDrawList* lista, ImVec2 origenUI, float escala)
      : Pincel<>{lista, origenUI, escala} {}

  void marco(float x, float y, float w, float h, ImU32 metal = oro) const {
    for (int i = 0; i < 4; ++i) {
      float a = i * 3.f;
      d->AddRect(p(x+a,y+a),p(x+w-a,y+h-a),
                 i==0 || i==2 ? tinta : i==1 ? metal : luz, 5*s, 0, (i==3?1:3)*s);
    }
    for (int i : {-1,1}) for (int j : {-1,1}) {
      float u = i>0 ? x : x+w, v = j>0 ? y : y+h;
      linea(u,v,u+22*i,v,5,metal);
      linea(u+22*i,v,u+22*i,v+19*j,5,metal);
      linea(u+22*i,v+19*j,u+12*i,v+19*j,5,metal);
      linea(u+12*i,v+19*j,u+12*i,v+11*j,4,metal);
    }
  }
  // Recorte desde la cabeza, sin deformación. Los handles siguen en la caché del juego.
  bool rostro(const char* clave, float x,float y,float w,float h) const {
    auto r = retratos::Obtener(clave);
    if (!r || r.w<=0 || r.h<=0 || w<=0 || h<=0) return false;
    r = retratos::Recortar(r, w/h);
    d->AddImage(r.tex,p(x,y),p(x+w,y+h),r.uv0,r.uv1);
    return true;
  }
  // Texto centrado con perfil B3: (x, y, ancho, alto, cadena, color).
  template<class Texto>
  void carta(float x, float y, const char* clave, Sello tipo, Rareza rareza,
             int nivelCarta, int bono, Texto texto) const {
    const auto metal = rareza==Rareza::Oro ? oro :
        rareza==Rareza::Plata ? color(0xdceafb) : color(0xd8894b);
    auto base = tipo==Sello::Diagonal || tipo==Sello::Ortogonal ?
        color(0xbb311e) : color(0x288344);
    d->AddRectFilledMultiColor(p(x,y),p(x+144,y+220),base,base,luz,base);
    if (!rostro(clave,x+9,y+10,126,144)) icono(tipo,x+72,y+81,42);
    d->AddRectFilled(p(x+8,y+154),p(x+136,y+212),tinta);
    marco(x,y,144,220,metal);
    char n[16], b[16];
    std::snprintf(n,sizeof n,"%d",nivelCarta);
    std::snprintf(b,sizeof b,"%+d",bono);
    texto(x+41,y+179,58,54,n,oro);
    texto(x+100,y+183,66,40,b,luz);
  }
  template<class Texto>
  void estadistica(float y, Sello id, const char* nombre, const char* valor, Texto texto) const {
    icono(id,367,y,16);
    texto(519,y,250,34,nombre,luz);
    texto(687,y,62,38,valor,oro);
  }
  // Ancho de la imagen visible en unidades lógicas, con origen en GameArea.
  template<class Boton>
  void ayuda(float ancho, int cantidad, Boton boton) const {
    if (cantidad<=0 || ancho<=40) return;
    float paso=(ancho-40)/cantidad;
    float izq=600-ancho*.5f;
    d->AddRectFilled(p(izq,820),p(izq+ancho,900),color(0x031025,237));
    for (int i=0;i<cantidad;++i)
      boton(i,izq+20+i*paso,860.f,paso,58.f,40.f);
  }
  template<class Texto>
  void resultado(float x,float y,const char* rango,const char* detalle,Texto texto) const {
    d->AddRectFilled(p(x,y),p(x+503,y+369),color(0x082a49,237));
    marco(x,y,503,369);
    disco(x+139,y+159,106,oro);
    disco(x+139,y+159,98,color(0x361852));
    texto(x+139,y+159,168,128,rango,oro);
    texto(x+252,y+323,451,30,detalle,luz);
    // Columna libre a la derecha para carta(x+296,y+50,...).
  }
  void aliado(float x,float y,const char* clave,float vida,ImU32 equipo) const {
    d->AddRectFilled(p(x,y),p(x+388,y+72),tinta);
    d->AddRectFilled(p(x,y),p(x+5,y+72),equipo);
    if (!rostro(clave,x+7,y+3,84,66)) icono(Sello::Salud,x+49,y+36,23);
    linea(x+105,y+51,x+374,y+51,19,color(0x263957));
    if (vida>0) linea(x+105,y+51,x+105+269*(vida<1?vida:1),y+51,14,equipo);
  }
  // El llamador conserva la propiedad de las dos texturas.
  void material(ImTextureID nativa, ImTextureID propia, const ImVec2 (&xy)[4],
                const ImVec2 (&uv)[4], ImU32 tinte=luz) const {
    auto tex = nativa ? nativa : propia;
    if (tex) d->AddImageQuad(tex,xy[0],xy[1],xy[2],xy[3],
                             uv[0],uv[1],uv[2],uv[3],tinte);
  }
};
} // namespace dbz3::another_road::estilo_b3
