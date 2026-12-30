// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace dbz3::cac {
// Retrato 3D del editor. Usa los triángulos ya partidos por la rampa del juego.
// Un solo fragmento por muestra. Si hay transparencia se conserva la vía de ImGui.
class ProfundidadVista {
  std::vector<float> z;
  std::vector<int> indice, cara;
  struct Ajuste { float ax, ay, ux, vx, uy, vy; };
  std::vector<Ajuste> ajustes;
  static int limitar(float f, int n) { return int(std::clamp(f, 0.f, float(n))); }

  template<class Imagen>
  static void color(const Imagen& im, float u, float v, uint8_t* dst) {
    // Mismo muestreo bilineal y repetición que ps2::Crear.
    float x=(u-std::floor(u))*im.w-.5f, y=(v-std::floor(v))*im.h-.5f;
    int x0=int(std::floor(x)), y0=int(std::floor(y));
    x-=x0;
    y-=y0;
    if (x0<0) x0+=im.w;
    if (y0<0) y0+=im.h;
    const int x1=x0+1==im.w?0:x0+1, y1=y0+1==im.h?0:y0+1;
    const uint8_t *a=im.rgba.data()+4*y0*im.w, *b=im.rgba.data()+4*y1*im.w;
    for (int c=0;c<3;c++) {
      const float p=a[4*x0+c]+x*(a[4*x1+c]-a[4*x0+c]);
      const float q=b[4*x0+c]+x*(b[4*x1+c]-b[4*x0+c]);
      dst[c]=uint8_t(std::clamp(p+(q-p)*y+.5f,0.f,255.f));
    }
    dst[3]=255;
  }

public:
  template<class Tris, class Texturas, class Imagen>
  bool pintar(const Tris& tris, const Texturas& tx, const std::vector<Imagen>& imgs, Imagen& salida,
              float x, float y, float ancho, float alto, int w, int h) {
    if (tris.empty() || tx.empty() || tx.size()!=imgs.size() || tris.size()>65000 ||
        w<1 || h<1 || w>2048 || h>2048 || !(ancho>0 && alto>0)) return false;
    for (const auto& im:imgs)
      if (im.w<1 || im.h<1 || im.w>4096 || im.h>4096 ||
          im.rgba.size()!=size_t(im.w)*im.h*4) return false;
    indice.clear();
    for (const auto& t:tris) {
      const bool borde=t.vcol && t.cols[0]==0xff000000u &&
                       t.cols[0]==t.cols[1] && t.cols[0]==t.cols[2];
      if (t.prof || t.suma || (!borde && ((t.vcol && (t.cols[0]!=0xffffffffu ||
          t.cols[1]!=0xffffffffu || t.cols[2]!=0xffffffffu)) || t.col!=0xffffffffu))) return false;
      int k=-1;
      if (!borde) {
        while (++k<int(tx.size()) && tx[k].id()!=t.tex) {}
        if (!t.tex || k==int(tx.size())) return false;
      }
      indice.push_back(k);
    }
    const float sx=w/ancho, sy=h/alto;
    salida.w=w; salida.h=h;
    salida.rgba.assign(size_t(w)*h*4,0);
    z.assign(size_t(w)*h,2.f);
    cara.assign(size_t(w)*h,-1);
    ajustes.assign(tris.size(),{});
    bool visible=false;
    for (size_t j=0;j<tris.size();++j) {
      const auto& t=tris[j];
      for (int c=0;c<3;c++)
        if (!(t.z[c]>=0 && t.z[c]<=1) || !std::isfinite(t.uv[c].x) || !std::isfinite(t.uv[c].y)) return false;
      const float ax=(t.p[0].x-x)*sx, ay=(t.p[0].y-y)*sy;
      const float bx=(t.p[1].x-x)*sx, by=(t.p[1].y-y)*sy;
      const float cx=(t.p[2].x-x)*sx, cy=(t.p[2].y-y)*sy;
      const float det=(bx-ax)*(cy-ay)-(cx-ax)*(by-ay);
      if (!std::isfinite(det) || std::abs(det)<1.e-6f) continue;
      const int x0=limitar(std::min({ax,bx,cx}),w), x1=limitar(std::max({ax,bx,cx})+1.f,w);
      const int y0=limitar(std::min({ay,by,cy}),h), y1=limitar(std::max({ay,by,cy})+1.f,h);
      if (x0>=x1 || y0>=y1) continue;
      const float ux=(cy-ay)/det, vx=(ay-by)/det, uy=(ax-cx)/det, vy=(bx-ax)/det;
      const int k=indice[j];
      ajustes[j]={ax,ay,ux,vx,uy,vy};
      for (int py=y0;py<y1;++py) {
        const float u0=(py+.5f-ay)*uy, v0=(py+.5f-ay)*vy;
        for (int px=x0;px<x1;++px) {
          const float u=(px+.5f-ax)*ux+u0, v=(px+.5f-ax)*vx+v0, a=1.f-u-v;
          if (!(a>=-1.e-6f && u>=-1.e-6f && v>=-1.e-6f)) continue;
          float d=a*t.z[0]+u*t.z[1]+v*t.z[2];
          if (k<0) d+=.005f*(1.f-d);  // alejamiento del borde de Escena::PonerT
          const int pos=py*w+px;
          if (d>z[pos]) continue;
          z[pos]=d;
          cara[pos]=int(j);
          visible=true;
        }
      }
    }
    // Un solo muestreo de textura por punto, ya con la cara de delante resuelta.
    for (int py=0,pos=0;py<h;++py) for (int px=0;px<w;++px,++pos) {
      const int j=cara[pos];
      if (j<0) continue;
      uint8_t* dst=salida.rgba.data()+4*pos;
      dst[3]=255;
      const int k=indice[j];
      if (k<0) continue;
      const auto& f=ajustes[j];
      const auto& t=tris[j];
      const float u=(px+.5f-f.ax)*f.ux+(py+.5f-f.ay)*f.uy, v=(px+.5f-f.ax)*f.vx+(py+.5f-f.ay)*f.vy, a=1.f-u-v;
      const float s=a*t.uv[0].x+u*t.uv[1].x+v*t.uv[2].x;
      const float r=a*t.uv[0].y+u*t.uv[1].y+v*t.uv[2].y;
      if (!std::isfinite(s) || !std::isfinite(r)) return false;
      color(imgs[k],s,r,dst);
    }
    return visible;
  }
};
}  // namespace dbz3::cac
