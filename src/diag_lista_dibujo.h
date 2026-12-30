#pragma once
// Sonda de solo lectura. Una invocación del pase, elegida desde pruebas.py.
#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <string_view>
#include <imgui.h>
#include <rex/cvar.h>
#include <rex/logging.h>

REXCVAR_DECLARE(bool, dbz3_diag_lista_dibujo);
namespace dbz3::dibdiag {
inline bool Elegido(const char* pase, int& contador) {
  if (!REXCVAR_GET(dbz3_diag_lista_dibujo)) return false;
  static const char* const env = std::getenv("DBZ3_TEST_LISTA_DIBUJO");
  if (!env) return false;
  std::string_view s(env);
  const auto sep = s.find(':');
  if (sep == s.npos || s.substr(0, sep) != pase) return false;
  s.remove_prefix(sep + 1);
  int n = 0;
  auto [fin, ec] = std::from_chars(s.data(), s.data() + s.size(), n);
  return ec == std::errc{} && fin == s.data()+s.size() && n > 0 && contador < n && ++contador == n;
}
inline void Inicio(const char* pase, int cuadro, float w, float h) {
  REXLOG_INFO("DIB1 {{\"pase\":\"{}\",\"cuadro\":{},\"lienzo\":[{},{}]}}", pase, cuadro, w, h);
}
inline void Fin(int n) { REXLOG_INFO("DIB1 {{\"fin\":{}}}", n); }

struct Caja {
  float x0=1.e30f,y0=1.e30f,x1=-1.e30f,y1=-1.e30f;
  void punto(float x,float y) { x0=std::min(x0,x); y0=std::min(y0,y); x1=std::max(x1,x); y1=std::max(y1,y); }
};
// Los dos rásteres conservan las partes tras recorte y ordenación. Q no es Z GS.
template<class S, class P>
void Parte(int n, const S& s,const P& p,const char* grupo,float unidad, int tex=-1) {
  Caja b;
  float mn[4]={256,256,256,256}, mx[4]={};
  float zmin=1.e30f,zmax=-1.e30f;
  for (size_t i=p.primero;i<p.fin;++i) for (const auto& v:s.tris[i].v) {
    b.punto(v.x,v.y);
    zmin=std::min(zmin,v.d); zmax=std::max(zmax,v.d);
    for (int k=0;k<4;++k) {mn[k]=std::min(mn[k],v.rgba[k]); mx[k]=std::max(mx[k],v.rgba[k]);}
  }
  const auto& t=s.tris[p.primero];
  REXLOG_INFO("DIB1 {{\"id\":{},\"nombre\":\"{}/parte{}\",\"tex_id\":{},\"tam\":[{},{}],\"bbox\":[{},{},{},{}],"
              "\"z\":[{},{}],\"z_unidad\":\"1/d\",\"zte\":1,\"ztst\":2,\"zmsk\":{},\"abe\":{},\"alpha\":{},\"unidad\":{},\"rgba_min\":[{},{},{},{}],\"rgba_max\":[{},{},{},{}]}}",
              n,grupo,t.parte,tex,t.imagen?t.imagen->w:0,t.imagen?t.imagen->h:0,b.x0,b.y0,b.x1,b.y1,
              zmin,zmax,int(p.pase==2),int(t.mat.mezcla()),t.mat.alpha,unidad,mn[0],mn[1],mn[2],mn[3],mx[0],mx[1],mx[2],mx[3]);
}
// Filtra por índice incluso si ImGui ha fusionado la primera orden con la anterior al pase.
template<class Nombre>
int Comandos(ImDrawList* dl,int ini,Nombre nombre,ImVec2 origen,float sx,float sy) {
  int n=0;
  for (const auto& c:dl->CmdBuffer) {
    const unsigned a=std::max(c.IdxOffset,unsigned(ini)), fin=c.IdxOffset+c.ElemCount;
    if (c.UserCallback || a>=fin) continue;
    Caja b;
    for (unsigned i=a;i<fin;++i) {
      const auto& v=dl->VtxBuffer[c.VtxOffset+dl->IdxBuffer[i]];
      b.punto((v.pos.x-origen.x)/sx,(v.pos.y-origen.y)/sy);
    }
    REXLOG_INFO("DIB1 {{\"id\":{},\"nombre\":\"{}\",\"bbox\":[{},{},{},{}],\"indices\":{}}}",
                n++,nombre(c.GetTexID()),b.x0,b.y0,b.x1,b.y1,fin-a);
  }
  return n;
}
} // namespace dbz3::dibdiag
